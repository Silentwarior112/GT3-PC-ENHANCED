/* score_osd.cpp - the 2-player battle's scoreboard (score_osd.h).  No
 * original: new PC code. */
#include "platform/score_osd.h"
#include "platform/gpu.h"
#include "platform/overlay.h"
#include "platform/ui_text.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <string>

namespace score_osd {
namespace {

using Clock = std::chrono::steady_clock;

constexpr auto kShownFor = std::chrono::milliseconds(250);

std::atomic<int> g_side{0}, g_wins[2] = {{0}, {0}};
std::atomic<float> g_share{0.5f};
/* It shows until then (Clock's ticks; 0: hidden). */
std::atomic<long long> g_shownUntil{0};

/* The board's measures for a back buffer bh high. */
struct Look {
    int s;                                  /* the font's scale */
    float padX, padY, cellW, cellH, line, edge;
};

Look look(int bh, const std::string text[2])
{
    Look k;
    const int unit = std::max(1, bh / 540);
    /* A half as high as the room under the screens' line: with one screen
     * above the other, the lower screen's rank ("2nd") begins 2.9 % of the
     * picture's height under the line (14 of 480 lines, the split screen's
     * HUD at its full safe zone) - the half, 9 font pixels high, stays within
     * 2.6 % (seen in the harness: at twice the size it covered the rank's
     * top). */
    k.s = std::max(1, (int)((float)bh * 0.026f / 9.0f));
    k.padX = 2.0f * (float)k.s;
    k.padY = (float)k.s;
    k.line = (float)unit;                   /* the mark of the screens' line through the board */
    k.edge = 8.0f * (float)unit;            /* off the picture's edge */
    k.cellW = std::max(overlay::text_width(text[0].c_str(), k.s), overlay::text_width(text[1].c_str(), k.s)) +
              2.0f * k.padX;
    k.cellH = 7.0f * (float)k.s + 2.0f * k.padY;
    return k;
}

/* One half of the board: its back, its text. */
void cell(const Look &k, float x, float y, const std::string &text)
{
    using overlay::rgba;
    overlay::rect(x, y, k.cellW, k.cellH, rgba(0, 0, 0, 150));
    overlay::text(x + k.padX, y + k.padY, k.s, text.c_str(), rgba(240, 240, 240, 255));
}

} // namespace

void set(int side, float share, int wins1, int wins2, bool shown)
{
    g_side = side;
    g_share = share;
    g_wins[0] = wins1;
    g_wins[1] = wins2;
    g_shownUntil = shown ? (Clock::now() + kShownFor).time_since_epoch().count() : 0;
}

void present(ID3D11RenderTargetView *bb)
{
    using overlay::rgba;
    if (bb == nullptr || Clock::now().time_since_epoch().count() >= g_shownUntil.load())
        return;
    const std::string text[2] = {trf("WINS: %d", g_wins[0].load()), trf("WINS: %d", g_wins[1].load())};
    const int side = g_side.load();
    const float share = std::min(0.9f, std::max(0.1f, g_share.load()));
    const uint32_t mark = rgba(255, 200, 80, 255);
    /* two monitors, each with its own back buffer: player 1's half at the
     * right edge of this one, player 2's at the left edge of the other */
    if (side == 2 && gpu::screen_count() > 1 && !gpu::span_active()) {
        if (overlay::begin()) {
            int bw, bh;
            overlay::size(&bw, &bh);
            const Look k = look(bh, text);
            const float y = ((float)bh - k.cellH) * 0.5f;
            cell(k, (float)bw - k.cellW, y, text[0]);
            overlay::rect((float)bw - k.line, y, k.line, k.cellH, mark);
            overlay::end(bb);
        }
        ID3D11RenderTargetView *other = gpu::screen_backbuffer(1);
        int sw = 0, sh = 0;
        gpu::screen_size(1, &sw, &sh);
        if (other != nullptr && overlay::begin_sized(sw, sh)) {
            const Look k = look(sh, text);
            const float y = ((float)sh - k.cellH) * 0.5f;
            cell(k, 0.0f, y, text[1]);
            overlay::rect(0.0f, y, k.line, k.cellH, mark);
            overlay::end(other);
        }
        return;
    }
    if (!overlay::begin())
        return;
    int bw, bh;
    overlay::size(&bw, &bh);
    const Look k = look(bh, text);
    if (side == 0) {
        /* one screen above the other: at the left edge, over the line */
        const float x = k.edge, y = (float)bh * share;
        cell(k, x, y - k.cellH, text[0]);
        cell(k, x, y, text[1]);
        overlay::rect(x, y - k.line * 0.5f, k.cellW, k.line, mark);
    } else {
        /* side by side: left and right of the line, centred down the picture */
        const float x = (float)bw * share, y = ((float)bh - k.cellH) * 0.5f;
        cell(k, x - k.cellW, y, text[0]);
        cell(k, x, y, text[1]);
        overlay::rect(x - k.line * 0.5f, y, k.line, k.cellH, mark);
    }
    overlay::end(bb);
}

} // namespace score_osd
