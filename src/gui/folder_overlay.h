#pragma once

// THE FOLDER OVERLAY — the LIST PANEL (architect design 2026-08-28), laid in
// the modal family's box (modal_box.h). ONE WIDGET, SEVEN CONTENTS: the RENDER
// PLAYER's output folders and their wavs, the OPEN PROJECT PICKER's valid
// project folders, THE SETTINGS PAGE's sixteen keys as `key=value` lines
// (architect 2026-10-28: "yes" to the list; no title row, architect
// 2026-11-22: "the user is expected to have expert knowledge") — the
// fourteen editable keys of kSettingsEditorKeys (`calibration`'s a disabled
// row while true colors is off) and, among the piece's
// lines, `scale` and `bpm` as disabled rows (architect 2026-10-29) — and
// THE VALUE LIST, one listed key's values, the page's row for that key's
// content (architect 2026-10-25: "maybe a drop down would make it quicker,
// because I don't like having to type it in every time. We rejected drop
// downs because it was too much work to make them Windows identical, but
// now we don't have the responsibility" — "brief it as a scrolling list",
// "Yes"; this widget as it stands, no new chrome) — for the four keys of
// kSettingsValueListKeys (settings_editor.h), a SUB-PAGE of the settings
// page, whose Cancel and commit return to the page on that key's row
// and whose opener key closes the whole panel (architect 2026-10-28 night,
// GuiInputHandler::return_to_settings_page); THE CALIBRATION PAGE
// (architect 2026-11-28; calibration_page.h, its one owner), the page's row
// for `calibration`'s content, the settings page's SECOND SUB-PAGE in the
// value list's shape — the same opener, Cancel and Save returning to the
// page on that row — BUT NO LIST AND A SHORTER BOX: eleven sliders in two
// columns, no swatch, no row, no highlight and no scroll, IN A BOX PAINTED
// FROM THE STEREO DIVIDER'S ROWS DOWN, the main page on screen above it as
// a picture only (modal_box.h's THE BOX AS PAINTED, AND THE AREA THE MODAL
// TAKES; the panel still takes the whole standing area, surface_rect
// below), its painter
// (paint_handler.cpp's paint_calibration_page) and its press (the slider's
// grab on this panel's own press arm, input_pointer.cpp) its own, every
// mechanism below that walks rows walking none there; and THE TRIM PRESETS LIST
// (architect 2026-10-28 night), the piece's named trim windows
// (trim_presets_file.h), each row the preset's name alone
// (build_trim_presets_rows), a row's tap applying
// its pair to the active tab's trim, framing it and closing the list
// (architect 2026-11-19),
// its controls row the render player's shape — the highlight pair, Save,
// Save As, Rename, Delete, Render and Close (architect 2026-11-25), one cluster flush right (his word: "we
// would be breaking symmetry if we did it differently"); and THE BPM FORM (architect
// 2026-10-29: "since settings has a multiline page, we should make bpm a
// form like settings"), the settings page's shape — the
// sweep's three `key=value` lines, `beats=`, `low=` and `high=`, a row's tap
// opening the line editor on it — its controls row Cancel and Render in the
// trim list's cluster.
// Which one fills it is
// AppState::FolderOverlay::owner, and that tag IS the standing predicate
// (folder_overlay_stands, app_state.h; stands() below forwards to it). This
// header is the panel's ONE OWNER of everything that is not pixels, a press
// body or a content: the geometry (the view, the row pitch, the scroll
// clamp), the one walk over the rows, and the highlight and scroll mechanics
// every content drives.
// The PAINTER lives in paint_handler.cpp beside every other painter
// and the PRESS ROUTER in input_pointer.cpp beside every other press router;
// both walk this file's row table through the one walker below, so paint and
// hit cannot describe different rows. The ROW TABLE ITSELF is
// AppState::folder_overlay (app_state.h), where its every field is described.
//
// WHAT IT IS. A flat list of rows, EVERY ROW A DRAWING AND A NAME —
// FOLDER rows and WAV rows; PLAIN rows wearing their listing's opener key's
// drawing (architect 2026-11-22: the settings page's key lines and the
// value lists' values SETUP's gear, the trim presets PRESETS' bookmark, the
// BPM form's three lines BPM's note; paint_list_view's
// list_row_drawing); and the INERT rows, which the
// highlight never stands on (row_is_inert, the walk below): the page's
// DISABLED rows, drawing and name in the dim print (`text_dim`), the `scale`
// and `bpm` lines (architect 2026-10-29). NO LIST CARRIES A TITLE ROW
// (architect 2026-11-22). Every list seats its rows alike: the drawing's box
// 6 U in, the name at 28 U, cut 6 U inside the right edge (the painter's
// names' column, paint_list_view) — painted in THE MODAL FAMILY'S BOX
// (architect 2026-10-14, modal_box.h, the one owner of the shape:
// "overlays/modals can take over the area from the trim bar on down, with
// just the bottom new border remaining"): from THE TRIM LANE'S FIRST ROW
// down, one box — THE VIEW between two lines, no frame — and under it the
// CONTROLS ROW on the bottom icon row's rows (paint_modal_dialog) — so
// EVERY LANE FROM THE TRIM LANE TO THE BOTTOM ICON ROW is under it, and THE
// TOP ICON ROW STANDS ABOVE IT, as the main page paints it: every top-row
// key greys through redesign_button_enabled's overlay arm but each
// content's opener key, its own closer (is_folder_overlay_opener), and the
// tooltip lamp (overlay_admits_button, architect 2026-11-10); a lit key
// left dead keeps its lit face, dimmed (architect 2026-11-11,
// redesign_button_selected's head) — UNDER EVERY CONTENT BUT THE
// CALIBRATION PAGE, above whose panel the dead keys wear the main page's
// faces, a lit one the full accent (architect 2026-11-28; the exception's
// one statement at redesign_button_enabled's overlay arm). The waveform's own
// passes paint nothing
// (onscreen_keyboard::waveform_paint_area, whose gate reads both tenants and
// whose clip reads the STANDING one's own rect as painted, and which this
// panel reduces to a zero-height rect, its top above the canvas's) while the
// lanes it covers paint and are covered — BUT UNDER THE CALIBRATION PAGE,
// whose shorter box leaves the lanes and the canvas's upper well painted
// and seen above it, inert inside this panel's claim (architect
// 2026-11-28). THE VIEW'S EDGE IS THE PANEL'S ONE
// EDGE; the FIRST ROW STANDS UNDER THE LIST'S HEAD PAD, which seats its
// capitals on THE PAGE MARGIN's top and scrolls with the rows (head_pad_px
// below; architect 2026-11-20), no header above it.
// The architect's ruling (2026-08-28): no use of the panel needs typing.
// So THE OVERLAY AND THE KEYBOARD NEVER BOTH STAND, structurally rather
// than by a gate term: the panel's owners are modes that are not editors
// (the record is at
// onscreen_keyboard::stands). Unlike the keyboard the panel holds
// VARIABLE-LENGTH content and
// SCROLLS when a listing outgrows the band — the band's own drag, and the
// highlight buttons' row walk keeping the focused row visible. No header
// row, no columns, no scrollbar: the offset is the
// whole scroll state, and an over-long listing simply scrolls. A LISTING
// OPENS WITH ITS LIT ROW CENTERED in the band, as close to center as the
// listing's ends allow (scroll_row_centered, architect 2026-10-26), and AT
// ITS TOP WITH NO ROW LIT (the rule below); every
// later walk moves the offset by the least amount (scroll_row_into_view);
// A TAP ON A ROW MOVES IT NOT AT ALL (seat_tapped_row, architect
// 2026-11-21).
//
// A ROW IS LIT ONLY WHERE IT REFLECTS SOMETHING; OTHERWISE NO ROW IS LIT
// (architect 2026-11-27: "when you open a list, like the player, the
// picker, or the settings, by default, one option is selected ... it
// seemed awkward because I had picked or done something to another item
// and it ended up on the first. Like a file manager, for example, if I
// delete a file, it won't automatically select the first file on the list.
// It'll just have no selection." — "Agree"). THE RULE'S ONE STATEMENT; the
// sites cite it. A lit row reflects the open project (the picker), a
// setting's current value (a value list), the playing render
// (GuiRenderPlayer::play_wav) or the transport's item at an entry, the
// folder just left by Up (GuiRenderPlayer::up), the preset whose pair is the
// trim or the one just saved or named (open_trim_presets and its re-lists),
// the settings row or BPM field just edited (the sub-page's return onto its
// row), and the row the user tapped or walked to; every other open seats
// NONE (-1, highlight_row's own value of "none" on a non-empty listing as on
// an empty one: set_highlight(-1)), and AFTER EVERY DELETE NO ROW IS LIT
// (architect 2026-11-27: "None"; GuiRenderPlayer::delete_render,
// delete_batch_folders, confirm_trim_preset_delete, each keeping the list's
// scroll where the rows allow). FROM NONE the walk takes THE FIRST ROW in
// either direction (move_highlight_target), the render player's Play
// resumes a bound item listed there or plays the listing's first render
// (render_player_band_row), and the car's two steps start from the row its
// title names, as if it were lit — the car has no display for the highlight
// (GuiRenderPlayer::car_origin_row, render_player.h's THE CAR'S OWN ACTS,
// architect 2026-11-27); the painter lights nothing and every ACTING row hovers
// (an inert row never does, the hover's gate, row_is_inert).
//
// THE BAND IS THE MODAL FAMILY'S AND THE ROW IS THE LIST'S. Two owners,
// neither restated here:
//   * THE BAND is the family's PANEL and its rows live in the BOX'S INTERIOR
//     (modal_box.h: modal_panel_rect, modal_box_interior_rect). ITS HEIGHT IS
//     FIXED, every time it stands, whatever the listing's length — architect
//     2026-08-28: "we should automatically make the height ... so that it's
//     not a fluid height — it's always a fixed height": a panel that grew
//     with its content jumped under the pointer as the listings changed
//     size. A SHORT LISTING LEAVES THE REST OF THE VIEW EMPTY and a long one
//     scrolls. The content's height
//     stays the SCROLL CLAMP's input and is nothing else's.
//   * THE ROW IS THUNAR'S DETAILS ROW, GIVEN AIR (architect 2026-11-19:
//     "use tunar"; the height ours, architect 2026-11-21): a row 24 U,
//     edge to edge, no gap (kListRowU below, where Thunar's own and the air
//     are told). A
//     NAME TOO LONG FOR THE LINE RUNS OFF THE EDGE — no wrap, no ellipsis
//     ("project and file names will be short"), the painter cutting it 6 U
//     inside the view's right edge, the drawing's margin's twin
//     (paint_handler.cpp's THE ROW'S DRAWING AND NAME; architect 2026-11-22).
// The panel's own authored number is the row height below; the head
// pad is derived (head_pad_px), the margin's two numbers modal_box.h's.
//
// THE FACES ARE THUNAR'S LIST UNDER ARC (architect 2026-11-19; the ladder at
// the painter, paint_list_view): the
// box's interior is THE VIEW, the canvas's
// tone (`ruler_face`, Arc's $base_color 404552), a surface you pick from,
// a line above and below it and no frame. IT COVERS EVERY CONTENT, this one
// widget being every list in the product (the player's folders and wavs,
// the project picker's projects, the settings page's keys, the value
// list's values, the trim presets, the BPM form); the controls row under it
// — the transport, the scrub, the buttons — stands on the body tone. A
// resting row paints no fill at all, and the highlighted row — and the row
// under a press, the same look (Thunar is single-click) — is a flat fill in
// the selection pair (`selection_fill` under `selection_text`) across the
// view's whole width. A ROW A TAP WOULD ACT ON HOVERS under the pen (architect 2026-11-21: "I'd like to
// add hover"): across the same width, `list_hover_face`, ARC'S OWN
// `row.activatable:hover`, 3 % white over the view's tone (the same day: "I
// prefer to go more truthful. It just needs to be very subtle."; its line
// of kArcDarkTones, gui_theme.h), in at once
// and out over Arc's row transition (the look at paint_handler.cpp's THE
// LIST VIEW; the state, the gate and the fade AppState::FaceFades; the
// inventory at GuiInputHandler::pen_hot_latch_),
// NO ALTERNATING ROWS, no scrollbar.
//
// THE ROWS ARE CHROME (the timing doctrine at GuiInputHandler::on_key): a
// row press ARMS —
// the same press may become the band's scroll drag, so the row's identity is
// not certain at the press — and A MOTIONLESS LIFT HIGHLIGHTS THE ROW AND
// THEN OPENS IT, the highlight seated where the row stands and the list
// not scrolled (seat_tapped_row, architect 2026-11-21: the press never
// scrolls). A CLICK ACTIVATES (architect 2026-08-29): Plasma's
// single-click, which he runs, and GNOME's touch agree. The arm's whole state is
// AppState::FolderOverlayPress; a ctrl press on a row is a consumed no-op
// (claim_folder_overlay_press), and no row reads a modifier or a hold.
// WHAT THE OPEN ACT MEANS IS THE OWNER'S (a lift highlights under every
// owner): under the PLAYER an open enters a folder or plays a wav; under
// the PROJECT PICKER it reopens the row's project; under the SETTINGS PAGE
// it closes the page and opens the settings editor on the row's key, its
// entry the key's value alone (architect 2026-11-19; the value sub-page,
// architect 2026-11-20), whose Enter and Esc reopen
// the page on that row (architect 2026-10-28 night,
// GuiInputHandler::handle_settings_editor_key), on the row of a key with
// a value list swaps that list in, and on the `calibration` row swaps the
// calibration page in (open_calibration_page; settings_page_commit, the
// three doors' fork); the calibration page has no row (its press is a
// slider's, calibration_page.h); under
// the VALUE LIST
// it commits the row's value to the listed key and returns to the settings
// page on that key's row (value_list_commit, return_to_settings_page);
// under the TRIM PRESETS LIST the row's tap
// applies the row's preset to the active tab's trim, frames it and closes
// the list (trim_presets_apply; the close architect
// 2026-11-19: "On selecting a trim preset, the overlay should
// close."); under
// the BPM FORM it opens the line editor prefilled
// with the row's value, its line past the `=`, the form closing until the
// editor's return
// (bpm_form_commit). AN
// INERT ROW HAS NO OPEN and no
// highlight: its motionless lift is a consumed nothing
// (finish_folder_overlay_release asks row_is_inert). THE ROW'S TAP (its
// press-and-lift) IS THE ONE ROAD TO THE OPEN ACT: no Enter reaches a row,
// no on-screen keyboard standing under a list. The fork is at the press
// router (GuiInputHandler::folder_overlay_open_row, its one caller the
// row's release), never here — the panel knows rows, not projects.

