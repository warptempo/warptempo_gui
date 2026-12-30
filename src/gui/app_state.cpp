#include "app_state.h"

#include "audio.h"
#include "gui_display_context.h"
#include "render.h"
#include "text_editor.h"
#include "warp_frame_map_build.h"  // resolved_marker_payload (value_source_marker)
#include "warp_frame_map_view.h"
#include "warp_frame_map.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <vector>

int64_t monotonic_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

SettingsSnapshot capture_current_settings(const AppState& app) {
    SettingsSnapshot s;
    s.engine_settings = app.engine_settings;
    // Trim is view state, gesture-owned and excluded from undo/redo history;
    // undo entries snapshot engine settings only.
    return s;
}

void remap_marker_indices_after_reorder(AppState& app,
                                        const std::vector<int>& old_to_new) {
    if (old_to_new.empty()) return;
    const int n = static_cast<int>(old_to_new.size());
    auto mapped = [&](int idx) {
        return (idx >= 0 && idx < n) ? old_to_new[idx] : idx;
    };
    auto remap_set = [&](std::set<int>& s) {
        if (s.empty()) return;
        std::set<int> out;
        for (int idx : s) out.insert(mapped(idx));
        s = std::move(out);
    };
    remap_set(app.selected_markers);
    // The focus FOLLOWS its marker, and so does the addressed cell
    // (AppState::addressed_cell) by doing nothing: a reorder is not a focus
    // change — the same marker keeps the same cell — so this is not one of
    // the writes that reset the axis (those go through Selection::seat_focus).
    app.last_selected_marker = mapped(app.last_selected_marker);
    // No parked copies to follow: neither ViewState holds an index (the rule is
    // at ViewState, app_state.h), which is also why this function needs no
    // `column` argument — everything above belongs to the active column, and
    // every caller reorders the active column's store.
    if (app.drag.active) {
        // Pairing between dragging_markers and its parallel time vectors
        // (original_times / moveable_times) is positional (slot 0, the one dragged
        // marker), so an in-place value remap keeps the index bound to its times.
        for (int& idx : app.drag.dragging_markers) idx = mapped(idx);
    }
}

// The hit tests, `app` and `audio` explicit arguments. There is no grab
// tolerance: the marker surfaces (the flags, each its whole box) hit on
// their painted rects, with no halo, read off the flag lane's PAINTER'S
// STASH (AppState::flag_hit_rects). The trim's one hit is its two flags in
// the ruler's strip, read off the ruler pass's stash as painted
// (AppState::trim_flag_hits; trim_flag_at, architect 2026-12-03); the
// scrim takes no press.

// Event-synchronized hit map (ruling at the declaration in app_state.h): in
// target view with a warm displayed map, the item painters and the gesture
// mechanics decide against the map the LAST COMMITTED frame's flag pixels
// were painted with (promoted
// at that frame commit, not the offscreen rebuild or the plate publish);
// otherwise the live display context's map (source view = its identity/empty
// map, target-view cold = the live map until the first committed target frame).
const std::vector<WarpFrameMapSegment>&
displayed_or_live_target_map(const AppState& app, const GuiAudio& audio) {
    const GuiDisplayContext& ctx = active_display_context(app, audio);
    if (ctx.domain == GuiDisplayDomain::TargetLive &&
        !app.displayed_target_warp_frame_map.empty()) {
        return app.displayed_target_warp_frame_map;
    }
    return *ctx.warp_frame_map;
}

// The map as painted inside an act (the contract at the declaration).
const std::vector<WarpFrameMapSegment>&
act_painted_target_map(const AppState& app, const GuiAudio& audio) {
    const GuiMapBlend& b = app.map_blend;
    if (!b.seated_painted.empty() && app.active_audio_view == 'T' &&
        app.active_tab_view == b.seated_tab &&
        app.history_mode.active == b.seated_history)
        return b.seated_painted;
    return displayed_or_live_target_map(app, audio);
}

// The viewport twin of displayed_or_live_target_map (full rationale at the
// declaration): the vp_start/vp_end/area_w the flag item cache was painted
// with on the last committed frame, so the trim's scrim and the gestures ride
// the same basis the flag pixels do. The warm spp is the q the span
// (vp_end - vp_start) over area_w gives back (recovered_painter_spp,
// warp_frame_map_view.h) — the flags' OWN samples-per-pixel (the span over the
// effective waveform width the item render used), exact on the committing
// frame. Cold (area_w == 0,
// nothing promoted yet) falls back to the live viewport span at the effective
// waveform width, bit-for-bit the pre-mirror hit-test live basis.
ItemViewportBasis item_viewport_basis(const AppState& app,
                                                const GuiAudio& audio) {
    ItemViewportBasis b;
    if (app.displayed_area_w > 0) {
        b.vp_start_frame = app.displayed_vp_start;
        b.vp_end_frame   = app.displayed_vp_end;
        b.area_w         = app.displayed_area_w;
        b.lattice_origin = app.displayed_lattice_origin;
    } else {
        const GuiRect area = waveform_area(app);
        const double  spp  = current_samples_per_pixel(app, audio);
        b.vp_start_frame = app.viewport_start_sample;
        b.vp_end_frame   = viewport_end_sample(b.vp_start_frame, spp, area.w);
        b.area_w         = area.w;
        b.lattice_origin = app.viewport_lattice_origin;
    }
    b.vp_start = static_cast<double>(b.vp_start_frame);
    b.spp = recovered_painter_spp(b.vp_end_frame - b.vp_start_frame,
                                  b.area_w);
    return b;
}

