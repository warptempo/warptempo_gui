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
#include "phaseresetmarkers_ops.h"
#include "marker_drag.h"
#include "value_drag.h"
#include "undo.h"
#include "value_format.h"
#include "viewport.h"
#include "warp_frame_map.h"
#include "warpmarkers.h"
#include "warpmarkers_ops.h"
#include "gui_input.h"
#include "platform.h"

#include <atomic>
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

// Keyboard input handler. Owns the on_key callback body; lifetime is the
// same scope as the other operation structs.
//
// Also provides on_button_press / on_button_release and on_motion as public
// methods.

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
// switch (bare 1 / 2, the top icon row's Source / Target pair, every caller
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
// The four view selectors, the top icon row's view pairs and its tab pair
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
// selection. IT ENDS THE A/B AUDITION: this is one of the two playhead
// movement owners, the other being Viewport::move_playhead_to, and the end is
// no caller's to spell — the rule and its exemptions live at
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
// re-express of a surviving focus (a translation) and the coincidence
// auto-select's provable no-op. Both are argued at the definition
// (input_pointer.cpp); a third caller needs an argument of its own, and the
// answer is never a flag on the land.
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

// COINCIDENCE AUTO-SELECT — the entry counterpart of the never-park rule
// (architect 2026-07-29): the selection is never stashed, so an ENTRY re-acquires
// it from the playhead instead of from memory. Scans the ACTIVE column's store in
// order and SINGLE-SELECTS the first marker whose land value is EXACTLY the
// resting playhead. Definition in input_pointer.cpp, beside the land whose
// formula it reuses; that comment states the rule, the exactness, and the
// first-in-store tie-break. FOUR CALL SITES,
// each stating only its own class and pointing there: the source load's tail
// (file_loader.cpp), the column entry (select_active_markers_view) and the
// tab switch's entry (switch_active_tab_view_to), both in active_views.cpp, and
// THE LOAD-IN-PLACE FAMILY'S ONE SHARED TAIL (apply_recipe_in_place,
// input_key_dispatch.cpp), which all three acts reach — the `'` render-entry
// load (load_render_entry_in_place), the `h` view's commit
// load (load_history_commit_in_place) and that view's LOCAL-tab load
// (load_history_local_entry_in_place) — because a load-in-place
// replaces the store under a resting playhead, which is an ENTRY into a new set
// of markers exactly as a load is. No match leaves the selection exactly as the caller
// left it — every caller clears first, so that means empty.
void auto_select_marker_at_playhead(AppState& app, const GuiAudio& audio,
                                    Selection& selection, Viewport& viewport);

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
// land_and_frame_active_markers below (on a false verdict from the landing
// owner Viewport::land_subject, whose fit test guarantees that arm only ever
// zooms out). Definition in input_handler.cpp.
void frame_span_into_view(AppState& app, const GuiAudio& audio,
                          Viewport& viewport, int64_t lo, int64_t hi,
                          bool margin);

// LAND ON AND FRAME A SET OF THE ACTIVE COLUMN'S MARKERS — the group visual
// language's one body, the group undo / redo restore's and the phase-reset
// pastes' alike (architect 2026-11-17: "Paste phase reset state should
// zoom to show affected markers if they don't fit on screen. Make sure paste
// phase reset also does this"): the hold posture dropped (a group framing is
// not a hold), the
// playhead landed on the set's earliest member (land_playhead_on_marker), and
// the set's [earliest, latest] ACTIVE-DOMAIN extent, each member through the
// land's own formula, brought on screen by the landing owner's Restore
// (Viewport::land_subject: wholly on screen moves nothing, an off-screen range
// that fits is centered at the current zoom), and, when the range plus the
// edge margin cannot fit, by the span framer's margin arm above, which only
// ever zooms out. A one-member set is its marker's cursor, which always fits:
// on screen nothing moves, off screen it is centered, the zoom untouched. An
// empty set does nothing at all. `indices` name rows of the ACTIVE column's
// store (active_marker_count / active_marker_time_frame), so the caller has
// settled the column first. ITS CALLERS: the undo / redo
// restore's group arm (restore_history_entry, undo.cpp, over the restored
// selection) and the phase-reset pastes' landing
// (PhaseResetPropagate::land_paste_in_phase_reset_view, over the resets the
// paste changed, after its column switch and selection). Definition in
// input_handler.cpp.
void land_and_frame_active_markers(AppState& app, const GuiAudio& audio,
                                   Viewport& viewport,
                                   const std::set<int>& indices);

// THE `h` HISTORY MODE'S PURE KEY PREDICATES (bodies in
// input_key_dispatch.cpp, beside the mode's other keyboard work; the mode itself
// is stated at AppState::HistoryMode). They are free rather than members because
// each has a SECOND reader that holds no press and no handler: the redesign
// roster's mode-scoped disabled-face partition (history_mode_disables_button,
// input_pointer.cpp) asks them about a table of
// chords.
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
//     is why a face derivation has to ask this first.
//   * history_mode_key_blocked — the allowlist, read_only_key_blocked's
//     shape: true when the chord is not admitted while the mode stands, its
//     one reader the faces' grey (architect 2026-10-30: no refused chord can
//     arrive, so on_key keeps no gate on it). Its admitted membership is
//     enumerated at the definition.
//   * history_mode_key_blocked_in_every_state — the same allowlist asked
//     about EVERY session at once (architect 2026-10-07): true only for a
//     chord the view refuses whatever its state, the two conditional
//     admissions answering for their shapes alone. Its one reader is the
//     roster's hide (history_mode_hides_button, input_pointer.cpp); the
//     definition says why it is one body with the gate's.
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
// keeps the key and the face one decision — FOR THE REVERT ACT TOO
// (2026-08-30, the truthful-buttons ruling): the same admission greys the
// button (the record is at the companions' arm in app_state.h).
// It takes the whole AppState for the revert admission's lock.
bool history_mode_owns_key(GuiKey key, GuiInputState mods);
bool history_mode_key_blocked(GuiKey key, GuiInputState mods,
                              const AppState& app);
bool history_mode_key_blocked_in_every_state(GuiKey key, GuiInputState mods);

// Source-view read-only allowlist. Returns true if key+mods is NOT on the
// allowlist of navigation / playback / zoom / view-switch / close-prompt /
// band / save / render keys honored in a read-only source tab — i.e. should
// be dropped.
// READ-ONLY PROTECTS THE AUTHORED MUSICAL CONTENT — the two marker stores
// and the engine settings — AND NOTHING ELSE (architect 2026-08-07); the
// definition carries the ruling, and it is the model's ONE authoritative home.
// Authoring-mutation chords (Delete, undo/redo, the propagate's two pastes,
// `i`, `'`) are blocked here at the gate, while Ctrl+S, the two Ctrl+Alt+R
// renders, Reset Trim (Shift+T) and the propagate's copy (bare P, architect
// 2026-11-17) are ADMITTED — a save writes the state the tab already
// holds, a render reads it, trim is band and a copy fills the clipboard
// alone — and so is `;`, the settings page (2026-10-28) and the editor
// its rows open: the lock governs the keys, not the editor (architect
// 2026-09-04), its engine-key commits refusing inside it.
// One entry is
// STATE-DEPENDENT: the horizontal arrows are admitted as navigation
// only while playhead_in_marker_lane is false, since in the marker lane the
// same press authors — the lane decides (the horizontal pair binds bare
// only, so no modifier enters the decision).
// A free function over the AppState (it reads nothing else), so a face can
// ask it (authoring_lock_drops_chord's readers).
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

