#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// THE LANES' COVERAGE ARITHMETIC (architect 2026-11-14: "the
// anti-aliasing I would like to commit to that as well, the full
// anti-aliasing"; "I would expect snapping nothing to integers and leaving
// them rounding to yield decent results"): the pure functions the lanes'
// coverage stamp (CoverageStampPass, cool_edit_paint.h) paints a time-placed
// mark with — A PIXEL'S EXACT COVERAGE by a shape with real edges, and THE
// BLEND of one opaque source word into one target word at that coverage.
// PURE ARITHMETIC ON PLAIN NUMBERS: no cairo, no AppState, no project
// header, so a host driver includes this file alone.

// A PIXEL'S COVERAGE BY A REAL SPAN, one axis: pixel `c` is the cell
// [c, c + 1), and the span [lo, hi] covers of it the length
//     clamp(min(c + 1, hi) − max(c, lo), 0, 1)
// — 1 on a cell inside the span, 0 on one outside it, the covered part of
// the cell an edge crosses. A span on whole edges answers 1 or 0 alone.
inline double coverage_of_span(int c, double lo, double hi) {
    const double cell = static_cast<double>(c);
    return std::clamp(std::min(cell + 1.0, hi) - std::max(cell, lo), 0.0,
                      1.0);
}

// THE BLEND OF ONE WORD: the opaque source word `s` (cairo's ARGB32 word of
// an opaque color, alpha 255) laid over the target's premultiplied ARGB32
// word `d` at the coverage `a` in [0, 1] — for each of the four channels,
// the alpha's included,
//     out = floor(d · (1 − a) + s · a + 0.5)
// each product and each sum one double operation, in that order (a
// statement each below, so no compiler setting fuses a product into a sum).
// a == 1 GIVES s EXACTLY (a whole-cell stamp's word) AND a == 0 GIVES d
// (nothing written). One rule for an opaque target (the backbuffer's lanes)
// and for a clear or partly covered one (a cache surface blitted later): it
// is premultiplied source-over of the source at alpha a, so a clear target
// takes (s · a, 255 · a).
inline uint32_t blend_word(uint32_t d, uint32_t s, double a) {
    const double keep = 1.0 - a;
    uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const double dc   = static_cast<double>((d >> shift) & 0xffu);
        const double sc   = static_cast<double>((s >> shift) & 0xffu);
        const double kept = dc * keep;
        const double laid = sc * a;
        const double sum  = kept + laid;
        out |= static_cast<uint32_t>(sum + 0.5) << shift;
    }
    return out;
}

// A PIXEL'S COVERAGE BY THE DOWN-POINTING 45° TRIANGLE (architect
// 2026-11-14: the chip and the ruler's head, "I think the chips
// should also go anti-aliased"): the triangle of APEX (ax, ay) AND HEIGHT h,
// y down — its top edge the row line y = ay − h from ax − h to ax + h, its
// two sides at 45° meeting at the apex below:
//     { (x, y) : ay − h <= y <= ay, |x − ax| <= ay − y }.
// THE ANSWER IS THE EXACT AREA of the pixel (px, py) — the cell [px, px + 1]
// x [py, py + 1] — inside it, in [0, 1].
// THE CLOSED FORM, in the apex's own coordinates u = x − ax and v = ay − y
// (v the height above the apex), where the triangle is |u| <= v <= h: over
// the pixel's column u in [a, b] = [px − ax, px + 1 − ax], the covered
// length of its rows v in [B, T] — T = min(ay − py, h) the lower of the
// cell's upper edge and the triangle's top, B = max(ay − py − 1, 0) the
// cell's lower edge, no lower than the apex — is clamp(T − |u|, 0, T − B),
// a clamped ramp of slope 1 either side of the apex. Its integral over
// [a, b] is the area, taken in two pieces at u = 0 through the ramp's own
// antiderivative R(w) = ∫ clamp(w, 0, D) dw (0 below 0, w² / 2 to D,
// D · w − D² / 2 past it; D = T − B): the left piece R(T + min(b, 0)) −
// R(T + a), the right piece R(T − max(a, 0)) − R(T − b). EXACT in real
// arithmetic — the integrand is piecewise linear and each piece is
// integrated in closed form, no sampling — and in doubles every operand is
// small (the pixel's offsets from the apex; px − ax and ay − py are exact
// subtractions), so the answer carries a few last-place roundings of
// numbers under a few tens.
// PURE, as its siblings above: plain numbers in, a number out.
namespace coverage_detail {
// R(w) for the ramp clamp(w, 0, d), d >= 0 — each product and sum a
// statement, as blend_word's.
inline double clamped_ramp_area(double w, double d) {
    if (w <= 0.0) return 0.0;
    if (w >= d) {
        const double full = d * w;
        const double half = 0.5 * d;
        const double corner = half * d;
        return full - corner;
    }
    const double sq = w * w;
    return 0.5 * sq;
}
} // namespace coverage_detail
inline double coverage_of_triangle(int px, int py, double ax, double ay,
                                   double h) {
    const double a = static_cast<double>(px) - ax;
    const double b = (static_cast<double>(px) + 1.0) - ax;
    const double top = std::min(ay - static_cast<double>(py), h);
    const double bot =
        std::max(ay - (static_cast<double>(py) + 1.0), 0.0);
    const double d = top - bot;
    if (d <= 0.0) return 0.0;
    double area = 0.0;
    const double left_end = std::min(b, 0.0);
    if (left_end > a) {
        const double hi = coverage_detail::clamped_ramp_area(top + left_end, d);
        const double lo = coverage_detail::clamped_ramp_area(top + a, d);
        area += hi - lo;
    }
    const double right_start = std::max(a, 0.0);
    if (b > right_start) {
        const double hi =
            coverage_detail::clamped_ramp_area(top - right_start, d);
        const double lo = coverage_detail::clamped_ramp_area(top - b, d);
        area += hi - lo;
    }
    return std::clamp(area, 0.0, 1.0);
}

