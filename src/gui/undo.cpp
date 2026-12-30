#include "undo.h"

#include "input_handler.h"        // land_playhead_on_marker,
                                  // GuiInputHandler::switch_active_audio_view_to
                                  // — the S/T tag's restore chokepoint,
                                  // land_and_frame_active_markers — the
                                  // restore visual tail's group arm
#include "target_render.h"
#include "warp_frame_map_view.h"  // source_frame_to_active_domain and
                                  // active_domain_to_source_frame for the
                                  // restore's map-change re-land, and
                                  // displayed_column_at for the singleton's
                                  // held column

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <set>
#include <utility>
#include <vector>

namespace {

// THE ROW EQUALITY BASIS AND THE TOUCHED-SET RECONSTRUCTION BOTH LIVE IN
// app_state.h — warp_row_fields_differ, phase_reset_row_fields_differ,
// restore_touched_indices and the whole-list pair built on the first two
// (warp_rows_equal / phase_reset_rows_equal); the header is a neutral home.
// This file is their applier, and entry_restores_live_marker_stores below is
// where a whole store is asked the row question.

// True when restoring `entry` would write back the marker stores THAT ARE
// ALREADY LIVE — the question the coalesced burst's net-zero pop asks
// (Undo::record_gesture, where the rule is stated). BOTH columns, because
// every entry carries the full set and a restore assigns each unconditionally,
// so a 'W' entry that a merged press returned to its snapshot is only
// byte-equal when the other column matches too.
//
// THE STORES ARE THE WHOLE CONTENT the question has to consider, and the
// entry's THIRD payload — its engine settings block — needs no term of its own:
// the three coalescing kinds (GestureKind, undo.h: the
// TWO columns' nudges — warp, in either of its meanings, and phase reset —
// and the tempo cent step)
// write no engine setting, and no engine-settings writer can run between a
// burst's opener and a merged press without killing the stamp the merge was
// verdicted on. There are two of them besides the restore itself, which
// clears the stamp too (grep `app.engine_settings =`): the render-entry load
// in place pushes a both-columns entry (push_undo_both) — and EVERY push
// helper clears the stamp — while a file load resets the history whole. (The
// typed engine commit and its settings-only entry, a third, left with the
// piece's four typed keys, architect 2026-12-09.) So entry.settings is
// provably the live
// block wherever this is asked.
// THE VIEW TAGS AND THE HINTS ARE NOT CONTENT EITHER: both merge arms already
// require the tab and the audio view to have stood still, the column is the
// entry's own op_mode, and the touched hints are presentation the restore
// derives a selection from — they die with the entry when it goes.
bool entry_restores_live_marker_stores(const AppState& app,
                                       const UndoEntry& entry) {
    // The whole-list compare is warp_rows_equal / phase_reset_rows_equal
    // (app_state.h), beside the row comparators they walk: the lamp's proposed
    // target map asks the warp face the same question of a marker list, so
    // "these two stores hold the same state" has one spelling.
    return warp_rows_equal(entry.snapshot, app.warpmarkers.markers()) &&
           phase_reset_rows_equal(entry.phase_reset_snapshot,
                                  app.phaseresetmarkers.markers());
}

}  // namespace

void Undo::recompute_dirty() {
    const auto& h = app.history;
    // THE TWO FLAGS ARE SET AND CLEARED AS ONE, so the three arms below and
    // the per-entry walk each name both (the flags' contract is at
    // AppState::warp_dirty).
    const auto clear_all = [&] {
        app.warp_dirty        = false;
        app.phase_reset_dirty = false;
    };
    // ONE ARM PER op_mode, exhaustive over the two tags an entry can carry
    // (the settings-only 'S' left with its one producer, the settings
    // editor's engine-key commit, architect 2026-12-09).
    const auto light = [&](char m) {
        switch (m) {
            case 'P': app.phase_reset_dirty = true; break;
            default:  app.warp_dirty        = true; break;   // 'W'
        }
    };
    if (!h.saved_valid) {
        app.warp_dirty        = true;
        app.phase_reset_dirty = true;
    } else if (h.saved_distance == 0) {
        clear_all();
    } else if (h.saved_distance < 0) {
        // Saved is `n` undos behind the current cursor. The last n
        // entries of undo_stack moved us from saved baseline to current.
        clear_all();
        const int n  = -h.saved_distance;
        const int us = static_cast<int>(h.undo_stack.size());
        for (int i = std::max(0, us - n); i < us; ++i)
            light(h.undo_stack[i].op_mode);
    } else {
        // Saved is `n` redos ahead. The top n entries of redo_stack
        // would, if redone, take us back to the saved state.
        clear_all();
        const int n  = h.saved_distance;
        const int rs = static_cast<int>(h.redo_stack.size());
        for (int i = std::max(0, rs - n); i < rs; ++i)
            light(h.redo_stack[i].op_mode);
    }
    app.dirty = app.warp_dirty || app.phase_reset_dirty;
    // THE DIRTY FLAG HAS ONE DERIVE-OWNER. This is where app.dirty is derived,
    // so every mutation, save and undo/redo transition passes through here.
    // EVERY ENTRY COUNTS (architect 2026-09-10): the iteration bracket is
    // outside the undo domain whole — nothing pushes it and every push strips
    // it from its snapshot — so nothing about a bracket reaches the history
    // and nothing about it reaches the flag. There is no class to skip.
    // ITS PICTURES ARE SAVE'S FACE (plain_save_actionable, app_state.h) AND
    // SAVE'S DOT (a comparison of its own, save_badge_shown, save_ops), which
    // the snapshot republishes on a transition (ui_snapshot.cpp), so this
    // body owes no damage.
}

// THE PUSH HELPERS ALL STRIP THE SESSION-ONLY ITERATION BRACKET from
// both snapshots they build (architect 2026-09-10: "They just don't go in the
// undo stack at all; they're considered transient by design"). It is done HERE
// rather than at the callers so it is one statement over every producer that
// exists or will exist, and it is what makes "a restore never installs a
// bracket" a property of the code: no entry can hold one, so neither can a
// counter-entry, which is built from live stores that themselves hold none
// while any push is reachable (the LOCK — while grid iterations stands, every
// act that would push refuses; authoring_locked, app_state.h).
void Undo::push_undo_warp(std::vector<GuiWarpMarker> pre_state,
                          std::vector<int> touched_snapshot,
                          std::vector<int> touched_live) {
    UndoEntry e;
    e.snapshot           = std::move(pre_state);
    e.phase_reset_snapshot = app.phaseresetmarkers.markers();
    strip_iter_fields(e.snapshot);
    strip_iter_fields(e.phase_reset_snapshot);
    e.settings           = capture_current_settings(app);
    e.op_mode            = 'W';
    e.landing_column     = 'W';
    e.tab                = app.active_tab_view;
    e.audio_view         = app.active_audio_view;
    e.touched_snapshot   = std::move(touched_snapshot);
    e.touched_live       = std::move(touched_live);
    app.history.push(std::move(e));
    last_gesture_kind_ = GestureKind::None;   // see coalesce_gesture
}

void Undo::push_undo_phase_reset(std::vector<GuiPhaseResetMarker> pre_state,
                               std::vector<int> touched_snapshot,
                               std::vector<int> touched_live) {
    UndoEntry e;
    e.snapshot           = app.warpmarkers.markers();
    e.phase_reset_snapshot = std::move(pre_state);
    strip_iter_fields(e.snapshot);
    strip_iter_fields(e.phase_reset_snapshot);
    e.settings           = capture_current_settings(app);
    e.op_mode            = 'P';
    e.landing_column     = 'P';
    e.tab                = app.active_tab_view;
    e.audio_view         = app.active_audio_view;
    e.touched_snapshot   = std::move(touched_snapshot);
    e.touched_live       = std::move(touched_live);
    app.history.push(std::move(e));
    last_gesture_kind_ = GestureKind::None;   // see coalesce_gesture
}

void Undo::push_undo_both(
        std::vector<GuiWarpMarker> warp_pre,
        std::vector<GuiPhaseResetMarker> phase_reset_pre,
        char op_mode) {
    UndoEntry e;
    e.snapshot           = std::move(warp_pre);
    e.phase_reset_snapshot = std::move(phase_reset_pre);
    strip_iter_fields(e.snapshot);
    strip_iter_fields(e.phase_reset_snapshot);
    e.settings           = capture_current_settings(app);
    e.op_mode            = op_mode;
    e.landing_column     = op_mode;
    e.tab                = app.active_tab_view;
    e.audio_view         = app.active_audio_view;
    app.history.push(std::move(e));
    last_gesture_kind_ = GestureKind::None;   // see coalesce_gesture
}

void Undo::stamp_top_entry_with_landing_view() {
    // The caller's push is the precondition (the contract at the
    // declaration): a press that pushed leaves its entry on top, so an empty
    // stack is unreachable.
    assert(!app.history.undo_stack.empty());
    UndoEntry& top = app.history.undo_stack.back();
    top.tab        = app.active_tab_view;
    top.audio_view = app.active_audio_view;
    // The column tag too — the live column, P after the paste's landing (the
    // column writer refuses no column, 2026-10-12, and the paste stays
    // in its audio view, 2026-10-14); op_mode keeps naming the store the
    // entry changed (UndoEntry::landing_column).
    top.landing_column = app.active_markers_view;
}

bool Undo::coalesce_gesture(GestureKind kind) {
    // THE VERDICT (architect 2026-08-01). The precondition is that the stamp
    // is VALID for this kind and there is an entry to merge into.
    //
    // `kind` separates a nudge burst from a tempo-step burst (a nudge tap
    // after a tempo tap must not merge). The non-empty-stack guard covers a
    // stack cleared by a load/reset.
    //
    // THE KIND IS BLIND TO DIRECTION: a Left tap and a Right tap inside the
    // window merge into one entry. That is right — an undo entry restores a
    // SNAPSHOT taken before the run, so what the run did between taps is not
    // the entry's business, and the one-entry-per-BURST rule is untouched.
    //
    // EVERY CHANGE OF THE UNDO-STACK TOP CLEARS THE STAMP — the three push
    // helpers (push_undo_warp / push_undo_phase_reset / push_undo_both) and
    // restore_history_entry, the shared do_undo/do_redo
    // core, one line each — so a valid stamp can never coexist with a foreign stack
    // top, and that is what lets the verdict assume the top of the undo stack is the
    // burst's own entry (refresh_coalesced_touched_live's precondition). AND SO
    // DOES EVERY CHANGE OF THE SAVED REFERENCE (note_saved, 2026-09-02): the
    // save moves the reference onto the burst's live state without touching a
    // stack top, and a merge behind it would rewrite that state with no entry
    // between it and the file — so a valid stamp can never coexist with a
    // reference the burst has moved either, and the verdict may also assume the
    // saved reference sits where the burst's own push left it (the pop belt at
    // UndoHistory::pop_undo_top_with_saved_ref rests on that).
    const bool stamp_matches =
        last_gesture_kind_ == kind && !app.history.undo_stack.empty();

    // (NO KIND-SPECIFIC SUBJECT TERM: the three kinds (GestureKind, undo.h:
    // WarpNudge, PhaseResetNudge, TempoStep) are kinds whose subject
    // the selection carries whole — the warp nudge of target view writes its
    // focus's governor, which the focus determines; the iteration bound step pushes nothing,
    // the bracket being outside the undo domain (2026-09-10), so it has no
    // entry for a later tap to merge into.)

    bool merge = false;
    if (stamp_matches) {
        // THE TAP WINDOW — a press merging into the previous one. Two
        // conditions:
        //   * WITHIN tap_coalesce_ms() of the LAST ACCEPTED coalesce event (the
        //     push, or the last merge), so a run of taps extends press by
        //     press rather than racing one deadline from the first;
        //   * THE SUBJECT STILL STANDS. Almost nothing disarms anything
        //     between two taps: a marker click, a Tab jump, a shift-range
        //     extension or a tab switch can all run in the gap and push
        //     NOTHING, leaving the stamp and the stack top untouched (the
        //     one gap act that DOES disarm is the SAVE, which clears the
        //     stamp at note_saved because it moves the saved reference —
        //     no subject term could see that) — and THE RUN LOOP'S TICK is
        //     no input edge at all: the A/B AUDITION switches tabs mid-act
        //     (GuiAbAudition's natural-end branch calls
        //     switch_active_tab_view_to, which clears the selection and
        //     runs the coincidence auto-select). Without this test the
        //     second tap would merge a DIFFERENT marker's nudge into the
        //     first marker's entry and then overwrite that entry's
        //     touched_live hints — one Ctrl+Z reverting two unrelated edits.
        //     The selection is the honest subject for all three eligible
        //     kinds (the nudges act on its focus, the tempo step on its
        //     members) and THE TAB AND THE AUDIO VIEW ARE TWO OF THE THREE
        //     TAGS THE ENTRY IS FILED UNDER — the restore writes the A/B
        //     tab, the W/P column and the S/T audio view back, so a `t`
        //     between two taps must open a new entry exactly as a tab switch
        //     does, or Ctrl+Z would land the view the burst OPENED in while
        //     the last press was authored in the other. THE COLUMN NEEDS NO
        //     TERM OF ITS OWN: switching it clears the selection, and each
        //     of the three writes ONE store, so there is no
        //     second body on the other column for a tap to merge into. (THE
        //     WARP NUDGE HAS TWO BODIES OVER THE WARP STORE, source view's
        //     placement and target view's warp, architect 2026-12-24; the
        //     audio view term above parts them, so a burst of one never
        //     takes a press of the other.)
        // The comparison runs on the clock's OWN duration, never on a
        // whole-millisecond count: duration_cast truncates toward zero, so
        // counting first would admit every real interval inside
        // the millisecond ABOVE the window as if it were the window's own
        // last one. Compared directly, the boundary is exactly
        // tap_coalesce_ms().
        const std::chrono::steady_clock::duration elapsed =
            std::chrono::steady_clock::now() - last_gesture_time_;
        merge = elapsed <= std::chrono::milliseconds{tap_coalesce_ms()}
             && last_gesture_tab_ == app.active_tab_view
             && last_gesture_audio_view_ == app.active_audio_view
             && last_gesture_selection_ == app.selected_markers;
    }

    // AN ELIGIBLE PRESS INVALIDATES THE STAMP ON ARRIVAL (2026-07-29; BELOW
    // the verdict) — this query's one side effect, and the reason it is not
    // const. Every eligible route asks this question past the refusals ITS
    // KEY GREYS ON and ahead of every other, so a press that goes on to
    // REFUSE for a reason the face cannot see leaves the stamp INVALID; a
    // press that COMMITS re-stamps it in record_gesture, which is why
    // clearing here costs the window nothing. WHAT IT PREVENTS: a press can
    // REFUSE without committing (a 2+ nudge whose focus, past its collapse,
    // rests on its wall, paints past the edge or has no governor it may
    // step; the WALL and KIND
    // refusals of a singleton run ahead of this call, below), which pushes
    // nothing and so clears nothing; a later press of the same kind inside
    // the window would then find a same-kind stamp standing across a
    // refused act. Clearing on stack-top changes alone could not see this:
    // the intervening acts (a pointer selection command, or the refusing
    // press's OWN focus collapse under the focus-act prologue) change no
    // stack top.
    //
    // A WALL NO-OP TOUCHES NOTHING: for the wall class a refused press does
    // not split the run (planner-ruled 2026-08-31). The truthful-buttons
    // ruling greys a key wherever its press would change nothing, and a
    // greyed key's tap is never delivered (ui_key_tap's as-published gate),
    // so the wall test stands AHEAD of this call on every road that reaches
    // it and a wall press leaves the stamp as the greyed key does. THE THREE
    // WALL ROUTES run their wall test AHEAD of this call and refuse without
    // reaching it: the nudges' shared prologue (through
    // marker_nudge_actionable, which is the Left / Right face's own term),
    // the singleton cent step (through tempo_cent_step_direction_actionable)
    // and the group cent step (through tempo_cent_step_group_actionable).
    // THE DISCRIMINATOR IS THE FACE, NOT THE CARD: a refusal the key greys
    // on runs ahead of the stamp — the group step's card moves with it, and
    // so does the singleton cent step's carded KIND refusal, asked just
    // ahead of its wall — while a refusal that keeps a LIVE face stays
    // behind it.
    // WHAT IT COSTS, accepted: a refused wall press does not end the previous
    // burst, so a later press of the same kind can merge into it within
    // tap_coalesce_ms(). That is exactly what the greyed key already gave, and
    // the merged run is HARMLESS BY CONSTRUCTION: the refusal wrote nothing,
    // so one entry over both runs restores the same state two entries would.
    // The composition this invalidate exists to kill — merging into ANOTHER
    // subject's burst — is killed regardless by the subject terms above (the
    // tab, the audio view and the selection).
    // THE ORDER IS THE WHOLE TRICK: verdict first, invalidate second.
    // Invalidating first would kill the very stamp a tap needs to read, so
    // no tap would ever merge.
    // ONE SITE, DELIBERATELY: the invalidate lives HERE rather than being spelled at
    // each of the eligible routes, so a route cannot forget it and no enumeration
    // has to be kept in sync — the standing "one authoritative site per concept"
    // preference. The routes are the nudges' shared prologue and both arms of
    // the Up/Down cent step (grep this function's callers; the Up/Down BOUND
    // step asks no verdict, the iteration bracket being outside the undo
    // domain).
    last_gesture_kind_ = GestureKind::None;

    // NO ACCEPTED DELTA REMAINS. record_gesture runs AFTER the push at every
    // eligible route — FIVE routes over FOUR call sites (the warp and
    // phase-reset position nudges through their shared commit tail, the warp
    // nudge of target view, and the
    // singleton and group arms of the Up/Down cent step) — and ONLY on the
    // accepted path, so a REFUSED press never enables a later merge into an
    // older entry. Presses beyond the window, or after a subject change,
    // open their own entries.
    return merge;
}

