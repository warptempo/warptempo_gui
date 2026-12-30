#pragma once

#include "active_views.h"
#include "app_state.h"
#include "gui_input.h"
#include "playback_lifecycle.h"
#include "selection.h"
#include "viewport.h"

#include <chrono>
#include <set>
#include <vector>

struct GuiTargetRender;
struct GuiInputHandler;

// UNDO COALESCING, THE TAP WINDOW (architect 2026-08-01: rapid manual taps
// must not each push their own entry). A burst of eligible gestures — THREE
// of them, GestureKind below: the TWO COLUMNS' nudges (Left/Right
// in the marker lane: the position nudges, and on the warp column in target
// view the warp nudge, the governor's cent, architect 2026-12-24) and the
// one coalescing arm of the Up/Down VALUE STEP
// on the addressed cell — the tempo cent step — each blind to direction (the
// record is at coalesce_gesture) — collapses into ONE undo entry: a press of
// the same kind arriving within tap_coalesce_ms() of the last ACCEPTED
// coalesce event, its subject still standing, merges. The window is the
// platform's long-press timeout, no settings key of ours — the derivation is
// at tap_coalesce_ms below. EVERY PRESS IS A TAP, AND SO IS EVERY STEP OF A
// HELD KEY'S RUN (architect 2026-12-11; redesign_button_repeats,
// GuiInputHandler::ui_key_tap), so the window is the whole rule: a run's steps
// arrive at the system's key-repeat rate, inside the window (the long-press
// time) on a stock system, so a held run is one undo entry as a burst of taps
// is; where a system's repeat delay exceeds its long-press time each step is
// its own entry, and nothing guards that.
// The visible move, reorder/remap, dirty tracking, and the target-view
// preview's stale mark stay per-press and unchanged — only the redundant
// history push is suppressed, and a single Ctrl+Z reverts the whole burst;
// the preview's render dispatches per press, save under a held key's run,
// where it waits for the release (GuiTargetRender's THE HELD KEY'S RUN).
// Presses BEYOND the window are separate entries.
// AND A SAVE ENDS THE BURST (architect 2026-09-02): Ctrl+S moves the saved
// reference onto the burst's LIVE state without touching a stack top, and a
// merge after it would rewrite that very state with no entry between it and
// the file — the flag reading clean over a store that differs from disk. So the
// save clears the stamp at the owner (Undo::note_saved, the save's one tail)
// and the next press opens its own entry; the derivation is at note_saved.
// AND A BURST THAT NETS TO ZERO POPS ITS OWN ENTRY (architect 2026-09-01, the
// byte-equal pop): a merge skips the push and skipped the push sites' NET
// CHANGE gate with it, so a tap Right then a tap Left inside the window would
// leave an entry byte-equal to the live store — one Ctrl+Z that changed
// nothing, over a Save that stayed lit. The merge tail asks the producers' own
// question post-mutation and takes the entry back off the stack when the answer
// is equal. The rule, its reach and what it deliberately does not give back are
// at Undo::record_gesture.
//
// NOTHING DISARMS THE STAMP BETWEEN TWO TAPS BY ITSELF — a marker tap, a
// walk, a view switch can all run between them without pushing anything — so
// the verdict carries an explicit SUBJECT TEST (the stamped selection, A/B
// tab and audio view must still stand); the derivation is at
// coalesce_gesture's definition.
// THE ELIGIBLE KINDS, one per coalescing gesture plus None: the TWO columns'
// nudges and the Up/Down value step's one coalescing arm — the cent step
// (TempoStep, singleton and group) — each its own kind, so a nudge burst and
// a tempo burst stay separate. WarpNudge IS THE WARP COLUMN'S LEFT / RIGHT IN
// EITHER MEANING (architect 2026-12-24): the position nudge of source view
// and the warp nudge of target view, which steps its focus's GOVERNOR and
// so is no TempoStep, whose subject is the focus's own tempo; the audio
// view, a term of the merge test, parts its two meanings. The iteration
// bound step is no kind: the
// bracket is outside the undo domain (architect 2026-09-10: "They just don't
// go in the undo stack at all; they're considered transient by design"), so
// the step pushes nothing and has nothing to coalesce INTO.
enum class GestureKind {
    None, WarpNudge, PhaseResetNudge, TempoStep
};

