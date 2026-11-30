#include "save_ops.h"

#include "failure.h"
#include "history_diff.h"
#include "phaseresetmarkers.h"
#include "settings_io.h"
#include "warpmarkers.h"

#include <clocale>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

namespace {

// THE SAVE'S OWN FAILURE, one composer for the three write arms (architect
// 2026-09-02; the two-clause shape the same day): a deliberate Ctrl+S that
// could not write is answered with words rather than with a Save button
// that simply stays lit, which is what the strictness ruling asks of every refusal
// that has a reason (notifications.h). BOTH CLAUSES ARE COMPOSED HERE
// (GuiFailure, failure.h): the DIAGNOSTIC is the arm's own stderr line, the
// tag it always printed and the FULL path after it, and the DISPLAY is ONE
// CLAUSE naming the file THE BASENAME RULE'S WAY — the bare filename, not the
// folder-and-file form the loaders' composer produces (shown_project_path,
// device_config.h), because these three paths are the OPEN project's own
// sidecars: the folder is the one the window title already names, so the file
// alone identifies which of the three writes fell over. `report` below is the
// one place either clause reaches its surface.
GuiFailure save_write_failure(const char* stderr_tag, const std::string& path) {
    GuiFailure f;
    f.diagnostic = std::string(stderr_tag) + ": " + path;
    f.display    = "Save failed: could not write '" +
                   std::filesystem::path(path).filename().string() + "'";
    return f;
}

void report(GuiNotifications& notifications, const GuiFailure& f) {
    std::fprintf(stderr, "warptempo_gui: %s\n", f.diagnostic.c_str());
    notifications.notify(AppState::NotificationClass::Normal, f.display);
}

}  // namespace

