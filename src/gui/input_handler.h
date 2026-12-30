#pragma once

#include "app_state.h"
#include "async_renderer.h"
#include "audio.h"
#include "flag_editor.h"
#include "history_commit_worker.h"
#include "history_prefetch.h"
#include "playback.h"
#include "playback_lifecycle.h"
#include "prompt.h"
#include "render_pipeline.h"
#include "renders_dir.h"
#include "save_ops.h"
#include "selection.h"
#include "active_views.h"
#include "ab_audition.h"
#include "render_player.h"
#include "score_viewer.h"
#include "notifications.h"
#include "settings_editor.h"
#include "target_render.h"
#include "phase_reset_propagate.h"
#include "file_drop.h"
#include "phaseresetmarkers_ops.h"
#include "marker_drag.h"
#include "tempo_drag.h"
#include "value_drag.h"
#include "undo.h"
#include "value_format.h"
#include "viewport.h"
#include "warp_frame_map.h"
#include "warpmarkers.h"
#include "warpmarkers_ops.h"
#include "gui_input.h"
#include "platform.h"

#include <cmath>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

struct GuiPaintHandler;

// The input handler. Owns on_key, the chord dispatch every act reaches (the
// Material keys' taps through on_ui_command's KeyTap door, the canvas's
// gestures); lifetime is the same scope as the other operation structs.
//
// Also provides on_button_press / on_button_release and on_motion (the
// canvas surface's pointer) and on_ui_command (the Material chrome's
// commands, ui_command.h) as public methods.

// -- BPM-sweep math primitive -------------------------------------------
//
// Promoted out of main.cpp's anonymous namespace so input_handler.cpp can
// reach it. Two callers: render_bpm_sweep() per cell, and the BPM form's
// RENDER gate (GuiFlagEditor::bpm_sweep_bracket_admits) at the bracket's two
// ends (the derivation is monotone in bpm). The cell's
// marker rewrite below shares the same two callers.
//
// Given a span's measured duration (seconds), the user-asserted beat count
// for that span, and a target BPM, return the (base_tempo_cents, scale)
// pair the engine needs so that one cell of the BPM sweep renders at
// exactly the target tempo. The derivation is a double-domain ENTRY into
// the integer-cents tempo domain: the ratio rounds ONCE to int64 cents via
// banker's rounding (std::nearbyint with FE_TONEAREST), is bracket-checked
// in cents, and is assigned as cents; scale stays full double precision
// (the shortest round-trip serializer keeps in-memory and on-disk values
// bit-identical). The bash-script port uses an epsilon nudge before
// rounding to work around shell-level numerics — that nudge does not apply
// in C++ and is intentionally omitted here. The C++ port may diverge from
// the bash script on tie cases; this is documented behavior.
struct BaseTempoScale {
    int64_t base_tempo_cents;
    double  scale;
};

inline std::optional<BaseTempoScale> compute_base_tempo_scale(
    double duration_seconds, int beats, double target_bpm) {
    if (!(duration_seconds > 0.0)) return std::nullopt;
    if (beats <= 0)                return std::nullopt;
    if (!(target_bpm > 0.0))       return std::nullopt;

    const double desired_duration =
        static_cast<double>(beats) * 60.0 / target_bpm;
    if (!std::isfinite(desired_duration) ||
        desired_duration == 0.0) return std::nullopt;

    const double ratio = duration_seconds / desired_duration;
    if (!std::isfinite(ratio)) return std::nullopt;

    // Tempo bracket (value_format.h): a derived base tempo lands in marker
    // stores and .warpmarkers sidecars exactly like a typed tempo, so an
    // out-of-bracket derivation refuses here — never clamps, which would
    // silently mistune the span. The bracket check runs on the rounded
    // cents count BEFORE the int64 cast, so a non-finite or overflowing
    // cents value can never reach the cast (in-bracket doubles convert
    // exactly). The BPM form's RENDER press checks the bracket's two ends through
    // this refusal (the derivation is monotone in bpm), and the sweep's
    // per-cell loop rejects any refused cell to stderr.
    const double cents_d = std::nearbyint(ratio * 100.0);
    if (!std::isfinite(cents_d) ||
        cents_d < static_cast<double>(kTempoMinCents) ||
        cents_d > static_cast<double>(kTempoMaxCents)) {
        return std::nullopt;
    }
    const int64_t base_tempo_cents = static_cast<int64_t>(cents_d);

    // Full-double derived scale, no decimal quantization: the value
    // serializer is shortest round-trip (value_format.h), so the exact
    // ratio / base_tempo survives the .settings write bit-identically, so
    // the in-memory value and the on-disk text agree with no decimal grid.
    // tempo_from_cents here is the derivation's own cents-to-double
    // boundary — the divisor is bit-identical to the double the cell
    // sidecar's N.NN spelling parses to.
    const double scale = ratio / tempo_from_cents(base_tempo_cents);
    if (!std::isfinite(scale)) return std::nullopt;
    // Scale bracket (value_format.h): the derived scale is stamped into the
    // cell's .settings exactly like the derived base tempo is stamped into
    // its markers, so an out-of-bracket scale refuses here for the same
    // reason — never clamps. Without this it could rest in a .settings the
    // GUI could never author.
    if (scale < kScaleMin || scale > kScaleMax) return std::nullopt;

    return BaseTempoScale{base_tempo_cents, scale};
}

// -- The BPM cell's marker rewrite ---------------------------------------
//
// THE ONE OWNER of a sweep cell's marker vector (architect 2026-08-26: "the
// selected markers determine the BPM, but the shape of the tempo map should
// remain"). render_bpm_sweep calls it once per cell; the BPM form's RENDER
// gate (GuiFlagEditor::bpm_sweep_bracket_admits) calls it at the bracket's two
// ends — the derivation is monotone in bpm, so the ends bound every cell's
// rescaled values exactly as they bound the derived base tempo, and the press
// refuses (a card) what the sweep would otherwise have to reject cell by
// cell.
//
// A DISABLED MARKER IS INVISIBLE TO THIS ACT, IN THE SPAN AND OUT OF IT
// (architect 2026-08-29: "`m` should disregard disabled markers — it should
// calculate the span by ignoring disabled, and it should not update the base
// tempos of disabled markers"). THE SPAN HALF IS ALREADY STRUCTURAL and needs
// nothing here: the span's boundary is section_end_index (warpmarkers.h), the
// next marker that PARTICIPATES IN THE RENDER, so a disabled marker never
// bounds the span and the duration compute_base_tempo_scale is handed — the
// boundary marker's frame, or the song end — never stops at one. THE REWRITE
// HALF is the two loops below: an effectively-disabled marker is SKIPPED by
// both, every field untouched, and `effective_disabled` (warpmarkers.h, the
// store's one predicate, never re-spelled) is the verdict at each. It reads
// `base`, which the rewrite cannot move — the cell touches tempo fields only,
// and disabledness is `disabled`, `label_ref` and the ref's def.
// By ruling a marker re-enabled later carries the tempo it had when it was
// disabled; the act simply does not see it.
//
// THE SPAN [owner_idx, endpoint_idx), FOR THE MARKERS THAT PARTICIPATE: the
// owner takes the derived base tempo (typed scale reset
// — the residual rides the cell's .settings scale), and every effectively
// ENABLED span-internal marker becomes a pass — the three tempo fields and
// nothing else, so label_def, label_ref, disabled and every other field are
// untouched (the `m` gate refuses an effectively-enabled in-span ref up front,
// so a ref reaching this loop is disabled and skipped above). The disabled
// ones the extended boundary sweeps in past the selection are left exactly as
// they are. The boundary
// marker, when one exists, is simply the first marker OUTSIDE the span, and it
// is effectively enabled by the boundary walk's own rule.
//
// EVERYTHING OUTSIDE THE SPAN KEEPS ITS SHAPE: every EFFECTIVELY ENABLED
// marker that OWNS its tempo (tempo_inherits false, no label_ref) has its
// tempo cents rescaled by THE OWNER'S OWN CHANGE, the ratio of the derived
// base tempo to the owner's old effective tempo (its base times its typed
// scale, which the cell resets):
//
//     cents_i' = nearbyint(cents_i * new_cents / (old_cents * owner_scale))
//
// The global settings scale cancels out of that ratio — it multiplies every
// section alike, so the cell's residual scale reaches the rescaled markers and
// the owner in one proportion. Passes stay passes and refs stay refs: each
// follows its ancestor or its definition, which is either rescaled here or is
// the owner itself, so the map's STRUCTURE is untouched and only its owned
// VALUES move. The `m` gate's one-tempo rule (input_key_dispatch.cpp) is what
// makes the owner's change THE span's change: the run's owning members carry
// the owner's tempo, so a boundary-side pass that walks back into the span
// inherits exactly the rescaled value too.
//
// BANKER'S ROUNDING ONTO THE CENTS GRID — the project's one rule for points on
// a grid. The product of two integer cents counts is exact in double and the
// single division is correctly rounded, so a true tie reaches std::nearbyint
// as an exact .5; the cents-domain form is used rather than two
// tempo_from_cents conversions for that reason (the /100s cancel and would
// only add rounding). A rescaled value outside [kTempoMinCents, kTempoMaxCents]
// REFUSES the cell (nullopt), never clamps — a clamped section would deform
// the very shape this exists to preserve. A DISABLED MARKER'S VALUE CANNOT
// TRIGGER THAT REFUSAL, since it is never rescaled: only the tempos
// that reach the render can refuse a cell.
//
// THE RESOLVER'S OWN 1.00s STAND OUTSIDE THE RESCALE (recorded asymmetry,
// 2026-08-26): the rewrite moves AUTHORED values, and what the render
// resolver normalizes it normalizes afterwards — the frame-0 seed ahead of the
// first marker, a leading pass's fallback, and a ref whose implied tempo
// leaves the resolver's envelope
// (ExtremeRatio, the lane's red flag) all render at the resolver's 1.00 in
// the cell as they do in the source. A def's rescale can push an outside ref
// across that envelope exactly as a cent step on the def can; under
// the load-lenient, render-normalizing doctrine that is a red flag on the
// loaded cell, never a refusal here. The coincident run is the one
// such state the `m` gate refuses up front (input_key_dispatch.cpp) — an
// owner inside it can take no tempo at all.
inline std::optional<std::vector<GuiWarpMarker>> bpm_cell_warp_markers(
    const std::vector<GuiWarpMarker>& base,
    int owner_idx, int endpoint_idx,
    int64_t derived_base_tempo_cents) {
    const int n = static_cast<int>(base.size());
    if (owner_idx < 0 || owner_idx >= n)           return std::nullopt;
    if (endpoint_idx <= owner_idx || endpoint_idx > n) return std::nullopt;
    const GuiWarpMarker& owner = base[owner_idx];
    // In-bracket at every input surface: cents >= kTempoMinCents, a typed
    // scale in [kScaleMin, kScaleMax] — the divisor is positive by
    // construction; the guard is the breach backstop.
    const double old_effective_cents =
        static_cast<double>(owner.tempo_cents) *
        owner.tempo_scale.value_or(1.0);
    if (!(old_effective_cents > 0.0)) return std::nullopt;
    const double new_cents = static_cast<double>(derived_base_tempo_cents);

    // EVERY MARKER THIS SWEEP WRITES IS WRITTEN FLATTENED (architect approval
    // 2026-09-18): the cell REWRITES the span's tempo and RESCALES every
    // owner outside it by MULTIPLYING, and a multiplied value is not the base
    // the chain's terms departed from — keeping the terms beside it would
    // spell a history that never produced this number. So a cell's markers
    // carry a PLAIN BASE, which is exactly what the per-cell `.warpmarkers`
    // sidecar then writes and what a `'` load in place recalls. The markers
    // this act leaves UNTOUCHED — the disabled ones, the passes and the refs
    // — keep whatever they had, as they keep every other field.
    std::vector<GuiWarpMarker> cell = base;
    cell[owner_idx].tempo_inherits = false;
    cell[owner_idx].tempo_cents    = derived_base_tempo_cents;
    cell[owner_idx].tempo_scale.reset();
    cell[owner_idx].tempo_deviation_cents.clear();
    for (int i = owner_idx + 1; i < endpoint_idx; ++i) {
        if (effective_disabled(base, i)) continue;   // invisible to the act
        cell[i].tempo_inherits = true;
        cell[i].tempo_cents    = 100;   // inert default
        cell[i].tempo_scale.reset();    // inert: no typed scale
        cell[i].tempo_deviation_cents.clear();   // inert: a pass spells none
    }
    for (int i = 0; i < n; ++i) {
        if (i >= owner_idx && i < endpoint_idx) continue;   // the span
        if (effective_disabled(base, i)) continue;   // invisible to the act
        GuiWarpMarker& m = cell[i];
        if (m.tempo_inherits || !m.label_ref.empty()) continue;
        const double rescaled = std::nearbyint(
            static_cast<double>(m.tempo_cents) * new_cents /
            old_effective_cents);
        if (!std::isfinite(rescaled) ||
            rescaled < static_cast<double>(kTempoMinCents) ||
            rescaled > static_cast<double>(kTempoMaxCents)) {
            return std::nullopt;
        }
        m.tempo_cents = static_cast<int64_t>(rescaled);
        m.tempo_deviation_cents.clear();   // rescaled: a plain base (above)
    }
    return cell;
}

// -- Target-view entry validity predicate --------------------------------
//
// The single definition of "may this state enter target view", shared by
// the two entry surfaces: the keyboard S → T toggle
// (GuiInputHandler::switch_active_audio_view_to) and the load-time
// restore of active_audio_view=T from .settings (GuiFileLoader::load_file).
// If a keystroke entry would be blocked, a load restore is blocked
// identically — the predicate changes in one place or not at all.
//
// The walk: resolve_warp_markers_for_render over `markers` (the resolver
// normalizes ambiguous arrangements to tempo 1.00 — one stderr line per
// timestamp — so it never refuses an authored store), then
// build_warp_frame_map with `scale` (the whole-song map — trim is
// render-time, not view-time). Trim plays no part: crossed/equal bounds
// cannot rest (the commit and load crossed-resets), and an ambiguous trim at
// render time falls back to the full, untrimmed deliverable — so after the
// normalizing resolver, entry gates only on the tripwire-class build
// failures. On success the built map is returned so the toggle can reuse
// it for its viewport/playhead translation (no second build); on failure
// the first owner's error string is returned verbatim.
//
// A REFUSAL IS SILENT ON SCREEN, AND BOTH CALLERS REFUSE ALIKE (architect
// 2026-08-30). The gate STANDS — it is a silent-wrong guard: the preview must
// never receive a map the builder refuses — and it shows no message. The S/T
// switch (bare 1 / 2, the chrome's Source / Target pair, every caller
// composing the set-to form)
// stays in source view and prints ONE stderr line with the builder's own
// words, `warptempo_gui: Target view entry refused: <error>`, as the load
// restore does — one predicate, one answer, one sentence.
//
// WHY NO ON-SCREEN SURFACE EXISTS FOR IT, by ruling rather than by omission:
// the refusals here are UNREACHABLE FROM PROGRAM-WRITTEN INPUT. Loads are
// strict (an adversarial store hard-fails the load long before this walk),
// the resolver normalizes every ambiguous marker arrangement to tempo 1.00
// ahead of the build, and authored tempo is integer cents in [25, 400] — so
// the engine-metadata / non-positive-tempo-product class the builder refuses
// on cannot be authored. What would catch a builder/resolver disagreement is
// not a message here but the PREVIEW's own `Target render failed` card: the
// same map is rebuilt on the render road, where a failure is an event the
// user was not watching.
std::expected<std::vector<WarpFrameMapSegment>, std::string>
validate_target_view_entry(const std::vector<GuiWarpMarker>& markers,
                           double scale, int sample_rate, long total_frames);

// THE SEATED PINCH'S CLEAR, AND ITS DAMAGE — one body (2026-08-14: the pinch
// is one of the anchor stem's two producers; the stem's contract is at
// paint_strip_drag_anchor, paint_handler.cpp). It is a BODY for two reasons: (1) the EARLY RETURN makes
// the damage fire exactly ONCE per phase however often the clear is reached,
// and it is reached on every one-finger frame of the survivor's pan; (2) the
// damage is owed at all because a clear can land on a frame that APPLIES
// NOTHING and therefore rebuilds nothing — a survivor pan whose frame lands
// under a modal state (a prompt, the progress modal, the folder overlay, a
// dialog editor, a load: the body's per-frame refusal asks state
// alone, the gesture's surface decided once at its down, architect
// 2026-10-16) is exactly that frame, and it is the case the clear's own
// ordering rule already names (the clear leads apply_touch_nav_update's body,
// above the refusal). Full waveform-area damage, the discrete shape the mode
// edges spell.
//
// FREE, AND ON THE VIEW-STATE WRITERS RATHER THAN THE COMMANDS: the seat is an
// ACTIVE-DOMAIN song frame taken against a particular view, so A WRITE OF THE
// ACTIVE VIEW STATE KILLS IT. The one body cannot be a member of GuiActiveViews
// or GuiInputHandler because writers live in both, and in Undo and the file
// loader besides.
//
// THE MEMBERSHIP IS DERIVED FROM THE WRITES, NOT FROM THE COMMANDS, and this is
// the one place it is enumerated: a clear at the user commands alone misses
// the routes that reach a writer directly (the propagate paste, the undo
// restore, apply_settings_engine_and_prefs, which replaces S/T, W/P and A/B
// wholesale). So the rule
// sits at every site that assigns app.active_audio_view / active_markers_view /
// active_tab_view — grep those three names and this list is what comes back:
//   * GuiInputHandler::switch_active_audio_view_to — the S/T writer (the
//     Source / Target selectors, bare 1 / 2, bare `i`'s own
//     and the undo restore's tag; Shift+S and the
//     phase-reset propagate paste stay in their audio view),
//     below its own refusals.
//   * GuiActiveViews::switch_active_markers_view_to — the W/P writer, below
//     its same-mode refusal (the Warp / Phase Reset selectors, bare 3 / 4,
//     through select_active_markers_view, the Shift+S
//     crossing and the phase-reset
//     propagate paste, which reach this helper direct, and
//     Undo's column restore).
//   * GuiActiveViews::switch_active_tab_view_to — the A/B writer (the tab
//     pair's bare 5 / 6 and every other tab switch, Undo's cross-tab
//     restore).
//   * apply_settings_engine_and_prefs (file_loader.cpp) — all three fields at
//     once, the source load's alone (a load in place writes no
//     view state). It takes a
//     Viewport for this and for nothing else; its VALUES-ONLY contract is
//     otherwise intact, the clear being a lifecycle end rather than a side
//     effect the caller could time differently.
// load_file's own two direct writes (the pre-parse 'W' reset and the forced 'S'
// of a failed target-view restore) need no call of their own: it runs the
// routine above in the same body, and it is invoked once from the startup tick,
// before any input exists.
// THE COMMAND WRAPPERS DO NOT SPELL IT — the tab switch keeps its call because it IS
// the writer, while select_active_markers_view has no call of its own
// to the writer it delegates to, so there is ONE spelling of the rule per
// write.
// The four view selectors, the chrome's view pairs and its tab pair
// (bare 5 / 6, architect 2026-11-24) compose those writers and inherit it.
//
// WHICH HALF IS CORRECTNESS AND WHICH IS THE FRESH-GRIP RULE, said plainly
// because the two read alike at the call site: an S/T write CHANGES WHAT THE
// NUMBER MEANS — the anchor is a song frame in the ACTIVE domain, so a SOURCE
// frame would go on being zoomed about as a TARGET one — and there the clear is
// a CORRECTNESS need. A W/P or A/B write leaves the stored number
// arithmetically valid (A/B restores another band, which moves the view under
// the anchor; W/P moves neither domain nor viewport), so there the clear is the
// FRESH-GRIP rule: a view switch replaces the view the fingers grabbed. Both are
// wanted, and one rule at every writer is worth more than a per-site judgment —
// but a reader should know which is which.
//
// REACHABILITY, so none of this reads as theoretical: a two-finger frame under a
// MODAL returns at apply_touch_nav_update's state refusal WITHOUT
// clearing anything (the only per-frame clear is the one-finger arm), so a
// seated pinch survives a whole modal editor session and resumes when the modal
// closes — so a seat can outlive the frames that would have re-seated it, and
// only the writers' clear keeps it from meeting a view it was not taken in.
//
// AND THE TEMPTING FIX IS THE WRONG ONE, recorded here so it is not tried: DO
// NOT add touch navigation to any_pointer_gesture_active to make the above
// "impossible". apply_touch_nav_update's per-frame state refusal READS that
// predicate — a live pinch would refuse itself into a
// dead gesture.
//
// A live pinch simply re-seats on its next frame, which is the same fresh grip
// an upgrade takes.
// Its two non-writer callers: the touch nav body's top (any
// frame whose meaning is not the seat's — a pan frame, or a zoom of the other
// kind) and end_touch_nav (every end of the gesture but the pen's lift with
// its side button held, which RETAINS a one-finger seat instead; the retained
// seat's own clear is release_pen_zoom_anchor, through this). THE
// FIRST OF THOSE IS REACHED AT THE DOWNGRADE ITSELF, and by construction rather
// than by luck: the core delivers ONE single-finger frame at the two-to-one
// transition even when both of its deltas are no-ops (the no-op exemption at
// set_touch_nav_hooks' update contract, input_core.h), so a survivor that never
// moves still kills the pivot and erases the stem on the frame the pinch ended,
// and no later upgrade can inherit it.
void clear_touch_zoom_seat(AppState& app, Viewport& viewport);

// LAND the playhead exactly onto marker `hit` of the ACTIVE column with NO
// viewport move (the two-step placement basis source_frame_to_active_domain then
// clamp_playhead_to_live_domain, a direct cursor write). It touches no
// selection. IT ENDS THE A/B AUDITION: this is one of the playhead
// movement owners (the inventory is at GuiAuditionSequence, app_state.h), and
// the end is no caller's to spell — the rule and its exemptions live at
// Viewport::move_playhead_to's definition (viewport.cpp). Read-only allowed.
// Definition in
// input_pointer.cpp, whose comment is the AUTHORITATIVE statement of the
// marker-lane-owns-the-playhead rule and the one
// enumeration of the landing sites — do not restate either here.
void land_playhead_on_marker(AppState& app, const GuiAudio& audio,
                             Viewport& viewport, int hit);

// THE SAME LAND WITHOUT THE AUDITION END — the non-movement entry point for
// the two
// callers whose write is a RESEAT rather than a movement: the S/T flip's
// re-express of a focus the playhead rests on (a translation) and the
// coincidence auto-select's provable no-op. Both are argued at the definition
// (input_pointer.cpp); a third caller needs an argument of its own, and the
// answer is never a flag on the land. The `h` view's item re-expressed by
// the same flip takes the frame-shaped twin below
// (reseat_playhead_on_domain_frame).
void reseat_playhead_on_marker(AppState& app, const GuiAudio& audio,
                               Viewport& viewport, int hit);

// The same land with the store lookup and the forward map taken off the front:
// place the playhead on a DISPLAYED-DOMAIN frame directly, through the
// identical clamp, the identical damage and the identical audition end. It
// exists for the callers holding a frame that belongs to no store entry — the
// `h` history mode's diff flags, whose removed lines name frames the session no
// longer has, each item landing on its one frame mapped once
// (history_diff_flag_landing_domain_frame, app_state.h) — and
// land_playhead_on_marker shares its write, so the marker route and the frame
// route cannot drift. Same contract otherwise: playhead write plus the movement
// owner's audition end, no selection, read-only allowed.
void land_playhead_on_domain_frame(AppState& app, const GuiAudio& audio,
                                   Viewport& viewport, int64_t domain_frame);

// THE SAME DOMAIN LAND WITHOUT THE AUDITION END — the frame-shaped twin of
// reseat_playhead_on_marker, for ONE caller: the S/T flip's re-express of
// the `h` view's focused item (switch_active_audio_view_to; architect
// 2026-12-07), a translation of the item's one frame into the arriving
// domain, not a movement. Argued at the definition (input_pointer.cpp).
void reseat_playhead_on_domain_frame(AppState& app, const GuiAudio& audio,
                                     Viewport& viewport, int64_t domain_frame);

// COINCIDENCE AUTO-SELECT — the entry counterpart of the never-park rule
// (architect 2026-07-29): the selection is never stashed, so an ENTRY re-acquires
// it from the playhead instead of from memory. Scans the ACTIVE column's store in
// order and SINGLE-SELECTS the first marker whose land value is EXACTLY the
// resting playhead. Definition in input_pointer.cpp, beside the land whose
// formula it reuses; that comment states the rule, the exactness, and the
// first-in-store tie-break.
// THE RULE'S ROAD IS THE SEAT AT EVERY ACT'S END
// (GuiInputHandler::settle_selection_on_playhead, below in the struct;
// architect 2026-12-17): where the act changed the lane shown or the picture
// and ended with nothing selected — a load, a restore selecting nothing (an
// undo's or a redo's step, a walk to an end, a Load in Place), the `h`
// view's exit, a switch, a store edit. TWO EARLY CALLS ask the same answer
// mid-act, each for a reader the act's end comes too late for:
//   * THE A / B TAB SWITCH's entry (switch_active_tab_view_to,
//     active_views.cpp): the walk keys' paired marches step from the focus it
//     seats and their refusal predicts it (march_refusing_tab, app_state.h),
//     and the A / B audition's Center lands on it;
//   * THE W / P COLUMN ENTRY's (select_active_markers_view, active_views.cpp):
//     inside the `h` view, where the seat selects nothing, it seats the
//     hidden live selection the view's later S/T switch and its exit read.
// No match leaves the selection exactly as the caller left it — each early
// caller clears first, and the seat calls only on an empty selection, so
// that means empty. The seat at an act's end that made an early call finds
// a selection standing or none to find, so the two agree.
void auto_select_marker_at_playhead(AppState& app, const GuiAudio& audio,
                                    Selection& selection, Viewport& viewport);

// THE `h` VIEW'S COINCIDENCE AUTO-SELECT (architect 2026-12-07: "the history
// view takes the coincidence into account") — the main page's rule above
// re-expressed over the view's own list: the first item of
// app.history_mode.flags whose landing a tap would seat
// (clamp_playhead_to_live_domain of history_diff_flag_landing_domain_frame,
// app_state.h) IS the resting playhead becomes the view's focus with an empty
// set, the state a plain tap on it leaves (GuiInputHandler::
// focus_history_diff_flag). No match leaves the pair empty. `carried` is
// THE ITEM A SOURCE / TARGET SWITCH CARRIES (architect 2026-12-07): the
// index the view's focus held before the switch, -1 at every other edge;
// where that item stands on the playhead it is the one seated, ahead of the
// stack's first. Definition in
// input_pointer.cpp, beside its twin, which states the rule, the exactness
// and the first-of-a-stack tie-break; THE EDGES, each calling it once the
// arriving list stands and after its own clear of the pair: the entry
// (open_history_mode_fresh), each step of the walk (handle_history_mode_key's
// `,` / `.` arm) and each walk-or-reading switch (set_history_delta), each
// after its republish_history_lane_now; the view switches of both axes, at
// the four selectors' arm after its flush (on_key, input_handler.cpp: the
// view's one road into switch_active_audio_view_to and
// GuiActiveViews::select_active_markers_view; the Source / Target pair
// hands `carried`, the switch having landed the playhead on that item);
// and the A / B tab switch, at
// the tab pair's arm after its flush (handle_tab_switch_keys: the view's one
// road into switch_active_tab_view_to, whose clear of the pair is the
// switch's own). The exit is not one: its rule is the live column's
// (GuiInputHandler::close_history_mode).
void auto_select_history_item_at_playhead(AppState& app, const GuiAudio& audio,
                                          Viewport& viewport, int carried = -1);

// Frame an ACTIVE-domain span [lo, hi] into the viewport: compute the margined
// fit level (effective_max_zoom_level's formula over the span, clamped
// [effective_min_zoom_level, effective ceiling]) and CENTER the span in the window, then apply
// through Viewport::apply_zoom_to_start (pre-clamps the level, funnels through
// clamp_viewport_start, keeps the idempotent current-vs-target no-op, kicks one
// sync render). `margin` fits the span's MARGINED WINDOW — at most
// kViewportEdgeMarginFraction of the WINDOW of empty space a side, a side on
// the song's wall handing nothing to the other (edge_margined_window_frames,
// app_state.h; architect 2026-11-21) — for the trim / group cases;
// the whole-song case passes margin=false. The fit level is fit_zoom_level's
// ceil-to-sixteenths solve, and the centering formula places the bare span's
// midpoint in the PAINTED window at that level (W·q_t, q_t on the
// sixteenth-frame grid), the walls resting a span by them; only the final
// start is rounded, the viewport grid being clamp_viewport_start's. A
// floor-saturated span rests CENTERED, or on the wall it is near. Shared by
// run_span_framing_command (both arms) and the cannot-fit arm of
// show_subject_places below (on a false verdict from the landing
// owner Viewport::land_subject, whose fit test guarantees that arm only ever
// zooms out). Definition in input_handler.cpp.
void frame_span_into_view(AppState& app, const GuiAudio& audio,
                          Viewport& viewport, int64_t lo, int64_t hi,
                          bool margin);

// A SUBJECT OF SEVERAL PLACES BROUGHT ON SCREEN — THE GROUP'S CAMERA, ONE
// BODY (architect 2026-12-30: "Couldn't we just make a simpler rule that
// everything centers the subject also? ... centering is subject based";
// A GROUP IS ONE SUBJECT, "Number 6, correct"). `source_frames` are the
// subject's places as AUTHORED SOURCE FRAMES, one or several, of markers
// that stand or of markers an act has just removed; the range is their
// [earliest, latest] extent in the ACTIVE DOMAIN, each through the land's own
// formula (clamp_playhead_to_live_domain(source_frame_to_active_domain(...)),
// under the map as it stands at the call), and THE CAMERA IS THE LANDING
// OWNER'S RESTORE OVER IT (Viewport::land_subject, LandingKind::Restore):
// wholly on screen, nothing moves; else centered on its midpoint at the zoom
// standing; and where the range with its edge margin cannot fit, the span
// framer's margin arm above, which only ever zooms out. One place always
// fits. An empty list is no subject and does nothing. IT WRITES NO PLAYHEAD,
// NO SELECTION AND NO HOLD of its own (a camera it moves puts a standing
// hold out at the chokepoint, as any does). ITS CALLERS, THE ONE ENUMERATION:
// land_and_frame_active_markers (a restore's group and the phase-reset
// pastes' changed set, below), reland_written_group (an edit over a group,
// below), the two deletes, each over the places it emptied
// (GuiWarpMarkersOps::delete_selected_body,
// GuiPhaseResetMarkersOps::delete_selected_phase_reset), and the restore's
// visual tail's empty arm, over the places a restore emptied
// (Undo::restore_visual_tail). Definition in input_handler.cpp.
void show_subject_places(AppState& app, const GuiAudio& audio,
                         Viewport& viewport,
                         const std::vector<int64_t>& source_frames);

// AN EDIT OVER A GROUP RE-LANDS (architect 2026-12-30, A GROUP IS ONE
// SUBJECT: an edit that writes on two markers or more lands its camera as
// the group's restore does). `rows` are the rows of the ACTIVE column's
// store the edit wrote, two or more (a caller whose one row is the focus
// keeps the singleton's re-land,
// Viewport::reseat_playhead_on_written_focus) — or ONE ROW THAT IS NOT THE
// FOCUS, the tie toggle's alone, whose rows are the ones it wrote and not
// the selection: that one place found off screen is centered. THE
// PLAYHEAD, THE SELECTION, THE FOCUS AND THE HOLD ARE THE EDIT'S OWN, AS A
// SINGLETON'S: the cursor is written the focus's image under the map as
// written, the hold out where that image moved
// (Viewport::translate_playhead_on_written_focus; a selection resting
// without a focus skips the write) — with no keep-visible. THE CAMERA ALONE
// IS THE RESTORE'S, over the rows' range as the write left it
// (show_subject_places, above). AND A CAMERA IT MOVES IS A SUBJECT FOUND OFF
// SCREEN (GuiCameraFlight::found_write): under a held key's run that landing
// is a tap's flight on the spring, never the run's pace (canvas_scroll.h's A
// RUN'S STEP PACES ITS CAMERA). ITS CALLERS, THE ONE ENUMERATION: Disable
// and its hold on the warp column (GuiWarpMarkersOps::toggle_disabled_body,
// the hold's rows the references it wrote with the selection), Toggle
// Inherit (toggle_inherits), the tempo step's group arm
// (warp_tempo_write_tail), the phase reset's Disable
// (GuiPhaseResetMarkersOps::toggle_phase_reset_disabled), the label paste
// (GuiFlagEditor::payload_commit_tail) and the tie toggle
// (GuiInputHandler::run_iter_tie_toggle, over every marker it tied or
// untied). Definition in input_handler.cpp.
void reland_written_group(AppState& app, const GuiAudio& audio,
                          Viewport& viewport, const std::vector<int>& rows);

// LAND ON AND FRAME A SET OF THE ACTIVE COLUMN'S MARKERS — the group visual
// language's one body, the group undo / redo restore's and the phase-reset
// pastes' alike (architect 2026-11-17: "Paste phase reset state should
// zoom to show affected markers if they don't fit on screen. Make sure paste
// phase reset also does this"): the hold posture dropped (a group framing is
// not a hold), the
// playhead landed on the set's earliest member (land_playhead_on_marker), and
// the set's [earliest, latest] ACTIVE-DOMAIN extent, each member through the
// land's own formula, brought on screen by THE GROUP'S CAMERA
// (show_subject_places, above: the landing owner's Restore,
// Viewport::land_subject — wholly on screen moves nothing, and a range not
// wholly on screen that fits is centered at the current zoom —, and, when the
// range plus the
// edge margin cannot fit, the span framer's margin arm, which only
// ever zooms out). A one-member set is its marker's cursor, which always fits:
// on screen nothing moves, off screen it is centered, the zoom untouched. An
// empty set does nothing at all. `indices` name rows of the ACTIVE column's
// store (active_marker_count / active_marker_time_frame), so the caller has
// settled the column first. `emptied` ARE PLACES THE ACT EMPTIED BESIDE THE
// SET, authored source frames of the same column, AND THEY JOIN THE RANGE THE
// CAMERA SHOWS (architect 2026-12-30: a marker a restore removed cannot be
// selected, so its place is shown with the survivors selected); a caller
// that removed nothing passes none. ITS CALLERS: the restore's visual tail's
// group arm (Undo::restore_visual_tail, undo.cpp, over the restored
// selection and the places the restore emptied: an undo's, a redo's, a held
// one's, a Load in Place's and a Revert Selection's) and the phase-reset
// pastes' landing (PhaseResetPropagate::land_paste_in_phase_reset_view, over
// the resets the paste changed, after its column switch and selection).
// Definition in input_handler.cpp.
void land_and_frame_active_markers(AppState& app, const GuiAudio& audio,
                                   Viewport& viewport,
                                   const std::set<int>& indices,
                                   const std::vector<int64_t>& emptied);

