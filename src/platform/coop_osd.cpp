/* coop_osd.cpp - the co-op session's messages (coop_osd.h).  No original:
 * new PC code. */
#include "platform/coop_osd.h"
#include "platform/gpu.h"
#include "platform/overlay.h"
#include "platform/ui_text.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <string>
#include <vector>

namespace coop_osd {
namespace {

using Clock = std::chrono::steady_clock;

constexpr auto kNoteFor = std::chrono::milliseconds(3500);

struct Shown {
    std::string banner;
    std::string box;
    Buttons buttons = BOX_NO_BUTTONS;
    int chosen = 0;
    std::string note;
    Clock::time_point noteUntil;
};

std::mutex g_lock;
Shown g_shown[2];

/* The text in lines of at most maxW pixels at scale s: broken at spaces, a
 * word wider than a line (Japanese has no spaces) between its characters. */
std::vector<std::string> wrap(const std::string &text, float maxW, int s)
{
    std::vector<std::string> words;
    size_t at = 0;
    while (at < text.size()) {
        const size_t sp = text.find(' ', at);
        const std::string w = text.substr(at, sp == std::string::npos ? std::string::npos : sp - at);
        at = sp == std::string::npos ? text.size() : sp + 1;
        if (w.empty())
            continue;
        if (overlay::text_width(w.c_str(), s) <= maxW) {
            words.push_back(w);
            continue;
        }
        std::string piece;                  /* (UTF-8: a character's bytes kept together) */
        for (size_t i = 0; i < w.size();) {
            size_t n = 1;
            const unsigned char c = (unsigned char)w[i];
            if (c >= 0xF0)
                n = 4;
            else if (c >= 0xE0)
                n = 3;
            else if (c >= 0xC0)
                n = 2;
            const std::string ch = w.substr(i, n);
            if (!piece.empty() && overlay::text_width((piece + ch).c_str(), s) > maxW) {
                words.push_back(piece);
                piece.clear();
            }
            piece += ch;
            i += n;
        }
        if (!piece.empty())
            words.push_back(piece);
    }
    std::vector<std::string> lines;
    std::string line;
    for (const std::string &w : words) {
        const std::string next = line.empty() ? w : line + " " + w;
        if (!line.empty() && overlay::text_width(next.c_str(), s) > maxW) {
            lines.push_back(line);
            line = w;
        } else {
            line = next;
        }
    }
    if (!line.empty())
        lines.push_back(line);
    return lines;
}

/* The font's scale for a part h pixels high: a cell about 4.5 % of it (2 in
 * a 360-pixel part, 4 in a 720-pixel one) */
int scale_of(int h)
{
    return std::max(1, (int)((float)h * 0.045f / 9.0f + 0.5f));
}

/* A block of lines centred in the part at height cy (its middle), on a dark
 * back; buttons under it (the lit one bright).  Returns nothing: drawn. */
void block(const Part &pt, float cy, const std::vector<std::string> &lines, Buttons buttons, int chosen,
           uint32_t textColor, int s)
{
    using overlay::rgba;
    const float lineH = 11.0f * (float)s, pad = 6.0f * (float)s;
    std::string names[2];
    int count = 0;
    if (buttons == BOX_CANCEL) {
        names[0] = tr("CANCEL");
        count = 1;
    } else if (buttons == BOX_ACCEPT_DECLINE) {
        names[0] = tr("ACCEPT");
        names[1] = tr("DECLINE");
        count = 2;
    }
    float textW = 0.0f;
    for (const std::string &l : lines)
        textW = std::max(textW, overlay::text_width(l.c_str(), s));
    const float buttonPad = 4.0f * (float)s, buttonGap = 8.0f * (float)s;
    float buttonsW = 0.0f, buttonW[2] = {0.0f, 0.0f};
    for (int b = 0; b < count; b++) {
        buttonW[b] = overlay::text_width(names[b].c_str(), s) + 2.0f * buttonPad;
        buttonsW += buttonW[b] + (b > 0 ? buttonGap : 0.0f);
    }
    const float w = std::min((float)pt.w - 2.0f * (float)s, std::max(textW, buttonsW) + 2.0f * pad);
    const float h = (float)lines.size() * lineH + (count > 0 ? lineH + 4.0f * (float)s : 0.0f) + 2.0f * pad -
                    2.0f * (float)s;
    const float x = (float)pt.x + ((float)pt.w - w) * 0.5f, y = (float)pt.y + cy - h * 0.5f;
    overlay::rect(x, y, w, h, rgba(0, 0, 0, 200));
    overlay::rect(x, y, w, (float)s, rgba(255, 200, 80, 255));
    float ty = y + pad;
    for (const std::string &l : lines) {
        overlay::text((float)pt.x + ((float)pt.w - overlay::text_width(l.c_str(), s)) * 0.5f, ty, s, l.c_str(),
                      textColor);
        ty += lineH;
    }
    if (count == 0)
        return;
    float bx = (float)pt.x + ((float)pt.w - buttonsW) * 0.5f;
    const float by = ty + 2.0f * (float)s;
    for (int b = 0; b < count; b++) {
        const bool lit = b == chosen;
        overlay::rect(bx, by - (float)s, buttonW[b], lineH, lit ? rgba(255, 200, 80, 255) : rgba(70, 70, 70, 230));
        overlay::text(bx + buttonPad, by, s, names[b].c_str(), lit ? rgba(0, 0, 0, 255) : rgba(230, 230, 230, 255));
        bx += buttonW[b] + buttonGap;
    }
}

/* Player p's messages over its part. */
void draw_part(const Part &pt, const Shown &m, bool noteLive)
{
    using overlay::rgba;
    const int s = scale_of(pt.h);
    const float maxW = (float)pt.w * 0.86f;
    if (!m.banner.empty()) {
        const std::vector<std::string> lines = wrap(m.banner, maxW, s);
        const float lineH = 11.0f * (float)s, pad = 3.0f * (float)s;
        const float h = (float)lines.size() * lineH + 2.0f * pad - 2.0f * (float)s;
        overlay::rect((float)pt.x, (float)pt.y, (float)pt.w, h, rgba(0, 0, 0, 180));
        overlay::rect((float)pt.x, (float)pt.y + h, (float)pt.w, (float)s, rgba(255, 200, 80, 255));
        float ty = (float)pt.y + pad;
        for (const std::string &l : lines) {
            overlay::text((float)pt.x + ((float)pt.w - overlay::text_width(l.c_str(), s)) * 0.5f, ty, s, l.c_str(),
                          rgba(255, 220, 140, 255));
            ty += lineH;
        }
    }
    if (!m.box.empty())
        block(pt, (float)pt.h * 0.5f, wrap(m.box, maxW, s), m.buttons, m.chosen, rgba(240, 240, 240, 255), s);
    if (noteLive)
        block(pt, (float)pt.h * 0.74f, wrap(m.note, maxW, s), BOX_NO_BUTTONS, 0, rgba(255, 230, 160, 255), s);
}

} // namespace

void set_banner(int player, const std::string &text)
{
    if (player < 0 || player > 1)
        return;
    std::lock_guard<std::mutex> lock(g_lock);
    g_shown[player].banner = text;
}

void set_box(int player, const std::string &text, Buttons buttons, int chosen)
{
    if (player < 0 || player > 1)
        return;
    std::lock_guard<std::mutex> lock(g_lock);
    g_shown[player].box = text;
    g_shown[player].buttons = buttons;
    g_shown[player].chosen = chosen;
}

void note(int player, const std::string &text)
{
    if (player < 0 || player > 1)
        return;
    std::lock_guard<std::mutex> lock(g_lock);
    g_shown[player].note = text;
    g_shown[player].noteUntil = Clock::now() + kNoteFor;
}

void clear()
{
    std::lock_guard<std::mutex> lock(g_lock);
    g_shown[0] = Shown();
    g_shown[1] = Shown();
}

void present(ID3D11RenderTargetView *bb, const Part parts[2])
{
    Shown m[2];
    {
        std::lock_guard<std::mutex> lock(g_lock);
        m[0] = g_shown[0];
        m[1] = g_shown[1];
    }
    const Clock::time_point now = Clock::now();
    bool live[2], any[2];
    for (int p = 0; p < 2; p++) {
        live[p] = !m[p].note.empty() && now < m[p].noteUntil;
        any[p] = !m[p].banner.empty() || !m[p].box.empty() || live[p];
    }
    /* each screen once: the game window's parts, then the second screen's */
    for (int screen = 0; screen < 2; screen++) {
        bool here = false;
        for (int p = 0; p < 2; p++)
            here = here || (any[p] && parts[p].screen == screen);
        if (!here)
            continue;
        ID3D11RenderTargetView *rtv = screen == 0 ? bb : gpu::screen_backbuffer(1);
        if (rtv == nullptr)
            continue;
        bool open;
        if (screen == 0) {
            open = overlay::begin();
        } else {
            int sw = 0, sh = 0;
            gpu::screen_size(1, &sw, &sh);
            open = overlay::begin_sized(sw, sh);
        }
        if (!open)
            continue;
        for (int p = 0; p < 2; p++)
            if (any[p] && parts[p].screen == screen)
                draw_part(parts[p], m[p], live[p]);
        overlay::end(rtv);
    }
}

std::string debug_text(int player)
{
    if (player < 0 || player > 1)
        return std::string();
    std::lock_guard<std::mutex> lock(g_lock);
    const Shown &m = g_shown[player];
    std::string out;
    if (!m.banner.empty())
        out += "[banner] " + m.banner;
    if (!m.box.empty()) {
        out += (out.empty() ? "" : " ") + std::string("[box] ") + m.box;
        if (m.buttons == BOX_CANCEL)
            out += " (CANCEL)";
        else if (m.buttons == BOX_ACCEPT_DECLINE)
            out += m.chosen == 0 ? " (*ACCEPT* / DECLINE)" : " (ACCEPT / *DECLINE*)";
    }
    if (!m.note.empty() && Clock::now() < m.noteUntil)
        out += (out.empty() ? "" : " ") + std::string("[note] ") + m.note;
    return out;
}

} // namespace coop_osd
