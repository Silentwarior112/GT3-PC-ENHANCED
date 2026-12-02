// File-backed renderer commands must work when no host address fits a PS2 word.
#include "engine/pgl/native/gs_tex1.h"
#include "game/car/model/car_file_view.h"
#include "game/car/model/brake_file_view.h"
#include "engine/pgl/native/pgl_commands.h"
#include "engine/pgl/native/vif_model.h"
#include <array>
#include <cstdio>
#include <cstring>

static bool model_test()
{
    std::array<uint8_t, 96> bytes{};
    gt3::AssetView file{bytes.data(), bytes.size()};
    // The unaligned header and table follow the referenced VIF packet.
    const size_t at = 33;
    gt3vif::VifModelHeader header{};
    header.nParts = 1;
    header.self = 0xfffffff0;
    gt3vif::VifPartRecord record{header.self - 32, 2, 7};
    std::memcpy(bytes.data() + at, &header, sizeof(header));
    std::memcpy(bytes.data() + at + sizeof(header), &record, sizeof(record));
    gt3vif::ModelView model;
    if (!model.open(bytes.data() + at, file) || model.part(0).tex != 7 ||
        model.packet(model.part(0)) != bytes.data() + 1)
        return false;

    record.data = header.self - 34;
    if (model.packet(record))
        return false;
    record.data = header.self + 1;
    record.qwc = 4;
    if (model.packet(record)) // starts in bounds, ends beyond the file
        return false;
    return !model.open(bytes.data() + at, {file.data, at + sizeof(header) + sizeof(record) - 1});
}

static bool texture_test()
{
    // Record a Tex1 whose pixel payload precedes the header. Only its table
    // addresses and VRAM state freeze at record time. The pixel bytes stay live.
    std::array<uint8_t, 128> bytes{};
    gt3::AssetView file{bytes.data(), bytes.size()};
    if (sizeof(void *) == 8 && reinterpret_cast<uintptr_t>(file.data) <= UINT32_MAX) {
        std::fprintf(stderr, "x64 fixture needs a host buffer above 4 GiB\n");
        return false;
    }
    gstex::Tex1Header header{};
    header.magic = 0x31786554;
    header.self = 0xf0000020;
    header.vramBase = 3;
    header.nXfer = 1;
    header.xfer = header.self + sizeof(header);
    uint8_t *original = bytes.data() + 32;
    uint8_t *upload = original + sizeof(header);
    std::memcpy(original, &header, sizeof(header));
    uint32_t dataWord = header.self - 32;
    std::memcpy(upload, &dataWord, 4);
    upload[4] = 3; // DBP
    upload[6] = upload[8] = upload[10] = 1; // CT32, 1x1 pixel

    pglr::CmdList list;
    if (!list.addTex1(original, 9, file))
        return false;
    header.xfer = UINT32_MAX;
    std::memcpy(original, &header, sizeof(header));
    std::memset(upload, 0, 12);
    bytes[0] = 0xab;
    if (list.addTex1(original, 9, file) || list.size() != 1)
        return false;

    const auto *cmd = static_cast<const pglr::CmdTex1 *>(list.payload(0));
    if (cmd->copyBytes != sizeof(header) + 12)
        return false;
    auto snapshot = reinterpret_cast<const uint8_t *>(cmd + 1);
    gstex::Tex1Set set;
    if (!gstex::tex1_from_copy(snapshot, nullptr, snapshot + sizeof(header), set, cmd->file, cmd->img))
        return false;
    return set.offset == 32 && set.vramBase == 3 && set.uploads.size() == 1 && set.uploads[0].t.dbp == 3 &&
           set.uploads[0].bytes == 4 && set.uploads[0].data == bytes.data() && set.uploads[0].data[0] == 0xab;
}

