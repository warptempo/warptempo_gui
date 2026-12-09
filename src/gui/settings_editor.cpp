#include "settings_editor.h"

#include "input_handler.h"
#include "device_config.h"
#include "settings_io.h"
#include "text_editor.h"
#include "score_pages.h"     // the score_path commit's read
#include "score_viewer.h"      // score_folder_changed
#include "score_viewer_file.h" // the score's five keys: grammar, recall, write-through


#include <cassert>
#include <cctype>
#include <cstdio>
#include <filesystem>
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
// recall_gui_setting_value, `score_path` through recall_score_viewer_value),
// or nothing for a key none of them writes. Its one reader is
// GuiSettingsEditor::setting_value, which asserts the answer: the page's
// rows and its disabled `scale` / `bpm` (setting_line), the value list's
// seat and the open's prefill.
std::optional<std::string> recall_setting_value(const AppState& app,
                                                const std::string& key) {
    std::optional<std::string> cur =
        format_engine_setting_value(app.engine_settings, key);
    if (!cur) cur = recall_gui_setting_value(app, key);
    if (!cur) cur = recall_score_viewer_value(app, key);
    return cur;
}

} // namespace

// The one opener, and it carries no read-only decision at all: the lock
// governs the keys, not the surface (architect 2026-09-04).
//
// The editor authors the per-device keys, which belong to no piece
// (device_config.h: no undo, no dirty, no Ctrl+S), and the score's folder,
// the score viewer's file's — none of them what the lock protects by the
// ruling's own vocabulary (read_only_key_blocked, input_key_dispatch.cpp:
// read-only protects the authored musical content, the two marker stores
// and the engine settings, and nothing else). So no commit arm here asks a
// lock: commit_device_setting's keys and the `score_path` arm commit on a
// locked tab, and since the piece's four typed engine keys left (architect
// 2026-12-09) no key this editor writes is one a lock refuses.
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
           "the line editor opens on an editable row's key");
    page_key_ = key;
    // THE MODAL PLAYBACK STOP IS THE OPENER'S, past the return above — the
    // `h` view's own load raise takes the same shape ("playback halts only
    // when the modal actually opens, so a refused open leaves a listening
    // session undisturbed"): a caller-side stop would make a refused open
    // kill a live audition and open nothing.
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

// THE VALUE LISTS' ROWS (the domains at the declaration). Each arm is
// its key's own domain owner read whole — the grow's quarters, the
// palette's words, the beat's words — with every value in the writer's spelling, so
// the row the tap commits is a value the key's grammar takes byte for byte
// and the live value's row is found by a byte compare. A
// row's text carries NO UNIT (architect 2026-10-28 night: "the units are not
// present in the setup main page, so let's remove it from the lists.
// consistent with linux unitless values (ffmpeg, etc)"): it is the value as
// the page's own row shows it, `1.25`, or a word's name, `System`
// (settings_value_name, settings_editor.h), the unit living in the key's
// name and its grammar alone.
std::vector<std::string> GuiSettingsEditor::value_choices(
        const std::string& key) const {
    std::vector<std::string> out;
    if (key == "waveform_grow") {
        for (int n = kWaveformGrowMinQuarters; n <= kWaveformGrowMaxQuarters; ++n)
            out.push_back(format_waveform_grow(n));
    } else if (key == "palette") {
        for (const char* word : kPaletteWords) out.push_back(word);
    } else if (key == "frame_beat") {
        for (const FrameBeatWord& w : kFrameBeatWords) out.push_back(w.word);
    } else {
        assert(false && "a key with no value list");
    }
    return out;
}

void GuiSettingsEditor::exit_no_commit() {
    if (!text_editor::is_active(app.settings_editor)) return;
    text_editor::deactivate(app.settings_editor);
}

