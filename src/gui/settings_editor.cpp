#include "settings_editor.h"

#include "device_config.h"
#include "platform.h"      // GuiPlatform::working_panel_period_ns
#include "settings_io.h"
#include "text_editor.h"

#include <cassert>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

// The commit's interactive latitude: strip surrounding whitespace from the
// entry's value (the FILE boundary is byte-exact and trims nothing).
//
// IT CANNOT SPLIT A MULTI-BYTE CHARACTER, which matters now that values carry
// UTF-8. `std::isspace` is consulted in the "C" locale — nothing in this
// program calls setlocale (locale_check.h states and enforces that) — where it
// is true for exactly 0x09..0x0d and 0x20, all ASCII. Every byte of a UTF-8
// multi-byte sequence is >= 0x80, so no continuation byte can be mistaken for
// whitespace and the trim always lands on a codepoint boundary.
std::string trim_ws(const std::string& s) {
    size_t a = 0;
    while (a < s.size() &&
           std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a &&
           std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

// THE RECALL — `key`'s current value as the writer writes it (the engine
// keys' — the page's disabled `scale` and `bpm` — through
// format_engine_setting_value, the device keys' through
// recall_gui_setting_value), or nothing for a key neither writes. Its one
// reader is
// GuiSettingsEditor::setting_value, which asserts the answer: the page's
// rows and its disabled `scale` / `bpm` (setting_line), the value list's
// seat and the open's prefill.
std::optional<std::string> recall_setting_value(const AppState& app,
                                                const std::string& key) {
    std::optional<std::string> cur =
        format_engine_setting_value(app.engine_settings, key);
    if (!cur) cur = recall_gui_setting_value(app, key);
    return cur;
}

} // namespace

// The one opener, and it carries no read-only decision at all: the lock
// governs the keys, not the surface (architect 2026-09-04).
//
// The editor authors the per-device keys alone, which belong to no piece
// (device_config.h: no undo, no dirty, no Ctrl+S) — none of them what the
// lock protects by the ruling's own vocabulary (read_only_key_blocked,
// input_key_dispatch.cpp: read-only protects the authored musical content,
// the two marker stores and the engine settings, and nothing else). So no
// commit arm here asks a lock: commit_device_setting's keys commit on a
// locked tab, and since no piece key is typed (architect 2026-12-09) no key
// this editor writes is one a lock refuses.
//
// THE OPENER IS LIVE UNDER EITHER LOCK, ONE LEVEL UP TOO (2026-10-21, the
// planner's ruling by the 2026-09-04 rule): bare `;` — the SETTINGS PAGE's
// opener (2026-10-28), whose rows are this editor's one road
// (GuiInputHandler::settings_page_commit) — is on the read-only allowlist
// (read_only_key_blocked's is_settings_page), which the iteration gate
// inherits, and the SETUP key — the chord's spelling on glass —
// stays live under both, so a locked ACTIVE tab keeps its road to the device
// keys. The entry holds THE OPENED KEY'S VALUE ALONE (architect 2026-11-19:
// "One, agree."): nothing typed names another key, so no key
// without an editable row — a tab's read-only bit, the view keys, the
// per-tab band, the score's range and positions, `scale` and `bpm` — has a
// road through this editor; each has its own lever (the head).
void GuiSettingsEditor::open(const std::string& key) {
    // ALREADY OPEN IS SILENT: the editor is on screen, which is the whole
    // answer. (Its one caller is the settings page's row, which no press
    // reaches under the editor's veil; the arm is the opener's own shape.)
    if (text_editor::is_active(app.settings_editor)) return;
    // THE KEY THE COMMIT WRITES AND THE ROW THE CLOSE RETURNS TO (page_key's
    // contract, settings_editor.h): an editable row's, by the one caller.
    assert(is_settings_editor_key(key) && !settings_key_has_value_list(key) &&
           !settings_key_has_slider(key) &&
           "the line editor opens on an editable row's key");
    page_key_ = key;
    // THE MODAL PLAYBACK STOP IS THE OPENER'S, past the return above — the
    // `h` view's own load raise takes the same shape (the body's own stop
    // runs only when the modal actually opens): a caller-side stop would
    // make a refused open stop a play and open nothing. BEHIND ITS ONE
    // CALLER IT FINDS
    // NOTHING PLAYING: the settings page's own open has stopped (architect
    // 2026-12-30; GuiPlaybackLifecycle::stop_playback_for_modal_open's
    // table); it stays for the opener's shape, as at every editor's open.
    playback_lifecycle.stop_playback_for_modal_open();
    text_editor::enter(app.settings_editor,
                       /*target=*/0,
                       /*initial_pending=*/"",
                       text_editor::Kind::SettingsAssignment);
    // THE PREFILL IS THE VALUE THE KEY HOLDS (setting_value, the writer's
    // spelling) and it lands through the one incoming filter into the empty
    // entry, which passes well-formed UTF-8 verbatim, so a value carrying
    // non-ASCII text opens unchanged and commits back unchanged (architect
    // 2026-08-02, the UTF-8 relaxation). ITS OVER-CAPACITY REFUSAL IS SILENT
    // (2026-08-30): the strictness ruling's two capacity sentences answer
    // what the USER just supplied, and this text is the product's own recall
    // of a value it already holds (kMaxPendingCharsSettings says what it
    // leaves). THEN THE OPEN SELECTS IT WHOLE, the caret at its
    // end (text_editor::select_whole_text, every editor's open; architect
    // 2026-11-27), so the first keystroke replaces it.
    (void)text_editor::replace_selection(app.settings_editor,
                                         setting_value(key));
    text_editor::select_whole_text(app.settings_editor);
    // A MODAL OPEN damages the whole canvas: the editor's field is the
    // chrome's, off the EDITOR section, and the canvas under it repaints
    // whole once.
    viewport.invalidate_all();
}

std::string GuiSettingsEditor::setting_line(const std::string& key) const {
    return key + "=" + setting_value(key);
}

std::string GuiSettingsEditor::setting_value(const std::string& key) const {
    const std::optional<std::string> value = recall_setting_value(app, key);
    assert(value && "a settings page key recalls nothing");
    return *value;
}

// THE SHOWN TEXT (the rule at the declaration, settings_editor.h). R rounds
// half up in whole ns arithmetic; every `frame_beat` value handed here is a
// word of kFrameBeatWords (the recall's format_frame_beat, value_choices'
// list), so the parse always admits it. A `playback_trims` row's word wears
// its unit.
std::string settings_value_text(std::string_view key, std::string_view value) {
    if (key == "playback_trims") return std::string(value) + " dB";
    if (key != "frame_beat") return std::string(value);
    const std::optional<int64_t> period = GuiPlatform::working_panel_period_ns();
    if (!period) return std::string(value);
    const std::optional<int> refreshes = parse_frame_beat(value);
    assert(refreshes && "a frame_beat value off its grammar");
    const int64_t frame_ns = static_cast<int64_t>(*refreshes) * *period;
    const int64_t rate = (1'000'000'000LL + frame_ns / 2) / frame_ns;
    return std::string(value) + " (" + std::to_string(rate) + " FPS)";
}

// THE VALUE LISTS' ROWS (the domains at the declaration). Each arm is
// its key's own domain owner read whole — the beat's words, the one list —
// with every value in the writer's spelling, so
// the row the tap commits is a value the key's grammar takes byte for byte
// and the live value's row is found by a byte compare. A
// row's text carries NO UNIT (architect 2026-10-28 night: "the units are not
// present in the setup main page, so let's remove it from the lists.
// consistent with linux unitless values (ffmpeg, etc)"): it is the value as
// the page's own row shows it (settings_value_text, settings_editor.h), the
// unit living in the key's name and its grammar alone; beside a word stands
// only what it gives on this screen, with its unit: the beat's rate,
// `2 (45 FPS)` (architect 2026-12-10, the row's ruling there). The row's
// tap commits the word alone (build_value_list_rows carries it apart from
// the text), so the commit stays byte-exact.
std::vector<std::string> GuiSettingsEditor::value_choices(
        const std::string& key) const {
    std::vector<std::string> out;
    if (key == "frame_beat") {
        for (const FrameBeatWord& w : kFrameBeatWords) out.push_back(w.word);
    } else {
        assert(false && "a key with no value list");
    }
    return out;
}

// A SLIDER KEY'S STOPS (the contract at the declaration): the key's own
// range owner read whole, each value in the writer's spelling.
std::vector<std::string> settings_slider_stops(std::string_view key) {
    std::vector<std::string> out;
    if (key == "playback_trims") {
        for (int tenths = kPlaybackTrimMinTenths;
             tenths <= kPlaybackTrimMaxTenths; ++tenths)
            out.push_back(format_playback_trim(tenths));
    } else {
        assert(false && "a key with no slider");
    }
    return out;
}

// THE SLIDER ROW'S VALUE AND WHAT ITS LIFT COMMITS (the contracts at the
// declarations). The stop's word is one of settings_slider_stops', so the
// parse always admits it.
std::string settings_slider_value(const AppState& app, std::string_view key) {
    assert(key == "playback_trims" && "a key with no slider");
    (void)key;
    return format_playback_trim(playback_trim_of(
        app.device_config->playback_trims, app.folder_overlay.trim_output));
}

std::string settings_slider_commit_value(const AppState& app,
                                         std::string_view key,
                                         std::string_view word) {
    assert(key == "playback_trims" && "a key with no slider");
    (void)key;
    PlaybackTrims trims = app.device_config->playback_trims;
    if (const std::optional<int> tenths = parse_playback_trim(word))
        seat_playback_trim(trims, app.folder_overlay.trim_output, *tenths);
    return format_playback_trims(trims);
}

// THE SOUNDING TRIM (the rule at the declaration): the held handle's value
// where the settings page's `playback_trims` row is held, else the config's
// for the stream's output. WHAT THE HELD BRANCH SERVES: NO SOUND. Nothing
// of the project's plays under the Settings page (its open stops play,
// architect 2026-12-30; GuiInputHandler::open_settings_page), so a held
// value reaches a silent engine, and by the next play the handle is lifted
// (the config holds the value) or its page is gone (the config's own value
// again). The branch keeps the engine's gain equal to the value the row
// shows at every tick, held or not, and is harmless at rest.
// A hold's value is a word of the key's stops (settings_page_slide, its one
// writer), so the parse always admits it; the config is never null while
// the GUI runs (AppState::device_config), the test the belt every pointer
// read wears.
int sounding_playback_trim_tenths(const AppState& app,
                                  const GuiPlayback& playback) {
    const AppState::FolderOverlay& ov = app.folder_overlay;
    if (ov.owner == AppState::FolderOverlay::Owner::SettingsPage &&
        ov.slider_hold && ov.slider_hold->row >= 0 &&
        ov.slider_hold->row < static_cast<int>(ov.rows.size())) {
        const std::string_view line =
            ov.rows[static_cast<size_t>(ov.slider_hold->row)].name;
        if (line.substr(0, line.find('=')) == "playback_trims") {
            if (const std::optional<int> tenths =
                    parse_playback_trim(ov.slider_hold->value))
                return *tenths;
        }
    }
    return app.device_config != nullptr
               ? playback_trim_of(app.device_config->playback_trims,
                                  playback.output_key())
               : 0;
}

void GuiSettingsEditor::exit_no_commit() {
    if (!text_editor::is_active(app.settings_editor)) return;
    text_editor::deactivate(app.settings_editor);
}

void GuiSettingsEditor::commit() {
    if (!text_editor::is_active(app.settings_editor)) return;

    // THE ASSIGNMENT IS COMPOSED, NEVER PARSED (architect 2026-11-19:
    // "One, agree."): the key is the open's (page_key_, an editable
    // row's), the value the entry's whole text with its surrounding
    // whitespace trimmed (trim_ws, the interactive latitude; the FILE
    // boundary trims nothing). Nothing is split, so a value holding `=` or
    // spaces — a path with a space in it — commits intact, and
    // nothing typed can name another key.
    const std::string& key   = page_key_;
    const std::string  value = trim_ws(app.settings_editor.pending);

    // The device keys — every editable row's key (2026-12-09) — through
    // their one body (the head's; the body's own comment carries the rest).
    commit_device_setting(key, value);
}

// THE DEVICE KEYS' COMMIT (the head's one body). projects_repo and
// projects_path take a direct-set arm here — free text, no undo
// history, no dirty tracking, the settings editor their sole authoring
// surface — as DEVICE preferences (2026-08-27; the path architect
// 2026-09-02): ONE user has ONE
// repository, so the projects home is the device config's (device_config.h)
// and Ctrl+S does not carry it. ONE SHAPE FOR THE TWO.
// The key's own grammar owner in device_config.h decides —
// is_projects_repo, is_projects_path, never a second spelling
// — and a refusal is the refused field and the card with the grammar's own
// reason, through the composer every other key uses. A value byte-equal to
// the live one is the consumed no-op every key of this editor takes (the
// empty value included) and writes nothing. On success the LIVE STRUCT takes
// the value (AppState::device_config, the loop's one — so the other keys
// travel as they stand, the ownership rule at write_device_config) and THIS
// COMMIT IS THE PERSIST: the config is written right here. A failed write is
// advisory — the live value stands for the session — and it
// is SAID: the writer composes the two clauses at its one failure point
// (GuiFailure, failure.h) and this site prints the diagnostic and cards the
// display, the strictness ruling's shape for a press whose result nothing
// paints.
//
// WHEN EACH IS IN FORCE. `projects_repo`: at once — every reader reads
// `app.projects_repo`, the live field (an empty value simply never matches
// any remote, which disables the GitHub recheck). `projects_path`: FOR THE NEXT OPEN PROJECT AND THE
// NEXT LAUNCH, the open project staying open — the picker lists the folders
// under the live struct's path and gui_main's reopen resolves the chosen name
// under that same live value (main.cpp), so Open Project already
// works against the new folder, while the open project's own paths are
// absolute and untouched. The card says where the change applies, because
// nothing on screen changes at the commit. `last_project` still names a
// folder under the OLD path until the next successful open rewrites it; the
// next launch's fallback (startup_source, project_model.cpp) is load-lenient
// on a name that is gone and takes the first valid folder under the new path.
// THE ONE RECORDED EDGE: the picker's same-project no-op compares NAMES
// (open_project_commit), so a folder under the new path carrying the open
// project's own name reads as "already open" until a relaunch or a different
// project is opened first — a rename-by-hand case, accepted.
// `frame_beat` (2026-12-04): AT THE NEXT LAUNCH, no card — its arm below.
// `playback_trims` (2026-12-29): AT ONCE, no card — its arm below.
// The
// commit is the line editor's commit for the keys whose row opens it,
// a list row's tap for the keys with a value list
// (kSettingsValueListKeys, settings_editor.h), whose rows open the list and
// never the line editor, and the handle's lift for the keys with a slider
// (kSettingsSliderKeys), whose rows open nothing — ONE BODY BEHIND THE
// THREE DOORS (apply_device_setting below).
//
// THE LINE'S DOOR (the contract at the declaration): the one body decides,
// and this door does to the field what the outcome says — the refused field
// standing as it was, or the editor closed. The key is the open's, one
// of the line editor's rows (architect 2026-11-19), so the listed key's
// arm below is reached through the list's door alone.
void GuiSettingsEditor::commit_device_setting(const std::string& key,
                                              const std::string& value) {
    switch (apply_device_setting(key, value)) {
    case DeviceSettingOutcome::Refused:
        return;
    case DeviceSettingOutcome::Unchanged:
    case DeviceSettingOutcome::Applied:
        text_editor::deactivate(app.settings_editor);
        return;
    }
}

GuiSettingsEditor::DeviceSettingOutcome
GuiSettingsEditor::apply_device_setting(const std::string& key,
                                        const std::string& value) {
    // ONE COMPOSER, TWO READERS (architect 2026-08-30; the reason after the
    // tag and no key name, the field on screen — or the list's row, or the
    // slider's — already showing which key): the refusal sentence is built
    // once and read by the
    // stderr line
    // and by the card, the refused field standing as it was (the card's
    // road, the field's error line under the line editor, is the editor
    // door's: GuiInputHandler::on_ui_command).
    auto reject = [&](const char* reason) {
        const std::string refusal =
            std::string("Settings edit rejected: ") + reason;
        std::fprintf(stderr, "warptempo_gui: %s\n", refusal.c_str());
        notifications.notify(AppState::NotificationClass::Normal, refusal);
        return DeviceSettingOutcome::Refused;
    };
    auto unchanged = [&]() {
        std::fprintf(stderr,
            "warptempo_gui: Setting unchanged: %s=%s\n",
            key.c_str(), value.c_str());
        return DeviceSettingOutcome::Unchanged;
    };
    // The write is advisory in the ruling's sense: it may fail, the live value
    // stands either way, and the failure is the press's answer on a card
    // (persist_device_config).
    auto persist = [&]() -> bool { return persist_device_config(); };
    auto applied = [&]() {
        std::fprintf(stderr,
            "warptempo_gui: Setting applied: %s=%s\n",
            key.c_str(), value.c_str());
        return DeviceSettingOutcome::Applied;
    };

    // THE BEAT (architect 2026-12-04, a permanent key; the head's list in
    // device_config.h): one of four words under its one grammar owner
    // (parse_frame_beat), IN FORCE AT THE NEXT LAUNCH, which seats it before
    // the loop runs (gui_main, GuiPlatform::set_frame_beat): the live struct
    // takes it and the config is written, and nothing else acts — NO CARD,
    // no restart prompt (his ruling). The page opens its VALUE LIST (4 words,
    // kSettingsValueListKeys, each shown with its FPS), its one door
    // (recall_gui_setting_value the list's seat).
    if (key == "frame_beat") {
        const std::optional<int> beat = parse_frame_beat(value);
        if (!beat) return reject(kFrameBeatGrammarReason);
        if (*beat == app.device_config->frame_beat) return unchanged();
        app.device_config->frame_beat = *beat;
        (void)persist();
        return applied();
    }

    // THE PLAYBACK TRIMS (architect 2026-12-29, a permanent key; the head's
    // list in device_config.h): the whole list under its one grammar owner
    // (parse_playback_trims), composed by the lift with the row's output's
    // entry moved (settings_slider_commit_value), IN FORCE AT ONCE: the live
    // struct takes the list and the config is written, and the engine is
    // handed the output's value by the tick's next pass (main.cpp's
    // refresh_playback_trim, through sounding_playback_trim_tenths) — NO
    // CARD, the row's own value line being the answer; NOTHING OF THE
    // PROJECT'S SOUNDS UNDER THE SETTINGS PAGE (its open stops play,
    // architect 2026-12-30), so the value is first heard at the next play.
    // Its
    // one door is its settings row's slider at the handle's lift
    // (GuiInputHandler::settings_page_slide), under whose hold the engine's
    // gain was the handle's value already where a tick fell inside the hold
    // (a tap's Move and End can land inside one tick, and the engine then
    // first takes the value from the struct), at rest either way; a lift on
    // the value the config holds for that
    // output composes the very list it holds, the unchanged no-op, and
    // writes nothing.
    if (key == "playback_trims") {
        std::optional<PlaybackTrims> trims = parse_playback_trims(value);
        if (!trims) return reject(kPlaybackTrimsGrammarReason);
        if (*trims == app.device_config->playback_trims) return unchanged();
        app.device_config->playback_trims = std::move(*trims);
        (void)persist();
        return applied();
    }

    // THE TWO TYPED KEYS, the two of the four no arm above has answered
    // (every door hands a device key, the contract at the declaration).
    assert((key == "projects_repo" || key == "projects_path") &&
           "a device key reaches the device body");
    std::string* live    = &app.device_config->projects_path;
    bool (*grammar)(const std::string&) = &is_projects_path;
    const char* reason   = kProjectsPathGrammarReason;
    if (key == "projects_repo") {
        live = &app.device_config->projects_repo;
        grammar = &is_projects_repo;
        reason  = kProjectsRepoGrammarReason;
    }

    if (!grammar(value)) return reject(reason);
    if (value == *live) return unchanged();
    *live = value;
    // The live field every reader of the repository reads (the rationale at
    // AppState::projects_repo); the path key has no field beside the
    // struct's own.
    if (key == "projects_repo") app.projects_repo = value;
    // The persist's verdict is kept because the applies-card below is a claim
    // about the next launch, which only a written file can make true — a
    // failed write leaves the old path on disk, so the two cards together
    // would have said the persist failed and then that it survives a
    // relaunch, with the second one topmost. On failure the device-config card
    // is the whole answer.
    const bool written = persist();
    if (key == "projects_path" && written) {
        notifications.notify(AppState::NotificationClass::Normal,
                             kProjectsPathAppliesCard);
    }
    return applied();
}

bool GuiSettingsEditor::persist_device_config() {
    const auto failure = write_device_config(*app.device_config);
    if (failure) {
        std::fprintf(stderr, "warptempo_gui: %s\n",
                     failure->diagnostic.c_str());
        notifications.notify(AppState::NotificationClass::Normal,
                             failure->display);
    }
    return !failure;
}
