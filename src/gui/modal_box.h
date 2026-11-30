#pragma once

// THE MODAL FAMILY'S SHAPE — THE SCORE VIEWER'S BOX AND ROW, ONE OWNER OF
// THEIR GEOMETRY (architect 2026-10-14, on his mocks over tablet captures:
// "overlays/modals can take over the area from the trim bar on down, with
// just the bottom new border remaining"). THE BOX STANDS FOR THE SCORE
// VIEWER ALONE (score_viewer.h, its page the box's interior): every other
// surface over the main page — a question, the progress page, the render
// player, the picker's contents, an editor — is the Material chrome's, in
// its own window or view, and the main page stands under it as the canvas
// paints it (architect 2026-11-29, the port to real Material 3 components).
//
// THE BOX TAKES THE VIEW (architect 2026-11-19): the title bar and the top
// icon row above it stay as the main window paints them, the top icon row
// wearing the viewer's face, its opener lit (roster_face_page_owner,
// redesign_button_enabled's overlay arm, app_state.h). Across, it runs the
// panel's width (render.h's well_columns, edge to edge, architect
// 2026-11-19). Top to bottom:
//   1. THE BOX — its first rows THE LINE UNDER THE TOP ICON ROW (the trim
//      lane's first rows), its last THE LINE OVER THE BOTTOM ICON ROW (the
//      well's foot), both in the line tone `well_border`, and between them
//      THE VIEW, the box's interior, one flat fill in the score viewer's
//      `score_pane_face` (below); no frame, no ring, no shadow
//      (paint_modal_box, paint_handler.cpp);
//   2. directly under it THE CONTROLS ROW, THE BOTTOM ICON ROW'S OWN ROWS —
//      the pad 7 U, the key (36 U wide and 28 U tall, render.h's
//      icon_case_w_px / icon_case_h_px), the pad 7 U
//      (strip_h_px) — on the body tone, its outermost BOXES 6 U INSIDE THE
//      PANEL (render.h's kEdgeInsetU; materials.h's THE KEY): the viewer's
//      own controls (paint_handler.cpp's modal_owns_bottom_row);
//   3. under both, THE STATUS BAR on the window's foot (render.h's status
//      bar block).
// At the tablet's 2304 x 1440 and 200 % (the key 36 x 28 U; the 56-row
// title bar): the box's line rows 140–141 and 1308–1309, THE VIEW x 0..2303
// and y 142..1307 (1166 rows); the controls row 1310–1393, its face rows
// 1324–1379, its first face's columns 12–83 and its last 2220–2291; the
// status bar 1394–1439 under it.
//
// Geometry here, every rect a fact that asks no standing, and the box's
// standing predicate beside it (modal_box_stands); the painter is
// paint_modal_box (paint_handler.cpp), and every paint site and every hit
// site of a member reads these rects (on screen is as painted).
#include "app_state.h"
#include "materials.h"      // the flat look's rules
#include "render.h"         // palette(): `score_pane_face`

#include <algorithm>
#include <cmath>
#include <cstdint>

// DOES THE BOX STAND — the score viewer's (score_viewer.h: the page in the
// interior, paint_modal_dialog). The waveform's painted rect is empty while
// it does (waveform_paint_area below): the box covers the canvas column
// whole.
inline bool modal_box_stands(const AppState& a) {
    return score_viewer_stands(a);
}

// THE CONTROLS ROW (item 2): the bottom icon row's own rows, the lane itself
// (bottom_row_area), over the status bar on the window's foot. Its seats are
// the bottom icon row's
// (paint_handler.cpp's bottom_row_seats, the one owner).
inline GuiRect modal_controls_row_rect(const AppState& a) {
    const GuiRect lane = bottom_row_area(a);
    if (lane.w <= 0 || lane.h <= 0) return GuiRect{0, 0, 0, 0};
    return lane;
}

// THE BOX (item 1), its outer rect: across, THE PANEL'S COLUMNS (render.h's
// well_columns, the panel's own, architect 2026-11-19: edge to edge);
// down, the trim lane's first row (the line under the top icon row) to the
// controls row's top (its last rows the line over the bottom icon row, the
// well's foot) — the lane table's rows (the head's rows). A zero rect on a
// degenerate stack.
inline GuiRect modal_box_rect(const AppState& a) {
    const WellColumns well = well_columns(a);
    const GuiRect trim  = top_trim_row_area(a);
    const GuiRect row   = modal_controls_row_rect(a);
    const int     lw    = hairline_px();   // the box's two line rows
    const GuiRect box{well.x, trim.y, well.end - well.x, row.y - trim.y};
    if (box.w <= 2 * lw || box.h <= 2 * lw) return GuiRect{0, 0, 0, 0};
    return box;
}

