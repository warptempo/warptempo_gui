#pragma once

#include "app_state.h"
#include "audio.h"
#include "playback.h"
#include "render.h"
#include "platform.h"
#include "warp_frame_map.h"   // WarpFrameMapSegment

#include <cairo/cairo.h>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>


class GuiCanvasSink;        // canvas_sink.h
struct GuiCanvasDrawList;   // canvas_sink.h
class GuiWaveformWorker;
struct GuiTargetRender;

// Paint handler cluster. Owns the on_redraw and on_resize callback
// bodies, reaching shared state through the reference members below.
//
// Construction site: main.cpp, after AppState / GuiAudio / GuiPlayback /
// GuiPlatform / WaveformCache exist. Lifetime is the same scope as the other
// operation structs (Undo, Selection, GuiActiveViews, etc.).
//
// Reference list notes:
//   - Viewport& is deliberately omitted: paint never calls a Viewport method
//     (geometry queries go through the free functions waveform_area /
//     top_strip_area / current_samples_per_pixel, declared in app_state.h),
//     so the reference would be dead weight.
//   - GuiPlatform& is used by the cache-rebuild paths (waveform_cache.cpp)
//     for gui.invalidate_region calls. It carries no cached paint surface of
//     its own.
//   - GuiPlayback& is non-const because on_resize calls
//     playback.resync_predictor(), which mutates atomic predictor state.

// THE `h` HISTORY LANE'S ONE LABEL SPELLING — THE LINE'S OWN TEXT AS THE
// LIVE LANE SHOWS IT, NO SIGN (architect 2026-10-26: "we could also
// remove the brackets plus minus, because that becomes redundant at that
// point. And those are always hard to see anyways at the font size. A
// strike through is easier to see"): the removed side tells itself by its
// STRUCK label (resolve_flag_face's table), the added by its plain one. The
// disable byte `#` leads where the line's own '#' is set, the line's own
// byte (architect 2026-11-11: "Disabled is supposed to be shown
// by a hash mark. In the history. There should not be a parenthesis
// disabled attribute"). Each side's label text (HistoryDiffFlag::then_label /
// now_label, render.h), which the lane paints. Defined in waveform_cache.cpp
// beside its one caller. THE FOUR LINE KINDS:
//   * a WARP line's payload is its tempo token: `1.05` live, `#1.05`
//     disabled;
//   * a PHASE RESET has no payload — its frame is its whole identity — so it
//     reads the live lane's display token (kPhaseResetLaneToken, render.h):
//     `reset` live, `#reset` disabled. A phase-reset same-frame CHANGED item
//     IS a disable toggle, so `reset` (struck) beside `#reset` — or the
//     reverse — is the toggle in the file's own spelling.
// A warp token is rest-of-line, the whole payload. ASCII by construction:
// every token comes from a sidecar grammar that is ASCII-only.
std::string history_diff_label(bool disabled, std::string_view token);

// -- The waveform plate's cache ------------------------------------------
//
// Lives for the life of the project set (run_project, main.cpp); re-rendered
// when any input to the plate's render (render_waveform_columns) has
// changed. THE PLATE IS COLUMN BOUNDS (2026-10-13; GuiPlateColumns, render.h):
// the two bands' quarter-row tips, one per BAR of the plate's stored row
// (architect 2026-11-14: the bars anchored to the audio, render.h's
// THE PLATE'S BARS), with the bars' geometry and draw transform beside
// them, no pixel kept on the CPU — the
// frame's draw list carries them (GuiCanvasSink::plate) and the GPU
// rasterizes the antialiased plate from them (kListFragmentShader,
// 2026-10-30); the redraw path paints markers / flags /
// playhead / timestamp around them.
struct WaveformCache {
    int              width   = 0;     // the live plate's width  (== area.w when valid)
    int              height  = 0;     // the live plate's height (== area.h when valid)

    // THE PLATE'S TWO SLOTS: the live `columns` and the worker's
    // `pending_columns` — the worker writes the pending slot, the completion
    // swaps the two, the synchronous rebuild writes the live one after the
    // drain — width / height and pending_width / pending_height standing for
    // them.
    GuiPlateColumns columns;
    GuiPlateColumns pending_columns;

    // Fingerprint of the LIVE plate (what the next frame will draw). Set
    // at completion-swap time, not at dispatch. fp_target discriminates
    // the source-view and target-view caches: a `t` toggle flips it
    // without disturbing the source-domain inputs, forcing a cache rebuild.
    // fp_warp_frame_map_hash captures the warp marker / trim state baked into
    // the warp_frame_map the target paint just consumed; any authoring edit in
    // source view that would shift the deformity invalidates the target
    // view's last cached paint on its next entry.
    //
    // THE FINGERPRINT'S MEMBERS, in full and in one place (the dirty-detect
    // compare in waveform_cache.cpp walks exactly these, and the dispatch,
    // completion-swap and synchronous-publish sites copy exactly these):
    // vp_start, the LATTICE ORIGIN (fp_lattice_origin below, 2026-10-31),
    // vp_end, area_w, area_h, the plate's two
    // INKS, the GAIN field, target, and the warp_frame_map hash (under the
    // map's blend the word of both its maps, compute_waveform_render_inputs).
    // Every one is
    // an input the plate's PIXELS depend on (the inks through their
    // publication), and each is keyed BY FIELD rather than through whatever else happens
    // to move with it. THE AREA'S TWO DIMENSIONS ARE THE PLATE'S WHOLE
    // LAYOUT (no inset, 2026-10-09): the channels' bands are the area's
    // height halved (waveform_channel_band, render.h).
    // THE VIEWPORT FIELDS ARE THE DISPLAYED VIEWPORT, IN DEVICE PX, AND THE
    // BARS RIDE BESIDE THEM (architect 2026-11-14): fp_vp_start,
    // fp_vp_end, fp_area_w and fp_lattice_origin name the viewport the plate
    // was rendered for — what the flag rebuild stages and every flag,
    // playhead and hit test reads (plate_viewport_basis, the displayed
    // mirror) — never the bars. The bars' own geometry (the first stored
    // bar, their width and count, the draw transform, the fade band's
    // weight and there the fine row's own range and transform) is a pure
    // function of those fields, the painter's step and the working column
    // (render.h's waveform_bar_geometry and
    // waveform_fade_band) — under the map's blend, its pieces and rungs, of
    // those and the two maps the map's word names (render.h's THE PLATE'S
    // BARS UNDER THE MAP'S BLEND) — so it is no field: the producer derives it and
    // it rides the slot with the columns it describes
    // (GuiPlateColumns::first_bar and its neighbors), swapped and published
    // with them. THE PLATE IS STILL RENDERED AT EVERY VIEWPORT CHANGE, a
    // gesture's every frame included, on the publication sequence the
    // freeze gates and the flag staging stand on; inside a level its bars
    // come out the same numbers, and on the synchronous route THE KEPT BARS
    // (kept_bars below; architect 2026-11-15) hand the render the
    // ones it already holds, so the producer is asked only for the bars that
    // enter — the plate published field for field as a render without them
    // (WaveformKeptBars, render.h).
    int64_t   fp_vp_start    = 0;
    // THE DISPLAYED VIEWPORT'S LATTICE ORIGIN (architect 2026-10-31; the
    // rule at AppState::viewport_lattice_origin): pixel column c's left edge
    // is the lattice point origin + nearbyint((k0 + c)·q), and the plate's
    // bars are placed in those column coordinates (the draw transform and
    // the stored range, render.h's THE PLATE'S BARS), so a camera that
    // settles the same start on another lattice places the bars elsewhere
    // and re-renders BY FIELD. Staged into the displayed mirror with the
    // span (the flag rebuild's stage, AppState::displayed_lattice_origin).
    int64_t   fp_lattice_origin = 0;
    int64_t   fp_vp_end      = 0;
    int       fp_area_w      = 0;
    int       fp_area_h      = 0;
    // THE TWO INKS the live plate is published with (the `waveform_ink` and
    // `waveform_core` tones, waveform_plate_inks, render.h): the sink writes
    // their words (GuiCanvasSink::plate), so they ride the plate BY FIELD,
    // keyed directly like the area's dimensions (architect 2026-10-03). A
    // fingerprint field exists iff it is a render or publication input (the
    // type rule's shape).
    WaveformPlateInks fp_inks{};
    // THE GAIN FIELD the live pixels were rendered under — the derived
    // curve's version where the picture is magnified, 0 where the gate answers
    // flat, the word of the share while the lamp's spring runs
    // (waveform_gain_fingerprint, warp_frame_map_view.h, which owns that
    // rule). A FINGERPRINT FIELD in its own right, keyed directly like the
    // inks: the gain is an input to the tip mapping alone, so nothing else
    // about the plate would move if it changed by itself (the magnification
    // lamp moves no map), and without it a plate rendered at one gain could go
    // on being drawn after the gain changed. The field alone is enough to
    // re-render — no basis freeze and no map term rides with it. PIXELS ONLY —
    // this cache holds a picture, and the gain reaches no sample anywhere.
    uint64_t  fp_gain_hash = 0;
    // false until the first worker completion (or synchronous rebuild) has
    // published live pixels. The flag cache gates on it — it holds no
    // sensible displayed-viewport values before the first waveform paint.
    bool      fp_rendered    = false;
    bool      fp_target      = false;
    uint64_t  fp_warp_frame_map_hash = 0;

    // Layered-paint: the warp_frame_map baked into the live waveform
    // pixels. The flag-cache rebuild reads this to render target-view
    // flags against the same coordinate system the displayed waveform
    // uses (and to stage the displayed hit map), so flags and waveform
    // pixels snap together at the completion swap instead of diverging
    // during the rebuild window — its one consumer. Empty in source view;
    // empty before the first completion has fired.
    std::vector<WarpFrameMapSegment> fp_warp_frame_map;

