#pragma once
#include "render.h"   // GuiRect, GuiColor, GuiPlateColumns

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

// THE CANVAS SINK (2026-10-13, the GPU canvas's second milestone; the design
// record is docs/engineering/gpu_canvas_2026_10.md). Every pixel the program
// puts inside the canvas's interior — waveform_area, the canvas's paint area
// onscreen_keyboard::waveform_paint_area within it — goes through ONE sink,
// and every canvas painter is written once against it: render_canvas (the
// ground and the grid), the plate (paint_waveform_plate),
// render_center_lines, render_waveform_divider (the stereo divider's row —
// chrome on the canvas, 2026-10-16, render.h's waveform_divider — over the
// plate, so a plate from before a resize never crosses it, and under every
// vertical line after it, each crossing it, 2026-11-02), the waveform's
// hover line (render_hover_line, architect 2026-11-21: the first vertical
// line, after the plate, the center lines and the divider and under every
// line after it — ITS ORDER at render.h's render_hover_line), the
// phase-reset lead-in ring, the cursor's line, the selection stems over it,
// the scanner, the zoom
// anchor's stem and LAST THE SWEEP HIGHLIGHT (paint_sweep_highlight,
// architect 2026-11-12: "highlight should also [go] over stem from
// marker/playhead (ie everything in waveform area)" — over every record
// before it, nothing over it), in that order (build_canvas_list,
// paint_handler.cpp, after
// on_redraw's paint-order block). The ground and the divider's row are
// each a solid converted color on whole device pixels (the divider's row
// chrome, a solid integral rect), the plate is the
// antialiased waveform (architect 2026-10-30, render_waveform_columns'
// head), EVERY LINE STANDS AT ITS EXACT PLACE, one U wide
// (waveform_line_px; architect
// 2026-11-14: "the anti-aliasing I would like to commit to that as
// well, the full anti-aliasing") — the verticals on their frames' exact
// places (displayed_x_at, warp_frame_map_view.h, which lists them), the
// grid and the center lines on their bands' exact rows
// (render.h's canvas_hline_span) — each a rect with REAL edges drawn at
// its exact coverage — and the highlight is a blend toward white on its
// span's real edges, so the
// sink's vocabulary is three
// records: a RECT, THE PLATE (the per-bar quarter-row tips,
// GuiPlateColumns, with its draw transform and weight, its two inks and the
// grow) and
// THE TINT (a rect with real edges
// blended toward a color at a whole-percent alpha times each cell's exact
// coverage, architect 2026-11-12 the alpha, 2026-11-14 the edges: a line
// is the tint at 100 percent)
// — EVERY LINE ON THE
// CANVAS IS SOLID (2026-11-04, render.h's marker-lane and playhead
// paragraphs). A RECT PAINTS ITS OWN COLOR straight over
// whatever lies under it, THE PLATE'S FRINGE BLENDS SOURCE-OVER with
// the ground and the grid beneath it, and THE TINT BLENDS SOURCE-OVER with
// whatever the earlier records drew under it — the GL blend's work
// (kListFragmentShader, gl_canvas.cpp); no record reads the canvas on the
// CPU. The lines over the plate keep their own color (architect
// 2026-10-26, on the glass, closed_questions.md) on every cell they cover
// whole, and a cell a line's edge crosses is that color blended over what
// lies beneath by the cell's coverage; THE HIGHLIGHT BLENDS OVER THEM ALL,
// by his word 2026-11-12 (over "everything in waveform area"), so every
// line under a standing highlight is lightened with the canvas beneath it.
//
// ONE SINK, ONE ROAD (architect 2026-10-30: the GL canvas the one road): the
// sink appends each primitive to the frame's GuiCanvasDrawList in paint
// order, every word argb32_opaque_word(display_color(color)) — the word a
// cairo source stores for that opaque color (display_color's channels are
// n/255, and cairo stores the byte n; cue_fill_pixel, cool_edit_paint.cpp,
// spells the identity), so a canvas record and a chrome pixel of the same
// color carry the same bytes — the plate's two words its published inks'.
// The platform draws the list under a scissor to the list's clip
// (GuiPlatform::set_canvas_frame; gl_canvas.cpp's GuiGlCanvas::present_frame);
// the CPU never paints these pixels at all. THE GPU DRAWS EVERY FRAME
// WHOLE (architect 2026-11-16 night; present_frame's THE WHOLE
// DRAW, the plain swap at GuiPlatform::present), but A FRAME IS ONLY
// PRESENTED WHERE DAMAGE INVITES IT, so EVERY CHANGE A RECORD MAKES STILL
// OWES DAMAGE ON ITS OLD AND NEW PIXELS, as every chrome pixel always has
// (the damage contract, audited 2026-11-04): the
// damage is what brings the change to the glass, and it narrows the
// chrome's repaint and the texture's upload. AN UNDECLARED CHANGE waits
// unseen for the next frame some other damage presents, and then shows
// whole. A CONCRETE CLASS, no virtual
// interface: the painters name GuiCanvasSink& as their road, and the one
// implementation is the list's.
//
// THE TRANSPARENCY INVARIANT (design record §3.4): the backbuffer's canvas
// paint area is CLEARED (CAIRO_OPERATOR_CLEAR, on_redraw; skipped where it is
// known clear already, 2026-10-14) — the chrome ground and the column's face
// skip it — so every CPU pixel inside the canvas paint area is EITHER ALPHA 0
// (the GPU's: the texture shader discards it and the canvas drawn from the
// list shows) OR ALPHA 255 (an overlay's: every opaque overlay over the well
// is an integral rectangle whose antialiasing blends against its own ground
// alone, design record §2) — OR, WHERE A FLOATING SURFACE STANDS, ANY
// PREMULTIPLIED ALPHA (2026-11-19: Arc's tooltip, its
// .95 fill, rounded corners and GTK's shadow, and notifyd's .95 cards — "if
// we can do the transparency, we might as well"): cairo lays the floater
// over the cleared zeros, so its texels are its own premultiplied color, and
// INSIDE THE
// FLOATERS' HULLS (GuiCanvasDrawList::floaters below; 2026-11-19)
// the texture's draw blends them source-over the canvas the list drew
// (GuiGlCanvas::present_frame, kCanvasFragmentShader), an opaque texel
// landing as unblended. No other surface may leave a partial alpha there,
// and no floater outside its family's hull: a partial texel outside every
// hull is never drawn (the unblended pass discards it while a hull meets
// the clip, and shows it opaque while none does).
// THE HOLE IS ONE RECT, ITS TENANT THE CANVAS OR THE PAGE (architect
// 2026-10-27, "1 a", the GPU page; design record §3.13): the list's clip is
// the canvas paint area, or — while the score viewer's page stands
// (score_viewer_page_stands), the modal family's box having emptied the
// canvas paint area — THE BOX'S INTERIOR, which the GPU draws whole (the
// field ground and the page, GuiCanvasPage below) and which
// paint_modal_box CLEARS at every rect that meets it, after every pass that
// paints under the box (the lanes paint their exposure under it and the box
// covers them, on_redraw's paint-order block step 12). The invariant is the
// same inside it: alpha 0, an opaque overlay's 255, or a floater's
// premultiplied alpha inside its hull (a card or the tooltip over the
// viewer; a question over the viewer takes the box whole, its page opaque,
// and the page hole is gone under it). The two tenants never stand
// together, so the scissor, the rect every upload leaves out but where a
// hull meets it, and the hulls' blend are one rule for both.
//
// WHAT EACH RECORD WRITES, the rules the GPU's draw keeps: a rect writes its
// word on its cells; the plate writes, per cell, the
// premultiplied source of its two coverages — the ink at the union's
// coverage less the grown inner's, the core at the inner's, the alpha the
// union's (2026-11-04; area-correct, 2026-11-07, kListFragmentShader's
// head the rule) —
// rasterized from render_waveform_columns' tips (render.h, the plate's one
// producer: one pair of tips a BAR, the bars anchored to the audio and drawn
// stretched by the record's draw transform, architect 2026-11-14 —
// and, where the record's weight is under 1, the fade band's two rows each
// drawn so and their two pictures mixed by the weight, the two-picture
// blend, architect 2026-11-15;
// the algorithm kListFragmentShader's) and blended source-over
// under the GL blend, exactly the word in the core and nothing where no bar
// covers and the canvas shows; THE TINT writes, per cell of its rect, the
// premultiplied source of its word at its alpha a — word2 / 100 times the
// exact area of the cell its real edges cover, 1 on a cell inside them —
// blended source-over, so the cell beneath, G, becomes G · (1 − a) +
// word · a in byte space, rounded once (architect 2026-11-12, the edges
// 2026-11-14; kListFragmentShader's tint arm owns the arithmetic);
// later
// records overwrite (or, the plate's fringe and the tint, blend over)
// earlier ones in list order, the paint order; the
// scissor is the canvas paint area, the plate's area clip containing it; and
// the texture over it places every overlay pixel exactly (Milestone 1). THE
// LIST IS REBUILT WHOLE from the frame's state at every frame that meets the
// canvas paint area (on_redraw's canvas block), so no canvas pass is ever
// cut to a damage rect.

