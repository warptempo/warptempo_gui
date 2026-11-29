#pragma once

// THE CALIBRATION PAGE — THE `calibration` DEVICE KEY'S ONE DOOR (architect
// 2026-11-28: "we already have the precedent of some settings rows give a
// list and some give an input. Couldn't we just extend the precedent to a new
// type of page for calibration and tuning, with sliders, so I can visually
// tune and it actually updates the colors live. It shows me like a swatch and
// a palette ... And then on save, it would update just the one key, which
// would have all four values."; the whole interface live, "4. Yes"; the mock
// "Number 1, yes"). The settings page's row for the key
// (kSettingsCalibrationPageKey, settings_editor.h) swaps this page in under
// the same picker session, AN OVERLAY AS THE VALUE LIST IS, the settings
// page's second sub-page ("Just follow the precedent"): the folder overlay's
// seventh content (AppState::FolderOverlay::Owner::Calibration), the
// Settings key lit and live throughout, the tooltip lamp live, every other
// top-row key as under the settings page. It is no list: the view holds
// ELEVEN SLIDERS AND A SWATCH, no row, no highlight, no scroll. This header
// is the page's ONE OWNER of everything that is not pixels or a press body —
// the geometry, the value's place on a slider, the sliders' words, the
// swatch's tones; the painter (paint_handler.cpp's paint_calibration_page)
// and the press router (input_pointer.cpp's calibration arms of the folder
// overlay's press) both read it, so paint and hit cannot describe different
// sliders.
// The acts are the input handler's (open_calibration_page,
// calibration_page_set, the controls row's three, input_key_dispatch.cpp).
//
// THE PAGE, top to bottom in the view (folder_overlay::content_rect, the
// modal family's box's interior), NO LABEL, TITLE OR LEGEND (architect
// 2026-11-28: "I prefer no because that breaks the precedent. We could have
// tooltips instead for the sliders"):
//   ELEVEN SLIDER ROWS, ONE PER NUMBER OF THE KEY IN ITS ORDER — warmth,
//     tint, dark warmth, dark tint, gamma, then red, green and blue's hue
//     and saturation (kSliderWords, display_transform::kCalibrationNumbers)
//     — each a key's height (kKeyHeightU, 28 U), the first row's top the page
//     margin's pen under the view's top (kPageMarginPenU, 12 U), the rows a
//     run gap apart (kRunGapU, 6 U). On each, ARC'S SCALE (render.h's scrub
//     block) centered on the row, its trough from the page margin's pen
//     inside the view's left to a label's gap (kPageLabelGapU, 6 U) before
//     the value's slot, WITH NO PLAYED PART (the value is signed about the
//     trough's middle; paint_scale's `has_origin`), and THE VALUE, the row's
//     number in Regular 12 U in `text`, SIGNED (`0`, `+14`, `-8`;
//     value_text), right-aligned in a slot as wide as the widest spelling's
//     advance, `+100` (kValueSlotSpecimens; 27.03 U), rounded up to a whole
//     U, 28 U (the time label's slot rule, so nothing walks), the slot's
//     right edge the page margin's pen inside the view's right edge, on the
//     row's line-box baseline;
//   THE SWATCH, from kSwatchGapU under the last slider row to the view's
//     foot, edge to edge (swatch_tones below).
// On the tablet (200 %; the view x 0..2303, y 142..1307): the rows 56 device
//   px tall, 68 apart (56 + the 12 of the run gap), the first 166..221 (142 +
//   24) and the eleventh 846..901 (166 + 10 * 68), the trough x 24..2211, the
//   value's slot x 2224..2279, the knob 34 device px on each row's middle;
//   the swatch rows 926..1307 (902 + 24), eight fields of 288 columns.
//
// THE VALUE UNDER THE PEN (the scrub's mapping, render.h's scale_travel_x0 /
// scale_travel_span): the knob's center travels the trough less half a knob
// at each end, and the 201 values stand evenly on that travel — -100 at its
// left end, 0 at its middle, +100 at its right; a pen place gives THE
// NEAREST VALUE (value_at), and the knob is drawn AT ITS VALUE'S PLACE
// (knob_x: exact coverage, the drawing snapped to nothing but the value
// being whole).
//
// THE WORKING VALUE AND THE KEY (the invariant's one statement is at
// AppState::FolderOverlay::calibration): the page's eleven numbers are page
// state, the applied calibration follows them at every step, the key is
// written at Save alone, and outside the page the applied calibration is
// the key's.