void Undo::record_gesture(GestureKind kind, bool merged) {
    // THE BYTE-EQUAL POP — the merge path's half of the commit-on-NET-CHANGE
    // principle (architect 2026-09-01). Every PUSH site in the product already
    // gates on net change, and the marker drag's commit states the reason for
    // all of them, verbatim: "pushing an undo entry there would record a
    // snapshot byte-equal to the live store, a no-op history entry that both
    // undo and redo restore invisibly" (marker_drag.cpp). A MERGED press skips
    // the push and skipped that gate with it — and a nudge pair is exactly
    // reversible FOR A MARKER ALREADY ON THE CURRENT COLUMN GRID (the painted
    // grid is the camera's lattice, which the pair's own camera keeps at a
    // whole step, and reorder_markers_by_time is stable, so
    // the store comes back row for row; every nudge, drag and drop puts a
    // marker there, while one loaded from file, pasted, or authored at another
    // zoom sits OFF the grid and Right+Left lands it ON the grid, up to half a
    // column from where it started — a real change, whose entry then correctly
    // stays and whose Save correctly stays lit),
    // so a tap Right then a tap Left inside tap_coalesce_ms() would leave the
    // burst's surviving entry byte-equal to the live store: one Ctrl+Z that
    // changes nothing at all, and Save lit over a store equal to the
    // file — on all three coalesce-eligible kinds alike.
    //
    // SO THE MERGE TAIL ASKS THE PRODUCERS' OWN QUESTION, and it asks it
    // POST-MUTATION because that is the only place the answer exists — the
    // coalesce verdict is computed ahead of the act and cannot know where the
    // press lands. When the burst's entry would restore the stores that are
    // already live, the entry comes back OFF the stack and the stamp is
    // cleared, so the burst dissolves as if it had never happened and the NEXT
    // press opens its own entry. IT NARROWS NOTHING: direction-blind merging
    // stands (Left×5 then Right×5 merge — into nothing), and the kind, the
    // window and the subject terms are untouched.
    //
    // ONE SEAM FOR EVERY KIND: every eligible route reaches this call
    // post-mutation on its accepted path — FIVE routes over FOUR call
    // sites: the warp and phase-reset position nudges through
    // their shared commit tail, the warp nudge of target view, and the
    // singleton and group arms of the
    // Up/Down cent step — so the equality question has ONE owner here
    // rather than five copies; the
    // per-column readers it uses are the row enumerations at the head of this
    // file. (The Up/Down BOUND step pushes nothing — the iteration bracket is
    // outside the undo domain — so it has no entry to pop and no kind to
    // stamp, and the row comparators read no iter field.)
    // IT CANNOT FIRE ON A NO-OP PRESS: a route reaches this call only past its
    // own refusals and past its own mutation, and a press refused AT A WALL
    // never even asks the coalesce verdict (the wall-before-stamp order,
    // 2026-08-31, at coalesce_gesture) — so a wall no-op still touches nothing,
    // and what pops is only ever a merge that MUTATED to equality.
    // THE SELECTION AND THE FOCUS ARE NOT ITS BUSINESS: an entry restores STORE
    // content, and its touched hints are presentation a restore derives a
    // selection from. A burst that nets to zero in the store while having
    // collapsed a group selection to its focus (the position nudges' prologue)
    // pops regardless — that collapse was never in the entry to begin with, the
    // selection is never parked, and the hints die with the entry.
    // THE REDO BRANCH STAYS CLEARED, by the ordinary rule and not by a
    // judgement made here: the redo clear at the burst's FIRST press is the
    // standing any-edit rule running (an action taken mid-history disrupts the
    // redo branch unless it is viewport-related), so the pop does not and need
    // not resurrect it. The SAVED REFERENCE is given back — the arithmetic is
    // at UndoHistory::pop_undo_top_with_saved_ref.
    if (merged && !app.history.undo_stack.empty() &&
        entry_restores_live_marker_stores(app, app.history.undo_stack.back())) {
        app.history.pop_undo_top_with_saved_ref();
        last_gesture_kind_ = GestureKind::None;
        // THE FLAG IS RE-DERIVED HERE, by the owner that moved the reference,
        // rather than being left to the callers' own recompute_dirty below this
        // call: the pop is what puts a saved baseline back at distance 0, and a
        // net-zero wobble over a saved file must read CLEAN again. The callers'
        // own call right after is then a same-state re-ask, and costs nothing:
        // recompute_dirty owes no damage (its one picture, Save's face,
        // is republished on a TRANSITION), and the transition has already
        // happened here.
        recompute_dirty();
        return;
    }
    // THE STAMP IS WRITTEN AS ONE UNIT, on the accepted path only (the callers put
    // this after their push / skip, past every refusal). The timestamp is what
    // makes the tap window measure from the last ACCEPTED event rather than from
    // the burst's first press; the subject is captured POST-act, so a position
    // nudge's focus collapse and its reorder remap are already folded in and the
    // next tap compares against what this press actually left standing.
    last_gesture_kind_       = kind;
    last_gesture_time_       = std::chrono::steady_clock::now();
    last_gesture_tab_        = app.active_tab_view;
    last_gesture_audio_view_ = app.active_audio_view;
    last_gesture_selection_  = app.selected_markers;
}

void Undo::note_saved() {
    // THE SAVE ENDS THE TAP WINDOW (architect 2026-09-02). The verdict's
    // merge test reads the clock and the subject terms, and a Ctrl+S changes
    // none of them and no stack top — so a stamp left standing would let the
    // next press inside tap_coalesce_ms() MERGE across the save: the store
    // mutated with no push, the reference (just rebound to 0, the burst's live
    // state) staying at 0, and recompute_dirty reading CLEAN over a store that
    // no longer matches the file (and the byte-equal pop giving the wobble a
    // second face — Right, save, Left popping the entry and stepping the
    // reference 0 → +1 over an EMPTY redo stack) — and a quit would read the
    // flag and exit with no prompt.
    //
    // ONE CLEAR AT THE OWNER, beside the reference move it belongs
    // to, so no caller can move the reference and forget the stamp: the next
    // eligible press finds no burst to merge into and PUSHES the pre-press
    // snapshot — the state the file holds — and the reference steps to −1
    // under push()'s own arithmetic, Save lighting again. A save
    // is a deliberate act between taps, so the entry it opens is the honest
    // history anyway. Neither stack is touched: Ctrl+Z still reverts the last
    // op, and the ONE undo entry a merged run had stays one.
    app.history.mark_saved();
    last_gesture_kind_ = GestureKind::None;
    // THE MARK IS RE-DERIVED HERE, by the owner that moved the reference — the
    // same shape as the byte-equal pop above. Its one picture, Save's face,
    // is the chrome's (the KEYS section's next publish; recompute_dirty's
    // head), so the save itself asks for no damage.
    recompute_dirty();
}

void Undo::refresh_coalesced_touched_live(std::vector<int> touched_live) {
    // Single-writer: the burst's entry is the top of the undo stack (a tap
    // admits no intervening push — every stack-top change clears the stamp
    // the merge was verdicted on).
    // Overwrite only touched_live; the first-press touched_snapshot stays the
    // restore-produces coordinates.
    if (app.history.undo_stack.empty()) return;
    app.history.undo_stack.back().touched_live = std::move(touched_live);
}

namespace {

// Shared post-restore SELECTION rule for both marker lists: take the touched
// set a restore of `entry` produces and make it the selection, with the
// EARLIEST touched marker as focus (all members are equal; the tempo step's
// re-land and Tab's start both tolerate it, and a singleton's earliest IS the
// touched marker).
//
// THE RECONSTRUCTION IS NOT THIS FUNCTION'S — restore_touched_indices
// (app_state.h) owns it, and this is its applier. The classification, the
// identity hints, the three count arms and the row-equality basis they consume
// are all stated there.
//
// THE TOUCHED SET WINS UNCONDITIONALLY, THE EMPTY CASE INCLUDED — an empty set
// EMPTIES the selection rather than leaving the prior one standing. Under the
// never-parked selection ruling (architect 2026-07-29) the entry's TAB SWITCH
// (restore_history_entry runs it before the stores are restored) ends in
// COINCIDENCE AUTO-SELECT, so what a fall-through preserves is a MACHINE GUESS
// — the destination tab's stored cursor happening to stand on a marker — and
// the visual tail would then treat that guess as though the undo had touched
// it: a spurious land and recenter after an undo that changed no marker in
// this column. Emptying instead makes the standing rule ("the restore's
// touched set wins over the tab-entry auto-select in every reachable case")
// true with no exception, and it is not a SELECT. The empty set then reaches
// the visual tail's empty arm, which lands nothing and, the step having
// emptied no place in this column, frames nothing (restore_visual_tail,
// NO MARKER; architect 2026-12-07), and the act's end seats the coincidence
// of the restore's final state (GuiInputHandler::settle_selection_on_playhead,
// architect 2026-12-17): a marker standing exactly on the final playhead
// comes back selected, as a view switch selects it.
// REACHABILITY, the reachable sequence: `push_undo_both` (notably
// the render-entry LOAD-IN-PLACE, which records the current marker mode and the
// dispatch tab while the entry may change only engine settings and/or the OTHER
// column) leaves the active column's vector byte-identical, so undoing it from
// the other tab auto-selects on arrival and the active-column diff then finds
// nothing. A REMOVAL reaches the same empty answer for its own reason — it
// leaves no touched row to select at all — and both take this one clear, which
// runs through the Selection mutator so the region, the shift anchor and the
// selected look's and the lead-in band's damage are all handled by their owner.
//
// The VISUAL tail — the playhead land (on the FOCUS in both arms, which is the
// touched marker for a singleton and the earliest touched member for a group;
// the universal land-on-the-focus rule at land_playhead_on_marker) and the
// camera that brings what was restored on screen, the landing owner
// Viewport::land_subject — is restore_visual_tail's, run AFTER sanitize.
template <class M, class FieldsDiffer>
void apply_post_restore_rules_impl(Selection& selection,
                                   const UndoEntry& entry,
                                   const std::vector<M>& before,
                                   const std::vector<M>& after,
                                   FieldsDiffer  fields_differ) {
    const std::set<int> target_set =
        restore_touched_indices(entry, before, after, fields_differ);
    if (target_set.empty()) {
        selection.clear_selection();
        return;
    }

    // Through the Selection mutator (the whole-set replace, focus on the
    // earliest touched member): the focus write is the mutator's own, which
    // is what resets the addressed cell (Selection::seat_focus) — a restore
    // is not a marker press, so the restored focus rests on its payload (no
    // entry names a cell, restore_history_entry's tail). The mutator's two
    // clears are the
    // ones sanitize already made, and its top-strip damage is inside the
    // restore's whole-window repaint.
    const int focus = *target_set.begin();
    selection.replace_selection(std::move(target_set), focus);
}

}  // namespace

void Undo::apply_post_restore_rules_warp(const UndoEntry& entry,
                                         const std::vector<GuiWarpMarker>& before) {
    // The row equality basis is the shared enumeration at the head of this
    // file, which the net-zero pop reads too.
    apply_post_restore_rules_impl(
        selection, entry, before, app.warpmarkers.markers(),
        warp_row_fields_differ);
}

void Undo::apply_post_restore_rules_phase_reset(
        const UndoEntry& entry,
        const std::vector<GuiPhaseResetMarker>& before) {
    // The row equality basis is the shared enumeration at the head of this
    // file (the warp twin's rule verbatim).
    apply_post_restore_rules_impl(
        selection, entry, before,
        app.phaseresetmarkers.markers(),
        phase_reset_row_fields_differ);
}

// True when do_undo / do_redo would actually act — the authoritative guard for
// both, run on the source stack. Two ways a step is a silent no-op:
//   - empty source stack;
//   - the top entry's TARGET tab is currently read-only. When the ACTIVE tab
//     is read-only Ctrl+Z / Ctrl+Shift+Z is already dropped at the keyboard gate
//     (read_only_key_blocked); this catches the remaining cross-tab path — the
//     active tab writable but the top entry targeting the OTHER, locked tab.
//     Read-only is a reversible per-tab toggle, so honored-ness is decided by
//     the target tab's state now, not when the action was recorded.
// Each bail leaves the entry on the stack and the view unchanged, so unlocking
// the tab makes the history reachable again with nothing lost.
//
// THE TEST ITSELF LIVES OUT AT history_step_actionable (app_state.h) and this
// delegates to it, because the Undo / Redo keys (their enabled bits, the
// KEYS section's) must GREY on
// exactly the fact these guards refuse on — one predicate, two readers, no way
// for the face and the action to disagree. The rationale above stays here,
// where the guard is run.
bool Undo::history_entry_actionable(const std::vector<UndoEntry>& stack) const {
    return history_step_actionable(app, stack);
}

