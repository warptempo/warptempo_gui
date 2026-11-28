#pragma once

// THE DISPLAY TRANSFORM (architect 2026-10-08): EVERY AUTHORED COLOR IS
// AN sRGB BYTE TRIPLE — a palette member, the compiled row's word
// (kArcDarkTones, gui_theme.h), a named literal, an
// icon's own inks — "if I open that image in the web browser, it would have
// the identical color on the GUI". A screenshot he lifts a hex from is
// unprofiled, which a browser and GIMP take as sRGB.
// THE TABLET'S WINDOW IS A DISPLAY-P3 LAYER (GuiPlatform::adopt_window,
// platform_android.cpp), so a byte handed to it untouched reads as a P3
// coordinate — more saturated than the browser shows the same hex ("ours
// looks slightly more neon"). THE TABLET THEREFORE CONVERTS sRGB -> DISPLAY-P3
// AT THE PAINTER'S ENTRY, and the panel receives P3 bytes that present the
// sRGB color as the browser presents it — at the neutral calibration; a
// calibration (THE CALIBRATION, below) moves the presented color on purpose.
//
// WHERE IT RUNS, the one list (re-grep `display_transform::` and
// `display_color(` to re-derive it): set_palette_source,
// set_palette_source_alpha and set_waveform_source (render.cpp — every
// palette paint, the text's ink included); the coverage stamper's source
// word (cool_edit_paint.cpp's cue_fill_pixel, CoverageStampPass); the GPU
// draw list's rect and tint records (canvas_sink.cpp's GuiCanvasSink::rects
// and blended_rect); the waveform plate's two inks (render.cpp's
// waveform_plate_inks, converted on the GUI thread, carried in the plate
// cache's fingerprint and handed as they come to the draw list's plate
// records, GuiCanvasSink::plate — the waveform worker computes the bars'
// bounds alone and never sees a color); the icon rasters (icons.cpp,
// through svg_icon::convert_to_display); the score viewer's field word and
// gray table (score_viewer.cpp's score_viewer_publish_gpu_page: the
// window's word for the pane and for each neutral byte, which the page's
// shader writes in the byte's stead; GuiCanvasPage, canvas_sink.h). THE CONVERSION IS AT THE SOURCE, never a frame-level pass: the window buffer is copied byte for
// byte, every flat color is exact, and an antialiased edge or a ramp's
// in-between level is the renderer's blend of converted colors (render.h's
// standing clause: such edges are the renderer's and are not colors).
//
// THE MATH, both spaces D65 and sharing the sRGB transfer, so no chromatic
// adaptation (no Bradford) enters; steps 2, 4 and 5 are THE CALIBRATION's
// (below), each the identity at the neutral calibration:
//   1. DECODE each 8-bit channel v/255 through IEC 61966-2-1's piecewise
//      curve: v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055)^2.4 — one
//      256-entry table (decode_table).
//   2. SATURATION, in linear sRGB about the color's luminance:
//      S = s * I + (1 - s) * [Y; Y; Y], Y the luminance row of kSrgbToXyz
//      (its middle row), s = 2^(saturation / 300) — 0.794 at -100, 1.260
//      at +100.
//   3. sRGB -> DISPLAY-P3, ONE 3x3 on the linear triple,
//      M = P3_from_XYZ * XYZ_from_sRGB, each
//      RGB->XYZ matrix derived below from its primaries and the D65 white
//      (0.3127, 0.3290) by the textbook construction (the primaries' XYZ as
//      columns, each column scaled so the white is their sum):
//        sRGB        R 0.64/0.33   G 0.30/0.60   B 0.15/0.06
//        Display-P3  R 0.680/0.320 G 0.265/0.690 B 0.150/0.060
//      giving (to ten places; the compiler derives the full doubles)
//        kSrgbToP3 = | 0.8224619687  0.1775380313  0.0000000000 |
//                    | 0.0331941989  0.9668058011  0.0000000000 |
//                    | 0.0170826307  0.0723974407  0.9105199286 |
//      (each row sums to 1: a neutral maps to the same neutral, so AT THE
//      NEUTRAL CALIBRATION a gray is byte-identical through the transform;
//      a calibrated white point or tone curve moves grays, its purpose).
//   4. THE WHITE POINT, three gains on the P3 linear channels,
//      diag(gR, gG, gB): gR = 2^(warmth / 500), gB = 2^(-warmth / 500)
//      (positive warmth toward amber), gG = 2^(-tint / 500) (positive tint
//      toward magenta), THEN ALL THREE DIVIDED BY THEIR LARGEST, so no gain
//      exceeds 1 and white never clips — a shifted white is a little darker,
//      the truthful cost of moving it on a panel already at its own white.
//   5. THE TONE CURVE, each channel's linear value, clamped to [0, 1],
//      raised to g = 2^(gamma / 300) (positive gamma: deeper darks), per
//      channel, as a panel's own curve acts.
//   6. ENCODE back through the same curve and round to the nearest byte:
//      the byte is the count of the 255 decision levels decode((k + 0.5) /
//      255) at or below the linear value (encode_byte) — exactly
//      nearbyint(255 * encode(L)) but for an exact half, which measures zero;
//      below 0 is 0 and above 1 is 255 (sRGB lies inside P3, so the
//      neutral transform leaves only float dust outside [0, 1]; a boosted
//      saturation can leave the gamut, and this clamp is its answer).
// STEPS 2 TO 4 ARE ONE 3x3, G * kSrgbToP3 * S (calibrated_matrix), which
// transform_word takes as it takes kSrgbToP3. STEP 5 COSTS NO pow A PIXEL:
// its direct form clamps the linear value l to [0, 1] and counts the
// decision levels at or below l^g (encode_byte of the clamped l raised to
// g; the clamp comes first, a fractional power of a negative l being no
// number); for l in [0, 1] that is the count of level^(1/g) at or below l
// (x -> x^g is increasing on [0, 1]), and the lookup on the unclamped l
// answers the clamp's count at both ends by itself (every level lies in
// (0, 1), so a negative l counts none and an l over 1 counts all), so the calibration's own levels (calibrated_levels, rebuilt
// at set_calibration) fold the curve into the same lookup — the same count
// up to the rounding of a pow at a decision level itself, a tie of measure
// zero.
// Worked (the neutral calibration): sRGB 3FF3A2 -> P3 7CF0A9, 3AD884 ->
// 6ED58C, D4D0C8 -> D3D0C9.
//
// THE CALIBRATION (architect 2026-11-28: the tablet reads "more cool, washed
// out, and desaturated" than his reference display, "I wouldn't want to hard
// code to just this particular laptop"; "combine them all into one key"):
// FOUR SIGNED WHOLE NUMBERS — warmth, tint, gamma, saturation, each in
// [-100, 100] — THE `calibration` DEVICE KEY (device_config.h), 0,0,0,0 the
// NEUTRAL CALIBRATION, today's picture. IT IS PART OF THIS TRANSFORM: it runs
// wherever and only where the transform runs (active()), so while true
// colors is off nothing is converted and nothing calibrated ("5. Yes"), and a
// capture still round-trips the authored bytes. AT THE NEUTRAL CALIBRATION
// THE OUTPUT IS THE STANDING TRANSFORM'S, BYTE FOR BYTE, FOR EVERY ONE OF THE
// 2^24 WORDS, BY CONSTRUCTION: p3_word_from_srgb then takes the constexpr
// kSrgbToP3 and the standing decision_levels() table through the very
// arithmetic of transform_word, and no calibrated matrix or level enters.
// THE NUMBERS' SCALE (the divisors at kCalibrationRange): ours, not Arc's
// nor GTK's — neither has a calibration to take one from — chosen so each
// end sits just past the widest difference two real panels show, and no
// further, and one step stays finer than a byte of the greys (the reasons at
// kCalibrationRange).
//
// THE SWITCH (active) IS TWO BITS, both true for the transform to run:
//   * THE WINDOW'S SPACE (set_window_display_p3) — GuiPlatform::
//     window_is_display_p3, read once by gui_main right after the window
//     exists and before any painter or worker thread runs; nothing changes it
//     after.
//   * TRUE COLORS (set_true_colors; architect 2026-10-08, the device key
//     2026-10-21) — THE `true_colors` DEVICE KEY (`on` | `off`, required, read
//     at launch and set live by the settings editor's commit; device_config.h),
//     ON in the tablet's config ("the default is on, not something off by
//     default"). With
//     the conversion on, a screenshot holds the converted P3 bytes, so a hex
//     read off it in GIMP is not the authored one ("I won't be able to
//     round-trip"); app screenshots are "only for occasional documentation
//     or sharing, not design", so he sets it off for the capture alone. While
//     it is FALSE nothing converts: the raw sRGB bytes go to the P3 layer, a
//     capture round-trips byte for byte, and the glass reads oversaturated
//     meanwhile. PROCESS-LIFETIME
//     STATE (seeded from the key at launch), FILE-SCOPE HERE AND NOT ON
//     AppState, which gui_main rebuilds at
//     every project reopen while the window and its caches stand (the
//     installed palette's reason, render.cpp's g_palette). Its one
//     writer is install_true_colors (render.h), which owes the rebuild of
//     every cached converted pixel.
// THE CALIBRATION IS STATE BESIDE THE TWO BITS, not a third bit (it shapes
// the transform, it never switches it): PROCESS-LIFETIME AND FILE-SCOPE for
// the true colors bit's reasons, seeded from the `calibration` key at launch
// and changed live (set_calibration, with the calibrated matrix and levels
// it rebuilds); its one writer is install_calibration (render.h), which owes
// the same rebuild of every cached converted pixel.
// ALL OF IT IS PLAIN STATE, WRITTEN ON THE GUI THREAD ALONE AND READ THERE:
// every reader above runs on the GUI thread (no worker converts: the
// waveform worker computes bounds and the score decoder hands authored gray
// bytes), so a change between two frames needs no synchronization.
//
// GUI-ONLY: warptempo_cli paints nothing and never includes this header.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace display_transform {

