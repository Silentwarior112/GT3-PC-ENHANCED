#include "engine/pgl/vulkan/host_images.h"
#include "platform/log.h"
#include "platform/vulkan/gpu.h"
#include <atomic>
#include <stdexcept>

namespace {
constexpr unsigned maximum=4096;
struct Entry {std::mutex lock;gt3vk::GsRenderer::HostImage host{};};
Entry entries[maximum];std::atomic<unsigned> count{0};std::mutex registry;
}
namespace pglvk {
const gt3vk::GsRenderer::HostImage *host_image(uint32_t id)
{return id<count.load(std::memory_order_acquire)?&entries[id].host:nullptr;}
}
extern "C" uint64_t pglr_host_image_add(PglrHostImage *image,uint32_t tw,uint32_t th)
{
    std::lock_guard<std::mutex> lock(registry);unsigned id=count.load(std::memory_order_relaxed);
    if(!image || id>=maximum)return 0;
    uint64_t tex0=id|((uint64_t)(tw&15)<<26)|((uint64_t)(th&15)<<30)|(1ull<<34);
    auto &entry=entries[id];entry.host={image,&entry.lock,tex0};image->id=id;
    count.store(id+1,std::memory_order_release);return tex0;
}
extern "C" void pglr_host_image_lock(PglrHostImage *image)
{if(image && image->id>=0 && (unsigned)image->id<count.load(std::memory_order_acquire))entries[image->id].lock.lock();}
extern "C" void pglr_host_image_unlock(PglrHostImage *image)
{if(image && image->id>=0 && (unsigned)image->id<count.load(std::memory_order_acquire))entries[image->id].lock.unlock();}
extern "C" float pglr_text_scale(){return gpu::text_scale();}
extern "C" float pglr_text_scale_x(){return gpu::text_scale_x();}
// Linux's media service selects its CPU decoder; no external D3D movie
// textures can reach this renderer. Treat a contrary selection as an error.
extern "C" void pglr_movie_attach(void *const *,int count,int,int)
{if(count)pclog::fatal("Vulkan: external movie slots are unavailable; select the native CPU movie decoder");}
extern "C" void pglr_movie_stamp(int,uint32_t sequence)
{if(sequence)pclog::fatal("Vulkan: a picture was submitted without native movie slots");}
extern "C" int pglr_movie_busy(int){return 0;}
extern "C" void pglr_movie_show(int,uint32_t sequence)
{if(sequence)pclog::fatal("Vulkan: a movie picture was selected without native movie slots");}
