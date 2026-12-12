/* dealer_addon_preview.cpp - the Dealer add-ons page's pictures of an
 * add-on as the game shows it (dealer_addon_preview.h).  No original: new
 * PC code (2026-12-08, ROADMAP 134). */
#include "modtools/dealer_addon_preview.h"

#include <objbase.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cwchar>

namespace dealer_addon_preview {
namespace {

constexpr int kScreenW = 640, kScreenH = 448;

/* ---- the places and colours of the discs' layouts (menu/US/gt_mode301.pmb,
 * gt_mode201.pmb), in screen pixels from the top left (a layout's rect is
 * measured up from the screen's bottom: menu_layouts.md) ---- */

/* a region's page (cd/cd_bel ...) */
constexpr uint32_t kBase[4] = {0x0A3D28, 0x0B6941, 0x02522F, 0x020804};   /* "base": its corners TL TR BL BR */
constexpr RECT kBar = {20, 336, 620, 392};                                 /* "bar_info" #0000007F */
constexpr int kBarAlpha = 0x7F;
constexpr RECT kName = {20, 336, 620, 360};                                /* "text1" sw_16#1 #FFBC00, centred */
constexpr uint32_t kNameColor = 0xFFBC00;
constexpr RECT kText = {20, 360, 620, 392};                                /* "md_1" sw_16#1*80 #CCCCCC, scrolls */
constexpr uint32_t kTextColor = 0xCCCCCC;
constexpr RECT kFlag = {30, 348, 70, 380};                                 /* "flag" */
constexpr RECT kLogo = {72, 111, 547, 301};                                /* "logo1" #B1B1B1FF */
constexpr int kLogoTint = 0xB1;
/* the strip "menu" (20 118 600 28): its centre; the buttons 51 x 27, 4
 * apart, #4D4D4DFF unless focused, frame shadow (8 wide) */
constexpr float kMenuX = 320.0f, kMenuY = 316.0f;
constexpr int kButtonW = 51, kButtonH = 27, kButtonGap = 4, kButtonTint = 0x4D, kShadow = 8;
/* the discs' emblems' grey, as a game's button stands for one */
constexpr int kGameButtonGrey = 0xB4;

/* the dealers' first screen (cd/cd): a row - the flag 40 x 32 at x 77, the
 * name 56 x 32 at x 128 (#A39A80FF; #FF8F00FF focused); behind, the panel's
 * green (bg, bg1, bg2 #04624648: its colour on the screen) */
constexpr int kRowFlagX = 0, kRowNameX = 51, kRowW = 107, kRowH = 32, kFlagW = 40, kNameW = 56;
constexpr uint32_t kRowTint = 0xA39A80, kRowPanel = 0x066048;
constexpr int kRowMargin = 12, kRowScale = 4;

/* the tune shop (gt_mode201.pmb): the logo 300 x 100 as it is ("tuner_logo"
 * 171 316 300 100; the layer "hidden"'s records have no colour), behind it
 * the page's blue (its picture's colours there) */
constexpr int kTunerW = 300, kTunerH = 100, kTunerMargin = 20, kTunerScale = 2;
constexpr uint32_t kTunerTop = 0x2C3D59, kTunerBottom = 0x14264A;

/* PC (2026-12-11, ROADMAP 153): the wheel shop (gt_mode610.pmb) */
/* the shop's picture behind ("bg", a picture of the game's): its colours at
 * its corners (TL TR BL BR) */
constexpr uint32_t kShopBack[4] = {0xA0702C, 0x946238, 0x9A4C70, 0x3C3E8C};
/* at/ws/ws: the strip "menu" (20 97 600 26), the bar "menu1" (20 61 600 26:
 * black) with the name (text<n>, sw_16#1), the logo (logo<n> 77 162 480 144) */
constexpr RECT kMakersStrip = {20, 325, 620, 351};
constexpr int kMakerButtonW = 100, kMakerButtonH = 26;
constexpr RECT kMakersBar = {20, 361, 620, 387};
constexpr uint32_t kMakersNameColor = 0xD8D8D8;
constexpr RECT kMakersLogo = {77, 142, 557, 286};
/* a maker's page: the strip "menu_wheel_shop" (20 124 600 52), the bar
 * "price_bar" (20 60 600 52: black), "maker_name" (0 92 640 20, sw_16#1),
 * "cr" (236 60 32 32), "wheel_price" (268 60 128 32, sw_20#1) */
constexpr RECT kWheelStrip = {20, 272, 620, 324};
constexpr int kWheelButtonW = 52, kWheelButtonH = 52;
constexpr RECT kPriceBar = {20, 336, 620, 388};
constexpr RECT kMakerName = {0, 336, 640, 356};
constexpr uint32_t kMakerNameColor = 0xFFD200;
constexpr RECT kCr = {236, 356, 268, 388};
constexpr RECT kPrice = {276, 356, 396, 388};
constexpr uint32_t kPriceColor = 0xE0E0E0;
/* the buttons 4 apart; the focused one lighter (the focus over it: white,
 * about a third); the game's pictures' grey; the frame's shadow */
constexpr int kShopGap = 4, kFocusAlpha = 0x50, kShopShadow = 3;
constexpr uint32_t kShopGameGrey = 0x6A6A6A, kShopNoPicture = 0x202020;

/* ---- pictures --------------------------------------------------------------------------- */

struct Wic {
    IWICImagingFactory *f = nullptr;
    Wic()
    {
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))))
            f = nullptr;
    }
    ~Wic()
    {
        if (f != nullptr)
            f->Release();
    }
    Wic(const Wic &) = delete;
    Wic &operator=(const Wic &) = delete;
};

