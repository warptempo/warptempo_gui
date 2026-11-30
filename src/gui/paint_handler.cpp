#include "paint_handler.h"
#include "canvas_sink.h"
#include "target_render.h"
#include "notifications.h"
#include "cool_edit_paint.h"

#include "gui_font.h"
#include "icons.h"
#include "materials.h"
#include "modal_box.h"
#include "overlay_buttons.h"   // the score viewer's row: the live plan
#include "render.h"
#include "score_viewer.h"
#include "text_editor.h"
#include "text_shape.h"
#include "text_raster.h"
#include "time_format.h"
#include "warp_frame_map_view.h"
#include "warp_frame_map.h"
#include "engine/engine_geometry.h"  // kN, kRs — the seed frame mirror

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <sys/system_properties.h>   // the chrome paint trace's property

// On-screen paint handler: on_redraw and its per-strip paint passes, and
// on_resize. The waveform plate's column bounds (the draw list's) and the
// flag-rect cache's off-screen surface (these passes blit it) are produced in
// waveform_cache.cpp. Trim paints live per frame
// (paint_trim), out of any cache.

// -- GuiPaintHandler::paint_flag_annotations -----------------------------

void GuiPaintHandler::paint_flag_annotations(cairo_t* cr,
                                             const GuiRect& top_strip) {
    // Flag annotations in the top strip. The marker/phase-reset flag BOXES live
    // on flag_cache.surface (rebuilt from on_tick via maybe_rebuild_flag_cache);
    // this pass is a pure blit. (The trim bar is the live paint_trim pass's,
    // outside this cache.) The boxes CARRY THEIR TEXT; an open editor is the
    // chrome's (render.h's EDITING), so the lane stands as at rest under it.
    // Like the other
    // caches, the surface may be null on the very first paint after a load
    // (before the first rebuild fires); the blit is skipped and the background
    // shows through for that one frame.
    // THE SURFACE HOLDS THE RULER LANE'S TOP THROUGH THE STRIP'S BOTTOM
    // (2026-10-13, FlagCache's head), so it lands at its own origin row,
    // flag_cache.origin_y, clipped as ever to the top strip: the clip's rows
    // above the origin take no source, and the rows it holds are the bytes
    // the whole-strip surface put there.
    // ONLY ONTO THE ROWS IT WAS LAID OUT FOR (2026-10-14, ON SCREEN IS AS
    // PAINTED): a surface whose rows — its origin row and its height — are
    // not the live rows (top_ruler_row_area's top through the strip's
    // bottom) is not blitted. A live gui_scale commit (apply_gui_scale,
    // through relayout_window) moves the rows at once and repaints the
    // whole window, while the
    // surface is rebuilt only at the next tick (maybe_rebuild_flag_cache);
    // a frame painted between the two would blit the old scale's cues at
    // the old origin, inside the new, taller top icon row — rows the
    // rebuild's damage never reaches (it starts at that row's foot,
    // damage_window_top_rows), so the old text would stand there for good.
    // Refused, that frame shows the marker lane's face without cues, and the
    // rebuild's own damage covers the lane on the frame that lands the new
    // surface. A WIDTH alone is not refused: a resize keeps the rows, the
    // surface stays inside the lanes that damage repaints, and the flags
    // ride one frame behind the window as the plate does.
    const int live_origin = top_ruler_row_area(app).y;
    const int live_h      = top_strip.y + top_strip.h - live_origin;
    if (flag_cache.surface && flag_cache.origin_y == live_origin &&
        flag_cache.height == live_h) {
        cairo_save(cr);
        cairo_rectangle(cr, top_strip.x, top_strip.y,
                        top_strip.w, top_strip.h);
        cairo_clip(cr);
        cairo_set_source_surface(cr, flag_cache.surface,
                                 top_strip.x, flag_cache.origin_y);
        cairo_paint(cr);
        cairo_restore(cr);
    }
}

// THE ONE AS-PAINTED COVERAGE TEST (architect 2026-09-24), read by every
// publisher of an as-painted record (the playhead head's hit, the hover
// line's triangle, the trim bar's stash): a record may be refreshed only on a
// frame whose clip repaints every pixel it describes, and THOSE PIXELS ARE
// THE RECT'S DRAWABLE PART, the rect intersected with the surface — never
// the logical rect whole: cairo bounds every clip by the surface, so a rect
// running past the surface's edge could never be covered and its record
// would never publish. A rect with NO drawable part — empty, or wholly off
// the surface — refreshes unconditionally: it has no pixel that can be
// stale.
static bool clip_covers_drawable(cairo_t* cr, const AppState& app,
                                 const GuiRect& rect) {
    const int x1 = std::max(rect.x, 0);
    const int y1 = std::max(rect.y, 0);
    const int x2 = std::min(rect.x + rect.w, app.width);
    const int y2 = std::min(rect.y + rect.h, app.height);
    if (x2 <= x1 || y2 <= y1) return true;
    double cx1 = 0.0, cy1 = 0.0, cx2 = 0.0, cy2 = 0.0;
    cairo_clip_extents(cr, &cx1, &cy1, &cx2, &cy2);
    return static_cast<double>(x1) >= cx1 && static_cast<double>(y1) >= cy1 &&
           static_cast<double>(x2) <= cx2 && static_cast<double>(y2) <= cy2;
}

// THE TEXT'S SEAT, THE LINE-BOX RULE (render.h's line_box_baseline, GTK's
// seat; 2026-11-19): the face's line box centered in a box of whole U, the
// baseline its ascent under the box's top — the ruler's digits (render.h's
// ruler_baseline_px) and the cues' labels (cue_baseline_px).
double line_box_baseline(const GuiFont& font, double box_y, int box_w) {
    // The rule at the declaration (render.h): the line box's top floor((box
    // − line) / 2) U down, the baseline the ascent under it, one whole-U
    // offset through scaled_px.
    const GuiLineBoxU lb = gui_font_line_box_u(font);
    const int d     = box_w - lb.line();
    const int top_u = d >= 0 ? d / 2 : -((1 - d) / 2);   // floor(d / 2)
    return box_y + static_cast<double>(scaled_px(top_u + lb.ascent));
}

// -- THE RULER LANE -----------------------------------------------------------
//
// A LOOK/MODEL SPLIT, and it is deliberate: the ruler takes COOL EDIT'S LOOK
// and REAPER'S GEOMETRY MODEL.
//   LOOK, Cool Edit's FLIPPED RULER (architect 2026-10-09, the program is
//     Cool Edit; flat 2026-11-01; render.h's well paragraph and its ruler
//     block): flat `ruler_face` under the trim lane, no line on its top, the
//     ticks `ruler_tick` one U wide, each centered on its own exact time's
//     place (architect 2026-11-14; the line rule at its exact place),
//     STANDING ON ITS FOOT — majors 2 U, minors 1 U (4 and 2 device rows on
//     the tablet), overlaying the ruler's bottom pad — and the digits Bold
//     Small 10 U in `ruler_text`, bare, on the line-box baseline; then the
//     well's line.
//   MODEL, from Reaper (architect 2026-08-01): WHERE the ticks go. A round
//     ladder of labeled steps, the smallest rung whose label pitch clears the
//     minimum, each step halved three times into eight parts (its major and
//     seven interior minors); the labels' text.
//
// PAINT-ONLY. Nothing here snaps, authors, or hit-tests: the ladder decides
// pixels and nothing else. (The lane keeps its PLACEMENT-LANE role for the
// pointer, point_on_placement_lanes — a press on the ruler places the
// playhead — which reads the lane's rect, never this ladder; the playhead's
// head, which the ruler pass paints after the ladder, publishes its own hit
// for the head drag, paint_ruler_row's head block.)
namespace {

// THE ROUND LADDER of labeled steps, in milliseconds. Every rung is a value a
// musician reads without arithmetic; the gaps (no 3s, no 15s, no 45s) are the
// point, not an omission.
constexpr int64_t kRulerLadderMs[] = {
    125, 250, 500, 1000, 2000, 5000, 10000, 30000,
    60000, 120000, 300000, 600000, 1800000, 3600000,
};
// Eight binary parts to each labeled step, the comb's eight ticks a step (the
// major and seven interior minors): the step halves three times, so a minor
// is always a musically-round fraction of its label.
constexpr int  kRulerMinorsPerStep = 8;
// The pitch rule, stated on the MINOR because that is the crowding that matters:
// a rung is admissible while its minors stay at least this far apart, which puts
// its labels at least 8x that apart, 112 U (224 device px on the tablet) — save
// the coarsest rung's fallback below. 14 U, A WHOLE U (architect 2026-11-05:
// "round each up" — every authored number a whole U, as
// kNavZoomPxPerLevel, app_state.h): a gesture threshold, a
// double compare against gui_scale_factor(), not a painted length — the
// minor pitch's floor is 28 device px on the tablet.
constexpr double kRulerMinMinorPitchPx = 14.0;

// The smallest ladder rung whose minors clear the minimum pitch. Falls back to
// the coarsest rung when even that crowds (an absurd zoom-out), which is the
// honest answer: keep the topmost rung rather than draw a solid band of ticks.
int64_t ruler_step_ms(double ms_per_px) {
    if (ms_per_px <= 0.0) return kRulerLadderMs[0];
    for (int64_t step : kRulerLadderMs) {
        const double minor_px =
            (static_cast<double>(step) / kRulerMinorsPerStep) / ms_per_px;
        if (minor_px >= kRulerMinMinorPitchPx * gui_scale_factor()) return step;
    }
    return kRulerLadderMs[std::size(kRulerLadderMs) - 1];
}

// THE COMB — the ladder's step on a displayed basis and the one expression
// that places a tick, the ruler's walk's (paint_ruler_row; the canvas draws
// no vertical grid on them, render.h's THE WAVEFORM block's canvas
// paragraph, 2026-10-09).
// `vp_ms` and `ms_per_px` the basis in milliseconds (the ladder's and the
// walk's bounds), `vp_start`, `spp`, `origin` and `sr` the same basis in
// frames (the ticks' placement), `wave_w` the columns the walk spans;
// `valid` false on a basis with no span.
struct RulerComb {
    bool    valid     = false;
    double  ms_per_px = 0.0;
    double  vp_ms     = 0.0;
    double  vp_start  = 0.0;
    double  spp       = 0.0;
    int64_t origin    = 0;
    int     sr        = 0;
    int64_t step      = 0;
    int     wave_w    = 0;
    // EVERY TICK AT ITS OWN EXACT TIME (architect 2026-11-14: "I
    // would expect snapping nothing to integers and leaving them rounding to
    // yield decent results"): step k's major at k · step ms and its minors
    // at (k + i / 8) · step, i = 1 .. 7 (kRulerMinorsPerStep) — the time in
    // the displayed domain's frames, · sr / 1000, PLACED AS EVERY FRAME IS
    // (architect 2026-11-06), on the basis's lattice: its EXACT
    // PLACE through displayed_x_at — where the tick is painted, the place
    // its line's own span is gated on, and a major's label's center (no
    // column is read, architect 2026-11-15, the no-grid arc). Exact
    // places are a function of the time and the lattice alone, so under a
    // pan the whole comb translates rigidly with the plate by itself, and
    // under a zoom every tick stays on its time. (i / 8 and the product by
    // the step are exact in doubles; the major's time is k · step itself.)
    double tick_frames(int64_t k, int i) const {
        const double t_ms =
            (static_cast<double>(k) +
             static_cast<double>(i) / kRulerMinorsPerStep) *
            static_cast<double>(step);
        return t_ms * static_cast<double>(sr) / 1000.0;
    }
    double tick_x(int64_t k, int i) const {
        return displayed_x_at(tick_frames(k, i), vp_start, spp, origin);
    }
    // The walk's first step, whose major stands at or left of column 0.
    int64_t first_step() const {
        return static_cast<int64_t>(std::floor(vp_ms / step));
    }
    double end_ms() const { return vp_ms + ms_per_px * wave_w; }
};
RulerComb ruler_comb(double spp, double vp_start, int64_t origin, int sr,
                     int wave_w) {
    RulerComb c;
    if (spp <= 0.0 || sr <= 0 || wave_w <= 0) return c;
    c.ms_per_px = spp * 1000.0 / static_cast<double>(sr);
    c.vp_ms     = vp_start * 1000.0 / static_cast<double>(sr);
    c.vp_start  = vp_start;
    c.spp       = spp;
    c.origin    = origin;
    c.sr        = sr;
    if (c.ms_per_px <= 0.0) return c;
    c.step   = ruler_step_ms(c.ms_per_px);
    c.wave_w = wave_w;
    c.valid  = true;
    return c;
}

// `M:SS.mmm`, REAPER VERBATIM: the minutes field is ALWAYS present, zero
// included — "0:47.250" below a minute, not "47.250" (architect 2026-08-01:
// what Reaper does; a field that appears and disappears makes the ruler's own
// format a moving target to read).
//
// THE MILLISECONDS RULE: the fraction shows only while the labelled step is
// sub-second, so a bar-level ruler reads "1:30" and a transient-level one
// reads "0:02.250" — each showing exactly what varies, as Reaper does.
std::string ruler_label_text(int64_t ms, int64_t step_ms) {
    if (ms < 0) ms = 0;
    const int64_t m   = ms / 60000;
    const int64_t s   = (ms % 60000) / 1000;
    const int64_t mil = ms % 1000;
    char buf[32];
    if ((step_ms % 1000) != 0)
        std::snprintf(buf, sizeof(buf), "%lld:%02lld.%03lld",
                      (long long)m, (long long)s, (long long)mil);
    else
        std::snprintf(buf, sizeof(buf), "%lld:%02lld",
                      (long long)m, (long long)s);
    return std::string(buf);
}

} // namespace

// -- THE WELL'S LINES ---------------------------------------------------------
//
// THE WELL'S LINES' ONE PAINTER (render.h's THE WELL'S EDGES, the rule and
// its rows; the tone architect 2026-11-17; edge to edge 2026-11-19): every
// line inside the rows [y0, y1) — the line under the trough (the trim
// lane's last row), the line under the ruler (the ruler lane's last) and
// the lane's foot line, each across the surface's whole width
// (well_columns) — all flat `well_border`, whole cells; no side lines. Each
// painter that owns rows of the well calls it over its own rows after its
// fills (paint_trim, paint_ruler_row and on_redraw for the foot line — the
// first two on every frame class, their ground steps alone on a frame with
// no audio), so a line's cells in a lane's rows are repainted wherever that
// lane's damage reaches. The caller's clip holds.
namespace {
void paint_well_frame_rows(cairo_t* cr, const AppState& app, int y0, int y1) {
    const WellColumns well = well_columns(app);
    const GuiRect trim = top_trim_row_area(app);
    const GuiRect ruler = top_ruler_row_area(app);
    const GuiRect foot_line = lane_foot_line_area(app);
    const int lw = hairline_px();
    const int top = trim.y;
    const int bot = foot_line.y + foot_line.h;
    const int lo = std::max(y0, top);
    const int hi = std::min(y1, bot);
    const int fw = well.end - well.x;
    if (fw <= 0 || hi <= lo) return;
    const GuiColor tone = palette().well_border;
    cairo_save(cr);
    cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
    // One part, its rows cut to the rows asked.
    const auto part = [&](int x, int y, int w, int h) {
        const int ry0 = std::max(y, lo);
        const int ry1 = std::min(y + h, hi);
        if (w <= 0 || ry1 <= ry0) return;
        paint_cell_rect(cr, GuiRect{x, ry0, w, ry1 - ry0}, tone);
    };
    // THE LINES, across the surface's whole width.
    part(well.x, trim.y + trim.h - std::min(lw, trim.h), fw,
         std::min(lw, trim.h));
    part(well.x, ruler.y + ruler.h - std::min(lw, ruler.h), fw,
         std::min(lw, ruler.h));
    part(well.x, foot_line.y, fw, foot_line.h);
    cairo_restore(cr);
}
} // namespace