SweepHighlightColumns sweep_highlight_columns(const AppState& app,
                                              const GuiAudio& audio) {
    // Contract at the declaration (app_state.h).
    const RegionDragState& d = app.region_drag;
    if (!d.active || !d.moved) return SweepHighlightColumns{};
    const GuiRect area = waveform_area(app);
    if (area.w <= 0 || area.h <= 0) return SweepHighlightColumns{};
    double lo = 0.0;
    double hi = 0.0;
    if (d.select) {
        if (d.pen_x < 0.0) return SweepHighlightColumns{};
        lo = std::min(d.anchor_x, d.pen_x);
        hi = std::max(d.anchor_x, d.pen_x);
        lo += static_cast<double>(area.x);
        hi += static_cast<double>(area.x);
    } else {
        if (!d.wrote_trim) return SweepHighlightColumns{};
        // The trim's one chain, the scrim's own edges (trim_scrim_columns).
        const TrimScrimColumns t = trim_scrim_columns(
            app, audio, static_cast<double>(app.trim.begin_frame),
            static_cast<double>(app.trim.end_frame));
        if (!t.valid) return SweepHighlightColumns{};
        lo = t.lo;
        hi = t.hi;
    }
    if (hi <= lo) return SweepHighlightColumns{};
    return SweepHighlightColumns{lo, hi};
}

namespace {
// A SOURCE FRAME AS A REAL NUMBER IN THE DISPLAYED DOMAIN (the contract at
// trim_scrim_columns' declaration): a whole frame's image is
// displayed_trim_ms' own; a fractional one stands between its two whole
// neighbors' images by its fraction, and one past either end of the song's
// frames on the nearest pair's line. At a whole frame inside the song the
// fraction is 0 (or 1 at the last frame) and the sum is the image exactly.
double shown_trim_ms(double frame,
                     const std::vector<WarpFrameMapSegment>* map,
                     int64_t total) {
    if (total < 2) return displayed_trim_ms(0, map);
    const int64_t lo = static_cast<int64_t>(std::clamp(
        std::floor(frame), 0.0, static_cast<double>(total - 2)));
    const double d0 = displayed_trim_ms(lo, map);
    const double d1 = displayed_trim_ms(lo + 1, map);
    return d0 + (frame - static_cast<double>(lo)) * (d1 - d0);
}
} // namespace

TrimScrimColumns trim_scrim_columns(const AppState& app,
                                    const GuiAudio& audio, double begin,
                                    double end) {
    // Contract at the declaration (app_state.h): the item basis, the
    // displayed map, each bound's displayed image (shown_trim_ms: a whole
    // frame through displayed_trim_ms exactly), the bounds' exact places at
    // the basis's effective width, the span cut to the strip
    // (trim_span_columns), each edge held to the area.
    const GuiRect area = waveform_area(app);
    if (area.w <= 0 || area.h <= 0) return TrimScrimColumns{};
    const ItemViewportBasis basis = item_viewport_basis(app, audio);
    if (basis.area_w <= 0 || basis.spp <= 0.0 ||
        basis.vp_end_frame <= basis.vp_start_frame)
        return TrimScrimColumns{};
    const std::vector<WarpFrameMapSegment>& dmap =
        displayed_or_live_target_map(app, audio);
    const std::vector<WarpFrameMapSegment>* map_arg =
        dmap.empty() ? nullptr : &dmap;
    const int64_t total = audio.total_frames();
    const auto bound_column = [&](double frame) {
        return trim_bound_column(shown_trim_ms(frame, map_arg, total),
                                 basis.vp_start_frame, basis.vp_end_frame,
                                 basis.lattice_origin, basis.area_w);
    };
    const TrimSpanColumns s = trim_span_columns(bound_column(begin),
                                                bound_column(end),
                                                basis.area_w);
    // THE SONG'S WALLS through the very same expression, the pair
    // [0, total − 1] (the declaration): a bound on its wall's frame gives the
    // same double.
    const TrimSpanColumns walls = trim_span_columns(
        bound_column(0.0),
        bound_column(static_cast<double>(std::max<int64_t>(total - 1, 0))),
        basis.area_w);
    const double w = static_cast<double>(basis.area_w);
    const double x0 = static_cast<double>(area.x);
    TrimScrimColumns out;
    out.valid   = true;
    out.lo      = x0 + std::clamp(s.lo, 0.0, w);
    out.hi      = x0 + std::clamp(s.hi, 0.0, w);
    out.wall_lo = x0 + std::clamp(walls.lo, 0.0, w);
    out.wall_hi = x0 + std::clamp(walls.hi, 0.0, w);
    return out;
}

