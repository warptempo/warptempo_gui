#pragma once

// THE SCORE VIEWER'S PAGE BOX AND THE WAVEFORM'S PAINTED RECT — ONE OWNER OF
// THEIR GEOMETRY. THE BOX STANDS FOR THE SCORE VIEWER ALONE (score_viewer.h,
// its page the box): every other surface over the main page — a question,
// the progress page, the render player, the picker's contents, an editor —
// is the Material chrome's, in its own window or view, and the canvas column
// stands under it as the surface paints it (architect 2026-11-29, the port
// to real Material 3 components).
//
// THE BOX IS THE SURFACE WHOLE (architect 2026-10-14: "overlays/modals can
// take over the area from the trim bar on down"; the surface is the canvas
// column, render.h's THE SURFACE IS THE CANVAS COLUMN): its first row the
// trim lane's, its last the waveform's, across the surface's columns
// (render.h's well_columns, edge to edge, architect 2026-11-19); no frame,
// no ring, no line of its own. The page's field round the page is the GPU's,
// in `score_pane_face` (score_viewer.cpp's score_viewer_publish_gpu_page;
// architect 2026-11-01, "THE SCORE VIEWER IS SETTLED") — the score's page
// is a picture on the canvas's own ground, colorSurface (gui_theme.h). The viewer's keys and its scrub
// are the Material chrome's, in the bottom row's place
// (MainPageSurface.java).
//
// Geometry here, every rect a fact that asks no standing, and the box's
// standing predicate beside it (modal_box_stands).
#include "app_state.h"
#include "render.h"

#include <algorithm>

// DOES THE BOX STAND — the score viewer's. The waveform's painted rect is
// empty while it does (waveform_paint_area below): the box covers the canvas
// column whole.
inline bool modal_box_stands(const AppState& a) {
    return score_viewer_stands(a);
}

// THE BOX: the trim lane's first row through the waveform's last, on the
// well's columns — the surface whole. A zero rect on a degenerate stack.
inline GuiRect modal_box_rect(const AppState& a) {
    const WellColumns well = well_columns(a);
    const GuiRect trim = top_trim_row_area(a);
    const GuiRect area = waveform_area(a);
    const GuiRect box{well.x, trim.y, well.end - well.x,
                      area.y + area.h - trim.y};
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
// THE BOX swallows the waveform whole and answers a ZERO-HEIGHT rect. The
// LANES it also covers (the trim bar, the ruler, the marker lane and the
// well's lines) are not spared this way — their painters run and the page's
// hole is cleared over them, because they publish as-painted records (the
// record is at the paint-order block, paint_handler.cpp). With no box the
// area comes back uncut.
inline GuiRect waveform_paint_area(const AppState& a) {
    GuiRect area = waveform_area(a);
    if (modal_box_stands(a)) area.h = 0;
    return area;
}
