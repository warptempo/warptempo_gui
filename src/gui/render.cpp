#include "render.h"
#include "app_state.h"
#include "audio.h"
#include "canvas_sink.h"    // the canvas painters' one road (GuiCanvasSink)
#include "gui_display_context.h"
#include "gui_font.h"
#include "text_shape.h"
#include "palette_file.h"   // kGuiPaletteFill (the palette off the row)
#include "cool_edit_paint.h"   // the canvas column's painters and constants
#include "materials.h"
#include "value_format.h"
#include "warp_frame_map_view.h"

#include <android/log.h>   // start_fatal: the start's tripwires write logcat directly

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

// kFlagBottomLiftPx now lives in render.h so the strip lane geometry in
// main.cpp and the stem blit in paint_handler.cpp reference the same value.

// The playhead's reach — its cull here and main.cpp's damage box — is the
// bar's painted reach, handle_paint_reach_px (render.h's THE PLAYHEAD IS
// THE SLIDER'S HANDLE), the one extent both read.

// THE NUMERIC RUN — the derived base and its whole deviation chain — is
// warp_tempo_run (warpmarkers.h), which both flag composers below and the
// SERIALIZER share. It stood here as a private twin of the serializer's own
// loop for one day, 2026-09-18/19: what the deviation chain promises is that
// the flag says what the file holds, and one body is what makes that true
// rather than a coincidence of two.

// Flag text mirrors the canonical line's PAYLOAD (post-pipe); metadata
// (b=/e=/#) never appears in it, and neither does the iteration bracket —
// the bounds are the two cells beside the flag, each with its own editor.
// This is the ONE composer for warp flag text and it CUTS NOTHING: the flag
// editor seeds from it (enter_top_flag_edit), so a commit cannot lose what
// the store holds. What the box paints is flag_display_text below. The
// contract is at the declaration (render.h).
//
// Variants:
//   label_ref              → "a.42"
//   inherit, no def        → "pass"
//   inherit, with def      → "pass:a.42"
//   owning, no scale       → "1.23"
//   owning, with a chain   → "1.23+0.01-0.02"
//   owning, with scale     → "1.23*1.2345"
//   def, no scale          → "1.23:a.03"
//   def, with scale        → "1.23*1.2345:a.03"
std::string flag_text(const std::vector<GuiWarpMarker>& markers, int idx) {
    const auto& m = markers[idx];

    if (!m.label_ref.empty()) {
        return m.label_ref;
    }

    std::string text;
    if (m.tempo_inherits) {
        text = "pass";
    } else {
        // Serializer forms (the tempo run straight from integer cents, scale
        // min-4 padded shortest round trip) — the flag paints the stored
        // value at full precision, exactly the serializer's bytes.
        text = warp_tempo_run(m);
        if (m.tempo_scale.has_value()) {
            text += "*";
            text += format_value_double(*m.tempo_scale, 4);
        }
    }
    if (!m.label_def.empty()) {
        text += ":";
        text += m.label_def;
    }
    return text;
}

// THE PAINTED FORM (architect 2026-09-19). The contract — what is cut, what
// never is, and why the flag pass reads this and the flag editor its uncut
// sibling — is at the declaration (render.h). The scale is the only cut, and
// the truncation marker says so; with no scale there is nothing to cut and
// the whole payload paints, label definition included.
std::string flag_display_text(const std::vector<GuiWarpMarker>& markers,
                              int idx) {
    const auto& m = markers[idx];

    if (!m.label_ref.empty()) {
        return m.label_ref;
    }

    std::string text = m.tempo_inherits ? std::string("pass")
                                        : warp_tempo_run(m);
    if (!m.tempo_scale.has_value()) {
        if (!m.label_def.empty()) {
            text += ":";
            text += m.label_def;
        }
        return text;
    }
    // A scale is spelled min-4, so it is always longer than the cap and the
    // marker always follows — which is why the `||` below is not a
    // one-armed test in practice; it is there because the rule is "the marker
    // stands for whatever was cut", and a label definition is cut here too.
    const std::string scale = format_value_double(*m.tempo_scale, 4);
    text += "*";
    text += scale.substr(0, kMarkerFlagScaleGlyphs);
    if (scale.size() > kMarkerFlagScaleGlyphs || !m.label_def.empty())
        text += kMarkerLabelTruncationMarker;
    return text;
}

// (A MARK'S PAINT SAMPLE, frame_to_paint_sample, is render.h's.)


void render_background(cairo_t* cr, int x, int y, int w, int h) {
    cairo_save(cr);
    set_palette_source(cr, palette().body_face);
    cairo_rectangle(cr, x, y, w, h);
    cairo_fill(cr);
    cairo_restore(cr);
}

// THROUGH THE CANVAS SINK (2026-10-13, canvas_sink.h): the ground's rect as
// a list record. NO GRID LINES (architect 2026-11-29) AND NO HORIZONTAL
// LINE (architect 2026-12-03: no channel's center line, no line between the
// channels; render.h's NO HORIZONTAL LINE ON THE WAVEFORM): the ground is
// the waveform area's whole picture under the plate.
void render_canvas(GuiCanvasSink& sink, const GuiRect& area) {
    if (area.w <= 0 || area.h <= 0) return;
    // The ground is the `waveform_canvas` tone (THE WAVEFORM block, render.h).
    sink.rects(std::span<const GuiRect>(&area, 1), palette().waveform_canvas);
}

// -- The relief helpers (the contract at the declaration, render.h) ---------

// THE DIRECT ROAD'S CONDITIONS (the contract is at the declaration).
bool direct_pixel_target(cairo_t* cr, DirectPixelTarget& out) {
    cairo_surface_t* target = cairo_get_target(cr);
    if (cairo_status(cr) != CAIRO_STATUS_SUCCESS) return false;
    if (cairo_get_group_target(cr) != target) return false;
    if (cairo_surface_get_type(target) != CAIRO_SURFACE_TYPE_IMAGE) return false;
    if (cairo_image_surface_get_format(target) != CAIRO_FORMAT_ARGB32)
        return false;
    double ox = 0.0, oy = 0.0;
    cairo_surface_get_device_offset(target, &ox, &oy);
    double sx = 1.0, sy = 1.0;
    cairo_surface_get_device_scale(target, &sx, &sy);
    if (ox != 0.0 || oy != 0.0 || sx != 1.0 || sy != 1.0) return false;
    if (cairo_get_operator(cr) != CAIRO_OPERATOR_OVER) return false;
    cairo_matrix_t m;
    cairo_get_matrix(cr, &m);
    if (m.xx != 1.0 || m.yy != 1.0 || m.xy != 0.0 || m.yx != 0.0) return false;
    if (m.x0 != std::floor(m.x0) || m.y0 != std::floor(m.y0)) return false;
    if (std::fabs(m.x0) > 1e6 || std::fabs(m.y0) > 1e6) return false;
    const int surf_w = cairo_image_surface_get_width(target);
    const int surf_h = cairo_image_surface_get_height(target);
    out.dx = static_cast<int>(m.x0);
    out.dy = static_cast<int>(m.y0);
    out.clip.clear();
    cairo_rectangle_list_t* list = cairo_copy_clip_rectangle_list(cr);
    bool ok = list->status == CAIRO_STATUS_SUCCESS;
    for (int i = 0; ok && i < list->num_rectangles; ++i) {
        const cairo_rectangle_t& r = list->rectangles[i];
        if (r.x != std::floor(r.x) || r.y != std::floor(r.y) ||
            r.width != std::floor(r.width) ||
            r.height != std::floor(r.height)) {
            ok = false;
            break;
        }
        const double x0 = std::max(r.x + out.dx, 0.0);
        const double y0 = std::max(r.y + out.dy, 0.0);
        const double x1 = std::min(r.x + r.width + out.dx,
                                   static_cast<double>(surf_w));
        const double y1 = std::min(r.y + r.height + out.dy,
                                   static_cast<double>(surf_h));
        if (x1 > x0 && y1 > y0)
            out.clip.push_back(GuiRect{static_cast<int>(x0),
                                       static_cast<int>(y0),
                                       static_cast<int>(x1 - x0),
                                       static_cast<int>(y1 - y0)});
    }
    cairo_rectangle_list_destroy(list);
    if (!ok) return false;
    cairo_surface_flush(target);
    out.data = cairo_image_surface_get_data(target);
    out.stride = cairo_image_surface_get_stride(target);
    out.surface = target;
    return out.data != nullptr;
}

void paint_cell_rect(cairo_t* cr, const GuiRect& r, GuiColor c) {
    if (r.w <= 0 || r.h <= 0) return;
    cairo_rectangle(cr, r.x, r.y, r.w, r.h);
    set_palette_source(cr, c);
    cairo_fill(cr);
}

namespace {
// A BAR'S TIPS AS THE PLATE STORES THEM, FROM ITS TWO TIPS IN SUBROWS (the
// band's subrows [sub_lo, sub_hi), sub_lo and sub_hi its whole rows times
// kWaveformSubcells; `yt` <= `yb`): each cut to the band, rounded to the
// nearest quarter row, and THE NEVER-FADE FLOOR — the rule and its reason at
// render_waveform_columns' bar_tips below, its two callers that and
// mix_magnified_rows, so the moving picture and the resting one clip and
// floor alike.
WaveformColumnRows bar_subrows(double yt, double yb, int sub_lo, int sub_hi) {
    const double lo = static_cast<double>(sub_lo);
    const double hi = static_cast<double>(sub_hi);
    if (yt < lo) yt = lo;
    if (yb < lo) yb = lo;
    if (yt > hi) yt = hi;
    if (yb > hi) yb = hi;
    int top = static_cast<int>(std::nearbyint(yt));
    int bot = static_cast<int>(std::nearbyint(yb));
    if (bot < top + kWaveformFloorSubcells) {
        bot = top + kWaveformFloorSubcells;
        if (bot > sub_hi) {
            top = sub_hi - kWaveformFloorSubcells;
            bot = sub_hi;
        }
    }
    assert(sub_lo <= top && top + kWaveformFloorSubcells <= bot &&
           bot <= sub_hi);
    return WaveformColumnRows{top, bot};
}
} // namespace

// THE PICTURE AT A SHARE (architect 2026-12-02; the rule at the declaration,
// render.h): per bar, each tip mixed in subrows, kept on the side of the
// channel's zero its two rest tips stand on, a crossed pair met at its
// middle, then the plate's own clip, rounding and floor (bar_subrows), the
// floor of a bar whose rest tips all stand above the zero taken upward
// where growing down would cross the zero; and the inner grown from the
// channel's zero by the share, absent at s <= 0.
void mix_magnified_rows(const std::vector<WaveformColumnRows>& raw,
                        const std::vector<WaveformColumnRows>& lit,
                        double share, int y, int h,
                        std::vector<WaveformColumnRows>& out) {
    assert(raw.size() == lit.size());
    const int    sub_lo = kWaveformSubcells * y;
    const int    sub_hi = kWaveformSubcells * (y + h);
    // The channel's zero in subrows, the producer's y_center (y + h · 0.5)
    // on the 4x grid: exact (h · 0.5 · 4 is a whole number).
    const double zero = kWaveformSubcells * (y + h * 0.5);
    const int    zero_row = static_cast<int>(zero);
    const auto tip = [&](int r, int l) {
        const double a = static_cast<double>(r);
        const double b = static_cast<double>(l);
        const double v = a + (b - a) * share;
        if (a <= zero && b <= zero) return std::min(v, zero);
        if (a >= zero && b >= zero) return std::max(v, zero);
        return v;
    };
    out.resize(raw.size());
    for (std::size_t j = 0; j < raw.size(); ++j) {
        double yt = tip(raw[j].top, lit[j].top);
        double yb = tip(raw[j].bot, lit[j].bot);
        if (yt > yb) yt = yb = 0.5 * (yt + yb);
        WaveformColumnRows r = bar_subrows(yt, yb, sub_lo, sub_hi);
        // THE FLOOR ON THE REST SIDE: bar_subrows grows a thin bar downward
        // from its top, the rest pictures' own rule, which carries a bar
        // under the zero away from it but can carry a bar above the zero
        // across it — both tips clamped onto the zero (the dip under s = 0,
        // the overshoot past 1 where the lit bar is the nearer the zero), or
        // a crossed pair met within a floor of it. A bar whose rest tips all
        // stand above the zero (both bottoms at most the zero, the tops then
        // too) ends on the zero instead and takes its floor upward. Its
        // mixed tips, clamped, round to at most the zero (an integer), so
        // only the floor can carry its bottom past it, and the band's half
        // height (2h subrows) leaves the floor's room above the zero. A bar
        // whose rest tips straddle the zero keeps the producer's floor. The
        // rest pictures are never mixed (s = 0 and 1 are the producer's own
        // rows, render_waveform_to_plate_columns), so this arm never touches
        // them.
        if (raw[j].bot <= zero_row && lit[j].bot <= zero_row &&
            r.bot > zero_row) {
            r.bot = zero_row;
            r.top = zero_row - kWaveformFloorSubcells;
        }
        assert(sub_lo <= r.top && r.top + kWaveformFloorSubcells <= r.bot &&
               r.bot <= sub_hi);
        // THE INNER, GROWN FROM THE ZERO (the rule at the declaration): absent
        // at s <= 0 and where the lit row holds none; else each lit inner tip
        // at s of its way from the zero — on its own side of the zero, since
        // s > 0 — then bar_subrows and the floor on the lit inner's side.
        // Read from `lit` alone, so `out` aliasing `raw` changes nothing.
        r.i_top = 0;
        r.i_bot = 0;
        const WaveformColumnRows& l = lit[j];
        if (share > 0.0 && l.i_bot > l.i_top) {
            const double it =
                zero + (static_cast<double>(l.i_top) - zero) * share;
            const double ib =
                zero + (static_cast<double>(l.i_bot) - zero) * share;
            const WaveformColumnRows c = bar_subrows(it, ib, sub_lo, sub_hi);
            int ct = c.top;
            int cb = c.bot;
            if (l.i_bot <= zero_row && cb > zero_row) {
                cb = zero_row;
                ct = zero_row - kWaveformFloorSubcells;
            }
            assert(sub_lo <= ct && ct + kWaveformFloorSubcells <= cb &&
                   cb <= sub_hi);
            r.i_top = ct;
            r.i_bot = cb;
        }
        out[j] = r;
    }
}

