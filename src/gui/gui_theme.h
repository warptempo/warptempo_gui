#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

// THE CANVAS'S TONES ARE THE THEME'S COLOR ROLES (architect 2026-11-29 /
// 2026-12-02 / 2026-12-04: the roles are the palette the device config's
// `palette` names, by default Google's own scheme, else the tablet's own
// through Material dynamic color or the tablet's palette as read and frozen
// into the APK, light and dark by the system;
// apk/res/values/themes.xml's head says who wins where, MainActivity.onCreate
// applies the palette). THE PAGE IS ON SURFACE AND THE WAVEFORM A CONTAINER
// LAID ON IT (architect 2026-12-04: "i prefer we just follow material spec
// agggressively for colors, and note all deviations so that i might
// overturn them"; his pick of the full-page mocks): `colorSurface` is the
// chrome's ground (apk/res/values/themes.xml's window items) and the lane's,
// and `colorSurfaceContainerLow` the waveform's (canvas_tones_from_scheme's
// lines own the reasons). The canvas column (the lane, its ruler and its flags, the waveform, the score
// viewer's page) paints in the roles of the activity's theme, read
// once by Java at the start, after the palette is laid over the theme
// (apk/java/com/warptempo/gui/CanvasScheme.java)
// and handed down before the loop thread exists (android_bridge_glue.cpp's JNI CONTRACT,
// nativeCanvasScheme), with Material's state-layer opacities (and, in the
// same call, the scrim's opacity, the theme's two spatial springs, the
// fast and the default, and the text highlight's opacity, GuiCanvasScheme).
// ONE MAPPING,
// canvas_tones_from_scheme below, makes the canvas's row of tones off them;
// render.cpp's install_palette makes it at the launch and fills every
// GuiPalette member off it (palette_file.h's fill table); the readers that
// need a word itself (the plate's two inks, waveform_plate_inks; the sweep
// highlight's, the scrim's and the lead-in band's percents) read the same row (canvas_tones,
// render.h). NO TONE
// IS HAND-SET and nothing assumes a dark ground. Nothing is sent after the
// start, so after a light / dark switch of the system the canvas keeps the
// launch's tones until the next launch, and the mixed modes are accepted
// (architect 2026-11-30).

// THE ROLES THE CANVAS READS, AND THEIR ORDER'S ONE OWNER (2026-11-30): the
// Java array CanvasScheme.ROLES is built in this order and the native takes
// the colors by these indices. Only the roles the mapping reads are sent.
enum class GuiSchemeRole : int {
    Surface = 0,      // colorSurface
    SurfaceContainerLow, // colorSurfaceContainerLow (the waveform's ground,
                         // 2026-12-04)
    OnSurface,        // colorOnSurface
    OnSurfaceVariant, // colorOnSurfaceVariant
    Outline,          // colorOutline
    Primary,          // colorPrimary
    OnPrimary,        // colorOnPrimary
    Secondary,        // colorSecondary
    Scrim,            // scrimBackground (its alpha dropped; GuiCanvasScheme)
    OnSecondary,      // colorOnSecondary (Magnify's core, 2026-12-03)
    TextHighlight,    // android:textColorHighlight (its alpha dropped;
                      // GuiCanvasScheme; the lead-in band, 2026-12-03)
    SecondaryContainer,   // colorSecondaryContainer (an unselected
                          // enabled marker's flag, 2026-12-04)
    OnSecondaryContainer, // colorOnSecondaryContainer (its text, 2026-12-04)
    PrimaryContainer, // colorPrimaryContainer (a selected disabled
                      // marker's flag, 2026-12-04)
    OnPrimaryContainer, // colorOnPrimaryContainer (its text, 2026-12-04)
    Count
};
inline constexpr std::size_t kGuiSchemeRoleCount =
    static_cast<std::size_t>(GuiSchemeRole::Count);

