#include "platform/linux/kms_scanout.h"
#include "pc_static_init.h"
#include "platform/png_image.h"
#include "platform/scheduler.h"
#include "platform/vulkan/gpu.h"
#include "platform/window.h"
#include "game/car/model/car_file_view.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <stdexcept>
#include <vector>

bool init_model_scene(const void *, size_t, const void *, size_t);
int draw_model_scene(int color, bool lamps, int lod, float yaw, float dirt, int ticks);

bool verify_hidden_wheel_face();

namespace {
struct Run {
    std::vector<char> car, texture;
    std::filesystem::path folder;
    std::promise<int> result;
};
std::vector<char> read_file(const char *path)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
        throw std::runtime_error(std::string("Cannot open ") + path);
    return {std::istreambuf_iterator<char>(f), {}};
}
struct Scene {
    const char *name;
    int color;
    bool lamps;
    int lod;
    float yaw, dirt;
    int ticks;
};
constexpr Scene scenes[] = {
    {"rear", 0, false, 0, 35, 0, 0}, {"paint", 1, false, 0, 35, 0, 0},
    {"braking", 0, true, 0, 35, 0, 0}, {"no-reflection", 0, false, 0, 35, 1, 0},
    {"middle", 0, false, 1, 35, 0, 0}, {"far", 0, false, 2, 35, 0, 0},
    {"front", 0, false, 0, 145, 0, 0}, {"animated", 0, false, 0, 35, 0, 21},
    {"restored", 0, false, 0, 35, 0, 0}
};
void render(void *arg)
{
    auto &run = *static_cast<Run *>(arg);
    try {
        pc_run_static_inits();
        if (!init_model_scene(run.car.data(), run.car.size(), run.texture.data(), run.texture.size()))
            throw std::runtime_error("Could not allocate the model scene");
        gpu::renderer().set_resolution(1, 1);
        std::vector<uint8_t> baseline;
        for (const auto &s : scenes) {
            int packets = draw_model_scene(s.color, s.lamps, s.lod, s.yaw, s.dirt, s.ticks);
            auto image = gpu::renderer().capture(0, {});
            auto path = run.folder / (std::string(s.name) + ".png");
            if (!packets || image.pixels.empty() ||
                !png_image::encode_file(path.wstring(), image.pixels.data(), image.width, image.height))
                throw std::runtime_error("Failed to draw " + path.string());
            if (baseline.empty())
                baseline = image.pixels;
            if (image.pixels.size() != baseline.size())
                throw std::runtime_error("Capture dimensions changed during the test");
            unsigned changed = 0;
            for (size_t i = 0; i < baseline.size(); i += 4)
                changed += std::memcmp(&baseline[i], &image.pixels[i], 3) != 0;
            std::printf("%s packets=%d changed_pixels=%u\n", s.name, packets, changed);
            gpu::present();
        }
        if (!verify_hidden_wheel_face())
            throw std::runtime_error("Back-facing wheel did not bind its disc texture");
        gpu::vk_context().wait_idle();
        auto &context = gpu::vk_context();
        std::printf("validation errors=%u warnings=%u\n", context.validation_errors(), context.validation_warnings());
        run.result.set_value(context.validation_errors() || context.validation_warnings() ? 1 : 0);
    } catch (const std::exception &e) {
        std::fprintf(stderr, "%s\n", e.what());
        run.result.set_value(1);
    }
}
}

int main(int argc, char **argv) try
{
    if (argc != 4) {
        std::fprintf(stderr, "usage: model_draw_test CAR REFLECTION.img OUTPUT_DIRECTORY\n");
        return 2;
    }
    Run run{read_file(argv[1]), read_file(argv[2]), argv[3], {}};
    gt3::CarFileView car({reinterpret_cast<const uint8_t *>(run.car.data()), run.car.size()});
    if (!car.body() || run.texture.size() < 0x30 || std::memcmp(run.texture.data(), "Tex1", 4))
        throw std::runtime_error("Expected a disc car body and a Tex1 environment image");
    std::filesystem::create_directories(run.folder);
    linux_host::configure_kms_scanout();
    sched::init();
    if (!window::create("Open Tourist 3 model draw") || !gpu::init(window::handle()))
        return 1;
    auto result = run.result.get_future();
    sched::start_main_thread(render, &run, 1, 4 << 20);
    int status = result.get();
    std::fflush(nullptr);
    std::_Exit(status);
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
