#ifndef WARPTEMPO_GUI_PROGRAM_SPEC_H
#define WARPTEMPO_GUI_PROGRAM_SPEC_H

// THE PROGRAM SPEC (architect 2026-10-09 ~06:55, "chrome means chrome, the
// program is Cool Edit"): the program's lanes keep COOL EDIT PRO 2.1'S
// EDIT VIEW's grammar on the surface — the lane order, the playhead's line
// — worn in Material's parts (the markers' flags and the playhead's bar,
// architect 2026-12-03) and the theme's color roles (gui_theme.h). NO GRID LINES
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
// TO EDGE, with NO LINE (architect 2026-12-03) — from the surface's first
// row ONE LANE, 48 U, on the canvas's ground: THE RULER'S STRIP (20 U, the
// numbers and the slider's stop dots), THE FLAGS' STRIP (28 U, the markers'
// flags its rows whole); then THE CANVAS — the waveform area,
// its two channels' bands meeting with no line between them, on the
// lane's own tone, the canvas's one ground — to the surface's foot.
//
// THE MARKER'S FLAG AND THE PLAYHEAD'S BAR ARE DRAWN IN SKIN LENGTHS
// (render.h's A MARKER IS A FLAG and THE PLAYHEAD IS THE SLIDER'S HANDLE
// blocks): A MARKER IS A FLAG (architect 2026-12-03), a round box the
// flags' strip tall, its left edge half the 4-U line left of the mark's
// exact place,
// its label the pad inside it (render.h's kFlagPadU and the flag's other
// lengths, the one owner); THE PLAYHEAD IS THE SLIDER'S HANDLE (architect
// 2026-12-03), one square-topped bar 4 U wide from the lane's top through
// the canvas's foot, behind the flags (render.h's THE PLAYHEAD IS THE
// SLIDER'S HANDLE, the one owner; its top architect 2026-12-06). Every
// line down the canvas is solid (2026-11-04), 4 U (render.h's
// waveform_line_px, architect 2026-12-03).
// THE WELL'S ROWS are render.h's (THE SURFACE IS THE CANVAS COLUMN): skin
// lengths and the faces' own metrics, each its own rounded part.

// -- THE WELL (THE CANVAS COLUMN) -----------------------------------------
// (The well runs the surface's whole width, 2026-11-19.)
// (THE LANE'S HEIGHTS are render.h's (2026-12-03), kRulerU and kMarkerLaneU
// in THE SURFACE IS THE CANVAS COLUMN block, which derives every length of
// the well at the element.)
// (THE FLAG'S LENGTHS — its pad, its corners, the crowding's gap and stub,
// the segment gap — are render.h's skin lengths, A MARKER IS A FLAG.)

// (The well's lanes are device px derived at the element, render.h's THE
// SURFACE IS THE CANVAS COLUMN block.)

#endif // WARPTEMPO_GUI_PROGRAM_SPEC_H