void GuiPaintHandler::paint_ruler_row(cairo_t* cr, bool content) {
    const GuiRect lane   = top_ruler_row_area(app);
    const GuiRect marker = top_marker_row_area(app);
    // THE HEAD'S HIT IS PUBLISHED AS PAINTED (AppState::playhead_head_hit;
    // architect 2026-10-09, the head drag): `head` the rect this run
    // paints the head in (the head block below), empty where none paints.
    // A run republishes only what its damage clip redrew — the trim stash's
    // rule (paint_trim), for its reason: on_redraw runs once per damage
    // rect, and a run under a rect that missed the head would stamp the
    // stash with a head it never drew. A head this run paints is published
    // when the clip covers it; a head that paints nowhere is published (cold,
    // nothing to grab) when the clip covers the head last published, whose
    // pixels this run erased. Every move of the playhead damages the head's
    // old and new columns from the viewport's lanes' top row
    // (playhead_invalidate_rect, main.cpp: the head's rows are inside it)
    // or the viewport's lanes whole (the discrete moves'
    // Viewport::invalidate_waveform_area), so the frame that shows a moved
    // head is always a publishing one.
    // THE HIT IS REAL, THE COVERAGE TEST ITS HULL (architect 2026-11-15, the
    // no-grid arc): the published rect stands on the head's exact place;
    // "did this run's clip redraw it" names pixels, so it asks the rect's
    // whole pixels (render.h's hull).
    const auto publish_head = [&](const GuiRectF& head) {
        const GuiRectF last = app.playhead_head_hit;
        if (head.w > 0.0 && head.h > 0.0) {
            if (clip_covers_drawable(cr, app, hull(head)))
                app.playhead_head_hit = head;
        } else if (last.w <= 0.0 || last.h <= 0.0 ||
                   clip_covers_drawable(cr, app, hull(last))) {
            app.playhead_head_hit = GuiRectF{0.0, 0.0, 0.0, 0.0};
        }
    };
    // THE HOVER LINE'S TRIANGLE IS RECORDED AS PAINTED BY THE SAME RULE
    // (AppState::HoverLine's `triangle_painted_x`; architect 2026-11-21),
    // for the same reason — but what it records is the cells the
    // NEXT damage must erase, not a hit: `box` the triangle's painted box at
    // the place this run derived (ruler_head_box at its containing column),
    // empty where it paints nowhere. A triangle this run paints is recorded
    // when the clip covers its box; a triangle that paints nowhere is
    // recorded as none when the clip covers the box last recorded, whose
    // pixels this run erased; a run under a rect that missed the box records
    // nothing. Where it records, it declares the same (`triangle_declared_x`,
    // the place derived, so the setter's next compare is against the place
    // on the glass — none painted, the place derived all the same where it
    // paints nowhere, so a place the ruler cannot paint asks for no frame
    // again and again).
    const auto record_hover_triangle = [&](std::optional<double> tri,
                                           const GuiRect& box) {
        AppState::HoverLine& h = app.hover_line;
        if (box.w > 0 && box.h > 0) {
            if (clip_covers_drawable(cr, app, box)) {
                h.triangle_painted_x  = tri;
                h.triangle_declared_x = tri;
            }
            return;
        }
        const GuiRect last =
            h.triangle_painted_x
                ? ruler_head_box(containing_pixel(*h.triangle_painted_x))
                : GuiRect{0, 0, 0, 0};
        if (last.w <= 0 || last.h <= 0 ||
            clip_covers_drawable(cr, app, last)) {
            h.triangle_painted_x.reset();
            h.triangle_declared_x = tri;
        }
    };
    if (lane.w <= 0 || lane.h <= 0) {
        publish_head(GuiRectF{0.0, 0.0, 0.0, 0.0});
        record_hover_triangle(hover_triangle_x(), GuiRect{0, 0, 0, 0});
        return;
    }

    cairo_save(cr);
    // THE GROUND STEP — THE LANES (architect 2026-11-01, the flat well;
    // render.h's well paragraph): the ruler FLAT `ruler_face` across the
    // waveform area's columns over the ruler's rows — the panel's whole
    // width (2026-11-19, edge to edge), so the body tone `face`
    // laid first shows nowhere on a full window; the marker lane FLAT
    // `lane_face` across them; then THE WELL'S LINE under the ruler, the
    // ruler lane's last row (paint_well_frame_rows). The faces read the LIVE
    // area, as the lines do; the walk below reads the plate's width.
    // ON EVERY FRAME CLASS, BEFORE EVERY EARLY RETURN (architect 2026-11-21:
    // "on loading a project, the trim/ruler/marker lane don't use
    // their own bg but a different color. all of them should be empty but
    // have their actual bg color"): on_redraw calls this pass on a frame
    // with no audio too (no source, or a load running: its `plate_branch`
    // false), with `content` false — this step alone, then the cold
    // publish below: no digit, tick, head or hover triangle, nothing to
    // grab; the cues are the flag blit's, which runs on a frame with a piece
    // alone. A cold basis on a frame with a piece leaves the same empty
    // lanes. So the frame at the load's end changes only the content.
    const GuiPalette& pal = palette();
    const int ruler_h = ruler_h_px();
    const GuiRect lanes_area = waveform_area(app);
    const int well_x0 = lanes_area.x;
    const int well_x1 = lanes_area.x + lanes_area.w;
    paint_cell_rect(cr, lane, pal.face);
    if (marker.w > 0 && marker.h > 0) {
        const int in0 = std::clamp(well_x0, marker.x, marker.x + marker.w);
        const int in1 = std::clamp(well_x1, in0, marker.x + marker.w);
        if (in0 > marker.x)
            paint_cell_rect(cr, GuiRect{marker.x, marker.y, in0 - marker.x,
                                        marker.h},
                            pal.face);
        if (marker.x + marker.w > in1)
            paint_cell_rect(cr, GuiRect{in1, marker.y,
                                        marker.x + marker.w - in1, marker.h},
                            pal.face);
        if (in1 > in0)
            paint_cell_rect(cr, GuiRect{in0, marker.y, in1 - in0, marker.h},
                            palette().lane_face);
    }
    paint_cell_rect(cr, GuiRect{well_x0, lane.y, well_x1 - well_x0,
                                std::min(ruler_h, lane.h)},
                    pal.ruler_face);
    // THE FRAME over the two lanes' rows (the head of this block).
    {
        const int rows_end =
            marker.h > 0 ? marker.y + marker.h : lane.y + lane.h;
        paint_well_frame_rows(cr, app, lane.y, rows_end);
    }
    // THE NO-AUDIO FRAME'S PUBLISH: no head painted, none to grab; no
    // triangle painted, and the place derived is none (hover_triangle_x:
    // the hover line's walk sets no place with no audio or a load running,
    // main_page_takes_press_at_pointer's refusal).
    if (!content) {
        publish_head(GuiRectF{0.0, 0.0, 0.0, 0.0});
        record_hover_triangle(hover_triangle_x(), GuiRect{0, 0, 0, 0});
        cairo_restore(cr);
        return;
    }

    // THE DISPLAYED BASIS, not the live viewport: the ruler must agree with the
    // pixels actually on screen, so it reads the same plate epoch the playheads
    // and the flag cache do. That is also what hooks it to the per-pan/zoom
    // repaint — every user-driven viewport change runs the synchronous plate
    // rebuild and repaints the strip, and this pass rides along with it.
    const PlateViewportBasis basis = plate_viewport_basis();
    const int sr = audio.sample_rate();
    if (basis.spp <= 0.0 || sr <= 0) {
        publish_head(GuiRect{0, 0, 0, 0});
        record_hover_triangle(hover_triangle_x(), GuiRect{0, 0, 0, 0});
        cairo_restore(cr);
        return;
    }
    // THE RULER'S COLUMNS ARE THE CANVAS'S (2026-10-09): every tick, digit
    // and the head from the waveform area's x (the panel's first column,
    // 2026-11-19).
    const GuiRect area = waveform_area(app);
    const int cx = area.x;

    // THE WALK WIDTH IS THE PLATE'S OWN, NOT THE LIVE ONE — the same
    // published-width rule the flag cache spells at its wave_w read
    // (waveform_cache.cpp). The spp above comes from the published fingerprint,
    // so the width bounding the tick walk, the label span and the head's
    // cull must be the width that spp was published AGAINST:
    // during the async resize window (on_resize stores new dimensions while the
    // OLD plate stays drawn until the worker publishes) a grown live width
    // would walk ticks across the newly exposed right-hand area at the old
    // plate's scale — ticks disagreeing with the ink they sit over. The
    // live-width fallback mirrors plate_viewport_basis's own cold arm (no plate
    // published yet, spp already live).
    const int wave_w = wf_cache.fp_area_w > 0 ? wf_cache.fp_area_w
                                              : area.w;
    const RulerComb comb = ruler_comb(basis.spp, basis.vp_start,
                                      basis.lattice_origin, sr, wave_w);
    if (!comb.valid) {
        publish_head(GuiRect{0, 0, 0, 0});
        record_hover_triangle(hover_triangle_x(), GuiRect{0, 0, 0, 0});
        cairo_restore(cr);
        return;
    }
    const int64_t step   = comb.step;
    const double  end_ms = comb.end_ms();

    // THE TICKS STAND ON THE RULER'S FOOT (the flipped ruler; render.h's
    // ruler block): each ONE CANVAS LINE wide (waveform_line_px, one U,
    // 2026-11-04, the unit), centered on its time's exact place (the line
    // rule at its exact place, render.h's waveform_line_span), in
    // `ruler_tick`, rising the major's 2 U or the minor's 1 U (4 and 2 device
    // rows on the tablet; scaled_px) from the foot into the ruler's bottom
    // pad, NO SHADOW.
    const int ruler_bottom = lane.y + std::min(ruler_h, lane.h);   // one past
    const int major_top = ruler_bottom - ruler_major_tick_h_px();
    const int minor_top = ruler_bottom - ruler_minor_tick_h_px();

    // THE DIGITS: THUNAR'S COLUMN HEADER (architect 2026-11-19) — THE
    // RULER FACE (gui_font.h's table, `Small`: BOLD 10 U,
    // Arc's `font-size: smaller`, 20 device px on the tablet) in
    // `ruler_text` (the text tone at .55 over the ruler's face, Arc's
    // `.dim-label`; arc_dark 9197A2, architect 2026-11-21), BARE,
    // ON THE LINE-BOX BASELINE, +11 U of
    // the ruler's 16 (render.h's ruler_baseline_px: 22 rows on the tablet).
    const GuiFont font = gui_font(GuiFace::Small);
    const double baseline =
        static_cast<double>(lane.y + ruler_baseline_px());

    // THE COMB IS RIGID UNDER PAN BY ITSELF (architect 2026-11-14; the rule
    // at RulerComb::tick_frames): every tick is painted at its own time's
    // exact place at its exact coverage, so no tick rounds against the
    // screen and a pan moves every one by the same real amount — ticks
    // rounded one by one would step at different moments and shimmer under
    // a grab-pan (architect 2026-08-01: "the ticks are purely informative —
    // I'd rather have smoothness than total precision").
    const int64_t first_step = comb.first_step();
    // THE LABELS ARE CLIPPED AT BOTH ENDS (architect 2026-10-22, "clip"): a
    // label is painted CENTERED on its major's exact place wherever it
    // stands and
    // the walk's clip below cuts it at the canvas's columns [0, wave_w), so
    // under a pan a label slides out a digit at a time: a label dropped
    // whole at an edge makes the numbers "pop in and out … as soon as the
    // number touches the edge of the screen, it disappears". The walk
    // therefore reaches EVERY major
    // whose label can touch the columns: it starts at first_step, whose major
    // stands at or left of column 0, and runs ONE STEP PAST the last column
    // (the loop's break), the major just right of the end whose label's left
    // half reaches in — a label is narrower than a step (the ladder keeps a
    // step at least 112 U, 224 device px, kRulerMinMinorPitchPx times the
    // eight parts, save the coarsest rung's fallback at an absurd zoom-out),
    // so one step each side is all there is.
    // THE TICK'S WIDTH IS THE CANVAS'S LINE, ONE U (hairline_px, the line
    // rule; architect 2026-11-04, the unit), CENTERED ON ITS TIME'S EXACT
    // PLACE (architect 2026-11-14; waveform_line_span).
    const int t = hairline_px();
    // ONE MAJOR'S LABEL at its major's exact place `mark_x` (device px
    // from the waveform's first column, RulerComb::tick_x) and its step
    // time `step_ms`, CENTERED ON THE MAJOR'S EXACT PLACE (architect
    // 2026-11-15, the no-grid arc: the digits stand with their tick): the
    // run's pen is
    // the place less half the run's own width, a real x, no half rounded
    // and no column asked, so the number is centered on the tick painted
    // at that place and moves with it by the same real amount;
    // text_shape's placement is untouched. The label's TIME is the exact
    // step time.
    const auto paint_major_label = [&](double mark_x, double step_ms) {
        // step_ms is INTEGRAL BY CONSTRUCTION (k * step, both int64, the
        // product exact in double at any ruler magnitude), so this is a
        // representation change, not a rounding: llrint reads the integer
        // back and can never meet a tie. (nearbyint is the rule where a
        // fraction is actually rounded; the trim bar's displayed_trim_ms
        // cast makes the same integral-valued claim.)
        const int64_t label_ms = static_cast<int64_t>(std::llrint(step_ms));
        if (label_ms < 0) return;
        // THE RUN FROM THE LABEL RUNS' MEMO (text_shape::memoized_run,
        // 2026-10-13, shared with the cues): a pan repaints the ruler on
        // every frame its damage reaches, and the same timestamps on the same
        // Small face shaped afresh each time. IDENTITY RESTS ON THE MEMO'S
        // PREMISE — a hit is the run shape_text_run returns for this font and
        // these bytes — handed to the same show_shaped_run call below.
        const std::string txt = ruler_label_text(label_ms, step);
        const text_shape::SharedRun handle = text_shape::memoized_run(font, txt);
        const text_shape::ShapedRun& run = *handle;
        // EVERY LABEL IS ONE COLOR (architect 2026-10-02, "give the same
        // colour to all the numbers"): `ruler_text`, bare (the block above).
        // The walk's clip cuts it at the canvas's columns.
        const double x =
            static_cast<double>(cx) + mark_x - run.width_px / 2.0;
        set_palette_source(cr, palette().ruler_text);
        text_shape::show_shaped_run(cr, run, x, baseline);
    };
    // THE WALK'S CLIP: the waveform's columns [0, wave_w) over the ruler's
    // rows, so a tick past the last column carries nothing beside wave_w.
    cairo_save(cr);
    cairo_rectangle(cr, cx, lane.y, wave_w, ruler_bottom - lane.y);
    cairo_clip(cr);
    // THE WALK'S STEPS: from first_step through ONE STEP PAST THE END (the
    // clip rule above): the major right of the last column is walked for
    // its label, its tick drawn only where its line reaches the columns.
    const auto step_walked = [&](int64_t k) {
        return static_cast<double>(k) * static_cast<double>(step) <=
               end_ms + static_cast<double>(step);
    };
    // THE LABELS, EVERY WALKED MAJOR'S, BEFORE ANY TICK: a label paints
    // whether or not its major's tick is on the lane (the walk's start
    // above), the clip cutting it, and the ticks then stand over whatever
    // of a label's ink could reach their rows (the pad keeps them apart:
    // on the tablet the digits' baseline stands 10 rows over the foot, the
    // major rises 4). Cairo's pass whole, ahead of the stamp's (its
    // contract: no cairo drawing between its shapes).
    for (int64_t k = first_step; step_walked(k); ++k)
        paint_major_label(
            comb.tick_x(k, 0),
            static_cast<double>(k) * static_cast<double>(step));
    // THE TICKS, THROUGH THE COVERAGE STAMP (architect 2026-11-14:
    // stamped directly at exact coverage, no cairo path per tick — the
    // ruling at CoverageStampPass, cool_edit_paint.h): each tick
    // one rect with real column edges — the one-U line centered on its own
    // exact place, DRAWN WHEREVER ANY OF IT IS INSIDE THE LANE'S COLUMNS and
    // cut at both edges (waveform_line_span, whose emptiness is the only
    // test there is; architect 2026-11-15, the no-grid arc) — on its whole
    // rows from its top to the ruler's foot, in `ruler_tick` over the
    // ruler's face.
    {
        const GuiColor ink = palette().ruler_tick;
        const double foot = static_cast<double>(ruler_bottom);
        CoverageStampPass ticks;
        ticks.begin(cr);
        for (int64_t k = first_step; step_walked(k); ++k) {
            for (int i = 0; i < kRulerMinorsPerStep; ++i) {
                const WaveformLineSpan span =
                    waveform_line_span(cx, wave_w, comb.tick_x(k, i), t);
                if (span.empty()) continue;
                ticks.rect(span.x0,
                           static_cast<double>(i == 0 ? major_top
                                                      : minor_top),
                           span.x1, foot, ink);
            }
        }
        ticks.end();
    }
    cairo_restore(cr);

    // -- THE HOVER LINE'S TRIANGLE ---------------------------------------------
    //
    // THE WAVEFORM'S HOVER LINE HAS A HEAD IN THE RULER, AS THE PLAYHEAD DOES
    // (architect 2026-11-21: "give the hover stem a triangle, same
    // color as the hover stem. for symmetry"; render.h's render_hover_line,
    // the rule): THE PLAYHEAD HEAD'S OWN DRAWING — the chip's triangle on the
    // ruler's last cue_chip_h_px rows, its apex on the line's center on the
    // ruler's foot, the same clip to the waveform's columns and the same
    // half-head rule (the head block below) — in the palette's `hover_line`,
    // FLAT (no fade), AT THE LINE'S EXACT PLACE (hover_triangle_x: the
    // line's place where it is a tap's that places the playhead; none with
    // the barrel held, the anchor's stem having no head, and none over the
    // main page's waveform's lower half, architect 2026-11-24). Painted
    // HERE, after the digits and the
    // ticks and IMMEDIATELY BEFORE THE PLAYHEAD'S HEAD, so where the two
    // overlap the playhead's head shows. Painted whether or not the line
    // itself yields to a coincident line on the canvas (paint_hover_line):
    // at the playhead's own x it lies under the playhead's head and shows
    // nothing; at a selection stem or the running scanner, which have no
    // head in the ruler, it marks the place. Its cull and its record are
    // ruler_head_box's at its containing column (record_hover_triangle,
    // above).
    {
        const std::optional<double> tri = hover_triangle_x();
        const GuiRect box = tri ? ruler_head_box(containing_pixel(*tri))
                                : GuiRect{0, 0, 0, 0};
        if (box.w > 0 && box.h > 0) {
            const int rows = cue_chip_h_px();
            cairo_save(cr);
            cairo_rectangle(cr, cx, ruler_bottom - rows, wave_w, rows);
            cairo_clip(cr);
            paint_ce_cue_chip(cr, static_cast<double>(cx) + *tri,
                              static_cast<double>(ruler_bottom),
                              palette().hover_line);
            cairo_restore(cr);
        }
        record_hover_triangle(tri, box);
    }

    // -- THE PLAYHEAD'S HEAD ---------------------------------------------------
    //
    // THE HEAD IS COOL EDIT'S CURSOR TRIANGLE IN THE RULER (architect
    // 2026-10-09; render.h's playhead paragraph) — THE SAME DRAWING AS THE
    // MARKER'S CHIP (architect 2026-11-04: "4 accept overlap"): A
    // SMOOTH-EDGED TRIANGLE WITH NO OUTLINE (architect 2026-11-19; the bare
    // triangle of the nominal 4 U rows, cue_chip_h_px, 8 device px on the
    // tablet), AT THE PLAYHEAD'S EXACT x, ITS APEX ON THE PLAYHEAD LINE'S
    // CENTER (architect 2026-11-14: "I think the chips should also go
    // anti-aliased", "Agree on both."; cool_edit_paint.h's THE CUE'S CHIP
    // owns the drawing, render.h's cue block its lengths) — its fill the
    // palette's `playhead_head` (arc_dark A5ABB5, the stem's color,
    // architect 2026-11-21), NO SHADOW (2026-11-02), the head's own tone
    // beside the line's static `playhead_line` (render_playhead), THE
    // TRIANGLE ON THE RULER'S LAST cue_chip_h_px DEVICE ROWS (200 %: rows
    // 192 .. 199), its apex on THE BOTTOM EDGE OF THE RULER'S FOOT ROW, over
    // the ticks' feet (2026-10-09). It stands over the
    // ticks and digits the walk above laid down, covering whatever lies
    // under its whole-covered pixels and blending its edge over them — ITS
    // TOP REACHES INTO THE DIGITS where it stands under a label, ACCEPTED
    // (architect 2026-11-04: "timestamp not really important for fine tune,
    // just ballpark"): no clipping, no avoidance, as a chip paints over a
    // label. NO SNAP, NO AVOIDANCE: it may stand on a marker's column, the
    // cue's chip being in the marker lane below (render.h's playhead
    // paragraph). It draws NOTHING across the trim bar, the marker lane and
    // the lines between the lanes; its canvas line is paint_playheads'.
    //
    // The whole head is the RESTING CURSOR'S: the history view, the render
    // player and the audition reach it through this one block, and the scanner keeps
    // its bare waveform line (paint_scanner). THE HEAD HAS NO HOVER
    // (architect 2026-11-21: "very hard to see ... very hard to
    // stably trigger"): `playhead_head` flat, the hover line's triangle under
    // it where the pen stands on it (the block above).
    //
    // THE HALF-HEAD RULE (architect 2026-09-26):
    // the head paints whenever any part of it overlaps the waveform's columns
    // [0, wave_w), CLIPPED to them, so a playhead whose column lies just past
    // either edge shows the head's nearer half there — a frame in the song's
    // last half-column rounds to grid point wave_w, one past the last column
    // (End's landing at the whole-song zoom), and the head's left half at the
    // edge keeps that playhead on screen at its true point.
    {
        // The line's own column (playhead_pixel_x on the plate basis and
        // its lattice origin) — the cull's, the hit's and the damage box's —
        // and its exact place (playhead_exact_x on the same), where the head
        // is painted, its apex on the line's center.
        const int col   = playhead_pixel_x(
            app, static_cast<int64_t>(basis.vp_start), basis.spp,
            basis.lattice_origin);
        const double x  = playhead_exact_x(
            app, static_cast<int64_t>(basis.vp_start), basis.spp,
            basis.lattice_origin);
        // The head's rows, the chip's height (render.h's cue_chip_h_px).
        const int rows  = cue_chip_h_px();
        // THE TWO EXTENTS (render.h's cue block): the painted reach, the
        // columns [col − reach, col + reach) the head can touch, cut to the
        // waveform's columns — the cull here, ruler_head_box's, the one box
        // of both ruler heads — and the hit extent [x − left, x + right) off
        // the head's exact place, the published hit's.
        const GuiRect head_box = ruler_head_box(col);
        const int left  = cue_chip_hit_left_px();
        const int right = cue_chip_hit_right_px();
        GuiRectF head_hit{0.0, 0.0, 0.0, 0.0};
        if (head_box.w > 0 && head_box.h > 0) {
            const int head_top = ruler_bottom - rows;
            // THE HEAD'S CLIP: the waveform's columns over the head's own
            // rows, the ruler's last `rows` — whole pixels, the stamp's clip
            // box. The apex on the foot row's bottom edge, `ruler_bottom`.
            cairo_save(cr);
            cairo_rectangle(cr, cx, head_top, wave_w, rows);
            cairo_clip(cr);
            paint_ce_cue_chip(cr, static_cast<double>(cx) + x,
                              static_cast<double>(ruler_bottom),
                              palette().playhead_head);
            cairo_restore(cr);
            // THE HEAD'S HIT (architect 2026-10-09, the head drag;
            // point_on_playhead_head, input_pointer.cpp): THE HEAD AT ITS
            // EXACT PLACE (architect 2026-11-15, the no-grid arc: "yes, I'd
            // like to move to fractional hitboxes.") — the real interval
            // [x − left, x + right) cut to the waveform's columns as the
            // clip above cuts them, over the head's `rows` device rows of
            // the ruler's (render.h's THE CHIP'S TWO EXTENTS, the cue
            // chip's own box), the painted head within a px of it
            // and nothing beyond ("I don't think we should get in the habit
            // of making invisible hitboxes"), published by the pass's rule
            // (publish_head, the pass's head); none where the cut leaves
            // nothing (a head showing only its painted reach's last pixels
            // at an edge).
            const double x0 = std::max(0.0, x - static_cast<double>(left));
            const double x1 = std::min(static_cast<double>(wave_w),
                                       x + static_cast<double>(right));
            if (x1 > x0)
                head_hit = GuiRectF{static_cast<double>(cx) + x0,
                                    static_cast<double>(head_top), x1 - x0,
                                    static_cast<double>(rows)};
        }
        publish_head(head_hit);
    }

    cairo_restore(cr);
}

