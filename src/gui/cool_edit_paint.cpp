#include "cool_edit_paint.h"

#include "coverage_stamp.h"   // the coverage stamp's arithmetic
#include "materials.h"   // the flat look's rules (palette() through render.h)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// The rules are at the declarations (cool_edit_paint.h).


namespace {

// The pixel cairo's fill writes for an opaque `c` set by set_palette_source
// (cairo_set_source_rgb of the authored color): each channel's 16-bit short,
// d x 65535 + 0.5 truncated, its high byte (cairo-color.c's
// _cairo_color_double_to_short, cairo-image-compositor.c's color_to_uint32)
// — the stamp's source word, so a pixel the stamp covers whole holds the
// bytes cairo's own opaque fill of that color leaves.
uint32_t color_word(GuiColor c) {
    const auto ch = [](double v) {
        if (v < 0.0) v = 0.0;
        if (v > 1.0) v = 1.0;
        const uint16_t s = static_cast<uint16_t>(v * 65535.0 + 0.5);
        return static_cast<uint32_t>(s >> 8);
    };
    return 0xff000000u | (ch(c.r) << 16) | (ch(c.g) << 8) | ch(c.b);
}

// ONE PIXEL OF A SHAPE at coverage `a`: the word itself where the pixel is
// covered whole (blend_word's own answer at a == 1, by a store), nothing
// where it is not reached (its answer at a == 0 is the target's word), the
// blend between.
inline void stamp_pixel(uint32_t* at, uint32_t word, double a) {
    if (a >= 1.0)
        *at = word;
    else if (a > 0.0)
        *at = blend_word(*at, word, a);
}

} // namespace

// THE COVERAGE STAMP (the rule at the declaration, cool_edit_paint.h; the
// arithmetic coverage_stamp.h's).
void CoverageStampPass::begin(cairo_t* cr) {
    cr_        = cr;
    direct_    = direct_pixel_target(cr, target_);
    dirty_     = GuiRect{};
    dirty_any_ = false;
    for (KeptWord& k : kept_) k = KeptWord{};
    kept_next_ = 0;
}

// A COLOR'S WORD, KEPT (the declaration's WHAT A PASS READS ONCE): the word
// color_word makes of `color`, from the pass's kept colors where one
// is this color to the bit, else made and kept in the oldest's place.
uint32_t CoverageStampPass::word_of(GuiColor color) {
    for (const KeptWord& k : kept_)
        if (k.set && k.color.r == color.r && k.color.g == color.g &&
            k.color.b == color.b)
            return k.word;
    KeptWord& slot = kept_[kept_next_];
    kept_next_ = (kept_next_ + 1) % kKeptWords;
    slot.set   = true;
    slot.color = color;
    slot.word  = color_word(color);
    return slot.word;
}

// A TONE'S WORD (StampTone's rule, materials.h): a plain color's own word;
// a mix the colors' words weighed per channel, the sum over the weights'
// total rounded once, half to even (nearbyint under the default rounding
// mode, the row's rounding, gui_theme.h's layer_over).
namespace {
template <class WordOf>
uint32_t mixed_word(const StampTone& tone, WordOf&& word_of_color) {
    if (tone.plain()) return word_of_color(tone.first());
    double total = 0.0;
    double acc[3] = {0.0, 0.0, 0.0};
    for (int i = 0; i < tone.n; ++i) {
        const double wt = tone.weight[static_cast<std::size_t>(i)];
        const uint32_t w = word_of_color(tone.color[static_cast<std::size_t>(i)]);
        total += wt;
        for (int c = 0; c < 3; ++c)
            acc[c] += wt * static_cast<double>((w >> (16 - 8 * c)) & 0xFFu);
    }
    uint32_t out = 0xff000000u;
    for (int c = 0; c < 3; ++c) {
        const double v = std::nearbyint(total > 0.0 ? acc[c] / total : 0.0);
        out |= static_cast<uint32_t>(std::clamp(v, 0.0, 255.0)) << (16 - 8 * c);
    }
    return out;
}
} // namespace