/* A PNG file scaled to w x h (its whole picture over the box, as the game
 * draws a record's picture over its rect): premultiplied BGRA.  Made
 * smaller: Fant's averaging; else linear, as the game's filtering. */
bool load(Wic &wic, const std::wstring &path, int w, int h, std::vector<uint32_t> *out)
{
    out->clear();
    if (wic.f == nullptr || path.empty() || w <= 0 || h <= 0)
        return false;
    IWICBitmapDecoder *decoder = nullptr;
    IWICBitmapFrameDecode *frame = nullptr;
    IWICFormatConverter *conv = nullptr;
    IWICBitmapScaler *scaler = nullptr;
    UINT sw = 0, sh = 0;
    std::vector<uint32_t> px((size_t)w * h, 0);
    bool ok = SUCCEEDED(wic.f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                         WICDecodeMetadataCacheOnDemand, &decoder)) &&
              SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&sw, &sh)) && sw > 0 && sh > 0 &&
              SUCCEEDED(wic.f->CreateFormatConverter(&conv)) &&
              SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                         WICBitmapPaletteTypeCustom));
    if (ok) {
        const bool smaller = (int)sw > w || (int)sh > h;
        ok = SUCCEEDED(wic.f->CreateBitmapScaler(&scaler)) &&
             SUCCEEDED(scaler->Initialize(conv, (UINT)w, (UINT)h,
                                          smaller ? WICBitmapInterpolationModeFant : WICBitmapInterpolationModeLinear)) &&
             SUCCEEDED(scaler->CopyPixels(nullptr, (UINT)w * 4, (UINT)(w * h * 4), (BYTE *)px.data()));
    }
    for (IUnknown *u : {(IUnknown *)scaler, (IUnknown *)conv, (IUnknown *)frame, (IUnknown *)decoder})
        if (u != nullptr)
            u->Release();
    if (ok)
        out->swap(px);
    return ok;
}

int red(uint32_t c) { return (int)((c >> 16) & 0xFF); }
int green(uint32_t c) { return (int)((c >> 8) & 0xFF); }
int blue(uint32_t c) { return (int)(c & 0xFF); }