// THE TRIM SETTER-DESELECT RULE (architect 2026-07-29, "agree" 2026-07-30):
// EVERY TRIM SETTER CLEARS THE SELECTION as it commits — the trim-bar click is
// the sibling of the plain waveform click's deselect-all: clicking trim means
// ready to move on. NO SYNC binds the trim to another state (architect
// 2026-07-30): there is one state, the trim, which the sweep writes directly
// and nothing is published into anything (the contract is at RegionDragState,
// app_state.h).
//
// THE SETTER CLASS IS DEFINED BY WHAT A ROUTE DOES: a route is a SETTER iff a
// USER COMMAND runs it and, past that route's own refusals, it WRITES A BOUND of
// the LIVE tab's trim window. The membership is the `selection.clear_selection()`
// call sites beside the live-tab trim-bound writers (app.trim.*) — SIX call
// sites, FIVE in input_trim.cpp and ONE in input_key_dispatch.cpp:
//   * THE SWEEP (write_trim_from_sweep), which deselects at its first accepted
//     write, idempotently across the gesture's later events — the drag arms'
//     own arrangement below;
//   * the barrel's BOUND-SET click on the trim bar, the nearest end cap
//     moved to the click (architect 2026-11-10) — ONE
//     function (set_trim_bound_at_click) and so one deselect, past its
//     refusals (a degenerate geometry, a click on its own cap, the partner
//     wall), and run AT THE LIFT (2026-08-15, this deselect with the act);
//   * the trim endcap/bridge DRAG — update_trim_drag's two motion arms and
//     commit_trim_drag — which also carries the drag's PLAYBACK STOP (2026-07-30;
//     the keyboard stop rule is at stop_playback_if_playing's declaration,
//     playback_lifecycle.h);
//   * the trim presets list's apply (trim_presets_apply,
//     input_key_dispatch.cpp), both bounds at once, a pair the tab already
//     holds writing nothing and deselecting nothing.
// Each deselects PAST ITS OWN REFUSALS (the refusal-gating rule these routes
// already hold their playback stop under):
// degenerate geometry, a bound-set click on its own cap or at its partner
// wall, and a drag event that moved no bound all write no bound and so
// deselect nothing. Read-only refuses none of them (trim is band,
// 2026-08-07).
// THE NON-SETTER IS EXACTLY ONE ROUTE: Shift+T, PRESETS' hold, the dedicated trim MAXIMIZER,
// which widens the window to the whole song rather than claiming one, so there is
// no window for a deselect to hand the user (the architect's 2026-07-29
// exemption). Everything else
// that touches a trim bound is not a command in this sense: auto_clear_crossed_trim
// is a shared commit tail every setter already runs inside its own body, and the
// ENTRY / RESTORE routes (file load, the tab switch's band pull, the settings-file
// tab-band pull) install a trim wholesale. A load in place installs no trim at
// all, trim having no undo and the act writing only what its undo entry
// restores.
// A PLAIN TRIM-BAR CLICK IS NO TRIM ROUTE AT ALL (architect 2026-07-30):
// a click that never becomes a drag is a consumed nothing,
// stopping no audition and destroying no selection.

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
    GuiFlagEditor&           flag_editor;
    GuiRendersDir&           renders_dir;
    GuiActiveViews&          active_views;
    // THE A/B AUDITION (2026-08-26). ONE reader here: on_key's Shift+Space
    // arm, which calls its start; the advance is the tick's (main.cpp).
    GuiAbAudition&           ab_audition;
    // THE RENDER PLAYER (2026-08-28). Its readers here: the two KEY openers'
    // arms (bare `l` in handle_mode_keys, bare `'` in on_key — one top icon
    // row BUTTON behind them, Play renders), the player's
    // own key router (route_render_player_key), the overlay's and the
    // scrub's press routers, and the load road; the tick is main.cpp's.
    GuiRenderPlayer&         render_player;
    // THE SCORE VIEWER (2026-10-26, score_viewer.h): wired in main.cpp after
    // both are constructed (the prompt's back-pointer shape, so the long
    // constructor stays as it is); never null while the GUI runs. Its
    // readers: the SCORE key's dispatch arm, the viewer's own key router
    // (route_score_viewer_key), the modal row's dispatch, the page scrub's
    // pointer half and the prompt's two answers through the forwarders below.
    GuiScoreViewer*          score_viewer = nullptr;
    // THE NOTIFICATION CARDS (2026-08-29). Its readers here: every producer
    // that answers a user's act with a sentence (the load-in-place refusals,
    // the picker's, the checkpoint verdicts, the propagate
    // pastes' stops, the revert's wall) calls notify; the card's lift calls
    // dismiss or dismiss_all, and its press arm press_hold_edge at both of
    // the hold's ends; the motion handler and the pointer-left hook drive the
    // hover; the tick is main.cpp's.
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
    // (apply_gui_scale and the device keys' apply_*); the friendship lets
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
    // ruling at platform_android.cpp's key arm): THE ON-SCREEN KEYBOARD,
    // whose presses and held repeats the platform delivers (main.cpp's
    // set_on_key hook, synthesize_key) and which stands only under an editor,
    // and THE ROSTER, whose chords the pointer synthesizes through this same
    // body so every gate applies to them identically — the chrome lift and
    // the hold-repeat tick (input_pointer.cpp), a chord reachable iff a
    // roster row spells its key and its admissions grant the modifier (the
    // long press Shift alone; the S Pen's barrel is no modifier on any key
    // (2026-11-08), the on-screen keyboard's included — a keyboard key's
    // one ctrl is Copy's and Paste's own). Its boundaries each
    // live at their own homes: the editors' modality
    // (route_modal_editor_key), strict modifier validation (stated in full
    // below) and the held
    // arrow BUTTONS' repeat burst (AppState::ChromePress). NO KEY ACTS AT ITS
    // RELEASE.
    //
    // THE TIMING DOCTRINE, WHOLE — three clauses, and every control classifies
    // ONCE and keeps ONE timing everywhere it is operated:
    //   * ICONS ARE UP (the kdenlive button rule): chrome acts at the lift
    //     whoever operates it — the pen or the finger.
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
    //     navigation surface's click, the placement lanes, the trim bar's
    //     bound sets — PendingClickAct, the one deferred click). Deferring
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
    // (AppState::ChromePress), and a continuous viewport gesture reading ctrl
    // live is outside its scope, not an exception to it.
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
    // the lamps (Follow, Magnification, Tooltips), the level case's
    // presses, zoom, pan and the
    // camera keys end it like everything else (the level case reopens no
    // stream). A press in the sub-tick window between a play's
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
    //     synthesized chords (the chrome lift, the hold-repeat burst) pass
    //     here too and find the act already ended by their pointer press.
    //   * on_button_press, above every claim (the cards', the on-screen
    //     keyboard's, the veils', the button rows') — every button, every place on
    //     the window, EXCEPT A LEFT PRESS THAT LANDS ON THE PLAY KEY (its box,
    //     and not under a card): its
    //     lift dispatches bare Space or, shifted or held, Shift+Space through
    //     on_key, the two excepted chords, so the press leaves the act to the
    //     stop side its lift takes; a left press there that arms nothing (a
    //     refused modifier) or lifts off the key ends nothing, the unbound
    //     chord's own answer. A touch
    //     resolved to the pointer — off the pan zone on contact, a tap on the
    //     waveform at its lift — arrives here as the platform's button press.
    //   * THE TWO TOUCH ROADS THAT DELIVER NO PRESS (input_core.cpp): a finger
    //     or the pen down on the waveform (the pan zone) opens a window that
    //     resolves to the phone-model PAN or the PINCH (apply_touch_nav_update,
    //     at its head — every frame asks, the first one ends the act) or to
    //     the ARMED TRIM SWEEP (begin_touch_region, at its head). The caret drag's
    //     begin needs no call: it runs only under an editor, a modal no act
    //     stands under.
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
    void on_button_press(const GuiPointerPlace& at, GuiInputState mods);
    void on_button_release(const GuiPointerPlace& at, GuiInputState mods);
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
    //     gesture responds TO. Such a frame does SEAT, which is what makes the
    //     stem appear the instant the pinch registers and the grabbed point the
    //     pivot even when the fingers slid before the gap ever changed.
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
    // travelled onto chrome, a card or the keys navigates the waveform; the
    // list is at the body's gate (input_pointer.cpp). No tooltip hide rides a
    // frame — this is a refusal, not a press act — but the
    // DOUBLE-CLICK CANDIDATE IS CLEARED on every applied frame (a
    // navigation that moves content between two clicks must not let the second
    // consume as a double-click).
    //
    // Navigation-class whole: no playhead, no selection, no region, allowed in
    // read-only, and a frame that moves the camera puts out the hold and
    // suspends a following play's scroll through the chokepoint's clamp
    // (AppState::camera_hold, follow_suspended). Implemented beside the strip drag in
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
    // THE BODY IS THE
    // CARVE-OUT'S ONE INVENTORY: the notification cards, the on-screen
    // keyboard's surface (standing over the window's last rows, the canvas's
    // foot among them, architect 2026-11-20), the folder overlay's band and
    // the score viewer's panel.
    // (The OPEN MARKER-LANE EDITOR'S BOX paints in the marker lane, so it is
    // off the zone by the owner and the platform's editor-field query
    // (below) routes a drag there to the caret drag.) SURFACE GEOMETRY ONLY: every
    // refusal (modal, prompt, loading/empty audio, live
    // pointer gesture) deliberately stays downstream — at
    // apply_touch_nav_update's per-frame state refusal, so a refused pan
    // FREEZES exactly as a refused two-finger frame does rather than falling
    // back to a pointer drag, and in begin_touch_region's gate list for the
    // armed sweep. Asked ONCE at the first finger's down, and IT IS THE GESTURE'S
    // ONE SURFACE ANSWER (architect 2026-10-16): a pan or pinch the zone
    // admitted navigates wherever its point travels until the lift, and
    // one it refused never navigates; the answer also decides whether the
    // platform opens a WINDOW at all (on the zone, with no deadline; off it, and
    // outside an editor's field, the down is the pointer on contact,
    // 2026-09-25) — the platform state block owns those edges. Wired at main.cpp's set_touch_nav_hooks call.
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
    // again in there, TRIM not). The two
    // lamps are a radio pair, so the begin picks the one lit former. A state
    // answer, not geometry; the refusals stay begin_touch_region's. Wired at
    // main.cpp's set_touch_nav_hooks call.
    bool touch_sweep_armed() const;
    // THE TRIM ARM LAMP'S ONE WRITER (AppState::trim_armed): bare `w`'s arm
    // (the TRIM key's lift reaches it by synthesizing that press), the
    // sweep's commit (commit_region_sweep puts it out), ADD SEL's lit edge
    // (bare `k`'s arm puts it out — THE RADIO, architect 2026-11-10), every
    // other trim write (commit_trim_mutation and the reset's
    // write, handle_trim_clear_both, put it out — architect 2026-11-17) and
    // darken_sweep_lamps (the `h` view's entry) are its
    // callers; the dark seat at every project open is the fresh
    // AppState's. ITS LIT EDGE PUTS ADD SEL OUT (the radio's other half,
    // toggle_follow's shape), damaging that lamp's bottom icon row face as
    // bare `k` does. Per-project, history-less. EVERY ACTUAL EDGE DAMAGES
    // TRIM'S OWN FACE (its painted extent, invalidate_roster_press_face;
    // 2026-11-10), so each caller's lamp moves in the frame it
    // was asked for, not at the next timer tick's comparator.
    void set_trim_armed(bool desired);
    // THE `h` VIEW'S ENTRY PUTS OUT THE TWO SWEEP LAMPS (architect
    // 2026-11-25: "history should not toggle off follow/restrict"): TRIM and
    // ADD SEL, each lit one darkened through its own off road — TRIM through
    // set_trim_armed, ADD SEL by its bit as bare `k`'s dark edge writes it —
    // and EACH FACE THAT WENT DARK DAMAGED HERE in the frame asked (TRIM's by
    // its setter, ADD SEL's bottom icon row strip as bare `k` damages it); a
    // dark lamp is left alone and damages nothing. The view arrives with no
    // sweep armed: it cannot edit the trim, and its ADD SEL, lit again there
    // by bare `k` alone, is the diff items' click and sweep (architect
    // 2026-11-27, touch_sweep_armed below). ONE CALLER, the
    // entry (open_history_mode_fresh). FOLLOW AND RESTRICT ARE NOT TOUCHED:
    // a lit one stays lit through the view and does nothing there (their
    // chords off the view's allowlist, their keys hidden,
    // history_mode_hides_button; the view has no playback), and acts again
    // on leaving, its bit never moved. A ZOOM PUTS
    // OUT NO LAMP (architect 2026-11-25: "keep all of the lit during zoom,
    // incl trim and add sel"): TRIM and ADD SEL put themselves out by their
    // own roads (the sweep's commit, the radio, the trim writes, the acts that
    // spend the selection), FOLLOW and RESTRICT each other by the radio's lit
    // edge.
    void darken_sweep_lamps();
    // THE STICKY LAMPS' SEAT AT EVERY OPEN (architect 2026-11-24: the lamps
    // "constant when opening a project or opening the program"; the device
    // key `lit_lamps`, device_config.h's head): run_project (main.cpp) hands
    // the fresh AppState the stored lit set here — at every project's open,
    // and so at the launch, the first open — once the clusters are wired and
    // before the loop's first tick, so ahead of the first frame that shows
    // the piece (the open's held frame shows every lamp dark,
    // redesign_button_selected's no-piece term, and the face comparator
    // lights the keys once the piece is there). EACH BIT THROUGH ITS OWN
    // OWNER, no second writer beside it: FOLLOW through
    // GuiPlaybackLifecycle::toggle_follow's lit edge and RESTRICT through
    // toggle_restrict's — at rest, nothing playing at an open, so the lit
    // edge writes its bit, the radio partner's and the suspension alone, and
    // the first play launches as under a pressed lamp — TIPS through
    // set_show_tooltips, and RELEASE (architect 2026-11-26) SEATED, NOT
    // TOGGLED: GuiPlayback::release_device itself, which asks for the
    // released state and is a no-op where the engine already stands
    // released. NO STOP BODY RUNS THERE: the seat comes before the loop's
    // first tick and the load's GuiPlayback::init, so nothing plays and no
    // device stands — release_device closes nothing and sets the device's
    // fact, and init comes up released with no stream opened until the
    // first of the release's three ends. (The key's act,
    // GuiPlaybackLifecycle::toggle_device_release, is the press's alone.)
    // The grammar never stores FOLLOW beside RESTRICT
    // (parse_lit_lamps), so at most one toggle runs. MAGNIFY IS SEATED WHEN
    // ITS CURVE IS READY: its bit may not stand lit before the source's gain
    // curve exists (waveform_magnified's declaration, warp_frame_map_view.h:
    // the plate job reads GuiAudio::gain_curve under the bit alone, the read
    // asserting the curve ready), and the curve is derived on its own thread
    // after the load, so the seat sets AppState::magnification_seat_pending
    // to the stored word instead and settle_pending_magnification below
    // lights the lamp on the first tick the curve is ready.
    void seat_lit_lamps(const DeviceLitLamps& lamps);
    // THE RELEASE LAMP'S SETTLE, ITS FACE'S ONE WRITER (architect
    // 2026-11-26): called on every tick at its head, ahead of the early
    // returns and right before the sticky lamps' comparator (main.cpp's
    // refresh_lit_lamps). It copies the device's fact
    // (GuiPlayback::device_released) into AppState::device_released and, on
    // an edge, DAMAGES THE KEY'S OWN FACE (invalidate_roster_press_face, the
    // TRIM lamp's road), so the lamp follows every road that moves the fact
    // — the key's own press, the app's return, a play's reopen anywhere —
    // in the frame after it. Otherwise one compare. THE KEY'S OWN ARM AND
    // THE RETURN'S HOOK (handle_plain_bare_keys' GuiKeys::Release case,
    // main.cpp's activation hook) call it too, right after their act, so
    // their edge is settled in the act's own pass, ahead of its paint.
    void settle_device_release_lamp();
    // MAGNIFY'S DEFERRED SEAT, ITS ONE BODY (architect 2026-11-24): called on
    // every tick at its head, ahead of the early returns and right before the
    // sticky lamps' comparator (main.cpp's refresh_lit_lamps). With
    // AppState::magnification_seat_pending standing and the curve ready
    // (waveform_magnification_toggle_actionable) it drops the bit and lights
    // the lamp through its one setter, set_show_waveform_magnification(true),
    // which kicks the plate's synchronous rebuild and so owes the picture's
    // damage itself; the key's face rides the face comparator. Otherwise one
    // compare. NO PRESS CAN COME FIRST: while the seat is owed the MAGNIFY
    // key is greyed and the backtick's arm refuses, whether or not the curve
    // is ready yet (waveform_magnification_key_actionable: the readiness AND
    // no seat owed; redesign_button_enabled), so a curve published between
    // this head and a paint cannot show a live dark key; a press acts on the
    // face as painted, which the face comparator ungreys only in a tick
    // whose head ran this seat — so the key's first enabled face is the
    // seated, lit one and the user's first possible press lands on it. This
    // seat itself asks the readiness alone
    // (waveform_magnification_toggle_actionable). UNDER ANY STANDING STATE:
    // the setter is a display posture's write and a kick, both safe under
    // every overlay, modal and
    // the `h` view (the owed rebuild is paid by the pre-paint hook on every
    // frame, main.cpp); the admission rules there are the press's, not the
    // bit's, so nothing holds the seat back.
    void settle_pending_magnification();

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
    // contact's DOWN point — deselect-all, then the drag arm
    // (arm_region_drag_at) on a waveform column, a gutter down point arming
    // nothing; NO PLAYHEAD SEAT and NO PLAYBACK STOP of its own (the trim
    // write's first accepted change stops a live play, write_trim_from_sweep)
    // — EVERY REGION FORMER DROPS THE SELECTION ITS SURFACE OWNS, the family
    // rule at RegionDragState (app_state.h). THE `h` VIEW HAS NO TRIM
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
    // bypasses (the dead begin_touch_trim_move's own list):
    // prompt, the editors via keyboard_modal_editor_active (every editor a
    // modal, the press path's veil and the touch
    // navigation's refusal reading the same predicate), loading/empty
    // audio, a live pointer gesture. A refused begin arms nothing and the
    // update/end bodies no-op on the drag's own !active guard, so the
    // refused stream is dead rather than a fallback pan, the lamp lit.
    //
    // update_touch_region(x, y): the drag's one motion path — the shared
    // Chebyshev gate from the down point, then the trim written from the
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

    // THE EDITOR-FIELD QUERY (2026-09-05) — the pan-zone query's third
    // sibling, asked at the same down: does this point lie in the ACTIVE
    // EDITOR'S FIELD (GuiTouchEditorField, gui_input.h, is the answer's
    // contract)? It reads the ONE field rect the press claim reads
    // (ActiveEditorText::field — the marker lane's published box, or the
    // dialog editor's entry, modal_dialog.field), so the platform learns
    // nothing about text and keeps no
    // memory of taps. Wired at main.cpp's set_touch_nav_hooks call.
    // Non-const because the active editor's resolution is (it yields the
    // editor's own state pointer).
    GuiTouchEditorField touch_point_in_editor_field(const GuiPointerPlace& at);

    // THE TOUCH CARET DRAG (architect 2026-09-05, on the tablet: "make the
    // tiny text box not feel broken" — a finger dragged inside the open
    // editor moves the caret, the phone's own text vocabulary; the THIRD
    // ruled touch divergence, taking the region trio's shape). THE FIELD'S
    // VOCABULARY IS A TAP AND A DRAG, AND NOTHING ELSE (architect
    // 2026-11-08): a TAP seats the caret, collapsing a selection, a plain DRAG
    // moves it, collapsing too, a HOLD MEANS NOTHING (a rest then a drag
    // moves the caret, a rest then a lift is still a tap — no touch window
    // has a deadline), the pen and the finger alike — no selection handles,
    // no magnifier, no toolbar, no sweep. THE SELECTION COMES FROM THE KEYS
    // ALONE: the on-screen keyboard's latched Shift with LEFT / RIGHT
    // (text_editor::handle_key's caret arm). These three are the GUI's
    // answer to the
    // platform's caret trio. They arm no drag record, keep no state of their
    // own and nothing joins any_pointer_gesture_active: each acts on the
    // editor active now, which IS the editor the stream began on (architect
    // 2026-10-30: no road commits or opens an editor while the finger is
    // down — the touch window has one owner and the on-screen keyboard needs
    // a touch of its own), and with no editor active each is a no-op.
    //
    // begin_touch_caret_drag(x, y): the down point — clear any double-click
    // seed (a caret drag is motion, and motion breaks a candidate, the
    // rule the nav frames apply), drop any selection, seat
    // the caret under x through THE ONE POINTER SEAT (set_editor_caret_from_x,
    // a press: the blink left as GtkEntry's, its count restarted) and damage
    // the editor's surface.
    // update_touch_caret_drag(x, y): the same seat per delivered frame,
    // nothing selecting — the I-beam follows the finger.
    // end_touch_caret_drag(): THE DRAIN RULE — the caret stays where it was
    // last seated, nothing selects, nothing commits, the
    // editor stays open and Enter remains its one commit route; the blink is
    // left as it runs (GtkEntry's release touches none), and the body damages
    // the field. Fired on the finger's lift and on the hard
    // ends alike (the platform's end split delivers or drops the staged
    // final frame ahead of it, its record).
    void begin_touch_caret_drag(const GuiPointerPlace& at);
    void update_touch_caret_drag(const GuiPointerPlace& at);
    void end_touch_caret_drag();


    // THE ROSTER'S POINTER WALK, one entry serving the WHOLE roster — the top
    // icon row's thirty-four and the bottom icon row's twenty-two
    // (the painter's tables in paint_handler.cpp own each membership; the
    // counts are theirs):
    //   THE TOP ICON ROW, 23 + 4 + 1 + 6 = 34 — the left walk's twenty-three
    //   (kIconRowButtons: Open Project and Save; Undo, Redo and Render;
    //   Zoom In, Zoom Out, Zoom to Fit, Waveform Magnification, Follow,
    //   Restrict, the TRIM arm lamp and Presets;
    //   BPM, Iteration and Flatten; Listen, the padlock, the Score key,
    //   Settings, Enable Tooltips, the release lamp and the level case, NOISE —
    //   a slider with no chord, pressed by its own arm, arm_level_case_press),
    //   the history view's four stand-ins (Revert and Load in
    //   Place in Undo's slots, Cumulative and the walk lamp in the iteration
    //   group's — kIconRowHistoryStandIns), the history opener
    //   right-anchored (kIconRowHistoryOpener) and the THREE PAIRS' six
    //   flush right behind it in one run (kIconRowViewPairs, Source /
    //   Target and Warp / Phase Reset; kIconRowTabPair, Tab A / Tab B,
    //   architect 2026-11-24) — 30
    //   standing outside the `h` view (the four stand-ins publishing empty
    //   rects) and 21 inside it (the stand-ins in, Undo's group and the
    //   iteration group out, and the view's hide leaving Open Project and
    //   Save's group whole, Zoom In, Zoom Out, Zoom to Fit and Waveform
    //   Magnification, Play Renders, Enable Tooltips, the release lamp and
    //   the level case alone of theirs);
    //   THE BOTTOM ICON ROW, 2 + 2 + 8 + 4 + 4 + 2 = 22 — the COPY / PASTE DUO (Copy
    //   Phase Resets and Paste Phase Resets, kPhaseResetPropagateGroup,
    //   2026-11-08), the skips (Go to Start, Go to End,
    //   kTransportSkipGroup, 2026-10-24), the MARKER-VERB GROUP's eight
    //   (kMarkerVerbGroup: Drop, Delete, Disable, Inherit, Jump to Defining
    //   Marker, Open Text Editor, Add to Selection, Toggle
    //   Value Drag),
    //   the step-and-walk group's four (Down,
    //   Up, Previous Marker, Next Marker — kTransportStepWalkGroup), the
    //   nudge-and-play group's four with Play / Stop last (Center, Left,
    //   Right, Play — kTransportNudgePlayGroup; the two groups
    //   the architect's, 2026-10-18; four, 2026-11-24) and the `h` view's Older /
    //   Newer (kTransportHistoryStandIns, architect 2026-10-11): 20 standing
    //   outside the view (the two publishing empty rects), and inside it
    //   2 + 1 + 2 + 3 = 8 — the hide's survivors, Older / Newer in the Left /
    //   Right seats, the pair's rects empty and Down, Up, Play and the duo
    //   hidden.
    // EVERY MEMBER PUBLISHES WHAT IT PAINTED on every frame the roster
    // paints — a real rect where it stands, the EMPTY RECT (which no point is
    // inside) where it does not, so no press, hover or tooltip reaches a
    // member off the screen. THE EMPTY RECTS, each at its owner: the top icon
    // row's history stand-ins (kIconRowHistoryStandIns, paint_handler.cpp,
    // architect 2026-10-05) — outside the `h` view the four companions, inside
    // it the two authoring groups they replace; the bottom icon row's
    // stand-ins (kTransportHistoryStandIns, 2026-10-11) — outside the view
    // Older / Newer, inside it Left and Right; THE `h` VIEW'S HIDE
    // (architect 2026-10-07, history_mode_hides_button, input_pointer.cpp)
    // — inside the view every member of either row whose chord the view
    // refuses in every session; the bottom icon row whole while an
    // overlay's controls row holds it (modal_owns_bottom_row,
    // paint_bottom_strip); and a window
    // too narrow for the top icon row, where a member the pairs' overflow
    // covers whole publishes the empty rect and one it covers in part only
    // its painted columns (paint_icon_row). (Definitions beside on_motion
    // in input_pointer.cpp.)
    // It re-resolves the cursor's last position against the painter's stashed
    // rects for its two readers — the tooltip's wait and an armed roster
    // press's inside bit — and is called from
    // on_motion's no-gesture tail, its modal branches and the run loop's
    // TICK; it REFUSES OUTRIGHT while the pointer is outside the window (its
    // own first lines), which is what keeps the tick's call inert out there.
    // It damages only where the armed press's face crosses its key. (THE
    // HOVER FACE IS NOT THIS WALK'S: the tooltip explains a disabled key and
    // freezes under a gesture, the hover face shows only where a press would
    // act and ends at every contact — walk_hover_face below.)
    void recompute_redesign_button_hover();

    // -- ARC'S HOVER AND EVERY FACE'S FADE: THE BODIES OF THEIR ONE OWNER
    //    (the rule, the gate, the fades and the frames' cost at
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
    // itself — a pan, a pinch, a sweep, a caret drag — ended the hover
    // through the leave first), THE BARREL NOT HELD (pointer_barrel_held_,
    // the bit's one description: a press carrying the barrel is a consumed
    // no-op on every surface that hovers, so nothing hovers under it —
    // architect 2026-11-20: "good") and THE PEN LATCH NOT
    // HOLDING (pen_hot_latch_holds: after a pen lift no face hovers until
    // the rearm distance or a leave). It names no surface: each surface's
    // own walk adds what a press there would meet (the faces' walk below;
    // the well's targets through hover_admitted_on_main_page).
    bool hover_admitted() const;
    // THE SAME HALF LESS THE BARREL TERM — the pen in range, no contact
    // down, the pen latch not holding: hover_admitted is this and the barrel
    // not held; the waveform's hover line reads it alone and takes the barrel
    // on its own terms (walk_hover_line below; pointer_barrel_held_'s one
    // exception).
    bool pen_hovers_unlatched() const;
    // THE SAME GATE FOR A TARGET OF THE MAIN PAGE'S WELL at the pointer's
    // place (the trim bar, walk_trim_bar_hover below, its one asker):
    // hover_admitted AND main_page_takes_press_at_pointer — the main page's
    // own refusals of a press at that place, the ones the press router
    // (on_button_press) meets before any well target's claim. The asker adds
    // the terms that are its target's alone (the bar's: its stash, the `h`
    // view's claim, the barrel), its own hit and its own look.
    bool hover_admitted_on_main_page() const;
    // THE MAIN PAGE'S REFUSALS OF A PRESS AT THE POINTER'S PLACE, each one
    // the press router (on_button_press) meets before any well target's
    // claim (2026-11-20): A VEIL — a modal (a question, a
    // dialog editor, the progress page, a lane editor: nothing behind one
    // is pressable) or an overlay (it claims the lanes whole: its box
    // covers them, or, above the calibration panel's shorter box, they
    // stand in view as a picture only); A CARD over
    // the place (a card is opaque to the pointer); NO AUDIO, or a load
    // running (the router's `app.loading || audio.total_frames() <= 0`);
    // A LIVE DRAG (the marker drag, the trim drag, a region gesture — the
    // router's "a second press during a drag is ignored"). The gate's
    // second half, and by itself what the trim bar's frozen answer under the
    // pen latch re-asks (walk_trim_bar_hover): the latch freezes the
    // pointer's place, never these.
    bool main_page_takes_press_at_pointer() const;
    // THE TRIM BAR'S HOVER (AppState::TrimBarHover, the rule; the look at
    // render.h's trim_bar_tones; architect 2026-11-20). THE WALK —
    // under trim_bar_takes_grab, the part under the pen under
    // hover_admitted_on_main_page; WHILE THE PEN LATCH HOLDS, the part
    // already standing (none from the latch's arm, or the lifted part the
    // trim painter's publishing pass resolved a grab's pending answer to,
    // resolve_trim_bar_lift) and that pending answer, while
    // trim_bar_frozen_part_kept answers — run inside walk_hover_face,
    // so on every motion, tick, latch arm and leave. THE SETTLE — a standing
    // part no press there would grab any more (a veil, the `h` view, a cold
    // stash, a drag gone live), and a pending answer whose frozen terms
    // fail, goes at once, ahead of every frame (settle_face_fades runs it).
    // THE ONE SETTER, which damages the trim lane on a change and ends a
    // pending answer and a leave's held clear on every write. "WOULD A PRESS HERE ARM A GRAB?" past the main
    // page's refusals: the stash published, NOT THE `h` VIEW (its router
    // takes only the framing double tap on the bar), and NOT THE BARREL
    // (pointer_barrel_held_: a barrel press on the bar is the bound-set
    // click, another act than the grab the hover promises). The frozen
    // answer's terms: the pen in range with no contact, the main page
    // taking a press there and the bar's own — the
    // pointer's half less the latch. The part under the pointer by the
    // press's own two hits (hit_test_trim_endcap, point_in_trim_bridge_span).
    // THE LEAVE'S HELD CLEAR (AppState::TrimBarHover's `leave_ms`, the rule;
    // the 10 ms hold KEPT, architect 2026-11-20): the pointer-leave
    // hook stamps a standing part (stamp_trim_bar_leave) ahead of its walk,
    // and the walk keeps it for kTrimBarLeaveHoldMs while the pointer stays
    // out, no contact is down and trim_bar_part_terms_hold — the terms a
    // standing part keeps without re-reading the pen's place (the main
    // page taking a press there, the bar's own), which the
    // frozen answer re-asks too.
    void walk_trim_bar_hover();
    void settle_trim_bar_hover();
    void set_trim_bar_hover(TrimBarPart part);
    void stamp_trim_bar_leave();
    bool trim_bar_takes_grab() const;
    bool trim_bar_frozen_part_kept() const;
    bool trim_bar_part_terms_hold() const;
    TrimBarPart trim_bar_part_under_pointer() const;
    // THE WAVEFORM'S HOVER LINE (AppState::HoverLine, the state; the look,
    // the order and the place rule at render.h's render_hover_line;
    // architect 2026-11-21; definitions in input_pointer.cpp):
    //   walk_hover_line — THE WALK: the gate's answer (pen_hovers_unlatched,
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
    //     triangle stands differs from the one last declared, the line's
    //     cells as last painted and its new cells damaged
    //     (Viewport::invalidate_hover_line), and its triangle's painted box
    //     in the ruler as last painted and as it now stands
    //     (Viewport::invalidate_hover_triangle; architect 2026-11-21),
    //     nothing else.
    //   plain_lane_press_at — "what would a plain press here do in the
    //     lanes?" past the main page's refusals: place the playhead (Places:
    //     the line's Tap — the whole ruler band, the playhead's triangle
    //     among it, whose head drag's motionless release is that placement,
    //     architect 2026-11-21), run a flag's click (Marker, with
    //     its cue's key: the marker's hover), or nothing — the two press
    //     routers' own tests mirrored beside on_button_press (the lines it
    //     mirrors named there), ONE HIT for the line and the marker's face
    //     (architect 2026-11-21).
    struct PlainLanePress {
        enum class Kind : uint8_t { None, Places, Marker };
        Kind   kind = Kind::None;
        CueKey key{};   // Marker's: the hit cue's (FlagHitRect::key)
    };
    void walk_hover_line();
    void walk_hover_line_on(const PlainLanePress& lane);
    void set_hover_line(AppState::HoverLine::Place place);
    PlainLanePress plain_lane_press_at(const GuiPointerPlace& at) const;
    // THE WALK: the face the pen is on now, under both halves of the gate,
    // handed to the one setter. Run on every pointer
    // motion (on_motion's head, above every branch: a held button answers
    // none), on every tick (the stashes move with no pointer event), at the
    // pen latch's arm and at every pointer leave (main.cpp's hook: none, so
    // the face fades out). The trim bar's walk rides it, after the faces'
    // (walk_trim_bar_hover), and the waveform's hover line's after that
    // (walk_hover_line_on), THE LANES'
    // ONE HIT (plain_lane_press_at) asked once here for the line and for
    // the marker's face alike.
    void walk_hover_face();
    // THE CLOCK, on the run loop's tick (main.cpp, beside tick_tooltip):
    // the walk, then settle_face_fades, then every fading record stepped
    // to now — a fade a painter began takes now as its start; each step that
    // moves a stored mix damages that face's own painted extent or that
    // seam's own columns — a marker's step its compare's, at the body's
    // end (GuiPaintHandler::damage_lane_hovers: damage alone, the cache
    // repainted by the frame it invites) — ; a fade that lands stops (its
    // record stays, the face's as-painted look).
    void tick_face_fades();
    // THE SETTLE: the faces of a surface that left are dropped (a keyboard
    // gone or on another page, a dialog stash's owner or session not the
    // live one), so whatever replaces them paints at once; the hovered slot
    // goes where no press would act on its face; a marker's record at
    // rest, or one whose cue the lane no longer lays out, dropped;
    // the trim bar's part on its own rule; the waveform's hover line
    // re-walked (walk_hover_line, its settle). Two callers: the clock's
    // first half, and THE FRAME'S SETTLE AHEAD OF EVERY FRAME (the
    // pre-paint hook, main.cpp: a key or a release can raise a modal or
    // close the keyboard and be painted in the same pass, before any tick).
    // NOT THE LANES' REPAINT (GuiPaintHandler::sync_lane_hovers, the flag
    // cache's one repaint a frame): that is the pre-paint hook's own step,
    // after the owed plate rebuild (architect 2026-11-21). A
    // face's new look is never this body's: its painter resolves it and
    // begins the fade (AppState::FaceFades::as_painted).
    void settle_face_fades();
    // THE PRESS'S RETARGET: the press arm that takes `face` turns it toward
    // its pressed look — Lit, the accent; the knob held — from its picture
    // as painted, over the destination's duration from now (Arc's 50 ms; the
    // knob's 200), and the seams beside it with it (retarget_seams_beside).
    // Nothing else moves: the act, the hold-repeat and the long press run on
    // the arm as ever, and the lift's look is the painter's to find. Called
    // by every arm that takes a face: arm_redesign_press,
    // arm_modal_dialog_press, the on-screen keyboard's press, the
    // two scrubs' claims (every press on the scale holds the knob).
    void press_face(const AppState::FaceFades::Face& face);
    // THE PRESS'S END (AppState::FaceFades' GTK'S RULE; architect
    // 2026-11-20, "arc-truthful"): the face's running fade held at
    // the value it has reached now (FaceFades::Record::hold), so a press
    // shorter than its fade goes back from where it got to, as GTK's does,
    // and a key its own act lit goes on toward lit from there. Called beside
    // the end's own damage, only where the face was showing the press: the
    // roster arm's end inside its key (take_chrome_press) and its feint out
    // (on_motion's walk), a dialog button's feint out, lift, clear and
    // keyboard release and cancel, the on-screen keyboard key's release, the
    // knob's release and clear.
    void hold_face(const AppState::FaceFades::Face& face);
    // THE SEAMS' BODIES (AppState::FaceFades' THE SEAMS; a seam is named by
    // the face on its right):
    //   seam_left_face — THE FACE ON THE SEAM'S LEFT, the other of the two
    //     published boxes that share `right`'s seam columns, none where
    //     `right` has no seam (a group's first key, a word button, a keyboard
    //     key, the knob): a roster key's by the two boxes as published — the
    //     box that ends where `right`'s seam ends, on its rows; a dialog
    //     button's the button before it, where `right` publishes a seam (a
    //     linked glyph key; word buttons share none).
    //   seam_right_face — its inverse: the face whose seam `left`'s box ends
    //     on, none at a group's last key.
    //   seam_extent — the seam's own columns on its box's rows, cut to what
    //     is painted: its damage. Empty where its stash is gone.
    //   retarget_seams_beside(face, now) — the two seams beside a face the
    //     input moved, each toward the target its two faces' records now
    //     target (FaceFades::seam_target) over the right face's destination's
    //     duration, from `now`: the painter's rule on the records, so the
    //     face and its seams start at one instant. A seam with no record yet
    //     is its painter's.
    AppState::FaceFades::Face
        seam_left_face(const AppState::FaceFades::Face& right) const;
    AppState::FaceFades::Face
        seam_right_face(const AppState::FaceFades::Face& left) const;
    GuiRect seam_extent(const AppState::FaceFades::Face& right) const;
    void retarget_seams_beside(const AppState::FaceFades::Face& face,
                               int64_t now_ms);
    // THE WALK'S AND THE CLOCK'S PARTS (each rule at its definition): the
    // hover's setter, which retargets the two faces a change moves and their
    // seams at one instant; the face's half of the gate, "would a press on
    // this face act now", one arm per surface on the stashes as painted; the
    // face under the pen by the press's own hit; and a face's own painted
    // extent, a fade's damage.
    void set_hover_face(const AppState::FaceFades::Face& face);
    bool hover_face_live(const AppState::FaceFades::Face& face) const;
    AppState::FaceFades::Face
        hover_face_under_pointer(const PlainLanePress& lane) const;
    GuiRect face_extent(const AppState::FaceFades::Face& face) const;
    // The two scrubs' "a press here arms the drag", each claim's refusals
    // past its geometry (one owner each; the claim and the knob's hover
    // read it).
    bool player_scrub_takes_press() const;
    bool score_scrub_takes_press() const;

    // THE PEN'S HOT-FACE LATCH, its two doors (the rule, which holds every
    // hover face after a pen lift, at pen_hot_latch_ below): ARMED by the
    // platform's pen lift hook (main.cpp; GuiPlatform::set_pen_lift_hook),
    // after the lift's own delivery, UNANCHORED — the arm re-walks the
    // roster's tooltip walk and the hover's (walk_hover_face, which answers
    // none under the latch, so the key the pen tapped reads at rest or lit
    // at once); CLEARED by
    // the pointer-leave hook (main.cpp); the anchoring and the motion's clear
    // are on_motion's own.
    void arm_pen_hot_latch();
    void clear_pen_hot_latch();

    // THE HOVER TOOLTIP'S HARD END (the model is at AppState::RedesignTooltip):
    // hides the box at once, stops the wait, breaks the chain and forgets
    // the column, so the next walk that finds the pointer on one is an
    // arrival waiting the full 500 ms. Its callers:
    // every pointer press and every release, on_key's modal-opening end (a
    // key that raised a modal under a roster hint — keys themselves do not
    // hide it), the platform's close (the one modal opener no key or press
    // reaches), the progress modal's open and its swap for the player, the
    // roster walk's tail for a dialog owner whose surface closed or was
    // replaced, the pointer-leave hook (main.cpp: every reason alike — the
    // ordinary leave, a translated contact's lift, the pen's hover leaving
    // range), the TIPS lamp's dark edge (set_show_tooltips), and
    // main.cpp's activation edge. Damages the box's last painted rect and
    // nothing else (the box hangs outside its strip; the argument is at
    // take_tooltip_box_down, input_pointer.cpp).
    // NO ROSTER WAIT RUNS UNDER A MODAL SURFACE: the roster's walk refuses one
    // while a prompt, a keyboard-modal editor or the progress modal is up,
    // and under an overlay for every key but the two it leaves live — its
    // opener and the tooltip lamp, which keep their hints there (architect
    // 2026-11-11) — through tooltip_dwell_suppressed (the rule is stated at
    // the predicate), so a dead key's tooltip cannot come back under one. THE
    // MODAL'S OWN BUTTONS DO carry hints (2026-08-13) — a different
    // surface in the same one state, armed by that dialog's hover walk.
    // Every pointer leave is this hard end: the tooltip keeps no spent
    // button and runs no motion test.
    void hide_shift_tooltip();

    // THE WAIT'S ONE WRITER, for both hover walks (the roster's and the modal
    // dialog's), handed the tooltip-bearing button whose COLUMN holds the
    // pointer (index < 0: none; tooltip_column_rect): an arrival starts the
    // wait — GTK's 60 ms while the chain holds, its 500 ms otherwise — the
    // same column restarts nothing, a held press or no column stops the
    // wait, and the pointer leaving a standing box's column takes the box
    // down and arms the chain. The owner's encoding and the model are at
    // AppState::RedesignTooltip.
    void note_tooltip_hover(AppState::RedesignTooltip::Owner o);

    // THE TOOLTIP'S CLOCK, on the run loop's tick (main.cpp): the
    // chain's lapse, and the wait's ripening showing the box off its owner's
    // face (under a top-row key, above every other; tooltip_box_rect). The
    // show damages once, the box's own rect as the painter
    // will lay it out (show_tooltip_box, input_pointer.cpp; 2026-11-16).
    void tick_tooltip();

    // THE NO-WAIT RULE — its ONE expression, asked by the roster's pointer
    // walk (recompute_redesign_button_hover), the only route that starts a
    // roster, a slider's or a cue wait, and by on_key's modal-opening end,
    // which takes a standing roster, slider or cue hint down under a surface
    // the key raised. `owner` is the owner asked about (its surface and, for
    // a key, its roster index; a cue's or an item's index is not read). True
    // under a prompt, an editor or the progress modal for every owner; under
    // an overlay for every owner BUT THE KEYS IT LEAVES LIVE, its opener and
    // the tooltip lamp (architect 2026-11-11; overlay_admits_button,
    // app_state.h), AND THE CALIBRATION PAGE'S SLIDERS UNDER THEIR OWN PAGE
    // (architect 2026-11-28). The membership and its reasons are at the
    // definition.
    bool tooltip_dwell_suppressed(
        const AppState::RedesignTooltip::Owner& owner) const;

    // THE CHROME ACT'S TWO HALVES (architect 2026-08-13, act-at-release — the
    // authoritative rule, the arm state and its contract are at
    // AppState::ChromePress).
    // arm_redesign_press is the button rows' claim's press half
    // (claim_button_row_press): hit-test the painter-published rects against
    // the chord table and, on a
    // hit, apply the button's enabled refusal, then ARM — no modifier
    // carried, the barrel's ctrl consumed at the rows' modifier gate before
    // it (architect 2026-11-08) — dispatching NOTHING. Returns
    // true when a rect claimed the press (a refusal still claims it, a refusal
    // being a consumed nothing). Every roster button is chord-bearing.
    // take_chrome_press consumes the arm whole (armed or not) at the top of
    // on_button_release — and, for the notification card's arm
    // (2026-10-01), resuming the held card's clock.
    // finish_chrome_press_release is the release half: re-hit the armed
    // target at the release's own coordinates and re-ask the press-time
    // gates — the modal veil FIRST, for every kind alike, then the enabled bit ON THE
    // PAINTED FACE (architect 2026-09-24, strictly as-painted; never the live
    // predicates; a view pair's lit member dispatches like any button,
    // 2026-10-23, kToolbarChords' NO RADIO COLUMN) — then run
    // the act: the painted
    // Cancel glyph's cancel act, else the chord through on_key, a face
    // painted live dispatching and its act answering for itself. A lift
    // anywhere else, or a
    // gate that fails at the lift, dispatches nothing. It also owns THE SHIFT LONG PRESS: the hold
    // measured against the arm's press stamp and ORed into the one shift term
    // the chord is built from, on the shift-admitting buttons alone
    // (chrome_shift_hold_ms(), app_state.h, carries the ruling).
    bool arm_redesign_press(const GuiPointerPlace& at);
    AppState::ChromePress take_chrome_press();
    void finish_chrome_press_release(const AppState::ChromePress& arm,
                                     const GuiPointerPlace& at);
    // N2's diagnostic (architect 2026-11-17; the gate and his words at the
    // definition, input_pointer.cpp): the PLAY key's lift's dispatch with its
    // one stderr line, to be removed once N2 is understood.
    void n2_play_key_dispatch(const AppState::ChromePress& arm, int lift_glyph,
                              GuiKey key, GuiInputState chord,
                              bool held_to_shift);

    // THE LEVEL CASE'S ARM (architect 2026-11-05, the slider; the
    // contract at AppState::ChromePress's Level kind, the ruling at
    // RedesignButton::IconNoiseLevel). arm_level_case_press is the button
    // rows' claim's second half, asked where arm_redesign_press found no chord row
    // under the press: a press on the level case's PAINTED face arms the
    // Level kind — the painted enabled bit read as the roster's is, a dead
    // case a consumed nothing — and returns whether the case claimed it.
    // update_level_press_motion is the drag's one body (on_motion, under a
    // standing Level arm): the slop crossing, the relative travel, the
    // exact level applied live (apply_level_case) wherever the pointer is.
    // finish_level_press_release is the lift's: THE TAP (architect
    // 2026-11-10) — a motionless press of any duration lifted on the face
    // toggles the case off and back, a finite level remembered and -inf
    // set, or from -inf the remembered level set (the device key
    // `noise_restore_level`, DeviceConfig::noise_restore_level, architect
    // 2026-11-24; 0 dB as the defaults file ships it) — through
    // apply_level_case, then settle_level_case, whose one write carries the
    // level and the restore level together; ON A DEAD DEVICE STREAM (architect 2026-11-24) the
    // tap on an audible level wakes the stream and toggles nothing, the tap
    // at -inf restores and wakes (wake_device_for_level_case, below).
    // wake_device_for_level_case is the wake's one body, the tap's and a
    // moved press's (take_chrome_press, after the settle, on an audible
    // level): GuiPlayback::ensure_device_available_for_play — the launch
    // gates' device question, nothing played — and
    // kPlaybackDeviceUnavailableCard on a false answer.
    // apply_level_case writes the level into the live struct, hands it to
    // the bed's voice (GuiNoise::set_level_db) and DAMAGES THE CASE'S FACE
    // RECT — the one damage of a level edge: the
    // per-tick comparator watches no level. settle_level_case is EVERY END's
    // tail (the lift, and take_chrome_press's clears for the button-lost and
    // pointer-leave ends, a drag that loses the pointer being a lift): the
    // noise's -inf release (GuiNoise::release_if_silent) and one config
    // write where the level moved (GuiSettingsEditor::persist_device_config,
    // the device keys' one persist). The case is the level's one road:
    // no Settings row, no typed arm (architect 2026-11-05,
    // kSettingsEditorKeys).
    // THE TRAVEL IS REAL (architect 2026-11-15, the no-grid arc): the arm
    // stores the press's real place and the motion takes the pointer's, so
    // the level moves with the pen and the hover slop measures real travel.
    bool arm_level_case_press(const GuiPointerPlace& at);
    void update_level_press_motion(double x, double y);
    void finish_level_press_release(const AppState::ChromePress& arm,
                                    const GuiPointerPlace& at);
    void apply_level_case(RedesignButton id, double db);
    void settle_level_case(bool level_changed);
    void wake_device_for_level_case();

    // THE ARM'S THIRD BODY — the HOLD-REPEAT's firing tick (architect
    // 2026-08-16), driven from the run loop beside the hover recompute. While a
    // press stands on a `repeats` button — the bottom icon row's four cardinal
    // arrows and Undo / Redo, the column in
    // kToolbarChords being the membership — this synthesizes that button's
    // chord on the keyboard's own
    // cadence, the first fire a hold beat after the press and the rest at the
    // platform's advertised repeat rate. One kind compare and one integer
    // compare when idle; every firing condition lives in the body, and the
    // burst's state and authoritative edge inventory are at
    // AppState::ChromePress. Deliberately NOT gated on
    // any_pointer_gesture_active: the held button IS a live pointer act, and
    // the button rows' claims arm no gesture that predicate names.
    void tick_chrome_press_repeat();

    // THE ARMED CHROME PRESS, dropped — the pointer-leave hook's clear: a
    // pointer that has left the window is on no button, and the act runs at
    // the release (2026-08-13), so the arm is a pending ACT, not just a
    // face — it must not be left waiting for a release that may never come.
    // A release that does arrive after the leave finds the arm already
    // dropped and dispatches nothing, which is what makes clearing early
    // safe. Transition-gated on a painted face, one strip
    // damage when it fires (the bottom icon row's is its own bottom-strip
    // lane, the standing fork). The RELEASE does not come here — it consumes the arm
    // through take_chrome_press.
    void clear_redesign_button_press();
    // THE PRESS FACE'S DAMAGE for one roster button — the key's own painted
    // extent, its face (architect 2026-11-16, the beats; the
    // press arc, 2026-11-05; the body's comment, input_pointer.cpp): the
    // arm's, the lift's and the walk's crossing's, and TRIM's lamp edges.
    void invalidate_roster_press_face(int index);
    // THE SAME FOR ONE DIALOG BUTTON of the published stash (architect
    // 2026-11-16, the beats): its face as painted, in place of the modal's
    // whole box — every edge of the pointer's and the keyboard's press bits
    // (the body's comment, input_pointer.cpp).
    void invalidate_modal_press_face(int index);

    // THE MODAL DIALOG'S ARMED BUTTON, dropped on that same edge (2026-08-13):
    // the dialog buttons act at the RELEASE, so a pointer that has left the
    // window is holding an act that must not still be waiting for a lift that
    // may never arrive. Its two siblings — the arm and the release's verdict —
    // are private, beside the modal's other pointer readers; the contract is at
    // the definition and the full edge list at AppState::modal_dialog_pressed.
    void clear_modal_dialog_press();
    // THE RENDER PLAYER'S TWO ARMS' HARD ENDS (2026-08-28): the folder
    // overlay's row press and the play-scrub's marker drag, dropped
    // uncommitted on the pointer-leave edge (main.cpp's hook), the
    // button-lost edge (clear_release_time_press_arms) and the FORCE-END
    // FINALIZER (finalize_active_drags, which owes them because both arms are
    // members of any_pointer_gesture_active and its callers promise a
    // gesture-free state) — the contracts are with their press routers, in
    // the player's block below; a live item the scrub's press paused stays
    // PAUSED (a lost lift is not a commit).
    void clear_folder_overlay_press();
    void clear_player_scrub_drag();
    // THE SCORE VIEWER'S SCRUB ARM (2026-10-26) drops on the same three
    // edges OWING NOTHING on both faces (a lost lift is not a commit): the
    // page the press found is shown again and nothing is written (2026-10-27:
    // the page under the thumb is shown live, display only, its commit the
    // lift's); under the soundtrack the seek and the play-on are the lift's,
    // so a hard end seeks nothing and plays nothing, a live soundtrack the
    // press paused staying PAUSED.
    void clear_score_scrub_drag();

    // -- THE SCORE VIEWER'S INPUT HALF (2026-10-26; the model and the acts
    //    are score_viewer.h's, the bodies input_key_dispatch.cpp and
    //    input_pointer.cpp) --
    // THE VIEWER'S KEY ROUTER — the whole vocabulary while it stands, the
    // render player's shape (architect 2026-10-30): the two keys that reach
    // it are the SCORE key's lift, bare `m`, which closes it, and the TIPS
    // key's, bare backslash, which toggles the tooltip lamp
    // (set_show_tooltips, architect 2026-11-10); every other key
    // is consumed. The viewer's acts are its controls row's keys
    // (dispatch_modal_dialog_button) and the page scrub's.
    void route_score_viewer_key(GuiKey key, GuiInputState mods);
    // THE SCRUB'S POINTER HALF (the bodies' block, input_pointer.cpp): a
    // plain press on the published item ARMS the drag — on the thumb it is
    // taken where it stands, its grab offset kept; off it the thumb jumps to
    // the press, and the motion CARRIES it. ON BOTH FACES THE PICTURE
    // FOLLOWS THE THUMB, THE SOUND WAITS FOR THE LIFT (architect
    // 2026-10-27): the page under the carried center (score_scrub_page_under) is
    // SHOWN as the thumb crosses into it, display only — nothing written,
    // nothing seeked. ON THE PAGE ROAD (architect 2026-10-27, "the thumb
    // follows the pen continuously, the page under it changes in steps; the
    // lift commits the page under the thumb") THE LIFT COMMITS the shown
    // page, the position written once where it differs from the page the
    // press found — a motionless tap on the thumb commits nothing (a range
    // of one page is consumed and does nothing); UNDER THE SOUNDTRACK the
    // page is the one holding the carried center's frame, and THE LIFT SEEKS
    // that frame, the thumb's last painted place's (architect 2026-10-26, "no
    // scrubbing"), the position written with it and the page the drag showed
    // standing — a motionless tap on the thumb seeks nothing; the clock's
    // elapsed field shows that frame's time while the drag stands (architect
    // 2026-11-10, score_scrub_drop_frame). THE SOUND
    // PAUSES WHILE THE SCRUB IS HELD (architect 2026-10-26, the one
    // rule of both scrubs): a LIVE transport is paused at the
    // press and played on from the dropped place at the lift. A modified
    // press is consumed and does nothing. The thumb's carried center is a
    // REAL place and `x` the pointer's real x (architect 2026-11-15, the
    // no-grid arc).
    bool claim_score_scrub_press(const GuiPointerPlace& at,
                                 GuiInputState mods);
    void update_score_scrub_motion(double x);
    bool finish_score_scrub_release();
    // THE PROMPT'S ROADS INTO THE VIEWER (prompt.cpp, which holds this
    // handler and not the viewer): the exit road's teardown and RESET's
    // Reset.
    void close_score_viewer();
    void confirm_score_reset();
    // THE NOTIFICATION CARDS' POINTER HALVES (2026-08-29; the rule is at
    // notifications.h). The CLAIM ranks above every veil in on_button_press:
    // a press on a published card is consumed whole, and the card is ONE
    // BUTTON (2026-10-01) — the press anywhere on it ARMS the card
    // (AppState::ChromePress's Card kind, carrying the press's stamp) and
    // stops its clock. The LIFT is
    // finish_notification_release, called at the head of on_button_release
    // with the arm taken: inside the same card it dismisses that card, or
    // every card when a hold past
    // chrome_shift_hold_ms() says so; anywhere else it dismisses nothing.
    // The HOVER is re-derived on every motion and cleared on the
    // pointer-left edge, exactly as the folder overlay's is.
    bool claim_notification_press(int x, int y);
    void finish_notification_release(const AppState::ChromePress& arm,
                                     int x, int y);
    void update_notification_hover(int x, int y);
    void clear_notification_hover();
    // THE WINDOW'S CLOSE ROAD — the platform's close request (Android's
    // Back) through main.cpp's set_on_close. It ends any live pointer gesture,
    // drops the tooltip, and runs the close owner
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
    // to its act — a parked render to GuiRenderPlayer::delete_render, parked
    // folders to GuiRenderPlayer::delete_batch_folders (each unloads a bound
    // item whose file goes, removes what it names and rebuilds the listing);
    // Cancel drops both subjects. The raise is render_player_delete.
    void confirm_render_player_delete();
    void cancel_render_player_delete();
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
    // THE VALUE SUB-PAGE'S ONE WORD (AppState::value_page): the standing
    // list's owner tag, written by the three openers of a line editor before
    // their close.
    void seat_value_page();

    // THE RELEASE-TIME ARMS, DROPPED TOGETHER AT THE BUTTON-LOST EDGE.
    // The touch layer's ABNORMAL END (its producers are the touch
    // hard ends — a cancel, a capability loss) ends every MOTION-DRIVEN
    // gesture through that gesture's own button-lost
    // end — on_motion's `!primary_button_held` arms, one per drag state.
    // THESE HAVE NONE OF THEIR OWN. The armed chrome press and the modal
    // dialog's armed button are not button-lost consumers at all: they
    // are claims on a FUTURE RELEASE, and the pointer-LEAVE hook alone would
    // let a stale ChromePress survive a whole pinch with no leave hook
    // run and swallow the next tap or dispatch its old command on a later
    // release over the original target.
    //
    // SO THEY END HERE, at the one place the edge is observable: a MOTION
    // that reports the primary button UNHELD while one of these stands. That
    // motion is the abnormal end's own delivery, so that end ends every
    // arm the vanished press could have committed — motion-driven and
    // release-time alike, because the finger that armed them is not going to
    // lift. The edge is the invariant, not the device. The folder overlay's
    // press and the two scrubs' drags are dropped here too (the body).
    //
    // WHAT IT IS NOT: an end for anything the pointer's POSITION owns. The
    // tooltip and the notification cards' hover stay with
    // the leave hook, which is a different question ("where is the pointer") —
    // so that hook still calls its own clears plus those, and this is a
    // strict subset of it rather than a replacement.
    // NOR IS IT AN END FOR THE PENDINGS, and the deferred bound-set click
    // (PendingClickAct) is NOT in it though it too acts at a
    // lift: a pending is a MOTION-DRIVEN member — it has a threshold crossing to
    // resolve and therefore an on_motion branch of its own, which carries its
    // button-lost arm exactly as every drag state's does. Adding it here would
    // be a second owner for an edge that already has one.
    // THE ON-SCREEN KEYBOARD'S HELD KEY is the family's DELIVERING member
    // (2026-08-27) — the argument is at the
    // body, and its producer is the touch layer's abnormal end, which
    // delivers this motion and no button release.
    void clear_release_time_press_arms();

    // END every in-flight pointer gesture through its own RELEASE body — a
    // commit, never a cancel: pointer gestures have no cancel (the rule is stated
    // at on_key's drag-modal statement). The marker drag commits its proposed
    // position with its undo entry, the trim drag keeps its live bounds and runs its
    // commit tail, the sweep commits the trim it wrote, the navigation press
    // (scroll_drag) disarms crossed or not (a crossed press began nothing),
    // the THREE PENDINGS disarm (the
    // third is PendingClickAct — the trim bound sets, the one deferred
    // click — which really has committed nothing; the marker
    // pending's click already committed at its press, so only its drag and its
    // release-side seed die here — the split is stated at the definition),
    // and the overlays' arms clear.
    // No-op when nothing is live. Definition beside
    // on_button_release in input_pointer.cpp (same bodies, same order). THREE
    // CALLERS: the window's close road (on_window_close — the platform's
    // close, Back) and main.cpp's resize callback (close ends the gestures
    // before raising the prompt, so none is
    // left live under it; resize ends them before the geometry rebuild, whose
    // new samples-per-pixel would otherwise make the next motion derive its
    // delta across two coordinate systems), and
    // on_history_prefetch_ready's FAILED-SCAN closer, the product's one
    // asynchronous closer, which can land mid-gesture where no key can and so
    // ends the gestures by hand (the reasoning is at that site).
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
    // whole live body: the shared Chebyshev gate from the press/down point
    // (moved latches once), the moved-drag double-click-candidate clear, the
    // moving endpoint at the pointer's real place through the click->frame basis, THE
    // TRIM WRITE from the anchor to that endpoint (write_trim_from_sweep) — and
    // NO PLAYHEAD WRITE (architect 2026-11-07); on the ADD SEL former (RegionDragState::select,
    // 2026-11-10) the selection's recompute at that place in the trim
    // write's place (apply_selection_sweep_to). Caller guards active. The write's
    // own repaint is the waveform area's, mid-gesture, so the bar and the
    // canvas's sweep highlight — the sweep's picture (RegionDragState,
    // app_state.h; architect 2026-11-12) — track the stroke live. (No trim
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
    // ruler head's drag's step, which runs it at every motion: the movement
    // then goes through the owner's drag entry (Viewport::drag_playhead_to
    // — the same movement, the playhead's own narrow damage); false, the
    // click's move_playhead_to.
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

    // THE ONE-FINGER ZOOM'S LEVEL RULE — `zoom_level - dx/rate` at the
    // gui_scale-resolved rate (nav_zoom_px_per_level(), whose scaling argument
    // is at that accessor; RIGHT zooming in — the pinch's own sign, at
    // ScrollDragState's head), pre-clamped into the chokepoint's window — read
    // by apply_touch_nav_update under ctrl. Defined in input_pointer.cpp.
    double nav_drag_zoom_level(double dx) const;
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
    // true from the ruler head's drag's step alone.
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

    // THE ONE DEFERRED CLICK RECORD — the trim bar's ctrl bound set
    // (2026-08-17: its press IS the endcap drag's arm, the one genuinely
    // ambiguous click). The arm writes PendingClickAct — the press point —
    // and NOTHING ELSE; the act is
    // taken BY VALUE so the caller can disarm before running it, the release
    // bodies' standing shape. Every gate the set meets is re-asked inside it,
    // live at the lift, and which bound it writes is decided there too: the
    // end cap nearest the press's place (architect 2026-11-10).
    // Contract at PendingClickAct (app_state.h), reasoning at the
    // definitions (input_pointer.cpp).
    void arm_pending_click_act(const GuiPointerPlace& at);
    void run_pending_click_act(PendingClickAct press);

    // The empty marker lane's double-tap marker CREATE (architect
    // 2026-11-21), run at the SECOND PRESS from the lane's consume
    // in on_button_press: THE DROP at the tapped place — the copy-previous
    // drop in W, the lead-in reset in P, the same two bodies bare `s` and the
    // Drop key run, the drop's own rules all theirs (the warp coincidence
    // refusal, the phase resets' anything-goes, the edge refusal, the stop,
    // ADD SEL's spend, the single-select and the playhead land) — the lock
    // and the home view gated silently, the drops' refusal cards raised.
    // Places the playhead at the clicked place first, then drops through the
    // standing _at_playhead paths so the create takes the full path (walls, undo,
    // selection, the lead-in offset) unchanged.
    void create_marker_at_empty_lane(double click_rel_x);

    // Pump half of the kill-and-park dispatch rule, reached through
    // GuiTargetRender's dispatch_pending_archival hook on every
    // worker-completion path. Dispatches the parked archival command
    // (app.pending_archival) when one is armed and the worker is idle: the
    // Ctrl+Alt+R shape through dispatch_single_archival_render, a batch
    // through start_render_batch. Returns true iff a session was started, so
    // the caller leaves its own pending preview queued behind it.
    bool dispatch_pending_archival_command();

    // The render cancel's body, key-free: cancel the running archival
    // session (worker cancel flag + batch finalize sentinel) and disarm the
    // parked archival command. Called by the RENDER key's Cancel face
    // (finish_chrome_press_release) and the progress modal's Cancel
    // (cancel_batch_progress). Returns true when there was a session to
    // cancel.
    bool cancel_archival_session();

    // True when ANY text editor is consuming printable keys — the settings
    // editor or the top-strip flag editor in ANY of
    // its kinds (unlike AppState::dialog_editor_session, which names the
    // value sub-page's line editor — the settings editor's buffer in its
    // three kinds — and omits
    // the FlagPayload and IterBound kinds, both of which paint in the marker
    // lane). The platform's
    // key-repeat editor probe: the arm records it and a fire disarms when it
    // no longer matches. Public because main.cpp's
    // probe lambda calls it. keyboard_modal_editor_active delegates to this —
    // see there for why the two concepts are necessarily the same set.
    bool any_text_editor_active() const;

    // Press-time key-repeat eligibility, the platform's repeat_eligible_probe_.
    // Repeat serves held-step gestures and editor typing; edge-triggered
    // commands (one-shot actions, toggles, editor openers) never repeat. Judged
    // under the PRESS-TIME context (the platform evaluates it before dispatch),
    // so a press that opens an editor is judged pre-open and does not arm, while
    // typing inside an already-open editor does. Public because main.cpp's
    // probe lambda calls it. NOTHING REPEATS UNDER A PROMPT, THE PROGRESS
    // PAGE OR AN OVERLAY, and under an editor only its motion and typing
    // keys and the marker lane editor's live UP / DOWN (the main page's
    // UP / DOWN hold; architect 2026-11-20 / 21) — a Tab and the
    // pass key are one-shot.
    bool repeat_eligible(GuiKey key, GuiInputState mods) const;

    // Per-iteration promotion check for the SINGLE archival render's status
    // message, wired from main.cpp's on_tick beside the preview label's own tick
    // (the reason the tick is the observer is stated at both sites). The message
    // is composed and PARKED at dispatch and written to the status slot only
    // once the worker reports that synthesis actually began, so a render served
    // by one of do_render's reuse rungs says nothing at all. A sweep's line does
    // not come this way — it is state, written at the cell's dispatch. Cheap:
    // one empty-string test per tick when nothing is parked.
    void tick_promote_render_status();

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
    // THE ZOOM IS ALWAYS kWorkingZoomLevel (`0`'s second press restores its
    // stamped view itself, run_overview_command). It puts out no lamp (a zoom
    // puts out none, architect 2026-11-25; darken_sweep_lamps).
    void run_center_command();
    // THE CENTRE KEY'S ACT (architect 2026-09-23): bare `c` (the live arm and
    // the `h` view's claim), the Center button's synthesized chord, both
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
        // ask whether the folder ended up empty — see dispatch_next_batch_entry.
        std::string                folder;
        int                        next_index = 0;
        int                        rendered   = 0;
        bool                       active     = false;
    };
    ActiveBatch batch_;

    // THE DEFERRED ARCHIVAL STATUS MESSAGE — the three fields that implement it,
    // written by park_render_status / tick_promote_render_status /
    // finalize_render_run and by nothing else.
    //
    // THE SINGLE ARCHIVAL RENDER IS THE WHOLE CLIENTELE. A sweep's "Rendering N
    // of M <label>..." is STATE — which cell the sweep is at — and is written
    // into the shared slot at each cell's dispatch and retracted only at the
    // batch's terminal, so none of these three fields runs for a batch cell
    // (dispatch_next_batch_entry carries that ruling, and finalize_render_run is
    // what leaves them resting for it).
    //
    // pending_status_text_ is the composed message ("Rendering...") waiting for
    // permission to appear. Parked by park_render_status at the single archival
    // dispatch site instead of being written to app.queue_progress_text, copied
    // into the slot by tick_promote_render_status, and cleared there and at
    // finalize_render_run — so a render served by a reuse rung, which never
    // fires the signal, simply drops its message at the completion with nothing
    // ever painted.
    //
    // status_promoted_ says the text currently in the SHARED slot is ours, and
    // exists so the finalize can retract it (a finished session leaves no line
    // behind, and a cancelled sweep's line goes down at the same terminal)
    // without ever erasing another owner's message — the
    // preview's "Updating..." lives in the same slot and is cleared by its own
    // owner.
    //
    // synthesis_started_ is the flag do_render stores true at its synthesis
    // boundary (RenderRequest::synthesis_started carries its address, and only
    // the single render's request does; the ownership argument is at that
    // field). The GUI thread resets it at the dispatch — before the worker can
    // run, so a previous session's true can never promote the next session's
    // message — and again at finalize.
    //
    // The signal says synthesis BEGAN, never that it will finish, so the
    // promotion also asks the dispatcher whether the parked message's session is
    // still alive (GuiAsyncRenderer::current_session_cancelled): a killed session
    // crosses the boundary and fires this flag on its way out, and its message
    // must not land on a newer owner's. Full rationale at the check.
    std::string       pending_status_text_;
    std::atomic<bool> synthesis_started_{false};
    bool              status_promoted_ = false;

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

    // -- THE PROGRESS MODAL (architect 2026-10-14; the model and its three
    //    terminals at AppState::BatchProgress) -------------------------------
    //
    // open_batch_progress: THE OPENER, at the batch's Render press — its two
    //   seats are start_render_batch (the batch dispatching at once) and
    //   kill_running_render_and_park for a batch command (the batch waiting
    //   out a killed render's drain), so every batch opens it at the press
    //   whichever road it takes. Idempotent: the parked batch's later start
    //   finds it standing and keeps its session. The modal
    //   stop (stop_playback_for_modal_open), the roster hint's end, a fresh
    //   session, entry 1 of `total`, and a whole-window damage — a modal has
    //   no rect before its first paint, the prompts' own open.
    // set_batch_progress_index: the entry now starting (1-based), from
    //   dispatch_next_batch_entry at each dispatch, with what the step
    //   changes damaged — the progress page's bar's rows through its count's
    //   line (modal_box.h's ModalPageLines::step), not the page.
    // close_batch_progress: the CANCELLED and SHORT terminals' close, and the
    //   parked batch's cancel — the state reset and a whole-window damage,
    //   as a prompt's answer takes, which brings the lanes, the canvas and
    //   the bottom icon row back from under the page.
    // swap_batch_progress_for_player: the COMPLETE terminal's swap — THE
    //   PROGRESS PAGE'S HELD PRESS DROPS FIRST (the pointer arm on its
    //   Cancel, released as a no-op, so no lift lands on the player; the arm
    //   of a question standing over the page, one of its answers, is kept —
    //   the definition's rule), then the modal closes and the
    //   render player opens on the newest batch folder, which is this batch's
    //   (GuiRenderPlayer::open's own seat: the highest leading index, the
    //   number the sweep minted its folder with).
    // cancel_batch_progress: CANCEL'S ACT — the button's lift (the modal's
    //   one road, architect 2026-10-30): the render cancel road (cancel_archival_session, which also disarms a parked
    //   batch), and, when the batch was still PARKED and so will reach no
    //   terminal of its own, the close here.
    void open_batch_progress(int total);
    void set_batch_progress_index(int index);
    void close_batch_progress();
    void swap_batch_progress_for_player();
    void cancel_batch_progress();

    // Finalize the current single-render-or-batch run on the GUI thread:
    // clear queue_running, take down the state-cell text if this session put
    // one there (status_promoted_ is that test, so a rung-served single render
    // and another owner's line are both left alone, while a batch's line — the
    // one it wrote at every cell's dispatch — comes down HERE and nowhere
    // else), invalidate the bottom strip,
    // and drop the deferred status message with its signal. The summary log is
    // the caller's concern.
    void finalize_render_run();

    // Arm the deferred status message for the SINGLE archival render about to
    // be dispatched: reset the synthesis signal, park the new text. Called by
    // dispatch_single_archival_render — its one caller, the sweeps writing
    // their line into the slot directly — immediately before
    // async_renderer.dispatch, which is what makes the reset's
    // before-the-worker-runs ordering structural. It retracts nothing: a
    // dispatch happens only on an idle worker and every terminal passes through
    // finalize_render_run, so it can never arrive over a message of its own.
    // Full rationale at the definition.
    void park_render_status(std::string text);

    // Re-establish a cold/stale target buffer after a successful archival
    // completion. Shared by the single-archival success tail and the batch
    // terminal (see the definition for the full rationale). Internal gates
    // make the call safe in every worker/view state.
    void maybe_reestablish_target_buffer();

    // Dispatch a single archival render (the Ctrl+Alt+R shape) on an idle
    // worker: deliverable naming (empty batch_folder/basename inside
    // do_render), session bookkeeping, and an on_done that finalizes the
    // run and re-arms target view. Caller must have verified the worker is
    // idle.
    void dispatch_single_archival_render(RenderRequest req);

    // The busy half of the dispatch rule: kill the running render with the
    // cancel pair (request_cancel interrupts the current render mid-stream;
    // queue_cancel_requested stops a batch state machine from advancing
    // after the cancelled entry's on_done) and park the fully built
    // command in the one-slot app.pending_archival — a newer command
    // replaces an older parked one. Cancellation is cooperative: the
    // worker finishes acknowledging before going idle, so the slot waits
    // for the completion pump rather than dispatching here.
    void kill_running_render_and_park(AppState::PendingArchivalCommand cmd);

    // Authoring-state sidecar snapshot: active tab/audio view, active-tab
    // trim, and the live viewport/zoom/playhead fields managed by
    // switch_active_tab_view_to.
    AuthoringSnapshot snapshot_current_authoring_state() const;

    // Allocate the Ctrl+Alt+Shift+R miscellaneous output cell: derive tmp/
    // from the (process-immutable) source path, decide append-into-the-most-
    // recent `_miscellaneous` folder vs. a new `<max+1>_miscellaneous`,
    // create the folder, and scan it for the next `<N>.wav` cell. Writes the
    // folder path into `out_folder` and `<max_cell+1>` into `out_basename`;
    // returns false after printing the one stderr line on directory-creation
    // failure. MUST only run when the render worker is idle: idle means
    // GuiAsyncRenderer::is_busy() is false, which spans the whole
    // CompletionPending interval, so the prior worker has finished do_render
    // and ALL publication into tmp/ before the scan runs; every OTHER
    // tmp/ mutation (the sweeps' and the trim presets' batch-folder
    // creation, the load-in-place wipe) runs on
    // this same GUI event thread, so none can interleave with the scan
    // either; the only other writer thread, the master-floats cache writer,
    // writes solely under the cache tree, never tmp/ — so an
    // idle-moment scan cannot race a publication. The
    // command-time scan it replaces could, because a cancelled render may
    // still publish into tmp/ during its cancellation drain, after the
    // scan but before the cancel flag lands, stealing the scanned cell name.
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
    // calls it at the press (a new folder: a killed render publishes only
    // into a folder that already stands); Render reaches it through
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
    // MUST only run when the render worker is idle, for
    // allocate_miscellaneous_cell's reason above (the killed render may still
    // publish into `tmp/` while it drains, so a number scanned at the press
    // could be stolen): the idle road calls it inline, the busy road at the
    // pump (PendingArchivalCommand::trim_preset).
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
    // the key's face and the derived-value bracket gate, the form already
    // closed). Returns true if the batch was accepted —
    // dispatched, or (when the worker was busy) parked behind the killed
    // render's drain via kill_running_render_and_park; false on any guard
    // bail (wrong view / mode off / no owner / blank values /
    // zero-duration span / no valid cells / batch-folder creation failure)
    // — the RENDER press exits bpm mode on a bail, since the form already
    // closed and the mode is exactly the form's session.
    bool render_bpm_sweep();

    // End an in-flight editor-text drag (motion-with-lost-button and
    // button release both route here). Collapses a never-moved anchor back
    // to a plain caret (no selection), repaints the active editor's strip,
    // and clears app.editor_text_drag. No-op on the strip repaint if no
    // editor is active (the editor closed out from under the drag); the
    // flag is cleared regardless.
    void finalize_editor_text_drag();

    // Clipboard: handle a Copy/Paste editor action against editor `s` and
    // report whether it handled one. THE PLATFORM HOLDS THE ONLY COPY of the
    // payload (GuiPlatform::clipboard_set_text / clipboard_get_text): copy
    // hands the selected text over and it stays in the program's own
    // process (architect 2026-10-29, Android 13+'s "Copied" chip;
    // platform_android.h). Nothing is kept here;
    // paste takes what the platform answers — the newer of the program's
    // copy and the system clip — and inserts it, doing NOTHING at all when
    // there is nothing to paste. Returns false for any other action so the
    // caller can fall through to its remaining branches.
    //
    // This, Ctrl+Shift+J's value copy (copy_focused_marker_value,
    // input_key_dispatch.cpp) and Shift+Return's label paste (on_key's arm,
    // 2026-11-10: the read handed to GuiFlagEditor::
    // paste_payload_onto_selection) are the whole of the GUI's clipboard
    // reach; no other site copies or pastes.
    bool apply_editor_clipboard(text_editor::KeyAction action,
                                text_editor::State& s);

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
    // its own — follow never gated it. The two Tab arms pass
    // MarkerLandingFrame::Land, the landing owner's walk
    // (Viewport::land_subject, LandingKind::Walk): centred at the working
    // zoom, as painted, on screen or not; at every other zoom, finer or
    // coarser, nothing on screen and paged in off screen; the zoom never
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

    // The bare `0` key, A TOGGLE (architect 2026-09-23): below the per-file
    // ceiling it STAMPS the zoom level, viewport start and playhead into the
    // active tab's ViewState::overview_recall and jumps to the ceiling,
    // raising the tab's whole-song state (ViewState::whole_song_visible);
    // pressed again while that state stands, in the audio view the stamp was
    // taken in (overview_recall_restorable), it RESTORES the three verbatim —
    // the playhead through Viewport::move_playhead_to, the level and start
    // through Viewport::apply_zoom_to_start — with no centring; with nothing
    // to return to it is a silent no-op. The fork is
    // overview_command_target (app_state.h). THIS FUNCTION IS THE STAMP'S ONE
    // WRITER AND THE STATE'S ONE SETTER. Neither press arms or keeps a camera
    // posture. The rationale is at the definition.
    void run_overview_command();

    // THE SPAN-FRAMING command, run by Shift+0, the TRIM BAR LANE's DOUBLE
    // TAP (architect 2026-11-21, TrimBarPressSeed) and a trim preset's apply
    // (the three callers at the definition): ZOOM TO A SPAN, never
    // the working zoom. TWO ARMS — a proper
    // trim SUB-WINDOW (expressed in the active domain) → the whole
    // song (full zoom-out, which the FULL trim window also takes). The trim span is framed with at most the edge
    // margin a side, a walled side handing nothing across
    // (edge_margined_window_frames, app_state.h); the fit level and span-start are set through the clamp chokepoints
    // via Viewport::apply_zoom_to_start (NOT apply_zoom_change — no playhead
    // recenter). Idempotent: a second press with the viewport unchanged
    // no-ops.
    void run_span_framing_command();

    // Render-trigger chords: Ctrl+Alt+R and Ctrl+Alt+Shift+R, and nothing else.
    // Both read the ITERATION-MODE bit (architect 2026-08-02): mode off, they
    // are the single render beside the source and the `_miscellaneous` cell as
    // ever; mode ON, the plain chord becomes the ITERATION SWEEP and the shift
    // chord is a consumed no-op. Returns true if key+mods matched one (on_key
    // then returns), false otherwise.
    bool handle_render_dispatch_keys(GuiKey key, GuiInputState mods);

    // The iteration sweep's body, called from the one place its chord lives —
    // handle_render_dispatch_keys' Ctrl+Alt+R arm, with the mode on. Its
    // preconditions and its own refusals are stated at the definition.
    void run_iteration_sweep_render();

    // THE TIE TOGGLE'S BODY (architect 2026-09-19), called from the one place
    // its chord lives — Ctrl+Shift+N's arm in on_key. It ties the selected
    // markers of the LIT COLUMN into one axis of the grid iteration sweep, or
    // unties them; which of the two is the selection's own answer, taken from
    // the one verdict owner (iter_tie_toggle_verdict, app_state.h) that the
    // Toggle inherit button's face reads too. It pushes NO UNDO ENTRY and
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
    // switch A/B tabs (the key for the tab standing selecting the other);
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
    // form that would change NOTHING — no live transport to stop, no selection
    // to clear, a landing the cursor already rests on
    // (playhead_end_jump_actionable, the acts' one owner) — refuses silently
    // at the head; past that, its three acts are UNCONDITIONAL and
    // deliberately not gated on the jump moving anything: stop a live
    // audition, clear the marker selection (the marker lane's exit — the rule
    // is at land_playhead_on_marker, input_pointer.cpp) and land through
    // Viewport::move_playhead_to, the movement owner. `forward` picks End over
    // Home; `whole_piece` asks the landing owner for the piece's own ends
    // instead of the trim bounds, which is what the SHIFT forms pass
    // (playhead_skip_landing_frame, app_state.h, states the two arms). FOUR
    // FORMS: the bare Home and End arms and the one Shift+Home / Shift+End
    // arm (2026-10-24), which the bottom icon row's
    // skip buttons dispatch on a plain and a shift press. The `h`
    // history view's own pair is NOT one of them — it clears the MODE's
    // diff-flag focus where these clear the live selection, so it spells its
    // own body and shares only the landing owner, which its mode bit already
    // sends down the piece's-ends arm.
    void run_playhead_end_jump(bool forward, bool whole_piece);

    // Shared key route for EVERY keyboard-modal editor — all five
    // text_editor::Kind kinds: the settings editor, the trim preset's name
    // editor and the BPM form's line editor (all three on the settings
    // editor's buffer), and the marker lane's flag editor (architect
    // 2026-07-28) and iteration bound editor. The modal contract is stated once
    // at the definition; it returns true for every key — NO HATCH:
    // the on_key gate admits the editor's own keys and the
    // completion's Tab alone, so nothing reaches it to fall through.
    // `autocomplete` is the bare-Tab hook, passed by the SETTINGS editor and
    // the FLAG editor and returning whether it ADVANCED the buffer; the Tab is
    // consumed either way, one that completes nothing silent (THE ONE
    // AUTOCOMPLETE MODEL, architect 2026-08-13 / 2026-11-20, stated in full at
    // the definition). The BPM field, the trim preset's name and the
    // iteration bound editor have nothing to complete and pass an empty hook;
    // under them bare Tab never arrives at all, the keyboard's Tab greyed and
    // the on_key gate dropping it (onscreen_keyboard::tab_key_live, architect
    // 2026-11-21), so the route calls the hook with no null check. The other
    // hooks are called unmodified: commit and
    // cancel are the per-editor bodies, and `repaint` is the
    // editor's own damage for a text change — the line editors
    // pass `invalidate_dialog_editor_box` (the value sub-page's entry's box,
    // viewport.h owning the rule; the whole modal area stays
    // the opens', closes' and geometry changes' damage), the flag editor the
    // top strip. `repaint` is
    // invoked UNCONDITIONALLY on every consumed key, so an empty std::function
    // there would throw; the route carries no null check for any hook
    // deliberately (a hook missing where its key arrives is a program bug,
    // not a runtime condition to guard).
    // NO CLOSE HOOK: the window manager's close is the quit road under an
    // editor, and the CLOSE ROAD tears the editor down (GuiPrompt::request_close,
    // through close_modal_editors_no_commit) — one statement of what closes
    // before the quit question.
    bool route_modal_editor_key(text_editor::State& ed, GuiKey key,
                                GuiInputState mods,
                                const std::function<bool()>& autocomplete,
                                const std::function<void()>& commit,
                                const std::function<void()>& cancel,
                                const std::function<void()>& repaint);

    // Routes a key to the active top-flag editor. Returns true for every key
    // (on_key then returns): NO HATCH, nothing reaching
    // it to fall through. BOTH kinds this editor state carries take
    // route_modal_editor_key: the FlagPayload flag editor and the IterBound
    // editor — they
    // differ only in their commit/cancel bodies and the flag editor's Tab
    // completion. AHEAD OF THE ROUTE it answers THE EDITOR'S EXTRA KEYS
    // (architect 2026-11-20 / 21): bare Up / Down step the text,
    // the bare pass key toggles the flag editor's text between owner and
    // pass, each rewriting the text and committing nothing (GuiFlagEditor's
    // step_editor_text / toggle_inherit_editor_text). No tail cancels an
    // edit to let an
    // unmatched key through: the gate means no unmatched key arrives.
    bool handle_top_flag_editor_key(GuiKey key, GuiInputState mods);

    // Routes a key to the active settings-prompt editor through
    // route_modal_editor_key, passing GuiSettingsEditor::autocomplete_value as
    // the bare-Tab hook: the value completion is Tab's under the one
    // autocomplete model (architect 2026-08-13; a Tab that did not advance
    // is silent, 2026-11-20). It is also THE
    // EDITOR'S ONE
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
    // session id; the overlay's owner tag says WHICH content stands), the
    // fourth ModalDialogOwner and never an editor: the band is the whole
    // state, the row is one button (2026-08-29: a click on a row is
    // the open act), Cancel under the project picker and the value list and
    // Close under the settings page (a button's word says what leaving does,
    // kModalCancelLabel, app_state.h, architect 2026-10-28) —
    // the trim presets list's row the player's shape instead, the BPM
    // form's Cancel and RENDER and the calibration page's Reset, Cancel and
    // Save in that cluster — and route_picker_key below is its whole
    // key vocabulary, its opener's chords and the tooltip lamp's. SIX CONTENTS — the project picker, the settings
    // page (2026-10-28), the value list (2026-10-25), the page's row for a
    // listed key, the calibration page (2026-11-28), the page's row for
    // `calibration`, the trim presets list (2026-10-28) and the BPM form
    // (2026-10-29):
    //
    //   THE OPEN PROJECT PICKER — Open Project and Ctrl+O, one chord
    //   (is_open_project_key, gui_input.h; on_key's arm dispatches it at the
    //   press, the read-only allowlist admits it because the picker authors
    //   nothing, and the top icon row's Open Project button is that same
    //   chord dispatched through on_key at its lift). It REOPENS IN PLACE:
    //   gui_main's loop rebuilds the object set around the chosen source (the
    //   contract is at main.cpp).
    //     open_project_picker: the opener. Refuses SILENTLY, without
    //       touching playback, while a prompt or a picker stands and during a
    //       load — a prompt veiling everything and being its own answer, a
    //       second picker being what is already on screen. AN EDITOR HAS NO
    //       ARM (2026-10-25): every editor is a modal, whose veil swallows the
    //       top icon row's press and whose gate Ctrl+O, so no road reaches
    //       this body under one. THE RENDER
    //       PLAYER HAS NO ARM AT ALL (2026-09-03): its own router consumes
    //       Ctrl+O in silence, and the top icon row's Open Project button
    //       greys under it, so no road reaches this body from in there — and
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
    //     build_project_picker_rows: THE SESSION'S ONE LIST, built AT THE
    //       OPEN — the folder names under projects_path (the model's own
    //       order and its own membership, project_model.h: the enumeration
    //       already drops every name the device config cannot carry) filtered
    //       here by the model (resolve_project), so a row that would refuse at
    //       its open is not a row: an invalid folder simply does not show
    //       (architect 2026-08-28). Never
    //       kept fresh (a project that appears or vanishes while the picker
    //       stands shows at the next open), no `..` row and no folder inside
    //       a project — a project is a leaf here. The band opens on the
    //       CURRENT project's row, centered in the band
    //       (folder_overlay::scroll_row_centered, 2026-10-26).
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
    //
    //   THE SETTINGS PAGE (architect 2026-10-28, on the glass: the list
    //   "yes", the roster the editor's table, "plain press only. retire long
    //   press"; no title rows, 2026-11-22) — the
    //   Settings button and bare `;`, one chord (the button's plain press
    //   dispatches it at the lift; it admits no modifier, and Shift+; binds
    //   nothing). It authors nothing itself — its rows open the editor,
    //   whose commit arms carry the locks per key — so the read-only
    //   allowlist admits `;` and the iteration lock inherits it; the `h`
    //   view refuses it.
    //     open_settings_page: the opener, open_project_picker's own guards
    //       (a prompt, a standing picker, a load) and its modal stop, seated
    //       on `seat_key`'s row (build_settings_page_rows): none from `;`
    //       and the Settings key — no row lit — the editor's open key from
    //       the line editor's return (handle_settings_editor_key).
    //     build_settings_page_rows: kSettingsEditorKeys exactly (settings_
    //       editor.h), the device keys first and then the piece rows
    //       (kSettingsPagePieceKeys, with
    //       `scale` and `bpm` shown as DISABLED rows, architect
    //       2026-10-29, and `calibration`'s DISABLED while true colors is
    //       off, settings_calibration_row_inert); each key a row wearing SETUP's gear whose text is the line
    //       the editor would open with, `key=value`
    //       (GuiSettingsEditor::setting_line), Plain for an editable key,
    //       each disabled row inert
    //       (folder_overlay::row_is_inert). THE SEAT is
    //       `seat_key`'s row, centered as far as the listing's ends allow
    //       (scroll_row_centered) — a value list's or the line editor's
    //       return seating the key it showed; with no seat key — `;` and the
    //       Settings key — NO ROW LIT, the listing at its top (a row is lit
    //       only where it reflects something, folder_overlay.h's head,
    //       architect 2026-11-27).
    //     settings_page_commit: THE OPEN ACT on row `index` — the row's tap,
    //       its one road, where A ROW PICKS ITS DOOR (THE THREE KINDS,
    //       settings_editor.h's head): on the row of a key with a value list
    //       (settings_key_has_value_list, settings_editor.h) THAT KEY'S VALUE
    //       LIST is swapped in, in place, under the same picker session
    //       (build_value_list_rows), a sub-page returning here; on
    //       `calibration`'s row (settings_key_has_calibration_page) THE
    //       CALIBRATION PAGE the same way (open_calibration_page); on every
    //       other row close_picker and
    //       then GuiSettingsEditor::open prefilled with the row's line,
    //       selected whole, the caret at its end — the overlay and the
    //       keyboard never both
    //       stand, so the page closes before the editor opens, and the
    //       editor's Enter and Esc reopen it on the row's key, the editor a
    //       sub-page too (architect 2026-10-28,
    //       handle_settings_editor_key). An inert row opens nothing.
    //
    //   THE VALUE LIST (architect 2026-10-25: "maybe a drop
    //   down would make it quicker, because I don't like having to type it
    //   in every time" — "brief it as a scrolling list", "Yes"; the four
    //   keys of kSettingsValueListKeys in the same shape: `true_colors`,
    //   `waveform_grow`, `noise` and `noise_crossfade_s`)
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
    //       the key's value as written, `on`, `4`; the key recorded on the overlay (`value_key`); the band
    //       opens on the LIVE value's row, centered in the band
    //       (folder_overlay::scroll_row_centered, 2026-10-26).
    //     value_list_commit: THE OPEN ACT on row `index` — the row's tap,
    //       its one road: the row's value committed through the typed
    //       line's one body (GuiSettingsEditor::apply_device_setting — the
    //       grammar, the live apply, the write, its failure card the typed
    //       road's), then return_to_settings_page — no card on success, the
    //       change being the answer; the live row commits nothing and returns
    //       the same.
    //     return_to_settings_page: A SUB-PAGE'S RETURN, one body for the
    //       list's two roads — Cancel and the commit's tail — and the
    //       calibration page's two — Cancel and Save: the page's rows
    //       rebuilt under the SAME picker session (no new session, no modal
    //       stop), seated on the sub-page's key's row (build_settings_page_rows),
    //       its line the key's value as it now stands. A no-op unless a
    //       value list or the calibration page stands.
    //
    //   THE CALIBRATION PAGE (architect 2026-11-28: "Couldn't we just extend
    //   the precedent to a new type of page for calibration and tuning, with
    //   sliders, so I can visually tune and it actually updates the colors
    //   live"; calibration_page.h, the page's owner) — THE SETTINGS PAGE'S
    //   ROW'S CONTENT for `calibration`, its one road, A SUB-PAGE OF THE
    //   SETTINGS PAGE as the value list is, A PANEL OVER THE CANVAS'S LOWER
    //   HALF, the main page a picture above it: eleven sliders in two
    //   columns (the key's numbers, calibration_page::kSliderWords), no
    //   rows, no swatch, its
    //   controls row Reset, Cancel and Save (AppState::CalibrationButtonAct;
    //   the faces calibration_button_enabled). Its working value and the
    //   invariant every road off it keeps are
    //   AppState::FolderOverlay::calibration's.
    //     open_calibration_page: the page swapped in under the same picker
    //       session, its eleven numbers the key's, the whole window damaged.
    //     calibration_page_set: ONE SLIDER'S STEP to `value` (the slider's
    //       grab, input_pointer.cpp: its press and every motion) — a value
    //       equal to the one standing does nothing; otherwise the page state
    //       takes it, the slider's cell and the controls row are damaged and
    //       the whole interface is retuned at once (apply_calibration).
    //     calibration_page_reset: RESET — the eleven to 0, live, nothing
    //       saved, the page standing.
    //     calibration_page_cancel: CANCEL — the key's value applied back and
    //       return_to_settings_page on the `calibration` row.
    //     calibration_page_save: SAVE — the one key written with the eleven
    //       through GuiSettingsEditor::apply_device_setting, then
    //       return_to_settings_page on that row, lit.
    //
    //   THE TRIM PRESETS LIST (architect 2026-10-28) — the TRIM key and bare
    //   `t`, one chord
    //   (the key's plain press dispatches it at the lift; no modifier). The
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
    //   Delete, Render and Close (architect 2026-11-25;
    //   AppState::TrimPresetsButtonAct; the faces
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
    //       (its press-and-lift), the one road to it: its pair written as
    //       BOTH bounds of the active tab's
    //       LIVE trim and the trim family's one commit tail run once
    //       (commit_trim_mutation — the crossed/equal reset, the waveform's
    //       damage, the preview trigger, TRIM put out; the playhead
    //       untouched) with the setter's deselect. The pair the tab already
    //       holds is the store's own no-op. THEN THE PRESET IS FRAMED
    //       (2026-10-28), on the no-op arm too:
    //       the trim bar's double tap's and Shift+0's one framer,
    //       run_span_framing_command. THEN THE LIST CLOSES (architect
    //       2026-11-19: "On selecting a trim preset, the overlay
    //       should close."), on the no-op arm too, by the PRESETS key's own
    //       close, close_picker, whose whole-window damage shows the trim and
    //       the framing at once. A member of the trim-write membership at
    //       input_trim.cpp's head.
    //     trim_presets_save_as: SAVE AS, and SAVE's press on an empty list
    //       — the list closes (close_picker: the
    //       overlay and the on-screen keyboard never both stand) and THE NAME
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
    //       A greyed face's act is silent; a face painted live whose act has
    //       gone dead inside that frame — an empty list, or no row lit —
    //       cards "There is no preset to delete" / "No preset is selected",
    //       the render player's own refusals one surface over.
    //     trim_presets_render: RENDER (architect 2026-11-25: "Add 'render'
    //       button to presets page with long press as render all. New render
    //       folder category ... A new render all always creates a new
    //       folder"). The plain press (`all` false) renders THE HIGHLIGHTED
    //       PRESET: the miscellaneous render's request exactly — the live
    //       stores, the authoring snapshot, the shared resources — but for
    //       THE TRIM, THE PRESET'S PAIR in the request and in the snapshot
    //       (so the cell's `.settings` records it), NEVER IN THE STORE: the
    //       current trim, the tabs' trims, the undo history, the trim bar and
    //       TRIM are untouched. Its cell is `<n + 1>_<name>.wav`, the
    //       folder's next number and the preset's name (the cell naming at
    //       the definition), in the newest folder when that is a presets
    //       folder, else a new `<N>_presets/` (allocate_trim_preset_cell),
    //       the folder and the number late-bound at the pump on the busy
    //       road; no cell is overwritten. THE HOLD (`all` true) is RENDER
    //       ALL: every preset, one cell each in the list's order numbered
    //       from 1, into a NEW presets folder through the batch runner
    //       (start_render_batch: the progress page, its Cancel, the player at
    //       the end). The face's terms (trim_presets_button_enabled) are
    //       asked again; the plain press WITH NO ROW LIT, the key live for
    //       Render All, cards "No preset is selected" and does nothing else
    //       (architect 2026-11-27; the rule at the face's declaration); a
    //       preset whose name is no file name
    //       (trim_preset_file_name_refusal) is refused on a card that says
    //       to rename it, the list standing, and Render All skips it with
    //       the same card (or one counting several), running the rest — with
    //       none to run nothing is dispatched and the list stands. A folder
    //       the press cannot create cards and leaves the list standing.
    //       Otherwise THE LIST CLOSES AT THE DISPATCH (close_picker), before
    //       a batch's progress page; a running render is killed and the
    //       command parked, newest wins (kill_running_render_and_park).
    //
    //   THE BPM FORM (architect 2026-10-29: "since
    //   settings has a multiline page, we should make bpm a form like
    //   settings. then we make @ and [] not necessary") — the BPM key and
    //   Ctrl+B, past the sweep's ten-arm ladder and enter_bpm_mode (the
    //   Ctrl+B arm, input_key_dispatch.cpp). THE SETTINGS PAGE'S SHAPE:
    //   three Plain rows, no title row, `beats=`, `low=` and
    //   `high=` with the value each holds — BLANK at every open, the mode's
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
    //       one road: the form closes (close_picker, the mode STANDING — the
    //       overlay and the on-screen keyboard never both stand) and THE
    //       LINE EDITOR opens PREFILLED with the row's VALUE alone, no label
    //       (architect 2026-11-19, 2026-11-20 and 2026-11-22), selected
    //       whole, the caret at its end, on the line editor's buffer
    //       (text_editor::Kind::BpmField, `target` the field). Its commit is
    //       GuiFlagEditor::commit_bpm_field; its Enter and Esc return to the
    //       form seated on that row (handle_settings_editor_key's hook).
    //     bpm_form_render: RENDER (the button): with the face
    //       live (bpm_form_button_enabled) the derived-value bracket gate
    //       runs (GuiFlagEditor::bpm_sweep_bracket_admits, a refusal carding
    //       with the form standing); past it the form closes (close_picker)
    //       and the sweep is dispatched (render_bpm_sweep, which takes the
    //       mode down on its success; its bail takes it down here).
    //     close_bpm_form: Cancel and Ctrl+B (the BPM key's lift) under
    //       the form — the one close body, then exit_bpm_mode.
    //
    //   THE PICKER'S SHARED MACHINERY:
    //     picker_set_highlight / picker_move_highlight: the widget's two
    //       highlight mechanics (folder_overlay.h) with the picker's damage —
    //       the row click's first half (folder_overlay_highlight_row's picker
    //       arm) and the trim presets list's highlight pair's walk.
    //     close_picker: THE ONE CLOSE BODY — the one button
    //       under the project picker (Cancel) and the settings page (Close;
    //       under a value list and the calibration page Cancel returns to
    //       the page, return_to_settings_page), Ctrl+O
    //       (the Open Project key's lift) under the project picker,
    //       `;` (the Settings key's lift) under the settings page and its
    //       two sub-pages — under the calibration page applying the key's
    //       value back first (its invariant) — the
    //       platform's close road (GuiPrompt::request_close, at its head
    //       beside the player's close, on the exit road alone), the page's
    //       row open ahead of its editor, the trim presets list's Close,
    //       `t` (the PRESETS key's lift), a row's apply after its framing
    //       (trim_presets_apply, architect 2026-11-19), Save As and
    //       Rename ahead of their name editor and Render ahead of its
    //       dispatch,
    //       the BPM form's close_bpm_form, its row open ahead of its line
    //       editor and its RENDER ahead of the sweep, and the
    //       same-project no-op all pass through it (a reopen ends the
    //       session with the picker standing, and the picker with it); the
    //       overlay leaves with
    //       it (the reset restores Owner::None, which IS the band's standing
    //       predicate answering false). A no-op when no picker stands.
    //     route_picker_key: THE WHOLE KEY VOCABULARY while a picker stands,
    //       in the render player's router's shape and at its rank in on_key
    //       (under the prompt gate, above every ordinary dispatch), and it is
    //       THE CONTENT'S OPENER CHORDS AND THE TOOLTIP LAMP'S (architect
    //       2026-10-30: no keyboard stands under a picker, and the roster
    //       lifts its veil admits are the opener's and the tooltip lamp's;
    //       2026-10-25, the opener key the way out; 2026-11-10, "tips should
    //       remain open in all situations": bare backslash toggles the lamp
    //       under every content, set_show_tooltips, the picker standing):
    //       under the project picker Ctrl+O closes and Ctrl+Alt+O (the Open Project
    //       key's long press) runs Revert (revert_project, its question
    //       standing over the picker), under the settings page and its two
    //       sub-pages `;` closes the whole panel, under the trim presets list `t`
    //       closes it, under the BPM form Ctrl+B closes it and the mode
    //       (close_bpm_form, as its Cancel does). EVERY OTHER KEY IS
    //       CONSUMED. The picker's other acts are its rows' taps and its
    //       controls row's buttons.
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
    // line and its Tab completion stand unchanged, and both roads commit
    // through the one body (GuiSettingsEditor::apply_device_setting), so
    // they cannot drift. THE SETTINGS PAGE IS NO SECOND ROAD: its rows open
    // the one editor, a value list or the calibration page, the
    // `calibration` key's one door.
    void open_project_picker();
    void build_project_picker_rows();
    void open_project_commit(int index);
    void open_settings_page(std::string_view seat_key);
    void build_settings_page_rows(std::string_view seat_key);
    void settings_page_commit(int index);
    void build_value_list_rows(const std::string& key);
    void value_list_commit(int index);
    void return_to_settings_page(std::string seat_key);
    void open_calibration_page();
    void calibration_page_set(int slider, int value);
    void calibration_page_reset();
    void calibration_page_cancel();
    void calibration_page_save();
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
    // `h` view (the three allowlists admit is_revert_project_key);
    // unreachable under the render player, whose router consumes the chord.
    // UNDER THE PICKER IT RUNS (architect 2026-10-25): the picker's router
    // answers Ctrl+Alt+O with this body, and the question stands over the
    // picker as the pick's does — the overlay under its own question, Cancel
    // returning to it. THE ICON ROW'S OPEN PROJECT BUTTON
    // reaches it too, by its shifted press (architect 2026-10-07: the lift
    // dispatches this chord, finish_chrome_press_release), its face the plain
    // act's, so these refusals card from that road as from the key — under
    // the picker as well, where the key stays live and lit.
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
    // so its readers (the veil, the cursor, the hover walk, the chrome
    // release's re-ask, the touch region begin, the stash's live owner) say
    // what they mean, exactly as render_player_active below does.
    bool picker_active() const { return app.picker.active; }

    // AFTER A PEN LIFT NO FACE HOVERS UNTIL THE PEN MOVES (architect
    // 2026-10-09, every hover face; 2026-11-18, on Arc's hover: "Look at the
    // testing that was done
    // before. I think that still holds up" — "the old measure ments shuold
    // count mostly for how far the pen is form the screen whne the hover is
    // considered 'on' and how far whne it iis considerd realsed"). The pen's
    // lift keeps the pointer where it lifted (the rule at
    // platform_android.cpp's hover arm), and the S Pen's hover point then
    // DRIFTS along the pen's axis as the tip rises (the measurement at
    // kPenHotRearmPx), so a face that followed the hover at once blinks —
    // the tapped key lit by hover, then dark, or its neighbor lit ("as soon
    // as I lift it blinks bright, then goes back to being dark, sunken").
    // While this latch stands — THE ONE PREDICATE, pen_hot_latch_holds(),
    // read by the hover's one gate (hover_admitted) — EVERY FACE ANSWERS NO
    // HOVER (the trim bar's frozen answer the one exception, the inventory
    // below): the key the pen tapped goes toward its resting or lit face
    // FROM THE LIFT ON, the new state right after the tap (architect
    // 2026-10-07: "withholding the color change until the pen moves away
    // makes it too slow"; the going itself Arc's 200 ms fade out of the
    // accent, or nothing where the act lit the key, architect 2026-11-20;
    // AppState::FaceFades), and nothing else lights, until the pen
    // has moved the rearm distance from its first hover report, or left and
    // come back.
    // THE INVENTORY — EVERY FACE THE PRODUCT LIGHTS BY HOVER (AND THE TWO
    // HOVER LOOKS THAT ARE NO FACE, THE TRIM BAR'S AND THE WAVEFORM'S HOVER
    // LINE), ITS ONE
    // STATEMENT (against AppState::FaceFades' six surfaces, Arc's hover;
    // every other site points here). Each but the
    // list row and the marker's face (their own terms, below) wears Arc's
    // hover face, faded in and out over
    // Arc's 200 ms, while the pen hovers it AT REST — enabled, not lit, not
    // pressed, not dead under a veil, the barrel not held (the look
    // materials.h's THE HOVER; the state, the gate, the fade and the damage
    // AppState::FaceFades, one owner; the walk walk_hover_face):
    //   * THE KEYS OF BOTH ICON ROWS — the roster's linked buttons, each
    //     chord key's box (the bottom left's
    //     timestamp is plain text, presses nothing and lights nothing,
    //     architect 2026-11-20), each
    //     group's seams with them (AppState::FaceFades' THE SEAMS);
    //   * NOISE'S ENTRY (architect 2026-11-24), a roster face too — its fill
    //     alone, `key_hover_face` over the entry's own, the ring, the number
    //     and the level line unchanged (paint_level_case) — on its press's
    //     own hit and painted enabled bit (arm_level_case_press), no seam;
    //   * THE DIALOG STASH'S BUTTONS — every controls row's keys and word
    //     buttons (the render player's, the score viewer's, the trim presets
    //     list's, the BPM form's, the picker's one word, a question's
    //     answers, the progress page's Cancel);
    //   * THE ON-SCREEN KEYBOARD'S KEYS;
    //   * THE SCRUB'S KNOB, the render player's and the score viewer's;
    //   * THE LIST ROW'S HOVER (architect 2026-11-21: "I'd like to
    //     add hover"; Arc's own `row.activatable:hover`, 3 % white, the same
    //     day: "I prefer to go more truthful. It just needs to be very
    //     subtle."): A
    //     LIST'S RESTING ROW A TAP WOULD ACT ON — every list of the folder
    //     overlay (the render player's, the project picker's, the settings
    //     page's, a value list's, the trim presets', the BPM form's), never
    //     a Disabled row, the head pad or the empty view
    //     under a short list, never the lit row (the highlight, a row under
    //     press), only while its list is the live surface (no question's
    //     page, progress page or editor in its place) — wears
    //     `list_hover_face` across the view's width, IN AT ONCE AND OUT
    //     OVER ARC'S 150 ms ROW TRANSITION (not the buttons' 200 ms:
    //     AppState::FaceFades' THE LIST ROW'S HOVER; the look at
    //     paint_handler.cpp's THE LIST VIEW). A drag scroll (a contact down)
    //     shows none, and after its lift this latch holds as for a key.
    //   * THE MARKER'S FACE, THE LANES' ONE (architect 2026-11-21:
    //     "The markers could get a hover action"; AppState::FaceFades' THE
    //     MARKER'S FACE, the gate, the key, the fade and the damage):
    //     A MARKER'S CUE a tap at the pen's real place would act on — the
    //     press's own hit, its chip's hit extent or its label's box
    //     (hit_test_flag's walk), the rightmost on top; enabled or disabled,
    //     selected or not, struck or not, a live column's marker or an `h`
    //     view item — its chip and its label's ink toward their hover tones
    //     (resolve_flag_face's table: a disabled marker its own pair, a grey
    //     chip and a dimmer label), on the keys' 200 ms both ways, the
    //     walk's one hit for it and for the hover line
    //     (plain_lane_press_at). The main page's gate
    //     (hover_admitted_on_main_page); no marker
    //     hovers under the barrel, and after a lift on one this latch holds
    //     as for a key. THE PLAYHEAD'S TRIANGLE IS NO FACE (architect
    //     2026-11-21: "very hard to see ... very hard to stably
    //     trigger"): over it the hover line stands, as a tap there places
    //     the playhead.
    //   THE TRIM BAR hovers too, NOT ONE OF THESE FADING FACES: its own
    //   walk and its own one-value state (walk_trim_bar_hover, run inside
    //   walk_hover_face; AppState::TrimBarHover; architect 2026-11-20), on
    //   the main page's form of the same gate
    //   (hover_admitted_on_main_page) plus the bar's own terms (its stash,
    //   not the `h` view, not the barrel), AT
    //   ONCE, WITH NO FADE (Arc's scrollbar slider has no transition): the
    //   part under the pen — an end's grab zone or the body between them —
    //   and both caps change (render.h's trim_bar_tones: the hovered body
    //   `trim_span_hover_face` under two caps in the text tone, a hovered
    //   end's cap that tone and the other cap the text tone). UNDER THIS
    //   LATCH ITS ANSWER IS FROZEN rather than none — the one exception to
    //   "every face answers no hover": AFTER THE BAR'S OWN GRAB LIFTS ON THE
    //   PART IT HELD, that part reads as hovered from the first frame after
    //   the lift (AppState::TrimBarHover's `lifted`, written by the lift's
    //   release; the arm leaves the answer pending with the lift's exact
    //   place, and the trim painter's publishing pass of that frame resolves
    //   it on the zones it publishes — the stash at the arm is still the
    //   one painted before the drag's last motion, `lift_pending`) — an
    //   end: that cap the hover tone, the other cap the text tone; the
    //   body: the body the hover tone, both caps the text tone — or none
    //   after a grab lifted off the part it held (run on past a wall onto an
    //   end's zone, past the partner, on the ruler) and after any other
    //   lift, and the walk keeps that answer, pending or resolved, never
    //   re-reading the pen's place, while
    //   trim_bar_frozen_part_kept holds (the pen in range with no
    //   contact, no veil or card there, audio and no live drag, and the
    //   bar's own terms), until the pen rearms or leaves; so the
    //   caps do not blink at the lift.
    //   THE WAVEFORM'S HOVER LINE shows too, NOT A FACE EITHER (architect
    //   2026-11-21: "the waveform itself could ... show where the
    //   cursor would be if I tapped or if I zoomed"): its own walk and its
    //   own one-value state (walk_hover_line, run inside walk_hover_face and
    //   again ahead of every frame; AppState::HoverLine), the look, the place
    //   rule and the damage at render.h's render_hover_line. A one-U line in
    //   `hover_line` down the canvas alone, WITH ITS TRIANGLE IN THE RULER
    //   (the playhead head's drawing in the line's tone; architect
    //   2026-11-21: "for symmetry"), at the exact place the
    //   playhead would land WHEREVER A TAP AT THE PEN'S PLACE WOULD MOVE THE
    //   PLAYHEAD — the pen over the waveform, over the ruler (the
    //   playhead's triangle included), over the marker lane where no marker
    //   is hit (the marker's face's one hit: where a marker hovers no line
    //   stands) — AT ONCE,
    //   WITH NO FADE, under the pointer's half of the gate LESS THE BARREL
    //   (pen_hovers_unlatched: this latch holds it like every hover, NO
    //   FROZEN ANSWER — "it should wait to prevent every lift turning into a
    //   hover blip"), the main page taking a press there and the zoom's
    //   seat not standing; THE BARREL'S ONE EXCEPTION
    //   (pointer_barrel_held_): with it held the line shows over the
    //   waveform alone, where the zoom would anchor, with no triangle
    //   (architect 2026-11-21: "no triangle hover while barrel is held").
    //   NOTHING ELSE LIGHTS BY HOVER: NOISE's level line and number, the
    //   value sub-page's field, the title bar's two lamps, a marker's stem,
    //   the time labels, the title bar; a
    //   notification card's hover banks its clock and paints nothing
    //   (GuiNotifications::set_hover).
    // THE HOVER STATE ITSELF STAYS LIVE under the latch: the pointer's
    // coordinates, the tooltip's wait (the roster walk still names the
    // button whose column holds the pointer to note_tooltip_hover, so a hint
    // ripens exactly as without the latch, the tapped button's own after
    // its wait — AppState::RedesignTooltip), the press claims and the
    // lift's act all read the live pointer against the painted picture as
    // ever (ON SCREEN IS AS PAINTED), so a press after the lift is
    // unaffected.
    // THE TOUCH-DOWN IS NOT THE LATCH'S: it stands only after a lift. THE
    // PEN'S HOVER END BEFORE A TIP DOWN DARKENS NOTHING A FRAME COULD SHOW
    // (architect 2026-10-10, a hovered face blinking under his S Pen's
    // touch-down): the platform sends a HOVER_EXIT just
    // before every tip DOWN, in a delivery of its own, within one
    // millisecond of the DOWN on his glass (traced 2026-10-10, six taps; the
    // figures at THE POINTER LEAVE'S THREE FIRES, input_core.h), so a frame
    // may paint between the two. That leave starts the hovered face's
    // fade-out as every leave does, and a millisecond of Arc's 200 ms is
    // under one painted level; the DOWN's press arm then turns the face
    // toward the accent from the value it holds over Arc's 50 ms
    // (press_face; architect 2026-11-20), with no dip. The trim
    // bar, with no fade, holds its hovered part across that leave instead
    // (AppState::TrimBarHover's `leave_ms`).
    // A TIMER WOULD NOT DO: expiring with the pen still hovering in place, it
    // would light the very face it withheld; the latch is a DISTANCE.
    //   ARMED only by the Android backend's pen lift off an empty glass
    //   (GuiPlatform::set_pen_lift_hook) — never by a finger (it never
    //   hovers), so the finger is untouched. IT ARMS AFTER THE LIFT'S OWN DELIVERY
    //   (architect 2026-10-08): the release and the restore motion at the
    //   lift run first, unlatched — that motion's hover walk may name the
    //   key under the pen, a fade no clock step has advanced — and the arm
    //   then re-walks (arm_pen_hot_latch: the tooltip's roster walk and the
    //   hover's, which answers none and ends that fade without a trace)
    //   before any
    //   frame paints; so no motion of the lift's own ever reaches the latch,
    //   and the first one that does is the pen's first hover report.
    //   ANCHORED AT THE FIRST HOVER REPORT, NOT AT THE LIFT (architect
    //   2026-10-08): the S Pen's hover coordinates are the hover sensor's,
    //   not the contact's, so the latch compares hover against hover. The
    //   first motion on_motion meets while the latch is armed and unanchored
    //   SETS the anchor and clears nothing; every later motion compares
    //   against it. Traced on his glass (2026-10-08, four taps): that first
    //   report lands on the lift point itself (+0,+0, once +0,-1); the blink
    //   he saw was the hover point's DRIFT as the tip rises, ~200 ms
    //   after the lift — the distance's measurement is at kPenHotRearmPx.
    //   CLEARED (a) by a motion at least kPenHotRearmPx from the anchor,
    //   Chebyshev, the drag gate's own metric (on_motion's prologue) — the
    //   same motion's hover walk then answers as usual, the face under the
    //   pen fading in; (b) by every leave (the pointer-leave
    //   hook, main.cpp): a HOVER_EXIT, focus loss —
    //   and THE NEXT DOWN, which is one of them: the latch stands only while
    //   the pen's hover does, and every first down ends that hover through
    //   its leave (end_pen_hover).
    // THE LATCH IS THE POINTER'S, NOT A SURFACE'S: it holds every hover
    // face alike, the keys', the dialogs', the keyboard's, the knob's, the
    // list rows' and the markers' (and the hover line with its triangle).
    // THE LIFT'S OWN PIXEL IS NOT KEPT (2026-10-08): the anchor is the
    // hover's, so the hook carries no coordinates and the latch none of
    // the contact's.
    struct PenHotLatch {
        bool armed    = false;
        bool anchored = false;  // set by the first hover report after the arm
        double x      = 0.0;    // the anchor: the first hover report's real place
        double y      = 0.0;
    };
    PenHotLatch pen_hot_latch_;
    // THE ONE PREDICATE (the rule above; its reader the hover's gate,
    // hover_admitted, and the trim bar's walk, whose answer it freezes):
    // the pen has lifted and not yet rearmed.
    bool pen_hot_latch_holds() const { return pen_hot_latch_.armed; }
    // THE BARREL AS THE LAST POINTER MOTION DELIVERED IT (the core's ctrl
    // bit, GuiInputCore::set_ctrl: the S Pen's side button, sampled before
    // the hover report that carried it): written at on_motion's head beside
    // the tooltip's held bit, read by the hover's three gates, on every
    // motion and on every tick:
    //   * THE FACES' (hover_admitted): NO FACE HOVERS WHILE THE BARREL IS
    //     HELD. A hover face says a press there would act, and a press
    //     carrying the barrel is a consumed no-op on every surface that
    //     hovers (the icon rows' modifier gate chrome_band_modifiers_refused,
    //     the on-screen keyboard's claim, both scrubs' claims, every dialog
    //     arm: "a barrel press on a key is a consumed no-op", architect
    //     2026-11-08; architect 2026-11-20: "good").
    //   * THE TRIM BAR'S (trim_bar_takes_grab): with the barrel held a
    //     press on the bar is the bound-set click, not the grab, so the bar
    //     shows no hover and no caps (architect 2026-11-20) — its
    //     own term, which its frozen answer under the pen latch and its
    //     leave's held clear (AppState::TrimBarHover's `leave_ms`) re-ask.
    //   * THE WAVEFORM'S HOVER LINE'S (walk_hover_line), THE ONE EXCEPTION
    //     TO "NOTHING HOVERS UNDER THE BARREL" (architect 2026-11-21:
    //     "isn't the barrel only used for zoom? So the hover with the
    //     barrel would only work in the place where the barrel works"): with
    //     the barrel held the line shows OVER THE WAVEFORM ALONE — where a
    //     tip-down seats the one-finger zoom — at the place the zoom anchor's
    //     stem would take (zoom_anchor_seat_at, app_state.h), so the white
    //     stem replaces it in place when the zoom starts; over the ruler and
    //     the marker lane it hides the line as it hides every hover.
    // THE BIT IS THE LAST MOTION'S, NOT THE BUTTON'S, and lags it in one
    // case that shows: A BARREL EDGE WITH THE PEN HOVERING — the
    // platform sets the core's bit and delivers no motion for the edge
    // itself (platform_android.cpp's BUTTON_PRESS / BUTTON_RELEASE arm) —
    // so the hovered face stays, or stays away, until the pen's next hover
    // report, which the walk then answers: the face fades out, or in, from
    // that report. Where else it is old nothing reads it to a yes: after a
    // leave (the platform drops the button at a hover exit with no motion)
    // the in-window bit refuses first and the return's own motion rewrites
    // this one ahead of its walk — save the trim bar's held clear, which
    // with the pointer out re-asks it for at most kTrimBarLeaveHoldMs and
    // so keeps, at most that long, the part the last report in range
    // answered under that same bit; at the pen latch's arm and through its
    // hold (the lift's restore motion wrote the stroke's last bit) the
    // latch refuses first; a finger's motions carry the held button.
    bool pointer_barrel_held_ = false;
    // THE RE-ARM DISTANCE, 18 U (architect 2026-10-08, on measured data; in
    // U, architect 2026-11-05): 36 device px on the tablet at
    // 200 %, 18 at 100 %, converted through scaled_px at the compare and
    // MEASURED FROM THE ANCHOR, the
    // pen's first hover report after the lift (the rule at pen_hot_latch_).
    // THE MEASUREMENT (his four deliberate taps, traced off logcat,
    // 2026-10-08): the first hover report lands on the lift point, and then,
    // with his hand still, the hover point DRIFTS as the reported distance
    // above the glass rises from 0 to ~75 — sliding along the pen's axis by
    // up to ~30 device px (one tap: (1639,187) to (1635,159) at d=76), then
    // settling ~15 px off the tap point as d levels at ~30-40. Every tap
    // crossed a 9 px distance ~200 ms after the lift and the hover face came
    // back: the blink. THE DRIFT IS THE PEN'S GEOMETRY — the hover point slides
    // along the pen's axis as the tip rises — NOT THE HAND. 36 device px sits above
    // that drift (peak ~30, settled ~15) and well below a deliberate move to
    // the neighboring button, a key pitch (a linked group's, the face less
    // its shared seam, 35 U, 70 device px on the tablet, the key 36 U wide
    // — materials.h's key_link_pitch_px): HALF A
    // KEY'S 36 U BOX, so after a tap the tapped key shows no hover until
    // the pen has moved half a key across — by then it is on the neighbor
    // or off the key, or still on it only by a move as deliberate — and a
    // step to the next key always rearms; the on-screen keyboard's keys'
    // pitch (the program key rotated, onscreen_keyboard.h's placement block
    // owns its numbers) is above it too, so a step to the next key rearms there.
    // Authored in U as every chrome length, though the drift is physical:
    // the tablet is the one pen device; 18 U keeps the tablet's 36 device px
    // (the drift numbers above are device px). The blink is the roster's
    // hover face's, Arc's hover (architect 2026-11-20).
    static constexpr double kPenHotRearmPx = 18.0;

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
    // push_undo_both captures — and NOTHING ELSE. Both tab bands stay live, TRIM INCLUDED (trim has no undo;
    // Reset Trim is its recovery), and so do the S/T bit, the W/P bit, the A/B
    // tab, the camera, the hold posture, the follow lamp and projects_repo — and gui_scale is outside the question
    // entirely, an entry's sidecar not carrying it at all. A recipe is a set of markers and an engine block; where
    // the user is standing when he loads one is his own. Undo/redo and the `h`
    // view are how he then inspects what the load changed.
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
    // assign the engine block, take the store-change basis reset, clamp
    // the live playhead and viewport into the possibly-changed domain, and run
    // the coincidence auto-select and the sync/invalidate/trigger tail. Each
    // caller keeps its own tail after it (the tmp/ wipe, the
    // stderr line, the full-window invalidate).
    void apply_recipe_in_place(
        std::vector<GuiWarpMarker> warp,
        std::vector<GuiPhaseResetMarker> phase_resets,
        const EngineSettings& engine);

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
    // Gated on the mode standing: the sidecar base name is the session's.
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
    // — the trim-mutation playback stop and the deselect — and leaves the
    // shared commit tail to the release (commit_region_sweep), the endcap
    // drag's own timing; it writes no playhead (the rule at the head of
    // input_trim.cpp). IT ENFORCES NO
    // WIDTH: the ordered pair is written as the two ends describe it, walls
    // apart, and a COINCIDENT stroke is cleared to the whole song by the
    // release's auto_clear_crossed_trim — the endcap drag's escape, shared
    // rather than copied.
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
    // handle_trim_clear_both. A trim MAXIMIZER, not a setter: it does NOT
    // deselect. It is also THE RECOVERY ROUTE — trim has no undo, and this is
    // the keyboard's way back to the whole song, the pointer's and the finger's being a bound dragged onto its
    // partner.
    void handle_trim_maximize();

    // Write the FULL window [0, total-1]. Silent no-op when the window is
    // ALREADY full (an identity guard — an already-maximized Reset Trim stops
    // nothing, repaints nothing and triggers nothing). The caller is handle_trim_maximize.
    void handle_trim_clear_both();

    // Field-reset core shared by handle_trim_clear_both (the Shift+T maximizer)
    // and the crossed-commit reset below: write the canonical full pair for the
    // loaded source through the one seeding owner, full_trim_window
    // (app_state.h). No invalidation and no trigger — callers own their repaint
    // tail. One implementation so the two can never drift.
    void reset_trim_to_full_window();

    // Crossed/equal trim cannot REST (ruling comment at the definition): when
    // end_frame <= begin_frame — exact integer compare — at a trim COMMIT, RESET
    // both bounds to the song edges (the endcaps jump there, and the reset
    // says so on one card raised here, this being
    // the one owner every former reaches). Recognizes the already-full window first, so the one-frame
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
    // input_trim.cpp), and this member is their one spelling. FOUR
    // CALLERS — the SWEEP's release (commit_region_sweep, input_pointer.cpp),
    // the drag release (commit_trim_drag) and the bound-set click
    // (set_trim_bound_at_click), the last two in
    // input_trim.cpp, and
    // the trim presets list's apply (trim_presets_apply,
    // input_key_dispatch.cpp, both bounds at once).
    // Callers own everything around it: their refusals, the playback stop and
    // the setter's deselect, which differ per route by
    // ruling. ONE DELIBERATE NON-CALLER, a different tail by design:
    // handle_trim_clear_both (the Shift+T maximizer resets rather than
    // auto-clears — a non-setter), which spells its own reset, repaint,
    // trigger and the TRIM lamp's put-out.
    void commit_trim_mutation();

    // Plain trim-bar press routing — the PLAIN press's route into a trim
    // drag, and ONE OF TWO (the
    // other is set_trim_bound_at_click_then_arm_drag, run at the bound set's
    // threshold CROSSING, which arms the same
    // single-bound pending on the bound it has just written; bounds are
    // grabbed by the trim bar's ENDCAPS / its inter-cap bridge only, the
    // waveform carrying no trim grab). Arms a PendingTrimDrag (the
    // pending+threshold pattern): the
    // press CLAIMS the cap/bridge geometry, but the trim-drag machinery begins
    // only once the pointer crosses grab_moved_threshold_px(). A full ordered pair
    // always rests (2026-07-30), so the claim is purely
    // GEOMETRIC. Returns true iff the press landed on trim
    // geometry (an endcap-rect single hit, or the trim bar lane's inter-cap
    // bridge span). The trim lane's one caller CONSUMES the press either way —
    // a false return is the lane's consumed-nothing click (nothing below the
    // lane ever sees the press), never a fall-through.
    // Read-only refuses nowhere on this route
    // (2026-08-07). Trim drags are SETTERS, so they DESELECT
    // and STOP a live audition at their first ACCEPTED bound change (the press
    // carries neither — a trim-bar press that never becomes a
    // drag is a consumed nothing); the PLAYHEAD is what they never touch.
    // (THE TOUCH HOOK BODIES ARE NOT HERE: apply_touch_nav_update,
    // end_touch_nav, the pan-zone query and the region trio
    // (begin/update/end_touch_region) are PUBLIC entry points —
    // main.cpp's hook wiring calls
    // them, like on_key and on_motion — declared beside those siblings above;
    // the nav implementation lives beside the strip drag's in
    // input_pointer.cpp, whose application chokepoint it shares, and the
    // region bodies beside the former's own press half there.)

    // THE PRESS'S REAL PLACE (architect 2026-11-15, the no-grid arc): the
    // grabs' zones and the bridge stand on the span's real ends
    // (TrimBarHit, render.h) and every trim conversion below takes the real
    // x as its own parameter.
    bool route_trim_bar_press(double mouse_x, double mouse_y);
    // Arm the pending trim endcap/bridge drag (pending+threshold): the begin runs
    // only once on_motion crosses grab_moved_threshold_px() from the press.
    // ONE SURFACE ARMS IT, the trim bar's endcaps and bridge.
    void arm_pending_trim_drag(bool is_begin, bool both, double press_x,
                               double press_y);
    // The pending's end without a crossing (lift, lost button, force-end):
    // disarm, the bar's held look ending (input_trim.cpp).
    void disarm_pending_trim_drag();
    void begin_trim_drag(TrimHit which, double mouse_x, bool both = false);
    void update_trim_drag(double mouse_x);   // motion: writes the live store
    // mouse_x → source-domain frame double, the trim's one inverse: the
    // single-bound drag's anchor (begin) and live cursor (update) on the
    // identity, read alike so they can never diverge, and in a mapped domain
    // its towed place, whose frame is the bound (architect 2026-11-18;
    // update_trim_drag), and the strip clamp's two edges — the inverse map
    // alone, its answer never raised to the source's end (architect
    // 2026-11-19, the rule at trim_bound_frame_at_x's head, input_trim.cpp).
    // Returns false (out untouched) when audio/zoom state is unusable.
    bool trim_mouse_x_to_source_frame(double mouse_x, double& out_frame);
    // mouse_x → active-domain frame: the whole frame nearest the displayed
    // frame under the pen's real place, the move-both-bounds drag's
    // so the gap is preserved in the domain the user actually sees (active),
    // not source (the conversion, the basis and the domain rule are at the
    // definition, input_trim.cpp). Returns false (out untouched) when
    // audio/zoom state is unusable.
    bool trim_mouse_x_to_active_frame(double mouse_x, int64_t& out_frame);
    void commit_trim_drag();               // release: trigger render if moved

    // THE BARREL'S BOUND SET ON THE TRIM BAR: move WHICHEVER END CAP IS
    // NEAREST the clicked place to it (architect 2026-11-10) — the frame
    // under the pen's real
    // place (authored_frame_at_x_on_basis over the displayed paint map on the
    // item viewport basis; architect 2026-11-15, the no-grid arc), walls
    // [0, total-1], nothing raising it to the source's end (architect
    // 2026-11-19, trim_bound_frame_at_x's head, input_trim.cpp), then the
    // shared commit tail.
    // NEAREST is the decider's verdict, BY REAL DISTANCE ON THE BAR (the caps'
    // exact places as the trim bar's painter draws them, on the click's own
    // basis), a tie the begin's but right of both caps, where it is the
    // end's;
    // a click outside the trim moves the near cap outward; NO LONG PRESS
    // MEANS ANYTHING HERE. A click exactly on its cap — WITHIN HALF A PX OF
    // THE CAP'S PAINTED PLACE — is a CONSUMED
    // NO-OP: no write, no deselect, no stop, no drag, no card. So is a
    // click at another place holding the bound's own frame, and so is THE
    // PARTNER WALL, a click whose frame would land the nearest bound on or
    // past its partner (a midpoint tie whose frame rounds onto the end's,
    // where the caps stand under a px apart), so this
    // route never
    // hands a crossed pair to auto_clear_crossed_trim. History-less like
    // every trim mutation; repaint + target_render.trigger() like the drag
    // release. READ-ONLY DOES NOT REFUSE (architect 2026-08-07 — trim is
    // band, not authored content). OWNS the click's playback stop, placed
    // past its refusals and just ahead of the bound write, so the barrel
    // press carries none of its own and a refused click leaves a live
    // audition playing. RETURNS THE CLICK IT COMMITTED, or nothing where it
    // wrote nothing (the wrapper's arm gate and its drag's bound).
    // IT RUNS AT THE LIFT (2026-08-15, the act-at-lift sweep): the press arms
    // PendingClickAct, the motionless lift calls this at the PRESS's place, and a
    // crossing calls it and hands over to the drag.
    // The full derivation lives at the definition, input_trim.cpp.
    struct TrimBoundClick {
        bool    is_begin;   // the nearest bound: the begin, else the end
        int64_t frame;      // the source frame the click writes
    };
    std::optional<TrimBoundClick> set_trim_bound_at_click(double mouse_x);

    // WHAT THAT CLICK WOULD WRITE, or nullopt when it refuses — the whole of the
    // decision half of set_trim_bound_at_click above (its
    // degenerate-geometry gate, the hold into the strip, the map + item basis +
    // authored_frame_at_x_on_basis derivation, the absolute walls, THE
    // NEAREST-CAP VERDICT by real distance, the on-its-own-cap no-op
    // and the partner wall), leaving that
    // function nothing but the write and its tail. Const, because deciding is
    // not acting: the answer is a pure function of the store, the audio and the
    // painted geometry.
    std::optional<TrimBoundClick> trim_bound_click(double mouse_x) const;

    // The barrel trim-bar bound set's THRESHOLD CROSSING (the set's
    // motionless form runs at the lift, 2026-08-15): sets the nearest
    // bound at the
    // PRESS column (set_trim_bound_at_click, above) AND arms the EXISTING
    // single-bound trim drag on it through arm_pending_trim_drag — the same
    // pending an ENDCAP press arms, so the gesture continues under the drag's own
    // unchanged rules.
    // NOTHING is stashed: the click-set is committed when made
    // (trim is history-less) and pointer gestures have no cancel. A REFUSED set
    // arms nothing at all, the arm riding the setter's return value rather than a
    // second copy of its guard ladder — and the bound the drag takes is the
    // bound that return names, the nearest cap at the down's column
    // (architect 2026-11-10).
    void set_trim_bound_at_click_then_arm_drag(double mouse_x,
                                               double mouse_y);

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
    // NOTHING else — no selection, trim, cursor, follow, or double-click seed.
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
    // OVER A MULTI-SELECTION IT IS THE GROUP DROP (architect 2026-11-10):
    // with two or more markers selected in the warp column each selected
    // marker gets a reset at its own place — the single drop's computation
    // with the playhead on that marker — every place taking its reset, a
    // place two markers share included (architect 2026-11-17), the painted
    // edge alone skipping one; the act refuses, before any switch, only where
    // every place is skipped (phase_reset_crossing_group_drops, app_state.h;
    // the body's head).
    //
    // WHAT IT LEAVES BEHIND: the new reset SELECTED and the playhead ON it —
    // both the drop's own doing, which is why the column switch (whose
    // selection clear would undo them) has to run first. ONE undo entry, the
    // drop's, tagged the standing audio view / P / the standing tab. THE
    // GROUP DROP leaves every created reset selected, the focus and the
    // playhead on the reset of the marker the warp selection was focused on
    // (the earliest created where that place was skipped), and ONE undo
    // entry for the whole act.
    //
    // THE REFUSALS ARE EVERY GATE THE CHORD ALREADY PASSES, none of them new:
    // the read-only lock (read_only_key_blocked drops Shift+S beside bare `s`
    // — a phase reset is authored content), the `h` view (its allowlist admits
    // neither), a standing modal (on_key's ranked dispatch above the arm) and
    // a blank session. The drop's own refusals stay its (the painted edge,
    // asked after the switch); no place is taken on the phase-reset column
    // (architect 2026-11-17). BOTH FORMS SPEND THE ADD TO SELECTION LAMP on their
    // accepted path (selection_consumed's inventory, app_state.h).
    //
    // THE HOME-VIEW BINDING IS NOT INVOLVED and this is not a sixth exception
    // to it: the act authors in the P column, which authors in both audio
    // views (the note is at active_column_authoring_allowed, app_state.h).
    //
    // ONE CALLER: on_key's Shift+S arm, which the bottom icon row's Drop marker
    // button reaches through the ordinary chord dispatch — its long press
    // synthesizes this very chord (redesign_button_shift_admits), so there is
    // no second road.
    void drop_phase_reset_crossing();

    // Apply a new GUI scale (percent), running the shared live sequence:
    // assign app.gui_scale, push it to the renderer
    // (set_gui_scale_percent), full-window invalidate, then the resize-path
    // geometry-and-cache rebuild — the redesigned rows' lane heights come from
    // this value, so a change re-lays-out the whole window. The settings
    // editor's `gui_scale=` commit is the sole caller and gates the no-op case
    // (the file-load and load-in-place paths push straight through
    // set_gui_scale_percent, not through here).
    void apply_gui_scale(int percent);

    // THE WAVEFORM PLATE'S GROW'S ONE LIVE ACT (the `waveform_grow` device
    // key, architect 2026-10-31; render.h's seat): push the quarters to the
    // renderer (set_waveform_grow_quarters), then invalidate the whole
    // window — the next frame rebuilds the canvas's draw list, the sink
    // stamps the new grow on it (GuiCanvasDrawList::plate_grow) and the GL
    // canvas rebuilds the plate's program with it as the shader's GROW
    // constant, once (GuiGlCanvas::present_frame; tens of ms, the key's
    // commit alone pays it). NO PLATE RE-RENDER,
    // NO CACHE DROPPED AND NO RELAYOUT: the grow is the GPU's
    // alone — the plate's tips are a function of the audio and the view,
    // not of the grow (render_waveform_columns' head) — and nothing off the
    // canvas reads it. The settings editor's `waveform_grow=` commit and
    // its value list's tap (one body, apply_device_setting) are the sole
    // callers; it gates the no-op, assigns the live config and persists it;
    // the launch seeds the grow before the window exists (main.cpp).
    void apply_waveform_grow(int quarters);

    // THE RELAYOUT TAIL, the last steps of its ONE CALLER, the one live
    // layout act whose length moves a lane (apply_gui_scale; the key's box
    // and the run gap are constexprs, architect 2026-11-22, render.h): every
    // face's look at once (FaceFades' drop_all), the full-window invalidate
    // and the resize-path geometry-and-cache rebuild
    // (GuiPaintHandler::on_resize). Run after the new scale is pushed to the
    // renderer, which every step reads. (The
    // on-screen keyboard's coming and going moves no lane, so it does not
    // call it: onscreen_keyboard.h's placement block.)
    void relayout_window();


    // TRUE COLORS' ONE LIVE ACT (architect 2026-10-08; the ruling at
    // display_transform.h's head; a device key): the
    // settings editor's `true_colors=` commit sets the conversion's bit to
    // `on` through install_true_colors and runs the apply shape its
    // declaration owes (render.h): the icon rasters dropped, the plate
    // kicked when its inks moved and the flag cache
    // refreshed otherwise, the whole window invalidated. It cards nothing:
    // the screen is the answer. The commit gates the no-op and writes the
    // device config; the launch sets the bit from the config before the
    // window exists (main.cpp), with nothing cached to rebuild.
    void apply_true_colors(bool on);

    // THE CALIBRATION'S ONE LIVE ACT (architect 2026-11-28; the rule at
    // display_transform.h's head; the `calibration` device key): installs
    // `calibration` through install_calibration and, WHEN IT MOVED, runs
    // true colors' apply shape, the one body below; a calibration equal to
    // the one standing does nothing, no generation bumped and no damage
    // (install_calibration's answer), so the calibration page may call it at
    // every slider step. It writes no config and cards nothing; the launch
    // seeds the calibration before the window exists (main.cpp).
    void apply_calibration(const display_transform::Calibration& calibration);

    // THE APPLY SHAPE OF A CHANGE TO THE WINDOW'S CONVERSION, the one body
    // under apply_true_colors and apply_calibration (the steps and why they
    // are enough at install_true_colors' declaration, render.h), run after
    // the install with the plate's inks as they were before it: the icon
    // rasters dropped, every face's fade dropped, the plate kicked when its
    // inks moved and the flag cache refreshed otherwise, the whole window
    // invalidated.
    void rebuild_converted_pixels(const WaveformPlateInks& inks_before);

    // The read-only bit's one setter (2026-09-04: one setter, so no two
    // roads drift apart on damage). One road writes the bit in-app: bare `o`
    // on the active tab, which the top icon row's Read-Only button reaches by
    // synthesizing that press; the settings editor writes no read-only key
    // (architect 2026-11-19: "One, agree."). `tab_view` is 'A' or 'B' and
    // resolves the band exactly as every other per-tab route does;
    // read_only lives in the band for both tabs and is never mirrored to a
    // live field.
    //
    // What it does: writes the named band's bit, and invalidates the top strip
    // when that band is the active one. The damage is for the top icon row's
    // Read-Only button, whose lit face (its one Lock glyph never swaps) moves
    // with the flag: it rides the tick comparator's stashed
    // bit (redesign_button_selected), and the damage
    // repaints it with the write rather than a tick after, the toolbar
    // faces that also move with the flag arriving on the comparator. A write to the parked band
    // changes no painted pixel and so takes no damage at all.
    //
    // History-less, like every band key: no undo entry, no dirty bit; the
    // value persists on the next ordinary Ctrl+S, which a locked tab may run
    // itself. A same-value write is a no-op.
    void set_tab_read_only(char tab_view, bool value);

    // THE UNDO / REDO COMMAND, ONE BODY: the iteration lock's pair of cards,
    // the empty-stack and
    // other-tab-read-only refusals (history_step_actionable), then
    // Undo::do_undo / do_redo. The caller
    // has passed on_key's head gates; `synthesized_repeat` is a held key's
    // repeat bit (a held Ctrl+Z meeting the empty stack stops silently).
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
    void run_undo_redo_command(bool redo, bool synthesized_repeat);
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

    // THE WAVEFORM MAGNIFICATION LAMP'S ONE SETTER (architect 2026-09-24)
    // — set_tab_read_only's shape
    // with ONE press road: the bare backtick, which the top icon row's button reaches
    // by synthesizing that press, in either audio view. The bit
    // (AppState::show_waveform_magnification) is a STICKY LAMP, the
    // device's (architect 2026-11-24): stored in the device key `lit_lamps`
    // at every edge and seated, once its curve is ready, by
    // settle_pending_magnification — this setter's second caller; never in
    // the undo domain. LIT, the waveform picture
    // carries the continuous gain derived from the source
    // (GuiAudio::gain_curve) in both audio views; DARK, it is the raw
    // picture. Writes the field, then kicks the synchronous rebuild iff the
    // plate's gain field changed across the write
    // (Viewport::kick_waveform_sync_if_gain_changed), so the picture lands
    // in the press's own frame. The lamp's face rides the per-tick
    // comparator. History-less; display-only; silent.
    void set_show_waveform_magnification(bool desired);

    // THE TOOLTIP LAMP'S ONE SETTER (architect 2026-09-29) — one key: bare
    // backslash, which the top icon row's Enable Tooltips button reaches by
    // synthesizing that press, in every state the roster is live (both locks
    // and the `h` view admit it) AND UNDER EVERY OVERLAY (architect
    // 2026-11-10: the three overlays' routers answer the same key with this
    // setter, the TIPS key live through their veils) — AND THE OPEN'S SEAT
    // (GuiInputHandler::seat_lit_lamps, architect 2026-11-24). The bit
    // (AppState::show_tooltips) is a STICKY LAMP, the device's: seated
    // from the device key `lit_lamps` at every open and stored there at
    // every edge by the tick's comparator (main.cpp's refresh_lit_lamps), never in the
    // undo domain. THE DARK EDGE ENDS THE MODEL
    // WHOLE: a standing box goes down, the wait stops, the chain breaks and
    // the column is forgotten (the hard end's own body), so nothing is left
    // to ripen; from then on note_tooltip_hover keeps that state clear.
    // THE LIT EDGE STARTS NOTHING ITSELF: the next walk that finds the
    // pointer on a column is an arrival, waiting 500 ms (the TIPS key's
    // own lift, the pen hovering on it, raises its hint so). The lamp's face
    // rides the per-tick comparator. History-less; silent.
    void set_show_tooltips(bool desired);

    // THE LANE MODEL (architect 2026-07-30):
    // true when the arrows currently address the MARKER lane. The bare
    // horizontal arrows step one millisecond per press (a hop on the
    // phase-reset column); the lane decides WHAT
    // moves. A selection IS the marker lane: the step moves the FOCUSED MARKER
    // and the always-visible cursor RIDES ALONG, because both marker-lane routes
    // (the two position nudges) re-land the playhead on their committed focus.
    // W+target is a consumed refusal (marker_drag.h). With no selection the
    // arrows are in the WAVEFORM lane and step the cursor alone. The model
    // stands on the marker-nudge behaviour itself. LANE EXIT IS ANY
    // DESELECTING ROUTE (architect 2026-07-29): Home/End, a waveform click, a trim setter's deselect, an
    // undo restore that empties the selection, and so on. There is no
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
    // Right buttons' face can read the same answer. THE BODY
    // DELEGATES TO marker_selection_standing (app_state.h):
    // the lane IS a standing selection, and that fact has face readers on
    // the bottom icon row (the arrows' horizontal_arrow_step_actionable among
    // them) which cannot call a handler member — so the expression lives
    // once, out there, and this member keeps the lane's name and contract.
    bool playhead_in_marker_lane() const;


    // A KEYBOARD-TAKING MODAL STANDS — THE ONE PREDICATE (architect
    // 2026-10-25: "acts that need a keyboard — shouldn't they just be
    // modals? … if we want to make that rule, the buttons at the top stop
    // responding, and even the waveform stops the pan and drag, that would
    // be okay. When I have the editor open, I want to be sure I'm editing
    // exactly what I'm looking at and nothing else"). True while ANY editor
    // stands — the value sub-page's line editor (a settings value, the trim
    // preset's name, the BPM form's line), the flag editor and the
    // iteration bound editor (AppState::text_editor_session, the one
    // membership; any_text_editor_active is the same expression under its
    // platform name). Such a modal ADMITS ITS OWN VOCABULARY ALONE: its
    // typed characters, Backspace, Esc and Enter, a line editor's and the
    // flag editor's Tab, the flag editor's live extra keys (UP, DOWN, the
    // pass key; architect 2026-11-20 / 21)
    // — and its FIELD'S TEXT for the pointer; every other key, press
    // and touch gesture is consumed, silently, and the on-screen keyboard
    // it raises greys the whole roster behind it, a lit key lit and inert —
    // the main page's, or under a value sub-page the opener of the list it
    // was opened from
    // (redesign_button_enabled's record of the classes and its first arm,
    // architect 2026-11-20; roster_face_page_owner). PAINT ALONE:
    // this predicate's veil is what keeps every key dead. The way out is Esc (cancel) and Enter
    // (commit) alone — the on-screen keyboard's own two keys (its Esc lower
    // right), the sub-page carrying no button. A PRESS
    // OUTSIDE THE FIELD CLOSES NOTHING, for the lane editors (the flag
    // editor, the iteration bound editor) as for the line editors: every
    // editor is a pure modal, no press in the lanes the keyboard leaves
    // visible closing one as Esc does (architect 2026-10-29: "I think we can
    // reverse that, because the escape key should be at a very convenient
    // position on the keyboard"). (The press's owner is on_button_press's
    // veil, input_pointer.cpp.)
    // THE READERS — EVERY "a modal editor
    // stands" question asks this; a question about the value sub-page's line
    // editor alone reads AppState::dialog_editor_session() != 0, saying why
    // at its site:
    //   KEYS — on_key's editor gate (input_handler.cpp, with
    //     modal_editor_key_blocked: silent),
    //     history_load_in_place's guard, and the car's two roads onto the
    //     key gates (run_undo_redo_without_key, car_play_refused_by_key_gates,
    //     silent belts behind GuiCarTransport::admits, which is a reader too);
    //   POINTER — on_button_press's veil (the press outside the field),
    //     the chrome lift's re-ask (finish_chrome_press_release, the editor
    //     opened mid-hold), on_motion's editors' branch, the roster hover walk's
    //     veil (recompute_redesign_button_hover), tooltip_dwell_suppressed,
    //     and the touch road — the navigation's
    //     refusal (apply_touch_nav_update) and the armed sweep's
    //     (begin_touch_region), one predicate.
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
    // five kinds), a line editor's and the flag editor's Tab, and the flag
    // editor's extra keys where the on-screen keyboard paints them live (bare
    // Up / Down, the bare pass key; onscreen_keyboard::key_live, architect
    // 2026-11-20 / 21) — NO HATCH, Ctrl+S
    // consumed like every other chord. ONE CONSEQUENCE, ACCEPTED:
    // Ctrl+Z is not admitted, so typing inside an editor has NO UNDO — the
    // gap these editors have always had, which is also why a refused
    // paste must not erase the selection (apply_editor_clipboard,
    // input_handler.cpp).
    bool modal_editor_key_blocked(GuiKey key, GuiInputState mods);

    // -- THE RENDER PLAYER'S INPUT HALF (2026-08-28) ------------------------
    //
    // THE PLAYER'S ONE POINTER RULE IS THE VEIL: while the player stands every
    // press outside the folder overlay's band and the modal row is CONSUMED —
    // the marker lane's flags, the waveform, all of it — and the roster's
    // buttons are
    // dead through redesign_button_enabled's first arm (their faces grey,
    // their press claims refuse) EXCEPT PLAY RENDERS (architect 2026-10-13,
    // "so the user can quickly toggle it on/off by pressing the same button
    // twice"): it stays live, SITS LIT while the player stands (2026-10-25,
    // redesign_button_selected), and its lift, bare `l`, is the player's
    // close — the picker's Open Project likewise. The
    // roster's hint dwell is suppressed for every dead key — the opener and
    // the tooltip lamp, the two live ones, keep their hints (architect
    // 2026-11-11, tooltip_dwell_suppressed) — the modal buttons' own standing. A
    // CTRL PRESS IS CONSUMED; the modal row's two skips reach their shifted
    // twin by the LONG PRESS at the lift (modal_dialog_press_shifted), the
    // roster's own road over this surface. THE KEY MODALITY is the key
    // router below, which runs in on_key ahead of every ordinary dispatch (the
    // prompt gate above it, a prompt outranking the
    // player). This predicate is what every one of those readers asks; it is
    // the mode bit and nothing else, named so the readers say what they mean.
    // (The editor predicate, keyboard_modal_editor_active, does not include
    // it: the player is an OVERLAY, not a text editor, and the readers that
    // ask about text — the editors' Tab admission, the repeat arms — must not
    // see it.
    // The PICKER is the same shape one mode over — picker_active, with its
    // own router and its own veil arm.)
    bool render_player_active() const { return app.render_player.active; }

    // THE PLAYER'S KEY ROUTER — the whole key vocabulary while the mode
    // stands, and it is the opener's chord and the tooltip lamp's (architect
    // 2026-10-30: no keyboard stands under the player, and the roster lifts
    // its veil admits are the Play Renders key's and the TIPS key's,
    // architect 2026-11-10): bare `l` closes it, bare backslash toggles the
    // tooltip lamp (set_show_tooltips); every other key is
    // consumed. The player's acts are its rows' taps, its controls row's
    // buttons and the car's head unit (on_media_command); ITS WAY OUT ON
    // GLASS IS THE LIT PLAY RENDERS KEY, whose lift is the bare `l` this
    // router closes on, the controls row carrying no Close (architect
    // 2026-11-11: "the button used to enter that mode is also now the close
    // button, and the tooltip will say as much").
    void route_render_player_key(GuiKey key, GuiInputState mods);

    // THE PLAYER'S OPENER for bare `l` and bare `'` outside the `h` view,
    // through the one opener (GuiRenderPlayer::open). It only opens: while
    // the player stands its router takes every key (route_render_player_key,
    // the closer), so neither producer reaches here then. Its callers have
    // already refused the modal states (a prompt, an editor, loading — all
    // above it in on_key); THE `h` VIEW ADMITS bare `l` (architect
    // 2026-10-25, "admit both"), the player opening over the view as the
    // picker does. A running render refuses at the opener itself
    // (GuiRenderPlayer::open), not here.
    void open_render_player();

    // THE OVERLAY'S POINTER HALF (bodies in input_pointer.cpp), ONE ROUTER
    // FOR EVERY CONTENT: the row press claim (arm at the press — a modified
    // press is consumed), the
    // release (A MOTIONLESS LIFT HIGHLIGHTS THE ROW AND OPENS IT — a click
    // activates, architect 2026-08-29; a scroll drag ends), the motion
    // (past the drag gate — the sweeps' and pans' Chebyshev crossing, on
    // EITHER axis — the arm is the band's scroll drag), and the hard end (the
    // pointer-leave hook, the button-lost edge and the force-end finalizer —
    // the arm dropped, nothing committed). UNDER THE CALIBRATION PAGE, WHICH
    // HAS NO ROW, THE SAME FOUR BODIES ARE A SLIDER'S GRAB (architect
    // 2026-11-28; the arm's fields at AppState::FolderOverlay's `press`): the
    // press on a slider's scale takes its knob — where it stands on the disc,
    // warped to the press on the trough beside it, GTK's warping slider, the
    // scrub's rule — every motion a value step (calibration_page_set), the
    // lift and the hard end ending the grab with nothing more owed. The
    // claim is RANKED under the
    // prompt gate and ABOVE the TWO mode veils (the player's and the picker's), each of which
    // admits exactly the band and its own modal row;
    // it owns its own button gate so the rank costs the veils nothing.
    bool claim_folder_overlay_press(const GuiPointerPlace& at,
                                    GuiInputState mods);
    bool finish_folder_overlay_release(const GuiPointerPlace& at);
    void update_folder_overlay_press_motion(const GuiPointerPlace& at);
    // THE TWO HALVES OF THE ROW CLICK, FORKED ON THE OWNER and nowhere else:
    // the highlight (the band moves, under every owner — the picker has
    // no field beside it) and the open act (the player enters a folder or plays
    // a wav; the project picker reopens the row's project).
    void folder_overlay_highlight_row(int index);
    void folder_overlay_open_row(int index);
    // THE CALIBRATION PAGE'S SLIDER GRAB (architect 2026-11-28; the rule at
    // its bodies, input_pointer.cpp): the press on a slider's item — the
    // knob taken on its disc, warped to the press on the trough — and the
    // grab's one end, the lift's and every hard end's.
    void claim_calibration_slider_press(const GuiPointerPlace& at);
    void end_calibration_slider_grab();
    // (clear_folder_overlay_press is public, beside clear_modal_dialog_press:
    // main.cpp's pointer-leave hook and the force-end finalizer are its other
    // callers.)

    // THE PLAY-SCRUB'S POINTER HALF (bodies in input_pointer.cpp), over the
    // painter's published scale item (AppState::ModalDialogGeometry::scrub,
    // Arc's scale, render.h's scrub block):
    // EVERY PRESS ON THE ITEM ARMS THE THUMB DRAG (architect 2026-10-02; GTK's
    // warping slider, `gtk-primary-button-warps-slider` TRUE in gtksettings.c:
    // a press on the trough warps the slider under the pointer and the same
    // press drags it on, gtkrange.c) — on the knob's disc (the one test,
    // render_player_scrub_handle_hit) the knob is taken where it stands, and
    // anywhere else on the item it JUMPS to the press and the same press
    // drags it on, the knob held either way (its held look, render.h's
    // scrub block; architect 2026-11-27) — its painted x follows the
    // pointer with nothing seeked,
    // and the RELEASE commits the seek to the thumb's carried center, a REAL
    // place (architect 2026-11-15, the no-grid arc: `x` below is the
    // pointer's real x, and the disc is asked with its real place) (the
    // product's
    // deferred-click shape; a motionless tap on the thumb seeks nothing).
    // THE SOUND PAUSES WHILE THE SCRUB IS HELD (architect
    // 2026-10-26, the score scrub's rule, the two scrubs one): a LIVE
    // item is paused at the press and resumed at the lift from the seeked
    // point. THE CLOCK'S POSITION FIELD SHOWS THE TIME THE DROP WOULD LAND AT
    // while the drag stands (architect 2026-11-10; the lift's own
    // derivation, render_player_scrub_drop_frame, every edge of the drag
    // damaging the clock's rect). The hard end — the pointer-leave hook, the
    // button-lost edge and
    // the force-end finalizer — drops the arm and commits nothing, a live
    // item the press paused staying PAUSED, the field back on the item's
    // position.
    bool claim_player_scrub_press(const GuiPointerPlace& at,
                                  GuiInputState mods);
    bool finish_player_scrub_release(double x);
    void update_player_scrub_motion(double x);
    // The drag's carried center, a real place, clamped onto the thumb's
    // TRAVEL, the two writers' one expression (the body says why).
    double clamp_player_scrub_marker_x(double x) const;
    // (clear_player_scrub_drag is public, beside clear_modal_dialog_press,
    // for the same hook and the same finalizer.)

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
    // its allowlist; the bottom icon row's Jump to Defining Marker is Ctrl+J at
    // its lift and Ctrl+Shift+J, the copy, at its long press
    // (2026-10-14). Definitions and the whole
    // reasoning are in input_key_dispatch.cpp.
    void copy_focused_marker_value();
    void jump_to_value_source();

    // THE LOAD ROAD (the player's design, 2026-08-28):
    // the Load in place button's act and bare `'`'s inside the player — says
    // "Cannot load in place while a render is running" on a card over a
    // running or parked render and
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
    // 2026-11-25) — the Delete button (its plain lift, `all` false, and its
    // long press, `all` true), the act forking on the list the player stands
    // in. In THE FOLDER LIST it parks the highlighted batch folder or every
    // batch folder listed at AppState::RenderPlayer::pending_delete — "Delete
    // '<folder name>'?" / "Delete all N folders?". In A FOLDER'S RENDER LIST
    // it parks the highlighted render at pending_delete_render — "Delete
    // '<entry id>'?" (render_entry_id) — or, held, the listed folder at
    // pending_delete — "Delete '<folder name>'?". Either way it pauses a live
    // transport first, the load's own opening step, and raises the
    // RENDER_PLAYER_DELETE_CONFIRM prompt, Cancel / Delete. With nothing to
    // delete — a face painted live whose act went dead inside the frame — it
    // cards "There is no folder to delete" / "There is no render to delete"
    // (the face greys on the same question,
    // render_player_delete_all_actionable); its plain press WITH NO ROW LIT,
    // the key live for its long press, cards "No folder is selected" / "No
    // render is selected" and does nothing else (architect 2026-11-27; the
    // rule at render_player_delete_actionable's declaration). The prompt's two answers are
    // confirm_render_player_delete / cancel_render_player_delete (public,
    // beside the load's).
    void render_player_delete(bool all);

    // THE MODAL DIALOG'S POINTER HALF (2026-08-12; bodies in
    // input_pointer.cpp — the painter's stash is AppState::modal_dialog and
    // the veil contract lives at on_button_press's dialog gates):
    // the button hit test over the stash and the pointer walk the motion
    // branches call (the armed button's inside bit and the dialog's tooltip
    // wait; the buttons' hover face is walk_hover_face's). A line editor's
    // sub-page publishes no button: its commit and cancel are the on-screen
    // keyboard's Enter and Esc, through the per-editor key routes.
    int  modal_dialog_button_hit(int x, int y) const;
    void update_modal_dialog_hover(int x, int y);

    // -- THE ON-SCREEN KEYBOARD'S POINTER HALF (2026-08-27) ----------------
    //
    // The surface itself — the layout table, the geometry and the two lamps —
    // is onscreen_keyboard.h's; these are its two edges, and they sit ABOVE
    // EVERY OTHER GATE in on_button_press / on_button_release for one reason:
    // while the surface stands, its own rect belongs to no other surface, so
    // there is nothing below to arbitrate with. In particular it must outrank
    // the dialog editors' VEIL, which would otherwise swallow the press that
    // types into the very editor raising the veil.
    //
    // THE PRESS CLAIMS THE WHOLE RECT and answers true for every press inside
    // it, key or not: a press on the grid's lines is a key's
    // (onscreen_keyboard::key_at), and the top line, the two pads and the
    // ground beside the seated block all CONSUME: a finger that
    // misses a key must not fall through to the waveform's pan or the bottom
    // icon row underneath (onscreen_keyboard.h's placement block). A key's
    // act runs AT THE PRESS through GuiPlatform::synthesize_key, so the whole
    // ordinary key path — the keyboard-modal gate, route_modal_editor_key, the
    // editor's own vocabulary, the undo coalescing, the core's repeat arming —
    // runs unchanged from there. Ahead of the hit test it runs the SESSION-
    // CHANGE OWNER (onscreen_keyboard::reconcile_session, whose declaration
    // names its other caller), so a press can never be routed against lamps the
    // previous edit armed. `mods` is the press's own: A PRESS CARRYING THE
    // BARREL'S CTRL IS CONSUMED AHEAD OF THE HIT TEST as a gap's press is —
    // no key, no lamp, no held index (architect 2026-11-08: the barrel has
    // no road on any key, the keyboard's included).
    //
    // THE RELEASE OWES THE KEY-UP AND NOTHING ELSE. It is guarded on the held
    // index alone, which only this surface's own press ever sets, so it can sit
    // above every gate without claiming a release that is not its. It fires
    // even when the press's own act closed the editor under it (Enter, Esc):
    // the key-down was delivered, so its pair is owed whatever became of the
    // surface — and the core's repeat cancel is that pair's other job.
    bool claim_onscreen_keyboard_press(const GuiPointerPlace& at,
                                       GuiInputState mods);
    bool finish_onscreen_keyboard_release();

    // THE DIALOG BUTTONS ACT AT THE RELEASE (architect 2026-08-13,
    // "everything else acts on lift"), which is what these three own — the
    // arm, its hard end, and the lift's verdict. The arm itself is
    // AppState::modal_dialog_pressed, whose declaration carries the whole edge
    // list and the reason it is not the roster's own arm (AppState::ChromePress).
    //   arm_modal_dialog_press    — press: arm the hit button and paint
    //                               it, dispatching nothing. True iff one
    //                               was hit.
    //   take_modal_dialog_release — release: consume the arm and return the
    //                               button the lift LANDED on if it is the one
    //                               armed, else -1.
    //   modal_dialog_press_shifted — the SHIFTED-TWIN verdict for the arm that
    //                               is still standing (2026-08-28): a hold
    //                               past chrome_shift_hold_ms(), the roster
    //                               lift's own term. Read BEFORE the take,
    //                               which clears the arm.
    //   clear_modal_dialog_press  — the pointer-leave edge
    //                               (main.cpp's hook, beside the roster's own
    //                               clear; PUBLIC for that one caller, like
    //                               the roster's own clear beside it).
    //   dispatch_modal_dialog_button — THE ACT, shared by every pointer
    //                               release arm: it
    //                               owns the gate pair (the painted bit and
    //                               the stash's identity) and the live-
    //                               response-set validation, so the
    //                               lifts cannot drift. True iff it
    //                               dispatched.
    bool arm_modal_dialog_press(int x, int y);
    int  take_modal_dialog_release(int x, int y);
    bool modal_dialog_press_shifted() const;
    // `shifted` reaches only the buttons player_button_shift_admits,
    // score_button_shift_admits and trim_presets_button_shift_admits name
    // (app_state.h); every other act ignores it, so a held Play is a plain
    // Play exactly as a held roster button with no twin is its plain act.
    bool dispatch_modal_dialog_button(int index, bool shifted = false);

    // IS THE PUBLISHED STASH THE LIVE SURFACE'S — the ONE comparison behind
    // "published geometry may only SELECT; live state DECIDES" (the doctrine,
    // the two identity fields and what each answers are at
    // AppState::ModalDialogGeometry). Every site that reads the stash to ACT
    // asks this and no site spells it twice: the press claims in
    // on_button_press, the hover's gate and the shared act above.
    bool modal_dialog_stash_current() const;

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
    //     It DECIDES THE ROSTER'S FACES in the view (history_mode_disables_
    //     button, input_pointer.cpp), its one reader: on_key keeps no gate on
    //     it, no refused chord being able to arrive. It is a FREE function
    //     beside this class, with
    //     history_mode_owns_key (that vocabulary's shape), for that reader:
    //     both are pure, the face derivation having no press and no handler in
    //     hand. Declarations above the class, where the two conditional
    //     admissions — and why only those take the session — are stated.
    //   * handle_history_mode_press is the pointer half, and it both refuses and
    //     acts: true when the press was consumed (as one of the mode's own acts
    //     or as a refusal), false for the navigation gestures the mode lets
    //     through untouched. Its own comment carries the admitted list and the
    //     acts. It takes the press's DOUBLE-TAP SNAPSHOT because one of
    //     those acts is a double tap (the trim bar's framing, architect
    //     2026-11-21; its first tap seeded at the lift by on_button_release's
    //     one resolver, TrimBarPressSeed) and on_button_press clears the shared
    //     field before this is reached. IT ACTS AT THE PRESS for the double
    //     tap's framing and for all three diff-flag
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
    //     prefetch kick's flush.
    //   THE MODE WRITES NO VIEWPORT ANYWHERE and has no framing route of its
    //     own: the window is the USER'S from before `h` until after it; the
    //     trim bar's double tap runs the ORDINARY span framing
    //     (run_span_framing_command).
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
    //     carries both arguments.
    //   * set_history_delta is the ONE switch owner for WHAT THE LANE SHOWS,
    //     the (walk source, reading) PAIR (2026-08-07): bare `g` STEPS THE
    //     WALK through it (the top icon row's WALK LAMP's chord, 2026-08-18)
    //     and bare `u` FLIPS THE READING through it (the top icon row's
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
    //     live store of the active column and then closes the view. Its key,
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
    void republish_history_lane_now();
    void set_history_delta(GuiHistoryWalkSource source,
                           GuiHistoryCompare    compare);
    bool handle_history_mode_press(const GuiPointerPlace& at,
                                   GuiInputState mods,
                                   const DoubleClickCandidate& dc_at_press);
    void focus_history_diff_flag(int hit);
    void select_history_diff_flags_modified(int hit);
    void close_history_mode();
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
    // stands, react to what arrived — damage the window so the lane and the
    // walk line catch up with a walk that just grew.
    void on_history_prefetch_ready();
};
