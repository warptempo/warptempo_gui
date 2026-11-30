#pragma once

#include "active_views.h"
#include "app_state.h"
#include "notifications.h"
#include "undo.h"

// Save-pipeline operations, extracted from main.cpp's
// save_markers lambda. Coordinates the three on-disk writes
// (.warpmarkers, .phaseresetmarkers, .settings) and the per-save
// bookkeeping (active-tab snapshot refresh, then Undo::note_saved — the
// history's mark_saved, the coalescing stamp's clear and the dirty-flag
// refold, one tail). The .warpmarkers write is the primary
// target; the phase-reset file is its sibling; the .settings
// write is required too, so any of the three failures keeps the save dirty.
//
// NO Viewport REFERENCE (2026-08-01): a save paints nothing of its own. Its
// pictures are the Save button greying and its dot going out
// (plain_save_actionable and save_badge_shown, app_state.h), which the
// roster's per-tick face comparator and the snapshot's KEYS section carry
// (main.cpp, ui_snapshot.cpp).
//
// ONE REFUSAL IS NOT ABOUT THE DATA (2026-08-08): a save is refused outright
// while a Save-and-Commit checkpoint is publishing, because that background act
// writes these same three paths in the coincident projects/<id>/ workflow. The
// term lives at the top of save() — one place, every caller — and that arm
// cards kCheckpointPublishing (notifications.h) itself, ahead of the three
// write arms below (2026-09-24: the architect ruled a card preferred over a
// no-op that falsely advertises an action). Every caller — the plain save
// (save_from_key, every Ctrl+S road), the close prompt's Save answer and the
// checkpoint act's prelude — reaches this one arm and inherits its card
// without composing its own.
//
// A FAILED WRITE SAYS SO HERE TOO, AT THE OWNER (architect 2026-09-02): past
// the checkpoint guard above, the three write arms and the numeric-locale
// refusal each raise their own normal card, so every caller inherits the
// sentence and none of them composes a second one (the two callers that READ
// the bool decide with it — the quit prompt's Retry rung and the checkpoint
// prelude — and neither cards). That is why the struct takes a
// GuiNotifications, the arrangement every other ops struct here uses: the
// sentence is composed where the fact is.
struct GuiSaveOps {
    AppState&         app;
    Undo&             undo;
    GuiActiveViews&   active_views;
    GuiNotifications& notifications;

    GuiSaveOps(AppState&         app_,
               Undo&             undo_,
               GuiActiveViews&   active_views_,
               GuiNotifications& notifications_)
        : app(app_),
          undo(undo_),
          active_views(active_views_),
          notifications(notifications_) {}

    bool save();

    // THE KEYS' PLAIN SAVE: every Ctrl+S road, in both views (Ctrl+S is the
    // plain save in the `h` view too, its allowlist admitting it) — on_key's
    // arm, the editors' two modal arms (route_modal_editor_key) and the
    // picker's router — reaches the owner through this, which asks
    // plain_save_actionable (app_state.h, the ruling) first. WITH NOTHING TO
    // SAVE THE PRESS IS SILENT: no write and no card, the button's grey being
    // the answer (notifications.h's one-thing-in-one-place silences). Ctrl+S is
    // a chord the product binds (chord_is_bound), and this arm consumes it,
    // so the unbound-key deduction never sees it. A session with anything
    // unsaved takes save() whole, its in-flight card and write cards
    // included. The close prompt's Save answer and the checkpoint act's
    // prelude call save() itself.
    void save_from_key();
};

// THE SETTINGS FILE'S LIVE TEXT: the exact bytes a save would write into
// `.settings` at this instant, built in memory with nothing mutated (the
// history view's now side's own settings half, capture_history_gui_side and
// format_history_settings_text, history_diff.h, which take the active tab's
// live camera, playhead and trim on a local copy as the save's pre-write
// stash does). AppState::saved_settings_text holds it as the last save or
// the open left it, and settings_text_unsaved (app_state.h) compares the
// two.
std::string live_settings_text(const AppState& app);

// THE MARKERS' BASELINE (save_badge_shown, app_state.h): both stores' text
// as the save's own writers spell it, into AppState::saved_warpmarkers_text
// and saved_phaseresetmarkers_text — taken as the open's load returns
// (run_project, main.cpp) and at every save (GuiSaveOps::save).
void take_saved_markers_baseline(AppState& app);