uint32_t rgb(float r, float g, float b)
{
    auto ch = [](float v) { return (uint32_t)std::min(255.0f, std::max(0.0f, v + 0.5f)); };
    return 0xFF000000u | (ch(r) << 16) | (ch(g) << 8) | ch(b);
}

/* The picture being drawn: opaque pixels (a DIB section's, for its texts). */
struct Canvas {
    uint32_t *px = nullptr;
    int w = 0, h = 0;

    void fill(uint32_t color)
    {
        std::fill(px, px + (size_t)w * h, 0xFF000000u | color);
    }
    /* a top-to-bottom blend of two colours */
    void gradient(uint32_t top, uint32_t bottom)
    {
        for (int y = 0; y < h; y++) {
            const float t = (y + 0.5f) / (float)h;
            const uint32_t c = rgb(red(top) + (red(bottom) - red(top)) * t, green(top) + (green(bottom) - green(top)) * t,
                                   blue(top) + (blue(bottom) - blue(top)) * t);
            std::fill(px + (size_t)y * w, px + (size_t)(y + 1) * w, c);
        }
    }
    /* a quad of four corners' colours (TL TR BL BR), as the GS fills its
     * strip: the triangles TL TR BL and TR BL BR */
    void corners(const uint32_t c[4])
    {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                const float u = (x + 0.5f) / (float)w, v = (y + 0.5f) / (float)h;
                float k[4];
                if (u + v <= 1.0f) {
                    k[0] = 1.0f - u - v; k[1] = u; k[2] = v; k[3] = 0.0f;
                } else {
                    k[0] = 0.0f; k[1] = 1.0f - v; k[2] = 1.0f - u; k[3] = u + v - 1.0f;
                }
                float r = 0, g = 0, b = 0;
                for (int i = 0; i < 4; i++) {
                    r += red(c[i]) * k[i];
                    g += green(c[i]) * k[i];
                    b += blue(c[i]) * k[i];
                }
                px[(size_t)y * w + x] = rgb(r, g, b);
            }
    }
    /* a colour over the box, at alpha a (0..255) */
    void box(const RECT &r, uint32_t color, int a)
    {
        const float k = a / 255.0f;
        for (int y = std::max(0, (int)r.top); y < std::min(h, (int)r.bottom); y++)
            for (int x = std::max(0, (int)r.left); x < std::min(w, (int)r.right); x++) {
                uint32_t &d = px[(size_t)y * w + x];
                d = rgb(red(d) + (red(color) - red(d)) * k, green(d) + (green(color) - green(d)) * k,
                        blue(d) + (blue(color) - blue(d)) * k);
            }
    }
    /* premultiplied pixels sw x sh at (x, y), times tint (r g b / 255; a the
     * alpha's, 0..255) */
    void over(int x, int y, const std::vector<uint32_t> &src, int sw, int sh, uint32_t tint, int ta)
    {
        if (src.size() < (size_t)sw * sh)
            return;
        const float tr = red(tint) / 255.0f, tg = green(tint) / 255.0f, tb = blue(tint) / 255.0f, tk = ta / 255.0f;
        for (int j = 0; j < sh; j++) {
            const int dy = y + j;
            if (dy < 0 || dy >= h)
                continue;
            for (int i = 0; i < sw; i++) {
                const int dx = x + i;
                if (dx < 0 || dx >= w)
                    continue;
                const uint32_t s = src[(size_t)j * sw + i];
                const float a = (s >> 24) / 255.0f * tk;
                if (a <= 0.0f)
                    continue;
                uint32_t &d = px[(size_t)dy * w + dx];
                d = rgb(red(s) * tr * tk + red(d) * (1.0f - a), green(s) * tg * tk + green(d) * (1.0f - a),
                        blue(s) * tb * tk + blue(d) * (1.0f - a));
            }
        }
    }
    /* The shadow of the box x0..x1, y0..y1 (T256 Rectangle::drawShadow): an
     * 8-vertex strip `size' wide along its bottom and right edges, white at
     * full alpha on the edges, none outwards, subtracted. */
    void shadow(float x0, float y0, float x1, float y1, float size)
    {
        const float v[8][3] = {{x0, y1, 0},          {x0 + size, y1, 1},        {x0, y1 + size, 0},
                               {x1, y1, 1},          {x1 + size, y1 + size, 0}, {x1, y0 + size, 1},
                               {x1 + size, y0, 0},   {x1, y0, 0}};
        for (int t = 0; t < 6; t++) {
            const float *a = v[t], *b = v[t + 1], *c = v[t + 2];
            const float area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
            if (std::fabs(area) < 1e-6f)
                continue;
            const int left = std::max(0, (int)std::floor(std::min({a[0], b[0], c[0]})));
            const int right = std::min(w - 1, (int)std::ceil(std::max({a[0], b[0], c[0]})));
            const int top = std::max(0, (int)std::floor(std::min({a[1], b[1], c[1]})));
            const int bottom = std::min(h - 1, (int)std::ceil(std::max({a[1], b[1], c[1]})));
            for (int y = top; y <= bottom; y++)
                for (int x = left; x <= right; x++) {
                    const float qx = x + 0.5f, qy = y + 0.5f;
                    const float wa = ((b[0] - qx) * (c[1] - qy) - (b[1] - qy) * (c[0] - qx)) / area;
                    const float wb = ((c[0] - qx) * (a[1] - qy) - (c[1] - qy) * (a[0] - qx)) / area;
                    const float wc = 1.0f - wa - wb;
                    if (wa < 0.0f || wb < 0.0f || wc < 0.0f)
                        continue;
                    const float k = (wa * a[2] + wb * b[2] + wc * c[2]) * 255.0f;
                    uint32_t &d = px[(size_t)y * w + x];
                    d = rgb(red(d) - k, green(d) - k, blue(d) - k);
                }
        }
    }
};

