// warptempo_gui - phase vocoder for time-warping classical orchestral
// recordings toward target tempos.
//
// Copyright (C) 2024-2026  warptempo
//
// This program is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation, either version 3 of the License, or (at your
// option) any later version.
//
// This program is distributed in the hope that it will be useful, but
// WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY
// or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License
// for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program. If not, see <https://www.gnu.org/licenses/>.

#include "app_state.h"
#include "async_renderer.h"
#include "git_repo.h"
#include "history_commit_worker.h"
#include "history_prefetch.h"
#include "audio.h"
#include "device_config.h"
#include "waveform_worker.h"
#include "file_drop.h"      // the drop's staging file (place_dropped_source)
#include "file_loader.h"
#include "flag_editor.h"
#include "gui_display_context.h"
#include "gui_main.h"
#include "input_handler.h"
#include "notifications.h"
#include "paint_handler.h"
#include "playback.h"
#include "playback_lifecycle.h"
#include "render.h"
#include "render_pipeline.h"
#include "renders_dir.h"
#include "active_views.h"
#include "ab_audition.h"
#include "folder_overlay.h"
#include "render_player.h"
#include "score_viewer.h"
#include "car_transport.h"
#include "save_ops.h"
#include "selection.h"
#include "settings_editor.h"
#include "settings_io.h"
#include "render_cache.h"
#include "target_render.h"
#include "text_editor.h"
#include "ui_snapshot.h"
#include "phaseresetmarkers_ops.h"
#include "prompt.h"
#include "undo.h"
#include "viewport.h"
#include "warpmarkers_ops.h"
#include "warp_frame_map_view.h"
#include "platform.h"
#include "project_model.h"
#include "locale_check.h"

#include <cairo/cairo.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

namespace {

// The lane geometry is a fixed-pixel lane stack derived from the authored
// row heights at the scale (ONE LANE, the ruler's strip over the flags'
// strip: kRulerU and kMarkerLaneU, render.h's THE SURFACE IS THE CANVAS
// COLUMN), kRowGapPx and kFlagBottomLiftPx (see the geometry helpers below);
// nothing is surface-proportional or font-proportional.

// No pointer grab tolerance is file-local here: the playhead's stem has no
// pointer surface, and the trim takes no press (architect 2026-12-03).

// Samples-per-pixel is a continuous function of the zoom level (a real-valued
// exponent): spp(level) = column × 2^(level − 2), the column this device's
// working column (working_column_frames, app_state.h: 2.4 s across the
// display's width, never the strip's), computed directly in
// samples_per_pixel_at. The level rests anywhere in the one continuous domain
// [kMinZoom, kMaxZoom] — no sentinel. Level 1 is the deepest zoom-in (half a
// working column per pixel) unless the floor raises it
// (effective_min_zoom_level below), level 2 the working zoom (one column),
// each whole step exactly 2x the previous, and the fit-equivalent level (full zoom-out,
// whole song visible) is the point on the same curve whose painted span
// width·q covers total (fit_zoom_level).

// The BPM-sweep math primitives (BaseTempoScale + compute_base_tempo_scale,
// and the cell rewrite bpm_cell_warp_markers) live in input_handler.h so
// input_handler.cpp and flag_editor.cpp can reach them.

// resolved_marker_payload lives in the parser (warp_frame_map_build.{cpp,h})
// and operates on the parser's WarpMarker. It is a different translation
// unit from the GUI flag-text composer (flag_text), which stays in
// render.cpp over GuiWarpMarker; it composes the value pair — the pasteable
// payload and the source marker's index, no display string at all.

// UndoEntry, DragState, UndoHistory, RegionDragState,
// DialogTrigger, PromptState, ViewState,
// AppState live in app_state.h, alongside the Viewport struct.


// The settings format / write helpers live in settings_io.{h,cpp} so
// file_loader.cpp and the save (GuiSaveOps::save) can both reach them; the
// .settings reader is the parser-side schema (settings_file.h).

// WaveformCache lives in paint_handler.{h,cpp} so paint_handler.cpp can
// reach it. The instance is a local in run_project and is passed by reference
// into GuiPaintHandler.

} // namespace

// Geometry helpers — public to viewport.cpp via app_state.h.
// samples_per_pixel_at is likewise declared in app_state.h and defined
// non-static: it is called from input_render_dispatch.cpp (the queue/dispatch
// view-anchor math), so it cannot be main-private.
//
// THE SURFACE IS THE CANVAS COLUMN (architect 2026-11-29, the port to real
// Material 3 components; render.h's THE SURFACE IS THE CANVAS COLUMN): the
// SurfaceView stands between the Material chrome's top row and its bottom
// row (MainPageSurface.java), and `AppState::width` / `height` are ITS size
// (GuiPaintHandler::on_resize), the backbuffer's own. ONE LANE, TWO STRIPS
// (architect 2026-12-03), from the surface's first row down: THE RULER'S
// STRIP (ruler_h_px(), 20 U — the Small face's timestamps on their line-box
// baseline, the stop dots between them and the PLAYHEAD'S BAR, rising from
// it through the flags' strip behind the flags; a PLACEMENT LANE: a
// motionless click places the playhead and every drag there does nothing
// but the bar's, which drags the playhead (2026-10-09; the bar 2026-12-03), the navigation surface being the waveform alone
// (plain_lane_press_at and point_on_playhead_handle, input_pointer.cpp)) and
// THE FLAGS' STRIP, the marker lane (marker_lane_h_px(), 28 U, the
// markers' flags its rows whole), whose bottom edge is the waveform top. NO LINE
// stands above, between or under them (render.h's canvas-column paragraph:
// the lane and the waveform share the page's surface). EVERY STRIP rides the scale axis, a
// length rounded at the element (scaled_px). THE WAVEFORM IS THE LANE'S
// LEFTOVER, NOTHING ELSE (architect 2026-10-07: no maximum height): every
// row under the lane to the surface's foot, across the surface's whole
// width (waveform_area's x 0). NO TENANT MOVES A STRIP: every surface of the
// chrome stands over the canvas column in a window or a view of its own,
// and every strip here keeps its rows under it.
//
// THE STACK, THE ONE RECORD (read off the lane table; the device rows the
// tablet's at 200 %). Every strip is its own rounded length (scaled_px's
// rule), so the device rows below are read off the lane accessors, never
// off a total times the factor:
//   U 0..19    THE RULER'S STRIP   device rows 0..39
//   U 20..47   THE FLAGS' STRIP    40..95
//   U 48..     THE WAVEFORM        96 to the surface's last row
// 48 U above the waveform, 96 device rows. The surface's own height is the
// chrome's to decide (the window less the status row, the two rows of keys
// and the blank band at the foot, the system's two bar heights;
// apk/res/layout/main.xml's head).
//
// The strips pack tight — the inter-lane gap kRowGapPx and the outer and
// waveform-side gaps kFlagBottomLiftPx are all 0 — and the derivation below
// keeps them explicit so the stack reappears correct if either constant is
// ever un-zeroed. That property has NO EXCEPTION LIST among the consumers:
// every lane-anchored pixel reaches its strip through a lane rect computed
// here. The render.cpp sites that stack marker geometry take their LANE
// RECT as a parameter, resolved by their callers from top_marker_row_area —
// whose rows the empty-lane press gate tests (marker_lane_press_area) — so
// painted flags and flag hit rects move with the strip by construction and
// cannot drift from each other.
//
// NO ASSET SPANS A SEAM BUT THE PLAYHEAD'S BAR (2026-10-09; the bar
// 2026-12-03): a marker's flag — its box and its label — stands inside the
// flags' strip; the playhead's bar crosses the seam ruler|flags behind the
// flags and stops at the lane's foot, where its line in the canvas takes it
// on (render.h's THE PLAYHEAD IS THE SLIDER'S HANDLE). The seam ruler|flags
// and both outer
// kFlagBottomLiftPx gaps are honored structurally by the loop below and by
// every consumer. (A selected flag's stem and the playhead's line are the
// canvas's, below the lane's foot.) ONE shared helper — strip_row_rect — is
// the single geometry owner; every named accessor delegates to it, so a
// strip is a pure index from the surface's top.

// Defensive backstop only: floor the surface dims to the 640x480 minimum
// before any geometry arithmetic so no code path can compute a negative or
// zero waveform, regardless of what size the surface reports.
static void clamp_dims(int& w, int& h) {
    if (w < kMinWindowWidthPx)  w = kMinWindowWidthPx;
    if (h < kMinWindowHeightPx) h = kMinWindowHeightPx;
}

namespace {
// Per-strip pixel heights, indexed from the surface's top down: THE TWO
// STRIPS are authored lengths on the GUI-SCALE axis (ruler_h_px(),
// marker_lane_h_px()); their rulings are at those accessors' declarations
// in render.h. THE CSS BOX MODEL: a strip owns every pixel it paints.
constexpr int kLaneCount       = 2;
constexpr int kRulerLane       = 0;
constexpr int kMarkerLane      = 1;
int lane_height(int lane) {
    switch (lane) {
        // THE LANE'S TWO STRIPS (architect 2026-12-03; render.h's THE
        // SURFACE IS THE CANVAS COLUMN): the ruler's on top, the flags' on
        // the lane's foot.
        case kRulerLane:   return ruler_h_px();          // ruler / placement
        case kMarkerLane:  return marker_lane_h_px();    // the cues
        default: return 0;
    }
}
// The lane sum with the (zero) authored gaps: the distance from the
// surface's top to the waveform's top.
int lanes_total_h() {
    int sum = 2 * static_cast<int>(kFlagBottomLiftPx);  // outer + waveform-side gaps
    for (int i = 0; i < kLaneCount; ++i) sum += lane_height(i);
    sum += (kLaneCount - 1) * static_cast<int>(kRowGapPx);   // inter-lane gaps
    return sum;
}
} // namespace

// The top strip's height — THE LANE WHOLE, its two strips (architect
// 2026-12-03): the distance from the surface's top to the WAVEFORM top,
// which is what every consumer asks of it. top_strip_area is the lane's
// rect, the one ground its painter lays (paint_ruler_row).
int top_strip_h(const AppState&) {
    return lanes_total_h();
}

GuiRect top_strip_area(const AppState& a) {
    int w = a.width, h = a.height;
    clamp_dims(w, h);
    return GuiRect{0, 0, w, top_strip_h(a)};
}

GuiRect waveform_area(const AppState& a) {
    int w = a.width, h = a.height;
    clamp_dims(w, h);
    const int top_h = top_strip_h(a);
    // THE WELL'S COLUMNS (the one owner) — THE CANVAS ACROSS IS THE
    // SURFACE'S WHOLE WIDTH, EDGE TO EDGE (architect 2026-11-19: "NO SIDE
    // MARGINS: the lanes, their lines and the canvas run the panel's whole
    // width"; no margin and no frame's side): the area is x 0 .. the
    // surface's last column, EVERY COLUMN OF
    // IT, no floor (every basis that carries a span recovers the painter's q
    // exactly at any width over 16 px: recovered_painter_spp,
    // warp_frame_map_view.h). On the tablet's 2304 at 200 %: x 0, 2304
    // wide. THE LANE AND THE CANVAS RUN THESE COLUMNS. The working column,
    // the zoom map, every column mapping and hit
    // test and the damage boxes read this rect (ON SCREEN IS AS PAINTED); THE
    // EDGE RULE reads the same columns (render.h's waveform_line_span).
    const int effective_w = std::max(0, w);
    const int inner_x = 0;
    // DEFENSIVE NON-NEGATIVE FLOOR on the height, a constructive DOMAIN INVARIANT
    // (a silent-wrong guard): no stderr, no refusal, no settings clamped.
    //
    // THE LANE STACK MAY PASS THE SURFACE: the lanes scale with the
    // display's density (lane by lane, each from its rounded parts), and
    // nothing bounds the density against the surface's height, so a short
    // surface at a high density may not hold them. If the sum ever exceeds the
    // surface this subtraction goes NEGATIVE on it. A negative-height rect
    // is a silent-wrong input to every consumer that takes a width/height
    // pair, which is exactly the class this project keeps a guard for; the
    // absurd-but-legal combination is allowed to look broken (lanes running
    // out the bottom of the surface) but is not allowed to compute nonsense.
    //
    // ZERO, not a positive minimum: zero is the honest answer ("no room left"),
    // and every consumer already handles it — the painters gate on `w <= 0 ||
    // h <= 0`, the plate render and the flag/waveform caches skip an empty area,
    // playhead_invalidate_rect and scanner_invalidate_rect yield an empty
    // rect, and cairo treats an empty rectangle as a no-op.
    // A positive floor would instead invent a strip of waveform that has nowhere
    // to live. No lane's height depends on the surface, so no term can
    // deepen an overflow.
    const int h_avail = h - top_h;
    return GuiRect{inner_x, top_h, effective_w, h_avail < 0 ? 0 : h_avail};
}

// ONE shared layout contract for every lane — the single geometry owner,
// FILE-LOCAL (2026-10-10: every reader takes a named accessor below and
// no lane index leaves this file, so a lane added or moved is one table's
// edit).
// A lane is a pure index from the surface's top (0 = the first lane):
// the outer gap kFlagBottomLiftPx sits between the surface's edge and lane
// 0, and each successive lane is one prior-lane height + one inter-lane gap
// kRowGapPx further down.
//
// ACROSS, EVERY STRIP SPANS THE SURFACE (architect 2026-10-21). Every
// damage rect and painter reads its strip here, and every hit rect its rows:
// the two strips are pressed on the waveform area's columns alone (their
// press rects, below top_marker_row_area) — THE WELL'S COLUMNS
// (waveform_area above).
//
// Paint/hit agreement invariant: the RULER'S STRIP is lane 0 and the FLAGS'
// STRIP lane 1, and every painter and every press rect reaches its strip
// through this one helper instead of re-deriving a y from the heights above
// it, so paint and hit cannot drift when a strip changes height, is removed,
// or gains a gap.
namespace {
GuiRect strip_row_rect(const AppState& a, int lane) {
    int w = a.width, h = a.height;
    clamp_dims(w, h);
    int inset = static_cast<int>(kFlagBottomLiftPx);
    for (int i = 0; i < lane; ++i) {
        inset += lane_height(i);
        inset += static_cast<int>(kRowGapPx);
    }
    return GuiRect{0, inset, w, lane_height(lane)};
}
} // namespace

// The strips, counted down from the surface's top. Lane 0 is THE RULER'S
// STRIP (the timestamp ladder, its dots and the playhead's bar's grab; a
// placement lane); lane 1 is THE FLAGS' STRIP, the marker lane (the markers'
// flags), whose bottom edge is flush with the waveform area top. Every
// strip spans the surface (strip_row_rect, 2026-10-21).
GuiRect top_ruler_row_area(const AppState& a) {
    return strip_row_rect(a, kRulerLane);
}

GuiRect top_marker_row_area(const AppState& a) {
    return strip_row_rect(a, kMarkerLane);
}

// THE STRIPS' PRESS RECTS — what a press on the ruler or the marker lane
// claims: THE STRIP'S WHOLE ROWS ON THE WAVEFORM AREA'S COLUMNS, where each
// strip paints (the ruler's numbers and dots, the marker lane's cues) — the
// surface's whole width (2026-11-19, edge to edge), so the strip rects and
// the press rects coincide and the two together are the whole lane: no row
// of it presses nothing but by their rules (architect 2026-12-03); anything
// a narrower area left beside them would be ground, "ground is not a button"
// (architect 2026-11-02). A gesture begun inside one runs on until the
// lift: the drags' motions and releases never re-test these.
namespace {
GuiRect well_lane_press_rect(const AppState& a, const GuiRect& lane) {
    const GuiRect area = waveform_area(a);
    return GuiRect{area.x, lane.y, area.w, lane.h};
}
} // namespace

GuiRect ruler_press_area(const AppState& a) {
    return well_lane_press_rect(a, top_ruler_row_area(a));
}

GuiRect marker_lane_press_area(const AppState& a) {
    return well_lane_press_rect(a, top_marker_row_area(a));
}

// Resolve the trim's pair in SOURCE frames, an exclusive end. ITS ONE READER
// is the span framing (trim_framing_span, input_handler.cpp), which maps the
// pair into the active domain and runs in target view alone: the trim is
// target view's, whole (trim_stands_in_view, app_state.h), so the navigation
// range answers the whole piece in source view and maps the store itself in
// target view (Viewport::trim_range). PLAYBACK IS NOT A CONSUMER
// (2026-08-05): the source-view audition plays to the SONG's end and the
// target-view one to the bound preview buffer's, both decided at
// playback_lifecycle.cpp.
//
// THE FULL-WINDOW NORMALIZATION (architect 2026-07-30): the store's end bound
// is an INCLUSIVE authored frame while this range's end is EXCLUSIVE, so a full
// window [0, total-1] taken literally would return {0, total-1} and silently
// drop the last source frame. A full pair therefore normalizes to
// {0, total_frames}. The recognition is the shared owner trim_window_is_full
// (settings_file.h), never a second compare. A PROPER sub-window keeps its
// own bounds, clamped below.
//
// The stored bounds are already whole int64 frames; each side clamps to
// [0, total_frames] independently.
// There is NO ordering clamp: the pair passes through as authored. Crossed or
// equal bounds cannot REST (the commit and load auto-resets reset such
// pairs to the full window), so the span framing may read the pair as it
// stands without assuming more.
std::pair<long long, long long> compute_trim_samples(
    const AppState& a, long long total_frames) {
    if (trim_window_is_full(a.trim.begin_frame, a.trim.end_frame,
                            total_frames)) {
        return {0, total_frames};
    }
    long long begin = a.trim.begin_frame;
    long long end   = a.trim.end_frame;
    if (begin < 0) begin = 0;
    if (begin > total_frames) begin = total_frames;
    if (end < 0) end = 0;
    if (end > total_frames) end = total_frames;
    return {begin, end};
}

double samples_per_pixel_at(double zoom_level, int64_t column_frames) {
    // One continuous domain, no sentinel: spp = column × 2^(level − 2), the
    // device-relative map (its rule at kWorkingZoomLevel, app_state.h), so
    // level 2 is exactly one working column per pixel. Fully level-determined
    // and domain-independent — at the per-file effective ceiling the exponent
    // already yields spp = ceil(16·total/width)/16, a painted span covering
    // the whole song (fit_zoom_level), so there is no fit-file special case.
    assert(zoom_level >= kMinZoom && zoom_level <= kMaxZoom);
    assert(column_frames > 0);
    return static_cast<double>(column_frames) * std::exp2(zoom_level - 2.0);
}

// THE FIT LEVEL for a span of `span_frames` on a strip `width_px` wide. It
// answers a COVERING question — which sixteenth-frame grid step q
// (painter_quantized_spp, warp_frame_map_view.h) lets the strip's width_px
// columns CONTAIN the span, width·q >= span_frames — and a covering question
// on a lattice is a ceiling: n = ceil(16 · span / width), the smallest whole
// count of sixteenths per column that covers. The level returned is the one
// whose spp is n/16 itself, the map's inverse, level = 2 + log2((n/16) /
// column); the grid step's own nearbyint then finds n/16 already on the
// lattice: the forward map's exp2 of the log2 lands within a few ULPs of n/16
// (a relative error near 1e-15, so under 1e-8 frame even at kMaxZoom's
// spp of about 1.8e6 frames), far under the 1/32 frame that would move q to
// another sixteenth, so q comes back exactly n/16, and width·n/16 >= span.
// GRIDS ROUND TO NEAREST, COVERING ROUNDS UP — the project's rounding rule,
// not a patch: the exact solve of spp·width == span would leave q to round to
// the NEAREST sixteenth, half the time below spp — a painted span up to
// width/32 frames SHORT of the span, so a whole song would not fit its
// whole-song level (the walls' whole-song test,
// whole_song_fits_painted_span, would fail, the whole-song view panning one
// column). The
// overshoot is under one sixteenth of a frame per column — under width/16
// frames of silence past the span's end, which is under one column once a
// column holds more than width/16 frames (any span longer than about five
// seconds at 1920 px). UNCLAMPED: the callers own their bounds. Two readers:
// effective_max_zoom_level below (the whole song) and the span framer
// frame_span_into_view (input_handler.cpp), whose own two callers are the
// span framing (run_span_framing_command, input_handler.cpp) and the
// cannot-fit arm of land_and_frame_active_markers (input_handler.cpp: the
// group undo/redo restore and the phase-reset pastes' landing).
double fit_zoom_level(double span_frames, int width_px, int64_t column_frames) {
    assert(column_frames > 0);
    const double sixteenths = std::ceil(
        span_frames * kPainterGridSubdivisions / static_cast<double>(width_px));
    return 2.0 + std::log2(
        sixteenths / kPainterGridSubdivisions /
        static_cast<double>(column_frames));
}

// The live zoom floor — the rule and its derivation are at
// kDeepestZoomMinFramesPerPx (app_state.h). At a binding floor the level's
// spp is 20 to within a few ULPs of exp2(log2(x)), far under the 1/32 frame
// that would move painter_quantized_spp off 20, so the floor paints q = 20
// exactly.
double effective_min_zoom_level(int64_t column_frames) {
    assert(column_frames > 0);
    const double floor_level = 2.0 + std::log2(
        static_cast<double>(kDeepestZoomMinFramesPerPx) /
        static_cast<double>(column_frames));
    return std::max(kMinZoom, floor_level);
}

// The per-file effective zoom-out ceiling: the fit level of the whole song
// (fit_zoom_level above — the level whose painted span width·q covers
// total_frames), clamped into [effective floor, kMaxZoom]; full zoom-out
// rests here (whole-song-visible, Ableton behavior), where the painted span
// q·w >= total_frames in reals (whole_song_fits_painted_span) and
// clamp_viewport_start parks the start at 0. It moves with
// the waveform's width. A degenerate tiny file (fit_level under the floor,
// effective_min_zoom_level) collapses the range to the floor —
// clamp_viewport_start's whole-song branch owns that start = 0
// display. Because kMaxZoom is derived from audio_io's
// structural source caps (see settings_file.h), fit_level is below kMaxZoom
// for every loadable file at every window size on the deployed displays, so
// the clamp's upper edge is never the binding one in practice.
double effective_max_zoom_level(int waveform_width_px,
                                int64_t total_frames,
                                int64_t column_frames) {
    const double floor_level = effective_min_zoom_level(column_frames);
    if (waveform_width_px <= 0 || total_frames <= 0)
        return floor_level;  // degenerate: collapse to the floor
    const double fit = fit_zoom_level(static_cast<double>(total_frames),
                                      waveform_width_px, column_frames);
    return std::clamp(fit, floor_level, kMaxZoom);
}

int64_t live_total_frames(const AppState& a, const GuiAudio& audio) {
    // The active display context owns the composite view rule and the
    // target-total fallback (gui_display_context.h).
    return active_display_context(a, audio).domain_total_frames;
}

int64_t camera_total_frames(const AppState& a, const GuiAudio& audio) {
    // The rule and the readers' one enumeration are at the declaration
    // (app_state.h).
    const int64_t live = live_total_frames(a, audio);
    return a.camera_domain_total > 0 ? a.camera_domain_total : live;
}

double clamp_zoom_level(const AppState& a, const GuiAudio& audio, double level) {
    // The one owner of the level-bounds pair. No live frames (loading states) →
    // return the level untouched: effective_max_zoom_level collapses to the
    // floor on a zero total, and stomping the level the load path is
    // mid-assignment would be wrong. Otherwise clamp into [effective floor,
    // per-file ceiling] — the floor's one owner is effective_min_zoom_level,
    // so a saved tab zoom under it clamps here as it goes live. THE TOTAL IS
    // THE CAMERA'S DOMAIN'S (camera_total_frames, app_state.h).
    const int64_t total = camera_total_frames(a, audio);
    if (total <= 0) return level;
    const int64_t column = audio.working_column();
    return std::clamp(level, effective_min_zoom_level(column),
                      effective_max_zoom_level(waveform_area(a).w, total,
                                               column));
}

