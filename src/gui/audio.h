#pragma once
#include <array>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "waveform_gain.h"

// Owns an audio file's sample buffer, a fixed-stride min/max peak pyramid
// (int16 cache levels on a powers-of-4 stride ladder) and the waveform
// picture's continuous gain curve. No knowledge of Cairo or progress UI.
// Synchronous loader with a progress callback that the caller wires up to its
// UI; the gain curve alone is derived after the load on a thread of its own
// (gain_curve_ready below).
class GuiAudio {
public:
    using ProgressCallback = std::function<void(float)>;

    // Number of CACHED pyramid levels (level 0, the raw samples, is not one of
    // them — see num_levels()). The strides themselves live in exactly one
    // place, audio.cpp's kStrides; this is the count both that list and the
    // storage array below are sized by, so the two cannot drift.
    static constexpr int kCacheLevels = 13;

    // Implementation detail of the peak cache. Public only so the cache
    // reader/writer free functions in audio.cpp can name the type.
    // Each PyramidLevel holds a fixed stride, the number of (min,max) pairs
    // covering the source, and per-channel flat int16 storage interleaved as
    // (min0, max0, min1, max1, ...). Quantization: clamp(v,-1,1) * 32767.
    struct PyramidLevel {
        int32_t stride     = 0;
        int64_t pair_count = 0;
        std::vector<std::vector<int16_t>> pairs;  // pairs[ch][2*p..2*p+1]
    };

    // Opens `path` via the in-tree codec library, reads all frames, and builds the pyramid.
    // Returns true on success. On failure, writes a diagnostic to stderr and
    // returns false. `on_progress` is invoked with a value in [0.0, 1.0]
    // periodically during pyramid construction; it may be empty.
    // The picture's gain curve (gain_curve below) is NOT part of the load:
    // load() starts its derivation on a thread of its own once the samples are
    // published and returns without waiting for it (gain_curve_ready below).
    // `working_column` is the device's working column for this source's rate
    // (working_column_frames, app_state.h, computed by the loader from the
    // process's held display width): load() publishes it beside the rate and
    // hands it to the gain derivation, whose analysis column it is.
    bool load(const std::string& path, int64_t working_column,
              const ProgressCallback& on_progress);

    int64_t total_frames()    const { return total_frames_; }
    uint64_t source_load_size()  const { return load_identity_size_; }
    int64_t  source_load_mtime() const { return load_identity_mtime_; }
    int     sample_rate()     const { return sample_rate_; }
    // THE WORKING COLUMN, the zoom map's one parameter (spp = column ×
    // 2^(level − 2), samples_per_pixel_at) and the gain analysis's column:
    // whole source frames per pixel at the working zoom on this device, fixed
    // for this audio's lifetime (the rule at working_column_frames,
    // app_state.h). Nothing reads it before a load: the no-audio state greys
    // every face, and the one fork that reaches the map
    // (overview_command_target — Zoom to Fit's hover name and its glyph,
    // 2026-11-02) answers its no-op first there; the assert is
    // that claim.
    int64_t working_column()  const {
        assert(working_column_ > 0);
        return working_column_;
    }
    int     channels()        const { return channels_; }

    // Raw interleaved float32 sample buffer. The pointer is valid as long as
    // this GuiAudio instance is alive and no new buffer has been installed. The
    // playback engine reads samples off the audio callback thread; the caller
    // must orchestrate lifetime so the device is stopped before the buffer
    // goes away (see GuiPlayback::shutdown).
    const float* samples_ptr() const { return samples_ ? samples_->data() : nullptr; }

    // Shared handle to the one immutable sample buffer this instance published.
    // A render dispatch copies this handle into its RenderRequest so the
    // worker's handle keeps the buffer alive until the request dies.
    // Contract: the source is loaded ONCE PER PROJECT and the pointed-to vector
    // is never mutated after publish. A GuiAudio is built and torn down inside
    // `run_project` (main.cpp), so an Open Project reopen arrives at a NEW
    // GuiAudio over a new source rather than swapping this buffer under a
    // reader; inside one project nothing loads a source at all (`'` load in
    // place replaces the marker stores and the engine block, never the
    // samples).
    std::shared_ptr<const std::vector<float>> samples_shared() const;

    // Total number of pyramid levels, counting level 0 (raw samples).
    int num_levels() const;