// ONE LIST RECORD. `r` the cells it may write, device px of the
// full-screen surface. A RECT writes `word` on r; THE PLATE blends, per
// cell of r, the exact coverage of its bars' tips (the waveform's
// antialiasing, render_waveform_columns' head) — r THE BAND'S DEVICE-PX
// RECT, `bars` the count of its row of bars and `period` the index of the
// row's first bar in the list's `columns` (the bars are the plate's
// columns, MORE OR FEWER THAN r's device columns; architect 2026-11-14),
// `bars_x0` and `bars_pitch` THE DRAW TRANSFORM as floats — bar j
// of the row has its centre bars_x0 + j · bars_pitch device px from r's
// left edge (render.h's THE PLATE'S BARS owns it; the doubles are
// GuiPlateColumns') — `bars_weight` THE WEIGHT (architect 2026-11-14;
// GuiPlateColumns::bar_weight, render.h's THE FADE BAND): exactly 1
// for that uniform row alone; under 1 THE FADE BAND (architect 2026-11-15,
// the two-picture blend), that row the main rung's and beside it
// THE FINE ROW, the finer rung's own uniform row, `bars2` its count,
// `period2` the index of its first bar in `columns` (right after the main
// row's bars) and `bars2_x0` / `bars2_pitch` its own draw transform as
// floats (GuiPlateColumns' fine_x0 and fine_pitch, each its own double's
// rounding), the pixel the main row's picture mixed toward the fine row's
// by the weight — the four fine members 0 on every other record — `origin`
// the plate's row 0 (the canvas's first row), `word` the ink and `word2`
// the core, nothing where no bar covers. A PLATE WHOSE TRANSFORM ALONE
// MOVED changes nearly every pixel it draws, so it owes the canvas's
// damage like any other change of the plate — every publication of a plate
// declares it (waveform_cache.cpp's two publication roads), and the
// transform moves only with one.
// THE TINT (architect 2026-11-12, the sweep highlight; ITS REAL EDGES
// architect 2026-11-14, a line at its exact place)
// blends toward `word` at the alpha `word2`, a WHOLE PERCENT in
// [1, 100] (its callers' 100 and 3), THE RECT
// `edges` = {x0, y0, x1, y1}, floats in device px FROM r's CORNER — r the
// cells the real rect touches, its floor and ceiling
// (GuiCanvasSink::blended_rect owns the arithmetic) — each cell's alpha
// the percent times the exact area of the cell inside the edges; `period`
// and `origin` 0. The
// bar members are 0 on every record but a Plate, `edges` on every record
// but a Tint. The
// kinds' numbers are the list shader's (`kind == 1`, `kind == 2`,
// kListFragmentShader; gl_canvas.cpp's static_assert).
enum class GuiCanvasKind : int { Rect = 0, Plate = 1, Tint = 2 };
struct GuiCanvasPrimitive {
    GuiCanvasKind kind = GuiCanvasKind::Rect;
    GuiRect  r{};
    int      period = 0;
    int      origin = 0;
    uint32_t word   = 0;
    uint32_t word2  = 0;
    int      bars       = 0;
    float    bars_x0    = 0.0f;
    float    bars_pitch = 0.0f;
    float    bars_weight = 0.0f;
    int      period2     = 0;
    int      bars2       = 0;
    float    bars2_x0    = 0.0f;
    float    bars2_pitch = 0.0f;
    float    edges[4]   = {0.0f, 0.0f, 0.0f, 0.0f};
};

