#pragma once

#include <cstdint>

// THE LOOK'S TONES, COMPILED (architect 2026-11-21: "the alt end
// state is what i effectively want and it seems cheaper to get there - we
// would still track arc-dark provenance for each color in the comments").
// One look, GTK's Arc-Dark at 9 pt ("i am committed"), so its tones are ONE
// COMPILED ROW, kArcDarkTones below: no file is read for a color, nothing
// derives one at run time and no key spells one. render.cpp's
// install_palette fills every GuiPalette member off this row at the launch
// (palette_file.h's fill table); the readers that need the sRGB word itself
// (the plate's two inks, waveform_plate_inks) read the row directly. THE ROW
// IS THE CANVAS COLUMN'S (architect 2026-11-29: the chrome's tones are the
// Material chrome's own): the lanes, the canvas and what stands on them —
// and the launcher icon's two (`ground`, `text`: apk/build_apk.sh).

// Every sRGB word the GUI paints (0xRRGGBB). What reads each member and
// where its number comes from is told at its line of kArcDarkTones.
struct GuiThemeTones {
    uint32_t ground;
    uint32_t body_face;
    uint32_t text;
    uint32_t sidebar_text;
    uint32_t text_dim;
    uint32_t inactive_cue_label_hover;
    uint32_t ruler_face;
    uint32_t ruler_tick;
    uint32_t ruler_text;
    uint32_t lane_face;
    uint32_t trim_bar_face;
    uint32_t trim_span_face;
    uint32_t trim_span_hover_face;
    uint32_t well_border;
    uint32_t selection_fill;
    uint32_t score_pane_face;
    uint32_t waveform_canvas;
    uint32_t waveform_ink;
    uint32_t waveform_core;
    uint32_t grid;
    uint32_t center;
    uint32_t cue_fill;
    uint32_t cue_hover;
    uint32_t cue_outline;
    uint32_t inactive_cue;
    uint32_t inactive_cue_hover;
    uint32_t playhead_head;
    uint32_t playhead_line;
    uint32_t hover_line;
    uint32_t scanner;
};

