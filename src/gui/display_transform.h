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
//   2. THE PRIMARIES, ONE 3x3 C on the linear sRGB triple that FIXES EVERY
//      GREY and sends each sRGB primary to a tuned color — the textbook
//      construction step 3 uses for its RGB->XYZ matrices (the primaries as
//      columns, each column scaled so the white is their sum), applied in
//      linear sRGB about the grey axis (primaries_matrix). With y the
//      luminance row of kSrgbToXyz (its middle row), e_k the k-th primary,
//      1 the vector of ones, d_k = e_k - y_k * 1 (the primary's offset from
//      the grey of its own luminance), and for each primary its saturation
//      s_k = 2^(saturation_k / 300) (0.794 at -100, 1.260 at +100) and its
//      turn t_k = hue_k * 0.15 degrees (15 degrees at +100):
//        P_k = y_k * 1 + s_k * (cos(t_k) * d_k + sin(t_k) * (B d_k))
//        B   = K - 1 * (y^T K),  K = (1 / sqrt(3)) * | 0 -1  1 |
//                                                    | 1  0 -1 |
//                                                    |-1  1  0 |
//        a   = the solution of [P_R P_G P_B] a = 1
//        C   = [a_R P_R | a_G P_G | a_B P_B]   (its columns)
//      K is the cross-product matrix of the grey axis (1,1,1) / sqrt(3), so
//      cos(t) d + sin(t) K d is Rodrigues' turn of the offset on the plane
//      square to the grey axis: it turns the offset's POLAR HUE ANGLE
//      ABOUT THE GREY AXIS, atan2(sqrt(3) * (G - B), 2R - G - B) on the
//      linear triple (HSV's and HSL's hue at the three primaries and the
//      three secondaries, a little off their piecewise-linear sector formula
//      between them: linear (1, 0.25, 0) stands at 13.90 degrees by this
//      angle and at 15 by theirs), by t, positive in the angle's own
//      direction (red toward yellow, green toward cyan, blue toward
//      magenta); the
//      `- 1 * (y^T K)` carries the result back onto the equal-luminance
//      plane (y^T B = 0), so the turn keeps the offset's luminance; s_k
//      scales the offset. THE SCALES a ARE THE PRICE OF HOLDING WHITE: the
//      three columns must sum to 1 (C * 1 = 1, so every grey is fixed and
//      the white point is step 4's alone), so turning or thinning ONE
//      primary rescales the brightness of all three — red's saturation at
//      +100 alone scales red's column by 0.830 and green's and blue's by
//      1.046; blue's hue at +100 alone scales red's by 0.782, taking pure red
//      FF0000 to E50000 (and the accent 5294E2 to 848CE2; at -100 to 009DE2).
//      THE SOLVE CANNOT BE SINGULAR INSIDE THE SCALES: no saturation reaches
//      0 and no turn of at most 15 degrees brings two primaries, 120 degrees
//      apart, together (the determinant of [P_R P_G P_B], 1 at the neutral
//      calibration, is 0.447 at its smallest over the six primary numbers
//      each at -100, -50, 0, 50 and 100, at a corner of their box).
//      WITH THE THREE HUES 0 AND THE THREE SATURATIONS EQUAL, C IS THE
//      SATURATION MATRIX S = s * I + (1 - s) * [y; y; y] about the color's
//      luminance (a = (1, 1, 1)), and primaries_matrix builds it by that
//      expression itself, no solve, sine or cosine (THE TRANSLATION, below);
//      with the three hues equal and the saturations 0 it is one turn of
//      every color's offset from its grey (a = (1, 1, 1) again).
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
//   5. THE TONE CURVES, ONE EXPONENT A CHANNEL: each channel's linear
//      value, clamped to [0, 1], raised to its own g_k, as a panel's own
//      curve acts —
//        g   = 2^(gamma / 300)                    (positive: deeper darks)
//        g_R = g * 2^(-dark_warmth / 2000)
//        g_G = g * 2^(+dark_tint   / 2000)
//        g_B = g * 2^(+dark_warmth / 2000).
//      THE DARK END'S WHITE BALANCE: a channel's own exponent leaves white
//      where it is (1^g = 1) and moves the channel more the darker the
//      tone, so dark warmth and dark tint tint the dark tones and fade to
//      nothing at white — positive dark warmth toward amber (red lifted,
//      blue deepened in the darks), positive dark tint toward magenta (green
//      deepened), the directions of warmth and tint. It is the offset half of
//      a television's two-point white balance, done as a monitor's
//      per-channel gamma.
//   6. ENCODE back through the same curve and round to the nearest byte:
//      the byte is the count of the 255 decision levels decode((k + 0.5) /
//      255) at or below the linear value (encode_byte) — exactly
//      nearbyint(255 * encode(L)) but for an exact half, which measures zero;
//      below 0 is 0 and above 1 is 255 (sRGB lies inside P3, so the
//      neutral transform leaves only float dust outside [0, 1]; a boosted
//      or turned primary can leave the gamut, and this clamp is its answer).
// STEPS 2 TO 4 ARE ONE 3x3, G * kSrgbToP3 * C (calibrated_matrix), which
// transform_word takes as it takes kSrgbToP3. STEP 5 COSTS NO pow A PIXEL:
// its direct form clamps channel k's linear value l to [0, 1] and counts the
// decision levels at or below l^g_k (encode_byte of the clamped l raised to
// g_k; the clamp comes first, a fractional power of a negative l being no
// number); for l in [0, 1] that is the count of level^(1/g_k) at or below l
// (x -> x^g_k is increasing on [0, 1]), and the lookup on the unclamped l
// answers the clamp's count at both ends by itself (every level lies in
// (0, 1), so a negative l counts none and an l over 1 counts all), so the
// calibration's own levels, ONE TABLE A CHANNEL (calibrated_levels, rebuilt
// at set_calibration), fold the curves into the same lookup — the same count
// up to the rounding of a pow at a decision level itself, a tie of measure
// zero.
// Worked (the neutral calibration): sRGB 3FF3A2 -> P3 7CF0A9, 3AD884 ->
// 6ED58C, D4D0C8 -> D3D0C9.
//
// THE CALIBRATION (architect 2026-11-28: the tablet reads "more cool, washed
// out, and desaturated" than his reference display, "I wouldn't want to hard
// code to just this particular laptop"; "combine them all into one key"; a
// television's calibration menu, "I've tuned many TVs and monitors in that
// way"): ELEVEN SIGNED WHOLE NUMBERS — warmth, tint (step 4's white), dark
// warmth, dark tint, gamma (step 5's curves), and a hue and a saturation for
// each primary, red, green, blue (step 2's), each in [-100, 100], in that
// order (Calibration, kCalibrationNumbers) — THE `calibration` DEVICE KEY
// (device_config.h), all eleven 0 the NEUTRAL CALIBRATION, today's picture.
// THE THREE SATURATIONS AT ONE VALUE, THE HUES AT 0, ARE THE WHOLE PICTURE'S
// SATURATION about each color's luminance (step 2); there is no separate
// global saturation.
// IT IS PART OF THIS TRANSFORM: it runs
// wherever and only where the transform runs (active()), so while true
// colors is off nothing is converted and nothing calibrated ("5. Yes"), and a
// capture still round-trips the authored bytes. AT THE NEUTRAL CALIBRATION
// THE OUTPUT IS THE STANDING TRANSFORM'S, BYTE FOR BYTE, FOR EVERY ONE OF THE
// 2^24 WORDS, BY CONSTRUCTION: p3_word_from_srgb then takes the constexpr
// kSrgbToP3 and the standing decision_levels() table through the very
// arithmetic of transform_word, and no calibrated matrix or level enters.
// THE TRANSLATION IS EXACT (architect 2026-11-28: his tuning in warmth,
// tint, gamma and one saturation carries over byte for byte): the setting
// `w,t,0,0,g,0,s,0,s,0,s` — white point, gamma and the three saturations at
// one value s, no turn and no dark balance — builds step 2 by the saturation
// matrix's own expression, G * kSrgbToP3 * S (primaries_matrix's equal
// branch: no solve, sine or cosine), and step 5 as THE ONE CURVE's table on
// all three channels (calibrated_levels' first branch, its gamma 0 shortcut
// included), value for value: the very doubles of the four-term form
// `w,t,g,s`, so every word's bytes are that form's.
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
// and changed live (set_calibration, with the calibrated matrix and the three
// level tables it rebuilds); its one writer is install_calibration
// (render.h), which owes the same rebuild of every cached converted pixel.
// ALL OF IT IS PLAIN STATE, WRITTEN ON THE GUI THREAD ALONE AND READ THERE:
// every reader above runs on the GUI thread (no worker converts: the
// waveform worker computes bounds and the score decoder hands authored gray
// bytes), so a change between two frames needs no synchronization.
//
// GUI-ONLY: warptempo_cli paints nothing and never includes this header.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numbers>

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

