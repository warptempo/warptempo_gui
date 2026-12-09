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

// Dead includes removed under grant (architect approval 2026-08-02).
#include "engine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

#include <fftw3.h>

#include "stft_container.h"
#include "limiter.h"
#include "synthesis.h"

namespace {

// Initialize FFTW's thread support for deterministic single-thread plans. Sets
// audio_stft.fftw_threads_inited if init succeeded.
void init_fftw_threads(AudioSTFT& audio_stft) {
    // Per-transform threading intentionally off: channel-level threads
    // (synthesis.cpp) are the parallelism; FFTW internal threads on a single
    // 8192 transform are net-negative and would nest.
    if (fftw_init_threads()) {
        // Single-thread FFTW planning is a determinism invariant: a multi-threaded
        // transform splits the work nondeterministically, breaking bit-identical
        // output. Must stay 1.
        fftw_plan_with_nthreads(1);
        audio_stft.fftw_threads_inited = true;
    } else {
        // Advisory: one stderr line and the render goes on, owning no failure.
        std::cerr << "! fftw_init_threads failed; fftw will run single-threaded.\n";
    }
}

// Engine-boundary input guards. The two validators are fully symmetric
// per column: same per-entry finiteness predicate, same strict-ascent
// predicate, no epsilon band, same loud init refusal. The map simply has
// two columns (src and tgt) to the reset list's one because the objects'
// shapes differ, not their treatment. These init-time hardfails are
// deliberate and stay even though the producers' contract
// (build_warp_frame_map, the parser's phase reset frame map derivation,
// and the prepost trimmer's translate/filter, which preserves strict
// ascent on both columns) makes them unreachable from program-written
// inputs: a breach — a producer bug, or a future driver fed hand-edited
// artifacts — would otherwise render silently wrong deliverable bytes (a
// misinterpolated map, or resets silently skipped by the forward
// synthesis cursor). A loud init refusal is the designed response.
//
// Strictness is the right predicate on both lists because the engine
// validates pre-quantization doubles, and every program path produces
// strictly increasing ones. Authored marker files load with equal times
// permitted, but neither column lets a tie reach the engine. Authored
// positions are whole int64 source frames; build_phase_reset_source_frames
// drops disabled markers and collapses exact-equal enabled resets to one
// event, so its output is strictly increasing by construction, and the
// parser's derivation (a constant N/2 shift plus render-end drops) carries
// that strict ascent through unchanged, with .phaseresetframemap artifacts
// written from that same derivation. On the warp column the render resolver
// collapses exact-same-frame surviving markers to one 1.00 owner,
// guaranteeing >= 1-frame spacing between resolved markers before the build;
// build_warp_frame_map's sub-frame segment error survives as the
// map-artifact contract tripwire. Equal values here therefore always mean a
// breach. No epsilon band on either.
//
// Finiteness is checked explicitly on EVERY entry — including entry zero,
// which the ascent loops never inspect — because the ascent comparisons
// are not finite checks: NaN compares false against everything and would
// slip through, and a trailing +inf passes ascent (inf is greater than
// any finite prior). The producers validate at build time —
// build_warp_frame_map refuses non-positive tempo (its reachable sweep
// backstop) and a non-finite target anchor (its own emission contract, since
// the orchestrators llrint the final anchor before this validator ever runs),
// and the phase reset derivation emits finite authored positions shifted by a
// finite constant — so the finiteness arm HERE is the backstop behind the
// builder's emission contract. STRICT ASCENT, by contrast, is owned HERE at
// the engine, the class-4 last point before silently-wrong bytes; a
// non-ascending (or non-finite) entry always means a breach.

// Validate the (src,tgt) warp_frame_map: non-empty, finite entries, strict
// ascent on both axes. Returns true if OK. The empty refusal guards the
// .back() reads at init (target_total_frames, emit_sample_cap) and the
// map interpolation in the dense schedule: program paths always emit the
// {0,0} seed segment, so an empty map means a hand-edited artifact —
// exactly the breach class these guards exist for. An EMPTY phase reset
// list, by contrast, stays legal in the sibling validator below (no phase
// resets is a normal render): the map is the engine's geometry and must
// have an extent, the reset list is optional point events — arity and
// role, not treatment asymmetry.
//
// Terminal message strings in this file carry sentence-initial capitals
// (architect approval 2026-08-02, the terminal capitalization pass —
// text-only, otherwise byte-identical output). The severity tag takes the
// capital; identifier tokens after it (warp_frame_map, output_buffer,
// limiter_engaged_frames, source_frame_schedule) keep their spelling, and the bracketed pass/status
// tags and the dot-leader progress rows are structured readout rather than
// prose, so they are unchanged.
bool validate_warp_frame_map_strictly_ascending(const std::vector<WarpFrameMapSegment>& map) {
    if (map.empty()) {
        std::cerr << "Error: warp_frame_map is empty (program-written maps "
                     "always carry the {0,0} seed segment).\n";
        return false;
    }
    for (size_t i = 0; i < map.size(); ++i) {
        if (!std::isfinite(map[i].src_frame) || !std::isfinite(map[i].tgt_frame)) {
            std::cerr << "Error: warp_frame_map entry " << i << " is not finite ("
                      << map[i].src_frame << ", "
                      << map[i].tgt_frame << ").\n";
            return false;
        }
        if (i == 0) continue;
        if (map[i].src_frame <= map[i - 1].src_frame) {
            std::cerr << "Error: warp_frame_map entry " << i << " has non-monotonic src_frame ("
                      << map[i - 1].src_frame << " -> "
                      << map[i].src_frame << ").\n";
            return false;
        }
        if (map[i].tgt_frame <= map[i - 1].tgt_frame) {
            std::cerr << "Error: warp_frame_map entry " << i << " has non-monotonic tgt_frame ("
                      << map[i - 1].tgt_frame << " -> "
                      << map[i].tgt_frame << ").\n";
            return false;
        }
    }
    return true;
}

// Validate the phase reset list: finite entries, strictly ascending (see
// the ruling comment above). An empty list is legal — no phase resets is
// a normal render. Returns true if OK.
bool validate_phase_reset_frame_map_strictly_ascending(const std::vector<double>& resets) {
    for (size_t i = 0; i < resets.size(); ++i) {
        if (!std::isfinite(resets[i])) {
            std::cerr << "Error: phase reset entry " << i << " is not finite ("
                      << resets[i] << ").\n";
            return false;
        }
        if (i == 0) continue;
        if (resets[i] <= resets[i - 1]) {
            std::cerr << "Error: phase reset entry " << i << " is not strictly ascending ("
                      << resets[i - 1] << " -> "
                      << resets[i] << ").\n";
            return false;
        }
    }
    return true;
}

} // namespace

