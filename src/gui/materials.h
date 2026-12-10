#pragma once

#include "render.h"           // GuiRect, GuiColor, palette(), the chokepoint

#include <algorithm>
#include <array>

// THE MATERIALS — THE FLAT LOOK OF THE CANVAS COLUMN (architect 2026-11-01:
// "whatever ruling it needs to, we need to reverse to go flat"). This header
// is the one owner of the well's tones' and the text tones' RULES; THEIR
// COLORS ARE THE THEME'S COLOR ROLES (architect 2026-11-29: the row
// canvas_tones_from_scheme makes, gui_theme.h, each line its role and why;
// palette_file.h's head) — every painter reads palette()'s member for the
// role (render.h's GuiPalette; the fill table kGuiPaletteFill,
// palette_file.h); nothing outside that row names a color. (The keys, their rows and every
// page are the Material chrome's, architect 2026-11-29: no key, hover or
// group is painted here.)
//
// THE GROUND UNDER THE LANE is THE BODY TONE `body_face` — the lane's own
// tone, colorSurface (its line of canvas_tones_from_scheme says why) — the
// erase (render_background), which the lane's own fill covers. FLAT, NO GRADIENT, NO SHADOW, NO LINE: every pixel is a solid
// fill through the palette's chokepoint (set_palette_source, render.h), with
// no cache of its own. The palette's `face` IS THE BODY TONE (palette_file.h's
// fill table).
//
// THE TEXT TONES (architect 2026-11-02, 2026-11-19; every role at its
// line of canvas_tones_from_scheme, gui_theme.h): a marker's label wears its
// flag's look's text (`flag_text`, `flag_selected_text`,
// `flag_selected_disabled_text`, `flag_disabled_text`, and an inert cell's
// `flag_text_inert`, `flag_selected_text_inert` or
// `flag_selected_disabled_text_inert`), hovered or not, and the ruler's
// digits `ruler_text`. NO PRINT
// WEARS A SHADOW (2026-11-01, "no shadow anywhere"): every word, digit,
// dot, flag and bar is ink alone.
//
// THE WELL (architect 2026-11-01, "THE MAIN PAGE IS SETTLED"; EDGE TO EDGE
// 2026-11-19; ONE LANE, architect 2026-12-03; ONE GROUND, 2026-12-04): FLAT
// REGIONS ACROSS THE SURFACE'S WHOLE WIDTH, no ring, no frame and NO LINE
// (THE WELL'S COLUMNS at waveform_area, main.cpp; "No border lines, that's
// good"). Top to bottom —
// THE LANE, one tone, `lane_face` (colorSurface, the canvas's ground):
// THE RULER'S STRIP, with the `ruler_text` digits and the
// `ruler_dot` dots, over THE FLAGS' STRIP, the markers' flags on its foot; then THE
// CANVAS (the palette's `waveform_canvas`, colorSurface, the canvas's
// ground too), no line on it
// (render.h's NO HORIZONTAL LINE ON THE WAVEFORM). THE LANE AND THE CANVAS
// SHARE THE PAGE'S SURFACE: no line and no tone divides them, the lane's
// 48 U its place alone (render.h's canvas-column paragraph); every role at
// its line of canvas_tones_from_scheme (gui_theme.h).
//

// A STAMP'S TONE: an authored color — or THE MIX OF AUTHORED COLORS AS
// PAINTED (architect 2026-11-21, the marker's hover fade,
// AppState::FaceFades): up to kMaxTerms colors, each with its weight, taken
// per channel BETWEEN THE COLORS' OWN WORDS — the bytes the stamp stores
// and blends in (cool_edit_paint.cpp's color_word) — the weighed sum
// ROUNDED ONCE, half to even, so a tone of one color is that color's word
// to the byte. `add` merges a color it holds already (the same three
// doubles) and drops a weight under 1e-9, so A TONE WHOSE WEIGHTS ALL FALL
// ON ONE COLOR IS THAT COLOR, PLAIN — a cue at rest paints the plain
// color's own road, byte for byte. A plain color converts to its tone by
// itself, so every caller that hands a GuiColor is unchanged.
struct StampTone {
    static constexpr int kMaxTerms = 8;
    std::array<GuiColor, kMaxTerms> color{};
    std::array<double, kMaxTerms>   weight{};
    int                             n = 0;
    StampTone() = default;
    StampTone(GuiColor c) { add(c, 1.0); }
    // `t` of `b` over `a` (the hover's two-color mix).
    StampTone(GuiColor a, GuiColor b, double t) {
        add(a, 1.0 - std::clamp(t, 0.0, 1.0));
        add(b, std::clamp(t, 0.0, 1.0));
    }
    void add(GuiColor c, double w) {
        if (!(w > 1e-9)) return;
        for (int i = 0; i < n; ++i) {
            const GuiColor& k = color[static_cast<std::size_t>(i)];
            if (k.r == c.r && k.g == c.g && k.b == c.b) {
                weight[static_cast<std::size_t>(i)] += w;
                return;
            }
        }
        if (n == kMaxTerms) return;
        color[static_cast<std::size_t>(n)]  = c;
        weight[static_cast<std::size_t>(n)] = w;
        ++n;
    }
    // ONE COLOR: the plain road's.
    bool plain() const { return n <= 1; }
    GuiColor first() const { return n > 0 ? color[0] : GuiColor{0.0, 0.0, 0.0}; }
};