    // Pending-slot size and fingerprint. The worker renders into
    // pending_columns; the completion handler swaps it into columns and
    // copies pending_fp_* into fp_*. While a render is in flight,
    // pending_fp_* describes what the worker is producing — dirty-detect
    // compares against pending_fp_* (not fp_*) so we don't enqueue a
    // second render for the same target the worker is already working on.
    int              pending_width   = 0;
    int              pending_height  = 0;

    int64_t   pending_fp_vp_start    = 0;
    int64_t   pending_fp_lattice_origin = 0;
    int64_t   pending_fp_vp_end      = 0;
    int       pending_fp_area_w      = 0;
    int       pending_fp_area_h      = 0;
    WaveformPlateInks pending_fp_inks{};
    uint64_t  pending_fp_gain_hash = 0;
    bool      pending_fp_target      = false;
    uint64_t  pending_fp_warp_frame_map_hash = 0;

    // The warp_frame_map the in-flight job is consuming. Set at
    // dispatch alongside the other pending_fp_*; swapped into fp_warp_frame_map
    // at completion.
    std::vector<WarpFrameMapSegment> pending_fp_warp_frame_map;

    // Supersede slot: when dirty-detect sees a new viewport mid-render,
    // it stashes the desired fingerprint here instead of dispatching.
    // The completion handler consumes it — if set, the just-completed
    // pending bounds are discarded (they will be overwritten by the next
    // render) and a fresh job built from supersede_* is dispatched.
    // Cleared at consumption.
    bool      supersede             = false;
    int64_t   supersede_vp_start    = 0;
    int64_t   supersede_lattice_origin = 0;
    int64_t   supersede_vp_end      = 0;
    double    supersede_painter_spp = 0.0;  // the lattice q, like the job's
    int       supersede_area_w      = 0;
    int       supersede_area_h      = 0;
    WaveformPlateInks supersede_inks{};    // GUI-captured plate inks
    uint64_t  supersede_gain_hash   = 0;   // GUI-captured gain field
    bool      supersede_target      = false;
    uint64_t  supersede_warp_frame_map_hash = 0;
    std::vector<WarpFrameMapSegment> supersede_warp_frame_map;
    // The map the bars are cut through under the map's blend, the job's
    // (WaveformJob::cut_map): empty otherwise; its identity rides the
    // fingerprint's map word (compute_waveform_render_inputs).
    std::vector<WarpFrameMapSegment> supersede_cut_map;
    // The superseding job always reads the project's one source audio
    // (WaveformJob.audio), which is fixed for this cache's whole lifetime, so
    // the slot carries no audio pointer or keepalive — the deferred redispatch
    // just names &audio.

    // THE KEPT BARS (architect 2026-11-15; WaveformKeptBars and
    // WaveformKeptPictures, render.h, own the rule, the key, what is not
    // keyed and why, and the thread rule): the producer's rows from one
    // synchronous render to the next, one store for each rest picture, raw
    // and lit (architect 2026-12-02, the magnification's spring), read and
    // written only inside
    // force_synchronous_waveform_rebuild's call of
    // render_waveform_to_plate_columns, on the GUI thread — never named in a
    // worker's job. They live and die with this cache, which lives and dies
    // with the project set's one GuiAudio; forget_plate empties them.
    WaveformKeptPictures kept_bars;

    void forget_plate() {
        columns.rendered         = false;
        pending_columns.rendered = false;
        width  = 0;
        height = 0;
        pending_width  = 0;
        pending_height = 0;
        fp_rendered = false;
        // Poison the pending fingerprint so the next maybe_enqueue tick sees a
        // guaranteed mismatch and re-dispatches — area_w = -1 is impossible for
        // any valid render (compute_waveform_render_inputs rejects area.w <= 0).
        pending_fp_area_w = -1;
        // (The gain field needs no poison of its own: area_w = -1 already
        // guarantees the mismatch, and this cache carries the one poison
        // rather than one per field.)
        supersede = false;
        supersede_warp_frame_map.clear();
        supersede_cut_map.clear();
        fp_warp_frame_map.clear();
        pending_fp_warp_frame_map.clear();
        kept_bars.clear();
    }

    ~WaveformCache() { forget_plate(); }
};

// -- Off-screen pixel cache for the top-strip flag rects ----------------
//
// (The trim's scrim is the canvas list's switch, paint_trim_scrim. This
// flag cache is the one item cache.)
//
// Synchronous main-thread rebuild; the fingerprint's full field list is the
// ONE authoritative copy at maybe_rebuild_flag_cache's declaration below — do
// not restate it here. The cache
// holds the marker/phase-reset flag BOXES ONLY; the paint pass is a pure
// blit. An open editor is the Material chrome's (render.h's EDITING): the
// lane paints every cue as at rest under it.
//
// THE SURFACE HOLDS THE ROWS ITS INK CAN REACH (2026-10-13): the surface's
// width, and the client rows from THE RULER STRIP'S TOP (top_ruler_row_area's
// y, `origin_y`, the surface's first row) through the lane's foot — the
// ruler's strip and the flags' strip, 40 + 56 = 96 device rows on the tablet
// at 200 %, the surface's rows 0 .. 95 (main.cpp's lane table).
// Every flag pixel is
// inside the flags' strip's rows BY THE PAINTER'S OWN CLIP, not by a bound
// on the font: paint_cues (render.cpp) paints every flag's box, its label's
// text and strike under ONE clip of the strip's rows over the waveform's
// columns — a whole rectangle, the strip's top row and its height — so no
// cached flag pixel leaves those rows however far a glyph overshoots (the
// boxes' stamp, CoverageStampPass::round_box, cool_edit_paint.h). The
// ruler's strip above is in the surface as its clean upper boundary, with
// margin, not because anything there is inked by a flag.
// THE PAINTERS WORK IN CLIENT COORDINATES: the rebuild translates its
// context by -origin_y and hands each pass the rows the surface holds as its
// `top_strip_area`, so every published hit rect is client-coordinate,
// and each pass's own clip (clip_to_waveform_columns over those
// rows) bounds its ink to the surface. The blit
// (paint_flag_annotations) lands the surface at (top_strip.x, origin_y),
// clipped to the top strip and to the rows it can hold ink in (FlagCache::
// ink_row, the flags' strip; the rebuild's clear takes the same rows) —
// AND ONLY WHILE ITS ROWS ARE THE LIVE ROWS
// (2026-10-14): origin_y and height equal to the ruler strip's live top and
// the rows from it through the lane's bottom. An act that moved
// those rows before the next tick rebuilt the surface (none runs today: the
// rows ride the scale, applied once at the start) would leave a
// surface blitted at its old origin to stamp the old layout's cues into
// the rows above the ruler, rows no later cue damage repaints; the
// reasoning is at the blit.
// THE BYTES ARE A WHOLE-STRIP SURFACE'S (2026-10-13), by construction: the
// same painters paint the same
// client-coordinate geometry through an integral translation (cairo ignores
// a translation in the font's ctm, and the platform hands on_redraw an
// untranslated context; the direct road,
// direct_pixel_target, carries the translation and the clip list through);
// each pass's clip loses only rows above the marker lane, which its own
// span clip (paint_cues) already excludes; and the blit puts the same bytes on the same client rows — the
// rows above origin_y would hold only transparent pixels, which the OVER
// blit leaves untouched.

// THE LEAD-IN BAND'S ONE RECORD, AS A REAL RECT (architect 2026-11-16, the
// beats; the band 2026-12-03): what paint_phase_reset_lead_in_band hands
// the canvas sink — the box from the reset's exact place to the grain end's
// over the waveform's rows, its real edges in window px, cut to the area —
// or `valid` false where no band shows. THE PAINT AND ITS DAMAGE READ ONE
// GEOMETRY: the painter draws this box, and the rebuild's tail compares two
// of these and damages each one's cells
// (GuiPaintHandler::phase_reset_band_box owns the arithmetic; the record's
// rule is at FlagCache's `band_declared`).
struct GuiPhaseResetBandBox {
    struct Edges {
        double x0 = 0.0;
        double y0 = 0.0;
        double x1 = 0.0;
        double y1 = 0.0;
        bool operator==(const Edges&) const = default;
    };
    bool  valid = false;
    Edges edges{};
    bool operator==(const GuiPhaseResetBandBox&) const = default;
};

struct FlagCache {
    cairo_surface_t* surface = nullptr;
    int              width   = 0;
    int              height  = 0;
    // THE SURFACE'S ORIGIN (2026-10-13): the first client row it holds, the
    // ruler strip's top — row 0 of the surface is this client row (the
    // surface's first, the lane standing from it). Written at every rebuild
    // with the surface it describes; read by the blit, which refuses a
    // surface whose origin or height is not the live lane's. KEYED BY ITS OWN
    // FIELD, fp_origin_y below, so the ruler's top is keyed directly rather
    // than through whatever would move it.
    int              origin_y = 0;
    // THE ROWS THE SURFACE CAN HOLD INK IN (architect 2026-12-09): the flags'
    // strip (top_marker_row_area's rows) cut to the surface, in SURFACE rows
    // from `ink_row` for `ink_rows`, as the last rebuild found it. Every
    // writer of the surface is clipped to the strip's rows — the rebuild's
    // pass (paint_cues' one clip) and the hover's repair
    // (cue_pass_sync_hover, on the pass's own lane) — and every pixel
    // outside them is transparent: a rebuild clears the whole surface where
    // the surface is new or these rows moved, and these rows alone
    // otherwise. So the rebuild's clear and the blit's OVER
    // (paint_flag_annotations) take these rows alone: an OVER of a
    // transparent pixel leaves the pixel under it as it stood.
    int              ink_row  = 0;
    int              ink_rows = 0;