// -- GuiPaintHandler::paint_waveform_plate -------------------------------

void GuiPaintHandler::paint_waveform_plate(GuiCanvasSink& sink,
                                           const GuiRect& area) {
    // The live plate (wf_cache.columns) is produced by one of two paths,
    // both of which leave this paint path draw-only:
    //   1. Worker full render — maybe_enqueue_waveform_render
    //      dispatches a full-window render on GuiWaveformWorker,
    //      which swaps into wf_cache.columns on completion. Fires
    //      for UNDRIVEN changes — resize, the launch load — and as the
    //      on_tick backstop for any residual fingerprint drift (a
    //      warp_frame_map hash included). Map EDITS themselves are
    //      user-driven and take path 2, and so does FOLLOW'S CAMERA
    //      (2026-09-02) — its page-in and its scroll's frames (the playhead
    //      line is drawn onto that very frame, so the move cannot wait a
    //      publish — Viewport::follow_scroll_if_needed, follow_scanner).
    //   2. Synchronous full render — force_synchronous_waveform_rebuild
    //      renders the full window inline on the GUI thread for every
    //      USER-DRIVEN viewport change: zoom, center-on-playhead, the
    //      one-shot jumps, and panning/scrolling, so a moving plate and a
    //      resting one come off one route (2026-07-26).
    // The paint path is draw-only — it records whatever plate the live
    // slot currently holds. For worker-path renders that may
    // be a one- or two-frame-old viewport during the worker-rebuild
    // window; the synchronous path updates the plate in the same
    // frame, so it has no such lag. The flag layer closes
    // any mismatch by layering flags keyed off the same displayed-viewport.
    //
    // If no plate is rendered yet (initial load, before the first
    // worker completion), the sink records nothing and the canvas
    // ground fill shows through. The user-visible difference is one
    // extra paint frame of empty canvas between load and first
    // waveform display, masked by the open's PRESENTATION HOLD (platform.h's
    // head; main.cpp's initial-load / release block), which keeps the
    // empty-waveform frame on screen until live_plate_published releases it
    // with the first complete picture.
    //
    // DRAW-ONLY HERE: this call records the
    // plate as the renderer produced it, drawn once over the plain
    // `waveform_canvas` ground render_canvas laid — the plate's transparent
    // gaps show that ground, the canvas having that one painter. No pass
    // recolours the waveform at rest (no out-of-trim dim: the trim bar is
    // the window's picture, 2026-07-26); WHILE A SWEEP'S
    // POINTER IS DOWN the sweep highlight blends its span toward white over
    // the plate and every line after it (paint_sweep_highlight, the list's
    // last record, architect 2026-11-12).
    //
    // The clip is the AREA, the canvas (2026-10-09), so a plate published at
    // a stale size never paints over the lanes and lines around it.
    //
    // THROUGH THE CANVAS SINK (2026-10-13, canvas_sink.h): the list takes
    // the live COLUMN BOUNDS (WaveformCache::columns) and the published
    // inks, the GPU rasterizing the antialiased plate from them
    // (GuiCanvasSink::plate; kListFragmentShader, gl_canvas.cpp).
    sink.plate(area, wf_cache.columns, wf_cache.fp_inks);
}

// -- GuiPaintHandler::plate_viewport_basis ------------------------------

// See the declaration comment in paint_handler.h: the fp-recipe basis locked to
// the blitted plate while the worker rebuilds, with the live spp fallback when
// no plate has published a span yet.
GuiPaintHandler::PlateViewportBasis
GuiPaintHandler::plate_viewport_basis() const {
    PlateViewportBasis b;
    b.spp = wf_cache.fp_area_w > 0
        ? recovered_painter_spp(wf_cache.fp_vp_end - wf_cache.fp_vp_start,
                                wf_cache.fp_area_w)
        : painter_samples_per_pixel(app, audio, waveform_area(app));
    b.vp_start = static_cast<double>(wf_cache.fp_vp_start);
    b.lattice_origin = wf_cache.fp_lattice_origin;
    return b;
}

// -- GuiPaintHandler::hover_line_x --------------------------------------

// THE HOVER LINE'S PLACE (the declaration; the rule at render.h's
// render_hover_line): by the stored gate answer, on the plate basis
// paint_playheads hands the playhead's line —
//   Tap: the frame the tap would land on, THE CLICK FAMILY'S ONE ROAD
//     (playhead_landing_at_click_x: the pen's real place on the painted
//     item basis, llrint, the live domain's clamp; none off the strip),
//     back to its exact place by the playhead line's own expression
//     (cursor_frame_exact_x, playhead_exact_x's, on wf_cache.fp_vp_start as
//     paint_playheads passes it), so the playhead the tap seats stands on
//     this very double, save where the placement's keep-visible camera
//     moves the picture (the same frame then, render.h's exception);
//   Anchor: the zoom's seat at the pen's real place (zoom_anchor_seat_at,
//     the seat's own conversion) through the anchor stem's own place
//     (strip_anchor_stem_x, as paint_strip_drag_anchor reads it), so the
//     white stem stands where this line stood when the zoom starts.
// None with no place, no area or no plate span to place on.
std::optional<double> GuiPaintHandler::hover_line_x() const {
    using Place = AppState::HoverLine::Place;
    const Place place = app.hover_line.place;
    if (place == Place::None) return std::nullopt;
    const GuiRect area = waveform_area(app);
    if (area.w <= 0 || area.h <= 0) return std::nullopt;
    const PlateViewportBasis basis = plate_viewport_basis();
    if (basis.spp <= 0.0) return std::nullopt;
    const double rel_x = app.last_mouse_rx - static_cast<double>(area.x);
    if (place == Place::Anchor)
        return strip_anchor_stem_x(zoom_anchor_seat_at(app, audio, rel_x).sample,
                                   basis.vp_start, basis.spp,
                                   basis.lattice_origin, area.w);
    const std::optional<int64_t> landing =
        playhead_landing_at_click_x(app, audio, rel_x);
    if (!landing) return std::nullopt;
    return cursor_frame_exact_x(*landing, wf_cache.fp_vp_start, basis.spp,
                                basis.lattice_origin);
}

// THE HOVER LINE'S TRIANGLE'S PLACE (the declaration): the line's own place
// where it is a tap's that would place the playhead, none with the barrel
// held, no line, or the pen over the main page's waveform's lower half
// (architect 2026-11-24), by the press's own half test (waveform_lower_half,
// render.h) on the pen's containing pixel, the row the press reads
// (GuiPointerPlace's invariant). A Tap place below the waveform does not
// exist, so the test needs no foot.
std::optional<double> GuiPaintHandler::hover_triangle_x() const {
    if (app.hover_line.place != AppState::HoverLine::Place::Tap)
        return std::nullopt;
    if (!app.history_mode.active &&
        waveform_lower_half(waveform_area(app), app.last_mouse_y))
        return std::nullopt;
    return hover_line_x();
}

// -- THE MARKER'S FACE AS PAINTED (the contracts at the declarations,
//    paint_handler.h; the rule at AppState::FaceFades' THE MARKER'S FACE;
//    architect 2026-11-21) ---------------------------------------------------

// THE LANE'S HOVER FOR A PASS: the table of the marker faces that are not
// at rest — every record's stored Hover weight, and the hovered marker's
// look at once where it has no record (a face's two answers,
// AppState::FaceFades) — and a lookup over it; every other cue 0. A few
// entries: the hovered marker and those still fading out.
CueLaneHover GuiPaintHandler::cue_hover_of() {
    using FaceFades = AppState::FaceFades;
    const FaceFades& h = app.face_fades;
    lane_hover_weights_.clear();
    for (const FaceFades::Record& r : h.records)
        if (r.mix[FaceLook::Hover] > 0.0)
            lane_hover_weights_.emplace_back(r.face.cue_key(),
                                             r.mix[FaceLook::Hover]);
    if (!h.hovered.none() && h.find(h.hovered) == nullptr)
        lane_hover_weights_.emplace_back(h.hovered.cue_key(), 1.0);
    CueLaneHover out;
    out.listing = marker_lane_listing(app);
    if (!lane_hover_weights_.empty())
        out.weight_of = [this](const CueKey& k) {
            for (const std::pair<CueKey, double>& e : lane_hover_weights_)
                if (e.first == k) return e.second;
            return 0.0;
        };
    return out;
}

// THE CUES' REST IN ONE WALK OF THE RECORDS (the declaration): no record,
// no hovered marker and no laid-out cue painted lit.
bool GuiPaintHandler::lane_cues_rest() const {
    const AppState::FaceFades& h = app.face_fades;
    return h.records.empty() && h.hovered.none() &&
           cue_pass_hovered_cues() == 0;
}

// THE CLOCK'S COMPARE: the cues on a standing layout only (the cache's
// record, FlagCache::layout_stands), damage alone — but a changed cue with
// no pixel on the waveform's columns, whose weight it retires
// (cue_hover_regions).
void GuiPaintHandler::damage_lane_hovers() {
    if (lane_cues_rest() || flag_cache.surface == nullptr ||
        !flag_cache.layout_stands)
        return;
    const CueLaneHover hover = cue_hover_of();
    std::vector<GuiRect>& rects = flag_cache.hover_damage_scratch;
    rects.clear();
    cue_pass_hover_damage(hover.weight_of, rects);
    for (const GuiRect& r : rects)
        gui.invalidate_region(r.x, r.y, r.w, r.h);
}

// THE FRAME'S REPAINT: the same, the cues repainted into the cache — the
// pre-paint hook's step after the owed plate rebuild (main.cpp), so it
// paints into the cache the frame shows and, after a rebuild that read the
// same weights, finds nothing to repaint.
void GuiPaintHandler::sync_lane_hovers() {
    if (lane_cues_rest() || flag_cache.surface == nullptr ||
        !flag_cache.layout_stands)
        return;
    const CueLaneHover hover = cue_hover_of();
    std::vector<GuiRect>& rects = flag_cache.hover_damage_scratch;
    rects.clear();
    cue_pass_sync_hover(flag_cache.surface, flag_cache.origin_y,
                        hover.weight_of, rects);
    for (const GuiRect& r : rects)
        gui.invalidate_region(r.x, r.y, r.w, r.h);
}

// THE RULER HEAD'S PAINTED BOX (the declaration): paint_ruler_row's head
// block's own numbers — the live lane and area, the plate's published width
// the walk reads.
GuiRect GuiPaintHandler::ruler_head_box(int col) const {
    const GuiRect lane = top_ruler_row_area(app);
    const GuiRect area = waveform_area(app);
    if (lane.w <= 0 || lane.h <= 0 || area.w <= 0) return GuiRect{0, 0, 0, 0};
    const int wave_w = wf_cache.fp_area_w > 0 ? wf_cache.fp_area_w : area.w;
    const int reach = cue_chip_paint_reach_px();
    const int rows  = cue_chip_h_px();
    const int ruler_bottom = lane.y + std::min(ruler_h_px(), lane.h);
    const int x0 = std::max(area.x, area.x + col - reach);
    const int x1 = std::min(area.x + wave_w, area.x + col + reach);
    if (x1 <= x0 || rows <= 0) return GuiRect{0, 0, 0, 0};
    return GuiRect{x0, ruler_bottom - rows, x1 - x0, rows};
}

// -- GuiPaintHandler::phase_reset_overlay_band / its ring pass ------------

