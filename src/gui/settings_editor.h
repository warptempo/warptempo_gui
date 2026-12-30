#pragma once

#include "app_state.h"
#include "device_config.h"
#include "notifications.h"
#include "playback_lifecycle.h"
#include "viewport.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// THE SETTINGS EDITOR — THE LINE EDITOR OF THE SETTINGS PAGE'S ROWS. IT
// OPENS FROM THE SETTINGS PAGE (architect 2026-10-28): the Settings key
// (the chrome's top row, MainPageSurface.java) and its chord, bare
// `;`, raise the page, the folder
// overlay's list of kSettingsEditorKeys below, one `key=value` row each,
// `scale` and `bpm` shown beside them as disabled rows
// (kSettingsPagePieceKeys, architect 2026-10-29)
// (GuiInputHandler::open_settings_page), and the tap of an
// editable row whose key has neither a value list nor a slider closes the
// page and opens this editor ON THAT ROW'S KEY, ITS ENTRY PREFILLED WITH THE
// VALUE THE KEY HOLDS,
// selected whole, the caret at its end (text_editor::select_whole_text,
// architect 2026-11-27). It is the flag editor's primitive (text_editor::State,
// the kind's byte cap, the field standing as it was and a
// card on a refusal), SHOWN BY THE CHROME as its own line editor (architect
// 2026-11-20: "a subpage where if the user clicks on a value a single line
// text input is shown"; 2026-11-29, the port to real Material 3 components:
// the EDITOR section, ui_snapshot.cpp's write_editor, and EditorSurface.java):
// the value alone (architect 2026-11-22), the roster greyed whole
// (roster_greyed_whole), SETUP lit and inert (redesign_button_enabled's
// first arm, roster_face_page_owner, app_state.h), ITS COMMIT AND ITS CANCEL
// THE EDITOR'S ONLY ROADS OUT (the EditorCommit and EditorCancel commands:
// the field's OK or Done; its Cancel, Back or a tap outside).
//
// THE ENTRY HOLDS THE VALUE ALONE (architect 2026-11-19, asked
// whether the key could no longer be retyped, the line's retyping being the
// only typed road to the keys the page lists no editable row for: "One,
// agree." — the BPM form's field's shape). The key is the
// open's (page_key) and nothing typed changes it; the commit COMPOSES the
// assignment from that key and the entry's value — its surrounding
// whitespace trimmed, a `=` or a space inside it kept (a path's space) —
// and commits it through the key's own road below. So the
// keys with no editable row — a tab's read-only bit, the view keys, the
// per-tab viewport, zoom, playhead and trim, the score's range and
// positions, `scale` and `bpm` — have no road through this editor: each is
// written by its own lever (the padlock key, the view keys and the tab pair, the
// gestures, Reset Trim, the score viewer's START / END and its pages, the
// BPM form and the loads), the per-tab keys his "I won't set it manually"
// (2026-10-28). NO KEY OF THE PIECE'S SETTINGS FILE IS TYPED HERE (architect
// 2026-12-09: "remove all the settings fields that I'm supposed to type in
// by hand ... I meant the per piece ones should go"): the piece's four typed
// keys, `title`, `notes`, `url` and `cover`, left the schema whole, the final
// render named by its project's folder (render_output_stem); and the
// score's folder key, `score_path`, left whole (architect 2026-12-09: "Yes,
// the score path should go"), a project's score its own `score/`
// (score_folder_of, score_pages.h). THE EDITOR IS THE DEVICE CONFIG'S LINE
// EDITOR ALONE. The cancel closes it uncommitted, and EITHER WAY THE PAGE COMES BACK,
// seated on the row the editor was opened from (architect 2026-10-28 night:
// "otherwise it's assumed I am editing one key only" — the editor a sub-page
// of the page, as the value lists are;
// GuiInputHandler::handle_settings_editor_key, the one return hook); a
// refused commit leaves the editor standing as it was and reopens nothing.
//
// NOTHING COMPLETES (architect 2026-12-03: "remove all autocomplete from
// text input"): the field is the system's, and a value cleared by hand comes
// back by Cancel, which reopens the page on the value the key holds. THE
// LISTS are the settings page's keys and THE VALUE LISTS, a listed key's
// values in the folder overlay (kSettingsValueListKeys below), opened by the
// page's row for that key, a pick committing through this editor's own body,
// apply_device_setting. A SLIDER KEY'S ROW CARRIES ITS SLIDER ON THE PAGE
// ITSELF (kSettingsSliderKeys below, architect 2026-12-29) and opens
// nothing, its handle's lift committing through that same body.
//
// The editor is the line front-end to THE EDITABLE KEYS THE SETTINGS PAGE
// LISTS whose domain is no short list: every editable key
// of the per-device config without a value list or a slider —
// projects_repo and projects_path; the key with a value list, frame_beat,
// commits through this editor's own body from its list, and the key with a
// slider, playback_trims, from its row's slider.
// (The config's key last_project is the program's own and has no editor,
// and lit_lamps is the sticky lamps' own keys', the main-page rule at
// kSettingsEditorKeys.) It
// funnels each key into the SAME code its other door uses (no parallel
// writers). commit() routes the open's key through ONE BODY:
//    The device keys — projects_repo, projects_path, frame_beat and
//    playback_trims — in ONE body,
//    apply_device_setting (commit_device_setting the line's door onto it,
//    the value list the second and the slider's lift the third, a listed
//    key reaching it through its list alone and a slider's through its
//    slider alone): the key's own grammar owner in device_config.h decides (a
//    refused commit and its card), the live struct takes the value, and the
//    commit WRITES THE DEVICE CONFIG — that write is the whole persist,
//    Ctrl+S carrying only the sidecar keys.
//    projects_repo is in force at once (every reader reads the
//    live field); projects_path is in force for the next Open project and the
//    next launch, the open project staying open, and the commit says so on a
//    card; frame_beat at the next launch, which
//    seats it before the loop runs (device_config.h's list), no card, and
//    the cadence unchanged until then (the commit returns to the settings
//    page, whose row shows the committed value at once; architect
//    2026-12-04: no notice, no restart prompt), its settings row saying so
//    always (READ AT THE LAUNCH, at kSettingsEditorKeys); playback_trims at
//    once, no card: the tick hands the engine the struct's value at its
//    next pass (main.cpp's refresh_playback_trim), the value a held handle
//    had seated already where a tick fell inside its hold (THE SLIDER
//    KEYS, below).
// NO LOCK REFUSES A COMMIT HERE (architect 2026-09-04: the lock governs the
// keys, not the surface): read-only protects the piece's authored content,
// and the device keys belong to no piece, so they commit on a locked tab.
// The opener refuses no lock either; the account is at
// GuiSettingsEditor::open.
//
// NO CHOICE EDITOR: no row opens this editor with a combo box. A key whose
// domain is a short closed list has a VALUE LIST instead (architect
// 2026-10-25: "we rejected drop downs because it was too much work to make
// them Windows identical, but now we don't have the responsibility";
// kSettingsValueListKeys below), no drop-down either: the folder overlay's
// content behind the settings page's row for its key, whose row tap commits
// at once — apply_device_setting, this editor's own road. THE SETTINGS PAGE
// IS NO CHOICE EDITOR EITHER (2026-10-28): its typed rows commit nothing,
// each opening this line editor. THE ONE ROW THAT COMMITS ON THE PAGE IS A
// SLIDER'S (THE SLIDER KEYS, below, architect 2026-12-29).
//
// THE EDITABLE KEYS — ONE TABLE, THE FOUR (2026-12-09 / 2026-12-10;
// `playback_trims` 2026-12-29): the
// DEVICE CONFIG's four editable keys in that file's
// writer order (kDeviceConfigKeys, device_config.cpp — `last_project` has
// no editor, nor have the sticky lamps, below); NO PIECE KEY (architect
// 2026-12-09: the piece's four typed keys and the score's folder left, "I
// meant the per piece ones should go"). THREE KINDS OF EDITABLE ROW, each
// key of one kind: a key of kSettingsValueListKeys opens its value list, a
// key of kSettingsSliderKeys carries its slider and opens nothing, and
// every other key opens the line editor. THE TABLE IS THE SETTINGS PAGE'S
// EDITABLE ROSTER, EXACTLY, AND THE ONLY KEYS THIS EDITOR WRITES (architect
// 2026-10-28: the per-tab keys stay off, "I won't set it manually", and so
// does every key with a GUI lever — read-only, the view keys —
// EXCEPT `scale` and `bpm`, which the BPM key writes: the page SHOWS those
// two as DISABLED rows, architect 2026-10-29, "bpm and scale should be
// viewable but disabled. they are useful for notes", and they stay out of
// this table, so the page's rows never offer them to the line editor;
// kSettingsPagePieceKeys below; architect 2026-11-19: the entry holds the
// value alone, so no key off this table has a typed road); a key added to the
// product's editable set joins this table by hand. A KEY SHOWN AND EDITED ON
// THE MAIN PAGE GETS NO SETTINGS ROW (architect 2026-11-05, 2026-11-24):
// the sticky lamps, `lit_lamps`, are seen and set on their own keys
// (MAGNIFY, RESTRICT, RELEASE; 2026-11-30), so the key
// is not here — no row, no arm, no recall — and stays REQUIRED in the
// config, written by the tick's comparator (main.cpp's refresh_lit_lamps)
// and by the config's writer with every key.
// A SETTING THAT EXISTS HAS ITS ROW (architect 2026-12-09: "those are
// device keys. They should stay. I meant the per piece ones should go. No, I
// would leave the row, and we should be honest. If we have a setting, we
// should expose it in settings."): a key whose value is the user's to choose
// is never kept off the page to spare a row or a typed field, so the
// device's two typed keys, `projects_repo` and `projects_path`, keep their
// rows and their typed road. It sits beside the rules above and widens none
// of them: a key seen and set by a key of the main page has no row (the
// sticky lamps, the main-page rule); a key the program writes for itself
// has none (`last_project`, and the piece's view, trim and per-tab keys,
// each written by its own lever); and the two the BPM key writes, `scale`
// and `bpm`, are shown disabled (kSettingsPagePieceKeys).
// GuiInputHandler::build_settings_page_rows lists this table's keys first,
// in its order, and then the piece rows in kSettingsPagePieceKeys' order,
// no title row over either (architect 2026-11-22).
//
// READ AT THE LAUNCH (`read_at_launch`; architect 2026-12-04, "yes, add it
// next time"): a key whose committed value takes effect only at the next
// start — `frame_beat`, which the launch seats before the loop runs
// (commit()'s one body above). ITS SETTINGS ROW SAYS SO, kSettingsNextStartNote
// on its supporting text's second line (ui_snapshot.cpp's write_overlay, the
// one reader); no row of a key in force at once says anything.
// `projects_path` is not marked: it is in force for the next Open project
// too, and its commit says so on a card.
struct SettingsEditorKey {
    const char* key;
    bool read_at_launch;
};
inline constexpr SettingsEditorKey kSettingsEditorKeys[] = {
    {"projects_repo", false}, {"projects_path", false},
    {"frame_beat", true},     {"playback_trims", false},
};

