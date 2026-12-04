// The player's button map (the pad editor): which gamepad button and which key each of the DS's 12 buttons is.
// Kept in settings.ini (pad_map, key_map); the same map drives the gamepad on PC and Android (both read it through
// SDL), the keyboard on PC. Plain data and logic, no SDL calls (tests/test_button_map.cpp): pad buttons are SDL's
// SDL_GamepadButton values, keys SDL's scancodes (main.cpp checks the numbers match SDL's).
#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace ntr {

constexpr int kDsButtons = 12;
// The DS's buttons in the map's order, their names and their bits (ntr::Key).
enum DsButton { kDsA, kDsB, kDsX, kDsY, kDsL, kDsR, kDsStart, kDsSelect, kDsUp, kDsDown, kDsLeft, kDsRight };
extern const char* const kDsButtonNames[kDsButtons];
uint32_t ds_bit(int ds);

// Gamepad buttons, by position (SDL_GamepadButton's values).
enum PadButton {
    kPadNone = -1, kPadSouth = 0, kPadEast = 1, kPadWest = 2, kPadNorth = 3, kPadBack = 4, kPadGuide = 5,
    kPadStart = 6, kPadLeftStick = 7, kPadRightStick = 8, kPadLeftShoulder = 9, kPadRightShoulder = 10,
    kPadUp = 11, kPadDown = 12, kPadLeft = 13, kPadRight = 14, kPadCount = 15
};
// Kept for other uses, never bound: the guide button (the system's), L3 (swaps the screen shown), R3 (blows).
bool pad_reserved(int pad);
// A pad button's name in the settings file ("south", "lb", "up"...) and as shown to the player ("Bottom (A on Xbox)").
const char* pad_id(int pad);
int pad_from_id(const std::string& id);
const char* pad_label(int pad);
const char* pad_short(int pad);  // ("Right", "LB", "D-Up": the menu's list of bindings)

struct ButtonMap {
    std::array<int, kDsButtons> pad{};   // a PadButton, or kPadNone
    std::array<int, kDsButtons> key{};   // a scancode, or 0
    int select_key2 = 0;                 // a second key for Select (Backspace by default), dropped when Select is rebound

    bool operator==(const ButtonMap&) const = default;
};

// The default: by position, as on a Nintendo pad (the DS's A is the right face button). Keyboard: arrows, X = A,
// Z = B, S = X, A = Y, Q = L, W = R, Enter = Start, Right Shift or Backspace = Select.
ButtonMap default_button_map();
// By label, as printed on an Xbox-style pad (the DS's A is the bottom face button); the keyboard as the default.
ButtonMap xbox_button_map();      // = the default
ButtonMap nintendo_button_map();  // by position, as on a Nintendo pad (the DS's A is the right face button)
enum class PadLayout { Nintendo, Xbox, Custom };
PadLayout pad_layout(const ButtonMap& m);

// Binds a DS button; another DS button that had it gets this one's old pad button or key (a swap), so nothing is
// lost. False (no change) for a reserved pad button or an out-of-range DS button.
bool bind_pad(ButtonMap& m, int ds, int pad);
bool bind_key(ButtonMap& m, int ds, int scancode);

// The DS buttons a pad button / a key presses (0: none).
uint32_t pad_bits(const ButtonMap& m, int pad);
uint32_t key_bits(const ButtonMap& m, int scancode);
// The DS button a pad button is (-1: none): the menu follows the map (the DS's A chooses, B goes back).
int ds_of_pad(const ButtonMap& m, int pad);

// settings.ini: "pad_map=east,south,north,west,lb,rb,start,back,up,down,left,right" (DS A, B, X, Y, L, R, Start,
// Select, Up, Down, Left, Right; "none" unbound), "key_map=27,29,..." (scancodes, a second Select key after a +).
// Parsing starts from the default, so a missing or bad entry keeps the default for that button.
std::string pad_map_string(const ButtonMap& m);
std::string key_map_string(const ButtonMap& m);
void parse_pad_map(const std::string& s, ButtonMap& m);
void parse_key_map(const std::string& s, ButtonMap& m);

}  // namespace ntr
