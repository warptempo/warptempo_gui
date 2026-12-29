#pragma once

// THE FOLDER OVERLAY — THE LIST'S MODEL (architect design 2026-08-28). ONE
// LIST, SEVEN CONTENTS: the RENDER PLAYER's output folders and their wavs, the
// OPEN PROJECT PICKER's valid project folders, THE SETTINGS PAGE's keys as
// `key=value` lines (architect 2026-10-28; the four editable keys of
// kSettingsEditorKeys, one of them a slider's row, architect 2026-12-29,
// and, among the piece's lines, `scale` and `bpm` as
// disabled rows, architect 2026-10-29), THE VALUE LIST, one listed key's
// values (architect 2026-10-25), a SUB-PAGE of the settings page whose
// Cancel and commit return to the page on that key's row (architect
// 2026-10-28 night, GuiInputHandler::return_to_settings_page), THE TRIM
// PRESETS LIST (architect 2026-10-28 night), the piece's named trim windows
// (trim_presets_file.h), a row's tap applying its pair to the active tab's
// trim, framing it and closing the list (architect 2026-11-19), and THE BPM
// FORM (architect 2026-10-29), the sweep's three `name=value` lines (the
// fields' display names, kBpmFieldNames, warpmarkers.h), a row's tap opening
// the line editor on it, and THE ADD SCORE LIST (architect 2026-12-08), a
// dropped score's "which project" (file_drop.h's head), the project
// picker's own rows, a row's tap the pick.
// Which one fills it is AppState::FolderOverlay::owner, and that tag IS the
// standing predicate (folder_overlay_stands, app_state.h; stands() below
// forwards to it). THE ROW TABLE ITSELF is AppState::folder_overlay
// (app_state.h), where its every field is described.
//
// THE LISTS ARE THE MATERIAL CHROME'S (architect 2026-11-29, the port to
// real Material 3 components): the OVERLAY section carries the rows, the
// highlight and the listing's identity (ui_snapshot.cpp's write_overlay) to
// the surfaces that show them (PlayerSurface.java, PickerSettingsSurface.java,
// PresetsBpmSurface.java), and a row's tap comes back as the RowTap command
// (GuiInputHandler::on_ui_command), whose two halves are the highlight's
// seat on the row (under every owner but the project picker) and the row's
// open (folder_overlay_highlight_row, folder_overlay_open_row). Nothing of a list is painted on the canvas and
// no press in the canvas reaches one. This header owns what is not pixels:
// the highlight, its seat and its walk, which every content drives.
//
// A LIST WITH KEYS OF ITS OWN IS A FULL-SCREEN PAGE; A LIST YOU ONLY PICK
// FROM IS A DIALOG (architect 2026-11-30: "make preset full page and i agree
// with the rule you suggest"). THE RULE'S ONE STATEMENT; the surfaces cite
// it. The pages: THE RENDER PLAYER (its keys and scrub at the foot,
// PlayerSurface.java), THE SETTINGS PAGE (its rows opening their own
// editors and lists, a slider key's row its slider in place,
// PickerSettingsSurface.java), THE TRIM PRESETS LIST
// (its keys at the foot, PresetsBpmSurface.java), THE BPM FORM (its rows
// opening their fields' editors, its Render at the foot, architect
// 2026-12-01; PresetsBpmSurface.java) and THE PROJECT PICKER, a page by his
// word (architect 2026-12-06: a management page, as the player's and the
// presets'), its rows the player's folder rows, ITS KEYS AT ITS FOOT the
// trim presets' highlight pair, Rename and Delete (architect 2026-12-08:
// "yes, delete I guess should also be an act on the projects page"; Rename
// architect 2026-12-09; AppState::ProjectsButtonAct;
// PickerSettingsSurface.java), each a top app
// bar whose back arrow and the
// system's Back leave it. The dialogs: A VALUE LIST, a stock single-choice
// dialog whose row's tap is the pick (PickerSettingsSurface.java), and THE
// ADD SCORE LIST, the same dialog over the projects' rows, titled "Add
// Score" (architect 2026-12-08; its only keys are the dialog's own). No list
// is a bottom sheet or a menu.
//
// THE CHROME'S LIST SCROLLS ON THESE RULES (each surface's own view keeps
// them): A LISTING OPENS WITH ITS LIT ROW CENTERED, as close to center as
// the listing's ends allow (architect 2026-10-26: "normally you'd expect a
// drop down list to center it if possible, or get as close to center"), and
// AT ITS TOP WITH NO ROW LIT; A WALK (the highlight pair, the car's step)
// BRINGS ITS ROW INTO VIEW BY THE LEAST MOVE; A TAP ON A ROW MOVES THE LIST
// NOT AT ALL (architect 2026-11-21: "Once I tap on something, it's okay if
// there's a little delay ... There shouldn't be like an in-between frame");
// A DELETE KEEPS THE SCROLL where the rows allow.
//
// A ROW IS LIT ONLY WHERE IT REFLECTS SOMETHING; OTHERWISE NO ROW IS LIT
// (architect 2026-11-27: "when you open a list, like the player, the
// picker, or the settings, by default, one option is selected ... it
// seemed awkward because I had picked or done something to another item
// and it ended up on the first. Like a file manager, for example, if I
// delete a file, it won't automatically select the first file on the list.
// It'll just have no selection." — "Agree"). THE RULE'S ONE STATEMENT; the
// sites cite it. A lit row reflects the open project (the picker, and the add
// score list at its open), a
// setting's current value (a value list), the playing render
// (GuiRenderPlayer::play_wav) or the transport's item at an entry, the
// folder just left by Up (GuiRenderPlayer::up) — the player's open lights
// none, a batch's end included (architect 2026-12-08; a single render opens
// no player, architect 2026-12-21; GuiRenderPlayer::open) — the
// preset whose pair is the
// trim or the one just saved or named (open_trim_presets and its re-lists),
// the settings row or BPM field just edited (the editor's return onto its
// row), and the row the user tapped or walked to — save that under the
// project picker, whose lit row is the open project at the open, A TAP
// NEVER MOVES IT
// (architect 2026-12-02; folder_overlay_highlight_row), the projects page's
// walk pair alone moving it, the row its Rename and Delete act on (architect
// 2026-12-08), and its Rename's return lighting the project just renamed,
// or the row it was opened over (architect 2026-12-09;
// GuiInputHandler::open_project_picker's return seat). THAT EXCEPTION IS
// THE PROJECTS PAGE'S ALONE: THE ADD SCORE LIST, its rows the same listing
// and the open project lit at its open, IS A DIALOG YOU PICK FROM AND A TAP
// LIGHTS ITS ROW, as the value list's does
// (the planner's ruling 2026-12-08, after the tablet: the pick's Replace
// question stands over the list with the tapped row checked, and its Cancel
// returns to the list with that row still checked); every other open seats
// NONE (-1, highlight_row's own value of "none" on a non-empty listing as on
// an empty one: set_highlight(-1)), and AFTER EVERY DELETE NO ROW IS LIT
// (architect 2026-11-27: "None"; GuiRenderPlayer::delete_render,
// delete_batch_folders, confirm_trim_preset_delete,
// GuiInputHandler::confirm_project_delete). FROM NONE the walk
// takes THE FIRST ROW in either direction (move_highlight_target), the
// render player's Play resumes a bound item listed there or plays the
// listing's first render (render_player_band_row), and the car's two steps
// start from the row its title names, as if it were lit — the car has no
// display for the highlight (GuiRenderPlayer::car_origin_row, render_player.h's
// THE CAR'S OWN ACTS, architect 2026-11-27).
//
// WHAT THE OPEN ACT MEANS IS THE OWNER'S (a tap highlights under every
// owner but the project picker): under the PLAYER an open enters a folder or plays a wav; under
// the PROJECT PICKER it reopens the row's project; under the SETTINGS PAGE
// it closes the page and opens the settings editor on the row's key, its
// text the key's value alone (architect 2026-11-19), whose commit and
// cancel reopen the page on that row (architect 2026-10-28 night,
// GuiInputHandler::handle_settings_editor_key), or on the row of a key with
// a value list swaps that list in (settings_page_commit), a slider's row
// having no open at all (an inert row, its slider its one act: the
// RowSlide command, GuiInputHandler::settings_page_slide); under the VALUE
// LIST it commits the row's value to the listed key and returns to the
// settings page on that key's row (value_list_commit,
// return_to_settings_page); under the TRIM PRESETS LIST the row's tap
// applies the row's preset to the active tab's trim, frames it and closes
// the list (trim_presets_apply); under the BPM FORM it opens the line editor
// prefilled with the row's value, the form closing until the editor's
// return (bpm_form_commit); under the ADD SCORE LIST it picks the row's
// project for the dropped score (add_score_pick). AN INERT ROW HAS NO OPEN and no highlight: its
// tap is a consumed nothing (the RowTap door asks row_is_inert). THE ROW'S
// TAP IS THE ONE ROAD TO THE OPEN ACT. The fork is at
// GuiInputHandler::folder_overlay_open_row, never here — the list knows
// rows, not projects.
#include "app_state.h"

