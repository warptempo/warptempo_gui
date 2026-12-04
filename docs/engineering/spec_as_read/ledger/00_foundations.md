# 00 Foundations: the tables every component section refers to

> WRITTEN 2026-12-01 FOR A CUSTOM-DRAWN REBUILD OF THE CHROME THAT WAS LEFT ON 2026-12-02 (`../README.md`, read it
> first). What stands is the reading: each Spec table with its sources. A sentence about what "the rebuild" draws,
> a "Round", or "frozen" is that plan's and binds nothing; the chrome is the port's Material components.

Written 2026-12-01 for the custom rebuild's plan, which froze it at this version (architect 2026-12-01: "we
implement the spec now and we never change it"; the plan was left on 2026-12-02, and the freeze with it). DARK ONLY. Every value carries its source and READ or RECALLED:

- `spec: <file> p.<n>` is Material 3's written spec in hand
  (`tmp/reply_specs/reply_to_mac_specs_2026-12-01/specs/`); `.txt` cites are its text, READ.
- `library: <resource>` is Material Components for Android 1.14.0 (`material-1.14.0.aar`, unzipped into
  `tmp/round01/scratch/ledger_foundations/aar/`), READ in `res/values/values.xml` (or the file named) or in
  `classes.jar` by `javap` (bytecode constants READ; the code around them inferred from the bytecode).
- `platform:` is AOSP / AndroidX. READ where a source copy is named (`tmp/jjj/aosp/`, the androidx
  `dynamicanimation-1.1.0.aar`); otherwise RECALLED, NOT READ.
- `port:` is the port's code at HEAD `ae03f145`, READ. `glass:` is a measured tablet value (a log line or a
  capture), READ.

Units: dp for lengths (1 dp = 2 device px on the tablet), sp for text, ms for time. Colors are sRGB hex `RRGGBB`.

---

## 1. The color roles: the rule frozen, the seed a setting

THE RULE IS FROZEN, THE SEED IS NOT (architect 2026-12-01, correcting this section's first reading: "I didn't mean
that we should freeze it to this color permanently ... we apply the system that they have for seeding the color. And
this should be the initial seed"): the product carries the rule below and computes the roles at the start from the
seed; `6076AC` is the FIRST seed, what stands beside it is open by his word, and the tables of this
section are that first seed's, the reference the computed roles are checked against.

### 1.1 The rule, stated once

| Input | Value | Source |
|---|---|---|
| Seed color | `0xFF6076AC` | `= Hct.from(269.0, 36.0, 50.0).toInt()`; its own HCT is hue 268.801, chroma 35.955, tone 50.004 (generator, READ) |
| Scheme | `new SchemeTonalSpot(Hct.fromInt(seed), isDark = true, contrastLevel = 0.0)` | library: `com.google.android.material.color.utilities.SchemeTonalSpot` (classes.jar, READ by javap) |
| Palettes it builds | primary `TonalPalette.fromHueAndChroma(h, 36)`; secondary `(h, 16)`; tertiary `(h + 60, 24)`; neutral `(h, 6)`; neutral variant `(h, 8)`; error `(25, 84)`; h = the seed's HCT hue 268.801 | library: SchemeTonalSpot's bytecode constants 36.0 / 16.0 / 60.0 / 24.0 / 6.0 / 8.0 (READ); DynamicScheme's error palette `(25, 84)` (the generator's output, READ) |
| Role | `new MaterialDynamicColors().<role>().getArgb(scheme)` | library: `MaterialDynamicColors` (no-argument constructor: extended fidelity off) |

Generator: `docs/engineering/spec_as_read/ledger/roles/GenRoles.java` (its head comment holds the exact command line; it refuses to run
if `Hct.from(269, 36, 50).toInt()` ever stops being `0xFF6076AC`). Output: `docs/engineering/spec_as_read/ledger/roles/roles_dark.txt`
(49 lines, `role = RRGGBB`) and `roles_dark_tones.txt` (each role's palette and tone, and the six palettes).

How this rule was found (all runs READ, in `tmp/round01/scratch/ledger_foundations/exp/`):

| Candidate | primary | surface | s-c-highest | on-surface | on-s-variant | outline | outline-var. | p-container | on-p-container | secondary | Verdict |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Target (the brief's ten) | B0C6FF | 121318 | 33353A | E2E2E9 | C5C6D0 | 8F9099 | 44464F | 2E4578 | D9E2FF | C0C6DC | |
| A: `DynamicScheme(TONAL_SPOT, dark, 0)` from the tablet's five MEASURED palettes (269.0/26, 269.0/16, 308.8/28, 268.1/5, 267.6/8) | B8C6EE | 121317 | 343539 | E3E2E7 | C5C6D0 | 8F9099 | 44464F | 394668 | D9E2FF | C0C6DC | NO: 6 of 10 differ |
| B: `SchemeTonalSpot` from seed `6076AC` (hue 268.801) | B0C6FF | 121318 | **33343A** | E2E2E9 | C5C6D0 | 8F9099 | 44464F | 2E4578 | D9E2FF | C0C6DC | 9 of 10; see below |
| C: palettes built at hue exactly 269.0 (`fromHueAndChroma(269.0, 36)` ...) | B0C6FF | 121318 | 33343A | E2E2E9 | C5C6D0 | 8F9099 | 44464F | **2F4578** | D9E2FF | C0C6DC | 8 of 10 |
| B': `SchemeTonalSpot` from the measured accent1 palette's tone 50 (`69769B`, hue 269.81) | B1C5FF | 121318 | 33343A | E2E2E9 | C5C6D0 | 8F9099 | 44464F | 304578 | DAE2FF | C0C6DC | 6 of 10 |

Findings:

1. THE TABLET'S MEASURED PALETTES ARE NOT THE INPUT. `fromHueAndChroma` with the measured pairs does reproduce the
   tablet's 65 palette entries (max one byte off, in neutral2: EFF0FA against the tablet's EFF0FB, E1E2EC against
   E1E2ED), confirming the last session; but those are Samsung's palettes (chromas 26 / 16 / 28 / 5 / 8, tertiary at
   +39.8 degrees), and Google's TonalSpot through `MaterialDynamicColors` over them (A) does not give the known roles.
   The known roles are Google's own `SchemeTonalSpot` (chromas 36 / 16 / 24 / 6 / 8, tertiary +60) from a seed whose
   HCT hue is 268.80, which is what `Hct.from(269, 36, 50)` lands on after gamut mapping (B).
