#pragma once
#include "render.h"   // GuiRect, GuiColor, GuiPlateColumns

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

// THE CANVAS SINK (2026-10-13, the GPU canvas's second milestone; the design
// record is docs/engineering/gpu_canvas_2026_10.md). Every pixel the program
// puts inside the canvas's interior — waveform_area, the canvas's paint area
// waveform_paint_area within it — goes through ONE sink,
// and every canvas painter is written once against it: render_canvas (the
// ground), the plate (paint_waveform_plate), THE PHASE-RESET LEAD-IN BAND
// (paint_phase_reset_lead_in_band, architect 2026-12-03: the theme's text
// highlight from the focused reset to its full onset, after the plate and
// under the scrim and every line), THE TRIM'S SCRIM in target
// view (paint_trim_scrim, architect 2026-12-03: the waveform's audio
// outside the trim, the plate and the band, THE GROUND UNDIMMED (architect
// 2026-12-04), under every line — NO RECORD OF ITS OWN but THE LIST'S
// SWITCH, THE SCRIM below, which every record of the audio before it takes
// in its own shading), the waveform's
// hover line (render_hover_line, architect 2026-11-21: the first vertical
// line but the trim's stems, after the two tints and under every line after
// it — ITS ORDER at render.h's render_hover_line; a tint at the hover's
// state-layer percent, architect 2026-12-05), the cursor's line (a selected flag's stem
// where it rests on one), the scanner, the zoom
// anchor's stem and LAST THE SWEEP HIGHLIGHT (paint_sweep_highlight,
// architect 2026-11-12: "highlight should also [go] over stem from
// marker/playhead (ie everything in waveform area)" — over every record
// before it, nothing over it), in that order (build_canvas_list,
// paint_handler.cpp, after
// on_redraw's paint-order block). The ground is a solid authored color on
// whole device pixels, the plate is the
// antialiased waveform (architect 2026-10-30, render_waveform_columns'
// head), EVERY LINE STANDS AT ITS EXACT PLACE, the vertical lines 4 U
// wide (waveform_line_px; architect
// 2026-11-14: "the anti-aliasing I would like to commit to that as
// well, the full anti-aliasing") — the verticals on their frames' exact
// places (displayed_x_at, warp_frame_map_view.h, which lists them), no
// horizontal line standing on the canvas (render.h's NO HORIZONTAL LINE ON
// THE WAVEFORM) — each a rect with REAL edges drawn at
// its exact coverage — and the highlight, the band and the hover line are
// tints on their spans' real edges, so the
// sink's vocabulary is three
// records: a RECT, THE PLATE (the per-bar quarter-row tips,
// GuiPlateColumns, with its draw transform and weight, its two inks and the
// grow) and
// THE TINT (a rect with real edges
// blended toward a color at a whole-percent alpha times each cell's exact
// coverage, architect 2026-11-12 the alpha, 2026-11-14 the edges: a line
// is the tint at 100 percent; at a percent under it the sweep highlight's
// press layer, the lead-in band's text highlight and THE HOVER LINE'S HOVER
// LAYER, architect 2026-12-05, render.h's render_hover_line)
// — EVERY LINE ON THE
// CANVAS IS SOLID but the hover line, a state layer (2026-11-04, render.h's
// marker-lane and playhead paragraphs). A RECT PAINTS ITS OWN COLOR straight over
// whatever lies under it, THE PLATE'S FRINGE BLENDS SOURCE-OVER with
// the ground and the grid beneath it, and THE TINT BLENDS SOURCE-OVER with
// whatever the earlier records drew under it — the GL blend's work
// (kListFragmentShader, gl_canvas.cpp); no record reads the canvas on the
// CPU. The solid lines over the plate keep their own color (architect
// 2026-10-26, on the glass, closed_questions.md) on every cell they cover
// whole, and a cell a line's edge crosses is that color blended over what
// lies beneath by the cell's coverage; THE HIGHLIGHT BLENDS OVER THEM ALL,
// by his word 2026-11-12 (over "everything in waveform area"), so every
// line under a standing highlight is tinted with the canvas beneath it.
//
// ONE SINK, ONE ROAD (architect 2026-10-30: the GL canvas the one road): the
// sink appends each primitive to the frame's GuiCanvasDrawList in paint
// order, every word argb32_opaque_word(color) — the word a
// cairo source stores for that opaque color (an authored color's channels are
// n/255, and cairo stores the byte n; color_word, cool_edit_paint.cpp,
// spells the identity), so a canvas record and a lane pixel of the same
// color carry the same bytes — the plate's two words its published inks'.
// The platform draws the list under a scissor to the list's clip
// (GuiPlatform::set_canvas_frame; gl_canvas.cpp's GuiGlCanvas::present_frame);
// the CPU never paints these pixels at all. THE GPU DRAWS EVERY FRAME
// WHOLE (architect 2026-11-16 night; present_frame's THE WHOLE
// DRAW, the plain swap at GuiPlatform::present), but A FRAME IS ONLY
// PRESENTED WHERE DAMAGE INVITES IT, so EVERY CHANGE A RECORD MAKES STILL
// OWES DAMAGE ON ITS OLD AND NEW PIXELS, as every lane pixel always has
// (the damage contract, audited 2026-11-04): the
// damage is what brings the change to the glass, and it narrows the
// lanes' CPU repaint and the texture's upload. AN UNDECLARED CHANGE waits
// unseen for the next frame some other damage presents, and then shows
// whole. A CONCRETE CLASS, no virtual
// interface: the painters name GuiCanvasSink& as their road, and the one
// implementation is the list's.
//
// THE TRANSPARENCY INVARIANT (design record §3.4): the backbuffer's canvas
// paint area is CLEARED (CAIRO_OPERATOR_CLEAR, on_redraw; skipped where it is
// known clear already, 2026-10-14) — the lanes' ground skips it, and no CPU
// pass writes inside it — so every CPU pixel inside the canvas paint area is
// ALPHA 0 (the GPU's: the texture shader discards it and the canvas drawn
// from the list shows). No pass may leave a partial alpha there: the
// texture's draw is unblended (GuiGlCanvas::present_frame,
// kCanvasFragmentShader), so a partial texel would show opaque.
// THE HOLE IS ONE RECT, ITS TENANT THE CANVAS OR THE PAGE (architect
// 2026-10-27, "1 a", the GPU page; design record §3.13): the list's clip is
// the canvas paint area, or — while the score viewer's page stands
// (score_viewer_page_stands), the score viewer's box having emptied the
// canvas paint area — THE BOX'S INTERIOR, which the GPU draws whole (the
// field ground and the page, GuiCanvasPage below) and which on_redraw's
// page hole CLEARS at every rect that meets it, after every pass that
// paints under the box (the lanes paint their exposure under it and the
// clear empties them, on_redraw's paint-order block step 9). The invariant
// is the same inside it: alpha 0 (a question over the viewer is the
// chrome's own dialog, the page standing under it). The two
// tenants never stand together, so the scissor and the rect every upload
// leaves out are one rule for both.
//
// WHAT EACH RECORD WRITES, the rules the GPU's draw keeps: a rect writes its
// word on its cells; the plate writes, per cell, the
// premultiplied source of its coverages — with no inner bar the ink at its
// grown bars' coverage, the alpha that coverage (kListFragmentShader's head
// the rule); with one, the ink at the union's coverage less the grown
// inner's, the core at the inner's, the alpha the union's (2026-11-04;
// area-correct, 2026-11-07, kListCoreFragmentShader's head the rule) —
// rasterized from render_waveform_columns' tips (render.h, the plate's one
// producer: one pair of tips a BAR, the bars anchored to the audio and drawn
// stretched by the record's draw transform, architect 2026-11-14 —
// and, where the record's weight is under 1, the fade band's two rows each
// drawn so and their two pictures mixed by the weight, the two-picture
// blend, architect 2026-11-15;
// the algorithm kListFragmentShader's) and blended source-over
// under the GL blend, exactly the word inside the bars and nothing where no bar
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
// the texture over it places every backbuffer pixel exactly (Milestone 1). THE
// LIST IS REBUILT WHOLE from the frame's state at every frame that meets the
// canvas paint area (on_redraw's canvas block), so no canvas pass is ever
// cut to a damage rect.
// THE SCRIM, THE LIST'S SWITCH (architect 2026-12-03, told the scrim was a
// second quad shaded again and blended over the first pass: "then we have a
// problem that it should have been built like that from the start"): THE
// TRIM'S SCRIM IS NO RECORD. GuiCanvasSink::scrim, called at the scrim's
// place in the paint order (paint_trim_scrim), MARKS (`under_scrim`) THE
// RECORDS OF THE AUDIO THE LIST HOLDS SO FAR — the plate's records and the
// lead-in band's tint, every record from the first its caller names, the
// first after the ground (build_canvas_list) — and writes the frame's
// scrim into the list's header (GuiCanvasDrawList::scrim: its four places,
// its word and its percent). THE GROUND'S RECORD IS UNMARKED (architect
// 2026-12-04, on the one-ground page, "the scrim still makes the canvas a
// diff color"; of two full-page mocks, the scrim over the ground and the
// bars or over the bars alone, "2 build"): the waveform's ground is the
// page's surface, undimmed, on both sides of the trim's edges. Each marked
// record's fragment mixes its own output toward the scrim's word by the
// percent times the pixel's share outside the trim between the song's
// walls, in the one shading it is drawn by (the list shaders' THE SCRIM,
// gl_canvas.cpp, the arithmetic and THE PROOF that the picture is the
// scrim laid over the audio alone, the ground beneath it undimmed, to a
// rounding); every record after it — the lines and the sweep highlight —
// is unmarked and keeps its own tone. A list whose frame shows no scrim
// marks nothing and its header stands empty, so its records are the very
// records drawn with no scrim. THE DAMAGE CONTRACT IS THE RECORDS': every
// change of the scrim's places owes its damage as a record's change would
// (paint_trim_scrim's DAMAGE).

