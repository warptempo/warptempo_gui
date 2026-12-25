#include "warp_frame_map_view.h"

#include "app_state.h"
#include "audio.h"
#include "gui_display_context.h"
#include "waveform_gain.h"   // kWaveformGainVersion, the gain field
#include "warp_frame_map_build.h"   // resolve_warp_markers_for_render, build_warp_frame_map
#include "engine/engine_geometry.h"  // kN, kRs — the phase-reset lattice
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

// GUI target-view warp_frame_map helpers, split out of warp_frame_map_build.cpp so the
// build core (resolve_warp_markers_for_render / build_warp_frame_map / the
// phase-reset assembly) carries no AppState dependency and lives in
// the parser sources. These helpers stay GUI-side: they read the
// live AppState marker store and the active display context, and own the
// memoized target-view cache. Declarations remain in warp_frame_map_view.h.

std::vector<WarpFrameMapSegment> build_target_view_warp_frame_map(
    const std::vector<GuiWarpMarker>& markers,
    double scale,
    int sample_rate,
    long total_frames,
    std::string* error_out,
    std::vector<MarkerForRender>* resolved_out) {
    // Trim is render-time, not view-time — target view paints the WHOLE song,
    // and build_warp_frame_map builds the whole-song map, matching the
    // paint_handler construction so hit-test math and waveform paint walk the
    // same segment list. This overload always builds directly and is the entry
    // point for a caller-supplied marker list; live-state consumers go
    // through target_view_warp_frame_map_cached.
    // A build failure (tripwire-class only — the resolver above is a total
    // normalizer that resolves every ambiguous arrangement to tempo 1.00 and
    // cannot fail) returns the empty map and reports the message through
    // error_out. The empty map paints as identity; the cache records the
    // error so readers can tell the failed build apart from a legitimate
    // identity state.
    if (error_out) error_out->clear();
    if (resolved_out) resolved_out->clear();
    auto resolved = resolve_warp_markers_for_render(
        slice_to_warp_markers(markers), sample_rate, total_frames);
    auto r = build_warp_frame_map(
        resolved, scale, sample_rate, total_frames);
    if (!r) {
        if (error_out) *error_out = std::move(r.error());
        return {};
    }
    // The list the map was built from, for the caller that keeps it (the
    // declaration: the cache's, read by the tempo drag's begin).
    if (resolved_out) *resolved_out = std::move(resolved);
    return std::move(*r);
}

const TargetWarpFrameMapCache& target_view_warp_frame_map_cached(
    const AppState& app, int sample_rate, long total_frames) {
    TargetWarpFrameMapCache& c = app.target_warp_frame_map_cache;
    const long long gen = app.warpmarkers.generation();
    const double scale  = app.engine_settings.scale;
    if (c.valid && c.markers_gen == gen && c.scale == scale &&
        c.sample_rate == sample_rate && c.total_frames == total_frames) {
        return c;
    }
    c.warp_frame_map = build_target_view_warp_frame_map(
        app.warpmarkers.markers(), scale, sample_rate, total_frames,
        &c.build_error, &c.resolved);
    c.hash         = warp_frame_map_hash(c.warp_frame_map);
    c.tgt_total_frames = target_total_frames_for_map(
        static_cast<int64_t>(total_frames), c.warp_frame_map);
    c.markers_gen  = gen;
    c.scale        = scale;
    c.sample_rate  = sample_rate;
    c.total_frames = total_frames;
    c.valid        = true;
    return c;
}