// THE COLUMN BOUNDS (2026-10-13; the contract is at the declaration, render.h):
// the plate's render, its product the quarter-row tips the GL canvas's plate
// rasterizes (waveform_cache.cpp's render_waveform_to_plate_columns;
// gl_canvas.cpp's kListFragmentShader).
bool render_waveform_columns(GuiRect area,
                             int col0,
                             const GuiAudio& audio,
                             int channel,
                             const WaveformBasis& basis,
                             const WaveformGainCurve* gain_or_null,
                             int plate_w,
                             int plate_h,
                             const std::vector<WarpFrameMapSegment>* warp_frame_map,
                             WaveformBandColumns& out) {
    if (area.w <= 0 || area.h <= 2) return false;
    if (basis.full_width <= 0) return false;
    // The lattice step must be numeric and positive; a degenerate zoom refuses
    // here.
    if (!(basis.spp > 0.0)) return false;

    const int num_levels = audio.num_levels();
    if (num_levels <= 0) return false;
    if (plate_w <= 0 || plate_h <= 0) return false;

    // THE BASIS'S LATTICE (see WaveformBasis: the plate's caller hands THE
    // BAR BASIS, the frame-0 lattice of step b, its start the left edge of
    // the call's first bar — the first stored bar's, or with the kept bars
    // the first a kept row lacks — architect 2026-11-14; 2026-11-15).
    // Recover the start's
    // lattice index on ITS OWN LATTICE, of origin basis.origin, with the SAME
    // expression clamp_viewport_start uses to snap a viewport onto its own
    // (nearest_viewport_grid_point), so a start on the lattice round-trips
    // exactly. Columns are then indexed globally from k0, which is what makes
    // a pan a pure index shift — a column's frames depend on the origin and
    // k0+c and nothing else, never on which window drew it.
    const double samples_per_pixel = basis.spp;
    double k0d = std::nearbyint(
        static_cast<double>(basis.vp_start - basis.origin) /
        samples_per_pixel);
    if (!(k0d >= 0.0)) k0d = 0.0;          // also rejects NaN
    const long long k0 = static_cast<long long>(k0d);

    // PYRAMID LEVEL IS CHOSEN PER COLUMN, from that column's own mapped SOURCE
    // width, through the one level-choosing owner (GuiAudio::level_for_span —
    // the stride ladder lives there and nothing here knows it).
    //
    // Source view: the mapped width is the basis spp for EVERY column — one
    // uniform value, so per-column selection provably yields the identical
    // level throughout and this is not a behavior change (only the denser
    // ladder is). It is passed as the exact spp rather than a per-column
    // rounded span precisely so that invariance holds by construction and
    // cannot wobble across a stride threshold on a rounding tie.
    //
    // Target view: the width is the column's TRUE local mapped span (g1 - g0),
    // which is what the read actually costs. The old single pick came from the
    // viewport-wide TARGET-domain spp while the reads are source-domain, and
    // the legal local slope reaches 16x (tempo 4 * marker scale 2 * settings
    // scale 2) — so a tempo-compressed column could read a far finer level than
    // its span warranted, up to hundreds of samples in one column. Selecting
    // from the column's own span restores the intended per-column bound (at
    // most 4 + 6(L-1) pairs and 30 raw samples at ladder level L, or at most
    // 16 raw samples below the finest stride, unconditionally — the statement
    // and its proof live at GuiAudio::level_for_span).
    //
    // The level is a COST choice only (architect 2026-10-30): get_peak_range
    // reads the exact extrema of [s0, s1) at every level, so where the map
    // slope crosses a stride threshold and adjacent target-view columns read
    // different levels, the picture shows no seam, and a zoom across a rung
    // changes nothing but the read's cost.
    const auto level_for_column = [&](double src_width) {
        return audio.level_for_span(warp_frame_map ? src_width
                                                   : samples_per_pixel);
    };

    const double y_center = area.y + area.h * 0.5;
    const double half_h   = area.h * 0.5;

    // THE VISUAL MAGNIFICATION, a function of source time, its scale
    // constant over a WORKING COLUMN: the column's OUTER scale is the derived
    // curve's gain at the column's centre frame, its INNER scale the
    // compressor's scale times the foreground gain's half at the same frame
    // (folded together at the derivation), both times the column's own
    // expander multiplier (waveform_column_scales). The contract (the two
    // bars' roles and tones, THE EXACT FORM: a bar the hull of its working
    // columns' magnified samples) is at this function's declaration; the
    // arithmetic is one multiply and ONE clamp per tip a piece.
    // IT SCALES PIXELS ONLY — nothing this function touches is audio.
    const auto magnified_tip = [](double raw, double scale) {
        double v = raw * scale;
        if (v < -1.0) v = -1.0;
        if (v >  1.0) v =  1.0;
        return v;
    };

    // A column is ITS TWO TIPS IN QUARTER ROWS (architect 2026-10-30; the
    // rule is at this function's declaration): its tips quantized to the 4x
    // grid — dark, its own raw min/max interval; lit, each of its two bars
    // the hull of its magnified samples over its span (THE EXACT FORM) — the
    // bar the subrows [T, B − 1], which the
    // GPU fills in full ink as the shape's core, joins to its neighbors by
    // the contour through the column centers, grows by the grow drawn
    // (render.h's THE GROW) and rasterizes at exact coverage (with the lamp lit, the outer
    // bar's, the one wave, its ink the core's tone inside the inner bar's
    // band, on the GPU). This
    // function reads no neighbor and holds no interior: every column is its
    // own tips, so a column's tips are a pure function of its own span and
    // the picture a pure function of the plate's tips.
    //
    // THE ANTIALIASING RETURNED 2026-10-30 IN ANOTHER FORM — exact coverage
    // on the GPU from these tips; what the 2026-08-01 deletion took (the Wu
    // tip polylines, their max-coverage compositing, the fractional boundary
    // rows, the coverage table, the edge halos) stays in git and in
    // docs/engineering/waveform_antialiasing_retired.md, none of it here.
    //
    // THE NEVER-FADE FLOOR IS A QUARTER ROW (bar_tips, below;
    // kWaveformFloorSubcells, render.h): an interval under a quarter row
    // takes one subrow, which the GPU's grow (the disc dilation by the
    // grow drawn, four subcells at density 2.0) makes a
    // line of — 1 +
    // 2 · GROW subrows, at the default nine: nonzero coverage over three
    // device rows, two and a quarter device px of summed coverage (36 of 16
    // subcells) whichever quarter-row phase the tip has (the numbers' owner
    // kWaveformFloorSubcells, render.h) — so flat or silent material draws a
    // soft hairline instead of fading out.

    // Row bounds: this channel's band, intersected with the plate.
    int y_lo = area.y;
    int y_hi = area.y + area.h;          // exclusive
    if (y_lo < 0)       y_lo = 0;
    if (y_hi > plate_h) y_hi = plate_h;
    if (y_hi <= y_lo) return false;

    // COLUMNS THIS CALL OWNS, both ends clamped into [0, plate_w) here, once:
    // the bounds name no column outside them, so a partial render, if one is
    // ever reintroduced, cannot bleed into a neighbour's columns.
    int col_lo = area.x;
    int col_hi = area.x + area.w;
    if (col_lo < 0)       col_lo = 0;
    if (col_hi > plate_w) col_hi = plate_w;
    if (col_hi <= col_lo) return false;

    // Global column c's display-domain edge, AS THE LATTICE POINT ITSELF:
    // g(k0+c) = origin + nearbyint((k0+c)*spp), bit-for-bit the integer
    // the chokepoint's snap produces (origin + viewport_grid_point(k0+c, q);
    // the origin a whole frame, added after the rounding, so the edge stays
    // integral). THE QUANTIZE LIVES HERE,
    // once, so every consumer — the loop and the carried-endpoint chain —
    // receives the same already-rounded lattice point and BOTH VIEWS
    // consume the identical integer. Rounding here rather than downstream is
    // what makes the target-view path honest: to_source's size_t cast
    // truncates, so a raw product handed to it would map floor((k0+c)*spp) —
    // a frame below g(k0+c) whenever the fraction rounds up, off the lattice
    // this contract declares.
    const auto edge_at = [&](long long c) {
        return static_cast<double>(basis.origin) +
               std::nearbyint(static_cast<double>(k0 + c) * samples_per_pixel);
    };
    // Display-domain lattice point -> source frame. `f` arrives INTEGRAL from
    // edge_at, so the size_t cast below is exact, not a second quantization.
    // Source view is the identity: the value is already g(k0+c), and the
    // caller's nearbyint on it is idempotent. Target view maps exactly that same
    // g(k0+c) through the warp_frame_map, so the pyramid read lands at the
    // matching authored audio. Negative display positions clamp at 0 (the map
    // takes an unsigned frame); callers treat a wholly-left-of-zero span as
    // empty rather than relying on this clamp.
    const auto to_source = [&](double f) {
        return warp_frame_map
                   ? map_target_to_source(
                         static_cast<size_t>(f < 0.0 ? 0.0 : f), *warp_frame_map)
                   : f;
    };

    // THE RUNNING LEFT EDGE in SOURCE frames, and the carried-endpoint chain it
    // serves: column i's left edge IS column i-1's right edge, so each edge is
    // translated through the map once rather than twice. It seeds at the FIRST
    // DRAWN column's own left edge.
    double g_prev = to_source(edge_at(static_cast<long long>(col0)));

    // THE BAR'S TIPS IN QUARTER ROWS (architect 2026-10-30). The column's
    // tips — its maximum -> top tip, its minimum -> bottom tip, in float rows
    // — are clamped to this channel's rows BEFORE any subrow is derived, so a
    // clipped interval cannot address outside the band; then each is
    // quantized to the nearest quarter row, T = nearbyint(4 · top) and B =
    // nearbyint(4 · bottom), and the bar is the subrows [T, B − 1] (the
    // center rule: subrow k's center k + 0.5 lies in [T, B] iff T <= k <=
    // B − 1). The band's subrows are [4 · y_lo, 4 · y_hi), and both tips land
    // in [4 · y_lo, 4 · y_hi] exactly (the clamps' ends are whole rows). THE
    // NEVER-FADE FLOOR IS A QUARTER ROW (kWaveformFloorSubcells = 1,
    // render.h; the reason there): an interval under a quarter row has
    // B == T and an empty bar — digital silence at the zero row is the
    // archetype — and TAKES ONE SUBROW, B = T + 1, T pulled down one where it
    // sat on the band's last edge (T == 4 · y_hi) so the subrow lies inside
    // the band; the GPU's grow then makes a line of it (1 + 2 · GROW
    // subrows at any tip phase; the numbers at kWaveformFloorSubcells,
    // render.h).
    // Nothing can fade out or vanish, and it holds for both bars AT BOTH LANE
    // EDGES: a bar clamped whole to the top edge is the band's first subrow,
    // one clamped whole to the bottom edge (both tips at -1) its last. The
    // floor is needed because an interval under a quarter row holds no
    // subrow center and would otherwise rasterize to nothing; the contour
    // needs none, since it only ever joins two bars that exist. The bar
    // is never empty: the column's minimum is at most its maximum and a
    // tip's scale is nonnegative (zero for a silent column, whose tips are
    // then both 0 and take the floor alone: a height independent of the
    // gain), so tip_min <= tip_max, yt <= yb, the clamps and nearbyint are
    // nondecreasing, and the floor keeps B >= T + kWaveformFloorSubcells.
    // One owner for both bars and both lamps, so the outer and the inner
    // cannot disagree about the geometry; a present inner is told from the
    // absent one by B > T alone (WaveformColumnRows).
    struct BarTips {
        int top;
        int bot;   // exclusive: the bar's subrows are [top, bot − 1]
    };
    const int sub_lo = kWaveformSubcells * y_lo;
    const int sub_hi = kWaveformSubcells * y_hi;   // exclusive
    // The clip, the rounding and the floor are bar_subrows' (above), the one
    // body the moving picture's mix shares; the clip to the band's whole
    // rows is the same cut in subrows (a whole row times kWaveformSubcells
    // is exact), and the tip's product by kWaveformSubcells, a power of two,
    // is exact too, so the rows come out as the cut in rows gave them.
    const auto bar_tips = [&](double tip_min, double tip_max) {
        const double yt = y_center - tip_max * half_h;
        const double yb = y_center - tip_min * half_h;
        const WaveformColumnRows r = bar_subrows(
            yt * kWaveformSubcells, yb * kWaveformSubcells, sub_lo, sub_hi);
        return BarTips{r.top, r.bot};
    };

    // THE BARS' TIPS, one per column of this call: the dark bar or the lit
    // outer in `outer_tips`, the lit inner in `inner_tips`. The one caller
    // renders a whole row of bars on its basis — the plate's, or with the
    // kept bars the bars a kept row lacks (WaveformKeptBars, render.h;
    // architect 2026-11-15) — so this call's columns ARE its row;
    // the neighbors a column's picture reads are the GPU's business.
    std::vector<BarTips> outer_tips(static_cast<size_t>(area.w));
    std::vector<BarTips> inner_tips;
    if (gain_or_null) inner_tips.resize(static_cast<size_t>(area.w));

    for (int i = 0; i < area.w; i++) {
        const long long c  = static_cast<long long>(col0) + i;
        const double    f1 = edge_at(c + 1);
        const double    g0 = g_prev;
        const double    g1 = to_source(f1);

        const long long s0 = static_cast<long long>(std::nearbyint(g0));
        long long       s1 = static_cast<long long>(std::nearbyint(g1));
        if (s1 <= s0) s1 = s0 + 1;

        // LIT: THE EXACT FORM (architect 2026-11-15; the definition
        // and the pieces at this function's declaration): the bar's tips are
        // the least and the greatest magnified sample over [s0, s1) clamped
        // to the source, each working column at its own two scales
        // (waveform_column_scales: THE OUTER the gain at the column's centre
        // times its expander multiplier, THE INNER the inner scale — the
        // compressor's times the foreground gain's half — at the same centre
        // times the same multiplier). A bar inside one working column is the
        // full span's one read times that column's scales; across several, a
        // partial column at either end is a piece read directly (at the level
        // of its own width, a cost choice as every level is) at its column's
        // scales and every whole column between is ONE QUERY of THE LIT
        // SUMMARY, the tips the pieces' hull; the full span is not read.
        // Each tip is clamped to the
        // sample domain [-1, 1] BEFORE it becomes rows: the clamp is what
        // makes a magnified forte clip flat against the lane's edges instead
        // of running off into row arithmetic (the inner's scale, c x 1/2, is
        // at most 1/2, so its clamp is a no-op kept for the one shape). A
        // PICTURE gain: the samples themselves are untouched, here and
        // everywhere.
        // DARK: the full span's one read, the raw bar at scale 1.0, where the
        // clamp is a no-op (raw peaks already rest in range).
        if (gain_or_null) {
            const WaveformGainCurve& curve = *gain_or_null;
            const int64_t col   = curve.column_frames;
            const int64_t total = audio.total_frames();
            // A curve with no column is a zero-frame source's, which never
            // reaches here (num_levels() is 0 there, refused above).
            assert(col >= 1);
            const int64_t a = std::max<int64_t>(s0, 0);
            const int64_t b = std::min<int64_t>(s1, total);
            double olo = 0.0, ohi = 0.0, ilo = 0.0, ihi = 0.0;
            if (a < b) {
                const int64_t ka = a / col;
                const int64_t kb = (b - 1) / col;
                if (ka == kb) {
                    const int  level = level_for_column(g1 - g0);
                    const auto mm = audio.get_peak_range(channel, level, s0, s1);
                    const WaveformColumnScales sc = waveform_column_scales(curve, ka);
                    olo = magnified_tip(mm.first,  sc.outer);
                    ohi = magnified_tip(mm.second, sc.outer);
                    ilo = magnified_tip(mm.first,  sc.inner);
                    ihi = magnified_tip(mm.second, sc.inner);
                } else {
                    olo = ilo =  std::numeric_limits<double>::infinity();
                    ohi = ihi = -std::numeric_limits<double>::infinity();
                    const auto piece = [&](int64_t p0, int64_t p1, int64_t k) {
                        const auto pm = audio.get_peak_range(
                            channel, audio.level_for_span(static_cast<double>(p1 - p0)),
                            p0, p1);
                        const WaveformColumnScales sc = waveform_column_scales(curve, k);
                        olo = std::min(olo, magnified_tip(pm.first,  sc.outer));
                        ohi = std::max(ohi, magnified_tip(pm.second, sc.outer));
                        ilo = std::min(ilo, magnified_tip(pm.first,  sc.inner));
                        ihi = std::max(ihi, magnified_tip(pm.second, sc.inner));
                    };
                    int64_t wa = ka;
                    int64_t wb = kb;
                    if (a != ka * col) {
                        piece(a, (ka + 1) * col, ka);
                        wa = ka + 1;
                    }
                    if (b != std::min((kb + 1) * col, total)) {
                        piece(kb * col, b, kb);
                        wb = kb - 1;
                    }
                    if (wa <= wb) {
                        const WaveformLitHull h =
                            waveform_lit_summary_hull(curve, channel, wa, wb);
                        olo = std::min(olo, h.outer_min);
                        ohi = std::max(ohi, h.outer_max);
                        ilo = std::min(ilo, h.inner_min);
                        ihi = std::max(ihi, h.inner_max);
                    }
                }
            }
            outer_tips[static_cast<size_t>(i)] = bar_tips(olo, ohi);
            inner_tips[static_cast<size_t>(i)] = bar_tips(ilo, ihi);
        } else {
            const int  level = level_for_column(g1 - g0);
            const auto mm = audio.get_peak_range(channel, level, s0, s1);
            outer_tips[static_cast<size_t>(i)] =
                bar_tips(magnified_tip(mm.first, 1.0),
                         magnified_tip(mm.second, 1.0));
        }

        g_prev = g1;
    }

    // EACH OWNED COLUMN'S TIPS (WaveformColumnRows, render.h): the outer's
    // (or the dark bar's) [top, bot) and the lit inner's [i_top, i_bot) in
    // quarter rows, the absent inner (the dark lamp's) 0, 0 — the bounds the
    // GL canvas's plate rasterizes.
    const int ncols = col_hi - col_lo;
    out.y_lo   = y_lo;
    out.y_hi   = y_hi;
    out.col_lo = col_lo;
    out.col_hi = col_hi;
    out.whole  = y_lo == area.y && y_hi == area.y + area.h &&
                 col_lo == area.x && col_hi == area.x + area.w;
    out.cols.resize(static_cast<size_t>(ncols));
    for (int x = col_lo; x < col_hi; ++x) {
        const int i = x - area.x;
        const BarTips& o = outer_tips[static_cast<size_t>(i)];
        WaveformColumnRows& cw = out.cols[static_cast<size_t>(x - col_lo)];
        cw.top   = o.top;
        cw.bot   = o.bot;
        cw.i_top = 0;
        cw.i_bot = 0;
        if (gain_or_null) {
            const BarTips& b = inner_tips[static_cast<size_t>(i)];
            cw.i_top = b.top;
            cw.i_bot = b.bot;
        }
    }
    return true;
}

namespace {
// ONE SOLID CANVAS LINE DOWN THE AREA AT ITS EXACT PLACE (architect
// 2026-11-14; the rule at render.h's waveform_line_span): the
// line's real span of columns (`span`, the caller's — the line's real
// interval cut to the area's, empty where none of it is inside) as ONE
// BLENDED RECT at 100 percent over
// the area's whole height — the cursor's, the scanner's
// and the zoom anchor's one form, one sink record; an empty span paints
// nothing (the sink's rule).
void canvas_line(GuiCanvasSink& sink, const GuiRect& area,
                 const WaveformLineSpan& span, GuiColor color) {
    sink.blended_rect(span.x0, static_cast<double>(area.y), span.x1,
                      static_cast<double>(area.y + area.h), color, 100);
}
} // namespace

void render_playhead(GuiCanvasSink& sink,
                     GuiRect area,
                     int     col,
                     double  x,
                     GuiColor color) {
    if (area.w <= 0 || area.h <= 0) return;
    // Allow partial render at file start / end: a playhead whose column has
    // clipped just past the area edge still gets here, and the line's own
    // span below decides whether any pixel lands. This keeps the playhead's
    // visual center aligned with its true frame position rather than
    // snapping it inward at the rightmost samples. THE CULL, on the whole
    // column: the bound is the bar's painted reach
    // (handle_paint_reach_px, render.h), stated in the same columns the
    // playhead's damage box takes (playhead_invalidate_rect, main.cpp) —
    // the line's own by construction (the reach is ceil(t / 2) and one, the
    // line reaching t / 2 from a place within half a px of the column, t
    // the 4-U line's scaled_px(4 U)), so it never drops a line whose real interval reaches the area — which
    // the scanner's damage stands on: its rect is the hull of the span below
    // (scanner_invalidate_rect, main.cpp), every pixel this function can
    // touch at that x.
    if (col + handle_paint_reach_px() <= 0) return;
    if (col - handle_paint_reach_px() >= area.w) return;

    // THE LINE STANDS AT THE FRAME'S EXACT PLACE (architect 2026-11-14):
    // `x` is the caller's playhead_exact_x / scanner_exact_x,
    // displayed_x_at on the plate basis — the plate's own continuous column
    // coordinate, so the line moves with the plate under a pan and a zoom
    // by the same real amount and stands where its frame lies among the
    // bars: a bar [k·b, (k+1)·b) stands over its own frames, and the line
    // is centered on its frame's boundary inside it — no rounding to a
    // lattice point stands between the line and its frame (the half-column
    // bias such a rounding carries, accepted 2026-09-02 as a coarse-zoom
    // cost, is the column's alone). THE COLUMN IS THE CULL'S AND THE
    // PLAYHEAD'S DAMAGE BOX'S:
    // `col` is the caller's playhead_pixel_x / scanner_pixel_x,
    // displayed_column_at's K − m on the same basis (architect 2026-11-06,
    // a tie TO THE RIGHT: index K owns [K − 0.5,
    // K + 0.5), the reason at displayed_column_at) — the column the lane's
    // bar's cull and the playhead's damage box are built on
    // (playhead_invalidate_rect), within half a px of x; the scanner's
    // damage is built on x itself (scanner_invalidate_rect).
    // THE POINT MODEL STAYS LOAD-BEARING FOR EVERY LANDING: every
    // column→frame landing in the product rides the lattice point,
    // with the worst-case round-trip residue of the target-view landing's
    // derivation (half a source frame at the 1/16 slope floor plus three half
    // target frames, 9.5 / q px at the deepest zoom's q, half the working
    // column): 0.413 px on the tablet (q = 23), and under half a pixel at
    // every waveform width, the
    // deepest-zoom floor holding q >= 20 (0.475 px; kDeepestZoomMinFramesPerPx,
    // app_state.h). Reading the bar as [g(c) − spp/2, g(c) + spp/2) is the
    // alternative that was declined.

    // The waveform_line_px()-wide line (render.h), centered on its frame's
    // exact place, paints whenever any of its real interval is inside the
    // area, cut at both edges (waveform_line_span; architect 2026-11-15,
    // the no-grid rule), so it never leaks into an adjacent region, over
    // whatever it crosses — waveform ink included. THE CANVAS'S WHOLE
    // HEIGHT: solid, the scanner and the resting cursor alike (2026-11-04),
    // one blended rect.
    canvas_line(sink, area, waveform_line_span(area.x, area.w, x), color);
}

void render_hover_line(GuiCanvasSink& sink, GuiRect area, double x,
                       GuiColor color, int percent) {
    if (area.w <= 0 || area.h <= 0) return;
    // The line's own span (drawn where any of it is inside the strip, cut at
    // both edges), the canvas's whole height — the playhead's line's form —
    // as ONE TINT AT THE HOVER'S PERCENT, a layer over what stands there,
    // where canvas_line lays the same record at 100 (the rule at the
    // declaration).
    const WaveformLineSpan span = waveform_line_span(area.x, area.w, x);
    sink.blended_rect(span.x0, static_cast<double>(area.y), span.x1,
                      static_cast<double>(area.y + area.h), color, percent);
}

void render_trim_stem(GuiCanvasSink& sink, GuiRect area, double x,
                      GuiColor color) {
    if (area.w <= 0 || area.h <= 0) return;
    canvas_line(sink, area, waveform_line_span(area.x, area.w, x), color);
}

void render_strip_anchor_stem(GuiCanvasSink& sink, GuiRect area, double x) {
    if (area.w <= 0 || area.h <= 0) return;
    // The clamp is where the affordance lives: an anchor pushed to (or past) a
    // song edge pins to the edge column's place (the producer's clamp,
    // strip_anchor_stem_x), so the stem draws exactly there.
    // The line is waveform_line_px() wide (render.h), centered on its exact
    // place and cut at both edges (waveform_line_span), so an anchor
    // pinned to the first or the last column paints its columns inside.

    // THE ANCHOR STEM IS THE SCANNER'S TONE (architect 2026-10-09: "the zoom
    // stem and the scanner are both white, which unifies them: the
    // non-playhead stems that are related to the controls should be white"):
    // a control's line during a gesture, as the scanner is playback's, in
    // the one `scanner` tone (colorOnSurface, gui_theme.h) — the playhead
    // wears its own two tones (render.h's playhead paragraph).
    // The canvas's whole height (2026-10-09: no line crosses the row of
    // ground above the canvas).
    canvas_line(sink, area, waveform_line_span(area.x, area.w, x),
                palette().scanner);
}

// -- Trim bound geometry owners -------------------------------------------
// One place formula, one span cut, one mapping helper. See render.h for the
// full rationale (the UNIFIED displayed basis the scrim and the sweep
// highlight both read, trim_scrim_columns; the quantized-span denominator).

TrimBoundColumn trim_bound_column(double displayed_ms,
                                  long long vp_start, long long vp_end,
                                  long long lattice_origin, int wave_w) {
    TrimBoundColumn out;
    out.ms = displayed_ms;
    // The painters' q, given back by the span over wave_w
    // (recovered_painter_spp, warp_frame_map_view.h: vp_end is
    // vp_start + nearbyint(wave_w·q), and the recovery is q exactly).
    const double samples_per_pixel =
        recovered_painter_spp(static_cast<int64_t>(vp_end - vp_start), wave_w);
    // THE EXACT PLACE on the caller's UNIFIED displayed basis (this file's
    // header block above): displayed_x_at, warp_frame_map_view.h.
    out.x = displayed_x_at(displayed_ms, static_cast<double>(vp_start),
                           samples_per_pixel, lattice_origin);
    return out;
}

TrimSpanColumns trim_span_columns(const TrimBoundColumn& begin,
                                  const TrimBoundColumn& end, int wave_w) {
    // Contract at the declaration: the bounds' exact places, the end's one
    // px past its own, cut to the effective width.
    TrimSpanColumns s;
    s.lo = std::max(begin.x, 0.0);
    s.hi = std::min(end.x + 1.0, static_cast<double>(wave_w));
    return s;
}

double displayed_trim_ms(int64_t frame,
                         const std::vector<WarpFrameMapSegment>* map) {
    double ms = static_cast<double>(frame);
    if (map && !map->empty()) {
        const double q = static_cast<double>(frame < 0 ? 0 : frame);
        ms = std::nearbyint(map_source_to_target(q, *map));
    }
    return ms;
}

// THE STRIKE'S BAR OVER ONE STRUCK RUN — the contract and its reader are
// at the declaration (render.h): stock's strike band over the run's
// baseline, across the run's advance, nothing rounded.
GuiRectF struck_run_bar(const GuiFont& font, double x, double width_px,
                        double baseline) {
    const GuiStrikeBand band = gui_font_strike_band(font);
    return GuiRectF{x, baseline + band.dy, width_px, band.h};
}