// A PIXEL'S COVERAGE BY THE ROUND BOX (architect 2026-12-03, the canvas
// drawn from Material's parts: the ruler's stop dots, and the shape the
// markers' flags and the playhead's handle stand on): the box [x0, x1] x
// [y0, y1] on real edges, y down, each of its four corners rounded by A
// RADIUS OF ITS OWN (RoundBoxRadii: top-left, top-right, bottom-right,
// bottom-left; 0 a square corner), EACH RADIUS AT MOST HALF THE BOX'S
// SHORTER SIDE (round_box_radii_held, the shape's domain). THE ANSWER IS THE
// EXACT AREA of the pixel (px, py) — the cell [px, px + 1] x [py, py + 1] —
// inside the shape, in [0, 1].
// THE CLOSED FORM: the shape is the box less its four NOTCHES, a notch the
// corner's r x r square less the quarter disc of radius r about the square's
// inner corner. Each radius at most half the shorter side, the four squares
// never overlap (two along a side reach r + r' <= the side's length), so the
// notches are disjoint and inside the box, and
//     coverage = |cell ∩ box| − Σ |cell ∩ notch_k|
// — the first term coverage_of_span's product, the box's own (exact), each
// notch's term the cell's part of its square less the cell's part of the
// quarter disc. IN THE CORNER'S OWN COORDINATES u, v >= 0 (the distances
// from the disc's center toward the corner, along x and y), the quarter
// disc is { u, v >= 0, u² + v² <= r² } and the cell's part of the square is
// the rectangle [u0, u1] x [v0, v1] cut to [0, r]²; its part of the disc is
//     A = ∫_{u0}^{u1} clamp(√(r² − u²) − v0, 0, v1 − v0) du,
// the integrand the disc's height over the rectangle's rows, clamped. √(r² −
// u²) falls from r at u = 0 to 0 at u = r, so it stands at or over v1 for u
// up to U1 = √(r² − v1²) and at or over v0 for u up to U0 = √(r² − v0²)
// (U1 <= U0), and A is three closed pieces: (v1 − v0) · |[u0, u1] ∩ [0, U1]|
// where the disc covers the rows whole, F(b) − F(a) − v0 · (b − a) over
// [a, b] = [u0, u1] ∩ [U1, U0] where the arc crosses them, and nothing past
// U0 — F the arc's antiderivative, F(u) = ∫_0^u √(r² − t²) dt = (u · √(r² −
// u²) + r² · atan2(u, √(r² − u²))) / 2 (atan2(u, s) the angle whose sine is
// u / r, well conditioned to u = r, where asin(u / r) is not). EXACT IN REAL
// ARITHMETIC: every piece is the integral of the clamped height in closed
// form, no sampling; in doubles every operand is under r² (the cell's
// offsets from the center, exact subtractions; r² − u² taken as (r − u) ·
// (r + u), exact near u = r), so the answer carries a few last-place
// roundings of numbers under r², r the largest radius in device px.
// THE ARC IS PAID WHERE IT CROSSES: a cell whose far corner (u1, v1) lies in
// the disc has no notch part; a cell whose near corner (u0, v0) lies outside
// it has its whole square part as notch; only a cell the arc crosses takes
// the closed form.
// PURE, as its siblings above: plain numbers in, a number out.
struct RoundBoxRadii {
    double top_left     = 0.0;
    double top_right    = 0.0;
    double bottom_right = 0.0;
    double bottom_left  = 0.0;
};
// THE SHAPE'S DOMAIN: each radius held to [0, half the shorter side] of the
// w x h box — a domain clamp, the closed form's premise (disjoint notches).
inline RoundBoxRadii round_box_radii_held(const RoundBoxRadii& r, double w,
                                          double h) {
    const double cap = std::max(0.0, 0.5 * std::min(w, h));
    const auto held = [cap](double v) { return std::clamp(v, 0.0, cap); };
    return RoundBoxRadii{held(r.top_left), held(r.top_right),
                         held(r.bottom_right), held(r.bottom_left)};
}
namespace coverage_detail {
// The arc's antiderivative F(u) on [0, r] (above): s = √((r − u)(r + u)).
inline double quarter_disc_arc_area(double u, double r) {
    const double rm = r - u;
    const double rp = r + u;
    const double ss = rm * rp;
    const double s  = std::sqrt(ss > 0.0 ? ss : 0.0);
    const double us = u * s;
    const double rr = r * r;
    const double ang = std::atan2(u, s);
    const double sector = rr * ang;
    const double sum = us + sector;
    return 0.5 * sum;
}
// √(r² − v²) for v in [0, r], as (r − v)(r + v).
inline double quarter_disc_reach(double v, double r) {
    const double rm = r - v;
    const double rp = r + v;
    const double ss = rm * rp;
    return std::sqrt(ss > 0.0 ? ss : 0.0);
}
// THE NOTCH'S PART OF A CELL, the cell given in the corner's coordinates as
// [ua, ub] x [va, vb] (ua < ub, va < vb, unclipped): its part of the r x r
// square less its part of the quarter disc (the closed form above). 0 where
// r <= 0 or the cell misses the square.
inline double corner_notch_area(double ua, double ub, double va, double vb,
                                double r) {
    if (r <= 0.0) return 0.0;
    const double u0 = std::max(ua, 0.0);
    const double u1 = std::min(ub, r);
    const double v0 = std::max(va, 0.0);
    const double v1 = std::min(vb, r);
    if (u1 <= u0 || v1 <= v0) return 0.0;
    const double rr = r * r;
    const double far2  = u1 * u1 + v1 * v1;
    if (far2 <= rr) return 0.0;                  // the disc holds it whole
    const double du = u1 - u0;
    const double dv = v1 - v0;
    const double square = du * dv;
    const double near2 = u0 * u0 + v0 * v0;
    if (near2 >= rr) return square;              // the disc misses it
    const double reach1 = quarter_disc_reach(v1, r);   // U1
    const double reach0 = quarter_disc_reach(v0, r);   // U0
    double disc = 0.0;
    const double whole_end = std::min(u1, reach1);
    if (whole_end > u0) {
        const double len = whole_end - u0;
        disc += dv * len;
    }
    const double a = std::max(u0, reach1);
    const double b = std::min(u1, reach0);
    if (b > a) {
        const double fb = quarter_disc_arc_area(b, r);
        const double fa = quarter_disc_arc_area(a, r);
        const double arc = fb - fa;
        const double base = v0 * (b - a);
        disc += arc - base;
    }
    const double notch = square - disc;
    return std::clamp(notch, 0.0, square);
}
} // namespace coverage_detail
// The radii must be held (round_box_radii_held).
inline double coverage_of_round_box(int px, int py, double x0, double y0,
                                    double x1, double y1,
                                    const RoundBoxRadii& r) {
    const double box = coverage_of_span(px, x0, x1) *
                       coverage_of_span(py, y0, y1);
    if (box <= 0.0) return 0.0;
    const double cx0 = static_cast<double>(px);
    const double cx1 = cx0 + 1.0;
    const double cy0 = static_cast<double>(py);
    const double cy1 = cy0 + 1.0;
    double notch = 0.0;
    // Each corner's disc center and the cell in its coordinates: u toward
    // the corner along x, v toward it along y.
    if (r.top_left > 0.0) {
        const double ox = x0 + r.top_left;
        const double oy = y0 + r.top_left;
        notch += coverage_detail::corner_notch_area(ox - cx1, ox - cx0,
                                                    oy - cy1, oy - cy0,
                                                    r.top_left);
    }
    if (r.top_right > 0.0) {
        const double ox = x1 - r.top_right;
        const double oy = y0 + r.top_right;
        notch += coverage_detail::corner_notch_area(cx0 - ox, cx1 - ox,
                                                    oy - cy1, oy - cy0,
                                                    r.top_right);
    }
    if (r.bottom_right > 0.0) {
        const double ox = x1 - r.bottom_right;
        const double oy = y1 - r.bottom_right;
        notch += coverage_detail::corner_notch_area(cx0 - ox, cx1 - ox,
                                                    cy0 - oy, cy1 - oy,
                                                    r.bottom_right);
    }
    if (r.bottom_left > 0.0) {
        const double ox = x0 + r.bottom_left;
        const double oy = y1 - r.bottom_left;
        notch += coverage_detail::corner_notch_area(ox - cx1, ox - cx0,
                                                    cy0 - oy, cy1 - oy,
                                                    r.bottom_left);
    }
    if (notch <= 0.0) return box;
    return std::clamp(box - notch, 0.0, 1.0);
}
