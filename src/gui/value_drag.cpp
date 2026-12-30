#include "value_drag.h"

#include "audio.h"
#include "canvas_scroll.h"
#include "phaseresetmarkers.h"
#include "target_render.h"
#include "warp_frame_map_view.h"
#include "warpmarkers.h"
#include "warpmarkers_ops.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace {

// The bound this drag started from, in the cell's own domain — cents on the
// warp column, hops on the phase one — with a BLANK bracket reading 0 in both
// cells, which is the arrows' own convention (iter_bound_step_landing and its
// phase twin both start a step from blank at 0). ONE spelling for the begin's
// seed and the motion's per-event current value, so the two can never disagree
// about what "the bound right now" is.
int64_t warp_bound_now(const GuiWarpMarker& m, MarkerCell cell) {
    return cell == MarkerCell::Upper ? m.iter_end_cents.value_or(0)
                                     : m.iter_start_cents.value_or(0);
}

int64_t phase_bound_now(const GuiPhaseResetMarker& m, MarkerCell cell) {
    return cell == MarkerCell::Upper ? m.iter_end_hops.value_or(0)
                                     : m.iter_start_hops.value_or(0);
}

// THE VALUE DRAG'S ONE ROUNDING (architect 2026-12-25: one count for every
// arm of the value drag; the rule at ValueDragOps::apply_motion): the whole
// number NEAREST a real one, A TIE GOING TO THE LOWER — the floor, and one
// more only where the fraction is over a half. The tempo arm rounds the
// hand's real cents by it, the bound arms the hand's real steps.
int64_t nearest_whole_tie_low(double x) {
    const double x_floor = std::floor(x);
    return static_cast<int64_t>(x_floor) + ((x - x_floor) <= 0.5 ? 0 : 1);
}

}  // namespace