// THE DECISION LEVELS AS A TABLE (the standing decision_levels(), or one
// channel's of a calibration's, calibrated_levels below).
using DecisionLevels = std::array<double, 255>;

// The byte of a linear value: the count of `lv`'s levels at or below it.
inline uint32_t encode_byte(const DecisionLevels& lv, double linear) {
    return static_cast<uint32_t>(
        std::upper_bound(lv.begin(), lv.end(), linear) - lv.begin());
}
inline uint32_t encode_byte(double linear) {
    return encode_byte(decision_levels(), linear);
}

// THE DECISION LEVELS ONE TABLE A CHANNEL, R, G, B (the head's step 5: a
// calibration's three curves, calibrated_levels below).
using ChannelLevels = std::array<DecisionLevels, 3>;

// One 0xRRGGBB word's linear channel `i` through the matrix: decode,
// multiply (the head's steps 1 to 4).
inline double transformed_linear(const Mat3& m, uint32_t rgb, int i) {
    const auto& d = decode_table();
    return m.m[i][0] * d[(rgb >> 16) & 0xFF] +
           m.m[i][1] * d[(rgb >> 8) & 0xFF] + m.m[i][2] * d[rgb & 0xFF];
}

// One 0xRRGGBB word through the matrix: decode, multiply, encode each
// channel against its own levels (the head's steps; the standing levels on
// all three where none is named).
inline uint32_t transform_word(const Mat3& m, const ChannelLevels& lv,
                               uint32_t rgb) {
    uint32_t out = 0;
    for (int i = 0; i < 3; ++i)
        out |= encode_byte(lv[static_cast<size_t>(i)],
                           transformed_linear(m, rgb, i))
               << (16 - 8 * i);
    return out;
}
inline uint32_t transform_word(const Mat3& m, uint32_t rgb) {
    uint32_t out = 0;
    for (int i = 0; i < 3; ++i)
        out |= encode_byte(transformed_linear(m, rgb, i)) << (16 - 8 * i);
    return out;
}

