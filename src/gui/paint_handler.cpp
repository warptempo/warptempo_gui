#include "paint_handler.h"
#include "canvas_sink.h"
#include "target_render.h"
#include "notifications.h"
#include "cool_edit_paint.h"

#include "gui_font.h"
#include "render.h"
#include "text_editor.h"
#include "text_shape.h"
#include "time_format.h"
#include "warp_frame_map_view.h"
#include "warp_frame_map.h"
#include "engine/engine_geometry.h"  // kN, kRs — the seed frame mirror

#include <algorithm>
#include <array>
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

// On-screen paint handler: on_redraw and its per-strip paint passes, and
// on_resize. The waveform plate's column bounds (the draw list's) and the
// flag-rect cache's off-screen surface (these passes blit it) are produced in
// waveform_cache.cpp. The trim's scrim is the canvas list's switch
// (paint_trim_scrim), out of any cache.

// -- GuiPaintHandler::paint_flag_annotations -----------------------------

void GuiPaintHandler::paint_flag_annotations(cairo_t* cr,
                                             const GuiRect& top_strip) {
    // Flag annotations in the top strip. The marker/phase-reset flag BOXES live
    // on flag_cache.surface (rebuilt from on_tick via maybe_rebuild_flag_cache);
    // this pass is a pure blit. The boxes CARRY THEIR TEXT; an open editor is the
    // chrome's (render.h's EDITING), so the lane stands as at rest under it.
    // Like the other
    // caches, the surface may be null on the very first paint after a load
    // (before the first rebuild fires); the blit is skipped and the background
    // shows through for that one frame.
    // THE SURFACE HOLDS THE RULER STRIP'S TOP THROUGH THE LANE'S BOTTOM
    // (2026-10-13, FlagCache's head), so it lands at its own origin row,
    // flag_cache.origin_y, clipped as ever to the top strip: the clip's rows
    // above the origin take no source, and the rows it holds are the bytes
    // the whole-strip surface put there.
    // ONLY ONTO THE ROWS IT WAS LAID OUT FOR (2026-10-14, ON SCREEN IS AS
    // PAINTED): a surface whose rows — its origin row and its height — are
    // not the live rows (top_ruler_row_area's top through the lane's
    // bottom) is not blitted. The rows ride the scale alone, applied once
    // at the start (render.h's GUI scale block), so no act at run time moves
    // them; the guard keeps the rule for whatever would: an act that moved
    // the rows at once would repaint the whole window while the
    // surface is rebuilt only at the next tick (maybe_rebuild_flag_cache),
    // and a frame painted between the two would blit the old layout's cues
    // at the old origin, in rows the rebuild's narrow cue damage never
    // reaches (the marker lane's rows), so the old text could stand there
    // until some whole-surface damage repainted them.
    // Refused, that frame shows the lane's ground without cues, and the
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
        // THE ROWS THE SURFACE CAN HOLD INK IN alone (FlagCache::ink_row,
        // architect 2026-12-09): every other row of it is transparent, and
        // an OVER of a transparent pixel leaves the lane under it as it
        // stood.
        cairo_rectangle(cr, top_strip.x,
                        flag_cache.origin_y + flag_cache.ink_row,
                        top_strip.w, flag_cache.ink_rows);
        cairo_clip(cr);
        cairo_set_source_surface(cr, flag_cache.surface,
                                 top_strip.x, flag_cache.origin_y);
        cairo_paint(cr);
        cairo_restore(cr);
    }
}

// THE ONE AS-PAINTED COVERAGE TEST (architect 2026-09-24), read by every
// publisher of an as-painted record (the playhead's bar, the hover's bar):
// a record may be refreshed only on a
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

// THE TEXT'S SEAT, THE LINE-BOX RULE (render.h's line_box_baseline;
// 2026-11-19): the face's line box centered in a box of whole U, the
// baseline its ascent under the box's top — the ruler's digits (render.h's
// ruler_baseline_px) and the flags' labels (flag_baseline_px).
double line_box_baseline(const GuiFont& font, double box_y, int box_w) {
    // The rule at the declaration (render.h): the line box's top floor((box
    // − line) / 2) U down, the baseline the ascent under it, one whole-U
    // offset through scaled_px.
    const GuiLineBoxU lb = gui_font_line_box_u(font);
    const int d     = box_w - lb.line();
    const int top_u = d >= 0 ? d / 2 : -((1 - d) / 2);   // floor(d / 2)
    return box_y + static_cast<double>(scaled_px(top_u + lb.ascent));
}