// Resolves the band shown ahead of the focused phase reset marker: from the
// marker's stem column to where the reset's SEED GRAIN ends, in target time.
// Paint-only: no persisted state, nothing on disk, no settings key, no undo
// interaction.
//
// THE BAND IS DERIVED, NOT A CONSTANT (architect 2026-09-02; the model and
// the derivation of the lead-in it depicts are at
// GuiPhaseResetMarkersOps::drop_phase_reset_lead_in_at_playhead,
// phaseresetmarkers_ops.cpp — the one prose home). The engine seeds a reset
// at the LAST synthesis frame whose window CENTRE ≤ the authored frame
// (phase_reset_seed_frame_index, warp_frame_map_view.h — the engine's rule
// mirrored) and that
// frame re-synthesizes its window verbatim — the seed grain, centred on the
// seed centre C, ending at C + N/2 — with propagation resuming past it. So:
//   LEFT EDGE  = the marker's own column (the stem's placement), the
//                authored event;
//   RIGHT EDGE = the seed centre's target image + N/2, i.e. m·kRs +
//                kPhaseResetLeadInSamples in output samples — where the
//                verbatim grain ends and the map-placed, fully re-phased
//                output begins.
// The band is what the drop's lead-in clears and what Space's lead-in launch
// skips (the launch reads the SELECTION predicate's exact
// marker + kPhaseResetLeadInSamples, never this painted edge).
// CONSEQUENCES, which are the point: the right edge sits on the engine's hop
// lattice, so it STANDS STILL while the reset is nudged within one hop cell
// and SNAPS a whole hop when the reset crosses a schedule frame's centre —
// the moment the render's bytes actually change (two resets inside one cell
// are one event). BOTH EDGES ARE PAINTED AS MAPPED COLUMNS (the column block
// below): the far edge takes its own column from its lattice point exactly as
// the near edge takes the marker's, so the standing-still is what the screen
// shows and not merely what the samples do. Its width is at most
// kPhaseResetLeadInSamples TO THE SCHEDULE'S ROUNDING — that when the marker sits on a seed centre — and at
// least about N/2 − R_s + 1 samples (the marker just short of the next
// centre); the static_assert at the constant pins the drop's offset to the
// seed window's half-width, which is exact, not the painted width, which
// carries the rounding. THE RESIDUE, ACCEPTED AND RECORDED (architect
// 2026-09-02, "no effect on audio output; accept and record"; the three terms,
// their slope and the worked case are at the drop's comment, the one prose
// home — this site states only its own share): the engine's placement compare
// is on the schedule's ROUNDED window start and this mirror rounds with it, so
// a seed centre up to half a source frame past the reset still qualifies, and
// its image is HALF A SOURCE FRAME AT THE LOCAL SEGMENT SLOPE
// 1/(tempo · marker_scale · settings_scale) — a fraction of a sample at unity
// tempo, up to ~8 at the slope ceiling of 16, which a resolved
// label-reference segment shares. THIS SITE ADDS THE THIRD TERM: the
// nearbyint(T) below is up to another half OUTPUT sample of painted width. So the band can
// come out that much wider than N/2 (the worked case — tempo 0.30, reset
// at source 307 — paints 2049 where N/2 is 2048). NOT CLAMPED to N/2: the
// clamp would hide the engine's geometry rather than fix it, and this band
// exists to depict that geometry. It reaches no audio and it is SUB-PIXEL at
// the working zoom for every resolved slope; it is NOT the trim crop's rounding
// class: the trim's rounding is transient, while this seam sits in every
// deliverable's geometry.
//
// DAMAGE. The right edge depends on the reset's frame and on the displayed
// map, both of which the left edge already depended on, so no new damage
// owner is needed: a nudge and a drag commit pay the FULL waveform-area
// invalidate (position_nudge.cpp's tail, marker_drag.cpp's commit), every
// map change (a cent step, a warp move) runs the full waveform damage
// beside its plate re-warp (warpmarkers_ops.cpp), and the drag's every
// motion event rebuilds the flag cache in the event, whose tail damages the
// ring's four sides where it stood and where it stands
// (paint_phase_reset_overlay_ring's DAMAGE). A hop snap under any of them
// rides that damage.
//
// THE GEOMETRY AND VISIBILITY OWNER, kept SEPARATE from its one consumer
// (paint_phase_reset_overlay_ring) rather than folded into it. It carries every
// visibility gate — view, focus, the multi-select suppression, the eligible-marker
// resolve, the sub-pixel and offscreen refusals — plus the clipped span, and
// Selection::phase_overlay_subject MIRRORS its selection-state gates — MINUS the
// geometry ones, which are not selection state — to decide whether a restore's
// sanitize changed the subject and whether Space auditions the lead-in. One
// rule, so it stays one function; that mirror's own reader inventory lives at
// its declaration in selection.h. The ring is the overlay's whole visual
// (architect 2026-07-27).
//
// Painted in T+P ALONE, never in S+P, and this is a
// phase-reset-only surface with no warp sibling (naming-symmetry asymmetry,
// recorded here per CLAUDE.md). The seed grain is an OUTPUT-domain extent —
// the engine's window, on the engine's output lattice — so target time is
// where it is a fixed picture; source view would show a map-dependent,
// varying width, misrepresenting it. And S+P is the ROUGH-PLACEMENT view
// (architect 2026-10-12: "the purpose of the overlay is
// fine-tuning", which T+P alone does): S+P's drop takes the lead-in but
// paints no band, and its drag rides no ring.
// A seed grain is a phase-reset-only concept, so there is nothing on the
// warp axis to mirror.
GuiPaintHandler::PhaseResetOverlayBand
GuiPaintHandler::phase_reset_overlay_band(const GuiRect& area) const {
    PhaseResetOverlayBand out;
    // Visibility: always-on for the focused enabled marker while the global
    // W/P mode is on P, in target view; never source view. Everything
    // downstream is domain-agnostic.
    if (app.active_markers_view != 'P') return out;
    if (app.active_audio_view != 'T') return out;
    if (area.w <= 0 || area.h <= 0) return out;
    // THE HISTORY VIEW SUPPRESSES THE RING (architect 2026-08-05). The view
    // paints the DELTA and no live marker surface at all — the lane's flags and
    // its stems go through the lane's own producer ("the history mode owns the
    // lane whole", waveform_cache.cpp) — and this ring is live-store display
    // exactly as they are: what triggers it is app.last_selected_marker, the
    // LIVE focus, which the mode neither reads nor clears, so the view opened
    // with a phase reset focused in P + target would leave the ring painting
    // alone over the diff. It joins that suppressed inventory here, at the
    // visibility owner rather than at the painter, so the one function still carries every gate.
    // NO DAMAGE OWNER IS NEEDED for the appear/disappear: the mode's entry and
    // exit each end in viewport.invalidate_all() (open_history_mode_fresh /
    // close_history_mode), which is the whole window.
    // Selection::phase_overlay_subject deliberately does NOT mirror this gate:
    // that mirror is SELECTION state, and the mode is no more selection state
    // than the geometry gates below are. The divergence has no visible
    // consequence: the mirror's other reader is Space's lead-in launch, and
    // Space is a consumed no-op in the view, which plays nothing (2026-08-05).
    if (app.history_mode.active) return out;
    // The multi-select suppression (architect 2026-07-23): the overlay depicts ONE
    // focused reset's lead-in, a single-focus authoring aid, so a MULTI-select
    // (2+ members) suppresses it — the state is about a span of markers rather
    // than a single focus, and the overlay would clutter. (A singleton or empty
    // selection shows it; the multi-select builders all publish,
    // so the overlay's appear/disappear rides their flag rebuild's ring
    // damage, paint_phase_reset_overlay_ring's DAMAGE.)

    if (app.selected_markers.size() >= 2) return out;

    // Paint sample: the exact expression render.cpp's file-local
    // frame_to_paint_sample uses, so marker and overlay can never disagree.
    double ms;
    // The band's extent in output samples: from the marker's paint sample to
    // the seed grain's end, derived in the block below from the same frame
    // and the same map the paint sample reads.
    int64_t width_samples;
    {
        const auto& markers = app.phaseresetmarkers.markers();
        const int idx = app.last_selected_marker;
        if (idx < 0 || idx >= static_cast<int>(markers.size())) return out;
        const auto& marker = markers[idx];
        // Skip a disabled focused reset — a disabled phase reset paints no
        // overlay, reading its `disabled` bool directly (phase resets carry no
        // labels).
        if (marker.disabled) return out;

        // Map selection: the DISPLAYED paint basis (displayed_or_live_target_map
        // — the SAME map the flags, stems, drag overlay and riding playhead read,
        // falling back to the live cache when cold), so the overlay stays locked
        // to the reset it annotates even inside a worker publish window where the
        // displayed map lags the live cache. No map means identity (matching the
        // stem renderer's fallback). We are already known to be in target view.
        const std::vector<WarpFrameMapSegment>* tmap = nullptr;
        const std::vector<WarpFrameMapSegment>& m =
            displayed_or_live_target_map(app, audio);
        if (!m.empty()) tmap = &m;

        // Effective time: during a phase-reset-mode drag, read the focused
        // marker's proposed time through the DragOverlay (same construction
        // as hit_test_flag). A warp-mode drag's indices refer to the warp
        // list, so guard on drag_mode 'P'; otherwise use the live store's
        // time.
        double eff_time = marker.time_frame;
        if (app.drag.active && app.drag.drag_mode == 'P') {
            DragOverlay ov;
            ov.indices = &app.drag.dragging_markers;
            ov.times   = &app.drag.moveable_times;
            eff_time = ov.effective_time(idx, marker.time_frame);
        }

        const size_t src_frame =
            static_cast<size_t>(std::nearbyint(eff_time));
        if (tmap && !tmap->empty()) {
            ms = std::nearbyint(map_source_to_target(src_frame, *tmap));
        } else {
            ms = std::nearbyint(eff_time);
        }

        // The right edge: the engine's seed frame for this reset, under the
        // same displayed map (empty = identity, the rule unchanged), then its
        // target image plus the seed window's half-width. The GUI's target
        // coordinates are the FULL target-frame domain and the trimmer's
        // pre-roll re-anchors on hop multiples of that same domain, so the
        // lattice m·kRs is the same under a trim — no anchor term.
        const int64_t seed_m = phase_reset_seed_frame_index(
            static_cast<int64_t>(src_frame), m);
        const int64_t grain_end = seed_m * kRs + kPhaseResetLeadInSamples;
        width_samples = grain_end - static_cast<int64_t>(ms);
        // ≥ 1 by construction: the seed centre's image is at most the reset's
        // TO THE SCHEDULE'S ROUNDING, so grain_end − ms > N/2 − R_s. The
        // clamp guards that rounding edge only, never a real geometry. That
        // same rounding is the residue recorded at this function's header and
        // derived at the drop's comment: the band's other end can run past N/2
        // by half a source frame AT THE LOCAL SEGMENT SLOPE — plus the half
        // output sample the nearbyint above puts into `ms` — for exactly the
        // reason this end can fall under the marker.
        width_samples = std::max<int64_t>(1, width_samples);
    }

    // Displayed-viewport recipe: same as paint_playheads, so the overlay
    // stays locked to the blitted plate while the worker
    // rebuilds against a viewport change.
    const PlateViewportBasis basis = plate_viewport_basis();
    const double spp = basis.spp;
    if (spp <= 0.0) return out;
    const double vp_start = basis.vp_start;

    // BOTH EDGES ARE MAPPED, EACH FROM ITS OWN VALUE — the left from the
    // marker's paint sample, which is the stem renderer's own placement, the
    // right from the grain end, which is the lattice point the header
    // derives — so the far edge sits on screen where its lattice point sits
    // in samples: it stands still while the reset is nudged inside one hop
    // cell and snaps a whole hop at the boundary, which is what the header's
    // "STANDS STILL" sentence promises. The ring is painted, and gated, at
    // the two values' exact places (displayed_x_at, below; architect
    // 2026-11-14; the gates 2026-11-15).
    const double right_ms = ms + static_cast<double>(width_samples);
    // THE EXACT PLACES the ring is painted at (displayed_x_at,
    // warp_frame_map_view.h) — AND ITS GATES' (architect 2026-11-15, the
    // no-grid arc: the ring shows iff its real span meets the area; no
    // column is asked).
    const double left_x =
        displayed_x_at(ms, vp_start, spp, basis.lattice_origin);
    const double right_x =
        displayed_x_at(right_ms, vp_start, spp, basis.lattice_origin);

    // Too-zoomed-out: an extent under one px wide paints nothing at all: no
    // sliver, no clamped minimum.
    if (right_x - left_x < 1.0) return out;

    // THE RING'S REAL SPAN is [left_x − t / 2, right_x) — its left side the
    // line centered on the reset's place, its right side flush inside the
    // grain's end (paint_phase_reset_overlay_ring) — and the band shows
    // whenever any of it lies inside the area's columns [0, area.w), cut at
    // the edges, even where the reset's own place is off-screen left (the
    // tail can be visible while the left side is not).
    const double half_t = static_cast<double>(waveform_line_px()) / 2.0;
    if (!(right_x > 0.0) ||
        !(left_x - half_t < static_cast<double>(area.w)))
        return out;

    out.valid    = true;
    out.left_x   = left_x;
    out.right_x  = right_x;
    return out;
}

// THE OVERLAY RING — the phase-reset overlay's WHOLE visual (architect
// 2026-07-27): the band's border and nothing else, no fill, so the band
// READS as the edges of a span rather than as a tinted region, painted
// AFTER the plate and over the ink.
//
// THE RING IS FOUR SOLID ONE-U LINES IN THE `cue_outline` (architect
// 2026-11-04; the ring and the cue one unit, 2026-09-17, so it wears the
// selection stem's dark line, 21252B, its line of kArcDarkTones), WHATEVER THE
// SELECTION, a coincident reset's too (its
// struck label the mark, architect 2026-10-26),
// EVERY SIDE AT ITS EXACT PLACE (architect 2026-11-14: "the
// anti-aliasing I would like to commit to that as well, the full
// anti-aliasing"; the rule at render.h's waveform_line_span), XL the
// reset's own exact place and XR the grain end's CUT TO THE AREA'S RIGHT
// EDGE, both in window px (the band's left_x and right_x off the area's x):
//   THE LEFT SIDE the line centered on the reset's frame, [XL − t / 2,
//     XL + t / 2] (waveform_line_px, one U), drawn wherever any of it is
//     inside the area and cut to the area's columns (waveform_line_span,
//     the line's one edge rule), so a reset off the area's left edge by
//     half a U or more paints no left side; THE RIGHT SIDE
//     [XR − t, XR], flush inside the band, so a band cut at the area's
//     right edge draws it there, flush, as the trim bar's clipped span
//     reads. BOTH ON THE ROWS BETWEEN THE RUNS — the canvas's rows less its
//     first and last t, the stereo divider's row crossed (architect
//     2026-11-02) — so no cell of a corner is blended twice.
//   THE TOP RUN on the canvas's first t rows and THE BOTTOM RUN on its
//     last t, from the left side's outer edge XL − t / 2 (cut to the area's
//     left edge) through XR, so the corners close at every t.
// THE LEFT SIDE YIELDS TO ITS RESET'S SELECTION STEM (THE COINCIDENT LINES,
// paint_playheads' paragraph the rule; stem_stands_at): where a published
// stem stands on the reset's exact x the stem — a later record of the same
// width and color over the same rows — is the left side, and this one is
// not drawn, so no cell of the two is blended twice; the runs' ends under
// that stem, on the canvas's first and last t rows, are. ON A BAND UNDER
// 1.5 t WIDE the right side reaches back over the left side's interval and
// the cells both cover are blended twice too — one color, a fringe a
// little darker than its coverage; left as it falls (lines at different
// places blend in list order).
// THE PALETTE'S WORD AT EXACT COVERAGE: blended rects at 100 percent
// (GuiCanvasSink::blended_rect), the word itself on every cell a side
// covers whole — at the tablet's even t whole places are whole cells — and
// the word over what lies beneath by the cell's coverage where an edge
// crosses it. No other
// reader takes the ring's cells: it is no hit target.
// DAMAGE (architect 2026-11-16, the beats): this pass paints live at every
// list build from app state, never from a cached surface, and every change
// to its inputs misses the flag cache's fingerprint, WHOSE REBUILD'S TAIL
// DAMAGES THE RING (maybe_rebuild_flag_cache, waveform_cache.cpp): the four
// sides where the last rebuild left them and the four where they now stand,
// each side's own cells (phase_reset_ring_sides and phase_reset_ring_damage
// below), where the miss is the marker-driven content alone — a marker
// drag's motion, a nudge, a selection change — and the whole waveform area
// with every other field; a restore's sanitize that changed the subject
// adds the whole area itself (Selection::damage_overlay_on_subject_change,
// the one selection write that runs no rebuild) and a palette install the
// whole window. THE GEOMETRY THIS PASS DRAWS IS NOTED AGAINST THE ONE THAT
// REBUILD LAST COMPARED (note_ring_drawn, FlagCache's `ring_declared`): a
// frame that draws another — served between a write and the tick's
// rebuild, or promoting a changed item map — has put a geometry on part of
// the canvas no damage was declared for, and the next rebuild declares the
// whole area. A disabled reset paints no ring (the band's gate).
// THROUGH THE CANVAS SINK (2026-10-13, canvas_sink.h): four records at most.
void GuiPaintHandler::paint_phase_reset_overlay_ring(
    GuiCanvasSink& sink, const GuiRect& area) {
    const PhaseResetOverlayBand band = phase_reset_overlay_band(area);
    note_ring_drawn(phase_reset_ring_sides(band, area));
    if (!band.valid) return;

    const int      t    = waveform_line_px();
    const GuiColor ink  = palette().cue_outline;
    const double   ax0  = static_cast<double>(area.x);
    const double   ax1  = static_cast<double>(area.x + area.w);
    const double   xl   = ax0 + band.left_x;
    const double   xr   = std::min(ax0 + band.right_x, ax1);
    // The canvas's rows: the runs' t at its head and foot, the sides between.
    const double y0 = static_cast<double>(area.y);
    const double y1 = static_cast<double>(area.y + area.h);
    const double ya = y0 + static_cast<double>(t);
    const double yb = y1 - static_cast<double>(t);
    // THE RUNS, from the left side's outer edge through the right side's.
    const double run_lo =
        std::max(xl - static_cast<double>(t) / 2.0, ax0);
    sink.blended_rect(run_lo, y0, xr, ya, ink, 100);
    sink.blended_rect(run_lo, yb, xr, y1, ink, 100);
    // THE LEFT SIDE, the line's own span (drawn where any of it is inside,
    // cut at the edges) — unless its reset's stem stands on it (the
    // coincident lines).
    if (!stem_stands_at(area, band.left_x)) {
        const WaveformLineSpan left =
            waveform_line_span(area.x, area.w, band.left_x, t);
        sink.blended_rect(left.x0, ya, left.x1, yb, ink, 100);
    }
    // THE RIGHT SIDE, flush inside the band.
    sink.blended_rect(std::max(xr - static_cast<double>(t), ax0), ya, xr, yb,
                      ink, 100);
}

// THE RING'S FOUR RECORDS AS REAL RECTS, FOR ITS DAMAGE (architect
// 2026-11-16, the beats; GuiPhaseResetRingSides, paint_handler.h): the top
// run, the bottom run, the left side and the right side of `band` over
// `area`, each the real edges the painter above hands the sink. IN LOCKSTEP
// WITH paint_phase_reset_overlay_ring: every expression here is that
// body's own, restated (the painter is not routed through this — its
// arithmetic is the picture and stays where it is read), so a change to
// either is a change to both. The left side is given whether or not the
// painter draws it (the type's note). No band, no sides.
GuiPhaseResetRingSides GuiPaintHandler::phase_reset_ring_sides(
    const PhaseResetOverlayBand& band, const GuiRect& area) {
    GuiPhaseResetRingSides out;
    if (!band.valid) return out;
    const int    t   = waveform_line_px();
    const double ax0 = static_cast<double>(area.x);
    const double ax1 = static_cast<double>(area.x + area.w);
    const double xl  = ax0 + band.left_x;
    const double xr  = std::min(ax0 + band.right_x, ax1);
    const double y0  = static_cast<double>(area.y);
    const double y1  = static_cast<double>(area.y + area.h);
    const double ya  = y0 + static_cast<double>(t);
    const double yb  = y1 - static_cast<double>(t);
    const double run_lo =
        std::max(xl - static_cast<double>(t) / 2.0, ax0);
    const WaveformLineSpan left =
        waveform_line_span(area.x, area.w, band.left_x, t);
    out.valid   = true;
    out.side[0] = {run_lo, y0, xr, ya};
    out.side[1] = {run_lo, yb, xr, y1};
    out.side[2] = {left.x0, ya, left.x1, yb};
    out.side[3] = {std::max(xr - static_cast<double>(t), ax0), ya, xr, yb};
    return out;
}

