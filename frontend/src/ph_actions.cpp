#include "ph_actions.hpp"

#include "ntr/runtime.hpp"

namespace ph::actions {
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
    held = (held & ~(kDpad | kFace | ntr::KeySelect)) | keep_dpad;
    pressed = (pressed & ~(kDpad | kFace | ntr::KeySelect)) | keep_dpad_pressed;
    if (collection) select_tap_ = kTap;
    if (select_tap_ > 0) {
        held |= ntr::KeySelect;
        if (select_tap_ == kTap) pressed |= ntr::KeySelect;
        select_tap_--;
    }
}

}  // namespace ph::actions
