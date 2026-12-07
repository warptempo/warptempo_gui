## Summary

Counts (rows of the tables below): MATCH 61, RECORDED 30, CLOSED 5, MISS 1, LOOK 2, LIB≠SPEC 7, SILENT 6, USE 9 (8 findings; one is listed twice, in the list table and the states table). Not settled: 4 rows (the list item's hovered shape, the toolbar's elevation, the slider's inside corner, the word keys' label color). Out of scope: 1 (focus).

Glass: `tmp/s226/cap/` p1, p2, p3, p5, p5b, p6 (palette `system`, dark), measured in device px (dp = px / 2), colors through `road.py srgb`. Not captured: a scrolled (lifted) bar, a hovered or pressed row or key, the BPM form, the page scrub, a held knob, a page mid-transition, anything under `material`.

Two Stock's columns are incomplete against the pages read (see Stale lines):
- "The scrubs' rows" does not name the toolbar's 16 dp ends.
- "The pages' motion" names the library, though the spec sends forward-and-backward to the platform's default.

1. **MISS. The presets and BPM foot rows' ends are 4 dp.**
   - Spec: "a minimum outside padding of 16dp" (`toolbars_specs.txt:355-356`). "As long as there's a minimum of 16dp padding on the leading and trailing edge, arrange controls inside however you see fit" (`toolbars_guidelines.txt:149-150`). Tokens: "Docked toolbar leading padding 16dp" (`toolbars_specs_tokens.txt:204-206`).
   - Library: `Base.Widget.Material3.DockedToolbar`, `paddingStart/End` 16dp (`values.xml:4712-4713`), on the shipped `DockedToolbarLayout`.
   - Ours: `layout/page_shell.xml:109-110`, `paddingStart/End` 4dp on a plain `LinearLayout`.
   - Glass: `p3_presets` buttons at [8,1240]..[2296,1320], so 4 dp ends.
   - Ruled in `design_as_it_stands.md` ("EVERY FOOT ROW … TAKES THE ROWS' OWN 4 dp ENDS"), but there is no `stock_deviations.md` line. The player's and score's feet are covered by "The scrubs' rows".
2. **LOOK. The foot rows' keys abut, 0 dp apart.**
   - Spec: "Docked toolbar min space between actions 4dp", "max … 32dp" (`toolbars_specs_tokens.txt:208-210`). "The 32dp padding between items is just the default" (`toolbars_guidelines.txt:150`). The p.12 figure shows "Center-aligned, 8dp padding between items".
   - Library: no spacing attribute found.
   - Ours: no margins in `presets_bpm_foot.xml` or `scrub_foot.xml` (lead and trail groups).
   - Glass: p3 keys at 1254 / 1334 / 1414 px and the five 88 dp word keys contiguous. The p5 lead keys are contiguous.
   - A mock would show the presets foot with 0 dp beside 4 dp and 8 dp spacing.
   - The main page's own 0 dp runs are RECORDED ("The rows' runs") and closed ("Gaps between the groups of plain keys"). Neither line names the pages' feet.
3. **LOOK. Two disabled word keys show touching grey pills.**
   - Glass: Rename [1766..1944] and Delete [1944..2120] px. Each pill is 525255, on-surface at 0.12 over the 3A3A3D band. They meet at mid-height (`p3_presets`).
   - Cause: the theme's text button (`presets_bpm_word.xml:16`, `?attr/borderlessButtonStyle` → `Widget.Material3Expressive.Button.TextButton`) draws a disabled container, and the keys have no space between them.
   - The library's toolbar text button (`Widget.Material3.DockedToolbar.TextButton`, `values.xml:9180-9184`) would put its disabled container on the band's own surface container, so it would be invisible.
   - A mock would show the presets foot with Save, Rename and Delete greyed: as now, against the toolbar's text button.