// THE MOVES' ASK — contract at the declaration (app_state.h; render.h's
// FlagWidthMotions, A MOVE, the rule).
void ask_flag_moves(AppState& app, std::vector<FlagMoveRow> rows,
                    const FlagMoveBasis& basis,
                    const std::vector<FlagWidthMotions::Move>& running) {
    // UNDER A HELD KEY'S RUN THE MOVE IS PACED (render.h's A MOVE, UNDER A
    // HELD KEY'S RUN; canvas_scroll.h's THE PACED SHARE): asked also with
    // the system's animations off, the hand's own motion being none of
    // them.
    const bool paces = act_is_paced_run_step(app);
    if ((!gui_animators_enabled() && !paces) || !(basis.change > 0.0)) return;
    FlagWidthMotions& m = app.flag_widths;
    std::stable_sort(rows.begin(), rows.end(),
                     [](const FlagMoveRow& a, const FlagMoveRow& b) {
                         return a.to.frame != b.to.frame
                                    ? a.to.frame < b.to.frame
                                    : a.to.ordinal < b.to.ordinal;
                     });
    for (const FlagMoveRow& r : rows) {
        if (m.moves.size() >= FlagWidthMotions::kCapacity) return;
        const FlagWidthMotions::Move* was = nullptr;
        for (const FlagWidthMotions::Move& mv : running)
            if (mv.key.listing == r.to.listing && mv.key.frame == r.from_frame &&
                mv.key.ordinal == r.from_rank) {
                was = &mv;
                break;
            }
        const bool goes_on = was != nullptr && !was->held;
        const double to = frame_to_paint_sample(
            static_cast<double>(r.to.frame),
            basis.to_map != nullptr ? basis.to_map : basis.map);
        const double from =
            goes_on ? was->spring.value
                    : frame_to_paint_sample(static_cast<double>(r.from_frame),
                                            basis.map);
        if (!goes_on && from == to) continue;
        FlagWidthMotions::Move mv;
        mv.key = r.to;
        mv.act = m.act;
        if (paces) {
            // THE STEP'S LEG (act_run_leg): the ride it continues is the
            // Move already in the air on this marker — what a paced one had
            // left, its clock —, and the pace the travel from the place as
            // shown over the leg's time. The spring only carries the place
            // (step_paced_place steps it); no SpringForce runs.
            // THE RIDE IS THE PREDECESSOR'S OWN SPRING'S only where that
            // spring is what moves it: a Move not held, or a held paced one
            // no flight has engaged (the hold at a song's wall, stepped on
            // its own leg, GuiInputHandler::step_flag_widths). One a flight
            // carries has its ride in that flight, which the leg reads.
            double         left = 0.0;
            GuiSpringClock clock{};
            if (was != nullptr &&
                (goes_on || (was->paced && !was->engaged))) {
                clock = was->spring.clock();
                if (was->paced && was->spring.velocity != 0.0)
                    left = std::fabs(was->spring.final_position -
                                     was->spring.value) /
                           std::fabs(was->spring.velocity);
            }
            const GuiRunLeg leg = act_run_leg(app, left, clock);
            mv.paced = leg.time > 0.0;
            if (mv.paced) {
                mv.spring.hand_over(to, from, (to - from) / leg.time,
                                    basis.change, leg.clock);
                mv.leg_from = from;
            }
        }
        if (!mv.paced) {
            if (goes_on) mv.spring = was->spring;
            mv.spring.animate_to(to, from, basis.change);
        }
        mv.anchored = was != nullptr && was->painted;
        mv.x_from = mv.anchored
                        ? was->painted_x
                        : (basis.spp > 0.0
                               ? displayed_x_at(from, basis.vp_start,
                                                basis.spp, basis.origin)
                               : 0.0);
        // A REWRITTEN ROW'S LABEL (FlagWidthMotions::Move's `rewritten`):
        // the key its flag was painted under before the act, for the pass.
        mv.rewritten = r.rewritten;
        mv.was       = CueKey{r.to.listing, r.from_frame, r.from_rank};
        m.moves.push_back(mv);
    }
}

TrimShownPair trim_shown_pair(const AppState& app) {
    // Contract at the declaration (app_state.h).
    const AppState::TrimScrimMotion& m = app.trim_scrim;
    if (m.seated && m.tab == app.active_tab_view)
        return TrimShownPair{m.begin.value, m.end.value};
    return TrimShownPair{static_cast<double>(app.trim.begin_frame),
                         static_cast<double>(app.trim.end_frame)};
}

TrimFlagPlaces trim_flag_places(const AppState& app, const GuiAudio& audio) {
    // Contract at the declaration (app_state.h): trim_scrim_columns' chain,
    // its places unclamped — each flag's place AT REST (the begin bound's
    // frame's exact place, and the exact place of End's landing frame, the
    // trim's last frame, a frame of the displayed domain placed as the
    // cursor's is, displayed_x_at), moved by what its shown bound stands
    // from its stored one in the displayed domain (shown_trim_ms, the
    // scrim's own reading of a real frame).
    const GuiRect area = waveform_area(app);
    if (area.w <= 0 || area.h <= 0) return TrimFlagPlaces{};
    const ItemViewportBasis basis = item_viewport_basis(app, audio);
    if (basis.area_w <= 0 || basis.spp <= 0.0 ||
        basis.vp_end_frame <= basis.vp_start_frame)
        return TrimFlagPlaces{};
    const std::vector<WarpFrameMapSegment>& dmap =
        displayed_or_live_target_map(app, audio);
    const std::vector<WarpFrameMapSegment>* map_arg =
        dmap.empty() ? nullptr : &dmap;
    const auto place = [&](double displayed) {
        return trim_bound_column(displayed, basis.vp_start_frame,
                                 basis.vp_end_frame, basis.lattice_origin,
                                 basis.area_w)
            .x;
    };
    const double x0 = static_cast<double>(area.x);
    const int64_t total = audio.total_frames();
    const TrimShownPair shown = trim_shown_pair(app);
    // A BOUND'S DISPLAYED OFFSET FROM ITS STORE: 0 exactly at rest (the
    // shown bound is the store's to the bit), so the rest places are the
    // store's to the bit.
    const auto moved = [&](double shown_frame, int64_t stored) {
        const double s = static_cast<double>(stored);
        return shown_frame == s ? 0.0
                                : shown_trim_ms(shown_frame, map_arg, total) -
                                      shown_trim_ms(s, map_arg, total);
    };
    TrimFlagPlaces out;
    out.valid = true;
    out.begin = x0 + place(displayed_trim_ms(app.trim.begin_frame, map_arg) +
                           moved(shown.begin, app.trim.begin_frame));
    // END'S LANDING FRAME IS A LIVE FRAME: on its shown place while the
    // map's blend lives (shown_sample_of_live_frame; canvas_scroll.h's THE
    // MAP'S BLEND), the frame itself at rest.
    out.end   = x0 + place(shown_sample_of_live_frame(
                               app, static_cast<double>(trim_flag_landing_frame(
                                        app, audio, GuiTrimFlag::End))) +
                           moved(shown.end, app.trim.end_frame));
    return out;
}