namespace {

// THE WAVEFORM'S COLUMNS ARE THE MARKER LANE'S CLIP (architect 2026-09-26):
// every flag box and every hit rect either publishes
// is confined to window x in [x0, x0 + w) — the columns the waveform paints,
// the surface's whole width, the canvas standing edge to edge (2026-11-19)
// — so a flag running past the last column is cut off at it. These two
// are the one spelling of
// that clip: the paint clip each painter sets before it draws (vertically the
// band it paints in, unchanged) and the hit rect's matching trim, so the claim
// is the painted rect clipped the same way — strictly as painted. A rect the
// clip empties publishes nothing (the callers test the answer).
void clip_to_waveform_columns(cairo_t* cr, int x0, int w, int band_y,
                              int band_h) {
    cairo_rectangle(cr, static_cast<double>(x0), static_cast<double>(band_y),
                    static_cast<double>(w > 0 ? w : 0),
                    static_cast<double>(band_h));
    cairo_clip(cr);
}
// Trims r's horizontal extent to [x0, x0 + w); true iff anything is left. The
// two cell boundaries are left where the painter put them: a boundary past
// the clip simply has no visible pixel beside it, and one left of it reads as
// the box the visible part belongs to, which is what the walk
// (hit_test_flag_cell) needs.
bool clip_hit_rect_to_waveform_columns(FlagHitRect& r, int x0, int w) {
    const double lo = std::max(r.x, static_cast<double>(x0));
    const double hi = std::min(r.x + r.w, static_cast<double>(x0 + w));
    if (hi <= lo) return false;
    r.x = lo;
    r.w = hi - lo;
    return true;
}

// THE FLAGS' CULL ON A PLACE, ONE BOUND FOR BOTH ITS READERS (the iterator
// below and render_flag_boxes_impl's second admission of a moving flag):
// a flag whose place stands at the exact x `x` (device px from the
// waveform's first column), at the column `col`, may touch the columns
// [0, w) iff its box can reach in from the left — x past −cull_width_px,
// the caller's width bound — and ITS LEFT EDGE can reach in at the right
// border, col less the reach (the half stem rounded up and one column for
// the place's half px; the cull note in the iterator) short of w.
int flag_cull_reach_px() {
    return static_cast<int>(std::ceil(flag_left_of_mark_px())) + 1;
}
bool flag_place_admitted(double x, int col, int w, double cull_width_px) {
    return x > -cull_width_px && col - flag_cull_reach_px() < w;
}

// Shared flag iteration used by render_flags, its phase-reset analogue and
// the `h` view's diff lane. Invokes `emit(i, exact_x)` for EVERY
// visible marker IN STORE ORDER; the flag painter collects them and orders
// them by place itself (lay_flags lays them left to right, render.h's A
// MARKER IS A FLAG).
//
// THE PAINT/HIT INVARIANT. `exact_x` — THE MARKER'S EXACT PLACE (architect
// 2026-11-14; the labels and the published rects on it too, the no-grid
// rule, 2026-11-15: displayed_x_at, device px from the
// waveform's first column) — is computed ONCE here: the flag's left edge
// (less half the stem) and the label's anchor. The painter draws from it
// and the hit rects are published from it, so the two are one number by
// construction. The
// marker's COLUMN is this iterator's own, for its cull alone.
template <typename MarkerVec, typename Emit>
void iterate_visible_flags_impl(
    int waveform_width,
    const MarkerVec& markers,
    long long viewport_start_sample,
    long long viewport_end_sample,
    long long viewport_lattice_origin,
    const std::vector<WarpFrameMapSegment>* warp_frame_map,
    const DragOverlay* drag_overlay,
    // The LEFT cull's width bound in pixels — how far left of the viewport a
    // flag may open and still reach into it. A caller-supplied number rather
    // than a derivation here because the callers do not share one width
    // family: the marker columns pass marker_flag_max_width_px(iteration_on),
    // a constant bound the display composers' own grammars guarantee, while
    // the history mode's diff lane composes its labels whole and derives its
    // bound from the commit's own longest label. A bound over-admits a
    // handful of offscreen items per frame and never drops a visible one, so
    // the only requirement is that it not UNDER-state.
    double cull_width_px,
    Emit&& emit,
    // THE WALL ON THE RIGHT (lay_flags' crowding): the exact place of the
    // nearest marker past the right cull, +infinity where none stands.
    double& right_wall_x) {
    right_wall_x = std::numeric_limits<double>::infinity();
    // Map columns at the painters' q, given back by the span over the
    // EFFECTIVE waveform width (recovered_painter_spp,
    // warp_frame_map_view.h), never over the surface's own full width, so a
    // flag stands on the very q the plate's bars and the playhead's line
    // are placed at, at every window width.
    const double samples_per_pixel = recovered_painter_spp(
        static_cast<int64_t>(viewport_end_sample - viewport_start_sample),
        waveform_width);
    if (samples_per_pixel <= 0.0) return;

    // THE CULL IS ASYMMETRIC BECAUSE THE FLAG IS. A flag runs RIGHTWARD from
    // its place, so a marker to the LEFT of the viewport can still reach
    // into it (by up to a full flag's width) while a marker right of the
    // last column reaches in by HALF THE STEM alone, the flag's left edge
    // (render.h's flag_left_of_mark_px). The left margin is a width BOUND
    // rather than the real width, which is not known until the label is
    // shaped; the caller supplies it (see cull_width_px above).
    //
    // THE RIGHT CULL IS THE FLAG'S LEFT EDGE (architect 2026-09-26, the
    // painted extent): a marker is admitted iff its flag's left edge can
    // touch the waveform's columns [0, w) — col − reach < w, `reach` the
    // half stem rounded up and one column for the place's half px — so a
    // marker just past the last column paints its flag's left part ALONE on
    // the last columns. AND THE NEAREST MARKER PAST THAT CULL IS THE WALL
    // (`right_wall_x`; architect 2026-12-03, the crowding): a flag on screen
    // whose next neighbor stands off the right edge is still laid against
    // that neighbor (lay_flags), so its cut and its label's ellipsis are the
    // ones a wider screen would show — the walk reads every marker's place
    // anyway, and the wall is the least of those it does not admit there.
    // Every caller clips its paint and its hit rect to [0, w), so nothing
    // paints past w. source_frame_off_right_edge
    // (warp_frame_map_view.h) still refuses AUTHORING there — a flag's left
    // part is not the marker's column. The column is displayed_column_at's
    // — the refusal's own rounding over the same q — so the cull and the
    // refusal cannot disagree on one basis. The sample compare below is only
    // a PREFILTER (it keeps the int cast bounded), set one column wider than
    // the reach so it never drops a marker the column test would admit.
    // THE CULLS ARE WIDER THAN THE PLAYHEAD'S LINE: the line reaches t / 2
    // from its place (t = waveform_line_px, scaled_px(4 U)) and a place
    // lies within half a px of its column, so a line that touches the
    // columns has its column within t / 2 + 1 of them — inside the reach on
    // the right and inside the flag's width bound on the left (never under
    // the flag's two pads) — and no cull here drops a flag under the
    // playhead whose line shows, so the line never loses its stem's tone at
    // an edge (paint_cues' stem record).
    const int reach = flag_cull_reach_px();
    const double cull_lo = static_cast<double>(viewport_start_sample) -
                           cull_width_px * samples_per_pixel;
    const double cull_hi =
        static_cast<double>(viewport_end_sample) +
        static_cast<double>(reach + 1) * samples_per_pixel;
    for (size_t i = 0; i < markers.size(); ++i) {
        const auto& m = markers[i];
        const double eff_time = drag_overlay
            ? drag_overlay->effective_time(
                  static_cast<int>(i), m.time_frame)
            : m.time_frame;
        const double ms =
            frame_to_paint_sample(eff_time, warp_frame_map);
        if (ms < cull_lo) continue;
        const double exact_x = displayed_x_at(
            ms, static_cast<double>(viewport_start_sample), samples_per_pixel,
            viewport_lattice_origin);
        if (ms >= cull_hi) {   // prefilter — see the cull note above
            right_wall_x = std::min(right_wall_x, exact_x);
            continue;
        }
        const int col = displayed_column_at(
            ms, static_cast<double>(viewport_start_sample), samples_per_pixel,
            viewport_lattice_origin);
        // The cull — the note above: the flag's left edge is col − reach
        // (flag_cull_reach_px, the one bound flag_place_admitted states; its
        // left side is the prefilter's cull_lo, the same bound in samples).
        if (col - reach >= waveform_width) {
            right_wall_x = std::min(right_wall_x, exact_x);
            continue;
        }

        emit(static_cast<int>(i), exact_x);
    }
}

// (NO LABEL CAP IS SHARED ACROSS THE COLUMNS, 2026-09-19: a tempo can
// carry a chain, and cutting by a byte count would eat the very terms the
// feature exists to show. The cut lives inside the one composer that
// knows what it is cutting, flag_display_text above, and the phase-reset
// column's label — a five-byte token — reaches the pass whole.)

// The two bound cells an eligible flag paints while iteration mode is on, or
// nothing. The lambda form each column hands render_flag_boxes_impl answers
// this — the warp column through warp_iter_cells and the phase-reset column
// through phase_iter_cells (2026-09-09) — and the two differ in their
// COMPOSER alone, cents against hops.
struct IterCellText {
    bool        present = false;
    // IS THIS MARKER A TIE FOLLOWER (architect 2026-09-19) — one of several
    // markers the sweep treats as ONE AXIS, and not the tie's leader. Its two
    // cells show THE LEADER'S bracket (the strings below are composed off the
    // governing marker, so tied members cannot disagree) and paint GREYED,
    // wearing the palette's DISABLED blend because the cell is not this
    // marker's to author. It is an ordinary content input like the strings and
    // reaches the painter the same way; the flag cache needs no field for it,
    // the tie living in the store whose GENERATION the fingerprint already
    // carries.
    bool        follower = false;
    std::string lower;
    std::string upper;
};

// The cells of warp marker `i` under `iteration_on` — the ONE spelling of
// "which flags paint cells" (iter_popup_eligible_marker, the sweep's own
// eligibility) and of what they say (format_iter_bound_cell), read by the
// warp column's flag pass.
//
// `iteration_on && iter_popup_eligible_marker` IS marker_paints_iter_cells
// (app_state.h) spelled across this painter's parameter boundary: the value
// drag asks that predicate whether a marker has bound cells to step, and
// the two readings compose the same two owners — the caller's one
// iteration_column_lit read (waveform_cache.cpp, over the column this pass
// paints) and the eligibility predicate below. This body cannot call it
// because the flag painter takes no AppState at all, every content input
// arriving as an explicit argument that the flag cache fingerprints.
static IterCellText warp_iter_cells(const std::vector<GuiWarpMarker>& markers,
                                    int i, bool iteration_on) {
    IterCellText c;
    if (!iteration_on || !iter_popup_eligible_marker(markers, i)) return c;
    // THE BRACKET IS THE GOVERNING MARKER'S (iter_bracket_governor,
    // warpmarkers.h): its own for an untied marker or a tie's leader, THE
    // LEADER'S for a follower — one owner, so the cells and
    // every act that reads a bound name the same bracket.
    const GuiWarpMarker& m = iter_bracket_governor(markers, i);
    c.present  = true;
    c.follower = marker_is_tie_follower(markers, i);
    c.lower    = format_iter_bound_cell(m, MarkerCell::Lower);
    c.upper    = format_iter_bound_cell(m, MarkerCell::Upper);
    return c;
}

// The cells of phase reset `i` under `iteration_on` — warp_iter_cells' twin
// (2026-09-09), off this column's own eligibility
// (phase_reset_iter_eligible_marker, phaseresetmarkers.h: every reset is a
// carrier, so the verdict is the disabled bit) and its own composer
// (format_phase_iter_bound_cell — the signed integer hop, `+0` for a blank
// bracket), read by the phase-reset column's flag pass. Its composition is
// marker_paints_iter_cells' on this column, and the note at its twin above
// covers why the painter spells it rather than calling it.
static IterCellText phase_iter_cells(
    const std::vector<GuiPhaseResetMarker>& phase_resets, int i,
    bool iteration_on) {
    IterCellText c;
    if (!iteration_on || !phase_reset_iter_eligible_marker(phase_resets, i))
        return c;
    // The governing reset's hops, the warp body's own rule on this column
    // (phase_iter_bracket_governor, phaseresetmarkers.h).
    const GuiPhaseResetMarker& m = phase_iter_bracket_governor(phase_resets, i);
    c.present  = true;
    c.follower = marker_is_tie_follower(phase_resets, i);
    c.lower    = format_phase_iter_bound_cell(m, MarkerCell::Lower);
    c.upper    = format_phase_iter_bound_cell(m, MarkerCell::Upper);
    return c;
}

// The two cells LAID OUT on `font`: each one's shaped run and its text's
// own width, unrounded, or nothing where no cells paint. THE ONE MEASURER:
// the flag pass lays the cells out through this one body, off the one
// composer and the one font.
//
// A CUE RUN IS A SHARED HANDLE on one memoized shaping (text_shape::
// memoized_run, the label runs' memo the ruler's timestamps share): the
// layout, every CueSegment and the producers' locals hold the same run, never
// a copy of its glyphs. A NULL HANDLE stands where no run is (no cells, an
// absent history half), and no reader dereferences one: every read is behind
// its segment's `present` or the layout's.
using CueRun = text_shape::SharedRun;
struct IterCellLayout {
    bool   present = false;
    CueRun lower_run;              // null unless `present`
    CueRun upper_run;              // null unless `present`
    double lower_w = 0.0;   // the token's run's own advance, unrounded
    double upper_w = 0.0;
};

static IterCellLayout measure_iter_cells(const GuiFont& font,
                                         const IterCellText& cells) {
    IterCellLayout l;
    if (!cells.present) return l;
    l.present   = true;
    l.lower_run = text_shape::memoized_run(font, cells.lower);
    l.upper_run = text_shape::memoized_run(font, cells.upper);
    l.lower_w   = l.lower_run->width_px;
    l.upper_w   = l.upper_run->width_px;
    return l;
}

// THE LABEL'S ADVANCE (render.h's A MARKER IS A FLAG): the present segments'
// own widths, unrounded, each next one the segment gap past the one before
// (flag_segment_gap_px) — REAL (architect 2026-11-15, the no-grid rule: a
// segment's width is its run's advance and the sum is a sum of those). `w`
// the three texts' widths, `present` which stand. THE ONE MEASURE the flag
// pass and the history lane read; the flag's full box is it and the pad
// either side (lay_flags).
static double flag_label_advance(const double (&w)[3],
                                 const bool (&present)[3]) {
    const double gap = static_cast<double>(flag_segment_gap_px());
    double sum = 0.0;
    bool any = false;
    for (int s = 0; s < 3; ++s) {
        if (!present[s]) continue;
        if (any) sum += gap;
        sum += w[s];
        any = true;
    }
    return sum;
}

// THE FLAG'S SIDE: a live lane's flag, or one of the `h` view's three kinds
// of item — REMOVED, ADDED, CHANGED (HistoryDiffFlag, render.h; architect
// 2026-11-11). The history's sides pick the flag's look and the strike's
// meaning of their own (resolve_flag_face's history rows). The axis colors
// nothing: WARP and PHASE RESET, co-equal, wear one flag, the axis reading
// from the view the lane lists (the lane paints the active column's markers
// alone, the Warp and Phase Reset views, and the `h` view that column's half
// of the delta) and from the label (his one-label rule), so the resolver
// takes no kind.
enum class GuiFlagSide { Live, Added, Removed, Changed };

// The resolved paint of ONE flag (the palette block's marker-lane paragraph,
// render.h, owns the look): ITS FILL, the fill's hovered tone (the far end
// of its mix under the hovering pen, StampTone) and its pressed and dragged
// tones (a contact's hold, FlagHold), its text's ink and an INERT
// segment's, whether it is SELECTED — its three round corners' state the
// selected shape (the corners run to it on the spring, render.h's
// FlagCornerMorphs), and its tones the playhead's line's where the playhead
// rests on it (MarkerStem) — and whether its label is STRUCK
// (show_flag_label's bar).
struct FlagFace {
    GuiColor fill;
    GuiColor hover_fill;
    GuiColor pressed_fill;
    GuiColor dragged_fill;
    GuiColor ink;
    GuiColor inert_ink;
    bool     selected;
    bool     struck;
};

// THE ONE RESOLVER for every flag — both marker columns, the `h` view's
// diff flags and the trim's two flags, which take its LIVE rows enabled
// (lay_trim_flags) (architect 2026-12-03, on the full-page mocks: A MARKER IS A
// FLAG, ITS SELECTION MATERIAL'S FILLED TOGGLE — "just use the spec and let
// samsung fill in their palette"; its unselected look the tonal toggle's,
// architect 2026-12-04; the roles, the spec's tokens and the one role that
// is no toggle's own, the selected disabled one's, at
// canvas_tones_from_scheme, gui_theme.h).
// THE TABLE (the look's fill, its hovered, pressed and dragged fills and its
// ink in the palette's four looks; "shape" the selected shape, which also
// makes the flag's tones the playhead's line's where the playhead rests on
// it, MarkerStem; "strike" the label's bar):
//   side      flag                  look      shape     strike
//   LIVE      UNSELECTED, ENABLED   plain     -         `strike`
//   LIVE      UNSELECTED, DISABLED  disabled  -         `strike`
//   LIVE      SELECTED, ENABLED     selected  selected  `strike`
//   LIVE      SELECTED, DISABLED    selected  selected  `strike`
//                                   disabled
//   REMOVED   unselected            disabled  -         always
//   REMOVED   selected              selected  selected  always
//                                   disabled
//   ADDED     any         plain or selected, by the view's selection; never
//   CHANGED   any         plain or selected, by the view's selection; per
//                         segment
// — warp or phase reset alike. A SELECTED FLAG WEARS THE SELECTED SHAPE,
// ENABLED OR DISABLED, AND THE SELECTED LOOK'S TONES WHERE ENABLED; A
// SELECTED DISABLED ONE WEARS THE SELECTED DISABLED LOOK'S (architect
// 2026-12-04, on his glass: "A disabled selected marker should look
// different"; the full-page mocks approved, "I approve the mocks. 47 and
// 48."); its state layers are its look's and its strike stays. DISABLE IS A
// SWITCH OF TONE AT ONCE: a selected flag disabled or enabled changes row
// with no motion. IN THE HISTORY VIEW A SELECTED REMOVED ITEM WEARS THE
// SELECTED DISABLED LOOK, STRUCK, the look a selected disabled marker wears
// on the live lane, as its unselected one wears the disabled look (THE
// HISTORY ROWS below).
// THE PLAYHEAD CHANGES NO FLAG (architect 2026-12-03:
// "we should start with selected markers get the accent blue. that's
// certain"): a selected flag the playhead rests on keeps its selected look
// and shape, and the playhead's line down the waveform is its stem, in its
// fill as painted (paint_playheads; app_state.h's playhead_rests_on_flag);
// the playhead's bar in the lane yields to any flag it rests on
// (paint_ruler_row). THE
// FOUR LOOKS:
//   plain     `flag_fill` (colorSecondaryContainer), its text `flag_text`
//             (colorOnSecondaryContainer), the tonal toggle unselected in
//             its own roles (gui_theme.h);
//   selected  `flag_selected_fill` (colorPrimary), its text
//             `flag_selected_text` (colorOnPrimary), the filled toggle
//             selected — ITS THREE ROUND CORNERS SQUARED to the toggle's
//             selected shape (render.h's kFlagSelectedCornerU; buttons
//             "change shape to help the selected button stand out");
//   disabled  `flag_disabled_fill`, its text `flag_disabled_text`,
//             Material's disabled state (architect 2026-12-03: "disabled
//             markers are inoperable to the engine not the user, so it's
//             consistent, if perhaps at a stretch"), UNSELECTED ALONE;
//   selected disabled  `flag_selected_disabled_fill`
//             (colorPrimaryContainer), its text
//             `flag_selected_disabled_text` (colorOnPrimaryContainer), the
//             selected shape (a borrowing, gui_theme.h's
//             canvas_tones_from_scheme owns why).
// THE MARKERS' ONE STEM IS THE PLAYHEAD'S LINE, 4 U, IN ITS FLAG'S FILL AS
// PAINTED (the trim's two flags carry theirs always, render.h's THE TRIM'S
// TWO FLAGS; architect 2026-12-03: "the only stems ever on screen should be 1
// playhead stem (or focused marker with stem), the scanner, zoom and hover
// stems"; "Markers should always have the same color stem as their head"):
// a selected flag the playhead rests on publishes its tones (MarkerStem),
// and the line wears the flag's own mix of rest and hover (paint_playheads),
// the primary container under a selected disabled marker, the primary
// under a selected enabled one; a
// selected flag the playhead does not rest on has no stem. THE FLAG CARRIES THE SELECTION, THE PLAYHEAD THE FOCUS
// (architect 2026-11-05: "only 1 playhead onscreen ever"): the focused
// member has no paint of its own — every click and toggle lands the
// playhead on it (land_playhead_on_marker) — and THE RESOLVER NEVER SEES
// THE PLAYHEAD.
// A LIVE FLAG'S STRIKE: `strike` is the warp column's red set
// (warp_red_flag_set_cached — the coincident run, the same frame or under one
// millisecond, disabled rows counted, 2026-11-17; a label ref the render falls
// back from; the definitions of a label two live definitions hold,
// 2026-10-29): A COINCIDENT MARKER LOOKS LIKE ANY OTHER BUT FOR ITS LABEL
// STRUCK THROUGH (architect 2026-10-26, again 2026-12-03). A phase reset is
// never struck (architect 2026-11-17).
// THE HISTORY ROWS (architect 2026-11-11: "disabled style and
// strike take on a different meaning in history — disabled means a marker
// was removed, and strike means a text was changed. a removed flag always
// has its text struck by definition"; "the diff should show as enabled";
// 2026-12-03, "that's how it works today, and that's how it should work"):
// `disabled` and `strike` are unread there — a REMOVED item wears the
// disabled look struck (selected, the selected disabled look struck), an
// ADDED item the plain look plain, a CHANGED
// item the plain look with TWO SEGMENTS IN ONE FLAG, THE STRIKE PER SEGMENT
// (architect 2026-11-11: "the label reference with a line through it, and
// then pass next to that"): its older text's segment takes the REMOVED
// row's strike (struck) and its newer text's the ADDED row's (plain), so
// the CHANGED face's own `struck` is false and no painter reads it
// (render_history_diff_flags), and no segment takes a tone of any row but
// its flag's. THE VIEW'S SELECTION IS THE LIVE LANE'S, BY THE DISABLED
// AXIS THE REMOVAL (architect 2026-12-06: "in the regular view, disabled
// markers, which in history correspond to markers that have been removed,
// get also get the same regular accent, so their color is wrong. So in
// history, markers that have been removed have a selected color that's too
// bright"): a selected ADDED or CHANGED item wears the selected look, a
// selected REMOVED item the selected disabled look, its label still
// struck, the selected shape either way. An INERT segment — a tie follower's bound cells (architect
// 2026-09-19: the leader's numbers, not this marker's to author) — wears
// its look's inert ink (`inert_ink`); the bar is part of the text
// (show_flag_label).
// THE HOVER (architect 2026-11-21: "The markers could get a hover action";
// 2026-12-03: Material's state layer): A FLAG THE HOVERING PEN IS ON —
// where a tap there would act on it, the faces' gate (AppState::FaceFades'
// THE MARKER'S FACE, which owns the gate, the fade, the key and the damage)
// — wears, on its WHOLE FLAG AND ITS STEM WHERE THE PLAYHEAD'S LINE IS
// ITS STEM, THE MIX OF ITS FILL AND ITS
// HOVERED FILL BY ITS FACE'S STORED WEIGHT (StampTone, materials.h; on the
// canvas's hover curve, AppState::FaceFades' head): each look's hovered
// fill is its content's color at the hover opacity over its fill
// (gui_theme.h). THE LABEL KEEPS ITS INK (2026-11-30): Material's state
// layer acts on a container, and text keeps its color. A DISABLED MARKER
// HOVERS TOO (architect 2026-11-21: "our disabled marker means that it's
// ignored by the parser, but otherwise fully clickable and actionable").
// PRESSED AND DRAGGED ARE MATERIAL'S STATE LAYERS TOO (architect 2026-12-03:
// "hover, pressed, dragged are Material's state layers (8, 10, 16 % of the
// content's color over the container); pressed and dragged also square the
// corners"; AppState::FaceFades' THE HELD FLAG): every look's pressed and
// dragged fills are its content's color at the press's and the drag's
// opacity over its fill (gui_theme.h), on the whole flag and its stem where
// it has one, the label keeping its ink; THE LAYER LANDS AT ONCE, no fade, while a held
// flag's three round corners RUN to the PRESSED SHAPE whatever its
// selection, and back at the lift, on the theme's spring (render.h's
// kFlagPressedCornerU and FlagCornerMorphs; flag_radii).
FlagFace resolve_flag_face(GuiFlagSide side, bool disabled, bool strike,
                           bool selected) {
    const GuiPalette& p = palette();
    const FlagFace plain{p.flag_fill, p.flag_hover, p.flag_pressed,
                         p.flag_dragged, p.flag_text, p.flag_text_inert,
                         false, false};
    const FlagFace chosen{p.flag_selected_fill, p.flag_selected_hover,
                          p.flag_selected_pressed, p.flag_selected_dragged,
                          p.flag_selected_text, p.flag_selected_text_inert,
                          true, false};
    const FlagFace off{p.flag_disabled_fill, p.flag_disabled_hover,
                       p.flag_disabled_pressed, p.flag_disabled_dragged,
                       p.flag_disabled_text, p.flag_disabled_text, false,
                       false};
    const FlagFace chosen_off{p.flag_selected_disabled_fill,
                              p.flag_selected_disabled_hover,
                              p.flag_selected_disabled_pressed,
                              p.flag_selected_disabled_dragged,
                              p.flag_selected_disabled_text,
                              p.flag_selected_disabled_text_inert, true,
                              false};
    const auto with_strike = [](FlagFace f, bool struck) {
        f.struck = struck;
        return f;
    };
    const FlagFace& on = selected ? chosen : plain;
    const FlagFace& live_off = selected ? chosen_off : off;
    const FlagFace& removed  = selected ? chosen_off : off;
    switch (side) {
        case GuiFlagSide::Live:
            return with_strike(disabled ? live_off : on, strike);
        case GuiFlagSide::Removed:
            return with_strike(removed, true);
        case GuiFlagSide::Added:
            return with_strike(on, false);
        case GuiFlagSide::Changed:
            return with_strike(on, false);
    }
    return with_strike(on, strike);
}

// ONE SEGMENT OF A FLAG'S LABEL, as the pass paints it: its shaped run (the
// memo's shared handle, CueRun — null exactly when the segment is absent),
// THE PART OF IT SHOWN (lay_flag_label: every glyph, the glyphs of a cut
// before the truncation marker, or none), its EXACT PEN in window x, and its
// look — inert or not — and whether it is STRUCK.
struct CueSegment {
    bool   present  = false;
    CueRun run;
    // THE SHOWN PART: `shown_glyphs` of the run's glyphs from its first
    // (all of them where it fits whole, 0 where it shows nothing),
    // `ellipsized` where the truncation marker follows them, `shown_w` the
    // shown text's whole advance, the marker's included.
    std::size_t shown_glyphs = 0;
    bool        ellipsized   = false;
    double      shown_w      = 0.0;
    double      pen          = 0.0;
    // INERT: a tie follower's cell (its look's `inert_ink`).
    bool   inert    = false;
    // STRUCK (architect 2026-10-26): its side's `struck` (resolve_flag_face)
    // — every segment of a coincident live marker; in the `h` view a removed
    // item's one segment and a changed item's older one (2026-11-11).
    bool   struck   = false;
    bool shows() const { return shown_glyphs > 0; }
};

// THE FLAG LABEL'S ONE TEXT PAINTER: the segment's shown part in `ink` — its
// look's text (resolve_flag_face), one plain color through the palette's
// chokepoint (set_palette_source) — at its exact pen on the flag's baseline,
// NO SHADOW (architect 2026-11-02, "no shadow anywhere"): the run's first
// `shown_glyphs` glyphs (text_shape::show_shaped_run_prefix) and, after a
// cut, the truncation marker's own run right after them. THE TEXT STANDS
// WITH ITS MARK, EXACTLY (architect 2026-11-15, the no-grid rule): the pen
// is the marker's exact place plus real offsets, so the label moves with its
// flag by the same real amount under every pan and zoom.
// THE STRIKE IS PART OF THE TEXT (architect 2026-10-26: "just the strike
// through on the text"): where `struck`, the strike bar (struck_run_bar,
// render.h — the one geometry) across the shown text's whole advance in the
// text's ink, an exact rect through a coverage stamp.
static void show_flag_label(cairo_t* cr, const CueSegment& s,
                            const GuiFont& font, double baseline,
                            GuiColor ink) {
    if (!s.shows()) return;
    set_palette_source(cr, ink);
    text_shape::show_shaped_run_prefix(cr, *s.run, s.shown_glyphs, s.pen,
                                       baseline);
    if (s.ellipsized) {
        const text_shape::SharedRun marker =
            text_shape::memoized_run(font, kMarkerLabelTruncationMarker);
        text_shape::show_shaped_run(cr, *marker,
                                    s.pen + s.shown_w - marker->width_px,
                                    baseline);
    }
    if (s.struck) {
        const GuiRectF bar = struck_run_bar(font, s.pen, s.shown_w, baseline);
        if (!(bar.w > 0.0) || !(bar.h > 0.0)) return;
        CoverageStampPass stamp;
        stamp.begin(cr);
        stamp.rect(bar.x, bar.y, bar.x + bar.w, bar.y + bar.h, ink);
        stamp.end();
    }
}

// ONE FLAG, laid out: its marker (or diff flag) index, its frame's EXACT
// PLACE `x` in device px from the waveform's first column (architect
// 2026-11-14; the iterator's exact_x — the flag's left edge less half the
// stem, the label's anchor and the published stem's place), its resolved
// face, its label's up-to-three segments in their left-to-right order and
// their whole advance, and THE BOX THE PASS LAID (lay_flags): its two real
// edges in window x, its four radii, whether the next flag cut it.
struct CueDraw {
    int                       index = -1;
    double                    x     = 0.0;
    FlagFace                  face{};
    std::array<CueSegment, 3> seg{};
    double                    label_w = 0.0;
    double                    box_x0  = 0.0;
    double                    box_x1  = 0.0;
    RoundBoxRadii             radii{};
    bool                      cut = false;
    // ITS IDENTITY ACROSS REBUILDS (CueKey, render.h) and THE HOVER WEIGHT
    // IT IS PAINTED AT — its face's Hover weight as the producer read it
    // (CueLaneHover), or as cue_pass_sync_hover repainted it since: always
    // what the flag cache's surface shows of this flag.
    CueKey                    key{};
    double                    hover = 0.0;
    // THE HOLD IT IS PAINTED AT (CueLaneHover's hold_of, or as
    // cue_pass_sync_hover repainted it since).
    FlagHold                  hold  = FlagHold::None;
    // THE RADIUS ITS ROUND CORNERS ARE PAINTED AT, device px (render.h's
    // FlagCornerMorphs: its state's radius, or its morph's value as the pass
    // or cue_pass_sync_hover last painted it).
    double                    corner = 0.0;
    // UNDER THE PLAYHEAD (CueLaneHover::is_playhead; app_state.h's
    // playhead_rests_on_flag): no pixel of the flag reads it; where the flag
    // is also selected, its tones are the playhead's line's, published as
    // the stem record (paint_cues, MarkerStem).
    bool                      playhead = false;
    // Whether segments 1 and 2 are the marker's bound cells (the live lanes)
    // or plain halves of one item (the `h` view's changed item, its older
    // and newer texts, architect 2026-11-11), whose label
    // publishes no cell boundary: no bracket lives in a commit, so the
    // publication collapses both boundaries onto the flag's right edge
    // (FlagHitRect's contract) and hit_test_flag_cell answers Payload.
    bool                      segments_are_cells = true;
    // THE WIDTH AS PAINTED (FlagWidthMotions, render.h): `paint_x1` the
    // right edge the box is painted to — `box_x1` whole, or an enter's s
    // times the laid width or a resize's width between the width it runs
    // from and the laid one, held to `room_x1`, the right edge of the room
    // the crowding gives the flag (2 U short of the next marker's flag,
    // +infinity where none stands; lay_flags). An exit's record carries its
    // collapsing edge here. `in_drag`: a marker drag carries this flag's
    // marker (its enter or its resize lands).
    double                    paint_x1 = 0.0;
    double                    room_x1  = 0.0;
    bool                      in_drag  = false;
};

// AN EXIT'S PAINTED RECORD (FlagWidthMotions, render.h; FlagExitInk's
// derived ink): the flag as last painted, `draw`, laid again at each pass on
// its frame's place (its box, its room and its label's pens moved by one
// amount), `width0` the width it was painted at when captured, and `laid`
// whether the last pass placed it.
struct ExitInk final : FlagExitInk {
    CueDraw draw{};
    double  width0 = 0.0;
    bool    laid   = false;
    // A LANE CAPTURE'S MOVING FLAG: the displayed place it was shown at
    // (cue_pass_capture_lane), where lay_lane lays it.
    std::optional<double> shown;
};

// THE OUTGOING COLUMN'S PAINTED RECORD (FlagWidthMotions, render.h, THE
// COLUMN'S SWITCH; FlagLaneInk's derived ink): one exit's ink a flag, each
// laid again at every pass on its frame's place and painted at the share
// still standing of the width it was captured at.
struct LaneInk final : FlagLaneInk {
    std::vector<ExitInk> flags;
};

// WHAT A FLAG PAINTS, ITS RIGHT EDGE: its laid box's, or past it an enter's
// overshoot or a resize's width inside its room.
double cue_ink_x1(const CueDraw& c) { return std::max(c.box_x1, c.paint_x1); }

// THE CUE PASS'S SCRATCH (2026-10-13, a cost cut that paints the same
// pixels): the flags one producer lays out, kept across rebuilds so each
// pass clear()s and refills them instead of allocating and freeing them
// afresh. THE GUI THREAD'S ALONE, and used by one pass at a time: the three
// producers (render_flags, render_phase_reset_flags,
// render_history_diff_flags) each run whole on the GUI thread inside the
// flag cache's rebuild, one after another, and none is re-entered from
// inside itself or from paint_cues. Each producer clears `cues` before it
// fills it; the elements of the last pass stay until the next pass's clear,
// holding their runs' handles (CueRun) that long. NO HIGH-WATER BOUND: a
// project's worst case is a few hundred flags, so the kept capacity is a
// few hundred elements of each.
// AND THE PASS BEFORE IT (architect 2026-11-16, the beats): `previous` is
// the layout of the pass that ran before the last one, as that pass left it
// — its flags in its painted order — swapped out of `cues` by the flag
// cache's rebuild ahead of its pass (cue_pass_keep_previous), so the rebuild
// can damage the flags that differ and no others (cue_pass_changed_rects,
// below the producers; the rule is there). `order` and `kept` are that
// comparison's two working vectors.
// AND THE PASS'S PLACE (architect 2026-11-21, the lanes' hovers):
// the lane, the columns' origin and their width the last paint_cues laid
// `cues` out on, so cue_pass_sync_hover repaints a flag on the very geometry
// the surface was painted at; `regions` its working vector and
// `hover_changed` the keys of the selected flags under the playhead whose
// weight the last hover walk found moved (cue_pass_hover_changed). AND `hovered`, THE COUNT OF
// `cues` PAINTED AT A HOVER WEIGHT OTHER THAN 0 (architect 2026-11-21, the
// lanes' at-rest exit, GuiPaintHandler::lane_cues_rest): counted by
// paint_cues over the layout it paints, 0 at cue_pass_keep_previous (`cues`
// emptied), kept by cue_pass_sync_hover at each weight it writes — always
// the number of flags the surface shows lit, read without a walk; and
// `held`, the same for the flags painted held, and `partial`, for the flags
// painted at other than whole (an enter's or a resize's,
// FlagWidthMotions). AND `exit_spans`,
// the real spans of the exits' records the pass before painted and this
// pass paints (cue_pass_changed_rects declares them), and `exit_draws` a
// working vector of the records a paint walks.
struct CuePassScratch {
    std::vector<CueDraw>             cues;
    std::vector<CueDraw>             previous;
    std::vector<std::pair<int, int>> order;
    std::vector<unsigned char>       kept;
    GuiRect                          lane{0, 0, 0, 0};
    int                              x0 = 0;
    int                              w  = 0;
    std::vector<std::pair<int, int>> regions;
    std::vector<CueKey>              hover_changed;
    int                              hovered = 0;
    int                              held    = 0;
    int                              partial = 0;
    std::vector<std::pair<double, double>> exit_spans;
    std::vector<const CueDraw*>      exit_draws;
};
static CuePassScratch g_cue_pass_scratch;

// THE FLAG'S LABEL IN ITS BOX — THE CUT'S ONE STATEMENT (architect
// 2026-12-03, on the crowded mock: the label shortens with an ellipsis,
// then goes; render.h's A MARKER IS A FLAG): the pen of the first segment
// stands the pad inside the flag's left edge, and the text's room ends the
// pad inside its right edge, `room_end` — THE PAD STANDS AT BOTH ENDS of a
// cut flag as of a whole one. Walking the segments in order, each at the
// segment gap past the one before: A SEGMENT THAT ENDS WITHIN THE ROOM
// STANDS WHOLE; THE FIRST THAT DOES NOT shows the longest run of its
// clusters that, with the standing truncation marker
// (kMarkerLabelTruncationMarker, the composer's own) after it, still ends
// within the room (text_shape::fitting_prefix: no cluster split) — AT LEAST
// ONE CLUSTER AND THE MARKER, else nothing — and every segment after it
// shows nothing. A flag the next one does not cut (`c.cut` false) shows its
// whole label, every segment whole, by construction (its box is the label
// and the two pads), with no compare of its sums to the room.
static void lay_flag_label(CueDraw& c, const GuiFont& font, double pen,
                           double room_end) {
    const double gap = static_cast<double>(flag_segment_gap_px());
    bool stopped = false;
    for (CueSegment& s : c.seg) {
        s.shown_glyphs = 0;
        s.ellipsized   = false;
        s.shown_w      = 0.0;
        s.pen          = pen;
        if (!s.present) continue;
        if (stopped) continue;
        const double w = s.run->width_px;
        if (!c.cut || pen + w <= room_end) {
            s.shown_glyphs = s.run->glyphs.size();
            s.shown_w      = w;
            pen += w + gap;
            continue;
        }
        stopped = true;
        const double marker_w =
            text_shape::memoized_run(font, kMarkerLabelTruncationMarker)
                ->width_px;
        const text_shape::RunPrefix fit =
            text_shape::fitting_prefix(*s.run, room_end - pen - marker_w);
        if (fit.glyphs == 0) continue;
        s.shown_glyphs = fit.glyphs;
        s.ellipsized   = true;
        s.shown_w      = fit.advance_px + marker_w;
    }
}

// A FLAG'S STATE'S RADIUS (render.h's A MARKER IS A FLAG, THE CORNERS, and
// FlagCornerMorphs), device px: the PRESSED SHAPE while a contact holds it
// (kFlagPressedCornerU, whatever its selection), else the selected shape
// where selected (the playhead on it or not), else fully round (half
// the box's height). The end a morph runs to.
static double flag_state_corner(const CueDraw& c, FlagHold hold) {
    return hold != FlagHold::None
               ? static_cast<double>(flag_pressed_corner_px())
           : c.face.selected ? static_cast<double>(flag_selected_corner_px())
                             : static_cast<double>(marker_lane_h_px()) / 2.0;
}

// A FLAG'S FOUR RADII: the bottom-left square; the other three the radius
// it is painted at (`corner`: its state's, or its morph's value); a cut
// flag's two right ones the connected group's inner corner, held to the
// painted radius (the three states' radii all stand at or above it, so at
// rest they are the inner corner exactly, and a morph's overshoot under it
// takes them with it). Each is held to half the box's shorter side by the
// round box itself. ONE BODY for the layout (lay_flags) and the in-place
// repaint (cue_hover_regions), so a flag's corners follow its hold and its
// morph in place.
static RoundBoxRadii flag_radii(const CueDraw& c) {
    const double look = c.corner;
    const double right =
        c.cut ? std::min(look, static_cast<double>(flag_cut_corner_px()))
              : look;
    return RoundBoxRadii{look, right, right, 0.0};
}

// WHETHER A FLAG PAINTS ANY PIXEL ON THE LANE: its box's real interval
// meets the pass's columns [x0, x0 + w) — the very test its hit rect's clip
// takes (clip_hit_rect_to_waveform_columns) and, on whole columns, the
// in-place pass's region (cue_hover_regions). The left cull admits by a
// width bound, so a laid-out flag is not a painted one.
static bool cue_has_pixel(const CueDraw& c, int x0, int w) {
    return std::min(c.box_x1, static_cast<double>(x0 + w)) >
           std::max(c.box_x0, static_cast<double>(x0));
}

// THE PASS'S CORNER FOR ONE FLAG — THE LAYOUT'S COMPARATOR (render.h's
// FlagCornerMorphs, the rule): its morph's value where a record stands for
// its key, turned to its state's radius where that moved (landed at once
// under "Remove animations"); else, where the pass before laid the same key
// out (or the key a drag's commit re-keyed from) at another radius and
// nothing seats the lane, a record started from that radius; else its
// state's radius. `hint` walks `previous` alongside the pass, both ordered
// by place, so the search is a step in the common case.
static void seat_flag_corner(CueDraw& c, FlagCornerMorphs* m, int x0, int w,
                             const std::vector<CueDraw>& previous,
                             std::size_t& hint) {
    const double target = flag_state_corner(c, c.hold);
    c.corner = target;
    if (m == nullptr) return;
    const bool animate = gui_animators_enabled();
    // A FLAG WITH NO PIXEL ON THE LANE HAS NO MORPH: its record lands
    // (dropped), and it starts none.
    if (!cue_has_pixel(c, x0, w)) {
        std::erase_if(m->records, [&](const FlagCornerMorphs::Record& r) {
            return r.key == c.key;
        });
        return;
    }
    // THE DRAG'S CARRY (MarkerDragOps::commit_drag, which names the two keys
    // only where both frames hold the dragged marker alone): the new key
    // reads the old one's record or painted radius, and every record under
    // the new key is erased first, so no two records ever hold one key.
    const bool carried = m->rekey && c.key == m->rekey_to;
    if (carried)
        std::erase_if(m->records, [&](const FlagCornerMorphs::Record& r) {
            return r.key == c.key;
        });
    const CueKey key = carried ? m->rekey_from : c.key;
    if (FlagCornerMorphs::Record* r = m->find(key)) {
        r->key = c.key;
        GuiSpring& sp = r->spring;
        const double end = sp.pending ? sp.pending_position
                                      : sp.final_position;
        if (!animate)
            sp.land(target);
        else if (end != target)
            sp.animate_to(target, sp.value,
                          FlagCornerMorphs::kFlagCornerMinVisiblePx);
        c.corner = sp.value;
        return;
    }
    if (m->seat || !animate) return;
    const std::size_t n = previous.size();
    const CueDraw* was = nullptr;
    for (std::size_t k = 0; k < n && was == nullptr; ++k) {
        const std::size_t at = (hint + k) % n;
        if (previous[at].key == key) {
            was  = &previous[at];
            hint = at + 1;
        }
    }
    // NOR FROM A PASS IN WHICH IT HAD NONE: the pass before's columns
    // (CuePassScratch's x0 and w, still that pass's while this one lays
    // out), so a flag coming back on screen is seated in its state.
    if (was == nullptr || was->corner == target ||
        !cue_has_pixel(*was, g_cue_pass_scratch.x0, g_cue_pass_scratch.w))
        return;
    if (m->records.size() >= FlagCornerMorphs::kCapacity) return;
    FlagCornerMorphs::Record r;
    r.key = c.key;
    r.spring.animate_to(target, was->corner,
                        FlagCornerMorphs::kFlagCornerMinVisiblePx);
    m->records.push_back(r);
    c.corner = was->corner;
}

// AN ENTER'S PAINTED RIGHT EDGE AT SHARE `s` (FlagWidthMotions, render.h):
// the laid box whole where s is 1 (the landed picture, byte for byte the
// rest one), else its left edge plus s times its laid width, held to
// [its left edge, its room's right edge] — the overshoot shows inside the
// room the crowding gives the flag and never past it.
static double enter_paint_x1(const CueDraw& c, double s) {
    if (s == 1.0) return c.box_x1;
    const double laid = c.box_x1 - c.box_x0;
    return c.box_x0 + std::clamp(s * laid, 0.0, c.room_x1 - c.box_x0);
}

// AN INCOMING FLAG'S PAINTED RIGHT EDGE WHILE THE LANE MOVES (FlagWidthMotions,
// render.h, THE COLUMN'S SWITCH): an enter's at the lane's share, for every
// flag of the incoming listing; whole where the lane rests, under the hand
// (a marker drag carrying the flag) or under "Remove animations". A flag's
// own record, where one stands, paints it instead (seat_flag_width).
static double lane_paint_x1(const CueDraw& c, const FlagWidthMotions* m) {
    if (m == nullptr || !m->lane.live || !(c.key.listing == m->lane.listing) ||
        c.in_drag || !gui_animators_enabled())
        return c.box_x1;
    return enter_paint_x1(c, m->lane.spring.value);
}

// A RESIZE'S PAINTED RIGHT EDGE (FlagWidthMotions, render.h, A RESIZE): the
// laid box whole where its share is 1 (the landed picture, byte for byte the
// rest one), else its left edge plus the width it runs from and that share
// of the change to its laid width, held to [its left edge, its room's right
// edge] — the overshoot is of the change, and shows inside the room alone.
static double resize_paint_x1(const CueDraw& c,
                              const FlagWidthMotions::Resize& r) {
    const double s = r.spring.value;
    if (s == 1.0) return c.box_x1;
    const double laid = c.box_x1 - c.box_x0;
    return c.box_x0 + std::clamp(r.from_w + s * (laid - r.from_w), 0.0,
                                 c.room_x1 - c.box_x0);
}

// THE PASS BEFORE'S FLAG OF ONE KEY, where that pass gave it a pixel on its
// own columns (CuePassScratch's x0 and w, still that pass's while this one
// lays out), else null. `hint` walks `previous` alongside the pass, both
// ordered by place, so the search is a step in the common case.
static const CueDraw* previous_painted(const CueKey& key,
                                       const std::vector<CueDraw>& previous,
                                       std::size_t& hint) {
    const std::size_t n = previous.size();
    for (std::size_t k = 0; k < n; ++k) {
        const std::size_t at = (hint + k) % n;
        if (!(previous[at].key == key)) continue;
        hint = at + 1;
        return cue_has_pixel(previous[at], g_cue_pass_scratch.x0,
                             g_cue_pass_scratch.w)
                   ? &previous[at]
                   : nullptr;
    }
    return nullptr;
}

// THE PASS'S WIDTH FOR ONE FLAG (FlagWidthMotions, render.h, the rule):
// where the pass before laid its key out with a pixel and ANOTHER LABEL (its
// full advance, `label_w`: `was`), a resize from the width `was` was painted
// at, carrying the motion that stood (a resize's or an enter's, its px
// velocity and its spring's clock, GuiSpring::hand_over), any enter
// landing — none where the change is nothing, the
// values stand under the hand or the capacity is spent, the
// flag then at its lane's width; else its resize's where a record stands
// for its key; else its enter's where one stands; else, where an act asked
// its key, an enter started from 0 (its first frame records the time and
// moves nothing); otherwise its lane's (lane_paint_x1: whole where the lane
// rests). Every record of the flag
// LANDS — dropped, the flag at its lane's width — where the system's
// animations are off, a marker drag carries the flag's marker or the flag
// has no pixel on the lane; an ask past the capacity starts none. `was` is
// null on a seated lane (lay_flags).
static void seat_flag_width(CueDraw& c, FlagWidthMotions* m, int x0, int w,
                            const CueDraw* was, bool under_hand) {
    c.paint_x1 = lane_paint_x1(c, m);
    if (m == nullptr) return;
    const auto drop_records = [&] {
        std::erase_if(m->enters, [&](const FlagWidthMotions::Enter& r) {
            return r.key == c.key;
        });
        std::erase_if(m->resizes, [&](const FlagWidthMotions::Resize& r) {
            return r.key == c.key;
        });
    };
    FlagWidthMotions::Enter*  e = m->find_enter(c.key);
    FlagWidthMotions::Resize* r = m->find_resize(c.key);
    const FlagWidthMotions::Ask* ask = m->find_ask(c.key);
    const bool asked = ask != nullptr;
    const bool relabeled = !asked && was != nullptr && was->label_w != c.label_w;
    if (e == nullptr && r == nullptr && !asked && !relabeled) return;
    if (!gui_animators_enabled() || c.in_drag || !cue_has_pixel(c, x0, w)) {
        drop_records();
        return;
    }
    if (relabeled) {
        const double was_laid = was->box_x1 - was->box_x0;
        const double v_px = r != nullptr
                                ? r->spring.velocity * (was_laid - r->from_w)
                          : e != nullptr ? e->spring.velocity * was_laid
                                         : 0.0;
        // THE CLOCK OF THE MOTION REPLACED (GuiSpring::hand_over): a
        // resize over a running resize or enter is a hand-over of a moving
        // edge; over none, a fresh start (the empty clock).
        const GuiSpringClock clock = r != nullptr   ? r->spring.clock()
                                     : e != nullptr ? e->spring.clock()
                                                    : GuiSpringClock{};
        drop_records();
        const double from   = was->paint_x1 - was->box_x0;
        const double change = (c.box_x1 - c.box_x0) - from;
        if (under_hand || change == 0.0 ||
            m->resizes.size() >= FlagWidthMotions::kCapacity)
            return;
        FlagWidthMotions::Resize nr;
        nr.key    = c.key;
        nr.from_w = from;
        nr.spring.hand_over(1.0, 0.0, v_px / change,
                            FlagWidthMotions::kFlagWidthMinVisiblePx /
                                std::abs(change),
                            clock);
        m->resizes.push_back(nr);
        c.paint_x1 = resize_paint_x1(c, m->resizes.back());
        return;
    }
    if (r != nullptr) {
        if (under_hand) {
            drop_records();
            return;
        }
        c.paint_x1 = resize_paint_x1(c, *r);
        return;
    }
    if (e == nullptr) {
        if (m->enters.size() >= FlagWidthMotions::kCapacity) return;
        FlagWidthMotions::Enter nr;
        nr.key = c.key;
        nr.spring.animate_to(1.0, 0.0,
                             FlagWidthMotions::kFlagWidthMinVisiblePx /
                                 (c.box_x1 - c.box_x0));
        m->enters.push_back(nr);
        e = &m->enters.back();
    }
    c.paint_x1 = enter_paint_x1(c, e->spring.value);
}

// A FLAG'S FILL AS PAINTED: its pressed or dragged fill while held, landing
// at once; else its fill mixed toward its hovered fill by its hover weight
// (StampTone; plain at rest). The playhead's line, where it is this flag's
// stem, takes the same rule (GuiPaintHandler::stem_tone_word).
static StampTone flag_tone(const CueDraw& c) {
    if (c.hold == FlagHold::Pressed) return StampTone(c.face.pressed_fill);
    if (c.hold == FlagHold::Dragged) return StampTone(c.face.dragged_fill);
    return StampTone(c.face.fill, c.face.hover_fill, c.hover);
}

// THE FLAGS' BOXES, LEFT TO RIGHT (render.h's A MARKER IS A FLAG, the
// lengths and THE CROWDING): each flag's left edge its marker's exact place
// less half the stem, its full right edge the left edge, the pad, its
// label's advance and the pad; where that passes kFlagCrowdGapU short of THE
// NEXT FLAG'S LEFT EDGE it ends there, never narrower than the stub (the
// stem's width) — a coincident pair's first member a stub under the second,
// which paints over it. The corners flag_radii's. Then its label
// (lay_flag_label), laid for the box whole; then its width as painted
// (seat_flag_width: whole, or its enter's or its resize's inside its room,
// `room_x1`, against its flag in the pass before). `cues` ordered by place;
// `x0` the waveform's first
// column in window x; `right_wall_x` the exact place of the nearest marker
// the iterator did not lay out past the right edge, the last flag's next
// neighbor (+infinity where none stands). A SEATED LANE (the corners' seat,
// FlagCornerMorphs: a key may name another marker than the pass before's,
// or the lane is another picture's) lands every resize and starts none;
// `under_hand`, a value drag or a tempo drag standing
// (CueLaneHover::values_under_hand), starts none and lands each flag's.
static void lay_flags(std::vector<CueDraw>& cues, int x0, int w,
                      double right_wall_x, const GuiFont& font,
                      FlagCornerMorphs* corners, FlagWidthMotions* widths,
                      bool under_hand) {
    std::size_t hint = 0;
    std::size_t width_hint = 0;
    const bool seated = corners == nullptr || corners->seat;
    if (seated && widths != nullptr) widths->resizes.clear();
    const double pad   = static_cast<double>(flag_pad_px());
    const double gap   = static_cast<double>(flag_crowd_gap_px());
    const double stub  = static_cast<double>(flag_stub_px());
    const double back  = flag_left_of_mark_px();
    const std::size_t n = cues.size();
    for (std::size_t i = 0; i < n; ++i) {
        CueDraw& c = cues[i];
        const double left = static_cast<double>(x0) + c.x - back;
        const double full = left + pad + c.label_w + pad;
        const double next_x = i + 1 < n ? cues[i + 1].x : right_wall_x;
        double right = full;
        double room  = std::numeric_limits<double>::infinity();
        if (std::isfinite(next_x)) {
            const double next = static_cast<double>(x0) + next_x - back;
            room  = std::max(left + stub, next - gap);
            right = std::min(full, room);
        }
        c.box_x0  = left;
        c.box_x1  = right;
        c.room_x1 = room;
        c.cut     = right < full;
        seat_flag_corner(c, corners, x0, w, g_cue_pass_scratch.previous,
                         hint);
        c.radii  = flag_radii(c);
        lay_flag_label(c, font, left + pad, right - pad);
        // THE FLAG IT WAS: the pass before's of its own key — or, for a
        // moved flag whose row was rewritten with its frame, at this first
        // pass that lays it, the pass before's of the key it held before
        // the act (FlagWidthMotions::Move's `rewritten`, spent here whether
        // or not the lane is seated).
        FlagWidthMotions::Move* moved =
            widths != nullptr && !widths->moves.empty()
                ? widths->find_move(c.key)
                : nullptr;
        const bool rewritten = moved != nullptr && moved->rewritten;
        if (rewritten) moved->rewritten = false;
        std::size_t was_hint = 0;
        const CueDraw* was =
            widths == nullptr || seated
                ? nullptr
                : rewritten
                      ? previous_painted(moved->was,
                                         g_cue_pass_scratch.previous, was_hint)
                      : previous_painted(c.key, g_cue_pass_scratch.previous,
                                         width_hint);
        seat_flag_width(c, widths, x0, w, was, under_hand);
    }
}

// THE FLAGS' INK — THE BOXES, THEN THE LABELS, EACH LEFT TO RIGHT — of every
// flag `paints(i)` admits, under the clip the caller set (paint_cues: the
// strip's rows over the pass's columns; cue_pass_sync_hover: a region of
// them). THE BOXES IN ONE COVERAGE STAMP PASS (CoverageStampPass::round_box,
// cool_edit_paint.h: no cairo path per mark, a gesture frame lays hundreds),
// each over the strip's rows in its fill as painted (flag_tone); then THE
// LABELS in their
// inks. One pass of boxes before any text is the picture flag by flag:
// flags do not overlap but for a stub under a neighbor nearer than the
// stub's width (kFlagStubU: a coincident pair, or two places under 4 U apart
// at an overview zoom), and a stub carries no text, a label standing inside
// its own box's pads. This is the
// one body paint_cues and cue_pass_sync_hover paint through, so a flag
// repainted for its hover is painted by the very code that painted it — the
// live flags and the exits' records (FlagWidthMotions) alike, each list its
// own call, `at(i)` its i-th flag. EVERY BOX IS PAINTED TO ITS WIDTH AS
// PAINTED (`paint_x1`: its laid box whole at rest), and A LABEL WHOSE BOX IS
// PAINTED SHORT OF WHOLE IS CLIPPED BY THE BOX AS PAINTED — the round box's
// own outline, its corners held as the box holds them (round_box_path) — so
// an enter reveals the label laid for its landed box, an exit hides it and
// a growing resize reveals its new label, no truncation marker appearing or
// sweeping; a shrinking resize's box stands wider than its new label.
static void round_box_path(cairo_t* cr, double x0, double y0, double x1,
                           double y1, const RoundBoxRadii& radii) {
    constexpr double kPi = 3.14159265358979323846;
    const RoundBoxRadii r = round_box_radii_held(radii, x1 - x0, y1 - y0);
    cairo_new_path(cr);
    cairo_move_to(cr, x0 + r.top_left, y0);
    cairo_line_to(cr, x1 - r.top_right, y0);
    if (r.top_right > 0.0)
        cairo_arc(cr, x1 - r.top_right, y0 + r.top_right, r.top_right,
                  -kPi / 2.0, 0.0);
    cairo_line_to(cr, x1, y1 - r.bottom_right);
    if (r.bottom_right > 0.0)
        cairo_arc(cr, x1 - r.bottom_right, y1 - r.bottom_right,
                  r.bottom_right, 0.0, kPi / 2.0);
    cairo_line_to(cr, x0 + r.bottom_left, y1);
    if (r.bottom_left > 0.0)
        cairo_arc(cr, x0 + r.bottom_left, y1 - r.bottom_left, r.bottom_left,
                  kPi / 2.0, kPi);
    cairo_line_to(cr, x0, y0 + r.top_left);
    if (r.top_left > 0.0)
        cairo_arc(cr, x0 + r.top_left, y0 + r.top_left, r.top_left, kPi,
                  1.5 * kPi);
    cairo_close_path(cr);
}

template <class At, class Paints>
static void paint_flag_ink(cairo_t* cr, const GuiRect& lane, int n, At&& at,
                           Paints&& paints) {
    const GuiFont font = gui_font(GuiFace::Label);
    const double y0 = static_cast<double>(lane.y);
    const double y1 = static_cast<double>(lane.y + lane.h);
    const double base = y0 + flag_baseline_px();
    CoverageStampPass boxes;
    boxes.begin(cr);
    for (int i = 0; i < n; ++i) {
        if (!paints(i)) continue;
        const CueDraw& c = at(i);
        boxes.round_box(c.box_x0, y0, c.paint_x1, y1, c.radii, flag_tone(c));
    }
    boxes.end();
    for (int i = 0; i < n; ++i) {
        if (!paints(i)) continue;
        const CueDraw& c = at(i);
        if (!(c.paint_x1 > c.box_x0)) continue;
        const bool clipped = c.paint_x1 < c.box_x1;
        if (clipped) {
            cairo_save(cr);
            round_box_path(cr, c.box_x0, y0, c.paint_x1, y1, c.radii);
            cairo_clip(cr);
        }
        for (const CueSegment& s : c.seg)
            show_flag_label(cr, s, font, base,
                            s.inert ? c.face.inert_ink : c.face.ink);
        if (clipped) cairo_restore(cr);
    }
}

template <class Paints>
static void paint_cue_ink(cairo_t* cr, const GuiRect& lane,
                          const std::vector<CueDraw>& cues, Paints&& paints) {
    paint_flag_ink(
        cr, lane, static_cast<int>(cues.size()),
        [&](int i) -> const CueDraw& {
            return cues[static_cast<std::size_t>(i)];
        },
        paints);
}

// THE EXITS' RECORDS' INK (FlagWidthMotions), every record `paints(ink)`
// admits, under the live flags: the records a pass or a repaint walks, in
// the records' order.
template <class Paints>
static void paint_exit_ink(cairo_t* cr, const GuiRect& lane,
                           FlagWidthMotions* m, Paints&& paints) {
    std::vector<const CueDraw*>& draws = g_cue_pass_scratch.exit_draws;
    draws.clear();
    if (m == nullptr) return;
    for (const FlagWidthMotions::Exit& e : m->exits) {
        const ExitInk& ink = static_cast<const ExitInk&>(*e.ink);
        if (ink.painted && paints(ink)) draws.push_back(&ink.draw);
    }
    if (draws.empty()) return;
    paint_flag_ink(
        cr, lane, static_cast<int>(draws.size()),
        [&](int i) -> const CueDraw& {
            return *draws[static_cast<std::size_t>(i)];
        },
        [](int) { return true; });
}

// THE OUTGOING COLUMN'S INK (FlagWidthMotions, THE COLUMN'S SWITCH), every
// flag of the record `paints(ink)` admits, under the exits' records and the
// live flags: the record a pass or a repaint walks, in its order.
template <class Paints>
static void paint_lane_ink(cairo_t* cr, const GuiRect& lane,
                           FlagWidthMotions* m, Paints&& paints) {
    std::vector<const CueDraw*>& draws = g_cue_pass_scratch.exit_draws;
    draws.clear();
    if (m == nullptr || !m->lane.live || m->lane.outgoing == nullptr) return;
    const LaneInk& ink = static_cast<const LaneInk&>(*m->lane.outgoing);
    for (const ExitInk& f : ink.flags)
        if (f.painted && paints(f)) draws.push_back(&f.draw);
    if (draws.empty()) return;
    paint_flag_ink(
        cr, lane, static_cast<int>(draws.size()),
        [&](int i) -> const CueDraw& {
            return *draws[static_cast<std::size_t>(i)];
        },
        [](int) { return true; });
}

// THE FLAGS' ONE PAINTER (render.h's marker-lane paragraph: the look, the
// states, the crowding), shared by both marker columns and the `h` view's
// lane: the flags laid left to right (lay_flags), painted (paint_cue_ink),
// then published — one FlagHitRect per flag (its box as painted, clipped
// to the waveform's columns) and THE STEM RECORD, MarkerStem, of the last
// SELECTED flag under the playhead (`playhead`; architect 2026-12-03, one
// stem on screen: the playhead's line wears its tones, paint_playheads),
// none where no selected flag stands there. The last is the one painted on
// top where a coincident stack shares the place (paint_cue_ink paints left
// to right, the stable order keeping the store's among equal places).
// EVERYTHING STANDS ON THE FLAG'S EXACT PLACE (architect 2026-11-15, the
// no-grid rule): the box's edges, the label's pens and every published
// rect are the marker's exact x and its neighbor's plus real offsets — one
// number each, painted and published alike. `lane` is the flags' strip,
// `x0` / `w` the waveform's columns the pass is clipped to, `right_wall_x`
// the iterator's wall (lay_flags). Flags arrive in store order and are
// ordered here by place (stable).
// A FLAG'S PUBLISHED EXTENT AND CORNERS, ONE SPELLING: its box AS PAINTED —
// from its left edge to its width as painted (`paint_x1`: its laid box
// whole at rest, an enter's or a resize's width in motion;
// FlagWidthMotions) — cut to the
// pass's columns, nothing where that leaves no column (a rect that then
// contains no point), and the radii its box is painted with, held to that
// box (round_box_radii_held over the painted width and the strip's rows).
// The publication below and the in-place repaint's republication
// (cue_pass_sync_hover) both read it, so a flag's hit box and corners are
// always the ones it was last painted with.
static void place_flag_hit_extent(FlagHitRect& r, const CueDraw& c,
                                  const GuiRect& lane, int x0, int w) {
    const double lo = std::max(c.box_x0, static_cast<double>(x0));
    const double hi = std::min(c.paint_x1, static_cast<double>(x0 + w));
    r.x      = hi > lo ? lo : c.box_x0;
    r.w      = hi > lo ? hi - lo : 0.0;
    r.box_x0 = c.box_x0;
    r.box_x1 = c.paint_x1;
    r.radii  = round_box_radii_held(c.radii, c.paint_x1 - c.box_x0,
                                    static_cast<double>(lane.h));
}

// AN EXIT'S RECORD AT SHARE `share` (FlagWidthMotions): its box painted from
// its place to that share of the width it was captured at, and what the
// cache then shows of it — painted where that box has width and meets the
// pass's columns [x0, x0 + w).
static void lay_exit_width(ExitInk& ink, double share, int x0, int w) {
    CueDraw& d = ink.draw;
    d.paint_x1 = d.box_x0 + std::clamp(share, 0.0, 1.0) * ink.width0;
    ink.painted = d.paint_x1 > d.box_x0 &&
                  std::min(d.paint_x1, static_cast<double>(x0 + w)) >
                      std::max(d.box_x0, static_cast<double>(x0));
    ink.painted_x0 = ink.painted ? d.box_x0 : 0.0;
    ink.painted_x1 = ink.painted ? d.paint_x1 : 0.0;
}

// THE PASS'S BASIS FOR ITS RECORDS (FlagWidthMotions: an exit's, the lane's
// outgoing flags', a Move's): the pass's camera and map. `place_of` a mark's
// exact place by its authored frame through the flags' iterator's own mapping
// (iterate_visible_flags_impl: frame_to_paint_sample on the pass's map, then
// displayed_x_at), `x_of` the exact place of a displayed-domain paint sample
// on the same camera — a mark in the song's time either way. ONE BASIS FOR
// BOTH LANES, the live columns' pass and the `h` view's, so a record stands
// where a flag at its place would.
struct RecordBasis {
    double                                 vp_start = 0.0;
    double                                 spp      = 0.0;
    int64_t                                origin   = 0;
    const std::vector<WarpFrameMapSegment>* map     = nullptr;
    std::optional<double> x_of(double displayed) const {
        if (!(spp > 0.0)) return std::nullopt;
        return displayed_x_at(displayed, vp_start, spp, origin);
    }
    std::optional<double> place_of(double frame) const {
        return x_of(frame_to_paint_sample(frame, map));
    }
};
RecordBasis record_basis(long long viewport_start_sample,
                         long long viewport_end_sample,
                         long long viewport_lattice_origin, int waveform_width,
                         const std::vector<WarpFrameMapSegment>* warp_frame_map) {
    RecordBasis b;
    b.vp_start = static_cast<double>(viewport_start_sample);
    b.spp      = recovered_painter_spp(
        static_cast<int64_t>(viewport_end_sample - viewport_start_sample),
        waveform_width);
    b.origin   = viewport_lattice_origin;
    b.map      = warp_frame_map;
    return b;
}

// THE EXITS' RECORDS ON THIS PASS (FlagWidthMotions): each record's span as
// the pass before painted it joins the pass's spans (cue_pass_changed_rects
// declares them), and the record is laid on its frame's place on the pass's
// basis (RecordBasis), or on its shown place where it was a Move's in flight
// (Exit's `shown`), in the pass's `listing` — its box, its room and its
// label's pens moved by one amount, its width its share's — its new span
// joining too. A record of another listing, or with no place, lands at 0
// and paints nothing.
static void lay_exits(FlagWidthMotions* m, uint64_t listing, int x0, int w,
                      const RecordBasis& basis) {
    if (m == nullptr) return;
    std::vector<std::pair<double, double>>& spans =
        g_cue_pass_scratch.exit_spans;
    const double back = flag_left_of_mark_px();
    for (FlagWidthMotions::Exit& e : m->exits) {
        ExitInk& ink = static_cast<ExitInk&>(*e.ink);
        if (ink.painted) spans.emplace_back(ink.painted_x0, ink.painted_x1);
        ink.painted = false;
        ink.laid    = false;
        const std::optional<double> place =
            !(e.listing == listing) ? std::nullopt
            : e.shown              ? basis.x_of(*e.shown)
                                   : basis.place_of(static_cast<double>(e.frame));
        if (!place) {
            e.spring.land(0.0);
            continue;
        }
        CueDraw& d = ink.draw;
        const double shift = static_cast<double>(x0) + *place - back - d.box_x0;
        d.x = *place;
        d.box_x0 += shift;
        d.box_x1 += shift;
        d.room_x1 += shift;
        for (CueSegment& s : d.seg) s.pen += shift;
        ink.laid = true;
        lay_exit_width(ink, e.spring.value, x0, w);
        if (ink.painted) spans.emplace_back(ink.painted_x0, ink.painted_x1);
    }
}

// THE OUTGOING COLUMN'S RECORD ON THIS PASS (FlagWidthMotions, THE COLUMN'S
// SWITCH): each flag's span as the pass before painted it joins the pass's
// spans (cue_pass_changed_rects declares them), and the flag is laid on its
// frame's place on the pass's basis (RecordBasis: a frame's exact place is
// the picture's, whichever column the frame is of), its box, its
// room and its label's pens moved by one amount, its width the share
// still standing, 1 − s, of the width it was captured at — its new span
// joining too. A flag with no place paints nothing.
static void lay_lane(FlagWidthMotions* m, int x0, int w,
                     const RecordBasis& basis) {
    if (m == nullptr || !m->lane.live || m->lane.outgoing == nullptr) return;
    std::vector<std::pair<double, double>>& spans =
        g_cue_pass_scratch.exit_spans;
    const double back  = flag_left_of_mark_px();
    const double share = 1.0 - m->lane.spring.value;
    LaneInk& lane = static_cast<LaneInk&>(*m->lane.outgoing);
    for (ExitInk& ink : lane.flags) {
        if (ink.painted) spans.emplace_back(ink.painted_x0, ink.painted_x1);
        ink.painted = false;
        ink.laid    = false;
        const std::optional<double> place =
            ink.shown ? basis.x_of(*ink.shown)
                      : basis.place_of(static_cast<double>(ink.draw.key.frame));
        if (!place) continue;
        CueDraw& d = ink.draw;
        const double shift = static_cast<double>(x0) + *place - back - d.box_x0;
        d.x = *place;
        d.box_x0 += shift;
        d.box_x1 += shift;
        d.room_x1 += shift;
        for (CueSegment& sg : d.seg) sg.pen += shift;
        ink.laid = true;
        lay_exit_width(ink, share, x0, w);
        if (ink.painted) spans.emplace_back(ink.painted_x0, ink.painted_x1);
    }
}

// A MOVING FLAG AT ITS SHOWN PLACE (FlagWidthMotions, render.h, A MOVE):
// each cue whose key a Move holds laid at the place it is shown at — the
// held x in the hold posture's flight, else its spring's displayed place on
// the pass's basis — ahead of the crowding, which then takes the flags as
// they stand shown; the x it is laid at kept for the next act
// (`painted_x`). UNDER THE HAND a Move lands: its flag carried by a marker
// drag, or every one while a value drag or a tempo drag stands. A MOVE WHOSE FLAG THIS PASS
// DOES NOT LAY OUT — neither its committed place (the iterator's cull) nor
// its shown place (render_flag_boxes_impl's second admission) on the lane at
// the camera it paints — has no record, as a flag with no pixel has none:
// its marker stands where its committed place is, at once.
static void place_moving_cues(std::vector<CueDraw>& cues,
                              const CueLaneHover& hover,
                              const RecordBasis& basis) {
    FlagWidthMotions* m = hover.widths;
    if (m == nullptr || m->moves.empty()) return;
    if (hover.values_under_hand) {
        m->land_moves();
        return;
    }
    for (CueDraw& c : cues) {
        FlagWidthMotions::Move* mv = m->find_move(c.key);
        if (mv == nullptr) continue;
        if (c.in_drag) {
            const CueKey key = c.key;
            std::erase_if(m->moves, [&](const FlagWidthMotions::Move& r) {
                return r.key == key;
            });
            continue;
        }
        const std::optional<double> x =
            mv->held ? std::optional<double>(mv->shown_x)
                     : basis.x_of(mv->spring.value);
        if (x) c.x = *x;
        mv->painted   = true;
        mv->painted_x = c.x;
    }
    std::erase_if(m->moves, [&](const FlagWidthMotions::Move& mv) {
        if (!(mv.key.listing == hover.listing)) return false;
        for (const CueDraw& c : cues)
            if (c.key == mv.key) return false;
        return true;
    });
}

static void paint_cues(cairo_t* cr, const GuiRect& lane, int x0, int w,
                       std::vector<CueDraw>& cues, double right_wall_x,
                       std::vector<FlagHitRect>* out_hit_rects,
                       std::optional<MarkerStem>* out_stem,
                       const CueLaneHover& hover, const RecordBasis& basis) {
    place_moving_cues(cues, hover, basis);
    std::stable_sort(cues.begin(), cues.end(),
                     [](const CueDraw& a, const CueDraw& b) {
                         return a.x < b.x;
                     });
    lay_flags(cues, x0, w, right_wall_x, gui_font(GuiFace::Label),
              hover.corners, hover.widths, hover.values_under_hand);
    lay_exits(hover.widths, hover.listing, x0, w, basis);
    lay_lane(hover.widths, x0, w, basis);
    // THE LANE'S AT-REST TEST, TAKEN ONCE (FlagWidthMotions, THE COLUMN'S
    // SWITCH): at its first pass over the incoming listing, a quarter of a
    // device px of the widest flag it moves, outgoing or incoming.
    if (FlagWidthMotions* m = hover.widths;
        m != nullptr && m->lane.live && !m->lane.sized &&
        m->lane.listing == hover.listing) {
        double widest = m->lane.outgoing ? m->lane.outgoing->widest : 0.0;
        for (const CueDraw& c : cues)
            if (cue_has_pixel(c, x0, w))
                widest = std::max(widest, c.box_x1 - c.box_x0);
        if (widest > 0.0)
            m->lane.spring.set_min_visible_change(
                FlagWidthMotions::kFlagWidthMinVisiblePx / widest);
        m->lane.sized = true;
    }
    const int n = static_cast<int>(cues.size());
    // THE PASS'S PLACE, kept beside the layout (CuePassScratch), and the
    // counts of its flags painted lit (`hovered`), held (`held`) and short of
    // whole (`partial`).
    g_cue_pass_scratch.lane = lane;
    g_cue_pass_scratch.x0   = x0;
    g_cue_pass_scratch.w    = w;
    g_cue_pass_scratch.hovered = static_cast<int>(
        std::count_if(cues.begin(), cues.end(),
                      [](const CueDraw& c) { return c.hover != 0.0; }));
    g_cue_pass_scratch.held = static_cast<int>(
        std::count_if(cues.begin(), cues.end(), [](const CueDraw& c) {
            return c.hold != FlagHold::None;
        }));
    g_cue_pass_scratch.partial = static_cast<int>(
        std::count_if(cues.begin(), cues.end(), [](const CueDraw& c) {
            return c.paint_x1 != c.box_x1;
        }));

    // ONE CLIP FOR THE WHOLE PASS, THE FLAGS' STRIP'S ROWS over the
    // waveform's columns (the caller's columns, so the clip only gains its
    // rows) — a whole rectangle, the stamp's clip box: the boxes, the texts
    // and the strikes all stand under it, so no flag pixel leaves the strip
    // however far a glyph overshoots (FlagCache's head, paint_handler.h).
    // THE OUTGOING COLUMN'S RECORD FIRST, THEN THE EXITS' RECORDS, THE LIVE
    // FLAGS OVER THEM (FlagWidthMotions). Released after the labels.
    cairo_save(cr);
    cairo_rectangle(cr, static_cast<double>(x0), static_cast<double>(lane.y),
                    static_cast<double>(w > 0 ? w : 0),
                    static_cast<double>(lane.h));
    cairo_clip(cr);
    paint_lane_ink(cr, lane, hover.widths, [](const ExitInk&) { return true; });
    paint_exit_ink(cr, lane, hover.widths, [](const ExitInk&) { return true; });
    paint_cue_ink(cr, lane, cues, [](int) { return true; });
    cairo_restore(cr);

    // THE PUBLICATION, left to right — ON THE FLAG'S EXACT EDGES (architect
    // 2026-11-15, the no-grid rule: a hit box stands on its mark's real
    // edges; FlagHitRect's fields are real x): the very box the pass painted,
    // its corners with it (place_flag_hit_extent), for every flag whose laid
    // box meets the columns — an entering flag's rect its painted part, none
    // at its first frames. The exits' records publish nothing: no press,
    // hover or double tap reaches one.
    for (int i = 0; i < n; ++i) {
        const CueDraw& c = cues[static_cast<std::size_t>(i)];
        if (out_hit_rects) {
            FlagHitRect r;
            r.marker_index = c.index;
            r.key          = c.key;
            r.x  = c.box_x0;
            r.y  = static_cast<double>(lane.y);
            r.w  = c.box_x1 - c.box_x0;
            r.h  = static_cast<double>(lane.h);
            // EACH CELL'S BOUNDARY, its shown text's pen; one whose text the
            // cut dropped, or that is absent, collapses onto the flag's right
            // edge (FlagHitRect's contract), so it takes no press of its own.
            const bool cells = c.segments_are_cells;
            r.iter_lower_boundary_x =
                cells && c.seg[1].shows() ? c.seg[1].pen : c.box_x1;
            r.iter_upper_boundary_x =
                cells && c.seg[2].shows() ? c.seg[2].pen : c.box_x1;
            if (clip_hit_rect_to_waveform_columns(r, x0, w)) {
                place_flag_hit_extent(r, c, lane, x0, w);
                out_hit_rects->push_back(r);
            }
        }
        // THE STEM RECORD: a selected flag under the playhead, its key and
        // its tones (MarkerStem, render.h), a later one replacing it.
        if (out_stem && c.face.selected && c.playhead)
            *out_stem = MarkerStem{c.key, c.face.fill, c.face.hover_fill,
                                   c.face.pressed_fill, c.face.dragged_fill};
    }
}

// (A CUE'S RANK ON ITS FRAME, CueKey's ordinal, is render.h's
// cue_rank_on_frame.)


// The one body both columns' painters call. `label_of(i)` composes the
// marker's display text and `disabled_of(i)` answers its column's disabled
// question (the warp side's effective_disabled, the phase-reset side's bare
// bool); the lambdas survive because the
// columns hold different marker types.
template <typename MarkerVec, typename LabelFn, typename DisabledFn,
          typename CellsFn>
void render_flag_boxes_impl(
    cairo_t* cr,
    GuiRect top_strip_area,
    FlagLaneRects lanes,
    int waveform_width,
    const MarkerVec& markers,
    long long viewport_start_sample,
    long long viewport_end_sample,
    long long viewport_lattice_origin,
    int sample_rate,
    const std::set<int>& selected_set,
    const std::set<int>& red_set,
    LabelFn&& label_of,
    DisabledFn&& disabled_of,
    // The two iteration bound cells marker i paints, or none (IterCellText):
    // the warp column answers through warp_iter_cells and the phase-reset
    // column through phase_iter_cells, each off its own eligibility and its
    // own composer.
    CellsFn&& cells_of,
    std::vector<FlagHitRect>* out_hit_rects,
    std::optional<MarkerStem>* out_stem,
    const std::vector<WarpFrameMapSegment>* warp_frame_map,
    const DragOverlay* drag_overlay,
    // Reaches the LEFT CULL only — it widens the width bound by the two bound
    // cells. Which flags paint cells is the cells lambda's business, so this
    // body never asks whether a given marker is eligible.
    bool iteration_on,
    // THE LANE'S HOVER (CueLaneHover, render.h): the listing every cue's key
    // is taken in, and each cue's hover weight as its face stores it.
    const CueLaneHover& hover) {
    if (out_hit_rects) out_hit_rects->clear();
    if (out_stem)      out_stem->reset();
    if (top_strip_area.w <= 0 || top_strip_area.h <= 0) return;
    if (viewport_end_sample <= viewport_start_sample) return;
    if (sample_rate <= 0) return;
    const GuiRect lane = lanes.marker_lane;
    if (lane.h <= 0) return;

    cairo_save(cr);
    // THE PASS PAINTS INSIDE THE WAVEFORM'S COLUMNS (clip_to_waveform_columns
    // above, architect 2026-09-26): a cue running past the last column is
    // cut off there. Released by the pass's closing restore.
    clip_to_waveform_columns(cr, lanes.columns_x, waveform_width,
                             top_strip_area.y, top_strip_area.h);
    // THE LABEL FACE for the whole pass (gui_font.h: GuiFace::Label),
    // every run carrying it (text_shape.h).
    const GuiFont font = gui_font(GuiFace::Label);
    // The pass's kept scratch (CuePassScratch), emptied for this pass.
    std::vector<CueDraw>& cues = g_cue_pass_scratch.cues;
    cues.clear();
    // THE WALL ON THE RIGHT, the iterator's (lay_flags' crowding).
    double right_wall_x = std::numeric_limits<double>::infinity();

    const auto add_cue = [&](int i, double exact_x) {
            CueDraw c;
            c.index = i;
            c.x     = exact_x;
            // ITS KEY AND ITS HOVER WEIGHT (CueKey, CueLaneHover): its
            // authored frame and its rank among the store's markers on that
            // frame, in the pass's listing.
            c.key   = CueKey{hover.listing,
                             markers[static_cast<std::size_t>(i)].time_frame,
                             cue_rank_on_frame(markers, i)};
            c.hover = hover.weight_of ? hover.weight_of(c.key) : 0.0;
            c.hold  = hover.hold_of(c.key);
            const IterCellText cells = cells_of(i);
            const bool dis = disabled_of(i);
            const bool red = red_set.count(i) > 0;
            const bool sel = selected_set.count(i) > 0;
            // THE SELECTION IS THE FLAG'S SHAPE, enabled or disabled
            // (2026-11-11), AND ITS LOOK, the selected look where enabled
            // and the selected disabled look where disabled (2026-12-04;
            // resolve_flag_face's table), the playhead on it or not; under the playhead a selected
            // flag's tones are the playhead's line's (MarkerStem).
            c.face     = resolve_flag_face(GuiFlagSide::Live, dis, red, sel);
            c.playhead = hover.is_playhead(i);
            // A MARKER DRAG CARRYING IT lands its enter (FlagWidthMotions).
            c.in_drag = drag_overlay != nullptr &&
                        drag_overlay->indices != nullptr &&
                        std::find(drag_overlay->indices->begin(),
                                  drag_overlay->indices->end(),
                                  i) != drag_overlay->indices->end();

            // THE SEGMENTS: the payload label (the column's composer, the cut
            // inside it), then the two bound cells where they paint — each
            // shaped on the label face, their whole advance the flag's
            // label (flag_label_advance; the box and the pens are the pass's,
            // lay_flags). A TIE FOLLOWER'S CELLS are inert (architect
            // 2026-09-19: the leader's numbers, not this marker's to author).
            const CueRun payload = text_shape::memoized_run(font, label_of(i));
            const IterCellLayout cl = measure_iter_cells(font, cells);
            const bool present[3] = {true, cells.present, cells.present};
            const double widths[3] = {payload->width_px, cl.lower_w,
                                      cl.upper_w};
            c.label_w = flag_label_advance(widths, present);
            for (int s = 0; s < 3; ++s) {
                CueSegment& seg = c.seg[static_cast<std::size_t>(s)];
                if (!present[s]) continue;
                seg.present  = true;
                seg.run      = s == 0 ? payload
                             : s == 1 ? cl.lower_run : cl.upper_run;
                seg.inert = s > 0 && cells.follower;
                // A COINCIDENT MARKER'S EVERY SEGMENT IS STRUCK (its face,
                // resolve_flag_face's table), the bound cells with the payload.
                seg.struck = c.face.struck;
            }
            cues.push_back(std::move(c));
        };
    const double cull_width = marker_flag_max_width_px(iteration_on);
    iterate_visible_flags_impl(waveform_width, markers,
                               viewport_start_sample, viewport_end_sample,
                               viewport_lattice_origin,
                               warp_frame_map, drag_overlay,
                               // `iteration_on` widens the bound by the two
                               // cells; the reasoning is at the bound.
                               cull_width, add_cue, right_wall_x);

    // THE RECORDS' PLACE (RecordBasis): on this pass's basis and map.
    const RecordBasis basis =
        record_basis(viewport_start_sample, viewport_end_sample,
                     viewport_lattice_origin, waveform_width, warp_frame_map);
    // A MOVING FLAG IS ADMITTED BY ITS SHOWN PLACE TOO (render.h's
    // FlagWidthMotions, A MOVE): the iterator culls at the committed frame,
    // so a Move whose flag is shown on the lane while its committed place
    // lies off it (an undone drag whose old place the camera has not yet
    // brought in) is laid here, by the iterator's own width bound about its
    // shown place, the cue built by the same body; place_moving_cues then
    // lays it at its shown place and drops a Move only where neither place
    // admitted it.
    if (hover.widths != nullptr) {
        for (const FlagWidthMotions::Move& mv : hover.widths->moves) {
            if (!(mv.key.listing == hover.listing)) continue;
            bool laid = false;
            for (const CueDraw& c : cues)
                if (c.key == mv.key) {
                    laid = true;
                    break;
                }
            if (laid) continue;
            const auto first = std::lower_bound(
                markers.begin(), markers.end(), mv.key.frame,
                [](const auto& m, int64_t f) { return m.time_frame < f; });
            const std::size_t i =
                static_cast<std::size_t>(first - markers.begin()) +
                static_cast<std::size_t>(mv.key.ordinal);
            if (i >= markers.size() || markers[i].time_frame != mv.key.frame)
                continue;
            const std::optional<double> shown =
                mv.held ? std::optional<double>(mv.shown_x)
                        : basis.x_of(mv.spring.value);
            if (!shown ||
                !flag_place_admitted(*shown,
                                     static_cast<int>(std::nearbyint(*shown)),
                                     waveform_width, cull_width))
                continue;
            const std::optional<double> committed =
                basis.place_of(static_cast<double>(mv.key.frame));
            if (committed) add_cue(static_cast<int>(i), *committed);
        }
    }
    paint_cues(cr, lane, lanes.columns_x, waveform_width, cues, right_wall_x,
               out_hit_rects, out_stem, hover, basis);
    cairo_restore(cr);
}

} // namespace