// THE FRAME'S CANVAS (2026-10-13): the records in paint order, the plate
// bands' columns behind them, and what the platform needs to place them —
// the clip (waveform_area ∩ waveform_paint_area: the GL draw's scissor and
// the rect every upload leaves out; the modal box's interior instead while
// the score viewer's page stands, `page` below, 2026-10-27) and THE
// FLOATERS' HULLS below. The keyboard slot needs no hull: its tenants stand
// outside the clip (the keyboard alone, the flag editor's, below the paint
// area; the modal family's box — the folder overlay, a question's page, the
// progress page, a line editor's value sub-page — emptying it, or, the
// calibration panel's shorter box, cutting it at the box's top line, the
// upper well alone left in it, architect 2026-11-28;
// onscreen_keyboard::waveform_paint_area), and a clip that moved makes the
// platform's next walk whole. THE PROCESS'S ONE OBJECT
// (gui_canvas_frame below), because the platform reads it at present and
// outlives every project set (platform.h's loop contract). `generation`
// moves at every rebuild of the records, so the platform re-reads the
// records (its instance buffer) only when they changed.
// THE PLATE'S PAYLOAD HAS ITS OWN LIFETIME (2026-10-14): `columns` holds the
// bounds of the plate whose revision is `plate_revision`
// (GuiPlateColumns::revision, render.h; 0 before the first plate), kept
// across rebuilds and recopied by the sink only when a plate of another
// revision arrives — a revision's bounds never change, so the kept copy is
// the copy a rebuild would make. The list's Plate records, when it has any,
// draw that plate, and the platform re-uploads its bounds texture only when
// the revision or the records' spans — each row's offset into `columns`
// and its bar count, a fade-band record's two rows two spans — moved
// (GuiGlCanvas::upload_list). The transform is no part
// of that payload: it rides the records, rebuilt with them every frame.
// THE GPU PAGE (architect 2026-10-27, "1 a": THE PICTURE FOLLOWS THE THUMB,
// THE SOUND WAITS FOR THE LIFT; design record §3.13). The score viewer's page
// is not painted into the backbuffer: the box's interior is the frame's hole
// (the list's clip) and the GPU draws it at every swap while it stands,
// every frame presenting whatever its damage (change_undescribed) — THE FIELD
// GROUND (`field`, argb32_opaque_word of display_color, the sink's word for
// the score viewer's pane, modal_box.h's `score_pane_face`) and over it THE
// PAGE, one R8 texture of THE GRAY STORE's
// bytes (GuiScoreGrayPage, score_page_worker.h), texelFetched at integer
// coordinates, each byte g written as THE GRAY TABLE's word g at
// gui_page_place's rect, centered.
// THE GRAY TABLE (architect 2026-11-28: the calibration is a display
// calibration and the whole interface follows it): 256 words, entry g the
// window's word for the neutral g g g (display_transform::display_rgb of
// g * 0x010101 — the conversion's switch and the calibration both in it), so
// a page's paper takes the white and the tone curve of the chrome around it
// while the store's bytes stay the page as authored, decoded once whatever
// the conversion. UNDER TRUE COLORS OFF, AND AT THE NEUTRAL CALIBRATION, THE
// TABLE IS THE IDENTITY — entry g the word g g g, by the proof at
// score_page_worker.h's head — so the page's picture there is each byte
// written (g, g, g, 1), byte for byte.
// TWO HALVES, the GUI's and the GL owner's:
//   * THE REQUEST — written by the GUI at every frame's first damage rect
//     (score_viewer_publish_gpu_page, score_viewer.cpp): whether the page
//     stands (the clip is then the interior), the viewer's session, the
//     field word, THE SHOWN PAGE (its index, its store entry's serial — 0
//     where the store lacks it — and whether its decode failed), THE LAST
//     PAINTED PAGE (ScoreViewer::painted_page, the page on screen, by its
//     index and serial; -1 and 0 where it is the shown page, is none, or the
//     store lacks it or holds it failed), and
//     THE WANTED TEXTURES: the store's pages at the interior's box, failed
//     ones aside, in THE FEED'S ORDER (the shown page, its neighbors in the
//     cache's order, then the rest of the range), each named by its serial
//     (GuiScoreGrayPage::serial, unique for the process's life) with its
//     size and its shared, immutable bytes — no copy — UNTIL THE TEXTURE IS
//     HELD (architect 2026-10-27, the memory fix): once the report lists a
//     serial the viewer's feed lets the store's bytes go and this record's
//     with them (GuiScoreViewer::settle_gray_on_gpu, which writes the
//     request's bytes in the tick), so a held page's record carries no
//     bytes and the reconciliation, which uploads only an unheld page,
//     never needs them; and THE GRAY TABLE's words (`gray`, 0xRRGGBB) with
//     THEIR GENERATION (`gray_generation`), WHICH MOVES ONLY WHEN THE WORDS
//     CHANGE: the publish rebuilds the words only where palette_generation
//     moved since it built them (`gray_built_at`, 0 before the first build)
//     — every change of the window's conversion bumps it
//     (install_true_colors, install_calibration, render.h) — and bumps the
//     table's generation only where the rebuilt words differ, so the GL
//     owner re-uploads the table only then (GuiGlCanvas::draw_page).
//   * THE REPORT — written by GuiGlCanvas::present_frame: the serials it
//     holds as textures, ascending, and, at each present that drew the page,
//     the session it drew for and the page it put on screen (-1 the field
//     ground alone). THE TEXTURES MIRROR THE WANTED LIST, so the store's
//     scope (the range, the box, the score, the project) is theirs, and a
//     texture that goes while its released store entry stands takes the
//     entry with it at the viewer's next feed (settle_gray_on_gpu); the
//     page's draw is THE SHOWN PAGE'S TEXTURE WHERE IT IS HELD, ELSE THE
//     LAST PAINTED PAGE'S, ELSE THE FIELD GROUND — and the field alone for a
//     shown page whose decode failed (it is then the page on screen).
struct GuiCanvasPageTexture {
    uint64_t serial = 0;
    int      page   = -1;
    int      w      = 0;
    int      h      = 0;
    std::shared_ptr<const std::vector<uint8_t>> bytes;
};
struct GuiCanvasPage {
    // The request.
    bool     stands       = false;
    uint64_t session      = 0;
    uint32_t field        = 0;
    int      shown_page   = -1;
    uint64_t shown_serial = 0;
    bool     shown_failed = false;
    int      last_page    = -1;
    uint64_t last_serial  = 0;
    std::vector<GuiCanvasPageTexture> want;
    std::array<uint32_t, 256> gray{};
    uint64_t gray_generation = 0;
    uint64_t gray_built_at   = 0;
    // The report.
    std::vector<uint64_t> held;
    uint64_t drawn_session = 0;
    int      drawn_page    = -1;
};

