# Ledger 02: the dialogs, the notices and the text fields

> WRITTEN 2026-12-01 FOR A CUSTOM-DRAWN REBUILD OF THE CHROME THAT WAS LEFT ON 2026-12-02 (`../README.md`, read it
> first). What stands is the reading: each Spec table with its sources. A sentence about what "the rebuild" draws,
> a "Round", or "frozen" is that plan's and binds nothing; the chrome is the port's Material components.

Scope: the basic dialog (questions, the acknowledged notice), the progress page, the text button, the single-choice
dialog (the project picker, a value list), the snackbar (a timed notice), the outlined text field in the one-field
dialog, and what the marker's editor row shares of the field. The system keyboard is out of scope.

Conventions of this file:
- Units: dp for lengths, sp for type (the tablet: 2 device px per dp; the system's font scale 1.08, so a text's
  px size is sp x 2 x 1.08). "Glass" numbers are device px from the `uiautomator` dumps in `tmp/reply_ppp/set/`,
  halved for dp, or measured in the PNGs with a pure-Python decoder (geometry only, no colors).
- Colors are ROLES (Google's TonalSpot, dark). The spec's token tables print the light baseline's hex; each hex is
  mapped to its role here by the baseline light scheme (#6750A4 primary, #49454F on-surface-variant, #1D1B20
  on-surface, #79747E outline, #B3261E error, #8C1D18 on-error-container, #625B71 secondary, #ECE6F0
  surface-container-high, #322F35 inverse-surface, #F5EFF7 inverse-on-surface, #D0BCFF inverse-primary, #E8DEF8
  secondary-container). Where the page itself names the role (its "color roles" list), that is cited.
- Citations: `spec: <file> p.<n>` (PDF page) or `spec: <file>.txt` (text/token table), `library: <resource>`
  (Material Components 1.14.0, or AppCompat 1.7.0 where named), `platform: <class>` with "read" or "recalled, not
  read", `glass: <capture>`, `port: <file>`.
- Type roles (spec: typography_type-scale-tokens.txt, read): Headline Small 24 sp / 32 sp line / 400 / 0 tracking;
  Body Large 16 / 24 / 400 / 0.5; Body Medium 14 / 20 / 400 / 0.25; Body Small 12 / 16 / 400 / 0.4; Label Large
  14 / 20 / 500 / 0.1. The face is the system's (the foundations ledger owns it).
- State layers (spec: states_state-layers.txt, read): hover 8 %, focus 10 %, press 10 %, drag 16 %; disabled
  content 38 %. The app has no keyboard focus, so focus never shows.
- THE HOVER MOTION used for every hovered control below is the port's ruled one (architect 2026-12-01;
  `HoverLayer.java`'s head, read): IN, the layer's opacity from 0 to 8 % over 80 ms, linear, restarted from 0 at
  every state change while hovered; OUT, an instant drop to 3.2 %, then 80 ms linear to 0; a pen's press is an
  exit; under "Remove animations" every run ends at once. Called "the hover motion" below.

---

## 1. The basic dialog (a question; the acknowledged notice)

### Where the app uses it
- A QUESTION (CLAUDE.md "Surfaces": A QUESTION IS MATERIAL'S ALERT DIALOG AT ITS DEFAULTS; port: `ModalSurface.java`):
  no title, the question as the message, two or three text buttons in the answer table's order: affirmative at the
  right end, Cancel on its left, a third answer at the far left. glass: `05_question_three_answers` ("Save unsaved
  changes?" [Discard] ... [Cancel] [Save], standing over the project picker).
- THE ACKNOWLEDGED NOTICE (port: `NoticeSurface.java`): the same dialog, no title, the critical cards' sentences as
  the message, one a line (joined by a newline, newest first), ONE button, the platform's OK. Not captured (none
  could be raised honestly; `NOTES.md` item 7).
- The single-choice dialog (section 4), the progress page (section 2) and the one-field editor dialog (section 6)
  are this container with other content.

### Spec

| Element | Value | Source |
|---|---|---|
| Container width | Min 280 dp, max 560 dp; dynamic between | spec: dialogs_specs p.9 (table), read |
| Container height | Dynamic (grows with content) | spec: dialogs_specs p.9, read |
| Container shape | 28 dp corner radius, all four corners, no state change | spec: dialogs_specs p.9, read |
| Padding top / left / right / bottom | 24 dp | spec: dialogs_specs p.9, read |
| Title (headline) to body | 16 dp | spec: dialogs_specs p.10, read |
| Icon to title | 16 dp (the app shows no icon) | spec: dialogs_specs p.10, read |
| Body to actions | 24 dp | spec: dialogs_specs p.10, read |
| Between buttons | 8 dp | spec: dialogs_specs p.9, read |
| What "actions" measures to | The 40 dp button containers: in the padding figure the action band is about 40 dp tall (28 px of a 0.67 px/dp figure) with 24 dp below it and 24 dp between it and the body | spec: dialogs_specs p.9 figure, read (measured off the figure, approximate) |
| Alignment without icon | Start-aligned (title and body) | spec: dialogs_specs p.9, read |
| Container color | surface-container-high | spec: dialogs_specs p.8 (role list item 1), read |
| Container elevation | A token whose value is shown only as a picture; no number | spec: dialogs_specs p.2, read |
| Surface tint layer | Flagged deprecated (warning sign) in the table | spec: dialogs_specs p.2, read |
| Headline | Headline Small (24/32/400/0), on-surface | spec: dialogs_specs_tokens.txt "Enabled / Headline"; p.8 role 3, read |
| Supporting text (the message) | Body Medium (14/20/400/0.25), on-surface-variant | spec: dialogs_specs_tokens.txt "Enabled / Supporting text"; p.8 role 4, read |
| Action label | Label Large (14/20/500/0.1), primary, in every state (enabled, hovered, focused, pressed) | spec: dialogs_specs_tokens.txt "Enabled / Label text", "Hovered", "Pressed", read |
| Action state layer | primary at 0.08 hovered, 0.10 focused, 0.10 pressed | spec: dialogs_specs_tokens.txt, read |
| Divider (optional) | 1 dp, color token #79747E = outline (both rows flagged with a warning sign) | spec: dialogs_specs_tokens.txt "Enabled / Divider", read |
| Scrim | Role "Scrim" (no opacity stated on the page) | spec: dialogs_specs p.8 role 6, read |
| Number of actions | "Dialogs should contain a maximum of two actions"; a single action only if it is an acknowledgement; "Providing a third action ... is not recommended" | spec: dialogs_guidelines.txt "Buttons", read |
| Action order | Trailing-aligned; the confirmation button closest to the edge; dismissive left of confirming; stacked when long: confirming above dismissive | spec: dialogs_guidelines.txt "Buttons", read |
| Headline length | May wrap to a second line, may be truncated | spec: dialogs_guidelines.txt "Headline", read |
| Scrolling | Title pinned at top, buttons pinned at bottom, content scrolls between; the background never scrolls with it | spec: dialogs_guidelines.txt "Scrolling", read |
| Position on large screens | Modal above a scrim; may be custom-placed "respecting a 56dp margin from the edges of the screen" | spec: dialogs_guidelines.txt "Expanded breakpoint", read |
| Motion | "an enter and exit transition pattern" (video; no numbers) | spec: dialogs_guidelines.txt "Appearing", read |
| Dismissal | Retains focus until dismissed or acted on; Escape closes (keyboard table) | spec: dialogs_guidelines.txt, dialogs_accessibility.txt, read |

### Library (where the spec is silent or differs)

| Item | Value | Source |
|---|---|---|
| Container color | `?attr/colorSurfaceContainerHigh` | library: macro `m3_comp_dialog_container_color` (agrees) |
| Corner | 28 dp (`shapeAppearanceCornerExtraLarge`; `m3_alert_dialog_corner_size` 28dp) | library (agrees) |
| Window elevation | 6 dp = level 3 | library: `m3_alert_dialog_elevation` -> `m3_sys_elevation_level3` |
| Scrim | black at 0.32 (`android:backgroundDimAmount` = `m3_comp_scrim_container_opacity` 0.32); the dim layer itself is the platform's, black | library: `Base.V14.ThemeOverlay.MaterialComponents.MaterialAlertDialog`; platform dim color black: recalled, not read |
| Enter | 400 ms (`m3_sys_motion_duration_medium4`): alpha 0 -> 1 and scale 0.8 -> 1 about the center, one interpolator, emphasized decelerate = cubic-bezier(0.1, 0.7, 0.1, 1.0) | library: `MaterialAlertDialog.Material3.Animation`, `anim/m3_motion_fade_enter.xml`, `m3_sys_motion_easing_emphasized_decelerate_control_*` |
| Exit | 150 ms (`m3_sys_motion_duration_short3`): alpha 1 -> 0, emphasized accelerate = cubic-bezier(0.3, 0.0, 0.8, 0.2) | library: `anim/m3_motion_fade_exit.xml`, `m3_sys_motion_easing_emphasized_accelerate_control_*` |
| Title panel | padding 24 dp sides (`dialogPreferredPadding` = AppCompat `abc_dialog_padding_material` 24dp) and 24 dp top (`m3expressive_alert_dialog_top_padding`) | library: `MaterialAlertDialog.Material3Expressive.Title.Panel` |
| Title text | Headline Small, on-surface, wraps, at most 4 lines (`singleLine` false, `maxLines` 4), then ellipsis at end | library: `MaterialAlertDialog.Material3Expressive.Title.Text` / `.Material3.Title.Text` |
| Title to content | 16 dp spacer | library: `m3_alert_dialog_title_bottom_margin` |
| No-title top spacer | 24 dp above the message when there is no title | library: `m3expressive_alert_dialog_top_padding`, layout `m3expressive_alert_dialog.xml` (`textSpacerNoTitle`) |
| Message | Body Medium, on-surface-variant, 24 dp side padding, inside a scroll view | library: `MaterialAlertDialog.Material3.Body.Text`, layout `m3expressive_alert_dialog.xml` |
| Content panel min height | 48 dp (`contentPanel` and `customPanel` each `minHeight` 48dp) | library: layout `m3expressive_alert_dialog.xml` |
| Scroll indicators | 1 dp lines at the content's top / bottom edge, shown only on the side with more content, `#1f000000` tinted `?android:attr/colorForeground` (12 % of the foreground) | library: layout `m3expressive_alert_dialog.xml` (`scrollIndicatorUp/Down`) |
| Button bar | 24 dp side padding, 14 dp top and 14 dp bottom padding; buttons 48 dp tall with 4 dp insets (40 dp visible); neutral at the start, then a weighted spacer, then negative, then positive | library: layout `m3_alert_dialog_actions.xml`, `m3_alert_dialog_action_top_padding` / `_bottom_padding` 14dp |
| Button bar stacking | AppCompat's `ButtonBarLayout` stacks the buttons vertically when they do not fit in one row | library (AppCompat): `ButtonBarLayout` (recalled behavior, class name read in the layout) |
| Background inset | 10 dp each side (`mtrl_alert_dialog_background_inset_*`) | library: `MaterialAlertDialog.MaterialComponents`, `MaterialDialogs.getDialogBackgroundInsets` (read in bytecode) |
| Window minimum width | AppCompat on an xlarge screen (the tablet, 1152 x 720 dp): 45 % of the screen's major axis = 518.4 dp in landscape (`abc_dialog_min_width_major` 45 %, values-xlarge) | library (AppCompat): `values-xlarge-v4`, `Base.Theme.AppCompat.Dialog.Alert` |
| Window preferred width cap | The platform first measures a wrap-content window at `config_prefDialogWidth` (580 dp on large screens) and widens only if the content reports "too small" | platform: `ViewRootImpl.measureHierarchy` and `config_prefDialogWidth`, recalled, not read |
| Dismissal | Cancelable: Back cancels; a touch outside cancels (`setCanceledOnTouchOutside` where cancelable); touches inside the 10 dp background inset count as outside (`InsetDialogOnTouchListener`) | library: `MaterialAlertDialogBuilder`, `InsetDialogOnTouchListener` (read in bytecode); platform `Dialog.onBackPressed`, `Window.shouldCloseOnTouch` (closes on the outside touch's ACTION_UP: recalled, not read) |

### As built on glass (05; the picker under it is section 4)

| Item | px | dp |
|---|---|---|
| Visible container (the inner LinearLayout; confirmed in the PNG) | x 682..1622, y 577..827 | 470 wide, 125 tall |
| Container corner (PNG: the edge meets the straight side at dy about 55 px, dx(dy=1) = 45 px, fits a circle of r 56 px) | r 56 | 28 |
| Window (decor) | x 634..1670, y 417..987 | 518 x 285 (518 = 45 % of 1152: the AppCompat minimum) |
| Window to container | 48 px sides, 160 px top and bottom | 24 sides, 80 top/bottom (not the library's 10 dp inset; the source was not traced) |
| No-title spacer | 577..625 | 24 |
| Message (one line) | 625..667, x from 730 | 21 tall; 24 from the container's start |
| Content panel (min height) | 577..673 | 48 (the 48 dp minimum binds: 24 + 21 < 48) |
| Button bar | 673..827 | 77 = 14 + 49 + 14 |
| Buttons | Discard 730..901, Cancel 1267..1427, Save 1443..1574, all y 701..799 | 85.5, 80, 65.5 wide; 49 tall (48 dp grown by the font scale), 40 dp visible pill inside 4 dp insets |
| Gap Cancel -> Save | 16 | 8 |
| Neutral's start / positive's end | 730 = 682 + 48; 1574 = 1622 - 48 | flush with the 24 dp padding |
| Dialog position | container center (1152, 702) = the center of the window area between the bars (y 60..1344) | centered |
| The scrim (PNG, page pixels with vs without the dialog, ratio only) | page ground 23 -> 16 per channel (0.69); bottom row 36/38/45 -> 24/26/31 | one black layer at 32 % |
| Stacked dialogs (05: question over picker) | the picker's container is dimmed by 0.675 (77 -> 52); the page behind both stays dimmed once (24, not 16) | ONE scrim, under the topmost dialog only; an earlier dialog is dimmed with the page |

### Discrepancies

| # | Port | Spec | Rebuild takes |
|---|---|---|---|
| D1.1 | Container width: window min 518.4 dp (AppCompat 45 % rule) minus 24 dp each side, so the question is 470 dp wide; widest seen 532 dp | Min 280, max 560, dynamic | Spec: width from content, clamped to [280, 560]. A short question will be much narrower than on glass (about 300 dp). OPEN (Open questions Q1) |
| D1.2 | Body to the 40 dp button pill: 3 (min-height slack) + 14 + 4 = 21 dp; pill to container bottom 4 + 14 = 18 dp | 24 dp and 24 dp | Spec |
| D1.3 | Message area min height 48 dp (library) | Dynamic, no minimum | Spec (no minimum) |
| D1.4 | THREE answers ([Discard] [Cancel] [Save], the save-failed rung [Discard] [Cancel] [Retry]) | At most two actions; a third "not recommended" | Not in `stock_deviations.md`: needs the architect (Open questions Q2). Until ruled, the recipe draws the third at the far left as glass does |
| D1.5 | Max height: container 482 dp in the 642 dp window area (80 dp above and below, source untraced) | 56 dp margin from the edges (large screens, custom placement); title and buttons pinned | Spec's 56 dp (OPEN Q3) |
| D1.6 | Scroll indicators 1 dp at 12 % of the foreground (AppCompat) | Optional divider 1 dp, outline | Spec divider (outline) when content scrolls |
| D1.7 | Buttons do not dismiss their dialog (the model closes it) | A button dismisses | Behavior, not look: `stock_deviations.md` "A dialog's buttons" keeps it (the brain's contract); the painter shows no exit until the model closes |
| D1.8 | Acknowledged notice: no headline, OK | A dialog may carry a headline | `stock_deviations.md` "An acknowledged notice": kept |

### Drawing recipe (the basic dialog)

Placement and size
- The container is centered horizontally in the app window and vertically in the window area between the system's
  status and navigation bars.
- Width W = clamp(preferred, 280, 560) dp, where preferred = 24 + max(widest unwrapped line of title or message,
  button row width) + 24; the button row width = neutral width + (8 + negative width if a neutral stands, no
  spacer minimum) + 8 + positive width, each button by section 3. Measured once when the dialog opens; a re-worded
  notice re-measures. OPEN Q1 (the floor).
- Content width = W - 48. The title and message wrap at the content width.
- Height = 24 (top) + [title block + 16] + body + 24 + 40 (button row) + 24 (bottom). With no title: 24 + body +
  24 + 40 + 24. Max height = window area height - 2 x 56 dp (OPEN Q3); above it the BODY scrolls (title and button
  row pinned) and a 1 dp outline divider is drawn at the body's top edge while content lies above, at its bottom
  edge while content lies below.

Container
- Fill surface-container-high; rounded rectangle, all corners 28 dp; no stroke; elevation level 3 (6 dp): the
  shadow recipe is the foundations ledger's (OPEN Q11 if it has none).

Text
- Title (single-choice dialogs only): Headline Small, on-surface, start-aligned, wraps to at most 4 lines, then
  ellipsis "..." at the end of line 4.
- Message: Body Medium, on-surface-variant, start-aligned, wraps; the acknowledged notice's sentences each start a
  new line (no extra space between them).

Buttons (each is a text button, section 3)
- Row 40 dp tall, its top 24 dp under the body, 24 dp above the container's bottom.
- Positive (the affirmative, or OK, or the progress page's lone Cancel) right-aligned at the content's end; negative
  8 dp left of it; a neutral (the third answer) left-aligned at the content's start.
- If the row does not fit the content width, stack the buttons right-aligned, one per row, confirming on top, 8 dp
  apart (spec; the library stacks too, its order not traced).

Scrim
- Black at 32 % over everything behind the topmost dialog (the page, the rows, the canvas, any earlier dialog).
  ONE scrim only: when a second dialog opens over a first, the scrim moves to just under the second (the first is
  dimmed with the page), as on glass.

Motion
- Enter: container alpha 0 -> 1 and scale 0.8 -> 1 about its center, 400 ms, cubic-bezier(0.1, 0.7, 0.1, 1.0);
  the scrim's opacity rises 0 -> 32 % with the same timing (the platform animates the dim with the window: recalled,
  not read).
- Exit: alpha 1 -> 0, 150 ms, cubic-bezier(0.3, 0.0, 0.8, 0.2); scrim 32 % -> 0 alongside. No scale on exit.
- Under "Remove animations" both land at once.

Input
- A press inside the container goes to its controls; a tap outside the container (on the scrim) cancels (the
  question sends Cancel's answer; the notice acknowledges every card shown), except the progress page (section 2).
  OPEN Q4: the tap's moment (down vs lift; the platform closes on the lift, recalled).
- Back cancels as the outside tap does (the progress page included).
- No control behind the scrim receives a hover or a press while a dialog stands.

---

## 2. The progress page

### Where the app uses it
CLAUDE.md "Surfaces": THE PROGRESS PAGE is the same dialog: the sentence, a determinate bar, the count, one Cancel;
a tap outside does nothing, Back cancels (`AppState::BatchProgress`, `GuiInputHandler::cancel_batch_progress`). Port:
`ModalSurface.showProgress`, layout `modal_surface_progress.xml`. Raised by the sweeps (BPM / grid iterations, Render
All). NOT CAPTURED on glass.

### Spec

| Element | Value | Source |
|---|---|---|
| Variant | Linear progress indicator, determinate (the default behavior) | spec: progress_indicators_specs.txt "Configurations", read |
| Shape | FLAT IS THE DEFAULT; wavy is an Expressive option ("Shape: Flat (default) ... Wavy: M3 --, M3 Expressive Available") | spec: progress_indicators_specs p.3-4 (table), read |
| Thickness | Default 4 dp (fixed); configurable in Expressive | spec: progress_indicators_specs p.3, read |
| Active indicator thickness | 4 dp | spec: progress_indicators_specs p.5 (tokens, marked deprecated set), read |
| Track thickness | 4 dp | same |
| Stop indicator size | 4 dp | same |
| Gap between active indicator and track | 4 dp | same |
| Flat default figure | active 4, gap 4, track 4, stop indicator 4 x 4 at the track's end, overall height 4 | spec: progress_indicators_specs p.9 (first row of the linear figure), read |
| Shapes | active indicator, track and stop indicator: fully rounded (the shape tokens show a circle) | spec: progress_indicators_specs p.4, read |
| Active indicator color | primary | spec: progress_indicators_specs p.6 (role 1), read |
| Track color | secondary-container | spec: p.6 (role 2), read |
| Stop indicator color | primary (token #6750A4) | spec: progress_indicators_specs_tokens / p.4, read |
| Wavy (not used) | amplitude 3 dp, wavelength 40 dp, height 10 dp at 4 dp thickness | spec: p.9 figure, read |
| Edge inset | "inset from the edge of the screen by 4dp" (full-width use; not this case) | spec: progress_indicators_specs.txt, read |
| The dialog holding it | Section 1's basic dialog; the spec has no progress-dialog figure | spec: dialogs_* (no such figure), read |

### Library

| Item | Value | Source |
|---|---|---|
| Default style under the Expressive theme | `Widget.Material3Expressive.LinearProgressIndicator` = `Widget.Material3.LinearProgressIndicator` (flat; the wavy one is a separate `.Wavy` style) | library: theme item `linearProgressIndicatorStyle` |
| Track thickness / gap / stop | 4 / 4 / 4 dp (`m3_comp_progress_indicator_linear_*`) | library (agrees) |
| Corner | `trackCornerRadius` 50 % (2 dp on 4 dp) | library |
| Colors | indicator `?attr/colorPrimary`, track `?attr/colorSecondaryContainer` | library macros (agree) |
| Progress change animation | a spring on the indicator's length: stiffness 50, damping ratio 1.0 (critical) | library: `DeterminateDrawable` (SPRING_FORCE_STIFFNESS 50.0f, `setDampingRatio(1.0f)`, read in bytecode) |
| Gap near zero | the gap ramps down below 1 % progress (`GAP_RAMP_DOWN_THRESHOLD` 0.01) | library: `DeterminateDrawable` (constant read; its exact use recalled, not read) |

### Port's layout (the as-built recipe; not captured)
- Message: the batch's sentence (the dialog's message: Body Medium, on-surface-variant), after the 24 dp no-title
  spacer.
- Custom view (port: `modal_surface_progress.xml`, read): 24 dp side padding; the bar 16 dp under the message (the
  library's title-to-body step, the port's choice), full content width; the count ("3 of 11") 8 dp under the bar
  (the port's half step), Body Small, on-surface-variant.
- One button, the model's Cancel word, as the negative (right end, since no positive stands).
- Tap outside: nothing. Back: cancel. An update re-words the sentence and the count in place and animates the bar.

### Discrepancies

| # | Port | Spec | Rebuild takes |
|---|---|---|---|
| D2.1 | Bar 16 dp under the message, count 8 dp under the bar | No progress-dialog figure | The port's numbers (nearest analog: the title-to-body 16 dp; level 5) |
| D2.2 | One action, Cancel (dismissive) | "A single action may be provided only if it's an acknowledgement" | Behavior ruled (a batch must be cancellable); note only |
| D2.3 | Tap outside does nothing | Stock cancels | `stock_deviations.md` "The progress dialog": kept (architect 2026-11-30) |

### Drawing recipe
- The section 1 container and scrim, no title. Content, top to bottom: 24 dp; the sentence (Body Medium,
  on-surface-variant, wraps); 16 dp; the bar (4 dp tall, content width); 8 dp; the count (Body Small 12/16/0.4,
  on-surface-variant, start-aligned, one line); 24 dp; the button row (Cancel at the right end); 24 dp.
- THE BAR (flat, determinate), x from 0 to L = content width, progress f in [0, 1]:
  - active indicator: a 4 dp tall rounded bar (end radius 2 dp) from 0 to f x L, primary; not drawn at f = 0;
  - gap: 4 dp after the active indicator's end (ramping to 0 as f falls below 0.01: OPEN Q5, the exact ramp);
  - track: a 4 dp tall rounded bar (end radius 2 dp) from f x L + gap to L, secondary-container; not drawn when the
    active indicator reaches L;
  - stop indicator: a 4 x 4 dp circle, primary, at the track's end (its right edge at L), drawn over the track while
    the track shows.
- Motion: when f changes, the drawn length follows a critically damped spring (stiffness 50, damping 1.0) from the
  drawn value to the new one; under "Remove animations" it jumps. The sentence and count change in place.
- Input: Cancel sends the page's Cancel; Back the same; a tap on the scrim does nothing.

---

## 3. The text button

### Where the app uses it
The dialogs' answers (sections 1, 2, 4, 6: Discard / Cancel / Save, OK, Cancel); the words at the foot of the trim
presets (Save, Save As, Rename, Delete, Render) and the BPM form (Render). glass: 05, 08a, 08b, 12a, 12b; the BPM
form's greyed Render is visible at the bottom right of 12b's PNG (disabled look).

### Spec
THE SPEC'S BUTTONS PAGE IS NOT IN HAND. What the dialogs page states for its actions (spec: dialogs_specs_tokens.txt,
read): label Label Large (14/20/500/0.1), label color primary in enabled, hovered, focused and pressed; state layer
primary at 0.08 hovered, 0.10 focused, 0.10 pressed. Disabled: the dialogs page has no row; the states page says a
disabled component takes no state layers (spec: states_applying-states.txt "A disabled button doesn't inherit hover
or other state layers", read) and disabled content is 38 % (states_state-layers.txt, read).

### Library (level 2 for everything else)

| Item | Value | Source |
|---|---|---|
| Style in dialogs | `Widget.Material3Expressive.Button.TextButton.Dialog` (positive, negative), `.Dialog.Flush` (neutral) | library: `ThemeOverlay.Material3Expressive.MaterialAlertDialog` |
| Size class | Small: padding 16 dp start / end (`m3_comp_button_small_leading_space` / `_trailing_space`), 10 dp top / bottom; insets 4 dp top / bottom (touch margin) | library: `SizeOverlay.Material3Expressive.Button.Small` |
| Height | 10 + 20 (Label Large line) + 10 = 40 dp container; 48 dp with the insets | derived from the above |
| Min width | 64 dp in dialogs (`m3_btn_dialog_btn_min_width`); max width 320 dp (`m3_btn_max_width`) | library |
| Lines | dialogs: at most 2 lines, ellipsis at end | library: `Widget.Material3Expressive.Button.TextButton.Dialog` |
| Spacing | 8 dp start margin (`m3_btn_dialog_btn_spacing`); 0 on the flush neutral | library |
| Shape | rest: fully rounded (`ShapeAppearance.M3.Comp.Button.Small.Container.Shape.Round`, Corner.Full); pressed: corner small = 8 dp (`m3_comp_button_small_pressed_container_shape` -> `shapeAppearanceCornerSmall`) | library: `xml/m3expressive_button_shape_state_list.xml` |
| Shape morph | a spring, stiffness 800, damping ratio 0.6 (`motionSpringFastSpatial` -> `Motion.Material3.Spring.Expressive.Fast.Spatial`) | library: `MaterialButton` (attr read in bytecode), theme item, `m3_sys_motion_expressive_spring_fast_spatial_*` |
| Label color | `colorOnContainer` = primary (`m3_comp_button_text_icon_color`); disabled on-surface at 0.38 | library: `ThemeOverlay.Material3.Button.TextButton`, `color/m3_button_foreground_color_selector` |
| Container | transparent; DISABLED: on-surface at 0.12 (the Expressive text button inherits `m3_button_background_color_selector`, not the M3 text button's own list) | library: `color/m3_button_background_color_selector`, style parentage `Widget.Material3Expressive.Button.TextButton` -> `Widget.Material3Expressive.Button` |
| Ripple (press) | colorOnContainer (primary) at the pressed alpha | library: `color/m3_button_ripple_color_selector` |
| Elevation | 0 | library: `Widget.Material3Expressive.Button.TextButton` |

### As built on glass
- Dialog buttons 49 dp tall (48 dp grown by the 1.08 font scale), 40 dp pill visible; "Cancel" 80 dp, "Save" 65.5
  dp (the 64 dp minimum nearly binds), "OK" 64 dp (12a: 1508..1636 px, the minimum), "Discard" 85.5 dp. 8 dp between
  Cancel and the positive. glass: 05, 12a.
- The hover is the port's layer (the hover motion, composited into the container's tint); the press is the stock
  ripple and morph. The disabled Render in 12b shows a filled grey pill (the library's 12 % container).

### Discrepancies

| # | Port | Spec | Rebuild takes |
|---|---|---|---|
| D3.1 | Disabled text button wears an on-surface 12 % pill | Buttons page not in hand; the states page: no state layer when disabled | Library until the buttons page is read (OPEN Q6) |
| D3.2 | 48 dp touch box (4 dp insets) | Buttons page not in hand | Library (OPEN Q7: does the no-touch-padding ruling for the keys reach the text buttons?) |

### Drawing recipe
- Box: height 40 dp; width = max(64 dp, 16 + label width + 16), at most 320 dp (dialog buttons: label up to 2
  lines, ellipsized at the end; 2 lines grow the box by one 20 sp line). Hit area: the box plus 4 dp above and
  below (48 dp band; OPEN Q7).
- Label: Label Large, centered in the box, primary; disabled on-surface at 38 %.
- Container: none at rest. Disabled: a pill of on-surface at 12 % (OPEN Q6), no state layers.
- Shape: pill (radius 20 dp) at rest and hovered; pressed: corners 8 dp. The morph runs on a spring (stiffness 800,
  damping 0.6) toward 8 dp at the press and back to the pill at the release; under "Remove animations" it jumps.
- Hover: a primary layer inside the box's current shape, by the hover motion (8 %).
- Press: primary at 10 % inside the shape plus the ripple wave (the foundations ledger's ripple recipe). The act
  fires at the click (the lift inside the box).

---

## 4. The single-choice dialog (the project picker, a value list)

### Where the app uses it
CLAUDE.md "Surfaces": THE PROJECT PICKER AND A VALUE LIST are stock single-choice dialogs, the checked row the open
project or the live value, one Cancel; titled "Open Project" or the settings row's name ("Waveform Grow"). A row's
tap is the row's act at once (RowTap); no OK. Port: `PickerSettingsSurface.buildChoice`
(`MaterialAlertDialogBuilder.setSingleChoiceItems`). glass: `08a_project_picker`, `08b_value_list_waveform_grow`,
`05` (a question standing over the picker).

### Spec
- The container, title, scrim, motion, scrolling: section 1 (title pinned, buttons pinned, the list scrolls).
- The page's hero figure shows a single-choice list in a basic dialog with 1 dp dividers above and below the list
  and radio rows (spec: dialogs_specs p.1, read); no row measurements are stated on the dialogs page.
- List rows: the lists ledger owns Material's list item; the radio button's page is NOT IN HAND.
- Disable confirming actions until a choice is made; dismissive actions are never disabled (spec:
  dialogs_guidelines.txt, read): not applicable (no confirming action here).

### Library

| Item | Value | Source |
|---|---|---|
| Row layout | `mtrl_alert_select_dialog_singlechoice.xml`: a CheckedTextView, min height `listPreferredItemHeightSmall` = 48 dp (`abc_list_item_height_small_material`), padding start 20 dp (`abc_select_dialog_padding_start_material`), padding end 24 dp (`dialogPreferredPadding`), the radio drawable at the start, 20 dp between drawable and text (`drawablePadding`), text gravity start / center-vertical, `ellipsize` marquee | library (+ AppCompat dimens) |
| Row text | Body Large, on-surface-variant (`Widget.Material3.CheckedTextView` via `android:checkedTextViewStyle`) | library: `ThemeOverlay.Material3.MaterialAlertDialog` |
| Radio drawn in the row on glass | AppCompat's `abc_btn_radio_material`: PNG frames (32 dp box), not animated, tinted by the theme's control colors | library (AppCompat): theme item `android:listChoiceIndicatorSingle` |
| Radio geometry (the vector the Material radio button uses) | 32 x 32 dp box; ring centered, radius 9 dp, stroke 2 dp (outer diameter 20 dp); dot radius 5 dp (10 dp), filled | library (AppCompat): `drawable/btn_radio_off_mtrl.xml`, `btn_radio_on_mtrl.xml` |
| Radio colors (Material radio button) | unselected icon on-surface-variant; unselected hovered / pressed on-surface; selected primary in every state; disabled on-surface at 0.38 | library: `color/m3_radiobutton_button_tint`, macros `m3_comp_radio_button_*` |
| Radio state layer (Material radio button, a standalone control) | selected: hover primary 8 %, pressed on-surface 10 %; unselected: hover on-surface 8 %, pressed primary 10 % | library: `color/m3_radiobutton_ripple_tint`, macros |
| Radio check animation (Material radio button, animated variant) | to on, 498 ms: ring scale 1 -> 0.5 (166 ms) while its stroke fills to 18, then the dot pops 0 -> 1.5 (16 ms) and settles 1.5 -> 1 (316 ms) with the ring 0.9 -> 1, fast-out-slow-in; to off, 499 ms: the dot 1 -> 1.4 (183 ms) then out (16 ms), the ring 1 -> 0.9 -> 0.5 then back to 1 (300 ms) | library (AppCompat): `anim/btn_radio_to_on_mtrl_*`, `btn_radio_to_off_mtrl_*` |
| Title | section 1 (Headline Small, up to 4 lines), 16 dp to the list | library |
| Cancel | the negative button, right end | library / port |
| Scroll indicator | 1 dp line at the list's edge that has more content (12 % of the foreground) | library layout |

### As built on glass

| Item | px | dp |
|---|---|---|
| 08a container | x 620..1684, y 312..1092 | 532 x 390 |
| 08a title | x 668..951, y 360..426 ("Open Project") | 24 from the left, 24 from the top, 33 tall |
| Title -> list spacer | 426..458 | 16 |
| Rows (08a, 5 rows) | 96 px each, full container width | 48 |
| Radio (08a/05 PNG) | ring center about 71 px from the container's left | 36 (= 20 + 32/2) |
| Row text start | about 145 px from the container's left | 72 (= 20 + 32 + 20) |
| Button bar after the list | 938..1092; Cancel 1476..1636, y 966..1064 | 77 = 14 + 49 + 14; Cancel 80 x 49 |
| 08b container | x 620..1684, y 220..1184 | 532 x 482 (the height capped: 7 rows need 672 px, the list shows 664 px, scrolled 8 px to keep the checked row) |
| 08b scroll indicator | a 2 px line at the list's top (y 366..367), none at its bottom (at its end) | 1 dp |
| Checked row | 08a row 1 ("550 - 1"), 08b row 3 ("1"): the radio filled; no row highlight | |
| Corners, scrim | as section 1 | 28; 32 % |

### Discrepancies

| # | Port | Spec | Rebuild takes |
|---|---|---|---|
| D4.1 | Width 532 dp (the platform's 580 dp preferred cap minus 2 x 24) | [280, 560] dynamic | Spec: clamp(preferred, 280, 560) (Q1) |
| D4.2 | Row 48 dp; radio is AppCompat's PNG (the Material radio's geometry) | Radio page not in hand; the list item is the lists ledger's | Library row (48 dp) and the radio vector's geometry (OPEN Q8: is the dialog's choice row Material's list item, then the lists ledger's height?) |
| D4.3 | List to the Cancel pill: 14 + 4 = 18 dp; pill to bottom 18 dp | 24 / 24 | Spec |
| D4.4 | Scroll indicator 12 % of the foreground | Divider 1 dp, outline (the hero figure shows dividers above and below the list) | Spec divider, shown only while the list overflows on that side (OPEN Q9: always, as in the hero figure, or only on overflow) |
| D4.5 | Radio does not animate on glass (static PNG selector) | Not in hand | Library's static states; the animation of the radio button is optional (OPEN Q8) |

### Drawing recipe
- Container, scrim, motion, dismissal: section 1. Width W = clamp(max(24 + title width + 24 (unwrapped, or the
  560 cap), 72 + widest row text + 24, 24 + Cancel width + 24), 280, 560) dp, measured at open.
- Title: 24 dp from the top, 24 dp from each side, Headline Small, on-surface, up to 4 lines. 16 dp below it, the
  list.
- List: full container width (rows touch the container's sides); each row 48 dp tall:
  - radio: a 20 dp circle outline, centered at x = 36 dp from the container's left, y = the row's center; ring stroke
    2 dp (radius 9 dp to the stroke's center); unchecked ring on-surface-variant; checked ring primary plus a primary
    dot of radius 5 dp; hovered row: unchecked ring on-surface, checked unchanged;
  - text: Body Large, on-surface-variant, starts at x = 72 dp, vertically centered, ends 24 dp before the right edge;
    one line, ellipsis "..." at the end (OPEN Q10: glass sets marquee, which truncates without an ellipsis);
  - hover: the whole row rectangle (no rounding) takes an on-surface layer by the hover motion (8 %) (the port's
    `HoverLayer.rows`, ruled 2026-12-01);
  - press: on-surface 10 % over the row plus the ripple wave; the act (RowTap) fires at the click; under a value list
    the radio moves to the tapped row at once (the row the tap commits); under the project picker it stays on the
    open project's row, the model's (`PickerSettingsSurface.keepModelCheck`).
- List height = rows x 48, capped by the dialog's max height (section 1); when capped, the list scrolls between the
  pinned title and the pinned button row, opens scrolled to show the checked row, and a 1 dp outline divider stands at
  the list's top while rows lie above and at its bottom while rows lie below. A pointer's tap on a row never scrolls
  the list (CLAUDE.md).
- 24 dp under the list, the button row: Cancel (section 3) at the right end; 24 dp to the bottom.

---

## 5. The snackbar (a timed notice)

### Where the app uses it
CLAUDE.md "Surfaces" THE NOTICES: a timed notice is the stock snackbar, one at a time, made in the window in front,
above the bottom row, above the score viewer's row while it stands, above a page's foot row where it has one (the
render player, the trim presets, the BPM form), above the marker's editor row; a newer one replaces it; no action,
no close icon; no swipe. Port: `NoticeSurface.showTimed`, `UiHub.noticeParent` / `noticeAnchor`. glass: `07a_snackbar`
("No render is selected" above the render player's foot).

### Spec

| Element | Value | Source |
|---|---|---|
| Container height | single line 48 dp; two lines 68 dp (tokens) | spec: snackbar_specs p.3 (tokens), read |
| Height growth (compact) | 48 to 64 dp for one or two lines (guidelines' wording) | spec: snackbar_guidelines.txt "Compact breakpoint", read |
| Medium / expanded width | "scale horizontally to accommodate longer text strings"; ideal line 40-60 characters; aim for a single line; a flexible distance from the trailing edge; left- or center-aligned if consistently placed at the same spot; never flush to an edge | spec: snackbar_guidelines.txt "Medium & expanded breakpoints", read |
| Leading padding | 16 dp (text from the container's start) | spec: snackbar_specs p.7 figure, read |
| Trailing padding | 8 dp (with an action; 12 dp around a close icon) | spec: p.7 figure, read (no action in the app) |
| Container color | inverse-surface | spec: p.6 role 1, read |
| Supporting text | Body Medium (14/20/400/0.25), inverse-on-surface | spec: p.4 tokens; p.6 role 2, read |
| Container shape | a token shown as a picture only (a small-radius rectangle) | spec: p.3, read |
| Container elevation | a token shown as a picture only; shadow color #000000 | spec: p.2, read |
| Position | at the bottom of the UI, in front of main content; may be nudged up to avoid bottom UI | spec: snackbar_guidelines.txt "At the bottom of a UI", read |
| Duration | without actions: auto-dismiss after 4-10 seconds, depending on platform | spec: snackbar_guidelines.txt "Appearing and disappearing", read |
| Consecutive | one at a time; an updated snackbar may replace an outdated one at once | spec: snackbar_guidelines.txt, read |
| Motion | not stated (video) | spec, read |

### Library

| Item | Value | Source |
|---|---|---|
| Style | `Widget.Material3.Snackbar`: margin 8 dp all sides (`m3_snackbar_margin`), `animationMode` fade, shape `shapeAppearanceCornerExtraSmall` (4 dp), elevation level 3 (6 dp, `m3_comp_snackbar_container_elevation`), background `colorSurfaceInverse` | library |
| Width on a sw600 screen | min 320 dp, max 576 dp (`design_snackbar_min_width` / `_max_width`, values-sw600dp); centered horizontally | library: values-sw600dp-v13; centering observed on glass |
| Text lines on a sw600 screen | 1 line (`design_snackbar_text_max_lines` 1, values-sw600dp), ellipsis at end | library |
| Paddings | container 8 dp start / end (`mtrl_snackbar_padding_horizontal`); the text view 8 dp start / end margin (`mtrl_snackbar_message_margin_horizontal`) and 14 dp top / bottom padding (`design_snackbar_padding_vertical`) | library: `Base.Widget.MaterialComponents.Snackbar`, `Widget.MaterialComponents.Snackbar.TextView` |
| Text | Body Medium, `colorOnSurfaceInverse`, alpha 1.0, start-aligned | library: `Widget.Material3.Snackbar.TextView` |
| Anchor | the snackbar's bottom margin is measured to the anchor view's top (plus the 8 dp margin), once at show | library: `BaseTransientBottomBar.calculateBottomMarginForAnchorView` (name read in the port's comment and bytecode; behavior recalled) |
| Fade in | alpha 0 -> 1 and scale 0.8 -> 1, together, `motionDurationLong2` = 500 ms, interpolator `motionEasingEmphasizedInterpolator` = the emphasized path "M 0,0 C 0.05,0 0.133333,0.06 0.166666,0.4 C 0.208333,0.82 0.25,1 1,1" | library: `BaseTransientBottomBar.startFadeInAnimation` (bytecode: 0.8f, durations by theme attr with fallbacks 150 / 75), theme `motionDurationLong2` -> `m3_sys_motion_duration_long2` 500, `m3_sys_motion_easing_emphasized_path_data` |
| Fade out | alpha 1 -> 0, `motionDurationMedium1` = 250 ms, emphasized | library: `startFadeOutAnimation`, `m3_sys_motion_duration_medium1` 250 |
| LENGTH_LONG | 2750 ms (`SnackbarManager.LONG_DURATION_MS`; LENGTH_SHORT 1500) | library: `SnackbarManager` (bytecode, read) |
| Replacement | a new show dismisses the current one and the new one follows it | library: `SnackbarManager` (port's comment; behavior recalled) |

### As built on glass (07a)

| Item | px | dp |
|---|---|---|
| Container | x 832..1472, y 1102..1200 | 320 x 49 (the 320 dp minimum; 48 dp grown by the font scale) |
| Horizontal center | 1152 = the window's center | centered |
| Container -> text | content padding 16 px, text margin 16 px; text x 864..1440 | text starts 16 dp from the edge, ends 16 dp before it |
| Bottom | 1200, the player's foot top at 1216 | 8 above the anchor |
| Corner (PNG) | r about 8 px | 4 |
| Lifetime | the brain's 5 s clock or the library's 2750 ms, whichever first (so 2750 ms) | `stock_deviations.md` "A timed notice's length" |

### Discrepancies

| # | Port | Spec | Rebuild takes |
|---|---|---|---|
| D5.1 | Lives 2750 ms (library LONG) | 4-10 s on auto-dismiss | Spec gives a range, the library a value below it: OPEN Q12 (recommend 4000 ms, the range's floor, or keep 2750 under level 2?). By the order, the spec wins: at least 4 s |
| D5.2 | Width 320..576 dp, 1 line, ellipsized | Scale horizontally; aim for one line | Library's numbers (the spec gives none) |
| D5.3 | Made inside the window in front: in a floating dialog it is seated at that dialog window's foot | At the bottom of the UI; dialogs should not be obscured | OPEN Q13 |
| D5.4 | No swipe | Library swipes in a CoordinatorLayout | `stock_deviations.md` "A timed notice's swipe": kept |

### Drawing recipe
- Size: height 48 dp at font scale 1.0 (14 + one 20 sp line + 14; on the tablet 49 dp); width = clamp(8 + 8 + text
  width + 8 + 8, 320, 576) dp; the text is ONE line, ellipsized "..." at the end when it would pass 576 - 32 dp.
- Place: horizontally centered on the app window; its bottom 8 dp above the anchor's top: the main page's bottom
  row, or the score viewer's row while it stands, or the marker's editor row while it stands, or the foot row of
  the page in front (render player, trim presets, BPM form); computed at show and kept (the port dismisses it when
  its anchor leaves: `NoticeSurface.anchorGone`). OPEN Q13 for a dialog in front.
- Container: inverse-surface, rounded rectangle 4 dp, elevation level 3 (6 dp) shadow (foundations ledger).
- Text: Body Medium, inverse-on-surface, start-aligned, 16 dp from the container's start, vertically centered.
- Order: above the canvas, the rows and a full-screen page; one at a time.
- Motion: in, alpha 0 -> 1 and scale 0.8 -> 1 about its center, 500 ms, the emphasized path easing; out, alpha
  1 -> 0, 250 ms, emphasized. A new notice replaces the shown one: the old fades out (250 ms), then the new fades in
  (library order). A notice with the same words arriving as the old one leaves takes over the standing snackbar
  without a new fade (port rule). Under "Remove animations" both land at once.
- Lifetime: OPEN Q12 (glass 2750 ms). No hover, no press, no swipe; a timeout sends the card's dismissal.

---

## 6. The outlined text field in the one-field dialog

(2026-12-03: EVERY EDITOR IS THIS DIALOG, a marker's flag and an iteration bound's included, and THE END ICON LEFT WITH COMPLETE: no field completes, and the error icon alone takes the end slot while the error line shows. The rows below on the end icon and Complete are the record. CLAUDE.md, Surfaces, THE EDITORS.)

### Where the app uses it
CLAUDE.md "Surfaces" THE EDITORS: a settings value, a preset's name and a BPM field are a one-field dialog with the
platform's Cancel and OK; every field carries Material's label (the model's word: the row's name, "Name", "Beats",
...); the text opens selected whole; the keyboard's Done or OK commits, Cancel / Back / a tap outside discards; a
refused commit leaves the field as typed and its reason stands on the field's error line. Port: `EditorSurface.java`
(`openDialog`, `seatRefusal`, `seatCompletion`), layout `editor_surface_dialog.xml`. glass: `12a_editor_one_field_opened`
(Settings' Notes, label "Notes", text selected whole, the end icon Complete), `12b_editor_one_field_error_line` (the BPM
Beats field after "abc": the error line and icon).

### Spec

| Element | Value | Source |
|---|---|---|
| Container height | 56 dp | spec: text_fields_specs p.26 table; tokens "container height 56dp", read |
| Left / right padding without icons | 16 dp | spec: p.26, read |
| Left / right padding with icons | 12 dp (the icon side) | spec: p.25 figure, p.26, read |
| Icon to text | 16 dp | spec: p.26, read |
| Icon size | 24 dp, vertically centered | spec: tokens (trailing icon size 24dp); p.26, read |
| Supporting text top padding | 4 dp; 16 dp side insets (figure) | spec: p.26 table and figure, read |
| Populated label's side padding (the notch) | 4 dp each side of the label text | spec: p.26 table "Left/right padding populated label text 4dp"; p.25 figure, read |
| Input line | 24 dp line (Body Large), the figure's "8" above the floating label region | spec: p.25 figure, read |
| Outline width | 1 dp at rest, hovered 1 dp, FOCUSED 3 dp, disabled 1 dp | spec: text_fields_specs_tokens.txt (Outlined: "outline width 1dp", "hover outline width 1dp", "focus outline width 3dp"), read |
| Container shape | token shown as a picture only | spec: tokens, read |
| Outline color | rest outline; hovered on-surface; focused primary; disabled on-surface at 12 %; error error; error focused error; error hovered on-error-container | spec: tokens (#79747E, #1D1B20, #6750A4, #B3261E, #8C1D18), p.20 roles, read |
| Label (resting, empty) | Body Large 16/24/0.5 | spec: tokens "label text size 16pt, line height 24pt, tracking 0.5pt", read |
| Label (populated, floating) | 12 sp size, 16 sp line (the populated tokens) | spec: tokens "label text populated size 12pt, populated line height 16pt", read |
| Label color | rest on-surface-variant; hovered on-surface; FOCUSED primary; disabled on-surface 38 %; error / error focused error; error hovered on-error-container | spec: tokens, read |
| Input text | Body Large 16/24/400/0.5, on-surface in every state (disabled 38 %) | spec: tokens "Enabled / Input text", read |
| Caret | primary; error focused: error | spec: tokens "caret color", "error focus caret color", read |
| Trailing icon | on-surface-variant (rest, hover, focus); error: error; error hover: on-error-container | spec: tokens, read |
| Supporting text | Body Small 12/16/400/0.4, on-surface-variant; error: error | spec: tokens, read |
| Error | "Error messages are displayed below the text field as supporting text until fixed"; the error figure shows a filled "!" trailing icon | spec: text_fields_specs p.22-23, read |
| Hovered field | outline and label on-surface | spec: tokens, read |

### Library

| Item | Value | Source |
|---|---|---|
| Style | `Widget.Material3.TextInputLayout.OutlinedBox` (theme `textInputStyle` -> `textInputOutlinedStyle`) | library |
| Corner | 4 dp (`m3_comp_outlined_text_field_container_shape` -> `shapeAppearanceCornerExtraSmall`) | library |
| Outline | 1 dp rest (`m3_comp_outlined_text_field_outline_width`), 2 dp focused (`m3_comp_outlined_text_field_focus_outline_width`) | library: DIFFERS from the spec's 3 dp |
| Notch | label cutout padding 4 dp (`mtrl_textinput_box_label_cutout_padding`) | library (agrees) |
| Edit text padding | 16 dp start / end, 17 dp top / bottom | library: `Base.Widget.MaterialComponents.TextInputEditText` |
| Width limits | min 56 dp (88 dp with a label), max 488 dp (`material_textinput_max_width`) | library: `Base.Widget.MaterialComponents.TextInputLayout`, dimens |
| Label | collapsed (floating) in Body Small (`hintTextAppearance` = supporting text type); colors `m3_textfield_label_color` (focused primary) | library |
| Label room | the layout's top margin is half the collapsed label's height (the port's comment; `TextInputLayout.calculateLabelMarginTop`) | port comment citing the library; not re-read |
| Error | `setError`: the error line under the box (Body Small, `colorError`), 16 dp start / end, the box stroke and label in `colorError`, the error icon `mtrl_ic_error` (a 24 dp filled circle of radius 10 with "!"; error color) in the end slot while the line shows; clearing leaves the line INVISIBLE, its room kept | library: `Widget.Material3.TextInputLayout.OutlinedBox` (`boxStrokeErrorColor`, `errorTextColor`, `errorIconTint`), `drawable/mtrl_ic_error.xml`; the visibility rule per the port's comment (`EditorSurface.seatRefusal`) |
| Caret | `cursorColor` null -> `colorControlActivated` = primary; `cursorErrorColor` error | library |
| Selection highlight (dark) | `m3_dark_highlighted_text` = primary at 0.6 (`material_emphasis_medium`) | library: theme `android:textColorHighlight`, `color/m3_dark_highlighted_text.xml` |
| End icon | a 48 dp image button (24 dp icon) on `?attr/actionBarItemBackground`, 4 dp margin start (`mtrl_textinput_end_icon_margin_start`) | library: `EndCompoundLayout` (port comment), dimens |
| End icon hover (port) | the standard icon button's list (on-surface-variant) at 8 %, a circle of the stock ripple's radius | port: `HoverLayer.endIcon`; the radius of `action_bar_item_background_material` not read (recalled 20 dp) |
| Caret width, blink | not in the library: the platform's cursor drawable and `Editor`'s blink (500 ms on / off) | platform: recalled, not read |

### As built on glass

| Item | px | dp |
|---|---|---|
| 12a dialog container | x 620..1684, y 241..569 | 532 x 164 (the field's 488 dp maximum binds the width: 484 + 48) |
| Dialog padding to the field layout | 241 -> 289 top; 620 -> 668 sides | 24 / 24 |
| Label room above the box | 289 -> 301 | 6 |
| Box (12a) | x 668..1636, y 301..415 | 484 x 57 (56 grown by the font scale) |
| Box -> button bar | 415 = bar top; OK pill top at 443 + 8 | 14 + 4 = 18 to the pill |
| Focused outline (12b PNG, top, bottom, left side) | 4 px | 2 (library), not 3 |
| Box corner (12b PNG) | r about 8 px | 4 |
| Notch (12b, top stroke) | stroke stops at x 740, resumes at 827; box left 717 | starts 12 dp from the box's left (16 - 4), spans the label plus about 4 dp each side |
| End icon (12a) | button 1540..1636 x 310..406; icon center x 1588 | 48 dp button; icon 24 dp, its right edge 12 dp from the box's right |
| Error icon (12b) | 1491..1587 x 289..385 | same seat as the end icon (it replaces it) |
| Error line (12b) | row 394..436; text x 749..1555, y 402..436 | 4 dp under the box; 16 dp in from each side; one line 17 dp |
| 12b dialog | x 669..1635, y 220..590 | 483 x 185 (widened by the error sentence's preferred width) |
| Dialog position with the keyboard up | 12a/12b centered in the space between the status bar and the keyboard's top | (keyboard out of scope) |
| Caret (12b PNG) | 5 px wide, 46 px tall (y 314..359) | 2.5 x 23 (the tablet's own caret; AOSP's not read) |
| Selection (12a PNG) | the whole text highlighted in a primary-tinted band; no selection handles shown | |
| Scrim | 32 % (12a against 09a: 23 -> 16) | |

### Discrepancies

| # | Port | Spec | Rebuild takes |
|---|---|---|---|
| D6.1 | Focused outline 2 dp | 3 dp (the Outlined token set's "focus outline width") | Spec, 3 dp |
| D6.2 | Field max 488 dp sets the dialog width (532 dp) | Dialog [280, 560]; no field maximum on the page | OPEN Q14 (recommend the dialog at its 560 dp maximum for every one-field editor, the field 512 dp, measured once) |
| D6.3 | Box to the button pill 18 dp; pill to bottom 18 dp | Body to actions 24, bottom 24 | Spec |
| D6.4 | Error line room kept after clearing (INVISIBLE) | Silent | Library (the dialog does not jump back) |
| D6.5 | Caret 2.5 dp (the tablet's own) | Width not stated | OPEN Q15 (recommend 2 dp, the AOSP caret, once read) |

### Drawing recipe (the one-field dialog)
Dialog
- Section 1's container, scrim, motion and dismissal; no title. Width: OPEN Q14 (recommendation: W = 560 dp, so the
  field is 512 dp; else clamp(preferred, 280, 560) measured at open with the field's preferred width its 488 dp
  library maximum).
- Content, top to bottom: 24 dp padding; the label room (half the floating label's 16 sp line = 8 sp, which is 6 dp
  on glass with the tablet's metrics: OPEN Q16, take half the line box); the 56 dp box; when an error has been shown,
  the error line (4 dp + one or more 16 sp lines); 24 dp; the button row [Cancel] [OK] right-aligned (section 3,
  8 dp apart, OK at the right end); 24 dp.

The box (56 dp tall at font scale 1; on the tablet it grows with the 24 sp input line)
- Outline: a 4 dp-radius rounded rectangle stroked inside the box; the field is always focused while the dialog
  stands, so: 3 dp primary (error: 3 dp error). (Rest 1 dp outline, hovered 1 dp on-surface: drawn only if a field
  can be unfocused, which the app's one-field dialog cannot.)
- The notch: the top stroke is not drawn from x = 12 dp (16 - 4) to x = 16 + label width + 4 dp, measured from the
  box's left.
- The floating label: the model's word, 12 sp on a 16 sp line, Body Small's letter spacing (0.4) (the spec's
  populated size; its tracking in the populated state is not stated separately: OPEN Q16), primary (error: error),
  its left edge at 16 dp, its line box centered vertically on the top stroke's center line.
- Input text: Body Large, on-surface, one line, starting at 16 dp, vertically centered in the box, clipped at the
  end padding; it scrolls horizontally to keep the caret in view (12a opens scrolled to the end with all selected).
- End padding: 16 dp with no icon; with the end icon (Complete, or the error icon), the icon's 24 dp square has its
  right edge 12 dp from the box's right, vertically centered, and the text ends 16 dp before the icon.
- End icon Complete (a settings value only): the 24 dp Material Symbol, on-surface-variant; hover: an on-surface-
  variant layer in a 20 dp-radius circle centered on the icon, by the hover motion; press 10 % plus the wave;
  48 dp square hit box centered on the icon; its tap rewrites the text (EditorKey) and commits nothing.
- Error icon (while the error line shows): the "!" in a filled circle (24 dp viewport: circle radius 10 at the
  center, the bar 2 x 6 from y 7 to 13, the dot 2 x 2 from y 15 to 17), error, in the end icon's seat (the
  Complete icon hidden while it shows).
- Caret: primary (error: error), 2 dp wide (OPEN Q15), the input line's height, at the insertion point; blinks
  500 ms on / 500 ms off while no key arrives (platform, recalled), solid for 500 ms after every edit.
- Selection: a band of primary at 60 % behind the selected glyphs, the input line's height; the field opens with the
  whole text selected and the caret at its end.

The error line (supporting text)
- Appears at the first refusal: 4 dp under the box, from 16 dp to box width - 16 dp, Body Small, error, start-aligned,
  wrapping. It clears at the next change of the text; its room stays while the dialog stands (D6.4). The error state
  (outline, label, caret and icon in error) lasts exactly while the line shows. A repeated refusal shows the line
  again (the port's count).

Motion
- No label animation is ever seen (the field opens focused and filled). The error line appears and clears at once
  (the library fades its indicator views: not read; OPEN Q17).

---

## 7. The marker's editor field in its row (covered by the pages agent; what it shares)

(2026-12-03: THE ROW LEFT; the marker's field is the one-field dialog of section 6, its error line included. What follows is the record.)

The row (port: `editor_surface_row.xml`) uses the same outlined text field (section 6): the 56 dp box, 4 dp corner,
the focused outline (3 dp primary by the spec, 2 dp on glass), the floating label in its notch ("Label", "Lower
Bound", "Upper Bound"), Body Large input in on-surface, the caret, the 60 % primary selection with the text opened
selected whole, and the label room above the box (the row grows upward by it over the canvas). It does NOT share:
the end icon (Complete is a key of the row), the error line and error state (a refusal there is a timed notice:
`stock_deviations.md` "A refused edit in a marker's row"), or any dialog, scrim or dialog motion. Glass finding
(`NOTES.md` item 13): the row stood under the keyboard, not above it.

---

## Open questions

Q1. (Architect, by the order of authority it is the spec's unless he says otherwise.) Dialog width: the spec says
dynamic between 280 and 560 dp; glass shows a floor of 470 dp (AppCompat's 45 %-of-screen minimum for xlarge
screens, a platform-library rule), so "Save unsaved changes?" will shrink from 470 dp to about 300 dp. Take the
spec?

Q2. (Architect.) The three-answer question ([Discard] [Cancel] [Save]; the save-failed rung [Discard] [Cancel]
[Retry]): the dialogs guidelines say "a maximum of two actions" and a third "is not recommended". No line of
`stock_deviations.md` records it. Keep the third answer (a new deviation line) or reshape the question?

Q3. (Planner.) The dialog's maximum height: glass keeps 80 dp above and below (source not traced); the spec's
large-screen placement guideline names a 56 dp margin. Recommend 56 dp.

Q4. (Planner.) Does a tap on the scrim cancel at the down or the lift? The platform closes on the outside touch's lift
(recalled, `Window.shouldCloseOnTouch`; not read). Recommend the lift, consistent with a chrome key acting at its
click.

Q5. (Planner.) The progress bar's gap ramp below 1 % (`GAP_RAMP_DOWN_THRESHOLD`): its exact shape needs
`DeterminateDrawable` read in source; recommend gap = 4 dp x min(1, f / 0.01) until read.

Q6. (Planner, then the spec's buttons page.) A disabled text button: the library's Expressive text button shows an
on-surface 12 % pill (visible on glass, the BPM form's Render); the classic Material text button has no container.
The buttons page is not in hand. Keep the library's pill until the page is read?

Q7. (Architect.) The keys lost their touch padding (pen only, ruled 2026-11-29). Do the text buttons (dialog answers,
page words) keep the library's 4 dp insets (a 48 dp hit band around a 40 dp pill), or lose them too?

Q8. (Planner.) The dialog's choice row: library 48 dp with a 32 dp radio box and text at 72 dp. If the lists ledger
rules Material's Expressive list item for all list rows, does it reach the dialog's rows? And: animate the radio
(the library radio button's 498 ms morph) or not (glass: static)?

Q9. (Planner.) Dividers around a dialog's list: always (the hero figure, spec p.1) or only while it overflows
(glass's scroll indicators)? Recommend only on overflow (the guidelines' scroll behavior).

Q10. (Planner.) A long row name in a choice list: glass sets marquee (clips, no ellipsis); recommend an end ellipsis.

Q11. (Planner.) The elevation shadow (dialogs and the snackbar, level 3 = 6 dp): if the foundations ledger carries no
shadow recipe, AOSP's shadow parameters (ambient / spot alpha, light position and radius) must be read.

Q12. (Architect.) A timed notice's life: glass 2750 ms (the library's LENGTH_LONG; the brain's 5 s clock never
binds); the spec says 4 to 10 s for a snackbar without action. By the order the spec wins: recommend 4000 ms.

Q13. (Planner.) A timed notice raised while a dialog stands: glass makes it inside that dialog's window, at its foot;
the spec puts snackbars at the bottom of the UI and says dialogs should not be obscured. Recommend: always at the
app window's bottom anchor (above the bottom row or the page's foot), drawn above the scrim; where it would overlap
the dialog's container, the snackbar stands below the container's bottom edge by 8 dp if there is room, else the
planner rules (a one-field dialog's own refusals already go to its error line, so the case is an extra key's card
from a dialog: the Complete end icon's; 2026-12-03: the end icon left, so no extra key cards from a dialog).

Q14. (Planner.) The one-field dialog's width: glass 532 dp (bound by the field's 488 dp library maximum). Recommend a
fixed 560 dp (the spec's maximum) for every one-field editor, so typing never resizes it.

Q15. (Planner.) The caret's width: glass 2.5 dp is the tablet's own; AOSP's `text_cursor_material` (recalled 2 dp)
should be read.

Q16. (Planner.) The floating label: its tracking (the populated tokens give size and line only) and the label room
above the box (half the collapsed label's line box: 8 dp by the tokens, 6 dp on glass by the library's font-metric
computation).

Q17. (Planner.) The error line's appearance: the library animates its indicator text (not read); recommend instant.

## Not in hand

- Material spec: the Buttons page (text button sizes, shapes, disabled look), the Radio button page, the Elevation
  page (the shadow recipe for level 3), the Motion pages (the dialog's and the snackbar's transitions as the spec
  states them), the scrim's opacity as the spec states it (the color roles page does not mention the scrim; the
  library's 0.32 is used and verified on glass).
- AOSP (android-15.0.0_r1), recalled only: `ViewRootImpl.measureHierarchy` with `config_prefDialogWidth` (580 dp),
  `Window.shouldCloseOnTouch` (outside tap on the lift), the window dim layer's color (black) and its animation with
  the window, `Editor`'s caret blink (500 ms), `text_cursor_material` (caret width), the radius of
  `action_bar_item_background_material` (end icon ripple), AppCompat's `ButtonBarLayout` stacking order.
- Library source not read (only resources and bytecode constants): `DeterminateDrawable`'s gap ramp,
  `TextInputLayout.calculateLabelMarginTop`, the error indicator's fade (`IndicatorViewController`),
  `BaseTransientBottomBar`'s anchor margin computation.
- Glass not captured: the progress page, the acknowledged notice, a hovered dialog button or choice row, a pressed
  state, a two-line title.
- Untraced on glass: the 24 dp (sides) and 80 dp (top / bottom) between a dialog's window frame and its visible
  container (the library's inset is 10 dp).