TempoCentsPlacement tempo_cents_placing_frame(
    const std::vector<MarkerForRender>& resolved,
    const std::vector<std::size_t>& carriers, int64_t frame, double wanted,
    int64_t lo_cents, int64_t hi_cents, double scale, long sample_rate,
    long total_frames) {
    // The rule, the monotonicity and the cost are at the declaration.
    const auto single = [&](int64_t cents) {
        return TempoCentsPlacement{cents, cents, cents, wanted, wanted};
    };
    if (carriers.empty() || carriers.front() >= resolved.size())
        return single(lo_cents);   // no governor's slot: the begin refuses first
    const int64_t standing = resolved[carriers.front()].tempo_cents;
    if (lo_cents >= hi_cents) return single(lo_cents);
    std::vector<MarkerForRender> trial = resolved;
    bool refused = false;
    const auto image = [&](int64_t cents) {
        for (std::size_t slot : carriers)
            if (slot < trial.size()) trial[slot].tempo_cents = cents;
        const auto map =
            build_warp_frame_map(trial, scale, sample_rate, total_frames);
        if (!map) {
            refused = true;
            return wanted;
        }
        return map_source_to_target(static_cast<double>(frame), *map);
    };
    // THE WALLS FIRST: the candidate's image falls as the cents rise (the
    // list's monotonicity under one binding, the declaration), so the highest
    // cent's image is the leftmost place there is and the lowest's the
    // rightmost. PAST A WALL THE PAIR IS THE WALL'S CENT AND ITS INNER
    // NEIGHBOR, one more build for the neighbor's image.
    const double at_hi = image(hi_cents);
    if (refused) return single(standing);
    if (at_hi >= wanted) {
        const double at_in = image(hi_cents - 1);
        if (refused) return single(standing);
        return TempoCentsPlacement{hi_cents, hi_cents - 1, hi_cents, at_in,
                                   at_hi};
    }
    const double at_lo = image(lo_cents);
    if (refused) return single(standing);
    if (at_lo <= wanted) {
        const double at_in = image(lo_cents + 1);
        if (refused) return single(standing);
        return TempoCentsPlacement{lo_cents, lo_cents, lo_cents + 1, at_lo,
                                   at_in};
    }
    // THE BISECTION, its invariant image(below) > wanted >= image(above):
    // it ends on two neighboring cents with the wanted place between their
    // images, and the nearer is the answer.
    int64_t below    = lo_cents;
    int64_t above    = hi_cents;
    double  at_below = at_lo;
    double  at_above = at_hi;
    while (above - below > 1) {
        const int64_t mid    = below + (above - below) / 2;
        const double  at_mid = image(mid);
        if (refused) return single(standing);
        if (at_mid > wanted) {
            below    = mid;
            at_below = at_mid;
        } else {
            above    = mid;
            at_above = at_mid;
        }
    }
    return TempoCentsPlacement{
        (at_below - wanted) <= (wanted - at_above) ? below : above, below,
        above, at_below, at_above};
}

std::vector<WarpFrameMapSegment> tempo_candidate_map(
    const std::vector<MarkerForRender>& resolved,
    const std::vector<std::size_t>& carriers, int64_t cents, double scale,
    long sample_rate, long total_frames) {
    // The rule is at the declaration.
    std::vector<MarkerForRender> trial = resolved;
    for (std::size_t slot : carriers)
        if (slot < trial.size()) trial[slot].tempo_cents = cents;
    auto map = build_warp_frame_map(trial, scale, sample_rate, total_frames);
    if (!map) return {};
    return std::move(*map);
}

namespace {

// THE RESOLVED LIST'S SLOT ON A FRAME, or none (tempo_carrier_slots'
// declaration says why the frame names the slot).
std::optional<std::size_t> resolved_slot_on_frame(
        const std::vector<MarkerForRender>& resolved, int64_t frame) {
    const auto it = std::lower_bound(
        resolved.begin(), resolved.end(), frame,
        [](const MarkerForRender& m, int64_t f) { return m.time_frame < f; });
    if (it == resolved.end() || it->time_frame != frame) return std::nullopt;
    return static_cast<std::size_t>(it - resolved.begin());
}

}  // namespace

std::vector<std::size_t> tempo_carrier_slots(
    const AppState& app, const std::vector<MarkerForRender>& resolved,
    int index, int sample_rate, long total_frames) {
    // The rule and the walk's terms are at the declaration.
    std::vector<std::size_t> carriers;
    const std::vector<GuiWarpMarker>& mv = app.warpmarkers.markers();
    const int n = static_cast<int>(mv.size());
    if (index < 0 || index >= n) return carriers;
    const std::optional<std::size_t> own = resolved_slot_on_frame(
        resolved, mv[static_cast<std::size_t>(index)].time_frame);
    if (!own) return carriers;
    carriers.push_back(*own);
    const std::set<int>& members =
        warp_red_flag_set_cached(app, sample_rate, total_frames).collapsed;
    for (int i = index + 1; i < n; ++i) {
        const GuiWarpMarker& m = mv[static_cast<std::size_t>(i)];
        if (effective_disabled(mv, i)) continue;
        if (members.count(i)) break;
        if (!m.label_ref.empty()) continue;
        if (!m.tempo_inherits) break;
        if (const std::optional<std::size_t> slot =
                resolved_slot_on_frame(resolved, m.time_frame))
            carriers.push_back(*slot);
    }
    return carriers;
}

