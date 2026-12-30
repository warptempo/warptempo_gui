#include "input_handler.h"

#include "gui_display_context.h"
#include "render.h"
#include "warp_frame_map_view.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

// Trim gestures (architect-ruled hardfail model; the full ruling sits at the
// TrimState store in app_state.h): begin and end are authored named roles, and
// THE WINDOW IS ALWAYS SET — no unset state, no lone bound (architect
// 2026-07-30). The FULL window [0, total-1] renders untrimmed and plays to
// the natural end, and Reset Trim
// (Shift+T, PRESETS' hold) is how the user gets back to it.
// Every gesture clamps each bound to its absolute walls — frame 0 to EOF-1,
// the same wall both marker columns hold. All authored positions (both
// marker columns and both trim bounds) share the inclusive [0, total-1]
// domain. Every wall
// check is a plain integer compare — literally the load guard's comparison.
// A BOUND SET BY A PEN PLACE IS THE FRAME THE CONVERSION FINDS THERE, THEN
// THE WALLS, NOTHING RAISING IT TO THE SOURCE'S END (architect 2026-11-19):
// in a mapped domain an end carried as far as it goes can rest a few frames
// short of total-1, a truthful sub-window, and Reset Trim is the direct road
// to the exact full window — the rule, its reason, its worked example and
// every road that writes total-1 at trim_bound_frame_at_x, the one owner.
//
// THE TRIM IS TARGET VIEW'S, WHOLE (architect 2026-12-03; the rule's one
// statement and its readers at trim_stands_in_view, app_state.h): in source
// view nothing reads it and nothing writes it — the sweep cannot arm there,
// the presets and Reset Trim are greyed — and the store keeps its pair for
// the return to target view.
//
// THE TRIM SHOWS AS ITS SCRIM AND ITS TWO FLAGS (architect 2026-12-03: "I
// do like the dim"; then, "trim needs a way that, with scissors lit, user can
// grab one endcap only and move it", "having both scrim and flags would be
// handy"): the scrim over the waveform (paint_trim_scrim) and a Begin and an
// End flag in the ruler's strip (render.h's THE TRIM'S TWO FLAGS), no bar and
// no handle on the waveform. ITS POINTER ROADS ARE TWO: the TRIM lamp's
// sweep, which writes both ends from one stroke, and A TRIM FLAG'S DRAG,
// which moves ONE END ALONE (AppState::trim_flag_selected's THE DRAG;
// run_trim_flag_press and its siblings, below).
//
// PARTNER WALLS ARE PER-ROUTE (architect 2026-08-02). What holds
// everywhere is the REST rule: crossed/equal can never rest, because every trim
// commit runs auto_clear_crossed_trim (below) and a pair landing on or across
// itself RESETS to the full window. What differs is how far a route may push
// before that tail sees it:
//   THE LOAD HAS NO CLAMP AT ALL — the crossed/equal reset is exactly what
//     catches a crossed pair.
//   THE TRIM PRESETS LIST'S APPLY HAS NO CLAMP EITHER (architect 2026-10-28): it
//     writes a stored pair whole, and its file's reader admits only a pair
//     inside the walls with begin < end strictly (trim_presets_file.h), so
//     the pair it writes is one a resting trim can hold.
//   THE SWEEP HAS NO PARTNER TO CLAMP AT — it writes BOTH bounds from one
//     anchor and one moving column, ordered — and needs none: it authors ANY
//     span its two ends describe, down to nothing at all, and a COINCIDENT
//     release falls into auto_clear_crossed_trim (the shared escape, below).
//     It has no minimum width (architect 2026-08-19; the reason at
//     write_trim_from_sweep).
//   A TRIM FLAG'S DRAG CLAMPS AT ITS PARTNER, ONE FRAME SHORT OF IT
//     (architect 2026-12-03, the planner's pick; apply_trim_flag_drag): it
//     moves one bound with the other standing, so begin < end strictly at
//     every motion — it never crosses or meets, and so never falls into the
//     crossed reset at its commit.
// NO TRIM WRITER MOVES THE PLAYHEAD (architect 2026-11-07:
// "Setting the trim should not move the playhead — I usually use scrub now,
// so moving playhead is just distracting") — the one authoritative statement
// of the rule; other sites state their own class and point here. The
// cursor stays where it stood in the music, inside the new
// window or outside it. THE MEMBERSHIP, the routes
// that write a trim bound, none of which writes the cursor:
//   * THE SWEEP (write_trim_from_sweep, below — the TRIM arm lamp's touch
//     drag, 2026-11-07): its begin arms and seats no playhead,
//     its motion writes the trim alone, its release commits through
//     commit_region_sweep;
//   * THE TRIM PRESETS LIST's APPLY (architect 2026-10-28,
//     GuiInputHandler::trim_presets_apply, input_key_dispatch.cpp): both
//     bounds from the preset at once, then the preset FRAMED
//     (run_span_framing_command, a camera move alone) and the list closed
//     (architect 2026-11-19);
//   * the CROSSED / COINCIDENT RESETS (auto_clear_crossed_trim), a write to
//     the full window;
//   * Shift+T, PRESETS' hold, the maximizer (handle_trim_clear_both), which
//     then shows the whole song, the framer a full trim's preset runs
//     (architect 2026-12-30).
// The first three run the shared commit tail (commit_trim_mutation); the
// maximizer is its one deliberate non-caller. Each route's EXISTING regime
// stands — the trim-mutation playback stop (a stop moves no cursor) — AND
// NO TRIM ROUTE TOUCHES THE SELECTION (architect 2026-12-17, the trim
// setters' deselect retired; input_handler.h's THE TRIM SETTERS AND THE
// SELECTION): a marker selected, the playhead on it, stays selected, and
// so does a selected trim flag.
// THE ONE ROAD THAT MOVES IT IS A TRIM FLAG'S OWN (architect 2026-12-03:
// the flags "would move the playhead on selection"; AppState::
// trim_flag_selected): its press lands the playhead on the flag's landing,
// its drag tows the playhead with the bound and commits through the same
// tail less the TRIM lamp's line (commit_trim_write), nothing moving at its
// lift (run_trim_flag_press,
// apply_trim_flag_drag, end_trim_flag_press, below). A write by every other
// road leaves the playhead where it stood, a selected trim flag's included.
//
// NO DOMAIN MOVES UNDER THE CURSOR EITHER, so nothing re-seats it: the live
// domain (live_total_frames, the clamp at clamp_playhead_to_live_domain) is
// the source in source view and the LIVE WARP MAP'S target total in target
// view, and the trim enters neither — the map's key is the markers, the
// scale and the audio (target_view_warp_frame_map_cached). The trim crops
// only the bound preview buffer (GuiPlayback::domain_begin / domain_end, the
// render's post crop), so a cursor left outside a new window in target view
// meets the launch's own refusal (playback_launch_playable: the PLAY key
// greys, the state a placement outside the window always reached), and in
// source view plays on to the song's end as ever (the window does not bound
// source playback, 2026-08-05). The maximizer is the recovery route, trim
// having no undo.
//
// EVERY TRIM ROUTE IS READ-ONLY-LEGAL (architect 2026-08-07). Read-only
// protects the AUTHORED MUSICAL CONTENT — the two marker stores and the engine
// settings — and trim is NOT AUTHORED CONTENT: it lives in ViewState beside
// the viewport and the zoom, it has no undo, and it never dirties the
// session. So Reset Trim (Shift+T)
// is on the read-only allowlist and the SWEEP carries no read-only refusal
// anywhere on its route. The
// full ruling is at read_only_key_blocked (input_key_dispatch.cpp), the model's
// one authoritative home.
//
// THE ZERO FLOOR (frame 0 — not a span rule) is subsumed by the walls but
// remains the reason a lower
// clamp exists at all: a negative position is unrepresentable in the authored
// frame form the .settings file persists (parse_authored_frame rejects
// negatives as malformed) — a format-representability floor, not a spacing
// or validity rule. Past-EOF bounds are unreachable: the gesture walls
// forbid authoring one, and the load boundary (file_loader)
// hard-fails a past-EOF bound in a hand-edited .settings as adversarial
// input (a .settings applies only to its own audio). validate_trim_frames
// (trimmer.h) still authors the trim-validity vocabulary, but it sees
// SUB-WINDOWS only (a full window never reaches plan_trim) and a refusal at
// render time still means "render untrimmed" (do_render's fallback), not a
// refused render.
//
// THE BOUNDS STAY OUTSIDE THE MARKERS' SELECTION (architect 2026-07-18;
// their flags 2026-12-03): a trim flag is selected as a flag of its own
// (AppState::trim_flag_selected), never a member of the markers' set, never a
// Tab stop, no Delete, no keyboard nudge — Home / End are their navigation,
// and Reset Trim, the sweep, the flags and the trim presets are trim's whole
// interface. The flow is DOWNWARD ONLY: a setter EMPTIES the markers'
// selection and nothing a trim route does ever selects a marker; the
// playhead is neither an input nor an output of a trim route but a trim
// flag's own (the rule above). Any further trim-vs-marker asymmetry needs
// architect approval.

