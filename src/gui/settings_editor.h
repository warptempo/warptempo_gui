#pragma once

#include "app_state.h"
#include "audio.h"
#include "device_config.h"
#include "notifications.h"
#include "playback_lifecycle.h"
#include "viewport.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

struct Selection;
struct Undo;
struct GuiTargetRender;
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
// whitespace trimmed, a `=` or a space inside it kept (a url's `?v=`, a
// notes line) — and commits it through the key's own road below. So the
// keys with no editable row — a tab's read-only bit, the view keys, the
// per-tab viewport, zoom, playhead and trim, the score's range and
// positions, `scale` and `bpm` — have no road through this editor: each is
// written by its own lever (the padlock key, the view keys and the tab pair, the
// gestures, Reset Trim, the score viewer's START / END and its pages, the
// BPM form and the loads), the per-tab keys his "I won't set it manually"
// (2026-10-28). The cancel closes it uncommitted, and EITHER WAY THE PAGE COMES BACK,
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
// LISTS whose domain is no short list: the piece's `title`, `notes`, `url`
// and `cover` and the score's folder `score_path`, and every editable key
// of the per-device config without a value list — projects_repo,
// projects_path and waveform_height; the keys with a value list,
// waveform_grow, palette and frame_beat, commit through this editor's own
// body from their lists.
// (The config's key last_project is the program's own and has no editor,
// and lit_lamps is the sticky lamps' own keys', the main-page rule at
// kSettingsEditorKeys.) It
// funnels each key into the SAME code its other door uses (no parallel
// writers). commit() routes the open's key through:
// 1. The device keys — projects_repo, projects_path, waveform_grow,
//    waveform_height, palette and frame_beat — in ONE body,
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
//    (the waveform is the answer); waveform_height at the next launch,
//    which reads it before the main page's first layout (device_config.h's
//    list), no card, its settings row saying so always (READ AT THE
//    LAUNCH); palette at the next launch, which reads
//    it before the activity's theme is final (device_config.h's list), no
//    card and nothing on screen changing before then (architect
//    2026-12-04: no notice, no restart prompt, no live re-theming), its
//    settings row saying so always (READ AT THE LAUNCH, at
//    kSettingsEditorKeys); frame_beat the same, at the next launch, which
//    seats it before the loop runs (device_config.h's list), no card.
// 2. `score_path` (commit_gui_setting): the score viewer's file's key,
//    under that file's grammar owner, its folder READ at the commit and
//    WRITTEN THROUGH to the file (score_viewer_file.h). It has no undo entry
//    or dirty bit; a same-value commit no-op-deactivates like the engine
//    no-op gate.
// 3. The piece's four editable engine keys, `title`, `notes`, `url` and
//    `cover`, go through validate_engine_setting; on success the field of
//    app.engine_settings is updated and a settings-undo entry pushed. This
//    arm is also where the read-only lock lives (architect 2026-09-04: the
//    lock governs the keys, not the surface): an engine key IS the
//    piece, so a locked active tab refuses it with the lock's own card,
//    while items 1 and 2 above commit on a locked tab. The opener refuses no
//    lock; the account is at GuiSettingsEditor::open. (Its road onto a
//    locked tab is the settings page's rows, the page opened by bare `;` and
//    the Settings button, both on the read-only allowlist the iteration gate
//    inherits, so the commit arm's lock refusal is where a locked key
//    refuses.)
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
// THE EDITABLE KEYS — ONE TABLE, THE ELEVEN (2026-12-08): the
// five
// PIECE keys a hand edits (the
// piece's metadata, the engine keys of engine_settings.h, and the score
// folder, the score viewer's file's, typed only for another movement's
// folder, architect 2026-10-26), then the DEVICE
// CONFIG's six editable keys in that file's
// writer order (kDeviceConfigKeys, device_config.cpp — `last_project` has
// no editor, nor have the sticky lamps, below). THE TABLE IS THE SETTINGS PAGE'S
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
// GuiInputHandler::build_settings_page_rows lists the device keys first in
// this table's order, the split at kSettingsEditorPieceKeyCount, and then
// the piece rows in kSettingsPagePieceKeys' order, no title row over either
// (architect 2026-11-22).
//
// READ AT THE LAUNCH (`read_at_launch`; architect 2026-12-04, "yes, add it
// next time"): a key whose committed value takes effect only at the next
// start — `waveform_height`, which the launch reads before the main page's
// first layout (architect 2026-12-08; the mark the planner's, 2026-12-08),
// `palette`, which the launch reads before the activity's theme is final,
// and `frame_beat`, which the launch seats before the loop runs (commit()'s
// item 1 above). ITS SETTINGS ROW SAYS SO, kSettingsNextStartNote
// on its supporting text's second line (ui_snapshot.cpp's write_overlay, the
// one reader); no row of a key in force at once says anything.
// `projects_path` is not marked: it is in force for the next Open project
// too, and its commit says so on a card.
struct SettingsEditorKey {
    const char* key;
    bool read_at_launch;
};
inline constexpr SettingsEditorKey kSettingsEditorKeys[] = {
    {"title", false},         {"notes", false},
    {"url", false},           {"cover", false},
    {"score_path", false},
    {"projects_repo", false}, {"projects_path", false},
    {"waveform_grow", false}, {"waveform_height", true},
    {"palette", true},        {"frame_beat", true},
};
// THE PIECE KEYS' COUNT — the table's first five; the rest are the device
// config's. The page's two runs of rows split the table here, and the asserts pin
// the boundary to its two names so a key added on the wrong side fails the
// build.
inline constexpr std::size_t kSettingsEditorPieceKeyCount = 5;
static_assert(std::string_view(kSettingsEditorKeys[kSettingsEditorPieceKeyCount - 1].key) ==
                  "score_path" &&
              std::string_view(kSettingsEditorKeys[kSettingsEditorPieceKeyCount].key) ==
                  "projects_repo");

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
// settings_io.cpp; architect 2026-10-29): the five piece keys above and,
// after `title`, the two the BPM key writes, `scale` and `bpm`, SHOWN
// DISABLED — "bpm and scale should be viewable but disabled. they are useful
// for notes". A key here that is not one of kSettingsEditorKeys is a
// DISABLED row (AppState::FolderOverlayRow::Kind::Disabled): its line as
// GuiSettingsEditor::setting_line spells it, shown disabled, never
// seated and taking no press (folder_overlay::row_is_inert). The assert pins
// the table's editable keys to the editor table's piece keys, in order, so
// the page's piece rows and the editor's roster cannot drift apart.
inline constexpr const char* kSettingsPagePieceKeys[] = {
    "title", "scale", "bpm", "notes", "url", "cover", "score_path",
};
consteval bool settings_page_piece_keys_pinned() {
    std::size_t editable = 0;
    for (const char* k : kSettingsPagePieceKeys) {
        if (!is_settings_editor_key(k)) continue;
        if (editable >= kSettingsEditorPieceKeyCount ||
            std::string_view(k) != kSettingsEditorKeys[editable].key)
            return false;
        ++editable;
    }
    return editable == kSettingsEditorPieceKeyCount;
}
static_assert(settings_page_piece_keys_pinned());

