# Resolutions: the ledger's open points, closed by the order of authority

> WRITTEN 2026-12-01 FOR A CUSTOM-DRAWN REBUILD OF THE CHROME THAT WAS LEFT ON 2026-12-02 (`README.md`, read it
> first). What stands is the reading: each Spec table with its sources. A sentence about what "the rebuild" draws,
> a "Round", or "frozen" is that plan's and binds nothing; the chrome is the port's Material components.

The four ledger sections end in open questions. This file closed them, one line each, so that the custom rebuild
could be built from the ledger. "Spec" is Material's written page (level 1), "library" Material Components 1.14.0 (level 2), "platform"
AOSP (level 3). Where a line says "his ruling", it is a standing ruling of the architect's that departs from the spec
and is kept as a recorded departure. The few points only he can close are in the last section.

## Rules that close many points at once

| Rule | Closes |
|---|---|
| THE SPEC'S NUMBER STANDS wherever the spec states one, even where the port showed the library's. | every "port against spec" row of the sections |
| NO TOUCH PADDING ANYWHERE (his ruling of 2026-11-29, in general terms: "we can remove anything that's designed for touch padding"): a control's hit box is its visible container. | the text buttons' 4 dp insets (02 Q7), the pairs' 48 dp minimum (01 Q4), the top bar's 48 dp back button target |
| A HEIGHT THAT HOLDS TEXT IS A MINIMUM: it grows with the text's line box, so any font scale fits. A height that holds only icons is fixed. | list rows, dialogs, the snackbar, the tooltip; the key rows and feet stay fixed |
| A SPEC FIGURE MEASURED AGAINST ITS OWN GRID counts as the spec where no number is printed. | the Expressive list rows, the shape pictograms |
| WHERE THE SPEC CONTRADICTS ITSELF, the token table wins over the figure. | the menu's 44 / 48 dp row, 16 / 12 dp leading space, 12 / 8 dp gap (01 Q7) |
| MOTION THE SPEC DOES NOT STATE is the library's, then the platform's; under the system's "Remove animations" every transition lands at once. | bar tint, dialog and snackbar enter / exit, the press morph, the tooltip's fade |
| NO SHADOW IS DRAWN until the platform's shadow numbers are read; in dark the tonal role already separates the levels. | 00 Q4, 02 Q11, 01 Q9's shadow |

## Foundations (ledger 00)

| Point | Resolution |
|---|---|
| surface-container-highest | `33343A`, the rule's value; the mock's `33353A` was a one-byte slip. |
| The seed | `6076AC` (HCT 269 / 36 / 50) the first of a short menu; `SchemeTonalSpot`, dark, contrast 0, by Material's color utilities ported to C++ and checked against material 1.14.0's output; the wallpaper plays no part. |
| The font scale | the system's, asked as stock text asks it (his ruling of 2026-12-01); on the tablet today 2.167 px per sp. |
| Emphasized title / label weight | not used by any component today; if one comes, the weight token's 700. |
| The press | the pressed state layer at 10 % drawn as the platform draws it, an expanding wave from the pen's point clipped to the control's shape; its numbers from AOSP's source before Round 3. |
| The icons' road | the port's 98 drawings (Material Symbols Outlined, weight 400, optical size 24, the pinned commit) converted once into a compiled path table, filled at the start at the display's density; no resvg. |

## The main page (ledger 01)

| Point | Resolution |
|---|---|
| The press morph's spring | the spec's 0.9 damping / 1400 stiffness, keys and pairs alike. |
| The pairs' members | 40 x 40 dp, all six, the letters centered; outer corners full, inner 8 dp at rest, 4 dp pressed, full when selected; 2 dp between members. |
| A selected pair member while disabled | the selected shape and the filled glyph kept, in the disabled colors. |
| The piece's name | starts 60 dp from the edge, as built (the row is no app bar); Open wears the keys' on-surface-variant. |
| The dirty dot | 6 dp, error role, inside the icon box's top-trailing corner (the spec's place, 8 dp in and 8 dp down from the port's). |
| The menu | Expressive's vertical menu: 16 dp corners, surface-container-low, rows by the token table, a 4 dp hover shape; the selected row a 12 dp tertiary-container fill. Enter and exit: the platform's popup fade until read. |
| The hover name | Body Small 12 sp on inverse-surface, 8 x 4 dp padding, 4 dp corner, 4 dp from its key, below a top-row key and above a bottom-row key, 8 dp from the window's edge; 500 ms hover delay, 150 ms fade, gone 1.5 s after the pen leaves. |
| The hover | as built and measured: in 0 to 8 % over 80 ms, out a drop to 3.2 % then 80 ms. |

## Dialogs, notices, fields (ledger 02)