// THE NEXT START'S WORDS, the settings row of a key read at the launch
// (`read_at_launch` above): one clause, sentence case, a description.
inline constexpr const char* kSettingsNextStartNote =
    "Takes effect at the next start";

// IS `key` ONE OF kSettingsEditorKeys — a key the settings page lists as an
// editable row, and so one this editor, its value list or its slider
// writes?
inline constexpr bool is_settings_editor_key(std::string_view key) {
    for (const SettingsEditorKey& k : kSettingsEditorKeys)
        if (key == k.key) return true;
    return false;
}

// IS `key` READ AT THE LAUNCH (`read_at_launch`)? False for a key off the
// table.
inline constexpr bool settings_key_read_at_launch(std::string_view key) {
    for (const SettingsEditorKey& k : kSettingsEditorKeys)
        if (key == k.key) return k.read_at_launch;
    return false;
}

// THE SETTINGS PAGE'S PIECE ROWS, IN THE SETTINGS FILE'S ORDER (kSettingsOrder,
// settings_io.cpp; architect 2026-10-29): the two the BPM key writes,
// `scale` and `bpm`, SHOWN DISABLED — "bpm and scale should be viewable but
// disabled. they are useful for notes" — the piece's only rows (no piece key
// is typed, 2026-12-09). Every key here is a DISABLED row
// (AppState::FolderOverlayRow::Kind::Disabled): its line as
// GuiSettingsEditor::setting_line spells it, shown disabled, never
// seated and taking no press (folder_overlay::row_is_inert). The assert pins
// it: no piece row is one of kSettingsEditorKeys, so the page's piece rows
// can never offer the line editor a key.
inline constexpr const char* kSettingsPagePieceKeys[] = {
    "scale", "bpm",
};
consteval bool settings_page_piece_keys_disabled() {
    for (const char* k : kSettingsPagePieceKeys)
        if (is_settings_editor_key(k)) return false;
    return true;
}
static_assert(settings_page_piece_keys_disabled());

