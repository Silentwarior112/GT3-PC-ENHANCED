#pragma once

#include <cstdint>
#include <vector>

// A PAL license or time-trial recording from the disc or its loose files.
// False selects the normal demo path and its 60 Hz input.
bool pc_read_pal_demo(const char *name, std::vector<uint8_t> &bytes);

// Older installations can contain a bundled input for a different license event.
bool pc_read_demo_event_fallback(const char *name, const void *data, unsigned size, std::vector<uint8_t> &bytes);

enum class PcDemoFormat : uint8_t { Host, Disc60Hz, Disc50Hz };

// Identifies original and bundled recordings before the serializer unseals them.
PcDemoFormat pc_disc_demo_format(const char *path, const void *data, unsigned size);