// THE LEVEL CORES (architect 2026-12-18): samples_visible,
// current_samples_per_pixel and the rests below read the live level through
// one core each that takes the level as a parameter, the live entry calling
// it with AppState::zoom_level — so a stored tab band's level asks the very
// arithmetic the live camera does (view_band_as_shown below), and every live
// answer is the core's at the live level by construction.
int64_t samples_visible(const AppState& a, const GuiAudio& audio) {
    return samples_visible_at_level(a, audio, a.zoom_level);
}

int64_t samples_visible_at_level(const AppState& a, const GuiAudio& audio,
                                 double level) {
    const GuiRect area = waveform_area(a);
    // Kept evaluation: live_total_frames is evaluated here though spp does
    // not need the total, because in target view it primes
    // target_view_warp_frame_map_cached (a live map rebuild + the resolver's
    // normalization stderr at this timing); dropping it would move that
    // cache-rebuild/diagnostic timing.
    (void)live_total_frames(a, audio);
    // THE PAINTED SPAN, w·q on the sixteenth-frame grid to the nearest frame
    // (viewport_end_sample's rounding: w·q itself wherever it is whole, within
    // half a frame of it otherwise) — so the keep-visible tests and the
    // centring measure the span the waveform actually shows, to the frame.
    // THE WALLS read q·w itself (whole_song_fits_painted_span,
    // max_viewport_start_grid).
    const double spp = samples_per_pixel_at(level, audio.working_column());
    return static_cast<int64_t>(std::nearbyint(
        painter_quantized_spp(spp) * static_cast<double>(area.w)));
}

double current_samples_per_pixel(const AppState& a, const GuiAudio& audio) {
    return current_samples_per_pixel_at_level(a, audio, a.zoom_level);
}

double current_samples_per_pixel_at_level(const AppState& a,
                                          const GuiAudio& audio,
                                          double level) {
    // Kept evaluation: live_total_frames is evaluated here though spp does
    // not need the total, because in target view it primes
    // target_view_warp_frame_map_cached (a live map rebuild + the resolver's
    // normalization stderr at this timing); dropping it would move that
    // cache-rebuild/diagnostic timing.
    (void)live_total_frames(a, audio);
    return samples_per_pixel_at(level, audio.working_column());
}

std::pair<int64_t, int64_t> viewport_marker_bounds(const AppState& a,
                                                   const GuiAudio& audio) {
    // The ITEM basis, not the live viewport: both callers are gesture clamps
    // (the rule at the declaration).
    const ItemViewportBasis basis = item_viewport_basis(a, audio);
    const int64_t lo = basis.vp_start_frame;
    const int64_t hi = basis.vp_start_frame +
        static_cast<int64_t>(std::nearbyint(
            static_cast<double>(basis.area_w - 1) * basis.spp));
    return { lo, hi };
}

namespace {
// THE WALLS' WHOLE-SONG TEST — THE REAL PAINTED SPAN (architect
// 2026-11-18): the whole song fits iff q·w >= total in reals,
// q the painter's step and w the waveform's width, never the rounded
// samples_visible, which may stand half a frame either side of q·w where
// w·q is not whole. ONE NOTION FOR EVERY SITE THAT DECIDES A WALL:
// max_viewport_start_grid, resting_viewport_start and
// resting_parked_viewport_start, and fit_zoom_level's covering ceiling
// (width·n/16 >= span in reals) lands the whole-song level inside it. q·w is
// exact in a double (q a whole number of sixteenths). A non-numeric zoom
// (q <= 0) keeps the rounded span's answer. At the level given (THE LEVEL
// CORES above); its readers pass the live level or a band's settled one.
bool whole_song_fits_painted_span(const AppState& a, const GuiAudio& audio,
                                  double level) {
    // The total of the camera's domain (camera_total_frames, app_state.h).
    const int64_t total = camera_total_frames(a, audio);
    const GuiRect area  = waveform_area(a);
    const double  q     =
        painter_samples_per_pixel_at_level(a, audio, area, level);
    if (q <= 0.0) return samples_visible_at_level(a, audio, level) >= total;
    return q * static_cast<double>(area.w) >= static_cast<double>(total);
}
} // namespace

int64_t max_viewport_start_grid(const AppState& a, const GuiAudio& audio) {
    return max_viewport_start_grid_at_level(a, audio, a.zoom_level);
}

int64_t max_viewport_start_grid_at_level(const AppState& a,
                                         const GuiAudio& audio,
                                         double level) {
    // The rightmost ON-grid viewport start: THE FRAME-0 LATTICE'S POINT
    // S = viewport_grid_point(k, q) = nearbyint(k·q) of the smallest k whose
    // strip ends at or past the song's end, (k + w)·q >= total — THE REAL
    // PAINTED SPAN q·w ON THE LATTICE'S OWN INDEX (architect 2026-11-18).
    // Every place on the wall's viewport is measured
    // from its index k (displayed_x_at and its inverse, origin 0 there,
    // viewport_lattice_index), so the frame at the strip's right edge x = w
    // is (k + w)·q exactly, and this test is the one that puts the song's
    // end, frame total, at or left of that edge — neither the rounded
    // samples_visible (half a frame either side of q·w where it is not
    // whole) nor the rounded point S (half a frame either side of k·q at a
    // fractional step) can promise it. At a whole step q (every whole level
    // from 2 up, the deepest-zoom floor's 20) k·q is S itself and q·w is
    // samples_visible itself, so this is the same integer the rounded
    // compare gave. Grid points are strictly increasing at numeric zoom
    // (q >> 1), so starting at floor((total − q·w) / q) and stepping up finds
    // it in O(1); k·q and q·w are exact in a double (q a whole number of
    // sixteenths). Resting here shows under one column of inert padding past
    // EOF (get_peak_range clamps past-EOF reads to silence): (k + w)·q lies
    // in [total, total + q), so the song's last frame stands at a place
    // under w, inside the strip, and a frame in the strip's last half-column
    // rounds to grid point w, one past the last column, so it is off the
    // edge: the playhead shows only its bar's left half there (the
    // half-head rule, paint_ruler_row), a marker only its flag's left border
    // (the flag iterator's cull, render.cpp), and no position nudge or drop
    // at the playhead authors a marker there (source_frame_off_right_edge,
    // warp_frame_map_view.h, which reads this wall). The flush-right
    // viewport is a true grid point — unlike the off-grid total − q·w, this
    // keeps exact-grid marker commits and pixel anchoring
    // simultaneously valid at maximum scroll.
    //
    // THE WALL IS THE FRAME-0 LATTICE'S UNDER EVERY LATTICE RULE (architect
    // 2026-10-31; the rule at AppState::viewport_lattice_origin): a rest on
    // any other lattice lies inside it, and a rest the walls clamp
    // rests here at origin 0.
    //
    // The ONE right-wall owner, with THREE readers: clamp_viewport_start below
    // (through resting_viewport_start), which rests every viewport at or left
    // of it, source_frame_off_right_edge, which asks where a frame paints at
    // it, and hold_derived_on_arrival (viewport.cpp), which refuses the hold
    // to a centring whose start lies past it.
    // Degenerate branches: the whole song fits (whole_song_fits_painted_span)
    // → 0; q <= 0 (non-numeric zoom) → max(0, total − the rounded span).
    // At the level given (THE LEVEL CORES above).
    if (whole_song_fits_painted_span(a, audio, level)) return 0;
    // The total of the camera's domain (camera_total_frames, app_state.h).
    const int64_t total = camera_total_frames(a, audio);
    const GuiRect area  = waveform_area(a);
    const double  q     =
        painter_samples_per_pixel_at_level(a, audio, area, level);
    if (q <= 0.0)
        return std::max<int64_t>(
            0, total - samples_visible_at_level(a, audio, level));
    const double span  = q * static_cast<double>(area.w);
    const double total_d = static_cast<double>(total);
    int64_t k = static_cast<int64_t>(std::floor((total_d - span) / q));
    if (k < 0) k = 0;
    while (static_cast<double>(k) * q + span < total_d) ++k;
    return viewport_grid_point(k, q);
}

// THE RESTING START — the lattice snap and the wall clamp the chokepoint
// below applies to a requested start under a lattice rule, as a PURE
// question at the live zoom, the arithmetic's one copy (the chokepoint's body
// calls it after its level clamp, and is its one writer of the camera). The
// snap half is nearest_viewport_grid_point (warp_frame_map_view.h);
// hold_derived_on_arrival (viewport.cpp) asks this function the rest of a
// centring and reads max_viewport_start_grid beside it, the arrival
// derivation asking whether that centring is CLAMPED (architect 2026-09-29).
// It reads the live zoom as it stands: a caller that has just written the
// level passes the chokepoint's level clamp first, which the chokepoint does.
//
// THE RULE, as the arithmetic (architect 2026-10-31; who passes which, and
// why, at AppState::viewport_lattice_origin):
//   1. the ORIGIN: Keep the live origin, falling to 0 outside the
//      bound |origin| <= (q + 1) / 2 at the settled q (a level the
//      re-validation clamped); Exact `start` − nearbyint(k0·q),
//      k0 the index nearest start / q, AN EXACT TIE TO THE RIGHT
//      (lattice_index_ties_right), so `start` lies on its own lattice — a
//      function of the start and q alone, so the same request at the same
//      level rests at the same camera every time (his criterion: "So long
//      as C on a given stem always gives me a specific view"), and |origin|
//      <= (q + 1) / 2, Keep's own bound. WHY A DIRECTED TIE: at a whole q
//      every start of one lattice then derives ONE origin (the start's
//      residue, in [−q/2, q/2)), so the origin a pan keeps is the origin a
//      landing at that same start derives, and the idempotence tests that
//      compare start AND origin (zoom_to_start_would_move,
//      hold_derived_on_arrival) answer for the picture; ties to even would
//      give a start half a step off the lattice +q/2 or −q/2 by its index's parity
//      — the same lattice under two names;
//   2. the SNAP: the nearest point of that lattice to `start`,
//      origin + nearbyint(m·q), m = nearbyint((start − origin) / q) — under
//      Exact `start` itself, by construction: THE START ASKED FOR IS THE
//      REST (architect 2026-11-15, no grid: every landing exact);
//   3. the WALLS, the frame-0 lattice's [0, max_viewport_start_grid]: a snap
//      outside them rests AT the wall it passed, with origin 0.
// Degenerate geometry (the whole song visible → the park at 0; a non-numeric
// zoom → the walls alone) answers origin 0. At origin 0 — the walls, and
// every Keep or Exact whose origin is 0 (an Exact start a whole number of
// steps from frame 0) — the answer is the frame-0 lattice's (a negative
// start's nearest point is <= 0, so it rests at the left wall, 0).
ViewportRest resting_viewport_start(const AppState& a, const GuiAudio& audio,
                                    int64_t start, ViewportLattice rule) {
    return resting_viewport_start_at_level(a, audio, a.zoom_level, start,
                                           rule);
}

// The rest at the level given (THE LEVEL CORES above): the live entry above
// passes the live level, view_band_as_shown below a band's settled one.
ViewportRest resting_viewport_start_at_level(const AppState& a,
                                             const GuiAudio& audio,
                                             double level, int64_t start,
                                             ViewportLattice rule) {
    // The whole-song park, on the walls' one notion of the span
    // (whole_song_fits_painted_span: q·w in reals).
    if (whole_song_fits_painted_span(a, audio, level)) return {0, 0};

    // The rightmost frame-0 rest, through the shared right-wall owner.
    // max_viewport_start_grid re-derives total/q and the span and returns
    // max(0, total − the rounded span) when q is non-numeric.
    const int64_t max_start_grid =
        max_viewport_start_grid_at_level(a, audio, level);

    const double q =
        painter_samples_per_pixel_at_level(a, audio, waveform_area(a), level);
    if (q <= 0.0)
        return {std::min(std::max<int64_t>(start, 0), max_start_grid), 0};

    // 1. The origin under the rule, at the same painter q the item basis
    // carries into every place on the painted lattice (displayed_x_at and
    // its inverse), so the viewport's lattice and the marks' are one.
    int64_t origin = 0;
    switch (rule) {
        case ViewportLattice::Keep:
            origin = a.viewport_lattice_origin;
            if (2.0 * std::fabs(static_cast<double>(origin)) > q + 1.0)
                origin = 0;
            break;
        case ViewportLattice::Exact:
            // k0 with an exact tie TO THE RIGHT, so the origin is one
            // function of the start's place within a step (the rule text
            // above).
            origin = start - viewport_grid_point(static_cast<int64_t>(
                lattice_index_ties_right(static_cast<double>(start) / q)), q);
            break;
    }

    // 2. The snap onto that lattice (nearest_viewport_grid_point, the one
    // spelling the arrival derivation and the touch-nav wall tests share), and
    // 3. the walls, the frame-0 lattice's at every origin. (Single clamp: do
    // NOT also clamp to the off-grid max_start first — that would pull a valid
    // flush-right grid rest back off-grid.)
    const int64_t snapped = nearest_viewport_grid_point(start, q, origin);
    if (snapped < 0)              return {0, 0};
    if (snapped > max_start_grid) return {max_start_grid, 0};
    return {snapped, origin};
}

// THE REST OF A PARKED CAMERA COMING BACK (architect 2026-11-15, no grid;
// 2026-11-16: a view you come back to is the view you left) — the tab
// switch's parked band keeps THE
// LATTICE ORIGIN beside the start it parks (ViewState, app_state.h: in
// memory alone), and the restore rests the start ON THAT
// ORIGIN, so a view left by a pan — whose kept origin at a fractional step
// need not be the one Exact would derive from its start — returns the very
// picture, start and origin. THE PARKED ORIGIN IS HONORED ONLY WHERE IT IS
// STILL THE START'S OWN LATTICE at the live step: inside Keep's bound
// |origin| <= (q + 1) / 2 and with the start one of its points; a band whose
// start another writer moved since it was parked (the S/T flip's shift of the
// other tab, a start typed or loaded) or whose step changed (a level the
// chokepoint's clamp moved) fails that test and rests as any landing does, Exact
// — as does a rest the walls or a degenerate view move. Pure, at the live
// zoom, like resting_viewport_start above; its reader is the parked
// chokepoint entry below.
ViewportRest resting_parked_viewport_start(const AppState& a,
                                           const GuiAudio& audio,
                                           int64_t start,
                                           int64_t parked_origin) {
    return resting_parked_viewport_start_at_level(a, audio, a.zoom_level,
                                                  start, parked_origin);
}

// The parked rest at the level given (THE LEVEL CORES above): the live entry
// above passes the live level, view_band_as_shown below a band's settled one.
ViewportRest resting_parked_viewport_start_at_level(const AppState& a,
                                                    const GuiAudio& audio,
                                                    double level,
                                                    int64_t start,
                                                    int64_t parked_origin) {
    const ViewportRest exact = resting_viewport_start_at_level(
        a, audio, level, start, ViewportLattice::Exact);
    if (exact.start != start) return exact;   // a wall or a parked-at-0 view
    if (whole_song_fits_painted_span(a, audio, level)) return exact;
    const double q =
        painter_samples_per_pixel_at_level(a, audio, waveform_area(a), level);
    if (q <= 0.0) return exact;
    if (2.0 * std::fabs(static_cast<double>(parked_origin)) > q + 1.0)
        return exact;
    if (nearest_viewport_grid_point(start, q, parked_origin) != start)
        return exact;
    return {start, parked_origin};
}

// A STORED TAB BAND AS ITS RESTORE SHOWS IT (the rule and its reader at the
// declaration, app_state.h): the restore's own steps in its order
// (GuiActiveViews::switch_active_tab_view_to) — the cursor, the level (the
// chokepoint's level half, settle_zoom_level, is clamp_zoom_level), the
// start rested at that level as the restore's chokepoint entry rests it —
// each through the level cores above, then the painted step at that level.
GuiBandAsShown view_band_as_shown(const AppState& a, const GuiAudio& audio,
                                  const ViewState& band) {
    GuiBandAsShown shown;
    shown.cursor =
        clamp_playhead_to_live_domain(band.playhead_cursor_sample, a, audio);
    shown.zoom_level = clamp_zoom_level(a, audio, band.zoom_level);
    const ViewportRest rest = view_band_parked_pair_holds(band)
        ? resting_parked_viewport_start_at_level(
              a, audio, shown.zoom_level, band.viewport_start_sample,
              band.viewport_lattice_origin)
        : resting_viewport_start_at_level(
              a, audio, shown.zoom_level, band.viewport_start_sample,
              ViewportLattice::Exact);
    shown.start          = rest.start;
    shown.lattice_origin = rest.lattice_origin;
    shown.q = painter_samples_per_pixel_at_level(a, audio, waveform_area(a),
                                                 shown.zoom_level);
    return shown;
}

namespace {
// THE CHOKEPOINT'S LEVEL HALF, run before either rest is asked.
void settle_zoom_level(AppState& a, const GuiAudio& audio) {
    // Level ceiling (the chokepoint): every zoom write funnels through this
    // function immediately after assigning zoom_level — the same single-funnel
    // argument that placed the viewport grid snap below — so a per-file ceiling
    // assigned above (`c`'s working zoom, the settings editor's active zoom commit,
    // the tab switch's band restore, a fresh short project's second tab) can never
    // rest above the effective ceiling. The tick and on_resize only trigger
    // and delegate here. Clamped BEFORE the rest is asked so its `visible` reflects
    // the final level. clamp_zoom_level no-ops while loading. Parked (inactive-
    // tab) ViewState bands deliberately store zoom requests verbatim and are
    // governed here only once they go live -- at the tab switch's restore or tab-in.
    a.zoom_level = clamp_zoom_level(a, audio, a.zoom_level);
}

// THE CHOKEPOINT'S WRITE AND COMPARE, one body for every entry: the camera's
// start and its lattice origin written together (the invariant at
// AppState::viewport_lattice_origin), then the compare.
void settle_camera(AppState& a, const ViewportRest& rest) {
    a.viewport_start_sample   = rest.start;
    a.viewport_lattice_origin = rest.lattice_origin;
    // THE CAMERA CHOKEPOINT'S COMPARE (architect 2026-09-23): every viewport
    // write passes this function before anything reads the camera, so a
    // camera it settles somewhere other than where it settled last puts out
    // the hold posture and suspends follow for the play in flight here, once
    // for every writer (the follow lamp itself is never written here). The
    // rule, the writer inventory this claim rests on and the exempt writers
    // (which keep or re-arm their bit after this call) are at
    // AppState::camera_hold and AppState::follow_suspended. ONE COMPARE FOR
    // BOTH LATTICE RULES (Keep, Exact) AND THE PARKED RESTORE. THE CAMERA IS
    // FIVE FIELDS
    // (AppState::camera_posture_identity): the tab and the audio view ride
    // beside the start and the zoom, so a switch that lands the same two
    // numbers still registers as the change it is, and the lattice origin
    // with them (architect 2026-10-31), so a rest at the same start on
    // another lattice — another picture — does too. THE
    // TAB SWITCH THEN DERIVES THE HOLD AFRESH behind this clear (architect
    // 2026-09-29): it assigns hold_derived_on_arrival (viewport.cpp) once its
    // camera and cursor have settled, so the bit put out here stands again on
    // arrival in a tab that rests exactly where `c` would center its playhead
    // at the working zoom, clear of both walls. The S/T switch derives
    // nothing: the bit put out here at a flip stays out.
    const AppState::CameraPostureIdentity settled{
        a.viewport_start_sample, a.zoom_level,
        a.active_tab_view, a.active_audio_view,
        a.viewport_lattice_origin};
    if (settled != a.camera_posture_identity) {
        a.camera_hold      = false;
        a.follow_suspended = true;
        a.camera_posture_identity = settled;
    }
}
}  // namespace

void clamp_viewport_start(AppState& a, const GuiAudio& audio,
                          ViewportLattice rule) {
    settle_zoom_level(a, audio);
    // The lattice snap and the two walls under the rule, at the level just
    // settled (resting_viewport_start above, the arithmetic's one copy).
    settle_camera(a, resting_viewport_start(a, audio, a.viewport_start_sample,
                                            rule));
}

// THE CHOKEPOINT'S ENTRY FOR A PARKED CAMERA COMING BACK (the tab switch's
// pull): the same level half, the parked rest
// (resting_parked_viewport_start above), the same write and compare.
void clamp_viewport_start_parked(AppState& a, const GuiAudio& audio,
                                 int64_t parked_origin) {
    settle_zoom_level(a, audio);
    settle_camera(a, resting_parked_viewport_start(
                         a, audio, a.viewport_start_sample, parked_origin));
}

int playhead_pixel_x(const AppState& a, int64_t vp_start, double spp,
                     int64_t origin) {
    if (spp <= 0.0) return -1;
    return displayed_column_at(static_cast<double>(a.playhead_cursor_sample),
                               static_cast<double>(vp_start), spp, origin);
}

int scanner_pixel_x(const AppState& a, int64_t vp_start, double spp,
                    int64_t origin) {
    if (spp <= 0.0) return -1;
    // Drive the scanner's column from the CONTINUOUS predictor position
    // (playhead_scanner_precise) rather than the quantized integer sample, so a
    // per-frame viewport rescale during a strip-drag zoom slides the scanner
    // smoothly instead of jittering on integer-frame steps. The position stays
    // continuous until this one quantization, displayed_column_at's nearest
    // lattice point on the basis's own lattice index — the line's cull's
    // column (render_playhead); the line itself paints at the position's
    // exact place (scanner_exact_x below), and its damage is that line's own
    // cells (scanner_invalidate_rect below).
    return displayed_column_at(a.playhead_scanner_precise,
                               static_cast<double>(vp_start), spp, origin);
}

// The exact places (the rule at the declarations, app_state.h): the column
// siblings' own arguments through displayed_x_at.
double playhead_exact_x(const AppState& a, int64_t vp_start, double spp,
                        int64_t origin) {
    // THE LINE RIDING A MOVING FLAG (the declaration; render.h's
    // FlagWidthMotions, A MOVE): the flag's shown place — the held x in the
    // hold posture's flight, else its spring's displayed place on this
    // basis.
    if (const FlagWidthMotions::Move* m = playhead_rides_move(a)) {
        if (spp <= 0.0) return -1.0;
        return m->held ? m->shown_x
                       : displayed_x_at(m->spring.value,
                                        static_cast<double>(vp_start), spp,
                                        origin);
    }
    // THE LINE RIDING THE MAP'S BLEND (the declaration; canvas_scroll.h's
    // THE MAP'S BLEND): the place the blend shows, on this basis.
    if (playhead_rides_map_blend(a)) {
        if (spp <= 0.0) return -1.0;
        return displayed_x_at(playhead_shown_sample(a),
                              static_cast<double>(vp_start), spp, origin);
    }
    return cursor_frame_exact_x(a.playhead_cursor_sample, vp_start, spp,
                                origin);
}

double cursor_frame_exact_x(int64_t frame, int64_t vp_start, double spp,
                            int64_t origin) {
    if (spp <= 0.0) return -1.0;
    return displayed_x_at(static_cast<double>(frame),
                          static_cast<double>(vp_start), spp, origin);
}

double scanner_exact_x(const AppState& a, int64_t vp_start, double spp,
                       int64_t origin) {
    if (spp <= 0.0) return -1.0;
    return displayed_x_at(a.playhead_scanner_precise,
                          static_cast<double>(vp_start), spp, origin);
}

// Shrink-and-pad: produce a union rectangle covering both inputs. Used to
// bundle the two playhead-column invalidations into a single expose when
// they overlap (e.g., arrow key at zoom level 0 moves by 1 pixel).
GuiRect union_rect(GuiRect a, GuiRect b) {
    const int x0 = std::min(a.x, b.x);
    const int y0 = std::min(a.y, b.y);
    const int x1 = std::max(a.x + a.w, b.x + b.w);
    const int y1 = std::max(a.y + a.h, b.y + b.h);
    return GuiRect{x0, y0, x1 - x0, y1 - y0};
}

bool rects_intersect(GuiRect a, GuiRect b) {
    if (a.x + a.w <= b.x || b.x + b.w <= a.x) return false;
    if (a.y + a.h <= b.y || b.y + b.h <= a.y) return false;
    return true;
}