bool ValueDragOps::begin(int marker, MarkerCell cell, double origin_y) {
    // THE TARGET RULE, asked of its one owner and asked HERE rather than at the
    // caller, so no caller can answer it differently
    // (value_drag_target, app_state.h). A refusal is SILENT and writes nothing:
    // a pointer gesture's non-event is its own answer, and where the lamp makes
    // this the flag's plain drag (value_drag_posture) a flag that cannot be
    // dragged simply does not drag — and the lamp stays lit, nothing having
    // begun (only commit spends it).
    if (!value_drag_target(app, marker, cell)) return false;

    // `column` is W or P, the column axis's two letters, so the `== 'P'` forks
    // below and in the motion body are exhaustive.
    const char column = app.active_markers_view;
    ValueDragState st;
    st.active  = true;
    st.marker  = marker;
    st.column  = column;
    st.cell    = cell;
    st.origin_y = origin_y;

    if (cell == MarkerCell::Payload) {
        // THE TEMPO ARM, SEEDED BY THE STEP'S OWN BODY (warp_tempo_step_start,
        // warpmarkers_ops.h): an OWNER answers its authored cents and scale, a
        // PASS the EFFECTIVE base and scale it resolves to, and the motion arm
        // freezes a pass to owning at the stepped value exactly as the arrow
        // step does (architect 2026-09-10, "the pass inherits whatever it was
        // and then applies on up and down"). The seed is
        // one body for the two hands, which is what keeps the pointer and the
        // keyboard from resolving the same pass differently.
        const std::vector<GuiWarpMarker>& mv = app.warpmarkers.markers();
        if (marker >= static_cast<int>(mv.size())) return false;
        // THE SLICE IS THIS GESTURE'S ONE RESOLVE, taken at the begin and
        // never per motion: the walk answers the value the press found, and
        // that anchor is fixed for the drag's life by the same rule that makes
        // the target absolute against the origin.
        const WarpTempoStart start = warp_tempo_step_start(
            mv[static_cast<size_t>(marker)], slice_to_warp_markers(mv), marker,
            audio.sample_rate(), audio.total_frames());
        st.start_value = start.cents;
        st.start_scale = start.scale;
        st.last_cents  = start.cents;
        // THE WALLS, ASKED OF THE STEP'S MOVE OWNER and spelled nowhere else
        // (warp_tempo_step_move, app_state.h; the tempo drag's begin asks
        // its governor's the same way): where a step of the whole bracket's
        // width, down and up, lands this marker — the bracket's ends, or
        // nearer where a deviation chain's last term walls first. The
        // hand's real value is held to them (apply_motion).
        const GuiWarpMarker& m = mv[static_cast<size_t>(marker)];
        const int64_t span = kTempoMaxCents - kTempoMinCents;
        st.min_cents =
            warp_tempo_step_move(start.cents, m.tempo_deviation_cents, -span)
                .cents;
        st.max_cents =
            warp_tempo_step_move(start.cents, m.tempo_deviation_cents, span)
                .cents;
        // IN TARGET VIEW THE ARM RIDES THE PICTURE (the head's THE TEMPO ARM
        // IN TARGET VIEW; ValueDragState::rides): the live map's own
        // resolved list, as the tempo drag's begin takes it, and the slots
        // in it that carry THIS marker's tempo — its own, then each pass's
        // that inherits it (tempo_carrier_slots, warp_frame_map_view.h, the
        // two drags' one walk; a pressed pass's slot already holds the
        // effective pair its first write freezes it at). A MARKER WHOSE
        // TEMPO MOVES NO PICTURE HAS NO CARRIERS and nothing is mixed for
        // it, the label ticking as ever: a disabled marker is out of the
        // render, and a coincident member renders 1.00 whatever it holds
        // (the slot on its frame is its run's 1.00 owner, never its own);
        // so does a live map that did not build.
        if (app.active_audio_view == 'T') {
            st.rides = true;
            const int  sr    = audio.sample_rate();
            const long total = static_cast<long>(audio.total_frames());
            const TargetWarpFrameMapCache& live =
                target_view_warp_frame_map_cached(app, sr, total);
            if (sr > 0 && total > 0 && !live.warp_frame_map.empty() &&
                !live.resolved.empty() && !effective_disabled(mv, marker) &&
                !warp_red_flag_set_cached(app, sr, total)
                     .collapsed.count(marker)) {
                st.resolved = live.resolved;
                st.carriers =
                    tempo_carrier_slots(app, st.resolved, marker, sr, total);
            }
        }
        // THE UNDO PAYLOAD, captured at the BEGIN because that is where the
        // pre-gesture store still stands: the crossing runs before the first
        // motion writes anything, and nothing can mutate the store between the
        // press and here (the gesture owns the one touch, so no key arrives,
        // and the car's commands refuse mid-gesture on kKeysDuringDrag's card,
        // input_handler.cpp).
        // The commit pushes it iff the value actually moved.
        st.pre_drag_snapshot = mv;
    } else if (column == 'P') {
        const std::vector<GuiPhaseResetMarker>& pv =
            app.phaseresetmarkers.markers();
        if (marker >= static_cast<int>(pv.size())) return false;
        st.start_value = phase_bound_now(pv[static_cast<size_t>(marker)], cell);
        // NO SNAPSHOT ON EITHER BOUND ARM, and it is not an omission: a
        // bracket is outside the undo domain whole (architect 2026-09-10 —
        // every push strips both bounds, and the lock refuses everything that
        // would push while the lamp stands), so there is nothing for a bound
        // drag to record and nothing for a Ctrl+Z to take back.
    } else {
        const std::vector<GuiWarpMarker>& mv = app.warpmarkers.markers();
        if (marker >= static_cast<int>(mv.size())) return false;
        st.start_value = warp_bound_now(mv[static_cast<size_t>(marker)], cell);
    }

    app.value_drag = std::move(st);
    return true;
}

