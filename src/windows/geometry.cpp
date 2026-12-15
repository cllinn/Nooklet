#include "windows/geometry.hpp"
#include <shellscalingapi.h>
#include <algorithm>
#include <sstream>

namespace nooklet::win {
RECT workArea(RECT box) {
    MONITORINFO mi{sizeof(MONITORINFO)};
    if (GetMonitorInfoW(MonitorFromRect(&box, MONITOR_DEFAULTTONEAREST), &mi)) return mi.rcWork;
    RECT b{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &b, 0);
    return b;
}

unsigned monitorDpi(RECT box) {
    UINT x{}, y{};
    if (SUCCEEDED(GetDpiForMonitor(MonitorFromRect(&box, MONITOR_DEFAULTTONEAREST),
                                   MDT_EFFECTIVE_DPI, &x, &y))) return x;
    return GetDpiForSystem();
}

Edge detectEdge(RECT b, RECT area, int tolerance) {
    // Passing the edge with a grabbed title bar should also count as docking.
    struct Choice { int gap; Edge edge; };
    const Choice choices[] = {{b.left - area.left, Edge::left}, {area.right - b.right, Edge::right},
                              {b.top - area.top, Edge::top}};
    Choice best{tolerance + 1, Edge::floating};
    for (auto c : choices) if (c.gap < best.gap) best = c;
    return best.edge;
}

RECT fit(RECT b, RECT area, Edge edge) {
    auto w = std::min(width(b), width(area)), h = std::min(height(b), height(area));
    auto x = std::clamp(b.left, area.left, area.right - w);
    auto y = std::clamp(b.top, area.top, area.bottom - h);
    if (edge == Edge::left) x = area.left;
    if (edge == Edge::right) x = area.right - w;
    if (edge == Edge::top) y = area.top;
    return rect(x, y, w, h);
}

RECT handleBox(RECT full, Edge edge, unsigned dpi) {
    const auto thin = px(10, dpi);
    const auto length = px(74, dpi);
    if (edge == Edge::top)
        return rect(full.left + (width(full) - length) / 2, full.top, length, thin);
    return rect(edge == Edge::left ? full.left : full.right - thin,
                full.top + (height(full) - length) / 2, thin, length);
}

Placement restorePlacement(const std::string& state) {
    std::istringstream input(state);
    Placement place;
    int x{}, y{}, w{}, h{}, e{};
    if (input >> x >> y >> w >> h >> place.dpi >> e >> place.pinned &&
        x >= -100000 && x <= 100000 && y >= -100000 && y <= 100000 &&
        w > 0 && w < 100000 && h > 0 && h < 100000 && place.dpi >= 48 &&
        place.dpi <= 960 && e >= 0 && e <= 3) {
        const RECT old = rect(x, y, w, h);
        const auto dpi = monitorDpi(old);
        w = std::max(px(minWidth, dpi), MulDiv(w, dpi, place.dpi));
        h = std::max(px(minHeight, dpi), MulDiv(h, dpi, place.dpi));
        place.dpi = dpi;
        place.edge = static_cast<Edge>(e);
        place.box = fit(rect(x,y,w,h), workArea(old), place.edge);
        return place;
    }
    const RECT area = workArea(rect(0,0,1,1));
    auto d = monitorDpi(area);
    const int margin = px(26,d), w0 = px(362,d), h0 = px(448,d);
    return {fit(rect(area.right - margin - w0, area.top + margin, w0, h0), area, Edge::floating), d};
}

std::string serialize(const Placement& p) {
    std::ostringstream out;
    out << p.box.left << ' ' << p.box.top << ' ' << width(p.box) << ' ' << height(p.box) << ' '
        << p.dpi << ' ' << static_cast<int>(p.edge) << ' ' << p.pinned;
    return out.str();
}
} // namespace nooklet::win
