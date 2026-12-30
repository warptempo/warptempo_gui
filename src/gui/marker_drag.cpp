#include "marker_drag.h"

#include "audio.h"
#include "gui_display_context.h"
#include "warp_frame_map.h"
#include "warp_frame_map_view.h"
#include "phaseresetmarkers.h"
#include "target_render.h"
#include "warpmarkers.h"

#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace {

// THE COMMIT'S CONVERSION, commit_drag's store write: THE EXACT FRAME OF THE
// FREE PROPOSAL (architect 2026-11-15, the no-grid arc, ruling B: "B, yes,
// also the exact frame there" — a drag commits where the pen left the mark,
// to the frame). A proposal bit-equal to the original keeps the original (a
// wander returning exactly to the press x, dodging the two-hop's non-bitwise
// identity); anything else is the proposal's own source frame — the motion
// arm's value, the press's frame plus the pointer's real travel carried
// through the displayed map in both views (apply_drag_motion) — taken whole
// through snap_authored_frame, the ONE double-to-authored route, then the
// integer walls [0, total − 1]. No painted column is asked: the mark rests
// where it was painted under the pen, within half a frame. A MARKER STILL
// NEVER SNAPS TO THE LAST FRAME (architect 2026-10-14): a marker at EOF is
// useless and snapping is avoided; the wall is only where a proposal past
// it stops.
int64_t committed_frame_for_proposal(const GuiAudio& audio, double proposed,
                                     int64_t original) {
    if (proposed == static_cast<double>(original)) return original;
    const int64_t eof_wall = audio.total_frames() - 1;
    int64_t t = snap_authored_frame(proposed);
    if (t < 0)        t = 0;
    if (t > eof_wall) t = eof_wall;
    return t;
}

}  // namespace