4. **USE. The scrub seeks only at the drop.**
   - Spec: "Changes made with sliders must take effect immediately, so people can understand the effects of their selection as they're moving the slider" (`sliders_guidelines.txt:37`).
   - Ours: carrying the knob seeks nothing; the seek is made at the drop (`ScrubFoot.java:116-160`; `design_as_it_stands.md`, THE SCRUB IS MATERIAL'S SLIDER).
   - No `stock_deviations.md` line. The pre-port line on the lift's seek sits under "Reopened or moot" (`closed_questions.md:1526`).
5. **USE. A lit row is told apart by color alone.**
   - Spec: "don't rely on color as the only visual cue"; "Use two visual cues … like a leading checkmark and filled color" (`lists_accessibility.txt:36, :45`).
   - Ours: the checked card changes its container (404659) and its content color (DCE2F9), and its drawing stays the same outlined folder or audio file (`player_surface_row.xml`, `presets_bpm_row.xml`).
   - Glass: `p2_projects`, `p5b_player_lit`.
6. **USE. Rows that act also stay lit.**
   - Spec: "Single-action list items: … Can't be toggled into a persistent selected state" (`lists_guidelines.txt:403-407`).
   - Ours: Projects (tap opens), Renders (tap plays) and Presets (tap applies and closes) light the open project, the playing render or the matching preset (`design_as_it_stands.md`, A ROW IS LIT ONLY WHERE IT REFLECTS SOMETHING, architect 2026-11-27).
   - The spec's single-select list "can feature a single-selection component such as a radio button" (`:366`).
7. **LIB≠SPEC. The slider's gap between handle and track is 4 dp, not 6.**
   - Spec: "Slider active handle leading space 6dp" (`sliders_specs_tokens.txt:137`). The p.17 figure's 6 dp bracket runs from the handle's edge to the track.
   - Library: `thumbTrackGapSize` 6dp (`values.xml:9813`), measured from the thumb's center (`BaseSlider.java:2829-2851`).
   - Glass: 4 dp edge to track (`p6_score` 1606→1613 / 1621→1629 px; `p5_player` 552→560 px).
   - Reachable: `thumbTrackGapSize` on the scrub's slider.
8. **LIB≠SPEC. The pages' motion is 450 ms both ways.**
   - Spec, suggested pairs: "Emphasized 500ms Begin and end on screen". "Transitions that exit, dismiss, or collapse an element use shorter durations" (`easing_applying-easing-and-duration.txt:34, :179`).
   - Library: `motionDurationLong1` 450 (`values.xml:1806`). The platform default is also 450 ms (`activity_open_enter.xml`).
   - Ours: 450 ms in and out (`anim/page_forward_enter.xml:16, :21`; `page_backward_exit.xml:12, :17`; `PageShell.mainPageHalf`).
   - His "re: transition, good, keep." (`ruled_not_built.md:104`) covers the transition as built.
9. **USE. No accessibility label on the foot's glyph keys or on the scrub.**
   - Spec: "All actions inside the toolbar should follow their respective accessibility guidelines" (`toolbars_accessibility.txt`, Labeling). "The accessibility label for a slider is typically the same as the slider's adjacent text label" (`sliders_accessibility.txt:102`).
   - Ours, keys: tooltip text only (`ScrubFoot.java:185`; `PresetsBpmSurface.java:249`).
   - Ours, slider: no `contentDescription` or `labelFor` (`scrub_foot.xml:22-37`).
   - Glass: `content-desc=''` on every foot Button in p3, p5 and p6, and the Slider is absent from the dumps. The score's picture also has none (SILENT: no image page in hand).
10. **USE. Page-specific actions sit in a docked toolbar.**
    - Spec: docked "best used for global actions that remain the same across multiple pages"; floating "best used for contextual actions relevant to the body content or the specific page" (`toolbars_guidelines.txt:39, :43`).
    - Ours: every page's foot is a docked-style band of that page's own actions.
    - The main page's rows as floating pills are CLOSED (Round 22). The pages' feet have no line beyond "The scrubs' rows".
11. **USE. Render, the presets' and the BPM form's main act, is a text button.**
    - Spec: "The text button style should be used for the lowest priority actions" (`buttons_guidelines.txt:323`). "Use visually-prominent filled buttons for the most important actions" (`:43`).
    - Ours: `presets_bpm_word.xml:16` for Save, Save As, Rename, Delete and Render alike.
12. **USE (inferred). The page scrub may draw a dot for every page.**
    - Spec: "Avoid having too many stop indicators on a slider" (`sliders_guidelines.txt:166`).
    - Library: the default `TICK_VISIBILITY_AUTO_LIMIT` (`BaseSlider.java:617-620, :1955-1956`) draws up to one tick per 8 dp of track (`:2688-2690`).
    - Ours: step 1 over the range's pages (`ScrubFoot.java:263`).
    - Glass: not captured.
13. **LIB≠SPEC. A disabled word key's container is 0.12, not 0.1.**
    - Spec: "Button text disabled container … opacity 0.1" (`buttons_specs_tokens.txt:523-525`).
    - Library: the theme's text button gives on-surface at 0.12.
    - Glass: 525255, which is 0.12.
    - Reachable: a `backgroundTint` list, or the toolbar's own text button (item 3).
14. **LIB≠SPEC. A lit row's icon under hover, focus or press.**
    - Spec: on-surface ("selected hover leading icon color #1D1B20", `lists_specs_tokens.txt:160`; also `:194`, `:222`).
    - Library: `m3_list_item_leading_icon_color_selector` gives `colorOnSecondaryContainer`, against its own macros (`values.xml:13767`, `:13774`).
    - Glass: not captured. On the tablet the two values are DCE2F9 and FCFCFF.
15. **LIB≠SPEC. The back arrow's tint.**
    - Spec: on-surface ("App bar leading icon #1D1B20", `app_bars_specs_tokens.txt:29`).
    - Library: no `navigationIconTint`; the drawable's `?attr/colorControlNormal` → `?android:textColorSecondary` (on-surface-variant).
    - Glass: FCFCFF, which hides the difference under `system`.
    - Reachable: `navigationIconTint`.
16. **LIB≠SPEC. A selected and disabled row's container.**
    - Spec: on-surface at 0.38 (`lists_specs_tokens.txt:105-108`).
    - Library: secondary container; the background list has no disabled item.
    - Whether any model lights a disabled row was not read.
17. **LIB≠SPEC. Reduced motion.**
    - Spec: "Use subtle fades instead of intense sliding or scaling animations" (`transitions_applying-transitions.txt:28-30`).
    - Platform: "Remove animations" zeroes the scales.
    - Ours: a cut both ways (`PageShell.java:372`).

## Sources and conventions of this leg

- Spec batch 1 is `S1 = tmp/previous/material_spec_pages/reply_specs/reply_to_mac_specs_2026-12-01/specs/`; batch 2 is `S2 = .../reply_specs2/reply_to_mac_specs2_2026-12-01/specs/`. A cite `spec: lists_specs.txt:1194` names a file in whichever batch holds it.
- Library: `lib values.xml:N` is `tmp/s218/aar/res/values/values.xml`; `AppCompat values.xml:N` is `tmp/s218/coder/appcompat/res/values/values.xml`. Library Java was fetched at tag 1.14.0 into `tmp/s226/spec_pass/scratch/src/` (`BaseSlider.java`, `AppBarLayout.java`, `MaterialToolbar.java`, `ListItemCardView.java`, `ListItemLayout.java`). `ListItemViewHolder.bind()` was read by `javap` from `classes.jar`.
- AOSP `android-15.0.0_r1` `core/res/res/anim/activity_{open,close}_{enter,exit}.xml` were fetched into `tmp/s226/spec_pass/scratch/aosp/`.
- Glass: `tmp/s226/cap/` (palette `system`, dark), converted with `road.py srgb` into `tmp/s226/spec_pass/scratch/srgb/`. Px are device px, and dp = px / 2. The tablet's roles are from `tablet_palette.md:44-90`:
  - surface 17171A
  - surface container 3A3A3D
  - on-surface and on-surface-variant both FCFCFF
  - primary 387AFF
  - secondary container 404659
  - on-secondary-container DCE2F9
- Under `system`, on-surface and on-surface-variant cannot be told apart on glass. Every row that turns on that pair says so.

## The page's top bar (the small app bar)

**Variant.** `AppBarLayout` holding a `MaterialToolbar` (`ours: layout/page_shell.xml:75-86`).
- The theme is `Base.Theme.Material3Expressive.Dark` (`lib values.xml:2130`).
- It gives `appBarLayoutStyle` = `Widget.Material3Expressive.AppBarLayout` (`:2136`), an empty child of `Widget.Material3.AppBarLayout` (`:10084`, `:8602`).
- It gives `toolbarStyle` = `Widget.Material3Expressive.Toolbar` (`:2174`, `:10425`) → `Widget.Material3.Toolbar` (`:10049`) → `Widget.AppCompat.Toolbar` → `Base.V7.Widget.AppCompat.Toolbar` (`AppCompat values.xml:980-991`).
- The navigation button is `Widget.Warptempo.PageBar.Navigation` (`ours: values/page_shell.xml:112-114`) → `Widget.Material3.Toolbar.Button.Navigation` (`lib :10061`) → AppCompat `Base.Widget.AppCompat.Toolbar.Button.Navigation`.

**Pages read.**
- Whole: `app_bars_specs.txt` (anatomy, color, measurements), `app_bars_specs_tokens.txt` (Common and Small sets), `app_bars_guidelines.txt`, `app_bars_accessibility.txt`.
- Grepped: `elevation_tokens.txt`.
- Figures opened: `app_bars_specs.pdf` p.17 (color roles), p.18 (search roles), p.19 (scroll states), p.20 (the small app bar's measurement figure: 4 | 48 (24 icon) | 4 | Title Large … 4 | 48 | 48 | 4).

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Variant names | Search app bar, Small, Medium flexible, Large flexible; "Center-aligned … Merged into small"; Medium and Large baseline "Not recommended" (`app_bars_specs.txt:12-17, :65-75`) | `MaterialToolbar` at 64 dp = the small bar | small bar | — | MATCH |
| Use | "Use an app bar to provide … page navigation actions, headlines … and 1–2 essential actions" (`app_bars_guidelines.txt`, Usage); leading button "A back arrow, which returns to the previous screen" (`:267`) | — | arrow and title, no trailing action | arrow and title | MATCH |
| Height | "App bar small container height 64dp" (`app_bars_specs_tokens.txt:66`); "Always use the default height" (`app_bars_guidelines.txt:238`) | `actionBarSize` = `m3_comp_app_bar_small_container_height` 64dp (`lib :2187, :924`) | inherited | `page_shell_bar` [0,60][2304,188] = 64 dp | MATCH |
| Container at rest | Surface (`app_bars_specs.txt:519`; tokens `:13` #FEF7FF; `app_bars_specs.pdf` p.17 item 1) | `android:background` `m3_comp_app_bar_container_color` → `colorSurface` (`lib :8604, :13517`) | inherited | 17171A | MATCH |
| Container on scroll | "On scroll, the container changes color to surface container" (`app_bars_specs.txt:519`; tokens `:19`) | `liftOnScrollColor` → `colorSurfaceContainer` (`lib :8605, :13525`) | inherited | not captured (Settings scrolls but stood at its top) | MATCH |
| Elevation | the tokens are swatches; "App bar (not scrolled)" level 0 and "App bar (scrolled)" level 2 (`elevation_tokens.txt:72-88`) | `m3_appbar_state_list_animator`: level 0 → level 2 (`lib :916, :921`), with transparent outline shadow colors (`:8609-8610`) | inherited | not captured | MATCH |
| Lift transition | silent (a video) | `motionDurationMedium2` on the standard easing (`AppBarLayout.java:279-286, :1141-1143`) | inherited | not captured | SILENT |
| Lift after a scroll the page makes | — | — | `PageBarLift` | — | RECORDED ("The top bar's lift after a scroll the page makes itself") |
| Bar's end padding | "App bar left padding 4dp", "right padding 4dp" (tokens `:36-38`); figure p.20 | AppCompat 8 dp at sw600dp (`values-sw600dp-v13.xml:6-7`, read) | 4 dp (`page_shell.xml:83-84`) | arrow from x 8 px = 4 dp | RECORDED ("The pages' top bar's geometry"; Stock's column verified) |
| Leading button width | 48 (figure p.20) | AppCompat `minWidth` 56dp (`AppCompat values.xml`, `Base.Widget.AppCompat.Toolbar.Button.Navigation`) | 48 dp (`values/page_shell.xml:113`) | ImageButton [8,60][104,188] = 48 × 64 dp | RECORDED (the same line) |
| Title start | 4 after the button (figure p.20) | `titleMargin` 4dp (`AppCompat values.xml:981`) | inherited | title from x 112 px = 56 dp | RECORDED (the same line) |
| Icon size | "App bar icon size 24dp" (tokens `:55`) | — | 24 dp vector (`ic_arrow_back_filled.xml`) | not measured | MATCH |
| Leading icon color | On surface ("App bar leading icon #1D1B20", tokens `:29`; p.17 item 2) | no `navigationIconTint` by style (`MaterialToolbar.java:106`). The drawable's own tint applies: `?attr/colorControlNormal` → AppCompat `?android:textColorSecondary` (`AppCompat values.xml:492`) → `m3_dark_default_color_secondary_text` (`lib :2557`), on-surface-variant by name (the list was not re-read) | the drawable's tint (`ic_arrow_back_filled.xml:15`) | FCFCFF (the two roles are equal under `system`) | LIB≠SPEC |
| Title type | "Small: Title large" (`app_bars_guidelines.txt:307`) | `titleTextAppearance` `m3_comp_app_bar_small_title_font` → `textAppearanceTitleLarge` (`lib :10426, :13531`), 22sp/28sp (`:5960-5967`) | inherited | 31 dp line box (font scale, see Not settled) | MATCH |
| Title color | On surface (tokens `:25`; p.17 item 4) | `TextAppearance.AppCompat.Title`'s color, parent of the Title Large style (`lib :5960`); `?android:textColorPrimary` RECALLED | inherited | FCFCFF | MATCH |
| Title alignment | "Leading edge (default)" (`app_bars_specs.txt:100`) | `titleCentered` false (`MaterialToolbar.java:110`) | inherited | start | MATCH |
| Title wrap | "Don't wrap text in a small app bar" (`app_bars_guidelines.txt:294`) | one line | inherited | one line | MATCH |
| Container shape and width | "Use straight corners"; full window width (`:229, :238`) | square, `match_parent` | inherited | 0..2304 px | MATCH |
| Arrow's accessibility label | "Label icon buttons according to their accessibility guidelines" (`app_bars_accessibility.txt:133`) | — | the leave word (`PageShell.nameArrowByOpener`; `PickerSettingsSurface.java:240, :353`; `PresetsBpmSurface.java:212`) | `content-desc` 'Close' (Settings, Presets, Renders, Score), 'Cancel' (Projects) | MATCH |
| Status bar beside the bar | — | — | surface | 17171A | RECORDED ("The ground") |
| No lift over the score's picture | silent | `findFirstScrollingChild` finds none (owner's comment, `page_shell.xml:56-63`; not re-read) | — | — | SILENT |

Note: the arrow's state layer is the AppCompat ground, a 20 dp-radius ripple (owner's comment `values/page_shell.xml`, the navigation style's head). It shows only under press or hover, and it was not captured.

## The list item (every form the pages show)

**Variant.** Material 3 Expressive list, the STANDARD style (transparent at rest).
- `ListItemLayout` + `ListItemCardView` under the theme's `listItemCardViewStyle` = `Widget.Warptempo.ListItemCardView` (`ours: hover.xml:23, :77-79`) → `Widget.Material3.ListItemCardView` (`lib :9348-9364`) → `Widget.Material3.CardView.Filled`.
- The style's `cardBackgroundColor` is `m3_list_item_background_color_selector`: checked = secondary container, else transparent (`res/color`, read).
- Its `shapeAppearance` is `@xml/m3_list_item_shape_state_list`.
- `ListItemViewHolder.bind()` hands the position and count to `updateAppearance` (javap).
- The four row layouts:
  - `picker_settings_row.xml`: Settings; two lines, or three for a launch-read key; not checkable.
  - `player_surface_row.xml`: Renders and Projects; one line with a leading icon; checkable.
  - `presets_bpm_row.xml`: Presets; one line with a leading icon; checkable.
  - `presets_bpm_form_row.xml`: the BPM form; two lines; checkable.

**Pages read.**
- Whole: `lists_specs.txt` (variants, configurations, anatomy, color, states, measurements, shape morphing), `lists_specs_tokens.txt` (List - Common), `lists_guidelines.txt`, `lists_accessibility.txt`.
- Grepped: `selection_page.txt`, `divider_specs.txt`, `shape_corner-radius-scale.txt`.
- Library doc: `tmp/s221/mdc/List.md` and `cat_list_item_viewholder.xml`.
- Figures opened in `lists_specs.pdf`:
  - p.2-5: the variants; the standard and segmented styles; a single-action list.
  - p.29-37: color roles; default and selected states; the measurement figure p.35, re-rendered at 300 dpi and measured on its 16 dp bands; the shape-morph figures p.36-37.

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Variant | Expressive recommended; Baseline "Not recommended" (`lists_specs.txt:54-62`) | `ListItemCardView` | Expressive | — | MATCH |
| Style | "The standard and segmented styles are a visual choice" (`:70`; p.4 figure) | standard = transparent (`List.md:348`) | standard | rows on 17171A, no container | MATCH |
| Gap between items | segmented "List segment gap 2dp" (tokens `:269-270`); standard rows touch (p.4 figure) | none | none | p1, p2: cards contiguous | MATCH |
| One-line height | no number. The p.35 figure, row 1, measures 107 px at 2.06 px/dp = 52 dp (10 + a 32 dp content box + 10) | content + 10 + 10 (`m3_comp_list_list_item_top_space` / `_bottom_space` 10dp, `lib :1075, :1098`), no minimum | inherited | 43 dp ([16,188][2288,274] p2) | CLOSED ("List rows at 56 dp (one line) and 72 dp (two)", The port to Material 3); see Stale lines |
| Two-line height | figure p.35 row 2: 133 px = 64.5 dp | content + 20 | inherited | 64 dp ([16,188][2288,316] p1) | MATCH |
| Three-line height | figure p.35 row 3: 175 px = 85 dp | content + 20 | Settings' launch-read rows (`PickerSettingsSurface.java:428-429`) | 85 dp ([16,572][2288,742] p1) | MATCH |
| Leading / trailing space | 16 / 16 (tokens `:251-254`; p.35) | `contentPaddingLeft/Right` 16dp (`lib :9361-9362, :1085, :1099`) | inherited | text from x 48 px = 8 + 16 dp | MATCH |
| Top / bottom space | 10 / 10 (tokens `:255-258`; p.35) | 10dp (`lib :9359-9360`) | inherited | 10 dp above the label in p1 and p2 | MATCH |
| Leading icon size | "List list item leading icon expressive size 20dp" (tokens `:312-313`; p.35) | the catalog's 20 dp (`cat_list_item_viewholder.xml:42-43`) | 20 dp (`player_surface_row.xml:48`, `presets_bpm_row.xml:59`) | [48,211][88,251] = 20 dp | MATCH |
| Icon to text | "between space 12dp" (tokens `:259-260`) | the catalog's 12 dp margin | 12 dp (`player_surface_row.xml:57`) | label from x 112 px = 56 dp | MATCH |
| List's side margin | none stated (p.35 gives the item's own paddings) | the catalog's 8 dp (`cat_list_item_viewholder.xml:23`) | 8 dp (`picker_settings_row.xml:24` and the other three rows) | cards x 8..1144 dp | RECORDED ("A list item's sides") |
| List width on an expanded window | no number; "avoid excessively long lines of text when expanding containers" (`lists_guidelines.txt:253`); "large-screen devices can accommodate up to 120 characters per line" (`:273`); `layout_spacing.txt` states no width | `match_parent` | 1136 dp cards | the longest line is the Title value, about 80 characters | SILENT |
| Shape at rest | "Unselected corner radius: 4dp inner, 16dp outer" (`lists_specs.txt:1194`; p.36 figure, segmented) | by position: First 16/16/4/4, Middle 4, Last 4/4/16/16, Single 16 (`lib :5325-5346`, `:2773-2776`, shape list read) | inherited (bind sets the position) | standard style: no container, so no shape shows at rest | MATCH |
| Shape selected | "Selected corner radius: 16dp" (`:1196`; p.37) | `listItemShapeAppearanceChecked` → `shapeAppearanceCornerLarge` (`lib :2777, :13761`) | inherited | p2 lit card: the edge at x 30 px enters at y 193/194 px, which fits r = 32 px = 16 dp | MATCH |
| Shape pressed / focused / hovered | token names only, as swatches (tokens `:276-287`) | pressed and focused Large 16 (`lib :2778-2779`). Hovered → `listItemShapeAppearanceHovered` = the PRESSED macro, Large 16 (`:2780`), although the library also ships `m3_comp_list_list_item_hovered_container_expressive_shape` = CornerMedium 12 (`:13746`), which no theme item names | inherited; the card sees hover (`HoverLayer.listItemCard`, `HoverLayer.java:409-441`) | not captured | not settled |
| Shape morph motion | — | `MaterialCardViewHelper.createSpringForce`, `motionSpringFastSpatial` (owner `hover.xml:41-46`) | Standard fast spatial | not captured | MATCH |
| Selected container | Secondary container ("selected container color #E8DEF8", tokens `:61-62`) | `m3_comp_list_list_item_selected_container_color` → `colorSecondaryContainer` (`lib :13760`) | checked from the model (`PlayerSurface.java:294`, `PresetsBpmRows.java:186-189`) | 404659 (p2, p5b) | MATCH |
| Selected label and icon | On secondary container (#4A4458, tokens `:63-74`) | `colorOnSecondaryContainer` (`lib :13770-13771`; the leading-icon list) | inherited, children `duplicateParentState` | DCE2F9 label and icon (p2) | MATCH |
| Selected and hovered, leading icon | "List list item selected hover leading icon color #1D1B20" = on surface (tokens `:160`); the same for selected focused and pressed (`:194, :222`) | `m3_list_item_leading_icon_color_selector` gives `?attr/colorOnSecondaryContainer` for hovered, focused and pressed + checked (color list read), though its own macros say `colorOnSurface` (`lib :13767`, `:13774`) | inherited | not captured (under `system` FCFCFF vs DCE2F9) | LIB≠SPEC |
| Selected and disabled container | "selected disabled container color #1D1B20 / opacity 0.38" (tokens `:105-108`) | the background list has no disabled item: secondary container | `card.setEnabled(...)` after `setChecked` (`PresetsBpmRows.java:186-189`; `PlayerSurface.java:294-296`) | not captured; whether a lit row can be disabled was not read | LIB≠SPEC |
| Label type and color | Body Large 16/24, On surface (tokens `:338-349, :21-22`) | `Widget.Material3.TextView.ListItem.LabelText`: `textAppearanceBodyLarge`, `colorOnSurface` (`lib :10033-10035, :13747-13748`) | inherited | FCFCFF, 23 dp box | MATCH |
| Supporting type and color | Body Medium 14/20, On surface variant (tokens `:362-373, :23-24`) | `…SupportingText`: Body Medium, `colorOnSurfaceVariant` (`lib :10041-10043, :13780-13781`) | inherited | FCFCFF (the same role value under `system`) | MATCH |
| Leading icon color | On surface variant (tokens `:45-46`) | `Widget.Material3.ImageView.ListItem.LeadingIcon` `tint` → `colorOnSurfaceVariant` (`lib :9319-9320, :13750`) | inherited | FCFCFF (p2 row 2) | MATCH |
| Disabled label, supporting, icon | On surface at 0.38 (tokens `:82-101`) | 0.38 (`lib :1077-1082`; the lists) | `setEnabled(false)` on card and texts (`PickerSettingsSurface.java:431-434`) | Scale and BPM rows 6E6E71 = FCFCFF at 0.38 over 17171A | MATCH |
| Elevation | "List list item container elevation" level 0 (`lib :1076`); "List" level 0 (`elevation_tokens.txt:100`) | the card's hover lift (`m3_card_state_list_anim`) | lift off (`hover.xml:77-79`) | none | RECORDED ("A list row's lift") |
| Pressed state layer | On surface at 0.1 (tokens `:201-204`); selected pressed the same (`:214-217`) | `m3_list_item_ripple_color_selector` (read) | stock ripple | not captured | MATCH |
| Hovered state layer | On surface at 0.08 (`:140-143`) | ripple hover (24 % on this tablet, per the line) | `HoverLayer` | not captured | RECORDED ("Hover"; "A list row's stock ripple") |
| Dividers | "Limit dividers to uncontained or complex lists, only when a stronger visual separation is necessary" (`lists_guidelines.txt:237`) | none | none | none | MATCH |
| Supporting text lines | "Limit supporting text to one to three lines" (`:136`); "can wrap or be truncated" | — | one line, ellipsized; two for the note (`picker_settings_row.xml:45, :53`; `PickerSettingsSurface.java:425-429`) | as described | MATCH |
| The note under Palette and Frame Rate | trailing text is "a price, count, or date" (`:208`) | — | a second supporting line | p1 | RECORDED ("The next-start note on two Settings rows") |
| Trailing text, trailing icon | optional (anatomy `lists_specs.txt:996-1017`) | — | none on any row | none | MATCH |
| Leading icon meaning | "A leading icon should provide a quick visual cue that relates to the item's label text" (`lists_guidelines.txt`, Icons) | — | folder, audio file, ruler (`straighten`) | p2, p3, p5 | MATCH |
| Selection beyond color | "don't rely on color as the only visual cue"; "Use two visual cues … like a leading checkmark and filled color" (`lists_accessibility.txt:36, :45`) | — | the lit row changes its container color and nothing else: same drawing, same text (`player_surface_row.xml`) | p2, p5b: the outlined folder and audio-file drawings unchanged on the lit row | USE |
| A persistent lit row in an acting list | "Single-action list items: … Can't be toggled into a persistent selected state" (`lists_guidelines.txt:401-407`); single-select "Lists can feature a single-selection component such as a radio button" (`:366`) | — | a row's tap opens, plays or applies, and the model lights the open project, the playing render or the matching preset (`design_as_it_stands.md`, A ROW IS LIT ONLY WHERE IT REFLECTS SOMETHING) | p2, p5b | USE |
| Accessibility label | "typically the same as the label text and supporting text" (`lists_accessibility.txt:167`) | the card's text children | inherited | text present on the children | MATCH |
| Leading icon's label | List.md: decorative elements "should not receive separate focus" (`List.md:362-372`) | — | no `contentDescription`, not focusable | `content-desc=''` | MATCH |
| Swipe | Android Views only, optional | `swipeEnabled` true (`lib :9363`) | off on Settings and BPM rows (`picker_settings_row.xml:32`, `presets_bpm_form_row.xml:30`); on the other two layouts nothing to reveal | — | MATCH |
| A list's surface (page or dialog) | — | — | — | — | RECORDED ("A list's surface") |

## The foot row (the band at a page's foot)

**Variant.** A plain `LinearLayout` 64 dp tall on `?attr/bandColor` with 4 dp ends (`ours: layout/page_shell.xml:102-111`). `bandColor` = `?attr/colorSurfaceContainer` (`values/themes.xml:266`, `values-night/themes.xml:27`).
- Contents: the scrub row (`scrub_foot.xml`) or the presets / BPM run (`presets_bpm_foot.xml`, `gravity end|center_vertical`, `:12`).
- Its glyph keys are `Widget.Warptempo.FootKey` (`styles.xml:168-179`) → `Widget.Material3.DockedToolbar.IconButton` (`lib :9168`).
- The library's own component, `DockedToolbarLayout` (in `classes.jar`) with `Widget.Material3.DockedToolbar` (`lib :4707-4715, :9153-9155`), IS NOT USED. Its theme overlay is what would make a borderless button the toolbar's text button (`ThemeOverlay.Material3.DockedToolbar`, `lib :7793-7796`).

**Pages read.**
- Whole: `toolbars_specs.txt`, `toolbars_specs_tokens.txt` (Standard and Docked sets), `toolbars_guidelines.txt`, `toolbars_accessibility.txt`.
- Grepped: `app_bars_*` on the bottom app bar, `elevation_tokens.txt`.
- Figures opened: `toolbars_specs.pdf` p.9-12 (slots, standard and vibrant color figures, the docked toolbar's measurement figure: 16 | items 32 apart | 16, 64 high; "Center-aligned, 8dp padding between items").

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Height | "By default all toolbars are 64dp high" (`toolbars_specs.txt:355`); "Docked toolbar container height 64dp" (tokens `:202`) | `minHeight` `m3_comp_toolbar_docked_container_height` 64dp (`lib :4709, :1307`) | the same dimen by reference (`page_shell.xml:105`) | p3 `page_shell_foot` [0,1216][2304,1344] = 64 dp | MATCH |
| Container color | Surface container ("Toolbar standard container color #F3EDF7", tokens `:14`; p.10 item 1) | `backgroundTint` `colorSurfaceContainer` (`lib :4710`) | `bandColor` | 3A3A3D | MATCH |
| Standard scheme | "Standard: A low-emphasis color scheme best used for focusing attention on the body content" (`toolbars_guidelines.txt:62`) | `Widget.Material3.DockedToolbar` | standard roles | — | MATCH |
| Shape, width, place | "Use straight corners for docked toolbars" (`:140`); spans the window; "Only place docked toolbars at the bottom of the window" (`:256`) | square; `fitsSystemWindows` | square, full width, bottom | 0..2304 px | MATCH |
| Navigation bar beside the band | — | the style runs under the nav bar (`fitsSystemWindows`, `lib :4714`) | the page's nav bar wears `bandColor` (`values/page_shell.xml:89-91`) | 3A3A3D continuous to 1440 px | RECORDED ("The bars' grounds under a page's motion"; "The ground") |
| Elevation | the elevation table lists "Toolbar" at level 2, 3dp (`elevation_tokens.txt:72-76`); the toolbar tokens name none | docked: no elevation item (`lib :4707-4715`); floating: level 3 (`:1310`) | none | p3: 17171A meets 3A3A3D at 1216 px, no shadow | not settled (the table names no variant) |
| End padding: scrub rows (player, score) | "a minimum outside padding of 16dp" (`toolbars_specs.txt:355-356`); "As long as there's a minimum of 16dp padding on the leading and trailing edge, arrange controls inside however you see fit" (`toolbars_guidelines.txt:149-150`); "Docked toolbar leading padding 16dp / trailing padding 16dp" (tokens `:204-206`) | `paddingStart/End` `m3_comp_toolbar_docked_container_leading_space` / `_trailing_space` 16dp (`lib :4712-4713, :1308-1309`) | 4 dp (`page_shell.xml:109-110`) | p5, p6: keys from x 8 px, trailing keys end at 2296 px = 4 dp | RECORDED ("The scrubs' rows": "inside the rows' 4 dp ends"; its Stock's column omits the 16 dp, see Stale lines) |
| End padding: presets and BPM rows | the same 16 dp | 16dp | 4 dp (`page_shell.xml:109-110`) | p3: `presets_bpm_foot_buttons` [8,1240][2296,1320] = 4 dp ends | MISS |
| Space between items | "The 32dp padding between items is just the default" (`toolbars_guidelines.txt:150`); "Docked toolbar max space between actions 32dp", "min space between actions 4dp" (tokens `:208-210`); "Center-aligned, 8dp padding between items" (p.12) | no attribute found in the docked toolbar's style | 0 dp: cells abut (`presets_bpm_foot.xml`, `scrub_foot.xml`) | p3: 1254-1334-1414 and the word keys 1414..2296 abut; p5 lead keys 8..488 abut | LOOK |
| Arrangement on a wide window | "In medium breakpoints and larger … Centering all elements" or "Align controls to the edge of the screen to make them easier to reach on tablets" (`:333-338`) | — | presets flush right; scrub rows lead left, transport right | p3, p5 | MATCH |
| Docked vs floating for page-specific actions | docked "best used for global actions that remain the same across multiple pages"; floating "best used for contextual actions relevant to the body content or the specific page" (`:39, :43`) | both components ship | docked-style bands holding each page's own actions | — | USE |
| Target size | "All elements need a minimum 48x48dp target area to be accessible" (`:152`) | 48 dp | 40 dp cells | 40 dp | RECORDED ("A key's touch target") |
| Glyph key cell and icon | — | `SizeOverlay…IconButton.Small`: 8 + 24 + 8 | 40 dp cell | 80 px cells | RECORDED ("A key's touch target") |
| Glyph key colors and state lists | icon on-surface-variant, selected on-secondary-container, hovered 0.08, pressed 0.1, disabled on-surface 0.38 (tokens `:20-81`) | the toolbar's lists, items out of order (owner) | general lists through `ThemeOverlay.Warptempo.FootKey` (`styles.xml:176-178, :198-202`) | glyph FCFCFF; greyed 848487 = FCFCFF at 0.38 over 3A3A3D | RECORDED ("A foot key's color lists") |
| Lit glyph key | "Toggle tonal button (Secondary container, On secondary container)" (`toolbars_specs.txt` Color, p.10 item 3; tokens `:18, :22`) | `m3_standard_toolbar_icon_button_container_color_selector` checked → `colorSecondaryContainer` (`lib :14057`) | Repeat One checkable (`ScrubFoot.java:221`) | p5: 404659 under DCE2F9, corners fit 12 dp (`containerShapeChecked` Medium) | MATCH |
| Glyph keys' accessibility label | "All actions inside the toolbar should follow their respective accessibility guidelines" (`toolbars_accessibility.txt`, Labeling) | none by style | tooltip only (`ScrubFoot.java:185`; `PresetsBpmSurface.java:249`) | `content-desc=''` on every foot Button (p3, p5, p6) | USE |

## The foot's word keys (text buttons) and the form rows

**Variant.** `style="?attr/borderlessButtonStyle"` (`ours: presets_bpm_word.xml:16`).
- Under the page's theme (not a toolbar overlay) this is `Widget.Material3Expressive.Button.TextButton` (`lib :2160, :10194`) → `Widget.Material3Expressive.Button` (`:10121`) → `Widget.Material3.Button` → `Widget.MaterialComponents.Button` → AppCompat `Base.Widget.AppCompat.Button` (`minWidth` 88dip, `AppCompat values.xml:1095`).
- Its color overlay is `ThemeOverlay.Material3Expressive.Button.TextButton` → `ThemeOverlay.Material3.Button.TextButton` (label `m3_comp_button_text_icon_color`, primary).
- Its size overlay is `SizeOverlay.Material3Expressive.Button.Small` (`lib :5655-5668`).
- Ours sets the insets and `minHeight` to 0 and the height to 40 dp (`:18-21`).
- The form rows are the list items above (`presets_bpm_form_row.xml`).

**Pages read.**
- Grepped: `buttons_guidelines.txt` (text style, placement), `buttons_specs.txt` (text button states).
- Read: `buttons_specs_tokens.txt` (Button - Color - Text, Button - Size - Small); `text_fields_guidelines.txt` (Usage, forms).
- No figure opened.

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Height, side padding | "Button small container height 40dp", leading/trailing 16dp (`buttons_specs_tokens.txt`, Size - Small) | 40 dp in 48 with 4 dp insets; 16dp (`lib :5656-5661`) | insets 0, 40 dp box | 40 dp pills ([1414,1240][1590,1320]) | RECORDED (touch target: "A key's touch target") |
| Minimum width | silent | AppCompat `minWidth` 88dip | inherited | every word key 176 px = 88 dp | SILENT |
| Label type | Label Large (Size - Small, `m3_comp_button_small_label_text`) | `labelTextAppearance` (`lib :5665`) | inherited | — | MATCH |
| Label color (enabled) | in a toolbar: "Toolbar standard label color #49454F" = on-surface-variant (`toolbars_specs_tokens.txt:24-25`). The same page's color legend reads "Standard button (Primary)" (`toolbars_specs.txt:331`); its measurement figure shows the text button "Back" in primary in a docked toolbar (`toolbars_specs.pdf` p.12). Button - Color - Text: label primary; "the label text color must always be recognizable from non-button text" (`buttons_guidelines.txt:338`) | toolbar's text button: `m3_standard_toolbar_button_text_color_selector` → on-surface-variant (`lib :9180-9184, :14053`); the theme's text button: primary | the theme's text button | "Save As", "Render" 387AFF | not settled (the spec's token against its own figure and legend) |
| Disabled label | on-surface 0.38 (Button - Color - Text; toolbar tokens `:36-38`) | 0.38 | inherited | Save, Rename, Delete 939396 = FCFCFF at 0.38 over the pill | MATCH |
| Disabled container | "Button text disabled container color #1D1B20, opacity 0.1" (`buttons_specs_tokens.txt:523-525`); the toolbar set names no container | the theme's text button: on-surface at 0.12 (`m3_button_background_color_selector`, as leg B read); the toolbar's text button: surface container, invisible on the band (`m3_standard_toolbar_icon_button_container_color_selector`, read) | the theme's text button | pills 525255 = FCFCFF at 0.12 over 3A3A3D | LIB≠SPEC |
| Disabled pills side by side | — | — | 0 dp between word keys | Rename [1766..1944] and Delete [1944..2120]: the two grey pills touch at mid-height (column 1944 px, y 1271-1289) | LOOK |
| Pressed state, shape | primary at 0.1; Small pressed corner 8 dp, spring 0.9 / 1400 (Size - Small) | `m3_button_ripple_color_selector`; `containerShapePressed` (`lib :5666`) | inherited | not captured | MATCH |
| Hovered | primary at 0.08 | ripple hover, not drawn on this tablet | `HoverLayer` | not captured | RECORDED ("Hover") |
| Kind for a page's main act | "The text button style should be used for the lowest priority actions" (`buttons_guidelines.txt:323`); "Use visually-prominent filled buttons for the most important actions" (`:43`) | — | Render, the presets' and the BPM form's main act, and Save are text buttons | p3 | USE |
| A form built of list rows, each edited in a one-field dialog | "Use a text field when someone needs to enter text into a UI"; forms are "where many text fields are placed together" (`text_fields_guidelines.txt`, Usage) | — | the BPM form: three name-over-value rows, each opening the editor | not captured | CLOSED ("The BPM form as a dialog with a leading icon on its rows", The port to Material 3: "a full-screen page as Settings is … the rows a name over a value with no icon") |
| An empty value's words | silent | — | "Not set" | — | SILENT (androidx preference's word, owner `PickerSettingsSurface.java:88-92`) |

## The scrub (Material's slider) and its time label

**Variant.** `com.google.android.material.slider.Slider` under the theme's `sliderStyle` = `Widget.Material3Expressive.Slider.Xsmall` (`lib :2180`, style at `:10420-10423`) → `Widget.Material3.Slider` (`:9798-9814`). It stands in `scrub_foot.xml:22-29`, 8 dp after the lead keys, and is filled by `ScrubFoot.showScrub` (`ScrubFoot.java:251-268`).
- A time scrub is continuous (step 0).
- A page scrub is stepped by 1 (`:263`).
- The label is a TextView in Body Large (`scrub_foot.xml:31-37`).

**Pages read.**
- Whole: `sliders_specs.txt`, `sliders_specs_tokens.txt` (Slider, Size - Xsmall), `sliders_guidelines.txt`, `sliders_accessibility.txt`.
- Figures opened in `sliders_specs.pdf`: p.13-18 (anatomy, color roles, states, the measurement figure p.17 re-rendered at 250 dpi, the size table p.17-18).
- Library: `BaseSlider.java` 1.14.0.

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Size | "XS (default)" (`sliders_specs.txt`, Configurations); XS track 16, handle 44 × 4, track shape 8 (p.17-18 table) | Xsmall: `trackHeight` 16dp, `thumbHeight` 44dp, `trackCornerSize` 8dp (`lib :10421-10423, :1251-1253`), `thumbWidth` 4dp (`:9811`, `:1227`) | inherited | track y 1264..1296 = 16 dp; handle 8 × 88 px = 4 × 44 dp; round ends | MATCH |
| Room | — | `mtrl_slider_widget_height` 48dp (`lib :1732`) | stands in the 64 dp foot | — | RECORDED ("The scrubs' rows") |
| Active and inactive track | Primary; Secondary container (tokens `:105-107`; p.15 items 3, 6) | `colorPrimary`, `colorSecondaryContainer` (`lib :13948, :13956`) | inherited | p6: 387AFF, 404659 | MATCH |
| Handle | Primary 44 × 4 (tokens `:112-122`) | `m3_slider_thumb_color` → primary (color list read) | inherited | p6: 387AFF, 44 dp | MATCH |
| Gap handle to track | "Slider active handle leading space 6dp" (tokens `:137`); the p.17 figure's 6 dp bracket spans from the HANDLE'S EDGE to the inactive track | `thumbTrackGapSize` 6dp (`lib :9813, :1226`), measured from the thumb's CENTER (`BaseSlider.java:2829-2847`: the track starts at the value's x ± the gap), so the edge-to-track gap is 6 − 2 = 4 dp | inherited | p6: 1606→1613 and 1621→1629 px ≈ 4 dp; p5: 552→560 px = 4 dp | LIB≠SPEC |
| Inside corner | swatch only ("Slider active track inner corner size", tokens) | `trackInsideCornerSize` 2dp (`lib :9810`) | inherited | not measured | not settled |
| Stop indicator | 4 dp (tokens `:18-20`); on the inactive track On secondary container (p.15 item 7; "Slider inactive stop indicator container color #4A4458"); the p.17 figure puts its edge 6 dp from the track's end, while the token "stop indicator trailing space" says 4dp (`:20`) | 4dp (`lib :1245`), drawn at `valueTo`'s x, the track running a corner size (8 dp) beyond (`BaseSlider.java:2850-2851, :3218-3245`) | inherited | p6: dot 1764..1772 DCE2F9, track end 1784 = 6 dp from its edge | MATCH (the figure's 6) |
| Disabled colors | inactive track on-surface 0.12, handle on-surface 0.38, inactive stop on-surface (tokens `:186-205`) | the lists (`lib :1229-1231, :13950-13953`) | live only with a length (`ScrubFoot.java:254-255`) | p5: track 525255 (0.12), handle 848487 (0.38), stop FCFCFF | MATCH |
| Pressed handle width | "Slider pressed handle width 2dp" (tokens `:284`); "the handle width shrinks" (`sliders_accessibility.txt:41`) | `THUMB_WIDTH_PRESSED_RATIO` .5 (`BaseSlider.java:277, :3466`) | inherited | not captured | MATCH |
| Value indicator | shown while pressed: inverse surface, 44 × 48, 12 dp above (tokens; p.17 figure) | the library's label drawable | `LABEL_FLOATING` (`BaseSlider.java:678`) | not captured | RECORDED ("A slider's value label") |
| Value indicator beside a label | "If the value is shown elsewhere, the indicator is not required" (`sliders_guidelines.txt:140`) | — | both the stock label and the time label follow the knob | not captured | MATCH |
| Seek while dragging | "Changes made with sliders must take effect immediately, so people can understand the effects of their selection as they're moving the slider" (`sliders_guidelines.txt:37`) | the slider reports every change | carrying the knob seeks nothing; THE SEEK IS MADE AT THE DROP (`ScrubFoot.java:116-160`; `design_as_it_stands.md`, THE SCRUB IS MATERIAL'S SLIDER) | — | USE |
| Stops on the page scrub | "Avoid having too many stop indicators on a slider, because it can become visually crowded" (`:166`) | `tickVisible` defaults to `TICK_VISIBILITY_AUTO_LIMIT` (`BaseSlider.java:617-620, :1954-1956`), drawing up to `trackWidth / minTickSpacing + 1` ticks, 8 dp apart (`:2688-2690`, `lib :1728`) | step 1 over the range's pages (`ScrubFoot.java:263`) | not captured (p6 is the time scrub) | USE (inferred) |
| Accessibility label | "The accessibility label for a slider is typically the same as the slider's adjacent text label" (`sliders_accessibility.txt:102`) | none | no `contentDescription` or `labelFor` (`scrub_foot.xml:22-37`) | the Slider is absent from the uiautomator dumps | USE |
| Label beside the slider | "Icons or text can be added outside the slider to indicate the range of values" (`sliders_guidelines.txt`, Stop indicators) | — | `mm:ss / mm:ss` in Body Large, 8 dp gaps | label [1828,1257][2040,1303], FCFCFF; the track ends 14 dp inside the slider's view, so the track stands 22 dp from the label and from the lead keys | RECORDED ("The scrubs' rows") |

## The score viewer's page

**Variant.** The page shell with content PICTURE: a stock `ImageView`, `scaleType center` (`layout/page_shell.xml:94-99`), fed by `ScoreSurface`. Its foot is the scrub row above.

**Pages read.** `app_bars_guidelines.txt` (Scrolling), `toolbars_guidelines.txt` (Scrolling). No page of the spec is an image or media viewer.

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| The page's content as one picture | silent (no image-viewer component) | `ImageView` | decoded at the fit size, drawn one to one | p6: picture [0,188][2304,1216]; page 238..2066 px on 17171A | RECORDED ("The score's picture's size") |
| The bar over a picture | "App bars should initially be the same color as the background, then fill with a contrasting color on scroll" (`app_bars_guidelines.txt:425`) | no scrolling child, no lift | never lifts | 17171A | MATCH |
| The foot during the page | "Docked toolbars can either remain on the screen during scroll, or animate offscreen" (`toolbars_guidelines.txt`, Scrolling) | — | stands | stands | MATCH |
| Header height for the picture | "Always use the default height" (`app_bars_guidelines.txt:238`) | 64 | 64 | 64 | CLOSED ("A smaller header or title for the pages", The subpages under one rule) |
| The picture's accessibility label | silent in the pages in hand | — | none | `content-desc=''` on `page_shell_picture` | SILENT |
| Page-turn motion | — | — | at once | — | CLOSED ("An animation for the score's page turn", The pages' motion) |

## The pages' motion (forward and backward)

**Variant.**
- The page's window: `ThemeOverlay.Warptempo.Page`'s `windowAnimationStyle` `Animation.Warptempo.Page` (`values/page_shell.xml:72, :79-82`).
  - Enter: `anim/page_forward_enter.xml:15-24`, a translate from `mtrl_transition_shared_axis_slide_distance` (30dp, `lib :1760`) over `m3_sys_motion_duration_long1` (450, `:1806`) on `m3_sys_motion_easing_emphasized`, with an alpha on `page_fade_through_appear` (`interpolator/page_fade_through_appear.xml:19`).
  - Exit: `anim/page_backward_exit.xml:11-20`, the mirror, with alpha on `page_fade_through_disappear` (`:13`).
- The main page: the library's `SlideDistanceProvider` and `FadeThroughProvider` driven by hand (`PageShell.mainPageHalf`, `PageShell.java:369-409`).
- The two path interpolators were checked numerically against `max(0, (E − 0.35) / 0.65)` and `min(1, E / 0.35)`, with E the library's emphasized path (`lib :1906`): the maximum error is 0.0000 over 999 samples (`scratch/tools/path.py`).

**Pages read.**
- Whole: `transitions_transition-patterns.txt:1-130`, `transitions_applying-transitions.txt`, `easing_applying-easing-and-duration.txt`.
- Grepped: `easing_tokens-specs.txt` (emphasized, long durations).
- No PDF figure: the pattern's figures are videos printed as frames.
- Read: AOSP's default activity transitions.

| property | spec | library / platform | ours | glass | class |
|---|---|---|---|---|---|
| Pattern | Forward and backward "for navigating between screens at consecutive levels of hierarchy"; "A horizontal sliding motion indicates moving forward or backward between screens"; "Android uses a fade as screens slide" (`transitions_transition-patterns.txt:93-108`) | library: `MaterialSharedAxis` X (a View transition); platform: the activity transitions | a window animation of ours written to the library's numbers | not captured | RECORDED ("The pages' motion, and no dim"; his word "re: transition, good, keep.", `ruled_not_built.md:104`) |
| Whose default | "Both Android and iOS should use platform defaults for forward and backward navigation. It's easy to implement and stays current as platforms update" (`transitions_applying-transitions.txt:221-222`) | platform: AOSP `activity_open_enter.xml` / `_exit` / `activity_close_enter` / `_exit` (fetched) | the library's numbers | — | RECORDED (the same line; its Stock's column names the library, not the platform default, see Stale lines) |
| Slide distance | no number in the text | library 30dp; platform 96dp (`activity_open_enter.xml`: `fromXDelta="96dp"`; `activity_open_exit.xml`: `toXDelta="-96dp"`) | 30 dp both screens | not captured | RECORDED (the same line) |
| Fade | "Android uses a fade as screens slide" | library: fade through, outgoing out over eased progress 0..0.35, incoming in after it. Platform open: incoming alpha 0→1 linear over 83 ms from 50 ms; outgoing keeps alpha 1. Platform close: the leaving screen alpha 1→0 over 83 ms from 35 ms; the returning screen keeps alpha 1 | fade through on both screens, both ways | not captured | RECORDED (the same line) |
| Easing | Emphasized for "Begin and end on screen" (`easing_applying-easing-and-duration.txt:34, :103`); `pathInterpolator(M 0,0 C 0.05, 0, 0.133333, 0.06, 0.166666, 0.4 C 0.208333, 0.82, 0.25, 1, 1, 1)` (`easing_tokens-specs.txt:158-163`) | library `m3_sys_motion_easing_emphasized` (`lib :1906`); platform `fast_out_extra_slow_in` (the same path, RECALLED) | the library's | — | MATCH |
| Duration | "Emphasized 500ms Begin and end on screen" (`easing_applying-easing-and-duration.txt:34`); "Transitions that exit, dismiss, or collapse an element use shorter durations" (`:179`) | library `motionDurationLong1` 450 (`lib :1806`; `easing_tokens-specs.txt:277`); platform 450 | 450 ms both ways | not captured | LIB≠SPEC |
| Scrim | the pattern carries none | dialog dim 0.32 | none (`values/page_shell.xml:71`) | none | RECORDED (the same line) |
| The two halves' start | — | — | at the page's first committed frame | — | RECORDED ("The main page's forward half's start") |
| The bars' grounds | — | — | each screen carries its own | — | RECORDED ("The bars' grounds under a page's motion") |
| Reduced motion | "If that setting is on, transitions should: Use subtle fades instead of intense sliding or scaling animations" (`transitions_applying-transitions.txt:28-30`) | platform: "Remove animations" sets the scales to 0; no fade | a cut both ways (`PageShell.java:372`; the window animation is not run) | — | LIB≠SPEC (the platform's setting) |
| Style | "Common transitions should not use overt style effects like bouncy springs" (`transitions_applying-transitions.txt`, Simple style) | — | an easing curve, no spring | — | MATCH |
| Dialog motion over a page | — | — | — | — | CLOSED (The pages' motion: "the dialogs … keep the dialog's own motion") |

## The states on the pages

Pages read: `states_state-layers.txt:67-80` ("Hover +8%", "Focus +10%", "Press +10%", "Drag +16%"), `states_applying-states.txt:40-130` (disabled).

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Hovered, every control on a page | 8 % | ripple hover | `HoverLayer.seat(dialog)` (`PageShell.java:326`) | not captured | RECORDED ("Hover") |
| Pressed: list row, word key, arrow | 10 % of the content color | stock ripples | stock | not captured | MATCH |
| Pressed: foot glyph key | 10 % | the toolbar list's raw alphas (owner) | the general list | not captured | RECORDED ("A foot key's color lists") |
| Selected list row | "Selections are displayed using a check mark icon, a checkbox component, a change in surface color, or a combination" (`selection_page.txt:40-41`) | checked container | color alone | p2 | USE (the list table's row "Selection beyond color") |
| Disabled | "Disabled components can't be focused, dragged, or pressed" (`states_applying-states.txt:120`); "Disabled states are inherited by … List items" (`:58-66`); not by app bars (`:91-100`) | 0.38 content | rows, keys, word keys greyed; the arrow never | p1, p3, p5 | MATCH |
| Focus | — | — | — | — | out of scope (a hardware keyboard is closed) |

## Not read / not settled

- **Not read whole.** `lists_overview`, `app_bars_overview`, `toolbars_overview`, `sliders_overview` (grepped only), `motion_how-it-works`, `motion_specs`, `motion_specs_tokens`, `shape_overview-principles`, `shape_shape-morph`, `divider_specs` (grepped), `selection_page` past its list part, `buttons_specs.pdf`, the Grids / breakpoint pages (not in hand). Leg B's reading was taken for `m3_button_background_color_selector`'s 0.12 (not re-read here). The toolbar `DockedToolbarLayout` class was confirmed in `classes.jar` but its source was not read, so whether it spaces its children is not settled.
- **Figures not read as numbers.** The forward-and-backward pattern's videos (no slide distance or timing in any page text). `lists_specs.pdf` p.19-20 pictograms for the hovered, pressed and focused shapes. The standard style's selected-row corner in p.4.
- **Values not found.**
  - The spec's hovered, pressed and focused list-item shapes and the slider's inside corner: swatches only.
  - The elevation table's "Toolbar" level 2 names no variant.
  - Whether a lit row can also be disabled in any model (`UiModels.Row.KIND_DISABLED` producers not read).
  - Whether AOSP's `activity_open_enter` and its siblings are public resources a dialog window could name (`public-final.xml` not read).
  - The navigation icon tint's last link (`m3_dark_default_color_secondary_text`'s items not re-read).
  - The toolbar title's color chain: `TextAppearance.AppCompat.Title` → `textColorPrimary` is RECALLED.
- **Font scale.** Title Large's line box measures 31 dp and Body Large's 23 dp. The earlier ledger names a system font scale of 1.08 (`spec_as_read/ledger/03_pages_lists_scrubs.md:199`). Not re-read on the tablet.
- **The word keys' label color** (the toolbar token's on-surface-variant against the same page's figure and legend showing primary): not settled.
- **Captures that would settle rows:**
  1. Settings scrolled down: the lifted bar's surface container and any shadow; the color animation.
  2. A stylus hovering a lit row on Projects or Renders, and a press held on a lit and on an unlit row: the selected-hover icon color (DCE2F9 vs FCFCFF), the hovered and pressed corners (16 vs 12 dp), the ripple.
  3. The BPM form page: its two-line rows, a lit field row, Render enabled and greyed.
  4. The score's page scrub on the page road (Previous / Next Page): how many stop dots the stepped slider draws.
  5. The scrub's knob held on Renders while a render plays: the pressed 2 dp handle, the value label, the gap.
  6. A page opened and left under `system`, recorded with `screenrecord`: the slide, the fades, the foot's band.
  7. The Presets page with a preset lit: Save, Rename and Delete enabled; a pressed word key's 8 dp morph.
  8. The same pages under `material`: the arrow's tint and the supporting text (on-surface vs on-surface-variant), which `system` makes equal.
  9. A disabled lit row, if any model can produce one.

## Stale lines seen

- **`stock_deviations.md:40`** ("The scrubs' rows", Stock's column: "The docked toolbar is a component of its own (its container, its tone); the slider wants 48 dp of room"). The Stock's column omits the spec's and the library's 16 dp ends. Spec: "a minimum outside padding of 16dp" (`toolbars_specs.txt:355-356`); "As long as there's a minimum of 16dp padding on the leading and trailing edge" (`toolbars_guidelines.txt:149`). Library: `Base.Widget.Material3.DockedToolbar` `paddingStart/End` 16dp (`lib :4712-4713`). The "Ours" column's 4 dp ends are therefore a departure the line does not name. The presets / BPM foot, which has the same 4 dp ends (`design_as_it_stands.md`, THE PAGES' TOP BARS AND ROWS ARE THE SPEC'S: "EVERY FOOT ROW … TAKES THE ROWS' OWN 4 dp ENDS"), has no line at all.
- **`stock_deviations.md:44`** ("The pages' motion, and no dim", Stock's column: "The library's own class, MaterialSharedAxis on X … the library ships no window animation for the pattern"). The spec page itself sends forward and backward to the PLATFORM's default: "Both Android and iOS should use platform defaults for forward and backward navigation" (`transitions_applying-transitions.txt:221`). The platform ships one: AOSP android-15.0.0_r1 `core/res/res/anim/activity_open_enter.xml` etc., a 96 dp slide over 450 ms on `fast_out_extra_slow_in`, the incoming screen fading in over 83 ms after 50 ms, the outgoing screen not fading on open. The Stock's column (level 2) does not weigh that sentence or level 3. The same applies to `ruled_not_built.md:9` ("the library ships none") and `design_as_it_stands.md`, ONE PAGE SHELL, THE MOTION.
- **`design_as_it_stands.md`, THE PAGES' TOP BARS AND ROWS ARE THE SPEC'S** ("A LIST ROW IS THE EXPRESSIVE LIST ITEM AS THE LIBRARY MEASURES IT, its content and 10 dp above and below (44 dp with one line, 64 dp with two …), WHICH IS THE SPEC'S"). This holds for two lines (figure 64.5 dp) and three (85 dp). The spec's one-line row in `lists_specs.pdf` p.35 measures 52 dp (107 px against the 16 dp bands at 2.06 px/dp: 10 + a 32 dp content box + 10), not 44. The earlier ledger measured the same 52 dp twice (`spec_as_read/ledger/03_pages_lists_scrubs.md:159`). The question itself is closed (`closed_questions.md:1151`); only the line's "which is the spec's" for one line is wrong against the figure.
- **`layout/page_shell.xml:37-38`** ("The AppBarLayout's style (Widget.Material3.AppBarLayout, under the theme's appBarLayoutStyle)"). Under the Expressive theme the item is `Widget.Material3Expressive.AppBarLayout` (`lib :2136`), an empty child of `Widget.Material3.AppBarLayout` (`:10084`). The values are unchanged.
- **`spec_as_read/ledger/03_pages_lists_scrubs.md:88, :98-99, :199-201`**: the back arrow at 56 dp from x 8 dp, the title from 68 dp, the Settings and Renders cards flush to the screen at x 16..1136. These are stale "As built" rows. Glass today: the arrow at x 4..52 dp, the title from 56 dp, every card x 8..1144 dp with content from 24 dp.
- **`hover.xml:59-63` / `stock_deviations.md:42`** ("Material's list item stands at elevation 0 and has no hovered elevation (… m3_comp_list_list_item_container_elevation, level 0)"). This verifies against `lib :1076`. Not stale; noted only because the spec's text token row "List list item container elevation" prints no value (`lists_specs_tokens.txt:57`), so the level-0 reading rests on the library and on `elevation_tokens.txt:100` ("List", level 0).