    // The level to read for a column covering `span_samples` SOURCE samples:
    // the coarsest cached level whose stride still fits inside the span, else 0
    // (raw) when the span is finer than the finest stride. Result is always a
    // valid argument for get_peak_range — clamped into [0, num_levels()-1].
    //
    // THE LEVEL IS A COST CHOICE, NOT A PICTURE CHOICE (architect 2026-10-30):
    // get_peak_range returns the exact extrema of its range at every level, so
    // the level decides only how many words the read touches, never what the
    // column shows.
    //
    // This is the ONE level-choosing owner, so no caller needs to know the
    // stride ladder. Choosing from the column's own mapped SOURCE span (rather
    // than a viewport-wide estimate) is what bounds the per-column work in
    // target view, where the local source/target slope can reach 16x and a
    // global estimate therefore understates a compressed column's true span by
    // the same factor. Span is a double so a caller can pass the exact
    // fractional mapped width rather than a rounded one.
    //
    // THE RESULTING PER-COLUMN READ BOUND, per channel — UNCONDITIONAL, in
    // BOTH views, for every input the loader accepts:
    //   - a cached level L (1..13, stride s = 16 * 4^(L-1)) reads AT MOST
    //     4 + 6(L-1) pairs and 30 raw samples. The level is chosen so
    //     s <= span < kReductionFactor*s, and the caller rounds the two
    //     endpoints INDEPENDENTLY, adding under one sample, so the integer
    //     range is at most 4s wide. Its whole level-L bins: at most 4 (four
    //     only when the range is 4s wide and aligned, leaving no edge, or at
    //     the source's end, whose last bin is short; otherwise at most 3).
    //     Each of the two partial edges is under s wide and aligned to a bin
    //     boundary at one end, so at every finer cached level it holds at
    //     most kReductionFactor-1 = 3 whole bins and one smaller remainder,
    //     and the remainder under the finest stride is at most 15 raw
    //     samples: per edge 3(L-1) pairs + 15 samples. A range holding no
    //     whole level-L bin is under 2s wide and straddles at most one
    //     level-L boundary, whose two sides are two such edges, so it costs
    //     no more. Hence 4 + 2*3(L-1) pairs + 2*15 samples: 4 pairs and 30
    //     samples at L = 1 (the working zoom's stride 16), 76 pairs and 30
    //     samples at the top rung L = 13.
    //   - raw (level 0) reads AT MOST 16 samples — one more than the finest
    //     stride, NOT one less. Raw is selected for a span strictly below 16,
    //     but the caller rounds the two endpoints INDEPENDENTLY, which can
    //     widen a sub-16 float span to a 16-sample integer range (0.49 -> 16.48
    //     is a width of 15.99 that rounds to [0, 16)).
    //
    // It holds in TARGET view too, with no scoping or tempo caveat, because
    // get_peak_range clamps end_sample to total_frames_: no column can read
    // past the source however long tempo makes the target timeline or however
    // sharply the local slope concentrates. The source is RIFF-bounded, and the
    // ladder's top rung is sized so that four times it exceeds that bound — see
    // the reach derivation at kStrides for the arithmetic.
    int level_for_span(double span_samples) const;

    // Returns the EXACT (min, max) over source-sample indices
    // [start_sample, end_sample) on `channel` — the answer a raw scan gives, up
    // to the cached levels' int16 quantization — at every `level`. Level 0
    // scans raw samples; levels 1..kCacheLevels pick a rung of the powers-of-4
    // stride ladder (see kStrides in audio.cpp) whose WHOLE bins inside the
    // range are reduced from that rung, the two partial edges resolved the
    // same way at the next finer rung, down to raw samples under the finest
    // stride. So the level is a cost choice only (the bound is at
    // level_for_span). Levels above the deepest cached level clamp to it.
    // Inputs are clamped; an empty range returns (0, 0).
    //
    // WHY EXACT (architect 2026-10-30): reading whole bins of the chosen rung
    // widened each column by up to a stride on each side, an over-read of
    // 1 + stride/span times the column that sawtoothed with the zoom (about 2x
    // just past each rung, 1.25x just under the next) and popped the picture's
    // density at every rung crossing. The picture must be a continuous
    // function of the zoom: he aims at troughs and zero crossings, not
    // thickness.
    std::pair<float,float> get_peak_range(int channel,
                                          int level,
                                          int64_t start_sample,
                                          int64_t end_sample) const;