#include "app_state.h"
#include "folder_overlay.h"   // content_rect, the view
#include "modal_box.h"        // THE PAGE MARGIN
#include "render.h"
#include "text_shape.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace calibration_page {

// DOES THE PAGE STAND? The folder overlay's owner tag, the panel's one
// standing predicate (folder_overlay_stands), naming this content.
inline bool stands(const AppState& a) {
    return a.folder_overlay.owner == AppState::FolderOverlay::Owner::Calibration;
}

// THE SLIDERS, ONE PER NUMBER OF THE KEY, IN THE KEY'S ORDER TOP TO BOTTOM
// (display_transform::kCalibrationNumbers, the `calibration` grammar's
// order, device_config.h): slider `slider`'s number is that table's member.
// Every caller passes a slider in [0, kSliderCount) (the layout's hit tests
// and the page's loops).
inline constexpr int kSliderCount = display_transform::kCalibrationNumberCount;
inline int number(const display_transform::Calibration& c, int slider) {
    return c.*display_transform::kCalibrationNumbers[slider];
}
inline int& number(display_transform::Calibration& c, int slider) {
    return c.*display_transform::kCalibrationNumbers[slider];
}

// THE SLIDERS' WORDS, ONE TABLE (architect 2026-11-28: "We could have
// tooltips instead for the sliders"): each slider's tooltip, its one name
// in Title Case, the thing it tunes named alone (the TEXT rule,
// redesign_button_tooltip's head), in the sliders' order —
// AppState::RedesignTooltip's Slider owner, painted by paint_shift_tooltip.
// Nothing else on the page carries a word.
inline constexpr const char* kSliderWords[] = {
    "Warmth",         "Tint",
    "Dark Warmth",    "Dark Tint",
    "Gamma",
    "Red Hue",        "Red Saturation",
    "Green Hue",      "Green Saturation",
    "Blue Hue",       "Blue Saturation",
};
static_assert(std::size(kSliderWords) == static_cast<size_t>(kSliderCount),
              "one word per slider");

// THE VALUE'S SPELLING ON THE PAGE: SIGNED, `0`, `+14`, `-8` (the mock's; a
// plus sign on a positive number, which the key's own spelling,
// format_calibration, carries none of).
inline std::string value_text(int v) {
    return v > 0 ? "+" + std::to_string(v) : std::to_string(v);
}
// The slot's specimens, the range's two ends: the widest spelling is one of
// them (the face's ten digits share one advance), and which one is the
// face's to say — in Liberation Sans the plus sign's advance is wider than
// the hyphen's, so `+100` is the widest.
inline constexpr const char* kValueSlotSpecimens[2] = {"-100", "+100"};

// THE SWATCH'S GAP UNDER THE LAST SLIDER ROW: THE PAGE MARGIN'S PEN, 12 U
// (kPageMarginPenU, modal_box.h), the sliders' block standing in the view at
// the margin on every side but the swatch's, which runs edge to edge.
inline constexpr double kSwatchGapU = kPageMarginPenU;

