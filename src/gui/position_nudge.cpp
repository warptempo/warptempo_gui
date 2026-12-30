#include "position_nudge.h"

#include "audio.h"
#include "input_handler.h"      // land_playhead_on_marker (the collapse's
                                // land)
#include "target_render.h"
#include "warp_coincidence.h"   // millisecond_frames (the arrow step's unit)
#include "warp_frame_map_view.h"  // painted_x_of_source_frame_on_basis,
                                  // source_frame_to_active_domain

#include <cstdint>
#include <vector>

// The type-free flesh shared by the TWO position nudges
// (GuiWarpMarkersOps::nudge_selected_markers and
// GuiPhaseResetMarkersOps::nudge_selected_phase_resets), its guard prologue
// the target-view warp nudge's too (GuiWarpMarkersOps::nudge_governor_tempo,
// architect 2026-12-24). The
// full doctrine
// (horizontal movement is a focus act; the group-verb doctrine it instances) and
// the step-by-step ordering rationale live at the declarations in
// position_nudge.h. THE WALL-REGIME MIDDLE IS SHARED FLESH TOO (2026-08-31)
// — position_nudge_landing below, one owner for every column, because the
// Left / Right buttons' face needs the landing as a const owner to compare
// against. What stays in
// each twin is its own STORE read and its post-clamp identity no-op; the stop
// lives in the prologue.