// THE TEMPO ARM'S MOTION (apply_motion's Payload arm; the count's rule and
// the picture's are at that body and at the head of value_drag.h). `steps`
// is the hand's real travel in steps, up positive.
void ValueDragOps::apply_tempo_motion(double steps) {
    ValueDragState& st = app.value_drag;
    const std::vector<GuiWarpMarker>& mv = app.warpmarkers.markers();
    if (st.marker < 0 || st.marker >= static_cast<int>(mv.size())) return;
    // THE HAND'S REAL VALUE, ABSOLUTE AGAINST THE ORIGIN: the begin's cents
    // plus the real travel, a real number of cents, AS THE HAND ASKS IT, no
    // wall applied.
    const double asked = static_cast<double>(st.start_value) + steps;
    // THE WRITE'S TRIGGER IS THE HAND'S OWN NEAREST CENT, UNCLAMPED: the
    // whole cent nearest the asked value, a tie going to the lower (the
    // tempo drag's rule and the bound arms' count, nearest_whole_tie_low),
    // written when IT changes and handed to the write
    // as its target. THE WRITE'S OWNER WALLS IT, in silence
    // (warp_tempo_drag_write, through warp_tempo_step_move: the bracket,
    // and a deviation chain's last term), so THE WALLS ARE SPELLED TWICE
    // HERE AND FOR TWO SUBJECTS: by that owner for THE STORE, and by the
    // begin's min_cents / max_cents, asked of the same owner, for THE
    // PICTURE alone (below). WHY THE TRIGGER IS NOT THE WALLED CENT: A PASS
    // WHOSE EFFECTIVE BASE RESTS ON A WALL, DRAGGED TOWARD IT, IS STILL
    // FROZEN TO OWNING — the walled cent there never leaves the begin's, so
    // a trigger read off it would never ask the write, and the write's own
    // pass exemption (a freeze is a change even where the cents do not
    // move; the arrow step's, warpmarkers_ops.cpp) is what makes it. AN
    // OWNER ON A WALL DRAGGED OUTWARD WRITES NOTHING: each cent asked past
    // the wall lands where the marker stands and the write answers false.
    // A HAND THAT GOES OUT PAST A WALL AND COMES BACK LANDS WHERE IT
    // STARTED: the target is absolute, and the wall held the store while
    // the hand was beyond it.
    const int64_t hand_cents = nearest_whole_tie_low(asked);
    // THE PICTURE'S VALUE IS THE ASKED ONE HELD TO THE STEP'S WALLS (past a
    // wall it is the wall's cent while the hand goes on), with THE TWO
    // NEIGHBORING CENTS AROUND IT and THE NEAREST OF THEM, the same tie:
    // the cent the store holds, the write's owner having walled the hand's
    // cent to it. At a wall, or where the walls leave one cent, the pair is
    // one cent.
    const double value =
        std::clamp(asked, static_cast<double>(st.min_cents),
                   static_cast<double>(st.max_cents));
    const int64_t below = std::clamp(
        static_cast<int64_t>(std::floor(value)), st.min_cents, st.max_cents);
    const int64_t above = std::min(below + 1, st.max_cents);
    const int64_t cents =
        (value - static_cast<double>(below)) <= 0.5 ? below : above;
    const int64_t grabbed = mv[static_cast<size_t>(st.marker)].time_frame;
    if (hand_cents != st.last_cents) {
        st.last_cents = hand_cents;
        // THE TEMPO WRITE, THROUGH THE POINTER'S ONE WRITE BODY
        // (warp_tempo_drag_write, warpmarkers_ops.h — the step's own move
        // and write owners, a pass frozen at its first write, the bracket
        // and a deviation chain's last term walling it in silence), which
        // the tempo drag calls too (tempo_drag.cpp): the two write the same
        // field of a warp marker and differ only in which marker and in how
        // the cent is found, here the pressed marker's start plus the
        // hand's travel, to the nearest. A cent that lands where the marker
        // stands wrote nothing (a pass's freeze excepted), and owes nothing
        // below.
        if (warp_tempo_drag_write(app, st.marker, st.start_value,
                                  st.start_scale, hand_cents)) {
            if (st.rides) {
                // THE STORE'S ANSWER IN TARGET VIEW, THE TEMPO DRAG'S OWN
                // (TempoDragOps::apply_motion; the two halves of
                // warp_tempo_write_tail in the hand's form). THE KICK
                // reclamps the camera on the live total — the one road by
                // which the camera moves under this pen, a squeeze that
                // brings the song's end inside the window (tempo_drag.h's
                // THE SONG'S END) — and owes the plate's rebuild, whose
                // bars are cut through the new live map from here on and
                // whose flags carry the new number. THE TOW is the stored
                // cursor translated onto the pressed marker's image under
                // the live map, with no keep-visible scroll under a pen
                // that is down (Viewport::tow_playhead_to): the image
                // stands unless a reference before the marker takes its
                // definition's duration, and where it moves the flag rides
                // the picture, the line on it, and THE PAGE COMES AT THE
                // LIFT (the commit's tail, run where the drag changed the
                // tempo). THE HOLD POSTURE GOES OUT AT
                // THE FIRST TOW THAT MOVES THE CURSOR (architect
                // 2026-12-25, the rule at AppState::camera_hold: the hold
                // belongs to the held marker's place on screen, and this
                // write moved it): the lift's reseat finds the cursor
                // already on the image and would not see the move
                // (Viewport::reseat_playhead_on_written_focus); a wander
                // back to the begin's cent leaves the bit out.
                viewport.kick_waveform_sync();
                const int64_t cursor_before = app.playhead_cursor_sample;
                viewport.tow_playhead_to(
                    source_frame_to_active_domain(app, audio, grabbed));
                if (app.playhead_cursor_sample != cursor_before)
                    app.camera_hold = false;
            } else {
                // SOURCE VIEW: THE CUES THE STEP CHANGED AND NOTHING ELSE
                // (apply_motion's tail, the bound arms' too): no picture
                // there reads the tempo.
                viewport.refresh_flag_cache();
            }
        }
    }
    if (!st.rides) return;
    // THE PICTURE, AT THE HAND'S REAL VALUE (the head's THE TEMPO ARM IN
    // TARGET VIEW): the mix of the candidate map of the pair's OTHER cent
    // and the live map — the nearest cent's, the store's — at the share of
    // the live one, 1 less the distance from the real value to the nearest
    // cent, so half at the midpoint between two cents and whole on a cent
    // (and at a wall, and on a marker whose tempo moves no picture: no mix,
    // the one landing). It is the map's blend held by the hand
    // (hold_map_blend, canvas_scroll.h's THE HAND-HELD SHARE): no spring,
    // the frame owed where the mix moved, one rebuild a painted frame. NO
    // SEARCH RUNS: the cents are the hand's travel's, where the tempo drag
    // finds its pair from the pen's place (tempo_cents_placing_frame). THE
    // LINE rides the pressed flag while the stored cursor stands on its
    // image, the land's own equality.
    const double share =
        1.0 - std::fabs(value - static_cast<double>(cents));
    if (st.carriers.empty() || below == above || !(share < 1.0)) {
        land_map_blend(viewport);
        return;
    }
    // THE PAIR'S TWO CANDIDATE MAPS, kept while the value stays between the
    // two cents; a value that crosses into the next pair keeps the map of
    // the cent the two pairs share and builds one.
    if (!st.pair || st.below != below) {
        const long sr    = audio.sample_rate();
        const long total = static_cast<long>(audio.total_frames());
        const auto candidate = [&](int64_t c) {
            return tempo_candidate_map(st.resolved, st.carriers, c,
                                       app.engine_settings.scale, sr, total);
        };
        if (st.pair && below == st.below + 1) {
            st.map_below = std::move(st.map_above);
            st.map_above = candidate(above);
        } else if (st.pair && below == st.below - 1) {
            st.map_above = std::move(st.map_below);
            st.map_below = candidate(below);
        } else {
            st.map_below = candidate(below);
            st.map_above = candidate(above);
        }
        st.pair  = true;
        st.below = below;
    }
    hold_map_blend(viewport, cents == below ? st.map_above : st.map_below,
                   share,
                   /*line=*/app.playhead_cursor_sample ==
                       source_frame_to_active_domain(app, audio, grabbed),
                   /*line_frame=*/grabbed);
}