namespace {

// THE TRIM FORMERS' ONE PLACE->BOUND LANDING, AND HOW EACH WALL IS REACHED
// (architect 2026-11-15: "B, yes, also the exact
// frame there" — the trim's edges land on the frame under the pen's real
// place). The two trim formers that land a bound at a place take its frame
// here: the sweep's two ends (sweep_trim_frame_at_x, the armed touch sweep)
// and a trim flag's drag (apply_trim_flag_drag, the flag's place less the
// grab's offset).
// `x` is the pen's real
// place on the strip, waveform-relative, held by the caller into the strip's
// closed extent [0, w]. The frame is authored_frame_at_x_on_basis over the
// displayed-or-live target map on the item viewport basis — the displayed
// frame under x (displayed_frame_at_x, warp_frame_map_view.h, the pen acts'
// one conversion), in target view through the displayed map at full
// precision, snap_authored_frame the one rounding — with the absolute walls
// [0, total-1] after, plain integer compares.
//
// A TRIM BOUND SET BY A PEN PLACE IS THE SOURCE FRAME THE CONVERSION FINDS
// UNDER THAT PLACE, THEN THE WALLS; NOTHING RAISES IT TO THE SOURCE'S END —
// THE RULE'S ONE STATEMENT (architect 2026-11-19: "The
// method for achieving a full song trim is the long press on the presets
// button. Anything else should not have a snap, and I'd rather have a
// truthful shortfall, meaning a truthful undercount, meaning a truthful trim
// that is just a few frames short of catching the EOF, than a snap"). A
// wall is reached only where the conversion itself answers past it.
//
// THE START: frame 0 stands at the strip's left edge wherever the view
// rests at the left wall (frame 0's image is exactly 0 in either view), and
// a pen at x = 0 answers it. THE END: at the right wall the strip's right
// edge stands at or past the DOMAIN's total by construction — the wall's
// lattice index k is the smallest with (k + w)·q >= total, the real span on
// the lattice's own index (max_viewport_start_grid, main.cpp), and at the
// whole-song zoom the start is 0, k = 0, with w·q >= total
// (fit_zoom_level's ceil), so the frame at x = w is (k + w)·q on the item
// basis (displayed_frame_at_x, origin 0 at both). IN SOURCE VIEW, and in a
// target view with no map, the displayed frame is the source frame, so a
// pen at or past the last frame's place, x >= (total − 1) / q − k less half
// a frame, answers a frame >= total-1 and the wall holds it on total-1 —
// the frame under the pen, and a sweep carried past the strip's right edge
// (held at x = w by its caller) rests its end there. IN A MAPPED DOMAIN the
// domain's total is the DISPLAYED total, the source end's ROUNDED image
// (live_total_frames), and the frame at x = w can stand short of the image
// of total-1, so its inverse — the bound — stops short of the end: a 4.00 x
// 2.00 speed-up of 1,843,203 source frames ends at target 230,400.375, its
// displayed total 230,400, and total-1 = 1,843,202 maps to 230,400.25; at
// Target FIT (w 2304, q = ceil(230,400 · 16 / 2304) / 16 = 100) the strip's
// right edge is 230,400 exactly, whose inverse is 1,843,200, so an end
// carried as far as it goes rests on 1,843,200, two frames short of
// total-1 — a truthful sub-window, rendered as one. The shortfall is under
// half the last section's ratio of source frames per displayed frame (the
// edge stands at most half a displayed frame left of the end's real
// image), none where that ratio is under 3, and none where the edge stands
// past the image of total-1 — the fit's ceil to a sixteenth decides it per
// piece and width: the same map on 1,801,603 frames (displayed total
// 225,200) fits at q = 97.75, its edge 225,216 past the image of total-1,
// so there the end rests on total-1. (In Source view at the whole-song zoom
// of the 1,843,203-frame piece q = 800.0625 and the edge is 1,843,344: the
// end rests on total-1.)
//
// THE ROADS THAT WRITE total-1, every one a wall or the full pair, none a
// raise: (a) RESET TRIM (PRESETS' hold), the direct road to the exact full
// window [0, total-1], writing it from any trim (handle_trim_clear_both);
// (b) THE CROSSED RESET, a commit whose end lands on or before its begin
// writing the same pair (auto_clear_crossed_trim); (c) A PEN PLACE whose
// conversion answers at or past the last frame — in Source view, or in a
// target view with no map, every end carried to the strip's right edge at
// the right wall; in a mapped domain only where the edge stands past the
// image of total-1 — the TRIM sweep's ends and a trim flag's drag, the wall
// holding it; (d) a trim
// preset whose pair holds it, writing the frame it carries. [0, total-1] is the integer pair
// every full-window compare (trim_is_full_window — Reset Trim's
// already-full guard, the render's sub-window test, the crossed reset's
// one-frame exception) reads as full; a trim a few frames short of it is
// not the full window and renders as the sub-window it is, with no
// tolerance anywhere. Degenerate geometry is the callers' to refuse first.
int64_t trim_bound_frame_at_x(const AppState& app, const GuiAudio& audio,
                              double x) {
    const int64_t wall = audio.total_frames() - 1;
    const ItemViewportBasis basis = item_viewport_basis(app, audio);
    const std::vector<WarpFrameMapSegment>& map =
        displayed_or_live_target_map(app, audio);
    int64_t frame = authored_frame_at_x_on_basis(
        app, audio, x, map, basis.vp_start_frame, basis.spp,
        basis.lattice_origin);
    if (frame < 0)    frame = 0;
    if (frame > wall) frame = wall;
    return frame;
}

} // namespace