// THE TRIM'S TWO FLAGS (render.h's THE TRIM'S TWO FLAGS, the rule): each
// laid as a marker's flag is, in the ruler's strip — its left edge its place
// less half the stem, the box running right, the two in place order and the
// left one ended short of the right one's box by lay_flags' own arithmetic,
// the right one whole; its corners flag_radii's; its label by the markers'
// one rule (lay_flag_label) on a CueDraw of its own; its fill as flag_tone
// makes a marker's.
TrimFlagsLayout lay_trim_flags(double begin_place, double end_place,
                               const GuiRect& strip,
                               const std::array<TrimFlagState, 2>& state) {
    TrimFlagsLayout out;
    const GuiFont font = gui_font(GuiFace::Label);
    const double pad  = static_cast<double>(flag_pad_px());
    const double gap  = static_cast<double>(flag_crowd_gap_px());
    const double stub = static_cast<double>(flag_stub_px());
    const double back = flag_left_of_mark_px();
    const double h    = static_cast<double>(strip.h);
    const std::array<double, 2> places{begin_place, end_place};
    // THE LEFT FLAG, the one the crowding cuts: Begin, but where a spring's
    // overshoot carries End's place left of Begin's (the crossed pair, no arm
    // of its own). ON ONE PLACE Begin is the left one and End "the next", the
    // paint order's own (End painted over Begin, paint_trim_flags; the press
    // End first, trim_flag_at), so Begin is the stub under End as a
    // coincident marker pair's first member is under its second.
    const int left = end_place < begin_place ? 1 : 0;
    for (int slot = 0; slot < 2; ++slot) {
        const TrimFlagState& s = state[static_cast<std::size_t>(slot)];
        TrimFlagLaid& f = out.flag[static_cast<std::size_t>(slot)];
        CueDraw c;
        c.face = resolve_flag_face(GuiFlagSide::Live, /*disabled=*/false,
                                   /*strike=*/false, s.selected);
        c.hold = s.hold;
        c.seg[0].present = true;
        c.seg[0].run = text_shape::memoized_run(
            font, slot == 1 ? kTrimFlagEndLabel : kTrimFlagBeginLabel);
        const double label_w = c.seg[0].run->width_px;
        // THE BOX, lay_flags' arithmetic: from its place less half the stem
        // rightward over its pads and its label; the left flag ending the
        // crowding gap short of the right one's left edge where its full box
        // would reach past that, never narrower than the stub; the right one
        // whole, no wall past it (the strip's clip cuts it at the canvas's
        // columns).
        f.place  = places[static_cast<std::size_t>(slot)];
        f.box_x0 = f.place - back;
        const double full = f.box_x0 + pad + label_w + pad;
        f.box_x1 = full;
        if (slot == left) {
            const double next =
                places[static_cast<std::size_t>(1 - slot)] - back;
            f.box_x1 = std::min(full, std::max(f.box_x0 + stub, next - gap));
        }
        f.cut    = f.box_x1 < full;
        c.box_x0 = f.box_x0;
        c.box_x1 = f.box_x1;
        c.cut    = f.cut;
        // THE CORNERS, the markers' table's values (trim_flag_state_corner,
        // held to the strip), or a morph's value where one runs (the
        // record's, `s.corner`; FlagCornerMorphs): the markers' four
        // (flag_radii — the bottom-left square on the place, a cut flag's
        // two right ones the connected group's inner corner), held to the
        // box.
        c.corner = s.corner >= 0.0 ? s.corner : trim_flag_state_corner(s, h);
        f.corner = std::min(c.corner, h / 2.0);
        f.radii  = round_box_radii_held(flag_radii(c), f.box_x1 - f.box_x0, h);
        // THE LABEL, the pad inside both ends (lay_flag_label).
        lay_flag_label(c, font, f.box_x0 + pad, f.box_x1 - pad);
        f.shown_glyphs = c.seg[0].shown_glyphs;
        f.ellipsized   = c.seg[0].ellipsized;
        f.shown_w      = c.seg[0].shown_w;
        f.pen          = c.seg[0].pen;
        // THE FILL AS PAINTED (flag_tone's rule) and the text's ink.
        if (s.hold == FlagHold::Pressed) {
            f.tone_a = c.face.pressed_fill;
            f.tone_b = c.face.pressed_fill;
        } else if (s.hold == FlagHold::Dragged) {
            f.tone_a = c.face.dragged_fill;
            f.tone_b = c.face.dragged_fill;
        } else {
            f.tone_a = c.face.fill;
            f.tone_b = c.face.hover_fill;
            f.tone_t = s.hover;
        }
        f.tone_word =
            stamp_tone_word(StampTone(f.tone_a, f.tone_b, f.tone_t));
        f.ink    = c.face.ink;
        f.stands = true;
    }
    return out;
}

