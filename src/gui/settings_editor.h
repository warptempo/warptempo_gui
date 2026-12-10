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

struct GuiInputHandler;

// THE SETTINGS EDITOR — THE LINE EDITOR OF THE SETTINGS PAGE'S ROWS. IT
// OPENS FROM THE SETTINGS PAGE (architect 2026-10-28): the Settings key
// (the chrome's top row, MainPageSurface.java) and its chord, bare
// `;`, raise the page, the folder
// overlay's list of kSettingsEditorKeys below, one `key=value` row each,
// `scale` and `bpm` shown beside them as disabled rows
// (kSettingsPagePieceKeys, architect 2026-10-29)
// (GuiInputHandler::open_settings_page), and the tap of an
// editable row whose key has no value list closes the page and opens this
// editor ON THAT ROW'S KEY, ITS ENTRY PREFILLED WITH THE VALUE THE KEY HOLDS,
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
// apply_device_setting.
//
// The editor is the line front-end to THE EDITABLE KEYS THE SETTINGS PAGE
// LISTS whose domain is no short list: every editable key
// of the per-device config without a value list — projects_repo and
// projects_path; the keys with a value list, waveform_grow, palette and
// frame_beat, commit through this editor's own body from their lists.
// (The config's key last_project is the program's own and has no editor,
// and lit_lamps is the sticky lamps' own keys', the main-page rule at
// kSettingsEditorKeys.) It
// funnels each key into the SAME code its other door uses (no parallel
// writers). commit() routes the open's key through ONE BODY:
//    The device keys — projects_repo, projects_path, waveform_grow,
//    palette and frame_beat — in ONE body,
//    apply_device_setting (commit_device_setting the line's door onto it,
//    the value list the other, a listed key reaching it through its
//    list alone): the key's own grammar owner in device_config.h decides (a
//    refused commit and its card), the live struct takes the value, and the
//    commit WRITES THE DEVICE CONFIG — that write is the whole persist,
//    Ctrl+S carrying only the sidecar keys.
//    projects_repo is in force at once (every reader reads the
//    live field); projects_path is in force for the next Open project and the
//    next launch, the open project staying open, and the commit says so on a
//    card; waveform_grow at once, applied live at the list's tap,
//    the window repainted (GuiInputHandler::apply_waveform_grow), no card
//    (the waveform is the answer); palette at the next launch, which reads
//    it before the activity's theme is final (device_config.h's list), no
//    card and nothing on screen changing before then (architect
//    2026-12-04: no notice, no restart prompt, no live re-theming), its
//    settings row saying so always (READ AT THE LAUNCH, at
//    kSettingsEditorKeys); frame_beat the same, at the next launch, which
//    seats it before the loop runs (device_config.h's list), no card.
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
// IS NO CHOICE EDITOR EITHER (2026-10-28): its other rows commit nothing,
// each opening this line editor.
//
// THE EDITABLE KEYS — ONE TABLE, THE FIVE (2026-12-09): the DEVICE
// CONFIG's five editable keys in that file's
// writer order (kDeviceConfigKeys, device_config.cpp — `last_project` has
// no editor, nor have the sticky lamps, below); NO PIECE KEY (architect
// 2026-12-09: the piece's four typed keys and the score's folder left, "I
// meant the per piece ones should go"). THE TABLE IS THE SETTINGS PAGE'S
// EDITABLE ROSTER, EXACTLY, AND THE ONLY KEYS THIS EDITOR WRITES (architect
// 2026-10-28: the per-tab keys stay off, "I won't set it manually", and so
// does every key with a GUI lever — follow, read-only, the view keys —
// EXCEPT `scale` and `bpm`, which the BPM key writes: the page SHOWS those
// two as DISABLED rows, architect 2026-10-29, "bpm and scale should be
// viewable but disabled. they are useful for notes", and they stay out of
// this table, so the page's rows never offer them to the line editor;
// kSettingsPagePieceKeys below; architect 2026-11-19: the entry holds the
// value alone, so no key off this table has a typed road); a key added to the
// product's editable set joins this table by hand. A KEY SHOWN AND EDITED ON
// THE MAIN PAGE GETS NO SETTINGS ROW (architect 2026-11-05, 2026-11-24):
// the sticky lamps, `lit_lamps`, are seen and set on their own four keys
// (MAGNIFY, FOLLOW, RESTRICT, RELEASE; 2026-11-30), so the key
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
// start — `palette`, which the launch reads before the activity's theme is
// final, and `frame_beat`, which the launch seats before the loop runs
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
    {"waveform_grow", false}, {"palette", true},
    {"frame_beat", true},
};

