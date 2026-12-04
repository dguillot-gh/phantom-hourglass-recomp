// The pad editor's button map (frontend/src/button_map.cpp): defaults, presets, rebinding, the settings file.
#include <cstdio>

#include "button_map.hpp"
#include "ntr/runtime.hpp"

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                   \
        }                                                                                 \
    } while (0)

using namespace ntr;

static void test_defaults() {
    // The default is the Xbox layout (by label: the bottom face button is the DS's A).
    CHECK(default_button_map() == xbox_button_map());
    CHECK(pad_layout(default_button_map()) == PadLayout::Xbox);
    const ButtonMap m = nintendo_button_map();
    // The Nintendo layout, by position: the right face button is the DS's A, the bottom one its B.
    CHECK(pad_bits(m, kPadEast) == ntr::KeyA);
    CHECK(pad_bits(m, kPadSouth) == ntr::KeyB);
    CHECK(pad_bits(m, kPadNorth) == ntr::KeyX);
    CHECK(pad_bits(m, kPadWest) == ntr::KeyY);
    CHECK(pad_bits(m, kPadStart) == ntr::KeyStart);
    CHECK(pad_bits(m, kPadBack) == ntr::KeySelect);
    CHECK(pad_bits(m, kPadUp) == ntr::KeyUp);
    CHECK(pad_bits(m, kPadLeftStick) == 0);
    CHECK(pad_layout(m) == PadLayout::Nintendo);
    // The keyboard as before: X = A, Z = B, Right Shift and Backspace = Select.
    CHECK(key_bits(m, 27) == ntr::KeyA);
    CHECK(key_bits(m, 29) == ntr::KeyB);
    CHECK(key_bits(m, 229) == ntr::KeySelect);
    CHECK(key_bits(m, 42) == ntr::KeySelect);
    CHECK(key_bits(m, 0) == 0);
}

static void test_xbox() {
    const ButtonMap m = xbox_button_map();
    CHECK(pad_bits(m, kPadSouth) == ntr::KeyA);  // the button labeled A on an Xbox pad
    CHECK(pad_bits(m, kPadEast) == ntr::KeyB);
    CHECK(pad_bits(m, kPadWest) == ntr::KeyX);
    CHECK(pad_bits(m, kPadNorth) == ntr::KeyY);
    CHECK(pad_layout(m) == PadLayout::Xbox);
    CHECK(m.key == default_button_map().key);  // (the keyboard isn't part of the preset)
    CHECK(ds_of_pad(m, kPadSouth) == kDsA);
}

static void test_bind_swaps() {
    ButtonMap m = nintendo_button_map();
    // A onto the bottom button: B (which had it) gets A's old right button. Nothing is lost.
    CHECK(bind_pad(m, kDsA, kPadSouth));
    CHECK(m.pad[kDsA] == kPadSouth);
    CHECK(m.pad[kDsB] == kPadEast);
    CHECK(pad_bits(m, kPadSouth) == ntr::KeyA);
    CHECK(pad_bits(m, kPadEast) == ntr::KeyB);
    CHECK(pad_layout(m) == PadLayout::Custom);  // (X and Y are still by position)
    // Same for keys.
    CHECK(bind_key(m, kDsA, 29));
    CHECK(m.key[kDsA] == 29 && m.key[kDsB] == 27);
    // Reserved buttons and bad DS buttons change nothing.
    const ButtonMap before = m;
    CHECK(!bind_pad(m, kDsX, kPadLeftStick));
    CHECK(!bind_pad(m, kDsX, kPadGuide));
    CHECK(!bind_pad(m, 12, kPadSouth));
    CHECK(!bind_pad(m, kDsX, 99));
    CHECK(m == before);
    // Unbinding.
    CHECK(bind_pad(m, kDsY, kPadNone));
    CHECK(m.pad[kDsY] == kPadNone && pad_bits(m, kPadWest) == 0);
    // Rebinding Select drops its second key (Backspace).
    CHECK(bind_key(m, kDsSelect, 225));
    CHECK(m.select_key2 == 0 && key_bits(m, 42) == 0 && key_bits(m, 225) == ntr::KeySelect);
    // A key taken from the second Select key.
    ButtonMap n = default_button_map();
    CHECK(bind_key(n, kDsA, 42));
    CHECK(n.select_key2 == 0 && key_bits(n, 42) == ntr::KeyA);
}

static void test_settings_file() {
    ButtonMap m = xbox_button_map();
    bind_pad(m, kDsL, kPadNone);
    bind_key(m, kDsStart, 44);
    const std::string pads = pad_map_string(m), keys = key_map_string(m);
    CHECK(pads == "south,east,west,north,none,rb,start,back,up,down,left,right");
    ButtonMap back = default_button_map();
    parse_pad_map(pads, back);
    parse_key_map(keys, back);
    CHECK(back == m);
    // The default round-trips, its second Select key included.
    const ButtonMap d = default_button_map();
    ButtonMap d2 = default_button_map();
    parse_pad_map(pad_map_string(d), d2);
    parse_key_map(key_map_string(d), d2);
    CHECK(d2 == d);
    // Bad entries keep the default; reserved and doubled buttons are not taken.
    ButtonMap bad = nintendo_button_map();
    parse_pad_map("bogus,leftstick,east", bad);
    CHECK(bad.pad[kDsA] == kPadEast && bad.pad[kDsB] == kPadSouth);
    CHECK(bad.pad[kDsX] == kPadNone);  // (east twice: the second is unbound)
    // Short or empty strings change only what they name.
    ButtonMap e = default_button_map();
    parse_pad_map("", e);
    CHECK(e.pad == default_button_map().pad);
}

int main() {
    test_defaults();
    test_xbox();
    test_bind_swaps();
    test_settings_file();
    if (failures) std::fprintf(stderr, "%d failure(s)\n", failures);
    else std::printf("button map: all checks passed\n");
    return failures ? 1 : 0;
}
