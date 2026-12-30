#include "warpmarkers_ops.h"

#include "audio.h"
#include "input_handler.h"   // the group's camera (reland_written_group,
                             // show_subject_places)
#include "position_nudge.h"  // the shared position-nudge flesh (prologue,
                                  // step, commit tail) + the movement doctrine
#include "notifications.h"      // kTabReadOnlyCard (the value steps' lock),
                                // the off-edge nudge and drop cards, the
                                // drop's occupied-frame card
#include "warp_frame_map_build.h"
#include "warp_frame_map_view.h"
#include "target_render.h"
#include "warpmarkers.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

// Warp-authoring cluster: marker drop / delete / toggle / nudge / tempo
// operations on the warp store, reaching undo, selection, viewport, and
// playback_lifecycle through the struct's reference members; resolver and
// geometry helpers (resolve_inherited_tempo, current_samples_per_pixel,
// waveform_area, ...) are free functions.

// THE WARP STORE'S TARGET-VIEW TAIL (architect 2026-08-24; the drop
// 2026-12-24), one statement of a contract FIVE sites share: Ctrl+D
// (toggle_disabled), Ctrl+N (toggle_inherits), Delete
// (delete_selected_marker), the flag editor's payload commit
// (flag_editor.cpp) and THE DROP (drop_marker) — Ctrl+Shift+D and
// Shift+Delete running the Ctrl+D and Delete bodies (toggle_disabled_body,
// delete_selected_body, 2026-10-29). THE WARP COLUMN AUTHORS IN BOTH AUDIO
// VIEWS (the rule at horizontal_gesture_warps, app_state.h), and a status, an
// existence or a value edit made in target view changes the map the picture
// is drawn through. So each of the five owes the same tail when
// app.active_audio_view == 'T' — the flag-editor commit adding one
// term its siblings do not need, canonical_changed, because a commit
// that changed nothing serialized owes neither the kick nor the re-land (the
// argument is at that site):
//   1. viewport.kick_waveform_sync() — the synchronous re-warp, so the plate
//      takes the live map at the command boundary, or the map's blend toward
//      it (canvas_scroll.h's THE MAP'S BLEND), which a contact on the canvas
//      lands before the press aims anything — no divergence window for the
//      displayed-basis gestures (the phase drags) to ride out. These
//      five JOIN the target-view re-warp inventory, whose one owner is
//      Viewport::kick_waveform_sync's declaration (viewport.h).
//   2. The playhead's place under the new map. FOUR OF THE FIVE RE-LAND IT,
//      through Viewport::reseat_playhead_to and NEVER
//      through a movement owner: the marker's IMAGE moved out from under a
//      resting cursor and the cursor follows it, which is a TRANSLATION and
//      not a movement (the rule at Viewport::move_playhead_to, viewport.cpp).
//      The three sites that keep a
//      focus re-land on ITS post-change image; the delete keeps none and
//      re-lands the playhead's own musical instant instead (its site says how).
//      THE DELETE'S FORM IS THE WHOLE-MAP REWRITE'S, and it is not this
//      cluster's alone: the `h` view's WARP REVERT (input_key_dispatch.cpp)
//      and the restores take the same two lines — capture the instant before
//      the rewrite, re-land after it — through the restore's no-scroll
//      translation (Undo::reland_playhead_on). The reseat's caller
//      inventory is one owner, Viewport::reseat_playhead_to's definition
//      (viewport.cpp). THE DROP'S IS A MOVEMENT, in both audio views: a drop
//      is a point command that seats the playhead on the marker it creates
//      (Viewport::seat_playhead_on_drop), and in target view the seat is the
//      new marker's image under the map as it stands AFTER the insert, taken
//      past the kick.
//      AND THE CAMERA OF A SUBJECT OF SEVERAL MARKERS IS THE GROUP'S, IN BOTH
//      AUDIO VIEWS (architect 2026-12-30, A GROUP IS ONE SUBJECT): where
//      Ctrl+D, Ctrl+N or the label paste writes two markers or more the
//      cursor is translated onto the focus's image with no keep-visible and
//      the camera is the restore's answer over the range written
//      (reland_written_group, input_handler.h, the rule); and THE DELETE'S
//      CAMERA ANSWERS TO THE PLACES IT EMPTIED, one or several, the playhead
//      re-landing on its own instant as above (delete_selected_body's tail).
//   3. target_render.trigger(), view-independent.
// SOURCE VIEW ASKS NO RE-WARP OF THE MAP, AND THE FOCUS'S RE-LAND IS ASKED
// THERE TOO, FOR ITS KEEP-VISIBLE ALONE (architect 2026-12-29, of the tempo
// step on a marker off screen, one rule in both views: "number 2 agree"; and
// of the other edits on the selected marker: "Change the others so that they
// also work like the tempo step, so that it's not asymmetrical."). It is the
// identity domain: no plate there reads the map and no image moves in the
// song, so the re-land writes the cursor the value it holds, and what is left
// to act is the reseat's keep-visible — a focus on screen moves nothing, one
// the act found off screen is centered (Viewport's ONE METHOD OF PAGING,
// viewport.cpp). THAT PAGE IS THE RESEAT'S OWN: it kicks the plate as every
// page does (Viewport::reseat_playhead's moved branch), and the images' screen
// columns move with it. SO OF THE CONTRACT ABOVE SOURCE VIEW SHARES item 3
// and, of item 2, THE THREE SITES THAT KEEP A FOCUS, through
// Viewport::reseat_playhead_on_written_focus (a group's write through its
// twin and the group's camera, item 2's last paragraph); the delete, which
// keeps none, re-lands no cursor there and shows the places it emptied
// (architect 2026-12-30), and the drop's movement is both views' already. It
// is the cent step's own split, and the TEMPO WRITE'S TAIL
// (warp_tempo_write_tail, below) argues the re-land in full as the precedent
// these take. That body is not theirs to call: it is the TEMPO
// sites' shared tail (the two cent-step arms, the target-view nudge and the
// value drag's commit),
// whose subject is one field, while these five each argue a different subject
// — an existence, a status, a whole-map rewrite — and the delete re-lands the
// playhead's own musical instant rather than a focus. (THE TEMPO DRAG,
// architect 2026-12-24, writes that same field and takes the tail's answer
// in the hand's own form, at each write: the kick, a TOW in place
// of the reseat, and the trigger once at its lift — TempoDragOps,
// tempo_drag.cpp, which says why each differs; between two writes its
// picture is the map's blend held by the pen.)
// WHAT IS NOT HERE: THE TWO PLACEMENT GESTURES — the flag's marker drag
// (marker_drag.cpp) and the position nudge (nudge_selected_markers) — which
// move a warp marker's own frame and are SOURCE VIEW'S ALONE, where no plate
// depends on the map; in target view the same two gestures are the warp (the
// tempo drag, and nudge_governor_tempo through the tempo write's tail). And
// THE BPM FORM, which opens in either view and writes renders, never the map
// on screen.

// Index of the nearest marker strictly before `time_frame` that survives
// into the render, or -1 if none. Uses the same participation verdict as
// render resolution (effective_disabled: a marker is out if its own
// disabled flag is set, and by nothing else, 2026-10-29), so copy-previous
// copies the previous render-visible tempo rather than attributing to a marker
// the render ignores. It answers the nearest SURVIVOR, label refs included:
// stepping past a ref to the marker behind it, as the pass walk does, is
// drop_copy_previous_at_playhead's own loop, which re-applies this same
// survival test at each step. `time_frame` need not be present in `mv` —
// drop_copy_previous_at_playhead calls this with the prospective drop time
// before insertion, landing on the same slot insert_marker's lower_bound would
// place the new marker at, one step back. ITS SECOND READER is the governor's
// owner (tempo_governor_of, below; architect 2026-12-24), which asks it of a
// marker's own frame: the answer is that marker's GOVERNOR, the marker whose
// piece of the map it stands in, taken as answered — a label reference there
// refuses the sideways gesture, the cent step's own verdict, and is not
// stepped past.
int find_immediate_prior(const std::vector<GuiWarpMarker>& mv,
                          double time_frame) {
    auto it = std::lower_bound(
        mv.begin(), mv.end(), time_frame,
        [](const GuiWarpMarker& a, double t) { return a.time_frame < t; });
    int i = static_cast<int>(it - mv.begin()) - 1;
    while (i >= 0 && effective_disabled(mv, i)) --i;
    return i;
}

// THE GOVERNOR OF A WARP MARKER AND WHETHER A SIDEWAYS GESTURE MAY STEP IT —
// the contract, the four refusals and the readers are at the declaration
// (app_state.h). The terms in their order: the column, the index belt, the
// governor found, then the cent step's kind refusal (whose sentence the
// answer carries), the lock through the pointer's target rule, and this
// owner's own coincidence term.
TempoGovernor tempo_governor_of(const AppState& a, const GuiAudio& audio,
                                int marker) {
    TempoGovernor g;
    if (a.active_markers_view != 'W') return g;
    const std::vector<GuiWarpMarker>& mv = a.warpmarkers.markers();
    if (marker < 0 || marker >= static_cast<int>(mv.size())) return g;
    const int gov = find_immediate_prior(
        mv, static_cast<double>(mv[static_cast<size_t>(marker)].time_frame));
    if (gov < 0) return g;   // the first surviving marker has none
    g.index = gov;
    g.kind_refusal = tempo_cent_step_kind_refusal_for(a, gov);
    if (g.kind_refusal != nullptr) return g;
    if (!value_drag_target(a, gov, MarkerCell::Payload)) return g;
    // THE COINCIDENT GOVERNOR (the declaration's own term): a member of a
    // coincident run renders 1.00 whatever it holds, so no cent of it moves
    // the marker. The governor survives into the render, so the membership
    // is asked with no enabled test beside it.
    const std::set<int>& members = warp_red_flag_set_cached(
        a, audio.sample_rate(),
        static_cast<long>(audio.total_frames())).collapsed;
    if (members.count(gov)) return g;
    g.steps = true;
    return g;
}

void GuiWarpMarkersOps::drop_marker(double time_frame, bool inherit,
                                     int64_t tempo_cents,
                                     std::optional<double> scale) {
    if (audio.sample_rate() <= 0) return;
    // Marker creation is a commit: the position funnels through
    // snap_authored_frame like every other gesture commit, so the stored
    // value is a whole source frame. Every current caller passes an
    // integer-valued playhead frame, so the snap is the uniformity funnel,
    // not a rounding step. The wall check below IS the load guard's
    // comparison, exactly, applied to the snapped value.
    const int64_t drop_frame = snap_authored_frame(time_frame);
    // Structural warp wall: a warp marker's segment runs to the next
    // breakpoint (or to total_frames for the last marker), and
    // build_warp_frame_map refuses sub-frame segments, so a warp position
    // needs at least one source frame of headroom before EOF. That is this
    // body's only placement bound — a marker may sit arbitrarily close to
    // another. AN OCCUPIED FRAME IS ITS ONE CALLER'S REFUSAL (architect
    // 2026-11-11, the drop coincidence rule: drop_copy_previous_at_playhead
    // refuses a frame a warp marker already stands on before calling), so no
    // drop builds an exact-frame tie; a tie a nudge, a drag or a load left in
    // the store is still the render boundary's to collapse (to one 1.00
    // owner).
    // SILENT, AND IT HAS NO PRODUCER (re-derived 2026-08-30 under the
    // strictness ruling, which is why no card composes here): both drop roads
    // author AT the playhead — the `s` key (the Drop key on glass) through
    // drop_copy_previous_at_playhead and the empty-lane double tap through
    // the same body — and the drop's frame rests in [0, total-1]: in source
    // view it is the playhead's own, kept there by every writer's clamp, and
    // in target view the frame's one owner rests the map's inverse on this
    // same wall (drop_at_playhead_source_frame, app_state.h). So
    // the wall is a structural belt, not a refusal a press can meet; an error
    // arm exists iff a producer exists, so this breach wall is silent.
    if (drop_frame > audio.total_frames() - 1)
        return;
    // A DROP IS A MARKER MUTATION AND STOPS (architect 2026-10-14, the stop
    // rule at stop_playback_if_playing's declaration): the body's own stop,
    // past both refusals above and ahead of the insert. Both drop roads reach
    // this body behind an earlier stop: the Drop key's tap behind its door's,
    // the empty-lane double tap's second press behind its first tap's
    // placement.
    playback_lifecycle.stop_playback_if_playing();
    // THE DROP SPENDS THE SELECTION POSTURE (architect 2026-11-11, "single
    // drop should also, for symmetry"): the Add to Selection lamp goes out HERE, on the
    // accepted path alone — past this body's two silent returns and its one
    // caller's carded refusals (drop_copy_previous_at_playhead: the occupied
    // frame, the painted edge), ahead of the insert — so every road into the
    // warp drop (bare `s`, the Drop key, the empty-lane double tap) meets
    // it exactly once and a refused drop leaves the lamp lit. The class and
    // its inventory are at selection_consumed (app_state.h).
    selection_consumed(app);
    const auto& mv = app.warpmarkers.markers();
    GuiWarpMarker nm;
    nm.time_frame    = drop_frame;
    nm.tempo_inherits  = inherit;
    nm.tempo_cents     = tempo_cents;
    nm.tempo_scale     = scale;
    // NO DEVIATION CHAIN ON A NEW MARKER (architect approval 2026-09-18), and
    // it is the DEFAULT here rather than a clear: `tempo_cents` is the
    // RESOLVED TOTAL on every road into this body — bare `s` copying the
    // previous owner's value (drop_copy_previous_at_playhead), the Drop key
    // and the empty-lane double tap — so a drop writes that total as a PLAIN BASE. The chain
    // is the history of the decisions made on the marker the value came from,
    // and it stays with that marker.
    // Snapshot pre-mutation state for undo. Captured after the wall check
    // so rejected drops don't leave a no-op entry on the stack.
    std::vector<GuiWarpMarker> pre_state = mv;
    const int new_idx = app.warpmarkers.insert_marker(std::move(nm));
    // THE NEW FLAG ENTERS (FlagWidthMotions, render.h): the drop's ask, at
    // its one create body, right after the insert.
    ask_flag_enter(app, app.warpmarkers.markers(), new_idx);
    // Newly-dropped marker becomes the sole selection.
    selection.set_single_selection(new_idx);
    // THE IDENTITY HINT, AND A DROP OWES ONE (the contract and the producer
    // enumeration are at restore_touched_indices, app_state.h). The new row
    // does not exist in the entry's snapshot, so the UNDO side names nothing
    // and falls to the difference's empty answer — which is exactly right, an
    // undone drop resting no selection. touched_live names the inserted row, so
    // the counter-entry's swap hands the REDO the right index. It is the
    // exact answer rather than a needed one (2026-11-11): the drop's one
    // caller refuses an occupied frame, so the new marker is alone on its
    // frame and the hint-less difference would name the same row. (Inside
    // a coincident group of equal rows the two differ — insert_marker places
    // by lower_bound, marker_store.h, and lands a new row FIRST, while the
    // difference consumes equal rows front-to-back and names the LAST — which
    // is the deletes' reason for their hint.)
    undo.push_undo_warp(std::move(pre_state),
                        /*touched_snapshot=*/{}, /*touched_live=*/{new_idx});
    undo.recompute_dirty();
    viewport.invalidate_waveform_area();

    // THE TARGET-VIEW TAIL, the contract at the head of this file (architect
    // 2026-12-24: the drop acts in target view as in source view, one body):
    // a drop is an EXISTENCE edit, Delete's sibling, so in W+target the plate
    // re-warps synchronously. THE KICK IS OWED BECAUSE A DROP CAN CHANGE THE
    // MAP, AND IS HARMLESS WHERE IT DOES NOT. In the usual case the copied
    // tempo leaves every instant where it stood and the new marker only adds
    // a breakpoint on the line that was there: the map's identity (its hash,
    // the plate's fingerprint) moves, the mapping does not. THE MAPPING
    // ITSELF CHANGES IN TWO CASES: A LABEL REFERENCE'S PIECE CUT — the prior
    // survivor is a reference, whose piece now ends at the new marker and
    // still lasts its definition's duration, the rest taking the copied
    // tempo — and A LABEL DEFINITION'S PIECE CUT — the prior survivor, an
    // owner or a pass, defines a label: its piece, and with it the
    // definition's duration, now ends at the new marker, so every reference
    // to it re-times, and one standing BEFORE the drop moves the drop's own
    // image. (Either cut changes a reference's implied tempo too, and may
    // take it across the resolver's envelope.) AND ONE DROP CHANGES NOTHING
    // OF THE MAP, its hash included: with no surviving marker on frame 0, a
    // drop at the song's start replaces the resolver's synthetic 1.00 seed
    // with its like. The kick asks nothing of which case it is: it owes one
    // rebuild from the live map. Source view needs nothing: no plate there
    // depends on the map.
    if (app.active_audio_view == 'T') viewport.kick_waveform_sync();
    // Seat the playhead on the just-dropped marker. The drop is authored
    // AT the playhead (drop_copy_previous_at_playhead — the `s` command, the
    // Drop key and the empty-lane double tap). In SOURCE view
    // source_frame_to_active_domain is the identity, so this re-affirms the
    // sample the playhead holds — the marker is created under the playhead
    // and the playhead simply stays there. In TARGET view it is THE NEW
    // MARKER'S IMAGE UNDER THE MAP AS IT STANDS AFTER THE INSERT, read past
    // the kick above (whose reclamp rests the camera on the live total): the
    // playhead's own target frame where the map kept every instant, to the
    // whole-frame rounding of the round trip, and the marker's new place
    // where the drop moved it: a label reference's piece cut at the drop, or
    // a definition's piece cut with a reference to it standing before the
    // drop (the two cases above; the seat reads the map after the insert
    // for them). It is not a selection
    // sync. Done last so invalidations
    // in the helper don't double-paint with the ones above.
    const int64_t sample = source_frame_to_active_domain(app, audio, drop_frame);
    // The seat is a movement owner, and the drop then lands as Tab does —
    // centered at the working zoom, arming the hold (architect 2026-10-29);
    // off it a standing hold is inherited (Viewport::seat_playhead_on_drop).
    viewport.seat_playhead_on_drop(sample);
    // A DROP IS A POINT COMMAND (architect 2026-07-29): it seats the playhead
    // on the marker it creates and single-selects it, the seat above being a
    // movement owner whose camera is the Tab walk's (architect 2026-10-29) and
    // which keeps a standing hold bit where the walk does not arm (architect
    // 2026-10-12). PAST EVERY REFUSAL by
    // construction, which still matters because the seat is a movement: the
    // callers' gates (read-only, the
    // double tap's own in-area test) return before calling at all, and this
    // function's own two refusals — no sample rate, and a drop_frame past the
    // EOF wall — return above, before the insert. So a refused drop reaches
    // neither the insert nor the seat.
    // THE CAMERA AND THE MAP'S BLEND ARE THE ACT'S, with no code here
    // (canvas_scroll.h's THE CAMERA IN FLIGHT, THE LADDER's THE CAMERA RIDES
    // THE BLEND and THE MAP'S BLEND): in target view the drop's map is
    // another than the one its act began on — by its hash, the new
    // breakpoint's, even where the mapping stood — and THE PICTURE GLIDES,
    // as after every act that changed the map (architect 2026-12-24: "a
    // drop or a delete happens instantly, but then causes a gliding motion
    // so that the waveform catches up"; the rule for every act 2026-12-25),
    // A CAMERA THE SEAT'S WALK MOVED GLIDING WITH IT, ONE MOTION ON ONE
    // SHARE (architect 2026-12-25): the act's end, which finds the map's
    // word changed, starts the map's blend from the map as painted to the
    // live map and flies the camera shown to its landing on that blend's
    // share. It shows the travel a cut reference's or a cut definition's
    // piece made, the new flag and the playhead's line on it arriving in
    // the column the camera chose; where every instant kept its place the
    // motion is the camera's own travel (the blend's a rounding's residue,
    // or the picture simply the same one and the camera flying by its
    // marks), the new flag entering alike. THE DOUBLE TAP'S DROP IS AN ACT
    // FOR THE CAMERA TOO, its bracket its own body's
    // (create_marker_at_empty_lane; canvas_scroll.h's THE PEN'S TWO ENDS
    // THAT ARE ACTS). THE ONE DROP THAT LEAVES THE HASH STANDING, onto the frame-0
    // seed (above), is the same picture: no blend, and its camera may fly
    // as in source view.

    // The view-independent preview trigger: a warp edit changes the rendered
    // target buffer in either audio view.
    target_render.trigger();
}

