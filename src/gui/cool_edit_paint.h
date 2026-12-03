#pragma once

#include "coverage_stamp.h"   // RoundBoxRadii, the round box's corners
#include "materials.h"   // StampTone, a stamp's tone
#include "render.h"   // GuiRect, GuiColor, palette(), the program's accessors

#include <array>
#include <cairo/cairo.h>
#include <cstdint>
#include <optional>

// THE PROGRAM'S PAINTERS (architect 2026-10-09, "chrome means chrome, the
// program is Cool Edit"; program_spec.h's head): the ruler heads' triangle
// and the coverage stamp (the lane — its ground, the ruler's strip and the
// flags' strip — is painted by paint_ruler_row and the flag pass). The
// lengths are program_spec.h's and render.h's (each a rounded part); the
// colors the theme's color roles (the row of canvas_tones_from_scheme,
// gui_theme.h) — the flat look's tones (materials.h's THE WELL) and the
// palette's, every one read from palette(). THE PLAYHEAD'S OWN COLORS are
// the palette's `playhead_head` — the head in the ruler, the stem's role
// (architect 2026-11-21) — and `playhead_line` — the line's one static tone
// in the canvas (2026-11-21) — both colorOnSurface. A MARKER'S FLAG is a
// round box of the stamp (render.cpp's paint_cue_ink; render.h's A MARKER
// IS A FLAG).

// -- THE RULER HEADS' TRIANGLE -----------------------------------------------------

// THE PLAYHEAD HEAD'S AND THE HOVER LINE'S TRIANGLE, ONE DRAWING (architect
// 2026-11-14 night: "I think the chips should also go anti-aliased" — and,
// to the apex standing exactly on the line's center, "Agree on both."): A
// SMOOTH-EDGED DOWN-POINTING TRIANGLE AT EVERY POSITION, the landing's
// included, ITS APEX EXACTLY ON THE MARK'S EXACT x — the line's center. The
// geometry is render.h's ruler heads' block (head_triangle_h_exact_px), with
// H the triangle's height and yb THE BOTTOM EDGE of the row the apex stands
// on: apex (x, yb), height and half-base H, its sides at 45°, ALL OF IT THE
// FILL — NO OUTLINE (architect 2026-11-19: "I think I prefer the smaller
// version without the outline"). NO SHADOW (architect 2026-11-02, the flat
// look). The color is the `playhead_head` for the playhead's head and
// `hover_line` for the hover line's triangle (architect 2026-11-21), each
// its plain color, byte for byte.
// PAINTED THROUGH THE COVERAGE STAMP (CoverageStampPass::triangle, below):
// the triangle's exact coverage of each pixel (coverage_of_triangle,
// coverage_stamp.h), straight into the backbuffer, one triangle a pass.
// THE PAINTED EXTENT is [x − H, x + H]: for a mark on column `col` (x within
// half a px of it) the pixel columns [col − H − 1, col + H + 1) — render.h's
// head_paint_reach_px, every cull's and damage box's; the head's hit keeps
// its own extent (head_hit_left_px / head_hit_right_px).
void paint_head_triangle(cairo_t* cr, double x, double yb, StampTone fill);

// -- THE COVERAGE STAMP ---------------------------------------------------------

// THE LANES' COVERAGE STAMP (architect 2026-11-14: "the
// anti-aliasing I would like to commit to that as well, the full
// anti-aliasing"; "I would expect snapping nothing to integers and leaving
// them rounding to yield decent results"): the lanes' marks placed by time
// stand at their exact places (displayed_x_at, warp_frame_map_view.h), so
// their edges are REAL, and each is written STRAIGHT INTO THE CONTEXT'S
// TARGET under its clip boxes — every pixel the shape touches takes the
// shape's opaque word blended over the word it holds, at THE EXACT AREA of
// the pixel the shape covers (coverage_stamp.h owns every arithmetic: each
// shape's coverage and blend_word). A pixel covered whole takes the word
// itself, so a shape on whole edges writes what a whole-cell fill writes.
// NO CAIRO PATH PER MARK (architect 2026-11-14, "Agree to all decisions."):
// the lanes repaint on every gesture frame with marks by the hundred, and a
// path per mark is cairo's tessellation and span compositing per mark.
// A PIXEL COVERED WHOLE TAKES THE WORD BY A STORE, THE SAME BYTES AS THE
// BLEND'S (blend_word at a == 1 is the source word, its own identity), so
// the stamp fills each row's whole-covered run — a rect's interior columns,
// a triangle's between its two slanted edges, a round box's rows between
// its corner bands and its columns between its arcs — without the blend's
// arithmetic, and blends only the pixels an edge crosses; a pixel the shape
// does not reach is not touched (the blend at a == 0 is the target's word).
// WHAT A PASS READS ONCE (the same bytes by construction: each is a pure
// function of its input): A COLOR'S WORD, kept for the last sixteen colors
// the pass was handed — a lane's flags take a fill of three looks, so its
// hundreds of boxes convert a few colors once each; a hovered flag's mix
// (materials.h's StampTone) converts its tones once (architect 2026-11-20).
// THE PASS: begin() takes the direct target once
// (direct_pixel_target, render.h: the surface flushed, the clip's boxes
// copied — a clip region's boxes are disjoint, so no pixel is blended twice
// by one shape — the translation read), each shape grows one dirty box,
// end() marks it once. THE CALLER'S CONTRACT: between
// begin() and end() nothing changes the context's clip, matrix, operator or
// group, and no cairo drawing falls between the shapes (the pass's cairo
// road, where the target is refused, keeps its own save / restore).
// WHERE THE TARGET IS REFUSED every shape of the pass is filled through
// cairo as a path at cairo's default antialiasing — the same geometry at
// cairo's own coverage steps, NOT BYTE-IDENTICAL to the stamp on a pixel an
// edge crosses (identical on whole edges). The road's conditions are
// render.h's THE DIRECT ROAD.
// THE SHAPES: a rect with real edges (the struck label's bar,
// show_flag_label); the down-pointing 45° triangle (THE RULER HEADS'
// TRIANGLE above); and THE ROUND BOX, a box on real edges with a radius of
// its own at each corner (architect 2026-12-03: the ruler's stop dots,
// paint_ruler_row — render.h's kRulerDotU — and the markers' flags,
// paint_cue_ink, render.cpp).