uint32_t CoverageStampPass::word_of(const StampTone& tone) {
    return mixed_word(tone, [this](GuiColor c) { return word_of(c); });
}

uint32_t stamp_tone_word(const StampTone& tone) {
    return mixed_word(tone, [](GuiColor c) { return color_word(c); });
}

// THE INK'S SOURCE (the declaration): a plain tone through the palette's
// chokepoint; a mix its word's own bytes, already the window's (a byte n set
// as n / 255 is the byte cairo's fill stores, color_word's arithmetic).
void set_stamp_tone_source(cairo_t* cr, const StampTone& tone) {
    if (tone.plain()) {
        set_palette_source(cr, tone.first());
        return;
    }
    const uint32_t w = stamp_tone_word(tone);
    cairo_set_source_rgb(cr,
                         static_cast<double>((w >> 16) & 0xFFu) / 255.0,
                         static_cast<double>((w >> 8) & 0xFFu) / 255.0,
                         static_cast<double>(w & 0xFFu) / 255.0);
}

// THE CAIRO ROAD'S SOURCE for a tone: the ink's, from the pass's kept words.
void CoverageStampPass::set_tone_source(const StampTone& tone) {
    if (tone.plain()) {
        set_palette_source(cr_, tone.first());
        return;
    }
    const uint32_t w = word_of(tone);
    cairo_set_source_rgb(cr_,
                         static_cast<double>((w >> 16) & 0xFFu) / 255.0,
                         static_cast<double>((w >> 8) & 0xFFu) / 255.0,
                         static_cast<double>(w & 0xFFu) / 255.0);
}

void CoverageStampPass::grow_dirty(const GuiRect& box) {
    if (!dirty_any_) {
        dirty_     = box;
        dirty_any_ = true;
        return;
    }
    const int x0 = std::min(dirty_.x, box.x);
    const int y0 = std::min(dirty_.y, box.y);
    const int x1 = std::max(dirty_.x + dirty_.w, box.x + box.w);
    const int y1 = std::max(dirty_.y + dirty_.h, box.y + box.h);
    dirty_ = GuiRect{x0, y0, x1 - x0, y1 - y0};
}

void CoverageStampPass::rect(double x0, double y0, double x1, double y1,
                             StampTone color) {
    if (x1 <= x0 || y1 <= y0) return;
    if (!direct_) {
        // CAIRO'S ROAD: the same rect as a path, at cairo's default
        // antialiasing whatever the caller's context holds.
        cairo_save(cr_);
        cairo_set_antialias(cr_, CAIRO_ANTIALIAS_DEFAULT);
        cairo_new_path(cr_);
        cairo_rectangle(cr_, x0, y0, x1 - x0, y1 - y0);
        set_tone_source(color);
        cairo_fill(cr_);
        cairo_restore(cr_);
        return;
    }
    // THE STAMP: the rect in device px (the target's integral translation),
    // the cells it touches its floor through its ceiling, cut to each clip
    // box; a pixel's coverage is its column's covered length times its
    // row's (coverage_of_rect's product, in its order).
    const double dx0 = x0 + static_cast<double>(target_.dx);
    const double dx1 = x1 + static_cast<double>(target_.dx);
    const double dy0 = y0 + static_cast<double>(target_.dy);
    const double dy1 = y1 + static_cast<double>(target_.dy);
    const int bx0 = static_cast<int>(std::floor(dx0));
    const int bx1 = static_cast<int>(std::ceil(dx1));
    const int by0 = static_cast<int>(std::floor(dy0));
    const int by1 = static_cast<int>(std::ceil(dy1));
    const int fx0 = static_cast<int>(std::ceil(dx0));
    const int fx1 = static_cast<int>(std::floor(dx1));
    const uint32_t word = word_of(color);
    for (const GuiRect& r : target_.clip) {
        const int cx0 = std::max(bx0, r.x);
        const int cx1 = std::min(bx1, r.x + r.w);
        const int cy0 = std::max(by0, r.y);
        const int cy1 = std::min(by1, r.y + r.h);
        if (cx1 <= cx0 || cy1 <= cy0) continue;
        // THE WHOLE COLUMNS [wx0, wx1) of the rect inside this box: on a
        // row covered whole they are covered whole (both spans exactly 1),
        // so they take the word by a store; the columns an edge crosses and
        // every pixel of a row an edge crosses take the blend.
        const int wx0 = std::clamp(fx0, cx0, cx1);
        const int wx1 = std::clamp(fx1, wx0, cx1);
        for (int yy = cy0; yy < cy1; ++yy) {
            const double ay = coverage_of_span(yy, dy0, dy1);
            uint32_t* const row = reinterpret_cast<uint32_t*>(
                target_.data + static_cast<std::size_t>(yy) * target_.stride);
            if (ay >= 1.0) {
                for (int xx = cx0; xx < wx0; ++xx)
                    stamp_pixel(row + xx, word,
                                coverage_of_span(xx, dx0, dx1) * ay);
                std::fill(row + wx0, row + wx1, word);
                for (int xx = wx1; xx < cx1; ++xx)
                    stamp_pixel(row + xx, word,
                                coverage_of_span(xx, dx0, dx1) * ay);
            } else {
                for (int xx = cx0; xx < cx1; ++xx)
                    stamp_pixel(row + xx, word,
                                coverage_of_span(xx, dx0, dx1) * ay);
            }
        }
        grow_dirty(GuiRect{cx0, cy0, cx1 - cx0, cy1 - cy0});
    }
}

