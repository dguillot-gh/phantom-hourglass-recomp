// Button actions for Spirit Tracks (the "Button actions" setting, on by default; off for a ROM with the D-pad patch,
// whose own code plays it). On the field the buttons play Link natively (st_pad.cpp: the D-pad patch's controls as
// hooks). Where Link cannot move (the game's screens, a conversation and its choices, the map, the train), the touch
// screen is played with a pointer instead (Pointer below): the D-pad or the stick moves it, A touches there (held:
// drags, e.g. drawing on the map or pulling the train's lever), B touches the screen's back arrow. The game does not
// see the D-pad, A or B meanwhile (main.cpp), so they never act twice.
//
// Whether Link can move: the game's touch movement (func_ov017_020be44c, st_pad_field in st_pad.cpp) is told each
// field update whether the player controls Link now; not called, or told no, the pointer shows.
//
// The pointer is the same as Phantom Hourglass's (its ph_actions.hpp): keep the two alike.
#pragma once

#include <algorithm>
#include <cstdint>

namespace st::actions {

// The pointer on the touch screen, where Link cannot move (see above).
class Pointer {
public:
    struct Touch {
        bool on = false;  // the touch screen is touched this frame
        int x = 0, y = 0;  // where (DS pixels)
    };
    // One frame. `active`: Link cannot move now (else the pointer is hidden and touches nothing). `held`, `pressed`:
    // the player's DS buttons; `stick_x`, `stick_y`: the analog stick, -1..1 (y down; 0 if none). `item`: an item is
    // held (B is the item's then, not the back arrow).
    Touch step(bool active, uint32_t held, uint32_t pressed, float stick_x, float stick_y, bool item = false);
    void place(float x, float y) { x_ = std::clamp(x, 0.0f, 255.0f), y_ = std::clamp(y, 0.0f, 191.0f); }
    bool shown() const { return shown_; }
    float x() const { return x_; }
    float y() const { return y_; }

    static constexpr int kBackX = 16, kBackY = 180;  // the back arrow, in the bottom left corner of the game's screens

private:
    bool shown_ = false;
    float x_ = 128.0f, y_ = 96.0f;
    int dpad_frames_ = 0;  // frames the D-pad has been held (the pointer speeds up)
    int back_frames_ = 0;  // frames left of B's touch on the back arrow
};

}  // namespace st::actions