// THE `h` HISTORY MODE'S PURE KEY PREDICATES (bodies in
// input_key_dispatch.cpp, beside the mode's other keyboard work; the mode itself
// is stated at AppState::HistoryMode). They are free rather than members because
// each has a SECOND reader that holds no press and no handler: the roster's
// mode-scoped grey (history_mode_disables_button, input_pointer.cpp, read
// into the KEYS section) asks them about a table of chords.
//   * history_mode_owns_key — the mode's own keys: bare `h` (the toggle), bare
//     `u` (the CUMULATIVE reading's toggle, 2026-08-08), bare `,` / `.` (the
//     walk), bare Tab / Shift+Tab (the diff-flag cycle, its
//     camera the landing owner's, Viewport::land_subject),
//     Ctrl+Tab / Ctrl+Shift+Tab (the PAIRED MARCHES' chords, claimed to be
//     consumed as nothing, no march running in the view, architect
//     2026-11-24 — the one ctrl-carrying family), bare `g` (the WALK toggle over the two
//     sources, the WALK LAMP's chord, 2026-08-18), bare and shifted
//     Home / End (the shifted pair, 2026-10-24), bare `c` and bare
//     Left / Right (the playhead step,
//     2026-09-26, the marker lane's press refused over a focused diff
//     flag). The definition carries the
//     derivation. handle_history_mode_key consumes exactly these, which
//     is why a key's published state has to ask this first.
//   * history_mode_key_blocked — the allowlist, read_only_key_blocked's
//     shape: true when the chord is not admitted while the mode stands, its
//     one reader the keys' grey (architect 2026-10-30: no refused chord can
//     arrive, so on_key keeps no gate on it). Its admitted membership is
//     enumerated at the definition.
//
// THE SECOND TAKES THE WHOLE AppState, THE FIRST TAKES NOTHING BUT THE PRESS,
// and the asymmetry is the membership's own: the mode's keys are a fixed keymap,
// while TWO allowlist admissions are conditional on state they are asked about
// — the revert act's, on a subject standing on a
// writable tab (history_revert_actionable — a selected diff flag, else the
// focused one, and the lock), and the
// load-in-place's, on the active walk carrying a member. THE COMMIT ACT'S
// CHORD CARRIES NO TERM (architect 2026-09-01: a gate's membership test is the
// CHORD'S ALONE): the chord, Ctrl+Shift+S, is admitted as vocabulary and
// run_publish_chord answers the GitHub status, with the Save button's grey
// reading history_checkpoint_actionable at its own arm. Both
// readers hand it the
// same `app` and neither restates a term of it, which is what
// keeps the chord and the key's grey one decision — FOR THE REVERT ACT TOO
// (2026-08-30, the truthful-buttons ruling): the same admission greys the
// button (the record is at the companions' arm in app_state.h).
// It takes the whole AppState for the revert admission's lock.
bool history_mode_owns_key(GuiKey key, GuiInputState mods);
bool history_mode_key_blocked(GuiKey key, GuiInputState mods,
                              const AppState& app);

// Source-view read-only allowlist. Returns true if key+mods is NOT on the
// allowlist of navigation / playback / zoom / view-switch / close-prompt /
// band / save / render keys honored in a read-only source tab — i.e. should
// be dropped.
// READ-ONLY PROTECTS THE AUTHORED MUSICAL CONTENT — the two marker stores
// and the engine settings — AND NOTHING ELSE (architect 2026-08-07); the
// definition carries the ruling, and it is the model's ONE authoritative home.
// Authoring-mutation chords (Delete, undo/redo, the propagate's two pastes,
// `i`, `'`) are blocked here at the gate, while Ctrl+S, the two render
// chords (the Render key's tap and hold, handle_render_dispatch_keys' table),
// Reset Trim (Shift+T) and the propagate's copy (bare P, architect
// 2026-11-17) are ADMITTED — a save writes the state the tab already
// holds, a render reads it, trim is band and a copy fills the clipboard
// alone — and so is `;`, the settings page (2026-10-28) and the editor
// its rows open: the lock governs the keys, not the editor (architect
// 2026-09-04), and no key the editor writes is one a lock protects (the
// piece's four typed keys left, 2026-12-09).
// One entry is
// STATE-DEPENDENT: the horizontal arrows are admitted as navigation
// only while playhead_in_marker_lane is false, since in the marker lane the
// same press authors — the lane decides (the horizontal pair binds bare
// only, so no modifier enters the decision).
// A free function over the AppState (it reads nothing else), so a key's
// enabled predicate can ask it (authoring_lock_drops_chord's readers).
bool read_only_key_blocked(const AppState& app, GuiKey key, GuiInputState mods);

// THE ITERATION LOCK'S ALLOWLIST — the same gate for the other reason
// (architect 2026-09-10). Returns true if key+mods should be dropped while
// GRID ITERATIONS stands; the gate asks both lists, the two locks
// composing on a locked tab reached by a switch under the lamp
// (authoring_locked, app_state.h, 2026-10-13). It is written as
// read_only_key_blocked's answer plus its own deltas rather than as a
// second copy of that list, and both deltas are stated at the definition.
// Input routing like it, judging no data; the composed predicate
// authoring_locked (app_state.h) and its card authoring_lock_card
// (notifications.h) add no class.
bool iteration_lock_key_blocked(const AppState& app, GuiKey key,
                                GuiInputState mods);

// THE AUTHORING LOCK'S CARD-FREE VERDICT — the active tab's read-only list or
// the lit iteration lamp's; the readers are at the definition.
bool authoring_lock_drops_chord(const AppState& app, GuiKey key,
                                GuiInputState mods);

// THE TRIM SETTERS AND THE SELECTION (architect 2026-12-17: the trim
// setters' deselect is retired): A TRIM SETTER LEAVES EVERY SELECTION
// ALONE — the markers' and a trim flag's (AppState::trim_flag_selected) —
// as it leaves the playhead (input_trim.cpp's head). Setting the trim
// writes the trim and nothing else of the lane: a marker selected, the
// playhead on it, stays selected under a sweep or a preset's apply, so the
// playhead never stands on its marker unselected for a trim write. NO SYNC
// binds the trim to another state (architect 2026-07-30): there is one
// state, the trim, which the sweep writes directly and nothing is published
// into anything (the contract is at RegionDragState, app_state.h).
//
// THE SETTER CLASS IS DEFINED BY WHAT A ROUTE DOES: a route is a SETTER iff a
// USER COMMAND runs it and, past that route's own refusals, it WRITES A BOUND of
// the LIVE tab's trim window and claims a window — TWO routes:
//   * THE SWEEP (write_trim_from_sweep), whose PLAYBACK STOP fires at its
//     first accepted write, idempotently across the gesture's later events
//     (2026-07-30; the stop rule is at stop_playback_if_playing's
//     declaration, playback_lifecycle.h), and whose release runs the shared
//     commit tail (commit_trim_mutation);
//   * the trim presets list's apply (trim_presets_apply,
//     input_key_dispatch.cpp), both bounds at once and the commit tail run
//     once, a pair the tab already holds writing nothing.
// Each acts PAST ITS OWN REFUSALS: degenerate geometry and a sweep event
// that moved no bound write no bound, stop nothing and run no tail.
// Read-only refuses none of them (trim is band, 2026-08-07).
// THE NON-SETTER IS EXACTLY ONE ROUTE: Shift+T, PRESETS' hold, the dedicated
// trim MAXIMIZER, which widens the window to the whole song rather than
// claiming one, with its own tail (handle_trim_clear_both). Everything else
// that touches a trim bound is not a command in this sense: auto_clear_crossed_trim
// is a shared commit tail every setter already runs inside its own body, and the
// ENTRY / RESTORE routes (file load, the tab switch's band pull, the settings-file
// tab-band pull) install a trim wholesale. A load in place installs no trim at
// all, trim having no undo and the act writing only what its undo entry
// restores.
// A TRIM FLAG'S DRAG IS THE ONE OTHER ROUTE AND NO SETTER (architect
// 2026-12-03; AppState::trim_flag_selected): it moves one bound of a trim
// the flag's own press selected, and it moves the playhead
// (input_trim.cpp's head).

// -- GuiInputHandler ----------------------------------------------------
//
// The batch render runner lives on this struct as private helper methods
// (start_render_batch and the ActiveBatch lifecycle), driven by the iteration
// and BPM sweeps; ActiveBatch is a nested type on the struct.
struct GuiInputHandler {
    AppState&                app;
    const GuiAudio&          audio;
    GuiPlatform&             gui;
    GuiPlayback&             playback;
    Viewport&                viewport;
    Selection&               selection;
    Undo&                    undo;
    GuiWarpMarkersOps&       warpops;
    GuiPhaseResetMarkersOps& phase_resets;
    MarkerDragOps&           marker_drag;
    // THE VALUE DRAG (2026-09-10), the marker drag's sibling — and OWNED HERE
    // rather than passed in, which is the one place it parts from its
    // neighbour above: it holds exactly five of this handler's own references
    // and has no consumer outside this file, so main.cpp has nothing to say
    // about it. Its readers are the three pointer sites the marker drag's own
    // are — the threshold crossing, the motion arm and the two end roads
    // (release and finalize_active_drags) — all in input_pointer.cpp.
    ValueDragOps             value_drag;
    // THE TEMPO DRAG (architect 2026-12-24; tempo_drag.h's head owns the
    // rule), the flag's third drag, OWNED HERE as the value drag above is
    // and for its reason: five of this handler's own references and no
    // consumer outside input_pointer.cpp, where its readers are its
    // siblings' — the threshold crossing, the motion arm and the two end
    // roads (the release and finalize_active_drags).
    TempoDragOps             tempo_drag;
    GuiFlagEditor&           flag_editor;
    GuiRendersDir&           renders_dir;
    GuiActiveViews&          active_views;
    // THE A/B AUDITION (2026-08-26). ONE reader here: on_key's Shift+Space
    // arm, which calls its start; the advance is the tick's (main.cpp).
    GuiAbAudition&           ab_audition;
    // THE RENDER PLAYER (2026-08-28). Its readers here: the two KEY openers'
    // arms (bare `l` in handle_mode_keys, bare `'` in on_key — one chrome
    // key behind them, Play Renders), the player's
    // own key router (route_render_player_key), the OverlayAct and Scrub
    // doors (on_ui_command), the load road, and the key's hold's answer
    // (confirm_batch_folders_delete: the one removal and the remembered
    // bits' refresh, the player down); the tick is main.cpp's.
    GuiRenderPlayer&         render_player;
    // THE SCORE VIEWER (2026-10-26, score_viewer.h): wired in main.cpp after
    // both are constructed (the prompt's back-pointer shape, so the long
    // constructor stays as it is); never null while the GUI runs. Its
    // readers: the SCORE key's dispatch arm, the viewer's own key router
    // (route_score_viewer_key), the OverlayAct and Scrub doors
    // (on_ui_command) and the prompt's two answers through the forwarders
    // below.
    GuiScoreViewer*          score_viewer = nullptr;
    // THE NOTIFICATION CARDS (2026-08-29). Its readers here: every producer
    // that answers a user's act with a sentence (the load-in-place refusals,
    // the picker's, the checkpoint verdicts, the propagate
    // pastes' stops, the revert's wall) calls notify; the CardDismiss door
    // (on_ui_command) calls dismiss; the tick is main.cpp's.
    GuiNotifications&        notifications;
    PhaseResetPropagate&     phase_reset_propagate;
    GuiAsyncRenderer&        async_renderer;
    // The checkpoint act's background worker (2026-08-07). ONE user:
    // run_history_commit, which dispatches the captured job onto it; the
    // completion comes back through main.cpp's eventfd wiring into
    // on_history_checkpoint_complete.
    GuiHistoryCommitWorker&  history_commit_worker;
    // THE HISTORY WALK'S PREFETCH STORE (2026-08-07). The `h` visit BINDS to
    // it (GuiHistoryDiff::init) instead of running git itself, and this handler
    // owns the kickers' one funnel — kick_history_prefetch, whose definition
    // carries their inventory and the proof that none of them can fire with a
    // visit standing.
    GuiHistoryPrefetch&      history_prefetch;
    GuiPlaybackLifecycle&    playback_lifecycle;
    GuiSaveOps&              save_ops;
    GuiPrompt&               prompt;
    GuiSettingsEditor&       settings_editor;
    GuiTargetRender&         target_render;
    GuiPaintHandler&         paint_handler;

    GuiInputHandler(AppState&                app_,
                    const GuiAudio&          audio_,
                    GuiPlatform&             gui_,
                    GuiPlayback&             playback_,
                    Viewport&                viewport_,
                    Selection&               selection_,
                    Undo&                    undo_,
                    GuiWarpMarkersOps&       warpops_,
                    GuiPhaseResetMarkersOps& phase_resets_,
                    MarkerDragOps&           marker_drag_,
                    GuiFlagEditor&           flag_editor_,
                    GuiRendersDir&           renders_dir_,
                    GuiActiveViews&          active_views_,
                    GuiAbAudition&           ab_audition_,
                    GuiRenderPlayer&         render_player_,
                    GuiNotifications&        notifications_,
                    PhaseResetPropagate&     phase_reset_propagate_,
                    GuiAsyncRenderer&        async_renderer_,
                    GuiHistoryCommitWorker&  history_commit_worker_,
                    GuiHistoryPrefetch&      history_prefetch_,
                    GuiPlaybackLifecycle&    playback_lifecycle_,
                    GuiSaveOps&              save_ops_,
                    GuiPrompt&               prompt_,
                    GuiSettingsEditor&       settings_editor_,
                    GuiTargetRender&         target_render_,
                    GuiPaintHandler&         paint_handler_)
        : app(app_),
          audio(audio_),
          gui(gui_),
          playback(playback_),
          viewport(viewport_),
          selection(selection_),
          undo(undo_),
          warpops(warpops_),
          phase_resets(phase_resets_),
          marker_drag(marker_drag_),
          // Built from the CONSTRUCTOR'S OWN PARAMETERS, never from the
          // members beside it: a reference member initialised from another
          // member depends on declaration order, and this one must not.
          value_drag(app_, audio_, viewport_, undo_, target_render_),
          tempo_drag(app_, audio_, viewport_, undo_, target_render_),
          flag_editor(flag_editor_),
          renders_dir(renders_dir_),
          active_views(active_views_),
          ab_audition(ab_audition_),
          render_player(render_player_),
          notifications(notifications_),
          phase_reset_propagate(phase_reset_propagate_),
          async_renderer(async_renderer_),
          history_commit_worker(history_commit_worker_),
          history_prefetch(history_prefetch_),
          playback_lifecycle(playback_lifecycle_),
          save_ops(save_ops_),
          prompt(prompt_),
          settings_editor(settings_editor_),
          target_render(target_render_),
          paint_handler(paint_handler_) {
        // The worker-idle pump lives on GuiTargetRender (every completion
        // path funnels through maybe_dispatch_pending) while the parked
        // archival command's dispatch machinery lives here. Bridge them:
        // the pump offers each idle beat to the archival slot first
        // through this hook.
        target_render.dispatch_pending_archival =
            [this] { return dispatch_pending_archival_command(); };
    }

    // The settings editor funnels each row's commit into the SAME live act
    // the key's other door uses; those acts are private methods here
    // (the device keys' apply_*); the friendship lets
    // the editor reach them through its back-pointer without a parallel
    // writer.
    friend struct GuiSettingsEditor;
    // THE UNDO RESTORE, for the S/T chokepoint's set-to spelling,
    // switch_active_audio_view_to (2026-08-28): an undo
    // entry records the S/T view beside the tab and the column, and the restore
    // hands each axis to its own owner — the other two live on GuiActiveViews,
    // which Undo holds outright, and this one lives here.
    friend struct Undo;

    // KEYBOARD COMMANDS ACT AT THE PRESS. This is the one ranked key
    // dispatch, and ITS PRODUCERS ARE TWO (architect 2026-10-30; the closed
    // ruling at platform_android.cpp's key arm): THE ROSTER, whose chords
    // the pointer synthesizes through this same body so every gate applies
    // to them identically — the Material key's tap (ui_key_tap) — a
    // chord reachable iff a roster row spells its key and its admissions
    // grant the modifier (the long press Shift alone; the S Pen's barrel is
    // no modifier on any key, 2026-11-08); and THE CHROME'S EDITOR
    // COMMANDS (input_ui_commands.cpp), whose Enter and Esc
    // reach the same body (a question's Answer goes to
    // GuiPrompt::activate_response and never here). Its boundaries each
    // live at their own homes: the editors' modality
    // (route_modal_editor_key) and strict modifier validation (stated in
    // full below). A REPEATING KEY'S RUN (architect 2026-12-11;
    // redesign_button_repeats) reaches it as ordinary taps (ui_key_tap),
    // its preview's render waiting for the release (GuiTargetRender's THE
    // HELD KEY'S RUN).
    //
    // THE TIMING DOCTRINE, WHOLE — three clauses, and every control classifies
    // ONCE and keeps ONE timing everywhere it is operated:
    //   * ICONS ARE UP (the kdenlive button rule): a Material key acts on
    //     the system's click, which Android delivers at the lift, whoever
    //     operates it — the pen or the finger; its hold is the system's long
    //     click, fired at the system's delay with the pointer still down
    //     (GuiUiCommand::kHeld; architect 2026-11-29, "yes, accept the
    //     stock").
    //   * HOTKEYS ARE DOWN, and the reason is the architect's (2026-08-16): a
    //     played command binds to the press because THE PRESS IS THE INSTANT
    //     THE HAND CAN CONTROL — "on the warp side, a lot of the timing has to
    //     do with how quickly I press the space key"; a lift's latency varies
    //     in a way the press's does not, so acting at it spends accuracy for
    //     consistency, and on the warp side accuracy is the product.
    //   * CONTENT ACTS THE MOMENT ITS IDENTITY IS CERTAIN (2026-08-17): at the
    //     press where the press can only mean one thing (a flag click, every
    //     double-click's second press), at the motionless release only where
    //     the same press arms a drag whose reading genuinely differs (the
    //     navigation surface's click, the placement lanes). Deferring
    //     content for PARITY with the icons is the over-generalization this
    //     clause exists to refuse.
    // "ICONS ARE UP, HOTKEYS ARE DOWN. NO DISAGREEMENT." A key command at
    // the release is closed (closed_questions.md).
    //
    // STRICT MODIFIER VALIDATION (architect 2026-07-28, project-wide, the
    // pointer included): a modifier combination with no explicit binding is a
    // CONSUMED NO-OP, uniformly. Space is bare-exact at its one owner
    // (is_play_pause_key, shared with the read-only allowlist), the editors'
    // session keys (Escape / Return) bare-exact and their clipboard chords
    // (C / V) ctrl-exact, their BackSpace bare-exact. TWO FAMILIES ARE
    // DELIBERATELY NOT TIGHTENED because the modifier is a real binding
    // there: is_tab_cycle (Shift+Tab is the reverse walk) and Ctrl+Z (shift
    // selects redo). Printable
    // insertion keeps shift and excludes ctrl and alt. AN UNBOUND COMBINATION
    // SAYS NOTHING (architect 2026-08-30): every other refusal answers, so a
    // press with no card and no change can only be unbound — the gates ask
    // chord_is_bound (gui_input.h) before they speak. The strictness is asked
    // AT THE PRESS against the delivered chord and is the key path's only
    // modifier refusal; modifiers-at-the-press is an ARMED-ACT rule
    // (the canvas's deferred clicks), and a continuous
    // viewport gesture reading ctrl live is outside its scope, not an
    // exception to it.
    void on_key(GuiKey key, GuiInputState mods);
    // THE A/B AUDITION IS HANDS-OFF (architect 2026-10-28, "pretty much any
    // interaction with gui should kill it"): a standing act
    // (audition_sequence_standing) ends at ANY PRESS ON THE WINDOW, ahead of
    // the press's own dispatch, through THE ONE STOP BODY
    // (GuiPlaybackLifecycle::stop_playback_if_playing — clearing owner (1) at
    // GuiAuditionSequence, app_state.h; each entry below is a CALLER of it,
    // not a fifth owner). No card: it is a user press, not a lost device, and
    // the tab stays where the act had it (the interruption rule,
    // ab_audition.h). So no press can do its own work under a standing act —
    // the lamps (Restrict, Magnification), zoom, pan and the
    // camera keys end it like everything else. A press in the sub-tick window between a play's
    // natural end and the tick that observes it finds the phase standing and
    // ends the act exactly as bare Space does there.
    // THE ENTRIES, whole (main.cpp's hook wiring and input_core.cpp's touch
    // roads), each calling this at its head:
    //   * on_key, directly after the double-click clear — for a BOUND chord
    //     (chord_is_bound: an unbound press is silent by its own rule and ends
    //     nothing; a bare modifier is no chord), EXCEPT BARE
    //     SPACE AND SHIFT+SPACE: their own dispatch FORKS on the standing act
    //     — bare Space reads `phase != Idle` as transport-live and takes its
    //     stop side (GuiPlaybackLifecycle::toggle_playback), Shift+Space
    //     routes into the stop body from GuiAbAudition::start (the toggle) —
    //     so they end it themselves, and ending it ahead of them would turn
    //     Space into a launch and Shift+Space into a restart. THE EXEMPT
    //     ROADS STOP ON EVERY PHASE (2026-10-28), OtherFirst waiting on an
    //     unrendered preview included: bare Space's target-preview readiness
    //     guard (on_key's play/pause arm) is a launch gate and yields to a
    //     standing act, and Shift+Space meets no gate ahead of start's stop.
    //     The roster's
    //     synthesized chords (a key's tap) pass here too, BEHIND THE KEY
    //     TAP'S DOOR, WHICH HAS ENDED THE ACT ALREADY for every key but
    //     Play (architect 2026-12-30, every key's press stops a live play:
    //     ui_key_tap's stop, the one stop body); Play's two chords are the
    //     excepted ones above. A PAIR MEMBER'S TAP SHOWN LIT (architect
    //     2026-12-01) is dropped at that door and ends nothing, so the
    //     audition goes on.
    //   * on_button_press, above every claim (the caught fling's swallow,
    //     the veils, the lanes') — every press on the canvas surface. The PLAY
    //     key is the chrome's: its tap reaches on_key as bare Space, or
    //     Shift+Space held, the two excepted chords above, through the roster
    //     entry. A touch resolved to the pointer — off the pan zone on
    //     contact, a tap on the waveform at its lift — arrives here as the
    //     platform's button press.
    //   * THE TWO TOUCH ROADS THAT DELIVER NO PRESS (input_core.cpp): a finger
    //     or the pen down on the waveform (the pan zone) opens a window that
    //     resolves to the phone-model PAN or the PINCH (apply_touch_nav_update,
    //     at its head — every frame asks, the first one ends the act) or to
    //     the ARMED TRIM SWEEP (begin_touch_region, at its head).
    // Not presses: pointer and pen motion (hover), key release, the
    // platform's close (its prompt is a modal, whose open stops), and the
    // car's head unit, whose own transport ends the act (its play through
    // owner (2), its stop through owner (1)).
    void end_audition_for_press();
    // THE POINTER'S THREE ENTRIES TAKE THE PLACE (GuiPointerPlace,
    // input_core.h; architect 2026-11-15, the no-grid arc): the real position
    // beside its containing pixel. Inside, a whole-edged box reads the ints
    // and every fractional box and every conversion into content is handed
    // the reals as its own parameters — no body reads a real place from a
    // member behind an int argument.
    // A press and a release carry their event's own time, ms (`event_ms`,
    // GuiInputCore::ButtonCallback): the double tap's stamps.
    void on_button_press(const GuiPointerPlace& at, GuiInputState mods,
                         int64_t event_ms);
    void on_button_release(const GuiPointerPlace& at, GuiInputState mods,
                           int64_t event_ms);
    void on_motion(const GuiPointerPlace& at, GuiInputState mods);