// ONE LIST RECORD. `r` the cells it may write, device px of the
// surface. A RECT writes `word` on r; THE PLATE blends, per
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
// the core where the plate has one (GuiPlateColumns::core), else 0 (the
// list program's plate reads no second word), nothing where no bar covers. A PLATE WHOSE TRANSFORM ALONE
// MOVED changes nearly every pixel it draws, so it owes the canvas's
// damage like any other change of the plate — every publication of a plate
// declares it (waveform_cache.cpp's two publication roads), and the
// transform moves only with one.
// THE TINT (architect 2026-11-12, the sweep highlight; ITS REAL EDGES
// architect 2026-11-14, a line at its exact place)
// blends toward `word` at the alpha `word2`, a WHOLE PERCENT in
// [1, 100] (its callers' 100, the press's state-layer percent,
// paint_sweep_highlight, and the theme's text highlight's,
// paint_phase_reset_lead_in_band), THE RECT
// `edges` = {x0, y0, x1, y1}, floats in device px FROM r's CORNER — r the
// cells the real rect touches, its floor and ceiling
// (GuiCanvasSink::blended_rect owns the arithmetic) — each cell's alpha
// the percent times the exact area of the cell inside the edges; `period`
// and `origin` 0. The
// bar members are 0 on every record but a Plate, `edges` on every record
// but a Tint. `under_scrim` (THE SCRIM, the head) marks a record the
// frame's scrim mixes, any kind: set by GuiCanvasSink::scrim alone, on the
// records before it from the first its caller names (the audio's, never the
// ground's). The
// kinds' numbers are the list shaders' (`kind == 1`, `kind == 2`,
// kListFragmentShader and kListCoreFragmentShader; gl_canvas.cpp's
// static_assert).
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
    bool     under_scrim = false;
};