2. ONE OF THE TEN DIFFERS: surface-container-highest. The rule gives **33343A**; the brief and
   `tmp/mocks_seed/make.py` say **33353A** (green 0x34 against 0x35). No candidate produces 33353A (A gives 343539, B
   and C give 33343A). The memory note of the same night writes "the slate (33343A)". 33353A is a transcription slip
   in the mock; the mock the architect approved was painted with it. The rule's value stands (OPEN 1).
3. Hue 269.0 exactly (C) against the seed `6076AC` (B) differs in eight roles by one byte: primary-container /
   on-primary-fixed-variant / controlActivated 2E4578 vs 2F4578; tertiary-container / on-tertiary-fixed-variant
   593D5A vs 593D59; on-secondary 293042 vs 2A3042; on-secondary-fixed 141B2C vs 151B2C; on-tertiary-fixed 2A132C vs
   2A122C. B is chosen because it is the library's public road (a seed color into a scheme class), and it is what the
   approved mock was computed from.
4. THE WALLPAPER IS NOT THE SEED. Google's own extraction (`QuantizerCelebi.quantize(pixels, 128)` then
   `Score.score`, library classes, READ by running them) over the tablet's wallpaper (`wallpaper_005.webp`, at full
   2304 x 2304 and downscaled to 112 x 112 as WallpaperColors does, the downscale filter macOS `sips`'s, not
   Android's) gives a GREEN seed, `61BB94` (hue 166.7) / `5FBA95` (hue 168.0). Hue 269 is Samsung's choice (the
   tablet's Color palette toggle was off). The first seed is therefore a value of this tree, independent of any
   wallpaper, which is what the architect wanted ("Then the dependence on the wallpaper goes away").
5. The library 1.14.0's color engine has no spec-version switch (its `DynamicScheme` constructor takes the five
   palettes and no `specVersion` / `platform`); the spec page `color_roles` names the roles and their uses but states
   NO tone numbers (spec: color_roles.txt, READ: no "tone N" appears). So the tones below are level 2 (library) by
   necessity, frozen with it.

### 1.2 Every role, dark (from `roles_dark.txt`; tone = the resolved tone in its palette)

| Role | Hex | Palette, tone | | Role | Hex | Palette, tone |
|---|---|---|---|---|---|---|
| primary | B0C6FF | primary 80 | | surface | 121318 | neutral 6 |
| on-primary | 152E60 | primary 20 | | surface-dim | 121318 | neutral 6 |
| primary-container | 2E4578 | primary 30 | | surface-bright | 38393F | neutral 24 |
| on-primary-container | D9E2FF | primary 90 | | surface-container-lowest | 0C0E13 | neutral 4 |
| inverse-primary | 475D92 | primary 40 | | surface-container-low | 1A1B20 | neutral 10 |
| secondary | C0C6DC | secondary 80 | | surface-container | 1E1F25 | neutral 12 |
| on-secondary | 293042 | secondary 20 | | surface-container-high | 282A2F | neutral 17 |
| secondary-container | 404659 | secondary 30 | | surface-container-highest | 33343A | neutral 22 |
| on-secondary-container | DCE2F9 | secondary 90 | | on-surface | E2E2E9 | neutral 90 |
| tertiary | E0BBDD | tertiary 80 | | surface-variant | 44464F | neutral-variant 30 |
| on-tertiary | 412742 | tertiary 20 | | on-surface-variant | C5C6D0 | neutral-variant 80 |
| tertiary-container | 593D5A | tertiary 30 | | inverse-surface | E2E2E9 | neutral 90 |
| on-tertiary-container | FDD7FA | tertiary 90 | | inverse-on-surface | 2F3036 | neutral 20 |
| error | FFB4AB | error 80 | | outline | 8F9099 | neutral-variant 60 |
| on-error | 690005 | error 20 | | outline-variant | 44464F | neutral-variant 30 |
| error-container | 93000A | error 30 | | background | 121318 | neutral 6 |
| on-error-container | FFDAD6 | error 90 | | on-background | E2E2E9 | neutral 90 |
| primary-fixed | D9E2FF | primary 90 | | scrim | 000000 | neutral 0 (opaque; the component applies its opacity) |
| primary-fixed-dim | B0C6FF | primary 80 | | shadow | 000000 | neutral 0 |
| on-primary-fixed | 001945 | primary 10 | | surface-tint | B0C6FF | primary 80 |
| on-primary-fixed-variant | 2E4578 | primary 30 | | secondary-fixed | DCE2F9 | secondary 90 |
| tertiary-fixed | FDD7FA | tertiary 90 | | secondary-fixed-dim | C0C6DC | secondary 80 |
| tertiary-fixed-dim | E0BBDD | tertiary 80 | | on-secondary-fixed | 141B2C | secondary 10 |
| on-tertiary-fixed | 2A132C | tertiary 10 | | on-secondary-fixed-variant | 404659 | secondary 30 |
| on-tertiary-fixed-variant | 593D5A | tertiary 30 | | | | |

All library-generated (level 2), READ (generator run). Contrast level 0.0 is the standard contrast; no role carries
alpha.

### 1.3 The palettes' tones the roles use

| Palette (hue, chroma) | 0 | 4 | 6 | 10 | 12 | 17 | 20 | 22 | 24 | 30 | 40 | 60 | 80 | 90 | 100 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| primary (268.801, 36) | 000000 | 000C2A | 001135 | 001945 | 001D4D | 0C2859 | 152E60 | 1A3365 | 20376A | 2E4578 | 475D92 | 7A90C8 | B0C6FF | D9E2FF | FFFFFF |
| secondary (268.801, 16) | 000000 | 070E1E | 0C1323 | 141B2C | 191F30 | 232A3B | 293042 | 2E3446 | 32394B | 404659 | 575E71 | 8A90A5 | C0C6DC | DCE2F9 | FFFFFF |
| tertiary (328.801, 24) | 000000 | 1B051E | 210A23 | 2A132C | 2F1730 | 3A213B | 412742 | 462C47 | 4A304B | 593D5A | 725572 | A786A6 | E0BBDD | FDD7FA | FFFFFF |
| neutral (268.801, 6) | 000000 | 0C0E13 | 121318 | 1A1B20 | 1E1F25 | 282A2F | 2F3036 | 33343A | 38393F | 45464C | 5D5E64 | 909097 | C6C6CD | E2E2E9 | FFFFFF |
| neutral variant (268.801, 8) | 000000 | 0C0E15 | 11131A | 191B23 | 1D1F27 | 272A31 | 2E3038 | 32353C | 373941 | 44464F | 5C5E67 | 8F9099 | C5C6D0 | E1E2EC | FFFFFF |
| error (25, 84) | 000000 | 280001 | 310001 | 410002 | 490002 | 5C0004 | 690005 | 710005 | 790006 | 93000A | BA1A1A | FF5449 | FFB4AB | FFDAD6 | FFFFFF |

