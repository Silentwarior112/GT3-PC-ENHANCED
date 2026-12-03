#include "game/app/pc_pal_demo.h"
#include "engine/io/T502_file_resolve.h"
#include "engine/io/T503_vol_thread.h"
#include "platform/disc_image.h"
#include "platform/demo_recording.h"
#include "platform/host_file.h"
#include "platform/language.h"

#include <climits>
#include <cstring>
#include <string>

namespace {

constexpr struct {
    unsigned size;
    uint8_t header[16];
} bundledDemos[] = {
#include "bundled_demo_headers.inc"
};

bool bundled_recording(const void *data, unsigned size)
{
    for (const auto &demo : bundledDemos) {
        if (size == demo.size && std::memcmp(demo.header, data, sizeof(demo.header)) == 0)
            return true;
    }
    return false;
}

bool mod_recording(const std::string &path)
{
    return host_file_from_mod(path.c_str()) || host_file_from_mod((path + ".gz").c_str());
}

const disc_image::File *disc_file(std::string key)
{
    for (char &c : key) {
        if (c == '/')
            c = '\\';
        else if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    }
    return disc_image::find(key);
}

bool read_image_recording(const std::string &rel, std::vector<uint8_t> &bytes)
{
    const auto *file = disc_file(rel);
    if (!file)
        return false;
    if (file->packed) {
        const auto contents = disc_image::unpacked(*file);
        if (!contents)
            return false;
        bytes = *contents;
        return true;
    }
    bytes.resize(file->size);
    return disc_image::read(*file, 0, bytes.data(), file->size);
}

bool original_recording(const std::string &rel, const std::string &plain,
                        std::vector<uint8_t> &bytes)
{
    FileLoc loc;
    if (file_resolve(rel.c_str(), &loc, &vol_device_object) != 0 || !(loc.flags & 1) ||
        loc.size == 0 || loc.size > INT_MAX - 63)
        return false;
    // The volume reader transfers in 64-byte units, including for loose gzip overrides.
    bytes.resize((loc.size + 63u) & ~63u);
    if (!file_read_blocking_cap(rel.c_str(), bytes.data(), (int)bytes.size(), 1, &vol_device_object))
        return false;
    bytes.resize(loc.size);
    if (mod_recording("host:data/" + rel))
        return true;
    if (mod_recording(plain))
        return false;

    // Earlier launchers installed the same 60 Hz file under both names.
    // Its serialized header includes both the payload length and its CRC.
    const int fd = host_file_open(plain.c_str());
    if (fd < 0)
        return true;
    uint8_t header[16];
    const bool duplicate = bytes.size() >= sizeof(header) &&
        host_file_size(fd) == static_cast<int64_t>(bytes.size()) &&
        host_file_read_at(fd, 0, header, sizeof(header)) == sizeof(header) &&
        std::memcmp(bytes.data(), header, sizeof(header)) == 0;
    host_file_close(fd);
    if (!duplicate)
        return true;

    return read_image_recording(rel, bytes);
}

} // namespace

bool pc_read_demo_event_fallback(const char *name, const void *data, unsigned size, std::vector<uint8_t> &bytes)
{
    const std::string rel = std::string("demo/") + name;
    return disc_image::mounted() && bundled_recording(data, size) &&
           demo_recording::different_event(data, size, name) && !mod_recording("host:data/" + rel) &&
           read_image_recording(rel, bytes) && !demo_recording::different_event(bytes.data(), bytes.size(), name);
}

PcDemoFormat pc_disc_demo_format(const char *path, const void *data, unsigned size)
{
    // The sealed header identifies the recording by length, version and payload CRC.
    uint8_t header[16];
    if (!data || size < sizeof(header))
        return PcDemoFormat::Host;
    const size_t len = std::strlen(path);
    const auto format = language::disc_language() == language::kEnglishUK &&
                        len >= 2 && std::strcmp(path + len - 2, "_p") == 0
                            ? PcDemoFormat::Disc50Hz : PcDemoFormat::Disc60Hz;
    if (std::strncmp(path, "demo/", 5) == 0) {
        if (bundled_recording(data, size))
            return PcDemoFormat::Disc60Hz;
        // In a full extraction, the data directory itself supplies the disc's files.
        if (!disc_image::mounted() && !mod_recording(std::string("host:data/") + path))
            return format;
    }
    const auto *file = disc_file(path);
    if (!file || file->size != size)
        return PcDemoFormat::Host;
    if (file->packed) {
        const auto bytes = disc_image::unpacked(*file);
        if (!bytes || bytes->size() != size)
            return PcDemoFormat::Host;
        std::memcpy(header, bytes->data(), sizeof(header));
    } else if (!disc_image::read(*file, 0, header, sizeof(header))) {
        return PcDemoFormat::Host;
    }
    if (std::memcmp(header, data, sizeof(header)) != 0)
        return PcDemoFormat::Host;
    return format;
}

bool pc_read_pal_demo(const char *name, std::vector<uint8_t> &bytes)
{
    const std::string rel = std::string("demo/") + name;
    const std::string plain = "host:data/" + rel;
    if (language::disc_language() != language::kEnglishUK)
        return false;
    if (rel.size() > 2 && rel.compare(rel.size() - 2, 2, "_p") == 0) {
        // A directly requested regional replay names its exact variant.
        const size_t suffix = rel.size() > 5 && rel.compare(rel.size() - 5, 5, "_uk_p") == 0 ? 5 : 2;
        return original_recording(rel, "host:data/" + rel.substr(0, rel.size() - suffix), bytes);
    }
    if (language::current() == language::kEnglishUK && original_recording(rel + "_uk_p", plain, bytes))
        return true;
    return original_recording(rel + "_p", plain, bytes);
}
