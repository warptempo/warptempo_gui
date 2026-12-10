# The tablet's palette, role by role

THE TABLE OF EVERY THEME COLOR ROLE ON HIS TABLET, as the host's planner read it on 2026-12-03 (Galaxy Tab S10 FE, Android 16 / SDK 36, One UI 8.0.5) and sent it with the reply to Round 12; tracked here since 2026-12-04, the text below as sent. LOOK A ROLE UP HERE BEFORE PICKING IT OR MOCKING IT (`design_as_it_stands.md`, Markers, THE LOOKS). THE VALUES FOLLOW THE WALLPAPER and any change of One UI: the table is a reading, and a re-read that differs is a diff worth his eye (ruled 2026-12-04: the host re-reads it over adb at each arc's end). THE APP ALWAYS WEARS THIS PALETTE, THE TABLET'S OWN THROUGH MATERIAL'S DYNAMIC COLOR, AND NO SETTING NAMES IT (since 2026-12-10, architect: "let's remove the palette option next session"; until then the device config's `palette` had two words, `system`, the default since 2026-12-05, and `material`; `design_as_it_stands.md`, The page, THE GROUND; Google's baseline stands only as the fallback where dynamic color is not available, never on this tablet), and this table is THE APP'S COLORS ON HIS TABLET AS READ THAT DAY, A READING AND NOTHING MORE: NOTHING OF THE APK IS WRITTEN FROM IT. The frozen palette that was written from it (`palette=frozen`, `tools/scheme/frozen_palette.py`, `apk/res/values/frozen_palette.xml`, the APK's reading of 2026-12-03) is gone whole (architect 2026-12-05: "I'm not going to support that or use that actively"); the table stays as what the tablet gives, the colors the app wears, to look a role up in before picking or mocking one.

WHY THIS SHEET: Round 12 02 moved the unselected enabled flag from colorSurfaceContainer to colorSurfaceVariant,
expecting 44464F (mock 42, drawn by Material's rule from the seed). ON THIS TABLET BOTH ROLES ARE 3A3A3D, so
nothing changed on his glass. ONE UI'S DYNAMIC PALETTE IS NOT MATERIAL'S RULE: it keeps Material's names and
fills many of them with other tones (column "seed" is what Material's rule gives from the seed 6076AC, a
reference only: no file of the tree is that scheme; ≠ marks where the tablet differs). A mock or a
choice of role made from the seed's scheme, or from Material's baseline tables, does not predict the glass:
LOOK THE ROLE UP IN THIS TABLE FIRST. SINCE ROUND 15 (architect 2026-12-04) the spec decides and no longer One UI's values: the canvas wears colorSurface (through Round 21 the whole page; from Round 22, architect 2026-12-06, every row of keys and the system's bar beside it a band: under `system`, then the default word, colorSurfaceContainerHighest, the slate, One UI's colorSurfaceContainer having stood on them for part of that day; SINCE ROUND 29, architect 2026-12-07, the whole main page again, its rows and its bars, the bands the pages' foot rows alone, on colorSurfaceContainer, the tablet's own 3A3A3D ("2 use stock"; Ground 01), the navigation bar beside them with them; the slate is the launcher icon's ground alone), and the unselected enabled flag the tonal toggle's colorSecondaryContainer under colorOnSecondaryContainer; the outline-variant role of Round 12 and surface container left the canvas.

HOW IT WAS READ (repeatable by the planner over adb; no app code):
1. THE CHAIN, read in Material Components 1.14.0's own resources (the aar): the library's dynamic overlay
   (ThemeOverlay.Material3.DynamicColors.Dark / .Light, res/values-v31, which MainActivity applies through
   DynamicColors) sets each theme attribute to m3_sys_color_dynamic_dark_<role>; from API 34 that color is
   @android:color/system_<role>_dark (res/values-v34), the framework's own resource, which One UI fills from
   the wallpaper's palette. Below API 34 the library computes the role itself from the palette's tones (v31).