// THIS HEADER DELIBERATELY DOES NOT INCLUDE onscreen_keyboard.h, and the
// dependency runs the other way (that header includes this one, for the
// panel's standing in its slot comparator and the modal family's box in
// waveform_paint_area): the panel borrows nothing from the keyboard, and
// its band is the modal family's (modal_box.h).
#include "app_state.h"
#include "modal_box.h"
#include "render.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace folder_overlay {

// -- The geometry ------------------------------------------------------------
//
// THE ROW IS THUNAR'S DETAILS ROW AT 9 pt, GIVEN AIR (architect 2026-11-19,
// "use tunar", at 12 U text;
// THE HEIGHT OURS, architect 2026-11-21, below): the panel owns the
// row height, the row's face and baseline (kListRowFace,
// row_baseline_px) and the head pad derived from them (head_pad_px); the
// row's drawing and its pens stand at the painter's own constants
// (paint_handler.cpp's THE LIST VIEW, kListDrawing*), the right cut too
// (the box's 6 U margin's twin, architect 2026-11-22).

// THE CARDS' FOOT MARGIN (notifications.cpp, its one reader): ONE U, the
// line rule's hairline_px (render.h: 2 device px on
// the tablet at 200 %, 1 at 100 % and below). The rows read none of it:
// they stand edge to edge across the view under the head pad (below).
inline int pad_px()               { return hairline_px(); }

