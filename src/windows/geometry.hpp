#pragma once
#include <windows.h>
#include <string>

namespace nooklet::win {
enum class Edge { floating, left, right, top };
struct Placement {
    RECT box{}; // Always the expanded list rect, in physical screen coordinates.
    unsigned dpi = 96;
    Edge edge = Edge::floating;
    bool pinned = true;
};

inline int width(RECT b) { return b.right - b.left; }
inline int height(RECT b) { return b.bottom - b.top; }
inline RECT rect(int x, int y, int w, int h) { return {x,y,x+w,y+h}; }
inline int px(int units, unsigned dpi) { return MulDiv(units, dpi, 96); }
inline int dip(int pixels, unsigned dpi) { return MulDiv(pixels, 96, dpi); }
constexpr int minWidth = 280;
constexpr int minHeight = 232;
RECT workArea(RECT nearBox);
unsigned monitorDpi(RECT nearBox);
Edge detectEdge(RECT proposed, RECT work, int tolerance);
RECT fit(RECT b, RECT work, Edge edge);
RECT handleBox(RECT full, Edge edge, unsigned dpi);
RECT slideBox(RECT full, Edge edge, unsigned dpi, double reveal);
double easeSlide(double progress);
Placement restorePlacement(const std::string& state);
std::string serialize(const Placement& place);
} // namespace nooklet::win