bool trim_flags_stand(const AppState& app, const GuiAudio& audio) {
    return !app.loading && audio.total_frames() > 0 &&
           trim_stands_in_view(app);
}

bool trim_flag_playhead_rests(const AppState& app, const GuiAudio& audio,
                              GuiTrimFlag f) {
    if (f == GuiTrimFlag::None || !trim_flags_stand(app, audio)) return false;
    const TrimShownPair shown = trim_shown_pair(app);
    const bool at_rest =
        f == GuiTrimFlag::End
            ? shown.end == static_cast<double>(app.trim.end_frame)
            : shown.begin == static_cast<double>(app.trim.begin_frame);
    return at_rest && playhead_rides_move(app) == nullptr &&
           playhead_rests_on_flag(
               app, shown_sample_of_live_frame(
                        app, static_cast<double>(
                                 trim_flag_landing_frame(app, audio, f))));
}

GuiTrimFlag trim_flag_under_playhead(const AppState& app,
                                     const GuiAudio& audio) {
    const GuiTrimFlag f = app.trim_flag_selected;
    return trim_flag_playhead_rests(app, audio, f) ? f : GuiTrimFlag::None;
}

namespace {
// THE REACH (trim_scrim_min_visible_change's interval form): the source
// distance from `at` to the nearest place on the side `dir` (+1 ahead, −1
// behind) whose painted image (shown_trim_ms) stands `q` displayed frames
// from at's own — infinity where none does (a flat end). shown_trim_ms is
// linear between whole frames and on its end pairs' lines past the song's
// ends, and non-decreasing, so a binary search over the whole frames finds
// the frame whose segment crosses the level and the segment's own line
// gives the place.
double trim_scrim_reach(double at, int dir, double q,
                        const std::vector<WarpFrameMapSegment>* map,
                        int64_t total) {
    constexpr double kNone = std::numeric_limits<double>::infinity();
    if (total < 2) return kNone;
    const auto S = [&](double v) { return shown_trim_ms(v, map, total); };
    const int64_t last = total - 1;
    const double here = S(at);
    if (dir > 0) {
        const double level = here + q;
        const int64_t first = static_cast<int64_t>(std::clamp(
            std::ceil(at), 0.0, static_cast<double>(last)));
        if (S(static_cast<double>(last)) < level) {
            const double m = S(static_cast<double>(last)) -
                             S(static_cast<double>(last - 1));
            if (!(m > 0.0)) return kNone;
            const double v = static_cast<double>(last) +
                             (level - S(static_cast<double>(last))) / m;
            return v - at;
        }
        int64_t lo = first, hi = last;   // the smallest k with S(k) >= level
        while (lo < hi) {
            const int64_t mid = lo + (hi - lo) / 2;
            if (S(static_cast<double>(mid)) >= level) hi = mid;
            else lo = mid + 1;
        }
        const double k = static_cast<double>(lo);
        const double a = std::max(k - 1.0, at);
        const double sa = S(a);
        const double sk = S(k);
        if (!(sk > sa)) return k - at;
        return a + (level - sa) * (k - a) / (sk - sa) - at;
    }
    const double level = here - q;
    const int64_t first = static_cast<int64_t>(std::clamp(
        std::floor(at), 0.0, static_cast<double>(last)));
    if (S(0.0) > level) {
        const double m = S(1.0) - S(0.0);
        if (!(m > 0.0)) return kNone;
        const double v = (level - S(0.0)) / m;
        return at - v;
    }
    int64_t lo = 0, hi = first;          // the largest k with S(k) <= level
    while (lo < hi) {
        const int64_t mid = lo + (hi - lo + 1) / 2;
        if (S(static_cast<double>(mid)) <= level) lo = mid;
        else hi = mid - 1;
    }
    const double k = static_cast<double>(lo);
    const double b = std::min(k + 1.0, at);
    const double sk = S(k);
    const double sb = S(b);
    if (!(sb > sk)) return at - k;
    return at - (k + (level - sk) * (b - k) / (sb - sk));
}
} // namespace

double trim_scrim_min_visible_change(const AppState& app,
                                     const GuiAudio& audio, double at) {
    // Contract at the declaration (app_state.h).
    const int64_t total = audio.total_frames();
    if (total <= 0) return 0.0;
    const ItemViewportBasis basis = item_viewport_basis(app, audio);
    if (!(basis.spp > 0.0)) return 0.0;
    const double quarter_px = basis.spp / 4.0;   // displayed frames
    const std::vector<WarpFrameMapSegment>& dmap =
        displayed_or_live_target_map(app, audio);
    const std::vector<WarpFrameMapSegment>* map_arg =
        dmap.empty() ? nullptr : &dmap;
    // THE LOCAL FORM: a quarter px over the raw map's steeper slope of the
    // end's two sides (the identity's 1).
    double local = quarter_px;
    if (map_arg) {
        const double q = std::clamp(at, 0.0, static_cast<double>(total - 1));
        const double here = map_source_to_target(q, dmap);
        const double ahead = map_source_to_target(q + 1.0, dmap) - here;
        const double behind = here - map_source_to_target(q - 1.0, dmap);
        const double slope = std::max(ahead, behind);
        if (!(slope > 0.0)) return 0.0;
        local = quarter_px / slope;
    }
    // THE INTERVAL'S FORM: the reach each side to a painted image a quarter
    // px from the end's, as the visible change whose value threshold is
    // exactly that reach.
    const double reach =
        std::min(trim_scrim_reach(at, +1, quarter_px, map_arg, total),
                 trim_scrim_reach(at, -1, quarter_px, map_arg, total));
    return std::min(local, reach / kSpringValueThresholdMultiplier);
}