// THE ROW HEIGHT — OURS, architect 2026-11-21 ("the lists
// look too crowded ... Whenever there's like a single entry text box, that
// looks good ... We don't have to make the list height that tall, but you
// know, I think a little more than what we have now would be good"): A
// LIST ROW kListRowU = 24 U (48 device px on the tablet at 200 %) — a
// little more than Thunar's 20 U, not as tall as the entry's 28 U (the
// value sub-page's, kEntryHeightU); its 14 U line box with 5 U of air above
// and below. ONE NAMED NUMBER, so his glass
// moves it in one line; through scaled_px, rounded at the element,
// floored at one. (Thunar's own, measured on his shot at 9 pt: the row
// 20 U, 3 + 14 + 3 — ours 4 U taller, 2 U more air above and below.)
// EVERYTHING ELSE OF THE LIST FOLLOWS FROM IT: the baseline (row_baseline_px), the
// head pad (head_pad_px), the content's height and so the scroll ceiling, every
// row's rect and so the walks, the centering, the hit test and the damage,
// and the row's drawing, centered in the list row (paint_handler.cpp's
// kListDrawingYU). THE ROWS STAND
// EDGE TO EDGE ACROSS THE VIEW: no inset at its sides, no gap between rows
// (Thunar's list draws none) — so the lit row's bar runs the view's whole
// width — and over the first row THE HEAD PAD (head_pad_px below), the one
// length of the list that is no row. EVERY LIST AND EVERY ROW KIND STANDS
// ON IT — the render player's folders and wavs, the project picker, the
// settings page, its value lists, the trim presets, the BPM form; no list
// carries a title row (architect 2026-11-22).
inline constexpr double kListRowU = 24.0;
inline int list_row_height_px() { return scaled_px(kListRowU, 1); }
// IS A ROW OF THIS KIND INERT (the walk's row_is_inert below asks it of an
// index): a Disabled row.
inline bool row_kind_is_inert(AppState::FolderOverlayRow::Kind kind) {
    return kind == AppState::FolderOverlayRow::Kind::Disabled;
}