bool MarkerDragOps::begin_drag(int hit, double mouse_x) {
    if (hit < 0) return false;
    const int sr = audio.sample_rate();
    if (sr <= 0) return false;
    // THE COLUMN IS THE DRAG'S MODE.
    const char column = app.active_markers_view;
    const bool phase_reset = (column == 'P');
    if (hit >= active_marker_count(app)) return false;

    // The active column's frame through its one selector (app_state.h).
    auto t_of = [&](int idx) -> int64_t {
        return active_marker_time_frame(app, idx);
    };

    // ONE MARKER, ALWAYS — GROUPS ARE NEVER MOVED (architect 2026-07-29,
    // HORIZONTAL MOVEMENT IS A FOCUS ACT; the doctrine and the whole dead rigid
    // group-drag machinery are recorded at the head of position_nudge.h). THE
    // ARMING PRESS single-selected `hit` and landed the playhead on it —
    // the flag's click acts AT THE PRESS (2026-08-17)
    // (run_marker_click_act), and nothing mutates the store between press and
    // crossing, which is what keeps the drag subject exactly the grabbed
    // marker.
    // The selection is not read by any arithmetic here; it is what gives the
    // dragged marker its selected look (its flag, render.h's THE STATES),
    // which is why the press owes it.
    // The one-element vectors below are the DragOverlay's storage contract
    // (paint matches a store index against dragging_markers), not a group: slot 0
    // is the dragged marker everywhere in this file.

    // No first-marker pin, either column: every marker is draggable,
    // including a warp marker at time 0. Whatever arrangement results, the
    // parser resolver normalizes it at render/preview time (ambiguity
    // resolves to tempo 1.00, one stderr line per timestamp), so the GUI
    // never pins the gesture.

    DragState d;
    d.active = true;
    d.drag_mode = column;
    d.dragging_markers.assign(1, hit);
    d.original_times.assign(1, t_of(hit));

    // Anchor pointer position — computed at mouse_x in the waveform's X axis,
    // as a plain ACTIVE-domain frame double (one expression, both views; no
    // inverse map). The on_motion delta (mouse_frame -
    // anchor_mouse_time_frame) therefore lives in active-domain frames, and
    // apply_drag_motion carries it into the source domain through the
    // DISPLAYED map's two hops, so the painted flag moves by exactly the
    // pointer's travel. THE VIEWPORT IS THE ITEM BASIS, the displayed map's
    // twin (architect 2026-09-24, strictly as painted): the vp_start and spp
    // the grabbed flag was painted on, not the live viewport, which a
    // viewport-dispatched worker job in flight at the press has already moved
    // ahead of the pixels. The motion path (the drag arm of on_motion,
    // input_pointer.cpp) converts through the same basis, and the freeze holds
    // it from the aimed press to the release; cold, it is the live viewport by
    // its own contract.
    const GuiRect area = waveform_area(app);
    const ItemViewportBasis basis = item_viewport_basis(app, audio);
    d.anchor_mouse_time_frame =
        basis.vp_start + (mouse_x - static_cast<double>(area.x)) * basis.spp;

    // Compute scalar delta_min / delta_max as the dragged marker's ACTIVE-domain
    // wall headroom (architect 2026-07-23).
    // The absolute source walls are zero on the left and the marker EOF wall on
    // the right — total_frames minus one source frame for BOTH columns (one
    // wall for both: warp is
    // structural, build_warp_frame_map refuses sub-frame segments; phase reset
    // walls at total-1 by ruling — a reset in the last source frame has nothing
    // left to re-ground, and total-1 keeps every marker inside the playhead's
    // [0, total-1] domain). Map both walls through the SAME displayed map the
    // drag's mechanics run on (fwd = map_source_to_target; identity in source
    // view), giving [fwd(0) − fwd(orig), fwd(eof_wall) − fwd(orig)] in the ACTIVE
    // (pointer-delta) domain: apply_drag_motion clamps the POINTER delta once
    // against it, so the marker's image stops at its wall in either view. Source
    // view is the identity special case (fwd(x) == x), so the active bounds equal
    // the source bounds. Neighbors do not bound the drag; the marker may cross them
    // freely, and commit_drag reorders the store and remaps the held index.
    const double total = static_cast<double>(audio.total_frames());
    const double eof_wall = total - 1.0;
    const std::vector<WarpFrameMapSegment>& vdmap =
        displayed_or_live_target_map(app, audio);
    const double fwd_orig =
        map_source_to_target(static_cast<double>(d.original_times[0]), vdmap);
    d.delta_min = map_source_to_target(0.0, vdmap)      - fwd_orig;
    d.delta_max = map_source_to_target(eof_wall, vdmap) - fwd_orig;

    // Viewport clamp on top of the absolute data walls above, so a pointer drag
    // can't push the marker FURTHER offscreen, where its precise position — the
    // one being authored — would be hidden. Same active domain and the same
    // painted viewport as the anchor above: viewport_marker_bounds reads the
    // item basis and already returns active-domain values,
    // so its edges fold in directly as [vb.first − fwd(orig), vb.second −
    // fwd(orig)] — no inverse translation to source (that dance existed
    // only because the walls were source-domain).
    //
    // WIDEN the pair to include ZERO. The visible-flag iteration keeps flag
    // CENTERS up to half a flag width past either edge (a half-offscreen flag is
    // still hit-testable on its visible part), so a legal grab can have its center
    // OUTSIDE [vb.first, vb.second] — the naive pair would then exclude 0 and the
    // first nonzero motion would jump the marker INWARD against
    // the pointer. The viewport clamp only exists to stop the drag pushing the
    // marker FURTHER out; a marker grabbed half-offscreen may rest where it is and
    // move inward, never further out. So min the lower headroom with 0 and max the
    // upper with 0: the interval always contains 0, the no-motion identity
    // clamp(0) == 0 holds on every reachable grab, and a centered grab (0 already
    // inside) is unaffected.
    {
        const auto vb = viewport_marker_bounds(app, audio);
        double vp_lb = static_cast<double>(vb.first)  - fwd_orig;
        double vp_ub = static_cast<double>(vb.second) - fwd_orig;
        if (vp_lb > 0.0) vp_lb = 0.0;
        if (vp_ub < 0.0) vp_ub = 0.0;
        if (vp_lb > d.delta_min) d.delta_min = vp_lb;
        if (vp_ub < d.delta_max) d.delta_max = vp_ub;
    }

    // Seed moveable_times from original_times (int64 frames widening into
    // the free fractional mid-gesture domain). apply_drag_motion writes the
    // displayed-map-anchored, wall-clamped proposal into moveable_times[0]
    // on every motion event (the formula at its header).
    d.moveable_times.assign(d.original_times.begin(), d.original_times.end());
    // Capture the pre-drag list state for undo. Commit pushes the
    // active-mode snapshot only when the drag produced a net position
    // change; a drag that returns to its origin is discarded.
    if (phase_reset) {
        d.pre_drag_phase_reset_snapshot = app.phaseresetmarkers.markers();
    } else {
        d.pre_drag_snapshot = app.warpmarkers.markers();
    }
    // NO PRE-GESTURE CAPTURES HERE (2026-07-29): a selection snapshot, a
    // grab-playhead sample or a pre-drag region would serve only a cancel,
    // and POINTER GESTURES HAVE NO CANCEL — the rule and its
    // reasoning are at the drag-modal gate (input_handler.cpp's on_key). The drag
    // still captures the pre-drag STORE above, but that is the undo payload
    // commit_drag pushes, not cancel machinery: undo is what takes a committed drag
    // back. Playhead-follows-marker stands as a live mechanic
    // (apply_drag_motion's follow and commit_drag's land, the ruling at DragState).
    app.drag = std::move(d);
    // NO SELECTION WRITE HERE (2026-08-15): the ARMING PRESS ran
    // run_marker_click_act, whose plain
    // arm single-selects the grabbed marker, so a write here would be the
    // SECOND mutation of one invariant. set_single_selection is not an
    // assertion: it clears and rebuilds the selection and runs the flag
    // cache's rebuild for the selected look's damage, so every drag start would do
    // that work twice, and two owners for one invariant is exactly the shape
    // that diverges when one of them is changed. THE CLICK ACT IS THE OWNER
    // AT ITS ONE SITE (the arming
    // press, 2026-08-17), so the drag machinery writes no selection
    // at all — which is also the honest arrangement, begin_drag,
    // apply_drag_motion and commit_drag READing no selection either.
    // WHY THE SUBJECT IS NAMED AT THE ARM: it must be named there rather
    // than behind an any_changed test, since a WALL-SATURATED drag (the clamped
    // delta pins the proposal — the marker at the EOF wall, or the viewport clamp
    // saturated) never changes a position, yet it is a real drag whose grabbed
    // marker must be selected and whose playhead commit_drag lands regardless of
    // net change. The press's click act satisfies that identically: it is
    // unconditional and runs ahead of the first apply. (Groups are never moved
    // either way, 2026-07-29.)
    return true;
}