// THE TAP-COALESCE WINDOW (architect 2026-08-01): two consecutive presses
// of the same eligible kind, no more than this many milliseconds apart, land
// in ONE undo entry. Measured on std::chrono::steady_clock from the last
// ACCEPTED coalesce event (the push, or the last merge), so a whole run of
// taps extends the window press by press rather than racing one fixed
// deadline from the first. It has one job — cover the interval a human
// leaves between deliberate taps of the same key.
//
// IT IS THE PLATFORM'S LONG-PRESS TIMEOUT (architect 2026-11-30, the
// candidate he agreed to, stock where Android has a value:
// ViewConfiguration.getLongPressTimeout(), long_press_timeout_ms,
// app_state.h): the delay a press waits before it becomes a hold — the
// system's own measure of a deliberate press's length, and the very delay a
// key's hold takes here (the system's long click, UiKeys) — so a second tap
// inside it belongs to the first one's burst. It is no double tap, whose
// window is the platform's double-tap timeout (double_tap_timeout_ms,
// app_state.h). A duration, so it rides no scale; read once at the start,
// a change of the system's setting is the next launch's.
inline long long tap_coalesce_ms() { return long_press_timeout_ms(); }

// Undo-cluster operations.
// The struct holds references to the long-lived state the methods read and
// write. The viewport reference is reached through
// viewport; stop_playback_if_playing is reached through playback_lifecycle;
// switch_active_tab_view_to and switch_active_markers_view_to are reached
// through active_views (so do_undo / do_redo can restore the originating A/B tab
// and W/P column before applying the marker change).
struct Undo {
    AppState&             app;
    Viewport&             viewport;
    Selection&            selection;
    GuiPlaybackLifecycle& playback_lifecycle;
    GuiActiveViews&       active_views;
    GuiTargetRender&   target_render;
    // Back-pointer to the input handler, wired in main.cpp after both are
    // constructed (the input handler holds Undo by reference, so the dependency
    // is a cycle resolved with a pointer set post-construction — the same shape
    // as the settings editor's and the propagate's `input` back-wires). ONE
    // READER: restore_history_entry, which restores the entry's S/T tag through
    // switch_active_audio_view_to — the third view axis's owner lives on
    // GuiInputHandler, the other two on GuiActiveViews above.
    GuiInputHandler*      input = nullptr;

    Undo(AppState&             app_,
         Viewport&             viewport_,
         Selection&            selection_,
         GuiPlaybackLifecycle& playback_lifecycle_,
         GuiActiveViews&       active_views_,
         GuiTargetRender&   target_render_)
        : app(app_),
          viewport(viewport_),
          selection(selection_),
          playback_lifecycle(playback_lifecycle_),
          active_views(active_views_),
          target_render(target_render_) {}