    int64_t   fp_vp_start            = 0;
    int64_t   fp_vp_end              = 0;
    int64_t   fp_lattice_origin      = 0;
    // THE PLATE'S WIDTH these flags were column-mapped at and the rebuild
    // staged as the item basis's (waveform_cache.cpp's wave_w, the
    // published plate's fp_area_w), keyed BY FIELD (2026-11-18): a width
    // change can leave the displayed span untouched —
    // q moves with the width at the whole-song fit (a 160,250-frame piece:
    // 2252 px at q 71.1875 and 2278 px at q 70.375 both span 160,314
    // frames) — and the window width and the scale below, which do move
    // with it, are keyed when the LIVE width changes, which can be a tick
    // before the worker publishes the plate at that width; without this
    // field that publish's inline rebuild would match and keep the old
    // width's mapping and staged basis.
    int       fp_plate_w             = 0;
    int       fp_area_w              = 0;
    int       fp_area_h              = 0;
    // THE SURFACE'S ORIGIN ROW these pixels were laid out at (origin_y above,
    // top_ruler_row_area's y), keyed BY FIELD: every painter works in client
    // coordinates through the -origin_y translation, and the hit rects
    // this rebuild stages are client rows, so a moved origin is a new
    // surface even where the surface's width and height stand (origin_y's
    // comment).
    int       fp_origin_y            = 0;
    bool      fp_target              = false;
    uint64_t  fp_warp_frame_map_hash        = 0;
    // THE GUI SCALE THESE PIXELS WERE LAID OUT AT, as an integer PERCENT
    // (gui_scale_percent(), render.h). Every length of a flag rides the
    // scale — the box, the pole, the label's baseline, the cells'
    // padding — so it is an input to this surface exactly as the viewport and
    // the marker generations are, and it is keyed BY FIELD like the plate's own
    // line width and gain field rather than through whatever else happens to move
    // with it. (fp_area_h moves with the scale too, the strip's lanes being
    // scaled lengths — but that is arithmetic on one window size, not
    // construction; a window
    // geometry where the strip height sat on a floor would leave the whole
    // fingerprint unchanged across a scale change and blit the old flags.)
    int       fp_gui_scale_percent   = -1;
    // THE PALETTE THESE PIXELS WERE PAINTED IN (palette_generation(),
    // render.h — architect 2026-10-03): every flag pixel is a palette color
    // (the flags' fills and inks in every look), so an install (install_palette, at startup alone)
    // re-renders the surface BY FIELD, the scale's
    // shape. (No axis or side colors a cue, so no color needs a field beyond
    // this generation: fp_active_markers_view keys the lane's CONTENT — which
    // column's markers, and which column's half of the history delta — not a
    // color.)
    uint64_t  fp_palette_generation  = 0;

    long long fp_warp_generation    = -1;
    long long fp_phase_reset_generation   = -1;
    uint64_t  fp_drag_overlay_hash        = 0;
    uint64_t  fp_selection_hash           = 0;
    // THE FLAGS UNDER THE PLAYHEAD (architect 2026-12-03; app_state.h's
    // playhead_flags, the one predicate's walk): the listing's indexes whose
    // flag the playhead rests on, selected or not, as this surface paints
    // them — a marker-driven field, the content's, compared whole at every
    // check, so a playhead that comes to rest on or leaves any marker's place
    // rebuilds the lane (the stem record a selected one gives, MarkerStem,
    // staged with it) and one that touches no marker's place moves this
    // field not at all (empty to empty) and rebuilds nothing. ALSO READ BY
    // THE RULER'S PASS: no bar of the playhead stands in the lane while it is
    // not empty (paint_ruler_row), the bar and the flags it yields to thereby
    // one rebuild's state. `playhead_scratch` is the check's list, swapped
    // in.
    std::vector<int> fp_playhead_flags;
    std::vector<int> playhead_scratch;
    // THE CHECK'S LIST, KEPT (architect 2026-12-09): the live lane's answer
    // of playhead_flags with every input its live arm reads, so a check
    // whose inputs all stand copies the answer and maps no marker. THE KEY
    // IS THE WALK'S OWN INPUTS: the column (active_marker_count and
    // active_marker_time_frame's store), BOTH stores' generations (each
    // store's "did anything change" token, monotonic in the one AppState,
    // whose stores are only ever mutated in place), the map the flags are
    // placed through (null, or its breakpoints' bytes), and the playhead's
    // place as painted (playhead_shown_sample, the one value the predicate
    // compares every flag with; its own inputs, the cursor and the map's
    // blend, are read whole each check). KEPT ONLY WHERE THE LIVE ARM READS
    // NO MORE: no drag (whose proposal moves the dragged flags) and no `h`
    // view (whose items this rebuild builds), each of which walks whole and
    // leaves the kept answer as it stood. Written and read by
    // maybe_rebuild_flag_cache's check alone.
    struct PlayheadFlagsKept {
        bool      valid           = false;
        char      markers_view    = '\0';
        long long warp_gen        = -1;
        long long phase_reset_gen = -1;
        double    shown           = 0.0;
        bool      mapped          = false;
        std::vector<WarpFrameMapSegment> map;
        std::vector<int>                 under;
    };
    PlayheadFlagsKept playhead_kept;
    // THE LANE'S MOTION AS THIS SURFACE PAINTS IT (render.h's
    // FlagWidthMotions, THE COLUMN'S SWITCH; architect 2026-12-04): its
    // share while it runs, -1 at rest — a marker-driven field, the
    // content's, so every frame that steps the share re-lays the lane whole
    // at it (the incoming flags at their share, the outgoing record at what
    // stands of it), and the frame after it lands paints every flag whole.
    double           fp_lane_share = -1.0;
    // THE MOVES' SHOWN PLACES AS THIS SURFACE PAINTS THEM (render.h's
    // FlagWidthMotions, A MOVE; architect 2026-12-04): their word while they
    // run (FlagWidthMotions::moves_word), 0 at rest — a marker-driven field,
    // the content's, so every frame that steps them re-lays the lane at
    // them, and the frame after the last lands paints every flag at its
    // committed place.
    uint64_t         fp_move_word = 0;
    char      fp_active_markers_view      = '\0';
    // ITERATION MODE IS A FIELD (2026-08-01): the flags CARRY TEXT, and the
    // mode changes what an eligible flag paints — the two bound cells beside
    // it, exactly when this bit is on; `i` damages the top strip but
    // the rebuild is fingerprint-guarded, so without this field the damage
    // would repaint the same cached bytes.
    // IT HOLDS THE COLUMN'S VERDICT (2026-09-10; iteration_column_lit
    // asked of the painted column, waveform_cache.cpp), not the bare mode bit:
    // the mode is lit for ONE column — the one the user is standing in, the
    // switch being locked while the lamp is on — and the other paints no
    // cells, so this field says what this surface shows.
    bool      fp_iteration_mode           = false;
    // (NO ADDRESSED CELL: the selected look is the whole flag's, not a
    // segment's (architect 2026-11-04, render.h's THE STATES), so the
    // axis paints nothing here; the focus it belongs to is keyed by
    // fp_selection_hash.)
    // THE HISTORY MODE'S NINE INPUTS (the `h` view — AppState::HistoryMode).
    // While it stands this surface carries the shown commit's DELTA instead of
    // any live marker, so what it must contain is decided by: whether the mode
    // stands at all (entering and leaving both swap the whole lane), WHICH
    // commit is shown (`,` / `.` step it), WHICH READING of it is shown (the two
    // compare modes, the Cumulative toggle switching them), which diff flag holds the mode's
    // focus and WHICH ARE SELECTED
    // (color swaps, exactly as the live selection
    // hash is a field for the live lane), and WHICH SESSION those are indices
    // into.
    //
    // THE SESSION GENERATION IS ONE OF THEM BECAUSE THE OTHERS REPEAT. The
    // delta of a given commit is fixed for a session's lifetime, but a session
    // is not: every visit opens on index 0 with the focus its entry seats
    // (none, or the item on an unmoved playhead) and the
    // iterative reading, so two sessions of the same piece are
    // indistinguishable in the other four fields — and a
    // close and a reopen delivered in one dispatch batch reach this fingerprint
    // as a single edge, with `active` never observed false. The counter (bumped
    // by open_history_mode_fresh, the one entry owner, and carried across a
    // close) is what makes every visit its own fingerprint, so the previous
    // session's diff flags cannot be blitted on over the new one's.
    //
    // AND THE COMPARE READING IS THE FIFTH: a commit has TWO
    // deltas — forward against the next-newer item, and against the frozen live
    // now side — and every other field can be identical across a switch (same
    // session, same index, focus cleared to the same -1 or seated by the
    // coincidence auto-select on the same ordinal). Without it the lane
    // would keep blitting the reading the user just switched away from, and the
    // two would cross-blit freely as he switched back and forth. (At the NEWEST
    // index the two deltas coincide, so a switch there redraws the same lane;
    // this field does not know that and does not need to.)
    //
    // AND THE MULTI-SELECTION IS THE SIXTH: the mode's own selected
    // set gives its flags the selected look exactly as the focus does, so a click
    // that changes membership changes what this surface must contain — the live
    // lane's fp_selection_hash applied to the mode's own list. Hashed rather
    // than counted, since a range replace can leave the size untouched while
    // naming different flags.
    //
    // AND THE WALK'S SIZE IS THE SEVENTH (the streaming prefetch): the walk
    // GROWS under a live session, and the arrival that
    // matters most moves no other field here — a view opened before member 0
    // arrives stands at index 0, focus -1, one generation, one reading, and an
    // EMPTY lane, and the delta it must now draw appears with nothing else
    // changing. Counted rather than hashed: membership only ever appends, so the
    // size is the whole of what can differ.
    //
    // AND THE WALK SOURCE IS THE EIGHTH, ITS POSITION THE NINTH:
    // the view reads TWO walks, so which one is
    // displayed is a content fact of its own — a switch between them can leave
    // index, focus, generation, reading and count every one of them unchanged
    // while the lane's whole content changes — and the LOCAL walk's `,` / `.`
    // moves its own position field, which no other input here mirrors. The local
    // walk's SIZE needs no field beside them: it is built from the two undo
    // stacks' sizes, captured at entry and frozen for the visit, unlike the
    // commit walk's streaming one.
    bool               fp_history_active     = false;
    std::size_t        fp_history_index      = 0;
    int                fp_history_focus      = -1;
    unsigned long long fp_history_generation = 0;
    GuiHistoryCompare  fp_history_compare    = GuiHistoryCompare::Iterative;
    uint64_t           fp_history_selection_hash = 0;
    std::size_t        fp_history_commit_count   = 0;
    GuiHistoryWalkSource fp_history_source   = GuiHistoryWalkSource::Commit;
    std::size_t        fp_history_local_index    = 0;