// A ROW'S TEXT SEAT, ONE DEFINITION FOR THE PAINTER AND THE HEAD PAD: its
// FACE, the Regular 12 U (GuiFace::Body, gui_font.h), every kind alike —
// and its BASELINE'S DEPTH UNDER THE ROW'S TOP by the line-box rule in the
// row's height (render.h's line_box_baseline: the 14 U line box 5 U down in
// the 24 U row, +16 U; one whole-U offset, 32 device px on the tablet at
// 200 %). The painter seats the row's text at its real top plus this depth
// (paint_handler.cpp's paint_list_view); the head pad below reads the same
// depth, so the pad cannot seat a baseline the painter does not draw.
inline constexpr GuiFace kListRowFace = GuiFace::Body;
inline double row_baseline_px() {
    return line_box_baseline(gui_font(kListRowFace), 0.0,
                             static_cast<int>(kListRowU));
}

// THE HEAD PAD (architect 2026-11-20; THE PAGE MARGIN's top,
// modal_box.h, the rule's owner: "the ink stands 13 W from the view's top
// and from its left" — "1 agree" / "2 agree"): A PAD OF CONTENT OVER THE
// FIRST ROW that puts THE FIRST LINE'S CAP TOP kPageMarginCapTopU (13 U)
// UNDER THE VIEW'S TOP at scroll 0. THE RULE IS THE CAP TOP AND THE
// PAD IS DERIVED, never an authored number (modal_box.h's
// page_margin_head_pad_px, the arithmetic's one definition, the two pages'
// first line reading it too): the margin's 13 U less the cap
// top's depth inside the first row — the row's baseline (row_baseline_px)
// less its face's cap band (gui_font_cap_px, the file's own unhinted "H",
// the metric every placement reads); every row being one height and one
// face, the pad is one length for every list.
// A WHOLE NUMBER OF DEVICE PX, ROUNDED AT THE ELEMENT (std::nearbyint): the
// pad is a layout length — the rows under it are whole-pixel boxes at rest
// (the hit test, the clip and the damage read them; a lit row's bar fills
// whole rows; the text stands on a whole baseline, where the hinter's whole
// rows are painted as fitted) and the scroll's walls are whole (clamp_scroll).
// The baseline's depth being whole, rounding the pad IS rounding the cap
// band to whole rows, which is what the slight hinter does to the "H"
// (gui_font_bundled.cpp's head), so the painted capitals' first row stands
// at the margin exactly. ON THE TABLET (200 %; the cap band 16.51 px of the
// 24-px em, 17 rows as hinted; the view's top row 142, the margin row 168;
// the row 24 U), every list alike — the picker, the player,
// the settings page, a value list, the trim presets, the BPM form: the caps
// 32 − 16.51 = 15.49 px deep, the pad 26 − 15.49 = 10.51 -> 11 px; the
// first row 153..200, its baseline 185, the painted caps' first row 168
// (the unhinted band's top 168.49).
// IT IS CONTENT, AND IT SCROLLS WITH THE ROWS (GTK's padding inside the
// scrolled content): the content's height counts it (content_height_px),
// the one walk starts under it (for_each_row), so the scroll ceiling, every
// row's rect, the keep-visible walks, the centering, the painter and the
// hit test follow from this one definition. IT
// PRESSES NOTHING: it lies in no row's rect, so row_at answers -1 on it —
// a press there is claimed by the band and arms nothing, no highlight, no
// open and no scroll drag, exactly as a press on the empty view under a
// short listing's last row (claim_folder_overlay_press, input_pointer.cpp:
// one rule for every point of the view that is no row). NO FOOT PAD: the
// last row may end on the view's foot. An empty listing has none.
inline int head_pad_px(const AppState::FolderOverlay& ov) {
    if (ov.rows.empty()) return 0;
    return page_margin_head_pad_px(gui_font(kListRowFace), row_baseline_px());
}

// (THE BAND OWNS NO LINE OF ITS OWN — the lines above and below the view are
// the modal family's box's outer rows, modal_box.h.)

// -- Standing ----------------------------------------------------------------