    void recompute_dirty();
    // touched_snapshot / touched_live are the touched-set identity hints
    // (UndoEntry, app_state.h, for the two coordinate spaces; the producer
    // enumeration and the reasons a producer owes a hint are at
    // restore_touched_indices, one site): defaulted empty for every caller that
    // owes none, which then uses the diff-based touched-set reconstruction in
    // the post-restore rules.
    // EVERY PUSH STRIPS THE SESSION-ONLY ITERATION BRACKET from both
    // snapshots it builds (strip_iter_fields, warpmarkers.h and
    // phaseresetmarkers.h; architect 2026-09-10). So no entry on either stack
    // can carry a bracket, and no restore can install one — which is the
    // mechanical half of "they just don't go in the undo stack at all"; the
    // other half is the LOCK, which refuses everything that would push while
    // grid iterations stands (authoring_locked, app_state.h).
    void push_undo_warp(std::vector<GuiWarpMarker> pre_state,
                        std::vector<int> touched_snapshot = {},
                        std::vector<int> touched_live = {});
    void push_undo_phase_reset(std::vector<GuiPhaseResetMarker> pre_state,
                             std::vector<int> touched_snapshot = {},
                             std::vector<int> touched_live = {});
    // Files under the LIVE tab like the two helpers around it (the load in
    // place writes no view state, 2026-08-24).
    //
    // `op_mode` (and with it `landing_column`, UndoEntry) names the COLUMN
    // the restore returns to and whose
    // post-restore rules run; both snapshots are written back whatever it says
    // (restore_history_entry). ONE CALLER, the load in place (the
    // iteration-mode wipe pushes nothing, the bracket being outside the undo
    // domain, 2026-09-10).
    void push_undo_both(
        std::vector<GuiWarpMarker> warp_pre,
        std::vector<GuiPhaseResetMarker> phase_reset_pre,
        char op_mode);
    // (The settings-only entry, op_mode 'S', LEFT with its one producer, the
    // settings editor's engine-key commit, when the piece's four typed keys
    // left the schema, architect 2026-12-09: an entry's op_mode is 'W' or
    // 'P', and the engine block rides every entry, carry-everywhere.)
    // AN ENTRY'S VIEW TAGS ARE THE VIEW THE ACT LANDED IN (architect
    // 2026-09-21) — the A/B tab (`tab`) and the S/T audio view
    // (`audio_view`), the two the restore writes back beside the column
    // (the three-axis restore is at restore_history_entry, the rule's other
    // statement at UndoEntry, app_state.h), and `landing_column`, the column tag (the
    // field, app_state.h, carries its split from op_mode). Every push helper above reads them off the
    // live view, which IS the landing view for every act that stays where it
    // is. THIS IS THE ONE REWRITE, for an act that pushes its entry and THEN
    // crosses views: called after the landing, it restamps the TOP undo
    // entry's three view tags (tab, audio view, landing column) from the
    // live view. The caller calls it only on a
    // press that pushed (its own push condition), so it can never touch an
    // older entry beneath. ITS CALLERS, two: the phase-reset pastes
    // (paste_apply / paste_state_apply, phase_reset_propagate.cpp), W-column
    // acts that land in the SAME audio view's P column through
    // land_paste_in_phase_reset_view (architect 2026-10-14, the symmetry
    // with Shift+S: S+W lands in S+P, T+W in T+P) — so of the three tags
    // only the column crosses, W to P, and the tab and the audio view are
    // rewritten with the values they already hold. (push_undo_phase_reset
    // already writes landing column 'P', so on both callers every tag the
    // restamp writes holds its value already; the call keeps the entry's
    // landing view the landing's word rather than the push helper's
    // constant.) Every other crossing act (Shift+S,
    // bare `i`) crosses before it pushes
    // or pushes nothing. op_mode is NOT restamped: it names the store the
    // entry changed, which recompute_dirty's per-column walk and the
    // post-restore rules read; the column the restore returns to is the
    // landing column (2026-09-23). Nothing between the push and
    // this call reads the tags — the push clears the coalesce stamp, the
    // dirty walk reads op_mode alone, and the saved reference counts
    // entries — and the redo counter-entry copies them VERBATIM from the
    // entry at restore time, so a redo lands the same view.
    void stamp_top_entry_with_landing_view();
    void apply_post_restore_rules_warp(const UndoEntry& entry,
                                       const std::vector<GuiWarpMarker>& before);
    void apply_post_restore_rules_phase_reset(const UndoEntry& entry,
                                            const std::vector<GuiPhaseResetMarker>& before);
    // EACH POPS AND APPLIES THE TOP ENTRY, or does nothing where the
    // authoritative belt below refuses (history_entry_actionable: an empty
    // source stack, or a top entry whose target tab is read-only), silently —
    // Ctrl+Z's card is raised a layer up, by the command body that can name
    // which term refused (GuiInputHandler::run_undo_redo_command, their one
    // caller).
    void do_undo();
    void do_redo();
    // THE WALK TO AN END (architect 2026-12-05: "Undo, long press brings you
    // all the way back to the beginning of the history, and redo to the end
    // ... different from revert in that revert drops the entire history"):
    // Undo's hold (`redo` false) takes the undo stack's entries down to its
    // start, Redo's hold the redo stack's up to its end, AND THE HISTORY
    // STAYS WHOLE — every step undone is a step to redo, each entry moved
    // and countered as as many single presses leave it, so a held Redo after
    // a held Undo restores the piece and single presses after a hold walk
    // the same entries. IT LANDS AS ONE STEP OF ITS WHOLE ACCUMULATED
    // DIFFERENCE (architect 2026-12-30: "Undo, redo, hold should behave as
    // just a single undo, redo step, whatever the accumulated diff is."):
    // ONE RESTORE, the single step's own body run once over the walk's
    // length (restore_history_entry, whose head is the rule), its selection
    // every marker that differs between the stores before the hold and
    // after it in the column the walk ends in, its camera theirs with the
    // places the hold emptied. THE WALK
    // STOPS AT THE FIRST STEP THE SINGLE PRESS WOULD REFUSE
    // (history_walk_length, app_state.h: a top
    // entry whose target tab is read-only) and stands there; the caller asks
    // history_step_actionable first and cards a walk that stopped short, as
    // the single press cards its refusal. ONE ACT, ONE ANIMATION (the
    // Doctrine's ANIMATE BY DEFAULT; canvas_scroll.h's THE LADDER): the
    // single step's own motion, between the
    // picture before the walk and the picture after it. Silent where the
    // walk takes no step. ONE CALLER:
    // GuiInputHandler::run_undo_redo_command's held arm.
    void walk_history(bool redo);

