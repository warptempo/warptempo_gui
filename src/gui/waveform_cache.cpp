#include "paint_handler.h"

#include "render.h"
#include "viewport.h"   // damage_window_top_rows
#include "text_editor.h"
#include "warp_frame_map_view.h"
#include "waveform_worker.h"
#include "warp_frame_map.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

// Waveform / flag cache production. The waveform plate's column bounds
// (worker-rendered or synchronously rebuilt), which the frame's draw list
// carries to the GPU, and the flag-rect cache's off-screen surface, which
// on_redraw blits, are produced here, away from the on-screen paint path in
// paint_handler.cpp. (The trim's scrim is the frame's list's switch,
// paint_trim_scrim, so no trim pixel is cached.) These are GuiPaintHandler
// members defined
// in a second translation unit; the class declaration and the on-screen
// paint passes live in paint_handler.{h,cpp}. Nothing here reaches the
// audio render path.

// -- next_plate_revision (2026-10-14, the GL canvas) -----------------------
//
// THE PLATE'S REVISION COUNTER (GuiPlateColumns::revision, render.h): one per
// process — a project set's cache is torn down with it, the GL canvas and its
// draw list are not — advanced on the GUI thread at each of the live slot's
// two writes, the completion swap (on_waveform_render_done) and the
// synchronous rebuild (force_synchronous_waveform_rebuild). The first value
// is 1, so 0 stays "never published".
namespace {
uint64_t next_plate_revision() {
    static uint64_t revision = 0;
    return ++revision;
}

// -- kept_row (architect 2026-11-15) ----------------------------------------
//
// THE ROW'S UPDATE (the store's rule at WaveformKeptBars, render.h): the
// kept entries of the global bars [k, k + n) of rung b's run `run`, channel
// `channel`,
// the band's rows y, h and the clamp plate_h, under the store's key (the
// caller's to have checked), or null where the producer refuses them.
//   1. The row with that key; else that channel's least recently used row
//      keyed as none of `asked` — every rung and run the same render asks of
//      the channel, this one among them — or, where every row holds one of
//      them, a new row; emptied and given the key.
//   2. The row empty, or its range and [k, k + n) sharing no bar: ONE
//      producer call over [k, k + n).
//   3. Else the entries outside [k, k + n) dropped, the missing bars left of
//      the kept range asked in one call and those right of it in one call,
//      and the row is exactly [k, k + n).
//   4. A call that refuses, or whose band is not whole, EMPTIES THE ROW and
//      fails the request: nothing partial is ever kept.
// Each call is on its own bar basis, waveform_bar_basis({b, k_a, count}) —
// the sub-range's exactness at WaveformKeptBars — into the store's scratch,
// whose capacity, like the rows', is reused, so a steady pan allocates
// nothing here past the producer's own scratch for the bars that enter.
const std::vector<WaveformColumnRows>* kept_row(
    WaveformKeptBars& kept, const GuiAudio& audio, int channel, double b,
    int run, long long k, int n, int y, int h, int plate_h,
    std::span<const WaveformKeptRung> asked, const WaveformGainCurve* gain,
    const std::vector<WarpFrameMapSegment>* warp_frame_map) {
    if (n <= 0) return nullptr;
    const auto keyed_as = [&](const WaveformKeptRow& r,
                              const WaveformKeptRung& rung) {
        return r.keyed && r.b == rung.b && r.run == rung.run && r.y == y &&
               r.h == h && r.plate_h == plate_h;
    };
    const WaveformKeptRung own{b, run};
    WaveformKeptRow* row = nullptr;
    for (WaveformKeptRow& r : kept.rows[channel])
        if (keyed_as(r, own)) {
            row = &r;
            break;
        }
    if (!row) {
        for (WaveformKeptRow& r : kept.rows[channel]) {
            if (std::any_of(asked.begin(), asked.end(),
                            [&](const WaveformKeptRung& a) {
                                return keyed_as(r, a);
                            }))
                continue;
            if (!row || (!r.keyed && row->keyed) ||
                (r.keyed == row->keyed && r.used < row->used))
                row = &r;
        }
        if (!row) row = &kept.rows[channel].emplace_back();
        row->keyed   = true;
        row->b       = b;
        row->run     = run;
        row->y       = y;
        row->h       = h;
        row->plate_h = plate_h;
        row->k_lo    = k;
        row->cols.clear();
    }
    row->used = ++kept.clock;

    std::vector<WaveformColumnRows>& cols = row->cols;
    const auto produce = [&](long long k_a, long long count) {
        WaveformBarGeometry g;
        g.b       = b;
        g.k_first = k_a;
        g.n       = static_cast<int>(count);
        return render_waveform_columns(
                   GuiRect{0, y, g.n, h}, /*col0=*/0, audio, channel,
                   waveform_bar_basis(g), gain, /*plate_w=*/g.n, plate_h,
                   warp_frame_map, kept.scratch) &&
               kept.scratch.whole;
    };
    const long long want_lo = k;
    const long long want_hi = k + n;
    const long long lo      = row->k_lo;
    const long long hi      = lo + static_cast<long long>(cols.size());
    if (cols.empty() || hi <= want_lo || want_hi <= lo) {
        if (!produce(want_lo, n)) {
            cols.clear();
            return nullptr;
        }
        cols.assign(kept.scratch.cols.begin(), kept.scratch.cols.end());
        row->k_lo = want_lo;
        return &cols;
    }
    const long long keep_lo = std::max(lo, want_lo);
    const long long keep_hi = std::min(hi, want_hi);
    cols.resize(static_cast<std::size_t>(keep_hi - lo));
    cols.erase(cols.begin(), cols.begin() + (keep_lo - lo));
    if (want_lo < keep_lo) {
        if (!produce(want_lo, keep_lo - want_lo)) {
            cols.clear();
            return nullptr;
        }
        cols.insert(cols.begin(), kept.scratch.cols.begin(),
                    kept.scratch.cols.end());
    }
    if (keep_hi < want_hi) {
        if (!produce(keep_hi, want_hi - keep_hi)) {
            cols.clear();
            return nullptr;
        }
        cols.insert(cols.end(), kept.scratch.cols.begin(),
                    kept.scratch.cols.end());
    }
    row->k_lo = want_lo;
    assert(cols.size() == static_cast<std::size_t>(n));
    return &cols;
}

// THE STORE'S KEY (WaveformKeptBars' rule, render.h): a store keyed other
// than {is_target, the map's word} drops every row and takes the key.
void key_kept_bars(WaveformKeptBars& kept, bool is_target, uint64_t hash) {
    if (!kept.keyed || kept.is_target != is_target ||
        kept.warp_frame_map_hash != hash) {
        kept.clear();
        kept.keyed               = true;
        kept.is_target           = is_target;
        kept.warp_frame_map_hash = hash;
    }
}

// -- render_blended_plate (architect 2026-12-07) ----------------------------
//
// THE PLATE UNDER THE MAP'S BLEND (render.h's THE PLATE'S BARS UNDER THE
// MAP'S BLEND owns every number and its reason; the slot's members at
// GuiPlateColumns): THE PIECES — the shown map's breakpoints at their places
// on the live map's target and on screen, the columns each piece's span
// holds, its line, its local step and there the zoom's own rung, fade band
// and weight, and the bars each of its rows' rungs must hold — then THE
// ROWS, one a run of consecutive pieces on a rung whose ranges meet a band,
// each the union of its pieces' ranges, asked of
// the kept store under the live map's key exactly as the rest road asks its
// rows (the picture's store, or in the magnification's flight both,
// mixed), or with no store of the producer whole. The bands are stored
// only where every row came back whole and some piece stands.
void render_blended_plate(GuiPlateColumns& dest, int area_w, int area_h,
                          const WaveformChannelBand& b0,
                          const WaveformChannelBand& b1, const GuiAudio& audio,
                          int64_t vp_start, int64_t lattice_origin, double q,
                          int64_t column, double share,
                          const WaveformGainCurve* curve,
                          const std::vector<WarpFrameMapSegment>& live,
                          const std::vector<WarpFrameMapSegment>& shown,
                          WaveformKeptPictures* kept_or_null,
                          bool kept_is_target, uint64_t kept_hash) {
    if (!(q > 0.0) || live.empty() || shown.empty()) return;
    const double o  = static_cast<double>(lattice_origin);
    const double k0 = std::nearbyint((static_cast<double>(vp_start) - o) / q);
    const double reach =
        (static_cast<double>(kWaveformBarHaloSubcells) - 0.5) /
        static_cast<double>(kWaveformSubcells);
    // THE KNOTS: breakpoint k's place on the live map's target, t[k], and on
    // screen, x[k], device px from the plate's left edge.
    const std::size_t kn = shown.size();
    std::vector<double> t(kn);
    std::vector<double> x(kn);
    for (std::size_t k = 0; k < kn; ++k) {
        t[k] = map_source_to_target(shown[k].src_frame, live);
        x[k] = (shown[k].tgt_frame - o) / q - k0;
    }
    // A PIECE'S RATIO, the shown map's slope over the live map's on its
    // span; the last piece's 1 (both maps run on at slope 1).
    const auto ratio = [&](std::size_t k) {
        return k + 1 < kn ? (shown[k + 1].tgt_frame - shown[k].tgt_frame) /
                                (t[k + 1] - t[k])
                          : 1.0;
    };
    // THE FIRST STANDING PIECE, run on to the plate's left edge.
    std::size_t first = 0;
    while (first + 1 < kn && !(ratio(first) > 0.0)) ++first;
    const auto column_at = [&](double edge) {
        return static_cast<int>(std::clamp(
            std::ceil(edge - 0.5), 0.0, static_cast<double>(area_w)));
    };
    // A RUNG'S ROW: the union of the ranges a run of its pieces asks —
    // consecutive standing pieces on one rung whose ranges meet or overlap
    // share a row; a piece after another rung's, or whose range stands off
    // the row's by a bar or more (a piece between them held no column, its
    // live span unread), starts the rung's next run, so the row is
    // contiguous and holds only bars its pieces read. `last` the standing
    // piece that last asked each row.
    std::vector<std::size_t> last;
    const auto rung_of = [&](double b, long long lo, long long hi) {
        const std::size_t piece = dest.pieces.size();
        int runs = 0;
        for (std::size_t i = 0; i < dest.rungs.size(); ++i) {
            GuiPlateColumns::Rung& r = dest.rungs[i];
            if (r.b != b) continue;
            ++runs;
            if (last[i] + 1 != piece) continue;
            const long long r_hi = r.k_first + r.n - 1;
            if (lo > r_hi + 1 || hi + 1 < r.k_first) continue;
            r.k_first = std::min(r.k_first, lo);
            r.n = static_cast<int>(std::max(r_hi, hi) - r.k_first + 1);
            last[i] = piece;
            return static_cast<int>(i);
        }
        dest.rungs.push_back(GuiPlateColumns::Rung{
            b, runs, lo, static_cast<int>(hi - lo + 1)});
        last.push_back(piece);
        return static_cast<int>(dest.rungs.size()) - 1;
    };
    for (std::size_t k = first; k < kn; ++k) {
        const int lo = k == first ? 0 : column_at(x[k]);
        const int hi = k + 1 == kn ? area_w : column_at(x[k + 1]);
        if (hi <= lo) continue;
        // A piece holding a column has a ratio over 0: past the first, a
        // ratio of 0 is two knots on one place, a span that holds none.
        const double r = ratio(k);
        assert(r > 0.0);
        const double m  = r / q;
        const double qe = q / r;
        const double b  = waveform_bar_frames(qe, column);
        if (!(b > 0.0)) continue;
        const WaveformFadeBand fade = waveform_fade_band(qe, column);
        // THE RANGE RULE (waveform_bar_geometry's) under the piece's line
        // over its columns and the reach: the lower bracket of the leftmost
        // subcolumn centre through the upper bracket of the rightmost.
        const auto range = [&](double rb, long long& f, long long& l) {
            const auto centre_index = [&](double px) {
                return (t[k] + (px - x[k]) / m) / rb - 0.5;
            };
            double fd = std::floor(
                centre_index(static_cast<double>(lo) - reach));
            const double ld = std::floor(centre_index(
                                  static_cast<double>(hi) + reach)) + 1.0;
            if (fd < 0.0) fd = 0.0;
            if (ld < fd) return false;
            f = static_cast<long long>(fd);
            l = static_cast<long long>(ld);
            return true;
        };
        long long mf = 0, ml = 0, ff = 0, fl = 0;
        if (!range(b, mf, ml)) continue;
        if (fade.in_band && !range(b * 0.5, ff, fl)) continue;
        GuiPlateColumns::Piece p;
        p.x_lo   = lo;
        p.x_hi   = hi;
        p.x_at   = x[k];
        p.t_at   = t[k];
        p.m      = m;
        p.main   = rung_of(b, mf, ml);
        p.fine   = fade.in_band ? rung_of(b * 0.5, ff, fl) : -1;
        p.weight = fade.wf;
        dest.pieces.push_back(p);
    }
    if (dest.pieces.empty()) return;
    // THE ROWS. The magnification's share as the rest road reads it.
    const bool mixed = share != 0.0 && share != 1.0;
    const WaveformGainCurve* const gain = mixed ? nullptr : curve;
    const WaveformChannelBand bands[2] = {b0, b1};
    std::vector<WaveformKeptRung> asked;
    asked.reserve(dest.rungs.size());
    for (const GuiPlateColumns::Rung& r : dest.rungs)
        asked.push_back(WaveformKeptRung{r.b, r.run});
    WaveformBandColumns lit_row;
    for (int c = 0; c < 2; ++c) {
        GuiPlateColumns::Band& band = dest.band[c];
        band.rung_rows.resize(dest.rungs.size());
        bool whole = true;
        for (std::size_t i = 0; i < dest.rungs.size() && whole; ++i) {
            const GuiPlateColumns::Rung& r = dest.rungs[i];
            WaveformBandColumns& out = band.rung_rows[i];
            const GuiRect area{0, bands[c].y, r.n, bands[c].h};
            if (kept_or_null) {
                const auto store_row =
                    [&](const std::vector<WaveformColumnRows>& row) {
                        out.y_lo   = area.y;
                        out.y_hi   = area.y + area.h;
                        out.col_lo = 0;
                        out.col_hi = static_cast<int>(row.size());
                        out.whole  = true;
                        out.cols.assign(row.begin(), row.end());
                    };
                const auto row_of = [&](WaveformKeptBars& kept,
                                        const WaveformGainCurve* g) {
                    key_kept_bars(kept, kept_is_target, kept_hash);
                    return kept_row(kept, audio, c, r.b, r.run, r.k_first,
                                    r.n, area.y, area.h, area_h, asked, g,
                                    &live);
                };
                if (!mixed) {
                    const std::vector<WaveformColumnRows>* row = row_of(
                        share == 0.0 ? kept_or_null->raw : kept_or_null->lit,
                        gain);
                    whole = row != nullptr;
                    if (whole) store_row(*row);
                    continue;
                }
                const std::vector<WaveformColumnRows>* raw =
                    row_of(kept_or_null->raw, nullptr);
                const std::vector<WaveformColumnRows>* lit =
                    raw ? row_of(kept_or_null->lit, curve) : nullptr;
                whole = lit != nullptr;
                if (!whole) continue;
                store_row(*raw);
                mix_magnified_rows(out.cols, *lit, share, area.y, area.h,
                                   out.cols);
                continue;
            }
            WaveformBarGeometry g;
            g.b       = r.b;
            g.k_first = r.k_first;
            g.n       = r.n;
            const WaveformBasis on = waveform_bar_basis(g);
            whole = render_waveform_columns(area, /*col0=*/0, audio, c, on,
                                            gain, r.n, area_h, &live, out) &&
                    out.whole;
            if (!whole || !mixed) continue;
            whole = render_waveform_columns(area, /*col0=*/0, audio, c, on,
                                            curve, r.n, area_h, &live,
                                            lit_row) &&
                    lit_row.whole;
            if (whole)
                mix_magnified_rows(out.cols, lit_row.cols, share, area.y,
                                   area.h, out.cols);
        }
        band.stored = whole;
    }
}
} // namespace