void paint_trim_flags(cairo_t* cr, const TrimFlagsLayout& layout,
                      const GuiRect& strip, int x0, int w) {
    if (strip.h <= 0 || w <= 0) return;
    const GuiFont font = gui_font(GuiFace::Label);
    const double y0 = static_cast<double>(strip.y);
    const double y1 = static_cast<double>(strip.y + strip.h);
    const double base = y0 + trim_flag_baseline_px();
    cairo_save(cr);
    cairo_rectangle(cr, static_cast<double>(x0), y0, static_cast<double>(w),
                    static_cast<double>(strip.h));
    cairo_clip(cr);
    CoverageStampPass boxes;
    boxes.begin(cr);
    for (const TrimFlagLaid& f : layout.flag) {
        if (!f.stands) continue;
        boxes.round_box(f.box_x0, y0, f.box_x1, y1, f.radii,
                        StampTone(f.tone_a, f.tone_b, f.tone_t));
    }
    boxes.end();
    for (int slot = 0; slot < 2; ++slot) {
        const TrimFlagLaid& f = layout.flag[static_cast<std::size_t>(slot)];
        if (!f.stands) continue;
        CueSegment s;
        s.present      = true;
        s.run          = text_shape::memoized_run(
            font, slot == 1 ? kTrimFlagEndLabel : kTrimFlagBeginLabel);
        s.shown_glyphs = f.shown_glyphs;
        s.ellipsized   = f.ellipsized;
        s.shown_w      = f.shown_w;
        s.pen          = f.pen;
        show_flag_label(cr, s, font, base, f.ink);
    }
    cairo_restore(cr);
}