// THE RING'S DAMAGE FOR A CHANGE OF GEOMETRY (architect 2026-11-16, the
// beats): the cells of the four sides `before` and of the four `after`,
// EACH SIDE ITS OWN RECT — the runs are wide and two rows thin, the sides
// thin and the canvas tall, so their bounding box would be the band's whole
// face — a side's cells the floor of its real edges through their ceiling,
// the very cells its record covers (GuiCanvasSink::blended_rect), so each
// rect holds its side whole. A side's two rects are declared as one where
// they overlap or abut (both stand on the same rows, so their bound is
// their union: a run that grew, a side that moved under a line's width)
// and apart otherwise (the right side after a hop snap). A geometry with no
// band gives none; an empty side (the left side off the area's edge, the
// sink's own refusal) gives none.
void GuiPaintHandler::phase_reset_ring_damage(
    const GuiPhaseResetRingSides& before, const GuiPhaseResetRingSides& after,
    std::vector<GuiRect>& out) {
    const auto cells = [](const GuiPhaseResetRingSides& g, std::size_t k) {
        const GuiPhaseResetRingSides::Edges& e = g.side[k];
        if (!g.valid || e.x1 <= e.x0 || e.y1 <= e.y0)
            return GuiRect{0, 0, 0, 0};
        const int x0 = static_cast<int>(std::floor(e.x0));
        const int y0 = static_cast<int>(std::floor(e.y0));
        return GuiRect{x0, y0, static_cast<int>(std::ceil(e.x1)) - x0,
                       static_cast<int>(std::ceil(e.y1)) - y0};
    };
    for (std::size_t k = 0; k < before.side.size(); ++k) {
        const GuiRect a = cells(before, k);
        const GuiRect b = cells(after, k);
        const bool has_a = a.w > 0 && a.h > 0;
        const bool has_b = b.w > 0 && b.h > 0;
        if (has_a && has_b &&
            std::max(a.x, b.x) <= std::min(a.x + a.w, b.x + b.w) &&
            std::max(a.y, b.y) <= std::min(a.y + a.h, b.y + b.h)) {
            out.push_back(union_rect(a, b));
            continue;
        }
        if (has_a) out.push_back(a);
        if (has_b) out.push_back(b);
    }
}

// -- GuiPaintHandler::paint_trim -----------------------------------------

// The LIVE trim pass: every trim pixel — the lane's ground, the well's
// frame's share of it, the trough and the pill (render_trim_flags) — paints
// here per frame, entirely inside its lane,
// which no later pass paints on; its slot is in the paint-order block in
// on_redraw (the one authoritative sequence).
//
// BASIS: the FREE item-geometry owners — item_viewport_basis(app, audio)
// and displayed_or_live_target_map(app, audio) — feeding the shared geometry
// owners displayed_trim_ms / trim_bound_column / trim_bridge_gap /
// trim_endcap_rect inside the renderer — the chain's ONE run: the trim hits
// (hit_test_trim_endcap / point_in_trim_bridge_span, both reached through
// route_trim_bar_press) read what this pass PUBLISHES
// (AppState::trim_bar_hit, below) rather than deriving it a second time, so
// paint == hit by publication (architect 2026-09-24) — IN EVERY STATE, the
// `h` history view's included (architect 2026-08-18: "trim should not
// change going into history").
// Deliberately NOT the member
// GuiPaintHandler::plate_viewport_basis(): that is the PLATE-fingerprint
// basis for plate-registered overlays, a different owner with a different
// lifecycle though one {span, width} pair at every rebuild (the split is
// stated at item_viewport_basis, app_state.h) — trim rides the ITEM basis the
// flag pixels ride, the pair they were laid out on and promoted with, which
// is the basis its published hit rects therefore carry. The
// renderer's column math therefore divides the
// basis span by basis.area_w (the width the committed items were mapped
// against), which is why the waveform rect handed to them carries that width.
//
// COLD STATES (nothing promoted yet — first paint after a load or
// load-in-place, the view
// toggle): the free accessors fall back to the LIVE viewport/map, so trim
// paints on the pre-first-publish frame too.
//
// COORDINATES: both renderers take SCREEN-space rects (the top strip's and
// the waveform's, each at its real screen x/y).
void GuiPaintHandler::paint_trim(cairo_t* cr, const GuiRect& area,
                                 const GuiRect& top_strip, bool content) {
    // No trim gate: the window is ALWAYS set (2026-07-30), so the bar always
    // paints on a frame with a piece — at the full window the pill spans the
    // whole lane between the song's edges. Its caps are a state's, not the
    // bar's: at rest the bare pill, the caps only while a part is hovered or
    // held or a TRIM sweep moves an end (trim_bar_tones' table, render.h).
    //
    // THE LANE'S GROUND ON EVERY FRAME CLASS (architect 2026-11-21:
    // "on loading a project, the trim/ruler/marker lane don't use their own
    // bg but a different color. all of them should be empty but have their
    // actual bg color"): on_redraw calls this pass on a frame with no audio
    // too (no source, or a load running: its `plate_branch` false), with
    // `content` false — the GROUND STEP below alone, then the cold publish
    // of the early returns: no pill, no caps, nothing to grab. The ground is
    // this one step on both frame classes, so the frame at the load's end
    // changes only the content.
    //
    // THIS PASS PUBLISHES THE TRIM BAR'S HIT GEOMETRY (AppState::trim_bar_hit,
    // architect 2026-09-24 — strictly as-painted): hit_test_trim_endcap and
    // point_in_trim_bridge_span read what was drawn here rather than re-running
    // this owner chain on the live trim, so after any trim write a press
    // before the repaint grabs the caps still on screen. It republishes ONLY
    // WHEN THE DAMAGE CLIP COVERS THE WHOLE LANE, publish_button_face's gate
    // and for its reason: on_redraw runs once per damage rect and this pass
    // runs whole under each, so a narrow rect (the playhead's) would otherwise
    // stamp the stash with bounds whose pixels it never redrew. Every trim
    // write damages at least this lane whole — the sweep's and the bar
    // drags' per-motion writes the lane itself (top_trim_row_area;
    // architect 2026-11-16, the beats), commit_trim_mutation, the maximizer
    // and the tab, load and load-in-place roads the viewport's lanes, the
    // top icon row's foot through the waveform's bottom at the window's width —
    // so the frame that
    // shows a moved bound is always a publishing one. The early returns below
    // publish COLD when they may publish at all: a lane with no bar has
    // nothing to grab — the no-audio frame's `content` false among them.
    const GuiRect trim_row = top_trim_row_area(app);
    // The ITEM basis (free owner; the member plate_viewport_basis is the other
    // epoch — see the header comment above), read ahead of the ground and
    // the gate below because the trough and the covering test measure the
    // lane at its painted width. ONLY ON A FRAME WITH A PIECE: with no audio
    // there is no working column to derive a viewport from
    // (samples_per_pixel_at asserts one), and the lane's width is then the
    // live waveform area's — the basis's own answer while nothing is
    // displayed (item_viewport_basis's cold arm), which every frame with no
    // audio is (a fresh project set's, main.cpp's open hold).
    const ItemViewportBasis basis =
        content ? item_viewport_basis(app, audio) : ItemViewportBasis{};
    const int lane_w = content ? basis.area_w : area.w;
    // THE GROUND STEP: THE TRIM LANE'S OWN GROUND (the palette's `face`, the
    // body tone `body_face`), across the panel's whole width; THE
    // TROUGH on the waveform area's columns at the lane's painted width
    // (trim_trough_rect, render.h: the line under the top icon row above
    // it, a FLAT `trim_bar_face`; architect 2026-11-17); and over them THE
    // WELL'S LINES' share of the lane — its top
    // line on the lane's first row, its line under the trough on the last
    // (paint_well_frame_rows; architect 2026-11-17; edge to edge,
    // 2026-11-19). The pill and its caps are render_trim_flags'.
    // The ground paints before the early returns below, so it stands
    // whatever the bar does, on every frame class.
    if (trim_row.w > 0 && trim_row.h > 0) {
        paint_cell_rect(cr, trim_row, palette().face);
        paint_cell_rect(cr, trim_trough_rect(trim_row, area.x, lane_w),
                        palette().trim_bar_face);
        paint_well_frame_rows(cr, app, trim_row.y, trim_row.y + trim_row.h);
    }
    TrimBarHit* const out_hit =
        clip_covers_drawable(cr, app,
                             GuiRect{area.x, trim_row.y,
                                     std::max(lane_w, 0), trim_row.h})
            ? &app.trim_bar_hit : nullptr;
    if (!content || area.w <= 0 || area.h <= 0 || top_strip.w <= 0 ||
        top_strip.h <= 0 || basis.area_w <= 0 || basis.spp <= 0.0) {
        if (out_hit) *out_hit = TrimBarHit{};
        return;
    }

    // The item pixels' map: empty (identity) in source view, the committed
    // displayed map (live fallback cold) in target view.
    const std::vector<WarpFrameMapSegment>& dmap =
        displayed_or_live_target_map(app, audio);
    const std::vector<WarpFrameMapSegment>* map_arg =
        dmap.empty() ? nullptr : &dmap;

    // THE SOURCE-FRAME PAIR THE BAR DISPLAYS: THE AUTHORED TRIM WINDOW, IN
    // EVERY STATE (architect 2026-08-18 — "trim should not change going into
    // history — it no longer should range from first to last diff, but stay
    // whatever it was in non-history views"): the window the user was in is
    // the window the `h` view shows, and the bar's double tap frames that
    // window in there exactly as it does outside. (Trim never MUTATES in the
    // view: the mode consumes every press that could.)
    const int64_t bar_begin_frame = app.trim.begin_frame;
    const int64_t bar_end_frame   = app.trim.end_frame;

    // Per-bound displayed-domain positions through the shared mapping owner
    // (displayed_trim_ms returns an integral-valued double; the int64 round
    // trip through TrimRange is exact, so trim_bound_column sees the value the
    // mapping produced). Both bounds are always meaningful.
    TrimRange trim{
        static_cast<int64_t>(displayed_trim_ms(bar_begin_frame, map_arg)),
        static_cast<int64_t>(displayed_trim_ms(bar_end_frame, map_arg))};

    // Waveform rect for the renderers: real screen origin/height, width =
    // basis.area_w (the committed item width — the column-mapping denominator
    // and the [0, wave_w) painter clip, keeping paint == hit through the
    // accepted resize window; equal to waveform_area(app).w at rest).
    const GuiRect wave_rect{area.x, area.y, basis.area_w, area.h};

    // ONE HALF ONLY: the strip's bar + endcaps (with the effective-width clip
    // that
    // slides them off the lane's edges inside render_trim_flags).
    //
    // The trim lane's rows are THREADED IN as top_trim_row_area(app)
    // rather than re-derived inside the painter, and the painter publishes the
    // rows it painted in as the stash's `lane` — the y-gate both trim hits
    // read — so the painted rows and the clickable rows are one value.
    // NO WAVEFORM STEMS (architect 2026-08-01): the trim bar is the trim
    // window's WHOLE RESTING display — the sweep's transient canvas
    // highlight the one exception (paint_sweep_highlight, 2026-11-12).
    // THE BAR'S STATE (architect 2026-11-19 / 2026-11-20): the part under
    // the hovering pen, the part the bar's own press holds and the end a
    // TRIM sweep that wrote is moving (architect 2026-11-20), read
    // off their records (trim_bar_look,
    // app_state.h, every edge's damage there); the tones and the caps are
    // the one table's (trim_bar_tones, render.h). THE LOOK IS ASKED AFTER
    // THIS PASS PUBLISHES THE STASH (render_trim_flags' `look`): a pen
    // lift's pending answer is a question about the picture this pass
    // paints, so the publishing pass — and only it — resolves it on the
    // zones just published, before the pill and the caps are stamped
    // (resolve_trim_bar_lift; AppState::TrimBarHover's `lift_pending`).
    // NO PLAYHEAD IN THE BAR (architect 2026-10-09, "no dots on the
    // trim bar"; render.h's THE CANVAS COLUMN: THE TRIM BAR, THE RULER, THE
    // PLAYHEAD).
    render_trim_flags(cr, top_strip, trim_row, wave_rect,
                      basis.vp_start_frame, basis.vp_end_frame,
                      basis.lattice_origin, trim,
                      [&]() {
                          if (out_hit) resolve_trim_bar_lift(app);
                          return trim_bar_look(app);
                      },
                      out_hit);
}

// -- GuiPaintHandler::paint_marker_stems ---------------------------------

// THE SELECTION STEM (architect 2026-11-05, of the coincidence stem it
// stands in place of: "dropped, along with the rest of cool edit stuff
// except a few details like the triangle playhead"; the full contract at
// the declaration): on EVERY published entry — every
// selected cue, enabled or disabled (2026-11-11), whose line reaches the
// waveform's columns (MarkerStem, render.h) — a
// SOLID ONE-U line in the `cue_outline` from the chip's apex row down the
// canvas's whole height (the head segment, below), the stereo divider's
// row crossed (architect 2026-11-02: "the divider is just another grid
// line now"), AT ITS EXACT PLACE (architect 2026-11-14: the entry's
// x, drawn wherever any of the line is inside the area and cut at its
// edges, waveform_line_span), the playhead on it or not.
//
// It reads the marker painter's stash (app.marker_stems) instead of walking a
// store: the stem stands UNDER ITS CUE'S APEX, on the cue's exact place,
// and that place and its column were
// already resolved by the pass that painted the cue, on the displayed basis
// those pixels were laid out against. So the DragOverlay substitution, the
// source->target map walk, the per-marker cull and the resolver all happen
// exactly once, in the painter, and a stem can never part from
// its own chip (MarkerStem, render.h).
//
// Z-ORDER (architect 2026-11-04): THE STEM STANDS IN THE PLAYHEAD'S LINE'S
// PLACE, which precedes this pass: both are one U on one place, so while
// the playhead rests on a
// selected marker the dark stem is what shows and the ruler's head marks
// the playhead — the line under it is not drawn at all (THE COINCIDENT
// LINES, paint_playheads). The scanner follows. The full sequence is the
// paint-order block in on_redraw (build_canvas_list).
// THE ONE-STATE RULE (architect 2026-11-04, after the drag's stutter on his
// glass; the selection's half 2026-11-05, after his blink, "saw the blink
// twice in about a dozen or two selects"): THE STEM AND THE LINE ALWAYS
// AGREE WITHIN ONE PAINTED FRAME where they stand together — a selected
// marker the playhead rides, a select that lands the playhead on its
// marker, a drag or a position nudge moving both. The stem is laid out at
// the marker position THE FRAME PAINTS THE CHIP AT, on the members THE
// FRAME PAINTS SELECTED — the stash is the flag cache's, staged by the
// rebuild that drew the blitted surface and promoted with it at the frame's
// top (on_redraw), so stem and chip are one state by construction — and
// the line's position is the live cursor's. So EVERY WRITE THAT CHANGES
// WHAT THE STEM SHOWS REBUILDS THE FLAG CACHE IN THE SAME EVENT, before any
// frame can paint (Viewport::refresh_flag_cache, fingerprint-guarded, no
// plate render): every Selection mutator's publish
// (Selection::publish_selection_change, selection.cpp — the chip tap's
// select runs it before its land), the `h` view's focus and selection
// writes beside their landings (focus_history_diff_flag,
// select_history_diff_flags_modified, cycle_history_diff_flag_focus and the
// view's clears that move the playhead), the drag's per-motion ride
// (marker_drag.cpp's apply), its release (commit_drag), the position
// nudge's tail (position_nudge.cpp), and every write that kicks the
// synchronous plate rebuild, whose tail rebuilds the flags
// (kick_waveform_sync). A cursor move alone changes no stem. Nothing is
// debounced or deferred; the tick's rebuild stays as the belt.
// DAMAGE: no site of its own. The stash changes only with the flag cache's
// rebuild — the selection is a field of its fingerprint
// (FlagCache::fp_selection_hash, the `h` view's focus and selection beside
// it), and the selection's writers run the rebuild in their own event (the
// rule above) — and THAT REBUILD'S TAIL DAMAGES THE STEMS IT CHANGED
// (architect 2026-11-16, the beats; maybe_rebuild_flag_cache,
// waveform_cache.cpp): for every exact place a stem left or arrived on, the
// stem's own rect (marker_stem_damage_rect below — every cell its line
// touches, the canvas's rows with the lane's last row and the frame's line
// above them, in one rect), and the window's rows from the viewport's lanes
// through the waveform area's foot wherever the rebuild's miss is more than
// the marker-driven content (its tail's list). THE COINCIDENT LINES RIDE
// THE SAME RECT: a line that yields to a stem on its own exact place — the
// playhead's, the lead-in ring's left side — spans the stem's own columns
// on rows the stem's rect holds, so the stem's arrival or leaving repaints
// the line it hides or uncovers. The GL canvas's list is rebuilt whole at
// every frame that meets the canvas paint area.
//
// THE STEM RISES TO THE CHIP'S APEX (architect 2026-11-04, "3 yes"): its
// rect runs FROM THE MARKER LANE'S LAST ROW — the chip's apex
// row — THROUGH THE ONE-U LINE under the lane (the lane's foot line, one of
// the well's lines) TO THE CANVAS'S LAST ROW (200 %: rows 233 .. 1307; on
// the line's real span of columns: at a whole place the column left of the
// marker's and the marker's own), so no gap stands between the apex and
// the stem (his "small gap": the rows under the lane, 234 .. 235, which a
// canvas-only stem would leave). TWO PAINTERS, ONE DECISION:
// the canvas's rows are the GPU's (this pass, through the sink, whose list
// is scissored to the canvas paint area), the lane's last row and the
// frame's line the chrome's (paint_marker_stem_heads, on the backbuffer after
// the flag blit), and BOTH take THE SAME REAL SPAN OF COLUMNS from
// standing_stem_spans, off the one stash — each pixel at its exact
// coverage by that span, the sink's blended rect on the canvas and the
// coverage stamp in the chrome — so the two halves of one stem can never
// disagree. The playhead's own line stays on the canvas's rows alone.
//
// ONE SPAN PER DISTINCT EXACT x (architect 2026-11-14 — THE
// COINCIDENT LINES' third case, paint_playheads' paragraph the rule): two
// selected markers may stand on one frame — a drag may land a marker
// field-identical at another's position (marker_drag.cpp's commit), the
// coincident, struck pair, and an ADD SEL sweep or a select of both
// publishes two entries whose x are the same double — and two lines blended
// on one fractional place would darken its fringe (1 − (1 − a)² where one
// line gives a). So of the gated entries on one exact x ONLY THE LAST
// stands, the list's later line as the rule words it, here and so in both
// halves of the stem; the stash and every publication keep every entry.
// NOTHING LEANS ON THE STASH'S ORDER: equal x are found by sorting the
// gated places (the cues arrive ordered by column, and nothing promises
// that equal places are neighbors there — a drag's overlay and the `h`
// view's items order them by their own rules), and the spans come out in
// the stash's order, the survivors', so two stems on different places that
// overlap blend in the order they always did.
//
// THROUGH THE CANVAS SINK (2026-10-13, canvas_sink.h): one blended
// rect a standing stem.
std::vector<WaveformLineSpan> GuiPaintHandler::standing_stem_spans(
    const GuiRect& area) const {
    std::vector<WaveformLineSpan> spans;
    if (area.w <= 0) return spans;
    const std::vector<MarkerStem>& stems = app.marker_stems;
    // THE GATE IS THE LINE'S OWN SPAN, exactly as render_playhead's line's
    // (waveform_line_span: any of the real interval inside the area;
    // architect 2026-11-15, the no-grid arc). The producers already publish
    // only entries whose line reaches the columns (stem_meets_waveform,
    // render.cpp); the gate restates that against the area the painters
    // are handed, so no entry can leak its line into the chrome beside
    // the waveform. THE GATED ENTRIES as (exact x, stash index), sorted, so
    // each run of one x ends on its last entry — the one that stands.
    std::vector<std::pair<double, std::size_t>> places;
    places.reserve(stems.size());
    for (std::size_t i = 0; i < stems.size(); ++i)
        if (!waveform_line_span(area.x, area.w, stems[i].x).empty())
            places.emplace_back(stems[i].x, i);
    std::sort(places.begin(), places.end());
    std::vector<std::size_t> standing;
    standing.reserve(places.size());
    for (std::size_t k = 0; k < places.size(); ++k)
        if (k + 1 == places.size() || places[k + 1].first != places[k].first)
            standing.push_back(places[k].second);
    std::sort(standing.begin(), standing.end());
    spans.reserve(standing.size());
    for (const std::size_t i : standing)
        spans.push_back(waveform_line_span(area.x, area.w, stems[i].x));
    return spans;
}