// THE PAGE'S PLACE IN THE BOX (the score viewer's, score_viewer.h's head):
// a w x h page centered on both axes at whole device px, the integer
// halves of the slack — the GPU page's draw reads this one arithmetic.
inline GuiRect gui_page_place(const GuiRect& box, int w, int h) {
    return GuiRect{box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h};
}

// THE FLOATERS' HULLS (architect 2026-11-19: "ok to implement the
// fix you suggested for the power draw by card"; the cost of a standing
// floater confined to where it stands): ONE RECT A FAMILY — the cards'
// stack and the tooltip, THE TWO FAMILIES (a question, the progress page
// and a line editor's value sub-page are none: each stands on the modal
// family's box, under which the canvas is not painted, modal_box.h's
// modal_box_stands, so nothing of a modal floats over the canvas;
// architect 2026-11-20; the calibration panel's box stands under the
// painted upper well, never over it, and a slider's tooltip that rises
// across the panel's top line into the well is the tooltip family's, in
// its hull as every tooltip is) — in surface px, empty where the family paints
// nothing, every pixel the family may have standing in the backbuffer
// inside it (a hull, generous, never a mask). WRITTEN BY THE PAINT
// HANDLER: emptied at the frame's first rect
// (on_redraw's canvas block) and widened after each on_redraw run by what
// the floaters published that run (GuiPaintHandler::widen_floater_hulls,
// the rule). THE FAMILIES ARE KEPT APART, so a tooltip at the foot and a
// card at the top cost two small rects, never the page between them. TWO
// READERS, each after the paint that wrote them: the GL canvas — inside the
// clip a damage rect's part goes up only where it meets a hull of this walk
// or of the last, and the texture is blended only inside this walk's hulls
// (GuiGlCanvas::present_frame) — and the paint handler's own canvas clear —
// a later rect of the frame clears where it meets these hulls, and the next
// frame folds them into the known-clear record (canvas_clear_hulls,
// on_redraw's CLEAR).
enum class GuiFloaterFamily : int { Cards = 0, Tooltip = 1 };
inline constexpr int kGuiFloaterFamilies = 2;
using GuiFloaterHulls = std::array<GuiRect, kGuiFloaterFamilies>;

