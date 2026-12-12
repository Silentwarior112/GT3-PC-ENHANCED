/* wear_osd.cpp - the tyre wear's readout (wear_osd.h).  No original: new PC
 * code. */
#include "platform/wear_osd.h"
#include "platform/overlay.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <stdio.h>

namespace wear_osd {
namespace {

using Clock = std::chrono::steady_clock;

constexpr auto kShownFor = std::chrono::milliseconds(500);

std::mutex g_lock;
char g_text[kLines][kLineSize];             /* (under g_lock) */
int g_count;                                /* (under g_lock) */
/* It shows until then (Clock's ticks). */
std::atomic<long long> g_shownUntil{0};

} // namespace

void set(const char *const lines[], int n)
{
    if (lines == nullptr || n <= 0) {
        g_shownUntil = 0;
        return;
    }
    {
        std::lock_guard<std::mutex> hold(g_lock);
        g_count = std::min(n, kLines);
        for (int i = 0; i < g_count; i++)
            snprintf(g_text[i], sizeof(g_text[i]), "%s", lines[i] != nullptr ? lines[i] : "");
    }
    g_shownUntil = (Clock::now() + kShownFor).time_since_epoch().count();
}

void present(ID3D11RenderTargetView *bb)
{
    using overlay::rgba;
    if (bb == nullptr || Clock::now().time_since_epoch().count() >= g_shownUntil.load() || !overlay::begin())
        return;
    char text[kLines][kLineSize];
    int n;
    {
        std::lock_guard<std::mutex> hold(g_lock);
        n = g_count;
        for (int i = 0; i < n; i++)
            snprintf(text[i], sizeof(text[i]), "%s", g_text[i]);
    }
    int bw, bh;
    overlay::size(&bw, &bh);
    /* (the panels' size: challenge_osd's) */
    const int unit = std::max(1, bh / 540), s = unit;
    const float pad = 6.0f * (float)unit, gap = 3.0f * (float)unit;
    float textW = 0.0f;
    for (int i = 0; i < n; i++)
        textW = std::max(textW, overlay::text_width(text[i], s));
    const float w = textW + 2.0f * pad, h = 2.0f * pad + (float)n * 7.0f * (float)s + (float)(n - 1) * gap;
    const float x = 8.0f * (float)unit, y = 8.0f * (float)unit;
    const uint32_t amber = rgba(255, 200, 80, 255), white = rgba(230, 230, 230, 255);
    overlay::rect(x, y, w, h, rgba(0, 0, 0, 170));
    overlay::rect(x, y, 2.0f * (float)unit, h, amber);
    float ty = y + pad;
    for (int i = 0; i < n; i++) {
        overlay::text(x + pad, ty, s, text[i], i == 0 ? amber : white);
        ty += 7.0f * (float)s + gap;
    }
    overlay::end(bb);
}

} // namespace wear_osd