// THE KEYS WITH A VALUE LIST — ONE TABLE, ONE KEY (architect 2026-10-28,
// 2026-12-04 for `frame_beat`; a table still, the list's machinery being
// general): the settings page's row for one of these swaps the folder overlay's content to THE
// KEY'S VALUES (GuiInputHandler::build_value_list_rows, its rows from
// GuiSettingsEditor::value_choices below), and a row's tap commits that value
// at once through apply_device_setting, the device keys' one body, then
// returns to the page on that key's row (the list a sub-page of the page,
// architect 2026-10-28). Every other editable page row opens the line
// editor, a slider's excepted, which opens nothing (kSettingsSliderKeys
// below); a disabled piece row takes no tap (kSettingsPagePieceKeys). Each
// is a device key with a short domain the list can show whole: the beat's
// four words. A LIST IS FLAT, its rows the values alone, no title row
// (architect 2026-11-22: "the user is expected to have expert
// knowledge"). THE LIST IS THE KEY'S ONE DOOR: its
// row never opens the line editor (settings_page_commit), so its value
// reaches apply_device_setting through the list's tap alone.
inline constexpr const char* kSettingsValueListKeys[] = {
    "frame_beat",
};
inline bool settings_key_has_value_list(std::string_view key) {
    for (const char* k : kSettingsValueListKeys)
        if (key == k) return true;
    return false;
}