The full rows (28 tones each) are in `roles_dark_tones.txt`. A C++ table needs the role hexes only; the palettes are
kept so that a future role is a lookup, not a re-derivation.

### 1.4 How a state layer composes

| Rule | Statement | Source |
|---|---|---|
| Stack | container, then the state layer, then the content (the layer under the icon / label, over the container) | spec: states_state-layers.txt ("Order of surface layers shows the state layer (2) between the container (1) and content (3) layers"), READ |
| Layer color | the content's color ("the on color"); a container of surface with primary content takes a primary layer | spec: states_state-layers.txt, READ |
| One at a time | "only one state layer can be applied at a given time" | spec: states_state-layers.txt, READ |
| Layer size | the state layer 40 dp, the target 48 dp (for an icon-sized control) | spec: states_state-layers.txt, READ |
| Alpha byte | `A = floor(255 * t + 0.5)` (0.08 -> 20, 0.10 -> 26, 0.16 -> 41, 0.38 -> 97, 0.12 -> 31, 0.04 -> 10) | port: `state_layer_alpha_byte`, gui_theme.h (READ), which cites ColorStateList's `android:alpha` (platform: `ColorStateList.modulateColorAlpha`, RECALLED, NOT READ) |
| Composite | per channel, in sRGB-encoded bytes (no linearization): `out = nearbyint(y + (A / 255) * (x - y))`, x the layer's byte, y the container's, rounding half to even | port: `layer_over`, gui_theme.h (READ); that HWUI blends in the window's encoded sRGB space: platform, RECALLED, NOT READ |
| On the tablet's ripple road | the library's v28+ ripple lists carry hovered 0.40, focused 0.17, pressed 0.10, default 0.16, and AOSP's RippleDrawable multiplies the hover background by 0.2 (`(int)(alpha * 0.2 + 0.5)`): `(int)(102 * 0.2 + 0.5) = 20`, the same byte as 8 % | library: `res/values-v28/values-v28.xml` `m3_sys_state_hover_state_layer_opacity 0.4`, `..._focus_... 0.17` (READ); `res/values/values.xml` 0.08 / 0.10 (READ); platform: `tmp/jjj/aosp/RippleDrawable.java` line 964 (READ) |
| A disabled element | the same arithmetic with the disabled opacity, the content and container colors on-surface over the ground behind | spec tokens below |

Worked composites, generated by that arithmetic from 1.2 (for the component sections to check against):

| Layer over container | 8 % | 10 % | 16 % |
|---|---|---|---|
| on-surface-variant over surface-container-highest (a key at rest in the rows) | 3E3F46 | 424349 | 4A4B52 |
| primary over surface-container-highest (a lit key) | 3D3F49 | 40434E | 474B5A |
| on-surface over surface (the canvas) | 222328 | 27282D | 33343A |
| on-surface over surface-container-high (a dialog) | 37383E | 3B3D42 | 46484D |
| on-primary-container over primary-container | 3B5183 | 3F5586 | 495E8E |
| on-secondary-container over secondary-container | 4C5266 | 505669 | 595F73 |
| on-primary over primary | A4BAF3 | A0B7EF | 97AEE5 |
| inverse-on-surface over inverse-surface (snackbar) | D4D4DB | D0D0D7 | C5C5CC |

Disabled: on-surface at 38 % over surface-container-highest 76767D, over surface 616268, over surface-container-high
6F7076; on-surface at 10 % over surface-container-highest 45464C (12 %: 48494F).

### 1.5 The opacities

| State | Opacity | Source |
|---|---|---|
| Hover state layer | 0.08 | spec: states_state-layers.txt ("Hover +8%", token "Hover state layer opacity 0.08"), READ; every component token table: 12 occurrences, all 0.08 (spec: *_specs_tokens.txt, READ) |
| Focus state layer | 0.10 | spec: states_state-layers.txt, READ (the app has no keyboard: not shown) |
| Pressed state layer | 0.10 | spec: states_state-layers.txt, READ; 29 token occurrences, all 0.1 |
| Dragged state layer | 0.16 | spec: states_state-layers.txt, READ; 4 token occurrences, all 0.16 |
| Disabled content (icon, label) | 0.38 of on-surface | spec: states_state-layers.txt ("Disabled state layer opacity 0.38"); spec: icon_buttons_specs_tokens.txt ("Icon button disabled opacity 0.38", "... disabled icon opacity 0.38"), READ |
| Disabled container, Expressive icon buttons (filled, tonal, outlined selected) | 0.10 of on-surface | spec: icon_buttons_specs_tokens.txt ("Icon button filled disabled container opacity 0.1"), READ |
| Disabled container, the deprecated (Baseline) icon button sets | 0.12 | spec: icon_buttons_specs_tokens.txt "[Deprecated] Disabled" sets, READ: NOT the variant in use |
| Disabled outline (outlined icon button, outlined text field, segmented button) | 0.12 of on-surface | spec: icon_buttons / text_fields / segmented_buttons tokens, READ |
| Disabled inactive slider track | 0.12 | spec: sliders_specs_tokens.txt, READ |
| Disabled filled text field container | 0.04 | spec: text_fields_specs_tokens.txt, READ |
| Disabled list item state layer | 0.10 | library: `m3_comp_list_list_item_disabled_state_layer_opacity 0.1` (READ); the spec's list tokens name it (spec: lists_specs_tokens.txt) |
| Scrim behind a dialog | 0.32 of scrim (black) | library: `m3_comp_scrim_container_opacity 0.32`, the dialogs' `android:backgroundDimAmount` (READ) |

Rule for the component sections: take each component's own disabled tokens from its token file (they vary: 0.10,
0.12, 0.04); the system rows above are the defaults where a component names none.

---

## 2. The type scale

### 2.1 Baseline and Emphasized (Material 3 Expressive)