// -- render_waveform_to_plate_columns (2026-10-13) -------------------------
//
// THE PLATE'S RENDER (the contract at the declaration, waveform_worker.h):
// the two bands through the one column producer (render_waveform_columns),
// each over THE PLATE'S ROW OF BARS (architect 2026-11-14; render.h's
// THE PLATE'S BARS): the rung for the displayed step, the stored range with
// its halo and the draw transform are derived here, once for both bands,
// from the job's inputs, and written into `dest` beside the columns they
// describe. IN THE FADE BAND before a level switch (the two-picture blend,
// architect 2026-11-15; render.h's
// THE FADE BAND, waveform_fade_band) each band holds two rows, each as the
// producer gave it: the main rung's and the fine rung's own uniform row
// (waveform_bar_geometry at the fine rung), so the producer is asked twice
// per band. A band is STORED exactly where its call — in the fade band, both
// its calls — returned the
// band whole — a refused or partial call is a band the plate leaves
// transparent — and every row outside both bands is transparent too: THE
// PLATE IS TRANSPARENT where no bar covers, the canvas ground render_canvas
// lays under it showing through, so no ground color is ever carried by the
// plate and the canvas has one painter (the record is at
// render_waveform_columns, render.h).
// WITH THE KEPT BARS (architect 2026-11-15; WaveformKeptBars and
// WaveformKeptPictures, render.h): the synchronous route hands its two
// stores, and each band's rows — in the fade band its main row and its fine
// row — come out of the kept rows of the picture's store, or in the
// magnification's flight of both stores, mixed (mix_magnified_rows), the
// producer asked only for the bars a row lacks (kept_row above);
// THE CLAIM: `dest` after a call with the stores equals `dest` after the
// same call without them, field for field (the mix reads the two rows' entries
// alone, the same on both roads) — `rendered`, the size, the bars'
// geometry, the weight and in the band the fine row's geometry, each band's
// `stored`, and a stored band's rows whole, in the band both (an unstored
// band's rows, and the fine rows out of the band, are read by nobody:
// GuiCanvasSink::plate skips them) — for every sequence of calls and any
// store state, every kept entry being the producer's own for its bar under
// the store's key and its row's. The store-less road, the worker's, is the
// code after the store's branch. UNDER THE MAP'S BLEND (architect
// 2026-12-07) the plate is render_blended_plate's, above: the same claim
// over its pieces, its rungs and every stored band's rung rows, each row
// asked of the store as the rest road asks its rows.
void render_waveform_to_plate_columns(
    GuiPlateColumns& dest,
    int area_w,
    int area_h,
    const GuiAudio& audio,
    int64_t vp_start,
    int64_t lattice_origin,
    double  painter_spp,
    int64_t working_column,
    uint64_t gain_word,
    const std::vector<WarpFrameMapSegment>* warp_frame_map_or_null,
    const std::vector<WarpFrameMapSegment>* blend_shown_or_null,
    WaveformKeptPictures* kept_or_null,
    bool     kept_is_target,
    uint64_t kept_warp_frame_map_hash) {
    dest.rendered = true;
    dest.core     = false;
    dest.width    = area_w;
    dest.height   = area_h;
    dest.first_bar  = 0;
    dest.bar_x0     = 0.0;
    dest.bar_pitch  = 0.0;
    dest.bar_weight = 1.0f;
    dest.fine_first_bar = 0;
    dest.fine_x0        = 0.0;
    dest.fine_pitch     = 0.0;
    dest.rungs.clear();
    dest.pieces.clear();
    for (GuiPlateColumns::Band& band : dest.band) {
        band.stored = false;
        band.rung_rows.clear();
    }
    if (area_w <= 0 || area_h <= 0) return;
    // THE CHANNELS FILL THE PLATE, WHICH IS THE CANVAS (architect 2026-10-09,
    // "remove": no vertical inset — the playhead's bar and the markers'
    // flags stand above the canvas, in the lane, so nothing over the samples
    // needs room).
    // The plate is area_w x area_h, drawn at the area's origin; the two
    // channels fill its two bands, and the leveler's headroom
    // (waveform_gain.h) is the only thing keeping peaks off their edge rows.
    // Stereo is structural — channels != 2 refuses at load (see file_loader)
    // — so both channels always render.
    //
    // THE TWO BANDS ARE EXACTLY EQUAL AND MEET WITH NO ROW BETWEEN THEM
    // (architect 2026-12-03, render.h's NO HORIZONTAL LINE ON THE WAVEFORM):
    // each channel takes the area's height halved and floored, the bottom one
    // directly under the top one. At an odd remainder the spare row is the
    // plate's LAST, under channel 1, where no ink reaches. Purely a vertical
    // band offset: no bar's frame span moves, so each bar's purity and both
    // views' identity are untouched. THE TWO BANDS' ONE LAYOUT is
    // waveform_channel_band (render.h), which the input's two halves read
    // too (waveform_lower_half).
    const WaveformChannelBand b0 = waveform_channel_band(area_h, 0);
    const WaveformChannelBand b1 = waveform_channel_band(area_h, 1);
    if (b0.h <= 0) return;
    // THE GAIN rides in as one word from the job snapshot beside the
    // geometry (the plate fingerprint's gain field, waveform_gain_word,
    // waveform_gain.h), for the same reason the area's dimensions do: the
    // worker must read no live GUI state. The word names THE SHARE s of the
    // magnification the picture is drawn at (AppState::magnify_spring owns
    // the rule): 0, the raw picture, each column the raw bar; 1, the lit
    // picture, each column the levelled, expanded outer and the compressed,
    // expanded inner, whose band gives the wave the core's tone (the rule at
    // render_waveform_columns' declaration); any other s, the spring in
    // flight, THE TWO PICTURES' SAME ROWS MIXED, the inner grown from the
    // channel's zero (mix_magnified_rows, render.h, the in-flight picture's
    // one seat). The curve it names is the
    // audio object's own, a member of the load and immutable from then on
    // (GuiAudio::gain_curve; no render runs before the load). Both channels
    // take the one curve. It scales the
    // PICTURE only. (The inks ride the plate's publication,
    // waveform_plate_inks: no input of the producer.)
    const double share = waveform_gain_word_share(gain_word);
    const bool   mixed = share != 0.0 && share != 1.0;
    // THE CORE (GuiPlateColumns::core): the lit row's inner is present on
    // every column, and the mix keeps it at every share over 0 alone.
    dest.core = share > 0.0;
    // The lit picture's curve, read only where the word is nonzero; `gain`
    // the curve of the one picture a rest render draws.
    const WaveformGainCurve* const curve =
        share != 0.0 ? &audio.gain_curve() : nullptr;
    const WaveformGainCurve* const gain = mixed ? nullptr : curve;
    // UNDER THE MAP'S BLEND (architect 2026-12-07; render.h's THE PLATE'S
    // BARS UNDER THE MAP'S BLEND owns the rule): the bars cut through the
    // live map, `warp_frame_map_or_null`, and placed through the shown map,
    // piece by piece (render_blended_plate above).
    if (blend_shown_or_null) {
        assert(warp_frame_map_or_null);
        render_blended_plate(dest, area_w, area_h, b0, b1, audio, vp_start,
                             lattice_origin, painter_spp, working_column,
                             share, curve, *warp_frame_map_or_null,
                             *blend_shown_or_null, kept_or_null,
                             kept_is_target, kept_warp_frame_map_hash);
        return;
    }
    // THE BARS (render.h's THE PLATE'S BARS, the one owner): the rung's
    // width for the displayed step q, then the stored range and the draw
    // transform for the displayed viewport — published with the columns —
    // and the producer's basis, the frame-0 lattice of step b from the
    // first stored bar, `bars.n` columns: the full render IS that basis,
    // global column 0 the first stored bar. A degenerate geometry (n = 0)
    // is a row the producer refuses, both bands unstored. THE FADE BAND
    // (waveform_fade_band, the one owner) is answered from the same step
    // and the working column, and IN IT THE FINE ROW is
    // the finer rung's own uniform row — the same geometry call at half the
    // width, its own range, transform and bar basis (render.h's THE BAND'S
    // STORED ROWS). The published geometry is the main rung's in or out of
    // the band, the fine row's beside it in the band.
    const WaveformBarGeometry bars = waveform_bar_geometry(
        vp_start, lattice_origin, painter_spp, area_w,
        waveform_bar_frames(painter_spp, working_column));
    const WaveformFadeBand fade =
        waveform_fade_band(painter_spp, working_column);
    const WaveformBasis basis = waveform_bar_basis(bars);
    const WaveformBarGeometry fine =
        fade.in_band ? waveform_bar_geometry(vp_start, lattice_origin,
                                             painter_spp, area_w, bars.b * 0.5)
                     : WaveformBarGeometry{};
    dest.first_bar  = bars.k_first;
    dest.bar_x0     = bars.x0;
    dest.bar_pitch  = bars.p;
    if (fade.in_band) {
        dest.bar_weight     = fade.wf;
        dest.fine_first_bar = fine.k_first;
        dest.fine_x0        = fine.x0;
        dest.fine_pitch     = fine.p;
    }
    // Each band's area is its row of bars by its own device rows: x and w
    // count BARS (0 .. bars.n, the clamp `plate_w` the same count; the fine
    // row's 0 .. fine.n likewise), y and h the plate's rows.
    const GuiRect ch[2] = {GuiRect{0, b0.y, bars.n, b0.h},
                           GuiRect{0, b1.y, bars.n, b1.h}};
    // THE KEPT BARS (architect 2026-11-15; WaveformKeptBars and
    // WaveformKeptPictures, render.h, own the store's rule): with the
    // stores — the synchronous route's, the GUI thread's alone — each band's
    // rows come out of the kept rows of THE REST PICTURE'S OWN STORE (raw at
    // s = 0, lit at s = 1), the producer asked only for the bars a row
    // lacks, and `dest` is written exactly as the store-less road below
    // writes it, the geometry above and every field of a stored band: its
    // rows ch.y .. ch.y + ch.h (a stored band is whole), its bars 0 .. the
    // row's count, whole, and its entries the producer's (B-EQ: a
    // sub-range's entries are the whole row's, and its refusal the whole
    // row's). A key that differs from a store's drops every row of it
    // first. IN THE FADE BAND the main row and the fine row are two kept
    // rows, the fine row asked only where the main row came back, each the
    // other's rung to keep (kept_row's `asked`). IN FLIGHT both stores are
    // asked for the same rows and each band's rows are their mix, the stores
    // keeping their rest rows and nothing of the mix. The worker's route
    // passes no store and runs the road below to the letter.
    if (kept_or_null) {
        const auto key = [&](WaveformKeptBars& kept) {
            key_kept_bars(kept, kept_is_target, kept_warp_frame_map_hash);
        };
        WaveformKeptBars& raw_store = kept_or_null->raw;
        WaveformKeptBars& lit_store = kept_or_null->lit;
        if (share != 1.0) key(raw_store);
        if (share != 0.0) key(lit_store);
        const auto store_row = [&](WaveformBandColumns& out, int c,
                                   const std::vector<WaveformColumnRows>& row) {
            out.y_lo   = ch[c].y;
            out.y_hi   = ch[c].y + ch[c].h;
            out.col_lo = 0;
            out.col_hi = static_cast<int>(row.size());
            out.whole  = true;
            out.cols.assign(row.begin(), row.end());
        };
        // One band's main row and, in the fade band, its fine row, out of one
        // store (`g` its picture's curve, or none for the raw one); null
        // where the producer refused.
        struct Rows {
            const std::vector<WaveformColumnRows>* main = nullptr;
            const std::vector<WaveformColumnRows>* fine = nullptr;
            bool stored(bool in_band) const {
                return main != nullptr && (!in_band || fine != nullptr);
            }
        };
        // The rungs this render asks of a channel (kept_row's `asked`): the
        // main rung's, and in the fade band the fine rung's, each the one
        // run a rest render asks of a rung.
        const WaveformKeptRung asked_rungs[2] = {{bars.b, 0}, {fine.b, 0}};
        const std::span<const WaveformKeptRung> asked(asked_rungs,
                                                      fade.in_band ? 2 : 1);
        const auto rows_of = [&](WaveformKeptBars& kept, int c,
                                 const WaveformGainCurve* g) {
            Rows r;
            r.main = kept_row(kept, audio, c, bars.b, 0, bars.k_first,
                              bars.n, ch[c].y, ch[c].h, area_h, asked, g,
                              warp_frame_map_or_null);
            if (r.main && fade.in_band)
                r.fine = kept_row(kept, audio, c, fine.b, 0, fine.k_first,
                                  fine.n, ch[c].y, ch[c].h, area_h, asked, g,
                                  warp_frame_map_or_null);
            return r;
        };
        for (int c = 0; c < 2; ++c) {
            GuiPlateColumns::Band& band = dest.band[c];
            if (!mixed) {
                const Rows r = rows_of(share == 0.0 ? raw_store : lit_store,
                                       c, gain);
                band.stored = r.stored(fade.in_band);
                if (!band.stored) continue;
                store_row(band.columns, c, *r.main);
                if (fade.in_band) store_row(band.fine, c, *r.fine);
                continue;
            }
            const Rows r = rows_of(raw_store, c, nullptr);
            const Rows l = rows_of(lit_store, c, curve);
            band.stored = r.stored(fade.in_band) && l.stored(fade.in_band);
            if (!band.stored) continue;
            store_row(band.columns, c, *r.main);
            mix_magnified_rows(band.columns.cols, *l.main, share, ch[c].y,
                               ch[c].h, band.columns.cols);
            if (!fade.in_band) continue;
            store_row(band.fine, c, *r.fine);
            mix_magnified_rows(band.fine.cols, *l.fine, share, ch[c].y,
                               ch[c].h, band.fine.cols);
        }
        return;
    }
    // THE STORE-LESS ROAD: each band's main row, and in the fade band its
    // fine row on the fine geometry's own bar basis; a band is stored only
    // where every row it asks came back whole. In flight each row is asked
    // of the raw picture into the band and of the lit one beside it, and the
    // band takes their mix.
    const WaveformBasis fine_basis = waveform_bar_basis(fine);
    WaveformBandColumns lit_row;
    const auto row = [&](const GuiRect& area, const WaveformBasis& on,
                         int plate_w, int c, WaveformBandColumns& out) {
        if (!mixed)
            return render_waveform_columns(area, /*col0=*/0, audio, c, on,
                                           gain, plate_w, area_h,
                                           warp_frame_map_or_null, out) &&
                   out.whole;
        if (!(render_waveform_columns(area, /*col0=*/0, audio, c, on,
                                      nullptr, plate_w, area_h,
                                      warp_frame_map_or_null, out) &&
              out.whole))
            return false;
        if (!(render_waveform_columns(area, /*col0=*/0, audio, c, on, curve,
                                      plate_w, area_h,
                                      warp_frame_map_or_null, lit_row) &&
              lit_row.whole))
            return false;
        mix_magnified_rows(out.cols, lit_row.cols, share, area.y, area.h,
                           out.cols);
        return true;
    };
    for (int c = 0; c < 2; ++c) {
        GuiPlateColumns::Band& band = dest.band[c];
        band.stored = row(ch[c], basis, bars.n, c, band.columns);
        if (!band.stored || !fade.in_band) continue;
        const GuiRect fine_area{0, ch[c].y, fine.n, ch[c].h};
        band.stored = row(fine_area, fine_basis, fine.n, c, band.fine);
    }
}