// The narrow playhead-damage rect: THE PLAYHEAD'S SHAPE, the cursor's line
// with its bar in the lane. ONE CONSUMER, Viewport::invalidate_playhead_columns,
// which builds one per column (old and new), unions them when they are close
// and invalidates what comes out — the narrow-on-plate shape of a playhead
// move (the rule and the per-site table are at playhead_pixel_x,
// app_state.h), WHICH TWO SITES TAKE: the marker drag's tow and the bar's
// drag (Viewport::tow_playhead_to, Viewport::drag_playhead_to;
// architect 2026-11-16, the beats), the cursor writes that run at a
// motion's cadence. Every other cursor write is
// discrete and takes the full-area shape, and the scanner — a line with no
// bar in the lane — has its own rect (scanner_invalidate_rect below). THE
// BOX IS THE BAR'S PAINTED REACH (2026-10-09, ON SCREEN IS AS PAINTED; the
// bar architect 2026-12-03): the bar stands on the real interval
// [x − t / 2, x + t / 2] at the playhead's exact x, t waveform_line_px, in
// the lane and as the line down the canvas alike, x within half a px of
// `col`, so the columns it can touch are [col − ceil(t / 2) − 1,
// col + ceil(t / 2) + 1) (handle_paint_reach_px, render.h: 5 each side, 10
// device px on the tablet at 200 %) — its rows the envelope's, below — so a
// move repaints every column the bar and the line stood on.
// `col` is the waveform's own column (offset from area.x, as every
// playhead pixel is) — THE PAINTED COLUMN, playhead_pixel_x's on the plate
// basis, the same number render_playhead culls the line by and the lane's
// bar is culled on (the nearest lattice point on the lattice's own index,
// displayed_column_at), so the damage is built on the column the paint
// uses — and the box is placed at area.x + col, the canvas's own origin
// (0: the canvas stands edge to edge, 2026-11-19).
GuiRect playhead_invalidate_rect(const GuiRect& area,
                                 int px_col) {
    const int col = area.x + px_col;
    const int reach = handle_paint_reach_px();
    const int x0 = std::max(area.x, col - reach);
    const int x1 = std::min(area.x + area.w, col + reach);
    if (x1 <= x0) return GuiRect{area.x, 0, 0, 0};
    // THE ENVELOPE: FROM THE SURFACE'S FIRST ROW THROUGH THE WAVEFORM
    // AREA'S FOOT (architect 2026-11-16, the beats) — row 0, the very row
    // the discrete moves' damage starts at (damage_window_top_rows,
    // Viewport::invalidate_waveform_area), so the boundary is one fact. THE
    // PLAYHEAD'S PIXELS ARE ALL INSIDE IT:
    // its bar in the lane from its top, behind the flags
    // (paint_ruler_row, the flag blit over it under the same clip), and its
    // line on the canvas's rows (paint_playheads), ONE rect, the bar and the
    // line whole in one clip, and they repaint as they stand (each lane's
    // painter is clip-driven; a stash a narrow clip does not cover is not
    // republished — the bar's own as-painted rect, whose hull is the bar's
    // ruler rows inside these columns, is): the surface's first row through
    // the waveform's foot. A layout with no such row gives an empty rect.
    const int y0 = 0;
    const int y1 = area.y + area.h;
    if (y1 <= y0) return GuiRect{area.x, 0, 0, 0};
    return GuiRect{x0, y0, x1 - x0, y1 - y0};
}

// THE SCANNER'S DAMAGE RECT (architect 2026-11-16, the beats: a scanner
// frame repaints the scanner's own pixels and no chrome above the canvas,
// which holds nothing of it — a small repaint, little of the chrome redrawn
// and uploaded; the GPU draws every frame whole, GuiPlatform::present): THE
// HULL OF ITS LINE'S OWN SPAN OVER THE CANVAS'S ROWS — waveform_line_span (render.h, the line's one
// rule) at the scanner's exact place `x` (scanner_exact_x's on the PLATE
// basis: device px from area.x), over `area`'s rows, through hull (render.h,
// the one conversion to pixels). THE SCANNER IS THAT LINE AND NOTHING ELSE:
// one Tint record of the canvas list (paint_scanner → render_playhead →
// the sink's blended rect over exactly this span and these rows), no head,
// nothing in the ruler or the lanes and nothing of cairo's — so
// the rect holds every pixel the scanner's painter can touch at that x, and
// no more: the record's cells are the floor of the span's left edge through
// the ceil of its right (GuiCanvasSink::blended_rect), the hull's own, and
// render_playhead's cull, on the whole column, drops only a line whose span
// is empty (its reach is wider than the line: the bar's, ceil(t / 2) + 1,
// more than its half width and half a px). The list's clip (the canvas's
// paint area, waveform_area) only cuts the line shorter. THE SPAN'S EMPTINESS IS THE RECT'S: a
// line with no part inside the strip — the scanner off screen — is an
// empty rect (w 0), and so is an area with no rows.
// TWO CONSUMERS: Viewport::
// invalidate_scanner_line builds one per place (old and new), unites them
// when they touch and invalidates what comes out — REAL DAMAGE, for the two
// per-frame scanner sites and the launch's and the stop's edges
// (Viewport::invalidate_standing_scanner, architect 2026-11-16), and
// for THE WAVEFORM'S HOVER LINE, the same 4-U line over the same rows
// (Viewport::invalidate_hover_line, architect 2026-11-21: this
// rect its one owner too);
// the tick's offscreen fallback in this file reads only the WIDTH, as an
// emptiness test. The narrow-on-plate shape (the rule and the per-site
// table at playhead_pixel_x, app_state.h).
// WHAT IT DOES NOT COVER IS NOT THE SCANNER'S: the passes drawn after the
// scanner (the
// zoom anchor's stem, the sweep highlight) blend over whatever stands under
// them pixel by pixel and are damaged by their own producers; every road
// that moves the scanner's place by moving the VIEWPORT (a pan, a zoom,
// FOLLOW's scroll, a plate's publication) damages the waveform area whole.
GuiRect scanner_invalidate_rect(const GuiRect& area, double x) {
    const WaveformLineSpan span = waveform_line_span(area.x, area.w, x);
    if (span.empty()) return GuiRect{area.x, area.y, 0, 0};
    return hull(GuiRectF{span.x0, static_cast<double>(area.y),
                         span.x1 - span.x0, static_cast<double>(area.h)});
}

