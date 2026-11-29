#pragma once

// THE CALIBRATION PAGE — THE `calibration` DEVICE KEY'S ONE DOOR, A PANEL
// OVER THE CANVAS'S LOWER HALF (architect 2026-11-28: "we already have the
// precedent of some settings rows give a list and some give an input.
// Couldn't we just extend the precedent to a new type of page for
// calibration and tuning, with sliders, so I can visually tune and it
// actually updates the colors live ... And then on save, it would update
// just the one key"; the whole interface live, "4. Yes"; and, on what he
// tunes to: "I used the upper half of the waveform to tune. That was the
// most helpful ... I would rather just have the swatch be ... something like
// the OSK that's like an overlay and it shows up at the bottom, but you
// know, leaving the top channel of the waveform visible. Yeah, actually
// that would be the most realistic"). The settings page's row for the key
// (kSettingsCalibrationPageKey, settings_editor.h) swaps this page in under
// the same picker session, AN OVERLAY AS THE VALUE LIST IS, the settings
// page's second sub-page ("Just follow the precedent"): the folder overlay's
// seventh content (AppState::FolderOverlay::Owner::Calibration), the
// Settings key lit and live throughout, the tooltip lamp live. It is no
// list: ELEVEN SLIDERS IN TWO COLUMNS, no row, no highlight, no scroll, NO
// SWATCH — THE REAL PICTURE IS THE SWATCH. This header is the page's ONE
// OWNER of everything that is not pixels or a press body — the geometry,
// the value's place on a slider, the sliders' words; the painter
// (paint_handler.cpp's paint_calibration_page) and the press router
// (input_pointer.cpp's calibration arms of the folder overlay's press) both
// read it, so paint and hit cannot describe different sliders.
// The acts are the input handler's (open_calibration_page,
// calibration_page_set, the controls row's three, input_key_dispatch.cpp).
//
// THE PANEL AND THE PICTURE ABOVE IT (the box's two rects are modal_box.h's,
// THE BOX AS PAINTED, AND THE AREA THE MODAL TAKES; the standing predicate
// calibration_panel_stands, app_state.h). WHILE THE PAGE STANDS THE MAIN
// PAGE STAYS ON SCREEN ABOVE IT: the title bar, the top icon row, the trim
// trough, the ruler, the marker lane and THE UPPER WELL OF THE CANVAS (the
// top channel) are painted as the main page paints them, on the state
// standing — the piece, the view, the zoom, the selection, the lamps — and
// THE PANEL, the modal family's box made shorter, takes the canvas from the
// stereo divider's rows down, its top line on the divider's own rows, its
// view the lower well's rows; the controls row ([Reset] [Cancel] [Save])
// and the status bar stand under it as under every overlay. EVERYTHING
// ABOVE THE PANEL IS A PICTURE ONLY ("2, agree"): the overlay claims the
// whole standing area, the trim lane's first row down, so nothing there
// takes a press, a hover, a hold, a double tap, a pan or a zoom, and no
// painted canvas is a navigation surface while a box stands
// (point_on_nav_surface, input_pointer.cpp); of the top icon row only SETUP
// (the lit opener, which leaves the whole panel, discarding as Cancel does)
// and TIPS act, AND EVERY KEY OF IT WEARS THE FACE THE MAIN PAGE WOULD GIVE
// IT, the lamps lit in the full accent ("the lamps would not be dark ...
// visible for purposes of tuning to the actual accent color": the
// exception's one statement at redesign_button_enabled's overlay arm,
// app_state.h). Nothing plays under it (the settings page's open ran the
// modal stop and no road under the overlay starts a play), so the picture
// above stands still but for what a step retunes.
//
// THE SLIDERS, in the view (folder_overlay::content_rect, the panel's
// interior), NO LABEL, TITLE OR LEGEND (architect 2026-11-28: "I prefer no
// because that breaks the precedent. We could have tooltips instead for the
// sliders"), IN TWO COLUMNS, NOTHING SCROLLING (to "two columns in place of
// a scroll": "One, agree"), ONE SLIDER PER NUMBER OF THE KEY IN ITS ORDER
// (kSliderWords, display_transform::kCalibrationNumbers): THE LEFT COLUMN,
// top to bottom, warmth, tint, dark warmth, dark tint, gamma (sliders 0 to
// 4, kLeftColumnSliders); THE RIGHT COLUMN red, green and blue's hue and
// saturation (5 to 10).
//   DOWN: each row a key's height (kKeyHeightU, 28 U), the first row's top
//     the page margin's pen under the view's top (kPageMarginPenU, 12 U),
//     the rows a run gap apart (kRunGapU, 6 U), both columns' first rows on
//     the same rows, the rest of the view its ground.
//   ACROSS: the columns stand the page margin's pen inside the view's left
//     and right edges, THE GUTTER between them kColumnGutterU, and are OF
//     EQUAL WIDTH — half of what the margins and the gutter leave, floored,
//     the left column from the left margin and the right column ending on
//     the right margin, SO AN ODD DEVICE PX IS THE GUTTER'S. In each column
//     ARC'S SCALE (render.h's scrub block) centered on the row, its trough
//     from the column's left to a label's gap (kPageLabelGapU, 6 U) before
//     the value's slot, WITH NO PLAYED PART (the value is signed about the
//     trough's middle; paint_scale's `has_origin`), and THE VALUE, the row's
//     number in Regular 12 U in `text`, SIGNED (`0`, `+14`, `-8`;
//     value_text), right-aligned in a slot as wide as the widest spelling's
//     advance, `+100` (kValueSlotSpecimens; 27.03 U), rounded up to a whole
//     U, 28 U (the time label's slot rule, so nothing walks), the slot at
//     the column's right end, on the row's line-box baseline.
// On the tablet (200 %; the view x 0..2303, y 773..1307, 535 rows): the rows
//   56 device px tall, 68 apart (56 + the 12 of the run gap), the first
//   797..852 (773 + 24), then 865..920, 933..988, 1001..1056, 1069..1124
//   and, the right column's alone, 1137..1192 (797 + 5 * 68) — 24 + 6 * 56
//   + 5 * 12 = 420 of the view's 535 rows, the 115 under them its ground;
//   the columns 1116 wide ((2304 - 2 * 24 - 24) / 2, no odd px): the left
//   x 24..1139, its trough x 24..1071 (1048 wide) and its slot x 1084..1139;
//   the gutter x 1140..1163; the right x 1164..2279, its trough x 1164..2211
//   and its slot x 2224..2279; the knob 34 device px on each row's middle.
//
// A SLIDER THAT DOES NOT FIT IS NOT LAID (the rule's one statement at
// `laid` below; the planner's, 2026-11-29): the view is the lower well,
// which shrinks as gui_scale grows, and a slider whose cell would not stand
// whole inside it is left out whole — not painted, no press, no hover, no
// tooltip — its number keeping the value it holds. ON THE TABLET'S 1440 ROWS
// ALL ELEVEN ARE LAID UP TO gui_scale 237: the lanes above the canvas are
// 118 U, those under it 66 U and the divider 1 U, so the lower well is
// (144000 / s - 185) / 2 U against the 210 U the six rows need from the
// view's top (12 + 6 * 28 + 5 * 6), which holds unrounded to 238.0; by the
// lane table's own rounding at the element, at 237 the view is 503 rows
// against 494 needed (28 + 6 * 66 + 5 * 14), and at 238 it is 500 against
// 501 (29 + 6 * 67 + 5 * 14), where the right column's sixth, Blue
// Saturation, is the first left out; the fifth row goes from 268.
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