// Apply a raw ACTIVE-domain frame delta (pointer-derived: the pointer's
// active-domain position minus the press anchor) to the dragged marker.
// The proposal anchors in the DISPLAYED target domain — dmap =
// displayed_or_live_target_map, the SAME map the DragOverlay flag painter
// walks (empty / identity in source view, where the formula degenerates to
// plain orig + delta):
//
//     proposed_src = map_target_to_source(
//                        map_source_to_target(orig_src, dmap) + delta, dmap)
//
// The painter then shows the flag at fwd(proposed_src) = fwd(orig) + delta —
// the original painted position plus exactly the pointer's travel — so the
// flag's CONTINUOUS position tracks the pointer 1:1 BY CONSTRUCTION, under
// any map, stale or fresh, at every song location (no live-map inverse, no
// slope-ratio slip when displayed != live or when the pointer's image and
// the marker sit in different segments). THE PAINTED PLACE IS 1:1 EXACTLY
// AT A WHOLE q IN SOURCE VIEW, away from the walls: an integer original and
// an integer pointer travel keep the proposal on whole frames, and the flag
// is painted at its frame's exact place (displayed_x_at), one px per device
// px of travel. AT A FRACTIONAL q AND IN TARGET VIEW what remains is THE
// WHOLE-FRAME ROUNDING RESIDUE of the painter's frame rounding
// (frame_to_paint_sample's source and target roundings), half a frame's
// worth of px in source view: q = 23.5, F = 4853, origin 0 paints the flag
// at x = 4853 / 23.5 = 206.5106, and 37 px of travel proposes 5722.5,
// painted from frame 5722 at x = 243.4894 — 36.9787 px of painted travel,
// 0.0213 px short of the pointer's 37 (2026-11-16). This is
// the one
// deliberate revision of the "gesture mechanics stay on the live map" rule:
// the drag's contract is
// pointer-lockstep with the painted flag, so its mechanics run on the
// DISPLAYED map (the paint basis); the commit's store write and the playhead's
// final placement remain live-map (post-commit) territory. The live consumer
// of the non-identity case is the PHASE reset drag in target view: a WARP
// marker drag authors in
// source view alone (horizontal placement of a warp marker is the source
// view's, the rule at horizontal_gesture_warps, app_state.h), where the
// displayed map is identity and both hops degenerate
// to orig + delta, while a phase reset drag authors in target view against a
// real (non-identity) displayed map — where a live-map inverse would slip at
// the slope ratio, and the displayed basis does not. Walls win as an
// active-domain clamp: the POINTER delta is clamped into the marker's own
// headroom [delta_min, delta_max] (begin_drag), so its image stops at its wall in
// either view, plus a plain absolute [0, eof_wall] source-frame backstop for
// fp-safety.
//
// Writes the proposed new time into app.drag.moveable_times[0] — the live
// marker store is NOT mutated. Paint reads moveable_times through the
// DragOverlay so the dragged marker paints at its proposed position while the
// display warp_frame_map is read from the memoized display cache (no per-drag
// copy exists — the cache is stable for the drag's lifetime, the ruling at
// DragState). The live store is updated in commit_drag.
//
// Symmetric across warp and phase reset: both columns write the same
// statement into the same vector. The plate's GEOMETRY stays valid
// throughout the drag — viewport / trim / dimensions / view-domain / the
// display warp_frame_map hash don't change.
//
// A MOTION'S DAMAGE IS WHAT IT MOVED (architect 2026-11-16, the beats: "I
// think we should build the most optimistic with regards to the scanner and
// the marker drag and anything that would follow"), AND THIS BODY DECLARES
// NONE OF ITS OWN: its two writers do. THE TOW (Viewport::tow_playhead_to)
// damages the playhead's old and new columns on the plate basis — the head
// in the ruler and the line on the canvas; THE FLAG
// CACHE'S REBUILD, run in this event (Viewport::refresh_flag_cache), damages
// what it changed (maybe_rebuild_flag_cache's tail, waveform_cache.cpp): the
// dragged flag where it stood and where it stands — and every neighbor's
// flag its move cuts or frees (the crowding, lay_flags, render.cpp), each
// at its own box — the playhead's line where its stem's tone changed, and
// in T+P the lead-in band's box before and after. Each on the basis its
// pixels are painted on: the flag at the exact place the pass laid it out,
// the playhead on the plate's column — never one derived from the other (the tow maps
// through the item map and the flags through the plate's, and the two can
// part in a deferred promote's window). NOTHING ELSE MOVES IN A MOTION: the
// plate and the ruler stand (the basis is frozen), no strike
// changes (the red sets read the committed store, re-evaluated at the
// commit), the trim is not written, and the keys that read the cursor are
// the KEYS section's, published at the tick. The arming
// press and the release keep their own whole-area damage (the click act's
// select and land; commit_drag).
void MarkerDragOps::apply_drag_motion(double raw_delta) {
    if (!app.drag.active) return;
    if (app.drag.moveable_times.empty() ||
        app.drag.original_times.empty()) return;   // degenerate drag (defensive)
    // The displayed (paint-basis) map: one lookup per motion event. Returns a
    // reference to an existing vector, never builds one.
    const std::vector<WarpFrameMapSegment>& dmap =
        displayed_or_live_target_map(app, audio);

    // Clamp the POINTER delta against the marker's own ACTIVE-domain wall headroom
    // (begin_drag), so its image stops at its wall in either view.
    const double eof_wall = static_cast<double>(audio.total_frames()) - 1.0;
    double clamped = raw_delta;
    if (clamped < app.drag.delta_min) clamped = app.drag.delta_min;
    if (clamped > app.drag.delta_max) clamped = app.drag.delta_max;

    // Full-precision frame doubles throughout: mid-gesture positions
    // are free — no grid, no snap — so the marker tracks the pointer
    // exactly. At commit the proposal is taken to its own nearest whole frame
    // (committed_frame_for_proposal), so the committed position is this value
    // to half a frame. Both hops are identity
    // on source view's empty map (proposed = orig + clamped there, bit-for-bit).
    const double orig = static_cast<double>(app.drag.original_times[0]);
    // Zero-EFFECTIVE-motion short-circuit on the CLAMPED delta, not the raw
    // pointer delta: the two-hop inv(fwd(orig) + clamped) is NOT IEEE-bitwise
    // orig at interior map points even when clamped == 0, so a motion whose
    // pointer delta is nonzero but CLAMPED TO ZERO — the load-bearing case is
    // an OUTWARD drag of a half-offscreen flag, whose contains-zero viewport
    // bound clamps it to 0 — would otherwise write sub-frame residue into
    // moveable_times, miss commit's bit-exact untouched branch, and could
    // commit a marker that had NO permitted motion a frame off its own (a
    // visually motionless, forbidden drag committing a move). Testing clamped == 0.0 returns orig
    // verbatim ALWAYS, so a drag whose EVERY event was zero-clamped keeps the
    // proposal at orig and the original stands. A drag that moved inward first
    // and then wandered back to a zero-clamped position repaints at the
    // restored original and still commits nothing — commit's whole-frame
    // net_changed gate sees the restored original. So
    // verbatim-on-return is right either way. It subsumes the raw_delta == 0 case
    // (the bounds contain 0, so clamp(0) == 0).
    const double proposed = (clamped == 0.0)
        ? orig
        : map_target_to_source(
              map_source_to_target(orig, dmap) + clamped, dmap);
    // ABSOLUTE source-domain wall backstop, [0, eof_wall] as plain doubles. With
    // the pointer delta already clamped in the active domain upstream this is
    // fp-safety only, so no proposal can rest outside the authored domain; it
    // should never engage beyond fp dust exactly at a wall (where
    // fwd(orig)+clamped == fwd(wall) round-trips to the wall within rounding).
    double new_t = proposed;
    if (new_t < 0.0)      new_t = 0.0;
    if (new_t > eof_wall) new_t = eof_wall;
    if (app.drag.moveable_times[0] == new_t) return;
    app.drag.moveable_times[0] = new_t;
    // NO SELECTION WORK HERE, and none anywhere in this file (2026-08-15):
    // the subject is named at the THRESHOLD CROSSING, by the CLICK ACT the
    // crossing runs before begin_drag, unconditionally. That placement is
    // load-bearing rather than convenient — a wall-saturated drag (the clamped
    // delta pins the proposal — the marker at the EOF wall) never reaches this
    // point, yet it is a real drag that commit lands the playhead for.
    // Playhead follows the marker, mid-motion: slide the resting cursor
    // playhead to the dragged marker's live proposed position. Target
    // view maps through displayed_or_live_target_map — the SAME basis the
    // DragOverlay paints the flag through, so the playhead tracks the flag in
    // lockstep (mid-motion is paint coherence; commit_drag's two-step placement
    // is the truth).
    // THE MAP INPUT IS THE ROUNDED PROPOSAL, which is what makes that lockstep
    // TRUE rather than merely intended (2026-08-01). The painters do not map the
    // free double: frame_to_paint_sample (render.cpp) rounds the source frame
    // FIRST and rounds the map's output second, and painted_column_of_source_-
    // frame_on_basis restates that shape for the gesture-commit helpers. Mapped
    // as a fraction directly, on a compressing segment the cursor
    // could land a target frame off the flag's own paint sample and paint one
    // column beside the stem it is supposed to be riding — measured at ~0.08% of
    // motion events over a swept zoom range. Rounding here first makes the two
    // one expression; it also matches the COMMIT below, which maps an integer
    // frame by construction, so the ride and its landing agree too.
    // Reachable through the PHASE-RESET column in either audio view (S+P,
    // 2026-10-12, where the map below is the identity and the drag
    // takes no lead-in offset) — a warp drag is source-home
    // because the THRESHOLD CROSSING takes T+W elsewhere (the dark lamp's
    // tempo drag, tempo_drag_posture, or the lit lamp's value drag,
    // value_drag_posture) and never begins this
    // one there; the gate lives there,
    // not at the arming press, which is unconditional.
    // A marker drag can never run under live playback — the ARMING PRESS's
    // click act stops playback (run_marker_plain_select) and the drag-modal
    // gate swallows every launch until the release — so the scanner is always
    // inactive here, and the writer below only ever writes the resting cursor.
    // THE TOW SCROLLS NOTHING (architect 2026-09-24): the writer is
    // Viewport::tow_playhead_to — the cursor write, the playhead's own
    // narrow damage (2026-11-16) and no keep-visible
    // edge-align — never move_playhead_to,
    // whose reseat scrolled the viewport to an offscreen cursor. The
    // motion-clamped proposal stays inside the visible strip EXCEPT on a grab
    // whose stem stood LEFT of the viewport (the clamp's widen-to-zero admits
    // it, begin_drag): until the proposal crosses the viewport start the
    // playhead rides offscreen with it, and the viewport holds, so the
    // displayed basis cannot move under the held hand and no synchronous
    // plate render runs inside the freeze (displayed_basis_frozen). The
    // release moves no camera either (architect 2026-12-29, commit_drag's
    // land): a proposal let go still off screen rests there, the playhead's
    // line with it. The tow takes the ACTIVE-domain
    // sample the lockstep above computed on the displayed map, which is why
    // it is not the marker land's source-frame seat (that maps through the
    // LIVE map, and a map job in flight at the press would put the cursor a
    // column off the flag it rides). THE MOVEMENT'S TWO CLEARS — the A/B
    // audition's end and the hold's — ran at the press, on the click act's
    // land_playhead_on_marker (only a plain press arms the drag), the hold's
    // only if that land moved the cursor: a press on the marker under the
    // playhead keeps it until the release, where commit_drag's seat
    // (Viewport::seat_playhead_on_drag_end) clears it at every call. Nothing
    // can re-arm either
    // under the drag-modal gate, so the translation's want of them changes
    // nothing; no predictor resync is owed with no play in flight.
    const bool source_domain = active_display_context(app, audio).domain ==
        GuiDisplayDomain::Source;
    int64_t sample;
    if (!source_domain) {
        sample = static_cast<int64_t>(std::nearbyint(
            map_source_to_target(std::nearbyint(new_t), dmap)));
    } else {
        sample = static_cast<int64_t>(std::nearbyint(new_t));
    }
    viewport.tow_playhead_to(sample);
    // THE FLAG CACHE REBUILT IN THE SAME EVENT (architect 2026-11-04, the
    // drag's stutter on his glass: the stem flickering dark / light over the
    // playhead's line): the cursor above rides the drag NOW, so the flag and
    // the stem record its line wears must be laid out from this same
    // proposal before any frame paints — else a frame served before the
    // tick's rebuild paints the cursor at the new frame beside a flag still
    // at the old column (paint_playheads' ONE-STATE RULE).
    // Fingerprint-guarded (the drag overlay's hash moved), no plate render;
    // the tick's own rebuild then finds nothing to do. ITS TAIL IS THIS
    // MOTION'S DAMAGE for the cue, the line's tone and the lead-in band (the head of this
    // body): no rect is declared here.
    viewport.refresh_flag_cache();
    // NO REGION WORK OWED HERE: the region is the trim, which a marker drag
    // never writes, and no group extent is tracked (architect 2026-07-29 —
    // groups are never moved; the doctrine is at the head of position_nudge.h).
}