// THE SLIDER KEYS — ONE TABLE, ONE KEY (architect 2026-12-29: "a Settings
// row that is the stock Material discrete slider, as ScrubFoot's is, its
// label showing the value"; and, to the mock, THE SLIDER IS A PERMANENT ROW
// OF THE SETTINGS PAGE, NOT A POP-UP): the settings page's row for one of
// these is A SLIDER ROW (AppState::FolderOverlayRow::Kind::Slider), the
// key's name over its value and, under them, a discrete slider whose stops
// are the key's values (settings_slider_stops below). THE ROW TAKES NO TAP
// AND OPENS NOTHING (an inert row, folder_overlay::row_is_inert): the
// slider alone acts, by the RowSlide command
// (GuiInputHandler::settings_page_slide). LIVE, AND WRITTEN AT THE LIFT:
// the value the held handle stands on is in force from the next tick — the
// row's value line shows it and the engine's gain is it, both off the handle's
// hold (AppState::FolderOverlay::slider_hold, where the rule that it cannot
// outlive its drag is stated; the tick reads the hold as it stands, so of
// several values taken between two ticks the last alone is shown and
// seated) — and THE DEVICE CONFIG IS WRITTEN AT THE LIFT ALONE, ONCE, AND
// ONLY FOR A CHANGED VALUE (a handle lifted on the value the key holds
// writes nothing), through apply_device_setting, the device keys' one body,
// no card on success. Material's own rule for the component (Sliders,
// Guidelines, read): "Changes made with sliders must take effect
// immediately, so people can understand the effects of their selection as
// they're moving the slider". THE GAIN IS SET AT REST AND HEARD AT THE NEXT
// PLAY (architect 2026-12-30, SETTINGS IS NO EXCEPTION: the page's open
// stops a live play as every key's press and every overlay's open do, and
// nothing of the project's sounds under it; his words at
// GuiPlaybackLifecycle::stop_playback_for_modal_open's table). THE ROW IS THE CONNECTED OUTPUT'S (architect
// 2026-12-29: "So this is a per device key. I'm only interested in Bluetooth
// devices"): `playback_trims` holds one trim per Bluetooth output, and the
// row, its value and its handle are the trim of THE OUTPUT THE STREAM STANDS
// ON (AppState::FolderOverlay::trim_output), the lift writing that output's
// entry alone; with no such output (no stream, the tablet's speaker, a wired
// output, a Bluetooth one whose address gives no key) THE ROW STAYS IN ITS
// PLACE, GREYED, its value `0.0 dB` and its handle at the right end, which
// is what sounds, and its slider takes no touch. No device is named there.
// THE SLIDER IS THE KEY'S ONE DOOR: its row
// never opens the
// line editor or a list. The assert pins that no key is of two kinds.
inline constexpr const char* kSettingsSliderKeys[] = {
    "playback_trims",
};
inline constexpr bool settings_key_has_slider(std::string_view key) {
    for (const char* k : kSettingsSliderKeys)
        if (key == k) return true;
    return false;
}
consteval bool settings_slider_keys_are_editable_and_unlisted() {
    for (const char* k : kSettingsSliderKeys) {
        if (!is_settings_editor_key(k)) return false;
        for (const char* v : kSettingsValueListKeys)
            if (std::string_view(k) == v) return false;
    }
    return true;
}
static_assert(settings_slider_keys_are_editable_and_unlisted());