uint64_t warp_frame_map_hash(const std::vector<WarpFrameMapSegment>& map) {
    // The rule is at the declaration.
    if (map.empty()) return 0;
    uint64_t h = 0xcbf29ce484222325ULL;
    for (const auto& s : map) {
        h ^= std::bit_cast<uint64_t>(s.src_frame);
        h *= 0x100000001b3ULL;
        h ^= std::bit_cast<uint64_t>(s.tgt_frame);
        h *= 0x100000001b3ULL;
    }
    return h;
}

std::vector<WarpFrameMapSegment> blend_warp_frame_maps(
    const std::vector<WarpFrameMapSegment>& from,
    const std::vector<WarpFrameMapSegment>& to, double s) {
    // The rule and the monotonicity's proof are at the declaration.
    std::vector<WarpFrameMapSegment> out;
    if (from.empty() || to.empty()) return out;
    // THE UNION OF THE SOURCE BREAKPOINTS, ascending, each once (both lists
    // strictly ascending in src_frame).
    std::vector<double> xs;
    xs.reserve(from.size() + to.size());
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < from.size() || j < to.size()) {
        if (j == to.size() ||
            (i < from.size() && from[i].src_frame < to[j].src_frame)) {
            xs.push_back(from[i++].src_frame);
        } else if (i == from.size() || to[j].src_frame < from[i].src_frame) {
            xs.push_back(to[j++].src_frame);
        } else {
            xs.push_back(from[i].src_frame);
            ++i;
            ++j;
        }
    }
    // EACH MAP'S IMAGE OF EVERY UNION BREAKPOINT.
    std::vector<double> y0(xs.size());
    std::vector<double> y1(xs.size());
    for (std::size_t k = 0; k < xs.size(); ++k) {
        y0[k] = map_source_to_target(xs[k], from);
        y1[k] = map_source_to_target(xs[k], to);
    }
    // THE HOLD: s kept inside the nearest limit at which a segment's blended
    // slope reaches zero (the declaration's proof); lo <= 0 and hi >= 1, the
    // two maps' slopes being non-negative.
    double lo = -std::numeric_limits<double>::infinity();
    double hi = std::numeric_limits<double>::infinity();
    for (std::size_t k = 0; k + 1 < xs.size(); ++k) {
        const double dx = xs[k + 1] - xs[k];
        const double a0 = (y0[k + 1] - y0[k]) / dx;
        const double a1 = (y1[k + 1] - y1[k]) / dx;
        if (a1 < a0)      hi = std::min(hi, 1.0 + a1 / (a0 - a1));
        else if (a1 > a0) lo = std::max(lo, -a0 / (a1 - a0));
    }
    const double h = std::min(std::max(s, lo), hi);
    out.reserve(xs.size());
    for (std::size_t k = 0; k < xs.size(); ++k)
        out.push_back(WarpFrameMapSegment{xs[k], (1.0 - h) * y0[k] + h * y1[k]});
    return out;
}

