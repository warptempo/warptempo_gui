# The spec pass over the chrome, 2026-12-07: the three legs' findings and what became of each

A RECORD, NOT A PLAN. Nothing here is a go: a finding OPEN WITH HIM is a question for him, never an instruction
(`../../ruled_not_built.md`, section 3, holds what is open; `../../stock_deviations.md` holds what is recorded).

WHAT THE PASS WAS. His go in advance at session 225's end (architect 2026-12-07: "ok to do the spec pass over
chrome"), made in session 226 the same day, READ-ONLY: no code was written for it. Every surface of the chrome was
set against MATERIAL'S WRITTEN SPEC PAGES, in three legs, each a study agent's table of every property of every
component the leg names: the written spec (level 1, each value with the page and line it was read on, a figure's
number from the PDF's page) beside the library's default (Material Components for Android 1.14.0, level 2, each
style followed to its parent) beside ours (the owner's file and line) beside the glass (a capture of the tablet,
palette `system`, dark, device px read as dp = px / 2, colors through the color road's `srgb`). The planner
re-read each finding at the spec's own text before giving it a status. LEG A is the main page (the keys, the two
rows, the pairs, Save's dot, the hover names, the timestamp and the update's indicator, their states and motion);
LEG B the dialogs, the notices and the fields (the questions, the progress dialog, the snackbar, the one-field
editor, the value list); LEG C the pages, the lists, the feet and the scrubs (the top bar, the list item, the foot
row and its keys, the slider, the score's page, the pages' motion). Each leg's file is copied here whole, as its
agent wrote it.

THE GLASS. Captured on the tablet that day for the pass: the main page, Settings, Projects, Presets, the render
player, the score viewer, two value lists, the one-field editor, a question, a snackbar. NOT CAPTURED: the BPM
form (its key greyed), the progress dialog, an acknowledged notice, any hovered or pressed state, a tooltip, a page
mid-transition (the full list of the captures that would settle a row closes this file).

## The classes (each leg classed every row by one)

- MATCH: spec, library and ours agree.
- RECORDED: we differ and `stock_deviations.md` has the line.
- CLOSED: we differ and he closed it (a section of `closed_questions.md`).
- MISS: the spec states a value, the library gives that value by a style, an attribute or a component it ships,
  and ours differs with no recorded line.
- LOOK: we differ in something the eye sees (a shape, a color role, a spacing, a motion, an arrangement) that is
  not a plain miss of a stated number: it would go to him as a picture, a full-frame mock of ours beside the spec's.
- LIB≠SPEC: the library's default differs from the written spec and ours follows the library; said with whether
  the library ships any means to reach the spec's value; reachable only by a custom view, it is LIB≠SPEC,
  UNREACHABLE (no custom component is built to reach the spec).
- SILENT: the spec says nothing for something we show (the nearest analog we took named).
- USE: a rule of use from a guidelines or accessibility page that our use of the component breaks or stretches.

Not classed: the touch target's removal, the hover layer and anything else already recorded beyond their one row;
the canvas; One UI's palette values; a hardware keyboard, focus rings and traversal order (closed).

## The counts (rows of each leg's tables, from its Summary)

| Leg | File | MATCH | RECORDED | CLOSED | MISS | LOOK | LIB≠SPEC | SILENT | USE | Not settled |
|---|---|---|---|---|---|---|---|---|---|---|
| A, the main page | `leg_A_main_page.md` | 48 | 17 | 6 | 1 | 1 | 9 | 8 | 7 | 1 |
| B, dialogs, notices, fields | `leg_B_dialogs_notices_fields.md` | 68 | 13 | 4 | 0 | 0 | 11 | 11 | 7 | 3 |
| C, pages, lists, scrubs | `leg_C_pages_lists_scrubs.md` | 61 | 30 | 5 | 1 | 2 | 7 | 6 | 9 (8 findings) | 4 |

## What became of each finding

Numbered as each leg's Summary numbers them. BUILT: landed, its commit named. RECORDED: given its line in
`stock_deviations.md` in this session's docs. CLOSED: he had closed it already. SETTLED: no difference stands.
LET BE: left as stock has it, told to him where so marked. OPEN WITH HIM: a question for him, not built; "the
small list" is the set of small differences put to him as one list. OWED A CAPTURE: inferred, not seen on the
glass.

LEG A, the main page:

1. The dot's seat: BUILT, `58c8549e` (Keys 05).
2. No accessibility label on any key, pair member or the badge: OPEN WITH HIM (one question for the whole chrome,
   with B 12, B 13, C 9).
3. The platform's tooltip against Material's plain tooltip, seven properties: RECORDED.
4. The pairs do not span the row: RECORDED.
5. Icon grade: BUILT, `330d13ea` (Icons 01).
6. The timestamp's digits not asked to be tabular: OPEN WITH HIM (the small list).
7. The dot's use: RECORDED.
8. A disabled pair member's container, 0.12 against 0.10: OPEN WITH HIM (the small list).
9. A key greyed under the hovering pen keeps its hover layer: OPEN WITH HIM (the small list).
10. The letter members carry a label and a tooltip: LET BE (the tooltip names the act, the letter does not).

LEG B, the dialogs, notices and fields:

1. A value list commits at the tap with Cancel alone: OPEN WITH HIM.
2. The progress dialog's one action is Cancel: RECORDED.
3. A dialog's width: SETTLED, no difference (470 and 532 dp on the glass, inside the spec's 280 to 560 dp; the item
   TO CHECK of `ruled_not_built.md` closes).