// THE MAP THE LANE IS PAINTED THROUGH (render.h's FlagWidthMotions, A MOVE):
// in target view the warp column's store and the engine block build the time
// map every place is painted through (target_view_warp_frame_map_cached, its
// hash the map's identity); 0 off target view. Read by the walk at its head
// and at its last step (restore_history_entry's re-aim of the walk's Moves).
namespace {
// THE ROW A RESTORED MARKER WAS BEFORE THE RESTORE (Undo::
// restored_focus_stood's term, the rule at its declaration, undo.h): the
// index in `before` of the row that is `after[t]`'s marker, or -1 where
// that marker did not exist or cannot be told.
template <class M, class FieldsDiffer>
int restored_row_before(const std::vector<int>& hint_before,
                        const std::vector<int>& hint_after,
                        const std::vector<M>& before,
                        const std::vector<M>& after, int t,
                        FieldsDiffer fields_differ) {
    const int nb = static_cast<int>(before.size());
    const int na = static_cast<int>(after.size());
    if (t < 0 || t >= na) return -1;
    if (!hint_before.empty() || !hint_after.empty()) {
        if (hint_before.size() != hint_after.size()) return -1;
        for (std::size_t k = 0; k < hint_after.size(); ++k)
            if (hint_after[k] == t)
                return hint_before[k] >= 0 && hint_before[k] < nb
                           ? hint_before[k]
                           : -1;
        return -1;
    }
    if (nb != na) return -1;
    std::vector<char> used(after.size(), 0);
    std::vector<int> left;
    for (int b = 0; b < nb; ++b) {
        bool matched = false;
        for (int a = 0; a < na; ++a) {
            if (used[static_cast<std::size_t>(a)] ||
                fields_differ(after[static_cast<std::size_t>(a)],
                              before[static_cast<std::size_t>(b)]))
                continue;
            used[static_cast<std::size_t>(a)] = 1;
            matched = true;
            break;
        }
        if (!matched) left.push_back(b);
    }
    if (left.size() == 1) return left.front();
    for (const int b : left)
        if (before[static_cast<std::size_t>(b)].time_frame ==
            after[static_cast<std::size_t>(t)].time_frame)
            return b;
    return -1;
}

// THE MARKERS THE PLAYHEAD STOOD ON, CARRIED ACROSS ONE STEP OF A WALK
// (Undo::WalkRecord::stood, walk_history's THE CAMERA ONCE; the forward twin
// of restored_row_before, on the same three arms): each row of `before`
// whose frame is one of `stood` is traced to its row in `after`, and `stood`
// becomes those rows' frames there — BY THE STEP'S IDENTITY HINTS where they
// pair one for one and name the row (a drag, a nudge, the hand's held
// marker); else THE AFTER-ROW EQUAL TO IT, field for field (a row the step
// left as it was, its frame with it); else, the counts equal, THE ONE
// AFTER-ROW NO BEFORE-ROW EQUALS where the row is the one before-row no
// after-row equals (a rewrite in place: a tempo step, Disable, Toggle
// Inherit, a label, a typed position), or among several the one on its
// frame. A ROW THE STEP REMOVED IS DROPPED (a drop's undo, a delete's redo):
// no marker stands for it after.
template <class M, class FieldsDiffer>
void carry_stood_frames(std::vector<int64_t>& stood,
                        const std::vector<int>& hint_before,
                        const std::vector<int>& hint_after,
                        const std::vector<M>& before,
                        const std::vector<M>& after,
                        FieldsDiffer fields_differ) {
    if (stood.empty()) return;
    const int nb = static_cast<int>(before.size());
    const int na = static_cast<int>(after.size());
    std::vector<char> used(after.size(), 0);
    std::vector<int>  equal_of(before.size(), -1);
    int left_before = 0;
    for (int b = 0; b < nb; ++b) {
        for (int a = 0; a < na; ++a) {
            if (used[static_cast<std::size_t>(a)] ||
                fields_differ(after[static_cast<std::size_t>(a)],
                              before[static_cast<std::size_t>(b)]))
                continue;
            used[static_cast<std::size_t>(a)]     = 1;
            equal_of[static_cast<std::size_t>(b)] = a;
            break;
        }
        if (equal_of[static_cast<std::size_t>(b)] < 0) ++left_before;
    }
    std::vector<int> left_after;
    for (int a = 0; a < na; ++a)
        if (!used[static_cast<std::size_t>(a)]) left_after.push_back(a);
    const bool hinted =
        !hint_before.empty() && hint_before.size() == hint_after.size();
    std::vector<int64_t> carried;
    for (int b = 0; b < nb; ++b) {
        const int64_t frame = before[static_cast<std::size_t>(b)].time_frame;
        if (std::find(stood.begin(), stood.end(), frame) == stood.end())
            continue;
        int a = -1;
        if (hinted)
            for (std::size_t k = 0; k < hint_before.size(); ++k)
                if (hint_before[k] == b) a = hint_after[k];
        if (a < 0 || a >= na) a = equal_of[static_cast<std::size_t>(b)];
        if (a < 0 && nb == na) {
            if (left_before == 1 && left_after.size() == 1) {
                a = left_after.front();
            } else {
                for (const int la : left_after)
                    if (after[static_cast<std::size_t>(la)].time_frame ==
                        frame) {
                        a = la;
                        break;
                    }
            }
        }
        if (a >= 0 && a < na)
            carried.push_back(after[static_cast<std::size_t>(a)].time_frame);
    }
    stood = std::move(carried);
}

// THE PLACES A STEP EMPTIED IN ONE STORE (RestoreHead::emptied_frames, its
// one use): the authored frames `before` holds and `after` does not, counted
// row for row (a frame two rows stood on and one still stands on is one
// place emptied). Both stores are in time order (the stores' own invariant,
// reorder_markers_by_time), so one pass pairs them: a before-row is spent on
// the first after-row of its frame not yet spent, and what finds none is a
// place the step took a marker from. A PLACE, NOT AN IDENTITY: which row of
// a coincident group went is not asked, the camera's subject being where a
// marker left. A row the step MOVED answers with the frame it left (a
// whole-store rewrite's undo); a step that only rewrote rows in place, or
// only added some, answers nothing.
template <class M>
std::vector<int64_t> frames_emptied(const std::vector<M>& before,
                                    const std::vector<M>& after) {
    std::vector<int64_t> emptied;
    std::size_t a = 0;
    for (const M& b : before) {
        while (a < after.size() && after[a].time_frame < b.time_frame) ++a;
        if (a < after.size() && after[a].time_frame == b.time_frame) {
            ++a;
            continue;
        }
        emptied.push_back(b.time_frame);
    }
    return emptied;
}
}  // namespace

std::vector<int64_t> Undo::frames_under_playhead(char column) const {
    std::vector<int64_t> stood;
    const auto ask = [&](int64_t frame) {
        if (clamp_playhead_to_live_domain(
                source_frame_to_active_domain(app, viewport.audio, frame),
                app, viewport.audio) == app.playhead_cursor_sample)
            stood.push_back(frame);
    };
    if (column == 'P')
        for (const GuiPhaseResetMarker& m : app.phaseresetmarkers.markers())
            ask(m.time_frame);
    else
        for (const GuiWarpMarker& m : app.warpmarkers.markers())
            ask(m.time_frame);
    return stood;
}

bool Undo::restored_focus_stood(
        const std::vector<GuiWarpMarker>& before_w,
        const std::vector<GuiPhaseResetMarker>& before_t,
        const std::vector<int>& hint_before,
        const std::vector<int>& hint_after,
        const std::vector<int64_t>& stood) const {
    if (app.selected_markers.size() != 1 || stood.empty()) return false;
    const int t = *app.selected_markers.begin();
    int64_t frame = 0;
    if (app.active_markers_view == 'P') {
        const int b = restored_row_before(
            hint_before, hint_after, before_t,
            app.phaseresetmarkers.markers(), t,
            phase_reset_row_fields_differ);
        if (b < 0) return false;
        frame = before_t[static_cast<std::size_t>(b)].time_frame;
    } else {
        const int b = restored_row_before(
            hint_before, hint_after, before_w, app.warpmarkers.markers(), t,
            warp_row_fields_differ);
        if (b < 0) return false;
        frame = before_w[static_cast<std::size_t>(b)].time_frame;
    }
    return std::find(stood.begin(), stood.end(), frame) != stood.end();
}

static uint64_t restore_map_hash(const AppState& app, const GuiAudio& audio) {
    if (app.active_audio_view != 'T') return 0;
    return target_view_warp_frame_map_cached(
               app, audio.sample_rate(),
               static_cast<long>(audio.total_frames()))
        .hash;
}

// THE WALK'S RECORD (walk_history below, which writes it at the walk's head
// and before each step): what the walk's head read, for the presentation
// the walk asks once, and the walk's place.
struct Undo::WalkRecord {
    // THE PICTURE BEFORE THE WALK: the tab and the audio view (the slide's
    // ends) and the map the lane was painted through.
    char              tab0  = 'A';
    char              view0 = 'S';
    uint64_t          map0 = 0;
    // AND WHAT THE WALK'S ONE CAMERA DECIDES ON (walk_history's THE CAMERA
    // ONCE), read at the head: the camera (its landing where a flight stood,
    // the act's seat) and the hold bit, which the last step seats back where
    // the walk ends in `tab0` and `view0`; the cursor and the item basis as
    // painted, the singleton's held column's pair.
    GuiCameraPose     pose0{};
    bool              hold0 = false;
    int64_t           cursor0 = 0;
    ItemViewportBasis painted0{};
    // AND THE MARKERS THE PLAYHEAD STOOD ON BEFORE THE WALK, CARRIED TO
    // THE STEP RUNNING (Undo::restored_focus_stood's `stood`, for the walk's
    // last step): read at the head as the frames of the rows of the walk's
    // last entry's store (`stood_column`, its op_mode) whose landed image is
    // the cursor, and THEN CARRIED ACROSS EVERY STEP BEFORE THE LAST BY THAT
    // STEP'S OWN PAIRING (carry_stood_frames: its entry's identity hints,
    // an equal row, a rewrite in place), so at the last step they are those
    // same markers' frames in the stores that step restores over — a marker
    // an earlier step of the walk moved is still that marker, and another
    // marker's edit between two of its own does not lose it. `single`: a
    // walk of one step, the single press's own act, reads its own head.
    std::vector<int64_t> stood;
    char                 stood_column = 'W';
    bool                 single = false;
    // THE FLAGS' MOTIONS ASKED AT THE HEAD (the pairing across the walk's
    // two ends), HELD OUT OF THE LANE WHILE THE WALK RUNS: each step's
    // selection rebuilds the pass, and a pass spends a Move whose key it does
    // not lay out (place_moving_cues: the marker an intermediate step has not
    // yet put at its destination), lands an exit whose frame has no place on
    // its camera (lay_exits) and spends every ask (an ask it does not lay out
    // lapses). So the head takes its own records out of the motions —
    // `moves`, `exits` and `asks`, the head's act's — and the last step seats
    // them back, after the last stores' writes and ahead of the pass its own
    // selection writes rebuild, exactly as the head asked them. An earlier
    // act's records stay in the motions and meet each step's pass as they
    // would meet as many single presses'. Or the lane's outgoing flags for
    // its switch at the end.
    bool                                 flags_asked = false;
    std::vector<FlagWidthMotions::Move>  moves;
    std::vector<FlagWidthMotions::Exit>  exits;
    std::vector<FlagWidthMotions::Ask>   asks;
    std::shared_ptr<FlagLaneInk> lane0;
    // THE STEP RUNNING IS THE WALK'S LAST: the presentation's seat and the
    // camera's one decision.
    bool last  = false;
};

