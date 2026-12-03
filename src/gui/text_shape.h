#pragma once

// THE ONE PROPORTIONAL-TEXT SHAPING CHOKEPOINT for the whole GUI.
//
// Every text surface that goes proportional measures AND paints through the
// same ShapedRun: `shape_text_run` produces it, `width_px` is the measurement,
// `show_shaped_run` paints exactly those glyphs at exactly those offsets. That
// single-run rule is the whole point — width, truncation and hit
// geometry are computed from the same positions the pixels come from, so they
// cannot disagree. With a proportional face only a real shaping pass carries
// that property, since kerning, GPOS mark placement and ligature
// substitution all change the advance sum in ways no per-character sum
// reproduces.
//
// A RUN IS LAID OUT ON A GuiFont, the face owner's face (gui_font.h), and the
// run carries it, so show_shaped_run paints with exactly the face that
// measured it — no caller can hand the painter a different one. ONE ROAD
// (architect 2026-10-06): the whole run shaped by HarfBuzz on the face's
// scaled font (gui_outline_scaled_font: the system's file for the use at
// the use's variation coordinates, outlines only), on that font's OWN
// FreeType face (hb-ft), THE FACE'S OWN GSUB / GPOS under the platform's
// feature list for the role (THE FEATURES below), its own advances with THE
// ROLE'S LETTER SPACING between the clusters (THE LETTER SPACING below) —
// and painted through THE RASTER ROAD on the same scaled font
// (text_raster.h, architect 2026-11-15, the no-grid arc): every glyph at
// its EXACT place, to a 64th of a px on both axes, the pen and the baseline
// taken as the caller hands them — a glyph whose own place is whole is the
// glyph cairo_show_glyphs would put down, and a glyph inside a run stands
// on its own fraction (the sum of the advances before it). The run is
// seated on a baseline the caller hands in, which its seat derived from the
// face's recorded vertical metrics (gui_font.h).
//
// PRECONDITIONS (stated, not guarded — no error arm without a producer):
//   - the faces are installed (gui_font_install_system, before the first
//     paint).
//   - `utf8` is well-formed UTF-8. Free-text fields and the editors carry real
//     UTF-8 (architect 2026-08-02); it arrives already filtered
//     (text_editor::replace_selection is the one incoming boundary) or
//     verbatim from a hand-edited file. A malformed byte lays out as U+FFFD's
//     glyph for that one byte; HarfBuzz consumes arbitrary bytes safely.
//   - NO FALLBACK FACE. The use's face is the one file the system's matcher
//     answered for a Latin text (gui_font_system.cpp's THE ASK); a
//     codepoint that file does not cover shapes to its .notdef and paints
//     as the face's missing glyph — accepted, in the same class as the
//     no-bidi exclusion below.
//   - The current cairo PATH is preserved by show_shaped_run: the raster
//     road composites a mask and neither reads nor touches it.
//   - The context's matrix is a pure translation (text_raster.h's THE
//     CONTEXT; every product context's).
//
// Runs are single-direction LTR horizontal only: y advances are not modelled,
// and a run's pen walks x alone.

#include "gui_font.h"

#include <cairo/cairo.h>

#include <memory>
#include <string_view>
#include <vector>