GuiRect sweep_highlight_rect(const AppState& app, const GuiAudio& audio) {
    // The span's bounding cells over the canvas's rows (the declaration).
    const SweepHighlightColumns s = sweep_highlight_columns(app, audio);
    if (s.empty()) return GuiRect{};
    const GuiRect area = waveform_area(app);
    const int x0 = static_cast<int>(std::floor(s.x0));
    const int x1 = static_cast<int>(std::ceil(s.x1));
    return GuiRect{x0, area.y, x1 - x0, area.h};
}

// WHETHER THE POINT STANDS ON THE FLAG AS PAINTED (FlagHitRect, render.h;
// architect 2026-12-03: the whole flag is its marker's press): inside its
// box as clipped to the waveform's columns, half-open, and not in a round
// corner's cut-away — the corner's r x r square of the unclipped box less
// the quarter disc about its inner corner, the round box's own shape
// (coverage_of_round_box, coverage_stamp.h).
static bool point_on_flag_rect(const FlagHitRect& r, double px, double py) {
    if (!(px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h))
        return false;
    const auto cut_away = [&](double cx, double cy, double rad, bool right,
                              bool bottom) {
        if (rad <= 0.0) return false;
        const bool in_x = right ? px > cx : px < cx;
        const bool in_y = bottom ? py > cy : py < cy;
        if (!in_x || !in_y) return false;
        const double dx = px - cx;
        const double dy = py - cy;
        return dx * dx + dy * dy > rad * rad;
    };
    const double y0 = r.y;
    const double y1 = r.y + r.h;
    const RoundBoxRadii& k = r.radii;
    return !cut_away(r.box_x0 + k.top_left, y0 + k.top_left, k.top_left,
                     false, false) &&
           !cut_away(r.box_x1 - k.top_right, y0 + k.top_right, k.top_right,
                     true, false) &&
           !cut_away(r.box_x1 - k.bottom_right, y1 - k.bottom_right,
                     k.bottom_right, true, true) &&
           !cut_away(r.box_x0 + k.bottom_left, y1 - k.bottom_left,
                     k.bottom_left, false, true);
}

// The topmost published flag rect under the point, or nullptr — the ONE walk
// both public answers below take, so "which marker" and "which cell of its
// label" cannot disagree: it reads the lane pass's stash alone.
//
// A FLAG IS ITS BOX AS PAINTED (FlagHitRect, render.h; architect
// 2026-12-03), and the walk follows the flag painter's own order
// (render.cpp's paint_cues, left to right): flags share pixels only where a
// flag's next neighbor stands nearer than the stub's width (render.h's
// kFlagStubU) — a coincident pair, or two places under 4 U apart at an
// overview zoom — so the earlier is held to the stub under the later, which
// paints over it, and the RIGHTMOST — the later — under the point is on top.
//
// THE POINT IS THE POINTER'S REAL PLACE (architect 2026-11-15, the no-grid
// arc: "yes, I'd like to move to fractional hitboxes."): the rects stand on
// their marks' exact x (paint_cues' publication) and are tested half-open
// against the real point, never against the pixel that holds it.
static const FlagHitRect* topmost_flag_rect(const AppState& app,
                                            double mouse_x, double mouse_y) {
    for (auto it = app.flag_hit_rects.rbegin();
         it != app.flag_hit_rects.rend(); ++it)
        if (point_on_flag_rect(*it, mouse_x, mouse_y)) return &*it;
    return nullptr;
}

MarkerCell hit_test_flag_cell(const AppState& app, const GuiAudio& audio,
                              double mouse_x, double mouse_y) {
    (void)audio;
    const FlagHitRect* r = topmost_flag_rect(app, mouse_x, mouse_y);
    // THE PAINTER'S OWN BOUNDARIES, never a re-derivation: each is the pen
    // of the segment it introduces, and each collapses onto the flag's right
    // edge where that segment shows no text (FlagHitRect's contract), so the
    // walk from the rightmost segment inward can only answer a segment with
    // text — a cell-less label answers Payload everywhere by construction.
    if (!r) return MarkerCell::Payload;
    const double x = mouse_x;
    if (x >= r->iter_upper_boundary_x) return MarkerCell::Upper;
    if (x >= r->iter_lower_boundary_x) return MarkerCell::Lower;
    return MarkerCell::Payload;
}

const FlagHitRect* hit_test_flag_rect(const AppState& app, double mouse_x,
                                      double mouse_y) {
    return topmost_flag_rect(app, mouse_x, mouse_y);
}

GuiTrimFlag trim_flag_at(const AppState& app, const GuiAudio& audio,
                         double x, double y) {
    // Contract at the declaration (app_state.h): End over Begin, each as
    // painted, the markers' one test.
    if (!trim_flags_stand(app, audio)) return GuiTrimFlag::None;
    const FlagHitRect& e = app.trim_flag_hits[1];
    if (e.marker_index >= 0 && point_on_flag_rect(e, x, y))
        return GuiTrimFlag::End;
    const FlagHitRect& b = app.trim_flag_hits[0];
    if (b.marker_index >= 0 && point_on_flag_rect(b, x, y))
        return GuiTrimFlag::Begin;
    return GuiTrimFlag::None;
}