    // THE PICTURE A RESTORE'S CAMERA IS DECIDED AGAINST, read ahead of every
    // write the restore makes (restore_visual_tail's terms): the tab and the
    // audio view (a crossed restore never holds the column), the cursor and
    // the item basis as painted (the singleton's held column), and the
    // playhead's own musical instant in SOURCE frames (THE MAP-CHANGE
    // RE-LAND's subject, restore_history_entry, which re-reads it after its
    // tab switch). Read by read_restore_head. AND ONE TERM THE STEP ITSELF
    // WRITES, after its stores' swap (`held_unwritten`; architect
    // 2026-12-24): the entry's identity hint names ONE marker and the step
    // left that marker's row exactly as it was — the entry of a target-view
    // nudge or of a tempo drag, whose hand held one marker and wrote its
    // governor (the hints' reason (c), restore_touched_indices,
    // app_state.h). Under the hold posture such a step does not pin the
    // held marker's column (restore_visual_tail's THE HOLD POSTURE).
    // AND THE MARKER THE PLAYHEAD STOOD ON (architect 2026-12-25; the rule
    // at AppState::camera_hold, THE HOLD BELONGS TO THE HELD MARKER'S PLACE
    // ON SCREEN; the predicate's one statement at restored_focus_stood):
    // `stood_frames`, read ahead of the restore's writes while the stores
    // and the map the cursor was landed under stand — the authored frames of
    // the rows whose landed image IS the cursor, in the column shown
    // (read_restore_head) and, for an undo's or a redo's step, in the
    // entry's own store (restore_history_entry, after its tab switch) —,
    // and `focus_stood`, written after the restore's selection: the one
    // marker it selected was, before the restore, one of those rows.
    // AND THE PLACES THE RESTORE EMPTIED (`emptied_frames`; architect
    // 2026-12-30, every act that has a subject brings it on screen centered:
    // the undo of a drop and the redo of a delete center the place the
    // marker leaves; and of a held undo or redo: a marker the walk removed
    // cannot be selected, so its place is in the range shown): the authored
    // frames of the rows a restore
    // took out of the column shown, written by restore_history_entry
    // after its stores' swap and its column's write, and by
    // land_load_in_place for a load or a revert, as a redo of its entry
    // (places_emptied_in_column, the restore's two stores compared; empty
    // where the restore's store is not the column shown, and where an entry
    // that carries a hint leaves rows selected, restore_history_entry's own
    // line). ONE READER: the visual tail, whose camera shows them — beside
    // the rows selected, or alone where none is (restore_visual_tail).
    struct RestoreHead {
        char              tab        = 'A';
        char              audio_view = 'S';
        int64_t           cursor     = 0;
        ItemViewportBasis painted{};
        int64_t           instant    = 0;
        bool              held_unwritten = false;
        std::vector<int64_t> stood_frames;
        bool              focus_stood = false;
        std::vector<int64_t> emptied_frames;
    };
    RestoreHead read_restore_head() const;
    // THE PLACES A RESTORE EMPTIED IN `column`'s STORE
    // (RestoreHead::emptied_frames): `before_w` / `before_t` the stores
    // before the restore, against the live ones; the rule at places_emptied
    // (undo.cpp).
    std::vector<int64_t> places_emptied_in_column(
        char column, const std::vector<GuiWarpMarker>& before_w,
        const std::vector<GuiPhaseResetMarker>& before_t) const;
    // THE MARKERS THE PLAYHEAD STANDS ON IN `column` ('W' or 'P'), as their
    // authored frames: every row of that store whose landed image — the
    // cursor a land on it seats, clamp_playhead_to_live_domain(
    // source_frame_to_active_domain(its frame)), the coincidence scan's own
    // term (coincident_marker_at, app_state.h) — IS the resting cursor.
    // Read under the stores and the map standing at the call.
    std::vector<int64_t> frames_under_playhead(char column) const;
    // DID THE RESTORE ACT ON THE MARKER THE PLAYHEAD STOOD ON — THE ONE
    // PREDICATE (architect 2026-12-25, the planner's reading said back to
    // him: the test is not whether the camera had to move but "did the Undo
    // or Redo act on the marker the playhead was standing on"). True where
    // the restore left ONE marker selected and THAT MARKER'S ROW BEFORE THE
    // RESTORE is one of `stood` (frames_under_playhead, read before the
    // writes). THE ROW BEFORE is found as the restore's own pairing finds it
    // (restore_touched_indices, app_state.h): by the entry's identity
    // hints where both sides pair one for one (the drag, the two position
    // nudges, the target-view nudge and the tempo drag, whose hint names
    // the marker the hand held); with no hint and the same count, the one
    // before-row no after-row equals (one_rewritten_row, app_state.h, the
    // pairing's one statement, the landing's and the flags' motion's too: a
    // rewrite in place — a tempo step,
    // Disable, Toggle Inherit, a label —, a typed position, or a held undo's
    // net move and rewrite of one marker), or among
    // several the one on the selected marker's frame; and NO ROW where the
    // marker did not exist before (an added row: a drop's redo, a delete's
    // undo, a grown column), which no playhead stood on. `before_w` and
    // `before_t` are the two stores before the restore, `hint_before` and
    // `hint_after` the entry's hints in those coordinates (empty where the
    // entry's store is not the column shown, or it carries none: a Load in
    // Place, a Revert Selection, a held undo's or redo's one restore over
    // several steps, whose `before` is the stores before the hold). `stood`
    // is the restore's own head's (RestoreHead::stood_frames).
    // ITS ONE READER is the visual tail's singleton arm (restore_visual_tail's
    // `held_marker`, which also asks a standing hold and no view crossed).
    // Where that holds: the column is held and the bit re-armed — BUT a step
    // that left the held marker's row as it was (`held_unwritten`) pins no
    // column, takes the landing owner's Restore and re-arms the bit. Where
    // it does not: the camera is the dark hold's, the landing owner's
    // Restore, and the bit is the land's — out only where the land moves the
    // cursor.
    bool restored_focus_stood(
        const std::vector<GuiWarpMarker>& before_w,
        const std::vector<GuiPhaseResetMarker>& before_t,
        const std::vector<int>& hint_before,
        const std::vector<int>& hint_after,
        const std::vector<int64_t>& stood) const;
    // A LOAD IN PLACE LANDS AS A REDO OF ITS OWN ENTRY (architect
    // 2026-12-06; the rule at GuiInputHandler::apply_recipe_in_place's
    // declaration, input_handler.h): the restore's own bodies over the entry
    // the load has just pushed (push_undo_both, the undo stack's top, whose
    // snapshots are the stores the load replaced), after its stores' and
    // engine block's writes — the map-change re-land of `head`'s instant,
    // the post-restore selection of the rows the load changed in the column
    // shown, and the visual tail (the land on their focus and the camera,
    // decided against `head`, read by the load ahead of its first write).
    // The view's three axes are not written: the load switches none, so a
    // redo of its entry would write each back as it stands. WHERE THAT
    // SELECTION IS EMPTY, the tail's empty arm lands nothing, its camera
    // shows the places the load emptied in the column shown (architect
    // 2026-12-30; none emptied, no camera) and the act's
    // end seats the marker on the playhead (GuiInputHandler::
    // settle_selection_on_playhead; architect 2026-12-06, 2026-12-17),
    // as for an undo's or a redo's step (architect
    // 2026-12-07): the act and a redo of its entry are one. A REVERT
    // SELECTION LANDS BY THE SAME BODY over the entry it has just pushed
    // (architect 2026-12-30), `reland_instant` false for its phase arm, whose
    // write changes no map (the definition). TWO CALLERS,
    // GuiInputHandler::apply_recipe_in_place and
    // GuiInputHandler::run_history_revert.
    void land_load_in_place(const RestoreHead& head, bool reland_instant);

