// Button actions for Phantom Hourglass (the "Button actions" setting): the game is played with the stylus only - the
// DS's buttons just open screens - so the buttons are given Link's moves natively, on a clean ROM of any region:
//
//   D-pad          run (with Y held: walk)              Select + D-pad   the D-pad's own screens (menu, items, map)
//   A              talk, look, pick up, throw, attack in front; a message: its next page (B too)
//   A + D-pad      roll that way
//   B              wide slash;  B + D-pad  long slash;  Y + B (or X)  spin attack
//   L, R, Start    as the DS's (hold an item, pause / skip);  Select alone, Select + Up: the Collection
//   Select + Start the program's menu (main.cpp; on the phone GameActivity.java) - never the Collection
//
// Where Link cannot move (the game's screens, a conversation, a choice, the map), the touch screen is played with a
// pointer instead (Pointer below): the D-pad or the stick moves it, A touches there (held: drags, e.g. drawing on the
// map), B touches the screen's back arrow. Holding L or R (an item held, ready) brings it too, on Link: A draws the
// boomerang's path, aims the bow, places a bomb.
//
// The same layout as StraDaMa's D-pad patch, so a patched ROM and a clean one play alike; on a patched ROM the patch's
// code does it and this steps aside. It is our own code at the points in the game where it decides what a touch does
// (ph_pad_hooks.cpp, frontend/config/<code>/hooks.txt "at" hooks): the movement, the sword's stroke, the spin, the
// roll, a touch in front of Link, a message's page.
//
// Here: what the game itself still sees of the buttons. It must not see the face buttons or the D-pad (they would also
// open its screens, as on a DS), except the D-pad with Select held; Select alone is passed on when it is let go
// without the D-pad (a tap), and Select + Up is the Collection too.
#pragma once

#include <algorithm>
#include <cstdint>

namespace ph::actions {

class Layout {
public:
    // One frame: the buttons the player holds and pressed (DS bits) -> what goes to the game as buttons.
    void step(uint32_t& held, uint32_t& pressed);
    void reset();  // the buttons went elsewhere meanwhile (the program's menu)

private:
    bool select_down_ = false, select_used_ = false;  // Select held, and the D-pad pressed meanwhile
    int select_tap_ = 0;                               // frames left of a Select let go alone
};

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
    // Drawn (and the touch screen brought up for it): a controller is connected, or the pointer's keys were used since
    // it came up (the keyboard, the phone's on-screen buttons). Touch and mouse players never see it otherwise.
    bool visible(bool controller) const { return shown_ && (controller || used_); }
    float x() const { return x_; }
    float y() const { return y_; }

    static constexpr int kBackX = 16, kBackY = 180;  // the back arrow, in the bottom left corner of the game's screens

private:
    bool shown_ = false;
    bool used_ = false;  // moved, touched or B since it came up
    float x_ = 128.0f, y_ = 96.0f;
    int dpad_frames_ = 0;  // frames the D-pad has been held (the pointer speeds up)
    int back_frames_ = 0;  // frames left of B's touch on the back arrow
};

}  // namespace ph::actions