    // THE PICTURE'S CONTINUOUS GAIN over source frames (derive_waveform_gain,
    // waveform_gain.h, which owns the rule), DERIVED OFF THE LOAD PATH
    // (architect 2026-09-24): load() publishes the samples and then starts
    // ONE PLAIN std::thread that holds its own reference to them, derives the
    // curve, prints its own stderr line (`gain_derive=... ms`, which the
    // tablet routes to logcat with every other stderr line) and sets the
    // ready flag. Nothing needs the curve at load — the magnification bit
    // starts dark at every open and stays dark while the curve is pending;
    // stored lit, it is seated lit from the device key `lit_lamps` as soon
    // as the curve is ready (AppState::magnification_seat_pending,
    // 2026-11-24) — so the load does not wait out the derivation and
    // THE LIT SUMMARY built inside it (waveform_gain.h; architect 2026-11-15;
    // the derivation alone was measured at ~115 ms on the tablet, the
    // summary's build about as much again by the Mac's measure).
    //
    // THE READY FLAG's one reader outside this class is
    // waveform_magnification_toggle_actionable (warp_frame_map_view.h): the
    // backtick and the lamp's face refuse and
    // grey until it stands, so the lamp cannot be lit before the curve exists.
    // gain_curve() is readable only once gain_curve_ready() has returned true
    // (asserted). Immutable from then on, like the pyramid — so the waveform
    // worker reads it through its job's audio pointer with no owned snapshot.
    // Whether and how far a plate applies it is the share of the
    // magnification the picture is drawn at (waveform_magnify_share,
    // warp_frame_map_view.h: the lamp's end at rest, its spring's value in
    // flight). Pixels only: no sample and no render input reads it.
    bool gain_curve_ready() const {
        return gain_ && gain_->ready.load(std::memory_order_acquire);
    }
    const WaveformGainCurve& gain_curve() const;

private:
    std::shared_ptr<const std::vector<float>> samples_;
    int64_t            total_frames_    = 0;
    int                sample_rate_     = 0;
    int64_t            working_column_  = 0;
    int                channels_        = 0;
    int                render_channels_ = 0;

    // Size and mtime of the source file at the moment its samples were
    // decoded into this buffer, captured through the same stat_file_identity
    // used by the render fingerprint. The render pipeline records these
    // directly as a wav render's fingerprint source identity; the source is
    // immutable for the process lifetime, so there is no on-disk re-stat.
    // load() refuses a source it cannot stat, so both fields are valid
    // whenever a source is loaded.
    // THE STAT PRECEDES THE DECODE, and there is a hair of a window in it
    // (2026-09-02): if the source file were REPLACED between the stat
    // and wav_read_full's own open, this identity would name the old file
    // while the buffer held the new samples, and a render's fingerprint would
    // then attest the wrong pair. It is startup-only — the identity is
    // captured once per project open and the source is immutable for the rest
    // of the session — and it needs the architect to publish over his own
    // source in that instant, so it is recorded rather than closed with a
    // post-decode re-stat.
    uint64_t load_identity_size_ = 0;
    int64_t  load_identity_mtime_ = 0;

    // The fixed-stride cache levels (powers-of-4 ladder, see kStrides in
    // audio.cpp). Populated either from the on-disk `<basename>.peaks` sidecar
    // or by streaming over the freshly built sample buffer on cache miss.
    std::array<PyramidLevel, kCacheLevels> levels_;

    // THE DERIVATION'S STATE, on the heap so that its address is stable
    // across GuiAudio's moves (the loader builds a GuiAudio and move-assigns
    // it into run_project's, file_loader.cpp): the thread writes `curve` and
    // then `ready`, and touches nothing else but its own copy of the samples'
    // shared_ptr. No cancel, no completion signal, no platform hook, by
    // ruling. THE DESTRUCTOR JOINS the thread before `curve` dies, and it is
    // the only join: it runs when the owning GuiAudio is destroyed (the end of
    // run_project), when a move-assignment replaces the owner's pointer, and
    // when a later load() on the same object replaces it at publish (none
    // does: the loader loads a fresh GuiAudio and moves it in) — so a
    // close waits out at most the rest of the derivation, by design, and
    // nothing the thread touches can die under it.
    //
    // THE HAPPENS-BEFORE CHAIN to every reader of `curve`: the thread writes
    // `curve`, then ready.store(release); a reader's gain_curve_ready()
    // (acquire) that sees true sees the whole curve. The read the chain rests
    // on is the one that lets the lamp light: the key's arm refuses and the
    // open's sticky seat waits until waveform_magnification_toggle_actionable
    // answers true, so show_waveform_magnification is lit only after a true
    // acquire on the GUI thread (the key's published predicate reads the
    // same flag, and gain_curve() asserts it at use, both consistent with
    // that read); every
    // plate that applies the curve does so only at a nonzero share of the
    // magnification (waveform_magnify_share: the lamp lit, or its spring
    // running from or to a lit lamp), so after that read, on the GUI
    // thread, or on the waveform
    // worker through a job the GUI thread submitted after it — the job
    // hand-off being the worker's own synchronization.
    struct GainDerivation {
        WaveformGainCurve curve;
        std::atomic<bool> ready{false};
        std::thread       thread;
        GainDerivation() = default;
        GainDerivation(const GainDerivation&) = delete;
        GainDerivation& operator=(const GainDerivation&) = delete;
        ~GainDerivation() {
            if (thread.joinable()) thread.join();
        }
    };
    std::unique_ptr<GainDerivation> gain_;
};
