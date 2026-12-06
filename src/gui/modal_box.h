#pragma once

// THE SCORE VIEWER'S PAGE BOX AND THE WAVEFORM'S PAINTED RECT — ONE OWNER OF
// THEIR GEOMETRY. THE BOX STANDS FOR THE SCORE VIEWER ALONE (score_viewer.h,
// its page the box): every other surface over the main page — a question,
// the progress page, the render player, the picker's contents, an editor —
// is the Material chrome's, in its own window or view, and the canvas column
// stands under it as the surface paints it (architect 2026-11-29, the port
// to real Material 3 components).
//
// THE BOX IS THE SURFACE LESS THE SCORE VIEWER'S ROW'S OVERHANG (architect
// 2026-10-14: "overlays/modals can take over the area from the trim bar on
// down"; the surface is the canvas column, render.h's THE SURFACE IS THE
// CANVAS COLUMN; architect 2026-12-01, the scrubs get their room): its first
// row the lane's, the surface's first, its last the row above the score viewer's row, which
// stands over the surface's foot (modal_box_rect), across the surface's
// columns (render.h's well_columns, edge to edge, architect 2026-11-19); no
// frame, no ring, no line of its own. The page's field round the page is the GPU's,
// in `score_pane_face` (score_viewer.cpp's score_viewer_publish_gpu_page;
// architect 2026-11-01, "THE SCORE VIEWER IS SETTLED") — the score's page
// is a picture on the canvas's own ground, colorSurface, the canvas's one
// ground, over the lane's rows too (gui_theme.h), so the box shows where it
// stands by its page alone. The viewer's keys and its scrub
// are the Material chrome's, in a row standing over the bottom row and the
// surface's foot (MainPageSurface.java; kScoreRowU below). THE BOX COMES AND
// GOES BY A FADE-THROUGH OF THE WHOLE CANVAS COLUMN, the box and the rows
// under the viewer's row alike (architect 2026-12-06; canvas_scroll.h's THE
// FADE, score_viewer.h's HOW IT COMES AND GOES): those rows hold the plain
// ground in the viewer's frames (the erase, render_background), so they fade
// with the column and show under the viewer's row while it fades.
//
// Geometry here, every rect a fact that asks no standing, and the box's
// standing predicate beside it (modal_box_stands).
#include "app_state.h"
#include "render.h"

#include <algorithm>

// DOES THE BOX STAND — the score viewer's. The waveform's painted rect is
// empty while it does (waveform_paint_area below): the box and the score
// viewer's row over the surface's foot cover the canvas column whole.
inline bool modal_box_stands(const AppState& a) {
    return score_viewer_stands(a);
}

// THE SCORE VIEWER'S ROW OVER THE SURFACE'S FOOT (architect 2026-12-01, the
// scrubs get their room: the stock slider stands whole at its own 48 dp): the
// chrome's row that holds the viewer's keys and scrub is Material's docked
// toolbar's height (kScoreRowU: m3_comp_toolbar_docked_container_height,
// 64 dp, Material Components 1.14.0) where the main page's bottom row is the
// keys' 40 dp (kBottomRowU), and it stands over the page's foot, so it covers
// the bottom row and the surface's last rows above it; the surface keeps its
// size (render.h's THE SURFACE IS THE CANVAS COLUMN). The two are the
// layout's own (apk/res/layout/main.xml: bottom_score's height, bottom_row's),
// which states them in dp and names these; each side states them once.
inline constexpr int kScoreRowU  = 64;
inline constexpr int kBottomRowU = 40;

// THE OVERHANG IN DEVICE PX: the row's height less the bottom row's, each
// converted as the layout converts it (scaled_px, TypedValue
// .complexToDimensionPixelSize's rounding, at the element): the row's top
// stands that far above the surface's foot (the row and the bottom row
// share the layout root's foot, and the surface's foot is the bottom row's
// top). 48 px on the tablet (density 2: 128 - 80).
inline int score_row_overhang_px() {
    return scaled_px(kScoreRowU) - scaled_px(kBottomRowU);
}

// THE BOX: the lane's first row, the surface's first, through the row above the score
// viewer's row (score_row_overhang_px), on the well's columns, so nothing of
// the page stands under the row. Its size follows the surface's alone, never
// what the viewer shows. A zero rect on a degenerate stack.
inline GuiRect modal_box_rect(const AppState& a) {
    const WellColumns well = well_columns(a);
    const GuiRect lane = top_strip_area(a);
    const GuiRect area = waveform_area(a);
    const GuiRect box{well.x, lane.y, well.end - well.x,
                      area.y + area.h - lane.y - score_row_overhang_px()};
    if (box.w <= 0 || box.h <= 0) return GuiRect{0, 0, 0, 0};
    return box;
}

// THE WAVEFORM'S PAINTED RECT — waveform_area minus what stands over it, THE
// BOX (modal_box_stands) — and the ONE OWNER of the rule that THE WAVEFORM IS
// NOT PAINTED WHERE THE BOX STANDS: the GPU draws the page there in the
// canvas list's stead (GuiGlCanvas::present_frame), so a waveform record
// under it is work whose result is never shown.
//
// IT IS THE EXPOSURE GATE, THE CLIP AND THE NAVIGATION SURFACE'S EXTENT,
// NEVER A COORDINATE INPUT: the column mapping keeps reading waveform_area
// itself (the displayed basis, the strictly-as-painted rule at app_state.h),
// while the press and the touch pan zone ask this rect where the waveform
// ENDS (point_on_nav_surface, input_pointer.cpp) — so a press never answers
// where no waveform is painted, and paint and hit cannot drift.
//
// THE BOX swallows the waveform whole and answers a ZERO-HEIGHT rect (the
// waveform's last rows, under the score viewer's row, are covered by the
// chrome: score_row_overhang_px). The
// LANE it also covers (the ruler's strip and the flags') is not spared this way — their painters run and the page's
// hole is cleared over them, because they publish as-painted records (the
// record is at the paint-order block, paint_handler.cpp). With no box the
// area comes back uncut.
inline GuiRect waveform_paint_area(const AppState& a) {
    GuiRect area = waveform_area(a);
    if (modal_box_stands(a)) area.h = 0;
    return area;
}