// THE NEXT START'S WORDS, the settings row of a key read at the launch
// (`read_at_launch` above): one clause, sentence case, a description.
inline constexpr const char* kSettingsNextStartNote =
    "Takes effect at the next start";

// IS `key` ONE OF kSettingsEditorKeys — a key the settings page lists as an
// editable row, and so one this editor or its value list writes?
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

// THE KEYS WITH A VALUE LIST — ONE TABLE, TWO KEYS (architect 2026-10-28,
// 2026-10-31 for `waveform_grow`, 2026-12-04 for `palette` and `frame_beat`): the settings page's row for one of these swaps the folder overlay's content to THE
// KEY'S VALUES (GuiInputHandler::build_value_list_rows, its rows from
// GuiSettingsEditor::value_choices below), and a row's tap commits that value
// at once through apply_device_setting, the device keys' one body, then
// returns to the page on that key's row (the list a sub-page of the page,
// architect 2026-10-28). Every other editable page row opens the line
// editor; a disabled piece row takes no tap (kSettingsPagePieceKeys). Each
// is a device key with a short domain the list can show whole: the grow's
// 9 quarters, the palette's 2 words, the beat's 3. A LIST IS FLAT, its rows the values alone, no title row
// (architect 2026-11-22: "the user is expected to have expert
// knowledge"). THE LIST IS THE KEY'S ONE DOOR: its
// row never opens the line editor (settings_page_commit), so its value
// reaches apply_device_setting through the list's tap alone.
inline constexpr const char* kSettingsValueListKeys[] = {
    "waveform_grow", "palette", "frame_beat",
};
inline bool settings_key_has_value_list(std::string_view key) {
    for (const char* k : kSettingsValueListKeys)
        if (key == k) return true;
    return false;
}

