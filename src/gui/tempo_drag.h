#pragma once

#include "app_state.h"
#include "undo.h"
#include "viewport.h"

class GuiAudio;
struct GuiTargetRender;

// THE TEMPO DRAG — THE FLAG'S THIRD DRAG, THE RULE'S ONE STATEMENT (architect
// 2026-12-24: "We had previously decided not to do horizontally draggable
// target warp markers. I'm not really sure why, but considering it's
// functionally the same thing as stepping up and down the previous marker,
// reconsider."). IN TARGET VIEW ON THE WARP COLUMN, THE VALUE DRAG LAMP DARK
// (tempo_drag_posture, app_state.h), a plain flag press-and-drag past the
// drag gate is THE PREVIOUS MARKER'S CENT STEP, THE COUNT READ FROM THE PEN'S
// PLACE: the flag follows the pen sideways because the tempo of the marker
// before it is stepped to the cent whose image of the flag stands nearest
// the pen (THE COUNT, below, and its one exception).
//
// IT MOVES NO MARKER. The grabbed marker's time_frame is never written, so
// the drag is no placement: horizontal placement of a warp marker is the
// source view's alone, and in target view a flag's two horizontal gestures
// are the warp (the rule at horizontal_gesture_warps, app_state.h) — the
// stretch and squish of that view done by the pen. The bare Left / Right
// nudge there is this drag's key (GuiWarpMarkersOps::nudge_governor_tempo):
// one cent of the same governor a press.
//
// THE PRESS IS THE MARKER DRAG'S: run_marker_click_act ran at the press
// (stop, select, land, address the cell) and armed PendingMarkerPress; the
// crossing of the shared drag gate forks on the postures and begins at most
// one of the flag's three drags (input_pointer.cpp's pending-marker-press
// arm). So this unit owns no press path and no selection write.
//
// THE GRABBED MARKER, M, is the pressed one, and it may be ANY marker the
// press can grab — an owner, a pass, a label reference, a disabled one: the
// drag writes nothing on it.
//
// THE GOVERNOR, G, is the marker whose tempo sets M's place on the target
// timeline: the nearest marker strictly before M's frame that survives into
// the render (find_immediate_prior, warpmarkers_ops.h, the walk the
// copy-previous drop takes; a disabled marker is invisible to the map and is
// stepped over). THE DRAG WRITES THE GOVERNOR'S TEMPO AND NOTHING ELSE.
//
// WHAT THE GOVERNOR MAY BE has ONE OWNER, the nudge's too (tempo_governor_of,
// app_state.h, where each term is argued): a label reference refuses (the
// cent step's own kind refusal), either lock refuses (the pointer's target
// rule, value_drag_target's payload arm), NO GOVERNOR — M is the first
// surviving marker, the frame-0 seed's 1.00 standing before it — refuses,
// and A COINCIDENT GOVERNOR refuses by that owner's own term: it renders
// 1.00 whatever it holds, so no cent of it moves M, the nearest cent is the
// one standing, and a sideways gesture never authors a number that moves
// nothing (Up / Down step such a marker in both views, on purpose). A
// refusal is SILENT and begins nothing, the click's acts
// standing, as this whole surface refuses.
//
// THE WRITE IS THE CENT STEP'S OWN, through its own owners and no second
// arithmetic, and one body with the value drag's tempo arm
// (warp_tempo_drag_write, warpmarkers_ops.h): the seed is
// warp_tempo_step_start, so a PASS governor is frozen to owning at its first
// write exactly as the step and the value drag freeze it, and the landing is
// warp_tempo_step_move / warp_tempo_step_write, so the bracket and a
// deviation chain's last term wall it, in silence.
//
// THE COUNT. M's wanted place is its place on the target timeline at the
// begin plus the pen's travel from THE PRESS, in target frames at the zoom
// standing at the begin; the governor takes THE CENT WHOSE IMAGE OF M STANDS
// NEAREST THE WANTED PLACE, within the step's walls
// (tempo_cents_placing_frame, warp_frame_map_view.h, the one function: a
// monotone search over the map's own builder). ABSOLUTE AGAINST THE BEGIN,
// never an accumulation of per-event deltas: a drag out to a wall and back
// lands where it started. So the flag is never off its arithmetic — it
// stands on the image of the cent that stands in the store — and that image
// is a cent's width from the pen at most, and at a wall (the bracket's end,
// or the governor's deviation chain's last term's where it is nearer) it
// stops while the pen goes on. THE ONE EXCEPTION TO "A CENT'S WIDTH FROM THE
// PEN" IS AN ENVELOPE CROSSING (2026-12-24; stated in full at
// tempo_cents_placing_frame's declaration, warp_frame_map_view.h): where
// the governor defines a label, or a pass that inherits it does, and a
// reference to it stands before the governor, the one cent that takes that
// reference's implied tempo across the resolver's envelope rebinds it in
// the live map and not in the search's candidates, and the flag jumps away
// from the pen by up to that reference's piece, either way. It still stands
// on the image of the cent in the store; it is the governor's own cent step
// doing what Up / Down on that marker does at that cent, and the drag back
// across the cent restores it.
//
// THE PICTURE FOLLOWS AT ONCE, UNDER THE HAND (CLAUDE.md, Doctrine, ANIMATE
// BY DEFAULT: under the hand everything is at once). Each motion that changes
// the cent takes the tempo write's target-view answer at once: the plate
// re-warped to the live map and the flags re-laid (Viewport::
// kick_waveform_sync), and the playhead re-landed on M's image as a
// TRANSLATION with no keep-visible scroll (Viewport::tow_playhead_to: the
// camera stands under a pen that is down). NO SPRING: the map's blend is the
// program's motion and none starts while this drag stands
// (GuiInputHandler::start_map_blend's term; canvas_scroll.h's THE MAP'S
// BLEND). So this gesture is NO MEMBER OF THE DISPLAYED-BASIS FREEZE
// (displayed_basis_frozen, app_state.h, which argues it): it is a drag that
// writes the store from the pen's place at every motion with the picture
// painted from the store — the trim flag's drag's class, and the value
// drag's opposite, whose hand moves vertically and whose picture holds until
// its lift. AT MOST ONE RE-WARP A PAINTED FRAME, however many motions arrive
// in it: the kick only OWES the rebuild, and the pre-paint hook pays it once
// from the latest state.
//
// THE SONG'S END. A squeeze that brings the song's end inside the window
// moves the camera under the pen, the one case: the kick's reclamp
// (clamp_viewport_start, the chokepoint) rests the viewport at the right
// wall of the shorter song, and where the whole song then fits the window
// parks it at 0 at the fit zoom. So the song's end holds the window's right
// edge, what lies before the governor slides right on the glass, and the
// grabbed flag — its image moved left by what the song lost — stands where
// it was on the glass or lags the pen by the camera's shift. THE COUNT
// CANNOT FEED BACK: it is the pen's travel in target frames at the begin's
// zoom (TempoDragState::frames_per_px), read from no camera, so the cent and
// the store are what the pen's travel alone says, and a drag back to the
// press restores the begin's cent exactly (the camera rests where the
// reclamp left it, as after any edit that shortened the song).
//
// THE HELD FLAG: M wears the dragged state for the drag's life, as a marker
// drag's flag does (AppState::FaceFades' THE HELD FLAG).
//
// THE LIFT — every end: the release, a lost button, the force-end finalizer;
// no cancel, what stands stands. ONE UNDO ENTRY for the drag, pushed iff the
// governor's tempo_inherits / tempo_cents pair moved against the pre-drag
// snapshot, the dirty mark re-derived (warp_tempo_drag_commit,
// warpmarkers_ops.h, the value drag's commit's one body, its fence from the
// tap-coalesce window included). THE ENTRY NAMES M, THE GRABBED MARKER
// (2026-12-24; the identity hints' reason (c), restore_touched_indices,
// app_state.h): an undo or a redo of the drag selects M, the playhead on
// its image, and M's flag goes back, or forward again, with the map's
// blend — never the governor, whose row is the one the drag wrote. And on
// that changed path THE PREVIEW
// TRIGGER ONCE — never per motion: in target view a trigger kills the
// running preview and dispatches another (GuiTargetRender::trigger). NOTHING
// ON SCREEN MOVES AT THE LIFT: the picture already stands on the live map,
// so the lift kicks nothing and starts no blend. THE VALUE DRAG LAMP IS NOT
// READ AND NOT SPENT.
//
// IT IS A UNIT OF ITS OWN beside its two siblings because it is neither's
// arm: the marker drag proposes a POSITION in an overlay and writes a frame
// at its commit, and this drag writes no frame; the value drag steps the
// PRESSED cell by a count of vertical travel under the displayed-basis
// freeze, and this drag writes another marker from a horizontal place with
// the picture live. What it shares with the value drag is the write and the
// commit, and those are bodies both call.
struct TempoDragOps {
    AppState&        app;
    const GuiAudio&  audio;
    Viewport&        viewport;
    Undo&            undo;
    GuiTargetRender& target_render;

    TempoDragOps(AppState&        app_,
                 const GuiAudio&  audio_,
                 Viewport&        viewport_,
                 Undo&            undo_,
                 GuiTargetRender& target_render_)
        : app(app_),
          audio(audio_),
          viewport(viewport_),
          undo(undo_),
          target_render(target_render_) {}

    // Begin the drag on the grabbed `marker`, its travel counted from
    // `press_x`, the press's real place (window px). False where there is no
    // governor or its owner refuses it (or an index is stale), and
    // nothing is written on that path — the caller drops the gesture.
    bool begin(int marker, double press_x);
    // One motion event's whole effect, the pen at `mouse_x` (window px): the
    // cent found, and where it moved, the write and the picture's answer.
    void apply_motion(double mouse_x);
    // End the gesture (the head's THE LIFT). Called by the release, by the
    // lost-button arm and by the force-end finalizer alike.
    void commit();
};