#include <algorithm>

namespace folder_overlay {

// IS A ROW OF THIS KIND INERT (the walk's row_is_inert below asks it of an
// index): a Disabled row, and a Slider row (architect 2026-12-29: the row
// takes no tap and opens nothing, its slider alone acting).
inline bool row_kind_is_inert(AppState::FolderOverlayRow::Kind kind) {
    return kind == AppState::FolderOverlayRow::Kind::Disabled ||
           kind == AppState::FolderOverlayRow::Kind::Slider;
}

// DOES THE LIST STAND? THE OWNER TAG DECIDES and this is the list's own
// name for that one question (the predicate itself is folder_overlay_stands,
// app_state.h, where that header's own predicates read it).
inline bool stands(const AppState& a) {
    return folder_overlay_stands(a);
}

// -- The highlight, the mechanics every content drives -----------------------
//
// THE DAMAGE IS NONE: the list is the chrome's, republished whole when the
// OVERLAY section's bytes change (ui_snapshot.cpp), so the movers answer
// whether the highlight changed and write no pixel. What the highlight MEANS
// is the owner's, where it can sit is here.

// IS ROW `index` INERT? (architect 2026-10-29, the settings page's disabled
// `scale` and `bpm` lines; 2026-12-29, its slider row) — a Disabled or a
// Slider row, THE ONE PREDICATE every refusal
// of the highlight and the open asks: set_highlight below will not seat
// one, the walk steps over them (move_highlight_target), and a tap on one is
// a consumed nothing (the RowTap door). False outside the listing.
// ON A GIVEN PAGE: the same answer over `ov`, the standing overlay's.
inline bool row_is_inert(const AppState::FolderOverlay& ov, int index) {
    const int n = static_cast<int>(ov.rows.size());
    if (index < 0 || index >= n) return false;
    return row_kind_is_inert(ov.rows[static_cast<size_t>(index)].kind);
}
inline bool row_is_inert(const AppState& a, int index) {
    return row_is_inert(a.folder_overlay, index);
}

// THE SEAT'S ONE TARGET: `index` clamped onto the listing's last row, and
// NONE (-1) for a negative `index` or an empty listing — the model's one way
// to say "no row lit" (the head's rule: a row is lit only where it reflects
// something, architect 2026-11-27).
inline int seat_target(const AppState::FolderOverlay& ov, int index) {
    const int n = static_cast<int>(ov.rows.size());
    if (n <= 0 || index < 0) return -1;
    return std::min(index, n - 1);
}

// Seat the highlight on `index`, clamped onto the listing's last row, or on
// NONE for -1 (seat_target; an empty listing has none). Returns whether the
// highlight changed. AN INERT ROW IS NEVER SEATED (row_is_inert): a seat on
// one is refused whole — every seat names an actionable row or none by
// construction (the builders' seats, the walk's landing, a tap on an acting
// row), so the refusal is the rule's statement, not a road.
inline bool set_highlight(AppState& a, int index) {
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
// above). Returns whether the highlight changed.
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
// pair's step does. It reads the one landing owner, so it agrees with the
// walk about the inert rows: a step that the skip clamps back onto the
// highlight's own row is no step.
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