EngineResult run_warptempo_engine(const EngineParams& p,
                                  const std::atomic<bool>* cancel_flag,
                                  std::atomic<int>* progress_percent) {
    AudioSTFT audio_stft;

    audio_stft.cancel_flag = cancel_flag;
    // The synthesis percent's report (architect approval 2026-12-09).
    audio_stft.progress_percent = progress_percent;

    init_fftw_threads(audio_stft);

    // Buffer-out only: the output buffer is the engine's sole sink; encode
    // lives orchestrator-side in the prepost chain. The null check is a
    // crash-prevention breach check, breach-only (both orchestrators set it).
    if (p.output_buffer == nullptr) {
        std::cerr << "Error: output_buffer is required "
                     "(the engine is buffer-out only).\n";
        return EngineResult::Failed;
    }
    // The limiter's engaged-frames report is required the same way (architect
    // approval 2026-11-05; the field's contract at engine.h): a
    // crash-prevention breach check, breach-only — both orchestrators supply
    // one, the CLI discarding it.
    if (p.limiter_engaged_frames == nullptr) {
        std::cerr << "Error: limiter_engaged_frames is required "
                     "(the spectral limiter reports where it engaged).\n";
        return EngineResult::Failed;
    }

    // Populate warp_frame_map from caller and validate strict ascent. Whole-segment
    // copy carries the precise breakpoints; the dense schedule still reads the
    // rounded fields until the interpolation flip.
    audio_stft.warp_frame_map = p.warp_frame_map;
    if (!validate_warp_frame_map_strictly_ascending(audio_stft.warp_frame_map)) return EngineResult::Failed;
    if (!validate_phase_reset_frame_map_strictly_ascending(p.phase_reset_frame_map)) return EngineResult::Failed;

    // Source-buffer parameters: a crash-prevention breach check, breach-only.
    if (p.source_audio_samples == nullptr || p.source_audio_frames == 0 ||
        p.source_channels <= 0 || p.source_sample_rate <= 0) {
        std::cerr << "Error: source buffer parameters are invalid "
                     "(samples=" << static_cast<const void*>(p.source_audio_samples)
                  << ", frames=" << p.source_audio_frames
                  << ", channels=" << p.source_channels
                  << ", sr=" << p.source_sample_rate << ")\n";
        return EngineResult::Failed;
    }

    audio_stft.src_info.samplerate = p.source_sample_rate;
    audio_stft.src_info.channels   = p.source_channels;
    audio_stft.src_info.frames     = static_cast<int64_t>(p.source_audio_frames);

    audio_stft.src_samples = p.source_audio_samples;
    audio_stft.channels = audio_stft.src_info.channels;
    audio_stft.target_total_frames =
        static_cast<size_t>(std::llrint(audio_stft.warp_frame_map.back().tgt_frame)) +
        audio_stft.N;

    audio_stft.init_fftw();
    // Emit cap: the map's last anchor is the engine's single termination
    // owner. Output length is llrint of the last anchor's target on every
    // path — map-extent emission is pure full-render behavior, and a trimmed
    // render's translated map carries its own closing anchor, so trimmed
    // renders behave exactly like full renders here; map_source_to_target at
    // the final node is exactly that node's target, so read it direct.
    // Resolved here, before the dense schedule is generated.
    const double tgt_end = audio_stft.warp_frame_map.back().tgt_frame;
    audio_stft.emit_sample_cap = static_cast<int64_t>(std::llrint(tgt_end));
    // A sub-half-sample final target rounds to a zero cap, and the synthesis
    // loop reads cap 0 as uncapped — the render would emit the full STFT
    // tail instead of a near-zero-length deliverable. A deliverable of zero
    // samples is not renderable output, so refuse it here. Like the
    // strict-ascent validators above, this is a breach tripwire for
    // hand-edited artifacts (the trimmer's closing anchor rounds to at least
    // one sample by its validated geometry, and full maps carry the source's
    // whole target extent); a breach would otherwise render silently wrong
    // bytes.
    // IT IS NOT WHOLLY UNREACHABLE FROM PROGRAM-WRITTEN INPUT, recorded
    // 2026-09-02 (architect approval 2026-09-02, comment-only): a LOAD-LEGAL
    // source of seven frames or fewer, rendered at the tempo bracket's ×16
    // ceiling, projects to under one output sample and lands here. The GUI
    // then cards "Render failed: engine failed" — the engine has no reason
    // string to hand up — and leaves a freshly created, empty `render/`
    // behind, the folder being made above this refusal. Left as it is: a
    // seven-frame wav is not a piece, and giving this arm its own sentence
    // would be a frozen touch for a case nobody reaches by working.
    if (audio_stft.emit_sample_cap <= 0) {
        std::cerr << "Error: render refused: final map target of "
                  << tgt_end
                  << " frames rounds to zero output samples\n";
        audio_stft.cleanup();
        return EngineResult::Failed;
    }

    // The projection refusals (implausible allocation, RIFF limits) run
    // orchestrator-side before the engine is invoked
    // (validate_render_projection in src/prepost/trimmer.h), preserving the
    // refuse-before-cost property without the engine knowing encode shapes.

    // Source read schedule. Absent a supplied schedule the engine generates
    // its own from the map — the full-render path, the existing code
    // unchanged. A supplied schedule (trimmed renders only in practice — a
    // recorded asymmetry) is adopted VERBATIM after a loud shape check: it
    // must carry exactly the entry count generation would produce (t_s
    // stepping R_s over [0, target_total_frames), counted with the SAME loop
    // as generate_source_frame_positions so the two counts cannot drift) and
    // be nondecreasing (generation is nondecreasing because the map is
    // monotone; equal neighbours are legal under extreme slow-downs). A breach
    // here means a hand-built EngineParams; refuse it loudly like the
    // strict-ascent validators above.
    if (p.source_frame_schedule) {
        size_t expected_count = 0;
        for (size_t t_s = 0; t_s < audio_stft.target_total_frames;
             t_s += audio_stft.R_s) {
            ++expected_count;
        }
        if (p.source_frame_schedule->size() != expected_count) {
            std::cerr << "Error: supplied source_frame_schedule has "
                      << p.source_frame_schedule->size()
                      << " entries; the map's target extent needs "
                      << expected_count << ".\n";
            audio_stft.cleanup();
            return EngineResult::Failed;
        }
        for (size_t m = 1; m < p.source_frame_schedule->size(); ++m) {
            if ((*p.source_frame_schedule)[m] <
                (*p.source_frame_schedule)[m - 1]) {
                std::cerr << "Error: supplied source_frame_schedule decreases "
                             "at entry " << m << " ("
                          << (*p.source_frame_schedule)[m - 1] << " -> "
                          << (*p.source_frame_schedule)[m] << ").\n";
                audio_stft.cleanup();
                return EngineResult::Failed;
            }
        }
        audio_stft.source_frame_positions = *p.source_frame_schedule;
    } else {
        audio_stft.source_frame_positions =
            audio_stft.generate_source_frame_positions();
    }

    double duration_sec = static_cast<double>(audio_stft.emit_sample_cap) /
                          audio_stft.src_info.samplerate;
    std::cout << "[warptempo] source: <in-memory buffer, "
              << p.source_audio_frames << " frames>"
              << ", target: " << std::fixed << duration_sec << "s at "
              << audio_stft.src_info.samplerate << "Hz\n";

    Limiter        limiter;
    Synthesis      synthesis;

    // Pass 1: phase reset placement.
    audio_stft.phase_reset_placements.clear();
    audio_stft.phase_reset_placements.reserve(p.phase_reset_frame_map.size());
    const auto& fm = audio_stft.source_frame_positions;
    // The src-frame -> synth-frame upper_bound filter drops entries before
    // the first frame.
    for (size_t i = 0; i < p.phase_reset_frame_map.size(); ++i) {
        // Quantization into the integer query schedule happens here,
        // engine-owned, symmetric with generate_source_frame_positions.
        // Rounding before the less-than-or-equal search makes a position
        // within half a sample below a schedule entry count as at that entry.
        const int64_t F =
            static_cast<int64_t>(std::llrint(p.phase_reset_frame_map[i]));
        auto it = std::upper_bound(fm.begin(), fm.end(), F);
        if (it == fm.begin()) continue;
        --it;
        size_t s = static_cast<size_t>(it - fm.begin());
        audio_stft.phase_reset_placements.push_back({static_cast<int>(s)});
    }
    std::cout << "[pass 1/3"
              << "] phase reset placement............. "
              << audio_stft.phase_reset_placements.size()
              << " phase resets\n";

    // Pass 2: synthesis (clean render) into the caller-owned output buffer.
    // process_to_buffer applies no attenuation; the spectral limiter (Pass 3
    // below) then runs in place on this buffer.
    synthesis.process_to_buffer(audio_stft, p.output_buffer);
    // Pass boundaries check the raw flag alongside cancellation_observed: a
    // kill that lands after a pass's last internal check must still stop the
    // render here rather than letting the remaining passes run to a Success
    // return the dispatcher already abandoned.
    auto cancel_pending = [&]() {
        return audio_stft.cancellation_observed ||
               (audio_stft.cancel_flag && audio_stft.cancel_flag->load());
    };
    if (cancel_pending()) {
        std::cerr << "[cancelled]\n";
        audio_stft.cleanup();
        return EngineResult::Cancelled;
    }

    // Pass 3: the spectral limiter, applied in place on the emitted buffer.
    // The peak stage and the encode both live orchestrator-side, downstream
    // of the engine. The limiter fills the caller's engaged-frames list here
    // and nowhere else (architect approval 2026-11-05; the field's contract
    // at engine.h) — a report beside the render, not a change to it.
    {
        std::vector<float>& buf = *p.output_buffer;
        limiter.process(audio_stft, buf,
                        *p.limiter_engaged_frames);  // spectral -0.3
        if (cancel_pending()) {
            std::cerr << "[cancelled]\n";
            audio_stft.cleanup();
            return EngineResult::Cancelled;
        }
    }

    if (cancel_pending()) {
        std::cerr << "[cancelled]\n";
        audio_stft.cleanup();
        return EngineResult::Cancelled;
    }
    std::cout << "[success]\n";

    audio_stft.cleanup();
    return EngineResult::Success;
}