// `s` (W view): drop an explicit owner that copies the immediate-prior
// marker's effective tempo (base x scale), via the shared resolver the VALUE
// PAIR also reads — Ctrl+Shift+J's clipboard copy and Ctrl+J's jump to the
// marker the value came from (resolved_marker_payload).
// A LABEL REF IS SKIPPED TO THE MARKER BEHIND IT (architect 2026-09-13, the
// drop taking the rule the pass inheritance walk took the same day,
// resolve_inherited_tempo in warp_frame_map_build.h): when the prior survivor
// is a label ref, the drop steps back past every surviving ref to the nearest
// earlier non-ref survivor and copies THAT marker's value. Copying the ref's
// resolved effective value would freeze a literal of the pre-drop value, but
// inserting this marker re-deforms the ref's own segment so the ref's
// effective value shifts — the new marker would then hold a value the ref no
// longer carries. So skip the ref to the owner behind it, never its implied
// rate, exactly as a pass at this slot would. Falls back to base 1.0 / no
// typed scale when no non-ref survivor precedes the drop (possible: the store
// may be empty, the playhead may sit before the first marker — marker zero is
// an ordinary, deletable marker — or only refs may precede it), which is the
// frame-0 seed's value, or the walk's own no-owner answer when a ref itself
// sits at frame 0.
//
// Copy-previous is PROJECTION TRUTH end to end: the copied value is the tempo
// that RENDERS after the prior marker, marker_effective's answer. A COINCIDENT
// MEMBER reads 1.00 there whatever its kind (architect 2026-11-17: "they both
// get 1.0 as their effective tempo"; the render's stage 2 makes every enabled
// member a plain 1.00 owner with no labels), so the step ENDS at a member —
// the non-ref marker it lands on, OR A REF IT WOULD PASS, which the render
// likewise turns into an owner that ends the pass walk — and copies its 1.00.
// The membership is the red-flag cache's `collapsed` set, the parser's
// classifier (warp_coincident_members) memoized on the store. Every index the
// step visits survives by construction (find_immediate_prior and the loop's
// own survival test; a disabled ref is stepped over as the projection never
// held it).
//
// AN OCCUPIED PLACE REFUSES WITH A CARD (architect 2026-11-11, THE DROP
// COINCIDENCE RULE: "coincident (exact frame) warp marker drops are never
// intentional"; architect 2026-11-15, the place widened past the exact
// frame; architect 2026-11-17, the coincidence the parser's): where a warp
// marker — enabled or disabled — already coincides with the playhead's frame,
// the same frame or under one millisecond (drop_at_playhead_coincides,
// app_state.h; the test's owner warp_marker_in_vicinity_of,
// warp_frame_map_view.h, over warp_frames_coincide), the
// drop returns kMarkerDropOccupiedCard for its dispatcher to raise, ahead of
// any write. Asked here, in the body, so every road into the warp drop meets
// it (bare `s`, the Drop key and the empty-lane double tap). So the copy-previous walk
// below never runs for a frame a marker holds: find_immediate_prior looks
// strictly before a frame that is free.
//
// THE PAINTED EDGE REFUSES WITH A CARD (architect 2026-09-26, strictly as
// painted): a playhead in the song's last half-column — End at the whole-song
// zoom — would author a marker no viewport paints at this zoom
// (drop_at_playhead_off_edge, app_state.h), so the drop returns
// kMarkerDropOffEdgeCard for its dispatcher to raise, ahead of any write.
// THE OCCUPIED FRAME IS ASKED FIRST, the phase-reset drop's order and
// reason (drop_phase_reset_lead_in_at_playhead): the edge's "at this zoom"
// promises a place zooming in would free, and an occupied frame is not one.
GuiOpRefusal GuiWarpMarkersOps::drop_copy_previous_at_playhead() {
    if (audio.sample_rate() <= 0) return std::nullopt;
    if (drop_at_playhead_coincides(app, audio))
        return GuiOpRefusal{kMarkerDropOccupiedCard};
    if (drop_at_playhead_off_edge(app, audio))
        return GuiOpRefusal{kMarkerDropOffEdgeCard};
    const int64_t src_frame = drop_at_playhead_source_frame(app, audio);
    const double t = static_cast<double>(src_frame);
    const auto& mv = app.warpmarkers.markers();
    int                   prev_idx = find_immediate_prior(mv, t);
    int64_t               base_cents = 100;
    std::optional<double> scale;
    const std::set<int>& members = warp_red_flag_set_cached(
        app, audio.sample_rate(),
        static_cast<long>(audio.total_frames())).collapsed;
    // Step back past surviving label refs that are no members; a member met
    // on the way ends the step (it reads 1.00, the head's paragraph).
    while (prev_idx >= 0) {
        if (members.count(prev_idx)) break;
        if (mv[prev_idx].label_ref.empty()) break;
        --prev_idx;
        while (prev_idx >= 0 && effective_disabled(mv, prev_idx)) --prev_idx;
    }
    // The prior's projection value (an owner, a pass through the same walk
    // the render runs, incl. the frame-0 seed, or a member's 1.00) through
    // marker_effective; no prior keeps the frame-0 seed's 1.00.
    if (prev_idx >= 0) {
        const MarkerEffective eff = marker_effective(
            slice_to_warp_markers(mv), prev_idx, audio.sample_rate(),
            audio.total_frames());
        base_cents = eff.base_cents;
        scale      = eff.scale;
    }
    drop_marker(t, /*inherit=*/false, base_cents, scale);
    return std::nullopt;
}

// Deleting an owning marker lets downstream pass markers re-resolve to the
// next earlier owner, the same live re-resolution that disabling an owner
// already produces; no values are frozen on delete.
//
// PLAIN DELETE (architect 2026-10-29, kept as it was): each selected marker
// goes and nothing else. A selected DEFINITION's references stay, go
// dangling, play as recorded (the resolver's 1.00 normalization) and paint
// struck. SHIFT+DELETE is the carrying form (delete_selected_with_references
// below): every selected marker AND every reference to every selected label
// definition, selected or not — "Shift delete should be disabled unless one
// member of the selected group is a label definition" — a mixed selection's
// non-definitions deleted as the plain delete deletes them.
void GuiWarpMarkersOps::delete_selected_marker() {
    delete_selected_body(/*with_references=*/false);
}

void GuiWarpMarkersOps::delete_selected_with_references() {
    delete_selected_body(/*with_references=*/true);
}

void GuiWarpMarkersOps::delete_selected_body(bool with_references) {
    // THE SUBJECT REFUSAL READS ITS ONE OWNER (marker_selection_standing,
    // app_state.h — 2026-08-30, when the Delete button's face began reading
    // the same fact through marker_selection_verb_actionable). SILENT, and
    // deliberately so: the Delete dispatch arm asks the composed predicate
    // ahead of this call and CARDS the refusal there (input_handler.cpp), so
    // this is the belt and a card here would be the second for one press.
    // The shifted form's own refusal, no selected definition, is belted the
    // same way on its own owner (marker_selection_holds_label_definition),
    // the Shift+Delete arm carding it.
    if (!marker_selection_standing(app)) return;
    if (with_references && !marker_selection_holds_label_definition(app))
        return;
    const auto& mv = app.warpmarkers.markers();

    // THE STALE-INDEX BELT, ONE POLICY FOR EVERY VERB THAT ITERATES THE SELECTION
    // (architect 2026-07-30): a stale member is SILENTLY SKIPPED and the rest of
    // the batch proceeds, as in the sibling verbs (both toggle_disabled arms,
    // toggle_inherits, both tempo-step arms). This is a belt against a
    // sanitization invariant — the selection
    // layer keeps its indices live, so nothing here is reachable — and a
    // belt reports nothing and refuses nothing. Any LIVE marker
    // is deletable: the parser resolver normalizes whatever arrangement remains at
    // render/preview time (a missing frame-0 owner gets the silent 1.00 seed; a
    // dangling ref becomes a plain 1.00 owner with one stderr line per timestamp),
    // so the GUI allows every state.
    std::vector<int> live_idx;
    live_idx.reserve(app.selected_markers.size());
    for (int idx : app.selected_markers) {
        if (idx < 0 || idx >= static_cast<int>(mv.size())) continue;
        live_idx.push_back(idx);
    }
    // THE CARRIED REFERENCES (Shift+Delete): every row whose label_ref names
    // a label a selected definition defines, selected or not, joins the
    // deleted rows. The set stays ascending and duplicate-free, so the
    // descending removal and the identity hint below read it as they read
    // the plain selection. With two definitions of one label, one of them
    // selected, the references still go: the act deletes the references to
    // every selected definition's LABEL, which is what a reference names.
    if (with_references) {
        std::vector<std::string> labels;
        for (int idx : live_idx) {
            const std::string& def = mv[static_cast<size_t>(idx)].label_def;
            if (!def.empty()) labels.push_back(def);
        }
        std::set<int> rows(live_idx.begin(), live_idx.end());
        for (int i = 0; i < static_cast<int>(mv.size()); ++i) {
            const std::string& ref = mv[static_cast<size_t>(i)].label_ref;
            if (ref.empty()) continue;
            if (std::find(labels.begin(), labels.end(), ref) != labels.end())
                rows.insert(i);
        }
        live_idx.assign(rows.begin(), rows.end());
    }
    // Nothing live to delete: no snapshot, no undo entry, no damage — the
    // "only on real change" shape of the sibling group verbs.
    if (live_idx.empty()) return;
    // A DELETE IS A MARKER MUTATION AND STOPS (architect 2026-10-14, the
    // stop rule at stop_playback_if_playing's declaration), past the
    // two returns above and ahead of the first removal.
    playback_lifecycle.stop_playback_if_playing();

    // THE PLAYHEAD'S OWN MUSICAL INSTANT, in SOURCE frames and read while the
    // OLD map still stands — the subject of this op's target-view re-land (the
    // family contract at the head of this file). A delete leaves NO FOCUS to
    // re-land on: the selection clears below, so the cursor itself is what has
    // to survive the re-warp. active_domain_to_source_frame
    // (warp_frame_map_view.h) is the product's one inverse for a bare frame —
    // the identity in source view, the memoized target map's inverse in target
    // view — so this costs two compares in source view and is read
    // unconditionally.
    const int64_t playhead_source_frame =
        active_domain_to_source_frame(app, audio, app.playhead_cursor_sample);

    // Capture the snapshot before mutating so the undo can restore the pre-delete
    // state.
    std::vector<GuiWarpMarker> pre_state = app.warpmarkers.markers();
    // THE PLACES THE DELETE EMPTIES, its camera's subject (the tail below):
    // the authored frame of every row it removes, the carried references
    // among them on the shifted form.
    std::vector<int64_t> emptied;
    emptied.reserve(live_idx.size());
    for (int idx : live_idx)
        emptied.push_back(pre_state[static_cast<size_t>(idx)].time_frame);
    // Delete in descending order so earlier indices stay valid (live_idx is
    // ascending — app.selected_markers is an ordered set and the skip above
    // preserves its order; the shifted form's union is rebuilt from a set).
    for (auto it = live_idx.rbegin(); it != live_idx.rend(); ++it) {
        app.warpmarkers.remove_marker(*it);
    }
    // THE DELETED FLAGS EXIT (FlagWidthMotions, render.h): the delete's ask,
    // the rows named in the store as it stood before.
    ask_flag_exits(app, pre_state, live_idx);
    // A DELETE RESTS AN EMPTY SELECTION (architect 2026-07-30): there is no
    // span state to write into — the region IS the trim — and the delete
    // leaves the trim exactly as it found it. Where another marker stands
    // exactly on the playhead (a coinciding stack's member left), the act's
    // end seats it (GuiInputHandler::settle_selection_on_playhead, architect
    // 2026-12-17: the delete is a store edit).
    selection.clear_selection();
    // THE IDENTITY HINT, AND A DELETE OWES ONE (the contract and the producer
    // enumeration are at restore_touched_indices, app_state.h). live_idx names
    // the deleted rows in the PRE-delete store — the carried references
    // included on the shifted form — which is precisely this entry's
    // snapshot, so an undo re-selects the rows it just put back. It has to: a
    // deleted row need not be the LAST of a coincident group, and the
    // hint-less difference consumes equal rows front-to-back, so it
    // would name the last of two equal rows — a surviving twin, silently, both
    // painting at one column. The LIVE side names nothing: the rows are gone,
    // and a redone delete selects none of its own, exactly as the act does;
    // where a marker still stands exactly on the playhead (a twin of a
    // coincident group deleted down by one), the act's end selects it by
    // coincidence, as a view switch would (Undo::restore_visual_tail, NO
    // MARKER; GuiInputHandler::settle_selection_on_playhead, architect
    // 2026-12-07, 2026-12-17).
    undo.push_undo_warp(std::move(pre_state),
                        /*touched_snapshot=*/std::move(live_idx),
                        /*touched_live=*/{});
    undo.recompute_dirty();
    viewport.invalidate_waveform_area();
    // THE TARGET-VIEW TAIL, the family contract at the head of this file. A
    // delete reshapes the map from the deleted marker onward, so in W+target
    // the plate re-warps and the PLAYHEAD re-lands — on its own musical
    // instant, captured above, because the delete clears the selection and
    // leaves no focus whose image could be the subject. THE PICTURE THEN
    // GLIDES with no code here (canvas_scroll.h's THE MAP'S BLEND, WHERE IT
    // STARTS; architect 2026-12-24, 2026-12-25): the act's end finds the
    // map changed and starts the blend, a camera the re-land below pages
    // riding it. (THE HOLD POSTURE is left to the chokepoint here as at
    // every reseat: the delete leaves no held marker to ask of.)
    // DELETE CENTERS THE PLACE IT EMPTIES, IN BOTH AUDIO VIEWS (architect
    // 2026-12-30, every act that has a subject brings it on screen centered;
    // the phase-reset delete the same, so both columns): the camera is the
    // group's over the places removed, each as it stands in the view shown
    // after the act (show_subject_places, input_handler.h: on screen nothing
    // moves; found off screen, centered, flying; a range of several removed,
    // the carried references of the shifted form among them, centered on its
    // midpoint, or zoomed out where it cannot fit). THE PLAYHEAD IS AS IT
    // WAS: in source view no cursor is written; in target view it re-lands
    // on its own instant, and where ONE marker went, whose place is that
    // instant (the playhead rests on the focus), through the reseat and its
    // keep-visible, which is then the camera's whole answer, the place it
    // shows standing on screen behind it; where SEVERAL went, through the
    // translation, no scroll toward the playhead deciding the range's camera
    // first. The selection the act leaves is the coincidence rule's, at the
    // act's end.
    if (app.active_audio_view == 'T') {
        viewport.kick_waveform_sync();
        const int64_t instant =
            source_frame_to_active_domain(app, audio, playhead_source_frame);
        if (emptied.size() >= 2) viewport.translate_playhead_to(instant);
        else                     viewport.reseat_playhead_to(instant);
    }
    show_subject_places(app, audio, viewport, emptied);
    target_render.trigger();
}