    // THE REBUILD'S DAMAGE RECORD (architect 2026-11-16, the beats; the rule
    // and its one reader at maybe_rebuild_flag_cache's tail,
    // waveform_cache.cpp): what the last rebuild left, held so the next one
    // can damage what it changed and nothing else. No fingerprint field: it
    // describes the pixels, it does not key them.
    //   `layout_stands` — a rebuild has completed on this surface, so the
    //     layout the cue pass last left (render.cpp's CuePassScratch) is
    //     the one this surface shows. False cold, and put out by every call
    //     that returns before a rebuild could run (a load in flight, no
    //     audio, no plate, no surface rows): frames painted through such a
    //     state blit no cues and build no lead-in band, so the first rebuild
    //     after it declares the whole area.
    //   `stem_mark` — the tone word of the stem record the last rebuild
    //     staged (its flag's fill at the weight and hold it was painted at,
    //     GuiPaintHandler::stem_tone_word), none where it staged none: the
    //     whole of what the record gives the playhead's line, which stands at
    //     the cursor's own place (paint_playheads).
    //   `band_declared` — the lead-in band's box as the last rebuild's
    //     tail computed it: THE GEOMETRY THE LAST DECLARED DAMAGE LEFT THE
    //     SCREEN CONSISTENT WITH. THE BAND IS PAINTED LIVE from app state at
    //     every list build, not from anything this rebuild stages, so a
    //     frame can draw a geometry no rebuild has compared — a frame served
    //     between a write and the tick's rebuild, or the frame that promotes
    //     a changed item map. Every frame is drawn whole and swapped plain
    //     (GuiGlCanvas::present_frame), so the screen never holds two
    //     geometries; what such a frame leaves is a picture neither record
    //     names, and a rebuild whose two records agree would then declare
    //     nothing and invite no frame to replace it.
    //     `band_drawn_undeclared` is raised by the list build that drew it
    //     (paint_phase_reset_lead_in_band; build_canvas_list's arm without
    //     audio), and while it stands the next rebuild that runs declares the
    //     whole area — conservative wide damage, which invites the frame that
    //     draws the newest band — and puts it out.
    //   `damage_scratch` — the rects a rebuild is about to declare, kept
    //     across rebuilds for its capacity; `hover_damage_scratch` the
    //     lanes' comparator's two roads' (GuiPaintHandler::damage_lane_hovers,
    //     sync_lane_hovers) the same.
    bool                   layout_stands = false;
    std::optional<uint32_t> stem_mark;
    GuiPhaseResetBandBox   band_declared;
    bool                   band_drawn_undeclared = false;
    std::vector<GuiRect>   damage_scratch;
    std::vector<GuiRect>   hover_damage_scratch;

    void destroy_surface() {
        if (surface) {
            cairo_surface_destroy(surface);
            surface = nullptr;
        }
        width    = 0;
        height   = 0;
        origin_y = 0;
    }

    ~FlagCache() { destroy_surface(); }
};

// -- GuiPaintHandler -----------------------------------------------------
//
// Extracted from main.cpp's set_on_redraw / set_on_resize lambdas.
// Reference members map to the long-lived state the paint code reads.
// The struct is constructed once, then the original lambda registrations
// become one-line calls into these methods.
struct GuiPaintHandler {
    AppState&          app;
    const GuiAudio&    audio;
    GuiPlayback&       playback;
    WaveformCache&     wf_cache;
    FlagCache&         flag_cache;
    GuiWaveformWorker& waveform_worker;
    GuiPlatform&       gui;

    GuiPaintHandler(AppState&          app_,
                    const GuiAudio&    audio_,
                    GuiPlayback&       playback_,
                    WaveformCache&     wf_cache_,
                    FlagCache&         flag_cache_,
                    GuiWaveformWorker& waveform_worker_,
                    GuiPlatform&       gui_)
        : app(app_),
          audio(audio_),
          playback(playback_),
          wf_cache(wf_cache_),
          flag_cache(flag_cache_),
          waveform_worker(waveform_worker_),
          gui(gui_) {}

    void on_redraw(cairo_t* cr, int x, int y, int w, int h);
    void on_resize(int w, int h);

    // Dirty-detect. Compares the current desired waveform
    // fingerprint against pending_fp_* (the fingerprint the worker is
    // producing, or the last published live fingerprint when idle).
    // - Equal: return; the worker is already producing the right pixels
    //   (or has just produced them).
    // - Different and worker idle: dispatch a fresh render job, updating
    //   pending_fp_* to the desired fingerprint and allocating/reusing
    //   the pending surface.
    // - Different and worker busy: set the supersede slot so the
    //   completion handler dispatches a fresh job for the latest
    //   fingerprint at completion time.
    // Called from on_tick.
    void maybe_enqueue_waveform_render();

    // Invoked from the worker's DoneCallback (which fires on the
    // main thread, via the eventfd handler the platform layer routes
    // through GuiWaveformWorker::on_completion_event). Either dispatches
    // a supersede job, or swaps the pending surface into the live slot
    // and invalidates the waveform area.
    void on_waveform_render_done(bool ok);

    // THE OPEN'S FIRST PICTURE IS COMPLETE (the presentation hold, platform.h's
    // head; architect 2026-10-27, "withhold the painting until it's ready to
    // paint the whole thing"): the live plate is PUBLISHED and is THE LIVE
    // VIEW'S — a worker completion or a synchronous rebuild has published
    // (fp_rendered), no rebuild is owed, and every fingerprint field of the
    // published plate equals what compute_waveform_render_inputs answers for
    // the live state now (the fingerprint's members, the roster at the fp_ fields above, which
    // maybe_enqueue_waveform_render compares), so no plate is missing, stale or still on the worker. Its one
    // caller is the loop's tick, asked only while the hold stands and only
    // once the project's load has returned (which applied the restored
    // camera, tab and views — the load's own tail); the caller pays an owed
    // rebuild first (flush_owed_waveform_rebuild), since a hold paints no
    // frame whose pre-paint hook would pay it. WHY THE PLATE ALONE IS THE SET,
    // each other part of the first picture checked against it (2026-10-27):
    //   * THE MARKER LANE: the flag cache rebuilds INLINE at both plate
    //     publishes against the fingerprint just published, and the tick runs
    //     its fingerprint-guarded rebuild ahead of this ask, so the lane is the
    //     plate's by construction; the displayed hit map it stages is promoted
    //     by the releasing frame's on_redraw.
    //   * A TARGET-VIEW OPEN: the plate's map is the warp map this predicate's
    //     own inputs build synchronously (the memoized target map), so the
    //     plate it waits for is the target picture; the target RENDER the
    //     load dispatches feeds playback, no pixel of the plate.
    //   * THE GAIN: the magnification bit is seated from the device key
    //     before the load, at rest at its end
    //     (GuiInputHandler::seat_waveform_magnification, architect
    //     2026-12-07), so the field this predicate waits for is the seated
    //     lamp's from the first plate on, and the first released plate is
    //     the magnified one wherever MAGNIFY is stored lit. THE PEAKS PYRAMID
    //     AND THE GAIN CURVE are both members of the load (GuiAudio::load,
    //     read from the `.peaks` cache or built there), before this can be
    //     asked.
    //   * THE SCORE PAGE: the viewer is closed at every open (its opener is
    //     the one writer of its standing bit); its pages decode when it opens.
    //   * NO WAVEFORM ROWS (2026-10-28): where waveform_area has
    //     no rows or no columns (compute_waveform_render_inputs's empty-area
    //     arm; a schema-legal lane stack past the window, waveform_area's
    //     owner comment), no route ever renders a plate, so none is owed:
    //     the predicate answers TRUE and the clipped picture is complete.
    // What may still change after the first picture is STATE, never a part of
    // the picture arriving: the GitHub check's and the history prefetch's
    // verdicts, the score soundtrack's readiness and the target render's
    // completion each move a published section of the chrome when they land
    // (ui_snapshot.h).
    bool live_plate_published() const;