// THE GEOMETRY, ONE LAYOUT FOR THE PAINTER, THE PRESS, THE HOVER AND THE
// TOOLTIP (the head's THE PAGE): every length through scaled_px at its
// element. `row` a slider's row across the view's whole width (its damage:
// the knob's look and the value; and the tooltip's target, the slider's
// whole row: the pen anywhere on the slider asks, the number included);
// `item` the scale's item on it (scale_item_rect: the trough's columns by
// the knob's rows — the press's target, the scrub's); `slot` the value's
// slot; `swatch` the swatch's box, empty where the view leaves it no room.
struct Layout {
    GuiRect view{0, 0, 0, 0};
    std::array<GuiRect, kSliderCount> row{};
    std::array<GuiRect, kSliderCount> item{};
    std::array<GuiRect, kSliderCount> slot{};
    GuiRect swatch{0, 0, 0, 0};
};
// The value slot's width: the wider specimen's advance in the Body face
// rounded up to a whole U (the overlays' time label's slot rule,
// paint_handler.cpp's time_label_w_px).
inline int value_slot_w_px() {
    const double factor = gui_scale_factor();
    if (!(factor > 0.0)) return 0;
    const GuiFont font = gui_font(GuiFace::Body);
    double adv = 0.0;
    for (const char* specimen : kValueSlotSpecimens)
        adv = std::max(adv, text_shape::memoized_run(font, specimen)->width_px);
    return scaled_px(std::ceil(adv / factor), 1);
}
inline Layout layout(const AppState& a) {
    Layout l;
    l.view = folder_overlay::content_rect(a);
    if (l.view.w <= 0 || l.view.h <= 0) return l;
    const int pen    = scaled_px(kPageMarginPenU);
    const int row_h  = scaled_px(static_cast<double>(kKeyHeightU));
    const int gap    = scaled_px(static_cast<double>(kRunGapU));
    const int slot_w = value_slot_w_px();
    const int slot_x = l.view.x + l.view.w - pen - slot_w;
    const int trough_x0 = l.view.x + pen;
    const int trough_w =
        std::max(0, slot_x - scaled_px(kPageLabelGapU) - trough_x0);
    int y = l.view.y + pen;
    for (int i = 0; i < kSliderCount; ++i) {
        const size_t k = static_cast<size_t>(i);
        l.row[k]    = GuiRect{l.view.x, y, l.view.w, row_h};
        l.item[k]   = scale_item_rect(trough_x0, trough_w, l.row[k]);
        l.slot[k]   = GuiRect{slot_x, y, slot_w, row_h};
        y += row_h + (i + 1 < kSliderCount ? gap : 0);
    }
    const int swatch_y  = y + scaled_px(kSwatchGapU);
    const int view_foot = l.view.y + l.view.h;
    if (swatch_y < view_foot)
        l.swatch = GuiRect{l.view.x, swatch_y, l.view.w, view_foot - swatch_y};
    return l;
}

// THE KNOB'S PLACE FOR VALUE `v` on `item` (the head's THE VALUE UNDER THE
// PEN): its center's exact x on the travel, -kCalibrationRange at the
// travel's left end and +kCalibrationRange at its right.
inline double knob_x(const GuiRect& item, int v) {
    constexpr int r = display_transform::kCalibrationRange;
    return scale_travel_x0(item) +
           static_cast<double>(scale_travel_span(item)) *
               static_cast<double>(v + r) / static_cast<double>(2 * r);
}
// THE NEAREST VALUE TO THE KNOB CENTER `x` on `item`, clamped onto the range
// (a place off the travel takes its end's value); a travel with no span
// answers the middle, 0.
inline int value_at(const GuiRect& item, double x) {
    constexpr int r = display_transform::kCalibrationRange;
    const int span = scale_travel_span(item);
    if (span <= 0) return 0;
    const double t = (x - scale_travel_x0(item)) / static_cast<double>(span);
    const long v = std::lround(t * static_cast<double>(2 * r)) - r;
    return static_cast<int>(std::clamp<long>(v, -r, r));
}

