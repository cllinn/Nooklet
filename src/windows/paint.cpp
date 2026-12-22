#include "windows/paint.hpp"
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>

namespace nooklet::win {
namespace gd = Gdiplus;
namespace {
gd::Color rgb(COLORREF value) {
    return gd::Color(255, GetRValue(value), GetGValue(value), GetBValue(value));
}

void roundedPath(gd::GraphicsPath& path, const gd::RectF& r, float radius) {
    auto diameter = std::min({radius * 2, r.Width, r.Height});
    path.AddArc(r.X, r.Y, diameter, diameter, 180, 90);
    path.AddArc(r.GetRight() - diameter, r.Y, diameter, diameter, 270, 90);
    path.AddArc(r.GetRight() - diameter, r.GetBottom() - diameter, diameter, diameter, 0, 90);
    path.AddArc(r.X, r.GetBottom() - diameter, diameter, diameter, 90, 90);
    path.CloseFigure();
}
} // namespace

Fonts::~Fonts() {
    for (auto& pair : cache) DeleteObject(pair.second);
}

HFONT Fonts::get(int size, bool bold) {
    const int key = bold ? -size : size;
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    auto font = CreateFontW(-size, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                            DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
    cache.emplace(key, font);
    return font;
}

Canvas::Canvas(HDC target, Fonts& f, unsigned scale) : dc(target), fonts(f), dpi(scale) {
    SetBkMode(dc, TRANSPARENT);
}

void Canvas::fill(RECT area, COLORREF c) {
    auto d = device(area);
    SetDCBrushColor(dc, c);
    FillRect(dc, &d, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void Canvas::round(RECT area, int radius, COLORREF c, COLORREF border) {
    if (width(area) <= 0 || height(area) <= 0) return;
    auto d = device(area);
    gd::Graphics g(dc);
    g.SetSmoothingMode(gd::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(gd::PixelOffsetModeHalf);
    gd::GraphicsPath path;
    const auto half = border == CLR_INVALID ? 0.0f : 0.5f;
    roundedPath(path, gd::RectF(d.left + half, d.top + half, width(d) - 2*half, height(d) - 2*half),
                static_cast<float>(p(radius)));
    if (c != CLR_INVALID) {
        gd::SolidBrush brush(rgb(c));
        g.FillPath(&brush, &path);
    }
    if (border != CLR_INVALID) {
        gd::Pen pen(rgb(border));
        g.DrawPath(&pen, &path);
    }
}

void Canvas::circle(int cx, int cy, int radius, COLORREF c, bool solid, float weight) {
    gd::Graphics g(dc);
    g.SetSmoothingMode(gd::SmoothingModeAntiAlias);
    const auto r = p(radius);
    const gd::Rect box{p(cx) - r, p(cy) - r, 2*r, 2*r};
    if (solid) {
        gd::SolidBrush b(rgb(c));
        g.FillEllipse(&b, box);
    } else {
        gd::Pen pen(rgb(c), weight * dpi / 96.f);
        g.DrawEllipse(&pen, box);
    }
}

void Canvas::line(int x1, int y1, int x2, int y2, COLORREF c) {
    auto old = SelectObject(dc, GetStockObject(DC_PEN));
    SetDCPenColor(dc, c);
    MoveToEx(dc, p(x1), p(y1), nullptr);
    LineTo(dc, p(x2), p(y2));
    SelectObject(dc, old);
}

void Canvas::icon(Icon symbol, int cx, int cy, COLORREF c, int size, float weight) {
    gd::Graphics g(dc);
    g.SetSmoothingMode(gd::SmoothingModeAntiAlias);
    const auto scale = p(size) / 20.0f;
    g.TranslateTransform(p(cx) - 10 * scale, p(cy) - 10 * scale);
    g.ScaleTransform(scale, scale);
    gd::Pen pen(rgb(c), weight);
    pen.SetLineJoin(gd::LineJoinRound);
    pen.SetStartCap(gd::LineCapRound);
    pen.SetEndCap(gd::LineCapRound);
    auto stroke = [&](std::initializer_list<gd::Point> points) {
        g.DrawLines(&pen, points.begin(), static_cast<int>(points.size()));
    };
    auto segment = [&](int x1,int y1,int x2,int y2) { g.DrawLine(&pen,x1,y1,x2,y2); };
    switch (symbol) {
    case Icon::pin:
        stroke({{7,3},{16,12},{14,12},{11,15},{10,18},{2,10},{5,9},{8,6},{7,3}});
        segment(6,14,2,18);
        break;
    case Icon::sliders:
        segment(2,6,5,6); segment(9,6,18,6); g.DrawEllipse(&pen,5,4,4,4);
        segment(2,14,11,14); segment(15,14,18,14); g.DrawEllipse(&pen,11,12,4,4);
        break;
    case Icon::close:
        segment(4,4,16,16); segment(4,16,16,4);
        break;
    case Icon::add:
        segment(3,10,17,10); segment(10,3,10,17);
        break;
    case Icon::check:
        stroke({{3,10},{8,15},{17,5}});
        break;
    case Icon::back:
        stroke({{10,3},{3,10},{10,17}}); segment(3,10,17,10);
        break;
    case Icon::forward:
        stroke({{7,4},{13,10},{7,16}});
        break;
    case Icon::previous:
        stroke({{13,4},{7,10},{13,16}});
        break;
    case Icon::calendar:
        stroke({{2,4},{18,4},{18,18},{2,18},{2,4}});
        segment(6,2,6,6); segment(14,2,14,6); segment(2,9,18,9);
        segment(6,13,7,13); segment(11,13,12,13);
        break;
    case Icon::archive:
        stroke({{2,3},{18,3},{18,7},{2,7},{2,3}});
        stroke({{4,7},{4,16},{16,16},{16,7}}); segment(8,10,12,10);
        break;
    case Icon::quiet:
        stroke({{5,9},{5,11},{3,14},{13,14}});
        stroke({{8,4},{10,3},{13,4},{15,7},{15,11}});
        segment(9,17,11,17); segment(2,2,18,18);
        break;
    case Icon::mark: {
        // A folded corner and check share a single continuous edge.
        gd::GraphicsPath path;
        path.AddLine(3,13,3,6); path.AddArc(3,2,8,8,180,90);
        path.AddLine(7,2,14,2); path.AddArc(12,2,6,6,270,90);
        path.AddLine(18,5,18,10); path.AddLine(18,10,10,18); path.AddLine(10,18,7,18);
        path.AddArc(3,10,8,8,90,90); path.CloseFigure();
        g.DrawPath(&pen, &path);
        stroke({{7,9},{10,12},{14,8}});
        break;
    }
    case Icon::list:
        for (int y : {4,10,16}) { segment(3,y,4,y); segment(8,y,17,y); }
        break;
    case Icon::undo:
        stroke({{7,3},{2,8},{7,13}}); segment(2,8,12,8);
        g.DrawArc(&pen,8,8,9,9,270,180);
        break;
    }
}

int Canvas::measure(std::wstring_view s, int size, bool bold) {
    auto old = SelectObject(dc, fonts.get(p(size), bold));
    SIZE extent{};
    GetTextExtentPoint32W(dc, s.data(), static_cast<int>(s.size()), &extent);
    SelectObject(dc, old);
    return static_cast<int>(std::ceil(extent.cx * 96.0 / dpi));
}

void Canvas::label(std::wstring_view s, RECT r, int size, COLORREF c, bool bold, UINT align) {
    if (s.empty() || width(r) <= 0 || height(r) <= 0) return;
    auto old = SelectObject(dc, fonts.get(p(size), bold));
    auto box = device(r);
    SetTextColor(dc, c);
    DrawTextW(dc, s.data(), static_cast<int>(s.size()), &box,
              DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | align);
    SelectObject(dc, old);
}

void Canvas::paragraph(std::wstring_view s, RECT r, int size) {
    auto old = SelectObject(dc, fonts.get(p(size), false));
    auto box = device(r);
    SetTextColor(dc, color::ink);
    DrawTextW(dc, s.data(), static_cast<int>(s.size()), &box,
              DT_NOPREFIX | DT_WORDBREAK | DT_END_ELLIPSIS | DT_EDITCONTROL);
    SelectObject(dc, old);
}

int Canvas::clip(RECT area) {
    int saved = SaveDC(dc);
    auto r = device(area);
    IntersectClipRect(dc, r.left, r.top, r.right, r.bottom);
    return saved;
}
} // namespace nooklet::win