// THE CALIBRATION'S ELEVEN NUMBERS (the head's THE CALIBRATION; the
// `calibration` device key's value, device_config.h, which holds this
// struct): each a signed whole number in [-kCalibrationRange,
// kCalibrationRange], all zero the neutral calibration, in the key's order.
struct Calibration {
    int  warmth           = 0;
    int  tint             = 0;
    int  dark_warmth      = 0;
    int  dark_tint        = 0;
    int  gamma            = 0;
    int  red_hue          = 0;
    int  red_saturation   = 0;
    int  green_hue        = 0;
    int  green_saturation = 0;
    int  blue_hue         = 0;
    int  blue_saturation  = 0;
    bool operator==(const Calibration&) const = default;
    bool neutral() const { return *this == Calibration{}; }
};

// THE NUMBERS IN THE KEY'S ORDER, ONE TABLE (the struct's order): the
// `calibration` grammar's reader and writer (parse_calibration,
// format_calibration, device_config.h) and the calibration page's sliders
// (calibration_page::number: its left column top to bottom, then its right)
// all walk it.
inline constexpr int Calibration::* kCalibrationNumbers[] = {
    &Calibration::warmth,         &Calibration::tint,
    &Calibration::dark_warmth,    &Calibration::dark_tint,
    &Calibration::gamma,          &Calibration::red_hue,
    &Calibration::red_saturation, &Calibration::green_hue,
    &Calibration::green_saturation, &Calibration::blue_hue,
    &Calibration::blue_saturation,
};
inline constexpr int kCalibrationNumberCount =
    static_cast<int>(std::size(kCalibrationNumbers));
static_assert(sizeof(Calibration) ==
                  static_cast<size_t>(kCalibrationNumberCount) * sizeof(int),
              "kCalibrationNumbers names every number of Calibration");

