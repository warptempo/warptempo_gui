#include "audio.h"
#include "render_cache.h"

#include "audio_probe.h"
#include "wav_io.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include <type_traits>
#include <vector>
#include <unistd.h>

namespace {

// `.peaks` format (v10) ----------------------------------------------------
//
// The layout below is the current version's (kCacheVersion, below): the
// pyramid, then the picture's gain curve. A file of any other version takes
// the stale path. All numbers are this device's native byte order: the file
// is this device's, written and read by the one binary beside its source.
//
// 32-byte fixed preamble:
//   off 0  | 8  | private cache magic
//   off 8  | 2  | version (uint16, currently kCacheVersion = 10)
//   off 10 | 2  | flags   (uint16, written 0)
//   off 12 | 8  | source_size  (int64, bytes)
//   off 20 | 8  | source_mtime (int64, nanoseconds)
//   off 28 | 4  | sample_rate  (int32)
//
// Owner discriminator (length-prefixed string, immediately after the
// preamble):
//   4          | owner_len (uint32, bytes; bounded, an over-long value is a
//                miss, not a hard error)
//   owner_len  | source basename WITH extension, exact bytes, case-sensitive
//                (the final path component, e.g. "take.wav"). Distinguishes
//                same-stem sources like take.wav / take.WAV that share
//                size/mtime/rate/frames/channels.
//
// Body header (16 bytes):
//   8 | total_frames    (int64)
//   1 | render_channels (uint8, 1 or 2)
//   1 | num_levels      (uint8, = kNumLevels)
//   6 | reserved (zero)
//
// Then for each level in ascending stride order:
//   4 | stride     (int32)
//   8 | pair_count (int64)
//   ? | int16 data, channel-major: all of channel 0's pairs first
//       (pair_count * 4 bytes), then channel 1 if render_channels == 2.
//       Each pair is (min_int16, max_int16).
//
// Quantization: v in [-1, 1] -> int16 nearbyint(clamp(v) * 32767), computed
// in DOUBLE — quantize_unit below, where the rule is stated in full.
// Out-of-range source peaks clip at the boundary.
//
// Then THE GAIN CURVE (WaveformGainCurve, waveform_gain.h; architect
// 2026-12-07: the curve is part of the cache), every field in this order,
// the values the exact bytes derive_waveform_gain returned — doubles as
// doubles, floats as floats, the int16 entries as they are — so a curve read
// back is bit for bit the curve derived. One count stands for `gain` and
// `inner_scale` together, `expander_multiplier` and `level_begin` each have a
// count of their own, and the lit entries have none (their length is
// level_begin's last value):
//   8          | column_frames   (int64; the load's working column)
//   8          | hop_frames      (int64; a whole number of columns, > 0)
//   8          | hop_count H     (int64; = ceil(C / (hop_frames / column));
//                                 the count of gain and inner_scale both)
//   H * 8      | gain            (double per hop)
//   H * 8      | inner_scale     (double per hop)
//   8          | column_count C  (int64; = ceil(total_frames / column);
//                                 expander_multiplier's count)
//   C * 4      | expander_multiplier (float per working column)
//   8          | level_begin count B (int64; the lit summary's levels + 1)
//   B * 8      | level_begin     (int64; the factor-4 ladder over C,
//                                 kWaveformLitSummaryFactor, recomputed by
//                                 the reader and required equal)
//   E * 8      | lit summary entries, channel 0 (no count: E = level_begin's
//                last value; each WaveformLitEntry outer_min, outer_max,
//                inner_min, inner_max, int16 each)
//   E * 8      | lit summary entries, channel 1 (no count, the same E)
// Both channels' entries are always written and read, whatever the file's
// render_channels (the summary holds two channels, the writer and the reader
// loop over both). Every count is checked against the one the source and the
// column imply before anything is allocated, and the entries' length is the
// checked level_begin's, so a corrupt or truncated file is a cheap
// miss (corrupt(): logged, rebuilt), never a memory event and never a
// partial accept.
//
// WHAT MAKES A STORED CURVE THIS LOAD'S CURVE: the curve is a pure function
// of the decoded samples, the working column and the derivation's rule. The
// preamble's source identity (size, mtime, rate, owner, frames, channels)
// names the samples; THE WORKING COLUMN is the device's (working_column_frames,
// app_state.h: the held display width and the rate), handed to load(), and a
// stored curve at another column is not this device's, so the file is STALE
// and rebuilt; THE RULE — the derivation's math and its ten hard-coded
// constants (waveform_gain.cpp) — is named by kCacheVersion below, which a
// change to either bumps.

constexpr char     kCacheMagic[8]         = "WTPEAKS";
// Bumped whenever the BYTES CHANGE MEANING — the ladder's shape or the values
// on it, the curve's framing, or THE CURVE'S RULE: a change to the gain
// derivation's math or to one of its ten constants (waveform_gain.cpp) leaves
// every stored curve the bytes of another rule, so it bumps this in the same
// commit as it bumps kWaveformGainVersion (waveform_gain.h). v10's body is
// the thirteen-rung powers-of-four ladder carrying quantize_unit's (double
// nearbyint) int16 words, then the gain curve of kWaveformGainVersion 20
// (architect 2026-12-07); an older version holds another body (another
// ladder, other words, or no curve). VERSION 8 IS NEVER USED: it
// named a different body in a withdrawn build and files of it may rest on
// disk. An older file therefore fails
// the version compare and takes the ordinary STALE path — logged, rebuilt,
// never partially accepted and never surfaced to the user as an error.
//
// THE BUMP IS LOAD-BEARING, not bookkeeping: the version compare runs BEFORE
// the level-count compare in try_load_cache, so an old file exits through
// stale() and never reaches the hdr_nl != kNumLevels branch, which would report
// CORRUPT for what is merely an older schema. Any future change to kStrides or
// kNumLevels must bump this in the same commit for that reason — and so must
// any change to the quantizer, which leaves the framing intact and would
// otherwise leave two sets of values under one version number.
//
// The sidecar's pair count is ~1/16 + 1/64 + ... of the raw frames
// (architect 2026-07-26: "ok to bump cache file size", the cost of the
// smoother zoom ladder). Every rung past the first costs a quarter of the one
// before it, so the deep tail is free in practice — on 13.2M-frame material
// the four deepest rungs hold about 4, 1, 1 and 1 pairs.
constexpr uint16_t kCacheVersion          = 10;
// THE PAIR THE RULE TIES (kCacheVersion's paragraph above): the stored curve
// is kWaveformGainVersion's, so a bump of that version stops here until this
// one is bumped beside it and the pair restated.
static_assert(kWaveformGainVersion == 20,
              "the gain's rule changed: bump kCacheVersion with it and "
              "restate this pair");
constexpr int      kStreamFramesPerChunk  = 65536;
// Bounds the owner-discriminator string so a corrupt header is a cheap cache
// miss rather than a memory-pressure event.
constexpr uint32_t kMaxOwnerBytes         = 4096;

// THE STRIDE LADDER — the single authoritative list. Powers of four, so each
// level covers 4x its predecessor. Every level after the first folds from the
// PREVIOUS level by kReductionFactor, so the ratio is the reduction factor by
// construction. The ladder's density is purely a COST matter: get_peak_range
// reads the exact extrema at every rung (architect 2026-10-30), so a rung
// crossing changes nothing in the picture; a denser ladder only shortens the
// whole-bin runs a read reduces, a sparser one only lengthens its edge walks.
//
// WHY IT REACHES 268435456 — the top rung is derived, not picked, and it closes
// the per-column read bound for EVERY accepted input in BOTH views.
//
// A span stays inside the per-column bound (stated at level_for_span's
// declaration) while it is under kReductionFactor x the top stride (that
// PRODUCT is what must exceed the worst span, not the top stride alone):
// 4 x 268435456 = 1073741824 = 2^30 frames. Past it the level would clamp to
// the top rung and the read's whole top-rung bins would grow with the span.
//
// The worst span any read can present is bounded by the SOURCE total, because
// get_peak_range CLAMPS end_sample to total_frames_ before touching a level. So
// however long a target timeline grows under tempo, and however sharply the
// local slope concentrates, a column can never read past the source. And the
// source is RIFF-bounded: the format accepting the most frames per byte is
// 16-bit stereo at 4 bytes/frame, giving under 2^30 frames inside the 4 GiB
// ceiling (strictly under, once headers are counted). Worst span < 2^30 = 4 x
// top stride, hence a column's range holds at most four top-rung bins and the
// read stays inside the bound — no view scoping, no tempo caveat, no
// saturation case.
constexpr int      kNumLevels             = GuiAudio::kCacheLevels;
constexpr int32_t  kStrides[kNumLevels]   = { 16, 64, 256, 1024, 4096, 16384,
                                              65536, 262144, 1048576, 4194304,
                                              16777216, 67108864, 268435456 };
constexpr int      kReductionFactor       = 4;
constexpr double   kQuantScale            = 32767.0;
// Reserve the first 95% of the progress budget for the dominant level-1 pass;
// the deeper levels fold from in-memory int16 buffers and finish in
// microseconds.
constexpr float    kLevel1Share           = 0.95f;

static_assert(kStrides[0] > 0, "finest stride must be positive");
// EVERY adjacent rung, not just the endpoints: the builder folds level L from
// level L-1 over exactly kReductionFactor bins and then labels the result with
// the explicit kStrides[L], so any rung that is not its predecessor times the
// reduction factor would ship data whose real stride disagrees with its own
// header. Checking only first-vs-last would let an intermediate edit (say 64 ->
// 80, endpoints untouched) through.
static_assert([] {
    for (int L = 1; L < kNumLevels; ++L) {
        if (kStrides[L] != kStrides[L - 1] * kReductionFactor) return false;
    }
    return true;
}(), "each kStrides rung must be its predecessor times kReductionFactor — the "
     "fold builds every level from the previous one");

// THE ONE QUANTIZER onto the int16 display lattice, shared by both channels and
// therefore by every rung (the deeper levels fold the quantized words and never
// requantize): clamp to [-1, 1], scale by 32767, round with std::nearbyint —
// the project's rounding rule, banker's under the default mode — in DOUBLE, a
// float caller promoting at the call. WHY DOUBLE: a FLOAT product can land ON
// a half that the exact double product is just under — a representable float
// near 1.5259e-5 gives 0.5f in float but 0.49999999953 in double, so a float
// `std::lround(v * kQuantScale)` (half-away-from-zero) answers 1 where this
// answers 0, a difference beyond ties. The lattice is DISPLAY-ONLY, no audio
// path reads a pyramid, and every reader either dequantizes stored extrema
// (get_peak_range) or folds them by min/max (the deeper levels above), so no
// consumer assumes either rounding rule. Float-quantized words rest in older
// sidecars, which the version compare turns away.
inline int16_t quantize_unit(double v) {
    if (v < -1.0) v = -1.0;
    if (v >  1.0) v =  1.0;
    return static_cast<int16_t>(std::nearbyint(v * kQuantScale));
}
inline float dequantize_i16(int16_t q) {
    return static_cast<float>(q) / static_cast<float>(kQuantScale);
}

std::shared_ptr<const std::vector<float>>
make_immutable_samples(std::vector<float>&& samples) {
    std::shared_ptr<std::vector<float>> owned =
        std::make_shared<std::vector<float>>(std::move(samples));
    return owned;
}

std::string cache_path_for(const std::string& source) {
    // Sibling of the audio file with the source's extension swapped to
    // `.peaks`. For `song.wav` this is `song.peaks`; legacy double-extension
    // sidecars are obsolete and any such files left on disk are disposable.
    std::filesystem::path p(source);
    p.replace_extension(".peaks");
    return p.string();
}

std::string owner_name_for(const std::string& source) {
    // The source file's final path component WITH extension, exact bytes and
    // case-sensitive, so same-stem siblings (take.wav / take.WAV) that share
    // size/mtime/rate/frames/channels never accept each other's peaks.
    return std::filesystem::path(source).filename().string();
}

bool stat_size_mtime(const std::string& path, int64_t& size, int64_t& mtime) {
    RenderFileIdentity identity;
    if (!stat_file_identity(path, identity) ||
        identity.size > static_cast<uint64_t>(
                            std::numeric_limits<int64_t>::max())) {
        return false;
    }
    size  = static_cast<int64_t>(identity.size);
    mtime = identity.mtime;
    return true;
}

void reset_levels(std::array<GuiAudio::PyramidLevel, kNumLevels>& levels) {
    for (auto& L : levels) {
        L.stride     = 0;
        L.pair_count = 0;
        L.pairs.clear();
        L.pairs.shrink_to_fit();
    }
}

// Pyramid build over the fully-loaded in-memory sample buffer. Reads
// `samples` (interleaved, `channels` per frame) in place, accumulating the
// FINEST level's pairs (stride kStrides[0]) directly from the raw samples; each
// deeper level then folds from the one before it in memory, so the ladder is
// built once per level and never re-scans the samples. The on_progress callback
// pumps the compositor during load and is invoked at roughly
// kStreamFramesPerChunk-frame boundaries.
//
// `channels` is the source's interleaved channel count; `render_channels` is
// always 2 (stereo-only sources; the .peaks format field keeps its 1-or-2
// grammar for format identity).
void build_pyramid_streaming(const float* samples,
                             int64_t total_frames,
                             int channels,
                             int render_channels,
                             const GuiAudio::ProgressCallback& on_progress,
                             std::array<GuiAudio::PyramidLevel, kNumLevels>& out) {
    reset_levels(out);

    const int64_t pc1_hint = (total_frames + kStrides[0] - 1) / kStrides[0];
    out[0].stride = kStrides[0];
    out[0].pairs.assign(static_cast<size_t>(render_channels), {});
    for (int ch = 0; ch < render_channels; ch++) {
        out[0].pairs[ch].reserve(static_cast<size_t>(2 * pc1_hint));
    }

    std::vector<float> cur_min(static_cast<size_t>(render_channels));
    std::vector<float> cur_max(static_cast<size_t>(render_channels));
    int64_t in_window = 0;

    auto flush_window = [&]() {
        if (in_window > 0) {
            for (int ch = 0; ch < render_channels; ch++) {
                out[0].pairs[ch].push_back(quantize_unit(cur_min[ch]));
                out[0].pairs[ch].push_back(quantize_unit(cur_max[ch]));
            }
            in_window = 0;
        }
    };

    const int64_t prog_denom = total_frames > 0 ? total_frames : 1;
    int64_t next_progress = kStreamFramesPerChunk;
    for (int64_t f = 0; f < total_frames; f++) {
        const float* p = &samples[f * channels];
        if (in_window == 0) {
            for (int ch = 0; ch < render_channels; ch++) {
                cur_min[ch] = p[ch];
                cur_max[ch] = p[ch];
            }
        } else {
            for (int ch = 0; ch < render_channels; ch++) {
                const float v = p[ch];
                if (v < cur_min[ch]) cur_min[ch] = v;
                if (v > cur_max[ch]) cur_max[ch] = v;
            }
        }
        in_window++;
        if (in_window == kStrides[0]) flush_window();

        if (on_progress && f + 1 == next_progress) {
            const float pr = kLevel1Share *
                static_cast<float>(f + 1) / static_cast<float>(prog_denom);
            on_progress(pr);
            next_progress += kStreamFramesPerChunk;
        }
    }
    flush_window();  // tail (may cover < kStrides[0] frames)

    out[0].pair_count = render_channels > 0
        ? static_cast<int64_t>(out[0].pairs[0].size() / 2)
        : 0;
    for (int ch = 0; ch < render_channels; ch++) {
        out[0].pairs[ch].shrink_to_fit();
    }

    // Every deeper level folds by min-of-mins / max-of-maxes over
    // kReductionFactor adjacent pairs of the PREVIOUS level (a level's stride is
    // therefore its predecessor's times kReductionFactor, which is what makes
    // the ladder powers-of-four). Already-quantized int16 in, no requantization,
    // so a folded extreme is bit-identical to the raw extreme it came from.
    for (int L = 1; L < kNumLevels; L++) {
        const int64_t prev_pc = out[L - 1].pair_count;
        const int64_t cur_pc  = (prev_pc + kReductionFactor - 1) / kReductionFactor;
        out[L].stride     = kStrides[L];
        out[L].pair_count = cur_pc;
        out[L].pairs.assign(static_cast<size_t>(render_channels),
                            std::vector<int16_t>(static_cast<size_t>(2 * cur_pc)));

        for (int ch = 0; ch < render_channels; ch++) {
            const auto& src = out[L - 1].pairs[ch];
            auto&       dst = out[L].pairs[ch];
            for (int64_t q = 0; q < cur_pc; q++) {
                const int64_t i0 = q * kReductionFactor;
                const int64_t i1 = std::min<int64_t>(i0 + kReductionFactor, prev_pc);
                int16_t lo = src[static_cast<size_t>(2 * i0)];
                int16_t hi = src[static_cast<size_t>(2 * i0 + 1)];
                for (int64_t i = i0 + 1; i < i1; i++) {
                    const int16_t a = src[static_cast<size_t>(2 * i)];
                    const int16_t b = src[static_cast<size_t>(2 * i + 1)];
                    if (a < lo) lo = a;
                    if (b > hi) hi = b;
                }
                dst[static_cast<size_t>(2 * q)]     = lo;
                dst[static_cast<size_t>(2 * q + 1)] = hi;
            }
        }
    }

    if (on_progress) on_progress(1.0f);
}

// THE GAIN CURVE'S SECTION of the file (the format head owns the layout): the
// arrays are written as their exact bytes, so their element types must be the
// widths the head states, with no padding inside a lit entry.
static_assert(sizeof(double) == 8 && sizeof(float) == 4,
              "the curve's section stores doubles and floats as their bytes");
static_assert(sizeof(WaveformLitEntry) == 4 * sizeof(int16_t) &&
                  std::is_trivially_copyable_v<WaveformLitEntry>,
              "a lit summary entry is four int16 words, stored as its bytes");

// The lit summary's level_begin for `columns` working columns — THE LEVELS,
// FACTOR 4, of waveform_gain.h's THE LIT SUMMARY: level 0 one entry per
// column, each next level ceil(size / kWaveformLitSummaryFactor), up to the
// level of one entry. The reader's expected shape, required equal to the
// stored one before any entry is allocated.
std::vector<int64_t> lit_summary_level_begin(int64_t columns) {
    std::vector<int64_t> begin{0};
    for (int64_t size = columns;;) {
        begin.push_back(begin.back() + size);
        if (size <= 1) break;
        size = (size + kWaveformLitSummaryFactor - 1) / kWaveformLitSummaryFactor;
    }
    return begin;
}

template <typename T>
bool write_array(FILE* f, const std::vector<T>& v) {
    const int64_t count = static_cast<int64_t>(v.size());
    if (std::fwrite(&count, sizeof(count), 1, f) != 1) return false;
    return v.empty() || std::fwrite(v.data(), sizeof(T), v.size(), f) == v.size();
}

// Writes the curve's section (the format head) after the pyramid's levels.
bool write_cache_curve(FILE* f, const WaveformGainCurve& c) {
    if (std::fwrite(&c.column_frames, sizeof(c.column_frames), 1, f) != 1) return false;
    if (std::fwrite(&c.hop_frames, sizeof(c.hop_frames), 1, f) != 1) return false;
    const int64_t hops = static_cast<int64_t>(c.gain.size());
    assert(c.inner_scale.size() == c.gain.size());
    if (std::fwrite(&hops, sizeof(hops), 1, f) != 1) return false;
    if (hops > 0 &&
        (std::fwrite(c.gain.data(), sizeof(double), c.gain.size(), f) != c.gain.size() ||
         std::fwrite(c.inner_scale.data(), sizeof(double), c.inner_scale.size(), f) !=
             c.inner_scale.size()))
        return false;
    if (!write_array(f, c.expander_multiplier)) return false;
    if (!write_array(f, c.lit_summary.level_begin)) return false;
    for (const std::vector<WaveformLitEntry>& e : c.lit_summary.entries) {
        if (!e.empty() && std::fwrite(e.data(), sizeof(WaveformLitEntry), e.size(), f) != e.size())
            return false;
    }
    return true;
}

enum class CurveRead { Ok, Stale, Corrupt };

// `count` elements into `v`, the count already checked by the caller.
template <typename T>
bool read_exact(FILE* f, std::vector<T>& v, int64_t count) {
    v.assign(static_cast<size_t>(count), T{});
    return count == 0 ||
           std::fread(v.data(), sizeof(T), v.size(), f) == v.size();
}

// Reads the curve's section (the format head) into `c`: Stale where the
// stored column is not this load's, Corrupt where a count disagrees with the
// one the source and the column imply or the file ends short. Every count is
// compared before its array is allocated.
CurveRead read_cache_curve(FILE* f, int64_t total_frames, int64_t column,
                           WaveformGainCurve& c) {
    assert(total_frames > 0 && column > 0);
    int64_t col = 0;
    if (std::fread(&col, sizeof(col), 1, f) != 1) return CurveRead::Corrupt;
    if (col != column) return CurveRead::Stale;
    const int64_t columns = (total_frames + column - 1) / column;

    int64_t hop_frames = 0, hops = 0;
    if (std::fread(&hop_frames, sizeof(hop_frames), 1, f) != 1 ||
        hop_frames <= 0 || hop_frames % column != 0)
        return CurveRead::Corrupt;
    const int64_t step = hop_frames / column;
    if (std::fread(&hops, sizeof(hops), 1, f) != 1 ||
        hops != columns / step + (columns % step != 0 ? 1 : 0))
        return CurveRead::Corrupt;
    c.column_frames = col;
    c.hop_frames    = hop_frames;
    if (!read_exact(f, c.gain, hops) || !read_exact(f, c.inner_scale, hops))
        return CurveRead::Corrupt;

    int64_t n = 0;
    if (std::fread(&n, sizeof(n), 1, f) != 1 || n != columns ||
        !read_exact(f, c.expander_multiplier, n))
        return CurveRead::Corrupt;

    const std::vector<int64_t> want = lit_summary_level_begin(columns);
    int64_t nb = 0;
    if (std::fread(&nb, sizeof(nb), 1, f) != 1 ||
        nb != static_cast<int64_t>(want.size()) ||
        !read_exact(f, c.lit_summary.level_begin, nb) ||
        c.lit_summary.level_begin != want)
        return CurveRead::Corrupt;
    for (std::vector<WaveformLitEntry>& e : c.lit_summary.entries) {
        if (!read_exact(f, e, want.back())) return CurveRead::Corrupt;
    }
    return CurveRead::Ok;
}

// Try to populate `levels` and `curve` from the disk cache. Returns true on a
// clean hit. On version/header mismatch or a curve at another working column
// ("stale") logs and returns false. On corruption (short read, internal
// mismatch) clears `levels` so the caller's rebuild path starts fresh, logs,
// returns false. On a false return the caller rebuilds both, so whatever a
// failed read left in `curve` is overwritten.
bool try_load_cache(const std::string& source_path,
                    int64_t total_frames,
                    int     render_channels,
                    int     sample_rate,
                    int64_t working_column,
                    std::array<GuiAudio::PyramidLevel, kNumLevels>& levels,
                    WaveformGainCurve& curve) {

    const std::string cpath = cache_path_for(source_path);
    FILE* f = std::fopen(cpath.c_str(), "rb");
    if (!f) return false;

    int64_t src_size = 0, src_mtime = 0;
    if (!stat_size_mtime(source_path, src_size, src_mtime)) {
        std::fclose(f);
        return false;
    }

    auto stale = [&]() {
        std::fprintf(stderr,
            "warptempo_gui: Peaks cache stale or invalid for %s; rebuilding\n",
            source_path.c_str());
        std::fclose(f);
    };
    auto corrupt = [&]() {
        std::fprintf(stderr,
            "warptempo_gui: Peaks cache corrupt for %s; rebuilding\n",
            source_path.c_str());
        reset_levels(levels);
        std::fclose(f);
    };

    char magic[8];
    if (std::fread(magic, 1, 8, f) != 8 ||
        std::memcmp(magic, kCacheMagic, 8) != 0) {
        stale(); return false;
    }
    uint16_t version = 0, flags = 0;
    if (std::fread(&version, sizeof(version), 1, f) != 1 ||
        version != kCacheVersion) {
        stale(); return false;
    }
    if (std::fread(&flags, sizeof(flags), 1, f) != 1) { stale(); return false; }
    int64_t hdr_size = 0, hdr_mtime = 0;
    if (std::fread(&hdr_size, sizeof(hdr_size), 1, f) != 1 ||
        hdr_size != src_size) {
        stale(); return false;
    }
    if (std::fread(&hdr_mtime, sizeof(hdr_mtime), 1, f) != 1 ||
        hdr_mtime != src_mtime) {
        stale(); return false;
    }
    int32_t hdr_sr = 0;
    if (std::fread(&hdr_sr, sizeof(hdr_sr), 1, f) != 1 ||
        hdr_sr != sample_rate) {
        stale(); return false;
    }

    // Owner discriminator: an over-long length or a byte mismatch is a cache
    // miss (rebuild), never a hard error and never accepting the wrong cache.
    uint32_t hdr_owner_len = 0;
    if (std::fread(&hdr_owner_len, sizeof(hdr_owner_len), 1, f) != 1 ||
        hdr_owner_len > kMaxOwnerBytes) {
        stale(); return false;
    }
    std::string hdr_owner(hdr_owner_len, '\0');
    if (hdr_owner_len > 0 &&
        std::fread(hdr_owner.data(), 1, hdr_owner_len, f) != hdr_owner_len) {
        stale(); return false;
    }
    if (hdr_owner != owner_name_for(source_path)) { stale(); return false; }

    int64_t hdr_total_frames = 0;
    uint8_t hdr_rc = 0, hdr_nl = 0;
    char    reserved[6];
    if (std::fread(&hdr_total_frames, sizeof(hdr_total_frames), 1, f) != 1 ||
        hdr_total_frames != total_frames) {
        stale(); return false;
    }
    if (std::fread(&hdr_rc, sizeof(hdr_rc), 1, f) != 1 ||
        hdr_rc != static_cast<uint8_t>(render_channels)) {
        stale(); return false;
    }
    if (std::fread(&hdr_nl, sizeof(hdr_nl), 1, f) != 1) { stale(); return false; }
    if (std::fread(reserved, 1, 6, f) != 6) { stale(); return false; }
    if (hdr_nl != static_cast<uint8_t>(kNumLevels)) { corrupt(); return false; }

    int64_t expected_pc[kNumLevels];
    expected_pc[0] = (total_frames + kStrides[0] - 1) / kStrides[0];
    for (int L = 1; L < kNumLevels; L++) {
        expected_pc[L] = (expected_pc[L - 1] + kReductionFactor - 1) / kReductionFactor;
    }

    for (int L = 0; L < kNumLevels; L++) {
        int32_t hdr_stride = 0;
        int64_t hdr_pc     = 0;
        if (std::fread(&hdr_stride, sizeof(hdr_stride), 1, f) != 1 ||
            hdr_stride != kStrides[L]) {
            corrupt(); return false;
        }
        if (std::fread(&hdr_pc, sizeof(hdr_pc), 1, f) != 1 ||
            hdr_pc != expected_pc[L]) {
            corrupt(); return false;
        }

        levels[L].stride     = kStrides[L];
        levels[L].pair_count = hdr_pc;
        levels[L].pairs.assign(static_cast<size_t>(render_channels),
                               std::vector<int16_t>(static_cast<size_t>(2 * hdr_pc)));
        for (int ch = 0; ch < render_channels; ch++) {
            const size_t bytes = sizeof(int16_t) * 2 * static_cast<size_t>(hdr_pc);
            if (hdr_pc > 0 &&
                std::fread(levels[L].pairs[ch].data(), 1, bytes, f) != bytes) {
                corrupt(); return false;
            }
        }
    }

    switch (read_cache_curve(f, total_frames, working_column, curve)) {
        case CurveRead::Ok:      break;
        case CurveRead::Stale:   reset_levels(levels); stale(); return false;
        case CurveRead::Corrupt: corrupt(); return false;
    }

    std::fclose(f);
    std::fprintf(stderr, "warptempo_gui: Peaks cache hit for %s\n",
                 source_path.c_str());
    return true;
}

// Write `levels` and `curve` to <basename>.peaks (the audio file's extension
// is swapped, see `cache_path_for`) using the .tmp + fsync + rename atomic
// pattern. Logs a single stderr line on any failure and returns false.
// Cache write failure is never fatal.
bool write_cache_to_disk(const std::string& source_path,
                         int64_t total_frames,
                         int     render_channels,
                         int     sample_rate,
                         const std::array<GuiAudio::PyramidLevel, kNumLevels>& levels,
                         const WaveformGainCurve& curve) {

    const std::string cpath = cache_path_for(source_path);
    const std::string tpath = cpath + ".tmp";

    int64_t src_size = 0, src_mtime = 0;
    if (!stat_size_mtime(source_path, src_size, src_mtime)) {
        std::fprintf(stderr,
            "warptempo_gui: Peaks cache write failed for %s: %s\n",
            source_path.c_str(), std::strerror(errno));
        return false;
    }

    FILE* f = std::fopen(tpath.c_str(), "wb");
    if (!f) {
        std::fprintf(stderr,
            "warptempo_gui: Peaks cache write failed for %s: %s\n",
            source_path.c_str(), std::strerror(errno));
        return false;
    }

    auto fail = [&]() -> bool {
        const int err = errno;
        std::fprintf(stderr,
            "warptempo_gui: Peaks cache write failed for %s: %s\n",
            source_path.c_str(), std::strerror(err));
        std::fclose(f);
        ::unlink(tpath.c_str());
        return false;
    };

    if (std::fwrite(kCacheMagic, 1, 8, f) != 8) return fail();
    const uint16_t version = kCacheVersion;
    const uint16_t flags   = 0;
    if (std::fwrite(&version, sizeof(version), 1, f) != 1) return fail();
    if (std::fwrite(&flags,   sizeof(flags),   1, f) != 1) return fail();
    if (std::fwrite(&src_size,  sizeof(src_size),  1, f) != 1) return fail();
    if (std::fwrite(&src_mtime, sizeof(src_mtime), 1, f) != 1) return fail();
    const int32_t sr32 = static_cast<int32_t>(sample_rate);
    if (std::fwrite(&sr32, sizeof(sr32), 1, f) != 1) return fail();

    // Owner discriminator: length-prefixed source basename WITH extension.
    const std::string owner = owner_name_for(source_path);
    const uint32_t owner_len = static_cast<uint32_t>(owner.size());
    if (std::fwrite(&owner_len, sizeof(owner_len), 1, f) != 1) return fail();
    if (owner_len > 0 &&
        std::fwrite(owner.data(), 1, owner_len, f) != owner_len) return fail();

    const int64_t tf = total_frames;
    if (std::fwrite(&tf, sizeof(tf), 1, f) != 1) return fail();
    const uint8_t rc = static_cast<uint8_t>(render_channels);
    if (std::fwrite(&rc, sizeof(rc), 1, f) != 1) return fail();
    const uint8_t nl = static_cast<uint8_t>(kNumLevels);
    if (std::fwrite(&nl, sizeof(nl), 1, f) != 1) return fail();
    const char zeros[6] = {0,0,0,0,0,0};
    if (std::fwrite(zeros, 1, 6, f) != 6) return fail();

    for (int L = 0; L < kNumLevels; L++) {
        const int32_t stride = levels[L].stride;
        const int64_t pc     = levels[L].pair_count;
        if (std::fwrite(&stride, sizeof(stride), 1, f) != 1) return fail();
        if (std::fwrite(&pc,     sizeof(pc),     1, f) != 1) return fail();
        for (int ch = 0; ch < render_channels; ch++) {
            const size_t bytes = sizeof(int16_t) * 2 * static_cast<size_t>(pc);
            if (pc > 0 &&
                std::fwrite(levels[L].pairs[ch].data(), 1, bytes, f) != bytes) {
                return fail();
            }
        }
    }
    if (!write_cache_curve(f, curve)) return fail();

    if (std::fflush(f) != 0)         return fail();
    if (::fsync(::fileno(f)) != 0)   return fail();
    if (std::fclose(f) != 0) {
        const int err = errno;
        std::fprintf(stderr,
            "warptempo_gui: Peaks cache write failed for %s: %s\n",
            source_path.c_str(), std::strerror(err));
        ::unlink(tpath.c_str());
        return false;
    }
    if (::rename(tpath.c_str(), cpath.c_str()) != 0) {
        const int err = errno;
        std::fprintf(stderr,
            "warptempo_gui: Peaks cache write failed for %s: %s\n",
            source_path.c_str(), std::strerror(err));
        ::unlink(tpath.c_str());
        return false;
    }
    std::fprintf(stderr, "warptempo_gui: Peaks cache written for %s\n",
                 source_path.c_str());
    return true;
}

} // namespace

