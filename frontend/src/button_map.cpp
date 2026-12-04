#include "button_map.hpp"

#include <cstdlib>
#include <sstream>

#include "ntr/runtime.hpp"

namespace ntr {

const char* const kDsButtonNames[kDsButtons] = {"A", "B", "X", "Y", "L", "R", "Start", "Select", "Up", "Down", "Left",
                                                "Right"};

uint32_t ds_bit(int ds) {
    static const uint32_t kBits[kDsButtons] = {ntr::KeyA, ntr::KeyB, ntr::KeyX, ntr::KeyY, ntr::KeyL, ntr::KeyR,
                                               ntr::KeyStart, ntr::KeySelect, ntr::KeyUp, ntr::KeyDown, ntr::KeyLeft,
                                               ntr::KeyRight};
    return ds >= 0 && ds < kDsButtons ? kBits[ds] : 0;
}

namespace {

struct PadName {
    const char* id;
    const char* label;
};
const PadName kPadNames[kPadCount] = {
    {"south", "Bottom face (A on Xbox, B on Nintendo)"},
    {"east", "Right face (B on Xbox, A on Nintendo)"},
    {"west", "Left face (X on Xbox, Y on Nintendo)"},
    {"north", "Top face (Y on Xbox, X on Nintendo)"},
    {"back", "Select / Back / View"},
    {"guide", "Guide / Home"},
    {"start", "Start / Menu"},
    {"leftstick", "Left stick click (L3)"},
    {"rightstick", "Right stick click (R3)"},
    {"lb", "LB / L1"},
    {"rb", "RB / R1"},
    {"up", "D-pad up"},
    {"down", "D-pad down"},
    {"left", "D-pad left"},
    {"right", "D-pad right"},
};

// SDL scancodes (USB HID usage ids) of the default keys.
constexpr int kKeyA = 4, kKeyS = 22, kKeyQ = 20, kKeyW = 26, kKeyX = 27, kKeyZ = 29, kKeyReturn = 40,
              kKeyBackspace = 42, kKeyRight = 79, kKeyLeft = 80, kKeyDown = 81, kKeyUp = 82, kKeyRShift = 229;

bool ds_ok(int ds) { return ds >= 0 && ds < kDsButtons; }

}  // namespace

bool pad_reserved(int pad) { return pad == kPadGuide || pad == kPadLeftStick || pad == kPadRightStick; }

const char* pad_id(int pad) { return pad >= 0 && pad < kPadCount ? kPadNames[pad].id : "none"; }

int pad_from_id(const std::string& id) {
    for (int i = 0; i < kPadCount; i++)
        if (id == kPadNames[i].id) return i;
    return kPadNone;
}

const char* pad_label(int pad) { return pad >= 0 && pad < kPadCount ? kPadNames[pad].label : "(none)"; }

const char* pad_short(int pad) {
    static const char* const kShort[kPadCount] = {"Bottom", "Right", "Left", "Top", "Select", "Guide", "Start", "L3",
                                                  "R3", "LB", "RB", "D-Up", "D-Down", "D-Left", "D-Right"};
    return pad >= 0 && pad < kPadCount ? kShort[pad] : "-";
}

ButtonMap default_button_map() {  // (the Xbox layout: most controllers on PC and phones are labelled that way)
    ButtonMap m;
    m.pad = {kPadSouth, kPadEast, kPadWest, kPadNorth, kPadLeftShoulder, kPadRightShoulder,
             kPadStart, kPadBack, kPadUp, kPadDown, kPadLeft, kPadRight};
    m.key = {kKeyX, kKeyZ, kKeyS, kKeyA, kKeyQ, kKeyW, kKeyReturn, kKeyRShift, kKeyUp, kKeyDown, kKeyLeft, kKeyRight};
    m.select_key2 = kKeyBackspace;
    return m;
}

ButtonMap xbox_button_map() { return default_button_map(); }

ButtonMap nintendo_button_map() {
    ButtonMap m = default_button_map();
    m.pad[kDsA] = kPadEast;
    m.pad[kDsB] = kPadSouth;
    m.pad[kDsX] = kPadNorth;
    m.pad[kDsY] = kPadWest;
    return m;
}

PadLayout pad_layout(const ButtonMap& m) {
    if (m.pad == nintendo_button_map().pad) return PadLayout::Nintendo;
    if (m.pad == xbox_button_map().pad) return PadLayout::Xbox;
    return PadLayout::Custom;
}

bool bind_pad(ButtonMap& m, int ds, int pad) {
    if (!ds_ok(ds) || (pad != kPadNone && (pad < 0 || pad >= kPadCount || pad_reserved(pad)))) return false;
    if (pad != kPadNone)
        for (int i = 0; i < kDsButtons; i++)
            if (i != ds && m.pad[size_t(i)] == pad) m.pad[size_t(i)] = m.pad[size_t(ds)];
    m.pad[size_t(ds)] = pad;
    return true;
}

bool bind_key(ButtonMap& m, int ds, int scancode) {
    if (!ds_ok(ds) || scancode < 0) return false;
    if (scancode != 0) {
        for (int i = 0; i < kDsButtons; i++)
            if (i != ds && m.key[size_t(i)] == scancode) m.key[size_t(i)] = m.key[size_t(ds)];
        if (m.select_key2 == scancode) m.select_key2 = 0;
    }
    m.key[size_t(ds)] = scancode;
    if (ds == kDsSelect) m.select_key2 = 0;
    return true;
}

uint32_t pad_bits(const ButtonMap& m, int pad) {
    if (pad < 0) return 0;
    uint32_t b = 0;
    for (int i = 0; i < kDsButtons; i++)
        if (m.pad[size_t(i)] == pad) b |= ds_bit(i);
    return b;
}

uint32_t key_bits(const ButtonMap& m, int scancode) {
    if (scancode <= 0) return 0;
    uint32_t b = 0;
    for (int i = 0; i < kDsButtons; i++)
        if (m.key[size_t(i)] == scancode) b |= ds_bit(i);
    if (m.select_key2 == scancode) b |= ds_bit(kDsSelect);
    return b;
}

int ds_of_pad(const ButtonMap& m, int pad) {
    if (pad < 0) return -1;
    for (int i = 0; i < kDsButtons; i++)
        if (m.pad[size_t(i)] == pad) return i;
    return -1;
}

std::string pad_map_string(const ButtonMap& m) {
    std::string s;
    for (int i = 0; i < kDsButtons; i++) s += std::string(i ? "," : "") + pad_id(m.pad[size_t(i)]);
    return s;
}

std::string key_map_string(const ButtonMap& m) {
    std::string s;
    for (int i = 0; i < kDsButtons; i++) s += std::string(i ? "," : "") + std::to_string(m.key[size_t(i)]);
    if (m.select_key2) s += "+" + std::to_string(m.select_key2);
    return s;
}

void parse_pad_map(const std::string& s, ButtonMap& m) {
    std::istringstream in(s);
    std::string item;
    ButtonMap out = m;
    for (int i = 0; i < kDsButtons && std::getline(in, item, ','); i++) {
        const int pad = item == "none" ? kPadNone : pad_from_id(item);
        if (item == "none" || (pad != kPadNone && !pad_reserved(pad))) out.pad[size_t(i)] = pad;
    }
    // (Two DS buttons on one pad button: a hand-edited file. Keep the first, unbind the others.)
    for (int i = 0; i < kDsButtons; i++)
        for (int j = i + 1; j < kDsButtons; j++)
            if (out.pad[size_t(j)] != kPadNone && out.pad[size_t(j)] == out.pad[size_t(i)]) out.pad[size_t(j)] = kPadNone;
    m.pad = out.pad;
}

void parse_key_map(const std::string& s, ButtonMap& m) {
    std::string main = s, second;
    if (const size_t plus = s.find('+'); plus != std::string::npos) main = s.substr(0, plus), second = s.substr(plus + 1);
    std::istringstream in(main);
    std::string item;
    for (int i = 0; i < kDsButtons && std::getline(in, item, ','); i++) {
        char* end = nullptr;
        const long v = std::strtol(item.c_str(), &end, 10);
        if (end != item.c_str() && v >= 0 && v < 512) m.key[size_t(i)] = int(v);
    }
    m.select_key2 = 0;
    if (!second.empty()) {
        const long v = std::strtol(second.c_str(), nullptr, 10);
        if (v > 0 && v < 512) m.select_key2 = int(v);
    }
}

}  // namespace ntr