    // THE TOUCH NAVIGATION BODY (2026-08-11; the phone model's
    // single-finger frames, 2026-08-12): the
    // platform's touch-nav update hook lands here — a PUBLIC entry point like
    // on_key and on_motion above, because main.cpp's hook wiring calls it.
    // TWO CALLERS' FRAMES,
    // one body: the two-finger gesture, and the phone model's SINGLE-FINGER
    // PAN — a one-finger drag whose down point lay on the waveform
    // (touch_point_in_pan_zone below), whose frames carry the finger as the
    // centroid and dist_ratio pinned at 1.0. The payload is a
    // GuiTouchNavFrame (gui_input.h): the CURRENT centroid's real x, the centroid's
    // horizontal delta and the finger-distance ratio against the previous
    // delivered frame, the finger count, and the live ctrl bit.
    //
    // ONE FINGER UNDER CTRL ZOOMS (architect 2026-09-25, the S Pen: "the
    // ctrl-zoom is the only thing I want from pointer"). The pen's side button
    // is the Ctrl bit on the tablet (GuiInputCore::set_ctrl's one producer),
    // and a single-finger frame carrying it runs the drag's level rule
    // (nav_drag_zoom_level) about a pivot SEATED at the finger's point when
    // the zoom began and edge-rebound through the one owner
    // (rebind_zoom_pivot_into_waveform) — the pinch's seat record,
    // TouchNavZoomState, carrying which zoom took it. The fork is LIVE, both
    // ways, mid-drag: the platform announces each ctrl edge with an exempt
    // frame, so the stem appears at a button-down and vanishes at a
    // button-up, and a button held from the down makes the slop crossing the
    // zoom from its first frame.
    //
    // ONE FINGER PANS, TWO FINGERS ZOOM — AND THE TWO-FINGER GESTURE NEVER
    // PANS (architect 2026-08-14: "on the touch panel, two
    // fingers is zoom, one finger is pan... the two-finger gesture will never
    // scroll on the touch panel"). The body's whole model is that one fork:
    // a two-finger frame's centroid delta is discarded and its distance ratio
    // applies, a single-finger frame's delta pans and its ratio is 1.0 by
    // construction. There is nothing to classify — a pinch is the only thing
    // two fingers can mean — so the gesture carries NO segment state, no
    // verdict and no pause reset, and a same-direction two-finger slide
    // barely changes the finger gap and therefore does approximately nothing,
    // which is the intended answer rather than a classified outcome.
    //
    // THE APPLICATION IS ONE ANCHORED PLACEMENT PER FRAME, the strip drag's
    // own, and the two finger counts supply its anchor differently.
    // ONE FINGER — THE PAN'S ABSOLUTE SEAT (2026-10-22): the content under the
    // down point is seated once per pan phase and placed at the CURRENT
    // fractional centroid column every frame, re-seated where the finger's
    // hold on the content breaks (the body's one-finger arm).
    // TWO FINGERS — A SEATED PIVOT, HELD FOR THE PHASE (architect 2026-08-14,
    // "when the two-finger touch is first registered, it picks the point on the
    // waveform, and the zoom pivot stays there no matter where the two fingers
    // move on the screen"). THE MODEL, stated here once (the state's lifecycle
    // is at TouchNavZoomState, app_state.h; the arithmetic in the body):
    //   * THE PIVOT IS THE POINT ON THE WAVEFORM THE PINCH GRABBED — a song
    //     frame seated at the centroid of the first two-finger frame that
    //     SURVIVES THE REFUSAL (not the first APPLIED one: seating is above the
    //     exact-no-op return, the ordering rule at the site) and held for the
    //     phase WITH ITS COLUMN (architect 2026-10-31): every frame places the
    //     held frame at the held column, so no placement residue accumulates
    //     into a walk of the stem (measured +-25 px a pinch, 2026-10-31), and
    //     places it EXACTLY (the lattice origin's Exact rule, the same day,
    //     AppState::viewport_lattice_origin): the held frame sits at the held
    //     column to one frame, never the half column a frame-0 lattice's
    //     snap would leave. The column is re-read from the live viewport
    //     at two re-seats alone: a placement the walls refused (the wall
    //     bullet below) and a camera another writer moved under the gesture.
    //   * MOVING BOTH FINGERS TOGETHER STILL APPLIES NOTHING: the ratio is 1
    //     and the centroid's travel is discarded, the standing zoom-only
    //     ruling — the seat changes what the zoom pivots ABOUT, not what the
    //     gesture responds TO. A pair that keeps its gap is delivered nothing
    //     at all until the gap moves past Android's span slop (the scale
    //     detector's begin, GuiInputCore::deliver_touch_nav_frame); the
    //     begin's frame, ratio 1, SEATS, which is what makes the stem appear
    //     the instant the pinch registers.
    //   * MOVING ONE FINGER zooms about the GRABBED point rather than about
    //     the moving midpoint between the fingers.
    //   * AT A WALL — the viewport saturated at frame 0 or the right edge — the
    //     held frame KEEPS ITS GRIP and slides across the glass with the
    //     content, and the held column follows it (re-seated from the settled
    //     viewport after each refused placement), which is what makes the
    //     pinch reversible; a live centroid let the audio drift out from under
    //     the fingers, so pinching back out never returned what it came from.
    //   * A column pushed off the waveform at a re-seat CLAMPS to the edge
    //     pixel and REBINDS the held frame to that pixel's content (the edge
    //     trick, rebind_zoom_pivot_into_waveform), the one lasting mutation of
    //     the anchor.
    // WHAT THIS DOES NOT CHANGE: the fingers still zoom by their DISTANCE RATIO
    // ALONE. The level maps that ratio LOGARITHMICALLY (new_level = level -
    // log2(ratio)) — no feel constant: doubling the finger gap is exactly one
    // zoom level in, so the content between the fingers tracks the fingers.
    //
    // WHY ZOOM ONLY: pan and zoom applied together every frame make an
    // ACCORDION — two fingers moving together never hold their separation
    // exactly, so the drift feeds the zoom term and the view breathes in and
    // out during a drag ("if I move two fingers in the same direction I get
    // the old unrestricted zoom motion... during the drag it squeezes in and
    // out"). A per-segment pan / zoom classifier on the two fingers' travel
    // answers the accordion too, but zoom-only makes it unnecessary.
    // Damping is closed (the record below kNavZoomPxPerLevel, app_state.h)
    // and is not re-proposed here.
    //
    // IT DRIVES THE ZOOM FAMILY'S OWN APPLICATION CHOKEPOINT,
    // Viewport::apply_strip_drag_zoom (level clamp, viewport clamp, the one
    // synchronous per-frame rebuild, and — through its clamp — the camera
    // chokepoint's compare on either axis all come from it), and DELIBERATELY
    // NOT any pointer-press arm — the gesture enters BELOW every one of them,
    // and it delivers no pointer events. IT HANDS THE APPLIER THE LATTICE
    // RULE (architect 2026-10-31; the rules at
    // AppState::viewport_lattice_origin): EXACT on a frame that changes the
    // level, so the pivot's frame sits at its held column to ONE FRAME (the
    // requested start is the rest, on its own lattice), and KEEP on a frame
    // at an unchanged level, a pan a pure index shift on the camera's
    // lattice. Its two wall tests (the pan's re-seat (3), the zoom's re-seat
    // (A)) read the lattice the frame settled on, the live origin, through
    // the one snap owner (nearest_viewport_grid_point).
    //
    // THE REFUSAL ANSWER IS A MODAL STATE, not the press path's, and per
    // frame rather than at entry: each frame refuses under the prompt, the
    // progress modal, the folder overlay, EVERY EDITOR (the lane editors
    // included), loading/empty audio and any live pointer gesture. A
    // modal opening MID-gesture therefore freezes it, and a live pointer
    // gesture freezes it too (no two writers).
    // BUT NEVER ITS PLACE (architect 2026-10-16, "all gestures that
    // start on waveform can continue on chrome"): the gesture's surface is
    // decided at its start — the platform opens a navigation window only on
    // the pan zone (touch_point_in_pan_zone) — so a frame whose point has
    // travelled off the waveform (the ruler, the lanes, the canvas's edge)
    // navigates the waveform; the list is at the body's gate
    // (input_pointer.cpp). The
    // DOUBLE-CLICK CANDIDATE IS CLEARED on every applied frame (a
    // navigation that moves content between two clicks must not let the second
    // consume as a double-click).
    //
    // Navigation-class whole: no playhead, no selection, no region, allowed in
    // read-only, and a frame that moves the camera puts out the hold
    // through the chokepoint's clamp
    // (AppState::camera_hold). Implemented beside the strip drag in
    // input_pointer.cpp.
    void apply_touch_nav_update(const GuiTouchNavFrame& frame);
    // The gesture's end (any end commits — a finger lifted, a touch cancel,
    // or touch-capability loss; the platform fires this only if an update was
    // delivered): one predictor resync — each applied frame already rebuilt
    // synchronously — PLUS the pinch's seated
    // pivot cleared, the gesture's GUI-side record
    // (TouchNavZoomState, app_state.h; the pan's seat beside it, 2026-10-22,
    // dies at every end) through clear_touch_zoom_seat below, so
    // a later pair seats afresh instead of inheriting a dead pinch's anchor —
    // and so the anchor stem it gates is rubbed out at every end but ONE: the
    // pen lifting with its side button held keeps a one-finger seat as the
    // RETAINED anchor (architect 2026-09-27; the platform answers the pen
    // facts, GuiPlatform::pen_lift_keeps_zoom_anchor).
    void end_touch_nav();
    // THE WAVEFORM'S FLING AND ITS STRETCH (architect 2026-11-29; the rule
    // at canvas_scroll.h's head, the bodies in canvas_scroll.cpp, each
    // stating its own half):
    //   * note_fling_offer — the platform's hook: the lift's offer stored;
    //   * catch_canvas_scroll — every first contact's down (asked through
    //     the pan-zone query's hook, main.cpp): a live fling and a key's
    //     camera in flight stopped, a slide, a fade and the map's blend
    //     landed (canvas_scroll.h's THE SLIDE, THE FADE and THE MAP'S BLEND),
    //     and on the rows that
    //     scroll with the song a showing stretch
    //     caught and the contact marked; an offer no navigation took
    //     discarded;
    //   * swallow_caught_press — on_button_press's arm: whether this press
    //     is the catching contact's, and so no act;
    //   * stretch_takes_drag_travel — the pan arm's and the barrel zoom's
    //     call (apply_touch_nav_update): the travel a showing stretch takes
    //     ahead of the scroll or the zoom;
    //   * pull_canvas_stretch — the pan arm's: the travel a wall refused of
    //     the placement just made (the held frame and the column asked for);
    //   * pull_zoom_stretch — the barrel zoom's: the travel the zoom's limit
    //     refused (NavZoomStep::over_px), its edge giving about the anchor's
    //     stem (canvas_scroll.h's THE WALLS);
    //   * zoom_canvas_scroll — the zoom arm's call (apply_touch_nav_update,
    //     every zoom frame): the stream marked zoomed, and under the pinch
    //     both edges finished;
    //   * lift_canvas_scroll — end_touch_nav's call: the fling's fork (the
    //     pan's, or the barrel zoom's), the release, and a give's pivot held
    //     where it stands;
    //   * tick_canvas_scroll — the tick's: the veil, a held stretch no
    //     contact holds, and the damage that invites the next frame;
    //   * step_canvas_scroll — the pre-paint hook's: the fling and the
    //     springs at the frame's own time, a drag's give's pivot following
    //     its stem, and the frame's stretch and give.
    void note_fling_offer(const GuiFlingOffer& offer);
    void catch_canvas_scroll(const GuiPointerPlace& at);
    bool swallow_caught_press();
    double stretch_takes_drag_travel(double dx);
    void pull_canvas_stretch(double anchor_sample, double anchor_col);
    void pull_zoom_stretch(double over_px);
    void zoom_canvas_scroll(bool pinch);
    void lift_canvas_scroll(bool pan_live, double pan_anchor_sample,
                            bool zoom_live);
    void tick_canvas_scroll();
    void step_canvas_scroll(int64_t frame_ns);
    // THE MAGNIFICATION'S SPRING ON THE LOOP (architect 2026-12-02;
    // AppState::magnify_spring owns the rule), the fling's two halves'
    // shape (tick_canvas_scroll / step_canvas_scroll):
    //   * tick_magnify_spring — the tick's, ahead of its early returns:
    //     while the spring runs, or a word the step could not kick under the
    //     freeze waits and the freeze has lifted, the waveform's damage that
    //     invites the next frame; nothing at rest;
    //   * step_magnify_spring — the pre-paint hook's, at the frame's own
    //     time `frame_ns` (0: now): the spring stepped (landed at once with
    //     the system's animations off), and where the gain word has left the
    //     one last kicked and the displayed basis is not frozen
    //     (displayed_basis_frozen), the synchronous rebuild owed for this
    //     frame (Viewport::kick_waveform_sync), paid by the hook's flush.
    void tick_magnify_spring();
    void step_magnify_spring(int64_t frame_ns);
    // THE TRIM'S SCRIM ON THE LOOP (architect 2026-12-03; AppState::
    // trim_scrim owns the rule), the same two halves:
    //   * tick_trim_scrim — the tick's, ahead of its early returns: while
    //     either edge's spring runs, the waveform's area damaged from the
    //     surface's first row (the lane, where the trim's flags and their
    //     stems ride the edges, with it), which invites the next frame;
    //     nothing at rest;
    //   * step_trim_scrim — the pre-paint hook's, at the frame's own time
    //     `frame_ns` (0: now): the one comparator (the store's pair against
    //     the springs' ends: land, hold or slide), then each running spring
    //     stepped with its visible change re-read (landed at once with the
    //     system's animations off).
    void tick_trim_scrim();
    void step_trim_scrim(int64_t frame_ns);
    // THE SEAT — THE COINCIDENCE RULE MADE ONE RULE (architect 2026-12-17: "I
    // thought that rule was applied globally so we didn't have to patch
    // piecemeal like this"; his answers "1 agree 2 agree ... 4 a", "3 b"):
    // WHEN AN ACT CHANGES THE MARKERS OF THE LANE SHOWN OR THE PICTURE (the
    // A / B tab, Source / Target, Warp / Phase Reset, a load, the history
    // view's exit, a store edit such as a delete) AND ENDS WITH NOTHING
    // SELECTED, a selected trim flag counting as a selection, THE MARKER
    // EXACTLY ON THE PLAYHEAD IS SELECTED (auto_select_marker_at_playhead,
    // above the struct: its rule, its exactness and its first-in-store tie).
    // AN ACT THAT CHANGES NEITHER SELECTS NOTHING. THE PLAYHEAD'S OWN MOVES
    // NEVER SELECT — the arrows' step, the tap on the waveform's upper half,
    // the drag of the playhead's head — nor do THE SKIPS (Go to Start / Go
    // to End: the trim flag they land on, a marker there not), so the
    // playhead is no term: with a marker selected Left / Right nudge it, and
    // a step that selected would turn the walk, and a held key's repeats,
    // into moves of that marker.
    // ONE COMPARATOR, no act naming it: the terms the seat last saw
    // (AppState::SelectionSeatTerms, which names them and why) against the
    // terms now. Where they differ it records the new ones and, ON THE MAIN
    // PAGE, with no marker selected, no focus standing and no trim flag
    // selected, runs the coincidence auto-select; where they do not it does
    // nothing — idempotent, a call too many costing a compare. INSIDE THE
    // `h` VIEW IT SELECTS NOTHING (the view's own edges re-acquire over its
    // own list, auto_select_history_item_at_playhead) and records still, so
    // the view's exit is a change. With no piece loaded it neither records
    // nor selects, so a session's first call past its load is a change. No
    // camera moves and no audition ends: the auto-select's reseat is a
    // provable no-op for the playhead.
    // ITS CALLS, main.cpp's hooks, each at its act's END: the chrome's
    // commands (save the end of a held key's run, no act: main.cpp's
    // hook), the car's buttons and the close, each INSIDE the camera
    // act's bracket after the act and before end_camera_act (a flag motion
    // the select asks rides the act's ladder); the pointer's press, release
    // and motion; a resize's drag finalize; the history prefetch's
    // completion (whose failed scan closes the view); and the tick: past the
    // launch load, past the A / B audition's natural-end switch, and once
    // ahead of the tick's own snapshot publish, so whatever a tick or a
    // completion changed is settled before the KEYS section the taps are
    // admitted on is written. The blank snapshot published once before a
    // project's load blocks the loop needs no call: no piece is loaded
    // there, and the seat neither records nor selects. The hooks left out change no term: the touch navigation's
    // and the fling offer (the camera; the TRIM sweep's trim; ADD SEL's
    // sweep, the selection alone), the activation edge (the playback), the
    // pointer's leave (the hovers), the pre-paint hook (the springs) and
    // the render's, the plate's and the history commit's completions (the
    // map as painted, the plate, the GitHub status: the landed image reads
    // the live map alone); the tick's call covers them all the same.
    // Definition in input_pointer.cpp, beside the auto-select.
    void settle_selection_on_playhead();
    // THE CAMERA IN FLIGHT (architect 2026-12-03; the rule and its proof at
    // canvas_scroll.h's THE CAMERA IN FLIGHT, the bodies in canvas_scroll.cpp):
    //   * begin_camera_act / end_camera_act — around ONE ACT, main.cpp's
    //     hooks for the chrome's commands (the end of a held key's run, no
    //     act, excepted), the car's buttons and the close,
    //     and the pen's two ends that are acts, each inside its own body
    //     (lift_value_drag, create_marker_at_empty_lane; canvas_scroll.h's
    //     THE PEN'S TWO ENDS THAT ARE ACTS):
    //     the entry seats the landing for the act's decisions, lowers the
    //     act's two marks, names the act for the flags' records
    //     (FlagWidthMotions' `act`) and seats the map's blend
    //     (seat_map_blend, below); the end puts back a flown blend the act
    //     left untouched, else settles the map's blend (settle_map_blend)
    //     and, on its verdict, flies the act's camera with the blend's share
    //     (THE LADDER's THE CAMERA RIDES THE BLEND) or by the rule's WHICH
    //     MOVES — retargets, goes on or lands —, the act's flag motions
    //     running as asked beside it (THE LADDER);
    //   * land_camera_for_reading / restore_camera_after_reading — around
    //     the snapshot's publish: the landing seated for its reads, and the
    //     camera shown put back;
    //   * tick_camera_flight — the tick's, ahead of its early returns: the
    //     veil lands it, and while it flies the damage that invites the next
    //     frame;
    //   * step_camera_flight — the pre-paint hook's, at the frame's own time
    //     `frame_ns` (0: now), ahead of the fling's step: the share stepped
    //     and the camera placed, or landed.
    GuiCameraAct begin_camera_act();
    void         end_camera_act(const GuiCameraAct& act);
    GuiCameraAct land_camera_for_reading();
    void         restore_camera_after_reading(const GuiCameraAct& act);
    void         tick_camera_flight();
    void         step_camera_flight(int64_t frame_ns);
    // THE MAP'S BLEND (architect 2026-12-07; the rule, and the one
    // enumeration of what starts it and what lands it, at canvas_scroll.h's
    // THE MAP'S BLEND, the bodies in canvas_scroll.cpp; its landing the free
    // land_map_blend there):
    //   * seat_map_blend — begin_camera_act's: a running blend landed for the
    //     act's decisions, the map as painted, its share's velocity and
    //     clock and whether a flight carried it kept, and of a paced share
    //     the time it still had; the act's run bit lowered;
    //   * settle_map_blend — end_camera_act's, with the act's entry and its
    //     name: the start asked where the picture's terms stand
    //     (map_blend_stands_over), WHATEVER THE ACT'S CAMERA DID (architect
    //     2026-12-25), and its verdict handed to the camera (GuiMapSettle:
    //     whether the act changed the map, derived from the map's word at
    //     the act's two ends and raised by no body; whether the terms stood;
    //     the start's answer); where the act changed the map and a term
    //     refuses the start its Moves land;
    //   * map_blend_may_run, map_blend_picture_left — the start's standing
    //     terms and the step's comparator, each said once for the blend's
    //     bodies and the flight's; `paced` waives the one term a held key's
    //     run does not answer to, the system's animations (the rule's THE
    //     PACED SHARE);
    //   * start_map_blend — the start's one body (its call sites enumerated
    //     at the rule's WHERE IT STARTS, there alone): from the map as
    //     painted to the live map where the rule's terms hold — none while
    //     a hand holds the share, whose picture is the hand's; its answer
    //     says whether it started, and if not whether nothing travels or a
    //     term refused (GuiMapBlendStart, canvas_scroll.h).
    //     `act_changed_map`, the act's end's own derivation
    //     (settle_map_blend), decides with the act's run bit (`run_step`,
    //     GuiCameraFlight::run_step as the act's end read it) whether the
    //     start is PACED (the rule's THE PACED SHARE); the tempo drag's
    //     lift, no act, passes false for both;
    //   * tick_map_blend — the tick's, ahead of its early returns: while a
    //     blend on ITS OWN SPRING lives the damage that invites the next
    //     frame (a blend held by the pen asks none: its motions owe their
    //     own; one a flight carries is invited by the flight's tick);
    //   * step_map_blend — the pre-paint hook's, at the frame's own time
    //     `frame_ns` (0: now): the comparator's landings, the share stepped,
    //     the shown map and the plate's rebuild owed, or its rest landed; a
    //     share the flight sets is stepped in the flight's step; a paced
    //     share is stepped by its pace, in either.
    void seat_map_blend();
    GuiMapSettle settle_map_blend(const GuiCameraAct& a, uint64_t act,
                                  bool run_step);
    bool map_blend_stands_over(const GuiCameraAct& a) const;
    bool map_blend_may_run(bool paced = false) const;
    bool map_blend_picture_left() const;
    GuiMapBlendStart start_map_blend(bool act_changed_map, bool run_step);
    void tick_map_blend();
    void step_map_blend(int64_t frame_ns);
    // THE VALUE DRAG'S LIFT (on_button_release's and the lost button's arms;
    // value_drag.cpp's ValueDragOps::commit, the gesture's one end owner):
    // the hand lets go of the map's blend's share where its tempo arm held
    // one (target view; canvas_scroll.h's THE HAND-HELD SHARE), then the
    // commit INSIDE ONE ACT FOR THE CAMERA (architect 2026-12-25;
    // canvas_scroll.h's THE PEN'S TWO ENDS THAT ARE ACTS): the picture
    // glides from the map as painted to the live map, the nearest cent's,
    // and a camera the commit's re-land moved rides that blend, as the
    // tempo step's act's does; in source view, where no map moves the
    // picture, that camera flies by its own mark (architect 2026-12-29: a
    // flag found off screen at the lift of a drag that changed its tempo is
    // centered there too), and so does the one a bound's re-land moved, no
    // map moving under a bound in target view either (Grid Iterations'). A
    // lift that changed neither the tempo nor the bound asks no re-land.
    // A force-end (finalize_active_drags) runs the commit alone, bypassing
    // this wrapper — the let-go and the lift's own act —, and the blend's
    // step lands the hold at once; the close's act still stands around that
    // commit (the sides: Viewport::reseat_playhead, viewport.cpp).
    // Defined in canvas_scroll.cpp beside the tempo drag's lift.
    void lift_value_drag();
    // THE TEMPO DRAG'S LIFT (on_button_release's and the lost button's arms;
    // TempoDragOps::commit the gesture's one end owner; architect
    // 2026-12-24, tempo_drag.h's THE LIFT): the commit, then the hand lets
    // go of the map's blend's share and the picture glides from the mix as
    // painted to the live map on the blend's own spring, from rest
    // (canvas_scroll.h's THE HAND-HELD SHARE). The force-end
    // (finalize_active_drags) commits alone, and the blend's step lands the
    // hold at once. Defined in canvas_scroll.cpp beside the blend's bodies.
    void lift_tempo_drag();
    // THE SLIDE (architect 2026-12-03; the rule at canvas_scroll.h's THE
    // SLIDE, the bodies in canvas_scroll.cpp):
    //   * slide_tab_switch — every road whose switch of tab slides (the
    //     rule's WHICH SWITCHES SLIDE holds the list: the tab pair's arm, the
    //     A/B audition's two legs, JUMP, an undo's or a redo's tab restore),
    //     right after its switch, `left_tab` the tab the switch left: the
    //     horizontal slide toward the tab entered (A left of B), at once
    //     where the rule says so, nothing where the tab stands;
    //   * slide_view_switch — every road whose switch of audio view slides
    //     (the same list: the Source / Target pair's arm, the grid iterations
    //     lamp's crossing, an undo's or a redo's audio-view restore that
    //     crosses no tab), right after its switch, `left_view` the audio view
    //     the switch left: the vertical slide toward the view entered (Source
    //     above Target), at once where the rule says so, nothing where the
    //     view stands;
    //   * start_canvas_slide — the slide along `axis`, the live panel coming
    //     in from the far end where `dir` is +1, a fresh start or a turn (a
    //     slide standing on the other axis landed first);
    //   * tick_canvas_slide — the tick's, ahead of its early returns: the
    //     landings the tick sees, and while it flies the canvas column's
    //     damage that invites the next frame;
    //   * step_canvas_slide — the pre-paint hook's, at the frame's own time
    //     `frame_ns` (0: now), after the fling's step (it reads the frame's
    //     stretch and give): the share stepped, or landed, and the frame's slide
    //     written for the GL canvas.
    void         slide_tab_switch(char left_tab);
    void         slide_view_switch(char left_view);
    void         start_canvas_slide(GuiSlideAxis axis, int dir,
                                    char still_panel, char live_panel);
    void         tick_canvas_slide();
    void         step_canvas_slide(int64_t frame_ns);
    // THE FADE (architect 2026-12-06; the rule at canvas_scroll.h's THE
    // FADE, the bodies in canvas_scroll.cpp):
    //   * start_canvas_fade — an open's, asked once a set where main.cpp's
    //     THE OPEN'S RELEASE asks the release: the incoming half alone, its
    //     share from the threshold at rest, at once where the rule says so;
    //   * tick_canvas_fade — the tick's, beside the slide's: the landings
    //     the tick sees, the start's commit after its first frame was
    //     painted, and while it lives the canvas column's damage that
    //     invites the next frame;
    //   * step_canvas_fade — the pre-paint hook's, at the frame's own time
    //     `frame_ns` (0: now), after the slide's step (it reads the frame's
    //     stretch and give): the share stepped, or the fade landed, and the
    //     frame's fade written for the GL canvas.
    void         start_canvas_fade();
    void         tick_canvas_fade();
    void         step_canvas_fade(int64_t frame_ns);
    // THE PEN'S RETAINED ANCHOR RELEASED — the platform's release hook
    // (GuiPlatform::set_pen_zoom_anchor_release_hook, whose inventory is the
    // list of what ends it): a
    // RETAINED seat is cleared with its stem's erase through
    // clear_touch_zoom_seat, and a seat a live gesture holds is left to that
    // gesture. Contract at TouchNavZoomState, app_state.h.
    void release_pen_zoom_anchor();
    // (THE SEATED PINCH'S CLEAR is a FREE function — the
    // view switches clear the seat too and they are not this class's:
    // clear_touch_zoom_seat(app, viewport), declared near the top of this
    // header.)
    // THE PAN-ZONE QUERY (the phone model, 2026-08-11; the WHOLE WAVEFORM by
    // the two-halves ruling of 2026-08-13, and THE WAVEFORM ALONE,
    // 2026-09-25, the ruler and the marker lane being no navigation
    // surface): the platform asks
    // whether a touch-DOWN point lies on the one-finger PAN SURFACE —
    // answered here as THE NAVIGATION SURFACE through its one geometry owner
    // (point_on_nav_surface, input_pointer.cpp), which is literally the
    // predicate the press router reads: the WHOLE waveform, both halves and
    // every view. A finger landing anywhere in the top strip — a flag, the
    // ruler, the marker lane's empty stretch — resolves to the POINTER, so a
    // quick flag drag is the immediate marker drag and a lane tap places
    // while a lane drag does nothing (the placement pending). THE LOWER HALF
    // IS IN THE ZONE, the scrub running at the lift: it is no different a
    // surface, so a one-finger drag pans there and the armed sweep reaches
    // it, and a motionless tap's press-release burst runs the deferred scrub
    // — no asymmetry of the kind the architect named ("finger down works in
    // the upper half by waiting for the finger up, but on the lower half it
    // immediately dispatches the scanner").
    // THE BODY CARVES NOTHING OUT: every surface over the canvas is the
    // chrome's own window or view, which takes its own touches. SURFACE
    // GEOMETRY ONLY: every
    // refusal (modal, prompt, loading/empty audio, live
    // pointer gesture) deliberately stays downstream — at
    // apply_touch_nav_update's per-frame state refusal, so a refused pan
    // FREEZES exactly as a refused two-finger frame does rather than falling
    // back to a pointer drag, and in begin_touch_region's gate list for the
    // armed sweep. Asked ONCE at the first finger's down, and IT IS THE GESTURE'S
    // ONE SURFACE ANSWER (architect 2026-10-16): a pan or pinch the zone
    // admitted navigates wherever its point travels until the lift, and
    // one it refused never navigates; the answer also decides whether the
    // platform opens a WINDOW at all (on the zone, with no deadline; off it
    // the down is the pointer on contact, 2026-09-25) — the platform state block owns those edges. Wired at main.cpp's set_touch_nav_hooks call.
    bool touch_point_in_pan_zone(const GuiPointerPlace& at) const;

    // THE SWEEP-ARMED QUERY (architect 2026-11-07): the platform
    // asks it at a pan-zone window's slop crossing with no ctrl standing,
    // and true turns that crossing into THE ARMED SWEEP (the region hooks
    // below) instead of the single-finger pan. IT ANSWERS FOR TWO LAMPS
    // (architect 2026-11-10): THE TRIM ARM LAMP
    // (AppState::trim_armed) or THE ADD SEL LAMP (AppState::add_to_selection)
    // lit; INSIDE THE `h` VIEW ADD SEL ALONE (architect 2026-11-27: "The add
    // to selection button in history doesn't allow me to drag on the waveform
    // to select multiple, but it should."), its sweep there building the
    // view's own selection, and never TRIM — the view cannot edit the trim
    // (the view's entry puts both out, darken_sweep_lamps; ADD SEL may be lit
    // again in there, TRIM not), and never TRIM in source view either, where
    // the lamp is dark (trim_stands_in_view, app_state.h). The two
    // lamps are a radio pair, so the begin picks the one lit former. A state
    // answer, not geometry; the refusals stay begin_touch_region's. Wired at
    // main.cpp's set_touch_nav_hooks call.
    bool touch_sweep_armed() const;
    // THE TRIM ARM LAMP'S ONE WRITER (AppState::trim_armed): bare `w`'s arm
    // (the TRIM key's tap reaches it through that chord), the
    // sweep's commit (commit_region_sweep puts it out), ADD SEL's lit edge
    // (bare `k`'s arm puts it out — THE RADIO, architect 2026-11-10), every
    // other trim write (commit_trim_mutation and the reset's
    // write, handle_trim_clear_both, put it out — architect 2026-11-17),
    // darken_sweep_lamps (the `h` view's entry) and the switch into source
    // view (switch_active_audio_view_to, architect 2026-12-03) are its
    // callers; the dark seat at every project open is the fresh
    // AppState's. ITS LIT EDGE PUTS ADD SEL OUT (the radio's other
    // half). Per-project, history-less. The two keys' lit
    // state is the chrome's: the KEYS section follows both bits at the
    // tick's publish (ui_snapshot.cpp's write_keys).
    void set_trim_armed(bool desired);
    // THE `h` VIEW'S ENTRY PUTS OUT THE TWO SWEEP LAMPS (architect
    // 2026-11-25): TRIM and
    // ADD SEL, each lit one darkened through its own off road — TRIM through
    // set_trim_armed, ADD SEL by its bit as bare `k`'s dark edge writes it —
    // the KEYS section showing both dark at the tick's publish; a dark lamp
    // is left alone. The view arrives with no
    // sweep armed: it cannot edit the trim, and its ADD SEL, lit again there
    // by bare `k` alone, is the diff items' click and sweep (architect
    // 2026-11-27, touch_sweep_armed below). ONE CALLER, the
    // entry (open_history_mode_fresh). RESTRICT IS NOT TOUCHED:
    // a lit one stays lit through the view and does nothing there (its
    // chord off the view's allowlist, its seat holding
    // Cumulative, kIconRowHistoryStandIns; the view has no playback),
    // and acts again
    // on leaving, its bit never moved. A ZOOM PUTS
    // OUT NO LAMP (architect 2026-11-25: "keep all of the lit during zoom,
    // incl trim and add sel"): TRIM and ADD SEL put themselves out by their
    // own roads (the sweep's commit, the radio, the trim writes, the acts that
    // spend the selection), RESTRICT by its own press alone.
    void darken_sweep_lamps();
    // THE STICKY LAMPS' SEAT AT EVERY OPEN (architect 2026-11-24: the lamps
    // "constant when opening a project or opening the program"; the device
    // key `lit_lamps`, device_config.h's head): run_project (main.cpp) hands
    // the fresh AppState the stored lit set here — at every project's open,
    // and so at the launch, the first open — once the clusters are wired and
    // before the loop's first tick, so ahead of the first frame that shows
    // the piece (under the open's hold every key stands greyed, write_keys's
    // `enabled` line, and the KEYS section lights the keys once the piece is
    // there). EACH BIT THROUGH ITS OWN
    // OWNER, no second writer beside it: RESTRICT through
    // GuiPlaybackLifecycle::toggle_restrict — which writes its bit alone, and
    // the first play launches as under a pressed lamp — and RELEASE (architect 2026-11-26) SEATED, NOT
    // TOGGLED: GuiPlayback::release_device itself, which asks for the
    // released state and is a no-op where the engine already stands
    // released. NO STOP BODY RUNS THERE: the seat comes before the loop's
    // first tick and the load's GuiPlayback::init, so nothing plays and no
    // device stands — release_device closes nothing and sets the device's
    // fact, and init comes up released with no stream opened until the
    // first of the release's three ends. (The key's act,
    // GuiPlaybackLifecycle::toggle_device_release, is the press's alone.)
    // And MAGNIFY (architect
    // 2026-12-07) SEATED, NOT SWITCHED: seat_waveform_magnification writes
    // the lamp's state at its end with no motion and no kick, before the
    // load (the seat's rule at set_show_waveform_magnification's
    // declaration) — a loaded piece always has its gain curve
    // (GuiAudio::gain_curve), so the open's first picture is the lit one,
    // and the held frame's keys show MAGNIFY lit and greyed beside
    // RESTRICT. Every bit then stands as stored, so the tick's
    // comparator (main.cpp's refresh_lit_lamps) finds no difference at the
    // first tick's head, ahead of the load.
    void seat_lit_lamps(const DeviceLitLamps& lamps);
    // THE RELEASE LAMP'S SETTLE, ITS BIT'S ONE WRITER (architect
    // 2026-11-26): called on every tick at its head, ahead of the early
    // returns and right before the sticky lamps' comparator (main.cpp's
    // refresh_lit_lamps). It copies the device's fact
    // (GuiPlayback::device_released) into AppState::device_released, which
    // the KEYS section publishes as the key's lit state, so the lamp follows
    // every road that moves the fact — the key's own press, the app's
    // return, a play's reopen anywhere. THE KEY'S OWN ARM AND
    // THE RETURN'S HOOK (handle_plain_bare_keys' GuiKeys::Release case,
    // main.cpp's activation hook) call it too, right after their act, so
    // their edge is settled in the act's own pass, ahead of its publish.
    void settle_device_release_lamp();
    // THE SETTINGS PAGE'S SLIDER ROW BROUGHT UP TO THE STREAM'S OUTPUT, on
    // every tick beside the lamp's settle (architect 2026-12-29); the
    // contract is with the page's (THE SETTINGS PAGE, below). One compare at
    // rest, and nothing with no page standing.
    bool follow_trim_output();

    // THE TOUCH REGION HOOKS — THE ARMED SWEEP (architect 2026-11-07: "if I
    // turn it on, it's deliberate and for a sweep"; THE ADD SEL SWEEP their
    // second former, architect 2026-11-10, below): with the TRIM arm lamp
    // lit, a single
    // contact on the waveform that crosses the pan's slop with no ctrl
    // standing drives THE REGION FORMER from its DOWN point instead of the
    // pan (closed_questions.md carries the closed trim move and region
    // hold). The three ARE
    // the one region former's own machinery driven from the platform's
    // region hooks: no pending and no second former anywhere — the lamp and
    // the crossing already disambiguated, so the begin goes straight to the
    // former's press half and the drag rides the ONE motion path
    // (apply_region_drag_motion), the playhead untouched throughout (architect
    // 2026-11-07: no trim writer moves it, the rule at the head
    // of input_trim.cpp). A tap
    // under the lit lamp is the ordinary tap (run_nav_click_act), a pinch
    // the ordinary pinch, the barrel-held drag the ordinary one-finger zoom:
    // the lamp stays lit through all three (a zoom puts out no lamp,
    // architect 2026-11-25; darken_sweep_lamps, above).
    //
    // begin_touch_region(x, y) runs THE REGION FORMER'S PRESS HALF at the
    // contact's DOWN point — the drag arm alone
    // (arm_region_drag_at) on a waveform column, a gutter down point arming
    // nothing; NO DESELECT (the trim setters leave every selection alone,
    // architect 2026-12-17, THE TRIM SETTERS AND THE SELECTION above the
    // struct), NO PLAYHEAD SEAT and NO PLAYBACK STOP of its own (the trim
    // write's first accepted change stops a live play,
    // write_trim_from_sweep). THE `h` VIEW HAS NO TRIM
    // FORMER ("history cannot edit trim"); touch_sweep_armed keeps TRIM's
    // begin out of it.
    // UNDER THE LIT ADD SEL LAMP INSTEAD (architect 2026-11-10:
    // "add sel should allow sweep like trim"; the two lamps a radio pair) the
    // begin runs THE SELECTION FORMER'S press half — NO deselect (the sweep
    // only adds), the arm (arm_selection_sweep_at) on a waveform column, a
    // gutter down point arming nothing — and the same update and end drive
    // it: the update recomputes the membership at the pen's real place
    // (apply_selection_sweep_to), the end puts ADD SEL out after a
    // moved sweep and lands the playhead on the focus a swept member took
    // (commit_region_sweep). Its refusals are this begin's, no more: the
    // read-only lock and the grid-iterations lock refuse no marker click's
    // selection (run_marker_click_act), so they refuse no sweep either. IN
    // THE `h` VIEW (architect 2026-11-27) this former runs over the view's
    // diff items and the view's own selection (RegionDragState::history):
    // the arm snapshots that selection, the update writes it, the end
    // lands the playhead as the view's tap does and stops nothing.
    // THE REFUSALS LIVE IN THE BEGIN, mirroring the press path the gesture
    // bypasses:
    // prompt, the editors via keyboard_modal_editor_active (every editor a
    // modal, the press path's veil and the touch
    // navigation's refusal reading the same predicate), loading/empty
    // audio, a live pointer gesture. A refused begin arms nothing and the
    // update/end bodies no-op on the drag's own !active guard, so the
    // refused stream is dead rather than a fallback pan, the lamp lit.
    //
    // update_touch_region(x, y): the drag's one motion path — the shared
    // drag gate from the down point, then the trim written from the
    // anchor to the moving end (the platform's first frame is the
    // crossing position, so the gate opens at once). end_touch_region(): the
    // release path's own body (the moved drag has ALREADY written the trim,
    // per motion event and under no width rule at all, so its end runs the
    // sweep's commit tail — where a coincident stroke resets to the whole
    // song — and A COMMITTED SWEEP PUTS THE TRIM LAMP OUT, commit_region_sweep;
    // no minimum width stands, architect 2026-08-19). Any end
    // commits — finger up,
    // a touch cancel, capability loss; the platform's end split delivers
    // or drops the staged final frame, its record.
    //
    // THE DRAG STATE IS app.region_drag ITSELF, so a lost-button motion
    // arriving mid-gesture ends it through the pointer paths, every end a
    // commit either way.
    void begin_touch_region(const GuiPointerPlace& at);
    void update_touch_region(const GuiPointerPlace& at);
    void end_touch_region();



    // -- THE CANVAS'S HOVER AND THE MARKER'S FADE: THE BODIES OF THEIR ONE
    //    OWNER (the rule, the gate, the fade and the frames' cost at
    //    AppState::FaceFades, app_state.h; architect 2026-11-18 / 2026-11-20;
    //    definitions in input_pointer.cpp) -----------------------------------
    // THE POINTER'S HALF OF THE GATE, AND THE ONE EVERY HOVER LOOK ASKS —
    // "may a hover face show for the pen where it is now?": the pen hovering
    // in range (AppState::pointer_in_window: every leave drops it, the
    // pen's HOVER_EXIT among them; every motion sets it, a finger's too —
    // its contact's motions carry the held button, and the one unheld
    // motion a finger delivers, its hard end's lost-button motion, is
    // followed in the same delivery by the leave, which drops the bit
    // before any tick or frame), NO CONTACT DOWN (the logical button as the
    // last pointer event delivered it; a contact the touch layer keeps to
    // itself — a pan, a pinch, a sweep — ended the hover
    // through the leave first), THE BARREL NOT HELD (pointer_barrel_held_,
    // the bit's one description: a press carrying the barrel is a consumed
    // no-op on every surface that hovers, so nothing hovers under it —
    // architect 2026-11-20: "good"). It names no surface: each surface's
    // own walk adds what a press there would meet (the marker's walk below,
    // through main_page_takes_press_at_pointer).
    // EVERY HOVER OF THE CANVAS FOLLOWS THE PLATFORM'S HOVER ALONE
    // (architect 2026-11-30: "numbers that point at something that andoird
    // would not do (eg, hover lathc after a lift) shoudl be reconsidered by
    // you and removed if found to be against andoird philosophy"; stock,
    // View.onHoverEvent: a view's hovered state is set at
    // ACTION_HOVER_ENTER and cleared at ACTION_HOVER_EXIT, no travel asked
    // between): a hover shows from the pen's arrival in range to its leave,
    // under this gate and each surface's own terms, and nothing else holds
    // it back. AFTER A LIFT the pen is the pointer where it lifted (the
    // lift is no leave: the rule at platform_android.cpp's hover arm), so
    // what the pen is over lights at once, the thing just pressed included,
    // and follows the pen's hover reports from there.
    // THE INVENTORY — EVERY HOVER LOOK THE CANVAS SHOWS, ITS ONE STATEMENT
    // (every other site points here; the chrome's own hover is the
    // system's, its views' business):
    //   * THE MARKER'S FACE, THE ONE FADING FACE (architect 2026-11-21:
    //     "The markers could get a hover action"; AppState::FaceFades, the
    //     gate, the key, the fade and the damage; the walk walk_hover_face):
    //     A MARKER'S FLAG a tap at the pen's real place would act on — the
    //     press's own hit, the flag as painted (hit_test_flag's walk), the
    //     rightmost on top; enabled or disabled, selected or not, struck or
    //     not, a live column's marker or an `h` view item — the whole flag
    //     and its stem where the playhead's line is one toward its look's
    //     hovered fill, the label keeping its
    //     ink (resolve_flag_face's table),
    //     on the canvas's hover curve (in from nothing over 80 ms, out a drop
    //     to the resting share then 80 ms; FaceFades' head), the walk's one
    //     hit for it and for the hover line
    //     (plain_lane_press_at). The main page's gate (hover_admitted and
    //     main_page_takes_press_at_pointer); no marker hovers under the
    //     barrel.
    //     THE PLAYHEAD'S BAR IS NO FACE (architect 2026-11-21: "very hard
    //     to see ... very hard to stably trigger"): over it the hover line
    //     stands, as a tap there places the playhead.
    //   THE WAVEFORM'S HOVER LINE shows too, NOT A FACE EITHER (architect
    //   2026-11-21: "the waveform itself could ... show where the
    //   cursor would be if I tapped or if I zoomed"): its own walk and its
    //   own one-value state (walk_hover_line, run inside walk_hover_face and
    //   again ahead of every frame; AppState::HoverLine), the look, the place
    //   rule and the damage at render.h's render_hover_line. A 4-U line
    //   down the canvas alone, WITH ITS BAR IN THE LANE (the playhead's
    //   bar's shape in the line's tone; architect 2026-11-21: "for
    //   symmetry"; the bar 2026-12-03), at the exact place the
    //   playhead would land WHEREVER A TAP AT THE PEN'S PLACE WOULD MOVE THE
    //   PLAYHEAD — the pen over the waveform, over the ruler (the
    //   playhead's bar included), over the marker lane where no marker
    //   is hit (the marker's face's one hit: where a marker hovers no line
    //   stands) — AT ONCE, WITH NO FADE, under the pointer's half of the
    //   gate LESS THE BARREL (pen_hovers), the main page taking a press
    //   there and the zoom's seat not standing; THE BARREL'S ONE EXCEPTION
    //   (pointer_barrel_held_): with it held the line shows over the
    //   waveform alone, where the zoom would anchor, with no bar
    //   (architect 2026-11-21: "no triangle hover while barrel is held").
    //   NOTHING ELSE ON THE CANVAS LIGHTS BY HOVER: a marker's stem, the
    //   ruler, the waveform itself.
    // THE PEN'S HOVER END BEFORE A TIP DOWN DARKENS NOTHING A FRAME COULD
    // SHOW (architect 2026-10-10, a hovered face blinking under his S Pen's
    // touch-down): the platform sends a HOVER_EXIT just
    // before every tip DOWN, in a delivery of its own, within one
    // millisecond of the DOWN on his glass (traced 2026-10-10, six taps; the
    // figures at THE POINTER LEAVE'S THREE FIRES, input_core.h), so a frame
    // may paint between the two. That leave starts the hovered marker's
    // exit as every leave does, and the DOWN ends the hover as every
    // contact does (its press on a flag then holds it pressed,
    // AppState::FaceFades' THE HELD FLAG), so the marker's exit is the same
    // whichever comes first and a frame between them shows nothing the
    // DOWN's own would not but the press.
    bool hover_admitted() const;
    // THE SAME HALF LESS THE BARREL TERM — the pen in range, no contact
    // down: hover_admitted is this and the barrel not held; the waveform's
    // hover line reads it alone and takes the barrel on its own terms
    // (walk_hover_line below; pointer_barrel_held_'s one exception).
    bool pen_hovers() const;
    // THE MAIN PAGE'S REFUSALS OF A PRESS AT THE POINTER'S PLACE, each one
    // the press router (on_button_press) meets before any well target's
    // claim (2026-11-20): A VEIL — a modal (a question, an editor, the
    // progress page: nothing behind one is pressable) or an overlay (the
    // render player, the picker's contents, the score viewer); NO AUDIO, or
    // a load
    // running (the router's `app.loading || audio.total_frames() <= 0`);
    // A LIVE DRAG (the marker drag, a region gesture — the
    // router's "a second press during a drag is ignored"); A SLIDE IN FLIGHT
    // (canvas_scroll.h's THE SLIDE: a press there is the slide's catch,
    // swallowed, so the canvas's hover is off while it flies). The marker's
    // face's and the hover line's half of the gate (hover_face_live,
    // walk_hover_line).
    bool main_page_takes_press_at_pointer() const;
    // THE WAVEFORM'S HOVER LINE (AppState::HoverLine, the state; the look,
    // the order and the place rule at render.h's render_hover_line;
    // architect 2026-11-21; definitions in input_pointer.cpp):
    //   walk_hover_line — THE WALK: the gate's answer (pen_hovers,
    //     main_page_takes_press_at_pointer, the zoom's seat not standing,
    //     then the barrel's fork — not held, a plain press there placing the
    //     playhead, Tap; held, over the waveform where a tip-down seats the
    //     zoom, Anchor), handed to the setter. Run inside walk_hover_face
    //     (its every caller) and again by settle_face_fades ahead of every
    //     frame. walk_hover_line_on is its body on a lanes' answer already
    //     asked (walk_hover_face's one hit, which the marker's face reads
    //     too); walk_hover_line asks it itself.
    //   set_hover_line — THE ONE SETTER: the place stored; where the line's
    //     derived place (GuiPaintHandler::hover_line_x) or whether its
    //     bar stands differs from the one last declared, the line's
    //     cells as last painted and its new cells damaged
    //     (Viewport::invalidate_hover_line), and its bar's painted box
    //     in the lane as last painted and as it now stands
    //     (Viewport::invalidate_hover_handle; architect 2026-11-21),
    //     nothing else.
    //   plain_lane_press_at — "what would a plain press here do in the
    //     lanes?" past the main page's refusals: place the playhead (Places:
    //     the line's Tap — the whole ruler band, the playhead's bar among
    //     it, whose head drag's motionless release is that placement,
    //     architect 2026-11-21), run a flag's click (Marker, with
    //     its cue's key: the marker's hover — a trim flag's among them,
    //     first in the ruler's strip, its key in the trim flags' listing),
    //     or nothing — the two press
    //     routers' own tests mirrored beside on_button_press (the lines it
    //     mirrors named there), ONE HIT for the line and the marker's face
    //     (architect 2026-11-21).
    struct PlainLanePress {
        enum class Kind : uint8_t { None, Places, Marker };
        Kind   kind = Kind::None;
        CueKey key{};   // Marker's: the hit flag's (FlagHitRect::key)
    };
    void walk_hover_line();
    void walk_hover_line_on(const PlainLanePress& lane);
    void set_hover_line(AppState::HoverLine::Place place);
    PlainLanePress plain_lane_press_at(const GuiPointerPlace& at) const;
    // THE WALK: the marker the pen is on now, under both halves of the gate,
    // handed to the one setter. Run on every pointer
    // motion (on_motion's head, above every branch: a held button answers
    // none), on every tick (the stashes move with no pointer event) and at
    // every pointer leave (main.cpp's hook: none, so the face fades out).
    // The waveform's hover line's walk rides it, after the faces'
    // (walk_hover_line_on), THE LANES'
    // ONE HIT (plain_lane_press_at) asked once here for the line and for
    // the marker's face alike.
    void walk_hover_face();
    // THE CLOCK, on the run loop's tick (main.cpp): the walk, then
    // settle_face_fades, then every fading record's value stored at now;
    // the lanes' compare at the body's end
    // (GuiPaintHandler::damage_lane_hovers: damage alone, the cache
    // repainted by the frame it invites); a fade that lands stops.
    void tick_face_fades();
    // THE SETTLE: a marker's record at rest, or one whose cue the lane no
    // longer lays out, dropped; the hovered marker let go where no press
    // would act on it; the waveform's hover line re-walked (walk_hover_line, its settle). Two callers: the
    // clock's first half, and THE FRAME'S SETTLE AHEAD OF EVERY FRAME (the
    // pre-paint hook, main.cpp: a command can raise a modal and be painted
    // in the same pass, before any tick).
    // NOT THE LANES' REPAINT (GuiPaintHandler::sync_lane_hovers, the flag
    // cache's one repaint a frame): that is the pre-paint hook's own step,
    // after the owed plate rebuild (architect 2026-11-21). A
    // marker's weight as painted is never this body's: the lane's painter
    // reads the stored mix (GuiPaintHandler::cue_hover_of). AND THE HELD
    // FLAG'S SETTLE (settle_held_flag) at its head.
    void settle_face_fades();
    // THE HELD FLAG (AppState::FaceFades' THE HELD FLAG): hold_flag_at, at a
    // press on a flag that acts, holds the flag the press's own walk finds
    // at the pointer's real place (hit_test_flag_rect's key) PRESSED;
    // settle_held_flag turns it DRAGGED while a marker drag, a tempo drag,
    // a value drag or a trim flag's drag stands and lets it go once no
    // contact is held (AppState::pointer_button_held). (A trim flag's press
    // holds its flag itself, run_trim_flag_press.)
    void hold_flag_at(const GuiPointerPlace& at);
    void settle_held_flag();
    // A FLAG'S CORNERS IN MOTION (render.h's FlagCornerMorphs, the rule;
    // AppState::flag_corners, the records):
    //   step_flag_corners — the pre-paint hook's, at the painting frame's
    //     own time beside the other springs: every running record stepped
    //     on the theme's fast spatial spring (landed at once with the
    //     system's animations off).
    //   lower_flag_seats — the pre-paint hook's last word on the lane,
    //     after the frame's passes (the owed rebuild, the flag cache's
    //     check, the in-place repaint) have read them: the seat and the
    //     drag's re-key lowered.
    //   settle_flag_corners — the settle's (settle_face_fades, on every
    //     tick and ahead of every frame): a record goes once its spring
    //     rests and its flag is painted at its value, or where no laid-out
    //     flag holds its key (deleted, moved, off the lane: no ghost).
    void step_flag_corners(int64_t frame_ns);
    void lower_flag_seats();
    void settle_flag_corners();
    // A FLAG ENTERING, EXITING OR RESIZING (render.h's FlagWidthMotions,
    // the rule; AppState::flag_widths, the records):
    //   step_flag_widths — the pre-paint hook's, at the painting frame's own
    //     time beside the other springs: EVERY ENTER AND EXIT LANDS
    //     (land_enters_and_exits, a Move with them) where a store was written
    //     by a road that asks nothing (the stores' generations against the
    //     ones the last asking act recorded, which are then the stores'; a
    //     resize stands, its pass following such a write), EVERY RECORD
    //     (land_all) where the system's animations are off or a page of the
    //     chrome stands over the lanes or no audio (canvas_scroll_veiled),
    //     EACH FLAG'S OWN (land_flag_records) while the history view stands;
    //     else every running record is stepped on the theme's fast spatial
    //     spring, an exit landing at 0 at its first crossing of it (no
    //     bounce), and a Move on the default spatial spring or on its hold
    //     posture's flight's share (render.h's A MOVE). A MOVE A HELD KEY'S
    //     RUN PACES is stepped by its pace and lands at its arrival, and the
    //     system's animations going off does not land it (render.h's A MOVE,
    //     UNDER A HELD KEY'S RUN).
    //   settle_flag_widths — the settle's (settle_face_fades): an enter or a
    //     resize goes once its spring rests and its flag is painted whole,
    //     or where no laid-out flag holds its key; an exit once it rests at 0
    //     and the cache shows nothing of it.
    void step_flag_widths(int64_t frame_ns);
    //   tick_flag_move — the tick's, beside the trim's: while a Move runs
    //     (render.h's FlagWidthMotions, A MOVE) the waveform's area declared,
    //     which invites each frame; nothing at rest.
    void tick_flag_move();
    void settle_flag_widths();
    // THE WALK'S PARTS (each rule at its definition): the hover's setter,
    // which turns the marker the pen left and the one it reached at one
    // instant; the face's half of the gate, "would a press on this marker
    // act now"; and the marker under the pen by the lanes' one hit.
    void set_hover_face(const AppState::FaceFades::Face& face);
    bool hover_face_live(const AppState::FaceFades::Face& face) const;
    // Whether a face's key names a flag laid out now — a marker lane's cue
    // the last pass laid out, or a trim flag standing as painted: the
    // settle's "no ghost" test and a trim flag's half of the gate.
    bool face_key_laid_out(const CueKey& key) const;
    AppState::FaceFades::Face
        hover_face_under_pointer(const PlainLanePress& lane) const;
    // The two scrubs' "a gesture here takes the knob", each one's own
    // refusal (one owner each; the Scrub door's Begin reads it).
    bool player_scrub_takes_press() const;
    bool score_scrub_takes_press() const;