// THE LISTING (the contract at the declaration): FNV-1a over the `h`
// view's six words — the walk source, the index, the local index, the
// reading, the generation and the column — the top bit set.
uint64_t marker_lane_listing(const AppState& app) {
    if (!app.history_mode.active)
        return static_cast<uint64_t>(
            static_cast<unsigned char>(app.active_markers_view));
    uint64_t h = 1469598103934665603ull;
    const auto fold = [&](uint64_t v) {
        for (int i = 0; i < 8; ++i) {
            h ^= (v >> (8 * i)) & 0xFFu;
            h *= 1099511628211ull;
        }
    };
    fold(static_cast<uint64_t>(app.history_mode.source));
    fold(static_cast<uint64_t>(app.history_mode.index));
    fold(static_cast<uint64_t>(app.history_mode.local_index));
    fold(static_cast<uint64_t>(app.history_mode.compare()));
    fold(static_cast<uint64_t>(app.history_mode.generation));
    fold(static_cast<uint64_t>(static_cast<unsigned char>(
        app.active_markers_view)));
    return h | (1ull << 63);
}

int hit_test_flag(const AppState& app, const GuiAudio& audio,
                  double mouse_x, double mouse_y) {
    (void)audio;
    // THE PAINTER'S STASH IS THE HIT GEOMETRY (2026-08-01). A marker box
    // is as wide as its SHAPED label, so there is no formula to re-derive it
    // from — recomputing here would mean a second HarfBuzz pass that could
    // disagree with the pixels. The flag-cache rebuild publishes
    // app.flag_hit_rects as it paints — staged, and promoted at the frame that
    // blits the surface it drew (architect 2026-09-24; contract at the field)
    // — which also settles the event-synchronised-hit-geometry question
    // outright: the rects ARE the rects on screen, on the displayed basis
    // those pixels were laid out against, flipping at the blit rather than by
    // two derivations agreeing.
    //
    // Cold (nothing painted yet) the stash is empty and nothing is clickable,
    // which is the honest answer: a flag with no pixels has no box to grab.
    //
    // THE SHAPE IS THE FLAG AS PAINTED (architect 2026-12-03: the whole
    // flag is its marker's press, its drag's grab, its hover and its double
    // tap): its box and its round corners (point_on_flag_rect).
    //
    // Z-ORDER is the flag painter's (topmost_flag_rect above): the rightmost
    // on top. Selection lifts nothing (it is the flag's look, not a
    // z-rule), so this is the whole arbitration.
    const FlagHitRect* r = topmost_flag_rect(app, mouse_x, mouse_y);
    return r ? r->marker_index : -1;
}

// THE STEM IS POINTER-INERT in all contexts (architect 2026-08-12): the
// flag box is the marker's one pointer surface, and the marker_stem record
// is the playhead's line's tone alone.

// THE WALK'S SEAT — contract at the declaration (app_state.h).
int marker_walk_current_stop(const AppState& a, const GuiAudio& audio,
                             int focus, int64_t playhead) {
    // Both columns through the one store selector pair
    // (active_marker_count / active_marker_time_frame, app_state.h).
    const int n = active_marker_count(a);
    if (focus < 0 || focus >= n) return -1;
    const int64_t src_f = active_marker_time_frame(a, focus);
    return source_frame_to_active_domain(a, audio, src_f) == playhead
               ? focus
               : -1;
}

// A MARKER'S LANDED IMAGE: marker `i` of the active store at the cursor a
// land on it seats (land_playhead_on_marker's two helpers), the one term
// the coincidence scan and the focus's test below compare.
static int64_t landed_image(const AppState& a, const GuiAudio& audio,
                            int i) {
    return clamp_playhead_to_live_domain(
        source_frame_to_active_domain(a, audio, active_marker_time_frame(a, i)),
        a, audio);
}

// THE COINCIDENCE SCAN — contract at the declaration (app_state.h); the rule
// at auto_select_marker_at_playhead (input_pointer.cpp).
int coincident_marker_at(const AppState& a, const GuiAudio& audio,
                         int64_t playhead) {
    const int n = active_marker_count(a);
    for (int i = 0; i < n; ++i)
        if (landed_image(a, audio, i) == playhead) return i;
    return -1;
}

// THE PLAYHEAD ON THE FOCUS — contract at the declaration (app_state.h).
bool playhead_coincides_with_focus(const AppState& a, const GuiAudio& audio) {
    const int focus = a.last_selected_marker;
    return marker_focus_standing(a) && focus < active_marker_count(a) &&
           landed_image(a, audio, focus) == a.playhead_cursor_sample;
}

// THE LANE'S FLAGS UNDER THE PLAYHEAD — contract at the declaration
// (app_state.h); the predicate, playhead_rests_on_flag, is the header's.
void playhead_flags(const AppState& a,
                    const std::vector<WarpFrameMapSegment>* displayed_map,
                    std::vector<int>& out) {
    out.clear();
    if (a.history_mode.active) {
        // The view's items, each at its one frame as the history lane
        // paints it (render_history_diff_flags).
        const AppState::HistoryMode& h = a.history_mode;
        for (std::size_t i = 0; i < h.flags.size(); ++i)
            if (playhead_rests_on_flag(
                    a, frame_to_paint_sample(
                           static_cast<double>(h.flags[i].time_frame),
                           displayed_map)))
                out.push_back(static_cast<int>(i));
        return;
    }
    // Each marker at the place its flag is painted at: a dragged one at its
    // overlay's proposal (DragOverlay::effective_time, the painter's own
    // read), the frame the tow seats the playhead on
    // (MarkerDragOps::apply_drag_motion), so the flag the playhead rides
    // stays under it through the drag.
    const int n = active_marker_count(a);
    for (int i = 0; i < n; ++i) {
        double frame = static_cast<double>(active_marker_time_frame(a, i));
        if (a.drag.active) {
            const std::vector<int>& idx = a.drag.dragging_markers;
            for (std::size_t k = 0; k < idx.size(); ++k)
                if (idx[k] == i && k < a.drag.moveable_times.size())
                    frame = a.drag.moveable_times[k];
        }
        if (playhead_rests_on_flag(a,
                                   frame_to_paint_sample(frame, displayed_map)))
            out.push_back(i);
    }
}