// Direction-parameterized restore core shared by do_undo / do_redo, making the
// two symmetric by construction. Pops the top entry of `from`, records the
// live-state counter-entry onto `to`, and applies the common restore body;
// saved_distance moves by `saved_distance_delta` (+1 undo, −1 redo). The caller
// has already run history_entry_actionable on `from`.
void Undo::restore_history_entry(std::vector<UndoEntry>& from,
                                 std::vector<UndoEntry>& to,
                                 int saved_distance_delta,
                                 WalkRecord* walk) {
    playback_lifecycle.stop_playback_if_playing();
    // THE PICTURE BEFORE THE RESTORE (read_restore_head), ahead of every
    // write this restore makes: the view, and the playhead as painted for
    // the singleton's held column. A WALK'S last step decides against the
    // picture read at the walk's head instead (WalkRecord, walk_history's
    // THE CAMERA ONCE), and no earlier step holds at all.
    RestoreHead head = read_restore_head();
    const char tab_before_restore        = head.tab;
    const char audio_view_before_restore = head.audio_view;
    UndoEntry entry = std::move(from.back());
    from.pop_back();
    // A restore rewrites BOTH stack tops, so it invalidates the coalesce stamp for
    // the same reason a push does (see coalesce_gesture): the entry the stamp named
    // is no longer the one a later tap would merge into. Neither do_undo nor
    // do_redo is a coalescing route, so this only ever removes a stale merge.
    last_gesture_kind_ = GestureKind::None;

    // THE RESTORE'S SLIDE (architect 2026-12-04, his "yes" to a tab or an
    // audio-view switch made by an undo or a redo sliding as the pair's own
    // key does; canvas_scroll.h's THE SLIDE, WHICH SWITCHES SLIDE): a step
    // that crosses the tab slides horizontally, one that crosses the audio
    // view alone vertically, and A STEP THAT CROSSES BOTH IS ONE SLIDE, THE
    // TAB'S (the view arrives inside its panel). Asked at the tail, after
    // every write. A SLIDE IN FLIGHT AT THE HEAD IS LANDED AT ONCE (THE
    // SLIDE's WHAT LANDS IT: the restore changes the picture by another road)
    // — EXCEPT where this step's own slide runs on the flying slide's axis:
    // there it is the pair's second switch mid-slide, and the tail's ask
    // TURNS the flying slide with its velocity, as a second press of the
    // pair's key does (start_canvas_slide's turn). A WALK lands or keeps a
    // flying slide once, at its head, and asks its one slide at its last
    // step, by the walk's net crossing (walk_history).
    const bool restore_crosses_tab  = entry.tab != tab_before_restore;
    const bool restore_crosses_view =
        entry.audio_view != audio_view_before_restore;
    const bool restore_turns_slide =
        app.canvas_slide.live &&
        (restore_crosses_tab
             ? app.canvas_slide.axis == GuiSlideAxis::Horizontal
             : restore_crosses_view &&
                   app.canvas_slide.axis == GuiSlideAxis::Vertical);
    if (walk == nullptr && !restore_turns_slide) land_canvas_slide(viewport);

    // Counter-entry captured from live state so the opposite direction can
    // reverse this restore. Same carry-everywhere field list the push_undo_*
    // helpers use, so every entry round-trips identically.
    UndoEntry counter;
    counter.snapshot            = app.warpmarkers.markers();
    counter.phase_reset_snapshot = app.phaseresetmarkers.markers();
    counter.settings            = capture_current_settings(app);
    counter.op_mode             = entry.op_mode;
    counter.landing_column      = entry.landing_column;
    counter.tab                 = entry.tab;
    // The three context tags travel VERBATIM onto the counter rather than being
    // re-captured from live state: they describe the OP, and the counter is the
    // same op in the opposite direction, so redoing it must land the same
    // view undoing it did (UndoEntry, app_state.h).
    counter.audio_view          = entry.audio_view;
    // THE COUNTER NEEDS NO ITER STRIP OF ITS OWN, though it is built from the
    // LIVE stores and not from a push helper: a bracket exists only while grid
    // iterations is lit, and while it is lit history_step_actionable is false,
    // so neither do_undo nor do_redo can reach this body with one standing
    // (architect 2026-09-10 — the lock, app_state.h's authoring_locked). Said
    // here rather than defended with a fifth call, so the reason travels with
    // the one entry builder that is not a push.
    // The touched-set identity hints SWAP coordinate spaces on the counter: the
    // counter's snapshot is the op's after-state, so the rows touched by a
    // restore of the counter (= redoing this op) are entry.touched_live, and the
    // rows live when the counter was pushed (this entry's snapshot state) are
    // entry.touched_snapshot. Empty stays empty (hint-less producers).
    counter.touched_snapshot    = entry.touched_live;
    counter.touched_live        = entry.touched_snapshot;
    std::vector<GuiWarpMarker>       before_w = counter.snapshot;
    std::vector<GuiPhaseResetMarker> before_t = counter.phase_reset_snapshot;

    to.push_back(std::move(counter));
    // No kCap trim here: each restore moves one entry between the stacks (`from`
    // popped above, `to` pushed here), and push — the only operation that grows
    // the total — clears the redo stack and caps the undo stack. So
    // undo_stack.size() + redo_stack.size() never exceeds kCap and the
    // destination cannot overflow.
    if (app.history.saved_valid) app.history.saved_distance += saved_distance_delta;

    // -- THE VIEW, ALL THREE AXES, EACH THROUGH ITS OWN OWNER ---------------
    //
    // A restore puts the reader back in the view the op LANDED in (the rule and
    // its one exception, the phase-reset pastes' restamp, are at
    // UndoEntry, app_state.h), and the view has
    // THREE axes, not two (architect bug report 2026-08-28; the field list and
    // the defect the third one closes are at UndoEntry, app_state.h). Each is
    // written by the chokepoint that owns it — the same body its own key runs —
    // so every invariant those three carry arrives by construction rather than
    // being re-spelled here: the tab's band swap and coincidence auto-select,
    // the S/T domain translation of playhead and viewport with its target-view
    // entry gate and its flag-editor teardown, the column's selection clear.
    //
    // THE ORDER IS TAB, DATA, COLUMN, SELECTION, AUDIO VIEW for every entry,
    // whichever column it lands in:
    // both columns pair with both audio views, so the column write never waits
    // on the audio view (the reason is at the column write below). Every step
    // of it is decided rather than chosen:
    //   * THE TAB FIRST, because the S/T switch treats the two tabs
    //     DIFFERENTLY: both cameras take its one anchor (THE ANCHOR,
    //     switch_active_audio_view_to: the playhead's column where it is on
    //     screen, the painted center's off it), but only the ACTIVE tab's
    //     playhead is re-expressed onto a focused marker it rests on and only
    //     its camera is settled by the chokepoint, while the parked tab's
    //     playhead is translated alone and its stored start written for its
    //     own restore to settle. Running the switch first would hand the
    //     careful half to the tab the restore is about to leave.
    //   * THE DATA BEFORE THE AUDIO VIEW: THE TRANSLATION MUST READ THE MAP THE
    //     ENTRY RESTORES, NOT THE ONE IT REPLACES. The S/T switch builds its
    //     warp frame map out of the LIVE markers and the LIVE engine block and
    //     translates the playhead and both tabs' viewports through it, so a
    //     switch run ahead of the swap mints the destination domain's numbers
    //     under a map the restore is about to throw away: undoing a load in
    //     place that moved the `scale`, in target view, would translate under
    //     the POST-load scale and read the result under the PRE-load one,
    //     carrying the
    //     playhead and the camera off the instant they stood on. While the
    //     swap lands, the view standing over it sees a MAP CHANGE, which is a
    //     shape the product already owns (the re-land below); the domain flip
    //     is a separate act and runs after it, on the finished map.
    //   * THE COLUMN AFTER THE DATA, freely: its selection clear's stem and
    //     flag damage need not resolve against the LEAVING column's painted
    //     pixels, because this body's tail invalidates the whole waveform area
    //     and re-renders the plate synchronously either way.
    //   * THE SELECTION SETTLED BEFORE THE AUDIO VIEW, because the switch
    //     ASKS WHETHER THE PLAYHEAD RESTS ON THE FOCUS, and re-expresses it
    //     there, through the store — an INDEX into the
    //     marker vector — so it has to read the selection the entry restores
    //     against the vector the entry restores. The post-restore rules and
    //     their sanitize are what settle it, so they move up with the column
    //     they are mode-bound to; a 'W' or 'P' entry that shortens its column
    //     would otherwise hand the switch an index naming another marker.
    //   * THEN the audio view, and then the visual tail, which lands and frames
    //     in the domain the restore ends in.
    // ACCEPTED COST: the tab switch renders a plate of the pre-restore state
    // that the data swap then re-renders, and the column and audio-view
    // switches kick once more each — one keystroke's worth of synchronous plate
    // work, the bill `t` and the tab switch already pay. What is NOT acceptable is a
    // PREVIEW dispatched against a state this same restore replaces, and that
    // is what the data-first order closes: the audio view's target readiness
    // ask (GuiTargetRender::ensure_ready, at the tail of
    // switch_active_audio_view_to) reads the restored map, so the tail's
    // own unconditional trigger() is a same-state re-derive rather than a
    // correction of one.
    if (entry.tab != app.active_tab_view) {
        active_views.switch_active_tab_view_to(entry.tab);
    }

    // THE PLAYHEAD'S OWN MUSICAL INSTANT (playhead_instant), read while the
    // OLD map still stands — the subject of the map-change re-land below.
    // RE-READ after the tab switch, which restores the entering tab's own
    // cursor, and before the swap that rebuilds the map under it.
    head.instant = playhead_instant();
    // AND THE MARKERS OF THE ENTRY'S OWN STORE THE PLAYHEAD STANDS ON
    // (RestoreHead::stood_frames), here for the same reason: the cursor is
    // the entered tab's, and the map it was landed under still stands.
    head.stood_frames = frames_under_playhead(entry.op_mode);

    // THE COLUMN'S SWITCH (architect 2026-12-04, of an undo or a redo that
    // enters the other column: "it should happen all at once at the
    // animation, just like the column switch, except ... the markers that are
    // affected be highlighted"; render.h's FlagWidthMotions, THE COLUMN'S
    // SWITCH; capture_flag_lane / ask_flag_lane, app_state.h): A STEP THAT
    // SWITCHES THE MARKER COLUMN AND NEITHER THE TAB NOR THE AUDIO VIEW takes
    // the pair's key's motion — the outgoing column's flags collapse as the
    // incoming column's expand, in unison, the restored markers among the
    // incoming flags, selected by the post-restore rules below, on the one
    // motion. All three terms read the entry against the view this body
    // found (the tab switch above runs only where its term is false). The
    // outgoing flags are captured HERE, as the last pass painted them, ahead
    // of every write below that rebuilds the pass (the stores' swap, the
    // column's write, the selection's); the motion is asked at the tail,
    // after the land and the camera, ahead of the kick. Where the term is
    // false no copy is made and nothing is asked: a step that also switches
    // the tab or the audio view lands every record at its switch, and its
    // slide carries the entered column whole (THE RESTORE'S SLIDE, above;
    // nothing enters during a switch of picture). A WALK captures the lane
    // once, at its head, and asks it at its last step (walk_history).
    const bool lane_switch =
        walk == nullptr &&
        entry.landing_column != app.active_markers_view &&
        entry.tab == tab_before_restore &&
        entry.audio_view == audio_view_before_restore;
    const std::shared_ptr<FlagLaneInk> lane_outgoing =
        lane_switch ? capture_flag_lane(app) : nullptr;

    // Restore engine settings before the marker swap. Every entry gets its
    // settings field populated from app at push time (carry-everywhere), so the
    // restore is a no-op for marker-only ops; a load in place's entry gets the
    // pre-load settings restored here.
    app.engine_settings    = std::move(entry.settings.engine_settings);

    // BOTH columns are assigned on EVERY entry — an undo entry carries
    // the full set, so a 'W' entry restores a byte-identical phase-reset
    // vector — and the assigns are unconditional: a
    // field-only restore (a disabled toggle, a tempo, a label) moves no row but
    // must still land its values, and markers_mut's generation bump reports it
    // either way. No row-identity comparison rides these replaces.
    app.warpmarkers.markers_mut()    = std::move(entry.snapshot);
    app.phaseresetmarkers.markers_mut() = std::move(entry.phase_reset_snapshot);

    // THE HELD MARKER THE STEP LEFT AS IT WAS (RestoreHead::held_unwritten;
    // architect 2026-12-24): the entry hints ONE warp row on both sides and
    // that row is equal, field for field, before and after the step. Only
    // the two sideways gestures of target view push such an entry (the
    // hints' reason (c), restore_touched_indices: the hand held one marker
    // and the governor's row was written); every other hinted row is one
    // its entry changed. The visual tail reads it under the hold posture.
    if (entry.op_mode == 'W' && entry.touched_snapshot.size() == 1 &&
        entry.touched_live.size() == 1) {
        const std::vector<GuiWarpMarker>& after_w = app.warpmarkers.markers();
        const int a = entry.touched_snapshot.front();
        const int b = entry.touched_live.front();
        head.held_unwritten =
            a >= 0 && a < static_cast<int>(after_w.size()) && b >= 0 &&
            b < static_cast<int>(before_w.size()) &&
            !warp_row_fields_differ(before_w[static_cast<std::size_t>(b)],
                                    after_w[static_cast<std::size_t>(a)]);
    }

    // THE MARKERS THE PLAYHEAD STOOD ON BEFORE A WALK, CARRIED ACROSS THIS
    // STEP (WalkRecord::stood; carry_stood_frames): a step before the
    // walk's last, in the tab the walk began in (another tab's step writes
    // another tab's stores), the column's store before the step against the
    // one just restored, the entry's hints where its store is that column.
    if (walk != nullptr && !walk->single && !walk->last &&
        entry.tab == walk->tab0) {
        static const std::vector<int> kNoHint;
        const bool own = entry.op_mode == walk->stood_column;
        const std::vector<int>& hint_before =
            own ? entry.touched_live : kNoHint;
        const std::vector<int>& hint_after =
            own ? entry.touched_snapshot : kNoHint;
        if (walk->stood_column == 'P')
            carry_stood_frames(walk->stood, hint_before, hint_after, before_t,
                               app.phaseresetmarkers.markers(),
                               phase_reset_row_fields_differ);
        else
            carry_stood_frames(walk->stood, hint_before, hint_after, before_w,
                               app.warpmarkers.markers(),
                               warp_row_fields_differ);
    }

    // THE FLAGS' MOTIONS (architect 2026-12-04; FlagWidthMotions, render.h,
    // the rule; ask_flag_restore, app_state.h, the pairing): the active
    // column's store before the step against the one just restored, its rows
    // paired by the entry's identity hints first — a moved row SLIDES (A
    // MOVE), a removed one EXITS, an added one ENTERS, in unison, a rewrite
    // in place left to the pass's resize — asked HERE, after both stores'
    // writes, whose generations it records, and ahead of the column's and
    // the selection's writes below, whose rebuild replaces the pass an exit
    // is captured from. The hints are the entry's store's (op_mode), the
    // column shown under the gate. The Moves' basis: the map the flags are
    // painted through (act_painted_target_map) and the item basis read at
    // this body's head,
    // the pixels the user saw (head.painted), and the live map their
    // committed places are painted through (A MOVE UNDER A MAP CHANGE,
    // below). Where the step's
    // camera flies, every motion asked here runs beside the flight
    // (canvas_scroll.h's THE LADDER; the held column's Move, the singleton
    // arm's below, on the flight's own share) — AND WHERE THE STEP CHANGES
    // THE MAP a camera its tail moves rides the map's
    // blend, one motion on one share, and every motion asked here runs with
    // both (architect 2026-12-25; canvas_scroll.h's THE LADDER, THE CAMERA
    // RIDES THE BLEND). A STEP THAT SWITCHES
    // THE PICTURE ASKS NOTHING HERE: the tab (switched above), the column or
    // the audio view (switched below, each switch landing every record) —
    // nothing enters after a switch of picture (architect 2026-12-04); a
    // switch of the column alone moves the whole lane instead (THE COLUMN'S
    // SWITCH, above), its restored markers among the incoming flags with no
    // motion of their own.
    // A WALK ASKS ONCE, AT ITS HEAD (walk_history: the pairing across its two
    // ends), and nothing here a step; at its last step, after the last
    // stores' writes, the motions take the stores' generations the walk
    // left, its enters are asked again of the pass the selection's writes
    // below rebuild, and WHERE THE WALK CHANGED THE MAP the lane is painted
    // through, its Moves — asked at the head from the map as painted to the
    // map the head's decisions read (walk_history's THE MOVES' TWO MAPS) —
    // are RE-AIMED at their committed places on the map
    // the walk lands on (frame_to_paint_sample on the live map, the end the
    // single step's to_map gives), so they run in unison with the map's
    // blend as the single step's do, or land with it at the act's end where
    // the blend does not run (canvas_scroll.h's THE MAP'S BLEND,
    // GuiInputHandler::settle_map_blend). The re-aim moves the spring's end
    // alone (the pending one where a running Move went on): nothing has
    // stepped since the head asked. THE SAME UNDER A CAMERA THE WALK'S ONE
    // DECISION MOVED (architect 2026-12-25: that camera rides the walk's
    // last map's blend, canvas_scroll.h's THE CAMERA RIDES THE BLEND): the
    // head's starts and these ends are places of the displayed domain,
    // which no camera enters, and the motion's first frame is drawn from
    // the camera shown, so each Move leaves from the x its flag was painted
    // at before the walk, as the plate does; the head's painted basis gives
    // the held column's x, and a held Move rides the flight's share.
    if (walk != nullptr) {
        if (walk->last && walk->flags_asked) {
            FlagWidthMotions& m = app.flag_widths;
            m.warp_generation  = app.warpmarkers.generation();
            m.phase_generation = app.phaseresetmarkers.generation();
            m.moves.insert(m.moves.end(), walk->moves.begin(),
                           walk->moves.end());
            m.exits.insert(m.exits.end(), walk->exits.begin(),
                           walk->exits.end());
            m.asked.insert(m.asked.end(), walk->asks.begin(),
                           walk->asks.end());
            if (restore_map_hash(app, viewport.audio) != walk->map0) {
                const std::vector<WarpFrameMapSegment>& live =
                    live_warp_frame_map(app, viewport.audio);
                for (FlagWidthMotions::Move& mv : m.moves) {
                    if (mv.act != m.act) continue;
                    const double to = frame_to_paint_sample(
                        static_cast<double>(mv.key.frame),
                        live.empty() ? nullptr : &live);
                    if (mv.spring.pending) mv.spring.pending_position = to;
                    else                   mv.spring.final_position   = to;
                }
            }
        }
    } else if (app.active_tab_view == tab_before_restore &&
        entry.landing_column == app.active_markers_view &&
        entry.audio_view == app.active_audio_view) {
        static const std::vector<int> kNoHint;
        const bool own = entry.op_mode == app.active_markers_view;
        const std::vector<int>& hint_before = own ? entry.touched_live : kNoHint;
        const std::vector<int>& hint_after =
            own ? entry.touched_snapshot : kNoHint;
        const std::vector<WarpFrameMapSegment>& dmap =
            act_painted_target_map(app, viewport.audio);
        FlagMoveBasis basis;
        // A MOVE UNDER A MAP CHANGE (canvas_scroll.h's THE MAP'S BLEND): where
        // the step changes the map the lane is painted through (target view:
        // a warp row's place or tempo, the scale), a moved row runs from its
        // place on the map as painted (`map`, act_painted_target_map: the
        // blend's own start, so where the act met a running blend the flag
        // and the plate leave from one picture) to its committed place on the
        // live map (`to_map`), in unison with the map's blend, which lays
        // every other flag, the enters' and the exits' records among them,
        // ALSO UNDER A CAMERA THIS STEP'S TAIL MOVES, which rides the blend
        // (both places are the displayed domain's, and the first frame's
        // camera is the camera shown: the flag leaves from where it was
        // painted);
        // where a term refuses the blend the act's end lands the Moves with
        // the map (GuiInputHandler::settle_map_blend). Unchanged, the two
        // maps paint alike.
        const std::vector<WarpFrameMapSegment>* live_map = nullptr;
        if (app.active_audio_view == 'T') {
            const std::vector<WarpFrameMapSegment>& live =
                live_warp_frame_map(app, viewport.audio);
            if (!live.empty()) live_map = &live;
        }
        basis.map      = dmap.empty() ? nullptr : &dmap;
        basis.to_map   = live_map;
        basis.change   = head.painted.spp / 4.0;
        basis.vp_start = head.painted.vp_start;
        basis.spp      = head.painted.spp;
        basis.origin   = head.painted.lattice_origin;
        if (app.active_markers_view == 'P')
            ask_flag_restore(app, before_t, app.phaseresetmarkers.markers(),
                             phase_reset_row_fields_differ, hint_before,
                             hint_after, basis);
        else
            ask_flag_restore(app, before_w, app.warpmarkers.markers(),
                             warp_row_fields_differ, hint_before, hint_after,
                             basis);
    }

    // THE MAP-CHANGE RE-LAND (reland_playhead_on, the rule at its
    // definition): the cursor carried across the re-warp to the instant read
    // above, so the audio-view switch below — and the visual tail after it —
    // start from the instant the user stood on.
    reland_playhead_on(head.instant);

    // THE W/P RESTORE, through the `p` chokepoint's own writer
    // (GuiActiveViews::switch_active_markers_view_to, which Undo reaches like
    // the tab's — the column switch's selection clear and the seated pinch's
    // anchor clear are that helper's, not a hand-kept copy of it).
    // THE COLUMN WRITTEN IS THE ENTRY'S LANDING COLUMN, never its op_mode
    // (UndoEntry::landing_column, app_state.h, which carries the split and its
    // inventory), and the lamp's verdict reads the same tag.
    //
    // EVERY ENTRY TAKES ITS COLUMN FIRST AND ITS AUDIO VIEW AFTER (below),
    // whichever column it names: both columns pair with both audio views
    // (architect 2026-10-12, S+P's return), so the writer refuses no column
    // for the audio view standing.
    active_views.switch_active_markers_view_to(entry.landing_column);

    // THE POST-RESTORE SELECTION (apply_post_restore_selection, the rule at
    // its definition): the rows the entry touched in its store, where that
    // store is the column shown — settled here, ahead of the audio-view
    // switch, so the switch reads a SETTLED selection (the order above).
    apply_post_restore_selection(entry, before_w, before_t);
    // DID THIS STEP ACT ON THE MARKER THE PLAYHEAD STOOD ON
    // (restored_focus_stood, the predicate's one statement, undo.h): asked
    // on the selection just settled, the tail's term for the hold posture.
    // A WALK OF SEVERAL STEPS asks it once, at its last step, AS THE SINGLE
    // PRESS ASKS IT — this step's own stores and hints — OF THE MARKERS THE
    // PLAYHEAD STOOD ON BEFORE THE WALK, carried to this step
    // (WalkRecord::stood): did the walk end on the marker he was standing
    // on, whatever other markers its earlier steps restored on the way. A
    // walk of one step is the single press.
    if (walk == nullptr || walk->single || walk->last) {
        static const std::vector<int> kNone;
        const bool own = entry.op_mode == app.active_markers_view;
        const bool walked = walk != nullptr && !walk->single;
        head.focus_stood = restored_focus_stood(
            before_w, before_t, own ? entry.touched_live : kNone,
            own ? entry.touched_snapshot : kNone,
            walked ? walk->stood : head.stood_frames);
        // THE PLACES THIS STEP EMPTIED IN THE COLUMN SHOWN
        // (RestoreHead::emptied_frames; architect 2026-12-30): asked where
        // the tail decides its camera (a single press, a walk's last step),
        // of the step's own store where that store is the column shown —
        // the rows of another column have no place in this lane. The tail's
        // NO MARKER arm reads them, where the step selected nothing.
        if (own)
            head.emptied_frames =
                entry.op_mode == 'P'
                    ? frames_emptied(before_t, app.phaseresetmarkers.markers())
                    : frames_emptied(before_w, app.warpmarkers.markers());
    }

    // THE S/T RESTORE, through the set-to spelling of the `t` chokepoint (the
    // contract is at its declaration, input_handler.h). Unconditional like the
    // tab restore above — every entry carries the view it was made in
    // just as it carries the tab — and the chokepoint's own same-view early
    // return is what makes that free. It is BEST-EFFORT in exactly one direction:
    // entering target view can refuse its validity gate (the tripwire class,
    // unreachable from program-written input, silent on screen,
    // 2026-08-30), and a refusal leaves the audio view where it stands while
    // the rest of the restore proceeds — there is no aborting a restore whose
    // entry is already popped.
    //
    // NO RESTORE SYNTHESIZES A VIEW THE USER WAS NEVER IN. With all three axes
    // recorded, a restore lands the combination the op LANDED in — S+P among
    // the four (architect 2026-10-12) — and never manufactures S+P out of a
    // T+P entry undone from S+W.
    if (input) input->switch_active_audio_view_to(entry.audio_view);

    // THE VISUAL TAIL (restore_visual_tail, the rule at its definition): the
    // land on the restored focus and the camera that brings the restored
    // markers on screen, after the tab / data / column / audio-view restores
    // so it lands in the view the restore ends in, and BEFORE the
    // recompute/invalidate/kick block below so the restore's one sync render
    // covers the final geometry.
    //
    // A WALK DECIDES ITS CAMERA ONCE, AT ITS LAST STEP, AGAINST THE PICTURE
    // BEFORE THE WALK (the rule at walk_history, THE CAMERA ONCE): a step
    // before the last lands the playhead and moves no camera of its own
    // (`decides` false); the last step, where the walk ends in the tab and
    // the audio view it began in, first seats back the camera and the hold
    // bit read at the walk's head (seat_camera_pose: a camera the chokepoint
    // settled there, its memory beside it), and the tail's every term reads
    // the walk's head where the single press reads this step's
    // (`decided_from`) — the view crossed, the cursor and the item basis as
    // painted.
    if (walk != nullptr && walk->last && app.active_tab_view == walk->tab0 &&
        app.active_audio_view == walk->view0) {
        seat_camera_pose(app, walk->pose0);
        app.camera_hold = walk->hold0;
    }
    RestoreHead decided_from = head;
    if (walk != nullptr) {
        decided_from.tab        = walk->tab0;
        decided_from.audio_view = walk->view0;
        decided_from.cursor     = walk->cursor0;
        decided_from.painted    = walk->painted0;
        decided_from.walk_head  = !walk->single;
    }
    restore_visual_tail(decided_from,
                        /*decides=*/walk == nullptr || walk->last);

    // (No entry carries an addressed cell — the iteration bracket is outside
    // the undo domain — so every restore comes to rest on the payload, which
    // is exactly what the selection writes above have already seated, each of
    // them going through Selection::seat_focus. The addressed cell is session
    // state.)

    recompute_dirty();
    viewport.invalidate_waveform_area();
    // THE LANE'S MOTION ASKED (THE COLUMN'S SWITCH, at the capture above):
    // after the column's write, the selection the post-restore rules
    // installed, the audio-view call (which on this road changes nothing)
    // and the land and the camera, so the motion runs over the picture the
    // step ends in; ahead of the kick, whose rebuild lays the incoming flags
    // at the motion's first share. WHERE THE STEP'S CAMERA FLIES (the column
    // is no part of the picture it travels over, GuiCameraPicture), the
    // lane moves beside the flight, and beside the map's blend where the
    // step changed the map (canvas_scroll.h's THE LADDER); where it does
    // not, the lane moves over the standing picture.
    if (lane_switch) ask_flag_lane(app, lane_outgoing);
    else if (walk != nullptr && walk->last && walk->lane0 != nullptr)
        ask_flag_lane(app, walk->lane0);
    // THE RESTORE'S SLIDE ASKED (the rule at its head above): after the
    // switches and every write, so the live panel is the restored picture and
    // the still the last picture presented before the step (no frame paints
    // inside the act). The tab's where the tab changed, else the audio
    // view's; each ask is nothing where its switch left its pair standing (a
    // refused target entry among them), and at once where the slide's own
    // start says so ("Remove animations", a page over the lanes, no audio).
    // A crossed step asked no lane motion above: the slide carries the
    // entered column whole.
    // A WALK ASKS ITS ONE SLIDE AT ITS LAST STEP, by its net crossing: the
    // tab's where the walk ends on another tab, else the audio view's.
    if (input != nullptr && walk == nullptr) {
        if (restore_crosses_tab)
            input->slide_tab_switch(tab_before_restore);
        else
            input->slide_view_switch(audio_view_before_restore);
    } else if (input != nullptr && walk->last) {
        if (app.active_tab_view != walk->tab0)
            input->slide_tab_switch(walk->tab0);
        else
            input->slide_view_switch(walk->view0);
    }
    // One-shot discrete jump: undo/redo restored markers / phase resets /
    // engine settings, changing the displayed plate (the target-view
    // warp_frame_map).
    // The visual tail above may have LANDED the playhead (on the restored focus
    // in either arm) and brought the restored markers on screen through the
    // landing owner (or, a singleton under the hold, held the cursor's column),
    // zooming out for a group that cannot fit; these invalidations
    // and the
    // sync kick cover all of that as well as the marker change. Render it
    // synchronously so the restored markers and the waveform land together. A
    // single keystroke, so bounded — the drag-time async-warp_frame_map policy is about
    // the marker-drag torrent, not discrete events. kick_waveform_sync's damage
    // duplicates invalidate_waveform_area above (harmless); the plain
    // trigger below owns target-buffer freshness when target view is available.
    viewport.kick_waveform_sync();
    // Every entry lands through the visual tail above, on its restored focus
    // in both arms.
    // Unconditional by ruling — rationale at GuiTargetRender::trigger; an
    // undo/redo restoring only normalization-inert state (e.g. a disabled-
    // marker-only restore) stops playback and re-previews through
    // dispatch_render_now's reuse rungs — cache hit, accepted. In source view
    // it marks the preview stale and advances its dirty generation and
    // dispatches nothing (trigger's own gate), so a later entry into target
    // view renders this state. A WALK TRIGGERS ONCE, at its last step: the
    // state it ends in is the one to preview, and its one mark covers every
    // step's write.
    if (walk == nullptr || walk->last) target_render.trigger();
}