bool trim_flags_paint_alike(const TrimFlagLaid& a, const TrimFlagLaid& b) {
    if (a.stands != b.stands) return false;
    if (!a.stands) return true;
    const auto same_color = [](const GuiColor& p, const GuiColor& q) {
        return p.r == q.r && p.g == q.g && p.b == q.b;
    };
    return a.box_x0 == b.box_x0 && a.box_x1 == b.box_x1 &&
           a.radii.top_left == b.radii.top_left &&
           a.radii.top_right == b.radii.top_right &&
           a.radii.bottom_right == b.radii.bottom_right &&
           a.radii.bottom_left == b.radii.bottom_left &&
           a.tone_word == b.tone_word && same_color(a.ink, b.ink) &&
           a.shown_glyphs == b.shown_glyphs && a.ellipsized == b.ellipsized &&
           a.shown_w == b.shown_w && a.pen == b.pen;
}

void render_flags(cairo_t* cr,
                  GuiRect top_strip_area,
                  FlagLaneRects lanes,
                  int waveform_width,
                  const std::vector<GuiWarpMarker>& markers,
                  long long viewport_start_sample,
                  long long viewport_end_sample,
                  long long viewport_lattice_origin,
                  int sample_rate,
                  const std::set<int>& selected_set,
                  const std::set<int>& red_set,
                  bool iteration_on,
                  std::vector<FlagHitRect>* out_hit_rects,
                  std::optional<MarkerStem>* out_stem,
                  const std::vector<WarpFrameMapSegment>* warp_frame_map,
                  const DragOverlay* drag_overlay,
                  const CueLaneHover& hover) {
    render_flag_boxes_impl(
        cr, top_strip_area, lanes, waveform_width, markers,
        viewport_start_sample, viewport_end_sample,
        viewport_lattice_origin, sample_rate,
        selected_set, red_set,
        // THE PAINTED COMPOSER (flag_display_text, render.h): the tempo's
        // base and its whole chain, the scale capped to `*N.NN`, and the
        // bounds are the two cells beside it. The editor seeds from the UNCUT
        // sibling, flag_text, so nothing a commit reads passes through here.
        [&](int i) { return flag_display_text(markers, i); },
        // The warp column's disabled verdict is the one participation owner's
        // (the marker's own flag, 2026-10-29).
        [&](int i) { return effective_disabled(markers, i); },
        // The two bound cells, on exactly the markers the sweep reads
        // (warp_iter_cells above), and none outside the mode.
        [&](int i) { return warp_iter_cells(markers, i, iteration_on); },
        out_hit_rects, out_stem, warp_frame_map, drag_overlay,
        iteration_on, hover);
}