struct GuiCanvasDrawList {
    GuiRect  clip{};
    GuiFloaterHulls floaters{};
    uint64_t generation = 0;
    uint64_t plate_revision = 0;
    // THE PLATE'S GROW in subcells (2026-10-31; the `waveform_grow` device
    // key's quarters of a device px, one subcell each on the 4x grid): the
    // sink stamps it from the key's seat (waveform_grow_quarters, render.h)
    // at every rebuild, plate or none, and the GL canvas compares it at
    // every list draw with the grow its list program was compiled for —
    // THE GROW IS A CONSTANT OF THE PLATE SHADER'S SOURCE, not a uniform
    // (kListFragmentShader's specialization rule, gl_canvas.cpp; 2026-10-31
    // afternoon), so a differing number rebuilds the program once
    // (GuiGlCanvas::present_frame). It is the GPU's alone — no tip moves
    // with it — so a commit of the key is a rebuild of the records and of
    // the program, nothing else.
    int      plate_grow = 0;
    std::vector<GuiCanvasPrimitive>  prims;
    std::vector<WaveformColumnRows>  columns;
    // THE GPU PAGE (above): while `page.stands` the clip is the box's
    // interior and the page draws there in the records' stead.
    GuiCanvasPage page;
};
GuiCanvasDrawList& gui_canvas_frame();