// WHAT CROSSES ONCE: each role's sRGB word (0xRRGGBB; a scheme role is
// opaque, so Java's alpha byte is dropped at the native), the five
// state opacities the canvas uses, as their one owner,
// apk/res/values/canvas.xml, writes them — the hover's
// `hover_state_layer_opacity`, the press's `pressed_state_layer_opacity`,
// the drag's `dragged_state_layer_opacity` (architect 2026-12-03, a dragged
// marker's flag), and THE DISABLED STATE'S TWO (architect 2026-12-03, a disabled marker's
// flag): `disabled_container_opacity` and `disabled_content_opacity` —
// THE SCRIM'S OPACITY (architect 2026-12-03, the trim's scrim): the library's
// token m3_comp_scrim_container_opacity, 0.32, read as it stands
// (CanvasScheme.java). THE SCRIM'S COLOR IS NO OPAQUE ROLE AS THE THEME
// HOLDS IT — scrimBackground is black at an alpha of its own, 82 of 255 —
// AND IT CROSSES AS ONE: its color the `Scrim` role's word, its alpha
// dropped with every role's, and its strength this opacity alone, so the
// strength is stated once (the spec's "the scrim color role at an opacity
// of 32%", Elevation, Applying elevation, read); the alpha the library
// writes into the color is that same 32 %, round(255 · 0.32) = 82 — and
// THE THEME'S TWO SPATIAL SPRINGS, each its damping ratio and its stiffness
// as the theme's style holds them, read with the library's own reader
// (CanvasScheme.java), the canvas restating none — THE THEME'S MOTION
// SCHEME IS MATERIAL'S STANDARD (architect 2026-12-04: "adopt standard
// everywhere"; apk/res/values/hover.xml's Base.Theme.Warptempo owns the
// rule, CanvasScheme.send states the two pairs and their character): THE
// FAST, `motionSpringFastSpatial` (a small component's: a flag's corners,
// and a flag's width as it enters, exits and resizes and the lane's switch,
// FlagWidthMotions), and THE DEFAULT, `motionSpringDefaultSpatial` (architect
// 2026-12-03, "use material specs for the animation overshoot", answered by
// the theme's spring: the waveform's growth at MAGNIFY's edge, a key's
// camera move, the trim's scrim's edges, the two slides and a moved flag,
// each an animation that partially covers the screen;
// AppState::magnify_spring owns why) — and THE TEXT HIGHLIGHT'S
// OPACITY (architect 2026-12-03, the phase reset's lead-in band: "i like
// tonal band"; "prioritize material truthfulness"): the alpha the theme's
// android:textColorHighlight carries, over 255. THAT HIGHLIGHT IS NO OPAQUE
// ROLE EITHER, AND IT CROSSES AS THE SCRIM DOES: its color the
// `TextHighlight` role's word, its alpha dropped with every role's, and its
// strength this opacity alone, both the theme's (CanvasScheme.java reads
// the attribute and owns what it resolves to).
struct GuiCanvasScheme {
    std::array<uint32_t, kGuiSchemeRoleCount> rgb{};
    double hover_opacity   = 0.0;
    double pressed_opacity = 0.0;
    double dragged_opacity = 0.0;
    double disabled_container_opacity = 0.0;
    double disabled_content_opacity   = 0.0;
    double scrim_opacity   = 0.0;
    double fast_spatial_damping   = 0.0;
    double fast_spatial_stiffness = 0.0;
    double default_spatial_damping   = 0.0;
    double default_spatial_stiffness = 0.0;
    double text_highlight_opacity    = 0.0;
    uint32_t operator[](GuiSchemeRole r) const {
        return rgb[static_cast<std::size_t>(r)];
    }
};

// THE SCHEME'S ONE WRITE (render.cpp, beside the palette it fills): called by
// the native nativeCanvasScheme on the UI thread, before nativeCreate creates
// the loop thread — the thread's creation is the happens-before for every
// read, so no lock and no atomic. install_palette's start without it is a
// program bug, its one tripwire there.
void set_canvas_scheme(const GuiCanvasScheme& scheme);
// The scheme as sent, read on the loop thread (the write's happens-before
// above): THE DEFAULT SPATIAL PAIR'S FIVE READERS are the magnification's
// step (GuiInputHandler::step_magnify_spring), the camera's flight's
// (GuiInputHandler::step_camera_flight), the slide's
// (GuiInputHandler::step_canvas_slide), the trim's scrim's
// (GuiInputHandler::step_trim_scrim) and a moved flag's
// (GuiInputHandler::step_flag_widths, its moves); THE FAST PAIR'S TWO are a
// flag's corners' (GuiInputHandler::step_flag_corners) and its enter's,
// exit's, resize's and the lane's switch's (GuiInputHandler::step_flag_widths).
const GuiCanvasScheme& canvas_scheme();