// THE PICTURE BEFORE A RESTORE (the struct's contract at its declaration,
// undo.h): the view, and THE PLAYHEAD AS PAINTED for the singleton's held
// column (restore_visual_tail) — the cursor's frame and the ITEM basis the
// last committed frame was painted on (item_viewport_basis, app_state.h —
// the marker nudge's own road; this does not reach the paint handler's
// plate basis, which the waveform-lane playhead step reads). Read ahead of
// every write the restore makes, so the pair describes one painted frame;
// only a singleton under the hold consumes it. And the playhead's instant
// (playhead_instant), which restore_history_entry re-reads after its tab
// switch.
Undo::RestoreHead Undo::read_restore_head() const {
    RestoreHead h;
    h.tab        = app.active_tab_view;
    h.audio_view = app.active_audio_view;
    h.cursor     = app.playhead_cursor_sample;
    h.stood_frames = frames_under_playhead(app.active_markers_view);
    h.painted    = item_viewport_basis(app, viewport.audio);
    h.instant    = playhead_instant();
    return h;
}

// THE PLAYHEAD'S OWN MUSICAL INSTANT, in SOURCE frames, read while the map
// it stands under is the live one — the subject of the map-change re-land
// (reland_playhead_on). active_domain_to_source_frame (warp_frame_map_view.h)
// is the product's one inverse for a bare frame — the identity in source
// view, the memoized target map's inverse in target view — so off target
// view it costs two compares and is read unconditionally.
int64_t Undo::playhead_instant() const {
    return active_domain_to_source_frame(app, viewport.audio,
                                         app.playhead_cursor_sample);
}

// THE MAP-CHANGE RE-LAND, the shape the product already owns for a map
// rebuilt under a STANDING view (the family contract is at the head of
// warpmarkers_ops.cpp) — A TRANSLATION, NOT A MOVEMENT, and on this road
// NOT A SCROLL EITHER (architect 2026-09-22): the writer is
// Viewport::translate_playhead_to, which carries the cursor with no
// keep-visible edge-align. The family's other members take the reseat's
// edge-align; this one does not, because the restore's camera answers to
// the markers it restores and never to the playhead — through the reseat,
// an OFFSCREEN playhead would drag the viewport to where its instant now
// paints, a "random spot" for a target-view undo to land on. TARGET
// VIEW ONLY: in source view the swap changes no domain and the cursor's
// number already names its own instant. It carries the cursor across the
// re-warp, so the restore's audio-view switch after it — and the visual
// tail — start from the instant the user stood on rather than from a number
// the replaced map minted. The subject is the PLAYHEAD's own instant rather
// than a focus's image, for the delete's reason: a restore may leave no
// focus at all (a removal empties the selection), and then this is the
// whole of what happens to the cursor, the camera answering to the places
// the removal emptied (restore_visual_tail's NO MARKER arm).
// NO KICK OF ITS OWN, unlike the family's other members: the target map
// cache rebuilds on demand for the conversion, and the caller's tail
// renders the plate synchronously once for the finished state.
void Undo::reland_playhead_on(int64_t instant) {
    if (app.active_audio_view == 'T') {
        viewport.translate_playhead_to(
            source_frame_to_active_domain(app, viewport.audio, instant));
    }
}

