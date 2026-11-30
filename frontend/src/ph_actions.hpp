// Button actions for Phantom Hourglass (the "Button actions" setting): the game is played with the stylus only - the
// DS's buttons just open screens - so the buttons are given Link's moves natively, on a clean ROM of any region:
//
//   D-pad          run (with Y held: walk)              Select + D-pad   the D-pad's own screens (menu, items, map)
//   A              talk, look, pick up, throw, attack in front; a message: its next page (B too)
//   A + D-pad      roll that way
//   B              wide slash;  B + D-pad  long slash;  Y + B (or X)  spin attack
//   L, R, Start    as the DS's (hold an item, pause / skip);  Select alone, Select + Up: the Collection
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

#include <cstdint>

namespace ph::actions {

class Layout {
public:
    // One frame: the buttons the player holds and pressed (DS bits) -> what goes to the game as buttons.
    void step(uint32_t& held, uint32_t& pressed);

private:
    bool select_down_ = false, select_used_ = false;  // Select held, and the D-pad pressed meanwhile
    int select_tap_ = 0;                               // frames left of a Select let go alone
};

}  // namespace ph::actions
