#pragma once

#include "app_state.h"
#include "undo.h"
#include "viewport.h"

class GuiAudio;
struct GuiTargetRender;

// Marker reposition drag — THE FLAG'S HORIZONTAL MOVE, one of the plain
// flag drag's THREE gestures (the value drag, architect 2026-09-10; the
// tempo drag, architect 2026-12-24). A plain flag press runs
// its click act AT THE PRESS and arms a pending; motion past the shared
// threshold begins the move, the press's single-select already naming the
// grabbed marker (the contract is at PendingMarkerPress, app_state.h). THE
// CROSSING FORKS ON THE TWO POSTURES and this gesture is what is left:
// while the VALUE DRAG IS ARMED (the lamp, a one-shot, or grid
// iterations standing; value_drag_armed / value_drag_posture, app_state.h,
// 2026-10-11 — the phase reset view holds the lamp dark outside grid
// iterations) the flag's plain drag is the VERTICAL one in every view
// (ValueDragOps, value_drag.{h,cpp}) and this one does not begin at all, on
// any flag — "we never allow multi-axis dragging; flags move up and down or
// not at all" (architect 2026-09-10). With the lamp DARK this one is the
// flag's plain drag wherever the view lets a marker be placed (S+W, S+P and
// T+P); in T+W, where a flag's horizontal gesture is the warp and places no
// marker (horizontal placement of a warp marker is the source view's alone,
// the rule at horizontal_gesture_warps, app_state.h), the
// crossing begins THE TEMPO DRAG instead (tempo_drag_posture, app_state.h;
// TempoDragOps, tempo_drag.{h,cpp}), which keeps the flag under the pen by
// mixing the pictures of the previous surviving marker's two neighboring
// tempos, the nearer cent in the store (its head's THE PICTURE), and writes
// no marker's frame.
// Shared by BOTH COLUMNS and dispatched on app.active_markers_view (begin)
// and app.drag.drag_mode (commit). It moves ONE marker: groups are never moved (architect 2026-07-29 —
// the doctrine is at the head of position_nudge.h). It
// lives in its own translation unit because it is the one cross-kind
// gesture: the per-kind authoring and selection-shift operations stay in
// GuiWarpMarkersOps and GuiPhaseResetMarkersOps.
//
// Under the frozen-coord regime, motion writes app.drag.moveable_times only — the live per-list
// stores stay untouched until commit_drag does the write-back.
//
// THIS GESTURE WRITES NO TEMPO. The pointer's two tempo gestures are its
// siblings, each a hand on the arrows' own cent step through one write body
// (warp_tempo_drag_write, warpmarkers_ops.h): THE VALUE DRAG (architect
// 2026-10-11), LAMP-GATED (a one-shot spent by the drag it arms, the lamp
// permanently lit under grid iterations), a VERTICAL STEP of the pressed
// marker's value, its count read off the hand's travel and no place on the
// map (in target view its tempo arm's picture follows the pen, mixed from
// two candidate maps) — its contract is in
// value_drag.{h,cpp}; and THE TEMPO DRAG (architect 2026-12-24), the lamp
// dark in target view on the warp column, THE PREVIOUS MARKER'S cent step
// with the count read from the pen's place — its contract, and the one
// function that finds its cent on the map's own builder, are in
// tempo_drag.{h,cpp} and at tempo_cents_placing_frame
// (warp_frame_map_view.h).
// NO Selection DEPENDENCY: the three bodies below neither read nor write
// app.selected_markers. Naming the drag's subject is the CLICK ACT's, at its
// one site (the arming press, run_marker_click_act) — the reasoning is at
// begin_drag. A second owner for one invariant is wrong, so do not wire it
// to "assert" a selection this gesture does not own.
struct MarkerDragOps {
    AppState&           app;
    const GuiAudio&     audio;
    Viewport&           viewport;
    Undo&               undo;
    GuiTargetRender&    target_render;

    MarkerDragOps(AppState&        app_,
                  const GuiAudio&  audio_,
                  Viewport&        viewport_,
                  Undo&            undo_,
                  GuiTargetRender& target_render_)
        : app(app_),
          audio(audio_),
          viewport(viewport_),
          undo(undo_),
          target_render(target_render_) {}

    bool begin_drag(int hit, double mouse_x);
    void apply_drag_motion(double raw_delta);
    void commit_drag();
};