const WarpRedFlagCache& warp_red_flag_set_cached(
    const AppState& app, int sample_rate, long total_frames) {
    WarpRedFlagCache& c = app.warp_red_flag_cache;
    const long long gen = app.warpmarkers.generation();
    if (c.valid && c.markers_gen == gen &&
        c.sample_rate == sample_rate && c.total_frames == total_frames) {
        return c;
    }

    c.red.clear();
    c.collapsed.clear();
    c.coincident_run_firsts.clear();
    // Slice once — marker_effective and marker_effectively_disabled are
    // parser-domain and read no GUI-only fields. This resolves the COMMITTED
    // store, so a marker drag (which writes app.drag.moveable_times, not the
    // store, until commit) shows no red-flag change until release.
    const std::vector<WarpMarker> mv =
        slice_to_warp_markers(app.warpmarkers.markers());
    const int n = static_cast<int>(mv.size());

    // Pass 1 — THE COINCIDENT RUNS: warp_coincident_members
    // (warp_frame_map_build.h) OWNS the rule — the same frame or under one
    // millisecond from a neighbor, disabled rows counted (architect
    // 2026-11-17: "if two warp markers are struck in the gui, both should
    // render as 1.0 in the parser/engine") — and the render resolver's
    // stage 2 consults the same classifier, so the render's verdict and this
    // strike cannot drift. Every member strikes; the same verdict is kept
    // apart in `collapsed` for the act and face readers (the field's own
    // contract, warp_frame_map_view.h). THE RUNS' FIRST MEMBERS ride the same
    // walk (the field's contract): a member opens a run unless the
    // classifier's own pair test joins it to the row before.
    const std::vector<char> members = warp_coincident_members(mv, sample_rate);
    for (int k = 0; k < n; ++k) {
        if (members[static_cast<size_t>(k)]) {
            c.red.insert(k);
            c.collapsed.insert(k);
            const size_t i = static_cast<size_t>(k);
            if (k == 0 || !warp_frames_coincide(mv[i - 1].time_frame,
                                                mv[i].time_frame, sample_rate))
                c.coincident_run_firsts.push_back(k);
        }
    }

    // Pass 2 — the label-ref 1.00 fallback: marker_effective is the silent
    // per-marker resolution the display surfaces use; it reports the render's
    // normalization fallback as source_idx == -1 with a reason. Three cases
    // redden: a dangling label ref (reason UndefinedLabel — a disabled
    // definition's references among them, participation being each marker's
    // own flag (2026-10-29), and a coincident member's references, the
    // member holding no label for the render, 2026-11-17),
    // a reference to a label two live definitions hold (reason
    // AmbiguousLabel, 2026-10-29) and an extreme-ratio label ref (reason
    // ExtremeRatio). A MEMBER'S OWN REASON, Coincident, is not asked: pass 1
    // struck it already, so the reason test keeps it out of this count. NO
    // PASS reddens here: the
    // inheritance walk skips label refs to the owner behind them (architect
    // 2026-09-13, resolve_inherited_tempo), so no pass normalizes; a pass that
    // inherits from a synthetic prior (the frame-0 seed or a member's 1.00
    // owner) carries source_idx -1 with reason None and is excluded by the
    // reason test. An owner resolves to its own index (>= 0), never caught
    // here. Effectively-disabled markers do not render and are excluded.
    for (int k = 0; k < n; ++k) {
        if (marker_effectively_disabled(mv, static_cast<size_t>(k))) continue;
        const MarkerEffective me =
            marker_effective(mv, k, sample_rate, total_frames);
        if (me.source_idx != -1) continue;
        if (me.reason == MarkerEffective::NormalizedReason::UndefinedLabel ||
            me.reason == MarkerEffective::NormalizedReason::AmbiguousLabel ||
            me.reason == MarkerEffective::NormalizedReason::ExtremeRatio)
            c.red.insert(k);
    }

    // Pass 2b — THE AMBIGUOUS LABEL'S DEFINITIONS (architect 2026-10-29: "now
    // they both get struck, as do all the label references. I think that's
    // the sane fallback"): every live definition that is no coincident member
    // whose label another such definition holds, warp_ambiguous_label_defs'
    // verdict (warp_frame_map_build.h) — the same projection and the same
    // definition count the resolver's stage 5 reads, so the strike on the
    // definitions and the render's refusal to honor them cannot drift. A
    // disabled definition is never marked: it fades, it does not strike.
    const std::vector<char> ambiguous =
        warp_ambiguous_label_defs(mv, sample_rate);
    for (int k = 0; k < n; ++k) {
        if (ambiguous[static_cast<size_t>(k)]) c.red.insert(k);
    }

    c.markers_gen  = gen;
    c.sample_rate  = sample_rate;
    c.total_frames = total_frames;
    c.valid        = true;
    return c;
}

bool waveform_magnified(const AppState& app) {
    // THE LAMP ALONE DECIDES, in both audio views, on every column and at
    // every zoom: Waveform Magnification lit is magnified, dark flat (the
    // open seats it from the device key `lit_lamps`,
    // GuiInputHandler::seat_waveform_magnification). The rule, and why the
    // lamp needs no readiness term of its own, are at the declaration.
    return app.show_waveform_magnification;
}