// ARC-DARK'S TONES, THE ONE ROW. Every number is read from arc-theme's
// sources: jnsh/arc-theme (the fork Arch packages), commit
// 94ac8c7d67d68de0cc688bbd4c3105b9815b446e (2025-10-18), GPL-3.0, variant
// 'dark', transparency off — common/gtk-3.0/sass/_colors.scss, _common.scss
// and common/xfwm4/dark/assets.svg, the sass's lighten / darken / mix
// resolved to sRGB bytes, and the compiled GTK 3 sheet's selectors quoted
// below (no file of arc-theme ships; THIRD_PARTY.md credits it). Arc-Dark is
// dark throughout (Arc-Darker's light content panels not used). A few numbers
// were MEASURED ON HIS ARC-DARK DESKTOP (his shots, named at their lines),
// and a few are OURS (named so). A COMPUTED TONE is told as its arithmetic
// with its inputs' numbers: "X at t over Y" is, per channel,
// Y + t · (X − Y) rounded half to even (an alpha byte aa is t = aa / 255),
// each inner word rounded before it is reused. Two members may hold one
// number and stay two (`waveform_canvas` / `ruler_face`): a tone is what it
// paints, not its value. The bytes are
// sRGB, and the window receives them as they stand (render.h's palette
// block).
//
// THE PROOF IS THE DUMP, NOT AN ASSERT: the row was checked word for word
// by a dump against the arithmetic its lines tell; a static_assert of these
// literals against the same literals would prove nothing, so none pins them.
//
// THE WAVEFORM'S BRIGHTNESS ORDER IS HIS (architect 2026-11-21):
// the scanner and the zoom anchor's stem FFFFFF ("the scanner should be this
// brightest one"), the playhead's stem A5ABB5, the hover line 767B87 ("an
// even more dark and faint version of the playhead stem").
//
// KEEP `.ground` AND `.text` EACH ON ONE LINE, `    .<member> = 0x<RRGGBB>,`
// exactly (six uppercase hex digits): apk/build_apk.sh reads the launcher
// icon's ground and ink off those two lines with one sed each.
inline constexpr GuiThemeTones kArcDarkTones = {
    // THE TITLE TONE: Arc's $header_bg (= wm_bg), the headerbar and the
    // titlebar, the darkest main chrome: the launcher icon's ground
    // (apk/build_apk.sh), no painter's.
    .ground = 0x2F343F,
    // THE BODY TONE: Arc's $bg_color (`@define-color bg_color #383C4A`):
    // the palette's `body_face` and its `face`, the erase under the lanes
    // (render_background).
    .body_face = 0x383C4A,
    // THE FONT COLOR: Arc's $fg_color (`@define-color fg_color #D3DAE3`).
    // The palette's `text` — a hovered marker's label, the trim bar's
    // resting caps — and the launcher icon's ink (apk/build_apk.sh).
    .text = 0xD3DAE3,
    // THE SIDEBAR TEXT: Arc's $dark_sidebar_fg. The live marker labels' ink
    // (architect 2026-11-19).
    .sidebar_text = 0xBAC3CF,
    // THE DIM TEXT: Arc's insensitive text, $insensitive_fg_color (the font
    // color at 45 % alpha), `button:disabled label { color: rgba(211, 218,
    // 227, 0.45); }` read flat — the font color D3DAE3 at 45 % over the body
    // tone 383C4A -> 7E838F. A disabled marker's label at rest and its
    // strike bar.
    .text_dim = 0x7E838F,
    // A DISABLED MARKER'S LABEL UNDER THE HOVERING PEN (its rest `text_dim`):
    // Arc's dim button under its row's hover, `.gedit-document-panel
    // row:hover:not(:selected) button { color: #9da3ad; }` (architect
    // 2026-11-21: "just make sure they're all colors from Arc,
    // dark").
    .inactive_cue_label_hover = 0x9DA3AD,
    // THE RULER: Arc's $base_color, the canvas's
    // own number — THE RULER WEARS THE CANVAS'S TONE (architect 2026-11-17:
    // "otherwise it looks too bright").
    .ruler_face = 0x404552,
    // THE RULER'S TICKS: Arc's `scale marks { color: alpha(currentColor,
    // 0.4); }` of the font color — D3DAE3 at 40 % (the byte 66) over the
    // ruler 404552 -> 7B818C.
    .ruler_tick = 0x7B818C,
    // THE RULER'S DIGITS: Arc's `.dim-label { opacity: 0.55; }` of the font
    // color over the ruler's ground — D3DAE3 at 55 % over 404552 -> 9197A2,
    // under the triangle A5ABB5 and over the hover line 767B87 (architect
    // 2026-11-21; paint_ruler_row).
    .ruler_text = 0x9197A2,
    // THE MARKER LANE: Arc's $dark_sidebar_bg (`@define-color text_view_bg
    // #353945`), between $header_bg and $bg_color.
    .lane_face = 0x353945,
    // THE TRIM BAR'S 12-U TROUGH under the pill: Arc's scrollbar trough,
    // `scrollbar { background-color: #3e434f; }`, $_scrollbar_bg_color =
    // darken($base_color, 1%) (architect 2026-11-17: "the scroll bar and
    // the trough should be accurate to whatever Arc uses").
    .trim_bar_face = 0x3E434F,
    // THE TRIM BAR'S PILL AT REST, the span: Arc's scrollbar slider,
    // `scrollbar slider { background-color: #767b87; }`, mix($fg_color,
    // $bg_color, 40%) (render.h's trim_bar_tones).
    .trim_span_face = 0x767B87,
    // THE TRIM BAR'S PART UNDER THE HOVERING PEN, the pill's body or an
    // end's cap: Arc's `scrollbar slider:hover { background-color: #676b78;
    // }`, Thunar's slider under the pointer as MEASURED ON HIS DESKTOP
    // (2026-11-20; trim_bar_tones; GuiInputHandler::walk_trim_bar_hover).
    .trim_span_hover_face = 0x676B78,
    // THE WELL'S LINES — the one-U lines across the surface and the stereo
    // divider: Arc's $borders_color (`@define-color borders
    // #2b2e39`), darken($bg_color, 6%), Thunar's pane border (architect
    // 2026-11-17: "lets use the thunar border").
    .well_border = 0x2B2E39,
    // THE SELECTION'S BAR, the palette's `selected_fill`: the trim bar's
    // held part (trim_bar_tones). Arc's $selected_bg_color, its one
    // selection.
    .selection_fill = 0x5294E2,
    // THE SCORE VIEWER'S PANE, the page's mat: the waveform's ink, Arc's
    // $header_border, the one tone reused (modal_box.h's score pane).
    .score_pane_face = 0x262A33,
    // THE CANVAS: Arc's $base_color (`@define-color base_color #404552`),
    // its content base, Thunar's list view (architect 2026-11-17: "Thunar's
    // is the official"; render_canvas).
    .waveform_canvas = 0x404552,
    // THE WAVEFORM, the plate's outer bar (waveform_plate_inks, render.h):
    // Arc's $header_border, darken($header_bg, 4%) — one step above the
    // selection stem 21252B, CIELAB L* 2.50 (the stem-over-ink rule's 3.61,
    // ballpark).
    .waveform_ink = 0x262A33,
    // THE MAGNIFIED INNER BAR'S SOLID FILL (waveform_plate_inks): Arc's
    // $button_bg, lighten($base_color, 2%) (architect 2026-11-07, his pick on real
    // MAGNIFY-lit captures: a lighter core from a tone the palette
    // already holds, no halo; render.h's THE CORE).
    .waveform_core = 0x444A58,
    // THE CANVAS'S QUARTER LINES (render_canvas): Arc's separator
    // $borders_color 2B2E39 at 35 % (the byte 59) over the canvas 404552 ->
    // 393D49.
    .grid = 0x393D49,
    // EACH CHANNEL'S ZERO LINE (render_center_lines): the waveform's ink,
    // Arc's $header_border — the zero line IS the ink.
    .center = 0x262A33,
    // EVERY ENABLED MARKER'S CHIP, selected or not, and the history view's
    // added and changed items (resolve_flag_face): THE ACCENT, Arc's
    // $selected_bg_color (architect 2026-11-17: "the marker should take
    // selection blue").
    .cue_fill = 0x5294E2,
    // AN ENABLED MARKER'S CHIP UNDER THE HOVERING PEN: Arc's hover of a blue
    // thing, `.documents-entry-tag:hover { background: #639fe5; }` (the tag
    // at rest 5294E2, the accent) (architect 2026-11-21).
    .cue_hover = 0x639FE5,
    // THE SELECTION STEM down the canvas and the phase-reset lead-in ring
    // (no chip and no ruler head wears an outline): the xfwm4 frame's edge
    // fill (assets.svg); _common.scss's dark window outline,
    // darken($header_bg, 7%), resolves to about 20232B.
    .cue_outline = 0x21252B,
    // A DISABLED MARKER'S CHIP (and the history view's removed items'):
    // Arc's titlebar glyph of an unfocused window, `@define-color
    // wm_icon_unfocused_bg #666A74;` — a fully clickable thing at rest, as
    // a disabled marker is.
    .inactive_cue = 0x666A74,
    // A DISABLED MARKER'S CHIP UNDER THE HOVERING PEN: the same titlebar
    // glyph awake, `@define-color wm_icon_bg #90939B;` (architect
    // 2026-11-21: a disabled marker "is ignored by the parser, but
    // otherwise fully clickable and actionable").
    .inactive_cue_hover = 0x90939B,
    // THE PLAYHEAD'S TRIANGLE IN THE RULER: the stem's color, Arc's `.h4,
    // .category-label { color: #a5abb5; }` (architect 2026-11-21:
    // "the triangle for the playhead should probably become the same color
    // as the stem").
    .playhead_head = 0xA5ABB5,
    // THE PLAYHEAD'S STEM ON THE WAVEFORM, its one static tone
    // (render_playhead): Arc's `.h4, .category-label { color: #a5abb5; }`
    // (architect 2026-11-21: "the stem is too bright" at the font
    // color).
    .playhead_line = 0xA5ABB5,
    // THE WAVEFORM'S HOVER LINE AND ITS TRIANGLE IN THE RULER: Arc's
    // scrollbar slider, `scrollbar slider { background-color: #767b87; }`
    // (architect 2026-11-21; the triangle: "same color as
    // the hover stem. for symmetry"; render_hover_line).
    .hover_line = 0x767B87,
    // THE SCANNER AND THE ZOOM ANCHOR'S STEM: OURS, white, canonical, no
    // Arc number (architect 2026-10-09: "the non-playhead stems that are
    // related to the controls should be white"; 2026-11-21: "the
    // scanner should be this brightest one").
    .scanner = 0xFFFFFF,
};