// Ctrl+N: convert the tempo source of EVERY SELECTED MARKER, EACH FLIPPING
// ITS OWN STATE (architect 2026-11-19: "Toggle inherit should work
// on multiple. ... It should be like toggle disable, which does work on
// multiple."; put back to him as "toggle inherit on every selected marker,
// each its own flip, a follower freezing at the tempo it sounds at before the
// press": "Number four. Agree."). A GROUP VERB in toggle_disabled's shape
// (the group-verb doctrine at the head of position_nudge.h): no collapse to
// the focus, the selection kept.
// Cache-free — the only stored state on a pass marker is `tempo_inherits =
// true` plus inert defaults. THREE INPUT CASES, per member:
//   - owning   → pass: inert defaults; label_def preserved; iter bracket
//                cleared (the pass is iter-ineligible).
//   - pass     → owning: freeze the resolved tempo/scale at this moment;
//                label_def preserved.
//   - label_ref → pass: clear the ref; inert defaults; iter bracket cleared
//                (the pass is iter-ineligible).
// EVERY MEMBER IS RESOLVED AGAINST THE STATE BEFORE THE PRESS, which is what
// makes the members independent and the result independent of their order:
// each arm's branch reads the member's PRE-PRESS row (mv_const), and the
// freeze reads marker_effective over `resolved_src`, sliced once from that
// same pre-state — no arm reads `proposed`, where an earlier member's new
// state stands, and each member writes its own row of `proposed` alone (the
// selection is a set, so no index is visited twice). So a follower that
// becomes an owner freezes the tempo it SOUNDS AT before the press, whatever
// its predecessors became in the same press. THE CONSEQUENCE, told to him and
// accepted (2026-11-19): AN OWNER AND ITS FOLLOWER BOTH SELECTED SWAP ROLES —
// the owner becomes a pass and the follower an owner at the old owner's
// tempo.
// Eligibility LOSS (both → pass cases) clears the iter bracket so a hidden
// bracket cannot resurrect through a later pass → owner freeze against a
// different frozen base; undo is the sanctioned restore route (this gesture
// pushes a pre-state snapshot carrying the fields). Tempo changes never clear
// (the adjust_tempo_cents symmetry).
// The first marker is togglable like any other: a pass at frame 0 is
// normalized by the parser resolver at render/preview time (the
// inheritance walk falls back to tempo 1.00 when no owner precedes it) —
// nothing gates this gesture.
void GuiWarpMarkersOps::toggle_inherits() {
    // THE LEADING REFUSAL IS ONE PREDICATE (inherit_toggle_actionable,
    // app_state.h — 2026-08-30): the P view, an empty selection. The Toggle
    // inherit button's face reads the same predicate, so the act and the
    // glyph are one decision. SILENT: the dispatch arm asks the same
    // predicate ahead of this call so it can NAME the refusal on a card
    // (input_handler.cpp), and one press owes one card, so this stays the
    // belt.
    if (!inherit_toggle_actionable(app)) return;
    // NO PLAYHEAD LAND AHEAD OF THE WRITE, toggle_disabled_body's shape
    // (2026-11-19): the act hands the marker lane no new focus — the
    // membership and the focus stand as they were — and the site that hands
    // the lane a new focus is the site that owes it a land (the rule at
    // land_playhead_on_marker, input_pointer.cpp). The playhead stands on
    // the focus: the routes that seat a focus land on it, the live page's
    // playhead moves clear the selection, and the `h` view's own playhead
    // moves — its waveform tap, its Home / End, its LEFT / RIGHT — which
    // leave a live selection standing under the view, end it at the view's
    // exit where they left its focus (close_history_mode; architect
    // 2026-12-07). So this verb, like DISABLE, leaves the playhead where it
    // stands in source view (architect 2026-11-20: agreed), the camera alone
    // moving there, to center a focus the press found off screen (architect
    // 2026-12-29) or, over a selection of several, to show their whole range
    // (architect 2026-12-30). In target view the focus's IMAGE moves with the
    // map. The tail below re-lands it in both.
    const auto& mv_const = app.warpmarkers.markers();
    std::vector<GuiWarpMarker> proposed = mv_const;
    // Resolve via marker_effective (slice once, from the PRE-PRESS store —
    // the head's rule) — the projection-aware walk, NOT the raw backward
    // walk. Freezing a pass into an owner must land the value the render
    // produces: where the nearest prior owner is a coincident
    // member, the render makes it a plain 1.00 owner, so the raw walk's
    // authored member value (e.g. 150) would silently change the rendered
    // bytes. marker_effective resolves a surviving non-member pass against
    // that same projection, and a member pass to its own 1.00 (architect
    // 2026-11-17), keeping the freeze lossless (resolve_inherited_tempo's
    // contract).
    const std::vector<WarpMarker> resolved_src = slice_to_warp_markers(mv_const);
    bool changed = false;
    for (int idx : app.selected_markers) {
        if (idx < 0 || idx >= static_cast<int>(proposed.size())) continue;
        // The branch reads the member's pre-press row, the write goes to its
        // own row of `proposed` (the head's rule).
        const GuiWarpMarker& was = mv_const[static_cast<size_t>(idx)];
        GuiWarpMarker& m = proposed[static_cast<size_t>(idx)];
        // THE DEVIATION CHAIN IS THE TEMPO'S SPELLING, so it goes wherever
        // the tempo goes (architect approval 2026-09-18). A marker that
        // STOPS OWNING loses it with the value — and the undo entry puts
        // both back together, exactly as it already restores the tempo —
        // while a pass that STARTS owning takes the resolved owner's TOTAL
        // as a PLAIN BASE: the chain is the history of the decisions made on
        // the marker it came from, and copying it here would claim a history
        // this marker never had. The two non-owner arms clear explicitly; the
        // freeze arm has nothing to clear, a pass carrying no chain by
        // grammar, and simply writes no terms.
        if (!was.label_ref.empty()) {
            m.label_ref.clear();
            m.tempo_inherits = true;
            m.tempo_cents    = 100;
            m.tempo_scale.reset();
            m.tempo_deviation_cents.clear();
            // A CARRIER LOSS TAKES THE TIE WITH THE BRACKET (2026-09-19): a
            // marker that stops owning its tempo can be neither a leader nor
            // a follower, so leaving the group id behind would let a
            // non-carrier govern somebody's cells.
            clear_iter_bracket(m);
            m.iter_tie_group = 0;
        } else if (was.tempo_inherits) {
            const MarkerEffective eff =
                marker_effective(resolved_src, idx, audio.sample_rate(),
                                 audio.total_frames());
            m.tempo_inherits = false;
            // base_cents == 0 is marker_effective's "could not resolve"; from
            // a pass it is unreachable (resolve_inherited_tempo returns 100 or
            // a bracketed owner value, never 0), so this mirrors the raw
            // walk's no-owner {100, nullopt} fallback defensively.
            if (eff.base_cents != 0) {
                m.tempo_cents = eff.base_cents;
                m.tempo_scale = eff.scale;
            } else {
                m.tempo_cents = 100;
                m.tempo_scale.reset();
            }
        } else {
            m.tempo_inherits = true;
            m.tempo_cents    = 100;
            m.tempo_scale.reset();
            m.tempo_deviation_cents.clear();
            // The owner->pass arm's own carrier loss, the ref arm's clause
            // above verbatim: the bracket goes and the tie with it.
            clear_iter_bracket(m);
            m.iter_tie_group = 0;
        }
        changed = true;
    }
    // A belt, silent: past the predicate every live member's arm writes its
    // row, so only a selection of stale indices alone (the selection layer
    // keeps them live) falls here.
    if (!changed) return;
    // A PASS/OWNER CONVERSION IS A MARKER MUTATION AND STOPS (architect
    // 2026-10-14, the stop rule at stop_playback_if_playing's
    // declaration), past the refusal and the no-change return and ahead of
    // the store write — toggle_disabled_body's seat, this act's first write
    // being the store's.
    playback_lifecycle.stop_playback_if_playing();
    std::vector<GuiWarpMarker> pre_state = mv_const;
    app.warpmarkers.markers_mut() = std::move(proposed);
    // ONE ENTRY PER PRESS FROM THE PRE-STATE, with no identity hint, the
    // sibling's: the hint-less difference of restore_touched_indices
    // (app_state.h)
    // finds every member's row changed, so an undo or a redo re-selects the
    // members (the earliest the focus).
    undo.push_undo_warp(std::move(pre_state));
    undo.recompute_dirty();
    viewport.invalidate_waveform_area();
    // THE TARGET-VIEW TAIL, the family contract at the head of this file. A
    // pass/owner conversion changes the tempo that sounds from each member
    // on, so in W+target the plate re-warps and the FOCUS re-lands on its
    // post-toggle image; in W+source nothing re-warps and the re-land is
    // asked for its keep-visible alone, a focus found off screen centered
    // (architect 2026-12-29). The focus is a member of the toggled selection
    // by the never-parked rule; a selection resting without one simply skips
    // the re-land, the toggle having nothing to follow.
    // A GROUP IS ONE SUBJECT (architect 2026-12-30): a selection of two
    // markers or more, every one of them written, takes the group's camera,
    // the restore's answer over their range, the playhead and the hold the
    // focus's as ever (reland_written_group, input_handler.h, the rule).
    if (app.active_audio_view == 'T') viewport.kick_waveform_sync();
    const auto& mv_post = app.warpmarkers.markers();
    const int f = app.last_selected_marker;
    std::vector<int> written;
    for (int idx : app.selected_markers)
        if (idx >= 0 && idx < static_cast<int>(mv_post.size()))
            written.push_back(idx);
    if (written.size() >= 2) {
        reland_written_group(app, audio, viewport, written);
    } else if (f >= 0 && f < static_cast<int>(mv_post.size())) {
        // The hold goes out where the write moved the focus's own image
        // (Viewport::reseat_playhead_on_written_focus).
        viewport.reseat_playhead_on_written_focus(
            source_frame_to_active_domain(app, audio, mv_post[f].time_frame));
    }
    target_render.trigger();
}

// Ctrl+D: toggle the disabled flag on each selected marker — EACH SELECTED
// MARKER FLIPS ITS OWN FLAG AND CARRIES NOTHING (architect 2026-10-29: "make
// Ctrl+D the default of disabling only the single marker"). A DEFINITION
// DISABLED ALONE leaves its references enabled, and the render cannot honor
// them: a marker's participation is its own flag alone
// (marker_effectively_disabled, warp_frame_map_build.h), so each reference
// finds no definition among the survivors, plays as recorded (the
// resolver's 1.00 normalization) and paints STRUCK — "isn't that what we already do for
// delete?" Re-enabling the definition restores every reference with no flag
// residue, a reference's state being its own flag, which this act never
// touched. Re-enabling a definition beside a live successor of its label
// (one typed while it was disabled, which the flag editor admits —
// label_def_taken, warpmarkers.h) makes TWO ENABLED DEFINITIONS OF ONE
// LABEL: legal, and the render honors neither — both definitions and every
// reference to the label strike (warp_ambiguous_label_defs and stage 5's
// ambiguous arm), "the sane fallback". The carrying form is Ctrl+Shift+D,
// below.
void GuiWarpMarkersOps::toggle_disabled() {
    toggle_disabled_body(/*with_references=*/false);
}

// Ctrl+Shift+D: THE CARRYING FORM (architect 2026-10-29: "for symmetry, give
// it a shift form"; "Shift Ctrl+D only works if one of the group is a label
// definition"). Every selected marker flips its own flag as Ctrl+D's does,
// and for each toggled DEFINITION every reference to its label in the store,
// selected or not, is WRITTEN to the definition's new state — written, not
// cleared, the reference's state being its own flag — so the definition and
// its references go together, both ways. A selected reference whose
// definition this same act toggles takes the definition's state rather than
// flipping on its own; a mixed selection's other members flip as Ctrl+D
// flips them. Two toggled definitions of one label ending in different
// states (both selected, one disabled and one enabled before the press)
// leave the label's references ENABLED: the label's live definition is the
// one they would bind.
void GuiWarpMarkersOps::toggle_disabled_with_references() {
    toggle_disabled_body(/*with_references=*/true);
}

void GuiWarpMarkersOps::toggle_disabled_body(bool with_references) {
    // The subject refusal reads its one owner (marker_selection_standing,
    // app_state.h), the delete's shape — and, like the delete's, it is SILENT
    // because the Ctrl+D dispatch arm cards the composed refusal ahead of it.
    // The shifted form's own refusal (no selected definition) is belted the
    // same way, the Ctrl+Shift+D arm carding it.
    if (!marker_selection_standing(app)) return;
    if (with_references && !marker_selection_holds_label_definition(app))
        return;
    const auto& mv_const = app.warpmarkers.markers();
    // Any marker may be disabled, including the one at time 0. A disabled
    // first marker leaves frame 0 ownerless, and the parser resolver
    // normalizes that at render/preview time (the silent 1.00 seed takes
    // the frame-0 slot) — nothing gates this gesture.
    std::vector<GuiWarpMarker> proposed = mv_const;
    // The carried labels and the state their references take (the shifted
    // form alone; the stale-index belt's skip as in the flip loop below):
    // each toggled definition's NEW disabled bit, a label two toggled
    // definitions share taking ENABLED if either ends enabled.
    std::map<std::string, bool> carried;
    if (with_references) {
        for (int idx : app.selected_markers) {
            if (idx < 0 || idx >= static_cast<int>(mv_const.size())) continue;
            const GuiWarpMarker& d = mv_const[static_cast<size_t>(idx)];
            if (d.label_def.empty()) continue;
            const bool now_disabled = !d.disabled;
            const auto [it, fresh] = carried.emplace(d.label_def, now_disabled);
            if (!fresh) it->second = it->second && now_disabled;
        }
    }
    const auto carried_state =
        [&carried](const GuiWarpMarker& m) -> const bool* {
        if (m.label_ref.empty()) return nullptr;
        const auto it = carried.find(m.label_ref);
        return it == carried.end() ? nullptr : &it->second;
    };
    bool changed = false;
    // THE ACT'S SUBJECT, for its camera (the tail below): every selected
    // marker and, on the carrying form, every reference it wrote, selected or
    // not (architect 2026-12-30: Disable's hold shows every reference it
    // wrote, "Number 7, correct"). Ascending and duplicate-free.
    std::set<int> subject;
    for (int idx : app.selected_markers) {
        if (idx < 0 || idx >= static_cast<int>(proposed.size())) continue;
        subject.insert(idx);
        if (carried_state(proposed[idx])) continue;  // its definition's, below
        proposed[idx].disabled = !proposed[idx].disabled;
        // (No bracket clear rides this loop: Ctrl+D is one of the acts the
        // ITERATION LOCK refuses, so no marker can be disabled while any
        // bracket stands.)
        changed = true;
    }
    // The carried references (Ctrl+Shift+D, the ruling above): every
    // reference to a toggled definition's label, selected or not, is written
    // to the label's carried state.
    for (int i = 0; i < static_cast<int>(proposed.size()); ++i) {
        GuiWarpMarker& m = proposed[static_cast<size_t>(i)];
        const bool* state = carried_state(m);
        if (!state || m.disabled == *state) continue;
        m.disabled = *state;
        subject.insert(i);
        changed = true;
    }
    if (!changed) return;
    // A STATUS TOGGLE IS A MARKER MUTATION AND STOPS (architect 2026-10-14, the
    // stop rule at stop_playback_if_playing's declaration), past the
    // refusal and the no-change return and ahead of the store write.
    playback_lifecycle.stop_playback_if_playing();
    std::vector<GuiWarpMarker> pre_state = mv_const;
    app.warpmarkers.markers_mut() = std::move(proposed);
    undo.push_undo_warp(std::move(pre_state));
    undo.recompute_dirty();
    viewport.invalidate_waveform_area();
    // THE TARGET-VIEW TAIL, the family contract at the head of this file. A
    // disabled marker stops shaping its segment (and a disabled label_def
    // reprices every reference to it, including references EARLIER in the
    // timeline), so in W+target the plate re-warps and the FOCUS re-lands on
    // its post-toggle image; in W+source nothing re-warps and the re-land is
    // asked for its keep-visible alone, a focus found off screen centered
    // (architect 2026-12-29). The focus is a member of the toggled selection by
    // the never-parked rule; a selection resting without one simply skips the
    // re-land, the toggle having nothing to follow.
    // (The phase-reset sibling, toggle_phase_reset_disabled in
    // phaseresetmarkers_ops.cpp, touches no warp map and asks no re-warp; its
    // focus re-lands for the same keep-visible, in both audio views, a page of
    // it kicking the plate as every page does.)
    // A GROUP IS ONE SUBJECT (architect 2026-12-30): where the act wrote two
    // markers or more — a selection of several, or the carrying form's
    // definition with the references it wrote — the camera is the group's,
    // the restore's answer over their range, the playhead and the hold the
    // focus's as ever (reland_written_group, input_handler.h, the rule).
    if (app.active_audio_view == 'T') viewport.kick_waveform_sync();
    const auto& mv_post = app.warpmarkers.markers();
    const int f = app.last_selected_marker;
    if (subject.size() >= 2) {
        reland_written_group(app, audio, viewport,
                             std::vector<int>(subject.begin(), subject.end()));
    } else if (f >= 0 && f < static_cast<int>(mv_post.size())) {
        // The hold goes out where the write moved the focus's own image
        // (Viewport::reseat_playhead_on_written_focus).
        viewport.reseat_playhead_on_written_focus(
            source_frame_to_active_domain(app, audio, mv_post[f].time_frame));
    }
    target_render.trigger();
}

