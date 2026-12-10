#include "canvas_sink.h"

#include <cassert>
#include <cmath>
#include <cstddef>

// The canvas sink (the rule, the invariant and what each record writes are
// at canvas_sink.h's head).

GuiCanvasDrawList& gui_canvas_frame() {
    static GuiCanvasDrawList frame;
    return frame;
}

// -- THE SINK ----------------------------------------------------------------

// THE COLUMNS ARE NOT CLEARED HERE (2026-10-14): they belong to the plate's
// revision, not to the rebuild (plate, below).
// THE GROW IS STAMPED AT EVERY REBUILD (GuiCanvasDrawList::plate_grow):
// the grow drawn's seat (written once, at the launch), in subcells, whether
// or not a plate follows — the GL canvas compares it with its program's at
// every list draw, so a list without a plate must carry the same number as
// one with.
// THE CORE IS STAMPED BY THE PLATE ALONE (GuiCanvasDrawList::plate_core):
// false at every rebuild, the plate's own flag where a plate follows, so a
// list with no plate draws with the list program.
// THE SCRIM IS CLEARED AT EVERY REBUILD (GuiCanvasDrawList::scrim): a list
// carries one only where its frame's scrim pass wrote it (scrim, below).
GuiCanvasSink::GuiCanvasSink(GuiCanvasDrawList& list) : list_(list) {
    list_.prims.clear();
    ++list_.generation;
    list_.plate_grow = waveform_grow_quarters();
    list_.plate_core = false;
    list_.scrim = GuiCanvasDrawList::Scrim{};
}

void GuiCanvasSink::rects(std::span<const GuiRect> rs, GuiColor color) {
    const uint32_t word = argb32_opaque_word(color);
    for (const GuiRect& r : rs) {
        if (r.w <= 0 || r.h <= 0) continue;
        GuiCanvasPrimitive p;
        p.kind = GuiCanvasKind::Rect;
        p.r    = r;
        p.word = word;
        list_.prims.push_back(p);
    }
}

// THE TINT'S RECORD (architect 2026-11-12, the sweep highlight; its real
// edges architect 2026-11-14): the word the rects' own for the
// color, the alpha the whole percent the list shader divides by 100
// (kListFragmentShader's tint arm) — the sweep highlight's press
// state-layer percent (the row's sweep_highlight_percent, gui_theme.h), the
// lead-in band's, the hover line's hover state-layer percent (the row's
// hover_line_percent), and 100 for a solid line — over THE REAL RECT [x0, x1) x [y0, y1) in surface px. THE RECORD'S
// CELLS are the cells the real rect touches, r = its floor through its
// ceiling, and ITS EDGES ride as floats FROM r's CORNER — the near two in
// [0, 1), the far two at most the rect's own size, so a float holds each
// far finer than a level of coverage wherever the rect stands on the
// surface:
//     r.x = floor(x0), r.y = floor(y0), r.w = ceil(x1) − r.x,
//     r.h = ceil(y1) − r.y;
//     edges = {x0 − r.x, y0 − r.y, x1 − r.x, y1 − r.y}, each cast once.
// The shader takes each cell's coverage from them (its arm owns that
// arithmetic). WHOLE EDGES GIVE {0, 0, w, h}, every cell's coverage exactly
// 1: the percent alone on every cell, and at 100 percent the word itself,
// an opaque rect's bytes. Nothing for an empty rect. (Its callers pass 100,
// the press's percent, the text highlight's and the hover's, each a whole
// percent in [1, 100], so no percent outside it has a producer.)
void GuiCanvasSink::blended_rect(double x0, double y0, double x1, double y1,
                                 GuiColor toward, int percent) {
    if (x1 <= x0 || y1 <= y0) return;
    GuiCanvasPrimitive p;
    p.kind  = GuiCanvasKind::Tint;
    p.r.x   = static_cast<int>(std::floor(x0));
    p.r.y   = static_cast<int>(std::floor(y0));
    p.r.w   = static_cast<int>(std::ceil(x1)) - p.r.x;
    p.r.h   = static_cast<int>(std::ceil(y1)) - p.r.y;
    p.word  = argb32_opaque_word(toward);
    p.word2 = static_cast<uint32_t>(percent);
    p.edges[0] = static_cast<float>(x0 - static_cast<double>(p.r.x));
    p.edges[1] = static_cast<float>(y0 - static_cast<double>(p.r.y));
    p.edges[2] = static_cast<float>(x1 - static_cast<double>(p.r.x));
    p.edges[3] = static_cast<float>(y1 - static_cast<double>(p.r.y));
    list_.prims.push_back(p);
}