// THE SINK (the head's ONE SINK, ONE ROAD). Constructed over the frame's list,
// it rebuilds the list's records from empty (the clip and the floaters'
// hulls are the caller's), the generation moved at construction; the plate's
// columns are kept while their revision holds (GuiCanvasDrawList's plate
// payload). rects append in `color` (an authored color,
// display_color applied here); plate the cache's
// published plate at `area` from its `columns` (not rendered: nothing),
// `inks` the published inks, the grow the seat's (plate_grow);
// blended_rect one Tint record blending THE REAL RECT [x0, x1) x [y0, y1)
// (surface px, doubles) toward `toward` (an authored color, display_color
// applied here, the rects' word) at `percent` whole percent (at most 100)
// times each cell's exact coverage (architect 2026-11-14: a line
// at its exact place is this record at 100 percent, the sweep highlight of
// 2026-11-12 the same record at Arc's 3, kSweepHighlightPct) — nothing for
// an empty rect.
class GuiCanvasSink {
public:
    explicit GuiCanvasSink(GuiCanvasDrawList& list);
    void rects(std::span<const GuiRect> rs, GuiColor color);
    void plate(const GuiRect& area, const GuiPlateColumns& columns,
               WaveformPlateInks inks);
    void blended_rect(double x0, double y0, double x1, double y1,
                      GuiColor toward, int percent);

private:
    GuiCanvasDrawList& list_;
};