// Reset the pair to the canonical FULL window for the loaded source — the
// field-level act shared verbatim by handle_trim_clear_both (the Shift+T
// maximizer) and the crossed-commit reset (auto_clear_crossed_trim) so the two
// can never drift. The seeding formula has ONE owner, full_trim_window
// (app_state.h), which is also what the load and the per-tab bands use. Fields
// only: no invalidation, no trigger — callers own their repaint tail.
void GuiInputHandler::reset_trim_to_full_window() {
    app.trim = full_trim_window(audio.total_frames());
}

// Architect ruling (2026-07-15, 2026-07-30):
// crossed/equal trim bounds cannot REST — committing one bound onto or across
// the other RESETS BOTH bounds to the song edges, the trim sibling of the
// marker normalizations (ambiguous states resolve instead of resting or
// refusing). In target view the scrim visibly SLIDES OFF TO THE SONG'S
// WALLS (paint_trim_scrim; AppState::trim_scrim),
// and that is the whole signal: no card (architect 2026-08-31), the full
// window having zero impact on the render. The check is the exact integer
// compare end_frame <= begin_frame, run only at COMMIT — nothing pops
// mid-gesture.
//
// THE `<=` HALF CARRIES THE COINCIDENT SWEEP (architect 2026-08-19, the
// sweep having no minimum width): the SWEEP can author any span its two ends
// describe, including a coincident pair, and its release runs this same tail
// through commit_trim_mutation — so a stroke that ends where it began resets
// to the whole song. ONE OWNER, this compare, for every former.
// Every trim commit site — the SWEEP's release and the trim presets list's
// apply (whose preset pair is never crossed) — calls this
// after its mutation and before its invalidations, so the repaint shows the
// reset state. (The per-route inventory is at the head of this file.)
//
// THE ONE-FRAME EXCEPTION: on a one-frame source (load-legal) the canonical
// full pair is [0, 0], which trips the end <= begin compare. Recognizing the
// full window FIRST makes the reset a no-op there instead of an every-commit
// self-reset loop — the same precedence the render orchestrators use.
void GuiInputHandler::auto_clear_crossed_trim() {
    if (trim_is_full_window(app.trim, audio.total_frames())) return;
    if (app.trim.end_frame <= app.trim.begin_frame) {
        reset_trim_to_full_window();
        // AND THE RESET SAYS NOTHING (architect 2026-08-31: no card). The
        // reset is a SUCCESS whose result is on screen in target view: the
        // scrim slides off to the walls — and the trim is
        // scratch viewport, render-modifying but benign, a full window having
        // zero impact on the output. So there is nothing to warn about and
        // nothing the screen fails to show.
    }
}