namespace {

// What one session hands back to the loop. `reopens` SAYS WHICH OF run()'S
// TWO RETURNS IT WAS (the loop contract, platform.h): false, the session
// ended the process, with `exit_status` — 0 for a clean quit and 1 for a
// FATAL IN-SESSION LOAD REFUSAL, the same status the loop's own reopen
// refusal and startup's refusal of an unusable projects folder return, so
// one refusal class has one status on every road (the session's one writer
// is the fatal-load bit in run_project); true, a run stop, and the loop
// builds the next session around `reopen`, THE NAME OF THE PROJECT TO OPEN,
// OR AROUND NO PROJECT WHERE THE NAME IS EMPTY (architect 2026-12-09;
// AppState::reopen_project names the one road that stops a run with it
// empty, the delete of the open project with no other to open). `drop_file`,
// non-empty, says the reopen is
// A DROP'S PLACEMENT and is the dropped file's name in its folder
// (AppState::reopen_drop_file, read with the name): the loop
// places the staged file as `<reopen>/<drop_file>` before it resolves the
// name (place_dropped_source). `deletes` names the project whose folder the loop
// removes before it resolves the reopen (AppState::reopen_deletes_project:
// the projects page's delete of the open project), empty on every other
// reopen. `renames` names the project whose folder the loop renames to
// `reopen` before it resolves the reopen (AppState::reopen_renames_project:
// the projects page's rename of the open project, architect 2026-12-09),
// empty on every other reopen.
struct GuiProjectOutcome {
    int         exit_status = 0;
    bool        reopens     = false;
    std::string reopen      = {};
    std::string drop_file   = {};
    std::string deletes     = {};
    std::string renames     = {};
};

// THE STICKY LAMPS' ONE WRITER (architect 2026-11-24: the sticky lamps are
// stored as they stand): ON EVERY TICK, ahead of the tick's early returns,
// so every mode reaches it (the `h` view's MAGNIFY), the
// live bits — AppState::show_waveform_magnification, ::follow and
// ::restrict, and RELEASE's, the device's own fact
// (GuiPlayback::device_released, architect 2026-11-26) — are held against
// the struct's
// DeviceConfig::lit_lamps, and on a difference the struct takes the live
// set and the config is written ONCE, by the settings editor's one road
// (GuiSettingsEditor::persist_device_config: a failure prints and cards,
// the struct keeping the live set, so a failed write is not retried every
// tick). WHY HERE, ONE SITE: it reads the bits, not the acts, so EVERY
// WRITER OF A LAMP, PRESENT AND FUTURE, IS CAUGHT — the user's press, the
// FOLLOW / RESTRICT radio's lit edge and RELEASE's ends (the program's
// darkenings of a sticky lamp — the return and a play's reopen put RELEASE
// out, architect 2026-11-26; a zoom and the `h` view's entry put none of
// the four out, architect 2026-11-25) and the open's own seat (which leaves
// no difference: it seats all four, MAGNIFY's included, before the loop's
// first tick, GuiInputHandler::seat_lit_lamps) — with no config write
// threaded through any of them. A tick with no difference costs the
// struct's four compares.
void refresh_lit_lamps(AppState& app, GuiSettingsEditor& settings_editor,
                       const GuiPlayback& playback) {
    DeviceConfig& cfg = *app.device_config;
    const DeviceLitLamps live{
        .magnify  = app.show_waveform_magnification,
        .follow   = app.follow,
        .restrict = app.restrict,
        .release  = playback.device_released()};
    if (live == cfg.lit_lamps) return;
    cfg.lit_lamps = live;
    (void)settings_editor.persist_device_config();
}

// THE SOUNDING TRIM'S ONE WRITER WHILE A STREAM STANDS (architect
// 2026-12-29; the output's own entry of `playback_trims`, device_config.h's
// head): ON EVERY TICK, beside the sticky
// lamps' writer and for its reason — it reads the value, not the acts, so
// every road that moves what should sound is caught with no call threaded
// through any of them — the engine is handed THE SOUNDING TRIM
// (sounding_playback_trim_tenths, settings_editor.h: the value under the
// settings page's held handle, else the config's for the output the stream
// stands on). So a value the handle
// comes to sounds within a tick, its lift's commit changes nothing heard,
// and a hold that ends any other way — the page closed under the pen — is
// the config's value again at the next tick. THE SEAT COMPARES
// (GuiPlayback::set_trim: a value already seated stores nothing), so a still
// tick costs the derivation and one compare. A NEW OUTPUT'S FIRST GAIN IS NOT
// THIS TICK'S BUT THE OPEN'S (playback.h's THE OUTPUT AND ITS TRIM), which
// seats the config's value for it before the stream starts; the tick after
// finds the same value seated.
void refresh_playback_trim(const AppState& app, const GuiPlayback& playback) {
    GuiPlayback::set_trim(sounding_playback_trim_tenths(app, playback));
}

// ONE SESSION: the whole object set built, run and torn down. `project` IS
// THE PROJECT IT IS BUILT AROUND, OR NONE — A SESSION WITH NO PROJECT
// (architect 2026-12-09: "It should allow no loaded project as a valid
// state"; no_project_at_rest, app_state.h, states what lives in it). THE SET
// IS THE SAME SET EITHER WAY, built whole and wired by reference, so every
// surface the state keeps live (the Projects page, the settings page, the
// drop, the close) runs on the objects it always runs on. WHAT A SESSION
// WITH NO PROJECT LEAVES OUT IS THE LOAD AND EVERYTHING THAT FOLLOWS ONE,
// each having no subject: the audio, the sidecars and the peaks
// (GuiFileLoader::load_file, which also brings up the engine and its
// stream), the write of `last_project`, the history walk's prefetch scan
// and the GitHub check (their workers stand idle), the Play Renders
// refresh, the target preview, the open's fade and the car's now-playing
// (the tick's loop returns ahead of the publisher with no audio; the head
// unit is told once that nothing is loaded instead,
// GuiPlatform::withdraw_media_state). AppState
// stays as it was constructed, its one difference the session's bit
// (AppState::no_project, seated below).
// `carried_failure`: a failure of the loop's own between the previous
// session and this one, one clause, raised as a failure notice to be
// acknowledged at this session's open (the open project's delete whose
// removal failed, or its rename whose rename failed, gui_main's loop); empty
// with none. `carried_notice`: a notice of the launch's own, one clause,
// raised as a timed notice at this session's open, the first session's alone
// (the waveform's grow not proportional at this screen zoom, gui_main's
// seeding; architect 2026-12-10); empty with none.
GuiProjectOutcome run_project(GuiPlatform&            gui,
                              DeviceConfig&           device_config,
                              int&                    held_display_width_px,
                              RenderCache&            render_cache,
                              const std::optional<GuiProjectSource>& project,
                              bool&                   window_up,
                              const std::string&      carried_failure,
                              const std::string&      carried_notice) {
    AppState     app;
    GuiAudio     audio;
    GuiPlayback  playback;
    WaveformCache wf_cache;
    // Top-strip flag rects live on their own surface, rebuilt
    // synchronously from on_tick. Constructed alongside wf_cache so they share
    // the same lifetime; passed by reference into GuiPaintHandler. (Trim has no
    // cache — its scrim is the canvas list's switch, paint_trim_scrim; the playhead's
    // line takes its stem's tone off this cache's own published stash,
    // paint_playheads.)
    FlagCache     flag_cache;

    // THE DEVICE CONFIG'S LIVE VALUES, mirrored into this project's AppState
    // from the loop's one struct, and the struct itself seated by pointer:
    // `projects_repo` keeps its AppState field (its readers did not move),
    // and its commit writes both the field and the struct, then the file
    // (the callers inventory at write_device_config, device_config.h).
    app.device_config = &device_config;
    app.projects_repo = device_config.projects_repo;
    // THE SESSION'S BIT, ITS ONE WRITE (AppState::no_project): seated here,
    // before any object reads the state, and never written again.
    app.no_project = !project.has_value();

    // THE WINDOW, ONCE PER PROCESS: the first session opens it and
    // every later one inherits it standing (the loop contract, platform.h).
    // It is here rather than ahead of the loop because init() takes
    // AppState's cold size, which is a per-project object's — and the scale
    // and the touch slop are already installed by gui_main by the time the
    // first session runs, so the first configure and the first painted frame
    // are at the display's scale.
    if (!window_up) {
        if (!gui.init(app.width, app.height)) {
            return {.exit_status = 1};
        }
        window_up = true;
        // THE DISPLAY KEEP-ALIVE'S NUMBERS, announced once per process so a
        // build carrying the brief window and the pointer's road is
        // confirmable in logcat (the ruling at kDisplayKeepAliveFastStopMs,
        // playback_lifecycle.h). No line at an arming: it would print on
        // every fast tap.
        std::fprintf(stderr,
                     "warptempo_gui: display keep-alive: a Stop within %lld ms "
                     "of its Play keeps the panel awake for %lld ms past it, "
                     "and the pen or a contact at the canvas while there, "
                     "one frame after %lld ms without a present\n",
                     static_cast<long long>(kDisplayKeepAliveFastStopMs),
                     static_cast<long long>(kDisplayKeepAliveWindowMs),
                     static_cast<long long>(gui.display_keep_alive_ms()));
    }

    // -- Viewport + invalidation helpers ------------------------------------
    //
    // The viewport-mutation and invalidation helpers are methods on the
    // Viewport struct (viewport.{cpp,h}). Every other
    // cross-cutting operation is a method on its owning struct constructed
    // below — stop_playback_if_playing / toggle_playback
    // on playback_lifecycle, save on save_ops, request_close /
    // activate_response on prompt, refresh_active_tab_view_from_app on
    // active_views — reached by their callsites as direct method calls.

    Viewport viewport(app, audio, gui, playback);
    // THE NOTIFICATION CARDS (2026-08-29): before every producer that holds
    // it — the target preview, the render player, the propagate and the
    // input handler. Its clock is the on_tick fork below; its stack dies with
    // this AppState (its own per-project scope, by construction).
    GuiNotifications notifications(app);
    GuiPlaybackLifecycle playback_lifecycle(app, audio, playback, viewport,
                                            notifications);
    Selection selection(app, audio, viewport);
    GuiAsyncRenderer async_renderer;
    if (!async_renderer.init()) {
        std::fprintf(stderr,
            "warptempo_gui: Failed to start async renderer; exiting\n");
        return {.exit_status = 1};
    }
    // Waveform-cache rebuild runs on this dedicated worker; the
    // paint thread becomes blit-only. Must be constructed before
    // GuiPaintHandler (which takes it as a reference).
    GuiWaveformWorker waveform_worker;
    if (!waveform_worker.init()) {
        std::fprintf(stderr,
            "warptempo_gui: Failed to start waveform worker; exiting\n");
        return {.exit_status = 1};
    }
    // THE CHECKPOINT WORKER (2026-08-07): the publish chord's two acts — the
    // main page's Save and Commit and the `h` view's Force Save and Commit
    // (GuiInputHandler::run_publish_chord's head) — run their git steps here,
    // off the GUI thread, so the window never
    // freezes for as long as the remote takes, and so does the GitHub check
    // (2026-09-27). Single job in flight, completion delivered through
    // its own eventfd below; shutdown() JOINS an act in progress at quit (the
    // state is saved before the act is dispatched at all, so the wait loses
    // nothing) and abandons a check.
    GuiHistoryCommitWorker history_commit_worker;
    if (!history_commit_worker.init()) {
        std::fprintf(stderr,
            "warptempo_gui: Failed to start the checkpoint worker; exiting\n");
        return {.exit_status = 1};
    }
    // THE HISTORY WALK'S PREFETCH WORKER (2026-08-07): the `h` view's commit
    // walk is built here, at startup and off the GUI thread, instead of at every
    // `h`. It streams its members back through its own ready fd (wired below,
    // after the input handler exists — the drain has a reaction as well as a
    // store to fill). Fatal on a failed init like its three siblings: with no
    // worker there is no walk, and the view would open empty forever.
    GuiHistoryPrefetch history_prefetch;
    if (!history_prefetch.init()) {
        std::fprintf(stderr,
            "warptempo_gui: Failed to start the history prefetch worker; "
            "exiting\n");
        return {.exit_status = 1};
    }
    // THE RENDER CACHE IS THE CALLER'S — the one per-process instance gui_main
    // constructs, inits and shuts down around the whole project loop (its
    // reasoning is there): target-view reuse, the archival reuse/publish
    // rungs and the loaded-in-place render's survival after the batch
    // folder is wiped all read it through target_render, which holds it by
    // reference and is constructed just below. A failed init() there leaves
    // the cache disabled (every lookup misses), so target_render needs no
    // special-casing.
    // GuiTargetRender is the cancel-restart dispatcher for target-view
    // live audio. It must be constructed after async_renderer
    // (a dependency) and BEFORE the op clusters (which take it as a
    // ref). The trigger() method is a no-op in source view, so injecting
    // it into source-view-only call sites is harmless.
    GuiTargetRender target_render(app, audio, async_renderer, playback,
                                  viewport, render_cache, notifications);
    // Paint handler constructed before file_loader, which applies a size
    // change through its on_resize (the shared geometry-and-cache rebuild
    // path).
    GuiPaintHandler paint_handler(app, audio, playback,
                                  wf_cache, flag_cache, waveform_worker, gui);
    // file_loader holds a GuiTargetRender& (its end-of-load ensure_ready()
    // dispatches the eager target preview), so it must be constructed after
    // target_render.
    GuiFileLoader file_loader(app, audio, gui, playback, viewport,
                              target_render, paint_handler, selection);
    GuiActiveViews active_views(app, audio, viewport, selection,
                                playback_lifecycle);
    // THE A/B AUDITION (2026-08-26): after active_views and target_render,
    // both of which it holds; before the input handler, which holds it. Its
    // advance is called from the tick's natural-end branch below.
    GuiAbAudition ab_audition(app, audio, playback, playback_lifecycle,
                              active_views, target_render, notifications);
    Undo undo(app, viewport, selection, playback_lifecycle, active_views,
              target_render);
    GuiPhaseResetMarkersOps phase_resets(app, audio, viewport, selection, undo,
                                         playback_lifecycle, target_render);
    GuiWarpMarkersOps warpops(app, audio, viewport, selection, undo,
                              playback_lifecycle, target_render);
    MarkerDragOps marker_drag(app, audio, viewport, undo, target_render);
    GuiFlagEditor flag_editor(app, audio, viewport, selection, undo,
                              target_render, notifications,
                              playback_lifecycle);
    GuiRendersDir renders_dir(app);
    // THE RENDER PLAYER (2026-08-28): after renders_dir and target_render,
    // both of which it holds; before the input handler, which holds it. Its
    // tick is the on_tick fork below, its buffer dies with this AppState
    // (after playback.shutdown at the session tail, so the engine never
    // outlives what it is bound to).
    GuiRenderPlayer render_player(app, audio, gui, playback, playback_lifecycle,
                                  viewport, target_render, renders_dir,
                                  notifications);
    // The stop body's back-pointer onto the player (the field's own comment,
    // playback_lifecycle.h): the one stop body publishes the head unit's
    // "paused" from its player fork, and the player is built after it.
    playback_lifecycle.render_player = &render_player;
    // THE SCORE VIEWER (2026-10-26, score_viewer.h), beside the player: its
    // acts over AppState::ScoreViewer, reached from the input handler
    // (wired below) and its tick. It holds the engine and the target render
    // for its soundtrack's bind and its close's re-express (2026-10-26),
    // the player's own pair.
    GuiScoreViewer score_viewer(app, audio, playback, viewport,
                                playback_lifecycle, target_render,
                                notifications);
    PhaseResetPropagate phase_reset_propagate(app, viewport, undo,
                                              target_render, active_views,
                                              playback_lifecycle,
                                              notifications, selection);
    GuiSaveOps save_ops(app, undo, active_views, notifications);
    GuiPrompt prompt(app, gui, viewport,
                     phase_reset_propagate,
                     save_ops, playback_lifecycle, render_player);
    GuiSettingsEditor settings_editor(app, viewport, playback_lifecycle,
                                      notifications);
    gui.set_worker_completion_fd(async_renderer.completion_fd(),
        [&async_renderer]() { async_renderer.on_completion_event(); });
    gui.set_waveform_worker_completion_fd(waveform_worker.completion_fd(),
        [&waveform_worker]() { waveform_worker.on_completion_event(); });
    gui.set_history_worker_completion_fd(history_commit_worker.completion_fd(),
        [&history_commit_worker]() {
            history_commit_worker.on_completion_event();
        });
    GuiInputHandler input_handler(app, audio, gui, playback,
                                  viewport, selection, undo,
                                  warpops, phase_resets,
                                  marker_drag,
                                  flag_editor,
                                  renders_dir, active_views, ab_audition,
                                  render_player, notifications,
                                  phase_reset_propagate,
                                  async_renderer,
                                  history_commit_worker,
                                  history_prefetch,
                                  playback_lifecycle, save_ops, prompt,
                                  settings_editor, target_render,
                                  paint_handler);
    // THE HEAD UNIT'S SECOND OWNER (2026-09-17), per project like the player:
    // the cluster that drives the project's own transport while the render
    // player is closed. After the input handler, from which it takes the
    // undo / redo act body for the console's Previous and Next AT REST, the
    // play's key gates (Space's, car_play_refused_by_key_gates) for its Play
    // and for the seek those two buttons make over a live session (architect
    // 2026-11-20), and the editor modal predicate for its admission (the
    // contract at car_transport.h; the hook below is the one partition
    // between the two owners).
    GuiCarTransport car_transport(app, audio, gui, playback,
                                  playback_lifecycle, viewport, target_render,
                                  input_handler);
    // The prompt's back-pointer, for the render player's load confirmation
    // (its one reader is recorded at the member, prompt.h).
    prompt.input = &input_handler;
    input_handler.score_viewer = &score_viewer;
    // And the A/B audition's, for the `c` command each half opens with (its
    // one reader is apply_working_zoom; the rule is at ab_audition.h).
    ab_audition.input = &input_handler;
    // And Undo's, for the S/T chokepoint (switch_active_audio_view_to): a
    // restore puts the reader back in the
    // view the entry recorded (UndoEntry, app_state.h), and the S/T axis of it is
    // the input handler's (the other two are GuiActiveViews', which Undo holds
    // outright).
    // Its one reader is recorded at the member, undo.h.
    undo.input = &input_handler;
    // The prefetch's ready fd is wired HERE rather than beside the other three,
    // because its callback needs the input handler: a drain fills the store AND,
    // while the view stands, damages the window for a walk that just grew.
    // AND IT ENDS AT THE SEAT (architect 2026-12-17; GuiInputHandler::
    // settle_selection_on_playhead): a failed scan closes the view under the
    // user, and the exit is a change of the lane shown.
    gui.set_history_prefetch_completion_fd(history_prefetch.completion_fd(),
        [&input_handler]() {
            input_handler.on_history_prefetch_ready();
            input_handler.settle_selection_on_playhead();
        });

    // THE STICKY LAMPS, SEATED FROM THE DEVICE CONFIG (architect 2026-11-24;
    // MAGNIFY's seat 2026-12-07; the rule at GuiInputHandler::seat_lit_lamps):
    // here, with their owners built and before the loop's first tick, whose
    // comparator (refresh_lit_lamps) then finds no difference — all four
    // before the load, which none of them waits for.
    input_handler.seat_lit_lamps(device_config.lit_lamps);

    // Viewport worker kick: NOTHING REQUESTS IT DIRECTLY —
    // kick_waveform_render's one call site is kick_waveform_sync's
    // callback-unwired fallback, and this wiring stays for it. The
    // worker's undriven work — a window resize and the launch load, both of
    // which run on_resize, which only stores the new dimensions, re-clamps
    // zoom/viewport, and re-anchors the playback predictor if the level moved:
    // no enqueue and no cache rebuild there, a resize owing the gain nothing
    // (the reasoning at GuiPaintHandler::on_resize) — is discovered when
    // maybe_enqueue_waveform_render's dirty-detect sees the changed fingerprint
    // on the next tick, which is also where the cache rebuild happens. (Pan, zoom, center and the one-shot jumps do NOT come here at
    // all: they are user-driven and owe the synchronous render through
    // request_waveform_sync_ below.) maybe_enqueue_waveform_render is
    // main-thread-safe and idempotent
    // against the on_tick backstop, so a call here would only shorten
    // input-to-render latency. See Viewport::kick_waveform_render.
    viewport.request_waveform_render_ =
        [&]() { paint_handler.maybe_enqueue_waveform_render(); };

    // (No pan callback: a pan routes through request_waveform_sync_ below,
    // like zoom — one render path for moving and resting plates.)

    // Every user-driven viewport change routes here instead of the async
    // worker — zoom, scroll/pan, and the one-shot jumps alike: it OWES the
    // synchronous plate rebuild (architect 2026-10-13), which the pre-paint
    // hook below runs once per frame from the latest state, publishing the
    // displayed fingerprint before the damage list is read so the overlays
    // and waveform land in the same frame. See Viewport::kick_waveform_sync
    // and GuiPaintHandler::force_synchronous_waveform_rebuild.
    viewport.request_waveform_sync_ =
        [&]() { paint_handler.owe_waveform_rebuild(); };
    // The marker drag release's seam (the rule at
    // MarkerDragOps::commit_drag's tail, the contract at its Viewport
    // declaration): the flag-only refresh.
    viewport.refresh_flag_cache_ =
        [&]() { paint_handler.maybe_rebuild_flag_cache(); };
    // The marker drag's tow's seam (architect 2026-11-16, the beats; the
    // contract at its Viewport declaration and Viewport::tow_playhead_to):
    // the cursor's column on the PLATE basis, the basis paint_playheads and
    // the lane's bar draw it through — the same three fields, read the
    // way the pre-paint hook's scanner advance reads them.
    viewport.plate_playhead_column_ = [&]() {
        const GuiPaintHandler::PlateViewportBasis pb =
            paint_handler.plate_viewport_basis();
        return playhead_pixel_x(app, static_cast<int64_t>(pb.vp_start),
                                pb.spp, pb.lattice_origin);
    };
    // The launch's and the stop's seam (architect 2026-11-16; the
    // contract at its Viewport declaration and
    // Viewport::invalidate_standing_scanner): the scanner's exact place on
    // the PLATE basis, the expression the two per-frame scanner sites below
    // read and paint_scanner paints by.
    viewport.plate_scanner_x_ = [&]() {
        const GuiPaintHandler::PlateViewportBasis pb =
            paint_handler.plate_viewport_basis();
        return scanner_exact_x(app, static_cast<int64_t>(pb.vp_start),
                               pb.spp, pb.lattice_origin);
    };

    // The touch navigation (2026-08-11; ELEVEN hooks): the
    // platform's nav frames —
    // the two-finger PINCH ZOOM (zoom only, 2026-08-14: two fingers
    // never pan, the nav body discarding their centroid delta), and the
    // phone model's
    // single-finger frames born of a drag starting on the pan surface — the
    // pan, or under the ctrl bit (the S Pen's button on the tablet,
    // 2026-09-25) the one-finger zoom — drive the input handler's ONE
    // touch-nav body, which runs the
    // strip-drag family's own viewport chokepoint — one narrow
    // platform-to-GUI hook set. The PAN-ZONE QUERY is the third hook: the
    // platform asks it once at each first finger's down, and the GUI answers
    // the NAVIGATION SURFACE — the whole waveform and nothing else
    // (2026-09-25) — surface geometry only, save the yield to the score
    // viewer's page standing over the waveform (touch_point_in_pan_zone's
    // clause), every other refusal staying
    // per-frame in the update body and in the region begin;
    // off it the platform opens no window at all, the down being the pointer
    // on contact, so no nav gesture can begin anywhere else (2026-09-25).
    // THE SWEEP-ARMED QUERY AND THE REGION TRIO are THE TRIM ARM LAMP's
    // (architect 2026-11-07): asked at the zone window's slop
    // crossing with no ctrl standing, a lit lamp turns the pan into the
    // region former — begin at the down point, one update per frame, an end
    // that always fires (contracts
    // at GuiPlatform::set_touch_nav_hooks; the GUI bodies at
    // begin_touch_region's declaration).
    // A one-finger gesture off the zone needs no wiring: it
    // is translated into the ordinary pointer deliveries above, at contact, and nothing
    // on this side can tell which device produced them. Contracts at
    // GuiPlatform::set_touch_nav_hooks (the platform half) and at
    // apply_touch_nav_update's declaration (the GUI half).
    //
    // INPUT WAITS FOR THE PICTURE (architect 2026-10-27, the open's
    // presentation hold — platform.h's head owns the rule): while the hold
    // stands the glass shows at most THE HOLD'S ONE FRAME, this set's empty
    // waveform with no project loaded (the load's entry, the tick below),
    // so every PRESS-CLASS hook below DROPS what it is handed (ON SCREEN IS
    // AS PAINTED): before the load an act would land on a picture with no
    // piece, where every key is a no-op by redesign_button_enabled's
    // no-piece term (and the chrome shows every key greyed under the hold,
    // ui_snapshot.cpp's write_keys, its `enabled` line), and after it on a
    // piece the glass has not shown. The one frame
    // is a paint, not a release, so presentation_held() reads true across it
    // and the drop spans the whole open. Dropped: the Material chrome's
    // commands, the canvas's button press, a touch navigation frame, the
    // armed sweep's begin, and the car's buttons. A DROP, NOT A
    // QUEUE: input arriving during the load (read when the loop resumes)
    // and the plate's few milliseconds after it is gone, the simplest shape
    // that never acts unseen. Everything else passes, each finding no claim
    // to act on: the button's release (a release with
    // no press of this set's is the run stop's own case, platform.h), the
    // motion (hover is a model the next painted frame reads), the touch
    // updates and ends (self-guarded on their begins: a dropped region
    // begin arms nothing, and the navigation's end clears a seat no frame
    // made), the pointer's leave, the activation edge, and the close
    // request (its exit).
    const auto open_unseen = [&gui]() { return gui.presentation_held(); };
    gui.set_touch_nav_hooks(
        [&](const GuiTouchNavFrame& frame) {
            if (open_unseen()) return;
            input_handler.apply_touch_nav_update(frame);
        },
        [&]() { input_handler.end_touch_nav(); },
        [&](const GuiPointerPlace& at) {
            // THE FIRST CONTACT'S DOWN CATCHES THE WAVEFORM'S FLING AND
            // STRETCH (architect 2026-11-29; canvas_scroll.h's WHAT ENDS A
            // FLING, GuiInputHandler::catch_canvas_scroll): this query is the
            // platform's one call at every first contact's down, wherever it
            // lands and ahead of anything that down delivers, so the catch
            // rides it; the zone's answer below reads nothing of it.
            input_handler.catch_canvas_scroll(at);
            return input_handler.touch_point_in_pan_zone(at);
        },
        [&]() { return input_handler.touch_sweep_armed(); },
        [&](const GuiPointerPlace& at) {
            if (open_unseen()) return;
            input_handler.begin_touch_region(at);
        },
        [&](const GuiPointerPlace& at) {
            input_handler.update_touch_region(at);
        },
        [&]() { input_handler.end_touch_region(); });
    // THE PEN'S RETAINED ZOOM ANCHOR'S RELEASE (architect 2026-09-27): the
    // platform fires it where a retained anchor dies — its inventory is at
    // GuiPlatform::set_pen_zoom_anchor_release_hook (platform_android.h). Its
    // partner, the
    // retention itself, is a query end_touch_nav asks
    // (GuiPlatform::pen_lift_keeps_zoom_anchor), not a hook.
    gui.set_pen_zoom_anchor_release_hook(
        [&]() { input_handler.release_pen_zoom_anchor(); });
    // THE LIFT'S FLING, AS ANDROID ANSWERED IT (architect 2026-11-29;
    // canvas_scroll.h's THE OFFER): the platform passes the bridge's message
    // through, immediately ahead of the lift's own event, and the
    // navigation's end inside that lift takes it, a pan's or the barrel
    // zoom's (GuiInputHandler::note_fling_offer, end_touch_nav).
    gui.set_fling_offer_hook([&](int velocity_px_s, int distance_px,
                                 int duration_ms) {
        input_handler.note_fling_offer(
            GuiFlingOffer{velocity_px_s, distance_px, duration_ms});
    });

    auto invalidate_scanner_line     = [&](double a, double b) { viewport.invalidate_scanner_line(a, b); };
    auto follow_scanner              = [&]() { viewport.follow_scanner(); };

    bool initial_load_done = false;
    // THE LOAD HAS RETURNED, SUCCEEDED (its one writer, the startup tick's
    // load branch): the open's release waits on it (the tick's release
    // block; platform.h's head).
    bool open_loaded = false;
    // THE BLANK PAGE STANDS (its one writer, the startup tick's no-project
    // arm, in a session with no project alone): the hold's one frame is
    // presented and nothing is to be loaded, so the open's release is owed
    // nothing more (the tick's release block; platform.h's head).
    bool blank_stands = false;
    // THE SETTINGS FILE'S SETTLED BASELINE IS TAKEN (its one writer, the
    // tick's release block): once, at the open's release.
    bool settings_baseline_settled = false;
    // THE OPEN'S FADE IS ASKED (its one writer, the tick's release block):
    // once, at the open's release (canvas_scroll.h's THE FADE).
    bool open_fade_asked = false;

    // THE SESSION'S FATAL-LOAD BIT (2026-08-29), the ONE owner of this
    // session's non-zero exit status. Every in-session load refusal is
    // TERMINAL — a project is opened by rebuilding this whole object set and
    // there is no in-session replacement surface — and the loop's own reopen
    // refusal (resolve_project, gui_main) returns 1, as startup's does; this
    // bit gives a refused load the same status, so a wrapper tells a refused
    // load from a clean quit. ONE WRITER, the load
    // tail below — every deeper failure (the decode, the four sidecar arms,
    // the collision, the past-EOF walls) requests exit AND returns false, so
    // they all converge on that one `if`. A clean quit leaves it false.
    bool fatal_load = false;

    // -- Redraw -------------------------------------------------------------

    gui.set_on_redraw([&](cairo_t* cr, int x, int y, int w, int h) {
        paint_handler.on_redraw(cr, x, y, w, h);
    });

    gui.set_on_resize([&](int w, int h) {
        // A window resize can change zoom, samples-per-pixel, and the
        // viewport beneath an in-flight positional drag whose grab anchor is a
        // frame coordinate computed from the old geometry, so the next motion
        // event would derive its delta across two different coordinate systems
        // and commit a spurious jump. END any in-flight pointer gesture before
        // on_resize applies, so the resize always lands on a gesture-free state.
        // ENDING IS COMMITTING (architect 2026-07-29 — pointer gestures have no
        // cancel; the rule is at on_key's drag-modal statement): each
        // gesture runs its own release body, so a resize mid-drag keeps what the
        // last motion event proposed — computed against the OLD geometry, which was
        // valid when it was proposed; it is the NEXT motion that could not be
        // trusted. finalize_active_drags is a no-op when nothing is live, so the
        // plain no-gesture resize path is unaffected.
        input_handler.finalize_active_drags();
        paint_handler.on_resize(w, h);
        // THE SEAT at the finalize's end (GuiInputHandler::
        // settle_selection_on_playhead): a drag it commits is an act's end.
        input_handler.settle_selection_on_playhead();
    });


    // payload_eligibility is a free function in app_state.{h,cpp} (its
    // boolean face payload_eligible_marker beside it). The two acts reach it
    // directly with the (app, audio, idx) signature — Ctrl+Shift+J, which
    // copies the focused marker's resolved value (2026-10-14), and Ctrl+J,
    // which jumps to the marker that value came from (both in
    // input_key_dispatch.cpp); Jump to Defining Marker's published face and
    // hover name, the key carrying both (ui_snapshot.cpp's write_keys), are
    // the other readers. Its terms are documented above its declaration in app_state.h.

    // The drag and selection-shift operations are methods on the
    // GuiWarpMarkersOps struct (warpmarkers_ops.{cpp,h}).

    // The batch render runner (start_render_batch and the ActiveBatch
    // lifecycle) is a set of private helper methods on GuiInputHandler
    // (input_handler.h), driven by the iteration and BPM sweeps.

    // THE MATERIAL CHROME'S COMMANDS (architect 2026-11-29; ui_command.h
    // owns the vocabulary, GuiInputHandler::on_ui_command the doors): each
    // command the activity bridge takes off the ordered queue, in its place
    // among the touches. Dropped under the open's hold, as a key is (the
    // chrome may still show the project that is going), and CLEARED AT THE
    // SESSION'S TAIL beside the car's hook, so no hook outlives the set it
    // captures. NOTHING DRAINS THE QUEUE BETWEEN TWO SESSIONS, so a command
    // sent meanwhile waits there and reaches the next set's hook under its
    // open's hold, which drops it. The
    // project's notices epoch is minted here, once per set
    // (ui_snapshot_begin_project).
    ui_snapshot_begin_project();
    // EACH COMMAND IS ONE ACT FOR THE CAMERA (canvas_scroll.h's THE CAMERA
    // IN FLIGHT): its decisions read the landing of a move in flight, and a
    // move it makes over the same picture runs on the spring.
    // AND EACH ENDS AT THE SEAT (architect 2026-12-17; GuiInputHandler::
    // settle_selection_on_playhead, the rule and its every call): inside the
    // bracket, after the act and before its end, so a flag motion the
    // select asks rides the act's ladder.
    // SAVE THE END OF A HELD KEY'S RUN (KeyRunEnd), WHICH IS NO ACT: it
    // judges no key, moves nothing and changes no selection, only telling
    // the target render the run has ended (GuiTargetRender's THE HELD KEY'S
    // RUN), and it arrives up to one repeat period after the run's last
    // step, inside that step's flight and blend, so it takes no bracket and
    // no seat (the open's hold still drops it first).
    gui.set_on_ui_command([&](const GuiUiCommand& cmd) {
        if (open_unseen()) return;
        if (cmd.kind == GuiUiCommand::Kind::KeyRunEnd) {
            input_handler.on_ui_command(cmd);
            return;
        }
        const GuiCameraAct act = input_handler.begin_camera_act();
        input_handler.on_ui_command(cmd);
        input_handler.settle_selection_on_playhead();
        input_handler.end_camera_act(act);
    });

    // THE CAR'S BUTTONS: each command the platform drained is ACTED ON
    // DIRECTLY — the car is its own interface and nothing here is a key, no
    // chord is synthesized (the contract at
    // GuiRenderPlayer::on_media_command and at car_transport.h).
    //
    // THE FORK ON THE PLAYER'S MODE BIT IS THE ONE PARTITION OF THE HEAD UNIT
    // BETWEEN ITS TWO OWNERS (architect 2026-09-17): with the render player
    // standing every command is the PLAYER'S — its folder, its item, its
    // Repeat One, its skips seeking a sounding item or walking the folder at
    // rest (architect 2026-11-25) — and with it closed every command is the
    // PROJECT TRANSPORT'S, the car's play looping the trim and its skips seeking a
    // live play or undoing and redoing at rest
    // (GuiCarTransport::on_media_command). The player's own
    // `!rp.active` belt stays inside its body: this fork is the partition,
    // that guard is the player's own statement about the state it needs.
    //
    // Installed per project like every other handler, and — unlike them,
    // the Material chrome's command hook aside —
    // CLEARED at the session tail, so it outlives nothing it captures (this
    // session's two owners); a button pressed between two projects waits in
    // the platform's queue, which nothing drains in that gap, and meets the
    // next set's open's hold, which drops it.
    // N2, THE STOP THAT PLAYS (architect 2026-11-17: "add the two lines - i
    // assume these will run only when the button face shows stop and the
    // button actually does a play?"): a diagnostic for N2, to be removed once
    // N2 is understood. ONE stderr line when a media command STARTS A PLAY —
    // on the project road a launch the one launch body ran
    // (GuiPlaybackLifecycle::n2_launch_count moved), on the render player's
    // its transport going Live from not Live — and nothing otherwise, so his
    // glass use never prints it. Its one caller is the hook below (every
    // command): the car cluster's tick launches nothing.
    using N2PlayerTransport = AppState::RenderPlayer::Transport;
    auto n2_media_play_line = [&](const char* kind, bool player_road,
                                  uint64_t launches_before,
                                  bool player_live_before) {
        const bool played =
            player_road
                ? app.render_player.active &&
                      app.render_player.transport ==
                          N2PlayerTransport::Live &&
                      !player_live_before
                : playback_lifecycle.n2_launch_count != launches_before;
        if (!played) return;
        const int64_t now = monotonic_ms();
        std::fprintf(stderr,
            "N2 media-play: t=%lld ms; kind=%s; road=%s; start=%lld "
            "playhead=%lld trim_begin=%lld item=%d; gui_presses=%llu "
            "last_space=%lld ms ago; view=%c%c tab=%c\n",
            static_cast<long long>(now), kind,
            player_road ? "render player" : "main window",
            static_cast<long long>(player_road ? playback.cursor()
                                               : app.playhead_scanner_sample),
            static_cast<long long>(app.playhead_cursor_sample),
            static_cast<long long>(viewport.trim_range().first),
            player_road ? app.render_player.item_index : -1,
            static_cast<unsigned long long>(app.gui_transport_press_count),
            static_cast<long long>(app.n2_last_space_ms < 0
                                       ? -1
                                       : now - app.n2_last_space_ms),
            app.active_audio_view, app.active_markers_view,
            app.active_tab_view);
    };
    gui.set_on_media_command([&](GuiMediaCommand cmd) {
        if (open_unseen()) return;   // the open's hold (the block above)
        // WITH NO PROJECT THE CAR IS REFUSED WHOLE, as under the hold
        // (architect 2026-12-09; no_project_at_rest, app_state.h): no piece
        // to play, seek or step, and no engine whose stream a console's Play
        // could bring up. Dropped here, ahead of both owners, so neither
        // meets a press without a piece (the car's roads ask no no-piece
        // gate of their own: GuiInputHandler::run_undo_redo_without_key).
        if (no_project_at_rest(app)) return;
        // N2's diagnostic (n2_media_play_line above): the state before.
        const bool n2_player_road = app.render_player.active;
        const bool n2_player_live =
            app.render_player.transport == N2PlayerTransport::Live;
        const uint64_t n2_launches = playback_lifecycle.n2_launch_count;
        // ONE ACT FOR THE CAMERA, as a command is (canvas_scroll.h's THE
        // CAMERA IN FLIGHT): the car's undo and redo land on the spring.
        const GuiCameraAct act = input_handler.begin_camera_act();
        if (app.render_player.active) {
            render_player.on_media_command(cmd);
        } else {
            car_transport.on_media_command(cmd);
        }
        // THE SEAT, inside the bracket as a command's is (the hook above).
        input_handler.settle_selection_on_playhead();
        input_handler.end_camera_act(act);
        static constexpr const char* kN2KindNames[kGuiMediaCommandKindCount] = {
            "Play", "Pause", "PlayPause", "Stop", "Next", "Previous",
            "FastForward", "Rewind", "SeekTo", "FocusLost",
            "FocusLostTransient", "FocusGained"};
        n2_media_play_line(kN2KindNames[static_cast<int>(cmd.kind)],
                           n2_player_road, n2_launches, n2_player_live);
    });

    // THE PLATFORM'S CLOSE REQUEST (stock Back's finish, platform_android.h's
    // set_on_close) takes the window's close road
    // (GuiInputHandler::on_window_close, which carries each step's reason),
    // the unsaved-work prompt with it.
    gui.set_on_close([&]() {
        // ONE ACT FOR THE CAMERA (canvas_scroll.h's THE CAMERA IN FLIGHT):
        // what the close saves is the landing.
        const GuiCameraAct act = input_handler.begin_camera_act();
        input_handler.on_window_close();
        // THE SEAT, inside the bracket as a command's is (the hook above).
        input_handler.settle_selection_on_playhead();
        input_handler.end_camera_act(act);
    });

    // THE POINTER'S THREE HOOKS EACH END AT THE SEAT (architect 2026-12-17;
    // GuiInputHandler::settle_selection_on_playhead): a press, a release and
    // a motion are each an act of their own (a flag's tap, a double tap's
    // drop, a drag's commit), with no camera bracket around them here: the
    // two that fly a camera open their own inside their bodies (the value
    // drag's lift and the double-tap drop, canvas_scroll.h's THE PEN'S TWO
    // ENDS THAT ARE ACTS), which closes ahead of this seat.
    gui.set_on_button_press([&](const GuiPointerPlace& at,
                                GuiInputState mods, int64_t event_ms) {
        if (open_unseen()) return;   // the open's hold (the block above)
        input_handler.on_button_press(at, mods, event_ms);
        input_handler.settle_selection_on_playhead();
    });

    gui.set_on_button_release([&](const GuiPointerPlace& at,
                                  GuiInputState mods, int64_t event_ms) {
        input_handler.on_button_release(at, mods, event_ms);
        input_handler.settle_selection_on_playhead();
    });

    // Pointer-leave drop. THIS BODY IS THE AUTHORITATIVE EFFECT LIST for the
    // hook — THE HOVERS' LEAVE (AppState::
    // FaceFades: the marker the pen hovered FADES OUT from this edge; the
    // waveform's hover line goes at once). The platform-side sites name
    // their OWN concern and point here rather than each keeping a list that
    // can drift (the setter contract and the member
    // comment in input_core.h).
    // THE FIRES ARE THE PEN'S HOVER ENDING and a touch pointer
    // translation's end — the contact's own lift and the hard end alike,
    // and ONLY on its no-focus arm: with the
    // pen hovering, the platform delivers a restore MOTION at the pen's own
    // position instead and this body never runs — the ordinary motion path
    // re-derives hover from truth (the fork's one statement is at
    // deliver_touch_translation_end, input_core.cpp). Clearing the pointer's
    // state where a finger last was is precisely what the
    // no-hover-under-touch consequence asks for. The fire sites are the
    // touch edge inventory's, input_core.h (THE POINTER LEAVE'S THREE FIRES).
    // WHAT MAKES EVERY CLEAR HERE SAFE is that each drops a hover's state,
    // so a later motion or release lands unowned or as a harmless no-op. No
    // effect here tells the fires apart, so the hook is handed no reason.
    gui.set_pointer_left_hook([&] {
        app.pointer_in_window = false;
        // THE HOVERS (AppState::FaceFades): a pointer that has left — or a
        // finger that has lifted, or a pen whose hover has ended — is on no
        // marker, so the walk answers none (its gate reads the in-window bit
        // dropped above) and THE HOVERED MARKER TAKES THE EXIT, every fire
        // alike: an instant drop to the resting share of the weight it stood
        // at, then 80 ms to nothing (AppState::FaceFades' curve,
        // Record::retarget). THE WAVEFORM'S HOVER LINE, no face and no hold
        // (AppState::HoverLine), goes at this walk, its last painted cells
        // damaged: a tap's line leaves at the tap.
        input_handler.walk_hover_face();
    });

    // WINDOW-ACTIVATION EDGE -> RELEASE'S RETURN (architect 2026-11-26). THE
    // ACTIVATION IS THE ACTIVITY'S RESUMED STATE (architect 2026-11-29;
    // GuiPlatform::set_activation_changed_hook owns the rule): the edge is
    // the app leaving for another screen and coming back, so its direction
    // goes to the return's watch
    // (GuiPlaybackLifecycle::note_window_activation), which ends a release
    // at the gain after a loss seen under the lit lamp. The hook fires only
    // when the window's activation actually flips (the platform owns the
    // edge test).
    gui.set_activation_changed_hook([&] {
        playback_lifecycle.note_window_activation(gui.window_activated());
        input_handler.settle_device_release_lamp();
    });

    gui.set_on_motion([&](const GuiPointerPlace& at, GuiInputState mods) {
        input_handler.on_motion(at, mods);
        input_handler.settle_selection_on_playhead();
    });

    // -- File loading --------------------------------------------------------
    //
    // load_file (file_loader.{h,cpp}) is the sole loader, invoked once from
    // the startup tick below, and not at all in a session with no project
    // (the tick's no-project arm). The GUI has no in-session file open or
    // drag-and-drop INTO A STANDING SET: the source is fixed for this
    // session's whole life, and Open Project reopens by ending this session
    // and starting the next around the chosen source (gui_main's loop), so
    // there is nothing to wire here.

    // Tick: runs on a pass of the event loop only when the timer's bit
    // stands (GuiPlatform::pump's `if (timer_fired_) ... on_tick_()`, once
    // per timer period, tick_length_ms); a pass woken by input, a worker's
    // completion or a vsync callback alone runs no tick. During playback,
    // re-declares the scanner's line where the pre-paint hook last placed it
    // (the heartbeat below), so the paint clock keeps running. Also
    // detects natural end-of-playback via the session word's playing bit.
    gui.set_on_tick([&]() {
        // THE NOTIFICATION CARDS' CLOCK, THE TICK'S FIRST TENANT — the one
        // thing this body does on EVERY tick, ahead of all five of its early
        // returns (the startup load's, the render player's and the score
        // viewer's forks, the loading/blank guard and the playing-only
        // guard). A card is a
        // message about something that has ALREADY happened, so nothing
        // below can be a precondition for retiring one, while every return
        // below is a mode a card can stand over: the render player's own "No
        // audio device" card would otherwise stand for the whole player
        // session, and a card pushed while the window is blank would never
        // leave at all. So it sits as early as a deadline sampler can sit,
        // on the timerfd expiry itself.
        //
        // This is the run loop's own deadline tick, the same expiry the A/B
        // audition's rests below ride; the cards are the tick's other
        // software deadline and, like the rests, schedule nothing
        // (kNotificationMs, gui_input.h; the model at notifications.h). One
        // size test when no card stands.
        notifications.fire_if_due();

        // THE STRUCK CARD, ON EVERY TICK ONCE A PIECE IS LOADED (architect
        // 2026-11-30; notifications.h's THE STRUCK CARD, its
        // one derivation GuiNotifications::sync_struck_card): a timed card
        // raised where the struck count moves to a non-zero count, the count
        // derived here from the warp store as it stands rather than at each
        // of the acts that move it — a drop, a drag, a nudge, a paste, an
        // undo or redo, a load in place, a revert and the project's open
        // through the store's generation: the key, which a tick that finds
        // unmoved answers with three compares, no format and no map walk.
        // Before the load (the open's held frame) and in a session with no
        // project there is no piece and no strike to ask about.
        if (audio.total_frames() > 0 && !app.loading)
            notifications.sync_struck_card(audio);
        // THE GITHUB CARD ON EVERY TICK (architect 2026-11-27 / 30;
        // notifications.h's THE GITHUB CARD, GuiNotifications::
        // sync_github_card): a card not yet acknowledged follows the
        // project's GitHub status, re-worded or cleared by itself, never
        // raised here (its two raises are the check's answer and the history
        // view's entry); one id compare when no card stands.
        notifications.sync_github_card();

        // THE STICKY LAMPS, ON EVERY TICK for the same reason (2026-11-24):
        // RELEASE's settle first (architect 2026-11-26;
        // GuiInputHandler::settle_device_release_lamp, the lamp's mirror of
        // the device's fact, one compare at rest), then the one writer of
        // their device key (refresh_lit_lamps), four compares on a still
        // tick.
        input_handler.settle_device_release_lamp();
        refresh_lit_lamps(app, settings_editor, playback);
        // THE SOUNDING TRIM the same way (architect 2026-12-29;
        // refresh_playback_trim): the settings page's held handle's value,
        // else the config's for the stream's output, handed to the engine;
        // one compare at rest. The page's slider row is brought up to that
        // output first (GuiInputHandler::follow_trim_output), so a handle
        // whose output went away is let go before its value is read.
        input_handler.follow_trim_output();
        refresh_playback_trim(app, playback);
        // THE WAVEFORM'S FLING AND STRETCH the same way (architect
        // 2026-11-29; GuiInputHandler::tick_canvas_scroll, canvas_scroll.h):
        // on every tick, ahead of the returns below, because a page that
        // comes to stand over the lanes ends them; while either lives it
        // declares the damage that invites each frame. One bool at rest.
        input_handler.tick_canvas_scroll();
        // THE MAGNIFICATION'S SPRING the same way (architect 2026-12-02;
        // GuiInputHandler::tick_magnify_spring, AppState::magnify_spring):
        // while it runs, the damage that invites each frame. One compare at
        // rest.
        input_handler.tick_magnify_spring();
        // THE MAP'S BLEND the same way (architect 2026-12-07;
        // GuiInputHandler::tick_map_blend, canvas_scroll.h's THE MAP'S
        // BLEND): while it lives, the damage that invites each frame. One
        // bool at rest.
        input_handler.tick_map_blend();
        // THE TRIM'S SCRIM'S SPRINGS the same way (architect 2026-12-03;
        // GuiInputHandler::tick_trim_scrim, AppState::trim_scrim): while
        // either runs, the damage that invites each frame. Two bools at rest.
        input_handler.tick_trim_scrim();
        // A MOVE'S DAMAGE (GuiInputHandler::tick_flag_move, render.h's
        // FlagWidthMotions, A MOVE): while a nudged flag slides, the
        // waveform's area, its line with it.
        input_handler.tick_flag_move();
        // A KEY'S CAMERA IN FLIGHT the same way (architect 2026-12-03;
        // GuiInputHandler::tick_camera_flight, canvas_scroll.h's THE CAMERA
        // IN FLIGHT): a page over the lanes lands it, and while it flies the
        // damage that invites each frame. One bool at rest.
        input_handler.tick_camera_flight();
        // THE SLIDE the same way (architect 2026-12-03;
        // GuiInputHandler::tick_canvas_slide, canvas_scroll.h's THE SLIDE):
        // the landings the tick sees, and while it flies the damage that
        // invites each frame. One bool at rest.
        input_handler.tick_canvas_slide();
        // THE FADE the same way (architect 2026-12-06;
        // GuiInputHandler::tick_canvas_fade, canvas_scroll.h's THE FADE): the
        // landings the tick sees, and while it lives the damage that invites
        // each frame. One bool at rest.
        input_handler.tick_canvas_fade();

        // THE DISPLAY KEEP-ALIVE (architect 2026-11-13 / 2026-12-01; the
        // facts and the ruling — a brief window after a fast Stop, and the
        // pointer at the canvas — at kDisplayKeepAliveFastStopMs,
        // playback_lifecycle.h): ONLY INSIDE THE WINDOW the one stop body
        // opened (GuiPlaybackLifecycle::display_keep_alive_wanted) OR WHILE
        // THE POINTER IS AT THE CANVAS — a contact on it
        // (GuiPlatform::touch_contact_active) or the pen in range over it
        // (AppState::pointer_in_window, the hover gate's own bit) — is the
        // platform asked whether a frame is due
        // (GuiPlatform::display_keep_alive_due: focused, no hold, no damage
        // waiting, display_keep_alive_ms() since the last present), and a yes
        // damages THE KEEPERS' ONE CELL (Viewport::invalidate_keep_alive_cell,
        // the audition rest's own road below, "A REST KEEPS THE PAINT CLOCK
        // RUNNING", its reasoning): a cell whose repaint changes no pixel —
        // one per display_keep_alive_ms(). Its frame is the standing picture
        // drawn again, so under a contact it moves no gesture: a gesture's
        // own change declares its own damage, and damage waiting answers no.
        // Past the window, with the pointer away, nothing is asked and nothing
        // presents at rest. HERE, AT THE HEAD, ahead of every early return,
        // so every mode reaches it — the render player, the score viewer, the
        // blank surface, a modal, an overlay (the open's hold answers no: it
        // withholds every paint). The cell is on the surface, so the present
        // follows from the damage alone, whatever the forks below paint.
        const bool pointer_at_canvas =
            gui.touch_contact_active() || app.pointer_in_window;
        if ((playback_lifecycle.display_keep_alive_wanted(monotonic_ms()) ||
             pointer_at_canvas) &&
            gui.display_keep_alive_due())
            viewport.invalidate_keep_alive_cell();

        // (THE PLAYHEAD'S LINE OWES THE TICK NOTHING: one static tone,
        // 2026-11-04, render_playhead's paragraph, render.h.)

        // Startup file load, deferred out of pre-run() to the first tick on an
        // adopted window (has_initial_configure: the first on_resize lands
        // once run() is pumping, the platform's owed fire) — under the open's presentation hold, which
        // keeps the glass on its one frame through the load and until the
        // finished picture (the release block below; platform.h's head).
        if (!initial_load_done && gui.has_initial_configure()) {
            initial_load_done = true;
            // THE HOLD'S ONE FRAME (architect 2026-10-27, "the hold shows the
            // empty waveform"; the mechanism at platform.h's head): painted
            // and presented NOW, before the load blocks the loop, by this
            // set — a fresh AppState with no audio — so it carries no state
            // of either project: every painter answers its no-piece road
            // (no_audio_to_dispatch_on, app_state.h, or the canvas's own
            // `plate_branch`, on_redraw). WHAT IT CARRIES, read off on_redraw:
            //   * THE CANVAS: its ground (render_canvas — the GL canvas's
            //     list, build_canvas_list's arm without audio).
            //   * THE LANE — the ruler's strip and the flags' — IN ITS OWN
            //     GROUND, EMPTY (architect 2026-11-21, carried to the one
            //     lane 2026-12-03): paint_ruler_row runs its ground step
            //     alone (on_redraw's !plate_branch arm) — the lane's ground —
            //     with no digit, dot, head or cue
            //     (the flag blit is the plate branch's), and nothing published
            //     to grab.
            // THE MATERIAL CHROME TAKES THE SAME EMPTY STATE FIRST
            // (architect 2026-11-30; ui_snapshot.h): this set's snapshot,
            // published once before the load blocks the loop, so the old
            // project's chooser, question, name and keys leave the screen at
            // the switch, as a stock chooser closes at the pick — the bare
            // bar, no overlay, no question, no editor. The load blocks the
            // loop thread alone; the UI thread applies the burst meanwhile.
            ui_snapshot_publish(gui, app, audio, playback, target_render,
                                history_prefetch, input_handler);
            gui.present_held_frame();
            // A SESSION WITH NO PROJECT STANDS HERE (architect 2026-12-09;
            // run_project's head): the one frame just presented is its whole
            // picture, the blank page, and nothing is loaded. THE HOLD IS
            // RELEASED BY THE BLANK SESSION'S OWN ROAD, the release block
            // below, from the next tick on (platform.h's head, the second
            // releasing road); the loop's own failure between the sessions
            // is said now, as the load's branch says it, and so is the
            // launch's own notice (`carried_notice`).
            if (!project) {
                blank_stands = true;
                if (!carried_notice.empty()) {
                    notifications.notify(AppState::NotificationClass::Normal,
                                         carried_notice);
                }
                if (!carried_failure.empty()) {
                    notifications.notify(AppState::NotificationClass::Critical,
                                         carried_failure);
                }
                return;
            }
            // THE WHOLE RESOLVED PROJECT, not just its source path: the load
            // takes the project's NAME from here rather than deriving one from
            // the source's parent folder (the rule is at
            // GuiFileLoader::load_file).
            if (!file_loader.load_file(*project, held_display_width_px)) {
                // A project is opened by rebuilding this whole object set
                // around it and there is no in-session replacement surface,
                // so every load refusal is terminal. It is also the
                // ADVERSARIAL class by construction: the Open project picker
                // ran the load's own failure arms before anything was torn down
                // (source_load_dry_run, file_loader.h), and startup resolved
                // the folder the same way, so a refusal here means the disk
                // changed between that check and this load. Deeper
                // decode/sidecar failures already request exit at the owning
                // site; request_exit() is idempotent for those paths.
                // AND THE STATUS IS 1: the fatal-load bit above is this
                // session's one owner of a non-zero exit, and every one of
                // those deeper arms returns false into this `if`, so the
                // whole class is marked here.
                fatal_load = true;
                gui.request_exit();
                return;
            }
            open_loaded = true;
            // THE SETTINGS FILE'S BASELINE (AppState::saved_settings_text):
            // the bytes a save would write as the load leaves them, so SAVE
            // stands grey through the hold; TAKEN AGAIN WHERE THE HOLD
            // RELEASES (the release block below), after the ticks that
            // settle the open (the live-domain clamps), so an open with no
            // act leaves SAVE grey. THE MARKERS' BASELINE beside it (Save's
            // dot, save_badge_shown): the stores as the load left them.
            app.saved_settings_text = live_settings_text(app);
            take_saved_markers_baseline(app);
            // THE REMEMBERED PROJECT (2026-08-27): every successful open —
            // startup's included — writes its name into the device config's
            // last_project, the program's own writer of that file (the
            // inventory is at write_device_config, device_config.h). Gated
            // on a real change like the others, so a relaunch of the same
            // project rewrites nothing. A failed write is advisory and SAID
            // (2026-09-02): a background act the user was not watching
            // finishing badly is a card by notifications.h's own division, the
            // writer composing both clauses at its failure point and this
            // site printing the one and raising the other.
            if (device_config.last_project != project->name) {
                device_config.last_project = project->name;
                if (auto failure = write_device_config(device_config)) {
                    std::fprintf(stderr, "warptempo_gui: %s\n",
                                 failure->diagnostic.c_str());
                    notifications.notify(
                        AppState::NotificationClass::Normal,
                        failure->display);
                }
            }
            // THE LOOP'S OWN FAILURE BETWEEN THE SESSIONS (run_project's
            // `carried_failure`): the session that asked for the act is gone,
            // so this one says it, at its open, to be acknowledged. THE
            // LAUNCH'S OWN NOTICE (run_project's `carried_notice`) is said
            // at the same open, timed: no window stood when gui_main found
            // it. KNOWN AND LEFT: THE SNACKBAR SHOWS THE NEWEST TIMED CARD
            // ALONE (NoticeSurface.showTimed, which marks every published
            // card seen), so where the first tick after this load raises a
            // newer timed card before the first publish (the struck warp
            // markers', sync_struck_card above), that one shows and this
            // notice is never seen on screen; its stderr line stands.
            if (!carried_notice.empty()) {
                notifications.notify(AppState::NotificationClass::Normal,
                                     carried_notice);
            }
            if (!carried_failure.empty()) {
                notifications.notify(AppState::NotificationClass::Critical,
                                     carried_failure);
            }
            // THE PREFETCH'S STARTUP KICK (2026-08-07), here because this is
            // where the source settles: app.source_audio_path is final by now
            // (the sidecars applied above) and app.projects_repo is the
            // device config's, and the scan needs exactly those two. It costs
            // the GUI thread one queue push — everything else happens on the
            // worker while the user is still looking at the first frame.
            input_handler.kick_history_prefetch();
            // THE PLAY RENDERS KEY'S REMEMBERED ANSWERS, the project's open
            // being one of their refreshes (architect 2026-12-07; the
            // enumeration at AppState::RenderPlayer::renders_to_play): the
            // source path is final here, and every road into a project
            // passes this one load.
            render_player.refresh_remembered_renders();
            // THE SEAT PAST THE LOAD (architect 2026-12-17; GuiInputHandler::
            // settle_selection_on_playhead): the terms were unseen until now,
            // so this is a change, and the load leaving nothing selected,
            // it selects the marker the restored cursor stands exactly on —
            // the load's one select (file_loader.cpp selects nothing
            // itself). Published with the load's own state by the next tick.
            input_handler.settle_selection_on_playhead();
            // THE GITHUB CHECK AT PROJECT OPEN (architect 2026-09-27): a fetch
            // and a compare on the checkpoint worker, so the first `h` of the
            // session already knows how this device stands against GitHub.
            // A quit or a project switch never waits on it (the worker
            // abandons a check in flight, history_commit_worker.h).
            input_handler.dispatch_github_check();
            // The plate's job is dispatched on the next tick (its
            // dirty-detect below), and the open's release follows its
            // completion.
            return;
        }

        // Dirty-detect for the waveform cache. Compares the
        // current desired fingerprint against pending_fp_* and either
        // dispatches to the worker, sets the supersede slot, or no-ops.
        // Runs first so the worker is kicked off before any of the
        // tick-time paint invalidations below.
        paint_handler.maybe_enqueue_waveform_render();

        // Backstop: if the live-domain total changed under the current view
        // the current zoom level and viewport may sit outside the new bounds.
        // Re-clamp both; when either actually moved, the displayed geometry
        // changed discretely, so rebuild synchronously (the class of the edit
        // tails' own kick, warpmarkers_ops.cpp's head). Synchronous edit
        // tails (a tempo edit, the warp store's other target-view edits, the
        // drop among them, a restore of the scale) pre-clamp through
        // kick_waveform_sync and render final geometry in one shot, so this
        // backstop finds their geometry already clamped (no movement, no second
        // render). live_total_frames is live-warp-map-derived, and every path
        // that can change that map is now synchronous (edits, THE TEMPO DRAG's
        // motions among them: each that moves the cent kicks through that
        // same chokepoint in its own event, TempoDragOps::apply_motion, so
        // this tick finds the total moved and the geometry already clamped)
        // or self-clamping
        // (load / load-in-place), THE VALUE DRAG's tempo arm in target view
        // with them since 2026-12-25 (it kicks at each write as the tempo
        // drag does, ValueDragOps::apply_motion: its picture follows the
        // pen) — so no NAMED asynchronous case remains —
        // preview
        // completion repaints the plate but never touches the live map. This
        // stays cheap belt-and-braces insurance (a silent-wrong-geometry guard)
        // for any future path that moves the total without clamping.
        //
        // THE GATE IS THE DISPLAYED-BASIS FREEZE'S LIVE-TOTAL TWIN FOR THE
        // VALUE DRAG THAT STANDS UNDER IT (value_drag_freezes, app_state.h,
        // the one term of both; 2026-09-10): a drag whose picture stands
        // through the gesture — every arm in source view, the two bound
        // arms — is never clamped into, since a synchronous clamp+rebuild
        // mid-drag would move the picture under a hand whose gesture's rule
        // is "a step repaints the cues it changed and nothing else"
        // (value_drag.cpp). NEITHER OF THOSE ARMS MOVES THE LIVE TOTAL
        // TODAY (source view's domain is the identity's, and a bound writes
        // no map), so the gate defers nothing in fact and stands as the
        // freeze's statement on this side; the commit clears app.value_drag
        // and the first tick after the release reads the total as ever.
        // UNDER A CAMERA IN FLIGHT THAT CARRIES THE MAP'S BLEND the camera in
        // the fields is the camera shown, a camera of the shown map's domain
        // (canvas_scroll.h's THE CAMERA RIDES THE BLEND), and the clamp below
        // measures it against that domain's total (camera_total_frames): the
        // act that changed the live total clamped its landing itself, so the
        // tick after it finds the total moved and moves no camera.
        if (!value_drag_freezes(app)) {
            const int64_t lt = live_total_frames(app, audio);
            if (app.last_tick_live_total != lt) {
                app.last_tick_live_total = lt;
                // The level ceiling and the viewport clamp both live in
                // clamp_viewport_start now; the tick keeps only its TRIGGER role
                // (a live-total change must repair geometry without user input)
                // and detects movement for the discrete-rebuild side effects.
                // A re-validation writing no start, so it keeps the camera's
                // lattice (ViewportLattice::Keep, architect 2026-10-31; the
                // rule at AppState::viewport_lattice_origin) — the origin moves
                // only with the start or the level, which the gate compares.
                const double  old_zoom = app.zoom_level;
                const int64_t old_vp   = app.viewport_start_sample;
                clamp_viewport_start(app, audio, ViewportLattice::Keep);
                // Mirror kick_waveform_sync's repair: a total
                // change can strand the resting playhead or a live region
                // outside the new domain even when the geometry itself did not
                // move, so repair unconditionally within the total-changed
                // block, not behind the geometry-moved gate. Idempotent, so the
                // second call inside kick_waveform_sync below (moved case) is a
                // no-op.
                viewport.clamp_display_state_to_live_domain();
                if (app.zoom_level != old_zoom ||
                    app.viewport_start_sample != old_vp) {
                    viewport.invalidate_waveform_area();
                    viewport.kick_waveform_sync();
                }
            }
        }

        // Flag-rect cache dirty-detect. Runs AFTER the waveform's
        // dirty-detect on purpose — both layers key their displayed-
        // viewport inputs off wf_cache.fp_*, so on a viewport-change
        // tick the waveform enqueues and the flags hold the OLD
        // viewport; on a post-swap tick (eventfd handler runs before
        // on_tick) wf_cache.fp_* already carries the new viewport, so
        // flags snap together with the just-blitted waveform.
        paint_handler.maybe_rebuild_flag_cache();

        // THE OPEN'S RELEASE (architect 2026-10-27, the presentation hold —
        // platform.h's head owns the rule): once the load has returned and
        // the published plate is the live view's
        // (GuiPaintHandler::live_plate_published, whose declaration says
        // what COMPLETE checks and why), the platform presents the whole
        // window, and THE RELEASE'S FRAME IS THE FADE'S FIRST (architect
        // 2026-12-06; canvas_scroll.h's THE FADE): the open's fade is asked
        // here once a set, ahead of the release, so that frame's pre-paint
        // hook records its spring's time and shows the canvas column at
        // alpha 0, the empty page the hold's one frame showed, and the
        // finished picture fades in over it on the frames after; under
        // "Remove animations" no
        // fade starts and the release's frame is the finished picture in one
        // present. HERE, after both dirty-detects, so the plate a
        // completion published and the flag cache rebuilt against it are in
        // hand; an owed synchronous rebuild is paid first, since the hold
        // paints no frame whose pre-paint hook would pay it and the worker
        // stands down while it is owed. Asked every tick until it releases —
        // the completion is the worker's eventfd, which wakes the loop, and
        // the next tick finds it. On Android the hold reads true past the
        // release until the released frame's post (platform.h's head), so
        // this block runs on through the vsync wait; the release it repeats
        // is a no-op while one is owed.
        if (open_loaded && gui.presentation_held()) {
            paint_handler.flush_owed_waveform_rebuild();
            if (paint_handler.live_plate_published()) {
                // SAVE'S BASELINE, SETTLED (2026-11-30: Save never stands
                // lit after an open with no act): the settings file's
                // text as the settled open shows it, once, at the release —
                // every press is dropped until then, so nothing of his is in
                // it.
                if (!settings_baseline_settled) {
                    settings_baseline_settled = true;
                    app.saved_settings_text = live_settings_text(app);
                }
                // THE OPEN'S FADE, ONCE A SET (the block's head): the
                // release is asked every tick while it is owed, and the fade
                // must not restart.
                if (!open_fade_asked) {
                    open_fade_asked = true;
                    input_handler.start_canvas_fade();
                }
                gui.release_presentation();
            }
        }
        // THE BLANK SESSION'S RELEASE, THE HOLD'S SECOND ROAD OUT (architect
        // 2026-12-09; platform.h's head states it with the first): a session
        // with no project has no load and no plate to wait for, and its
        // finished picture is the page the hold's one frame showed, so the
        // release is asked from the first tick after that frame and the
        // frame it brings is the blank page again, the hold ending at its
        // post. No fade is asked: nothing comes in over the page. Asked every
        // tick until it releases, a no-op while one is owed, as above.
        if (blank_stands && gui.presentation_held())
            gui.release_presentation();
        // THE CAR SHOWS WHAT STANDS (the planner's ruling 2026-12-09, after
        // the outside review): with no project the head unit is told once
        // that nothing is loaded, past the blank page's release, where the
        // session follows a project's (the open project's delete): the
        // inactive push (GuiPlatform::withdraw_media_state), which takes the
        // deleted piece's lines off the console and lets go of the audio
        // focus. A launch into the blank page has published nothing and
        // pushes nothing; after the push the call is a no-op.
        if (blank_stands && !gui.presentation_held())
            gui.withdraw_media_state();

        // THE DROP (architect 2026-12-08; file_drop.h's head;
        // GuiInputHandler::tick_file_drop): the take-up of a file offered to
        // the app, waiting in the process's slot, and a copy's count and
        // end. PAST THE OPEN'S RELEASE ONLY, a loaded project's or the blank
        // page's: under the hold the glass shows nothing to take a file up
        // over, and a run stop's own hold (a reopen asked, the drop's
        // close among them) keeps a dying session from taking up anything.
        // Ahead of the snapshot's publish, so the editor, the question or
        // the page it raises reaches the chrome this tick, and ahead of the
        // early returns below, which the render player's fork among them
        // would keep it from (its take-up leaves that page first) and the
        // no-audio return too (a session with no project takes a file up).
        if ((open_loaded || blank_stands) && !gui.presentation_held())
            input_handler.tick_file_drop();

        // THE RUNNING RENDER'S BAR (architect 2026-12-09;
        // GuiInputHandler::tick_render_progress): the worker's percent onto
        // the progress page's model, ahead of the snapshot's publish below,
        // which sends it where the MODAL section's bytes changed. This tick is
        // the loop's periodic timer, so no wake of its own is owed.
        input_handler.tick_render_progress();

        // THE MARKER'S HOVER AND ITS FADE'S CLOCK (architect 2026-11-21;
        // AppState::FaceFades, the one owner): the walk, the settle, and
        // each fade stepped to now — a step that moves a cue's stored mix
        // damages that cue's own extent and nothing else, so a frame is
        // invited on every beat for the 80 ms a fade runs; with no fade
        // running nothing is damaged (GuiInputHandler::tick_face_fades).
        // Above the loading return below: the walk's own gate answers none
        // with no piece.
        input_handler.tick_face_fades();
        // THE TRIM FLAGS' COMPARATOR (GuiPaintHandler::damage_trim_flags;
        // render.h's THE TRIM'S TWO FLAGS): after the faces' clock, so a
        // trim flag's hover step this tick stored is declared with it.
        paint_handler.damage_trim_flags();

        // THE MATERIAL CHROME'S SNAPSHOT (architect 2026-11-29;
        // ui_snapshot.h owns the sections and their bytes): the roster's
        // keys off the live predicates (every one greyed while the open's
        // hold stands, write_keys), the bar, the standing overlay,
        // question, progress page and editor, the cards, the scrub and the
        // timestamp, each section published only when its bytes changed.
        // ON EVERY TICK PAST THE OPEN'S LOAD, above the loading return
        // below, so a load's edges and every state edge reach the chrome
        // with no paint of the canvas between: a key's face is what the tick
        // after its state's change says.
        // THE KEYS' FACES ARE DECISIONS: they read the landing of a key's
        // camera in flight (canvas_scroll.h's THE CAMERA IN FLIGHT, 1 (b)),
        // seated for the publish and put back after.
        // THE SEAT AHEAD OF IT (architect 2026-12-17; GuiInputHandler::
        // settle_selection_on_playhead): whatever this tick's own work or a
        // completion since the last one changed (the drop's take-up; the
        // live-total clamp above moves the playhead alone, no term) is
        // settled before the KEYS section the taps are admitted on is
        // written; after an act's own call, a compare. (The blank snapshot
        // before a project's load, published with no piece loaded, needs no
        // seat: the seat is a no-op while no audio is loaded.)
        input_handler.settle_selection_on_playhead();
        {
            const GuiCameraAct seat = input_handler.land_camera_for_reading();
            ui_snapshot_publish(gui, app, audio, playback, target_render,
                                history_prefetch, input_handler);
            input_handler.restore_camera_after_reading(seat);
        }

        if (app.loading || audio.total_frames() <= 0) return;

        // THE CAR TRANSPORT'S PUBLISHER (2026-09-17), and it runs EVERY TICK
        // whether or not the player stands — which is why it sits above the
        // fork below and not beside the transport work at the foot of this
        // body. Its contract is at GuiCarTransport::tick: with the player
        // active it remembers the hand-over and returns (the player owns the
        // head unit's wire then, publishing at its own edges), and with the
        // player closed it derives the console's three lines from the tab,
        // the views and the trim and pushes only what changed — the roster's
        // own per-tick comparator pattern, for the reason stated there.
        car_transport.tick();

        // THE RENDER PLAYER'S TICK (2026-08-28), forked at the head: while
        // the mode stands the engine plays the player's item, not the
        // project's audio — the scanner never runs, the audition sequence
        // is cleared at the open and cannot arm — so the player's own tick
        // takes the natural end (through the one stop body, the fence
        // first; its position reaches the chrome through the SCRUB
        // section, ui_snapshot.cpp, and owes the canvas no damage), and
        // nothing below this line applies — the CARDS' CLOCK excepted, and it
        // is not below: it is polled at the head of this body, above this fork
        // and every other early return, because a card must age and expire
        // while the player stands (the player's own refusals are cards).
        if (app.render_player.active) {
            render_player.tick();
            return;
        }
        // THE SCORE VIEWER'S TICK (2026-10-26), the player's fork
        // (GuiScoreViewer::tick): while the viewer stands the engine plays
        // the score's soundtrack or nothing — the project's audio stopped at
        // its open, the scanner never running — so its tick takes the
        // natural end and the page follow (its position reaching the chrome
        // through the SCRUB section), and nothing below this line applies.
        if (score_viewer_stands(app)) {
            score_viewer.tick();
            return;
        }

        // THE A/B AUDITION'S REST DEADLINE AND ITS DEVICE WATCH, sampled here
        // and ABOVE the playing-only guard below — a rest has nothing playing
        // and no scanner by definition, so a call under that guard would never
        // run during one, and the same call also ends the act (2026-09-04)
        // where the device has gone away, which must be asked in a PLAY as
        // well (the arm is at GuiAbAudition::fire_if_due; it takes the one
        // stop body, and the natural-end branch below is then unreachable this
        // tick because that body lowers the scanner flag).
        // This is the run loop's own deadline tick, the same timerfd expiry
        // the notification cards' clock at this body's head rides; the act
        // adds no timer of its own. One enum compare when no rest stands. It
        // sits ahead of ma_playing so a play launched here takes this tick's
        // scanner heartbeat rather than waiting for the next.
        ab_audition.fire_if_due();

        // A REST KEEPS THE PAINT CLOCK RUNNING (2026-10-18; the ruling that
        // it stands at kDisplayKeepAliveFastStopMs, playback_lifecycle.h,
        // architect 2026-11-16): while a rest of the act stands, every tick
        // damages THE KEEPERS' ONE CELL, so a frame is presented through the
        // rest at every due vsync — that cell alone repainted (the GPU draws
        // every frame whole, GuiPlatform::present), one a beat (g_frame_beat,
        // platform_android.cpp: the device's refreshes of the working
        // panel, three, the safe beat).
        // THE DISPLAY HAS AN IDLE
        // TIMER: the tablet's SurfaceFlinger drops the panel from its pinned
        // rate (90 Hz) to 30 Hz once no layer has presented
        // for 250 ms (this tablet's idle timer, as measured and as its build
        // states its default; the number's one reader
        // read_display_keep_alive_ms, platform_android.cpp), and the first
        // frame presented after that brings the pinned rate back only a
        // frame or two later — the app's explicit frame-rate vote does not
        // outrank the idle timer (observed 2026-10-18).
        // Inside the act a rest is the one silent gap, and the one the app can
        // keep awake itself: nothing is damaged during it (the scanner is
        // down), so nothing would be painted. The pair rest is under the
        // timer and the switch rest is not, and the press's touch-control
        // window holds 90 Hz through the first two beats, so without it the
        // third beat — the home tab's first play — would start under a 30 Hz
        // panel: its first frames 33 ms apart, the scanner stepping three
        // times coarser until 90 Hz returns (the architect saw the scanner
        // skip ahead and then play smoothly). THE KEEPERS' ONE CELL
        // (Viewport::invalidate_keep_alive_cell) is the OFFSCREEN FALLBACK's
        // rect below — one cell of the waveform area, on the surface
        // whenever an act can rest — and its repaint during a rest changes
        // no pixel. EVERY REST TAKES IT, the pair rests with the switch rest:
        // one rule rather than a threshold against one device's timer. It sits
        // AFTER fire_if_due: a rest that
        // fired this tick is waiting no longer, and the launch's own damage
        // covers that frame: the scanner's own rect (architect 2026-11-16;
        // the launch's success tail, playback_lifecycle.cpp).
        if (app.audition_sequence.phase != GuiAuditionSequence::Phase::Idle &&
            app.audition_sequence.waiting)
            viewport.invalidate_keep_alive_cell();

        // THE PLAYING BIT, ONE READ: the audio thread's own flag, which
        // drops at the natural end — the fence/bypass reasoning below is
        // stated on it. Nothing is read ahead of it and nothing is deferred
        // behind it (no hold keeps the scanner alive until the last queued
        // frame is heard: playback.h's design note, 2026-09-03), so the
        // line stops when the FILL ends — ahead of the last sound by the
        // output latency plus that fill's own valid prefix, the arithmetic
        // being stated at the natural-end branch below — the near end of the
        // lead the launch carries at the far end, and the ruling.
        const bool ma_playing = playback.is_playing();
        if (!app.playhead_scanner_active && !ma_playing) return;

        if (ma_playing) {
            // THE LOOP WRAP, CONSUMED ONCE, AHEAD OF THE HEARTBEAT
            // (2026-09-17). The car's play of the trim is the one looping
            // session in the product (the launch is
            // GuiPlaybackLifecycle::car_toggle_playback's), and its wrap is a
            // RESYNC EVENT OF THE AUDIO
            // THREAD'S rather than of the user's — the one such class
            // (playback.h's design note, its class list): the render body moved the read position back by the
            // window's length, so the free-running predictor, which has no
            // backward jump to follow, sits clamped at the mirror's end until
            // this line re-anchors it on the cycle stamp, whose cursor has
            // already wrapped. THE DAMAGE IS FULL-AREA, the rare-discrete-
            // event shape: the line does not step, it
            // JUMPS from the trim's end back to its start, so there is no
            // narrow column pair to damage and a wrap costs one full waveform
            // repaint per lap. consume_loop_wrap is a count difference and
            // THIS IS ITS ONE CONSUMER, so the note below — which bumps the
            // publisher's jump epoch, re-starting the console's clock at the
            // lap — must ride the same branch. (The console's seek over the
            // loop is a jump too, and declares its own damage and bumps the
            // same epoch at its press: GuiPlaybackLifecycle::
            // seek_live_session_by, GuiCarTransport::car_skip. It is no wrap:
            // the count does not move.)
            if (playback.consume_loop_wrap()) {
                playback.resync_predictor();
                viewport.invalidate_waveform_area();
                car_transport.note_loop_wrap();
            }
            // Heartbeat: invalidate the scanner's line at the current
            // model position so the paint cycle keeps running. The
            // pre-paint hook reads the predictor ahead of each paint, at
            // its frame's own time, and adds
            // damage for the actually-painted position. We do not read
            // the predictor or update app.playhead_scanner_sample here
            // — the pre-paint hook owns that work, keeping predictor
            // sampling on the paint clock; reading it on the tick too
            // would reintroduce the tick/paint sampling-rate mismatch
            // that stutters playhead motion at high zoom. The advance's
            // damage (the line's old and new place) is declared only by
            // the pre-paint hook (when the predictor advances past
            // app.playhead_scanner_sample), never by the tick — the tick
            // (5 ms on this tablet's panels; platform_android.cpp's
            // tick_length_ms) fires several times per painted frame (on this
            // tablet about six at the one beat of 33.3 ms, three on the
            // 90 Hz panel, the safe beat), so declaring the advance there too
            // is wasted on_redraw work.
            // PLATE basis, not live: the scanner's pixels are plate-registered
            // (paint_scanner), so its damage resolves there too — the rule and
            // the per-site shape table live at playhead_pixel_x, app_state.h.
            // NARROW is mandatory here (this fires several times per painted
            // frame while playing: on this tablet four to seven, the 5 ms
            // tick at the 22.2 or 33.3 ms beat),
            // and this lambda's scope reaches paint_handler, so the site takes
            // the narrow-on-plate shape rather than widening: THE SCANNER'S
            // OWN RECT (architect 2026-11-16, the beats;
            // scanner_invalidate_rect), the cells of the line as the last
            // paint drew it — its exact place read from the same position on
            // the same basis paint_scanner reads — over the canvas's rows.
            const GuiPaintHandler::PlateViewportBasis pb =
                paint_handler.plate_viewport_basis();
            const double x = scanner_exact_x(
                app, static_cast<int64_t>(pb.vp_start), pb.spp,
                pb.lattice_origin);
            invalidate_scanner_line(x, x);
            // OFFSCREEN FALLBACK — the paint clock has to keep running
            // even when the scanner's line contributes nothing.
            // scanner_invalidate_rect yields a zero-width rect for a
            // line with no part inside the waveform area and
            // invalidate_scanner_line emits no damage for one, so a
            // scanner that has left the viewport (a launch inside a trim
            // window the user then panned away from, follow not scrolling)
            // leaves this tick producing NO damage at all — and with the
            // pre-paint hook the sole advancer of the scanner position
            // while playing, no damage means no paint means the position
            // can never come back. So ask the rect builder rather than
            // re-derive its bounds test here (the tick damages one
            // place, so that single rect decides it), and when it yields
            // nothing, damage THE KEEPERS' ONE CELL instead
            // (Viewport::invalidate_keep_alive_cell): a cell of the waveform
            // area, on the surface, so a paint is produced and the pre-paint
            // hook advances the scanner (and, each tick, the timestamp the
            // chrome shows, ui_snapshot.cpp's TIMESTAMP section). Follow is
            // untouched: no viewport work is added here, and a following
            // viewport keeps the line onscreen so the fallback simply never
            // fires.
            if (scanner_invalidate_rect(waveform_area(app), x).w <= 0)
                viewport.invalidate_keep_alive_cell();
            return;
        }

        // Playing was true, now false — the natural end. Deactivate the
        // scanner THIS tick, through the same call Space's stop edge makes:
        // a stopped scanner is deactivated immediately and there is no
        // non-playing window in which its value fields are valid (contract at
        // app_state.h's scanner block). The scanner's last-painted pixels are
        // damaged by the call, so the line vanishes from wherever the
        // predictor last drew it — which is where the ending FILL left the
        // read cursor. The flag comes down as that buffer is built, while the
        // last frame the fill placed is heard one output latency plus that
        // fill's own valid prefix later (`n / output_rate`, 0 to one callback
        // period), and THE DISAPPEARANCE ITSELF LANDS ON THIS TICK'S PAINT, a
        // further tick-and-paint after the flag: the line goes out slightly
        // before the sound does. It is the near end of the lead the launch
        // carries at the far end — close in size, but not the same quantity,
        // the launch's extra term being its pickup phase — and the accepted
        // shape (playback.h's design note, architect 2026-09-03). No cursor is written into the
        // scanner here, since a deactivated scanner is never painted again
        // (the scanner block, app_state.h) and a value written for no reader
        // is residue. Every OTHER stop road — Space, a modal open, the S/T
        // flip, a scrub, a trim write — takes the same stop body at once.
        // A NATURAL END IS EXACTLY A SPACE STOP (architect 2026-07-29, "the
        // simplest symmetry"): ONE CALL, stop_playback_if_playing, the
        // product's one stop body. No follow-scroll page runs at the natural
        // end, as none runs at a Space stop (which never scrolls the viewport
        // back to the restored playhead).
        //
        // THE FENCE-BEFORE-FLAG-CLEAR ORDERING is the
        // whole reason this branch calls anything at all: the session word's
        // playing bit is already down here — the process callback's terminal
        // exchange lowered it (release) at the
        // natural end — but `GuiPlayback::stop()` is the QUIESCENCE FENCE, not a flag
        // write, and the helper takes it FIRST and only then clears
        // `playhead_scanner_active`. The callback that
        // published false has NOT necessarily retired: the fence waits while a
        // data callback is inside — its own mark, read after the lowering —
        // which is what proves that callback has left and orders all of its
        // buffer reads before anything the main thread mutates next (the proof
        // at GuiPlayback::stop()). `rebind_buffer` REQUIRES that fence
        // by contract (playback.h). Clearing `playhead_scanner_active` with the
        // fence still untaken would leave exactly one reachable bypass: a post-natural-end S/T switch, whose
        // `stop_playback_if_playing` early-returns once BOTH flags are false, after
        // which `ensure_ready` / `rebind_to_source` skip their own
        // `is_playing()`-gated stop and rebind UNFENCED. Taking the fence here, at
        // the stop edge, closes it at the source — the Space-symmetric design, and
        // the reason the rebind sites keep their conditional stops rather than
        // becoming unconditional. Cost: the fence blocks the tick for at most
        // one callback's own runtime, nothing when none is inside, once per
        // playback session, which is precisely what Space's stop edge pays.
        // stop() is idempotent on an already-flag-stopped session — it
        // re-stores the same false and then waits the same way.
        //
        // NO OUTER `if (app.playhead_scanner_active)` IS NEEDED: reaching this line
        // means the early return above did not fire and `ma_playing` is false, so the
        // scanner flag is true — and that is bit-for-bit the helper's own entry guard
        // (`!is_playing() && !scanner_active`), which carries it.
        //
        // THE A/B AUDITION ADVANCES HERE AND NOWHERE ELSE (architect 2026-08-26):
        // the phase is READ before the stop body (which clears it, being the
        // one stop body every interrupt path also takes) and handed to the
        // advance after. The advance does NOT launch: it switches tabs where
        // the phase asks — synchronously, inside this same tick, so the flip
        // is seen at once, through the tab switch's whole road, its preview
        // trigger() included (2026-10-18) — and then ARMS THE REST that
        // precedes the next play (kAuditionPairGapMs inside a pair,
        // kAuditionSwitchGapMs across the switch; the pacing is the
        // architect's own hand, app_state.h). The
        // rest's deadline is sampled by ab_audition.fire_if_due earlier in
        // this same tick body, which is where the launch happens. A play that
        // was not the act's hands over Idle and the advance does nothing; the
        // natural end of the act's LAST play hands over HomeSecond and the
        // advance arms nothing. A REST IS TIMED FROM ITS ARM (arm_rest's
        // monotonic_ms(), ab_audition.cpp): this branch runs on the tick
        // that sees the playing bit down — the bit drops when the play's
        // last fill ends, ahead of its last sound by the output latency plus
        // that fill's valid prefix (the arithmetic at this branch's head) —
        // and the advance arms the rest after the stop body's fence and, on
        // the switch-back leg, after the tab switch, its trigger and the
        // working zoom. Nothing waits for the last audible frame and nothing
        // compensates (playback.h's design note).
        // The stop body's
        // fence-before-flag-clear ordering above is exactly what the next
        // launch relies on too, a rebind-safe, quiesced device under the fresh
        // play(). A DEVICE THAT DIES MID-ACT NEVER REACHES THIS BRANCH
        // (architect 2026-09-04: the act does not advance a rest into a
        // launch that would card at the belt): the AAudio disconnect lowers the playing bit
        // exactly as a finished window does, and this branch still has no
        // device fork of its own — but ab_audition.fire_if_due, called above
        // the playing-only guard, asks GuiPlayback::device_unavailable while
        // the act stands and ends the WHOLE act through the one stop body on a
        // card. That stop lowers the scanner flag, so the guard returns and
        // this branch is never reached: the act ends once, with one sentence.
        // The reopen is the press's and never the tick's — the
        // audition's arm reads the latch, as the render player's tick does.
        const GuiAuditionSequence ended_audition = app.audition_sequence;
        playback_lifecycle.stop_playback_if_playing();
        ab_audition.advance_after_natural_end(ended_audition);
        // THE SEAT AT THE ADVANCE'S END (architect 2026-12-17;
        // GuiInputHandler::settle_selection_on_playhead): the switch-back
        // leg's tab switch is a change of the lane shown. This branch runs
        // past the tick's publish, so the next tick's publish carries the
        // switch and the select together.
        input_handler.settle_selection_on_playhead();
    });

    // THE FOLLOWING PLAY (2026-11-15): the state in which the
    // advance's follow scroll below runs (Viewport::follow_scanner, the
    // rule's one owner) — a PROJECT play with the scanner active (no load in
    // flight, audio present, neither the render player nor the score viewer
    // standing: their plays are their items' and return ahead of the scroll)
    // with FOLLOW lit and not suspended for this play, and no A/B audition
    // standing (its plays are framed by their own `c`). ONE PREDICATE, read
    // by the scroll's condition, where every term ahead of FOLLOW's already
    // holds (the advance's returns; a playing engine is a raised scanner
    // bit, the launch raising it and every stop lowering it with the
    // engine). The scroll's four PAUSE terms — a pointer gesture, a touch
    // contact, the waveform's fling, a key's camera in flight — are its own
    // and no part of this.
    const auto following_play = [&]() {
        return !app.loading && audio.total_frames() > 0 &&
               !app.render_player.active && !score_viewer_stands(app) &&
               app.playhead_scanner_active &&
               app.follow && !app.follow_suspended &&
               !audition_sequence_standing(app);
    };

    // THE PRE-PAINT HOOK'S ADVANCE — everything the hook writes before a frame
    // paints; the hook below runs it, then the owed check.
    const auto pre_paint_advance = [&]() {
        // NO FRAME FADES A FACE OF A SURFACE THAT LEFT (architect 2026-11-20;
        // AppState::FaceFades' WHAT DOES NOT FADE): a command or a release
        // of this pass can raise a question, open an overlay or the score
        // viewer, or change what the marker lane lays out, and that frame
        // paints before any tick, so the records of markers the lane no
        // longer lays out and the faces at rest are dropped here, the hover
        // line is settled, and
        // the hovered slot goes where no press would act on its face
        // (GuiInputHandler::settle_face_fades; a face's new look is its
        // painter's to resolve, and the fade's step stays the tick's — a
        // frame is one stored value). THE LANES' REPAINT IS NOT HERE: it
        // follows the owed plate rebuild, in the hook below.
        input_handler.settle_face_fades();

        // THE CONSOLE SEEK'S FRAME (2026-11-20;
        // GuiPlaybackLifecycle::seek_frame_owed, the bit's owner): read and
        // cleared here, ahead of every return below, so it is this frame's
        // alone whichever way the frame goes; read at the scanner gate.
        const bool seek_frame = playback_lifecycle.seek_frame_owed;
        playback_lifecycle.seek_frame_owed = false;

        // A KEY'S CAMERA IN FLIGHT AT THIS FRAME'S OWN TIME (architect
        // 2026-12-03; GuiInputHandler::step_camera_flight, canvas_scroll.h's
        // THE CAMERA IN FLIGHT): the share stepped to the vsync's time of the
        // frame this hook precedes and the camera placed, ahead of every
        // return below and of the scanner's advance and the follow scroll,
        // which read the camera it leaves — AND AHEAD OF THE FLING'S STEP, so
        // that step's edge check finishes, on this very frame, an edge whose
        // wall this frame's camera has left (canvas_scroll.h's THE WALLS),
        // and the stretch it writes for the frame carries the edges this
        // frame's overshoot past a wall or a limit has just been fed (THE
        // CAMERA IN FLIGHT, 3). A
        // flight and a fling never stand together (the flight's start ends a
        // fling, a contact's down ends both), and with no flight standing the
        // step returns at its first test, so the fling's and the stretch's
        // own frames are what they are without it. WHERE THE FLIGHT CARRIES
        // THE MAP'S BLEND (canvas_scroll.h's THE CAMERA RIDES THE BLEND) THIS
        // STEP IS THE BLEND'S TOO: its one share makes the shown map, then
        // places the camera in that map's domain.
        input_handler.step_camera_flight(gui.painting_vsync_frame_ns());
        // THE WAVEFORM'S FLING AND STRETCH AT THIS FRAME'S OWN TIME
        // (architect 2026-11-29; GuiInputHandler::step_canvas_scroll,
        // canvas_scroll.h): the fling's place and the edges' springs at the
        // same vsync's time (the scanner's rule, below), and the frame's
        // stretch for the GL canvas — ahead of every return below (a fling
        // runs with or without a play, and a still canvas still owes the
        // frame a stretch of 0) and ahead of the scanner's advance and the
        // follow scroll, which read the camera it leaves.
        input_handler.step_canvas_scroll(gui.painting_vsync_frame_ns());
        // THE SLIDE AT THIS FRAME'S OWN TIME (architect 2026-12-03;
        // GuiInputHandler::step_canvas_slide, canvas_scroll.h's THE SLIDE):
        // the share stepped to the same vsync's time and the frame's slide
        // written for the GL canvas — AFTER THE FLING'S STEP, whose stretch
        // for this frame it reads (a frame that needs the stretch pass lands
        // the slide), and ahead of every return below (a frame with no audio
        // lands it).
        input_handler.step_canvas_slide(gui.painting_vsync_frame_ns());
        // THE FADE AT THIS FRAME'S OWN TIME (architect 2026-12-06;
        // GuiInputHandler::step_canvas_fade, canvas_scroll.h's THE FADE): the
        // clock read at the same vsync's time and the frame's fade written
        // for the GL canvas — after the slide's step, and the fling's, whose
        // stretch for this frame it reads (a frame that needs the stretch
        // pass lands the fade), and ahead of every return below (a frame with
        // no audio lands it). Its first frame is the open's release's.
        input_handler.step_canvas_fade(gui.painting_vsync_frame_ns());
        // THE MAGNIFICATION'S SPRING AT THIS FRAME'S OWN TIME (architect
        // 2026-12-02; GuiInputHandler::step_magnify_spring, AppState::
        // magnify_spring): the share stepped to the same vsync's time, and
        // the plate's rebuild owed where its gain word moved — ahead of every
        // return below (the spring runs with or without a play) and of the
        // owed rebuild's flush in the hook below, which pays it together
        // with whatever camera the fling, the scanner and FOLLOW leave.
        input_handler.step_magnify_spring(gui.painting_vsync_frame_ns());
        // THE MAP'S BLEND AT THIS FRAME'S OWN TIME (architect 2026-12-07;
        // GuiInputHandler::step_map_blend, canvas_scroll.h's THE MAP'S
        // BLEND): its comparator's landings, the share stepped to the same
        // vsync's time and the shown map recomputed, and the plate's rebuild
        // owed on a frame that moved it — beside Magnify's step, ahead of
        // every return below and of the owed rebuild's flush, which pays it
        // with whatever else the frame moves, and ahead of the flags' steps
        // below, whose Moves it runs in unison with. A blend a flight
        // carries was stepped in the flight's step above; here its
        // comparator alone runs.
        input_handler.step_map_blend(gui.painting_vsync_frame_ns());
        // THE TRIM'S SCRIM AT THIS FRAME'S OWN TIME (architect 2026-12-03;
        // GuiInputHandler::step_trim_scrim, AppState::trim_scrim): the one
        // comparator — the store's pair against the springs' ends — and
        // each running edge stepped to the same vsync's time, ahead of every
        // return below (the frame with no audio lands it) and of the canvas
        // list this frame builds.
        input_handler.step_trim_scrim(gui.painting_vsync_frame_ns());
        // A FLAG'S CORNERS AT THIS FRAME'S OWN TIME (architect 2026-12-03;
        // GuiInputHandler::step_flag_corners, render.h's FlagCornerMorphs):
        // every running record stepped to the same vsync's time, ahead of
        // the in-place repaint below (sync_lane_hovers), which paints the
        // values it leaves.
        input_handler.step_flag_corners(gui.painting_vsync_frame_ns());
        // A FLAG ENTERING OR EXITING AT THIS FRAME'S OWN TIME (architect
        // 2026-12-03; GuiInputHandler::step_flag_widths, render.h's
        // FlagWidthMotions): every running record stepped to the same
        // vsync's time, or every record landed, ahead of the flag cache's
        // check and the in-place repaint below, which paint the widths it
        // leaves.
        input_handler.step_flag_widths(gui.painting_vsync_frame_ns());

        if (app.loading || audio.total_frames() <= 0) return;
        // UNDER THE RENDER PLAYER the engine's cursor is the item's, not the
        // project's: the scanner sampling below would move the waveform's
        // scanner off a buffer the waveform does not show. The player's
        // position is read by its painter and damaged by its own tick. UNDER
        // THE SCORE VIEWER likewise (2026-10-26): the cursor is its
        // soundtrack's.
        if (app.render_player.active || score_viewer_stands(app)) return;
        if (!playback.is_playing()) return;

        // (The car's loop of the trim resyncs its predictor in the TICK's
        // playing branch — consume_loop_wrap, above — not in the pre-paint:
        // every GUI session plays its window once, and the one looping
        // session is re-anchored where the other discrete events are, at
        // tick cadence, never per paint.)

        // READ THE PREDICTOR AT THE FRAME'S OWN TIME (architect 2026-11-16,
        // the beats): the frame time of the vsync whose frame this hook
        // precedes (GuiPlatform::painting_vsync_frame_ns, CLOCK_MONOTONIC ns,
        // the predictor's own clock), and at `now` where the paint is no due
        // vsync's (the platform answers 0). The predictor is continuous and
        // linear in the time it is given, so IN A STEADY PLAY THE LINE'S
        // STEP FROM ONE FRAME TO THE NEXT IS THE SPEED TIMES THE SPACING OF
        // THEIR TWO VSYNCS EXACTLY — a frame's beat in whole refreshes —
        // whatever ran ahead of this hook in its loop pass (the tick's whole
        // body, the workers, the car); read at `now`, the step would be the
        // speed times the real interval between two pre-paint samplings,
        // uneven by that work. The frame's time is a few ms
        // before `now`, so the line leads the sound by that constant less;
        // NOTHING COMPENSATES IT (the line's lead is his ruling, playback.h's
        // design note). ONE EVALUATION ANSWERS BOTH FORMS, the integer that
        // gates the advance below and the continuous position the line is
        // drawn from (GuiPlayback::position_at), so the gate and the drawn
        // place are of one instant. Under the
        // split-playhead model the predictor advances the scanner only
        // — the cursor stays where the user left it. THE TICK'S HEARTBEAT
        // READS NO PREDICTOR (it re-declares the place this hook last
        // wrote), and every reader after this hook in the frame — RESTRICT's
        // stop and FOLLOW's scroll below, the painter —
        // reads the two scanner fields as this hook leaves them.
        //
        // The position's cursor reports the bound buffer's own domain: the
        // domain offset travels with the bind (playback.h), so this is
        // full-target-frame when the target buffer is bound and the source
        // frame (offset 0) when source.wav is bound —
        // exactly app.playhead_scanner_sample's domain, no translation here. A
        // paint racing a target dispatch reads whatever buffer is
        // actually bound, with that buffer's own offset; a stale bias
        // can never be applied to the wrong buffer's cursor, structurally.
        const GuiPlaybackPosition at_frame =
            playback.position_at(gui.painting_vsync_frame_ns());
        const int64_t cur = at_frame.cursor;
        // The integer cursor is the change-detection anchor: gate on it so a
        // sub-frame advance that has not yet crossed an integer boundary adds no
        // damage here (the stationary no-repaint case). A viewport change that
        // moves the continuous pixel without changing cur is covered elsewhere —
        // the strip-drag path invalidates the whole waveform area each frame, so
        // the scanner repaints at its new continuous pixel through the normal
        // paint even while this gate holds. EXCEPT ON THE CONSOLE SEEK'S
        // FRAME (`seek_frame` above): the seek seeded the scanner at its
        // landing and the publish floors the predictor there, so a frame whose
        // vsync precedes the publish answers the seed itself — and that frame
        // still owes RESTRICT's test and FOLLOW's step below, or it would
        // paint the old camera under the new clock. The advance's writes are
        // then the seed again and its damage the seed's own cells.
        if (cur == app.playhead_scanner_sample && !seek_frame) return;

        // PLATE basis for both places, not live: the scanner's pixels are
        // plate-registered (paint_scanner), so its damage resolves there —
        // the rule and the per-site shape table live at playhead_pixel_x
        // (app_state.h). NARROW is mandatory here (this is the per-frame
        // scanner advance) and this lambda reaches paint_handler, so the site
        // takes the narrow-on-plate shape rather than widening: THE
        // SCANNER'S OWN RECT at its old and its new place (architect
        // 2026-11-16, the beats; scanner_invalidate_rect — the cells of the
        // line over the canvas's rows, nothing above the canvas).
        const GuiPaintHandler::PlateViewportBasis pb =
            paint_handler.plate_viewport_basis();
        const int64_t pb_vp = static_cast<int64_t>(pb.vp_start);
        // OLD PLACE, DERIVED — never stashed. The plate basis is the one
        // paint_scanner draws the scanner through, and THE PLATE READ HERE IS
        // THE ONE PUBLISHED LAST — by the last frame's flush, or by a flush an
        // event of this pass ran (an act's plate-basis reader, which then owes
        // the frame nothing more) — so on a frame whose camera stands,
        // scanner_exact_x against it, read with the still-current
        // playhead_scanner_precise (the last painted continuous position),
        // names exactly the place the last paint put the line at, and the
        // rect is the painted line's own cells. ON A FRAME WHOSE CAMERA
        // MOVES — a key's camera in flight or a fling placed in the steps
        // above, FOLLOW's scroll below, an act's write — the mover has
        // written the live camera and OWED the rebuild that this hook's flush
        // pays after the advance: the basis here is then the plate the frame
        // replaces, this narrow pair a place on it, and the mover's own full
        // waveform-area damage (invalidate_waveform_area beside every owed
        // rebuild, kick_waveform_sync's and owe_camera_frame's, and a plate's
        // publication damaging the same) covers the line's old place and its
        // new one on the rebuilt plate. A stash could only be WORSE —
        // captured on the LIVE viewport, which parts company with the plate
        // during every async publish window (resize, load, preview-driven
        // total drift). So this narrow pair only ever has to cover the
        // ordinary per-frame advance (the launch's seed and the stop's
        // teardown, the scanner's two other place changes, declare their own
        // places, Viewport::invalidate_standing_scanner).
        const double old_x = scanner_exact_x(app, pb_vp, pb.spp,
                                             pb.lattice_origin);
        // Advance both fields: the integer sample (domain / change-detection)
        // and the continuous position the scanner's line is drawn from. new_x
        // and the invalidated span are therefore the exact place paint draws
        // that continuous position at (scanner_exact_x), matching what paint
        // draws.
        app.playhead_scanner_sample = cur;
        app.playhead_scanner_precise = at_frame.precise;
        const double new_x = scanner_exact_x(app, pb_vp, pb.spp,
                                             pb.lattice_origin);

        // invalidate_region during pre-paint appends to damage_ and
        // schedules nothing (the post is the loop pass's tail's,
        // GuiPlatform::invalidate_surface_rect).
        invalidate_scanner_line(old_x, new_x);
        // RESTRICT'S STOP (architect 2026-10-29, AppState::restrict): under the
        // lit lamp a RESTRICTABLE play — Space's or the scrub's, the entry's
        // own bit (GuiPlaybackLifecycle::restrictable_play), so the car's loop
        // and the A/B audition never stop here — ends through the one stop
        // body the moment the scanner's painted column has passed the
        // window's RIGHT EDGE, the edge itself. ON SCREEN IS AS PAINTED: the
        // column is displayed_column_at's one rounding of the continuous position
        // the line is drawn from (scanner_pixel_x), on the PLATE basis and
        // its lattice origin it is drawn through (the landing's while a key's
        // camera flies, below) (the lattice's own index,
        // the line's column), against the waveform area's width the line is
        // clipped to — so the play stops at the first frame whose line would
        // no longer show, the scanner then up to one frame's advance past the
        // edge. OFF SCREEN TO THE RIGHT ALONE: these plays run the scanner
        // backward only at the console's seek, so off screen to the LEFT is a
        // camera the user moved past it (a pan during the play) or a seek
        // back past the window's left edge (GuiPlaybackLifecycle::
        // seek_live_session_by, 2026-11-20), and that play runs on into the
        // window and stops at its edge like any other. (A seek forward past
        // the edge ends the play at the seek, through the same stop body, its
        // own end being this edge: architect 2026-12-26.) THE
        // CURSOR IS NOT WRITTEN: the stop body moves no cursor (its contract,
        // playback_lifecycle.cpp), so the playhead rests where it stood before
        // the play, every stop edge's rule — after a Space play the point the
        // start gate admitted on the window, so the next Space plays the same
        // stretch again unless the camera has moved. The return skips the
        // follow scroll below, which the radio has put out anyway (follow
        // dark while RESTRICT is lit).
        // THE EDGE IS THE BRAIN'S CAMERA (canvas_scroll.h's THE CAMERA IN
        // FLIGHT, 1 (c)): while a key's camera flies, and on the frames after
        // its landing until this hook's flush publishes the landing's plate,
        // the landing's (camera_flight_deciding_basis) — the window the act
        // that moved it decided on, so a play stops at the edge the landing
        // has, never at a frame of the flight's; with no flight, the plate's
        // basis above, as painted.
        GuiPaintHandler::PlateViewportBasis edge = pb;
        if (const std::optional<GuiCameraBasis> landing =
                camera_flight_deciding_basis(app, audio)) {
            edge.vp_start       = landing->vp_start;
            edge.spp            = landing->spp;
            edge.lattice_origin = landing->lattice_origin;
        }
        if (app.restrict && playback_lifecycle.restrictable_play &&
            edge.spp > 0.0) {
            const int    w    = waveform_area(app).w;
            const double scan = app.playhead_scanner_precise;
            if (w > 0 &&
                !displayed_frame_on_screen(scan, edge.vp_start, edge.spp,
                                           edge.lattice_origin, w) &&
                displayed_column_at(scan, edge.vp_start, edge.spp,
                                    edge.lattice_origin) >= w) {
                playback_lifecycle.stop_playback_if_playing();
                return;
            }
        }
        // FOLLOW NEVER SCROLLS UNDER A LIVE AIM (the first two refusal terms
        // below). The follow scroll (Viewport::follow_scanner, the rule's one
        // owner) is an AUTONOMOUS viewport mover — it fires
        // from the clock rather than from an event; the waveform's fling is
        // the other, and it needs no pause, because every contact's down ends
        // it (canvas_scroll.h's WHAT ENDS A FLING) — and every aiming gesture
        // converts a WINDOW COLUMN through the CURRENT viewport at some later
        // moment than the press the user aimed with —
        //   * the pending nav-surface click (ScrollDragState) converts its
        //     remembered press_x at the RELEASE, so a scroll in between would
        //     place the playhead on whatever frame had slid under that column;
        //   * a live marker / region / strip drag converts each motion's
        //     window x the same way, so a scroll mid-drag would teleport the
        //     dragged subject under a motionless pointer;
        //   * on glass the conversion is deferred by design — a tap delivers its
        //     whole burst at the LIFT with the DOWN point's coordinates.
        // PAUSING THE MOVER is the whole answer: with the scroll held, the
        // press-time viewport stays valid by construction and every
        // conversion is correct — nothing captures frames at the press
        // and nothing about the click act or the fold moves. This is a PAUSE,
        // not an end: it writes nothing, so the lamp (AppState::follow) and
        // the play's suspension are unchanged; the picture stands still while
        // the line runs on, and the first frame after the gesture ends places
        // the line at the center in one move — including after a lost button
        // or a force-end that ran no act at all. A long motionless HOLD
        // therefore visibly freezes the picture for as long as it is held,
        // which is the intended reading: the user is aiming.
        // The touch term is the platform's (touch_contact_active — any finger
        // down), because nothing GUI-side is armed during the waveform's
        // touch window; the contract is at
        // the touch state block, input_core.h.
        // THE LAMP IS READ LIVE (architect 2026-09-23, AppState::follow): lit
        // and not suspended for this play by a camera change
        // (AppState::follow_suspended), the play scrolls, on every frame.
        // THE A/B AUDITION IS NOT FOLLOWED: its bounded plays are each framed
        // by their own `c`, so the act's phase standing turns the scroll off
        // (the render player never reaches here, its return above). Those
        // terms are THE FOLLOWING PLAY's (following_play above, the one
        // predicate); the pause terms beside it are this scroll's own.
        // AND A LIVE FLING IS THE PAN, OR THE BARREL'S ZOOM, CONTINUED
        // (architect 2026-11-29 / 2026-12-01; canvas_scroll.h): the third
        // pause term, so the scroll never fights the fling's own placement;
        // the fling's camera changes have suspended this play's follow as a
        // pan's or a zoom's do. AND A KEY'S CAMERA IN FLIGHT the fourth, the
        // same way (canvas_scroll.h's THE CAMERA IN FLIGHT): the scroll waits
        // for the landing, and a follow the act's camera left standing goes on
        // from there.
        if (following_play() &&
            !any_pointer_gesture_active(app) && !gui.touch_contact_active() &&
            !app.canvas_scroll.fling.live && !app.camera_flight.live)
            follow_scanner();
    };
    gui.set_on_pre_paint([&]() {
        pre_paint_advance();
        // THE OWED PLATE REBUILD, ONCE PER FRAME (architect 2026-10-13; the
        // rule at Viewport::kick_waveform_sync): every kick since the last
        // frame owed it, and it runs here from the latest state — AFTER the
        // advance, whose scanner sampling and Follow scroll may kick, and
        // OUTSIDE the advance, whose early returns (loading, the render
        // player, a stopped play) must not skip a debt an event left; and
        // BEFORE the owed check below, because the rebuild declares the
        // window-top rect (damage_window_top_rows), whose owed rows above
        // the viewport's lanes that check settles. Where a debt is paid, the
        // scanner's narrow damage above resolved on the plate it replaces,
        // and the rebuild's full rect covers both of its places.
        paint_handler.flush_owed_waveform_rebuild();
        // THE LANDING IS PAINTED NOW (GuiCameraFlight::landing_unpainted,
        // canvas_scroll.h): a landing written back owed the rebuild just
        // paid, so the plate's basis is the landing's from here on.
        app.camera_flight.landing_unpainted = false;
        // THE FLAG CACHE'S CHECK, ONCE A FRAME, AFTER THE OWED REBUILD
        // (architect 2026-12-03, the flags under the playhead): a cursor
        // written by an event of this pass (a select's land, a tap's
        // placement, the head's drag) reaches the frame that shows it with
        // the flags it rests on — its bar gone over a flag or back, its line
        // a selected flag's stem or its own tone — rather than one frame later at the next tick (FlagCache::
        // fp_playhead_flags). Fingerprint-guarded: a frame whose inputs
        // moved nothing costs the compare.
        paint_handler.maybe_rebuild_flag_cache();
        // THE LANES' CUES ARE REPAINTED INTO THE FLAG CACHE HERE, once a
        // frame, at the weights of this moment, their extents damaged
        // (GuiPaintHandler::sync_lane_hovers; the tick only compares and
        // damages; architect 2026-11-21) — AFTER THE OWED REBUILD,
        // so the repaint lands in the cache this frame shows: a rebuild just
        // run (a FOLLOW scroll's, any kick's) painted every cue at these
        // same weights (cue_hover_of) and the sync finds nothing to repaint,
        // where before it the repaint would go into a surface the rebuild
        // then replaced. Nothing between the settle above and here reads a
        // weight as painted but that rebuild's own compare
        // (cue_pass_changed_rects), which declares a cue whose weight moved
        // since the pass before, as it must. Its damage is read by the
        // frame about to paint (paint_one_frame reads the list after this
        // hook).
        paint_handler.sync_lane_hovers();
        // THE TRIM FLAGS' COMPARATOR, ahead of the frame
        // (GuiPaintHandler::damage_trim_flags): an act of this pass — a tap's
        // select, a drag's write, a key's camera — owes the flags' and the
        // stem's damage to the frame about to paint, whose list is read
        // after this hook.
        paint_handler.damage_trim_flags();
        // THE CORNERS' SEAT ENDS HERE (render.h's FlagCornerMorphs): every
        // pass this frame owes — the owed rebuild, the flag cache's check,
        // the repaint above — has read it, and the drag's re-key with it.
        input_handler.lower_flag_seats();
        // THE GL CANVAS'S FRAME OPENS (2026-10-13, canvas_sink.h): the frame
        // about to paint writes its draw list's clip again and builds the
        // list at its first rect meeting the canvas (begin_canvas_frame).
        paint_handler.begin_canvas_frame();
    });

    // THE GEOMETRY, REDELIVERED: a reopened set's window brings no new
    // INIT_WINDOW, so the platform fires on_resize with the standing geometry
    // now that every hook is installed (this is also where the first
    // session's owed fire lands).
    gui.redeliver_geometry();

    // NO DAMAGE IS DECLARED HERE: every set runs under the open's hold, and
    // its first painted frame is the hold's one frame, which damages the
    // whole window itself (platform.h's head).
    gui.run();

    // WHY run() RETURNED, read before anything below dies: an exit (the
    // platform's own bit — the close request, the activity's destroy, a
    // load that failed) ends the process; otherwise the run stopped for a
    // reopen, and the seated name (the Open
    // project picker's choice, Revert's current project, a drop's name
    // with its placement, or the project opened in place of the open one
    // deleted, with the removal — EMPTY where that delete found no other to
    // open — or the open project's new name, with the rename) is the
    // project to reopen, an empty one none (the loop contract, platform.h;
    // GuiProjectOutcome).
    GuiProjectOutcome outcome;
    if (!gui.exit_requested()) {
        outcome.reopens   = true;
        outcome.reopen    = app.reopen_project;
        outcome.drop_file = app.reopen_drop_file;
        outcome.deletes   = app.reopen_deletes_project;
        outcome.renames   = app.reopen_renames_project;
    }
    // A REFUSED LOAD EXITS 1, a clean quit 0 — the loop's own reopen refusal
    // below returns 1 too, and startup's does, so one refusal class has one
    // status on every road. The bit's owner is the load tail above.
    if (fatal_load) outcome.exit_status = 1;

    // THE TEARDOWN, in this order. The platform forgets the four worker fds
    // first — the workers close them below, and the next session registers
    // its own — then the audio device goes down before the sample buffer
    // goes out of scope.
    gui.set_worker_completion_fd(-1, {});
    gui.set_waveform_worker_completion_fd(-1, {});
    gui.set_history_worker_completion_fd(-1, {});
    gui.set_history_prefetch_completion_fd(-1, {});
    // The car's hook goes with them (its install above says why it is
    // cleared where the other handlers are not): its producer is another
    // thread that keeps producing between sessions.
    gui.set_on_media_command({});
    // And the Material chrome's command hook (its install above), so it
    // outlives nothing it captures; a command sent from here to the next
    // set's first pump waits in the ordered queue (nothing drains it in the
    // gap) and meets that set's open's hold, which drops it.
    gui.set_on_ui_command({});
    // ON ANDROID THIS IS ONE STREAM STOP AND ONE START PER REOPEN: the AAudio
    // stream stays started between plays (the car's Bluetooth stutter,
    // playback_aaudio.cpp's THE STREAM'S LIFECYCLE), and a reopen is the one
    // moment it is torn down and brought back (the next session's init owns
    // the rate, and projects may differ in it): shutdown closes the stream
    // and the next init opens and starts one. WITH RELEASE LIT ACROSS THE
    // SWITCH (architect 2026-11-26) the old stream is already closed, the
    // next project seats the stored lamp and its init opens and starts
    // nothing (GuiPlayback::init's released arm), so there is no stop and no
    // start at this reopen, and nothing streams until one of the release's
    // three ends opens a stream.
    playback.shutdown();
    // Join the render worker before cache teardown so a render completing
    // during shutdown cannot touch the dismantled cache. Idempotent; the
    // destructor's later call is then a no-op. A render still in flight is
    // cancelled by the join — killed as any dispatch kills it. THIS IS THE
    // KILL FOR BOTH COMPLETIONS, the exit's and the REOPEN's: the Open
    // project picker's act only asks to close, and its unsaved-tab question
    // can be answered Cancel, so the kill belongs here — where the session is
    // actually ending — rather than at the click that proposed it.
    async_renderer.shutdown();
    // Blocks on an in-flight checkpoint rather than abandoning it mid-act (a
    // push is bounded by git_repo.cpp's time limit); the piece is already saved
    // (the act saves before it dispatches), so the wait costs a moment and
    // never any work. A GITHUB CHECK in flight is abandoned instead — cancelled
    // and detached, never waited on (history_commit_worker.h).
    history_commit_worker.shutdown();
    // The prefetch abandons its scan at the next candidate boundary rather than
    // being waited out: it writes nothing anywhere.
    history_prefetch.shutdown();
    // THE SCORE'S WORKER (2026-10-26) joins beside it: the
    // soundtrack's load stops at its next chunk and frees its samples — the
    // engine shut down above holds no pointer into them.
    app.score_audio.shutdown();
    // Everything else — the caches, the handlers, the callbacks' captured
    // objects — dies with this frame, in reverse construction order; the
    // window keeps the callbacks' std::function shells until the next session
    // overwrites them, and calls none in between.
    return outcome;
}

// THE DROP'S PLACEMENT (architect 2026-12-08: "replace piece starts over. The
// piece being replaced closes and reopens"; file_drop.h's head): the staged
// file (drop_staging_path) becomes `<projects_path>/<name>/<file_name>`,
// `file_name` THE DROPPED FILE'S OWN NAME as the drop's close decided it
// (architect 2026-12-09: the audio keeps its file name;
// dropped_source_file_name, file_drop.h, the rule's one owner — this body
// decides nothing of it), THE
// NAME'S FOLDER REMOVED WHOLE FIRST WHERE ANYTHING STANDS AT THE NAME — A
// REPLACED PIECE STARTS OVER: its sidecars, its batch renders in `tmp/`,
// peaks cache, trim presets, score and all (its final render stays in the
// archive,
// which lies outside the folder: renders_dir.h's head, architect 2026-12-08)
// — then made anew, and the staged file RENAMED into it (the
// same filesystem, so no second copy). The loop then resolves and opens the
// name as it opens any reopen, and the first open writes the template
// sidecars beside the source (project_model.h's head). ONE ROAD FOR THE
// THREE CASES — a new name, a taken name that is not open, the open piece
// itself — so the open piece's files are never touched under its own live
// session.
//
// IT RUNS BETWEEN THE TWO SESSIONS, after run_project has torn the standing
// one down and before the next project is resolved, so NOTHING OF THE OLD
// SESSION LANDS IN THE NEW FOLDER: every writer into a project's folder, or
// for it, is the session's and has ended by here —
//   * the settings sidecar and the two marker sidecars: written by a save
//     alone (GuiSaveOps::save), and the drop's close saves nothing where the
//     piece replaced is the open one (the close's `question_asked`, prompt.h);
//     where it is another, a Save at the close's question writes the OPEN
//     piece's own folder, inside the session;
//   * `score/viewer.txt` (score_viewer_file.h): written through at each
//     change and at the viewer's close, on the GUI thread, inside the
//     session (the drop's take-up closes a standing viewer first);
//   * the trim presets' file (trim_presets_file.h): at its list's acts, inside
//     the session;
//   * a render's publish into `tmp/` or the archive and the render cache's
//     fingerprint sidecar beside a cached render (render_cache.h): the
//     async renderer's worker, JOINED by the teardown (async_renderer.
//     shutdown, which kills a render in flight); the render cache's own
//     directory is the process's, keyed by the source's path AND identity
//     (render_fingerprint), so the new source's bytes never match an old
//     render;
//   * the peaks cache (the one file `<the wav's stem>.peaks` beside the
//     source, cache_path_for, audio.cpp): written by the load alone
//     (GuiAudio::load), so by the NEXT session's open, of the new source;
//   * a checkpoint's commit (the history commit worker): JOINED by the
//     teardown, and none can stand at a drop (its take-up waits out a
//     checkpoint publishing, GuiInputHandler::tick_file_drop); the GitHub
//     check it may still be running is abandoned there, and it writes into
//     the clone's git directory, never a project's folder;
//   * `last_project` (the device config, not the folder): written by the
//     next session's open with the name, as every open writes it.
// A PLACEMENT THAT FAILS IS THE LOOP'S OWN REFUSAL CLASS, the IO class: one
// stderr line with the system's words and exit 1, as the loop's own reopen
// refusal (resolve_project's) and a refused load are — the session that
// asked for it is already gone, and a reopen the storage refused is no
// state to stand in (the page with no project is a resting state, never a
// refusal's landing). Answers the failure's line, nullopt on success.
std::optional<std::string> place_dropped_source(
    const std::filesystem::path& projects_path, const std::string& name,
    const std::string& file_name) {
    namespace fs = std::filesystem;
    const fs::path staging = drop_staging_path(projects_path);
    const fs::path folder  = projects_path / name;
    const fs::path source  = folder / file_name;
    std::error_code ec;
    const fs::file_status status = fs::symlink_status(folder, ec);
    if (status.type() != fs::file_type::not_found) {
        if (ec) {
            return "the drop's placement could not ask the storage of '" +
                   folder.string() + "': " + ec.message();
        }
        ec.clear();
        fs::remove_all(folder, ec);
        if (ec) {
            return "the drop's placement could not remove '" +
                   folder.string() + "': " + ec.message();
        }
    }
    ec.clear();
    fs::create_directory(folder, ec);
    if (ec) {
        return "the drop's placement could not create '" + folder.string() +
               "': " + ec.message();
    }
    fs::rename(staging, source, ec);
    if (ec) {
        return "the drop's placement could not move '" + staging.string() +
               "' to '" + source.string() + "': " + ec.message();
    }
    std::fprintf(stderr, "warptempo_gui: placed a dropped file as '%s'\n",
                 source.string().c_str());
    return std::nullopt;
}

} // namespace