// THE KEYS WITH A VALUE LIST — ONE TABLE, THREE KEYS (architect 2026-10-28,
// 2026-10-31 for `waveform_grow`, 2026-12-04 for `palette` and `frame_beat`): the settings page's row for one of these swaps the folder overlay's content to THE
// KEY'S VALUES (GuiInputHandler::build_value_list_rows, its rows from
// GuiSettingsEditor::value_choices below), and a row's tap commits that value
// at once through apply_device_setting, the device keys' one body, then
// returns to the page on that key's row (the list a sub-page of the page,
// architect 2026-10-28). Every other editable page row opens the line
// editor; a disabled piece row takes no tap (kSettingsPagePieceKeys). Each
// is a device key with a short domain the list can show whole: the grow's
// 9 quarters, the palette's 2 words, the beat's 2. A LIST IS FLAT, its rows the values alone, no title row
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
    {"title", "Title"},           {"scale", "Scale"},
    {"bpm", "BPM"},               {"notes", "Notes"},
    {"url", "URL"},               {"cover", "Cover"},
    {"score_path", "Score Path"},
    {"projects_repo", "Projects Repository"},
    {"projects_path", "Projects Path"},
    {"waveform_grow", "Waveform Grow"},
    {"waveform_height", "Waveform Height"},
    {"palette", "Palette"},
    {"frame_beat", "Frame Rate"},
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
// "System", "Material" (2026-12-05); the beat's values as the frames a second
// he reads, "30" and "45", where the key holds the refreshes a frame the
// gate counts): a value whose spelling in the config is not what the user
// reads is SHOWN by its name, as the settings page's row shows a key
// by its name (kSettingsKeyNames), on the page's row's value line (the
// snapshot's OVERLAY section, ui_snapshot.cpp's write_overlay) and on the
// value list's rows (GuiInputHandler::build_value_list_rows), the two readers;
// the config, the recall and the commit keep the word. A value with no line
// here is shown as it is spelled (the grow's `1.25`, a path). The assert
// below fails the build for a palette or beat word with no name.
struct SettingsValueName {
    const char* key;
    const char* value;
    const char* name;
};
inline constexpr SettingsValueName kSettingsValueNames[] = {
    {"palette", "system", "System"},
    {"palette", "material", "Material"},
    {"frame_beat", "3", "30"},
    {"frame_beat", "2", "45"},
};
// THE SHOWN TEXT of `key`'s value `value`: its name, or the value itself.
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
    for (const FrameBeatWord& w : kFrameBeatWords)
        if (settings_value_name("frame_beat", w.word) ==
            std::string_view(w.word))
            return false;
    return true;
}
static_assert(settings_value_names_cover());