    // Whether the current eligible gesture press of `kind` coalesces into the
    // burst's existing undo entry — TRUE for a press inside tap_coalesce_ms()
    // of
    // the last accepted event with the subject unchanged (the full shape is
    // at the definition). When it returns true the caller SKIPS its undo
    // push — and a coalesced press has NO other side effect. Either way the
    // caller then calls record_gesture.
    // NOT A PURE QUERY (2026-07-29): a press INVALIDATES the coalescing
    // stamp here, on arrival, AFTER computing its own verdict — so a press
    // that goes on to REFUSE leaves no stamp for anything later to merge
    // through, while a press that COMMITS re-stamps in record_gesture. It
    // stays callable anywhere before record_gesture and in any order with
    // the handler's own refusals, and WHERE EACH CALLER PUTS IT IS RULED BY
    // THE FACE (2026-08-31): behind every refusal the act's KEY GREYS ON —
    // the walls, which therefore leave the stamp exactly as a greyed key's
    // undelivered tap does — and ahead of every refusal the face cannot
    // see. The full rule and its cost are at the definition.
    bool coalesce_gesture(GestureKind kind);
    // SETTLE THE BURST at the tail of an eligible press. Two outcomes, and
    // `merged` (the verdict coalesce_gesture returned for this same press)
    // picks which is even possible:
    //   * THE BYTE-EQUAL POP, on a MERGED press only (architect 2026-09-01):
    //     when the burst's surviving entry would restore the marker stores that
    //     are ALREADY LIVE — a tap Right then a tap Left inside
    //     tap_coalesce_ms()
    //     — the entry comes off the undo stack, the stamp is cleared and the
    //     dirty flag is re-derived, so the burst dissolves as if it had never
    //     happened and the next press opens its own entry. This is the
    //     commit-on-NET-CHANGE principle every PUSH site already gates on
    //     (stated at marker_drag.cpp's commit), extended to the one path that
    //     skips the push; direction-blind merging is untouched. THE MERGE TAIL
    //     IS THE ONE SEAM every eligible kind shares, which is why the
    //     question is asked here and not at the call sites.
    //   * OTHERWISE THE STAMP, written as one unit: the KIND, the
    //     ACCEPTED-EVENT TIMESTAMP the tap window measures from, and the
    //     SUBJECT — the selection, the A/B tab and the S/T AUDIO VIEW
    //     (2026-08-29), which the verdict re-tests (the audio view because
    //     the A/B audition's tick-driven switch can land between two taps).
    // Call after the push / skip and after the mutation — and ONLY on the
    // accepted path, which is what makes a refusing press leave the stamp
    // invalid and is what keeps the pop off every no-op press.
    void record_gesture(GestureKind kind, bool merged);
    // Refresh the coalesced burst entry's touched_live to a continuation press's
    // LATEST post-reorder indices (the position nudges, which reorder — the
    // tempo step never does). The surviving first-press undo entry keeps its
    // touched_snapshot (the pre-burst snapshot coordinates a restore produces),
    // but its touched_live — the coordinates a redo of the whole coalesced op must
    // re-select — must track the final after-state as later presses reorder
    // further. THE STACK TOP IS THIS BURST'S ENTRY because every
    // route that changes the undo-stack top CLEARS the stamp, so no merge can be
    // verdicted against an entry that has since moved. A no-op on
    // an empty stack (defensive).
    void refresh_coalesced_touched_live(std::vector<int> touched_live);
    // THE SAVE'S ONE TAIL (architect 2026-09-02): rebind the saved reference to
    // the current timeline position (UndoHistory::mark_saved — neither stack
    // is touched, so Ctrl+Z still reverts the last op), CLEAR the coalescing
    // stamp, and re-derive the dirty flags. The stamp clear is the point: a
    // save is the one act that moves the saved reference without changing a
    // stack top, and a merge after it would mutate the store with no push —
    // the reference staying at the burst's live state while the store walks
    // away from the file, and the byte-equal pop then stepping it onto a redo
    // entry that does not exist. With the stamp cleared the next eligible press
    // opens its own entry and Save lights again. CALLERS, one: GuiSaveOps::
    // save, on its success path — the Save-and-Commit prelude reaches it
    // through that same owner. THE FILE LOAD NEEDS NO CALL: it resets the
    // history whole (UndoHistory::reset, file_loader.cpp), and the surviving
    // stamp is inert against an empty stack until a push helper clears it
    // (coalesce_gesture's non-empty-stack guard); a reopen constructs a fresh
    // Undo per project (main.cpp). The definition carries the derivation.
    void note_saved();