// THE PLATE'S RECORDS: one per STORED band (GuiPlateColumns::Band: the
// bands whose bounds are whole; the plate is transparent elsewhere), each
// THE BAND'S DEVICE-PX RECT — the plate's own width (GuiPlateColumns::width)
// from the area's left edge, the band's rows off the area's origin — at the
// plate's own size, so a plate published at a stale size is drawn at that
// size, the scissor (inside the area) cutting what overhangs.
// THE RECORD'S BARS ARE NOT ITS DEVICE COLUMNS (architect 2026-11-14;
// render.h's THE PLATE'S BARS): it carries the count of the band's row
// of bars and the plate's draw transform — the centre of the row's first
// bar and the bars' pitch, in device px from the rect's left edge, the
// plate's doubles handed on as the floats the shader takes — and THE
// WEIGHT as the plate holds it (architect 2026-11-14;
// GuiPlateColumns::bar_weight): 1 for that uniform row alone, under 1 for
// THE FADE BAND (architect 2026-11-15, the two-picture blend), where
// the record also carries the band's FINE ROW — its count, its offset and
// its own transform, each float its own double's rounding (fine_x0 and
// fine_pitch, never derived from the main row's floats) — its bars appended
// right after the band's main bars.
// THE BOUNDS ARE COPIED ONCE PER REVISION (2026-10-14; GuiCanvasDrawList's
// plate payload): a plate whose revision the list already holds keeps the
// held copy — the same bands' bounds, since the live slot changes only at a
// publication and every publication takes a new revision — and each row's
// offset into it is the running sum of the stored rows' bar counts, in
// list order (a band's main row, then in the fade band its fine row),
// either way, the offsets the copy made.
// UNDER THE MAP'S BLEND (architect 2026-12-07; GuiPlateColumns::pieces,
// render.h's THE PLATE'S BARS UNDER THE MAP'S BLEND) THE RECORDS ARE THE
// PIECES': for each stored band its rung rows are copied, in their order,
// and each piece writes one record — its rect the band's rows over the
// piece's own device columns, its main row the whole row of its main
// rung's run and in the fade band its fine row the whole row of its fine
// rung's run, each row's
// transform the piece's line at the row's first bar's centre from the
// record's left edge and the rung's width times the line's slope, its
// weight the piece's. The records of a run of pieces on one rung read one
// row (the GL canvas sends a row once, upload_list).
void GuiCanvasSink::plate(const GuiRect& area, const GuiPlateColumns& columns,
                          WaveformPlateInks inks) {
    if (!columns.rendered) return;
    assert(columns.revision != 0);
    list_.plate_core = columns.core;
    const bool copy = columns.revision != list_.plate_revision;
    if (copy) list_.columns.clear();
    const uint32_t ink     = argb32_opaque_word(hex(inks.ink_rgb));
    const uint32_t core    = argb32_opaque_word(hex(inks.core_rgb));
    const bool     in_band = columns.bar_weight != 1.0f;
    std::size_t offset = 0;
    if (!columns.pieces.empty()) {
        for (const GuiPlateColumns::Band& b : columns.band) {
            if (!b.stored) continue;
            assert(b.rung_rows.size() == columns.rungs.size());
            const int y_lo = b.rung_rows.front().y_lo;
            const int h    = b.rung_rows.front().y_hi - y_lo;
            if (h <= 0) continue;
            std::vector<std::size_t> at(columns.rungs.size());
            for (std::size_t i = 0; i < columns.rungs.size(); ++i) {
                const WaveformBandColumns& row = b.rung_rows[i];
                assert(static_cast<int>(row.cols.size()) ==
                           columns.rungs[i].n &&
                       row.y_lo == y_lo);
                at[i] = offset;
                if (copy)
                    list_.columns.insert(list_.columns.end(), row.cols.begin(),
                                         row.cols.end());
                offset += row.cols.size();
            }
            // A row's transform under a piece's line, from the record's left
            // edge: the row's first bar's centre and the bars' pitch.
            const auto transform = [&](const GuiPlateColumns::Piece& p,
                                       const GuiPlateColumns::Rung& r,
                                       float& x0, float& pitch) {
                const double centre =
                    (static_cast<double>(r.k_first) + 0.5) * r.b;
                x0    = static_cast<float>(p.x_at + (centre - p.t_at) * p.m -
                                           static_cast<double>(p.x_lo));
                pitch = static_cast<float>(r.b * p.m);
            };
            for (const GuiPlateColumns::Piece& pc : columns.pieces) {
                const GuiPlateColumns::Rung& mr =
                    columns.rungs[static_cast<std::size_t>(pc.main)];
                GuiCanvasPrimitive p;
                p.kind   = GuiCanvasKind::Plate;
                p.r      = GuiRect{area.x + pc.x_lo, area.y + y_lo,
                                   pc.x_hi - pc.x_lo, h};
                p.period = static_cast<int>(at[static_cast<std::size_t>(pc.main)]);
                p.origin = area.y;
                p.word   = ink;
                p.word2  = columns.core ? core : 0;
                p.bars   = mr.n;
                transform(pc, mr, p.bars_x0, p.bars_pitch);
                p.bars_weight = pc.weight;
                if (pc.fine >= 0) {
                    const GuiPlateColumns::Rung& fr =
                        columns.rungs[static_cast<std::size_t>(pc.fine)];
                    p.period2 = static_cast<int>(
                        at[static_cast<std::size_t>(pc.fine)]);
                    p.bars2   = fr.n;
                    transform(pc, fr, p.bars2_x0, p.bars2_pitch);
                }
                list_.prims.push_back(p);
            }
        }
        assert(offset == list_.columns.size());
        list_.plate_revision = columns.revision;
        return;
    }
    for (const GuiPlateColumns::Band& b : columns.band) {
        if (!b.stored) continue;
        const WaveformBandColumns& c = b.columns;
        const WaveformBandColumns& f = b.fine;
        const int n = c.col_hi - c.col_lo;
        const int h = c.y_hi - c.y_lo;
        const int nf = in_band ? f.col_hi - f.col_lo : 0;
        if (n <= 0 || h <= 0 || columns.width <= 0) continue;
        assert(static_cast<int>(c.cols.size()) == n);
        assert(!in_band || (nf > 0 && static_cast<int>(f.cols.size()) == nf &&
                            f.y_lo == c.y_lo && f.y_hi == c.y_hi));
        GuiCanvasPrimitive p;
        p.kind   = GuiCanvasKind::Plate;
        p.r      = GuiRect{area.x, area.y + c.y_lo, columns.width, h};
        p.period = static_cast<int>(offset);
        p.origin = area.y;
        p.word   = ink;
        // The core's word where the plate has a core (the core program reads
        // it), 0 where it has none, the list program's plate reading no
        // second word.
        p.word2  = columns.core ? core : 0;
        // The row's first bar is the plate's stored bar col_lo (0 for a
        // stored band, which is whole), so its centre stands col_lo bars
        // past the plate's first (the fine row's on its own transform,
        // likewise).
        p.bars       = n;
        p.bars_x0    = static_cast<float>(
            columns.bar_x0 + static_cast<double>(c.col_lo) * columns.bar_pitch);
        p.bars_pitch = static_cast<float>(columns.bar_pitch);
        p.bars_weight = columns.bar_weight;
        if (in_band) {
            p.period2     = static_cast<int>(offset + c.cols.size());
            p.bars2       = nf;
            p.bars2_x0    = static_cast<float>(
                columns.fine_x0 +
                static_cast<double>(f.col_lo) * columns.fine_pitch);
            p.bars2_pitch = static_cast<float>(columns.fine_pitch);
        }
        if (copy) {
            list_.columns.insert(list_.columns.end(), c.cols.begin(),
                                 c.cols.end());
            if (in_band)
                list_.columns.insert(list_.columns.end(), f.cols.begin(),
                                     f.cols.end());
        }
        offset += c.cols.size() + (in_band ? f.cols.size() : 0);
        list_.prims.push_back(p);
    }
    assert(offset == list_.columns.size());
    list_.plate_revision = columns.revision;
}