PositionNudgePrologue position_nudge_prologue(
    AppState& app, const GuiAudio& audio,
    GuiPlaybackLifecycle& playback_lifecycle, Selection& selection,
    Viewport& viewport, Undo& undo,
    GestureKind kind, HorizontalArrowStep step) {
    PositionNudgePrologue r;
    // EVERY REFUSAL HERE IS SILENT BUT ONE, AND EACH FOR ITS OWN REASON (judged
    // 2026-08-30 under the strictness ruling "a card for every silent
    // refusal" — none of these is one): the loading / empty-audio pair is the
    // on_key loading gate's card one level up; the empty selection is
    // unreachable, the dispatcher routing an empty selection to the
    // waveform-lane playhead step and never reaching here; the missing focus
    // is a belt against the never-parked rule (the selection layer keeps the
    // focus a member at every mutator); and the geometry terms are belts
    // against degenerate state. An error arm exists iff a producer exists
    // (the type rule), so the reason channel this pair's callers use
    // (GuiOpRefusal, warpmarkers_ops.h) carries nothing from here — and
    // nothing from the WALL either (2026-08-31): a wall is a silence with a
    // greyed button beside it. THE ONE THAT
    // SPEAKS is the painted-edge term (2026-09-26, below): a landing past the
    // last column at this zoom has a producer — a Right press on a marker in
    // the song's last columns — and is no state the user can see.
    //
    // THE WHOLE REFUSAL SET IS ONE PREDICATE, AND IT IS THE FACE'S OWN
    // (2026-08-31): the guards
    // this prologue needs — loading, empty audio, empty selection, no
    // focus, a dead sample rate, a degenerate samples-per-pixel, a stale
    // focused index — plus each twin's WALL are exactly the terms of
    // marker_nudge_actionable (app_state.h), the Left / Right buttons' own
    // marker-lane arm, so the press asks the button's question rather than a
    // second spelling of it. The store the predicate reads is the ACTIVE
    // column's, which IS the calling twin's store: the one dispatch that
    // reaches either twin picks it by app.active_markers_view
    // (input_handler.cpp's marker-lane branch), so the index belt guards the
    // store the twin writes.
    // AND ITS PLACEMENT AHEAD OF THE COALESCE CALL IS THE POINT: a WALL NO-OP
    // TOUCHES NOTHING (architect's arc logic, planner-ruled 2026-08-31). A
    // physical press invalidates the coalescing stamp inside coalesce_gesture,
    // so a wall test BEHIND that call would let a press that reaches the wall
    // split an undo run while the GREYED button's tap is never delivered and
    // leaves the run whole — two presses at the same wall coalescing
    // differently. The discriminator is the FACE, not the card: a refusal the
    // button greys on runs BEFORE the stamp (neither road touches it), a
    // refusal that keeps a live face stays behind it (both poison alike). Every term here greys, so the whole set runs ahead (the rule at
    // Undo::coalesce_gesture).
    // AND IT IS ASKED OF THIS PRESS'S OWN STEP, not of a bare sign: the
    // predicate takes the step in its unit and the act hands it the one it is
    // about to commit — the same step the FACE hands it, both asking
    // horizontal_arrow_step for the active column (gui_input.h).
    // THE PAINTED-EDGE TERM is the one refusal of a position nudge that
    // CARDS: the prologue
    // reports it (r.off_edge) and the twins raise kMarkerNudgeOffEdgeCard
    // through their reason channel (the rule at marker_nudge_verdict's
    // declaration, app_state.h). The button greys on it, so a press reaches
    // this with it standing only where the live state moved since the KEYS
    // section's last publish (ui_key_tap's as-published gate). THE WARP
    // NUDGE'S ONE CARDED TERM, a governor that is a label reference, is
    // reported the same way (r.governor_kind) and raised by its act.
    const MarkerNudgeVerdict verdict = marker_nudge_verdict(app, audio, step);
    if (verdict != MarkerNudgeVerdict::Acts) {
        r.off_edge      = verdict == MarkerNudgeVerdict::OffEdge;
        r.governor_kind = verdict == MarkerNudgeVerdict::GovernorKind;
        return r;
    }
    // The undo-coalescing verdict, the FIRST thing past the refusals — a
    // rapid re-tap merges on the tap window plus its subject test
    // (architect 2026-08-01) — and it just has to run before
    // record_gesture stamps the burst in the tail.
    // IT STAYS AHEAD OF THE COLLAPSE, and that is load-bearing: the SUBJECT
    // the tap arm compares is read here, PRE-collapse, against what
    // record_gesture stamped POST-collapse in the tail; a steady run of taps
    // has already collapsed, so the two agree from the second press on.
    const bool merge = undo.coalesce_gesture(kind);
    const int focused = app.last_selected_marker;
    // HORIZONTAL MOVEMENT IS A FOCUS ACT (architect 2026-07-29): a 2+ selection
    // collapses to its focus here, and the playhead lands on that focus — the
    // land sitting at the CALLER of collapse_to_focused because the site that
    // hands the marker lane a focus is the site that owes it a land.
    // The step every caller runs after this is therefore always the singleton op.
    // THE BODY'S OWN STOP (architect 2026-07-30: a command that collapses
    // the selection to its point form takes the playhead with it; the stop
    // rule's THE BODIES KEEP THEIR OWN STOPS, at stop_playback_if_playing's
    // declaration, playback_lifecycle.h; the key's press has stopped at its
    // door ahead of this body), placed past the body's refusals: past
    // marker_nudge_actionable EVERY PRESS ACTS — a 2+ press collapses and lands
    // below, and a singleton's wall was the predicate's last term, so its step
    // moves the marker (a landing equals its origin only at the wall the step
    // points into, at any zoom; the warp nudge's singleton passed its own
    // step owner's "would move the marker") — and this is immediately ahead
    // of the first
    // write. ONE stop for both shapes; it precedes the land, which commits a
    // new cursor position.
    playback_lifecycle.stop_playback_if_playing();
    if (app.selected_markers.size() >= 2) {
        selection.collapse_to_focused();
        land_playhead_on_marker(app, audio, viewport, focused);
    }
    r.ok      = true;
    r.merge   = merge;
    r.focused = focused;
    return r;
}