// THE VIEW (architect 2026-11-19): THE INTERIOR
// is the box less ONE HAIRLINE above and below (hairline_px: 2 device px on
// the tablet at 200 %, 1 at 100 %; those rows the box's lines), across the
// panel's own columns, 0 .. 2303 on the tablet — the score viewer's page in
// it (y 142..1307).
inline GuiRect modal_box_interior_rect(const AppState& a) {
    const GuiRect box = modal_box_rect(a);
    const int     lw  = hairline_px();
    if (box.w <= 2 * lw || box.h <= 2 * lw) return GuiRect{0, 0, 0, 0};
    return GuiRect{box.x, box.y + lw, box.w, box.h - 2 * lw};
}

// THE SCORE VIEWER'S PANE (architect 2026-11-01, "THE SCORE VIEWER IS
// SETTLED": "not lighter"): the palette's `score_pane_face`, THE WAVEFORM'S
// INK (262A33, Arc's $header_border; its line of kArcDarkTones,
// gui_theme.h), the one tone reused.
// THE REASON: the score's page is a picture on a dark mat, not a list field.
// The GPU's field round the page (score_viewer.cpp's
// score_viewer_publish_gpu_page) and the CPU's pane under the score
// viewer's box (paint_modal_dialog's call of paint_modal_box, for a frame
// with no page hole) both read palette().score_pane_face; the page's fit
// and centering are untouched.

// THE PANEL: everything the modal takes ABOVE the controls row — THE BOX
// itself, the panel's whole width (architect 2026-11-19: edge to edge, no
// margin beside it). The fill the viewer's painter lays (paint_modal_box),
// the rect its content's damage erases and the outer claim of a press on
// the box.
inline GuiRect modal_panel_rect(const AppState& a) {
    return modal_box_rect(a);
}

// THE WHOLE AREA A MODAL TAKES: the box and the controls row under it — the
// closers' damage (Viewport::invalidate_modal_dialog_area) and the score
// viewer's own (GuiScoreViewer::damage).
inline GuiRect modal_area_rect(const AppState& a) {
    const GuiRect panel = modal_panel_rect(a);
    const GuiRect row   = modal_controls_row_rect(a);
    const int     y0    = panel.h > 0 ? panel.y : row.y;
    const int     y1    = row.y + row.h;
    if (row.w <= 0) return GuiRect{0, 0, 0, 0};
    return GuiRect{row.x, y0, row.w, std::max(0, y1 - y0)};
}

// THE WAVEFORM'S PAINTED RECT — waveform_area minus what stands over it, THE
// BOX (modal_box_stands) — and the ONE OWNER of the rule that THE WAVEFORM IS
// NOT PAINTED WHERE THE BOX PAINTS. The box's ground is fully opaque and
// every waveform pass runs BEFORE it (the authoritative paint order,
// paint_handler.cpp), so a waveform pixel under it is work whose result is
// thrown away in the same frame.
//
// IT IS THE EXPOSURE GATE, THE CLIP AND THE NAVIGATION SURFACE'S EXTENT,
// NEVER A COORDINATE INPUT: the column mapping keeps reading waveform_area
// itself (the displayed basis, the strictly-as-painted rule at app_state.h),
// while the press and the touch pan zone ask this rect where the waveform
// ENDS (point_on_nav_surface, input_pointer.cpp) — so a press never answers
// where no waveform is painted, and paint and hit cannot drift.
//
// THE BOX swallows the waveform whole and answers a ZERO-HEIGHT rect, and it
// is the CLIP rather than the gate that makes that case paint nothing
// (rects_intersect can still answer true for an empty rect an exposure
// straddles — it compares edges, not areas). The box starts ABOVE the
// waveform (at the trim lane's first row), so every waveform pass is clipped
// out whole while it stands, and the LANES it also covers (the trim bar, the
// ruler, the marker lane and the well's lines) are not spared this way —
// their painters run and the box covers them, because they publish hit
// rects (the record is at the paint-order block, paint_handler.cpp). With
// no box the area comes back uncut.
inline GuiRect waveform_paint_area(const AppState& a) {
    const GuiRect area = waveform_area(a);
    if (!modal_box_stands(a)) return area;
    const int cut_y  = std::min(area.y + area.h, modal_panel_rect(a).y);
    const int hidden = (area.y + area.h) - cut_y;
    if (hidden <= 0) return area;
    GuiRect painted = area;
    painted.h = hidden >= area.h ? 0 : area.h - hidden;
    return painted;
}