// THE POST-RESTORE SELECTION, the restore's own after its column's write and
// ahead of its audio-view switch (restore_history_entry's ORDER: the switch
// reads the focus through the store).
//
// THE RULES RUN ONLY WHERE THE ENTRY'S COLUMN STANDS. They install STORE
// INDICES of the entry's column into the one selection, and every reader
// after this point — the sanitize, the visual tail's land, the flag
// pass — resolves them through the ACTIVE column's store. The entry's
// landing column can differ from the store kind (UndoEntry::landing_column's
// inventory), and indices installed then would name the same-numbered rows
// of another column, where a Delete, a disable or a nudge would act on an
// unrelated marker. So a column that is not the entry's store takes the
// empty set's own clear instead. The store itself is restored either way;
// only the selection's claim on it stands down. (The rules compare the
// STORE KIND, op_mode, against the column shown: the indices they would
// install are that store's.)
void Undo::apply_post_restore_selection(
        const UndoEntry& entry, const std::vector<GuiWarpMarker>& before_w,
        const std::vector<GuiPhaseResetMarker>& before_t) {
    if (app.active_markers_view != entry.op_mode) {
        selection.clear_selection();
    } else if (entry.op_mode == 'P') {
        apply_post_restore_rules_phase_reset(entry, before_t);
        selection.sanitize_selection_after_restore(
            static_cast<int>(app.phaseresetmarkers.markers().size()));
    } else {   // 'W'
        apply_post_restore_rules_warp(entry, before_w);
        selection.sanitize_selection_after_restore(
            static_cast<int>(app.warpmarkers.markers().size()));
    }
}

// THE RESTORE'S VISUAL TAIL (architect 2026-07-25 — undo/redo adopts the group
// visual language; THE CAMERA RULED 2026-09-24): the restore re-selects the
// touched set (apply_post_restore_selection, ahead of this) and LANDS the
// playhead on its FOCUS — the touched marker for a singleton, the EARLIEST
// touched member for a group (the focus rule at apply_post_restore_rules_impl)
// — the members' own selected flags and the always-visible cursor on the
// focus, its line the focus's stem, being the whole cue. THE CAMERA ANSWERS TO
// THE RESTORED MARKERS, THROUGH THE LANDING OWNER'S RESTORE
// (Viewport::land_subject, LandingKind::Restore, whose answers and ruled-out
// cameras are at its definition), EXCEPT THAT A SINGLETON UNDER THE HOLD
// POSTURE HOLDS THE PLAYHEAD'S COLUMN (below):
//   * ONE MARKER lands the cursor the land just seated (lo == hi):
//     wholly on screen nothing moves; off screen it is centered, at every
//     zoom, the zoom untouched — while the hold is dark;
//   * SEVERAL MARKERS land their range the same way — nothing when it is
//     already wholly on screen, its midpoint centered when it fits — and
//     when the range plus its edge margins (at most the margin a side, a
//     side on the song's wall showing what exists there,
//     edge_margined_window_frames, app_state.h) cannot fit the window at
//     the current zoom, the owner writes nothing and the span framer
//     ZOOMS OUT until it does and centres it, the walls resting it
//     (frame_span_into_view with margin, input_handler.cpp), never in —
//     the land and this camera one body, land_and_frame_active_markers
//     (input_handler.cpp),
//     which the phase-reset pastes' landing shares (architect
//     2026-11-17);
//   * NO MARKER (a removal, or an entry that touched nothing in this
//     column) lands nothing: the only cursor write such a restore makes
//     is the map-change re-land's translation (reland_playhead_on),
//     which scrolls nothing. ITS CAMERA ANSWERS TO THE PLACES THE STEP
//     EMPTIED (architect 2026-12-30, every act that has a subject brings it
//     on screen centered: the undo of a drop and the redo of a delete
//     center the place the marker leaves): where an undo's or a redo's
//     step took markers out of the column shown, the range of the places
//     they left, as they stand in the view the step ends in, is landed as
//     a restored range is — wholly on screen nothing moves, else centered
//     on its midpoint, and where several cannot fit the framer zooms out
//     (RestoreHead::emptied_frames; the group's camera body,
//     show_subject_places, input_handler.h). A Load in Place asks the same
//     of the places it emptied (land_load_in_place). A step that emptied
//     nothing in this column moves no camera. AND THE MARKER ON THE
//     PLAYHEAD IS SELECTED
//     (architect 2026-12-06 for a Load in Place, 2026-12-07 for an undo's
//     and a redo's step: "give Undo and Redo the same fallback wherever
//     their own rule selects nothing"), as a view switch selects it
//     (architect 2026-12-06: "We do marker selection on view switch by
//     coincidence with the playhead because we don't store the state"), so
//     a marker the playhead stood on is selected again where it still
//     stands there, and an undo of a drop made exactly on another marker
//     selects that one. NOT IN THIS TAIL: THE SEAT AT THE ACT'S END selects
//     it (GuiInputHandler::settle_selection_on_playhead, architect
//     2026-12-17; the restore writes the stores, so the act changed the
//     lane), reading the cursor, the column and the view as the whole act
//     leaves them — a walk's last step's, a Load in Place's landing — and
//     moving no camera and no playhead, the hold bit as the tail left it
//     (the auto-select's reseat is a provable no-op). THE BIT: standing,
//     on a single press, a walk of one step, a crossed walk and a Load in
//     Place; BUT ON A WALK'S LAST STEP THAT DECIDES IN THE TAB AND THE AUDIO
//     VIEW THE WALK BEGAN IN — the head's camera and bit seated back
//     (restore_history_entry) — JUDGED AGAINST THE WALK'S HEAD, as the
//     dark-hold singleton's (below; architect 2026-12-25): the bit seated
//     back stands where the final cursor is the head's (`from.cursor`) and
//     falls where it is not — an earlier step's land, or in target view the
//     map's re-land, having moved it — so the walk's bit answers to where
//     the playhead ends against where it stood at the head, whatever its
//     steps' lands did on the way. That agrees with as many single presses
//     where the walk ends off the head's sample (their first land put the
//     bit out); where the walk leaves the sample and returns to it, the walk
//     keeps the bit and the single presses have lost it at their first land,
//     nothing re-arming it. Where a Move's flag on the
//     playhead is not the one it selects (a coinciding stack's later
//     member), the selection's publish lets that Move's line go
//     (release_flag_moves_line) after this tail's line seat below.
//
// THE HOLD POSTURE (AppState::camera_hold) GOVERNS THE RESTORE'S CAMERA
// WHERE THE RESTORE ACTS ON THE MARKER THE PLAYHEAD STOOD ON (architect
// 2026-09-25 for the held column; 2026-12-25 for whose it is: "after an
// undo, the hold no longer applies ... The hold survives if the nudge or
// tempo step happens to the marker that has the hold currently ... undo
// redo that [lands] somewhere else puts the hold out ... an undo and redo
// that ... affects the marker that's already currently under hold doesn't
// require a move of the camera. So the hold can stay."; the rule's one
// statement at AppState::camera_hold, THE HOLD BELONGS TO THE HELD MARKER'S
// PLACE ON SCREEN; the predicate restored_focus_stood, undo.h,
// `from.focus_stood`):
//   * A SINGLETON RESTORE THAT LANDS ON ANOTHER MARKER THAN THE ONE THE
//     PLAYHEAD STOOD ON HOLDS NO COLUMN AND RE-ARMS NOTHING, ITS CAMERA THE
//     DARK HOLD'S: the landing owner's Restore answers — nothing where the
//     restored marker is on screen, a flight to center it where it is not —
//     and THE BIT STANDS OR FALLS WITH THE LAND AND THAT CAMERA, as with the
//     hold dark. WHERE THE LAND MOVES THE CURSOR, a movement, the bit is
//     out: the held column was that other marker's. WHERE IT MOVES NO
//     CURSOR — the restored marker's landed image is the very sample the
//     playhead held: a deleted marker brought back under it, one a nudge
//     carried off put back there — NO CURSOR AND NO CAMERA MOVED AND THE
//     BIT STAYS (architect 2026-12-25, the place decisive: "if there's any
//     movement required of the camera, then the hold is extinguished"; the
//     lands' own rule, AppState::camera_hold: a land onto the sample the
//     playhead already holds keeps the bit): the column held is still the
//     playhead's, and the marker now on it is the next nudge's subject.
//     A WALK'S LAST STEP that decides in the tab and the audio view the
//     walk began in asks the same question of THE WALK'S HEAD, not of the
//     cursor an earlier step left: the bit seated back from the head stands
//     where the final cursor is the head's (`from.cursor`) and falls where
//     it is not (walk_history's THE CAMERA ONCE), the very judgment the NO
//     MARKER arm makes of such a step (above). A walk of one step is the
//     single press and asks its land, as above; a crossed walk keeps what
//     its switches and land left.
//   * A SINGLETON RESTORE OF THE HELD MARKER, THE HOLD STANDING, IS A NUDGE
//     FOR THE
//     CAMERA'S PURPOSES: the land runs as with the hold dark, and then, if
//     the restore moved the cursor, the viewport is placed so the cursor
//     paints in THE COLUMN IT PAINTED IN BEFORE THE RESTORE
//     (Viewport::hold_subject_column_after_nudge — the nudge's own body,
//     clamped to the waveform's edge columns, the zoom never written) IN
//     PLACE OF the landing owner, and the bit is RE-ARMED after it, as the
//     nudge's dispatch keeps it: the land (a movement owner, when it
//     moves the cursor) and the hold's own camera write (the chokepoint)
//     each put it out. The column
//     is the one AS PAINTED (strictly as painted, architect 2026-09-24):
//     the cursor's pre-restore frame on the item basis, both read ahead of
//     the restore's first write (`from`, RestoreHead). A restore that moved
//     no cursor moves no camera and keeps the bit. WHERE THE STEP CHANGED
//     THE MAP (target view) THAT CAMERA RIDES THE MAP'S BLEND, WHICHEVER
//     MARK ITS WRITE CARRIES (architect 2026-12-25; canvas_scroll.h's THE
//     LADDER, THE CAMERA RIDES THE BLEND): the brain's camera holds the
//     column at once, and on the glass the camera shown runs to it on the
//     blend's share. WHERE THE RESTORED FOCUS IS THE MARKER THE PLAYHEAD
//     RESTED ON, its flag and the playhead's line on it STAND IN THE HELD
//     COLUMN from the first frame to the last while the picture changes
//     around them — a flag the step moves on its Move, held and riding the
//     share (render.h's A MOVE UNDER A MAP CHANGE), any other laid through
//     the blend's shown map, the instant under the playhead and the camera
//     traveling as one.
//   * BUT A STEP THAT LEFT ITS HELD MARKER'S ROW AS IT WAS DOES NOT PIN THE
//     COLUMN (architect 2026-12-24, on his glass, of an undo of a
//     target-view nudge after Center: "undoing holds that marker in center
//     and changes around it"; the cure he agreed to): the entry of a
//     target-view nudge or of a tempo drag names the marker the hand held
//     and wrote its GOVERNOR's tempo (`from.held_unwritten`, written by
//     restore_history_entry: the hint's one row is equal before and after),
//     so its undo or redo IS THE GESTURE RUN BACKWARD, OR FORWARD AGAIN: the
//     land on the held marker, and THE CAMERA THE DARK HOLD'S, the landing
//     owner's Restore. WHILE THE MARKER'S RESTORED PLACE IS ON SCREEN that
//     moves nothing, so the act's end starts the map's blend under the
//     camera standing and the held marker's flag glides to its restored
//     place, what the governor's tempo does not reach standing — the
//     picture before the governor, BUT FOR A REFERENCE TO A LABEL THE
//     GOVERNOR DEFINES (or a pass that inherits it defines) standing
//     earlier, which re-times with the step and glides too, forward and on
//     the undo. WHERE THE RESTORED PLACE IS OFF SCREEN the Restore centers
//     it, AND THAT CAMERA RIDES THE MAP'S BLEND (architect 2026-12-25;
//     canvas_scroll.h's THE LADDER, THE CAMERA RIDES THE BLEND): the first
//     frame shows the picture as painted from the camera it was painted
//     from, and flag, line and picture travel together to the restored
//     place at the center. The bit
//     is re-armed either way, as the nudge's dispatch keeps it. Every other
//     singleton entry pins the column as above: its focus is a row the
//     step moved or rewrote.
//   * A RESTORE THAT CROSSED THE TAB OR THE AUDIO VIEW NEVER HOLDS THE
//     COLUMN (architect 2026-09-29): the held column was painted in the
//     view the restore left, so the arm reads the tab and the audio view
//     of `from` beside the painted pair and, when
//     either changed, takes the landing owner's Restore WHATEVER THE BIT.
//     A tab switch it ran derived the bit on arrival
//     (hold_derived_on_arrival: armed iff the entered tab rests at the
//     working zoom exactly on its playhead's unclamped centring), an S/T
//     switch it ran put the bit out and derived nothing, and the bit then
//     stands or falls as that answer and the land leave it — the land
//     puts it out if it moves the cursor, an off-screen subject's centering
//     at the chokepoint, and an on-screen no-move keeps it, the arrival's own
//     answer.
//   * A SINGLETON RESTORE WITH THE HOLD DARK takes the landing owner's
//     Restore (above), whose centering of an off-screen marker cannot arm it.
//   * A GROUP RESTORE DROPS THE HOLD, explicitly in its arm's body
//     (land_and_frame_active_markers): a group framing is not a hold, and
//     a group already wholly on screen moves nothing at the landing owner,
//     so the chokepoint alone would not put it out. Its camera is the
//     landing owner's Restore and the framer.
// THE RESTORE NEVER ARMS THE POSTURE FROM DARK (architect 2026-09-24):
// only the walk at the working zoom and the explicit centring acts (the SET
// list at AppState::camera_hold) arm it as acts, and the singleton's
// re-arm keeps a bit that already stood. THE TAB SWITCH A RESTORE RUNS MAY
// (architect 2026-09-29): a restore that crosses the tab arrives with the
// hold that tab's picture says (hold_derived_on_arrival), the switch's
// answer and not the restore's; one that crosses the audio view arrives
// dark, the S/T switch deriving nothing.
//
// Runs AFTER the post-restore selection and its sanitize so the land sees
// the final membership, after the view's restores so it lands in the view
// the restore ends in, and BEFORE the caller's damage and kick so the one
// sync render covers the final geometry. It branches on the POST-sanitize
// live size, so a defensive edge takes the matching arm (a group entry
// sanitized down to one member lands as a singleton; a removal cleared to
// empty is the size == 0 arm, the act's end's seat's). (Trim is
// outside the undo stacks by ruling.)
//
// ITS TWO CALLERS, ONE BODY FOR BOTH: restore_history_entry (an undo's or a
// redo's step, a walk's every step, `decides` false before the walk's last)
// and land_load_in_place (a Load in Place, landing as a redo of its own
// entry; architect 2026-12-06), so the act and a redo of its entry are one
// in selection, playhead and camera. `from` is the picture the camera is
// decided against (RestoreHead; a walk's last step reads the walk's head).
void Undo::restore_visual_tail(const RestoreHead& from, bool decides) {
    const size_t sel_size = app.selected_markers.size();
    // A CROSSED RESTORE never holds the column (the rule above): the held
    // column was painted in the view this restore left (a walk's: the view
    // it began in).
    const bool crossed =
        app.active_tab_view   != from.tab ||
        app.active_audio_view != from.audio_view;
    // THE WALK'S JUDGMENT OF THE BIT (the rule above; walk_history's THE
    // CAMERA ONCE): a walk's last step deciding in the tab and the audio view
    // the walk began in, its camera and bit seated back from the head
    // (restore_history_entry). `hold_seated` is the bit before any land of
    // this tail: on that step, the head's.
    const bool walk_judges = decides && from.walk_head && !crossed;
    const bool hold_seated = app.camera_hold;
    if (sel_size == 1) {
        const int t = *app.selected_markers.begin();
        // Resolve the touched marker with ONE bounds check up front — an
        // out-of-range t skips the WHOLE singleton visual (land + camera)
        // rather than half-applying it. Defensive only: post-sanitize the
        // selection indices are always in range, so this guards an
        // impossible state, never a reachable one. The active column's
        // store through its selector pair (active_marker_count,
        // app_state.h), both columns.
        const bool in_range = (t >= 0 && t < active_marker_count(app));
        if (in_range && !decides) {
            // A WALK'S STEP BEFORE ITS LAST: the land alone (above).
            land_playhead_on_marker(app, viewport.audio, viewport, t);
        } else if (in_range) {
            // LAND: two-step placement basis, direct cursor write, NO viewport
            // move, through the movement owner, which puts the hold out
            // when it moves the cursor;
            // the camera is read before it through the nudge's one owner
            // of the fork (nudge_camera, app_state.h — the rule above).
            // Playback is already stopped (the restore's head; a Load in
            // Place's callers), so land's scanner-inactive premise holds
            // and the camera's subject is the cursor it seats. `crossed`
            // and `hold_seated` are read at the tail's head (above).
            const NudgeCamera camera = nudge_camera(app);
            land_playhead_on_marker(app, viewport.audio, viewport, t);
            const bool held_marker = camera == NudgeCamera::HoldColumn &&
                                     !crossed && from.focus_stood;
            if (held_marker && from.held_unwritten) {
                // THE HOLD STANDS ON THIS MARKER (`held_marker`: the bit
                // lit, no view crossed, and the restore's focus the marker
                // the playhead stood on) AND THE STEP LEFT ITS ROW AS
                // IT WAS (a target-view nudge's or a tempo drag's entry;
                // the rule above): no column is pinned. The camera is the
                // dark hold's, the landing owner's Restore: nothing while
                // the marker is on screen, centered where it is not;
                // either way the act's end starts the map's blend, a
                // camera the centering moved riding it, and the flag glides
                // to its restored place. The bit, which the land put out
                // where it moved the cursor, is re-armed.
                (void)viewport.land_subject(app.playhead_cursor_sample,
                                            app.playhead_cursor_sample,
                                            LandingKind::Restore);
                app.camera_hold = true;
            } else if (held_marker) {
                // THE HOLD STANDS ON THIS MARKER: the nudge's camera on the column the
                // cursor painted in before the restore, then the re-arm.
                // WHERE THE FOCUS IS A FLAG THIS STEP MOVES it is the
                // nudge's own case (architect 2026-12-04; render.h's
                // FlagWidthMotions, A MOVE, THE HOLD POSTURE): the camera
                // FLIES and the flag rides its flight's share into the
                // held column, the picture scrolling under it; where the
                // restore moved no flag the subject is the playhead
                // alone, which never slides, and the hold stands at once.
                // A STEP THAT CHANGED THE MAP RIDES ITS BLEND, whichever of
                // the two it is: the act's end flies the camera shown to
                // the held column on the blend's share, a hold seated below
                // riding it, and the playhead, its flag and its line stand
                // in the column while the picture changes around them (the
                // rule above).
                const CueKey focus_key{
                    marker_lane_listing(app),
                    active_marker_time_frame(app, t),
                    app.active_markers_view == 'P'
                        ? cue_rank_on_frame(app.phaseresetmarkers.markers(), t)
                        : cue_rank_on_frame(app.warpmarkers.markers(), t)};
                // THE COLUMN HELD is the cursor's as painted before the
                // restore — AND WHERE THE MOVING FOCUS'S RECORD WENT ON
                // FROM A PAINTED RUNNING MOVE (`anchored`: an Undo while
                // a nudge's flag still flies), THE X ITS FLAG WAS LAST
                // PAINTED AT, the column the pen saw (the nudge's own
                // rule, finish_position_nudge).
                // IN A WALK the pair is the walk's head's and the camera
                // the one seated back from there (above), so the column
                // held is the cursor's as painted before the walk; the
                // Moves are the walk's, asked at its head against that
                // same picture for its last step's keys and seated back
                // at that step (WalkRecord), so a running Move's anchor
                // is that column too, and the paired flag rides the
                // walk's one flight from the x it was painted at before
                // the walk into the held column (render.h's A MOVE, THE
                // HOLD POSTURE: the held Move's shown x on the flight's
                // share).
                const FlagWidthMotions::Move* moving =
                    app.flag_widths.find_move(focus_key);
                const bool flag_moves = moving != nullptr;
                const bool anchor = flag_moves && moving->anchored;
                if (from.painted.spp > 0.0 &&
                    app.playhead_cursor_sample != from.cursor) {
                    viewport.hold_subject_column_after_nudge(
                        anchor
                            ? moving->x_from
                            : displayed_x_at(
                                  static_cast<double>(from.cursor),
                                  from.painted.vp_start,
                                  from.painted.spp,
                                  from.painted.lattice_origin),
                        /*flies=*/flag_moves);
                    if (flag_moves) hold_flag_move(app, focus_key);
                }
                app.camera_hold = true;
            } else {
                // THE HOLD IS DARK, OR THE RESTORE CROSSED A VIEW, OR IT
                // LANDED ON ANOTHER MARKER THAN THE ONE THE PLAYHEAD STOOD
                // ON (the rule above): the landing owner's Restore at the
                // current zoom, a single marker always fitting, so the
                // verdict is dropped. THE BIT, before that Restore: on a
                // single press, a walk of one step, a crossed walk or a
                // Load in Place, as the switches and the land left it — out
                // wherever the land moved the cursor, kept where the
                // restored marker's image is the sample the playhead held;
                // on A WALK'S LAST STEP DECIDING IN THE TAB AND THE AUDIO
                // VIEW IT BEGAN IN (`walk_judges`: the bit and the camera
                // seated back from its head, restore_history_entry), JUDGED
                // AGAINST THE WALK'S HEAD, NOT THE CURSOR AN EARLIER STEP
                // LEFT (walk_history's THE CAMERA ONCE; architect
                // 2026-12-25): the bit as it stood at the head
                // (`hold_seated`) stands where the final cursor is the
                // head's (`from.cursor`, under the head's camera the same
                // painted column) and falls where it is not, whatever this
                // step's own land compared. The Restore then puts the bit
                // out where it centers, as ever.
                if (walk_judges)
                    app.camera_hold = hold_seated &&
                                      app.playhead_cursor_sample == from.cursor;
                (void)viewport.land_subject(app.playhead_cursor_sample,
                                            app.playhead_cursor_sample,
                                            LandingKind::Restore);
            }
            // The restored singleton needs no flag work here: the
            // top-strip / full-waveform invalidates below repaint the
            // lane, its look with it. Its stem, the playhead's line where
            // it rests on the marker, needs none either:
            // the restore's sync kick below rebuilds the flag cache
            // before any frame (the post-restore rules'
            // replace_selection already rebuilt it once,
            // Selection::publish_selection_change; that tail is a
            // fingerprint HIT when the displayed viewport and the target
            // map are unchanged, the common same-tab, same-column undo, so
            // the publish's rebuild is then the only real one, and a
            // restore that also moves a keyed viewport or the target map
            // rebuilds twice), its rebuild damages
            // the flags and the stem it moved, and the invalidates below
            // cover the strip and the waveform whole.
        }
    } else if (sel_size >= 2) {
        // GROUP: LAND the playhead on the restore's FOCUS and FRAME THE
        // RESTORED SET (architect 2026-07-25), the group visual language's one
        // body, land_and_frame_active_markers (input_handler.cpp; its
        // contract at the declaration, input_handler.h): THE HOLD DROPPED
        // there explicitly (the rule above), the land on the set's
        // earliest member, the landing owner's Restore over the set's
        // ACTIVE-DOMAIN [earliest, latest] extent and the span framer's
        // margin arm when that range cannot fit. The earliest member IS
        // the restore's focus by construction
        // (apply_post_restore_rules_impl), so the land obeys the universal
        // land-on-the-focus rule with no special case; the body lands on
        // the set's first index (*selected_markers.begin()) rather than
        // on last_selected_marker, so a sanitize that pruned the focus
        // still lands somewhere live.
        // Playback is already stopped (the restore's head; a Load in
        // Place's callers: the land's scanner-inactive premise).
        // A WALK'S STEP BEFORE ITS LAST lands on the same member and
        // nothing more: no framing, no zoom-out, no explicit drop of the
        // hold (the land's own rule stands; the rule above).
        if (decides)
            land_and_frame_active_markers(app, viewport.audio, viewport,
                                          app.selected_markers);
        else
            land_playhead_on_marker(app, viewport.audio, viewport,
                                    *app.selected_markers.begin());
    }
    // NONE SELECTED (the rule above, NO MARKER): no land; the
    // act's end seats the marker standing exactly on the playhead
    // (GuiInputHandler::settle_selection_on_playhead, architect 2026-12-17),
    // the restore having changed the stores. THE BIT stands as it is, BUT
    // on a walk's last step deciding in the tab and the audio view it began
    // in (`walk_judges`), which seated back the head's camera and bit, it is
    // judged against the walk's head as the dark-hold arm judges it
    // (architect 2026-12-25): standing where the final cursor is the head's,
    // falling where an earlier step's land or the map's re-land left it
    // elsewhere. THEN THE CAMERA, WHERE THE STEP TOOK MARKERS OUT OF THE
    // COLUMN SHOWN (`from.emptied_frames`; architect 2026-12-30): the group's
    // camera over the places they left, as they stand in the view the step
    // ends in — the landing owner's Restore, and the framer where several
    // cannot fit (show_subject_places, input_handler.h) —, a camera move
    // that puts a standing bit out at the chokepoint as any does. A step
    // that emptied nothing here names no place and moves no camera.
    else {
        if (walk_judges)
            app.camera_hold = hold_seated &&
                              app.playhead_cursor_sample == from.cursor;
        if (decides)
            show_subject_places(app, viewport.audio, viewport,
                                from.emptied_frames);
    }
    // THE MOVES' LINE (render.h's FlagWidthMotions, A MOVE): seated on the
    // land just made, so where the playhead rests on a moving flag the line
    // is its stem and rides its shown place (playhead_rides_move).
    seat_flag_moves_line(app);
}