bool GuiAudio::load(const std::string& path, int64_t working_column,
                    const ProgressCallback& on_progress) {
    auto info = audio_probe(path);
    if (!info) {
        std::fprintf(stderr,
                     "warptempo_gui: Could not open '%s': %s\n",
                     path.c_str(), info.error().c_str());
        return false;
    }

    const int next_channels        = info->channels;
    const int next_sample_rate     = info->sample_rate;
    // Sources are stereo-only: GuiFileLoader::load_file (the sole caller of
    // this function) refuses channels != 2 before load runs, so next_channels
    // is always 2 and render_channels is 2. The .peaks format's
    // render_channels byte stays for format identity.
    const int next_render_channels = 2;
    RenderFileIdentity next_load_identity;
    if (!stat_file_identity(path, next_load_identity)) {
        std::fprintf(stderr,
                     "warptempo_gui: Could not stat '%s'\n",
                     path.c_str());
        return false;
    }

    auto full = wav_read_full(path);
    if (!full) {
        std::fprintf(stderr,
                     "warptempo_gui: Could not read '%s': %s\n",
                     path.c_str(), full.error().c_str());
        return false;
    }
    std::vector<float> next_samples = std::move(*full);
    const int64_t next_total_frames =
        static_cast<int64_t>(next_samples.size() /
                             static_cast<size_t>(next_channels));

    std::array<PyramidLevel, kCacheLevels> next_levels;
    reset_levels(next_levels);
    // THE PICTURE'S GAIN CURVE, a pure function of the decoded samples and
    // the working column like the pyramid of the samples, and a member of the
    // same cache (the rule at GuiAudio::gain_curve, audio.h; the identity at
    // the format head above).
    WaveformGainCurve next_curve;

    auto publish = [&]() {
        samples_         = make_immutable_samples(std::move(next_samples));
        total_frames_    = next_total_frames;
        sample_rate_     = next_sample_rate;
        working_column_  = working_column;
        channels_        = next_channels;
        render_channels_ = next_render_channels;
        load_identity_size_ = next_load_identity.size;
        load_identity_mtime_ = next_load_identity.mtime;
        levels_          = std::move(next_levels);
        gain_curve_      = std::move(next_curve);
    };

    // Try the on-disk peaks cache first. Cache hit skips the build and the
    // derivation entirely and short-circuits progress reporting to 1.0;
    // source samples have already been loaded above.
    if (try_load_cache(path, next_total_frames, next_render_channels,
                       next_sample_rate, working_column, next_levels,
                       next_curve)) {
        publish();
        if (on_progress) on_progress(1.0f);
        return true;
    }

    if (on_progress) on_progress(0.0f);

    // Cache miss: build the pyramid over the fresh in-memory sample buffer,
    // then derive the curve ON THE LOAD PATH, under the same load (a fraction
    // of the pyramid's build: the first open of a source alone pays it).
    // Sources are stereo here by the loader's refusal, which is the layout
    // the derivation reads. Its stderr line names its cost.
    build_pyramid_streaming(next_samples.data(), next_total_frames, next_channels,
                            next_render_channels, on_progress, next_levels);
    const auto g0 = std::chrono::steady_clock::now();
    next_curve = derive_waveform_gain(next_samples.data(), next_total_frames,
                                      next_sample_rate, working_column);
    const double ms = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - g0).count();
    std::fprintf(stderr, "warptempo_gui: gain_derive=%.1f ms\n", ms);

    // Persist both for next time. Failure is non-fatal — `levels_` and the
    // curve are populated either way so the current load() still succeeds.
    write_cache_to_disk(path, next_total_frames, next_render_channels,
                        next_sample_rate, next_levels, next_curve);
    publish();
    return true;
}

