/* quick_save_file.h - PC (2026-11-30, ROADMAP 112): the quick save file's
 * header, saves\<engine>\quicksave.gt3qs.  The game writes and resumes it
 * (platform/game_state.cpp); the launcher reads the header when Play is
 * pressed, to ask whether to resume it (src/launcher/ui.cpp, user: "when the
 * user selects Play to start the game, it should ask the user if they want to
 * load the quick save if there is one").  The sections after the header are
 * the game's alone.  Plain C++, no Windows. */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace quick_save_file {

constexpr const char *kName = "quicksave.gt3qs";
constexpr const wchar_t *kNameW = L"quicksave.gt3qs";
constexpr char kMagic[8] = {'G', 'T', '3', 'Q', 'S', 'A', 'V', 'E'};
/* 1: the first; 2: the data folder it was made with (data).  Both are read. */
constexpr uint32_t kVersion = 2;
constexpr size_t kDescription = 128;
constexpr size_t kData = 64;

/* The header.  Version 1's ended at reserved (160 bytes, its sections right
 * after); version 2's sections follow data. */
struct Header {
    char magic[8];                              /* kMagic */
    uint32_t version;
    uint32_t layout;                            /* the game's signature of the state it wrote (pc_race_state.cpp) */
    int64_t savedAt;                            /* when (time_t) */
    char description[kDescription];             /* UTF-8, the game's language: "SUNDAY CUP RACE 1, LAP 2 / 5" */
    uint32_t sections;                          /* how many follow */
    uint32_t reserved;                          /* 0 */
    char data[kData];                           /* version 2: its data folder's name, "data_US", "SCUS_971.02_5F3A9C10" */
};
static_assert(sizeof(Header) == 224, "the quick save's header");
constexpr size_t kHeaderV1 = 160;

/* The header at the start of a file (`bytes`, n of them): true when it is a
 * quick save's of a version this build reads (1, 2) - *h filled, its strings
 * ended (version 1's data ""), *sectionsAt where its sections start. */
inline bool parse(const void *bytes, size_t n, Header *h, size_t *sectionsAt)
{
    memset(h, 0, sizeof(*h));
    if (bytes == nullptr || n < kHeaderV1)
        return false;
    memcpy(h, bytes, kHeaderV1);
    if (memcmp(h->magic, kMagic, sizeof(kMagic)) != 0)
        return false;
    size_t at;
    if (h->version == 1) {
        at = kHeaderV1;
        h->reserved = 0;
    } else if (h->version == 2 && n >= sizeof(Header)) {
        memcpy(h, bytes, sizeof(Header));
        at = sizeof(Header);
    } else {
        return false;
    }
    h->description[kDescription - 1] = '\0';
    h->data[kData - 1] = '\0';
    if (sectionsAt != nullptr)
        *sectionsAt = at;
    return true;
}

/* A file made with the data folder `fileData` resumes in the data folder
 * named `data`: the same name (ASCII case not counted), or a version 1 file's
 * "" (not known: any). */
inline bool same_data(const char *fileData, const char *data)
{
    if (fileData == nullptr || fileData[0] == '\0')
        return true;
    if (data == nullptr)
        return false;
    for (;; fileData++, data++) {
        char a = *fileData, b = *data;
        if (a >= 'A' && a <= 'Z')
            a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z')
            b = (char)(b - 'A' + 'a');
        if (a != b)
            return false;
        if (a == '\0')
            return true;
    }
}

} // namespace quick_save_file