static bool car_test()
{
    struct CarBuffer {
        CarModelFile header;
        uint8_t parts[96];
    };
    CarBuffer original{};
    original.header.savedBase = 0xb0000000;
    original.header.infoAddress = original.header.savedBase + offsetof(CarBuffer, parts);
    original.header.bodyAddress = original.header.infoAddress + 16;
    auto clone = original;
    if (static_cast<const void *>(original.header.info()) != original.parts ||
        static_cast<const void *>(clone.header.info()) != clone.parts ||
        static_cast<const void *>(clone.header.body()) != clone.parts + 16 ||
        clone.header.tire() || clone.header.wheel())
        return false;

    // A wheel file saved at a different base from its enclosing car. Its
    // declared extent ends before the rest of the allocation.
    std::array<uint8_t, 256> bytes{};
    gt3::AssetView file{bytes.data(), bytes.size()};
    CarModelFile header{};
    header.savedBase = 0x90000000;
    header.wheelAddress = header.savedBase + 40;
    std::memcpy(bytes.data(), &header, sizeof(header));
    auto *wheel = bytes.data() + 40;
    auto put = [&](size_t offset, uint32_t word) { std::memcpy(wheel + offset, &word, 4); };
    std::memcpy(wheel, "GTTW", 4);
    put(4, 0xa0000100);
    put(12, 96);
    put(28, 0xa0000120);
    std::memcpy(wheel + 32, "GTM1", 4);
    auto car = gt3::CarFileView(file);
    auto subfile = car.wheelFile();
    if (subfile.size != 96 || gt3::CarFileView::wheelModel(subfile) != wheel + 32)
        return false;
    put(12, 95);
    if (gt3::CarFileView::wheelModel(car.wheelFile()))
        return false;
    put(12, UINT32_MAX);
    if (car.wheelFile().data)
        return false;
    header.wheelAddress = header.savedBase - 1;
    std::memcpy(bytes.data(), &header, sizeof(header));
    return !gt3::CarFileView(file).wheelFile().data && !gt3::CarFileView({file.data, 12}).hasInfo();
}

static bool brake_file_test()
{
    std::array<uint8_t, 240> bytes{};
    gt3::AssetView file{bytes.data(), bytes.size()};
    const uint32_t base = 0xc0000000;
    auto put = [&](size_t offset, uint32_t word) { std::memcpy(bytes.data() + offset, &word, 4); };
    std::memcpy(bytes.data(), "GTBR", 4);
    put(4, base);
    put(12, 176); // trailing bytes belong to another allocation
    put(16, base + 128);
    put(20, 1);
    put(24, 8);
    put(32, base + 48);
    put(36, base + 64);
    std::memcpy(bytes.data() + 128, "Tex1", 4);
    const BrakeCaliper source{0.5f, 0.25f, -0.5f, 0.1f};
    std::memcpy(bytes.data() + 96, &source, sizeof(source));
    gt3::BrakeFileView brakes(file);
    size_t slot;
    BrakeCaliper shape;
    if (brakes.texture().data != bytes.data() + 128 || brakes.texture().size != 48 ||
        !brakes.disc(1, slot) || slot != 1 || brakes.disc(0, slot) || brakes.disc(2, slot) ||
        !brakes.caliper(3, slot, shape) || slot != 9 || shape.centerU != source.centerU ||
        brakes.caliper(1, slot, shape) || brakes.caliper(4, slot, shape))
        return false;
    put(16, base + 132); // header crosses the declared end
    if (gt3::BrakeFileView(file).texture().data) return false;
    put(36, base - 16);
    if (gt3::BrakeFileView(file).caliper(2, slot, shape)) return false;

    CarModelFile car{};
    car.savedBase = base;
    car.infoAddress = base + 48;
    std::memcpy(bytes.data(), &car, sizeof(car));
    std::memcpy(bytes.data() + 48, "GTCI", 4);
    put(48 + 12, 0x3c);
    put(48 + 0x28, 17);
    CarAxleSpec axle;
    if (!gt3::CarFileView(file).axle(1, axle) || axle.caliperNumber != 17 || gt3::CarFileView(file).axle(2, axle))
        return false;
    put(48 + 12, 0x3b);
    return !gt3::CarFileView(file).axle(1, axle) && gt3::CarFileView(file).axle(0, axle);
}

static bool lifetime_test()
{
    pglr::CmdList first;
    auto file = std::make_shared<const std::vector<uint8_t>>(32, 7);
    std::weak_ptr<const std::vector<uint8_t>> weak = file;
    auto view = first.retainFile(file);
    auto copy = first;
    file.reset();
    first.clear();
    gt3::AssetView tail{view.data + 24, 8};
    if (weak.expired() || !copy.fileOwner(tail) || copy.fileOwner({tail.data, 9}) || tail.data[7] != 7)
        return false;
    copy.clear();
    return weak.expired();
}

int main()
{
    if (!car_test() || !brake_file_test() || !lifetime_test()) {
        std::fprintf(stderr, "Car container or command-list ownership check failed\n");
        return 1;
    }
    if (!model_test()) {
        std::fprintf(stderr, "VIF address resolution failed\n");
        return 1;
    }
    if (!texture_test()) {
        std::fprintf(stderr, "Tex1 command recording or address resolution failed\n");
        return 1;
    }
    return 0;
}