// THE LIVE TAB'S LANDING — contract at the declaration (app_state.h); the
// memo and its key at AppState::MarkerWalkLandingCache.
int marker_walk_landing(const AppState& a, const GuiAudio& audio,
                        bool forward) {
    AppState::MarkerWalkLandingCache& c =
        a.marker_walk_landing_cache[forward ? 1 : 0];
    const char      markers_view = a.active_markers_view;
    const char      audio_view   = a.active_audio_view;
    const long long warp_gen     = a.warpmarkers.generation();
    const long long phase_gen    = a.phaseresetmarkers.generation();
    const double    scale        = a.engine_settings.scale;
    const int       sample_rate  = audio.sample_rate();
    const long      total_frames = static_cast<long>(audio.total_frames());
    const int       focus        = a.last_selected_marker;
    const int64_t   playhead     = a.playhead_cursor_sample;
    // The scale compares as the live map's own cache compares it (==), so a
    // hit here is a hit there.
    if (c.valid && c.markers_view == markers_view &&
        c.audio_view == audio_view && c.warp_gen == warp_gen &&
        c.phase_reset_gen == phase_gen && c.scale == scale &&
        c.sample_rate == sample_rate && c.total_frames == total_frames &&
        c.focus == focus && c.playhead == playhead)
        return c.landing;
    c.landing = marker_walk_landing_from(a, audio, forward, focus, playhead);
    c.markers_view    = markers_view;
    c.audio_view      = audio_view;
    c.warp_gen        = warp_gen;
    c.phase_reset_gen = phase_gen;
    c.scale           = scale;
    c.sample_rate     = sample_rate;
    c.total_frames    = total_frames;
    c.focus           = focus;
    c.playhead        = playhead;
    c.valid           = true;
    return c.landing;
}

// THE ENTERED TAB'S LANDING — contract and the argument that it is the
// step's own answer at the declaration (app_state.h): the entry's clamp, the
// entry's auto-select scan, the one landing body.
int marker_walk_landing_on_entry(const AppState& a, const GuiAudio& audio,
                                 int64_t parked_playhead, bool forward) {
    const int64_t playhead =
        clamp_playhead_to_live_domain(parked_playhead, a, audio);
    return marker_walk_landing_from(a, audio, forward,
                                    coincident_marker_at(a, audio, playhead),
                                    playhead);
}

// Promoted from a lambda in main(). The captured `app`
// reference is now an explicit argument.
// THE MARKER WALK'S LANDING, ITS ONE BODY — contract at the declaration
// (app_state.h). This body is Selection::cycle_selection's own scan, hoisted
// whole on 2026-08-30 so the act and the walk key's face read one
// landing; the act calls it and selects what it returns.
int marker_walk_landing_from(const AppState& a, const GuiAudio& audio,
                             bool forward, int focus, int64_t playhead) {
    const std::vector<GuiWarpMarker>& warp_vec = a.warpmarkers.markers();
    const std::vector<GuiPhaseResetMarker>& phase_reset_vec =
        a.phaseresetmarkers.markers();
    const int n = active_marker_count(a);
    // frame_of / is_disabled are only asked for indices in [0, n), so an
    // empty store simply yields no candidate. Frames are read in the ACTIVE
    // domain — source view is the identity, target view forward-translates
    // through the live map — so they compare with the playhead's frame.
    auto frame_of = [&](int i) -> int64_t {
        return source_frame_to_active_domain(a, audio,
                                             active_marker_time_frame(a, i));
    };
    // The warp side asks the one participation owner (effective_disabled); a
    // phase reset reads its own bit (the column has no labels).
    auto is_disabled = [&](int i) -> bool {
        switch (a.active_markers_view) {
            case 'W': return effective_disabled(warp_vec, i);
            case 'P': return phase_reset_vec[i].disabled;
        }
        return false;
    };
    // The playhead frame is the sole cycle anchor. Strict frame inequalities
    // in the scan prevent re-landing on the stop being stood on; markers
    // sharing one active-domain frame are traversed by the in-group step so
    // every member is reachable (stacks are legal at rest). Disabled markers
    // are skipped as if absent. Trim bounds are not stops.
    const int64_t ph_f = playhead;
    // Current stop: the focused marker when it sits on the playhead frame (a
    // playhead moved elsewhere breaks the equality and disables the in-group
    // step naturally) — the ONE seat owner above.
    const int cur_marker = marker_walk_current_stop(a, audio, focus, playhead);
    // In-group step first: one place within the shared frame in the walk
    // direction (ascending index forward, descending backward).
    if (cur_marker >= 0) {
        if (forward) {
            for (int i = cur_marker + 1; i < n; ++i) {
                if (frame_of(i) != ph_f) break;   // frame-sorted: group ends
                if (is_disabled(i)) continue;
                return i;
            }
        } else {
            for (int i = cur_marker - 1; i >= 0; --i) {
                if (frame_of(i) != ph_f) break;
                if (is_disabled(i)) continue;
                return i;
            }
        }
    }
    // Frame scan: the nearest enabled marker strictly past the playhead in
    // the walk direction — frame-sorted, so the first in-direction hit is it.
    if (forward) {
        for (int i = 0; i < n; ++i) {
            if (frame_of(i) > ph_f && !is_disabled(i)) return i;
        }
    } else {
        for (int i = n - 1; i >= 0; --i) {
            if (frame_of(i) < ph_f && !is_disabled(i)) return i;
        }
    }
    return -1;   // nothing ahead
}