// -- Waveform-worker dirty-detect and completion -------------------------
//
// maybe_enqueue_waveform_render: called from on_tick. Computes the desired
// waveform fingerprint (mirrors the input computation on_redraw does), and
// either dispatches a fresh job, sets the supersede slot, or no-ops.
//
// The input-computation block lives in compute_waveform_render_inputs(): it
// is the single source of truth for the desired waveform fingerprint, and
// is also consumed by force_synchronous_waveform_rebuild(). on_redraw's
// consumer derivation must stay in sync with the helper the same way it
// tracked the prior inline block. It also snapshots the GUI thread's
// geometry (area_w / area_h) so the worker
// render never reads live GUI state directly.

GuiPaintHandler::WaveformRenderInputs
GuiPaintHandler::compute_waveform_render_inputs() const {
    WaveformRenderInputs in;
    if (app.loading || audio.total_frames() <= 0) return in;

    const GuiRect area = waveform_area(app);
    if (area.w <= 0 || area.h <= 0) return in;

    const double  spp      = current_samples_per_pixel(app, audio);
    // The PAINTER's q — the step of the lattice the viewport snaps onto, by
    // which the render chooses the plate's bars and places them (render.h's
    // THE PLATE'S BARS). Distinct from `spp` above, which only derives vp_end.
    const double  painter_q = painter_samples_per_pixel(app, audio, area);
    const int64_t vp_start = app.viewport_start_sample;
    const int64_t vp_end   = viewport_end_sample(vp_start, spp, area.w);
    const int     sr       = audio.sample_rate();

    const bool is_target = (app.active_audio_view == 'T');
    std::vector<WarpFrameMapSegment> target_warp_frame_map;
    uint64_t target_warp_frame_map_hash = 0;
    // THE MAP'S BLEND'S ONE READER FOR THE PICTURE (canvas_scroll.h's THE
    // MAP'S BLEND): while it lives the plate's bars are cut through the live
    // map it runs to and placed through the shown map (render.h's THE
    // PLATE'S BARS UNDER THE MAP'S BLEND), and everything laid through the
    // plate's map or the displayed map it promotes follows the shown one.
    // ITS WORD NAMES BOTH (the fingerprint keys every input BY FIELD, and the
    // cut map is one): the shown map's word carried on through the live
    // map's, one more FNV-1a step of warp_frame_map_hash's own.
    std::vector<WarpFrameMapSegment> cut_map;
    uint64_t cut_map_hash = 0;
    if (is_target && app.map_blend.live) {
        target_warp_frame_map      = app.map_blend.shown;
        target_warp_frame_map_hash =
            (app.map_blend.shown_hash ^ app.map_blend.to_hash) *
            0x100000001b3ULL;
        cut_map      = app.map_blend.to;
        cut_map_hash = app.map_blend.to_hash;
    } else if (is_target) {
        const TargetWarpFrameMapCache& c =
            target_view_warp_frame_map_cached(app, sr,
                static_cast<long>(audio.total_frames()));
        target_warp_frame_map      = c.warp_frame_map;       // job needs an owned snapshot
        target_warp_frame_map_hash = c.hash;
    }
    const GuiAudio* audio_source = &audio;

    in.vp_start      = vp_start;
    in.lattice_origin = app.viewport_lattice_origin;
    in.vp_end        = vp_end;
    in.painter_spp   = painter_q;
    // THE BARS' OTHER INPUT (render.h's waveform_bar_frames), captured
    // here with the geometry so the worker reads no live state: the audio's
    // working column, fixed for its life. (The fade's start is the
    // program's constexpr, kWaveformFadeHundredths, so it is no input.)
    in.working_column  = audio.working_column();
    in.area_w        = area.w;
    in.area_h        = area.h;
    in.inks         = waveform_plate_inks();
    // The waveform PICTURE's gain field — the word of the share of the
    // magnification the picture is drawn at, the lamp's end at rest and its
    // spring's value in flight (waveform_gain_fingerprint,
    // which owns the rule; the `h` view's plate included, it being the live
    // plate) — captured here with the geometry, so the worker reads no live
    // state. It is the fingerprint field, which is what keeps a plate from
    // being shown at a gain that is no longer live, and it sits beside the
    // viewport geometry in that same fingerprint, so every rebuild re-renders
    // under one set of inputs.
    in.gain_hash     = waveform_gain_fingerprint(app);
    in.is_target     = is_target;
    in.warp_frame_map_hash  = target_warp_frame_map_hash;
    in.warp_frame_map       = std::move(target_warp_frame_map);
    in.cut_map       = std::move(cut_map);
    in.cut_map_hash  = cut_map_hash;
    in.audio         = audio_source;
    in.valid         = true;
    return in;
}

void GuiPaintHandler::maybe_enqueue_waveform_render() {
    // Full dispatch freeze while the displayed basis is frozen — the DISPATCH
    // HALF of the two-gate freeze whose MEMBERSHIP has ONE owner,
    // displayed_basis_frozen (app_state.h, beside the basis owners), which
    // DERIVES it and is not restated here: in short, an absolute drag on a
    // painted subject, every pending press that aims one (the freeze
    // contract's "the one job in flight at the grab" means the AIMED PRESS,
    // not the grab-gate crossing), and the value drag where its picture
    // stands through the gesture (every arm but its tempo arm in target
    // view, which rides the picture and kicks as the tempo drag does:
    // value_drag_freezes, app_state.h), whose step repaints the cues it
    // changed and nothing else. The actives
    // freeze the displayed paint basis for the whole gesture (the
    // DragState "no per-drag map copy" contract), so no waveform job may be
    // DISPATCHED or PUBLISHED from the aimed press to the release:
    // on_waveform_render_done's
    // completion-drop gate is the publication half, and this is the dispatch
    // half. Freezing the whole enqueue (not just the warp_frame_map
    // hash) closes the drop-rewind-redispatch loop: a
    // job for a viewport-follow / resize fingerprint dispatched just before the
    // aimed press would otherwise be dropped, rewound, then re-dispatched every
    // tick because
    // the vp/area fields still differ — wasted full renders all gesture long.
    // Nothing that legitimately re-renders can occur inside the freeze anyway:
    // keys are gesture-gated (the drag-modal gate covers the pendings), the
    // follow chase is paused for any live pointer
    // gesture (any_pointer_gesture_active, whose members include all of
    // these), and a window resize FORCE-ENDS the gestures and disarms the
    // pendings (finalize_active_drags) before catching
    // up at the first post-gesture tick. With no in-freeze dispatch the
    // completion drop fires AT MOST ONCE (the one job in flight at the aimed
    // press).
    // THE DELIBERATE NON-MEMBERS are the predicate's to enumerate; the short
    // form: the grab-pan (the one nav drag, zoom phase included) drives its
    // own SYNCHRONOUS per-frame renders (kick_waveform_sync, which drains this
    // worker rather than queuing behind it) and must keep rendering, as does
    // THE TEMPO DRAG, whose every motion that moves the cent kicks the same
    // way, and THE VALUE DRAG'S TEMPO ARM IN TARGET VIEW with it (the
    // owed-rebuild stand-down below is what keeps this tick's
    // dispatch off their backs); and THE
    // SWEEP (region_drag) writes the trim from a
    // FIXED anchor to the live pointer, so there is no grabbed subject for a
    // basis swap to slide, only the ordinary one-epoch lag every painted
    // overlay carries.
    if (displayed_basis_frozen(app))
        return;
    // AN OWED SYNCHRONOUS REBUILD STANDS THIS DOWN (2026-10-13): the kick that
    // owed it moved the fingerprint, and the pre-paint hook's rebuild publishes
    // the live one before any frame paints (the rule at
    // Viewport::kick_waveform_sync). The tick runs several times per painted
    // frame (on this tablet's panels 5 ms, four to seven a beat), so
    // without this every tick between a pan's motion and its frame would
    // dispatch a job for the rebuild's wait_until_idle to cancel.
    if (waveform_rebuild_owed)
        return;

    WaveformRenderInputs in = compute_waveform_render_inputs();
    if (!in.valid) return;

    // THE PLATE'S GEOMETRY IS THE AREA'S TWO DIMENSIONS: the channels'
    // bands are the area's height halved (waveform_channel_band), so those
    // two are the whole layout input, each keyed directly.
    auto fingerprint_differs = [&](
        int64_t fp_vp_s, int64_t fp_origin, int64_t fp_vp_e,
        int     fp_aw,   int     fp_ah,
        WaveformPlateInks fp_ink,
        uint64_t fp_gain,
        bool    fp_t,
        uint64_t fp_h) -> bool {
        if (fp_vp_s != in.vp_start)        return true;
        if (fp_origin != in.lattice_origin) return true;
        if (fp_vp_e != in.vp_end)          return true;
        if (fp_aw   != in.area_w)          return true;
        if (fp_ah   != in.area_h)          return true;
        if (fp_ink   != in.inks)          return true;
        if (fp_gain != in.gain_hash) return true;
        if (fp_t    != in.is_target)       return true;
        if (fp_h    != in.warp_frame_map_hash) return true;
        return false;
    };

    const bool diff_vs_pending = fingerprint_differs(
        wf_cache.pending_fp_vp_start,
        wf_cache.pending_fp_lattice_origin,
        wf_cache.pending_fp_vp_end,
        wf_cache.pending_fp_area_w,
        wf_cache.pending_fp_area_h,
        wf_cache.pending_fp_inks,
        wf_cache.pending_fp_gain_hash,
        wf_cache.pending_fp_target,
        wf_cache.pending_fp_warp_frame_map_hash);

    if (!diff_vs_pending) return;

    // We need to enqueue (or supersede an in-flight job). Build the job's
    // input snapshot now; the supersede slot stores the same struct shape
    // so we can hand it directly to dispatch from on_waveform_render_done.

    if (waveform_worker.is_busy()) {
        wf_cache.supersede             = true;
        wf_cache.supersede_vp_start    = in.vp_start;
        wf_cache.supersede_lattice_origin = in.lattice_origin;
        wf_cache.supersede_vp_end      = in.vp_end;
        wf_cache.supersede_painter_spp = in.painter_spp;
        wf_cache.supersede_area_w      = in.area_w;
        wf_cache.supersede_area_h      = in.area_h;
        wf_cache.supersede_inks       = in.inks;
        wf_cache.supersede_gain_hash = in.gain_hash;
        wf_cache.supersede_target      = in.is_target;
        wf_cache.supersede_warp_frame_map_hash = in.warp_frame_map_hash;
        wf_cache.supersede_warp_frame_map     = std::move(in.warp_frame_map);
        wf_cache.supersede_cut_map            = std::move(in.cut_map);
        return;
    }

    // Idle: dispatch immediately. The pending slot is the column bounds
    // (WaveformCache::columns), sized by its producer.
    wf_cache.pending_width  = in.area_w;
    wf_cache.pending_height = in.area_h;

    WaveformJob job;
    job.vp_start       = in.vp_start;
    job.lattice_origin = in.lattice_origin;
    job.vp_end         = in.vp_end;
    job.painter_spp    = in.painter_spp;
    job.working_column = in.working_column;
    job.area_w         = in.area_w;
    job.area_h         = in.area_h;
    job.gain_hash = in.gain_hash;
    job.target         = in.is_target;
    job.warp_frame_map_hash   = in.warp_frame_map_hash;
    // Stash a copy of the warp_frame_map on the pending slot so the flag cache —
    // its one reader — can consume it at completion-swap time. The job takes
    // the original by move; the copy stays on the cache.
    wf_cache.pending_fp_warp_frame_map = in.warp_frame_map;
    job.warp_frame_map        = std::move(in.warp_frame_map);
    job.cut_map               = std::move(in.cut_map);
    job.columns        = &wf_cache.pending_columns;
    // The audio the worker reads: always the project's one source audio, fixed
    // for the whole lifetime of this cache and this worker.
    job.audio          = in.audio;

    wf_cache.pending_fp_vp_start    = in.vp_start;
    wf_cache.pending_fp_lattice_origin = in.lattice_origin;
    wf_cache.pending_fp_vp_end      = in.vp_end;
    wf_cache.pending_fp_area_w      = in.area_w;
    wf_cache.pending_fp_area_h      = in.area_h;
    wf_cache.pending_fp_inks    = in.inks;
    wf_cache.pending_fp_gain_hash = in.gain_hash;
    wf_cache.pending_fp_target      = in.is_target;
    wf_cache.pending_fp_warp_frame_map_hash = in.warp_frame_map_hash;

    waveform_worker.dispatch(std::move(job),
        [this](bool ok) { on_waveform_render_done(ok); });
}

