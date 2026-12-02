#pragma once

#include "render.h"         // GuiPalette, GuiColor: the fill table's members
#include "gui_theme.h"      // GuiThemeTones: the fill table's tones

#include <cstddef>
#include <cstdint>
#include <iterator>

// THE PALETTE IS THE CANVAS'S ROW OF TONES, MADE FROM THE THEME'S COLOR
// ROLES (architect 2026-11-29 / 2026-12-02: Material's own scheme from one
// seed, gui_theme.h's head; canvas_tones_from_scheme, the one mapping,
// each line its role and why). No per-color key, no Settings row for a color, nothing read
// from a file. Cool Edit Pro 2.1 (architect 2026-11-01: "We keep the canvas
// grammar" — "We've taken the design, the layout from CoolEdit, and I think
// that's enough") keeps THE CANVAS GRAMMAR — the trim bar, the ruler, the
// marker lane, the center lines, the cues, the playhead, the stereo divider
// and their lengths (program_spec.h) — and gives no color.
//
// GuiPalette (render.h) holds the canvas column's tones in one struct — THE
// LANES' AND THE LABELS' first (the body tone, the labels' two inks, the
// ruler, the marker lane, the trim bar's trough and its three lines' three
// states, the well's lines, the score's pane; materials.h's head), THE
// PROGRAM'S after them (the canvas, its center lines, the markers' chips,
// hovers and stem, the playhead's head and stem, the hover line, the
// scanner, the sweep highlight), and the erase's `face` — so every painter
// reads palette(). (The keys', the rows' and the pages' colors are the
// Material chrome's own, architect 2026-11-29.)
//
// A ROLE STANDS IFF A PAINTER READS IT (the plate's ink and ground are read
// as words directly, waveform_plate_ink and waveform_plate_ground, render.h,
// the plate taking no GuiColor; the canvas's fill takes the ground's role as
// GuiPalette::waveform_canvas, mapped below). TWO ROLES MAY SHARE A TONE: a role is what it paints, not its
// value (every ground is colorSurface). THE INERT MARKER (architect
// 2026-10-10: "The arrow needs to be legible for me, but the text doesn't …
// since it's disabled, it's inert"): its chip `inactive_cue`, its label and
// strike bar the dim print `text_dim` (render.cpp's cue_label_ink,
// resolve_flag_face's table). THE BYTES ARE sRGB, the window receiving them
// as they stand (render.h's palette block).

// THE FILL TABLE — THE ONE ENUMERATION of the palette's members, in
// GuiPalette's order: the member each fills and the row's tone that fills
// it. install_palette (render.cpp) walks it at the launch; the proof below
// walks it, so no member is filled twice or left at construction state and
// no row entry names a member twice. A plain member-to-member table rather
// than a hand-written fill because the table is what the proof can read:
// the coverage stays compile-proven.
struct GuiPaletteFill {
    GuiColor GuiPalette::*    member;
    uint32_t GuiThemeTones::* tone;
};
inline constexpr GuiPaletteFill kGuiPaletteFill[] = {
    // THE LANES AND THE LABELS.
    {&GuiPalette::body_face,       &GuiThemeTones::body_face},
    {&GuiPalette::sidebar_text,    &GuiThemeTones::sidebar_text},
    {&GuiPalette::text_dim,        &GuiThemeTones::text_dim},
    {&GuiPalette::ruler_face,      &GuiThemeTones::ruler_face},
    {&GuiPalette::ruler_tick,      &GuiThemeTones::ruler_tick},
    {&GuiPalette::ruler_text,      &GuiThemeTones::ruler_text},
    {&GuiPalette::lane_face,       &GuiThemeTones::lane_face},
    {&GuiPalette::trim_bar_face,   &GuiThemeTones::trim_bar_face},
    {&GuiPalette::trim_span_face,  &GuiThemeTones::trim_span_face},
    {&GuiPalette::trim_span_hover_face, &GuiThemeTones::trim_span_hover_face},
    {&GuiPalette::trim_span_pressed_face,
     &GuiThemeTones::trim_span_pressed_face},
    {&GuiPalette::well_border,     &GuiThemeTones::well_border},
    {&GuiPalette::score_pane_face, &GuiThemeTones::score_pane_face},
    // THE PROGRAM.
    {&GuiPalette::waveform_canvas, &GuiThemeTones::waveform_canvas},
    {&GuiPalette::center,          &GuiThemeTones::center},
    {&GuiPalette::cue_fill,        &GuiThemeTones::cue_fill},
    {&GuiPalette::cue_hover,       &GuiThemeTones::cue_hover},
    {&GuiPalette::cue_outline,     &GuiThemeTones::cue_outline},
    {&GuiPalette::inactive_cue,    &GuiThemeTones::inactive_cue},
    {&GuiPalette::inactive_cue_hover, &GuiThemeTones::inactive_cue_hover},
    {&GuiPalette::playhead_head,   &GuiThemeTones::playhead_head},
    {&GuiPalette::playhead_line,   &GuiThemeTones::playhead_line},
    {&GuiPalette::hover_line,      &GuiThemeTones::hover_line},
    {&GuiPalette::scanner,         &GuiThemeTones::scanner},
    {&GuiPalette::sweep_highlight, &GuiThemeTones::sweep_highlight},
    // THE PANEL'S FACE: the body tone.
    {&GuiPalette::face,            &GuiThemeTones::body_face},
};
inline constexpr std::size_t kGuiPaletteFillCount = std::size(kGuiPaletteFill);

// THE FILL COVERS GuiPalette EXACTLY: every entry names a member and a tone,
// no member is named twice, and the entries number the struct's members —
// so every member is filled once (GuiPalette is GuiColors alone).
constexpr bool palette_fill_decided() {
    for (std::size_t i = 0; i < kGuiPaletteFillCount; ++i) {
        if (kGuiPaletteFill[i].member == nullptr) return false;
        if (kGuiPaletteFill[i].tone == nullptr) return false;
        for (std::size_t j = i + 1; j < kGuiPaletteFillCount; ++j)
            if (kGuiPaletteFill[i].member == kGuiPaletteFill[j].member)
                return false;
    }
    return true;
}
static_assert(palette_fill_decided());
static_assert(sizeof(GuiPalette) == kGuiPaletteFillCount * sizeof(GuiColor));