/* A DIB section w x h to draw in (its pixels the canvas', GDI's texts over
 * them). */
struct Dib {
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ old = nullptr;
    Canvas c;

    Dib(int w, int h)
    {
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;         /* top-down */
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        void *bits = nullptr;
        dc = CreateCompatibleDC(nullptr);
        bmp = dc != nullptr ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
        if (bmp == nullptr || bits == nullptr)
            return;
        old = SelectObject(dc, bmp);
        c.px = (uint32_t *)bits;
        c.w = w;
        c.h = h;
    }
    ~Dib()
    {
        if (old != nullptr)
            SelectObject(dc, old);
        if (bmp != nullptr)
            DeleteObject(bmp);
        if (dc != nullptr)
            DeleteDC(dc);
    }
    Dib(const Dib &) = delete;
    Dib &operator=(const Dib &) = delete;

    bool ok() const { return c.px != nullptr; }

    Image image() const
    {
        Image out;
        if (!ok())
            return out;
        GdiFlush();
        out.w = c.w;
        out.h = c.h;
        out.px.assign(c.px, c.px + (size_t)c.w * c.h);
        for (uint32_t &p : out.px)
            p |= 0xFF000000u;               /* (GDI's text leaves alpha 0) */
        return out;
    }
};

/* ---- texts ---------------------------------------------------------------------------- */

int CALLBACK found_face(const LOGFONTW *, const TEXTMETRICW *, DWORD, LPARAM found)
{
    *(bool *)found = true;
    return 0;
}

bool has_face(HDC dc, const wchar_t *face)
{
    LOGFONTW lf = {};
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy_s(lf.lfFaceName, face, _TRUNCATE);
    bool found = false;
    EnumFontFamiliesExW(dc, &lf, found_face, (LPARAM)&found, 0);
    return found;
}

/* The game's menu fonts (sw_16: a narrow, heavy sans) as near as Windows
 * has: Bahnschrift's condensed faces (Windows 10 on), else Arial Narrow,
 * else Arial narrowed. */