| Point | Resolution |
|---|---|
| Dialog width | the spec's: 280 dp minimum, 560 dp maximum, sized by content. |
| Dialog maximum height | 56 dp clear of the window's top and bottom; a longer list scrolls inside. |
| A tap on the scrim | cancels at the lift, as a key acts at its click. |
| Scrim | one layer, black at 32 %, under the topmost dialog only. |
| The progress indicator | flat; track, gap and stop each 4 dp; the gap ramps in over the first 1 %. |
| The disabled text button | the library's on-surface pill at the spec's 10 % until the buttons page is read. |
| The choice rows | 48 dp minimum (radio centered 36 dp from the left, text at 72 dp), the radio static; these are the dialog's own rows, not list items. |
| Dividers around a dialog's list | only on the edge that has more content. |
| A long row name | one line, an end ellipsis. |
| The snackbar's place | the app window's bottom anchor, above the bottom row or a page's foot, drawn above the scrim. |
| The one-field dialog | a fixed 560 dp, so typing never resizes it. |
| The focused outline | 3 dp (spec; the port showed the library's 2 dp). |
| The caret | 2 dp, pending the platform's file. |
| The error line | appears at once; 4 dp under the box, inset 16 dp, Body Small, the error icon in the end icon's place. |

## Pages, lists, scrubs (ledger 03)

| Point | Resolution |
|---|---|
| The one-line list row | `10 + max(32, line box of Body Large) + 10`: 52 dp. |
| The two-line row | `10 + Body Large's line + Body Medium's line + 10`: 64 dp at scale 1.00, 68 dp at the tablet's. |
| A row's shape | 4 dp at rest; 16 dp hovered, pressed and selected; the change stands at once (no spring). |
| The lists' side inset | one value for every list: 8 dp, so the lit row's rounding never touches the screen's edge. |
| The top bar | 64 dp, 4 dp padding, the back button 48 dp, the title at 56 dp; surface to surface-container over 300 ms once scrolled; no shadow. |
| The page feet, the score row, the editor row | docked toolbars, all: 64 dp, surface-container, 16 dp at the ends, 8 dp between groups. The presets' and the BPM form's feet rise from 40 to 64 dp (symmetry). |
| The two time labels | one role: Body Large, the bottom row's timestamp's. |
| The scrub | the XS slider by the spec: 16 dp track, 4 x 44 dp handle narrowing to 2 dp when held, 6 dp gap beside the handle, the stop dot 4 dp from the end; the value label the spec's (14 sp, 44 dp tall); no extra inset inside its room. |
| The marker's editor row | a docked toolbar holding the outlined field and the five keys, the keys centered on the field; pinned above the keyboard (the port did not lift it at first: a defect, not a design; fixed since 2026-12-02 by hearing the keyboard's inset on the decor view, proven on the tablet); it rides the keyboard's slide, each frame seated from the platform's insets animation callback on that view (architect 2026-12-02). LEFT 2026-12-03: every editor is the one-field dialog (CLAUDE.md, Surfaces, THE EDITORS). |

## Ruled by the architect, 2026-12-01

| Point | His ruling |
|---|---|
| The keyboard | the system's, through a small bridge ("Agree on the keyboard"). |
| Where the spec changes what the port showed | all taken from the spec ("Accept all"): the plain keys wear their filled face (lamps outlined unlit, filled and accent lit); the menus Expressive's; the hover names 12 sp; a dialog sized by its content; a timed notice 4 s; every page foot 64 dp. |
| Departures from the spec | "within the canvas we apply our own rules, but outside the canvas we do whatever the spec says. And even inside the canvas we try to stick as close as we can, except for things like zoom". So in the chrome: a selected menu row shows a check in its icon's place; a menu of checkable items (Grid Iterations) stays open. |
| The color | a seed run through Material's own rule, `6076AC` the first; not a frozen table. What stands beside the first seed (preset seeds, colors that follow the content, nothing more) is open by his later word ("We don't necessarily need to set a preset ... We don't have to decide on that right now"). |
| Score | its own key on the top row; the three-dot menu holds Settings alone and stays seated in the history view. |
| The density, the font scale, the face | the system's, read at the start, hardcoded nowhere; the hover the one override of Samsung. |

## Ruled by the architect, later the same night

| Point | His ruling |
|---|---|
| The family keys | (2026-12-02, later: the key's own drawing is a glyph NO ITEM OF ITS MENU WEARS, "a different face from all the others": `play_circle`, `layers`, `assignment`) a family key keeps ITS OWN drawing and is LIT AS A LAMP while a member of its menu is lit ("just light it as a lamp if either follow or restrict is on"); the menu keeps Follow and Restrict. The Iterations key the same for Grid Iterations (symmetry). WITHIN THE SPEC, as read again on 2026-12-02 (an earlier wording of this line called it a departure, wrongly): the Menus guidelines say "Choosing a menu option doesn't change the icon generating the menu", which the own drawing satisfies; the Icon buttons guidelines withhold the toggle only from "actions that don't have a selected state, such as an icon button for an overflow menu", and a family with a lit member has one; the spec does not speak of a menu key that reflects its members. Confirmed by him 2026-12-02. He may later retire Follow, making Play Mode a plain Restrict lamp. |
| The three-answer question | the spec: two actions (Discard, Save; the save-failed rung Discard, Retry), Cancel by Back or a tap outside ("Take the spec"). |
| The history dot | ONE PLACE: the Commit key, Save's face in the history view ("one place only for a dot. The commit key"). The History key wears none. Save's own dot on the main page (unsaved against the last save) is a different dot and stays: the planner's reading. |

BUILT ON THE PORT, 2026-12-02 (Round 5; compiled and packaged on a machine with no tablet, not yet on his glass). Standing as rulings built: the plain keys' filled faces (lamps outlined unlit, filled and accent lit); a timed notice's 4 s; every page foot 64 dp (the render player's, the presets' and the BPM page's); the color, the scheme of Material's rule from the seed `6076AC`, set by the theme in dynamic color's place; the family keys, their own drawing lit as a lamp while a member of the menu is lit; the two-action question, Cancel by Back or a tap outside; and one dot, on Save (unsaved changes on the main page, uncommitted changes in the history view), none on the History key. LET BE BY HIS WORD, not built: the menus' Expressive look and the hover names' 12 sp, which the library cannot reach without a component of our own. STILL TO CHECK: a dialog sized by its content (the spec 280 to 560 dp; the library has no attribute for a maximum).

## Open with the architect

1. THE CANVAS'S MARKS: triangles as now, or the classic line and round thumb scaled down (dots on the markers and the
   trim's ends). Mocks in the next session, while the coders work.