    // N2's diagnostic (architect 2026-11-17; the gate and his words at the
    // definition, input_pointer.cpp): the PLAY key's tap's dispatch with its
    // one stderr line, to be removed once N2 is understood.
    void n2_play_key_dispatch(int tapped_glyph, GuiKey key,
                              GuiInputState chord, bool held_to_shift);

    // -- THE MATERIAL CHROME'S COMMANDS (architect 2026-11-29, the port to
    // real Material 3 components; ui_command.h owns the vocabulary) ---------
    //
    // on_ui_command is THE DOORS' ONE SWITCH (input_ui_commands.cpp), called
    // on the loop thread for each command in its place among the touches
    // (main.cpp's hook). Each door's gates are stated at its definition; the
    // rule they share is the command's session, compared with the live
    // surface's before anything runs.
    void on_ui_command(const GuiUiCommand& cmd);
    // THE KEY TAP'S DOOR (input_pointer.cpp, beside the chord table): the
    // roster key at `index`, `held` the chrome's long click (or the menu's
    // row that is a key's hold), `glyph` the
    // glyph index the key wore. Its refusals and its road are at the
    // definition.
    void ui_key_tap(int index, bool held, int glyph);
    // A MENU'S OPEN'S DOOR (GuiUiCommand::Kind::MenuOpen; input_pointer.cpp,
    // beside the key tap's): one of the main page's two menus' keys clicked,
    // its popup opening. Its refusals and its one act, the stop of a live
    // play, are at the definition.
    void ui_menu_open();
    // THE ROSTER KEY'S ACT (input_pointer.cpp), what the tap runs once its
    // refusals have passed: `index` names the key, `glyph` is the glyph the
    // key wore at the tap, `held` the chrome's hold verdict.
    void run_roster_key(int index, int glyph, bool held);
    // NO ROSTER KEY: the index the two veils below take for a menu's key,
    // which is no roster key and which no overlay admits.
    static constexpr int kNoRosterKey = -1;
    // THE ROSTER KEY'S VEIL (the terms at the definition): true while an
    // editor, an overlay that does not admit the key, or the progress page
    // stands. `index` a roster key's, or kNoRosterKey.
    bool roster_arm_veiled(int index) const;
    // THE PAGE'S TERMS OF THE TWO DOORS, a key's tap's and a menu's open's,
    // stated once (the definition): a contact on the canvas, a question, and
    // the veil above. `index` a roster key's, or kNoRosterKey.
    bool key_door_veiled(int index) const;
    // THE DOOR'S STOP (the definition; the rule at GuiPlaybackLifecycle::
    // stop_playback_if_playing's declaration, EVERY KEY'S PRESS STOPS): the
    // one stop body run for an admitted tap of `b`, Play's own and an
    // overlay's opener's left out. True where it met the user's play or the
    // car's loop (the definition says why a standing A/B audition is not
    // counted).
    bool stop_play_at_key_door(RedesignButton b);
    // THE DOOR'S STOP MET A PLAY (ui_key_tap, its one writer: raised around
    // the one act the tap runs, lowered behind it): the admitted tap in hand
    // found the user's play or the car's loop running and the door ended it
    // ahead of the key's act. ONE READER, the skips' body
    // (run_playhead_end_jump), whose refusal of a form that would change
    // nothing counts the stop among the form's writes: the stop having run
    // at the door, the body reads it here.
    bool key_door_stopped_play_ = false;
    // A MATERIAL SCRUB'S GESTURE AS IT STANDS (on_ui_command's Scrub door,
    // its one writer and reader): the scrub's session, whether the knob's
    // taking paused a sounding transport, whether the knob has moved, and
    // the page the score viewer showed when it was taken, and THE POSITION
    // THE KNOB CARRIES on a time scrub (`carried` once a Move has placed it:
    // the drop's position in the SCRUB section's units, which the section
    // shows while the drag holds the knob). `active` false between gestures.
    struct UiScrub {
        bool     active     = false;
        uint64_t session    = 0;
        bool     was_live   = false;
        bool     moved      = false;
        int      press_page = 0;
        bool     carried    = false;
        int64_t  position   = 0;
    };
    UiScrub ui_scrub_;
    // THE CARRIED POSITION OF A LIVE TIME SCRUB OF `session` (the SCRUB
    // section's writer asks, write_scrub): the knob's place while a drag
    // holds it, nothing otherwise.
    std::optional<int64_t> ui_scrub_carried(uint64_t session) const {
        if (!ui_scrub_.active || !ui_scrub_.carried ||
            ui_scrub_.session != session)
            return std::nullopt;
        return ui_scrub_.position;
    }

    // -- THE SCORE VIEWER'S INPUT HALF (2026-10-26; the model and the acts
    //    are score_viewer.h's, the bodies input_key_dispatch.cpp and
    //    input_pointer.cpp) --
    // THE VIEWER'S KEY ROUTER — the whole vocabulary while it stands, the
    // render player's shape (architect 2026-10-30): the one key that
    // reaches it is the SCORE key's tap, bare `m`, which closes it; every
    // other key is consumed. The viewer's acts are its controls row's
    // buttons (the OverlayAct door, run_overlay_button) and the page scrub's
    // (the Scrub door).
    void route_score_viewer_key(GuiKey key, GuiInputState mods);
    // THE PROMPT'S ROADS INTO THE VIEWER (prompt.cpp, which holds this
    // handler and not the viewer): the exit road's teardown, the range
    // reset's Clear and the delete's Delete (CLEAR RANGE's press and hold,
    // architect 2026-12-10; GuiScoreViewer::confirm_reset, confirm_delete).
    void close_score_viewer();
    void confirm_score_reset();
    void confirm_score_delete();
    // THE WINDOW'S CLOSE ROAD — the platform's close request (Android's
    // Back) through main.cpp's set_on_close. It ends any live pointer gesture
    // and runs the close owner
    // (GuiPrompt::request_close with the exit target), which raises the
    // unsaved-work prompt when the project is dirty and exits otherwise. The
    // reasoning for each step is at the definition (input_pointer.cpp).
    void on_window_close();
    // THE LOAD CONFIRMATION'S TWO ANSWERS (2026-08-28), called by GuiPrompt
    // through its back-pointer when the LOAD_IN_PLACE_CONFIRM prompt answers
    // Load or Cancel. ONE PROMPT BODY, TWO SUBJECTS (2026-08-29: the
    // player's highlighted batch entry, and the `h` view's viewed walk
    // member): the Load forks on which subject the raise parked and the Cancel
    // drops both. The two roads' contracts are at render_player_load_in_place
    // and history_load_in_place.
    void confirm_load_in_place();
    void cancel_load_in_place();
    // THE RENDER PLAYER DELETE'S TWO ANSWERS (architect 2026-09-29; one
    // render's delete 2026-11-25), called by GuiPrompt when
    // RENDER_PLAYER_DELETE_CONFIRM answers. Delete hands the parked subject
    // to its act — a parked render to GuiRenderPlayer::delete_render, a
    // parked final render to GuiRenderPlayer::delete_archived_render
    // (architect 2026-12-08), parked folders to
    // GuiRenderPlayer::delete_batch_folders (each unloads a bound item whose
    // file goes, removes what it names and rebuilds the listing); Cancel
    // drops every subject. The raise is render_player_delete.
    void confirm_render_player_delete();
    void cancel_render_player_delete();
    // THE PLAY RENDERS KEY'S HOLD'S TWO ANSWERS (architect 2026-12-18),
    // called by GuiPrompt when BATCH_FOLDERS_DELETE_CONFIRM answers. Delete
    // hands the parked folders (AppState::RenderPlayer::
    // pending_batch_folders_delete) to the one removal
    // (GuiRenderPlayer::remove_batch_folders) and then refreshes the key's
    // remembered bits (GuiRenderPlayer::refresh_remembered_renders), the
    // player staying down, nothing listed, no notice of a success; Cancel
    // drops the parked folders and does nothing else. The raise is
    // raise_batch_folders_delete.
    void confirm_batch_folders_delete();
    void cancel_batch_folders_delete();
    // THE TRIM PRESETS LIST'S TWO CONFIRMATIONS' ANSWERS (architect
    // 2026-10-28), called by GuiPrompt when TRIM_PRESET_DELETE_CONFIRM
    // or TRIM_PRESET_SAVE_CONFIRM answers: Delete removes the parked
    // preset (AppState::FolderOverlay::trim_pending) and lights NO ROW
    // after it (architect 2026-11-27: "None"), the list's scroll kept where
    // the rows allow; Save gives the
    // parked preset the active tab's trim, its name kept. Each writes the
    // file whole and re-lists, the list standing. Cancel drops the parked
    // row and changes nothing. The raises are trim_presets_delete and
    // trim_presets_save.
    void confirm_trim_preset_delete();
    void confirm_trim_preset_save();
    void cancel_trim_preset_confirm();
    // THE PROJECTS PAGE'S DELETE'S TWO ANSWERS (architect 2026-12-08),
    // called by GuiPrompt when PROJECT_DELETE_CONFIRM answers, the question
    // already down: Delete acts on the parked row
    // (AppState::FolderOverlay::project_pending; the act's whole contract
    // is at projects_delete, the raise, in THE PICKER's block below);
    // Cancel drops the parked row and changes nothing, the page standing as
    // it stood.
    void confirm_project_delete();
    void cancel_project_delete();
    // A REOPEN'S CLOSE ANSWERED CANCEL (architect 2026-12-09), called by
    // GuiPrompt when the unsaved-work question of a REOPEN-targeted close
    // answers Cancel, the question already down: the seated reopen unseated,
    // the name (AppState::reopen_project) and the open project's rename
    // seated with it (AppState::reopen_renames_project, the projects page's
    // Rename, commit_project_rename), so a rename never outlives its own
    // close; the page standing as it stood. On the Open act's own cancel the
    // name alone goes, which that act's next press seats again.
    void cancel_reopen_close();
    // THE PULL CONFIRMATION'S TWO ANSWERS (architect 2026-10-19), called by
    // GuiPrompt through its back-pointer when PULL_CONFIRM answers: Pull runs
    // the parked plan (AppState::pending_history_pull) through
    // run_history_pull and reloads the piece; Cancel drops it and changes
    // nothing.
    void answer_history_pull();
    void cancel_history_pull();

    // WHAT CLOSES BEFORE THE QUIT QUESTION, the editors' half (2026-08-28):
    // every standing keyboard-modal editor abandoned without committing, each
    // through its own exit-no-commit body. ONE CALLER, GuiPrompt::request_close
    // — the one close road, which the platform's close (Back), Revert and
    // Open Project's commit all reach — so no road restates
    // the step and none can forget it. At most one editor can stand at a time
    // (each opener refuses under the others), so the chain runs exactly one
    // body; every one of them is is_active-guarded, which makes the whole call
    // a no-op on the ordinary close and idempotent after a road that already
    // closed its own editor (the reopen commit's).
    void close_modal_editors_no_commit();
    // AND THE PICKER'S HALF, the same road one line up in request_close: the
    // one close body of the field-less picker (the contract is with the
    // picker cluster below, private beside its openers); public for that one
    // caller, exactly as the editors' body above is.
    void close_picker();
    // THE LINE EDITOR'S ONE WORD (AppState::value_page): the standing
    // list's owner tag, written by the four openers of a line editor from a
    // list before their close.
    void seat_value_page();

    // END every in-flight pointer gesture through its own RELEASE body — a
    // commit, never a cancel: pointer gestures have no cancel (the rule is stated
    // at on_key's drag-modal statement). The marker drag commits its proposed
    // position with its undo entry, the value drag and the tempo drag commit,
    // the sweep commits the trim it wrote, the navigation press
    // (scroll_drag) disarms crossed or not (a crossed press began nothing),
    // and the marker pending disarms (its click already committed at its
    // press, so only its drag and its release-side seed die here — stated at
    // the definition).
    // No-op when nothing is live. Definition beside
    // on_button_release in input_pointer.cpp (same end owners, same order).
    // FOUR CALLERS, THE ONE ENUMERATION: the window's close road
    // (on_window_close — the platform's close, Back), main.cpp's resize
    // callback, on_history_prefetch_ready's FAILED-SCAN closer and
    // tick_file_drop's take-up of an offered file. Close ends the gestures
    // before raising the prompt, so none is left live under it; resize ends
    // them before the geometry rebuild, whose new samples-per-pixel would
    // otherwise make the next motion derive its delta across two coordinate
    // systems; the last two arrive on their own clock (a poll, the tick), can
    // land mid-gesture where no key can, and so end the gestures by hand (the
    // reasoning is at each site).
    void finalize_active_drags();

    // Arm THE SWEEP at a press — THE ONE ARM, serving its one entry (the
    // TRIM arm lamp's touch sweep, architect 2026-11-07). `anchor_x` is the
    // press's REAL place on the strip (waveform-relative, in range — the
    // caller has refused the gutter; architect 2026-11-15, the no-grid
    // arc), from which THE ARM ITSELF authors the fixed end of every trim
    // pair the sweep writes: RegionDragState::anchor_source_frame through
    // sweep_trim_frame_at_x, the sweep's one column->trim route. `at`
    // is the press's place for the press-becomes-drag threshold. THE PRESS
    // WRITES NO TRIM AND SEATS NO PLAYHEAD (architect 2026-11-07).
    // ONE CALLER: the former's press half, the armed sweep's
    // begin (begin_touch_region). The LOWER
    // half is on the sweep's surface too (2026-08-13: "... should also be allowed in the lower
    // half, for consistency"); its PLAIN tap is the pending click, whose
    // motionless release runs the one-shot scrub.
    void arm_region_drag_at(double anchor_x, const GuiPointerPlace& at);

    // THE ADD SEL SWEEP'S ARM (architect 2026-11-10) — the
    // selection former's press half, arm_region_drag_at's twin on the same
    // record (RegionDragState::select): `anchor_x` the down point's real
    // place (waveform-relative, in range — the caller has refused the gutter),
    // `at` the press's place for the shared threshold, and THE SELECTION
    // STANDING NOW snapshotted as the union's fixed half — in the `h` view
    // the view's own set and focus, the arm recording the view
    // (RegionDragState::history; architect 2026-11-27). IT WRITES NOTHING
    // ELSE: no deselect (the sweep only adds), no playhead, no stop. ONE
    // CALLER: begin_touch_region under the lit ADD SEL lamp.
    void arm_selection_sweep_at(double anchor_x, const GuiPointerPlace& at);

    // THE ADD SEL SWEEP'S PER-MOTION BODY (architect 2026-11-10): the pen's
    // real place stored first (RegionDragState::pen_x, the
    // sweep highlight's moving end, architect 2026-11-12) with the canvas
    // damage its move owes, then the membership recomputed at `pen_x`
    // (waveform-relative, held in [0, w] by the caller; architect
    // 2026-11-15, the no-grid arc) through the Selection mutator — in the
    // `h` view the view's own pair and the flag cache's refresh (architect
    // 2026-11-27) — and
    // only when the membership or the focus moved. The rule is at the definition
    // (input_pointer.cpp). ONE CALLER: apply_region_drag_motion past the
    // shared gate on the `select` former.
    void apply_selection_sweep_to(double pen_x);

    // THE SWEEP'S ONE MOTION PATH, hoisted for its two drivers (2026-08-12, the
    // touch half): on_motion's region branch (pointer motion under the held
    // button, past its own button-lost arm) and update_touch_region (the
    // platform's per-frame region hook, which never has a button to lose). The
    // whole live body: the shared drag gate from the press/down point
    // (moved latches once), the moved-drag double-click-candidate clear, the
    // moving endpoint at the pointer's real place through the click->frame basis, THE
    // TRIM WRITE from the anchor to that endpoint (write_trim_from_sweep) — and
    // NO PLAYHEAD WRITE (architect 2026-11-07); on the ADD SEL former (RegionDragState::select,
    // 2026-11-10) the selection's recompute at that place in the trim
    // write's place (apply_selection_sweep_to). Caller guards active. The write's
    // own repaint is the waveform area's, mid-gesture, so the canvas's sweep
    // highlight — the sweep's picture (RegionDragState, app_state.h;
    // architect 2026-11-12) — tracks the stroke live; the scrim holds the
    // press's trim until the lift (AppState::trim_scrim). (No trim
    // sweep runs in the `h` view and its ADD SEL sweep takes the selection
    // branch, so no carve-out stands.)
    void apply_region_drag_motion(const GuiPointerPlace& at);

    // THE SWEEP'S ONE END OWNER — every end path calls it (clean release,
    // button lost in on_motion, the touch hook's end, and the force-end
    // finalizer), so the disarm and the commit cannot fork. FIRST, either
    // former, the standing sweep highlight's rect is damaged before the
    // record resets (sweep_highlight_rect; architect 2026-11-12: the lift
    // takes it away at once). A sweep that WROTE
    // a bound runs the shared trim commit tail (commit_trim_mutation: the
    // crossed/coincident reset, the repaint, the target-render trigger; no
    // playhead write) — AT THE END ONLY. A sweep that wrote nothing — motionless or refused by
    // geometry — runs none of that tail. A sweep that MOVED puts the TRIM arm
    // lamp out (2026-11-07). THE ADD SEL SWEEP ENDS HERE TOO (the `select`
    // former, architect 2026-11-10): no trim tail; a moved
    // sweep puts ADD SEL out, and one whose span holds a member it added
    // stops a live play and lands the playhead on the focus — in the `h`
    // view the view tap's landing and no stop (architect 2026-11-27). The
    // per-case reading is at the definition.
    void commit_region_sweep();

    // THE PLACEMENT'S PLAYHEAD HALF, and the whole of what the live routes
    // and the `h` history mode's own have in common: drop the
    // playhead at the clicked place, stopping a live play first (architect
    // 2026-10-06: a pointer or touch placement stops playback, the class at
    // stop_playback_if_playing's declaration; the stop sits past the gutter
    // refusal, ahead of the write — the ONE site for every placement route).
    // NO selection, NO
    // drag arm — each caller owns those, which is what lets the
    // mode reuse this recipe without inheriting a sweep it must not have.
    // ITS ROUTES: the DEFERRED CLICK ACT
    // (run_nav_click_act, its two placement
    // arms — the lower half's release runs the SCRUB arm, which returns above
    // this body) alone; the armed sweep's begin seats no playhead
    // (architect 2026-11-07, the rule at the head of input_trim.cpp).
    // `click_rel_x` is x - waveform_area.x; the gutter (click_rel_x outside
    // [0, area.w)) seats nothing and stops nothing.
    // THE CLICK FAMILY TAKES THE REAL PLACE (architect 2026-11-15, the
    // no-grid arc): `click_rel_x` here and in the two siblings below
    // (scrub_press_at, create_marker_at_empty_lane) is the click's real x on
    // the strip, waveform-relative, handed on to the family's one
    // conversion (playhead_frame_at_click_x, input_pointer.cpp).
    // `head_drag` (architect 2026-11-16, the beats) says the act is the
    // bar's drag's step, which runs it at every motion: the movement
    // then goes through the owner's drag entry (Viewport::drag_playhead_to
    // — the same movement, the playhead's own narrow damage); false, the
    // click's placement entry (Viewport::place_playhead_to).
    void place_playhead_at_click_column(double click_rel_x, bool head_drag);

    // ARM THE NAVIGATION SURFACE'S PLAIN PRESS — the pending click (contract
    // at ScrollDragState, app_state.h; the deferred act below). Records the press and its three
    // surface facts and does nothing else. `scrub_release` is the waveform's
    // LOWER half (2026-08-13): the motionless release runs the audition scrub
    // instead of the placement, which is the halves' one difference.
    void arm_nav_press(const GuiPointerPlace& at, bool history,
                       bool seed_empty_lane, bool scrub_release);

    // THE PLACEMENT LANES' PRESS (architect 2026-09-25: the ruler and the
    // marker lane are no navigation surface): arm_nav_press, so the
    // motionless release runs the click act (and the empty-lane seed when
    // `seed_empty_lane`) and a crossed press runs nothing, the no-op every
    // pending's crossing is (architect 2026-10-30; contract at
    // ScrollDragState, app_state.h) — but for the HEAD DRAG
    // (`head_drag`, a plain press on the playhead's head as painted, architect
    // 2026-10-09): past the slop each motion runs the click act at the
    // pointer's column (ScrollDragState::head_drag).
    void arm_placement_press(const GuiPointerPlace& at, bool history,
                             bool seed_empty_lane, bool head_drag = false);

    // THE ONE-FINGER ZOOM'S LEVEL RULE — `base_level - dx/rate` at the
    // scale-resolved rate (nav_zoom_px_per_level(), whose scaling argument
    // is at that accessor; RIGHT zooming in — the pinch's own sign, at
    // ScrollDragState's head), pre-clamped into the chokepoint's window, and
    // the travel the clamp refused (`over_px`, device px signed as `dx`:
    // positive where the zoom-in limit refused rightward travel, negative
    // where the zoom-out limit refused leftward; 0 inside the window) — read
    // by apply_touch_nav_update under ctrl off the live level, and by the
    // barrel zoom's fling off the lift's level (step_canvas_scroll), so the
    // drag and its fling turn travel into levels by one rule. Defined in
    // input_pointer.cpp.
    struct NavZoomStep {
        double level   = 0.0;
        double over_px = 0.0;
    };
    NavZoomStep nav_drag_zoom_level(double base_level, double dx) const;
    // THE ZOOM PIVOT'S RE-SEAT (A), A PLACEMENT THE WALLS REFUSED — after a
    // zoom placement of `anchor_sample` at `anchor_col`: a settled start
    // other than the lattice point nearest the requested one is the
    // chokepoint's wall, and the held column follows the frame through
    // rebind_zoom_pivot_into_waveform (below), the stem's damage owed where
    // the rebind moved the frame. One owner for the touch zoom's frames and
    // the barrel zoom's fling; the rule's record is at apply_touch_nav_update's
    // zoom arm (input_pointer.cpp).
    void reseat_zoom_pivot_after_placement(double& anchor_sample,
                                           double& anchor_col);
    // THE ZOOM PIVOT'S RE-SEAT AND EDGE TRICK — a song-frame pivot's column
    // under the live viewport, clamped into the waveform with the pivot
    // REBOUND to the edge pixel's content when it clamps; returns the column,
    // which the caller stores as the held one. One owner for the pinch and the
    // one-finger touch zoom, read at their two re-seats alone (2026-10-31, the
    // column held with the frame; TouchNavZoomState); the reversibility
    // record is at the definition (input_pointer.cpp).
    double rebind_zoom_pivot_into_waveform(double& anchor_sample) const;

    // THE DEFERRED CLICK ACT — the motionless navigation-surface release's
    // whole body, running THE PRESSED HALF'S OWN ACT: the audition scrub
    // (lower half), or deselect (live) / mode-focus clear (`h` view), then
    // the placement above at the press's place, playback state
    // read at the act. The full contract is at the definition
    // (input_pointer.cpp). `head_drag` is handed on to the placement (above):
    // true from the bar's drag's step alone.
    void run_nav_click_act(double press_x, bool history, bool scrub_release,
                           bool head_drag);

    // THE MARKER CLICK ACT, AT THE PRESS (2026-08-17) — stop, the two-way
    // selection fork, the land, the PLAIN shape's
    // double-tap consume-open (architect 2026-11-21; against the
    // press-time candidate snapshot, its gates read live, the open EDIT's own
    // two opens), and the plain arm of PendingMarkerPress for
    // the drag the press may become and the seed its motionless release owes
    // (a consumed open arms nothing). TWO call sites, both in
    // on_button_press's marker claims: the ctrl toggle branch and the
    // plain branch. Contract at PendingMarkerPress (app_state.h),
    // reasoning at the definition (input_pointer.cpp).
    void run_marker_click_act(int hit, const GuiPointerPlace& at, bool ctrl,
                              const DoubleClickCandidate& dc_at_press);

    // THE PLAIN MARKER SELECT (2026-09-14) — the plain click's act whole (the
    // stop, the single-select, the land, the addressed cell `cell`) and
    // NOTHING the press arms: no PendingMarkerPress,
    // no double tap's seed or consume. ONE caller: run_marker_click_act's
    // plain arm. Definition in input_pointer.cpp.
    void run_marker_plain_select(int hit, MarkerCell cell);

    // WHETHER A PLAIN PRESS ON CELL `cell` OF A FLAG IS THE MEMBERSHIP
    // TOGGLE — the Add to Selection lamp's fold (architect 2026-08-18; it
    // stops at the payload box, 2026-09-19), the term's one spelling: read by
    // run_marker_click_act's `toggle`.
    bool plain_marker_press_toggles(MarkerCell cell) const {
        return app.add_to_selection && cell == MarkerCell::Payload;
    }

    // The empty marker lane's double-tap marker CREATE (architect
    // 2026-11-21), run at the SECOND PRESS from the lane's consume
    // in on_button_press: THE DROP at the tapped place — the copy-previous
    // drop in W, the lead-in reset in P, the same two bodies bare `s` and the
    // Drop key run, the drop's own rules all theirs (the warp coincidence
    // refusal, the phase resets' anything-goes, the edge refusal, the stop,
    // ADD SEL's spend, the single-select and the playhead land), in both
    // audio views on either column — the lock
    // gated silently, the drops' refusal cards raised.
    // Places the playhead at the clicked place first, then drops through the
    // standing _at_playhead paths so the create takes the full path (walls, undo,
    // selection, the lead-in offset) unchanged.
    void create_marker_at_empty_lane(double click_rel_x);

    // Pump half of the kill-and-park dispatch rule, reached through
    // GuiTargetRender's dispatch_pending_archival hook on every
    // worker-completion path. Dispatches the parked archival command
    // (app.pending_archival) when one is armed and the worker is idle: a
    // single render through dispatch_single_archival_render, a batch
    // through start_render_batch. Returns true iff a session was started, so
    // the caller leaves its own pending preview queued behind it.
    bool dispatch_pending_archival_command();

    // THE RENDER'S ONE CANCEL's body, key-free: cancel the running render
    // (worker cancel flag + batch finalize sentinel) and disarm the parked
    // archival command and the parked preview. Its one caller is the
    // progress page's Cancel (cancel_batch_progress); the definition says
    // why the worker is busy there.
    void cancel_archival_session();

    // True when ANY text editor is consuming printable keys — the settings
    // editor or the top-strip flag editor in ANY of
    // its kinds (unlike AppState::dialog_editor_session, which names the
    // line editor — the settings editor's buffer in its five kinds — and
    // omits the FlagPayload and IterBound kinds, the marker lane's).
    // keyboard_modal_editor_active delegates to this — see there for why the
    // two concepts are necessarily the same set.
    bool any_text_editor_active() const;

    // THE BARE `c` COMMAND, and the ONE owner of both its recipes: playback
    // stopped, then the working zoom centered on the playhead, with a focused
    // stop re-landed under it first. THE MODE FORK IS INSIDE — the live recipe walks the live stores
    // (repair_last_selected + jump_playhead_to_focused_marker), the history
    // mode's re-expression walks its own diff-flag list and its own focus — so
    // the call sites (run_center_key_command — the
    // centre key's act, which the live `c` arm, the mode's `c` claim, the
    // paired marches and the A/B audition's GuiAbAudition::apply_working_zoom
    // reach — and Ctrl+J's jump, which
    // calls it TWICE — once on the tab it leaves and once on the tab it
    // lands) share one decision instead of
    // spelling it each. Rationale at the definition.
    // THE ZOOM IS ALWAYS kWorkingZoomLevel. It puts out no lamp (a zoom
    // puts out none, architect 2026-11-25; darken_sweep_lamps).
    void run_center_command();
    // THE CENTRE KEY'S ACT (architect 2026-09-23): bare `c` (the live arm and
    // the `h` view's claim), the Center key's chord, both
    // steps of each paired march and the A/B audition's
    // three centrings (GuiAbAudition::apply_working_zoom, which arms the hold
    // like `c`) — run_center_command, which stops any play
    // first (architect 2026-09-29), then the HOLD posture armed whether or
    // not the centring could move the camera (AppState::camera_hold), so the
    // hold always stands on the resting playhead the command centred. The
    // other caller of run_center_command — Ctrl+J, which arms the hold at its
    // own tail — does not come through here. PUBLIC because the audition's
    // caller is another cluster: the audition opens each of its halves with
    // this act on the tab that half plays, run inside the switch's own frame
    // (ab_audition.h carries the rule and the ordering it owes the sequence).
    void run_center_key_command();

private:
    // THE CAMERA IN FLIGHT'S OWN STEPS (canvas_scroll.h's THE CAMERA IN
    // FLIGHT; the bodies in canvas_scroll.cpp, each stating its own part):
    // the landing seated for a decision (`owe` the plate's rebuild beside it,
    // an act's), a flight begun or retargeted, one frame placed, the flight
    // stopped where it stands under a contact, and the test for a writer
    // outside an act having moved the camera (the landing written back is a
    // free function, land_camera_flight_now, for the seats outside this
    // class). `with_blend`: the flight takes the share of the map's blend
    // the act's end has just started (canvas_scroll.h's THE CAMERA RIDES THE
    // BLEND). `run_paces`: with no blend taken, the act is a step of a held
    // key's run whose camera rides the run's pace in place of the spring
    // (canvas_scroll.h's A RUN'S STEP PACES ITS CAMERA; end_camera_act says
    // when). `leg_blend`, with `with_blend`: THE LONG WAY IN's start
    // (canvas_scroll.h's THE PACED SHARE) — the flight is a tap's, on the
    // spring, and the blend's paced share rides the flight's leg.
    // rebase_flight_leg: a later step of that run under a spring's flight,
    // the landing re-based at the pace and the spring untouched (the same
    // rule; its body says the rest).
    GuiCameraAct seat_camera_landing(bool owe);
    void         fly_camera(const GuiCameraPose& shown,
                            const GuiCameraPose& landing, bool was_flying,
                            bool with_blend, bool run_paces, bool leg_blend);
    void         rebase_flight_leg(const GuiCameraAct& a,
                                   const GuiCameraPose& after, uint64_t act,
                                   bool with_blend);
    void         place_camera_frame(double share);
    bool         stop_camera_flight();
    bool         camera_flight_overtaken();

    // ActiveBatch holds the batch render state machine (start_render_batch
    // and its lifecycle). Each entry is dispatched onto GuiAsyncRenderer and
    // the next entry fires from the worker-completion callback. The GUI
    // remains interactive between (and during) entries.
    struct ActiveBatch {
        std::vector<RenderRequest> reqs;
        std::string                label;
        // The one folder every cell of this batch publishes into, read off the
        // first request at the start (the sweeps compose one folder per batch
        // and stamp it on every cell). It outlives the requests, which are
        // moved onto the worker one at a time, so the batch's TAIL can still
        // ask whether the folder lists nothing — see dispatch_next_batch_entry.
        std::string                folder;
        int                        next_index = 0;
        int                        rendered   = 0;
        bool                       active     = false;
    };
    ActiveBatch batch_;

    // (RendersBatchScan / max_renders_batch_index live in renders_dir.h, the
    // scan being pure filesystem over the batch root that file composes, so
    // THE RENDER PLAYER'S OPEN reads the same "highest index" without a
    // back-pointer into this class; the function's own comment lists its
    // call sites. This class's members call it unqualified, renders_dir.h
    // reaching them through this header's own include.)

    // Start a multi-entry batch. Snapshots reqs + label, sets queue_running,
    // clears the cancel flag, dispatches the first entry. The on_done
    // callback advances the state machine. Empty reqs is a silent no-op.
    void start_render_batch(std::vector<RenderRequest> reqs,
                            std::string batch_label);