    // Dirty-detect for the flag-rect cache. Called from on_tick
    // AFTER maybe_enqueue_waveform_render so both layers (waveform,
    // flags) key off the same wf_cache.fp_* and snap together at the
    // waveform's completion swap. THE ONE AUTHORITATIVE FINGERPRINT FIELD LIST
    // (26 fields, derived off the compare in
    // maybe_rebuild_flag_cache — other sites state only a pointer here):
    //   - GEOMETRY, six fields off the displayed plate (wf_cache.fp_*):
    //     fp_vp_start, fp_vp_end, fp_target, fp_warp_frame_map_hash,
    //     fp_lattice_origin (architect 2026-10-31) — no flag pixel reads the
    //     lattice (the flags place by displayed_column_at's offsets), but the
    //     rebuild STAGES the displayed basis, the lattice origin with the
    //     span (AppState::displayed_lattice_origin), so a plate that moved
    //     its lattice alone must re-stage — and fp_plate_w, the plate's
    //     width, which the flags are column-mapped at and the rebuild stages
    //     as the item basis's width: a width change need not move the span
    //     (fp_plate_w's own comment);
    //   - GEOMETRY, three fields off the LIVE surface (not the plate —
    //     this surface holds strip rows, not the waveform): fp_area_w the
    //     surface's width (top_strip_area's), fp_area_h the surface's height,
    //     the ruler strip's top through the lane's bottom (2026-10-13,
    //     FlagCache's head), and fp_origin_y that top's client row, keyed
    //     by its own field (2026-11-02);
    //   - THE SCALE, one field read live off render.h: fp_gui_scale_percent —
    //     every flag dimension rides the scale, so the axis is keyed BY FIELD
    //     rather than left to ride whichever strip dimension happens to move
    //     with it (2026-08-29) — the flag's lengths among them, constants
    //     of the scale (render.h's A MARKER IS A FLAG); the
    //     label's em is fixed for the process and needs no field
    //     (gui_font.h's THE SIZES);
    //   - THE PALETTE, read live: fp_palette_generation (render.h's
    //     palette_generation — every flag pixel a palette color, 2026-10-03);
    //   - MARKER-DRIVEN, five read live from app state: fp_warp_generation,
    //     fp_phase_reset_generation, fp_drag_overlay_hash,
    //     fp_selection_hash, fp_active_markers_view (no lattice field: the
    //     phase-reset column strikes nothing, architect 2026-11-17);
    //   - CONTENT, one more: fp_iteration_mode (it changes what the flags
    //     SHOW — the bound cells);
    //   - THE HISTORY MODE, NINE:
    //     fp_history_active, fp_history_index, fp_history_focus,
    //     fp_history_generation, fp_history_compare,
    //     fp_history_selection_hash, fp_history_commit_count,
    //     fp_history_source and fp_history_local_index — the `h` view replaces
    //     the lane's whole content, so these decide it as completely as the
    //     marker-driven fields decide the live one; the generation is what
    //     distinguishes two SESSIONS that agree on the others (a close and a
    //     reopen this pass never sees between), the compare bit what
    //     distinguishes ONE MEMBER'S TWO DELTAS (iterative forward against the
    //     next-newer item, cumulative against the frozen now side), the SOURCE
    //     what distinguishes THE TWO WALKS (the committed history and the
    //     session's own STATE TIMELINE — the model is GuiHistoryLocalWalk's,
    //     history_diff.h — whose positions are two different fields),
    //     the selection hash what distinguishes two membership states of one
    //     shown delta (the mode's multi-selection, whose members wear the
    //     selected look).
    // An open editor is no field: it is the Material chrome's, and the lane
    // stands as at rest under it. Rebuilds are synchronous (sub-millisecond at observed
    // flag counts). This rebuild is the SOLE item-basis STAGE site — see the
    // staging comment at its tail in waveform_cache.cpp.
    // ITS DAMAGE (architect 2026-11-16, the beats; the rule at its tail,
    // waveform_cache.cpp): WHAT IT CHANGED — the cues, the playhead's line
    // where its stem's tone changed, the bar where the flags under the
    // playhead changed and the lead-in band's box that differ from the
    // rebuild before — where the miss is in the CONTENT fields alone (both
    // store generations, the drag overlay hash, the selection hash, the
    // flags under the playhead),
    // and the whole waveform area with the viewport's lanes for every other
    // field, a first build and each state its tail names.
    void maybe_rebuild_flag_cache();
    // THE MOST RECTS A REBUILD DECLARES ITS CHANGE AS (the tail's last
    // resort): past this many the change is declared as the whole area.
    // Each damage rect is one on_redraw
    // call (GuiPlatform::invalidate_surface_rect's note), so a rebuild that
    // changed many things at once — a restore, a select-all's flags — is
    // cheaper whole. Twelve holds a
    // marker drag's frame under a band — the cue and the band's box before
    // and after, three before any are united (the playhead's line riding
    // the drag is the tow's own damage) — and a value drag's tied cues.
    static constexpr std::size_t kFlagRebuildNarrowRects = 12;

    // Resolve the history mode's CURRENT commit into app.history_mode.flags, the
    // painted-order list the lane's diff pass consumes. Called from
    // maybe_rebuild_flag_cache's history arm and nowhere else, so the list is
    // rebuilt exactly when the surface that shows it is — one producer for the
    // flags, their hit rects and their stem record alike. A commit whose delta cannot
    // be resolved (an out-of-range index, an unavailable session) yields an
    // empty list, which paints an empty lane rather than a stale one.
    void rebuild_history_diff_flags();

    // Force a synchronous waveform rebuild + fp_vp_* update for a user-driven
    // viewport jump. Renders into the live surface on the calling (main)
    // thread and publishes the displayed fingerprint immediately, so a
    // same-tick flag rebuild reads the current viewport instead of the lagging
    // async one. This is the route for EVERY user-driven viewport change,
    // PANNING INCLUDED (architect 2026-07-26 — moving and resting plates come
    // off one code path;
    // see the routing rules at the definition). Undriven changes — resize, the
    // launch load, the preview completion's repaint — stay on the worker;
    // PLAYBACK'S CAMERAS ride this route (2026-09-02: the vanishing playhead
    // line — the reasoning is at Viewport::center_off_screen_launch), the
    // follow scroll's frames riding apply_strip_drag_zoom's kick
    // (Viewport::follow_scanner).
    // ONE PER FRAME (2026-10-13): a kick OWES it (owe_waveform_rebuild)
    // and the pre-paint hook runs it (flush_owed_waveform_rebuild); a run by
    // any road discharges the debt. The rule is at Viewport::kick_waveform_sync.
    void force_synchronous_waveform_rebuild();

    // THE OWED REBUILD (architect 2026-10-13; the rule and its flush sites at
    // Viewport::kick_waveform_sync's declaration, viewport.h).
    // owe_waveform_rebuild: kick_waveform_sync's road (the callback wired in
    // main.cpp) — marks the synchronous rebuild owed and declares the rect the
    // rebuild declares (the surface's top through the waveform's bottom,
    // damage_window_top_rows), so the frame that runs it is scheduled whether
    // or not the kicking route damaged anything of its own.
    // flush_owed_waveform_rebuild: runs the owed rebuild now, a no-op when
    // none is owed — the pre-paint hook's tail (main.cpp), and the event-time
    // readers of what the rebuild publishes, each naming its read at its site.
    void owe_waveform_rebuild();
    void flush_owed_waveform_rebuild();

    // THE GL CANVAS'S FRAME BOUNDARY (2026-10-13, canvas_sink.h): clears the
    // two per-frame bits on_redraw's canvas block keeps — the list's clip
    // written, the list built — so the next frame's first damage rect writes
    // the clip again and its first rect meeting the canvas's paint area
    // builds the list. Called from the pre-paint hook (main.cpp), the one
    // seat that opens every painted frame.
    void begin_canvas_frame();

    // THE PLATE PAINT BASIS: vp_start and samples-per-pixel LOCKED
    // to the published plate (wf_cache.fp_*) while the worker rebuilds against a
    // viewport change, so every live overlay stays
    // registered with the cached pixels instead of the not-yet-painted live
    // viewport. This is the ONE authoritative enumeration of the
    // PLATE-REGISTERED overlays (derived by grep over this accessor's
    // callers): the phase-reset lead-in band (through
    // phase_reset_overlay_band), the ruler pass (its dots, its digits, the
    // playhead's bar and the hover's bar, paint_ruler_row), the
    // cursor playhead, the scanner — plus its two per-frame narrow damage sites in
    // main.cpp and the two seams wired there (plate_playhead_column_,
    // plate_scanner_x_) — the strip-drag anchor and the waveform's hover
    // line (hover_line_x, paint_hover_line); and ONE INPUT READER (architect
    // 2026-09-24, strictly as painted), the waveform-lane playhead step's
    // hold, which takes the cursor's prior column as the cursor pass painted
    // it (GuiInputHandler::run_waveform_lane_playhead_step). Other sites
    // state only their own
    // class plus a pointer here. The playhead's line takes its stem's tone
    // from the flag painter's own record, staged with the flags it
    // describes (paint_playheads).
    // spp is the q the published span over fp_area_w gives back
    // (recovered_painter_spp, warp_frame_map_view.h: the plate's own q at
    // any width), and falls back to the LIVE painter_samples_per_pixel when
    // no plate has published a span yet (fp_area_w <= 0, cold before the first
    // completion). The ONE owner of that recipe; each caller keeps its own
    // spp <= 0 guard where it has one.
    //
    // NAMED FOR ITS EPOCH (architect 2026-07-30). This accessor and the free
    // item_viewport_basis(app, audio) (app_state.h) are two owners of two
    // coordinate epochs (the mechanism/lifecycle split is stated at
    // item_viewport_basis), and their names keep them apart: one spelling
    // for both would let C++ name lookup resolve the unqualified call to
    // THIS one inside the class scope, and a grep could not tell which
    // basis a site rides.
    //
    // PUBLIC because the playheads' narrow DAMAGE sites need it: damage follows
    // the basis of the pixels it erases, and the sites that can see a
    // GuiPaintHandler resolve their columns here rather than on the live
    // viewport (the rule and the per-site shape table live at playhead_pixel_x,
    // app_state.h). Read-only geometry, no state touched.
    struct PlateViewportBasis {
        double  vp_start = 0.0;
        double  spp      = 0.0;
        // THE LATTICE the plate was placed on (wf_cache's
        // fp_lattice_origin, published with fp_vp_start, cold 0 beside it):
        // the frame->column placement's third term (displayed_column_at),
        // so a mark on this basis stands in the pixel columns the plate's
        // bars were placed in.
        int64_t lattice_origin = 0;
    };
    PlateViewportBasis plate_viewport_basis() const;