// A SLIDER KEY'S STOPS for `key`, one of kSettingsSliderKeys, in the
// slider's order, its first stop at the track's start: every value the row
// can stand on, each in its own spelling, which the lift commits —
// `playback_trims` one output's 31 words from `-3.0` up to `0.0`
// (format_playback_trim over the grammar's range, device_config.h). THE
// STOP'S INDEX IS THE CONTRACT'S WORD FOR A VALUE: the OVERLAY section
// publishes the handle's stop and every stop's shown text (write_overlay),
// and the RowSlide command names a stop, which its door turns back into the
// key's word here. Listed afresh at each call; nothing is cached. Defined
// in settings_editor.cpp.
std::vector<std::string> settings_slider_stops(std::string_view key);

// A SLIDER ROW'S VALUE for `key`, one of its stops' words: `playback_trims`
// the trim of the row's output (AppState::FolderOverlay::trim_output),
// `0.0` for an output with no entry and for no output. The row's line
// carries it (GuiInputHandler::spell_slider_row) where every other row's
// carries the key's whole value (setting_line). Defined in
// settings_editor.cpp.
std::string settings_slider_value(const AppState& app, std::string_view key);
// THE KEY'S VALUE WITH THE ROW'S STOP `word` IN IT, what the lift commits:
// `playback_trims` the config's list with the row's output's entry at
// `word`, taken out at `0.0`, in the writer's spelling, so an unchanged trim
// is byte for byte the unchanged list. Defined in settings_editor.cpp.
std::string settings_slider_commit_value(const AppState& app,
                                         std::string_view key,
                                         std::string_view word);