2. THE VALUE, read on the tablet: `adb shell cmd overlay lookup android android:color/system_<role>_dark`
   prints the resolved ARGB (e.g. system_surface_variant_dark -> #ff3a3a3d).
3. THE CHECK against the glass: the captures of both builds read the unselected flag 3A3A3D, the lane 24262E
   (23262E here: a capture's P3 round trip moves a byte), the canvas 17171A, the waveform C0C6DD, the accent
   387AFF, a pair's unlit member 404659: all as the table says.

CAVEATS: the values follow the WALLPAPER (One UI computes the palette from it; a new wallpaper or a palette
picked in Settings changes them, and the app's next launch wears the new ones); re-read the table after such
a change. Hex is authored sRGB as the framework stores it.

WHAT STANDS OUT (dark):
- THE SURFACE LADDER IS NOT MATERIAL'S ORDER: container 3A3A3D and container-high 4D4D52 are LIGHTER and more
  neutral than container-highest 23262E (the slate the rows wore through Round 15's step 10, the one he liked); container-low 252528 and
  surface-bright 252528 equal; container-lowest 010102. Material's rule climbs 0C0E13 .. 33343A in order.
- surface-variant = surface-container = 3A3A3D (Material's rule: 44464F and 1E1F25, apart).
- OUTLINE-VARIANT IS 44464F, MATERIAL'S OWN TONE: the one role that gives mock 42's flag (so the fix).
- on-surface and on-surface-variant are both FCFCFF (Material's rule: E2E2E9 and C5C6D0): text on a flag and the
  ruler's digits read white, not the softer variant gray.
- primary 387AFF in BOTH modes (Material's rule: B0C6FF dark, 475D92 light); on-primary FCFCFF.
- The secondary family (the waveform C0C6DD, a pair's unlit member 404659) and error match the rule to a byte.
- Tertiary is a different hue (EDD8FF lilac against the rule's E0BBDD pink).
- The neutral-cool tones between the lane and the white: 3A3C43 (the disabled flag, a composite), 404659
  (secondary-container, blue-tinted), 44464F (outline-variant), 4D4D52 (container-high, neutral).

| Theme attribute | system color (dark) | TABLET dark | seed dark | TABLET light | seed light | in the app |
|---|---|---|---|---|---|---|
| `colorPrimary` | `system_primary_dark` | 387AFF | B0C6FF **≠** | 387AFF | 475D92 | the accent; a lit key's glyph on the main page (the standard icon button, since Round 29, 2026-12-07); selected flag |
| `colorOnPrimary` | `system_on_primary_dark` | FCFCFF | 152E60 **≠** | FCFCFF | FFFFFF | selected flag text |
| `colorPrimaryInverse` | `system_primary_light` | 387AFF | 475D92 **≠** | 387AFF | B0C6FF |  |
| `colorPrimaryContainer` | `system_primary_container_dark` | 304578 | 2E4578 **≠** | DAE2FF | D9E2FF |  |
| `colorOnPrimaryContainer` | `system_on_primary_container_dark` | DAE2FF | D9E2FF **≠** | 304578 | 2E4578 |  |
| `colorPrimaryFixed` | `system_primary_fixed` | DAE2FF | D9E2FF **≠** | DAE2FF | D9E2FF |  |
| `colorPrimaryFixedDim` | `system_primary_fixed_dim` | B1C5FF | B0C6FF **≠** | B1C5FF | B0C6FF |  |
| `colorOnPrimaryFixed` | `system_on_primary_fixed` | 001847 | 001945 **≠** | 001847 | 001945 |  |
| `colorOnPrimaryFixedVariant` | `system_on_primary_fixed_variant` | 304578 | 2E4578 **≠** | 304578 | 2E4578 |  |
| `colorSecondary` | `system_secondary_dark` | C0C6DD | C0C6DC **≠** | 585E71 | 575E71 | the waveform ink |
| `colorOnSecondary` | `system_on_secondary_dark` | 2A3042 | 293042 **≠** | FCFCFF | FFFFFF | Magnify core |
| `colorSecondaryContainer` | `system_secondary_container_dark` | 404659 | 404659 | DCE2F9 | DCE2F9 | a pair's unlit member; the unselected enabled flag since Round 15; a foot row's lit key's container (Repeat One; the main page's lit keys from Round 22 to Round 29) |
| `colorOnSecondaryContainer` | `system_on_secondary_container_dark` | DCE2F9 | DCE2F9 | 404659 | 404659 | the unselected enabled flag's text since Round 15 |
| `colorSecondaryFixed` | `system_secondary_fixed` | DCE2F9 | DCE2F9 | DCE2F9 | DCE2F9 |  |
| `colorSecondaryFixedDim` | `system_secondary_fixed_dim` | C0C6DD | C0C6DC **≠** | C0C6DD | C0C6DC |  |
| `colorOnSecondaryFixed` | `system_on_secondary_fixed` | 151B2C | 141B2C **≠** | 151B2C | 141B2C |  |
| `colorOnSecondaryFixedVariant` | `system_on_secondary_fixed_variant` | 404659 | 404659 | 404659 | 404659 |  |
| `colorTertiary` | `system_tertiary_dark` | EDD8FF | E0BBDD **≠** | 6B5780 | 725572 |  |
| `colorOnTertiary` | `system_on_tertiary_dark` | 5B4870 | 412742 **≠** | FFF6FF | FFFFFF |  |
| `colorTertiaryContainer` | `system_tertiary_container_dark` | E1C8F8 | 593D5A **≠** | E1C8F8 | FDD7FA |  |
| `colorOnTertiaryContainer` | `system_on_tertiary_container_dark` | 523F67 | FDD7FA **≠** | 523F67 | 593D5A |  |
| `colorTertiaryFixed` | `system_tertiary_fixed` | E1C8F8 | FDD7FA **≠** | E1C8F8 | FDD7FA |  |
| `colorTertiaryFixedDim` | `system_tertiary_fixed_dim` | D3BAEA | E0BBDD **≠** | D3BAEA | E0BBDD |  |
| `colorOnTertiaryFixed` | `system_on_tertiary_fixed` | 3E2C52 | 2A132C **≠** | 3E2C52 | 2A132C |  |
| `colorOnTertiaryFixedVariant` | `system_on_tertiary_fixed_variant` | 5C4871 | 593D5A **≠** | 5C4871 | 593D5A |  |
| `android:colorBackground` | `system_background_dark` | 010102 | 121318 **≠** | F1F1F3 | FAF8FF |  |
| `colorOnBackground` | `system_on_background_dark` | FCFCFF | E2E2E9 **≠** | 010102 | 1A1B20 |  |
| `colorSurface` | `system_surface_dark` | 17171A | 121318 **≠** | FCFCFF | FAF8FF | the canvas's ground (the window, the lane and the waveform); the main page's rows and the system's bars beside them (through Round 21 and again since Round 29, 2026-12-07); a page's status bar, and its navigation bar where it has no foot row |
| `colorOnSurface` | `system_on_surface_dark` | FCFCFF | E2E2E9 **≠** | 010102 | 1A1B20 | playhead, scanner, anchor stem; disabled flag base (10 %/38 %) |
| `colorSurfaceVariant` | `system_surface_variant_dark` | 3A3A3D | 44464F **≠** | E4E4E7 | E1E2EC | unselected enabled flag in Round 12 02 (same as surface-container here) |
| `colorOnSurfaceVariant` | `system_on_surface_variant_dark` | FCFCFF | C5C6D0 **≠** | 010102 | 44464F | flag text; ruler digits; the hover's line and bar, at 8 % |
| `colorSurfaceInverse` | `system_surface_light` | FCFCFF | E2E2E9 **≠** | 17171A | 2F3036 |  |
| `colorOnSurfaceInverse` | `system_on_surface_light` | 010102 | 2F3036 **≠** | FCFCFF | F1F0F7 |  |
| `colorSurfaceBright` | `system_surface_bright_dark` | 252528 | 38393F **≠** | FAF8FF | FAF8FF |  |
| `colorSurfaceDim` | `system_surface_dim_dark` | 121318 | 121318 | DAD9E0 | DAD9E0 |  |
| `colorSurfaceContainer` | `system_surface_container_dark` | 3A3A3D | 1E1F25 **≠** | E4E4E7 | EEEDF4 | THE BANDS SINCE ROUND 29's GROUND 01 (2026-12-07, "2 use stock"): the pages' foot rows, the navigation bar beside them and a foot key's resting container, this column's 3A3A3D (checked on the tablet that day under `system`, the palette the app always wears since 2026-12-10; the baseline's tone, not this column's, was `material`'s and stands only where dynamic color is not available) (earlier: the two bands for part of 2026-12-06, "too bright ... kind of green"; once the unselected flag, through Round 11 and in Round 15's steps 02 to 11) |
| `colorSurfaceContainerLow` | `system_surface_container_low_dark` | 252528 | 1A1B20 **≠** | F1F1F3 | F4F3FA | not worn |
| `colorSurfaceContainerHigh` | `system_surface_container_high_dark` | 4D4D52 | 282A2F **≠** | CCCCCE | E8E7EF |  |
| `colorSurfaceContainerLowest` | `system_surface_container_lowest_dark` | 010102 | 0C0E13 **≠** | FCFCFF | FFFFFF |  |
| `colorSurfaceContainerHighest` | `system_surface_container_highest_dark` | 23262E | 33343A **≠** | E1E2ED | E2E2E9 | THE LAUNCHER ICON'S GROUND ALONE since Round 29's Ground 01 (2026-12-07; the icon wears the platform's dark role in both modes). Earlier, THE BANDS UNDER `system`: from Round 22 (2026-12-06) every row that holds keys and the system's bar beside it, from Round 29's Keys 04 the pages' foot rows alone, the navigation bar beside them and a foot key's resting container, until Ground 01 put them on surface container; Chrome's tab strip wears it too (the rows, the bars and the window wore it through Round 14) |
| `colorOutline` | `system_outline_dark` | A3A3A7 | 8F9099 **≠** | 848487 | 757780 | ruler dots |
| `colorOutlineVariant` | `system_outline_variant_dark` | 44464F | 44464F | C5C6D0 | C5C6D0 | unselected enabled flag from Round 12 through Round 14; no longer on the canvas |
| `colorError` | `system_error_dark` | FFB4AB | FFB4AB | D93E36 | BA1A1A |  |
| `colorOnError` | `system_on_error_dark` | 690005 | 690005 | FCFCFF | FFFFFF |  |
| `colorErrorContainer` | `system_error_container_dark` | 93000A | 93000A | FFDAD6 | FFDAD6 |  |
| `colorOnErrorContainer` | `system_on_error_container_dark` | FFDAD6 | FFDAD6 | 93000A | 93000A |  |

THE RAW PALETTE TONES, for reference (`cmd overlay lookup android android:color/system_<palette>_<tone>`):
| palette | 10 | 50 | 100 | 200 | 300 | 400 | 500 | 600 | 700 | 800 | 900 | 1000 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| accent1 | FEFBFF | EEF0FF | D9E2FF | B8C6EE | 9DABD1 | 8390B6 | 69769B | 505E81 | 394668 | 223050 | 0B1A3A | 000000 |
| accent2 | FEFBFF | EEF0FF | DCE2F9 | C0C6DC | A4ABC1 | 8A90A5 | 70778B | 575E71 | 404659 | 2A3042 | 151B2C | 000000 |
| accent3 | FFFBFF | F9ECFF | EFDBFF | D5BDEC | B9A2D0 | 9E88B4 | 836E99 | 6A567F | 513F66 | 3A284E | 241338 | 000000 |
| neutral1 | FEFBFF | F1F0F6 | E3E2E7 | C7C6CB | ABABB0 | 909095 | 76777C | 5E5E63 | 46464B | 2F3035 | 1A1B20 | 000000 |
| neutral2 | FEFBFF | EFF0FB | E1E2ED | C5C6D0 | A9ABB5 | 8E909A | 757780 | 5C5E67 | 44464F | 2E3038 | 191B23 | 000000 |