double waveform_magnify_share(const AppState& app) {
    // The rule is at the declaration.
    const GuiSpring& spring = app.magnify_spring;
    if (spring.running) return spring.value;
    return waveform_magnified(app) ? 1.0 : 0.0;
}

// The words name PICTURES, not the lamp (waveform_gain_word's rule): the lit
// picture's word is the version, so the word 0 names the raw picture alone.
static_assert(kWaveformGainVersion >= 1, "the lit picture's word is never zero");
uint64_t waveform_gain_fingerprint(const AppState& app) {
    return waveform_gain_word(waveform_magnify_share(app));
}

// Definition; the descriptive comment lives at the declaration in
// warp_frame_map_view.h. Exposed (non-anonymous) so main.cpp's viewport snap
// in clamp_viewport_start takes its `q` from the same source as the click
// placement — one grid for viewport and markers.
double painter_samples_per_pixel(const AppState& app, const GuiAudio& audio,
                                 const GuiRect& area) {
    return painter_samples_per_pixel_at_level(app, audio, area,
                                              app.zoom_level);
}

double painter_samples_per_pixel_at_level(const AppState& app,
                                          const GuiAudio& audio,
                                          const GuiRect& area, double level) {
    if (area.w <= 0) return 0.0;
    return painter_quantized_spp(
        current_samples_per_pixel_at_level(app, audio, level));
}

// The displayed frame the stem painters place `source_frame` at — the
// painters' exact shape (frame_to_paint_sample in render.cpp): nearbyint the
// source frame; in the TargetLive domain forward-map and nearbyint the map
// output. The column and the exact place below both stand it on the
// basis's lattice.
static double painted_displayed_frame(
    const AppState& app, const GuiAudio& audio, double source_frame,
    const std::vector<WarpFrameMapSegment>& warp_frame_map) {
    const GuiDisplayContext& ctx = active_display_context(app, audio);
    double ms = std::nearbyint(source_frame);
    if (ctx.domain != GuiDisplayDomain::Source && !warp_frame_map.empty()) {
        ms = std::nearbyint(map_source_to_target(ms, warp_frame_map));
    }
    return ms;
}

int painted_column_of_source_frame_on_basis(
    const AppState& app, const GuiAudio& audio, double source_frame,
    const std::vector<WarpFrameMapSegment>& warp_frame_map,
    double vp_start, double spp, int64_t lattice_origin) {
    if (spp <= 0.0) return 0;
    return displayed_column_at(
        painted_displayed_frame(app, audio, source_frame, warp_frame_map),
        vp_start, spp, lattice_origin);
}

double painted_x_of_source_frame_on_basis(
    const AppState& app, const GuiAudio& audio, double source_frame,
    const std::vector<WarpFrameMapSegment>& warp_frame_map,
    double vp_start, double spp, int64_t lattice_origin) {
    if (spp <= 0.0) return 0.0;
    return displayed_x_at(
        painted_displayed_frame(app, audio, source_frame, warp_frame_map),
        vp_start, spp, lattice_origin);
}

bool source_frame_off_right_edge(const AppState& app, const GuiAudio& audio,
                                 int64_t source_frame) {
    // The rule is at the declaration.
    const GuiRect area = waveform_area(app);
    if (area.w <= 0) return false;
    const double q = painter_samples_per_pixel(app, audio, area);
    if (q <= 0.0) return false;
    const int col = painted_column_of_source_frame_on_basis(
        app, audio, static_cast<double>(source_frame),
        displayed_or_live_target_map(app, audio),
        static_cast<double>(max_viewport_start_grid(app, audio)), q,
        // The right wall rests on the frame-0 lattice (the rule at the
        // declaration): its origin is 0.
        /*lattice_origin=*/0);
    return col >= area.w;
}