void GuiPaintHandler::on_waveform_render_done(bool ok) {
    // Gesture-discard gate, the PUBLICATION half of the dispatch freeze above,
    // over the SAME membership through the SAME one owner —
    // displayed_basis_frozen, app_state.h (do not re-list the members here).
    // The actives
    // freeze the displayed paint
    // basis for the whole gesture (the DragState "no per-drag map copy"
    // contract). maybe_enqueue_waveform_render's full dispatch freeze keeps a
    // NEW map edit from being DISPATCHED inside the freeze, but a job
    // dispatched (or
    // parked in the supersede slot) BEFORE the aimed press would still publish
    // its map HERE — the displayed basis would jump under a stationary pointer.
    // For an ACTIVE drag every motion event re-reads it (apply_drag_motion:
    // nothing moves under the hand, and the marker slides); for
    // a PENDING press (2026-08-22, the freeze's press-time start) the step that
    // converts the stored press_x — the crossing — would interpret a press aimed in the OLD painted epoch through
    // the NEWLY published one, and the first motion's delta would be wrong by the two epochs' difference — dropping here is
    // what makes the press-time aim survive to that step. So drop the
    // completed job WHOLESALE: no slot swap, no fp_*
    // publish, no item-cache stage, and CLEAR (never dispatch) the supersede
    // slot. Renders are repeatable — rewind pending_fp_* to the still-displayed
    // fp_* so the pending fingerprint again describes what is on screen; once the
    // gesture ends — the release (a pending's motionless lift and its click act
    // included) or a force-end disarm — and the dispatch freeze reopens, the
    // next
    // maybe_enqueue_waveform_render compares the current store's desired
    // fingerprint against that (== the displayed plate) and re-renders IFF the
    // plate is stale. Both a committed move (the store hash advanced) and a
    // no-op drag that left an EARLIER pending map edit unpublished (the desired
    // hash still differs from the displayed one) re-detect correctly; a
    // genuinely up-to-date plate stays put. Because the dispatch freeze enqueues
    // NOTHING inside the freeze, this drop fires AT MOST ONCE — for the single
    // job in
    // flight at the aimed press; there is no drop-rewind-redispatch loop to
    // sustain.
    // The non-members are the predicate's own, for the dispatch gate's own
    // reasons.
    if (displayed_basis_frozen(app)) {
        wf_cache.supersede = false;
        wf_cache.supersede_warp_frame_map.clear();
        wf_cache.supersede_cut_map.clear();
        wf_cache.pending_fp_vp_start            = wf_cache.fp_vp_start;
        wf_cache.pending_fp_lattice_origin      = wf_cache.fp_lattice_origin;
        wf_cache.pending_fp_vp_end              = wf_cache.fp_vp_end;
        wf_cache.pending_fp_area_w              = wf_cache.fp_area_w;
        wf_cache.pending_fp_area_h              = wf_cache.fp_area_h;
        wf_cache.pending_fp_inks               = wf_cache.fp_inks;
        wf_cache.pending_fp_gain_hash   = wf_cache.fp_gain_hash;
        wf_cache.pending_fp_target              = wf_cache.fp_target;
        wf_cache.pending_fp_warp_frame_map_hash = wf_cache.fp_warp_frame_map_hash;
        wf_cache.pending_fp_warp_frame_map      = wf_cache.fp_warp_frame_map;
        return;
    }

    if (!ok) {
        std::fprintf(stderr,
            "warptempo_gui: Waveform worker reported failure; will retry "
            "on next tick\n");
        wf_cache.supersede = false;
        wf_cache.supersede_warp_frame_map.clear();
        wf_cache.supersede_cut_map.clear();
        // Make sure the next maybe_enqueue tick sees the live fingerprint
        // as dirty so we retry. Poison pending_fp_* with an impossible
        // area_w (-1) so the fingerprint comparison mismatches any valid
        // render (compute_waveform_render_inputs rejects area.w <= 0).
        wf_cache.pending_fp_area_w = -1;
        return;
    }

    // Supersede path: a viewport change happened mid-render. Discard the
    // just-completed pending bounds (they'll be overwritten by the next
    // render — no swap, no invalidate) and dispatch a fresh job built
    // from the supersede slot. EVERY FIELD THE PENDING FINGERPRINT RECORDS IS
    // IN THE JOB PAYLOAD OR THE PUBLICATION (the inks ride the latter): the
    // fingerprint names the plate the job renders and never more, so a pending_fp_* left describing state the worker was not
    // handed would publish a plate under a claim dirty-detect then believes.
    if (wf_cache.supersede) {
        const int sw = wf_cache.supersede_area_w;
        const int sh = wf_cache.supersede_area_h;

        // The slot is the column bounds (the idle path's rule).
        wf_cache.pending_width  = sw;
        wf_cache.pending_height = sh;

        WaveformJob job;
        job.vp_start       = wf_cache.supersede_vp_start;
        job.lattice_origin = wf_cache.supersede_lattice_origin;
        job.vp_end         = wf_cache.supersede_vp_end;
        job.painter_spp    = wf_cache.supersede_painter_spp;
        // The working column is the audio's, fixed for this cache's whole
        // lifetime like the audio the job reads, so the slot carries none.
        job.working_column = audio.working_column();
        job.area_w         = sw;
        job.area_h         = sh;
        job.gain_hash = wf_cache.supersede_gain_hash;
        job.target         = wf_cache.supersede_target;
        job.warp_frame_map_hash   = wf_cache.supersede_warp_frame_map_hash;
        // Thread the supersede warp_frame_map into both the job and
        // pending_fp_warp_frame_map, the same way the idle-path dispatch does.
        // Copy first, then move into the job — the cache keeps a
        // displayable copy for the post-completion flag rebuild.
        wf_cache.pending_fp_warp_frame_map = wf_cache.supersede_warp_frame_map;
        job.warp_frame_map        = std::move(wf_cache.supersede_warp_frame_map);
        job.cut_map               = std::move(wf_cache.supersede_cut_map);
        job.columns        = &wf_cache.pending_columns;
        // The superseding job reads the project's one source audio, fixed for
        // the whole lifetime of this cache and this worker.
        job.audio          = &audio;

        wf_cache.pending_fp_vp_start    = wf_cache.supersede_vp_start;
        wf_cache.pending_fp_lattice_origin = wf_cache.supersede_lattice_origin;
        wf_cache.pending_fp_vp_end      = wf_cache.supersede_vp_end;
        wf_cache.pending_fp_area_w      = sw;
        wf_cache.pending_fp_area_h      = sh;
        wf_cache.pending_fp_inks    = wf_cache.supersede_inks;
        wf_cache.pending_fp_gain_hash = wf_cache.supersede_gain_hash;
        wf_cache.pending_fp_target      = wf_cache.supersede_target;
        wf_cache.pending_fp_warp_frame_map_hash = wf_cache.supersede_warp_frame_map_hash;

        wf_cache.supersede = false;
        wf_cache.supersede_warp_frame_map.clear();
        wf_cache.supersede_cut_map.clear();

        waveform_worker.dispatch(std::move(job),
            [this](bool ok2) { on_waveform_render_done(ok2); });
        return;
    }

    // Swap the pending bounds into the live slot (the worker is Idle at a
    // completion, so neither slot is shared).
    std::swap(wf_cache.columns,        wf_cache.pending_columns);
    std::swap(wf_cache.width,          wf_cache.pending_width);
    std::swap(wf_cache.height,         wf_cache.pending_height);
    // A NEW PLATE IS LIVE: its bounds take a revision of their own
    // (GuiPlateColumns::revision), the GL canvas's key for its copy and its
    // upload.
    wf_cache.columns.revision = next_plate_revision();

    wf_cache.fp_vp_start     = wf_cache.pending_fp_vp_start;
    wf_cache.fp_lattice_origin = wf_cache.pending_fp_lattice_origin;
    wf_cache.fp_vp_end       = wf_cache.pending_fp_vp_end;
    wf_cache.fp_area_w       = wf_cache.pending_fp_area_w;
    wf_cache.fp_area_h       = wf_cache.pending_fp_area_h;
    wf_cache.fp_inks    = wf_cache.pending_fp_inks;
    wf_cache.fp_gain_hash = wf_cache.pending_fp_gain_hash;
    wf_cache.fp_rendered     = true;
    wf_cache.fp_target       = wf_cache.pending_fp_target;
    wf_cache.fp_warp_frame_map_hash = wf_cache.pending_fp_warp_frame_map_hash;
    // Publish the in-flight job's warp_frame_map to the displayed slot
    // so the next maybe_rebuild_flag_cache reads the same coordinate
    // system the just-published plate was rendered against.
    std::swap(wf_cache.fp_warp_frame_map,     wf_cache.pending_fp_warp_frame_map);

    // Rebuild the flag cache INLINE now, against the fingerprint just published
    // — the same shape the synchronous-rebuild path already
    // uses (force_synchronous_waveform_rebuild). The run
    // loop paints at a pass's tail, after this completion and before the
    // next timerfd tick that runs the on_tick dirty-check (pump's order,
    // platform_android.cpp), so deferring the flag rebuild to the tick would
    // let a frame draw the NEW plate under an OLD flag cache — and EVERY
    // plate-registered overlay, which by definition reads
    // the NEW fp_* through GuiPaintHandler::plate_viewport_basis (its
    // declaration in paint_handler.h enumerates which overlays those are; the
    // hazard here is the whole class, not any member of it), visibly left its
    // flags for one frame during a
    // resize / drift-catchup publish (and during a follow-scroll page until
    // 2026-09-02, when follow took the synchronous route). Doing the rebuild here makes
    // the committing frame paint new plate + new items together and promote the
    // staged basis atomically. The two-phase stage/promote ruling is UNCHANGED:
    // the rebuild STAGES the displayed hit map (app.staged_displayed_*), and
    // on_redraw still PROMOTES it at the committing frame; the on_tick rebuild
    // remains the idempotent fingerprint-guarded backstop. This also removes the
    // one-frame item lag every worker publish had. (The trim's scrim needs no
    // rebuild — it reads the promoted item basis per frame,
    // paint_trim_scrim.)
    maybe_rebuild_flag_cache();

    // Invalidate the waveform area so the next paint draws the new
    // plate. Matches the rect Viewport::invalidate_waveform_area uses (the
    // rationale lives there), through the same road: the viewport's lanes
    // damaged from the surface's first row (damage_window_top_rows,
    // viewport.h). This is the
    // ASYNC publish (resize, drift catch-up; follow's scroll is the
    // synchronous route's, 2026-09-02), whose viewport moved undriven.
    const GuiRect a = waveform_area(app);
    damage_window_top_rows(app, gui, a.y + a.h);
}

// THE OPEN'S FIRST PICTURE (the declaration, paint_handler.h): the published
// plate against the live inputs, field by field — the dirty-detect's own members
// (the fingerprint's roster in paint_handler.h; maybe_enqueue_waveform_render's compare), read here against the LIVE slot
// fp_* rather than the pending one, since the question is what the glass
// would be shown. THE GEOMETRY WITH NO WAVEFORM ROWS answers TRUE first
// (2026-10-28): compute_waveform_render_inputs's empty-area arm
// (waveform_area's w or h at zero — a schema-legal lane stack past the
// window, waveform_area's owner comment in main.cpp) is the one invalid arm
// tested here, the other two (a load in flight, no audio) being past by the
// time the tick asks, after the load returned. Both plate routes skip that
// area, so the plate is owed by nobody and the first picture is complete
// without it.
bool GuiPaintHandler::live_plate_published() const {
    const GuiRect area = waveform_area(app);
    if (area.w <= 0 || area.h <= 0) return true;
    if (!wf_cache.fp_rendered || waveform_rebuild_owed) return false;
    const WaveformRenderInputs in = compute_waveform_render_inputs();
    if (!in.valid) return false;
    return wf_cache.fp_vp_start            == in.vp_start &&
           wf_cache.fp_lattice_origin      == in.lattice_origin &&
           wf_cache.fp_vp_end              == in.vp_end &&
           wf_cache.fp_area_w              == in.area_w &&
           wf_cache.fp_area_h              == in.area_h &&
           wf_cache.fp_inks               == in.inks &&
           wf_cache.fp_gain_hash           == in.gain_hash &&
           wf_cache.fp_target              == in.is_target &&
           wf_cache.fp_warp_frame_map_hash == in.warp_frame_map_hash;
}

// -- Synchronous waveform rebuild (THE user-driven render route) ---------
//
// Every frame of every user-driven viewport change routes through here: pans
// and scrolls, the strip drag's zoom frames, the one-shot jumps (Tab /
// Shift+Tab / the two marches, Home / End, center-on-playhead), the A/B and
// source/target switches, undo / redo, and the map edits. Leaving any of them
// to the async worker rebuilds the waveform one frame late, so the same-tick
// flag rebuild keys off the lagging wf_cache.fp_* and the overlays — the
// selection rectangle on a newly focused marker, say — blink across the worker
// window. Rendering + publishing the fp here makes the flag cache converge
// against the final viewport this tick.
//
// Writing into wf_cache.columns directly (not pending_columns + swap) is
// safe only because wait_until_idle() ran first — the worker is Idle and
// holds no reference to the live slot. Do not reorder the drain after
// the render.