// The test's gate is standing_stem_spans' own: an entry whose line reaches
// the area paints it, and only a painted stem takes another line's place.
bool GuiPaintHandler::stem_stands_at(const GuiRect& area, double x) const {
    for (const MarkerStem& stem : app.marker_stems)
        if (stem.x == x &&
            !waveform_line_span(area.x, area.w, stem.x).empty())
            return true;
    return false;
}

void GuiPaintHandler::paint_marker_stems(GuiCanvasSink& sink,
                                         const GuiRect& area) {
    if (area.w <= 0 || area.h <= 0) return;
    const GuiColor ink = palette().cue_outline;
    for (const WaveformLineSpan& span : standing_stem_spans(area))
        sink.blended_rect(span.x0, static_cast<double>(area.y), span.x1,
                          static_cast<double>(area.y + area.h), ink, 100);
}

// THE STEM'S HEAD SEGMENT, the chrome's half of the selection stem
// (paint_marker_stems' head, the rule): the marker lane's last row and the
// frame's line under the lane, on the standing stems' real spans of
// columns, in the `cue_outline` — painted after the flag blit, so it stands
// over the chip's apex, which is on its center (the triangle's tip, the
// chip's fill the stem covers there) and over the frame's line,
// and under every later
// surface (the score viewer's box).
// THROUGH THE COVERAGE STAMP (architect 2026-11-14;
// CoverageStampPass, cool_edit_paint.h): each stem one rect with real
// column edges — the very span its canvas half hands the sink — on these
// whole rows, each pixel the outline's word blended over what the lane and
// the frame's line hold there by the pixel's exact coverage; a span on whole
// columns writes the word itself on its cells.
void GuiPaintHandler::paint_marker_stem_heads(cairo_t* cr) {
    if (app.marker_stems.empty()) return;
    const GuiRect area = waveform_area(app);
    const GuiRect lane = top_marker_row_area(app);
    if (lane.h <= 0) return;
    const double y0 = static_cast<double>(lane.y + lane.h - 1);
    const double y1 = static_cast<double>(area.y);
    if (y1 <= y0) return;
    const std::vector<WaveformLineSpan> spans = standing_stem_spans(area);
    if (spans.empty()) return;
    const GuiColor ink = palette().cue_outline;
    CoverageStampPass stamp;
    stamp.begin(cr);
    for (const WaveformLineSpan& span : spans)
        stamp.rect(span.x0, y0, span.x1, y1, ink);
    stamp.end();
}

// ONE STEM'S DAMAGE RECT (architect 2026-11-16, the beats): every cell a
// stem standing at the exact place `x` (MarkerStem::x, device px from
// `area`'s left edge) touches, BOTH HALVES IN ONE RECT, so the rect holds
// the line whole — the columns its real span touches, the span's floor
// through its ceiling (waveform_line_span, the very span
// standing_stem_spans hands both painters: the sink's blended rect and the
// coverage stamp each cover exactly those cells), over the rows from the
// marker lane's last row (paint_marker_stem_heads' first) through the
// canvas's last (paint_marker_stems'). Empty (w 0) where the span is — the
// painters' own gate — or where there are no rows.
GuiRect GuiPaintHandler::marker_stem_damage_rect(const GuiRect& area,
                                                 double x) const {
    const WaveformLineSpan span = waveform_line_span(area.x, area.w, x);
    const GuiRect lane = top_marker_row_area(app);
    const int y0 = lane.h > 0 ? std::min(lane.y + lane.h - 1, area.y)
                              : area.y;
    const int y1 = area.y + std::max(area.h, 0);
    if (span.empty() || y1 <= y0) return GuiRect{area.x, area.y, 0, 0};
    const int x0 = static_cast<int>(std::floor(span.x0));
    return GuiRect{x0, y0, static_cast<int>(std::ceil(span.x1)) - x0,
                   y1 - y0};
}

// -- GuiPaintHandler::paint_strip_drag_anchor ----------------------------

// Paints the anchor stem (the Ableton pivot affordance) at the zoom anchor's
// current column, full waveform height — a live zoom gesture's, or the S
// Pen's retained one between strokes — WHITE, in the scanner's role: the
// stems that belong to the controls are white and the playhead wears its
// own two roles (architect 2026-10-09; render_strip_anchor_stem). ONE
// PRODUCER, THE TOUCH ZOOM (touch_nav_zoom.seated — the contract is at
// TouchNavZoomState, app_state.h; architect 2026-08-14, from the rig, asking
// to SEE the glass gesture: "add a zoom stem to the zoom on the touchpad just
// so I can see exactly what's going on, because at the edges there are some
// strangeness, it seems like") — the record it reads is one seat shared by
// the TWO-FINGER PINCH and the ONE-FINGER CTRL ZOOM (2026-09-25,
// `TouchNavZoomState::one_finger`); AND THE SEAT'S THIRD POSTURE, THE PEN'S
// RETAINED ANCHOR (`TouchNavZoomState::retained`, architect 2026-09-27): a
// one-finger seat the pen lifted from with its side button held outlives the
// gesture, so the stem stays painted between strokes, at the anchor's live
// column, until the platform's release hook or a view-state clear takes the
// seat.
// The gate is the gesture record and nothing else, so THE SEAT ITSELF SHOWS
// THE PIVOT — the headless zoom stem — and it vanishes at the seat's clear,
// which a retained pen anchor defers past the pen's lift. The stem is the
// ZOOM PIVOT and nothing more.
// THE SEAT OWES ITS DAMAGE AT BOTH ENDS, and NEITHER END IS FREE — a seating frame is not an applied frame at all
// in the general case (the seat is taken above the gesture's exact-no-op
// return, so two fingers landing and sliding together seat and apply nothing;
// the ordering rule is at apply_touch_nav_update's seat), and even a seating
// frame that DOES apply can be dropped at the walls by
// apply_strip_drag_zoom's mid-gesture true-no-op return, which discards any
// frame whose post-clamp level and viewport both stand (a pinch that begins
// saturated is exactly that frame). So the SEAT damages at its own
// site, and the CLEAR damages through
// clear_touch_zoom_seat, because a clear can land on a frame that applies
// nothing at all (a survivor's pan refused under a modal state — the
// per-frame refusal asks state alone, the gesture's surface decided once at
// its down, architect 2026-10-16, apply_touch_nav_update).
// THE ANCHOR IS A SONG POSITION (2026-08-14, the clamped-zoom reversibility
// ruling, contract at TouchNavZoomState): the input side HOLDS the
// column (2026-10-31) and this painter PROJECTS the persisted anchor_sample,
// which sits within half a column of it, against the DISPLAYED viewport
// (wf_cache.fp_*), the same basis
// paint_playheads uses, so the stem stays locked to the
// published plate while the worker rebuilds, and the anchor lives in the active
// display domain (viewport_start + col*spp) so no warp map is walked.
// Re-projecting is what makes the stem SLIDE WITH ITS CONTENT when a clamped
// zoom keeps moving the song under it — the ruling made watchable on glass
// and the reason the architect asked for the stem there.
// strip_anchor_stem_x clamps the exact place to the visible edges' columns —
// an edge-pinned anchor draws the clamp itself.
// DAMAGE: the stem's line at its exact place touches one column more each
// side than its column's two, and every change of it is damaged whole — the
// seat and the clear each damage the waveform area (above), and every
// applied gesture frame rebuilds the plate, whose publication damages the
// canvas.
void GuiPaintHandler::paint_strip_drag_anchor(GuiCanvasSink& sink,
                                              const GuiRect& area) {
    if (!app.touch_nav_zoom.seated) return;
    if (area.w <= 0 || area.h <= 0) return;

    const PlateViewportBasis basis = plate_viewport_basis();
    if (basis.spp <= 0.0) return;

    const double anchor_sample = app.touch_nav_zoom.anchor_sample;

    // The stem's one place derivation (strip_anchor_stem_x over
    // displayed_x_at, warp_frame_map_view.h; architect 2026-11-14),
    // on the PLATE basis.
    const double x = strip_anchor_stem_x(anchor_sample, basis.vp_start,
                                         basis.spp, basis.lattice_origin,
                                         area.w);
    render_strip_anchor_stem(sink, area, x);
}

// -- GuiPaintHandler::paint_sweep_highlight ------------------------------

// THE SWEEP HIGHLIGHT'S PERCENT (the painter's paragraph below): Arc's own
// row-hover white, 3 %.
inline constexpr int kSweepHighlightPct = 3;

// THE SWEEP HIGHLIGHT (architect 2026-11-12: "the add selection
// relies on the marker stems, which are dark in color, and they don't show
// exactly the bound that's being swept ... it could just be an alpha
// overlay with a config key for tuning. And it would just be a blend
// towards white, the same way that we do the playhead stem"; "highlight
// should also [go] over stem from marker/playhead (ie everything in
// waveform area)"). ONE LOOK FOR BOTH SWEEPS, TRIM's and ADD SEL's, SHOWN
// ONLY WHILE THE SWEEP'S POINTER IS DOWN: one tint record (GuiCanvasSink::
// blended_rect) over the columns sweep_highlight_columns answers
// (app_state.h — the real span, the formers and the empty states; its
// damage sites read the same owner's cells, sweep_highlight_rect and
// sweep_highlight_change),
// blending it toward WHITE at kSweepHighlightPct below.
// THE PERCENT IS ARC'S OWN ROW-HOVER WHITE, 3 (architect 2026-11-22:
// "just use their numbers, just like we do for hover"): Arc-Dark's
// `row.activatable:hover { background-color: rgba(255, 255, 255, 0.03); }`,
// 404552 -> 464B57 over the lists' view). THE BLEND IS THE TINT'S (gl_canvas.cpp's head):
// G · (1 − a) + 255 · a per channel in float, a = float(3) / 100 on a
// whole cell, rounded once to the byte. ON THE ROW'S BYTES, the bytes the
// window receives, the swept tones are:
//   the canvas `waveform_canvas` 404552 -> 464B57 (69.73, 74.58, 87.19);
//   the plate's ink `waveform_ink` 262A33 -> 2D3039 (44.51, 48.39, 57.12);
//   the MAGNIFY core `waveform_core` 444A58 -> 4A4F5D (73.61, 79.43,
//     93.01);
//   the quarter lines `grid` 393D49 -> 3F434E (62.94, 66.82, 78.46);
//   the zero lines `center` 262A33 -> 2D3039, the ink's;
//   the stereo divider `well_border` 2B2E39 -> 31343F (49.36, 52.27,
//     62.94);
//   the selection stems and the lead-in ring `cue_outline` 21252B ->
//     282C31 (39.66, 43.54, 49.36);
//   the playhead's line `playhead_line` A5ABB5 -> A8AEB7 (167.70, 173.52,
//     183.22).
// THE HOVER LINE NEVER STANDS UNDER A SWEEP: the sweep's pointer is down,
// and the line's gate wants no press held (pen_hovers_unlatched). A TRIM
// SWEEP STOPS PLAY at its first accepted write (write_trim_from_sweep), the
// write that raises the highlight, so no scanner stands under it. AN ADD SEL
// SWEEP plays on to the lift, so THE SCANNER `scanner` FFFFFF may stand
// under it, FFFFFF -> FFFFFF (white toward white is white).
// WHITE IS SPELLED HERE, no palette role and no theme tone: "a blend
// towards white", the scanner's canonical white the precedent (render.h's
// scanner paragraph).
// THE LIST'S LAST RECORD (build_canvas_list): it blends over everything the
// canvas list draws in the waveform area — the ground, the grid, the
// plate's ink and magnify core, the center lines, the stereo divider, the
// hover line, the lead-in ring, the playhead's line, the selection stems,
// the scanner and the zoom anchor's stem — so every line under it is
// lightened with the
// canvas (the one exception to the lines' own color, canvas_sink.h's head),
// and nothing in the list paints over it. A record that changes under it
// owes the damage it always did (canvas_sink.h's damage contract); every
// frame draws the whole list, this tint included (present_frame's THE
// WHOLE DRAW).
void GuiPaintHandler::paint_sweep_highlight(GuiCanvasSink& sink,
                                            const GuiRect& area) {
    if (area.w <= 0 || area.h <= 0) return;
    // THE SPAN'S REAL EDGES (architect 2026-11-14;
    // sweep_highlight_columns): TRIM's the trim bar's own span edge for
    // edge, ADD SEL's from the down's real place to the pen's (architect
    // 2026-11-15, the no-grid arc) — one blended rect over the canvas's
    // rows, each cell an edge crosses lightened by its coverage's share of
    // the percent.
    const SweepHighlightColumns span = sweep_highlight_columns(app, audio);
    sink.blended_rect(span.x0, static_cast<double>(area.y), span.x1,
                      static_cast<double>(area.y + area.h), hex(0xFFFFFF),
                      kSweepHighlightPct);
}

// -- GuiPaintHandler::paint_hover_line -----------------------------------

// THE WAVEFORM'S HOVER LINE (architect 2026-11-21; the rule — what
// it is, its tone, its order, its place and its damage — at render.h's
// render_hover_line, the state at AppState::HoverLine). Its place is
// hover_line_x's, DERIVED HERE AT THE PAINT from the stored gate answer, the
// pointer's place and the picture this list draws, and RECORDED AS PAINTED
// (`painted_x`, drawn or yielded alike) — the cells every later damage of
// the line erases — AND AS DECLARED (`declared_x`, the same value: the list
// takes the projection's ownership, so the setter's next compare is against
// the place on the glass, not one the picture moved from since its last
// declaration; AppState::HoverLine). THE LIST'S FIRST LINE, under the lead-in ring, the
// playhead's line, the selection stems, the scanner, the zoom anchor's stem
// and the sweep highlight (build_canvas_list), and NOT DRAWN where a later
// line of the same width stands on the same exact x over the canvas's whole
// height (THE COINCIDENT LINES, paint_playheads' paragraph the rule): the
// playhead's line (or the selection stem it yields to there), a standing
// selection stem, the running scanner. The lead-in ring's left side is no
// such line — it leaves the canvas's first and last rows to its runs — so
// the hover line under it is drawn, as lines at different rows fall.
void GuiPaintHandler::paint_hover_line(GuiCanvasSink& sink,
                                       const GuiRect& area) {
    const std::optional<double> x = hover_line_x();
    app.hover_line.painted_x  = x;
    app.hover_line.declared_x = x;
    if (!x) return;
    const PlateViewportBasis basis = plate_viewport_basis();
    if (*x == playhead_exact_x(app, wf_cache.fp_vp_start, basis.spp,
                               basis.lattice_origin))
        return;
    if (stem_stands_at(area, *x)) return;
    if (app.playhead_scanner_active &&
        *x == scanner_exact_x(app, wf_cache.fp_vp_start, basis.spp,
                              basis.lattice_origin))
        return;
    render_hover_line(sink, area, *x, palette().hover_line);
}

// -- GuiPaintHandler::paint_playheads ------------------------------------

