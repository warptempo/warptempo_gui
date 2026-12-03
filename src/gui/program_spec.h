#ifndef WARPTEMPO_GUI_PROGRAM_SPEC_H
#define WARPTEMPO_GUI_PROGRAM_SPEC_H

// THE PROGRAM SPEC (architect 2026-10-09 ~06:55, "chrome means chrome, the
// program is Cool Edit"): the program's lanes keep COOL EDIT PRO 2.1'S
// EDIT VIEW's grammar on the surface — the lane order, the triangles, the
// playhead — worn in the theme's color roles (gui_theme.h). NO GRID LINES
// (architect 2026-11-29), and no horizontal line on the waveform (architect
// 2026-12-03: no center line, no stereo divider; render.h's NO HORIZONTAL
// LINE ON THE WAVEFORM). This header holds no field: it records where the program's
// lengths went — render.h's blocks, each a whole U through scaled_px, read
// by the lane table (main.cpp) and the painters (cool_edit_paint.h). It
// holds no color (the canvas's row of tones, gui_theme.h, and the palette's
// fill, palette_file.h).
//
// NO PROPORTIONAL FIT (architect 2026-10-09 ~10:25, "I'd like to see it at
// 20"): every one of Cool Edit's measurements (his Cool Edit
// metrics, one capture px = one U) is taken at Cool Edit's own size
// UNSCALED. THE SIZE ON THE GLASS is the scale's, the display's density
// (render.h's GUI scale block; never this header's).
//
// THE LAYOUT IS FLAT (materials.h; architect 2026-11-01 night, "THE MAIN
// PAGE IS SETTLED"): no ring, no stroke on the ground. THE PROGRAM'S LANES
// ARE THE SURFACE'S (render.h's THE SURFACE IS THE CANVAS COLUMN; the
// lanes' numbers 2026-11-19), the Material chrome's rows of keys above and
// below it: THE WELL, flat regions RUNNING THE SURFACE'S WHOLE WIDTH, EDGE
// TO EDGE, its lines one U of `well_border` (render.h's THE WELL'S EDGES)
// — from the surface's first row THE TRIM LANE (a 12-U trough, empty: the
// trim shows as the scrim over the canvas), its line, THE RULER FLIPPED (16 U), its line, THE
// MARKER LANE of Cool Edit's cues (16 U, the ruler's height), its line,
// THE CANVAS — the waveform area, its two channels' bands meeting with no
// line between them — to the surface's foot.
//
// THE CUE AND THE PLAYHEAD'S HEAD ARE DRAWN IN SKIN LENGTHS (render.h's cue
// block and the label's lengths beside it): THE MARKER'S CHIP IS A
// SMOOTH-EDGED TRIANGLE, NO OUTLINE, AT ITS MARK'S EXACT PLACE, its apex on
// the stem's center (architect 2026-11-14 night: "I think the
// chips should also go anti-aliased", "Agree on both."; cool_edit_paint.h's
// THE CUE'S CHIP), the bare triangle of the nominal rows (architect
// 2026-11-19: "the smaller version without the outline";
// render.h's cue_chip_h_px: 8 device px tall and 16 wide on the tablet at
// 200 %, 4 and 8 at 100 %), the ruler's head the same chip. ITS
// ROW COUNT IS NO FIELD HERE: it is a skin length, 4 U through scaled_px,
// rounded at the element (architect 2026-10-26 ~13:40, "why not just
// simple scale? tablet is only real surface"; render.h's cue_triangle_rows
// and kCueTriangleRowsU, the one owner — 8 px at 200 %, 4 at 100 %). THE
// LABEL'S LENGTHS ARE SKIN LENGTHS TOO, scaled with the text they place
// (the text round, architect 2026-11-03): the fill's pad and the segment
// gap (render.h's cue_fill_pad_px, cue_segment_gap_px), and THE LABEL'S
// LEAD from
// the column, THE CHIP'S REACH RIGHT AND A GAP OF 5 U FROM ITS CORNER
// (render.h's cue_label_lead_px and kCueLabelGapU, architect 2026-10-26
// ~12:40: the label follows the rows; 2026-11-19: "the text should
// move left to make sure that the margin remains the same" — 8 + 10 = 18
// device px on the tablet). Every line down the canvas is
// solid (2026-11-04), 4 U (render.h's waveform_line_px, architect
// 2026-12-03), the lead-in ring's sides one U. THE WELL'S
// ROWS are render.h's (the well's lanes block): skin lengths, hairlines and
// the faces' own metrics, each its own rounded part.

// -- THE WELL (THE CANVAS COLUMN) -----------------------------------------
// (The well runs the surface's whole width, 2026-11-19.)
// (THE TRIM LANE'S HEIGHT is render.h's (2026-11-17), the 12-U
// trough kTrimTroughU in THE SURFACE IS THE CANVAS COLUMN block, which
// derives every length of the well at the element.)
// (THE CUE'S HORIZONTAL LENGTHS — the fill's pad and the
// segment gap — are render.h's skin
// lengths, cue_fill_pad_px and cue_segment_gap_px.)

// (The well's lanes are device px derived at the element, render.h's THE
// SURFACE IS THE CANVAS COLUMN block.)
// (THE LABEL CLEARS THE CHIP BY CONSTRUCTION: render.h's
// cue_label_lead_px is the chip's reach right and the gap, never negative,
// at every scale.)
// (The label's text stands one fill pad inside its fill — the fill's lead
// and pad are the label's lead: render.h's cue_fill_lead_px.)

#endif // WARPTEMPO_GUI_PROGRAM_SPEC_H