// WHAT A FLATTEN NEEDS TO ACT — the declaration and the whole ruling are at
// tempo_flatten_actionable (app_state.h); this is the walk, seated
// immediately above the one act that reads it, the group cent step's own
// arrangement. IT WALKS THE WHOLE STORE AND ASKS NO SELECTION AT ALL
// (architect 2026-09-19): the act's subject is the PIECE, so the question is
// whether any owning warp marker in it carries a term the act would clear.
// A PASS AND A LABEL REF ARE SKIPPED rather than refused: by grammar neither
// carries a chain (warpmarkers_parse.h), so neither can be a subject and
// neither has an opinion about one.
bool tempo_flatten_actionable(const AppState& app) {
    if (app.active_markers_view != 'W') return false;
    if (authoring_locked(app)) return false;
    for (const GuiWarpMarker& m : app.warpmarkers.markers()) {
        if (m.tempo_inherits || !m.label_ref.empty()) continue;
        if (!m.tempo_deviation_cents.empty()) return true;
    }
    return false;
}

// Ctrl+F: flatten EVERY warp marker's tempo deviations, the terms GO. The
// ruling is at tempo_flatten_actionable's head (app_state.h); the shape is toggle_disabled's above, the group-verb one —
// A GROUP OF ONE MEMBER, THE PIECE, since the act reads no selection.
//
// THIS FAMILY'S ONE RECORDED ASYMMETRY: it owes NO TARGET-VIEW TAIL and NO
// target_render.trigger(), where every other GuiWarpMarkersOps body ends with
// both (the contract at the head of this file). That is the asymmetry and not
// an omission — the deviation chain is SPELLING, so nothing the tail exists
// for can have happened: no map re-derives, no plate re-warps, no marker
// image moves under the cursor and the render fingerprint is where it was. A
// trigger here would say something changed that did not, and ensure_ready
// would hand back the identical render for its trouble.
//
// WHAT IT DOES OWE is the MARKER LANE — the flag's painted text is the one
// thing on screen that moves — and the dirty flag, which recompute_dirty
// derives and Save's face reads.
void GuiWarpMarkersOps::flatten_tempo_deviations() {
    // SILENT, the sibling verbs' shape: the dispatch arm asks this same
    // predicate ahead of the call so it can NAME the refusal on a card, and
    // one press owes one card, so this stays the belt.
    if (!tempo_flatten_actionable(app)) return;
    const auto& mv_const = app.warpmarkers.markers();
    std::vector<GuiWarpMarker> proposed = mv_const;
    bool changed = false;
    // THE WHOLE STORE, the predicate's own walk: no selection is read, so no
    // selection can protect a marker from the act.
    for (GuiWarpMarker& m : proposed) {
        // A pass and a label ref carry no chain by grammar — skipped, never
        // refused (the predicate's own rule).
        if (m.tempo_inherits || !m.label_ref.empty()) continue;
        std::vector<int64_t>& terms = m.tempo_deviation_cents;
        if (terms.empty()) continue;
        terms.clear();
        changed = true;
    }
    // A REAL COMPARISON, not a loop-ran flag: a piece whose every marker is
    // already flat pushes no undo entry and leaves no dirty mark.
    if (!changed) return;
    // A FLATTEN IS A MARKER MUTATION AND STOPS (architect 2026-10-14, the
    // stop rule at stop_playback_if_playing's declaration) — though it
    // changes nothing that plays, the deviation chain being spelling: the class
    // is every write inside the undo domain, and this one pushes an entry.
    // Past the refusal and the no-change return, ahead of the store write.
    playback_lifecycle.stop_playback_if_playing();
    std::vector<GuiWarpMarker> pre_state = mv_const;
    app.warpmarkers.markers_mut() = std::move(proposed);
    undo.push_undo_warp(std::move(pre_state));
    undo.recompute_dirty();
    // THE MARKER LANE ALONE. tempo_cents does not move, so the waveform, the
    // playhead's line and the plate are all untouched; what changed is the text inside
    // the flag box, which lives in the top strip. The flag cache re-renders
    // on its own because the store's generation moved (fp_warp_generation,
    // waveform_cache.cpp), the one term the painted payload needs.
    viewport.invalidate_top_strip();
}

// -- THE WARP TEMPO WRITE'S TAIL, ONE BODY (2026-09-10) ----------------------
//
// Everything a warp-column TEMPO write owes AFTER its own damage: in TARGET
// view the synchronous re-warp, and then, in both views, the focus's re-land
// on its post-write image and the preview trigger, at every step — under
// a held key's run its dispatch alone waits for the release
// (GuiTargetRender's THE HELD KEY'S RUN), the rest of it at once. It is
// steps 1-3 of the family contract at the head of this file, spelled once
// for the four sites
// whose SUBJECT is identical — the singleton cent step, the group cent step,
// the target-view nudge (nudge_governor_tempo, below: the same step on the
// focus's governor) and the VALUE DRAG's commit (value_drag.cpp), which
// writes the very same
// field with a pointer instead of an arrow. The other members of that family
// (Ctrl+D, Ctrl+N, Delete, the drop and the flag editor's commit) keep their own
// spelled tails: each argues a different subject — an existence, a status, a
// whole-map rewrite — and the delete re-lands the playhead's own musical
// instant rather than a focus, so there is nothing there for one body to own.
//
// WHY IT IS A BODY AND NOT A FOURTH SPELLING: the value drag lives in its own
// translation unit and steps the same value through the same landing owner, so
// a tail written twice is a tail that can drift between the pointer and the
// keyboard — the one divergence the gesture must never have. The step and the
// drag are the same act with two hands.
//
// UNDER A HELD KEY'S RUN (Up and Down's, and Left / Right's in target view)
// THIS TAIL IS WHAT IT IS AT A TAP, every step: the picture's road from each
// step's re-warp is the map's blend's to choose at the act's end, an even
// pace in place of a tap's spring (canvas_scroll.h's THE PACED SHARE), and
// no line here knows a run.
//
// THE RE-LAND IS A TRANSLATION, NOT A MOVEMENT, which is why it goes through
// reseat_playhead_to and never through a movement owner: the focus did not
// change and the playhead did not leave it — the marker's IMAGE moved under a
// resting cursor and the cursor follows it — so it is no movement (the rule
// at Viewport::move_playhead_to, viewport.cpp), and the reseat's keep-visible
// scroll is what this tail wants. Usually the image
// cannot move at all (a marker's own tempo shapes only the segment AFTER it),
// but a LABEL DEFINITION reprices every reference to it, including references
// EARLIER in the timeline, whose spans then change duration and shift
// everything downstream — the stepped marker's own image included. Where the
// image did not move the playhead is written the value it already holds, and
// a focus on screen moves no camera (what source view still pays for that
// write is THE COST, next; in target view the kick has damaged the area
// already). UNDER THE TARGET-VIEW NUDGE THE IMAGE ALWAYS MOVES, and
// that is the gesture: the write is on the focus's GOVERNOR, whose piece the
// focus stands at the end of, so the focus's image moves by the cent and the
// re-land carries the playhead with it.
//
// SOURCE VIEW ASKS NO RE-WARP AND ITS IMAGE NEVER MOVES IN THE SONG (identity
// domain: no plate there reads the map, and the focus's image is its own
// frame), AND THE RE-LAND IS ASKED THERE ALL THE SAME, FOR ITS KEEP-VISIBLE
// ALONE (architect 2026-12-29, one rule in both views; his words at the head
// of this file): the cursor already rests on the focus and is written the
// value it holds, on screen nothing moves, and a marker the step found off
// screen is centered, flying inside the act as in target view, the page the
// reseat's own, which kicks the plate (Viewport's ONE METHOD OF PAGING;
// canvas_scroll.h's THE CAMERA IN FLIGHT). THE COST, ACCEPTED: where the
// focus stands on screen the reseat's no-scroll branch damages the whole
// waveform area at each step of a held Up / Down, the arrow's playhead step's
// own cost at the same cadence. The split — the map's kick target view's, the
// focus's re-land both views' — is the one every member of the family that
// keeps a focus takes.
//
// THE HOLD POSTURE AT THE RE-LAND (`hold`; architect 2026-12-25, the rule at
// AppState::camera_hold): the step and the value drag write the marker
// itself, so where its own image moved — the label-definition case above, a
// group step's earlier member — the hold goes out with the re-land
// (Viewport::reseat_playhead_on_written_focus), and where the image stands
// it stays. (The value drag in target view has towed the cursor onto the
// image at each write and put the bit out at the first tow that moved it,
// ValueDragOps::apply_tempo_motion; this re-land then finds the cursor
// standing and its keep-visible is the page at the lift, a flag that rode off
// screen centered.) The target-view nudge is the hold's own case: its re-land keeps
// the bit, the cursor changing columns with its marker.
//
// THE GROUP STEP'S CAMERA IS THE GROUP'S (`group`; architect 2026-12-30, A
// GROUP IS ONE SUBJECT): the group arm hands the rows it stepped, two or
// more, and the re-land is then reland_written_group's (input_handler.h, the
// rule): the cursor on the focus's image and the hold out where it moved, as
// for one marker, with no keep-visible of the focus's own, and the camera the
// restore's answer over the rows' range as the step left it — wholly on
// screen nothing moves, else centered on its midpoint, and where it cannot
// fit the framer's zoom-out. The three writes on one marker hand an empty
// list. UNDER A HELD UP OR DOWN OVER A GROUP EVERY STEP ASKS THAT SAME
// QUESTION AND NOTHING WAITS ON AN EARLIER STEP: the step that finds the
// range not wholly on screen lands it, a tap's flight on the spring (the
// found mark, GuiCameraFlight::found_write); each later step decides on that
// landing (canvas_scroll.h's THE CAMERA IN FLIGHT, 1), finds the range
// standing on it and moves no camera, so the flight goes on and, in target
// view, the step's blend paces under it (THE PACED SHARE's THE LONG WAY IN);
// and where the steps' own map carries an end of the range past an edge, the
// step that does it answers again, the range re-centered or the zoom let out
// one more fit, a tap's flight retargeted in the air.
//
// NO REGION WORK AT ALL, and none is owed: the region is the trim, whose
// scrim paints from its source-frame bounds every frame. (The group arm's own
// extent re-derive died with the SPAN FORM on 2026-07-30.)
//
// NO SELECTION-DRIVEN STEM WORK EITHER: the stem is the playhead's line on
// the selected flag it rests on (render.h's cue block, paint_playheads), so
// a tempo write changes no selection and moves no stem record, and the kick
// below repaints the moved images, the flags under the playhead re-read by
// its flag rebuild.
void warp_tempo_write_tail(AppState& app, const GuiAudio& audio,
                           Viewport& viewport,
                           GuiTargetRender& target_render,
                           TempoTailHold hold,
                           const std::vector<int>& group) {
    if (app.active_audio_view == 'T') viewport.kick_waveform_sync();
    const std::vector<GuiWarpMarker>& mv_post = app.warpmarkers.markers();
    const int f = app.last_selected_marker;
    if (group.size() >= 2) {
        // THE GROUP STEP'S RE-LAND (`group`, above): the cursor on the
        // focus's image and the hold out where it moved, as below, with the
        // camera the group's.
        reland_written_group(app, audio, viewport, group);
    } else if (f >= 0 && f < static_cast<int>(mv_post.size())) {
        const int64_t image =
            source_frame_to_active_domain(app, audio, mv_post[f].time_frame);
        // GOES WITH THE MARKER is the target-view nudge's alone
        // (nudge_governor_tempo) and never arrives in source view, where
        // Left / Right is the position nudge, so this arm asks no view.
        if (hold == TempoTailHold::GoesWithTheMarker)
            viewport.reseat_playhead_to(image);
        else
            viewport.reseat_playhead_on_written_focus(image);
    }
    target_render.trigger();
}

// WHERE A TEMPO STEP STARTS FROM, one body for the arrow and the drag alike.
// The whole argument — why a pass resolves through the PROJECTION and not the
// raw backward walk, and why the no-owner answer is {100, nullopt} — is at the
// declaration (warpmarkers_ops.h).
WarpTempoStart warp_tempo_step_start(const GuiWarpMarker& m,
                                     const std::vector<WarpMarker>& resolved,
                                     int idx, long sample_rate,
                                     long total_frames) {
    if (!m.tempo_inherits) return {m.tempo_cents, m.tempo_scale};
    const MarkerEffective eff =
        marker_effective(resolved, idx, sample_rate, total_frames);
    // base_cents == 0 ("could not resolve") is unreachable from a pass; mirror
    // the raw walk's {100, nullopt} no-owner fallback.
    if (eff.base_cents == 0) return {100, std::nullopt};
    return {eff.base_cents, eff.scale};
}

// THE ABSOLUTE TEMPO WRITE, one body for the value drag's payload arm, the
// tempo drag and the target-view nudge (the declaration, warpmarkers_ops.h,
// says what the three share and what each keeps).
bool warp_tempo_drag_write(AppState& app, int idx, int64_t start_cents,
                           const std::optional<double>& start_scale,
                           int64_t target_cents) {
    const std::vector<GuiWarpMarker>& mv = app.warpmarkers.markers();
    if (idx < 0 || idx >= static_cast<int>(mv.size())) return false;
    // A PASS'S CURRENT VALUE IS THE BEGIN'S SEED, not its stored field: a
    // marker that inherits carries whatever cents the parser left in the
    // struct, and the value the hand is walking is the EFFECTIVE base the
    // begin resolved (the nudge's begin is its own press: seed and write in
    // one event). Nothing can have written the field in between — the
    // first write below clears `tempo_inherits`, so this arm is live for
    // exactly one write.
    const bool inherits = mv[static_cast<size_t>(idx)].tempo_inherits;
    const int64_t cur = inherits ? start_cents
                                 : mv[static_cast<size_t>(idx)].tempo_cents;
    // THROUGH THE STEP'S MOVE OWNER (warp_tempo_step_move, app_state.h), as a
    // delta from the value the store holds right now — so the tempo bracket
    // clamps a drag exactly as it clamps a held Up, silently and with no
    // second spelling of "at the bracket edge" — and it adds the DEVIATION
    // CHAIN's own headroom: where the marker carries a chain, the hand walks
    // the LAST TERM and the total together so the derived base holds still,
    // and either wall stops both. A pass carries no chain by grammar, so its
    // arm gets the plain bracket clamp and freezes to a plain base.
    const WarpTempoStepMove move = warp_tempo_step_move(
        cur, mv[static_cast<size_t>(idx)].tempo_deviation_cents,
        target_cents - cur);
    // Asked BEFORE marker_mut, which bumps the store generation on call: a
    // cent that lands where the marker already stands must cost nothing at
    // all, not a spurious generation bump and the cache rebuild behind it. A
    // PASS IS THE ONE EXEMPTION and it is the arrow step's own: the freeze to
    // owning is a change even where the cents do not move (a pass whose
    // effective base rests on a bracket edge, dragged toward it), which is
    // why tempo_cent_step_direction_actionable answers TRUE for a pass in
    // both directions and why the step loop's skip carries the same
    // `!m.tempo_inherits` term. (The two sideways gestures never ask it for
    // that write: the tempo drag writes only a cent that differs from its
    // seed, and the nudge refuses a press whose landing is its seed,
    // tempo_nudge_step.)
    if (!inherits && move.cents == cur) return false;
    GuiWarpMarker* m = app.warpmarkers.marker_mut(idx);
    if (m == nullptr) return false;
    // THE STEP'S OWN WRITES, in its own order, the middle one through the
    // step's shared body (warp_tempo_step_write, app_state.h — the total and,
    // where one stands, the chain's last term). On an owner the first and the
    // last are no-ops (the seed's scale IS its scale), so spelling them costs
    // nothing and keeps the hands one act rather than several that agree
    // today.
    m->tempo_inherits = false;
    warp_tempo_step_write(*m, move);
    m->tempo_scale    = start_scale;
    return true;
}