std::shared_ptr<const std::vector<float>> GuiAudio::samples_shared() const {
    return samples_;
}

int GuiAudio::num_levels() const {
    if (total_frames_ <= 0) return 0;
    return 1 + kNumLevels;  // level 0 (raw) + the cached ladder
}

int GuiAudio::level_for_span(double span_samples) const {
    const int nl = num_levels();
    if (nl <= 1) return 0;
    // Coarsest cached level whose stride still fits inside the span; below the
    // finest stride there is no useful cached level and the raw samples win.
    // Walking from the top means the first fit is the coarsest, which is what
    // holds a level-L column to at most 4 + 6(L-1) pairs and 30 raw samples
    // (or at most 16 raw samples below the finest stride — see the bound
    // derivation at the declaration). The level changes the read's cost only:
    // get_peak_range's answer is the same at every level.
    int level = 0;
    for (int L = kNumLevels - 1; L >= 0; --L) {
        if (span_samples >= static_cast<double>(kStrides[L])) {
            level = L + 1;
            break;
        }
    }
    if (level > nl - 1) level = nl - 1;
    return level;
}

// THE EXACT FOLD, get_peak_range's one worker (the rule and the bound are at
// the declarations, audio.h): folds [a, b) on `channel` into the running
// extrema — the WHOLE bins of cache level `ci` inside the range into
// (qlo, qhi), still quantized, then the two partial edges at cache level
// ci - 1, recursively, down to raw samples into (flo, fhi) once ci < 0. A
// range holding no whole bin descends whole. A bin's real extent is
// [i*stride, min((i+1)*stride, total)), so when b is the source's end the
// last, short bin lies inside the range and counts as whole. Every boundary
// of a rung is a boundary of each finer rung (powers of four), so each edge
// piece is aligned at one end and the far edge it hands down is empty.
// Recursion depth is at most kNumLevels + 1; nothing allocates.
static void fold_exact_range(
    const std::array<GuiAudio::PyramidLevel, GuiAudio::kCacheLevels>& levels,
    const std::vector<float>& samples, int channels, int channel,
    int64_t total, int ci, int64_t a, int64_t b,
    int16_t& qlo, int16_t& qhi, float& flo, float& fhi) {
    if (a >= b) return;
    if (ci < 0) {
        for (int64_t s = a; s < b; s++) {
            const float v = samples[static_cast<size_t>(s * channels + channel)];
            if (v < flo) flo = v;
            if (v > fhi) fhi = v;
        }
        return;
    }
    const auto&   data   = levels[static_cast<size_t>(ci)];
    const int64_t stride = data.stride;
    const int64_t i0     = (a + stride - 1) / stride;
    const int64_t i1     = (b == total) ? (b + stride - 1) / stride
                                        : b / stride;
    if (i0 >= i1) {
        fold_exact_range(levels, samples, channels, channel, total, ci - 1,
                         a, b, qlo, qhi, flo, fhi);
        return;
    }
    const auto& pairs = data.pairs[static_cast<size_t>(channel)];
    for (int64_t i = i0; i < i1; i++) {
        const int16_t lo = pairs[static_cast<size_t>(2 * i)];
        const int16_t hi = pairs[static_cast<size_t>(2 * i + 1)];
        if (lo < qlo) qlo = lo;
        if (hi > qhi) qhi = hi;
    }
    fold_exact_range(levels, samples, channels, channel, total, ci - 1,
                     a, i0 * stride, qlo, qhi, flo, fhi);
    fold_exact_range(levels, samples, channels, channel, total, ci - 1,
                     std::min(i1 * stride, total), b, qlo, qhi, flo, fhi);
}