void render_phase_reset_flags(cairo_t* cr,
                            GuiRect top_strip_area,
                            FlagLaneRects lanes,
                            int waveform_width,
                            const std::vector<GuiPhaseResetMarker>& phase_resets,
                            long long viewport_start_sample,
                            long long viewport_end_sample,
                            long long viewport_lattice_origin,
                            int sample_rate,
                            const std::set<int>& selected_set,
                            bool iteration_on,
                            std::vector<FlagHitRect>* out_hit_rects,
                            std::optional<MarkerStem>* out_stem,
                            const std::vector<WarpFrameMapSegment>* warp_frame_map,
                            const DragOverlay* drag_overlay,
                            const CueLaneHover& hover) {
    // NO RESET IS STRUCK (architect 2026-11-17: "phase resets should get no
    // strike b/c they effectively collapse to 1 in the engine already"): the
    // shared pass's strike set is empty on this column.
    static const std::set<int> kNoStrike;
    render_flag_boxes_impl(
        cr, top_strip_area, lanes, waveform_width,
        phase_resets,
        viewport_start_sample, viewport_end_sample,
        viewport_lattice_origin, sample_rate,
        selected_set, kNoStrike,
        // A phase reset authors no payload, so its flag carries the display-only
        // token (render.h owns it and what it reads). It reaches the pass
        // whole: no byte cap is shared across the columns (2026-09-19) and
        // this column has nothing to cut — the token is five bytes by ruling.
        [&](int) { return std::string(kPhaseResetLaneToken); },
        // The bool is the whole verdict on this column.
        [&](int i) { return phase_resets[i].disabled; },
        // THE TWO BOUND CELLS, on exactly the resets the sweep reads
        // (phase_iter_cells above), and none outside the mode. The bracket is
        // a HOP bracket here — the reset's position walked along the analysis
        // lattice — so the cells carry the signed integer and no decimals,
        // which is what tells the two columns' cells apart at a glance.
        [&](int i) { return phase_iter_cells(phase_resets, i, iteration_on); },
        out_hit_rects, out_stem, warp_frame_map, drag_overlay,
        iteration_on, hover);
}

void render_history_diff_flags(
        cairo_t* cr,
        GuiRect top_strip_area,
        FlagLaneRects lanes,
        int waveform_width,
        const std::vector<HistoryDiffFlag>& flags,
        long long viewport_start_sample,
        long long viewport_end_sample,
        long long viewport_lattice_origin,
        int focus_index,
        const std::set<int>& selected,
        std::vector<FlagHitRect>* out_hit_rects,
        std::optional<MarkerStem>* out_stem,
        const std::vector<WarpFrameMapSegment>* warp_frame_map,
        const CueLaneHover& hover) {
    // The same clear-first contract the two marker painters carry: this pass is
    // the SOLE producer of both stashes while the history mode stands, so a
    // frame that paints nothing must leave nothing claimable behind.
    if (out_hit_rects) out_hit_rects->clear();
    if (out_stem)      out_stem->reset();
    if (top_strip_area.w <= 0 || top_strip_area.h <= 0) return;
    if (viewport_end_sample <= viewport_start_sample) return;

    const GuiRect lane = lanes.marker_lane;
    if (lane.h <= 0) return;

    cairo_save(cr);
    // The waveform's columns are this pass's clip too, the live lane's rule
    // (clip_to_waveform_columns, architect 2026-09-26).
    clip_to_waveform_columns(cr, lanes.columns_x, waveform_width,
                             top_strip_area.y, top_strip_area.h);
    // The label face for the pass, exactly as render_flag_boxes_impl names
    // it (gui_font.h).
    const GuiFont font = gui_font(GuiFace::Label);

    // THE LEFT CULL'S BOUND, DERIVED FROM THIS COMMIT'S OWN TEXT rather than
    // from the marker lane's own worst case, because NO COMPOSER CAPS THESE
    // LABELS (the crowding cuts a flag where its neighbor stands, lay_flags,
    // whatever its text).
    // The live lane cuts a warp cue's TEMPO SCALE, not free text
    // (flag_display_text: the scale capped to `*N.NN` and, where a scale
    // stands, the label definition after it, the `...` standing for whatever
    // was cut — a scale spells min-4 and can run long, and an uncapped one
    // would swamp its neighbors; a cue with no scale paints its whole
    // payload, label definition included); a diff flag's label is the
    // SIDECAR'S OWN TOKEN (history_diff_label), and cutting it would throw
    // away the one thing the flag exists to show — a `chorus=1.05` cut at six
    // bytes would read `chorus...`, which names the label and not the value.
    // So the text is composed whole and the bound follows
    // it: one byte at the face's widest advance (gui_font_advance_bound_px)
    // is the same over-estimate marker_flag_max_width_px makes, and
    // an over-estimate is exactly what a cull bound must be. An item's label
    // is both its sides' texts (an absent side's is empty).
    double widest_bytes = 0.0;
    for (const HistoryDiffFlag& f : flags) {
        const double n = static_cast<double>(f.then_label.size() +
                                             f.now_label.size());
        if (n > widest_bytes) widest_bytes = n;
    }
    const double cull_width_px =
        widest_bytes * gui_font_advance_bound_px(font) +
        // The flag's two pads and the gap between a changed item's two
        // texts. A bound must never under-state, and the widest item in a
        // commit may be a changed one.
        static_cast<double>(2 * flag_pad_px() + flag_segment_gap_px());

    // The pass's kept scratch (CuePassScratch), emptied for this pass.
    std::vector<CueDraw>& cues = g_cue_pass_scratch.cues;
    cues.clear();
    // THE WALL ON THE RIGHT, the iterator's (lay_flags' crowding).
    double right_wall_x = std::numeric_limits<double>::infinity();

    iterate_visible_flags_impl(
        waveform_width, flags,
        viewport_start_sample, viewport_end_sample,
        viewport_lattice_origin,
        warp_frame_map,
        // NO DRAG OVERLAY: the mode consumes every authoring gesture, so no
        // marker drag can be in flight while this pass runs — and a diff flag is
        // not a marker in any store, so nothing could index it anyway.
        /*drag_overlay=*/nullptr,
        cull_width_px,
        [&](int i, double exact_x) {
            const HistoryDiffFlag& f = flags[static_cast<std::size_t>(i)];
            // A flag with neither half is not constructible by the builder
            // (rebuild_history_diff_flags); the guard keeps a degenerate one
            // from publishing a zero-width claim.
            if (!f.removed && !f.added) return;
            // THE MODE'S OWN FOCUS AND ITS OWN SELECTION, never the live one:
            // either SELECTS the item (the declaration says why), and a
            // selected item under the playhead publishes the stem record
            // (resolve_flag_face's table, the live lane's rule).
            const bool selected_item =
                (i == focus_index) || (selected.count(i) != 0);
            // THE ITEM'S LOOK (architect 2026-11-11;
            // resolve_flag_face's history rows): removed, added or changed —
            // never its lines' disable bits, which the labels' `#` shows.
            const GuiFlagSide side = !f.added   ? GuiFlagSide::Removed
                                     : !f.removed ? GuiFlagSide::Added
                                                  : GuiFlagSide::Changed;
            // ONE FLAG, ITS SIDES' LABELS AS SEGMENTS (architect 2026-11-11:
            // "the label reference with a line through it, and then pass
            // next to that"): the older side's text first, then the newer
            // side's, in the live lane's measure (flag_label_advance) — the
            // segment gap between a changed item's two. Each segment STRUCK
            // on its own side's row (resolve_flag_face: the older text's the
            // REMOVED row's, always; the newer text's the ADDED row's,
            // never), in its flag's ink. No segment is a bound cell
            // (segments_are_cells).
            CueDraw c;
            c.index = i;
            c.x     = exact_x;
            // ITS KEY AND ITS HOVER WEIGHT (CueKey, CueLaneHover): the
            // item's frame and its rank among the items on it, in the
            // listing of the commit shown.
            c.key   = CueKey{hover.listing, f.time_frame,
                             cue_rank_on_frame(flags, i)};
            c.hover = hover.weight_of ? hover.weight_of(c.key) : 0.0;
            c.hold  = hover.hold_of(c.key);
            c.face  = resolve_flag_face(side, /*disabled=*/false,
                                        /*strike=*/false, selected_item);
            c.playhead = hover.is_playhead(i);
            c.segments_are_cells = false;
            struct SideText {
                const std::string* text;
                GuiFlagSide        side;
            };
            SideText texts[2] = {};
            int count = 0;
            if (f.removed)
                texts[count++] = SideText{&f.then_label, GuiFlagSide::Removed};
            if (f.added)
                texts[count++] = SideText{&f.now_label, GuiFlagSide::Added};
            CueRun runs[2];
            bool   present[3] = {false, false, false};
            double widths[3]  = {0.0, 0.0, 0.0};
            for (int s = 0; s < count; ++s) {
                runs[s]    = text_shape::memoized_run(font, *texts[s].text);
                present[s] = true;
                widths[s]  = runs[s]->width_px;
            }
            c.label_w = flag_label_advance(widths, present);
            for (int s = 0; s < count; ++s) {
                CueSegment& seg = c.seg[static_cast<std::size_t>(s)];
                seg.present = true;
                seg.run     = runs[s];
                seg.struck  = resolve_flag_face(texts[s].side,
                                                /*disabled=*/false,
                                                /*strike=*/false,
                                                selected_item)
                                  .struck;
            }
            cues.push_back(std::move(c));
        },
        right_wall_x);

    // THE LANE'S OUTGOING FLAGS STAND ON THE `h` VIEW'S LANE (render.h's THE
    // COLUMN'S SWITCH; architect 2026-12-04, of the view: "it should work
    // like going into warp or phase"): at the view's every edge the outgoing
    // flags collapse under the incoming items, each at its frame's exact
    // place by the live pass's own mapping (RecordBasis), on this pass's
    // basis and map. No exit of a flag's own stands here (the view's pass
    // lands each flag's record; nothing in the view asks one).
    paint_cues(cr, lane, lanes.columns_x, waveform_width, cues, right_wall_x,
               out_hit_rects, out_stem, hover,
               record_basis(viewport_start_sample, viewport_end_sample,
                            viewport_lattice_origin, waveform_width,
                            warp_frame_map));
    cairo_restore(cr);
}

// THE CUE PASS'S OWN CHANGE (architect 2026-11-16, the beats; the contract
// at the declarations, render.h).
namespace {

// Whether two laid-out flags PAINT ALIKE: every input paint_cue_ink reads
// of a flag but its place in the order — its box's two edges and its four
// radii, its fill and its hovered, pressed and dragged fills, its inks,
// its hover weight and its hold (the fill as painted), its width as painted
// (an enter's or a resize's, FlagWidthMotions), and each segment's
// presence, run, pen,
// shown part, look and strike;
// `segments_are_cells` beside them, which no pixel reads but the published
// hit rect does (FlagHitRect's two boundaries), so that "no flag differs"
// also says "no published rect differs". THE RUN IS COMPARED BY HANDLE: a
// run is one memoized shaping (CueRun), and the kept previous layout holds
// its handles, so one handle is one text on one face and a re-shaped equal
// text only reads as a difference. THE EXACT PLACE `x` is compared too, the
// place the flag's edges are laid from. NOT COMPARED: `playhead`, which
// paints no pixel of the lane (the playhead's line's tone it gives is the
// rebuild's stem record's own damage, maybe_rebuild_flag_cache's tail).
bool cue_paints_alike(const CueDraw& a, const CueDraw& b) {
    const auto same_color = [](const GuiColor& p, const GuiColor& q) {
        return p.r == q.r && p.g == q.g && p.b == q.b;
    };
    if (a.x != b.x || a.box_x0 != b.box_x0 || a.box_x1 != b.box_x1 ||
        a.paint_x1 != b.paint_x1 ||
        a.radii.top_left != b.radii.top_left ||
        a.radii.top_right != b.radii.top_right ||
        a.radii.bottom_right != b.radii.bottom_right ||
        a.radii.bottom_left != b.radii.bottom_left ||
        a.segments_are_cells != b.segments_are_cells ||
        !same_color(a.face.fill, b.face.fill) ||
        !same_color(a.face.hover_fill, b.face.hover_fill) ||
        !same_color(a.face.pressed_fill, b.face.pressed_fill) ||
        !same_color(a.face.dragged_fill, b.face.dragged_fill) ||
        a.hold != b.hold ||
        !same_color(a.face.ink, b.face.ink) ||
        !same_color(a.face.inert_ink, b.face.inert_ink) ||
        a.hover != b.hover)
        return false;
    for (std::size_t s = 0; s < a.seg.size(); ++s) {
        const CueSegment& p = a.seg[s];
        const CueSegment& q = b.seg[s];
        if (p.present != q.present) return false;
        if (!p.present) continue;
        if (p.run != q.run || p.pen != q.pen ||
            p.shown_glyphs != q.shown_glyphs || p.ellipsized != q.ellipsized ||
            p.inert != q.inert || p.struck != q.struck)
            return false;
    }
    return true;
}

// THE PIXELS ONE FLAG CAN PAINT: its box, the real interval [box_x0,
// box_x1] of window x — past it an enter's overshoot or a resize's width
// (cue_ink_x1) — widened
// into [lo, hi]: the label stands inside its pads and the strip's rows
// bound every glyph (paint_cues' clip), so the box is the whole of what the
// flag paints and what it covers.
void widen_to_cue(const CueDraw& c, double& lo, double& hi) {
    lo = std::min(lo, c.box_x0);
    hi = std::max(hi, cue_ink_x1(c));
}

}  // namespace

void cue_pass_keep_previous() {
    std::swap(g_cue_pass_scratch.cues, g_cue_pass_scratch.previous);
    g_cue_pass_scratch.cues.clear();
    g_cue_pass_scratch.hovered = 0;
    g_cue_pass_scratch.held    = 0;
    g_cue_pass_scratch.partial = 0;
    g_cue_pass_scratch.exit_spans.clear();
}

void cue_pass_changed_rects(FlagLaneRects lanes, int waveform_width,
                            std::vector<GuiRect>& out) {
    const GuiRect lane = lanes.marker_lane;
    const int     x0   = lanes.columns_x;
    if (lane.h <= 0 || waveform_width <= 0) return;
    const std::vector<CueDraw>& now = g_cue_pass_scratch.cues;
    const std::vector<CueDraw>& was = g_cue_pass_scratch.previous;
    // The previous flags by marker index (one flag a marker, the iterator's
    // walk), each with its position in the previous painted order.
    std::vector<std::pair<int, int>>& order = g_cue_pass_scratch.order;
    std::vector<unsigned char>&       kept  = g_cue_pass_scratch.kept;
    order.clear();
    kept.assign(was.size(), 0);
    for (std::size_t p = 0; p < was.size(); ++p)
        order.emplace_back(was[p].index, static_cast<int>(p));
    std::sort(order.begin(), order.end());

    // One rect for a flag's previous and present boxes together (either
    // may be absent): the hull of the real interval, cut to the waveform's
    // columns as the pass's clip cuts the ink, over the strip's rows — the
    // rows paint_cues' one clip holds every flag pixel to.
    const auto declare = [&](const CueDraw* before, const CueDraw* after) {
        double lo = std::numeric_limits<double>::infinity();
        double hi = -std::numeric_limits<double>::infinity();
        if (before) widen_to_cue(*before, lo, hi);
        if (after)  widen_to_cue(*after, lo, hi);
        const int c0 = std::max(x0, static_cast<int>(std::floor(lo)));
        const int c1 = std::min(x0 + waveform_width,
                                static_cast<int>(std::ceil(hi)));
        if (c1 > c0) out.push_back(GuiRect{c0, lane.y, c1 - c0, lane.h});
    };

    // The present flags in painted order, each against the previous flag of
    // its marker index. THE ORDER: two flags that paint alike in both passes
    // hold their boxes and their indexes, and the painted order is by place
    // and then by index (paint_cues' stable sort over the store's order), so
    // they hold their order too; a pair whose order flipped is declared, both
    // flags, whatever the comparison said of each (the flip means one of
    // them moved, and what it changes lies in that one's two boxes). A
    // flag whose NEIGHBOR moved and cut it (or freed it) differs in its own
    // box, so the crowding's every consequence is a flag that differs.
    int last_i = -1;
    int last_p = -1;
    for (std::size_t i = 0; i < now.size(); ++i) {
        const auto it = std::lower_bound(order.begin(), order.end(),
                                         std::make_pair(now[i].index, 0));
        if (it == order.end() || it->first != now[i].index) {
            declare(nullptr, &now[i]);   // a flag that entered
            continue;
        }
        const int p = it->second;
        kept[static_cast<std::size_t>(p)] = 1;
        bool differs = !cue_paints_alike(was[static_cast<std::size_t>(p)],
                                         now[i]);
        if (last_i >= 0 && p < last_p) {
            differs = true;
            declare(&was[static_cast<std::size_t>(last_p)],
                    &now[static_cast<std::size_t>(last_i)]);
        }
        if (differs) declare(&was[static_cast<std::size_t>(p)], &now[i]);
        last_i = static_cast<int>(i);
        last_p = p;
    }
    for (std::size_t p = 0; p < was.size(); ++p)
        if (!kept[p]) declare(&was[p], nullptr);   // a flag that left
    // THE EXITS' RECORDS (FlagWidthMotions): each span the pass before
    // painted one at and this pass paints one at (lay_exits), whole.
    for (const std::pair<double, double>& sp : g_cue_pass_scratch.exit_spans) {
        const int c0 = std::max(x0, static_cast<int>(std::floor(sp.first)));
        const int c1 = std::min(x0 + waveform_width,
                                static_cast<int>(std::ceil(sp.second)));
        if (c1 > c0) out.push_back(GuiRect{c0, lane.y, c1 - c0, lane.h});
    }
}