// -- THE RULER'S STRIP --------------------------------------------------------
//
// A LOOK/MODEL SPLIT, and it is deliberate: the ruler takes MATERIAL'S
// SLIDER'S LOOK and REAPER'S GEOMETRY MODEL.
//   LOOK (architect 2026-12-03, on the full-page mocks; render.h's
//     canvas-column paragraph and its ruler and dots blocks): in the lane's
//     top strip, on the lane's one ground `lane_face`, THE NUMBERS — the
//     Small face in `ruler_text`, bare, centered on each major's exact place,
//     on the line-box baseline — and between them THE SLIDER'S STOP DOTS,
//     round, 4 U, in `ruler_dot`, one at each minor's exact place on the
//     strip's center row, none at a major and none within the clearance of a
//     number; no tick and no line.
//   MODEL, from Reaper (architect 2026-08-01): WHERE the marks go. A round
//     ladder of labeled steps, the smallest rung whose label pitch clears the
//     minimum, each step halved three times into eight parts (its major and
//     seven interior minors): the numbers at the majors, the dots at the
//     minors; the labels' text.
//
// PAINT-ONLY. Nothing here snaps, authors, or hit-tests: the ladder decides
// pixels and nothing else. (The strip keeps its PLACEMENT-LANE role for the
// pointer, ruler_press_area (main.cpp) — a press on the ruler places the
// playhead — which reads the strip's rect, never this ladder; the playhead's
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
// Eight binary parts to each labeled step, the comb's eight marks a step (the
// major's number and seven interior minors' dots): the step halves three
// times, so a minor is always a musically-round fraction of its label.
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
// honest answer: keep the topmost rung rather than draw a solid band of dots.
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
// that places a mark, the ruler's walk's (paint_ruler_row; the canvas draws
// no vertical grid on them, render.h's THE WAVEFORM block's canvas
// paragraph, 2026-10-09).
// `vp_ms` and `ms_per_px` the basis in milliseconds (the ladder's and the
// walk's bounds), `vp_start`, `spp`, `origin` and `sr` the same basis in
// frames (the marks' placement), `wave_w` the columns the walk spans;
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
    // EVERY MARK AT ITS OWN EXACT TIME (architect 2026-11-14: "I
    // would expect snapping nothing to integers and leaving them rounding to
    // yield decent results"): step k's major at k · step ms and its minors
    // at (k + i / 8) · step, i = 1 .. 7 (kRulerMinorsPerStep) — the time in
    // the displayed domain's frames, · sr / 1000, PLACED AS EVERY FRAME IS
    // (architect 2026-11-06), on the basis's lattice: its EXACT
    // PLACE through displayed_x_at — a minor's dot's center and a major's
    // label's center (no column is read, architect 2026-11-15, the no-grid
    // arc). Exact places are a function of the time and the lattice alone,
    // so under a pan the whole comb translates rigidly with the plate by
    // itself, and under a zoom every mark stays on its time. (i / 8 and the product by
    // the step are exact in doubles; the major's time is k · step itself.)
    double mark_frames(int64_t k, int i) const {
        const double t_ms =
            (static_cast<double>(k) +
             static_cast<double>(i) / kRulerMinorsPerStep) *
            static_cast<double>(step);
        return t_ms * static_cast<double>(sr) / 1000.0;
    }
    double mark_x(int64_t k, int i) const {
        return displayed_x_at(mark_frames(k, i), vp_start, spp, origin);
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

// THE TRIM'S TWO STEMS ON ONE EXACT PLACE ARE ONE LINE (render.h's THE TRIM'S
// TWO FLAGS, THE STEMS, the rule): `draws` each stem's own answer at its
// painter (paint_ruler_row's flags' strip, trim_stems_drawn's waveform),
// Begin's put out where End's is drawn on the same exact place — THE
// COINCIDENT LINES' rule, the earlier line yielding to the later, End being
// the later in both painters. ONE BODY FOR THE TWO PAINTERS.
static void yield_coincident_trim_stems(const TrimFlagsLayout& layout,
                                        std::array<bool, 2>& draws) {
    if (draws[0] && draws[1] && layout.flag[0].place == layout.flag[1].place)
        draws[0] = false;
}

void GuiPaintHandler::paint_ruler_row(cairo_t* cr, bool content) {
    const GuiRect lane   = top_ruler_row_area(app);
    const GuiRect ground = top_strip_area(app);
    // THE BAR'S PART IN THE RULER'S STRIP IS PUBLISHED AS PAINTED
    // (AppState::playhead_handle_hit; architect 2026-10-09, the head drag,
    // carried to the bar 2026-12-03): `head` the rect this run paints it in
    // (the bars' block below), empty where none paints. A run republishes
    // only what its damage clip redrew (the as-painted coverage test,
    // clip_covers_drawable), for its reason: on_redraw runs once per damage
    // rect, and a run under a rect that missed the bar would stamp the stash
    // with a bar it never drew. A bar this run paints is published when the
    // clip covers it; a bar that paints nowhere is published (cold, nothing
    // to grab) when the clip covers the rect last published, whose pixels
    // this run erased. Every move of the playhead damages the bar's old and
    // new columns from the surface's first row (playhead_invalidate_rect,
    // main.cpp: the bar's rows are inside it) or the viewport's lanes whole
    // (the discrete moves' Viewport::invalidate_waveform_area), and a change
    // of the flags under the playhead damages the bar's box
    // (maybe_rebuild_flag_cache's tail), so the frame that shows a moved, risen or gone bar is
    // always a publishing one.
    // THE RECT IS REAL, THE COVERAGE TEST ITS HULL (architect 2026-11-15, the
    // no-grid arc): the published rect stands on the bar's exact place;
    // "did this run's clip redraw it" names pixels, so it asks the rect's
    // whole pixels (render.h's hull).
    const auto publish_handle = [&](const GuiRectF& head) {
        const GuiRectF last = app.playhead_handle_hit;
        if (head.w > 0.0 && head.h > 0.0) {
            if (clip_covers_drawable(cr, app, hull(head)))
                app.playhead_handle_hit = head;
        } else if (last.w <= 0.0 || last.h <= 0.0 ||
                   clip_covers_drawable(cr, app, hull(last))) {
            app.playhead_handle_hit = GuiRectF{0.0, 0.0, 0.0, 0.0};
        }
    };
    // THE HOVER'S BAR IS RECORDED AS PAINTED BY THE SAME RULE
    // (AppState::HoverLine's `handle_painted_x`; architect 2026-11-21, the
    // bar 2026-12-03), for the same reason — but what it records is the
    // cells the NEXT damage must erase, not a hit: `box` the bar's painted
    // box at the place this run derived (lane_handle_box at its containing
    // column), empty where it paints nowhere. A bar this run paints is
    // recorded when the clip covers its box; a bar that paints nowhere is
    // recorded as none when the clip covers the box last recorded, whose
    // pixels this run erased; a run under a rect that missed the box records
    // nothing. Where it records, it declares the same (`handle_declared_x`,
    // the place derived, so the setter's next compare is against the place
    // on the glass — none painted, the place derived all the same where it
    // paints nowhere, so a place the lane cannot paint asks for no frame
    // again and again).
    const auto record_hover_handle = [&](std::optional<double> bar_x,
                                         const GuiRect& box) {
        AppState::HoverLine& h = app.hover_line;
        if (box.w > 0 && box.h > 0) {
            if (clip_covers_drawable(cr, app, box)) {
                h.handle_painted_x  = bar_x;
                h.handle_declared_x = bar_x;
            }
            return;
        }
        const GuiRect last =
            h.handle_painted_x
                ? lane_handle_box(containing_pixel(*h.handle_painted_x))
                : GuiRect{0, 0, 0, 0};
        if (last.w <= 0 || last.h <= 0 ||
            clip_covers_drawable(cr, app, last)) {
            h.handle_painted_x.reset();
            h.handle_declared_x = bar_x;
        }
    };
    // THE TRIM FLAGS ARE PUBLISHED AS PAINTED BY THE BAR'S RULE
    // (AppState::trim_flag_hits; render.h's THE TRIM'S TWO FLAGS), for the
    // same reason: each flag this run paints is published where the clip
    // covers its box, and a flag that paints nowhere is taken down where the
    // clip covers the box last published, whose pixels this run erased.
    // `strip` the ruler's strip, `x0` / `w` the canvas's columns the box is
    // cut to; `layout` empty where none stands.
    const auto publish_trim_flags = [&](const TrimFlagsLayout& layout,
                                        const GuiRect& strip, int x0, int w) {
        for (int slot = 0; slot < 2; ++slot) {
            FlagHitRect& stash = app.trim_flag_hits[static_cast<std::size_t>(slot)];
            const TrimFlagLaid& f = layout.flag[static_cast<std::size_t>(slot)];
            const double c0 = std::max(f.box_x0, static_cast<double>(x0));
            const double c1 = std::min(f.box_x1, static_cast<double>(x0 + w));
            if (f.stands && c1 > c0 && strip.h > 0) {
                FlagHitRect r;
                r.marker_index = 0;
                r.key    = trim_flag_key(slot == 1 ? GuiTrimFlag::End
                                                   : GuiTrimFlag::Begin);
                r.x      = c0;
                r.y      = static_cast<double>(strip.y);
                r.w      = c1 - c0;
                r.h      = static_cast<double>(strip.h);
                r.box_x0 = f.box_x0;
                r.box_x1 = f.box_x1;
                r.radii  = f.radii;
                r.iter_lower_boundary_x = f.box_x1;
                r.iter_upper_boundary_x = f.box_x1;
                if (clip_covers_drawable(cr, app,
                                         hull(GuiRectF{r.x, r.y, r.w, r.h})))
                    stash = r;
            } else if (stash.marker_index < 0 ||
                       clip_covers_drawable(
                           cr, app,
                           hull(GuiRectF{stash.x, stash.y, stash.w,
                                         stash.h}))) {
                stash = FlagHitRect{};
            }
        }
    };
    if (lane.w <= 0 || lane.h <= 0) {
        publish_handle(GuiRectF{0.0, 0.0, 0.0, 0.0});
        record_hover_handle(hover_handle_x(), GuiRect{0, 0, 0, 0});
        publish_trim_flags(TrimFlagsLayout{}, lane, 0, 0);
        return;
    }

    cairo_save(cr);
    // THE GROUND STEP — THE LANE (architect 2026-12-03, one lane on the
    // canvas's ground; render.h's canvas-column paragraph): `lane_face` FLAT over
    // the lane's whole rows, both strips — the ruler's and the flags', which
    // the flag blit's cues stand on — across the surface's whole width
    // (top_strip_area; 2026-11-19, edge to edge), so the body tone `face`
    // laid first shows nowhere in it; no line. The ground reads the LIVE
    // area; the walk below reads the plate's width.
    // ON EVERY FRAME CLASS, BEFORE EVERY EARLY RETURN (architect 2026-11-21:
    // "on loading a project, the trim/ruler/marker lane don't use
    // their own bg but a different color. all of them should be empty but
    // have their actual bg color"; the one lane the same, 2026-12-03):
    // on_redraw calls this pass on a frame
    // with no audio too (no source, or a load running: its `plate_branch`
    // false), with `content` false — this step alone, then the cold
    // publish below: no digit, dot or bar, nothing to
    // grab; the cues are the flag blit's, which runs on a frame with a piece
    // alone. A cold basis on a frame with a piece leaves the same empty
    // lane. So the frame at the load's end changes only the content.
    const GuiPalette& pal = palette();
    paint_cell_rect(cr, ground, pal.lane_face);
    // THE NO-AUDIO FRAME'S PUBLISH: no bar painted, none to grab; no
    // hover bar painted, and the place derived is none (hover_handle_x:
    // the hover line's walk sets no place with no audio or a load running,
    // main_page_takes_press_at_pointer's refusal).
    if (!content) {
        publish_handle(GuiRectF{0.0, 0.0, 0.0, 0.0});
        record_hover_handle(hover_handle_x(), GuiRect{0, 0, 0, 0});
        publish_trim_flags(TrimFlagsLayout{}, lane, 0, 0);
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
        publish_handle(GuiRect{0, 0, 0, 0});
        record_hover_handle(hover_handle_x(), GuiRect{0, 0, 0, 0});
        publish_trim_flags(TrimFlagsLayout{}, lane, 0, 0);
        cairo_restore(cr);
        return;
    }
    // THE RULER'S COLUMNS ARE THE CANVAS'S (2026-10-09): every dot, digit
    // and bar from the waveform area's x (the surface's first column,
    // 2026-11-19).
    const GuiRect area = waveform_area(app);
    const int cx = area.x;

    // THE WALK WIDTH IS THE PLATE'S OWN, NOT THE LIVE ONE — the same
    // published-width rule the flag cache spells at its wave_w read
    // (waveform_cache.cpp). The spp above comes from the published fingerprint,
    // so the width bounding the walk, the label span and the bars'
    // cull must be the width that spp was published AGAINST:
    // during the async resize window (on_resize stores new dimensions while the
    // OLD plate stays drawn until the worker publishes) a grown live width
    // would walk marks across the newly exposed right-hand area at the old
    // plate's scale — marks disagreeing with the ink they sit over. The
    // live-width fallback mirrors plate_viewport_basis's own cold arm (no plate
    // published yet, spp already live).
    const int wave_w = wf_cache.fp_area_w > 0 ? wf_cache.fp_area_w
                                              : area.w;
    const RulerComb comb = ruler_comb(basis.spp, basis.vp_start,
                                      basis.lattice_origin, sr, wave_w);
    if (!comb.valid) {
        publish_handle(GuiRect{0, 0, 0, 0});
        record_hover_handle(hover_handle_x(), GuiRect{0, 0, 0, 0});
        publish_trim_flags(TrimFlagsLayout{}, lane, 0, 0);
        cairo_restore(cr);
        return;
    }
    const int64_t step   = comb.step;
    const double  end_ms = comb.end_ms();

    // THE RULER STRIP'S FOOT, one past its last row: the foot of the bar's
    // grab.
    const int ruler_bottom = lane.y + lane.h;
    // THE TRIM'S TWO FLAGS AS STATE STANDS (trim_flags_now, none where they
    // do not stand) and the playhead's line's tone where a selected one is
    // its stem (trim_stem_word): the bars' block reads the second, the flags'
    // paint at the pass's end the first.
    const TrimFlagsLayout trim_flags = trim_flags_now();
    const std::optional<uint32_t> trim_stem = trim_stem_word(trim_flags);

    // THE DIGITS — THE
    // RULER FACE (gui_font.h's table, `Small`: the system's face at
    // Material's Label Small; architect 2026-11-29) in
    // `ruler_text` (colorOnSurfaceVariant, gui_theme.h), BARE,
    // ON THE LINE-BOX BASELINE
    // (render.h's ruler_baseline_px).
    const GuiFont font = gui_font(GuiFace::Small);
    const double baseline =
        static_cast<double>(lane.y + ruler_baseline_px());

    // THE COMB IS RIGID UNDER PAN BY ITSELF (architect 2026-11-14; the rule
    // at RulerComb::mark_frames): every mark is painted at its own time's
    // exact place at its exact coverage, so no mark rounds against the
    // screen and a pan moves every one by the same real amount — marks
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
    // eight parts, save the coarsest rung's fallback at an absurd zoom-out;
    // the label's width is the system's face's at the system's font scale,
    // which only a scale far past stock brings near a step),
    // so one step each side is all there is.
    // ONE MAJOR'S LABEL at its major's exact place `mark_x` (device px
    // from the waveform's first column, RulerComb::mark_x) and its step
    // time `step_ms`, CENTERED ON THE MAJOR'S EXACT PLACE (architect
    // 2026-11-15, the no-grid arc: the digits stand with their time): the
    // run's pen is
    // the place less half the run's own width, a real x, no half rounded
    // and no column asked, so the number is centered on its major's place
    // and moves with it by the same real amount;
    // text_shape's placement is untouched. The label's TIME is the exact
    // step time. Each painted run's ADVANCE BOX, [x, x + width), window x,
    // joins `runs` (the pass's kept scratch, ruler_runs_), the dots'
    // clearance below reading every one.
    std::vector<std::pair<double, double>>& runs = ruler_runs_;
    runs.clear();
    const auto paint_major_label = [&](double mark_x, double step_ms) {
        // step_ms is INTEGRAL BY CONSTRUCTION (k * step, both int64, the
        // product exact in double at any ruler magnitude), so this is a
        // representation change, not a rounding: llrint reads the integer
        // back and can never meet a tie. (nearbyint is the rule where a
        // fraction is actually rounded; the trim chain's displayed_trim_ms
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
        runs.emplace_back(x, x + run.width_px);
    };
    // THE WALK'S CLIP: the waveform's columns [0, wave_w) over the ruler's
    // strip, so a mark past the last column carries nothing beside wave_w.
    cairo_save(cr);
    cairo_rectangle(cr, cx, lane.y, wave_w, ruler_bottom - lane.y);
    cairo_clip(cr);
    // THE WALK'S STEPS: from first_step through ONE STEP PAST THE END (the
    // clip rule above): the major right of the last column is walked for
    // its label, and its minors for their dots where they reach the columns.
    const auto step_walked = [&](int64_t k) {
        return static_cast<double>(k) * static_cast<double>(step) <=
               end_ms + static_cast<double>(step);
    };
    // THE LABELS, EVERY WALKED MAJOR'S, BEFORE ANY DOT: a label paints
    // whether or not its major is on the lane (the walk's start above), the
    // clip cutting it, and every painted run is known before the first dot
    // asks its clearance. Cairo's pass whole, ahead of the stamp's (its
    // contract: no cairo drawing between its shapes).
    for (int64_t k = first_step; step_walked(k); ++k)
        paint_major_label(
            comb.mark_x(k, 0),
            static_cast<double>(k) * static_cast<double>(step));
    // THE DOTS, THROUGH THE COVERAGE STAMP (architect 2026-11-14: stamped
    // directly at exact coverage, no cairo path per mark — the ruling at
    // CoverageStampPass, cool_edit_paint.h; the dots architect 2026-12-03,
    // render.h's kRulerDotU): at each MINOR's exact place (i = 1 .. 7; none
    // at the major, i = 0, where the number stands), ONE ROUND BOX 4 U
    // across, every corner's radius half of it — a disc, its center on the
    // place and on THE STRIP'S CENTER ROW — in `ruler_dot` over the lane's
    // ground, each pixel at its exact coverage, cut at the canvas's columns
    // by the walk's clip. NONE UNDER A NUMBER: a dot stands only where its
    // whole disc keeps the clearance (ruler_dot_clear_px, the slider's own
    // space round its handle) from EVERY painted run's advance box — a test
    // over the few runs of one walk.
    {
        const GuiColor ink = palette().ruler_dot;
        const double d  = static_cast<double>(ruler_dot_px());
        const double r  = d / 2.0;
        const double gap = static_cast<double>(ruler_dot_clear_px());
        const double y0 = static_cast<double>(lane.y) +
                          (static_cast<double>(lane.h) - d) / 2.0;
        const RoundBoxRadii disc{r, r, r, r};
        const auto clear_of_numbers = [&](double x) {
            for (const std::pair<double, double>& run : runs)
                if (x + r + gap > run.first && x - r - gap < run.second)
                    return false;
            return true;
        };
        CoverageStampPass dots;
        dots.begin(cr);
        for (int64_t k = first_step; step_walked(k); ++k) {
            for (int i = 1; i < kRulerMinorsPerStep; ++i) {
                const double x = static_cast<double>(cx) + comb.mark_x(k, i);
                if (!clear_of_numbers(x)) continue;
                dots.round_box(x - r, y0, x + r, y0 + d, disc, ink);
            }
        }
        dots.end();
    }
    cairo_restore(cr);

    // -- THE BARS IN THE LANE: THE HOVER'S, THE TRIM'S STEMS, THE PLAYHEAD'S --
    //
    // THE PLAYHEAD IS THE SLIDER'S HANDLE, ONE BAR (architect 2026-12-03;
    // render.h's THE PLAYHEAD IS THE SLIDER'S HANDLE, the geometry): its lane
    // part HERE, a square box of the coverage stamp on the real interval
    // [x − t / 2, x + t / 2] (waveform_line_span's, t waveform_line_px) from
    // the lane's top to the lane's foot (its top square at the lane's top,
    // architect 2026-12-06), so it meets the
    // line render_playhead draws down the waveform on the lane's last row's
    // bottom edge at the same real x edges. Painted IN THIS PASS, over the
    // ruler's numbers and stop dots and BEFORE THE FLAG BLIT (on_redraw's
    // paint order), so every flag stands over it: no cut, no ring. Cut to the
    // canvas's columns [0, wave_w) as every mark of the lane is (the
    // half-head rule: a playhead just past an edge shows the bar's nearer
    // part there). In `playhead_handle` (colorOnSurface), flat: NO HOVER ON
    // THE BAR (architect 2026-11-21, of the head it is: "very hard to see
    // ... very hard to stably trigger"). THE WHOLE BAR IS THE RESTING
    // CURSOR'S: the history view, the render player and the audition reach
    // it through this one block; the scanner and the zoom anchor's stem are
    // lines in the waveform alone (paint_scanner, the anchor's pass).
    // NO BAR WHERE THE PLAYHEAD RESTS ON A FLAG, selected or not, enabled or
    // disabled (architect 2026-12-03, of the tip above a flag: "the tip
    // looks clipped and odd if i select a marker, then click it again to
    // unselect it"): the flag cache's flags under the playhead as its last
    // rebuild laid them out (FlagCache::fp_playhead_flags; app_state.h's
    // playhead_rests_on_flag, judged as painted), the very flags this frame
    // blits, so no bar's tip stands over a flag; that rebuild declares the
    // bar's box where the set changes (maybe_rebuild_flag_cache's tail).
    // With no bar there is no grab (publish_handle below): a press on the
    // flag is the marker's, one in the ruler's strip places the playhead as
    // any ruler tap does.
    // THE TRIM FLAGS' STEMS (render.h's THE TRIM'S TWO FLAGS' THE STEMS;
    // architect 2026-12-04): each standing flag's stem in the flags' strip,
    // from the ruler's strip's foot to the lane's foot, square, in its
    // flag's fill as painted, painted AFTER THE HOVER'S BAR, which lies
    // under it as the hover line lies under the stem in the waveform
    // (architect 2026-12-05), and before the playhead's bar, which stands
    // over it, the flag blit over all; none where the playhead's line
    // stands on its place (trim_flag_playhead_rests: the bar, or the
    // selected flag's fill under it, is the stem there), and Begin's none
    // where End's is drawn on its exact place (yield_coincident_trim_stems).
    // RESTING ON A SELECTED TRIM FLAG (trim_flag_under_playhead, by its
    // landing frame, its edge at rest; AppState::trim_flag_selected's THE
    // STEM), no marker
    // flag under it, THE BAR STANDS IN THE FLAGS' STRIP ALONE, from the
    // ruler's strip's foot — the trim flag's — to the lane's foot, its top
    // square, IN THE TRIM FLAG'S FILL AS PAINTED (trim_stem_word), so the
    // flag, the bar and the line down the waveform are one stem; it has no
    // grab, the flag over the ruler's strip taking the press. Resting on an
    // unselected trim flag the bar stands whole, the flag over its part in
    // the ruler's strip. A marker flag under the playhead keeps its rule
    // (no bar) beside a trim flag on the same place.
    //
    // THE HOVER'S BAR (architect 2026-11-21, of the mark it is: "same color
    // as the hover stem. for symmetry"; the bar 2026-12-03; render.h's
    // render_hover_line, the rule): THE SAME SHAPE AT THE HOVER LINE'S
    // EXACT PLACE, THE LINE'S LAYER (architect 2026-12-05): the palette's
    // `hover_line` at the row's `hover_line_percent` over what stands here
    // (CoverageStampPass::round_box's LAYER: the lane's ground, the dots
    // and digits, each laid before it in this run under the same clip, so
    // the layer never lies over itself), where a tap there would place the
    // playhead (hover_handle_x: none over the main page's waveform's lower
    // half, none with the barrel held, none over a marker, none where the
    // place is the playhead's own), THE LANE'S FIRST BAR, the trim's stems'
    // part and the playhead's bar over it (architect 2026-12-05). A trim
    // stem on its exact place does not put it out: the stem's part stands
    // in the flags' strip alone and leaves the bar's part in the ruler's
    // strip uncovered, as the running scanner, with no part in the lane,
    // leaves the bar of the line it hides (render.h's render_hover_line,
    // ITS ORDER). Its cull and its record are lane_handle_box's at its
    // containing column (record_hover_handle, above).
    {
        const std::optional<double> hover_x = hover_handle_x();
        const GuiRect hover_box =
            hover_x ? lane_handle_box(containing_pixel(*hover_x))
                    : GuiRect{0, 0, 0, 0};
        // The playhead's column (playhead_pixel_x on the plate basis and its
        // lattice origin: the cull's, the grab's and the damage box's) and
        // its exact place (playhead_exact_x on the same), where the bar is
        // painted — WHILE THE LINE RIDES THE MAP'S BLEND the column its shown
        // place stands within half a px of (playhead_rides_map_blend, the
        // line's own cull's rule, paint_playheads; canvas_scroll.h's THE MAP'S
        // BLEND: no grab is taken from it, a contact landing the blend as the
        // catch, and the tick damages the lanes while it moves).
        const double x = playhead_exact_x(
            app, static_cast<int64_t>(basis.vp_start), basis.spp,
            basis.lattice_origin);
        const int col =
            playhead_rides_map_blend(app)
                ? static_cast<int>(std::nearbyint(x))
                : playhead_pixel_x(app, static_cast<int64_t>(basis.vp_start),
                                   basis.spp, basis.lattice_origin);
        const bool bar_stands = flag_cache.fp_playhead_flags.empty();
        const GuiRect bar_box =
            bar_stands ? lane_handle_box(col) : GuiRect{0, 0, 0, 0};
        const int lane_foot = top_marker_row_area(app).y +
                              top_marker_row_area(app).h;
        // THE BAR'S ROWS AND HALF ITS WIDTH (the block's head): from the
        // lane's top, its corners square; one shape for the playhead's bar
        // and the hover's (paint_bar below).
        const double top  = static_cast<double>(lane.y);
        const double half = static_cast<double>(waveform_line_px()) / 2.0;
        const bool hover_paints = hover_box.w > 0 && hover_box.h > 0;
        const bool bar_paints   = bar_box.w > 0 && bar_box.h > 0;
        // THE BAR UNDER A SELECTED TRIM FLAG (the block's head): its part in
        // the flags' strip alone, in the flag's fill as painted.
        const bool bar_whole = bar_paints && !trim_stem;
        // THE TRIM FLAGS' STEMS IN THE FLAGS' STRIP (the block's head): each
        // standing flag's whose place the playhead's line does not stand on
        // (trim_flag_playhead_rests: there the bar, or the flag's own fill
        // under a selected one, is the stem), and whose line reaches the
        // canvas's columns; Begin's not where End's is drawn on its exact
        // place (yield_coincident_trim_stems).
        const double stem_half = static_cast<double>(waveform_line_px()) / 2.0;
        std::array<bool, 2> stem_paints{};
        for (int slot = 0; slot < 2; ++slot) {
            const TrimFlagLaid& f = trim_flags.flag[static_cast<std::size_t>(slot)];
            stem_paints[static_cast<std::size_t>(slot)] =
                f.stands &&
                !trim_flag_playhead_rests(
                    app, audio,
                    slot == 1 ? GuiTrimFlag::End : GuiTrimFlag::Begin) &&
                !waveform_line_span(cx, wave_w,
                                    f.place - static_cast<double>(cx))
                     .empty();
        }
        yield_coincident_trim_stems(trim_flags, stem_paints);
        const bool stems_paint = stem_paints[0] || stem_paints[1];
        if (hover_paints || bar_paints || stems_paint) {
            cairo_save(cr);
            cairo_rectangle(cr, cx, lane.y, wave_w, lane_foot - lane.y);
            cairo_clip(cr);
            CoverageStampPass pass;
            pass.begin(cr);
            const auto paint_bar = [&](double at, const GuiColor& tone,
                                       int percent) {
                if (waveform_line_span(cx, wave_w, at).empty()) return;
                const double X = static_cast<double>(cx) + at;
                pass.round_box(X - half, top, X + half,
                               static_cast<double>(lane_foot),
                               RoundBoxRadii{}, tone, percent);
            };
            if (hover_paints)
                paint_bar(*hover_x, palette().hover_line,
                          canvas_tones().hover_line_percent);
            for (int slot = 0; slot < 2; ++slot) {
                if (!stem_paints[static_cast<std::size_t>(slot)]) continue;
                const TrimFlagLaid& f =
                    trim_flags.flag[static_cast<std::size_t>(slot)];
                pass.round_box(f.place - stem_half,
                               static_cast<double>(ruler_bottom),
                               f.place + stem_half,
                               static_cast<double>(lane_foot),
                               RoundBoxRadii{},
                               hex(f.tone_word & 0xFFFFFFu));
            }
            if (bar_whole) paint_bar(x, palette().playhead_handle, 100);
            if (bar_paints && trim_stem &&
                !waveform_line_span(cx, wave_w, x).empty()) {
                const double X = static_cast<double>(cx) + x;
                pass.round_box(X - half, static_cast<double>(ruler_bottom),
                               X + half, static_cast<double>(lane_foot),
                               RoundBoxRadii{},
                               hex(*trim_stem & 0xFFFFFFu));
            }
            pass.end();
            cairo_restore(cr);
        }
        record_hover_handle(hover_x, hover_box);
        // THE BAR AS PAINTED IN THE RULER'S STRIP, published for its grab
        // (architect 2026-10-09, the head drag, carried to the bar
        // 2026-12-03; AppState::playhead_handle_hit; point_on_playhead_handle,
        // input_pointer.cpp, widens it by the grab): the bar's real interval
        // cut to the canvas's columns as the clip above cuts it, over the
        // bar's rows of the ruler strip, published by the pass's rule
        // (publish_handle, the pass's head); none where no bar paints.
        GuiRectF grab{0.0, 0.0, 0.0, 0.0};
        if (bar_whole) {
            const double x0 = std::max(0.0, x - half);
            const double x1 = std::min(static_cast<double>(wave_w), x + half);
            const double y1 = static_cast<double>(ruler_bottom);
            if (x1 > x0 && y1 > top)
                grab = GuiRectF{static_cast<double>(cx) + x0, top, x1 - x0,
                                y1 - top};
        }
        publish_handle(grab);
    }

    // THE TRIM'S TWO FLAGS (render.h's THE TRIM'S TWO FLAGS), OVER the
    // ruler's numbers, its dots and both bars — the playhead's bar stands
    // behind every flag — cut to the canvas's columns; published as painted
    // (publish_trim_flags, the pass's head).
    paint_trim_flags(cr, trim_flags, lane, cx, wave_w);
    publish_trim_flags(trim_flags, lane, cx, wave_w);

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
    //      user-driven and take path 2, and so do PLAYBACK'S CAMERAS
    //      (2026-09-02) — the launch's centering and the follow scroll's
    //      frames (the playhead line is drawn onto that very frame, so the
    //      move cannot wait a publish — Viewport::center_off_screen_launch,
    //      follow_scanner).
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
    // gaps show that ground, the canvas having that one painter. AT REST ONE
    // PASS DIMS THE PLATE, IN TARGET VIEW: the trim's scrim, the waveform's
    // audio outside the trim (paint_trim_scrim, architect 2026-12-03), a
    // switch this record takes in its own shading, the ground under it
    // undimmed (architect 2026-12-04), under every line; WHILE A SWEEP'S
    // POINTER IS DOWN the sweep highlight lays its state layer over its span,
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
//     anchor stem stands where this line stood when the zoom starts.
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

// THE HOVER'S BAR'S PLACE (the declaration): the line's own place where it
// is a tap's that would place the playhead, none with the barrel held, no
// line, the pen over the main page's waveform's lower half (architect
// 2026-11-24), by the press's own half test (waveform_lower_half, render.h)
// on the pen's containing pixel, the row the press reads (GuiPointerPlace's
// invariant), or THE PLACE THE PLAYHEAD'S OWN: the tap's landing and the
// cursor are one frame through one expression on one basis and so one
// double (paint_playheads' THE COINCIDENT LINES), and there the hover draws
// nothing — under the bar it would show nothing, and where the playhead
// rests on a flag, with no bar of its own, it would stand alone above that
// flag. A Tap place below
// the waveform does not exist, so the test needs no foot.
std::optional<double> GuiPaintHandler::hover_handle_x() const {
    if (app.hover_line.place != AppState::HoverLine::Place::Tap)
        return std::nullopt;
    if (!app.history_mode.active &&
        waveform_lower_half(waveform_area(app), app.last_mouse_y))
        return std::nullopt;
    const std::optional<double> x = hover_line_x();
    if (!x) return std::nullopt;
    const PlateViewportBasis basis = plate_viewport_basis();
    if (*x == playhead_exact_x(app, wf_cache.fp_vp_start, basis.spp,
                               basis.lattice_origin))
        return std::nullopt;
    return x;
}

// -- THE MARKER'S FACE AS PAINTED (the contracts at the declarations,
//    paint_handler.h; the rule at AppState::FaceFades' THE MARKER'S FACE;
//    architect 2026-11-21) ---------------------------------------------------

// THE LANE'S HOVER FOR A PASS: the table of the marker faces that are not
// at rest — every record's stored Hover weight, and the hovered marker's
// look at once where it has no record (a face's two answers,
// AppState::FaceFades) — and a lookup over it; every other cue 0. A few
// entries: the hovered marker and those still fading out. And THE HELD
// FLAG, its key and its hold as stored.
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
    // THE HELD FLAG (AppState::FaceFades' THE HELD FLAG), at once.
    if (!h.held.none()) {
        out.held_key = h.held.cue_key();
        out.held     = h.held_look;
    }
    // THE CORNERS' MORPHS (render.h's FlagCornerMorphs), read and started
    // by the pass.
    out.corners = &app.flag_corners;
    // THE ENTERS, EXITS AND RESIZES (render.h's FlagWidthMotions), read,
    // started and laid out by the pass, and the two drags that rewrite a
    // label at every motion — the value drag and the tempo drag, its
    // governor's — which hold every label change at once (A RESIZE).
    out.widths            = &app.flag_widths;
    out.values_under_hand = app.value_drag.active || app.tempo_drag.active;
    if (!lane_hover_weights_.empty())
        out.weight_of = [this](const CueKey& k) {
            for (const std::pair<CueKey, double>& e : lane_hover_weights_)
                if (e.first == k) return e.second;
            return 0.0;
        };
    return out;
}

// THE CUES' REST IN ONE WALK OF THE RECORDS (the declaration): no record,
// no hovered marker, no held flag, no laid-out flag painted lit, held or
// short of whole, no flag's corners in motion and no flag entering,
// exiting or resizing.
bool GuiPaintHandler::lane_cues_rest() const {
    const AppState::FaceFades& h = app.face_fades;
    return h.records.empty() && h.hovered.none() && h.held.none() &&
           cue_pass_hovered_cues() == 0 && cue_pass_held_cues() == 0 &&
           cue_pass_partial_cues() == 0 &&
           app.flag_corners.records.empty() && app.flag_widths.rest();
}

// THE PLAYHEAD'S LINE WHERE ITS FLAG'S WEIGHT MOVED (architect 2026-12-03:
// the line under a selected flag is its stem in its fill as painted,
// stem_tone_word): where the last hover walk's changed keys
// (cue_pass_hover_changed, render.h: the selected flags under the playhead)
// hold the stem record's flag, the line's cells are damaged whole
// (playhead_line_damage_rect), so the frame that repaints that flag's fill
// draws the line's too.
void GuiPaintHandler::damage_hover_changed_stem() {
    if (!app.marker_stem) return;
    const std::vector<CueKey>& keys = cue_pass_hover_changed();
    if (std::find(keys.begin(), keys.end(), app.marker_stem->key) ==
        keys.end())
        return;
    const GuiRect r = playhead_line_damage_rect();
    if (r.w > 0 && r.h > 0) gui.invalidate_region(r.x, r.y, r.w, r.h);
}

// THE CLOCK'S COMPARE: the flags on a standing layout only (the cache's
// record, FlagCache::layout_stands), damage alone — but a changed flag with
// no pixel on the waveform's columns, whose weight it retires
// (cue_hover_regions) — and the playhead's line where it is the stem of one
// of them.
void GuiPaintHandler::damage_lane_hovers() {
    if (lane_cues_rest() || flag_cache.surface == nullptr ||
        !flag_cache.layout_stands)
        return;
    const CueLaneHover hover = cue_hover_of();
    std::vector<GuiRect>& rects = flag_cache.hover_damage_scratch;
    rects.clear();
    cue_pass_hover_damage(hover, rects);
    for (const GuiRect& r : rects)
        gui.invalidate_region(r.x, r.y, r.w, r.h);
    damage_hover_changed_stem();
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
    // THE STASH THIS LAYOUT PUBLISHED takes the repainted corners (the
    // contract at cue_pass_sync_hover): the staged pair while it waits for
    // the promote at this frame's top (on_redraw), else the promoted one.
    std::vector<FlagHitRect>& hit_rects = app.flag_stash_staged
                                              ? app.staged_flag_hit_rects
                                              : app.flag_hit_rects;
    cue_pass_sync_hover(flag_cache.surface, flag_cache.origin_y, hover,
                        hit_rects, rects);
    for (const GuiRect& r : rects)
        gui.invalidate_region(r.x, r.y, r.w, r.h);
    damage_hover_changed_stem();
}

// -- THE TRIM'S TWO FLAGS (the contracts at the declarations,
//    paint_handler.h; the picture at render.h's THE TRIM'S TWO FLAGS) -------

TrimFlagsLayout GuiPaintHandler::trim_flags_now() const {
    if (!trim_flags_stand(app, audio)) return TrimFlagsLayout{};
    const TrimFlagPlaces places = trim_flag_places(app, audio);
    if (!places.valid) return TrimFlagsLayout{};
    const GuiRect strip = top_ruler_row_area(app);
    if (strip.w <= 0 || strip.h <= 0) return TrimFlagsLayout{};
    using FaceFades = AppState::FaceFades;
    const FaceFades& h = app.face_fades;
    std::array<TrimFlagState, 2> state{};
    for (const GuiTrimFlag f : {GuiTrimFlag::Begin, GuiTrimFlag::End}) {
        TrimFlagState& s = state[static_cast<std::size_t>(trim_flag_slot(f))];
        const FaceFades::Face face = FaceFades::Face::marker(trim_flag_key(f));
        s.selected = app.trim_flag_selected == f;
        // THE FACE'S TWO ANSWERS (AppState::FaceFades): its record's stored
        // Hover weight, else its look at once — Hover where it is the
        // hovered face.
        if (const FaceFades::Record* r = h.find(face))
            s.hover = r->mix[FaceLook::Hover];
        else
            s.hover = h.hovered == face ? 1.0 : 0.0;
        s.hold = h.held == face ? h.held_look : FlagHold::None;
        // A MORPH'S VALUE where one runs on its key (seat_trim_flag_corners).
        for (const FlagCornerMorphs::Record& r : app.flag_corners.records)
            if (r.key == trim_flag_key(f)) {
                s.corner = r.spring.value;
                break;
            }
    }
    return lay_trim_flags(places.begin, places.end, strip, state);
}

// THE TRIM FLAGS' CORNERS' MORPHS (architect 2026-12-04, his rule for
// motion, the planner's reading by symmetry with the markers' flags;
// render.h's FlagCornerMorphs, the rule, and THE TRIM'S TWO FLAGS): a record
// keyed trim_flag_key, in the one record set, started where a standing
// flag's state's radius (trim_flag_state_corner, held to its strip) differs
// from the radius the layout last declared laid it at
// (trim_flags_declared_, the comparator's own last layout — the pass
// before), turned around from where it stands where one runs, landed at
// once under "Remove animations", none while the corners' seat stands (a
// switch of tab or view, a load, the lane's seat) or past the capacity. So
// a press and its lift morph (8 U against the 10 U the strip holds rest and
// selection to) and a selection alone does not. MATERIAL, read in the pages
// in hand: Sliders, "The handle changes shape to indicate when it's
// pressed"; Shape morph, "Shape morphing uses the expressive motion scheme
// by default", the theme's scheme the Standard one by his word of
// 2026-12-04 (apk/res/values/hover.xml's Base.Theme.Warptempo). Stepped
// with every record (GuiInputHandler::
// step_flag_corners), dropped once at rest (settle_flag_corners). Run at the
// head of the comparator (damage_trim_flags), before it lays the flags.
void GuiPaintHandler::seat_trim_flag_corners() {
    if (!trim_flags_stand(app, audio)) return;
    const GuiRect strip = top_ruler_row_area(app);
    if (strip.w <= 0 || strip.h <= 0) return;
    const double h = static_cast<double>(strip.h);
    FlagCornerMorphs& m = app.flag_corners;
    const bool animate = gui_animators_enabled();
    using FaceFades = AppState::FaceFades;
    const FaceFades& faces = app.face_fades;
    for (const GuiTrimFlag f : {GuiTrimFlag::Begin, GuiTrimFlag::End}) {
        const std::size_t slot = static_cast<std::size_t>(trim_flag_slot(f));
        const CueKey key = trim_flag_key(f);
        const FaceFades::Face face = FaceFades::Face::marker(key);
        TrimFlagState st;
        st.selected = app.trim_flag_selected == f;
        st.hold = faces.held == face ? faces.held_look : FlagHold::None;
        const double target = trim_flag_state_corner(st, h);
        if (FlagCornerMorphs::Record* r = m.find(key)) {
            GuiSpring& sp = r->spring;
            const double end = sp.pending ? sp.pending_position
                                          : sp.final_position;
            if (!animate)
                sp.land(target);
            else if (end != target)
                sp.animate_to(target, sp.value,
                              FlagCornerMorphs::kFlagCornerMinVisiblePx);
            continue;
        }
        if (m.seat || !animate) continue;
        const TrimFlagLaid& was = trim_flags_declared_.flag[slot];
        if (!was.stands || was.corner == target) continue;
        if (m.records.size() >= FlagCornerMorphs::kCapacity) continue;
        FlagCornerMorphs::Record rec;
        rec.key = key;
        rec.spring.animate_to(target, was.corner,
                              FlagCornerMorphs::kFlagCornerMinVisiblePx);
        m.records.push_back(rec);
    }
}

std::optional<uint32_t> GuiPaintHandler::trim_stem_word(
        const TrimFlagsLayout& layout) const {
    const GuiTrimFlag f = trim_flag_under_playhead(app, audio);
    if (f == GuiTrimFlag::None) return std::nullopt;
    const TrimFlagLaid& laid =
        layout.flag[static_cast<std::size_t>(trim_flag_slot(f))];
    if (!laid.stands) return std::nullopt;
    return laid.tone_word;
}

void GuiPaintHandler::damage_trim_flags() {
    seat_trim_flag_corners();
    const TrimFlagsLayout now = trim_flags_now();
    const std::optional<uint32_t> stem = trim_stem_word(now);
    const GuiRect strip = top_ruler_row_area(app);
    const GuiRect area  = waveform_area(app);
    const double stem_half = static_cast<double>(waveform_line_px()) / 2.0;
    for (std::size_t i = 0; i < now.flag.size(); ++i) {
        const TrimFlagLaid& was = trim_flags_declared_.flag[i];
        const TrimFlagLaid& is  = now.flag[i];
        if (trim_flags_paint_alike(was, is)) continue;
        for (const TrimFlagLaid* f : {&was, &is}) {
            if (!f->stands) continue;
            const GuiRect r = hull(GuiRectF{
                f->box_x0, static_cast<double>(strip.y),
                f->box_x1 - f->box_x0, static_cast<double>(strip.h)});
            if (r.w > 0 && r.h > 0) gui.invalidate_region(r.x, r.y, r.w, r.h);
            // ITS STEM (render.h's THE TRIM'S TWO FLAGS, THE STEMS): the
            // line's cells at the flag's place, from the ruler's strip's
            // foot down the waveform — its place and its tone are the flag's.
            const double stem_y0 = static_cast<double>(strip.y + strip.h);
            const GuiRect stem = hull(GuiRectF{
                f->place - stem_half, stem_y0, 2.0 * stem_half,
                static_cast<double>(area.y + area.h) - stem_y0});
            if (stem.w > 0 && stem.h > 0)
                gui.invalidate_region(stem.x, stem.y, stem.w, stem.h);
        }
    }
    // A RUNNING CORNER MORPH INVITES THE NEXT FRAME (seat_trim_flag_corners):
    // its flag's box over the ruler's strip, whose frame steps the record
    // and, at this comparator's pre-paint run, declares what it moved.
    for (std::size_t i = 0; i < now.flag.size(); ++i) {
        const TrimFlagLaid& is = now.flag[i];
        if (!is.stands) continue;
        const FlagCornerMorphs::Record* r = nullptr;
        for (const FlagCornerMorphs::Record& rec : app.flag_corners.records)
            if (rec.key == trim_flag_key(i == 1 ? GuiTrimFlag::End
                                                : GuiTrimFlag::Begin))
                r = &rec;
        if (r == nullptr || !r->spring.running) continue;
        const GuiRect box = hull(GuiRectF{
            is.box_x0, static_cast<double>(strip.y), is.box_x1 - is.box_x0,
            static_cast<double>(strip.h)});
        if (box.w > 0 && box.h > 0)
            gui.invalidate_region(box.x, box.y, box.w, box.h);
    }
    if (stem != trim_stem_declared_) {
        const GuiRect line = playhead_line_damage_rect();
        if (line.w > 0 && line.h > 0)
            gui.invalidate_region(line.x, line.y, line.w, line.h);
        const PlateViewportBasis basis = plate_viewport_basis();
        const GuiRect bar = lane_handle_box(playhead_pixel_x(
            app, static_cast<int64_t>(basis.vp_start), basis.spp,
            basis.lattice_origin));
        if (bar.w > 0 && bar.h > 0)
            gui.invalidate_region(bar.x, bar.y, bar.w, bar.h);
    }
    trim_flags_declared_ = now;
    trim_stem_declared_  = stem;
}

// THE BAR'S BOX IN THE LANE (the declaration): paint_ruler_row's bars'
// block's own numbers — the live lane and area, the plate's published width
// the walk reads.
GuiRect GuiPaintHandler::lane_handle_box(int col) const {
    const GuiRect ruler  = top_ruler_row_area(app);
    const GuiRect flags  = top_marker_row_area(app);
    const GuiRect area   = waveform_area(app);
    if (ruler.w <= 0 || ruler.h <= 0 || area.w <= 0) return GuiRect{0, 0, 0, 0};
    const int wave_w = wf_cache.fp_area_w > 0 ? wf_cache.fp_area_w : area.w;
    const int reach = handle_paint_reach_px();
    const int y0 = ruler.y;
    const int y1 = flags.y + flags.h;
    const int x0 = std::max(area.x, area.x + col - reach);
    const int x1 = std::min(area.x + wave_w, area.x + col + reach);
    if (x1 <= x0 || y1 <= y0) return GuiRect{0, 0, 0, 0};
    return GuiRect{x0, y0, x1 - x0, y1 - y0};
}

// -- GuiPaintHandler::phase_reset_overlay_band / its band pass ------------

// Resolves the band shown ahead of the focused phase reset marker: from the
// marker's own place to where the reset's SEED GRAIN ends, in target time.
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
//   LEFT EDGE  = the marker's exact place, the authored event (where it
//                stands against the flag and the stem: render.h's THE
//                PHASE-RESET LEAD-IN BAND);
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
// band's box where it stood and where it stands
// (paint_phase_reset_lead_in_band's DAMAGE). A hop snap under any of them
// rides that damage.
//
// THE GEOMETRY AND VISIBILITY OWNER, kept SEPARATE from its consumers
// (paint_phase_reset_lead_in_band, and the flag rebuild's tail through
// phase_reset_band_box) rather than folded into one. It carries every
// visibility gate — view, focus, the multi-select suppression, the eligible-marker
// resolve, the sub-pixel and offscreen refusals — plus the clipped span, and
// Selection::phase_overlay_subject MIRRORS its selection-state gates — MINUS the
// geometry ones, which are not selection state — to decide whether a restore's
// sanitize changed the subject and whether Space auditions the lead-in. One
// rule, so it stays one function; that mirror's own reader inventory lives at
// its declaration in selection.h. The band is the overlay's whole visual
// (architect 2026-12-03, render.h's THE PHASE-RESET LEAD-IN BAND).
//
// Painted in T+P ALONE, never in S+P, and this is a
// phase-reset-only surface with no warp sibling (naming-symmetry asymmetry,
// recorded here per CLAUDE.md). The seed grain is an OUTPUT-domain extent —
// the engine's window, on the engine's output lattice — so target time is
// where it is a fixed picture; source view would show a map-dependent,
// varying width, misrepresenting it. And S+P is the ROUGH-PLACEMENT view
// (architect 2026-10-12: "the purpose of the overlay is
// fine-tuning", which T+P alone does): S+P's drop takes the lead-in but
// paints no band, and its drag rides none.
// A seed grain is a phase-reset-only concept, so there is nothing on the
// warp axis to mirror.
GuiPaintHandler::PhaseResetOverlayBand
GuiPaintHandler::phase_reset_overlay_band(const GuiRect& area,
                                          bool view_gates) const {
    PhaseResetOverlayBand out;
    // Visibility: always-on for the focused enabled marker while the global
    // W/P mode is on P, in target view; never source view. Everything
    // downstream is domain-agnostic.
    if (app.active_markers_view != 'P') return out;
    if (app.active_audio_view != 'T') return out;
    if (area.w <= 0 || area.h <= 0) return out;
    // THE HISTORY VIEW SUPPRESSES THE BAND (architect 2026-08-05). The view
    // paints the DELTA and no live marker surface at all — the lane's flags and
    // the stem record go through the lane's own producer ("the history mode owns the
    // lane whole", waveform_cache.cpp) — and this band is live-store display
    // exactly as they are: what triggers it is app.last_selected_marker, the
    // LIVE focus, which the mode neither reads nor clears, so the view opened
    // with a phase reset focused in P + target would leave the band painting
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
    // so the overlay's appear/disappear rides their flag rebuild's band
    // damage, paint_phase_reset_lead_in_band's DAMAGE.)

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
        // ITS FLAG'S KEY (lead_in_band_shown reads its motion by it).
        out.key = CueKey{marker_lane_listing(app), marker.time_frame,
                         cue_rank_on_frame(markers, idx)};
        // Skip a disabled focused reset — a disabled phase reset paints no
        // overlay, reading its `disabled` bool directly (phase resets carry no
        // labels).
        if (marker.disabled) return out;

        // Map selection: the DISPLAYED paint basis (displayed_or_live_target_map
        // — the SAME map the flags, drag overlay and riding playhead read,
        // falling back to the live cache when cold), so the overlay stays locked
        // to the reset it annotates even inside a worker publish window where the
        // displayed map lags the live cache. No map means identity (matching the
        // flag renderer's fallback). We are already known to be in target view.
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
    // marker's paint sample, which is the flag renderer's own placement, the
    // right from the grain end, which is the lattice point the header
    // derives — so the far edge sits on screen where its lattice point sits
    // in samples: it stands still while the reset is nudged inside one hop
    // cell and snaps a whole hop at the boundary, which is what the header's
    // "STANDS STILL" sentence promises. The band is painted, and gated, at
    // the two values' exact places (displayed_x_at, below; architect
    // 2026-11-14; the gates 2026-11-15).
    const double right_ms = ms + static_cast<double>(width_samples);
    // THE EXACT PLACES the band is painted at (displayed_x_at,
    // warp_frame_map_view.h) — AND ITS GATES' (architect 2026-11-15, the
    // no-grid arc: the band shows iff its real span meets the area; no
    // column is asked).
    const double left_x =
        displayed_x_at(ms, vp_start, spp, basis.lattice_origin);
    const double right_x =
        displayed_x_at(right_ms, vp_start, spp, basis.lattice_origin);

    // THE DECISION ALONE where the caller gates the places it shows
    // (lead_in_band_shown: the gates below then judge the shown band).
    if (!view_gates) {
        out.valid    = true;
        out.left_x   = left_x;
        out.right_x  = right_x;
        out.left_ms  = ms;
        out.right_ms = right_ms;
        return out;
    }
    // Too-zoomed-out: an extent under one px wide paints nothing at all: no
    // sliver, no clamped minimum.
    if (right_x - left_x < 1.0) return out;

    // THE BAND'S REAL SPAN is [left_x, right_x) — from the reset's exact
    // place to the grain end's (phase_reset_band_box) — and the band shows
    // whenever any of it lies inside the area's columns [0, area.w), cut at
    // the edges, even where the reset's own place is off-screen left (the
    // tail can be visible while the reset is not).
    if (!(right_x > 0.0) || !(left_x < static_cast<double>(area.w)))
        return out;

    out.valid    = true;
    out.left_x   = left_x;
    out.right_x  = right_x;
    out.left_ms  = ms;
    out.right_ms = right_ms;
    return out;
}

// THE BAND AS SHOWN — contract at the declaration (paint_handler.h); the
// rule at render.h's THE PHASE-RESET LEAD-IN BAND, ITS MOTION. The decided
// band's two places in the displayed domain, moved together onto its
// flag's shown place where a Move carries the flag, and sized by its flag's
// share out of the reset's place toward the grain's end — an enter's (its
// key asked and not yet started: 0), else the lane's where the incoming
// listing is the flag's — HELD TO ITS EXTENT where the spring overshoots
// (the share at most 1), so the band never stands past its full onset; with
// no band decided, the band as last painted collapsing from the width it
// was painted at, on its flag's exit or on the lane's outgoing share — BUT
// ONLY UNDER THE MAP IT WAS PAINTED UNDER (its record's `map_hash`): its far
// edge, the seed grain's end, is an output-domain lattice point with no
// authored frame to carry through another map, so a band painted under a
// map a restore has replaced leaves at once with the re-render. THE
// VIEWPORT'S GATES ARE APPLIED HERE, TO THE SHOWN PLACES, the decision read
// without them: under a px wide, or wholly off the area's columns, no
// band.
GuiPaintHandler::PhaseResetOverlayBand
GuiPaintHandler::lead_in_band_shown(const GuiRect& area, bool* moving) const {
    if (moving != nullptr) *moving = false;
    // THE DECISION BEFORE THE VIEWPORT'S GATES (which reset, its two places):
    // the gates judge the band as shown, below, so a moving flag admitted on
    // the lane by its shown place keeps its band with it.
    PhaseResetOverlayBand out =
        phase_reset_overlay_band(area, /*view_gates=*/false);
    const FlagWidthMotions& m = app.flag_widths;
    const PlateViewportBasis basis = plate_viewport_basis();
    if (!(basis.spp > 0.0)) return out;
    double left  = 0.0;
    double right = 0.0;
    double share = 1.0;
    bool   moves = false;
    if (out.valid) {
        left  = out.left_ms;
        right = out.right_ms;
        for (const FlagWidthMotions::Move& mv : m.moves) {
            if (!(mv.key == out.key)) continue;
            const double shown =
                mv.held ? displayed_frame_at_x(mv.shown_x, basis.vp_start,
                                               basis.spp, basis.lattice_origin)
                        : mv.spring.value;
            right += shown - left;
            left   = shown;
            moves  = true;
            break;
        }
        bool sized = false;
        for (const FlagWidthMotions::Enter& e : m.enters)
            if (e.key == out.key) {
                share = e.spring.value;
                sized = true;
                break;
            }
        if (!sized && m.find_ask(out.key) != nullptr) {
            share = 0.0;
            sized = true;
        }
        if (!sized && m.lane.live && m.lane.listing == out.key.listing &&
            gui_animators_enabled()) {
            share = m.lane.spring.value;
            sized = true;
        }
        moves = moves || sized;
    } else if (band_painted_.valid &&
               band_painted_.map_hash == band_map_hash()) {
        const BandPainted& p = band_painted_;
        bool sized = false;
        for (const FlagWidthMotions::Exit& e : m.exits)
            if (e.listing == p.key.listing && e.frame == p.key.frame &&
                e.spring.value > 0.0) {
                share = e.spring.value;
                sized = true;
                break;
            }
        if (!sized && m.lane.live && m.lane.outgoing != nullptr &&
            m.lane.outgoing->listing == p.key.listing) {
            share = 1.0 - m.lane.spring.value;
            sized = true;
        }
        if (!sized) return out;
        left  = p.left_ms;
        right = p.right_ms;
        moves = true;
    } else {
        return out;
    }
    share = std::clamp(share, 0.0, 1.0);
    right = left + share * (right - left);
    const double left_x =
        displayed_x_at(left, basis.vp_start, basis.spp, basis.lattice_origin);
    const double right_x =
        displayed_x_at(right, basis.vp_start, basis.spp, basis.lattice_origin);
    if (moving != nullptr) *moving = moves;
    out.valid = right_x - left_x >= 1.0 && right_x > 0.0 &&
                left_x < static_cast<double>(area.w);
    out.left_x   = left_x;
    out.right_x  = right_x;
    out.left_ms  = left;
    out.right_ms = right;
    return out;
}

uint64_t GuiPaintHandler::band_map_hash() const {
    if (app.active_audio_view != 'T' || audio.total_frames() <= 0) return 0;
    return target_view_warp_frame_map_cached(
               app, audio.sample_rate(),
               static_cast<long>(audio.total_frames()))
        .hash;
}

bool GuiPaintHandler::lead_in_band_moving() const {
    // AT REST NOTHING IS ASKED: no record of the flags' motions stands.
    if (app.flag_widths.rest() && app.flag_widths.asked.empty()) return false;
    bool moving = false;
    (void)lead_in_band_shown(waveform_area(app), &moving);
    return moving;
}

// THE LEAD-IN BAND — the phase-reset overlay's WHOLE visual (architect
// 2026-12-03, of the four one-U lines that stood here: "The concept that
// matters is the marker is here and the phase reset has full onset over
// there at a later point ... prioritize material truthfulness"; of the two
// pages drawn for it, "i like tonal band"; the rule's one statement is
// render.h's THE PHASE-RESET LEAD-IN BAND): ONE TINT RECORD
// (GuiCanvasSink::blended_rect) over the waveform's rows, both channels,
// edge to edge in height, from the reset's exact place to the seed grain
// end's (the band's left_x and right_x off the area's x, cut to the area's
// columns: phase_reset_band_box below, the one arithmetic), toward the
// palette's `lead_in_band` — the theme's text highlight — at the row's
// `lead_in_band_percent`, the highlight's own alpha (gui_theme.h says how
// both cross; CanvasScheme.java what the theme resolves them to). No
// outline and no line at either end: its left edge is the reset's exact
// place (where that stands against the flag and the stem is the rule's
// own statement), and ITS RIGHT EDGE IS WHAT MARKS
// THE FULL ONSET. Each cell an edge crosses is tinted by its coverage's
// share of the percent (the tint's own rule), so both edges stand at their
// exact places (the no-grid rule, render.h's hull).
// ITS PLACE IN THE LIST (build_canvas_list; on_redraw's paint-order
// block): right after the plate, before the trim's scrim and every line,
// so it tints the plate's ink and its ground alike inside its span, the
// scrim dims a band outside the trim with the audio it stands on, and every
// line — the hover's, the playhead's, the scanner, the zoom anchor's —
// keeps its own tone over it. It is no hit target.
// DAMAGE (architect 2026-11-16, the beats): this pass paints live at every
// list build from app state, never from a cached surface, and every change
// to its inputs misses the flag cache's fingerprint, WHOSE REBUILD'S TAIL
// DAMAGES THE BAND (maybe_rebuild_flag_cache, waveform_cache.cpp): the box
// where the last rebuild left it and the box where it now stands
// (phase_reset_band_damage below) — a reset moved by a drag's motion or a
// nudge, one added, removed, enabled or disabled, a selection that brings
// or takes the subject, each a content miss — where the miss is the
// marker-driven content alone, and the whole waveform area with every other
// field; a map change that moves the grain's end runs the full waveform
// damage beside its plate re-warp (the derivation's DAMAGE, above); a
// restore's sanitize that changed the subject adds the whole area itself
// (Selection::damage_overlay_on_subject_change, the one selection write
// that runs no rebuild) and a palette install the whole window. THE BOX
// THIS PASS DRAWS IS NOTED AGAINST THE ONE THAT REBUILD LAST COMPARED
// (note_band_drawn, FlagCache's `band_declared`): a frame that draws
// another — served between a write and the tick's rebuild, or promoting a
// changed item map — has put a box on part of the canvas no damage was
// declared for, and the next rebuild declares the whole area. A disabled
// reset paints no band (the band's gate).
// THE BAND AS SHOWN (architect 2026-12-04; lead_in_band_shown, render.h's
// ITS MOTION): the decision's band placed and sized by its flag's motion,
// the box this pass draws and the rebuild's tail compares alike.
// THROUGH THE CANVAS SINK (2026-10-13, canvas_sink.h): one record at most.
void GuiPaintHandler::paint_phase_reset_lead_in_band(
    GuiCanvasSink& sink, const GuiRect& area) {
    // THE BAND AS SHOWN (lead_in_band_shown: its reset's flag's motion); the
    // band decided at this build kept as last painted, the record a later
    // exit or outgoing lane collapses from.
    const PhaseResetOverlayBand decided =
        phase_reset_overlay_band(area, /*view_gates=*/false);
    const PhaseResetOverlayBand shown = lead_in_band_shown(area);
    if (decided.valid)
        band_painted_ = BandPainted{true, decided.key, shown.left_ms,
                                    shown.right_ms, band_map_hash()};
    else if (!shown.valid)
        band_painted_ = BandPainted{};
    const GuiPhaseResetBandBox box = phase_reset_band_box(shown, area);
    note_band_drawn(box);
    if (!box.valid) return;
    sink.blended_rect(box.edges.x0, box.edges.y0, box.edges.x1,
                      box.edges.y1, palette().lead_in_band,
                      canvas_tones().lead_in_band_percent);
}

// THE BAND'S ONE RECORD AS A REAL RECT, FOR ITS PAINT AND ITS DAMAGE
// (GuiPhaseResetBandBox, paint_handler.h): `band` over `area` — from the
// reset's exact place to the grain end's, each held to the area's columns,
// over the area's rows. The painter draws exactly this rect, so the
// geometry its damage compares is the one painted. No band, no box.
GuiPhaseResetBandBox GuiPaintHandler::phase_reset_band_box(
    const PhaseResetOverlayBand& band, const GuiRect& area) {
    GuiPhaseResetBandBox out;
    if (!band.valid) return out;
    const double ax0 = static_cast<double>(area.x);
    const double ax1 = static_cast<double>(area.x + area.w);
    out.valid    = true;
    out.edges.x0 = std::max(ax0 + band.left_x, ax0);
    out.edges.x1 = std::min(ax0 + band.right_x, ax1);
    out.edges.y0 = static_cast<double>(area.y);
    out.edges.y1 = static_cast<double>(area.y + area.h);
    return out;
}

// THE BAND'S DAMAGE FOR A CHANGE OF GEOMETRY (architect 2026-11-16, the
// beats): the cells of the box `before` and of the box `after`, each the
// floor of its real edges through their ceiling, the very cells its record
// covers (GuiCanvasSink::blended_rect), so each rect holds its box whole.
// The two are declared as one where they overlap or abut (both stand on the
// canvas's rows, so their bound is their union: a band that moved under its
// own width, or grew or shrank at one end) and apart otherwise (a band that
// jumped further than its width, or a subject that changed). A geometry
// with no band gives none.
void GuiPaintHandler::phase_reset_band_damage(
    const GuiPhaseResetBandBox& before, const GuiPhaseResetBandBox& after,
    std::vector<GuiRect>& out) {
    const auto cells = [](const GuiPhaseResetBandBox& g) {
        const GuiPhaseResetBandBox::Edges& e = g.edges;
        if (!g.valid || e.x1 <= e.x0 || e.y1 <= e.y0)
            return GuiRect{0, 0, 0, 0};
        const int x0 = static_cast<int>(std::floor(e.x0));
        const int y0 = static_cast<int>(std::floor(e.y0));
        return GuiRect{x0, y0, static_cast<int>(std::ceil(e.x1)) - x0,
                       static_cast<int>(std::ceil(e.y1)) - y0};
    };
    const GuiRect a = cells(before);
    const GuiRect b = cells(after);
    const bool has_a = a.w > 0 && a.h > 0;
    const bool has_b = b.w > 0 && b.h > 0;
    if (has_a && has_b &&
        std::max(a.x, b.x) <= std::min(a.x + a.w, b.x + b.w) &&
        std::max(a.y, b.y) <= std::min(a.y + a.h, b.y + b.h)) {
        out.push_back(union_rect(a, b));
        return;
    }
    if (has_a) out.push_back(a);
    if (has_b) out.push_back(b);
}

// -- THE PLAYHEAD'S STEM: ITS TONE AND ITS DAMAGE -------------------------

// A STEM'S TONE AS PAINTED (the declaration): its flag's fill as painted,
// by the flag's own rule (render.cpp's flag_tone) — the pressed or dragged
// fill while its flag is painted held, else the mix of its fill toward its
// hovered fill at the weight its flag is painted at.
uint32_t GuiPaintHandler::stem_tone_word(const MarkerStem& stem) {
    switch (cue_pass_painted_hold(stem.key)) {
        case FlagHold::Pressed: return stamp_tone_word(stem.pressed_fill);
        case FlagHold::Dragged: return stamp_tone_word(stem.dragged_fill);
        case FlagHold::None:    break;
    }
    return stamp_tone_word(StampTone(stem.fill, stem.hover_fill,
                                     cue_pass_painted_hover(stem.key)));
}

// THE PLAYHEAD'S LINE'S DAMAGE RECT (architect 2026-11-16, the beats; the
// line's tone 2026-12-03): every cell the playhead's line touches at its
// exact place on the plate basis (paint_playheads' own x), so the rect
// holds the line whole — the columns its real span touches, the span's
// floor through its ceiling (waveform_line_span, the very span
// render_playhead hands the sink), over the canvas's rows. Empty (w 0)
// where the span is — the line's own gate — or where there are no rows.
GuiRect GuiPaintHandler::playhead_line_damage_rect() const {
    const GuiRect area = waveform_area(app);
    const PlateViewportBasis basis = plate_viewport_basis();
    const double x = playhead_exact_x(app, wf_cache.fp_vp_start, basis.spp,
                                      basis.lattice_origin);
    const WaveformLineSpan span = waveform_line_span(area.x, area.w, x);
    const int y0 = area.y;
    const int y1 = area.y + std::max(area.h, 0);
    if (span.empty() || y1 <= y0) return GuiRect{area.x, area.y, 0, 0};
    const int x0 = static_cast<int>(std::floor(span.x0));
    return GuiRect{x0, y0, static_cast<int>(std::ceil(span.x1)) - x0,
                   y1 - y0};
}

// -- GuiPaintHandler::paint_strip_drag_anchor ----------------------------

// Paints the anchor stem (the Ableton pivot affordance) at the zoom anchor's
// current column, full waveform height — a live zoom gesture's, or the S
// Pen's retained one between strokes — in the scanner's role: the
// stems that belong to the controls are one tone and the playhead wears its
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

// THE SWEEP HIGHLIGHT (architect 2026-11-12: "the add selection
// relies on the marker stems, which are dark in color, and they don't show
// exactly the bound that's being swept ... it could just be an alpha
// overlay"; "highlight should also [go] over stem from marker/playhead (ie
// everything in waveform area)"). ONE LOOK FOR BOTH SWEEPS, TRIM's and ADD
// SEL's, SHOWN ONLY WHILE THE SWEEP'S POINTER IS DOWN: one tint record
// (GuiCanvasSink::blended_rect) over the columns sweep_highlight_columns
// answers (app_state.h — the real span, the formers and the empty states;
// its damage sites read the same owner's cells, sweep_highlight_rect, or
// the waveform's area whole under a TRIM sweep's write).
// THE TINT IS MATERIAL'S PRESSED STATE LAYER (2026-11-30): the swept span is
// the surface under a held pointer, so it takes the content color on
// surface, the palette's `sweep_highlight` (colorOnSurface), at the press's
// state-layer opacity, the row's `sweep_highlight_percent` (the one owner of
// the number is apk/res/values/canvas.xml; gui_theme.h says how it crosses).
// THE BLEND IS THE TINT'S (gl_canvas.cpp's head): G · (1 − a) + C · a per
// channel in float over the pixel G actually beneath, a = percent / 100 on
// a whole cell, rounded once to the byte — so it reads on a light and a dark
// ground alike, and every tone under it (the ground, the plate's ink and
// core, the lead-in band, the trim's scrim, the playhead's line and the
// scanner) steps
// toward the content color.
// THE HOVER LINE NEVER STANDS UNDER A SWEEP: the sweep's pointer is down,
// and the line's gate wants no press held (pen_hovers). A TRIM
// SWEEP STOPS PLAY at its first accepted write (write_trim_from_sweep), the
// write that raises the highlight, so no scanner stands under it. AN ADD SEL
// SWEEP plays on to the lift, so the scanner, in the same role as the
// layer, may stand under it unchanged.
// THE LIST'S LAST RECORD (build_canvas_list): it blends over everything the
// canvas list draws in the waveform area — the ground, the
// plate's ink and magnify core, the lead-in band, the trim's scrim, the
// hover line, the playhead's line,
// the scanner and the zoom anchor's stem — so every line under it is
// tinted with the
// canvas (the one exception to the lines' own color, canvas_sink.h's head),
// and nothing in the list paints over it. A record that changes under it
// owes the damage it always did (canvas_sink.h's damage contract); every
// frame draws the whole list, this tint included (present_frame's THE
// WHOLE DRAW).
void GuiPaintHandler::paint_sweep_highlight(GuiCanvasSink& sink,
                                            const GuiRect& area) {
    if (area.w <= 0 || area.h <= 0) return;
    // THE SPAN'S REAL EDGES (architect 2026-11-14;
    // sweep_highlight_columns): TRIM's the trim's span edge for edge with
    // the scrim's inner edges, ADD SEL's from the down's real place to the pen's (architect
    // 2026-11-15, the no-grid arc) — one blended rect over the canvas's
    // rows, each cell an edge crosses tinted by its coverage's share of
    // the percent.
    const SweepHighlightColumns span = sweep_highlight_columns(app, audio);
    sink.blended_rect(span.x0, static_cast<double>(area.y), span.x1,
                      static_cast<double>(area.y + area.h),
                      palette().sweep_highlight,
                      canvas_tones().sweep_highlight_percent);
}

// -- GuiPaintHandler::paint_trim_scrim -----------------------------------

// THE TRIM'S SCRIM IS MATERIAL'S SCRIM (architect 2026-12-03, on the
// full-page mocks: "I do like the dim"; "Perhaps just the scrim itself would
// be enough. Yes, that seems to be the material way. The minimum amount
// needed, plus some style"): over the waveform's rows, the AUDIO OUTSIDE
// the trim — the song's start to the trim's begin, [wall_lo, lo), and the
// trim's end to the song's end, [hi, wall_hi) — THE AUDIO ALONE, THE
// GROUND UNDIMMED (architect 2026-12-04, on the one-ground page: "the scrim
// still makes the canvas a diff color"; of two full-page mocks, the scrim
// over the ground and the bars or over the bars alone, "2 build"): the
// plate's ink and core and the lead-in's band take it, and the waveform's
// ground stays the page's surface on both sides of every edge, so over
// silence nothing but the trim flag's stem marks the edge (render.h's THE
// TRIM'S TWO FLAGS, THE STEMS) — toward the palette's
// `trim_scrim` (the theme's scrim role) at the scrim's percent (the row's
// `trim_scrim_percent`, the library's m3_comp_scrim_container_opacity, 32;
// gui_theme.h says how both cross), each span's inner edge at the SHOWN
// bound's EXACT PLACE (`lo`, `hi`: trim_scrim_columns on the shown pair,
// AppState::trim_scrim, which slides to every new trim on the theme's
// spring) and its OUTER EDGE AT THE SONG'S WALL (`wall_lo`, `wall_hi`, the
// same chain), each held to the area, real edges, each column an edge
// crosses dimmed by its coverage's share of the percent. THE EMPTY CANVAS
// PAST THE SONG'S ENDS IS NEVER DIMMED (a short piece, the framer's margin
// after a preset's framing, a pan or a stretch showing past a wall). AT THE FULL WINDOW
// (Reset Trim) the shown pair is [0, total − 1] at rest, and each bound's
// edge and its wall's are one expression on one frame (trim_scrim_columns),
// so both spans are empty at every zoom, pan and stretch (the stretch remaps
// the drawn frame and draws nothing new) and no scrim is handed down at all.
// AN EDGE OVERSHOOTING PAST A WALL on the spring is held to the wall, so
// nothing past it is dimmed, whichever way the other edge goes: the rule's
// one statement, ordered, crossed and overshot, is in the body below.
// No trim bar: the trim's two flags stand in the ruler's strip, so zoomed
// inside the trim its ends show there, and each carries its stem down the
// flags' strip and the waveform, a line of the list after this pass so the
// scrim does not dim it (paint_trim_stems; render.h's THE TRIM'S TWO FLAGS,
// THE STEMS, the one statement).
// A BORROWING (THE CANVAS IS OURS AND BORROWS): Material's scrim stands
// beneath modals ("Use the scrim beneath elements like modals and expanded
// navigation menus", Elevation, Applying elevation); here it dims audio that
// stays usable — playable, tappable and swept as everywhere else. AND A
// DEPARTURE (architect 2026-12-04): Material's scrim is a layer over the
// whole surface beneath it ("Scrims use the scrim color role at an opacity
// of 32%", the same page); here its strength falls on the audio alone, the
// ground beneath it undimmed.
//
// A SWITCH, NOT A RECORD (architect 2026-12-03: "then we have a problem that
// it should have been built like that from the start"; canvas_sink.h's THE
// SCRIM): this pass resolves the spans to the four places it hands the sink
// (GuiCanvasSink::scrim), so the GPU's one expression has no case, and the
// records of the audio drawn before it — the plate, the lead-in band, every
// record from `audio_first` on, the first after the ground
// (build_canvas_list) — take the scrim in their own shading, no pixel
// shaded twice for it (the list shaders' THE SCRIM, gl_canvas.cpp, the
// arithmetic, the proof and the cost); the ground's record before them is
// left unmarked. Vertically it stands on the waveform's rows: every record
// it marks is drawn inside the list's clip, which lies inside the area (a
// plate's band and the band's box stand on the area's rows), so no row
// outside the area is dimmed and no vertical bound is read.
//
// THE SCRIM SHOWS IN TARGET VIEW ALONE, the trim being target view's whole
// (trim_stands_in_view, app_state.h, the rule's one statement, its ruling
// and its readers): THE ONE GATE, below. A switch of view brings or takes
// the scrim with the view's whole picture at once (the switch damages the
// canvas whole, switch_active_audio_view_to).
//
// ITS PLACE IN THE LIST (build_canvas_list; on_redraw's paint-order block):
// right after the plate and the lead-in band — so a band outside the trim
// is dimmed with the audio it stands on — and before every line, so the
// hover line, the playhead's line, the scanner and the zoom anchor's stem
// keep their full tone over it; the sweep highlight, the list's last
// record, lays its layer over it too. THE DAMAGE it owes (canvas_sink.h's
// contract, a switch's as a record's): every change of the shown pair is a
// frame's step, declared by the tick while a spring runs (tick_trim_scrim)
// or carried by the store write's own canvas damage where the comparator
// lands at once; the edges' places move otherwise only with the camera or
// the map, whose own damage holds the waveform's area.
void GuiPaintHandler::paint_trim_scrim(GuiCanvasSink& sink,
                                       const GuiRect& area,
                                       std::size_t audio_first,
                                       double wall_lo, double lo, double hi,
                                       double wall_hi) {
    if (!trim_stands_in_view(app)) return;
    if (area.w <= 0 || area.h <= 0) return;
    const GuiColor tone = palette().trim_scrim;
    const int percent = canvas_tones().trim_scrim_percent;
    // THE SONG'S WALLS BOUND BOTH SPANS, IN EVERY CASE — THE RULE'S ONE
    // STATEMENT (architect 2026-12-03: the scrim dims the audio outside the
    // trim and never the canvas past the song's ends):
    //   * EACH SHOWN EDGE IS HELD TO THE WALLS FIRST, so the left span
    //     ends no later than the song's end and the right begins no earlier
    //     than its start: an overshoot that carries both edges the same way
    //     past a wall dims nothing past it (the stored values stay unclamped,
    //     AppState::trim_scrim);
    //   * ORDERED (begin's edge before end's): two spans, the song's start
    //     to the begin's edge and the end's edge to the song's end — at rest
    //     always this case, the edges two places apart;
    //   * CROSSED OR MET (begin's edge at or past end's, during a spring's
    //     overshoot, or both held on one wall): NO AUDIO LIES INSIDE THE
    //     SHOWN TRIM, so ONE SPAN over the song, wall to wall — handed as
    //     [wall_lo, wall_hi) and an empty second span at wall_hi, so a
    //     column holding both edges is dimmed once, by its share of the song.
    // The walls are held to the area and ordered (trim_scrim_columns); a song
    // wholly off the area gives them one place, and nothing is handed down,
    // nor where both spans are empty (the full window).
    if (!(wall_lo < wall_hi)) return;
    lo = std::clamp(lo, wall_lo, wall_hi);
    hi = std::clamp(hi, wall_lo, wall_hi);
    if (lo >= hi) {
        sink.scrim(audio_first, wall_lo, wall_hi, wall_hi, wall_hi, tone,
                   percent);
        return;
    }
    if (!(wall_lo < lo) && !(hi < wall_hi)) return;
    sink.scrim(audio_first, wall_lo, lo, hi, wall_hi, tone, percent);
}

// -- GuiPaintHandler::paint_trim_stems -----------------------------------

// THE TRIM FLAGS' STEMS IN THE WAVEFORM (the declaration; render.h's THE
// TRIM'S TWO FLAGS, THE STEMS, the rule): each standing flag's line at its
// laid place, on the flags' own basis, in its fill as painted (the laid
// flag's word, its hover's weight and its hold included, as a marker's stem
// wears its flag's) — two line records of the list at most, over the hover
// line and under every later line (architect 2026-12-05; render.h's
// render_hover_line, ITS ORDER), each one trim_stems_drawn answers.
void GuiPaintHandler::paint_trim_stems(GuiCanvasSink& sink,
                                       const GuiRect& area) {
    const TrimFlagsLayout layout = trim_flags_now();
    const std::array<bool, 2> draws = trim_stems_drawn(layout, area);
    for (int slot = 0; slot < 2; ++slot) {
        if (!draws[static_cast<std::size_t>(slot)]) continue;
        const TrimFlagLaid& f = layout.flag[static_cast<std::size_t>(slot)];
        render_trim_stem(sink, area, f.place - static_cast<double>(area.x),
                         hex(f.tone_word & 0xFFFFFFu));
    }
}

// WHICH TRIM STEMS THE WAVEFORM DRAWS (the declaration): NOT DRAWN where the
// playhead's line stands on it (trim_flag_playhead_rests), nor where a later
// SOLID line of the list stands on its exact x (THE COINCIDENT LINES,
// paint_playheads' paragraph): the playhead's line, the running scanner;
// nor off the waveform's columns; nor, Begin's, where End's is drawn on its
// exact place (yield_coincident_trim_stems). THE HOVER LINE, EARLIER IN THE
// LIST, YIELDS TO EACH STEM THIS ANSWERS DRAWN on its exact x
// (paint_hover_line), so the one answer serves both.
std::array<bool, 2> GuiPaintHandler::trim_stems_drawn(
        const TrimFlagsLayout& layout, const GuiRect& area) const {
    std::array<bool, 2> draws{};
    if (!layout.flag[0].stands && !layout.flag[1].stands) return draws;
    const PlateViewportBasis basis = plate_viewport_basis();
    const double playhead_x = playhead_exact_x(app, wf_cache.fp_vp_start,
                                               basis.spp, basis.lattice_origin);
    for (int slot = 0; slot < 2; ++slot) {
        const TrimFlagLaid& f = layout.flag[static_cast<std::size_t>(slot)];
        if (!f.stands) continue;
        const GuiTrimFlag which =
            slot == 1 ? GuiTrimFlag::End : GuiTrimFlag::Begin;
        if (trim_flag_playhead_rests(app, audio, which)) continue;
        const double x = f.place - static_cast<double>(area.x);
        if (x == playhead_x) continue;
        if (app.playhead_scanner_active &&
            x == scanner_exact_x(app, wf_cache.fp_vp_start, basis.spp,
                                 basis.lattice_origin))
            continue;
        if (waveform_line_span(area.x, area.w, x).empty()) continue;
        draws[static_cast<std::size_t>(slot)] = true;
    }
    yield_coincident_trim_stems(layout, draws);
    return draws;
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
// declaration; AppState::HoverLine). A TINT AT THE HOVER'S STATE-LAYER
// PERCENT (architect 2026-12-05), not a solid line. THE LIST'S FIRST LINE,
// UNDER EVERY OTHER (architect 2026-12-05), over the plate, the lead-in
// band and the trim's scrim, under the trim's stems, the playhead's line,
// the scanner, the zoom anchor's stem and the sweep highlight
// (build_canvas_list), and NOT DRAWN where a later line of the same width
// stands on the same exact x over the canvas's whole height (THE COINCIDENT
// LINES, paint_playheads' paragraph the rule): a trim stem the stems' pass
// draws (trim_stems_drawn, the one answer), the playhead's line, in either
// of its tones, or the running scanner, each 4 U as the hover line is.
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
    if (app.playhead_scanner_active &&
        *x == scanner_exact_x(app, wf_cache.fp_vp_start, basis.spp,
                              basis.lattice_origin))
        return;
    const TrimFlagsLayout trims = trim_flags_now();
    const std::array<bool, 2> stems = trim_stems_drawn(trims, area);
    for (int slot = 0; slot < 2; ++slot)
        if (stems[static_cast<std::size_t>(slot)] &&
            *x == trims.flag[static_cast<std::size_t>(slot)].place -
                      static_cast<double>(area.x))
            return;
    // THE LAYER (render.h's render_hover_line, ITS TONE): the palette's
    // `hover_line` at the row's hover state-layer percent.
    render_hover_line(sink, area, *x, palette().hover_line,
                      canvas_tones().hover_line_percent);
}

// -- GuiPaintHandler::paint_playheads ------------------------------------

void GuiPaintHandler::paint_playheads(GuiCanvasSink& sink,
                                      const GuiRect& area) {
    // Use the displayed viewport AND its samples-per-pixel
    // (wf_cache.fp_vp_start, derived spp) so the cursor stays in
    // lockstep with the cached waveform and flag layers during
    // the 1-2 paint frames while the worker rebuilds against a
    // viewport change. See declaration comment in app_state.h.
    const PlateViewportBasis basis = plate_viewport_basis();
    // THE LINE'S EXACT PLACE (architect 2026-11-14), the column's
    // own value on the same basis: where the line is painted and what its
    // span is gated on, the column below its cull's and its damage's. WHILE
    // IT RIDES A MOVING FLAG (playhead_rides_move; render.h's
    // FlagWidthMotions, A MOVE) the place is the flag's shown place and the
    // cull's column the one that place stands within half a px of; the
    // tick's waveform-area damage covers its every place while it runs
    // (GuiInputHandler::tick_flag_move). WHILE IT RIDES THE MAP'S BLEND
    // (playhead_rides_map_blend; canvas_scroll.h's THE MAP'S BLEND) the
    // same, at the place the blend shows (GuiInputHandler::tick_map_blend's
    // damage).
    const double x = playhead_exact_x(app, wf_cache.fp_vp_start, basis.spp,
                                      basis.lattice_origin);
    const int px_x =
        playhead_rides_move(app) != nullptr || playhead_rides_map_blend(app)
            ? static_cast<int>(std::nearbyint(x))
            : playhead_pixel_x(app, wf_cache.fp_vp_start, basis.spp,
                               basis.lattice_origin);
    // THIS PASS IS THE CURSOR'S CANVAS LINE, nothing else: its bar in the
    // lane is the ruler pass's (paint_ruler_row; render.h's THE PLAYHEAD IS
    // THE SLIDER'S HANDLE), the two meeting on the lane's foot.
    //
    // THE CURSOR PLAYHEAD ALWAYS PAINTS (architect 2026-07-30): ONE playhead
    // form at the resting cursor column whatever the selection is doing — a
    // SOLID 4-U LINE, opaque on every pixel it covers whole, before the
    // scanner — save where the running scanner stands on its exact x and
    // covers it whole (THE COINCIDENT LINES, below).
    //
    // THE MARKERS' ONE STEM ON SCREEN, THE PLAYHEAD'S LINE (architect
    // 2026-12-03: "the
    // only stems ever on screen should be 1 playhead stem (or focused marker
    // with stem), the scanner, zoom and hover stems"; the stem on every
    // selected marker: "it is an old rule that was overturned i think.
    // either way, i think we should use it [the new one]"): WHERE THE
    // PLAYHEAD RESTS ON A SELECTED FLAG, enabled or disabled, live or an `h`
    // item (app_state.h's playhead_rests_on_flag, judged as painted), THE
    // LINE IS THAT FLAG'S STEM AND WEARS ITS FILL AS PAINTED — its pressed or
    // dragged fill while the flag is held, else its fill mixed toward its
    // hovered fill at the weight the flag is painted at (stem_tone_word;
    // architect 2026-12-03: "Markers should always have the same color stem
    // as their head") — off the stem record the flag pass published
    // (AppState::marker_stem, MarkerStem); ANYWHERE ELSE, an unselected
    // marker's place included, it wears the palette's `playhead_line`
    // (colorOnSurface, gui_theme.h; render_playhead's paragraph), ONE STATIC
    // TONE, no clock, nothing damaged at rest (architect 2026-11-04). A
    // selected flag the playhead does not rest on has no stem.
    //
    // THE ONE-STATE RULE (architect 2026-11-04, after the drag's stutter on
    // his glass; the selection's half 2026-11-05, after his blink, "saw the
    // blink twice in about a dozen or two selects"): THE LINE'S TONE AND ITS
    // FLAG ALWAYS AGREE WITHIN ONE PAINTED FRAME — a selected marker the
    // playhead rides, a select that lands the playhead on its marker, a
    // drag or a position nudge moving both. The stem record is the flag
    // cache's, staged by the rebuild that drew the blitted surface and
    // promoted with it at the frame's top (on_redraw), so the record and the
    // flag are one state by construction, and the line's place is the live
    // cursor's. So EVERY WRITE THAT CHANGES WHAT THE RECORD SAYS REBUILDS
    // THE FLAG CACHE IN THE SAME EVENT, before any frame can paint
    // (Viewport::refresh_flag_cache, fingerprint-guarded, no plate render):
    // every Selection mutator's publish (Selection::publish_selection_change,
    // selection.cpp — the flag tap's select runs it before its land), the
    // `h` view's focus and selection writes beside their landings
    // (focus_history_diff_flag, select_history_diff_flags_modified,
    // cycle_history_diff_flag_focus and the view's clears that move the
    // playhead), the view's coincidence auto-select at its edges
    // (auto_select_history_item_at_playhead), the drag's per-motion ride (marker_drag.cpp's apply), its
    // release (commit_drag), the position nudge's tail (position_nudge.cpp),
    // and every write that kicks the synchronous plate rebuild, whose tail
    // rebuilds the flags (kick_waveform_sync). A CURSOR MOVE CHANGES THE
    // RECORD ONLY WHERE IT TURNS THE FLAGS UNDER THE PLAYHEAD
    // (FlagCache::fp_playhead_flags), and the pre-paint hook runs the
    // rebuild's check ahead of every frame (main.cpp), so the cursor's line
    // and the record it wears are one state at every paint. Nothing is
    // debounced or deferred; the tick's rebuild stays as the belt.
    // DAMAGE OF THE TONE: the record changes only with the flag cache's
    // rebuild — the selection is a field of its fingerprint
    // (FlagCache::fp_selection_hash, the `h` view's focus and selection
    // beside it), and so are the flags under the playhead — and THAT
    // REBUILD'S TAIL DAMAGES THE LINE WHERE THE RECORD'S TONE CHANGED
    // (maybe_rebuild_flag_cache, waveform_cache.cpp: the line's cells,
    // playhead_line_damage_rect); between rebuilds the tone rides its flag's
    // hover and hold (stem_tone_word), and the lanes' two hover roads damage
    // the line where they find that flag's weight or hold moved
    // (damage_hover_changed_stem). A cursor move damages the line at its old
    // and new places itself (playhead_invalidate_rect, main.cpp). The GL
    // canvas's list is rebuilt whole at every frame that meets the canvas
    // paint area.
    //
    // THE COINCIDENT LINES (architect 2026-11-14, "Agree to all
    // decisions." — the one rule about lines that overlap): A LINE IS NOT
    // DRAWN WHERE A LATER LINE OF
    // THE LIST, OF THE SAME WIDTH OR WIDER, STANDS ON THE SAME EXACT x (the
    // doubles equal) over rows that hold its own — so the later line covers
    // it whole and hiding it never uncovers a cell that would have shown
    // beside the later one; no line yields to a narrower one. The waveform's
    // lines are all 4 U (waveform_line_px). A line yields to a later SOLID
    // one, and NOTHING YIELDS TO THE HOVER LINE, a state layer (architect
    // 2026-12-05; render.h's render_hover_line), the list's first line, so
    // no line is ever later than it. THE CASES THAT STAND: THE WAVEFORM'S
    // HOVER LINE (paint_hover_line; architect 2026-11-21), under a trim
    // stem the stems' pass draws (trim_stems_drawn; architect 2026-12-05),
    // under this line — the common case, the pen
    // back over the place it just tapped, the tap's landing and the cursor
    // one frame through one expression on one basis and so one double — or
    // under the running scanner (scanner_exact_x on the same basis); THE
    // TRIM'S STEMS (paint_trim_stems; architect 2026-12-04), under this
    // line and the scanner, and Begin's under End's on one exact place
    // (yield_coincident_trim_stems); and THIS LINE ITSELF (architect
    // 2026-12-06), in any of its tones, under the running scanner on its
    // exact x (scanner_exact_x on the same basis, one double) — the
    // scanner is seeded at the launch frame
    // (GuiPlaybackLifecycle::launch_playback_window), which for a play from
    // the cursor is the playhead's own frame, so the two coincide until the
    // predictor's first advance, and nowhere at rest: no scanner stands
    // without a play. Its bar in the lane is not this pass's and stays (the
    // scanner has no part in the lane). THE DAMAGE THAT SHOWS THE LINE
    // AGAIN is the scanner's own: its advance, its jump and its teardown
    // each damage the cells it last stood on (invalidate_scanner_line,
    // Viewport::invalidate_standing_scanner), which are this line's cells
    // at the same x and width over the same rows, and the frame that paints
    // them rebuilds the list whole. WHY:
    // each line is blended over what lies beneath by its coverage, so two
    // lines on one fractional place would leave the lower one's color in
    // the upper's fringe (at half coverage a quarter of it of a solid lower
    // line, a light halo round the upper line, and two solid lines' fringes
    // blending twice; of the 8 % hover a fiftieth, which the hover's yield
    // keeps out all the same); at a whole place the lower line is hidden
    // whole, so nothing changes there. Lines at different places blend in
    // list order as they fall (accepted).
    //
    // THE TRIM'S TWO FLAGS CARRY STEMS OF THEIR OWN ALWAYS (architect
    // 2026-12-04; paint_trim_stems, render.h's THE TRIM'S TWO FLAGS' THE
    // STEMS), the one exception to the markers' one stem; where this line
    // stands on one, that flag's stem is not drawn and this line is the
    // stem (selected) or stands over it (unselected).
    //
    // THE SCANNER IS ITS OWN PASS (architect 2026-08-01) — paint_scanner,
    // invoked after this one, solid over everything in the canvas while it
    // runs, this cursor included where they overlap, which yields to it on
    // its exact x (THE COINCIDENT LINES, above).
    // A SELECTED TRIM FLAG THE PLAYHEAD RESTS ON makes the line its stem by
    // the same rule (AppState::trim_flag_selected's THE STEM;
    // trim_stem_word, its fill as painted), where no selected marker does —
    // the two selections never stand together. Its damage is the trim
    // flags' comparator's (damage_trim_flags).
    if (app.playhead_scanner_active &&
        x == scanner_exact_x(app, wf_cache.fp_vp_start, basis.spp,
                             basis.lattice_origin))
        return;
    const std::optional<uint32_t> trim_stem =
        app.marker_stem ? std::nullopt : trim_stem_word(trim_flags_now());
    const GuiColor tone =
        app.marker_stem
            ? hex(stem_tone_word(*app.marker_stem) & 0xFFFFFFu)
        : trim_stem ? hex(*trim_stem & 0xFFFFFFu)
                    : palette().playhead_line;
    render_playhead(sink, area, px_x, x, tone);
}

// -- GuiPaintHandler::paint_scanner --------------------------------------

// THE SCANNER PASSES OVER THE PLAYHEAD'S LINE (architect 2026-08-01): it
// is its own pass, invoked after the cursor's (paint_playheads; the ruling
// is at the paint-order block in on_redraw), still under the flags.
//
// SO THE SCANNER STANDS OVER EVERY LINE IN THE WAVEFORM AREA while it runs —
// over the cursor where they overlap (on its exact x the cursor's line is
// not drawn, THE COINCIDENT LINES, paint_playheads' paragraph), over the waveform's
// hover line (render.h's render_hover_line), over the plate; only
// the zoom anchor's stem and a standing sweep highlight (which tints it
// with everything else, paint_sweep_highlight, architect 2026-11-12) come
// after it. Everything it covers is a per-frame repaint anyway.
//
// THE SCANNER IS THE MOVING LINE, and it HAS ITS OWN ROLE, `scanner`
// (architect 2026-10-05; colorOnSurface, gui_theme.h) — SOLID, 4 U wide
// (architect 2026-12-03, waveform_line_px's rule, render.h), AT
// THE PREDICTOR POSITION'S EXACT PLACE (architect 2026-11-14: the
// line moves by the real distance the position moved, so at a coarse zoom
// it glides a fraction of a px a frame where its rounded column ticked one
// px every several frames — the jitter he saw there, "I can see clearly";
// while it plays, every painted frame then differs and is presented, and
// no gate is added to avoid it), the canvas's rows alone (Cool Edit's
// playback cursor is a solid line, measured 2026-10-09), and NEVER BLINKING
// (the resting cursor's line is a static tone of its own, 2026-11-04).
//
// It stays WAVEFORM-ONLY: no bar, no lane presence, nothing in the top strip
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
    // playhead's line read becomes the one the rebuild published HERE, at the
    // top of the frame, before the line below takes its tone from it. Once
    // per stage —
    // the bit clears on the frame's first damage rect, so the frame's later
    // rects are no-ops. UNCONDITIONAL, deliberately unlike the basis promote
    // that follows: the surface blits whatever the freeze holds, so its stash
    // does too. A swap keeps the vector's capacity; the staged side's stale
    // contents are cleared by the lane painter's own first act at the next
    // rebuild and read by nobody until then.
    if (app.flag_stash_staged) {
        std::swap(app.flag_hit_rects, app.staged_flag_hit_rects);
        std::swap(app.marker_stem, app.staged_marker_stem);
        app.flag_stash_staged = false;
    }

    // Event-synchronized hit geometry, PROMOTE phase (ruling at the selector):
    // done at the TOP of the frame, BEFORE any painting, so the flag cache this
    // frame blits (blit-only below) AND the overlays this
    // frame paints around it (the trim's scrim, the playhead) all land on the SAME map — the one the committed items were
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
    // viewport lanes' rect from the surface's first row,
    // damage_window_top_rows; every item-basis surface lies inside it). No input dispatches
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
    // arrives and arms pending_marker_press; the frame
    // then runs this block and would
    // promote the new pair UNDER THE AIM — the press decided its subject and
    // stored its press_x against the OLD promoted basis, and the drag-gate
    // crossing (drag_moved_threshold_px)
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
    // layers show the newer epoch while the basis-derived pictures — the
    // trim's scrim and the sweep highlight — keep the older one. Every hit
    // test still answers what is on screen: the flag stash promoted above
    // with its surface.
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
    // viewport lanes' rect from the surface's first row,
    // damage_window_top_rows; the bit set below), and a basis may not promote onto pixels the frame did not
    // repaint. So the promote's condition is the freeze AND the outstanding
    // debt — a standing debt defers exactly like a standing freeze. Without the
    // second condition the hole reopens the instant the gesture ends: a staged
    // pair defers under a motionless pending; playback's scanner frames consume
    // the stage's original full-rect damage; the motionless lift disarms the
    // pending and damages nothing (its act ran at the press); and, the freeze
    // now being false, the next scanner-narrow frame promotes. The
    // item-basis pixels repainted by no rect would still show the old epoch
    // while item_viewport_basis and displayed_or_live_target_map answer on
    // the new one, so a pointer event in a later pass aims at a painted
    // subject and the drag it arms converts on geometry that is not under it
    // — the epoch split this
    // family exists to prevent, seeding the next drag with the wrong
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
        // the item basis (item_viewport_basis, the trim's scrim's) advances
        // to the fp_* viewport the just-blitted flag cache was built against,
        // in lockstep with the map above.
        app.displayed_vp_start = app.staged_displayed_vp_start;
        app.displayed_vp_end   = app.staged_displayed_vp_end;
        app.displayed_area_w   = app.staged_displayed_area_w;
        app.displayed_lattice_origin = app.staged_displayed_lattice_origin;
        app.staged_displayed_valid = false;
    }

    // THE CANVAS IS THE GPU'S (2026-10-13; canvas_sink.h's head owns the
    // rule; the one road, 2026-10-30): the canvas's paint area — the
    // waveform area, `canvas_paint` — is left to the GPU: the
    // surface's ground skips it, one CLEAR empties it, no canvas pass paints
    // on the CPU, and the frame's draw list is built instead — ONCE PER
    // FRAME, by the first damage rect that meets that area, WHOLE (never cut
    // to the rect) from the state every pass reads, the later rects of the
    // frame skipping it (the flags reset at the pre-paint hook,
    // begin_canvas_frame). The list's clip is written on the frame's first
    // rect whatever it meets.
    const GuiRect exposed_rect{x, y, w, h};
    const GuiRect canvas_paint = waveform_area(app);
    const bool canvas_paint_whole = canvas_paint.w > 0 && canvas_paint.h > 0;
    const bool plate_branch = audio.total_frames() > 0 && !app.loading;
    {
        GuiCanvasDrawList& frame = gui_canvas_frame();
        if (!canvas_frame_seen) {
            canvas_frame_seen = true;
            // THE HOLE (canvas_sink.h's THE HOLE IS ONE RECT): the canvas
            // paint area, or nothing where it has no room.
            frame.clip = canvas_paint_whole ? canvas_paint
                                            : GuiRect{0, 0, 0, 0};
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

    // THE ERASE SKIPS WHAT THE LANE'S GROUND OVERWRITES (architect
    // 2026-12-09): a part inside the lane's rect (top_strip_area) is
    // covered, every pixel of it, by the lane's ground under this same clip
    // in this same rect — the ruler's pass runs in both branches below
    // wherever the exposed rect meets the lane, and lays its ground, an
    // opaque fill on whole pixels, before every early return but the one
    // for a lane with no ruler strip (`lane_ground_lays`). An opaque OVER on
    // a whole pixel writes its color whatever stood under it, so the erase
    // there contributes no byte; every other part is erased as ever.
    const GuiRect lane_rect = top_strip_area(app);
    const GuiRect ruler_strip = top_ruler_row_area(app);
    const bool lane_ground_lays = ruler_strip.w > 0 && ruler_strip.h > 0;
    for_each_part_outside(exposed_rect, canvas_paint,
                          [&](const GuiRect& part) {
                              if (lane_ground_lays && part.w > 0 &&
                                  part.h > 0 && part.x >= lane_rect.x &&
                                  part.y >= lane_rect.y &&
                                  part.x + part.w <=
                                      lane_rect.x + lane_rect.w &&
                                  part.y + part.h <=
                                      lane_rect.y + lane_rect.h)
                                  return;
                              render_background(cr, part.x, part.y, part.w,
                                                part.h);
                          });
    // THE GROUND SPLIT: the erase above, or the lane's ground where it
    // overwrites the erase, covers the exposed rect less the canvas's paint
    // area — the lane's rows, repainted by its own painter below — and the
    // waveform area is the
    // GPU's (the block above): its `waveform_canvas` ground (render_canvas,
    // render.h's THE WAVEFORM block's canvas paragraph) is the list's first
    // record, so a cold frame (loading, no audio, or no plate before the
    // first worker publish) shows canvas where the waveform will be; no
    // horizontal line stands on it, neither a channel's center line nor a
    // divider (render.h's NO HORIZONTAL LINE ON THE WAVEFORM). One CLEAR empties the canvas's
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
    //     (2026-11-29): the erase skips it, and every other pass keeps to
    //     the lane (the ruler's pass and the flag blit, both in the top
    //     strip). Nothing
    //     writes the backbuffer between frames (the platform paints only
    //     through this pass).
    //   * UNKNOWN — the frame clears the area under every rect — when the
    //     area differs from the last painted frame's, at the first frame (a
    //     project set's paint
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

    if (plate_branch) {
        const GuiRect top_strip  = top_strip_area(app);
        const GuiRect exposed{x, y, w, h};

        // The live viewport / target-warp_frame_map computations live in the
        // cache rebuild paths (waveform via the worker, flags via
        // maybe_rebuild_flag_cache), not in on_redraw, which reads
        // wf_cache.fp_* for displayed-viewport inputs and treats the plate and
        // flag strips as published-then-overlaid layers. The trim's scrim is
        // the canvas list's switch on the free item-basis owners
        // (paint_trim_scrim).
        //
        // THE AUTHORITATIVE PAINT ORDER, bottom of the stack to top. This is
        // the ONE full enumeration in the tree — every other site states its
        // own pass's class plus a pointer here — and it is derived from the
        // call sequence below plus the unconditional passes above this
        // branch. THE CANVAS INTERIOR'S SHARE of it (2026-10-13,
        // canvas_sink.h) — steps 2 to 5 and step 8 — is the
        // frame's draw list in this same order, drawn by the GPU
        // (build_canvas_list); the CPU's share leaves that interior alpha 0:
        //   1. render_background — the erase over the exposed rect less the
        //      canvas's paint area and less the lane's rect where step 6's
        //      ground overwrites it (above, in both branches).
        //   2. render_canvas — the waveform area's ground (no grid lines,
        //      architect 2026-11-29; render.h's THE WAVEFORM block's canvas
        //      paragraph), the whole of the canvas's interior on a frame
        //      with no audio loaded (no source, or a load running:
        //      !plate_branch). NO HORIZONTAL LINE stands on the waveform,
        //      neither a channel's center line nor a line between the
        //      channels, and none between it and the lane (architect
        //      2026-12-03; render.h's NO HORIZONTAL LINE ON THE WAVEFORM and
        //      its canvas-column paragraph).
        //   3. waveform plate -> THE PHASE-RESET LEAD-IN BAND
        //      (paint_phase_reset_lead_in_band, architect 2026-12-03: the
        //      theme's text highlight over the plate's ink and its ground
        //      alike inside its span) -> THE TRIM'S SCRIM (paint_trim_scrim,
        //      architect 2026-12-03: target view alone, the waveform's
        //      audio outside the trim, a band there included, the ground
        //      undimmed (architect 2026-12-04), under every line — no record
        //      but the list's switch, taken by the plate and the band in
        //      their own shading, canvas_sink.h's THE SCRIM) -> THE
        //      WAVEFORM'S HOVER LINE (paint_hover_line, architect 2026-11-21:
        //      the pen's would-be playhead, the palette's `hover_line` as a
        //      tint at the hover's state-layer percent, architect 2026-12-05,
        //      UNDER EVERY OTHER LINE, architect 2026-12-05 — the trim's
        //      stems, the cursor's, the scanner, the anchor stem, then the
        //      sweep highlight over it; render.h's render_hover_line) -> THE
        //      TRIM'S TWO STEMS (paint_trim_stems, architect 2026-12-04: each
        //      trim flag's 4-U line in its fill as painted, target view
        //      alone, the scrim not dimming them, over the hover line and
        //      under every later line; render.h's THE TRIM'S TWO FLAGS).
        //   4. the CURSOR's CANVAS LINE (paint_playheads, solid, the
        //      palette's static `playhead_line`, or where it rests on a
        //      selected flag that flag's fill as painted, the one stem on
        //      screen, architect 2026-12-03 — the head is the ruler pass's,
        //      step 6).
        //   5. the SCANNER (waveform), solid.
        //   6. THE LANE (architect 2026-12-03): its one ground over both
        //      strips, then the RULER — its digits and stop dots — AND, in
        //      the same pass, THE HOVER'S BAR (`hover_line` as the same
        //      layer, over the ground, the dots and the digits; render.h's
        //      render_hover_line, architect 2026-11-21, its layer 2026-12-05),
        //      then THE TRIM'S TWO STEMS' PART IN THE FLAGS' STRIP (architect
        //      2026-12-04, each in its flag's fill, over the hover's bar,
        //      architect 2026-12-05), then THE CURSOR'S BAR
        //      (`playhead_handle`, the square-topped bar from the lane's
        //      top to its foot, over the dots, the digits, the
        //      hover's bar and the stems' part, its edges blended over them;
        //      architect 2026-12-03; under a selected trim flag the playhead
        //      rests on, its part in the flags' strip alone, in that flag's
        //      fill), then THE TRIM'S TWO FLAGS in the ruler's strip, over
        //      all of these (render.h's THE TRIM'S TWO FLAGS) — on a frame
        //      with no audio the lane's ground alone (this branch's `else`).
        //   7. the FLAG BLIT — the cues, on the lane's ground in the flags'
        //      strip, OVER BOTH BARS (architect 2026-12-03: "the playhead
        //      always goes behind").
        //   8. the strip-drag anchor stem (waveform, mid-gesture only), then
        //      THE SWEEP HIGHLIGHT (paint_sweep_highlight, architect
        //      2026-11-12; while a TRIM or ADD SEL sweep's pointer is down
        //      only), the canvas list's LAST record: a state layer over
        //      everything steps 2 through 8 put in the waveform area.
        // Two structural rulings live in this sequence:
        //   THE RECOLOR MODEL (architect 2026-07-26) — a highlight REPLACES
        //     colors, it never washes over them — WITH FOUR EXCEPTIONS, THE
        //     SWEEP HIGHLIGHT (architect 2026-11-12: "an alpha overlay"),
        //     Material's pressed state layer, which washes the swept span
        //     over every canvas pass while the sweep's pointer is down
        //     (step 8), THE PHASE-RESET LEAD-IN BAND (architect 2026-12-03:
        //     "i like tonal band"), the theme's text highlight, which washes
        //     the plate from the focused reset to its full onset (step 3),
        //     THE TRIM'S SCRIM (architect 2026-12-03), Material's scrim,
        //     which washes the plate outside the trim in target view, a band
        //     there included (step 3) — the band and the scrim under every
        //     line — and THE WAVEFORM'S HOVER LINE (architect 2026-12-05),
        //     Material's hover state layer, which washes its 4 U over every
        //     pass before it, under every line (step 3, its bar the same
        //     layer in the lane, step 6); no other
        //     pass recolors the waveform.
        //   THE COLUMN IS SHARED, NOT CONTESTED (architect 2026-10-09, the
        //     program is Cool Edit): a SELECTION's mark is its members'
        //     selected flags, with the landed cursor on the focus; a
        //     selected marker the cursor stands on keeps its selected flag
        //     and the cursor's line is its stem, in its fill; on any marker
        //     the cursor stands on no bar stands in the lane (architect
        //     2026-12-03). (The SCANNER paints above the cursor's line
        //     (2026-08-01).)

        // THE CANVAS PASSES ARE NOT PAINTED HERE: the frame's list carries
        // them, built once, whole, in this order (build_canvas_list) — the
        // plate, the lead-in band, the trim's scrim, the hover line, the
        // trim's stems, the cursor's line, the scanner, the zoom anchor,
        // the sweep highlight.

        if (rects_intersect(exposed, top_strip)) {
            // THE LANE (step 6): the lane's ground lays every exposed
            // top-strip pixel under the outer Cairo damage clip, which
            // bounds the work (the erase above skips the part it covers,
            // THE ERASE SKIPS WHAT THE LANE'S GROUND OVERWRITES). The ruler's
            // pass paints BEFORE the flags: it lays the lane's ground, which
            // the flag blit's cues stand on.
            paint_ruler_row(cr, /*content=*/true);
            paint_flag_annotations(cr, top_strip);
        }
    } else if (const GuiRect top_strip = top_strip_area(app);
               rects_intersect(exposed_rect, top_strip)) {
        // THE LANE'S OWN GROUND ON A FRAME WITH NO AUDIO (architect
        // 2026-11-21: "on loading a project, the trim/ruler/marker
        // lane don't use their own bg but a different color. all of them
        // should be empty but have their actual bg color"; the one lane the
        // same, 2026-12-03): no source, or a load running — in practice the
        // open hold's one frame, a fresh project set's (main.cpp) — the lane
        // wears THE GROUND ITS OWN PAINTER LAYS, EMPTY: the ruler's pass runs
        // its ground step alone (`content` false) and publishes cold (no
        // bar), on the same columns and rows as the
        // plate branch's, so the frame at the load's end changes only the
        // content. No flag blit: no cue stands. Gated on the strip's
        // exposure as the plate branch's ruler is (the lane stands in the
        // strip alone).
        paint_ruler_row(cr, /*content=*/false);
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
    // THE AUDIO'S FIRST RECORD, the first after the ground: the trim's scrim
    // takes the records from it on and never the ground's (paint_trim_scrim;
    // canvas_sink.h's THE SCRIM, architect 2026-12-04).
    const std::size_t audio_first = frame.prims.size();
    if (!plate_branch) {
        // This list holds no lead-in band (the note's rule, FlagCache's
        // `band_declared`), and no hover line — no tap acts with no audio —
        // so none is recorded as painted, nor as declared
        // (AppState::HoverLine).
        note_band_drawn(GuiPhaseResetBandBox{});
        app.hover_line.painted_x.reset();
        app.hover_line.declared_x.reset();
        return;
    }
    paint_waveform_plate(sink, area);
    paint_phase_reset_lead_in_band(sink, area);
    // THE SHOWN TRIM (AppState::trim_scrim: the store's pair at rest, the
    // springs' values while an edge slides), stepped by this frame's
    // pre-paint hook.
    if (const TrimScrimColumns t = trim_scrim_columns(
            app, audio, app.trim_scrim.begin.value,
            app.trim_scrim.end.value);
        t.valid)
        paint_trim_scrim(sink, area, audio_first, t.wall_lo, t.lo, t.hi,
                         t.wall_hi);
    paint_hover_line(sink, area);
    paint_trim_stems(sink, area);
    paint_playheads(sink, area);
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