void GuiPaintHandler::paint_playheads(GuiCanvasSink& sink,
                                      const GuiRect& area) {
    // THE LINE'S COLOR IS THE PALETTE'S `playhead_line`, ONE STATIC TONE
    // (architect 2026-11-04; the rule at render_playhead's paragraph):
    // no clock, no stored color, nothing damaged at rest. The head in the
    // ruler wears its own `playhead_head`.
    // Use the displayed viewport AND its samples-per-pixel
    // (wf_cache.fp_vp_start, derived spp) so the cursor stays in
    // lockstep with the cached waveform / stem / flag layers during
    // the 1-2 paint frames while the worker rebuilds against a
    // viewport change. See declaration comment in app_state.h.
    const PlateViewportBasis basis = plate_viewport_basis();
    const int px_x = playhead_pixel_x(app, wf_cache.fp_vp_start, basis.spp,
                                      basis.lattice_origin);
    // THE LINE'S EXACT PLACE (architect 2026-11-14), the column's
    // own value on the same basis: where the line is painted and what its
    // span is gated on, the column above its cull's and its damage's.
    const double x = playhead_exact_x(app, wf_cache.fp_vp_start, basis.spp,
                                      basis.lattice_origin);
    // THIS PASS IS THE CURSOR'S CANVAS LINE, nothing else: its HEAD is the
    // triangle in the ruler (paint_ruler_row); across the trim bar
    // (architect 2026-10-09) and the marker lane the playhead draws
    // nothing.
    //
    // THE CURSOR PLAYHEAD ALWAYS PAINTS (architect 2026-07-30): ONE playhead
    // form at the resting cursor column whatever the selection is doing — a
    // SOLID ONE-U LINE in the palette's `playhead_line` (A5ABB5, its line of
    // kArcDarkTones; render.h's playhead paragraph), opaque
    // on every pixel it covers whole. It paints
    // BEFORE paint_marker_stems, whose selection stem stands over it
    // (architect 2026-11-04; the stem the selection's, 2026-11-05),
    // and before the scanner.
    //
    // THE COINCIDENT LINES (architect 2026-11-14, "Agree to all
    // decisions." — the one rule about lines that overlap): A LINE IS NOT
    // DRAWN WHERE A LATER LINE OF
    // THE LIST, OF THE SAME WIDTH, STANDS ON THE SAME EXACT x (the doubles
    // equal) over rows that hold its own. FOUR CASES EXIST: THE WAVEFORM'S
    // HOVER LINE, the list's first line (paint_hover_line; architect
    // 2026-11-21), under the playhead's line — the common case, the
    // pen back over the place it just tapped, the tap's landing and the
    // cursor one frame through one expression on one basis and so one
    // double — or a selection stem standing there (stem_stands_at; either
    // way a later line stands on the playhead's place) or the running
    // scanner (scanner_exact_x on the same basis); THIS line, the
    // playhead's, under a selection stem — the common state, every select landing the
    // playhead on its marker, the marker and the playhead parked on it one
    // whole displayed frame and so one double through displayed_x_at — the
    // lead-in ring's left side under its reset's stem
    // (paint_phase_reset_overlay_ring), and a selection stem under another
    // on the same frame, two selected markers coincident
    // (standing_stem_spans, which answers one span a distinct x). WHY: each line is blended over what
    // lies beneath by its coverage, so two lines on one fractional place
    // would leave the lower one's color in the upper's fringe (at half
    // coverage a quarter of it) — a light halo round the dark stem; at a
    // whole place the lower line is hidden whole, so nothing changes
    // there. Lines at different places blend in list order as they fall
    // (accepted). The test is stem_stands_at, on the stems the stem pass
    // will paint. THE TWO x ARE ONE EXPRESSION ON ONE BASIS AT REST: the
    // stem's is the flag pass's, laid out on the plate's published span
    // over its width (wf_cache.fp_* as the flag cache's rebuild read them),
    // this line's the plate basis's (the same fields), so the doubles
    // are equal whenever the flags stand on the standing plate. Between a
    // plate's publication and the flag cache's next rebuild (an async
    // publish window, a resize) the two part, the test answers no and the
    // line is drawn under its stem as any two lines fall.
    if (stem_stands_at(area, x)) return;

    // THE SCANNER IS ITS OWN PASS (architect 2026-08-01) — paint_scanner,
    // invoked after this one, solid over everything in the canvas while it
    // runs, this cursor included.
    render_playhead(sink, area, px_x, x, palette().playhead_line);
}

// -- GuiPaintHandler::paint_scanner --------------------------------------

// THE SCANNER PASSES OVER THE MARKER STEMS (architect 2026-08-01): under
// them every marker stem would overpaint the moving line's column, and at our
// marker density the scanner would blink out repeatedly as it crossed the
// song — so it is its own pass, invoked after the stems. The resting cursor
// paints above the stems too (2026-09-23; the ruling is at the paint-order
// block in on_redraw), just before this pass, still under the flags.
//
// SO THE SCANNER STANDS OVER EVERY LINE IN THE WAVEFORM AREA while it runs —
// over the stems, over the cursor where they overlap, over the waveform's
// hover line (render.h's render_hover_line), over the plate; only
// the zoom anchor's stem and a standing sweep highlight (which lightens it
// with everything else, paint_sweep_highlight, architect 2026-11-12) come
// after it. Everything it covers is a per-frame repaint anyway.
//
// THE SCANNER IS THE MOVING LINE, and it HAS ITS OWN ROLE, `scanner`
// (architect 2026-10-05), WHITE (architect
// 2026-10-07: "let's go back to a white scanner") — SOLID, ONE U wide
// (architect 2026-11-04, the unit, waveform_line_px's rule, render.h), AT
// THE PREDICTOR POSITION'S EXACT PLACE (architect 2026-11-14: the
// line moves by the real distance the position moved, so at a coarse zoom
// it glides a fraction of a px a frame where its rounded column ticked one
// px every several frames — the jitter he saw there, "I can see clearly";
// while it plays, every painted frame then differs and is presented, and
// no gate is added to avoid it), the canvas's rows alone (Cool Edit's
// playback cursor is a solid line, measured 2026-10-09), and NEVER BLINKING
// (the resting cursor's line is a static tone of its own, 2026-11-04).
//
// It stays WAVEFORM-ONLY: no head, no lane presence, nothing in the top strip
// (render_playhead is shared with the cursor and cannot reach a strip lane at
// all: it draws inside `area`'s canvas and nothing else).
// Same displayed-plate basis the cursor uses, so both ride the blitted pixels
// through a worker rebuild; the value fields it reads are meaningful only while
// active, which is exactly what the gate asks.
void GuiPaintHandler::paint_scanner(GuiCanvasSink& sink, const GuiRect& area) {
    if (!app.playhead_scanner_active) return;

    const PlateViewportBasis basis = plate_viewport_basis();
    const int scan_px =
        scanner_pixel_x(app, wf_cache.fp_vp_start, basis.spp,
                        basis.lattice_origin);
    // The predictor position's exact place (architect 2026-11-14):
    // the line moves by the real distance the position moved, the column
    // above its cull's alone; its damage is this line's own cells, the hull
    // of its span on these rows (scanner_invalidate_rect, main.cpp).
    const double scan_x =
        scanner_exact_x(app, wf_cache.fp_vp_start, basis.spp,
                        basis.lattice_origin);
    render_playhead(sink, area, scan_px, scan_x, palette().scanner);
}

namespace {
// `r` less `hole` as up to four rects — the rows above the hole, the rows
// below it, and beside it on its own rows the parts left and right — or `r`
// whole where the two do not meet (an empty hole included).
template <typename F>
void for_each_part_outside(const GuiRect& r, const GuiRect& hole, F&& f) {
    const int x0 = std::max(r.x, hole.x);
    const int y0 = std::max(r.y, hole.y);
    const int x1 = std::min(r.x + r.w, hole.x + hole.w);
    const int y1 = std::min(r.y + r.h, hole.y + hole.h);
    if (x1 <= x0 || y1 <= y0) {
        f(r);
        return;
    }
    if (y0 > r.y) f(GuiRect{r.x, r.y, r.w, y0 - r.y});
    if (r.y + r.h > y1) f(GuiRect{r.x, y1, r.w, r.y + r.h - y1});
    if (x0 > r.x) f(GuiRect{r.x, y0, x0 - r.x, y1 - y0});
    if (r.x + r.w > x1) f(GuiRect{x1, y0, r.x + r.w - x1, y1 - y0});
}

} // namespace

// -- GuiPaintHandler::on_redraw ------------------------------------------