    // Worker-completion callback for batched entries. Increments counters,
    // observes cancellation, removes a FAILED cell's own partial output, and
    // either dispatches the next entry or finalizes the batch (clear progress
    // text, log summary). The cell's folder and basename are the dispatch's,
    // captured before the request was moved onto the worker: they name the
    // files this cell was to write, which is what a failure removes.
    void on_batch_entry_complete(RenderOutcome outcome,
                                 const std::string& cell_folder,
                                 const std::string& cell_basename);

    // Dispatch reqs[batch_.next_index] (or finalize when out of range / on
    // cancel). Caller must have already mutated batch_ so next_index points
    // to the entry to run.
    void dispatch_next_batch_entry();

    // -- THE PROGRESS MODAL (architect 2026-10-14; every render he commands,
    //    architect 2026-12-08; the model, its producers and its three
    //    terminals at AppState::BatchProgress) ------------------------------
    //
    // open_batch_progress: THE OPENER, at the render's press — its three
    //   seats are start_render_batch (a batch dispatching at once),
    //   dispatch_single_archival_render (a single render dispatching at once,
    //   one entry) and kill_running_render_and_park (either waiting out the
    //   killed preview's drain), so every commanded render opens it at the
    //   press whichever road it takes. Idempotent: the parked command's later
    //   start finds it standing and keeps its session. The modal
    //   stop (stop_playback_for_modal_open), a fresh session, entry 1 of
    //   `total`, and a whole-window damage, the prompts' own open; the page
    //   is the Material chrome's (ModalSurface.java), the keys greyed under
    //   it through the KEYS section.
    // set_batch_progress_index: the entry now starting (1-based), from
    //   dispatch_next_batch_entry at each dispatch, its bar back at 0; it
    //   damages nothing (the page is the Material chrome's, ModalSurface.java).
    // tick_render_progress (declared among the tick's public members,
    //   beside tick_file_drop): the running render's bar on every tick.
    // close_batch_progress: every single render's end (its success
    //   included: a single render opens no player, architect 2026-12-21),
    //   a batch's CANCELLED and SHORT terminals' close, a parked command's
    //   cancel and a parked command whose late-bound folder cannot be made
    //   (dispatch_pending_archival_command) — the state reset and a
    //   whole-window damage, as a prompt's answer takes.
    // swap_batch_progress_for_player: a COMPLETE BATCH's terminal swap, the
    //   one commanded render whose end opens the player — the page closes
    //   and the render player opens on the newest batch folder
    //   (GuiRenderPlayer::open's seat), which is this batch's (the highest
    //   leading index, the number the sweep minted its folder with), no row
    //   lit.
    // cancel_batch_progress: CANCEL'S ACT — the page's Cancel (the
    //   ProgressCancel door, input_ui_commands.cpp): the render cancel road
    //   (cancel_archival_session, which also disarms a parked command), and,
    //   when the command was still PARKED and so will reach no terminal of
    //   its own, the close here.
    void open_batch_progress(int total);
    void set_batch_progress_index(int index);
    void close_batch_progress();
    void swap_batch_progress_for_player();
    void cancel_batch_progress();

    // Finalize the current single-render-or-batch run on the GUI thread:
    // clear queue_running and the cancel request, refresh the Play Renders
    // key's remembered answers (AppState::RenderPlayer::renders_to_play and
    // batch_render_stands), then
    // pump the deferred work. The summary log is the caller's concern.
    void finalize_render_run();

    // Re-establish a cold/stale target buffer after a successful archival
    // completion. Shared by the single-archival success tail and the batch
    // terminal (see the definition for the full rationale). Internal gates
    // make the call safe in every worker/view state.
    void maybe_reestablish_target_buffer();

    // Dispatch a single archival render (the final render, the miscellaneous
    // cell, a trim preset's cell) on an idle worker: the progress page opened
    // with one entry (or already standing from the park), deliverable naming
    // (empty batch_folder/basename inside do_render) or the cell's late-bound
    // names, session bookkeeping, and an on_done that removes a failed final
    // render's pair, removes a batch cell's folder that lists nothing once
    // the cell ends Cancelled or Failed (remove_batch_folder_if_unlisted,
    // renders_dir.h), finalizes the run and ends the page — closed alone on
    // a success (no player, architect 2026-12-21) or a cancel accepted (a
    // success under it keeping its file), under the failure's card on a
    // failure.
    // Caller must have verified the worker is idle.
    void dispatch_single_archival_render(RenderRequest req);

    // The busy half of the dispatch rule: kill the running render — the
    // target view's preview, the one render that runs outside the progress
    // page (the definition says why) — with the worker's cancel flag, open
    // the progress page and park the fully built command in the one-slot
    // app.pending_archival. Cancellation is cooperative: the worker
    // finishes acknowledging before going idle, so the slot waits for the
    // completion pump rather than dispatching here.
    void kill_running_render_and_park(AppState::PendingArchivalCommand cmd);

    // Authoring-state sidecar snapshot: active tab/audio view, active-tab
    // trim, and the live viewport/zoom/playhead fields managed by
    // switch_active_tab_view_to.
    AuthoringSnapshot snapshot_current_authoring_state() const;

    // Allocate the miscellaneous output cell, the Render key's tap's
    // (handle_render_dispatch_keys' table): derive tmp/
    // from the (process-immutable) source path, decide append-into-the-most-
    // recent `_misc` folder (is_misc_batch_folder, renders_dir.h) vs. a new
    // `<max+1>_misc`,
    // create the folder, and scan it for the next `<N>.wav` cell. Writes the
    // folder path into `out_folder` and `<max_cell+1>` into `out_basename`;
    // returns false after the stderr line and the card on directory-creation
    // failure. MUST only run when the render worker is idle: idle means
    // GuiAsyncRenderer::is_busy() is false, which spans the whole
    // CompletionPending interval, so the prior worker has finished do_render
    // and ALL publication into tmp/ before the scan runs; every OTHER
    // tmp/ mutation (the sweeps' and the trim presets' batch-folder
    // creation, the load-in-place wipe) runs on
    // this same GUI event thread, so none can interleave with the scan
    // either; the only other writer thread, the master-floats cache writer,
    // writes solely under the cache tree, never tmp/ — so an
    // idle-moment scan cannot race a publication. On the busy road it runs
    // at the pump, where the parked command is sure to run
    // (PendingArchivalCommand::miscellaneous).
    bool allocate_miscellaneous_cell(std::string& out_folder,
                                     std::string& out_basename);

    // Allocate a TRIM PRESET'S render folder (architect 2026-11-25), the
    // presets list's Render and Render All (trim_presets_render): with
    // `always_new` false (Render) JOIN the newest batch folder when it is a
    // presets folder (is_trim_presets_batch_folder, renders_dir.h), else, and
    // always with `always_new` (Render All: "a new render all always creates
    // a new folder, even if the last folder create was a presets folder"),
    // `<max+1>_presets`; create it and write its path into `out_folder`.
    // A creation failure prints the stderr line and cards through the one
    // composer (render_folder_creation_failure), answering false. Render All
    // calls it at the press (a new folder: the render a busy press kills is
    // the preview, which publishes nothing under `tmp/`); Render reaches it
    // through
    // allocate_trim_preset_cell below.
    bool allocate_trim_preset_folder(bool always_new, std::string& out_folder);

    // Allocate a TRIM PRESET'S RENDER CELL, the presets list's plain Render
    // (architect 2026-11-25: "single render always uses the n+1 index b/c
    // it's appended a foder"): the folder by allocate_trim_preset_folder
    // (`always_new` false), and in it the basename `<n + 1>_<name>`, n the
    // highest cell number the folder's wavs carry (render_cell_number,
    // renders_dir.h, the listing's own parse), 0 in a new folder; the number
    // the bare integer, no padding. The cell never overwrites one: every
    // press is one more cell, the miscellaneous render's rule. Folder and
    // basename into the outs; false on the folder's failure, carded there.
    // Runs where the command is sure to run, for allocate_miscellaneous_cell's
    // reason (PendingArchivalCommand::miscellaneous: a command cancelled
    // while parked makes no folder): the idle road calls it inline, the busy
    // road at the pump (PendingArchivalCommand::trim_preset).
    bool allocate_trim_preset_cell(const std::string& name,
                                   std::string&       out_folder,
                                   std::string&       out_basename);

    // Attach the process-wide render resources to an assembled request:
    // the single RenderCache (constructed in main, reached through
    // target_render's reference), the GUI's shared source buffer, and the
    // source's load identity. These are required request fields — do_render
    // dereferences the buffer and cache without fallbacks. Every archival
    // dispatch site must call this after build_render_request.
    void attach_shared_render_resources(RenderRequest& req);

    // THE TRIM FALLBACK'S CARD ON THE ARCHIVAL ROAD (architect 2026-09-02):
    // raise kTrimFallbackCard when the trim pair [begin, end] the request
    // carries is a proper sub-window plan_trim will refuse, so the render this
    // press produces is the FULL, untrimmed piece. Called by the two archival
    // CHORDS, with the live trim their requests carry verbatim, and by the
    // trim presets list's Render with THE PRESET'S PAIR (architect
    // 2026-11-25), each over the live stores — the full rationale, and the
    // recorded asymmetry that keeps the two SWEEPS and Render All out of it,
    // are at the definition (input_key_dispatch.cpp).
    void card_trim_fallback_if_any(int64_t begin_frame, int64_t end_frame);

    // Sweep every BPM in the BPM owner's [bpm_lo, bpm_hi] range,
    // computing (base_tempo, scale) per cell and rendering one .wav per
    // cell into `<source parent>/tmp/<N>_bpm/`. It
    // is fired by the BPM form's RENDER (bpm_form_render, past
    // the button's enabled state and the derived-value bracket gate, the form already
    // closed). Returns true if the batch was accepted —
    // dispatched, or (when the worker was busy) parked behind the killed
    // render's drain via kill_running_render_and_park; false on any guard
    // bail (wrong view / mode off / no owner / blank values /
    // zero-duration span / no valid cells / batch-folder creation failure)
    // — the RENDER press exits bpm mode on a bail, since the form already
    // closed and the mode is exactly the form's session.
    bool render_bpm_sweep();



    // Tab / Shift+Tab dispatch:
    // cycle marker focus, then stop
    // playback and move the playhead onto the newly focused marker. The zoom
    // is untouched at every level (architect 2026-08-05, "no zoom on Tab";
    // every level, 2026-09-22). `c` is the direct route to
    // kWorkingZoomLevel from any level. A step that focuses
    // nothing does nothing at all.
    //
    // FRAMING IS THE CALLER'S AND `frame` IS REQUIRED (architect 2026-09-04).
    // This body moves the focus and lands the playhead; it decides nothing
    // about the camera beyond what `frame` states and reads no preference of
    // its own. The two Tab arms pass
    // MarkerLandingFrame::Land, the landing owner's walk
    // (Viewport::land_subject, LandingKind::Walk): centered at the working
    // zoom, as painted, on screen or not; at every other zoom, finer or
    // coarser, nothing on screen and centered where found off screen
    // (architect 2026-12-30); the zoom never
    // written. The two steps of each
    // paired march (Ctrl+Tab, Ctrl+Shift+Tab) pass MarkerLandingFrame::Center, `c`'s own
    // statement, each running bare `c`'s act behind it (2026-09-26: the
    // march writes the working zoom).
    // The parameter carries no default precisely so a future caller
    // cannot inherit any answer by saying nothing.
    // The WHOLE Tab walk comes through here: bare Tab and Shift+Tab, and the
    // two lockstep marches, Ctrl+Tab and Ctrl+Shift+Tab, each calling this
    // once per tab (the other tab first, then home).
    // Mode-aware: reads from phaseresetmarkers in 'P' mode, warpmarkers
    // otherwise. The history mode's diff-flag cycle is the mode-local mirror of
    // this rule, over its own list (handle_history_mode_key).
    //
    // THE STEP'S UNIT IS A MARKER, IN GRID ITERATIONS AS OUTSIDE IT
    // (architect 2026-11-02; marker_walk_landing, app_state.h, owns the
    // rule): the gate, the select and the jump, the walk coming to rest on
    // the marker's payload cell (Selection::seat_focus). A tap is the one
    // road onto a bound cell (run_marker_click_act, the bound editor's
    // open).
    void cycle_marker_focus(bool forward, MarkerLandingFrame frame);

    // Jump the playhead directly onto the currently focused marker
    // (app.last_selected_marker), stopping playback and then treating the
    // camera as `frame` says — MarkerLandingFrame::Center recentering the
    // viewport on the landing AT THE LEVEL IT IS CALLED AT,
    // MarkerLandingFrame::Land handing the landing to the landing owner
    // (Viewport::land_subject), whose answers are at its definition.
    // The zoom belongs to the caller too, and the callers differ in it: `c`
    // sets the working zoom right after this returns, the Tab walk sets
    // nothing (2026-09-22, at every level), and each step of
    // each paired march runs `c`'s act right after its walk step (2026-09-26).
    // Returns true when a marker was
    // focused and the jump happened, false (leaving the playhead alone) when
    // there is none. This is the shared jump tail of cycle_marker_focus (the
    // Tab family) and the `c` gesture; a plain marker click is the other
    // land-onto-marker route (its own direct write in run_marker_click_act —
    // same two-step placement basis, but NO viewport move). Both leave the
    // playhead coincident with the focus, and a later nudge/drag re-lands it on
    // the focused marker as that marker moves.
    // `frame` IS REQUIRED and this body resolves nothing (architect
    // 2026-09-04): it asks no lamp, no camera posture and no mode, so every route
    // that lands a focus states its own camera. `c` states Center; the walk
    // states what ITS caller handed it.
    // Its land is the movement owner; its
    // callers are `c` (and, through `c`, Ctrl+J and the A/B audition) and
    // cycle_marker_focus, which the two Tab arms and each march's two walk
    // steps reach.
    bool jump_playhead_to_focused_marker(MarkerLandingFrame frame);

    // THE SPAN-FRAMING command, run by a trim preset's apply
    // (the one caller at the definition): ZOOM TO A SPAN, never
    // the working zoom. TWO ARMS: a proper trim SUB-WINDOW (expressed in the
    // active domain) frames itself, and the FULL trim window frames the whole
    // song (full zoom-out). The trim span is framed with at most the edge
    // margin a side, a walled side handing nothing across
    // (edge_margined_window_frames, app_state.h); the fit level and span-start are set through the clamp chokepoints
    // via Viewport::apply_zoom_to_start (NOT apply_zoom_change — no playhead
    // recenter). Idempotent: an apply with the viewport unchanged
    // frames nothing.
    void run_span_framing_command();

    // Render-trigger chords: Ctrl+Alt+R and Ctrl+Alt+Shift+R, and nothing else,
    // the Render key's tap and hold — THE TABLE (press, mode, act) is at the
    // definition's head and nowhere else (architect 2026-12-08). Returns true
    // if key+mods matched one (on_key then returns), false otherwise.
    bool handle_render_dispatch_keys(GuiKey key, GuiInputState mods);

    // The grid sweep's body, called from the one place its chord lives —
    // handle_render_dispatch_keys' tap arm, with the mode on. Its
    // preconditions and its own refusals are stated at the definition.
    void run_iteration_sweep_render();

    // THE TIE TOGGLE'S BODY (architect 2026-09-19), called from the one place
    // its chord lives — Ctrl+Shift+N's arm in on_key. It ties the selected
    // markers of the LIT COLUMN into one axis of the grid iteration sweep, or
    // unties them; which of the two is the selection's own answer, taken from
    // the one verdict owner (iter_tie_toggle_verdict, app_state.h) that the
    // Toggle Inherit key's state reads too. It pushes NO UNDO ENTRY and
    // moves no dirty mark — a tie is bracket state — and it spends the
    // selection like every other marker verb.
    void run_iter_tie_toggle();

    // The phase-reset clipboard family and the I / K / L letter-key handlers:
    // bare P copy, Ctrl+P paste and Ctrl+Shift+P state paste (architect
    // 2026-10-24: the Copy Phase Resets key's three presses), `i` iteration
    // mode, `k` ADD TO
    // SELECTION (the sticky ctrl, 2026-08-18) and `l`, the render player's
    // opener. Returns true if key+mods matched one (on_key then
    // returns), false otherwise.
    bool handle_mode_keys(GuiKey key, GuiInputState mods);
    // The two phase-reset pastes' one refusal ladder, carded (true =
    // refused); the decision is phase_reset_paste_refusal.
    bool card_phase_reset_paste_refusal();

    // The tab family (architect 2026-11-24): bare 5 / 6, the tab pair,
    // switch A/B tabs (the key for the tab standing doing nothing);
    // Ctrl+Tab and Ctrl+Shift+Tab are the two paired marches, forward and
    // back, each a round trip through the other tab that steps and centres
    // both (bare `c`'s act) and ends on the tab it started, run only where
    // both tabs have a stop that way (refuse_march below) and on the main
    // page alone (the `h` view claims both chords ahead of this and consumes
    // them as nothing, architect 2026-11-24); Tab /
    // Shift+Tab cycle marker focus with the landing owner's
    // camera (Viewport::land_subject). No Alt spelling of Tab binds. Returns true
    // if key+mods matched one (on_key then returns), false otherwise.
    bool handle_tab_switch_keys(GuiKey key, GuiInputState mods);

    // THE MARCHES' ONE REFUSAL (architect 2026-11-24), asked first by the
    // marches' arm (handle_tab_switch_keys; the `h` view runs no march)
    // before anything moves: true where
    // either tab has no stop in `forward`'s direction (the gate,
    // march_refusing_tab, app_state.h), having raised ONE timed card naming
    // that tab, "Tab B has no next marker" / "Tab A has no previous marker";
    // false, saying nothing, where the march runs.
    bool refuse_march(bool forward);

    // THE WAVEFORM-LANE PLAYHEAD STEP'S ONE ACT BODY (2026-08-31): the
    // stop, the stale-focus clear, the signed step and the camera, called by
    // bare Left / Right (handle_plain_bare_keys' two arms below). `step` is
    // the press's one step in the active column's unit (horizontal_arrow_step,
    // gui_input.h) — one millisecond, or ONE HOP on the phase-reset
    // column; the camera is the hold posture's (nudge_camera, app_state.h),
    // read and kept by the body. Reached only with an empty selection: the
    // marker-lane branch claims the press first. The `h` view's Left / Right
    // arm (handle_history_mode_key) is the second caller,
    // reached with no diff flag focused and clearing no live selection. The
    // full contract is at the definition.
    void run_waveform_lane_playhead_step(HorizontalArrowStep step);

    // Bare-key (no-modifier) dispatch: playhead move / zoom / center /
    // Home-End / trim begin-end. Caller gates on no modifiers held. Its
    // Left/Right arms are the WAVEFORM-LANE half of the horizontal arrows' BARE
    // form: the marker-lane half returns before reaching the tail, so these run
    // only with an empty selection (playhead_in_marker_lane false), and the
    // modified forms never arrive here at all.
    void handle_plain_bare_keys(GuiKey key);

    // THE Home / End JUMP, one body for every live route that spells it. A
    // form that would change NOTHING — no live transport to stop, the
    // selection already the one it leaves, a landing the cursor already
    // rests on (playhead_end_jump_actionable, the acts' one owner) — refuses
    // silently at the head; past that, its three acts are deliberately not
    // gated on the jump moving anything: stop a live audition, leave its
    // selection — the marker selection cleared (the marker lane's exit — the
    // rule is at land_playhead_on_marker, input_pointer.cpp) and the trim
    // flag it lands on selected, or none (playhead_skip_trim_flag, architect
    // 2026-12-04) — and land through
    // Viewport::seat_playhead_on_skip, the skip's seat: a movement with no
    // viewport write, then THE CAMERA IS THE WALK'S, the landing owner's
    // walk over the landing (land_subject, LandingKind::Walk: centered at the
    // working zoom, arming the hold; elsewhere centered only where found off
    // screen, architect 2026-12-30; the
    // zoom never written; architect 2026-12-18, the rule at the definition).
    // `forward` picks End over
    // Home; `whole_piece` asks the landing owner for the piece's own ends
    // instead of the trim bounds, which is what the SHIFT forms pass
    // (playhead_skip_landing_frame, app_state.h, states the two arms). FOUR
    // FORMS: the bare Home and End arms and the one Shift+Home / Shift+End
    // arm (2026-10-24), which the chrome's
    // skip keys dispatch on a tap and a hold. The `h`
    // history view's own pair is NOT one of them — it clears the MODE's
    // diff-flag focus where these clear the live selection, so it spells its
    // own body and shares the landing owner, which its mode bit already
    // sends down the piece's-ends arm, the trim flag's rule
    // (playhead_skip_trim_flag) and the skip's seat with its walk.
    void run_playhead_end_jump(bool forward, bool whole_piece);

    // Shared key route for EVERY keyboard-modal editor — all seven
    // text_editor::Kind kinds: the settings editor, the trim preset's name
    // editor, the BPM form's line editor, a dropped file's new project's
    // name and a project's new name (all five on the settings editor's
    // buffer), and the marker lane's
    // flag editor (architect
    // 2026-07-28) and iteration bound editor. The modal contract is stated once
    // at the definition; it returns true for every key — NO HATCH:
    // the on_key gate admits the editor's own keys alone, Esc and Enter, so
    // nothing reaches it to fall through. Nothing completes (architect
    // 2026-12-03, stated at the definition). The hooks are called unmodified:
    // commit and cancel are the per-editor bodies; the route carries no null
    // check for either deliberately (a hook missing where its key arrives is
    // a program bug, not a runtime condition to guard). NO TEXT CHANGE IS DAMAGED: the field is the
    // Material chrome's, republished through the EDITOR section
    // (ui_snapshot.cpp).
    // NO CLOSE HOOK: the window manager's close is the quit road under an
    // editor, and the CLOSE ROAD tears the editor down (GuiPrompt::request_close,
    // through close_modal_editors_no_commit) — one statement of what closes
    // before the quit question.
    bool route_modal_editor_key(text_editor::State& ed, GuiKey key,
                                GuiInputState mods,
                                const std::function<void()>& commit,
                                const std::function<void()>& cancel);

    // Routes a key to the active top-flag editor. Returns true for every key
    // (on_key then returns): NO HATCH, nothing reaching
    // it to fall through. BOTH kinds this editor state carries take
    // route_modal_editor_key: the FlagPayload flag editor and the IterBound
    // editor — they differ only in their commit/cancel bodies. No tail
    // cancels an edit to let an unmatched key through: the gate means no
    // unmatched key arrives.
    bool handle_top_flag_editor_key(GuiKey key, GuiInputState mods);

    // Routes a key to the active settings-prompt editor through
    // route_modal_editor_key. It is also THE EDITOR'S ONE
    // RETURN HOOK (architect 2026-10-28): an editor the key closed —
    // Enter applied or unchanged, Esc — reopens the settings page seated
    // on the key the editor was opened from (open_settings_page with
    // GuiSettingsEditor::page_key); a refusal leaves the editor standing.
    bool handle_settings_editor_key(GuiKey key, GuiInputState mods);