// THE POINTER'S TEMPO COMMIT, the two drags' one undo entry (the
// declaration).
bool warp_tempo_drag_commit(AppState& app, Undo& undo, int idx,
                            std::vector<GuiWarpMarker>&& pre_drag_snapshot,
                            int held) {
    // THE ENTRY IS GATED ON NET CHANGE against the pre-drag snapshot rather
    // than on whether motion occurred — the marker drag's own question, and
    // for its own reason: a drag that wanders and returns to its starting
    // value would otherwise push a snapshot byte-equal to the live store, a
    // no-op entry that both undo and redo restore invisibly.
    //
    // THE COMPARE IS THE PAIR, NOT THE CENTS ALONE: a PASS dragged back to its
    // own effective base is STILL an owner now, and that conversion is a real
    // change the history must be able to take back. The keyboard step answers
    // the same way and it is worth naming why, since the two roads look
    // different: the step pushes at its first press, and its merged burst's
    // byte-equal pop asks warp_row_fields_differ, which carries
    // `tempo_inherits` — so a tap Up then a tap Down on a pass leaves the
    // entry standing there exactly as this test leaves it standing here. The
    // SCALE needs no term of its own: the only write that moves it is the
    // freeze, which moves `tempo_inherits` with it; nor the CHAIN'S LAST
    // TERM, which moves by the delta the cents move by.
    const std::vector<GuiWarpMarker>& mv = app.warpmarkers.markers();
    if (idx < 0 || idx >= static_cast<int>(mv.size()) ||
        idx >= static_cast<int>(pre_drag_snapshot.size()))
        return false;
    const GuiWarpMarker& now = mv[static_cast<size_t>(idx)];
    const GuiWarpMarker& was = pre_drag_snapshot[static_cast<size_t>(idx)];
    if (now.tempo_inherits == was.tempo_inherits &&
        now.tempo_cents == was.tempo_cents)
        return false;
    // ONE ENTRY FOR THE WHOLE DRAG, AND IT IS FENCED FROM THE TAP-COALESCE
    // WINDOW WITHOUT A WORD HERE: push_undo_warp clears the coalescing stamp
    // (last_gesture_kind_, undo.cpp), so an Up tapped straight after the
    // release opens its own entry instead of merging into the drag's. That is
    // exactly how MarkerDragOps::commit_drag is fenced — it records no gesture
    // either — and it is why neither drag calls coalesce_gesture or
    // record_gesture: a drag is one deliberate act, not a burst.
    // THE IDENTITY HINT (the declaration's `held`): the held marker where it
    // is not the row written — the tempo drag's grabbed flag, in both
    // coordinate spaces, its index standing since no frame was written — and
    // NONE where they are one, the value drag's entry, which is then the
    // hint-less push it has always been.
    std::vector<int> hint;
    if (held != idx) hint.push_back(held);
    undo.push_undo_warp(std::move(pre_drag_snapshot), hint, hint);
    undo.recompute_dirty();
    return true;
}

// THE LABEL REFERENCE'S STEP SENTENCE (architect 2026-09-13) is
// kLabelRefHasNoTempoCard (app_state.h, where its readers are named). The
// step's kind refusal
// (tempo_cent_step_kind_refusal_for, below) asks it in BOTH audio views,
// ahead of the write. It names no view because a reference refuses in both
// — its tempo is the definition's.

// Nudge the selected marker(s)' tempo along the 0.01 grid. SINGLETON ARM
// ONLY, IN EITHER AUDIO VIEW: a label ref refuses on a card (no tempo to
// nudge — convert via Ctrl+N first), through the kind refusal the Up / Down
// face greys on; a COINCIDENT MEMBER steps in both views (architect
// 2026-12-24), its number authored while the render reads its 1.00;
// a DISABLED marker steps like any other (the one marker asked for is the one
// stepped — the group arm and the value drag step one too, 2026-09-13); pass
// markers resolve through the
// projection to get their starting tempo/scale (warp_tempo_step_start), then
// freeze to owning at the nudged value; owning markers nudge in place. THE GROUP ARM (adjust_tempo_cents_group, below) is
// all-or-nothing instead: a label ref anywhere in the selection WALLS the
// whole press, refusing before any marker changes. `delta_cents` is an
// integer cent count (one per keypress — bare Up/Down are the only two
// callers); its sign is the direction of travel. The landed cents are
// clamped into the tempo bracket [kTempoMinCents, kTempoMaxCents]
// (value_format.h). Only dirties / invalidates on real change.
//
// The grid is structural: authored tempo is integer cents by type, so every
// stored value is on-grid and the step is plain integer addition.
GuiOpRefusal GuiWarpMarkersOps::adjust_tempo_cents(int64_t delta_cents) {
    // THE LEADING REFUSAL BLOCK IS NAMED WHOLE (tempo_cent_step_actionable,
    // app_state.h — the column gate plus the empty-selection and invalid-focus
    // refusals), and IT HAS TWO READERS (2026-08-30, the truthful-buttons
    // ruling): this body and the Up and Down keys' enabled bit (the KEYS
    // section's); the predicate's own header carries the argument. The singleton's
    // per-marker refusals below it are ALL FACED (architect 2026-09-13:
    // "shouldn't we grey out the up/down for label refs in source? we grey out
    // Left for a marker at 0"), and they differ only in what the key says:
    // THE KIND REFUSAL — a label ref, in either view
    // (tempo_cent_step_kind_refusal, app_state.h)
    // — greys the Up / Down pair AND answers on a CARD, a fact about the
    // marker's kind rather than a value resting somewhere; THE BRACKET WALL
    // greys and is silent at the key. Both are read by the pair's face
    // through tempo_cent_step_direction_actionable, so both are refused at the
    // singleton arm's head, ahead of the coalesce stamp, and neither reaches
    // the loop below. (A label ref is a plain field, so a per-tick face
    // reads it for nothing.)
    //
    // THE BLOCK ANSWERS ON A CARD (architect 2026-08-30, the strictness
    // ruling): this act composes the sentence and RETURNS it, the dispatch
    // raising it — the reason channel's contract is at GuiOpRefusal
    // (warpmarkers_ops.h). One sentence for all three terms: the P column, an
    // empty selection and a missing focus are the same answer from the user's
    // side — the step wants a focused warp marker and has none. The Up / Down
    // buttons grey on the same predicate, so no tap reaches it (ui_key_tap's
    // as-published gate).
    if (!tempo_cent_step_actionable(app))
        return "Select a warp marker to change its tempo";
    // AND THE SELECTION IS SPENT ON EACH ACCEPTED BRANCH, NOT HERE (architect
    // 2026-09-12, the lamps resolved by use case): a step that ACTS is the
    // moment Add to selection's building pass ends — "in fact I have already
    // acted" — but a step that refuses consumed nothing, and every refusal
    // past this line is PER-BRANCH (the group's walled verdict, the
    // singleton's kind refusal), so THE WRITE IS
    // BRANCH-LOCAL: each accepted exit calls selection_consumed exactly once
    // and no refusing exit calls it at all, which is the placement rule the
    // writer states for the whole class (selection_consumed, app_state.h,
    // where the inventory lives). This arm has two accepted exits — the
    // BRACKET WALL below, an accepted step whose landing is the value already
    // standing, and the changed path past the no-change belt — and the
    // group arm carries its own line past its verdict.
    // A 2+ selection is the GROUP step (architect 2026-07-23): all-or-nothing,
    // owner-only, no freeze conversion. The singleton path below keeps its own
    // rules (the pass->owner freeze in both views, 2026-09-13, the
    // constructive per-marker clamp).
    // Its refusal is ITS OWN sentence, forwarded verbatim.
    if (app.selected_markers.size() >= 2)
        return adjust_tempo_cents_group(delta_cents);
    // THE KIND REFUSAL IS ASKED FIRST (architect 2026-09-13, the Up / Down
    // pair greying on it): a label ref, in either view, refuses on a CARD
    // through the
    // one owner (tempo_cent_step_kind_refusal, app_state.h — the test and
    // its sentence), which the pair's face reads too, so the grey and the
    // card are one
    // decision. The ref test reads the marker's own authored fields, not the
    // resolved projection: the question is whether this marker names a
    // definition, which is payload. It runs AHEAD OF THE WALL because the
    // directional predicate below answers FALSE on it too, and the wall's
    // exit is silent: asked the other way round, a reference would fall
    // into that exit and lose its
    // sentence. Before any mutation — no freeze, no undo, no dirty.
    if (const char* refusal = tempo_cent_step_kind_refusal(app))
        return refusal;
    // THE BRACKET WALL IS ASKED AHEAD OF THE COALESCE STAMP (2026-08-31),
    // through the DIRECTIONAL half of
    // this arm's own face (tempo_cent_step_direction_actionable, defined below
    // — here it is a singleton by the fork just above, so it is the singleton
    // arm that answers: the focused OWNER's clamped landing compared against
    // the value it already holds). A WALL NO-OP TOUCHES NOTHING: the call below
    // invalidates the coalescing stamp on a physical press, so discovering this
    // wall AFTER it would split an undo run at the KEY while the same press on
    // the GREYED Up / Down button never dispatches and leaves the run whole.
    // The discriminator is the FACE, not the card: a refusal the button greys
    // on runs BEFORE the stamp. EVERY singleton refusal greys (2026-09-13), so
    // the kind refusal above sits ahead of the stamp too and nothing past this
    // line refuses at all (the stamp's side of the rule is at
    // Undo::coalesce_gesture).
    if (!tempo_cent_step_direction_actionable(app, delta_cents)) {
        // AND THE WALL SPENDS THE SELECTION: the press had a warp marker
        // selected and stepped its tempo, and the clamped landing is the value
        // the marker already holds — an act that lands where it stands, not a
        // refusal on the marker's kind, so it reads as the press it was (the
        // accepted-path rule is at selection_consumed, app_state.h). The kind
        // refusal was asked just above and passed, so the predicate's kind term
        // is false here and what it refuses on is the wall alone: this exit
        // can never swallow a refusal's press.
        selection_consumed(app);
        return std::nullopt;
    }
    // THE COALESCE VERDICT, past every refusal: the call has a side effect — a
    // PHYSICAL press INVALIDATES the coalescing stamp inside it (the
    // derivation is at Undo::coalesce_gesture). `merge` is consumed far below,
    // and nothing between here and there reads coalescing state, so the
    // placement moves no other behavior.
    // coalesce_gesture computes its verdict BEFORE that invalidate (the order
    // rule, stated at its definition), so the call answers this press
    // correctly either way; it just has to run before record_gesture stamps
    // the burst. The Up/Down step is the only route reaching here with kind
    // TempoStep, so a rapid re-tap coalesces by the tap window (architect
    // 2026-08-01; every press is a tap, undo.h's head) — the SUBJECT the
    // window compares is this singleton selection, unchanged by the collapse
    // below.
    const bool merge =
        undo.coalesce_gesture(GestureKind::TempoStep);
    // architect ruling 2026-07-22: the Up/Down tempo step acts in target view
    // as in source view (target view is exactly where you want to hear/see a
    // tempo change). Three more hands reach this same step: the VALUE DRAG
    // (2026-09-10) — a
    // vertical pointer step (armed by bare `[`'s one-shot lamp in either view,
    // 2026-10-11, value_drag_posture) — and, in target view, the two
    // sideways gestures on a flag, which step THE MARKER BEFORE IT, its
    // governor (2026-12-24): THE TEMPO DRAG (the lamp dark,
    // tempo_drag_posture) and THE NUDGE (nudge_governor_tempo, below), each
    // through this arm's own
    // landing owner and this arm's own kind refusal (warp_tempo_drag_write
    // above; value_drag_target, tempo_governor_of), so the four hands ask
    // the same questions.
    // The tempo step in target view
    // CONVERTS A PASS exactly as source view does (architect 2026-09-13: "why
    // not just allow tempo step by collapsing the inherit as we already do in
    // S+W?" — Ctrl+N then Up already did it in two presses): the loop below
    // freezes the pass to owning at the value it resolves to, a map-neutral
    // write, and then steps it, which reshapes what the step of an owner
    // reshapes: its own piece and what follows it — and, where the marker
    // DEFINES A LABEL, every reference to it, the ones EARLIER in the
    // timeline among them, so the picture before the marker moves too
    // (warp_tempo_write_tail's re-land, above, is for that case).
    selection.collapse_to_focused();
    const auto& mv_const = app.warpmarkers.markers();
    std::vector<GuiWarpMarker> proposed = mv_const;
    // SLICE ONCE for the seed body below, which resolves a pass through the
    // projection rather than the raw backward walk; the argument for that walk
    // lives at warp_tempo_step_start's declaration (warpmarkers_ops.h), the
    // one body this arm and the VALUE DRAG's begin share.
    const std::vector<WarpMarker> resolved_src = slice_to_warp_markers(mv_const);
    bool changed = false;
    for (int idx : app.selected_markers) {
        if (idx < 0 || idx >= static_cast<int>(proposed.size())) continue;
        GuiWarpMarker& m = proposed[idx];
        if (!m.label_ref.empty()) continue;
        const WarpTempoStart start =
            warp_tempo_step_start(m, resolved_src, idx, audio.sample_rate(),
                                  audio.total_frames());
        // Constructive clamp into the authored-value bracket, the same
        // convention the settings brackets use: the value walks to the edge
        // and stops there, rather than refusing. This SINGLETON arm already
        // conformed to the unified wall policy (singleton steps clamp; the
        // policy is stated once at the head of position_nudge.h) and is
        // untouched by it — a cent step moves exactly one grid unit, so
        // clamping and refusing coincide here and only the resting-at-the-edge
        // press differs from a position nudge's near-wall overshoot. Exact
        // integer compares at both edges; nothing here can overflow (stored
        // cents are in-bracket, deltas are a handful of detents).
        // THROUGH THE LANDING OWNER (2026-08-31, tempo_cent_step_landing,
        // app_state.h): naming the clamp is what lets the Up / Down face
        // compare THIS arithmetic against the resting value instead of
        // re-spelling "at the bracket edge"
        // (tempo_cent_step_direction_actionable, below). The landing owner is
        // composed by warp_tempo_step_move (2026-09-18), which adds the
        // DEVIATION CHAIN's own headroom: where a chain stands, the step moves
        // the total AND its last term by one delta so the derived base holds
        // still. A PASS CARRIES NO CHAIN (the grammar refuses one and every
        // road that writes a pass clears it), so the freeze below hands the
        // move an empty chain and gets the plain bracket clamp — and the frozen
        // marker lands with a plain base.
        const WarpTempoStepMove move = warp_tempo_step_move(
            start.cents, m.tempo_deviation_cents, delta_cents);
        if (!m.tempo_inherits && move.cents == m.tempo_cents) continue;
        m.tempo_inherits = false;
        warp_tempo_step_write(m, move);
        m.tempo_scale    = start.scale;
        // (No bracket rides the base: a bracket exists only while grid
        // iterations is lit, and while it is lit this step is refused, so no
        // base can move under a bracket at all.)
        changed = true;
    }
    // NOTHING CHANGED IS A BELT, AND IT IS SILENT. The loop has exactly ONE
    // subject here — collapse_to_focused ran above, so the selection is the
    // focus alone — and every way that subject could be left untouched is
    // refused at this arm's head (2026-09-13): a LABEL REF by the kind
    // refusal, in both views, and an OWNER AT A BRACKET END by the
    // directional predicate's wall (silent, 2026-08-31: a benign
    // one-dimensional refusal already at its state, the focused marker's own
    // value the one place to glance). A pass always freezes, so it always
    // changes. What falls here is a stale focused index — a belt
    // against an invariant the selection layer keeps — so the return says
    // nothing (GuiOpRefusal's contract), and the loop's label-ref `continue`
    // is the same belt.
    if (!changed) return std::nullopt;
    // THE STEP STOPS A LIVE PLAY (architect 2026-10-14: a tempo step is a
    // marker mutation —
    // the stop rule at stop_playback_if_playing's declaration). Past
    // every exit above — the refusals, the wall's accepted no-op, which writes
    // no store, and the belt — and ahead of the write: the body's own stop,
    // the key's press having stopped at its door.
    playback_lifecycle.stop_playback_if_playing();
    // THE ACCEPTED SINGLETON PATH SPENDS THE SELECTION, and it says so HERE,
    // past the belt above, so that nothing reaches this line but a step that
    // moved the value (selection_consumed, app_state.h, where the
    // accepted-path rule and the whole inventory live).
    selection_consumed(app);
    std::vector<GuiWarpMarker> pre_state = mv_const;
    app.warpmarkers.markers_mut() = std::move(proposed);
    // Coalesce a run of tempo-step taps: the merged taps skip the redundant
    // push so one Ctrl+Z reverts the whole run. The skip is the WHOLE
    // per-press action.
    if (!merge) undo.push_undo_warp(std::move(pre_state));
    // Settle the burst, POST-mutation: the stamp, or — on a merged press that
    // stepped the value back to the burst entry's own snapshot — the BYTE-EQUAL
    // POP of that entry (the rule is at Undo::record_gesture).
    undo.record_gesture(GestureKind::TempoStep, merge);
    undo.recompute_dirty();
    viewport.invalidate_top_strip();
    // (A tempo step can move a marker in or out of the RED set — a value that
    // normalizes to the 1.00 fallback — which strikes its label or lifts the
    // strike (resolve_flag_face, render.cpp; the flag's look and the stem do
    // not follow the red set). The flag cache's rebuild on the store's new
    // generation damages every flag it changed, the struck label among them
    // (maybe_rebuild_flag_cache's tail), so the repaint is owed no damage
    // of its own here.)
    // THE TAIL IS ONE BODY (warp_tempo_write_tail, above — the re-warp, the
    // re-land and the trigger, with the whole argument at its definition): the
    // Up/Down step is a warp authoring gesture that acts in target view, so
    // it is one of the target-view
    // re-warp sites, and the VALUE DRAG's commit writes this same field with a
    // pointer and calls this same body, which is what keeps the two hands from
    // drifting.
    // In SOURCE view no image moves, so the marker's flag keeps its place in
    // the music, and the tail's re-land moves the camera alone, where it
    // found the marker off screen (architect 2026-12-29); in target view the
    // tail's synchronous re-warp repaints
    // the waveform area and carries the flag to its new column with the
    // image, the playhead's line with it where it is that flag's stem.
    warp_tempo_write_tail(app, audio, viewport, target_render,
                          TempoTailHold::OutWhereTheImageMoves,
                          kTempoTailOneMarker);
    return std::nullopt;
}