HFONT menu_font(HDC dc, int height, int weight)
{
    LOGFONTW lf = {};
    lf.lfHeight = -height;
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfOutPrecision = OUT_TT_PRECIS;
    lf.lfQuality = ANTIALIASED_QUALITY;
    static const wchar_t *const kFaces[] = {L"Bahnschrift Condensed", L"Arial Narrow"};
    for (const wchar_t *f : kFaces)
        if (has_face(dc, f)) {
            wcsncpy_s(lf.lfFaceName, f, _TRUNCATE);
            return CreateFontIndirectW(&lf);
        }
    wcsncpy_s(lf.lfFaceName, L"Arial", _TRUNCATE);
    lf.lfWidth = height * 2 / 5;
    return CreateFontIndirectW(&lf);
}

void text(HDC dc, const std::wstring &s, RECT r, uint32_t color, int height, int weight, UINT align)
{
    if (s.empty())
        return;
    HFONT f = menu_font(dc, height, weight);
    HGDIOBJ old = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(red(color), green(color), blue(color)));
    DrawTextW(dc, s.c_str(), (int)s.size(), &r, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(f);
}

/* One line: line ends and tabs as spaces, as the game's scrolling line. */
std::wstring one_line(const std::wstring &s)
{
    std::wstring out;
    for (wchar_t c : s)
        out += (c == L'\r' || c == L'\n' || c == L'\t') ? L' ' : c;
    const size_t a = out.find_first_not_of(L' ');
    return a == std::wstring::npos ? std::wstring() : out.substr(a);
}

int width_of(const RECT &r) { return (int)(r.right - r.left); }
int height_of(const RECT &r) { return (int)(r.bottom - r.top); }

/* a picture file drawn over the box (nothing when it cannot be read) */
bool put(Wic &wic, Canvas &c, const std::wstring &path, int x, int y, int w, int h, uint32_t tint, int ta)
{
    std::vector<uint32_t> px;
    if (!load(wic, path, w, h, &px))
        return false;
    c.over(x, y, px, w, h, tint, ta);
    return true;
}

/* PC (2026-12-11, ROADMAP 153): `r' cut to the columns left .. right */
RECT clip_x(RECT r, int left, int right)
{
    r.left = std::max((int)r.left, left);
    r.right = std::min((int)r.right, right);
    if (r.right < r.left)
        r.right = r.left;
    return r;
}

/* A strip of the wheel shop's buttons (w x h, kShopGap apart, from the
 * strip's left), scrolled as the game's list is when its focus has come
 * there from the left: not at all while the focused one is in the strip,
 * else by pixels until the focused one ends at the strip's right (the first
 * ones cut) - each clipped to the strip (the list's own clipping).  centre:
 * all of them centred when they fit (a maker's page's wheels). */
void shop_strip(Wic &wic, Canvas &c, const RECT &strip, int bw, int bh, const std::vector<ShopButton> &buttons,
                bool centre)
{
    const int n = (int)buttons.size();
    int focused = 0;
    for (int i = 0; i < n; i++)
        if (buttons[(size_t)i].focused)
            focused = i;
    const int all = n * (bw + kShopGap) - kShopGap;
    int scroll = std::max(0, (focused + 1) * (bw + kShopGap) - kShopGap - width_of(strip));
    if (centre && all <= width_of(strip))
        scroll = -(width_of(strip) - all) / 2;
    for (int i = 0; i < n; i++) {
        const ShopButton &b = buttons[(size_t)i];
        const int left = (int)strip.left + i * (bw + kShopGap) - scroll;
        if (left + bw <= strip.left)
            continue;
        if (left >= strip.right)
            break;
        const RECT whole = {left, (int)strip.top, left + bw, (int)strip.top + bh};
        const RECT box = clip_x(whole, (int)strip.left, (int)strip.right);
        if (b.game) {
            c.box(box, kShopGameGrey, 255);
        } else {
            std::vector<uint32_t> px;
            if (load(wic, b.picture, bw, bh, &px)) {
                /* (its columns in the strip alone) */
                const int skip = (int)(box.left - whole.left), cw = width_of(box);
                std::vector<uint32_t> part((size_t)cw * bh);
                for (int y = 0; y < bh; y++)
                    for (int x = 0; x < cw; x++)
                        part[(size_t)y * cw + x] = px[(size_t)y * bw + skip + x];
                c.over((int)box.left, (int)box.top, part, cw, bh, 0xFFFFFF, 255);
            } else {
                c.box(box, kShopNoPicture, 0x80);   /* (no picture: the frame alone) */
            }
        }
        if (b.focused)
            c.box(box, 0xFFFFFF, kFocusAlpha);
        if (whole.left >= strip.left && whole.right <= strip.right)
            c.shadow((float)whole.left, (float)whole.top, (float)whole.right, (float)whole.bottom, (float)kShopShadow);
    }
}

} // namespace