4. The space above and below a dialog's buttons, 18 against 24 dp: RECORDED (the library's stands).
5. The checked radio secondary, not primary: OPEN WITH HIM (mock pushed).
6. The field's focused outline, 2 against 3 dp: OPEN WITH HIM (mock pushed).
7. The snackbar's enter and exit: RECORDED.
8. A seven-row value list scrolls by 4 dp: LET BE (stock's own scroll; told to him).
9. The value list's row text on-surface-variant: OPEN WITH HIM (the small list).
10. The divider at a scrolling dialog list: RECORDED (the library's stands).
11. A snackbar raised while a dialog stands (inferred, not captured): OWED A CAPTURE.
12. and 13. No accessibility label on the progress indicator and the titleless dialogs: OPEN WITH HIM (with A 2).
14. A refusal's error line moves the editor's layout: LET BE (the library's behavior; told to him).
15. A disabled text button's container, 0.12 against 0.10: OPEN WITH HIM (the small list).
16. The error line's announcement: OPEN WITH HIM (with A 2).
17. The dialog's enter and exit: CLOSED (as the leg says).

LEG C, the pages, lists, feet and scrubs:

1. The presets' and the BPM form's foot ends, 4 dp against the toolbar's 16: RECORDED.
2. The foot rows' keys abut: RECORDED.
3. Two disabled word keys show touching grey pills; the word keys wear the theme's text button and not the
   toolbar's: OPEN WITH HIM (mocks pushed).
4. The scrub seeks at the drop: RECORDED.
5. A lit row told by color alone: RECORDED.
6. Rows that act stay lit: RECORDED.
7. The slider's gap, 4 against 6 dp: OPEN WITH HIM (the small list).
8. The pages' motion, 450 ms both ways: CLOSED (his "re: transition, good, keep.").
9. No accessibility label on the feet's glyph keys and the scrub: OPEN WITH HIM (with A 2).
10. Page actions in a docked band: RECORDED.
11. Render a text button: OPEN WITH HIM (a mock pushed: Render the one filled button).
12. The page scrub's ticks (inferred): OWED A CAPTURE.
13. A disabled word key's container, 0.12: OPEN WITH HIM (with C 3).
14. A lit row's icon under hover: OPEN WITH HIM (the small list).
15. The back arrow's tint: OPEN WITH HIM (the small list).
16. A selected and disabled row's container: OPEN WITH HIM (the small list).
17. Reduced motion: LET BE (the platform's own switch).

## The captures not taken (the three legs' Not read / not settled sections, merged)

Each would settle a row the legs left "not captured" or "not settled":

- THE MAIN PAGE: a hovering stylus over a top-row key and a bottom-row key (the tooltip's box, colors, corner,
  padding, gap and side, with a timed capture after leaving); hover over a lit key (Magnify) and over a pair member
  (Target); a held press on a key (the tablet's ripple and the press morph); a capture under a question, an editor
  or the progress page (a disabled pair member's container, 12 % against 10 %); the update's indicator showing; a
  screen recording of the timestamp during a play (whether its digits shift); the history view.
- THE DIALOGS AND NOTICES: the progress dialog during a batch (its bar, track, stop indicator, colors, the 16 and
  8 dp steps, the count's type, the card's width); an acknowledged notice, one card and two (width, the one
  action's seat, the message's lines); a snackbar on the main page (its seat above the bottom row, its width); a
  snackbar raised while a question or an editor stands (whether it is drawn inside the card over the buttons); the
  editor after a refused commit (the error line and icon, the stroke and label in error, the dialog's growth); the
  value list's Cancel disabled, if the model can produce it; a press held on a dialog button and on a value-list
  row, a stylus hovering each; the enter and exit of a question and of a snackbar, recorded.
- THE PAGES: Settings scrolled down (the lifted bar's surface container, any shadow, the color's animation); a
  stylus hovering a lit row on Projects or Renders, a press held on a lit and on an unlit row (the selected-hover
  icon color, the hovered and pressed corners, the ripple); the BPM form page (its two-line rows, a lit field row,
  Render enabled and greyed); the score's page scrub on the page road (how many stop dots the stepped slider
  draws); the scrub's knob held on Renders while a render plays (the pressed 2 dp handle, the value label, the
  gap); a page opened and left, recorded (the slide, the fades, the foot's band); the Presets page with a preset lit
  (Save, Rename and Delete enabled; a pressed word key's 8 dp morph); a disabled lit row, if any model can produce
  one.
- EVERY SURFACE under `material` and in light mode (where `system` makes on-surface and on-surface-variant one
  value: the back arrow's tint, the supporting text, the value list's row text; the checked radio's secondary
  against primary).

PATHS UNDER `tmp/` IN THE THREE LEGS' FILES are the planning machine's working copies (the spec's pages, the
library's unpacked AAR, the AOSP files fetched, the captures of `tmp/s226/cap/`, the legs' scratch), as in every
file of `spec_as_read/` (its README); `tmp/` is not tracked.