std::pair<float,float> GuiAudio::get_peak_range(int channel,
                                                int level,
                                                int64_t start_sample,
                                                int64_t end_sample) const {
    const std::pair<float,float> empty{0.0f, 0.0f};

    if (channel < 0 || channel >= render_channels_) return empty;
    if (start_sample < 0) start_sample = 0;
    if (end_sample > total_frames_) end_sample = total_frames_;
    if (end_sample <= start_sample) return empty;
    if (!samples_) return empty;

    // THE READ IS EXACT AT EVERY LEVEL (architect 2026-10-30; the rule at the
    // declaration): level 0 is a raw scan; a cached level reduces its whole
    // bins inside the range and resolves the partial edges at the finer rungs
    // (fold_exact_range), so the level chooses the cost and never the answer.
    // level >= 1 picks cache level (level - 1); anything beyond the top cached
    // level clamps to it. The cached words fold quantized and dequantize once;
    // the raw pieces fold as floats; the column's extrema are the min / max
    // over both.
    int cache_idx = level - 1;
    if (cache_idx >= kNumLevels) cache_idx = kNumLevels - 1;
    if (cache_idx >= 0 && levels_[static_cast<size_t>(cache_idx)].pair_count <= 0)
        return empty;

    int16_t qlo = std::numeric_limits<int16_t>::max();
    int16_t qhi = std::numeric_limits<int16_t>::min();
    float   flo =  std::numeric_limits<float>::infinity();
    float   fhi = -std::numeric_limits<float>::infinity();
    fold_exact_range(levels_, *samples_, channels_, channel, total_frames_,
                     cache_idx, start_sample, end_sample, qlo, qhi, flo, fhi);

    if (qlo <= qhi) {
        const float dlo = dequantize_i16(qlo);
        const float dhi = dequantize_i16(qhi);
        if (dlo < flo) flo = dlo;
        if (dhi > fhi) fhi = dhi;
    }
    if (flo > fhi) return empty;
    return {flo, fhi};
}