// THE SCRIM'S SWITCH (canvas_sink.h's THE SCRIM): the records the list holds
// now are the frame's first pass — the ground, the plate, the lead-in band
// (build_canvas_list's order) — and those from `first` on, the audio's, are
// marked, the ground's before them left as it is (architect 2026-12-04);
// the places cross as floats of the surface's px (a place on a surface
// some thousands of px wide is held to well under a thousandth of a px,
// far finer than a level of coverage), the word the rects' own for the
// color.
void GuiCanvasSink::scrim(std::size_t first, double wall_lo, double lo,
                          double hi, double wall_hi, GuiColor toward,
                          int percent) {
    assert(!list_.scrim.stands);
    assert(first <= list_.prims.size());
    assert(wall_lo <= lo && lo <= hi && hi <= wall_hi &&
           (wall_lo < lo || hi < wall_hi));
    assert(percent >= 1 && percent <= 100);
    for (std::size_t i = first; i < list_.prims.size(); ++i)
        list_.prims[i].under_scrim = true;
    list_.scrim.stands    = true;
    list_.scrim.places[0] = static_cast<float>(wall_lo);
    list_.scrim.places[1] = static_cast<float>(lo);
    list_.scrim.places[2] = static_cast<float>(hi);
    list_.scrim.places[3] = static_cast<float>(wall_hi);
    list_.scrim.word      = argb32_opaque_word(toward);
    list_.scrim.percent   = percent;
}