// THE SOUNDING TRIM, in whole tenths of a dB (architect 2026-12-29) — THE
// GAIN THE ENGINE HOLDS NOW, ONE FUNCTION, the tick's (main.cpp's
// refresh_playback_trim, which hands the engine its answer at every pass):
// the value under the held handle of the settings page's `playback_trims`
// row while one is held (no project sound under that page, whose open stops
// play, architect 2026-12-30: the held value is set at rest, the
// definition's note; AppState::FolderOverlay::slider_hold; the tick lets
// a handle go whose output went away before it asks,
// GuiInputHandler::follow_trim_output), else the device config's entry of
// THE OUTPUT THE STREAM STANDS ON (GuiPlayback::output_key), 0 where that
// output has no entry, takes no trim, or no stream stands. AT REST THE
// SOUNDING GAIN IS THE CONFIG'S VALUE FOR THAT OUTPUT, BY
// CONSTRUCTION: no sounding value is stored anywhere to go stale — it is
// derived here, every tick, from the config and the hold — and the hold
// stands only between a held handle's value and its lift, a field of the
// listing's own overlay that leaves with it (the field's comment). Defined
// in settings_editor.cpp.
int sounding_playback_trim_tenths(const AppState& app,
                                  const GuiPlayback& playback);

// THE SETTINGS PAGE'S ROW NAMES — ONE TABLE (architect 2026-11-29, the port
// to real Material 3 components: "SETTINGS: whatever is stock. We don't need
// anything fancy", a two-line list, the key's name in words on top and its
// value beneath): one Title Case name per key the page lists, the editable
// keys of kSettingsEditorKeys and the disabled rows of
// kSettingsPagePieceKeys, each the key's plain meaning. TWO READERS, both
// ui_snapshot.cpp's, through settings_key_name: the OVERLAY section's row
// names (write_overlay), which the Material page shows as the row's first
// line, the row's value its second, the key and the value split off the
// row's `key=value` line (GuiSettingsEditor::setting_line, the listing's
// spelling); and the EDITOR section's field label for a typed row
// (editor_label's SettingsAssignment arm). The assert
// below fails the build for a listed key with no name here.
struct SettingsKeyName {
    const char* key;
    const char* name;
};
inline constexpr SettingsKeyName kSettingsKeyNames[] = {
    {"scale", "Scale"},           {"bpm", "BPM"},
    {"projects_repo", "Projects Repository"},
    {"projects_path", "Projects Path"},
    {"frame_beat", "Refreshes per Frame"},
    // "Gain": on screen the render trim owns the word trim; the key and every identifier keep it (architect 2026-12-29).
    {"playback_trims", "Playback Gain"},
};
// THE ROW NAME of `key`, empty for a key the page does not list.
inline constexpr std::string_view settings_key_name(std::string_view key) {
    for (const SettingsKeyName& n : kSettingsKeyNames)
        if (key == n.key) return n.name;
    return {};
}
consteval bool settings_key_names_cover() {
    for (const SettingsEditorKey& k : kSettingsEditorKeys)
        if (settings_key_name(k.key).empty()) return false;
    for (const char* k : kSettingsPagePieceKeys)
        if (settings_key_name(k).empty()) return false;
    return true;
}
static_assert(settings_key_names_cover());