// Synchronous-repaint rule (the waveform-layer coherence invariant):
//
// The waveform plate and the marker / playhead / trim / flag overlays are
// separate paint layers. The overlays are computed inline from live state and
// paint on the next frame; the plate is the expensive layer. If a one-shot
// state change updates the overlays inline but defers the plate to the async
// worker, the overlays jump to their new positions one or two frames before the
// plate catches up — a cross-layer desync that surfaced as zoom lag, the A/B-tab
// and Tab recenter jump, and the source/target toggle smear.
//
// The rule, realized two ways — render the correct frame before painting:
//   1. EVERY user-driven viewport/view change renders synchronously, through
//      this function. The jumps this governs: zoom, center-on-playhead, the
//      viewport-shift playhead moves (Home / End and navigate-to-marker), the
//      A/B tab switch, the source/target toggle, undo / redo — AND ALL PANNING
//      (the touch pan).
//      ONE RENDER PER DISPLAYED FRAME (architect 2026-10-13): each change
//      OWES this render (Viewport::kick_waveform_sync, owe_waveform_rebuild)
//      and the pre-paint hook runs it once, from the latest state, however
//      many changes the frame's event drain carried — 1.76 touch events a
//      frame on the tablet's pinch, measured 2026-10-13, each of which would
//      run it inline otherwise. Only frames no display would show are
//      skipped. The pyramid bounds the exact peak read's per-column cost
//      unconditionally, in both views: at most 4 + 6(L-1) pairs and 30 raw
//      samples at ladder level L,
//      76 pairs at the top rung (the bound and its proof live at
//      GuiAudio::level_for_span). A
//      magnified plate's bar (architect 2026-11-15; THE EXACT FORM
//      at render_waveform_columns, render.h) pays that one read inside one
//      working column, and across several at most two partial reads and
//      ONE QUERY of the curve's lit summary for the whole working columns
//      between (waveform_lit_summary_hull, waveform_gain.h: at most three
//      entries a side a level of its factor-4 levels) — so in the SOURCE
//      view a zoomed-out lit bar is one bounded query and no read (but the
//      last bar, whose clamped extent may lie inside one working column:
//      that column's one read), and in the TARGET view, its mapped edges
//      generally off the working columns, one query and at most two partial
//      reads. So the
//      synchronous render is O(the bars it asks the producer), AND WITH THE
//      KEPT BARS (architect 2026-11-15; WaveformKeptBars, render.h)
//      THAT IS THE BARS THAT ENTER: a pan's few at the edge it moves
//      toward, a zoom inside a level's change of range at both edges, in
//      the fade band the same of the main row and the fine row; the
//      whole row only where nothing is kept — the first render under a key
//      (an S/T switch, a map edit in target view — the map's blend's first
//      frame, whose bars are cut through the live map it runs to, after
//      which each moving frame asks the bars that enter, a pan's,
//      canvas_scroll.h's THE MAP'S BLEND; at a lamp's edge, the
//      first render of the other picture's store where its rows are
//      stale), a new rung
//      at a level switch, a jump to a disjoint range (a page turn keeps its
//      overlap), a moved band height. A FOLLOWING PLAY's scroll frame
//      (Viewport::follow_scanner, 2026-11-15) is a pan's: the few
//      bars at the edge it moves toward. Its cost without the store, the row
//      itself — the area's width over the bars' pitch and a halo of a few,
//      at most the width out of the fade band; in it the main row and the
//      fine row, N + n_f, up to three times the width just past a whole
//      level, and with the fade at its floor, 1 (kWaveformFadeHundredths,
//      render.h), every zoom between two whole levels is in it (render.h's THE PLATE'S BARS
//      and THE FADE BAND) — is the worker's — at every zoom level with the
//      magnification lamp lit or dark. IN THE MAGNIFICATION'S FLIGHT
//      (AppState::magnify_spring, architect 2026-12-02) a frame asks the
//      same rows of both rest pictures' stores and mixes them: the bars
//      that enter twice, and one pass over the row's kept bars.
//
//      PAN IS ON THIS ROUTE (architect 2026-07-26): "i prefer smooth movement
//      (ie, no special handling for during movement and at-standstill — ableton
//      looks identical in both) over theoretical accuracy." The two also
//      agree inside a zoom level (2026-11-14): the plate's bars
//      are anchored to the audio, render.h's THE PLATE'S BARS, so each
//      frame's full render reads every bar it keeps at the same tips. A pan
//      is just another full render, so moving and resting plates are
//      produced by one code path and cannot disagree, and it pays what the
//      zoom pays. If an input stream ever outruns it, the answer is
//      coalescing at the input edge, not a second rendering path.
//   2. The async worker (maybe_enqueue_waveform_render) is the backstop for
//      changes the user is not actively driving: resize, the launch file
//      load, and the on_tick safety net that catches residual fingerprint
//      drift. (A resize owes the gain nothing: the gate reads no zoom term —
//      GuiPaintHandler::on_resize.) (The launch's centering is not on it: it
//      takes the synchronous kick — kick_waveform_sync at
//      Viewport::center_off_screen_launch, 2026-09-02 — so the playhead line
//      never paints against a plate that is still a move behind.) The marker
//      drag freezes this worker's dispatch for the gesture's whole
//      duration (the full-enqueue gate at maybe_enqueue_waveform_render, with
//      on_waveform_render_done dropping the at-most-one job already in flight
//      at the grab — see those two functions' own comments for the mechanics).
//      The marker (reposition) drag places a marker and changes no map
//      the plate is drawn through: a warp flag's runs in source view alone,
//      where no plate depends on the map, and a phase reset's in either
//      audio view, a reset being no map input (marker_drag.h). THE TWO
//      POINTER GESTURES THAT RE-WARP THE PLATE are the tempo drag (a warp
//      flag's sideways drag in target view, tempo_drag.h) and the value
//      drag's tempo arm in target view (its vertical drag under the lamp,
//      value_drag.h), on route 1: every motion of either that writes the
//      tempo takes the synchronous kick, and between two writes the frames
//      of the mix the pen holds are owed the same way (owe_camera_frame).
//
// This is NOT "make everything synchronous." Async earns its keep for
// UNDRIVEN changes — resize, the launch load, the tick's drift net — where no
// gesture is waiting on the frame (playback's cameras are synchronous,
// 2026-09-02: the launch's centering and every follow scroll frame
// are frames something is waiting on, the playhead line drawn onto them).
// What is synchronous is everything the user is actively driving, pan included;
// the rule is that a user-driven change must not paint its overlays against a
// stale plate.
//
// IT CARRIES NO FREEZE CHECK (displayed_basis_frozen, app_state.h), and it
// publishes a plate the worker's two freeze gates never see. By grep NO
// caller is reachable inside the freeze:
// no key arrives under any pointer gesture and its pending presses (the
// touch window has one owner; a press arms one gesture), a resize force-ends before it
// catches up, the tick's live-total repair finds no total change under a
// marker drag (it writes no live map) and stands down for the
// value drag that stands under the freeze (value_drag_freezes; the value
// drag's tempo arm in target view kicks under the pen and is NO MEMBER, its
// pending cleared at the crossing that began it), the value drag clears
// itself before its commit's kick, the
// marker drag clears itself before its commit's land, a touch pinch begins
// only from the pan zone's window (nothing delivered) or a single-finger nav
// (no press), so no pending press stands beside its first zoom, and the marker press's acts — the select and the land, a direct
// cursor write that scrolls nothing — run before its pending arms. THE
// MARKER DRAG'S PLAYHEAD TOW writes through Viewport::tow_playhead_to
// (architect 2026-09-24), which scrolls nothing — reseat_playhead_to's
// keep-visible edge-align would scroll the viewport on a grab whose stem
// stood left of it and kick this render mid-drag — so the playhead
// rides offscreen until the release and the displayed basis holds. THE
// MAGNIFICATION'S SPRING, whose frame step kicks on its own clock while a
// press can arm (architect 2026-12-02), answers at its site: its step kicks
// nothing while the basis is frozen (GuiInputHandler::step_magnify_spring).
// A new caller that can run inside the freeze answers at its own site, not
// here.
// THE OWED REBUILD (2026-10-13) CAN BE PAID INSIDE ONE: a kick owed before an
// aimed press (a pan's motion and the press in one drain) is paid at the
// pre-paint hook after the press armed. It publishes the camera the inline
// render would have published at the kick, the press having moved no camera
// — its select and land change only flag-cache fields, which the tick's
// rebuild would stage anyway — and the freeze's promote gate (on_redraw)
// holds the staged basis exactly as it held the inline render's. Its share
// of the magnification is the one standing at the payment: where the
// magnification's spring runs, that frame's step has moved it past the
// kick's (GuiInputHandler::step_magnify_spring steps before the flush and
// only its own kick stands down under the freeze), so the plate is a whole
// plate at that frame's share, a true picture at a real share — the share
// shapes the bars' heights alone, no basis a press reads — and the spring's
// unacknowledged word republishes after the freeze (AppState::
// magnify_spring's ONE HOLD).
void GuiPaintHandler::force_synchronous_waveform_rebuild() {
    // A RUN BY ANY ROAD DISCHARGES THE DEBT (2026-10-13): it renders the live
    // state, which is what the owed rebuild would render. Cleared ahead of the
    // validity return: an invalid state renders nothing by any road; the next
    // kick owes again.
    waveform_rebuild_owed = false;
    const WaveformRenderInputs in = compute_waveform_render_inputs();
    if (!in.valid) return;

    // Drain any in-flight worker job so we own the cache's slots.
    // Cancels a Running job and synchronously consumes a
    // CompletionPending one. After this the worker is Idle and will not touch
    // wf_cache's slots underneath us.
    waveform_worker.wait_until_idle();

    // Clear any stale supersede request: wait_until_idle may have
    // cancelled a job whose supersede slot was set; we are about to
    // publish the current viewport ourselves, so the slot must not
    // re-dispatch an old one on a later tick.
    wf_cache.supersede = false;
    wf_cache.supersede_warp_frame_map.clear();
    wf_cache.supersede_cut_map.clear();

    // Render into the LIVE slot directly, by the producer the worker runs,
    // WITH THE CACHE'S KEPT BARS (architect 2026-11-15;
    // WaveformKeptBars and WaveformKeptPictures, render.h): this route is
    // the GUI thread's, the one that reads and writes the stores, keyed by
    // the render inputs' own view and map identities, the gain word choosing
    // the store (or both, mixed, in the magnification's flight) — A MOVING
    // FRAME OF THE MAP'S BLEND among them (canvas_scroll.h's THE MAP'S
    // BLEND): its bars are cut through the live map it runs to, the store
    // keyed by that map's word, so the rest picture's rows serve it and
    // the producer is asked only for the bars that enter.
    const bool blend = !in.cut_map.empty();
    render_waveform_to_plate_columns(
        wf_cache.columns,
        in.area_w, in.area_h,
        *in.audio,
        in.vp_start, in.lattice_origin, in.painter_spp,
        in.working_column, in.gain_hash,
        blend ? &in.cut_map
              : (in.warp_frame_map.empty() ? nullptr : &in.warp_frame_map),
        blend ? &in.warp_frame_map : nullptr,
        &wf_cache.kept_bars, in.is_target,
        blend ? in.cut_map_hash : in.warp_frame_map_hash);
    // The live slot rewritten in place is a new plate: a revision of its own
    // (the completion swap's rule).
    wf_cache.columns.revision = next_plate_revision();
    wf_cache.width  = in.area_w;
    wf_cache.height = in.area_h;

    // Publish the displayed fingerprint NOW so the flag rebuild at
    // the tail of this function reads the current viewport. Keep pending_fp_*
    // in lockstep so the next maybe_enqueue_waveform_render sees no diff and
    // does not re-dispatch the same target on the worker.
    wf_cache.fp_vp_start     = in.vp_start;
    wf_cache.fp_lattice_origin = in.lattice_origin;
    wf_cache.fp_vp_end       = in.vp_end;
    wf_cache.fp_area_w       = in.area_w;
    wf_cache.fp_area_h       = in.area_h;
    wf_cache.fp_inks    = in.inks;
    wf_cache.fp_gain_hash = in.gain_hash;
    wf_cache.fp_rendered     = true;
    wf_cache.fp_target       = in.is_target;
    wf_cache.fp_warp_frame_map_hash = in.warp_frame_map_hash;
    wf_cache.fp_warp_frame_map      = in.warp_frame_map;
    wf_cache.pending_fp_vp_start     = in.vp_start;
    wf_cache.pending_fp_lattice_origin = in.lattice_origin;
    wf_cache.pending_fp_vp_end       = in.vp_end;
    wf_cache.pending_fp_area_w       = in.area_w;
    wf_cache.pending_fp_area_h       = in.area_h;
    wf_cache.pending_fp_inks    = in.inks;
    wf_cache.pending_fp_gain_hash = in.gain_hash;
    wf_cache.pending_fp_target       = in.is_target;
    wf_cache.pending_fp_warp_frame_map_hash = in.warp_frame_map_hash;
    wf_cache.pending_fp_warp_frame_map      = in.warp_frame_map;

    const GuiRect a = waveform_area(app);
    // THE SURFACE-TOP RECT through the waveform's bottom, on
    // Viewport::invalidate_waveform_area's road (damage_window_top_rows,
    // viewport.h): several kick_waveform_sync tails — undo, the
    // load-in-places, the tempo step — reach this route without passing that
    // owner, and each may have moved the viewport, the domain or the map a
    // top-strip lane reads, so the rect covers every lane whose content those
    // inputs shape (the record is at that owner). THEIR OTHER EFFECTS — an
    // undo's Undo / Redo and Save greys, a load-in-place's faces — are the
    // chrome's, republished by the KEYS section when its bytes move
    // (ui_snapshot.cpp).
    damage_window_top_rows(app, gui, a.y + a.h);

    // Rebuild the flag cache inline, against the fingerprint just
    // published. Without this the plate leads its overlays: the run loop
    // drains the input event and paints at the same pass's tail without the
    // timerfd tick that would run the on_tick dirty-check between them (pump's
    // order, platform_android.cpp), so the paint draws the fresh plate under
    // a flag cache that is one or more ticks stale — and during a pinch
    // torrent the plate leads the overlays by the whole gesture. Doing the
    // rebuild here makes plate, fingerprint, flag cache, and the
    // staged displayed hit map all commit before the next paint — the
    // same-frame consistency EVERY kick_waveform_sync caller expects. THIS
    // RUNS IN THE PRE-PAINT HOOK (2026-10-13; the owed rebuild's flush,
    // main.cpp), after every write the hook makes and before the damage list
    // is read, so the commit lands in the very frame that paints it; the
    // staged stash is promoted by that frame's on_redraw,
    // and an event-time reader of the plate or of the history lane's list
    // flushes first (the sites are named at Viewport::kick_waveform_sync). The
    // kick's caller set is not enumerated here: the ONE authoritative inventory lives
    // at Viewport::kick_waveform_sync's declaration (viewport.h), and a second
    // copy here is exactly the drift the one-site rule exists to prevent. The
    // rebuild also serves a caller whose plate does NOT move — the W/P
    // marker-column switch, whose fingerprint change is the flag cache's
    // alone — which is why it runs unconditionally at this tail rather than
    // under a plate-changed guard. The rebuild is fingerprint-guarded, so it is
    // a cheap
    // no-op when the cache already matches. It also stages the
    // event-sync displayed hit map (promoted when on_redraw commits the
    // rebuild — the two-phase commit, ruling at the selector); running it
    // here closes the hit-test staleness window that otherwise lasts until the
    // next tick.
    maybe_rebuild_flag_cache();
}

// THE OWED REBUILD'S TWO HALVES (architect 2026-10-13; the rule at
// Viewport::kick_waveform_sync). The mark declares the rebuild's own rect at
// once: several kick tails — undo, the load-in-places, the tempo step among
// them — reach the kick without passing the waveform's damage owner, and a
// debt with no frame scheduled would never reach the pre-paint hook that pays
// it. The rebuild declares the same rect again when it runs, coalesced.
void GuiPaintHandler::owe_waveform_rebuild() {
    waveform_rebuild_owed = true;
    const GuiRect a = waveform_area(app);
    damage_window_top_rows(app, gui, a.y + a.h);
}

void GuiPaintHandler::flush_owed_waveform_rebuild() {
    if (waveform_rebuild_owed) force_synchronous_waveform_rebuild();
}

// -- Flag-cache fingerprint hashes ---------------------------------------

namespace {

// FNV-1a over the live drag-overlay state, folded into the FlagCache
// fingerprint (its only consumer). Hashing the drag state directly removes the
// requirement that every mutation site of app.drag remember to bump a generation
// counter. The loops run over ONE slot (a drag moves one marker — groups are never
// moved), so the whole hash is a handful of nanoseconds.
uint64_t hash_drag_overlay(const DragState& d) {
    uint64_t h = 0xcbf29ce484222325ULL;
    h ^= static_cast<uint64_t>(d.active ? 1 : 0);
    h *= 0x100000001b3ULL;
    h ^= static_cast<uint64_t>(d.dragging_markers.size());
    h *= 0x100000001b3ULL;
    for (int idx : d.dragging_markers) {
        h ^= static_cast<uint64_t>(idx);
        h *= 0x100000001b3ULL;
    }
    // moveable_times is parallel to dragging_markers; equal-length by
    // invariant. memcpy each double's bit pattern into a uint64 so the
    // floating-point representation is captured exactly (no equality /
    // NaN considerations).
    for (double t : d.moveable_times) {
        uint64_t bits;
        std::memcpy(&bits, &t, sizeof(bits));
        h ^= bits;
        h *= 0x100000001b3ULL;
    }
    return h;
}

// FNV-1a over the live selection set + last-selected anchor. Folded
// into the FlagCache fingerprint to avoid distributing a
// generation-bump across every mutation site of selected_markers.
uint64_t hash_selection(const std::set<int>& s,
                        int last_selected) {
    uint64_t h = 0xcbf29ce484222325ULL;
    h ^= static_cast<uint64_t>(s.size());
    h *= 0x100000001b3ULL;
    for (int idx : s) {
        h ^= static_cast<uint64_t>(idx);
        h *= 0x100000001b3ULL;
    }
    h ^= static_cast<uint64_t>(last_selected);
    h *= 0x100000001b3ULL;
    return h;
}

// THE FLAGS UNDER THE PLAYHEAD, AS THE CHECK ASKS THEM (FlagCache::
// playhead_kept owns the key and why it is every input the live arm
// reads): the kept answer where the key stands, else the walk, kept again
// where no drag and no `h` view feeds it. The map's identity is its bytes,
// so two maps equal in every breakpoint's bits are one input.
static_assert(sizeof(WarpFrameMapSegment) == 2 * sizeof(double),
              "a breakpoint's bytes are its two doubles, no padding");
void flags_under_playhead(const AppState& app,
                          const std::vector<WarpFrameMapSegment>* map,
                          FlagCache::PlayheadFlagsKept& k,
                          std::vector<int>& out) {
    if (app.history_mode.active || app.drag.active) {
        playhead_flags(app, map, out);
        return;
    }
    const char      view      = app.active_markers_view;
    const long long warp_gen  = app.warpmarkers.generation();
    const long long phase_gen = app.phaseresetmarkers.generation();
    const double    shown     = playhead_shown_sample(app);
    const bool      mapped    = map != nullptr;
    const bool map_matches =
        k.mapped == mapped &&
        (!mapped ||
         (k.map.size() == map->size() &&
          (map->empty() ||
           std::memcmp(k.map.data(), map->data(),
                       map->size() * sizeof(WarpFrameMapSegment)) == 0)));
    if (k.valid && k.markers_view == view && k.warp_gen == warp_gen &&
        k.phase_reset_gen == phase_gen && k.shown == shown && map_matches) {
        out = k.under;
        return;
    }
    playhead_flags(app, map, out);
    k.markers_view    = view;
    k.warp_gen        = warp_gen;
    k.phase_reset_gen = phase_gen;
    k.shown           = shown;
    k.mapped          = mapped;
    if (mapped) k.map = *map;
    else        k.map.clear();
    k.under = out;
    k.valid = true;
}

} // namespace