// Commit the current drag. Caller ensures drag was active. Sets dirty
// only if the marker actually moved. Playhead rule (drag and nudge,
// the button and pointer counterparts, share it): the playhead follows the dragged
// marker UNCONDITIONALLY (architect 2026-07-23). The crossing's own click
// act already landed the playhead on it and the
// mid-motion follow slid it along, and this land runs regardless of net change (a
// wall-saturated drag never moved it), so the playhead lands with the marker here,
// matching the selection, and a later Space auditions FROM it. Every marker click
// is a land route; Tab and `c` additionally recenter / re-zoom. The lead-in
// workflow (parking the playhead upstream) is supplied by the audition
// scrub instead.
//
// THE DRAG MOVES NO VIEWPORT, ITS RELEASE INCLUDED (architect 2026-12-29:
// "The alternative would be to not centrate it at all because the marker is
// still reachable, it's grabbable, as evidenced by the fact that the user
// placed it there."; Viewport's ONE METHOD OF PAGING, A MARKER DRAG'S RELEASE
// MOVES NO CAMERA): a flag let go with its place still off screen rests there
// until a later act brings it in (which edits center it: ONE METHOD OF
// PAGING's ONE RULE IN BOTH AUDIO VIEWS, viewport.cpp). (The held
// column is a nudge's alone, under the hold posture —
// Viewport::hold_subject_column_after_nudge.)
//
// Write-back step: the live store was untouched throughout motion (the
// proposed position lived in app.drag.moveable_times and paint read
// it through the DragOverlay). On commit the proposal's own whole frame
// (committed_frame_for_proposal: the exact frame, no column asked) is
// assigned to the marker's time_frame before pushing the
// pre-drag snapshot onto the undo stack. Symmetric across warp and phase reset:
// identical statement shape on each side.
void MarkerDragOps::commit_drag() {
    if (!app.drag.active) return;
    const bool phase_reset = (app.drag.drag_mode == 'P');
    // ONE MARKER, AT ITS EXACT FRAME (architect 2026-11-15, the no-grid arc):
    // the proposal the motion arm painted is taken to its nearest whole
    // frame, so stored equals shown for the pointer-authored flag to half a
    // frame — the flag rests where the pen left it, at exact coverage. ONE
    // marker moves (architect 2026-07-29, HORIZONTAL MOVEMENT IS A FOCUS ACT;
    // the doctrine is at the head of position_nudge.h), bounded by the
    // integer walls. The proposal was anchored on the DISPLAYED map by
    // apply_drag_motion, the basis the overlay painted through, so
    // stored-equals-shown holds even inside a worker publish window where
    // displayed != live. The commit-time land below stays on the LIVE
    // map deliberately — post-commit placement truth, the Tab basis.

    // Slot 0 is the dragged marker (begin_drag seeds exactly one). The guard
    // covers a degenerate drag with no moveable marker.
    const bool slot_valid =
        !app.drag.dragging_markers.empty() &&
        !app.drag.moveable_times.empty() &&
        !app.drag.original_times.empty();

    // The commit: bit-exact untouched short-circuit (a wander returning exactly to
    // the press x keeps the original, dodging the two-hop's non-bitwise identity),
    // else the proposal's own whole frame through snap_authored_frame, the ONE
    // double-to-authored route, then the integer walls.
    // (committed_frame_for_proposal, above, is that conversion's one spelling.)
    int64_t committed = 0;
    int64_t original  = 0;
    if (slot_valid) {
        original  = app.drag.original_times[0];
        committed = committed_frame_for_proposal(
            audio, app.drag.moveable_times[0], original);
    }
    // Commit gates on NET CHANGE, not on whether motion occurred — the COMMITTED
    // frame against the pre-drag one, which is the only form of the question worth
    // asking. A drag that wanders and returns exactly to its
    // original position therefore commits nothing: pushing an undo entry there would
    // record a snapshot byte-equal to the live store, a no-op history entry that
    // both undo and redo restore invisibly. The compare runs on the WHOLE-FRAME
    // value: a wander of under half a frame commits nothing, and the store
    // keeps committed == original exactly when the marker returns to its frame.
    const bool net_changed = slot_valid && committed != original;
    // Identity hints for the post-restore selection, filled only on a real
    // (net_changed) drag. The undo diff matcher cannot recover the touched marker
    // when a drag lands the row FIELD-IDENTICAL at another marker's
    // position, so name it explicitly: touched_snapshot = its index in the PRE-DRAG
    // snapshot (the pre-reorder store index, valid in the snapshot a restore
    // produces), touched_live = its POST-reorder index in the committed (after)
    // store. Singleton scope by construction now — groups are never moved.
    std::vector<int> touched_snapshot;
    std::vector<int> touched_live;
    // THE DRAGGED CUE'S RE-KEY (render.h's FlagCornerMorphs): its key before
    // the write — the pre-drag store's frame and rank, the store unmoved in
    // order until the reorder below — and after it, so the pass this
    // commit's refresh runs reads the corners its flag was painted at under
    // the new key, and the drag's end morphs.
    CueKey rekey_from{};
    if (net_changed) {
        const int idx = app.drag.dragging_markers[0];
        rekey_from = CueKey{marker_lane_listing(app), original,
                            phase_reset
                                ? cue_rank_on_frame(
                                      app.phaseresetmarkers.markers(), idx)
                                : cue_rank_on_frame(app.warpmarkers.markers(),
                                                    idx)};
    }
    if (net_changed) {
        const int idx = app.drag.dragging_markers[0];
        if (phase_reset) {
            if (GuiPhaseResetMarker* m = app.phaseresetmarkers.marker_mut(idx))
                m->time_frame = committed;
        } else {
            if (GuiWarpMarker* m = app.warpmarkers.marker_mut(idx))
                m->time_frame = committed;
        }
        // Pre-reorder: the store was untouched in order during motion and the
        // write above changed only a time_frame value, so dragging_markers still
        // holds the pre-drag store index — the pre-drag snapshot's coordinates.
        touched_snapshot = app.drag.dragging_markers;
        // The drag may have carried the marker across a neighbor; restore
        // time order and remap the index-shaped state — the selection follows the
        // marker to its new slot. The drag state's own held index is
        // remapped too, though it is discarded by the wholesale reset
        // below (see app_state.cpp).
        if (phase_reset) {
            remap_marker_indices_after_reorder(
                app,
                reorder_markers_by_time(app.phaseresetmarkers.markers_mut()));
        } else {
            remap_marker_indices_after_reorder(
                app, reorder_markers_by_time(app.warpmarkers.markers_mut()));
        }
        // Post-remap: remap_marker_indices_after_reorder rewrote dragging_markers
        // in place to the reordered (after) store's index.
        touched_live = app.drag.dragging_markers;
        // THE CARRY ONLY WHERE THE KEY NAMES ONE MARKER BEFORE AND AFTER:
        // the old frame left empty and the new one the dragged marker's
        // alone, so no other cue's ordinal shifted and the new key's
        // ordinal is 0. Else the commit's pass seats (every flag lands).
        const auto on_frame = [&](int64_t frame) {
            std::size_t on = 0;
            const auto count = [&](const auto& v) {
                for (const auto& m : v)
                    if (m.time_frame == frame) ++on;
            };
            if (phase_reset) count(app.phaseresetmarkers.markers());
            else             count(app.warpmarkers.markers());
            return on;
        };
        if (on_frame(original) == 0 && on_frame(committed) == 1) {
            app.flag_corners.rekey      = true;
            app.flag_corners.rekey_from = rekey_from;
            app.flag_corners.rekey_to   =
                CueKey{marker_lane_listing(app), committed, 0};
        } else {
            app.flag_corners.seat_all();
        }
    }
    // Capture the marker's committed frame into a local BEFORE the
    // wholesale DragState reset below discards it. The land runs regardless of
    // net_changed: a wander-back drag must land the playhead exactly back on the
    // marker's original frame, erasing any mid-motion rounding drift from
    // apply_drag_motion's paint-basis moves.
    const bool land_playhead = slot_valid;
    const int64_t ridden_final_frame = !land_playhead ? 0
        : (net_changed ? committed : original);
    std::vector<GuiWarpMarker>    snap_w =
        std::move(app.drag.pre_drag_snapshot);
    std::vector<GuiPhaseResetMarker> snap_t =
        std::move(app.drag.pre_drag_phase_reset_snapshot);
    app.drag = DragState{};
    if (net_changed) {
        // The position-DRAG commit (both columns). A restore owes no stem bit:
        // the stem record is published by the flag cache's rebuild, keyed on
        // the store, the selection and the flags under the playhead, so the
        // restore's own damage carries it.
        if (phase_reset) {
            undo.push_undo_phase_reset(std::move(snap_t),
                                       std::move(touched_snapshot),
                                       std::move(touched_live));
        } else {
            undo.push_undo_warp(std::move(snap_w),
                                std::move(touched_snapshot),
                                std::move(touched_live));
        }
        undo.recompute_dirty();
        // The flag pack/elision walks visual x order (overlay-effective
        // during a drag, live store at rest) — repaint the top strip so
        // the committed layout, computed from the reordered live store,
        // replaces the overlay-driven one from the last motion.
        viewport.invalidate_top_strip();
    }
    viewport.invalidate_waveform_area();
    // Playhead-follows-marker, commit half (see the header comment): land the
    // playhead on the committed frame through the two-step placement basis. The
    // call runs AFTER the store write + reorder/remap, so
    // source_frame_to_active_domain reads the POST-commit map via the
    // generation-keyed display cache — the shared Tab placement basis
    // (post-commit truth). A warp marker drag authors in source view alone,
    // where that call is identity, so
    // the playhead lands on the committed frame directly; a phase reset drag
    // in T+P maps through the post-commit map (identity in S+P). THE SEAT IS
    // THE DRAG'S END'S OWN (Viewport::seat_playhead_on_drag_end): the
    // movement's two clears and the cursor, with no keep-visible scroll.
    if (land_playhead) {
        viewport.seat_playhead_on_drag_end(
            source_frame_to_active_domain(app, audio, ridden_final_frame));
    }
    // The dragged marker's STEM, the playhead's line where it rests on the
    // marker, moves at commit under the full-waveform invalidate_waveform_area
    // above: the drag shifts its frame, so the line repaints at the committed
    // column in the flag's tone or its own (the full-waveform damage covers
    // it, so nothing here keys on selection or the disabled bit).
    // NO REGION WORK OWED HERE: the region is the trim, which a marker drag
    // never writes, and no group extent is re-derived (architect 2026-07-29 —
    // groups are never moved; the doctrine is at the head of position_nudge.h).
    // No synchronous re-warp at commit: a marker drag cannot change the
    // displayed target plate. Warp marker drags author in SOURCE
    // view only (the THRESHOLD
    // CROSSING takes T+W into the lit lamp's value drag or the dark lamp's
    // tempo drag, each with its own tail, and never begins this one there, the
    // arming press itself being unconditional so a flag click in that view
    // still selects and lands, and the view cannot toggle mid-gesture since the
    // drag owns the one touch and no view key can arrive while it
    // is active), where the source waveform has no map-dependent plate; and a phase
    // reset drag never touches the warp map. So the only surviving MAP effect is
    // the view-independent target preview trigger below.
    //
    // THE RELEASE'S FLAG RULE (architect 2026-09-14).
    // With the drag state cleared above, the freeze is lifted.
    //   NO PLATE RENDERS: neither marker kind a drag can move (warp, phase
    //   reset) moves the waveform's gain curve or its fingerprint — the
    //   picture's gain is the curve derived from the source, gated by the
    //   magnification lamp alone — and the lamp is
    //   gesture-gated with a synchronous kick of its own, so the release has no
    //   gain change to publish.
    //   THE FLAGS ARE REFRESHED ON EVERY RELEASE: a drag-time rebuild keyed
    //   the flag bitmap to the drag overlay, and the reorder/remap and the
    //   DragState reset above change what it must show, so a vsync frame
    //   served before the tick would blit drag-era flags against the
    //   committed store. The release reaches the flag cache ALONE
    //   (Viewport::refresh_flag_cache — fingerprint-guarded, no plate render).
    viewport.refresh_flag_cache();
    if (net_changed) target_render.trigger();
}