// DOES THE PANEL STAND? THE OWNER TAG DECIDES and this is the panel's own
// name for that one question (the predicate itself is folder_overlay_stands,
// app_state.h — it has to live there because that header's own predicates
// read it: the slot's two tenants are named from both ends). EVERY paint
// site and EVERY hit site asks this and nothing else.
inline bool stands(const AppState& a) {
    return folder_overlay_stands(a);
}

// -- The surface's rect ------------------------------------------------------

// The content's whole height: the head pad (head_pad_px, content like the
// rows) and every row's height, top to bottom, no gap and no foot pad. Zero
// for an empty listing.
// IT SIZES NOTHING (the band's height is fixed, architect 2026-08-28): its ONE
// consumer is the scroll ceiling below, which is how far the content runs
// past the band.
inline int content_height_px(const AppState::FolderOverlay& ov) {
    int h = head_pad_px(ov);
    return h + static_cast<int>(ov.rows.size()) * list_row_height_px();
}
inline int content_height_px(const AppState& a) {
    return content_height_px(a.folder_overlay);
}

// THE BAND: THE MODAL FAMILY'S PANEL (architect 2026-10-14, modal_box.h —
// the box, from the line under the top icon row to the line over the bottom
// icon row), a FIXED height
// whatever the listing's length (architect 2026-08-28, the ruling above).
// Like the keyboard's own accessor it does not ask whether the panel stands.
//
// IT IS THE PANEL'S ONE RECT, and that is what the fixed height buys: the
// band a damage must erase is the band that was painted, so a listing that
// SHRANK leaves nothing standing above a shorter one and there is no second
// "the band at its ceiling" rect to remember to use (a rect exists iff it
// answers a question). It is what
// a list's painter grounds, what a damage erases and what the band's OUTER
// CLAIM contains — the press router asks this rect to decide that the band,
// not the waveform under it, owns the press. The controls row under it is
// the modal dialog's (paint_modal_dialog), never this claim's. The rows are
// painted and hit inside the content rect below, the box's interior.
// IT IS THE AREA THE PANEL TAKES, THE STANDING BOX ALWAYS (modal_box.h's
// modal_panel_rect; architect 2026-11-28): under the calibration page the
// box AS PAINTED is shorter (modal_box_rect, the stereo divider's rows
// down) and this rect is not — so the trim bar, the ruler, the marker lane
// and the upper well painted above that box lie inside this claim, opaque
// to the pointer and off the pan zone, and a damage of this rect repaints
// them with the panel.
//
// A degenerate stack answers a zero-height rect, which the painter and the hit
// test already read as nothing. An EMPTY LISTING is a painted band with no
// rows in it — two contents can stand empty: the `noise` key's value
// list with no folder under `noise/`, and the trim presets list before its
// first preset is saved or over a file read as malformed (the player refuses with
// "Nothing to play: no renders under tmp/", the project picker
// always lists at least the project that is open, the settings page its
// key rows (the editable keys plus the inert `scale` and
// `bpm`), the BPM form its three, and every other value list its key's
// whole domain). THE CALIBRATION PAGE HOLDS NO ROW BY DESIGN: its view is
// its sliders' (calibration_page.h).
// THE KEYBOARD NEVER STANDS UNDER IT (the record at onscreen_keyboard::stands),
// so the surface is the standing box over the lanes, nothing of the
// keyboard's to cut from it.
inline GuiRect surface_rect(const AppState& a) {
    return modal_panel_rect(a);
}

// The rows' band: THE BOX'S INTERIOR AS PAINTED, THE VIEW
// (modal_box_interior_rect) — from the row under the top icon row's line to
// the row over the bottom icon row's line, the panel's whole width (edge to
// edge); under the calibration page, which has no row, the shorter box's
// interior, the lower well's rows, where its sliders are laid
// (calibration_page::layout).
// Every geometry below reads this and not the surface — the rows,
// the scroll ceiling, the keep-visible walk, the painter's row-walk clip and
// row_at's containment — so a row can never paint onto the lines round the
// view or be pressed through them. AT SCROLL 0 THE HEAD PAD STANDS ON THE
// VIEW'S TOP ROWS AND THE FIRST ROW UNDER IT (head_pad_px), no header above
// — no folder name over the player's list (architect 2026-10-14: "it was
// icon padding but no icon, the dividing line sits awkwardly").
inline GuiRect content_rect(const AppState& a) {
    return modal_box_interior_rect(a);
}

// -- The scroll state --------------------------------------------------------

// The scroll offset's ceiling over a band `band`: how much of the content
// (the head pad and the rows) lies past it.
inline int max_scroll_px(const AppState::FolderOverlay& ov,
                         const GuiRect& band) {
    return std::max(0, content_height_px(ov) - band.h);
}
inline int max_scroll_px(const AppState& a) {
    return max_scroll_px(a.folder_overlay, content_rect(a));
}

// THE ONE CLAMP of the scroll offset onto [0, max_scroll_px]. Every writer
// (the drag, the row walk, the listing rebuild) calls it after its
// write, so a listing that shrank under a standing offset lands honestly.
// THE OFFSET IS REAL, ITS WALLS WHOLE (architect 2026-11-15, the no-grid
// arc): the finger's real travel moves the list by a real offset, and the
// two ends it stops at are the whole lengths the layout gives.
inline void clamp_scroll(AppState& a) {
    a.folder_overlay.scroll_px =
        std::clamp(a.folder_overlay.scroll_px, 0.0,
                   static_cast<double>(max_scroll_px(a)));
}

// -- The rows ----------------------------------------------------------------