// Group tempo step (architect 2026-07-23): 2+ selected markers each step their
// OWN tempo by one cent, ALL-OR-NOTHING. An ineligible member is "the wall
// being hit before it starts to move" — if ANY selected marker is in the WALL
// SET the whole press refuses, on its own sentence (2026-08-30; no
// partial stepping, no per-member pinning). THIS IS GROUP RIGIDITY, NOT A WALL
// POLICY (the unified wall policy, architect 2026-07-30, is stated once at the
// head of position_nudge.h and rules that SINGLETON steps clamp): per-member
// clamping would pool the walled members at the bracket edge while the rest
// kept stepping, deforming the group's relative values, which is precisely
// what a group edit must not do.
// A DISABLED MEMBER IS A MEMBER (architect 2026-09-13, with "disabled should
// be steppable" for the singleton and the value drag): an effectively
// disabled member (effective_disabled, warpmarkers.h) counts, walls on the
// same terms as any other member and steps with the rest, so the singleton
// key, its button, the value drag and the group step treat a disabled marker
// alike. The invisibility rule is the SWEEPS' — BPM
// iterations and grid iterations — which author renders; a tempo step is an
// edit of the one marker's own field, disabled or not.
// The wall set, THREE WALLS (VIEW-INDEPENDENT, max strict): a pass
// (tempo_inherits), a ref
// (non-empty label_ref) — the ref being the singleton step's payload
// predicate too, the pass not, the singleton freezing one in both audio
// views (the split is stated just below) — or
// a marker that cannot take the WHOLE step without leaving the tempo bracket
// or its deviation chain's last term's wall
// (the edge compare's generalization under the step ladder — at the bare ±1
// the two are the same test). A COINCIDENT MEMBER IS NO WALL (architect
// 2026-12-24: "group up/down should allow coincident since coincident is
// allowed as single"): it steps with the group as any owner does, a raw add
// of the number it authors while the render reads its 1.00, so group
// rigidity has nothing to say about it. The
// pass->owner FREEZE CONVERSION stays a singleton-only act (a bulk payload
// conversion from one keystroke is refused by design). No freeze conversion
// here: every stepped member is already an owner, so a plain integer add is
// the whole mutation.
// THE WALL SCAN AS A CONST OWNER (architect 2026-08-31): the act below is
// the first reader and the Up / Down buttons' face is the second, through the
// directional predicate. It is EXTRACTED rather than mirrored — the terms are
// the group's own and a face may not restate them — and it mutates nothing,
// which is what lets it run ahead of the act's coalesce verdict (a call with
// a side effect on the undo stamp). It answers a plain boolean (2026-09-13).
// Declared in app_state.h beside the face
// that reads it; the wall set and its GROUP RIGIDITY justification are here,
// at the act.
bool tempo_cent_step_group_actionable(const AppState& a, int64_t delta_cents) {
    const auto& mv = a.warpmarkers.markers();
    const int   n  = static_cast<int>(mv.size());
    for (int idx : a.selected_markers) {
        if (idx < 0 || idx >= n) continue;   // defensive; stale indices skipped
        const GuiWarpMarker& m = mv[idx];
        if (m.tempo_inherits || !m.label_ref.empty()) return false;
        // THE WALL IS "CAN THIS MEMBER TAKE THE WHOLE STEP", not "is it AT the
        // bracket edge" (2026-08-31, with the step ladder): the group
        // arm applies delta_cents whole, so with the ten-cent chord a member
        // three cents from the max would land OUT of bracket, and clamping it
        // would be exactly the pooling GROUP RIGIDITY refuses. Asked through
        // the step's move owner, so neither the bracket's ends nor the
        // deviation term's wall is named here: the move's APPLIED delta falls
        // short of the press's iff the member cannot take the full step. At
        // the bare ±1 this is the edge compare exactly — a member is out of
        // bracket after one cent iff it was resting on that edge. GROUP
        // RIGIDITY COVERS THE CHAIN TOO (architect approval 2026-09-18): a
        // member whose LAST TERM would leave ±kIterDeltaMaxCents walls the
        // whole press exactly as an out-of-bracket total does, because the
        // group must move as a group whichever wall a member meets.
        if (warp_tempo_step_move(m.tempo_cents, m.tempo_deviation_cents,
                                 delta_cents).applied != delta_cents)
            return false;
    }
    return true;
}

// THE SINGLETON STEP'S KIND REFUSAL — the contract and the readers are at the
// declaration (app_state.h). The terms are the act's own, in the act's own
// order: a GROUP press and the P column are not this refusal's business, the
// stale-focus belt says nothing, then its ONE refusal, the LABEL REFERENCE's,
// in EITHER audio view.
//
// ONE VERDICT FOR BOTH VIEWS (architect 2026-09-13: "shouldn't we grey out
// the up/down for label refs in source? we grey out Left for a marker at
// 0"): the reference's is the refusal's one term and no audio view is read
// here, so the card and the Up / Down face read one kind verdict.
//
// A PASS IS NOT REFUSED HERE (architect 2026-09-13: "why not just allow tempo
// step by collapsing the inherit as we already do in S+W?"). The singleton
// step freezes it to owning at the value it resolves to in BOTH views
// (warp_tempo_step_start), and the freeze is map-neutral — the pass takes its
// effective base and scale — so the step then reshapes what stepping an
// owner reshapes: its own piece and what follows it, and for a marker that
// DEFINES A LABEL every reference to it too, earlier ones included, which
// moves the picture before the marker as well. The REFERENCE refuses in source view
// too, so it takes a view-free sentence
// (kLabelRefHasNoTempoCard, app_state.h).
//
// NOR IS A DISABLED MARKER (architect 2026-09-13, "disabled should be
// steppable"): the singleton steps the one marker asked for, and the GROUP
// arm steps a disabled member too (tempo_cent_step_group_actionable).
//
// NOR IS A COINCIDENT MEMBER, IN EITHER VIEW (architect 2026-12-24: "also you
// can enable up/down in target, since it collapses to 1 anyway"): an enabled
// member of a coincident run renders as a plain 1.00 owner
// (resolve_warp_markers_for_render's stage 2), so the step authors its number
// and changes nothing the render reads, in target view as in source view;
// the group arm steps one too. THE TWO SIDEWAYS GESTURES OF TARGET VIEW
// refuse a coincident GOVERNOR by a term of their own (tempo_governor_of,
// above), which is no reading of this refusal.
//
// THE BODY IS INDEX-SHAPED AND THE FOCUS FORM WRAPS IT (2026-09-10):
// the verdict is a fact about ONE marker, so the subject is a
// parameter. The focus form below is the group short-circuit plus this one
// asked of `last_selected_marker` — the Up / Down keys' own subject — while
// the value drag's begin (value_drag_target) asks it of the marker THE PRESS
// HIT, which need not be the focus. A focus-shaped call there would let a
// drag begin or refuse on the strength of a different flag entirely.
const char* tempo_cent_step_kind_refusal_for(const AppState& a, int idx) {
    // The index is the WARP store's: on the phase-reset column the pair steps
    // no tempo at all (the column gate, tempo_cent_step_actionable), so an
    // index there names another list and this refusal has nothing to say.
    if (a.active_markers_view != 'W') return nullptr;
    const auto& mv = a.warpmarkers.markers();
    if (idx < 0 || idx >= static_cast<int>(mv.size())) return nullptr;
    const GuiWarpMarker& m = mv[static_cast<size_t>(idx)];
    return m.label_ref.empty() ? nullptr : kLabelRefHasNoTempoCard;
}

const char* tempo_cent_step_kind_refusal(const AppState& a) {
    // A GROUP PRESS IS NOT THIS REFUSAL'S BUSINESS — the group arm's own
    // refusals are the wall scan's — so the short-circuit stays here, on the
    // focus form, and does not travel into the index body: the value drag
    // presses ONE flag whatever the selection holds.
    if (a.selected_markers.size() >= 2) return nullptr;
    return tempo_cent_step_kind_refusal_for(a, a.last_selected_marker);
}

// THE BPM SWEEP'S OPEN VERDICT — the contract, the reader list and the arm
// inventory are at the declaration (app_state.h). It sits here, beside
// tempo_cent_step_group_actionable, because it is the same kind of thing: a const
// walk of the warp store that the ACT reads for its refusal and a BUTTON'S FACE
// reads for its grey, extracted so the two cannot be two spellings of one
// ladder.
//
// THE ARMS ARE THE DISPATCH'S OWN, IN ITS OWN ORDER, and each is argued at the
// dispatch where its sentence is raised (input_key_dispatch.cpp's Ctrl+B
// arm). What is worth stating HERE is how the
// coincidence test reads (2026-11-17): every effectively-enabled row of the
// selected run [owner .. last_sel] is asked of warp_red_flag_set_cached's
// `collapsed` set rather than of warp_coincident_members fresh. It is the
// SAME verdict — that cache's pass 1 is that classifier over the same slice of
// the same committed store (warp_frame_map_view.cpp) — memoized on the store's
// generation, which is what makes a per-tick face read cost nothing.
BpmSweepPlan bpm_sweep_plan(const AppState& a, const GuiAudio& audio) {
    const auto refused = [](BpmSweepRefusal r) {
        BpmSweepPlan p;
        p.refusal = r;
        return p;
    };
    if (a.active_markers_view != 'W')
        return refused(BpmSweepRefusal::WrongColumn);
    if (a.selected_markers.empty())
        return refused(BpmSweepRefusal::NothingSelected);

    const std::vector<GuiWarpMarker>& mv = a.warpmarkers.markers();
    const int n        = static_cast<int>(mv.size());
    const int owner    = *a.selected_markers.begin();
    const int last_sel = *a.selected_markers.rbegin();
    if (owner < 0 || last_sel >= n)
        return refused(BpmSweepRefusal::StaleSelection);
    // std::set is ascending, so a run [owner .. last_sel] is contiguous iff
    // its extent equals its count.
    if (last_sel - owner + 1 != static_cast<int>(a.selected_markers.size()))
        return refused(BpmSweepRefusal::NotOneRun);

    const int boundary = section_end_index(mv, last_sel);
    const int scan_end = std::min(boundary, n - 1);
    for (int i = owner; i <= scan_end; ++i) {
        if (!mv[static_cast<size_t>(i)].label_ref.empty() &&
            !effective_disabled(mv, i))
            return refused(BpmSweepRefusal::LabelRefInSpan);
    }
    if (!bpm_popup_eligible_marker(mv[static_cast<size_t>(owner)]))
        return refused(BpmSweepRefusal::OwnerIneligible);
    // NO ENABLED SELECTED MARKER IS A COINCIDENT MEMBER (2026-11-17): the
    // resolver renders every enabled member of a coincident run as a plain
    // 1.00 owner, so one inside [owner .. last_sel] — the owner itself or any
    // later row — would render its cell at 1.00 whatever the form derived and
    // the span would not play at the swept tempo. A disabled member renders
    // nothing and is passed over, and the rows between last_sel and the
    // boundary are disabled by section_end_index's own rule, so the selected
    // run is the whole scan.
    {
        const std::set<int>& collapsed =
            warp_red_flag_set_cached(a, audio.sample_rate(),
                                     static_cast<long>(audio.total_frames()))
                .collapsed;
        for (int i = owner; i <= last_sel; ++i) {
            if (collapsed.count(i) && !effective_disabled(mv, i))
                return refused(BpmSweepRefusal::SpanCoincident);
        }
    }
    for (int i = owner + 1; i <= last_sel; ++i) {
        const GuiWarpMarker& m = mv[static_cast<size_t>(i)];
        if (m.tempo_inherits)      continue;
        if (effective_disabled(mv, i)) continue;
        if (m.tempo_cents != mv[static_cast<size_t>(owner)].tempo_cents ||
            m.tempo_scale != mv[static_cast<size_t>(owner)].tempo_scale)
            return refused(BpmSweepRefusal::MixedTempos);
    }

    BpmSweepPlan plan;
    plan.owner    = owner;
    plan.boundary = boundary;
    return plan;
}

// The DIRECTIONAL half of the Up / Down face, forking exactly where
// adjust_tempo_cents forks — the group scan at 2+, at a singleton the
// focus's KIND refusal and then the focused OWNER's own clamped landing. The
// full ruling, the deliberate grey-and-card pairing on the group arm and on
// the kind refusal, and the PASS this deliberately answers TRUE for are at the
// declaration (app_state.h).
bool tempo_cent_step_direction_actionable(const AppState& a,
                                          int64_t delta_cents) {
    if (a.selected_markers.size() >= 2)
        return tempo_cent_step_group_actionable(a, delta_cents);
    const auto& mv = a.warpmarkers.markers();
    const int   f  = a.last_selected_marker;
    if (f < 0 || f >= static_cast<int>(mv.size())) return true;  // belt
    // THE KIND REFUSAL GREYS THE PAIR (architect 2026-09-13): a label ref,
    // in either view — asked of the
    // act's own owner, magnitude-blind, so every admitted rung refuses alike.
    if (tempo_cent_step_kind_refusal_for(a, f)) return false;
    const GuiWarpMarker& m = mv[static_cast<size_t>(f)];
    // A PASS ALWAYS FREEZES (in both views) and so always changes. Only an
    // OWNER can rest on a wall, and its wall is the step's own move owner —
    // the same body the act writes through, so the face compares the act's
    // arithmetic and not a second spelling of it. An APPLIED DELTA OF ZERO is
    // the whole no-change test, and it covers both walls: the tempo bracket,
    // and (on a marker carrying a chain) the last term's own ± wall.
    if (m.tempo_inherits) return true;
    return warp_tempo_step_move(m.tempo_cents, m.tempo_deviation_cents,
                                delta_cents).applied != 0;
}