// THE SLIDER WHOSE ITEM HOLDS THE POINT (x, y), or -1 — the press's target
// (the scrub's: the trough's columns by the knob's rows).
inline int slider_at_item(const Layout& l, int x, int y) {
    for (int i = 0; i < kSliderCount; ++i)
        if (rect_contains(l.item[static_cast<size_t>(i)], x, y)) return i;
    return -1;
}
// THE SLIDER WHOSE TOOLTIP TARGET HOLDS THE POINT (x, y), or -1: its whole
// row (`row`), the trough and the number alike, so the eleven are told apart
// without touching a knob.
inline int slider_at_target(const Layout& l, int x, int y) {
    for (int i = 0; i < kSliderCount; ++i)
        if (rect_contains(l.row[static_cast<size_t>(i)], x, y)) return i;
    return -1;
}

// A SLIDER'S KNOB'S FACE (AppState::FaceFades: Surface::Knob, its index the
// slider, the picker's stash owner and session — the controls row's stash,
// which names this page while it stands), the scrub knob's face on eleven
// knobs, under the same gate.
inline AppState::FaceFades::Face knob_face(const AppState& a, int slider) {
    return AppState::FaceFades::Face{AppState::FaceFades::Surface::Knob, slider,
                                     AppState::ModalDialogOwner::Picker,
                                     a.picker.session};
}
// IS KNOB FACE `f` ONE OF THIS PAGE'S (the picker's owner tag on a knob:
// the scrub's knobs carry the player's or the score viewer's).
inline bool is_page_knob(const AppState::FaceFades::Face& f) {
    return f.surface == AppState::FaceFades::Surface::Knob &&
           f.dialog_owner == AppState::ModalDialogOwner::Picker;
}
// A SLIDER'S KNOB AS IT STANDS: its disc's box at the working value's place
// (scale_knob_box), the tooltip's seat (above it, its left edge on the
// disc's) and, through its hull, the knob's fade's damage.
inline GuiRectF knob_box(const AppState& a, const Layout& l, int slider) {
    const GuiRect& item = l.item[static_cast<size_t>(slider)];
    return scale_knob_box(item,
                          knob_x(item, number(a.folder_overlay.calibration,
                                              slider)));
}

// THE SWATCH'S EIGHT FIELDS, LEFT TO RIGHT — THE LIST'S ONE STATEMENT
// (architect 2026-11-28: "It shows me like a swatch and a palette"; the
// mock): the title bar's `ground`, the body tone `body_face`, the canvas
// `waveform_canvas`, the plate's ink and core (`waveform_ink`,
// `waveform_core`; canvas, ink and core side by side as they stand on the
// plate), the accent `cue` (the lit key's face), `text`, and the standing
// card's red (`card_standing_fill`'s tone, opaque). Each a word of
// kArcDarkTones read as every painter reads it — the palette's member, the
// plate's two inks off the row's words, which the plate takes as no palette
// member (waveform_plate_inks) — and painted through set_palette_source, so
// each goes through the window's conversion and the calibration as every
// palette paint does: that is the point of the page.
inline constexpr int kSwatchFields = 8;
inline std::array<GuiColor, kSwatchFields> swatch_tones() {
    const GuiPalette& p = palette();
    return {p.ground,
            p.body_face,
            p.waveform_canvas,
            hex(kArcDarkTones.waveform_ink),
            hex(kArcDarkTones.waveform_core),
            p.cue,
            p.text,
            p.card_standing_fill};
}
// FIELD `k`'S BOX on `swatch`: the swatch's width split at k / 8, each edge
// on its exact place (exact coverage), the swatch's rows.
inline GuiRectF swatch_field(const GuiRect& swatch, int k) {
    const double w  = static_cast<double>(swatch.w);
    const double x0 = static_cast<double>(swatch.x) + w * k / kSwatchFields;
    const double x1 = static_cast<double>(swatch.x) + w * (k + 1) / kSwatchFields;
    return GuiRectF{x0, static_cast<double>(swatch.y), x1 - x0,
                    static_cast<double>(swatch.h)};
}

} // namespace calibration_page