    // THE WAVEFORM'S HOVER LINE'S PLACE, DERIVED (architect 2026-11-21; the
    // rule at render.h's render_hover_line, the state at
    // AppState::HoverLine): the exact place, device px from waveform_area's
    // left edge, the line stands at for the stored gate answer
    // (AppState::HoverLine::place), the pointer's real place and the picture
    // standing now, or none — what paint_hover_line draws, and what the one
    // setter (GuiInputHandler::set_hover_line) compares with the place it
    // last declared. PUBLIC for that setter, as plate_viewport_basis for the
    // playheads' damage sites: damage follows the basis of the pixels it
    // erases. Read-only geometry, no state touched.
    std::optional<double> hover_line_x() const;
    // THE HOVER'S BAR'S PLACE, DERIVED (architect 2026-11-21, the bar
    // 2026-12-03; the rule at render.h's render_hover_line): hover_line_x's
    // place where the stored gate answer is Tap, the tap would PLACE THE
    // PLAYHEAD and the place is not the playhead's own, none otherwise — THE
    // BAR STANDS IFF THE LINE IS A TAP'S THAT PLACES IT ELSEWHERE: with the
    // barrel held (Anchor) the line previews the zoom anchor's stem, which
    // has no bar; over the main page's waveform's lower half the tap
    // auditions from the place and places no playhead (architect 2026-11-24:
    // "hover should lose the playhead triangle below the midline"), asked by
    // the press's own half test (waveform_lower_half, render.h) — the line
    // itself stays there; at the playhead's own place the hover draws
    // nothing. The `h` view has no halves, so its bar stands over the whole
    // waveform. ONE PLACE for the line and its bar. What paint_ruler_row
    // paints and the setter compares (AppState::HoverLine's
    // `handle_declared_x`).
    std::optional<double> hover_handle_x() const;
    // THE BAR'S BOX IN THE LANE at the waveform's column `col` (offset from
    // waveform_area's left edge) — ONE FUNCTION FOR THE PLAYHEAD'S BAR AND
    // THE HOVER'S, the same shape (render.h's THE PLAYHEAD IS THE SLIDER'S
    // HANDLE): the columns [col − reach, col + reach) of the painted reach
    // (handle_paint_reach_px) cut to the waveform's columns on the plate's
    // published width (the ruler walk's wave_w), over the bar's lane rows,
    // from the lane's top to the flags' strip's foot; empty where no bar can
    // paint. The playhead's bar's cull in
    // paint_ruler_row, the hover's bar's cull and record there, the hover's
    // bar's damage (GuiInputHandler::set_hover_line) and the bar's damage
    // where the flags under the playhead change (maybe_rebuild_flag_cache's
    // tail).
    // The column is the containing pixel of the place's exact x for the
    // hover's bar (input_core.h's containing_pixel: the x within
    // [col, col + 1), its real interval inside the reach) and
    // playhead_pixel_x's for the playhead's (the x within half a px of it).
    // PUBLIC for that setter.
    GuiRect lane_handle_box(int col) const;

    // THE MARKER'S FACE AS PAINTED (architect 2026-11-21; the
    // rule at AppState::FaceFades' THE MARKER'S FACE). PUBLIC for the
    // faces' clock (GuiInputHandler::tick_face_fades) and the pre-paint
    // hook (main.cpp), as hover_line_x is for the line's setter.
    //   cue_hover_of — THE LANE'S HOVER FOR A PASS (CueLaneHover, render.h):
    //     the listing the lane lists now (marker_lane_listing) and each cue's
    //     weight, its marker face's (AppState::FaceFades) — the stored
    //     mix's Hover weight, or its look at once with no record —
    //     read off a table of the few marker faces that are not at rest,
    //     refilled at each call (`lane_hover_weights_`). The one reader of
    //     the records for every cue painter: the rebuild's pass
    //     (maybe_rebuild_flag_cache) and the two roads below.
    //   THE TWO ROADS OF ONE COMPARATOR — every cue the flag cache shows at
    //   a weight that is not its face's now, its own extent over the lane's
    //   rows — nothing else:
    //   damage_lane_hovers — THE CLOCK'S, at the end of every 5 ms tick
    //     (tick_face_fades): COMPARE AND DAMAGE ONLY (cue_pass_hover_damage)
    //     — no cue repainted, so while a cue's painted weight differs from
    //     its face's each tick declares its extent again, the same rect,
    //     which the damage list merges by containment; its cost a walk of
    //     the laid-out cues and one boxes' layout, no paint. The damage
    //     invites the frame. ONE WEIGHT AS PAINTED IS WRITTEN HERE: a
    //     changed cue whose extent has no pixel on the waveform's columns
    //     is retired at once (cue_hover_regions), no pixel of the cache
    //     depending on it, so no frame is asked for it and the at-rest
    //     exit is reached.
    //   sync_lane_hovers — THE FRAME'S, run by the pre-paint hook
    //     (main.cpp) AFTER the frame's settle (settle_face_fades) AND AFTER
    //     THE OWED PLATE REBUILD (flush_owed_waveform_rebuild; architect
    //     2026-11-21), where a frame about to paint may still add
    //     damage (GuiPlatform::paint_one_frame runs the hook before it reads
    //     the damage list): those cues REPAINTED into the cache in place
    //     (cue_pass_sync_hover: their own extents, never a rebuild) at the
    //     weights of that moment and their extents damaged — ONE REPAINT OF
    //     THE CACHE PER FRAME, so a frame shows every cue at the stored mix
    //     of the moment its hook ran. A rebuild in the same hook already
    //     painted those weights (the pass reads cue_hover_of), so the sync
    //     after it repaints nothing: no repaint lands in a cache the hook
    //     then replaces.
    //   Both only on a cache whose layout stands (the rebuild's record): a
    //   cache that does not is rebuilt whole, reading the weights, by the
    //   next rebuild. BOTH RETURN AT ONCE AT REST (lane_cues_rest): no
    //   Marker record, no hovered marker, no held flag, no laid-out flag
    //   painted lit, held or short of whole (cue_pass_hovered_cues,
    //   cue_pass_held_cues, cue_pass_partial_cues), no flag's corners in
    //   motion (AppState::flag_corners) and no flag entering, exiting or
    //   resizing (AppState::flag_widths) — every weight is then 0, every hold none,
    //   every corner its state's, every flag whole and every flag painted
    //   so —
    //   so a resting app walks neither the laid-out cues nor
    //   the records past that one walk.
    //   lane_cues_rest — that one walk of the records.
    //   damage_hover_changed_stem — both roads' last step: the playhead's
    //     line damaged whole where the walk found the weight or hold of the
    //     stem record's flag moved (the line under a selected flag is its
    //     stem in its fill as painted, stem_tone_word; architect 2026-12-03),
    //     so the frame that shows the flag's new mix draws the line's.
    CueLaneHover cue_hover_of();
    void         damage_lane_hovers();
    void         sync_lane_hovers();
    void         damage_hover_changed_stem();

    // THE TRIM'S TWO FLAGS (render.h's THE TRIM'S TWO FLAGS, the picture;
    // AppState::trim_flag_selected, the behavior), definitions in
    // paint_handler.cpp:
    //   trim_flags_now — THE LAYOUT AS STATE STANDS NOW, the one input of
    //     its five readers (the stems' pass the fourth, the hover line's
    //     yield to the stems the fifth): no flag where they
    //     do not stand (trim_flags_stand) or have no places
    //     (trim_flag_places); else both laid (lay_trim_flags) at the shown
    //     pair's places on the ruler's strip,
    //     each in its look — selected or not, the hover's weight as its face
    //     stores it (AppState::FaceFades, no clock read), its hold.
    //   trim_stem_word — the playhead's line's tone where it is a selected
    //     trim flag's stem (trim_flag_under_playhead): that flag's fill as
    //     painted in `layout`; none elsewhere.
    //   damage_trim_flags — THE COMPARATOR, at the end of every tick (main.cpp,
    //     after the faces' clock) and ahead of every frame (the pre-paint
    //     hook, after the lanes' repaint): the layout and the stem's tone now
    //     against the ones it last declared; each flag that paints otherwise
    //     its old and new boxes over the ruler's strip and its old and new
    //     stems from the ruler's strip's foot down the waveform (its place and
    //     its tone are its stem's), and a stem tone that
    //     arrived, left or changed the playhead's line's cells and the bar's
    //     box in the lane. So every change of the flags — the store, the
    //     camera, the selection, a hover's step, a hold — owes its damage at
    //     one seat, whatever wrote it; nothing at rest.
    TrimFlagsLayout         trim_flags_now() const;
    std::optional<uint32_t> trim_stem_word(const TrimFlagsLayout& layout) const;
    void                    damage_trim_flags();
    // THE TRIM FLAGS' CORNERS' MORPHS STARTED, TURNED OR LANDED against the
    // layout the comparator last declared (the rule at the definition); its
    // one caller the head of damage_trim_flags.
    void                    seat_trim_flag_corners();
    // WHETHER THE LEAD-IN'S BAND RIDES ITS FLAG'S MOTION THIS FRAME
    // (lead_in_band_shown's `moving`; render.h's THE PHASE-RESET LEAD-IN
    // BAND): the tick's question (GuiInputHandler::tick_flag_move), which
    // then declares the waveform's area. False at once where no flag record
    // stands.
    bool lead_in_band_moving() const;

private:
    TrimFlagsLayout         trim_flags_declared_{};
    std::optional<uint32_t> trim_stem_declared_;
    bool lane_cues_rest() const;
    std::vector<std::pair<CueKey, double>> lane_hover_weights_;
    // THE RULER WALK'S PAINTED RUNS, window x [x0, x1) — each number's
    // advance box, which the dots' clearance reads (paint_ruler_row): kept
    // scratch, refilled at each walk.
    std::vector<std::pair<double, double>> ruler_runs_;
    // THE DEBT (2026-10-13): set by owe_waveform_rebuild, cleared at the head
    // of force_synchronous_waveform_rebuild by whichever road runs it. While it
    // stands the worker's dirty-detect stands down (maybe_enqueue_waveform_render's
    // head): the owed rebuild publishes the live fingerprint before the next
    // paint, so a job dispatched in between would only be drained unfinished.
    bool waveform_rebuild_owed = false;

