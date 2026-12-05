// HD dialogue text: the glyphs the game's text hooks record (<game>_text.cpp), drawn by the presenter
// (gl_present.cpp) in a TrueType font at the window's resolution.
#pragma once

#include <cstdint>
#include <vector>

struct stbtt_fontinfo;

namespace ntr {

// One glyph queued for HD rendering on a DS screen (coordinates in DS pixels, 256x192).
struct HdGlyph {
    uint16_t codepoint = 0;  // UTF-16 code unit (BMP)
    float ds_x = 0.0f;       // DS screen X of the glyph slot (left bearing applied)
    float ds_y = 0.0f;       // DS screen Y of the glyph cell top
    float cell_h = 16.0f;    // NFTR cell height (DS pixels)
    float baseline = 14.0f;  // NFTR baseline offset from cell top (DS pixels)
    float slot_w = 8.0f;     // DS glyph visual width (DS pixels)
    float char_w = 8.0f;     // DS character advance width (DS pixels)
    uint32_t argb = 0xFFFFFFFFu;
    // The whole text box on the DS screen (its canvas: x0, y0, x1, y1): its letters follow a widescreen HUD move only
    // when all of it is inside the moved piece (a choice bubble beside the train lever stays whole).
    float box_x0 = 0.0f, box_y0 = 0.0f, box_x1 = 0.0f, box_y1 = 0.0f;
};

namespace game {

// Implemented by the game, at the end of <game>_text.cpp.
// The glyphs shown on `layer` this frame (0 top screen, 1 bottom screen).
void hd_text_draw_list(int layer, std::vector<HdGlyph>& out);
// The embedded HD font, set up (nullptr if that failed).
const stbtt_fontinfo* hd_font_info();

}  // namespace game

}  // namespace ntr
