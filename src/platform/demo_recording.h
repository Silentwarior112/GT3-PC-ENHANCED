#pragma once

#include "platform/param_db.h"
#include <cstdint>
#include <cstring>

namespace demo_recording {

// A named license or time-trial demo stores its event in the sealed RaceInfoBlock.
inline bool different_event(const void *data, size_t size, const std::string &event)
{
    if (!data || size < 16)
        return false;
    const auto *bytes = static_cast<const uint8_t *>(data);
    uint32_t headerSize, payloadSize;
    std::memcpy(&headerSize, bytes, 4);
    std::memcpy(&payloadSize, bytes + 4, 4);
    if (headerSize < 16 || headerSize > size || payloadSize < 0x70 || payloadSize > size - headerSize)
        return false;
    const uint8_t *payload = bytes + headerSize;
    uint32_t magic;
    uint64_t raceCode;
    std::memcpy(&magic, payload + 4, sizeof(magic));
    std::memcpy(&raceCode, payload + 0x68, sizeof(raceCode));
    return ~magic == 0x4b325447u && ~raceCode != paramdb::name_to_code(event);
}

} // namespace demo_recording
