#include "settings_editor.h"

#include "input_handler.h"
#include "render_output_naming.h"
#include "device_config.h"
#include "settings_io.h"
#include "warp_frame_map_view.h"  // the target-view re-land's two translations
#include "target_render.h"
#include "text_editor.h"
#include "undo.h"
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
// key's through format_engine_setting_value, the device keys' through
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
// (device_config.h: no undo, no dirty, no Ctrl+S), as well as the piece's
// engine keys, which the lock protects by the ruling's own vocabulary
// (read_only_key_blocked, input_key_dispatch.cpp: read-only protects the
// authored musical content, the two marker stores and the engine settings,
// and nothing else). So the decision sits at each key's own commit arm: the
// engine-key arm in commit() refuses under the lock with the lock's own card
// and the standing field every other refusal there leaves, while
// commit_device_setting's keys and the `score_path` arm commit regardless.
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
// road through this editor; each has its own lever (the head). THE ONE LOCK
// ARM BELOW IS THE KEYS' OWN RULE: the engine-key arm's, which asks
// authoring_locked for both locks at once — the read-only bit and grid
// iterations (architect 2026-09-10) — the editable keys owing no other gate,
// none of them a chord either lock's keyboard gate refuses.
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

// THE ONE KEY OUTSIDE BOTH THE DEVICE BODY AND THE ENGINE ARM (the head's
// item 2): `score_path`, through its own grammar owner and its own
// chokepoint — no parallel state writer, no grammar spelled twice. A
// refusal is the refused field AND A CARD with the owner's reason
// (2026-08-30: one composed sentence, the stderr line and the card its two
// readers). It touches no undo history or dirty state (the score folder is
// the score viewer's file's); a same-value commit no-op-deactivates like
// the engine no-op gate. Playback is already
// stopped (the editor is modal), so the appliers need no playback
// special-casing. Returns false for any other key, so the caller goes on to
// the engine arm.
bool GuiSettingsEditor::commit_gui_setting(const std::string& key,
                                           const std::string& value) {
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
    if (key == "score_path") {
        const auto sv = validate_score_viewer_value(key, value);
        assert(sv && "score_path is the score viewer file's key");
        if (!*sv) {
            reject(sv->error());
            return true;
        }
        const GuiScoreViewerValue& v = **sv;
        // THE FOLDER: the commit READS IT, the load's own road
        // (score_pages.h's three outcomes), so a typed path is the score on
        // screen at the commit — the SCORE key live or grey by the next publish. A
        // MALFORMED pages.txt refuses here with the reader's own reason, the
        // editor's immediate courtesy (the load would take it as no score
        // and one stderr line); an ABSENT folder commits, the key grey and a
        // card saying where nothing was found (the folder may arrive by the
        // sync script later). The empty value is no score.
        if (v.text == app.score_path) { unchanged(); return true; }
        if (v.text.empty()) {
            app.score.reset();
            app.score_path.clear();
            score_folder_changed(app);
            write_score_viewer_file(app);
            applied(); return true;
        }
        const std::filesystem::path folder = score_folder_of(
            score_viewer_project_folder(app), v.text);
        auto score = read_score_folder(folder);
        if (!score) {
            reject("invalid score in '" +
                   shown_project_path(folder / "pages.txt") + "': " +
                   score.error());
            return true;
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
        applied(); return true;
    }

    return false;
}

void GuiSettingsEditor::commit() {
    if (!text_editor::is_active(app.settings_editor)) return;

    // THE ASSIGNMENT IS COMPOSED, NEVER PARSED (architect 2026-11-19:
    // "One, agree."): the key is the open's (page_key_, an editable
    // row's), the value the entry's whole text with its surrounding
    // whitespace trimmed (trim_ws, the interactive latitude; the FILE
    // boundary trims nothing). Nothing is split, so a value holding `=` or
    // spaces — a url with a `?v=` query, a notes line — commits intact, and
    // nothing typed can name another key.
    const std::string& key   = page_key_;
    const std::string  value = trim_ws(app.settings_editor.pending);

    // 1. The device keys — one body, ahead of the
    //    routers (the head's item 1; the body's own comment carries the
    //    rest).
    if (commit_device_setting(key, value)) return;

    // 2. `score_path` (the head's item 2): fully handled
    //    inside, applied and closed or refused with a card; false for the
    //    piece's engine keys, which go on to the engine arm.
    if (commit_gui_setting(key, value)) return;

    // 3. The engine-key write (the head's item 3): the piece's four editable
    // keys, every other editable row's key having been taken above, so the
    // key is a canonical engine key by construction. The value is validated
    // through the same helper the file-load deserializer uses;
    // capture-before-mutate so the snapshot on the undo stack reflects the
    // pre-edit settings.
    assert(is_canonical_engine_key(key) &&
           "an editable row's key that no arm above takes is an engine key");

    // The lock, and this is the whole of it for this surface (architect
    // 2026-09-04, moving the decision off GuiSettingsEditor::open — the
    // account is there). An engine key IS the piece: read-only protects the
    // authored musical content, the two marker stores and the engine settings
    // (read_only_key_blocked, input_key_dispatch.cpp), so the four editable
    // engine keys (`title`, `notes`, `url`, `cover`) refuse here while the
    // device keys and `score_path` above commit on a locked tab.
    // It sits ahead of the value validator because the lock outranks the
    // grammar: a locked tab refuses the key whatever the value would have
    // been. The refused field plus card, the shape every refusal on this
    // surface wears.
    //
    // IT IS BOTH LOCKS (2026-09-10; authoring_locked, app_state.h): an
    // engine key is a map input and its commit pushes a settings undo entry,
    // so grid iterations refuses it exactly as the read-only bit does, and the
    // SAME division holds — the keys above still commit under a lit lamp,
    // because the lock governs the KEYS and not the surface.
    // The sentence forks at the one composer (authoring_lock_card,
    // notifications.h) because this site knows its act and needs no chord in
    // it. (The editor opens under either lock — bare `;` and the SETUP
    // key open the settings page, which both locks admit, and a row opens
    // the editor (2026-10-28) — so this arm is where a locked tab's engine
    // key refuses, the open's account.)
    if (authoring_locked(app)) {
        const char* card = authoring_lock_card(app);
        std::fprintf(stderr, "warptempo_gui: %s\n", card);
        notifications.notify(AppState::NotificationClass::Normal, card);
        return;
    }

    EngineSettings candidate = app.engine_settings;
    std::string reason;
    if (!validate_engine_setting(key, value, candidate, reason)) {
        const std::string refusal =
            "Settings edit rejected: key '" + key + "' has invalid value '" +
            value + "': " + reason;
        std::fprintf(stderr, "warptempo_gui: %s\n", refusal.c_str());
        notifications.notify(AppState::NotificationClass::Normal, refusal);
        return;
    }

    // Source-clobber guard. An edit that makes the title-named render output
    // resolve to the source file itself would overwrite the source on the next
    // render, and the shared predicate composes and checks that path. What is
    // reachable, the deliverable landing one folder down, in the
    // project's `render/`, is stated at the predicate itself
    // (render_output_source_collision, render_output_naming.h): not a
    // spelling, but a `render/` or a `render/<title>.wav` that is linked onto
    // the source. Refused here so the colliding value never reaches
    // app.engine_settings.
    if (render_output_source_collision(candidate, app.source_audio_path)) {
        // The path names its BASENAME on the card, SINGLE-QUOTED as every
        // name is (notifications.h's card rules), and the stderr line names the
        // same.
        // ONE CLAUSE AND NO INSTRUCTION AFTER IT (2026-09-01): the reason IS
        // the message, the grid-iterations cap card's own rule.
        const std::string refusal =
            "Settings edit rejected: this would make the render output "
            "overwrite the source file '" +
            std::filesystem::path(app.source_audio_path).filename().string() +
            "'";
        std::fprintf(stderr, "warptempo_gui: %s\n", refusal.c_str());
        notifications.notify(AppState::NotificationClass::Normal, refusal);
        return;
    }

    // No-op gate. An undo entry represents a state change, not a gesture, so
    // committing the value already in effect deactivates the editor and
    // touches no history, dirty state, view, or render. The key has passed
    // is_canonical_engine_key, so both serializations are engaged; comparing
    // canonical serialized bytes makes every accepted spelling of the current
    // value a no-op (for example a scale written with extra trailing zeros).
    std::optional<std::string> cur_serialized =
        format_engine_setting_value(app.engine_settings, key);
    std::optional<std::string> new_serialized =
        format_engine_setting_value(candidate, key);
    if (cur_serialized == new_serialized) {
        std::fprintf(stderr,
            "warptempo_gui: Setting unchanged: %s=%s\n",
            key.c_str(), cur_serialized->c_str());
        text_editor::deactivate(app.settings_editor);
        return;
    }

    // THE PLAYHEAD'S OWN MUSICAL INSTANT, in SOURCE frames and read while the
    // OLD map still stands — the subject of this commit's target-view re-land
    // below, and the delete's own two lines in the warp family's shape (the
    // contract at the head of warpmarkers_ops.cpp). The engine scale is a
    // warp-map input, so a commit that moves it re-warps the target domain
    // under a resting cursor; like the delete, this act leaves NO FOCUS to
    // follow (the selection clears below), so the cursor's own instant is what
    // has to survive the rewrite. active_domain_to_source_frame is the
    // product's one inverse for a bare frame — the identity in source view,
    // the memoized target map's inverse in target view — so this costs two
    // compares off home and is read unconditionally.
    const int64_t playhead_source_frame =
        active_domain_to_source_frame(app, audio, app.playhead_cursor_sample);

    SettingsSnapshot pre = capture_current_settings(app);
    app.engine_settings = std::move(candidate);
    undo.push_settings_undo(std::move(pre));

    std::fprintf(stderr,
        "warptempo_gui: Setting applied: %s=%s\n",
        key.c_str(), value.c_str());

    text_editor::deactivate(app.settings_editor);
    // (The region is the trim, whose source-domain bounds the re-warp below
    // leaves untouched — the scrim goes on showing it in the new
    // domain, with nothing stale to put away.)
    // THE SELECTION GOES (architect 2026-07-29): an engine
    // commit rebuilds the map under every marker INDEX and IMAGE at once, so no
    // marker keeps the identity a focus named — the same
    // "ready to move on" act the trim setters make when a sweep deselects.
    // This is the SYMMETRIC half of a pair: the settings-only ('S') undo/redo
    // restore clears the selection at its own restore (undo.cpp), and GUI-kind
    // keys are
    // history-less, so no other settings entry kind exists to cover. Together they
    // leave no selection standing across a settings change, so no collapse
    // protocol is needed. It touches no trim: a
    // selection mutator writes no trim state at all.
    selection.clear_selection();
    // Full-area damage for the teardown, and it is the site's own: clear_selection
    // damages what its flag rebuild changed alone (the flags, the line's
    // stem, the lead-in band), and an already-empty selection
    // raises nothing there, while this commit rebuilds the map under the whole
    // plate either way (the kick below). A settings commit is a rare, discrete
    // command, so it takes the standing "rare command, full damage" answer.
    viewport.invalidate_waveform_area();
    // The engine scale is a warp-map input (build_warp_frame_map's slope
    // product), so an engine commit that moved it re-warps the target-view
    // plate. This is one of the target-view re-warp sites (the full inventory
    // lives at Viewport::kick_waveform_sync; warp placement edits author in source
    // view only under the home-view binding), so re-warp synchronously in target
    // view so displayed == live at this command boundary. A non-scale engine key (provenance) leaves the plate
    // unchanged, so the sync is a redundant bounded rebuild there — acceptable,
    // matching the unconditional trigger beside it.
    // AND THE PLAYHEAD RE-LANDS ON ITS OWN INSTANT (architect 2026-09-02):
    // with the selection cleared above there is no focus whose image could be
    // the subject, so the subject is the PLAYHEAD'S OWN MUSICAL INSTANT,
    // captured in source frames before the rewrite — the DELETE's answer
    // (warpmarkers_ops.cpp), which clears the selection too — because a whole-
    // map rewrite is exactly the delete's class: keeping the cursor's NUMBER
    // across it would move the cursor in the music, which is what the family's
    // re-land exists to prevent, and would leave an edit-then-undo landing the
    // cursor where neither the edit nor the undo put it. THROUGH THE RESEAT, never a
    // movement owner: an image moving out from under a resting cursor is a
    // TRANSLATION, not a movement in the music (the rule at
    // Viewport::move_playhead_to, viewport.cpp). Source view needs nothing —
    // the identity domain, where the inverse above and this forward map are
    // both identity and the write is the value the cursor already holds.
    if (app.active_audio_view == 'T') {
        viewport.kick_waveform_sync();
        viewport.reseat_playhead_to(
            source_frame_to_active_domain(app, audio, playhead_source_frame));
    }
    // The trigger is unconditional by ruling — rationale recorded at
    // GuiTargetRender::trigger. Under the full-recipe key every engine-settings
    // commit moves the fingerprint, provenance (title/bpm/notes/url/cover)
    // included, so the target-view re-preview renders fresh rather than reusing
    // the prior buffer. Playback is not at stake at this site: the editor is
    // modal and its open already stopped playback.
    target_render.trigger();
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
// `waveform_height` (2026-12-08), `palette` and `frame_beat` (2026-12-04):
// AT THE NEXT LAUNCH, no card — their arms below.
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

    // THE WAVEFORM'S HEIGHT (architect 2026-12-08; the head's list in
    // device_config.h): a whole number of dp, 0 filling, under its one
    // grammar owner (parse_waveform_height), IN FORCE AT THE NEXT LAUNCH,
    // which reads it before the main page's first layout
    // (MainActivity.onCreate's nativeCanvasHeight): the live struct takes it
    // and the config is written, and nothing else acts — no card, no live
    // resize, the palette's posture. Its row opens THE LINE EDITOR (no value
    // list: the domain is no short list), this body the line's door's.
    if (key == "waveform_height") {
        const std::optional<int> dp = parse_waveform_height(value);
        if (!dp) return reject(kWaveformHeightGrammarReason);
        if (*dp == app.device_config->waveform_height_dp) return unchanged();
        app.device_config->waveform_height_dp = *dp;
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