    // -- THE PICKER (architect 2026-08-28; bodies in
    //    input_key_dispatch.cpp) ---------------------------------------------
    //
    // THE FIELD-LESS MODAL OVER THE FOLDER OVERLAY'S LIST — "we're not
    // allowing free-form typing there; the preview doesn't use a text field
    // and it works fine". The state is AppState::Picker (one bit and a
    // session id; the overlay's owner tag, AppState::FolderOverlay::Owner,
    // says WHICH content stands), never an editor: the band is the whole
    // state, the row is one button (2026-08-29: a click on a row is
    // the open act), Cancel under the project picker and the value list and
    // Close under the settings page (a button's word says what leaving does,
    // kModalCancelLabel, app_state.h, architect 2026-10-28) —
    // the trim presets list's row the player's shape instead, the BPM
    // form's Cancel and RENDER in that cluster, the project picker's walk
    // pair, Rename and Delete beside its Cancel (architect 2026-12-08, the
    // trim presets' shape; Rename 2026-12-09) — and route_picker_key below
    // is its whole
    // key vocabulary, its opener's chords. SIX CONTENTS (the folder
    // overlay's seven, folder_overlay.h's head, less the render player,
    // whose router is its own) — the project picker, the settings
    // page (2026-10-28), the value list (2026-10-25; the page's row for a
    // listed key opens it), the trim presets list (2026-10-28), the BPM form
    // (2026-10-29) and the add score list (architect 2026-12-08: a dropped
    // score's "which project", Cancel its one button, no opener and so no
    // chord in route_picker_key; its acts are THE DROP's block, below):
    //
    //   THE OPEN PROJECT PICKER — Open Project and Ctrl+O, one chord
    //   (is_open_project_key, gui_input.h; on_key's arm dispatches it at the
    //   press, the read-only allowlist admits it because the picker authors
    //   nothing, and the chrome's Open Project key is that same chord
    //   dispatched through on_key at its tap). It REOPENS IN PLACE:
    //   gui_main's loop rebuilds the object set around the chosen source (the
    //   contract is at main.cpp).
    //     open_project_picker: the opener. Refuses SILENTLY, without
    //       touching playback, while a prompt or a picker stands and during a
    //       load — a prompt veiling everything and being its own answer, a
    //       second picker being what is already on screen. IT OPENS IN A
    //       SESSION WITH NO PROJECT (architect 2026-12-09; no_project_at_rest,
    //       app_state.h): the page needs no piece, and no row is lit there.
    //       A FRESH OPEN (`return_seat` std::nullopt) is seated on the open
    //       project's row (build_project_rows); THE RENAME'S RETURN
    //       (handle_settings_editor_key, architect 2026-12-09) on the row of
    //       the name it hands over, by name, wherever the order put it.
    //       AN EDITOR HAS NO
    //       ARM (2026-10-25): every editor is a modal, whose veil drops a
    //       key's tap (roster_arm_veiled) and whose gate Ctrl+O, so no road
    //       reaches this body under one. THE RENDER
    //       PLAYER HAS NO ARM AT ALL (2026-09-03): its own router consumes
    //       Ctrl+O in silence, and the chrome's Open Project key greys under
    //       it, so no road reaches this body from in there — and
    //       the picker's router answers Ctrl+O with its own close
    //       (2026-10-25), its Open Project key the same chord. It
    //       stops playback through the
    //       shared modal stop only once the picker is definitely opening,
    //       mints the session and builds the list. IT IS ADMITTED IN THE `h`
    //       HISTORY VIEW (architect 2026-08-29, "admit both"), on both
    //       roads: history_mode_key_blocked admits Ctrl+O, and this body
    //       refuses nothing there. The picker stands OVER the mode (its
    //       router runs ahead of the mode's keys in on_key and its veil
    //       consumes the view's presses); a Cancel leaves the view untouched,
    //       this view owning no navigation state; an open tears it down as
    //       any reopen does.
    //     build_project_rows: THE SESSION'S ONE LIST OF PROJECTS, under
    //       `owner` — the project picker's, and the add score list's
    //       (architect 2026-12-08: its rows the projects page's own, the
    //       same listing, the same order) — built AT THE
    //       OPEN — the folder names under projects_path (the model's own
    //       order and its own membership, project_model.h: the enumeration
    //       already drops every name the device config cannot carry) filtered
    //       here by the model (resolve_project), so a row that would refuse at
    //       its open is not a row: an invalid folder simply does not show
    //       (architect 2026-08-28). Never
    //       kept fresh (a project that appears or vanishes while the picker
    //       stands shows at the next open), no `..` row and no folder inside
    //       a project — a project is a leaf here. The band opens on the
    //       CURRENT project's row, centered in the band (the chrome's
    //       scroll rule, folder_overlay.h's head, 2026-10-26); with no
    //       project open, on none. A projects path that holds no valid
    //       project lists nothing, an empty list.
    //     open_project_commit: THE OPEN ACT on row `index` — the row's tap,
    //       its one road (no Enter reaches a row). The
    //       row's name goes through the project model (resolve_project); the
    //       project already open is a consumed no-op that CLOSES the picker;
    //       then the STRICT SIDECAR DRY-RUN (source_load_dry_run,
    //       file_loader.h) — the load's own failure arms run before anything
    //       is torn down. Either refusal says its reason on a notification
    //       card and the picker STAYS OPEN (there is no field to refuse in).
    //       Only a
    //       project that passes both reaches the reopen: the name is seated
    //       in app.reopen_project and the close request runs with the REOPEN
    //       target — the unsaved-tab prompt EXACTLY as Back's, its answer
    //       completing a reopen instead of an exit (GuiCloseTarget,
    //       prompt.h). THE PICKER STAYS STANDING UNDER THAT QUESTION
    //       (architect 2026-10-25, the overlays' one rule: an overlay stands
    //       under its own question, Cancel returning to it, the affirmative
    //       ending it),
    //       and it ends with the session when the reopen completes — its
    //       state is the per-project AppState's, which run_project destroys.
    //       A RUNNING RENDER IS KILLED BY THE
    //       SESSION'S TEARDOWN and not by this act, because this act only
    //       ASKS: the prompt's Cancel keeps the session, and a kill spelled
    //       here would already have taken a sweep down for a reopen that did
    //       not happen. The teardown's worker join is the one kill, shared by
    //       both completions (main.cpp's run_project).
    //     THE PAGE'S FOOT (architect 2026-12-08: "yes, delete I guess should
    //       also be an act on the projects page"; ProjectsButtonAct's head):
    //       the highlight pair, the band walk alone (picker_move_highlight,
    //       the trim presets list's), Rename (architect 2026-12-09) and
    //       Delete.
    //     projects_rename: RENAME (the button; architect 2026-12-09: "yes,
    //       build rename, similar to presets rename. nothing fancy, reject if
    //       name already exists"), on THE LIT ROW, its face Delete's own
    //       (projects_button_enabled, asked again here). ON THE OPEN
    //       PROJECT'S ROW A PUBLISHING CHECKPOINT REFUSES FIRST, Delete's own
    //       card for Delete's own reason (that rename ends the session). Then
    //       THE NAME EDITOR, the presets' Rename's road, no question before
    //       it.
    //     open_project_rename_editor: the page closed (close_picker: an
    //       overlay and an editor never both stand), the lit row's name kept
    //       for the commit and the return (project_rename_seat_), and the
    //       one-field dialog opened HOLDING THAT NAME, selected whole, the
    //       caret at its end (text_editor::Kind::ProjectRename, the drop's
    //       name's cap and label).
    //     commit_project_rename: the editor's Enter, in this order. THE SAME
    //       NAME BACK IS NO CHANGE (the presets' rule): nothing judged or
    //       written, the return seated on the row. Then the name judged as
    //       the drop's is (project_name_refusal, then kDropStagingName),
    //       refused in the drop's words and shape ("Project name rejected:
    //       <reason>", the editor standing, the sentence on the field's error
    //       line); then A TAKEN NAME IS REFUSED the same way ("a project
    //       named '<name>' exists"; NO Replace question), the storage's own
    //       answer as the drop asks it (anything at the name, whatever its
    //       shape, the folder itself included; the commit's test says why).
    //       A PROJECT
    //       THAT IS NOT OPEN is renamed here, on the GUI thread
    //       (rename_project_folder, project_model.h; no worker of this
    //       session writes into another project's folder, as at
    //       confirm_project_delete): a rename the storage refuses is the
    //       editor's refusal, "the storage cannot hold the name" (the
    //       system's words on stderr), the editor standing; on success one
    //       stderr line, the editor closed and THE PAGE BACK, LISTED AGAIN,
    //       THE RENAMED ROW LIT wherever the order put it. THE OPEN PROJECT
    //       IS RENAMED BETWEEN TWO SESSIONS, its Delete's road with a rename
    //       in the removal's place: the storage asked whether it can carry
    //       the new name (the drop's probe, the folder made and removed
    //       again), the new name seated
    //       (AppState::reopen_project) with the folder to rename
    //       (AppState::reopen_renames_project), the editor closed and THE
    //       PAGE BACK ON THE ROW, then the close asked by open_project_
    //       commit's road, REOPEN-targeted, THE UNSAVED QUESTION ASKED where
    //       the session is dirty (architect 2026-12-09; not Delete's
    //       `question_asked`), standing over the page; its Cancel leaves the
    //       page standing and nothing renamed, the reopen unseated
    //       (cancel_reopen_close); its completion ends the session, and the
    //       loop renames the folder after the teardown and opens the piece
    //       under its new name, or, the rename failing, under its old one
    //       with the failure notice "Could not rename '<old name>'"
    //       (main.cpp). THE RENAME IS THE TABLET'S OWN, as the delete is:
    //       nothing staged or committed, GitHub keeping the piece and its
    //       history under the old name, the renamed folder's walk starting
    //       over at its next commit (continuity rides the folder); a final
    //       render in the archive keeps its old name.
    //       THE RETURN is handle_settings_editor_key's one hook, the line
    //       editor's own: Enter and Esc alike reopen the page
    //       (open_project_picker with its return seat), seated on the
    //       renamed row or, after Esc, an unchanged name or the open
    //       project's commit, the row the editor was opened over (a refused
    //       name leaves the editor standing and reopens nothing); the quit
    //       road never passes it.
    //     projects_delete: DELETE (the button), on THE LIT ROW, its face
    //       projects_button_enabled (asked again here): a row lit, the open
    //       project's as any other. ON THE OPEN PROJECT'S
    //       ROW A PUBLISHING CHECKPOINT REFUSES FIRST, open_project_commit's
    //       own card for its own reason (that delete ends the session, whose
    //       teardown would lose the commit worker's verdict); no checkpoint
    //       can start while the question stands (the roster greyed whole), so
    //       the answer asks it no more. Then THE QUESTION over the page,
    //       "Delete '<name>'?", Cancel / Delete (PROJECT_DELETE_CONFIRM; the
    //       render player's delete's words), the row parked
    //       (AppState::FolderOverlay::project_pending), the page standing
    //       under it.
    //     confirm_project_delete: THE QUESTION'S DELETE, on the parked row.
    //       A PROJECT THAT IS NOT OPEN: its folder removed whole, here, on
    //       the GUI thread (remove_project_folder, project_model.h: the
    //       source, the sidecars, the batch renders, the peaks cache, the trim
    //       presets, the score; its final render stays in the archive) — no
    //       worker of this session writes into another
    //       project's folder, the render player and the car naming the open
    //       project's files alone (its `tmp/`) — then the page LISTED AGAIN
    //       (build_project_rows) with NO ROW LIT (folder_overlay.h's head:
    //       after every delete none is), the chrome keeping its scroll where
    //       the rows allow. A removal that fails is ONE FAILURE NOTICE TO BE
    //       ACKNOWLEDGED, "Could not delete '<name>'", the system's words on
    //       stderr, and the page is listed again all the same (what is left
    //       of the folder lists, or not, by the model's own test). NOTHING
    //       OF THE OPEN PIECE LIES IN IT: a piece's score is its own
    //       `score/` (score_folder_of; architect 2026-12-09, no key names
    //       another project's). THE OPEN PROJECT: no folder is removed
    //       under its own live session, so its delete is A REMOVAL
    //       BETWEEN TWO SESSIONS AND AN OPEN OF ANOTHER PROJECT, OR OF NONE
    //       (architect 2026-12-09: "once a project is completed, I can just
    //       delete it from the tablet to make space for others"), the drop's
    //       road with no file to place: the project to open is chosen now,
    //       THE FIRST ROW IN THE LISTING'S ORDER OTHER THAN THE ONE DELETED
    //       (the natural order's valid projects, startup's own fallback
    //       order, build_project_rows) WHOSE FOLDER RESOLVES AND PASSES THE
    //       STRICT DRY RUN (source_load_dry_run), open_project_commit's two
    //       tests, each refusal one stderr line; WITH NONE THAT PASSES THE
    //       REOPEN NAMES NO PROJECT, and the next session stands with none,
    //       the main page blank (no_project_at_rest, app_state.h). The
    //       chosen name, or the empty one, is seated (AppState::
    //       reopen_project) with the name to remove (reopen_deletes_project)
    //       and the session ends by the one close road, REOPEN-targeted with
    //       NOTHING ASKED AND NOTHING SAVED (`question_asked`: the question
    //       was Delete, and unsaved marker text of a piece being deleted has
    //       no reader — Revert's completion, as the drop's replace of the
    //       open piece takes); a running render dies with the session at the
    //       teardown, as on any reopen; the loop removes the folder after the
    //       teardown and opens the chosen project, or none (main.cpp).
    //       THE DELETE IS THE TABLET'S OWN: the folder's tracked sidecars
    //       leave the work tree and nothing is staged or committed (a
    //       checkpoint stages the open piece's own sidecars alone,
    //       history_diff.cpp), so GitHub keeps the piece and its history. A
    //       later drop under the same name walks that history again,
    //       whatever its audio's file name: continuity rides the folder
    //       (resolve_history_walk_header, history_diff.cpp).
    //
    //   THE SETTINGS PAGE (architect 2026-10-28, on the glass: the list
    //   "yes", the roster the editor's table, "plain press only. retire long
    //   press"; no title rows, 2026-11-22) — the
    //   Settings key and bare `;`, one chord (the key's tap dispatches it;
    //   it admits no modifier, and Shift+; binds
    //   nothing). It authors nothing of the piece — its rows open the
    //   editor or a value list, or carry a slider that acts in place
    //   (settings_page_slide), and every key they write is the device's,
    //   which no lock protects — so the read-only
    //   allowlist admits `;` and the iteration lock inherits it; the `h`
    //   view refuses it.
    //     open_settings_page: the opener, open_project_picker's own guards
    //       (a prompt, a standing picker, a load) and ITS OWN SHARED MODAL
    //       STOP past them (architect 2026-12-30, SETTINGS IS NO
    //       EXCEPTION: GuiPlaybackLifecycle::stop_playback_for_modal_open's
    //       table), A DROPPED STREAM BROUGHT BACK NEXT (architect
    //       2026-12-29, GuiPlayback::reopen_dropped_stream: the slider row is
    //       the connected output's, and the page's open is the press that
    //       may reopen), seated
    //       on `seat_key`'s row (build_settings_page_rows): none from `;`
    //       and the Settings key — no row lit — the editor's open key from
    //       the line editor's return (handle_settings_editor_key).
    //     build_settings_page_rows: kSettingsEditorKeys exactly (settings_
    //       editor.h), the device keys first and then the piece rows
    //       (kSettingsPagePieceKeys, with
    //       `scale` and `bpm` shown as DISABLED rows, architect
    //       2026-10-29) — THE DEVICE KEYS ALONE IN A SESSION WITH NO
    //       PROJECT, the piece rows absent (architect 2026-12-09; the body's
    //       head says why absent and not disabled); each key a row wearing
    //       SETUP's gear whose text is the line
    //       the editor would open with, `key=value`
    //       (GuiSettingsEditor::setting_line), Plain for an editable key,
    //       a key with a slider excepted, whose row is a Slider row
    //       (settings_key_has_slider, architect 2026-12-29), each disabled
    //       row and the slider's inert
    //       (folder_overlay::row_is_inert). THE SEAT is
    //       `seat_key`'s row, centered as far as the listing's ends allow
    //       (the chrome's scroll rule) — a value list's or the line editor's
    //       return seating the key it showed; with no seat key — `;` and the
    //       Settings key — NO ROW LIT, the listing at its top (a row is lit
    //       only where it reflects something, folder_overlay.h's head,
    //       architect 2026-11-27).
    //     settings_page_commit: THE OPEN ACT on row `index` — the row's tap,
    //       its one road: on the row of a key with a value list
    //       (settings_key_has_value_list, settings_editor.h) THAT KEY'S VALUE
    //       LIST is swapped in, in place, under the same picker session
    //       (build_value_list_rows), a sub-page returning here; on every
    //       other row close_picker and
    //       then GuiSettingsEditor::open prefilled with the row's line,
    //       selected whole — the overlay and the editor never both
    //       stand, so the page closes before the editor opens, and the
    //       editor's Enter and Esc reopen it on the row's key, the editor a
    //       sub-page too (architect 2026-10-28,
    //       handle_settings_editor_key). An inert row opens nothing.
    //     settings_page_slide: THE SLIDER ROW'S ACT (architect 2026-12-29;
    //       settings_editor.h's THE SLIDER KEYS), the RowSlide door's body,
    //       its one road: row `index`'s handle on `stop` of the key's stops
    //       (settings_slider_stops), held or lifted. Held, the overlay's
    //       hold takes the value and nothing is written: the row shows it
    //       and it is the engine's gain from the next tick (nothing of the
    //       project's sounds under the page). Lifted, the hold
    //       ends and the value is committed through GuiSettingsEditor::
    //       apply_device_setting, the config's one write, made only for a
    //       changed value, and the row's
    //       line spelled anew in place, under the same listing. The trim it
    //       writes is the row's output's (`trim_output`); a greyed row takes
    //       none.
    //     spell_slider_row: THE SLIDER ROW'S LINE spelled for the row's
    //       output, `trim_output` as it stands (empty: `0.0`, the row
    //       greyed). Its three callers: the page's build and the follow,
    //       each just past writing `trim_output`, and the lift.
    //     follow_trim_output: THE ROW FOLLOWS THE OUTPUT WHILE THE PAGE
    //       STANDS (architect 2026-12-29), asked at every tick (main.cpp's,
    //       ahead of the sounding trim's) and at the head of every slide:
    //       where the stream's output is no longer the row's, a held handle
    //       is let go with nothing written, the row is spelled for the output
    //       that stands (or greyed) and THE LISTING IS MINTED ANEW, so what a
    //       pen still down sends of the old output's handle meets silence.
    //       Returns whether it moved. IT REOPENS NOTHING: a stream that dies
    //       under the page greys the row until something reopens it: THE
    //       CAR'S PLAY, whose silent reopen is answered ahead of the
    //       overlay's gate (GuiCarTransport::on_media_command), so a car
    //       that connects under the open page turns the row live for its own
    //       output where the page stands, or, the page left, the next launch
    //       press or the page's next open — the disconnect's rule, no road
    //       reopening a drop without a press (playback.h's
    //       ensure_device_available_for_play), and the ticks' own reads
    //       after it, which must find the drop to tell it from a play's end
    //       (GuiPlayback::device_unavailable).
    //
    //   THE VALUE LIST (architect 2026-10-25: "maybe a drop
    //   down would make it quicker, because I don't like having to type it
    //   in every time" — "brief it as a scrolling list", "Yes"; the keys
    //   of kSettingsValueListKeys, `frame_beat` the one)
    //   — THE SETTINGS PAGE'S ROW'S
    //   CONTENT for a key of kSettingsValueListKeys, its one road, and A
    //   SUB-PAGE OF THE SETTINGS PAGE (architect 2026-10-28: "the
    //   cancel button should return to the main setup panel, no? setup
    //   button still should close the whole panel. otherwise it's assumed i
    //   am editing one key only"). It writes that device key and nothing of
    //   the piece; the Settings key stays lit throughout, and its press (bare
    //   `;`) closes the whole panel, as over the page.
    //     build_value_list_rows: the key's values
    //       (GuiSettingsEditor::value_choices), one Plain row each (SETUP's gear),
    //       its text what it shows and its `value` what it commits, both
    //       the key's value as written, `4`; the key recorded on the overlay
    //       (`value_key`); the band
    //       opens on the LIVE value's row, centered in the band (the
    //       chrome's scroll rule, folder_overlay.h's head, 2026-10-26).
    //     value_list_commit: THE OPEN ACT on row `index` — the row's tap,
    //       its one road: the row's value committed through the typed
    //       line's one body (GuiSettingsEditor::apply_device_setting — the
    //       grammar, the live apply, the write, its failure card the typed
    //       road's), then return_to_settings_page — no card on success, the
    //       change being the answer; the live row commits nothing and returns
    //       the same.
    //     return_to_settings_page: THE LIST'S RETURN, one body for its two
    //       roads — Cancel and the commit's tail: the page's rows
    //       rebuilt under the SAME picker session (no new session, and no
    //       stop to spell: nothing plays under the page), seated on the listed key's row (build_settings_page_rows),
    //       its line the key's value as it now stands. A no-op unless a
    //       value list stands.
    //
    //   THE TRIM PRESETS LIST (architect 2026-10-28) — the TRIM key and bare
    //   `t`, one chord
    //   (the key's tap dispatches it; no modifier). The
    //   piece's NAMED TRIM WINDOWS, read from `<project>/trim/presets.txt`
    //   at the open (trim_presets_file.h, device-local, never committed),
    //   one Plain row each IN THE MUSIC'S ORDER — by begin, then the
    //   shorter first, then by name (trim_preset_before, 2026-10-28) —
    //   the preset's name alone (2026-10-28). It writes the trim —
    //   band, legal on a locked tab and under grid iterations (bare `t` on
    //   the read-only allowlist, which the iteration gate inherits) — and its
    //   own file, never the piece; the `h` view refuses `t`. A row's tap
    //   APPLIES AND CLOSES THE LIST (architect 2026-11-19: "On
    //   selecting a trim preset, the overlay should close."), the highlight
    //   pair walks without applying, and THE PLAYER'S SHAPE holds for the
    //   controls row (his word: "we would be breaking symmetry if we did it
    //   differently"), which is
    //   ONE CLUSTER FLUSH RIGHT, the pair, then Save, Save As, Rename,
    //   Delete, Render and Close (architect 2026-11-25; the full-screen page
    //   shows Close as its back arrow and the rest at its foot, architect
    //   2026-11-30, PresetsBpmSurface.java;
    //   AppState::TrimPresetsButtonAct; the enabled states
    //   trim_presets_button_enabled; Render's hold, Render All, the row's one
    //   long press, trim_presets_button_shift_admits).
    //     open_trim_presets: the opener, open_project_picker's own guards
    //       (a prompt, a standing picker, a load) and its modal stop; the
    //       file read into the overlay (AppState::FolderOverlay::
    //       trim_presets) and the rows built. THE NAME EDITOR'S RETURN
    //       (`return_seat` set) is SEATED on the seat it hands over — its
    //       preset's row, or NONE for an empty name, the list having stood
    //       with no row lit — never derived from the trim; A FRESH OPEN
    //       (std::nullopt) on the preset whose pair IS the active tab's trim,
    //       else on NONE (a row is lit only where it reflects something,
    //       folder_overlay.h's head, architect 2026-11-27); a lit row
    //       centered as far as the ends allow, none leaving the list at its
    //       top.
    //     build_trim_presets_rows: the rows from the overlay's presets,
    //       rebuilt whole, the highlight seated on `highlight` (clamped onto
    //       the listing's last row, -1 none) — the open's and every act's
    //       re-list.
    //     trim_presets_apply: THE OPEN ACT on row `index` — the row's tap
    //       (the RowTap door), the one road to it: its pair written as
    //       BOTH bounds of the active tab's
    //       LIVE trim and the trim family's one commit tail run once
    //       (commit_trim_mutation — the crossed/equal reset, the waveform's
    //       damage, the preview trigger, TRIM put out; the playhead
    //       and the selection untouched, architect 2026-12-17). The pair the tab already
    //       holds is the store's own no-op. THEN THE PRESET IS FRAMED
    //       (2026-10-28), on the no-op arm too: the one span framer,
    //       run_span_framing_command. THEN THE LIST CLOSES (architect
    //       2026-11-19: "On selecting a trim preset, the overlay
    //       should close."), on the no-op arm too, by the PRESETS key's own
    //       close, close_picker, whose whole-window damage shows the trim and
    //       the framing at once. A member of the trim-write membership at
    //       input_trim.cpp's head.
    //     trim_presets_save_as: SAVE AS, and SAVE's press on an empty list
    //       — the list closes (close_picker: an overlay and an editor never
    //       both stand) and THE NAME
    //       EDITOR opens EMPTY on the dialog line editor's buffer
    //       (text_editor::Kind::TrimPresetName, the settings editor's
    //       shape), the list as it stood and its highlighted name kept for
    //       the commit and the return.
    //     trim_presets_rename: RENAME (architect 2026-11-25: "need way to
    //       rename preset"), live with a highlight: Save As's road, the name
    //       editor HOLDING THE HIGHLIGHTED PRESET'S NAME, selected whole,
    //       the caret at its end, no question (Enter is the answer).
    //     open_trim_preset_name_editor: the two openers' one body — the
    //       session memory written (trim_name_presets_, trim_name_seat_,
    //       trim_name_rename_), the list closed, the editor entered empty
    //       or, for Rename, holding the name selected whole.
    //     commit_trim_preset_name: the name editor's Enter: the name
    //       judged by its one grammar (trim_preset_name_refusal — non-empty,
    //       no edge space, the incoming filter's alphabet, unique) and then
    //       as a file name (trim_preset_file_name_refusal — no slash, not
    //       "." or "..", architect 2026-11-25), a refusal
    //       the editors' own shape (the editor standing as it was, the
    //       card "Preset name rejected: <reason>"); under Save
    //       As a name that commits adds the active tab's trim under it, under
    //       Rename it names the preset anew, its pair kept, uniqueness asked
    //       against the other presets — the same name back is no change,
    //       nothing written; either change writes the file whole in the
    //       list's order and closes the editor, the return seating the row by
    //       name wherever the order put it.
    //       THE RETURN is handle_settings_editor_key's one hook, the line
    //       editor's own: Enter and Esc alike reopen the list
    //       (open_trim_presets), seated on the new or renamed row or, after
    //       Esc, an unchanged name or a failed write, the row the editor was
    //       opened over — NONE where the list stood with no row lit; the
    //       quit road never passes it.
    //     trim_presets_save / trim_presets_delete: SAVE and DELETE (the
    //       buttons): each
    //       raises its CONFIRMATION over the list on the highlighted preset
    //       (TRIM_PRESET_SAVE_CONFIRM, "Save the current trim as '<name>'?",
    //       and TRIM_PRESET_DELETE_CONFIRM), the row parked
    //       (AppState::FolderOverlay::trim_pending); Save gives the preset
    //       the active tab's trim, its name kept, THE HIGHLIGHT FOLLOWING THE
    //       PRESET to its row in the list's order (found by name), and
    //       Delete's answer lights no row (architect 2026-11-27). ON AN EMPTY
    //       LIST SAVE IS SAVE AS (2026-10-28: "with no presets
    //       yet, both create a new preset"): the name editor, no question;
    //       with no row lit on a list that holds presets SAVE greys
    //       (architect 2026-11-27).
    //       A greyed button's act is silent; a button published live whose
    //       act has gone dead before its command lands — an empty list, or
    //       no row lit — cards "There is no preset to delete" / "No preset is
    //       selected",
    //       the render player's own refusals one surface over.
    //     trim_presets_render: RENDER (architect 2026-11-25: "Add 'render'
    //       button to presets page with long press as render all. New render
    //       folder category ... A new render all always creates a new
    //       folder"). The plain press (`all` false) renders THE HIGHLIGHTED
    //       PRESET: the miscellaneous render's request exactly — the live
    //       stores, the authoring snapshot, the shared resources — but for
    //       THE TRIM, THE PRESET'S PAIR in the request and in the snapshot
    //       (so the cell's `.settings` records it), NEVER IN THE STORE: the
    //       current trim, the tabs' trims, the undo history, the scrim and
    //       TRIM are untouched. Its cell is `<n + 1>_<name>.wav`, the
    //       folder's next number and the preset's name (the cell naming at
    //       the definition), in the newest folder when that is a presets
    //       folder, else a new `<N>_presets/` (allocate_trim_preset_cell),
    //       the folder and the number late-bound at the pump on the busy
    //       road; no cell is overwritten; it runs under the progress page,
    //       one entry (dispatch_single_archival_render; architect 2026-12-08:
    //       "Every render goes to the progress page."), and its success
    //       closes the page alone, no player (architect 2026-12-21), the
    //       list closed at the dispatch (below). THE HOLD (`all` true) is RENDER
    //       ALL: every preset, one cell each in the list's order numbered
    //       from 1, into a NEW presets folder through the batch runner
    //       (start_render_batch: the progress page, its Cancel, the player at
    //       the end). The button's terms (trim_presets_button_enabled) are
    //       asked again; the plain press WITH NO ROW LIT, the button live for
    //       Render All, cards "No preset is selected" and does nothing else
    //       (architect 2026-11-27; the rule at trim_presets_button_enabled's
    //       declaration); a
    //       preset whose name is no file name
    //       (trim_preset_file_name_refusal) is refused on a card that says
    //       to rename it, the list standing, and Render All skips it with
    //       the same card (or one counting several), running the rest — with
    //       none to run nothing is dispatched and the list stands. A folder
    //       the press cannot create cards and leaves the list standing.
    //       Otherwise THE LIST CLOSES AT THE DISPATCH (close_picker), before
    //       the progress page, Render's and Render All's alike; a running
    //       preview is killed and the command parked
    //       (kill_running_render_and_park).
    //
    //   THE BPM FORM (architect 2026-10-29: "since
    //   settings has a multiline page, we should make bpm a form like
    //   settings. then we make @ and [] not necessary") — the BPM key and
    //   Ctrl+B, past the sweep's eight-arm ladder and enter_bpm_mode (the
    //   Ctrl+B arm, input_key_dispatch.cpp). THE SETTINGS PAGE'S SHAPE:
    //   three Plain rows, no title row, `Beats=`, `Low=` and
    //   `High=` with the value each holds — BLANK at every open, the mode's
    //   entry and exit wiping the owner. THE BPM MODE IS EXACTLY THE FORM'S
    //   SESSION (AppState::bpm_mode_enabled): the form standing, or the line
    //   editor one of its rows opened.
    //     open_bpm_form: the opener — the Ctrl+B arm's tail, seated on
    //       NONE (std::nullopt: a row is lit only where it reflects
    //       something, folder_overlay.h's head, architect 2026-11-27), and
    //       the field editor's return (handle_settings_editor_key), SEATED on
    //       `seat`'s row; a fresh picker session, the shared modal stop (a no-op at
    //       the return, playback stopped at the first open). NO GUARDS OF ITS
    //       OWN: the Ctrl+B arm is reached with no prompt, picker, editor or
    //       load standing (the keyboard gate, the picker's router, the
    //       loading gate), and the return runs on a closed editor — and a
    //       refused open here would leave the mode resting without its form.
    //     build_bpm_form_rows: the rows from the owner's three fields
    //       (bpm_field_text, warpmarkers.h), the highlight seated on `seat`,
    //       none for std::nullopt.
    //     bpm_form_commit: THE OPEN ACT on row `index` — the row's tap, its
    //       one road: the form closes (close_picker, the mode STANDING — an
    //       overlay and an editor never both stand) and THE
    //       LINE EDITOR opens PREFILLED with the row's VALUE alone
    //       (architect 2026-11-19 and 2026-11-20), labeled with the row's
    //       key (editor_label, ui_snapshot.cpp; architect 2026-11-30), selected
    //       whole, the caret at its end, on the line editor's buffer
    //       (text_editor::Kind::BpmField, `target` the field). Its commit is
    //       GuiFlagEditor::commit_bpm_field; its Enter and Esc return to the
    //       form seated on that row (handle_settings_editor_key's hook).
    //     bpm_form_render: RENDER (the button): with the button
    //       live (bpm_form_button_enabled) the derived-value bracket gate
    //       runs (GuiFlagEditor::bpm_sweep_bracket_admits, a refusal carding
    //       with the form standing); past it the form closes (close_picker)
    //       and the sweep is dispatched (render_bpm_sweep, which takes the
    //       mode down on its success; its bail takes it down here).
    //     close_bpm_form: Cancel and Ctrl+B (the BPM key's tap) under
    //       the form — the one close body, then exit_bpm_mode.
    //
    //   THE PICKER'S SHARED MACHINERY:
    //     picker_set_highlight / picker_move_highlight: the widget's two
    //       highlight mechanics (folder_overlay.h) with the picker's damage —
    //       the row click's first half (folder_overlay_highlight_row's arm
    //       for the settings page, the value list, the trim presets list, the
    //       BPM form and the add score list; the project picker's tap seats
    //       nothing) and the
    //       highlight pair's walk, the trim presets list's and the projects
    //       page's.
    //     close_picker: THE ONE CLOSE BODY — the leave button
    //       under the project picker (Cancel) and the settings page (Close;
    //       under a value list Cancel returns to the page,
    //       return_to_settings_page), Ctrl+O
    //       (the Open Project key's tap) under the project picker,
    //       `;` (the Settings key's tap) under the settings page and the
    //       value list, the
    //       platform's close road (GuiPrompt::request_close, at its head
    //       beside the player's close, on the exit road alone), the page's
    //       row open ahead of its editor, the trim presets list's Close,
    //       `t` (the PRESETS key's tap), a row's apply after its framing
    //       (trim_presets_apply, architect 2026-11-19), Save As and
    //       Rename ahead of their name editor and Render ahead of its
    //       dispatch, the projects page's Rename ahead of its name editor
    //       (open_project_rename_editor, architect 2026-12-09),
    //       the BPM form's close_bpm_form, its row open ahead of its line
    //       editor and its RENDER ahead of the sweep, and the
    //       same-project no-op all pass through it (a reopen ends the
    //       session with the picker standing, and the picker with it), and
    //       so do the add score list's Cancel and its pick's work, the drop
    //       ended there where it still stood at its list
    //       (close_add_score_list); the
    //       overlay leaves with
    //       it (the reset restores Owner::None, which IS the band's standing
    //       predicate answering false). A no-op when no picker stands.
    //     route_picker_key: THE WHOLE KEY VOCABULARY while a picker stands,
    //       in the render player's router's shape and at its rank in on_key
    //       (under the prompt gate, above every ordinary dispatch), and it is
    //       THE CONTENT'S OPENER CHORDS (architect 2026-10-30: no keyboard
    //       stands under a picker, and the roster tap its veil admits is
    //       the opener's; 2026-10-25, the opener key the way out):
    //       under the project picker Ctrl+O closes, under the settings page
    //       and the value list `;` closes the whole panel, under the trim
    //       presets list `t` closes it, under the BPM form Ctrl+B closes it
    //       and the mode (close_bpm_form, as its Cancel does). EVERY OTHER
    //       KEY IS CONSUMED, the openers' held chords among them — Open
    //       Project's Ctrl+Alt+O (Revert) and Presets' Shift+T (Reset Trim):
    //       no opener's hold stands under its own page (architect
    //       2026-12-18; redesign_button_hold_published, app_state.h). The
    //       picker's other acts are its rows' taps and its controls row's
    //       buttons.
    //
    // No undo (a reopen discards the stack by construction, and the project
    // picker authors nothing); LEGAL ON A READ-ONLY TAB (Ctrl+O is a named
    // entry on
    // read_only_key_blocked's allowlist; bare `'` stays blocked there, its
    // name being the load's). Ctrl+O admits no shift and no alt, so
    // Ctrl+Shift+O stays the strict rule's consumed no-op, and no editor
    // admits the chord: an open editor swallows it whole through
    // route_modal_editor_key like every chord that is not one of its own.
    //
    // THE PICKER IS NO SECOND ROAD ONTO A FIELD: the list is the only road
    // (GLASS NEEDS A ROAD THAT IS NOT TYPING, 2026-08-28), and a row's tap is
    // its one act (no Enter reaches a row).
    // THE VALUE LIST IS A SECOND ROAD ONTO ITS KEY BY RULING (architect
    // 2026-10-25, 2026-10-28 for its keys): the typed `key=`
    // line stands unchanged, and both roads commit
    // through the one body (GuiSettingsEditor::apply_device_setting), so
    // they cannot drift. THE SETTINGS PAGE IS NO SECOND ROAD: its rows open
    // the one editor or a value list, or carry the key's slider, each key
    // by its one door.
    void open_project_picker(
        std::optional<std::string_view> return_seat = std::nullopt);
    void build_project_rows(AppState::FolderOverlay::Owner owner);
    void open_project_commit(int index);
    void projects_delete();
    void projects_rename();
    void open_project_rename_editor();
    void commit_project_rename();
    // THE RENAME'S SESSION MEMORY (architect 2026-12-09; the trim preset's
    // name editor's shape, trim_name_seat_): the name of the row the editor
    // was opened over — the project the commit renames, and the name the
    // return seats the page on — become the new name once a project that is
    // not open has been renamed; and whether the commit has seated the open
    // project's reopen, the close the return then asks after the page is
    // back (handle_settings_editor_key). Written by
    // open_project_rename_editor and the commit alone (the bit cleared by
    // the return that reads it); the editor is modal, so nothing changes
    // them between.
    std::string project_rename_seat_;
    bool        project_rename_closes_ = false;
    void open_settings_page(std::string_view seat_key);
    void build_settings_page_rows(std::string_view seat_key);
    void settings_page_commit(int index);
    void settings_page_slide(int index, int64_t stop, bool lift);
    void spell_slider_row();
    void build_value_list_rows(const std::string& key);
    void value_list_commit(int index);
    void return_to_settings_page(std::string seat_key);
    void open_trim_presets(std::optional<std::string_view> return_seat);
    void build_trim_presets_rows(int highlight);
    void trim_presets_apply(int index);
    void trim_presets_render(bool all);
    void trim_presets_save();
    void trim_presets_save_as();
    void trim_presets_rename();
    void open_trim_preset_name_editor(bool rename);
    void trim_presets_delete();
    void commit_trim_preset_name();
    void open_bpm_form(std::optional<GuiBpmField> seat);
    void build_bpm_form_rows(std::optional<GuiBpmField> seat);
    void bpm_form_commit(int index);
    void bpm_form_render();
    void close_bpm_form();
    // THE LIST'S FILE WRITE, one body for the three changes (the name
    // editor's commit, Save As's or Rename's, and the two confirmations'
    // answers): `presets` SORTED IN
    // PLACE into the list's order (trim_preset_before, the one sort's second
    // caller; a no-op after Delete), then the whole of it through
    // write_trim_presets_file, so the screen and the file never disagree; a
    // failure printed and carded (its two clauses, failure.h). Answers
    // whether the file was written.
    bool persist_trim_presets(std::vector<GuiTrimPreset>& presets);
    // THE NAME EDITOR'S SESSION MEMORY (architect 2026-10-28): the list
    // as it stood when the name editor opened, which the commit judges the
    // name against and appends to (Save As) or renames in (Rename), and the
    // name the return seats the list on — the highlighted preset's at the
    // open (Cancel's return; under Rename the preset being renamed), EMPTY
    // where no row was lit (the return then lighting none), the new
    // one's after a commit; and WHICH ACT OPENED THE EDITOR, Rename or Save
    // As (architect 2026-11-25), the one bit the commit forks on. Written by
    // open_trim_preset_name_editor and the commit alone; the editor is modal,
    // so nothing changes them between.
    std::vector<GuiTrimPreset> trim_name_presets_;
    std::string                trim_name_seat_;
    bool                       trim_name_rename_ = false;
    // REVERT, Ctrl+Alt+O (architect 2026-09-13): reopen the CURRENT
    // project to its last saved state, discarding unsaved changes and the undo
    // history. It never meets open_project_commit's
    // same-project no-op: it seats the open project's own name in
    // app.reopen_project and asks the one close road with the REVERT target
    // (GuiCloseTarget, prompt.h), whose completion is the reopen's. Its own
    // refusals, each a card: a publishing checkpoint and the project model's
    // or the strict dry-run's refusal of the folder on disk — the picker
    // commit's own three, for the picker commit's reasons (the teardown joins
    // the commit worker; a load that fails never reaches a reopen). A clean
    // session reopens with no
    // question; a dirty one is asked "Discard unsaved changes and reload?",
    // Cancel / Reload, as the load confirmation is
    // (GuiPrompt::request_close). A running
    // render is killed by the teardown's worker join, as the picker's reopen
    // kills one. Legal on a read-only tab, under the iteration lock and in the
    // `h` view (the three allowlists admit is_revert_project_key).
    // ITS ONE ROAD IS THE CHROME'S OPEN PROJECT KEY'S HOLD on the main page
    // (architect 2026-10-07: the hold dispatches this chord, run_roster_key),
    // its enabled state the plain act's, so these refusals card from that
    // road; the pull's reload calls the body itself (`question_asked`,
    // below). NOT UNDER AN OVERLAY: under the Projects page the hold is not
    // published (architect 2026-12-18: no opener's hold under its own page,
    // redesign_button_hold_published, app_state.h), and every overlay's
    // router consumes the chord (route_picker_key, route_render_player_key,
    // route_score_viewer_key).
    //
    // `question_asked` IS THE PULL'S RELOAD (architect 2026-09-27): its own
    // prompt already asked whether to discard the session, so the revert
    // reopens with no second question (GuiPrompt::request_close's flag).
    void revert_project(bool question_asked = false);
    void picker_set_highlight(int index);
    void picker_move_highlight(int delta);
    // (close_picker is declared public above, beside
    // close_modal_editors_no_commit, for GuiPrompt::request_close.)
    void route_picker_key(GuiKey key, GuiInputState mods);
    // The picker's standing predicate, the mode bit and nothing else — named
    // so its readers (the openers' refusals and history_load_in_place's,
    // input_key_dispatch.cpp) say
    // what they mean, exactly as render_player_active below does.
    bool picker_active() const { return app.picker.active; }

    // THE BARREL AS THE LAST POINTER MOTION DELIVERED IT (the core's ctrl
    // bit, GuiInputCore::set_ctrl: the S Pen's side button, sampled before
    // the hover report that carried it): written at on_motion's head beside
    // the held button's bit, read by the hover's two gates, on every
    // motion and on every tick:
    //   * THE MARKER'S FACE (hover_admitted): NO MARKER HOVERS WHILE THE
    //     BARREL IS HELD. A hover face says a press there would act as a tap
    //     does, and a barrel press is the zoom's, not the marker's click
    //     (architect 2026-11-20: "good").
    //   * THE WAVEFORM'S HOVER LINE'S (walk_hover_line), THE ONE EXCEPTION
    //     TO "NOTHING HOVERS UNDER THE BARREL" (architect 2026-11-21:
    //     "isn't the barrel only used for zoom? So the hover with the
    //     barrel would only work in the place where the barrel works"): with
    //     the barrel held the line shows OVER THE WAVEFORM ALONE — where a
    //     tip-down seats the one-finger zoom — at the place the zoom anchor's
    //     stem would take (zoom_anchor_seat_at, app_state.h), so the anchor
    //     stem replaces it in place when the zoom starts; over the ruler and
    //     the marker lane it hides the line as it hides every hover.
    // THE BIT IS THE LAST MOTION'S, NOT THE BUTTON'S, and lags it in two
    // cases that show: A BARREL EDGE WITH THE PEN HOVERING — the
    // platform sets the core's bit and delivers no motion for the edge
    // itself (platform_android.cpp's BUTTON_PRESS / BUTTON_RELEASE arm) —
    // so the hovered marker stays, or stays away, until the pen's next hover
    // report, which the walk then answers: the face fades out, or in, from
    // that report; and A PEN'S LIFT — the restore motion at the lift
    // carries the stroke's last bit and the platform drops the bit after
    // that delivery with no motion (platform_android.cpp's UP arm), so after
    // a stroke that ended with the barrel held no marker hovers
    // until the pen's first hover report, which carries the button
    // afresh. Where else it is old nothing reads it to a yes: after a
    // leave (the platform drops the button at a hover exit with no motion)
    // the in-window bit refuses first and the return's own motion rewrites
    // this one ahead of its walk; a finger's motions carry the held
    // button.
    bool pointer_barrel_held_ = false;

    // THE PUBLISH CHORD'S ACT — Ctrl+Shift+S, THE TWO ACTS (architect
    // 2026-11-24): SAVE AND COMMIT, SAVE's long press on the main page, and
    // FORCE SAVE AND COMMIT, the `h` view's Save button's lift — the pull
    // while GitHub is behind, the check while offline, else save and commit
    // under the default title with no question asked. Its one caller is
    // on_key's `s` arm (is_publish_key, gui_input.h); the two acts, the fork
    // and its order are at the definition (input_key_dispatch.cpp). NO TITLE
    // IS ASKED:
    // "I'm always just using the same
    // title, the default. And if I make a mistake, a revert is just a quick
    // load in place away" (architect 2026-10-10).
    void run_publish_chord();