// The shared trim commit tail — contract, the callers and the one
// deliberate non-caller at the declaration (input_handler.h).
void GuiInputHandler::commit_trim_write() {
    auto_clear_crossed_trim();
    viewport.invalidate_waveform_area();
    target_render.trigger();
    // NO PLAYHEAD WRITE (architect 2026-11-07): the cursor stays
    // where it stood in the music, the rule at this file's head.
}

void GuiInputHandler::commit_trim_mutation() {
    commit_trim_write();
    // A TRIM WRITE PUTS THE TRIM ARM LAMP OUT (architect 2026-11-17:
    // a trim written by other means than the sweep the lamp armed — a trim
    // preset's apply — ends the posture as the sweep
    // does; AppState::trim_armed), TRIM alone, through its setter. The
    // sweep's own release reaches here having put it out
    // already (commit_region_sweep's own rule: the sweep consumed the arm),
    // so this is a no-op there. A TRIM FLAG'S DRAG LEAVES THE LAMP AS IT
    // STANDS (architect 2026-12-03, planner's ruling: the lamp arms the
    // waveform's sweep and plays no part in a flag's press or drag), so its
    // end runs commit_trim_write alone (end_trim_flag_press): the one
    // difference between the two tails.
    if (app.trim_armed) set_trim_armed(false);
}

