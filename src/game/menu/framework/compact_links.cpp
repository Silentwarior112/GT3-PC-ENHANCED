#include "game/menu/framework/compact_links.h"
#include <cstring>
#include <limits>
#include <unordered_set>

namespace gt2k_menu {
namespace {
uint32_t word(const uint8_t *p)
{
    uint32_t v;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

void store(std::vector<uint8_t> &out, size_t off, uint32_t value)
{
    std::memcpy(out.data() + off, &value, sizeof(value));
}

// T242 mutates each table in place, so revisiting a record would relocate it twice.
bool valid_current(const uint8_t *file, size_t size, uint32_t pages, uint32_t table)
{
    struct List { uint32_t count, table, recordSize; };
    std::vector<List> todo{{pages, table, 0x10c}};
    std::unordered_set<uint32_t> seen;
    while (!todo.empty()) {
        const auto list = todo.back();
        todo.pop_back();
        if (list.table > size || list.count > (size - list.table) / 4)
            return false;
        for (uint32_t i = 0; i < list.count; ++i) {
            const auto off = word(file + list.table + 4 * i);
            if (off > size || size - off < list.recordSize || !seen.insert(off).second)
                return false;
            const auto end = file + off + list.recordSize;
            todo.push_back({word(end - 8), word(end - 4), 0x14c});
        }
    }
    return true;
}

// The compact writer emits each child table immediately after its record,
// followed by its children in table order. Empty lists point at the next byte.
struct CompactReader {
    const uint8_t *file;
    size_t size;
    size_t pos;
    size_t pageSize;
    std::vector<uint8_t> &out;

    bool list(size_t tableWord, unsigned count, unsigned depth)
    {
        if (depth > 64 || count > (size - pos) / 4)
            return false;
        const size_t inTable = pos, outTable = out.size();
        store(out, tableWord, static_cast<uint32_t>(outTable));
        pos += 4 * size_t(count);
        out.resize(outTable + 4 * size_t(count));
        for (unsigned i = 0; i < count; ++i) {
            const bool page = depth == 0;
            const size_t record = page ? pageSize : 0xac;
            if (word(file + inTable + 4 * i) != pos || record > size - pos)
                return false;
            const auto *src = file + pos;
            const size_t dst = out.size();
            store(out, outTable + 4 * i, static_cast<uint32_t>(dst));
            const size_t wide = page ? 0x10c : 0x14c;
            out.resize(dst + wide);
            // Page = name, flags, import, back, optional cancelExec.
            // Button = five strings, flags. Each 32-byte string becomes 64.
            if (page) {
                std::memcpy(out.data() + dst, src, 32);
                std::memcpy(out.data() + dst + 0x40, src + 0x20, 4);
                for (size_t j = 0; j < (record - 0x2c) / 32; ++j)
                    std::memcpy(out.data() + dst + 0x44 + 64 * j, src + 0x24 + 32 * j, 32);
            } else {
                for (unsigned j = 0; j < 5; ++j)
                    std::memcpy(out.data() + dst + 64 * j, src + 32 * j, 32);
                std::memcpy(out.data() + dst + 0x140, src + 0xa0, 4);
            }
            const uint32_t children = word(src + record - 8);
            store(out, dst + wide - 8, children);
            pos += record;
            if (word(src + record - 4) != pos || !list(dst + wide - 4, children, depth + 1))
                return false;
        }
        return true;
    }
};
}

bool expand_compact_links(const void *input, size_t size, std::vector<uint8_t> &output)
{
    output.clear();
    if (size < 8 || size > std::numeric_limits<int32_t>::max() / 3)
        return false;
    const auto *file = static_cast<const uint8_t *>(input);
    const uint32_t pages = word(file), table = word(file + 4);
    if (table > size || pages > (size - table) / 4)
        return false;
    if (!pages)
        return true;
    const uint32_t first = word(file + table);
    if (first > size)
        return false;
    // The current layout also permits page and button tables elsewhere in the file.
    if (size - first >= 0x10c && word(file + first + 0x108) == first + 0x10c)
        return valid_current(file, size, pages, table);
    bool compact = false;
    for (const size_t record : {0x8cu, 0x6cu}) {
        if (size - first < record || word(file + first + record - 4) != first + record)
            continue;
        if (table != 8)
            continue;
        compact = true;
        output.resize(8);
        store(output, 0, pages);
        CompactReader reader{file, size, table, record, output};
        if (reader.list(4, pages, 0) && reader.pos == size)
            return true;
        output.clear();
    }
    return !compact && valid_current(file, size, pages, table);
}
}
