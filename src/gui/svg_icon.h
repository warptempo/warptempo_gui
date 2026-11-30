#pragma once

// THE RENDERER (architect 2026-10-06: one renderer for every drawing) —
// the bundled SVG drawings (icons.h), parsed at launch and rasterised
// through RESVG (resvg's C API, Apache-2.0 OR MIT), built from one pinned
// source (deps/85_resvg.sh, CMakeLists.txt), scalable and antialiased. It
// renders drawings alone: the score viewer's page images are the platform's
// own decoder's (score_page_worker.h). This file is a thin wrapper: the
// parse (a bound drawing's under its color, 2026-11-02), the size, one
// render per (drawing, zoom), the channel order cairo wants. The one file
// that includes <resvg.h> is svg_icon.cpp.
//
// THE ERROR RULE: the launch refuses ONLY MALFORMED SVG — resvg's parse error
// (not well-formed XML, no root <svg>, no usable size) is the validation
// doctrine's class (1) at the load boundary, the first error only, hard fail
// naming the file (icons::load_set carries it to gui_main's one stderr line
// and no window). A construct resvg does not draw is SKIPPED SILENTLY, as
// SVG's own error handling prescribes, so the launch cannot vouch for a
// drawing's picture: a drawing is checked by eye when it is added.
// rasterise_zoom() cannot fail.
//
// THREADS: a parsed tree is immutable and a render writes only the caller's
// surface, so any thread may render any tree; the icons parse and render on
// the main thread alone (every draw is the painter's).
//
// GUI-ONLY, like icons.cpp: warptempo_cli never carries this TU nor resvg.

#include <cairo/cairo.h>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

struct resvg_render_tree;   // resvg.h's opaque tree

namespace svg_icon {

// One parsed SVG file. A value type: copies share the one immutable tree,
// which the last copy frees (resvg_tree_destroy). A re-raster at a new scale
// is one more render of the same tree, never a re-parse; a bound drawing
// under a new color is a new parse (usvg resolves `currentColor` while it
// builds the tree), icons.cpp holding one per (drawing, color).
struct Document {
    std::shared_ptr<resvg_render_tree> tree;
};

// Parse one file's whole bytes. THE ERROR ARM'S PRODUCER is a bundled file
// resvg refuses (a build defect, caught at launch): "not well-formed SVG
// (resvg error N)", N the library's own code; the caller prefixes the file.
// THE BOUND COLOR (architect 2026-11-02, icons.h's THE BOUND DRAWING): with
// `current_color` (0xRRGGBB, sRGB) the parse hands resvg the user stylesheet
// `svg { color: #RRGGBB; }`, so every `currentColor` in the file resolves to
// it — resvg's own road (resvg_options_set_stylesheet), the bytes untouched;
// with none, resvg's defaults (a `currentColor` resolving to black: the
// load's check parse, and every drawing that names its own inks).
std::expected<Document, std::string> parse(
    std::string_view bytes,
    std::optional<uint32_t> current_color = std::nullopt);

// The drawing at `zoom` device px per user unit, its origin on the surface's
// top-left, into a NEW ARGB32 surface the caller owns (cairo_surface_destroy)
// of the drawing's size times `zoom`, each side rounded up (resvg's own
// `--zoom`, the approved M5 mock's render), the antialiasing resvg's. EVERY
// GLYPH'S RASTER (icons.h's THE BOX), whose ink the caller crops.
// Cannot fail.
// THE PHASE (architect 2026-11-15, the no-grid arc; icons.h's draw_glyph):
// `dx`, `dy` in [0, 1) DEVICE PX move the whole drawing right and down by
// that fraction of a pixel — the render's own translation, so the drawing
// is RASTERIZED at the fraction, never resampled — and a non-zero one adds
// a column or a row to the surface for the ink it pushes out. THEY ARE
// resvg_transform's `e` AND `f`, WHICH ARE PIXMAP PX, APPLIED AFTER THE
// ZOOM: the C API hands (a, b, c, d, e, f) unchanged to
// tiny_skia::Transform::from_row(sx, ky, kx, sy, tx, ty) as the root
// transform (resvg 0.48.1, crates/c-api/lib.rs's to_tiny_skia and
// crates/resvg/src/lib.rs's render: "`transform` will be used as a root
// transform. Can be used to position SVG inside the `pixmap`"), and
// tiny-skia maps a point as x · sx + tx, y · sy + ty
// (tiny-skia-path's Transform::map_point) — a user point (x, y) lands on
// the pixmap at (zoom · x + e, zoom · y + f). AT (0, 0) THE CALL IS THE
// ONE WITH NO PHASE, argument for argument, so its bytes are that render's.
cairo_surface_t* rasterise_zoom(const Document& doc, double zoom,
                                double dx = 0.0, double dy = 0.0);

// THE DRAWING'S OWN MEASURES, in its user units (architect 2026-11-26, the
// icons at their exact scale; icons.h's THE BOX), read off the parsed tree,
// no render: `canvas_side` the canvas's larger side (resvg_get_image_size,
// the size rasterise_zoom scales), and `ink_bounds` THE INK, resvg's
// bounding box of everything the drawing paints, stroke included
// (resvg_get_image_bbox) — the exact geometric extent, which the bounds of
// the drawing's alpha approach as the zoom grows (a render's rim adds at
// most a pixel a side, and a cusp's sliver may paint nothing), to the
// tree's float precision. Nullopt for a drawing that paints nothing.
struct InkBounds {
    double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
};
double canvas_side(const Document& doc);
std::optional<InkBounds> ink_bounds(const Document& doc);

} // namespace svg_icon