// SHIFT+T IS THE MAXIMIZER, PRESETS' HOLD (architect 2026-07-30 for the act,
// 2026-11-08 for the seat): it writes the
// FULL window [0, total-1] as a real pair AND SHOWS THE WHOLE SONG (architect
// 2026-12-30, as a full trim's preset apply does; the writing arm's last
// line). The caller is
// handle_trim_maximize. Trim is gesture-owned and excluded
// from undo/redo history.
//
// THE ALREADY-FULL IDENTITY GUARD: a
// Reset Trim over an already-maximized window repaints nothing, frames
// nothing and
// triggers nothing, and the body's own stop sits inside the guard. (Its key's
// hold has stopped a live play at its door either way: the stop rule at
// GuiPlaybackLifecycle::stop_playback_if_playing's declaration.)
// IT IS SILENT (architect 2026-08-31: no card): a benign one-dimensional
// refusal already at
// its state says nothing — in target view no scrim stands, so one glance
// answers what the maximizer would have done. (Its one road is the PRESETS
// key's long press, Shift+T.)
void GuiInputHandler::handle_trim_clear_both() {
    if (trim_is_full_window(app.trim, audio.total_frames())) {
        // Nothing to recover, nothing to say (the rule above).
    } else {
        // A TRIM MUTATION STOPS A LIVE AUDITION, IN BOTH VIEWS — the stop
        // rule at stop_playback_if_playing's declaration (playback_lifecycle.h),
        // its trim writers' own stop. Inside the identity guard, past the
        // body's one refusal; behind the key's door it finds nothing playing.
        // Reset Trim is a trim writer by the same 2026-07-30 ruling that made
        // it the maximizer.
        playback_lifecycle.stop_playback_if_playing();
        reset_trim_to_full_window();
        viewport.invalidate_waveform_area();
        target_render.trigger();
        // THE RESET IS A TRIM WRITE, so it puts the TRIM arm lamp out as the
        // shared tail does (architect 2026-11-17; commit_trim_mutation)
        // — on this writing arm alone: an already-full reset writes nothing.
        if (app.trim_armed) set_trim_armed(false);
        // AND THE PLAYHEAD STAYS WHERE IT IS (architect 2026-11-07: no trim
        // write moves it, the rule at this file's head), and the selection
        // with it (no trim route touches it, architect 2026-12-17).
        // THE RESET SHOWS THE WHOLE SONG (architect 2026-12-30, of this
        // setter moving no camera where a preset's apply frames the trim it
        // wrote: "Reset, trim. No, let's cure the asymmetry."): the span
        // framer a full trim's preset runs (run_span_framing_command, whose
        // span for a full window is the whole song, no margin), a camera
        // act alone, idempotent where the whole song already shows. Its
        // subject is the trim's two flags, which the reset has thrown to
        // the song's two ends. On this writing arm alone, the guard's own:
        // an already-full reset writes nothing and frames nothing. On the
        // main page, so the camera flies (canvas_scroll.h's WHICH MOVES).
        run_span_framing_command();
    }
}

// THE SWEEP'S TRIM WRITE — one anchor, one moving column, and the trim written
// straight from the pair (architect 2026-08-18, the region IS the trim). Its
// one entry is the TRIM arm lamp's touch sweep on the waveform (architect
// 2026-11-07), which writes here per motion event, so a stroke
// sets the trim
// in one gesture, the canvas's sweep highlight being its live picture (the
// highlight on the trim's span, architect 2026-11-12,
// sweep_highlight_columns, raised by the first accepted write here); in
// target view the scrim holds the press's trim until the lift and then
// slides to the new ends (AppState::trim_scrim). THE WRITE'S REPAINT IS ITS
// CALLER'S (apply_region_drag_motion, input_pointer.cpp): the waveform's
// area, which holds every cell the highlight's edges moved across. The maximizer is the
// recovery route, trim having no undo.
//
// It is the SETTER's regime whole, taken at the FIRST ACCEPTED bound change:
// the trim-mutation playback stop
// fires here, once, past the refusals, and the selection is left alone
// (architect 2026-12-17; input_handler.h's THE TRIM SETTERS AND THE
// SELECTION); the shared
// commit tail belongs to the RELEASE (commit_region_sweep, input_pointer.cpp).
// THE PLAYHEAD IS NEVER WRITTEN (the rule at this file's head, 2026-11-07).
//
// NO DOMAIN HOP IN HERE: both endpoints arrive as whole SOURCE frames already
// inside the song walls, from the sweep's one place->trim route
// (sweep_trim_frame_at_x, below this function), so this function orders
// and writes and maps nothing. Equality is the only collapse a stroke's two ends can
// produce, and an equal pair is a legal thing to write here: the release's
// commit tail turns it into the whole song (below).
//
// Returns whether a bound was actually written, which is the caller's commit
// gate: a refused write leaves the release owing no tail at all.
//
// THE SWEEP AUTHORS ANY SPAN, and its degenerate cases have no backstop of
// their own (architect 2026-08-19: NO MINIMUM WIDTH — an enforced minimum is
// distracting in the hand, and too short a span to be worth the machinery
// that would hold it). A floor here is exactly the rare-fault backstop the
// product removes rather than patches.
//
// SO A DEGENERATE SPAN IS LEGAL, and there are two of them, answered in two
// different places:
//   * A COINCIDENT PAIR (begin == end) is answered by the SHARED ESCAPE: the
//     release runs the shared commit tail, whose auto_clear_crossed_trim
//     resets the pair to the WHOLE SONG on the `end <= begin` compare. One
//     owner for every former; no arm here, and none is wanted.
//   * A TINY BUT NON-EMPTY PAIR simply rests and renders. It is the RENDER
//     boundary that owns whether such a window is honorable — validate_trim_frames
//     (trimmer.h) refuses only a pair whose TARGET span rounds below one output
//     sample, and a refusal there means "render untrimmed" (the orchestrators'
//     fallback), never a failed render. That is the honest backstop: the stage
//     that actually knows the geometry decides, at the moment it has the map,
//     instead of a gesture-time constant guessing on its behalf.
//
// (Any span rule proposed here must be one number in both views — a duration
// paints a variable width in target view, where the resolved tempo-scale
// product stretches the same source window — or it is two rules wearing one
// name.)