int64_t phase_reset_lead_in_source_frame(const AppState& a,
                                         const GuiAudio& audio,
                                         int64_t point) {
    // The rule is at the declaration (app_state.h).
    if (a.active_audio_view == 'T') {
        const int64_t lead_in =
            std::max<int64_t>(0, point - kPhaseResetLeadInSamples);
        return active_domain_to_source_frame(a, audio, lead_in);
    }
    // SOURCE VIEW: forward to the target image through the live map, rounded
    // to a whole target frame as the S -> T switch rounds the playhead, the
    // same subtraction, and back to a whole source frame. An empty map (a
    // build the tripwire class refused) is the identity both ways.
    const auto& map = target_view_warp_frame_map_cached(
        a, audio.sample_rate(),
        static_cast<long>(audio.total_frames())).warp_frame_map;
    const double t = std::nearbyint(map_source_to_target(
        static_cast<double>(std::max<int64_t>(0, point)), map));
    const double lead_in = std::max(
        0.0, t - static_cast<double>(kPhaseResetLeadInSamples));
    return snap_authored_frame(map_target_to_source(lead_in, map));
}

int64_t drop_at_playhead_source_frame(const AppState& a,
                                      const GuiAudio& audio) {
    // The rule is at the declaration (app_state.h).
    const int64_t ph = a.playhead_cursor_sample;
    if (a.active_markers_view != 'P') {
        // THE MARKER WALL, total - 1 (the one wall both columns share,
        // GuiWarpMarkersOps::drop_marker): in source view the playhead's own
        // clamp keeps it and this is a no-op; in target view the playhead
        // rests on the TARGET total's clamp, and where the song's tail plays
        // at half speed or slower its last target frame comes back through
        // the map's inverse within half a frame of the source's end and
        // snaps ONE PAST the wall. The drop there lands on the wall.
        const int64_t wall =
            std::max<int64_t>(0, static_cast<int64_t>(audio.total_frames()) - 1);
        return std::min(active_domain_to_source_frame(a, audio, ph), wall);
    }
    return phase_reset_lead_in_source_frame(a, audio, ph);
}

bool drop_at_playhead_off_edge(const AppState& a, const GuiAudio& audio) {
    // The rule is at the declaration (app_state.h).
    return source_frame_off_right_edge(
        a, audio, drop_at_playhead_source_frame(a, audio));
}

bool warp_marker_in_vicinity_of(const AppState& app, int sample_rate,
                                int64_t source_frame) {
    // The rule is at the declaration (warp_frame_map_view.h). The store is
    // ascending by time_frame (GuiMarkerStore), so the frame's nearest
    // markers are the first at or past it and the one before that.
    const std::vector<GuiWarpMarker>& wv = app.warpmarkers.markers();
    const auto at = std::lower_bound(
        wv.begin(), wv.end(), source_frame,
        [](const GuiWarpMarker& m, int64_t f) { return m.time_frame < f; });
    if (at != wv.end() &&
        warp_frames_coincide(at->time_frame, source_frame, sample_rate))
        return true;
    return at != wv.begin() &&
           warp_frames_coincide(std::prev(at)->time_frame, source_frame,
                                sample_rate);
}

bool drop_at_playhead_coincides(const AppState& a, const GuiAudio& audio) {
    // The rule is at the declaration (app_state.h).
    if (a.active_markers_view == 'P') return false;
    return warp_marker_in_vicinity_of(
        a, audio.sample_rate(), drop_at_playhead_source_frame(a, audio));
}

int64_t authored_frame_at_x_on_basis(
    const AppState& app, const GuiAudio& audio, double x,
    const std::vector<WarpFrameMapSegment>& warp_frame_map,
    int64_t vp_start, double spp, int64_t lattice_origin) {
    if (spp <= 0.0) return 0;
    const GuiDisplayContext& ctx = active_display_context(app, audio);
    // The displayed frame under the real place, unrounded (the pen acts' one
    // conversion). Both arms take their whole frame through
    // snap_authored_frame, the sole double-to-authored conversion.
    const double g = displayed_frame_at_x(x, static_cast<double>(vp_start),
                                          spp, lattice_origin);
    if (ctx.domain != GuiDisplayDomain::Source && !warp_frame_map.empty()) {
        // Target view: the real target-domain time, floored at 0, through
        // the inverse map at full precision; the map is monotone increasing,
        // so the target-domain direction is the source-domain direction.
        return snap_authored_frame(
            map_target_to_source(g < 0.0 ? 0.0 : g, warp_frame_map));
    }
    return snap_authored_frame(g);
}

