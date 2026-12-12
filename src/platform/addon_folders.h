/* addon_folders.h - PC (2026-12-09, no original; user: "Add-on cars /
 * dealers folder location: User needs a setting to change the folder. Use
 * case is when using an alternative engine, user may simply be able to use
 * the main engine's addon folders. The default is the current engine's
 * directory, give an option to switch to a custom dir"): where an engine's
 * add-ons are.
 *
 *     gt3pc_engine.ini
 *         [Addons]
 *         Folder=<folder>     the folder that holds car_addons\ and
 *                             dealer_addons\ (absolute, or from the ini's
 *                             own folder: "..\main"); none, or empty: the
 *                             ini's own folder (the engine's: as before)
 *
 * Only where the folders are: which add-ons are on stays the engine's own
 * ([CarAddons], [DealerAddons] in its ini).  The code is in the header (as
 * car_addon_files.h): the game (platform/car_addon_files.h,
 * dealer_addon_files.h folders()) and the launcher's Mods window (the Add-on
 * cars and Dealer add-ons tabs) read it alike. */
#pragma once

#include <windows.h>

#include <string>

namespace addon_folders {

constexpr const wchar_t *kSection = L"Addons";
constexpr const wchar_t *kKey = L"Folder";

/* `ini''s own folder, with '\' at the end ("" without one). */
inline std::wstring ini_folder(const std::wstring &ini)
{
    const size_t slash = ini.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : ini.substr(0, slash + 1);
}

/* [Addons] Folder as written ("": none - the engine's own). */
inline std::wstring custom(const std::wstring &ini)
{
    wchar_t v[MAX_PATH * 2] = L"";
    GetPrivateProfileStringW(kSection, kKey, L"", v, MAX_PATH * 2, ini.c_str());
    std::wstring s = v;
    while (!s.empty() && (s.back() == L' ' || s.back() == L'\t'))
        s.pop_back();
    size_t lead = 0;
    while (lead < s.size() && (s[lead] == L' ' || s[lead] == L'\t'))
        lead++;
    return s.substr(lead);
}

/* The folder holding car_addons\ and dealer_addons\ for the engine whose
 * settings are `ini', with '\' at the end: [Addons] Folder (one from the
 * ini's folder made whole), else the ini's own folder. */
inline std::wstring base(const std::wstring &ini)
{
    std::wstring c = custom(ini);
    if (c.empty())
        return ini_folder(ini);
    for (wchar_t &ch : c)
        if (ch == L'/')
            ch = L'\\';
    const bool whole = (c.size() >= 2 && c[1] == L':') || (c.size() >= 2 && c[0] == L'\\' && c[1] == L'\\');
    if (!whole)
        c = ini_folder(ini) + (c[0] == L'\\' ? c.substr(1) : c);
    wchar_t full[MAX_PATH * 2] = L"";
    const DWORD n = GetFullPathNameW(c.c_str(), MAX_PATH * 2, full, nullptr);
    if (n > 0 && n < MAX_PATH * 2)
        c = full;
    if (c.back() != L'\\')
        c += L'\\';
    return c;
}

/* [Addons] Folder written into `ini' ("": the key removed - the engine's own). */
inline bool set_custom(const std::wstring &ini, const std::wstring &folder)
{
    return WritePrivateProfileStringW(kSection, kKey, folder.empty() ? nullptr : folder.c_str(), ini.c_str()) != FALSE;
}

} // namespace addon_folders