// THE COLUMNS (the head's THE SLIDERS). THE LEFT COLUMN HOLDS THE WHITE
// POINT'S TWO (warmth, tint), THE DARK END'S TWO (dark warmth, dark tint:
// the tone curves' balance at the dark end, the transform's own step, not
// the white point's) AND THE GAMMA, sliders 0 to 4 of the key's order, THE
// RIGHT THE THREE PRIMARIES' HUE AND SATURATION, 5 to 10 — the key's own two
// halves, so the split is the grammar's and no slider is reordered.
inline constexpr int kLeftColumnSliders = 5;
static_assert(kLeftColumnSliders > 0 && kLeftColumnSliders < kSliderCount,
              "both columns hold a slider");
// THE GUTTER BETWEEN THE TWO COLUMNS: THE PAGE MARGIN'S PEN, 12 U
// (kPageMarginPenU, modal_box.h) — the air round the sliders' block is the
// air between its columns. THE NUMBER IS THE PLANNER'S (2026-11-28), not a
// ruling: the architect's to change.
inline constexpr double kColumnGutterU = kPageMarginPenU;

// THE GEOMETRY, ONE LAYOUT FOR THE PAINTER, THE PRESS, THE HOVER AND THE
// TOOLTIP (the head's THE SLIDERS): every length through scaled_px at its
// element. `row` A SLIDER'S CELL, its column's width by its row — its
// damage (the knob's look and the value both stand inside it) and the
// tooltip's target (the pen anywhere on the slider asks, the number
// included; the other column's slider on the same rows is another cell);
// `item` the scale's item on it (scale_item_rect: the trough's columns by
// the knob's rows — the press's target, the scrub's); `slot` the value's
// slot. A SLIDER THAT IS NOT LAID (`laid` below) HOLDS THREE EMPTY RECTS.
struct Layout {
    GuiRect view{0, 0, 0, 0};
    std::array<GuiRect, kSliderCount> row{};
    std::array<GuiRect, kSliderCount> item{};
    std::array<GuiRect, kSliderCount> slot{};
};
// IS SLIDER `slider` LAID — A SLIDER THAT DOES NOT FIT IS NOT LAID, THE
// RULE'S ONE STATEMENT (THE PLANNER'S DERIVATION, 2026-11-29, from the top
// icon row's precedent, "a top-row member that no longer fits is dropped
// whole"; no ruling, the architect's to change): A SLIDER WHOSE CELL DOES
// NOT STAND WHOLE INSIDE THE VIEW IS NOT LAID — `layout` leaves its `row`,
// `item` and `slot` empty — SO IT IS NOT PAINTED AND TAKES NO PRESS, NO
// HOVER FACE AND NO TOOLTIP, AND ITS NUMBER KEEPS THE VALUE IT HOLDS (Reset
// still zeroes all eleven and Save writes all eleven as they stand). The
// view is the lower well's rows, a leftover of the lane table that shrinks
// as gui_scale grows, so without the rule a row past the view's foot would
// be cut by the painter's clip or not painted at all and still answer a
// press on the box's foot line and the controls row under it. No slider is
// cut: the cell stands whole or not at all (the head gives the tablet's
// largest scale with all eleven). ITS READERS, every site that would act on
// a slider's rects: the painter's loop (paint_calibration_page), the two
// hit tests below (an empty rect contains no point, so the press's claim,
// the knob's hover walk and the tooltip's walk find no unlaid slider),
// knob_box (an empty box), the knob's hover gate
// (GuiInputHandler::hover_face_live), the tooltip's painter
// (paint_shift_tooltip) and the grab's motion arm
// (update_folder_overlay_press_motion); a damage of an empty `row` declares
// nothing (Viewport::invalidate_rect).
inline bool laid(const Layout& l, int slider) {
    if (slider < 0 || slider >= kSliderCount) return false;
    const GuiRect& r = l.row[static_cast<size_t>(slider)];
    return r.w > 0 && r.h > 0;
}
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
    const int gutter = scaled_px(kColumnGutterU);
    const int row_h  = scaled_px(static_cast<double>(kKeyHeightU));
    const int gap    = scaled_px(static_cast<double>(kRunGapU));
    const int label  = scaled_px(kPageLabelGapU);
    const int slot_w = value_slot_w_px();
    // The two columns' width, equal: half of what the margins and the
    // gutter leave, floored; the right column ends on the right margin, so
    // an odd device px widens the gutter.
    const int col_w = std::max(0, (l.view.w - 2 * pen - gutter) / 2);
    const int col_x[2] = {l.view.x + pen,
                          l.view.x + l.view.w - pen - col_w};
    const int top = l.view.y + pen;
    for (int i = 0; i < kSliderCount; ++i) {
        const size_t k   = static_cast<size_t>(i);
        const int column = i < kLeftColumnSliders ? 0 : 1;
        const int line   = column == 0 ? i : i - kLeftColumnSliders;
        const int x      = col_x[column];
        const int y      = top + line * (row_h + gap);
        // A cell that does not stand whole inside the view is not laid
        // (`laid`'s rule): its three rects stay empty.
        if (col_w <= 0 || row_h <= 0 || x < l.view.x ||
            x + col_w > l.view.x + l.view.w ||
            y + row_h > l.view.y + l.view.h)
            continue;
        const int slot_x = x + col_w - slot_w;
        l.row[k]  = GuiRect{x, y, col_w, row_h};
        l.item[k] = scale_item_rect(x, std::max(0, slot_x - label - x),
                                    l.row[k]);
        l.slot[k] = GuiRect{slot_x, y, slot_w, row_h};
    }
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
// (the scrub's: the trough's columns by the knob's rows). Never a slider
// that is not laid: its item is empty and holds no point (`laid`).
inline int slider_at_item(const Layout& l, int x, int y) {
    for (int i = 0; i < kSliderCount; ++i)
        if (rect_contains(l.item[static_cast<size_t>(i)], x, y)) return i;
    return -1;
}
// THE SLIDER WHOSE TOOLTIP TARGET HOLDS THE POINT (x, y), or -1: its own
// cell (`row`: its column's width by its row), the trough and the number
// alike, so the eleven are told apart without touching a knob. Never a
// slider that is not laid (an empty cell, `laid`).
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
// disc's) and, through its hull, the knob's fade's damage. AN EMPTY BOX for
// a slider that is not laid (`laid`): no seat and no damage.
inline GuiRectF knob_box(const AppState& a, const Layout& l, int slider) {
    if (!laid(l, slider)) return GuiRectF{0.0, 0.0, 0.0, 0.0};
    const GuiRect& item = l.item[static_cast<size_t>(slider)];
    return scale_knob_box(item,
                          knob_x(item, number(a.folder_overlay.calibration,
                                              slider)));
}

} // namespace calibration_page
