#pragma once

#include "render.h"         // GuiPalette, GuiColor: the fill table's members
#include "gui_theme.h"      // GuiThemeTones: the fill table's tones

#include <cstddef>
#include <cstdint>
#include <iterator>

// THE PALETTE IS THE CANVAS'S ROW OF TONES, MADE FROM THE THEME'S COLOR
// ROLES (architect 2026-11-29 / 2026-12-02 / 2026-12-04: the palette the
// device config names, Google's own scheme by default, gui_theme.h's head; canvas_tones_from_scheme, the
// one mapping,
// each line its role and why). No per-color key, no Settings row for a color, nothing read
// from a file. Cool Edit Pro 2.1 (architect 2026-11-01: "We keep the canvas
// grammar" — "We've taken the design, the layout from CoolEdit, and I think
// that's enough") keeps THE CANVAS GRAMMAR — the ruler, the
// marker lane, the playhead and their lengths (program_spec.h) — and gives
// no color.
//
// GuiPalette (render.h) holds the canvas column's tones in one struct — THE
// LANE'S first (the body tone, the ruler's dots and digits, the lane's
// ground, the score's pane; materials.h's head), THE PROGRAM'S after them
// (the canvas, the markers' flags in their four looks — each its fill, its
// hovered, pressed and dragged fills and its text, a stem wearing its flag's
// fill — the lead-in band,
// the playhead's bar, line and flag, the hover line, the scanner, the sweep
// highlight, the trim's scrim), and the erase's `face` —
// so every painter
// reads palette(). (The keys', the rows' and the pages' colors are the
// Material chrome's own, architect 2026-11-29.)
//
// A ROLE STANDS IFF A PAINTER READS IT (the plate's two inks are no
// GuiColor at all — the plate takes the row's words, waveform_plate_inks,
// render.h). TWO ROLES MAY SHARE A TONE: a role is what it paints, not its
// value (the body tone and the lane's ground are colorSurface, the
// waveform's ground and the score's pane colorSurfaceContainerLow). THE DISABLED MARKER
// (architect 2026-12-03): its flag `flag_disabled_fill`, its label and
// strike bar `flag_disabled_text`, Material's disabled state; SELECTED
// (architect 2026-12-04), `flag_selected_disabled_fill` and
// `flag_selected_disabled_text`, the primary container and its content
// (resolve_flag_face's table, render.cpp). THE BYTES ARE sRGB, the window receiving them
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
    // THE LANE.
    {&GuiPalette::body_face,       &GuiThemeTones::body_face},
    {&GuiPalette::ruler_dot,       &GuiThemeTones::ruler_dot},
    {&GuiPalette::ruler_text,      &GuiThemeTones::ruler_text},
    {&GuiPalette::lane_face,       &GuiThemeTones::lane_face},
    {&GuiPalette::score_pane_face, &GuiThemeTones::score_pane_face},
    // THE PROGRAM.
    {&GuiPalette::waveform_canvas, &GuiThemeTones::waveform_canvas},
    {&GuiPalette::flag_fill,       &GuiThemeTones::flag_fill},
    {&GuiPalette::flag_hover,      &GuiThemeTones::flag_hover},
    {&GuiPalette::flag_pressed,    &GuiThemeTones::flag_pressed},
    {&GuiPalette::flag_dragged,    &GuiThemeTones::flag_dragged},
    {&GuiPalette::flag_text,       &GuiThemeTones::flag_text},
    {&GuiPalette::flag_text_inert, &GuiThemeTones::flag_text_inert},
    {&GuiPalette::flag_selected_fill,  &GuiThemeTones::flag_selected_fill},
    {&GuiPalette::flag_selected_hover, &GuiThemeTones::flag_selected_hover},
    {&GuiPalette::flag_selected_pressed,
     &GuiThemeTones::flag_selected_pressed},
    {&GuiPalette::flag_selected_dragged,
     &GuiThemeTones::flag_selected_dragged},
    {&GuiPalette::flag_selected_text,  &GuiThemeTones::flag_selected_text},
    {&GuiPalette::flag_selected_text_inert,
     &GuiThemeTones::flag_selected_text_inert},
    {&GuiPalette::flag_selected_disabled_fill,
     &GuiThemeTones::flag_selected_disabled_fill},
    {&GuiPalette::flag_selected_disabled_hover,
     &GuiThemeTones::flag_selected_disabled_hover},
    {&GuiPalette::flag_selected_disabled_pressed,
     &GuiThemeTones::flag_selected_disabled_pressed},
    {&GuiPalette::flag_selected_disabled_dragged,
     &GuiThemeTones::flag_selected_disabled_dragged},
    {&GuiPalette::flag_selected_disabled_text,
     &GuiThemeTones::flag_selected_disabled_text},
    {&GuiPalette::flag_selected_disabled_text_inert,
     &GuiThemeTones::flag_selected_disabled_text_inert},
    {&GuiPalette::flag_disabled_fill,  &GuiThemeTones::flag_disabled_fill},
    {&GuiPalette::flag_disabled_hover, &GuiThemeTones::flag_disabled_hover},
    {&GuiPalette::flag_disabled_pressed,
     &GuiThemeTones::flag_disabled_pressed},
    {&GuiPalette::flag_disabled_dragged,
     &GuiThemeTones::flag_disabled_dragged},
    {&GuiPalette::flag_disabled_text,  &GuiThemeTones::flag_disabled_text},
    {&GuiPalette::lead_in_band,    &GuiThemeTones::lead_in_band},
    {&GuiPalette::playhead_handle,   &GuiThemeTones::playhead_handle},
    {&GuiPalette::playhead_line,   &GuiThemeTones::playhead_line},
    {&GuiPalette::hover_line,      &GuiThemeTones::hover_line},
    {&GuiPalette::scanner,         &GuiThemeTones::scanner},
    {&GuiPalette::sweep_highlight, &GuiThemeTones::sweep_highlight},
    {&GuiPalette::trim_scrim,      &GuiThemeTones::trim_scrim},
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