// The canvas's row of tones: every sRGB word the canvas paints (0xRRGGBB),
// and the two tint percents. What reads each member and the role
// that fills it is told at its line of canvas_tones_from_scheme.
struct GuiThemeTones {
    uint32_t body_face;
    uint32_t ruler_dot;
    uint32_t ruler_text;
    uint32_t lane_face;
    uint32_t score_pane_face;
    uint32_t waveform_canvas;
    uint32_t waveform_ink;
    uint32_t waveform_core;
    uint32_t flag_fill;
    uint32_t flag_hover;
    uint32_t flag_pressed;
    uint32_t flag_dragged;
    uint32_t flag_text;
    uint32_t flag_text_inert;
    uint32_t flag_selected_fill;
    uint32_t flag_selected_hover;
    uint32_t flag_selected_pressed;
    uint32_t flag_selected_dragged;
    uint32_t flag_selected_text;
    uint32_t flag_selected_text_inert;
    uint32_t flag_selected_disabled_fill;
    uint32_t flag_selected_disabled_hover;
    uint32_t flag_selected_disabled_pressed;
    uint32_t flag_selected_disabled_dragged;
    uint32_t flag_selected_disabled_text;
    uint32_t flag_selected_disabled_text_inert;
    uint32_t flag_disabled_fill;
    uint32_t flag_disabled_hover;
    uint32_t flag_disabled_pressed;
    uint32_t flag_disabled_dragged;
    uint32_t flag_disabled_text;
    uint32_t lead_in_band;
    uint32_t playhead_handle;
    uint32_t playhead_line;
    uint32_t hover_line;
    uint32_t scanner;
    uint32_t sweep_highlight;
    uint32_t trim_scrim;
    // THE THREE PERCENTS, the two tints' — each the tint record's whole
    // percent (GuiCanvasSink::blended_rect) — and the scrim's, its switch's
    // strength (GuiCanvasSink::scrim): an opacity in hundredths,
    // nearbyint(opacity · 100) — Material's state-layer and scrim opacities
    // are whole percents (0.10 is 10, 0.32 is 32), and so is the text
    // highlight's emphasis (0.6 is 60: the alpha byte 153 over 255).
    int      sweep_highlight_percent;
    int      trim_scrim_percent;
    int      lead_in_band_percent;
};

// A STATE LAYER'S ALPHA BYTE: what Android makes of an opacity t on an opaque
// color — round(255 · t), as ColorStateList's android:alpha and
// MaterialColors.layer both do — so the canvas's hovered tone at 0.08 is the
// byte the chrome's hover layer composites with at its full opacity (0.2 of
// its lists' hovered alpha 0.40: round(round(255 · 0.40) · 0.2) = 20, as
// round(255 · 0.08) = 20; HoverLayer.java).
inline uint32_t state_layer_alpha_byte(double opacity) {
    const double a = std::floor(255.0 * opacity + 0.5);
    return static_cast<uint32_t>(a < 0.0 ? 0.0 : (a > 255.0 ? 255.0 : a));
}

// THE ROW'S ONE ARITHMETIC RULE, "X at t over Y": per channel
// Y + t · (X − Y), rounded half to even (nearbyint under the default
// rounding mode), t = aa / 255 for the alpha byte aa — a COMPOSITE (a state
// layer over a tone) is made here, once, never at a painter.
inline uint32_t layer_over(uint32_t x, uint32_t alpha_byte, uint32_t y) {
    const double t = static_cast<double>(alpha_byte) / 255.0;
    uint32_t out = 0;
    for (int shift = 16; shift >= 0; shift -= 8) {
        const double yc = static_cast<double>((y >> shift) & 0xFFu);
        const double xc = static_cast<double>((x >> shift) & 0xFFu);
        const double v  = std::nearbyint(yc + t * (xc - yc));
        out |= static_cast<uint32_t>(v) << shift;
    }
    return out;
}