// (A STAMP'S TONE, StampTone — an authored color or the mix of several as
// painted — is materials.h's.)

// THE INK OF A TONE OFF THE STAMP (architect 2026-11-20; materials.h's
// StampTone): the word
// StampTone's rule makes of `tone` — each color's word (color_word),
// weighed, rounded once — and the context's source set to it: a plain tone
// through the palette's chokepoint as ever (set_palette_source, byte for
// byte every unmixed print), a mix as its word's own bytes. The text road masks the source with its coverage
// (text_raster.h), so a mixed print costs nothing more than a plain one.
uint32_t stamp_tone_word(const StampTone& tone);
void set_stamp_tone_source(cairo_t* cr, const StampTone& tone);

class CoverageStampPass {
public:
    void begin(cairo_t* cr);
    // THE RECT [x0, x1] x [y0, y1], real edges in the context's user space,
    // in `tone` (an authored color, the word color_word makes of it, or
    // several colors' as-painted mix, StampTone): nothing where x1 <= x0 or
    // y1 <= y0.
    void rect(double x0, double y0, double x1, double y1, StampTone tone);
    // THE DOWN-POINTING 45° TRIANGLE of apex (ax, ay) and height `h` in the
    // context's user space (coverage_of_triangle's shape, coverage_stamp.h),
    // in `tone`: nothing where h <= 0.
    void triangle(double ax, double ay, double h, StampTone tone);
    // THE ROUND BOX [x0, x1] x [y0, y1], real edges in the context's user
    // space, each corner rounded by its own radius in `radii` (device px;
    // 0 a square corner), each held to half the box's shorter side
    // (round_box_radii_held, coverage_stamp.h), in `tone`: each pixel at
    // the exact area the shape covers (coverage_of_round_box, its closed form
    // and proof there), nothing where x1 <= x0 or y1 <= y0. FOR A LOAD OF
    // HUNDREDS A FRAME: a row between the corner bands is a rect's row (its
    // whole columns by a store), and on a band's row only the columns a
    // corner's square spans ask the closed form — the arc's arithmetic
    // itself only on a pixel the arc crosses (corner_notch_area's two
    // early answers) — while the columns between the two corners' squares
    // are the rect's again. Every road gives the bytes
    // coverage_of_round_box gives.
    void round_box(double x0, double y0, double x1, double y1,
                   const RoundBoxRadii& radii, StampTone tone);
    void end();

private:
    void grow_dirty(const GuiRect& box);
    // The color's word (color_word), from the pass's kept colors.
    uint32_t word_of(GuiColor color);
    // A tone's word (StampTone's rule): its color's, or its colors' words'
    // weighed per-channel mix.
    uint32_t word_of(const StampTone& tone);
    // The cairo road's source for a tone: the color through
    // set_palette_source, or the mixed word's own bytes.
    void set_tone_source(const StampTone& tone);
    cairo_t*          cr_        = nullptr;
    DirectPixelTarget target_{};
    bool              direct_    = false;
    GuiRect           dirty_{};
    bool              dirty_any_ = false;
    // The kept colors and their words, the oldest replaced first.
    struct KeptWord {
        bool     set = false;
        GuiColor color{};
        uint32_t word = 0;
    };
    static constexpr int kKeptWords = 16;
    KeptWord          kept_[kKeptWords]{};
    int               kept_next_ = 0;
};
