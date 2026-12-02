#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace gt2k_menu {
// Expand the older packed MBL records into the file layout consumed by T242.
// A successful result with empty output means the input already uses the game layout.
bool expand_compact_links(const void *input, size_t size, std::vector<uint8_t> &output);
}