// THE ONE WALK OVER THE ROWS, and the reason paint and hit cannot drift: both
// go through it. `fn(index, row, rect)` is called for every row of `ov` in
// listing order with its painted rect in the band `band` under the scroll
// offset `scroll` — the band's whole width, each row the list row's height
// (list_row_height_px), THE FIRST ROW UNDER THE HEAD PAD (head_pad_px of `ov`,
// content that scrolls with the rows: at scroll 0 the first row's top is
// the band's top plus the pad), the next row on its foot. A REAL RECT (architect
// 2026-11-15, the no-grid arc): its columns and its height whole, its rows
// where the real scroll offset puts them — the painter fills it through the
// exact fill and seats its drawing and its name on it exactly, the press
// router asks it with the pointer's real place, and a damage site takes its
// hull (render.h). It may lie partly or wholly outside the band; the painter
// clips and the hit test asks the band first. THE VIEW'S FORM (below) walks
// the standing overlay in its own band, as its painter does
// (paint_handler.cpp's paint_list_view).
template <class Fn>
inline void for_each_row(const AppState::FolderOverlay& ov,
                         const GuiRect& band, double scroll, Fn&& fn) {
    const int n = static_cast<int>(ov.rows.size());
    double y = static_cast<double>(band.y + head_pad_px(ov)) - scroll;
    const int h = list_row_height_px();
    for (int i = 0; i < n; ++i) {
        const AppState::FolderOverlayRow& row = ov.rows[static_cast<size_t>(i)];
        fn(i, row,
           GuiRectF{static_cast<double>(band.x), y,
                    static_cast<double>(band.w), static_cast<double>(h)});
        y += static_cast<double>(h);
    }
}
template <class Fn>
inline void for_each_row(const AppState& a, Fn&& fn) {
    for_each_row(a.folder_overlay, content_rect(a), a.folder_overlay.scroll_px,
                 fn);
}

// Row `index`'s PAINTED rect under the live scroll offset (the walk's own
// rect; a zero rect off the listing).
inline GuiRectF row_rect(const AppState::FolderOverlay& ov, const GuiRect& band,
                         double scroll, int index) {
    GuiRectF out{0.0, 0.0, 0.0, 0.0};
    for_each_row(ov, band, scroll,
                 [&](int i, const AppState::FolderOverlayRow&,
                     const GuiRectF& r) {
                     if (i == index) out = r;
                 });
    return out;
}
inline GuiRectF row_rect(const AppState& a, int index) {
    return row_rect(a.folder_overlay, content_rect(a),
                    a.folder_overlay.scroll_px, index);
}

// The row under the pointer's REAL place (x, y), or -1 (half-open against
// each row's real rect, so two rows never share a point) — a point outside
// the ROWS' BAND (content_rect,
// the box's interior, whole) answers -1 whatever row's rect would contain it, so a
// row scrolled out of the band cannot be pressed through the lines round
// the view or the controls row below. THE HEAD PAD IS NO ROW (head_pad_px):
// a point on it answers -1, as a point on the empty view under the last
// row does. It is the content rect and not the
// surface because the surface is the band's outer CLAIM (the press router's
// own test, one call up) while the rows live in the content — the view.
// The painter clips its row walk to this same rect, so paint and hit agree on
// every pixel of the band.
inline int row_at(const AppState& a, double x, double y) {
    const GuiRectF band = content_rect(a);
    if (!rect_contains(band, x, y)) return -1;
    int hit = -1;
    for_each_row(a, [&](int i, const AppState::FolderOverlayRow&,
                        const GuiRectF& r) {
        if (hit < 0 && rect_contains(r, x, y)) hit = i;
    });
    return hit;
}

// DOES ROW `index` HEAD THE LISTING: no acting row stands above it — row 0,
// or the first acting row under any inert rows that open the listing (no
// content opens with one: the settings page's first row is an
// editable key, its disabled rows among the piece rows below). It is the
// highest row a seat or a
// walk can name (set_highlight seats no inert row), so it is where "the
// top of the list" is shown (scroll_showing_row below).
inline bool row_heads_listing(const AppState::FolderOverlay& ov, int index) {
    const int n = static_cast<int>(ov.rows.size());
    if (index < 0 || index >= n) return false;
    for (int i = 0; i < index; ++i)
        if (!row_kind_is_inert(ov.rows[static_cast<size_t>(i)].kind))
            return false;
    return true;
}

// THE LEAST MOVE THAT SHOWS ROW `index` WHOLE in the band `band`, from the
// offset `scroll`, clamped onto the listing's walls there: the offset the
// row walk's "keep the focused row visible" writes (below).
// THE ROW THAT HEADS THE LISTING SHOWS WITH THE LISTING'S HEAD (architect
// 2026-11-20, the head pad's rule: bringing the first row into
// view shows the pad too): for row_heads_listing's row the answer is SCROLL
// 0 — the head pad and whatever inert row stands over the row in view with
// it, the list as it rests — wherever the row stands whole in the band at
// that offset (always, in a view taller than the listing's head); a seat
// or a walk onto any other row keeps the least move.
inline double scroll_showing_row(const AppState::FolderOverlay& ov,
                                 const GuiRect& band, double scroll,
                                 int index) {
    const int n = static_cast<int>(ov.rows.size());
    if (index >= 0 && index < n) {
        const double top    = static_cast<double>(band.y);
        const double bottom = static_cast<double>(band.y + band.h);
        if (row_heads_listing(ov, index)) {
            const GuiRectF at_head = row_rect(ov, band, 0.0, index);
            if (at_head.y + at_head.h <= bottom) return 0.0;
        }
        const GuiRectF r = row_rect(ov, band, scroll, index);
        if (r.y < top)                scroll -= (top - r.y);
        else if (r.y + r.h > bottom)  scroll += (r.y + r.h) - bottom;
    }
    return std::clamp(scroll, 0.0,
                      static_cast<double>(max_scroll_px(ov, band)));
}