// THE ONE KEY OUTSIDE THE DEVICE BODY (the head's item 2): `score_path`,
// through its own grammar owner and its own
// chokepoint — no parallel state writer, no grammar spelled twice. A
// refusal is the refused field AND A CARD with the owner's reason
// (2026-08-30: one composed sentence, the stderr line and the card its two
// readers). It touches no undo history or dirty state (the score folder is
// the score viewer's file's); a same-value commit is the unchanged no-op,
// the editor closed and nothing written. Playback is already
// stopped (the editor is modal), so the appliers need no playback
// special-casing.
void GuiSettingsEditor::commit_gui_setting(const std::string& key,
                                           const std::string& value) {
    assert(key == "score_path" &&
           "every editable row's key the device body leaves is score_path");
    // ONE COMPOSER, TWO READERS (architect 2026-08-30): the refusal sentence
    // is built once and read by the stderr line and by the card, the refused
    // field standing as it was; the card stands on the field's own error line
    // (the editor door's road, GuiInputHandler::on_ui_command; architect
    // 2026-12-01).
    auto reject = [&](const std::string& reason) {
        const std::string refusal = "Settings edit rejected: " + reason;
        std::fprintf(stderr, "warptempo_gui: %s\n", refusal.c_str());
        notifications.notify(AppState::NotificationClass::Normal, refusal);
    };
    auto applied = [&]() {
        std::fprintf(stderr,
            "warptempo_gui: Setting applied: %s=%s\n",
            key.c_str(), value.c_str());
        text_editor::deactivate(app.settings_editor);
    };
    auto unchanged = [&]() {
        std::fprintf(stderr,
            "warptempo_gui: Setting unchanged: %s=%s\n",
            key.c_str(), value.c_str());
        text_editor::deactivate(app.settings_editor);
    };

    // THE SCORE'S FOLDER (architect 2026-10-26 night), the one key of the
    // score viewer's own file this editor writes (the range and the
    // positions are the viewer's own, its START / END and its pages):
    // its grammar owner is that file's (validate_score_viewer_value,
    // score_viewer_file.h), and a committed change WRITES THAT FILE THROUGH
    // at once (the device keys' road, never the save's).
    const auto sv = validate_score_viewer_value(key, value);
    assert(sv && "score_path is the score viewer file's key");
    if (!*sv) {
        reject(sv->error());
        return;
    }
    const GuiScoreViewerValue& v = **sv;
    // THE FOLDER: the commit READS IT, the load's own road
    // (score_pages.h's three outcomes), so a typed path is the score on
    // screen at the commit — the SCORE key live or grey by the next publish. A
    // MALFORMED pages.txt refuses here with the reader's own reason, the
    // editor's immediate courtesy (the load would take it as no score
    // and one stderr line); an ABSENT folder commits, the key grey and a
    // card saying where nothing was found (the folder may arrive later, by
    // a score zip's drop or the setup script). The empty value is no score.
    if (v.text == app.score_path) { unchanged(); return; }
    if (v.text.empty()) {
        app.score.reset();
        app.score_path.clear();
        score_folder_changed(app);
        write_score_viewer_file(app);
        applied(); return;
    }
    const std::filesystem::path folder = score_folder_of(
        score_viewer_project_folder(app), v.text);
    auto score = read_score_folder(folder);
    if (!score) {
        reject("invalid score in '" +
               shown_project_path(folder / "pages.txt") + "': " +
               score.error());
        return;
    }
    app.score_path = v.text;
    write_score_viewer_file(app);
    if (score->pages) {
        app.score = std::move(score->pages);
    } else {
        app.score.reset();
        std::fprintf(stderr, "warptempo_gui: %s; no score\n",
                     score->advisory.c_str());
        notifications.notify(AppState::NotificationClass::Normal,
                             "No score at '" +
                                 shown_project_path(folder) + "'");
    }
    // The soundtrack follows the folder
    // (score_folder_changed: the old load joined, the new one
    // started on its worker).
    score_folder_changed(app);
    applied();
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

    // 1. The device keys — one body, ahead of the
    //    routers (the head's item 1; the body's own comment carries the
    //    rest).
    if (commit_device_setting(key, value)) return;

    // 2. `score_path` (the head's item 2), every other editable row's key:
    //    fully handled inside, applied and closed or refused with a card.
    commit_gui_setting(key, value);
}

// THE DEVICE KEYS' COMMIT (the head's item 1). projects_repo and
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
// `waveform_grow` (2026-10-31): AT ONCE, live, no card — its arm below.
// `palette` and `frame_beat` (2026-12-04): AT THE NEXT LAUNCH, no card —
// their arms below.
// The
// commit is the line editor's commit for the keys whose row opens it,
// and a list row's tap for the keys with a value list
// (kSettingsValueListKeys, settings_editor.h), whose rows open the list and
// never the line editor — ONE BODY BEHIND BOTH DOORS (apply_device_setting
// below).
//
// THE LINE'S DOOR (the contract at the declaration): the one body decides,
// and this door does to the field what the outcome says — the refused field
// standing as it was, or the editor closed. The key is the open's, one
// of the line editor's rows (architect 2026-11-19), so the listed key's
// arm below is reached through the list's door alone.
bool GuiSettingsEditor::commit_device_setting(const std::string& key,
                                              const std::string& value) {
    switch (apply_device_setting(key, value)) {
    case DeviceSettingOutcome::NotDeviceKey:
        return false;
    case DeviceSettingOutcome::Refused:
        return true;
    case DeviceSettingOutcome::Unchanged:
    case DeviceSettingOutcome::Applied:
        text_editor::deactivate(app.settings_editor);
        return true;
    }
    return true;
}

