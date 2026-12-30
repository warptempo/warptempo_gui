#pragma once

#include "app_state.h"
#include "playback_lifecycle.h"
#include "selection.h"
#include "undo.h"
#include "viewport.h"

#include <optional>
#include <string>
#include <vector>

class GuiAudio;
struct GuiWarpMarker;
struct GuiTargetRender;

// Index of the nearest non-disabled marker strictly before `time_frame`,
// or -1 if none. See the definition in warpmarkers_ops.cpp for the full
// doc comment (the resolver's survival test; the label-ref skip is the
// copy-previous drop's own, and the governor's owner, its other reader,
// takes none).
int find_immediate_prior(const std::vector<GuiWarpMarker>& mv,
                          double time_frame);

// EVERYTHING A WARP-COLUMN TEMPO WRITE OWES AFTER ITS OWN DAMAGE (2026-09-10):
// in TARGET view, the synchronous re-warp, then — in both views — the focused
// marker's re-land on its post-write image (in source view, where no image
// moves, for the reseat's keep-visible alone: a marker found off screen is
// centered, architect 2026-12-29) and the preview trigger, at every
// step (its dispatch waits under a held key's run: GuiTargetRender's THE
// HELD KEY'S RUN). FOUR
// CALLERS, and they are four because the SUBJECT is one: the singleton cent
// step, the group cent step, the target-view nudge (nudge_governor_tempo; all
// three in warpmarkers_ops.cpp) and the VALUE DRAG's
// commit (value_drag.cpp), which writes the same field with a pointer instead
// of an arrow. ALL FOUR REACH THIS BODY ON THEIR CHANGED PATH ALONE — each
// returns above on a write that lands the value already standing. The full
// argument and the re-land's translation-not-movement rule live at the
// definition.
// `hold`, THE HOLD POSTURE'S ONE FORK AT THE RE-LAND (architect 2026-12-25;
// the rule at AppState::camera_hold, THE HOLD BELONGS TO THE HELD MARKER'S
// PLACE ON SCREEN): OUT WHERE THE IMAGE MOVES for a write on the marker
// itself — Up / Down, singleton and group, and the value drag's lift
// (Viewport::reseat_playhead_on_written_focus) —, and GOES WITH THE MARKER
// for the target-view nudge, the hold's own case: the bit stays lit and the
// cursor changes columns with its marker (the plain reseat).
// `group`, THE ROWS A GROUP STEP WROTE (architect 2026-12-30, A GROUP IS ONE
// SUBJECT): two or more, handed by the group cent step alone, whose camera is
// then the group's, the restore's answer over their range
// (reland_written_group, input_handler.h; the definition's THE GROUP STEP'S
// CAMERA); the three writes on one marker hand kTempoTailOneMarker, the
// empty list. Required, so every caller says which it is.
enum class TempoTailHold { OutWhereTheImageMoves, GoesWithTheMarker };
inline const std::vector<int> kTempoTailOneMarker{};
void warp_tempo_write_tail(AppState& app, const GuiAudio& audio,
                           Viewport& viewport,
                           GuiTargetRender& target_render,
                           TempoTailHold hold,
                           const std::vector<int>& group);

// WHERE A TEMPO STEP STARTS FROM — the cents it walks from and the typed scale
// it carries with it, for ONE warp marker. FOUR CALLERS AND THE SAME REASON
// warp_tempo_write_tail has its own (2026-09-10): the singleton cent step's own
// loop (adjust_tempo_cents, warpmarkers_ops.cpp), the VALUE DRAG's begin
// (ValueDragOps::begin, value_drag.cpp), and the two sideways gestures of
// target view, which seed their GOVERNOR (architect 2026-12-24): THE TEMPO
// DRAG's begin (TempoDragOps::begin, tempo_drag.cpp) and the nudge's step
// owner (tempo_nudge_step, app_state.h) — the same act with four hands, so
// the seed is one body or it is a divergence waiting to happen.
//
// AN OWNER ANSWERS ITS OWN AUTHORED FIELDS. A PASS ANSWERS THE PROJECTION:
// marker_effective (warp_frame_map_build.h, the engine-side owner) resolved
// against `resolved` — the projection-aware walk and NOT the raw backward one,
// because the step FREEZES a pass to owning at the value it started from, and
// that value must be the one the render produces. The raw
// walk would seed the freeze from a coincident member's authored tempo,
// silently diverging from the render's 1.00 owner; the projection resolves a
// surviving non-member pass against the same basis the render will, and a
// member pass reads the 1.00 it renders as (architect 2026-11-17, "they both
// get 1.0 as their effective tempo"), keeping the freeze lossless.
// `sample_rate` sets the coincidence's millisecond.
// THE {100, nullopt} FALLBACK is the raw walk's no-owner answer, kept here
// because marker_effective reports "could not resolve" as base_cents 0, which
// is not a tempo — unreachable from a pass today, and a fallback rather than a
// belt for exactly that reason.
//
// A LABEL REF IS NOT ITS SUBJECT: it has no tempo of its own, and every caller
// refuses one ahead of this call (the loop's first `continue`, the value
// drag's target rule, value_drag_target, and the governor's owner,
// tempo_governor_of). Handed one anyway this returns the ref's
// own authored fields, which is the harmless reading and no caller's business.
//
// `resolved` is the store sliced to WarpMarker (slice_to_warp_markers,
// warpmarkers.h) and `idx` indexes it; it is a parameter rather than a slice
// taken here so a caller stepping a run slices once.
struct WarpTempoStart {
    int64_t               cents = 100;
    std::optional<double> scale;
};
WarpTempoStart warp_tempo_step_start(const GuiWarpMarker& m,
                                     const std::vector<WarpMarker>& resolved,
                                     int idx, long sample_rate,
                                     long total_frames);