void ValueDragOps::apply_motion(double mouse_y) {
    if (!app.value_drag.active) return;
    // ONE STEP PER value_drag_px_per_step() DEVICE PX (half the platform's
    // touch slop, the reason at its owner, app_state.h): the slop arrives in
    // device px at the display's density, so the step asks the hand for the
    // same travel at every density and nothing here scales it again.
    const double per_step = value_drag_px_per_step();
    // TRAVEL IS MEASURED FROM THE ORIGIN AND UP IS POSITIVE: the origin is
    // the y where the drag gate was crossed (ValueDragState::origin_y, never
    // the press), window y grows downward, so `origin_y - mouse_y` is "how
    // far the hand has risen since the drag began", and the sign of the step
    // count is the sign of the value change. THE TRAVEL IS REAL (architect
    // 2026-11-15, the no-grid arc): the pointer's real y against the
    // origin's.
    const double travel = app.value_drag.origin_y - mouse_y;
    // ONE COUNT FOR THE WHOLE GESTURE, EVERY ARM ALIKE (architect
    // 2026-12-25: one count for every arm of the value drag): the hand's
    // travel is a real number of steps, and the store holds the whole step
    // NEAREST it, a tie going to the lower (nearest_whole_tie_low, the one
    // statement of the rounding), written when the nearest changes. So the
    // value ticks at the half step: the first step down at half a step
    // below the crossing, the first up just past half a step above it. THE
    // DEAD BAND is half a step either side of the crossing, the tie going
    // to the lower; a hand wobbling inside it writes nothing. The tempo
    // arm's cents, in both audio views, and a warp bound's cents and a phase
    // reset bound's hops, in target view, where alone the bounds stand (Grid
    // Iterations', AppState::iteration_mode_enabled), all count so.
    // WHAT DIFFERS BETWEEN THE ARMS IS THE PICTURE ALONE: the tempo arm's
    // picture in target view stands at the real value between two cents —
    // "value drag should stretch the waveform continuously and then round
    // at the end" — while a bound has no picture to stand between two
    // values, so a bound shows whole steps.
    if (app.value_drag.cell == MarkerCell::Payload) {
        apply_tempo_motion(travel / per_step);
        return;
    }
    const int64_t steps = nearest_whole_tie_low(travel / per_step);
    if (steps == app.value_drag.last_steps) return;
    app.value_drag.last_steps = steps;
    // THE TARGET IS ABSOLUTE AGAINST THE ORIGIN, never an accumulation of
    // per-event deltas: the hand's position decides the value, so a drag that
    // walks out to a wall and comes back lands exactly where it started rather
    // than somewhere the clamps ate.
    const int64_t target = app.value_drag.start_value + steps;

    const int idx = app.value_drag.marker;
    if (app.value_drag.column == 'P') {
        const std::vector<GuiPhaseResetMarker>& pv =
            app.phaseresetmarkers.markers();
        if (idx < 0 || idx >= static_cast<int>(pv.size())) return;
        const MarkerCell cell = app.value_drag.cell;
        const int64_t cur = phase_bound_now(pv[static_cast<size_t>(idx)], cell);
        // The hop window and the partner bound, both through the column's own
        // landing owner. It reads the live store and the live map, so it runs
        // ahead of the mutable accessor below.
        const int landing = phase_iter_bound_step_landing(
            app, audio, idx, cell, static_cast<int>(target - cur));
        if (landing == cur) return;
        if (GuiPhaseResetMarker* m = app.phaseresetmarkers.marker_mut(idx))
            phase_iter_bound_step_write(*m, cell, landing);
    } else {
        const std::vector<GuiWarpMarker>& mv = app.warpmarkers.markers();
        if (idx < 0 || idx >= static_cast<int>(mv.size())) return;
        const MarkerCell cell = app.value_drag.cell;
        const GuiWarpMarker& before = mv[static_cast<size_t>(idx)];
        const int64_t cur = warp_bound_now(before, cell);
        // The tempo window ACROSS THE TIE and the partner bound, both through
        // the column's own landing owner, which reads the store because the
        // window is the tie's (iter_bound_tie_window, app_state.h).
        const int64_t landing =
            iter_bound_step_landing(mv, idx, cell, target - cur);
        if (landing == cur) return;
        // THE COLUMN'S ONE WRITE SITE, which carries the BLANK RULE with it: a
        // pair landing on [0, 0] CLEARS the bracket rather than resting there,
        // so a drag that walks a set bound back through zero on a blank
        // partner wipes the bracket exactly as the arrows' step does. The
        // step-from-blank still starts at [0, 0] and simply cannot come to
        // rest there — its partner walls the landing.
        if (GuiWarpMarker* m = app.warpmarkers.marker_mut(idx))
            iter_bound_step_write(*m, cell, landing);
    }
    // THE CUES THE STEP CHANGED AND NOTHING ELSE, per step — THE BOUND ARMS'
    // ANSWER HERE, AND THE TEMPO ARM'S IN SOURCE VIEW (apply_tempo_motion's
    // same call) (architect 2026-11-16, the beats: a step's frame repaints
    // what it changed, so it is a small repaint, less of the canvas redrawn
    // and uploaded; the GPU draws every frame whole, GuiPlatform::present).
    // The flag's number (or its cell's) is what moved —
    // and with it, off the same store, whatever other label reads it: a
    // tie follower's cells (the leader's bracket), a strike entering or
    // leaving the red set, this marker's or another's — and every one of
    // those is a CUE of the flag cache's surface. So this body declares no
    // rect: it runs THE FLAG CACHE'S REBUILD IN THE EVENT (below), whose
    // tail damages each cue that differs from the rebuild before, its old
    // and new extent over the marker lane's rows (maybe_rebuild_flag_cache,
    // waveform_cache.cpp; the store's generation is one of the five content
    // fields it compares per cue). NOTHING ELSE ON SCREEN READS THE VALUE AT
    // PAINT TIME: no stem moves (the stem is the playhead's line, whose
    // place a value never moves), no lead-in band (it
    // reads the reset's frame and the seed lattice, never a bracket); the
    // KEYS that read the value — the arrows at a bracket's wall, INHERIT at
    // a pass's freeze, a top-row key that asks the store — are the KEYS
    // section's, published at the tick. AND NO MAP MOVES THE PICTURE UNDER
    // THESE ARMS: a bound, target view's alone, writes none, and in source
    // view no picture reads the tempo.
    // THEY STAND UNDER THE DISPLAYED-BASIS FREEZE (value_drag_freezes and
    // displayed_basis_frozen, app_state.h, which argue it): the worker's
    // dispatch and its publication are shut for the drag's life, and the
    // tick's live-total backstop (main.cpp) is gated on the same term, so
    // nothing re-lays the picture under a hand that is stepping a value.
    // Both gates lift at the commit, which clears the state before it runs
    // its tail. (THE TEMPO ARM IN TARGET VIEW is no member: its picture
    // follows the pen, apply_tempo_motion.)
    // THE REBUILD, IN THE EVENT (Viewport::refresh_flag_cache,
    // fingerprint-guarded, no plate render — the marker drag's own call):
    // the damage above is its tail's, so it is declared before this event
    // returns and the step shows at the next frame, never a tick later; the
    // tick's own rebuild then finds nothing to do. A frame cannot paint half
    // a step either way: the labels have one painter, the surface this
    // rebuild writes.
    viewport.refresh_flag_cache();
}