bool GuiInputHandler::write_trim_from_sweep(int64_t anchor_source,
                                            int64_t moving_source) {
    if (audio.total_frames() <= 0 || audio.sample_rate() <= 0) return false;

    // ORDER IS THE WHOLE OF THIS FUNCTION'S GEOMETRY (the
    // walls are the producer's, applied before the ends arrive): the pair is
    // ordered and written as the two ends describe it, with no width rule of
    // any kind between them (the head of this function says why). A coincident pair is written like any other and the RELEASE
    // turns it into the whole song through the shared escape.
    const int64_t begin = std::min(anchor_source, moving_source);
    const int64_t end   = std::max(anchor_source, moving_source);
    if (app.trim.begin_frame == begin && app.trim.end_frame == end)
        return false;   // same pair: nothing to write, nothing to repaint

    // A TRIM MUTATION STOPS A LIVE AUDITION, IN BOTH VIEWS (the stop
    // rule at stop_playback_if_playing's declaration, playback_lifecycle.h) —
    // past the refusals and immediately ahead of the first write, and
    // idempotent across the gesture's later events.
    playback_lifecycle.stop_playback_if_playing();
    app.trim.begin_frame = begin;
    app.trim.end_frame   = end;
    // THE SELECTION STANDS (architect 2026-12-17: the trim setters leave
    // every selection alone, input_handler.h's THE TRIM SETTERS AND THE
    // SELECTION). THE PLAYHEAD DOES NOT MOVE (the rule at this file's head) and nothing
    // commits mid-gesture: the repaint — the waveform's area — is the
    // caller's, on this function's true answer (the head of this body), and
    // the release runs the shared commit tail.
    return true;
}

// THE SWEEP'S ONE PLACE->TRIM ROUTE — the authored value a sweep's place
// yields, and the only producer of write_trim_from_sweep's two arguments (the
// arm's anchor, arm_region_drag_at; the motion path's moving end,
// apply_region_drag_motion). A SWEEP PLACE YIELDS ONE VALUE (architect
// 2026-11-07: the sweep seats and carries no playhead, the rule
// at this file's head), this whole SOURCE frame for the TRIM: THE FRAME
// UNDER THE PEN'S REAL PLACE (architect 2026-11-15, the no-grid rule) through
// the family's one landing, trim_bound_frame_at_x (this file's anonymous
// namespace: the displayed frame under the place, the target view through
// the displayed map at full precision, snap_authored_frame the one
// double->authored conversion, the song walls AFTER in source space). `x` is
// waveform-relative, held by the caller into the
// strip's closed extent [0, w]. IT CONVERTS ON THE PAINTED VIEWPORT
// (architect 2026-09-24, strictly as painted): the ITEM viewport basis — the
// viewport the scrim and the lane are painted on, the displayed map's
// twin — so a worker job in flight at the press does not move the picture
// the sweep lands on ahead of the pixels (cold, the basis is the live
// viewport by its own contract).
// Returns 0 on degenerate geometry (unloaded audio, no strip width), which no
// caller reaches: every arm refuses unloaded audio and the gutter, and the
// motion path returns on an empty strip.
int64_t GuiInputHandler::sweep_trim_frame_at_x(double x) const {
    if (audio.total_frames() <= 0) return 0;
    return trim_bound_frame_at_x(app, audio, x);
}