// THE FRAME'S CANVAS (2026-10-13): the records in paint order, the plate
// bands' columns behind them, and what the platform needs to place them —
// the clip (waveform_area ∩ waveform_paint_area: the GL draw's scissor and
// the rect every upload leaves out; the score viewer's box instead while
// the score viewer's page stands, `page` below, 2026-10-27; its box
// empties the canvas paint area, waveform_paint_area), and a clip that
// moved makes the platform's next walk whole. THE PROCESS'S ONE OBJECT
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
// GROUND (`field`, argb32_opaque_word of the authored color, the sink's word for
// the score viewer's pane, modal_box.h's `score_pane_face`) and over it THE
// PAGE, one R8 texture of THE GRAY STORE's
// bytes (GuiScoreGrayPage, score_page_worker.h), texelFetched at integer
// coordinates and written (g, g, g, 1) at gui_page_place's rect, centered.
// NO COLOR TABLE: nothing converts (render.h's palette block), so the gray
// byte is the window's byte.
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
//     never needs them.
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

struct GuiCanvasDrawList {
    GuiRect  clip{};
    uint64_t generation = 0;
    uint64_t plate_revision = 0;
    // THE PLATE'S GROW in subcells (2026-10-31; the `waveform_grow` device
    // key's quarters of a device px, one subcell each on the 4x grid): the
    // sink stamps it from the key's seat (waveform_grow_quarters, render.h)
    // at every rebuild, plate or none, and the GL canvas compares it at
    // every list draw with the grow its list programs were compiled for —
    // THE GROW IS A CONSTANT OF THE PLATE SHADERS' SOURCE, not a uniform
    // (kListFragmentShader's specialization rule, gl_canvas.cpp; 2026-10-31
    // afternoon), so a differing number rebuilds the two programs once
    // (GuiGlCanvas::present_frame). It is the GPU's alone — no tip moves
    // with it — so a commit of the key is a rebuild of the records and of
    // the programs, nothing else.
    int      plate_grow = 0;
    // THE PLATE'S CORE (2026-12-03; GuiPlateColumns::core, render.h): whether
    // the frame's plate carries inner bars. The sink stamps false at every
    // rebuild and the plate's own flag where a plate follows; the GL canvas
    // draws the whole list with the core program where it is true and with
    // the list program where it is false, its bounds texture in that
    // program's layout (THE TWO PROGRAMS, kListCoreFragmentShader's head,
    // gl_canvas.cpp; GuiGlCanvas::upload_list). Whether the program or the
    // layout changed between two frames needs no damage of its own: the flag
    // moves only with a plate's publication, which declares the canvas's.
    bool     plate_core = false;
    // THE FRAME'S SCRIM (THE SCRIM, the head; GuiCanvasSink::scrim, its one
    // writer): `stands` whether the frame shows one — false at every
    // rebuild, so a list with no scrim carries none — and where it stands,
    // `places` = {wall_lo, lo, hi, wall_hi}, surface px as floats, the
    // scrim's two spans [wall_lo, lo) and [hi, wall_hi) (one of them empty
    // where the scrim is one span), `word` its color's word and `percent`
    // its strength, a whole percent. THE GL CANVAS HANDS IT TO THE FRAME'S
    // PROGRAM ONCE A DRAW (present_frame), the records marked `under_scrim`
    // reading it; a list with no scrim hands a strength of 0 and empty spans.
    struct Scrim {
        bool     stands = false;
        float    places[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        uint32_t word    = 0;
        int      percent = 0;
    } scrim;
    std::vector<GuiCanvasPrimitive>  prims;
    std::vector<WaveformColumnRows>  columns;
    // THE GPU PAGE (above): while `page.stands` the clip is the box's
    // interior and the page draws there in the records' stead.
    GuiCanvasPage page;
    // THE FRAME'S STRETCH (architect 2026-11-29: the waveform stretches at
    // the song's ends like a stock Android list; the physics
    // scroll_physics.h's, the state and its feed canvas_scroll.h's, the
    // mapping stretch_mapping.h's): `rect` the rows that scroll with the
    // song — the lane, its ruler and its flags, and the canvas, the
    // surface's whole width, in surface px (canvas_scroll_rect) — and `vector`
    // the stretch vector of the edges a pan fed (A PAN'S WALL STRETCHES AT THE
    // WALL), positive pinning the rect's left edge, negative its right, 0 on
    // every frame with no stretch; and THE GIVE of the edges a zoom fed (A
    // ZOOM'S LIMIT GIVES ABOUT THE STEM, canvas_scroll.h's THE WALLS):
    // `give` the damped vector of those edges merged as the stretch's two
    // are, positive past the deepest zoom-in (the picture magnified by
    // 1 + give), negative past the whole song (shrunk by 1 / (1 − give)), 0
    // on every frame with none, and `pivot` the place it scales about, in
    // surface px from the rect's left edge (a real number); and the plain
    // grounds a shrunk picture's two margins show, as the slide's gap shows
    // them along x — the lane's word over the surface rows above
    // `lane_end_row` (the waveform's first row) and the waveform's ground's
    // from it down, each argb32_opaque_word of its palette tone. WRITTEN BY
    // THE PRE-PAINT HOOK (main.cpp; GuiInputHandler::step_canvas_scroll) for
    // the frame about to paint; READ BY THE GL CANVAS, which on a frame whose
    // vector or give is not empty (gui_stretch_frame_empty) draws the frame
    // whole as ever and then shows it through the mapping over `rect`
    // (GuiGlCanvas::present_frame's THE STRETCH PASS). A FRAME WHOSE STRETCH
    // OR GIVE DIFFERS FROM THE LAST OWES THE RECT'S DAMAGE like any other
    // GPU-visible change; its writer's owner declares it
    // (GuiInputHandler::tick_canvas_scroll and the edges' feeds; for an edge
    // a key's camera in flight feeds, tick_camera_flight and each frame's
    // placement, Viewport::owe_camera_frame).
    struct Stretch {
        GuiRect  rect{};
        float    vector       = 0.0f;
        float    give         = 0.0f;
        float    pivot        = 0.0f;
        uint32_t lane_word    = 0;
        uint32_t ground_word  = 0;
        int      lane_end_row = 0;
    } stretch;
    // THE FRAME'S SLIDE (architect 2026-12-03; the rule at canvas_scroll.h's
    // THE SLIDE): `active` whether the frame is a sliding one; `axis` 0
    // along x, 1 along y; `rect` the canvas column in surface px
    // (canvas_scroll_rect); the two panels' offsets along the axis in
    // surface px, positive rightward or downward, the still's and the live
    // panel's, real numbers; the grounds the overshoot shows, each
    // argb32_opaque_word of its palette tone — the lane's word and the
    // waveform's ground's, along x the lane's over the rows above
    // `lane_end_row` (the waveform's first row, surface px) and the ground's
    // from it down, along y the lane's above the panels and the ground's
    // below them (kSlideFragmentShader's head); and THE PANELS' IDS — what the
    // live panel is and what the still must be, each the slide's serial with
    // a panel's name (GuiCanvasSlide) — by which the GL canvas knows whether
    // the still it holds is this one, the live target's last frame (a turn:
    // the targets trade) or neither (the last frame drawn, drawn again).
    // WRITTEN BY THE PRE-PAINT HOOK (GuiInputHandler::step_canvas_slide) for
    // the frame about to paint, `active` false on every frame with no slide;
    // READ BY THE GL CANVAS (GuiGlCanvas::present_frame's THE SLIDE PASS). A
    // sliding frame owes the column's damage like any other GPU-visible
    // change, declared by its owner (GuiInputHandler::tick_canvas_slide).
    struct Slide {
        bool     active       = false;
        int      axis         = 0;
        GuiRect  rect{};
        float    still_offset = 0.0f;
        float    live_offset  = 0.0f;
        uint32_t lane_word    = 0;
        uint32_t ground_word  = 0;
        int      lane_end_row = 0;
        uint64_t live_id      = 0;
        uint64_t still_id     = 0;
    } slide;
    // THE FRAME'S FADE (architect 2026-12-06; the rule at canvas_scroll.h's
    // THE FADE): `active` whether the frame is a fading one; `rect` the
    // canvas column in surface px (canvas_scroll_rect); `alpha` the incoming
    // picture's, in [0, 1); `still_alpha` the outgoing picture's, in [0, 1],
    // over the outgoing half of a whole fade-through and 0 everywhere else
    // (never both above 0: one picture alone over the ground), and
    // `still_id` the still that picture is — the fade-through's serial with
    // a low byte of 0, by which the GL canvas knows whether the still it
    // holds is this one or must be the last frame drawn, drawn again (the
    // slide's road; 0, no still, on an open's fade); and the plain grounds
    // it fades through, the empty page's own and the slide's gap's along x,
    // each argb32_opaque_word of its palette tone — the lane's word over the
    // surface rows above `lane_end_row` (the waveform's first row, surface
    // px) and the waveform's ground's from it down. WRITTEN BY THE PRE-PAINT
    // HOOK (GuiInputHandler::step_canvas_fade) for the frame about to paint,
    // `active` false on every frame with no fade; READ BY THE GL CANVAS
    // (GuiGlCanvas::present_frame's THE FADE PASS). A fading frame owes the
    // column's damage like any other GPU-visible change, declared by its
    // owner (GuiInputHandler::tick_canvas_fade).
    struct Fade {
        bool     active       = false;
        GuiRect  rect{};
        float    alpha        = 0.0f;
        float    still_alpha  = 0.0f;
        uint64_t still_id     = 0;
        uint32_t lane_word    = 0;
        uint32_t ground_word  = 0;
        int      lane_end_row = 0;
    } fade;
};
GuiCanvasDrawList& gui_canvas_frame();

// THE SINK (the head's ONE SINK, ONE ROAD). Constructed over the frame's list,
// it rebuilds the list's records from empty (the clip is the caller's),
// the generation moved at construction; the plate's
// columns are kept while their revision holds (GuiCanvasDrawList's plate
// payload). rects append in `color` (an authored color, its word as it
// stands); plate the cache's
// published plate at `area` from its `columns` (not rendered: nothing),
// `inks` the published inks (waveform_plate_inks), the grow the seat's
// (plate_grow), the core the plate's own (plate_core);
// blended_rect one Tint record blending THE REAL RECT [x0, x1) x [y0, y1)
// (surface px, doubles) toward `toward` (an authored color, the rects'
// word) at `percent` whole percent (at most 100)
// times each cell's exact coverage (architect 2026-11-14: a line
// at its exact place is this record at 100 percent, the sweep highlight of
// 2026-11-12 the same record at the press's state-layer percent,
// paint_sweep_highlight, the lead-in band at the theme's text highlight's,
// paint_phase_reset_lead_in_band, and the hover line at the hover's
// state-layer percent, render_hover_line) — nothing for an empty rect;
// scrim THE LIST'S SWITCH (the head's THE SCRIM): every record appended so
// far from index `first` on (the first record of the audio, its caller's
// count of the list's records after the ground) marked `under_scrim` and
// the list's header written — the spans
// [wall_lo, lo) and [hi, wall_hi) in surface px as the caller resolved
// them (paint_trim_scrim: ordered, the walls held, at least one span not
// empty), toward `toward` (an authored color, the rects' word) at
// `percent` whole percent; called once a list at most, appending no record.
class GuiCanvasSink {
public:
    explicit GuiCanvasSink(GuiCanvasDrawList& list);
    void rects(std::span<const GuiRect> rs, GuiColor color);
    void plate(const GuiRect& area, const GuiPlateColumns& columns,
               WaveformPlateInks inks);
    void blended_rect(double x0, double y0, double x1, double y1,
                      GuiColor toward, int percent);
    void scrim(std::size_t first, double wall_lo, double lo, double hi,
               double wall_hi, GuiColor toward, int percent);

private:
    GuiCanvasDrawList& list_;
};