Font sizes, line heights and tracking are in sp ("pt" on the page; the page's own unit table: "Android: sp,
conversion ratio 1.0"). Letter spacing in em = tracking / size (the page's own rule: "(Tracking value in px / font
size in sp) = letter spacing"). All from spec: typography_type-scale-tokens.txt (pages 1 to 46 of the PDF; the text
layer READ whole).

| Role | Size | Line | Weight | Tracking | em | Emph. weight (`wght` axis) | Emph. tracking |
|---|---|---|---|---|---|---|---|
| Display Large | 57 | 64 | 400 | -0.25 | -0.004386 | 500 (500) | -0.25 |
| Display Medium | 45 | 52 | 400 | 0 | 0 | 500 (500) | 0 |
| Display Small | 36 | 44 | 400 | 0 | 0 | 500 (500) | 0 |
| Headline Large | 32 | 40 | 400 | 0 | 0 | 500 (500) | 0 |
| Headline Medium | 28 | 36 | 400 | 0 | 0 | 500 (500) | 0 |
| Headline Small | 24 | 32 | 400 | 0 | 0 | 500 (500) | 0 |
| Title Large | 22 | 28 | 400 | 0 | 0 | 500 (500) | 0 |
| Title Medium | 16 | 24 | 500 | 0.15 | 0.009375 | **700 (600)** | 0.15 |
| Title Small | 14 | 20 | 500 | 0.1 | 0.007143 | **700 (600)** | 0.1 |
| Body Large | 16 | 24 | 400 | 0.5 | 0.03125 | 500 (500) | 0.5 |
| Body Medium | 14 | 20 | 400 | 0.25 | 0.017857 | 500 (500) | 0.25 |
| Body Small | 12 | 16 | 400 | 0.4 | 0.033333 | 500 (500) | 0.4 |
| Label Large | 14 | 20 | 500 | 0.1 | 0.007143 | **700 (600)** | 0.1 |
| Label Medium | 12 | 16 | 500 | 0.5 | 0.041667 | **700 (600)** | 0.5 |
| Label Small | 11 | 16 | 500 | 0.5 | 0.045455 | **700 (600)** | 0.5 |

Emphasized sizes and line heights equal Baseline's (READ, every style). Each style also names `wdth 100` and `opsz` =
its size; `GRAD`, `ROND`, `CRSV`, `slnt`, `FILL`, `HEXP` carry no value (READ). Label Large and Label Medium also name
a "font weight prominent" 700 (READ). The face is Roboto for both the brand and the plain typeface ("Roboto is the
default for both typefaces"; Roboto Flex is the "Variable" typeface token) (READ).

Notes for the rebuild:

1. THE SPEC CONTRADICTS ITSELF on the Emphasized Title Medium / Small and Label styles: the weight token says 700, the
   `wght` axis token 600 (READ, five styles). The library takes 700 (`android:textStyle bold` on `sans-serif`,
   below). OPEN 3, only if the app uses an Emphasized style: "Material components don't use emphasized type styles by
   default" (spec, READ), and the port wears none.
2. THE LIBRARY DIFFERS FROM THE SPEC on two Emphasized trackings: Body Large Emphasized letterSpacing 0.009375 (spec
   0.03125) and Display Large Emphasized 0 (spec -0.004386) (library: `TextAppearance.M3.Sys.Typescale.*.Emphasized`,
   READ). The spec wins.
3. The library's Baseline styles match the spec in every size, line height and letterSpacing (library:
   `TextAppearance.M3.Sys.Typescale.DisplayLarge` ... `LabelSmall`, READ: e.g. LabelSmall 11sp, 0.04545455, 16sp,
   `sans-serif-medium`).

### 2.2 The face

