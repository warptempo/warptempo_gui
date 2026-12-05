#pragma once

#include "coverage_stamp.h"   // RoundBoxRadii, the round box's corners
#include "materials.h"   // StampTone, a stamp's tone
#include "render.h"   // GuiRect, GuiColor, palette(), the program's accessors

#include <array>
#include <cairo/cairo.h>
#include <cstdint>
#include <optional>

// THE PROGRAM'S PAINTERS (architect 2026-10-09, "chrome means chrome, the
// program is Cool Edit"; program_spec.h's head): the coverage stamp (the
// lane — its ground, the ruler's strip, the playhead's bar and the flags'
// strip — is painted by paint_ruler_row and the flag pass). The
// lengths are program_spec.h's and render.h's (each a rounded part); the
// colors the theme's color roles (the row of canvas_tones_from_scheme,
// gui_theme.h) — the flat look's tones (materials.h's THE WELL) and the
// palette's, every one read from palette(). THE PLAYHEAD'S OWN COLORS are
// the palette's `playhead_handle` — the bar in the lane (architect
// 2026-12-03) — and `playhead_line` — the line's one static tone in the
// canvas (2026-11-21) — both colorOnSurface. A MARKER'S FLAG and THE
// PLAYHEAD'S BAR are round boxes of the stamp (render.cpp's paint_cue_ink,
// paint_ruler_row; render.h's A MARKER IS A FLAG and THE PLAYHEAD IS THE
// SLIDER'S HANDLE).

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
// a round box's rows between
// its corner bands and its columns between its arcs — without the blend's
// arithmetic, and blends only the pixels an edge crosses; a pixel the shape
// does not reach is not touched (the blend at a == 0 is the target's word).
// WHAT A PASS READS ONCE (the same bytes by construction: each is a pure
// function of its input): A COLOR'S WORD, kept for the last sixteen colors
// the pass was handed — a lane's flags take a fill of four looks, so its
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
// show_flag_label); and THE ROUND BOX, a box on real edges with a radius of
// its own at each corner (architect 2026-12-03: the ruler's stop dots and
// the playhead's and the hover's bars, paint_ruler_row — render.h's
// kRulerDotU and THE PLAYHEAD IS THE SLIDER'S HANDLE — and the markers'
// flags, paint_cue_ink, render.cpp), opaque, or a layer at a percent (the
// hover's bar, architect 2026-12-05: round_box's LAYER), whose every pixel
// is a blend and none a store.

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
    // A LAYER, `percent` under 100 (architect 2026-12-05, the hover's bar,
    // GuiPaintHandler::paint_ruler_row: Material's hover state layer over
    // what stands in the lane): every pixel takes blend_word at its coverage
    // times percent / 100, the pixels covered whole included, so the box is
    // the tone at that opacity over the pixel it holds — on a pixel covered
    // whole THE CANVAS'S TINT'S OWN EQUATION (kListFragmentShader's tint
    // arm, gl_canvas.cpp: G · (1 − a) + word · a, a = percent / 100), ONE
    // EQUATION ON TWO ROADS, NOT ONE BYTE: here rounded once from doubles,
    // there by the GPU's blend unit's own steps (measured on the tablet
    // 2026-12-05, the baseline's ground 141218 under CAC4D0 at 8 %: the lane
    // (35, 32, 39), the exact equation rounded once; the waveform
    // (34, 33, 39), the premultiplied source and the alpha taken as bytes,
    // one byte step apart in two channels). The stamp keeps the exact
    // equation and is bent to no GPU's rounding. AT 100, the default, every product is the
    // coverage itself and a whole-covered run is the store: an opaque box's
    // bytes are as they stand.
    void round_box(double x0, double y0, double x1, double y1,
                   const RoundBoxRadii& radii, StampTone tone,
                   int percent = 100);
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