// THE ONE MAPPING, role to tone (2026-11-30, from the rulings above and the
// approved real-tone mock), each line its role and why. Two members may
// hold one role and stay two: a tone is what it paints, not its value.
// Material's emphasis ladder for content on a surface steps down onSurface,
// onSurfaceVariant, outline, outlineVariant; a hovered tone is its
// container's content color as a state layer at the hover opacity over the
// container (the sweep highlight's pressed layer is a tint over what
// stands there, made at the list's blend, not a word of the row).
inline GuiThemeTones canvas_tones_from_scheme(const GuiCanvasScheme& s) {
    using R = GuiSchemeRole;
    const uint32_t hover = state_layer_alpha_byte(s.hover_opacity);
    const uint32_t pressed = state_layer_alpha_byte(s.pressed_opacity);
    const uint32_t dragged = state_layer_alpha_byte(s.dragged_opacity);
    const uint32_t disabled_container =
        state_layer_alpha_byte(s.disabled_container_opacity);
    const uint32_t disabled_content =
        state_layer_alpha_byte(s.disabled_content_opacity);
    // THE LANE'S TONE, its role and why at `lane_face` below, named once so
    // the erase under the lane and a disabled flag's fill over it read the
    // very word the lane wears.
    const uint32_t lane = s[R::Surface];
    // A DISABLED FLAG'S FILL, made once: on-surface at the disabled
    // container's opacity OVER THE LANE'S TONE, a solid word, so nothing
    // behind a flag shows through it (architect 2026-12-03).
    const uint32_t disabled_fill =
        layer_over(s[R::OnSurface], disabled_container, lane);
    return GuiThemeTones{
        // THE ERASE (render_background) and the palette's `face`: THE LANE'S
        // TONE. What the erase lays is what stands under the lane's rows:
        // on_redraw runs it over the exposed rect less the canvas's paint
        // area, which is the lane's rows, whose own ground (paint_ruler_row)
        // covers it on every frame class — and, while the score viewer's
        // page stands (the paint area empty), the whole surface, whose box
        // the page's hole then clears (lane and waveform rows alike) and
        // whose foot below the box the viewer's opaque row covers
        // (modal_box.h). So no erased pixel shows in the waveform's rows, and
        // a lane pixel the erase leaves bare wears the lane's own ground.
        .body_face = lane,
        // THE RULER'S DOTS, the slider's stop indicators borrowed for the
        // ruler's minors (render.h's kRulerDotU): colorOutline (architect
        // 2026-12-03), the ladder's step for a mark that reads under the
        // digits; the slider's own stop on its inactive track wears that
        // track's content color (the Sliders specs' tokens, read), which the
        // ruler has no track to carry.
        .ruler_dot = s[R::Outline],
        // THE RULER'S DIGITS: colorOnSurfaceVariant, Material's
        // lower-emphasis content.
        .ruler_text = s[R::OnSurfaceVariant],
        // THE LANE'S GROUND, both its strips, the ruler's and the flags':
        // colorSurface, THE ICON ROWS' TONE, the page's ground (the window
        // the rows show, Base.Theme.Warptempo.Window,
        // apk/res/values/themes.xml; architect 2026-12-04, the page on
        // surface: the spec's Color roles, read, "Surface: Default color for
        // backgrounds"), so the lane is SET OFF FROM THE WAVEFORM BY TONE
        // ALONE (architect 2026-12-03: "No border lines, that's good"; the
        // spec, Elevation, Applying elevation, read: "By default, Material
        // 3's surfaces use tonal difference to indicate separation"). TWO
        // GROUNDS STAND, the lane's and the waveform's (`waveform_canvas`
        // below), and no line between them.
        .lane_face = lane,
        // THE SCORE VIEWER'S FIELD round the page, over the lane's rows and
        // the waveform's alike (modal_box.h's box): the waveform's ground,
        // colorSurfaceContainerLow, the canvas's ground (2026-12-04, the
        // planner's pick, his to correct).
        .score_pane_face = s[R::SurfaceContainerLow],
        // THE WAVEFORM'S GROUND: colorSurfaceContainerLow, A CONTAINER LAID
        // ON THE PAGE (architect 2026-12-04, his pick of the full-page mocks
        // of the waveform as a container on the page on surface). A
        // BORROWING: Material has no waveform; the spec allows a container
        // role for hierarchy and does not ask for one (the spec's Color
        // roles, read: "Use surface roles for more neutral backgrounds, and
        // container colors for components like cards, sheets, and dialogs";
        // "Surface container low: Low-emphasis container color"; "Surface
        // container is the default role, but the others are especially
        // helpful for creating hierarchy and nested containers in layouts
        // for expanded screens").
        .waveform_canvas = s[R::SurfaceContainerLow],
        // THE WAVEFORM'S BARS, the plate's ink, the dark bar and the lit
        // outer (waveform_plate_inks): colorSecondary, the mock's default.
        .waveform_ink = s[R::Secondary],
        // MAGNIFY'S INNER BAR, THE CORE (waveform_plate_inks; architect
        // 2026-11-04, again 2026-12-03, render.h's THE CORE):
        // colorOnSecondary — it is drawn over the outer bar, which is
        // secondary, and onSecondary is the role Material gives a mark on
        // secondary; where a column stands wholly on one side of the channel's
        // zero the core can reach past the outer onto the ground (the one-sided
        // column, render_waveform_columns' declaration; the core program
        // draws the union, kListCoreFragmentShader).
        .waveform_core = s[R::OnSecondary],
        // A MARKER IS A FLAG, ITS SELECTION AN ICON BUTTON'S TOGGLE: THE
        // UNSELECTED LOOK THE TONAL TOGGLE'S, THE SELECTED LOOK THE FILLED
        // TOGGLE'S, THE SPEC'S ROLES BUT THE SELECTED DISABLED ONE'S (below)
        // (architect 2026-12-03: "just use the spec and let samsung fill in
        // their palette"; 2026-12-04, the unselected look, below; the Icon
        // buttons' tokens, read in the spec's pages in hand, Light, Default:
        // tonal, toggle, the unselected container #E8DEF8 and icon #4A4458,
        // the baseline's secondaryContainer and onSecondaryContainer; filled,
        // toggle, the selected container #6750A4 and icon #FFFFFF, primary
        // and onPrimary; the hovered state layer the icon's color at 0.08;
        // disabled, the container #1D1B20 at 0.1 and the icon #1D1B20 at
        // 0.38, onSurface both, in either set). Each hovered tone is the flag's content
        // color at the hover opacity over its fill, Material's hovered state
        // layer; the playhead's line under a selected flag wears that flag's
        // fill as painted (render.cpp's resolve_flag_face, paint_playheads). THE PRESSED AND THE DRAGGED FILLS (architect
        // 2026-12-03: "hover, pressed, dragged are Material's state layers
        // (8, 10, 16 % of the content's color over the container)"; the
        // spec's States, state layers, read: "Hover +8% opacity", "Press +10%
        // opacity", "Drag +16% opacity"): each look's content color at the
        // press's and the drag's opacity over its fill, the same rule as the
        // hover's. An INERT segment (a tie follower's bound
        // cells, architect 2026-09-19) wears its flag's text at the disabled
        // content's opacity over the flag's fill, Material's disabled
        // content on that container.
        // AN UNSELECTED ENABLED FLAG (and the history view's added and
        // changed items, and an unselected trim flag with its stem):
        // colorSecondaryContainer, its text colorOnSecondaryContainer — THE
        // TONAL TOGGLE ICON BUTTON'S OWN UNSELECTED ROLES (architect
        // 2026-12-04, on the page on surface: "7 but then we should make
        // enabled unsel a brighter color, no? what does the spec say?"; shown
        // the tonal toggle's unselected pair, "tonal. ok to build"). The Icon
        // buttons' tokens, read in the spec's pages in hand (the tonal set,
        // Light, Default): "Icon button tonal container color - toggle
        // (unselected)" #E8DEF8 and "Icon button tonal icon color - toggle
        // (unselected)" #4A4458, the baseline's md.sys.color.secondary-container
        // and md.sys.color.on-secondary-container (Material Components 1.14.0,
        // read: m3_ref_palette_secondary90 and, in light,
        // Base.Theme.Material3Expressive.Light's colorOnSecondaryContainer
        // m3_ref_palette_secondary30; in dark the fill secondary30 4A4458
        // and the text secondary90 E8DEF8); the token pages carry the light
        // values alone.
        // A RECORDED CHOICE: the unselected look is the tonal toggle's and
        // the selected look the filled toggle's (below): the filled toggle's
        // own unselected container, surface container, is a neutral chip
        // barely off the lane's surface and, on Google's baseline in dark,
        // fainter than a disabled flag, where the tonal container carries the secondary's hue (in
        // dark also a step of lightness over the disabled fill; in light the
        // two stand near one lightness and part by hue and by their text);
        // the Icon buttons' Specs (read) admit another pair: "Other color roles
        // can be used as long as the container and text have a 3:1 contrast
        // ratio."
        .flag_fill = s[R::SecondaryContainer],
        .flag_hover = layer_over(s[R::OnSecondaryContainer], hover,
                                 s[R::SecondaryContainer]),
        .flag_pressed = layer_over(s[R::OnSecondaryContainer], pressed,
                                   s[R::SecondaryContainer]),
        .flag_dragged = layer_over(s[R::OnSecondaryContainer], dragged,
                                   s[R::SecondaryContainer]),
        .flag_text = s[R::OnSecondaryContainer],
        .flag_text_inert = layer_over(s[R::OnSecondaryContainer],
                                      disabled_content,
                                      s[R::SecondaryContainer]),
        // A SELECTED ENABLED FLAG (architect 2026-12-03: "we should start
        // with selected markers get the accent blue. that's certain.";
        // and the history view's selected items): colorPrimary, its text
        // colorOnPrimary.
        .flag_selected_fill = s[R::Primary],
        .flag_selected_hover =
            layer_over(s[R::OnPrimary], hover, s[R::Primary]),
        .flag_selected_pressed =
            layer_over(s[R::OnPrimary], pressed, s[R::Primary]),
        .flag_selected_dragged =
            layer_over(s[R::OnPrimary], dragged, s[R::Primary]),
        .flag_selected_text = s[R::OnPrimary],
        .flag_selected_text_inert =
            layer_over(s[R::OnPrimary], disabled_content, s[R::Primary]),
        // A SELECTED DISABLED FLAG (architect 2026-12-04, on his glass: "if
        // I select multiple markers, some disabled and some enabled, and then
        // I hit disable, I can't tell which is which ... A disabled selected
        // marker should look different"; the full-page mocks approved, "I
        // approve the mocks. 47 and 48."): colorPrimaryContainer, its text
        // colorOnPrimaryContainer. A BORROWING: Material pairs a container
        // role with its on-container role (the spec's Color roles page,
        // read: "Primary container: Standout fill color against surface, for
        // key components like FAB"; "On primary container: Text and icons
        // against primary container"; "Container – Roles used as a fill color
        // for foreground elements like buttons"), and its spec has no state
        // "selected and disabled, yet pressable" — a disabled marker here is
        // inert to the engine and takes every press — so the selected
        // disabled flag wears the nearest role of the accent's own family,
        // the selection still read as the accent's, the disabled set off by
        // the container's lesser emphasis. Its state layers are its content
        // color's, as every row's.
        .flag_selected_disabled_fill = s[R::PrimaryContainer],
        .flag_selected_disabled_hover = layer_over(
            s[R::OnPrimaryContainer], hover, s[R::PrimaryContainer]),
        .flag_selected_disabled_pressed = layer_over(
            s[R::OnPrimaryContainer], pressed, s[R::PrimaryContainer]),
        .flag_selected_disabled_dragged = layer_over(
            s[R::OnPrimaryContainer], dragged, s[R::PrimaryContainer]),
        .flag_selected_disabled_text = s[R::OnPrimaryContainer],
        .flag_selected_disabled_text_inert =
            layer_over(s[R::OnPrimaryContainer], disabled_content,
                       s[R::PrimaryContainer]),
        // AN UNSELECTED DISABLED FLAG (and the history view's unselected
        // removed items): Material's disabled state (architect 2026-12-03: "disabled
        // markers are inoperable to the engine not the user, so it's
        // consistent, if perhaps at a stretch"), colorOnSurface at the
        // disabled container's opacity over the lane's tone (`disabled_fill`
        // above), its text colorOnSurface at the disabled content's opacity
        // over that fill. It is operable, so it hovers, is pressed and is
        // dragged as the others are: its content's color at each state's
        // opacity over its fill.
        .flag_disabled_fill = disabled_fill,
        .flag_disabled_hover =
            layer_over(s[R::OnSurface], hover, disabled_fill),
        .flag_disabled_pressed =
            layer_over(s[R::OnSurface], pressed, disabled_fill),
        .flag_disabled_dragged =
            layer_over(s[R::OnSurface], dragged, disabled_fill),
        .flag_disabled_text =
            layer_over(s[R::OnSurface], disabled_content, disabled_fill),
        // THE PHASE-RESET LEAD-IN BAND (paint_phase_reset_lead_in_band;
        // architect 2026-12-03: "i like tonal band"): the theme's text
        // highlight, android:textColorHighlight, at its own alpha over
        // whatever stands there — Material's and Android's mark for a
        // selected span of content (the tint an editor's selected text wears
        // in this app), borrowed for a span of audio: from the reset's place
        // to where its onset is full.
        .lead_in_band = s[R::TextHighlight],
        // THE PLAYHEAD'S BAR IN THE LANE: colorOnSurface, the line's role.
        .playhead_handle = s[R::OnSurface],
        // THE PLAYHEAD'S LINE ON THE WAVEFORM: colorOnSurface, the mock's
        // default — under a selected flag it rests on, that flag's fill as
        // painted instead (paint_playheads).
        .playhead_line = s[R::OnSurface],
        // THE WAVEFORM'S HOVER LINE AND ITS BAR IN THE LANE:
        // colorOutline — one step under the playhead on the emphasis ladder
        // ("an even more dark and faint version of the playhead stem",
        // architect 2026-11-21); onSurfaceVariant stands only one step of
        // ten tones under onSurface in Material's own rule (dark 80 against
        // 90, MaterialDynamicColors) and a system palette may give it the
        // very tone of onSurface, outline three steps (60), so the step
        // under the playhead that reads is outline.
        .hover_line = s[R::Outline],
        // THE SCANNER AND THE ZOOM ANCHOR'S STEM: colorOnSurface — a mark
        // that must read on a light and a dark ground takes an "on" role.
        .scanner = s[R::OnSurface],
        // THE SWEEP HIGHLIGHT's layer (paint_sweep_highlight): colorOnSurface
        // at the press opacity over whatever stands there — the swept span is
        // the surface under a held pointer, Material's pressed state layer.
        .sweep_highlight = s[R::OnSurface],
        // THE TRIM'S SCRIM over the waveform outside the trim, target view
        // alone (paint_trim_scrim; architect 2026-12-03: "Perhaps just the
        // scrim itself would be enough. Yes, that seems to be the material
        // way"): the scrim role at the scrim's opacity over whatever stands
        // there — Material's scrim, borrowed from beneath modals (the spec's
        // "Use the scrim beneath elements like modals and expanded
        // navigation menus") to dim audio that stays usable.
        .trim_scrim = s[R::Scrim],
        .sweep_highlight_percent =
            static_cast<int>(std::nearbyint(s.pressed_opacity * 100.0)),
        .trim_scrim_percent =
            static_cast<int>(std::nearbyint(s.scrim_opacity * 100.0)),
        .lead_in_band_percent = static_cast<int>(
            std::nearbyint(s.text_highlight_opacity * 100.0)),
    };
}