void CoverageStampPass::triangle(double ax, double ay, double h,
                                 StampTone tone) {
    if (h <= 0.0) return;
    if (!direct_) {
        // CAIRO'S ROAD: the same triangle as a path, at cairo's default
        // antialiasing.
        cairo_save(cr_);
        cairo_set_antialias(cr_, CAIRO_ANTIALIAS_DEFAULT);
        cairo_new_path(cr_);
        cairo_move_to(cr_, ax - h, ay - h);
        cairo_line_to(cr_, ax + h, ay - h);
        cairo_line_to(cr_, ax, ay);
        cairo_close_path(cr_);
        set_tone_source(tone);
        cairo_fill(cr_);
        cairo_restore(cr_);
        return;
    }
    // THE STAMP: the triangle in device px, its rows from its top edge's
    // row through the apex's. ON EACH ROW the pixels it can touch are those
    // within the half-width of the row's upper edge (the wider), cut at the
    // triangle's top, and the pixels it covers whole those within the
    // half-width of the row's lower edge (the narrower) on a row wholly
    // under the top edge: the whole run takes the word by a store, the
    // pixels beside it — the two slanted edges', and every pixel of the top
    // edge's and the apex's rows — their exact coverage
    // (coverage_of_triangle). A pixel the run's bounds misjudge by a
    // rounding is covered whole to that rounding, and takes the same bytes
    // either way.
    const double dax = ax + static_cast<double>(target_.dx);
    const double day = ay + static_cast<double>(target_.dy);
    const int by0 = static_cast<int>(std::floor(day - h));
    const int by1 = static_cast<int>(std::ceil(day));
    const int bx0 = static_cast<int>(std::floor(dax - h));
    const int bx1 = static_cast<int>(std::ceil(dax + h));
    const uint32_t word = word_of(tone);
    for (const GuiRect& r : target_.clip) {
        const int cx0 = std::max(bx0, r.x);
        const int cx1 = std::min(bx1, r.x + r.w);
        const int cy0 = std::max(by0, r.y);
        const int cy1 = std::min(by1, r.y + r.h);
        if (cx1 <= cx0 || cy1 <= cy0) continue;
        for (int yy = cy0; yy < cy1; ++yy) {
            // The row's two edges' heights above the apex.
            const double upper = day - static_cast<double>(yy);
            const double lower = upper - 1.0;
            const double reach = std::min(upper, h);
            const int tx0 = std::clamp(
                static_cast<int>(std::floor(dax - reach)), cx0, cx1);
            const int tx1 = std::clamp(
                static_cast<int>(std::ceil(dax + reach)), tx0, cx1);
            int wx0 = tx0;
            int wx1 = tx0;
            if (upper <= h && lower > 0.0) {
                wx0 = std::clamp(static_cast<int>(std::ceil(dax - lower)),
                                 tx0, tx1);
                wx1 = std::clamp(static_cast<int>(std::floor(dax + lower)),
                                 wx0, tx1);
            }
            uint32_t* const row = reinterpret_cast<uint32_t*>(
                target_.data + static_cast<std::size_t>(yy) * target_.stride);
            for (int xx = tx0; xx < wx0; ++xx)
                stamp_pixel(row + xx, word,
                            coverage_of_triangle(xx, yy, dax, day, h));
            std::fill(row + wx0, row + wx1, word);
            for (int xx = wx1; xx < tx1; ++xx)
                stamp_pixel(row + xx, word,
                            coverage_of_triangle(xx, yy, dax, day, h));
        }
        grow_dirty(GuiRect{cx0, cy0, cx1 - cx0, cy1 - cy0});
    }
}

