#pragma once
#include "warpmarkers.h"
#include "phaseresetmarkers.h"
#include "warp_frame_map.h"   // WarpFrameMapSegment for target-view waveform
#include "waveform_gain.h"    // WaveformGainCurve, the waveform picture's gain
#include "gui_font.h"         // GuiFont, the face owner's face at a scale
#include "program_spec.h"     // the records of where the program's lengths went
#include "coverage_stamp.h"   // RoundBoxRadii, a flag's corners (FlagHitRect)
#include "gui_theme.h"        // GuiThemeTones, the canvas's row of tones (install_palette, the word readers)
#include "spring_physics.h"   // GuiSpring, a flag's corners in motion (FlagCornerMorphs)

#include <algorithm>
#include <array>
#include <cairo/cairo.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

class GuiAudio;
class GuiCanvasSink;   // the canvas interior's one paint road (canvas_sink.h)
struct DragOverlay;

struct GuiRect {
    int x;
    int y;
    int w;
    int h;
    // Memberwise, for the compares that ask whether a rect moved (the
    // canvas's known-clear record, paint_handler.cpp's on_redraw, among
    // them).
    bool operator==(const GuiRect&) const = default;
};

// Point-in-rect on the tree's ONE containment convention: half-open on both
// axes (>= x, < x + w), so adjacent rects tile with no shared column and a
// zero-width/height rect contains nothing (the cold-stash case). Every plain
// x/y hit test spells itself through this owner; deciders with a fused extra
// condition (an x-only band test, a double-domain rect) keep their own compare
// at the site.
inline bool rect_contains(const GuiRect& r, int x, int y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

// A RECT ON REAL EDGES, in device px: the box of a thing whose place or size
// is a continuous quantity — a level's fill, a scrub's thumb — painted at
// exact coverage. A GuiRect widens to it exactly (every int is a double),
// so a whole box may be handed wherever an exact one is asked for.
struct GuiRectF {
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
    constexpr GuiRectF() = default;
    constexpr GuiRectF(double x_, double y_, double w_, double h_)
        : x(x_), y(y_), w(w_), h(h_) {}
    constexpr GuiRectF(const GuiRect& r)
        : x(r.x), y(r.y), w(r.w), h(r.h) {}
    bool operator==(const GuiRectF&) const = default;
};

// THE HULL — THE ONE CONVERSION FROM AN EXACT RECT TO PIXELS: the smallest
// whole rect that covers it, the floor of its low edges and the ceil of its
// high ones (an empty rect's hull is empty). It is what a damage rect, a
// cull or a scissor asks of a thing painted on real edges, and the damage of
// a thing that moved is its old hull united with its new one.
//
// THE RULE, AND WHAT STAYS WHOLE UNDER IT — THIS LIST'S ONE SEAT (architect
// 2026-11-15, the no-grid arc: "no grid whatsoever. That just one rule for
// everything"; "Only things that are basically impossible to move, like the
// damages and the culls, should stay integer."): WHATEVER IS PAINTED STANDS
// WHERE ITS ARITHMETIC PUTS IT, AT EXACT COVERAGE — no nearbyint, floor,
// ceil or integer division between a continuous quantity and the paint.
// WHOLE, each for its own reason:
//   PIXELS NAMED AS PIXELS — damage rects, culls, scissors, the GL clip,
//     and GuiRect / GuiGlRect as the type of those: they say
//     which pixels are touched, and a pixel is whole. An exact thing's
//     damage is its hull.
//   THE LAYOUT'S BOXES — the lanes, the waveform area and the well's
//     columns: every box
//     another thing is laid out against. Their sizes are whole U through
//     scaled_px (rounded at the element, its own rule, below) or the
//     whole-px hull of a font metric; the rule governs what is painted
//     IN and BESIDE them. A box that is NOT layout — one whose size is a
//     text's own width or whose place is a mark's — takes its exact size and
//     place.
//   AN AUTHORED LENGTH — scaled_px rounds each at the element, so at
//     density 2.0 (200 %) every U is 2 device px and every sum of U is whole;
//     at another density, the tablet's own among them (the GUI scale block
//     below), each element rounds.
//   THE AUDIO'S LATTICE — the plate's bars and columns,
//     painter_quantized_spp, the sixteenth-frame grid, authored frames (whole
//     by their grammar) and the viewport's start (a whole frame).
//   THE CANVAS'S HOLE — the canvas is the GPU's, and the backbuffer over
//     it holds alpha 0 or alpha 255 (canvas_sink.h's THE TRANSPARENCY
//     INVARIANT: the texture's draw is unblended), so an edge at a fraction
//     there would leave a partly covered pixel nothing composites: the
//     hole's own rect — the canvas's paint area (waveform_area) — is whole
//     pixels. What the GPU draws IN it — the plate, its lines — is its own.
// ONE RULED DEPARTURE FROM THE RULE ITSELF (architect 2026-11-29, on the
// waveform stretching at the song's ends as a stock Android list does: "I
// don't care that it's a distortion. I think that's the point of the
// stretch"): on a stretched frame the rows that scroll with the song are
// shown through Android's stretch mapping, so a mark there stands where the
// mapping puts it, for those frames alone. Its owner and its extent are
// GuiGlCanvas::present_frame's THE STRETCH PASS (gl_canvas.cpp).
inline GuiRect hull(const GuiRectF& r) {
    const int x0 = static_cast<int>(std::floor(r.x));
    const int y0 = static_cast<int>(std::floor(r.y));
    if (!(r.w > 0.0) || !(r.h > 0.0)) return GuiRect{x0, y0, 0, 0};
    const int x1 = static_cast<int>(std::ceil(r.x + r.w));
    const int y1 = static_cast<int>(std::ceil(r.y + r.h));
    return GuiRect{x0, y0, x1 - x0, y1 - y0};
}

// Point-in-rect on real edges, the same half-open convention (>= x, < x + w)
// over a real point: adjacent exact rects tile with no shared point and an
// empty one contains nothing.
inline bool rect_contains(const GuiRectF& r, double x, double y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

struct GuiColor {
    double r;
    double g;
    double b;
};

// Build a GuiColor from a 0xRRGGBB word, converting each 8-bit channel to an
// exact [0,1] double — the one road from a byte triple (a word of the
// canvas's row of tones, canvas_tones) to a color. RGB only: the
// palette composites nothing (its head, below), and the renderer hands colors
// to cairo through set_palette_source.
inline constexpr GuiColor hex(uint32_t rgb) {
    return GuiColor{
        static_cast<double>((rgb >> 16) & 0xFF) / 255.0,
        static_cast<double>((rgb >>  8) & 0xFF) / 255.0,
        static_cast<double>( rgb        & 0xFF) / 255.0,
    };
}

// -- Palette ---------------------------------------------------------------
//
// THE SURFACE'S COLORS ARE THE PALETTE'S TONES AND NOTHING ELSE (architect
// 2026-10-04; the split 2026-10-07): THE PALETTE holds every color the
// canvas column draws (the lane's tones, the waveform's canvas, the
// markers' flags, the lead-in band, the playhead, the
// scanner, the sweep highlight and the trim's scrim) — ONE PALETTE, its
// tones the canvas's
// row (GuiThemeTones, gui_theme.h), made at the launch from the theme's
// color roles by the one mapping there (canvas_tones_from_scheme;
// architect 2026-11-29). The keys', the rows' and the pages' colors are the
// Material chrome's own and no field here (architect 2026-11-29). Every
// member and the row's tone that fills it are the fill table
// (kGuiPaletteFill, palette_file.h, the one owner). There is NO LEVEL
// (architect 2026-10-04). Every steady tone is a word of the row, a
// composite (a state layer over a tone) made there by the row's one rule.
// The standing mixes at paint time are between the row's words alone — a
// fading marker flag's fill (and the playhead's line's where it is that
// flag's stem) between its rest and hover
// (StampTone, materials.h) — and the GPU's mixes toward a tone: the sweep
// highlight's state layer, a tint over what stands under it
// (paint_sweep_highlight), the hover line's (render_hover_line), whose bar
// is the same layer laid by the lane's stamp over what stands in the lane
// (CoverageStampPass::round_box's LAYER), and the trim's scrim, the switch
// the first pass's records of the audio take in their own shading, the
// ground's not (paint_trim_scrim).
// EVERY COLOR A PAINTER HANDS CAIRO is one of GuiPalette's fields through
// the one accessor palette() (the flags' tones, the lane's tones — its
// ground, the ruler's digits and dots).
// EVERY MARK PLACED BY TIME stands at exact
// coverage (THE COVERAGE STAMP, cool_edit_paint.h), and THE WAVEFORM
// PLATE'S EDGE is
// antialiased and blended on the GPU (2026-10-30, render_waveform_columns'
// head). NOTHING ASSUMES A DARK GROUND: every antialiased edge, line, tint
// and plate fringe composites over the pixel actually beneath it (the
// list's blend, gl_canvas.cpp), never over a fixed word.
//
// A HEX HERE IS AN sRGB BYTE TRIPLE, AS A SCREENSHOT READ THROUGH ITS
// PROFILE RECORDS IT (architect 2026-10-08: "if I open that image in the
// web browser, it would have the identical color on the GUI") — a palette
// member, the row's word. THE
// TABLET'S WINDOW IS AN ORDINARY sRGB LAYER (GuiPlatform::adopt_window,
// platform_android.cpp) AND NOTHING CONVERTS (architect 2026-11-29): the
// role's bytes are the bytes the window receives, as every Android app
// hands its colors. The compositor converts the layer into the panel's
// Display-P3 output, so a tablet screencap holds P3 bytes under a true
// Display-P3 tag (measured 2026-11-29; tools/mockup/README.md).
//
// NO RELIEF (the flat look, architect 2026-11-01): no edge on the surface
// is raised, sunken or two-toned, and NO LINE STANDS BETWEEN THE LANE AND
// THE CANVAS (architect 2026-12-03: "No border lines, that's good"): their
// two tones part them (THE LANE, below).
//
// THE MAPPING (architect 2026-10-03), field -> what it paints:
//   THE PROGRAM'S the waveform's canvas (THE WAVEFORM, below; the plate's
//                 ink and core are no palette field, the plate taking the
//                 row's two words, waveform_plate_inks) — no line of its own on it (render.h's
//                 NO HORIZONTAL LINE ON THE WAVEFORM);
//                 THE MARKER'S FLAG (architect 2026-12-03) — its three
//                 looks, each a fill, a hovered fill and a text
//                 (`flag_fill`, `flag_hover`, `flag_text` and an inert
//                 segment's `flag_text_inert`; `flag_selected_*`;
//                 `flag_disabled_*`), THE PLAYHEAD'S LINE UNDER A SELECTED
//                 FLAG IN THAT FLAG'S FILL — warp and phase reset alike
//                 (the strike, the warp column's alone, is the invalid mark,
//                 THE MARKER LANE below); `lead_in_band` the phase-reset
//                 lead-in band; the playhead's two tones, `playhead_handle`
//                 — its bar in the lane — and `playhead_line` — its line's
//                 one static tone in the canvas off a selected flag
//                 (2026-11-21; THE PLAYHEAD, below); THE
//                 WAVEFORM'S HOVER (2026-11-21) — `hover_line` the waveform's
//                 hover line and its bar in the lane, a layer at the row's
//                 `hover_line_percent` (2026-12-05; a flag's own
//                 hover its look's hovered fill; a label keeps its ink under
//                 the pen); the `scanner` —
//                 the playback line AND THE ZOOM ANCHOR'S STEM, the stems
//                 that belong to the controls (architect 2026-10-09); and
//                 `sweep_highlight`, the sweep's pressed state layer
//                 (paint_sweep_highlight); and `trim_scrim`, the scrim
//                 over the waveform outside the trim in target view
//                 (paint_trim_scrim, architect 2026-12-03). THE ERASE'S
//                 `face` is the row's body tone `body_face`, the lane's
//                 tone, laid under the lane's own fill (its line of
//                 canvas_tones_from_scheme says where the erase stands).
// THE CANVAS RUNS THE SURFACE'S WHOLE WIDTH (architect 2026-11-19, edge to
// edge; THE WELL'S COLUMNS, waveform_area, main.cpp): its two channels'
// bands meet with no line between them (NO HORIZONTAL LINE ON THE
// WAVEFORM, below), its edges the surface's columns.

// -- THE CHOKEPOINT -----------------------------------------------------------
//
// EVERY AUTHORED COLOR THE SURFACE HANDS CAIRO GOES THROUGH THIS ONE,
// set_palette_source, for the lanes — every word and mark, and every
// surface. It hands the authored sRGB color over as it stands. THE ONE
// OTHER SOURCE IS A MIXED STAMP TONE (StampTone, materials.h — the marker's
// hover fade) on the stamp's cairo road: its one source setter,
// CoverageStampPass::set_tone_source (cool_edit_paint.cpp), sends a plain
// tone through set_palette_source and sets a mix as its word's own bytes,
// the word StampTone's rule makes (each color's word, weighed, rounded
// once), already the window's (a byte n set as n / 255 is the byte cairo's
// fill stores, color_word's arithmetic). No other site calls
// cairo_set_source_rgb(a) itself (none outside render.cpp's bodies and that
// one). The plate's own
// pixels are written as words (argb32_opaque_word), not through cairo. TEXT
// takes its ink from the source this sets: no glyph road sets a color of its
// own (text_shape.cpp draws in the current source), and every text road
// sets its ink, one plain color, through set_palette_source, never a
// surface's.
void set_palette_source(cairo_t* cr, GuiColor c);

// -- THE ACTIVE PALETTE ---------------------------------------------------------
//
// The resolved colors, ONE STRUCT (2026-10-07): the lanes' tones and the
// program's, one field each, and the panel's `face` — every field filled
// off the canvas's row of tones (GuiThemeTones, gui_theme.h, made from the
// theme's color roles) by the fill table, in this struct's order
// (kGuiPaletteFill, palette_file.h, whose static_asserts prove it covers the
// struct exactly); the mapping above says what each paints. Every field is
// a solid byte triple, so the table covers the struct in GuiColors alone.
struct GuiPalette {
    // THE LANES' AND THE LABELS' TONES (materials.h's head owns each rule;
    // their roles the row's, gui_theme.h).
    GuiColor body_face;       // THE BODY TONE (`face` below is this tone)
    GuiColor ruler_dot;       // the ruler's dots
    GuiColor ruler_text;      // the ruler's digits
    GuiColor lane_face;       // THE LANE'S GROUND, both its strips
    // THE PROGRAM'S OWN ELEMENTS — THE PALETTE (palette_file.h's rule). The
    // plate's ink and core are no field: the plate takes the row's two
    // words (waveform_plate_inks below).
    GuiColor waveform_canvas;
    // THE MARKER'S FLAG, its four looks (render.cpp's resolve_flag_face):
    // each look's fill, its hovered, pressed and dragged fills and its text
    // (an inert segment's text beside the plain and the selected).
    GuiColor flag_fill;
    GuiColor flag_hover;
    GuiColor flag_pressed;
    GuiColor flag_dragged;
    GuiColor flag_text;
    GuiColor flag_text_inert;
    GuiColor flag_selected_fill;
    GuiColor flag_selected_hover;
    GuiColor flag_selected_pressed;
    GuiColor flag_selected_dragged;
    GuiColor flag_selected_text;
    GuiColor flag_selected_text_inert;
    GuiColor flag_selected_disabled_fill;
    GuiColor flag_selected_disabled_hover;
    GuiColor flag_selected_disabled_pressed;
    GuiColor flag_selected_disabled_dragged;
    GuiColor flag_selected_disabled_text;
    GuiColor flag_selected_disabled_text_inert;
    GuiColor flag_disabled_fill;
    GuiColor flag_disabled_hover;
    GuiColor flag_disabled_pressed;
    GuiColor flag_disabled_dragged;
    GuiColor flag_disabled_text;
    GuiColor lead_in_band;    // the phase-reset lead-in band (a tint)
    GuiColor playhead_handle;
    GuiColor playhead_line;
    GuiColor hover_line;
    GuiColor scanner;
    GuiColor sweep_highlight;
    GuiColor trim_scrim;
    // THE ERASE'S GROUND (render_background; architect 2026-10-09, Cool
    // Edit's canvas grammar): THE BODY TONE `body_face`, under the lanes'
    // own fills.
    GuiColor face;
};

// THE ONE ACCESSOR every painter reads. The installed palette is file-scope
// state in render.cpp, written by install_palette below alone, at
// gui_main's startup, before the window exists. Before that install it is
// construction state (black), never painted.
const GuiPalette& palette();

// Make THE CANVAS'S ROW OF TONES from the theme's color roles the
// activity sent (set_canvas_scheme, gui_theme.h; the one mapping
// canvas_tones_from_scheme there) and install every color off it: every
// member of the palette, the lanes', the program's and the panel's `face`
// alike, through the fill table (kGuiPaletteFill, palette_file.h, proven to
// cover the struct exactly). A start whose roles were never sent is a
// program bug: one FATAL line written to logcat directly and abort
// (render.cpp's start_fatal), its one tripwire. Its one
// caller: gui_main's startup, before the window and every cache exist, so
// nothing cached is rebuilt. It bumps palette_generation below, its one
// writer: the launch's install leaves the generation past the construction
// state's 0, so no cache's construction-state fingerprint matches a painted
// palette.
void install_palette();

// THE INSTALLED ROW (install_palette's, construction state before it): the
// readers that need the row's sRGB WORD or its number rather than a
// GuiColor — the plate's two inks (waveform_plate_inks below) and the two tints'
// percents (paint_sweep_highlight, paint_trim_scrim).
const GuiThemeTones& canvas_tones();

// THE PALETTE'S GENERATION — a counter install_palette bumps, so a
// cached surface whose pixels carry palette colors keys the palette BY
// FIELD (the flag cache, FlagCache::fp_palette_generation, and the stem
// record its rebuild stages, AppState::staged_marker_stem). The waveform
// plate bakes only its two inks and keys those directly
// (waveform_plate_inks).
uint64_t palette_generation();

// -- THE CANVAS COLUMN: THE LANE, THE RULER, THE PLAYHEAD -----------------------
//
// THE CANVAS COLUMN, ONE LANE OVER THE CANVAS (architect 2026-12-03, on the
// full-page mocks: one lane of 48 dp above the waveform, "Yes, that's a good
// use of space"): THE LANE from the surface's first row — THE RULER'S
// STRIP on top, THE FLAGS' STRIP on its foot (THE SURFACE IS THE CANVAS
// COLUMN, below) — and THE CANVAS under it (THE WAVEFORM block's canvas
// paragraph); FLAT REGIONS, NO RING, NO SHADOW, AND NO LINE IN OR UNDER THE
// LANE: THE LANE AND THE CANVAS SHARE THE PAGE'S SURFACE, NO LINE AND NO
// TONE DIVIDING THEM (architect 2026-12-03: "No border lines, that's good";
// architect 2026-12-04, his pick of the page "that is most maerial spec",
// the canvas on one ground): the ruler's digits and dots and the flags
// stand on the page above the waveform's bars, the lane's 48 U its place
// alone; the lane wears the palette's `lane_face` (colorSurface, the
// canvas's ground, Theme.Warptempo's window background; the rows of keys
// round the canvas stand in the chrome's bands, architect 2026-12-06), and the
// canvas its own member of the same role, `waveform_canvas`
// (gui_theme.h's canvas_tones_from_scheme, materials.h's THE WELL), EDGE TO EDGE (architect 2026-11-19: no side margin): THE LANE AND
// THE CANVAS STAND ON THE SURFACE'S COLUMNS, 0 .. 2303 on the tablet's 2304
// — the waveform area every painter and hit test reads (THE WELL'S COLUMNS
// at waveform_area, main.cpp; THE EDGE RULE at waveform_line_span below).
// The canvas's lines are the waveform's vertical
// 4 U (waveform_line_px);
// no line crosses the lane or parts it from the canvas. THE SURFACE'S ROWS
// ON THE TABLET (200 %; main.cpp's lane table the record): the ruler's strip 0 .. 39, the flags' strip 40 .. 95,
// the canvas 96 to the surface's last row (architect: "waveform height ok to
// take from"; "it's okay if it takes away from the waveform height",
// 2026-11-18).
//
// THE TRIM SHOWS AS MATERIAL'S SCRIM over the waveform's audio outside it,
// the ground undimmed (architect 2026-12-04), in target view alone
// (architect 2026-12-03: "Perhaps just the scrim itself would be enough.
// Yes, that seems to be the material way. The minimum amount needed, plus
// some style"; paint_trim_scrim, paint_handler.cpp), and
// is set by the TRIM lamp's sweep, the trim presets and Reset Trim; nothing
// of it stands in the lane.
//
// THE RULER, IN THE LANE'S TOP STRIP (paint_ruler_row; architect
// 2026-12-03): THE NUMBERS, the digits of the ruler face (GuiFace::Small,
// the system's face at Material's Label Small, gui_font.h's kGuiFaceRoles)
// in `ruler_text` (colorOnSurfaceVariant, Material's lower-emphasis content;
// gui_theme.h), bare, centered on each major's exact place, ON THE LINE-BOX
// BASELINE (ruler_baseline_px, the ruler block below); and BETWEEN THEM THE
// SLIDER'S STOP DOTS, one at each minor's exact place, round, 4 U, in
// `ruler_dot` (colorOutline), their centers on the strip's center row, none
// at a major and none within the clearance of a number (kRulerDotU,
// kRulerDotClearU, the ruler block below); the numbers are the majors and
// the dots the minors ("It really just depends on what material would do").
// Nothing of the ruler stands on the lane's foot.

// THE PLAYHEAD IS THE SLIDER'S HANDLE RUN ON AS ONE BAR (architect
// 2026-12-03; the geometry and the borrowing at render.h's THE PLAYHEAD IS
// THE SLIDER'S HANDLE, below): IN THE LANE a square-topped bar 4 U wide from
// the lane's top to its foot, BEHIND THE FLAGS (paint_ruler_row,
// before the flag blit), in THE PALETTE'S `playhead_handle` (THE PLAYHEAD
// WEARS ONE ROLE IN TWO FIELDS, below), over the ruler's digits and dots —
// it covers what stands under it, the digits included where it stands under a
// label (ACCEPTED, architect 2026-11-04: "timestamp not really important
// for fine tune, just ballpark"); IN THE CANVAS A SOLID LINE, 4 U
// (waveform_line_px, architect 2026-12-03), AT ITS FRAME'S EXACT PLACE
// (architect 2026-11-04; the exact place architect 2026-11-14,
// waveform_line_span; canvas_line, the scanner's form) in THE PALETTE'S
// `playhead_line` (colorOnSurface), down the area's whole height — ONE
// STATIC TONE, opaque on the pixels it covers whole and the same over the
// ink and over the canvas, blended over them by its coverage on the pixels
// its edges cross (architect 2026-11-04, after the measured cost of a
// fading line; render_playhead; paint_playheads); nothing of it is damaged
// at rest. The bar's lane part and the line meet on the lane's last row's
// bottom edge at the same real x edges. Its painted reach in the lane
// (handle_paint_reach_px) is the cull's and the move's damage box's. IT MAY
// STAND ON A MARKER — NO SNAP, NO AVOIDANCE (architect 2026-10-09): ON ANY
// MARKER, selected or not, enabled or disabled, NO BAR STANDS IN THE LANE
// (architect 2026-12-03, of the bar's tip above a flag: "the tip looks
// clipped and odd if i select a marker, then click it again to unselect
// it"; app_state.h's playhead_rests_on_flag, the one predicate, judged as
// painted), and so no grab is published; the flag keeps its own look. ON A
// SELECTED MARKER the line down the waveform is that marker's stem, in its
// flag's fill as painted (architect 2026-12-03: "the only stems ever on
// screen should be 1 playhead stem (or focused marker with stem), the
// scanner, zoom and hover stems"; paint_playheads); on any other place,
// an unselected marker's included, the line wears `playhead_line`.
// THE BAR IS GRABBED AND DRAGGED, as Cool Edit's head is (architect
// 2026-10-09 ~17:40; the bar 2026-12-03): ITS PART IN THE RULER'S STRIP,
// the bar's real interval as painted, published by paint_ruler_row
// (AppState::playhead_handle_hit) and widened kHandleGrabU each side by
// point_on_playhead_handle (input_pointer.cpp), real edges tested with the
// pointer's real place (architect 2026-11-15, the no-grid arc), a flag
// ranking first; a plain press there drags the playhead, every motion past
// the slop the ruler's placement act at the pointer's place
// (ScrollDragState::head_drag). Its rows in the flags' strip are the lane's.
// THE BAR HAS NO HOVER (architect 2026-11-21, of the head it is: "very hard
// to see ... very hard to stably trigger"): it paints `playhead_handle`
// flat and nothing else, and nothing of it is damaged at rest or under the
// pen. A motionless tap on it places the playhead as any ruler tap does;
// the waveform's hover line yields to the playhead's at its place
// (render_hover_line).
// NO HOLD LAMP (architect 2026-10-05): the bar paints the same whether or
// not AppState::camera_hold stands.
// THE PLAYHEAD WEARS ONE ROLE IN TWO FIELDS: `playhead_handle` is its bar
// in the lane, the line's own role (architect 2026-11-21, of the head it
// is: "the triangle for the playhead should probably become the same color
// as the stem"), and `playhead_line` its line, both colorOnSurface
// (gui_theme.h); under a selected marker the line wears that marker's
// flag's fill instead (above; THE MARKER LANE below). THE STEMS THAT BELONG TO THE
// CONTROLS ARE ONE TONE, `scanner` (architect 2026-10-09: "the zoom
// stem and the scanner are both white, which unifies them: the non-playhead
// stems that are related to the controls should be white, and then the
// playhead is [colored]"): THE SCANNER — the moving playback line,
// paint_scanner — a SOLID line 4 U wide over the canvas, at the predictor
// position's exact place (Cool Edit's playback cursor is a solid line; 4
// U, waveform_line_px's rule; the exact place architect 2026-11-14), and
// THE ZOOM ANCHOR'S STEM
// (render_strip_anchor_stem), the same solid line at the pivot's exact
// place; both colorOnSurface, the role that reads on a light and a dark
// ground alike (gui_theme.h).

// -- THE MARKER LANE: A MARKER IS A FLAG ------------------------------------------
//
// A MARKER IS A FLAG (architect 2026-12-03, on the full-page mocks; its
// lengths render.h's A MARKER IS A FLAG block below, its one painter
// paint_cues and its table resolve_flag_face, render.cpp): IN THE FLAGS'
// STRIP, the lane's foot, on the lane's flat `lane_face` (materials.h), ONE
// ROUND BOX the strip's rows whole — its bottom the lane's foot, its LEFT
// EDGE THE MARKER'S EXACT PLACE LESS HALF THE STEM, its bottom-left corner
// SQUARE ON THE MARKER'S PLACE and the other three round — the marker's
// label inside it (THE LABEL FACE, GuiFace::Label, the system's face at
// Material's Label Medium, gui_font.h's kGuiFaceRoles), its pens the
// pad inside the flag's left edge, ON THE FLAGS' ONE BASELINE
// (flag_baseline_px, the line-box rule in the 28 U) — STANDING WITH ITS
// MARK EXACTLY, the flag and its label the marker's exact place plus real
// offsets (architect 2026-11-15, the no-grid arc: "looks better because it
// just feels more cohesive now. The whole thing is just one unit"), NO
// SHADOW (2026-11-02). ONE STEM STANDS ON SCREEN FOR THE MARKERS, THE
// PLAYHEAD'S LINE (architect 2026-12-03: "the only stems ever on screen
// should be 1 playhead stem (or focused marker with stem), the scanner, zoom
// and hover stems"; the trim's two flags carry theirs always, architect
// 2026-12-04, THE TRIM'S TWO FLAGS' THE STEMS): where the playhead rests on
// a SELECTED marker, enabled or
// disabled, its line — a SOLID 4-U LINE (waveform_line_px) centered on the
// frame's exact place, its left edge the flag's, FROM THE FLAG'S FOOT, THE
// LANE'S FOOT AND THE CANVAS'S TOP EDGE, down the canvas's whole height —
// IS THAT MARKER'S STEM, IN ITS FLAG'S FILL AS PAINTED (architect
// 2026-12-03: "Markers should always have the same color stem as their
// head"; paint_playheads, off the stem record, MarkerStem). A selected
// marker the playhead does not rest on carries NO STEM.
//
// THE FLAG CARRIES THE SELECTION, THE PLAYHEAD THE FOCUS (architect
// 2026-11-04 / 2026-11-05, "only 1 playhead onscreen ever"; 2026-12-03, the
// selection Material's filled toggle, its unselected look the tonal
// toggle's): an unselected enabled flag in the secondary-container role,
// its text on-secondary-container, its three corners fully round
// (gui_theme.h's canvas_tones_from_scheme: the tonal toggle's own
// unselected roles, architect 2026-12-04: "tonal. ok to build"); A SELECTED
// ENABLED ONE in
// primary, its text on-primary (architect 2026-12-03: "we should start with
// selected markers get the accent blue. that's certain."), A SELECTED
// DISABLED ONE in the primary-container role, its text on-primary-container
// (architect 2026-12-04, on two full-page mocks: "I approve the mocks. 47
// and 48."), either way ITS THREE ROUND CORNERS SQUARED to the toggle's
// selected shape, the playhead on it or not. The focused member has no paint of
// its own: every click and toggle lands the playhead on it
// (land_playhead_on_marker), and the playhead's line is its stem.
// WARP AND PHASE RESET WEAR THE SAME FLAG: the kind reads from the view that
// lists it — the lane paints the active column's markers alone, the Warp
// and Phase Reset views — and from its label (his one-label rule). THE
// STRIKE IS THE INVALID INDICATOR (architect 2026-10-26 ~15:10: "It's very
// odd having anything but red mean invalid. So I think what we should do is
// have coincident markers be shown as a strike through, which is actually
// effective because that's what happens to them. They become one. Very easy
// to see. So just the strike through on the text"): a coincident WARP marker
// (the same frame or under one millisecond from a neighbor, disabled rows
// counted, the parser's runs — warp_frame_map_view.h's red-flag set,
// architect 2026-11-17; a phase reset is never struck, anything goes on its
// column) LOOKS LIKE ANY OTHER BUT FOR ITS LABEL STRUCK (show_flag_label's
// bar, stock Android's strike-through band, gui_font_strike_band). THE
// TABLE — which look, which shape, which strike, AND WHAT EACH WEARS UNDER
// THE HOVERING PEN (its look's hovered fill on the whole flag and on the
// playhead's line where that is its stem, the label keeping its ink; the gate, the fade, the key and the damage
// AppState::FaceFades' THE MARKER'S FACE) — is resolve_flag_face's head
// (render.cpp), the one resolver every flag goes through.
//
// THE LABEL'S SEGMENTS: the marker's payload label, then — while grid
// iterations paint them — its LOWER and UPPER bound cells, each a segment of
// the same label standing the segment gap past the one before it (a
// history item paints its one or two texts, 2026-11-11), every segment's
// text the label face on the flags' baseline.
//
// THE CROWDING (architect 2026-12-03: "not a problem. The zoom in makes it
// so that that's never an issue"): the flags are laid LEFT TO RIGHT, and a
// flag whose box would run into the next marker's flag ENDS the connected
// button group's space short of it, its two right corners the group's inner
// corner, its label shortened with the truncation marker and then gone; at
// the tightest it is a STUB the stem's width, and a coincident pair's first
// member is a stub under the second's flag, which paints over it (lay_flags
// and lay_flag_label, render.cpp, the rule's statements). So FLAGS DO NOT
// OVERLAP but for that stub, and a flag simply paints over it. The press
// follows the picture (topmost_flag_rect, app_state.cpp): the flag on top
// under the point, the rightmost.
//
// THE STATES (resolve_flag_face, render.cpp, the one table: the selection
// picks the selected shape and, by the disabled axis, the selected or the
// selected disabled tones; unselected, the disabled axis picks the plain or
// the disabled tones; the strike rides every row):
//   UNSELECTED  the plain look, fully round, no stem, the playhead on it or
//             not (architect 2026-11-05);
//   SELECTED  a member of the selection set, enabled or disabled: the
//             selected look, the primary's tones where enabled, the primary
//             container's where disabled (architect 2026-12-04: "A disabled
//             selected marker should look different"), squared either way,
//             the playhead on it or not — AND WHERE THE PLAYHEAD
//             RESTS ON IT (app_state.h's playhead_rests_on_flag, the one
//             predicate, judged as painted), the playhead's line down the
//             waveform is its stem, in its fill as painted, from the flag's
//             foot TO THE CANVAS'S LAST ROW (architect 2026-12-03; MarkerStem,
//             paint_playheads), and no bar stands in the lane (render.h's
//             THE PLAYHEAD IS THE SLIDER'S HANDLE); a coincident stack's
//             selected members on that place give the line the top one's
//             fill, the one painted last. Elsewhere a selected flag has no
//             stem (ADD SEL's set and a sweep's alike: the flags alone). THE
//             WHOLE FLAG AS PAINTED IS ITS MARKER'S PRESS (architect
//             2026-12-03), at rest and selected alike (an open editor is the
//             chrome's: EDITING, below). A history item is one flag and
//             takes the same rule (render_history_diff_flags);
//   STRUCK    the red-flag class (warp_red_flag_set_cached and its
//             phase-reset twin — the coincident run, a warp label ref
//             the render falls back from, and the definitions of a label
//             two live definitions hold, 2026-10-29): its label STRUCK —
//             the bar part of the text, in its ink, in every look. IN THE
//             HISTORY VIEW THE STRIKE MEANS THE TEXT CHANGED and THE
//             DISABLED LOOK MEANS REMOVED (architect 2026-11-11;
//             render_history_diff_flags and resolve_flag_face's history rows
//             own them);
//   DISABLED  Material's disabled state (architect 2026-12-03: "disabled
//             markers are inoperable to the engine not the user, so it's
//             consistent, if perhaps at a stretch"): the flag on-surface at
//             10 % over the lane's tone, its text on-surface at 38 % over
//             that fill (gui_theme.h), UNSELECTED; a disabled marker is
//             selectable (architect 2026-10-07 ~15:10), and SELECTED IT
//             WEARS THE SELECTED DISABLED LOOK (SELECTED, above): the
//             primary-container role, its text on-primary-container, the
//             selected shape, and the playhead's line on it that fill.
// A FLAG'S HOVER IS MATERIAL'S STATE LAYER (architect 2026-11-21; 2026-12-03):
// under the hovering pen, where a tap would act on it, the whole flag and
// its stem where it has one go toward its look's hovered fill over 80 ms and
// back —
// resolve_flag_face's table; the label keeps its ink. UNDER A CONTACT ITS
// HOVER FADES OUT, AND THE FLAG THE CONTACT HOLDS IS PRESSED, THEN DRAGGED
// (architect 2026-12-03: "hover, pressed, dragged are Material's state
// layers (8, 10, 16 % of the content's color over the container); pressed
// and dragged also square the corners"): its look's pressed fill from the
// press on it that acts until the lift or its drag, its dragged fill from
// the drag's start until the lift, both landing at once, on the whole flag
// and its stem where it has one, its three round corners running to the pressed shape
// (kFlagPressedCornerU; FlagCornerMorphs) whatever its selection; the label keeps its ink (AppState::FaceFades' THE
// HELD FLAG, resolve_flag_face's table).
//
// THE PHASE-RESET LEAD-IN BAND on the waveform is ONE TONAL BAND (architect
// 2026-12-03, of the four one-U lines that stood there: "The concept that
// matters is the marker is here and the phase reset has full onset over
// there at a later point ... prioritize material truthfulness"; on the two
// pages drawn for it, "i like tonal band"; paint_phase_reset_lead_in_band):
// one tint over every row of the waveform, both channels, edge to edge in
// height, FROM THE RESET'S EXACT PLACE TO THE SEED GRAIN'S END at its exact
// place (the derivation at GuiPaintHandler::phase_reset_overlay_band), no
// outline and no line at either end — its left edge is the reset's exact
// place, the center of that marker's stem (waveform_line_px: the stem is
// centered on the place), so it stands half the stem right of the flag's left
// edge (A MARKER IS A FLAG: the flag's left edge is the place less half the
// stem); where the playhead rests on the reset, its line, which is that
// flag's stem, covers the band's first half stem (the lines stand over the
// band: build_canvas_list's order). ITS RIGHT EDGE IS WHAT MARKS
// THE FULL ONSET. Its tone is THE THEME'S TEXT HIGHLIGHT, COLOR AND ALPHA
// BOTH THE THEME'S (the palette's `lead_in_band` at the row's
// `lead_in_band_percent`): android:textColorHighlight, Material's and
// Android's own mark for a selected span of content — the tint an editor's
// selected text wears in this app — which on a tablet with dynamic color
// resolves to the system's primary at the library's medium emphasis, 0.6
// (Material Components 1.14.0: the DynamicColors overlay's
// m3_dynamic_dark_highlighted_text and m3_dynamic_highlighted_text, read;
// CanvasScheme.java holds the reading). A BORROWING (THE CANVAS IS OURS AND
// BORROWS): the highlight of a span of text, laid on a span of audio. It
// lies over the plate's ink and its ground alike, under the trim's scrim and
// under every line (build_canvas_list's order); it moves with nothing of its
// own — a dragged reset's band rides the drag frame by frame, an enabled or
// disabled reset gains or loses it at once, and the stretch, a fling and the
// springs carry it as a mark in the song's time. ITS MOTION IS ITS RESET'S
// FLAG'S (architect 2026-12-04, his rule for motion; the planner's reading,
// told to him; Material's Enter and exit, Transitions, Transition patterns,
// read: "This pattern is used to introduce or remove a component on the
// screen."): where its flag ENTERS (a drop that makes the focused reset, an
// undo or a redo that adds it) the band expands out of its reset's place
// toward the grain's end on the enter's own share, and where it EXITS (a
// delete of the focused reset, a restore that removes it) it collapses back
// into its place on the exit's share, ending at its first crossing; THE
// LANE'S SWITCH carries it on the lane's share (the column's switch, a
// restore into the phase-reset column, the history view's edges); A MOVE
// places it at its flag's shown place, frame by frame, band, flag, stem
// and line one thing. THE SHARE NEVER CARRIES IT PAST ITS FULL ONSET: the
// fast spring's overshoot is held at its extent, as a flag's is held inside
// its room. A CHANGE OF FOCUS with no flag in motion is AT ONCE, a change of
// state (Motion, How it works, read: "Effects spring tokens are used to
// animate properties such as color and opacity animations, where there
// shouldn't be any overshoot"; the canvas has no fade and invents none). THE
// DECISION IS AT ONCE: the band's gates are the decision's
// (phase_reset_overlay_band: which reset, its two places), and Space's
// lead-in launch and the selection's mirror read the selection's own state
// at once, without the painter's geometry gates
// (phase_reset_lead_in_launch_offset, Selection::phase_overlay_subject);
// its motion is presentation alone, the one reader of the flags' records
// for it GuiPaintHandler::lead_in_band_shown, which applies the viewport's
// gates to the places it shows, a band whose reset or column left the lane
// collapsing from the band as last painted (its painter's record,
// `band_painted_`) under the map it was painted under, else leaving at once
// with the re-render. THE COST: the band stays one tint record of the
// canvas list (GuiCanvasSink::blended_rect), its two edges moved frame by
// frame — no shader, no layer, no pass — and the tick declares the
// waveform's area while it moves (GuiInputHandler::tick_flag_move); at rest
// nothing. WHOSE (the band's gates,
// all at phase_reset_overlay_band): THE FOCUSED RESET'S ALONE — the phase
// view's last-selected reset, enabled, with at most one marker selected, in
// target view, outside the history view; a coincident one's too; a
// disabled reset paints none.
//
// EDITING: THE EDITORS ARE THE MATERIAL CHROME'S (architect 2026-11-29,
// the port to real Material 3 components; the EDITOR section,
// ui_snapshot.cpp's write_editor): the lane paints nothing of an open
// editor, the edited marker standing in its resting look under the
// editor's dialog. A refused commit leaves the editor's text as it stands
// and the refusing owner's sentence stands on the field's own error line
// (GuiInputHandler::on_ui_command's editor arm).
//
// THE HISTORY VIEW'S DIFF FLAGS are flags of their own three kinds, ONE FLAG
// AN ITEM (architect 2026-11-11, again 2026-12-03: "that's how it works
// today, and that's how it should work when we implement it";
// HistoryDiffFlag, render_history_diff_flags own the rule): a REMOVED item
// in the disabled look, its label struck; an ADDED item in the plain look,
// plain; a CHANGED item in the plain look, its older text struck and its
// newer text plain beside it in one flag — each side's label its flag text
// with the `#` where that line is disabled and no sign (history_diff_label,
// paint_handler.h; architect 2026-10-26: "those are always hard to see
// anyways at the font size. A strike through is easier to see"). The view's
// focus or selection selects an item as the live lane's selection does, the
// removal reading as the disabled axis: a selected ADDED or CHANGED item
// wears the SELECTED LOOK, a selected REMOVED item the SELECTED DISABLED
// LOOK, its label still struck, the selected shape either way (architect
// 2026-12-06: "in history, markers that have been removed have a selected
// color that's too bright"; resolve_flag_face's history rows), and the
// playhead's line on it is its stem (the live lane's rule).

// -- THE WAVEFORM ------------------------------------------------------------
//
// THE WAVEFORM IS THE PROGRAM'S, A CANVAS UNDER ONE INK (the
// `waveform_canvas` and `waveform_ink` tones, colorSurface and
// colorSecondary): with the magnification lamp dark the plate is the raw bar
// alone in the ink; lit, the plate is ONE WAVE, THE LEVELLED BAR IN THE INK,
// ITS COLOR THE `waveform_core` TONE INSIDE THE CORE'S BAND (architect
// 2026-12-07; the rule is at render_waveform_columns' declaration, THE
// VISUAL MAGNIFICATION and THE CORE; the core architect 2026-11-04, again
// 2026-12-03; antialiased with the wave on the GPU) — colorOnSecondary on
// the colorSecondary ink on the colorSurface canvas (the roles' reasons at
// their lines of canvas_tones_from_scheme, gui_theme.h). THE PLATE WEARS THE INK
// AND THE CORE AS PUBLISHED (the sink writes their words, GuiCanvasSink::plate),
// so the pair rides the cache's fingerprint (waveform_plate_inks) and
// publishes with the plate; the canvas is laid live under the plate's
// transparent gaps (render_canvas).
//
// THE CANVAS IS COOL EDIT'S (architect 2026-10-09):
// THE WAVEFORM AREA IS THE CANVAS'S INTERIOR AND THE WELL'S COLUMNS (the
// canvas-column paragraph above; waveform_area, main.cpp; architect 2026-11-03), so
// every column mapping, hit test and damage box reads the interior and the
// canvas reads the well's whole width with the ground directly beside it.
// THE ORDER, bottom to top: UNDER THE WAVEFORM, render_canvas's
// `waveform_canvas` fill — NO GRID LINES (architect 2026-11-29) and NO
// HORIZONTAL LINE (architect 2026-12-03; NO HORIZONTAL LINE ON THE
// WAVEFORM, below); then THE WAVEFORM'S PLATE (antialiased, its soft edge
// blended over the canvas, render_waveform_columns' head), wearing its ink
// and, lit, its core alone; then THE PHASE-RESET LEAD-IN BAND (the
// marker-lane paragraph's last above), a tint over the plate and its
// ground, and THE TRIM'S SCRIM (paint_trim_scrim), the switch the plate
// and the band take in their own shading, the ground undimmed; then THE
// WAVEFORM'S
// HOVER LINE,
// the first vertical line, under every other (ITS ORDER at
// render_hover_line below); then the trim's two stems (THE TRIM'S TWO
// FLAGS' THE STEMS below); then the playhead's line (a selected flag's
// stem where it rests on one), the scanner and the zoom anchor; and LAST, while a sweep's
// pointer is down, THE SWEEP HIGHLIGHT (paint_sweep_highlight, architect
// 2026-11-12: a state layer over everything in the waveform area — the
// canvas, the ink, the core, the two tints and every line above them) (build_canvas_list's order). With no audio loaded — no
// source, or a load running — the canvas alone is the area's picture
// (build_canvas_list's `plate_branch`).
// NO VERTICAL GRID (architect 2026-10-09: Cool Edit's verticals on the
// ruler's major ticks "compete" with the markers — "drop them"). HIS
// PRINCIPLE, recorded
// here: "accuracy is what applies to the conversion from Cool Edit Pro, and
// accuracy is lower priority than usability" — Cool Edit's rule yields
// where usability says so, while "truthfulness applies to the way we
// interact" (an invisible hit box is untruthful; on screen is as painted).
// The waveform's plate is drawn over the ground. Each
// channel's band and zero are the plate's own (waveform_channel_band
// below). THE CHANNELS FILL THE CANVAS (architect 2026-10-09, "remove", the
// channels top to bottom): each takes the canvas's height halved and
// floored, channel 0 from the canvas's first row and channel 1 directly
// under it (an odd remainder the canvas's last row, below channel 1, no ink
// reaching it), with NO INSET above or
// below — the playhead's bar and the markers' flags stand in the lane above
// the canvas, so nothing needs one; the playhead, the lead-in band and the
// scanner paint over
// the ink there as they do everywhere on the canvas. The leveler's headroom
// (waveform_gain.h's constants: its target, and the inner bar's foreground
// half) is the only thing keeping the peaks off the edges; an outer bar the
// clamp clips flat (the loud body, accepted there) stands on its band's edge
// row — against the other channel's band or the canvas's edge. NO
// BOUNDARY LINES (architect 2026-10-09, "we have very limited vertical real
// estate"): Cool Edit's Bndy clip guides are not drawn. NOTHING STANDS
// BETWEEN THE CHANNELS (architect 2026-12-03; NO HORIZONTAL LINE ON THE
// WAVEFORM, below). THE PLAYHEAD'S LINE and the
// scanner span the canvas's whole height; THE ZOOM ANCHOR'S STEM spans it
// too.

// THE PLATE'S TWO BAKED INKS, as words: the plate cache's fingerprint field
// that carries the active ink and core to the paint (the draw list's plate
// records, GuiCanvasSink::plate; the waveform worker computes bounds alone
// and never sees them), the row's two tones (canvas_tones()'s
// `waveform_ink` and `waveform_core`, gui_theme.h), the sRGB words
// (0xRRGGBB) as they stand, which the sink writes as they come.
struct WaveformPlateInks {
    uint32_t ink_rgb  = 0;
    uint32_t core_rgb = 0;
    bool operator==(const WaveformPlateInks&) const = default;
};
WaveformPlateInks waveform_plate_inks();

// -- GUI scale ---------------------------------------------------------------
//
// THE PRODUCT'S ONE SCALE AXIS IS THE DISPLAY'S DENSITY (architect
// 2026-11-29: "Material's default scale"): an integer PERCENT, the device
// px per U, where ONE U IS ONE dp — Android's density-independent pixel —
// so the percent is the display's density (DisplayMetrics.density, device
// px per dp) times 100, rounded to the nearest whole percent (2026-11-30).
// THE TABLET RUNS AT DENSITY 2.5 SINCE 2026-12-29, so at 250, one U 2.5
// device px (architect, of the system's Screen zoom at its largest notch: "I
// think I'll just leave it set at max and keep it there"). THE APP'S NUMBERS
// WERE MEASURED AT DENSITY 2.0, 200, the Screen zoom's middle notch (a 16-U
// glyph = 32 device px there): a device-px figure this tree states at density
// 2.0 or at 200 % is that density's. No key sets it and no setting edits it.
//
// THE ROAD (2026-11-30): the activity reads its density in onCreate and
// sends it down BEFORE THE LOOP THREAD EXISTS (the JNI contract's
// nativeDisplayDensity, android_bridge_glue.cpp's head), which stores it
// through set_display_density below; gui_main's start, before the window
// exists, APPLIES it (set_gui_scale_percent(display_density_percent())),
// the ONE APPLICATION POINT, so the first configure and the first painted
// frame are at the display's scale. A CHANGE OF THE SCREEN ZOOM IS A NEW
// LAUNCH: it relaunches the activity, whose destroy ends the process
// (AndroidManifest.xml's activity owns the statement; architect 2026-12-29),
// so the density never changes under a running process. The current value lives as file-scope state
// in render.cpp.
//
// EVERY PAINTED DIMENSION IN THE TREE RIDES IT through scaled_px, below,
// where the unit and the rounding rule are stated.
void   set_gui_scale_percent(int percent);

// THE DENSITY'S ONE WRITE (render.cpp): the display's density as the
// activity read it, stored as its percent (rounded to the nearest whole
// percent), called by the native nativeDisplayDensity on the UI thread
// before nativeCreate creates the loop thread — the thread's creation is
// the happens-before for every read, so no lock and no atomic
// (set_canvas_scheme's shape, gui_theme.h).
void   set_display_density(double density);

// THE PERCENT THE DENSITY GIVES, gui_main's one read for its application
// above. A start whose density was never sent is a program bug: this is its
// one tripwire, a FATAL line written to logcat directly and abort
// (render.cpp's start_fatal).
int    display_density_percent();

// THE LIVE PERCENT ITSELF, for the one thing a factor cannot serve: a CACHE
// FINGERPRINT FIELD. The scale is an input to pixels the way a line width or
// a gain field is, and a fingerprint keys its inputs BY FIELD rather
// than through whatever else happens to move with them — an integer percent is
// what makes that compare exact, where the factor is a double and a derived
// dimension is a coincidence. Nothing paints through this: every painted
// dimension goes on reading gui_scale_factor / scaled_px.
int    gui_scale_percent();

// Scale factor s = the percent / 100, device px per U (device px per dp:
// the display's density itself, to the whole percent).
double gui_scale_factor();

// THE WAVEFORM PLATE'S GROW'S SEAT (architect 2026-10-31; THE GROW below,
// after kWaveformSubcells, is the one statement): THE GROW DRAWN at this
// density (architect 2026-12-10; waveform_grow_drawn below, the one owner of
// the arithmetic), in QUARTERS OF A
// DEVICE PX — one subcell each on the 4x grid, so the value is the plate
// shader's GROW constant as it is — read by the canvas sink alone, which
// stamps it on the frame's draw list at every rebuild
// (GuiCanvasDrawList::plate_grow, canvas_sink.h), the GL canvas rebuilding
// its list program, whose source the grow is baked into, at the first draw
// of a list carrying another number (GuiGlCanvas::present_frame; the
// specialization rule at kListFragmentShader's head, gl_canvas.cpp,
// 2026-10-31 afternoon). The scale seat's shape — file-scope
// state in render.cpp — WRITTEN ONCE PER PROCESS, by gui_main's start before
// the window exists (the grow drawn at the launch's density, which the
// process keeps); nothing writes it later. The construction state is the
// grow at the design density (kWaveformGrowQuartersAtDesignDensity, 1 px),
// so where the grow drawn is that grow (density 2.0, and the tie at 1.75)
// the write changes nothing; where it differs the GL canvas rebuilds its
// list program once, at the first draw of a list holding any record, the
// ground's included, before any plate.
void set_waveform_grow_quarters(int quarters);
int  waveform_grow_quarters();

// THE PLATE'S FADE START (architect 2026-11-14; THE FLOOR, THE WHOLE
// DOUBLING: "Wouldn't it be better to have a continuous fade motion"; THE
// NUMBER, architect 2026-11-22: "one is the ideal and it works well"): F,
// the bar width in DEVICE PX at which the finer level starts to appear,
// held in HUNDREDTHS of a device px — 100, ONE DEVICE PX, so the band runs
// from the landing on one level to the switch to the next (the rule at
// waveform_fade_band below, THE PLATE'S BARS' fade band). A start under 1
// would name a bar width no rung draws (a main rung's bars are a px or more
// wide); 2, the switch width, would be a band of no length (render.cpp's
// static_assert binds F under the switch). Read by waveform_fade_band
// alone, so the plate's render carries no fade input and its fingerprint
// no fade field.
inline constexpr int kWaveformFadeHundredths = 100;

// A FACE AT THE LIVE SCALE (gui_font.h): what every painter and every seat
// asks for its text — the use, with the current scale its line box in U is
// stated at; its em is the face's own, fixed at the install
// (gui_font_em_px). THE ONE ROAD a GuiFont is built
// by (GuiFont's own paragraph).
inline GuiFont gui_font(GuiFace face) {
    return GuiFont{face, gui_scale_percent()};
}

// One authored length in U -> device pixels, the ONE conversion every
// scaled dimension in the tree takes, AS ANDROID CONVERTS dp TO px
// (architect 2026-11-30, stock where Android has a value;
// TypedValue.complexToDimensionPixelSize): f = authored × percent / 100,
// ROUNDED HALF AWAY FROM ZERO ((int)(f + 0.5) for f >= 0, (int)(f - 0.5)
// below), and A NONZERO LENGTH THAT ROUNDS TO 0 IS ONE PIXEL (1, or -1 for a
// negative one; 0 stays 0). At density 2.0 every whole U is a whole px
// either way; a length differs from round-half-to-even only where authored ×
// density lands exactly on a half (an odd U at 1.5 or 2.5: at hdpi 3 U is
// 5 px, not 4, and at the tablet's 2.5 1 U is 3 px, not 2), and the one-pixel
// rule only under a density of 0.5, which Android names none of.
//
// THE UNIT (architect 2026-11-05: "do the rebase to 200%. output should be
// pixel identical"; "seems odd to use 300% and 2dpx"; architect 2026-11-29:
// "Material's default scale"): ONE U = ONE dp (one device px at 100 %; 2
// device px at density 2.0; the tablet's own density is in the GUI scale
// block above). A Material number in dp
// is a number of U as it stands. EVERY AUTHORED LENGTH IS A
// WHOLE U (an integer); the waveform's vertical lines are 4 U
// (waveform_line_px below). A FACE'S
// EM IS NO LENGTH: it is its source's exact number, never rounded, and of
// the text's geometry only the line's box is whole U (gui_font.h's head,
// architect 2026-11-26). NO EXCEPTION AMONG THE LENGTHS: the gesture
// thresholds are whole U too (kRulerMinMinorPitchPx 14 in
// paint_handler.cpp, kNavZoomPxPerLevel 218 in app_state.h, each rounded
// up from a half U, architect 2026-11-05:
// "round each up"), each seat naming its one-device-px consequence. 300 %
// is never proposed again (closed_questions.md).
//
// ROUNDED AT THE ELEMENT, NEVER AT THE SCALE, AND A COMPOSITE IS BUILT FROM
// ITS ROUNDED PARTS (architect 2026-10-02): a length that is the sum of
// elements — a button case, a lane's height, a row's walk — is the sum of
// each element's own scaled_px, never one scaled_px of the sum (a toolbar
// case is rounded offset + rounded glyph + rounded offset), so every element
// paints at the size it paints alone and the composite is exactly its parts.
// Stated here and nowhere else; every composite in the tree follows it.
//
// Every scaled accessor below (and the painters' own lengths in
// paint_handler.cpp / render.cpp) spells its conversion through this pair
// rather than open-coding the multiply; the DOUBLE-domain readers — the
// face metrics (gui_font.h: a font quantity is not a grid point, rounded at
// the seat that reads it) and the ruler's unrounded pitch compare — are a
// different concept and deliberately do not come through here. THIS IS THE
// ONE ROAD: every U-authored constant in the tree (`k…U`, program_spec.h's
// fields) and every `k…Px` constant scale through
// it alike.
inline int scaled_px(double authored) {
    const double f   = authored * gui_scale_factor();
    const int    res = static_cast<int>(f >= 0.0 ? f + 0.5 : f - 0.5);
    if (res != 0) return res;
    if (authored == 0.0) return 0;
    return authored > 0.0 ? 1 : -1;
}
// The floored form: `floor_px` is the PER-METRIC minimum the accessor states,
// so a small factor cannot zero a structural dimension. Each floor is a
// constructive domain invariant: it never refuses and clamps no setting.
//
// THE FLOORS KEEP A SURFACE AT ANY DENSITY: the conversion above already
// keeps every nonzero authored length at least one pixel (stock's rule), so
// a floor of 1 is met by construction on a positive length and a floor
// above 1 is the one that binds; the floors are domain invariants, not
// guards. A metric whose authored value may legitimately vanish floors at 0
// and says so at its own accessor.
inline int scaled_px(double authored, int floor_px) {
    const int v = scaled_px(authored);
    return v < floor_px ? floor_px : v;
}

// The outer (window-edge) gap between each strip's edge-most lane and the
// window edge, and the waveform-side gap between the innermost lane and the
// waveform. Stays a compile-time zero under scaling — zero is
// scale-invariant — so the lanes pack tight against the window edges and the
// waveform. The constant survives so the gap reappears structurally if it is
// ever un-zeroed (the strip lane-stack geometry in main.cpp carries it).
// (IT IS READ UNSCALED at the lane stack, which is exact while it is 0.0 and
// would be a latent bug the moment it is not: an authored length must go
// through `scaled_px`. Recorded 2026-09-02 rather than pre-emptively wrapped —
// the wrapper would be dead arithmetic on a zero, and un-zeroing the constant
// is the edit that has to add it. `kRowGapPx` below carries the same note.)
constexpr double kFlagBottomLiftPx = 0.0;

// Fixed-pixel mirrored strip lane grid. G is the single tunable inter-lane gap
// between each adjacent lane pair within a strip. One named constant, one
// place to change it. It is 0 — the lanes of each strip touch, and the
// waveform-side and outer (window-edge) gaps (both kFlagBottomLiftPx, also 0)
// vanish, so lanes and strips pack tight against each other and the window
// edges. Stays a compile-time zero under scaling — zero is
// scale-invariant.
// Read unscaled like its sibling above, exact at 0.0 and owing a `scaled_px`
// the moment it is un-zeroed (the note at kFlagBottomLiftPx).
constexpr double kRowGapPx = 0.0;

// Defensive window floor (a conservative 640x480 minimum), enforced by an
// internal clamp in the geometry helpers so the waveform arithmetic is always
// valid regardless of what size the window reports. Not sized to fit
// content (nobody authors at 640x480).
constexpr int kMinWindowWidthPx  = 640;
constexpr int kMinWindowHeightPx = 480;

// THE UNIT IS ONE U (its one statement at scaled_px above; the rebase to
// 200 %, architect 2026-11-05): every `k…U` constant a whole number of U,
// every length through scaled_px, rounded at the element (a face's em is
// its source's exact number and no length, gui_font.h's head, architect
// 2026-11-26); at density 2.0 one U is 2 device px (the tablet's own density
// is in the GUI scale block above).
// THE LINE RULE (architect 2026-11-04, the unit; the width 2026-12-03): THE
// CANVAS'S LINES ARE THE WAVEFORM'S VERTICAL LINES — the playhead's line
// (a selected marker's stem where it rests on one), the scanner, the hover
// line and the zoom anchor's stem — FOUR U, waveform_line_px below, ROUNDED AT THE ELEMENT,
// FLOORED AT ONE DEVICE PX. The plate draws no line,
// and no line crosses the lane or stands between it and the canvas
// (architect 2026-12-03; THE CANVAS COLUMN's paragraph above).
// Everything else keeps scaled_px, AREAS:
// the lane's strips, the ruler's dots, the bars and the flags.
// A LINE PLACED BY TIME IS CENTERED ON ITS EXACT PLACE at each pixel's
// exact coverage (architect 2026-11-14): on its frame, the pixel boundary
// (architect 2026-11-06) — the rule's one statement at waveform_line_px
// below, its paint waveform_line_span.

// THE SURFACE IS THE CANVAS COLUMN (architect 2026-11-29, the port to real
// Material 3 components: the chrome's two rows of keys are Material views
// above and below it, MainPageSurface.java, and the window's surface holds
// what C++ paints; ONE LANE, architect 2026-12-03): THE LANE — THE RULER'S
// STRIP over THE FLAGS' STRIP, no row between or around them — FROM THE
// SURFACE'S FIRST ROW (main.cpp's lane table), its foot the waveform's top
// with no gap, THE WAVEFORM taking every row under it to the surface's foot
// (the palette block's canvas-column paragraph owns the look; every length
// is derived here at the element through scaled_px — the faces' own metrics
// for the text's line boxes). IN U FROM THE SURFACE'S TOP, the device rows
// the tablet's at 200 %:
//   THE RULER'S STRIP  20 U (ruler_h_px: kRulerU, the digits' line box
//              and the dots centered in it): U 0..19, device rows 0..39.
//              The playhead's bar stands from U 2 through the flags'
//              strip's foot, behind the flags (render.h's THE PLAYHEAD IS
//              THE SLIDER'S HANDLE). The trim's two flags stand in it,
//              its rows whole, over the digits and dots (THE TRIM'S TWO
//              FLAGS).
//   THE FLAGS' STRIP   the marker lane of the code's names (top_marker_row_area),
//              28 U (marker_lane_h_px: kMarkerLaneU, every flag its
//              rows whole): U 20..47, device rows 40..95.
//   THE CANVAS the waveform, from U 48 (device row 96) to the surface's
//              foot.
// 48 U above the waveform (architect 2026-12-03: "Yes, that's a good use of
// space"). The lane wears one tone, `lane_face`, across the surface's
// whole width (edge to edge, 2026-11-19), and NO LINE STANDS ON THE
// SURFACE'S FIRST ROW, ITS LAST, OR BETWEEN THE LANE AND THE CANVAS: the
// column's outer edges are the chrome's rows', and the lane's foot is no
// edge on screen, the canvas wearing the lane's tone (the canvas-column
// paragraph above).
//
// THE LINE-BOX RULE (architect 2026-11-19, what the approved pictures
// show): in a box `box_w` U tall standing at
// `box_y`, THE FACE'S LINE BOX (gui_font_line_box_u: its ascent and descent
// at the em in U, each rounded up; the face is the system's and the em
// follows the system's font scale, so the box's numbers are read, never
// stated) IS CENTERED, its top
// floor((box − line) / 2) U down — above the box's top where the line box
// is the taller — and THE BASELINE IS THE ASCENT UNDER
// THAT — one whole-U offset through scaled_px, so on the tablet a whole
// device row. Its readers: the ruler's digits
// (ruler_baseline_px) and the flags' labels (flag_baseline_px).
double line_box_baseline(const GuiFont& font, double box_y, int box_w);
// THE RULER'S STRIP, kRulerU = 20 U, AN AUTHORED HEIGHT (architect
// 2026-12-03: the lane's two strips, the ruler's 20 dp on top): 40 device
// rows on the tablet at 200 %. Its digits are the Small face (gui_font.h:
// the system's face at Material's Label Small). THE BASELINE by the
// line-box rule (line_box_baseline): the face's line box centered in the
// 20 U, the baseline the ascent under its top. The dots stand on the
// strip's center row (the dots' block below).
inline constexpr double kRulerU = 20.0;
inline int ruler_baseline_px() {
    return static_cast<int>(line_box_baseline(gui_font(GuiFace::Small), 0.0,
                                              static_cast<int>(kRulerU)));
}
inline int ruler_h_px() {
    return scaled_px(kRulerU, 1);
}
// THE RULER'S DOTS (architect 2026-12-03: the numbers are the majors, the
// dots the minors, "It really just depends on what material would do"). A
// BORROWING FROM MATERIAL'S SLIDER: its STOP INDICATORS, kRulerDotU = 4 U,
// ONE SIZE, ROUND (the Sliders specs' tokens, read in the spec's pages in
// hand: "Slider stop indicator size 4dp"; the library's
// m3_comp_slider_stop_indicator_size, 4dp, and BaseSlider's stop paint,
// stroke width that size with a round cap, read in Material Components
// 1.14.0), here with no slider and no snap — the stops mark the ruler's
// round times and select nothing (the spec says of stops "Avoid having too
// many", which the ruler's pitch rule keeps: no two minors closer than
// kRulerMinMinorPitchPx, paint_handler.cpp). 8 device px at density 2.0,
// through scaled_px; THE DOT IS A DISC 4 U ACROSS, every corner's
// radius half of it (CoverageStampPass::round_box), ITS CENTER AT ITS
// MINOR'S EXACT PLACE ON THE STRIP'S CENTER ROW, at exact coverage, cut at
// the canvas's columns as every mark is. NO DOT UNDER A NUMBER:
// kRulerDotClearU = 6 U, the clearance a dot's whole disc keeps from every
// number's run (its advance box), A BORROWING FROM THE SAME SLIDER: the
// space it keeps either side of its handle ("Slider active handle leading
// space 6dp" and "trailing space 6dp", the same tokens, read; the
// library's m3_comp_slider_active_handle_leading_space, 6dp, its
// thumbTrackGapSize) — a dot that would stand nearer is not drawn; and none
// at a major, where the number stands.
inline constexpr double kRulerDotU      = 4.0;
inline constexpr double kRulerDotClearU = 6.0;
inline int ruler_dot_px() {
    return scaled_px(kRulerDotU, 1);
}
inline int ruler_dot_clear_px() {
    return scaled_px(kRulerDotClearU, 1);
}
// THE PLAYHEAD IS THE SLIDER'S HANDLE (architect 2026-12-03, his pick on a
// full-page mock: "The playhead is from the spec. That's good"). A
// BORROWING FROM MATERIAL'S SLIDER (the Sliders tokens, read in the spec's
// pages in hand: the handle 4dp wide and 44dp tall, its ends round, in the
// primary role): ITS WIDTH ALONE, in the playhead's own colorOnSurface
// (`playhead_handle` in the lane, `playhead_line` down the waveform), RUN ON
// DOWN THE CANVAS AS ONE BAR; the handle's round end is not taken. ONE BAR,
// 4 U WIDE (waveform_line_px, the canvas's lines' width), CENTERED ON THE
// PLAYHEAD'S EXACT PLACE, from THE LANE'S TOP, where the lane meets the top
// row of keys, to the canvas's foot, ITS TOP SQUARE (architect 2026-12-06,
// his pick of three full-page mocks: "it feels like it's filling up the
// whole area that it can, and it sort of implies that there may be more
// going on up above"; no head of any shape) and no break at the lane's
// foot: the lane's rows are the CPU's (a square box of the coverage stamp,
// paint_ruler_row) and the waveform's rows the GPU's line (render_playhead),
// the two meeting on the lane's last row's bottom edge at the same real x
// edges (waveform_line_span's). The slider's handle stands 44 dp in a taller
// track; the lane is 48 U, and the bar takes the handle's width and the
// lane's whole height, so it rises above every flag (the flags' strip is
// the lane's lower 28 U) and reads as the handle.
// IT ALWAYS STANDS BEHIND THE FLAGS (architect 2026-12-03: "the playhead
// always goes behind. And the fact that it rises above the markers means it
// can safely go behind and not get lost"): painted in the ruler's pass,
// before the flag blit (GuiPaintHandler::on_redraw's paint order), so a flag
// over it covers it — no cut, no ring. RESTING ON ANY MARKER THERE IS NO
// BAR IN THE LANE (architect 2026-12-03, of the tip above a flag: "the tip
// looks clipped and odd"; app_state.h's playhead_rests_on_flag, judged as
// painted), and on a selected one the line down the waveform is that
// marker's stem in its flag's fill (paint_playheads). THE TRIM'S FLAGS in the
// ruler's strip stand over the bar too (THE TRIM'S TWO FLAGS, below), and on
// a selected one the playhead rests on the bar stands in the flags' strip
// alone, in that flag's fill, the line its stem (paint_ruler_row). THE
// HOVER'S BAR is the same shape in the hover line's layer
// (render_hover_line). THE PLAYHEAD ALONE NEVER SLIDES (the order of
// authority's answer, 2026-12-04: the canvas borrows the handle, and Material
// gives the handle no motion): a walk key, a skip, a tap move it at once, as
// Material's own Slider moves its handle — the spec describes no motion of
// the handle
// (Sliders, read in the pages in hand: "The handle moves to the selected
// location"), and the library's BaseSlider (1.14.0, read in its bytecode
// 2026-12-04) has no animator of the thumb's place: its only animators are
// the value labels' (labelsInAnimator, labelsOutAnimator), and
// setValuesInternal ends in postInvalidate. WHERE ITS LINE IS A MOVING
// FLAG'S STEM it moves with its flag, flag, stem and line one thing
// (FlagWidthMotions' A MOVE, below; playhead_rides_move, app_state.h); AND
// UNDER THE MAP'S BLEND it rides the picture, standing on its instant's
// place as shown — on its flag's, where it rests on one — and never off
// the music it marks (canvas_scroll.h's THE MAP'S BLEND;
// playhead_rides_map_blend, app_state.h): the cursor itself moved at once.
inline int waveform_line_px();   // the canvas's lines' width, below
// THE BAR'S PAINTED REACH IN THE LANE, ceil(t / 2) + 1 EACH SIDE of its
// column, t its width (waveform_line_px): the bar stands on the real interval
// [x − t / 2, x + t / 2] with x within half a px of its column `col`, so the
// pixels it can touch are the columns [col − ceil(t / 2) − 1, col + ceil(t /
// 2) + 1) — 5 each side on the tablet. ITS READERS, every CULL AND DAMAGE
// BOX OF THE BAR: the lane's one box (GuiPaintHandler::lane_handle_box, the
// playhead's bar's cull and the hover's bar's cull, record and damage),
// the playhead's line's cull (render_playhead) and its damage box
// (playhead_invalidate_rect, main.cpp), so no repaint is narrower than what
// the bar painted.
inline int handle_paint_reach_px() {
    return (waveform_line_px() + 1) / 2 + 1;
}
// THE BAR'S GRAB, its part in THE RULER'S STRIP ALONE (architect
// 2026-12-03; the head's drag, point_on_playhead_handle): the bar's real
// interval widened kHandleGrabU each side, over the bar's rows of the ruler
// strip, tested with the pointer's real place. 2 U each side and no more:
// the pen needs no more (its target's size is nearly irrelevant; reach speed
// counts), and the bar's rows in the flags' strip are the lane's (a flag
// over it takes its own press; the empty lane places the playhead).
inline constexpr double kHandleGrabU = 2.0;
inline int handle_grab_px() {
    return scaled_px(kHandleGrabU);
}

// A MARKER IS A FLAG (architect 2026-12-03, each line his pick on a
// full-page mock; the look and its states at the palette block's marker-lane
// paragraph, the table at render.cpp's resolve_flag_face). A BORROWING FROM
// MATERIAL'S SLIDER: ITS VALUE LABEL made a flag — 28 dp tall, its text
// Label Medium (the Sliders tokens, read in the spec's pages in hand:
// "Slider label container height 28dp", its text 12 pt at weight 500),
// here standing always,
// to the right of its place and off-center, one corner square. The shape is
// inside the spec's system ("Components can have either symmetric or
// asymmetric corner shapes ... Both ... use the same 10-step scale", read);
// no spec component looks like it. THE LENGTHS, WHOLE U through scaled_px,
// rounded at the element:
//   THE FLAG'S BOX: the flags' strip's rows whole (marker_lane_h_px, 28 U),
//     its bottom the lane's foot; its LEFT EDGE THE MARKER'S EXACT PLACE LESS
//     HALF THE STEM (waveform_line_px / 2), so the flag's left edge and the
//     4-U stem's are one line and the stem, centered on the place, runs down
//     from the flag's foot (flag_left_of_mark_px); its RIGHT EDGE the left
//     edge, the label's pad (kFlagPadU, 12 U), the label's whole advance
//     (every segment and the gaps between them), and the pad again — or
//     SHORTER WHERE THE NEXT FLAG CROWDS IT (THE CROWDING below).
//   THE CORNERS (the round box's four radii, CoverageStampPass::round_box):
//     the bottom-left, on the marker's place, SQUARE; the other three FULLY
//     ROUND unselected (half the box's height, 14 U), the SELECTED SHAPE
//     selected (kFlagSelectedCornerU), and THE PRESSED SHAPE while a contact
//     holds the flag, pressed or dragged, whatever its selection
//     (kFlagPressedCornerU; architect 2026-12-03: "pressed and dragged also
//     square the corners"); each held to half the box's shorter side. The
//     corners RUN ON THE THEME'S FAST SPATIAL SPRING between whichever two
//     the state moves between, the tones switching as they are built
//     (FlagCornerMorphs, below, the rule).
//   THE LABEL: its segments (the payload, then the lower and upper bound
//     cells while grid iterations paint them; a history item's one or two
//     texts) in the Label face (GuiFace::Label, Material's Label Medium),
//     each next segment kFlagSegmentGapU past the one before, the first pen
//     kFlagPadU inside the flag's left edge, the line box centered in the
//     28 U (flag_baseline_px).
//   THE CROWDING (architect 2026-12-03: "not a problem. The zoom in makes it
//     so that that's never an issue"): flags are laid left to right; a flag
//     ENDS kFlagCrowdGapU SHORT OF THE NEXT MARKER'S FLAG'S LEFT EDGE where
//     its full box would reach past that, NEVER NARROWER THAN THE STUB,
//     kFlagStubU (the stem's width): a coincident pair's first member is a
//     stub under the second's flag, which paints over it. A CUT FLAG's two
//     right corners take the connected button group's inner corner
//     (kFlagCutCornerU), held to its look's radius, its top-left keeping its
//     look's; ITS LABEL, the
//     rule's one statement at render.cpp's lay_flag_label: the pad stands at
//     both ends, the segments that fit whole stand, and the first that does
//     not ends in the standing truncation marker (kMarkerLabelTruncationMarker)
//     while one cluster of it and the marker fit, else it and the segments
//     after it show nothing. Everything stands on the marker's exact place
//     and the next one's: a flag's width follows its room continuously as
//     the zoom moves.
// THE NUMBERS:
//   kFlagPadU 12 U — the label's padding either side (architect 2026-12-03,
//     his pick on the mock; the Sliders tokens in the spec's pages in hand
//     give the value label's height, 28 dp, and its text, 12 pt at weight
//     500, read, and no padding);
//   kFlagSelectedCornerU 12 U — THE FILLED TOGGLE'S SELECTED SHAPE: a round
//     toggle icon button squares when selected ("toggle icon buttons also
//     change the resting shape from round (unselected) to square (selected)
//     by default", Icon buttons, specs, read), the square button's corner
//     12 dp at the extra small and small sizes (the same page's corner
//     radius table, read; the library's m3_comp_icon_button_xsmall and
//     _small_selected_container_shape_round, shapeAppearanceCornerMedium,
//     12dp, read in Material Components 1.14.0);
//   kFlagPressedCornerU 8 U — THE ICON BUTTON'S PRESSED SHAPE: "While
//     pressed, icon buttons can morph to become more square", the pressed
//     state's corner 8 dp at the extra small and small sizes (the same
//     table, read; the library's m3_comp_icon_button_xsmall and
//     _small_pressed_container_shape, shapeAppearanceCornerSmall,
//     m3_sys_shape_corner_value_small 8dp, read in Material Components
//     1.14.0), here the shape of a pressed and of a dragged flag;
//   kFlagCrowdGapU 2 U and kFlagCutCornerU 8 U — THE CONNECTED BUTTON
//     GROUP'S space between buttons, 2 dp at every size, and its inner corner
//     at the extra small size (Button groups, tokens, read: "Button group
//     connected xsmall space between buttons 2dp", "... xsmall inner corner
//     size 8dp"; the library's connected group, Material Components 1.14.0:
//     m3_comp_button_group_connected_small_between_space 2dp, innerCornerSize
//     8dp, read);
//   kFlagSegmentGapU 8 U — the label's segments' text-to-text distance.
inline constexpr double kFlagPadU            = 12.0;
inline constexpr double kFlagSelectedCornerU = 12.0;
inline constexpr double kFlagPressedCornerU  = 8.0;
inline constexpr double kFlagCrowdGapU       = 2.0;
inline constexpr double kFlagCutCornerU      = 8.0;
inline constexpr double kFlagStubU           = 4.0;
inline constexpr double kFlagSegmentGapU     = 8.0;
inline int flag_pad_px() { return scaled_px(kFlagPadU, 1); }
inline int flag_selected_corner_px() {
    return scaled_px(kFlagSelectedCornerU, 1);
}
inline int flag_pressed_corner_px() {
    return scaled_px(kFlagPressedCornerU, 1);
}
inline int flag_crowd_gap_px() { return scaled_px(kFlagCrowdGapU, 1); }
inline int flag_cut_corner_px() { return scaled_px(kFlagCutCornerU, 1); }
inline int flag_stub_px() { return scaled_px(kFlagStubU, 1); }
inline int flag_segment_gap_px() { return scaled_px(kFlagSegmentGapU, 1); }
// THE FLAGS' STRIP, kMarkerLaneU = 28 U, AN AUTHORED HEIGHT (architect
// 2026-12-03: the lane's two strips, the flags' 28 dp on the lane's foot,
// the slider's value label's height): 56 device rows on the tablet at
// 200 %. EVERY FLAG IS THE STRIP'S ROWS WHOLE. THE LABEL'S BASELINE by the
// line-box rule (line_box_baseline): the Label face's line box (gui_font.h:
// the system's face at Material's Label Medium) centered in the 28 U, the
// baseline the ascent under its top (flag_baseline_px, under the strip's
// top).
inline constexpr double kMarkerLaneU = 28.0;
inline int marker_lane_h_px() {
    return scaled_px(kMarkerLaneU, 1);
}
inline double flag_baseline_px() {
    return line_box_baseline(gui_font(GuiFace::Label), 0.0,
                             static_cast<int>(kMarkerLaneU));
}
// AT THE WAVEFORM'S EDGES A FLAG IS CLIPPED (architect 2026-09-26, the flag
// box's rule): the marker lane paints inside the waveform's columns [0, w)
// — every flag, label and hit rect (clip_to_waveform_columns, render.cpp),
// the columns standing at the canvas's own x (waveform_area's, the panel's
// left edge, the canvas edge to edge) — and the flag iterator admits a
// marker whose flag's left edge can reach into them (half the stem left of
// its place, and the crowding's gap past the last column), so a marker just
// past the last column shows its flag's left part there.
// THE WAVEFORM AREA CARRIES NO BORDER: the canvas has none (THE WAVEFORM
// block's canvas paragraph), the rows and columns of ground stand outside
// the area.
// THE WAVEFORM'S LINE WIDTH — FOUR U (architect 2026-12-03, on the
// full-page mocks: "all the lines should be 4dp"; "more and more I see the
// 2DP as not being very material ... they tend to go chunky"; of a marker's
// stem, "I think 4DP"): kWaveformLineU, rounded at the element through
// scaled_px, 8 device px at density 2.0, 4 at 100 %. A BORROWING
// FROM MATERIAL: the slider's handle, 4 dp wide (the Sliders specs' tokens,
// "Slider handle width 4dp", read in the spec's pages in hand). THE READERS
// — the one inventory of the class, each AT ITS EXACT PLACE, EACH
// PIXEL AT ITS EXACT COVERAGE (architect 2026-11-14: "the anti-aliasing I
// would like to commit to that as well, the full anti-aliasing"), each in
// its own tone, SOLID but the hover line, a state layer (architect
// 2026-12-05) — the scanner and the resting cursor (render_playhead), the
// waveform's hover line (render_hover_line), the zoom anchor's stem
// (render_strip_anchor_stem); the playhead's line is a selected flag's stem
// where it rests on one (paint_playheads); and the trim's two flags' stems,
// always (THE TRIM'S TWO FLAGS' THE STEMS, below; paint_trim_stems).
// THE
// LINE RULE'S ONE STATEMENT (architect 2026-11-06, "I like your
// suggestion"): A FRAME IS A PIXEL BOUNDARY, NOT
// A PIXEL — device column c of the waveform area spans the lattice points
// g(c) .. g(c + 1) of the displayed viewport's lattice (the column
// coordinates the plate's bars are placed in, THE PLATE'S BARS; at a
// landing on a whole level each bar is its column), so a frame on the
// lattice is the boundary between device columns c − 1 and c, the left
// edge of column c —
// AND A VERTICAL LINE OF WIDTH t IS CENTERED ON ITS FRAME'S EXACT PLACE,
// the real interval [x − t / 2, x + t / 2] (architect 2026-11-14;
// waveform_line_span below, the one owner, its emptiness the gate): a
// frame on a whole place at the tablet's t = 8 takes the four columns left
// of the boundary and the four right of it, each whole. Nothing moves in
// the lattice, the camera, the landings or the plate: the line's paint
// alone.
// THE PLAYHEAD'S AND THE HOVER'S BARS IN THE LANE STAND ON THE LINE'S OWN
// REAL INTERVAL (render.h's THE PLAYHEAD IS THE SLIDER'S HANDLE), and A
// FLAG'S LEFT EDGE ON ITS STEM'S (flag_left_of_mark_px). THE PLATE DRAWS NO LINE (its bars
// are filled shapes, lit or dark).
// EVERYTHING ELSE OFF THE
// CANVAS keeps its areas scaled (scaled_px).
inline constexpr double kWaveformLineU = 4.0;
inline int waveform_line_px() {
    return scaled_px(kWaveformLineU, 1);
}
// THE FLAG'S LEFT EDGE BEHIND ITS MARK: half the stem's width
// (waveform_line_px), a real length — the stem is centered on the mark's
// exact place, so its left edge and the flag's are one line.
inline double flag_left_of_mark_px() {
    return static_cast<double>(waveform_line_px()) / 2.0;
}
// THE WAVEFORM PLATE'S ANTIALIASING GRID AND GROW (architect 2026-10-30, on
// his glass against Ableton; the grow 2026-10-31, THE GROW below; the rule is
// render_waveform_columns' head, the shader kListFragmentShader,
// gl_canvas.cpp): the plate's shape is rasterized on a grid of
// kWaveformSubcells x kWaveformSubcells subcells per device pixel — the
// tips quantized to quarter rows, a pixel's coverage its set subcells over
// sixteen, exact to 1/16 — and THE WHOLE SHAPE IS GROWN on every side by
// a disc of radius the grow drawn, in subcells, before the coverage is
// taken.
// THE GRID IS 4x FOR GOOD (architect 2026-10-31, "let's just stick with
// 4x. any perf hit is not worth additional thickness"): an 8x grid measured
// on the tablet, per plate frame, ~300 ms with the grow a uniform and, with
// the shader specialized per grow, ~16 ms at grow 0, ~36 ms at 0.5 and
// ~100 .. 110 ms at 0.625 and 0.75 (the two-word window) — far past the
// frame's budget — so the grow steps in quarters.
// The shader spells the grid as literals; gl_canvas.cpp static_asserts them
// against this constant and its one 32-bit window — the grow's 2 px alone
// (nothing erodes: the plate draws no outline, the core a fill of the grown
// inner) — against the grow's top, kWaveformGrowMaxQuarters below.
constexpr int kWaveformSubcells = 4;

// THE GROW — THE ONE STATEMENT (architect 2026-10-31, the grow; 2026-12-10,
// the grow following the screen zoom and its key retired). THERE IS NO GROW
// SETTING (architect 2026-12-10, on the settings row he had been given: "the
// row was supposed to leave settings. It was not supposed to remain a row.
// So it was supposed to be automatically set the solution to a 1.75 or
// similar is chanign tablet zoom only."; and of the key: "Retire it whole,
// now"): THE GROW IS ONE CONSTANT OF THE PROGRAM, 1 DEVICE PX AT THE DESIGN
// DENSITY 2.0 (kWaveformGrowQuartersAtDesignDensity, four quarters; his
// ruled value, architect 2026-11-04 night, on the real lit capture at grow
// 1 beside the unit's 2-px lines: "is good as well"), AND THE GROW DRAWN
// FOLLOWS THE DISPLAY'S DENSITY (architect 2026-12-10: "i'd prefer that
// grow simply follow the zoom and remain proportional, rounding to floor (or
// ceil?) and issuing a warning that waveform is not prpotional at program
// open, so i never have toset zoom. can we detect zoom and do that?"; and,
// to the tie going up among the planner's three points, "1 agree"):
// waveform_grow_drawn below, THE ONE OWNER OF THE ARITHMETIC — the constant
// times the density over 2, TO THE NEAREST QUARTER OF A DEVICE PX, A TIE
// UP, HELD TO THE SHADER'S TOP (kWaveformGrowMaxQuarters, 2 px). In whole
// arithmetic on the density's percent (display_density_percent above, 175
// for 1.75): n = 4 · percent, the drawn quarters min((n + 100) / 200, top),
// EXACT iff n is a whole multiple of 200 and the hold did not bite. WHY THE
// TIE GOES UP: the thicker waveform is the safer error, stable troughs
// outranking exactness (his ruling of 2026-10-31). WHY A QUARTER: the grow
// is a whole count of subcells of the 4x lattice, a constant of the plate
// shaders' source (gl_canvas.cpp's THE SPECIALIZATION RULE), so nothing of
// the shader, the lattice or the stored halo changes. THE RULE'S OWN TABLE
// (asserted below): at density 2.0 the grow draws 1, exact; at 1.5, 0.75,
// exact; at 1.75, the panel's default zoom, 0.875 is a tie and draws 1,
// not exact; at 2.25, 1.125 draws 1.25, not exact; at 2.5, 1.25, exact.
// WHY THE GROW STAYS A NUMBER OF ITS OWN: the plate's bars are counted in
// device px (one at the working zoom, 1 .. 2 across a level, architect
// 2026-11-14, THE PLATE'S BARS) and its quarter-row tips are device px,
// while the canvas's lines are whole U (waveform_line_px). ITS ONE ROAD:
// gui_main's start computes it once, before the window exists, and seats it
// (set_waveform_grow_quarters above, written once per process: the density
// is the launch's for the whole process, the GUI scale block above); WHERE
// IT IS NOT EXACT the launch says so (main.cpp's seeding: one stderr line,
// a timed notice at the first session's open), AND THE ANSWER IS THE
// TABLET'S SCREEN ZOOM, NOTHING IN THE APP. 0.625, the exact analog of
// Ableton at 125 % Windows scale, lies off the quarters lattice.
// kWaveformGrowQuartersAtDesignDensity is also the CONSTRUCTION STATE: the
// seat's initializer (render.cpp) and the plate program gl_canvas.cpp builds
// first, the grow drawn at the design density being the constant itself;
// the top, 2 px, is what the shader's one-word window was sized for
// (gl_canvas.cpp's asserts) and twice 1. A QUARTER OF A DEVICE PX IS ONE
// SUBCELL (kWaveformGrowQuartersPerPx, render.cpp's static_assert against
// kWaveformSubcells).
inline constexpr int kWaveformGrowQuartersPerPx           = 4;
inline constexpr int kWaveformGrowQuartersAtDesignDensity = 4;
inline constexpr int kWaveformGrowMaxQuarters             = 8;
inline constexpr int kWaveformGrowDesignDensityPercent    = 200;
struct WaveformGrowDrawn {
    int  quarters;   // the grow the plate draws, in quarters of a device px
    bool exact;      // the grow is proportional at this density
};
inline constexpr WaveformGrowDrawn waveform_grow_drawn(int density_percent) {
    const int n = kWaveformGrowQuartersAtDesignDensity * density_percent;
    const int nearest = (n + kWaveformGrowDesignDensityPercent / 2) /
                        kWaveformGrowDesignDensityPercent;
    const int drawn = nearest < kWaveformGrowMaxQuarters
                          ? nearest : kWaveformGrowMaxQuarters;
    return {drawn,
            n % kWaveformGrowDesignDensityPercent == 0 && drawn == nearest};
}
static_assert(waveform_grow_drawn(200).quarters == 4 &&
              waveform_grow_drawn(200).exact);
static_assert(waveform_grow_drawn(150).quarters == 3 &&
              waveform_grow_drawn(150).exact);
static_assert(waveform_grow_drawn(175).quarters == 4 &&
              !waveform_grow_drawn(175).exact);
static_assert(waveform_grow_drawn(225).quarters == 5 &&
              !waveform_grow_drawn(225).exact);
static_assert(waveform_grow_drawn(250).quarters == 5 &&
              waveform_grow_drawn(250).exact);
// THE NEVER-FADE FLOOR IS A QUARTER DEVICE PX (architect 2026-10-30, judged
// on his glass against Ableton's measured silence line): a bar whose
// interval holds less than this many subrows takes this many (bar_tips,
// render.cpp; the paragraph at render_waveform_columns' head), so digital
// silence is a one-subrow bar which the grow makes a line of. THE LINE'S
// NUMBERS, their one owner: a run of silent columns is one subrow in every
// screen subcolumn, and the disc of GROW subcells stands GROW rows each way
// over it (its dx = 0 column), so the line is 1 + 2 · GROW subrows in each
// subcolumn — 4 · (1 + 2 · GROW) of a pixel column's subcells, (1 + 2 ·
// GROW) / 4 device px of summed coverage whichever quarter-row phase the
// tip has. AT THE DEFAULT GROW, 1 px (GROW 4): nine subrows, nonzero
// coverage over three device rows, 36 of 16 subcells, 2.25 device px. AT
// 0.5 px (GROW 2), the grow the floor was judged at: five subrows over two
// device rows, 20 of 16, 1.25 device px — Ableton's measured silence line.
// At grow 0 the one subrow alone, a quarter px. A quarter of the grid,
// which must divide into quarters: one subrow on the 4x grid, the constant
// kept as the floor's own statement.
constexpr int kWaveformFloorSubcells = kWaveformSubcells / 4;
static_assert(kWaveformSubcells % 4 == 0,
              "the never-fade floor is a quarter device px of subrows");
// THE LINE AT ITS EXACT PLACE — THE LINE'S ONE PAINT (architect 2026-11-14:
// "the anti-aliasing I would like to commit to that as well, the
// full anti-aliasing"; "I would expect snapping nothing to integers and
// leaving them rounding to yield decent results"): a vertical line of width
// `t` (a waveform line's 4 U, waveform_line_px) whose frame stands at
// the exact place `x` (displayed_x_at, warp_frame_map_view.h: device px
// from the strip's left edge, the frame a pixel BOUNDARY) is THE REAL
// INTERVAL [X − t / 2, X + t / 2] in window px, X = area_x + x — centered
// on the frame exactly, at every t — CUT TO THE STRIP'S COLUMNS [area_x,
// area_x + area_w] as a real interval, and its painter lays the line's
// color on each pixel at the exact area of the pixel the interval covers:
// the canvas's lines through the sink's blended rect
// (GuiCanvasSink::blended_rect, canvas_sink.h). NOTHING IS
// SNAPPED: a whole x at an even t (the tablet's 8 and 2) covers t / 2
// columns either side of the frame's boundary, each whole; AT AN ODD t a whole x
// covers its two end columns half each, the line centered on the frame's
// boundary — the rule's own consequence at a density the tablet does not
// have.
// THE EDGE RULE, ONE FOR BOTH EDGES (architect 2026-11-15, the no-grid arc:
// "the priority would be moving everything to, as much as possible, to
// fractional. Only things that are basically impossible to move, like the
// damages and the culls, should stay integer."):
// A LINE IS DRAWN WHENEVER ANY OF ITS REAL INTERVAL LIES INSIDE THE STRIP,
// CUT AT THE STRIP'S EDGES — the span below is non-empty exactly when
// [X − t / 2, X + t / 2) meets [area_x, area_x + area_w), and it IS that
// intersection, so a line slides in and out at either edge by the fraction
// of it that is inside, and nothing reaches the ground beside the canvas.
// THE SPAN'S OWN EMPTINESS IS THE GATE: no column is asked, at the left edge
// or the right — a frame one past the area's last column (End at the
// whole-song zoom) shows the left half of its line on the last column, as a
// frame at column 0 shows its right half.
// THE READERS: canvas_line (render.cpp — the cursor's line, the scanner,
// the zoom anchor's stem, whose place is clamped into the strip) and the
// damage of the playhead's line's tone (GuiPaintHandler::
// playhead_line_damage_rect). CULLS STAY
// CULLS, on whole columns, and each is wider than the line it could cut
// (render_playhead's: the bar's reach, ceil(t / 2) + 1 device px each side,
// handle_paint_reach_px, where the line reaches t / 2 past a place within
// half a px of the column; the flag iterator's:
// half the line and more, iterate_visible_flags_impl).
struct WaveformLineSpan {
    double x0 = 0.0;
    double x1 = 0.0;
    bool empty() const { return x1 <= x0; }
};
inline WaveformLineSpan waveform_line_span(int area_x, int area_w,
                                           double x) {
    const int    t    = waveform_line_px();
    const double X    = static_cast<double>(area_x) + x;
    const double half = static_cast<double>(t) / 2.0;
    return WaveformLineSpan{
        std::max(X - half, static_cast<double>(area_x)),
        std::min(X + half, static_cast<double>(area_x + area_w))};
}
// THE SCALE IS THE ONE THING A FLAG CUTS (architect 2026-09-19). A warp
// payload's TEMPO — its base and its whole deviation chain — is the reason
// the flag exists, so it paints in full however long the chain runs; what a
// glance does not need is the scale's low digits. So the DISPLAY composer
// (flag_display_text, render.h's flag-text block) keeps `*` plus these FOUR
// bytes of the scale — `*1.01` — and drops everything after them: a scale
// is spelled min-4 (format_value_double), so it is at least six bytes and
// always cuts.
inline constexpr size_t kMarkerFlagScaleGlyphs = 4;

// THE TRUNCATION MARKER, appended by the display composer when it cut
// anything — the scale's low digits, a label definition riding past them —
// so the bytes it appends and the glyphs the width bound below charges for
// have ONE owner and cannot drift apart; and painted after a crowded flag's
// shortened label (architect 2026-12-03, render.cpp's lay_flag_label). Three ASCII periods rather than
// U+2026 by the architect's own side-by-side verdict (2026-08-02): he
// compared the two on his flag crop and preferred the wider, looser
// three-dot look, so it is the spec. Pure ASCII, so its size() is both its
// byte length and its glyph count.
//
// Composed marker flag text is printable ASCII by construction (the
// lowercase-ASCII label grammar and the numeric serializers), and so is
// every bound cell's token beside it, so the product paints NO non-ASCII
// surface — it has ONE face and no font fallback by standing ruling, and
// nothing painted needs one. DISPLAY ONLY: the store, the sidecars, the
// editor seed and the copy payload never see the dots.
inline constexpr std::string_view kMarkerLabelTruncationMarker = "...";

// ONE ITERATION BOUND CELL'S GLYPH COUNT, a fixed shape by grammar
// (format_iter_bound_cell, warpmarkers.h: a sign, one integer digit, the
// point, two decimals — `+4.00` at the widest, the integer digit bounded by the
// tempo window the commit and the step share, which is inside
// ±kIterDeltaMaxCents). The width bound below charges two of these while
// iteration mode is on; nothing is laid out against the number.
//
// THE BPM FORM'S VALUES NEED NO SUCH TERM, and the symmetry question is
// answered rather than skipped: bpm_field_text (warpmarkers.h) is a different
// composer feeding a different surface — the BPM form's rows and its field,
// the Material chrome's — and never reaches a flag box, so no flag width
// depends on it.
inline constexpr size_t kIterCellGlyphs = 5;
// (IT IS THE WARP TOKEN'S WIDTH AND IT BOUNDS BOTH COLUMNS. A phase-reset
// cell's token is a sign and one digit — `+9` at the widest, the single-digit
// bracket — so it is comfortably under this, and the cull bound above stays a
// bound with nothing added for it. Nothing is LAID OUT against this constant;
// every cell's real width comes from its own shaped run.)

// An UPPER BOUND on a flag's reach right of its marker's place, used only
// to decide how far LEFT of the viewport a marker may sit and still reach
// into it (flags run rightward, so the left cull needs a width and the right
// cull only the flag's left edge, which the iterator reads itself). No
// ASCII glyph in a sans face advances more than one em, so glyphs * em plus
// the flag's two pads bounds every flag the truncation can produce. A
// bound, not a size: nothing is laid out against it.
//
// THE GLYPH COUNT IS THE WORST PAINTED TOTAL, spelled out of the display
// composer's own grammar (flag_display_text): FOUR bytes of base (a tempo is
// N.NN and the bracket's integer part is one digit), EIGHTY of chain
// (kMaxTempoDeviationTerms terms at five bytes each, `+0.01` — sixteen
// terms), FIVE of capped scale (`*` and kMarkerFlagScaleGlyphs) and
// THREE of truncation marker — 92. The expression below reads the constant,
// so a term-cap retune moves this bound without an edit here.
// A label definition rides inside the last two terms rather than past them:
// it paints whole only where no scale was cut, and a `:a.aa` is four bytes
// under the `*N.NN...` it replaces there. The phase-reset token (five bytes)
// is far under it, which is why ONE bound still serves both columns.
//
// `iteration_on` ADDS THE TWO BOUND CELLS, and it must: an eligible label runs
// two segments further right than its payload predicts (each the segment
// gap and kIterCellGlyphs glyphs), and a bound that no longer bounds would
// cull a marker whose flag still reached into the viewport. The cells' shape
// is FIXED, so this stays a constant-time bound rather than becoming a
// measurement, and it is charged flat rather than per marker — every carrier
// paints both cells in the mode.
//
// ONE BOUND SERVES BOTH COLUMNS (2026-09-09): the phase-reset column's cells
// carry a signed whole hop (`+9` at the widest — kIterCellGlyphs is the WARP
// token's five and a hop cell is two), so the same charge over-states there by
// three ems per cell and stays a bound, which is the only requirement. The
// phase pass therefore needs no bound of its own and passes only its column's
// verdict.
// It remains a bound and not a layout input either way — over-admitting a
// few offscreen markers per frame costs a shaped run each and drops nothing
// visible.
inline double marker_flag_max_width_px(bool iteration_on) {
    const size_t glyphs = 4 +                                  // `N.NN` base
                          5 * kMaxTempoDeviationTerms +        // `+0.01` each
                          1 + kMarkerFlagScaleGlyphs +         // `*N.NN`
                          kMarkerLabelTruncationMarker.size();
    const double glyph_bound =
        gui_font_advance_bound_px(gui_font(GuiFace::Label));
    // The flag's two pads round its text.
    const double label =
        static_cast<double>(glyphs) * glyph_bound +
        static_cast<double>(2 * flag_pad_px());
    if (!iteration_on) return label;
    // Each cell: the segment gap before its glyphs.
    const double cell =
        static_cast<double>(kIterCellGlyphs) * glyph_bound +
        static_cast<double>(flag_segment_gap_px());
    return label + 2.0 * cell;
}

// Screen-coord rects of one rendered flag, keyed back to its marker index,
// emitted left to right. It is THE FLAG AS PAINTED (architect 2026-12-03:
// the whole flag is its marker's press, its drag's grab, its hover and its
// double tap): `x, y, w, h` its box CLIPPED TO THE WAVEFORM'S COLUMNS
// [0, w) as the pixels are (architect 2026-09-26,
// clip_hit_rect_to_waveform_columns, render.cpp) — a flag cut off at an
// edge claims its visible part — and `box_x0`, `box_x1` and `radii` the box
// unclipped and its four corners as the round box painted them, so a press
// in a round corner's cut-away answers what shows there
// (point_on_flag_rect, app_state.cpp). EVERY x HERE IS REAL (architect
// 2026-11-15, the no-grid arc: a hit box stands on its mark's real edges):
// the marker's exact place and its neighbor's plus real offsets, the very
// edges the painter laid. A flag's box always has width (the stub at the
// least) BUT AN ENTERING FLAG'S, WHICH IS ITS BOX AS PAINTED frame by frame
// (FlagWidthMotions): `w` and `box_x1` its painted extent, nothing at its
// first frames, where the rect contains no point.
//
// THE FLAG SPANS THE TWO ITERATION BOUND CELLS TOO where they paint: each
// is a segment of the same label, so all of it is ordinary flag surface for
// press, drag and select. The two boundaries are the PAINTER'S own numbers,
// published rather than re-derived, because a second shaping pass could
// disagree with the pixels: the window x where the LOWER cell's text begins
// (`iter_lower_boundary_x`) and where the UPPER cell's begins
// (`iter_upper_boundary_x`), a press in the gap before a segment reading as
// the segment left of it. They are non-decreasing, and each collapses onto
// the flag's right edge when its segment shows no text (absent, or dropped
// by the crowding's cut; lay_flag_label) — a cell-less label publishes both
// boundaries AT its right edge — so hit_test_flag_cell's walk (Upper first,
// then Lower, else Payload) can never answer a cell that has no text: a
// press on such a flag presses its marker. EVERY PRODUCER SETS BOTH (the
// flag pass and the `h` view's diff flags). ONE READER, hit_test_flag_cell
// (app_state.cpp), whose MarkerCell answer the marker press reads for the
// addressed cell, the value drag's subject and the double-tap seed.
//
// ONE PRODUCER AT A TIME (the `h` view's diff lane stands in for the flag
// pass while it stands): the pass emits one of these per painted flag into
// AppState::flag_hit_rects, and every press goes through one walk
// (topmost_flag_rect, app_state.cpp) and one boundary idiom. A cold or
// absent run reads marker_index -1 with a zero rect, which contains no
// point. WHERE TWO FLAGS SHARE PIXELS (a coincident pair's stub under its
// neighbor) the one painted on top, the later, takes the press.
//
// THE `h` VIEW'S RECTS are one per item (architect 2026-11-11: one item,
// one cue), `marker_index` the index into history_mode.flags.
//
// A CUE'S IDENTITY ACROSS REBUILDS OF THE LANE — THE KEY A HOVERED MARKER'S
// FADE IS RECORDED UNDER (architect 2026-11-21: the lanes' hovers;
// AppState::FaceFades' THE MARKER'S FACE, the rule). The marker stores
// give a marker no stable id — a marker is its row in a frame-sorted
// vector, and an insert or a delete anywhere before it renumbers it — so a
// cue is named by WHAT ITS ROW SAYS AND NO NEIGHBOR'S DOES: its AUTHORED
// FRAME (the store's time_frame, a source frame in either view, never moved
// by a pan, a zoom, the target view's map or a live drag's overlay, which
// paints a dragged marker elsewhere and writes its frame at the commit) and
// its RANK AMONG THE CUES OF ITS LISTING ON THAT FRAME (a stack's members
// are told apart by their store order), in its LISTING — the lane's
// content's own name (marker_lane_listing, app_state.h): the live columns
// W and P each one listing, every commit the `h` view shows another, so a
// key never names a cue of another column or another commit. TWO CUES OF
// ONE PASS NEVER SHARE A KEY. An edit elsewhere — a marker added, deleted
// or moved at another frame, a label renamed, a bit flipped — leaves the
// key standing; the marker's own move re-keys it (a new face: the old
// record names no cue any more and is dropped).
struct CueKey {
    uint64_t listing = 0;
    int64_t  frame   = 0;
    int      ordinal = 0;
    bool operator==(const CueKey&) const = default;
};
// A CUE'S RANK AMONG ITS LIST'S ITEMS ON ITS OWN FRAME (CueKey's ordinal):
// the items before it, in list order, that stand on the same authored
// frame — 0 for every item but a stack's later members. EVERY LIST IT IS
// ASKED OF IS SORTED ASCENDING BY time_frame: the two live columns' stores
// (GuiMarkerStore, marker_store.h: insert_marker places by lower_bound and
// every time-mutating gesture reorders before the store is next read) and
// the `h` view's diff list (GuiPaintHandler::rebuild_history_diff_flags'
// closing stable_sort, waveform_cache.cpp). So the items before i on i's
// frame are exactly the run immediately before it, and the walk back from
// i − 1 while the frame holds counts the very items a walk over all of
// 0 .. i − 1 counts — the same rank, at the cost of the stack's depth, not
// of the list's length (a rebuild runs on every pan or zoom frame). Read
// by the lane's producers (render.cpp) and by a drag's commit, which names
// the dragged cue's key before and after its frame moves
// (MarkerDragOps::commit_drag; FlagCornerMorphs' re-key).
template <typename Vec>
inline int cue_rank_on_frame(const Vec& items, int i) {
    const int64_t f = items[static_cast<std::size_t>(i)].time_frame;
    int rank = 0;
    for (int j = i - 1;
         j >= 0 && items[static_cast<std::size_t>(j)].time_frame == f; --j)
        ++rank;
    return rank;
}

// A FLAG HELD BY A CONTACT (architect 2026-12-03: "hover, pressed, dragged
// are Material's state layers ... pressed and dragged also square the
// corners"; AppState::FaceFades' THE HELD FLAG): none, PRESSED from a
// contact's press on it until the lift or the press's drag, DRAGGED from
// the drag's start until the lift.
enum class FlagHold : uint8_t { None, Pressed, Dragged };
// A FLAG'S CORNERS MORPH ON THE THEME'S SPRING — THE ONE STATEMENT OF THE
// RULE (architect 2026-12-03: "In general, we want to animate because that's
// what Expressive Material 3 does. We only don't animate where Material 3
// would also not animate"; "I just assume that you'll do the closest
// possible to material spec"). MATERIAL'S OWN MOTION, read in Material
// Components 1.14.0's source: an Expressive button's shape is a state list
// (StateListShapeAppearanceModel), and MaterialButton hands its drawable a
// corner spring on the theme's motionSpringFastSpatial
// (MaterialButton.createSpringForce, setCornerSpringForce);
// MaterialShapeDrawable.onStateChange then runs, per corner, a
// SpringAnimation on the corner's SIZE IN PX (SpringAnimatedCornerSizeProperty)
// to the size the new state's shape gives, animateToFinalPosition turning a
// running one around from where it stands with its velocity, and its
// COLORS SWITCH BY THEIR STATE LISTS with no spring (updateColorsForState).
// So THE CORNERS MORPH AND THE TONES DO NOT: a flag's tone changes as it is
// built (at once, or the hover's own fade), its corners run.
//   THE STORED VALUE IS THE RADIUS ITSELF, in device px, a real number,
//     running to its state's own: ROUND (half the flags' strip, 14 U) at
//     rest unselected, SELECTED (kFlagSelectedCornerU, 12 U), PRESSED
//     (kFlagPressedCornerU, 8 U) while a contact holds the flag pressed or
//     dragged; between whichever two the state moves. In device px because
//     the three ends are the rounded elements the rest picture paints
//     (scaled_px), so a spring that lands paints its rest shape byte for
//     byte at every density. The three round corners take it; the bottom
//     left stays square; a cut flag's two right corners are the connected
//     group's inner corner, held to it (flag_radii, render.cpp); the round
//     box holds every radius to its own limits, so an overshoot past the
//     round end stops at the round shape.
//   ONE RECORD PER MORPHING FLAG, keyed by its CueKey: it stands while its
//     spring runs and until its flag is painted at the value it landed on
//     (the next settle then drops it, GuiInputHandler::settle_flag_corners).
//     THE TRIM'S TWO FLAGS share the set (keyed trim_flag_key; started by
//     GuiPaintHandler::seat_trim_flag_corners at a press and its lift, a
//     trim record dropped once it rests: THE TRIM'S TWO FLAGS' THE
//     CORNERS).
//     AT REST THERE IS NONE and the flag paints its rest shape as it always
//     has. NO TWO RECORDS EVER HOLD ONE KEY: a record is pushed only where
//     none holds its flag's key, and the one re-key (the drag's carry,
//     below) erases every record under the new key before it writes it.
//   A MORPH FOLLOWS A FLAG ONLY WHERE ITS KEY NAMES THE SAME MARKER BEFORE
//     AND AFTER (a key is its listing, its frame and its ordinal on that
//     frame; an insert, a delete or a move onto or off a frame other
//     markers share shifts an ordinal, so a key would then name another
//     marker).
//   WHAT STARTS A MORPH: a flag with a pixel on the lane whose state's
//     radius differs from the radius it was last painted at — the rebuild's
//     pass against THE PASS BEFORE IT (the flag cache's last layout as the
//     surface holds it, in-place repaints included: the last one built,
//     which a synchronous rebuild can have made with no frame showing it),
//     by key, where that pass gave the flag a pixel too (a selection or
//     deselection by any act while the lane shows: a tap, a toggle, a
//     sweep's commit, the walk keys, a clear), and the in-place repaint against the flag as the
//     surface holds it (a press, its lift, a drag's start; cue_pass_sync_
//     hover). A drag's commit writes the marker's new frame, which RE-KEYS
//     its cue: WHERE ITS OLD FRAME IS LEFT EMPTY AND ITS NEW ONE IS ITS OWN
//     ALONE the commit names the two keys (`rekey_from`, `rekey_to`;
//     MarkerDragOps::commit_drag) and the next pass reads the old key's
//     record or painted radius under the new, so the drag's end morphs;
//     else the commit seats. A record standing at a new state's radius is
//     TURNED AROUND from where it is, with its velocity
//     (GuiSpring::animate_to).
//   WHAT LANDS AT ONCE, starting nothing: A FLAG WITH NO PIXEL ON THE LANE
//     (its record dropped; the left cull admits by a width bound, so a
//     laid-out flag is not a painted one: cue_has_pixel, render.cpp), so a
//     flag a pan or a zoom brings in is seated in its state; a flag the
//     pass before did not lay out, or laid out with no pixel; a commit of
//     the `h` view shown or a switch of column or of the `h` view's reading
//     (the listing names another content, so no key matches); A SEAT
//     (`seat`, every record landing with it, lowered by the pre-paint hook
//     once the frame's passes have run), raised by a switch of tab, column
//     or audio view (GuiActiveViews / switch_active_audio_view_to: their
//     selections are the entered view's, not an act's), by the `h` view's
//     coincidence auto-select where it seats an item (auto_select_history_
//     item_at_playhead: the item arrives selected with its edge's lane), by
//     a load (a pass
//     whose record does not stand — a piece's open, a load — and Load in
//     Place, GuiInputHandler::apply_recipe_in_place), by an edit that
//     shifts an ordinal (a pass whose listing's count or stacks differ from
//     the pass before's, note_listing: a marker created or deleted, a move
//     onto or off a shared frame — the selection riding with the edit
//     landing with it), and by a drag's commit that does not carry;
//     everything under the system's "Remove animations"
//     (gui_animators_enabled; the library's SpringAnimation ends at once
//     under a zero animator duration scale); and a flag past the capacity.
//   THE CAPACITY: kCapacity records, reserved once; a sweep that selects
//     more flags at once than that morphs the first kCapacity and lands the
//     rest.
//   THE MOTION is GuiSpring on the theme's fast spatial spring
//     (canvas_scheme().fast_spatial_damping / _stiffness), stepped at the
//     painting frame's own time in the pre-paint hook
//     (GuiInputHandler::step_flag_corners), each moving frame repainting the
//     morphing flags alone in place (cue_pass_sync_hover's road), the tick
//     inviting frames while a record stands (the lanes' comparator,
//     GuiPaintHandler::damage_lane_hovers). ITS AT-REST TEST, the minimum
//     visible change, is kFlagCornerMinVisiblePx, a quarter of a device px
//     of radius, the least change that shows, as Magnify's and the scrim's
//     tests take it (the library's corner springs keep DynamicAnimation's
//     default for a property of their own, MIN_VISIBLE_CHANGE_PIXELS, one
//     px: a departure of the canvas's, borrowed finer). No painter reads a clock; THE ACT IS NEVER DELAYED: the
//     selection, the press and the drag act when they act, the corners
//     following.
//   A HIT FOLLOWS ITS PAINT: every frame that repaints a radius republishes
//     it (cue_pass_sync_hover), and every pass publishes the radius it
//     painted (paint_cues).
struct FlagCornerMorphs {
    struct Record {
        CueKey    key{};
        GuiSpring spring;
    };
    static constexpr std::size_t kCapacity = 64;
    static constexpr double kFlagCornerMinVisiblePx = 0.25;
    std::vector<Record> records;
    bool   seat   = false;
    bool   rekey  = false;
    CueKey rekey_from{};
    CueKey rekey_to{};
    FlagCornerMorphs() { records.reserve(kCapacity); }
    Record* find(const CueKey& k) {
        for (Record& r : records)
            if (r.key == k) return &r;
        return nullptr;
    }
    // THE SEAT: every record lands (dropped: its flag paints its state's
    // radius at the next pass) and no pass starts one until the hook
    // lowers it.
    void seat_all() {
        records.clear();
        seat = true;
    }
    // THE LISTING AS THE LAST PASS READ IT — its item count and its STACKS'
    // SIGNATURE (stack_signature below: every frame two or more items
    // share, with how many): a pass whose listing is the last one's and
    // whose count or signature differs follows an insert, a delete or a
    // move onto or off a shared frame — the edits that shift an ordinal, so
    // that a key would name another marker — and it seats (note_listing;
    // the rule above).
    uint64_t    counted_listing = 0;
    std::size_t counted_items   = 0;
    uint64_t    counted_stacks  = 0;
    bool        counted         = false;
    void note_listing(uint64_t listing, std::size_t items, uint64_t stacks) {
        if (counted && listing == counted_listing &&
            (items != counted_items || stacks != counted_stacks))
            seat_all();
        counted_listing = listing;
        counted_items   = items;
        counted_stacks  = stacks;
        counted         = true;
    }
    // THE STACKS' SIGNATURE of a listing sorted by frame: `n` items,
    // `frame_at(i)` each one's authored frame; FNV-1a over every shared
    // frame and its member count, 0 where no frame is shared.
    template <class FrameAt>
    static uint64_t stack_signature(int n, FrameAt&& frame_at) {
        uint64_t h = 0;
        int i = 0;
        while (i < n) {
            const int64_t f = frame_at(i);
            int j = i + 1;
            while (j < n && frame_at(j) == f) ++j;
            if (j - i >= 2) {
                if (h == 0) h = 1469598103934665603ull;
                const uint64_t words[2] = {static_cast<uint64_t>(f),
                                           static_cast<uint64_t>(j - i)};
                for (const uint64_t v : words)
                    for (int b = 0; b < 8; ++b) {
                        h ^= (v >> (8 * b)) & 0xFFu;
                        h *= 1099511628211ull;
                    }
            }
            i = j;
        }
        return h;
    }
};
// A FLAG ENTERS BY EXPANDING AND EXITS BY COLLAPSING, ALONG X, ON THE THEME'S
// FAST SPATIAL SPRING — THE ONE STATEMENT OF THE RULE (architect 2026-12-03,
// asked which marker acts Material 3 Expressive would animate: "agree with
// your rec re: which marker-related actions to animate"). MATERIAL'S
// WRITTEN SPEC, read (Transitions, Transition patterns, Enter and exit:
// "This pattern is used to introduce or remove a component on the screen.";
// "Android components expand and collapse along the x or y axis as they
// enter and exit. Scale and z-axis motion is avoided since they imply
// elevation change, which doesn't match M3's reduced elevation model.";
// Applying transitions: "Don't slowly fade components on top of other
// content as they enter or exit."; Motion, How it works, the Speed table:
// fast for "Small components, such as switches and buttons"). So a marker's
// flag, a small component, expands along x out of its marker's place and
// collapses back into it, on motionSpringFastSpatial (the corners' own
// pair, canvas_scheme().fast_spatial_damping / _stiffness, the Standard
// scheme's by his word of 2026-12-04: a small share past its end at its
// crest, CanvasScheme.send's arithmetic): NO SCALE, NO FADE, NO VERTICAL MOTION,
// NO MOTION OF THE PLACE. AND WHERE A FLAG'S LABEL CHANGES ITS BOX RUNS TO
// ITS NEW WIDTH ON THE SAME SPRING (architect 2026-12-04, on the enter and
// exit as built: "the labels with change, that's good"; asked whether that
// is every way a flag's text changes: "Number 2, yes"): A RESIZE, below.
//   WHICH ACTS (the planner's pick, told to him): ENTER for the marker the
//     DROP creates — the Drop key, its hold (one phase reset from the
//     playhead) and the double tap on the empty flags' strip, all three the
//     two create bodies' (GuiWarpMarkersOps::drop_marker,
//     GuiPhaseResetMarkersOps::drop_phase_reset_at_position), each asking it
//     there (ask_flag_enter, app_state.h); EXIT for the markers the DELETE
//     key removes, its hold's carried references with them, in unison
//     (GuiWarpMarkersOps::delete_selected_body,
//     GuiPhaseResetMarkersOps::delete_selected_phase_reset; ask_flag_exits);
//     AND UNDO AND REDO ALIKE (architect 2026-12-04, on the enter and exit
//     as built: "Undo, redo, yes"; of an undone move, "We actually do have a
//     language for moving a marker automatically, and that's what happens to
//     the trim markers"): THE STEP'S ROWS PAIRED, the entry's identity hints
//     first (ask_flag_restore, app_state.h, the pairing's one statement;
//     Undo::restore_history_entry's call) — a marker the step moves SLIDES
//     (A MOVE, below: an undone nudge, drag or typed position), one it
//     removes EXITS and one it adds ENTERS, all in unison from the step's
//     instant (an undone drop collapses, an undone delete expands, an undone
//     placement paste inside the phase-reset column does both, a redo
//     alike), and a marker rewritten in place keeps its flag, its label's
//     change the pass's resize (an undone tempo step, Inherit or Flatten); AND
//     A SWITCH OF THE MARKER COLUMN ON THE MAIN PAGE, the outgoing column's
//     flags collapsing and the incoming column's expanding in unison (THE
//     COLUMN'S SWITCH, below) — both phase-reset pastes, which run from the
//     warp column and land in the phase-reset column, among its roads —, AND
//     THE HISTORY VIEW'S EDGES, the same motion (THE COLUMN'S SWITCH, below);
//     A MARKER A KEY'S NUDGE MOVES SLIDES (A MOVE, below: the position
//     nudges, which write the marker's frame; the warp column's nudge in
//     target view writes no frame and asks no Move — the flags past its
//     governor go to their new places with the map's blend, as after a
//     tempo step, canvas_scroll.h's THE MAP'S BLEND). Flatten and the
//     iterations as acts rewrite labels (A RESIZE, below); a drag moves under
//     the hand, at once. Every other road that makes or removes markers is
//     at once: a load, Load in Place, a pull (a load's flags, a pull's
//     reload's among them, carried in by the open's fade, canvas_scroll.h's
//     THE FADE; a Load in Place's standing at once under the render
//     player's leaving page, and FROM THE HISTORY VIEW brought onto the
//     live lane on the lane's motion as the view's items leave,
//     GuiInputHandler::apply_recipe_in_place's declaration); the
//     history view's Revert Selection writes its markers at once, and the
//     view's exit it ends with brings them onto the live lane on the lane's
//     motion.
//     Each of these motions runs as asked beside its own act's flight and
//     beside the map's blend (BESIDE THE CAMERA, below; canvas_scroll.h's
//     THE LADDER).
//   AN ENTER is a record keyed by the flag's CueKey, its spring the SHARE s
//     of the flag's laid width, from 0 to 1, started by the first pass that
//     lays the asked key out with a pixel on the lane (`asked`, read and
//     cleared by every pass), its first frame recording the time and moving
//     nothing (GuiSpring's start). The flag is laid out as at rest — its box,
//     its corners, its label laid ONCE for the landed box — and PAINTED
//     from its left edge (its square corner where it stands at rest) to s
//     times its laid width, NEVER PAST THE ROOM THE CROWDING GIVES IT (2 U
//     short of the next marker, lay_flags), so the overshoot shows only
//     inside that room; the label is clipped by the box as painted (the
//     expand reveals it, no truncation marker appears or sweeps), and the
//     right corners are the flag's own wherever the box can carry them (the
//     round box's holding rule). Its tones, its stem and its corners are its
//     state's at once (the corners land in the pass that created it,
//     FlagCornerMorphs' seat). ITS HIT BOX IS ITS PAINTED BOX frame by frame.
//   AN EXIT is no marker: the act is at once — the marker leaves the store,
//     the selection, the keys and every decision at the act's instant —
//     and what stands is A PAINTED RECORD OF THE FLAG AS LAST PAINTED (its
//     look, its label as laid, its width as painted), captured from the
//     pass's layout at the act (cue_pass_capture_exits) and held outside the
//     store with its listing and its authored frame, its spring the share
//     from 1 to 0 of that width. It takes no press, no hover, no double tap,
//     no walk step and no stem; it stands at its frame's exact place on the
//     picture each pass lays (a pan, a zoom, a flight and the stretch carry
//     it as a mark in the song's time), UNDER THE LIVE FLAGS, whose layout
//     is the store's at once (a flag the deleted marker cut takes its room
//     at once and covers it). IT ENDS AT ITS SPRING'S FIRST CROSSING OF 0
//     (the step lands it there, so no bounce follows), and its record is
//     dropped once a pass or a repaint has painted it at nothing
//     (FlagExitInk::painted false; GuiInputHandler::settle_flag_widths).
//   A RESIZE asks no act: THE PASS STARTS IT where it lays out a flag whose
//     key the pass before laid out with a pixel and WITH ANOTHER LABEL — the
//     label's own full advance (`label_w`, uncut by the crowding) differs —
//     so every road that changes a flag's text has it with no call of its
//     own: an edit's commit, Toggle Inherit, a value's step, Flatten, an
//     undo or redo of one of them, the bound cells a lamp shows or hides. A
//     CHANGE OF THE CROWDING ALONE IS NO RESIZE (a zoom, a pan, a neighbor
//     that moved or left change the room and the cut at once: the full
//     advance did not change). A marker whose FRAME changed has another key,
//     so a drag's and a nudge's start none (the drag is at once, the nudge A
//     MOVE, below) — BUT A RESTORE'S ONE ROW BOTH MOVED AND REWRITTEN
//     RESIZES AS IT SLIDES (one_rewritten_row, app_state.h): its Move names
//     the key the flag was painted under, and the first pass that lays it
//     reads the width painted there (Move's `rewritten`, below). A resize is a
//     record keyed by the
//     flag's CueKey holding THE WIDTH AS LAST PAINTED (the pass before's,
//     in-place repaints included), its spring THE SHARE OF THE CHANGE from 0
//     to 1, so the overshoot is of the change and not of the width: the box
//     is painted from its left edge to that width plus s times the change to
//     THE WIDTH AS NOW LAID (the crowding's at once), NEVER PAST THE ROOM
//     THE CROWDING GIVES IT. The flag is laid out as at rest for its new
//     label, once; the label is clipped by the box as painted (growing
//     reveals it; shrinking, the new label stands in a box still wider than
//     it). Its left edge, its square corner, its tones, its stem and its
//     corners are its state's at once. ITS HIT BOX IS ITS PAINTED BOX frame
//     by frame. A LABEL CHANGED AGAIN while it runs starts it afresh from
//     the width as painted, carrying its motion (the px velocity re-based
//     on the new change, as animateToFinalPosition keeps its velocity); AN
//     ENTERING FLAG WHOSE LABEL CHANGES lands whole and resizes from the
//     width its enter painted, with the enter's motion, so the newer act's
//     motion runs alone and nothing jumps; either way THE CLOCK OF THE
//     MOTION REPLACED IS KEPT (GuiSpring::hand_over, architect 2026-12-09),
//     so the moving edge does not stand a beat for a fresh first frame; A
//     DELETE OF A RESIZING FLAG
//     collapses from the width it was painted at (the enter's rule). NO
//     RECORD where nothing visible changes (the width as painted is the
//     width as laid: both cut to the same room, a stub whose label shows
//     nothing either way) or the flag has no pixel on the lane. A STORE
//     WRITE THAT ASKS NO ENTER OR EXIT LANDS THE ENTERS AND THE EXITS AND
//     LEAVES THE RESIZES STANDING (`warp_generation` / `phase_generation`;
//     GuiInputHandler::step_flag_widths, land_enters_and_exits): a label's
//     write is such a write, and the pass after it starts the resize, so
//     the resize must survive it, while an enter or an exit running on
//     another flag is landed by it, as by every such write. What keys may no longer name
//     the same markers lands every resize instead: THE LANE'S SEAT (the
//     corners', FlagCornerMorphs: a switch of tab, column or audio view, a
//     load, Load in Place, an edit that shifts an ordinal, a drag's commit
//     that does not carry), during which no pass starts one (lay_flags),
//     and every drop, delete, undo or redo on its frame (land_flags_on).
//   WHAT LANDS AT ONCE (an enter or a resize dropped, its flag painted
//     whole; an exit landed at 0): the system's "Remove animations"
//     (gui_animators_enabled), a page of the chrome over the lanes or no
//     audio (canvas_scroll_veiled), the history view standing (its every
//     pass and frame; the lane's motion alone runs there, THE COLUMN'S
//     SWITCH below), a switch of
//     tab, column or audio view, an undo's or a redo's among them (NOTHING
//     ENTERS AFTER A SWITCH OF PICTURE, architect 2026-12-04; a switch of
//     the column then moves the whole lane where its road asks it, THE
//     COLUMN'S SWITCH below), and Load in
//     Place (land_all beside the corners' seats), a pass whose record does
//     not stand (a load or a piece's open); an enter and an exit, not a
//     resize, at every store write that asks none of them (`warp_generation`
//     / `phase_generation`, the stores' generations as the last asking act
//     left them: an edit's commit, a drag's commit, a load, a write of the
//     other column's store; A RESIZE above);
//     an enter also where a drag carries its marker (CueDraw's in_drag), where
//     its flag has no pixel on the lane, where another act's drop, delete,
//     undo or redo stands on its frame (the ordinal it is keyed by would
//     name another marker), where its label changes (A RESIZE above), and a
//     delete of it, whose exit then collapses from the width
//     it was painted at. AN EXIT lands where an undo or a redo enters a flag
//     on its frame (an undone drop redone, a delete undone, while the record
//     collapses): the record is painted at nothing and the enter starts
//     from nothing, the newer act's motion alone (ask_flag_restore). A
//     second Drop, Delete, undo or redo while records run adds its own. A
//     resize also lands, and none starts, UNDER THE HAND: where a drag
//     carries its marker (in_drag) and, on every flag, while a value drag
//     or a tempo drag stands (CueLaneHover::values_under_hand: each rewrites
//     a label at every motion — the pressed marker's, or the tempo drag's
//     governor's — so the label follows the hand at once, and its lift
//     writes no new label, so nothing runs at the lift).
//   THE COLUMN'S SWITCH (architect 2026-12-04, reopening the switch at
//     once by his word: "I did intend for the warp to phase and vice versa
//     switch to also have animations ... they would basically be the
//     appearing and disappearing, the same as marker drop, marker delete";
//     of the acts that switch and make a marker, "Paste and any that switch
//     warp to phase should have no [second motion] when the switch happens,
//     they should already have been placed ... for the pace, that would add
//     more time to the transition"): AT A SWITCH OF THE MARKER COLUMN THE
//     OUTGOING COLUMN'S FLAGS COLLAPSE AND THE INCOMING COLUMN'S EXPAND, IN
//     UNISON, each as a deleted and a dropped flag does. THE ACT IS AT ONCE:
//     the column, the keys, the selection, the stem, the lead-in's band (its
//     picture riding the lane's share: THE PHASE-RESET LEAD-IN BAND, ITS
//     MOTION),
//     every decision and every hit test are the incoming column's from the
//     act's instant. WHICH SWITCHES: the pair's key
//     (GuiActiveViews::select_active_markers_view), the drop from the warp
//     column (GuiInputHandler::drop_phase_reset_crossing, Drop's hold), the
//     paste into the phase-reset column
//     (PhaseResetPropagate::land_paste_in_phase_reset_view) and AN UNDO OR A
//     REDO THAT SWITCHES THE COLUMN AND NEITHER THE TAB NOR THE AUDIO VIEW
//     (Undo::restore_history_entry; architect 2026-12-04: "it should happen
//     all at once at the animation, just like the column switch, except ...
//     the markers that are affected be highlighted"), each asking it
//     (capture_flag_lane before its switch, ask_flag_lane after its writes,
//     app_state.h); A MARKER THE SAME ACT MAKES IS ONE OF THE INCOMING
//     FLAGS, on the one motion, its own enter landed by the ask, AND SO ARE
//     THE MARKERS A RESTORE PUTS BACK, selected as the restore selects them,
//     with no enter, exit or resize of their own (ask_flag_restore is not
//     asked on a switch of picture). AND THE HISTORY VIEW'S EDGES, THE SAME
//     MOTION, every edge that replaces the flags the lane lists while the
//     waveform stands (architect 2026-12-04: "it should work like going
//     into warp or phase, switching from one to the other, because it's
//     just the waveform doesn't change"; of a step of the walk, "Two, yes"):
//     the view's ENTRY (the live column's flags out, the viewed delta's
//     items in), its EXIT over a standing picture (the mirror: bare `h`, the
//     scan's failure, the commit act's close, Revert), A LOAD IN PLACE
//     FROM IT (the same exit, the view's items collapsing as the LOADED
//     flags expand, the motion asked after the load's writes; architect
//     2026-12-06: "shouldn't it slide in?"; GuiInputHandler::
//     apply_recipe_in_place's declaration), a STEP OF THE WALK, a change
//     of the walk or the reading, and the view's own Warp / Phase
//     Reset switch (the pair's key above, which captures and asks itself,
//     GuiActiveViews::select_active_markers_view), the view's own four
//     edges each capturing at its head and asking through their one
//     republish (GuiInputHandler::republish_history_lane_now); the view's items are
//     its own (a moved marker two of them), and the view's every pass lands
//     each flag's own record while the lane runs (land_flag_records). AT
//     ONCE: a close that is part of a load, the render player's Load in
//     Place (under the page's leaving) or a pull (architect 2026-12-04:
//     "For now, leave that instant"; close_history_mode's `lane_moves`). A Material borrowing as the
//     column's switch is: the spec names no pattern for one set of content
//     replacing another in place, and the lane's motion is Enter and exit
//     on each flag, one share for the whole lane, no fade. EVERY OTHER
//     ROAD INTO THE SWITCH (GuiActiveViews::switch_active_markers_view_to)
//     IS AT ONCE, the flags standing already placed — an undo's or a redo's
//     restore that also switches the tab or the audio view (its slide
//     carries the entered column whole, canvas_scroll.h's THE SLIDE) among
//     them — as are, where
//     it is asked, "Remove animations", a slide in flight (the picture is in
//     motion) and a switch with no flag to move on either side. A SWITCH
//     WHOSE ACT'S CAMERA FLIES — an undo or a redo into the other column, a
//     paste or Drop's hold whose landing moves the camera — MOVES ALL THE
//     SAME, the lane's motion beside the flight (BESIDE THE CAMERA, below);
//     THE SLIDE'S RULE IS THE SAME SHAPE (canvas_scroll.h's THE SLIDE:
//     the act's one road, the motion asked after it by the roads that
//     move). ONE MOTION FOR THE WHOLE LANE (`lane`): one spring, its
//     share s from 0 to 1 on
//     the fast spatial pair (its first frame records the time and moves
//     nothing); EVERY INCOMING FLAG painted from its left edge to s times
//     its laid width, never past its room, its label clipped by the box as
//     painted (an enter's picture, lane_paint_x1, render.cpp), but where a
//     record of its own stands (a Drop, a Delete or a label's change in the
//     incoming column while the lane runs asks its own, and the flag follows
//     it), under the hand (a marker drag carrying it: whole), and under
//     "Remove animations"; THE OUTGOING COLUMN'S FLAGS AS LAST PAINTED — the
//     pass's layout at the act, its looks, its labels as laid, its widths as
//     painted, every flag with a pixel on the lane (cue_pass_capture_lane:
//     no cap but the pass's own, the flags its iterator laid out on the
//     glass; at an overview of crowded stubs every stub is one) — painted
//     at 1 − s of their widths, UNDER THE EXITS' RECORDS AND THE LIVE
//     FLAGS, each at its frame's exact place on the picture each pass lays
//     (a pan, a zoom, a fling, a flight and the stretch carry them as marks
//     in the song's time; a zoom re-lays the incoming flags with the
//     crowding at once), ENDING AT THE SHARE'S FIRST CROSSING OF 1 (no
//     bounce at the end of a collapse; the incoming flags keep the spring's
//     overshoot inside their room). The outgoing record is no marker: no
//     press, no hover, no double tap, no stem; the incoming flags' hit boxes
//     are their painted boxes frame by frame, and a contact on the lane acts
//     on the picture last painted and stops nothing of the lane's (it is no
//     camera's motion; an earlier act's flight it meets is caught as at
//     any contact, canvas_scroll.h's THE CAMERA IN FLIGHT, 5). EVERY
//     ENTER, EXIT AND RESIZE STANDING LANDS AT THE SWITCH, before the lane
//     starts (the switch's land_all, and the ask's). A SECOND SWITCH WHILE
//     IT RUNS lands it — the outgoing record dropped — and starts its own,
//     the flags now outgoing collapsing from the widths they were painted
//     at; no queue, no reversal with velocity. It lands with every record
//     (land_all, land_lane) at a switch of tab, column or audio view, a
//     load, Load in Place (whose roads from the history view then start
//     their own), a page of the chrome over the lanes or no audio
//     and "Remove animations"; a store write, the history view and a
//     flight, its own act's or a later one's, leave it running. THE COST: A MOVING FRAME RE-LAYS AND REPAINTS THE WHOLE
//     LANE'S FLAGS' STRIP ONCE, as a pan's frame does — the flag cache's
//     check finds the share moved (FlagCache::fp_lane_share, a content
//     field), so its rebuild lays out every flag the iterator admits, lays
//     every outgoing flag on its place, paints the strip and declares the
//     strip across the waveform's columns as its one flag rect (the
//     narrow road's rule, maybe_rebuild_flag_cache's tail); the tick's
//     compare declares the strip (cue_hover_regions) to invite each frame;
//     nothing is added to the GPU's road and at rest nothing is damaged. It
//     runs the fast spring's time (CanvasScheme.send's arithmetic): the
//     outgoing record gone at the first crossing of 1, about 165 ms in (the
//     fifth frame of the 30 beat after the one that records the time), the
//     crest at about 193 ms and rest at about a quarter of a second (some
//     seven or eight frames, for a widest flag of 150 to 400 device px). ITS
//     AT-REST TEST is a quarter of a device px of the widest flag it moves,
//     taken by its first pass (paint_cues; GuiSpring::
//     set_min_visible_change).
//   A MOVE (architect 2026-12-04: "a marker that's moved by hand doesn't get
//     animated. Because it's supposed to be precise ... But when the program
//     moves a marker, that should be animated. Just like the trim"; of the
//     key's nudge, "One, yes"; of the picture, "the regular markers already
//     have a slide style motion ... It's the waveform that's sliding
//     behind"; of an undone move, "We could use something like that for
//     the undo move. I think that would be more accurate"): A MARKER THE
//     PROGRAM MOVES — A KEY'S NUDGE, AN UNDO'S OR A REDO'S RESTORE — SLIDES
//     FROM THE PLACE ITS FLAG WAS PAINTED AT TO ITS NEW PLACE, FLAG, STEM AND
//     PLAYHEAD ONE THING, as the trim's flags ride their edges (AppState::TrimScrimMotion's
//     FLAG, STEM AND EDGE ONE THING). MATERIAL'S WRITTEN SPEC, read in the
//     pages in hand (Motion, How it works: "Spatial spring tokens are used
//     for animations that move something on screen, for example the x and y
//     position, rotation, size, rounded corners."; Transitions, Applying
//     transitions: "Avoid content shifting positions or instantly popping in
//     as it loads"); THE SPRING IS THE TRIM'S, the theme's default spatial
//     pair (canvas_scheme()'s default_spatial_damping / _stiffness), no new
//     number. THE ACT IS AT ONCE: the store, the cursor, the selection, the
//     undo entry, the render's trigger and every decision read the committed
//     frame from the act's instant (the flags under the playhead, the stem
//     record, the bar's absence over the flag: playhead_rests_on_flag on the
//     committed places); THE SHOWN PLACE IS PRESENTATION ALONE, read by the
//     flag pass, the playhead's line and the hit boxes the pass publishes.
//     ONE RECORD A MOVING FLAG (`moves`; a nudge moves one marker, a group
//     press collapsing to its focus first; a restore every row its pairing
//     finds moved, ask_flag_restore), the records of one act from its one
//     instant on one spring pair, in unison by construction ("Elements are
//     grouped and move along a primary axis", Transitions, Applying
//     transitions, read), bounded by THE CAPACITY (below: the first in the
//     lane's order move, the rest land at once), each keyed by its cue's key
//     AFTER the act (its frame moved, so its key did), its spring THE SHOWN PLACE IN THE DISPLAYED
//     DOMAIN (a paint sample, frame_to_paint_sample's domain, unrounded in
//     flight), from the place the flag was last painted at — a Move already
//     running on that marker goes on from where it stands, with its
//     velocity (GuiSpring::animate_to, the trim's retarget), so repeat taps
//     retarget and never restart from rest — to its committed paint sample,
//     landing on it to the bit. ONE BODY FOR ITS TWO ASKERS (ask_flag_moves,
//     app_state.h): the nudge's one tail (finish_position_nudge,
//     ask_flag_move) and the restore's (ask_flag_restore), each recording
//     the stores' generations as every ask does. A row whose two places
//     paint alike asks none. A MOVE SLIDES WITH ITS LABEL'S WIDTH AT ONCE, its
//     key moved, so the pass finds no flag of that key before it and starts
//     no resize, EXCEPT THE RESTORE'S ONE ROW BOTH MOVED AND REWRITTEN
//     (`rewritten`), whose label resizes on the sliding box (A RESIZE,
//     above). ITS AT-REST TEST is the trim's: a quarter of a device px at
//     the zoom standing, re-read every frame (spp / 4 displayed frames, the
//     displayed-domain form of trim_scrim_min_visible_change), so a nudge too
//     small to see at that zoom rests on its first frame.
//     THE LAYOUT: the flag pass lays that cue AT ITS SHOWN PLACE before the
//     crowding (paint_cues), so its box, its square corner, its hit box and
//     its damage follow the shown place frame by frame and the crowding is
//     taken among the flags as they stand shown — a flag that crosses a
//     neighbor in flight is laid as it falls (the store's order changed at
//     once; the trim's flags' own answer for a crossing). A moving frame
//     re-lays and repaints the strip (FlagCache::fp_move_word, a content
//     field of the flag cache's fingerprint).
//     THE PLAYHEAD'S LINE: where the act landed the playhead on a moving
//     flag (the nudge's (e), the restore's visual tail; seat_flag_moves_line)
//     the line is that flag's stem and IS PAINTED AT
//     ITS SHOWN PLACE while the Move runs, the cursor stands where the act
//     left it and the flag stays selected (playhead_rides_move, app_state.h;
//     playhead_exact_x): it never parts from its flag. A LATER ACT THAT
//     TAKES THE SELECTION FROM THE FLAG OWNS THE LINE, on the same frame too
//     (a skip that selects the trim flag there): the selection's one publish
//     lets the line go (release_flag_moves_line), the flag slides on alone,
//     stemless as an unselected flag is, and the line stands at the cursor
//     judged at rest. THE PLAYHEAD ALONE NEVER SLIDES (THE PLAYHEAD IS
//     THE SLIDER'S HANDLE, above): a playhead standing elsewhere, and a
//     cursor any other act moves, is at once.
//     UNDER A HELD KEY'S RUN A MOVE IS PACED, NO SPRING (architect
//     2026-12-25, of the held nudge's stop: "The dead stop seems the more
//     natural one. I don't think a spring at release would make sense. So
//     if a spring on release is used in source view ... then it should be
//     removed."; canvas_scroll.h's THE PACED SHARE is the pace's one
//     statement — the period, the leg and its clock, the run's end, "Remove
//     animations" — and this paragraph says only what is the flag's). WHERE
//     THE ACT THAT ASKS A MOVE IS A STEP OF A HELD KEY'S RUN
//     (act_is_paced_run_step, canvas_scroll.h: the position nudge of source
//     view and of the phase-reset column, held), the record is PACED
//     (`paced`): its spring only carries a place in the displayed domain,
//     to its committed place on the step's leg (act_run_leg, the same leg
//     the step's camera takes), its velocity the pace; each frame moves it
//     by that pace, held at the committed place, and it lands there
//     (GuiInputHandler::step_flag_widths, step_paced_place). NOT HELD, that
//     place is the place shown, from where the flag stands shown: a Move in
//     the air on that marker and not held goes on from its place, as
//     above. HELD (THE HOLD POSTURE, below), the place shown is the held
//     x's, and the spring's place is read only as the leg's progress: from
//     the predecessor's committed place where one was held (`leg_from`),
//     its share of the leg and its time left. So under a run the flag goes
//     from place to place at one speed and stops dead on its last, the
//     run's end telling it nothing; a spring retargeted at every step, the
//     form it replaces, chased each new place and settled after the last.
//     A SINGLE TAP SLIDES ON THE SPRING, as above. IN THE HOLD POSTURE the
//     paced record is held as any (below) and stands in its column on the
//     flight's share, which the same step paces (canvas_scroll.h's A RUN'S
//     STEP PACES ITS CAMERA), its own place stepped beside that share on
//     the same leg. UNDER A SPRING'S FLIGHT THE STEP RE-BASES IN THE AIR
//     (rebase_flight_leg: under the lit hold, the car's undo or redo inside
//     the run flew the camera on its spring) the share is that spring's,
//     and only the step's added offset (the flight's leg) and the Move's
//     own place run on the leg. WHERE NO FLIGHT OF ITS ACT CARRIES IT — the
//     step could not move the camera: the hold at a song's wall, at either
//     end, the camera of an earlier step perhaps still in the air — IT STAYS HELD
//     ON THE SCREEN AND LEAVES ITS COLUMN FROM THE PLACE AS SHOWN: from
//     the x its flag was painted at to the x its committed place paints at
//     on the brain's landing, on its own leg's share (its spring's place
//     read as a share of its travel from `leg_from`). Its x is that
//     share's alone whatever camera still moves under it, so it never
//     jumps to its committed frame and never steps back. IT LEAVES ITS
//     HOLD IN ONE OF TWO WAYS (GuiInputHandler::step_flag_widths, A PACED
//     MOVE OFF ITS FLIGHT'S SHARE). ITS LANDING STANDS — the flight it
//     rode arrived, or, where none of its act carried it, its own leg
//     arrived with the camera on that landing —: it lands at its committed
//     place, where its flag was last laid. ITS RIDE CUT SHORT — the camera
//     standing is not that landing and no live flight goes to it: a
//     contact's catch stopped the camera on the way, or any other end of
//     the flight short of it —: THE FLAG GOES ON FROM WHERE IT WAS
//     PAINTED, its shown x's place on the camera as it stands now, IN ONE
//     OF TWO WAYS, BY WHAT CARRIED IT LAST. THE RUN'S OWN PACED RIDE — a
//     paced flight, the ordinary step's; a spring's flight whose spring
//     had come to rest, its leg alone moving the camera; or no flight of
//     its act, its own leg at a wall —: AT THE RUN'S STRAIGHT PACE to its
//     committed place over the time its leg had left, and stops dead. It
//     is then a paced Move not held, and a step that follows continues its
//     leg (its time left and its clock), as it continues any paced Move's.
//     A SPRING'S FLIGHT STILL ON ITS SPRING (`rode_spring`, the last frame
//     that engaged it; the flight a step re-based, above): the travel left
//     is that spring's, which the leg's time says nothing about, so the
//     record is PACED NO MORE and goes on as a Move no run paces does
//     where its flight ends short (THE HOLD POSTURE's ONE RULE, below): on
//     its own spring, the default spatial spring, to its committed place;
//     the erase pass, ask_flag_moves' `goes_on` and "Remove animations"
//     read it as the spring's Move it now is, and a step that follows goes
//     on from its spring's place as from any. A paced ride with no time
//     left (a pace of nothing) takes the same spring (resting at once
//     where the flag already stands at its place) rather than landing.
//     Either way nothing jumps, and the pace's way never steps back. A
//     step that follows a held one starts its own leg from the held x.
//     "REMOVE ANIMATIONS" neither refuses nor lands a paced Move
//     (ask_flag_moves, step_flag_widths). WHAT LANDS IT AT ONCE is what
//     lands any Move (below); AN ACT INSIDE THE RUN THAT IS NO STEP OF IT
//     AND MOVES THE SAME MARKER (an undo from the car; a tap of the other
//     arrow would take a second pointer) carries it on as it carries any:
//     from a predecessor not held, on the spring from where it stands with
//     the pace as its velocity (ask_flag_moves' `goes_on`); from a held
//     one, its spring from rest at that one's committed place, the x it
//     was painted at serving as the anchor where the act's own hold seats
//     the new record (THE COLUMN A HELD ACT HOLDS, below). That spring,
//     and the restore's camera flying on one, stand with the system's
//     animations on alone: under "Remove animations" the restore asks no
//     Move (ask_flag_moves' first refusal), the paced one lands with its
//     row (ask_flag_restore's land_flags_on) and its camera stands at once
//     (no blend starts, map_blend_may_run, and no flight). An
//     act that asks nothing on its frame leaves it riding to its place.
//     THE HOLD POSTURE (NudgeCamera::HoldColumn): the camera's move is a
//     key's camera move and FLIES (canvas_scroll.h's THE CAMERA IN FLIGHT;
//     Viewport::hold_subject_column_after_nudge raises the animated mark for
//     the nudge and for the singleton restore of the held marker whose
//     focus the step moves (a restore that lands on another marker holds no
//     column, AppState::camera_hold),
//     hold_flag_move seating the record,
//     Undo::restore_visual_tail's THE HOLD POSTURE; AND AN ACT THAT CHANGED
//     THE MAP FLIES ITS CAMERA ON ITS BLEND'S SHARE, the same flight for
//     this rule, A MOVE UNDER A MAP CHANGE below), and while THE ACT'S OWN
//     FLIGHT
//     stands — the flight this act started or retargeted (GuiCameraFlight::
//     act the Move's own `act`; each repeat tap a new act that retargets the
//     flight and carries the Move on under its own stamp), its landing the
//     one the act left (`land_*`) — THE FLAG'S SHOWN PLACE IS DERIVED FROM THE
//     FLIGHT'S OWN SHARE: from the x it was painted at to the x its committed
//     frame paints at on the landing, on that share — the held column, so
//     flag, stem and line stand still while the waveform, the ruler and every
//     other flag scroll, ONE MOTION, NO SECOND SPRING (the flight itself);
//     where the hold's column
//     was clamped to an edge column the flag travels the clamp's distance on
//     the same share. WHERE A MOVE NO HELD KEY'S RUN PACES LEAVES THE
//     FLIGHT'S SHARE, ONE RULE, whether the flight ends (its rest, a
//     contact's catch, a retarget by another act) or never began (the
//     camera did not move — the hold at a song's wall, or a hold that meets
//     the landing an earlier act's flight still holds, that flight then not
//     this act's — or the landing was the camera shown): THE FLAG GOES ON
//     FROM WHERE IT WAS PAINTED on its own spring, from the place its shown
//     x (its anchor's, where no flight frame moved it) stands on under the
//     camera as it stands, so nothing jumps. A PACED MOVE leaves it by its
//     own rule (A MOVE, UNDER A HELD KEY'S RUN, above: it lands where its
//     landing stands, goes on at the pace where its own paced ride was cut
//     short, stays held on its own leg where no flight of its act carries
//     it, and, where the ride cut short was a spring's flight still on its
//     spring, is paced no more and takes this rule). THE POSTURE DARK: the flag slides
//     on its own spring in the song's time, also where the same act's camera
//     flies — the nudge's keep-visible edge-align that pages, the landing
//     owner's Restore for a restore's group or its singleton with the hold
//     dark —: its place a mark on the moving picture, the flag and the
//     camera started on one frame on the one spring pair (BESIDE THE
//     CAMERA, below).
//     WHAT LANDS A MOVE AT ONCE (the flag at its committed place on the next
//     pass): under the hand (a marker drag carrying it, a value drag or a
//     tempo drag standing: paint_cues), "Remove animations" (a spring's
//     Move; a paced one runs under it), a page over the lanes or no
//     audio, a switch of tab, column or audio view, the history view and its
//     edges, a load, Load in Place, the lane's seat (land_all's roads), an
//     act's drop, delete, undo or redo on its frame (land_flags_on) — A
//     DELETE OF IT collapsing its exit from the box as painted at its shown
//     place (FlagWidthMotions::Exit's `shown`) —, EVERY STORE WRITE THAT
//     ASKS NOTHING (the stores' generations, land_enters_and_exits: a label's
//     write, a drag's commit), and A MAP CHANGE OF ITS OWN ACT WHOSE BLEND
//     A TERM REFUSES (below); an act that asks on
//     another frame (a drop elsewhere) leaves its key naming its marker, and
//     it runs on, as it runs through every flight; AN UNDO OR A REDO
//     OF IT, OR A NUDGE OF IT AGAIN, goes on from where it stands with its
//     velocity, re-keyed (ask_flag_moves' `running`). THE LEAD-IN'S
//     BAND of a moving reset stands at its flag's shown place, band, flag,
//     stem and line one thing (THE PHASE-RESET LEAD-IN BAND, ITS MOTION).
//     THE COLUMN A HELD ACT HOLDS IS THE COLUMN THE FLAG WAS LAST PAINTED IN:
//     where a Move of that marker runs and has been painted (repeat taps, an
//     Undo mid-flight), the camera's hold and the new record's anchor take
//     its painted x (finish_position_nudge; the restore's singleton arm,
//     `anchored`), so the marker stays in the column the pen saw. A RUNNING
//     MOVE GOES ON ONLY FOR ITS OWN MARKER (its key before the act, rank
//     included; no other marker's motion on the same frame is taken). A
//     MOVING FLAG IS LAID WHERE ITS SHOWN BOX OR ITS COMMITTED PLACE HAS A
//     PIXEL ON THE LANE (render_flag_boxes_impl's second admission). AN
//     EXIT OR A LANE CAPTURE OF A MOVING FLAG collapses at its shown place (a
//     held one's on the camera as it stood, `shown_place`). A MOVE UNDER A
//     MAP CHANGE (architect 2026-12-07; canvas_scroll.h's THE MAP'S BLEND):
//     a restore that changes the map the lane is painted through asks its
//     Moves from the places painted on the map as painted (the blend's own
//     start, act_painted_target_map) to the committed places on the live
//     map (FlagMoveBasis::to_map; a held undo's or redo's asked once, of
//     its one restore, from the picture before the hold to its last map), and
//     they run in unison with the map's blend, which
//     lays every other flag — A MOVE is the blend's one-mark case, and the
//     pass lays a moving flag at its Move's place alone, so none moves
//     twice; where the blend does not run (a slide, the start's own
//     refusals) they land at the act's end with the map, a re-render
//     (GuiInputHandler::settle_map_blend); a lane's switch is no such case,
//     its motion running beside the blend (canvas_scroll.h's THE LADDER).
//     WHERE THAT ACT MOVED
//     ITS CAMERA, THE CAMERA RIDES THE BLEND AND THE MOVES RUN WITH BOTH
//     (architect 2026-12-25; canvas_scroll.h's THE LADDER, THE CAMERA RIDES
//     THE BLEND, the rule): a Move's two places are the displayed domain's
//     and the first frame's camera is the camera shown, so its flag leaves
//     from the x it was painted at and reaches its committed place with
//     the picture — no flag ahead of the picture, none moving twice. A MOVE
//     OF THE HOLD POSTURE STAYS HELD THERE and rides the flight's share as
//     under any flight of its own act (THE HOLD POSTURE, above): an undo's
//     or a redo's singleton under the hold has flag, stem and line on that
//     share from the x the flag was painted at to the held column — standing
//     still where the playhead rested on that flag — while the picture comes
//     to them. WHERE THE BLEND RUNS AND NO CAMERA RIDES IT (the act moved none,
//     or one with no visible travel) the act's end lets a held Move go of
//     its hold (GuiInputHandler::end_camera_act) and it runs as asked from
//     its place under the map as painted. A MOVE ASKED FRESH IN AN ACT THAT
//     MET A MOVING PICTURE starts on the share's clock (the same body), its
//     first frame stepping with the picture's.
//     THE COST: a moving frame re-lays and repaints the flags' strip once on
//     the CPU (a pan's frame of the lane: every flag the iterator admits laid
//     and painted, the moved flag's boxes declared by the narrow road), and
//     the tick declares the waveform's area while it runs (tick_flag_move,
//     the trim's slide's pattern), for the line; nothing is added to the
//     GPU's road. In the hold posture the frames are the camera flight's own.
//     At rest nothing: no frame asked, no damage.
//   BESIDE THE CAMERA (canvas_scroll.h's THE LADDER, the rule's one
//     statement; architect 2026-12-25: "Number two, agree.", to the flags
//     running under the flight everywhere, combined, not dropped): EVERY
//     RECORD AN ACT ASKED RUNS AS ASKED BESIDE THAT ACT'S OWN FLIGHT AND
//     BESIDE ITS MAP'S BLEND — its enters, its exits, its resizes, its
//     Moves and the lane's motion where it asked one —, each a mark in the
//     song's time on the moving picture, laid through the camera and the
//     map each frame paints; the held column's Move rides the flight's own
//     share instead (A MOVE, THE HOLD POSTURE). ONLY A SLIDE OF THE CANVAS
//     COLUMN LANDS THEM (nothing enters after a switch of picture). A Move
//     carries the act it was asked in (`act`, raised by
//     each act's entry, 0 outside an act; FlagWidthMotions' struct comment
//     names its readers).
//   THE CAPACITY: kCapacity of each, FlagCornerMorphs' bound; an act that
//     enters, exits, resizes or moves more flags (a delete, an undo or a redo,
//     Flatten, Inherit on a group) moves the first of them in the lane's
//     order and lands the rest at once; a flag with no pixel on the lane
//     gets no record.
//   THE MOTION: stepped at the painting frame's own time in the pre-paint
//     hook with the canvas's other springs (GuiInputHandler::
//     step_flag_widths); the lanes' compare (cue_pass_hover_damage, the
//     tick's) declares a running record's box — the entering or resizing
//     flag's laid box widened by its painted width before and now, the
//     collapsing record's box — which invites each
//     frame, and the frame's in-place repaint (cue_pass_sync_hover) clears
//     that box over the strip's rows and paints there the records and the
//     live flags it meets, the records first: AN ENTER'S, AN EXIT'S OR A
//     RESIZE'S MOVING FRAME REPAINTS ITS OWN FLAGS' BOXES and never re-lays
//     or repaints the whole lane (the lane's share and a Move's place are
//     content fields of the flag cache's fingerprint, and their moving
//     frames re-lay the strip: THE COLUMN'S SWITCH's and A MOVE's cost); at
//     rest nothing is damaged. THE START'S COST: a resize's compare is the
//     rebuild's, one number a flag (`label_w`) against its key's flag in the
//     pass before, found by a walk alongside the pass. Many labels changed
//     at once (Flatten, Inherit on a group) repaint, each moving frame, the
//     union of their boxes, merged where they meet: at most the flags' strip
//     across the lane's width, the CPU's in-place repaint of those columns
//     and never the waveform. THE AT-REST TEST is SpringForce's with
//     kFlagWidthMinVisiblePx, a quarter of a device px of the box's width
//     (the minimum visible change in the share, that px over the width at
//     the start, or over the change for a resize; the canvas's least
//     visible change, as the corners' and the scrim's tests take it). THE
//     ACT IS NEVER DELAYED.
// THE PAINTED RECORD'S INK is the lane pass's own (render.cpp's ExitInk, a
// FlagExitInk): the record holds it by this base, which says what the cache
// shows of it — `painted` and its real span — for the settle and the
// pass's damage.
struct FlagExitInk {
    virtual ~FlagExitInk() = default;
    bool   painted    = false;
    double painted_x0 = 0.0;
    double painted_x1 = 0.0;
};
// THE LANE'S OUTGOING FLAGS' INK (THE COLUMN'S SWITCH, above): the pass's
// layout at the act, every flag of `listing` with a pixel on the lane as
// last painted (render.cpp's LaneInk, cue_pass_capture_lane), `count` of
// them, `widest` the widest painted width among them, device px.
struct FlagLaneInk {
    virtual ~FlagLaneInk() = default;
    uint64_t    listing = 0;
    std::size_t count   = 0;
    double      widest  = 0.0;
};
struct FlagWidthMotions {
    // A MOVE CARRIES `act`, THE ACT IT WAS ASKED IN
    // (`act` below while it stands, 0 outside an act) — ITS READERS: a held
    // Move rides the flight of its own act alone (A MOVE, THE HOLD POSTURE;
    // GuiInputHandler::step_flag_widths), and an act's end settles its own
    // Moves under its blend (GuiInputHandler::end_camera_act,
    // settle_map_blend).
    struct Enter {
        CueKey    key{};
        GuiSpring spring;
    };
    // AN ASK: the key an act asked to enter, read by the next pass.
    struct Ask {
        CueKey   key{};
    };
    // AN EXIT: its listing and its marker's authored frame (the land rules'
    // terms and its place), `shown` the displayed place it stands at where
    // the deleted flag was a Move's in flight (A MOVE, above: its exit
    // collapses where it was painted, not at its committed place).
    struct Exit {
        uint64_t                     listing = 0;
        int64_t                      frame   = 0;
        std::optional<double>        shown;
        GuiSpring                    spring;
        std::shared_ptr<FlagExitInk> ink;
    };
    // A RESIZE: its flag's key, `from_w` the width it was last painted at
    // when the pass found its label changed (device px from its left edge),
    // its spring the share of the change from 0 to 1.
    struct Resize {
        CueKey    key{};
        double    from_w = 0.0;
        GuiSpring spring;
    };
    // THE LANE'S MOTION (THE COLUMN'S SWITCH, above): `live` while it
    // runs, `listing` the incoming column's, `spring` the share s, `sized`
    // once a pass has taken its at-rest test from the widest flag it moves,
    // `outgoing` the outgoing flags as last painted, null once their
    // collapse has ended.
    struct Lane {
        bool                         live    = false;
        uint64_t                     listing = 0;
        bool                         sized   = false;
        GuiSpring                    spring;
        std::shared_ptr<FlagLaneInk> outgoing;
    };
    // A MOVE (A MOVE, above), one a moving flag, standing while it runs:
    // `key` its cue's after the act, `spring` the shown place, a
    // displayed-domain paint sample
    // running to its committed one; `line` where the act left the playhead
    // on its flag, the line riding it while the cursor stands at `cursor`;
    // `held` in the hold posture while the camera's flight for this act
    // stands — the flight known by its landing (`land_zoom`, `land_start`,
    // `land_origin`), `engaged` once a frame has found it, the shown place
    // then `shown_x` (device px from the waveform's first column), on the
    // flight's share from `x_from`, the x the flag was painted at; `painted`
    // and `painted_x`, the x the last pass laid the flag at; `paced` where a
    // held key's run paces it (A MOVE, UNDER A HELD KEY'S RUN): `spring`
    // then only carries the place, its velocity the pace in displayed
    // frames a second and its clock the last frame's, and no SpringForce
    // steps it — lowered where a held one's ride is cut short on a spring's
    // flight, or with no time left (`rode_spring`), the record a spring's
    // Move from there.
    struct Move {
        CueKey    key{};
        GuiSpring spring;
        bool      paced   = false;
        // A PACED MOVE'S PLACE AT ITS LEG'S START (the `from` its ask handed
        // its spring): with the spring's value and its end, the leg's share,
        // which a held paced Move that no flight carries rides in screen x
        // (A MOVE, UNDER A HELD KEY'S RUN).
        double    leg_from = 0.0;
        // THE SHARE IT RODE WAS A SPRING'S: the share the flight gave on the
        // last frame that engaged it was a spring's still running (a flight
        // not paced whose spring still ran), written for every Move a flight
        // of its act engages, a tap's among them, so at a cut it is the last
        // ride's; lowered by the hold's seat (hold_flag_move). Read for a
        // paced Move alone, where its ride is cut short, and there it is a
        // step's leg re-based onto a spring's flight in the air, the travel
        // left being that spring's and no leg's (A MOVE, UNDER A HELD KEY'S
        // RUN).
        bool      rode_spring = false;
        bool      line    = false;
        int64_t   cursor  = 0;
        bool      held    = false;
        bool      engaged = false;
        double    land_zoom   = 0.0;
        int64_t   land_start  = 0;
        int64_t   land_origin = 0;
        double    x_from  = 0.0;
        // `anchored`: `x_from` is a running Move's painted x, the column the
        // flag stood in (the held acts' anchor); `shown_place` the held
        // flag's shown x as a displayed place on the camera as it stood at
        // the last step (an exit or a lane capture taken mid-flight
        // collapses there).
        bool      anchored    = false;
        double    shown_place = 0.0;
        double    shown_x = 0.0;
        bool      painted   = false;
        double    painted_x = 0.0;
        uint64_t  act       = 0;
        // A MOVED FLAG WHOSE ROW WAS REWRITTEN WITH ITS FRAME (the restore's
        // one rewritten marker, ask_flag_restore's (c), app_state.h): `was`
        // its key before the act, and `rewritten` the ask, spent by the
        // first pass that lays the flag (lay_flags), which takes the flag
        // the pass before painted under `was` as the flag it was — so a
        // label the restore changed resizes from the width painted, on the
        // sliding box, as a row rewritten in place does. A Move of a row
        // whose other fields stand (a nudge, a drag) asks nothing.
        CueKey    was{};
        bool      rewritten = false;
        // THE PLACE THE FLAG CACHE'S FINGERPRINT READS: the held x, else the
        // spring's displayed place.
        double place() const { return held ? shown_x : spring.value; }
    };
    static constexpr std::size_t kCapacity = FlagCornerMorphs::kCapacity;
    static constexpr double kFlagWidthMinVisiblePx = 0.25;
    std::vector<Enter>  enters;
    std::vector<Exit>   exits;
    std::vector<Resize> resizes;
    Lane                lane;
    std::vector<Move>   moves;
    std::vector<Ask>    asked;
    long long warp_generation  = -1;
    long long phase_generation = -1;
    // THE ACT STANDING: raised by every act's entry from `acts`, the count
    // of acts (GuiInputHandler::begin_camera_act), lowered to 0 at its end
    // (end_camera_act); stamped on each Move, exit and ask made meanwhile.
    uint64_t act  = 0;
    uint64_t acts = 0;
    const Ask* find_ask(const CueKey& k) const {
        for (const Ask& a : asked)
            if (a.key == k) return &a;
        return nullptr;
    }
    FlagWidthMotions() {
        enters.reserve(kCapacity);
        exits.reserve(kCapacity);
        resizes.reserve(kCapacity);
        moves.reserve(kCapacity);
    }
    Move* find_move(const CueKey& k) {
        for (Move& mv : moves)
            if (mv.key == k) return &mv;
        return nullptr;
    }
    Enter* find_enter(const CueKey& k) {
        for (Enter& e : enters)
            if (e.key == k) return &e;
        return nullptr;
    }
    Resize* find_resize(const CueKey& k) {
        for (Resize& r : resizes)
            if (r.key == k) return &r;
        return nullptr;
    }
    // THE MOVES LAND: every record dropped, each flag at its committed place
    // at the next pass.
    void land_moves() { moves.clear(); }
    // THE MOVES' PLACES IN ONE WORD, the flag cache's fingerprint's
    // (FlagCache::fp_move_word): FNV-1a over each Move's key and its place's
    // bits, 0 at rest.
    uint64_t moves_word() const {
        if (moves.empty()) return 0;
        uint64_t h = 1469598103934665603ull;
        const auto fold = [&](uint64_t v) {
            for (int b = 0; b < 8; ++b) {
                h ^= (v >> (8 * b)) & 0xFFu;
                h *= 1099511628211ull;
            }
        };
        for (const Move& mv : moves) {
            const double place = mv.place();
            uint64_t bits = 0;
            std::memcpy(&bits, &place, sizeof bits);
            fold(static_cast<uint64_t>(mv.key.frame));
            fold(static_cast<uint64_t>(mv.key.ordinal));
            fold(bits);
        }
        return h | 1u;
    }
    // THE ENTERS, THE EXITS AND THE MOVES LAND: the enters dropped (each flag
    // paints whole at the next pass or repaint), the asks with them, the
    // exits at 0 (each painted at nothing by the next pass or repaint, then
    // dropped), the Moves dropped — a store write that asks none of them
    // (GuiInputHandler::step_flag_widths). The resizes stand: a pass starts
    // them after such a write (the rule above, A RESIZE).
    void land_enters_and_exits() {
        enters.clear();
        asked.clear();
        for (Exit& e : exits) e.spring.land(0.0);
        land_moves();
    }
    // THE LANE'S MOTION LANDS: its spring at rest on its end, the outgoing
    // record dropped, every incoming flag whole at the next pass.
    void land_lane() {
        lane.live  = false;
        lane.sized = false;
        lane.spring.land(1.0);
        lane.outgoing.reset();
    }
    // EVERY FLAG'S OWN RECORD LANDS: the enters, the exits and the Moves as
    // above and the resizes dropped (each flag paints whole at the next pass or
    // repaint); the lane's motion stands — the `h` view's every pass and
    // frame (THE COLUMN'S SWITCH: the view's edges move the lane, and
    // nothing in it asks a flag's own record).
    void land_flag_records() {
        land_enters_and_exits();
        resizes.clear();
    }
    // EVERY RECORD LANDS: each flag's own, as above, and the lane's motion
    // with them.
    void land_all() {
        land_flag_records();
        land_lane();
    }
    // THE ENTERS, THE RESIZES AND THE MOVES ON ONE FRAME OF ONE LISTING
    // LAND: an act's drop, delete, undo or redo there shifts the ordinals
    // their keys are taken in.
    void land_flags_on(uint64_t listing, int64_t frame) {
        std::erase_if(moves, [&](const Move& mv) {
            return mv.key.listing == listing && mv.key.frame == frame;
        });
        std::erase_if(enters, [&](const Enter& e) {
            return e.key.listing == listing && e.key.frame == frame;
        });
        std::erase_if(resizes, [&](const Resize& r) {
            return r.key.listing == listing && r.key.frame == frame;
        });
        std::erase_if(asked, [&](const Ask& a) {
            return a.key.listing == listing && a.key.frame == frame;
        });
    }
    // THE EXITS ON ONE FRAME OF ONE LISTING LAND at 0 (each painted at
    // nothing by the next pass or repaint, then dropped): an undo's or a
    // redo's enter there (the rule above, AN EXIT lands).
    void land_exits_on(uint64_t listing, int64_t frame) {
        for (Exit& e : exits)
            if (e.listing == listing && e.frame == frame) e.spring.land(0.0);
    }
    bool rest() const {
        return enters.empty() && exits.empty() && resizes.empty() &&
               !lane.live && moves.empty();
    }
};
// THE LANE'S HOVER AS A PASS READS IT (AppState::FaceFades' THE MARKER'S
// FACE): the listing the pass's cues are keyed in, each cue's HOVER
// WEIGHT — the Hover look's weight in its face's stored mix, 0 at rest, 1
// hovered, between them while it fades — answered by the one reader of the
// faces' records (GuiPaintHandler::cue_hover_of), never a clock, THE
// HELD FLAG, its key and its hold (`held_key`, `held`; hold_of answers a
// cue's), and THE FLAGS UNDER THE PLAYHEAD, the listing's indexes it rests
// on, selected or not (`playhead`, playhead_flags, app_state.h; is_playhead
// answers an index; a selected one gives the stem record, MarkerStem), read
// by the rebuild alone, and THE CORNERS' MORPHS
// (`corners`, FlagCornerMorphs above: AppState::flag_corners), which a pass
// reads and starts, and THE ENTERS, EXITS AND RESIZES (`widths`,
// FlagWidthMotions above: AppState::flag_widths), which a pass reads, starts
// and lays out, and THE VALUES UNDER THE HAND (`values_under_hand`: a value
// drag or a tempo drag stands, AppState::value_drag, AppState::tempo_drag,
// so every label change lands at once, FlagWidthMotions' A RESIZE). An empty `weight_of` paints every cue at
// rest, no `corners` every flag at its state's radius and seats the lane
// (no resize starts), and no `widths` every flag whole.
struct CueLaneHover {
    uint64_t                              listing = 0;
    std::function<double(const CueKey&)> weight_of;
    CueKey                                held_key{};
    FlagHold                              held = FlagHold::None;
    std::vector<int>                      playhead;
    FlagCornerMorphs*                     corners = nullptr;
    FlagWidthMotions*                     widths  = nullptr;
    bool                                  values_under_hand = false;
    FlagHold hold_of(const CueKey& k) const {
        return held != FlagHold::None && k == held_key ? held
                                                       : FlagHold::None;
    }
    bool is_playhead(int index) const {
        for (const int i : playhead)
            if (i == index) return true;
        return false;
    }
};
struct FlagHitRect {
    int    marker_index = -1;
    // THE CUE'S IDENTITY ACROSS REBUILDS (CueKey above): the hover's walk
    // takes a hovered marker's face from it, never from `marker_index`,
    // which an edit elsewhere in the store renumbers.
    CueKey key{};
    double x            = 0.0;
    double y            = 0.0;
    double w            = 0.0;
    double h            = 0.0;
    double iter_lower_boundary_x = 0.0;
    double iter_upper_boundary_x = 0.0;
    double box_x0       = 0.0;
    double box_x1       = 0.0;
    RoundBoxRadii radii{};
};

// THE TRIM'S TWO FLAGS BY NAME (architect 2026-12-03: "the flags are just a
// 'begin' and 'end' flag, possibly on the ruler"; the picture at
// lay_trim_flags below, the behavior at AppState::trim_flag_selected): none,
// the trim's Begin, its End. Their faces — the hover's fade and a contact's
// hold (AppState::FaceFades) — are keyed as a marker's are, by a CueKey in
// THEIR OWN LISTING, kTrimFlagListing, which names no marker lane's content
// (marker_lane_listing answers a column's letter, 'W' or 'P', or a value with
// its top bit set): its `frame` the flag's slot, 0 Begin and 1 End, so no
// marker's key and no trim flag's are ever one.
enum class GuiTrimFlag : uint8_t { None, Begin, End };
inline constexpr uint64_t kTrimFlagListing = 1;
inline int trim_flag_slot(GuiTrimFlag f) {
    return f == GuiTrimFlag::End ? 1 : 0;
}
inline CueKey trim_flag_key(GuiTrimFlag f) {
    return CueKey{kTrimFlagListing, trim_flag_slot(f), 0};
}

// All rendering helpers take a Cairo context and pixel-space rectangles; they
// have no event-loop dependencies.

// The two ground fills, one per surface class: render_background erases
// THE LANES' ROWS in the body tone `body_face` on the backbuffer,
// render_canvas lays the WAVEFORM AREA's `waveform_canvas` (palette()) as
// the canvas list's first record. on_redraw calls the first over the
// exposed rect less the canvas's paint area and less the lane's rect where
// the lane's own ground overwrites it (on_redraw's THE ERASE SKIPS WHAT THE
// LANE'S GROUND OVERWRITES), and the list's build lays the
// second whole, so the canvas is under exactly the pixels the plate, the
// playheads and the lines paint on — cold frames (no plate yet)
// included.
//
// render_canvas lays nothing but the fill: NO GRID LINES (architect
// 2026-11-29) and NO HORIZONTAL LINE (architect 2026-12-03; THE WAVEFORM
// block's canvas paragraph owns the order), the plate wearing its two inks
// alone (waveform_plate_inks). No ground stands round the area: the canvas
// runs the surface's whole width (THE WELL'S COLUMNS, waveform_area). IT
// PAINTS THROUGH THE CANVAS SINK (2026-10-13, canvas_sink.h): the frame's
// draw list, the backbuffer's interior cleared and the GPU drawing it.
void render_background(cairo_t* cr, int x, int y, int w, int h);
void render_canvas(GuiCanvasSink& sink, const GuiRect& area);

// One cell rect in `c` — a strip's ground (set_palette_source; every
// surface is flat, materials.h).
void paint_cell_rect(cairo_t* cr, const GuiRect& r, GuiColor c);
// THE STRIKE'S BAR OVER ONE STRUCK RUN — THE ONE GEOMETRY (architect
// 2026-10-26 ~15:10: "just the strike through on the text"): stock
// Android's strike-through band at the run's own em (gui_font_strike_band,
// gui_font.h, its rule and source) — [baseline + dy, + h) — across the
// run's whole advance, [x, x + width_px): AN EXACT RECT (architect
// 2026-11-15, the no-grid arc), the run's own pen and baseline taken as
// they are and the band unrounded, so the bar stands on the text it
// strikes wherever that text stands. `font` is the run's face, `x` its pen,
// `baseline` its baseline. The caller paints it at exact coverage in the
// run's own ink. ONE READER: the flags' text painter (show_flag_label,
// render.cpp — the live lane and the `h` view's lane — through the
// coverage stamp, across the shown text).
GuiRectF struck_run_bar(const GuiFont& font, double x, double width_px,
                        double baseline);

// THE DIRECT ROAD (2026-10-13): the context's own target as pixel words, and
// the clip it holds in device pixels, for a painter that writes the words
// cairo would leave instead of asking cairo for them — the coverage stamp
// (CoverageStampPass, one target per pass, cool_edit_paint.h), stating at its
// site what its words are. Taken only where such a write can be cairo's
// result: the target an ARGB32 image surface with no group open on it, no
// device offset and unit device scale; the operator OVER; the matrix a pure
// integral translation (the platform hands on_redraw an untranslated
// context, platform_android.cpp's paint loop; the flag cache's by its
// band's origin row, upward — FlagCache's head, paint_handler.h); the clip
// a list of integral rectangles (cairo_copy_clip_rectangle_list, in user space, so the
// translation carries them to device pixels; each is intersected with the
// surface). Anything else answers false and the caller takes cairo's road.
// The surface is flushed here; the caller marks it dirty after its last
// write, and around any cairo drawing it lets fall between its writes marks
// before and flushes after (CoverageStampPass lets none fall: a pass whose
// target is refused paints every shape through cairo).
struct DirectPixelTarget {
    unsigned char* data = nullptr;
    int stride = 0;
    int dx = 0, dy = 0;               // user -> device: + (dx, dy)
    std::vector<GuiRect> clip;        // device pixels, inside the surface
    cairo_surface_t* surface = nullptr;
};
bool direct_pixel_target(cairo_t* cr, DirectPixelTarget& out);


// THE WAVEFORM AREA IS THE CANVAS: the plate and the zoom anchor's stem
// each span its columns (THE WAVEFORM block's canvas
// paragraph), and every vertical line on it spans its whole height.
//
// NO HORIZONTAL LINE ON THE WAVEFORM (architect 2026-12-03: "the only lines
// that would remain lines proper would be the stems"): no channel's center
// line ("a nice to have ... we could probably get rid of it too") and no
// line between the two channels, NOR ANY TONAL DIFFERENCE BETWEEN THE
// CHANNELS IN ITS PLACE ("it really does come down to muscle memory. So I
// think we can drop the separation"). Material's rule, read in the spec's
// pages: "By default, Material 3's surfaces use tonal difference to
// indicate separation"; "Limit dividers ... only when a stronger visual
// separation is necessary". The two channels' bands meet with no row
// between them, the canvas's one ground under both, and EVERY ROW OF THE
// AREA IS THE WAVEFORM'S TO EVERY GESTURE: it pans, taps and sweeps
// (point_on_nav_surface, input_pointer.cpp). The canvas's rows are the
// surface's less the lane's (96 device rows on the tablet at 200 %;
// main.cpp's lane table), the surface's own height the chrome's to decide.
//
// ONE CHANNEL'S BAND, area-local rows, THE ONE LAYOUT: the plate's
// (render_waveform_to_plate_columns, waveform_cache.cpp), the input's two
// halves' (waveform_lower_half below) and the spring's at-rest test
// (magnify_min_visible_change, input_handler.cpp). THE AREA'S HEIGHT
// HALVED AND FLOORED, THE TWO BANDS EXACTLY EQUAL (2026-10-09: the two
// bands stay equal, so the plate's layout is one height): h = area_h / 2,
// channel 0 [0, h) from the canvas's first row, channel 1 [h, 2h) directly
// under it. AN ODD REMAINDER IS THE CANVAS'S LAST ROW, under channel 1's
// band and in neither, where the canvas's ground paints and no ink reaches;
// to input it is the lower half's (below). ITS ZERO IS y + h / 2.0, EXACT
// (architect 2026-11-14) — render_waveform_columns' centre y + h · 0.5, a
// real row: the middle of a row where h is odd, a row boundary where it is
// even; its HALF HEIGHT H = h / 2.0 runs from the zero to the band's edge.
// h is 0 only on a canvas under two rows.
struct WaveformChannelBand {
    int y = 0;
    int h = 0;
    double zero() const { return y + h / 2.0; }
};
inline WaveformChannelBand waveform_channel_band(int area_h, int channel) {
    const int ch_h = area_h > 0 ? area_h / 2 : 0;
    return WaveformChannelBand{channel == 0 ? 0 : ch_h, ch_h};
}

// THE WAVEFORM'S HALF SPLIT, and the ONE expression of it (architect
// 2026-08-13, THE TWO HALVES ARE ONE SURFACE): the half selects no SURFACE,
// it selects which act a MOTIONLESS release runs on the one navigation
// surface of the main page — upper = the playhead placement, lower = the
// audition scrub, which places no playhead. Everything else about the two
// halves is identical. TWO READERS: the live press (on_button_press,
// input_pointer.cpp), which reads it once and stashes it on the pending
// (ScrollDragState::scrub_release); and the hover's bar in the lane
// (GuiPaintHandler::hover_handle_x, architect 2026-11-24), which stands
// nowhere over the lower half, the tap there placing no playhead. The `h`
// view has no halves (its press, handle_history_mode_press, takes the
// placement on the whole waveform), so neither reader asks this there.
//
// THE HALVES ARE THE TWO CHANNELS' BANDS (waveform_channel_band above): the
// upper half channel 0's rows, the lower half channel 1's from its first
// row to the area's last, the odd spare row at the canvas's foot among them;
// the boundary is the bands' meeting row, channel 1's first. Window row
// `y`; a row above it (channel 0's band, the lanes over the canvas) answers
// false.
inline bool waveform_lower_half(const GuiRect& area, int y) {
    return y >= area.y + waveform_channel_band(area.h, 1).y;
}

// THE COLUMN MAPPING BASIS — a lattice: its start, its ORIGIN, its step and
// its column count, the arithmetic render_waveform_columns cuts its columns
// by.
//
// Columns are mapped on A LATTICE, not by interpolating between integer
// endpoints: the renderer recovers the start's lattice index and maps global
// column c to the display-domain edge
//     edge(c) = origin + nearbyint((k0 + c) * spp),
//     k0 = nearbyint((vp_start − origin) / spp)
// — the expression the viewport's own snap uses to produce a rest
// (nearest_viewport_grid_point, warp_frame_map_view.h), so a start that lies
// on the lattice round-trips exactly.
//
// THE PLATE'S COLUMNS ARE ITS BARS (architect 2026-11-14): the one
// caller hands THE BAR BASIS (waveform_bar_basis below) — THE FRAME-0
// LATTICE, origin 0, of step b, the bars' width (waveform_bar_frames), its
// start the first stored bar's left edge and its count the stored bars' — so
// a column's frames are a function of the bar's GLOBAL index and b alone,
// never of the viewport that asked for it. THE DISPLAYED VIEWPORT'S OWN
// LATTICE — the camera's start, its origin and the painter's q
// (AppState::viewport_lattice_origin owns its two rules: every landing and
// every zoom frame rests at the start it asks for, the origin derived from
// that start, and a pan keeps the origin it stands on) — is the one
// the flags, the playhead and every hit test stand on, and the
// one a pan steps by: whole columns of it, one device px each, as Ableton
// pans by whole columns. The plate registers with it through its draw
// transform (WaveformBarGeometry below), which that step moves by the same
// whole px, never through this basis.
//
// WHY IT MUST BE A LATTICE OF GLOBAL INDICES (the shimmer fix). Interpolating
// edges as vp_start + span*c/W from integer endpoints gives each column a
// rounding residual that CHANGES when the viewport moves: nearbyint ties
// flip, the frames a column reads flip with them and its extrema jump — two
// pictures one pan pixel apart differ in most of their columns. On the
// lattice column k0 + c is the same double whatever window drew it,
// therefore the same nearbyint, the same frames and the same extrema, in
// both views — in target view the lattice lives in the display domain and
// the map consumes the same doubles. So a pan, and a zoom inside one level,
// re-read every bar they keep at the very tips it had.
struct WaveformBasis {
    long long vp_start   = 0;   // the lattice's start, display domain: column 0's left edge
    long long origin     = 0;   // the lattice's origin (whole frames): 0 for the plate's bars
    double    spp        = 0.0; // the lattice's step in frames: the plate's bar width b
    int       full_width = 0;   // the call's column count: the plate's stored bars
};

// THE PLATE'S BARS (architect 2026-11-14: Ableton's model as far as
// possible — the waveform's bars ANCHORED TO THE AUDIO and STRETCHED between
// levels, nothing re-cut inside a level, both lamps; no snap of any kind, the
// placement continuous from the displayed viewport at every zoom). THE ONE
// OWNER of the bars' geometry: the rung, the stored range, the draw
// transform and THE FADE BAND before each level switch
// (waveform_fade_band below); the producer (render_waveform_columns) cuts and
// reads what this names, and the GPU draws it stretched
// (kListFragmentShader, gl_canvas.cpp).
//
// THE LADDER: bar widths in display-domain frames b_m = column × 2^m, column
// the audio's working column (GuiAudio::working_column) and m any integer
// >= −1 — b_−1 half the column, the deepest level's step.
//
// THE RUNG for a painter step q (frames per device px,
// painter_samples_per_pixel's exact value): THE SMALLEST b OF THE LADDER
// WITH b >= q. THE SWITCH WIDTH IS A FIXED 2 DEVICE PX (kWaveformSwitchPx;
// architect 2026-11-14): the unique m with 1 <= b_m / q < 2, so a
// bar is drawn p = b / q device px wide, p in [1, 2). The boundary b / q ==
// 1 belongs to that (finer) rung, and b / q == 2 never occurs — the compare
// exact in doubles (b a multiple of a half frame, q of a sixteenth). At the
// working zoom (q = column) b = column and p = 1: one bar a device px. Never
// finer than m = −1: the zoom's own floor (q >= half the column,
// effective_min_zoom_level) keeps the rule's m there, and a q under it takes
// b_−1 with p past 2, no error arm (waveform_bar_frames is total; 0 for a
// degenerate q or column).
// WHY 2: the working zoom must draw one bar a device px — its column is the
// data's resolution there, the 2.4 s rule — so 1 has to lie in the bars'
// range of widths, and with the switch at 2 no bar of a rung is ever
// narrower than a px and every whole level stands exactly at a switch (a
// hair out from the working zoom the bars are the next rung's, 2 px wide).
// Live's own range, about 1.25 .. 2.5 px, would draw the working zoom with
// 2-px bars. THE SWITCH IS AT ITS FIXED THRESHOLD, no dead band (his
// "unnecessary and probably more distracting than helpful"); what softens
// it is the fade band, a function of the zoom alone.
// DETERMINISM HAS ONE SEAT, AND IT IS THE VIEWPORT (architect 2026-11-15,
// the no-grid arc, on the landings: "I'm not concerned with softness of the
// waveform or any other element ... And I'm no longer concerned with the
// determinism or precision"; his criterion, "So long as C on a given stem
// always gives me a specific view"): THE SAME WHOLE VIEWPORT — START, ORIGIN
// AND STEP — IS THE SAME PICTURE, EVERYWHERE, and the same act on the same
// state rests at the same viewport (a landing's start is its arithmetic's,
// its origin that start's own: AppState::viewport_lattice_origin). So `c` on
// a stem is one picture, every time. WHAT A WHOLE LEVEL (q = b, the pitch
// exactly 1) LOOKS LIKE THERE: where the origin is 0 — a rest at a wall, or
// a start a whole number of steps from frame 0 — the offset is whole and the
// bars are one device px on the pixel grid, the one-bar-a-pixel plate byte
// for byte, with no special case in this code; at any other landing on a
// whole level the bars are one device px wide at an offset of
// −frac(origin / q) px, each straddling two pixels, soft, the same every
// time for that viewport — accepted by him, his words above. A zoom reached
// by a
// gesture rests the same way on its own origin, and, where it rests inside
// the fade band, the two levels' pictures mixed, the same every time for
// that viewport. THE
// DRAW'S ARITHMETIC IS THE QUOTIENT (architect 2026-11-15: the
// per-pixel divide back with the blend's shader work, "I agree to both
// your points there"): the shader places each screen subcolumn among the
// bars by one divide by the row's pitch — on a whole level the pitch is
// exactly 1 and the place the difference itself, and at a whole offset the
// picture is byte for byte the one-bar-a-pixel plate (kListFragmentShader's
// WHAT IS PROMISED, gl_canvas.cpp).
//
// BAR k (a GLOBAL index, k >= 0) is the display-domain span [k · b,
// (k + 1) · b) ON THE FRAME-0 LATTICE: its integer edges are the producer's
// own edge(k) = nearbyint(k · b) under the bar basis (waveform_bar_basis:
// the start the lattice point nearbyint(k_first · b) — b is a half-integer
// only at m = −1 of an odd column — the origin 0, the step b, the count n;
// the producer's index recovery nearbyint(start / b) answers k_first exactly
// for every b of a frame or more). EVERY BAR IS QUERIED OVER ITS WHOLE SPAN,
// never clipped by the viewport, so its tips (lit, the hull of its working
// columns' magnified samples, each column at its own scales: THE EXACT FORM
// at render_waveform_columns) are a function of (k, b, the map, the lamp)
// alone: inside a level nothing statistical changes from frame to frame. Target view the
// same, in the display (target) domain, each bar mapped to its source span
// as a column is.
//
// THE DRAW TRANSFORM (doubles; NO ROUNDING OF THE PLACEMENT at any zoom, no
// re-seat at whole levels). The displayed viewport {vp_start, origin, q}
// gives continuous column coordinates col(f) = (f − origin) / q − K0, K0 =
// nearbyint((vp_start − origin) / q) — the viewport's own lattice index
// (viewport_lattice_index, warp_frame_map_view.h, the flags'
// recovery), so pixel column c's left edge is col = c and the plate
// registers with every mark on that lattice. Texel j of a band's row is
// global bar k_first + j, its centre X_j = x0 + j · p device px FROM THE
// PLATE'S LEFT EDGE, x0 = col((k_first + 0.5) · b) and p = b / q: x0's
// numerator (k_first + 0.5) · b − origin − K0 · q is exact in doubles (every
// term a multiple of a sixteenth of a frame far inside the mantissa), one
// divide rounds it, and it is small — the halo's few bars — so the float the
// shader takes loses nothing that shows. ON A WHOLE LEVEL AT ORIGIN 0
// (q = b: a wall, or a start a whole number of steps from frame 0)
// X_j = (k_first + j − K0) + 0.5 and p = 1: bar K0 + c
// sits exactly on pixel c; at another origin it sits −origin / q px off it.
//
// THE STORED RANGE [k_first, k_first + n) IS THE VIEWPORT'S BARS AND A HALO
// BOTH SIDES: every bar the draw can read at ANY grow drawn —
// kWaveformBarHaloSubcells, the grow's top (render.cpp's static_assert
// against kWaveformGrowMaxQuarters), never the live grow, so the payload
// does not depend on it. A pixel's coverage reads the screen subcolumns
// within the grow of its own four, so across the plate's device width W the
// subcolumn centres run from −(halo − 0.5) / 4 to W + (halo − 0.5) / 4 device
// px (1.875 px each side at the top grow), and each reads THE TWO BARS WHOSE
// CENTRES BRACKET IT (the contour between two bar centres; a bar's own
// one-px core reaches no further, p > 1/2): k_first is the lower bracket of
// the leftmost centre, the last bar the upper bracket of the rightmost. At a
// whole level that is three bars beyond each edge, n = W + 6; n <= (W +
// 3.75) / p + 3 always, and p >= 1 for the main rung (the fade band's fine
// row is this same rule at the finer rung, inside this range in halves at
// half the pitch, over 1/2 px — up to 2 · (W + 6) bars just past a
// landing: waveform_fade_band below).
// THE TWO ENDS. LEFT OF FRAME 0 NO BAR EXISTS: k_first clamps at 0, and the
// draw finds no texel there (the plate's left edge at the song's start is
// the bar's own flat shape, as it was). PAST THE DOMAIN'S END THE BARS ARE
// STORED AND SILENT, the producer's standing end policy: a bar straddling
// the end reads the frames inside it, a bar wholly past it reads nothing
// (GuiAudio::get_peak_range clamps to the source) and is the never-fade
// floor's one subrow at the zero row — the hairline a viewport wider than
// the song has always shown past its last frame — so the range needs no
// domain total and the helper takes none.
// Pure and total: a degenerate q, b or width answers the empty geometry
// (n = 0), which the producer refuses and the plate leaves transparent.
inline constexpr int kWaveformBarHaloSubcells = 8;
inline constexpr int kWaveformSwitchPx = 2;
inline double waveform_bar_frames(double q, int64_t column) {
    if (!(q > 0.0) || column <= 0) return 0.0;
    double b = static_cast<double>(column) * 0.5;
    const double want = static_cast<double>(kWaveformSwitchPx) * q;
    while (2.0 * b < want) b *= 2.0;
    return b;
}
struct WaveformBarGeometry {
    double    b       = 0.0;   // the bars' width, display-domain frames
    long long k_first = 0;     // the first stored bar's global index
    int       n       = 0;     // the stored bars' count (a band's row)
    double    x0      = 0.0;   // the first stored bar's centre, device px from the plate's left edge
    double    p       = 0.0;   // device px per bar, b / q
};
inline WaveformBarGeometry waveform_bar_geometry(long long vp_start,
                                                 long long origin, double q,
                                                 int area_w, double b) {
    WaveformBarGeometry g;
    if (!(q > 0.0) || !(b > 0.0) || area_w <= 0) return g;
    const double o  = static_cast<double>(origin);
    const double k0 = std::nearbyint(
        (static_cast<double>(vp_start) - o) / q);
    // The bar-centre coordinate of the point x device px from the plate's
    // left edge: a whole k at bar k's centre, so its floor is the lower of
    // the two bars whose centres bracket x.
    const auto centre_index = [&](double x) {
        return (o + (k0 + x) * q) / b - 0.5;
    };
    const double reach =
        (static_cast<double>(kWaveformBarHaloSubcells) - 0.5) /
        static_cast<double>(kWaveformSubcells);
    double first = std::floor(centre_index(-reach));
    const double last =
        std::floor(centre_index(static_cast<double>(area_w) + reach)) + 1.0;
    if (first < 0.0) first = 0.0;
    if (last < first) return g;
    g.b       = b;
    g.k_first = static_cast<long long>(first);
    g.n       = static_cast<int>(last - first) + 1;
    g.x0      = ((first + 0.5) * b - o - k0 * q) / q;
    g.p       = b / q;
    return g;
}
// THE BAR BASIS the producer is handed (the rule above): the frame-0
// lattice of step b from the first stored bar's left edge, n columns.
inline WaveformBasis waveform_bar_basis(const WaveformBarGeometry& g) {
    return WaveformBasis{
        static_cast<long long>(
            std::nearbyint(static_cast<double>(g.k_first) * g.b)),
        0, g.b, g.n};
}

// THE PLATE'S BARS, THE FADE BAND — a section of the one owner above
// (architect 2026-11-14: THE FADE AT THE LEVEL SWITCH,
// ONE PASS — on his glass a bare switch read as a pop at 90 Hz, "the
// waveform sort of seems like it coalesces into that little mountain that in
// Ableton I see fade and grow in and out gradually"; THE FADE OVER
// THE WHOLE DOUBLING — on his glass a band starting at 1.5 px, "if
// I'm zooming in and out slowly, I guess I feel the steps, the fades.
// Wouldn't it be better to have a continuous fade motion", an eased curve
// over that shorter band declined: "generally cheap partials don't work
// very well, and instead they get in the way of the true solution"; its
// cost inside the one beat on the 90 Hz panel, the device's refreshes,
// three (the safe beat), 33.3 ms (g_frame_beat, platform_android.cpp, its
// measurements there); architect
// 2026-11-15: THE TWO-PICTURE BLEND, "Agree to all.").
// Inside a band of zoom before each split — from the start width F up
// to the switch, at F = 1 the whole way from one whole level to the next —
// the plate holds BOTH RUNGS, EACH ITS OWN UNIFORM ROW, and the pixel is
// THE MIX OF THEIR TWO PICTURES by a weight that is a function of THE ZOOM
// ALONE — no time, no animation, nothing at the lift: hold still and the
// picture holds still, half-tone between the two levels. THE ONE OWNER of
// the band, the weight and the band's stored rows.
//
// THE MAIN RUNG B for the step q is the rung above (waveform_bar_frames), its
// pitch P = B / q in [1, 2). THE FINE RUNG b = B / 2 EXISTS iff B >= column
// (B == column / 2 is the ladder's floor, where no finer level stands).
// THE START F (device px; kWaveformFadeHundredths above, whole hundredths
// Fh, 100: F = 1) is THE BAR WIDTH AT WHICH THE FINER LEVEL STARTS TO
// APPEAR; 1 is ITS FLOOR, THE WHOLE DOUBLING (a rung's own bars are a px
// or more wide, so no band can start under it).
// THE PLATE IS IN THE BAND iff the fine rung exists AND P > F
// — exactly 100 · B > Fh · q, STRICT (architect 2026-11-14), the
// compare exact in doubles as the rung's is (B a multiple of a half frame,
// q of a sixteenth, Fh whole). AT P == F THE PLATE IS OUT OF THE BAND, at
// every F: rung B's uniform row there is the picture the blend would draw
// at weight 0 (A + (C − A) · 0 is A exactly), so the test moves which arm
// and which rows draw it and no pixel. WHY STRICT: at F = 1, P == 1 is A
// WHOLE LEVEL (q == B), and it stays the uniform one-bar-a-pixel row —
// one producer query and the cheaper arm, at rest, under playback and
// under a pan, at whatever offset the viewport's origin gives it.
// So at F = 1 a whole level is the one zoom of each doubling off the band.
// OUT OF THE BAND the plate is rung B's uniform bars in every
// respect — the row, the transform and the bytes.
// THE WEIGHT, the finer picture's share: w = log2(P / F) / log2(2 / F),
// LINEAR IN THE ZOOM'S LOGARITHM (an even pinch, an even fade; no key),
// clamped at 0 from below (a rounding of the quotient), in [0, 1): 0 at
// the band's start, toward 1 as P reaches the switch at 2. The band spans
// log2(2 / F) of each doubling in the zoom's logarithm, its last part. AT
// F = 1 w = log2 P and a level's detail opens over THE WHOLE APPROACH TO
// IT: from the landing on the coarser level (q = B, its picture alone) the
// finer level fades in as the zoom goes in — half way at P = √2 — and
// stands alone at the switch (q = B / 2), past which the finer level is
// the main rung and the next finer one begins to fade in.
// THE FLOAT THE DRAW TAKES is wf = min(float(w), the largest float under 1),
// so IN THE BAND wf < 1 ALWAYS and OUT OF IT the draw is handed exactly 1 —
// wf == 1 is the whole test for a uniform row (GuiPlateColumns::bar_weight).
//
// THE BAND'S STORED ROWS (render_waveform_to_plate_columns builds them):
// TWO UNIFORM ROWS, EACH ITS OWN RUNG'S, UNMIXED. THE MAIN ROW is rung B's
// exactly as it is asked out of the band — the geometry above at b = B,
// {K_first, N, x0, P}, on its bar basis. THE FINE ROW IS RUNG b's OWN
// UNIFORM ROW: waveform_bar_geometry at b — the same call the main row
// makes — {k_f, n_f, x0_f, p}, its own x0 and p = P / 2 to the bit (b =
// B / 2, a division by two), on its own bar basis: exactly the row rung b
// is asked as the main rung, so past the switch the kept bars
// (WaveformKeptBars below) reuse it as it stands. IT LIES INSIDE THE MAIN
// RANGE IN HALVES, [2 · K_first, 2 · K_first + 2N) — the frame-0 lattices
// nest, [K · B, (K + 1) · B) = [2K · b, (2K + 2) · b): with y = (o + (k0 +
// x) · q) / B a point's place in rung B's bars, its lower bracket there is
// floor(y − 1/2) and on rung b floor(2y − 1/2), so the fine range's first
// bar is at least 2 · K_first and its last at most twice the main's last
// plus one — n_f <= 2N. The geometry's range rule (every subcolumn of the
// support reads the two bars whose centres bracket it) holds at every
// pitch over 1/2 px, so the fine row serves the draw as the main row does.
// TWO QUERIES OF THE ONE PRODUCER a band, one a row; a band of the plate is
// stored only where both came back whole. SO THE PRODUCER IS ASKED N + n_f
// BARS A FRAME IN THE BAND against N out of it — just past a landing N
// reaches W + 6 (W the plate's device width) and n_f about twice that —
// and at F = 1 every zoom between two whole levels is in the band
// (architect 2026-11-14; the frame's cost measured on the tablet).
// ON THE SYNCHRONOUS ROUTE THOSE TWO ROWS ARE KEPT (architect 2026-11-15;
// WaveformKeptBars below), each a row of the store, so a frame asks
// the producer for the bars that enter either row; the worker's route asks
// for both rows whole.
// THE PICTURE IS THE DRAW'S (kListFragmentShader's blend arm, gl_canvas.cpp's
// head): A the uniform picture of the main row and C that of the fine row —
// each per pixel a premultiplied color and alpha by the uniform rule at its
// own row's pitch, places and tips — and the pixel A + (C − A) · wf, then
// the GL blend, source-over. NO TIP IS MIXED AND NO BAR IS MOVED: the finer
// level stands at its true heights and places, the coarser over it at
// 1 − wf, the troughs at their own depth under the coarser level's veil.
// Premultiplied, so over the ground the result is the mix of the two
// finished pictures. THE TWO ENDS MEET, NO SECOND POP: toward the band's
// start wf → 0 and the pixel is A, the landing's own function of rung B's
// row; toward the switch wf → 1 and it is C, the uniform picture of rung b
// at a pitch toward 1 from below — and past the switch rung b is the main
// rung, its picture the same function of the same row at a pitch from 1
// above — so the picture is continuous in the zoom, both ends included.
// WHAT DOES NOT MOVE: the viewport, the lattice the marks stand on, the
// producer and every bar's own numbers — and A WHOLE LEVEL IS
// P = 1, OUT OF THE BAND, the one uniform row.
// Pure and total: a degenerate q or column answers out of the band or
// the weight 0, no error arm.
inline constexpr float kWaveformFadeWeightTop = 0x1.fffffep-1f;
struct WaveformFadeBand {
    bool   in_band = false;  // the plate holds both rungs' rows, their pictures mixed
    double w       = 1.0;    // the weight, [0, 1) in the band
    float  wf      = 1.0f;   // the float the draw takes: under 1 in the band, 1 out of it
};
inline WaveformFadeBand waveform_fade_band(double q, int64_t column) {
    WaveformFadeBand f;
    const double main_b = waveform_bar_frames(q, column);
    const double fh     = static_cast<double>(kWaveformFadeHundredths);
    const double sw     = static_cast<double>(kWaveformSwitchPx);
    if (!(main_b > 0.0)) return f;
    if (main_b < static_cast<double>(column)) return f;
    if (100.0 * main_b <= fh * q) return f;
    const double start = fh / 100.0;
    double w = std::log2((main_b / q) / start) / std::log2(sw / start);
    if (!(w > 0.0)) w = 0.0;
    f.in_band = true;
    f.w       = w;
    f.wf      = std::min(static_cast<float>(w), kWaveformFadeWeightTop);
    return f;
}

// THE PLATE'S BARS UNDER THE MAP'S BLEND — a section of the one owner above
// (architect 2026-12-07, on his glass of the re-warp's motion: "I feel like I
// see some pixelation. Is it using the same engine as the zoom for example
// would? Because if not, it should. That engine has been specifically tuned
// for this type of movement."). THE BLEND MOVES THE PICTURE AS THE ZOOM
// DOES: NO BAR'S CONTENT CHANGES FROM FRAME TO FRAME; the bars are cut once
// and each moving frame only places them, stretched, at exact coverage, by
// the plate's own kit (the record's rect, its rows, {x0, p, n, w}; the list
// shaders' two arms). The producer's body is render_blended_plate
// (waveform_cache.cpp), the slot's members GuiPlateColumns::pieces and its
// neighbors, the records GuiCanvasSink::plate's.
//
// THE BARS ARE CUT THROUGH THE LIVE MAP, L, on its own target lattice — the
// picture the blend lands on, the rest picture's bars, kept under that map's
// key (WaveformKeptBars), so the landing changes no bar. Each bar is a fixed
// source span; under the shown map S its centre stands at T(t), t its live
// target centre, T = S ∘ L⁻¹. THE ONE RE-CUT OF THE MOTION IS AT ITS FIRST
// FRAME: where the act moved the map, the bars the picture as painted was
// drawn with were cut on the old map's lattice, and the live map's lie off
// them — shifted, and where a piece's ratio is not 1 at its own step's rung
// besides — so the same picture is drawn there with the landing's cut from
// the start and the landing changes none.
// THE PIECES. T is piecewise linear: its knots are (L(x_k), S(x_k)) at the
// shown map's breakpoints x_k (blend_warp_frame_maps': the union of both
// maps', L's own among them, so L is linear between two of them as S is),
// and past the last both maps run on at slope 1, so T does (the last piece's
// ratio 1); left of the first knot (frame 0 of both) no bar stands. A
// PIECE'S RATIO r, the shown slope over the live slope on its span, is 0 or
// more (the blend's hold): 1 wherever the act left the map alone, 1
// everywhere at the landing, and at the start anything the two maps' slopes
// give — every authored tempo product lies in [1/8, 8], so r in [1/64, 64]
// (a hair past it at the spring's crest).
// A PIECE'S LOCAL STEP is q / r, the live-target frames a device px of it
// shows, and ITS LINE carries a live-target frame t to x_at + (t − t_at) ·
// r / q device px from the plate's left edge (its knot's two places).
// THE ZOOM'S ENGINE AT EACH PIECE'S OWN STEP: the piece's rung is
// waveform_bar_frames(q / r), its fade band waveform_fade_band(q / r) — in
// it the finer rung's row beside the main one and the zoom's own weight —
// so each piece is drawn exactly as the zoom draws its picture at that step:
// the main row's pitch in [1, 2) (past 2 under the ladder's floor, as at
// rest), the fine row's in (1/2, 1), every record inside the uniform arm's
// and the blend arm's proven bounds (gl_canvas.cpp's head). Where r is 1 the
// rung, the band and the weight are the rest picture's to the bit; where a
// piece's step passes a whole level the zoom's own switch and fade carry
// it, continuous by THE FADE BAND's proof.
// WHY NOT THE LANDING'S ROWS ALONE, STRETCHED: at a ratio r a landing row of
// pitch P stands at P · r, and P · r leaves the arms' bounds at a single
// cent step (r = 1 / 1.01 on a tempo of 1) — a whole level's landing (P =
// 1, the uniform arm, proved at a px and over) under any compression, a row
// in the fade
// band (its fine row at P · r / 2, the blend arm proved over 1/2 px)
// wherever P · r <= 1; and with the landing's weight held, the picture
// would pop where the zoom's rung took over. With the zoom's weight on the
// landing's rungs the two are one rule wherever P · r lies in (1, 2).
// THE COLUMNS: device column c is drawn by the piece whose span on screen
// holds its centre, c + 1/2 — the piece between knots of screen places X_k
// and X_k+1 holds [ceil(X_k − 1/2), ceil(X_k+1 − 1/2)), the first standing
// piece run on to the plate's left edge and the last to its right edge — so
// the pieces tile the plate's columns once each: no gap and no double
// cover; a piece holding no column draws nothing of its own.
// THE ROWS: a piece asks of each of its rungs the bars THE PLATE'S BARS'
// range rule names under its line over its columns — the lower bracket of
// the leftmost subcolumn centre its grow can read through the upper bracket
// of the rightmost (waveform_bar_geometry's, the halo's reach), clamped at
// bar 0 — and A ROW IS THE UNION OF THE RANGES OF A RUN OF CONSECUTIVE
// PIECES ON ONE RUNG WHOSE RANGES MEET, one contiguous row a run a band (a
// piece after another rung's starts its rung's next run, and so does one
// whose range stands a bar or more off the row's — a piece between them
// held no column, its live span read by none — so no row spans a stretch
// of the window its rung does not draw: a row is at most the bars its run's
// columns show at a pitch over 1/2 px and their reach, the rest row's
// bound); each piece's record reads its rungs' whole rows, their
// transforms its line's at each row's first bar's centre, the pitch the
// rung's width times the line's slope. The rows are asked of the
// kept bars under the live map's key, so a bar is cut when it first shows —
// at the first frame the window's bars at every rung its pieces stand on,
// then those a frame's pieces newly read, a pan's or a zoom's own — and kept
// to the landing; a row is never cut wider than its pieces read (a cut of
// the whole travel at the start is one frame's hitch, and a kept row holds
// exactly the bars it was asked, kept_row).
// THE SEAMS: a bar straddling a knot is cut once, whole, its own source
// span, and STANDS WHERE ITS CENTRE'S PIECE PUTS IT — the smallest truthful
// treatment, a bar's place its centre's. A pixel by a seam reads, within
// its support's reach (under 2 px) and its brackets (under 2 px more), bars
// of the next piece at its own piece's line run on, off their own places by
// the two ratios' relative difference times their distance past the knot:
// under 4 hundredths of a px at a cent step on a tempo of 1, nothing at the
// landing (every ratio 1).
// MAGNIFY LIT: the rows are the picture's own store's, and in the lamp's
// flight both stores' mixed, as at rest (mix_magnified_rows).
// THE CAMERA IS THE FRAME'S OWN INPUT beside the two maps: a knot's place on
// screen is its shown place seen from the frame's camera, so a camera that
// rides the blend (canvas_scroll.h's THE CAMERA RIDES THE BLEND: the camera
// and the shown map on one share) is placed by this same body, its start a
// frame of the shown map's domain and its step the pieces' q.
// THE COST, a moving frame: the knots' places (one map lookup a
// breakpoint), the bars that enter, the rows copied to the list and sent to
// the GPU once a frame (a row a run a band, the records of its run sharing
// it), one record a piece a band; no producer pass past the first frame
// under a camera standing, and under one that rides the blend the bars its
// travel brings in, a pan's or a zoom's own.


// THE OPAQUE PIXEL WORD for a palette color: cairo ARGB32 is a native-endian
// 32-bit quantity, so (A<<24)|(R<<16)|(G<<8)|B written as a uint32_t is correct
// on any byte order, which indexing bytes would not be. Channels are
// PREMULTIPLIED, as ARGB32 requires; at full alpha that is the color itself.
// The channel bytes round with std::nearbyint, the project's rule — vacuous for
// the exact n/255 hex palette, decisive only if a mixed color ever ties. The
// one word owner for every image the painters write as words: the GPU
// canvas's sink (canvas_sink.cpp: its records and the plate's two inks),
// handed the authored color.
inline uint32_t argb32_opaque_word(GuiColor c) {
    return (UINT32_C(255) << 24) |
           (static_cast<uint32_t>(std::nearbyint(c.r * 255.0)) << 16) |
           (static_cast<uint32_t>(std::nearbyint(c.g * 255.0)) <<  8) |
           (static_cast<uint32_t>(std::nearbyint(c.b * 255.0)));
}

// THE PLATE'S RENDER, render_waveform_columns (declared below): one channel's
// waveform over `area`, which holds the `area.w` columns starting at GLOBAL
// column `col0` — i.e. the column sub-range [col0, col0+area.w) of `basis`.
// The one caller (render_waveform_to_plate_columns, waveform_cache.cpp)
// passes col0 = 0 with area.w == basis.full_width at every call — once a
// channel band, and in the fade band twice, the main rung's row and the
// fine rung's (THE PLATE'S BARS' fade band), each a whole row of its own
// rung by this same contract; WITH THE KEPT BARS (architect 2026-11-15;
// WaveformKeptBars below) a call is instead the bars a kept row
// lacks, a contiguous sub-range of the row on its own bar basis, which
// writes for each of its bars what the whole row's call writes for it.
// ITS COLUMNS ARE THE PLATE'S BARS (architect 2026-11-14; THE
// PLATE'S BARS above owns the rule): the basis is the bar basis, `area.x` 0
// and `area.w` the row's count of bars — the viewport's bars and their halo,
// MORE OR FEWER THAN THE PLATE'S DEVICE COLUMNS — `plate_w` that same count,
// and the rows (`area.y`, `area.h`, `plate_h`) the plate's own device rows.
// A COLUMN, everywhere below, is one bar of that ladder: b display-domain
// frames on the frame-0 lattice, drawn p = b / q device px wide; "the outer
// bar" and "the inner bar" are a column's two vertical extents (THE VISUAL
// MAGNIFICATION).
// When `warp_frame_map` is null (source view) the basis viewport is
// source-frame and each column reads `audio.get_peak_range`
// directly. When non-null (target view) it is target-frame: each column's
// [t0, t1) is translated to source-frame via `map_target_to_source` before the
// pyramid read, producing the deformed-waveform display.
//
// THE SILHOUETTE IS ONE FILLED CONTOUR THROUGH THE COLUMN CENTERS, WITH A
// FULL-INK CORE (architect 2026-10-30, on his glass against Ableton), DRAWN
// STRETCHED AT THE COLUMNS' PITCH (architect 2026-11-14: the columns
// are anchored to the audio and their centres stand p device px apart, p in
// [1, 2) — in the fade band before a level switch the finer level's row
// beside it, p in (1/2, 1), drawn by this same rule and its picture mixed
// with the coarser's by the band's weight (the band over the whole
// doubling at F = 1, the two-picture blend 2026-11-15;
// waveform_fade_band) — placed continuously from the displayed
// viewport, the draw transform, THE PLATE'S BARS above). Each
// column reduces to two TIPS in float rows — its raw maximum as the top
// tip, its raw minimum as the bottom — QUANTIZED TO QUARTER ROWS (below):
// the column's own extent [T, B) in subrows is its BAR. THE CORE keeps that
// bar whole in full ink on A LINE ONE DEVICE PX WIDE AT THE COLUMN'S CENTRE,
// whatever the pitch: a lone spike stands
// flat-topped at its own height, never shaved toward its neighbors' mean,
// and is 1 + 2 · grow device px of ink at every zoom. THE CONTOUR joins the
// columns — at every SCREEN subcolumn (four a device px) the top and bottom
// interpolate linearly between the tips of the two columns whose centres
// stand either side of it, from center to center, so a steep rise is a
// diagonal between the two bars rather than a gap, and between two cores
// more than a px apart the shape is the contour alone. THE WHOLE SHAPE (the
// cores' union with the contour) IS GROWN BY THE GROW DRAWN on every side —
// a disc dilation of that many quarters of a device px on the 4x grid
// (architect 2026-10-31; architect 2026-12-10, the grow following the
// screen zoom: THE GROW, after kWaveformSubcells), IN SCREEN SPACE, AFTER
// THE STRETCH:
// A CONSTANT SCREEN THICKNESS AT EVERY ZOOM (the grow is the
// waveform's proxy for the GUI scale, a property of the scale and not of a
// column, so no stroke widens across a level and none jumps at a switch) —
// and each device pixel takes EXACT COVERAGE, its set subcells over sixteen;
// lit, the grown shape is the outer bars' alone and the core is a switch of
// its color inside the inner bars' band (THE CORE, below), the band's edge
// antialiased on the same subcells.
// ON A WHOLE LEVEL AT ORIGIN 0 (q = b: p = 1, every column
// exactly on a device px) the core is the column's own pixel and the contour
// reads the nearer neighbor in eighths: one column a device px, crisp, by
// the same arithmetic — no special case, and no re-seat onto the pixel grid
// anywhere else. Everywhere else — a landing at another origin included,
// architect 2026-11-15 — the columns' edges are soft, which is ruled
// fine (his "Ableton has no problem with soft lines"; a snap of any kind is
// not: "a visceral jarring impact").
// The coverage is blended SOURCE-OVER IN BYTE SPACE with what lies beneath
// (the GL blend, kListFragmentShader).
// NO TIP RULE (his words: "I don't look at the tips, the troughs and their
// crossings of the zero line"): a tip's pixel is its exact coverage like
// any other. The dark lamp's raw bar takes the same rule.
//
// THE ANTIALIASING (2026-10-30) IS exact coverage of
// one grown shape, computed on the GPU from the column bounds — the plate's
// own road; the lines of the canvas (the playhead,
// the scanner, the hover line, the anchor, the trim's two stems: 4 U,
// waveform_line_px; the inventory at kWaveformLineU) take
// their exact coverage at their exact places by a rule of their own
// (architect 2026-11-14; the line rule at waveform_line_px) —
// the full-ink core keeps every column its own height.
//
// THE TIPS IN QUARTER ROWS, AND THE QUARTER-ROW NEVER-FADE FLOOR AT THE 4x
// GRID: each tip, clamped into the band's rows, becomes T = nearbyint(4 ·
// top) and B = nearbyint(4 · bottom), the bar the subrows [T, B − 1] (the
// center rule: subrow k's center k + 0.5 lies in [T, B] iff T <= k <= B − 1).
// A bar whose interval is under a quarter row (B == T — digital silence at
// the zero row is the archetype) TAKES ONE SUBROW (kWaveformFloorSubcells,
// a quarter device px: its reason at that constant), B = T + 1, T pulled
// down one where it sat on the band's last edge so the subrow lies inside
// the band; the disc dilation then makes a line of it — 1 + 2 · GROW
// subrows: at the default grow, 1 px, nine subrows, nonzero coverage over
// three device rows and two and a quarter device px of summed coverage (36
// of 16 subcells) at any tip phase (kWaveformFloorSubcells owns the
// arithmetic, and Ableton's measured line, which is the 0.5 px grow's).
// Nothing can fade out or vanish.
// The floor is needed because an interval under a quarter row holds no
// subrow center and would otherwise rasterize to nothing; the contour needs
// none, since it only ever joins two bars that exist.
//
// PAN AND ZOOM INVARIANCE: a column's tips are a pure function of its own
// (k0+c) span — the lattice of global indices (WaveformBasis above) is what
// makes that span depend on the column's index and width alone — so two
// renders of the same column agree exactly whatever viewport asked.
// INSIDE A LEVEL NOTHING STATISTICAL CHANGES (architect 2026-11-14):
// while the zoom moves within one rung every column's peaks, its working
// columns' scales and its quarter-row tips are the same numbers frame after
// frame, dark or lit, and only the placement — x0 and the pitch — moves (in
// the fade band both rungs' rows hold those numbers, and only the weight
// that mixes their two pictures moves, with the zoom alone). That
// is what the columns are anchored for: a plate cut one column a device px
// on the viewport's own lattice reads every column over new frames at each
// zoom frame and re-rolls its narrow valleys, which read as bubbling, the
// lit plate's the more for the leveler's gain. AT A LEVEL SWITCH (the fixed
// threshold, kWaveformSwitchPx; no dead band, his "unnecessary and probably
// more distracting than helpful") each column splits in two or two join:
// the children's extrema are their own (lit, each the hull of its own
// working columns' magnified samples, so the parent is their hull: THE
// EXACT FORM), and THE FADE BAND before the split (architect 2026-11-14;
// the two-picture blend 2026-11-15; waveform_fade_band) mixes the
// parents' picture into the children's as the zoom approaches it — over
// the whole doubling (the fade's start at 1 device px,
// kWaveformFadeHundredths). A pan moves the placement by
// whole device px, the stored range with it, and re-reads no column
// differently. SO A FRAME ASKS THE PRODUCER ONLY FOR THE BARS THAT ENTER
// (architect 2026-11-15): on the synchronous route the bars a
// render already holds are kept to the next (WaveformKeptBars below), the
// pure function's numbers needing no second reading; the worker's route
// asks for its whole rows. NOT PROMISED:
// pixel-phase variation stays (a soft edge crossing the pixel grid), so the
// shimmer has one cause fewer, not none.
// THE EDGES: THE STORED ROW CARRIES A HALO past the plate's two side edges
// (the stored range, THE PLATE'S BARS above), each edge column read over its
// WHOLE span, so every pixel of the plate reads real neighbors. Left of
// column 0 no column exists and the shape runs flat from the first; past the
// domain's end the columns exist and are silent (the never-fade floor's
// line, below).
//
// THE COLUMNS ARE THE PRODUCT (2026-10-13; the one road, 2026-10-30):
// the function writes no pixel. Its product is each column's four
// quarter-row tips (WaveformColumnRows below), and the GPU rasterizes them
// (kListFragmentShader and, for a plate with a core, kListCoreFragmentShader,
// gl_canvas.cpp; canvas_sink.h's head) — the
// contour, the dilation and the coverage are the fragment
// shader's, from the bounds texture, per pixel, from the tips of the few
// columns whose centres bracket its grown support's subcolumns, no 2D scan.
// Each channel's lane is its own shape; the other channel's pixels are never
// a neighbour. THE PLATE IS THE ONE RECORD THAT BLENDS BY ITS SHAPE: its
// fragment writes the premultiplied source of its coverages — with no inner
// present the ink at the grown shape's coverage, the alpha that coverage;
// with one, the grown outer's coverage in two tones, the core on its
// subcells inside the core's band and the ink on the rest, the alpha the
// outer's coverage (the one wave and its switch of color, THE VISUAL
// MAGNIFICATION below; each program's head owns its rule) — and the GL
// blend lays it source-over on the canvas
// beneath (the tint is the other record the GL blend lays source-over,
// canvas_sink.h's record comment); where a bar covers
// whole (coverage one) its word lands exactly, and where nothing covers the
// fragment discards and the plate stays transparent. RETURNS false where it
// refuses without bounds (a degenerate area, basis or pyramid, or a band
// that misses the plate), `out` then unspecified; `out.whole` says whether
// the bounds cover `area` whole, and a band is drawn only then
// (GuiPlateColumns::Band::stored).
//
// The inks' words are PREMULTIPLIED ARGB32 (argb32_opaque_word), built by the
// sink from the published inks (GuiCanvasSink::plate); the shader scales each
// by its share of the pixel, so there is one word per color rather than a
// table.
//
// THE INKS (WaveformPlateInks, the `waveform_ink` and `waveform_core`
// roles' authored words, waveform_plate_inks) ride the plate's publication,
// not this function: the plate paints in the ink with the lamp dark, and lit
// the outer in the ink, its color the core's inside the core's band (THE
// WAVEFORM block) — it is trim-agnostic: the trim shows as the scrim outside the
// trim in target view, the canvas list's switch its records take in their
// own shading (paint_trim_scrim, architect 2026-12-03), and as the sweep
// highlight's blend over it while a TRIM sweep's pointer is down
// (paint_sweep_highlight, 2026-11-12). Its
// alpha is the coverage: opaque inside the bars, fractional on the grown
// fringe, transparent in the gaps (2026-10-30).
// THE GAPS SHOW THE GROUND render_canvas lays under the plate: the plate
// leaves a gap transparent and carries no ground, so the canvas's fill shows
// through it and the cold frame before the first plate shows the same
// ground. The one record that
// recolors a plate pixel after the plate's is THE SWEEP HIGHLIGHT, the
// list's last, while a sweep's pointer is down (paint_sweep_highlight,
// architect 2026-11-12): a state layer over the gaps and the set
// pixels alike, the GL blend's work, so it needs nothing of the plate; no
// reason needs the gaps over an opaque canvas-colored plate, and the plate
// stays as it is.
//
// THE VISUAL MAGNIFICATION is `gain_or_null` ("Only on both and off on
// both": one lamp, both channels, architect 2026-12-02), and the lit plate
// GATHERS TWO BARS per column from the same reads, both through the
// expander, the outer through the leveler and the inner through the
// compressor (architect 2026-09-25; the core again by his word of
// 2026-12-03, "inner core is very helpful for orientation"), AND DRAWS ONE
// WAVE, THE OUTER, THE INNER GIVING IT ITS COLOR (architect 2026-12-07: "we
// draw only one wave, and where the inner core would overlap with the
// outer, we switch the color. So we're basically just drawing the outer,
// the magnified version, but we put an outline, or we give the shape of the
// inner core via this other color."):
//
//   OUTER (the wave's shape) = raw x g x E, in the ink — the levelled,
//                              expanded bar;
//   INNER (the core's band)  = raw x c x 1/2 x E — the source's bar
//                              DOWNWARD-COMPRESSED; the wave's ink inside
//                              its band wears the core's tone.
//
// — each sample at the scales of THE WORKING COLUMN it lies in (THE EXACT
// FORM below): g the leveler's gain at that working column's centre frame
// (waveform_gain_at), c x 1/2 the inner bar's scale there
// (waveform_inner_scale_at: c the compressor's, the inner bar's stage on the
// window loudness L, and 1/2 the flat foreground gain folded into it at the
// derivation — waveform_gain.h owns them all), and E that working column's
// own expander multiplier (`expander_multiplier`), the products its two
// scales (waveform_column_scales), each FORMED FIRST and then multiplied
// into the raw sample (magnified_tip) — E ON BOTH BARS, so the gap between
// them is g / (c x 1/2), a pure function of L, and the inner never stands
// out of the outer IN HEIGHT ABOUT THE CENTRE ROW (in pixels a column wholly
// on one side of zero is the exception: THE ALIGNMENT, below). Each bar's
// tips are CLAMPED to [-1, 1] before they become rows, and each keeps the
// never-fade floor at both lane edges (a bar clamped whole to an edge is
// that edge's last subrow, grown to a line). THE WAVE'S SHAPE IS THE
// OUTER'S ALONE, and where its ink lies inside the inner's band — the inner
// grown by the grow, sideways on the CPU and vertically in the shader
// (architect 2026-12-07) — it wears
// the core's tone (THE CORE, below): THE READING is the band's height
// against the wave's, the loudness ("The sole purpose of it is to tell me,
// am I looking at something that in the source recording is quiet or loud?
// Because everything looks loud with magnification on.", architect
// 2026-12-07) — at or under the compressor's threshold the band is half
// the raw bar (x E) tall, over it thinner by its ratio. A loud passage's
// outer clips flat at the lane's edges (the loud body, accepted,
// waveform_gain.h) while the band still shows the inner's compressed
// height inside it.
// NULL (the dark lamp) draws the raw bar alone in the ink at scale 1, its
// tips the raw interval's least and greatest (get_peak_range's), no inner
// and no core, under the same contour, grow and coverage — on the list
// program's one-family path, kListFragmentShader (THE TWO PROGRAMS,
// gl_canvas.cpp's kListCoreFragmentShader head).
//
// THE CORE (architect 2026-11-04; a switch of the wave's color, architect
// 2026-12-07) — THE WAVE'S INK INSIDE THE INNER'S BAND WEARS THE
// `waveform_core` TONE. THE BAND is, at every screen subcolumn, the inner
// bars' own shape there — the contour between the two inner bars whose
// centres stand either side of it, a bar's own one-px line — GROWN BY THE
// GROW DRAWN BOTH WAYS (THE GROW, after kWaveformSubcells; architect
// 2026-12-07): sideways ON THE CPU,
// each bar's inner tips grown by the grow's disc over the bars within its
// reach, sampled at their centres and at the rim, short of the vertical grow,
// where the lit plate's rows become texels
// (GuiGlCanvas::upload_list's THE CORE'S BAND GROWN SIDEWAYS owns the rule),
// and vertically in the shader; a subcell of the grown outer that
// lies in it is the core's and every other the ink's
// (kListCoreFragmentShader's head owns the arithmetic and its
// certificates). The plate's own inner tips, the kept pictures and the
// spring's mix are the producer's, ungrown: the grown tips exist only in
// what the GPU reads. THE TONE: colorOnSecondary on the colorSecondary ink, the
// role Material gives a mark on secondary (its line of
// canvas_tones_from_scheme, gui_theme.h; architect 2026-11-07, on real
// MAGNIFY-lit captures: a core from a tone the palette already holds, with
// no antialiasing halo). His word of 2026-11-04 stands: "the absence of it
// would indicate a quiet section". ONE SHAPE IN TWO TONES: the composite is
// area-correct on the subcell grid — the core on the covered subcells
// inside the band, the ink on the rest, the alpha the outer's coverage — so
// the band's edge is antialiased as the wave's own edge is and draws no
// line. THE BAND IS AN APPROXIMATION OF THE INNER BAR, BY RULING (architect
// 2026-12-07: "all I need is an approximation of the inner core just to
// know how loud or quiet a given section is. Nothing more than that is
// needed. Certainly no precision is needed."; "The precision for timing and
// horizontal placement will come from ... the magnified form itself"): its
// height is the grown inner's own at every subcolumn, and its sideways grow
// is the grow's disc at each bar's centre, straight between centres (ROUND
// TOPS, architect 2026-12-07: "each neighbor's contribution shortened by the
// circle's profile for its distance, exact at each bar's centre, straight
// between bars") — a spike's core round as the wave's own grown spike is,
// the disc sampled at the bars' centres (an approximation, its limits at the
// rule's owner) and no reading of timing. THE CORE SHOWS ONLY WHERE THE WAVE
// HAS INK: a column wholly on one side of zero, whose outer stands clear of
// its inner (THE ALIGNMENT, below), shows no core in the gap between them
// ("Yes, I accept slight inaccuracy on certain material."). No inner bar is
// ever clipped at the lane's edge — its tips are at most half scale (raw at
// most 1, the compressor's scale and the expander's multiplier at most 1, the
// foreground gain one half; kForegroundGain's static_assert,
// waveform_gain.cpp).
//
// BOTH LIT INKS ARE FLAT (architect 2026-09-26): no per-column shade on
// either tone — a shade of the core by the bar gap was struck, "it doesn't
// work", and the architect prefers flat colors to reading a shade. NO DIM,
// NO HUE BY THE GAIN (architect 2026-12-02, on his glass: "The dimming
// looks odd. It just doesn't really work."): the lamp picks WHICH BARS are
// built, never a color by the gain (waveform_gain.h's ruled-out list);
// outside the core's band the wave wears the plate's full ink, as the dark
// picture's bar does.
//
// THE ALIGNMENT IS EXACT BY CONSTRUCTION: the two bars share the lattice, the
// column's [s0, s1) and every read (each piece's one read, or the summary's
// one query, serves both — THE EXACT FORM below). THE OUTER IS A
// DILATION ABOUT THE CENTRE ROW, NOT A HALO ROUND THE INNER: a column
// straddling zero has its outer containing the inner, so the core's band
// lies inside the wave; a column wholly on one side of zero (low material at
// working zoom) has its outer pushed outward, with a gap between it and the
// inner — there the wave stands in the ink and the gap shows the ground,
// the core showing only where the two bars overlap (THE CORE's accepted
// exception). Intended — that is what a true magnification looks like.
//
// WHY THE CORE IS A SWITCH OF COLOR AND NOT A SECOND BAR DRAWN (architect
// 2026-12-07: "the goal is 45 a second ... an extremely smooth 30 or a
// decent 45 is the goal"; "we are wasting twice as much"; g_frame_beat,
// platform_android.cpp, owns the beat and its measurements;
// docs/engineering/android_notes.md §18 the instrument, timestats'
// per-layer post2acquire, SurfaceFlinger's receipt of the buffer (moments
// after the app's swap) to the GPU's fence): THE CORE AS A
// SECOND FAMILY OF BARS — the inner grown by its own disc and composited
// over the outer, a pixel in its reach walking the support and dilating a
// second time — MEASURED, AT TWO REFRESHES A FRAME, 22.2 ms, 30 to 42 ms in
// every lit run under his pen (2026-12-02), every such frame late, AND AT
// THREE, 33.3 ms, 19.7 ms (15 to 24), 97.0 % of 2619 frames on their stamp,
// Magnify lit under his pen (2026-12-03) — where the dark picture's one
// family read 14.4 and 15.2 ms a frame under his pen at the 22.2 ms beat,
// on time (2026-12-02), and a dark pan at a landing 11 ms of GPU time at
// the median, 14 at most (2026-11-16). SO THE LIT PICTURE IS THE DARK
// PICTURE'S WORK ON THE OUTER'S TIPS: the same fetches, places, bases and
// dilation a pixel, with a few comparisons for the tone and the band's own
// arithmetic on the pixels its edge crosses alone
// (kListCoreFragmentShader's head, THE COST). THE AIM IS THE 22.2 ms BEAT
// WITH MAGNIFY LIT, AND THE LIT FRAME DRAWN SO IS MEASURED (2026-12-07, the
// same instrument, driven by adb: 14 injected swipes with their flings a
// run, the piece 550 - 1, the grow 1 px, the same script on the build with
// the second family of bars and on the build with the switch; THE SWITCH'S
// NUMBERS ARE OF ITS BAND GROWN VERTICALLY ALONE, the band's sideways grow,
// the CPU's at the pack and no shader's text, not in them —
// GuiGlCanvas::upload_list's THE CORE'S BAND GROWN SIDEWAYS). AT THREE
// REFRESHES, 33.3 ms: the lit frame as the switch 10.5 to 11.4 ms (the four
// runs' means: target view 10.9, three zoom steps out 11.4, three in 10.5,
// source view 11.0) beside the dark frame's 9.6; as the second family of
// bars 16.4 to 20.2 ms beside the dark frame's 11.0 (another place of the
// piece); frames shown a refresh after their stamp, 1 of 2369 lit frames as
// the switch, 23 of 2362 as the second family, none of the dark frames in
// either. AT TWO REFRESHES, 22.2 ms: the lit frame as the switch 10.3 to
// 15.0 ms (target view 13.9, three zoom steps out 15.0, three in 10.3,
// source view 10.7), 99.0 to 100 % of each run's frames shown on their
// stamp, every step 22 ms but a handful, beside the dark frame's 10.1; as the
// second family of bars 17.4 ms (target view) and 18.9 ms (three zoom steps
// out). AN INJECTED SWIPE MEASURES THE GPU'S MS A FRAME AND PROVES NOTHING OF
// THE FEEL UNDER HIS PEN (android_notes.md §18.3): THE LIT FRAME'S RUN UNDER
// HIS PEN AT TWO REFRESHES IS NOT MADE. THE TRIM'S SCRIM IS
// NO SECOND SHADING OF THE PIXELS IT DIMS: a scrim drawn as tint records
// over the first pass, every pixel under it shaded once more, read 23.7 ms
// beside the lit frame's own 20.3 ms (the core a second family of bars), a
// narrow trim with nearly the whole waveform under it, Magnify lit, at the
// 33.3 ms beat under his pen (2026-12-03); so the scrim is a switch of the
// first pass's own shading (paint_trim_scrim; the list shaders' THE SCRIM,
// gl_canvas.cpp), its cost a handful of arithmetic a marked fragment. NOT
// MEASURED: the lit picture with the scrim as that switch.
//
// THE COST ON THE CPU: the PEAK-DATA reads below, bounded by the lookups: at
// the working zoom in the source view one read and two scales a bar, as the
// dark bar's read; above it in the source view ONE SUMMARY QUERY a bar and
// no read (but the last bar, when its extent clamped to [a, total) lies
// inside one working column: the ka == kb arm below, that column's one
// read); in the target view at most two partial reads and one query. The
// inner's two tips ride the same record as the outer's and the GPU reads
// them for the wave's tone. No second plate: the plate fingerprint's gain
// field names the picture (waveform_gain_fingerprint), and the kept bars
// hold one store a rest picture (WaveformKeptPictures below), which the
// magnification's spring mixes in flight, the core's band growing out of
// the channel's zero (mix_magnified_rows below).
//
// THE EXACT FORM — THE ONE DEFINITION, EVERY BAR, EVERY ZOOM, BOTH VIEWS
// (architect 2026-11-15, "Agree to all."): THE MAGNIFIED SOURCE IS A
// FUNCTION OF SOURCE TIME, ITS SCALE CONSTANT OVER A WORKING COLUMN (the
// curve, WaveformGainCurve, waveform_gain.h, owns the derivation).
// WORKING COLUMN k is the source frames [k · col, (k + 1) · col) ∩ [0,
// total), col the curve's `column_frames`; its CENTRE is k · col + col / 2
// (integer division, unclamped: the bar [k · col, (k + 1) · col)'s own
// (s0 + s1) / 2); ITS TWO SCALES (waveform_column_scales, the one function
// the producer and THE LIT SUMMARY share) are the gain at that centre times
// the column's expander multiplier (the outer) and the inner scale at that
// centre times the same multiplier (the inner). THE MAGNIFIED SAMPLE of a
// channel at frame n of column k is x(n) times a scale, clamped to [-1, 1],
// the outer and the inner each; BOTH SCALES ARE NONNEGATIVE (g is at least
// waveform_gain.cpp's kGainMin, 1, c x 1/2 lies in (0, 1/2], and E in
// [0, 1]) AND ZERO FOR A COLUMN WHOSE E IS ZERO, a silent one's, whose
// magnified samples are all 0. WHEN LIT, A BAR'S TIPS ARE THE LEAST AND THE
// GREATEST MAGNIFIED SAMPLE (when dark, the raw interval's) OVER [s0, s1) ∩
// [0, total), the outer and the inner each — s0 and s1 the integers the
// read takes (s1 <= s0 taking s0 + 1), pure functions of the GLOBAL column
// index and the column's width (the bar basis, WaveformBasis above) in both
// views, the target view mapping the column through the warp map to its
// source span first; an empty intersection reads (0, 0) — then the rows
// (bar_tips: the clamp to the band, the quarter rows, the never-fade
// floor). A zero scale and an empty intersection both give tips 0 and 0, so
// silence keeps the floor's quarter row and its grow, a height independent
// of the gain (at grow zero one quarter of a device px on a flat bar), on
// both bars. "The least and the greatest" is get_peak_range's: exact up to the
// pyramid's int16 bins, as the dark picture is. SO A COARSE BAR IS THE HULL
// OF THE WORKING ZOOM'S OWN BARS under it — in the source view exactly that,
// lit as dark — AND THE TARGET VIEW IS THE SOURCE'S LIT PICTURE MOVED
// THROUGH THE MAP: every piece of source keeps the height the source view
// gives it, wherever the map puts it (a target bar lying across two working
// columns gives each part its own column's multiplier, so the relief before
// an onset is the source view's own, at the working zoom too). The scale is
// the working column's and not the sample's because the gain's unit is the
// working column by its own definition (waveform_gain.h: the leveler reads
// at working zoom; the expander is one number a working column, read with
// the gain at the column's centre): a per-sample gain would move the working
// zoom's own bytes and agree with nothing the derivation defines. Nothing
// forks on the view, and the scales a bar reads are pan-invariant and,
// inside a level, zoom-invariant by construction. It applies exactly where
// the gain does: NULL (the dark lamp, in either audio view) is raw.
// WHY EXACT (architect 2026-11-15): one scale for a coarse bar stands far from its columns' own
// picture — measured 2026-09-23 on the 40th at whole-piece zoom (1920
// columns, ~0.30 s a column) a column at 122.3 s painted 0.53 by its centre
// gain against 0.87 gained before the reduction, and at 640 columns one
// painted 0.97 against 0.34; measured 2026-11-15 on the Mac's synthetic
// audio with the span's largest multiplier beside the centre gain, 43..86 %
// of zoomed-out bars took other rows, the largest by a tenth of the lane's
// half height and more (the multiplier over a silence-to-onset edge).
//
// HOW A BAR IS COMPUTED, THE PIECES: scale (a nonnegative factor, zero
// included) and clamp are nondecreasing, so over a
// run of frames inside ONE working column the extremes are the run's raw
// extremes times that column's scales, clamped; a bar is the hull of its
// pieces. With the span clamped to [0, total), ka = s0 / col and
// kb = (s1 − 1) / col:
// - ka == kb, A BAR INSIDE ONE WORKING COLUMN: the full span's one read (the
//   dark arm's call: its level, its s0 and s1) times that column's scales.
//   At the working zoom in the source view a bar IS a column, and this is
//   the column's own arithmetic. At the deepest level (b = col / 2; with an
//   odd column too, its even edges whole multiples of the column, so each
//   half lies inside its column) each half takes ITS COLUMN'S scales, so a
//   column is exactly the hull of its two halves in the extremes and the
//   rows they round to, before the never-fade floor (the consequence below
//   names the floor's one exception) (architect 2026-11-15, his ruling on
//   the deepest level within "Agree to all.": the
//   gain read up to col / 4 frames from the half's own centre, at most a
//   quarter row on some bars where the gain is moving).
// - ka < kb: a partial working column at either end is a piece read
//   directly (at the level of its own width) times its own column's scales,
//   and every whole working column between them — the end columns too when
//   the span covers them whole, the short last column whole when the span
//   reaches the source's end — is ONE QUERY of THE LIT SUMMARY
//   (WaveformGainCurve::lit_summary, waveform_lit_summary_hull; waveform_gain.h
//   owns its structure, its build and its memory). In the source view above
//   the working zoom (b = col · 2^m, every edge a whole multiple of the
//   column) a bar is whole columns alone: one query, no read and no gain
//   lookup — but the source's last bar, when its extent clamped to
//   [a, total) lies inside a single working column, which takes the
//   ka == kb arm, that column's one read; in the target view at most two
//   partial reads and one query.
// THE SUMMARY IS NEVER READ FOR A BAR INSIDE ONE COLUMN: its entry is the
// column's exact float extreme scaled and then rounded to int16, a pyramid
// read is the int16 bin then scaled, so the two agree to that slack and not
// bit for bit, and the working zoom keeps its direct read and its bytes.
// THE CONSEQUENCE AT A LEVEL SWITCH: a parent is the hull of its two
// children by the definition, lit as dark, so what the fade band spreads is
// the split the dark picture has. In rows it is EXACT between two rungs
// that both read the summary (in the source view, every rung from twice the
// working column up) — in the extremes and the rows they round to, BEFORE
// THE NEVER-FADE FLOOR (kWaveformFloorSubcells, applied in render.cpp's
// bar_tips after the reduction): a flat child (digital silence, its two
// tips 0) is floored to one subrow and can stand that one quarter row
// outside a parent whose own least sample is exactly 0 (silence, then an
// onset column with no negative sample; measured 2026-11-15, a parent's
// outer [885, 1086) against its children's hull [885, 1087)) — the floor
// ruled, the quarter row accepted; elsewhere it holds to the reads' int16
// slack — ACROSS THE WORKING ZOOM'S BOUNDARY (a working-zoom bar a pyramid
// read, its parent a summary entry) TO ONE QUARTER ROW, the bin scaled by
// up to 16 flipping a quarter-row decision on a few percent of bars
// (2..4 %, measured 2026-11-15 on the Mac between the two whole-column
// forms): a quarter of a device px inside a fade.
//
// IT IS A PICTURE GAIN AND NOT AN AUDIO ONE. Nothing downstream of this
// function is audio: the plate is pixels, playback
// reads the sample buffer at its own level, and no render input is derived from
// this parameter anywhere.
//
// It is a PARAMETER rather than a read of app state so this primitive stays
// free of it (the worker thread renders from a job snapshot; the curve itself
// is published by GuiAudio::load with the load, cache hit or miss, and is
// immutable from then on — GuiAudio::gain_curve, nothing waits on it — so the
// job carries only whether to apply it).
// NULL is the untouched picture, gain 1.0 everywhere.

// ONE PLATE COLUMN'S TIPS (2026-10-13; quarter rows 2026-10-30) — a
// column one bar of the plate's ladder (THE PLATE'S BARS above) — in
// the plate's own rows times kWaveformSubcells
// (subrow 0 the top of the canvas's first row): the outer (or dark) bar's
// subrows [top, bot − 1] and the lit inner bar's [i_top, i_bot − 1] —
// the inner ABSENT (the dark lamp, and the magnification's spring at a
// share s <= 0, mix_magnified_rows) is i_top = i_bot = 0, and present iff
// i_bot > i_top (a present bar always has bot >= top +
// kWaveformFloorSubcells, the quarter-row floor, so a zero pair is no bar:
// the GPU's test for a texel outside the row too). The GPU rasterizes them
// (kListFragmentShader with no inner present, kListCoreFragmentShader with
// one, gl_canvas.cpp): the
// stretch to the columns' pitch, the contour between column centres, the
// one-px core, the grow drawn (THE GROW, after kWaveformSubcells) and each
// pixel's exact coverage — and, with an inner present, which of the
// covered subcells wear the core's tone (THE CORE above) — are the
// fragment shader's, the rule at render_waveform_columns' head; the inner's
// sideways grow alone is the CPU's, made where the rows become texels
// (GuiGlCanvas::upload_list's THE CORE'S BAND GROWN SIDEWAYS), these tips
// as gathered never grown.
struct WaveformColumnRows {
    int top, bot;
    int i_top = 0, i_bot = 0;
};
// ONE CHANNEL BAND'S COLUMNS as render_waveform_columns produced them: the
// region the bounds cover, the plate's device rows [y_lo, y_hi) and THE
// STORED ROW'S BARS [col_lo, col_hi) — indices into the band's row of bars,
// 0 .. n for a whole band, bar col_lo + j the global bar
// GuiPlateColumns::first_bar + col_lo + j (the fine row's fine_first_bar +
// col_lo + j), NOT device columns (architect 2026-11-14: the
// plate's columns are its bars, THE PLATE'S BARS above) — `cols` one entry
// per bar from col_lo, and whether that region is the asked area whole
// (`whole`). The plate's stored band holds them as produced, and in the
// fade band a second such row, the fine rung's, as produced
// (GuiPlateColumns::Band::fine; render_waveform_to_plate_columns).
struct WaveformBandColumns {
    int  y_lo = 0, y_hi = 0;
    int  col_lo = 0, col_hi = 0;
    bool whole = false;
    std::vector<WaveformColumnRows> cols;
};
// THE KEPT BARS (architect 2026-11-15): THE PRODUCER'S ROWS
// KEPT FROM ONE RENDER TO THE NEXT, so a render asks
// render_waveform_columns only for the bars it does not already hold. Inside
// a level a bar's numbers never change (PAN AND ZOOM INVARIANCE above), so a
// pan or a zoom inside a level asks for the few bars that enter and drops
// the ones that leave; in the fade band both rows are kept, the main rung's
// and the fine rung's, each as the producer gave it and stored as it is.
// THE STORED PLATE IS THE STORE-LESS RENDER'S, FIELD FOR FIELD, for
// every sequence of renders: the use and the row's update are
// render_waveform_to_plate_columns' (waveform_cache.cpp), which owns that
// claim.
// WHY A SUB-RANGE IS EXACT: a bar's WaveformColumnRows reads its global
// index k and the width b (its two edges nearbyint(k · b) and
// nearbyint((k + 1) · b), mapped through the warp map in target view), the
// channel, the audio's pyramid, the gain curve where lit, the map, and the
// band's rows (y, h) with the clamp plate_h — never the call's column range:
// the producer seeds its running left edge at the first column's own edge
// and carries each right edge to the next column, the same expression of the
// global index either way, and recovers the first bar's index from the bar
// basis's start as nearbyint(nearbyint(k_a · b) / b), EXACT FOR EVERY b OF A
// FRAME OR MORE (an integer b divides its own multiple exactly; a
// half-integer b = c / 2, c odd and at least 3, leaves a tie's half frame,
// under a third of a bar). The ladder's least b is half the working column,
// and the column (working_column_frames, app_state.h) is 2 or more on every
// display at most 1.6 px wide per hertz of the source's rate (70 560 px at
// 44.1 kHz), so b >= 1 wherever this product runs. So a producer call over
// bars [k_a, k_a + count) on its own bar basis
// (waveform_bar_basis({b, k_a, count}), area {0, y, count, h}, col0 0,
// plate_w count) writes, for each of its bars, exactly what the whole row's
// call writes for it, and refuses exactly when the whole row's call refuses
// (no refusal arm reads the column range).
// THE STORE'S KEY: {is_target, warp_frame_map_hash} — the plate
// fingerprint's own identities for the view and the map
// (WaveformRenderInputs), the map's word under the map's blend the word of
// the live map its bars are cut through (WaveformRenderInputs::cut_map_hash,
// the rest picture's own) — AND ITS PICTURE, RAW OR LIT, which is the store's
// own seat in WaveformKeptPictures below, one store a rest picture
// (architect 2026-12-02: the spring at MAGNIFY's edge mixes the two, and
// each keeps its rows through it). A render whose key differs DROPS EVERY
// ROW of that store first.
// A ROW is keyed by {b, its run, channel, the band's y and h, plate_h},
// compared exactly (b a double, by ==), holding the entries of the
// contiguous global bars [k_lo, k_lo + cols.size()); THE RUN is 0 at rest,
// and under THE MAP'S BLEND a row's order among the rows of its rung, one a
// run of consecutive pieces standing on it whose ranges meet
// (GuiPlateColumns::pieces below;
// render.h's THE PLATE'S BARS UNDER THE MAP'S BLEND). A CHANNEL HOLDS AS
// MANY ROWS AS THE MOST ONE RENDER HAS ASKED OF IT: two at rest, what the
// fade band asks every frame, the main rung's row and the fine rung's; under
// the blend one a run, which may be more. A rung's run no row holds takes
// that channel's least recently used row that the same render does not ask for,
// or a new row where it asks for every one, so at a level switch the rung
// that drops out is the one replaced and the new rung is computed whole,
// once, and no row a render asks evicts another it asks.
// NOT IN ANY KEY, each for its reason: the viewport, the step q and the
// plate's width (no bar reads them; they choose b and the range alone); the
// working column (fixed for the audio's life; it only chooses b); the fade
// key (it chooses which rungs are asked, never a bar's entry);
// the inks (the publication's, never the producer's); THE AUDIO AND ITS GAIN
// CURVE — the store is a member of the cache (WaveformCache::kept_bars),
// which lives and dies with one project set's one GuiAudio (run_project,
// main.cpp: the audio declared before the cache, so destroyed after it),
// and no writer of the pyramid or the curve can run while a row stands: the
// pyramid, the samples and the working column are written by GuiAudio::load
// alone, whose one caller (GuiFileLoader::load_file, once per project set,
// before the first plate: no render runs while the audio has no frames,
// compute_waveform_render_inputs) publishes into a fresh GuiAudio
// move-assigned into the set's before any row exists; the gain curve is
// written by the same load beside the pyramid (GuiAudio::gain_curve) and is
// immutable from then on — and a raw store's row reads no curve. The
// map hash is the plate fingerprint's own 64-bit content hash, trusted here
// as there.
// THE THREAD RULE: THE GUI THREAD'S ALONE. The synchronous route
// (force_synchronous_waveform_rebuild) hands render_waveform_to_plate_columns
// the cache's store — on a moving frame of the map's blend too, whose bars
// are cut through the live map it runs to, under that map's key, and kept
// as the rest picture's (canvas_scroll.h's THE MAP'S BLEND); the worker's
// route hands it none (the worker's call,
// waveform_worker.cpp) and runs the function's store-less road to the
// letter, so nothing is shared with the worker — not even under
// wait_until_idle's timeout arm, where a worker still running holds a job
// that names no store.
// Memory: THE LIVE ENTRIES AT REST are four rows' a store — a main row at
// most W + 6 entries and a fine row at most 2 · (W + 6), W the plate's
// device width, 16 bytes each (WaveformColumnRows, four 32-bit ints: the raw
// store's inner pairs absent, 0 and 0) — so at most 6 · (W + 6) entries a
// store: at the tablet's 2304 px 13 860 entries, 221 760 bytes (about
// 222 KB), and the scratch's live entries at most one fine row's, 4 620
// (73 920 bytes, about 74 KB); the two stores of WaveformKeptPictures twice
// that. A ROW A BLEND'S RUNG ADDED stays with its entries until another
// rung takes it or a key change empties it. The allocation is not bounded
// by that: each row's vector and the scratch keep their capacity (nothing
// shrinks them, and a victim row is emptied and rekeyed with its capacity),
// and std::vector's growth can leave a grown row's capacity above its live
// size; no worst-case allocation bound is claimed.
// `scratch` is the producer's out for the bars a row lacks, kept so its
// capacity is reused; `clock` stamps each row's last use. A channel's rows
// are a deque, so a row a render was handed stays where it is while the same
// render adds another.
struct WaveformKeptRow {
    bool      keyed   = false;   // the row holds a key (its entries may be empty)
    double    b       = 0.0;
    int       run     = 0;
    int       y       = 0;
    int       h       = 0;
    int       plate_h = 0;
    long long k_lo    = 0;
    uint64_t  used    = 0;
    std::vector<WaveformColumnRows> cols;
};
// A ROW'S RUNG AS A RENDER ASKS IT: its width and its run (0 at rest).
struct WaveformKeptRung {
    double b   = 0.0;
    int    run = 0;
};
struct WaveformKeptBars {
    bool     keyed               = false;
    bool     is_target           = false;
    uint64_t warp_frame_map_hash = 0;
    uint64_t clock               = 0;
    std::deque<WaveformKeptRow> rows[2];   // [channel]
    WaveformBandColumns scratch;
    void clear() {
        keyed = false;
        for (auto& channel_rows : rows)
            for (WaveformKeptRow& r : channel_rows) {
                r.keyed = false;
                r.cols.clear();
            }
    }
};
// THE TWO REST PICTURES' STORES (architect 2026-12-02; AppState::
// magnify_spring owns the spring, mix_magnified_rows below the picture at a
// share): `raw` keeps the dark picture's rows (no curve read), `lit` the
// magnified picture's. A render at rest asks the one store of its picture,
// as one store was asked before the spring; a render in flight asks BOTH for
// the same rows and mixes them, KEEPING NOTHING OF ITS OWN, so the dozen
// moving frames of an edge neither evict a rest picture's rows nor pile up,
// and the edge's landing finds its picture's rows current. A store the lamp
// is not reading lies untouched (its rows stay true for their keys, the
// sub-range rule above) until a spring or a flip asks it again.
struct WaveformKeptPictures {
    WaveformKeptBars raw;
    WaveformKeptBars lit;
    void clear() {
        raw.clear();
        lit.clear();
    }
};
// THE COLUMN BOUNDS' ONE PRODUCER (2026-10-13; the contract is THE PLATE'S
// RENDER above): `area`, `col0`, the basis, the gain and the map, and the
// size the band is clamped to (plate_w columns — the stored bars' count —
// by plate_h device rows). The inks are no input: they ride the plate's
// publication (THE INKS above). LIT, EVERY COLUMN CARRIES TWO BARS' TIPS,
// its outer's and its inner's (THE VISUAL MAGNIFICATION above owns the rule
// and its reason); DARK, ONE BAR'S, the inner written absent.
// False where it refuses — a degenerate area, basis
// or pyramid, or a band that misses the plate — `out` then unspecified.
// Thread-agnostic: the waveform worker or the synchronous rebuild
// (waveform_cache.cpp).
[[nodiscard]]
bool render_waveform_columns(GuiRect area,
                             int col0,
                             const GuiAudio& audio,
                             int channel,
                             const WaveformBasis& basis,
                             const WaveformGainCurve* gain_or_null,
                             int plate_w,
                             int plate_h,
                             const std::vector<WarpFrameMapSegment>* warp_frame_map,
                             WaveformBandColumns& out);

// THE PICTURE AT A SHARE OF THE MAGNIFICATION (architect 2026-12-02: the
// waveform grows or shrinks "with a little bit of an overshoot" at MAGNIFY's
// edge; the spring and the share s are AppState::magnify_spring's): ONE
// CHANNEL BAND'S ROW OF BARS at s, made from the same row of the raw picture
// (`raw`, the producer's with no curve) and of the lit one (`lit`, with the
// curve) — the same bars, the band's rows [y, y + h) — into `out`, which may
// be `raw` itself. THE ONE SEAT of the in-flight picture; s = 0 and s = 1 are
// never mixed (the two rest pictures are the producer's own rows,
// render_waveform_to_plate_columns).
// EACH TIP ON ITS OWN MULTIPLIER: a tip at s is raw + (lit − raw) · s in
// quarter rows, the raw tip scaled by 1 + (m − 1) · s where m is that tip's
// lit over its raw. A bar's lit tips are not its raw tips times one number
// above the working zoom — a coarse lit bar is the hull of its working
// columns' magnified samples, each column at its own scale (THE EXACT FORM
// above) — and the hull at a mixed scale per column is the summary's to
// give only at s = 1 (THE LIT SUMMARY, waveform_gain.h), so a per-column mix
// would read every working column a bar spans on every moving frame (575 218
// columns a channel for ten minutes at the tablet's column): the tip is the
// seat where both pictures stand. At the working zoom and finer, where a bar
// lies in one working column and its tips share the column's scale, the two
// forms agree up to what the rest tips already carry: the band's clip, the
// rounding to quarter rows and the never-fade floor, each applied to the
// rest tips before the mix and again after it.
// A BAR NEVER GOES NEGATIVE: a tip whose rest tips stand on one side of the
// channel's zero stays on that side (its multiplier never under 0: an
// undershoot under s = 0 shortens a bar to its zero at most), and a bar whose
// mixed tips cross stands at their middle; then THE PLATE'S OWN CLIP AND
// FLOOR, bar_tips' (render.cpp): the tips cut to the band's rows — so a
// bar past its lit height meets the channel's bounds as a lit bar does —,
// rounded to quarter rows, and the never-fade floor, ON THE BAR'S REST SIDE:
// the floor grows a thin bar downward, as at rest, but a bar whose rest tips
// all stand above the zero and whose downward floor would cross it ends on
// the zero and takes its floor upward (a bar under the zero grows away from
// it already; a bar whose rest tips straddle the zero keeps the plain floor).
// THE CORE GROWS OUT OF NOTHING AND SHRINKS BACK INTO NOTHING ON THE SAME
// SHARE (architect 2026-12-03: "the inner core should animate also"): the
// raw picture has no inner, so the inner's tips are mixed from THE
// CHANNEL'S ZERO, zero + (lit − zero) · s in quarter rows — at s <= 0 the
// inner is ABSENT (0, 0), the dark picture's own, so no tip of it crosses the
// zero during the dip; at any s over 0 each inner tip stands at s times its
// way from the zero to its lit place, on the lit tip's side of the zero, and
// past s = 1 it overshoots with the bars it sits in; an inner absent in the
// lit row is absent at every s. Its tips then take THE PLATE'S OWN CLIP,
// ROUNDING AND FLOOR as the rest inner does (bar_tips'), the floor on the
// rest side as the outer's is. Not the raw bar's tips: those would put the
// whole raw bar in the core's tone on the first moving frame and take it
// back at the landing. Continuous at s = 1, where the mix gives the lit
// inner's own tips; at s just over 0 the floor stands a quarter row of the
// inner on the channel's zero, and the core's band is a line there, the
// grow's height, wherever the wave has ink on the zero (a silent column's
// inner at rest is that same line; THE CORE above: the core shows only
// where the wave has ink).
void mix_magnified_rows(const std::vector<WaveformColumnRows>& raw,
                        const std::vector<WaveformColumnRows>& lit,
                        double share, int y, int h,
                        std::vector<WaveformColumnRows>& out);

// THE PLATE AS COLUMN BOUNDS (2026-10-13, the GL canvas; the cache's
// slot at WaveformCache::columns, paint_handler.h): the two channel bands of
// a plate width x height — ITS DEVICE-PX SIZE, the canvas area it was
// rendered for — each `stored` exactly where its bounds cover the
// band whole (WaveformBandColumns::whole) — a refused or partial band draws
// nothing — and the plate transparent elsewhere (the rows outside both
// bands, an odd plate's last, included). `rendered` stands once the producer
// has filled the slot: set by the producer, cleared by the cache's destroy.
// THE BARS' GEOMETRY AND THE DRAW TRANSFORM RIDE THE SLOT (architect
// 2026-11-14; THE PLATE'S BARS above owns every number): a band's
// row is the global bars first_bar .. first_bar + n − 1, n its
// `columns.cols.size()` (both bands' alike), each the main rung's width
// (waveform_bar_frames) in display-domain frames on the frame-0 lattice,
// and texel j's centre stands at
// bar_x0 + j · bar_pitch device px from the plate's left edge — written by
// the one producer (render_waveform_to_plate_columns) from the same job
// inputs as the columns, so they swap and publish with them and a plate is
// always drawn by the transform of the viewport it was rendered for.
// THE WEIGHT TELLS WHETHER THE PLATE STANDS IN THE FADE BAND (architect
// 2026-11-14; THE FADE BAND, waveform_fade_band above): `first_bar`,
// `bar_x0` and `bar_pitch` are ALWAYS THE MAIN RUNG'S, as the
// sentence above has them; `bar_weight` == 1 is A UNIFORM PLATE, each band
// its main row alone; `bar_weight` < 1 is THE FADE BAND (architect
// 2026-11-15, the two-picture blend), the weight the float the
// draw takes (WaveformFadeBand::wf, never 1 in the band), and each band
// holds beside its main row `fine`, THE FINE RUNG'S OWN UNIFORM ROW as the
// producer gave it: the global bars fine_first_bar .. fine_first_bar + n_f
// − 1, n_f its `cols.size()`, each half the main rung's width, texel j's centre
// at fine_x0 + j · fine_pitch device px from the plate's left edge — rung
// b's own geometry (waveform_bar_geometry at b), fine_pitch == bar_pitch /
// 2 to the bit — and the band `stored` only where both its rows came back
// whole. Out of the band the fine members are read by nobody.
// THE PLATE'S OWN REVISION (2026-10-14): `revision` names the live slot's
// bounds — a process-wide counter the GUI thread stamps at every PUBLICATION
// of a plate (next_plate_revision, waveform_cache.cpp: the worker's
// completion swap and the synchronous rebuild, the only two writers of the
// live slot), never 0 once published, and never repeated in the process, so
// one revision names one set of bounds whatever project set or cache
// produced it. An owned number rather than an address: the slots swap, and
// a pointer would name the slot, not the plate in it. The pending slot's
// revision is stale and read by nobody; the producer never writes it.
// Its readers are the GL canvas's: the sink copies the bounds only
// when the revision moved, and the GL canvas re-uploads its bounds texture only
// when it moved (GuiGlCanvas::upload_list).
// THE CORE (2026-12-03; THE VISUAL MAGNIFICATION above): `core` says the
// rows carry inner bars — the producer's share of the magnification over 0
// (the lit picture at rest, or the spring in flight above its dark end;
// mix_magnified_rows), where every lit column's inner is present — and is
// false where every inner is absent (a share of 0 or under). Written by the
// producer with the rows, it names WHICH PROGRAM DRAWS THE FRAME
// (GuiCanvasDrawList::plate_core; THE TWO PROGRAMS, gl_canvas.cpp's
// kListCoreFragmentShader head).
// UNDER THE MAP'S BLEND (architect 2026-12-07; THE PLATE'S BARS UNDER THE
// MAP'S BLEND above owns every number) `pieces` is not empty and the plate
// is drawn by its pieces alone: `rungs` the rows they stand on, one a run
// of consecutive pieces on a rung whose ranges meet, each its rung's
// width, its run (its
// order among its rung's rows), its first global bar and count, and each
// band's `rung_rows` those rows as the producer gave them, in `rungs`'
// order, the band
// `stored` only where every one came back whole; a piece the device columns
// [x_lo, x_hi) of the plate it draws, its line — a live-target frame t
// stands at x_at + (t − t_at) · m device px from the plate's left edge —
// its main rung's index, its fine rung's (−1 out of the fade band) and its
// weight (1 out of the band). The members of the uniform plate above
// (first_bar through fine_pitch, `columns` and `fine`) are then read by
// nobody; at rest `pieces` is empty and the rest is as above.
struct GuiPlateColumns {
    bool     rendered = false;
    bool     core     = false;
    int      width  = 0;
    int      height = 0;
    uint64_t revision = 0;
    long long first_bar  = 0;
    double    bar_x0     = 0.0;
    double    bar_pitch  = 0.0;
    float     bar_weight = 1.0f;
    long long fine_first_bar = 0;
    double    fine_x0        = 0.0;
    double    fine_pitch     = 0.0;
    struct Rung {
        double    b       = 0.0;
        int       run     = 0;
        long long k_first = 0;
        int       n       = 0;
    };
    struct Piece {
        int    x_lo = 0;
        int    x_hi = 0;
        double x_at = 0.0;
        double t_at = 0.0;
        double m    = 0.0;
        int    main = 0;
        int    fine = -1;
        float  weight = 1.0f;
    };
    std::vector<Rung>  rungs;
    std::vector<Piece> pieces;
    struct Band {
        bool                stored = false;
        WaveformBandColumns columns;
        WaveformBandColumns fine;
        std::vector<WaveformBandColumns> rung_rows;
    };
    Band band[2];
};

// Draws a waveform_line_px()-wide vertical LINE down the CANVAS's whole
// height (THE WAVEFORM block's canvas paragraph), AT ITS EXACT
// PLACE `x` (architect 2026-11-14; device px from area.x, playhead_exact_x /
// scanner_exact_x's on the plate basis, app_state.h): the real interval
// [x − t / 2, x + t / 2] centered on the frame, each pixel at its exact
// coverage (the line rule at its exact place, waveform_line_span), in
// `color`,
// SOLID — the scanner (Cool Edit's playback cursor a solid line, measured
// 2026-10-09) and the resting cursor alike (architect 2026-11-04; the
// static tone below, the caller's palette read,
// paint_playheads) — painted
// over whatever it crosses — waveform ink included. No-op if
// outside; the line is drawn wherever any of its real interval lies inside
// the area and cut at both edges (waveform_line_span, the one edge rule), so
// it never leaks into an adjacent region; `col` (playhead_pixel_x /
// scanner_pixel_x's, the nearest lattice point on the same basis: the
// column of x) is the cull's alone.
//
// THE RESTING CURSOR IS ONE STATIC TONE (architect 2026-11-04: a fading line
// measured ~46 % app / ~53 % SurfaceFlinger at 90 presents a second, the
// present itself the cost — "seems like it's unavoidable"): a solid 4-U line, opaque
// on every pixel it covers whole,
// in the palette's `playhead_line` (colorOnSurface; its line of
// canvas_tones_from_scheme, gui_theme.h), over the waveform's hover line,
// his brightness order (told once at render_hover_line below) — its own
// pixel the same over the ink and over the canvas,
// stopped or playing; the lane's bar keeps its own `playhead_handle`, the
// scanner its `scanner`. NOTHING IS DAMAGED AT REST: the line moves only with the cursor,
// whose writers own the damage (playhead_invalidate_rect, main.cpp).
//
// THE LINE IS THE WHOLE FUNCTION (2026-08-02): the bar's lane part is
// paint_ruler_row's (the `playhead_handle` round box, architect 2026-12-03),
// and no strip lane is reachable from here.
// Through the canvas sink (2026-10-13, canvas_sink.h), as is the anchor stem
// below.
void render_playhead(GuiCanvasSink& sink,
                     GuiRect area,
                     int     col,
                     double  x,
                     GuiColor color);

// THE WAVEFORM'S HOVER LINE — THE ONE STATEMENT OF ITS RULE (architect
// 2026-11-21: "the waveform itself could ... show where the cursor
// would be if I tapped or if I zoomed, where ... the playhead or the zoom
// stem would be. And this would be ... a not as bright stem as the playhead
// or the scanner" — "Cost is accepted. I keep the pen away when I don't
// need it."; ITS TONE, architect 2026-12-05, below; AND ITS MARK IN THE
// LANE, architect 2026-11-21:
// "also i think we should give the hover stem a triangle, same color as the
// hover stem. for symmetry" — "i agree on no triangle hover while barrel is
// held"; architect 2026-11-24: "hover should lose the playhead triangle
// below the midline"; the mark the playhead's own bar, architect
// 2026-12-03; every other site points here).
//   WHAT IT IS: where a tap at the hovering pen's place would put the
//     playhead, shown WHEREVER SUCH A TAP WOULD MOVE IT — the pen over the
//     waveform (both halves: the lower half's tap auditions from the place,
//     it moves where play starts — THE LINE ALONE there, NO BAR, the tap
//     placing no playhead), over the ruler — THE PLAYHEAD'S BAR INCLUDED: a
//     motionless tap on it places the playhead as any ruler tap does (the
//     head drag only adds the drag), and the bar has no hover of its own
//     (architect 2026-11-21) — over the flags' strip
//     where no marker is hit; never over a marker (it hovers on its own
//     terms, AppState::FaceFades' THE MARKER'S FACE — the walk's one hit,
//     GuiInputHandler::plain_lane_press_at, answers both) or a point the
//     press router refuses. WITH THE BARREL
//     HELD, over the waveform alone, where a tip-down would anchor the zoom
//     (pointer_barrel_held_'s one exception, input_handler.h), WITH NO
//     BAR (the anchor's stem it previews has none); once the zoom
//     seats, the anchor stem is the mark and no hover line is drawn.
//     The gate — the pen in range with no contact, the main page taking a
//     press there, no seat — is the walk's
//     (GuiInputHandler::walk_hover_line), its answer AppState::HoverLine; a
//     finger never hovers, and nothing shows under an overlay, a question
//     or an editor. During play it shows as at rest,
//     the scanner over it. The `h` view's lanes answer as the live ones
//     (plain_lane_press_at serves both), so the line and its bar show
//     there too — and its waveform has no halves (every tap there places
//     the playhead), so its bar stands over the whole waveform.
//   WHERE THE BAR STANDS: wherever the line is a tap's THAT PLACES THE
//     PLAYHEAD — the ruler (the playhead's bar included), the empty flags'
//     strip and, on the main page, the waveform's upper half; not over the
//     main page's waveform's lower half (the press's own half test,
//     waveform_lower_half above, architect 2026-11-24), not with the barrel
//     held, and NOT WHERE THE PLACE IS THE PLAYHEAD'S OWN (the hover draws
//     nothing there: under the playhead's bar it would show nothing, and
//     where the playhead rests on a flag, with no bar of its own, it would
//     stand alone above that flag; GuiPaintHandler::hover_handle_x).
//   ITS TONE IS MATERIAL'S HOVER STATE LAYER, A HOVERED KEY'S OWN (architect
//     2026-12-05, of the opaque line: "it looks like a dirty or dingy white,
//     not a slightly darker white"; "when i hover an icon, i get a slightly
//     brighter ground. show me that as the hvoer stem"; of the mock, "i like
//     3 ... hover is for rough approx. the actual playehda is for
//     precisiosn, plus the left/right niudges"; "hover is susceptible to
//     latency and pen mvt artificats, so it makes sense to downplay it"):
//     `hover_line`, colorOnSurfaceVariant, AT THE HOVER'S STATE-LAYER
//     OPACITY (`hover_line_percent`, 8) OVER WHATEVER STANDS UNDER ITS 4 U —
//     a tint record of the canvas's list in the waveform
//     (GuiCanvasSink::blended_rect at that percent), A LAYER OF THE LANE'S
//     STAMP FOR ITS BAR (CoverageStampPass::round_box's LAYER), the two ONE
//     EQUATION, G · (1 − a) + C · a — the stamp's rounded once from doubles,
//     the GPU's by its blend unit's own steps (gl_canvas.cpp's tint arm) — so
//     over the page's ground the band in the lane and in the waveform is one
//     tone within a byte step a channel on this tablet (measured 2026-12-05,
//     the round_box LAYER's numbers), not one byte; ITS BAR THE
//     SAME LAYER ("same color as the hover stem"). So it reads as a lighter band on the ground
//     and on the dark inner band, lies under every stem, and ALL BUT
//     VANISHES ON THE LIT INK, his choice on the mock: no second tone, no
//     outline, no minimum contrast. THE EMPHASIS ORDER ON THE WAVEFORM: the
//     hover the lightest mark; the playhead's line `playhead_line` and the
//     scanner and the zoom anchor's stem, colorOnSurface ("The scanner
//     should be this brightest one. And I guess the zoom stem should also
//     be quite bright. Same color as the scanner"), the precise ones. The
//     role and the percent are canvas_tones_from_scheme's (gui_theme.h,
//     with the library's resources read for the borrowing).
//   ITS FORM: the playhead's line's — a 4-U line (waveform_line_px)
//     centered on its exact place `x` (device px from area.x), drawn wherever
//     any of its real interval lies inside the strip and cut at both edges
//     (waveform_line_span), at exact coverage, down THE CANVAS'S WHOLE
//     HEIGHT, and in the lane ITS BAR, THE PLAYHEAD'S BAR'S OWN SHAPE
//     (architect 2026-12-03, its square top at the lane's top 2026-12-06;
//     render.h's THE PLAYHEAD IS THE SLIDER'S HANDLE): the square-topped box on the line's real interval from the
//     lane's top to its foot, AT THE LINE'S EXACT PLACE — ONE
//     PLACE for both (GuiPaintHandler::hover_handle_x) — the same layer,
//     behind the flags, cut to the waveform's columns (paint_ruler_row).
//     NO FADE: the line and its bar appear, move and leave at once, as the
//     scanner does; no hold, fade or clock of the bar's own — the bar's
//     place is the line's (hover_handle_x reads hover_line_x), so every
//     edge that takes the line's place away removes the bar with it, and
//     where the line stands but is not drawn under a later line the bar
//     stands or not as ITS ORDER, below, and WHERE THE BAR STANDS, above,
//     say.
//   ITS ORDER: THE CANVAS'S LOWEST LINE, IN THE WAVEFORM AND IN THE LANE
//     (architect 2026-12-05, of the trim's stems once under it: "yes, i
//     agree, hover under trim stems to close the remaining asymmetry"):
//     the canvas list's first line, after the plate, the lead-in band's
//     tint and the trim's scrim (a switch of the audio's records before
//     it, never of a line) and under every other line — the trim's stems
//     (THE TRIM'S TWO FLAGS' THE STEMS), the playhead's line, the scanner,
//     the zoom anchor's stem — and under the sweep highlight
//     (GuiPaintHandler::build_canvas_list; paint_hover_line), so every stem
//     stands at its own tone over it. It is not drawn where a later line of
//     the same width stands on its exact x (THE COINCIDENT LINES,
//     paint_playheads' paragraph): a trim stem the stems' pass draws
//     (GuiPaintHandler::trim_stems_drawn, the one answer for both), the
//     playhead's line — the pen back over the place it just tapped — or the
//     running scanner. NOTHING YIELDS TO IT, A LAYER and the first line.
//     ITS BAR, IN THE LANE: a layer over the lane's ground, the dots and
//     digits (the same stamp pass, after them), THE LANE'S FIRST BAR: UNDER
//     THE TRIM'S STEMS' PART in the flags' strip and UNDER THE PLAYHEAD'S
//     BAR, each painted after it (paint_ruler_row), so where they overlap
//     the stem and the playhead's bar show, and under every flag. A YIELDED
//     LINE STILL HAS ITS BAR where the running scanner stands, which has
//     none in the lane, and where a trim stem stands, whose part in the
//     lane covers the flags' strip alone: it marks the place there.
//   ITS PLACE, THE TRUTHFUL ONE, derived at the paint
//     (GuiPaintHandler::hover_line_x) from the stored gate answer, the pen's
//     real place and the picture being painted: THE FRAME THE TAP WOULD
//     LAND ON — the tap's own road (playhead_landing_at_click_x: the frame
//     under the pen's real place on the painted item basis, the live
//     domain's clamp) — back to its exact place by the playhead line's own
//     expression on the plate basis (cursor_frame_exact_x), so after the tap
//     the playhead's line stands on the very double this line stood on —
//     SAVE WHERE THE PLACEMENT'S KEEP-VISIBLE CAMERA MOVES THE PICTURE (a
//     tap in the strip's last half column away from the song's right wall:
//     the landing frame's column rounds to w, off screen to the camera,
//     displayed_frame_on_screen, and Viewport::reseat_playhead edge-aligns
//     it into the last column): the playhead lands on the same FRAME, the
//     picture moved under it, its line a fraction of a px left of where
//     this one stood on the old picture. THE LINE IS RIGHT there too: it
//     marks the frame the tap lands on, on the picture as painted.
//     Inside the song that is the pen's place to within half a frame — a
//     frame is never wider than 1/20 px (kDeepestZoomMinFramesPerPx,
//     app_state.h), so 1/40 px at most; past either end of the song (the
//     framer leaves up to 5 % of the window empty on a side) it stands
//     where the clamp puts the playhead, on the song's first or last frame.
//     WITH THE BARREL HELD, THE ANCHOR'S PLACE: the zoom's seat at the pen's
//     place (zoom_anchor_seat_at — the pen's real column clamped into the
//     waveform's [0, w − 1], the song position under it on the live
//     viewport, no frame taken and no song clamp) through the anchor stem's
//     own place (strip_anchor_stem_x), so the anchor stem replaces the line
//     in place when the zoom starts. The two places part by up to half a
//     frame's width (the tap's whole frame); past either end of the song,
//     by the whole stretch past it (the anchor stands under the pen); and
//     IN THE STRIP'S LAST COLUMN, inside the song too, by up to a device px:
//     the anchor's column is clamped into [0, w − 1]
//     (clamp_col_into_waveform, input_pointer.cpp) while the tap takes the
//     whole last column up to w (playhead_landing_at_click_x). When the
//     picture moves under a still pen (a key's zoom, a
//     landing, a plate's publication) the line stays under the pen and its
//     landing frame follows, with no event of the pen's.
//   ITS DAMAGE (canvas_sink.h's contract; the scanner's shape): the line's
//     cells as last painted and its new cells, each the hull of its span over
//     the canvas's rows (scanner_invalidate_rect through
//     Viewport::invalidate_hover_line), and ITS BAR'S box as last painted
//     in the lane and its box at the new place, each the bar's box
//     (GuiPaintHandler::lane_handle_box through
//     Viewport::invalidate_hover_handle: the bar's painted reach over its
//     lane rows, 10 x 92 device px at density 2.0) — a pen move repaints
//     those two small boxes of the lane beside the line's cells (architect
//     2026-11-21), the ruler's painter and the flag blit redrawing under
//     their clip alone (paint_ruler_row) — each only where its own place
//     changed (GuiInputHandler::set_hover_line, two compares against the
//     places last declared: the line's, and the bar's, which carries whether
//     it stands, so the barrel's Tap <-> Anchor edge at one x, and the pen
//     crossing the midline at one x, damage the bar alone — both
//     compares run at every walk, a vertical move included) — so a pen
//     resting or out of range costs the line nothing (a pen resting in
//     range presents only the display keep-alive's frames, its pointer
//     road at kDisplayKeepAliveFastStopMs, playback_lifecycle.h); while
//     the pen moves in hover range nearly every report that moves its real x moves the line (the
//     Tap place where the x crosses a frame's edge, a frame being 1/20 px
//     at most; the Anchor place with the x itself) and costs a frame at the
//     beat (the cost accepted: architect 2026-11-21, "Cost is
//     accepted"). Every edge that removes it (the leave, a contact, a veil,
//     a load, a drag gone live, the zoom's seat, the
//     pen onto a marker) damages its last painted
//     cells and its bar's the same way. THE OLD CELLS ARE AS PAINTED
//     (AppState::HoverLine's `painted_x`, written by the painter at every
//     list build; the bar's `handle_painted_x`, written by the ruler's
//     painter by the playhead bar's publishing rule), so no ghost can
//     stand: the cells erased are always the ones on the glass; and THE
//     PLACE COMPARED IS THE GLASS'S (`declared_x` and `handle_declared_x`,
//     written by those painters too), so a picture that moved under a still
//     pen invites no frame after the one that drew it — a camera move or a
//     plate's publication damaging the viewport's lanes whole from their
//     top row, the lane among them, so the bar is redrawn at its new place
//     by that very repaint (AppState::HoverLine's WHY NO GHOST); a playhead
//     that moves onto or off the place damages its own box there
//     (playhead_invalidate_rect), which holds the hover's bar's.
//     A LAYER SHOWS WHAT CHANGES UNDER IT, AND NEVER LAYS ITSELF TWICE: a
//     change under or over the line's cells or the bar's box (the plate,
//     the band, the scrim's edge, the ruler's marks under it; a trim stem,
//     the playhead's bar over it) owes and declares its own damage there as
//     it always has; the canvas's list is built whole each frame from the
//     ground up (canvas_sink.h's head), and every repaint of the bar's box
//     is a run of paint_ruler_row under that damage's clip, which lays the
//     lane's ground over the whole lane first (its THE GROUND STEP) and the
//     bar's layer once, after the dots and digits and before the trim's
//     stems' part and the playhead's bar, so the layer always stands on the
//     lane as it stands without it.
void render_hover_line(GuiCanvasSink& sink,
                       GuiRect area,
                       double  x,
                       GuiColor color,
                       int      percent);

// A TRIM FLAG'S STEM IN THE WAVEFORM (THE TRIM'S TWO FLAGS, THE STEMS;
// architect 2026-12-04): the playhead's line's form — a 4-U line at `x`'s
// exact place (device px from area.x), cut at both edges
// (waveform_line_span), the canvas's whole height — in `color`, its flag's
// fill as painted (GuiPaintHandler::paint_trim_stems).
void render_trim_stem(GuiCanvasSink& sink,
                      GuiRect area,
                      double  x,
                      GuiColor color);

// Draws the strip-drag ANCHOR STEM: a vertical line at the drag's pivot's
// exact place `x` (device px from area.x, clamped by its producer into
// [0, area.w − 1]: strip_anchor_stem_x, warp_frame_map_view.h),
// spanning the canvas's whole height, solid, in the `scanner` role — the
// tone of the stems that belong to the controls, the playhead wearing its
// own two roles (architect 2026-10-09; the palette block's
// playhead paragraph owns
// the rule).
// The anchor is
// the clamped column the strip-drag math pins each event — edge-included, so an
// edge-pinned anchor draws the stem exactly at the edge and the clamp becomes
// visible (the Ableton affordance). It paints ONE solid
// color over the waveform ink it crosses. The line is waveform_line_px()
// wide AT ITS EXACT PLACE (architect 2026-11-14): the real interval [x − t / 2, x + t / 2]
// cut at both edges, each pixel at its exact coverage (waveform_line_span;
// a clamped place always has its line inside the area).
void render_strip_anchor_stem(GuiCanvasSink& sink,
                              GuiRect area,
                              double x);

// The ONE trim bound-to-place geometry owner. Every consumer of a trim
// bound's exact place funnels here, through ONE CHAIN (trim_scrim_columns,
// app_state.cpp): THE TRIM'S SCRIM (paint_trim_scrim, architect 2026-12-03)
// and the TRIM sweep's highlight (sweep_highlight_columns), so the two stand
// on one pair of places edge for edge.
//
// PURE: all basis inputs are parameters — the collapse unifies the FORMULA.
// The chain calls with the DISPLAYED basis from item_viewport_basis
// (vp_start_frame/vp_end_frame/lattice_origin/area_w — the promoted mirror
// of the committed fp_vp span, its lattice + effective width; the place
// displayed_x_at's, on that lattice's own index) and `displayed_ms` mapped
// through displayed_or_live_target_map by displayed_trim_ms (the
// event-synchronized geometry doctrine: ON SCREEN IS AS PAINTED, so the
// scrim's edges stand on the frames the flags and the plate were laid out
// on, save the one seam trim_scrim_columns' declaration names, a promote
// deferred under the displayed-basis freeze). (The LIVE viewport would split the edges from the picture during an
// async plate-publish window; the promoted mirror closes that window.)
//
// The place's denominator is the PAINTERS' q, given back by the span
// (vp_end - vp_start) over wave_w (recovered_painter_spp,
// warp_frame_map_view.h) — the sixteenth-frame q exactly — NOT
// current_samples_per_pixel. The two are identical at whole zoom levels and
// differ by under a thirty-second of a frame per column at a fractional zoom
// rest; reading the painters' q puts the scrim's edges on the plate's own
// columns.
//
// THE BOUND'S EXACT PLACE IS THE WHOLE ANSWER (architect 2026-11-14; no
// column rides beside it, the no-grid rule): `x` is displayed_x_at on the
// caller's basis, device px from the waveform's first column, unclamped —
// an offscreen bound keeps its own place past the edge (architect
// 2026-10-05, "it slides off the edge, clipped, like any other content"),
// and trim_span_columns cuts the span to the strip.
struct TrimBoundColumn {
    double ms;  // displayed-domain position (already mapped)
    double x;   // the bound's exact place, unclamped
};
TrimBoundColumn trim_bound_column(double displayed_ms,
                                  long long vp_start, long long vp_end,
                                  long long lattice_origin, int wave_w);

// THE SPAN'S COLUMNS ON SCREEN [lo, hi], REAL (waveform-relative device
// px, EMPTY when hi <= lo; architect 2026-11-14): from the begin
// bound's exact place through the end bound's exact place plus one px —
// the begin column through the end column inclusive, in reals: [max(xb, 0),
// min(xe + 1, wave_w)], xb and xe the bounds' `x` (TrimBoundColumn) — cut to
// the effective width [0, wave_w]: THE TRIM'S SPAN ON SCREEN (THE TRIM
// REFLECTS THE WAVEFORM'S COLUMNS, architect 2026-11-03). Its one reader is
// trim_scrim_columns (app_state.h), whose two edges the scrim's inner edges
// and THE SWEEP HIGHLIGHT on the TRIM former stand on (sweep_highlight_columns;
// architect 2026-11-12). Bounds on whole places answer the whole columns the
// bounds' columns give.
struct TrimSpanColumns {
    double lo = 0.0;  // the span's left edge
    double hi = 0.0;  // its right edge (empty when hi <= lo)
};
TrimSpanColumns trim_span_columns(const TrimBoundColumn& begin,
                                  const TrimBoundColumn& end, int wave_w);

// Forward-translate a per-marker effective position (a source-frame
// double) to the paint-sample position used by the stem, flag, and
// hit-rect loops. In target view (warp_frame_map
// non-null/non-empty) the source-frame is rounded with banker's
// nearbyint and looked up through map_source_to_target, and that lookup
// is itself rounded with nearbyint; in source view (null/empty
// warp_frame_map) the result is the frame double rounded with nearbyint.
// Both branches return the same integer displayed frame the playhead
// cursor stores (the active-domain translators apply the same
// nearbyint), so the flag, hit rect, and playhead share a column
// in every view — save the cursor's live-domain clamp, the cursor's
// alone, so at a mapped piece's last target frame a mark can paint one
// frame past the cursor's last place. ONE EXPRESSION FOR THE PAINT AND THE
// FLAG UNDER THE PLAYHEAD: the
// flag painters (iterate_visible_flags_impl, render.cpp) and the predicate
// that finds a flag under the playhead (playhead_flags, app_state.cpp) both
// read it, on the same displayed map. Painting from the fractional map_source_to_target value
// placed the flag one pixel off the playhead whenever rounding the
// target frame crossed a pixel-column boundary. Callers that need an
// integer sample-frame for trim or viewport arithmetic apply their own
// nearbyint to the returned double; rounding an already-integer-valued
// double is a no-op.
inline double frame_to_paint_sample(
    double eff_frame,
    const std::vector<WarpFrameMapSegment>* warp_frame_map) {
    if (warp_frame_map && !warp_frame_map->empty()) {
        const size_t src_frame = static_cast<size_t>(
            std::nearbyint(eff_frame));
        return std::nearbyint(map_source_to_target(src_frame, *warp_frame_map));
    }
    return std::nearbyint(eff_frame);
}

// The source-frame -> displayed-domain mapping of the trim's bounds: a
// bound's image ROUNDED TO A WHOLE DISPLAYED FRAME. In a mapped view the
// forward map (map_source_to_target) keeps the whole source frame's image
// fractional, and this rounds it ONCE, nearbyint; the identity (null/empty
// map) path returns the frame as-is. Byte-identical to render.cpp's
// frame_to_paint_sample (above) for every reachable (non-negative) trim
// bound, whose first rounding, of the source frame, is a no-op on a whole
// frame. A negative frame is guarded to 0 (unreachable — past-EOF is
// load-fatal and bounds are never negative). `map` is null in source view (identity) and the item
// pixels' own map (displayed_or_live_target_map) in target view.
// ONE CALLER, the chain both trim pictures read (trim_scrim_columns,
// app_state.cpp).
double displayed_trim_ms(int64_t frame,
                         const std::vector<WarpFrameMapSegment>* map);

// The top-strip lane the cues occupy, exactly as the lane accessor reports
// it: `marker_lane` = top_marker_row_area, whose bottom edge is flush with the
// waveform top. The accessor delegates to strip_row_rect, the single
// strip-geometry owner, and takes AppState — which this module does not see, so
// the caller resolves it and passes it in. That is the point of the parameter:
// the cues and their hit rects land on the SAME rows the empty-lane press
// gate and every other lane consumer read, whatever the strip's lane heights
// are. Kept as a struct rather than a bare GuiRect so the call sites
// that thread it through keep naming what they are threading.
// `columns_x` is THE WAVEFORM'S FIRST COLUMN in the surface's x
// (waveform_area's x, 0: the canvas stands edge to edge, 2026-11-19) —
// the origin the cues' columns are counted from and the
// clip's left edge (clip_to_waveform_columns).
struct FlagLaneRects {
    GuiRect marker_lane;
    int     columns_x = 0;
};

// THE PLAYHEAD'S STEM RECORD, as the flag painter publishes it (architect
// 2026-12-03: "the only stems ever on screen should be 1 playhead stem (or
// focused marker with stem), the scanner, zoom and hover stems"): the
// SELECTED flag, live or a diff item, enabled or disabled, that rests under
// the playhead (app_state.h's playhead_rests_on_flag; CueLaneHover::
// is_playhead) — the markers' one stem; the trim's flags carry their own
// always (THE TRIM'S TWO FLAGS' THE STEMS) — ITS KEY (CueKey) AND ITS TONES, its fill, hovered, pressed
// and dragged fills — the last such flag the pass laid out, the one painted
// on top where a coincident stack shares the place; none where the
// playhead rests on no selected flag. THE PLAYHEAD'S LINE DOWN THE WAVEFORM
// IS THAT FLAG'S STEM AND WEARS ITS FILL AS PAINTED (architect 2026-12-03:
// "Markers should always have the same color stem as their head";
// GuiPaintHandler::paint_playheads, stem_tone_word): the pressed or dragged
// fill while its flag is painted held (cue_pass_painted_hold), else the mix
// of the fill and the hovered fill by the weight its flag is painted at
// (cue_pass_painted_hover), so the line and the flag stay one color through
// a fade and a press. The line stands at the playhead's own place; the
// record carries no place. The flag PAINTERS are the only producers — the
// two live columns', and the `h` view's diff lane, which replaces them
// wholesale while the mode stands. An UNSELECTED flag gives no record, the
// playhead on it or not, nor does a selected one the playhead is not on;
// the disabled axis never decides it, nor does an `h` item's look (the
// ruling at render_history_diff_flags). The stem is pointer-inert, so the
// record is paint-only.
struct MarkerStem {
    CueKey   key;
    GuiColor fill;
    GuiColor hover_fill;
    GuiColor pressed_fill;
    GuiColor dragged_fill;
};

// THE TRIM'S TWO FLAGS — THE PICTURE'S ONE STATEMENT (architect 2026-12-03:
// "trim needs a way that, with scissors lit, user can grab one endcap only
// and move it"; with the scrim kept, "having both scrim and flags would be
// handy"; "the flags are just a 'begin' and 'end' flag, possibly on the
// ruler, and they can be dragged like any other flag. they cannot be
// disabled or removed"; "they can obscure ruler - that is fine"; the
// behavior at AppState::trim_flag_selected). A BORROWING, the markers' own
// (A MARKER IS A FLAG above: Material's slider's value label made a flag),
// in THE RULER'S STRIP:
//   TWO FLAGS, "Begin" and "End", ALWAYS BOTH wherever they stand
//     (GuiPaintHandler::trim_flags_now: the trim standing in the view,
//     trim_stands_in_view — target view —, audio and no load, on the main
//     page and in the history view alike, wherever the scrim shows,
//     architect 2026-12-04: "the scrim looks odd withouth e flags"), the
//     full window included (Begin on the song's first frame, End on its
//     last): never disabled, never removed, never hidden by a zoom. IN THE
//     HISTORY VIEW THEY ARE TAPPED, NEVER DRAGGED (the view editing nothing
//     of the live piece; AppState::trim_flag_selected's IN THE HISTORY
//     VIEW), and the view's lane motions (its entry and exit, a walk step,
//     a switch of walk or reading: ask_flag_lane) are the marker lane's
//     alone, so the two flags stand still through them as through the
//     Warp / Phase Reset switch.
//   THE BOX: one round box over the ruler's strip's rows whole (20 U,
//     kRulerU), its bottom on the strip's foot. EACH IS A MARKER'S FLAG AS
//     IT STANDS, BEGIN AND END ALIKE (architect 2026-12-05: "i think the end
//     flag should point to the right - otherwise it's the only left pointing
//     flag in the whole app") — its LEFT edge its place less half the stem
//     (flag_left_of_mark_px), its bottom-left corner square on the place, the
//     box running right. So Begin's box stands inside the trim and End's past
//     it, over the lane above the scrimmed audio; at the song's end, the view
//     at the wall, End's box is cut at the canvas's columns as any flag's is
//     (his word of the same day: "eof not a concern - nothing happens there.
//     i prefer the always-right rule").
//   THE PLACE: EACH FLAG STANDS ON ITS BOUND'S FRAME, as a marker's flag
//     stands on its frame (architect 2026-12-03, planner's ruling): Begin on
//     the place of the trim's first frame, End on the place of the frame its
//     tap lands the playhead on, the trim's last (trim_flag_landing_frame),
//     so each square corner, its stem, the bar's part in the flags' strip
//     and the playhead's line stand flush at every zoom. THE TRIM HOLDS BOTH
//     FRAMES, so the scrim begins after End's: its right inner edge
//     (trim_scrim_columns) stands right of End's corner by that frame's
//     width and the px trim_span_columns adds — unseen at working zooms, a
//     frame's width at the deepest, and truthful there; Begin's corner, its
//     stem and the scrim's left inner edge are one x.
//   THE FLAG, ITS STEM AND THE SCRIM'S EDGE ARE ONE THING AND MOVE AS ONE
//     (architect 2026-12-04: "the edges should always be fixed to the
//     flags, the stem ... So they should sweep as well. They're the only
//     markers that are automatically placed ... they would slide"; "for
//     markers, sliding only happens for trim ... Trim doesn't obey next and
//     previous, but it does have start and end"): the flags stand on THE
//     SHOWN PAIR (trim_shown_pair, trim_flag_places, app_state.h: the scrim's
//     edges as AppState::trim_scrim's springs hold them, each place its rest
//     place moved by what its shown bound stands from the stored one), so at
//     a preset's apply, a sweep's lift, Reset Trim and the crossed reset,
//     flag, stem and edge slide together on the theme's default spatial
//     spring, its overshoot included; under a trim flag's drag the dragged
//     edge lands at once at every frame (the hand's), the three one thing;
//     during a sweep the flags hold with the edges and slide at the lift;
//     what seats the pair at once (a tab switch, a view switch, an open, a
//     load) seats the flags with it. A SPRING'S OVERSHOOT may carry a flag
//     past the song's wall or past the other flag for a few frames: the
//     places stay unclamped and the layout lays them as they fall — past a
//     wall a flag stands where its arithmetic puts it, cut at the canvas's
//     columns; crossed, the two are laid in place order as any two flags
//     are, with no arm of their own (THE CROWDING below): End, the left one
//     then, ends its box short of Begin's and Begin's runs whole — the
//     smaller truthful picture for a few frames, no assert and no clamp of
//     the stored springs. THE PRESS IS THE FLAG AS
//     PAINTED (AppState::trim_flag_hits follow this layout): a tap on a
//     flag in flight selects it and lands the playhead on its bound AS
//     STORED, the slide's end (run_trim_flag_press); a drag begun on it
//     takes the grab's offset from its place as painted, and its first
//     motion writes the frame under that place, so the edge lands under the
//     hand at once.
//   THE STEMS (architect 2026-12-04: "begin/end shoudl have stems always,
//     like the scanner and zoom stem always have one (though theyre not
//     always onscreens)"; "the scrim looks odd without a boundary"; the
//     full-page mocks approved, "I approve the mocks. 47 and 48."): EACH
//     TRIM FLAG CARRIES A STEM ALWAYS, wherever the flags stand — THE ONE
//     EXCEPTION TO THE MARKERS' ONE STEM ON SCREEN (A MARKER IS A FLAG
//     above): a 4-U line (waveform_line_px) centered on the flag's place,
//     from the flag's foot down the flags' strip and the whole waveform, as
//     the playhead's line runs, IN ITS FLAG'S FILL AS PAINTED (the laid
//     flag's word: its look, selected or not, mixed toward its hovered fill
//     by its hover's weight, or its pressed or dragged fill while held —
//     the marker's stem's rule, MarkerStem). IN THE FLAGS' STRIP it stands
//     over the hover's bar, behind every marker's flag and under the
//     playhead's bar (paint_ruler_row, between the two bars, the flag blit
//     over all); IN THE WAVEFORM it is a line of the canvas's list after
//     the first pass, so the scrim does not dim it, over the hover line and
//     under the playhead's line and the scanner
//     (GuiPaintHandler::paint_trim_stems). THE HOVER IS THE CANVAS'S LOWEST
//     LINE (architect 2026-12-05; render_hover_line, ITS ORDER), so the
//     stem stands at its own tone over it, as every stem does.
//     THE STEM IS THE EDGE'S MARK OVER SILENCE: the scrim dims the audio
//     alone, the ground undimmed on both sides of its edge (architect
//     2026-12-04, paint_trim_scrim), so the edge shows across the bars
//     alone, and where no bar stands the stem is what marks it.
//     WHERE THE PLAYHEAD'S LINE STANDS ON IT (trim_flag_playhead_rests: the
//     flag's edge at rest and the playhead on its landing frame) the line
//     is the selected flag's stem in its fill, one line, or stands over the
//     unselected one's in its own tone, and the flag's own stem is not
//     drawn; the other flag keeps its own. The running scanner, solid,
//     hides one on its exact x, and a stem drawn on the hover line's exact
//     x hides that line, which yields to it (THE COINCIDENT LINES,
//     paint_playheads' paragraph; GuiPaintHandler::trim_stems_drawn, the
//     one answer for the stems' pass and the hover's yield) — its bar in
//     the lane stays, under the stem's part (architect 2026-12-05).
//     THE TWO STEMS ON ONE EXACT PLACE ARE ONE LINE (a one-frame trim, End
//     dragged to its partner wall, stands both flags on one displayed
//     frame): by THE COINCIDENT LINES' rule the earlier yields to the later,
//     so Begin's stem is not drawn where End's IS drawn on its exact place,
//     and End's is drawn itself — End the later in both painters, as its
//     box is painted over Begin's (THE CROWDING below); where End's is not
//     drawn (the playhead's line on it, off the columns) Begin's stands as
//     its own rules give it. ONE BODY FOR THE TWO PAINTERS:
//     yield_coincident_trim_stems (paint_handler.cpp), read by
//     paint_ruler_row's flags' strip and trim_stems_drawn's waveform.
//   THE LABEL: the word in the markers' role (GuiFace::Label, Label Medium),
//     kFlagPadU inside each end, the face's line box centered in the 20 U
//     (trim_flag_baseline_px), through the one shaping chokepoint.
//   THE CORNERS: the markers' table (round at rest, the selected shape
//     selected, the pressed shape held; flag_state_corner's values), each
//     held to what the 20 U box carries by the round box's own rule
//     (round_box_radii_held: half its shorter side, 10 U), so rest and
//     selected both stand at 10 U and the pressed shape at 8 U. THEY MORPH
//     AS THE MARKERS' DO (architect 2026-12-04, his rule for motion, the
//     planner's reading by symmetry; Sliders, read: "The handle changes
//     shape to indicate when it's pressed"; Shape morph, read: "Shape
//     morphing uses the expressive motion scheme by default", and the
//     theme's scheme the Standard one by his word of 2026-12-04,
//     apk/res/values/hover.xml's Base.Theme.Warptempo): on the
//     theme's fast spatial spring, a record of FlagCornerMorphs keyed
//     trim_flag_key, started at a press and a lift (rest and selection are
//     one shape, so a selection alone starts none), their tones switching
//     at once (GuiPaintHandler::seat_trim_flag_corners, the rule's seat).
//     A MOVING FRAME declares the flag's box in the ruler's strip and its
//     stem's column (damage_trim_flags), for the fast spring's time; nothing
//     on the GPU's road; at rest nothing.
//   THE CROWDING IS THE MARKERS' OWN (A MARKER IS A FLAG above, THE
//     CROWDING; lay_flags' arithmetic, render.cpp), no rule of the pair's
//     own: the two are two flags in place order, and THE LEFT ONE ENDS
//     kFlagCrowdGapU SHORT OF THE RIGHT ONE'S LEFT EDGE where its full box
//     would reach past that, never narrower than the stub (kFlagStubU), its
//     two right corners then the connected group's inner corner
//     (kFlagCutCornerU), held to its look's radius (flag_radii), and its
//     label cut by the markers' one rule (lay_flag_label); THE RIGHT ONE RUNS
//     WHOLE, no wall past it, the strip's clip cutting it at the canvas's
//     columns. Begin is the left one but where a spring's overshoot crosses
//     the pair (above). ON ONE PLACE, END IS "THE NEXT": Begin is the stub
//     and End stands whole over it, as a coincident marker pair's second
//     member over its first — the paint order's tie-break, END PAINTED OVER
//     BEGIN wherever the two meet (paint_trim_flags, slot order), the press
//     answering End first (trim_flag_at), A DELIBERATE ASYMMETRY of the two
//     ends recorded here: crossed, End, the left one then, stays on top
//     where its stub reaches into Begin's box (places under the stub's
//     width apart), where two markers would put the right one on top.
//   THE LOOKS ARE THE MARKERS' (resolve_flag_face's live rows: unselected
//     enabled, selected; never the disabled look), the state layers too:
//     the hover's weight as its face stores it (AppState::FaceFades, under
//     the canvas's hover gate), the pressed and the dragged fills while a
//     contact holds it.
//   PAINTED BY THE LANE'S CPU ROAD in the ruler's pass (paint_ruler_row),
//     OVER the ruler's numbers and dots and over the playhead's bar — the bar
//     stands behind every flag — under the marker flags' blit, which stands
//     in its own strip, so the two kinds never share a row.
// ONE LAYOUT, FIVE READERS: the ruler's pass paints it with the stems' part
// in the flags' strip and publishes its boxes for the press
// (AppState::trim_flag_hits), the stems' pass draws their lines down the
// waveform (paint_trim_stems), the hover line yields to a stem drawn on its
// exact x (paint_hover_line; both through trim_stems_drawn), the playhead's
// line takes a selected one's fill as painted (paint_playheads), and the
// damage comparator compares it
// (GuiPaintHandler::damage_trim_flags: each changed flag's box and stem), so
// the picture, its hit and its damage cannot fork. ITS COST: a resting
// frame draws the two stems as two more line records of the GPU's list (8
// device px wide each, no layer, nothing in the first pass) and nothing
// else; a sliding frame is the scrim's (AppState::trim_scrim: its tick
// damages the rows from the surface's first down the waveform, the lane
// among them, so the frame repaints the lane as a pan's frame does).
struct TrimFlagState {
    bool     selected = false;
    double   hover    = 0.0;
    FlagHold hold     = FlagHold::None;
    // THE RADIUS ITS ROUND CORNERS ARE PAINTED AT WHILE A MORPH RUNS
    // (FlagCornerMorphs, keyed trim_flag_key; GuiPaintHandler::
    // seat_trim_flag_corners), device px; negative where none runs, the
    // state's radius then (trim_flag_state_corner).
    double   corner   = -1.0;
};
struct TrimFlagLaid {
    bool          stands = false;
    double        place  = 0.0;   // window x, the bound's exact place: its stem's center
                                  // (the square corner stands at box_x0, half the stem left)
    double        box_x0 = 0.0;
    double        box_x1 = 0.0;
    RoundBoxRadii radii{};        // as painted, held to the box
    bool          cut    = false;
    // THE RADIUS ITS ROUND CORNERS WERE LAID AT, held to the strip's half
    // height (the box's own hold): what a morph starts from.
    double        corner = 0.0;
    // THE FILL AS PAINTED: `tone_b` at `tone_t` over `tone_a` (a held flag's
    // pressed or dragged fill, t 0), and its one word (stamp_tone_word), the
    // playhead's line's tone where this flag is its stem.
    GuiColor      tone_a{0.0, 0.0, 0.0};
    GuiColor      tone_b{0.0, 0.0, 0.0};
    double        tone_t = 0.0;
    uint32_t      tone_word = 0;
    GuiColor      ink{0.0, 0.0, 0.0};
    // THE LABEL'S SHOWN PART (lay_flag_label's answer).
    std::size_t   shown_glyphs = 0;
    bool          ellipsized   = false;
    double        shown_w      = 0.0;
    double        pen          = 0.0;
};
struct TrimFlagsLayout {
    std::array<TrimFlagLaid, 2> flag{};   // [0] Begin, [1] End
};
// A TRIM FLAG'S STATE'S RADIUS (the markers' table's values,
// flag_state_corner's: the pressed shape while held, else the selected
// shape where selected, else round), HELD TO HALF ITS STRIP'S HEIGHT `h` as
// its round box holds it — so rest and selected, both past the 10 U the 20 U
// strip allows, are one shape, and only a press and its lift morph (the
// trim's two flags' corners, render.h's THE TRIM'S TWO FLAGS).
inline double trim_flag_state_corner(const TrimFlagState& s, double h) {
    const double look =
        s.hold != FlagHold::None ? static_cast<double>(flag_pressed_corner_px())
        : s.selected ? static_cast<double>(flag_selected_corner_px())
                     : static_cast<double>(marker_lane_h_px()) / 2.0;
    return std::min(look, h / 2.0);
}
// The words, names in Title Case (architect 2026-12-03: "a 'begin' and
// 'end' flag").
inline constexpr std::string_view kTrimFlagBeginLabel = "Begin";
inline constexpr std::string_view kTrimFlagEndLabel   = "End";
// THE LABEL'S BASELINE under the ruler's strip's top, by the line-box rule
// (line_box_baseline): the Label face's line box centered in the 20 U.
inline double trim_flag_baseline_px() {
    return line_box_baseline(gui_font(GuiFace::Label), 0.0,
                             static_cast<int>(kRulerU));
}
// THE LAYOUT (the rule above): `begin_place` and `end_place` the two places
// in window x, `strip` the ruler's strip, `state` each flag's look.
TrimFlagsLayout lay_trim_flags(double begin_place, double end_place,
                               const GuiRect& strip,
                               const std::array<TrimFlagState, 2>& state);
// THE PAINT: both laid flags, Begin then End, their boxes in one coverage
// stamp pass then their labels, under a clip of the strip's rows over the
// canvas's columns [x0, x0 + w).
void paint_trim_flags(cairo_t* cr, const TrimFlagsLayout& layout,
                      const GuiRect& strip, int x0, int w);
// WHETHER TWO LAID FLAGS PAINT ALIKE — every field the paint reads but the
// mix's terms, which its word stands for — the damage comparator's test.
bool trim_flags_paint_alike(const TrimFlagLaid& a, const TrimFlagLaid& b);

// Draws the marker lane's FLAGS in `top_strip_area` for the visible markers
// (architect 2026-12-03, a marker is a flag; the look, the states and the
// crowding at the palette block's marker-lane paragraph, every length
// render.h's A MARKER IS A FLAG): each marker's FLAG over the flags'
// strip's rows, its left edge the marker's exact place less half the stem,
// and inside it its LABEL — the payload label (the warp payload's scale
// truncation at kMarkerFlagScaleGlyphs above) and, where they paint, its
// two bound cells as further segments — in the label face
// (gui_font(GuiFace::Label)); every run carries its font, so `cr`'s font
// state is not touched.
//
// `iteration_on` PAINTS THE TWO BOUND CELLS (architect 2026-09-04; the
// phase-reset painter below carries the same parameter for its own hop
// bracket, and THE CALLER PASSES THE COLUMN'S OWN VERDICT —
// iteration_column_lit, app_state.h): while the mode is lit here, every
// marker the sweep reads (iter_popup_eligible_marker, warpmarkers.h — so a
// disabled owner, which carries no bracket at all, paints no cells) extends
// its label with the LOWER bound then the UPPER, each a segment the segment
// gap past the one before it, carrying the bound in its signed two-decimal
// form (format_iter_bound_cell). The sign is a cell's whole syntax: a
// payload never carries one and a cell always does. A TIE FOLLOWER'S CELLS
// are inert, in their look's inert ink (architect 2026-09-19: they show the
// leader's numbers and are not this marker's to author).
//
// `selected_set` GIVES THE SELECTED LOOK (architect 2026-11-05;
// resolve_flag_face's table): every selected marker, enabled or disabled
// (2026-11-11), wears the selected shape — its tones the primary's where
// enabled, the primary container's where disabled (2026-12-04) — and the
// one under the playhead
// publishes the stem record (MarkerStem).
//
// THE PAINTER PUBLISHES ITS GEOMETRY. `out_hit_rects` receives one rect per
// painted flag, left to right (the hit walk follows the paint order, read
// backwards — the right one on top; topmost_flag_rect, app_state.cpp), and
// `out_stem` the stem record of the SELECTED flag, enabled or disabled,
// under the playhead (`hover`'s `playhead`), or none. A derived width cannot
// be recomputed without shaping, so the pixels' own pass is the single
// owner of both. Either pointer may be null.
//
// `warp_frame_map`: the displayed-axis translation the painters share (the live
// map in target view). `waveform_width` is the EFFECTIVE waveform width
// (waveform_area.w), the column-mapping denominator, so a flag lands on the
// place the playhead's line stands on at every window width.
void render_flags(cairo_t* cr,
                  GuiRect top_strip_area,
                  FlagLaneRects lanes,
                  int waveform_width,
                  const std::vector<GuiWarpMarker>& markers,
                  long long viewport_start_sample,
                  long long viewport_end_sample,
                  long long viewport_lattice_origin,
                  int sample_rate,
                  const std::set<int>& selected_set,
                  const std::set<int>& red_set,
                  bool iteration_on,
                  std::vector<FlagHitRect>* out_hit_rects = nullptr,
                  std::optional<MarkerStem>* out_stem = nullptr,
                  const std::vector<WarpFrameMapSegment>* warp_frame_map = nullptr,
                  const DragOverlay* drag_overlay = nullptr,
                  const CueLaneHover& hover = CueLaneHover{});

// The phase-reset column's cues: the identical cue, the identical class ladder
// and the identical publication contract render_flags documents above. Their
// LABEL is the display-only kPhaseResetLaneToken (a phase reset authors no
// payload). `iteration_on` PAINTS THIS COLUMN'S TWO BOUND CELLS
// (2026-09-09: grid iterations on both columns) — and it is this
// column's own verdict, true only while the lamp was lit HERE: every reset the
// sweep reads (phase_reset_iter_eligible_marker, phaseresetmarkers.h — so a
// disabled reset, which carries no bracket at all, paints no cells) extends its
// label with the LOWER
// bound then the UPPER, each a segment as the warp column's are, carrying the
// bound as a SIGNED WHOLE HOP of the analysis lattice
// (format_phase_iter_bound_cell). The sign is the whole syntax here as it is
// on the warp column, and the ABSENT DECIMALS are what tell a hop cell from a
// cent cell. The selection gives the selected look as there. NO RESET IS
// STRUCK, so it takes no strike set (architect 2026-11-17: "phase resets
// should get no strike b/c they effectively collapse to 1 in the engine
// already"; anything goes on this column).
void render_phase_reset_flags(cairo_t* cr,
                            GuiRect top_strip_area,
                            FlagLaneRects lanes,
                            int waveform_width,
                            const std::vector<GuiPhaseResetMarker>& phase_resets,
                            long long viewport_start_sample,
                            long long viewport_end_sample,
                            long long viewport_lattice_origin,
                            int sample_rate,
                            const std::set<int>& selected_set,
                            bool iteration_on,
                            std::vector<FlagHitRect>* out_hit_rects = nullptr,
                            std::optional<MarkerStem>* out_stem = nullptr,
                            const std::vector<WarpFrameMapSegment>* warp_frame_map = nullptr,
                            const DragOverlay* drag_overlay = nullptr,
                            const CueLaneHover& hover = CueLaneHover{});

// ONE PREPARED DIFF FLAG — ONE ITEM — for the `h` history mode's lane, in the
// ORDER it is painted and published. The caller (maybe_rebuild_flag_cache)
// resolves the commit's delta into these; this file only paints what it is
// handed, so the diff model's types never reach the renderer.
//
// ONE ITEM, ONE CUE, ONE FRAME (architect 2026-11-11: "the purpose of the
// history coalesce was to prevent a small move from creating two entries in
// history, the later of which obscure the former — we have essentially recreated the same situation"):
// THREE KINDS, read off the two bools — REMOVED ONLY (the older side had the
// line, the newer dropped it), ADDED ONLY (the newer side has it, the older
// did not), and CHANGED (both: a marker changed in place at one frame, its
// payload edited or its disable bit toggled, GuiHistoryWarpChange). A MOVED
// marker is two items, a removed one at its old frame and an added one at
// its new; each is selected, walked, landed on and reverted on its own.
//
// THE FRAME FIELD IS NAMED time_frame ON PURPOSE: it is what the shared column
// mapper iterate_visible_flags_impl reads off a marker, so a diff flag rides the
// EXACT expression a live marker rides — same map, same viewport, same width,
// same nearbyint — rather than a second spelling of it. It is the item's one
// frame, both halves' on a changed item, and what the revert addresses (the
// now row and the then line both at it) and the landing lands on
// (history_diff_flag_landing_domain_frame, app_state.h).
//
// THE LABEL TEXT OF A SIDE, ONE OWNER (history_diff_label, paint_handler.h;
// architect 2026-11-11: "Disabled is supposed to be shown by a hash mark.
// In the history"): the line's flag text — a warp line's payload
// token past the '|', VERBATIM, a phase reset's display token — WITH THE
// DISABLE BYTE `#` LEADING where that side's line is disabled, the file's own
// spelling. `then_label` is meaningful exactly when `removed` is set and
// `now_label` when `added` is; the lane paints them, history_diff_label the
// one composition.
//
// THE REVERT'S VALUE TRAVELS BESIDE THE LABEL, never parsed back out of it:
// `then_text` is the removed WARP line's payload token past the '|',
// verbatim and WITHOUT the '#', and `then_disabled` that line's local '#'
// byte; the act reconstitutes the sidecar LINE from the frame, the bit and
// this token and hands it to the frozen parser, so the value travels as
// text the loader itself judges and no second grammar is written anywhere
// (GuiInputHandler::run_history_revert). `then_text` is empty on the phase
// column, whose line is frame plus the bit (the revert's phase arm reads
// `then_disabled` alone).
//
// THE LANE'S LOOK IS THE HISTORY'S OWN (architect 2026-11-11:
// "disabled style and strike take on a different meaning in history —
// disabled means a marker was removed, and strike means a text was changed. a
// removed flag always has its text struck by definition"; the rows are
// resolve_flag_face's, render.cpp): a REMOVED item wears the disabled style
// with its label struck, an ADDED or CHANGED item the enabled style — "the
// diff should show as enabled" — whatever its lines' own disable bits, which
// the label's `#` shows. ONE CUE AN ITEM; ITS LABEL ITS SIDES' TEXTS
// (architect 2026-11-11: "What I should see is the label
// reference with a line through it, and then pass next to that. That's how
// it used to work"): a removed item one segment, `then_label`, struck; an
// added item one segment, `now_label`, plain; a CHANGED item TWO SEGMENTS,
// `then_label` struck first and `now_label` plain beside it — always both,
// a disable toggle alone reading `1.05` struck beside `#1.05`.
//
// EACH HALF NAMES ITS OWN ROW (2026-09-16): `then_ordinal`
// is the removed line's row within its frame's run on the then side,
// `now_ordinal` the added line's on the now side — each meaningful exactly
// when its half's bool is set, both copied off the delta entry the text is
// taken from (the contract is at GuiHistoryWarpEntry::ordinal,
// history_diff.h). IDENTITY IS DATA, NOT A FACE: the painter reads neither,
// and the revert is their one reader — it deletes the exact now-side row and
// re-seats the then line at its then-side ordinal, so a flag on the second of
// two coincident rows reverts that row and not the run's first.
//
// THE DISABLE BITS reach the picture through the labels' `#` alone; the
// flag's look reads none. NO COINCIDENT CLASS TRAVELS HERE either (recorded
// 2026-09-02): the live lane's red-set strike is a verdict over the whole
// resolved store, and a diff line has no store around it to resolve against.
struct HistoryDiffFlag {
    int64_t     time_frame = 0;       // the item's one frame
    bool        removed    = false;   // the older side had this line
    bool        added      = false;   // the newer side has this line
    std::string then_label;           // the removed line's label text
    std::string now_label;            // the added line's label text
    std::string then_text;            // the removed warp token (the revert's)
    int         then_ordinal = 0;     // the removed half's row within its run
    int         now_ordinal  = 0;     // the added half's row within its run
    bool        then_disabled = false;   // the removed line's '#' (the revert's)
};

// THE HISTORY MODE'S MARKER LANE. Replaces render_flags / render_phase_reset_-
// flags wholesale while the mode stands: no live marker paints, and this pass
// becomes the producer of the same two stashes they produce (out_hit_rects with
// `marker_index` carrying the INDEX INTO `flags`, out_stem keyed in this
// view's listing), so
// hit_test_flag keeps working unchanged and answers a diff-flag index.
//
// THE ANATOMY IS THE LIVE FLAG'S (the palette block's marker-lane
// paragraph): every item ONE FLAG at its one frame, its label in the label
// face, in THE HISTORY'S LOOKS (HistoryDiffFlag's paragraph above;
// resolve_flag_face's Removed / Added / Changed rows): a REMOVED item the
// disabled look (selected, the selected disabled look, architect
// 2026-12-06), its one segment STRUCK; an ADDED item the plain look, its
// one segment plain; a CHANGED item the plain look, TWO SEGMENTS IN ONE
// FLAG — the older side's label struck, then the newer side's plain, the
// segment gap between them (the live lane's measure, flag_label_advance;
// architect 2026-11-11). THE LABEL IS THE SIDE'S TEXT, its `#` where the
// line is disabled, no sign ("we could also remove the brackets plus minus,
// because that becomes redundant at that point. And those are always hard
// to see anyways at the font size. A strike through is easier to see",
// 2026-10-26; history_diff_label, paint_handler.h).
// EVERY LABEL IS COMPOSED WHOLE, SIZED BY ITS OWN SHAPED TEXT (the cull
// bound follows the commit's own widest text; the reasoning is at the paint
// site), and the crowding alone shortens it (lay_flags). A changed item's
// two segments publish no cell boundary (no bracket lives in a commit): its
// hit rect spans both, and hit_test_flag_cell answers Payload over the
// whole of it.
//
// `focus_index` is the mode's OWN focus (at most one flag, -1 for none)
// and `selected` the mode's OWN
// multi-selection (ordinals into the same list, 2026-08-05). The focus or
// membership SELECTS the item — the focus is the selection's singleton when
// the set is empty, and the revert act reads them the same way — and a
// selected item takes the selected shape, and under the playhead gives the
// stem record, the live lane's rule (resolve_flag_face's table: every
// selected flag, whatever its look; architect 2026-11-11: no history-only
// stem; 2026-12-03, one stem on screen, the playhead's line). NO RING: nothing on the canvas joins two items.
// NO CELLS AND NO ADDRESSED CELL ON THIS LANE: a bracket is session-only and
// in no commit, so a diff flag carries no bound cells, and the view's focus is
// its own diff-flag cycle's with nothing for AppState::addressed_cell to
// address.
void render_history_diff_flags(cairo_t* cr,
                               GuiRect top_strip_area,
                               FlagLaneRects lanes,
                               int waveform_width,
                               const std::vector<HistoryDiffFlag>& flags,
                               long long viewport_start_sample,
                               long long viewport_end_sample,
                               long long viewport_lattice_origin,
                               int focus_index,
                               const std::set<int>& selected,
                               std::vector<FlagHitRect>* out_hit_rects,
                               std::optional<MarkerStem>* out_stem,
                               const std::vector<WarpFrameMapSegment>* warp_frame_map,
                               const CueLaneHover& hover = CueLaneHover{});

// THE CUE PASS'S OWN CHANGE (architect 2026-11-16, the beats: a rebuild of
// the flag cache damages what it changed and nothing else, so a marker
// drag's frame is a light one — the rule at maybe_rebuild_flag_cache's
// tail, waveform_cache.cpp). The three producers above lay their cues out
// in one kept scratch (render.cpp's CuePassScratch); these two let their one
// caller, the flag cache's rebuild, say WHICH CUES ITS SURFACE NOW SHOWS
// DIFFERENTLY from the pass before:
//   cue_pass_keep_previous — called ONCE, AHEAD OF THE REBUILD'S PASS: the
//     layout the last pass left becomes the previous one, and the present
//     one starts empty (a producer that returns before it lays anything out
//     has painted nothing, and reads so).
//   cue_pass_changed_rects — after the pass: appends to `out` one rect for
//     every flag that DIFFERS between the previous layout and the present
//     one, flags matched by marker index — a flag in one and not the other;
//     a flag whose exact place, box, radii, tones, hover weight (CueDraw's),
//     or any segment's presence, run, pen, shown part, look or strike
//     differs (EXACT x INCLUDED: the box and the label stand on it, so a
//     sub-pixel move changes their ink under whole-px rects that stand); the
//     two flags of a pair whose painted order flipped. A flag CUT OR FREED BY
//     ITS NEIGHBOR'S MOVE (lay_flags' crowding) differs in its own box.
//     THE RECT is the hull of the flag's previous and present boxes together
//     — cut to the pass's columns [lanes.columns_x, + waveform_width), over
//     the flags' strip's rows (the rows the pass's clip holds every flag
//     pixel to). A FLAG'S BOX HERE IS WHAT IT PAINTS: its laid box, or past
//     it the overshoot of its enter (FlagWidthMotions). AND EVERY EXIT'S
//     PAINTED RECORD (FlagWidthMotions), its span as the pass before painted
//     it and as this pass paints it, one rect each.
// WHY THAT IS EVERY CHANGED PIXEL OF THE PASS: a flag paints inside its own
// box alone — its fill there, its label inside its pads — and flags do not
// share pixels but where a coincident pair's first member stands a stub
// under the second (both in one box's columns), and the order the flags are
// painted in is their places' and then their indexes', so flags that did not
// differ keep their order; an exit's record, painted under them all, is
// declared whole in both passes. A pixel outside every differing flag's two
// boxes and every record's spans
// is therefore painted by the same flags, alike, in the same order. THE
// PREMISE IS THE CALLER'S: both passes laid out on one surface band, one
// basis, one scale and one palette (the rebuild compares only where its
// fingerprint's other fields stand, maybe_rebuild_flag_cache,
// waveform_cache.cpp) — the lane, the columns and every length here are
// then the same for both layouts.
void cue_pass_keep_previous();
void cue_pass_changed_rects(FlagLaneRects lanes, int waveform_width,
                            std::vector<GuiRect>& out);

// THE LANE'S HOVER BETWEEN REBUILDS (architect 2026-11-21: the
// marker's hover, a fade of about nine frames an edge, several at once on a
// glide across a dense lane; AppState::FaceFades' THE MARKER'S FACE).
// The pass's kept layout (CuePassScratch) is the surface's content, flag for
// flag, each laid out with THE HOVER WEIGHT IT WAS PAINTED AT; these read
// and repair it without a rebuild:
//   cue_pass_holds — whether the last pass laid out a flag of key `key` (a
//     flag on the lane, as the surface shows it): the faces' settle drops a
//     marker's record whose flag is no longer on the lane.
//   cue_pass_hovered_cues — how many laid-out flags the surface shows at a
//     weight other than 0, kept beside the layout (no walk): the lanes'
//     at-rest exit reads it (GuiPaintHandler::lane_cues_rest).
//   cue_pass_painted_hover and cue_pass_painted_hold — the weight and the
//     hold the flag of key `key` is painted at (0 and none where the last
//     pass laid out none): THE PLAYHEAD'S LINE'S TONE where it is that
//     flag's stem, its flag's own as painted (paint_playheads; architect
//     2026-12-03: "Markers should always have the same color stem as their
//     head").
//   cue_pass_held_cues — how many laid-out flags the surface shows held,
//     beside the lit count (the at-rest exit reads both).
//   cue_pass_hover_damage — THE COMPARE, the clock's (run on every
//     tick): every laid-out flag whose weight or hold as painted is not
//     `hover`'s now, whose corners are not its state's radius or its
//     morph's value, or whose morph runs (FlagCornerMorphs: the tick
//     invites the frame whose hook steps it) has its BOX appended to
//     `damage` — the region
//     cue_pass_sync_hover below would repaint for it, found the same way —
//     and NOTHING IS PAINTED: the flag's weight as painted stays the
//     surface's, so the damage invites the frame whose repaint, ahead of
//     it, paints the weights of that moment. THE ONE WRITE: a changed flag
//     whose box has no column on the pass's (its ink just off an edge, kept
//     in the layout by the conservative cull) has its weight as painted
//     retired to its weight now, the count kept — no pixel of the surface
//     depends on it, and no frame would come to write it
//     (cue_hover_regions, render.cpp; architect 2026-11-21).
//   cue_pass_sync_hover — THE REPAINT, the frame's (run once ahead of each
//     frame, after the owed plate rebuild): EVERY LAID-OUT FLAG WHOSE WEIGHT,
//     HOLD OR CORNERS AS PAINTED ARE NOT `hover`'s NOW IS REPAINTED, its
//     corners its morph's value, a morph started where its hold moved its
//     state's radius and turned where it runs (FlagCornerMorphs), INTO
//     `surface` IN
//     PLACE, and nothing else: each such flag's BOX is united with any such
//     neighbor's it meets, each union's whole columns over the strip's rows
//     are cleared, and every laid-out flag whose box meets them is painted
//     again there in the pass's own order (paint_cue_ink) under the pass's
//     clip and that region's, so THE REGION'S BYTES ARE THE ONES A WHOLE
//     REBUILD AT THOSE WEIGHTS LEAVES (a flag outside it lays no pixel
//     there: its ink stays inside its own box, the pass's own rule at
//     cue_pass_changed_rects); each repainted flag's weight as painted is
//     then its weight and its hold now. `surface` is the flag cache's, its row 0 client
//     row `origin_y` (FlagCache's head, paint_handler.h). Each region is
//     appended to `damage` in client coordinates — the strip's rows, the
//     region's whole columns cut to the pass's: the marker's own painted
//     box and nothing else of the lane. AND THE HIT CORNERS GO WITH THE
//     PAINTED ONES, ONE PUBLICATION, ONE TRUTH: `hit_rects` is the stash
//     this layout published (the staged one while it waits for its frame's
//     promote, else the promoted one; GuiPaintHandler::sync_lane_hovers),
//     and every rect in it takes its flag's corners as painted now
//     (FlagHitRect::radii, which point_on_flag_rect reads) in the same call
//     — before the frame that shows the repaint, with no input between —
//     so the box a press is tested against is the box on the glass.
//   cue_pass_hover_changed — the keys of the SELECTED flags UNDER THE
//     PLAYHEAD whose weight or hold the last of those two walks found moved,
//     so the caller damages the playhead's line where it is the stem of one
//     of them and so wears its mix (GuiPaintHandler::sync_lane_hovers and
//     damage_lane_hovers, damage_hover_changed_stem).
//   AND THE ENTERS, EXITS AND RESIZES (FlagWidthMotions) BY THE SAME TWO
//     WALKS: a laid-out flag whose width as painted is not its enter's or
//     its resize's now (or whole, its record gone), or whose record runs,
//     and an exit's record whose span
//     as painted is not its share's now, or whose spring runs, has its box
//     — the flag's laid box widened by its painted width before and now, the
//     record's from its place to its width before and now — declared and
//     repainted, the records painted first and the live flags over them;
//     each repainted flag's width as painted is then its record's now, and
//     its published hit rect its painted box (FlagHitRect's x, w and box_x1
//     with the corners).
//   cue_pass_partial_cues — how many laid-out flags the surface shows at a
//     width other than their whole (an enter's or a resize's), beside the
//     lit and the
//     held counts (the at-rest exit reads all three).
//   cue_pass_painted_whole — whether the laid-out flag of key `key` is
//     painted whole (true where no flag holds it): what the enters' and the
//     resizes' settle
//     compares a landed record with (GuiInputHandler::settle_flag_widths).
// A FLAG'S BOX IS ITS LAYOUT'S, NEVER ITS WEIGHT'S, so the compare's
// rects are the repaint's on the same weights. THE PREMISE: the surface
// holds the last pass's picture (the caller's: the rebuild's record stands
// and its band is the live one), whose lane, columns and lengths the
// scratch keeps beside the flags.
bool cue_pass_holds(const CueKey& key);
int  cue_pass_hovered_cues();
double cue_pass_painted_hover(const CueKey& key);
// THE RADIUS A LAID-OUT FLAG'S ROUND CORNERS ARE PAINTED AT, device px
// (FlagCornerMorphs), or -1 where no laid-out flag holds the key: what the
// corners' settle compares a landed record with
// (GuiInputHandler::settle_flag_corners).
double cue_pass_painted_corner(const CueKey& key);
FlagHold cue_pass_painted_hold(const CueKey& key);
int  cue_pass_held_cues();
int  cue_pass_partial_cues();
bool cue_pass_painted_whole(const CueKey& key);
// AN EXIT'S PAINTED RECORDS, CAPTURED AT THE DELETE OR THE RESTORE THAT
// REMOVES THE MARKERS (FlagWidthMotions, the rule): for each key in `keys`, in the lane's order, the flag of that key
// the last pass laid out — as the surface shows it, its width as painted —
// copied into `m.exits` with its spring at 1 heading to 0, where the flag
// paints a pixel on the pass's columns, the system's animations stand on
// and the capacity leaves room. The keys are the removed markers' as the
// store held them before the act (ask_flag_exits, app_state.h). `moving`
// is the Moves as they stood before the act's landings: a removed flag one
// of them carried keeps its shown place (Exit's `shown`; a held one's
// `shown_place`, on the camera as it stood).
void cue_pass_capture_exits(FlagWidthMotions& m,
                            const std::vector<CueKey>& keys,
                            const std::vector<FlagWidthMotions::Move>& moving);
// THE OUTGOING COLUMN'S FLAGS, CAPTURED AT THE SWITCH (FlagWidthMotions,
// THE COLUMN'S SWITCH): every flag of `listing` the last pass laid out with
// a pixel on the pass's columns, as the surface shows it — its look, its
// label as laid, its width as painted — copied into one ink, no capacity
// but the pass's own (the flags its iterator laid out on screen). An empty
// ink where that pass laid out no flag of `listing` (capture_flag_lane,
// app_state.h). A flag one of `moving` carries keeps its shown place (A
// MOVE: the outgoing record collapses where the flag was painted, not at its
// key's frame).
std::shared_ptr<FlagLaneInk> cue_pass_capture_lane(
    uint64_t listing, const std::vector<FlagWidthMotions::Move>& moving);
void cue_pass_hover_damage(const CueLaneHover& hover,
                           std::vector<GuiRect>& damage);
void cue_pass_sync_hover(cairo_surface_t* surface, int origin_y,
                         const CueLaneHover& hover,
                         std::vector<FlagHitRect>& hit_rects,
                         std::vector<GuiRect>& damage);
const std::vector<CueKey>& cue_pass_hover_changed();

// THE ONE COMPOSER FOR WARP FLAG TEXT (defined in render.cpp): the canonical
// line's payload WHOLE — the tempo's derived base and its every deviation
// term, `*scale`, `:label`, or the pass / ref forms — and never a bracket.
// NOTHING HERE IS EVER CUT, and its first reader is why: the flag editor
// seeds its field from it (enter_top_flag_edit, flag_editor.cpp; its paste
// onto the selection the same), so what the field opens with is what the
// store holds — a cut seed would let a commit throw away a scale's digits or
// a chain's terms the user never touched. (The `j`
// copy's payload is composed in the parser instead, off the RESOLVED value
// and never off this string: resolved_marker_payload, warp_frame_map_build.h.)
// The iteration bounds are the two cells beside the flag
// (format_iter_bound_cell owns their spelling), each with its own editor, so
// no composer splices them anywhere.
std::string flag_text(const std::vector<GuiWarpMarker>& markers, int idx);

// WHAT THE FLAG BOX IS HANDED TO SHOW (architect 2026-09-19; defined in
// render.cpp beside the composer above): the same payload with THE SCALE
// CAPPED to `*N.NN` (kMarkerFlagScaleGlyphs) and the truncation marker
// appended where that cut anything — more scale digits, or a label
// definition riding past them. THE COMPOSER NEVER CUTS THE BASE OR THE
// CHAIN: a tempo is what the flag is for, and a chain the user authored term
// by term is unreadable as `1.23+0.0...`. With no scale nothing is cut at
// all and the label definition is handed whole. WHAT A FLAG SHOWS OF IT IS
// THE LAYOUT'S (architect 2026-12-03, the flags' crowding; lay_flag_label,
// render.cpp): a flag its next neighbor does not cut shows this text whole;
// a flag the neighbor cuts shows the prefix that fits its room and the
// truncation marker, or nothing on a stub.
//
// SO AN UNCUT FLAG'S WIDTH IS ITS CHAIN'S, AND THAT IS WHAT THE TERM CAP
// COSTS (stated here because this is where the composer's never-cut rule
// lives): at kMaxTempoDeviationTerms — sixteen (value_format.h) — the worst
// text runs to about ninety glyphs. It is a known price and not a surprise.
// Nothing is laid out against it: marker_flag_max_width_px above is a CULL
// bound derived from the same constant, and an uncut flag too wide for the
// window runs off its right edge exactly as any other over-wide flag does.
// The chains he expects to author are one to four terms long, and the cap is
// the headroom above that rather than a shape to plan for.
//
// ONE READER SHAPES IT: the warp column's flag pass (render_flags' label
// lambda), whose shaped segments place the bound cells after it, so a cell
// stands where the cut label ends.
std::string flag_display_text(const std::vector<GuiWarpMarker>& markers,
                              int idx);

// THE PHASE-RESET DISPLAY TOKEN, and the one statement of it: what a phase
// reset's FLAG shows, where a warp marker shows its composed line
// (flag_text). DISPLAY ONLY — a phase reset authors no payload and
// serializes as a bare frame, so this string exists nowhere but the flag.
//
// IT IS A PAINTED LABEL AND NOT AN IDENTIFIER, which is the whole reason it
// may read `reset` when no name in the code may: the naming rule that "phase
// reset" is ONE CONCEPT TOKEN, never shortened to "reset" (warpmarkers.h),
// governs TYPE, FUNCTION and VARIABLE names — what an engineer reads — and a
// string the marker lane paints for a musician is outside it. This constant's
// own name spells the concept in full, and so does every identifier around it.
//
// THE WORD ITSELF (architect 2026-09-17): the flag says what the marker IS.
// A single `p` names nothing to a reader who has not been told (architect
// 2026-08-18: "phase reset flags should read 'phas...'"), and `reset` reads
// whole where the two words `phase reset` truncated to `phase res...`.
// Nothing cuts it: every flag's width is pad + shaped(label) + pad,
// re-derived from the shaping pass, and marker_flag_max_width_px bounds the
// left cull at the WARP payload's worst case, comfortably past this token,
// so the box simply narrows with the word. Its readers call the constant:
// the phase-reset column's flag painter (render.cpp), whose shaped segments
// place a reset's iteration cells after it — so the cells move with the
// word — and the history view's lane (waveform_cache.cpp). The flags simply
// overlap, later over earlier.
inline constexpr char kPhaseResetLaneToken[] = "reset";

