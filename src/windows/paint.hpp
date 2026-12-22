#pragma once
#include "windows/geometry.hpp"
#include <map>
#include <string_view>

namespace nooklet::win {
namespace color {
constexpr COLORREF ink = RGB(30,30,30), paper = RGB(255,255,255);
constexpr COLORREF secondary = RGB(104,105,108), dim = RGB(141,142,145);
constexpr COLORREF hover = RGB(245,245,245), line = RGB(234,234,234), stroke = RGB(219,219,219);
constexpr COLORREF blush = RGB(254,236,235), rose = RGB(177,59,51), red = RGB(219,85,77);
constexpr COLORREF cream = RGB(255,247,222), brown = RGB(139,96,11), yellow = RGB(224,165,35);
}

enum class Icon { pin, sliders, close, add, check, back, forward, archive, quiet, mark, list, undo, calendar, previous };
class Fonts {
    std::map<int, HFONT> cache;
public:
    Fonts() = default;
    Fonts(const Fonts&) = delete;
    Fonts& operator=(const Fonts&) = delete;
    ~Fonts();
    HFONT get(int size, bool bold);
};

// Layout is in 96 dpi units. Text is rasterized at device resolution.
class Canvas {
    HDC dc;
    Fonts& fonts;
    unsigned dpi;
public:
    Canvas(HDC target, Fonts& f, unsigned scale);
    int p(int value) const { return px(value, dpi); }
    RECT device(RECT r) const { return {p(r.left), p(r.top), p(r.right), p(r.bottom)}; }
    void fill(RECT area, COLORREF color);
    void round(RECT area, int radius, COLORREF color, COLORREF border = CLR_INVALID);
    void icon(Icon icon, int cx, int cy, COLORREF color, int size = 18, float weight = 1.5f);
    void line(int x1, int y1, int x2, int y2, COLORREF color);
    int measure(std::wstring_view text, int size, bool bold = false);
    void label(std::wstring_view text, RECT r, int size, COLORREF color = color::ink,
               bool bold = false, UINT align = DT_LEFT);
    void paragraph(std::wstring_view text, RECT r, int size);
    void circle(int cx, int cy, int radius, COLORREF ink, bool solid = false, float weight = 1.5f);
    int clip(RECT area);
    void unclip(int saved) { RestoreDC(dc, saved); }
};
} // namespace nooklet::win