    // -- THE RECIPE APPLY, and the rule it exists to state once ----------
    //
    // A LOAD IN PLACE WRITES EXACTLY WHAT ITS ONE UNDO ENTRY RESTORES
    // (architect 2026-08-24: "load in place should overwrite elements which
    // have undo — so trim is excluded also"). That is the warp store, the phase
    // reset store and the engine settings — what
    // push_undo_both captures — and NOTHING ELSE. Both tab bands stay live,
    // TRIM INCLUDED (trim has no undo; Reset Trim is its recovery), and so do
    // the S/T bit, the W/P bit, the A/B tab, the lamps and
    // projects_repo — and the scale is outside the question entirely, an
    // entry's sidecar not carrying it at all; no sidecar's stored view
    // (its camera, its playhead, its bands) is read. A recipe is a set of
    // markers and an engine block; where the user is standing when he loads
    // one is his own, and the camera, the playhead and the selection move
    // only as a redo of the load's own entry moves them (THE LOAD IS A
    // RESTORE, below). Undo/redo and the `h` view are how he then inspects
    // what the load changed.
    //
    // THE WHOLE LOAD-IN-PLACE FAMILY SHARES THIS ONE BODY — THREE CALLERS:
    // load_render_entry_in_place (a tmp/ entry),
    // load_history_commit_in_place (a commit's sidecars) and
    // load_history_local_entry_in_place (a state of this session's own
    // undo/redo timeline). So the
    // rule lives here rather than in three places, and the three acts differ
    // only in where their three pieces come from and in the tail each keeps.
    // "LOAD IN PLACE" IS ONE CONCEPT TOKEN (architect 2026-08-04): the act that
    // applies a saved state into the live session is named so on every
    // surface — prose "load a render in place", identifiers `load_in_place`
    // (`IconLoadInPlace`, `PlayerButtonAct::LoadInPlace`, the three acts
    // above) — because it IS a load (the source load's own applier, disk
    // untouched) and "in place" says the session stays. It is never shortened
    // to bare "load" where it names the act (bare "load" is the launch-time
    // source load's word), never "adopt", and "commit" means the git
    // checkpoint commit alone (an editor's Enter-commits-the-line keeps its
    // ordinary sense).
    //
    // IT MOVES AS A RESTORE, NOT AS AN OPEN (architect 2026-12-06: "load in
    // place should be like a mass undo event. In other words, no fade, just
    // the normal undo redo type of action, because that's effectively what it
    // is. A load in place is a restore of a given state, so it's like an
    // undo."): NO FADE (canvas_scroll.h's THE FADE is the opens' alone). AN
    // UNDO'S OR A REDO'S MOTIONS START FROM THE LIVE LANE AS THE GLASS SHOWS
    // IT — the step's rows paired (ask_flag_restore, app_state.h), each flag
    // entering, exiting, resizing or moving from where it was last painted —
    // AND NO ROAD REACHES THIS BODY WITH THE LIVE LANE ON THE GLASS, so the
    // body asks no flag's own record: it seats the corners and lands every
    // flag record at its head, and the loaded flags stand in their state,
    // whole or on the lane's motion where a caller hands the lane the glass
    // shows (`lane_outgoing`, asked at the tail after every write and ahead
    // of the kick: ask_flag_lane, app_state.h; null asks nothing). ONE
    // ANIMATION AN ACT, CALLER BY CALLER:
    //   * THE RENDER PLAYER'S (load_render_entry_in_place) runs under its
    //     page, over the lanes (canvas_scroll_veiled), and the page's leaving
    //     right after the act (confirm_load_in_place's player arm,
    //     GuiRenderPlayer::close; PageShell's THE MOTION, the main page
    //     coming back by the Backward half) is that act's one motion: the
    //     main page it brings back shows the loaded lane at rest. The veil
    //     lifts inside the act (the close), so a flag motion asked here would
    //     run under the page's leaving at the next frame rather than land:
    //     the landings are what keep it one motion, and it hands no lane;
    //     for the same reason it marks its camera at once (GuiCameraFlight::
    //     at_once_write), so the restore's landing below stands under the
    //     page rather than flying as the page leaves.
    //   * THE HISTORY VIEW'S TWO (load_history_commit_in_place,
    //     load_history_local_entry_in_place) find the view's diff lane on the
    //     glass, not the live one, and their lane MOVES AS THE VIEW'S LANE
    //     MOVES AT ITS PLAIN EXIT (architect 2026-12-06: "shouldn't it slide
    //     in? also, remember that revert changes the standing view, while
    //     load in place should not, so they are diff."; render.h's THE
    //     COLUMN'S SWITCH, the history view's edges): the view's items
    //     collapse as the loaded flags expand, on the lane's one motion,
    //     asked once. Each captures the view's lane (capture_flag_lane)
    //     after its last refusal and ahead of the view's close, which asks
    //     nothing and lands every record (close_history_mode's `lane_moves`
    //     false: an ask there would start the motion over the live flags the
    //     load replaces and this body's land would end it); this body lands
    //     every record again with the corners' seat, and asks the motion from
    //     the captured lane at its tail, so the loaded markers are the live
    //     column's when it starts and nothing it owns is landed after it.
    //     THE CORNERS SEAT as at the plain exit, where the listing changes
    //     and no key matches: the loaded flags in their state at once, the
    //     selection the restore's (below). AT ONCE, asking nothing, where the
    //     ask's own terms say so ("Remove animations", no flag on either
    //     side); a page of the chrome over the lanes or no audio lands it at
    //     the next frame (GuiInputHandler::step_flag_widths); no slide
    //     flies at the answer (the question's page over the lanes landed it,
    //     GuiInputHandler::tick_canvas_slide). The question's dialog leaves
    //     by its own stock exit over the motion, its model closed ahead of
    //     the act (GuiPrompt::activate_response). THE STANDING VIEW DOES NOT
    //     CHANGE on these roads, and here it differs from Revert, a reopen
    //     with the open's fade: the tab, the audio view and the Warp / Phase
    //     Reset column are the view's own as the glass showed them (the
    //     view owns no navigation state, AppState::HistoryMode; neither the
    //     close nor this body writes them). THE CAMERA STANDS AT ONCE on
    //     these roads: the view's exit inside the act is a change of the
    //     picture the camera travels over (canvas_scroll.h's THE PICTURE IS
    //     THE SAME, the history view's bit), so whatever the restore's
    //     landing below moves lands at once, and the lane's motion is the
    //     act's one animation (THE LADDER), over the picture the landing
    //     left.
    // THE LOAD IS A RESTORE: ITS SELECTION, PLAYHEAD AND CAMERA ARE A REDO'S
    // OF ITS OWN ENTRY (architect 2026-12-06: "load in place is just a form
    // of undo. does the viewpt travel to the loaded sidecar's location?
    // howab otu the playehda? undo allow the movement of these, so i guess
    // it should travel, but via hte undo route, no? as far as hsitory view,
    // ok to lost place"; earlier the same day: "it should basically work on
    // the same principles as undo. Moving the camera as needed, the waveform
    // deforming in target view as needed"; and of a load changing markers
    // across the piece, which the framer then zooms out to show: "i know,
    // and that is correct"). The act and a redo of its entry are one in
    // selection, playhead and camera, through the restore's own bodies
    // (Undo::land_load_in_place): in target view the playhead carried to
    // its own instant across the re-warp (the restore's map-change re-land,
    // which clamps the cursor and the camera into a domain the load
    // changed); the rows the load changed in the column shown selected (the
    // post-restore rules with no hint: every row there that equals no row
    // of the store replaced, restore_touched_indices, app_state.h);
    // the playhead landed on their focus; the camera the landing owner's
    // Restore over them and the places the load emptied beside them
    // (architect 2026-12-30) — nothing moving where they are on screen, a
    // singleton off screen centered, a group's range centered where it fits
    // and the span framer zooming out where it cannot fit
    // (land_and_frame_active_markers), a singleton under the hold that is
    // the marker the playhead stood on holding the playhead's column
    // (Undo::restored_focus_stood, asked as a redo of the load's entry; a
    // singleton elsewhere takes the Restore whatever the bit) — and where
    // the restore selects
    // nothing, the load having changed nothing in the column shown or only
    // removed rows there, the camera of the places it emptied alone, none
    // where it emptied none (Undo::restore_visual_tail, the tail's rule). WHERE
    // THE RESTORE SELECTS NOTHING, THE MARKER ON THE PLAYHEAD IS SELECTED
    // (architect 2026-12-06: "We do marker selection on view switch by
    // coincidence with the playhead because we don't store the state"), as
    // a view switch selects it, the playhead unmoved and the seat moving no
    // camera:
    // by the act's end's seat (settle_selection_on_playhead, architect
    // 2026-12-17), for a redo or an undo of an entry as for the load
    // (Undo::restore_visual_tail's empty arm, whose own camera shows the
    // places the step emptied in the column shown, architect 2026-12-30;
    // architect 2026-12-07). The camera flies or stands at once
    // by the act's own terms (canvas_scroll.h's THE CAMERA IN FLIGHT): the history roads
    // change the picture and the render player's caller marks its camera at
    // once (both above), so on every road that reaches this body today the
    // camera's move lands at once.
    //
    // ITS PRECONDITIONS, both the caller's: every input is read, validated and
    // past its last refusal (nothing here can fail, and nothing may mutate
    // before it), and the `h` mode is already closed where each caller's own
    // reasoning puts that close. What it does, in order: snapshot the outgoing
    // stores, replace both, clear the selection, push ONE cross-file undo entry
    // (the live W/P as its op_mode and NO tab override — the entry belongs to
    // the tab the user is standing in, no tab switch happening), run
    // the bpm scratch wipe (a statement over a set that already carries
    // defaults — NO bracket is touched and NEITHER sweep-mode bit moves
    // (2026-09-02: iteration mode is where you stand; the act cannot run
    // under a lit lamp at all, the lock refusing it; the reasoning is at the
    // body),
    // assign the engine block, take the store-change basis reset, land as a
    // redo of the entry (Undo::land_load_in_place, over the picture read
    // ahead of the first write: the re-land, the selection, the land and
    // the camera), ask the lane's motion from `lane_outgoing`, and run the
    // sync/invalidate/trigger tail. Each
    // caller keeps its own tail after it (the tmp/ wipe, the
    // stderr line, the full-window invalidate).
    void apply_recipe_in_place(
        std::vector<GuiWarpMarker> warp,
        std::vector<GuiPhaseResetMarker> phase_resets,
        const EngineSettings& engine,
        const std::shared_ptr<FlagLaneInk>& lane_outgoing);

    // THE PROMOTE ROADS' PAST-EOF WALL GUARD (2026-08-29), the ONE owner for
    // the three roads that install a marker set the LIVE stores did not
    // author. It asks the loader's own shared guard
    // (first_past_eof_wall_defect, marker_store_validate.h) of a candidate
    // marker set — the two columns — against THIS session's audio and hands
    // back the guard's own first-offender sentence, or nullopt when every position is inside its
    // wall.
    //
    // WHY IT EXISTS: the startup loader and the picker's dry run both call
    // that guard, and a marker past `total - 1` is the ADVERSARIAL class they
    // hard-fail on — "the audio was swapped outside the GUI". But a `tmp/`
    // cell, a checkpoint's sidecars and a diff flag's then side are all
    // sidecar-shaped state authored against WHATEVER audio stood at the time,
    // and none of them passed through those two doors. Without this the
    // program could install a marker past the wall, Ctrl+S would write it, and
    // the next launch would refuse the file this program wrote — the same
    // class as a program-written file the program then refuses. It also keeps
    // warp_frame_map_build.cpp's "unreachable from a live store" wall true.
    //
    // THE TRIM PAIR PASSED IN IS THE LIVE ONE and can only pass: a load in
    // place writes no trim, every trim gesture walls at total-1, and the load
    // boundary proved this pair at startup. It is passed because the guard's
    // six checks are one call; the marker arms are the only ones that can
    // fire here.
    //
    // THREE CALLERS: load_render_entry_in_place and
    // load_history_commit_in_place (each of the parsed two columns, before
    // apply_recipe_in_place) and run_history_revert (of the markers the
    // subject's REMOVED flags would restore, refusing the whole revert). The
    // LOCAL-tab load is deliberately NOT a caller: its state is a snapshot of
    // THIS session's own stores, which were proved at the load boundary and
    // walled by every gesture since, so there is no foreign authoring in it.
    std::optional<std::string> in_place_load_wall_defect(
        const std::vector<GuiWarpMarker>& warp,
        const std::vector<GuiPhaseResetMarker>& phase_resets) const;

    // load_render_entry_in_place: apply render entry `e`'s frozen sidecar recipe
    // (.settings + the two marker columns) as the new authoring baseline,
    // view-agnostic (source OR target authoring view). Reads and validates the wav's
    // existence and all three sidecars BEFORE mutating any store, and returns
    // false leaving authoring untouched on any missing/malformed input — each
    // such genuine-failure arm naming its cause and path on stderr and on a
    // `Load in place refused: …` card
    // (the local `refuse`); otherwise applies the recipe through
    // apply_recipe_in_place above — the two marker columns and the engine
    // block, the
    // file's view keys and tab bands ignored — wipes tmp/, and returns true.
    // ONE CALLER: the RENDER PLAYER's Load in place button through
    // its confirmation (confirm_load_in_place's player arm, the highlighted
    // batch cell), which copies the entry before calling — the tail wipes
    // tmp/. One road, no typed entry id: the no-second-road doctrine holds
    // plainly here.
    // THE ENTRY'S SIDECARS ARE TRUSTED: written once at dispatch and never
    // hand-edited, so a malformed one fails its own parse and there is no
    // adversarial content re-attestation — the render worker's source-clobber
    // backstop and the engine tripwires are the last-ditch guards.
    bool load_render_entry_in_place(const AppState::RenderEntry& e);

    // load_history_commit_in_place: the same act with the COMMITTED HISTORY as its
    // source — apply the three sidecars the commit walk's member at `member`
    // carries as the new authoring baseline, in memory, with the disk
    // untouched. `member` is the VIEWED index (the one caller,
    // confirm_load_in_place, hands it the index it parked), and the ACT reads
    // that member's
    // ADDRESS — its commit SHA — because the close inside the act drops the
    // session that holds it.
    // Validate-before-mutate like its sibling: the address, the three-sidecar
    // presence and all three STRICT whole-file parses run before any store is
    // written, each failure returning false with one stderr line naming the
    // cause and the file. No wav is compared (a commit carries no
    // audio — the loaded source is the source), no tmp/ wipe and so
    // no running-render guard, and the mode itself closes as part of the act.
    // Gated on the mode standing: the piece's directory is the session's.
    // Full behaviour paragraph at the definition.
    bool load_history_commit_in_place(std::size_t member);

    // load_history_local_entry_in_place: the same act with A STATE OF THIS
    // SESSION'S OWN UNDO/REDO TIMELINE as its source (architect 2026-08-08) —
    // apply the walk member at index `member` (the VIEWED index, handed over
    // by confirm_load_in_place in the same currency its commit sibling takes,
    // so neither arm of the fork maps a number) as the new
    // authoring baseline. Validate-before-mutate like both siblings: an index
    // past the walk's member count, or one the walk cannot answer for, is one
    // stderr line and a false return with nothing touched. It restores exactly what an undo
    // entry carries — the two marker columns and the engine block — which
    // is exactly what its two sidecar-sourced siblings write as well,
    // and it writes them THROUGH the same body
    // (apply_recipe_in_place above), so the three differ only in where the three
    // pieces come from. It applies them ON TOP as ONE new undo entry
    // rather than as a rollback, writes no disk and
    // closes the mode as part of the act. Full behaviour paragraph at the
    // definition.
    bool load_history_local_entry_in_place(std::size_t member);

    // THE SWEEP'S TRIM WRITE (architect 2026-08-18 — the region IS the trim):
    // one ANCHOR and one MOVING end, both whole SOURCE frames already inside
    // the song walls (sweep_trim_frame_at_x below is their one producer),
    // written straight into the trim store as an ordered pair — no domain hop
    // in here. Its one entry is the TRIM arm lamp's touch sweep, which
    // calls it PER MOTION EVENT, so a stroke sets the trim in one gesture. It takes the setter's regime at the first accepted change
    // — the trim-mutation playback stop; the selection left alone (architect
    // 2026-12-17) — and leaves the
    // shared commit tail to the release (commit_region_sweep); it writes no playhead (the rule at the head of
    // input_trim.cpp). IT ENFORCES NO
    // WIDTH: the ordered pair is written as the two ends describe it, walls
    // apart, and a COINCIDENT stroke is cleared to the whole song by the
    // release's auto_clear_crossed_trim, the shared escape.
    // Returns whether a bound was actually written, which is the release's
    // commit gate. The MAXIMIZER is the recovery route.
    bool write_trim_from_sweep(int64_t anchor_source, int64_t moving_source);

    // THE SWEEP'S ONE PLACE->TRIM ROUTE: the whole SOURCE frame a
    // waveform-relative real place authors, through
    // authored_frame_at_x_on_basis over the displayed-or-live target map
    // on the item viewport basis with the song walls applied after
    // (trim_bound_frame_at_x, input_trim.cpp, the family's one owner: the
    // frame under the pen's real place, architect 2026-11-15, the no-grid
    // arc). Both of the sweep's
    // trim ends (the arm's anchor, the motion path's moving end) come from
    // here and nowhere else; a playhead placed at the same place
    // takes the active-domain frame from playhead_frame_at_click_x
    // instead, the two domains kept apart (the rule and its reasons are at
    // RegionDragState::anchor_source_frame and at the definition).
    int64_t sweep_trim_frame_at_x(double x) const;

    // (NO MINIMUM TRIM WIDTH: the architect found an enforced minimum
    // distracting and too short to be worth its machinery, and ruled the
    // degenerate cases get the no-backstop treatment (2026-08-19). What
    // answers each degenerate shape is at write_trim_from_sweep in
    // input_trim.cpp. No span floor stands at a gesture: the render boundary
    // owns whether a window is honorable, and it answers with an untrimmed
    // render, not a refusal.)

    // Shift+T MAXIMIZES the trim to the full window [0, total-1] — RESET TRIM
    // (architect 2026-07-30; on the PRESETS key's hold, 2026-11-08: the full
    // window renders untrimmed and plays to the
    // natural end). Read-only admits it (trim is band, the ruling at
    // read_only_key_blocked); the body then delegates WHOLE to
    // handle_trim_clear_both. A trim MAXIMIZER, not a setter; like every
    // trim route it leaves the selection alone. It is also THE RECOVERY ROUTE — trim has no undo, and this is
    // the keyboard's way back to the whole song, the pointer's and the finger's being a bound dragged onto its
    // partner.
    void handle_trim_maximize();

    // Write the FULL window [0, total-1] and show the whole song (architect
    // 2026-12-30, the framer a full trim's preset apply runs,
    // run_span_framing_command). Silent no-op when the window is
    // ALREADY full (an identity guard — an already-maximized Reset Trim
    // repaints nothing, frames nothing and triggers nothing; its body's own
    // stop sits inside the guard). The caller is handle_trim_maximize.
    void handle_trim_clear_both();

    // Field-reset core shared by handle_trim_clear_both (the Shift+T maximizer)
    // and the crossed-commit reset below: write the canonical full pair for the
    // loaded source through the one seeding owner, full_trim_window
    // (app_state.h). No invalidation and no trigger — callers own their repaint
    // tail. One implementation so the two can never drift.
    void reset_trim_to_full_window();

    // Crossed/equal trim cannot REST (ruling comment at the definition): when
    // end_frame <= begin_frame — exact integer compare — at a trim COMMIT, RESET
    // both bounds to the song edges (silent: in target view the scrim
    // slides off to the walls; this being the one owner every former reaches). Recognizes the already-full window first, so the one-frame
    // canonical pair [0, 0] is left alone rather than reset every commit. Called
    // by every trim commit site after its mutation and before its
    // invalidations, so the repaint shows the reset state.
    void auto_clear_crossed_trim();

    // THE SHARED TRIM COMMIT TAIL, in code rather than in prose: every
    // trim-SETTING commit runs the same four acts in the same order
    // (auto_clear_crossed_trim, the waveform repaint, the target-render
    // trigger, and the TRIM arm lamp put out — architect 2026-11-17:
    // a trim write ends the sweep posture, set_trim_armed) and NO PLAYHEAD
    // WRITE (architect 2026-11-07: no
    // trim writer moves the playhead, the rule at the head of
    // input_trim.cpp, a trim flag's own drag its one exception, which
    // moves it itself), and this member is their one spelling. TWO
    // CALLERS — the SWEEP's release (commit_region_sweep, input_pointer.cpp)
    // and the trim presets list's apply (trim_presets_apply,
    // input_key_dispatch.cpp, both bounds at once). commit_trim_write is its
    // first three acts without the lamp's, the tail of A TRIM FLAG'S DRAG
    // (end_trim_flag_press, input_trim.cpp), which leaves a lit TRIM lamp as
    // it stands (the difference stated once at commit_trim_mutation's lamp
    // line, input_trim.cpp; architect 2026-12-03).
    // Callers own everything around it: their refusals and the playback
    // stop, which differ per route by
    // ruling (no route touches the selection, architect 2026-12-17). ONE DELIBERATE NON-CALLER, a different tail by design:
    // handle_trim_clear_both (the Shift+T maximizer resets rather than
    // auto-clears — a non-setter), which spells its own reset, repaint,
    // trigger and the TRIM lamp's put-out.
    void commit_trim_mutation();
    void commit_trim_write();

    // THE TRIM FLAGS' PRESS AND DRAG (AppState::trim_flag_selected, the
    // behavior's one statement; definitions in input_trim.cpp):
    //   run_trim_flag_press — a plain or barrel press on a trim flag, AT THE
    //     PRESS as a marker's click acts: the play stopped, the markers'
    //     selection cleared and that flag selected alone, the playhead landed
    //     on its landing (trim_flag_landing_frame), the flag held pressed,
    //     the press armed (AppState::trim_flag_press). IN THE HISTORY VIEW
    //     (architect 2026-12-04) the view's own pair cleared in place of the
    //     markers' selection, which stands under the view untouched, and no
    //     press armed: no drag there.
    //   apply_trim_flag_drag — one motion past the slop: the bound written
    //     where the pen puts the flag, its partner wall one frame short of
    //     the other bound, the playhead towed to its landing.
    //   end_trim_flag_press — every end of the press, the lift, a lost
    //     button and the force-end alike (pointer gestures have no cancel):
    //     the press disarmed, and where a bound was written the trim
    //     commits' tail less the lamp (commit_trim_write: a lit TRIM lamp
    //     stays lit).
    void run_trim_flag_press(GuiTrimFlag flag, const GuiPointerPlace& at);
    double end_bound_dx() const;   // End's bound's x from its place
    void apply_trim_flag_drag(const GuiPointerPlace& at);
    void end_trim_flag_press();

    // (THE TOUCH HOOK BODIES ARE NOT HERE: apply_touch_nav_update,
    // end_touch_nav, the pan-zone query and the region trio
    // (begin/update/end_touch_region) are PUBLIC entry points —
    // main.cpp's hook wiring calls
    // them, like on_key and on_motion — declared beside those siblings above;
    // the nav implementation lives beside the strip drag's in
    // input_pointer.cpp, whose application chokepoint it shares, and the
    // region bodies beside the former's own press half there.)

    // One scrub ACT at an active-domain frame: THE SCRUB ALWAYS PLAYS
    // (architect 2026-09-21). A live session is ended
    // through the one stop body and then, in the same act, the launch path
    // runs (the target-view is_updating gate + scrub_launch_at) at the given
    // frame, capturing its end_sample freshly there and playing once to it; a
    // refused launch leaves the click stopped. What the stop ends (the A/B
    // audition, the car's loop of the trim) is stated at the definition.
    // Sole caller: the one-shot scrub body (scrub_press_at).
    void scrub_act_at(int64_t frame);

    // The scanner scrub body. ONE CALLER: the DEFERRED CLICK
    // ACT's scrub arm (run_nav_click_act), reached by a MOTIONLESS RELEASE of a
    // plain lower-half waveform press. IT RUNS AT THE LIFT (architect
    // 2026-08-13: "the playhead scrub is an outlier. We do
    // everything on lift the finger or on mouse up, but the playhead scrub, we
    // do right on mouse down. We should remove that"), so the lower half's
    // press arms the pending click alone, a drag there being the touch
    // layer's pan (or, under the lit TRIM lamp, its armed sweep). Given
    // the click's waveform-relative column, run ONE scrub
    // act (scrub_act_at — stop a live session, then launch) at that column's
    // frame — the scrub is ONE-SHOT per click (architect 2026-07-23, the
    // Ableton model): the press arms only the pending click, a held press does
    // nothing further, and a drag past the threshold replaces the act with the
    // pan, so each click pays AT MOST one stop quiescence fence and a stopped
    // session's launch pays none. A gutter/invalid column
    // (outside [0, area.w)) is a silent no-op (no launch position). Touches
    // NOTHING else — no selection, trim, cursor, lamp, or double-click seed.
    // THAT is what makes it the REGION'S PREVIEW GESTURE (architect
    // 2026-07-30): clicking inside the trim window auditions from the clicked
    // frame and moves nothing, which is why Space carries no region launch
    // of its own. It is also THE HALVES' ONE DIFFERENCE: the upper half's act
    // deselects and places the cursor, and this one does neither.
    // Playback stays alive from the press to the act (the press claims nothing
    // and stops nothing, and no key arrives while the pending stands — on_key's
    // drag-modal statement; the upper half's placement, by contrast, stops the play,
    // architect 2026-10-06); since the scrub always plays (architect 2026-09-21),
    // what the act finds decides only whether it pays the stop's fence.
    void scrub_press_at(double click_rel_x);

    // THE S/T CHOKEPOINT, the set-to form: put
    // app.active_audio_view at 'S' or 'T', a no-op when it is already
    // there. Stops any current playback before switching domains. Source →
    // Target translates app.viewport_start_sample / playhead_cursor_sample /
    // zoom_level through the current warp_frame_map in place and enters target
    // view only when target view is available (a refusal leaves the view where
    // it was and says one stderr line, nothing on screen — so callers read the
    // verdict off app.active_audio_view rather than a return value; the ruling
    // is at validate_target_view_entry above). Target-view playback
    // is allowed once the target buffer is ready; target render
    // update-in-progress gates playback elsewhere.
    //
    // THE COLUMN IS NOT ITS BUSINESS: both columns pair with both
    // audio views (architect 2026-10-12), so the
    // switch carries either column across the flip.
    // Its callers each name a view: the Source / Target selectors (bare
    // 1 / 2),
    // Undo::restore_history_entry, which restores the entry's own S/T tag
    // (UndoEntry::audio_view) exactly as it restores the tab and the column,
    // each through that axis's owner, and
    // bare `i`'s ON edge in source view, which crosses to target
    // before it lights grid iterations (handle_mode_keys'
    // `i` arm, input_key_dispatch.cpp). Shift+S and the phase-reset
    // propagate's paste stay in their audio view and do not call it.
    void switch_active_audio_view_to(char target_view);

    // SHIFT+S — DROP A PHASE RESET FROM THE WARP COLUMN, STAYING IN THE AUDIO
    // VIEW (architect 2026-10-12: "source stays source, target stays target"
    // — S+W lands in S+P, T+W in T+P). The act switches the
    // column to P through its writer and then runs the ONE lead-in drop bare
    // `s` runs there, so it is bare `s` with a column switch in front of it
    // and never a second drop body; the drop takes the kN/2 lead-in in either
    // audio view (drop_at_playhead_source_frame, app_state.h). In the P
    // column it refuses whole as already crossed. NO PLACE IS TAKEN
    // (architect 2026-11-17, "let's do anything-goes for phase"): the reset
    // drops wherever the lead-in lands, on a frame or in a window another
    // reset holds included.
    //
    // ONE RESET FROM THE PLAYHEAD, WHATEVER THE SELECTION (architect
    // 2026-12-02: "the long press is always just one marker, one phase reset
    // from the playhead"): with none, one or many warp markers selected the
    // act is the same (the body's head).
    //
    // WHAT IT LEAVES BEHIND: the new reset SELECTED and the playhead ON it —
    // both the drop's own doing, which is why the column switch (whose
    // selection clear would undo them) has to run first. ONE undo entry, the
    // drop's, tagged the standing audio view / P / the standing tab.
    //
    // THE REFUSALS ARE EVERY GATE THE CHORD ALREADY PASSES, none of them new:
    // the read-only lock (read_only_key_blocked drops Shift+S beside bare `s`
    // — a phase reset is authored content), the `h` view (its allowlist admits
    // neither), a standing modal (on_key's ranked dispatch above the arm) and
    // a blank session. The drop's own refusals stay its (the painted edge,
    // asked after the switch); no place is taken on the phase-reset column
    // (architect 2026-11-17). IT SPENDS THE ADD TO SELECTION LAMP on its
    // accepted path, in the drop's create body (selection_consumed's
    // inventory, app_state.h).
    //
    // ONE CALLER: on_key's Shift+S arm, which the chrome's Drop Marker key
    // reaches through the ordinary chord dispatch — its hold reaches this
    // very chord (redesign_button_shift_admits), so there is no second
    // road.
    void drop_phase_reset_crossing();

    // The read-only bit's one setter (2026-09-04: one setter, so no two
    // roads drift apart on damage). One road writes the bit in-app: bare `o`
    // on the active tab, which the chrome's Read-Only key reaches through
    // that chord; the settings editor writes no read-only key
    // (architect 2026-11-19: "One, agree."). `tab_view` is 'A' or 'B' and
    // resolves the band exactly as every other per-tab route does;
    // read_only lives in the band for both tabs and is never mirrored to a
    // live field.
    //
    // What it does: writes the named band's bit, and invalidates the top strip
    // when that band is the active one. No canvas painter reads the bit: the
    // Read-Only key's lit state (its one Lock glyph never swaps) and the keys
    // whose enabled state moves with the flag are the chrome's, the KEYS
    // section following the bit at the tick's publish
    // (redesign_button_selected, redesign_button_enabled). A write to the
    // parked band takes no damage at all.
    //
    // History-less, like every band key: no undo entry, no dirty bit; the
    // value persists on the next ordinary Ctrl+S, which a locked tab may run
    // itself. A same-value write is a no-op.
    void set_tab_read_only(char tab_view, bool value);

    // THE UNDO / REDO COMMAND, ONE BODY: the iteration lock's pair of cards,
    // the empty-stack and
    // other-tab-read-only refusals (history_step_actionable), then
    // Undo::do_undo / do_redo. The caller
    // has passed on_key's head gates.
    // TWO CALLERS: the Ctrl+Z arm, and run_undo_redo_without_key below.
    //
    // THE CAR'S ROAD ONTO IT (architect 2026-09-17 — the head unit's Previous
    // and Next with the render player closed and no transport session live
    // are Ctrl+Z and Ctrl+Shift+Z WHOLE, GuiCarTransport::car_skip's rest
    // arm; architect 2026-11-19: a live session's are a seek): a
    // deliberate press that asks on_key's head gates first through the same
    // verdicts and sentences on_key asks (a drag owning the keyboard, a
    // keyboard-modal editor swallowing the chord, the authoring lock — a
    // read-only tab cards the act by name), the routers and the `h` view's gate
    // ranked above them being the caller's to drop, and on_key's no-piece
    // gate having no car press to answer (the open's hold drops the car's
    // commands until the load). The gates' statement and order are at the
    // definition. NEITHER ANSWERS: the step is the whole press on both roads
    // (the console's step plays nothing, architect 2026-11-19).
public:
    void run_undo_redo_command(bool redo, bool to_end);
    void run_undo_redo_without_key(bool redo);

    // THE CAR'S TRANSPORT ROAD (architect 2026-09-17 — each car button is
    // its key, so the head unit's play meets what bare SPACE meets; its live
    // seek too, a transport act of the console's, 2026-11-20): BARE
    // SPACE'S HEAD GATES, asked in on_key's order through the same verdicts
    // and sentences, true when the press died at one (having carded whatever
    // the key cards). It is the GATES ALONE and not the key whole — the
    // play's ACT is the car's own loop of the trim and the seek's the car's
    // own seek, and Space's target-view readiness gate ranks below these —
    // so the cluster keeps the acts and takes the gates from here. TWO
    // CALLERS, GuiCarTransport::car_toggle and car_skip's live arm, which
    // have dropped the routers and the `h` view first. The statement and
    // what it deliberately does not ask (the editor swallow's card, the
    // authoring lock, on_key's no-piece gate) are at the definition.
    bool car_play_refused_by_key_gates();
private:

    // The car's two roads' gate halves: the pointer gestures' membership —
    // the car's own question, a head unit's press being the one producer
    // that can land mid-gesture (architect 2026-10-30: no key can; on_key's
    // statement at the gestures) — and on_key's authoring lock
    // verdict-and-card, hoisted (true = the lock dropped the chord; its
    // ruling stays at its site in on_key). `read_only_act` is the act's name
    // the read-only card says (read_only_act_card, notifications.h): the
    // car's road passes its act, and on_key passes nullptr, no producer
    // reaching the read-only sentence on its road (the walk at the gate).
    bool keyboard_owned_by_pointer_gesture() const;
    bool authoring_lock_refuses_chord(GuiKey key, GuiInputState mods,
                                      const char* read_only_act);

    // THE WAVEFORM MAGNIFICATION LAMP'S TWO WRITERS (architect 2026-09-24;
    // the seat 2026-12-07): THE KEY'S SWITCH and THE OPEN'S SEAT, the only
    // writers of AppState::show_waveform_magnification, of its spring's end
    // and of AppState::magnify_kicked_word. The bit is a STICKY LAMP, the
    // device's (architect 2026-11-24): stored in the device key `lit_lamps`
    // at every edge (main.cpp's refresh_lit_lamps); never in the undo
    // domain. LIT, the waveform picture carries the continuous gain derived
    // from the source (GuiAudio::gain_curve) in both audio views; DARK, it
    // is the raw picture. The key's lit state rides the KEYS section, lit or
    // dark at the tap whatever the spring. History-less; display-only;
    // silent.
    //
    // THE SWITCH, set_show_waveform_magnification — set_tab_read_only's
    // shape with ONE press road: the bare backtick, which the chrome's
    // MAGNIFY key reaches through that chord, in either audio view, on a
    // loaded piece. Writes the field and sends the picture to its new end on
    // THE MAGNIFICATION'S SPRING (AppState::magnify_spring owns the rule:
    // from the share on screen, a spring in flight turned round from its
    // value and velocity), or — the system's animations off — lands it there
    // at once; then kicks the synchronous rebuild iff the plate's gain field
    // changed across the write (Viewport::kick_waveform_sync_if_gain_changed),
    // so a landing shows in the press's own frame and a spring's first
    // moving frame is its step's (step_magnify_spring below), and records
    // the word it leaves.
    //
    // THE SEAT, seat_waveform_magnification — seat_lit_lamps' arm for
    // MAGNIFY, run once per open before the load: the field from the stored
    // word, the spring landed at that end (no motion: an open is no act of
    // his on the lamp), and the kicked word recorded as the gain word that
    // state names (waveform_gain_fingerprint, which reads the bit and the
    // spring alone, so it is evaluable with no piece loaded). IT OWES NO
    // KICK: no plate exists before the load (compute_waveform_render_inputs
    // answers no plate with no audio), and the load's first plate is
    // rendered from a fingerprint that already carries the seated word; a
    // kick there would reach the camera's chokepoint and the working column
    // before either exists. With the kicked word recorded, the spring's
    // tick and step (tick_magnify_spring, step_magnify_spring) see no word
    // left behind and ask nothing on the held frame.
    void set_show_waveform_magnification(bool desired);
    void seat_waveform_magnification(bool lit);

    // THE LANE MODEL (architect 2026-07-30):
    // true when the arrows currently address the MARKER lane. The bare
    // horizontal arrows step one millisecond per press (a hop on the
    // phase-reset column); the lane decides WHAT
    // moves. A selection IS the marker lane: the step moves the FOCUSED MARKER
    // and the always-visible cursor RIDES ALONG, because every marker-lane
    // route (the two position nudges, and the warp column's warp nudge in
    // target view, which moves the focus's image by its governor's tempo)
    // re-lands the playhead on its focus. With no selection the
    // arrows are in the WAVEFORM lane and step the cursor alone. The model
    // stands on the marker-nudge behaviour itself. LANE EXIT IS ANY
    // DESELECTING ROUTE (architect 2026-07-29): Home/End, a waveform click, an
    // undo restore that empties the selection, and so on (a trim setter is
    // none, architect 2026-12-17). There is no
    // gesture fallback, so a marker-lane step that refuses stays a consumed no-op.
    // Distinct from the AUDITION SCRUB, which is untouched by all of this: that
    // is the waveform's one-shot CLICK ACT (scrub_act_at / scrub_press_at — the
    // lower half's motionless release, its one entry),
    // a pointer act that starts or stops a scanner and
    // never moves the resting cursor. "Scrub" names that and only that.
    // ONE READER, the on_key dispatch (which picks the
    // lane); read_only_key_blocked's is_playhead_step entry — which admits the
    // bare horizontal arrows (they bind no modifier) only in
    // the waveform lane, this gate being their
    // sole read-only defense — reads the lane through the lock's own owner
    // horizontal_arrow_step_lock_admits (app_state.h) instead, so the Left /
    // Right keys' enabled state can read the same answer. THE BODY
    // DELEGATES TO marker_selection_standing (app_state.h):
    // the lane IS a standing selection, and that fact has readers among the
    // keys' enabled predicates (the arrows' horizontal_arrow_step_actionable
    // among them) which cannot call a handler member — so the expression lives
    // once, out there, and this member keeps the lane's name and contract.
    bool playhead_in_marker_lane() const;


    // A KEYBOARD-TAKING MODAL STANDS — THE ONE PREDICATE (architect
    // 2026-10-25: "acts that need a keyboard — shouldn't they just be
    // modals? … if we want to make that rule, the buttons at the top stop
    // responding, and even the waveform stops the pan and drag, that would
    // be okay. When I have the editor open, I want to be sure I'm editing
    // exactly what I'm looking at and nothing else"). True while ANY editor
    // stands — the line editor (a settings value, the trim preset's name, the
    // BPM form's line), the flag editor and the iteration bound editor
    // (AppState::text_editor_session, the one membership;
    // any_text_editor_active is the same expression under its other name),
    // each the chrome's own text field (architect 2026-11-29), in the one
    // one-field dialog (2026-12-03). Such a modal
    // ADMITS ITS OWN VOCABULARY ALONE: Esc and Enter — every other key, press
    // and touch gesture on the canvas is consumed, silently, and the editor
    // greys the whole roster behind it, a lit key lit and inert — the main
    // page's, or under a line editor the opener of the list it was opened
    // from
    // (redesign_button_enabled's record of the classes and its first arm,
    // architect 2026-11-20; roster_face_page_owner). THE GREY IS THE KEYS
    // SECTION'S LOOK ALONE: this predicate's veil (roster_arm_veiled) is
    // what keeps every key dead. The way out is Esc
    // (cancel) and Enter (commit) alone (the EditorCancel and EditorCommit
    // commands). A PRESS ON THE CANVAS CLOSES NOTHING, for the lane editors
    // (the flag editor, the iteration bound editor) as for the line editors:
    // every editor is a pure modal, no press closing one as Esc does (architect 2026-10-29: "I think we can
    // reverse that, because the escape key should be at a very convenient
    // position on the keyboard"). (The press's owner is on_button_press's
    // veil, input_pointer.cpp.)
    // THE READERS — EVERY "a modal editor
    // stands" question asks this; a question about the line editor alone
    // reads AppState::dialog_editor_session() != 0, saying why
    // at its site:
    //   KEYS — on_key's editor gate (input_handler.cpp, with
    //     modal_editor_key_blocked: silent),
    //     history_load_in_place's guard, and the car's two roads onto the
    //     key gates (run_undo_redo_without_key, car_play_refused_by_key_gates,
    //     silent belts behind GuiCarTransport::admits, which is a reader too);
    //   POINTER — on_button_press's veil (every press on the canvas),
    //     the key tap's veil (roster_arm_veiled, ui_key_tap), on_motion's
    //     editors' branch, the hover's main-page gate
    //     (main_page_takes_press_at_pointer), the canvas scroll's veil
    //     (canvas_scroll_veiled's argument, canvas_scroll.cpp), and the touch
    //     road — the navigation's refusal (apply_touch_nav_update) and the
    //     armed sweep's (begin_touch_region), one predicate.
    // THE RENDER PLAYER AND THE PICKER ARE NOT IN IT (2026-08-28): each is
    // an OVERLAY, not a text editor, with its own predicate
    // (render_player_active, picker_active, folder_overlay_stands) and its
    // own router and veil.
    // IT IS NOT A PLAYBACK-STOP PREDICATE. The stop has ONE owner,
    // GuiPlaybackLifecycle::stop_playback_for_modal_open, which every open
    // site calls and which records the whole decision table (every editor's
    // open stops, the lane editors' included, architect 2026-11-20; the
    // dialog editors and the prompts likewise).
    // PUBLIC for the car's gate (GuiCarTransport::admits).
public:
    bool keyboard_modal_editor_active() const;
private:
    // The editors' key gate, the sibling of read_only_key_blocked's allowlist
    // shape and input routing like it (it judges no data): true when
    // key+mods should be dropped while a keyboard-modal editor stands. It
    // admits only the keys the active editor consumes (text_editor::Kind, the
    // five kinds: bare Esc and Enter) — NO HATCH, Ctrl+S
    // consumed like every other chord. ONE CONSEQUENCE, ACCEPTED:
    // Ctrl+Z is not admitted, so typing inside an editor has NO UNDO — the
    // gap these editors have always had.
    bool modal_editor_key_blocked(GuiKey key, GuiInputState mods);