// THE CALIBRATION'S SCALE (ours, not Arc's nor GTK's, which have no
// calibration to take one from; the divisors the planner's under the
// architect's ruling of 2026-11-28 that a wider scale is excessive: "I
// suspect I'm going to be struggling to tune at the center ... I don't know
// that a 26% shift and a halving or doubling of the saturation is
// realistic"; the dark end's divisor and the primaries' turn the planner's
// under the same rule, the architect's to change): every number in
// [-100, 100]. A PRIMARY'S SATURATION s_k = 2^(n / 300), the divisor shared
// so the three at one value are the picture's saturation; THE WHITE POINT'S
// gains 2^(n / 500); THE TONE CURVE'S g = 2^(n / 300); THE DARK END'S
// channel factors 2^(n / 2000); A PRIMARY'S TURN n * 15 / 100 degrees. EACH
// END SITS JUST PAST THE WIDEST DIFFERENCE TWO REAL PANELS SHOW, AND NO
// FURTHER, so the travel is spent where a panel can stand: a gain's end is
// 2^(100 / 500), 1.149, and warmth at +100 puts R over B at 1.32
// (2^(200 / 500)), a white of about 5550 K against D65's 6504 K, at -100 at
// 0.758, about 7900 K; the tone curve's exponent runs 0.794 .. 1.260
// (2^(-1/3) .. 2^(1/3)), a panel of gamma 1.75 .. 2.77 against 2.2; a
// primary's s runs 0.794 .. 1.260; dark warmth at +100 (g_R = g * 0.966,
// g_B = g * 1.035) puts R over B, on a grey, at 1.31 at byte 26 (the
// waveform's ink's level), 1.23 at 40 (the canvas's), 1.11 at 80, 1.03 at D3
// (the text's) and 1 at white, the ink's end matching warmth's own end at
// white, 1.32; a primary's turn ends at 15 degrees, past the 6.06 degrees
// that stand between sRGB's green primary and Display-P3's on the hue angle
// of step 2 (their reds 0.89 degrees apart, their blues the same). AND ONE
// STEP IS FINER THAN A BYTE OF THE GREYS (a gain of 2^(1/500), 0.14 %; a
// saturation or exponent step of 2^(1/300), 0.23 %; a dark step 0.27 % of R
// over B at byte 26; a byte of the greys moves the linear value by no less
// than 0.9 %, at the top), and a turn's step off 0, 0.15 degree, moves each
// channel of the accent 5294E2 by less than a byte of that channel (blue's
// turn moves its red, the smallest channel, by 0.0015 in linear light, where
// a byte is 0.0021), so a slider over the whole numbers feels continuous.
inline constexpr int    kCalibrationRange              = 100;
inline constexpr double kCalibrationSaturationDivisor  = 300.0;
inline constexpr double kCalibrationWhitePointDivisor  = 500.0;
inline constexpr double kCalibrationGammaDivisor       = 300.0;
inline constexpr double kCalibrationDarkDivisor        = 2000.0;
inline constexpr double kCalibrationPrimaryHueDegrees  = 15.0;

