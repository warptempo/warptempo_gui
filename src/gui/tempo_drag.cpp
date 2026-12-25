#include "tempo_drag.h"

#include "audio.h"
#include "canvas_scroll.h"
#include "target_render.h"
#include "warp_frame_map_view.h"
#include "warpmarkers.h"
#include "warpmarkers_ops.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace {

// THE RESOLVED LIST'S SLOT ON A FRAME, or none: the resolver's output stands
// on strictly increasing whole frames (its output invariant,
// warp_frame_map_build.h), and a surviving marker that is no member of a
// coincident run stands in it on its own frame, alone — a marker sharing a
// frame is a member by definition. So the frame names the slot.
std::optional<std::size_t> resolved_slot_on_frame(
        const std::vector<MarkerForRender>& resolved, int64_t frame) {
    const auto it = std::lower_bound(
        resolved.begin(), resolved.end(), frame,
        [](const MarkerForRender& m, int64_t f) { return m.time_frame < f; });
    if (it == resolved.end() || it->time_frame != frame) return std::nullopt;
    return static_cast<std::size_t>(it - resolved.begin());
}

}  // namespace

bool TempoDragOps::begin(int marker, double press_x) {
    const std::vector<GuiWarpMarker>& mv = app.warpmarkers.markers();
    const int n = static_cast<int>(mv.size());
    if (marker < 0 || marker >= n) return false;
    const int  sr    = audio.sample_rate();
    const long total = static_cast<long>(audio.total_frames());
    if (sr <= 0 || total <= 0) return false;

    // THE GOVERNOR AND WHAT IT MAY BE (the head's paragraphs), asked of
    // their one owner and asked HERE rather than at the caller, so no caller
    // can answer it differently (tempo_governor_of, app_state.h, the
    // target-view nudge's owner too): the nearest survivor strictly before
    // the grabbed marker's frame, refused where there is none, where it is a
    // label reference or a coincident member, and under either lock. A
    // refusal is SILENT and writes nothing.
    const int64_t grabbed = mv[static_cast<std::size_t>(marker)].time_frame;
    const TempoGovernor governor = tempo_governor_of(app, audio, marker);
    if (!governor.steps) return false;
    const int gov = governor.index;

    // THE LIVE MAP'S OWN RESOLVED LIST, the one its standing map was built
    // from (TargetWarpFrameMapCache::resolved): what every candidate map of
    // this drag is built on. A failed build has none, and nothing to place
    // a flag against.
    const TargetWarpFrameMapCache& live =
        target_view_warp_frame_map_cached(app, sr, total);
    if (live.warp_frame_map.empty() || live.resolved.empty()) return false;

    // THE ZOOM STANDING AND M'S PLACE AS PAINTED: the item basis's step and
    // the displayed map's image of M's frame — the picture the press aimed
    // at, which the pending press's freeze has held since
    // (displayed_basis_frozen, app_state.h). The pen's travel converts on
    // the target timeline itself, the axis of this view, so no map is held
    // for the conversion.
    const ItemViewportBasis basis = item_viewport_basis(app, audio);
    if (!(basis.spp > 0.0)) return false;

    TempoDragState st;
    st.active        = true;
    st.marker        = marker;
    st.governor      = gov;
    st.press_x       = press_x;
    st.frames_per_px = basis.spp;
    st.origin_target = map_source_to_target(
        static_cast<double>(grabbed),
        displayed_or_live_target_map(app, audio));

    // THE SEED, THE STEP'S OWN BODY (warp_tempo_step_start,
    // warpmarkers_ops.h): an owner's authored cents and scale, a pass's
    // EFFECTIVE pair, which the first write freezes it to owning at.
    const GuiWarpMarker& g = mv[static_cast<std::size_t>(gov)];
    const WarpTempoStart start = warp_tempo_step_start(
        g, slice_to_warp_markers(mv), gov, sr, total);
    st.start_cents = start.cents;
    st.start_scale = start.scale;
    st.last_cents  = start.cents;
    // THE WALLS, ASKED OF THE STEP'S MOVE OWNER and spelled nowhere else
    // (warp_tempo_step_move, app_state.h): where a step of the whole
    // bracket's width, down and up, lands this governor — the bracket's
    // ends, or nearer where a deviation chain's last term walls first.
    const int64_t span = kTempoMaxCents - kTempoMinCents;
    st.min_cents =
        warp_tempo_step_move(start.cents, g.tempo_deviation_cents, -span)
            .cents;
    st.max_cents =
        warp_tempo_step_move(start.cents, g.tempo_deviation_cents, span).cents;

    // THE SLOTS THAT CARRY THE GOVERNOR'S TEMPO in the resolved list
    // (tempo_cents_placing_frame's `carriers`): its own, then each PASS'S
    // THAT INHERITS IT, which the resolver materialized with its value and
    // would again at every cent. The walk is the resolver's own inheritance
    // rule read forward (resolve_inherited_tempo, warp_frame_map_build.h): a
    // disabled marker is out of the render, a label reference is skipped,
    // and the run ends at the next owner — an enabled coincident member
    // among them, which renders as a plain 1.00 owner. A governor that is
    // itself a pass carries the same run once its first write has frozen
    // it. The passes matter where one DEFINES A LABEL a reference before M
    // holds: that reference takes the definition's duration, so it moves M.
    st.resolved = live.resolved;
    const std::optional<std::size_t> gov_slot =
        resolved_slot_on_frame(st.resolved, g.time_frame);
    if (!gov_slot) return false;
    st.carriers.push_back(*gov_slot);
    const std::set<int>& members =
        warp_red_flag_set_cached(app, sr, total).collapsed;
    for (int i = gov + 1; i < n; ++i) {
        const GuiWarpMarker& m = mv[static_cast<std::size_t>(i)];
        if (effective_disabled(mv, i)) continue;
        if (members.count(i)) break;
        if (!m.label_ref.empty()) continue;
        if (!m.tempo_inherits) break;
        if (const std::optional<std::size_t> slot =
                resolved_slot_on_frame(st.resolved, m.time_frame))
            st.carriers.push_back(*slot);
    }

    // THE UNDO PAYLOAD, captured at the BEGIN because that is where the
    // pre-gesture store still stands: the crossing runs before the first
    // motion writes anything, and nothing can mutate the store between the
    // press and here (the gesture owns the one touch, so no key arrives,
    // and the car's commands refuse mid-gesture on kKeysDuringDrag's card,
    // input_handler.cpp). The lift pushes it iff the pair moved.
    st.pre_drag_snapshot = mv;

    app.tempo_drag = std::move(st);
    return true;
}