bool GuiSaveOps::save() {
    // NO SAVE WHILE A CHECKPOINT IS PUBLISHING (architect 2026-08-08). The
    // checkpoint worker writes the three sidecars into projects/<id>/ on its own
    // thread, and that folder is the one the loaded SOURCE sits in — the only
    // shape a checkpointable piece has (2026-08-09), the source's folder BEING
    // the project directory — so those are EXACTLY the three paths this function writes,
    // through the same fixed `<path>.tmp` temp name. Two writers on one
    // temp name is a torn temp or a rename of captured-older bytes over a newer
    // save, so the window is closed by refusing the save rather than by naming
    // the temp files per-writer: with saves refused for the act's duration there
    // is no concurrent writer of those three paths at all (a second checkpoint
    // act is already refused, single-in-flight).
    //
    // ONE TERM, EVERY CALLER: the Ctrl+S dispatch, the editors' own Ctrl+S
    // admission (route_modal_editor_key), the picker's router's Ctrl+S and
    // the close prompt's Save answer all funnel through
    // here, so the lockout needs no second spelling.
    //
    // THE CLOSE PROMPT'S Save answer IS REACHABLE HERE, and it answers with the arm
    // it already has: the act saves before it dispatches, so the session is
    // CLEAN at that moment and only an edit made DURING the publish can raise
    // that prompt at all — and then the refusal below takes the prompt's
    // existing "Retry the failed save?" / Retry rung, where one retry a moment
    // later
    // succeeds (the bit falls when the worker reports; quit's own join, which
    // blocks on the act, happens after the prompt is answered rather than
    // before it). Accepted as it stands: the window is seconds wide, the state
    // is never lost, and Discard still quits — a second failure vocabulary for
    // "busy, try again" would be a new surface for a self-correcting wait.
    //
    // THE ACT'S OWN PRELUDE SAVE IS EXEMPT BY ORDERING, not by a flag:
    // run_history_commit calls this BEFORE it sets the bit (input_key_dispatch.
    // cpp — save, capture, close, dispatch, in that order), so the save that is
    // part of the act runs while nothing is in flight.
    //
    // A CARD, raised here for every caller (architect 2026-09-24: "cards
    // being preferred over no-ops on a face that falsely advertises an
    // action"). The Save button's grey on this same bit is not the message:
    // it is not what a reader sees on every road the key reaches — under the
    // render player, whose router passes Ctrl+S through, the roster is greyed
    // by the overlay and says nothing about the checkpoint, and under the
    // picker likewise; no router cards the bit itself, every one defers to
    // this arm. The close prompt's Save answer
    // inherits it as it inherits the write arms' cards: the refusal takes the
    // prompt's "Retry the failed save?" rung and the card is its reason. The
    // commit act's prelude save never meets it (ordering, above), and the
    // publish chord cards the same sentence at run_publish_chord.
    // Input routing, judging no data.
    if (app.history_checkpoint_in_flight) {
        notifications.notify(AppState::NotificationClass::Normal,
                             kCheckpointPublishing);
        return false;
    }

    // Startup's locale_check.h tripwire covers launch; this catches a
    // dynamically loaded module changing numeric locale mid-session so refusal
    // preserves authored sidecars instead of writing corrupted numbers.
    const char* lc = std::setlocale(LC_NUMERIC, nullptr);
    if (!lc || std::strcmp(lc, "C") != 0) {
        // A CARD TOO (architect 2026-09-02): the press is deliberate and
        // nothing else on screen would answer it — Save simply stays
        // lit. The two clauses of the one failure: the stderr line keeps
        // the offending locale, the card is the one clause, the locale
        // itself being no help to the user reading it.
        GuiFailure f;
        f.diagnostic = std::string("Numeric locale is '") +
                       (lc ? lc : "(null)") +
                       "', not 'C'; refusing to save (sidecar numbers would "
                       "be written corrupted)";
        f.display    = "Save refused: the numeric locale is not C";
        report(notifications, f);
        return false;
    }

    // THE BELT WITH NO PRODUCER stays silent, a breach check with no error
    // arm to speak through (an arm exists iff a producer does): a loaded
    // project always has this path, and a save is unreachable before the load.
    if (app.warpmarkers_path.empty()) return false;
    // Capture the active tab's current values before any writes — both
    // the .warpmarkers and .settings paths see a consistent snapshot.
    active_views.refresh_active_tab_view_from_app();

    // The three sidecars publish sequentially, each individually atomic
    // (tmp + fsync + rename). This is deliberately NOT a cross-file
    // transaction: if a later write fails (disk full, an I/O error) after an
    // earlier one has renamed, disk holds a mixed-generation set until the
    // next save. Accepted — the non-adversarial single user reaches this only
    // on a real disk/IO fault, which is non-silent (the failing write prints
    // its path on stderr AND cards its basename, and `dirty` survives below,
    // so the unsaved-work prompt offers retry). A true fix would need one
    // combined project file, a frozen-parser change out of scope for this tool.
    // The write arms are advisory in class: each composes its own GuiFailure
    // and cards it, the session and its dirty flag standing.
    const bool ok = app.warpmarkers.save(app.warpmarkers_path);
    if (!ok) {
        report(notifications,
               save_write_failure("Warp markers save failed",
                                  app.warpmarkers_path));
        return false;
    }

    // .phaseresetmarkers is the companion authoring sidecar to .warpmarkers.
    // Empty phase-reset lists serialize as empty files, keeping Ctrl+S
    // symmetric and preventing stale on-disk resets without making absence
    // carry meaning.
    if (!app.phaseresetmarkers_path.empty()) {
        if (!app.phaseresetmarkers.save(app.phaseresetmarkers_path)) {
            report(notifications,
                   save_write_failure("Phase reset markers save failed",
                                      app.phaseresetmarkers_path));
            return false;
        }
    }

    // .settings carries settings/state that Ctrl+S persists, so a failed
    // write fails the save: dirty must survive so the unsaved-work question
    // can offer retry instead of silently baselining in-memory-only state.
    if (!app.settings_path.empty()) {
        const NonEngineSettingsSnapshot gui{
            app.tab_a, app.tab_b,
            app.active_audio_view,
            app.active_markers_view,
            app.active_tab_view};
        if (!write_settings_file(app.settings_path, gui,
                                 app.engine_settings)) {
            report(notifications,
                   save_write_failure("Settings save failed",
                                      app.settings_path));
            return false;
        }
    }

    // Save rebinds the saved reference to the current timeline position
    // without touching either stack — undo still reverts the last op — AND
    // ENDS THE UNDO TAP WINDOW (Undo::note_saved, the one tail, 2026-09-02):
    // the reference move and the coalescing stamp's clear are one act at the
    // undo owner, so a nudge tap after this save opens its own entry instead
    // of merging into the entry the reference now rests on and reading clean
    // over a store that differs from the file.
    //
    // THE SETTINGS FILE'S BASELINE moves onto what was just written
    // (AppState::saved_settings_text), so Save's face reads no change past
    // this save, AND THE MARKERS' WITH IT (take_saved_markers_baseline), so
    // Save's dot goes out.
    //
    // NO DAMAGE REQUEST HERE: the save's displays are Save's grey and its
    // dot (plain_save_actionable, save_badge_shown), which the roster's
    // per-tick face comparator repaints and the snapshot republishes when
    // note_saved's recompute_dirty drops the flag and the baselines move
    // (main.cpp).
    app.saved_settings_text = live_settings_text(app);
    take_saved_markers_baseline(app);
    undo.note_saved();
    return true;
}

void GuiSaveOps::save_from_key() {
    // Nothing to save: silent, the header's precedent (save_ops.h).
    if (!plain_save_actionable(app)) return;
    save();
}

