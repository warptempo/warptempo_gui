#pragma once

#include "app_state.h"
#include "undo.h"
#include "viewport.h"

class GuiAudio;
struct GuiTargetRender;

// THE FLAG'S VALUE DRAG — the second plain-flag drag, the VERTICAL one, and
// the pointer gesture that steps the value UNDER THE PRESS (architect
// 2026-09-10; the flag's third drag, the tempo drag of 2026-12-24, writes
// the tempo of the marker BEFORE the pressed one, sideways, with the lamp
// dark: tempo_drag.h). It runs only
// while THE VALUE DRAG IS ARMED (value_drag_armed): THE VALUE DRAG LAMP lit —
// bare `[`, the bottom row's Toggle Value Drag key, a ONE-SHOT this
// unit's commit puts out — or grid iterations standing, under which it is
// permanently lit and nothing is spent (architect 2026-10-11: a posture the
// view decides is forgotten; the whole rule is at value_drag_posture,
// app_state.h) — where a plain flag press-and-drag in ANY VIEW, source view
// included (the phase reset view holds the lamp dark outside grid
// iterations, 2026-10-11, no target standing there), steps
// the pressed cell's value VERTICALLY and the horizontal marker drag is off
// on every flag: "we never allow multi-axis dragging; flags move up and down
// or not at all." It steps the ONE pressed marker; a multi-selection is not
// carried.
//
// THE PRESS IS THE MARKER DRAG'S: run_marker_click_act runs at the press
// (stop, select, land, address the cell) and arms
// PendingMarkerPress; the crossing of the shared drag threshold forks on the
// postures and begins at most one of the flag's three gestures (under the
// lamp this one or, on a cell it cannot step, none). So this unit owns no press
// path, no selection write and no movement of the playhead — a value change
// is not a movement, and the press already put the playhead where it belongs
// (the tempo arm's tow in target view is a translation of the cursor onto
// the marker's image where the write moved it, THE TEMPO ARM IN TARGET VIEW
// below).
//
// WHAT IT STEPS, and through whose arithmetic: the BASE TEMPO on a warp flag's
// payload and a BOUND on either column's bound cell, each written through the
// ARROWS' OWN LANDING OWNER as a delta from the value the store currently
// holds (tempo_cent_step_landing / iter_bound_step_landing /
// phase_iter_bound_step_landing, app_state.h). So the
// walls are the arrows'
// walls — the tempo bracket, the cell's window and its partner bound — and
// they clamp silently, exactly as a held Up does at the bracket's end. There
// is no second arithmetic anywhere in this file.
//
// A PASS IS A TEMPO TARGET AND THE DRAG CONVERTS IT (architect 2026-09-10:
// "the pass inherits whatever it was and then applies on up and down, so we
// should allow the drag on passes as well"; a target in both views,
// 2026-10-11, the lamp's posture). The seed is the arrow step's own
// body — warp_tempo_step_start (warpmarkers_ops.h) — so the value the hand
// walks from is the EFFECTIVE base the flag shows, and THE FIRST MOTION THAT
// MOVES THE HAND'S NEAREST CENT writes the step's own three fields:
// `tempo_inherits` false, the landed cents, and the effective scale that
// keeps the freeze lossless. That motion is half a step from the crossing
// (the crossing's own motion has zero travel and writes nothing), AND IT
// FREEZES A PASS AT A WALL TOO: where the pass's effective base rests on a
// bracket edge and the hand goes toward that edge, the cents cannot move and
// the pass still becomes an owner at them, as the arrow step makes it (the
// write's trigger is the hand's own cent, unclamped,
// ValueDragOps::apply_tempo_motion). A LABEL REF is still no
// target, the arrows' own kind refusal, while a COINCIDENT MEMBER is one in
// both views (architect 2026-12-24, the arrows' ruling) and so is a DISABLED
// marker, as the singleton arrow step
// steps it (architect 2026-09-13; value_drag_target, app_state.h).
//
// THE TARGET RULE IS NOT HERE EITHER: value_drag_target (app_state.h) answers
// which flags and which cells this gesture may touch. `begin` asks
// it and refuses in silence — a pointer gesture's non-event is its own answer.
//
// THE UNDO STORY FORKS THREE WAYS AT THE COMMIT, one arm per axis.
//
// THE TEMPO ARM'S ONE UNDO ENTRY IS THE COMMIT'S, never a motion's, which is
// the marker drag's own shape: motion writes the live store (and answers it
// by the view, THE TEMPO ARM IN TARGET VIEW below), and the release
// pushes the pre-drag snapshot iff the marker's
// `tempo_inherits`/`tempo_cents` PAIR actually moved — the pair and not the
// cents alone, because a pass dragged back to its own effective base is still
// an owner now, which is the same answer the arrow step's byte-equal pop
// gives (warp_row_fields_differ carries `tempo_inherits`). It is FENCED from
// the tap-coalesce window for free —
// Undo::push_undo_warp clears the coalescing stamp — so an Up tapped straight
// after a drag opens its own entry rather than merging into the drag's, which
// is exactly how commit_drag's entry is fenced (that body records no gesture
// either). THE BOUND ARM PUSHES NOTHING AT ALL: a
// bracket is outside the undo
// domain whole (the iteration lock's own rule), so a bound drag is a session
// act from end to end; what the commit asks for it is the pressed marker's
// re-land (below).
//
// THE COUNT IS READ OFF THE HAND'S VERTICAL TRAVEL ALONE, AND IT IS ONE
// COUNT FOR THE WHOLE GESTURE (architect 2026-12-25: one count for every arm
// of the value drag; stated at ValueDragOps::apply_motion): every arm, the
// tempo's in both audio views and the two bounds' in both columns (in target
// view alone, the bounds Grid Iterations', AppState::iteration_mode_enabled),
// takes the step NEAREST the hand's real travel, a tie to the lower, so every
// value drag's first step comes half a step from the crossing and the
// tempo's number is the same whichever view shows the drag. The arms differ
// in the picture alone: the tempo arm's in target view stands at the real
// value between two cents; a bound has no picture to stand between two
// values, so it shows whole steps.
//
// THE TEMPO ARM IN TARGET VIEW — THE PICTURE IS CONTINUOUS UNDER THE PEN
// (architect 2026-12-25: "There's one remaining asymmetry, which is that
// value drag now acts on the lift of the pen, whereas horizontal drag is
// continuous ... value drag should stretch the waveform continuously and
// then round at the end, just like horizontal drag of the next marker does
// right now"; ValueDragState::rides). It is the tempo drag's picture
// (tempo_drag.h's THE PICTURE IS CONTINUOUS UNDER THE PEN) for the PRESSED
// marker's tempo, the cents counted from the hand's vertical travel where
// that drag finds them from the pen's place:
//   * THE STORE HOLDS THE NEAREST CENT, written when the hand's nearest
//     changes (the label ticks under the hand, at the half step) and walled
//     by the write's own owner, so the live map is always a whole cent's;
//   * THE PICTURE STANDS AT THE HAND'S REAL VALUE: the mix of the candidate
//     map of the neighboring cent on the hand's side and the live map
//     (tempo_candidate_map and blend_warp_frame_maps, warp_frame_map_view.h),
//     at the fraction between them — THE MAP'S BLEND HELD BY THE HAND
//     (hold_map_blend; canvas_scroll.h's THE HAND-HELD SHARE, which says how
//     each of the blend's rules holds of it), so the plate, the flags and
//     their hit boxes, the trim's scrim and flags and the lead-in's band
//     follow with no code of theirs. The candidates are built on the live
//     map's resolved list as the begin took it, with the cent in every slot
//     that carries the pressed marker's tempo (tempo_carrier_slots, the two
//     drags' one walk): its own and each pass's that inherits it, a pressed
//     pass frozen to owning at its first write as ever. No search runs;
//   * A MARKER WHOSE TEMPO MOVES NO PICTURE — a coincident member, which
//     renders 1.00 whatever it holds, a disabled marker — has no carriers:
//     nothing is mixed, the picture stands on the live map, the label
//     ticks;
//   * AT EACH WRITE THE STORE IS ANSWERED AS THE TEMPO DRAG ANSWERS IT: the
//     kick (the camera reclamped on the live total, the one road by which
//     it moves under this pen: tempo_drag.h's THE SONG'S END; the plate cut
//     through the new live map) and the tow of the stored cursor onto the
//     pressed marker's image under the live map, with no keep-visible
//     scroll under a pen that is down (Viewport::tow_playhead_to);
//   * THE PRESSED MARKER'S OWN FLAG STANDS, a marker's tempo shaping what
//     follows it, UNLESS A LABEL REFERENCE BEFORE IT TAKES ITS DEFINITION'S
//     DURATION: there the flag rides the picture as every mark does, the
//     playhead's line on it (the blend's `line`), THE HOLD POSTURE GOES OUT
//     at the first tow that moves the cursor (AppState::camera_hold: the
//     hold belongs to the held marker's place on screen), and THE PAGE
//     COMES AT THE LIFT of a drag that changed the tempo, the commit's tail's
//     keep-visible;
//   * AT AN ENVELOPE CROSSING (tempo_cents_placing_frame's declaration,
//     warp_frame_map_view.h: a label reference this tempo prices rebinds in
//     the live map at one cent and not in the candidates) the reference's
//     part of the picture jumps under the hand by the live map's share of
//     the mix, as under the tempo drag, and as Up / Down on this marker does
//     at that cent; no guard stands against it;
//   * IT IS NO MEMBER OF THE DISPLAYED-BASIS FREEZE (displayed_basis_frozen
//     and value_drag_freezes, app_state.h, which argue it): its picture
//     follows the pen. Under "Remove animations" the drag is the same, the
//     hand's own motion being no animation; its lift is then at once;
//   * THE LIFT (GuiInputHandler::lift_value_drag, canvas_scroll.cpp): the
//     hand lets go of the share and, inside the lift's one act for the
//     camera, the commit below runs; the map's blend then runs FROM THE MAP
//     AS PAINTED — the mix the last painted frame showed — to the live map,
//     the nearest cent's, on its own spring, half a cent of travel at most
//     where the last motion's mix was painted, a camera the tail moved
//     riding it. A force-end runs the commit alone, outside the lift's
//     wrapper, and the blend's step lands the hold at once.
// IN SOURCE VIEW NO PICTURE READS THE TEMPO, AND A BOUND, WHICH STANDS IN
// TARGET VIEW ALONE, MOVES NO MAP: those arms' motions damage the cues their
// step changed and
// nothing else, under the displayed-basis freeze (apply_motion's tail). THEIR
// LIFT ASKS THE PAGE TOO (architect 2026-12-29):
// a pressed flag whose place stands off screen at the lift of a drag that
// changed its value is centered there, flying, as under the tempo arm in
// target view — the tempo arm's in source view through the commit's tail
// (warp_tempo_write_tail), a bound's through its own re-land in the commit
// (Viewport::reseat_playhead_on_written_focus).
//
// WHAT THE TWO TEMPO GESTURES OF THE POINTER SHARE (the tempo drag,
// tempo_drag.h, writes the tempo of the marker BEFORE the pressed one, its
// count read off a PLACE on the target timeline): the write and the commit,
// each one body (warp_tempo_drag_write, warp_tempo_drag_commit,
// warpmarkers_ops.h), the carriers' walk and the candidate's map
// (warp_frame_map_view.h), and in target view the held blend.
struct ValueDragOps {
    AppState&        app;
    const GuiAudio&  audio;
    Viewport&        viewport;
    Undo&            undo;
    GuiTargetRender& target_render;