GuiOpRefusal GuiWarpMarkersOps::adjust_tempo_cents_group(
        int64_t delta_cents) {
    // THE WALL SCAN IS THE CONST OWNER ABOVE (2026-08-31;
    // tempo_cent_step_group_actionable — the wall set and the direction's
    // bracket edge, all of it): ANY walled member
    // refuses the whole press, and the Up / Down buttons grey on that same
    // answer.
    // AND IT RUNS AHEAD OF THE COALESCE VERDICT (2026-08-31): A WALL NO-OP
    // TOUCHES NOTHING. The verdict's call invalidates the coalescing stamp on a
    // physical press, so with the scan behind it a refused KEY press would
    // split the previous undo run while the same press on the GREYED button
    // never dispatches and leaves it whole — one wall, two undo behaviours.
    // The discriminator is the FACE and not the card: this refusal KEEPS its
    // card, and it runs first anyway because the button greys on exactly this
    // predicate. A press that PASSES the scan is unaffected: the scan is const
    // and reads no coalescing state.
    // IT STILL SAYS SO, AND THAT PAIRING IS DELIBERATE (architect 2026-08-31,
    // the refinement arc's rule pair): a command whose effect spreads across
    // the screen keeps its card even where its button greys — a group step
    // would have moved every selected flag's value, so it is not the
    // one-dimensional already-at-its-state refusal, which is silent.
    // The sentence is one for the whole wall set (a pass, a ref, a marker
    // at the bracket edge) because what
    // the press needs to know is that the GROUP could not move as a group, not
    // which member walled — naming the member would be a second act's worth
    // of detail for a press that changed nothing.
    if (!tempo_cent_step_group_actionable(app, delta_cents))
        return "One of the selected markers cannot take this tempo change";
    // THE GROUP STEP STOPS A LIVE PLAY, the singleton's clause (architect
    // 2026-10-14; the stop rule at stop_playback_if_playing's
    // declaration): past the arm's one refusal every member steps by the whole
    // delta, so every accepted press writes, and the stop stands ahead of
    // every write the press makes.
    playback_lifecycle.stop_playback_if_playing();
    // AND THE GROUP'S ACCEPTED PATH SPENDS THE SELECTION, past the one refusal
    // this arm has (the verdict above) and ahead of its changed-path belt: a
    // group step that acts is exactly the press Add to selection was built
    // for, and it ends that pass. The branch-local placement is argued at the
    // group fork in adjust_tempo_cents above; the class's rule and its
    // inventory are at selection_consumed (app_state.h).
    selection_consumed(app);
    // THE COALESCE VERDICT, now past the one refusal this act has. It is
    // computed BEFORE the invalidate inside the call (the order rule at
    // coalesce_gesture), and `merge` is consumed below; order-independent of
    // the mutation otherwise. The
    // selection IS compared (architect 2026-08-01), which is what keeps a rapid
    // re-tap over a RE-MADE group from merging into the previous group's entry —
    // the group is coalesce-eligible unchanged either way, and the Up/Down step is
    // the only route reaching here with kind TempoStep.
    const bool merge =
        undo.coalesce_gesture(GestureKind::TempoStep);
    const auto& mv = app.warpmarkers.markers();
    const int n = static_cast<int>(mv.size());
    std::vector<GuiWarpMarker> pre_state = mv;
    // Apply the press's own signed cent count to each selected member —
    // ±1, the bare arrow's one cent (plain integer arithmetic — the
    // structural producer discipline), a DISABLED member included
    // (2026-09-13); none of them is walled
    // (checked above, and the scan asks whether the member can take the WHOLE
    // step), so every add stays in-bracket and actually changes the value;
    // positions untouched, so no reorder/remap. NO MEMBER CARRIES AN ITERATION
    // BRACKET HERE (2026-09-10): a bracket exists only while grid iterations
    // is lit, and while it is lit this step is one of the acts the lock
    // refuses, so no per-member retroactive clamp rides this loop. The undo
    // entry's touched hints are the stepped
    // members — every in-range selected index.
    std::vector<int> touched;
    for (int idx : app.selected_markers) {
        if (idx < 0 || idx >= n) continue;
        GuiWarpMarker* m = app.warpmarkers.marker_mut(idx);
        if (!m) continue;
        // THE STEP'S OWN WRITE (warp_tempo_step_write, app_state.h): the
        // total and, where the member carries one, its chain's last term,
        // both by the press's delta. The scan above guaranteed the WHOLE
        // step, so the move's applied delta is delta_cents here and the
        // composition is a plain add on both fields.
        warp_tempo_step_write(*m, warp_tempo_step_move(
            m->tempo_cents, m->tempo_deviation_cents, delta_cents));
        touched.push_back(idx);
    }
    // Defensive (a fully-stale selection): a belt against an invariant the
    // selection layer keeps, so it says nothing (GuiOpRefusal's contract).
    if (touched.empty()) return std::nullopt;
    // ONE undo entry per press, with identity hints: no reorder happens
    // (positions untouched), so touched_snapshot == touched_live == the stepped
    // indices. A merged tap skips the push: THE BURST'S OPENER owns the
    // pre-burst snapshot and its hints (the tap window's rule, stated once at
    // Undo::coalesce_gesture). NO SELECTION-DRIVEN STEM WORK IS
    // OWED HERE: the step leaves the selection as it was (the selected look
    // stands on the same members, render.h's THE STATES), so the group's cue
    // is its members' selected flags plus the landed cursor, its line the
    // focus's stem.
    // (The skip is the whole per-press action.)
    if (!merge) undo.push_undo_warp(std::move(pre_state), touched, touched);
    // Settle the burst, POST-mutation: the stamp, or — on a merged press that
    // stepped every member back to the burst entry's own snapshot — the
    // BYTE-EQUAL POP of that entry (the rule is at Undo::record_gesture). The
    // group's all-or-nothing rigidity is what makes the whole store the honest
    // subject of that compare.
    undo.record_gesture(GestureKind::TempoStep, merge);
    undo.recompute_dirty();
    viewport.invalidate_top_strip();
    // (A tempo step can move a marker in or out of the RED set — a value that
    // normalizes to the 1.00 fallback — which strikes its label or lifts the
    // strike (resolve_flag_face, render.cpp; the flag's look and the stem do
    // not follow the red set). The flag cache's rebuild on the store's new
    // generation damages every flag it changed, the struck label among them
    // (maybe_rebuild_flag_cache's tail), so the repaint is owed no damage
    // of its own here.)
    // Target view's synchronous re-warp (the plate must re-warp when a
    // tempo is authored there), THEN re-land the playhead on the FOCUSED marker's
    // post-step image: the marker lane owns the playhead (the rule is stated in
    // full at land_playhead_on_marker, input_pointer.cpp) applied to a value
    // gesture that moves images. A GROUP step changes EARLIER selected members'
    // tempos too, and an upstream member's change moves every downstream image
    // INCLUDING the focused member's; without this the coincident playhead (the
    // land put it on the focused marker) would strand off it after the re-warp.
    // The group's REACH is what differs from the singleton's, not the rule — the
    // singleton runs the same re-land, for the rarer label-definition
    // repricing that can move even its own image. In source view (identity
    // domain, no image moves) the cursor is written the value it holds, and
    // the camera alone is left to act: the singleton's keep-visible (a focus
    // the press found off screen is centered, architect 2026-12-29), the
    // group's range (architect 2026-12-30).
    // THE TAIL IS THE SINGLETON'S, THROUGH THE ONE BODY (warp_tempo_write_tail
    // above, which carries the re-land argument and the stem's silence). The
    // REACH differs from the singleton, and THE CAMERA: the stepped rows are
    // handed over, and where they are two or more the camera is the group's,
    // their whole range shown (architect 2026-12-30; the tail's THE GROUP
    // STEP'S CAMERA).
    warp_tempo_write_tail(app, audio, viewport, target_render,
                          TempoTailHold::OutWhereTheImageMoves, touched);
    return std::nullopt;
}

// -- THE ITERATION BOUND STEP (architect 2026-09-04) --------------------------
//
// The vertical arrows' second body. On the road he does not type, so the two
// bounds are CELLS on the flag, each addressable by a click and stepped by
// the arrows, each with its own editor (2026-09-05), the flag editor
// carrying no bracket at all. What
// follows mirrors adjust_tempo_cents' shape one clause at a time: the leading
// refusal block named whole in a predicate the face reads, the wall asked
// through the directional face, the
// value-shaped kind refusal on a card, and the mutation through the one
// landing owner. THERE IS NO STAMP AND NO ENTRY at the end of it (below). The
// contracts are at the declarations (warpmarkers_ops.h, app_state.h's bound
// step block); what is argued here is only what differs from the tempo step.
//
// WHAT DIFFERS. The subject is a bound in the bracket's delta domain, not the
// base tempo, so the walls are the clamp window and the partner bound
// (iter_bound_step_landing). The eligibility is the sweep's own
// (iter_popup_eligible_marker): a marker without a tempo of its own has no
// bracket to step, and a disabled marker has no range at all — so the
// singleton REFUSES those markers on a card.
//
// AND THERE IS NO GROUP ARM, WHERE THE TEMPO STEP HAS ONE (architect
// 2026-09-10: the bound cells "are considered outside of undo, and so in many
// ways they're a separate system", and "iterations mode is by design targeting
// each marker individually"). It is not a policy this body enforces, it is a
// state that cannot arise: EVERY ROAD ONTO A BOUND AXIS SINGLE-SELECTS — the
// plain cell press (run_marker_click_act, whose modified arms refuse a
// non-payload cell outright) and the bound editor's open
// (enter_iter_bound_edit), the walk landing on the payload alone (architect
// 2026-11-02, marker_walk_landing) — and
// every Selection mutator that GROWS a selection seats the focus through
// Selection::seat_focus, which puts the axis back on the payload. So a 2+
// selection with Lower or Upper addressed does not exist, and there is no
// group arm, group wall scan or group fork for it, not even as a belt. The
// TEMPO step's group arm is untouched: the
// payload axis is where a group lives. A blank bracket starts at [0, 0] and the
// first step authors it, both bounds written through the one write site
// (iter_bound_step_write, app_state.h) — which is also where the step and
// the cell editor's commit meet one rule, that a pair of two zeroes is the
// cleared bracket, so a step can author a bracket but never come to rest on
// the blank one. AND
// NOTHING
// RENDERS: a bracket is not a map input (excluded from build_warp_frame_map
// and from the render recipe alike, the flag editor's bracket-only commit
// being the precedent), so there is no trigger and no target-view re-warp —
// the step is target-legal as the
// bracket is.
//
// ITS FOCUS RE-LANDS ALL THE SAME, FOR THE KEEP-VISIBLE ALONE (architect
// 2026-12-29, of a bound stepped on a marker panned off screen, whether it
// follows the rule of the other edits, centered when found off screen: "2
// agree."). The bracket moves no marker and no map, so the focus's image
// stands: the cursor rests on it and is written the value it holds, the hold
// posture's bit stands, on screen nothing moves, and a focus the step found
// off screen is centered, flying inside the tap's act
// (Viewport::reseat_playhead_on_written_focus; ONE METHOD OF PAGING,
// viewport.cpp). UNDER A HELD UP / DOWN the first step that finds the focus
// off screen flies it in as a tap does (GuiCameraFlight::found_write), and
// the later steps, their entry reading that landing, find it on screen and
// move nothing. THE COST, ACCEPTED, the tempo step's own
// (warp_tempo_write_tail): on screen the reseat's no-scroll branch damages
// the whole waveform area at each step. A step that writes nothing (a wall,
// a tie follower's refusal) re-lands nothing.
//
// AND NOTHING IS RECORDED (architect 2026-09-10: "They just don't go in the
// undo stack at all; they're considered transient by design"). The step stops
// a live play, writes
// the store, damages the marker lane and asks the re-land above; there is no
// snapshot, no undo entry,
// no coalesce verdict, no gesture stamp and no dirty re-derive — the bracket
// is outside the undo domain whole, and the mode it lives in freezes the
// history while it stands (authoring_locked, app_state.h). THE STOP IS NO
// READING OF THAT DOMAIN, nor of what plays, the bracket changing neither: it
// is the symmetry of the key edits on the selected marker (architect
// 2026-12-30; the stop rule, playback_lifecycle.h). It moves no
// cursor, so the re-land behind it writes the value the cursor holds.
//
// IT HAS A TWIN (2026-09-09), GuiPhaseResetMarkersOps::adjust_iter_bound_
// hops, which is this body clause for clause in the HOP domain over the
// phase-reset store. The two share THREE PREDICATES (iter_bound_step_actionable
// and the two below), each forking on
// the live column inside its own body, so the Up/Down dispatch, the buttons'
// face and their tooltip keep ONE switch each.

// The DIRECTIONAL half of the Up/Down face with a bound addressed — the
// contract is at the declaration (app_state.h). A SINGLETON COMPARE ON EITHER
// COLUMN and nothing else (2026-09-10), the act having no group arm to fork
// with.
bool iter_bound_step_direction_actionable(const AppState& a,
                                          const GuiAudio& audio,
                                          MarkerCell side,
                                          int64_t delta) {
    // A TIE FOLLOWER GREYS BOTH ARROWS (architect 2026-09-19, ahead of the
    // column fork because the rule is one rule on both): the cell's numbers
    // are the LEADER's and only the leader's cells step, so nothing visible
    // would move. The GREY is the button's message and the KEY still cards,
    // the act asking this same predicate ahead of the wall test
    // (kBoundCellTiedCard, app_state.h).
    if (addressed_bound_cell_is_tie_follower(a)) return false;
    // THE PHASE ARM: the same singleton compare in the hop domain. An
    // INELIGIBLE focus (a disabled reset) is unreachable, the warp arm's own
    // rule below, and answers TRUE so the landing owner is asked only of an
    // eligible reset.
    if (a.active_markers_view == 'P') {
        const auto& pv = a.phaseresetmarkers.markers();
        const int   f  = a.last_selected_marker;
        if (f < 0 || f >= static_cast<int>(pv.size())) return true;  // belt
        if (!phase_reset_iter_eligible_marker(pv, f)) return true;
        const GuiPhaseResetMarker& p = pv[static_cast<size_t>(f)];
        const int start = side == MarkerCell::Upper
                              ? p.iter_end_hops.value_or(0)
                              : p.iter_start_hops.value_or(0);
        return phase_iter_bound_step_landing(a, audio, f, side,
                                             static_cast<int>(delta)) != start;
    }
    const int64_t delta_cents = delta;
    const auto& mv = a.warpmarkers.markers();
    const int   f  = a.last_selected_marker;
    if (f < 0 || f >= static_cast<int>(mv.size())) return true;  // belt
    // An INELIGIBLE focus is unreachable — a bound cell is addressed only
    // where its cell paints, on an eligible marker, and while the lamp stands
    // the lock refuses every act that could take the carrier away — and
    // answers TRUE so the landing owner is asked only of an eligible marker;
    // only an eligible marker's bound can rest on a wall, and its wall is the
    // landing owner's own answer.
    if (!iter_popup_eligible_marker(mv, f)) return true;
    const GuiWarpMarker& m = mv[static_cast<size_t>(f)];
    const int64_t start = side == MarkerCell::Upper
                              ? m.iter_end_cents.value_or(0)
                              : m.iter_start_cents.value_or(0);
    return iter_bound_step_landing(mv, f, side, delta_cents) != start;
}

GuiOpRefusal GuiWarpMarkersOps::adjust_iter_bound_cents(
        MarkerCell side, int64_t delta_cents) {
    // THE LEADING REFUSAL BLOCK, named whole (iter_bound_step_actionable) and
    // read by the Up/Down face too, so no tap reaches it. One sentence for
    // the mode, the column, an empty selection and a missing focus: the step
    // wants a focused warp marker's range and has none. THE SUBJECT PAST IT IS
    // THE FOCUS AND ONLY EVER THE FOCUS (2026-09-10): a bound axis implies a
    // singleton selection by construction, so there is no size fork here.
    if (!iter_bound_step_actionable(app))
        return "Select a warp marker to change its range";
    // THE TIE'S REFUSAL, RANKED AHEAD OF THE SILENT WALL (architect
    // 2026-09-19): all acts are on the leader, so a follower's cell steps
    // nothing — and it must be said in words, because the arrows' directional
    // face greys on this very predicate and a greyed face's reason is the
    // key's card. It ranks here and not below the wall test for that reason
    // alone: the wall test answers false on a follower too, and a silent
    // return there would leave the press unexplained.
    if (addressed_bound_cell_is_tie_follower(app)) return kBoundCellTiedCard;
    // THE WALL IS A SILENT, FACED NO-OP: the face greys on it (the Up/Down
    // arms read this very predicate), so the key says nothing either — a
    // benign one-dimensional refusal already at its state, the cell's own
    // value being the place to glance.
    if (!iter_bound_step_direction_actionable(app, audio, side, delta_cents))
        return std::nullopt;
    const auto& mv_const = app.warpmarkers.markers();
    const int f = app.last_selected_marker;
    // A stale focus is a belt against the selection layer's own invariant
    // (in range by iter_bound_step_actionable above), so it says nothing.
    if (f < 0 || f >= static_cast<int>(mv_const.size())) return std::nullopt;
    std::vector<GuiWarpMarker> proposed = mv_const;
    GuiWarpMarker& m = proposed[static_cast<size_t>(f)];
    // THE LANDING IS ASKED OF THE LIVE STORE, which is byte-equal to the copy
    // at this point and is what the owner needs to see the tie's other
    // members (iter_bound_tie_window, app_state.h).
    const int64_t landing =
        iter_bound_step_landing(mv_const, f, side, delta_cents);
    // Both bounds go through the one write site (iter_bound_step_write): a
    // blank bracket becomes [0, 0] with the step applied to its addressed
    // side, a set one keeps its partner as it was, and a pair that lands on
    // two zeroes clears — the blank rule, which the cell editor's commit takes
    // from the same owner. The landing owner
    // already holds lo <= hi and
    // the clamp window, so the retroactive clamp has nothing to do here and is
    // not called.
    iter_bound_step_write(m, side, landing);
    // Unreachable past the wall test above: the directional face admitted
    // this press only because the landing differs from the resting bound, and
    // the write moves the store either way — it sets the addressed side to a
    // value the bracket did not hold, or it clears a bracket that was set (an
    // already-blank one cannot land on [0, 0]: its start is 0 and the partner
    // walls the landing there). Kept as the belt it is.
    if (m.iter_start_cents == mv_const[static_cast<size_t>(f)].iter_start_cents &&
        m.iter_end_cents   == mv_const[static_cast<size_t>(f)].iter_end_cents)
        return std::nullopt;
    // THE STEP STOPS A LIVE PLAY (architect 2026-12-30: "we make the bound
    // step stop a live play for symmetry"; the stop rule at
    // stop_playback_if_playing's declaration). Past every exit above — the
    // refusal block, the tie's card, the wall's silent no-op and the two
    // belts — and ahead of the write: the body's own stop, the key's press
    // having stopped at its door.
    playback_lifecycle.stop_playback_if_playing();
    app.warpmarkers.markers_mut() = std::move(proposed);
    // The marker lane repaints its cells — the store's generation moved, so
    // the flag cache rebuilds under the top strip's damage. The bound itself
    // changes nothing of the waveform: a stem reads the class, and a bound
    // changes no class; no map moved, so no image moved.
    viewport.invalidate_top_strip();
    // The focus's re-land, for its keep-visible alone (the head: a focus
    // found off screen is centered; the whole waveform area damaged where it
    // stands on screen).
    viewport.reseat_playhead_on_written_focus(source_frame_to_active_domain(
        app, audio,
        app.warpmarkers.markers()[static_cast<size_t>(f)].time_frame));
    return std::nullopt;
}