// THE LANE'S HOVER BETWEEN REBUILDS (the contract at the declarations,
// render.h; architect 2026-11-21).
bool cue_pass_holds(const CueKey& key) {
    for (const CueDraw& c : g_cue_pass_scratch.cues)
        if (c.key == key) return true;
    return false;
}

int cue_pass_hovered_cues() { return g_cue_pass_scratch.hovered; }

int cue_pass_held_cues() { return g_cue_pass_scratch.held; }

int cue_pass_partial_cues() { return g_cue_pass_scratch.partial; }

bool cue_pass_painted_whole(const CueKey& key) {
    for (const CueDraw& c : g_cue_pass_scratch.cues)
        if (c.key == key) return c.paint_x1 == c.box_x1;
    return true;
}

void cue_pass_capture_exits(FlagWidthMotions& m,
                            const std::vector<CueKey>& keys,
                            const std::vector<FlagWidthMotions::Move>& moving) {
    if (!gui_animators_enabled()) return;
    const CuePassScratch& sc = g_cue_pass_scratch;
    for (const CueKey& key : keys) {
        if (m.exits.size() >= FlagWidthMotions::kCapacity) return;
        const CueDraw* found = nullptr;
        for (const CueDraw& c : sc.cues)
            if (c.key == key) {
                found = &c;
                break;
            }
        if (found == nullptr) continue;
        // ITS WIDTH AS PAINTED, and a pixel on the pass's columns.
        const double w0 = found->paint_x1 - found->box_x0;
        if (!(w0 > 0.0) ||
            !(std::min(found->paint_x1, static_cast<double>(sc.x0 + sc.w)) >
              std::max(found->box_x0, static_cast<double>(sc.x0))))
            continue;
        std::shared_ptr<ExitInk> ink = std::make_shared<ExitInk>();
        ink->draw   = *found;
        ink->width0 = w0;
        FlagWidthMotions::Exit e;
        e.listing = key.listing;
        e.frame   = key.frame;
        for (const FlagWidthMotions::Move& mv : moving)
            if (mv.key == key)
                e.shown = mv.held ? mv.shown_place : mv.spring.value;
        e.spring.animate_to(0.0, 1.0,
                            FlagWidthMotions::kFlagWidthMinVisiblePx / w0);
        e.ink = std::move(ink);
        m.exits.push_back(std::move(e));
    }
}

std::shared_ptr<FlagLaneInk> cue_pass_capture_lane(
        uint64_t listing, const std::vector<FlagWidthMotions::Move>& moving) {
    const CuePassScratch& sc = g_cue_pass_scratch;
    std::shared_ptr<LaneInk> ink = std::make_shared<LaneInk>();
    ink->listing = listing;
    for (const CueDraw& c : sc.cues) {
        if (!(c.key.listing == listing)) continue;
        // ITS WIDTH AS PAINTED, and a pixel on the pass's columns.
        const double w0 = c.paint_x1 - c.box_x0;
        if (!(w0 > 0.0) ||
            !(std::min(c.paint_x1, static_cast<double>(sc.x0 + sc.w)) >
              std::max(c.box_x0, static_cast<double>(sc.x0))))
            continue;
        ExitInk f;
        f.draw   = c;
        f.width0 = w0;
        for (const FlagWidthMotions::Move& mv : moving)
            if (mv.key == c.key)
                f.shown = mv.held ? mv.shown_place : mv.spring.value;
        ink->flags.push_back(std::move(f));
        ink->widest = std::max(ink->widest, w0);
    }
    ink->count = ink->flags.size();
    return ink;
}

FlagHold cue_pass_painted_hold(const CueKey& key) {
    for (const CueDraw& c : g_cue_pass_scratch.cues)
        if (c.key == key) return c.hold;
    return FlagHold::None;
}

double cue_pass_painted_corner(const CueKey& key) {
    for (const CueDraw& c : g_cue_pass_scratch.cues)
        if (c.key == key) return c.corner;
    return -1.0;
}

double cue_pass_painted_hover(const CueKey& key) {
    for (const CueDraw& c : g_cue_pass_scratch.cues)
        if (c.key == key) return c.hover;
    return 0.0;
}

const std::vector<CueKey>& cue_pass_hover_changed() {
    return g_cue_pass_scratch.hover_changed;
}

namespace {

// THE REGIONS OF THE FLAGS WHOSE WEIGHT OR HOLD AS PAINTED IS NOT `hover`'s
// NOW, into the scratch's `regions` as whole columns cut to the pass's,
// those that meet merged into one: each such flag's OWN BOX — and of the
// flags whose width as painted is not their enter's or resize's now, and
// the exits' records whose span is not their share's now
// (FlagWidthMotions, render.h; a running record a change on the compare
// road), each box widened
// by its painted width before and now. A flag's box
// is its layout's alone (its place, its neighbor's, its label), never its
// weight's, so the compare (cue_pass_hover_damage) and the repaint
// (cue_pass_sync_hover) find the same regions on one layout and one set of
// weights. Every such flag that is SELECTED AND UNDER THE PLAYHEAD joins
// `hover_changed`: the playhead's line is its stem and wears its mix too
// (cue_pass_hover_changed). `write` stores each such
// flag's weight as the one it is now painted at, keeping the count of the
// lit (`hovered`): the repaint's. AND ON THE COMPARE ROAD (`write` false;
// architect 2026-11-21), A CHANGED FLAG WHOSE BOX HAS NO PIXEL ON THE
// PASS'S COLUMNS — its ink just off an edge while the conservative cull
// keeps it in the layout (a pan that took it off mid-fade) — has its weight
// retired there to the one it has now, the count kept true: the cache's
// ink is cut to the pass's columns, so NO PIXEL OF THE CACHE DEPENDS ON
// THAT WEIGHT, and writing it at the tick changes nothing any frame shows.
// Without it such a flag declares no region, so no frame comes to write it,
// and the clock would walk the lane on every tick, never reaching the
// at-rest exit (GuiPaintHandler::lane_cues_rest). A flag with any pixel
// there is the repaint's alone. False where no region is declared.
bool cue_hover_regions(const CueLaneHover& hover, bool write) {
    CuePassScratch& sc = g_cue_pass_scratch;
    std::vector<CueDraw>& cues = sc.cues;
    std::vector<std::pair<int, int>>& regions = sc.regions;
    regions.clear();
    sc.hover_changed.clear();
    const int n = static_cast<int>(cues.size());
    FlagWidthMotions* widths = hover.widths;
    const bool exits = widths != nullptr && !widths->exits.empty();
    const bool lane_moves = widths != nullptr && widths->lane.live;
    if ((n == 0 && !exits && !lane_moves) || sc.lane.h <= 0 || sc.w <= 0)
        return false;
    const int x0 = sc.x0;
    const int w  = sc.w;
    // A REGION OF WHOLE COLUMNS over the real span [lo, hi], cut to the
    // pass's.
    const auto region = [&](double lo, double hi) {
        const int c0 = std::max(x0, static_cast<int>(std::floor(lo)));
        const int c1 = std::min(x0 + w, static_cast<int>(std::ceil(hi)));
        if (c1 > c0) regions.emplace_back(c0, c1);
    };
    // THE LANE'S MOTION (FlagWidthMotions, THE COLUMN'S SWITCH), on the
    // compare road: the lane's whole width, which invites the frame whose
    // hook steps it and whose flag cache's check re-lays the lane whole at
    // the share it leaves (the fingerprint's FlagCache::fp_lane_share); the
    // repaint road finds the incoming flags at that share already.
    if (!write && widths != nullptr && widths->lane.live) region(x0, x0 + w);
    // THE EXITS' RECORDS (FlagWidthMotions): a record the last pass laid
    // whose span as painted is not its share's now, or whose spring runs
    // (the compare road's), declares its box from its place to its width
    // before and now; the repaint writes its width as painted.
    if (exits) {
        for (FlagWidthMotions::Exit& e : widths->exits) {
            ExitInk& ink = static_cast<ExitInk&>(*e.ink);
            if (!ink.laid) continue;
            const double share = std::clamp(e.spring.value, 0.0, 1.0);
            const double now_x1 = ink.draw.box_x0 + share * ink.width0;
            if (now_x1 == ink.draw.paint_x1 && !(!write && e.spring.running))
                continue;
            region(ink.draw.box_x0, std::max(ink.draw.paint_x1, now_x1));
            if (write) lay_exit_width(ink, share, x0, w);
        }
    }
    for (int i = 0; i < n; ++i) {
        CueDraw& c = cues[static_cast<std::size_t>(i)];
        const double   now      = hover.weight_of ? hover.weight_of(c.key)
                                                  : 0.0;
        const FlagHold now_hold = hover.hold_of(c.key);
        // THE CORNER NOW (render.h's FlagCornerMorphs): its morph's value
        // where a record stands — turned on the repaint road where the hold
        // moved its state's radius — else, where the hold moved it, a record
        // started on the repaint road from the radius the surface shows,
        // else its state's radius. On the compare road (the tick's) a
        // running record counts as a change, so the tick invites the frame
        // whose hook steps it; nothing is started or turned there.
        // A FLAG WITH NO PIXEL ON THE LANE HAS NO MORPH (cue_has_pixel): its
        // record lands, dropped, on either road, and none starts.
        const double target = flag_state_corner(c, now_hold);
        double now_corner   = target;
        bool   moving       = false;
        const bool painted  = cue_has_pixel(c, x0, w);
        if (FlagCornerMorphs* m = hover.corners; m != nullptr && !painted) {
            std::erase_if(m->records, [&](const FlagCornerMorphs::Record& r) {
                return r.key == c.key;
            });
        } else if (m != nullptr) {
            if (FlagCornerMorphs::Record* r = m->find(c.key)) {
                GuiSpring& sp = r->spring;
                if (write) {
                    const double end = sp.pending ? sp.pending_position
                                                  : sp.final_position;
                    if (!gui_animators_enabled())
                        sp.land(target);
                    else if (end != target)
                        sp.animate_to(target, sp.value,
                                      FlagCornerMorphs::kFlagCornerMinVisiblePx);
                }
                now_corner = sp.value;
                moving     = !write && sp.running;
            } else if (write && target != c.corner && !m->seat &&
                       gui_animators_enabled() &&
                       m->records.size() < FlagCornerMorphs::kCapacity) {
                FlagCornerMorphs::Record r;
                r.key = c.key;
                r.spring.animate_to(target, c.corner,
                                    FlagCornerMorphs::kFlagCornerMinVisiblePx);
                m->records.push_back(r);
                now_corner = c.corner;
            }
        }
        // THE WIDTH NOW (FlagWidthMotions): its enter's or its resize's
        // where a record stands for its key, else whole — a record landed
        // since its last paint is painted whole here; a running record
        // counts as a change on the compare road, as a running morph does.
        double now_x1 = lane_paint_x1(c, widths);
        if (widths != nullptr && painted) {
            if (const FlagWidthMotions::Enter* en = widths->find_enter(c.key)) {
                now_x1 = enter_paint_x1(c, en->spring.value);
                moving = moving || (!write && en->spring.running);
            } else if (const FlagWidthMotions::Resize* rs =
                           widths->find_resize(c.key)) {
                now_x1 = resize_paint_x1(c, *rs);
                moving = moving || (!write && rs->spring.running);
            }
        }
        if (now == c.hover && now_hold == c.hold && now_corner == c.corner &&
            now_x1 == c.paint_x1 && !moving)
            continue;
        if ((now != c.hover || now_hold != c.hold) && c.face.selected &&
            c.playhead)
            sc.hover_changed.push_back(c.key);
        const bool pixels = painted;
        if (pixels) region(c.box_x0, std::max(cue_ink_x1(c), now_x1));
        // THE WEIGHT AS PAINTED IS WRITTEN by the repaint (`write`), and on
        // the compare road where the flag's box has NO PIXEL on the
        // pass's columns: no pixel of the cache depends on that weight.
        if (write || !pixels) {
            sc.hovered += (now != 0.0 ? 1 : 0) - (c.hover != 0.0 ? 1 : 0);
            sc.held += (now_hold != FlagHold::None ? 1 : 0) -
                       (c.hold != FlagHold::None ? 1 : 0);
            sc.partial += (now_x1 != c.box_x1 ? 1 : 0) -
                          (c.paint_x1 != c.box_x1 ? 1 : 0);
            c.hover    = now;
            c.hold     = now_hold;
            c.corner   = now_corner;
            c.radii    = flag_radii(c);
            c.paint_x1 = now_x1;
        }
    }
    if (regions.empty()) return false;
    // Neighbors' regions that meet are one region: no column is cleared and
    // painted twice, nor declared twice.
    std::sort(regions.begin(), regions.end());
    std::size_t m = 0;
    for (std::size_t k = 1; k < regions.size(); ++k) {
        if (regions[k].first <= regions[m].second)
            regions[m].second = std::max(regions[m].second, regions[k].second);
        else
            regions[++m] = regions[k];
    }
    regions.resize(m + 1);
    return true;
}

}  // namespace

void cue_pass_hover_damage(const CueLaneHover& hover,
                           std::vector<GuiRect>& damage) {
    if (!cue_hover_regions(hover, /*write=*/false)) return;
    const GuiRect lane = g_cue_pass_scratch.lane;
    for (const std::pair<int, int>& r : g_cue_pass_scratch.regions)
        damage.push_back(GuiRect{r.first, lane.y, r.second - r.first, lane.h});
}

void cue_pass_sync_hover(cairo_surface_t* surface, int origin_y,
                         const CueLaneHover& hover,
                         std::vector<FlagHitRect>& hit_rects,
                         std::vector<GuiRect>& damage) {
    if (surface == nullptr) return;
    if (!cue_hover_regions(hover, /*write=*/true)) return;
    CuePassScratch& sc = g_cue_pass_scratch;
    const std::vector<CueDraw>& cues = sc.cues;
    const GuiRect lane  = sc.lane;

    // THE HIT BOX AND CORNERS WITH THE PAINTED ONES (the declaration's
    // contract): a repaint changes a flag's corners with its hold
    // (flag_radii) and an entering flag's width with its enter
    // (FlagWidthMotions), so every published rect takes its flag's box and
    // corners as repainted here (place_flag_hit_extent), in this same call,
    // ahead of the frame that shows them. `hit_rects` is the
    // stash this layout published, in the layout's order, a flag whose box
    // missed the pass's columns absent (paint_cues' publication), so one
    // walk pairs them by key.
    std::size_t k = 0;
    for (FlagHitRect& r : hit_rects) {
        while (k < cues.size() && !(cues[k].key == r.key)) ++k;
        if (k == cues.size()) break;
        place_flag_hit_extent(r, cues[k], lane, sc.x0, sc.w);
        ++k;
    }

    cairo_t* cr = cairo_create(surface);
    // CLIENT COORDINATES ON THE SURFACE, the rebuild's one translation
    // (FlagCache's head), so the direct road takes the context as the
    // rebuild's pass did.
    cairo_translate(cr, 0.0, -static_cast<double>(origin_y));
    for (const std::pair<int, int>& r : sc.regions) {
        const int c0 = r.first;
        const int c1 = r.second;
        cairo_save(cr);
        cairo_rectangle(cr, static_cast<double>(c0),
                        static_cast<double>(lane.y),
                        static_cast<double>(c1 - c0),
                        static_cast<double>(lane.h));
        cairo_clip(cr);
        cairo_save(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
        cairo_paint(cr);
        cairo_restore(cr);
        // The outgoing column's flags and every exit's record their painted
        // boxes meet, then every flag whose box meets the region, painted
        // again in the pass's order, the records under the flags
        // (paint_cues' order); a flag outside it lays nothing here.
        paint_lane_ink(cr, lane, hover.widths, [&](const ExitInk& ink) {
            return ink.painted_x1 > static_cast<double>(c0) &&
                   ink.painted_x0 < static_cast<double>(c1);
        });
        paint_exit_ink(cr, lane, hover.widths, [&](const ExitInk& ink) {
            return ink.painted_x1 > static_cast<double>(c0) &&
                   ink.painted_x0 < static_cast<double>(c1);
        });
        paint_cue_ink(cr, lane, cues, [&](int i) {
            const CueDraw& c = cues[static_cast<std::size_t>(i)];
            return cue_ink_x1(c) > static_cast<double>(c0) &&
                   c.box_x0 < static_cast<double>(c1);
        });
        cairo_restore(cr);
        damage.push_back(GuiRect{c0, lane.y, c1 - c0, lane.h});
    }
    cairo_destroy(cr);
}

namespace {
    // THE START'S TWO TRIPWIRES' FATAL LINE (display_density_percent and
    // install_palette below): one FATAL line to logcat DIRECTLY, under the
    // app's tag (platform_android.cpp's log pump names it), then the abort —
    // a stderr line would reach logcat only through the pump's thread, which
    // the abort can end first (gl_fatal's and bridge_fatal's road).
    [[noreturn]] void start_fatal(const char* what) {
        __android_log_print(ANDROID_LOG_FATAL, "warptempo", "the start: %s",
                            what);
        std::abort();
    }
    // Current GUI scale, in PERCENT. Set by set_gui_scale_percent from its one
    // application point, gui_main's start, off the display's density (render.h's
    // GUI scale block). EVERY painted pixel quantity in the product reads it
    // through gui_scale_factor().
    int    g_gui_scale_percent = 100;
    // THE DENSITY AS SENT, as its percent (set_display_density's contract,
    // render.h: written on the UI thread before the loop thread exists, read
    // on it after); 0 until it is sent.
    int    g_display_density_percent = 0;
    // THE WAVEFORM PLATE'S GROW DRAWN in quarters of a device px (render.h's
    // seat and THE GROW). Its construction state is the grow at the design
    // density (kWaveformGrowQuartersAtDesignDensity, render.h); its one write
    // is set_waveform_grow_quarters from gui_main's start, before the first
    // frame's draw list, with the grow drawn at the launch's display density
    // (waveform_grow_drawn). No config and no defaults file has a part in it.
    int    g_waveform_grow_quarters = kWaveformGrowQuartersAtDesignDensity;
} // namespace
// A QUARTER OF A DEVICE PX IS ONE SUBCELL: the grow's lattice is the grid's,
// so the seat's number is the plate shader's GROW with no conversion.
static_assert(kWaveformGrowQuartersPerPx == kWaveformSubcells,
              "the grow counts the plate's subcells");
// THE BARS' HALO IS SIZED FOR THE GROW'S TOP (render.h's THE PLATE'S BARS:
// the stored range covers every grow drawn, which waveform_grow_drawn holds
// to the top at every density, so the plate's payload never depends on the
// live grow).
static_assert(kWaveformBarHaloSubcells == kWaveformGrowMaxQuarters,
              "the plate's stored bars cover the grow's top");
// THE FADE'S START STANDS IN [1, 2) DEVICE PX (render.h's THE FADE BAND: the
// band ends where the bars change level, so a start at the switch width
// would be a band of no length; under 1 px it names a bar width no rung
// draws).
static_assert(kWaveformFadeHundredths >= 100 &&
                  kWaveformFadeHundredths < 100 * kWaveformSwitchPx,
              "the plate's fade starts in [1, 2) device px");

void   set_gui_scale_percent(int percent) { g_gui_scale_percent = percent; }
void   set_display_density(double density) {
    g_display_density_percent = static_cast<int>(std::lround(density * 100.0));
}
int    display_density_percent() {
    // The contract is at the declaration (render.h): the one tripwire.
    if (g_display_density_percent <= 0)
        start_fatal("the display's density was never sent "
                    "(nativeDisplayDensity)");
    return g_display_density_percent;
}
void   set_waveform_grow_quarters(int quarters) {
    g_waveform_grow_quarters = quarters;
}
int    waveform_grow_quarters() { return g_waveform_grow_quarters; }

int    gui_scale_percent() { return g_gui_scale_percent; }
double gui_scale_factor()  {
    return static_cast<double>(g_gui_scale_percent) / 100.0;
}

// -- The palette's chokepoint (the contract is at its declaration,
// render.h) ---------------------------------------------------------------

void set_palette_source(cairo_t* cr, GuiColor c) {
    cairo_set_source_rgb(cr, c.r, c.g, c.b);
}

// -- The active palette (the contract is at its declaration, render.h) -----

namespace {
    // Construction state, never painted: gui_main installs the palette
    // before the window exists (the scale's shape).
    GuiPalette        g_palette{};
    uint64_t          g_palette_generation = 0;
    // THE SCHEME AS SENT (set_canvas_scheme's contract, gui_theme.h: written
    // on the UI thread before the loop thread exists, read on it after) and
    // the row install_palette makes of it.
    GuiCanvasScheme   g_scheme{};
    bool              g_scheme_sent = false;
    GuiThemeTones     g_tones{};
} // namespace

void set_canvas_scheme(const GuiCanvasScheme& scheme) {
    g_scheme      = scheme;
    g_scheme_sent = true;
}

const GuiCanvasScheme& canvas_scheme() { return g_scheme; }

const GuiPalette& palette() { return g_palette; }

const GuiThemeTones& canvas_tones() { return g_tones; }

uint64_t palette_generation() { return g_palette_generation; }
WaveformPlateInks waveform_plate_inks() {
    // The row's two tones (the struct's declaration, render.h).
    return WaveformPlateInks{g_tones.waveform_ink, g_tones.waveform_core};
}

void install_palette() {
    // The contract is at the declaration (render.h): the row off the sent
    // roles (canvas_tones_from_scheme, gui_theme.h), then every member off
    // the row through the fill table (palette_file.h), which covers the
    // struct exactly.
    if (!g_scheme_sent)
        start_fatal("the canvas's color roles were never sent "
                    "(nativeCanvasScheme)");
    g_tones = canvas_tones_from_scheme(g_scheme);
    for (const GuiPaletteFill& f : kGuiPaletteFill)
        g_palette.*(f.member) = hex(g_tones.*(f.tone));
    ++g_palette_generation;
}