// -- THE TRIM FLAGS' PRESS AND DRAG (the behavior's one statement at
//    AppState::trim_flag_selected; the contracts at the declarations,
//    input_handler.h; architect 2026-12-03) --------------------------------

// THE PRESS, a marker click's shape (run_marker_plain_select): the stop, the
// selection, the land — and the hold and the arm for the drag. Its two
// callers, on_button_press and the history view's handle_history_mode_press,
// answer it AHEAD of the barrel's and ADD SEL's toggle forks, so neither
// turns it into a membership toggle: a trim flag never joins a set.
// Read-only does not refuse it: a select is navigation, and the drag writes
// the trim, which read-only never reaches (this file's head).
//
// IN THE HISTORY VIEW (architect 2026-12-04: the flags stand there, "stay,
// tap only"): the same stop, selection, land and pressed look, the
// selection forking where the main page's clears the markers' — the VIEW'S
// OWN focus and selection go (clear_history_mode_focus, its diff flags
// being the view's selection as the markers are the page's) and the live
// markers' selection, standing under the view, is untouched, the view
// writing none of it (run_waveform_lane_playhead_step's rule) — and NO
// DRAG: nothing is armed, as a press on one of the view's own diff flags
// arms nothing, so a pen that travels past the slop moves nothing, writes
// no trim and tows no playhead, the flag held pressed (never dragged) until
// the lift lets it go (settle_held_flag).
void GuiInputHandler::run_trim_flag_press(GuiTrimFlag flag,
                                          const GuiPointerPlace& at) {
    if (flag == GuiTrimFlag::None) return;
    const TrimFlagPlaces places = trim_flag_places(app, audio);
    if (!places.valid) return;
    playback_lifecycle.stop_playback_if_playing();
    if (app.history_mode.active) {
        // THE VIEW'S PAIR GOES, the view's discrete-command damage and its
        // selected look in this event (paint_playheads' ONE-STATE RULE),
        // before the land, as the view's own click clears it
        // (focus_history_diff_flag); then the flag's selection alone.
        if (clear_history_mode_focus(app.history_mode)) {
            viewport.invalidate_all();
            viewport.refresh_flag_cache();
        }
        app.trim_flag_selected = flag;
    } else {
        // THE FLAG ALONE (Selection::select_trim_flag, the skips' select
        // too).
        selection.select_trim_flag(flag);
    }
    // THE LAND, the movement owner's domain form: the flag's landing
    // (trim_flag_landing_frame: on the main page the frame Go to Start or
    // Go to End lands on at this end), no camera write.
    land_playhead_on_domain_frame(app, audio, viewport,
                                  trim_flag_landing_frame(app, audio, flag));
    // THE FLAG SHOWS PRESSED from here (AppState::FaceFades' THE HELD FLAG),
    // DRAGGED once its drag begins (settle_held_flag).
    app.face_fades.held =
        AppState::FaceFades::Face::marker(trim_flag_key(flag));
    app.face_fades.held_look = FlagHold::Pressed;
    // NO DRAG IN THE VIEW (the head of this body): no press is armed.
    if (app.history_mode.active) return;
    // THE ARM: the grab's offset from the flag's place, and the bound's own
    // x at the press, waveform-relative — End's one displayed frame right of
    // its place, the flag standing on the trim's last frame and the bound
    // being the frame after it (trim_flag_places; end_bound_dx below).
    const GuiRect area = waveform_area(app);
    const double place =
        flag == GuiTrimFlag::End ? places.end : places.begin;
    AppState::TrimFlagPress p;
    p.active  = true;
    p.which   = flag;
    p.press_x = at.rx;
    p.press_y = at.ry;
    p.grab_dx = at.rx - place;
    p.place_x = place - static_cast<double>(area.x) +
                (flag == GuiTrimFlag::End ? end_bound_dx() : 0.0);
    app.trim_flag_press = p;
}

// END'S BOUND FROM ITS PLACE (trim_flag_places): End stands on its landing
// frame, the displayed frame before its bound's image, so the bound's x is
// one displayed frame right of the flag's place — 1 / spp px on the item
// basis the places are taken on. 0 where there is no basis.
double GuiInputHandler::end_bound_dx() const {
    const ItemViewportBasis basis = item_viewport_basis(app, audio);
    return basis.spp > 0.0 ? 1.0 / basis.spp : 0.0;
}