namespace text_shape {

// One positioned glyph of a shaped run, in pixels, relative to the run's pen
// position. `glyph_index` is the face's GLYPH ID (post-substitution), never a
// character codepoint.
//
// `cluster` is HarfBuzz's own cluster value: the BYTE INDEX into the shaped
// utf8 where this glyph's cluster begins. It is what makes a shaped run
// addressable BY BYTE — which an editor needs and a label does not — and it is
// monotone non-decreasing across an LTR run. Several glyphs may share a cluster
// (a decomposed character) and one glyph may cover several bytes (a ligature or
// a multibyte character). THE CLUSTERS ARE WHAT THE LETTER SPACING STANDS
// BETWEEN (below).
struct ShapedGlyph {
    unsigned glyph_index = 0;
    unsigned cluster     = 0;
    double   x_offset_px = 0.0;
    double   y_offset_px = 0.0;  // harfbuzz sense: up-positive
    double   x_advance_px = 0.0;
};

// A shaped run, the font it was laid out on, and its measurement. `width_px`
// is the sum of the x advances — THE width of this text in this font, and the
// only width any caller should use for it.
struct ShapedRun {
    GuiFont                  font;
    std::vector<ShapedGlyph> glyphs;
    double                   width_px = 0.0;
};

// THE LETTER SPACING — THE ROLE'S, LAID AS THE PLATFORM LAYS A LINE OF TEXT
// (architect 2026-11-29, stock; gui_tracking_px, gui_font.h, the amount).
// Android's shaper gives every cluster HALF the letter space on each side
// (minikin's LayoutPiece, libs/minikin/LayoutCore.cpp: the run's first
// cluster takes a half before it, each cluster boundary a half on the
// cluster before and a half on the one after — one whole space between two
// clusters — and the last cluster a half after it), and a line of stock
// text then TAKES THE TWO OUTER HALVES BACK at the line's left and right
// edges (minikin's Layout.cpp, adjustGlyphLetterSpacingEdge and
// adjustAdvanceLetterSpacingEdge under RunFlag::LEFT_EDGE / RIGHT_EDGE,
// which android.text.TextLine.calculateRunFlag sets on a line's outer
// runs; AOSP android-15.0.0_r1 and android-16.0.0_r1, read 2026-11-30). A
// run here is a line of its own, so: ONE LETTER SPACE BETWEEN EVERY TWO
// CLUSTERS AND NONE AT THE RUN'S ENDS — the space is added to the advance
// of the last glyph of every cluster but the run's last, the first glyph
// stands at the pen, and the run's width ends where its last glyph's own
// advance ends. SO THE CONTRACT HOLDS AS STATED: `width_px` is the sum of
// the x advances, the spaces between the clusters inside it. A SCRIPT THE
// PLATFORM NEVER SPACES TAKES NONE: the cursive and conjoining scripts of
// minikin's isLetterSpacingCapableScript (LetterSpacingUtils.h), read off
// the run's guessed script. (The platform also exempts control characters;
// the canvas's two texts, the ruler's digits and the markers' labels, hold
// none.)
//
// THE FEATURES — THE PLATFORM'S LIST FOR A TEXT OF THE ROLE, AND NOTHING OF
// THIS TREE'S OWN (architect 2026-11-29, stock: the shaping is the face's
// own): HarfBuzz's default features on the whole run, under the three
// entries Android's shaper passes (minikin's cleanAndAddDefaultFontFeatures,
// libs/minikin/FontFeatureUtils.cpp): `liga` AND `clig` OFF WHERE THE
// LETTER SPACING EXCEEDS 0.03 EM — CSS Text's rule, which minikin cites,
// that optional ligatures are not formed across a non-zero letter space;
// both roles' spacings exceed it — and `chws` ON, the platform's default
// for every text. The face's kerning is on everywhere, between digits
// included: the digits are whatever the system's face draws, their
// advances its own.
//
// Lay `utf8` out on `font`: HarfBuzz on its face (LTR, script and language
// guessed from the text, the features and the letter spacing above). An
// empty string shapes to an empty run of width 0.
ShapedRun shape_text_run(const GuiFont& font, std::string_view utf8);

// A SHARED HANDLE on one memoized run (memoized_run below): its holders read
// the memo's own run, never a copy of its glyphs, and the run is const behind
// the handle, so no holder can change what another reads.
using SharedRun = std::shared_ptr<const ShapedRun>;

// THE LABEL RUNS' SHAPING MEMO (2026-10-13, a cost cut that paints the same
// pixels), ONE BOUNDED MAP FOR BOTH USES: THE CUE LABELS on the Label face
// (render.cpp: the cue passes and the cell measurer, measure_iter_cells — the
// tablet's profile of a pinch put 3.5 % of all CPU on shaping the visible
// labels at every flag-cache rebuild) and THE RULER'S TIMESTAMPS on the Small
// face (paint_handler.cpp's paint_ruler_row, whose majors re-shaped the same
// strings at every repaint a pan's damage reached the ruler). A run is a pure
// function of its font and its text — HarfBuzz on the face's own scaled font,
// the features and the letter spacing the face's role's (above, gui_font.h),
// and a GuiFont is its face and its percent alone (gui_font.h; the em is the
// face's, fixed at the install) — so a run is looked up here by the font's
// two fields and the
// text's bytes, and only a text not yet seen under that key is shaped.
// IDENTITY RESTS ON THAT PREMISE: a hit returns
// the very run shape_text_run returned for the same font and bytes, so the
// caller's show_shaped_run puts down the same glyphs at the same offsets as a
// fresh shape would. THE ANSWER IS A HANDLE (SharedRun), so a hit hands out
// the run without copying its glyph vector — into a cue layout and again into
// each segment, hundreds of labels a rebuild. Keyed in this file because the
// premise is the chokepoint's own and every use already shapes through it.
// THE BOUNDING CLEAR (4096 entries, all at once) IS HARMLESS TO A HOLDER: it
// drops the memo's references alone, and a run a caller still holds lives on
// by ownership until its last handle goes. GUI THREAD ONLY, as the scaled
// font every shape runs on is (gui_outline_scaled_font): every caller paints
// the flag cache or the ruler on it, and the handles never leave that
// thread.
SharedRun memoized_run(const GuiFont& font, std::string_view utf8);

// Paint `run` with its baseline origin at EXACTLY (x, y) in cairo's current
// source, on the run's own font, under the context's clip: no rounding of
// the pen or of the baseline here or below it (text_raster.h — the ink
// stands where x and y say, to a 64th of a px, and no row or column of it
// is cut at a fraction). Cairo state and the current path are not modified.
// The placement goes through one reused per-thread buffer (text_shape.cpp,
// 2026-10-13), so a paint allocates nothing once that buffer has grown.
// GUI THREAD ONLY — THE THREAD CONTRACT of every paint in this file
// (show_shaped_run, show_shaped_run_prefix; the memo's too, above): the
// raster road's tables are unlocked statics (text_raster.h's THE THREAD
// CONTRACT, which lists the callers and the threads that never reach it).
void show_shaped_run(cairo_t* cr, const ShapedRun& run, double x, double y);

// THE ELLIPSIS CUT (architect 2026-12-03, a crowded flag's label shortens
// with the truncation marker, render.cpp's lay_flag_label): THE LONGEST
// PREFIX OF `run` THAT SPLITS NO CLUSTER and whose ADVANCE — the sum of its
// glyphs' x advances, the letter space after its last cluster included (THE
// LETTER SPACING above: one space between that cluster and what follows it
// in the line, the marker) — is at most `max_px`: its glyph count, 0 where
// not one cluster fits, and that advance. Advances are not negative, so the
// prefixes' advances grow with them and the walk stops at the first that
// does not fit.
struct RunPrefix {
    std::size_t glyphs     = 0;
    double      advance_px = 0.0;
};
RunPrefix fitting_prefix(const ShapedRun& run, double max_px);

// PAINT THE FIRST `glyphs` GLYPHS OF `run` AT EXACTLY (x, y), as
// show_shaped_run paints the whole (the cut's text, render.cpp's
// show_flag_label); every glyph where `glyphs` is the run's count.
void show_shaped_run_prefix(cairo_t* cr, const ShapedRun& run,
                            std::size_t glyphs, double x, double y);

} // namespace text_shape