| Fact | Value | Source |
|---|---|---|
| The library's families | regular `sans-serif` (400), medium `sans-serif-medium` (500), for both brand and plain | library: `m3_ref_typeface_brand_regular` / `_plain_regular` = `sans-serif`, `_medium` = `sans-serif-medium` (READ) |
| The library's Emphasized families | display / headline / title-large / body: `sans-serif-medium` (500); title-medium, title-small, labels: `sans-serif` with `textStyle bold` (700) | library: `TextAppearance.M3.Sys.Typescale.*.Emphasized` (READ) |
| What the port asks | the generic family `sans-serif` at weight 500 (the alias `sans-serif-medium` resolved by hand, since the alias's weight never reaches the native matcher) plus the system's bold-text adjustment, through `AFontMatcher` (NDK, API 29) | port: gui_font.h head "THE FAMILY AND THE WEIGHT", gui_font_system.cpp head "THE ASK" (READ) |
| What the tablet answers | `/system/fonts/Roboto-Regular.ttf`, collection index 0, ONE VARIABLE FILE with axes `wght`, `wdth`, `ital`; the matcher reports weight 400 and the port sets `wght=500 wdth=100 ital=0`; the file has `HVAR` | glass: `tmp/reply_lll_mmm/first_launch_log.txt`, "the canvas's faces: Small 11sp=23.83px /system/fonts/Roboto-Regular.ttf#0 weight 500 (matcher 400) [wght=500 wdth=100 ital=0] HVAR; Label 12sp=26.00px ..." (READ) |
| The axes' ranges | not in hand (the file's `fvar`; read it off the tablet's file with FreeType or `fc-query`) | |
| `opsz` | the system Roboto has no `opsz` axis (the log lists none), so the spec's `opsz = size` cannot be honored; the library cannot either | glass log (READ); inference |
| How the weight is reached | where the configuration lists one entry for the family, minikin re-instances at `wght` = the asked weight when drawing, and the matcher drops that adjustment; the port therefore sets `wght` itself | port: gui_font_system.cpp head "THE WEIGHT" (READ; it cites AOSP android-15/16, read by the port's author 2026-11-30) |
| Hinting and strikes | outlines only, never a strike; light (y-only) hinting; every x unhinted | port: gui_font.h head, gui_font_system.cpp head (READ) |

### 2.3 The conversion (the rule, with the font scale as an input)

| Quantity | Rule | Source |
|---|---|---|
| Text em in device px | `em_px = sp * density * s(sp)`; density 2.0 on the tablet; `s` the font scale | port: gui_font.h head "THE SIZES" (READ): the port asks Java's `TypedValue.applyDimension(COMPLEX_UNIT_SP, sp, metrics)` once per sp value, because Android 14's NON-LINEAR font scaling lives inside it, per sp |
| Linear case | at `s = 1.08` (the tablet's `font_scale` setting, glass: `tmp/reply_ppp/set/15_display.txt` per NOTES.md, READ) linear gives 11 sp = 23.76 px, 12 sp = 25.92 px | arithmetic |
| MEASURED on the tablet | 11 sp = 23.83 px, 12 sp = 26.00 px: an effective 2.1667 px per sp (as if `s = 1.0833`), NOT 2.16 | glass: first_launch_log.txt (READ). The cause is not read (Android 14's `FontScaleConverterFactory` tables or One UI's own font-size step); for sizes above about 12 sp the non-linear tables compress, so `s` differs per size |
| Line height | the role's line-height sp scaled with its size (stock TextView keeps the line-height-to-size ratio under non-linear scaling) | platform: TextView `setLineHeight(unit, value)`, Android 14, RECALLED, NOT READ |
| Letter spacing | `tracking_px = letter_spacing_em * em_px`, laid between the clusters as the platform lays it | port: `gui_tracking_px`, gui_font.h (READ); spec's em rule (READ) |
| Rounding | the em is never rounded to a U or a device px; only a line box is whole (CLAUDE.md, THE UNIT: "A FACE'S SIZE IS NOT A LENGTH") | port, CLAUDE.md (READ) |

Reference px at the tablet's density, linear `s = 1.08` (the measured rule differs, above): 57 -> 123.12, 45 -> 97.20,
36 -> 77.76, 32 -> 69.12, 28 -> 60.48, 24 -> 51.84, 22 -> 47.52, 16 -> 34.56, 14 -> 30.24, 12 -> 25.92, 11 -> 23.76.

OPEN 2: the rebuild's `s`. Either (a) the system's font scale, asked of the platform once per sp value at start as
the port does (needs one JNI upcall into `TypedValue.applyDimension`; truthful to stock, the measured 2.1667 at 11 and
12 sp), or (b) a device key of the app's own (a fixed number, linear). The architect is deciding.

---

## 3. Shape, elevation, motion (level 2: the spec's pages for these are NOT in hand)

### 3.1 The shape scale

| Token | Corner | Source |
|---|---|---|
| none | 0 dp | library: `m3_sys_shape_corner_value_none`, `ShapeAppearance.M3.Sys.Shape.Corner.None` (READ) |
| extra-small | 4 dp | library: `m3_sys_shape_corner_value_extra_small` (READ) |
| small | 8 dp | library: `m3_sys_shape_corner_value_small` (READ) |
| medium | 12 dp | library: `m3_sys_shape_corner_value_medium` (READ) |
| large | 16 dp | library: `m3_sys_shape_corner_value_large` (READ) |
| large-increased | 20 dp | library: `m3_sys_shape_corner_value_large_increased` (READ) |
| extra-large | 28 dp | library: `m3_sys_shape_corner_value_extra_large` (READ) |
| extra-large-increased | 32 dp | library: `m3_sys_shape_corner_value_extra_large_increased` (READ) |
| extra-extra-large | 48 dp | library: `m3_sys_shape_corner_value_extra_extra_large` (READ) |
| full | 50 % of the shorter side | library: `ShapeAppearance.M3.Sys.Shape.Corner.Full` `cornerSize 50%` (READ) |
| Corner family | rounded (circular arcs) for every token | library: `m3_sys_shape_corner_*_corner_family = 0` = `rounded` (READ) |

Per-component radii (the icon button's square 12 dp / pressed 8 dp, the dialog's 28 dp, ...) are the component
sections'. The spec's icon-button page carries its own shape table (INDEX.md: "square 12/12/16/28/28dp, pressed
8/8/12/16/16dp").

### 3.2 Elevation, in dark

| Level | dp | Source |
|---|---|---|
| level0 | 0 | library: `m3_sys_elevation_level0` (READ) |
| level1 | 1 | library: `m3_sys_elevation_level1` (READ) |
| level2 | 3 | library: `m3_sys_elevation_level2` (READ) |
| level3 | 6 | library: `m3_sys_elevation_level3` (READ) |
| level4 | 8 | library: `m3_sys_elevation_level4` (READ) |
| level5 | 12 | library: `m3_sys_elevation_level5` (READ) |

| Component the app uses | Level | Source |
|---|---|---|
| Alert dialog (questions, notices, single-choice lists, one-field editors) | level3, 6 dp | library: `m3_alert_dialog_elevation` (READ) |
| Menu (the four families) | level2, 3 dp | library: `m3_comp_menu_container_elevation` (READ) |
| Snackbar | level3, 6 dp | library: `m3_comp_snackbar_container_elevation` (READ) |
| App bar at rest / lifted on scroll | level0 / level2 (3 dp) | library: `m3_comp_app_bar_container_elevation`, `m3_comp_app_bar_on_scroll_container_elevation` (READ) |
| List item | level0 | library: `m3_comp_list_list_item_container_elevation` (READ) |
| Icon buttons, text buttons (non-elevated) | 0 | library: `m3_btn_elevation 0dp` (READ) |
| Slider thumb | 2 dp | library: `m3_slider_thumb_elevation` (READ) |

What dark does in Material 3: the elevation's tone is a SURFACE ROLE chosen per component (the five surface-container
roles "named based on their level of emphasis", spec: color_roles.txt lines 284 to 354, READ), not an overlay. The
library still carries the Material 2 overlay (`elevationOverlayEnabled true`, overlay color primary, alpha
`(4.5 * ln(elevation_dp + 1) + 2) / 100`), but `ElevationOverlayProvider` applies it only where the background equals
`colorSurface` (library: `ElevationOverlayProvider.compositeOverlayIfNeeded` -> `isThemeSurfaceColor`, the constant
4.5 READ by javap; the formula's form RECALLED), and the components above are painted in surface-container roles, so
NO OVERLAY applies to them. A SHADOW IS STILL DRAWN on Android at those elevations (HWUI's ambient and spot shadows of
the window / view outline); its parameters (`ambientShadowAlpha`, `spotShadowAlpha`, the light's position and radius)
are platform theme values, NOT IN HAND (AOSP `frameworks/base/core/res/res/values/themes_material.xml`, `dimens.xml`).
OPEN 4: whether the custom chrome paints shadows at all, and if so from which numbers.

### 3.3 Motion

Durations (library: `m3_sys_motion_duration_*`, READ; the theme maps `motionDurationShort1` ... to them, READ in
`Base.V14.Theme.Material3.Dark`):

| short1 | short2 | short3 | short4 | medium1 | medium2 | medium3 | medium4 | long1 | long2 | long3 | long4 | extra-long1..4 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 50 | 100 | 150 | 200 | 250 | 300 | 350 | 400 | 450 | 500 | 550 | 600 | 700, 800, 900, 1000 |

Easing curves, cubic Bezier `(x1, y1, x2, y2)` from (0, 0) to (1, 1) (library: `m3_sys_motion_easing_*`, READ):

| Curve | x1 | y1 | x2 | y2 |
|---|---|---|---|---|
| standard | 0.2 | 0 | 0 | 1 |
| standard accelerate | 0.3 | 0 | 1 | 1 |
| standard decelerate | 0 | 0 | 0 | 1 |
| emphasized accelerate | 0.3 | 0 | 0.8 | 0.2 |
| emphasized decelerate | 0.1 | 0.7 | 0.1 | 1 |
| legacy (fast out slow in) | 0.4 | 0 | 0.2 | 1 |
| legacy accelerate | 0.4 | 0 | 1 | 1 |
| legacy decelerate | 0 | 0 | 0.2 | 1 |
| linear | 0 | 0 | 1 | 1 |

EMPHASIZED (the plain one) is a path of two cubics, not one Bezier (library: `m3_sys_motion_easing_emphasized_path_data`,
READ): `M 0,0 C 0.05,0 0.133333,0.06 0.166666,0.4 C 0.208333,0.82 0.25,1 1,1`.

Evaluating a curve in C++: for a cubic with P0 = (0, 0), P1 = (x1, y1), P2 = (x2, y2), P3 = (1, 1),
`B(u) = 3(1-u)^2 u P1 + 3(1-u) u^2 P2 + u^3 P3`; given the time fraction `t`, solve `Bx(u) = t` for `u` in [0, 1]
(Newton from `u = t`, falling back to bisection; `Bx` is monotone for every curve above) and return `By(u)`. For the
emphasized path: if `t <= 0.166666` use the first segment (P0 (0, 0), P1 (0.05, 0), P2 (0.133333, 0.06), P3 (0.166666,
0.4)), else the second (P0 (0.166666, 0.4), P1 (0.208333, 0.82), P2 (0.25, 1), P3 (1, 1)), solving x within the
segment. Android's `PathInterpolator` samples the path into line segments and interpolates linearly between them
(platform, RECALLED, NOT READ: its precision constant); an exact solve differs from it by less than the sampling
error.

Springs (library: `m3_sys_motion_*_spring_*`, READ). The app's theme is `Theme.Material3Expressive.DayNight.NoActionBar`
(port: `apk/res/values/hover.xml`, READ), whose dark base maps `motionSpring*` to the EXPRESSIVE set (library:
`Base.Theme.Material3Expressive.Dark`, READ); plain Material 3 maps them to the STANDARD set.

| Spring | Expressive damping ratio | Expressive stiffness | Standard damping | Standard stiffness |
|---|---|---|---|---|
| fast spatial | 0.6 | 800 | 0.9 | 1400 |
| default spatial | 0.8 | 380 | 0.9 | 700 |
| slow spatial | 0.8 | 200 | 0.9 | 300 |
| fast effects | 1 | 3800 | 1 | 3800 |
| default effects | 1 | 1600 | 1 | 1600 |
| slow effects | 1 | 800 | 1 | 800 |

"Spatial" moves position, size, shape; "effects" moves color and opacity (never overshoots: damping 1).

The spring's closed form (platform: androidx `SpringForce`, dynamicanimation 1.1.0, constants READ by javap; the
formula's form RECALLED, matching the e-powers in its `updateValues` bytecode): mass 1, `w0 = sqrt(stiffness)`,
`z` = damping ratio. With `x` the displacement from the final value and `v` its velocity at the frame's start, after
`dt` seconds:

- `z < 1` (underdamped): `wd = w0 * sqrt(1 - z^2)`, `A = x`, `B = (z * w0 * x + v) / wd`;
  `x' = e^(-z w0 dt) * (A cos(wd dt) + B sin(wd dt))`;
  `v' = e^(-z w0 dt) * ((B wd - z w0 A) cos(wd dt) - (A wd + z w0 B) sin(wd dt))`.
- `z = 1` (critical): `A = x`, `B = v + w0 * x`; `x' = (A + B dt) e^(-w0 dt)`;
  `v' = (B - w0 (A + B dt)) e^(-w0 dt)`.
- It ends when `|x| < valueThreshold` and `|v| < velocityThreshold`, then snaps to the final value:
  `valueThreshold = minimumVisibleChange * 0.75` (`THRESHOLD_MULTIPLIER 0.75`, READ),
  `velocityThreshold = valueThreshold * 62.5` (`VELOCITY_THRESHOLD_MULTIPLIER 62.5`, READ); the minimum visible
  change is 1 px for a length (`MIN_VISIBLE_CHANGE_PIXELS 1.0`), 1/256 for alpha (`0.00390625`), 0.002 for scale,
  0.1 degree for rotation (all READ).

Example: Expressive fast spatial: `w0 = 28.284 rad/s`, `z = 0.6`, `wd = 22.627 rad/s`, envelope `e^(-16.97 t)`.

Which components move how (library, level 2):

| Transition | Motion | Source |
|---|---|---|
| Alert dialog enter | alpha 0 -> 1 and scale 0.8 -> 1 about the center, 400 ms (medium4), emphasized decelerate | library: `MaterialAlertDialog.Material3.Animation` -> `anim/m3_motion_fade_enter.xml` (READ) |
| Alert dialog exit | alpha 1 -> 0, 150 ms (short3), emphasized accelerate | library: `anim/m3_motion_fade_exit.xml` (READ) |
| Dialog scrim | black at 0.32; its fade follows the window's animation | library: `m3_comp_scrim_container_opacity` (READ); the dim layer's own timing: platform, NOT IN HAND |
| Menu (popup) open / close | the platform's popup window transitions; the library sets only the elevation | library: `Widget.Material3.PopupMenu` (READ: `popupElevation` alone); platform `res/transition/popup_window_enter.xml` / `_exit.xml`, NOT IN HAND |
| Snackbar (M3 animation mode fade) | in: alpha 0 -> 1 with scale 0.8 -> 1, out: alpha 1 -> 0; in-duration `motionDurationLong2` (500 ms), out `motionDurationMedium1` (250 ms), easing `motionEasingEmphasizedInterpolator` | library: `Widget.Material3.Snackbar animationMode fade` (READ); `BaseTransientBottomBar` bytecode: attr / default pairs (motionDurationLong2, 250), (motionDurationLong2, 150), (motionDurationMedium1, 75), `ANIMATION_SCALE_FROM_VALUE 0.8` (READ); which field each pair fills inferred from the bytecode order |
| Icon button press morph (corner radius, and a button group's width change) | spring, `motionSpringFastSpatial`, under this theme the Expressive one: damping 0.6, stiffness 800 | library: `MaterialButton.createSpringForce` -> `motionSpringFastSpatial` (READ by javap) |
| App bar lift on scroll | the container color rest -> scrolled over `motionDurationMedium2` (300 ms), `motionEasingStandardInterpolator`; elevation over 150 ms | library: `AppBarLayout` bytecode (`motionDurationMedium2`, `motionEasingStandardInterpolator`, READ); `animator/m3_appbar_state_list_animator.xml`, `app_bar_elevation_anim_duration 150` (READ) |
| Hover fade (every control) | IN 0 -> 8 % linear over 80 ms; OUT an instant drop to 3.2 %, then linear to 0 over 80 ms | port: `HoverLayer.java` head (READ), porting AOSP `RippleDrawable` (`BACKGROUND_OPACITY_DURATION 80`) |
| The press ripple's wave | the platform's ripple (expanding circle in the pressed color) | platform: `RippleDrawable` / `RippleForeground`; its timings NOT read here (the ripple is a component-section question: OPEN 5) |

---

## 4. The icons

### 4.1 How the port gets its drawings

| Fact | Value | Source |
|---|---|---|
| The list | `tools/icons/material_symbols.txt`: `<glyph> outlined|lit|launcher <serves>`, 96 lines of entries | port (READ) |
| The importer | `tools/icons/import_material_symbols.py`, stdlib only, fetches `github.com/google/material-design-icons` at commit `10ecc14790612ca8fd164e3f4ffe9c16fc50d5b7` | port (READ) |
| Style | Material Symbols OUTLINED, weight 400, grade 0, optical size 24 ("the library's default face"); the filled face is the same folder's `FILL 1` file | port: the importer's docstring (READ); grade 0 is implied by the file name carrying no grade suffix (inference) |
| Source files | `symbols/android/<glyph>/materialsymbolsoutlined/<glyph>_24px.xml` (outlined) and `<glyph>_fill1_24px.xml` (filled), copied unchanged | port (READ) |
| Output | `apk/res/drawable/ic_<glyph>.xml`, `ic_<glyph>_filled.xml`, and the selector `ic_<glyph>_toggle.xml` (filled while checked) | port (READ) |
| Counts | 75 distinct key glyphs (outlined faces); 23 of them `lit`, each with a filled face; so 98 key drawings, plus the launcher's `music_note` foreground (a 108 dp layer) and 23 selectors that draw nothing themselves | port: counted from the list and `apk/res/drawable/` (READ: 99 `<vector>` files, 23 `_filled`, 23 `_toggle`) |
| Vector form | `<vector width=24dp height=24dp viewportWidth=960 viewportHeight=960 tint=?attr/colorControlNormal>`, one `<path fillColor=white pathData=...>` each; 15 files `autoMirrored` (irrelevant left to right); one `<group translateX/Y>`, in the launcher layer only | port: `apk/res/drawable/ic_*.xml` (READ) |
| Path grammar in use | ABSOLUTE `M`, `L`, `Q`, `Z` only (counted over every file: 316 M, 1676 L, 1598 Q, 316 Z; no relative command, no cubic, no arc), coordinates in the 960 box with y down from 0 | port (READ, counted) |
| Fill rule | non-zero winding (the vector drawable's default `fillType`; no file sets one) | port (READ: no `fillType` attribute); the default: platform, RECALLED |
| Tint | the drawing's white is replaced by its view's tint (a button's `iconTint`), i.e. the glyph is a coverage mask painted in one role | port: the importer's HEAD comment (READ) |

### 4.2 The pre-port's SVG road (at `f5481a41`)

| Fact | Value | Source |
|---|---|---|
| Files | `assets/icons/*.svg` (79 drawings, Papirus 16 px symbolic, recolored to `currentColor`), `src/gui/svg_icon.{h,cpp}`, `src/gui/icons.{h,cpp}`, `deps/85_resvg.sh`, `tools/icons/import_papirus.py`, `tools/icons/own/*.svg` | `git ls-tree -r f5481a41` (READ) |
| Renderer | RESVG (its C API; Apache-2.0 OR MIT), the full SVG feature set resvg implements, antialiased by tiny-skia | `git show f5481a41:src/gui/svg_icon.h` (READ) |
| Color | `currentColor` bound per call through resvg's user stylesheet `svg { color: #RRGGBB; }`, one parse per (drawing, color) | svg_icon.h, icons.h at f5481a41 (READ) |
| Placement | rasterized at `zoom` device px per user unit, with a sub-pixel phase `dx, dy` in [0, 1) applied as the render's own translation (no resample), cached per (drawing, zoom, color, x phase, y phase in 64ths); ink bounds read off the tree | svg_icon.h (READ) |
| Errors | only malformed SVG refuses the launch | svg_icon.h (READ) |

### 4.3 The cheapest truthful road to Material Symbols on it

The vector drawables' path data is plain SVG path data (absolute M / L / Q / Z), so each drawing becomes an SVG with
NO geometric change: `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 960 960" width="24" height="24"><path
fill="currentColor" d="<pathData>"/></svg>` (non-zero is SVG's default `fill-rule` too). RECOMMENDED: a build-time
(or one-off importer) conversion of the 98 key drawings already in the port's tree (`git show
ae03f145:apk/res/drawable/ic_<glyph>.xml`), which are byte for byte what the glass showed, needs no network, and
feeds resvg unchanged; rewrite `import_papirus.py`'s role with the Material list (`material_symbols.txt`) as its
roster. The alternative, the upstream SVGs at the same pinned commit (`symbols/web/<glyph>/materialsymbolsoutlined/
<glyph>_24px.svg`), is the same outline in a `viewBox="0 -960 960 960"` (y up from -960; RECALLED, NOT READ) and needs
a fetch; it buys nothing. OPEN 6: the importer's form (convert at build from the tagged port tree, or commit the 98
`.svg` files under `assets/icons/`).

What a rasterizer needs to draw them at 24 dp (48 device px) at exact coverage: scale 48 / 960 = 0.05 px per unit,
the glyph's box placed at its exact (fractional) position, fill non-zero, analytic antialiasing (coverage of each
pixel by the filled area). Quadratic Beziers only. Resvg / tiny-skia already does all of this with the phase road
above; a hand rasterizer would need a quadratic flattener plus a coverage scanline (signed-area accumulation), and is
not needed.

---

## 5. Not in hand: one errand for the architect's host

ANSWERED 2026-12-01, after this ledger was written: his host fetched the pages listed below (30, with three sibling
tabs) and the AOSP sources. The sections above that stand on the library's tokens are re-read against them before
anything is built from them (the pass of the chrome against the pages, `ruled_not_built.md`, Owed work); until that pass they stand
as written.

Every page below is missing from the 62 fetched; URLs follow the site's pattern (the INDEX.md's URL notes) and are
RECALLED, NOT VERIFIED (m3.material.io does not load here).

| Page | URL | What the ledger needs from it |
|---|---|---|
| Shape: overview | https://m3.material.io/styles/shape/overview | the shape roles |
| Shape: corner radius scale | https://m3.material.io/styles/shape/corner-radius-scale | the scale's values (to check 3.1, level 2 today) |
| Shape: shape morph | https://m3.material.io/styles/shape/shape-morph | the press morph's rule |
| Elevation: overview | https://m3.material.io/styles/elevation/overview | levels, dark behavior |
| Elevation: applying elevation | https://m3.material.io/styles/elevation/applying-elevation | shadows vs tonal surfaces (OPEN 4) |
| Elevation: tokens | https://m3.material.io/styles/elevation/tokens | the level dp values |
| Motion: overview | https://m3.material.io/styles/motion/overview | Expressive's motion system |
| Motion: overview / how it works (springs) | https://m3.material.io/styles/motion/overview/how-it-works | spatial vs effects springs |
| Motion: easing and duration tokens | https://m3.material.io/styles/motion/easing-and-duration/tokens-specs | durations, curves (3.3, level 2 today) |
| Motion: applying easing and duration | https://m3.material.io/styles/motion/easing-and-duration/applying-easing-and-duration | which curve for enter / exit |
| Motion: transitions | https://m3.material.io/styles/motion/transitions/transition-patterns | dialog, menu, page enter / exit |
| Buttons (common: text buttons) specs | https://m3.material.io/components/buttons/specs | dialog actions, the pages' word buttons |
| Buttons guidelines | https://m3.material.io/components/buttons/guidelines | |
| Radio button specs | https://m3.material.io/components/radio-button/specs | the single-choice dialogs, the Play Mode menu |
| Checkbox specs | https://m3.material.io/components/checkbox/specs | checked menu items (Grid Iterations) |
| Divider specs | https://m3.material.io/components/divider/specs | lines between rows or groups |
| Icons: overview | https://m3.material.io/styles/icons/overview | Material Symbols' axes for the variant |
| Icons: designing icons | https://m3.material.io/styles/icons/designing-icons | the 24 dp grid, live area |
| Icons: applying icons | https://m3.material.io/styles/icons/applying-icons | filled vs outlined for selected |
| Color: how the system works | https://m3.material.io/styles/color/system/how-the-system-works | the scheme's derivation (to confirm 1.1 at level 1) |
| Color: choosing a scheme | https://m3.material.io/styles/color/choosing-a-scheme | TonalSpot's place |
| Color: dynamic color, choosing a source | https://m3.material.io/styles/color/dynamic/choosing-a-source | seed extraction (for the record only) |
| Typography: fonts | https://m3.material.io/styles/typography/fonts | Roboto vs Roboto Flex, axes |
| Typography: applying type | https://m3.material.io/styles/typography/applying-type | which role where |
| Material 3 Expressive overview | https://m3.material.io/blog/building-with-m3-expressive | what Expressive changes across components |
| Layout: spacing | https://m3.material.io/foundations/layout/understanding-layout/spacing | the 4 dp grid, paddings |
| Interaction: selection | https://m3.material.io/foundations/interaction/selection | selected states of rows and toggles |

AOSP / AndroidX sources not in hand (for the platform rows marked RECALLED):
`frameworks/base/core/java/android/content/res/FontScaleConverterFactory.java` (the non-linear tables; explains the
measured 2.1667 px per sp), `frameworks/base/core/java/android/content/res/ColorStateList.java`
(`modulateColorAlpha`), `frameworks/base/core/res/res/transition/popup_window_enter.xml` / `popup_window_exit.xml`
(the menu's motion), `frameworks/base/core/res/res/values/themes_material.xml` and `dimens.xml` (shadow alphas, the
light), `frameworks/base/core/java/android/view/animation/PathInterpolator.java` (sampling precision),
`frameworks/base/graphics/java/android/graphics/drawable/RippleForeground.java` (the press wave's timing),
`frameworks/base/core/java/android/widget/TextView.java` (`setLineHeight` under font scaling).

---

## Open questions

1. surface-container-highest is **33343A** by the rule; the approved mock was painted **33353A** (a one-byte slip in
   `make.py`). Recommendation: take the rule's 33343A (the architect ruled the rule, "Google's own"). Planner's call;
   it is invisible.
2. The font scale `s`: the system's (asked once per sp, as the port does; measured 2.1667 px per sp at 11 / 12 sp, not
   the linear 2.16) or a key of the app's own. The architect's.
3. If an Emphasized label or title is ever used: weight 700 (the spec's weight token, the library) or `wght` 600 (the
   spec's axis token). Not needed while no component of the app wears an Emphasized style.
4. Shadows: Android draws them at the dialog (6 dp), menu (3 dp) and snackbar (6 dp) elevations even in dark; their
   numbers are platform theme values not in hand. Paint none, or fetch the numbers and approximate. Needs the
   elevation pages and the AOSP theme files.
5. The press ripple's wave (an expanding circle) is the platform's, not a spec number: the component sections must
   say whether the custom chrome draws the wave or a plain 10 % pressed layer (the spec's state layer). Recommendation
   to weigh: the spec's layer (level 1) over the platform's wave (level 3).
6. The icons' import road: convert the tagged port tree's 98 drawables to SVG for the pre-port's resvg (recommended),
   or fetch the upstream SVGs.

## Not in hand

The pages and AOSP files listed in section 5; the variable Roboto file's axis ranges (`fvar` of the tablet's
`/system/fonts/Roboto-Regular.ttf`); the tablet's `Configuration.fontScale` as the activity sees it (to explain 2.1667).
