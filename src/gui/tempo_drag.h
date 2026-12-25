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
// PLACE: the flag stands under the pen because the picture is a mix of the
// two neighboring tempos of the marker before it whose images bracket the
// pen, the nearer of them in the store (THE COUNT and THE PICTURE, below).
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
// THE COUNT. M's wanted place, W, is its place on the target timeline at the
// begin plus the pen's travel from THE PRESS, in target frames at the zoom
// standing at the begin. ABSOLUTE AGAINST THE BEGIN, never an accumulation
// of per-event deltas: a drag out to a wall and back lands where it started.
// THE ONE FUNCTION (tempo_cents_placing_frame, warp_frame_map_view.h: a
// monotone search over the map's own builder) finds THE TWO NEIGHBORING
// CENTS WHOSE IMAGES OF M BRACKET W, within the step's walls (the bracket's
// ends, or the governor's deviation chain's last term's where it is nearer).
//
// THE STORE HOLDS THE NEAREST CENT of the two, written when the nearest
// changes (the governor's number ticks over under the hand), so the live map
// is always the map of one of the pair.
//
// THE PICTURE IS CONTINUOUS UNDER THE PEN (architect 2026-12-24, of the drag
// as first built: "the left to right drag is quantized. It is the only
// quantized drag on the waveform ... everything else in the GUI is animated
// and smooth and glides now"; the third of three ways put to him: "Let's do
// C."). His standing pattern: smooth under the hand, the true value seated
// at the landing. THE PICTURE IS A MIX OF THE PAIR'S TWO MAPS — the other
// cent's candidate map and the live map, blend_warp_frame_maps
// (warp_frame_map_view.h, the one function: each source instant at (1 − s)
// of the one place and s of the other, so M's image is linear in s) — AT THE
// SHARE THAT STANDS THE GRABBED FLAG EXACTLY ON W, under the pen as grabbed;
// past a wall the share is whole, the flag at the wall's image while the pen
// goes on. IT IS THE MAP'S BLEND HELD BY THE HAND (hold_map_blend;
// canvas_scroll.h's THE HAND-HELD SHARE, which says how each of the blend's
// rules holds of it): the one road by which a picture is shown through a map
// other than the live one, so the plate, the flags and their hit boxes, the
// trim's scrim and flags and the lead-in's band follow with no code of
// theirs. THE PEN SETS THE SHARE, NO SPRING: under the hand everything is at
// once, and at once means exactly where the pen is. THE BARS are cut through
// the live map as a blend's are — a new cut where the nearest cent changes,
// as a re-warp's first render — and placed stretched between. ONE REBUILD A
// PAINTED FRAME, however many motions arrive in it (the frame is owed, the
// pre-paint hook pays it once). WHAT THE KEPT PAIR SAVES: a motion that
// stays inside it skips the search and the two candidate builds, which one
// that leaves it pays. It does not save the rest: a motion that crosses the
// pair's midpoint writes the store, so the live map is rebuilt (the
// resolver's, keyed on the store's generation), and every motion that moves
// the share builds the shown mix (blend_warp_frame_maps, in hold_map_blend).
// THE PLAYHEAD'S LINE rides the grabbed flag's place on the shown map (the
// blend's `line`); THE STORED CURSOR is M's image under the live map, towed
// there at each write as a TRANSLATION with no keep-visible scroll
// (Viewport::tow_playhead_to: the camera stands under a pen that is down),
// so every decision reads the stored state. This gesture is NO MEMBER OF THE
// DISPLAYED-BASIS FREEZE (displayed_basis_frozen, app_state.h, which argues
// it): its picture follows the pen.
//
// UNDER "REMOVE ANIMATIONS" THE DRAG IS THE SAME: the hand's own motion is
// no animation (a pan runs there too); its lift is then at once.
//
// AT AN ENVELOPE CROSSING (stated in full at tempo_cents_placing_frame's
// declaration: a label reference the governor's tempo prices rebinds in the
// live map at one cent and not in the candidates) THE GRABBED FLAG STAYS ON
// THE PEN AND THE REFERENCE'S PART OF THE PICTURE JUMPS UNDER IT. The mix's
// `to` is the live map, so at the midpoint where the nearest cent becomes
// the one that flips the binding, one end of the mix honors the reference
// and the other no longer does, and the part of the picture that reference
// governs jumps there, under the hand, by the live map's share of the mix:
// about half of it where the reference stands after the grabbed marker
// (the share is then the cent's own, and it goes on toward the whole as the
// pen nears that cent's place), little where it stands before the governor
// (the flag's own live place is then far, and the share that keeps the flag
// on the pen is small). The share is read from the two maps themselves, so
// the flag itself is on the wanted place through it. The labels (the struck
// reference) show at once, and THE LIFT TAKES THE REST, on the glide. It is
// the governor's own cent step doing what Up / Down on that marker does at
// that cent; the case is left as built (architect 2026-12-24).
//
// THE SONG'S END. A squeeze that brings the song's end inside the window
// moves the camera under the pen, the one case: at each write the kick's
// reclamp (clamp_viewport_start, the chokepoint) rests the viewport at the
// right wall of the shorter song, and where the whole song then fits the
// window parks it at 0 at the fit zoom. THE WALLS ARE THE STORE'S, so there
// the camera still steps by the cent, the nearest cent's total, while the
// picture between two steps is the mix; the grabbed flag stands where the
// mix puts it on that camera, off the pen by the camera's shift. THE COUNT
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
// running preview and dispatches another (GuiTargetRender::trigger). THE
// PICTURE GLIDES THE REST OF THE WAY (GuiInputHandler::lift_tempo_drag, the
// release's and the lost button's): the store already holds the nearest
// cent, the hand lets go of the share, and the map's blend runs FROM THE MAP
// AS PAINTED — the displayed map, the mix the last PAINTED frame showed — to
// the live map on its own spring, from rest. HOW FAR: half a cent of travel
// at most WHERE THE LAST MOTION'S MIX WAS PAINTED; a last motion that
// arrives with the release, before a frame painted it, was never on the
// glass, so after a quick drag the glide starts from the older picture and
// can travel several cents (and past an envelope crossing, the reference's
// part, above). WHERE LITTLE OR NOTHING TRAVELS: the start is asked for any
// travel at all and refuses only a travel of exactly nothing; a small one
// starts the spring, whose first frame shows the picture as painted and
// whose own at-rest test (its place within three quarters of a quarter px
// of the end, and its velocity under its threshold) lands it at its first
// stepped frame or soon after, so nothing visible moves; with the system's
// animations off the live map is painted at once. WHERE AN ACT'S ENTRY
// LANDED THE HOLD WHILE THE PEN RESTED (canvas_scroll.h's THE HAND-HELD
// SHARE) and no motion followed, the picture already stands on the live
// map and the lift glides nothing. The force-end commits alone and the
// blend's step lands the hold at once. THE VALUE DRAG LAMP IS NOT READ AND
// NOT SPENT.
//
// IT IS A UNIT OF ITS OWN beside its two siblings because it is neither's
// arm: the marker drag proposes a POSITION in an overlay and writes a frame
// at its commit, and this drag writes no frame; the value drag steps the
// PRESSED cell by a count of vertical travel, under the lamp, in every view
// and on the bound cells too, and this drag writes another marker from a
// horizontal place. WHAT IT SHARES WITH THE VALUE DRAG'S TEMPO ARM
// (architect 2026-12-25, that arm made continuous in target view,
// value_drag.h's THE TEMPO ARM IN TARGET VIEW): the write and the commit
// (warp_tempo_drag_write, warp_tempo_drag_commit, warpmarkers_ops.h), the
// carriers' walk and one candidate's map (tempo_carrier_slots,
// tempo_candidate_map, warp_frame_map_view.h), and in target view THE
// PICTURE'S ROAD — the store on the nearest cent, the kick and the tow at a
// write, the map's blend held by the hand between two cents
// (hold_map_blend) and let go at the lift —, each a body both call. WHAT
// EACH KEEPS: this drag finds its cents from the pen's PLACE (the search,
// tempo_cents_placing_frame) and sets the share that stands the grabbed
// flag under the pen; the value drag counts its cents off the hand's
// vertical travel and sets the share at the fraction between two cents; this
// drag's lift is no act and moves no camera, the value drag's is one, its
// commit's tail re-landing the focus.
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
