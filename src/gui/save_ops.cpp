#include "save_ops.h"

#include "failure.h"
#include "history_diff.h"
#include "settings_io.h"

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
    // this save.
    //
    // NO DAMAGE REQUEST HERE: the save's displays are Save's grey and its
    // dot (plain_save_actionable, save_badge_shown), which the roster's
    // per-tick face comparator repaints and the snapshot republishes when
    // note_saved's recompute_dirty drops the flag (main.cpp).
    app.saved_settings_text = live_settings_text(app);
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

bool settings_text_unsaved(const AppState& a) {
    if (a.warpmarkers_path.empty()) return false;
    return live_settings_text(a) != a.saved_settings_text;
}
