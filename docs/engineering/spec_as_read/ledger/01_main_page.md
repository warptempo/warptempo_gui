# Ledger 01: the main page's chrome

> WRITTEN 2026-12-01 FOR A CUSTOM-DRAWN REBUILD OF THE CHROME THAT WAS LEFT ON 2026-12-02 (`../README.md`, read it
> first). What stands is the reading: each Spec table with its sources. A sentence about what "the rebuild" draws,
> a "Round", or "frozen" is that plan's and binds nothing; the chrome is the port's Material components.

Ledger section written for the custom rebuild (left 2026-12-02). Every number says its source and whether it was READ:
`spec: <file> p.<n>` (Material 3 written spec in `tmp/reply_specs/reply_to_mac_specs_2026-12-01/specs/`, the
Expressive figure unless said), `tokens: <file>` (the page's token table text), `library: <resource>` (Material
Components 1.14.0, unzipped and read), `platform: <class>` (AOSP; READ where a copy is in hand, else "recalled, not
read"), `port:` (the code at HEAD `ae03f145`), `glass:` (the reference captures `tmp/reply_ppp/set/`, measured on the
PNGs with a stdlib PNG reader, geometry only; dumps' bounds in device px, 2 px = 1 dp; a text's px size is its
sp x 2 x 1.08). Colors are ROLES of Google's dark TonalSpot scheme (seed hue 269); no capture hex is used.