Image dealer_screen(const DealerScreen &d)
{
    Wic wic;
    Dib dib(kScreenW, kScreenH);
    if (!dib.ok())
        return Image();
    Canvas &c = dib.c;
    /* the layers by their depth: base 1, the backdrop 2, (the frame 5), the
     * bar 30, the scrolling text 31, the name 33, the buttons and the logo 39,
     * the flag 60, (the title 60.001) */
    c.corners(kBase);
    put(wic, c, d.backdrop, 0, 0, kScreenW, kScreenH, 0xFFFFFF, 255);
    c.box(kBar, 0x000000, kBarAlpha);
    text(dib.dc, one_line(d.text), kText, kTextColor, 14, FW_SEMIBOLD, DT_LEFT);
    text(dib.dc, d.name, kName, kNameColor, 21, FW_BOLD, DT_CENTER);
    GdiFlush();
    const int n = (int)d.buttons.size();
    const float all = (float)(n * kButtonW + std::max(0, n - 1) * kButtonGap);
    const int top = (int)std::lround(kMenuY - kButtonH * 0.5f);
    for (int i = 0; i < n; i++) {
        const Button &b = d.buttons[(size_t)i];
        const int left = (int)std::lround(kMenuX - all * 0.5f + i * (kButtonW + kButtonGap));
        const uint32_t tint = b.focused ? 0xFFFFFF : (uint32_t)(kButtonTint * 0x10101);
        const RECT box = {left, top, left + kButtonW, top + kButtonH};
        if (b.game)
            c.box(box, (uint32_t)((kGameButtonGrey * kButtonTint / 255) * 0x10101), 255);
        else if (!put(wic, c, b.emblem, left, top, kButtonW, kButtonH, tint, 255))
            c.box(box, tint, 255);          /* (no picture: the record's colour alone) */
        c.shadow((float)left, (float)top, (float)(left + kButtonW), (float)(top + kButtonH), (float)kShadow);
    }
    put(wic, c, d.logo, kLogo.left, kLogo.top, width_of(kLogo), height_of(kLogo), (uint32_t)(kLogoTint * 0x10101), 255);
    if (d.gameFlag)
        c.box(kFlag, (uint32_t)((kGameButtonGrey * kButtonTint / 255) * 0x10101), 255);
    else
        put(wic, c, d.flag, kFlag.left, kFlag.top, width_of(kFlag), height_of(kFlag), 0xFFFFFF, 255);
    return dib.image();
}

Image region_row(const std::wstring &flag, const std::wstring &name)
{
    Wic wic;
    const int s = kRowScale, m = kRowMargin;
    Dib dib((kRowW + 2 * m) * s, (kRowH + 2 * m) * s);
    if (!dib.ok())
        return Image();
    dib.c.fill(kRowPanel);
    put(wic, dib.c, flag, (m + kRowFlagX) * s, m * s, kFlagW * s, kRowH * s, 0xFFFFFF, 255);
    put(wic, dib.c, name, (m + kRowNameX) * s, m * s, kNameW * s, kRowH * s, kRowTint, 255);
    return dib.image();
}

