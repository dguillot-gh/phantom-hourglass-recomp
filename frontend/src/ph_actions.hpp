// Button actions for Phantom Hourglass (the "Button actions" setting): the game is played with the stylus only - the
// DS's buttons just open screens - so a gamepad, the keyboard or the phone's on-screen buttons are given Link's
// actions natively, without a patched ROM: the engine draws, on the touch screen, what a player's stylus would, aimed
// from where Link is and the way he faces. The game's own touch handling then does the rest (targeting, dialog,
// items), exactly as for a real stylus.
//
//   D-pad          run (with Y held: walk)           Select + D-pad   the D-pad's own screens (menu, items, map)
//   A              act: talk, look, pick up, throw, attack in front; a message open: the next line
//   A + direction  roll that way
//   B              slash;  B + direction  thrust that way;  Y + B or X  spin attack
//   L, R, Start    as the DS's (hold an item, pause / skip); Select alone (let go without the D-pad): Collection
//
// The layout follows the D-pad patch players know (StraDaMa's), so a patched ROM and a clean one play the same; on a
// patched ROM this layer steps aside (the patch's code does it). Where Link is on the screen: from the game's own
// numbers for a touch (PlayerControl: the touch, its distance from Link and the angle), re-measured with a short touch
// on Link himself when he has moved since without one (a touch on Link does nothing in the game).
#pragma once

#include <cstdint>
#include <functional>

namespace ph::actions {

// What a press did (also what tests and the phone's buttons ask for directly).
enum class Act : uint8_t { None, Action, Slash, Thrust, Spin, Roll, Advance };  // (Advance: a message's next page)

// The buttons after the layout: what still goes to the DS as buttons, where Link should move (the analog stick's way,
// x/y in -1..1, y down; 0 0 = not moving), and the action started this frame.
struct Play {
    uint32_t held = 0, pressed = 0;
    float move_x = 0, move_y = 0;
    Act act = Act::None;
    float dir_x = 0, dir_y = 0;  // the action's way (roll, thrust): the D-pad's or the stick's; 0 0 = Link's facing
};

// The layout, one game frame. `stick_x/y`: the analog stick (-1..1), part of "a direction" for A and B. `free`: the
// game lets the stylus move Link now (else the buttons go to the DS as they are, but A goes on a message). `message`:
// a message box is open.
class Layout {
public:
    Play step(uint32_t held, uint32_t pressed, float stick_x, float stick_y, bool free, bool message);

private:
    bool select_down_ = false, select_used_ = false;  // Select held, and the D-pad pressed meanwhile
    int select_tap_ = 0;                               // frames left of a Select let go alone
};

// The game's numbers (main RAM / DTCM), from the runtime.
using Peek = std::function<uint32_t(uint32_t)>;
bool move_allowed(const Peek& peek);  // PlayerControl's mUnk_7c: the stylus moves Link this frame
bool message_open(const Peek& peek);  // MessageManager's mUnk_04: a message halts the game

// The strokes: each frame, whether the actions hold the stylus, and where (DS pixels, touch screen).
class Strokes {
public:
    // Starts an action (ignored while one is drawn). `dir`: its way (0 0: Link's facing).
    void start(Act act, float dir_x, float dir_y);
    bool busy() const { return phase_ != Phase::Idle; }
    // One game frame. `touched_last`: the touch screen was held last frame by anyone (the game shows that touch's
    // numbers now). Returns true and the point to hold this frame, or false to leave the touch screen alone.
    bool frame(const Peek& peek, bool touched_last, int last_tx, int last_ty, int& tx, int& ty);
    // Where Link is on the screen, as last measured (for the analog stick too).
    float link_x() const { return link_x_; }
    float link_y() const { return link_y_; }
    void observe(const Peek& peek, bool touched_last, int last_tx, int last_ty);

private:
    enum class Phase : uint8_t { Idle, Gap, Probe, ProbeUp, Start, Draw };
    bool fresh(const Peek& peek) const;
    void plan();  // the stroke's points, from Link's place and facing

    Phase phase_ = Phase::Idle;
    Act act_ = Act::None;
    float dir_x_ = 0, dir_y_ = 0;
    int step_ = 0, frames_ = 0;
    float face_x_ = 0, face_y_ = 1;
    float pts_[24][2] = {};
    bool slash_left_ = false;  // slashes alternate their side
    float link_x_ = 128, link_y_ = 96;
    int32_t link_wx_ = 0, link_wz_ = 0;  // Link's place in the world when last measured
    bool measured_ = false;
};

}  // namespace ph::actions
