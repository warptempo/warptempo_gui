## Summary

Counts (rows of the tables below): MATCH 48, RECORDED 17, CLOSED 6, MISS 1, LOOK 1, LIB≠SPEC 9, SILENT 8, USE 7; 1 row not settled (the plain tooltip's corner radius: the spec gives only a swatch).

1. MISS. THE DIRTY DOT'S SEAT. Spec: the small badge sits inside the icon's bounding box. Its bottom-leading corner is 6 x 6 dp from the icon's top-trailing corner (`spec: badges_specs.txt:199-201` "Small badge: distance from top trailing icon corner to bottom leading badge corner (HxW) 6x6dp"; `spec figure: badges_specs.pdf p.9`; `badges_guidelines.txt:87` "Badge containers are anchored inside the icon bounding box"; `:99` "Badges have fixed positions"). Library: `Widget.Material3.Badge` uses offsetAlignmentMode `edge` with horizontalOffset and verticalOffset `m3_badge_offset` 6 dp, measured from the ANCHOR VIEW's bounds (`lib: values.xml:8644-8650, :844`; `BadgeDrawable.calculateCenterAndBounds`). Ours: `MainPageSurface.badge` attaches the dot to the whole 40 dp key cell (`ours: MainPageSurface.java:454-467`, `BadgeUtils.attachBadgeDrawable(dot, v)` at :460) and keeps the 6 dp offsets. Glass: the dot is px 156..167 x 60..71, the cell's own top-end corner. The spec's seat in the same cell is px 140..151 x 76..87, so the dot stands 8 dp further toward the end and 8 dp higher. The library can reach the spec's seat: `BadgeDrawable.setHorizontalOffset` / `setVerticalOffset` (BadgeDrawable.java:868, :946), or a badge style's horizontalOffset / verticalOffset, set to 14 dp.
2. USE. NO ACCESSIBILITY LABEL on any key, on any glyph member of a pair, or on Save's badge. Spec: "The accessibility label for icon buttons describes the action the button is executing" (`icon_buttons_accessibility.txt:64`); "Label each button according to the button and icon button accessibility guidance" (`button_groups_accessibility.txt:87`); "non-counting badges will simply announce New notification" (`badges_accessibility.txt:67`). Ours: no `contentDescription` on any key in `main.xml`, and `UiKeys` sets only the tooltip text (`UiKeys.java:138`). `BadgeUtils.attachBadgeDrawable(View)` adds no description; only the toolbar-menu path does (`BadgeUtils.java:85-95` vs `:121-136`). Glass: `content-desc=''` on all 53 key views in `main_now.xml`. The platform does pass tooltip text to accessibility as tooltipText (`View.java:11393-11394`). Whether a screen reader speaks it as the label was not settled.
3. LIB≠SPEC, UNREACHABLE. THE HOVER NAMES ARE THE PLATFORM'S TOOLTIP, NOT MATERIAL'S PLAIN TOOLTIP, in seven properties beyond the recorded 14 sp type:
   - Colors: spec inverse surface with inverse-on-surface text (`tooltips_specs.txt:130-135`). Platform: private theme attributes (`attrs.xml:1073-1079`, not in `public-final.xml`).
   - Padding: spec 8 x 4 dp (`tooltips_specs_tokens.txt:52-54`). Platform: 16 x 6.5 dp (`dimens.xml:949-951`, `layout/tooltip.xml`).
   - Gap to the anchor: spec 4 dp (`tooltips_guidelines.txt:143`). Platform: 8 dp margin plus 0 dp offset on hover, 16 dp offset on touch (`dimens.xml:943-947`).
   - Maximum width: spec 320 dp. Platform: 256 dp, at most 3 lines.
   - Placement: spec above by default, below only in an app bar (`tooltips_guidelines.txt:141, :147`). Platform hover tooltips go below first (`TooltipPopup.java:150-168`).
   - Hide: spec "disappear 1.5 seconds after navigating away from the target region" (`tooltips_guidelines.txt:177`). On hover exit the platform hides at once (`View.dispatchTooltipHoverEvent`, ACTION_HOVER_EXIT → `hideTooltip()`).
   - Enter and exit: the spec's pattern expands and collapses along x or y (`transitions_transition-patterns.txt:193, :199`). Platform: a 150 ms alpha fade (`styles.xml:178-181`, `config.xml:178`).

   The library ships no tooltip for a view. Glass: not captured.
4. USE. THE PAIRS DO NOT SPAN THE ROW. Spec: "The connected button group should span the width of the page or surface it's placed on, increasing the button widths inside" (`button_groups_guidelines.txt:129-130`). Ours: each pair is `wrap_content` with 40 dp members (`main.xml:403-479`). Glass: the pairs are 82, 82 and 85.5 dp wide, flush right.
5. LOOK. ICON GRADE ON THE DARK THEME. Spec: "the default grade for a dark icon on a light background is 0, and -25 for a light icon on a dark background" (`icons_applying-icons.txt:150-151`). Library: none, because the drawings are ours. Ours: grade 0 in both modes (`tools/icons/import_material_symbols.py:15-16`). A full-frame mock would show the dark main page's glyphs at grade 0 beside grade -25.
6. USE. THE TIMESTAMP'S DIGITS ARE NOT ASKED TO BE TABULAR. Spec: "Use tabular figures ... in tables or places where values may change often, such as clocks" (`typography_applying-type.txt:239-240`, `:247`). Ours: no `fontFeatureSettings` anywhere in `apk/`, and the owner says "the face's digits need not be tabular" (`MainPageSurface.java:342-343`). The cell's width is static, but the digits inside it may shift. Glass: one still frame cannot show it.
7. USE. THE DOT'S USE. Spec: badges are "used to indicate a notification, item count, or other information relating to a navigation destination" (`badges_guidelines.txt:27-28`), and "A small badge ... [is] used to indicate an unread notification" (`:40`). Ours: an unsaved-markers mark on Save, an action key. This is his ruling (`design_as_it_stands.md`, THE ONE DIRTY DOT), and `stock_deviations.md` has no line for it.
8. LIB≠SPEC. A DISABLED PAIR MEMBER'S CONTAINER. Spec: tonal disabled container opacity 0.1 on on-surface (`icon_buttons_specs_tokens.txt:119`; `icon_buttons_specs.txt:377` "Disabled (10% state layer)"). Library: `m3_button_background_color_selector` uses on-surface at `material_emphasis_disabled_background` 0.12 (`values.xml:1542`). Ours inherits it (`styles.xml:211-232`). The library can reach the spec: a `backgroundTint` color list of ours on the Pair styles. Glass: not captured; it shows under a question, an editor or the progress page.
9. LIB≠SPEC. A KEY GREYED UNDER THE HOVERING PEN KEEPS ITS HOVER LAYER until the pen leaves. Spec: "A disabled button doesn't inherit hover or other state layers" (`states_applying-states.txt:120-123`). Platform: a hovered view stays hovered after it is disabled (`View.onHoverEvent`: `isHoverable() || isHovered()`; `isHoverable` is false only while disabled, `View.java:17668-17677`). `HoverLayer`'s head ports that behavior. A disabled key never starts a hover, which matches the spec.
10. USE (minor). THE LETTER MEMBERS CARRY BOTH LABEL TEXT AND A TOOLTIP. Spec: "Plain tooltips aren't needed when the UI element already has label text" (`tooltips_guidelines.txt:52`). Ours: A and B are labels (`main.xml:468, :477`) and also get tooltip words from `UiKeys.bind`.

## The key (main page, both rows)

Variant: the standard icon button, small, default width, round, as a toggle where it can stand lit. Ours: `Widget.Warptempo.Key` with parent `Widget.Material3Expressive.Button.IconButton.Standard` (`ours: styles.xml:78-86`), cells 40 x 40 dp (`main.xml:182-686`), checkable keys with `toggleCheckedStateOnClick=false`. Pages read: `icon_buttons_specs.txt` and `_specs_tokens.txt` (Standard color and Small size sets) whole; `icon_buttons_guidelines.txt`, `_accessibility.txt` and `_overview.txt` whole; `icons_applying-icons.txt` and `icons_designing-icons.txt` (grep plus the grade and weight passages); `states_*`. Figures opened: `icon_buttons_specs.pdf` p.16 (standard default states), p.17 (standard toggle states, A unselected / B selected), p.18-19 (shape morph), p.20 (measurements).

| property | spec | library 1.14.0 | ours | glass | class |
|---|---|---|---|---|---|
| Color style | Standard, "For the lowest emphasis, use standard" (`icon_buttons_guidelines.txt:56`); "can be placed directly on the background" (`:35`) | `Widget.Material3Expressive.Button.IconButton.Standard` (`values.xml:10174-10177`) | parent of `Widget.Warptempo.Key` (`styles.xml:78`) | no container seen | MATCH |
| Size / width | Small 40 dp, default width (`icon_buttons_specs_tokens.txt:393`; figure p.20 row B: 40, narrow 32, wide 52) | SizeOverlay...IconButton.Small: padding 8+8, icon 24 (`values.xml:5504-5514`) | 40 x 40 dp cells, insets 0 | cells 80 px = 40 dp (`main_now.xml`) | MATCH |
| Icon size | 24 dp (`tokens:395`) | `m3_comp_icon_button_small_icon_size` 24dp (`values.xml:1048`) | inherited | Save ink 36 px = 18 dp, the symbol's own live area | MATCH |
| Leading / trailing space | 8 / 8 dp (`tokens:401-403`) | 8 dp (`values.xml:1046-1047`) | inherited | 8 dp each side | MATCH |
| Target 48 dp, insets 4 dp | "must have a target size of 48x48dp" (`icon_buttons_specs.txt:558`) | min 48 dp (`values.xml:1514-1515`), insets 4 dp (`:5509-5512`) | 0 / 0 (`styles.xml:79-84`) | 40 dp | RECORDED ("A key's touch target") |
| Shape at rest | Full (`icon_buttons_specs.txt:576`) | Corner.Full 50 % (`values.xml:5221, 5259-5261`) | inherited | not visible (no container) | MATCH |
| Shape, selected toggle | square, S 12 dp (`:519-520, :579`; figure p.17 row B hovered and focused: rounded square) | `containerShapeChecked` → `shapeAppearanceCornerMedium` 12 dp (`values.xml:13715, 2759, 1499`) | inherited | not captured (shows only under a state layer) | MATCH |
| Shape, pressed | S 8 dp, the same for round and square (`:502, :582`) | state list pressed first → CornerSmall 8 dp (`xml/m3expressive_button_shape_state_list.xml`; `values.xml:13714, 1501`) | inherited | not captured | MATCH |
| Container color | "invisible at rest, but visible when the state layer is applied" (`icon_buttons_specs.txt:454`) | backgroundTint transparent (`values.xml:10176`); overlay container attributes transparent (`:8165-8168`) | inherited | ground 17171A all round each glyph | MATCH |
| Icon color, default and toggle unselected | On surface variant (`icon_buttons_specs.txt:321`; `tokens:282` #49454F) | macro → colorOnSurfaceVariant (`values.xml:13716, 13718`) | inherited | FCFCFF = the tablet's on-surface-variant (`tablet_palette.md:75`) | MATCH |
| Icon color, toggle selected | Primary (`:321`; `tokens:286` #6750A4) | macro → colorPrimary (`values.xml:13717`) | inherited | Magnify 387AFF = primary (`tablet_palette.md:37`) | MATCH |
| Icon color, disabled | on-surface at 0.38 (`tokens:291-293`) | foreground selector, first item on-surface @ 0.38 (`color/m3_button_foreground_color_selector.xml`; `values.xml:1541`) | inherited | 6E6E71 = FCFCFF at 0.38 over 17171A (computed) | MATCH |
| Elevation | none shown | `m3_sys_elevation_level0` (`values.xml:10143`) | inherited | flat | MATCH |
| Icon faces | "Default icon buttons should use filled icons"; toggles outlined unselected, filled selected; semibold where no filled face exists (`icon_buttons_guidelines.txt:165-181, :250`) | none (the drawings are the app's) | `ic_*_filled` on doors, `ic_*_toggle` on lamps (`main.xml`; `material_symbols.txt` head) | Magnify lit: filled glyph | MATCH |
| A system icon for every key | "Icon buttons must use a system icon with a clear meaning" (`icon_buttons_overview.txt`) | — | Restrict and Jump to Defining Marker are the app's own drawings | — | RECORDED ("Restrict's drawing", "Jump to Defining Marker's drawing") |
| Icon grade | -25 for a light icon on a dark background (`icons_applying-icons.txt:150-151`) | none | grade 0 in both modes (`import_material_symbols.py:15-16`) | — | LOOK |
| Accessibility label | "describes the action the button is executing" (`icon_buttons_accessibility.txt:64`) | none set by the style | none; tooltip text only (`UiKeys.java:138`) | `content-desc=''` on every key | USE |
| Contrast 3:1 | `icon_buttons_accessibility.txt` (Interaction & style) | — | — | lit 387AFF on 17171A ≈ 4.6:1; enabled FCFCFF far above (computed) | MATCH |
| Few icon buttons; many belong in a toolbar | "Only use a few icon buttons at once" (`icon_buttons_guidelines.txt:200`); "In dense layouts, group popular actions by placing many icon buttons next to each other in components like a toolbar or button group" (`:206`) | — | 21 bare keys in the top row, 20 in the bottom row, on the page's ground | as captured | CLOSED (`closed_questions.md`, Round 29: "The top row bare and the bottom row on a band" and the Round 22 line reopened for both rows) |
| Toggle only where a selected state exists | "Don't use toggle icon buttons for actions that don't have a selected state" (`:242`) | — | the checkable keys are lamps and openers that stand lit | — | MATCH |
| Hover name words | "displays a tooltip describing its action, rather than the name of the icon itself" (`:218`) | — | the act's name (`redesign_button_tooltip`) | not captured | MATCH |

Notes: `styles.xml:15-86`'s stock claims were each re-read at the AAR and hold: the parent's items, 0.4 hovered alpha at v28 (`values-v28.xml:7`), the shape state list, 8 dp paddings, the 48 dp minimum and the 4 dp insets.

## The two rows

Variant: no Material component. Each row is two `LinearLayout`s of keys, 40 dp tall, on the window's surface (`main.xml:173-180, :493-500`; `themes.xml:265`). Nearest analogs: the small app bar (top) and the docked toolbar. Pages read: `app_bars_specs_tokens.txt` (Common and Small), `app_bars_guidelines.txt` (grep of actions, height and overflow), `toolbars_specs.txt` (Measurements), `toolbars_specs_tokens.txt` (Docked, Standard color), `toolbars_guidelines.txt:140-200`, `layout_spacing.txt` whole, `color_roles` (grep). Figure opened: `app_bars_specs.pdf` p.20 (small app bar: 4 | 48 | 48 | 4).

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Height | small app bar 64 dp (`app_bars_specs_tokens.txt:66-67`), "Always use the default height" (`app_bars_guidelines.txt:238`); docked toolbar 64 dp (`toolbars_specs.txt:355`) | — | 40 dp (`main.xml:176, :491`) | 80 px rows | RECORDED ("A key's touch target": "rows 40 dp tall") |
| Top row ends | app bar left / right padding 4 dp (`app_bars_specs_tokens.txt:36-39`) | — | 4 / 4 dp (`main.xml:179-180`) | Open from x 8 px; A/B ends at 2296 px | MATCH |
| Bottom row ends | docked toolbar 16 / 16 dp (`toolbars_specs_tokens.txt`, Docked) | — | 16 dp start (timestamp), 4 dp end (`main.xml:499-500`) | timestamp at x 32 px; Play ends at 2296 px | SILENT (no component; no line names the 16 dp) |
| Icon pitch | "App bar icon spacing 0dp" (`app_bars_specs_tokens.txt:40-41`) between 48 dp boxes (figure p.20), a 48 dp pitch | — | cell against cell, a 40 dp pitch | 80 px pitch | RECORDED ("The rows' runs"; the 40 dp pitch comes from the touch target's line) |
| Ground | app bar container surface (`tokens:13-14`); docked toolbar surface container | — | `?attr/colorSurface`, no band (`themes.xml:265-268`) | 17171A on both rows and both bars | CLOSED (Round 29: both rows on one ground, bare) |
| Count of actions | "App bars should only have one action, two if necessary"; "If the product has many actions, place those in a toolbar" (`app_bars_guidelines.txt:39, :43`); "Be cautious of including too many controls" (`toolbars_guidelines.txt:155`) | — | about 20 keys a row | — | CLOSED (Round 29; Round 22's app-bar line) |
| Headline | a headline among what an app bar holds | — | none | none | RECORDED ("The top row's headline") |
| Overflow, menus, runs | grouped keys, an overflow menu | — | flat runs, no menu | as captured | RECORDED ("The rows' runs") |
| Elevation, divider | flat app bar; no divider | — | none | none | MATCH |
| Space between pairs | silent | — | 8 dp before each pair (`main.xml:408, :434, :460`) | 1929→1945 px = 8 dp | SILENT (a planner's pick, named in `stock_deviations.md`'s "Ruled by him") |
| The system's bars on the same ground | — | — | `statusBarColor` and `navigationBarColor` `?attr/colorSurface` | 17171A | CLOSED (Round 29) |
| History's seat | silent | — | last key of the plain run | x 1608..1688 px | RECORDED ("The History key's seat") |

## The pairs

Variant: a connected button group, small, round, single-select. Members: tonal toggle icon buttons (glyph members) and tonal toggle small buttons (letter members). Ours: `Widget.Material3Expressive.MaterialButtonGroup.Connected` (`main.xml:403-479`); `Widget.Warptempo.Pair` with parent `...IconButton.Tonal` (`styles.xml:211`); `Widget.Warptempo.Pair.Letter` with parent `...Button.TonalButton` (`styles.xml:227`). Pages read: `button_groups_specs.txt` and `_specs_tokens.txt` (connected Small) whole; `button_groups_guidelines.txt` and `_accessibility.txt` whole; `buttons_specs.txt` (batch 2: the color table, shape morph, measurements) and `buttons_specs_tokens.txt` (Tonal color, Size Small); `segmented_buttons_guidelines.txt` (grep); `typography_type-scale-tokens.txt` (Label Large). Figures opened: `button_groups_specs.pdf` p.11 (unselected states), p.12 (selected states), p.13-15 (padding and corner sizes), p.16 (minimum widths, density).

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Variant | "Connected groups should replace the baseline segmented button" (`button_groups_guidelines.txt:69`); "for single or multi-select patterns that use toggle buttons" (`:86`) | `...MaterialButtonGroup.Connected` (`values.xml:10286-10288, 9395-9399`) | as the library | three pairs | MATCH |
| Height | 40 dp (`button_groups_specs_tokens.txt`, connected Small) | — | 40 dp | 80 px | MATCH |
| Space between members | 2 dp (`button_groups_specs.txt:307`) | `m3_comp_button_group_connected_small_between_space` 2 dp (`values.xml:939`) | inherited | 1845→1849 px = 2 dp | MATCH |
| Outer corners | "The outer shape is fully round" (`:308`) | group shape Corner.Full (`values.xml:5215`) | inherited | Source's outer edge starts 33 px in on the top pixel row (a 20 dp radius) | MATCH |
| Inner corner, rest | S: 8 dp (`:314`; tokens) | state list default `shapeCornerSizeSmall` 8 dp (`xml/...inner_corner_size_state_list.xml`; `values.xml:13553`) | inherited | Source's inner edge 11 px in on the top row (a 16 px radius) | MATCH |
| Inner corner, pressed | 4 dp (tokens) | checkable + pressed → ExtraSmall 4 dp (`values.xml:13554, 1496`) | inherited | not captured | MATCH |
| Inner corner, selected | 50 % (tokens; figure p.12: the selected member a full pill) | `state_checked` 50 % | inherited | Target, Phase Reset: full circles; B: a full pill | MATCH |
| Member colors (tonal toggle) | unselected secondary container with on-secondary-container; selected secondary with on-secondary (`icon_buttons_specs.txt:307-311`; `icon_buttons_specs_tokens.txt:106, :112`; `buttons_specs.txt:410-414`) | `ThemeOverlay.Material3Expressive.Button.Tonal` macros (`values.xml:8193-8200, 13609-13614`) | inherited | unselected 404659 / DCE2F9; selected C0C6DD / 2A3041 = the tablet's roles (`tablet_palette.md:54-57`) | MATCH |
| One color style per group | "Avoid mixing color styles in connected button groups" (`:95`) | — | all tonal | — | MATCH |
| Member minimum width | "minimum width of 48dp" (`button_groups_specs.txt:346`; figure p.16: 48 x 48) | icon button min 48 dp (`values.xml:1515`) | 0 (`styles.xml:212-213, 228-229`) | glyph members 40 dp; A 42 dp, B 41.5 dp | RECORDED ("A key's touch target"; see Stale lines) |
| Letter member | small button: 40 dp, 16 dp leading and trailing (`buttons_specs_tokens.txt:609, :619`); label Label Large 14/20/500/0.1 (`typography_type-scale-tokens.txt:615-645`); "Use 16dp" padding (`buttons_specs.txt:88-91`) | SizeOverlay...Button.Small: 16 / 10 dp, label `textAppearanceLabelLarge` (14sp, 20sp, medium, 0.00714 em) (`values.xml:13605, 5903-5910`) | inherited, insets 0 | A 84 px, B 83 px wide; letters DCE2F9 / 2A3041 | MATCH (widths follow the labels) |
| Icon size in a glyph member | 24 dp | 24 dp | inherited | — | MATCH |
| Glyph faces | outlined unselected, filled or semibold selected | — | `ic_*_toggle` (`main.xml:416-451`) | Target and Phase Reset filled or semibold | MATCH |
| Selected and disabled | "n/a" (figure p.12 has no disabled row) | keeps the checked shape, disabled colors | inherited | not captured | SILENT |
| A press on the lit member | — | `MaterialButtonToggleGroup` with selection required would hold the selection | the press does nothing natively | — | RECORDED ("A pair's group") |
| Span | "should span the width of the page or surface it's placed on" (`button_groups_guidelines.txt:129-130`) | `wrap_content` is the app's choice | `wrap_content` | 82 / 82 / 85.5 dp, flush right | USE |
| Member labels | "Label each button" (`button_groups_accessibility.txt:87`) | — | glyph members have none | `content-desc=''` | USE |
| Tooltip on a member with label text | "Plain tooltips aren't needed when the UI element already has label text" (`tooltips_guidelines.txt:52`) | — | A and B have both | — | USE |
| A group in an app bar or toolbar row | silent; toolbar slots "can be populated by buttons, icon buttons, ... or any kind of custom component" (`toolbars_guidelines.txt:191`) | — | three groups in a 40 dp row, the same height as the group | — | SILENT |
| Segmented buttons | "no longer recommended" (`segmented_buttons_guidelines.txt:23-24`) | — | not used | — | MATCH |

## The dirty dot

Variant: the small badge, numberless. Ours: `BadgeDrawable.create` + `BadgeUtils.attachBadgeDrawable` on `key_save` (`MainPageSurface.java:454-467`); `Widget.Material3.Badge` from the theme's `badgeStyle` (`values.xml:2593`). Pages read: `badges_specs.txt`, `_specs_tokens.txt`, `_guidelines.txt` and `_accessibility.txt` whole. Figure opened: `badges_specs.pdf` p.9-10.

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Size | 6 dp (`badges_specs.txt:187`; `tokens:20`) | `m3_comp_badge_size` 6 dp (`values.xml:932`) | inherited | 12 px | MATCH |
| Shape | 3 dp corner radius (`:184`) | `ShapeAppearance.M3.Comp.Badge.Shape` | inherited | circle | MATCH |
| Color | Error (`badges_specs.pdf` p.6; `tokens:17` #B3261E) | `m3_comp_badge_color` → colorError (`values.xml:13537`) | inherited | FFB4AB = the tablet's error (`tablet_palette.md:87`) | MATCH |
| Seat | inside the icon box, 6 x 6 dp from its top-trailing corner (`:199-201`; `badges_guidelines.txt:87, :99`) | 6 dp offsets from the anchor view's top-end, edge mode (`values.xml:8647-8650`) | anchored on the 40 dp cell | px 156..167 x 60..71; the spec's seat is px 140..151 x 76..87 | MISS |
| Use | "relating to a navigation destination"; "used to indicate an unread notification" (`badges_guidelines.txt:27-28, :40`) | — | unsaved markers, on an action key | dot on Save | USE |
| Spoken | "non-counting badges will simply announce New notification" (`badges_accessibility.txt:67`) | the View attach adds no description (`BadgeUtils.java:85-95`) | none | — | USE |
| Disabled | badges don't inherit the disabled state (`states_applying-states.txt:91-96`) | — | `setVisible` only | — | MATCH |
| Show / hide motion | silent | `setVisible`, at once | the same | — | SILENT |

## The hover names (tooltips)

Variant: the platform's tooltip (`View.setTooltipText`, `UiKeys.java:138`), set against Material's plain tooltip. Pages read: `tooltips_specs.txt`, `_specs_tokens.txt`, `_guidelines.txt` and `_accessibility.txt` whole; AOSP android-15.0.0_r1 `TooltipPopup.java`, `layout/tooltip.xml`, `drawable/tooltip_frame.xml`, `ViewConfiguration.java`, `View.java` (tooltip paths), `styles.xml`, `attrs.xml`, `public-final.xml`, plus the earlier `dimens.xml`, `dimens_material.xml`, `themes_material.xml` and `config.xml`. Figure opened: `tooltips_specs.pdf` p.2-5.

| property | spec | library / platform | ours | glass | class |
|---|---|---|---|---|---|
| Type | Body Small 12 sp (`tooltips_specs_tokens.txt:30`) | `TextAppearance.Tooltip` 14 sp (`styles.xml:999-1001`) | platform | not captured | RECORDED ("The hover names' type"; its Stock's side holds) |
| Colors | inverse surface, inverse on surface (`tooltips_specs.txt:130-135`) | `?attr/tooltipBackgroundColor` / `tooltipForegroundColor`, private attributes (`attrs.xml:1073-1079`); Theme.Material dark: `system_surface_light` / `system_on_surface_light` (`themes_material.xml:411-412`) | platform | not captured | LIB≠SPEC, UNREACHABLE |
| Corner | a swatch only (`tooltips_specs.pdf` p.2) | `tooltip_corner_radius` 2 dp read by r1's `tooltip_frame.xml` | platform | not captured | not settled |
| Padding | 8 x 4 dp (`tokens:52-54`) | 16 x 6.5 dp (`dimens.xml:949-951`) | platform | not captured | LIB≠SPEC, UNREACHABLE |
| Size bounds | min 40 x 24 dp, max 320 x 56 dp (`tokens:44-48`) | maxWidth 256 dp, maxLines 3 (`tooltip.xml`) | platform | not captured | LIB≠SPEC, UNREACHABLE |
| Gap to the anchor | 4 dp to a button (`tooltips_guidelines.txt:143`) | 8 dp layout margin + 0 dp on hover, 16 dp on touch (`dimens.xml:943-947`) | platform | not captured | LIB≠SPEC, UNREACHABLE |
| Placement | above; below in an app bar (`:141, :147`) | hover: below if it fits, else above; touch: above if it fits (`TooltipPopup.java:150-168`) | platform | not captured | LIB≠SPEC, UNREACHABLE |
| Hide | 1.5 s after leaving (`:177`) | hover exit: at once; after a long press: 1500 ms (`ViewConfiguration.java:308`); 15 s of hover inactivity (`:319`) | platform | not captured | LIB≠SPEC, UNREACHABLE |
| Show | on hover, or on tap and hold (`:170`); no delay stated | 500 ms hover delay (`:313`); long click | platform | not captured | MATCH |
| Lines | "Avoid wrapping text to multiple lines" (`:88`) | — | a second line "Hold to ..." | — | CLOSED (`closed_questions.md`, The port to Material 3: "A twin named twice ...") |
| Enter / exit | expand or collapse along x or y (`transitions_transition-patterns.txt:193, :199`) | 150 ms alpha fade (`styles.xml:178-181`; `config.xml:178`) | platform | not captured | LIB≠SPEC, UNREACHABLE |

## The timestamp and the update's indicator

Variant: a plain `TextView` in Body Large, and the uncontained `LoadingIndicator` (`main.xml:503-519`). Pages read: `typography_type-scale-tokens.txt` (Body Large), `typography_applying-type.txt` (grep), the loading indicator's specs and guidelines (`tmp/previous/s208/spec/*.dom.txt`), `progress_indicators_guidelines.txt` (wait table, via the recorded line).

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Timestamp's role | none assigned; Body "for longer passages" (`typography_applying-type.txt:86`), Label "text inside components" (`:104`) | — | `textAppearanceBodyLarge` (`main.xml:508`) | — | SILENT (no line) |
| Body Large values | 16 / 24 / 0.5 / 400 (`typography_type-scale-tokens.txt:474-500`) | 16sp, 24sp, 0.03125 em (`values.xml:5738-5745`) | inherited | — | MATCH |
| Timestamp color | silent (app bar title on-surface) | textColorPrimary | inherited | FCFCFF | MATCH |
| Tabular figures | "Use tabular figures ... such as clocks" (`typography_applying-type.txt:239-247`) | — | none | not settled by one still | USE |
| Static width | — | wrap_content | static px width | 93 dp cell | RECORDED ("The timestamp's width") |
| Indicator container | optional; "not needed when the loading indicator is placed directly on a surface" (guidelines dom) | `containerColor` transparent (`values.xml:9382`) | inherited | not captured | MATCH |
| Indicator color | Primary (specs dom: "Loading indicator color roles ... Primary") | → colorPrimary (`values.xml:13785`) | inherited | not captured | MATCH |
| Indicator size | 48 dp with a 38 dp shape; 24-240 dp; ratio kept | 48 dp containers, `indicatorSize` 34 dp (`values.xml:9378-9380`); `m3_loading_indicator_shape_size` 38 dp (`:1353`) | 24 / 19 dp | not captured | RECORDED ("The update's indicator in a 40 dp row"; its Stock's side holds) |
| Seat | centered on what loads | — | beside the timestamp | — | RECORDED |
| Show delay | "Instant (under 200ms): No indicator" | none | 200 ms | — | RECORDED |
| Words | — | "Loading" (`values.xml:1890-1892`) | "Updating the target" | — | RECORDED |
| Active indicator | "a looping shape morph sequence composed of seven unique Material 3 shapes" | the component's drawable | inherited | not captured | MATCH |

## The states on this page

Pages read: `states_state-layers.txt`, `states_applying-states.txt` (grep plus the disabled, hover and press passages), `states_overview.txt` (skim).

| property | spec | library / platform | ours | glass | class |
|---|---|---|---|---|---|
| Hover layer, opacity and fade | 8 % (`states_state-layers.txt:71`) | platform ripple: no hover drawn on this tablet | `HoverLayer` | not captured | RECORDED ("Hover") |
| Hover layer color | the content's color (`:22`): standard key on-surface-variant, primary when lit; tonal member on-secondary-container, on-secondary when selected (icon button tokens) | `m3_button_ripple_color_selector`, checked items first (res/color) | fed from those lists | not captured | MATCH |
| Pressed layer | 10 %, content color (`:77`; tokens `:338`) | ripple pressed alpha 0.1 (`values-v28.xml:8`) | the stock ripple | not captured (the tablet's ripple never measured) | MATCH |
| Selected state layers | toggle selected: primary (standard), on-secondary (tonal) (tokens) | checked items before unchecked | inherited | — | MATCH |
| Disabled tonal container | on-surface 0.1 (`icon_buttons_specs_tokens.txt:119`) | on-surface 0.12 (`values.xml:1542`) | inherited | not captured | LIB≠SPEC (reachable by a backgroundTint list) |
| A key disabled while hovered | "A disabled button doesn't inherit hover or other state layers" (`states_applying-states.txt:123`) | stays hovered until exit (`View.java:17668-17677`, `onHoverEvent`) | `HoverLayer` ports it | not captured | LIB≠SPEC |

## Motion on this page

Pages read: `motion_how-it-works.txt` (schemes, speeds table), `motion_specs_tokens.txt` (fast spatial in both schemes), `transitions_transition-patterns.txt` (Enter and exit), and a grep of `easing_*`. Library: `MaterialButton.createSpringForce` (`MaterialButton.java:364-368`), `values.xml` springs.

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Key's press and lit corner morph | spring 0.9 / 1400 (`icon_buttons_specs_tokens.txt:414-416`) | `motionSpringFastSpatial`; the Expressive theme's Expressive.Fast.Spatial 0.6 / 800 (`values.xml:2339, 1475-1476`) | Standard.Fast.Spatial 0.9 / 1400 (`hover.xml:51`; `values.xml:1487-1488`) | not captured | MATCH |
| Pair's corner morph | 0.9 / 1400 (`buttons_specs_tokens.txt:626-628`) | as above | as above | not captured | MATCH |
| Width on press or select in a connected group | none: "only the shape of the pressed button changes" (`button_groups_guidelines.txt:209`; `button_groups_specs.txt:185-187`) | `buttonSizeChange` @null (`values.xml:9398`) | inherited | — | MATCH |
| Scheme | Expressive "should be used for most situations"; Standard "for utilitarian products" (`motion_how-it-works.txt:70, :78`) | Expressive under `Theme.Material3Expressive` | Standard everywhere | — | RECORDED (`stock_deviations.md`, "Ruled by him", Round 15; no Choices-table line) |
| Glyph outlined → filled at a lit flip | "the icon transitions from outlined (unselected) to filled (selected)" (`icon_buttons_guidelines.txt:252`), no number | StateListDrawable, at once | `ic_*_toggle` selectors, no fade durations | not captured | SILENT |
| Tones at a lit or selection flip | "Color change of the switch handle" given as the fast-effects example (`motion_how-it-works.txt:171-172`) | ColorStateList, at once | inherited | — | CLOSED (The transitions' design: "a button's tones switch at once") |
| Indicator show / hide | silent | VISIBLE / INVISIBLE, no motion (`LoadingIndicator.java:120-175`) | inherited | — | SILENT |
| Press wave | "A ripple overlay signifies a pressed state" (`states_applying-states.txt:332`) | platform RippleDrawable | stock | not captured | MATCH |

Note: `hover.xml:24-50`'s claim holds at the AAR. `Base.Theme.Material3Expressive.Dark` and `.Light` (and their Dialog themes) set `Motion.Material3.Spring.Expressive.*` (`values.xml:2193, 2256, 2339, 2407`). `Base.V14.Theme.Material3.Dark` and `.Light` (and Dialogs) set `Motion.Material3.Spring.Standard.*` (`:2788, 3110, 3456, 3778`). `MaterialButton` falls back to Standard.Fast.Spatial where no theme attribute is set (`MaterialButton.java:367-368`).

## Not read / not settled

- Glass not captured: any hover (the lit key's 12 dp square, a pair member's layer); a press (the tablet's own ripple and its morph); a tooltip (colors, corner, padding, gap, placement, hide timing on One UI; ledger 01 §6.4 is testimony only); the indicator showing; a disabled pair member (needs a question, an editor or the progress page); the history view; light mode; the `material` palette.
- Captures that would settle rows: a hovering uinput stylus over a top-row key and a bottom-row key (tooltip box, gap, side, corner), with a timed capture after leaving; hover over Magnify lit and over Target; a capture under a question (the disabled tonal container 12 % vs 10 %); a screenrecord of the timestamp during a play (whether the digits shift); a capture during an update (the indicator).
- The plain tooltip's corner radius: the spec's token is a swatch (`tooltips_specs.pdf` p.2) and no figure prints it. Not found.
- Whether a screen reader speaks `tooltipText` as a key's label: not read (only `View.java:11393` that it is exposed).
- Whether the library's `TooltipDrawable` is restricted API: not read.
- Whether Material Symbols' repository holds grade -25 drawings for the importer: not checked.
- The tablet's system face: whether its digits are tabular: not settled.
- `button_groups_specs.pdf` p.16: whether the 48 dp minimum is the visible width or only the target area is not settled from the figure.
- `LoadingIndicatorSpec`'s fallback (cited in the recorded line) not read at source.
- Not opened: `icon_buttons_specs.pdf` p.13 (tonal toggle states: selected and disabled), `elevation_*`, `shape_*`, `easing_*` beyond grep, `typography_fonts.txt`, `progress_indicators_specs` (`progress_indicators_guidelines` only through the recorded line), and RippleAnimationSession / RippleShader (the wave's numbers).

## Stale lines seen

- `apk/res/layout/main.xml:76-78` ("How the room inside a bar is laid is the app's: 'arrange controls inside however you see fit' (Toolbars, Guidelines, read)"), and the same quote in `stock_deviations.md` "The History key's seat" and "The top row's headline". The source sentence opens with a condition: "As long as there's a minimum of 16dp padding on the leading and trailing edge, arrange controls inside however you see fit" (`toolbars_guidelines.txt:149-150`). The rows' ends are 4 dp.
- `stock_deviations.md` "The rows' runs" ("Flat runs of the default small icon button at the app bar's 0 dp icon spacing"). The spec's 0 dp lies between 48 dp boxes (`app_bars_specs.pdf` p.20: 4 | 48 | 48 | 4), a 48 dp pitch. Ours is a 40 dp pitch, which comes from the touch target's line, not from the token.
- `stock_deviations.md` "A key's touch target" (Stock's: "The small icon button in a 48 dp touch target, 4 dp insets"; owner `Widget.Warptempo.Key`). It is accurate for the key. The pairs also drop the connected group's "minimum width of 48dp" (`button_groups_specs.txt:346`) through `Widget.Warptempo.Pair` and `.Letter` (`styles.xml:211-232`), and no line names those styles.
- `closed_questions.md`, Round 22, "One accent for every 'on'" ("a lit key the toolbar's selected container ... a lit key and a pair's unselected member wearing one pair of roles is stock"). Since Round 29 a main page key lit is its glyph in primary with no container (`styles.xml:15-86`). The line carries no note of the change, unlike its neighbors in that section.
