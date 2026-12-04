// Where the DS screens go in the window: the shown screen(s) as large as fits at the DS's aspect ratio, centred, with
// black bars (never cropped), or stretched over the whole window. Used to draw them and to map the mouse or a finger
// onto the touch screen.
#pragma once

#include <algorithm>

namespace ntr {

enum class Layout { Bottom, Top, Both };  // the touch screen, the top screen, or both stacked

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

struct Views {
    bool top_shown = false, bottom_shown = false;
    Rect top, bottom;  // in window pixels
};

// `stretch`: fill the whole window instead (the DS's shape is lost; Both splits the window between the two screens).
// Widescreen: `wide_extra` DS pixels more on each side of the screen in layer `wide_layer` (0 top, 1 bottom, 2 both: the
// game's 3D on both screens, main.cpp: Spirit Tracks). With both, the two screens are shown joined, top above bottom, whatever the
// layout: such a scene is one tall view the game splits between them (the Tower of Spirits' rooms).
inline Views compute_views(float win_w, float win_h, Layout layout, bool stretch = false, int wide_extra = 0,
                           int wide_layer = 1) {
    constexpr float kW = 256, kH = 192;
    Views v;
    if (wide_layer == 2) layout = Layout::Both;
    if (stretch) {
        v.top_shown = layout != Layout::Bottom;
        v.bottom_shown = layout != Layout::Top;
        if (layout == Layout::Both) {
            v.top = {0, 0, win_w, win_h / 2};
            v.bottom = {0, win_h / 2, win_w, win_h / 2};
        } else {
            v.top = v.bottom = {0, 0, win_w, win_h};
        }
        return v;
    }
    const float content_h = layout == Layout::Both ? kH * 2 : kH;
    const float top_w = kW + (wide_layer != 1 ? 2.0f * float(wide_extra) : 0.0f);
    const float bottom_w = kW + (wide_layer != 0 ? 2.0f * float(wide_extra) : 0.0f);
    const float content_w = layout == Layout::Both ? std::max(top_w, bottom_w) : layout == Layout::Top ? top_w : bottom_w;
    const float scale = std::max(0.0f, std::min(win_w / content_w, win_h / content_h));
    const float h = kH * scale, tw = top_w * scale, bw = bottom_w * scale;
    // (A tall window -- the phone held upright -- has the picture at the top, a small margin under the camera, and the
    // on-screen controls under it; DsPad.java follows this.)
    const bool tall = win_h > win_w * 1.25f;
    const float tx = (win_w - tw) / 2, bx = (win_w - bw) / 2;
    const float y = tall ? std::max(0.0f, std::min((win_h - content_h * scale) / 2, win_h * 0.035f))
                         : (win_h - content_h * scale) / 2;
    if (layout == Layout::Both) {
        v.top_shown = v.bottom_shown = true;
        v.top = {tx, y, tw, h};
        v.bottom = {bx, y + h, bw, h};
    } else if (layout == Layout::Top) {
        v.top_shown = true;
        v.top = {tx, y, tw, h};
    } else {
        v.bottom_shown = true;
        v.bottom = {bx, y, bw, h};
    }
    return v;
}

// Two displays (second_display.hpp): the window shows one screen and the second display the other (`second_layer`:
// 0 top, 1 bottom), each as large as fits on its own display. `views` is the window's; `second` the second display's
// rectangle, in its pixels. In two-screen 3D (`wide_layer` 2) both screens are wide, as compute_views has them.
struct DualViews {
    Views views;
    Rect second;
    int second_layer = 1;
};

inline DualViews compute_views_dual(float win_w, float win_h, float second_w, float second_h, int second_layer,
                                    bool stretch = false, int wide_extra = 0, int wide_layer = 1) {
    DualViews d;
    d.second_layer = second_layer == 0 ? 0 : 1;
    const int main_layer = 1 - d.second_layer;
    // (Each display shows a single screen: its widescreen width as compute_views gives it alone.)
    const auto one = [&](int layer) { return wide_layer == 2 ? layer : wide_layer; };
    d.views = compute_views(win_w, win_h, main_layer == 0 ? Layout::Top : Layout::Bottom, stretch, wide_extra, one(main_layer));
    const Views s = compute_views(second_w, second_h, d.second_layer == 0 ? Layout::Top : Layout::Bottom, stretch, wide_extra,
                                  one(d.second_layer));
    d.second = d.second_layer == 0 ? s.top : s.bottom;
    return d;
}

// A HUD cluster the renderer moved out to the wide picture's edge: its DS pixels before the move, and how far.
struct HudMove {
    int x0, y0, x1, y1, dx;
};

// A point in a shown screen `r` to the DS's pixel: with `extra` wide pixels on each side, the DS's 256 are the
// middle ones (a point beside them goes to the nearest edge). A point on a moved HUD cluster goes to the pixel the
// cluster covers on the DS, where the game looks for the touch.
inline void to_ds(const Rect& r, int extra, float px, float py, int& x, int& y, const HudMove* moves = nullptr,
                  int count = 0) {
    const float total = 256.0f + 2.0f * float(extra);
    int wx = int((px - r.x) / r.w * total) - extra;
    y = std::clamp(int((py - r.y) / r.h * 192.0f), 0, 191);
    for (int i = 0; i < count; i++) {
        const HudMove& m = moves[i];
        if (y >= m.y0 && y < m.y1 && wx - m.dx >= m.x0 && wx - m.dx < m.x1) {
            wx -= m.dx;
            break;
        }
    }
    x = std::clamp(wx, 0, 255);
}

}  // namespace ntr
