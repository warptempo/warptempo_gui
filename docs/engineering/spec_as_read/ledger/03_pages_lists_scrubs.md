# Ledger 03: the full-screen pages, the lists, the foot rows and the scrubs

> WRITTEN 2026-12-01 FOR A CUSTOM-DRAWN REBUILD OF THE CHROME THAT WAS LEFT ON 2026-12-02 (`../README.md`, read it
> first). What stands is the reading: each Spec table with its sources. A sentence about what "the rebuild" draws,
> a "Round", or "frozen" is that plan's and binds nothing; the chrome is the port's Material components.

Sources, cited for every number: `spec: <file> p.<n>` (Material 3's written spec, the PDFs under
`tmp/reply_specs/reply_to_mac_specs_2026-12-01/specs/`, figures read and, where a figure carries no number, measured
at 400 dpi against the figure's own 8 dp dot grid, which prints 22 px per 8 dp: 2.75 px a dp); `library: <name>`
(Material Components for Android 1.14.0, `res/values/values.xml`, the color lists, the class files disassembled with
`javap`); `glass: <capture>` (the reference set `tmp/reply_ppp/set/`, dumps in device px halved to dp, PNG geometry
measured with a pixel scan; no color is taken from a capture); `port:` the code at HEAD `ae03f145`.

UNITS AND TEXT. Lengths in dp. Every text is named by its type role in sp, with THE SYSTEM'S FONT SCALE `s` AS AN
INPUT (architect 2026-12-01: text follows the system's font scale, 1.08 on the tablet today, and the system's face;
nothing frozen at 1.00). A role's size and its line height are both sp, converted as stock text converts them
(`gui_font_em_px`; the line box a whole U, `gui_font_line_box_u`). Where a container's height depends on text it is
written as a formula in the role's line box `L(role)`; the numbers "at s = 1.00" and "at s = 1.08" are given beside.
The type roles used here (library: `TextAppearance.M3.Sys.Typescale.*`, read; the scale's own page belongs to the
typography ledger):

| Role | Size | Line height | Tracking | Weight | `L` at s = 1.00 / 1.08 |
|---|---|---|---|---|---|
| Body Large | 16 sp | 24 sp | 0.5 sp (letterSpacing 0.03125 em) | 400 (`sans-serif`) | 24 / 26 dp |
| Body Medium | 14 sp | 20 sp | 0.25 sp (0.01785714 em) | 400 | 20 / 22 dp |
| Body Small | 12 sp | 16 sp | 0.4 sp (0.03333 em) | 400 | 16 / 17 dp |
| Title Large | 22 sp | 28 sp | 0 | 400 (`sans-serif`, the "brand" face) | 28 / 30 dp |
| Label Large | 14 sp | 20 sp | 0.1 sp (0.00714286 em) | 500 (`sans-serif-medium`) | 20 / 22 dp |

(`L` at 1.08 is the line height times 1.08 rounded to a whole dp: 25.92 → 26, 21.6 → 22, 17.28 → 17, 30.24 → 30;
if stock's converter is not linear at 1.08 the font ledger's `gui_font_line_box_u` decides, not this table.)

A NOTE ON WHAT THE GLASS SHOWS FOR TEXT. Android's TextView does not apply a single line's line height (the
`lineHeight` spacing is added between lines, not to a lone line), so every one-line text on glass stands in the
face's natural box: Body Large 23 dp, Body Medium 21 dp, Title Large 31 dp at s = 1.08 (glass: 09a, 10c, 14). The
spec's line heights (24 / 20 / 28 sp) are not what the glass shows. The rebuild draws the spec's line boxes. This
is the root of the list rows' discrepancy (section 2).

---

## 1. The full-screen page's top bar (the small app bar)

### Where the app uses it

The four full-screen pages: Settings (title "Settings"), the render player ("Renders"), the trim presets
("Presets"), the BPM form ("BPM Iterations"). Captures 09a (Settings at its top: bar at rest), 09b (scrolled: bar
lifted), 10a to 10c (Renders), 11a (Presets), 11b / 11c (BPM Iterations; its three rows never scroll, so its bar
never lifts). Port: `apk/res/layout/picker_settings_page.xml`, `player_surface.xml`, `presets_bpm_page.xml`,
`PageBarLift.java`, the windows `ThemeOverlay.Warptempo.PickerSettingsPage` / `.PlayerSurface`.

### Spec

| Item | Value | Source |
|---|---|---|
| Container height | 64 dp, FIXED | spec: app_bars_specs_tokens.txt ("App bar small container height 64dp"); spec: app_bars_specs.pdf p.20 figure |
| Left / right padding | 4 dp / 4 dp | spec: app_bars_specs.pdf p.6 (tokens "App bar left padding 4dp", "right padding 4dp"); p.20 figure |
| Leading icon button | 48 dp square target, the 24 dp icon centered in it (icon box 4 + 12 = 16 dp to 40 dp from the bar's left; icon center x = 28 dp, y = 32 dp) | spec: app_bars_specs.pdf p.20 figure (48 over the button, 24 under the icon, 4 either side) |
| Icon size | 24 dp | spec: app_bars_specs.pdf p.6 ("App bar icon size 24dp") |
| Space between icon button and title | 4 dp (so the title's left edge at 4 + 48 + 4 = 56 dp) | spec: app_bars_specs.pdf p.20 figure |
| Icon spacing (between trailing icons) | 0 dp (no trailing icons here) | spec: app_bars_specs.pdf p.6 |
| Title | Title Large (22 sp / 28 sp / 0 / 400), leading-edge aligned (the default), vertically centered in the 64 dp | spec: app_bars_specs_tokens.txt ("App bar small title font"), p.20 figure ("Title Large"), p.5 (leading edge default) |
| Title ellipsis | not stated in the spec | not in hand |
| Container shape | square (0 dp) | spec: app_bars_specs.pdf p.6 pictogram (square) |
| Container color at rest ("flat") | surface | spec: app_bars_specs.pdf p.17 (role 1 Surface), p.19 (Flat) |
| Container color on scroll | surface container | spec: app_bars_specs.pdf p.17 ("On scroll, the container changes color to surface container"; role 6) |
| Leading icon color | on surface | spec: app_bars_specs.pdf p.17 (role 2), p.6 ("App bar leading icon" = the on-surface value) |
| Title color | on surface | spec: app_bars_specs.pdf p.17 (role 4) |
| Elevation at rest / on scroll | pictograms only (flat; a raised tile on scroll) | spec: app_bars_specs.pdf p.5 / p.6; number not in the text |
| Motion of the tint | not stated on the specs page | not in hand (spec silent) |
| The page's ground (full-screen dialog container) | surface | library comment / token `md.comp.full-screen-dialog.container.color` = surface, quoted in port `values/player_surface.xml`; spec: dialogs_specs (another ledger) |

### Library (where the spec is silent or differs)

| Item | Value | Source |
|---|---|---|
| Bar | `Widget.Material3Expressive.AppBarLayout` → `Widget.Material3.AppBarLayout`: `liftOnScroll` true, background `colorSurface`, `liftOnScrollColor` `colorSurfaceContainer` | library: `Widget.Material3.AppBarLayout`, macros `m3_comp_app_bar_container_color`, `m3_comp_app_bar_on_scroll_container_color` |
| The tint's transition | a 0 → 1 (lift) or 1 → 0 (unlift) mix of the two colors over 300 ms (`motionDurationMedium2`), easing `motionEasingStandardInterpolator` = cubic-bezier(0.2, 0, 0, 1); a new lift change cancels the running animator and starts from the old target value | library: `AppBarLayout` (disassembled: `liftOnScrollColorDuration` from `R.attr.motionDurationMedium2`, interpolator from `R.attr.motionEasingStandardInterpolator`, `startLiftOnScrollColorAnimation`); `m3_sys_motion_duration_medium2` = 300; `m3_sys_motion_easing_standard` = cubic-bezier(0.2, 0, 0, 1) |
| When lifted | while the list can scroll back up (`canScrollVertically(-1)`); a list too short to scroll never lifts | port comment `picker_settings_page.xml` (AppBarLayout.shouldLift), read in the port, not in the class |
| Elevation | 0 → level 2 (`m3_comp_app_bar_on_scroll_container_elevation`) over 150 ms (`app_bar_elevation_anim_duration`), BUT the bar's ambient and spot shadow colors are transparent: no shadow is drawn | library: `m3_appbar_state_list_animator`, `Widget.Material3.AppBarLayout` (`outlineAmbientShadowColor` / `outlineSpotShadowColor` transparent) |
| Toolbar | `Widget.Material3Expressive.Toolbar`: title `?attr/textAppearanceTitleLarge`, `contentInsetStartWithNavigation` 0, `layout_marginEnd` 4 dp | library: `Widget.Material3.Toolbar`, `Widget.Material3Expressive.Toolbar` |
| Back arrow's hover ground | the navigation button's ripple ground, radius 20 dp (a 40 dp circle) | port `HoverLayer.toolbar` comment (`m3_default_control_background`) |

### As built on glass

| Element | Bounds (px → dp) | Note |
|---|---|---|
| Bar | [0,60][2304,188] → y 30..94, 1152 x 64 dp | under the 30 dp status bar; 64 dp ✓ (09a, 09b, 10a, 11a, 11b identical) |
| Back arrow button | [16,60][128,188] → x 8..64, 56 x 64 dp | AppCompat's navigation button (56 dp wide, the bar's full height); content-desc the leave word ("Close" on Settings / Renders / Presets, "Cancel" on BPM Iterations) |
| Back arrow glyph | ink from x = 28 dp, 16 dp wide (the arrow's 16 dp drawing inside its 24 dp box): icon box 24..48 dp, center x = 36 dp | measured in 09a's PNG |
| Title view | [136,93][303,155] → x 68, y 46.5..77.5, 31 dp tall (Title Large's natural one-line box at s = 1.08), centered on y = 62 dp (the bar's middle) | title ink starts at x = 69 dp |
| Bar color | at rest the same tone as the page under it (09a); lifted a lighter tone (09b) | roles only: surface at rest, surface container lifted (NOTES item 9) |
| Page ground | surface (the dialog window's background) | port `ThemeOverlay.Warptempo.*` |

### Discrepancies

| # | Port | Spec | Rebuild takes |
|---|---|---|---|
| 1.1 | Back arrow button 56 x 64 dp starting at x = 8 dp; icon center x = 36 dp | 4 dp padding, 48 dp button, icon center x = 28 dp | spec |
| 1.2 | Title starts at x = 68 dp | 56 dp (4 + 48 + 4) | spec |
| 1.3 | Title's box 31 dp (natural) | Title Large line 28 sp | spec (`L(Title Large)`, centered) |
| 1.4 | Tint 300 ms standard easing (library) | silent | library's 300 ms / cubic-bezier(0.2, 0, 0, 1) (level 2, spec silent) |

### Drawing recipe

- The bar: a rectangle, full page width, 64 dp tall, at the page's top (under the system's status bar), square
  corners, no shadow, no divider.
- Its fill: `mix(surface, surface-container, f)`, f ∈ [0, 1] (component-wise linear mix in sRGB, as the library's
  `ArgbEvaluator`-style color mix does; the exact evaluator not read: `OPEN:` the font/color ledger's mixing rule
  applies). f's target is 1 while the page's list is scrolled off its top (its first row's top above the list's
  top edge), else 0. On a target change, animate f from its CURRENT value to the target over 300 ms with
  cubic-bezier(0.2, 0, 0, 1); a change mid-animation restarts from the current value. Decide the target after every
  scroll step AND after every change of the list's content or scroll made by the program (entering a folder, a walk
  key's scroll-into-view, a delete), so the bar never stands tinted over a list at its top (the port needed
  `PageBarLift` for this; in the rebuild it is the same one test after every list layout). Under the system's
  "Remove animations", f jumps.
- The back arrow: a standard small icon button (the icon-button ledger's component) whose 48 dp target square
  stands at x = 4..52 dp, y = 8..56 dp of the bar; the 24 dp `arrow_back` Material Symbol centered in it (icon box
  x = 16..40, y = 20..44 dp), color on-surface. Its hover layer and press are the icon button's (its state layer
  circle 40 dp centered on the icon). Its tap is the page's leave act (the leave word is its hover name).
- The title: one line of Title Large in on-surface, left edge at x = 56 dp, its line box `L(Title Large)` centered
  on the bar's vertical middle (y = 32 dp), cut at the bar's right padding (4 dp) with an end ellipsis.
  `OPEN:` the spec does not state the title's ellipsis; the ellipsis is the platform toolbar's behavior (recalled,
  not read).
- The page under the bar: surface, full width; the list starts at the bar's bottom edge (y = 64 dp under the
  status bar), no top padding (glass; spec silent).

---

## 2. The list row (every form the app shows)

### Where the app uses it

| Form | Surface | Captures |
|---|---|---|
| Two-line, no leading icon: a name (label text) over a value (supporting text) | Settings | 09a, 09b (Scale and BPM rows disabled, greyed) |
| One-line with a 20 dp leading icon: folder rows and render rows; THE LIT ROW (checked) | the render player | 10a (folder list, `1_presets` lit), 10b (render list, none lit), 10c (`1_expo.wav` lit, playing) |
| One-line with a 20 dp leading icon: a preset's name | the trim presets | 11a (none lit) |
| Two-line, no icon, the empty value reading "Not set"; the field just edited lit | the BPM form | 11b (all "Not set"), 11c (Beats = 8, lit) |

Port: `apk/res/layout/picker_settings_row.xml`, `player_surface_row.xml`, `presets_bpm_row.xml`,
`presets_bpm_form_row.xml`; style `Widget.Warptempo.ListItemCardView` (`apk/res/values/hover.xml`: the library's
`Widget.Material3.ListItemCardView` with its state-list animator off); the commit `ae03f145` (the minimum heights of
`87a6e0a3` removed, "the library's own heights").

### Spec (Material 3 Expressive list, the STANDARD style; read from the Expressive figures, not Baseline)

The spec's token table ("List - Common") mixes Baseline tokens and Expressive ones; its 56 / 72 / 88 dp container
heights carry the table's warning flag and are the Baseline list's (spec: lists_specs.pdf p.3: Baseline "Not
recommended. Use expressive lists instead."; p.12 the heights flagged; p.53 to p.58 the Baseline layout pages). The
Expressive list's geometry is ONLY in the Expressive figures (p.4, p.33 to p.37), which carry paddings but no height.

| Item | Value | Source |
|---|---|---|
| Style | standard (rows touch, no gap) vs segmented (rows separated by the 2 dp segment gap, each row a filled container); the app's lists are standard | spec: lists_specs.pdf p.4 figure (1 Standard, 2 Segmented), p.19 ("List segment gap 2dp") |
| Leading space (row's left edge to its first content) | 16 dp | spec: lists_specs.txt Spacing ("List list item leading space 16dp"); p.35 figure (16) |
| Trailing space | 16 dp | spec: Spacing ("trailing space 16dp"); p.35 figure (16) |
| Top / bottom space | 10 dp / 10 dp | spec: Spacing ("top space 10dp", "bottom space 10dp"); p.35 figure (10 above, 10 below every row) |
| Between space (leading element to text, text to trailing element) | 12 dp | spec: Spacing ("between space 12dp"); p.35 figure (12, 12) |
| Height | NO HEIGHT TOKEN FOR THE EXPRESSIVE ITEM: the row is its content plus 10 + 10. Measured in the figures (8 dp dot grid): one-line row 52 dp (content box 32 dp), two-line row 64 dp (content 44 = 24 + 20), three-line row 84 dp (content 64 = 24 + 20 + 20). The one-line 52 dp is measured twice, independently: p.35 figure row 1 (label text only) 143 px = 52.0 dp; p.4 figure (one-line rows with a leading icon and trailing text) 142 px = 51.6 dp. | spec: lists_specs.pdf p.35 and p.4, measured (no number printed) |
| Content's vertical rule | one- and two-line: content (text block, leading icon) centered vertically; three-line: the leading element (and trailing icon) top-aligned to the 10 dp top space | spec: lists_specs.pdf p.35 figure (two-line icon centered on the text block; three-line avatar and trailing icon at the top) |
| Label text | Body Large: 16 sp / 24 sp / tracking 0.5 sp / 400 | spec: lists_specs.txt Size and typography ("label text ... 24pt / 16pt / 0.5pt / 400"); library macro `m3_comp_list_list_item_label_text_type` = Body Large |
| Supporting text | Body Medium: 14 sp / 20 sp / 0.25 sp / 400 | spec: ("supporting text ... 20pt / 14pt / 0.25pt / 400"); library `m3_comp_list_list_item_supporting_text_type` = Body Medium |
| Leading icon size | 20 dp ("leading icon expressive size"; the 24 dp token is Baseline's) | spec: lists_specs.txt ("List list item leading icon expressive size 20dp"); p.35 figure (20) |
| Leading icon place | 16 dp from the row's left; 12 dp to the text; vertically centered (one-/two-line) | spec: p.35 figure |
| Shape at rest (standard, unselected) | 16 dp outer corners, 4 dp inner corners: the first row's top corners 16 and bottom 4, a middle row 4 all round, the last row's bottom 16 and top 4, a single row 16 all round | spec: lists_specs.pdf p.35 ("Unselected corner radius: 4dp inner, 16dp outer"), p.36 figure; pictogram p.19 "container expressive shape" (4 dp: 8 px at the pictograms' 2 px a dp) |
| Shape, hovered / focused / pressed / dragged | 16 dp all round | spec: lists_specs.pdf p.19 pictograms (hovered, focused, pressed, dragged each measured 31 to 32 px, the same as selected; rest 8 px) |
| Shape, selected (any state) | 16 dp all round | spec: lists_specs.pdf p.35 ("Selected corner radius: 16dp"), p.37 figure, p.19 / p.20 pictograms |
| Shape, disabled | 4 dp (as rest) | spec: p.19 pictogram ("disabled expressive shape", 8 px) |
| Shape morph motion | not stated | not in hand (spec silent) |
| Container color, enabled | surface | spec: lists_specs.txt ("List list item container color" = surface's value), p.31 role 1 Surface |
| Container color, selected | secondary container | spec: lists_specs.txt ("selected container color" #E8DEF8 = secondary container's light value); library `m3_comp_list_list_item_selected_container_color` = `colorSecondaryContainer` |
| Label color | enabled, hovered, pressed: on surface; selected (any state): on secondary container | spec: lists_specs.txt (label, hover label, pressed label = on surface; selected / selected hover / selected pressed label = on secondary container) |
| Supporting text color | on surface variant; selected: on secondary container | spec: lists_specs.txt |
| Leading icon color | enabled, hovered, pressed: on surface variant; selected (enabled): on secondary container; SELECTED HOVERED and SELECTED PRESSED: on surface | spec: lists_specs.txt ("selected leading icon color" #4A4458 = on secondary container; "selected hover leading icon color" #1D1B20 = on surface; "selected pressed leading icon color" #1D1B20) |
| Hover state layer | on surface at 8 % (selected or not) | spec: lists_specs.txt (hover / selected hover state layer opacity 0.08) |
| Pressed state layer | on surface at 10 % (selected or not) | spec: lists_specs.txt (pressed 0.1, selected pressed 0.1) |
| Disabled | label, supporting text, leading icon: on surface at 38 %; a disabled state layer token (on surface 10 %) exists but a disabled row takes no hover and no press, so it never shows | spec: lists_specs.txt Color / Disabled |
| Selected + disabled | container on surface at 38 %, texts on surface 38 % | spec: lists_specs.txt (the app never shows a lit disabled row) |
| Elevation | level 0, no hovered elevation | spec: token "List list item container elevation" (pictogram), library `m3_comp_list_list_item_container_elevation` = level 0; stock_deviations.md (the lift off, ruled 2026-12-01) |
| Divider | none in the app (the spec's divider is optional) | spec: p.24 anatomy |
| Text lines | label one line; a two-line item holds at most two lines of text; long text cut | spec: p.26 ("Avoid long lines of text"); the ellipsis rule not stated: not in hand |

### Library (where the spec is silent or differs)

| Item | Value | Source |
|---|---|---|
| Paddings | 16 / 16 / 10 / 10 dp (= spec) | library: `m3_comp_list_list_item_leading_space` 16, `_trailing_space` 16, `_top_space` 10, `_bottom_space` 10 |
| Height | none: the card measures its content + 10 + 10 | library: `Widget.Material3.ListItemCardView` (no min height) |
| Shapes | First / Last / Middle / Single as the spec; Checked 16 (`shapeCornerSizeLarge`); Pressed 16; Focused 16; HOVERED = the PRESSED macro (16), although a hovered macro of 12 dp (`shapeAppearanceCornerMedium`) exists unused | library: `m3_list_item_shape_state_list`, theme items `listItemShapeAppearanceHovered` = `m3_comp_list_list_item_pressed_container_expressive_shape`, macro `m3_comp_list_list_item_hovered_container_expressive_shape` = CornerMedium; `m3_sys_shape_corner_value_large` 16, `_medium` 12, `_extra_small` 4. The spec's pictogram puts hovered at 16: the library's mapping agrees with the spec, its unused 12 dp macro does not. |
| Corner morph | the card's corners spring between the state shapes: spring of the theme's `motionSpringFastSpatial`, under the Expressive theme stiffness 800, damping ratio 0.6 | library: `MaterialCardViewHelper.createSpringForce` (`R.attr.motionSpringFastSpatial`, fallback `Motion.Material3.Spring.Standard.Fast.Spatial`); `Motion.Material3.Spring.Expressive.Fast.Spatial`: `m3_sys_motion_expressive_spring_fast_spatial_stiffness` 800, `_damping` 0.6 |
| Rest container | transparent (not surface): invisible on a surface page either way | library: `m3_list_item_background_color_selector` |
| Selected-hovered / selected-pressed leading icon | on secondary container (DIFFERS from the spec's on surface; the library's own macros say on surface, its selector does not use them) | library: `m3_list_item_leading_icon_color_selector` vs macros `m3_comp_list_list_item_selected_hover_leading_icon_color` = `colorOnSurface` |
| Ripple (press) | on surface 10 %, the AOSP ripple wave | library: `m3_list_item_ripple_color_selector`; the wave belongs to the states ledger |

### As built on glass

| Form | Row (dp) | Content | Text boxes | Notes |
|---|---|---|---|---|
| Settings two-line (09a / 09b) | 1152 x 64, rows touching; card = row, no side inset | x 16..1136 (16 dp each side), y +10..+54 | name 23 dp (Body Large's natural box) over value 21 dp (Body Medium's), left-aligned at x = 16 | 64 = 10 + 23 + 21 + 10 at s = 1.08. Disabled rows (Scale, BPM) are the same geometry, card and texts not enabled (greyed). No row is ever lit. |
| Render player one-line (10a / 10b / 10c) | 1152 x 43 | x 16..1136 | icon 20 x 20 at x 16..36, centered on the text (y +11.5..+31.5); name at x 48 (12 dp after the icon), box 23 dp | 43 = 10 + 23 + 10. THE LIT ROW (10a, 10c): the whole 1152 x 43 dp card filled with the checked container, ALL FOUR CORNERS 16 dp (measured in 10c's PNG: the edge's inset falls from 15.5 dp at the top row of px to 0 over 16 dp, top and bottom), its corners at the screen's left and right edges. |
| Trim presets one-line (11a) | row 1152 x 43; THE CARD INSET 8 dp each side (1136 dp wide) | x 24..1128 (8 + 16) | icon at x 24..44, name at x 56 | the only list with the catalog's 8 dp side padding (`presets_bpm_row.xml` `paddingHorizontal="8dp"`); its label TextView has no `maxLines` (a long name could wrap) |
| BPM form two-line (11b / 11c) | 1152 x 64, no inset | x 16..1136 | "Beats" / "Low" / "High" 23 dp over the value or "Not set" 21 dp | 11c: the Beats card checked (lit). |

The player's name TextView has `maxLines="1"` but no `ellipsize`: a long name is clipped, not ellipsized (port).

### Discrepancies

THE KNOWN TROUBLE SPOT, PRECISELY. The port's rows are "the content and 10 dp above and below" (the earlier note's
"content + 10 dp"), which is the spec's padding rule; the content's height is where port and spec part:

| # | Port (glass, s = 1.08) | Spec | Difference | Rebuild takes |
|---|---|---|---|---|
| 2.1 | One-line row 43 dp = 10 + 23 (Body Large's natural one-line box) + 10 | 52 dp measured in two Expressive figures (content box 32 dp) at s = 1.00; with the line rule alone it would be 10 + `L(Body Large)` + 10 = 44 dp (46 at s = 1.08) | 9 dp short of the figures (3 dp short of the line rule) | spec; `OPEN:` the 52 dp (a 32 dp content minimum) is measured, not printed: 52 dp or 44 dp + scale? Recommendation below |
| 2.2 | Two-line row 64 dp = 10 + 23 + 21 + 10 | 10 + `L(Body Large)` + `L(Body Medium)` + 10 = 64 dp at s = 1.00, 68 dp at s = 1.08 | equal at s = 1.00 only by coincidence; 4 dp short at the tablet's scale | spec |
| 2.3 | Text boxes the face's natural height (23 / 21 dp) | line heights 24 / 20 sp × s | see the note at the head | spec |
| 2.4 | Side inset: Settings, player, BPM rows 0 dp; presets rows 8 dp | spec silent on a list's side margin | asymmetric between the app's own lists | one inset for every list: `OPEN:` 0 or 8 dp (CLAUDE.md's symmetry rule) |
| 2.5 | Lit row spans the screen's full width with 16 dp corners at the screen edges | spec figures show lists inset from the screen (p.4, p.36, p.37), no number | follows 2.4 | follows 2.4 |
| 2.6 | Selected-hovered / selected-pressed leading icon on secondary container (library selector) | on surface | color role | spec |
| 2.7 | Player names clipped without an ellipsis; preset names may wrap | (spec: avoid long lines; no rule) | inconsistent | one rule: one line, end ellipsis, every list (the Settings rows' rule) |
| 2.8 | The ripple's own hover (24 % on this tablet) replaced by the app's 8 % layer | 8 % | none left (ruled 2026-12-01, stock_deviations.md) | spec (8 %) |

### Drawing recipe

ROW BOX. Full list width minus the list's side inset (`OPEN:` 0 or 8 dp per side, one value for all four lists).
Rows touch (standard style: no gap). Heights, with `L` the line box of the role at the system's font scale:
- one-line: `10 + max(32, L(Body Large)) + 10` → 52 dp at s = 1.00 and 1.08 (`OPEN:` if the planner rejects the
  measured 32 dp content minimum, `10 + L(Body Large) + 10` = 44 / 46 dp);
- two-line: `10 + L(Body Large) + L(Body Medium) + 10` → 64 dp at s = 1.00, 68 dp at s = 1.08.

CONTENT. Padding 16 dp left, 16 dp right. The content block (icon + text) centered vertically in the row's box
between the 10 dp spaces.
- Leading icon (player rows, presets rows): 20 dp Material Symbol, its box at x = 16 dp from the row's left,
  vertically centered on the row. Folder rows: the folder glyph; render rows: the audio glyph (the surfaces' own
  icon tables; not a ledger matter).
- Label text at x = 16 dp (no icon) or 16 + 20 + 12 = 48 dp (icon): one line of Body Large, end ellipsis at the
  row's right padding. Two-line rows: the label's line box on top, the supporting text's line box directly under
  it (no gap), the two-line block centered.
- Supporting text (Settings' value, the BPM form's value or "Not set"): one line of Body Medium, end ellipsis.
  "Not set" is a surface string drawn in the same supporting text style (the model's value stays empty).

COLORS BY STATE (roles):

| State | Container | Label | Supporting | Leading icon | State layer |
|---|---|---|---|---|---|
| Rest | none (the page's surface shows) | on surface | on surface variant | on surface variant | none |
| Hovered | none | on surface | on surface variant | on surface variant | on surface 8 % |
| Pressed | none | on surface | on surface variant | on surface variant | on surface 10 % (+ the press wave, states ledger) |
| Lit (checked) | secondary container | on secondary container | on secondary container | on secondary container | none |
| Lit, hovered | secondary container | on secondary container | on secondary container | on surface | on surface 8 % |
| Lit, pressed | secondary container | on secondary container | on secondary container | on surface | on surface 10 % |
| Disabled (Settings' greyed rows) | none | on surface 38 % | on surface 38 % | (no icon) | none; takes no hover, no press |

SHAPE. Every visible fill (the lit container, the hover layer, the press layer) is a rounded rectangle on the row's
box with 16 dp corners all round. The resting position shapes (16 outer / 4 inner) are never visible in the
standard style (no resting fill); the painter keeps the row's corner radius as a state anyway because it morphs:
on entering hover or press from rest, the corners spring from the position shape (4 dp inner, 16 dp outer) to 16 dp
(spring stiffness 800, damping ratio 0.6, the library's Expressive fast spatial spring; spec silent); on leaving,
back. A lit row is 16 all round at rest, so it does not morph. `OPEN:` the morph is visible only through the 8 %
hover layer's corners during its 80 ms fade-in; the planner may judge it not worth a spring (the spec states the
shapes, not the motion).

HOVER MOTION. The app's hover rule (CLAUDE.md "Hover"; `HoverLayer.java`'s head): in from 0 to 8 % over 80 ms
linear; out an instant drop to 3.2 % then 80 ms to 0; a pen's press is an exit; "Remove animations" ends it at once.
The lit container appears and leaves at once (no transition; the library's checked color change is not animated,
recalled, not read).

LIST SCROLL. The list scrolls and flings as the canvas's port of the platform's list physics does (the fling and
stretch ledger owns it; the rows never scroll on a tap, CLAUDE.md "the lists' rule").

---

## 3. The foot row of a page (and the docked toolbar it borrows from)

### Where the app uses it

| Foot | Content | Captures |
|---|---|---|
| The render player's foot | 6 keys at the left (Repeat One, the highlight pair, Up a Folder, Load in Place, Delete), the scrub (section 4), its time label, 3 keys flush right (Go to Start, Play / Pause, Next Track) | 10a, 10b, 10c, 07a |
| The trim presets' foot | flush right: the highlight pair (2 keys), the text buttons Save, Save As, Rename, Delete, Render | 11a |
| The BPM form's foot | flush right: the text button Render, greyed until the three fields are set | 11b, 11c |

Port: `player_surface.xml` (`player_foot`), `presets_bpm_page.xml` (`presets_bpm_page_buttons`), the keys
`player_surface_key.xml` / `presets_bpm_key.xml` (`Widget.Warptempo.Key`), the words `presets_bpm_word.xml` (the
theme's Expressive text button with its insets and minimum height removed).

### Spec (the nearest component: Material 3 Expressive's DOCKED TOOLBAR)

| Item | Value | Source |
|---|---|---|
| Height | 64 dp, FIXED ("By default all toolbars are 64dp high") | spec: toolbars_specs.pdf p.11; tokens "Docked toolbar container height 64dp" |
| Leading / trailing padding | 16 dp / 16 dp ("a minimum outside padding of 16dp") | spec: p.11; tokens "Docked toolbar leading padding 16dp", "trailing padding 16dp"; p.12 figure |
| Space between actions | min 4 dp, max 32 dp; "equal padding between items"; a configuration with 8 dp between items; a configuration with left and right alignment (groups at the ends, the middle filled) | spec: tokens ("max space between actions 32dp", "min space 4dp"); p.11; p.12 figures (32 dp default; "Fill" between leading, middle and trailing content; "Center-aligned, 8dp padding between items") |
| Alignment | center-aligned vertically | spec: p.11 |
| Container color (standard) | surface container | spec: p.10 (role 1 Surface container); tokens "Toolbar standard container color" (= surface container's light value) |
| Container shape | square (docked) | spec: tokens (pictogram); library `ShapeAppearance.M3.Comp.Toolbar.Docked.Container.Shape` |
| Icons | standard icon buttons: icon on surface variant; selected (a toggled button): container secondary container, icon on secondary container; disabled: on surface 38 % | spec: toolbars_specs_tokens.txt (standard icon color = on surface variant's value; selected button container = secondary container's; selected icon = on secondary container's; disabled 0.38) |
| State layers | hovered 8 %, pressed 10 %, in the icon's color | spec: tokens (Hovered 0.08, Pressed 0.1) |
| Elevation | none (docked) | spec: p.10 figure; library `Base.Widget.Material3.DockedToolbar` (no elevation item) |

### Library

`Base.Widget.Material3.DockedToolbar`: `minHeight` 64 dp (`m3_comp_toolbar_docked_container_height`), background
tint `colorSurfaceContainer`, padding start / end 16 dp (`m3_comp_toolbar_docked_container_leading_space` /
`_trailing_space`). Equal to the spec.

### As built on glass

| Foot | Bounds | Paddings, gaps | Ground |
|---|---|---|---|
| Player (10a / 10c) | [0,1216][2304,1344] → y 608..672 dp, 1152 x 64 dp, directly above the 48 dp navigation bar | NO padding at either end: the first key's cell starts at x = 0, the last ends at x = 1152; keys cell against cell (40 dp each, 0 gap): left group x 0..240; the slider view x 240..937.5 (its track 254..923.5, section 4); the time label x 937.5..1032 (21 dp tall, centered: y 629.5..650.5); right group x 1032..1152; all centered on y = 640 | the page's surface (the row paints nothing of its own) |
| Presets (11a) | [0,1264][2304,1344] → y 632..672 dp, 1152 x 40 dp (wrap_content: the keys' height) | flush right, no end padding, no gaps: keys 631..711, then Save 711..799, Save As 799..887, Rename 887..976, Delete 976..1064, Render 1064..1152 (each text button 88 dp wide at least, 40 dp tall) | surface |
| BPM (11b / 11c) | y 632..672 dp, 40 dp | Render 1064..1152, flush right, greyed in 11b and 11c (two fields still "Not set") | surface |

The list above each foot ends at the foot's top edge (player list to 608 dp, presets / BPM rows to 632 dp).

### Discrepancies

| # | Port | Spec (docked toolbar) | Rebuild takes |
|---|---|---|---|
| 3.1 | Player foot 64 dp; presets / BPM feet 40 dp | 64 dp | `OPEN:` one height for every page foot (64 dp, the docked toolbar's)? The architect's ruling covers the two scrubs' rows only ("the scrubs get their room", 2026-12-01) |
| 3.2 | No outside padding (player, presets, BPM) | 16 dp min | `OPEN:` spec's 16 dp, unless the foot rows stay "plain rows of keys" (below) |
| 3.3 | 0 dp between keys (the key rows' "one run" rule) | 4 dp min between actions | `OPEN:` the main page's rows ran cell against cell by his word (2026-12-01, the main page's two rows); whether that word extends to the page feet is not recorded |
| 3.4 | Ground: the page's surface | surface container | `OPEN:` (below) |
| 3.5 | The words are text buttons 88 dp min wide | (button ledger) | button ledger |

stock_deviations.md records the scrub rows as a knowing departure: "plain rows of keys around the stock slider on
the rows' ground ... the height borrowed, the component not", under "His option A (architect 2026-12-01): the stock
slider kept and given its room". His quoted word rules the room (64 dp); "the component not" (no docked-toolbar
container, padding or tone) is the port's own choice recorded beside it. So for the rebuild: the 64 dp height is
his; the rest is open to the spec. `OPEN:` (one decision for all page feet, the score viewer's row and the marker's
editor row) — adopt the docked toolbar whole (surface-container ground, 16 dp ends, 4 to 32 dp between items) or
keep plain rows on the page's ground with the keys cell against cell.

### Drawing recipe

Written for the two candidates; the shared part first.
- The foot is a full-width band at the page's bottom (above the system's navigation bar), square corners, no
  shadow, no divider line above it. Its contents are vertically centered on the band's middle: 40 dp key cells
  (the key ledger's component: 24 dp icon in a 40 dp cell), text buttons 40 dp tall (button ledger), the scrub
  (section 4) and its time label.
- Order, player: [left keys] [scrub, taking all remaining width] [time label] [right keys]. Presets: everything
  flush right, [highlight pair] [Save] [Save As] [Rename] [Delete] [Render]. BPM: [Render] flush right.
- CANDIDATE A, AS BUILT: height 64 dp (player) / 40 dp (presets, BPM); ground the page's surface; 0 dp end
  padding; items cell against cell (0 dp gaps); the time label directly against the right keys.
- CANDIDATE B, THE SPEC: height 64 dp for every foot; ground surface container; 16 dp at each end; between
  adjacent items an equal space in [4, 32] dp (4 dp between keys of one group recommended, the spec's minimum,
  keeping the groups dense; `OPEN:` the gap value); the scrub takes the remaining width.
- The lit / greyed state of every key and word is the model's (KEYS / OVERLAY sections); greyed = on surface 38 %
  (button / key ledgers).

---

## 4. The scrub (Material's slider) and its time label

### Where the app uses it

The render player's foot (10c: 1_expo.wav playing, the knob mid-way, 00:59 / 01:54 in NOTES, the dump read a
second later 01:01 / 01:54) and the score viewer's row (14: 01:55 / 06:00). Port: `Slider` in `player_surface.xml`
and `main.xml` (`score_slider`), the theme's `sliderStyle` = `Widget.Material3Expressive.Slider.Xsmall`; the labels
`player_time` (Body Medium) and `score_label` (Body Large); `PlayerSurface.showScrub`, `MainPageSurface.seatSlider`.

### Spec (Expressive slider, standard configuration, size XS, horizontal, no stops, value indicator shown while
pressed)

| Item | Value | Source |
|---|---|---|
| Size in use | XS (the default; "S, M, L, XL" available on Views) | spec: sliders_specs.txt Configurations ("XS (default)"); glass track 16 dp = XS |
| Track height (active and inactive) | 16 dp | spec: sliders_specs.txt ("Slider active track height 16dp", "inactive track height 16dp"); p.17 table (XS 16dp), p.17 figure (16) |
| Track outer corners (the two ends) | 8 dp (XS "Track shape 8dp": fully round on a 16 dp track) | spec: p.17/18 table ("Track shape XS 8dp"); figure |
| Track inner corners (at the gaps round the handle) | small; the value is a pictogram only | spec: tokens "Slider active track inner corner size" (no value in text): not in hand; library 2 dp (below) |
| Handle | 4 dp wide, 44 dp tall, fully round ends (2 dp radius), centered on the track's middle; the handle stands at the value's x | spec: tokens ("Slider handle height 44dp", "handle width 4dp"); p.17 table (XS handle 44 x 4) |
| Handle when pressed (dragged) | 2 dp wide | spec: tokens ("Slider pressed handle width 2dp") |
| Handle when focused | 2 dp wide (no focus in this app) | spec: tokens ("focus handle width 2dp") |
| Handle when hovered | 4 dp (unchanged); the hover state layer tokens are deprecated: no hover visual | spec: tokens (Hovered / Handle "hover handle width 4dp"; "[Deprecated] State layer") |
| Gap between handle and each track part | 6 dp, from the handle's EDGE to the track's end | spec: tokens ("active handle leading space 6dp", "trailing space 6dp", "padding 6dp"); p.17 figure measured: 16 px and 16.5 px = 5.8 / 6.0 dp each side of the 4 dp handle |
| Stop indicator | one 4 dp dot (circle) at the inactive track's trailing end, vertically centered on the track; trailing space 4 dp (the dot's right edge 4 dp from the track's end) | spec: tokens ("Slider stop indicator size 4dp", "stop indicator trailing space 4dp"); p.17 figure measured (dot 4.0 dp, its right edge 4.0 dp from the track end; 6 dp above and below it on the 16 dp track) |
| Value indicator (label) | a container 44 dp tall: 12 dp top padding + the label's 20 sp line + 12 dp bottom; 16 dp side padding (48 dp wide for a two-digit value); fully rounded (a stadium, corner = height / 2); its bottom 4 dp above the handle's top; centered on the handle's x | spec: p.17 figure (12 / 12 above and below "40", 16 at the side, 4 to the handle; measured 48.7 x 44.4 dp, gap 4.0 dp); p.17/18 table ("Label container height 44dp", "width 48dp"); tokens "value indicator active bottom space 12dp" |
| Value indicator label type | 14 sp / line 20 sp / tracking 0.5 sp / weight 400 (the tokens; nearest role Body Medium, whose tracking is 0.25: the tokens differ) | spec: tokens Pressed / Value indicator ("label size 14pt, line height 20pt, tracking 0.5pt, weight 400") |
| When the value indicator shows | in the pressed state (figure 5 "Pressed" shows it; also focused) | spec: p.16 States figure |
| Colors, enabled | active track primary; inactive track secondary container; handle primary; stop indicator on the inactive track on secondary container, on the active track on primary; value indicator container inverse surface, its label inverse on surface | spec: p.15 (roles 1 to 9) and tokens |
| Colors, pressed | active track primary, inactive secondary container, handle primary (unchanged) | spec: tokens Pressed |
| Colors, disabled | handle on surface 38 %; active track on surface 38 %; inactive track on surface 12 %; stop indicator on the inactive track on surface, on the active track inverse on surface (opacity: only the deprecated container token, 0.38) | spec: tokens Disabled |
| Motion | not stated on the specs page | not in hand |

### Library (as built, where it differs or the spec is silent)

| Item | Value | Source |
|---|---|---|
| Size preset | `Widget.Material3Expressive.Slider.Xsmall`: track 16 dp, handle 44 dp, track corner 8 dp | library: that style; `m3_comp_slider_xsmall_*` |
| Handle | 4 x 44 dp, corners width / 2; on press width × 0.5 rounded (2 dp), set at once (no animation); back to 4 dp at the lift | library: `BaseSlider.updateThumbWidthWhenPressed` (`THUMB_WIDTH_PRESSED_RATIO`, `ldc 0.5f`, `Math.round`), `setThumbSize` (`setAllCorners(width / 2)`), `resetThumbWidth` |
| Gap | `thumbTrackGapSize` 6 dp (`m3_comp_slider_active_handle_leading_space`), but drawn from the handle's CENTER LINE minus 2 dp: the visible gap is 4 dp (glass, below) | library: `Widget.Material3.Slider`; glass |
| Inner corners | 2 dp (`trackInsideCornerSize`) | library: `Widget.Material3.Slider` |
| Stop indicator | 4 dp, its center at the track's end minus half the track height (8 dp): the dot's right edge 6 dp from the end | library: `trackStopIndicatorSize` 4 dp; glass |
| Value label | `Widget.Material3.Slider.Label` (parent `Widget.Material3.Tooltip`): text Body Small (12 sp / 16 sp) inverse on surface on inverse surface, padding 10 dp start / end and 12 dp top / bottom, min height 32 dp, min width 28 dp, shape full (pill); 4 dp above the handle (`mtrl_slider_label_padding`); per stock_deviations.md the label drawable reads neither the side nor the bottom padding per edge | library: those styles; `m3_comp_plain_tooltip_supporting_text_type` = Body Small; stock_deviations.md "A slider's value label" |
| Label motion | enter 400 ms (`motionDurationMedium4`), easing emphasized (`path M 0,0 C 0.05,0 0.133333,0.06 0.166666,0.4 C 0.208333,0.82 0.25,1 1,1`); exit 150 ms (`motionDurationShort3`), emphasized accelerate cubic-bezier(0.3, 0, 0.8, 0.2); what the value animates (a scale from the label's bottom center with a fade) recalled, not read | library: `BaseSlider` static init (`LABEL_ANIMATION_ENTER_DURATION_ATTR` = `motionDurationMedium4`, exit `motionDurationShort3`, `motionEasingEmphasizedInterpolator`, `motionEasingEmphasizedAccelerateInterpolator`); `m3_sys_motion_duration_medium4` 400, `_short3` 150 |
| Halo | transparent (`haloColor #00FFFFFF`): no halo | library: `Widget.Material3.Slider` |
| Widget height | 48 dp (`mtrl_slider_widget_height`) | library |
| Track's inset in the view | 14 dp from each end of the slider's view to the track's end (glass) | glass (the library computes it; not read) |

### As built on glass

| Measure | 10c (player) | 14 (score row) |
|---|---|---|
| Slider view (dp) | x 240..937.5 (between the left keys and the time label), in the 64 dp foot | x 132..906 (8 dp margins: after the lead keys at 124, before the label at 914) |
| Track | y 632..648 dp (16 dp), centered in the foot (foot middle y = 640); x 254..923.5: 14 dp in from each end of the view | y 632..648; x 146..892: 14 dp in from each end |
| Track ends | fully round, radius 8 dp (measured profile) | same |
| Active part | x 254..592.8 (primary) | x 146..382.3 |
| Gap, handle, gap | 3.7 dp, handle 4.0 dp (x 596.5..600.5), 4.25 dp (the visible gap ≈ 4 dp, the value's x not on the pixel grid) | 3.75 / 4.0 / 4.25 dp |
| Handle | 44 dp tall, y 618..662, centered on the track | same |
| Inner corners | ≈ 2 dp | same |
| Stop dot | 4 x 4 dp, centered vertically (y 638..642), x 913.5..917.5: right edge 6 dp from the track end | right edge 6 dp from the end |
| Value label | not captured (no capture holds the knob) | not captured |
| Time label | `01:01 / 01:54`, x 937.5..1032, 21 dp tall (Body Medium's natural box), y 629.5..650.5 (centered), directly against the right keys (0 dp) and 14 dp after the track's end | `01:55 / 06:00`, x 914..1020, 23 dp tall (Body Large's natural box), 8 dp margins either side |

### Discrepancies

| # | Port | Spec | Rebuild takes |
|---|---|---|---|
| 4.1 | Visible handle-to-track gap 4 dp | 6 dp from the handle's edge | spec |
| 4.2 | Stop dot's right edge 6 dp from the track end | 4 dp (trailing space) | spec |
| 4.3 | Value label Body Small 12 sp, 10 dp sides, min height 32 dp (library) | 14 sp / 20 sp / 0.5 / 400, 16 dp sides, 12 + 20 + 12 = 44 dp tall | spec (stock_deviations.md records it as inside the library, "not patched": no ruling of his the other way) |
| 4.4 | Time label Body Medium (player) vs Body Large (score) | silent (the time label is ours) | ONE role for both: `OPEN:` Body Medium or Body Large |
| 4.5 | The slider's room: player view flush between keys (0 margins), score view 8 dp margins | silent | one rule for both rows (follows 3.3 / OPEN) |
| 4.6 | Handle narrows at once on press | spec gives the widths, no motion | at once (library; spec silent) |

### Drawing recipe

GEOMETRY (all dp; the track's left end `x0`, right end `x1`, the value's fraction `v` ∈ [0, 1]; the handle's center
`h = x0 + v · (x1 − x0)`; the track's center line `yc`, the row's vertical middle):
- `x0` / `x1`: the slider's own room is whatever its row gives it (section 3 / 5); inside that room the track
  starts and ends 14 dp in (as built; the spec states no inset; it leaves room for the 44 x 48 dp value indicator
  only partly: `OPEN:` keep 14 dp, or 0 dp with the row's own spacing deciding — the indicator is drawn above the
  row and may overhang it either way).
- Handle: a 4 dp × 44 dp rounded rectangle (radius 2 dp) centered on (`h`, `yc`). While pressed: 2 dp × 44 dp,
  radius 1 dp, same center; the width changes at once at the down and at the lift.
- Active track: a 16 dp-tall rounded rectangle from `x0` to `h − w/2 − 6` (w the handle's current width), its left
  corners 8 dp, its right corners 2 dp. Not drawn where its length < its corner needs (v near 0: draw nothing when
  `h − w/2 − 6 ≤ x0`; `OPEN:` the spec's figure does not show v = 0; the library draws nothing there).
- Inactive track: from `h + w/2 + 6` to `x1`, left corners 2 dp, right corners 8 dp, same rule at v near 1.
- Stop indicator: a 4 dp circle centered at (`x1 − 4 − 2`, `yc`), drawn on the inactive track (hidden under the
  active track or the gap when the handle passes it: the library hides it when the handle covers; recalled).
- Value indicator, shown while pressed: a stadium, height 44 dp, width `16 + text width + 16` (min 48 dp), corners
  22 dp, centered on `h`, its bottom at `yc − 22 − 4` (4 dp above the handle's top); the text: the model's
  `positionWords` (`mm:ss`), 14 sp / 20 sp / tracking 0.5 sp / weight 400 (font-scaled), centered. Enter: animate
  over 400 ms with the emphasized easing; exit over 150 ms with emphasized accelerate (library; spec silent).
  `OPEN:` what the animation drives: the library's tooltip reveal (scale about the bottom center plus alpha) is
  recalled, not read — read `TooltipDrawable.setRevealFraction` before painting it. The indicator may overhang the
  foot and draws over the list above.

COLORS (roles):

| State | Active track | Inactive track | Handle | Stop dot (on inactive) | Value indicator |
|---|---|---|---|---|---|
| Enabled / pressed | primary | secondary container | primary | on secondary container | inverse surface, text inverse on surface |
| Disabled (no item, `scrub.live` false) | on surface 38 % | on surface 12 % | on surface 38 % | on surface (`OPEN:` opacity: 38 % recommended, the only number the spec gives, on a deprecated token) | not shown |

No hover visual on the slider (spec; CLAUDE.md "Not hovered: a slider").

INPUT (unchanged from the port, for the painter's hit test): the whole slider's room is the touch area; a down on
the track jumps the handle there; the drag carries the handle and the indicator; the seek is made at the lift
(CLAUDE.md "THE SCRUB").

THE TIME LABEL: one line, the model's `mm:ss / mm:ss` (whole seconds floored), on surface, its line box centered on
the row's middle, never ellipsized (its width the text's). Role per `OPEN:` 4.4.

---

## 5. The score viewer's row

*(Retired 2026-12-06: the score viewer's row and its box left the main page; the score is a full-screen page whose foot row is the render player's scrub row, `apk/res/layout/scrub_foot.xml`, `ScrubFoot`, `ScoreSurface`. This section is the record.)*

### Where the app uses it

The score viewer (capture 14; CLAUDE.md "THE SCORE VIEWER"): shown in the main page's bottom row's stead while the
score viewer is the overlay. Port: `main.xml` `bottom_score` (and its head comment), `MainPageSurface`'s score row
(`attachScoreRow`, `seatSlider`), `main_page_score_key.xml`, `kScoreRowU` / `kBottomRowU` (`modal_box.h`).

### Spec

No component of its own: the nearest is the docked toolbar (section 3's table: 64 dp, 16 dp ends, 4 to 32 dp
between items, surface container, square); its slider is section 4's.

### As built on glass (14)

| Element | Bounds (dp) | Note |
|---|---|---|
| Row | x 0..1152, y 608..672 (64 dp) | stands over the 40 dp bottom row (632..672) and the canvas's last 24 dp (608..632); opaque, the main window's ground (`?android:attr/windowBackground` = surface container highest, the rows' slate) |
| Padding | 4 dp start, 4 dp end | port `main.xml` |
| Lead keys | x 4..124, y 620..660: Reset Range, Set as Start, Set as End (40 dp cells, 0 gap) | |
| Slider view | x 132..906 (8 dp margin each side) | track x 146..892 (section 4) |
| Label | x 914..1020, y 628.5..651.5, Body Large, 23 dp natural box, 8 dp after the slider | |
| Trail keys | x 1028..1148 (8 dp after the label): Skip Back, Play / Pause, Skip Forward (or Previous Page, Next Page on the page road) | |
| Above it | the canvas's score page box is drawn shorter by the 24 dp overhang (`score_row_overhang_px`) | |

### Discrepancies

| # | Port | Spec / the player's foot | Rebuild takes |
|---|---|---|---|
| 5.1 | 4 dp ends, 8 dp margins round the slider and label | player foot: 0 ends, 0 margins; docked toolbar: 16 dp ends, 4..32 between | one rule for both scrub rows (CLAUDE.md symmetry): `OPEN:` with 3.2 / 3.3 |
| 5.2 | Label Body Large | player: Body Medium | 4.4 |
| 5.3 | Ground surface container highest (the main page's rows) | docked toolbar: surface container | `OPEN:` with 3.4; note the main page's rows stand on surface container highest by his ruling (CLAUDE.md "THE GROUND"), so the row matching the bottom row it covers is coherent |

### Drawing recipe

- A band 64 dp tall, full width, its bottom edge on the bottom row's bottom edge (directly above the navigation
  bar): it covers the bottom row (40 dp) and the canvas's last 24 dp; opaque; ground surface container highest (as
  built; `OPEN:` 5.3). It takes the pen over its whole box (touch and hover), so nothing under it receives input.
- Contents vertically centered on the band's middle: [lead keys: 3 × 40 dp cells] [the scrub, taking the remaining
  width] [the time label] [trail keys: 3 × 40 dp cells]; ends and gaps per the one rule decided for 3.2 / 3.3 / 5.1
  (as built: 4 dp ends, 8 dp before the slider, 8 dp after it, 8 dp after the label, keys 0 dp apart).
- The scrub: section 4. The label: section 4's time label.
- The canvas's score page box: shortened by `64 − 40 = 24` dp (as built, `kScoreRowU` − `kBottomRowU`).
- A timed notice stands above the band while it shows (the notices ledger).

---

## 6. The marker's editor row

(2026-12-03: THE ROW LEFT. Every editor, a marker's and a bound's included, is the one-field dialog of section 6 of `02_dialogs_notices_fields.md`, its refusal on the field's error line; no field has an end icon and nothing completes (CLAUDE.md, Surfaces, THE EDITORS; `../closed_questions.md`, The canvas redrawn). What follows is the record of the row.)

### Where the app uses it

A marker's flag editor or an iteration bound's editor (CLAUDE.md "THE EDITORS": the field, then Step Down, Step Up,
Toggle Inherit, Complete, Cancel; pinned above the system keyboard, floating over the canvas, the canvas never
relaid). Captures: 13 (keyboard up; the row is NOT visible: it sat under the keyboard, NOTES item 13; its dump has
the bounds) and 13b (the architect's hand screenshot with the keyboard put down, no dump: the row visible at the
canvas's foot, field empty and focused, label "Label"). Port: `apk/res/layout/editor_surface_row.xml`,
`EditorSurface.java` (`seatRow`: a translation by the IME inset's overlap). THE CAUSE OF CAPTURE 13, AS READ IN AOSP: the inset is not 0 (the keyboard's inset reaches a window under `adjustNothing`), but the window's content root consumes the dispatch, so no view under it, the row among them, heard one: the row's own listener never ran. The listener now sits on the activity's decor view, calls the decor's own handling first and then seats the row; unproven on the tablet.

### Spec

No component: stock_deviations.md ("The marker's editor | A row of ours pinned above the keyboard ... No stock shape
for a field with its own keys above the keyboard"). The port borrows the baseline bottom app bar's ground and side
padding; the spec replaces the bottom app bar with the docked toolbar (toolbars_specs.pdf p.2/3: "The baseline
bottom app bar is no longer recommended. It should be replaced with the docked toolbar"): 64 dp, 16 dp ends, 4 to
32 dp between items, surface container. The field is the outlined text field (the text-field ledger owns its
numbers: container 56 dp, 4 dp corners (extra small), outline 1 dp, focused 2 dp, the floating label; spec:
text_fields_specs, INDEX.md's summary).

### As built (dump 13 + the 13b PNG, reconciled)

| Element | Dump 13 (dp) | 13b PNG (dp) | Note |
|---|---|---|---|
| Row | x 0..1152, y 561..632, 71 dp tall | y 561..632 (px 1122..1264), 71 dp | the same place with the keyboard up (13) and down (13b): its bottom on the bottom row's top edge (632), covering the canvas's last 71 dp; full width, opaque |
| Row ground | surface container (port `?attr/colorSurfaceContainer`) | one uniform tone over the whole row INCLUDING the field's interior (the outlined field has no fill), lighter than the canvas's | roles only |
| Row padding | 4 dp all four sides (port `android:padding="4dp"`) | top 561→565, bottom 628→632: 4 dp | |
| TextInputLayout | x 4..948, y 565..628 (63 dp: 6 dp of label room + the 57 dp box) | | the label's room is half the collapsed label's height above the box (port comment, `TextInputLayout.calculateLabelMarginTop`) |
| Outlined box | EditText x 4..948, y 571..628, 944 x 57 dp | outline x 4..948, y 571..628; stroke 2 dp (focused) on all sides; corners ≈ 4 dp | 57 dp, not the spec's 56 (text-field ledger) |
| Floating label | | "Label", Body Small-sized glyphs (cap ink y 567.5..576.5) centered on the top stroke's center line (y 572); THE NOTCH: the top stroke stops at x = 16 dp and resumes at x = 57.5 dp; the label's ink spans x 21..52.5 dp: about 4 to 5 dp clear either side of the word; the stroke runs from the corner (x 4) to the notch | text-field ledger owns the notch's padding |
| Keys | 5 × 40 dp cells, x 948..1148, y 576.5..616.5, cell against cell, 4 dp end padding; centered on the ROW's middle (596.5), 3 dp above the box's middle (599.5) | 24 dp glyphs centered in the cells: `keyboard_arrow_down`, `keyboard_arrow_up`, `link`, `keyboard_tab`, `close` | Step Down, Step Up, Toggle Inherit, Complete, Cancel; each greyed where the model says it means nothing |
| Field width | 944 dp = 1152 − 4 − 4 − 5 × 40 | | the field takes all the width the keys leave |
| With the keyboard up | the row stays at y 561..632, under the IME (13): `EditorSurface.seatRow`'s lift never happened (the row's own inset listener never ran: the content root consumed the dispatch; the inset itself is not 0) | | a port defect, not a design; fixed since 2026-12-02 by the listener on the decor view, pending the glass |

13b SETTLES: the row's height (71 dp), its place when the keyboard is down (bottom on the bottom row's top edge),
its padding (4 dp), the field's box (944 x 57 dp, 4 dp corners, 2 dp focused stroke), the label's notch, the keys'
cells (5 × 40 dp, no gaps, 4 dp end padding), the keys' vertical centering on the row (not on the field's box), and
that the ground covers the field's interior. 13b DOES NOT SETTLE where the row stands while the keyboard is up (it
must stand on the keyboard's top edge; the port never showed it there).

### Discrepancies

| # | Port | Spec (docked toolbar / text field) | Rebuild takes |
|---|---|---|---|
| 6.1 | Row 71 dp (4 + 6 + 57 + 4) | docked toolbar 64 dp; the field alone is 56 dp + its label's overhang | `OPEN:` (below) |
| 6.2 | 4 dp padding | docked toolbar 16 dp ends | `OPEN:` with 3.2 |
| 6.3 | Keys cell against cell, flush against the field | 4 to 32 dp between actions | `OPEN:` with 3.3 |
| 6.4 | Keys centered on the row, 3 dp above the box's middle | toolbar items center-aligned | center the keys on the outlined box's middle (the visible field), recommended |
| 6.5 | Box 57 dp | 56 dp | text-field ledger |
| 6.6 | Row hidden under the keyboard | pinned above it | the rebuild (an architecture point, below) |

### Drawing recipe

- Place: the row's bottom edge stands on `max(bottom row's top edge, keyboard's top edge)`: with the keyboard down,
  on the bottom row (as 13b); with the keyboard up, on the keyboard's top edge, over the canvas. The canvas is never
  relaid (the row is drawn over it). `OPEN:` the custom chrome has no Android View to host the system keyboard's
  input connection: how the rebuild brings up the IME, receives its text and reads its height (the planner's
  architecture question; it decides whether this row can stand above the keyboard at all).
- Box: full width; height `4 + labelRoom + fieldBox + 4` as built (71 dp at s = 1.08, with labelRoom 6 dp and the
  57 dp box; the text-field ledger's numbers replace both: with its 56 dp box and a label room of half the floating
  label's line box, `L(Body Small)/2` rounded: 8.5 → 8 dp at s = 1.08 if that rule is kept, `OPEN:`). Ground:
  surface container, opaque, covering the field's interior (the outlined field has no fill of its own). Square
  corners, no shadow, no divider.
- Field: the outlined text field (text-field ledger), focused while the row stands (2 dp primary stroke, the
  floating label "Label" / "Lower Bound" / "Upper Bound" from the model's `editor_label`, notched into the top
  stroke), from x = 4 dp to the first key's cell (as built; 16 dp per `OPEN:` 6.2), its box's bottom 4 dp above
  the row's bottom.
- Keys: five 40 dp key cells (the key ledger), right-aligned with a 4 dp end padding (as built), no gaps (as
  built; `OPEN:` 6.3), vertically centered on the outlined box's middle (6.4). Glyphs: `keyboard_arrow_down`,
  `keyboard_arrow_up`, `link`, `keyboard_tab`, `close`. Greyed per the model (`step_keys_live`, `pass_key_live`,
  `tab_key_live`): on surface 38 %. Hover names: Step Down, Step Up, Toggle Inherit, Complete, Cancel (the
  platform's word).
- A refused commit keeps the field and raises a timed notice above the row (the row has no room under its field
  for an error line: stock_deviations.md, kept).

---

## Open questions

For the planner, unless marked "architect".

1. THE ONE-LINE LIST ROW'S HEIGHT (section 2, the trouble spot). Two Expressive figures measure 52 dp (content box
   32 dp); the line rule alone gives 44 dp (46 at s = 1.08); the port shows 43. Recommendation: 52 dp, i.e. one-line
   = `10 + max(32, L(Body Large)) + 10`: two independent spec figures agree, and the spec is level 1. The two-line
   row is unambiguous: `10 + L(Body Large) + L(Body Medium) + 10` (64 dp at s = 1.00, 68 at s = 1.08).
2. ONE SIDE INSET FOR EVERY LIST (2.4): the port has 0 dp on three lists and 8 dp on the presets'. Symmetry wants
   one value; with 0 dp the lit row's 16 dp corners sit at the screen's edges (10c).
3. THE PAGE FEET, THE SCORE ROW AND THE EDITOR ROW AS DOCKED TOOLBARS (3.1 to 3.4, 5.1, 5.3, 6.1 to 6.3), architect
   if it reads as a design change: his 2026-12-01 option A ruled the scrub rows' 64 dp; "the component not" (no
   surface-container ground, no 16 dp ends, keys cell against cell) was the port's choice. Adopt the docked toolbar
   (spec) for all, or keep plain rows? And do the presets / BPM feet become 64 dp too?
4. ONE TYPE ROLE FOR THE TWO TIME LABELS (4.4): Body Medium (player) or Body Large (score, matching the bottom row's
   timestamp).
5. THE SCRUB'S TRACK INSET (14 dp in from its room, as built) or none (the row's spacing decides).
6. THE CORNER SPRING ON THE LIST ROWS (section 2): visible only through the 8 % hover layer's corners; keep the
   library's spring (stiffness 800, damping 0.6) or let the hovered shape stand at once.
7. THE SYSTEM KEYBOARD UNDER A CUSTOM CHROME (section 6): the rebuild needs an input connection and the keyboard's
   height to pin the marker's row above it, and the one-field dialogs need the same; this is an architecture point
   for the plan, not a ledger number.
8. The value indicator's reveal (what the 400 / 150 ms animation drives) and the disabled stop dot's opacity: small,
   read the library class / take 38 %.

## Not in hand

- The Expressive list item's height as a printed number (the spec's page prints only Baseline heights; the
  Expressive figures carry paddings only). Compose's Material 3 Expressive `ListItem` source would state its
  minimum height (not read; the earlier 56 / 72 dp were Compose's Baseline `ListTokens`).
- The spec's values of the list shape tokens as numbers (the table shows pictograms; read here by measuring them).
- The slider's track inner corner size as a spec number (pictogram only; library 2 dp).
- The app bar title's ellipsis rule, and any spec motion for the app bar's tint, the list's shape morph, the slider's
  handle and value indicator (the specs pages state none; the guidelines pages were not read for motion).
- `TooltipDrawable.setRevealFraction` (the slider label's animation), `AppBarLayout`'s color evaluator: library
  classes not disassembled.
- The text-field numbers for section 6 (container, label room, notch padding): the text-field ledger's.