void GuiPaintHandler::on_redraw(cairo_t* cr, int x, int y, int w, int h) {
    // THE FLAG STASH PROMOTES WITH THE FLAG SURFACE (architect 2026-09-24,
    // strictly as-painted; the contract is at AppState::flag_hit_rects). The
    // rebuild staged the pair when it drew the offscreen surface; this frame
    // is the one that blits that surface, so the pair the hit walk and the
    // stem painter read becomes the one the rebuild published HERE, at the top
    // of the frame, before the stems below paint from it. Once per stage —
    // the bit clears on the frame's first damage rect, so the frame's later
    // rects are no-ops. UNCONDITIONAL, deliberately unlike the basis promote
    // that follows: the surface blits whatever the freeze holds, so its stash
    // does too. A swap keeps both vectors' capacity; the staged side's stale
    // contents are cleared by the lane painter's own first act at the next
    // rebuild and read by nobody until then.
    if (app.flag_stash_staged) {
        std::swap(app.flag_hit_rects, app.staged_flag_hit_rects);
        std::swap(app.marker_stems, app.staged_marker_stems);
        app.flag_stash_staged = false;
    }

    // Event-synchronized hit geometry, PROMOTE phase (ruling at the selector):
    // done at the TOP of the frame, BEFORE any painting, so the flag cache this
    // frame blits (blit-only below) AND the overlays this
    // frame paints around it (the live trim pass, the flag editor overlay, the
    // marker stems, the
    // playhead) all land on the SAME map — the one the committed items were
    // built against. Promoting at the frame's END instead would let the
    // overlays paint against the OLD map on the very frame that first blits
    // the rebuilt cache, then advance the map silently with no further
    // damage, so those overlay pixels could stay misplaced (and a stationary
    // hover could keep naming a marker whose flag had moved away). Promote the
    // staged value the last item
    // rebuild left, once — staged_displayed_valid clears on the first damage rect
    // of the frame, so the remaining rects are no-ops; idle frames with no staged
    // value do nothing. A rebuild that stages a CHANGED pair always
    // invalidates its item region (every value of the pair is a field of
    // the flag cache's frame, whose miss declares the strip+waveform rect; a
    // content-only rebuild re-stages the standing pair, and promoting it
    // moves nothing — maybe_rebuild_flag_cache's tail, 2026-11-16), so the
    // committing frame's damage always includes the items — TRUE OF EVERY
    // PROMPT PROMOTE, and repaired rather than assumed for the DEFERRED one
    // below, whose committing frame is some later frame: the deferral records
    // the owed rect on deferred_basis_repaint_due (app_state.h) and the promote
    // is BLOCKED until that bit is honored, so the committing frame is by
    // construction one carrying the strip+waveform rect (the
    // viewport lanes' rect from the top icon row's foot, the rows above owed a
    // fingerprint check, damage_window_top_rows; every item-basis surface lies
    // below that foot). No input dispatches
    // mid-loop (single-threaded) and the whole frame still commits atomically
    // after the loop in GuiPlatform::paint_one_frame, so a press only ever reads
    // the last COMMITTED frame's geometry — that guarantee is unchanged.
    //
    // NOTHING SUBSCRIBES TO THIS EDGE and it publishes nothing: the overlays
    // below simply read the promoted basis. A future subscriber hangs its key
    // here, on this block.
    //
    // THE PROMOTE ITSELF IS INSIDE THE DISPLAYED-BASIS FREEZE (2026-08-22, the
    // THIRD consumer of displayed_basis_frozen — membership at the predicate,
    // app_state.h, not restated here). THE ORDERING THIS CLOSES: an item
    // rebuild stages a NEW {map, viewport} pair and queues its damage in one
    // loop iteration; before the scheduled frame paints a pointer press
    // arrives and arms pending_marker_press / pending_trim_drag; the frame
    // then runs this block and would
    // promote the new pair UNDER THE AIM — the press decided its subject and
    // stored its press_x against the OLD promoted basis, and the grab-gate
    // crossing (grab_moved_threshold_px)
    // would convert that stored column through the NEW one, which is exactly
    // the press-to-crossing epoch split the worker's dispatch freeze and
    // completion drop exist to prevent (they cover a job dispatched or
    // completing inside the freeze; they cannot reach a pair already staged
    // before the press). It is reachable: a pointer event and a due vsync land
    // in one loop pass's drain, the paint following at the pass's tail (pump,
    // platform_android.cpp), so "no input dispatches mid-paint" does not
    // exclude it.
    //
    // SO THE PROMOTE DEFERS, IT DOES NOT DROP — the contrast with the
    // completion drop is the point. The drop DISCARDS a finished render because
    // the next unfrozen dispatch re-derives it from the store; the staged pair
    // here is already-done, still-current work with no producer left to re-run
    // it, so only its VISIBILITY waits: it sits staged, every frame through the
    // gesture paints the previously promoted epoch (so paint and hit stay on
    // the one basis the press was aimed in), and the first frame after the
    // freeze lifts AND the repair debt is honored promotes it normally.
    //
    // THE DEFERRAL'S ONE ACCEPTED SEAM: the staged pair's PIXELS are already
    // published (the plate blit and the flag cache's own surface are the
    // rebuild's, not this block's), so through the deferral window those two
    // layers show the newer epoch while the basis-derived surfaces — the live
    // trim pass, the flag editor's box — keep the older one. Every hit test
    // still answers what is on screen: the flag stash promoted above with its
    // surface, the trim bar's stash (AppState::trim_bar_hit) is what the trim
    // pass painted on the older basis, and the editor box is its own
    // painter's publication.
    // The window is at most the ONE stage that beat the press to the frame
    // callback, it can only open on an UNDRIVEN basis change (a worker publish
    // or a sync rebuild landing in that sub-frame gap), and it closes at the
    // gesture's end. That is strictly the drag-freeze reading the completion
    // drop already established — a gesture works in the epoch it was aimed in —
    // extended to the staged edge; the alternative, promoting, moves the
    // gesture's own anchor and produces a wrong first delta.
    // THE DEFER IS WHOLE-PAIR BY CONSTRUCTION: map and viewport promote in the
    // one block below, so gating the block defers both or neither — there is no
    // half-promoted basis for a hit test to read, and every reader (the two
    // basis accessors in app_state.h) keeps naming the same old pair for the
    // whole window.
    //
    // AND THE PROMOTE WAITS FOR THE DEBT TOO (2026-08-22): the deferral OWES
    // a strip+waveform repaint (the
    // viewport lanes' rect from the top icon row's foot, the rows
    // above it owed a fingerprint check, damage_window_top_rows; the bit set
    // below), and a basis may not promote onto pixels the frame did not
    // repaint. So the promote's condition is the freeze AND the outstanding
    // debt — a standing debt defers exactly like a standing freeze. Without the
    // second condition the hole reopens the instant the gesture ends: a staged
    // pair defers under a motionless pending; playback's scanner frames consume
    // the stage's original full-rect damage; the motionless lift disarms the
    // pending and damages nothing (its act ran at the press); and, the freeze
    // now being false, the next scanner-narrow frame promotes. The
    // trim bar and the flag editor's box would still show the old epoch while
    // item_viewport_basis and displayed_or_live_target_map answer on the new
    // one, so a pointer event in a later pass aims at a painted
    // endcap (its hit reads the trim pass's own stash, so the aim itself
    // lands) and the drag it arms converts on geometry that is not under it
    // — the epoch split this
    // family exists to prevent, seeding the next trim drag with the wrong
    // subject or delta. Deferring instead costs one more frame of the old epoch,
    // whole and self-consistent, and the stage owner's honor (waveform_cache.cpp,
    // at its first unfrozen invocation — whoever calls it, the free-running
    // tick included as the starvation backstop) clears the debt as it queues
    // the full rect, so the very next frame both promotes and repaints.
    if (app.staged_displayed_valid &&
        (displayed_basis_frozen(app) || app.deferred_basis_repaint_due)) {
        // The stage site's damage is being consumed by frames that paint the
        // OLD epoch, so the eventual promote owes the item-basis surfaces a
        // repaint that no queued rect covers any more. Record it; the stage
        // owner honors it at its first unfrozen invocation once the freeze
        // lifts (whoever calls it — the free-running tick is the starvation
        // backstop), and the promote above waits for that honor (contract at
        // the field). Damage cannot be
        // declared from inside a paint pass (the hazard is stated at
        // GuiPlatform::paint_one_frame's loop), which is the other half of why
        // the repair is a recorded bit rather than an invalidate here. Setting
        // an already-set bit is the ordinary case on the debt arm and costs
        // nothing.
        app.deferred_basis_repaint_due = true;
    } else if (app.staged_displayed_valid) {
        app.displayed_target_warp_frame_map =
            std::move(app.staged_displayed_target_warp_frame_map);
        app.staged_displayed_target_warp_frame_map.clear();
        // Promote the displayed VIEWPORT mirror in the SAME block (ONE promote):
        // the flag editor's box geometry advances to the fp_* viewport the
        // just-blitted flag cache was built against, in lockstep with the map
        // above.
        app.displayed_vp_start = app.staged_displayed_vp_start;
        app.displayed_vp_end   = app.staged_displayed_vp_end;
        app.displayed_area_w   = app.staged_displayed_area_w;
        app.displayed_lattice_origin = app.staged_displayed_lattice_origin;
        app.staged_displayed_valid = false;
    }

    // THE CANVAS IS THE GPU'S (2026-10-13; canvas_sink.h's head owns the
    // rule; the one road, 2026-10-30): the canvas's paint area — the
    // waveform area, or nothing while the score viewer's page stands
    // (waveform_paint_area), `canvas_paint` — is left to the GPU: the
    // surface's ground skips it, one CLEAR empties it, no canvas pass paints
    // on the CPU, and the frame's draw list is built instead — ONCE PER
    // FRAME, by the first damage rect that meets that area, WHOLE (never cut
    // to the rect) from the state every pass reads, the later rects of the
    // frame skipping it (the flags reset at the pre-paint hook,
    // begin_canvas_frame). The list's clip is written on the frame's first
    // rect whatever it meets, so the platform's scissor and upload rule
    // follow a paint area that emptied under no canvas damage (the score
    // viewer's page standing).
    // THE SAME FIRST RECT PUBLISHES THE GPU PAGE'S REQUEST (architect
    // 2026-10-27, "1 a"; GuiCanvasPage, canvas_sink.h) and, while the score
    // viewer's page stands, makes THE PAGE'S BOX the clip (modal_box_rect,
    // the surface whole): the canvas paint area is empty then, the GPU draws
    // the box whole, and this body clears it — after the lanes that paint
    // under it — so the known-clear record below stays the canvas's alone.
    const GuiRect exposed_rect{x, y, w, h};
    const GuiRect canvas_paint = waveform_paint_area(app);
    const bool canvas_paint_whole = canvas_paint.w > 0 && canvas_paint.h > 0;
    const bool plate_branch = audio.total_frames() > 0 && !app.loading;
    {
        GuiCanvasDrawList& frame = gui_canvas_frame();
        if (!canvas_frame_seen) {
            canvas_frame_seen = true;
            // THE GPU PAGE'S REQUEST (architect 2026-10-27, "1 a";
            // GuiCanvasPage, canvas_sink.h), and with it THE HOLE'S TENANT:
            // the canvas paint area, or — while the score viewer's page
            // stands, the canvas paint area empty — the page's box, which
            // the GPU draws whole and this body clears (canvas_sink.h's THE
            // HOLE IS ONE RECT).
            score_viewer_publish_gpu_page(app, frame.page);
            const GuiRect page_hole =
                frame.page.stands ? modal_box_rect(app) : GuiRect{0, 0, 0, 0};
            assert(!(canvas_paint_whole && frame.page.stands));
            frame.clip = canvas_paint_whole ? canvas_paint : page_hole;
            // THE KNOWN-CLEAR RECORD'S FOLD AND THE FRAME'S DECISION (the
            // rule at the CLEAR below): the last painted frame's summary
            // becomes the record, and this frame skips its clears only on a
            // known-clear area it shares with that frame.
            if (canvas_clear_open)
                canvas_clear_known = canvas_clear_skip || canvas_clear_covered;
            canvas_clear_open = true;
            gui.set_canvas_frame(&frame);
            canvas_clear_skip = canvas_clear_known && canvas_paint_whole &&
                                canvas_paint == canvas_clear_area;
            canvas_clear_area    = canvas_paint_whole ? canvas_paint
                                                      : GuiRect{0, 0, 0, 0};
            canvas_clear_covered = false;
        }
        if (!canvas_list_built && canvas_paint_whole &&
            std::max(x, canvas_paint.x) <
                std::min(x + w, canvas_paint.x + canvas_paint.w) &&
            std::max(y, canvas_paint.y) <
                std::min(y + h, canvas_paint.y + canvas_paint.h)) {
            canvas_list_built = true;
            build_canvas_list(frame, plate_branch);
        }
    }

    cairo_save(cr);
    cairo_rectangle(cr, x, y, w, h);
    cairo_clip(cr);

    for_each_part_outside(exposed_rect, canvas_paint,
                          [&](const GuiRect& part) {
                              render_background(cr, part.x, part.y, part.w,
                                                part.h);
                          });
    // THE GROUND SPLIT: the erase above covers the exposed rect less the
    // canvas's paint area — the rows of the three lanes and the foot line,
    // each repainted by its own painter below — and the waveform area is the
    // GPU's (the block above): its `waveform_canvas` ground with the
    // horizontal grid over it (render_canvas, render.h's THE WAVEFORM
    // block's canvas paragraph) is the list's first record, so a cold frame
    // (loading, no audio, or no plate before the first worker publish) shows
    // canvas where the waveform will be. THE CENTER LINES PAINT WHENEVER THE
    // GRID DOES and THE STEREO DIVIDER LIKEWISE (build_canvas_list's
    // `plate_branch`, the same paragraph). One CLEAR empties the canvas's
    // paint area, so its pixels are alpha 0 (canvas_sink.h's transparency
    // invariant).
    //
    // THE CLEAR OF AN ALREADY-CLEAR AREA IS SKIPPED (2026-10-14): the GUI
    // keeps, in the paint handler and never from the platform's upload
    // state, whether the backbuffer's canvas paint area is KNOWN CLEAR
    // (canvas_clear_known, paint_handler.h), and a frame whose area is known
    // so clears nothing: its clears would write 0 on pixels already 0.
    //   * KNOWN CLEAR after a painted frame whose area was clear at its end:
    //     a rect of it covered the area whole (its clear left every pixel
    //     0), or the frame skipped (it began known so). NOTHING ELSE IN A
    //     FRAME WRITES INSIDE THE AREA, re-derived from the passes below
    //     (2026-11-29): the erase and the foot line skip it or lie outside
    //     it, and every other pass keeps to its own lane (paint_trim, the
    //     ruler and the flag blit in the top strip); the score viewer's page
    //     empties the area (nothing is cleared or skipped under it). Nothing
    //     writes the backbuffer between frames (the platform paints only
    //     through this pass).
    //   * UNKNOWN — the frame clears the area under every rect — when the
    //     area differs from the last painted frame's (the score viewer's
    //     page came or went), at the first frame (a project set's paint
    //     handler starts unknown, the backbuffer being the process's), and
    //     after any on_resize (on_resize forgets the record): the backbuffer
    //     is remade only at a size it does not have, the platform firing the
    //     resize for it; a window adoption that moves nothing keeps the
    //     backbuffer and its bytes.
    if (canvas_paint_whole) {
        if (!canvas_clear_skip) {
            cairo_save(cr);
            cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
            cairo_rectangle(cr, canvas_paint.x, canvas_paint.y,
                            canvas_paint.w, canvas_paint.h);
            cairo_fill(cr);
            cairo_restore(cr);
        }
        if (x <= canvas_paint.x && y <= canvas_paint.y &&
            x + w >= canvas_paint.x + canvas_paint.w &&
            y + h >= canvas_paint.y + canvas_paint.h)
            canvas_clear_covered = true;
    }

    // THE LANE'S FOOT LINE, the well's line between the marker lane and the
    // canvas (render.h's THE WELL'S EDGES), on every frame class.
    {
        const GuiRect foot = lane_foot_line_area(app);
        paint_well_frame_rows(cr, app, foot.y, foot.y + foot.h);
    }

    if (plate_branch) {
        const GuiRect area       = waveform_area(app);
        const GuiRect top_strip  = top_strip_area(app);
        const GuiRect exposed{x, y, w, h};
        // WHERE THE WAVEFORM'S PIXELS MAY LAND — `area` minus the score
        // viewer's page, through that rule's one owner
        // (waveform_paint_area). `area` itself is unchanged and stays what
        // every pass below MAPS with.
        const GuiRect wave_paint = waveform_paint_area(app);

        // The live viewport / target-warp_frame_map computations live in the
        // cache rebuild paths (waveform via the worker, flags via
        // maybe_rebuild_flag_cache), not in on_redraw, which reads
        // wf_cache.fp_* for displayed-viewport inputs and treats the plate and
        // flag strips as published-then-overlaid layers. Trim is a live pass
        // (paint_trim) on the free item-basis owners.
        //
        // THE AUTHORITATIVE PAINT ORDER, bottom of the stack to top. This is
        // the ONE full enumeration in the tree — every other site states its
        // own pass's class plus a pointer here — and it is derived from the
        // call sequence below plus the unconditional passes above this
        // branch. THE CANVAS INTERIOR'S SHARE of it (2026-10-13,
        // canvas_sink.h) — step 2's canvas and grid (and center lines and
        // divider without audio), step 3, steps 5 to 7 and step 10 — is the
        // frame's draw list in this same order, drawn by the GPU
        // (build_canvas_list); the CPU's share leaves that interior alpha 0:
        //   1. render_background — the erase over the exposed rect less the
        //      canvas's paint area (above, unconditional).
        //   2. the lane's foot line (above, unconditional), then
        //      render_canvas — the waveform area's ground and the horizontal
        //      grid (2026-10-09; no vertical grid, render.h's THE WAVEFORM
        //      block's canvas paragraph) — and, on a frame with no audio
        //      loaded (no source, or a load running: !plate_branch), THE
        //      CENTER LINES straight over it (render_center_lines), so the
        //      grid never stands without them, then THE STEREO DIVIDER'S
        //      ROWS (render_waveform_divider, 2026-10-16).
        //   3. waveform plate -> THE CENTER LINES over the ink
        //      (render_center_lines, architect 2026-10-09 evening; with audio
        //      loaded they paint here and not at step 2, a null plate's frame
        //      included) -> THE STEREO DIVIDER'S ROWS (render_waveform_divider,
        //      2026-10-16; likewise here and not at step 2 with audio loaded,
        //      OVER THE PLATE so a plate from before a resize, standing at its
        //      old bands until the worker republishes, never crosses the live
        //      divider — in the steady state no ink stands there, so the
        //      order changes no pixel; UNDER every vertical line, step 3's
        //      hover line through step 10, each crossing it as any grid line,
        //      architect 2026-11-02) -> THE WAVEFORM'S HOVER LINE
        //      (paint_hover_line, architect 2026-11-21: the pen's
        //      would-be playhead in the palette's `hover_line`, UNDER EVERY
        //      OTHER LINE — the ring, the cursor's, the stems, the scanner,
        //      the anchor stem, then the sweep highlight over it;
        //      render.h's render_hover_line) -> phase-reset overlay ring.
        //   4. LIVE TRIM, one pass, entirely inside the trim lane: the
        //      trim bar and its span (2026-10-09; no cursor mark in
        //      the bar) — on a frame with no audio its ground step
        //      alone, the trim lane's ground, trough and line (this
        //      branch's `else`, architect 2026-11-21).
        //   5. the CURSOR's CANVAS LINE (paint_playheads, solid, the
        //      palette's static `playhead_line` — the head is the ruler
        //      pass's, step 8).
        //   6. the MARKER STEMS (waveform): the selection stems, over the
        //      cursor's line (2026-11-05) — which is not drawn under a stem
        //      on its own exact place (paint_playheads' THE COINCIDENT
        //      LINES, architect 2026-11-14).
        //   7. the SCANNER (waveform), solid.
        //   8. the RULER lane — Cool Edit's flipped ruler, its ticks and
        //      digits — AND, in the same pass, the HOVER LINE'S TRIANGLE
        //      (`hover_line`, over the ticks and digits, under the head;
        //      render.h's render_hover_line, architect 2026-11-21),
        //      then the cursor's HEAD (`playhead_head`, the triangle on the
        //      ruler's bottom rows, over the ticks, the digits and the hover
        //      line's triangle, its edge blended over them) and the MARKER
        //      LANE'S panel face under the cues — on a frame with no audio the
        //      two lanes' faces and lines alone (this branch's `else`).
        //   9. the FLAG BLIT — the cues.
        //  10. the strip-drag anchor stem (waveform, mid-gesture only), then
        //      THE SWEEP HIGHLIGHT (paint_sweep_highlight, architect
        //      2026-11-12; while a TRIM or ADD SEL sweep's pointer is down
        //      only), the canvas list's LAST record: a blend toward white
        //      over everything steps 2 through 10 put in the waveform area.
        //  11. THE SCORE VIEWER'S PAGE HOLE (below): while the page stands
        //      its box — the surface whole — is CLEARED, and the GPU draws
        //      the page's field and the page there (2026-10-27). The
        //      waveform passes do not paint under it at all: the list's clip
        //      is the waveform's PAINTED rect (waveform_paint_area), which
        //      the page reduces to a ZERO-HEIGHT rect. THE LANES ARE NOT
        //      SPARED THAT WAY and deliberately so: they paint their
        //      exposure and the clear then empties them, because their
        //      painters publish as-painted records (the trim bar's stash,
        //      the playhead head's hit) that a skipped run would strand.
        // Two structural rulings live in this sequence:
        //   THE RECOLOR MODEL (architect 2026-07-26) — a highlight REPLACES
        //     colors, it never washes over them — WITH ONE EXCEPTION, THE
        //     SWEEP HIGHLIGHT (architect 2026-11-12: "an alpha overlay ...
        //     a blend towards white"), which washes the swept span toward
        //     white over every canvas pass while the sweep's pointer is down
        //     (step 10); no other pass recolours the waveform. The phase-reset
        //     overlay contributes no ground (architect 2026-07-27): its
        //     RING is its whole visual — four solid one-U lines in the
        //     `cue_outline` (2026-11-04) — painted AFTER the plate, over the
        //     ink like the stems, and before them.
        //   THE COLUMN IS SHARED, NOT CONTESTED (architect 2026-10-09, the
        //     program is Cool Edit): a SELECTION's mark is its members'
        //     stems (architect 2026-11-05), with the landed cursor on the
        //     focus; a selected marker the cursor stands on shows its solid
        //     stem in the cursor's line's place (2026-11-04; the line under
        //     it not drawn, 2026-11-14), the ruler's
        //     head marking the playhead; its head in the ruler and the cue's
        //     chip in the marker lane never meet. (The SCANNER paints above
        //     the stems (2026-08-01), so the moving line does not blink out
        //     at every marker it crosses.)

        // THE CANVAS PASSES ARE NOT PAINTED HERE: the frame's list carries
        // them, built once, whole, in this order (build_canvas_list) — the
        // plate, the center lines, the stereo divider, the lead-in ring, the
        // cursor's line, the selection stems, the scanner, the zoom anchor,
        // the sweep highlight.

        // LIVE TRIM PASS — ALL the trim pixels (the trim bar whole).
        // Gated on EITHER half being exposed: render_background erased every
        // exposed top-strip pixel above, so a strip-only damage (a flag
        // change) must repaint the strip-resident trim pixels; the outer
        // Cairo damage clip bounds the actual work either way.
        if (rects_intersect(exposed, wave_paint) ||
            rects_intersect(exposed, top_strip)) {
            paint_trim(cr, area, top_strip, /*content=*/true);
        }

        if (rects_intersect(exposed, top_strip)) {
            // The ruler paints BEFORE the flags: it lays the marker lane's
            // panel face, which the flag blit's cues stand on.
            paint_ruler_row(cr, /*content=*/true);
            paint_flag_annotations(cr, top_strip);
            // The selection stem's head segment, over the blitted chips
            // (paint_marker_stem_heads; the rule at paint_marker_stems).
            paint_marker_stem_heads(cr);
        }
    } else if (const GuiRect top_strip = top_strip_area(app);
               rects_intersect(exposed_rect, top_strip)) {
        // THE LANES' OWN GROUNDS ON A FRAME WITH NO AUDIO (architect
        // 2026-11-21: "on loading a project, the trim/ruler/marker
        // lane don't use their own bg but a different color. all of them
        // should be empty but have their actual bg color"): no source, or a
        // load running — in practice the open hold's one frame, a fresh
        // project set's (main.cpp) — the trim lane, the ruler and the marker
        // lane wear THE GROUNDS THEIR OWN PAINTERS LAY, EMPTY: the same two
        // passes with `content` false run their ground steps alone (the
        // trim lane's trough and its line; the ruler's face, the marker
        // lane's face and their lines) and publish cold (no trim zone, no
        // head, no hover triangle), on the same columns and rows as the
        // plate branch's, so the frame at the load's end changes only the
        // content. No flag blit and no stem head: no cue stands. Gated on
        // the strip's exposure as the plate branch's ruler is (the lanes
        // stand in the strip alone).
        paint_trim(cr, waveform_area(app), top_strip, /*content=*/false);
        paint_ruler_row(cr, /*content=*/false);
    }

    // THE SCORE VIEWER'S PAGE HOLE (step 11 of the paint order above;
    // canvas_sink.h's TRANSPARENCY INVARIANT): while the page stands the
    // frame's clip is its box, and every CPU pixel inside it is CLEARED to
    // alpha 0, erasing what the lanes painted there, so the GPU's field and
    // page show (score_viewer.h's THE GPU PAGE).
    if (const GuiCanvasDrawList& frame = gui_canvas_frame();
        frame.page.stands && frame.clip.w > 0 && frame.clip.h > 0) {
        cairo_save(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
        cairo_rectangle(cr, frame.clip.x, frame.clip.y, frame.clip.w,
                        frame.clip.h);
        cairo_fill(cr);
        cairo_restore(cr);
    }

    cairo_restore(cr);

    // The target here IS memory something outside cairo will read: the
    // backend's persistent backbuffer, which the present uploads into the GL
    // texture. Flushing is cairo's handshake before anything outside cairo
    // reads that memory — it lands whatever the backend is still holding in
    // internal state, so the backing bytes are complete (paint_one_frame
    // flushes the surface once more itself before its present).
    cairo_surface_flush(cairo_get_target(cr));
}

// -- THE GL CANVAS'S FRAME (2026-10-13; canvas_sink.h owns the rule) -----
//
// The frame's draw list, built by on_redraw's first damage rect that meets
// the canvas's paint area: the canvas passes in on_redraw's paint order
// (its authoritative block), each through the sink, WHOLE — no damage
// rect cuts it and no exposure gates a pass — so the canvas the GPU draws
// whole every frame (GuiGlCanvas::present_frame's THE WHOLE DRAW) is drawn
// from one coherent state. The pixels a record changes owe damage of their own
// (canvas_sink.h's head, the damage contract). THE SWEEP HIGHLIGHT IS THE
// PLATE BRANCH'S LAST RECORD (architect 2026-11-12, paint_sweep_highlight:
// over everything in the waveform area); a frame with no audio has no
// sweep (begin_touch_region refuses unloaded audio), so the other branch
// has none.
void GuiPaintHandler::build_canvas_list(GuiCanvasDrawList& frame,
                                        bool plate_branch) {
    GuiCanvasSink sink(frame);
    const GuiRect area = waveform_area(app);
    render_canvas(sink, area);
    if (!plate_branch) {
        render_center_lines(sink, area);
        render_waveform_divider(sink, area);
        // This list holds no ring (the note's rule, FlagCache's
        // `ring_declared`), and no hover line — no tap acts with no audio —
        // so none is recorded as painted, nor as declared
        // (AppState::HoverLine).
        note_ring_drawn(GuiPhaseResetRingSides{});
        app.hover_line.painted_x.reset();
        app.hover_line.declared_x.reset();
        return;
    }
    paint_waveform_plate(sink, area);
    render_center_lines(sink, area);
    render_waveform_divider(sink, area);
    paint_hover_line(sink, area);
    paint_phase_reset_overlay_ring(sink, area);
    paint_playheads(sink, area);
    paint_marker_stems(sink, area);
    paint_scanner(sink, area);
    paint_strip_drag_anchor(sink, area);
    paint_sweep_highlight(sink, area);
}

void GuiPaintHandler::begin_canvas_frame() {
    canvas_frame_seen = false;
    canvas_list_built = false;
}

// -- GuiPaintHandler::on_resize ------------------------------------------

void GuiPaintHandler::on_resize(int w, int h) {
    app.width  = w;
    app.height = h;
    // THE CANVAS'S KNOWN-CLEAR RECORD IS FORGOTTEN (2026-10-14; the rule at
    // on_redraw's CLEAR): the backbuffer may be new, or the client area moved
    // inside it, so the next frame clears.
    canvas_clear_known = false;
    canvas_clear_open  = false;
    if (app.loading || audio.total_frames() <= 0) return;

    // A zoom level valid at the old width may exceed the per-file effective
    // ceiling at the new width. The level ceiling and the viewport clamp both
    // live in clamp_viewport_start; the resize is only their TRIGGER and
    // delegates. When the level actually moved the reflow changed spp under
    // the playback predictor, so re-anchor it. (A level move here cannot
    // change the magnification — the gain gate reads the magnification lamp
    // alone and no zoom term, waveform_magnified — so the
    // resize owes the gain nothing; its picture re-renders because a resize
    // moves the area dimensions, fields of the one plate fingerprint, and the
    // tick's enqueue carries that.)
    // A re-validation writing no start, so it keeps the camera's lattice
    // (ViewportLattice::Keep, architect 2026-10-31; the rule at
    // AppState::viewport_lattice_origin).
    const double old_zoom = app.zoom_level;
    clamp_viewport_start(app, audio, ViewportLattice::Keep);
    if (app.zoom_level != old_zoom && playback.is_playing())
        playback.resync_predictor();
}