// THE ABSOLUTE TEMPO WRITE — ONE BODY FOR THE THREE HANDS THAT LAND ONE
// MARKER'S TEMPO ON A NAMED CENT (2026-12-24): the VALUE DRAG's payload arm
// (ValueDragOps::apply_tempo_motion,
// value_drag.cpp), whose cent is the one nearest the pressed marker's start
// plus the hand's vertical travel; THE TEMPO DRAG (TempoDragOps::apply_motion,
// tempo_drag.cpp), whose cent is its governor's, found from the pen's place;
// and THE TARGET-VIEW NUDGE (GuiWarpMarkersOps::nudge_governor_tempo), whose
// cent is its governor's seed and one cent the pressed way (tempo_nudge_step,
// app_state.h).
// The three differ in WHICH marker and in HOW the cent is found, and in nothing
// of the write, so the write is spelled once: `target_cents` is where the
// hand wants marker `idx`'s tempo, ABSOLUTE against the gesture's begin
// (`start_cents` and `start_scale`, warp_tempo_step_start's seed above),
// never an accumulation of deltas. It lands through the STEP'S OWN OWNERS and
// no second arithmetic — warp_tempo_step_move, so the bracket and a deviation
// chain's last term wall it in silence, and warp_tempo_step_write — and a
// PASS is frozen to owning at its first write exactly as the arrow step
// freezes it. Returns whether the store was written: a cent that lands where
// the marker already stands writes nothing and bumps no generation (the pass's
// freeze excepted, a change even where the cents do not move). The whole
// argument is at the definition. WHAT EACH OWES AFTER A WRITE IS ITS
// OWN: the value drag's in target view the kick, the tow and the picture
// held between two cents, and in source view its cues alone under the
// displayed-basis freeze; the tempo drag's the kick, the tow and its held
// picture; the nudge's the step's own tail (warp_tempo_write_tail above).
bool warp_tempo_drag_write(AppState& app, int idx, int64_t start_cents,
                           const std::optional<double>& start_scale,
                           int64_t target_cents);

// THE POINTER'S TEMPO COMMIT — the same two drags' ONE UNDO ENTRY, at the
// lift (2026-12-24): pushed iff marker `idx`'s tempo_inherits / tempo_cents
// PAIR moved against `pre_drag_snapshot`, the store as the drag's begin found
// it, and the dirty mark re-derived behind it. Returns whether it pushed,
// which is each drag's changed path: the value drag's tail
// (warp_tempo_write_tail above) and the tempo drag's preview trigger run on
// it alone. The pair's reason and the fence from the tap-coalesce window are
// at the definition.
// `held` IS THE MARKER THE GESTURE HELD, and WHERE IT IS NOT THE ROW WRITTEN
// THE ENTRY NAMES IT (2026-12-24; the identity hints' reason (c),
// restore_touched_indices, app_state.h): the tempo drag holds the grabbed
// flag and writes its governor, so its entry carries the grabbed marker in
// both coordinate spaces and an undo or a redo of the drag selects it, the
// playhead on its image. The value drag holds the marker it writes (`held`
// is `idx`), owes no hint and pushes none, the diff reconstruction naming its
// row.
bool warp_tempo_drag_commit(AppState& app, Undo& undo, int idx,
                            std::vector<GuiWarpMarker>&& pre_drag_snapshot,
                            int held);