GuiSettingsEditor::DeviceSettingOutcome
GuiSettingsEditor::apply_device_setting(const std::string& key,
                                        const std::string& value) {
    // ONE COMPOSER, TWO READERS — commit_gui_setting's own shape, its
    // `score_path` arm's sentence exactly (the reason after the tag and no key
    // name, the field on screen — or the list's row — already showing which
    // key): the refusal sentence is built once and read by the stderr line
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

    // THE WAVEFORM PLATE'S GROW (architect 2026-10-31, a permanent key;
    // render.h's `waveform_grow` seat): a multiple of 0.25 device px under its
    // one grammar owner (parse_waveform_grow, device_config.h), APPLIED LIVE AT
    // THE COMMIT — the live struct, then the one live act
    // (GuiInputHandler::apply_waveform_grow: the renderer's seat and the window
    // repainted, no plate re-render — the grow is the GL canvas's alone) — and
    // persisted, so NO CARD: the waveform is the answer. The page opens its
    // VALUE LIST (9 values, kSettingsValueListKeys), its one door
    // (recall_gui_setting_value the list's seat).
    if (key == "waveform_grow") {
        const std::optional<int> quarters = parse_waveform_grow(value);
        if (!quarters) return reject(kWaveformGrowGrammarReason);
        if (*quarters == app.device_config->waveform_grow_quarters)
            return unchanged();
        app.device_config->waveform_grow_quarters = *quarters;
        input->apply_waveform_grow(*quarters);
        (void)persist();
        return applied();
    }

    // THE PALETTE (architect 2026-12-04, a permanent key; the head's list in
    // device_config.h): one of two words under its one grammar owner
    // (parse_palette), IN FORCE AT THE NEXT LAUNCH, which reads it before the
    // activity's theme is final (MainActivity.onCreate's nativePalette): the
    // live struct takes it and the config is written, and nothing else acts
    // — NO CARD, no restart prompt, no live re-theming (his ruling). The page
    // opens its VALUE LIST (2 words, kSettingsValueListKeys), its one door
    // (recall_gui_setting_value the list's seat).
    if (key == "palette") {
        const std::optional<DevicePalette> palette = parse_palette(value);
        if (!palette) return reject(kPaletteGrammarReason);
        if (*palette == app.device_config->palette) return unchanged();
        app.device_config->palette = *palette;
        (void)persist();
        return applied();
    }

    // THE BEAT (architect 2026-12-04, a permanent key; the head's list in
    // device_config.h): one of two words under its one grammar owner
    // (parse_frame_beat), IN FORCE AT THE NEXT LAUNCH, which seats it before
    // the loop runs (gui_main, GuiPlatform::set_frame_beat): the live struct
    // takes it and the config is written, and nothing else acts — no card,
    // the palette's posture. The page opens its VALUE LIST (2 words,
    // kSettingsValueListKeys, shown as frames a second), its one door
    // (recall_gui_setting_value the list's seat).
    if (key == "frame_beat") {
        const std::optional<int> beat = parse_frame_beat(value);
        if (!beat) return reject(kFrameBeatGrammarReason);
        if (*beat == app.device_config->frame_beat) return unchanged();
        app.device_config->frame_beat = *beat;
        (void)persist();
        return applied();
    }

    std::string* live    = nullptr;
    bool (*grammar)(const std::string&) = nullptr;
    const char* reason   = nullptr;
    if (key == "projects_repo") {
        live = &app.device_config->projects_repo;
        grammar = &is_projects_repo;
        reason  = kProjectsRepoGrammarReason;
    } else if (key == "projects_path") {
        live = &app.device_config->projects_path;
        grammar = &is_projects_path;
        reason  = kProjectsPathGrammarReason;
    } else {
        return DeviceSettingOutcome::NotDeviceKey;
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