std::string live_settings_text(const AppState& app) {
    return format_history_settings_text(*capture_history_gui_side(app),
                                        app.engine_settings);
}

namespace {

// THE SETTINGS TEXT'S MEMO (2026-11-30: Save's liveness costs nothing at
// rest): the answer kept with every input live_settings_text reads — both
// tabs' bands, the active tab's live camera, playhead and trim (the save's
// pre-write stash, capture_history_gui_side), the three views, the engine
// keys — and the baseline it was compared against. A tick whose inputs all
// equal the kept ones answers the kept answer and formats nothing; any input
// that moved formats the text once and keeps the new answer. The key is the
// inputs themselves, so no reader has to say what it changed.
struct SettingsTextSeen {
    bool           valid    = false;
    ViewState      tab_a;
    ViewState      tab_b;
    int64_t        viewport_start_sample  = 0;
    double         zoom_level             = 0.0;
    int64_t        playhead_cursor_sample = 0;
    TrimState      trim;
    char           active_audio_view   = 'S';
    char           active_markers_view = 'W';
    char           active_tab_view     = 'A';
    EngineSettings engine;
    std::string    baseline;
    bool           unsaved  = false;
};
SettingsTextSeen g_settings_seen;

// EngineSettings is the frozen parser's and carries no comparison: its six
// keys, member for member.
bool same_engine_settings(const EngineSettings& x, const EngineSettings& y) {
    return x.title == y.title && x.scale == y.scale && x.bpm == y.bpm &&
           x.notes == y.notes && x.url == y.url && x.cover == y.cover;
}

// SAVE'S DOT'S MEMO (save_badge_shown): the answer kept with the two
// stores' generations and the baseline's serial, which every take of the
// baseline moves (take_saved_markers_baseline), so a generation repeated by
// the next project's fresh stores never meets an answer kept for another
// baseline.
struct SaveBadgeSeen {
    bool               valid            = false;
    unsigned long long baseline_serial  = 0;
    long long          warp_generation  = 0;
    long long          phase_generation = 0;
    bool               shown            = false;
};
SaveBadgeSeen      g_save_badge;
unsigned long long g_markers_baseline_serial = 0;

} // namespace

bool settings_text_unsaved(const AppState& a) {
    if (a.warpmarkers_path.empty()) return false;
    SettingsTextSeen& seen = g_settings_seen;
    if (seen.valid && seen.tab_a == a.tab_a && seen.tab_b == a.tab_b &&
        seen.viewport_start_sample == a.viewport_start_sample &&
        seen.zoom_level == a.zoom_level &&
        seen.playhead_cursor_sample == a.playhead_cursor_sample &&
        seen.trim == a.trim &&
        seen.active_audio_view == a.active_audio_view &&
        seen.active_markers_view == a.active_markers_view &&
        seen.active_tab_view == a.active_tab_view &&
        same_engine_settings(seen.engine, a.engine_settings) &&
        seen.baseline == a.saved_settings_text)
        return seen.unsaved;
    seen.valid                  = true;
    seen.tab_a                  = a.tab_a;
    seen.tab_b                  = a.tab_b;
    seen.viewport_start_sample  = a.viewport_start_sample;
    seen.zoom_level             = a.zoom_level;
    seen.playhead_cursor_sample = a.playhead_cursor_sample;
    seen.trim                   = a.trim;
    seen.active_audio_view      = a.active_audio_view;
    seen.active_markers_view    = a.active_markers_view;
    seen.active_tab_view        = a.active_tab_view;
    seen.engine                 = a.engine_settings;
    seen.baseline               = a.saved_settings_text;
    seen.unsaved = live_settings_text(a) != a.saved_settings_text;
    return seen.unsaved;
}

void take_saved_markers_baseline(AppState& app) {
    app.saved_warpmarkers_text =
        format_warpmarkers_text(app.warpmarkers.markers());
    app.saved_phaseresetmarkers_text =
        format_phaseresetmarkers_text(app.phaseresetmarkers.markers());
    ++g_markers_baseline_serial;
}

bool save_badge_shown(const AppState& a) {
    SaveBadgeSeen& seen = g_save_badge;
    if (seen.valid && seen.baseline_serial == g_markers_baseline_serial &&
        seen.warp_generation == a.warpmarkers.generation() &&
        seen.phase_generation == a.phaseresetmarkers.generation())
        return seen.shown;
    const bool shown =
        format_warpmarkers_text(a.warpmarkers.markers()) !=
            a.saved_warpmarkers_text ||
        format_phaseresetmarkers_text(a.phaseresetmarkers.markers()) !=
            a.saved_phaseresetmarkers_text;
    seen = SaveBadgeSeen{true, g_markers_baseline_serial,
                         a.warpmarkers.generation(),
                         a.phaseresetmarkers.generation(), shown};
    return shown;
}