void TempoDragOps::apply_motion(double mouse_x) {
    TempoDragState& st = app.tempo_drag;
    if (!st.active) return;
    const std::vector<GuiWarpMarker>& mv = app.warpmarkers.markers();
    if (st.marker < 0 || st.marker >= static_cast<int>(mv.size())) return;
    const int64_t grabbed =
        mv[static_cast<std::size_t>(st.marker)].time_frame;
    // THE WANTED PLACE, ABSOLUTE AGAINST THE BEGIN (the head's THE COUNT):
    // M's place as grabbed plus the pen's real travel from the press, in
    // target frames at the begin's zoom. No camera is read, so a camera the
    // write itself moves cannot feed back (the head's THE SONG'S END).
    const double wanted =
        st.origin_target + (mouse_x - st.press_x) * st.frames_per_px;
    const long sr    = audio.sample_rate();
    const long total = static_cast<long>(audio.total_frames());
    // THE PAIR (the head's THE PICTURE): the two neighboring cents whose
    // candidate images of M bracket the wanted place, found by THE ONE
    // FUNCTION (tempo_cents_placing_frame, warp_frame_map_view.h) and kept
    // with their candidate maps while the wanted place stays between the
    // two images, or past the wall the pair touches. So a motion inside the
    // pair skips the search and the two candidate builds; one that leaves
    // it pays the search (at most 12 builds of the resolved list) and the
    // pair's two maps. (Neither saves the live map's rebuild at a write,
    // below, nor the shown mix's build at each change of the share.)
    const bool inside =
        st.pair &&
        (wanted <= st.at_below || st.below == st.min_cents) &&
        (wanted >= st.at_above || st.above == st.max_cents);
    if (!inside) {
        const TempoCentsPlacement found = tempo_cents_placing_frame(
            st.resolved, st.carriers, grabbed, wanted, st.min_cents,
            st.max_cents, app.engine_settings.scale, sr, total);
        st.pair     = true;
        st.below    = found.below;
        st.above    = found.above;
        st.at_below = found.at_below;
        st.at_above = found.at_above;
        st.map_below = tempo_candidate_map(st.resolved, st.carriers,
                                           st.below, app.engine_settings.scale,
                                           sr, total);
        st.map_above =
            st.above == st.below
                ? st.map_below
                : tempo_candidate_map(st.resolved, st.carriers, st.above,
                                      app.engine_settings.scale, sr, total);
    }
    // THE NEAREST CENT OF THE PAIR, a tie going to the lower: the cent the
    // store holds (the head's THE STORE HOLDS THE NEAREST CENT).
    const int64_t cents =
        (st.at_below - wanted) <= (wanted - st.at_above) ? st.below
                                                         : st.above;
    if (cents != st.last_cents) {
        st.last_cents = cents;
        // THE WRITE, THE POINTER'S ONE BODY (warp_tempo_drag_write,
        // warpmarkers_ops.h, the value drag's tempo arm's): the governor's
        // tempo through the step's own move and write owners, a pass frozen
        // here at its first write. THEN THE STORE'S ANSWER, the two halves
        // of warp_tempo_write_tail's own (warpmarkers_ops.cpp) in the
        // hand's form. THE KICK reclamps the camera on the live total (the
        // one road by which the camera can move under the pen, the head's
        // THE SONG'S END) and owes the plate's rebuild, whose bars are cut
        // through the new live map from here on and whose flags carry the
        // governor's new number. THE RE-LAND is a TRANSLATION of the stored
        // cursor onto M's image under the live map, and it is the TOW, not
        // the tail's reseat: no keep-visible scroll runs under a pen that is
        // down (Viewport::tow_playhead_to). Every decision reads that stored
        // frame; the line on the glass rides the flag (below).
        if (warp_tempo_drag_write(app, st.governor, st.start_cents,
                                  st.start_scale, cents)) {
            viewport.kick_waveform_sync();
            viewport.tow_playhead_to(
                source_frame_to_active_domain(app, audio, grabbed));
        }
    }
    // THE PICTURE, EXACTLY WHERE THE PEN IS (the head's THE PICTURE): the
    // mix of the pair's other cent's candidate map and the live map — the
    // nearest cent's, the store's — at the share that stands M's image on
    // the wanted place, read from those two maps themselves, held between 0
    // and 1 (past a wall the share is 1: the live map, the flag at the
    // wall's image while the pen goes on). It is the map's blend held by
    // the hand (hold_map_blend, canvas_scroll.h): no spring, the frame owed
    // where the mix moved, one rebuild a painted frame. THE LINE rides M's
    // flag while the stored cursor stands on M's image, the land's own
    // equality.
    const std::vector<WarpFrameMapSegment>& other =
        cents == st.below ? st.map_above : st.map_below;
    if (st.below == st.above || other.empty()) {
        land_map_blend(viewport);
        return;
    }
    const std::vector<WarpFrameMapSegment>& live =
        target_view_warp_frame_map_cached(app, sr, total).warp_frame_map;
    const double y_other =
        map_source_to_target(static_cast<double>(grabbed), other);
    const double y_live =
        map_source_to_target(static_cast<double>(grabbed), live);
    const double share =
        y_live == y_other
            ? 1.0
            : std::clamp((wanted - y_other) / (y_live - y_other), 0.0, 1.0);
    hold_map_blend(viewport, other, share,
                   /*line=*/app.playhead_cursor_sample ==
                       source_frame_to_active_domain(app, audio, grabbed),
                   /*line_frame=*/grabbed);
}

