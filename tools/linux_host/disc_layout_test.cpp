// Cross-build fingerprints include nested fields and the surrounding untouched bytes.
// Use the same two EE addresses on both hosts so absolute relocated words compare.
#include "game/menu/framework/compact_links.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

bool relocate_disc_fixture(const char *kind, void *p);

namespace {
extern "C" uint8_t fixture_a[], fixture_a_end[], fixture_b[];

void set_word(std::vector<uint8_t> &image, size_t off, uint32_t v)
{
    std::memcpy(image.data() + off, &v, sizeof(v));
}

bool check(const char *kind, const char *name, const std::vector<uint8_t> &disk, bool synthetic)
{
    for (auto *p : {fixture_a, fixture_b}) {
        const auto addr = reinterpret_cast<uintptr_t>(p);
        if (disk.size() > reinterpret_cast<uintptr_t>(fixture_a_end) - reinterpret_cast<uintptr_t>(fixture_a))
            return false;
        std::memcpy(p, disk.data(), disk.size());
        bool ok = relocate_disc_fixture(kind, p);
        if (synthetic) {
            // Compare every byte with an independent expected file image.
            std::vector<uint8_t> expected = disk;
            set_word(expected, 4, addr);
            if (std::strcmp(kind, "logger") == 0) {
                set_word(expected, 0x30, addr + 0x80);
                set_word(expected, 0x84, addr + 0x80);
                set_word(expected, 0x98, addr + 0xc0);
            } else {
                set_word(expected, 0x1c, 0x3f800000);  // 60 keys/s becomes one per tick
                set_word(expected, 0x24, addr + 0x80);
                set_word(expected, 0x30, addr + 0xc0);
            }
            ok = ok && std::memcmp(expected.data(), p, disk.size()) == 0;
            ok = ok && relocate_disc_fixture(kind, p) && std::memcmp(expected.data(), p, disk.size()) == 0;
        }
        uint64_t hash = 14695981039346656037ull;
        for (size_t i = 0; i < disk.size(); ++i)
            hash = (hash ^ p[i]) * 1099511628211ull;
        std::printf("%s %s %08lx %zu %016llx\n", kind, name, (unsigned long)addr, disk.size(),
                    (unsigned long long)hash);
        if (!ok)
            return false;
    }
    return true;
}

bool compact_link_test(size_t header)
{
    const size_t page = 12, buttonTable = page + header, button = buttonTable + 4;
    std::vector<uint8_t> src(button + 0xac);
    set_word(src, 0, 1);
    set_word(src, 4, 8);
    set_word(src, 8, page);
    std::memset(src.data() + page, 'x', 32);
    set_word(src, page + 32, 0x12340001);
    src[page + 0x24] = 'i';
    src[page + 0x44] = 'b';
    if (header == 0x8c)
        src[page + 0x64] = 'c';
    set_word(src, buttonTable - 8, 1);
    set_word(src, buttonTable - 4, buttonTable);
    set_word(src, buttonTable, button);
    src[button + 0x60] = 'e';
    set_word(src, button + 0xa0, 0x1234ffff);
    set_word(src, button + 0xa8, src.size());

    const size_t wideTable = page + 0x10c, wideButton = wideTable + 4;
    std::vector<uint8_t> expected(wideButton + 0x14c);
    std::memcpy(expected.data(), src.data(), 12 + 32);
    set_word(expected, page + 0x40, 0x12340001);
    expected[page + 0x44] = 'i';
    expected[page + 0x84] = 'b';
    expected[page + 0xc4] = header == 0x8c ? 'c' : 0;
    set_word(expected, wideTable - 8, 1);
    set_word(expected, wideTable - 4, wideTable);
    set_word(expected, wideTable, wideButton);
    expected[wideButton + 0xc0] = 'e';
    set_word(expected, wideButton + 0x140, 0x1234ffff);
    set_word(expected, wideButton + 0x148, expected.size());

    std::vector<uint8_t> expanded;
    if (!gt2k_menu::expand_compact_links(src.data(), src.size(), expanded) || expanded != expected)
        return false;
    if (!gt2k_menu::expand_compact_links(expected.data(), expected.size(), expanded) || !expanded.empty())
        return false;
    return !gt2k_menu::expand_compact_links(src.data(), src.size() - 1, expanded);
}

bool selftest()
{
    const uint32_t saved = 0x81000000;
    std::vector<uint8_t> prize(256), logger(256);
    set_word(prize, 4, saved);
    set_word(prize, 0x1c, 0x42700000);
    set_word(prize, 0x24, saved + 0x80);
    set_word(prize, 0x30, saved + 0xc0);
    set_word(prize, 0x34, 0x43210001);
    set_word(logger, 4, saved);
    set_word(logger, 0x30, saved + 0x80);
    set_word(logger, 0x34, 0x89abcdef);
    set_word(logger, 0x84, saved + 0x80);
    set_word(logger, 0x98, saved + 0xc0);
    return check("logger", "fixture", logger, true) && check("prize", "fixture", prize, true) &&
           compact_link_test(0x8c) && compact_link_test(0x6c);
}
}

int main(int argc, char **argv)
{
    if (argc == 1)
        return selftest() ? 0 : 1;
    if (argc < 3) {
        std::fprintf(stderr, "usage: disc_layout_test FORMAT EXTRACTED_FILE...\n");
        return 2;
    }
    for (int i = 2; i < argc; ++i) {
        std::ifstream f(argv[i], std::ios::binary | std::ios::ate);
        const auto size = f.tellg();
        if (size <= 0 || size > 0x10000000) {
            std::fprintf(stderr, "cannot read fixture %s\n", argv[i]);
            return 1;
        }
        std::vector<uint8_t> disk(static_cast<size_t>(size));
        if (!f.seekg(0).read(reinterpret_cast<char *>(disk.data()), size))
            return 1;
        if (!std::strcmp(argv[1], "mbl")) {
            std::vector<uint8_t> expanded;
            if (!gt2k_menu::expand_compact_links(disk.data(), disk.size(), expanded))
                return 1;
            if (!expanded.empty())
                disk.swap(expanded);
        }
        if (!check(argv[1], argv[i], disk, false))
            return 1;
    }
}