// Scroll so row `index` lies wholly inside the band — the row
// walk's owner of "keep the focused row visible", moving the offset by the
// least amount that does it and nothing when the row already shows, the
// row that heads the listing bringing the listing's head with it
// (scroll_showing_row). Clamps.
inline void scroll_row_into_view(AppState& a, int index) {
    const int n = static_cast<int>(a.folder_overlay.rows.size());
    if (index < 0 || index >= n) return;
    a.folder_overlay.scroll_px =
        scroll_showing_row(a.folder_overlay, content_rect(a),
                           a.folder_overlay.scroll_px, index);
}

// THE OPEN'S LANDING (architect 2026-10-26: "normally you'd expect a drop
// down list to center it if possible, or get as close to center"): the
// offset that puts row `index`'s center on the band's center EXACTLY
// (architect 2026-11-15, the no-grid arc: where the band's and the row's
// heights differ by an odd number of px the row rests half a px off the
// pixel rows, at exact coverage), then the one clamp — so a row near
// either end of the listing lands as close to center as the ends allow, and a
// listing shorter than the band never scrolls (its head pad on the view's
// top rows; the pad is content, so the row's rect and the walls count it).
// The six open-time seats
// call it after their seat (the project picker's, the settings page's, the
// value list's and the BPM form's builds, the trim presets list's open, the render
// player's every rebuild, each a
// fresh listing — a lit row near the head lands at the listing's head,
// scroll 0, the clamp ruling a centered row 0 out, and a value list's
// return seats the page on that key's row); A SEAT OF NONE (the head's
// rule: no row reflects anything) asks nothing of it and the listing rests
// at its top, scroll 0, the fresh overlay's offset under the clamp. The
// highlight pair's walk keeps scroll_row_into_view's least-move rule (a
// step scrolls by one row, every list widget's rule), and a tap
// moves the offset not at all (seat_tapped_row, architect 2026-11-21).
// Returns whether the offset moved; false for no row (-1).
inline bool scroll_row_centered(AppState& a, int index) {
    const int n = static_cast<int>(a.folder_overlay.rows.size());
    if (index < 0 || index >= n) return false;
    const double   before = a.folder_overlay.scroll_px;
    const GuiRect  band   = content_rect(a);
    const GuiRectF r      = row_rect(a, index);
    a.folder_overlay.scroll_px +=
        (r.y + r.h / 2.0) -
        (static_cast<double>(band.y) + static_cast<double>(band.h) / 2.0);
    clamp_scroll(a);
    return a.folder_overlay.scroll_px != before;
}

// -- The highlight and the scroll, the mechanics every content drives --------
//
// THE DAMAGE IS THE CALLER'S: each of the movers answers whether the band's
// pixels changed and writes none of them, so the panel needs no Viewport and
// no include of one — the player damages through its own helper, the
// picker's list contents through the input handler's. Nothing else about the highlight lives
// anywhere else: what the band MEANS is the owner's, where it can sit is
// here.

// IS ROW `index` INERT? (architect 2026-10-29, the settings page's disabled
// `scale` and `bpm` lines) — a Disabled row, THE ONE PREDICATE every refusal of the highlight and
// the open asks: set_highlight below will not seat one, the
// walk steps over them (move_highlight_target), and the row press's
// motionless lift on one is a consumed nothing
// (finish_folder_overlay_release). Its press still arms, the same press
// being the band's scroll drag; the painter keeps it unlit
// (paint_list_view). False outside the listing.
// ON A GIVEN PAGE: the same answer over `ov`, the standing overlay's.
inline bool row_is_inert(const AppState::FolderOverlay& ov, int index) {
    const int n = static_cast<int>(ov.rows.size());
    if (index < 0 || index >= n) return false;
    return row_kind_is_inert(ov.rows[static_cast<size_t>(index)].kind);
}
inline bool row_is_inert(const AppState& a, int index) {
    return row_is_inert(a.folder_overlay, index);
}

// THE SEAT'S ONE TARGET, both seats' below: `index` clamped onto the
// listing's last row, and NONE (-1) for a negative `index` or an empty
// listing — the model's one way to say "no row lit" (the head's rule: a
// row is lit only where it reflects something, architect 2026-11-27).
inline int seat_target(const AppState::FolderOverlay& ov, int index) {
    const int n = static_cast<int>(ov.rows.size());
    if (n <= 0 || index < 0) return -1;
    return std::min(index, n - 1);
}

// Seat the highlight on `index`, clamped onto the listing's last row, or
// on NONE for -1 (seat_target; an empty listing has none), scrolling the
// band to keep a seated row visible — none moves the scroll not at all.
// Returns whether the band
// changed. AN INERT ROW IS NEVER SEATED (row_is_inert): a seat on one is
// refused whole, the band unchanged — every seat names an actionable row
// or none by construction (the builders' seats, the walk's landing, a lift
// on an acting row), so the refusal is the rule's statement, not a road.
// ITS SCROLL IS THE WALK'S AND THE OPEN-TIME SEATS' (the builders', the
// player's item change), NEVER A TAP'S: a row the pointer tapped is seated
// by seat_tapped_row below.
inline bool set_highlight(AppState& a, int index) {
    AppState::FolderOverlay& ov = a.folder_overlay;
    const int to = seat_target(ov, index);
    if (row_is_inert(a, to)) return false;
    bool changed = false;
    if (to != ov.highlight_row) {
        ov.highlight_row = to;
        changed          = true;
    }
    if (to >= 0) {
        const double before = ov.scroll_px;
        scroll_row_into_view(a, to);
        if (ov.scroll_px != before) changed = true;
    }
    return changed;
}