// The single reader of app.active_audio_view for DOMAIN QUERIES (see
// gui_display_context.h for the ruling and the mode-logic carve-out). The
// two arms are the view rule.
const GuiDisplayContext& active_display_context(const AppState& app,
                                                const GuiAudio& audio) {
    // Function-local static storage, refreshed on every call. The GUI
    // loop is single-threaded, and warp_frame_map aliases the app-owned
    // cache exactly as the direct cache callers do — valid until a
    // changed-key rebuild.
    static GuiDisplayContext ctx;
    static const std::vector<WarpFrameMapSegment> kIdentityMap;
    if (app.active_audio_view == 'T') {
        // Live target view: the memoized target-view map is the
        // translation, and the displayed total is the built map's target
        // total — source total when the map cannot build (the cache's
        // tgt_total_frames is only > 0 for a built map).
        const TargetWarpFrameMapCache& c = target_view_warp_frame_map_cached(
            app, audio.sample_rate(),
            static_cast<long>(audio.total_frames()));
        ctx.domain = GuiDisplayDomain::TargetLive;
        ctx.warp_frame_map = &c.warp_frame_map;
        ctx.domain_total_frames = (c.tgt_total_frames > 0)
            ? c.tgt_total_frames
            : audio.total_frames();
    } else {
        // Source view: identity, source total.
        ctx.domain = GuiDisplayDomain::Source;
        ctx.warp_frame_map = &kIdentityMap;
        ctx.domain_total_frames = audio.total_frames();
    }
    ctx.sample_rate = audio.sample_rate();
    return ctx;
}

// Translate through a display context. A Source-domain context
// is identity outright; the TargetLive domain inlines the forward / inverse
// map math (map_source_to_target / map_target_to_source) against the
// context's OWN map — the live context's, in both directions.
// Sites translating against an explicit caller-supplied map
// (a proposed pre-commit marker list) use the explicit-map pixel-anchoring
// helpers instead. The empty-map path (the unbuildable-target fallthrough)
// stays identity — map_source_to_target / map_target_to_source are identity on
// an empty map.
int64_t source_frame_to_active_domain(const AppState& app, const GuiAudio& audio,
                                      int64_t source_frame) {
    const GuiDisplayContext& ctx = active_display_context(app, audio);
    if (ctx.domain == GuiDisplayDomain::Source) return source_frame;
    const size_t q = (source_frame < 0)
        ? static_cast<size_t>(0)
        : static_cast<size_t>(source_frame);
    return static_cast<int64_t>(
        std::nearbyint(map_source_to_target(q, *ctx.warp_frame_map)));
}

int64_t active_domain_to_source_frame(const AppState& app, const GuiAudio& audio,
                                      int64_t domain_frame) {
    const GuiDisplayContext& ctx = active_display_context(app, audio);
    if (ctx.domain == GuiDisplayDomain::Source) return domain_frame;
    const size_t q = (domain_frame < 0)
        ? static_cast<size_t>(0)
        : static_cast<size_t>(domain_frame);
    return snap_authored_frame(map_target_to_source(q, *ctx.warp_frame_map));
}

// -- THE PHASE-RESET LATTICE ------------------------------------------------
//
// The contracts (the lockstep warning, the translation rule and the wall
// rules) are at the declarations in warp_frame_map_view.h; what
// follows is the arithmetic.

int64_t phase_reset_window_centre_frame(
    int64_t m, const std::vector<WarpFrameMapSegment>& map) {
    const double window_start =
        map_target_to_source(static_cast<double>(m * kRs), map) -
        static_cast<double>(kN) / 2.0;
    return std::llrint(window_start) + kN / 2;
}

int64_t phase_reset_seed_frame_index(
    int64_t reset_source_frame,
    const std::vector<WarpFrameMapSegment>& map) {
    // seed(S) = max{ m : centre(m) <= S }, expressed THROUGH the centre owner
    // so the search and the cell frames below cannot drift apart.
    const auto seeds_at_or_before = [&](int64_t m) {
        return phase_reset_window_centre_frame(m, map) <= reset_source_frame;
    };
    const double t_reset = map_source_to_target(
        static_cast<double>(reset_source_frame), map);
    int64_t m = std::max<int64_t>(
        0, static_cast<int64_t>(std::floor(t_reset / static_cast<double>(kRs))));
    while (m > 0 && !seeds_at_or_before(m)) --m;
    while (seeds_at_or_before(m + 1)) ++m;
    return m;
}