  private:
    // THE COALESCING STAMP — the whole coalescing state, session-only and never
    // serialized, written as ONE unit by record_gesture and invalidated as one.
    //
    // `last_gesture_kind_` is the previous eligible commit's gesture kind, and it
    // doubles as the stamp's VALIDITY bit (None = no burst to merge into). A press
    // merges only into a burst of its
    // OWN kind, which is what keeps a nudge burst and a tempo-step burst separate.
    // FOUR writers: record_gesture stamps it at each eligible commit; every route
    // that changes the undo-stack top OR THE SAVED REFERENCE CLEARS it — the
    // three push helpers plus the do_undo/do_redo restore core (the stack top),
    // so a stale stamp cannot outlive the entry it named, and note_saved (the
    // reference, 2026-09-02), so a merge cannot rewrite the state the
    // file was just written from — the file load resets the history whole and
    // needs no clear (the stamp is inert against an empty stack, see
    // note_saved); and coalesce_gesture itself clears it on every arriving
    // press, so a press that then refuses for a reason its key
    // cannot show leaves nothing behind — a press refused AT A WALL never
    // reaches the call at all (2026-08-31; both reasons, and the face rule
    // that divides them, are stated at coalesce_gesture's definition).
    GestureKind last_gesture_kind_ = GestureKind::None;
    // The last ACCEPTED coalesce event's instant, read ONLY by the verdict.
    // steady_clock: monotonic, immune to a wall-clock step. The default-
    // constructed epoch value is never consulted — the kind stamp gates every
    // read and starts None.
    std::chrono::steady_clock::time_point last_gesture_time_{};
    // THE SUBJECT the stamped burst acted on (2026-08-29; the terms at
    // coalesce_gesture — nothing disarms the stamp between two taps by
    // itself, and the run loop's tick is not an input edge, so the A/B
    // audition can switch tabs between them). All three eligible gesture
    // families derive their target from the selection (the nudges from its
    // focus, the tempo step from its members) and AN UNDO
    // ENTRY IS FILED UNDER THREE VIEW TAGS — the A/B
    // tab, the W/P column and the S/T audio view, all three of which the restore
    // writes back — so a tap that follows a marker click, a Tab, a range
    // extension, a tab switch or a `t` finds a CHANGED subject and opens its own
    // entry instead of merging into an entry filed elsewhere. THE W/P COLUMN
    // IS NOT ONE OF THEM: switch_active_markers_view_to CLEARS the selection
    // (the scope rule) and every eligible family refuses without one, and each
    // of the three writes ONE store (the warp nudge's two bodies, source
    // view's placement and target view's warp, both the warp store's and
    // parted by the audio view), so the only way back into an
    // eligible press on the other column is a fresh selection act — which
    // changes the selection term the moment it names a different marker, and
    // cannot name the same one, there being no second body to merge into.
    // Captured POST-act (record_gesture), so the position nudges' focus
    // collapse and their reorder remap are already reflected and a steady run
    // of taps compares like against like.
    std::set<int> last_gesture_selection_;
    char          last_gesture_tab_ = 0;
    char          last_gesture_audio_view_ = 0;