// Warp-authoring cluster. Covers the basic authoring operations (drop /
// delete / toggle / adjust) and the Left / Right nudge in its two meanings
// (nudge_selected_markers, the placement of source view, and
// nudge_governor_tempo, the warp of target view) — and, in
// adjust_tempo_cents + adjust_tempo_cents_group, THE TEMPO SURFACE'S KEYBOARD
// HALF (its pointer half is two drags of a flag: the VALUE DRAG, architect
// 2026-09-10 — a lamp-gated vertical pointer step of this same field, in
// value_drag.{h,cpp} — and THE TEMPO DRAG, architect 2026-12-24 — in target
// view with the lamp dark, the previous marker's cent step counted from the
// pen's place, in tempo_drag.{h,cpp}; both through this same landing owner
// and one write body, warp_tempo_drag_write above).
// stop_playback_if_playing is reached through playback_lifecycle. The
// reposition drag is not here: it is the one cross-kind gesture and
// lives in MarkerDragOps in marker_drag.{h,cpp}.
// THE REFUSAL REASON, and why an authoring op returns a STRING (architect
// 2026-08-30, the strictness ruling "a card for every silent refusal"): the
// facts these acts refuse on are THEIRS — a marker that owns no tempo, a
// coincident stack, a bracket edge, a wall — so the sentence is composed
// where the fact lives, and the CARD is raised by the dispatcher, which is
// the layer that knows a press happened. That split is what keeps this
// freeze-adjacent cluster free of GuiNotifications while still saying what it
// refused. std::nullopt means NOTHING TO SAY: the act ran, or it refused on a
// fact an OUTER gate has already carded (one card per press, raised at the
// outermost site that has the reason) or on a belt against an invariant the
// selection layer keeps.
using GuiOpRefusal = std::optional<std::string>;

struct GuiWarpMarkersOps {
    AppState&             app;
    const GuiAudio&       audio;
    Viewport&             viewport;
    Selection&            selection;
    Undo&                 undo;
    GuiPlaybackLifecycle& playback_lifecycle;
    GuiTargetRender&   target_render;

    GuiWarpMarkersOps(AppState&             app_,
                      const GuiAudio&       audio_,
                      Viewport&             viewport_,
                      Selection&            selection_,
                      Undo&                 undo_,
                      GuiPlaybackLifecycle& playback_lifecycle_,
                      GuiTargetRender&   target_render_)
        : app(app_),
          audio(audio_),
          viewport(viewport_),
          selection(selection_),
          undo(undo_),
          playback_lifecycle(playback_lifecycle_),
          target_render(target_render_) {}