// THE ROUND BOX (the rule at the declaration, cool_edit_paint.h; the
// arithmetic coverage_of_round_box's, coverage_stamp.h).
void CoverageStampPass::round_box(double x0, double y0, double x1, double y1,
                                  const RoundBoxRadii& radii,
                                  StampTone tone) {
    if (x1 <= x0 || y1 <= y0) return;
    const RoundBoxRadii r = round_box_radii_held(radii, x1 - x0, y1 - y0);
    if (!direct_) {
        // CAIRO'S ROAD: the same shape as a path — its four sides and each
        // rounded corner's quarter arc — at cairo's default antialiasing.
        constexpr double kPi = 3.14159265358979323846;
        cairo_save(cr_);
        cairo_set_antialias(cr_, CAIRO_ANTIALIAS_DEFAULT);
        cairo_new_path(cr_);
        cairo_move_to(cr_, x0 + r.top_left, y0);
        cairo_line_to(cr_, x1 - r.top_right, y0);
        if (r.top_right > 0.0)
            cairo_arc(cr_, x1 - r.top_right, y0 + r.top_right, r.top_right,
                      -kPi / 2.0, 0.0);
        cairo_line_to(cr_, x1, y1 - r.bottom_right);
        if (r.bottom_right > 0.0)
            cairo_arc(cr_, x1 - r.bottom_right, y1 - r.bottom_right,
                      r.bottom_right, 0.0, kPi / 2.0);
        cairo_line_to(cr_, x0 + r.bottom_left, y1);
        if (r.bottom_left > 0.0)
            cairo_arc(cr_, x0 + r.bottom_left, y1 - r.bottom_left,
                      r.bottom_left, kPi / 2.0, kPi);
        cairo_line_to(cr_, x0, y0 + r.top_left);
        if (r.top_left > 0.0)
            cairo_arc(cr_, x0 + r.top_left, y0 + r.top_left, r.top_left, kPi,
                      1.5 * kPi);
        cairo_close_path(cr_);
        set_tone_source(tone);
        cairo_fill(cr_);
        cairo_restore(cr_);
        return;
    }
    // THE STAMP: the box in device px (the target's integral translation),
    // the cells it touches its floor through its ceiling, cut to each clip
    // box. ON EACH ROW, each side's corners whose squares the row's band
    // meets are found (a top corner's square holds the rows [y0, y0 + r), a
    // bottom one's [y1 − r, y1]), and the row splits into five runs:
    //   NOTHING — on a side whose one corner's square holds the whole row,
    //     the columns left (right) of where its arc meets the row's wider
    //     edge: their cells' part of the box is all cut away, coverage 0;
    //   THE ARC'S CELLS — the columns between where the arc meets the row's
    //     two edges (its reach at each edge, √(r² − v²)): coverage_of_round_box
    //     whole;
    //   THE RECT'S COLUMNS between the two sides' arcs: no notch part (the
    //     cell misses every corner's square, or lies inside the disc), the
    //     rect's product, taken as rect() takes it — the whole columns of a
    //     row covered whole by a store, the rest by the blend.
    // Where a side's corners do not reduce to one square holding the row
    // (the box's partial first or last row, a row two corners meet, a box
    // narrower than its two corners' arcs) the side's every column a corner
    // can reach takes coverage_of_round_box. So the arc's arithmetic is paid
    // on the few cells it crosses, and every pixel takes the coverage
    // coverage_of_round_box gives it, to its last-place roundings (a cell
    // the run's bounds place at 0 or at the rect's product is one the
    // closed form puts within a rounding of it, and the blend's rounding to
    // the byte takes the same bytes).
    const double dx0 = x0 + static_cast<double>(target_.dx);
    const double dx1 = x1 + static_cast<double>(target_.dx);
    const double dy0 = y0 + static_cast<double>(target_.dy);
    const double dy1 = y1 + static_cast<double>(target_.dy);
    const int bx0 = static_cast<int>(std::floor(dx0));
    const int bx1 = static_cast<int>(std::ceil(dx1));
    const int by0 = static_cast<int>(std::floor(dy0));
    const int by1 = static_cast<int>(std::ceil(dy1));
    const int fx0 = static_cast<int>(std::ceil(dx0));
    const int fx1 = static_cast<int>(std::floor(dx1));
    const uint32_t word = word_of(tone);
    // A corner's arc on one row, the row wholly inside its square: the
    // reaches √(r² − v²) at the row's edge nearer the disc's center (the
    // narrow one) and at the farther (the wide one), `v_near` and `v_far`
    // the two edges' distances from the center along y.
    const auto reaches = [](double v_near, double v_far, double rad,
                            double& narrow, double& wide) {
        narrow = coverage_detail::quarter_disc_reach(v_far, rad);
        wide   = coverage_detail::quarter_disc_reach(v_near, rad);
    };
    for (const GuiRect& c : target_.clip) {
        const int cx0 = std::max(bx0, c.x);
        const int cx1 = std::min(bx1, c.x + c.w);
        const int cy0 = std::max(by0, c.y);
        const int cy1 = std::min(by1, c.y + c.h);
        if (cx1 <= cx0 || cy1 <= cy0) continue;
        for (int yy = cy0; yy < cy1; ++yy) {
            const double top = static_cast<double>(yy);
            const double bot = top + 1.0;
            const bool tl = r.top_left > 0.0 && top < dy0 + r.top_left;
            const bool tr = r.top_right > 0.0 && top < dy0 + r.top_right;
            const bool br = r.bottom_right > 0.0 && bot > dy1 - r.bottom_right;
            const bool bl = r.bottom_left > 0.0 && bot > dy1 - r.bottom_left;
            // THE LEFT SIDE: [cx0, zero_end) nothing, [zero_end, lend) the
            // arc's cells.
            int zero_end = cx0;
            int lend     = cx0;
            if (tl && !bl && top >= dy0 && bot <= dy0 + r.top_left) {
                const double oy = dy0 + r.top_left;
                const double ox = dx0 + r.top_left;
                double narrow = 0.0, wide = 0.0;
                reaches(oy - bot, oy - top, r.top_left, narrow, wide);
                zero_end = std::clamp(static_cast<int>(std::floor(ox - wide)),
                                      cx0, cx1);
                lend = std::clamp(static_cast<int>(std::ceil(ox - narrow)),
                                  zero_end, cx1);
            } else if (bl && !tl && top >= dy1 - r.bottom_left &&
                       bot <= dy1) {
                const double oy = dy1 - r.bottom_left;
                const double ox = dx0 + r.bottom_left;
                double narrow = 0.0, wide = 0.0;
                reaches(top - oy, bot - oy, r.bottom_left, narrow, wide);
                zero_end = std::clamp(static_cast<int>(std::floor(ox - wide)),
                                      cx0, cx1);
                lend = std::clamp(static_cast<int>(std::ceil(ox - narrow)),
                                  zero_end, cx1);
            } else if (tl || bl) {
                const double left_r = std::max(tl ? r.top_left : 0.0,
                                               bl ? r.bottom_left : 0.0);
                lend = std::clamp(static_cast<int>(std::ceil(dx0 + left_r)),
                                  cx0, cx1);
            }
            // THE RIGHT SIDE: [rbeg, zero_start) the arc's cells,
            // [zero_start, cx1) nothing.
            int rbeg       = cx1;
            int zero_start = cx1;
            if (tr && !br && top >= dy0 && bot <= dy0 + r.top_right) {
                const double oy = dy0 + r.top_right;
                const double ox = dx1 - r.top_right;
                double narrow = 0.0, wide = 0.0;
                reaches(oy - bot, oy - top, r.top_right, narrow, wide);
                zero_start = std::clamp(
                    static_cast<int>(std::ceil(ox + wide)), cx0, cx1);
                rbeg = std::clamp(static_cast<int>(std::floor(ox + narrow)),
                                  cx0, zero_start);
            } else if (br && !tr && top >= dy1 - r.bottom_right &&
                       bot <= dy1) {
                const double oy = dy1 - r.bottom_right;
                const double ox = dx1 - r.bottom_right;
                double narrow = 0.0, wide = 0.0;
                reaches(top - oy, bot - oy, r.bottom_right, narrow, wide);
                zero_start = std::clamp(
                    static_cast<int>(std::ceil(ox + wide)), cx0, cx1);
                rbeg = std::clamp(static_cast<int>(std::floor(ox + narrow)),
                                  cx0, zero_start);
            } else if (tr || br) {
                const double right_r = std::max(tr ? r.top_right : 0.0,
                                                br ? r.bottom_right : 0.0);
                rbeg = std::clamp(static_cast<int>(std::floor(dx1 - right_r)),
                                  cx0, cx1);
            }
            // THE TWO SIDES' ARCS MEET (a box narrower than its corners'
            // reach on this row): the row is the closed form's whole.
            if (rbeg < lend) {
                zero_end   = cx0;
                lend       = cx1;
                rbeg       = cx1;
                zero_start = cx1;
            }
            uint32_t* const row = reinterpret_cast<uint32_t*>(
                target_.data + static_cast<std::size_t>(yy) * target_.stride);
            for (int xx = zero_end; xx < lend; ++xx)
                stamp_pixel(row + xx, word,
                            coverage_of_round_box(xx, yy, dx0, dy0, dx1, dy1,
                                                  r));
            // THE RECT'S COLUMNS [lend, rbeg): rect()'s row.
            const double ay = coverage_of_span(yy, dy0, dy1);
            if (ay >= 1.0) {
                const int wx0 = std::clamp(fx0, lend, rbeg);
                const int wx1 = std::clamp(fx1, wx0, rbeg);
                for (int xx = lend; xx < wx0; ++xx)
                    stamp_pixel(row + xx, word,
                                coverage_of_span(xx, dx0, dx1) * ay);
                std::fill(row + wx0, row + wx1, word);
                for (int xx = wx1; xx < rbeg; ++xx)
                    stamp_pixel(row + xx, word,
                                coverage_of_span(xx, dx0, dx1) * ay);
            } else {
                for (int xx = lend; xx < rbeg; ++xx)
                    stamp_pixel(row + xx, word,
                                coverage_of_span(xx, dx0, dx1) * ay);
            }
            for (int xx = rbeg; xx < zero_start; ++xx)
                stamp_pixel(row + xx, word,
                            coverage_of_round_box(xx, yy, dx0, dy0, dx1, dy1,
                                                  r));
        }
        grow_dirty(GuiRect{cx0, cy0, cx1 - cx0, cy1 - cy0});
    }
}

void CoverageStampPass::end() {
    if (dirty_any_)
        cairo_surface_mark_dirty_rectangle(target_.surface, dirty_.x, dirty_.y,
                                           dirty_.w, dirty_.h);
    dirty_any_ = false;
}

// THE RULER HEADS' TRIANGLE (the rule at the declaration, cool_edit_paint.h;
// the height render.h's head_triangle_h_exact_px): one triangle a pass.
void paint_head_triangle(cairo_t* cr, double x, double yb, StampTone fill) {
    CoverageStampPass pass;
    pass.begin(cr);
    pass.triangle(x, yb, head_triangle_h_exact_px(), fill);
    pass.end();
}