// -- Flag-rect cache dirty-detect and rebuild ----------------------------
//
// Called from on_tick AFTER maybe_enqueue_waveform_render: wf_cache.fp_*
// coupling for the displayed-viewport half of the fingerprint, live-app-state
// reads for the marker-driven half. The cache holds
// EVERY flag shape (marker + phase reset): an open editor is the Material
// chrome's, and the lane stands as at rest under it. The trim is painted by
// the canvas list's scrim (paint_trim_scrim), so no trim field is in the
// fingerprint (a trim edit repaints through its own mutation damage, no
// cache rebuild).

// ONE DIFF FLAG'S LABEL, both columns, both sides. The contract and the four
// shapes it produces are at the declaration (paint_handler.h): the disable
// byte where the line's own is set, then the line's token, no sign.
std::string history_diff_label(bool disabled, std::string_view token) {
    std::string out;
    if (disabled) out += '#';
    out += token;
    return out;
}

void GuiPaintHandler::rebuild_history_diff_flags() {
    std::vector<HistoryDiffFlag>& out = app.history_mode.flags;
    out.clear();

    // THE DISPLAYED DELTA IS THE VISIT'S (SOURCE, READING) PAIR, through the
    // one accessor that forks on it (AppState::HistoryMode::displayed_delta):
    // the COMMIT walk or the LOCAL one, read iteratively forward against the
    // next-newer item or cumulatively against the frozen live now side. The
    // lane's shapes, colors and text are identical in all four — the newer
    // side is the ADDED one and the older the REMOVED one everywhere — so
    // nothing below this line knows which walk or which reading it is
    // drawing, nor that the two readings coincide at the newest index of
    // either.
    const GuiHistoryCommitDelta* d =
        app.history_mode.displayed_delta();
    if (!d) return;

    // THE ACTIVE MARKERS VIEW PICKS THE COLUMN, exactly as it picks which store
    // the live lane walks: warp entries where warp flags paint, phase-reset
    // entries where phase resets paint. The other column's delta is not shown —
    // one lane, one column, and the mode is a view onto that lane.
    // ONE ITEM PER DELTA ENTRY (architect 2026-11-11; the three
    // kinds at HistoryDiffFlag, render.h): a change is one item at its one
    // frame, a removal and an addition one each — a moved marker two. Each
    // item takes its sides' LABEL TEXT (history_diff_label: the `#` from each
    // side's LOCAL disable byte, then the line's token — architect
    // 2026-11-11), the removed side's REVERT VALUE beside it
    // (`then_text`, the warp line's bare token, and `then_disabled`, its
    // byte) and their ordinals (the revert's row identity) off the SAME delta
    // entry, so the item cannot show one line and restore another. A warp
    // token is the payload past the '|'; a phase reset has no payload, so the
    // phase fills pass the live lane's display token (kPhaseResetLaneToken)
    // and leave `then_text` empty (the revert's phase arm reads the bit
    // alone).
    const bool phase = (app.active_markers_view == 'P');
    if (phase) {
        for (const GuiHistoryPhaseResetChange& c : d->phase_reset_changed) {
            HistoryDiffFlag f;
            f.time_frame    = c.frame;
            f.removed       = true;
            f.added         = true;
            f.then_label    =
                history_diff_label(c.then_disabled, kPhaseResetLaneToken);
            f.now_label     =
                history_diff_label(c.now_disabled, kPhaseResetLaneToken);
            f.then_ordinal  = c.then_ordinal;
            f.now_ordinal   = c.now_ordinal;
            f.then_disabled = c.then_disabled;
            out.push_back(std::move(f));
        }
        for (const GuiHistoryPhaseResetEntry& e : d->phase_reset_removed) {
            HistoryDiffFlag f;
            f.time_frame    = e.frame;
            f.removed       = true;
            f.then_label    =
                history_diff_label(e.disabled, kPhaseResetLaneToken);
            f.then_ordinal  = e.ordinal;
            f.then_disabled = e.disabled;
            out.push_back(std::move(f));
        }
        for (const GuiHistoryPhaseResetEntry& e : d->phase_reset_added) {
            HistoryDiffFlag f;
            f.time_frame  = e.frame;
            f.added       = true;
            f.now_label   =
                history_diff_label(e.disabled, kPhaseResetLaneToken);
            f.now_ordinal = e.ordinal;
            out.push_back(std::move(f));
        }
    } else {
        // The WARP column — 'W', the one letter left after the arm above.
        for (const GuiHistoryWarpChange& c : d->warp_changed) {
            HistoryDiffFlag f;
            f.time_frame    = c.frame;
            f.removed       = true;
            f.added         = true;
            f.then_label    =
                history_diff_label(c.then_disabled, c.then_tempo_token);
            f.now_label     =
                history_diff_label(c.now_disabled, c.now_tempo_token);
            f.then_text     = c.then_tempo_token;
            f.then_ordinal  = c.then_ordinal;
            f.now_ordinal   = c.now_ordinal;
            f.then_disabled = c.then_disabled;
            out.push_back(std::move(f));
        }
        for (const GuiHistoryWarpEntry& e : d->warp_removed) {
            HistoryDiffFlag f;
            f.time_frame    = e.frame;
            f.removed       = true;
            f.then_label    = history_diff_label(e.disabled, e.tempo_token);
            f.then_text     = e.tempo_token;
            f.then_ordinal  = e.ordinal;
            f.then_disabled = e.disabled;
            out.push_back(std::move(f));
        }
        for (const GuiHistoryWarpEntry& e : d->warp_added) {
            HistoryDiffFlag f;
            f.time_frame  = e.frame;
            f.added       = true;
            f.now_label   = history_diff_label(e.disabled, e.tempo_token);
            f.now_ordinal = e.ordinal;
            out.push_back(std::move(f));
        }
    }

    // PAINTED IN FRAME ORDER, which is the live lane's own reading order — its
    // stores are time-ordered, so its flags run left to right and a later box
    // covers an earlier one's tail. The three groups above arrive interleaved by
    // frame otherwise, which would scatter the occlusion. The sort is STABLE, so
    // coincident entries keep the group order they were built in — changed, then
    // removed, then added — and the ADDED flag, the state the session actually
    // holds, is the one on top.
    std::stable_sort(out.begin(), out.end(),
                     [](const HistoryDiffFlag& a, const HistoryDiffFlag& b) {
                         return a.time_frame < b.time_frame;
                     });
}