Units: dp for every length; sp for type (the tablet's font scale 1.08 applies to sp only). "Full" = 50 % of the
shorter side.

---

## 1. The key (standard icon button, small, toggle where it can stand lit)

### 1.1 Where the app uses it
- The top row and the bottom row of the main page (every plain key, the four family keys, the history view's
  stand-ins), and the same key on the score viewer's row (CLAUDE.md "The page", "Keys"). Other surfaces' keys (the
  render player's foot, the presets' foot) reuse this component; their ledgers own their rows.
- Captures: 01a (rest, lit Magnify and lit Play Mode family, disabled Save / Undo / Redo / Clipboard / Inherit /
  Jump / Edit / Value Drag / Down / Up), 01b, 02 (history view), 04b (the hover layer on Save), 14.

### 1.2 Spec

| Item | Value | Source |
|---|---|---|
| Size | Small (default): container 40 x 40 dp, FIXED | tokens: icon_buttons_specs_tokens.txt "Icon button - Size - Small" (container height 40dp); spec: icon_buttons_specs p.20 (B row: 40 x 40) READ |
| Icon | 24 dp | same token set (small icon size 24dp) READ |
| Leading / trailing space (default width) | 8 dp / 8 dp | same token set READ |
| Target | 48 x 48 dp required for XS and S | spec: icon_buttons_specs p.20-21 READ. RULED OUT by the architect (below) |
| Shape, unselected (round) at rest and hovered | Full (20 dp radius on 40 dp) | spec: icon_buttons_specs p.22 table "A. Round button: Full" READ |
| Shape, selected toggle at rest and hovered | Square, 12 dp corners ("toggle icon buttons also change the resting shape from round (unselected) to square (selected) by default") | spec: icon_buttons_specs p.18 text, p.19 figure, p.22 table "B. Square button S: 12dp" READ |
| Shape, pressed (any) | 8 dp corners ("Both round and square icon buttons should have the same pressed shape radius") | spec: icon_buttons_specs p.18, p.22 table "C. Pressed state S: 8dp" READ |
| Shape morph motion | Spring, damping ratio 0.9, stiffness 1400 | tokens: "Icon button small shape spring animation damping 0.9 / stiffness 1400" READ |
| Container color (standard style), every state | none: "The standard icon button's container is invisible at rest, but visible when the state layer is applied" | spec: icon_buttons_specs p.15 READ |
| Icon color, default (non-toggle) | on-surface-variant | spec: icon_buttons_specs p.8 table "Standard icon: On surface variant" READ; tokens "Icon button icon color" READ |
| Icon color, toggle unselected | on-surface-variant | same READ |
| Icon color, toggle selected | primary | same READ |
| Icon color, disabled (selected or not) | on-surface at 0.38 | tokens "Icon button disabled icon color / opacity 0.38" READ (no separate selected-disabled token) |
| Hover state layer | content color at 8 % (on-surface-variant; primary when selected) | tokens "hovered state layer color / opacity 0.08" READ; spec: icon_buttons_specs p.16-17 READ |
| Pressed state layer | content color at 10 % | tokens "pressed state layer opacity 0.1" READ |
| Focus | 10 % layer + 3 dp ring at 2 dp offset | tokens (deprecated set: indicator 3dp / offset 2dp) READ. NOT DRAWN: no keyboard |
| Disabled | no state layers at all ("A disabled button doesn't inherit hover or other state layers") | spec: states_applying-states p.5-6 READ |
| Icon face | "Default icon buttons should use filled icons. Toggle buttons should use an outlined icon when unselected, and a filled version of the icon when selected." | spec: icon_buttons_guidelines.txt (Icon section) READ |
| Hover behavior | "On hover, the icon button displays a tooltip describing its action" | spec: icon_buttons_guidelines.txt (Hover) READ |
| Overflow key | "Don't use toggle icon buttons for actions that don't have a selected state, such as an icon button for an overflow menu" | spec: icon_buttons_guidelines.txt (Selection) READ |
| Elevation | none (level 0) | library: Widget.Material3Expressive.Button.IconButton elevation m3_sys_elevation_level0 READ; spec silent |

THE PRESS MORPH ON A KEY WITH NO CONTAINER (the question asked): the container shape morphs exactly as on a filled
button (Full or 12 dp to 8 dp), but the container is transparent, so the morph is seen ONLY through what is clipped to
that shape: the hover layer and the press wave (section 7). On the pen, the hover layer is already exiting at the
press (the platform ends hover before the tip's down; HoverLayer's head), so what the eye sees is the press wave,
clipped to a shape that springs from a 40 dp circle (or the lit key's 12 dp square) toward an 8 dp rounded square,
and springs back at the lift. spec: icon_buttons_specs p.16-17 (standard states: the pressed column shows the 8 dp
rounded square, the hovered column a circle unselected and a rounded square selected) READ.

### 1.3 Library (where the spec is silent or the library differs)

| Item | Library value | Resource |
|---|---|---|
| Shape state list | pressed -> containerShapePressed (Corner.Small 8 dp); checkable+checked -> containerShapeChecked (Corner.Medium 12 dp); else containerShapeDefault (Full) | library: xml/m3expressive_button_shape_state_list; SizeOverlay.Material3Expressive.Button.IconButton.Small; m3_sys_shape_corner_value_small 8dp / medium 12dp READ (agrees with spec) |
| Corner spring | the theme's motionSpringFastSpatial; under Theme.Material3Expressive.* = Motion.Material3.Spring.Expressive.Fast.Spatial: damping 0.6, stiffness 800 | library: MaterialButton.createSpringForce (javap of classes.jar), Base.Theme.Material3Expressive.Dark, m3_sys_motion_expressive_spring_fast_spatial_* READ. DIFFERS from the spec token (0.9 / 1400 = the library's Standard.Fast.Spatial) |
| Ripple color list | uncheckable: colorOnContainer at pressed 0.10 / hovered 0.40 / default 0.16 (v28+); checked: colorOnContainerChecked same alphas; unchecked: colorOnContainerUnchecked | library: color/m3_button_ripple_color_selector, values-v28 m3_sys_state_* READ (0.40 / 0.16 are the patterned ripple's inputs, x 0.2 = 8 % / 3.2 %, section 7) |
| Standard overlay | container transparent; on-container on-surface-variant; checked primary; unchecked on-surface-variant | library: ThemeOverlay.Material3Expressive.Button.IconButton.Standard, m3_comp_icon_button_standard_* macros READ |
| Disabled foreground | colorOnSurface at material_emphasis_disabled 0.38 (first item of the selector, so a checked disabled key is on-surface 38 %) | library: color/m3_button_foreground_color_selector READ |
| Min size, insets | 48 dp min width/height; 4 dp insets | library: m3expressive_btn_min_*, SizeOverlay ...IconButton.Small containerInset* READ (set to 0 by the port, ruled) |

### 1.4 As built on glass
- Cell 80 x 80 px = 40 x 40 dp, every key (glass: 01a dump, e.g. key_save [373,60][453,140]). Icon box 24 dp centered,
  8 dp padding each side (port: SizeOverlay padding 8 + insets 0; glass: the Save glyph's ink 395..431 x 82..118 px,
  the save symbol's own 18 x 18 dp drawing inside the 24 dp box at (3,3)).
- Unlit keys wear the OUTLINED face (port: tools/icons/import_material_symbols.py: outlined for every key, filled only
  for `lit` glyphs, swapped by ic_<glyph>_toggle.xml while checked).
- Lit key (Magnify, the Play Mode family key in 01a): the filled face in primary, no container (glass: 01a).
- Disabled: on-surface 38 % glyph (glass: Save, Undo, Redo in 01a).
- Hover (04b, a uinput stylus over Save): the layer fills the whole 40 dp circle (glass: the disc's bbox exactly
  [373,60][453,140]).
- The family key wears its lit member's drawing (port: MainPageSurface.Family.apply; CLAUDE.md "The families").
- The three-dot key is checkable and wears the Score drawing, lit, while the score viewer stands (glass: 14).

### 1.5 Discrepancies (port against spec) and which side the rebuild takes
- Touch target / 48 dp minimum: port none, spec 48 dp. Rebuild: the port's (RULED, stock_deviations.md "A key's touch
  target": "I don't use touch. So I use the pen always. So we can remove anything that's designed for touch padding.").
- Corner spring: port (library) 0.6 / 800 Expressive fast spatial, spec 0.9 / 1400. Rebuild: the spec's.
- Unlit (non-toggle) keys' face: port outlined, spec FILLED ("Default icon buttons should use filled icons"). Rebuild:
  the spec's by the order of authority, but it changes every plain key's look: OPEN for the architect (see Open
  questions 1).
- Toggle keys (lamps, openers) unselected: outlined, selected filled: port = spec.
- The three-dot key made a toggle (checked, wearing Score): spec says the overflow is never a toggle. And a family key
  that changes its drawing to its lit member's: the menus' spec says "Choosing a menu option doesn't change the icon
  generating the menu" (section 4). Both are the architect's family rule (CLAUDE.md "The families"): OPEN 2.
- Focus ring: not drawn (no keyboard; stock_deviations.md "Keyboard focus's layer"). Rebuild: none.

### 1.6 Drawing recipe
- Cell: 40 x 40 dp, laid cell against cell (section 2). Icon box: 24 x 24 dp at (8, 8) inside the cell. Glyph: the
  Material Symbols drawing (Outlined, weight 400, optical size 24, the pinned commit of the importer), FILL 0 for an
  unlit toggle key, FILL 1 for a lit key; non-toggle keys per OPEN 1.
- Container: never painted. Container SHAPE (used only to clip the state layers and the wave):
  - unlit (or non-toggle): rounded rect 40 x 40, radius 20 (circle);
  - lit: radius 12;
  - pressed (lit or not): radius 8.
  - Every radius change runs a spring on the corner radius: damping ratio 0.9, stiffness 1400 s^-2 (unit mass),
    retargeted from the current radius AND velocity when the target changes mid-flight; settles in about 120 ms with
    no visible overshoot. A lit-state change (checked flip) springs 20 <-> 12 the same way.
- Glyph color: unlit on-surface-variant; lit primary; disabled (lit or not) on-surface at 38 % alpha (the lit key keeps
  its FILLED face, in the disabled color: "lit and inert").
- State layers (section 7): hover = glyph color at 8 %, pressed wave = glyph color at 10 %, both clipped to the current
  shape; none while disabled. A key disabled while hovered drops its layer at once.
- The glyph and its color change instantly at a lit flip (no cross-fade; spec silent, library selector instant).

---

## 2. The two key rows

### 2.1 Where the app uses it
The main page's top row and bottom row (CLAUDE.md "The page"; port: apk/res/layout/main.xml). Captures 01a, 01b, 02
(history view seats), 14 (the score viewer's 64 dp row over the bottom row: owned by the score viewer's ledger).

### 2.2 Spec (nearest components; none is a 40 dp row)

| Item | Value | Source |
|---|---|---|
| Nearest for the TOP row (a title + actions at the top): small app bar | height 64 dp; left / right padding 4 dp; icon spacing 0 dp (icons cell against cell); icon 24 dp in 48 dp targets; title Title Large starting right after the leading 48 dp button box | tokens: app_bars_specs_tokens.txt "App bar - Common", "App bar - Size - Small" READ; spec: app_bars_specs p.20 figure READ |
| Small app bar colors | container surface; on scroll surface-container; title on-surface; leading icon on-surface; trailing icons on-surface-variant | tokens: app_bars_specs_tokens.txt "App bar - Common" READ; spec: app_bars_specs p.17 ("On scroll, the container changes color to surface container") READ |
| Nearest for the BOTTOM row: docked toolbar | height 64 dp; leading / trailing padding 16 dp; space between actions 4 dp min, 32 dp max; container surface-container (standard color) | tokens: toolbars_specs_tokens.txt "Toolbar - Docked", "Toolbar - Color - Standard" READ; spec: toolbars_specs.txt Measurements ("all toolbars are 64dp high ... minimum outside padding of 16dp") READ |
| Title Large (the piece's name if read as an app bar title) | 22 sp, line 28 sp, weight 400, tracking 0 | library: TextAppearance.M3.Sys.Typescale.TitleLarge READ (typography_type-scale-tokens not opened for this; library agrees with the recalled spec) |
| Body Large (the port's timestamp) | 16 sp, line 24 sp, weight 400, tracking 0.5 sp (0.03125 em) | library: TextAppearance.M3.Sys.Typescale.BodyLarge READ |

### 2.3 Library
No row component is used by the port; the rows are LinearLayouts of keys (port: main.xml). The score row borrows the
docked toolbar's 64 dp by reference (library: m3_comp_toolbar_docked_container_height).

### 2.4 As built on glass (01a dump, px; dp = px / 2)
- Status bar 0..60 px (30 dp); TOP ROW 60..140 (40 dp); canvas 140..1264; BOTTOM ROW 1264..1344 (40 dp); navigation
  bar 1344..1440 (48 dp).
- Ground: both rows paint nothing; they show the window's background, surface-container-highest (port: themes.xml
  `android:windowBackground ?attr/colorSurfaceContainerHighest`; the system bars wear the same role).
- Top row, left to right: 4 dp padding (Open at x 8 px); Open 40 dp; 16 dp margin; THE PIECE'S NAME from x 120 px (60 dp),
  weight 1 (takes the rest), Title Large, one line, end ellipsis, on-surface (port: main.xml, themes.xml); then the
  plain keys as one run, cell against cell (Save at 373 px ... History ending 1653 px); 8 dp; pair Source/Target
  1669..1833 (82 dp = 40 + 2 + 40); 8 dp; pair Warp/Phase 1849..2013; 8 dp; pair A/B 2029..2200 (85.5 dp = 42 + 2 +
  41.5); 8 dp; the three-dot key 2216..2296; 4 dp padding to 2304.
- Piece name: TextView 120..373 x 69..131 px (31 dp tall); ink cap height 34 px -> em 47.5 px = 22 sp x 1.08 x 2.
- Bottom row: 16 dp padding then THE TIMESTAMP (TextView x 32 px, 1281..1327 = 23 dp tall, Body Large, one line, no
  ellipsis set, on-surface; ink digits 25 px tall -> em about 35 px = 16 sp), weight 1; then flush right one run of
  keys ending at 2296 px; 4 dp end padding.
- History view (02): the stand-ins take their seats; the piece's name grows to 789 px; the three-dot group is hidden
  and the tab pair moves to the end (2125..2296).
- Score viewer (14): its row bottom_score 1216..1344 px (64 dp) stands over the bottom row and the canvas's last
  24 dp.

### 2.5 Discrepancies
- Height 40 dp against 64 dp (app bar, docked toolbar): RULED (stock_deviations.md "A key's touch target": rows 40 dp;
  CLAUDE.md "THE LAYOUT"). Rebuild: 40 dp.
- Ground surface-container-highest against the app bar's surface / the docked toolbar's surface-container: RULED
  (stock_deviations.md "The ground": "the slate is sort of like the setting, and then the black is the foreground").
  Rebuild: surface-container-highest for both rows and both system bars.
- Bottom row padding 16 dp start (timestamp) / 4 dp end against the docked toolbar's 16 / 16: the row is not a docked
  toolbar (no component stands); the port's numbers are its own. Rebuild: keep the port's (no ruling needed; it is
  layout, not a component).
- Title start: port 60 dp from the edge (4 + 40 + 16); the small app bar's figure starts the title right after the
  leading button's box (4 + 48 = 52 dp with a 48 dp box, glyph-to-title about 12 dp). With the 40 dp key the spec
  reading gives 44 dp (glyph-to-title 8 dp) or, keeping the spec's visual 12 dp from the glyph, 48 dp. OPEN 3.
- Leading icon color: app bar spec gives the leading icon on-surface, trailing on-surface-variant; the port gives Open
  on-surface-variant like every key. Rebuild: OPEN 3 (the row is not an app bar; recommend one color for every key,
  on-surface-variant, the icon button's own role).
- Gaps: the plain keys stand as one run with no gap (RULED 2026-12-01, closed_questions: "gaps between the groups of
  plain keys"); 8 dp before each pair and the three-dot key (RULED, CLAUDE.md "THE TOP ROW").

### 2.6 Drawing recipe
- Window: status bar 30 dp and navigation bar 48 dp are the system's, both on surface-container-highest.
- Top row: y 0..40 dp below the status bar, ground surface-container-highest, no divider, no elevation.
  Content, start to end: 4 dp; Open (key); 16 dp (OPEN 3); piece's name in Title Large (22 sp / 28 sp / 400 / 0),
  on-surface, start-aligned, vertically centered on the row's center, single line, clipped with an end ellipsis
  ("..." U+2026) when wider than its slot; the slot is everything between Open + 16 dp and the first shown key;
  then the shown plain keys cell against cell; then for each shown pair: 8 dp + the pair (section 3); then 8 dp + the
  three-dot key; 4 dp.
- Bottom row: y = window bottom minus 48 dp minus 40 dp, 40 dp tall, same ground. 16 dp; timestamp in Body Large
  (16 sp / 24 sp / 400 / 0.5 sp), on-surface, start-aligned, vertically centered, single line (empty with no piece);
  then flush right the shown keys cell against cell; 4 dp.
- A hidden key or group takes no room (CLAUDE.md "IN THE HISTORY VIEW").
- The rows never change height; the page never relays the canvas between them (the system moves its size for a moment at a wake, and the frame after each resize is painted whole at the size as it stands, 2026-12-05).

---

## 3. The pairs (connected button groups, single selection required)

### 3.1 Where the app uses it
Top row: Source / Target, Warp / Phase Reset (glyph members), A / B (letter members) (CLAUDE.md "THE PAIRS").
Captures 01a, 01b (crop shows the shapes), 02, 14.

### 3.2 Spec

| Item | Value | Source |
|---|---|---|
| Group | connected button group, size S: container height 40 dp; 2 dp between members | tokens: button_groups_specs_tokens.txt "Button group connected - Size - Small" READ; spec: button_groups_specs p.13-14 READ |
| Outer corners | Full (round group) | spec: button_groups_specs p.14 ("The outer shape is fully round") READ |
| Inner corners, rest (unselected) | 8 dp | tokens "connected small inner corner size 8dp"; spec p.14 "S: 8dp" READ |
| Inner corners, pressed | 4 dp | tokens "pressed inner corner size 4dp" READ |
| Inner corners, selected | 50 % (the selected member becomes fully round) | tokens "selected inner corner size 50%" READ; spec: button_groups_specs p.12 figure (selected member a full pill) READ |
| Selected + pressed | inner corners 4 dp (figure: the pressed selected member squares up) | spec: button_groups_specs p.12 figure 4 READ; library order agrees (below) |
| Selection interaction | "Connected button groups don't add any interaction between buttons when selected or activated. They only affect the shape of the button being selected" (no width change) | spec: button_groups_specs p.8 READ |
| Minimum width | "Extra small and small connected button groups have 48dp target areas and a minimum width of 48dp" | spec: button_groups_specs p.15 READ |
| Group color | none: "Button groups have no color properties"; colors are the members' | spec: button_groups_specs p.6 READ |
| Member color style (as the port picks: tonal toggle) | unselected: container secondary-container, content on-secondary-container; selected: container secondary, content on-secondary | spec: icon_buttons_specs p.8 table (Tonal) READ; tokens "Icon button - Color - Tonal" READ |
| Disabled member | container on-surface at 10 %, content on-surface at 38 % | tokens "Icon button tonal disabled container opacity 0.1 / icon opacity 0.38" READ |
| Selected + disabled | "n/a" in the spec's figure | spec: button_groups_specs p.10 (selected column, row 2 "n/a") READ |
| Hover / pressed layers | content color at 8 % / 10 % over the container | tokens (tonal hovered / pressed) READ |
| Glyph member size | small icon button: 40 x 40 dp, 24 dp icon | section 1 |
| Letter member | a small (label) button: 40 dp tall; label Label Large | spec Buttons page NOT IN HAND; library below |
| Shape spring | small icon button token 0.9 / 1400 (section 1) | tokens READ |

### 3.3 Library
- Group: Widget.Material3Expressive.MaterialButtonGroup.Connected: spacing 2 dp
  (m3_comp_button_group_connected_small_between_space), group shape Full, buttonSizeChange @null (no width
  interaction); innerCornerSize = xml/m3expressive_connected_buttons_inner_corner_size_state_list: checkable+pressed
  4 dp (shapeCornerSizeExtraSmall), checked 50 %, else 8 dp (shapeCornerSizeSmall) READ.
- Outer corners: the first / last child take the GROUP's shape (Full) on their outer side and the inner state list on
  their inner side (library: MaterialButtonGroup.updateChildShapes / getOriginalStateListShapeBuilder, javap READ),
  so the outer corners stay Full through press and selection.
- Members: Widget.Material3Expressive.Button.IconButton.Tonal -> ThemeOverlay.Material3Expressive.Button.Tonal:
  colorContainer / Unchecked secondary-container, colorContainerChecked secondary, colorOnContainer / Unchecked
  on-secondary-container, colorOnContainerChecked on-secondary READ.
- Disabled container: on-surface at material_emphasis_disabled_background 0.12 (library: color/
  m3_button_background_color_selector READ); DIFFERS from the spec's 0.10.
- Letter member: Widget.Material3Expressive.Button.TonalButton, SizeOverlay.Material3Expressive.Button.Small: padding
  16 dp start / end, 10 dp top / bottom, label m3_comp_button_small_label_text = Label Large: 14 sp, line 20 sp,
  weight 500 (plain medium), tracking 0.1 sp (0.00714286 em) READ.

### 3.4 As built on glass (01b crop measured)
- Glyph members 40 x 40 dp; gap 4 px = 2 dp (key_source [1669..1749], key_target [1753..1833]).
- Unselected member (Source, Warp, A): outer side Full (inset 28 px on the first row of pixels), inner side a corner
  of about 16 px = 8 dp. Selected member (Target, Phase, B): a full circle / pill (glass: 01b scan rows 61..100).
- Unselected container a darker tone than the selected one (tonal toggle), as the roles say.
- Letter members: A 84 px = 42 dp, B 83 px = 41.5 dp (content-sized: 16 + 10 + 16 dp); letter ink cap height 23 px,
  about 14 sp. The two halves of the tab pair are not equal (42 / 41.5 dp) and not equal to the glyph pairs' 40 dp.
- Press on the lit member: the view shows the stock press (it is enabled, checked); the native side ignores the tap
  (CLAUDE.md "THE PAIRS").

### 3.5 Discrepancies
- Disabled container 12 % (library) against 10 % (spec). Rebuild: 10 %.
- Shape spring 0.6 / 800 (library under Expressive) against 0.9 / 1400. Rebuild: 0.9 / 1400.
- Member width 40 dp / 42 / 41.5 dp against the connected group's 48 dp minimum. The 48 dp minimum is stated with the
  48 dp target; the architect's ruling removed touch padding. OPEN 4 (recommend: all six members 40 x 40 dp, the
  letters drawn centered in a 40 dp cell, for symmetry; "SYMMETRY is strict", CLAUDE.md).
- A press on the lit member selects nothing: RULED ("The view pairs pop, let's follow the spec"; a single selection
  required). The press visuals still show (spec p.12 selected "Pressed" state).
- Selected + disabled: spec "n/a". Rebuild: disabled colors, the selected SHAPE (inner corners Full) and the filled
  glyph kept (the library's behavior on glass under a modal: state_checked kept, colors disabled). OPEN 5 only if the
  architect wants another reading; otherwise take this.

### 3.6 Drawing recipe
- Pair = member, 2 dp, member; total 82 dp for glyph pairs; height 40 dp; each pair preceded by 8 dp (section 2).
- Member container: rounded rect, per corner:
  - outer side (first member's left two corners, last member's right two): radius 20 (Full), always;
  - inner side: 8 at rest unselected; 20 (Full) at rest selected; 4 while pressed (selected or not);
  - each inner radius springs to its target, damping 0.9, stiffness 1400, retargeted with its velocity.
- Container color: unselected secondary-container; selected secondary; disabled on-surface at 10 % (selected or not).
  Color changes are instant.
- Content: glyph members, the 24 dp glyph centered (outlined unselected, filled selected); letter members, "A" / "B"
  in Label Large (14 sp / 20 sp / 500 / 0.1 sp), centered (OPEN 4 for the width). Content color: unselected
  on-secondary-container; selected on-secondary; disabled on-surface at 38 %.
- State layers (section 7): hover = content color at 8 % over the container, in the member's current shape; press
  wave = content color at 10 %, clipped to the member's current shape. No layers while disabled.
- A press on the lit member: full press visuals (shape to 4 dp inner, wave), no act.

---

## 4. The menus (the four families)

### 4.1 Where the app uses it
Play Mode (Normal, Follow, Restrict: a radio), Iterations (BPM Iterations, Grid Iterations a checkable lamp, Flatten,
Flatten into One; disabled items), Phase Reset Clipboard (Copy, Paste, Paste Their State), the three-dot menu
(Settings, Score) (CLAUDE.md "THE FAMILIES"). Captures 03a, 03b, 03c, 03d.

### 4.2 Spec: Material 3 Expressive VERTICAL MENU, standard colors

| Item | Value | Source |
|---|---|---|
| Variant | vertical menu ("recommended for new designs"); the baseline menu "doesn't have the latest shapes, color styles, selection states, and motion" | spec: menus_specs p.2-3, p.18 READ |
| Container color | surface-container-low | spec: menus_specs p.13 figure, role 4 READ; tokens "Menus - Color - Standard": container #F7F2FA (= the light baseline's surface-container-low) READ |
| Container shape | 16 dp corners (one group) | spec: menus_specs p.17 measurement figure ("16" at the group's corner) READ (the token is a swatch only) |
| Group padding | 2 dp top and bottom | tokens "Menu group padding 2dp" READ; figure "2" READ |
| Item inset from the container's sides | 4 dp | spec: menus_specs p.17 figure ("4" each side) READ |
| Gap between groups | 2 dp (not used: our menus are one group, no dividers) | tokens "Menu gap 2dp" READ |
| Container elevation | a shadowed swatch; number not printed | tokens "Menu container elevation" (swatch) READ; number NOT IN HAND (Compose MenuTokens: level 2, recalled, not read) |
| Item height | 44 dp (token) / 48 dp (figure) - CONTRADICTION | tokens "Menu item height 44dp" READ; spec p.17 figure "48" READ |
| Item top / bottom space | 8 dp / 8 dp | tokens READ |
| Item leading / trailing space | 16 dp / 16 dp (token) against the figure's 12 dp from the container edge to the leading icon or label (4 inset + 8) and 12 dp at the trailing end - CONTRADICTION | tokens READ; figure READ |
| Between icon and label | 12 dp (token) against 8 dp (figure) - CONTRADICTION | tokens READ; figure READ |
| Leading / trailing icon | 20 dp | tokens READ; figure "20" READ |
| Item label type | 14 sp, line 20 sp, weight 500, tracking 0.1 sp (Label Large) | tokens "Menus - Common" Typography READ |
| Item shape (state layer) | 4 dp corners | spec: menus_specs p.17 figure ("4" on the hovered item) READ |
| First / last item outer corners | swatches only ("Menu item first child shape", "... inner corner corner size") | tokens READ; numbers NOT IN HAND |
| Selected item shape | 12 dp corners | spec: menus_specs p.17 figure ("12" on the selected item) READ |
| Label color | on-surface | spec p.13 role 2; tokens READ |
| Leading / trailing icon, trailing text | on-surface-variant | spec p.13 roles 1, 5, 6; tokens READ |
| Hover / pressed layer | on-surface at 8 % / 10 % | spec p.13 role 3; tokens "hovered state layer opacity 0.08", "pressed 0.1" READ |
| Selected item | container tertiary-container; label, icons on-tertiary-container; a check mark in the leading slot ("Item 4" with a check, role 11) | spec: menus_specs p.12-13 READ; tokens "Enabled, Selected" READ |
| Selected hovered / pressed layer | on-tertiary-container at 8 % / 10 % | tokens READ |
| Disabled item | label, icons on-surface at 38 % | tokens READ |
| Selected + disabled | container tertiary-container at 38 %, content on-tertiary-container at 38 % | tokens "Disabled, Selected" READ |
| Width | vertical menu: not stated; baseline: 112 dp min, 280 dp max | spec: menus_specs p.29 (baseline table) READ |
| Placement | "typically appears below, next to, or in front of the element"; repositions left, right or above when it would be cut off; "If opened at the top of the screen, it expands downwards" | spec: menus_guidelines.txt Placement, Behavior READ |
| Opening key | "When a menu is opened, the corresponding button or icon button should remain the same visually, with the addition of a pressed state"; "Choosing a menu option doesn't change the icon generating the menu" | spec: menus_guidelines.txt Selecting READ |
| Single / multi select | single-select: picking a new item unselects the previous; multi-select menus "stay open until the person dismisses the menu" | spec: menus_guidelines.txt READ |
| Disabled items | shown disabled, not removed | spec: menus_guidelines.txt READ |
| Motion | "Menus use an enter and exit transition ... When a menu expands, the trigger element becomes pressed. When an item is selected, a ripple appears"; no numbers | spec: menus_guidelines.txt Motion READ |

### 4.3 Library (what the port shows on glass)
MDC 1.14.0 ships NO vertical (Expressive) menu: the AppCompat popup under Widget.Material3.PopupMenu, i.e. the
BASELINE menu: background m3_popupmenu_background_overlay = surface-container (m3_comp_menu_container_color), 4 dp
corners, 8 dp padding top and bottom; popupElevation m3_menu_elevation = level 2 = 3 dp; overlapAnchor false,
dropDownVerticalOffset 1 px; item text textAppearanceLargePopupMenu = Body Large (16 sp) READ. Enter / exit animation:
the framework popup window's (AppCompat sets none): NOT IN HAND (AOSP styles_material.xml / anim/popup_enter_material
not fetched; recalled, not read: a short fade).

### 4.4 As built on glass (03a..03d dumps; px)
- Width 392 px = 196 dp (03a, 03c, 03d), 437 px = 218.5 dp (03b, the checkbox's row): hugs the widest row.
- Container 8 dp padding top and bottom (ListView inset 16 px); rows 96 px = 48 dp; leading icon 24 dp at 8 dp from
  the container's start (icon x 1029 for a menu at 1013); label at 40 dp (8 + 24 + 8); Body Large.
- Radio (Play Mode) and checkbox (Grid Iterations): AppCompat's trailing widgets in a 48 dp cell, 16 dp from the end
  (03a radio [1277..1373] in a menu ending 1405); the checked radio filled in the accent.
- Placement: start edge = the key's start edge (03a: menu 1013 = key 1013; 03b 1253 = key 1253); top 1 px under the
  row (141 vs the row's 140); above the key when no room below (03c: bottom 1265 over the bottom row at 1264);
  clamped to the window's right edge with no margin (03d: 1912..2304, key 2216..2296).
- Disabled items on-surface 38 % (03b BPM Iterations, Flatten, Flatten into One; 03c Paste, Paste Their State).
- The menu closes at every item, the checkbox included (port: MenuBuilder.performItemAction).
- Corners about 4 dp (03a crop), surface-container, shadow.

### 4.5 Discrepancies
- Baseline menu (4 dp corners, surface-container, 8 dp padding, 48 dp Body Large rows, trailing radio / checkbox) against
  the Expressive vertical menu (16 dp corners, surface-container-low, 2 / 4 dp insets, Label Large rows, selection by a
  tertiary-container row with a leading check). Rebuild: the spec's vertical menu (the order of authority; the library
  lacks the component, level 1 speaks).
- The radio and the checkbox widgets: the spec's selected item replaces them. Rebuild: the selected state (fill + check).
  What happens to the item's own leading icon when it is selected (the figure shows a check in the leading slot): OPEN 6.
- Item height 44 / 48, leading space 16 / 12, icon-to-label 12 / 8: the spec contradicts itself. OPEN 7 (recommend the
  token table, 44 / 16 / 12, the values implementations read; or the figure if the architect prefers the drawing).
- The family key changes its drawing to the lit member's, and the three-dot key is a toggle: the spec says the icon
  does not change and the key shows only a pressed state while its menu is open. RULED by CLAUDE.md "THE FAMILIES"
  for the drawing; the pressed state while open is not built. OPEN 2.
- Grid Iterations (a lamp, multi-select by nature) closes the menu; spec multi-select stays open. OPEN 8 (recommend:
  close, the port's; one item per open is how he uses it; but it is a departure to record).
- Motion: the port's framework fade (not in hand) against the spec's unnumbered "expand". OPEN 9.

### 4.6 Drawing recipe
- Container: width = max(112, widest row) capped at 280 dp; rows: OPEN 7 (token reading: min height 44 dp, top /
  bottom 8, leading 16, trailing 16, icon 20 dp, icon-to-label 12); container padding 2 dp top / bottom, rows inset
  4 dp from the sides; container corners 16 dp; fill surface-container-low; a level-2 shadow (number NOT IN HAND:
  OPEN 9 / Not in hand); one group, no dividers.
- Row: leading icon 20 dp (the item's Material Symbol, outlined), on-surface-variant; label Label Large (14 / 20 /
  500 / 0.1), on-surface, start-aligned, vertically centered, single line (no ellipsis needed at these widths).
- Selected row (Play Mode's lit radio member, Normal when neither is lit; Grid Iterations when lit; Score / Settings
  when their overlay stands): background tertiary-container in a 12 dp rounded rect over the row's bounds; label and
  icon on-tertiary-container; leading check mark per OPEN 6.
- Disabled row: label and icon on-surface at 38 %; no layers; a selected disabled row: tertiary-container at 38 % under
  on-tertiary-container at 38 %.
- Hover: on-surface 8 % (on-tertiary-container 8 % on the selected row) in the row's 4 dp shape (12 dp on the selected
  row), the fade of section 7. Press: the wave of section 7, on-surface 10 %, clipped to the same shape.
- Placement: below the key, start edge on the key's start edge, top 1 px (rounded to 0.5 dp) under the key's row; if
  it would cross the window's bottom, above the key (bottom edge on the key's top); clamped inside the window
  horizontally (glass: 0 dp margin; OPEN 9 for a margin).
- The family key: while its menu stands, OPEN 2 (spec: the pressed state layer, 10 %, held).
- Dismissal: a tap outside or Back closes it (the family sends nothing); an item's tap runs the item and closes it.
- Motion: OPEN 9 (no number in the spec; candidates: the platform popup's fade, recalled ~150 ms; or a scale-and-fade
  expand from the anchor's edge).

---

## 5. The dirty dot (small badge)

### 5.1 Where the app uses it
Save and History, numberless (CLAUDE.md "THE TWO DIRTY DOTS"). Captures 01b (and 03b, 04b, where the dots also
stand).

### 5.2 Spec

| Item | Value | Source |
|---|---|---|
| Small badge size | 6 x 6 dp | spec: badges_specs p.9 table READ; tokens "Badge size 6dp" READ |
| Shape | 3 dp corner radius (a circle) | spec: badges_specs p.9 table READ |
| Color | error | spec: badges_specs p.6 / p.8 roles ("1 Error") READ; tokens "Badge color" (#B3261E = baseline error) READ |
| Placement | "Small badge: distance from top trailing icon corner to bottom leading badge corner (HxW) 6x6dp": the badge sits INSIDE the icon's 24 dp box, in its top-trailing 6 x 6 dp corner (badge x from icon end - 6 to icon end, y from icon top to icon top + 6) | spec: badges_specs p.9 table and figure (zoomed: the dotted icon box with the dot in its top-right corner, "6" across the dot's width and height) READ |
| Outline / border | none | spec figures READ |

### 5.3 Library
Port: BadgeDrawable.create + BadgeUtils.attachBadgeDrawable on the KEY (the 40 dp cell), Widget.Material3.Badge
defaults (port: MainPageSurface.badge). The library's offsets were not read; glass below is what it does.

### 5.4 As built on glass (01b, measured)
- Dot 12 x 12 px = 6 x 6 dp, circle (Save: x 441..453, y 60..72; History: 1641..1653, 60..72).
- It sits at the KEY's top-end corner (its right edge = the key's right edge 453, its top = the key's top 60), i.e.
  2 dp beyond the icon box's end and 2 dp above its top: center = icon box top-end corner + (5, -5) dp.

### 5.5 Discrepancies
- Placement: port's dot center is 8 dp to the end and 8 dp up from the spec's (spec center = icon box top-end corner
  + (-3, +3) dp). Rebuild: the spec's (inside the icon box's corner, overlapping the glyph's corner area).
- Size, shape, color: port = spec.

### 5.6 Drawing recipe
- Circle, diameter 6 dp, fill error, no outline, drawn over the glyph.
- Position: with the key's 24 dp icon box at (8, 8)..(32, 32) inside the 40 dp cell, the dot's box is (26, 8)..(32, 14),
  center (29, 11) dp in cell coordinates.
- Shown exactly while the KEYS section's badge bit is set; no animation (spec silent; the port's setVisible is
  instant). The dot is not dimmed when the key is disabled (Save greyed with its dot cannot occur: a dot means Save is
  live; History's dot: spec says badges do not take the disabled state, states_applying-states p.4 "Disabled states
  aren't inherited by ... Badges" READ).

---

## 6. The hover name (plain tooltip)

### 6.1 Where the app uses it
Every key and family key: the act's name, and a second line "Hold to ..." where the hold acts (CLAUDE.md "THE HOVER
NAMES"). Captures 04a (long press on Magnify, one line), 04b (pen hover on Save, two lines; the tablet's own tooltip
window, not in the dump).

### 6.2 Spec

| Item | Value | Source |
|---|---|---|
| Container color | inverse-surface | spec: tooltips_specs p.4 roles ("2 Inverse surface") READ; tokens #322F35 (= baseline inverse-surface) READ |
| Text color | inverse-on-surface | spec p.4 ("1 Inverse on surface") READ; tokens #F5EFF7 READ |
| Text type | Body Small: 12 sp, line 16 sp, weight 400, tracking 0.4 sp | tokens "Plain tooltip supporting text" READ; library m3_comp_plain_tooltip_supporting_text_type = textAppearanceBodySmall READ |
| Min width / min height | 40 dp / 24 dp | tokens READ |
| Max width / max height | 320 dp / 56 dp | tokens READ |
| Padding | 8 dp horizontal, 4 dp vertical | tokens READ |
| Gap to the anchor | 4 dp (to an element with a visual boundary, such as a button) | tokens "gap between anchor 4dp"; spec: tooltips_guidelines.txt Placement READ |
| Placement | "By default, plain tooltips are positioned directly above the parent element ... If the element is in an app bar, the plain tooltip appears below the element at the same distance." | spec: tooltips_guidelines.txt READ |
| Shape | token is a swatch; number not printed | tokens "Plain tooltip container shape" READ; NOT IN HAND (Compose PlainTooltipTokens.ContainerShape = corner extra small 4 dp, recalled, not read) |
| Multi-line | allowed up to the max height; "Avoid wrapping text to multiple lines" (a caution) | spec: tooltips_guidelines.txt READ |
| Show | on hover; on mobile "tap and hold" | spec: tooltips_guidelines.txt Behavior READ |
| Hide | "disappear 1.5 seconds after navigating away from the target region"; "Triggering a new tooltip immediately closes any other open tooltip" | spec: tooltips_guidelines.txt READ |
| Show delay, enter / exit motion | not stated | spec silent |

### 6.3 Platform (Material's library ships no view tooltip; level 3 speaks for timing)
- Hover show delay 500 ms (HOVER_TOOLTIP_SHOW_TIMEOUT); after a long press, hidden 1500 ms after the lift
  (LONG_PRESS_TOOLTIP_HIDE_TIMEOUT); after hover inactivity 15000 ms (3000 ms in low-profile UI) (platform:
  ViewConfiguration, READ from an android source copy in an earlier session's scratch,
  `.../d45247cf.../scratchpad/p2/src_up/ViewConfiguration.java`).
- Show / hide animation time 150 ms (platform: config.xml config_tooltipAnimTime, READ in tmp/jjj/aosp/config.xml);
  the animation's shape (a fade) recalled, not read (anim/tooltip_enter.xml not in hand).
- A long press shows the tooltip at the platform's long-press timeout (the view's long click; recalled from
  View.performLongClick / showLongClickTooltip, the path READ at View.java:8173 in that copy).

### 6.4 As built on glass (the tablet's own tooltip window; NOT what the rebuild draws)
- 04a (one line): box 401 x 52 px = 200.5 x 26 dp at (772,188); corner about 8 px = 4 dp; text 14 sp (the platform's);
  24 dp below the key's bottom, centered on the touch's x (the key's center).
- 04b (two lines): box 322 x 82 px = 161 x 41 dp at (252,156); 8 dp below the key's bottom, centered on the pen's x
  (the key's center); light container, dark text (the tablet's colors).
- The platform anchors the tooltip to the pointer, not to the key; its offsets differ by touch / hover.

### 6.5 Discrepancies
- 14 sp against the spec's 12 sp: stock_deviations.md "The hover names' type" (not a ruling of his: "The library ships
  no tooltip for a view; the platform's is the component there is"). Rebuild: the spec's 12 sp; the line leaves the
  deviations list.
- Container / text roles (the tablet's) against inverse-surface / inverse-on-surface. Rebuild: the spec's.
- Placement 8 dp or 24 dp below, anchored to the pointer, against 4 dp from the element, below in a top bar and above
  elsewhere. Rebuild: the spec's, anchored to the KEY.
- Two lines against the spec's caution: RULED (CLAUDE.md "THE HOVER NAMES": the second line "Hold to ..."). Fits: two
  lines = 4 + 16 + 16 + 4 = 40 dp < 56 dp max.

### 6.6 Drawing recipe
- Box: text lines in Body Small (12 sp / 16 sp line / 400 / 0.4 sp), inverse-on-surface, start-aligned; padding 8 dp
  left / right, 4 dp top / bottom; width = widest line + 16 dp, clamped to [40, 320] dp (a longer line wraps; the
  names are short); height = lines x 16 sp (converted) + 8 dp, at least 24 dp, at most 56 dp. Fill inverse-surface;
  corner radius OPEN 10 (recommend 4 dp, Compose's token, recalled); no shadow, no border.
- Position: horizontally centered on the KEY's center; for a key in the TOP row (an app-bar-like row): top edge 4 dp
  below the key's bottom edge; for a key in the bottom row or the score viewer's row: bottom edge 4 dp above the key's
  top edge. Shifted horizontally to stay inside the window (margin OPEN 10; recommend 8 dp, the rich tooltip's step).
- Show: on pen hover after 500 ms over the same key (platform); on a long press of a key WITHOUT a hold, at the
  long-press timeout (the platform's, handed down at the start), under the pen. A key WITH a hold shows its name on
  hover only (its long press is the act).
- Hide: 1500 ms after the pen leaves the key (spec 1.5 s; platform long-press hide 1500 ms agrees); at once when
  another tooltip shows; at a press of any key or of the canvas (recommend; the platform hides on any touch: recalled).
- Motion: fade in over 150 ms, fade out over 150 ms (platform config_tooltipAnimTime, read); OPEN 10 if the architect
  wants Compose's scale 0.8 -> 1 with the fade (not in the order of authority).
- Under the system's "Remove animations": no fade (platform rule for every animator).

---

## 7. State layers and the press wave, as the main page uses them

### 7.1 Where the app uses it
Every key (hover, press), every pair member, every menu row (sections 1, 3, 4). Capture 04b shows a key's hover layer.
Not hovered: the canvas (its own hover), sliders, snackbars (HoverLayer's head).

### 7.2 Spec

| Item | Value | Source |
|---|---|---|
| Opacities | hover 8 %, focus 10 %, press 10 %, drag 16 %; disabled content 38 % | spec: states_state-layers p.6 (table) READ |
| Layer color | the content's color ("A state layer uses the color used by content (usually the on color)") | spec: states_state-layers p.2, p.4-5 READ |
| Layer extent | the whole element or a circle; one layer at a time | spec: states_state-layers p.1 READ |
| Hover motion | "Hover states appear and disappear using a low-emphasis animated fade" (no number) | spec: states_applying-states p.11 READ |
| Press | "A ripple overlay signifies a pressed state" | spec: states_applying-states p.19-20 READ |
| Disabled | no state layers | spec: states_applying-states p.5-6 READ |

### 7.3 Platform: the hover fade (the port's HoverLayer, a port of AOSP RippleDrawable's patterned background)
READ in apk/java/com/warptempo/gui/HoverLayer.java and tmp/jjj/aosp/RippleDrawable.java
(enterPatternedBackgroundAnimation, exitPatternedBackgroundAnimation, startBackgroundAnimation,
drawPatternedBackground; BACKGROUND_OPACITY_DURATION = 80, LINEAR_INTERPOLATOR):
- The drawn alpha = (alpha of the ripple list's color FOR THE CURRENT STATE) x opacity, rounded
  (min((int)(a x o + 0.5), 255)); RGB = the list color's.
- The lists' alphas (library values-v28, READ): hovered 0.40, default (no state) 0.16, pressed 0.10.
- Becoming hovered (and not pressed), and at EVERY state change while hovered and not pressed (a lit flip, a lift):
  opacity jumps to 0 and runs linearly to 0.2 over 80 ms. Seen: 0 -> 0.2 x 0.40 = 8 % in 80 ms.
- Hovered and pressed: no change (a mouse's case; closed here).
- Leaving hover: opacity runs linearly from where it stands to 0 over 80 ms, while the color is now the non-hovered
  state's: seen, an instant drop from 8 % to 0.2 x 0.16 = 3.2 %, then 3.2 % -> 0 over 80 ms. Left mid-fade at
  opacity o: drop to o x 0.16, then to 0 over 80 ms.
- A pen's press is a leave: the platform sends HOVER_EXIT before the tip's DOWN, so during the exit's 80 ms the state
  is pressed and the color is the pressed alpha: seen, at most 0.2 x 0.10 = 2 %, gone within 80 ms of the press.
- Under "Remove animations" each run ends at once.
- After a lift the canvas lights hover at once (CLAUDE.md "THE CANVAS'S HOVER GATE"); the chrome follows the
  platform's HOVER_ENTER, which restarts the 0 -> 8 % run.
- Focus (0.6 / 0.2 of the focused color) is not ported: no keyboard.

### 7.4 Platform: the press wave (Android 12+ patterned ripple)
- READ (tmp/jjj/aosp/RippleDrawable.java): FORCE_PATTERNED_STYLE = true; a press starts a RippleAnimationSession with a
  RippleShader; the shader's color = the ripple list's color for the current (pressed) state, i.e. the content color at
  0.10 alpha; the sparkle ("effect") color DEFAULT_EFFECT_COLOR = 0x8dffffff unless set; the wave's origin = the
  bounds' center, its touch = the press point (the pending hotspot, else the center); radius = the RippleDrawable's
  radius if set, else half the hotspot bounds' diagonal (computeRadius): 28.28 dp for a 40 x 40 key; up to 10 waves;
  the wave is clipped to the mask (MaterialButton's mask is its container shape, so the wave follows the morph);
  the background (hover) layer is drawn under the waves.
- RECALLED, NOT READ (RippleAnimationSession.java and RippleShader.java are not in hand): enter animates the shader's
  progress 0 -> 0.5 over 450 ms (fast-out-slow-in, cubic 0.4, 0, 0.2, 1); exit 0.5 -> 1 over 375 ms, linear, started
  only after the enter has finished (delay = max(450 - elapsed, 0)), so a quick tap's wave lives about 825 ms; in the
  shader: fadeIn = sub(0, 0.13), scaleIn = sub(0, 1), fadeOutRipple = sub(0.4, 1), fadeOutNoise = sub(0.4, 0.5);
  center = mix(touch, origin, saturate(progress x 2)); wave alpha = softCircle(p, center, maxRadius x scaleIn,
  blur 1) x min(fadeIn, 1 - fadeOutRipple) x color.a, where softCircle = 1 - smoothstep(1 - blur/2, 1 + blur/2,
  distance / radius); the shader's maxRadius = the drawable's radius x 2.3 (uncertain); a sparkle ring of noise at
  the wave's front, alpha min(fadeIn, 1 - fadeOutNoise).
- The rebuild needs those two files read before the wave is painted: see Not in hand.

### 7.5 As built on glass
- Hover measured on his host (send LLL): 7.7 to 8.1 % everywhere, fades 45 to 70 ms (memory: send LLL; the code says
  80 ms). 04b: the Save key's layer is the full 40 dp circle.
- The press wave on glass is the tablet's stock ripple (its closed framework); never measured.

### 7.6 Discrepancies
- None in the hover rule itself: the port's HoverLayer is the ruled behavior (stock_deviations.md "Hover", RULED
  2026-12-01: "build whatever fades Android uses or doesn't use in stock exactly as it would look in a proper
  implementation with the hover functioning correctly"). Rebuild: the same numbers, drawn by C++.
- The wave: the port shows the tablet's own; the rebuild draws AOSP's (level 3), from the source once read.

### 7.7 Drawing recipe
- Per control, keep: its state (hovered, pressed, enabled, lit), its hover opacity o in [0, 0.2] with its linear run
  (from, to, start time, 80 ms), and its live waves.
- Hover layer = fill of the control's CURRENT shape (the springing corners) with color C_state at alpha
  round(255 x A_state x o) / 255, where C_state is the content color and A_state = 0.40 hovered, 0.16 neither,
  0.10 pressed; drawn over the container (pairs: composited over the container; keys: over nothing), under the glyph.
- Runs: enter-hover and every state change while hovered-unpressed: o from 0 to 0.2 over 80 ms; leave: o from its
  value to 0 over 80 ms (A switches at once to 0.16, or 0.10 if pressed). A disabled control: o = 0, no runs.
- Wave per press: center moves from the press point to the shape's center during the first half of progress; radius
  grows with progress; alpha per 7.4; color the content color at 10 %; clipped to the current shape; enter 450 ms,
  exit 375 ms after the enter completes (recalled numbers: confirm from the source before coding).
- Shape morph and wave run together: press -> corners spring to 8 dp (key) / 4 dp inner (pair); lift -> back.
- A stamped frame reads the clocks at the frame's own time (one beat, CLAUDE.md "THE BEAT IS ONE NUMBER FOR EVERY FRAME, THE DEVICE'S"; flat 45 when this was read).

---

## Open questions

1. (Architect) THE PLAIN KEYS' FACE. The spec says "Default icon buttons should use filled icons" (icon_buttons_
   guidelines); the port wears the outlined face on every non-toggle key (Save, Undo, Zoom In, ...). The order of
   authority takes the spec, but it changes the look of about thirty keys. Take filled faces for non-toggle keys?
   (Toggle keys stay outlined unlit / filled lit, as built.)
2. (Architect) THE FAMILY KEYS. The menus' spec: the opening key "should remain the same visually, with the addition of
   a pressed state" while its menu is open, and "Choosing a menu option doesn't change the icon generating the menu";
   the icon buttons' spec: the overflow key is never a toggle. The port (his rule, CLAUDE.md "THE FAMILIES") makes the
   family key wear its lit member's drawing, lit, and the three-dot key lit with the Score drawing. Keep his rule
   (a recorded departure), or bring it to the spec? And draw the pressed layer on the family key while its menu
   stands (spec; not built)?
3. (Planner, then architect if wanted) The piece's name's start: 60 dp from the edge (port) or the app bar figure's
   reading (44 or 48 dp with a 40 dp key); and Open's color (app bar leading icon on-surface vs the key's
   on-surface-variant). Recommend: keep 60 dp and on-surface-variant (the row is not an app bar; only a measure would
   change), recorded.
4. (Architect) The pairs' member width: the connected group's spec minimum is 48 dp; the port has 40 dp glyph members
   and 42 / 41.5 dp letter members. Recommend 40 x 40 dp for all six, the letters centered (touch padding ruled out,
   symmetry strict).
5. (Planner) A selected pair member while disabled: spec "n/a"; recommend the disabled colors with the selected shape
   and filled glyph kept (what the port shows).
6. (Architect) The Expressive menu's selected item shows a check in the leading slot; our items carry their own
   leading icons. Replace the icon with the check on the selected item (the figure), or keep the icon and show
   selection by the tertiary-container fill alone?
7. (Planner) The vertical menu's numbers contradict between the token table and the measurement figure: item height
   44 / 48 dp, leading space 16 / 12 dp, icon-to-label 12 / 8 dp. Recommend the tokens.
8. (Architect) Grid Iterations (a lamp in the Iterations menu) closes the menu; the spec keeps a multi-select menu
   open. Keep closing (recommend, recorded as a departure)?
9. (Planner) The menu's enter / exit motion, its shadow number and its window margin: the spec gives no number; the
   platform's popup animation is not in hand. Needs the sources in Not in hand, or a ruling.
10. (Planner) The tooltip's corner radius (spec swatch only; Compose 4 dp, recalled), its window margin (recommend
    8 dp), and whether to add Compose's 0.8 -> 1 scale to the 150 ms fade (recommend no: the platform's fade).

## Not in hand

- AOSP `graphics/java/android/graphics/drawable/RippleAnimationSession.java` and `RippleShader.java` (android-15): the
  press wave's durations, interpolators, shader math and the radius factor (section 7.4 is recalled).
- AOSP `core/res/res/values/styles_material.xml` (Widget.Material.ListPopupWindow / PopupMenu popupAnimationStyle) and
  `core/res/res/anim/popup_enter_material.xml`, `popup_exit_material.xml`, `tooltip_enter.xml`, `tooltip_exit.xml`: the
  popup's and the tooltip's animation shapes.
- AOSP `com/android/internal/view/TooltipPopup.java` and `core/res/res/values/dimens.xml` (tooltip offsets): only for
  reference; the rebuild draws the spec's placement.
- Material 3 spec page `components/buttons/specs` (the small label button's paddings and label role for the A / B
  letters; the library's numbers are used).
- Numeric values behind the spec's shape swatches: plain tooltip container shape; menu container, item, first / last
  child shapes; menu container elevation (Compose's `PlainTooltipTokens`, `MenuTokens` or the spec's token JSON would
  state them).
- `typography_type-scale-tokens.pdf` was not opened for Title Large / Body Large / Body Small / Label Large; the
  library's values were used (and agree with the tokens printed on the tooltip and menu pages).