// THE SETTINGS PAGE'S ROW NAMES — ONE TABLE (architect 2026-11-29, the port
// to real Material 3 components: "SETTINGS: whatever is stock. We don't need
// anything fancy", a two-line list, the key's name in words on top and its
// value beneath): one Title Case name per key the page lists, the editable
// keys of kSettingsEditorKeys and the disabled rows of
// kSettingsPagePieceKeys, each the key's plain meaning. The Material page
// shows it as the row's first line (the snapshot's OVERLAY section,
// ui_snapshot.cpp's write_overlay, the one reader), the row's value its
// second, both split off the row's `key=value` line
// (GuiSettingsEditor::setting_line, the listing's spelling). The assert
// below fails the build for a listed key with no name here.
struct SettingsKeyName {
    const char* key;
    const char* name;
};
inline constexpr SettingsKeyName kSettingsKeyNames[] = {
    {"scale", "Scale"},           {"bpm", "BPM"},
    {"projects_repo", "Projects Repository"},
    {"projects_path", "Projects Path"},
    {"waveform_grow", "Waveform Grow"},
    {"palette", "Palette"},
    {"frame_beat", "Refreshes per Frame"},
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

// THE VALUES' NAMES — ONE TABLE (architect 2026-12-04: names Title Case,
// "System", "Material" (2026-12-05)): a value whose spelling in the config
// is not what the user reads is SHOWN by its name, as the settings page's
// row shows a key by its name (kSettingsKeyNames), through
// settings_value_text below, the two readers' one function; the config, the
// recall and the commit keep the word. A value with no line here is shown
// as it is spelled (the grow's `1.25`, a path). THE BEAT'S WORDS HAVE NO
// LINE HERE: their shown text is computed, by settings_value_text, off the
// working panel's period. The assert below fails the build for a palette
// word with no name.
struct SettingsValueName {
    const char* key;
    const char* value;
    const char* name;
};
inline constexpr SettingsValueName kSettingsValueNames[] = {
    {"palette", "system", "System"},
    {"palette", "material", "Material"},
};
// THE NAME of `key`'s value `value`: its line's name, or the value itself.
inline constexpr std::string_view settings_value_name(std::string_view key,
                                                      std::string_view value) {
    for (const SettingsValueName& n : kSettingsValueNames)
        if (key == n.key && value == n.value) return n.name;
    return value;
}
consteval bool settings_value_names_cover() {
    for (const char* w : kPaletteWords)
        if (settings_value_name("palette", w) == std::string_view(w))
            return false;
    return true;
}
static_assert(settings_value_names_cover());

// THE SHOWN TEXT of `key`'s value `value` — ONE FUNCTION, THE TWO READERS'
// (the page's row's value line, the snapshot's OVERLAY section,
// ui_snapshot.cpp's write_overlay, at every publish; the value list's rows,
// GuiInputHandler::build_value_list_rows, at the list's open). A
// `frame_beat` word is shown as `N (R FPS)` (architect 2026-12-10: the
// key's own word, the refreshes per frame, with the rate it gives on the
// panel as it runs said beside it; THE SYSTEM'S MOTION SMOOTHNESS CHOOSES
// THE PANEL, THE ROW THE REFRESHES PER FRAME; and the row's words, his of
// the same day: "I would change the language from refreshes a frame to
// refreshes per frame. Since this is the inverse of FPS and I would put in
// parentheses 45 FPS instead of a second."), R the whole number nearest
// 1 s / (N · W), W the working panel's period
// (GuiPlatform::working_panel_period_ns): "1 (90 FPS)", "2 (45 FPS)",
// "3 (30 FPS)" on the panel at 90, "1 (60 FPS)", "2 (30 FPS)",
// "3 (20 FPS)" at 60; WHERE NO PERIOD IS KNOWN YET, THE WORD ALONE ("2"):
// the row never shows a rate off the vote's number, the panel's top rate
// the window asks (adopt_window), but only off a period the panel carried.
// Every other value is its name (settings_value_name). Defined in
// settings_editor.cpp.
std::string settings_value_text(std::string_view key, std::string_view value);

struct GuiSettingsEditor {
    AppState&             app;
    Viewport&             viewport;
    GuiPlaybackLifecycle& playback_lifecycle;
    // The card surface for the refusals this unit answers with a sentence:
    // every refused commit says its reason on a card (which the editor door
    // seats on the field's own error line, GuiInputHandler::on_ui_command).
    GuiNotifications&     notifications;
    // Back-pointer to the input handler, wired in main.cpp after both are
    // constructed (the input handler holds this editor by reference, so the
    // dependency is a cycle resolved with a pointer set post-construction —
    // the same shape as the viewport request_* callbacks). Used to reach the
    // live acts that live on GuiInputHandler: the device keys' apply_*
    // (apply_waveform_grow).
    GuiInputHandler*      input = nullptr;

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
    // opens no value list (GuiInputHandler::settings_page_commit, its one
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
    // the list's order, each value in the key's own spelling, which the
    // row shows, unitless, and its tap commits — the list's rows, one per
    // value (GuiInputHandler::build_value_list_rows): `waveform_grow` 0 up
    // to 2 in quarters (2026-10-31), `palette` its two words in
    // kPaletteWords' order and `frame_beat` its three in kFrameBeatWords'
    // (2026-12-04; `1` 2026-12-10). Every value is the key's writer spelling
    // (format_waveform_grow, format_palette, format_frame_beat), so the seat compares
    // it with setting_value byte for byte; a row SHOWS the value's text
    // (settings_value_text). Listed afresh
    // at each call; nothing is cached.
    std::vector<std::string> value_choices(const std::string& key) const;
    void exit_no_commit();
    void commit();
    // THE DEVICE KEYS' COMMIT — ONE BODY, TWO DOORS (architect 2026-10-25,
    // 2026-10-28 for the value lists' keys): the line editor's commit
    // (commit_device_setting, below, the editor's door) for `projects_repo`
    // and `projects_path`, and a VALUE LIST's pick
    // (GuiInputHandler::value_list_commit) for `waveform_grow`, `palette`
    // and `frame_beat`, each key
    // reaching it by
    // its one door since the line's key is its row's (architect 2026-11-19)
    // — one body per key (the head's one body). The key's grammar decides, a
    // refusal printed and carded ("Settings edit rejected: <reason>"); a
    // value the key already holds is the unchanged no-op, a stderr line and
    // nothing written;
    // otherwise the live struct takes it, the key's live apply runs and the
    // device config is written (persist_device_config: a failure cards, the
    // live value standing for the session), with a card on success for
    // `projects_path` alone. THE EDITOR IS NOT TOUCHED HERE: the line's door
    // refuses or closes its field on the outcome, and the list's door
    // returns to the settings page whatever the outcome. `key` is one of
    // kSettingsEditorKeys by both doors (asserted): every editable row's key
    // is a device key (2026-12-09).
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