void GuiPaintHandler::maybe_rebuild_flag_cache() {
    // THE DEFERRED PROMOTE'S REPAIR (2026-08-22), the ONE consumer of
    // deferred_basis_repaint_due — the bit on_redraw sets when it finds a
    // staged basis while the displayed-basis freeze holds and leaves the pair
    // staged (the reasoning is that block's; the bit's contract is at its
    // declaration, app_state.h). Two things are owed once the freeze lifts and
    // NEITHER is owed by anyone else:
    //   A FRAME AT ALL. The stage's own damage was consumed by frames painted
    //   inside the freeze, and a gesture can end with no damage of its own — a
    //   motionless pending_marker_press lift acts nothing (its act ran at the
    //   press) — so without this the staged pair could sit unpromoted with no
    //   frame scheduled and the hit basis would stay an epoch behind the pixels
    //   indefinitely. invalidate_region schedules the callback when none is
    //   pending, so asking for the rect IS asking for the frame.
    //   THE ITEM REGION IN THAT FRAME. The promoting frame is some later frame
    //   carrying its own damage, which may be narrow (a scanner advance), and a
    //   narrow frame that promoted would leave the item-basis pictures — the
    //   trim's scrim and the sweep highlight — painted at the old
    //   epoch with no rect left to repair them. So the promote gate READS this
    //   bit too and defers while it stands, and the clear below is what makes
    //   the frame this honor schedules the FIRST promote-eligible one. The rect
    //   is the same one every stage site queues — the viewport lanes' rect
    //   from the surface's first row down (damage_window_top_rows,
    //   viewport.cpp, 2026-10-13), every item-basis surface lying in those
    //   lanes — and it
    //   goes into the global damage list (invalidate_region), so whatever
    //   frame comes next carries it in its
    //   damage union — an interleaved narrow request coalesces INTO it rather
    //   than racing it, and the frame that promotes repaints every item-basis
    //   surface on the promoted basis.
    // THE CLEAR BELONGS HERE, ON THE UNFROZEN HONOR, AND NOWHERE EARLIER:
    // clearing while the freeze still held would let the remaining frozen
    // frames — which paint the OLD epoch — consume the repair damage before any
    // frame was allowed to promote, and the narrow-promote hole would simply
    // reopen one window later with no bit left to block it. Clearing at the
    // honor makes set→honored the bit's WHOLE lifecycle: on_redraw sets it,
    // this is the one clear, and the frame the clear schedules both promotes
    // and repaints.
    // HERE rather than at an un-freeze edge because the edges are many (two
    // drag releases, two pending disarms, the force-end finalizer) and this
    // function is the STAGE OWNER, run unbidden every tick by on_tick — one
    // site, no inventory to rot. The tick is a free-running interval timerfd
    // armed for the process's life, and on_tick reaches this call past every
    // state (paused, editor-modal, `h` view), so a debt cannot be starved. It
    // sits above the early returns below: those are "no flags to build" states,
    // not reasons to withhold a repaint that a gesture has already earned — and
    // above the rebuild/stage below, so a stage landing in the same call (the
    // worker-publish path calls this function inline) overwrites the deferred
    // slot with a NEWER pair only after the debt for the older one is already
    // scheduled; the one full rect covers whichever pair finally promotes.
    if (app.deferred_basis_repaint_due && !displayed_basis_frozen(app)) {
        app.deferred_basis_repaint_due = false;
        const GuiRect wave_repair = waveform_area(app);
        damage_window_top_rows(app, gui, wave_repair.y + wave_repair.h);
    }

    // NO REBUILD CAN RUN in the three states below, and each puts the
    // damage record out (FlagCache::layout_stands), so the first rebuild
    // after it declares the whole area: a load or no audio paints frames
    // that blit no flag surface and build no lead-in band, and the other two are
    // cold states no layout is compared across.
    if (app.loading || audio.total_frames() <= 0) {
        flag_cache.layout_stands = false;
        return;
    }

    // No live waveform yet → no flags. Until wf_cache.fp_rendered comes up
    // after the
    // first worker swap, the displayed-viewport fields hold defaults that
    // wouldn't agree with anything sensible.
    if (!wf_cache.fp_rendered) {
        flag_cache.layout_stands = false;
        return;
    }

    // THE SURFACE'S ROWS (2026-10-13, FlagCache's head): the surface's width,
    // the client rows from the ruler strip's top through the lane's
    // bottom — the rows the cues' ink can reach, by the painters' own clips
    // (FlagCache's head).
    const GuiRect top_strip = top_strip_area(app);
    const int origin_y  = top_ruler_row_area(app).y;
    const int surface_w = top_strip.w;
    const int surface_h = top_strip.y + top_strip.h - origin_y;
    if (surface_w <= 0 || surface_h <= 0) {
        flag_cache.layout_stands = false;
        return;
    }
    // THE SCALE THE FLAG PIXELS ARE LAID OUT AT, keyed by field (contract at
    // FlagCache::fp_gui_scale_percent).
    const int gui_scale = gui_scale_percent();
    // THE PALETTE THEY ARE PAINTED IN, keyed by field (contract at
    // FlagCache::fp_palette_generation).
    const uint64_t pal_gen = palette_generation();

    // Displayed-viewport inputs from wf_cache.fp_*. Warp/phase flags are
    // positioned at marker times only.
    const int64_t  vp_start     = wf_cache.fp_vp_start;
    const int64_t  vp_end       = wf_cache.fp_vp_end;
    const int64_t  lattice_origin = wf_cache.fp_lattice_origin;
    const bool     is_target    = wf_cache.fp_target;
    const uint64_t warp_frame_map_hash = wf_cache.fp_warp_frame_map_hash;

    // Marker-driven inputs from app state.
    const long long warp_gen   = app.warpmarkers.generation();
    const long long phase_gen  = app.phaseresetmarkers.generation();
    const uint64_t  drag_hash  = hash_drag_overlay(app.drag);
    const uint64_t  sel_hash   = hash_selection(
                                     app.selected_markers,
                                     app.last_selected_marker);
    // THE FLAG PASS'S MAP: null in source view, the displayed target map in
    // target view — what the producers below place every flag through
    // (frame_to_paint_sample, render.h) and what the flags under the
    // playhead are read on, so "under the playhead" is asked of the flags
    // as painted.
    const std::vector<WarpFrameMapSegment>* tmap_arg =
        (is_target && !wf_cache.fp_warp_frame_map.empty())
            ? &wf_cache.fp_warp_frame_map : nullptr;
    // THE FLAGS UNDER THE PLAYHEAD (FlagCache::fp_playhead_flags): the one
    // predicate's walk over the listing as it stands, one mapped place a
    // marker, run where an input it reads moved — the live lane's answer is
    // kept on every one of them (FlagCache::playhead_kept), so a check whose
    // cursor, listing, map and painted line all stand (a pan, a zoom, a
    // tick at rest) maps no marker; a drag and the `h` view walk whole.
    // (The `h` view's items are this rebuild's own product; its arm below
    // asks again after building them.)
    flags_under_playhead(app, tmap_arg, flag_cache.playhead_kept,
                         flag_cache.playhead_scratch);
    const char      mv         = app.active_markers_view;
    // The flags carry TEXT, and grid iterations change what an
    // eligible flag shows (the two bound cells beside it) ON THE COLUMN THE
    // MODE IS LIT FOR AND ON THAT ONE ALONE (iteration_column_lit, app_state.h
    // — architect 2026-09-10). Asked here of `mv`, which is the column this
    // pass paints, so one read serves both passes below and the fingerprint
    // field is the verdict rather than the bare bit — a stamp that names
    // another column reads as "off" here, and fp_active_markers_view above
    // is what keeps the two readings apart across a switch.
    // See fp_iteration_mode. (The addressed cell is no input: the selected
    // look is the cue's, never a segment's — architect 2026-11-05,
    // render.h's THE STATES — keyed by sel_hash above, whose focus term is
    // harmless: the stem record this rebuild stages follows the selection,
    // and the rebuild's tail damages the flags, the line's tone and the
    // lead-in band's box that moved with it — a focus that moved none of them
    // damages nothing.)
    const bool      iter_on    = iteration_column_lit(app, mv);

    // THE HISTORY MODE'S NINE INPUTS (contract at the FlagCache fields). The
    // GENERATION is the one that is not about the shown commit but about WHICH
    // SESSION is showing it: two visits open in the same shape and a close plus
    // a reopen can reach this check as one edge, so without it the new session's
    // lane would keep blitting the old session's flags. THE COMPARE READING is
    // the one that is about the shown commit but not about WHICH commit: one
    // index has two deltas, and a switch moves no other field here. THE
    // SELECTION HASH is the mode's own membership, through the LIVE lane's own
    // hash owner rather than a second one — the focus rides into it as that
    // function's second term, which is redundant beside the field above and
    // costs nothing, and keeping one hash for both selection-shaped inputs is
    // what that redundancy buys.
    const bool               history_active = app.history_mode.active;
    const std::size_t        history_index  = app.history_mode.index;
    const int                history_focus  = app.history_mode.focus;
    const unsigned long long history_generation = app.history_mode.generation;
    // The READING is the visit's (HistoryMode::cumulative, reset at both mode
    // edges, architect 2026-11-17), read through the one mapping owner.
    const GuiHistoryCompare  history_compare    = app.history_mode.compare();
    const uint64_t           history_sel_hash   = hash_selection(
                                 app.history_mode.selection,
                                 app.history_mode.focus);
    // THE WALK'S SIZE (2026-08-07): the prefetch streams members in while the
    // view stands, and the arrival of member 0 into an empty walk changes the
    // lane's whole content while moving no other field above it.
    const std::size_t        history_count      =
        app.history_mode.session.commit_count();
    // THE WALK SOURCE AND THE LOCAL POSITION (2026-08-07). The
    // source is what makes a tab switch across the two walks repaint at all —
    // index, compare, focus and generation can every one of them be unchanged
    // across it — and the local index is the other walk's own `,` / `.`, which
    // moves no field above either. THE LOCAL WALK'S SIZE NEEDS NO FIELD: it is
    // built from the two undo stacks' sizes, captured at the mode's entry and
    // frozen for the visit (GuiHistoryLocalWalk's premise), so it cannot move
    // while this cache lives.
    const GuiHistoryWalkSource history_source = app.history_mode.source;
    const std::size_t        history_local_index = app.history_mode.local_index;

    // The width the flag column mapping recovers the painters' q at, from the
    // displayed span (recovered_painter_spp, warp_frame_map_view.h) — the same
    // width the trim's scrim and the hit tests use (this pass stages it
    // for them at the tail), so flags stay column-aligned with the scrim's
    // edges and the playhead's line below them. The surface is the canvas surface's width, the
    // waveform's columns its whole width (2026-11-19: edge
    // to edge).
    //
    // IT IS THE PLATE'S OWN WIDTH, NOT THE LIVE ONE (2026-08-01). The
    // numerator here is the DISPLAYED span (fp_vp_end - fp_vp_start); divided
    // by the LIVE effective width it would mix two epochs, so during an async
    // plate publish after a width change the flags, their hit
    // rects and the trim geometry would map at a samples-per-pixel the
    // blitted ink does not have — while the playhead, the region columns and
    // the ruler read plate_viewport_basis (fp_vp_end - fp_vp_start over
    // fp_area_w). The plate is blitted 1:1 at its own scale, never stretched,
    // so an overlay that wants to sit on its ink must use the width that ink
    // was rendered at: both bases are the one expression. THE FINGERPRINT
    // KEYS IT BY ITS OWN FIELD (FlagCache::fp_plate_w, 2026-11-18): the span does
    // not catch a width change — q moves with the width where the camera
    // re-solves its level for it (the whole-song fit: 2252 px at q 71.1875
    // and 2278 px at q 70.375 both span 160,314 frames) — and the window
    // width and the scale (fp_area_w, fp_gui_scale_percent), the two inputs
    // of the live width, re-key when the LIVE width changes, which can be a
    // tick before the worker publishes a plate at it; that publish's inline
    // call of this rebuild then re-keys on the plate's own width.
    //
    // The live-width fallback mirrors plate_viewport_basis's own cold arm: the
    // fp_rendered gate above makes it unreachable in practice (a plate that has
    // published rendered at a positive width), and it costs one compare.
    const int wave_w = wf_cache.fp_area_w > 0 ? wf_cache.fp_area_w
                                              : waveform_area(app).w;

    // THE FINGERPRINT IN TWO PARTS (architect 2026-11-16, the beats; the
    // split is the tail's, where the rebuild's damage is decided): THE
    // MARKER-DRIVEN CONTENT — the five fields that change what cues, the
    // stem record, the bar and the band show on a surface that otherwise
    // stands: both stores' generations, the drag overlay, the selection and
    // the flags under the playhead (a marker's motion, an edit, a select,
    // the playhead coming to rest on or leaving a marker's place) — and
    // THE FRAME, every other field: the surface itself, the basis it is laid
    // out on (the displayed span, the plate's width, the lattice origin, the
    // target bit, the map), the surface's size and origin, the scale,
    // the palette, the column, the iteration verdict and the history mode's
    // nine. A miss in the content alone repaints cues on a
    // surface whose every other cue stands where it stood.
    const bool frame_matches =
        flag_cache.surface &&
        flag_cache.fp_vp_start                == vp_start &&
        flag_cache.fp_vp_end                  == vp_end &&
        flag_cache.fp_lattice_origin          == lattice_origin &&
        flag_cache.fp_plate_w                 == wave_w &&
        flag_cache.fp_area_w                  == surface_w &&
        flag_cache.fp_area_h                  == surface_h &&
        flag_cache.fp_origin_y                == origin_y &&
        flag_cache.fp_gui_scale_percent       == gui_scale &&
        flag_cache.fp_palette_generation      == pal_gen &&
        flag_cache.fp_target                  == is_target &&
        flag_cache.fp_warp_frame_map_hash            == warp_frame_map_hash &&
        flag_cache.fp_active_markers_view     == mv &&
        flag_cache.fp_iteration_mode          == iter_on &&
        flag_cache.fp_history_active          == history_active &&
        flag_cache.fp_history_index           == history_index &&
        flag_cache.fp_history_focus           == history_focus &&
        flag_cache.fp_history_generation      == history_generation &&
        flag_cache.fp_history_compare         == history_compare &&
        flag_cache.fp_history_selection_hash  == history_sel_hash &&
        flag_cache.fp_history_commit_count    == history_count &&
        flag_cache.fp_history_source          == history_source &&
        flag_cache.fp_history_local_index     == history_local_index;
    // THE LANE'S MOTION (FlagCache::fp_lane_share): its share while it
    // runs, -1 at rest.
    const double lane_share = app.flag_widths.lane.live
                                  ? app.flag_widths.lane.spring.value
                                  : -1.0;
    // THE MOVES (FlagCache::fp_move_word): their shown places while they
    // run, 0 at rest.
    const uint64_t move_word = app.flag_widths.moves_word();
    const bool content_matches =
        flag_cache.fp_warp_generation   == warp_gen &&
        flag_cache.fp_phase_reset_generation  == phase_gen &&
        flag_cache.fp_drag_overlay_hash       == drag_hash &&
        flag_cache.fp_selection_hash          == sel_hash &&
        flag_cache.fp_playhead_flags          == flag_cache.playhead_scratch &&
        flag_cache.fp_lane_share              == lane_share &&
        flag_cache.fp_move_word               == move_word;
    // THE LANE MOVED (the tail's damage): its share differs from the one
    // this surface was painted at — a moving frame, its start or its end.
    const bool lane_moved = flag_cache.fp_lane_share != lane_share;

    // THE ORIGIN IS KEYED (FlagCache::fp_origin_y): the rows above the
    // ruler move it, keyed by its own field rather than through the scale
    // that moves them.
    if (frame_matches && content_matches) return;

    bool surface_new = false;
    if (!flag_cache.surface ||
        flag_cache.width  != surface_w ||
        flag_cache.height != surface_h) {
        if (flag_cache.surface) {
            cairo_surface_destroy(flag_cache.surface);
            flag_cache.surface = nullptr;
        }
        flag_cache.surface = cairo_image_surface_create(
            CAIRO_FORMAT_ARGB32, surface_w, surface_h);
        flag_cache.width  = surface_w;
        flag_cache.height = surface_h;
        surface_new = true;
    }
    flag_cache.origin_y = origin_y;

    // THE FLAGS' LANE rects the shapes occupy, straight from the lane
    // accessors — the same rects the empty-lane press gate and the hit rects
    // read, in CLIENT coordinates: the context below is translated so that
    // client row origin_y is the surface's row 0, and the painters never see
    // the surface's own rows.
    // THE COLUMNS' ORIGIN is the canvas's (waveform_area's x, 0: the canvas
    // stands edge to edge, 2026-11-19), kept a read so the lane
    // rects stay the accessors' own; the window's width and the scale, which
    // the lanes' geometry reads, are keyed by the fingerprint
    // (fp_gui_scale_percent, fp_area_w).
    const FlagLaneRects flag_lanes{top_marker_row_area(app),
                                   waveform_area(app).x};

    // THE ROWS THE SURFACE CAN HOLD INK IN (FlagCache::ink_row owns the
    // rule): the flags' strip cut to the surface, in surface rows. THE
    // CLEAR TAKES THEM ALONE where they are the rows the surface last held
    // ink in — every row outside is transparent already — and the whole
    // surface where the surface is new or they moved.
    const int ink_y0 = std::max(flag_lanes.marker_lane.y, origin_y);
    const int ink_y1 = std::min(flag_lanes.marker_lane.y +
                                    flag_lanes.marker_lane.h,
                                origin_y + surface_h);
    const int ink_row  = ink_y0 - origin_y;
    const int ink_rows = std::max(0, ink_y1 - ink_y0);
    const bool clear_whole = surface_new || flag_cache.ink_row != ink_row ||
                             flag_cache.ink_rows != ink_rows;
    flag_cache.ink_row  = ink_row;
    flag_cache.ink_rows = ink_rows;

    cairo_t* ccr = cairo_create(flag_cache.surface);
    cairo_save(ccr);
    cairo_set_operator(ccr, CAIRO_OPERATOR_CLEAR);
    if (!clear_whole) {
        cairo_rectangle(ccr, 0.0, static_cast<double>(ink_row),
                        static_cast<double>(surface_w),
                        static_cast<double>(ink_rows));
        cairo_clip(ccr);
    }
    cairo_paint(ccr);
    cairo_restore(ccr);
    // CLIENT COORDINATES ON THE SURFACE (FlagCache's head): one integral
    // translation, so every painter places its ink where it placed it on
    // the whole-strip surface and the direct road (direct_pixel_target; the
    // coverage stamp's, the flags' boxes and the struck bars') still takes the
    // context, carrying the translation and the clip list.
    cairo_translate(ccr, 0.0, -static_cast<double>(origin_y));

    // THE ROWS THE SURFACE HOLDS, in client coordinates, handed to every pass
    // as its `top_strip_area`: each pass clips its ink to these rows
    // (clip_to_waveform_columns), exactly the surface's.
    const GuiRect local_top_strip{0, origin_y, surface_w, surface_h};
    const int sr = audio.sample_rate();


    DragOverlay drag_overlay_storage;
    const DragOverlay* drag_overlay = nullptr;
    if (app.drag.active) {
        drag_overlay_storage.indices = &app.drag.dragging_markers;
        drag_overlay_storage.times   = &app.drag.moveable_times;
        drag_overlay = &drag_overlay_storage;
    }

    // (No trim pass here: the trim is painted LIVE, the scrim over the
    // waveform in the canvas list (GuiPaintHandler::paint_trim_scrim) and
    // its two flags in the ruler's strip by the ruler's pass
    // (paint_ruler_row, paint_trim_flags), and this cache holds the marker
    // and phase-reset FLAG shapes in the flags' strip — nothing to arbitrate
    // between them.)

    // The warp red-flag set: the marker indices whose render normalizes to
    // the 1.00 fallback — a coincident member of the parser's runs, the same
    // frame or under one millisecond from a neighbor, disabled or not
    // (architect 2026-11-17; the cache's contract, warp_frame_map_view.h),
    // and the label fallbacks — painted
    // STRUCK — the plain cue with its label struck through (resolve_flag_face's
    // table, render.cpp; architect 2026-10-26 ~15:10, "have coincident
    // markers be shown as a strike through"); a disabled one is the inactive
    // cue with its inactive label struck. THE PHASE-RESET COLUMN STRIKES
    // NOTHING (architect 2026-11-17, anything goes there).
    // Read from the memoized cache (keyed on the warp store's generation and
    // the audio identity, the first this rebuild's own fingerprint carries),
    // so the silent classification runs only on a marker change,
    // not on this per-tick rebuild; the committed store means a red flag
    // freezes through a marker drag and re-evaluates at commit.
    //
    // THIS IS THE SOLE PRODUCER of the marker painter's stash (app.flag_hit_rects
    // / app.marker_stem, contract at their declaration): the boxes' widths are
    // derived from shaped labels, so the pass that draws them is the only one
    // that can report them. It writes the STAGED pair, because what it draws
    // is an offscreen surface; on_redraw promotes the pair at the frame that
    // blits that surface (the stage bit is raised at the tail below). The
    // active view supplies its own column's stash and the other column's is
    // not retained — hit tests and the stem record are both active-column-only.
    //
    // THE LAYOUT THE LAST PASS LEFT IS KEPT FIRST (cue_pass_keep_previous,
    // render.h): the tail compares this pass's cues with it.
    cue_pass_keep_previous();
    // A RECORD THAT DOES NOT STAND SEATS THE CORNERS (render.h's
    // FlagCornerMorphs): the first pass after a load, a piece's open or a
    // lane with no audio lays its flags out in their state, landing every
    // corner at once — the pass before it is another piece's, or none. AND
    // IT LANDS EVERY ENTER, EXIT AND RESIZE (render.h's FlagWidthMotions).
    // The `h` view's pass lands each flag's own record and leaves the lane's
    // motion running: the view's lane is no live listing's, nothing in it
    // asks an enter, an exit or a resize, and its edges move the whole lane
    // (THE COLUMN'S SWITCH; architect 2026-12-04).
    if (!flag_cache.layout_stands) {
        app.flag_corners.seat_all();
        app.flag_widths.land_all();
    }
    if (history_active) app.flag_widths.land_flag_records();
    // THE LANE'S HOVER (architect 2026-11-21; AppState::FaceFades'
    // THE MARKER'S FACE): the listing every cue's key is taken in and each
    // cue's hover weight as its face stores it now, the one reader of the
    // records (cue_hover_of) — so a rebuild paints every cue at the weight
    // the lanes' comparator would, and its tail's comparison of the two
    // layouts declares a cue whose weight moved since the last pass.
    CueLaneHover lane_hover = cue_hover_of();
    lane_hover.playhead = flag_cache.playhead_scratch;
    // AN EDIT THAT SHIFTS AN ORDINAL SEATS THE CORNERS (render.h's
    // FlagCornerMorphs: a key names the same marker only where no ordinal
    // shifted): the live listing's count and stacks against the last
    // pass's; the `h` view's below, once its items are built.
    if (!history_active) {
        const int items = active_marker_count(app);
        app.flag_corners.note_listing(
            lane_hover.listing, static_cast<std::size_t>(items),
            FlagCornerMorphs::stack_signature(items, [&](int i) {
                return active_marker_time_frame(app, i);
            }));
    }
    if (history_active) {
        // THE HISTORY MODE OWNS THE LANE WHOLE (AppState::HistoryMode): no live
        // marker paints. (The lane is not the whole of that suppression — the
        // phase-reset lead-in BAND is a live-marker surface in the WAVEFORM, and
        // it is gated at its own visibility owner, phase_reset_overlay_band in
        // paint_handler.cpp, 2026-08-05.) This arm is the producer of the same two
        // stashes the two marker arms below produce — with `marker_index`
        // carrying an index into app.history_mode.flags rather than into a
        // store, which is what lets hit_test_flag serve the mode's focus click
        // unchanged.
        rebuild_history_diff_flags();
        {
            const std::vector<HistoryDiffFlag>& items = app.history_mode.flags;
            app.flag_corners.note_listing(
                lane_hover.listing, items.size(),
                FlagCornerMorphs::stack_signature(
                    static_cast<int>(items.size()), [&](int i) {
                        return items[static_cast<std::size_t>(i)].time_frame;
                    }));
        }
        playhead_flags(app, tmap_arg, flag_cache.playhead_scratch);
        lane_hover.playhead = flag_cache.playhead_scratch;
        render_history_diff_flags(
            ccr, local_top_strip, flag_lanes, wave_w,
            app.history_mode.flags,
            vp_start, vp_end, lattice_origin,
            history_focus,
            app.history_mode.selection,
            &app.staged_flag_hit_rects,
            &app.staged_marker_stem,
            // THE SAME MAP ARGUMENT the live columns take — a diff flag's frame
            // is an authored SOURCE frame exactly as a marker's is, in both
            // stores, so target view translates it through the same segments and
            // a removed marker lands on the column a live one at that frame
            // would.
            tmap_arg,
            lane_hover);
    } else if (mv == 'P') {
        render_phase_reset_flags(
            ccr, local_top_strip, flag_lanes, wave_w,
            app.phaseresetmarkers.markers(),
            vp_start, vp_end, lattice_origin, sr,
            app.selected_markers,
            // The mode's verdict FOR THIS COLUMN, which paints its two BOUND
            // CELLS (its hop bracket) exactly as the warp column's are painted
            // when the lamp was lit there instead.
            iter_on,
            &app.staged_flag_hit_rects,
            &app.staged_marker_stem,
            tmap_arg,
            drag_overlay,
            lane_hover);
    } else {
        // The WARP column — mv == 'W', the one letter left after the two arms
        // above.
        const std::set<int>& warp_red = warp_red_flag_set_cached(
            app, sr, static_cast<long>(audio.total_frames())).red;
        render_flags(ccr, local_top_strip, flag_lanes, wave_w,
                     app.warpmarkers.markers(),
                     vp_start, vp_end, lattice_origin, sr,
                     app.selected_markers,
                     warp_red,
                     iter_on,
                     &app.staged_flag_hit_rects,
                     &app.staged_marker_stem,
                     tmap_arg,
                     drag_overlay,
                     lane_hover);
    }

    cairo_destroy(ccr);
    // THE ASKS ARE THIS PASS'S (render.h's FlagWidthMotions): an asked key
    // the pass laid out with a pixel started its enter; any other ask lapses.
    app.flag_widths.asked.clear();

    // The lane painter above filled the STAGED stash; this bit hands it to the
    // next frame's promote (GuiPaintHandler::on_redraw), the frame that blits
    // the surface just drawn. Unconditional like that blit — the contract, and
    // why it does not wait behind the displayed-basis freeze, is at
    // AppState::flag_hit_rects.
    app.flag_stash_staged = true;

    flag_cache.fp_vp_start                = vp_start;
    flag_cache.fp_vp_end                  = vp_end;
    flag_cache.fp_lattice_origin          = lattice_origin;
    flag_cache.fp_plate_w                 = wave_w;
    flag_cache.fp_area_w                  = surface_w;
    flag_cache.fp_area_h                  = surface_h;
    flag_cache.fp_origin_y                = origin_y;
    flag_cache.fp_gui_scale_percent       = gui_scale;
    flag_cache.fp_palette_generation      = pal_gen;
    flag_cache.fp_target                  = is_target;
    flag_cache.fp_warp_frame_map_hash            = warp_frame_map_hash;
    flag_cache.fp_warp_generation   = warp_gen;
    flag_cache.fp_phase_reset_generation  = phase_gen;
    flag_cache.fp_drag_overlay_hash       = drag_hash;
    flag_cache.fp_selection_hash          = sel_hash;
    flag_cache.fp_lane_share              = lane_share;
    flag_cache.fp_move_word               = move_word;
    flag_cache.fp_active_markers_view     = mv;
    flag_cache.fp_iteration_mode          = iter_on;
    flag_cache.fp_history_active          = history_active;
    flag_cache.fp_history_index           = history_index;
    flag_cache.fp_history_focus           = history_focus;
    flag_cache.fp_history_generation      = history_generation;
    flag_cache.fp_history_compare         = history_compare;
    flag_cache.fp_history_selection_hash  = history_sel_hash;
    flag_cache.fp_history_commit_count    = history_count;
    flag_cache.fp_history_source          = history_source;
    flag_cache.fp_history_local_index     = history_local_index;

    // Event-synchronized hit geometry, STAGE phase: these OFFSCREEN flags just
    // rebuilt, so stage the
    // map they baked (target view) or a clear (source view); on_redraw promotes
    // it at the frame that blits this cache. THIS IS THE SOLE ITEM-BASIS STAGE
    // SITE (grep app.staged_displayed_valid = true), the stage owner on every
    // viewport/map/dimension change — every one of those
    // changes moves a field of this cache's fingerprint (fp_vp span, map hash,
    // target bit, the plate's width wave_w — keyed by its own field, since a
    // width change need not move the span (the reason is at wave_w) — the
    // surface's dims and origin, the scale), so the rebuild fires and
    // re-stages. A trim-only
    // change stages nothing, which is correct: trim never enters
    // the staged basis values, and the trim's scrim reads the promoted basis
    // per frame. Ruling at the selector.
    if (is_target)
        app.staged_displayed_target_warp_frame_map = wf_cache.fp_warp_frame_map;
    else
        app.staged_displayed_target_warp_frame_map.clear();
    // Stage the displayed VIEWPORT alongside the map — the same fp_vp span the
    // flags just mapped through, over the same width they were column-mapped
    // against. THAT WIDTH IS THE PLATE'S (wave_w == fp_area_w, 2026-08-01 —
    // the derivation is at wave_w above), so the item basis, the plate basis
    // and the flag pass are one {span, width} pair. Staging what the flags
    // were mapped against is what keeps the trim's scrim and the flag hits on
    // the flags' own geometry.
    app.staged_displayed_vp_start = wf_cache.fp_vp_start;
    app.staged_displayed_vp_end   = wf_cache.fp_vp_end;
    app.staged_displayed_area_w   = wave_w;
    app.staged_displayed_lattice_origin = wf_cache.fp_lattice_origin;
    app.staged_displayed_valid = true;

    // THE REBUILD'S OWN DAMAGE IS WHAT IT CHANGED (architect 2026-11-16, the
    // beats: "I think we should build the most optimistic with regards to
    // the scanner and the marker drag and anything that would follow" — a
    // frame that repaints a moved marker and nothing else is a small one,
    // less of the lanes repainted and uploaded; the GPU draws every frame
    // whole, GuiPlatform::present).
    //
    // WHAT THIS REBUILD PUTS ON THE SCREEN: the surface's CUES, blitted over
    // the flags' strip; the STEM RECORD it stages, the playhead's line's tone
    // (paint_playheads) — the damage reaches the waveform for it — and the
    // flags under the playhead, which the ruler's bar reads; all declared
    // HERE, at the one producer, because the stash is both the line's tone
    // source and the hit geometry, staged here and promoted by the frame
    // this damage schedules,
    // so stash and pixels advance at the same frame — and NO FRAME IS
    // SERVED BETWEEN A WRITE AND THIS CHECK: the pre-paint hook runs it
    // ahead of every painted frame (main.cpp), so the frame that shows a
    // write shows the pair laid out after it, with no mutation-site
    // inventory to rot; and, not its product but its
    // charge, THE LEAD-IN BAND, painted live from state whose every input is
    // a field of this fingerprint (paint_phase_reset_lead_in_band's DAMAGE).
    //
    // WHERE THE MISS IS THE MARKER-DRIVEN CONTENT ALONE (content_matches
    // false over a frame that matches — a marker drag's motion, a value
    // drag's step, a nudge, an edit, a selection change, the playhead's
    // flags changing)
    // AND THE RECORD STANDS, the damage is exactly:
    //   * EVERY FLAG THAT DIFFERS from the pass before — one rect a flag,
    //     its previous and present boxes together over the strip's rows
    //     (cue_pass_changed_rects, render.h, which owns the comparison and
    //     why it is every changed pixel of the pass: exact x, the box, the
    //     tones, every segment, the order);
    //   * THE PLAYHEAD'S LINE, WHERE ITS STEM'S TONE CHANGED — the staged
    //     record's tone word against the last rebuild's (FlagCache::
    //     stem_mark; the line under a selected flag wears its fill as
    //     painted, GuiPaintHandler::stem_tone_word), a record arriving or
    //     leaving among the changes: the line's cells at the playhead's own
    //     place (playhead_line_damage_rect). The place needs no compare: a
    //     cursor move damages the line's old and new places itself
    //     (playhead_invalidate_rect, main.cpp);
    //   * THE LEAD-IN BAND'S BOX, where its geometry now differs from the one
    //     the last rebuild compared (FlagCache::band_declared): the box it
    //     had and the box it has, one rect where they meet
    //     (phase_reset_band_damage);
    //   * THE PLAYHEAD'S BAR IN THE LANE, where the flags under the playhead
    //     changed (FlagCache::fp_playhead_flags): its box at the playhead's column
    //     (lane_handle_box), the bar rising or going with them.
    // OLD IS WHAT THE LAST REBUILD LEFT, not what the screen shows, and that
    // is enough: cues and the stem record reach the screen only as a rebuild
    // leaves them (the surface blitted, the stash promoted by the frame that blits
    // it), every rebuild's damage stands until a frame paints it, and a
    // frame paints the newest state under all of it — so the differences of
    // consecutive rebuilds, united, cover the screen's state through to the
    // newest. (The band is the one thing a frame can draw ahead of a
    // rebuild; FlagCache's `band_drawn_undeclared` is its answer.)
    // NOTHING ELSE READS THOSE FIELDS AT PAINT TIME but the ruler's pass,
    // which reads the flags under the playhead for its bar (re-derived by
    // grep 2026-12-03 over the painters' reads of the two stores, the
    // selection, the drag and the flags under the playhead): the keys' faces are the KEYS section's
    // (ui_snapshot.cpp), the chrome's, and owe the canvas nothing.
    //
    // THE WHOLE AREA STAYS — the top strip plus the waveform, on
    // Viewport::invalidate_waveform_area's road (damage_window_top_rows,
    // viewport.h: the viewport's lanes damaged from the surface's first row)
    // because this struct holds no Viewport — FOR EVERYTHING ELSE:
    //   * a miss in any FRAME field (a first build and a (re)allocation
    //     among them: the surface's size is the band's, fp_area_w and
    //     fp_area_h) — every cue may have moved, and the staged basis has;
    //   * a record that does not stand (FlagCache::layout_stands), or a band
    //     some frame drew that no rebuild compared (`band_drawn_undeclared`);
    //   * the `h` view (its items are another list under the same indexes),
    //     but on the lane's moving frames (THE LANE'S MOTION below);
    //   * a change of more than kFlagRebuildNarrowRects rects (the count's
    //     reason at the constant).
    // A REBUILD THAT CHANGED NOTHING VISIBLE DECLARES NOTHING (a focus that
    // moved no flag, no stem tone and no band; a drag armed at its marker's own place):
    // no frame is owed, and the pair it staged is the standing one in every
    // field a reader takes (cue_paints_alike's note, render.cpp), promoted
    // by whatever frame comes next.
    // THE STAGED BASIS ABOVE NEEDS NO MORE: a content-only rebuild re-stages
    // the pair that stands (every value of it is a frame field), so its
    // promote moves no item-basis surface; a frame miss stages a changed
    // pair and declares the whole rect, which is on_redraw's promote's
    // premise.
    // THE BAND AS SHOWN (lead_in_band_shown: the box its painter draws, its
    // flag's motion included), so a frame that steps a lane's or a Move's
    // share declares the band where it stood and where it stands.
    const GuiRect wave = waveform_area(app);
    const GuiPhaseResetBandBox band =
        phase_reset_band_box(lead_in_band_shown(wave), wave);
    const std::optional<uint32_t> stem =
        app.staged_marker_stem
            ? std::optional<uint32_t>(stem_tone_word(*app.staged_marker_stem))
            : std::nullopt;

    std::vector<GuiRect>& rects = flag_cache.damage_scratch;
    rects.clear();
    // THE `h` VIEW TAKES THE NARROW ROAD ON THE LANE'S MOVING FRAMES ALONE
    // (render.h's THE COLUMN'S SWITCH; architect 2026-12-04): over a
    // matching frame the view's list is the one the last pass laid (its
    // walk, reading, column, focus and selection are frame fields), and a
    // moving share declares the whole flags' strip below, so no item is
    // compared by its index; every other `h` rebuild stays whole.
    bool narrow = frame_matches && flag_cache.layout_stands &&
                  !flag_cache.band_drawn_undeclared &&
                  (!history_active || lane_moved);
    if (narrow) {
        // THE LANE'S MOTION (render.h's FlagWidthMotions, THE COLUMN'S
        // SWITCH) MOVES EVERY FLAG OF THE STRIP AT ONCE: where its share
        // moved, the flags' strip across the waveform's columns is the one
        // rect, which every flag's change and the outgoing record's lie in;
        // else each flag that differs.
        if (lane_moved)
            rects.push_back(GuiRect{flag_lanes.columns_x,
                                    flag_lanes.marker_lane.y, wave_w,
                                    flag_lanes.marker_lane.h});
        else
            cue_pass_changed_rects(flag_lanes, wave_w, rects);
        // THE PLAYHEAD'S LINE, where its stem's tone arrived, left or
        // changed: the line's cells at the cursor's place.
        if (stem != flag_cache.stem_mark) {
            const GuiRect r = playhead_line_damage_rect();
            if (r.w > 0 && r.h > 0) rects.push_back(r);
        }
        if (!(band == flag_cache.band_declared))
            phase_reset_band_damage(flag_cache.band_declared, band, rects);
        // THE PLAYHEAD'S BAR IN THE LANE, where the flags under the playhead
        // changed: it rises or goes with them (paint_ruler_row reads the field this
        // tail swaps in), so its box at the playhead's column is declared —
        // the flags' own change and the line's tone are the declarations
        // above.
        if (flag_cache.playhead_scratch != flag_cache.fp_playhead_flags) {
            const PlateViewportBasis basis = plate_viewport_basis();
            const GuiRect r = lane_handle_box(playhead_pixel_x(
                app, static_cast<int64_t>(basis.vp_start), basis.spp,
                basis.lattice_origin));
            if (r.w > 0 && r.h > 0) rects.push_back(r);
        }
        narrow = rects.size() <= kFlagRebuildNarrowRects;
    }
    if (narrow) {
        for (const GuiRect& r : rects)
            gui.invalidate_region(r.x, r.y, r.w, r.h);
    } else {
        damage_window_top_rows(app, gui, wave.y + wave.h);
    }
    // THE RECORD, for the next rebuild (FlagCache's THE REBUILD'S DAMAGE
    // RECORD): this pass's stem mark, the band as compared here, and — all
    // of it now declared — no band drawn ahead.
    flag_cache.stem_mark = stem;
    flag_cache.fp_playhead_flags.swap(flag_cache.playhead_scratch);
    flag_cache.band_declared         = band;
    flag_cache.band_drawn_undeclared = false;
    flag_cache.layout_stands         = true;
}