void TempoDragOps::commit() {
    if (!app.tempo_drag.active) return;
    // READ, CLEAR, THEN ACT — the release bodies' standing shape.
    TempoDragState st = std::move(app.tempo_drag);
    app.tempo_drag = TempoDragState{};
    // THE ONE UNDO ENTRY, THE POINTER'S ONE COMMIT BODY
    // (warp_tempo_drag_commit, warpmarkers_ops.h, the value drag's): pushed
    // iff the governor's tempo_inherits / tempo_cents pair moved against the
    // pre-drag snapshot, the dirty mark re-derived behind it. IT NAMES THE
    // GRABBED MARKER, the one the hand held (`held`), so an undo or a redo
    // of the drag selects M and lands the playhead on its image, never on
    // the governor the drag wrote. A drag that
    // netted nothing ends here, owing nothing.
    if (!warp_tempo_drag_commit(app, undo, st.governor,
                                std::move(st.pre_drag_snapshot),
                                /*held=*/st.marker))
        return;
    // THE PREVIEW, ONCE A DRAG AND HERE (the head's THE LIFT): in target
    // view a trigger kills the running preview and dispatches another, so
    // no motion calls it. NOTHING ELSE HERE: the stored cursor already
    // stands on M's image under the live map, so this body kicks nothing and
    // re-lands nothing, and the value drag lamp is neither read nor
    // written. The picture's glide from the mix the pen held to the live map
    // is the lift's (GuiInputHandler::lift_tempo_drag); a force-end, which
    // calls this alone, leaves the hold for the blend's step to land.
    target_render.trigger();
}