    ValueDragOps(AppState&        app_,
                 const GuiAudio&  audio_,
                 Viewport&        viewport_,
                 Undo&            undo_,
                 GuiTargetRender& target_render_)
        : app(app_),
          audio(audio_),
          viewport(viewport_),
          undo(undo_),
          target_render(target_render_) {}

    // Begin the drag on `marker`'s `cell`, its travel counted from `origin_y`
    // — the window y of the motion that crossed the drag gate, never the
    // press's (ValueDragState::origin_y). False when the target rule refuses
    // (or the index has gone stale), and nothing is written on that path —
    // the caller drops the gesture.
    bool begin(int marker, MarkerCell cell, double origin_y);
    // One motion event's whole effect: a bound's step where the count moved
    // (cheap and idempotent inside a step), or the tempo arm's
    // (apply_tempo_motion).
    void apply_motion(double mouse_y);
    // THE TEMPO ARM'S MOTION, apply_motion's one callee for the Payload
    // cell: `steps` the hand's real travel in steps, up positive. The cent
    // nearest the real value written where it moved, and in target view
    // the store's answer (the kick, the tow) and the picture held at the
    // real value (the head's THE TEMPO ARM IN TARGET VIEW).
    void apply_tempo_motion(double steps);
    // End the gesture, pushing the tempo arm's one undo entry iff the
    // marker's tempo pair moved (the rule is above), re-landing the pressed
    // marker where the drag changed its value, and SPEND THE LAMP
    // (AppState::value_drag_lamp, 2026-10-11) — a drag began, so the one-shot
    // goes dark (under grid iterations nothing is spent: the mode arms every
    // drag, value_drag_armed). Called by the release, by the lost-button arm and by the
    // force-end finalizer alike — every end of this gesture commits what
    // stands, the standing no-cancel rule.
    void commit();
};
