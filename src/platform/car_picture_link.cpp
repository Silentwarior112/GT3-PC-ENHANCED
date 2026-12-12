/* car_picture_link.cpp - the car picture maker's pipes (car_picture_link.h). */
#include "platform/car_picture_link.h"
#include "platform/log.h"

#include <windows.h>

#include <stdlib.h>
#include <string.h>

namespace car_picture_link {
namespace {

HANDLE g_in = INVALID_HANDLE_VALUE, g_out = INVALID_HANDLE_VALUE;
char g_buf[4096];
DWORD g_have = 0, g_at = 0;

/* Windows-1252's 0x80 .. 0x9F (the menu layouts' punctuation after 0x80). */
const wchar_t kCp1252[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                             0x2039, 0x0152, 0,      0x017D, 0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                             0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};
constexpr UINT kEucJp = 20932;

std::string narrow(const std::wstring &w)
{
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)(n > 0 ? n : 0), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

} // namespace

bool wanted(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (strcmp(argv[i], kArg) == 0)
            return true;
    return false;
}

bool open(int argc, char **argv)
{
    for (int i = 1; i + 2 < argc; i++) {
        if (strcmp(argv[i], kArg) != 0)
            continue;
        g_in = (HANDLE)(uintptr_t)strtoull(argv[i + 1], nullptr, 10);
        g_out = (HANDLE)(uintptr_t)strtoull(argv[i + 2], nullptr, 10);
        DWORD flags = 0;
        if (g_in == nullptr || g_out == nullptr || !GetHandleInformation(g_in, &flags) ||
            !GetHandleInformation(g_out, &flags)) {
            g_in = g_out = INVALID_HANDLE_VALUE;
            return false;
        }
        return true;
    }
    return false;
}

bool read(std::string *line)
{
    line->clear();
    if (g_in == INVALID_HANDLE_VALUE)
        return false;
    for (;;) {
        while (g_at < g_have) {
            const char c = g_buf[g_at++];
            if (c == '\n') {
                if (!line->empty() && line->back() == '\r')
                    line->pop_back();
                return true;
            }
            *line += c;
        }
        g_at = g_have = 0;
        if (!ReadFile(g_in, g_buf, sizeof(g_buf), &g_have, nullptr) || g_have == 0)
            return false;
    }
}

void write(const std::string &line)
{
    pclog::write("car pictures: > %.300s", line.c_str());
    if (g_out == INVALID_HANDLE_VALUE)
        return;
    const std::string out = line + "\n";
    size_t at = 0;
    while (at < out.size()) {
        DWORD done = 0;
        if (!WriteFile(g_out, out.data() + at, (DWORD)(out.size() - at), &done, nullptr) || done == 0)
            return;
        at += done;
    }
}

std::wstring wide(const std::string &utf8)
{
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), nullptr, 0);
    std::wstring w((size_t)(n > 0 ? n : 0), L'\0');
    if (n > 0)
        MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), &w[0], n);
    return w;
}

std::string game_text(const std::string &s)
{
    bool ascii = true;
    for (const char c : s)
        if ((unsigned char)c >= 0x80)
            ascii = false;
    if (ascii || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.c_str(), (int)s.size(), nullptr, 0) > 0)
        return s;
    std::wstring w;
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char c = (unsigned char)s[i];
        if (c < 0x80) {
            w += (wchar_t)c;
        } else if (c == 0x81 && i + 1 < s.size() && (unsigned char)s[i + 1] >= 0xA0) {
            w += (wchar_t)(unsigned char)s[++i];
        } else if (c == 0x80 && i + 1 < s.size() && (unsigned char)s[i + 1] >= 0x80 && (unsigned char)s[i + 1] < 0xA0 &&
                   kCp1252[(unsigned char)s[i + 1] - 0x80] != 0) {
            w += kCp1252[(unsigned char)s[++i] - 0x80];
        } else if (i + 1 < s.size()) {
            wchar_t out[4];
            const int n = MultiByteToWideChar(kEucJp, MB_ERR_INVALID_CHARS, s.c_str() + i, 2, out, 4);
            if (n > 0) {
                w.append(out, (size_t)n);
                i++;
            } else {
                w += (wchar_t)c;            /* (Latin-1) */
            }
        } else {
            w += (wchar_t)c;
        }
    }
    return narrow(w);
}

} // namespace car_picture_link