PayloadEligibility payload_eligibility(const AppState& app,
                                       const GuiAudio& audio, int idx) {
    using E = PayloadEligibility;
    if (idx < 0) return E::NoResolvedValue;
    // THE COLUMN: the value pair is the WARP column's alone — a phase reset
    // carries no tempo.
    if (app.active_markers_view != 'W') return E::NoResolvedValue;
    const auto& mv = app.warpmarkers.markers();
    if (idx >= static_cast<int>(mv.size())) return E::NoResolvedValue;
    const auto& m = mv[idx];
    // This gates the VALUE PAIR — Ctrl+Shift+J, which copies the focused
    // marker's resolved value, and Ctrl+J, which jumps to the marker that value
    // came from — a marker's OWN value being written on its flag regardless
    // of eligibility. NEITHER ACT MAY REPORT A TEMPO THE RENDER NEVER
    // APPLIES. In the order asked:
    //   * A COINCIDENT MEMBER IS ELIGIBLE, ANY KIND, ENABLED OR DISABLED
    //     (architect 2026-11-17: "they both get 1.0 as their effective
    //     tempo"): its effective value IS 1.00 — the render's own plain 1.00
    //     owner for an enabled member, what it would be for a disabled one —
    //     so the copy reads "1.00", the render's truth, and the composer
    //     names no source (resolved_marker_payload, warp_frame_map_build.h).
    //     The membership is the red-flag cache's own `collapsed` set, the
    //     parser classifier's verdict (warp_coincident_members); the cache
    //     keys on the audio identity, which is why the gate takes it. Asked
    //     FIRST because the two refusals below exist only where the render
    //     would not apply the marker's value, and a member's value is applied
    //     (or would be) as 1.00 whatever its kind or bit;
    //   * the DISABLED marker — resolve_warp_markers_for_render drops it
    //     outright (its own flag alone, 2026-10-29; a ref under a
    //     disabled definition is live, normalized to 1.00 with no source)
    //     — asked of the one owner effective_disabled (warpmarkers.h), the
    //     same call the diff lane, the sweep and the group step read;
    //   * an OWNER has no resolved value to reach for — its flag shows its
    //     number — so only a pass or a ref goes on.
    // Iteration mode is not a term (2026-09-02): a marker that has a
    // resolved value keeps it under the mode. A ref whose definition is
    // missing entirely stays Eligible — resolved_marker_payload reads it out
    // as the render's own 1.00 normalization — and a ref whose walk has no
    // successor composes the empty string, which both acts refuse, so it
    // never surfaces a stale tempo.
    const std::set<int>& collapsed = warp_red_flag_set_cached(
        app, audio.sample_rate(),
        static_cast<long>(audio.total_frames())).collapsed;
    if (collapsed.count(idx)) return E::Eligible;
    if (effective_disabled(mv, idx)) return E::NoResolvedValue;
    if (!(m.tempo_inherits || !m.label_ref.empty()))
        return E::NoResolvedValue;
    return E::Eligible;
}

bool payload_eligible_marker(const AppState& app, const GuiAudio& audio,
                             int idx) {
    return payload_eligibility(app, audio, idx) == PayloadEligibility::Eligible;
}

// THE VALUE'S SOURCE MARKER — the contract and the two readers are at the
// declaration (app_state.h). The composer's out-parameter is written on its
// two success paths and nowhere else (its own contract), so the sentinel
// seeded here comes back unchanged wherever no marker is named; the empty
// payload and the out-of-store belt are the jump's own three-way test,
// answered as one "no source" here.
//
// MEMOIZED AT THE OWNER (2026-09-01): one of the two readers is Jump to
// Defining Marker's FACE (jump_to_value_source_actionable), which the KEYS
// section asks on every tick (ui_snapshot.cpp's write_keys), so during
// playback it would re-run the marker copy and the parser composer at tick
// cadence on an answer that had not changed. The key
// is exactly what this body reads (the fields are at
// AppState::ValueSourceMarkerCache): the focused index, the sample rate (the
// coincidence's millisecond, 2026-11-17), the
// warp store's generation — the store's own change token, which the red-flag
// memos and the flag-cache fingerprint key on already, and which the A/B tabs
// cannot dodge because they share this one store — and the frame count. No
// mutator calls an invalidation; a stale key is the whole invalidation.
int value_source_marker(const AppState& app, const GuiAudio& audio) {
    const int sample_rate = audio.sample_rate();
    const int64_t total_frames = audio.total_frames();
    const int idx = app.last_selected_marker;
    const auto& mv = app.warpmarkers.markers();
    AppState::ValueSourceMarkerCache& c = app.value_source_marker_cache;
    const long long gen = app.warpmarkers.generation();
    if (c.valid && c.markers_gen == gen && c.focus == idx &&
        c.sample_rate == sample_rate && c.total_frames == total_frames) {
        return c.source;
    }
    int answer = -1;
    if (idx >= 0 && idx < static_cast<int>(mv.size())) {
        int source = -1;
        const std::string payload = resolved_marker_payload(
            slice_to_warp_markers(mv), idx, sample_rate, total_frames,
            &source);
        if (!payload.empty() && source >= 0 &&
            source < static_cast<int>(mv.size())) {
            answer = source;
        }
    }
    c.valid        = true;
    c.markers_gen  = gen;
    c.focus        = idx;
    c.sample_rate  = sample_rate;
    c.total_frames = total_frames;
    c.source       = answer;
    return answer;
}