    // -- THE RENDER PLAYER'S INPUT HALF (2026-08-28) ------------------------
    //
    // THE PLAYER'S ONE POINTER RULE IS THE VEIL: while the player stands
    // (the Material chrome's, PlayerSurface.java) every press that reaches
    // the canvas is CONSUMED — the marker lane's flags, the waveform, all of
    // it — and the roster's keys are
    // dead through redesign_button_enabled's first arm (greyed in the KEYS
    // section, their taps dropped at roster_arm_veiled) EXCEPT PLAY RENDERS
    // (architect 2026-10-13, "so the user can quickly toggle it on/off by
    // pressing the same button twice"): it stays live, SITS LIT while the
    // player stands (2026-10-25, redesign_button_selected), and its tap,
    // bare `l`, is the player's close — the picker's Open Project likewise.
    // The controls row's buttons reach their held twin by the system's long
    // click (the OverlayAct door's kHeld, run_overlay_button), the roster's
    // own road over this surface. THE KEY MODALITY is the key
    // router below, which runs in on_key ahead of every ordinary dispatch (the
    // prompt gate above it, a prompt outranking the
    // player). This predicate is what every one of those readers asks; it is
    // the mode bit and nothing else, named so the readers say what they mean.
    // (The editor predicate, keyboard_modal_editor_active, does not include
    // it: the player is an OVERLAY, not a text editor, and the readers that
    // ask about text — the editors' Tab admission — must not see it.
    // The PICKER is the same shape one mode over — picker_active, with its
    // own router and its own veil arm.)
    bool render_player_active() const { return app.render_player.active; }

    // THE PLAYER'S KEY ROUTER — the whole key vocabulary while the mode
    // stands, and it is the opener's chord (architect 2026-10-30: no
    // keyboard stands under the player, and the roster tap its veil admits
    // is the Play Renders key's): bare `l` closes it; every other key is
    // consumed, Shift+L, the key's hold, among them (architect 2026-12-18:
    // no opener's hold under its own page, redesign_button_hold_published,
    // app_state.h). The
    // player's acts are its rows' taps, its controls row's buttons and the
    // car's head unit (on_media_command); ITS WAY OUT ON
    // GLASS IS THE LIT PLAY RENDERS KEY, whose tap is the bare `l` this
    // router closes on, the controls row carrying no Close (architect
    // 2026-11-11: "the button used to enter that mode is also now the close
    // button, and the tooltip will say as much"; the key's hover name is
    // the leave word, overlay_leave_word).
    void route_render_player_key(GuiKey key, GuiInputState mods);

    // THE PLAYER'S OPENER for bare `l`, through the one opener
    // (GuiRenderPlayer::open). It only opens: while the player stands its
    // router takes every key (route_render_player_key, the closer), so the
    // producer never reaches here then. Its caller has already refused the
    // modal states (a prompt, an editor, loading — all above it in on_key);
    // THE `h` VIEW REFUSES bare `l` (architect 2026-12-07: "render player
    // doesn't need to be reachable in history"; history_mode_key_blocked),
    // its key greyed there. A running render refuses at the opener itself
    // (GuiRenderPlayer::open), not here.
    void open_render_player();

    // THE TWO HALVES OF A ROW'S TAP (the RowTap door, input_ui_commands.cpp),
    // FORKED ON THE OWNER and nowhere else: the highlight (under every owner
    // but the project picker, whose lit row is the open project and which a
    // tap never moves, the reason at the definition, input_pointer.cpp) and
    // the open act (the player enters a folder or plays a wav; the project
    // picker reopens the row's project).
    void folder_overlay_highlight_row(int index);
    void folder_overlay_open_row(int index);

    // THE VALUE PAIR (architect 2026-08-29): Ctrl+Shift+J COPIES the focused
    // marker's resolved value to the system clipboard (2026-10-14), Ctrl+J
    // JUMPS to the marker
    // that value came from — the pass's owner or the ref's definition — ON THE
    // OTHER A/B TAB, so a reference and its definition stand one tab switch
    // apart. One composer answers both (resolved_marker_payload, the value and
    // its source index), one gate refuses both — carding, in
    // each chord's own words (payload_eligible_marker) — and the jump's five
    // acts are each somebody
    // else's chokepoint IN A RULED ORDER — `c` ON THE TAB IT LEAVES FIRST
    // (architect 2026-08-29, the A/B audition's own shape: the origin tab is
    // framed on the reference before the act moves on, and `c`'s focused land
    // rests its playhead there), then the tab switch, then the plain click's
    // single-select on the source's own index, then the marker land, then `c`
    // again on the tab that landed — so BOTH tabs end framed, each on its own
    // half of the pair (the order and what each step is for are at the body).
    // Both are
    // read-only-legal, both live in S and T, both refused in the `h` view at
    // its allowlist; the chrome's Jump to Defining Marker key is Ctrl+J at
    // its tap and Ctrl+Shift+J, the copy, at its hold
    // (2026-10-14). Definitions and the whole
    // reasoning are in input_key_dispatch.cpp.
    void copy_focused_marker_value();
    void jump_to_value_source();

    // THE LOAD ROAD (the player's design, 2026-08-28):
    // the Load in place button's act and bare `'`'s inside the player —
    // says "This tab is read-only" on a read-only tab (kTabReadOnlyCard, the
    // lock's own literal and this one of its three readers), says "A folder
    // carries no recipe to load in place" on any highlight that is not a
    // load-capable wav — the sentence NAMES ONLY WHAT IS REACHABLE, a
    // folder row being the whole of that set, the listings carrying no `..`
    // row and no deliverable (the reasoning is at the raise) — and
    // otherwise
    // pauses the transport and raises the LOAD_IN_PLACE_CONFIRM prompt on
    // the highlighted entry (the buttons are the prompt's one road, architect
    // 2026-10-30). The
    // prompt's Load runs confirm_load_in_place's player arm (the shared act
    // load_render_entry_in_place, WHICH SAYS ITS OWN REFUSAL on a card and on
    // stderr, and whose success closes the player); Cancel runs
    // cancel_load_in_place. load_render_entry_in_place has this one caller.
    void render_player_load_in_place();
    // THE `h` VIEW'S OWN LOAD ROAD (architect 2026-08-29): bare `'` there
    // (the view's Load in Place button) raises
    // THE SAME PROMPT on the VIEWED walk member — "Load '<member label>' in
    // place?", Cancel / Load —
    // and the Load runs that walk's own act (the fork is at
    // confirm_load_in_place, the one site of it). Its guards: the mode
    // standing, no prompt or editor, no player and no
    // picker, a source loaded, and a walk that carries a member (the
    // allowlist's own term, restated as a guard).
    void history_load_in_place();
    // (confirm_load_in_place / cancel_load_in_place — the prompt's
    // two answers — are public, beside the hard-end clearers above: GuiPrompt
    // reaches them through its back-pointer.)
    // THE RENDER PLAYER'S DELETE (architect 2026-09-29; in both lists
    // 2026-11-25) — the Delete button (its tap, `all` false, and its
    // hold, `all` true), the act forking on the list the player stands
    // in. In THE FOLDER LIST it parks the highlighted batch folder or every
    // batch folder listed at AppState::RenderPlayer::pending_delete — "Delete
    // '<folder name>'?" / "Delete all N folders?". In A FOLDER'S RENDER LIST
    // it parks the highlighted render at pending_delete_render — "Delete
    // '<entry id>'?" (render_entry_id) — or, held, the listed folder at
    // pending_delete — "Delete '<folder name>'?". In THE ARCHIVE'S LIST
    // (architect 2026-12-08) it parks the lit final render alone at
    // pending_delete_archived — "Delete '<folder>.wav'?", the file's own name
    // — and reads a held press as the plain one (THE HOLD DOES NOTHING
    // THERE, the asymmetry at RenderPlayerHintState::delete_shift_differs),
    // its tap with no row lit carding "No render is selected" and an empty
    // list "There is no render to delete". Either way it pauses a live
    // transport first, the load's own opening step, and raises the
    // RENDER_PLAYER_DELETE_CONFIRM prompt, Cancel / Delete. With nothing to
    // delete — a button published live whose act went dead before its
    // command landed — it cards "There is no folder to delete" / "There is
    // no render to delete" (the button greys on the same question,
    // render_player_delete_all_actionable); its tap WITH NO ROW LIT,
    // the button live for its hold, cards "No folder is selected" / "No
    // render is selected" and does nothing else (architect 2026-11-27; the
    // rule at render_player_delete_actionable's declaration). The prompt's two answers are
    // confirm_render_player_delete / cancel_render_player_delete (public,
    // beside the load's).
    void render_player_delete(bool all);
    // THE PLAY RENDERS KEY'S HOLD (architect 2026-12-18: "on long press,
    // give the same prompt that a long press on delete inside the render
    // player would give. Similar to how the presets icon lets me reset the
    // trim"; every batch render goes, never the archive) — Shift+L
    // (is_delete_batch_renders_key), sent by the key's held tap alone,
    // handle_mode_keys' arm, reached with the player down (the hold is not
    // published under the standing player, whose router consumes the chord:
    // no opener's hold under its own page, redesign_button_hold_published)
    // and past on_key's modal, editor and loading gates. The `h` view's allowlist does not admit it, read where
    // the roster is published (history_mode_disables_button): the key stands
    // greyed in the view, so the held tap never arrives from there.
    // It reads THE ROOT LISTING'S FOLDERS FROM DISK AT THE PRESS
    // (GuiRendersDir::enumerate_batch_folders), parks them at
    // AppState::RenderPlayer::pending_batch_folders_delete, takes the shared
    // modal stop (the project's audio may be playing) and raises the
    // player's own folders' question, word for word — "Delete all N
    // folders?", or "Delete '<folder name>'?" over one (one item is all,
    // RenderPlayerHintState::delete_shift_differs) — Cancel / Delete,
    // BATCH_FOLDERS_DELETE_CONFIRM. WITH NOTHING TO DELETE (a face gone
    // stale) it cards the player's own "There is no folder to delete",
    // refreshes the key's remembered bits and does nothing else. The two
    // answers are confirm_batch_folders_delete /
    // cancel_batch_folders_delete (public, beside the player's).
    void raise_batch_folders_delete();

    bool run_overlay_button(const AppState::ModalDialogButton& b,
                            bool shifted);

    // THE `h` HISTORY MODE's entry points (bodies in
    // input_key_dispatch.cpp, except the pointer one in input_pointer.cpp). The
    // mode itself — what it shows, what opens and closes it, what it refuses and
    // why its frozen diff cannot go stale — is stated ONCE at
    // AppState::HistoryMode (app_state.h); each body states only its own
    // membership.
    //   * handle_history_mode_key owns the mode's whole keyboard vocabulary —
    //     the toggle, the walk, the diff-flag cycle, the absolute
    //     Home/End, `c` and the Left / Right playhead step, and the two
    //     march chords, consumed as nothing (architect 2026-11-24: no march
    //     in the view) — and returns true when it consumed the press. The membership is
    //     re-derived at history_mode_owns_key; its position in on_key IS its
    //     entry-gate list. Its cycle is a member of its own
    //     (cycle_history_diff_flag_focus).
    //   * history_mode_key_blocked is the allowlist, read_only_key_blocked's
    //     shape: true when the chord is not admitted while the mode stands.
    //     It DECIDES THE ROSTER'S GREY in the view (history_mode_disables_
    //     button, input_pointer.cpp), its one reader: on_key keeps no gate on
    //     it, no refused chord being able to arrive. It is a FREE function
    //     beside this class, with
    //     history_mode_owns_key (that vocabulary's shape), for that reader:
    //     both are pure, the KEYS section's writer having no press and no
    //     handler in hand. Declarations above the class, where the two conditional
    //     admissions — and why only those take the session — are stated.
    //   * handle_history_mode_press is the pointer half, and it both refuses and
    //     acts: true when the press was consumed (as one of the mode's own acts
    //     or as a refusal), false for the navigation gestures the mode lets
    //     through untouched. Its own comment carries the admitted list and the
    //     acts. None of them is a double tap. IT ACTS AT THE PRESS for all
    //     three diff-flag
    //     clicks (2026-08-17: the mode has no drag for any of them to
    //     become): the two bodies below are called from this router's
    //     own flag claims, the PLAIN one forking on the Add to selection lamp
    //     (2026-09-17).
    //   * focus_history_diff_flag is the PLAIN focus click's body — the flag
    //     box in the lane, the flag's one pointer surface (the stems are
    //     inert, 2026-08-12). It
    //     clears the mode's multi-selection: a plain click replaces it. It is
    //     the plain claim's body while ADD TO SELECTION IS DARK (2026-09-17).
    //   * select_history_diff_flags_modified is the CTRL click's body (the
    //     barrel; no shift reaches the pointer),
    //     over the MARKER LANE ALONE — the membership
    //     toggle in the view's selection as a set, the focus and the land
    //     the main page's toggle's (architect 2026-11-27) (over
    //     the waveform a modifier names a gesture, not a selection — the
    //     2026-08-06 symmetry ruling — and a plain waveform press resolves
    //     no flag either: the placement press at every column, 2026-08-12).
    //     IT IS ALSO THE PLAIN CLAIM'S BODY WHILE ADD TO SELECTION
    //     STANDS (architect 2026-09-17): the sticky ctrl reaches
    //     this view's flags, a finger's click road onto this
    //     multi-selection (its drag road the ADD SEL sweep, architect
    //     2026-11-27, apply_selection_sweep_to).
    //   * close_history_mode is the ONE exit owner; every closer calls it. The
    //     view owns no navigation state at all, so it touches no viewport, no
    //     zoom and no playhead (the rule is at AppState::HistoryMode). What it
    //     owns is the whole-struct reset behind a surviving generation
    //     counter, the view-local REGION clear, the lane-stash drop and the
    //     LIVE lane's republication, the full-window damage, and the deferred
    //     prefetch kick's flush; `lane_moves` says whether the lane's motion
    //     carries the exit (a standing picture) or the close asks nothing (a
    //     load in place's, whose history roads ask that motion after their
    //     store writes, or a pull's; the partition is at the owner).
    //   THE MODE WRITES NO VIEWPORT ANYWHERE and has no framing route of its
    //     own: the window is the USER'S from before `h` until after it; the
    //     barrel's drag and the pinch zoom there as they zoom on the main
    //     page.
    //   * open_history_mode_fresh is the ONE entry owner, and "fresh" is the
    //     whole of it: a new session, a new commit walk and a now side
    //     captured at this instant — OPENING ON THE
    //     MOST RECENT COMMIT AT EVERY ENTRY (architect 2026-11-10; no viewed
    //     member is remembered across visits). ONE CALLER, bare `h` (the
    //     commit act closes the view, it does not re-enter). IT ALWAYS OPENS,
    //     so it returns nothing: a bootstrap the REMOTE walk refuses lands the
    //     visit on the LOCAL one (the fallback's ruling is at the owner).
    //   * drop_lane_stash_across_history_edge empties the marker lane's
    //     published content — the two pointer stashes and the diff-flag list
    //     their indices name — at every mode edge: the entry, the exit, each
    //     walk step and each WALK-OR-READING SWITCH (four call sites). Its own
    //     comment carries the argument and is the authoritative statement of
    //     the edge set.
    //   * republish_history_lane_now REFILLS it in the same press, at ALL FOUR
    //     edges (entry, step, reading switch, exit — the last one after the
    //     whole-struct reset, where the mode is down and the lane it publishes
    //     is the LIVE one). It is the view switch's own synchronous route, and it
    //     is what makes an edge swap the lane's content atomically instead of
    //     blanking it for a frame (architect 2026-08-07). The drop's comment
    //     carries both arguments. AND IT ASKS THE LANE'S MOTION, `outgoing`
    //     the lane its edge captured at its head (architect 2026-12-04;
    //     render.h's THE COLUMN'S SWITCH), ahead of its kick.
    //   * set_history_delta is the ONE switch owner for WHAT THE LANE SHOWS,
    //     the (walk source, reading) PAIR (2026-08-07): bare `g` STEPS THE
    //     WALK through it (the chrome's WALK LAMP's chord, 2026-08-18)
    //     and bare `u` FLIPS THE READING through it (the chrome's
    //     Cumulative toggle, 2026-08-08). A switch is a MODE EDGE with the `,` / `.` step's own
    //     shape, and the owner is idempotent, which is what makes a step onto
    //     the walk already shown a consumed nothing at its call site. IT
    //     MOVES NEITHER WALK'S POSITION.
    // THE COMMIT ACT'S GUI HALF is the last pair, and the act itself lives in
    // the diff module (commit_history_checkpoint, history_diff.h):
    //   * the PUBLISH CHORD'S ACT forks in front of it (run_publish_chord,
    //     declared above, beside the picker), asking nothing (2026-10-10).
    //   * run_history_commit is that act's commit arm: save, rebuild the bytes,
    //     close a standing view, and hand the captured job to the background
    //     worker. Its body owns the close partition (THE VIEW CLOSES IFF THE
    //     SAVE LANDED, architect 2026-08-07) and the capture list.
    //   * on_history_checkpoint_complete is the worker's completion, back on
    //     the main thread: it clears the in-flight bit and RAISES A CRITICAL
    //     NOTIFICATION CARD for each failing verdict, a normal "Nothing to
    //     commit" for the clean ending and nothing for Committed
    //     (GuiNotifications owns the card).
    //     A card takes nothing from the keyboard, so the completion needs
    //     nothing from the input layer.
    // THE REVERT ACT is the odd one out and deliberately so:
    //   * run_history_revert applies the SELECTED diff flags backwards into the
    //     live store of the active column, closes the view and lands on what
    //     it changed as a Load in Place lands. Its key,
    //     bare `v`, is NOT part of the mode's own
    //     vocabulary — it is admitted by
    //     the allowlist (conditionally, on a subject standing) and dispatched
    //     from on_key's ordinary body BELOW the read-only gate, so a locked tab
    //     refuses it exactly as it refuses `'` — unlike the checkpoint act,
    //     which authors nothing and runs from a locked tab (2026-08-07's band
    //     ruling; the act's chord, Ctrl+Shift+S, is admitted by that same
    //     gate).
    //     Its body owns the
    //     per-class inverse, the always-force rule and the one undo entry.
    bool handle_history_mode_key(GuiKey key, GuiInputState mods);
    // The mode's Tab act, one step over the viewed checkpoint's diff flags in
    // the given direction, treating the camera as the REQUIRED `frame` says
    // (MarkerLandingFrame, app_state.h — the live walk's own type). One
    // caller, handle_history_mode_key's Tab arm, stating
    // MarkerLandingFrame::Land, the landing owner's walk
    // (Viewport::land_subject, LandingKind::Walk), exactly as the live walk
    // does; the view runs no march (architect 2026-11-24). Every walk rule
    // it obeys is stated at that arm.
    void cycle_history_diff_flag_focus(bool forward, MarkerLandingFrame frame);
    void open_history_mode_fresh();
    void drop_lane_stash_across_history_edge();
    void republish_history_lane_now(
        const std::shared_ptr<FlagLaneInk>& outgoing);
    void set_history_delta(GuiHistoryWalkSource source,
                           GuiHistoryCompare    compare);
    bool handle_history_mode_press(const GuiPointerPlace& at,
                                   GuiInputState mods);
    void focus_history_diff_flag(int hit);
    void select_history_diff_flags_modified(int hit);
    void close_history_mode(bool lane_moves);
    // The session is the press's (run_publish_chord's own): the `h` visit's,
    // or the main page's transient bind.
    void run_history_commit(const GuiHistoryDiff& session,
                            const std::string&    title);
    void on_history_checkpoint_complete(GuiHistoryCommitOutcome outcome,
                                        GuiGitHubStatus         github);
    // THE PULL (architect 2026-09-27): the publish chord (SAVE's long press
    // on the main page, the `h` view's Save key) while the GitHub status reads
    // Behind, on the session that press read. The press plans it (plan_history_pull, local
    // and synchronous), asks its Cancel / Pull confirmation only when the pull
    // changes the open piece, and runs it (execute_history_pull) at once
    // otherwise — the one road.
    void run_history_pull_press(const GuiHistoryDiff& session);
    void execute_history_pull(const GuiHistoryPullPlan& plan);
    void on_github_check_complete(GuiGitHubStatus status);
    void run_history_revert();
public:
    // -- THE HISTORY PREFETCH'S THREE PUBLIC EDGES (2026-08-07) -------------
    //
    // START A FRESH SCAN of the loaded source's committed history — the ONE
    // funnel for all four kickers (main.cpp's startup load tail, the
    // checkpoint completion's re-warm, the staleness kick of the `h` entry and
    // of the main page's publish chord, and the pull's re-warm after it wrote
    // the working tree), none of which can fire
    // with a visit standing (the definition carries the proof, so no
    // deferral bit stands for that case).
    void kick_history_prefetch();
    // THE GITHUB CHECK'S ONE DISPATCH (architect 2026-09-27): at every project
    // open (main.cpp's load tail, beside the prefetch kick), every `h` entry
    // that bootstrapped a clone, and the publish chord in either view (SAVE's
    // long press on the main page, the `h` view's Save key) under Offline
    // (run_publish_chord, architect 2026-09-28). The status reads Checking until the
    // worker answers (on_github_check_complete). A worker already busy
    // dispatches nothing: a check in flight answers soon, and a checkpoint's
    // completion writes its own reading.
    void dispatch_github_check();
    // The same question with the staleness test in front of it: kick only when
    // the store describes another source, another projects_repo, or a branch tip
    // that has moved. Public for symmetry with the funnel; its two callers are
    // the mode's entry owner and the main page's publish chord
    // (run_publish_chord's transient bind, architect 2026-11-24).
    void kick_history_prefetch_if_stale();
    // THE ARRIVAL HOOK, from the platform's prefetch ready fd (main.cpp's
    // wiring): drain the worker's queue into the store and, while the view
    // stands, react to what arrived — damage the window so the lane catches
    // up with a walk that just grew.
    void on_history_prefetch_ready();

    // -- THE DROP (architect 2026-12-08; file_drop.h's head owns the road and
    //    its order; the bodies are input_key_dispatch.cpp's THE DROP) -------
    //
    // THE SESSION'S HALF OF A FILE OPENED WITH, OR SENT TO, THE APP: the
    // take-up of the offer that waits in the process's slot, the name (a
    // WAV's) or the project (a score's), the Replace question, the copy and
    // a WAV's close. ONE DROP AT A TIME, its stage
    // the one fact of where it stands (FileDrop::Stage); AN OFFER MADE MEANWHILE
    // WAITS IN THE SLOT, the take-up running only from Idle, so a second
    // offer during the name's editor, the add score list, the question, the
    // copy or the close's
    // question is taken up once this drop has ended — cancelled or a score's
    // completed (by this session) or a WAV's completed (by the next, its
    // first tick past its open).
    //
    //   tick_file_drop: ON EVERY TICK PAST THE OPEN'S RELEASE (main.cpp's
    //     tick, never under the open's hold). With a copy standing: the page's
    //     count from the worker, and at its end the judge (finish_drop_copy).
    //     Idle with an offer waiting: THE TAKE-UP, ON THE FIRST TICK IT CAN —
    //     a piece loaded OR THE SESSION STANDING WITH NO PROJECT (architect
    //     2026-12-09; no_project_at_rest, app_state.h: the take-up is one of
    //     the four things that live there, and a WAV taken up then is an
    //     empty tablet's first project), no modal standing (a question or the progress page,
    //     modal_page_stands; an editor, text_editor_session), and NO
    //     CHECKPOINT PUBLISHING (the drop's close ends the session, whose
    //     teardown would join the commit worker past its completion fd and
    //     lose the verdict the user is owed: open_project_commit's refusal
    //     for the same reason, here a wait). AN OVERLAY PAGE THAT STANDS IS
    //     LEFT FIRST (leave_overlay_for_drop), the history view is no page
    //     and stays, and then: the slot emptied, a stale staging file
    //     removed, a live pointer gesture ended as every asynchronous modal
    //     opener ends it (finalize_active_drags: ending is committing), and
    //     the kind's first step — a WAV's name editor, a score's add score
    //     list. AN OFFER WITH NO DESCRIPTOR (a file that would not open,
    //     architect 2026-12-08, "4, agree"; file_drop.h's head, step 1) is
    //     taken up under the same gates but LEAVES NO PAGE: its whole answer
    //     is ONE FAILURE NOTICE TO BE ACKNOWLEDGED, "The file could not be
    //     opened", standing over whatever window stands, and no drop begins
    //     — nothing on disk, the slot emptied, the stage Idle.
    //   cancel_drop_close: THE CLOSE'S QUESTION ANSWERED CANCEL (GuiPrompt::
    //     activate_response's CLOSE_WINDOW arm, under the DROP target): the
    //     placement unseated with its name, the staging file removed, the
    //     drop ended; the session as it stood.
    //   answer_drop_replace / cancel_drop_replace: THE REPLACE QUESTION'S
    //     TWO ANSWERS (GuiPrompt::activate_response's DROP_REPLACE_CONFIRM
    //     arm), the question already down: Replace starts the copy (a
    //     score's add score list going down under its page); Cancel opens a
    //     WAV's name's editor again holding the name as typed, and leaves a
    //     score's list standing, the row tapped still lit.
    void tick_file_drop();
    // THE BAR OF A COMMANDED RENDER (architect 2026-12-09), ON EVERY TICK
    // (main.cpp's tick, the loop's periodic timer, which runs at every
    // moment): while the progress page stands over a render on the worker
    // (queue_running), its `percent` read off the worker's slot
    // (GuiAsyncRenderer::progress_percent); the MODAL section republishes it
    // where its bytes changed, at most once a percent. Nothing on the copy's
    // page or a parked command's.
    void tick_render_progress();
    void cancel_drop_close();
    void answer_drop_replace();
    void cancel_drop_replace();

private:
    //   add_score_pick: THE ADD SCORE LIST'S OPEN ACT on row `index` (the
    //     RowTap door through folder_overlay_open_row, its one road): the
    //     row's project. ONE THAT HOLDS A SCORE (`<project>/score/pages.txt`
    //     stands, the storage's own answer) ASKS "Replace the score of
    //     '<name>'?" (Cancel / Replace, DROP_REPLACE_CONFIRM) over the list,
    //     which stands under it; any other goes on to the work at once. NO
    //     ROW IS GREYED for holding a score (architect 2026-12-08: "allow the
    //     option to replace").
    //   close_add_score_list: THE ONE CLOSE BODY'S DROP ARM (close_picker
    //     calls it when the list it closes is the add score list): where the
    //     drop still stands at its list, choosing or under the pick's
    //     question — the list's Cancel, Back, a tap outside, or the exit
    //     road's close — THE DROP ENDS, nothing left; a pick that goes on
    //     has moved the drop to its work before the close, and nothing
    //     happens.
    void add_score_pick(int index);
    void close_add_score_list();

    //   leave_overlay_for_drop: THE STANDING OVERLAY PAGE LEFT BY ITS OWN LEAVE
    //     ACT, the act its lit opener's tap runs (is_overlay_opener: the
    //     opener the overlay's way out, closing it whole) — the render player
    //     closed (its play stopped), the score viewer closed, the BPM form
    //     with its mode (close_bpm_form), every other picker content by the
    //     picker's one close (close_picker). Answers whether none stands now.
    //   open_drop_name_editor: THE NAME'S EDITOR, the one-field dialog on the
    //     line editors' buffer (text_editor::Kind::ProjectName), labeled
    //     "Name" (editor_label), THE FIELD EMPTY at the take-up — NOTHING
    //     PREFILLED FROM THE FILE'S NAME (architect 2026-12-08) — or holding
    //     `held`, the name as typed, where the Replace question's Cancel
    //     returns to it; selected whole, as every editor opens. Opened from no
    //     list (AppState::value_page's opener None). The shared modal stop.
    //   commit_drop_name: THE NAME'S COMMIT (the editor's OK and Done). THE
    //     NAME IS AS TYPED: nothing trimmed, no case folded. REFUSED ON THE
    //     FIELD'S OWN ERROR LINE (the editor door's road), "Project name
    //     rejected: <reason>", the trim preset's name's house form: a name the
    //     device config cannot carry (project_name_refusal, device_config.h:
    //     the empty name among them), the staging file's own name
    //     (kDropStagingName), and A NAME THE TABLET'S STORAGE CANNOT CARRY —
    //     asked of the storage itself, no table of characters, where the
    //     name is free: its folder created and removed again, the refusal
    //     one clause of ours, the system's words to stderr. A NAME TAKEN —
    //     the path stands, by the storage's own answer, whatever its shape —
    //     IS NOT REFUSED: the editor goes down and "Replace '<name>'?" rises
    //     (Cancel / Replace). A free name goes on to the copy.
    //   cancel_drop_name: THE NAME'S EDITOR CANCELLED (its Cancel, Back, a tap
    //     outside; and the close road's teardown of a standing editor,
    //     close_modal_editors_no_commit): the editor down, the descriptor
    //     closed, NOTHING LEFT.
    //   open_add_score_list: A SCORE'S FIRST STEP (architect 2026-12-08:
    //     "ask which project does the score go into"): THE ADD SCORE LIST, a
    //     picker content (AppState::FolderOverlay::Owner::AddScore) under a
    //     fresh picker session with the shared modal stop, its rows THE
    //     PROJECTS PAGE'S OWN (build_project_rows: the same listing, the
    //     same order) and THE OPEN PROJECT'S ROW LIT at the open, a tap then
    //     lighting the row tapped (folder_overlay.h's head); the chrome shows it as
    //     the value list's stock single-choice dialog titled "Add Score"
    //     (PickerSettingsSurface.java; folder_overlay.h's head: a list you
    //     only pick from is a dialog).
    //   start_drop_copy: THE COPY'S START, the progress page with it
    //     (AppState::BatchProgress's copy arm: "Copying...", the bytes in
    //     whole MB), the offered bytes copied on the worker (GuiDropCopy)
    //     into the staging file; A SCORE'S two passes (GuiDropCopy::
    //     start_score), the second unpacking into the chosen project.
    //   cancel_drop_copy: THE PAGE'S CANCEL (cancel_batch_progress's copy
    //     arm): the worker told to stop, and THE DROP MARKED CANCELLED
    //     (FileDrop::cancel_asked) wherever the worker takes it — at any
    //     moment the page stands but a score's swap, past its claim
    //     (GuiDropCopy's class comment: the last point of cancel); the page
    //     stands until the worker has ended, a wait of one poll at most, and
    //     the copy's end removes the staging file and closes the descriptor
    //     (finish_drop_copy): nothing left.
    //   finish_drop_copy: THE COPY'S END, on the tick that finds the worker
    //     done: the worker joined, the descriptor closed, the page down. A
    //     DROP WHOSE CANCEL WAS TAKEN ENDS AS CANCELLED WHATEVER THE WORKER
    //     ANSWERED, so it never places a WAV, seats a score or tells a
    //     failure the user cancelled out of.
    //     Cancelled: the staging file removed, the drop ended. Failed (a
    //     read or a write refused, the storage full): ONE FAILURE NOTICE TO
    //     BE ACKNOWLEDGED, "The file could not be copied", the system's words
    //     on stderr, the staging file removed. Copied: THE STAGED FILE IS
    //     JUDGED AS THE LOAD WOULD JUDGE A NEW PROJECT'S SOURCE
    //     (offered_source_dry_run, file_loader.h), a refusal the same
    //     failure notice in the dry run's own sentence (which names no file:
    //     the staged one is no project's), the staging file removed; a file
    //     that passes reaches the close. A SCORE'S END, the staging file
    //     removed on every one (its entries are what the project keeps):
    //     Cancelled ends the drop; a refusal of the strict read, an entry's
    //     wrong CRC-32 and the IO class are EACH ONE FAILURE NOTICE TO BE
    //     ACKNOWLEDGED — "Not a score zip", "The score zip is damaged", "The
    //     score could not be added" — the reader's or the system's words on
    //     stderr; ScoreAdded seats the score (seat_added_score) and ends with
    //     ONE TIMED NOTICE, "Score added to '<name>'". THE FAILED END RE-READS
    //     TOO, through the same body ahead of its notice (2026-12-09, the
    //     score's Delete's rule: the live state follows the disk, never a
    //     guess): a failure inside the swap may have replaced files already,
    //     and the open project's score is then what the disk holds — the
    //     read's own refusal and its stderr line where the table no longer
    //     loads, the Score key grey. The refusal and the damaged zip end
    //     before the swap and re-read nothing. THE SESSION NEVER ENDS
    //     ON THIS ROAD.
    //   seat_added_score: THE CHOSEN PROJECT'S SCORE IS ITS OWN FOLDER
    //     (architect 2026-12-08, the planner's design: a score dropped into a
    //     project is that project's score; 2026-12-09, no key names a score
    //     folder, score_folder_of), so the swap into it is the whole seat and
    //     nothing of a path is set or written; the range and the two
    //     positions stay as they stand (the viewer clamps at use). Its two
    //     callers: the ScoreAdded end and the Failed end of a score's drop
    //     (finish_drop_copy). THE OPEN
    //     PROJECT: its score's table read again with the soundtrack
    //     restarted (read_score_table, file_loader.h), so the Score key's
    //     face and the viewer's next open are the new score's with no
    //     reopen. ANOTHER PROJECT: nothing more — its `score/viewer.txt` is
    //     not touched, and nothing of the open piece reads its folder.
    //   close_for_drop: THE DROP'S CLOSE, BY THE ONE CLOSE ROAD: the name
    //     seated for the loop with its placement (AppState::reopen_project,
    //     and reopen_drop_file: THE FILE'S NAME IN ITS FOLDER, the offered
    //     file's own or the project's, decided here by the rule's one owner,
    //     dropped_source_file_name, file_drop.h; architect 2026-12-09) and
    //     request_close with the DROP target
    //     (prompt.h), the question asked where the open piece holds unsaved
    //     work and is not the piece replaced, and nothing asked — nothing
    //     saved — where the piece replaced is the one open.
    //   end_file_drop: the drop back to Idle, its descriptor closed.
    bool leave_overlay_for_drop();
    void open_drop_name_editor(const std::string& held);
    void commit_drop_name();
    void cancel_drop_name();
    void open_add_score_list();
    void start_drop_copy();
    void cancel_drop_copy();
    void finish_drop_copy();
    void seat_added_score();
    void close_for_drop();
    void end_file_drop();

    // THE DROP'S STATE (the block's head), this session's: the stage, the
    // offer's kind and its descriptor (owned: closed at the drop's end and
    // at the session's), the offered file's own name as the offer carried it
    // (GuiFileOffer::name; a WAV's placement reads it at the close and
    // nothing shows it: the Name dialog's field opens empty), the name as
    // typed or picked (the question's
    // subject, a WAV's Cancel's held text and its project's name, a
    // score's project), whether that name is
    // the open piece's (the close's question_asked), and the offered file's
    // size where the descriptor gives one. DECLARED BEFORE THE COPY'S WORKER
    // so the worker is destroyed — cancelled and joined — before the
    // descriptor it reads is closed.
    struct FileDrop {
        enum class Stage {
            Idle,      // no drop: an offer waiting is taken up
            Naming,    // a WAV's name's editor stands
            Choosing,  // a score's add score list stands
            Asking,    // the Replace question stands
            Copying,   // the work runs under the progress page
            Closing,   // a WAV's close asked; its question may stand
        };
        Stage            stage          = Stage::Idle;
        GuiFileOfferKind kind           = GuiFileOfferKind::Wav;
        GuiOfferFd       fd;
        std::string      offered_name;
        std::string      name;
        bool             replacing_open = false;
        int64_t          size_bytes     = -1;
        // The progress page's Cancel taken by the worker (cancel_drop_copy):
        // the copy's end is then a cancel (finish_drop_copy).
        bool             cancel_asked   = false;
    };
    FileDrop    drop_;
    GuiDropCopy drop_copy_;
};