int64_t position_nudge_landing(const AppState& app, const GuiAudio& audio,
                               int64_t orig_frame, HorizontalArrowStep step) {
    // The prologue's geometry refusals, asked here so a caller that has NOT
    // run the prologue — the buttons' face — gets the same answer the press
    // would give: nothing moves (the declaration says why).
    if (audio.total_frames() <= 0 || audio.sample_rate() <= 0) return orig_frame;
    if (current_samples_per_pixel(app, audio) <= 0.0) return orig_frame;
    const int64_t wall = audio.total_frames() - 1;
    int64_t D = 0;
    if (step.unit == HorizontalArrowStep::Unit::Hops) {
        // (1') THE HOP, the phase-reset column's arrow unit: `count` hops
        // of the engine's analysis lattice through the one hop owner the
        // iteration cells land through, under the LIVE map — the render's,
        // because a hop is the render's quantum and not a painted one. It may
        // answer a frame off the piece (below 0 when no window lies that far
        // left, past the end beyond the map's last anchor); the clamp below
        // is what lands it on the wall.
        D = phase_reset_hop_step_frame(orig_frame, step.count,
                                       live_warp_frame_map(app, audio)) -
            orig_frame;
    } else {
        // (1) THE MILLISECOND (architect 2026-11-15, the no-grid arc: "the
        // left-right nudge should be recalibrated to one millisecond left or
        // right"): `count` milliseconds OF THE DISPLAYED DOMAIN — the
        // marker's displayed image moved by exactly count ×
        // millisecond_frames, so one press moves the mark one
        // millisecond as shown — landed back through the DISPLAYED paint
        // basis, displayed_or_live_target_map, the SAME map the flag
        // painters read, at full precision, then snap_authored_frame, the
        // one double-to-authored route. In SOURCE view, the one view the
        // warp column's position nudge runs in (in target view its Left /
        // Right is the warp, and marker_nudge_verdict below never asks this
        // landing there), that map is
        // the empty identity map and the commit is the plain integer
        // orig ± the count; under a real map the same expression carries
        // the millisecond through the map both ways (the marker drag's own
        // shape, MarkerDragOps::apply_drag_motion).
        const std::vector<WarpFrameMapSegment>& map =
            displayed_or_live_target_map(app, audio);
        const double shown =
            map_source_to_target(static_cast<double>(orig_frame), map) +
            static_cast<double>(step.count) *
                static_cast<double>(
                    millisecond_frames(audio.sample_rate()));
        D = snap_authored_frame(map_target_to_source(shown, map)) -
            orig_frame;
    }
    // (2) walls win by clamping, in this marker's own headroom.
    if (D < -orig_frame)        D = -orig_frame;
    if (D > wall - orig_frame)  D = wall - orig_frame;
    // (3) the walls-win belt on the sum.
    int64_t committed = orig_frame + D;
    if (committed < 0)     committed = 0;
    if (committed > wall)  committed = wall;
    return committed;
}

// THE MARKER LANE'S WALL TERM FOR THE LEFT / RIGHT BUTTONS (architect
// 2026-08-31): declared in app_state.h, where the face reads it, and
// defined here beside the landing it compares. The order of its terms is the
// PROLOGUE'S OWN, so the face and the press agree at every one of them; the
// full reasoning — why a 2+ selection stays lit, why the geometry guards are
// terms, and why the step the face hands it is the press's own — is at the
// declaration.
MarkerNudgeVerdict marker_nudge_verdict(const AppState& a,
                                        const GuiAudio& audio,
                                        HorizontalArrowStep step) {
    using V = MarkerNudgeVerdict;
    if (a.loading || audio.total_frames() <= 0) return V::Refused;
    if (!marker_selection_standing(a)) return V::Refused;
    if (!marker_focus_standing(a)) return V::Refused;
    if (audio.sample_rate() <= 0) return V::Refused;
    if (current_samples_per_pixel(a, audio) <= 0.0) return V::Refused;
    const int f = a.last_selected_marker;
    if (f >= active_marker_count(a)) return V::Refused;  // the focused-index belt
    // A GROUP PRESS COLLAPSES AND LANDS before any wall is consulted, so it
    // always changes the screen: horizontal movement is a focus act (the
    // doctrine at the head of position_nudge.h) and the collapse is the
    // press's own committed act, not a prelude to the step.
    if (a.selected_markers.size() >= 2) return V::Acts;
    // WHERE THE NUDGE IS THE WARP (horizontal_gesture_warps, app_state.h:
    // the warp column in target view; architect 2026-12-24) the singleton's
    // terms are its GOVERNOR'S, asked of the act's own step owner
    // (tempo_nudge_step): a governor the cent step refuses on its kind, the
    // one carded term; else whether the press would move the marker — no
    // governor, a coincident one and the lock both ways, the governor's wall
    // (its bracket's end, or its deviation chain's last term's) the one way. No landing of a frame is asked: this nudge writes none,
    // so the wall and the painted edge below are not its terms.
    if (horizontal_gesture_warps(a)) {
        const TempoNudgeStep s =
            tempo_nudge_step(a, audio, f, step.count < 0 ? -1 : +1);
        if (s.governor.kind_refusal != nullptr) return V::GovernorKind;
        return s.moves() ? V::Acts : V::Refused;
    }
    // The active column's store through its one selector (app_state.h), which
    // answers each column's own frame.
    const int64_t orig    = active_marker_time_frame(a, f);
    const int64_t landing = position_nudge_landing(a, audio, orig, step);
    if (landing == orig) return V::Refused;                  // the wall
    // The painted-edge term (the rule at the declaration, app_state.h).
    if (source_frame_off_right_edge(a, audio, landing)) return V::OffEdge;
    return V::Acts;
}