    // THE GL CANVAS'S PER-FRAME BITS (begin_canvas_frame above, on_redraw's
    // canvas block): the frame's list clip written, and the frame's list
    // built.
    bool canvas_frame_seen = false;
    bool canvas_list_built = false;
    // THE CANVAS PAINT AREA'S KNOWN-CLEAR RECORD (2026-10-14; the rule at
    // on_redraw's canvas block, where the CLEAR it spares stands). Between
    // painted frames: `canvas_clear_known` — every backbuffer pixel of
    // `canvas_clear_area` (the last painted frame's paint area, client px)
    // is 0. Through a frame, the summary the next frame's first rect folds
    // into it: `canvas_clear_open` (a painted frame's summary is pending),
    // the frame's decision `canvas_clear_skip` (it clears nothing), and
    // whether a rect of it covered the area whole (`canvas_clear_covered`).
    // on_resize forgets it.
    bool            canvas_clear_known   = false;
    GuiRect         canvas_clear_area{0, 0, 0, 0};
    bool            canvas_clear_open    = false;
    bool            canvas_clear_skip    = false;
    bool            canvas_clear_covered = false;
    // The frame's draw list from the canvas passes, through the sink, in
    // on_redraw's paint order (the definition, paint_handler.cpp).
    void build_canvas_list(GuiCanvasDrawList& frame, bool plate_branch);

    // Waveform fingerprint inputs derived from current app state. This is
    // the single source of truth for the desired waveform fingerprint —
    // both maybe_enqueue_waveform_render (async path) and
    // force_synchronous_waveform_rebuild (sync path) consume it. The
    // on_redraw consumer-side derivation must stay in sync with this
    // helper.
    struct WaveformRenderInputs {
        int64_t  vp_start      = 0;
        // The camera's lattice origin (AppState::viewport_lattice_origin):
        // a render input (the bars' placement and stored range) and a
        // fingerprint field.
        int64_t  lattice_origin = 0;
        int64_t  vp_end        = 0;
        // The PAINTER's samples-per-pixel (painter_samples_per_pixel, the one
        // owner) — the same q clamp_viewport_start snaps the viewport onto. The
        // renderer needs the exact double, not a re-derivation from vp_end -
        // vp_start, because the viewport's lattice — and with it the bars'
        // rung and placement — is defined in terms of it.
        // vp_end above stays: it is a FINGERPRINT input and unrelated to this.
        double   painter_spp   = 0.0;
        // THE BARS' OTHER INPUT (architect 2026-11-14; render.h's
        // waveform_bar_frames and waveform_fade_band), captured on the GUI
        // thread like the rest: the audio's working column — fixed for the
        // audio's life, so a render input and no fingerprint field.
        int64_t  working_column    = 0;
        // The area's dimensions are the plate's whole layout
        // (waveform_channel_band, render.h): render inputs and fingerprint
        // fields both.
        int      area_w        = 0;
        int      area_h        = 0;
        // The plate's two INKS (waveform_plate_inks), captured on the GUI
        // thread beside the rest: a PUBLICATION input, a fingerprint field
        // and the words the sink hands the shader (GuiCanvasSink::plate); the
        // worker renders tips without them.
        WaveformPlateInks inks{};
        // The waveform PICTURE's gain field (waveform_gain_fingerprint): nonzero
        // means apply the audio's derived curve, at the share of the
        // magnification it names (waveform_gain_word, waveform_gain.h). It is both the render input
        // and the fingerprint field, exactly like area_h above: it feeds the
        // tip mapping and nothing else, so nothing else would move if it
        // changed alone.
        uint64_t gain_hash = 0;
        bool     is_target     = false;
        uint64_t warp_frame_map_hash  = 0;
        // The translation map: the target-view map in target view, empty in
        // source view — WHILE THE MAP'S BLEND LIVES, the shown map in place
        // of the live map, the map the plate is placed through and the flags
        // laid through (canvas_scroll.h's THE MAP'S BLEND, its one reader for
        // the picture), and the word above names both maps the picture reads
        // (compute_waveform_render_inputs).
        std::vector<WarpFrameMapSegment> warp_frame_map;
        // THE MAP THE BARS ARE CUT THROUGH WHILE THE MAP'S BLEND LIVES
        // (architect 2026-12-07): the live map it runs to and its word, the
        // kept bars' key (the rest picture's own, so its rows are kept
        // through the blend and warm at its landing); empty and 0 otherwise.
        std::vector<WarpFrameMapSegment> cut_map;
        uint64_t cut_map_hash  = 0;
        // The audio the plate reads from: always the project's one source
        // audio, fixed for this painter's whole lifetime. Set by
        // compute_waveform_render_inputs; routed into WaveformJob.audio and
        // into the synchronous render path.
        const GuiAudio* audio = nullptr;
        bool     valid         = false;        // false if degenerate / loading
    };

    WaveformRenderInputs compute_waveform_render_inputs() const;

    // (THE TRIM RECOLORS NO PLATE PIXEL IN THE CACHE: it shows as the canvas
    // list's scrim, the switch the first pass's records take in their own
    // shading in target view (paint_trim_scrim, architect 2026-12-03); while
    // a TRIM sweep's pointer
    // is down the sweep highlight lays its state layer over the plate
    // (paint_sweep_highlight, architect 2026-11-12).)

    // The phase-reset overlay band's two edges for this frame, or
    // valid == false when no band shows (wrong view, no eligible focused reset,
    // a suppressing multi-selection, a sub-pixel width, or a span clipped
    // wholly offscreen — each decided on the edges' exact places). Kept
    // SEPARATE from its consumers (paint_phase_reset_lead_in_band and the
    // flag rebuild's tail, each through phase_reset_band_box): it owns every visibility gate as well as
    // the span, and Selection::phase_overlay_subject mirrors its selection-state
    // gates (never the geometry ones) for the restore's damage owner and for Space's
    // lead-in audition — one rule, that mirror's readers enumerated at its own
    // declaration in selection.h.
    struct PhaseResetOverlayBand {
        bool   valid    = false;
        // THE EXACT PLACES the band is painted at and gated on (architect
        // 2026-11-14; the gates 2026-11-15, the no-grid rule;
        // displayed_x_at, device px from the area's left edge, UNCLIPPED —
        // negative where the reset stands off the area's left edge): the
        // reset's own and the seed grain's end.
        double left_x   = 0.0;
        double right_x  = 0.0;
        // THE SAME TWO PLACES AS DISPLAYED-DOMAIN PAINT SAMPLES (the reset's
        // and the grain end's), and THE RESET'S FLAG'S KEY in the live
        // phase-reset listing (CueKey, render.h): what the shown band reads
        // its flag's motion by (lead_in_band_shown).
        double left_ms  = 0.0;
        double right_ms = 0.0;
        CueKey key{};
    };
    // `view_gates` false: the decision alone (which reset, its two places),
    // without the viewport's gates (a sub-px width, a span wholly off the
    // area) — lead_in_band_shown's road, which gates the SHOWN places.
    PhaseResetOverlayBand phase_reset_overlay_band(const GuiRect& area,
                                                   bool view_gates = true) const;
    // THE BAND AS SHOWN (render.h's THE PHASE-RESET LEAD-IN BAND, ITS MOTION;
    // architect 2026-12-04): the decision above, at once, placed and sized by
    // its reset's flag's own motion as the flag records hold it — THE ONE
    // READER OF THOSE RECORDS FOR THE BAND (FlagWidthMotions: an enter's
    // share, the lane's, a Move's shown place) — and, where no band is
    // decided, the band as last painted collapsing on its flag's exit or on
    // the lane's outgoing share (`band_painted_`). `moving` answers whether
    // a motion places or sizes it this frame. The painter, the flag cache's
    // rebuild tail (the band's damage) and the tick (tick_flag_move) read
    // it; every decision reads the band above.
    PhaseResetOverlayBand lead_in_band_shown(const GuiRect& area,
                                             bool* moving = nullptr) const;
    // THE BAND'S ONE RECORD, AS A REAL RECT — the box the painter draws and
    // the geometry its damage is built from (GuiPhaseResetBandBox above; the
    // arithmetic at the definition) — and the cells two boxes touch,
    // declared for a change from one geometry to another (the rule at the
    // definition; its one caller the flag cache's rebuild).
    static GuiPhaseResetBandBox phase_reset_band_box(
        const PhaseResetOverlayBand& band, const GuiRect& area);
    static void phase_reset_band_damage(const GuiPhaseResetBandBox& before,
                                        const GuiPhaseResetBandBox& after,
                                        std::vector<GuiRect>& out);
    // THE LIST BUILD'S NOTE of the band it drew, or of none (FlagCache's
    // `band_declared`: a drawn geometry no rebuild has compared raises
    // `band_drawn_undeclared`). Its two callers are the list's two arms:
    // the band's painter and build_canvas_list's arm without audio.
    void note_band_drawn(const GuiPhaseResetBandBox& drawn) {
        if (!(drawn == flag_cache.band_declared))
            flag_cache.band_drawn_undeclared = true;
    }
    // THE BAND AS LAST PAINTED (lead_in_band_shown): its reset's flag's key
    // and its two displayed-domain places as the painter last drew them,
    // kept HERE, beside the painter that draws it, because the band is a
    // list record redrawn from state at every build and holds no ink of its
    // own: a band whose reset left the store, or whose column left the lane,
    // has nothing else to collapse from. Written by the painter alone.
    // `map_hash` the target map it was painted under (its far edge, the
    // seed grain's end, has no authored frame to keep): a band painted under
    // another map than the one standing does not collapse, it leaves at once
    // with the re-render.
    struct BandPainted {
        bool     valid    = false;
        CueKey   key{};
        double   left_ms  = 0.0;
        double   right_ms = 0.0;
        uint64_t map_hash = 0;
    };
    // THE TARGET MAP'S IDENTITY standing now (its hash; 0 outside target
    // view), the band record's `map_hash`.
    uint64_t band_map_hash() const;
    BandPainted band_painted_;

