#pragma once

#include "render.h"           // GuiRect, GuiColor, palette(), the chokepoints

#include <algorithm>
#include <array>

// THE MATERIALS — THE FLAT LOOK OF THE CANVAS COLUMN (architect 2026-11-01:
// "whatever ruling it needs to, we need to reverse to go flat"). This header
// is the one owner of the well's tones' and the text tones' RULES; THEIR
// COLORS ARE THE SYSTEM PALETTE'S ROLES (architect 2026-11-29: the row
// canvas_tones_from_scheme makes, gui_theme.h, each line its role and why;
// palette_file.h's head) — every painter reads palette()'s member for the
// role (render.h's GuiPalette; the fill table kGuiPaletteFill,
// palette_file.h); nothing outside that row names a color. (The keys, their rows and every
// page are the Material chrome's, architect 2026-11-29: no key, hover or
// group is painted here.)
//
// THE GROUND UNDER THE LANES is THE BODY TONE `body_face` — colorSurface,
// the canvas's one ground — the erase (render_background), which every
// lane's own fill covers. The well's lines — under the trough, the ruler and the marker
// lane, and the stereo divider — are `well_border`, each one U (render.h's
// hairline_px). FLAT, NO GRADIENT, NO SHADOW: every pixel is a solid fill
// through the palette's chokepoint (set_palette_source, render.h), with no
// cache of its own. The palette's `face` IS THE BODY TONE (palette_file.h's
// fill table).
//
// THE TEXT TONES (architect 2026-11-02, 2026-11-19; every role at its
// line of canvas_tones_from_scheme, gui_theme.h): the marker labels wear
// `sidebar_text`, hovered or not, and the ruler's digits `ruler_text`;
// `text_dim` is an inert marker's label. NO PRINT
// WEARS A SHADOW (2026-11-01, "no shadow anywhere"): every word, digit,
// tick and triangle is ink alone.
//
// THE WELL (architect 2026-11-01, "THE MAIN PAGE IS SETTLED"; THE TROUGH
// architect 2026-11-17; EDGE TO EDGE 2026-11-19): FLAT REGIONS ACROSS THE
// SURFACE'S WHOLE WIDTH, no ring, no frame (render.h's well_columns). THE
// LINES, `well_border` (colorOutlineVariant, Material's divider): one U
// between the lanes, and the stereo divider in the same tone (render.h's
// THE WELL'S EDGES). Top to bottom — THE TRIM BAR, A SCROLLBAR'S TROUGH
// AND SLIDER: the
// 12-U trough `trim_bar_face`, and on it THE PILL, the span,
// `trim_span_face`, at rest — its hovered, held and
// swept looks and the caps THE TRIM BAR'S TWO TONES below and render.h's
// one table, trim_bar_tones; the line; THE RULER `ruler_face`, with the
// `ruler_text` digits and the `ruler_tick` ticks; the line; THE MARKER
// LANE `lane_face`; the line; THE CANVAS (the palette's
// `waveform_canvas`), its stereo divider the lines' tone. EVERY GROUND IS
// ONE ROLE, colorSurface (architect 2026-11-29: the dark panel is the
// canvas); every role at its line of canvas_tones_from_scheme
// (gui_theme.h).
//
// THE TRIM BAR'S TWO TONES (render_trim_flags): `trim_bar_face`, the trough,
// is the canvas's ground; `trim_span_face`, the pill at rest, colorOutline
// (their roles at their lines of canvas_tones_from_scheme, gui_theme.h).
// ITS STATES' TONES (architect 2026-11-20; the one table at render.h's
// trim_bar_tones): the part under the hovering pen — the pill's body or an
// end's cap — `trim_span_hover_face` (Material's hover state layer over the
// pill), the part the bar's own press holds and the end a TRIM sweep is
// moving `selected_fill` (the accent; the sweep an end held, architect
// 2026-11-20), and every cap neither hovered, held nor moved by a sweep
// `trim_cap_face` (his "the default text": content on surface). The
// hover's tones enter and leave on the canvas's hover curve (the strength
// at trim_bar_tones); the held and swept ones change at once.
//
// THE SELECTION'S FILL (architect 2026-11-01, 2026-11-06): the accent,
// colorPrimary (`selected_fill`): the trim bar's held part.

// A STAMP'S TONE: an authored color — or THE MIX OF AUTHORED COLORS AS
// PAINTED (architect 2026-11-21, the marker's hover fade,
// AppState::FaceFades): up to kMaxTerms colors, each with its weight, taken
// per channel BETWEEN THE COLORS' OWN WORDS — the bytes the stamp stores
// and blends in (cool_edit_paint.cpp's cue_fill_pixel) — the weighed sum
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