bool marker_nudge_actionable(const AppState& a, const GuiAudio& audio,
                             HorizontalArrowStep step) {
    return marker_nudge_verdict(a, audio, step) == MarkerNudgeVerdict::Acts;
}

namespace {

// THE NUDGE'S MOVE (render.h's FlagWidthMotions, A MOVE, the rule; architect
// 2026-12-04): the nudge's one ask, at its one tail, after the store's write
// and reorder, the cursor's land and the camera — `prior` and `committed` the
// focused marker's authored frames before and after, `painted` the item basis
// the tail read the marker's painted place on before its writes. The stores'
// generations recorded (the asks' pattern, ask_flag_enter): a write by any
// other road then lands it. Every record on the two frames lands
// (land_flags_on: their ordinals may have shifted); the Move itself is the
// Moves' one body's (ask_flag_moves, app_state.h), a Move already running on
// this marker carried on from where it stands. Returns the moved flag's key
// after the act. THE CORNERS' CARRY, the drag commit's
// (MarkerDragOps::commit_drag): where the old frame is left empty and the new
// one holds the marker alone, the two keys are named (FlagCornerMorphs'
// `rekey`), so a corner's morph standing on the flag goes on under its new
// key; the tail's own pass consumes it.
CueKey ask_flag_move(AppState& app, const GuiAudio& audio, int64_t prior,
                     int prior_rank, int64_t committed,
                     const ItemViewportBasis& painted) {
    FlagWidthMotions& m = app.flag_widths;
    m.warp_generation  = app.warpmarkers.generation();
    m.phase_generation = app.phaseresetmarkers.generation();
    const uint64_t listing = marker_lane_listing(app);
    const bool phase = app.active_markers_view == 'P';
    const int focus = app.last_selected_marker;
    const int rank = phase ? cue_rank_on_frame(app.phaseresetmarkers.markers(),
                                               focus)
                           : cue_rank_on_frame(app.warpmarkers.markers(),
                                               focus);
    const auto on_frame = [&](int64_t frame) {
        std::size_t on = 0;
        const auto count = [&](const auto& v) {
            for (const auto& mk : v)
                if (mk.time_frame == frame) ++on;
        };
        if (phase) count(app.phaseresetmarkers.markers());
        else       count(app.warpmarkers.markers());
        return on;
    };
    if (on_frame(prior) == 0 && on_frame(committed) == 1) {
        app.flag_corners.rekey      = true;
        app.flag_corners.rekey_from = CueKey{listing, prior, 0};
        app.flag_corners.rekey_to   = CueKey{listing, committed, 0};
    }
    const CueKey key{listing, committed, rank};
    const std::vector<FlagWidthMotions::Move> running = m.moves;
    m.land_flags_on(listing, prior);
    m.land_flags_on(listing, committed);
    // THE MOVE'S TWO MAPS: from the map as painted (act_painted_target_map,
    // the map's blend's own start) to the map the act's decisions read
    // (displayed_or_live_target_map: live inside an act); one map but where
    // the act met a running blend.
    const std::vector<WarpFrameMapSegment>& pmap =
        act_painted_target_map(app, audio);
    const std::vector<WarpFrameMapSegment>& dmap =
        displayed_or_live_target_map(app, audio);
    FlagMoveBasis basis;
    basis.map      = pmap.empty() ? nullptr : &pmap;
    basis.to_map   = dmap.empty() ? nullptr : &dmap;
    basis.change   = painted.spp / 4.0;
    basis.vp_start = painted.vp_start;
    basis.spp      = painted.spp;
    basis.origin   = painted.lattice_origin;
    ask_flag_moves(app, {FlagMoveRow{prior, prior_rank, key}}, basis, running);
    return key;
}

} // namespace

