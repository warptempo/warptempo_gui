# The tablet's palette, role by role

THE TABLE OF EVERY THEME COLOR ROLE ON HIS TABLET, as read on 2026-12-11 on Android 17 (SDK 37), One UI 9.0 (build X520XXSBDZK4, Galaxy Tab S10 FE), over adb by `cmd overlay lookup android android:color/<name>`. It was first read on 2026-12-03 under Android 16 / SDK 36, One UI 8.5 (that day's head named it One UI 8.0.5) and sent with the reply to Round 12; tracked here since 2026-12-04; THE 8.5 VALUES THE REST OF THE DOCS CITE ARE KEPT IN THE PARAGRAPH "UNDER ONE UI 8.5" BELOW. ONE UI 9 CHANGED 38 OF THE 46 DARK ROLES (and 34 of the light) AND MOVED TOWARD MATERIAL'S RULE (all 46, both modes, 8.5 beside 9.0 beside the seed: `tmp/s257/palette_reread.txt`). LOOK A ROLE UP HERE BEFORE PICKING IT OR MOCKING IT (`design_as_it_stands.md`, Markers, THE LOOKS). THE VALUES FOLLOW THE WALLPAPER and any change of One UI: the table is a reading, and a re-read that differs is a diff worth his eye (ruled 2026-12-04: the host re-reads it over adb at each arc's end). THE APP ALWAYS WEARS THIS PALETTE, THE TABLET'S OWN THROUGH MATERIAL'S DYNAMIC COLOR, AND NO SETTING NAMES IT (since 2026-12-10, architect: "let's remove the palette option next session"; until then the device config's `palette` had two words, `system`, the default since 2026-12-05, and `material`; `design_as_it_stands.md`, The page, THE GROUND; Google's baseline stands only as the fallback where dynamic color is not available, never on this tablet), and this table is THE APP'S COLORS ON HIS TABLET AS READ THAT DAY, A READING AND NOTHING MORE: NOTHING OF THE APK IS WRITTEN FROM IT. The app followed the update by itself (the palette is read at the launch). The frozen palette that was written from it (`palette=frozen`, `tools/scheme/frozen_palette.py`, `apk/res/values/frozen_palette.xml`, the APK's reading of 2026-12-03) is gone whole (architect 2026-12-05: "I'm not going to support that or use that actively"); the table stays as what the tablet gives, the colors the app wears, to look a role up in before picking or mocking one.

WHY THIS SHEET: Round 12 02 moved the unselected enabled flag from colorSurfaceContainer to colorSurfaceVariant,
expecting 44464F (mock 42, drawn by Material's rule from the seed). UNDER ONE UI 8.5 BOTH ROLES WERE 3A3A3D, so
nothing changed on his glass. ONE UI'S DYNAMIC PALETTE IS NOT MATERIAL'S RULE (One UI 9 is nearer it than 8.5 was, and still not it): it keeps Material's names and
fills many of them with other tones (column "seed" is what Material's rule gives from the seed 6076AC, a
reference only: no file of the tree is that scheme; ≠ marks where the tablet differs). A mock or a
choice of role made from the seed's scheme, or from Material's baseline tables, does not predict the glass:
LOOK THE ROLE UP IN THIS TABLE FIRST. SINCE ROUND 15 (architect 2026-12-04) the spec decides and no longer One UI's values: the canvas wears colorSurface (through Round 21 the whole page; from Round 22, architect 2026-12-06, every row of keys and the system's bar beside it a band: under `system`, then the default word, colorSurfaceContainerHighest, the slate, One UI's colorSurfaceContainer having stood on them for part of that day; SINCE ROUND 29, architect 2026-12-07, the whole main page again, its rows and its bars, the bands the pages' foot rows alone, on colorSurfaceContainer, the tablet's own (3A3A3D under One UI 8.5, 2A2A2D under 9.0; "2 use stock"; Ground 01), the navigation bar beside them with them; the slate was the launcher icon's ground alone, under 8.5 (under 9.0 that role is the neutral 404044, and since 2026-12-12 the icon's ground is colorSurface, the canvas's own)), and the unselected enabled flag the tonal toggle's colorSecondaryContainer under colorOnSecondaryContainer; the outline-variant role of Round 12 and surface container left the canvas.

HOW IT WAS READ (repeatable by the planner over adb; no app code):
1. THE CHAIN, read in Material Components 1.14.0's own resources (the aar): the library's dynamic overlay
   (ThemeOverlay.Material3.DynamicColors.Dark / .Light, res/values-v31, which MainActivity applies through
   DynamicColors) sets each theme attribute to m3_sys_color_dynamic_dark_<role>; from API 34 that color is
   @android:color/system_<role>_dark (res/values-v34), the framework's own resource, which One UI fills from
   the wallpaper's palette. Below API 34 the library computes the role itself from the palette's tones (v31).
2. THE VALUE, read on the tablet: `adb shell cmd overlay lookup android android:color/system_<role>_dark`
   prints the resolved ARGB (e.g. system_surface_variant_dark -> #ff4d4d52 under One UI 9, #ff3a3a3d under 8.5).
3. THE CHECK against the glass. Under 8.5: the captures of both builds read the unselected flag 3A3A3D, the lane 24262E
   (23262E here: a capture's P3 round trip moves a byte), the canvas 17171A, the waveform C0C6DD, the accent
   387AFF, a pair's unlit member 404659, all as the table then said. Under 9.0 (2026-12-11): a capture is sRGB bytes
   under an sRGB tag, and the selected flag reads 94B8FF, the role's own word, on every pixel of its fill
   (`tools/mockup/README.md`).

CAVEATS: the values follow the WALLPAPER (One UI computes the palette from it; a new wallpaper or a palette
picked in Settings changes them, and the app's next launch wears the new ones); re-read the table after such
a change. Hex is authored sRGB as the framework stores it.

WHAT STANDS OUT (dark, One UI 9.0, 2026-12-11):
- THE SURFACE LADDER NOW CLIMBS IN MATERIAL'S ORDER, in neutral tones: container-lowest 17171A, surface (= background = dim) 1D1D20,
  container-low 252528, container 2A2A2D, container-high 343437, container-highest 404044, surface-bright 45454A.
  Material's rule from the seed climbs 0C0E13 .. 33343A, blue-tinted. CONTAINER-HIGHEST IS NO LONGER THE SLATE (23262E under 8.5, which
  stood darker than container and container-high); the launcher icon's ground, that role until 2026-12-12, turned the neutral 404044 with it; since that day the icon's ground is surface, 1D1D20 (Launcher 02).
- surface-variant and outline-variant are both 4D4D52 (Material's rule: 44464F for both), and apart from surface-container 2A2A2D
  (they were one tone, 3A3A3D, under 8.5).
- on-surface E4E4E7 and on-surface-variant CCCCCE are apart and softer than 8.5's white (both were FCFCFF); Material's rule: E2E2E9 and C5C6D0.
  Text on a flag and the ruler's digits read E4E4E7.
- PRIMARY IS A LIGHT TONE in the dark, 94B8FF (Material's rule: B0C6FF; 8.5: 387AFF), under a dark on-primary 1B3B7A (rule 152E60;
  8.5: FCFCFF); primary-container 244EA3. In the light mode primary stays 387AFF and primary-inverse is 94B8FF.
- The secondary family is within a few steps of the rule, no longer a byte match: secondary C1C6D6 (rule C0C6DC), on-secondary 2B3041, secondary-container 3F465F
  (rule 404659), on-secondary-container E0E2EA. Error is FFAAA6 / 6B1F1B / 8C2823 / FFD5D2 (rule FFB4AB / 690005 / 93000A / FFDAD6).
- Tertiary is a muted mauve (tertiary D2C1D2, container 563F56, on-container E8E0E8), where 8.5's was a lilac (EDD8FF, E1C8F8); the fixed roles stay lilac (E1C8F8).
- In the app, from 8.5 to 9.0: the ground 17171A -> 1D1D20; the accent, a lit key's glyph and the selected flag 387AFF -> 94B8FF, its text FCFCFF -> 1B3B7A;
  the waveform ink C0C6DD -> C1C6D6, the Magnify core 2A3042 -> 2B3041; a pair's unlit member and the unselected flag 404659 -> 3F465F, its text
  DCE2F9 -> E0E2EA; the ruler's digits and every on-surface text FCFCFF -> E4E4E7; a page's foot band (surface container) 3A3A3D -> 2A2A2D; Save's dot
  (error) FFB4AB -> FFAAA6; the launcher icon's ground 23262E -> 404044 (the launcher redrew the icon at the next install: a neutral grey ground under a grey note in the dock; SINCE 2026-12-12 THE ICON'S GROUND IS SURFACE, 1D1D20, shown by One UI's dark launcher about 10 % dimmed, 1B1B1E, under the note CCCCCE shown B8B8BA).

UNDER ONE UI 8.5 (read 2026-12-03; the values the rest of the docs cite): the surface ladder was NOT in Material's order: container 3A3A3D and container-high 4D4D52 were LIGHTER and more
neutral than container-highest 23262E (the slate the rows wore through Round 15's step 10, the one he liked); container-low 252528 and surface-bright 252528 equal;
container-lowest and background 010102; surface and the canvas's ground 17171A; surface-dim 121318. surface-variant = surface-container = 3A3A3D (Material's rule: 44464F and 1E1F25, apart).
OUTLINE-VARIANT WAS 44464F, MATERIAL'S OWN TONE: the one role that gives mock 42's flag (so the fix). on-surface and on-surface-variant were both FCFCFF (Material's rule: E2E2E9 and C5C6D0): text on a flag and the
ruler's digits read white, not the softer variant gray. Primary was 387AFF in BOTH modes (Material's rule: B0C6FF dark, 475D92 light); on-primary FCFCFF. The secondary family (the waveform C0C6DD, on-secondary 2A3042,
a pair's unlit member and the secondary container 404659, on-container DCE2F9) and error (FFB4AB) matched the rule to a byte. Tertiary was a different hue (EDD8FF lilac against the rule's E0BBDD pink). The neutral-cool tones between the lane
and the white: 3A3C43 (the disabled flag, a composite), 404659 (secondary-container, blue-tinted), 44464F (outline-variant), 4D4D52 (container-high, neutral). Outline A3A3A7 (the same under 9.0). The lane read 24262E and the launcher icon's ground 23262E.

| Theme attribute | system color (dark) | TABLET dark (9.0) | seed dark | TABLET light (9.0) | seed light | in the app |
|---|---|---|---|---|---|---|
| `colorPrimary` | `system_primary_dark` | 94B8FF | B0C6FF **≠** | 387AFF | 475D92 | the accent; a lit key's glyph on the main page (the standard icon button, since Round 29, 2026-12-07); selected flag |
| `colorOnPrimary` | `system_on_primary_dark` | 1B3B7A | 152E60 **≠** | FCFCFF | FFFFFF | selected flag text |
| `colorPrimaryInverse` | `system_primary_light` | 387AFF | 475D92 **≠** | 94B8FF | B0C6FF |  |
| `colorPrimaryContainer` | `system_primary_container_dark` | 244EA3 | 2E4578 **≠** | D6E3FF | D9E2FF |  |
| `colorOnPrimaryContainer` | `system_on_primary_container_dark` | D6E3FF | D9E2FF **≠** | 244EA3 | 2E4578 |  |
| `colorPrimaryFixed` | `system_primary_fixed` | C1CEF7 | D9E2FF **≠** | C1CEF7 | D9E2FF |  |
| `colorPrimaryFixedDim` | `system_primary_fixed_dim` | B3C0E8 | B0C6FF **≠** | B3C0E8 | B0C6FF |  |
| `colorOnPrimaryFixed` | `system_on_primary_fixed` | 243152 | 001945 **≠** | 243152 | 001945 |  |
| `colorOnPrimaryFixedVariant` | `system_on_primary_fixed_variant` | 414E70 | 2E4578 **≠** | 414E70 | 2E4578 |  |
| `colorSecondary` | `system_secondary_dark` | C1C6D6 | C0C6DC **≠** | 545D7D | 575E71 | the waveform ink |
| `colorOnSecondary` | `system_on_secondary_dark` | 2B3041 | 293042 **≠** | FCFCFF | FFFFFF | Magnify core |
| `colorSecondaryContainer` | `system_secondary_container_dark` | 3F465F | 404659 **≠** | E0E2EA | DCE2F9 | a pair's unlit member; the unselected enabled flag since Round 15; a foot row's lit key's container (Repeat One; the main page's lit keys from Round 22 to Round 29) |
| `colorOnSecondaryContainer` | `system_on_secondary_container_dark` | E0E2EA | DCE2F9 **≠** | 3F465F | 404659 | the unselected enabled flag's text since Round 15 |
| `colorSecondaryFixed` | `system_secondary_fixed` | DCE2F9 | DCE2F9 | DCE2F9 | DCE2F9 |  |
| `colorSecondaryFixedDim` | `system_secondary_fixed_dim` | CED4EB | C0C6DC **≠** | CED4EB | C0C6DC |  |
| `colorOnSecondaryFixed` | `system_on_secondary_fixed` | 383F51 | 141B2C **≠** | 383F51 | 141B2C |  |
| `colorOnSecondaryFixedVariant` | `system_on_secondary_fixed_variant` | 555B6E | 404659 **≠** | 555B6E | 404659 |  |
| `colorTertiary` | `system_tertiary_dark` | D2C1D2 | E0BBDD **≠** | 735472 | 725572 |  |
| `colorOnTertiary` | `system_on_tertiary_dark` | 3B2B3B | 412742 **≠** | FCFCFF | FFFFFF |  |
| `colorTertiaryContainer` | `system_tertiary_container_dark` | 563F56 | 593D5A **≠** | E8E0E8 | FDD7FA |  |
| `colorOnTertiaryContainer` | `system_on_tertiary_container_dark` | E8E0E8 | FDD7FA **≠** | 563F56 | 593D5A |  |
| `colorTertiaryFixed` | `system_tertiary_fixed` | E1C8F8 | FDD7FA **≠** | E1C8F8 | FDD7FA |  |
| `colorTertiaryFixedDim` | `system_tertiary_fixed_dim` | D3BAEA | E0BBDD **≠** | D3BAEA | E0BBDD |  |
| `colorOnTertiaryFixed` | `system_on_tertiary_fixed` | 3E2C52 | 2A132C **≠** | 3E2C52 | 2A132C |  |
| `colorOnTertiaryFixedVariant` | `system_on_tertiary_fixed_variant` | 5C4871 | 593D5A **≠** | 5C4871 | 593D5A |  |
| `android:colorBackground` | `system_background_dark` | 1D1D20 | 121318 **≠** | F8F8FA | FAF8FF |  |
| `colorOnBackground` | `system_on_background_dark` | E4E4E7 | E2E2E9 **≠** | 252528 | 1A1B20 |  |
| `colorSurface` | `system_surface_dark` | 1D1D20 | 121318 **≠** | F8F8FA | FAF8FF | the canvas's ground (the window, the lane and the waveform); THE LAUNCHER ICON'S GROUND, the dark value in both modes (since 2026-12-12, Launcher 02); the main page's rows and the system's bars beside them (through Round 21 and again since Round 29, 2026-12-07); a page's status bar, and its navigation bar where it has no foot row |
| `colorOnSurface` | `system_on_surface_dark` | E4E4E7 | E2E2E9 **≠** | 252528 | 1A1B20 | playhead, scanner, anchor stem; disabled flag base (10 %/38 %) |
| `colorSurfaceVariant` | `system_surface_variant_dark` | 4D4D52 | 44464F **≠** | E4E4E7 | E1E2EC | unselected enabled flag in Round 12 02 (under One UI 8.5 the same as surface-container; apart under 9.0) |
| `colorOnSurfaceVariant` | `system_on_surface_variant_dark` | CCCCCE | C5C6D0 **≠** | 4D4D52 | 44464F | flag text; ruler digits; the hover's line and bar, at 8 % |
| `colorSurfaceInverse` | `system_surface_light` | F8F8FA | E2E2E9 **≠** | 1D1D20 | 2F3036 |  |
| `colorOnSurfaceInverse` | `system_on_surface_light` | 252528 | 2F3036 **≠** | E4E4E7 | F1F0F7 |  |
| `colorSurfaceBright` | `system_surface_bright_dark` | 45454A | 38393F **≠** | F8F8FA | FAF8FF |  |
| `colorSurfaceDim` | `system_surface_dim_dark` | 1D1D20 | 121318 **≠** | DDDDDF | DAD9E0 |  |
| `colorSurfaceContainer` | `system_surface_container_dark` | 2A2A2D | 1E1F25 **≠** | EFEFF1 | EEEDF4 | THE BANDS SINCE ROUND 29's GROUND 01 (2026-12-07, "2 use stock"): the pages' foot rows, the navigation bar beside them and a foot key's resting container, this column's 2A2A2D (One UI 8.5's was 3A3A3D, checked on the tablet on 2026-12-07 under `system`, the palette the app always wears since 2026-12-10; the baseline's tone, not this column's, was `material`'s and stands only where dynamic color is not available) (earlier: the two bands for part of 2026-12-06, "too bright ... kind of green"; once the unselected flag, through Round 11 and in Round 15's steps 02 to 11) |
| `colorSurfaceContainerLow` | `system_surface_container_low_dark` | 252528 | 1A1B20 **≠** | F3F3F5 | F4F3FA | not worn |
| `colorSurfaceContainerHigh` | `system_surface_container_high_dark` | 343437 | 282A2F **≠** | E9E9EC | E8E7EF |  |
| `colorSurfaceContainerLowest` | `system_surface_container_lowest_dark` | 17171A | 0C0E13 **≠** | FFFFFF | FFFFFF |  |
| `colorSurfaceContainerHighest` | `system_surface_container_highest_dark` | 404044 | 33343A **≠** | E4E4E7 | E2E2E9 | NO SURFACE OF THE APP AND NOT THE LAUNCHER ICON since 2026-12-12 (Launcher 02: the icon's ground is colorSurface). THE LAUNCHER ICON'S GROUND ALONE from Round 29's Ground 01 (2026-12-07) until then (the slate 23262E under One UI 8.5, the neutral 404044 under 9.0). Earlier, THE BANDS UNDER `system`: from Round 22 (2026-12-06) every row that holds keys and the system's bar beside it, from Round 29's Keys 04 the pages' foot rows alone, the navigation bar beside them and a foot key's resting container, until Ground 01 put them on surface container; Chrome's tab strip wears it too (the rows, the bars and the window wore it through Round 14) |
| `colorOutline` | `system_outline_dark` | A3A3A7 | 8F9099 **≠** | 848487 | 757780 | ruler dots |
| `colorOutlineVariant` | `system_outline_variant_dark` | 4D4D52 | 44464F **≠** | CCCCCE | C5C6D0 | unselected enabled flag from Round 12 through Round 14 (under 8.5 the seed's own 44464F, the one role that gave mock 42's flag); no longer on the canvas |
| `colorError` | `system_error_dark` | FFAAA6 | FFB4AB **≠** | D93E36 | BA1A1A |  |
| `colorOnError` | `system_on_error_dark` | 6B1F1B | 690005 **≠** | FCFCFF | FFFFFF |  |
| `colorErrorContainer` | `system_error_container_dark` | 8C2823 | 93000A **≠** | FFD5D2 | FFDAD6 |  |
| `colorOnErrorContainer` | `system_on_error_container_dark` | FFD5D2 | FFDAD6 **≠** | 8C2823 | 93000A |  |

THE RAW PALETTE TONES, for reference (`cmd overlay lookup android android:color/system_<palette>_<tone>`; read 2026-12-03 under One UI 8.5, not re-read on 9.0):
| palette | 10 | 50 | 100 | 200 | 300 | 400 | 500 | 600 | 700 | 800 | 900 | 1000 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| accent1 | FEFBFF | EEF0FF | D9E2FF | B8C6EE | 9DABD1 | 8390B6 | 69769B | 505E81 | 394668 | 223050 | 0B1A3A | 000000 |
| accent2 | FEFBFF | EEF0FF | DCE2F9 | C0C6DC | A4ABC1 | 8A90A5 | 70778B | 575E71 | 404659 | 2A3042 | 151B2C | 000000 |
| accent3 | FFFBFF | F9ECFF | EFDBFF | D5BDEC | B9A2D0 | 9E88B4 | 836E99 | 6A567F | 513F66 | 3A284E | 241338 | 000000 |
| neutral1 | FEFBFF | F1F0F6 | E3E2E7 | C7C6CB | ABABB0 | 909095 | 76777C | 5E5E63 | 46464B | 2F3035 | 1A1B20 | 000000 |
| neutral2 | FEFBFF | EFF0FB | E1E2ED | C5C6D0 | A9ABB5 | 8E909A | 757780 | 5C5E67 | 44464F | 2E3038 | 191B23 | 000000 |