    // Shared authoritative guard for do_undo / do_redo: true when the step
    // would actually act (non-empty source stack, top entry's target tab
    // writable). See the rationale block at the definition.
    bool history_entry_actionable(const std::vector<UndoEntry>& stack) const;
    // Direction-parameterized restore core shared by do_undo / do_redo and
    // the walk to an end. `steps` entries leave `from` (1 for a single
    // press, a walk's length for a hold), each leaving its counter-entry on
    // `to`, and the whole common restore body runs once, over the last of
    // them; saved_distance_delta is +1 for undo, -1 for redo, an entry.
    // Callers guard with history_entry_actionable first, and a walk counts
    // its steps (history_walk_length). The rule of several steps' one
    // restore is at the definition's head.
    void restore_history_entry(std::vector<UndoEntry>& from,
                               std::vector<UndoEntry>& to,
                               int saved_distance_delta,
                               int steps);
    // THE RESTORE'S BODIES THAT A LOAD IN PLACE AND A REVERT SELECTION SHARE
    // (land_load_in_place),
    // each run by restore_history_entry at its place in the restore's order
    // and stated at its definition: the playhead's source instant
    // (playhead_instant) and its map-change re-land (reland_playhead_on),
    // the post-restore selection over the entry's store
    // (apply_post_restore_selection), and the visual tail — the land on the
    // restored focus and the camera over the restored markers and the
    // places emptied, decided against `from`, and where the
    // restore selects nothing no land, the act's end seating
    // the coincidence (settle_selection_on_playhead, input_handler.h)
    // (restore_visual_tail).
    int64_t playhead_instant() const;
    void reland_playhead_on(int64_t instant);
    void apply_post_restore_selection(
        const UndoEntry& entry, const std::vector<GuiWarpMarker>& before_w,
        const std::vector<GuiPhaseResetMarker>& before_t);
    void restore_visual_tail(const RestoreHead& from);
};