void finish_position_nudge(
    AppState& app, const GuiAudio& audio, Viewport& viewport, Undo& undo,
    GestureKind kind, bool merged, int64_t prior_focused_frame,
    int prior_focused_rank, int64_t committed_focused_frame,
    NudgeCamera camera, GuiTargetRender& target_render) {
    // (a) settle the burst: re-stamp this press's kind for the next coalesce
    // test, or — on a MERGED press whose mutation returned the stores to the
    // burst entry's own snapshot — POP that entry, the byte-equal pop
    // (Undo::record_gesture owns the rule; `merged` is the verdict the
    // prologue's coalesce_gesture returned for this same press, carried down
    // the twin). It runs POST-mutation because that is where the answer exists.
    undo.record_gesture(kind, merged);
    // (b) dirty flags.
    undo.recompute_dirty();
    // (c) damage, and it is FULL: invalidate_waveform_area spans the
    // viewport's lanes through the waveform's bottom across the whole window
    // width (the rows above them owed a check, viewport.h), so ONE call covers
    // both halves of a moved marker — the flag box (a top-strip pixel, blitted
    // from the flag cache) and its stem, the playhead's line riding it (a
    // waveform pixel, painted live in the tone of the same pass's stem
    // record). (The flag cache's rebuild, run at this tail's end, damages
    // the moved cue and the line where its tone changed itself,
    // maybe_rebuild_flag_cache's tail; the full call stays — a nudge is a
    // discrete write, and the narrow damage serves the gestures' own motions
    // alone.) Verified 2026-08-01 (both nudge twins
    // reach here; the marker-moving routes were re-grepped against this rule and
    // every one of them — drop, delete, the disabled/inherits toggles, both
    // tempo steps, the drag commit, the flag-editor commit, the propagate paste,
    // the render-entry load-in-place and the undo restores — pays the same
    // full call).
    viewport.invalidate_waveform_area();
    // (e) playhead follows the nudged marker's committed frame through the
    // movement owner. THE SUBJECT'S PRIOR PLACE is captured first, for (f):
    // THE EXACT PLACE THE FOCUSED MARKER PAINTED AT before the write, on the
    // painted basis — the map as painted (act_painted_target_map: the
    // displayed map, or the map's blend's seat where the act met a running
    // blend, the Move's own start below) and the displayed map's twin
    // item_viewport_basis (architect 2026-09-24, strictly as painted;
    // 2026-12-07, the blend's seat) — so the hold answers the pixels the
    // user saw even
    // while a viewport job (a resize re-clamp, a target-map publish) has moved
    // the live viewport or map ahead of them. (A target-view POSITION nudge
    // exists only on the P column, which is no map input, so the mutation
    // leaves the map it painted under standing; the warp column's target-view
    // nudge is the warp and never reaches this tail.) Captured before (e), whose keep-visible
    // edge-align writes the live viewport; the item basis moves only with a
    // painted frame, so nothing between the step and here moves it.
    // AND WHERE A MOVE OF THIS MARKER RUNS AND HAS BEEN PAINTED (render.h's
    // FlagWidthMotions, A MOVE: repeat taps, a nudge mid-flight) THE PLACE IS
    // THE X ITS FLAG WAS LAST PAINTED AT — the column the pen saw, which a
    // held flight keeps the flag in while the committed frame's image runs
    // ahead by the camera's remaining travel — so the hold below and the new
    // Move's anchor keep the marker in that column across any number of taps.
    const ItemViewportBasis basis = item_viewport_basis(app, audio);
    double prior_subject_x = painted_x_of_source_frame_on_basis(
        app, audio, static_cast<double>(prior_focused_frame),
        act_painted_target_map(app, audio), basis.vp_start, basis.spp,
        basis.lattice_origin);
    if (const FlagWidthMotions::Move* running = app.flag_widths.find_move(
            CueKey{marker_lane_listing(app), prior_focused_frame,
                   prior_focused_rank});
        running != nullptr && running->painted)
        prior_subject_x = running->painted_x;
    viewport.move_playhead_to(
        source_frame_to_active_domain(app, audio, committed_focused_frame));
    // (f) THE CAMERA IS THE PRESS'S (NudgeCamera, gui_input.h — at every zoom
    // and on every column; the hold posture's answer (2026-09-23),
    // nudge_camera, read at the dispatch before this act and kept across it):
    // with the posture dark the press needs nothing beyond (e)'s own
    // keep-visible edge-align, which follows at the edge a marker the press
    // carries past it and centers one it finds off screen (Viewport's ONE
    // METHOD OF PAGING, viewport.cpp); with it standing the press
    // holds the column — the viewport is placed so the playhead (e)
    // just landed on the nudged marker paints in the column the marker
    // painted in before the nudge, clamped to the waveform's edge columns — at
    // every step, because each of them runs this tail. This tail is the nudge's CHANGED
    // path (each twin returns on its post-clamp identity no-op before reaching
    // it), so a walled press moves no camera — a 2+ press walled after its
    // collapse keeps the collapse and the land, and nothing more. The hold's
    // rule and body are at Viewport::hold_subject_column_after_nudge.
    // (The held column's camera move FLIES, its flag standing in its column
    // on the flight's share: the Move below, render.h's FlagWidthMotions,
    // A MOVE.)
    if (camera == NudgeCamera::HoldColumn)
        viewport.hold_subject_column_after_nudge(prior_subject_x,
                                                 /*flies=*/true);
    // (f') THE FLAG SLIDES (render.h's FlagWidthMotions, A MOVE; architect
    // 2026-12-04): asked after the write, the land and the camera, ahead of
    // the rebuild below, whose pass lays the flag at its first shown place;
    // the line seated on the land (e) left, and under the hold the flag
    // riding this act's flight.
    const CueKey moved =
        ask_flag_move(app, audio, prior_focused_frame, prior_focused_rank,
                      committed_focused_frame, basis);
    seat_flag_moves_line(app);
    if (camera == NudgeCamera::HoldColumn) hold_flag_move(app, moved);
    // THE FLAG CACHE REBUILT IN THE SAME EVENT (architect 2026-11-04,
    // paint_playheads' ONE-STATE RULE): (e) moved the cursor onto the
    // nudged marker's new frame, so the flag and the stem record the line
    // wears are laid out from the committed store before any frame paints —
    // else a frame served before the tick's rebuild shows the line and the
    // flag a step apart for a frame at every press.
    // Fingerprint-guarded (the store's generation moved), no plate render.
    viewport.refresh_flag_cache();
    // THE CORNERS' CARRY IS THIS PASS'S (ask_flag_move): consumed here, so a
    // later pass before the hook's lowering finds the morph under its new key
    // and carries nothing again.
    app.flag_corners.rekey = false;
    // (g) A POSITION NUDGE ENDS AN A/B AUDITION, needing no call of its own:
    // the follow at (e) and the prologue's collapse land both go through a
    // movement owner (the rule at Viewport::move_playhead_to, viewport.cpp).
    // Groups are never moved (the doctrine at the declarations), so there is
    // no extent to maintain here.
    // (h) view-independent target preview.
    target_render.trigger();
}