    // on_redraw paint passes. Each renders one strip/layer; on_redraw keeps
    // the rects_intersect gates and calls these in place.
    void paint_flag_annotations(cairo_t* cr, const GuiRect& top_strip);
    // THE LANE'S GROUND AND THE RULER'S STRIP (architect 2026-12-03): the
    // lane's one ground across both strips — the flags' strip's under the
    // cues the flag blit lays over it — then the timestamp ladder's numbers
    // and stop dots, the hover's bar (the `hover_line` tone as a layer at
    // the hover's state-layer percent over what stands there, architect
    // 2026-11-21, the layer 2026-12-05), over it the trim flags' stems' part
    // in the flags' strip (architect 2026-12-04, over the bar 2026-12-05)
    // and over both the playhead's bar (the `playhead_handle` tone;
    // architect 2026-12-03), all under the flag blit
    // that follows, and the trim's two flags over the ruler's strip.
    // Reads the DISPLAYED plate basis, so it re-derives on every pan/zoom
    // along with the strip content it is painted beside; the dots, the bars
    // and the digits stand at their exact places (architect 2026-11-14; the
    // rules at the definition). PUBLISHES the playhead's bar's part in the
    // ruler's strip at its exact place (AppState::playhead_handle_hit, the
    // head drag's target, 2026-10-09), and RECORDS the hover's bar as
    // painted (AppState::HoverLine's bar pair), each by the one publishing
    // rule (a run publishes only what its damage clip redrew).
    // `content` false — a frame with no audio, on_redraw's `plate_branch`
    // false (architect 2026-11-21) — paints the GROUND STEP alone
    // (the lane's ground) and publishes cold: no bar.
    void paint_ruler_row(cairo_t* cr, bool content);
    // THE CANVAS PASSES PAINT THROUGH THE CANVAS SINK (2026-10-13,
    // canvas_sink.h): the plate, the lead-in band, the trim's scrim, the
    // hover line, the trim's stems, the cursor, the scanner, the anchor and
    // the sweep highlight below — into
    // the frame's draw list (build_canvas_list).
    void paint_waveform_plate(GuiCanvasSink& sink, const GuiRect& area);
    // THE LEAD-IN BAND — the phase-reset overlay's whole visual, one tint in
    // the theme's text highlight from the reset's exact place to the seed
    // grain's end over the waveform's rows (architect 2026-12-03; render.h's
    // THE PHASE-RESET LEAD-IN BAND) — painted right after the plate, under
    // the trim's scrim and every line.
    void paint_phase_reset_lead_in_band(GuiCanvasSink& sink,
                                        const GuiRect& area);
    // A STEM'S TONE AS PAINTED (architect 2026-12-03: the stem wears its
    // flag's fill as painted): its flag's pressed or dragged fill while the
    // flag is painted held (cue_pass_painted_hold, render.h), else its fill
    // mixed toward its hovered fill by the weight the flag is painted at
    // (cue_pass_painted_hover), the word StampTone's rule makes of them — the
    // one tone the playhead's line and the rebuild's stem mark read.
    static uint32_t stem_tone_word(const MarkerStem& stem);
    // THE PLAYHEAD'S LINE'S DAMAGE RECT (architect 2026-11-16, the beats; the
    // line's tone 2026-12-03): every cell the playhead's line touches at its
    // exact place on the plate basis — empty where its line has no part
    // inside the waveform's columns (the rule at the definition; its callers
    // the flag cache's rebuild, where the stem record's tone changed, and
    // damage_hover_changed_stem).
    GuiRect playhead_line_damage_rect() const;

    // THE RESTING CURSOR's canvas line (its bar in the lane is
    // paint_ruler_row's, architect 2026-12-03): a solid 4-U line at the
    // cursor's exact place, THE MARKERS' ONE STEM ON SCREEN (architect
    // 2026-12-03; the trim's flags carry theirs always, 2026-12-04):
    // in the fill as painted of the selected flag it rests on, off the stem
    // record the flag pass published (AppState::marker_stem, stem_tone_word),
    // else in the palette's static `playhead_line` (render_playhead's
    // paragraph, 2026-11-12); not drawn where the running scanner stands on
    // its exact x. The rule, THE ONE-STATE RULE, the damage of the tone and
    // THE COINCIDENT LINES at the definition.
    //
    // NO PAINT-TIME OVERRIDE FROM AN EDITOR (architect 2026-10-03): the
    // stem record is the whole answer; an open editor's refusal recolors
    // nothing.
    void paint_playheads(GuiCanvasSink& sink, const GuiRect& area);
    // THE WAVEFORM'S HOVER LINE (architect 2026-11-21; the rule at
    // render.h's render_hover_line): the canvas list's first line, under
    // every other (architect 2026-12-05), at
    // hover_line_x's place in the palette's `hover_line` at the row's
    // `hover_line_percent`, a tint (architect 2026-12-05), recording that
    // place as painted and as declared (AppState::HoverLine's `painted_x`
    // and `declared_x`, the same value) and yielding to a
    // later line on the same exact x (THE COINCIDENT LINES, paint_playheads'
    // paragraph): a trim stem drawn there (trim_stems_drawn), the playhead's
    // line, the running scanner.
    void paint_hover_line(GuiCanvasSink& sink, const GuiRect& area);
    // THE TRIM FLAGS' STEMS IN THE WAVEFORM (render.h's THE TRIM'S TWO
    // FLAGS, THE STEMS; architect 2026-12-04): each standing flag's 4-U line
    // at its place (trim_flags_now), in its fill as painted, lines of the
    // canvas's list after the first pass, so the scrim does not dim them,
    // over the hover line and under the playhead's line and the scanner
    // (architect 2026-12-05) — the ones trim_stems_drawn answers.
    void paint_trim_stems(GuiCanvasSink& sink, const GuiRect& area);
    // WHICH TRIM STEMS THE WAVEFORM DRAWS, by slot (Begin, End), for
    // `layout` (trim_flags_now) on `area`: ONE ANSWER FOR THE STEMS' PASS
    // AND THE HOVER LINE'S YIELD TO THEM (paint_trim_stems,
    // paint_hover_line). A standing flag's stem, none where the playhead's
    // line stands on it (trim_flag_playhead_rests: the line is the selected
    // flag's stem, or covers the unselected one's), where a later solid line
    // stands on its exact x, the playhead's line or the running scanner (THE
    // COINCIDENT LINES, paint_playheads' paragraph), or where its line has
    // no part inside the waveform's columns; and Begin's none where End's is
    // drawn on its exact place (yield_coincident_trim_stems). Read-only.
    std::array<bool, 2> trim_stems_drawn(const TrimFlagsLayout& layout,
                                         const GuiRect& area) const;
    // THE MOVING PLAYBACK LINE, its own pass, invoked AFTER
    // paint_playheads: the scanner draws OVER the cursor where they meet,
    // at the predictor position's exact place (on its exact x the cursor's
    // line yields, THE COINCIDENT LINES, paint_playheads' paragraph).
    // Waveform-only, gated on playhead_scanner_active —
    // see the definition for the ruling.
    void paint_scanner(GuiCanvasSink& sink, const GuiRect& area);
    void paint_strip_drag_anchor(GuiCanvasSink& sink, const GuiRect& area);
    // THE SWEEP HIGHLIGHT (architect 2026-11-12) — the canvas list's LAST
    // record while a TRIM or ADD SEL sweep's pointer is down: one tint
    // laying Material's pressed state layer on the swept span — TRIM's on the
    // trim's span's real edges — over everything the list drew there. The
    // rule at the definition.
    void paint_sweep_highlight(GuiCanvasSink& sink, const GuiRect& area);
    // THE TRIM'S SCRIM (architect 2026-12-03) — Material's scrim over the
    // waveform's audio OUTSIDE the trim, in target view alone: the list's
    // switch (GuiCanvasSink::scrim) over the spans from the song's start
    // `wall_lo` to `lo` and from `hi` to the song's end `wall_hi`, taken by
    // the records of the audio before it, from `audio_first` on — the
    // plate, the lead-in band — never by the ground's record before them
    // (architect 2026-12-04) and by no line. The rule and
    // the view's gate at the definition; the four edges in window px
    // (trim_scrim_columns on AppState::trim_scrim's pair, app_state.h), the
    // painter's whole input beside the area and the audio's first record.
    void paint_trim_scrim(GuiCanvasSink& sink, const GuiRect& area,
                          std::size_t audio_first, double wall_lo,
                          double lo, double hi, double wall_hi);
};