// A LOAD IN PLACE LANDS AS A REDO OF ITS OWN ENTRY (the contract at the
// declaration, undo.h; the rule at GuiInputHandler::apply_recipe_in_place's
// declaration, input_handler.h; architect 2026-12-06: "load in place is just
// a form of undo ... it should travel, but via hte undo route"). THE ENTRY
// IS THE UNDO STACK'S TOP, the one the load has just pushed
// (push_undo_both): its snapshots are the stores the load replaced, its
// op_mode the column shown, its tab and audio view the view standing, and
// it carries no identity hints. A redo of it restores the loaded stores
// over those very snapshots, with that column, that tab and that audio view,
// and with the hints swapped empty onto its counter-entry — so the redo's
// `before` is this entry's snapshots and its `after` the live stores, which
// is what the bodies below read, in the restore's own order after its
// stores' writes: the map-change re-land of the instant the load read ahead
// of its first write, the post-restore selection (the rows the load changed
// in the column shown, restore_touched_indices' hint-less arms: a grown
// column its added rows, one of the same count its rewritten or moved rows,
// a shrunk one nothing), and the visual
// tail against the picture the load read there. Nothing crosses the tab or
// the audio view, so the tail never takes the crossed arm. Where the
// restore's selection leaves nothing selected — the load changed nothing in
// the column shown, or only removed rows there — the tail's empty arm lands
// nothing, its camera answers to the places the load emptied there, none
// where it emptied none (architect 2026-12-30), and the act's end seats the
// coincidence, as for
// an undo's or a redo's step (restore_visual_tail, NO MARKER;
// GuiInputHandler::settle_selection_on_playhead, architect 2026-12-17): the
// load cleared the selection, so a marker the playhead stood on before the
// load is selected again where it still stands there.
void Undo::land_load_in_place(const RestoreHead& head) {
    assert(!app.history.undo_stack.empty());
    const UndoEntry& entry = app.history.undo_stack.back();
    reland_playhead_on(head.instant);
    apply_post_restore_selection(entry, entry.snapshot,
                                 entry.phase_reset_snapshot);
    // THE MARKER THE PLAYHEAD STOOD ON, as a redo of this entry asks it
    // (restored_focus_stood): the stores the load replaced against the
    // loaded ones, no hint, the frames the load's head read.
    static const std::vector<int> kNone;
    RestoreHead from = head;
    from.focus_stood = restored_focus_stood(
        entry.snapshot, entry.phase_reset_snapshot, kNone, kNone,
        head.stood_frames);
    // THE PLACES THE LOAD EMPTIED IN THE COLUMN SHOWN, as a redo of this
    // entry asks them (RestoreHead::emptied_frames; restore_history_entry's
    // own line): the stores the load replaced against the loaded ones.
    if (entry.op_mode == app.active_markers_view)
        from.emptied_frames =
            entry.op_mode == 'P'
                ? frames_emptied(entry.phase_reset_snapshot,
                                 app.phaseresetmarkers.markers())
                : frames_emptied(entry.snapshot, app.warpmarkers.markers());
    restore_visual_tail(from, /*decides=*/true);
}