// THE PRESS NEVER SCROLLS (architect 2026-11-21: "Once I tap on
// something, it's okay if there's a little delay ... There shouldn't be like
// an in-between frame"): THE TAP'S SEAT — the highlight onto row `index`,
// the row the pointer pressed and lifted on, AND THE SCROLL NOT MOVED AT
// ALL. The row under the pen is on screen by definition, partly cut or
// whole as the user left it; the keep-visible walk and the head rule
// (scroll_showing_row) are the UP / DOWN walk's and the open-time seats',
// never a press's, so no frame shows the list moved between the press and
// what the tap opens — the press's own face, the accent on the pressed row,
// the one picture before the act (paint_list_view), as Arc's. Its one
// road: the row's lift (GuiInputHandler::folder_overlay_highlight_row,
// through picker_set_highlight and GuiRenderPlayer::set_highlight), whose
// row is always one. The inert row and the target as set_highlight's
// (seat_target). Returns whether the highlight moved.
inline bool seat_tapped_row(AppState& a, int index) {
    AppState::FolderOverlay& ov = a.folder_overlay;
    const int to = seat_target(ov, index);
    if (row_is_inert(a, to)) return false;
    if (to == ov.highlight_row) return false;
    ov.highlight_row = to;
    return true;
}

// THE ROW A WALK STEPS FROM: the highlight, or -1 where NO ROW IS LIT (the
// head's rule, architect 2026-11-27) — and a walk from none steps from no
// row: it TAKES THE FIRST ROW, whichever its direction
// (move_highlight_target below, its one reader). The glass's walk alone:
// the car's steps start from the row its title names
// (GuiRenderPlayer::car_origin_row, architect 2026-11-27).
inline int walk_origin_row(const AppState::FolderOverlay& ov) {
    return ov.highlight_row < 0 ? -1 : ov.highlight_row;
}

// THE ROW A WALK OF `delta` ROWS LANDS ON, or -1 for an empty listing (the
// step's one owner: move_highlight below seats it, and
// move_highlight_actionable asks whether it would change the highlight).
// THE INERT ROWS' ONE SKIP (architect 2026-10-29, the settings page's
// disabled rows): a landing on an inert row (row_is_inert) steps on past it
// in the walk's direction (a zero delta stepping down) to the first acting
// row; where none lies that way the walk is CLAMPED AT THE ACTING ROWS' END,
// stepping back from the landing to the nearest acting row — so a step onto
// `scale` lands past `bpm` on the next editable key, never on either.
// A content with no inert row lands where the clamp lands, unchanged. A
// listing of inert rows alone has no producer and answers -1, as an empty
// one does.
// FROM NONE (walk_origin_row's -1; the head's rule, architect 2026-11-27)
// EITHER DIRECTION LANDS ON THE FIRST ROW — the first acting row from the
// listing's top, the skip stepping down past an inert row there — the
// walk's one start where nothing is lit.
// (The page form answers over `ov`, row_is_inert's page form's reason.)
inline int move_highlight_target(const AppState::FolderOverlay& ov,
                                 int delta) {
    const int n = static_cast<int>(ov.rows.size());
    if (n <= 0) return -1;
    const int origin = walk_origin_row(ov);
    if (origin < 0) {
        for (int to = 0; to < n; ++to)
            if (!row_is_inert(ov, to)) return to;
        return -1;
    }
    const int landing = std::clamp(origin + delta, 0, n - 1);
    const int step    = delta < 0 ? -1 : +1;
    for (int to = landing; to >= 0 && to < n; to += step)
        if (!row_is_inert(ov, to)) return to;
    for (int to = landing - step; to >= 0 && to < n; to -= step)
        if (!row_is_inert(ov, to)) return to;
    return -1;
}
inline int move_highlight_target(const AppState& a, int delta) {
    return move_highlight_target(a.folder_overlay, delta);
}

// Move the highlight by `delta` rows, clamped; an empty listing has nothing
// to move and a walk from none takes the first row (the landing owner
// above). Returns whether the band changed.
inline bool move_highlight(AppState& a, int delta) {
    const int to = move_highlight_target(a, delta);
    if (to < 0) return false;
    return set_highlight(a, to);
}

// WOULD A WALK OF `delta` ROWS MOVE THE HIGHLIGHT (architect 2026-10-10, the
// render player's Highlight Previous / Next buttons): the walk's landing row
// differs from the row the highlight stands on. False on an empty listing and
// at the wall the walk clamps to; with NO ROW LIT both directions are
// actionable on a listing with an acting row, the walk taking the first
// row (move_highlight_target's from-none arm), exactly as the highlight
// pair's step does. It
// reads the one landing
// owner, so it agrees with the walk about the inert rows: a step that the
// skip clamps back onto the highlight's own row is no step. The band's scroll-into-view
// alone (a highlight already on the wall row but partly out of view) is not
// asked: that is a repaint of the band, not a step of the highlight.
// (The page form answers over `ov`, row_is_inert's page form's reason.)
inline bool move_highlight_actionable(const AppState::FolderOverlay& ov,
                                      int delta) {
    const int to = move_highlight_target(ov, delta);
    return to >= 0 && to != ov.highlight_row;
}
inline bool move_highlight_actionable(const AppState& a, int delta) {
    return move_highlight_actionable(a.folder_overlay, delta);
}

} // namespace folder_overlay
