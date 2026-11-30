#include "svg_icon.h"

#include <resvg.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace svg_icon {
namespace {

// resvg writes RGBA8888 premultiplied, byte by byte; cairo's ARGB32 is one
// native-endian 32-bit word per pixel, premultiplied too. Same values,
// another order: each of the n pixels at `data` is reread as bytes and
// rewritten as the word, in place.
void rgba_bytes_to_argb_words(unsigned char* data, int n) {
    for (int i = 0; i < n; ++i) {
        unsigned char* p = data + 4 * i;
        const uint32_t word = (static_cast<uint32_t>(p[3]) << 24) |
                              (static_cast<uint32_t>(p[0]) << 16) |
                              (static_cast<uint32_t>(p[1]) << 8) |
                              static_cast<uint32_t>(p[2]);
        std::memcpy(p, &word, sizeof word);
    }
}

} // namespace

std::expected<Document, std::string> parse(
        std::string_view bytes, std::optional<uint32_t> current_color) {
    // The options are resvg's defaults (96 dpi, no resources directory: a
    // bundled drawing references no file; no font database, the build has no
    // text), made per parse and freed with it: nothing global outlives a
    // load — plus, for a bound parse, the one-rule stylesheet that sets the
    // root's `color` (the declaration). resvg copies the string.
    resvg_options* options = resvg_options_create();
    if (current_color) {
        char sheet[32];
        std::snprintf(sheet, sizeof sheet, "svg { color: #%06X; }",
                      static_cast<unsigned>(*current_color & 0xFFFFFFu));
        resvg_options_set_stylesheet(options, sheet);
    }
    resvg_render_tree* tree = nullptr;
    const int32_t code = resvg_parse_tree_from_data(
        bytes.data(), bytes.size(), options, &tree);
    resvg_options_destroy(options);
    // ONLY RESVG_OK IS COMPARED. resvg 0.48.1's hand-written resvg.h is out
    // of step with the library's own enum (lib.rs has SVGZ_UNSUPPORTED at 2,
    // the header lacks it), so every header name from 2 up is one below the
    // code the library returns (the header's RESVG_ERROR_PARSING_FAILED = 6
    // is really INVALID_SIZE; a real parse failure returns 7, which the
    // header does not name). The line prints the library's number.
    if (code != RESVG_OK)
        return std::unexpected("not well-formed SVG (resvg error " +
                               std::to_string(code) + ")");
    return Document{
        std::shared_ptr<resvg_render_tree>(tree, resvg_tree_destroy)};
}

cairo_surface_t* rasterise_zoom(const Document& doc, double zoom, double dx,
                                double dy) {
    const resvg_size size = resvg_get_image_size(doc.tree.get());
    // The drawing's size at the zoom, each side rounded up, and one column
    // or row more where a phase pushes the ink past it (the declaration).
    const int w = std::max(1, static_cast<int>(std::ceil(size.width * zoom))) +
                  (dx > 0.0 ? 1 : 0);
    const int h = std::max(1, static_cast<int>(std::ceil(size.height * zoom))) +
                  (dy > 0.0 ? 1 : 0);
    // A new image surface is cleared to transparent, which resvg's render
    // composites onto. Its stride is exactly 4 * w: cairo aligns ARGB32 rows
    // to 4 bytes, and resvg's pixmap is packed rows of 4 bytes.
    cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    assert(cairo_image_surface_get_stride(s) == 4 * w);
    cairo_surface_flush(s);
    unsigned char* data = cairo_image_surface_get_data(s);
    // (a, b, c, d, e, f): the zoom, then the phase in pixmap px (the
    // declaration's THE PHASE).
    const resvg_transform at{static_cast<float>(zoom), 0.0f, 0.0f,
                             static_cast<float>(zoom),
                             static_cast<float>(dx), static_cast<float>(dy)};
    resvg_render(doc.tree.get(), at, static_cast<uint32_t>(w),
                 static_cast<uint32_t>(h), reinterpret_cast<char*>(data));
    rgba_bytes_to_argb_words(data, w * h);
    cairo_surface_mark_dirty(s);
    return s;
}

double canvas_side(const Document& doc) {
    const resvg_size size = resvg_get_image_size(doc.tree.get());
    return std::max(static_cast<double>(size.width),
                    static_cast<double>(size.height));
}

std::optional<InkBounds> ink_bounds(const Document& doc) {
    resvg_rect r{};
    if (!resvg_get_image_bbox(doc.tree.get(), &r)) return std::nullopt;
    return InkBounds{r.x, r.y, r.width, r.height};
}

} // namespace svg_icon