int gui_main() {
    if (!verify_c_numeric_locale("warptempo_gui")) return 1;

    // (NO SIGCHLD DISPOSITION HERE: the GUI spawns no child, so nothing
    // waits to be reaped.)

    // Ignore SIGPIPE so a broken pipe is an EPIPE return rather than a process
    // kill — what GTK and Qt do for the same reason. THE LIVE PRODUCER is
    // libgit2's SSH transport, whose socket to the remote a checkpoint push
    // writes: a remote that closes it mid-write would otherwise terminate the
    // GUI outright, where with the signal ignored the transport sees the
    // failed write it already answers (libgit2 has no SIGPIPE-dependent
    // behaviour of its own). The process spawns no child, so nothing inherits
    // the disposition.
    std::signal(SIGPIPE, SIG_IGN);

    // THE ONE GIT ROAD, initialized once for the whole process (git_repo.h):
    // before the first project's workers start, since the prefetch and the
    // checkpoint worker both reach libgit2 on their own threads.
    gui_git_init();

    // THE DEVICE CONFIG, READ BEFORE THERE IS A WINDOW (architect 2026-08-27).
    // Its keys (kDeviceConfigKeys, device_config.cpp) describe the MACHINE,
    // not the piece, so they live in
    // `$XDG_CONFIG_HOME/warptempo_gui/config` rather than in a source's
    // `.settings` (the file, its schema and its strictness are
    // device_config.h's). A first run stamps the BACKEND's
    // own template — the seam's device_config_defaults(), the shipped
    // defaults file parsed — and then reads it back like any other launch.
    // A file that loads but stands otherwise than the writer would write it
    // (a line the setup script appended, a hand reorder) is written
    // back once in the writer's form inside the load, advisory on failure
    // (load_device_config's THE CANONICAL REWRITE, 2026-11-24).
    //
    // IT IS FATAL AND IT IS EARLY. A malformed config is the adversarial class
    // (the file is program-written, so a violation is a hand edit): one blunt
    // terminal line naming the path and the offending line, and no window at
    // all — no repair, no partial apply, and above all no silent fallback to
    // defaults, which would quietly discard a value the user typed.
    //
    // THIS STRUCT IS THE LIVE CONFIG FOR THE PROCESS'S WHOLE LIFE: it outlives
    // every project the loop below opens, each session's AppState reaches it by
    // pointer, and every commit that writes the file writes through it — so a
    // value typed in one project survives the reopen that tears that AppState
    // down, and a failed persist (advisory) loses nothing the user committed.
    // Re-reading the file per session was the alternative and is refused for
    // exactly that loss (the rule is at write_device_config, device_config.h).
    // THE TEMPLATE IS THE SHIPPED DEFAULTS FILE (device_config.h's THE
    // FIRST-RUN VALUES, 2026-11-09), read and parsed at every launch: a file
    // the reader refuses is a build defect, answered here exactly as a bad
    // config is.
    DeviceConfig device_config;
    {
        auto defaults = GuiPlatform::device_config_defaults();
        if (!defaults) {
            std::fprintf(stderr, "warptempo_gui: %s\n",
                         defaults.error().c_str());
            return 1;
        }
        auto cfg = load_device_config(*defaults);
        if (!cfg) {
            std::fprintf(stderr, "warptempo_gui: %s\n", cfg.error().c_str());
            return 1;
        }
        device_config = *cfg;
    }
    // THE SCALE'S ONE APPLICATION POINT (2026-11-30; render.h's GUI scale
    // block): the display's density, sent by the activity before this thread
    // existed, and it runs BEFORE gui.init(): this push installs the scale
    // into the renderer, so the FIRST configure and the FIRST painted frame
    // are already at the display's scale — no first frame at 100 % that then
    // jumps. There is no other road.
    set_gui_scale_percent(display_density_percent());
    // THE PLATFORM'S GESTURE NUMBERS, sent by the activity before this thread
    // existed (platform_gestures.h): checked and named once here, with the
    // density's percent just applied, in the start's one line, before the
    // touch core's slop push below, their first read.
    announce_platform_gestures(display_density_percent());
    // THE WAVEFORM PLATE'S GROW RIDES THE SAME ROAD (architect 2026-10-31;
    // render.h's THE GROW, the one statement): THE PROGRAM'S CONSTANT AT
    // THIS DENSITY (architect 2026-12-10; waveform_grow_drawn, its one call,
    // with the density's percent just applied), seated before the first
    // frame's draw list, the seat's one write. WHERE IT IS NOT EXACT, THE
    // LAUNCH SAYS SO, ONCE PER PROCESS (his "issuing a warning that waveform
    // is not prpotional at program open"): one stderr line with the numbers
    // here, and a timed notice carried into the first session and raised at
    // its open (run_project's `carried_notice`), the blank page's included —
    // no notifications stack stands before a session does. THE ANSWER TO IT
    // IS THE TABLET'S SCREEN ZOOM, NOTHING IN THE APP (architect 2026-12-10).
    // The density is the launch's for the whole process (render.h's GUI
    // scale block), so the launch is the one moment the answer can change.
    std::string carried_notice;
    {
        const int percent = display_density_percent();
        const WaveformGrowDrawn grow = waveform_grow_drawn(percent);
        set_waveform_grow_quarters(grow.quarters);
        if (!grow.exact) {
            // Quarters of a px are exact in two decimals (n/4 = 25n/100).
            std::fprintf(stderr,
                         "warptempo_gui: waveform grow: %.2f px at density "
                         "2.00 draws %.2f px at density %d.%02d, not "
                         "proportional\n",
                         kWaveformGrowQuartersAtDesignDensity /
                             static_cast<double>(kWaveformGrowQuartersPerPx),
                         grow.quarters /
                             static_cast<double>(kWaveformGrowQuartersPerPx),
                         percent / 100, percent % 100);
            carried_notice =
                "The waveform is not proportional at this screen zoom";
        }
    }
    // THE BEAT, ONCE PER PROCESS (the `frame_beat` device key, architect
    // 2026-12-04; the rule at g_frame_beat, platform_android.cpp): seated
    // before the loop runs, its one seat; the settings editor's commit
    // writes the file for the next launch and seats nothing.
    GuiPlatform::set_frame_beat(device_config.frame_beat);
    // THE PALETTE, ONCE PER PROCESS (architect 2026-11-29: the canvas
    // wears the theme's color roles, sent by the activity before this
    // thread existed; gui_theme.h): the row made and every member installed
    // off it before there is a window (install_palette, render.h). Every
    // painter reads the palette through palette() (render.h's palette block).
    install_palette();

    // WHICH PROJECT OPENS FIRST — the project model's question (startup_source,
    // project_model.h): the remembered project and then the first valid one
    // in name order, AND WITH NONE, NO PROJECT: the first session then
    // stands with a blank canvas (architect 2026-12-09; run_project's head).
    // The one refusal is a projects folder that is not there to list, the
    // blunt terminal line and exit 1, before there is a window.
    auto first = startup_source(device_config);
    if (!first) {
        std::fprintf(stderr, "warptempo_gui: %s\n", first.error().c_str());
        return 1;
    }

    // THE PLATFORM, ONCE PER PROCESS (the loop contract, platform.h). The
    // touch slop is the platform's (platform_gestures.h) and the core sits
    // below the GUI model, so the GUI hands it down: the one number
    // drag_moved_threshold_px() reads, so the twin gates are one (the
    // invariant at GuiInputCore::set_touch_slop_px), and the pinch's
    // minimum scaling span beside it (GuiInputCore::set_min_scaling_span_px).
    // The window itself opens inside the first session (run_project), which
    // owns the cold size it is opened at.
    GuiPlatform gui;
    gui.set_touch_slop_px(drag_moved_threshold_px());
    gui.set_min_scaling_span_px(platform_gestures().min_scaling_span_px);
    // THE PLAYBACK TRIM'S TWO ASKS (the `playback_trims` device key,
    // architect 2026-12-29; playback.h's THE OUTPUT AND ITS TRIM), seated
    // once, before the first project builds its engine: what the platform
    // says of an output, and the live config's trim for its key, asked at
    // every open of a stream. NO TRIM IS SEATED AT THE LAUNCH: no output is
    // known before the first open, so the gain stands at its construction
    // state, 0.0 dB, with nothing to sound. Both captures outlive every
    // engine.
    GuiPlayback::set_output_asks({
        .output = [&gui](int32_t device_id) {
            return gui.audio_output(device_id);
        },
        .trim = [&device_config](std::string_view key) {
            return playback_trim_of(device_config.playback_trims, key);
        }});

    // THE RENDER CACHE, ONCE PER PROCESS: its keying is fingerprint-only — the
    // source path and its identity are INSIDE the key (render_fingerprint,
    // render_cache.h) — so nothing in it is per source, and one directory per
    // process is what init() creates and shutdown() removes. Shared by every
    // session's target_render, which holds it by reference. A failed init()
    // leaves the cache disabled (every lookup misses), so target_render needs
    // no special-casing.
    RenderCache render_cache;
    render_cache.init();

    // THE HELD DISPLAY WIDTH, ONCE PER PROCESS, beside the device config (the
    // working column's rule is at working_column_frames, app_state.h): 0 until
    // the first project's load writes the display's width into it
    // (gui.display_width_px(), GuiFileLoader::load_file); every project the
    // loop opens computes its own rate's working column from it, so the zoom
    // map's column never re-derives on a resize, a mode change or a later
    // open.
    int held_display_width_px = 0;

    // THE PROJECT LOOP. Everything ONE PER PROCESS is above; everything ONE PER
    // SESSION is run_project's, built around the session's source — or
    // around none, the session with no project (run_project's head) — and
    // torn down before it returns. run() returns for two reasons — an exit,
    // and a REOPEN (the Open project picker's, Revert's naming the
    // project already open, a drop's, the open project's delete, which
    // names another project or none, or the open project's rename, which
    // names it anew) — and the outcome carries which. WHAT IS
    // PER-PROCESS BESIDES THESE, by inventory: the one signal disposition
    // (SIGPIPE's, above), the renderer's file-scope scale, grow and palette
    // (set_gui_scale_percent, set_waveform_grow_quarters, install_palette),
    // the text shaper's face caches and the system faces' state
    // (gui_font_system.cpp), THE SNAPSHOT'S RECORD OF WHAT THE CHROME WAS
    // LAST TOLD (ui_snapshot.cpp's file-scope state: each section's last
    // published bytes, the keys' published live bits, the notices' epoch and
    // the History dot's and the editor's memos — the process's, so a reopen
    // compares against what the chrome still shows) and Save's settings-text
    // memo (save_ops.cpp), the modal session-id counter
    // (text_editor::next_session_id — monotonic for the process, so no id
    // repeats across reopens), the strict load's scratch serial
    // (history_diff.cpp), the animators' bit (scroll_physics.cpp), and on
    // Android the glue pointer g_android_app, the activity bridge
    // (android_bridge_glue.cpp) and the stdio routing. Every other static in
    // the GUI is either a constant or refreshed on every call
    // (active_display_context).
    //
    // A LOAD THAT FAILS NEVER REACHES A REOPEN: the picker's pick (and
    // Revert's reopen) checked validity and ran the load's own failure arms
    // (source_load_dry_run) at the act, before this loop tore the
    // previous set down, so the folder resolved below can refuse only by a
    // change on disk in between — the adversarial class, and it takes the
    // same fatal exit a failed load has always taken. A DROP'S REOPEN
    // (architect 2026-12-08) keeps the rule: its staged file was judged by
    // the load's own arms at its copy's end (offered_source_dry_run), before
    // the session was torn down, and its placement makes the folder exactly
    // the new project the model resolves (one `.wav`, no sidecar). THE OPEN
    // PROJECT'S DELETE (architect 2026-12-08) keeps it too: the project it
    // opens in its place passed the model and the dry run at the act
    // (GuiInputHandler::confirm_project_delete), and the removal touches no
    // other folder; WHERE IT FOUND NONE TO OPEN (architect 2026-12-09) the
    // reopen names no project, nothing is resolved and nothing can refuse:
    // the next session stands with no project. THE OPEN PROJECT'S RENAME
    // (architect 2026-12-09) keeps it too: the piece it reopens is the one
    // this session loaded, its folder renamed whole (or, the rename failing,
    // left as it stood), so only a change on disk in between can refuse it.
    std::optional<GuiProjectSource> project = *first;
    bool window_up   = false;
    int  exit_status = 0;
    std::string carried_failure;
    for (;;) {
        const GuiProjectOutcome outcome =
            run_project(gui, device_config,
                        held_display_width_px, render_cache, project,
                        window_up, carried_failure, carried_notice);
        carried_failure.clear();
        // The launch's notice is the first session's alone (once per
        // process, gui_main's seeding of the grow above).
        carried_notice.clear();
        if (!outcome.reopens) {
            exit_status = outcome.exit_status;
            break;
        }
        // THE OPEN PROJECT'S DELETE, HERE AND NOWHERE ELSE
        // (AppState::reopen_deletes_project; GuiInputHandler::
        // confirm_project_delete owns the act): the old session torn down —
        // every writer into that folder ended with it, place_dropped_source's
        // inventory — and the next, another project chosen and judged at the
        // act or none, not yet resolved. A REMOVAL THAT FAILS DOES NOT STOP
        // THE NEXT SESSION: what the act chose stands as chosen — the
        // judged project opens, or the page stands with no project — so the
        // failure is one stderr line with the system's words
        // and, carried into the next session, the act's own failure notice
        // to be acknowledged, "Could not delete '<name>'" (what is left of
        // the folder lists on the projects page, or not, by the model's own
        // test).
        if (!outcome.deletes.empty()) {
            if (auto failure = remove_project_folder(
                    std::filesystem::path(device_config.projects_path),
                    outcome.deletes)) {
                std::fprintf(stderr, "warptempo_gui: %s\n", failure->c_str());
                carried_failure = "Could not delete '" + outcome.deletes + "'";
            } else {
                std::fprintf(stderr,
                             "warptempo_gui: deleted the project '%s'\n",
                             outcome.deletes.c_str());
            }
        }
        // THE OPEN PROJECT'S RENAME, HERE AND NOWHERE ELSE (architect
        // 2026-12-09; AppState::reopen_renames_project; GuiInputHandler::
        // commit_project_rename owns the act): the old session torn down —
        // every writer into that folder ended with it, place_dropped_source's
        // inventory — and the next, the same piece under its new name, not yet
        // resolved. A RENAME THAT FAILS DOES NOT STOP THE NEXT SESSION: the
        // piece opens under its OLD name, its folder standing as it stood, the
        // failure one stderr line with the system's words and, carried into
        // the next session, one failure notice to be acknowledged, "Could not
        // rename '<old name>'" (the delete's shape). `last_project` follows by
        // the open's own write (run_project's load tail), the name the folder
        // then carries.
        std::string reopen = outcome.reopen;
        if (!outcome.renames.empty()) {
            if (auto failure = rename_project_folder(
                    std::filesystem::path(device_config.projects_path),
                    outcome.renames, outcome.reopen)) {
                std::fprintf(stderr, "warptempo_gui: %s\n", failure->c_str());
                carried_failure = "Could not rename '" + outcome.renames + "'";
                reopen = outcome.renames;
            } else {
                std::fprintf(stderr,
                             "warptempo_gui: renamed the project '%s' to "
                             "'%s'\n",
                             outcome.renames.c_str(), outcome.reopen.c_str());
            }
        }
        // A DROP'S PLACEMENT, HERE AND NOWHERE ELSE (place_dropped_source):
        // the old session torn down, the next not yet resolved.
        if (!outcome.drop_file.empty()) {
            if (auto failure = place_dropped_source(
                    std::filesystem::path(device_config.projects_path),
                    outcome.reopen, outcome.drop_file)) {
                std::fprintf(stderr, "warptempo_gui: %s\n", failure->c_str());
                exit_status = 1;
                break;
            }
        }
        // A REOPEN THAT NAMES NO PROJECT (GuiProjectOutcome; the open
        // project's delete with no other to open): the next session is
        // built around none.
        if (reopen.empty()) {
            project.reset();
            continue;
        }
        auto next = resolve_project(
            std::filesystem::path(device_config.projects_path) / reopen);
        if (!next) {
            std::fprintf(stderr, "warptempo_gui: %s\n", next.error().c_str());
            exit_status = 1;
            break;
        }
        project = *next;
    }

    gui.shutdown();
    // Remove this process's render-cache directory.
    render_cache.shutdown();
    return exit_status;
}