// THE SHOWN TEXT of `key`'s value `value` — ONE FUNCTION, THE TWO READERS'
// (the page's row's value line and a slider row's stops, the snapshot's
// OVERLAY section, ui_snapshot.cpp's write_overlay, at every publish; the
// value list's rows, GuiInputHandler::build_value_list_rows, at the list's
// open). A `playback_trims` row's word, one output's trim
// (settings_slider_value) and never the key's list, is shown WITH ITS UNIT,
// `-1.5 dB`, `0.0 dB` (architect 2026-12-29: the word and its unit, on the
// row's value line and on the slider's floating value label alike, which say the same
// words). A
// `frame_beat` word is shown as `N (R FPS)` (architect 2026-12-10: the
// key's own word, the refreshes per frame, with the rate it gives on the
// panel as it runs said beside it; THE SYSTEM'S MOTION SMOOTHNESS CHOOSES
// THE PANEL, THE ROW THE REFRESHES PER FRAME; and the row's words, his of
// the same day: "I would change the language from refreshes a frame to
// refreshes per frame. Since this is the inverse of FPS and I would put in
// parentheses 45 FPS instead of a second."), R the whole number nearest
// 1 s / (N · W), W the working panel's period
// (GuiPlatform::working_panel_period_ns): "1 (90 FPS)", "2 (45 FPS)",
// "3 (30 FPS)", "4 (23 FPS)" on the panel at 90, "1 (60 FPS)",
// "2 (30 FPS)", "3 (20 FPS)", "4 (15 FPS)" at 60, "4 (30 FPS)" at 120;
// WHERE NO PERIOD IS KNOWN YET, THE WORD ALONE ("2"):
// the row never shows a rate off the vote's number, the panel's top rate
// the window asks (adopt_window), but only off a period the panel carried.
// EVERY OTHER VALUE IS SHOWN AS IT IS SPELLED (a path):
// no listed key's word needs a name of its own, so no table of names stands
// (a table exists iff a value needs one). THE TEXT IS SHOWN, NEVER
// COMMITTED: a value list's row carries the key's word apart from it
// (AppState::FolderOverlayRow::value), and that word is what its tap
// commits. Defined in settings_editor.cpp.
std::string settings_value_text(std::string_view key, std::string_view value);

struct GuiSettingsEditor {
    AppState&             app;
    Viewport&             viewport;
    GuiPlaybackLifecycle& playback_lifecycle;
    // The card surface for the refusals this unit answers with a sentence:
    // every refused commit says its reason on a card (which the editor door
    // seats on the field's own error line, GuiInputHandler::on_ui_command).
    GuiNotifications&     notifications;

    GuiSettingsEditor(AppState&             app_,
                      Viewport&             viewport_,
                      GuiPlaybackLifecycle& playback_lifecycle_,
                      GuiNotifications&     notifications_)
        : app(app_),
          viewport(viewport_),
          playback_lifecycle(playback_lifecycle_),
          notifications(notifications_) {}