// STEP 2, THE PRIMARIES' 3x3 C (the head). WITH THE THREE HUES 0 AND THE
// THREE SATURATIONS EQUAL it is the saturation matrix S, built by S's own
// expression and nothing else — no solve, sine or cosine — so the four-term
// form's translation is exact, double for double (the head's THE
// TRANSLATION; architect 2026-11-28). Every other setting takes
// the general form, term for term: the turned and scaled primaries P_k as
// the columns of P, the scales a = P^-1 * 1 (inverse, the adjugate's), and
// C's columns a_k * P_k (the solve cannot be singular inside the scales:
// the head's step 2).
inline Mat3 primaries_matrix(const Calibration& c) {
    const auto& y = kSrgbToXyz.m[1];
    const int hue[3] = {c.red_hue, c.green_hue, c.blue_hue};
    const int sat[3] = {c.red_saturation, c.green_saturation,
                        c.blue_saturation};
    Mat3 out{};
    if (hue[0] == 0 && hue[1] == 0 && hue[2] == 0 && sat[0] == sat[1] &&
        sat[1] == sat[2]) {
        const double s = std::exp2(sat[0] / kCalibrationSaturationDivisor);
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                out.m[i][j] = (1.0 - s) * y[j] + (i == j ? s : 0.0);
        return out;
    }
    // K, the grey axis's cross-product matrix, and B = K - 1 * (y^T K).
    const double r = 1.0 / std::sqrt(3.0);
    const double k[3][3] = {{0.0, -r, r}, {r, 0.0, -r}, {-r, r, 0.0}};
    double yk[3]{};
    for (int j = 0; j < 3; ++j) {
        double s = 0.0;
        for (int i = 0; i < 3; ++i) s += y[i] * k[i][j];
        yk[j] = s;
    }
    double b[3][3]{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) b[i][j] = k[i][j] - yk[j];
    // P's columns: P_k = y_k * 1 + s_k * (cos(t_k) * d_k + sin(t_k) * B d_k).
    Mat3 p{};
    for (int col = 0; col < 3; ++col) {
        double d[3]{};
        for (int i = 0; i < 3; ++i) d[i] = (i == col ? 1.0 : 0.0) - y[col];
        double bd[3]{};
        for (int i = 0; i < 3; ++i) {
            double s = 0.0;
            for (int j = 0; j < 3; ++j) s += b[i][j] * d[j];
            bd[i] = s;
        }
        const double t =
            hue[col] * (kCalibrationPrimaryHueDegrees / kCalibrationRange) *
            (std::numbers::pi / 180.0);
        const double s  = std::exp2(sat[col] / kCalibrationSaturationDivisor);
        const double ct = std::cos(t);
        const double st = std::sin(t);
        for (int i = 0; i < 3; ++i)
            p.m[i][col] = y[col] + s * (ct * d[i] + st * bd[i]);
    }
    // The scales a = P^-1 * 1, and C's columns a_k * P_k.
    const Mat3 pi = inverse(p);
    for (int col = 0; col < 3; ++col) {
        double a = 0.0;
        for (int j = 0; j < 3; ++j) a += pi.m[col][j];
        for (int i = 0; i < 3; ++i) out.m[i][col] = a * p.m[i][col];
    }
    return out;
}

// STEPS 2 TO 4 AS ONE 3x3 (the head): G * kSrgbToP3 * C.
inline Mat3 calibrated_matrix(const Calibration& c) {
    const double g[3] = {
        std::exp2(c.warmth / kCalibrationWhitePointDivisor),
        std::exp2(-c.tint / kCalibrationWhitePointDivisor),
        std::exp2(-c.warmth / kCalibrationWhitePointDivisor)};
    const double top = std::max({g[0], g[1], g[2]});
    Mat3 gain{};
    for (int i = 0; i < 3; ++i) gain.m[i][i] = g[i] / top;
    return mul(gain, mul(kSrgbToP3, primaries_matrix(c)));
}

// STEP 5 FOLDED INTO THE LEVELS, ONE TABLE A CHANNEL (the head): each
// standing level raised to 1 / g_k. WITH DARK WARMTH AND DARK TINT 0 the
// three tables are THE ONE CURVE's — the standing levels at gamma 0, else
// each raised to 1 / 2^(gamma / 300) — built by that one expression and
// nothing else, so the four-term form's translation is exact, value for
// value (the head's THE TRANSLATION; architect 2026-11-28).
inline ChannelLevels calibrated_levels(const Calibration& c) {
    if (c.dark_warmth == 0 && c.dark_tint == 0) {
        DecisionLevels lv = decision_levels();
        if (c.gamma != 0) {
            const double inv =
                1.0 / std::exp2(c.gamma / kCalibrationGammaDivisor);
            for (double& l : lv) l = std::pow(l, inv);
        }
        return {lv, lv, lv};
    }
    const double g = std::exp2(c.gamma / kCalibrationGammaDivisor);
    const double exponent[3] = {
        g * std::exp2(-c.dark_warmth / kCalibrationDarkDivisor),
        g * std::exp2(c.dark_tint / kCalibrationDarkDivisor),
        g * std::exp2(c.dark_warmth / kCalibrationDarkDivisor)};
    ChannelLevels out{};
    for (size_t k = 0; k < 3; ++k) {
        out[k] = decision_levels();
        const double inv = 1.0 / exponent[k];
        for (double& l : out[k]) l = std::pow(l, inv);
    }
    return out;
}

// THE CALIBRATION'S STATE (the head's THE SWITCH): the eleven numbers, and
// off the neutral calibration the matrix and the three level tables they
// make.
inline Calibration    g_calibration{};
inline Mat3           g_calibrated_matrix = kSrgbToP3;
inline ChannelLevels  g_calibrated_levels{};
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
// byte-for-byte construction); else the calibrated matrix and each
// channel's levels — a table lookup either way, no pow a pixel.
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