struct GuiSettingsEditor {
    AppState&             app;
    GuiAudio&             audio;
    Viewport&             viewport;
    // The engine-key commit rebuilds the warp map, so it clears any resting
    // region AND the selection with it (architect 2026-07-29 — the
    // teardown is at that commit's tail). This member exists for that clear.
    Selection&            selection;
    Undo&                 undo;
    GuiTargetRender&   target_render;
    GuiPlaybackLifecycle& playback_lifecycle;
    // The card surface for the refusals this unit answers with a sentence:
    // every refused commit says its reason on a card (which the editor door
    // seats on the field's own error line, GuiInputHandler::on_ui_command),
    // and the read-only lock
    // says its own at the engine-key commit arm (the lock governs the keys,
    // not the opener; the settings page's opener is admitted by the lock).
    GuiNotifications&     notifications;
    // Back-pointer to the input handler, wired in main.cpp after both are
    // constructed (the input handler holds this editor by reference, so the
    // dependency is a cycle resolved with a pointer set post-construction —
    // the same shape as the viewport request_* callbacks). Used to reach the
    // live acts that live on GuiInputHandler: the device keys' apply_*
    // (apply_waveform_grow).
    GuiInputHandler*      input = nullptr;

    GuiSettingsEditor(AppState&             app_,
                      GuiAudio&             audio_,
                      Viewport&             viewport_,
                      Selection&            selection_,
                      Undo&                 undo_,
                      GuiTargetRender&   target_render_,
                      GuiPlaybackLifecycle& playback_lifecycle_,
                      GuiNotifications&     notifications_)
        : app(app_),
          audio(audio_),
          viewport(viewport_),
          selection(selection_),
          undo(undo_),
          target_render(target_render_),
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
    // page's disabled `scale` and `bpm` (kSettingsPagePieceKeys, engine keys
    // the recall formats), every one of which recalls by construction (the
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
    // kPaletteWords' order and `frame_beat` its two in kFrameBeatWords'
    // (2026-12-04). Every value is the key's writer spelling
    // (format_waveform_grow, format_palette, format_frame_beat), so the seat compares
    // it with setting_value byte for byte; a row SHOWS the value's name
    // (settings_value_name). Listed afresh
    // at each call; nothing is cached.
    std::vector<std::string> value_choices(const std::string& key) const;
    void exit_no_commit();
    void commit();
    // THE DEVICE KEYS' COMMIT — ONE BODY, TWO DOORS (architect 2026-10-25,
    // 2026-10-28 for the value lists' keys): the line editor's commit
    // (commit_device_setting, below, the editor's door) for `projects_repo`,
    // `projects_path` and `waveform_height`, and a VALUE LIST's pick
    // (GuiInputHandler::value_list_commit) for `waveform_grow`, `palette`
    // and `frame_beat`, each key
    // reaching it by
    // its one door since the line's key is its row's (architect 2026-11-19)
    // — one body per key (the head's item 1). The key's grammar decides, a
    // refusal printed and carded ("Settings edit rejected: <reason>"); a
    // value the key already holds is the unchanged no-op, a stderr line and
    // nothing written;
    // otherwise the live struct takes it, the key's live apply runs and the
    // device config is written (persist_device_config: a failure cards, the
    // live value standing for the session), with a card on success for
    // `projects_path` alone. THE EDITOR IS NOT TOUCHED HERE: the line's door
    // refuses or closes its field on the outcome, and the list's door
    // returns to the settings page whatever the outcome. NotDeviceKey for
    // any other key.
    enum class DeviceSettingOutcome { NotDeviceKey, Refused, Unchanged, Applied };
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
    // THE LINE'S DOOR onto apply_device_setting (the head's item 1). Returns
    // true when `key` is a device key, the commit then fully handled — the
    // field refused, standing as it was, on a refusal, the editor closed on
    // an applied or unchanged value; false otherwise, so commit() goes on to
    // commit_gui_setting and the engine arm.
    bool commit_device_setting(const std::string& key,
                               const std::string& value);
    // THE ONE KEY OF ITS OWN (the head's item 2): `score_path`. Returns true
    // for it, the commit then fully handled inside (applied + deactivated, or
    // refused with a card); false for any other key, so commit() goes on to
    // the engine arm. The apply routes through the key's own chokepoint — no
    // parallel state writer.
    bool commit_gui_setting(const std::string& key, const std::string& value);
    // The open's key (page_key above); written by open() alone.
    std::string page_key_;
};