    // THE ONE OPEN (the head, architect 2026-10-28; the value alone,
    // architect 2026-11-19): the editor on `key`, an editable row's key that
    // opens no value list and carries no slider
    // (GuiInputHandler::settings_page_commit, its one
    // caller, after the page's close; asserted), its entry prefilled with
    // THE VALUE THE KEY HOLDS (setting_value, the writer's spelling), landed
    // through text_editor::replace_selection, the one incoming filter — then
    // SELECTED WHOLE, the caret at the
    // VALUE'S END (text_editor::select_whole_text, every editor's open). It
    // RECORDS THE KEY (page_key, below).
    void open(const std::string& key);
    // THE OPEN'S KEY (architect 2026-10-28 night, the editor a sub-page of
    // the settings page; 2026-11-19, the key the commit writes):
    // recorded by open() and read by commit(), which composes the
    // assignment from it and the entry's value, and by the one return hook
    // (GuiInputHandler::handle_settings_editor_key), which reopens the page
    // on its row when the editor closes. Nothing typed changes it.
    const std::string& page_key() const { return page_key_; }
    // THE SETTINGS PAGE'S ROW TEXT for `key`: `key=` and the key's current
    // value as the recall gives it (setting_value below). Read by the
    // settings page's builder for each of kSettingsEditorKeys and for the
    // page's disabled `scale` and `bpm` (kSettingsPagePieceKeys, the engine
    // keys the recall formats), every one of which recalls by construction (the
    // head's roads); a key that recalls nothing is a program bug and asserts.
    std::string setting_line(const std::string& key) const;
    // THE KEY'S CURRENT VALUE as the recall gives it, the writer's spelling
    // (recall_setting_value, settings_editor.cpp, this its one reader) —
    // setting_line's value side, the value list's seat (the row whose value
    // is this) and the line editor's prefill at the open.
    // Asserts for a key that recalls nothing, as setting_line does.
    std::string setting_value(const std::string& key) const;
    // THE VALUE LIST'S VALUES for `key`, one of kSettingsValueListKeys, in
    // the list's order, each value in the key's own spelling, which its
    // tap commits — the list's rows, one per
    // value (GuiInputHandler::build_value_list_rows): `frame_beat` its four
    // words in kFrameBeatWords' order (2026-12-04; `1` 2026-12-10; `4`
    // 2026-12-11). Every
    // value is the key's writer spelling
    // (format_frame_beat), so the seat compares
    // it with setting_value byte for byte; a row SHOWS the value's text
    // (settings_value_text). Listed afresh
    // at each call; nothing is cached.
    std::vector<std::string> value_choices(const std::string& key) const;
    void exit_no_commit();
    void commit();
    // THE DEVICE KEYS' COMMIT — ONE BODY, THREE DOORS (architect 2026-10-25,
    // 2026-10-28 for the value lists' keys, 2026-12-29 for the slider's):
    // the line editor's commit
    // (commit_device_setting, below, the editor's door) for `projects_repo`
    // and `projects_path`, a VALUE LIST's pick
    // (GuiInputHandler::value_list_commit) for `frame_beat`, and A SLIDER'S
    // LIFT (GuiInputHandler::settings_page_slide) for `playback_trims`, its
    // value the whole list as it would stand
    // (settings_slider_commit_value), each
    // key reaching it by
    // its one door since the line's key is its row's (architect 2026-11-19)
    // — one body per key (the head's one body). The key's grammar decides, a
    // refusal printed and carded ("Settings edit rejected: <reason>"); a
    // value the key already holds is the unchanged no-op, a stderr line and
    // nothing written;
    // otherwise the live struct takes it and the
    // device config is written (persist_device_config: a failure cards, the
    // live value standing for the session), with a card on success for
    // `projects_path` alone. THE EDITOR IS NOT TOUCHED HERE: the line's door
    // refuses or closes its field on the outcome, the list's door returns
    // to the settings page whatever the outcome, and the slider's door
    // lets its handle go and spells its row's line anew. `key` is one of
    // kSettingsEditorKeys by all three doors (asserted): every editable
    // row's key is a device key (2026-12-09).
    enum class DeviceSettingOutcome { Refused, Unchanged, Applied };
    DeviceSettingOutcome apply_device_setting(const std::string& key,
                                              const std::string& value);

    // THE DEVICE CONFIG'S WRITE, ADVISORY (the commit's persist): the whole
    // struct written (write_device_config, device_config.h); a failure prints
    // the diagnostic and cards the display, the live value standing either
    // way. Returns whether the file was written. TWO READERS: every device
    // key's commit (apply_device_setting's persist) and the sticky lamps'
    // comparator (main.cpp's refresh_lit_lamps, 2026-11-24:
    // one write on a tick whose lit set differs from the struct's).
    bool persist_device_config();

private:
    // THE LINE'S DOOR onto apply_device_setting (the head's one body), the
    // commit fully handled — the field refused, standing as it was, on a
    // refusal, the editor closed on an applied or unchanged value.
    void commit_device_setting(const std::string& key,
                               const std::string& value);
    // The open's key (page_key above); written by open() alone.
    std::string page_key_;
};