// SILENT, BOTH OF THEM, AND DELIBERATELY (2026-08-30): the Ctrl+Z / Ctrl+
// Shift+Z dispatch arm asks history_step_actionable ahead of these calls so
// it can NAME which of its two terms refused — an empty stack, or a top entry
// belonging to the locked other tab — and one press owes one card, so the
// authoritative guard below stays a belt.
//
// The bail leaves the entry on the stack, the view unchanged and the screen
// unmarked.
void Undo::do_undo() {
    if (!history_entry_actionable(app.history.undo_stack)) return;
    restore_history_entry(app.history.undo_stack, app.history.redo_stack, +1);
}

void Undo::do_redo() {
    if (!history_entry_actionable(app.history.redo_stack)) return;
    restore_history_entry(app.history.redo_stack, app.history.undo_stack, -1);
}

// THE WALK TO AN END (the contract at the declaration, undo.h; architect
// 2026-12-05). ITS LENGTH IS KNOWN AT ITS HEAD (history_walk_length,
// app_state.h): each step pops the top of `from` and pushes its counter onto
// `to`, and nothing else in a restore writes either stack, while the one
// gate a step can meet — the top entry's target tab read-only — reads the
// tabs' locks, which no restore writes; so the walk restores the `n` entries
// on top, the last of them `from[size − n]`, whose snapshots are the stores
// the walk ends on and whose tags its view. Each step is the single step's
// own body (restore_history_entry); history_entry_actionable stays its belt.
//
// ONE ACT, ONE ANIMATION. What the single step does ONCE A STEP, the walk:
//   * RUNS EVERY STEP, as as many single presses would: the stop of play
//     (made at the head, so the head reads what the single press reads after
//     its own), the stacks and the counter-entries, the saved distance, the
//     coalesce stamp's clear, the view's three axes through their owners
//     (each switch moving the camera by its own rule), the post-restore
//     selection and the land on its focus — so the selection, the playhead,
//     the view and the dirty state are the last step's — the dirty
//     recompute, the damage and the plate's kick (a debt paid once, at the
//     pre-paint hook); BUT NOT THE CAMERA, which is decided once (THE CAMERA
//     ONCE, below). THE ONE COST OF RUNNING THE VIEW'S AXES
//     A STEP: a step that switches INTO target view asks the target's
//     readiness there, as the single step does (switch_active_audio_view_to's
//     tail, GuiTargetRender::ensure_ready), which may dispatch a preview of
//     that step's state that a later step's switch or the last step's
//     trigger then replaces — extra work, the settled preview the walk's;
//   * ASKS ONCE: the slide, by the net crossing (the walk ends on another
//     tab: the tab's; else on another audio view: the view's), a slide in
//     flight landed at the head unless the net crossing turns it; THE
//     FLAGS: where every step stands in the tab, the audio view and the
//     column the walk starts in, the pairing of the single step's own rule
//     (ask_flag_restore) between the active column's store before the walk
//     and the one its last entry restores, asked at the head while the pass
//     is still the one last painted (each step's selection rebuilds it) and
//     with no identity hints (the walk's two ends are no one entry's: the
//     hint-less road, Revert Selection's and Load in Place's) — BUT A WALK
//     OF ONE STEP, the single press's own act, with that entry's hints as
//     the single step takes them (the head's ask) —, its records held out of
//     the lane while the steps run and seated back at the last step whole
//     (WalkRecord: no intermediate pass spends, erases or lands them), its
//     Moves going where the walk changed the map (the last step's seat); where the walk ends
//     in the same tab and audio view but another column, THE LANE'S SWITCH
//     (capture_flag_lane at the head, ask_flag_lane at the last step); where
//     a step crosses the tab, the audio view or the column and the walk does
//     not end in another column, each switch lands the records, no flag
//     motion is asked, and the camera, the slide or — where the walk comes
//     back to the tab and the target view it began in on another map — THE
//     MAP'S BLEND is the motion, from the picture before the walk (the map
//     as painted, kept at the head below through the flips that clear it:
//     keep_act_painted_map), each flag laid through the shown map at its
//     committed frame from the first frame, a marker the walk re-timed
//     gliding with the picture, one it moved, added or removed standing at
//     once on the instant it now marks; the preview's trigger, at the last
//     step;
//   * THE CAMERA ONCE (architect 2026-12-06, on his glass, of a hold after
//     moving a few markers and panning far away: "the 'on screen at all
//     part' is correct - what i'm seeing is an inconsistent aplpicaiton";
//     ruled: a held undo or redo moves the camera once, for its final step,
//     judged against the picture he was looking at before the hold, "show
//     only the final step's marker"). THE RULE'S ONE STATEMENT: the walk's
//     camera is ONE RESTORE'S, decided at its LAST step for THAT step's
//     restored markers alone (its singleton or its group, by the visual
//     tail's own arms, restore_history_entry) AGAINST THE PICTURE BEFORE
//     THE WALK — the camera, the zoom, the hold bit, the cursor's painted
//     column and the tab and audio view of the walk's head (WalkRecord). A
//     step before the last lands the playhead on its focus and moves no
//     camera of its own: no centering, no held column, no framing or
//     zoom-out of a group, no explicit drop of the hold; what it leaves is
//     no term of the decision. So, where the walk ends in the tab and the
//     audio view it began in, the last step seats back the head's camera
//     and hold bit (seat_camera_pose) — undoing what the switches on the way
//     (a tab or audio view left and re-entered) and the kicks' clamps of a
//     target domain an earlier step's map changed made of it — and decides
//     as the single press from the head's picture would: the final marker
//     wholly on screen there moves nothing, off screen it is centered (the
//     landing owner's Restore), a group framed by the group's body, and
//     under the hold the column held is the cursor's as painted before the
//     walk — HELD ONLY WHERE THE WALK ENDS ON THE MARKER THE PLAYHEAD STOOD
//     ON BEFORE IT (architect 2026-12-25, AppState::camera_hold;
//     restored_focus_stood asked at the last step as the single press asks
//     it, of the markers under the playhead at the head FOLLOWED THROUGH
//     EVERY STEP by that step's own pairing, WalkRecord::stood: a walk
//     across two markers' edits that ends on the one he stood on holds its
//     column as undoing the other's edit first and then that one's would).
//     WHERE IT ENDS ON ANOTHER MARKER, OR ON NONE (its last restore
//     selecting nothing), the bit is judged against the head too, never
//     against a cursor an earlier step's land left: the bit as it stood at
//     the head stays where the final cursor is the head's and goes out where
//     it is not (restore_visual_tail's dark-hold arm and its NO MARKER arm;
//     a walk of one step, the single press, asks its land). A group's
//     ending drops the bit in the group's body, as the single press's does.
//     A walk that ends in another tab or audio view decides as a
//     crossed single restore does, in the view it arrives in, on the camera
//     the switches on the way left (each by its own rule) and the hold bit
//     as they and the lands left it, never holding the column. The walk is
//     inside the one act of the key's tap (begin_camera_act /
//     end_camera_act), so the act's end flies from the picture shown to that
//     one landing, or stands at once where the walk ends on another tab,
//     audio view or history bit
//     (canvas_scroll.h's THE PICTURE IS THE SAME); the marks are the last
//     step's alone, as the single press's are (THE LADDER). A WALK THAT
//     ENDS ON ANOTHER MAP in the view it began in ends in ONE MOTION FOR THE
//     WHOLE WALK: its camera flies from the picture shown to that landing
//     WHILE THE WALK'S LAST MAP BLENDS, on the one share, its flags' motions
//     with both (architect 2026-12-25; canvas_scroll.h's THE LADDER, THE
//     CAMERA RIDES THE BLEND) — the first frame the picture before the walk
//     as it stood on the glass.
// The card is the caller's, once (GuiInputHandler::run_undo_redo_command).
void Undo::walk_history(bool redo) {
    std::vector<UndoEntry>& from =
        redo ? app.history.redo_stack : app.history.undo_stack;
    std::vector<UndoEntry>& to =
        redo ? app.history.undo_stack : app.history.redo_stack;
    const int n = history_walk_length(app, from);
    if (n <= 0) return;
    const std::size_t size = from.size();
    const UndoEntry&  last_entry = from[size - static_cast<std::size_t>(n)];
    playback_lifecycle.stop_playback_if_playing();

    WalkRecord w;
    w.tab0  = app.active_tab_view;
    w.view0 = app.active_audio_view;
    w.map0  = restore_map_hash(app, viewport.audio);
    // THE MAP AS PAINTED, KEPT FOR THE WALK'S END (canvas_scroll.h's THE
    // MAP'S BLEND, A WALK KEEPS THE MAP AS PAINTED AT ITS HEAD; architect
    // 2026-12-25): a step of the other audio view between two of this one
    // flips the view there and back, and each flip clears the displayed map
    // with no frame to promote another, so the walk's end would find no
    // picture to glide from. Kept in the act's seat, the one the head's
    // Moves below and the end's start both read (act_painted_target_map).
    keep_act_painted_map(app);
    // THE PICTURE THE CAMERA IS DECIDED AGAINST (THE CAMERA ONCE): the
    // camera and the hold bit, the cursor and THE ITEM BASIS AS LAST
    // PAINTED (also the flags' Moves' basis at the head).
    w.pose0    = camera_pose(app);
    w.hold0    = app.camera_hold;
    w.cursor0  = app.playhead_cursor_sample;
    w.painted0 = item_viewport_basis(app, viewport.audio);
    w.single   = n == 1;
    w.stood_column = last_entry.op_mode;
    w.stood        = frames_under_playhead(w.stood_column);
    const ItemViewportBasis& painted0 = w.painted0;
    const char column0 = app.active_markers_view;

    // THE WALK'S ENDS AND ITS PATH, off the stack: the column it ends in
    // (its last entry's landing column) and whether every step stands in
    // the picture and the column it starts in.
    char column_end = column0;
    bool stays      = true;
    for (std::size_t i = size; i-- > size - static_cast<std::size_t>(n);) {
        const UndoEntry& e = from[i];
        column_end = e.landing_column;
        if (e.tab != w.tab0 || e.audio_view != w.view0 ||
            e.landing_column != column0)
            stays = false;
    }
    const bool crosses_tab  = last_entry.tab != w.tab0;
    const bool crosses_view = last_entry.audio_view != w.view0;

    // THE SLIDE IN FLIGHT: kept where the walk's own slide runs on its axis
    // (the last step's ask turns it), landed otherwise (the restore's rule).
    const bool turns_slide =
        app.canvas_slide.live &&
        (crosses_tab ? app.canvas_slide.axis == GuiSlideAxis::Horizontal
                     : crosses_view &&
                           app.canvas_slide.axis == GuiSlideAxis::Vertical);
    if (!turns_slide) land_canvas_slide(viewport);

    if (stays) {
        // THE HINTS: none for a walk of several steps (its two ends are no
        // one entry's); A WALK OF ONE STEP (one entry on the stack, or the
        // next one refused) IS THE SINGLE PRESS'S OWN ACT and pairs its rows
        // by that entry's identity hints exactly as restore_history_entry's
        // own ask does — the entry's touched rows where its store is the
        // column shown — so with coincident equal rows the hold moves the
        // flag the tap would, the one the selection takes.
        static const std::vector<int> kNoHint;
        const bool own_hints = n == 1 && last_entry.op_mode == column0;
        const std::vector<int>& hint_before =
            own_hints ? last_entry.touched_live : kNoHint;
        const std::vector<int>& hint_after =
            own_hints ? last_entry.touched_snapshot : kNoHint;
        // THE MOVES' TWO MAPS AT THE HEAD: from the map as painted
        // (act_painted_target_map, the blend's own start) to the map the
        // act's decisions read (displayed_or_live_target_map: live inside an
        // act); one map but where the act met a running blend. The last
        // step re-aims them where the walk moved the map.
        const std::vector<WarpFrameMapSegment>& pmap =
            act_painted_target_map(app, viewport.audio);
        const std::vector<WarpFrameMapSegment>& dmap =
            displayed_or_live_target_map(app, viewport.audio);
        FlagMoveBasis basis;
        basis.map      = pmap.empty() ? nullptr : &pmap;
        basis.to_map   = dmap.empty() ? nullptr : &dmap;
        basis.change   = painted0.spp / 4.0;
        basis.vp_start = painted0.vp_start;
        basis.spp      = painted0.spp;
        basis.origin   = painted0.lattice_origin;
        if (column0 == 'P')
            ask_flag_restore(app, app.phaseresetmarkers.markers(),
                             last_entry.phase_reset_snapshot,
                             phase_reset_row_fields_differ, hint_before,
                             hint_after, basis);
        else
            ask_flag_restore(app, app.warpmarkers.markers(),
                             last_entry.snapshot, warp_row_fields_differ,
                             hint_before, hint_after, basis);
        // THE HEAD'S RECORDS HELD OUT OF THE LANE until the last step seats
        // them back (WalkRecord's reason): this act's Moves, exits and asks,
        // an earlier act's left standing.
        FlagWidthMotions& m = app.flag_widths;
        const uint64_t act  = m.act;
        for (const FlagWidthMotions::Move& mv : m.moves)
            if (mv.act == act) w.moves.push_back(mv);
        std::erase_if(m.moves, [&](const FlagWidthMotions::Move& mv) {
            return mv.act == act;
        });
        for (const FlagWidthMotions::Exit& e : m.exits)
            if (e.act == act) w.exits.push_back(e);
        std::erase_if(m.exits, [&](const FlagWidthMotions::Exit& e) {
            return e.act == act;
        });
        for (const FlagWidthMotions::Ask& k : m.asked)
            if (k.act == act) w.asks.push_back(k);
        std::erase_if(m.asked, [&](const FlagWidthMotions::Ask& k) {
            return k.act == act;
        });
        w.flags_asked = true;
    } else if (!crosses_tab && !crosses_view && column_end != column0) {
        w.lane0 = capture_flag_lane(app);
    }

    // THE DISPLAYED MIRROR, COLD FROM THE SECOND STEP: no frame paints inside
    // the walk, so after its first step the mirror names a picture the steps
    // have left (a switch's camera, a domain an earlier step's map changed),
    // and every item-basis reader inside a later step reads the live fields,
    // the camera as it then stands (canvas_scroll.h's THE CAMERA IN FLIGHT,
    // 1 (a): the seat's own cold mirror); the camera's one decision reads
    // the head's pair from the record, not the mirror (THE CAMERA ONCE).
    // Put back at the walk's end where the walk left it as it made it
    // (restore_displayed_mirror's rule: an S/T flip's reset stands), so
    // input acts on the picture last painted until a frame paints the
    // walk's.
    const int64_t mirror_start  = app.displayed_vp_start;
    const int64_t mirror_end    = app.displayed_vp_end;
    const int     mirror_w      = app.displayed_area_w;
    const int64_t mirror_origin = app.displayed_lattice_origin;
    for (int k = 0; k < n; ++k) {
        if (!history_entry_actionable(from)) break;
        if (k > 0) app.displayed_area_w = 0;
        w.last  = k == n - 1;
        restore_history_entry(from, to, redo ? -1 : +1, &w);
    }
    if (app.displayed_area_w == 0 && app.displayed_vp_start == mirror_start &&
        app.displayed_vp_end == mirror_end &&
        app.displayed_lattice_origin == mirror_origin)
        app.displayed_area_w = mirror_w;
}