void ValueDragOps::commit() {
    if (!app.value_drag.active) return;
    // READ, CLEAR, THEN ACT — the release bodies' standing shape, so the tail
    // below runs with no gesture live (its reseat may move the
    // camera), under no freeze of the displayed basis and
    // with no hand on the map's blend (value_drag_freezes,
    // map_blend_hand_holds, app_state.h).
    ValueDragState st = std::move(app.value_drag);
    app.value_drag = ValueDragState{};
    // THE LAMP IS SPENT (architect 2026-10-11): a value drag BEGAN — this
    // body runs only for an active one — so the one-shot that armed it goes
    // dark at the gesture's end, whatever the drag wrote (a drag that wandered
    // back to its start still spent it). Every end lands here — the release,
    // the lost button and the force-end finalizer — so the lamp cannot
    // outlive its drag. Its key goes dark at the next KEYS publish, as the
    // key's toggle lights it (AppState::value_drag_lamp; the rule at
    // value_drag_posture). UNDER GRID ITERATIONS
    // NOTHING IS SPENT (architect 2026-10-11): the drag is armed by
    // the mode (value_drag_armed), the stored bit already dark there (put
    // out at the mode's edges, `[` refused), so this write changes nothing
    // and the next drag is armed as this one was.
    app.value_drag_lamp = false;

    // A BOUND DRAG COMMITS NOTHING: every write it made already stands
    // in the store and already damaged its cues, a bracket pushes no undo
    // entry (the iteration lock's rule) and it changes no map, so there is no
    // re-warp, no dirty bit and no preview to trigger. WHAT ITS LIFT ASKS,
    // WHERE THE BOUND STANDS CHANGED AGAINST THE BEGIN'S, IS THE PRESSED
    // MARKER'S RE-LAND, FOR THE KEEP-VISIBLE ALONE (architect 2026-12-29, the
    // bound's step's own tail with the other hand,
    // GuiWarpMarkersOps::adjust_iter_bound_cents' head): the press landed the
    // playhead on that marker, so the cursor is written the value it holds and
    // on screen nothing moves, and a flag whose place stands off screen (a
    // stem left of the window, grabbed by its cell) is centered, flying inside
    // the lift's act (GuiInputHandler::lift_value_drag). A drag that came back
    // to the begin's bound asks nothing.
    if (st.cell == MarkerCell::Lower || st.cell == MarkerCell::Upper) {
        const auto reland = [&](int64_t bound_now, int64_t source_frame) {
            if (bound_now == st.start_value) return;
            viewport.reseat_playhead_on_written_focus(
                source_frame_to_active_domain(app, audio, source_frame));
        };
        const std::size_t idx = static_cast<std::size_t>(st.marker);
        if (st.column == 'P') {
            const std::vector<GuiPhaseResetMarker>& pv =
                app.phaseresetmarkers.markers();
            if (st.marker < 0 || idx >= pv.size()) return;
            reland(phase_bound_now(pv[idx], st.cell), pv[idx].time_frame);
        } else {
            const std::vector<GuiWarpMarker>& mv = app.warpmarkers.markers();
            if (st.marker < 0 || idx >= mv.size()) return;
            reland(warp_bound_now(mv[idx], st.cell), mv[idx].time_frame);
        }
        return;
    }

    // THE TEMPO ARM'S ONE ENTRY, THROUGH THE POINTER'S ONE COMMIT BODY
    // (warp_tempo_drag_commit, warpmarkers_ops.h, which the tempo drag's
    // lift calls too): pushed iff the marker's tempo_inherits / tempo_cents
    // PAIR moved against the pre-drag snapshot — a wander that returns to its
    // start pushes nothing, a pass converted and dragged back to its own base
    // does — the dirty mark re-derived behind it, and fenced from the
    // tap-coalesce window by the push itself. THE MARKER THIS DRAG HELD IS
    // THE ROW IT WROTE, so the entry carries no identity hint (the body's
    // `held` rule) and a restore names the row by its diff. Nothing moved:
    // nothing below is
    // owed.
    if (!warp_tempo_drag_commit(app, undo, st.marker,
                                std::move(st.pre_drag_snapshot),
                                /*held=*/st.marker))
        return;
    // THE VIEWPORT'S LANES AND THE WAVEFORM, WHOLE, ONCE, AT THE GESTURE'S
    // END: one wide frame a gesture, at the lift, with the gesture's state
    // cleared above — where the motion's steps in source view each damaged
    // their changed cues alone (apply's tail), and in target view each
    // kicked (apply_tempo_motion). NOT FOR THE STEM: the stem is the
    // playhead's line in its flag's fill (paint_playheads), so a tempo
    // write moves none and recolors none. A value that puts a marker in or
    // out of the RED set (one that normalizes to the 1.00 fallback) changes
    // its label's STRIKE, a cue of the flag cache's surface, and the step
    // that wrote it damaged that cue.
    viewport.invalidate_waveform_area();
    // AND THE TEMPO WRITE'S SHARED TAIL — the target-view re-warp and, in both
    // views, the focus's
    // re-land on its post-write image and the preview trigger — through the
    // ONE body the two keyboard step arms call (warp_tempo_write_tail,
    // warpmarkers_ops.h). The step and the drag write the same field, so they
    // owe the same tail and must not spell it twice. WHAT IT DOES IN TARGET
    // VIEW, WHERE THE MOTIONS ALREADY KICKED AND TOWED: its kick finds the
    // camera clamped and re-validates it; its reseat finds the cursor on the
    // marker's image (the tow's) and writes it the value it holds, so the
    // hold's test there is the motion's, made at the tow; and ITS
    // KEEP-VISIBLE IS THE PAGE AT THE LIFT — where the flag rode the
    // picture off the window under the pen, the camera centers it now, and
    // rides the lift's blend (GuiInputHandler::lift_value_drag). IN SOURCE
    // VIEW THAT KEEP-VISIBLE IS THE WHOLE OF THE RE-LAND (architect
    // 2026-12-29): the cursor stands on the pressed marker, landed there by
    // the press, no image moves, and a flag whose place stood off screen (a
    // stem left of the window, grabbed by its label) is centered, flying
    // inside the lift's act. THE
    // PREVIEW'S TRIGGER IS HERE AND ONCE A DRAG, never a motion's: in
    // target view a trigger kills the running preview and dispatches
    // another (GuiTargetRender::trigger).
    warp_tempo_write_tail(app, audio, viewport, target_render,
                          TempoTailHold::OutWhereTheImageMoves,
                          kTempoTailOneMarker);
}