// THE WHOLE STEP OF ONE TARGET-VIEW NUDGE — the contract, the direction and
// the readers are at the declaration (app_state.h): the governor through its
// one owner, then the singleton cent step's own seed and its own landing.
// THE SLICE IS TAKEN FOR A PASS ALONE: the seed reads the projection only
// where the governor inherits (warp_tempo_step_start returns an owner's
// authored pair before it reads the list), and the Left / Right face asks
// this on every tick.
TempoNudgeStep tempo_nudge_step(const AppState& a, const GuiAudio& audio,
                                int marker, int direction) {
    TempoNudgeStep s;
    s.governor = tempo_governor_of(a, audio, marker);
    if (!s.governor.steps) return s;
    const std::vector<GuiWarpMarker>& mv = a.warpmarkers.markers();
    const GuiWarpMarker& g = mv[static_cast<size_t>(s.governor.index)];
    const std::vector<WarpMarker> resolved =
        g.tempo_inherits ? slice_to_warp_markers(mv)
                         : std::vector<WarpMarker>{};
    const WarpTempoStart start = warp_tempo_step_start(
        g, resolved, s.governor.index, audio.sample_rate(),
        static_cast<long>(audio.total_frames()));
    s.start_cents = start.cents;
    s.start_scale = start.scale;
    // LEFT IS EARLIER IS ONE CENT MORE: under one binding of the label
    // references the image falls as the cents rise (the declaration says
    // where a press crosses the resolver's envelope and it does not).
    s.cents = warp_tempo_step_move(start.cents, g.tempo_deviation_cents,
                                   direction < 0 ? +1 : -1).cents;
    return s;
}

// THE WARP NUDGE — bare Left / Right on a selected warp marker IN TARGET VIEW
// (architect 2026-12-24: "left/right nudge can ride the drag (they are the
// same action in target warp)"; the two gestures' rule is at
// horizontal_gesture_warps, app_state.h, the drag at tempo_drag.h's head).
// ONE PRESS IS ONE CENT OF THE GOVERNOR'S TEMPO: Left moves the focused
// marker EARLIER (its governor one cent faster), Right later — AT EVERY CENT
// BUT AN ENVELOPE CROSSING (2026-12-24; the one statement at
// tempo_cents_placing_frame's declaration, warp_frame_map_view.h): where a
// label reference the governor's tempo prices stands before it, the cent
// that takes its implied tempo across the resolver's envelope rebinds it
// and the marker jumps, either way, exactly as it does under Up / Down on
// the governor at that cent; this act builds no guard against it. IT MOVES NO
// MARKER: the focused marker's time_frame is never written — its IMAGE moves,
// as it moves under an Up / Down step of that same governor — so horizontal
// placement stays the source view's (nudge_selected_markers, below).
//
// IT IS THE SINGLETON CENT STEP ON THE GOVERNOR, through that step's own
// owners and its own tail, with the nudge's own prologue in front:
//   * THE PROLOGUE IS THE NUDGES' SHARED ONE (position_nudge_prologue: the
//     group-verb doctrine at the head of position_nudge.h stays one
//     doctrine). Its refusal set is the nudge's verdict, whose T+W arm asks
//     this act's own step owner (marker_nudge_verdict, tempo_nudge_step), so
//     the Left / Right keys grey exactly where a singleton press refuses
//     here; past it the coalesce verdict, the press's one playback stop, and
//     for a 2+ selection THE COLLAPSE to the focus with the playhead landed
//     on it. THE FOCUS STAYS THE NUDGED MARKER throughout: the governor is
//     written and never selected.
//   * THE GOVERNOR AND WHAT IT MAY BE are the tempo drag's, one owner
//     (tempo_governor_of): no governor, a coincident one, a label reference
//     and the lock refuse; a pass is frozen to owning by the write.
//   * THE WRITE is the absolute tempo write the two drags make
//     (warp_tempo_drag_write, above), handed the step owner's seed and
//     landing: warp_tempo_step_move and warp_tempo_step_write, no second
//     arithmetic.
//   * THE UNDO AND THE BURST ARE THE NUDGE'S, COALESCING AS UP / DOWN'S DO:
//     one whole-store entry at the burst's first press and none at a merged
//     one, settled by Undo::record_gesture (the stamp, or the byte-equal
//     pop), under GestureKind::WarpNudge — the warp column's Left / Right
//     gesture in either meaning; the audio view is a term of the merge test,
//     so a placement burst of source view and a warp burst of target view
//     never share an entry, and neither merges with an Up / Down burst, whose
//     subject is the focus's own tempo. THE ENTRY NAMES THE NUDGED MARKER
//     (2026-12-24; the identity hints' reason (c), restore_touched_indices,
//     app_state.h): the row written is the governor's, which the hand never
//     held, so the burst's opener pushes its entry with the FOCUS in both
//     coordinate spaces, and an undo or a redo of the burst selects the
//     nudged marker, the playhead on its image, as an undo of Up / Down
//     leaves the stepped marker selected. A MERGED PRESS PUSHES NOTHING AND
//     THE OPENER'S HINT STANDS: the merge test holds the selection equal to
//     the one the opener left (Undo::coalesce_gesture), so every press of
//     the burst nudged that one marker, and its index never moves, no frame
//     being written and nothing reordered (the position nudges, which
//     reorder, refresh theirs).
//   * THE TAIL IS THE TEMPO WRITE'S (warp_tempo_write_tail, above): the
//     synchronous re-warp, the playhead re-landed on the FOCUS's image —
//     which this write moved, so the playhead follows the nudged marker —
//     and the preview's trigger. The picture moves on the map's blend as
//     after Up / Down (canvas_scroll.h's THE MAP'S BLEND: the act's end
//     starts it, the map changed, also where the re-land paged the camera),
//     and NO CAMERA IS ASKED OF THE HOLD POSTURE: this is the tempo drag's
//     act by a key, so the nudged marker's flag goes to its new place on the
//     glass with the blend, the playhead's line on it, as it goes under the
//     pen; the camera stands but for the re-land's keep-visible page.
// ITS REFUSALS: one CARD, for a governor that is a label reference, on the
// cent step's own sentence (kLabelRefHasNoTempoCard); every other is SILENT —
// no governor, a coincident governor and the governor's wall (its bracket's
// end, or its deviation chain's last term's where that is nearer) are the
// one-dimensional kind a greyed key answers, as the position nudge's wall is,
// and the lock is the key gate's above the dispatch. THE PAINTED-EDGE REFUSAL
// HAS NO MEANING HERE AND IS NOT ASKED: it refuses a FRAME authored where no
// viewport paints it (kMarkerNudgeOffEdgeCard), and this act authors none.
// IT SPENDS NO SELECTION POSTURE, the position nudge's own answer
// (selection_consumed's WHAT IS NOT A CALLER, app_state.h). IT REPEATS WHILE
// THE KEY IS HELD as every arrow does (redesign_button_repeats), each step an
// ordinary tap inside the tap window, the preview's render waiting for the
// release (GuiTargetRender's THE HELD KEY'S RUN).
GuiOpRefusal GuiWarpMarkersOps::nudge_governor_tempo(HorizontalArrowStep step) {
    const PositionNudgePrologue pro = position_nudge_prologue(
        app, audio, playback_lifecycle, selection, viewport, undo,
        GestureKind::WarpNudge, step);
    const int direction = step.count < 0 ? -1 : +1;
    if (!pro.ok) {
        // The one carded term of the refusal set, reported by the prologue
        // (MarkerNudgeVerdict::GovernorKind): the sentence is the step's own,
        // read back from the owner that refused.
        if (!pro.governor_kind) return std::nullopt;
        const char* card =
            tempo_governor_of(app, audio, app.last_selected_marker)
                .kind_refusal;
        return card != nullptr ? GuiOpRefusal{card} : std::nullopt;
    }
    // THE STEP, ASKED AGAIN PAST THE COLLAPSE: a singleton's is the one the
    // prologue's verdict passed; a 2+ press passed that term unasked (the
    // collapse changes the screen whatever the step then does), so its focus
    // meets its governor here — carded on the reference's sentence, its face
    // having stood lit, silent on the rest, the collapse, the land and the
    // stop standing as the press's own acts.
    const TempoNudgeStep s =
        tempo_nudge_step(app, audio, pro.focused, direction);
    if (s.governor.kind_refusal != nullptr)
        return GuiOpRefusal{s.governor.kind_refusal};
    if (!s.moves()) return std::nullopt;
    std::vector<GuiWarpMarker> pre_state = app.warpmarkers.markers();
    // The write: false only where the landing is the value standing, which
    // moves() has already refused — a belt, silent.
    if (!warp_tempo_drag_write(app, s.governor.index, s.start_cents,
                               s.start_scale, s.cents))
        return std::nullopt;
    // One entry a burst (the head's THE UNDO AND THE BURST), naming the
    // nudged marker on both sides: a merged press
    // skips the push, and the settlement runs post-mutation.
    if (!pro.merge)
        undo.push_undo_warp(std::move(pre_state),
                            /*touched_snapshot=*/{pro.focused},
                            /*touched_live=*/{pro.focused});
    undo.record_gesture(GestureKind::WarpNudge, pro.merge);
    undo.recompute_dirty();
    // The governor's own flag shows its new number (the cent step's damage).
    viewport.invalidate_top_strip();
    warp_tempo_write_tail(app, audio, viewport, target_render,
                          TempoTailHold::GoesWithTheMarker,
                          kTempoTailOneMarker);
    return std::nullopt;
}

// THE POSITION NUDGE — bare Left / Right on a selected warp marker IN SOURCE
// VIEW: nudge the FOCUSED warp marker by one millisecond per press (below).
// direction: -1 for earlier (up/left), +1 for later (down/right).
//
// HORIZONTAL MOVEMENT IS A FOCUS ACT — GROUPS ARE NEVER MOVED (architect
// 2026-07-29): a 2+ selection COLLAPSES TO ITS FOCUS in the shared prologue (which
// also lands the playhead there) and the focus takes this one step, so the body
// below is the singleton op unconditionally. The doctrine and the group-verb
// rule it instances are stated once at the head of position_nudge.h.
//
// SOURCE VIEW ONLY: horizontal placement of a warp marker is the source
// view's alone (architect 2026-12-24, the rule at horizontal_gesture_warps,
// app_state.h). In W+TARGET the same press is the warp, nudge_governor_tempo
// above, the dispatch site in input_handler.cpp owning the routing.
//
// The wall regime over the identity map, one shape: the marker steps ONE
// MILLISECOND per press (architect 2026-11-15; position_nudge.h's ONE
// MILLISECOND A PRESS) — no modifier changes the step size
// (horizontal_arrow_step in gui_input.h) — through position_nudge_landing, and
// its delta is CLAMPED into its own wall headroom, walls
// exactly reachable — the unified wall policy, stated once at the head of
// position_nudge.h. The camera term (the hold posture's, nudge_camera) is
// only passed through to finish_position_nudge (NudgeCamera::HoldColumn,
// position_nudge.h) and never changes the step or the wall. Crossing a neighbor is legal and goes through the
// reorder-and-remap below; the render boundary collapses an exact-frame tie to one
// 1.00 owner.
GuiOpRefusal GuiWarpMarkersOps::nudge_selected_markers(
        HorizontalArrowStep step, NudgeCamera camera) {
    // Shared guard prologue: the WHOLE refusal set as one predicate (the Left /
    // Right buttons' own marker_nudge_actionable — the state and geometry
    // guards, the focused-index belt and THE WALL, all of it ahead of the
    // coalesce stamp), then the coalesce verdict, then THE COLLAPSE + LAND that
    // makes this a focus act — which carries the collapse's own playback stop
    // (the playhead-follows / lead-in rationale lives at the declaration). ITS
    // refusals say NOTHING and that is the reason channel's own rule
    // (GuiOpRefusal, warpmarkers_ops.h): every one of them is either an OUTER
    // gate's card already (the loading gate's),
    // a belt against an invariant the selection layer keeps, or the wall, whose
    // silence is paired with a greyed button — the prologue's own declaration
    // names each — BUT ONE, the painted-edge term (2026-09-26), which the
    // prologue reports and this twin cards. `step` is passed for the wall and
    // edge terms alone.
    const PositionNudgePrologue pro = position_nudge_prologue(
        app, audio, playback_lifecycle, selection, viewport, undo,
        GestureKind::WarpNudge, step);
    // The one carded refusal of the set, the painted-edge term (the rule at
    // marker_nudge_verdict's declaration, app_state.h).
    if (!pro.ok)
        return pro.off_edge ? GuiOpRefusal{kMarkerNudgeOffEdgeCard}
                            : std::nullopt;
    const bool merge = pro.merge;
    const auto& mv = app.warpmarkers.markers();
    const int   f  = pro.focused;   // validated in [0, mv.size()) by the prologue

    const int64_t orig_f = mv[f].time_frame;
    // ITS RANK ON ITS FRAME BEFORE THE WRITE (CueKey's ordinal): the tail's
    // name for this marker's flag as it was painted (finish_position_nudge).
    const int orig_rank = cue_rank_on_frame(mv, f);

    // THE WALL-REGIME MIDDLE, through the shared landing owner since
    // 2026-08-31 (position_nudge_landing, position_nudge.h — the painted-column
    // step, the headroom clamp that makes the wall exactly reachable, and the
    // walls-win belt, all three argued at its declaration): the twins' two
    // verbatim copies became ONE when the Left / Right buttons' face needed the
    // landing as a const owner to compare against, a caller-side copy being the
    // drift the truthful-buttons rule exists to prevent. The anchoring basis is
    // the DISPLAYED map there, which in source view, this act's one view, is
    // the empty
    // identity map — every commit a plain integer frame, at the working zoom
    // an exact multiple of the working column. Crossing a
    // neighbor is legal and goes through the reorder-and-remap below.
    int64_t committed_f =
        position_nudge_landing(app, audio, orig_f, step);
    // POST-CLAMP IDENTITY IS A SILENT NO-OP: a press already resting on its wall
    // (or one whose step resolved to the same frame) writes NOTHING — no
    // undo push, no damage (the key's press has stopped a live play at its
    // door, the stop rule at stop_playback_if_playing's declaration).
    // AND IT IS SILENT (architect 2026-08-31: no card for the wall): a benign
    // one-dimensional refusal already at its state says nothing — the marker
    // is one flag in one place, and the glance that asks whether it moved is
    // the glance that answers. (A zero-step press cannot arise off a wall
    // anyway: a millisecond is at least one whole frame,
    // millisecond_frames.)
    // WHAT STILL REACHES IT is the 2+ press whose FOCUS rests on a wall: the
    // prologue asks the same landing ahead of the coalesce stamp now, so a
    // SINGLETON at its wall never gets this far (the wall no-op touches
    // nothing — the rule is at the prologue), while a group press passes that
    // term unconditionally, collapses, lands, and then finds its wall here.
    // (The press's playback stop is the prologue's, past its refusal verdict
    // and ahead of this landing — position_nudge_prologue.)
    if (committed_f == orig_f)
        return std::nullopt;
    // THE PAINTED EDGE, for the 2+ press alone in practice: a singleton's
    // off-edge landing refused in the prologue (marker_nudge_verdict), while a
    // group press passes that term, collapses and lands, and meets it here —
    // carded, as its face was lit (source_frame_off_right_edge,
    // warp_frame_map_view.h).
    if (source_frame_off_right_edge(app, audio, committed_f))
        return GuiOpRefusal{kMarkerNudgeOffEdgeCard};

    std::vector<GuiWarpMarker> pre_state = app.warpmarkers.markers();
    // Identity hint (the diff matcher is identity-blind for a column-snapped move
    // — the moved row can land field-identical on another row). touched_snapshot
    // names the nudged marker in PRE-reorder snapshot coordinates = its current
    // index.
    std::vector<int> touched_snapshot{f};
    if (GuiWarpMarker* m = app.warpmarkers.marker_mut(f))
        m->time_frame = committed_f;
    // A nudge may cross a neighbor; restore time order and remap the index-shaped
    // state (the selection follows its marker to the new slot).
    remap_marker_indices_after_reorder(
        app, reorder_markers_by_time(app.warpmarkers.markers_mut()));
    // touched_live: the nudged marker's POST-reorder live index — read off the
    // selection, which the remap rewrote in place and which is exactly this one
    // marker (the prologue collapsed to it).
    std::vector<int> touched_live(app.selected_markers.begin(),
                                  app.selected_markers.end());
    // Coalesce a run of taps: THE BURST'S OPENER pushed the pre-burst
    // snapshot with the identity hints (the tap window's rule, stated once at
    // Undo::coalesce_gesture); each merged tap behind it skips the
    // redundant push and instead REFRESHES the surviving entry's touched_live
    // to this press's post-reorder index (touched_snapshot stays the opener's pre-burst
    // coordinates — a restore produces that snapshot, and the whole run moves the
    // same marker, a selection change ending the run through the window's
    // subject test). The post-mutation re-record happens in the shared tail.
    if (merge) {
        undo.refresh_coalesced_touched_live(std::move(touched_live));
    } else {
        // The warp POSITION NUDGE (the receiving marker's own image slides). A
        // restore owes no stem bit: the stem record is published by the flag
        // cache's rebuild, keyed on the store, the selection and the flags
        // under the playhead.
        undo.push_undo_warp(std::move(pre_state),
                            std::move(touched_snapshot),
                            std::move(touched_live));
    }
    // Shared commit tail: record/dirty/invalidate (its full-waveform damage moves
    // the nudged marker's flag and the playhead's line on it), playhead follow (committed_f is
    // reorder-independent, and hiding the overlay through the movement owner
    // it writes with), and the
    // view-independent target trigger (no synchronous re-warp — source-view warp
    // pixels don't depend on the map). Ordering rationale at the declaration.
    finish_position_nudge(app, audio, viewport, undo,
                                GestureKind::WarpNudge, merge, orig_f, orig_rank,
                                committed_f, camera, target_render);
    return std::nullopt;
}