// ONE MOTION OF THE DRAG (AppState::trim_flag_selected's THE DRAG): the pen's
// real place less the grab's offset is the flag's place, its bound's x the
// same, End's one displayed frame right of it (end_bound_dx), so a
// motionless pen keeps the bound and the flag stays under the pen with no
// jump; that x HELD TO THE CANVAS'S COLUMNS [0, w] WIDENED TO
// THE BOUND'S x AT THE PRESS (the marker drag's viewport clamp, begin_drag,
// marker_drag.cpp: a flag grabbed past an edge may rest or move inward, never
// further out); the frame under it (trim_bound_frame_at_x, this file's one
// place->bound landing, the walls after); THE PARTNER WALL ONE FRAME SHORT
// OF THE OTHER BOUND (the head's PARTNER WALLS ARE PER-ROUTE). A changed
// bound is written to the store at once — the waveform's area damaged for
// the scrim, whose edge of that bound lands at once under this drag
// (AppState::trim_scrim), and the lane's flags by their comparator — and
// THE PLAYHEAD TOWED to its landing (Viewport::tow_playhead_to: no camera,
// its own narrow damage), as a marker's drag tows it. The press stopped the
// play and nothing restarts it under the held contact.
void GuiInputHandler::apply_trim_flag_drag(const GuiPointerPlace& at) {
    AppState::TrimFlagPress& p = app.trim_flag_press;
    if (!p.active || audio.total_frames() <= 0) return;
    const GuiRect area = waveform_area(app);
    if (area.w <= 0) return;
    const bool end = p.which == GuiTrimFlag::End;
    double x = at.rx - p.grab_dx - static_cast<double>(area.x) +
               (end ? end_bound_dx() : 0.0);
    x = std::clamp(x, std::min(0.0, p.place_x),
                   std::max(static_cast<double>(area.w), p.place_x));
    int64_t frame = trim_bound_frame_at_x(app, audio, x);
    // A ONE-FRAME SOURCE (load-legal; its full pair [0, 0]) leaves no frame
    // between the walls and the partner: nothing to write.
    if (app.trim.end_frame - app.trim.begin_frame < 1) return;
    if (end) {
        frame = std::max(frame, app.trim.begin_frame + 1);
        if (frame == app.trim.end_frame) return;
        app.trim.end_frame = frame;
    } else {
        frame = std::min(frame, app.trim.end_frame - 1);
        if (frame == app.trim.begin_frame) return;
        app.trim.begin_frame = frame;
    }
    p.wrote = true;
    viewport.invalidate_waveform_area();
    viewport.tow_playhead_to(trim_flag_landing_frame(app, audio, p.which));
}

// THE PRESS'S END (the declaration): disarmed; a drag that wrote runs the
// trim commits' tail less the lamp (commit_trim_write: the crossed reset
// never meeting a pair the partner wall kept apart, the repaint, the
// render's trigger; a lit TRIM lamp stays lit, commit_trim_mutation's lamp
// line saying why) — and moves nothing at the lift:
// the store, the scrim's edge and the playhead stand where the last motion
// left them. An unmoved press owes nothing more (its select and land acted
// at the press, and a trim flag seeds no double tap).
void GuiInputHandler::end_trim_flag_press() {
    if (!app.trim_flag_press.active) return;
    const bool wrote = app.trim_flag_press.wrote;
    app.trim_flag_press = AppState::TrimFlagPress{};
    if (wrote) commit_trim_write();
}

// Shift+T MAXIMIZES the trim to the full window — RESET TRIM (architect
// 2026-07-25, 2026-07-30: the full window [0, total-1] renders untrimmed and
// plays to the natural end, no scrim standing in target view).
// One-shot, history-less like every trim mutation. No read-only check of its own
// (this file's header block: read-only does not reach trim at all, and the
// key is on the allowlist).
// Delegates WHOLE to handle_trim_clear_both — whose already-full identity guard
// makes a second Reset Trim a silent no-op (the ruling at that function) and whose
// tail owns the repaint
// (the waveform's), the target_render trigger and the camera that shows the
// whole song (architect 2026-12-30). IT TOUCHES NO REGION AND
// NO SELECTION: it is a trim MAXIMIZER, not a SETTER, no trim route touches
// the selection (architect 2026-12-17), and no trim-window highlight stands
// to re-sync (architect 2026-07-30). In target view the scrim slides off to the walls
// from the next frame (AppState::trim_scrim).
void GuiInputHandler::handle_trim_maximize() {
    // NOT IN SOURCE VIEW, silently (the trim is target view's, whole:
    // trim_stands_in_view, app_state.h, architect 2026-12-03): PRESETS' hold
    // shown live in target view can arrive after the switch to source view
    // and before the next publication (ui_snapshot_key_published_live: the
    // act answers for itself).
    if (!trim_stands_in_view(app)) return;
    handle_trim_clear_both();
}