Image tuner_logo(const std::wstring &logo)
{
    Wic wic;
    const int s = kTunerScale, m = kTunerMargin;
    Dib dib((kTunerW + 2 * m) * s, (kTunerH + 2 * m) * s);
    if (!dib.ok())
        return Image();
    dib.c.gradient(kTunerTop, kTunerBottom);
    put(wic, dib.c, logo, m * s, m * s, kTunerW * s, kTunerH * s, 0xFFFFFF, 255);
    return dib.image();
}

/* PC (2026-12-11, ROADMAP 153) */
Image wheel_makers(const WheelMakers &s)
{
    Wic wic;
    Dib dib(kScreenW, kScreenH);
    if (!dib.ok())
        return Image();
    Canvas &c = dib.c;
    /* by depth: the picture 1, the strip and the bar 16, the name 17, the logo 16 */
    c.corners(kShopBack);
    put(wic, c, s.logo, kMakersLogo.left, kMakersLogo.top, width_of(kMakersLogo), height_of(kMakersLogo), 0xFFFFFF,
        255);
    c.box(kMakersBar, 0x000000, 255);
    text(dib.dc, s.name, kMakersBar, kMakersNameColor, 20, FW_BOLD, DT_CENTER);
    GdiFlush();
    shop_strip(wic, c, kMakersStrip, kMakerButtonW, kMakerButtonH, s.buttons, false);
    return dib.image();
}

Image wheel_page(const WheelPage &s)
{
    Wic wic;
    Dib dib(kScreenW, kScreenH);
    if (!dib.ok())
        return Image();
    Canvas &c = dib.c;
    /* by depth: the picture 1, (the car 2), the strip 8, the bar 24, the Cr.
     * 32, the price 33, the name 41 */
    c.corners(kShopBack);
    shop_strip(wic, c, kWheelStrip, kWheelButtonW, kWheelButtonH, s.buttons, true);
    c.box(kPriceBar, 0x000000, 255);
    {
        /* "Cr." in its grey disc */
        HBRUSH disc = CreateSolidBrush(RGB(0xC8, 0xC8, 0xC8));
        HGDIOBJ oldBrush = SelectObject(dib.dc, disc);
        HGDIOBJ oldPen = SelectObject(dib.dc, GetStockObject(NULL_PEN));
        Ellipse(dib.dc, kCr.left + 3, kCr.top + 3, kCr.right - 3, kCr.bottom - 3);
        SelectObject(dib.dc, oldPen);
        SelectObject(dib.dc, oldBrush);
        DeleteObject(disc);
    }
    text(dib.dc, L"Cr.", kCr, 0x202020, 14, FW_BOLD, DT_CENTER);
    text(dib.dc, std::to_wstring(s.price), kPrice, kPriceColor, 26, FW_BOLD, DT_LEFT);
    text(dib.dc, s.name, kMakerName, kMakerNameColor, 18, FW_BOLD, DT_CENTER);
    return dib.image();
}

void paint(HDC dc, const RECT &r, const Image &img, HBRUSH bg)
{
    const int rw = width_of(r), rh = height_of(r);
    if (img.w <= 0 || img.h <= 0 || rw <= 0 || rh <= 0 || img.px.size() < (size_t)img.w * img.h) {
        FillRect(dc, &r, bg);
        return;
    }
    const double shownH = img.h * kLineAspect;
    const double k = std::min(rw / (double)img.w, rh / shownH);
    const int w = std::max(1, (int)std::lround(img.w * k)), h = std::max(1, (int)std::lround(shownH * k));
    const int x = (int)r.left + (rw - w) / 2, y = (int)r.top + (rh - h) / 2;
    const int saved = SaveDC(dc);
    ExcludeClipRect(dc, x, y, x + w, y + h);
    FillRect(dc, &r, bg);
    RestoreDC(dc, saved);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = img.w;
    bi.bmiHeader.biHeight = -img.h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchDIBits(dc, x, y, w, h, 0, 0, img.w, img.h, img.px.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
}

} // namespace dealer_addon_preview
