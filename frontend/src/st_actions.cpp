#include "st_actions.hpp"

#include <algorithm>
#include <cmath>

#include "ntr/runtime.hpp"

namespace st::actions {
namespace {
constexpr uint32_t kDpad = ntr::KeyUp | ntr::KeyDown | ntr::KeyLeft | ntr::KeyRight;
constexpr uint32_t kFace = ntr::KeyA | ntr::KeyB | ntr::KeyX | ntr::KeyY;
constexpr int kTap = 4;  // frames Select is held for the game when it is a tap
}  // namespace

void Layout::step(uint32_t& held, uint32_t& pressed) {
    const bool select = held & ntr::KeySelect;
    // (a Select pressed and already let go by this frame - a quick tap on the phone's screen - is a tap too)
    if ((select || (pressed & ntr::KeySelect)) && !select_down_) select_down_ = true, select_used_ = false;
    bool collection = false;
    if (select && (held & ntr::KeyStart)) select_used_ = true;  // (Select + Start: the program's menu)
    if (select && (held & kDpad)) {
        select_used_ = true;
        if (pressed & ntr::KeyUp) collection = true;  // Select + Up: the Collection
    }
    if (!select && select_down_) {
        select_down_ = false;
        if (!select_used_) collection = true;  // Select alone, let go
    }
    const uint32_t keep_dpad = select ? (held & (kDpad & ~ntr::KeyUp)) : 0;  // (Up is the Collection's)
    const uint32_t keep_dpad_pressed = select ? (pressed & (kDpad & ~ntr::KeyUp)) : 0;
    const uint32_t gone = kDpad | kFace | ntr::KeySelect | (select ? ntr::KeyStart : 0u);
    held = (held & ~gone) | keep_dpad;
    pressed = (pressed & ~gone) | keep_dpad_pressed;
    if (collection) select_tap_ = kTap;
    if (select_tap_ > 0) {
        held |= ntr::KeySelect;
        if (select_tap_ == kTap) pressed |= ntr::KeySelect;
        select_tap_--;
    }
}

void Layout::reset() { select_down_ = false, select_used_ = false, select_tap_ = 0; }

Pointer::Touch Pointer::step(bool active, uint32_t held, uint32_t pressed, float stick_x, float stick_y, bool item) {
    Touch t;
    if (!active) {
        shown_ = false, used_ = false, dpad_frames_ = 0, back_frames_ = 0;
        return t;
    }
    shown_ = true;
    // (a press counts too: a quick tap is down and up within one frame)
    if (((held | pressed) & (kDpad | ntr::KeyA)) || (pressed & ntr::KeyB) || std::hypot(stick_x, stick_y) > 0.2f) used_ = true;
    // The D-pad: 1.5 pixels a frame, up to 4 when held a while; the stick: as far as it is pushed, up to 5.
    float dx = 0, dy = 0;
    const bool stick = std::hypot(stick_x, stick_y) > 0.2f;
    if ((held & kDpad) && !stick) {  // (a stick pushed may also read as the D-pad: it alone moves it then)
        const float speed = std::min(4.0f, 1.5f + float(dpad_frames_++) * 0.08f);
        if (held & ntr::KeyLeft) dx -= speed;
        if (held & ntr::KeyRight) dx += speed;
        if (held & ntr::KeyUp) dy -= speed;
        if (held & ntr::KeyDown) dy += speed;
    } else {
        dpad_frames_ = 0;
    }
    if (const float m = std::hypot(stick_x, stick_y); m > 0.2f) {
        const float speed = 5.0f * (m - 0.2f) / 0.8f;
        dx += stick_x / m * speed, dy += stick_y / m * speed;
    }
    x_ = std::clamp(x_ + dx, 0.0f, 255.0f), y_ = std::clamp(y_ + dy, 0.0f, 191.0f);
    if ((pressed & ntr::KeyB) && !item) back_frames_ = 4;
    if (held & ntr::KeyA) {
        t.on = true, t.x = int(std::lround(x_)), t.y = int(std::lround(y_));
    } else if (back_frames_ > 0) {
        back_frames_--;
        t.on = true, t.x = kBackX, t.y = kBackY;
    }
    return t;
}

Screen screen_of(const uint32_t* loaded, int count) {
    Screen s = Screen::Other;
    for (int i = 0; i < count; i++) {
        if (loaded[i] == kOverlayTrain) s = Screen::Train;
        if (loaded[i] == kOverlayPanFlute || loaded[i] == kOverlayPlayerPanFlute) return Screen::Flute;
    }
    return s;
}

Pointer::Touch Flute::step(uint32_t held, float stick_x) {
    Pointer::Touch t;
    // The way: the D-pad's, else the stick's (pushed past a third); speed 2 pixels a frame, the stick up to 4.
    float dx = 0;
    if ((held & ntr::KeyRight) && !(held & ntr::KeyLeft)) dx = -2.0f;
    else if ((held & ntr::KeyLeft) && !(held & ntr::KeyRight)) dx = 2.0f;
    else if (std::fabs(stick_x) > 0.33f) dx = -4.0f * stick_x;
    if (dx == 0) {
        dragging_ = false;
        return t;
    }
    if (!dragging_) dragging_ = true, x_ = 128.0f;  // (each drag from the middle: room both ways)
    else x_ = std::clamp(x_ + dx, 8.0f, 247.0f);
    t.on = true, t.x = int(std::lround(x_)), t.y = kY;
    return t;
}

}  // namespace st::actions