int64_t phase_reset_hop_step_frame(
    int64_t reset_source_frame, int k,
    const std::vector<WarpFrameMapSegment>& map) {
    // The identity cell is the resting store itself, byte for byte — no
    // arithmetic, so no rounding can move a reset the user did not ask to move.
    if (k == 0) return reset_source_frame;
    const int64_t m0 = phase_reset_seed_frame_index(reset_source_frame, map);
    const int64_t m  = m0 + k;
    // NO FRAME OF THE PIECE SEEDS BELOW WINDOW 0 (every authored frame >= 0
    // seeds at m >= 0), so a step that far left answers the frame just below
    // the piece: the walls read it as off the piece and the nudge's clamp
    // lands it on frame 0. It is answered explicitly because the map clamps
    // every negative target to its first source frame, which would otherwise
    // read as a landing inside the piece.
    if (m < 0) return -1;
    // THE TRANSLATION: k hops of the target domain, taken from the reset's own
    // target image, so its offset inside its window travels with it.
    const double t = map_source_to_target(
        static_cast<double>(reset_source_frame), map);
    const double t_landed = t + static_cast<double>(k) * static_cast<double>(kRs);
    const int64_t landed = snap_authored_frame(map_target_to_source(t_landed, map));
    // THE MEANING WINS OVER THE ROUNDING: the frames seeding at m are
    // [C(m), C(m+1) - 1], and the landing is clamped into them so the step
    // changes the seed by exactly k. The interval is never empty on a real
    // map (a hop is at least kRs/16 = 64 source frames under the value
    // brackets); the max is a belt that answers C(m) if it ever were.
    const int64_t lo = phase_reset_window_centre_frame(m, map);
    const int64_t hi =
        std::max(lo, phase_reset_window_centre_frame(m + 1, map) - 1);
    return std::clamp(landed, lo, hi);
}

const std::vector<WarpFrameMapSegment>& live_warp_frame_map(
    const AppState& app, const GuiAudio& audio) {
    return target_view_warp_frame_map_cached(
               app, audio.sample_rate(),
               static_cast<long>(audio.total_frames())).warp_frame_map;
}

PhaseHopWindow phase_reset_hop_window(const AppState& app,
                                      const GuiAudio& audio, int idx) {
    PhaseHopWindow out;
    const std::vector<GuiPhaseResetMarker>& pv =
        app.phaseresetmarkers.markers();
    const int n = static_cast<int>(pv.size());
    // Degenerate subject: the identity-only window, which is what every caller
    // reads as "nothing but the resting cell is legal here".
    if (idx < 0 || idx >= n) return out;

    const std::vector<WarpFrameMapSegment>& map = live_warp_frame_map(app, audio);
    const int64_t rest = pv[static_cast<size_t>(idx)].time_frame;
    const int64_t last_frame = audio.total_frames() - 1;

    // THE TWO WALLS THAT STAND ARE THE PIECE'S EDGES AND THE DIGIT (architect
    // 2026-09-11). A neighbouring reset is NOT a wall: two adjacent ranges may
    // cross or meet, the sweep sorts each cell's vector before the request, and
    // the ear is what catches a contortion — the same latitude coincident
    // markers have at rest. Iteration is wanted in quiet sections with few
    // resets, and a user who puts two ranges within a few hops of each other is
    // doing it deliberately.
    //
    // The two walks, outward from the identity cell, stopping at the first k
    // that breaks a wall. At most kIterHopMax landings a side, each one seed
    // search over a monotone map. Each records the INTERVAL alone: the loop's
    // own bound is the digit wall and the break is the piece edge, and no
    // reader asks which of the two closed a side (the struct says why).
    for (int k = 1; k <= kIterHopMax; ++k) {
        const int64_t f = phase_reset_hop_step_frame(rest, k, map);
        if (f > last_frame) break;
        out.k_max = k;
    }
    for (int k = -1; k >= -kIterHopMax; --k) {
        const int64_t f = phase_reset_hop_step_frame(rest, k, map);
        if (f < 0) break;
        out.k_min = k;
    }
    return out;
}