    void drop_marker(double time_frame, bool inherit,
                      int64_t tempo_cents, std::optional<double> scale);
    // Returns its refusal's sentence for the dispatcher to card — the
    // occupied place's (kMarkerDropOccupiedCard, 2026-11-11), else the
    // painted edge's (kMarkerDropOffEdgeCard); GuiOpRefusal above — else
    // std::nullopt.
    GuiOpRefusal drop_copy_previous_at_playhead();
    void delete_selected_marker();
    // SHIFT+DELETE (architect 2026-10-29): the plain delete's body, plus
    // every reference to every selected label definition, selected or not.
    // Silent belt on marker_selection_holds_label_definition (app_state.h);
    // the dispatch arm cards.
    void delete_selected_with_references();
    void toggle_inherits();
    void toggle_disabled();
    // CTRL+SHIFT+D (architect 2026-10-29): the plain toggle's body, each
    // toggled DEFINITION's references, selected or not, written to its new
    // state. Silent belt on marker_selection_holds_label_definition.
    void toggle_disabled_with_references();
    // THE FLATTEN (architect 2026-09-19): Ctrl+F CLEARS every warp marker's
    // tempo deviation terms (the ruling at tempo_flatten_actionable,
    // app_state.h, the predicate this body's leading return reads).
    // ITS SUBJECT IS THE WHOLE PIECE AND IT READS NO SELECTION: the body
    // walks the store, so nothing needs selecting first and no selection can
    // narrow it. A PLAIN GROUP VERB in toggle_disabled's shape: the members
    // are UNCOUPLED — each marker's own terms, with no inheritance walk in
    // the act — so there is no collapse to the focus and no playhead land.
    // ONE undo entry per press, from the
    // pre-state, and NOTHING MOVES: the act lands no marker and moves no
    // cursor, so it calls no movement owner.
    void flatten_tempo_deviations();
    // Steps the focused marker's tempo by `delta_cents` integer cents, signed
    // by direction of travel — ONE cent per bare keypress (no modifier is a
    // magnitude, 2026-11-08; gui_input.h's THE ARROW STEP). With a 2+
    // selection it dispatches to the all-or-nothing group step below.
    // BOTH ARMS KEEP A STOP OF THEIR OWN (architect
    // 2026-10-14): the cent step is a marker mutation
    // (the stop rule, at stop_playback_if_playing's declaration in
    // playback_lifecycle.h), each arm's past its refusals and ahead of
    // its first write, behind the key's door, where the press has stopped.
    GuiOpRefusal adjust_tempo_cents(int64_t delta_cents);
    // THE VERTICAL ARROWS' SECOND STEP BODY (architect 2026-09-04): steps one
    // bound of the focused marker's iteration bracket — `side` Lower or Upper,
    // the addressed cell the dispatch forks on (AppState::addressed_cell) —
    // by `delta_cents` through the same ladder. IT IS A SINGLETON BODY AND HAS
    // NO GROUP ARM (architect 2026-09-10: the bound cells are "a separate
    // system" and the mode "is by design targeting each marker
    // individually"): every road onto a bound axis single-selects — the plain
    // cell press and the bound editor's open alike — and
    // every Selection mutator that GROWS a selection reseats the axis on the
    // payload, so a 2+ selection with a bound addressed does not exist and no
    // group arm answers it. Its predicates are the tempo
    // step's shape one for one (app_state.h, the bound step's block). IT RECORDS
    // NOTHING (architect 2026-09-10): no undo entry, no coalescing kind and no
    // dirty re-derive — the iteration bracket is outside the undo domain.
    // Its write goes through iter_bound_step_write (app_state.h),
    // which is where a pair landing on two zeroes clears back to the blank
    // bracket. It changes no map: no render trigger, no
    // target-view refusal — a bracket is target-legal. A step that changed
    // the bound re-lands its focus for the keep-visible alone: on screen
    // nothing moves, a focus found off screen is centered (architect
    // 2026-12-29; the definition's head). IT KEEPS A STOP OF ITS OWN, past
    // its refusals and ahead of the write (architect
    // 2026-12-30: "we make the bound step stop a live play for symmetry"; the
    // stop rule at stop_playback_if_playing's declaration), behind the key's
    // door, where the press has stopped.
    GuiOpRefusal adjust_iter_bound_cents(MarkerCell side, int64_t delta_cents);
    // THE POSITION NUDGE, the Left / Right nudge of SOURCE view (the
    // dispatch picks it where horizontal_gesture_warps, app_state.h, is
    // false). `step` is the press's one step in its unit (horizontal_arrow_step,
    // gui_input.h): on this column always ONE MILLISECOND (architect
    // 2026-11-15: no horizontal
    // ladder, the vertical one above standing), which the shared
    // road reads as a plain signed count the whole way down. `camera` is the
    // press's (NudgeCamera, gui_input.h — the hold posture's answer,
    // nudge_camera: dark follows at the edge a marker the press carries past
    // it and centers one it finds off screen, standing holds the column),
    // forwarded to the shared tail untouched.
    GuiOpRefusal nudge_selected_markers(HorizontalArrowStep step,
                                        NudgeCamera camera);
    // THE WARP NUDGE, the Left / Right nudge of TARGET view (architect
    // 2026-12-24; the dispatch picks it where horizontal_gesture_warps is
    // true): one press steps the tempo of the focused marker's GOVERNOR by
    // one cent, Left earlier (at every cent but an envelope crossing, the
    // definition's head), and writes no marker's frame. `step` is read
    // for its sign alone. It takes no camera: its tail is the tempo write's
    // (warp_tempo_write_tail above), under which the picture moves on the
    // map's blend. Returns the one sentence it cards, the cent step's own
    // for a governor that is a label reference (kLabelRefHasNoTempoCard),
    // else std::nullopt. The whole act is argued at the definition.
    GuiOpRefusal nudge_governor_tempo(HorizontalArrowStep step);

   private:
    // The two batch verbs' ONE BODY EACH, the shifted form a flag on it
    // (2026-10-29): the plain and the carrying act share the snapshot, the
    // stop, the undo push and the target-view tail, so neither tail can
    // drift from its twin.
    void delete_selected_body(bool with_references);
    void toggle_disabled_body(bool with_references);
    // Group tempo step (architect 2026-07-23, 2+ selection): all-or-nothing.
    // Every selected marker must be a steppable OWNER that can take the FULL
    // `delta_cents` without leaving the tempo bracket, or the whole press
    // refuses on its own sentence (2026-08-30); then each steps
    // its own tempo_cents by delta_cents. See the definition for the wall set.
    GuiOpRefusal adjust_tempo_cents_group(int64_t delta_cents);
};