struct Mat3 {
    double m[3][3];
};

constexpr Mat3 mul(const Mat3& a, const Mat3& b) {
    Mat3 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            double s = 0.0;
            for (int k = 0; k < 3; ++k) s += a.m[i][k] * b.m[k][j];
            r.m[i][j] = s;
        }
    return r;
}

// The inverse by the adjugate over the determinant.
constexpr Mat3 inverse(const Mat3& a) {
    const auto& m = a.m;
    const double c00 = m[1][1] * m[2][2] - m[1][2] * m[2][1];
    const double c01 = m[1][2] * m[2][0] - m[1][0] * m[2][2];
    const double c02 = m[1][0] * m[2][1] - m[1][1] * m[2][0];
    const double det = m[0][0] * c00 + m[0][1] * c01 + m[0][2] * c02;
    Mat3 r{};
    r.m[0][0] = c00 / det;
    r.m[1][0] = c01 / det;
    r.m[2][0] = c02 / det;
    r.m[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) / det;
    r.m[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / det;
    r.m[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) / det;
    r.m[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / det;
    r.m[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) / det;
    r.m[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / det;
    return r;
}

// RGB -> XYZ from the three primaries' and the white's xy chromaticities.
constexpr Mat3 rgb_to_xyz(double rx, double ry, double gx, double gy,
                          double bx, double by, double wx, double wy) {
    const Mat3 p{{{rx / ry, gx / gy, bx / by},
                  {1.0, 1.0, 1.0},
                  {(1.0 - rx - ry) / ry, (1.0 - gx - gy) / gy,
                   (1.0 - bx - by) / by}}};
    const double w[3] = {wx / wy, 1.0, (1.0 - wx - wy) / wy};
    const Mat3 pi = inverse(p);
    double s[3]{};
    for (int i = 0; i < 3; ++i)
        s[i] = pi.m[i][0] * w[0] + pi.m[i][1] * w[1] + pi.m[i][2] * w[2];
    Mat3 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i][j] = p.m[i][j] * s[j];
    return r;
}

inline constexpr Mat3 kSrgbToXyz =
    rgb_to_xyz(0.64, 0.33, 0.30, 0.60, 0.15, 0.06, 0.3127, 0.3290);
inline constexpr Mat3 kP3ToXyz =
    rgb_to_xyz(0.680, 0.320, 0.265, 0.690, 0.150, 0.060, 0.3127, 0.3290);
inline constexpr Mat3 kSrgbToP3 = mul(inverse(kP3ToXyz), kSrgbToXyz);

// The sRGB curve's decode of v / 255, for every byte v.
inline const std::array<double, 256>& decode_table() {
    static const std::array<double, 256> t = [] {
        std::array<double, 256> d{};
        for (int v = 0; v < 256; ++v) {
            const double e = v / 255.0;
            d[static_cast<size_t>(v)] =
                e <= 0.04045 ? e / 12.92 : std::pow((e + 0.055) / 1.055, 2.4);
        }
        return d;
    }();
    return t;
}

// The 255 decision levels: level k is the linear value whose encode is
// (k + 0.5) / 255, the boundary between bytes k and k + 1.
inline const std::array<double, 255>& decision_levels() {
    static const std::array<double, 255> t = [] {
        std::array<double, 255> d{};
        for (int k = 0; k < 255; ++k) {
            const double e = (k + 0.5) / 255.0;
            d[static_cast<size_t>(k)] =
                e <= 0.04045 ? e / 12.92 : std::pow((e + 0.055) / 1.055, 2.4);
        }
        return d;
    }();
    return t;
}

// THE DECISION LEVELS AS A TABLE (the standing decision_levels(), or a
// calibration's own, calibrated_levels below).
using DecisionLevels = std::array<double, 255>;

// The byte of a linear value: the count of `lv`'s levels at or below it.
inline uint32_t encode_byte(const DecisionLevels& lv, double linear) {
    return static_cast<uint32_t>(
        std::upper_bound(lv.begin(), lv.end(), linear) - lv.begin());
}
inline uint32_t encode_byte(double linear) {
    return encode_byte(decision_levels(), linear);
}

// One 0xRRGGBB word through the matrix: decode, multiply, encode against
// `lv` (the head's steps; the standing levels where none is named).
inline uint32_t transform_word(const Mat3& m, const DecisionLevels& lv,
                               uint32_t rgb) {
    const auto& d = decode_table();
    const double in[3] = {d[(rgb >> 16) & 0xFF], d[(rgb >> 8) & 0xFF],
                          d[rgb & 0xFF]};
    uint32_t out = 0;
    for (int i = 0; i < 3; ++i) {
        const double l =
            m.m[i][0] * in[0] + m.m[i][1] * in[1] + m.m[i][2] * in[2];
        out |= encode_byte(lv, l) << (16 - 8 * i);
    }
    return out;
}
inline uint32_t transform_word(const Mat3& m, uint32_t rgb) {
    return transform_word(m, decision_levels(), rgb);
}

// THE CALIBRATION'S FOUR NUMBERS (the head's THE CALIBRATION; the
// `calibration` device key's value, device_config.h, which holds this
// struct): each a signed whole number in [-kCalibrationRange,
// kCalibrationRange], all zero the neutral calibration.
struct Calibration {
    int  warmth     = 0;
    int  tint       = 0;
    int  gamma      = 0;
    int  saturation = 0;
    bool operator==(const Calibration&) const = default;
    bool neutral() const { return *this == Calibration{}; }
};

// THE CALIBRATION'S SCALE (ours, not Arc's nor GTK's, which have no
// calibration to take one from; the divisors the planner's under the
// architect's ruling of 2026-11-28 that a wider scale is excessive: "I
// suspect I'm going to be struggling to tune at the center ... I don't know
// that a 26% shift and a halving or doubling of the saturation is
// realistic"): every number in [-100, 100], and each the exponent of a power
// of two over its divisor — saturation's s = 2^(n / 300), the white point's
// gains 2^(n / 500), the tone curve's g = 2^(n / 300). EACH END SITS JUST
// PAST THE WIDEST DIFFERENCE TWO REAL PANELS SHOW, AND NO FURTHER, so the
// travel is spent where a panel can stand: a gain's end is 2^(100 / 500),
// 1.149, and warmth at +100 puts R over B at 1.32 (2^(200 / 500)), a white
// of about 5550 K against D65's 6504 K, at -100 at 0.758, about 7900 K; the
// tone curve's exponent runs 0.794 .. 1.260 (2^(-1/3) .. 2^(1/3)), a panel of
// gamma 1.75 .. 2.77 against 2.2; saturation's s runs 0.794 .. 1.260. AND
// ONE STEP IS FINER THAN A BYTE OF THE GREYS (a gain of 2^(1/500), 0.14 %; a
// saturation or exponent step of 2^(1/300), 0.23 %; a byte of the greys
// moves the linear value by no less than 0.9 %, at the top), so a slider
// over the whole numbers feels continuous.
inline constexpr int    kCalibrationRange              = 100;
inline constexpr double kCalibrationSaturationDivisor  = 300.0;
inline constexpr double kCalibrationWhitePointDivisor  = 500.0;
inline constexpr double kCalibrationGammaDivisor       = 300.0;

// STEPS 2 TO 4 AS ONE 3x3 (the head): G * kSrgbToP3 * S.
inline Mat3 calibrated_matrix(const Calibration& c) {
    const double s = std::exp2(c.saturation / kCalibrationSaturationDivisor);
    const auto& y = kSrgbToXyz.m[1];
    Mat3 sat{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            sat.m[i][j] = (1.0 - s) * y[j] + (i == j ? s : 0.0);
    const double g[3] = {
        std::exp2(c.warmth / kCalibrationWhitePointDivisor),
        std::exp2(-c.tint / kCalibrationWhitePointDivisor),
        std::exp2(-c.warmth / kCalibrationWhitePointDivisor)};
    const double top = std::max({g[0], g[1], g[2]});
    Mat3 gain{};
    for (int i = 0; i < 3; ++i) gain.m[i][i] = g[i] / top;
    return mul(gain, mul(kSrgbToP3, sat));
}

// STEP 5 FOLDED INTO THE LEVELS (the head): each standing level raised to
// 1 / g, g = 2^(gamma / 300); the standing levels themselves at gamma 0.
inline DecisionLevels calibrated_levels(const Calibration& c) {
    DecisionLevels lv = decision_levels();
    if (c.gamma == 0) return lv;
    const double inv = 1.0 / std::exp2(c.gamma / kCalibrationGammaDivisor);
    for (double& l : lv) l = std::pow(l, inv);
    return lv;
}

// THE CALIBRATION'S STATE (the head's THE SWITCH): the four numbers, and
// off the neutral calibration the matrix and the levels they make.
inline Calibration    g_calibration{};
inline Mat3           g_calibrated_matrix = kSrgbToP3;
inline DecisionLevels g_calibrated_levels{};
inline void set_calibration(const Calibration& c) {
    g_calibration = c;
    if (c.neutral()) return;
    g_calibrated_matrix = calibrated_matrix(c);
    g_calibrated_levels = calibrated_levels(c);
}
inline const Calibration& calibration() { return g_calibration; }

// THE TRANSFORM: an sRGB 0xRRGGBB to the Display-P3 0xRRGGBB under the
// calibration standing — the one that presents the same color at the
// neutral calibration, the calibrated color under any other. AT THE NEUTRAL
// CALIBRATION, kSrgbToP3 and the standing levels themselves (the head's
// byte-for-byte construction); else the calibrated matrix and levels — a
// table lookup either way, no pow a pixel.
inline uint32_t p3_word_from_srgb(uint32_t srgb) {
    if (g_calibration.neutral()) return transform_word(kSrgbToP3, srgb);
    return transform_word(g_calibrated_matrix, g_calibrated_levels, srgb);
}

// THE SWITCH'S TWO BITS (the head).
inline bool g_window_display_p3 = false;
inline bool g_true_colors       = true;
inline void set_window_display_p3(bool on) { g_window_display_p3 = on; }
inline void set_true_colors(bool on) { g_true_colors = on; }
inline bool true_colors() { return g_true_colors; }
inline bool active() { return g_window_display_p3 && g_true_colors; }

// An sRGB 0xRRGGBB as the window takes it: converted where the switch is on
// (active(): a P3 window and True Colors on), the word itself otherwise.
inline uint32_t display_rgb(uint32_t srgb) {
    return active() ? p3_word_from_srgb(srgb) : srgb;
}

// One PREMULTIPLIED ARGB32 pixel (an antialiased raster's) THROUGH THE
// TRANSFORM, whatever the switch says: un-premultiplied by std::nearbyint,
// converted, premultiplied again by std::nearbyint at the same alpha. A pixel
// whose straight color the transform leaves unchanged keeps its word whole,
// so the un-premultiply's rounding never moves it — at the neutral
// calibration every gray is such a color (the head's step 3); the test
// compares and assumes nothing, so it holds under any calibration. THE
// SWITCH IS THE CALLER'S: its one caller is display_premultiplied below,
// which asks it on the GUI thread.
inline uint32_t p3_premultiplied(uint32_t argb) {
    const uint32_t a = argb >> 24;
    if (a == 0) return argb;
    uint32_t straight = 0;
    for (int k = 0; k < 3; ++k) {
        const double v = static_cast<double>((argb >> (16 - 8 * k)) & 0xFF);
        straight |= static_cast<uint32_t>(
                        std::min(255.0, std::nearbyint(v * 255.0 / a)))
                    << (16 - 8 * k);
    }
    const uint32_t converted = p3_word_from_srgb(straight);
    if (converted == straight) return argb;
    uint32_t out = a << 24;
    for (int k = 0; k < 3; ++k) {
        const double v = static_cast<double>((converted >> (16 - 8 * k)) & 0xFF);
        out |= static_cast<uint32_t>(std::nearbyint(v * a / 255.0))
               << (16 - 8 * k);
    }
    return out;
}

// One PREMULTIPLIED ARGB32 pixel as the window takes it: p3_premultiplied on
// a P3 window with True Colors on, the word itself otherwise. Its one
// caller: the icon rasters' conversion (svg_icon::convert_to_display, on the
// GUI thread).
inline uint32_t display_premultiplied(uint32_t argb) {
    return active() ? p3_premultiplied(argb) : argb;
}

} // namespace display_transform
