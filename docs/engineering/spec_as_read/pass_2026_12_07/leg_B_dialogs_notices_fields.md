## Summary

Counts (rows of the tables below): MATCH 68, RECORDED 13, CLOSED 4, MISS 0, LOOK 0, LIB≠SPEC 11, SILENT 11, USE 7. Not settled: 3 rows, where the spec gives the value only as a token swatch (the snackbar's shape and elevation, the text field's container shape). Button stacking is also unsettled; it has no table row (see Not read).

Glass: `tmp/s226/cap/` (palette `system`, dark, today's HEAD). Measured: `d3_question`, `d2_editor`, `d1_value_list`, `d1b_value_list_long`, `n1_snackbar_player`, and `p5_player` for the scrim's reference ground. dp = px / 2. Colors are read through `road.py srgb`. Not captured: the progress dialog, the acknowledged notice, a snackbar on the main page, a snackbar while a dialog stands, a field's error line, and any pressed or hovered state.

1. **USE. The value list's actions.**
   - Spec: the spec's single-selection dialog shows Cancel and OK, with OK disabled until a choice is made (`spec figure: dialogs_guidelines.pdf p.14, p.22, p.41`). It says: "Disable confirming actions (1) until a choice is made" (`dialogs_guidelines.txt:187`). It says: "Basic dialogs can give people the ability to provide confirmation of a choice before committing to it" (`:241`). It says: "If a single action is provided, it must be an acknowledgement action" (`:208`; also `:196`).
   - Ours: one negative button, the Leave word "Cancel", and a row's tap commits at once (`PickerSettingsSurface.java:301-305`).
   - Glass: `d1_value_list` and `d1b_value_list_long` show Cancel alone, at x 1476..1636 px.
   - No `stock_deviations.md` line covers this. The 2026-10-28 line on commit at the tap (`closed_questions.md:1387`) sits under "Reopened or moot by the port".
2. **USE. The progress dialog's one action is Cancel.**
   - Spec: "If a single action is provided, it must be an acknowledgement action" (`dialogs_guidelines.txt:208`).
   - Ours: `setNegativeButton(modal.cancelWord, null)` and no other button (`ModalSurface.java:116`).
   - Closed elsewhere: its form as a dialog (`closed_questions.md`, The subpages under one rule). Its single dismissing action is not closed.
   - Glass: not captured.
3. **LIB≠SPEC. A dialog's width does not follow its content.**
   - Spec: "Min 280dp; Max 560dp" (`dialogs_specs.txt:343`); "Container height Dynamic".
   - Library: AppCompat's window minimum on an xlarge screen is 45 % of the major axis (`values-xlarge-v4.xml:7`, `abc_dialog_min_width_major`). `Base.ThemeOverlay.AppCompat.Dialog.Alert` reads it (AppCompat `values.xml:505-507`). The library's background inset on an h480dp screen is 24 dp at each side (`values-h480dp-v13.xml:4-5`), so a card is at least 470.4 dp wide.
   - Glass:
     - The one-line question is 470 dp (`d3_question.xml`: card [682,577][1622,827]).
     - The editor and the value lists are 532 dp in a 580 dp window (`d2_editor.xml`, `d1_value_list.xml`).
   - The spec's 560 dp maximum holds on glass. The 280 dp lower end, and widths between, are never reached.
   - Reachable: `android:windowMinWidthMajor` / `windowMinWidthMinor` in a dialog theme overlay of ours. Already listed as "TO CHECK: the dialog's width" (`ruled_not_built.md:137`).
4. **LIB≠SPEC. The space above and below a dialog's buttons.**
   - Spec: 24 dp from the body to the actions and 24 dp under them, measured to the 40 dp button band (`dialogs_specs.txt:364, :374`; `spec figure: dialogs_specs.pdf p.9`).
   - Library: the button bar's 14 dp top and bottom padding (`m3_alert_dialog_action_top_padding` / `_bottom_padding`, `values.xml:819-820`, in `layout/m3_alert_dialog_actions.xml`) plus the button's 4 dp inset (`SizeOverlay.Material3Expressive.Button.Small`, `values.xml:5660-5661`). That makes 18 dp.
   - Glass, body to the button's visible pill:
     - The question: 21 dp. Its one-line message sits in the content panel's 48 dp minimum (`m3expressive_alert_dialog.xml`, `contentPanel` `minHeight`).
     - The editor and the long value list: 18 dp each.
   - Glass, pill to the card's bottom: 18 dp on all three.
   - Reachable only by redefining the library's two dimens in our resources. No style attribute sets them.
5. **LIB≠SPEC. The value list's checked radio is secondary, not primary.**
   - Spec: "Radio button icon selected color #6750A4" (primary); unselected on-surface-variant (`radio_button_specs.txt`, Color roles: "1 Primary, 2 On surface variant").
   - Library: the row is a `CheckedTextView` whose drawable is AppCompat's bitmap radio, `?android:attr/listChoiceIndicatorSingle` → `abc_btn_radio_material` (`mtrl_alert_select_dialog_singlechoice.xml`; AppCompat `values.xml:1340`). It is tinted by `abc_tint_btn_checkable`. The checked tint is `colorControlActivated` → `?attr/colorAccent` (AppCompat `values.xml:655`) → `?attr/colorSecondary` (`Base.V14.Theme.MaterialComponents`, `values.xml:3844`).
   - Glass: the checked radio is C0C6DD, the tablet's secondary (`tablet_palette.md:54`), and not primary 387AFF. The unchecked ring is FCFCFF.
   - Reachable: `colorAccent` or `colorControlActivated` in a dialog theme overlay of ours.
6. **LIB≠SPEC. The text field's focused outline is 2 dp.**
   - Spec: "Outlined text field focus outline width 3dp" (`text_fields_specs_tokens.txt`, Outlined, Focused / Outline).
   - Library: `m3_comp_outlined_text_field_focus_outline_width` is 2dp (`values.xml:1150`, through `mtrl_textinput_box_stroke_width_focused`, `:1749`).
   - Glass (`d2_editor`): the focused stroke is 4 px = 2 dp, in 387AFF.
   - Reachable: `boxStrokeWidthFocused` on a TextInputLayout style of ours.
7. **LIB≠SPEC, UNREACHABLE. The snackbar's enter and exit.**
   - Spec: "Android components expand and collapse along the x or y axis as they enter and exit. Scale and z-axis motion is avoided" (`transitions_transition-patterns.txt:199-200`). "a snackbar at the bottom of the screen expands upwards" (`:216-217`). The defaults: Emphasized decelerate 400 ms to enter, Emphasized accelerate 200 ms to exit (`easing_applying-easing-and-duration.txt:37, :40`).
   - Library, enter: `animationMode` fade (`Widget.Material3.Snackbar`, `values.xml:9850`). Alpha 0→1 together with a uniform scale 0.8→1 over `motionDurationLong2` = 500 ms on the emphasized curve (`BaseTransientBottomBar.java:429-450, :937-949`; `values.xml:1807`).
   - Library, exit: alpha alone over `motionDurationMedium1` = 250 ms, also on the emphasized curve.
   - The library ships only the fade and slide modes (`:103-106`).
   - Glass: not captured.
8. **USE. A seven-row value list scrolls by 4 dp.**
   - Spec: "Most dialog content should avoid scrolling" (`dialogs_guidelines.txt:433`).
   - Library: the background inset on an h480dp screen is 80 dp at top and bottom (`values-h480dp-v13.xml:3, :6`). That caps the card at 482 dp. The 7 × 48 dp rows need 4 dp more than the list's room.
   - Glass (`d1b_value_list_long`): the list is scrolled by 8 px, its first row cut to 44 dp ([620,366][1684,454]). The top scroll-indicator line shows.
   - Ours: Waveform Grow's seven values.
9. **LIB≠SPEC. The value list's row text is on-surface-variant.**
   - Spec: "Use the color role on surface for adjacent text labels" (`radio_button_specs.txt`, Adjacent text label color).
   - Library: `Widget.Material3.CheckedTextView` is `textAppearanceBodyLarge` on `colorOnSurfaceVariant` (`values.xml:8939-8941`, through `android:checkedTextViewStyle`, `:7934`).
   - Glass: FCFCFF. Under `system` the tablet's on-surface and on-surface-variant are both FCFCFF (`tablet_palette.md:73, :75`). The two differ under `material`.
   - Reachable: `android:checkedTextViewStyle` in a dialog theme overlay of ours.
10. **LIB≠SPEC. The divider at a scrolling dialog list.**
    - Spec: the dialog's divider is 1 dp in outline, #79747E (`dialogs_specs_tokens.txt:92-97`, the rows carry a warning sign). The divider page gives Outline variant (`divider_specs.txt:58`). The guidelines' figure shows a divider above and below the scrolling list (`spec figure: dialogs_guidelines.pdf p.14, p.22, p.41`).
    - Library: `scrollIndicatorUp` / `Down`, 1 dp `#1f000000` tinted `?android:attr/colorForeground` (`layout/m3expressive_alert_dialog.xml`).
    - Glass (`d1b`): a 1 dp line in 636367, which is FCFCFF at 12 % over 4D4D52. The tablet's outline is A3A3A7 and its outline-variant 44464F.
    - Reachable only through a dialog layout of ours (the `alertDialogStyle`'s `android:layout`).
11. **USE (inferred). A snackbar raised while a dialog stands.**
    - Spec: "Snackbars should be placed at the bottom of a UI"; "Avoid placing a snackbar in front of frequently used touch targets" (`snackbar_guidelines.txt`, Placement). "They shouldn't be obscured by other elements" (`dialogs_guidelines.txt:424-426`).
    - Ours: the snackbar is made on the front dialog's `android.R.id.content` with no anchor (`UiHub.java:211-214, :224-226`).
    - Inference: an alert dialog's content frame is the card itself (`d3_question.xml`: `content` [682,577][1622,827] = the card). `Snackbar.make` seats the bar in the nearest `android.R.id.content` (`Snackbar.java:289-293`), with an 8 dp margin at the bottom (`values.xml:9849`). So the bar would stand inside the card, 8 dp over its bottom edge, over the button bar.
    - Glass: not captured.
12. **USE. The progress indicator has no accessibility label.**
    - Spec: "write an accessibility label that describes the purpose of the progress indicator" (`progress_indicators_accessibility.txt:79-83`).
    - Ours: no `contentDescription` (`modal_surface_progress.xml:22-27`).
    - Glass: not captured.
13. **USE. The titleless dialogs have no accessibility label.**
    - Spec: "The accessibility label for a dialog is typically the same as the dialog's title or headline" (`dialogs_accessibility.txt`, Labeling elements).
    - Ours: the questions, the acknowledged notice and the editor carry no title (`ModalSurface.java:91-95`, `NoticeSurface.java:227-231`, `EditorSurface.java:139-159`). The headline itself is optional (`dialogs_specs.txt:285`). What label the window then carries was not read.
14. **USE (minor). A refusal's error line moves the editor's layout.**
    - Spec: "Swapping supporting text with error text prevents new lines of text from bumping content and changing the layout" (`text_fields_guidelines.txt`, Error text).
    - Ours: the field has no supporting text. The first refusal adds the error line, and the dialog grows by that line (`EditorSurface.java:229-233`; library behavior per the owner's comment, not re-read).
    - Glass: not captured.
15. **LIB≠SPEC. A disabled dialog text button's container.**
    - Spec: "Button text disabled container color #1D1B20, opacity 0.1" (`buttons_specs_tokens.txt`, Button - Color - Text).
    - Library: `Widget.Material3Expressive.Button.TextButton` inherits `m3_button_background_color_selector` from `Widget.Material3.Button` (`values.xml:8773`). Its disabled item is on-surface at 0.12 (`:1542`).
    - Ours: shows only on the value list's Cancel while its Leave is disabled (`PickerSettingsSurface.java:287, :318`).
    - Reachable: a `backgroundTint` list.
    - Glass: not captured.
16. **LIB≠SPEC. The error line's announcement.**
    - Spec: "When there is an error, 'alert' is applied to the role" (`text_fields_accessibility.txt`).
    - Library: a polite live region by default (`TextInputLayout.java:641-644`).
    - Reachable: `errorAccessibilityLiveRegion`.
17. **CLOSED, noted for its LIB≠SPEC side. The dialog's enter and exit.**
    - Spec: expand or collapse along an axis, no scale (`transitions_transition-patterns.txt:199-200`). Enter: Emphasized decelerate 400 ms. Exit: Emphasized accelerate 200 ms (`easing_applying-easing-and-duration.txt:37, :40`).
    - Library: `MaterialAlertDialog.Material3.Animation`. Enter is a fade with a uniform 0.8→1 scale over 400 ms, emphasized decelerate. Exit is a fade over 150 ms, emphasized accelerate (`anim/m3_motion_fade_enter.xml`, `m3_motion_fade_exit.xml`; `values.xml:1813, :1816`).
    - He ruled that the dialogs keep their animation (`closed_questions.md`, The pages' motion, line 1347).

## The basic dialog (the questions, the acknowledged notice, and the container every dialog shares)

**Variant.** `MaterialAlertDialogBuilder` (`ModalSurface.java:91-100`, `NoticeSurface.java:227-231`) under our root theme `Theme.Material3Expressive.DayNight.NoActionBar` (`hover.xml:22`). That theme is `Theme.Material3Expressive.Dark.NoActionBar` at night (`values-night-v8.xml:29`), through `Base.Theme.Material3Expressive.Dark` (`values.xml:2130`).

- **Theme overlay chain.** `materialAlertDialogTheme` = `ThemeOverlay.Material3Expressive.MaterialAlertDialog` (`values.xml:2133`, `:8252`) → `ThemeOverlay.Material3.MaterialAlertDialog` (`:7931`) → `ThemeOverlay.MaterialComponents.MaterialAlertDialog` (`:8360`) → `Base.ThemeOverlay.MaterialComponents.MaterialAlertDialog` (`:2501`) → `Base.V14.ThemeOverlay.MaterialComponents.MaterialAlertDialog` (`:4537`) → AppCompat `ThemeOverlay.AppCompat.Dialog.Alert`.
- **Applying the overlay.** The builder applies `materialAlertDialogTheme` (`MaterialAlertDialogBuilder.java:80-96`).
- **Dialog style and layout.** `alertDialogStyle` = `MaterialAlertDialog.Material3Expressive` (`:5073`), whose layout is `m3expressive_alert_dialog` → `MaterialAlertDialog.Material3` (`:5028`) → `MaterialAlertDialog.MaterialComponents` (`:5093`) → `AlertDialog.AppCompat`.

**Pages read.**
- Whole: `dialogs_specs.txt`, `dialogs_specs_tokens.txt`, `dialogs_guidelines.txt`, `dialogs_accessibility.txt`, `dialogs_overview.txt`.
- Grepped: `elevation_tokens.txt` (component levels), `divider_specs.txt`.
- Figures opened: `dialogs_specs.pdf` p.2 (container tokens), p.7-10 (anatomy, roles, measurement figure and table); `dialogs_guidelines.pdf` p.14-17 (buttons), p.20-23 (basic dialog), p.38-41 (placement, behavior, scrolling).

| property | spec | library 1.14.0 | ours | glass | class |
|---|---|---|---|---|---|
| Use | "Use dialogs for prompts that block an app's normal operation, and for critical information that requires a specific user task, decision, or acknowledgement" (`dialogs_guidelines.txt:44-45`) | — | questions, the progress page, the critical notices | — | MATCH |
| Basic, not full-screen, on a tablet | "Full-screen dialogs are for compact breakpoints only ... For medium and expanded breakpoints, use a basic dialog" (`:283-284`) | basic only | basic | 1152 dp screen | MATCH |
| Container color | Surface container high (`dialogs_specs.txt:308`; tokens `:17-18`) | `backgroundTint` `m3_comp_dialog_container_color` → `colorSurfaceContainerHigh` (`values.xml:5029, :13651`) | inherited | 4D4D52, the tablet's container-high (`tablet_palette.md:82`) | MATCH |
| Corner | 28 dp (`dialogs_specs.txt:337`) | `shapeAppearanceCornerExtraLarge` (`:13652`); `m3_alert_dialog_corner_size` 28dp (`:821`) | inherited | top-left corner fits r ≈ 56 px = 28 dp | MATCH |
| Elevation | Dialogs (modal) at level 3, 6dp (`elevation_tokens.txt:59-66`); the token is a swatch (`dialogs_specs.pdf` p.2) | `android:windowElevation` `m3_alert_dialog_elevation` → level 3 6dp (`:7933, :822, :1430`) | inherited | shadow not measured | MATCH |
| Width | "Min 280dp; Max 560dp" (`dialogs_specs.txt:343, :352-355`) | 45 % window minimum on xlarge (AppCompat `values-xlarge-v4.xml:7`), less the 24 dp side insets (`values-h480dp-v13.xml:4-5`): at least 470.4 dp; cap the platform's preferred dialog width (AOSP default 320dp, `config.xml:189`; the tablet's own value not read) | inherited | question 470 dp; editor and value list 532 dp in a 580 dp window | LIB≠SPEC |
| Top, left, right padding | 24 dp (`:364`) | `dialogPreferredPadding` 24dp (AppCompat `abc_dialog_padding_material`, `values.xml:106`); no-title spacer `m3expressive_alert_dialog_top_padding` 24dp (`values.xml:1513`) | inherited | spacer 577→625 px = 24 dp; message from x 730 = 24 dp in | MATCH |
| Headline to body | 16 dp (`:368`) | `m3_alert_dialog_title_bottom_margin` 16dp (`:825`) | inherited | value list title bottom 570 → list 602 px = 16 dp | MATCH |
| Body to actions | 24 dp to the 40 dp button band (`:374`; `dialogs_specs.pdf` p.9) | 14 dp bar padding + 4 dp button inset = 18 dp (`:820`, `:5660`); content panel `minHeight` 48dp | inherited | question 21 dp, editor 18 dp, long value list 18 dp | LIB≠SPEC |
| Actions to the bottom edge | 24 dp (`dialogs_specs.pdf` p.9) | 4 + 14 = 18 dp (`:819`, `:5661`) | inherited | 18 dp on all three | LIB≠SPEC |
| Alignment without an icon | Start-aligned (`:361`) | start | inherited | start | MATCH |
| Headline | optional (`:285`); Headline Small 24/32/400 on on-surface (tokens `:75-88`; roles `:314`) | `MaterialAlertDialog.Material3.Title.Text` → Headline Small on `colorOnSurface` (`:13653-13654`); Expressive allows up to 4 lines (`:5084-5087`) | none on questions and notices; the value list carries its row's name | value list title FCFCFF, 33 dp line | MATCH |
| Supporting text | Body Medium 14/20/400/0.25 on on-surface-variant (tokens `:99-114`; roles `:317`) | `MaterialAlertDialog.Material3.Body.Text` (`:13655-13656`) | inherited | FCFCFF (`tablet_palette.md:75`), 21 dp line | MATCH |
| Divider | optional, 1 dp, #79747E (tokens `:90-97`, both rows carry a warning sign); the divider page gives Outline variant (`divider_specs.txt:58`) | scroll indicators: 1 dp `#1f000000` on `?android:colorForeground` (`m3expressive_alert_dialog.xml`) | inherited | `d1b`: 636367 line at the list's top | LIB≠SPEC |
| Scrim | role Scrim (`dialogs_specs.txt:323`) | `android:backgroundDimAmount` `m3_comp_scrim_container_opacity` 0.32 (`values.xml:4547, :1180`) | inherited | page 17171A → 101012 (× 0.69, black at about 32 %) | MATCH |
| Position | "Basic dialogs appear in a center position by default" (`dialogs_guidelines.txt:386`); custom placement keeps 56 dp from the edges (`:405`) | centered; background insets 24 dp at the sides, 80 dp top and bottom on h480dp (`values-h480dp-v13.xml:3-6`) | inherited | question centered between the bars (window [634,417][1670,987]) | MATCH |
| Scrolling | "the dialog title is pinned at the top, with buttons pinned at the bottom" (`:433-435`) | `topPanel` and `buttonPanel` outside the scrolled panel (`m3expressive_alert_dialog.xml`) | inherited | `d1b`: title and Cancel fixed, the list scrolls | MATCH |
| Number of actions (question) | "Dialogs should contain a maximum of two actions" (`:206`) | — | two on every table (`ModalSurface.java:88-103`) | Cancel, Delete | MATCH |
| Action order | "The confirmation button is always closest to the edge"; dismissive to the left (`:179-192`) | neutral, spacer, negative, positive (`layout/m3_alert_dialog_actions.xml`) | dismissing = negative, affirmative = positive | Cancel 1246..1406, Delete 1422..1574 px | MATCH |
| Acknowledged notice's one action | "A single action may be provided only if it's an acknowledgement" (`:196`; figure p.16, "OK") | — | `android.R.string.ok` positive (`NoticeSurface.java:229`) | not captured | MATCH |
| Acknowledged notice: no headline | — | — | — | not captured | RECORDED ("An acknowledged notice") |
| Acknowledged notice closing by itself | — | — | — | — | RECORDED ("An acknowledged notice whose cause ends") |
| A button dismissing its dialog | — | a button dismisses | it sends its command | — | RECORDED ("A dialog's buttons") |
| Unsaved-work question's dismissing action | — | — | Discard in the negative seat | — | RECORDED ("The unsaved-work question's dismissing action") |
| Back and a tap outside | "remain on screen until confirmed, dismissed, or a required action has been taken" (`:31-32`) | cancelable, outside-touch cancel (`MaterialAlertDialogBuilder.java:167`, `InsetDialogOnTouchListener`) | sends Cancel's answer | — | MATCH |
| Accessibility label | "typically the same as the dialog's title or headline" (`dialogs_accessibility.txt`) | the window takes its label from `setTitle` (RECALLED) | none on questions, notices, editor | not in a uiautomator dump | USE |
| A dialog's form for these pages | — | — | — | — | CLOSED (The subpages under one rule: "A page, or anything but a dialog, for the questions, the progress page and the failure to be acknowledged") |

Notes:
- The 21 dp on the question comes from the content panel's 48 dp `minHeight` (`m3expressive_alert_dialog.xml`). Below it, a one-line message (24 + 21 dp) leaves 3 dp of slack (577→673 px).
- Every 20 sp line measures 21 dp on this tablet, and the buttons are 49 dp in place of 48 dp. The system's font scale was not read.

## The dialogs' actions (the text button)

**Variant.** `buttonBarPositiveButtonStyle` / `buttonBarNegativeButtonStyle` = `Widget.Material3Expressive.Button.TextButton.Dialog` (`values.xml:8254-8256`). Its chain:
- `Widget.Material3Expressive.Button.TextButton.Dialog` (`:10199`)
- `Widget.Material3Expressive.Button.TextButton` (`:10194`)
- `Widget.Material3Expressive.Button` (`:10121`)
- `Widget.Material3.Button` (`:8754`)
- `Widget.MaterialComponents.Button` (`:10567`)

Its theme overlay is `ThemeOverlay.Material3Expressive.Button.TextButton` → `ThemeOverlay.Material3.Button.TextButton` (`:8181`, `:7685`). Its size overlay is `SizeOverlay.Material3Expressive.Button.Small` (`:5655`).

**Pages read.**
- `buttons_specs.txt`: grep of the color table, text button states, shape morph and size table.
- `buttons_specs_tokens.txt`: Button - Color - Text and Button - Size - Small, whole.
- The dialogs' tokens.
- Figures: none of `buttons_specs.pdf` (the numbers are in the text and token tables).

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Height | 40 dp (Size - Small, "Button small container height 40dp") | 48 dp with 4 dp insets top and bottom (`:5658-5661`) | inherited | view 49 dp, pill 41 dp | MATCH |
| Side padding | 16 dp (Size - Small; `buttons_specs.txt`: baseline 24 "Not recommended. Use 16dp") | `m3_comp_button_small_leading_space` / `_trailing_space` 16dp (`:956, :958`) | inherited | — | MATCH |
| Between buttons | 8 dp (`dialogs_specs.txt:367`) | `layout_marginStart` `m3_btn_dialog_btn_spacing` 8dp (`:10202, :869`) | inherited | 1406→1422 and 1492→1508 px = 8 dp | MATCH |
| End seat | 24 dp padding | bar `paddingRight` `dialogPreferredPadding` | inherited | Delete ends at 1574 = 1622 − 48 px | MATCH |
| Minimum width | silent | `m3_btn_dialog_btn_min_width` 64dp (`:868`) | inherited | OK 64 dp | SILENT |
| Type | Label Large 14/20/500/0.1 (dialog tokens `:27-36`) | `labelTextAppearance` → `textAppearanceLabelLarge` (`:5665, :13605`) | inherited | — | MATCH |
| Label color, every state | primary (dialog tokens `:39-40, :121, :136, :151`; Color - Text) | `colorOnContainer` → `m3_comp_button_text_icon_color` = `colorPrimary` (`:7687, :13608`) through `m3_button_foreground_color_selector` | inherited | 387AFF on Cancel, Delete, OK (the tablet's primary) | MATCH |
| Container at rest | "invisible at rest" (`buttons_specs.txt`, Text button style states) | `colorContainer` transparent (`:7688`) | inherited | none seen | MATCH |
| Disabled label | on-surface 0.38 (Color - Text) | foreground selector's disabled item (`color/m3_button_foreground_color_selector.xml`) | inherited | not captured | MATCH |
| Disabled container | on-surface at 0.1 (Color - Text, "Button text disabled container opacity 0.1") | on-surface at 0.12 (`m3_button_background_color_selector`; `:8773, :1542`) | inherited | not captured | LIB≠SPEC |
| Shape at rest and pressed | round Full; pressed 8 dp for Small (`buttons_specs.txt`, the shape table) | `m3expressive_button_shape_state_list`: pressed `CornerSmall`, rest Small Round (`:5666-5668`) | inherited | not captured | MATCH |
| Shape morph spring | 0.9 / 1400 (Size - Small) | `motionSpringFastSpatial` | Standard.Fast.Spatial (`hover.xml:51`) | not captured | MATCH |
| Pressed state layer | primary at 0.1 (dialog tokens `:156-159`) | `m3_button_ripple_color_selector` on `colorOnContainer` | stock ripple | not captured | MATCH |
| Hovered state layer | primary at 0.08 (dialog tokens `:126-129`) | ripple's hover, not drawn on this tablet | `HoverLayer` | not captured | RECORDED ("Hover") |

## The progress dialog

**Variant.** The basic dialog above, with a custom view (`modal_surface_progress.xml`). Its `LinearProgressIndicator` takes the theme's `linearProgressIndicatorStyle` = `Widget.Material3Expressive.LinearProgressIndicator` (`values.xml:2177`, `:10274`), which adds no item to `Widget.Material3.LinearProgressIndicator` (`:9332-9339`). It is determinate (`modal_surface_progress.xml:27`).

**Pages read.**
- Whole: `progress_indicators_specs.txt`, `progress_indicators_specs_tokens.txt`.
- Grepped: `progress_indicators_guidelines.txt` (the wait table, placement, shape, stop indicator, padding) and `progress_indicators_accessibility.txt`.
- Figures opened: `progress_indicators_specs.pdf` p.7-10 (wave measures, linear size figure, the 4 dp inset).

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Kind | "Long (over 5s): Use a progress indicator"; determinate for "Known progress" (`progress_indicators_guidelines.txt:61, :98`) | — | determinate on the batch's fraction | not captured | MATCH |
| Shape | "Flat (default)" (specs, Configurations) | flat; wavy is the separate `.Wavy` style (`:10275`) | inherited | not captured | MATCH |
| Track, gap, stop indicator | 4 / 4 / 4 dp (specs tokens; `progress_indicators_specs.pdf` p.9, first row) | `:9333, :9337, :9338` → `:1169-1171` | inherited | not captured | MATCH |
| Ends | round (p.9 figure) | `trackCornerRadius` 50 % (`:9336`) | inherited | not captured | MATCH |
| Colors | active Primary, track Secondary container, stop Primary (specs roles and tokens) | `:9334-9335` → `:13891-13892` | inherited | not captured | MATCH |
| Placement | "It can also be placed in the middle of a container"; "The padding on each end should be 4dp minimum" (`:194-197, :278`) | — | under the message, 24 dp from the card's sides (`modal_surface_progress.xml:19-20`) | not captured | MATCH |
| Message, bar and count steps | silent: no progress-dialog figure | no step between a message and a custom view | 16 dp, then 8 dp; count in Body Small on on-surface-variant (`modal_surface_progress.xml:26, :33-35`) | not captured | SILENT |
| Progress change motion | silent | `setProgressCompat(animated)`, the drawable's spring (not re-read) | animated on update (`ModalSurface.java:135-138`) | not captured | SILENT |
| One action, Cancel | "If a single action is provided, it must be an acknowledgement action" (`dialogs_guidelines.txt:208`) | — | `setNegativeButton(modal.cancelWord, null)` (`ModalSurface.java:116`) | not captured | USE |
| A tap outside | — | cancels | ignored | — | RECORDED ("The progress dialog") |
| Accessibility label | "write an accessibility label that describes the purpose of the progress indicator" (`progress_indicators_accessibility.txt:79-83`) | none set by the style | none (`modal_surface_progress.xml:22-27`) | not captured | USE |

## The timed notice (the snackbar)

**Variant.** `Snackbar.make` (`NoticeSurface.java:167`) under the window's theme.
- **Style chain.** `snackbarStyle` = `Widget.Material3.Snackbar` (`Base.V14.Theme.Material3.Dark`, `values.xml:2672`) → `Base.Widget.Material3.Snackbar` (`:4839`) → `Base.Widget.MaterialComponents.Snackbar` (`:4961`) → `Widget.Design.Snackbar` (`:8532`).
- **Layout on the tablet.** `layout-sw600dp-v13/mtrl_layout_snackbar.xml`: `wrap_content`, `bottom|center_horizontal`.
- **Anchor.** `setAnchorView(hub.noticeAnchor())` (`NoticeSurface.java:168`; `UiHub.java:224-228`).

**Pages read.**
- Whole: `snackbar_specs.txt`, `snackbar_specs_tokens.txt` (through the text page's tables), `snackbar_guidelines.txt`, `snackbar_accessibility.txt`, `snackbar_overview.txt`.
- Figures opened: `snackbar_specs.pdf` p.2 (container tokens), p.6-8 (roles, measurements, configurations); `snackbar_guidelines.pdf` p.25-28 (responsive layout, tablet placement).
- Library source read: `BaseTransientBottomBar.java`, `Snackbar.java`.

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Use | low priority, "Snackbars may not have a button, and can disappear automatically" (`dialogs_guidelines.txt:68-70`) | — | timed cards | — | MATCH |
| Container color | Inverse surface (specs roles) | `colorSurfaceInverse` (`:4842, :13959`) | inherited | FCFCFF, the tablet's inverse surface (`tablet_palette.md:76`) | MATCH |
| Text | Body Medium 14/20/400/0.25 on Inverse on surface (specs tokens, Supporting text; roles) | `Widget.Material3.Snackbar.TextView` (`:9857-9860, :13961-13962`) | inherited | 010102 (`tablet_palette.md:77`) | MATCH |
| Height, one line | 48 dp (tokens; `snackbar_specs.pdf` p.7) | 14 + 20 + 14 dp (`design_snackbar_padding_vertical`, `:811`) | inherited | 1102..1199 px = 49 dp | MATCH |
| Text inset | 16 dp from the leading edge (`snackbar_specs.pdf` p.7) | 8 dp container padding + 8 dp text margin (`:4963, :11030`; `:1737-1738`) | inherited | text from x 865, 16.5 dp in | MATCH |
| Shape | a token swatch only (`snackbar_specs.pdf` p.2-3) | `shapeAppearanceCornerExtraSmall`, 4 dp (`:9851, :13960`) | inherited | corner about 8 px = 4 dp | not settled |
| Elevation | a token swatch; shadow #000000 (`snackbar_specs.pdf` p.2); the elevation table lists no snackbar | level 3, 6dp (`:9852, :1254`) | inherited | shadow seen above the foot row (121215 → 161619 over 17171A) | not settled |
| Alignment on a tablet | "can be left-aligned or center-aligned"; "Don't place snackbars flush to one edge" (`snackbar_guidelines.txt`; `snackbar_guidelines.pdf` p.27-28) | centered (`layout-sw600dp-v13/mtrl_layout_snackbar.xml`) | inherited | 832..1472 px, centered on 1152 | MATCH |
| Width on a tablet | "scale horizontally to accommodate longer text strings ... 40-60 characters" (guidelines, Medium & expanded) | min 320 dp, max 576 dp (`values-sw600dp-v13.xml:7-8`) | inherited | 320 dp (the minimum) for "No render is selected" | SILENT |
| Lines on a tablet | "aim for a single line of text" (guidelines) | 1 line, ellipsized (`values-sw600dp-v13.xml:14`; `:11023`) | inherited | one line | MATCH |
| Above bottom controls | "can be nudged upwards to avoid overlapping with ... docked toolbars"; not "in front of frequently used touch targets" (guidelines, Placement) | `layout_margin` 8dp (`:9849, :1426`); bottom margin measured to the anchor's top (`BaseTransientBottomBar.java:898-912`) | anchored on the page's foot row or the main page's bottom row (`UiHub.java:224-228`) | 8 dp above the render player's foot (1199 → 1216 px); main page not captured | MATCH |
| Inside a dialog's window | "Snackbars should be placed at the bottom of a UI"; dialogs "shouldn't be obscured by other elements" (`dialogs_guidelines.txt:424-426`) | seated in the nearest `android.R.id.content` (`Snackbar.java:289-293`) | the front dialog's content frame, no anchor (`UiHub.java:211-214, :226`) | not captured; the content frame is the card (`d3_question.xml`) | USE |
| Duration | "can auto-dismiss after 4–10 seconds" (guidelines, Behavior) | a duration in ms; the accessibility timeout on top (`Snackbar.java:464`) | 4000 (`NoticeSurface.java:102`) | — | MATCH |
| One at a time | "Only one snackbar may be displayed at a time"; an updated one "can immediately replace" (guidelines) | `SnackbarManager` replaces | the newest new card (`NoticeSurface.java:154-188`) | — | MATCH |
| Announcement | "use a live region with a polite (queued) announcement"; don't take focus (`snackbar_accessibility.txt`) | `ACCESSIBILITY_LIVE_REGION_POLITE` (`BaseTransientBottomBar.java:383`) | inherited | — | MATCH |
| Action, close icon | optional (anatomy) | hidden by default | none | none | MATCH |
| Swipe | — | inside a CoordinatorLayout | none | — | RECORDED ("A timed notice's swipe") |
| The brain's 5 s clock | — | — | — | — | RECORDED ("A timed notice's length") |

## The one-field editor dialog and its text field

**Variant.**
- **The dialog.** The basic dialog with a custom view (`EditorSurface.java:139-168`, `editor_surface_dialog.xml`). Its window's soft-input mode is set to `SOFT_INPUT_STATE_ALWAYS_VISIBLE` (`EditorSurface.java:164-166`), which replaces the overlay's `adjustPan`.
- **The field.** The theme's `textInputStyle` → `textInputOutlinedStyle` = `Widget.Material3.TextInputLayout.OutlinedBox` (`values.xml:2679-2680`, `:9988`) → `Widget.MaterialComponents.TextInputLayout.OutlinedBox` (`:11099`) → `Base.Widget.MaterialComponents.TextInputLayout` (`:4982`) → `Widget.Design.TextInputLayout` (`:8552`).
- **The edit text.** `Widget.Material3.TextInputEditText.OutlinedBox` (`:9934`) → `Base.Widget.MaterialComponents.TextInputEditText` (`:4968`).

**Pages read.**
- `text_fields_specs.txt`: the outlined part (`:718-921`) and the measurement table.
- `text_fields_specs_tokens.txt`: the Outlined set, whole.
- Whole: `text_fields_guidelines.txt`, `text_fields_accessibility.txt`.
- The dialogs pages for a dialog that holds a field.
- Figures: none of `text_fields_specs.pdf` (the measurement table is in the text).
- Library source read: `TextInputLayout.java`, `EndCompoundLayout.java`, `IndicatorViewController.java`.

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Basic dialog for input on a tablet | full-screen dialogs for form fields "are for compact breakpoints only ... For medium and expanded breakpoints, use a basic dialog" (`dialogs_guidelines.txt:276-284`) | — | basic dialog | 532 dp card | MATCH |
| Variant | outlined or filled: "The variant of text field used can depend on style alone" (`text_fields_guidelines.txt`, Choosing) | the theme's outlined | inherited | outlined | MATCH |
| Label | "Every text field should have a label"; always visible, never truncated (guidelines, Label text) | layout hint | the model's words (`EditorSurface.java:115`) | "Title" on the outline | MATCH |
| Container height | 56 dp (specs, measurements) | 17 + 17 dp padding + Body Large (`:4977-4978`) | inherited | box 301..415 px = 57 dp | MATCH |
| Side padding, no icons | 16 dp (specs, measurements) | 16 dp (`:4972-4975`) | inherited | long text scrolled; not measurable | MATCH |
| Rest outline | 1 dp, Outline (tokens) | 1dp (`:1151`), `m3_textfield_stroke_color` → `colorOutline` (`:13874`) | inherited | not captured (focused only) | MATCH |
| Focused outline width | 3 dp (tokens, Focused / Outline) | 2dp (`:1150, :1749`) | inherited | 4 px = 2 dp | LIB≠SPEC |
| Focused outline color | Primary (tokens) | `colorPrimary` (`:13866`) | inherited | 387AFF | MATCH |
| Container shape | a token swatch only | `shapeAppearanceCornerExtraSmall`, 4 dp (`:13856`) | inherited | corner about 8 px = 4 dp | not settled |
| Floated label | 12/16; focused Primary (tokens, populated and Focused / Label text) | `hintTextAppearance` Body Small (`:10011, :13876`); `m3_textfield_label_color` focused `colorPrimary` | inherited | 387AFF | MATCH |
| Input text | Body Large 16/24/400/0.5 on On surface (tokens) | `:9935-9936`; `:13871-13872` | inherited | — | MATCH |
| Caret | Primary (tokens, Caret) | `colorControlActivated` → caret macro `colorPrimary` (`:2486, :13855`) | inherited | hidden by the selection | MATCH |
| Selection highlight | silent | the theme's `textColorHighlight` | inherited | 4168BA, which is 387AFF at about 0.6 over 4D4D52 (computed) | SILENT |
| Width on a large screen | "text fields should not span the full width of a large screen" (guidelines, Adaptive) | max 488 dp (`:4987, :1556`) | `match_parent` in the card | 484 dp | MATCH |
| Error text and icon | Body Small in Error; trailing error icon "strongly recommended" (tokens; guidelines, Error icon) | `:10001-10002, :10009`; `mtrl_ic_error` (`:4990`) | `setError` (`EditorSurface.java:240-247`) | not captured | MATCH |
| Error icon's label | "When an icon has no actionable role, like an error icon, the label is 'Error.'" (`text_fields_accessibility.txt`) | "Error" (`EndCompoundLayout.java:241-242`; `values.xml:1882`) | inherited | — | MATCH |
| Error announcement | "'alert' is applied to the role" (`text_fields_accessibility.txt`) | polite live region (`TextInputLayout.java:641-644`) | inherited | — | LIB≠SPEC |
| Error appearing | "Swapping supporting text with error text prevents new lines of text from bumping content" (guidelines, Error text) | the line is added at the first error (owner's comment, not re-read) | no supporting text; the dialog grows by one line once (`EditorSurface.java:229-233`) | not captured | USE |
| Errors inline | "Errors about the dialog fields should always appear inline where they occur" (`dialogs_guidelines.txt:336`) | — | the field's own error line | not captured | MATCH |
| Confirm word | the basic dialog's figure confirms with OK (`dialogs_guidelines.txt:248`; "Avoid ... OK" is under Full-screen dialog, `:301-302`) | — | `android.R.string.ok` | OK | MATCH |
| Not obscured by the keyboard | "They shouldn't be obscured by other elements" (`dialogs_guidelines.txt:424-426`) | overlay `adjustPan` (AppCompat `values.xml:944`), replaced by our `setSoftInputMode` | the window seats itself above the keyboard | card 241..569 px, keyboard from about 750 px | MATCH |
| Top seat | 24 dp padding (`dialogs_specs.txt:364`) | — | `dialogPreferredPadding` on top (`editor_surface_dialog.xml:24`) | field layout top 289 = card 241 + 24 dp | MATCH |
| Text selected whole at the open | — | — | — | selection shown | RECORDED ("A field at its open") |
| No suggestions, no extract view | — | — | — | — | RECORDED ("A field's keyboard") |
| No end icon, nothing completes | icons optional (guidelines, Icons) | none by default | none | none | MATCH |
| The label, the keyboard | — | — | — | — | CLOSED (The port to Material 3: "A text field with no label"; The subpages under one rule: "Anything moving for the keyboard") |

## The value list (single-choice dialog)

**Variant.** `MaterialAlertDialogBuilder.setTitle(...).setSingleChoiceItems(...)` with one negative button (`PickerSettingsSurface.java:301-308`).
- **Row.** `singleChoiceItemLayout` = `mtrl_alert_select_dialog_singlechoice` (`MaterialAlertDialog.MaterialComponents`, `values.xml:5098`): a `CheckedTextView` with a minimum height of `listPreferredItemHeightSmall` 48dp (AppCompat `values.xml:120`). It has 20 dp start padding (`abc_select_dialog_padding_start_material`, AppCompat `:128`) and 20 dp drawable padding. Its drawable is `?android:attr/listChoiceIndicatorSingle` = `abc_btn_radio_material` (AppCompat `:1340`). The radio is AppCompat's PNG pair, its ring 20 dp in a 32 dp box (the xhdpi PNGs' alpha > 127 measures 40 px).
- **Tint.** `abc_tint_btn_checkable`, attached by `AppCompatDrawableManager` (its `TINT_CHECKABLE_BUTTON_LIST`, read in `appcompat-1.7.0` `classes.jar`).
- **Text.** `Widget.Material3.CheckedTextView` (`:8939`).

**Pages read.**
- Whole: `radio_button_specs.txt`.
- Grepped: `lists_specs.txt` (one-line item, spacing, leading radio), `lists_guidelines.txt` (radio, dividers), `selection_page.txt`, `divider_specs.txt`.
- The dialogs pages, with `dialogs_guidelines.pdf` p.14, p.22, p.41.

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| A settings choice in a dialog | the guidelines' "Phone ringtone" dialog over Settings (`dialogs_guidelines.pdf` p.22) | — | a value list over Settings | `d1`, `d1b` | MATCH |
| Headline | optional; the ringtone figure carries one | Title Panel, 24 dp top padding (`:5076-5080`) | the row's name | "Palette", "Waveform Grow", 24 dp from the top | MATCH |
| Actions | Cancel and OK, OK disabled until a choice (`:187`; p.14, p.22, p.41); one action only for an acknowledgement (`:196, :208`) | the list's tap does not dismiss (RECALLED) | one Cancel; the tap commits (`:303-305`) | Cancel alone | USE |
| Row height | the dialogs pages state none; a one-line list item is 56 dp (`lists_specs.txt:177`); the ringtone figure measures about 48 dp (approximate, off p.22) | 48 dp | inherited | 96 px = 48 dp | SILENT |
| Radio size | icon 20 dp (`radio_button_specs.txt`, Measurements) | 20 dp ring in a 32 dp box | inherited | ring 672..711 px = 20 dp | MATCH |
| Radio colors | selected Primary, unselected On surface variant (radio specs) | checked `colorControlActivated` → `colorAccent` → `colorSecondary`; unchecked `colorControlNormal` → `textColorSecondary` → on-surface-variant (`:3844`; AppCompat `:655`; `:2559`) | inherited | checked C0C6DD, unchecked FCFCFF | LIB≠SPEC |
| Row text | adjacent label On surface (radio specs); Body Large (lists) | Body Large on `colorOnSurfaceVariant` (`:8940-8941`) | inherited | FCFCFF | LIB≠SPEC |
| Radio and text seat | silent; p.22 shows the ring at about the 24 dp edge and the text at about 79 dp (approximate) | 20 dp + 32 dp box + 20 dp | inherited | ring at 26 dp, text at 72 dp | SILENT |
| Check motion | silent (radio page has no motion) | the PNG selector, no animation | inherited | at once | SILENT |
| Scrolling | "Most dialog content should avoid scrolling" (`:433`) | 80 dp top and bottom insets cap the card at 482 dp (`values-h480dp-v13.xml:3, :6`) | seven rows for Waveform Grow | scrolled 8 px, first row cut to 44 dp, top indicator showing | USE |
| A list you only pick from is a dialog | — | — | — | — | RECORDED ("A list's surface") |
| A row's hover | — | — | — | not captured | RECORDED ("The hover's color on a choice list's row") |
| A row's hovered state | — | — | — | not captured | RECORDED ("The hover layer's start and a list row's hovered state") |

## The states and the motion of these surfaces

**Pages read.**
- `transitions_transition-patterns.txt`, Enter and exit (`:180-230`).
- `transitions_applying-transitions.txt`, Clean fades and Enter and Exit (`:126-153, :295-320`).
- `easing_applying-easing-and-duration.txt` (`:25-55, :113-136, :177-197`).
- Library: `anim/m3_motion_fade_enter.xml`, `m3_motion_fade_exit.xml`; `BaseTransientBottomBar.java`; `TextInputLayout.java`, `IndicatorViewController.java`.

| property | spec | library | ours | glass | class |
|---|---|---|---|---|---|
| Dialog enter | Android "expand ... along the x or y axis"; "Scale and z-axis motion is avoided" (`transitions_transition-patterns.txt:199-200`); Emphasized decelerate 400 ms to enter (`easing_applying-easing-and-duration.txt:37`) | alpha 0→1 with scale 0.8→1, 400 ms, emphasized decelerate (`m3_motion_fade_enter.xml`; `values.xml:1813`) | inherited | not captured | CLOSED (The pages' motion: "the dialogs keep theirs by the same word") |
| Dialog exit | collapse; Emphasized accelerate 200 ms (`easing_applying-easing-and-duration.txt:40`); "If a fade is needed, like with a Dialog ... use a short duration" (`transitions_applying-transitions.txt:142-144`) | alpha 1→0, 150 ms, emphasized accelerate (`m3_motion_fade_exit.xml`; `:1816`) | inherited | not captured | CLOSED (the same line) |
| Snackbar enter | "a snackbar at the bottom of the screen expands upwards" (`transitions_transition-patterns.txt:216-217`); no scale (`:199-200`) | alpha with scale 0.8→1, 500 ms, emphasized (`BaseTransientBottomBar.java:429-450, :937-949`; `:1807`) | inherited | not captured | LIB≠SPEC, UNREACHABLE |
| Snackbar exit | collapse; Emphasized accelerate 200 ms | alpha, 250 ms, emphasized (`:431-435, :958-969`; `:1810`) | inherited | not captured | LIB≠SPEC, UNREACHABLE |
| Text field label float | silent (a video) | 400 ms, emphasized (`TextInputLayout.java:4613-4617`) | the field opens focused, its label already floated | — | SILENT |
| Error line in and out | silent | caption fade and translation on `motionDurationShort4` / `Medium4` (`IndicatorViewController.java:132-143, :348-369`) | inherited | not captured | SILENT |
| Scrim | role Scrim | black at 0.32, the platform's dim with the window | inherited | 32 % measured (the dialog table) | MATCH |
| Snackbar in a dialog, motion | — | the same fade in the dialog's frame | — | not captured | SILENT |

## Not read / not settled

- **Spec values only as swatches, with no number.** The snackbar container's shape and elevation, and the outlined field's container shape. The library gives 4 dp, level 3 and 4 dp, and the glass shows corners of about 4 dp.
- **Button stacking.** Its order when two labels do not fit: spec "Confirming actions appear above dismissive actions" (`dialogs_guidelines.txt:218-219`); the library's `ButtonBarLayout` and the Expressive dialog button's `maxLines` 2 (`values.xml:10203`). Not read in AppCompat source and not exercised; not settled.
- **The tablet's preferred dialog width** (`config_prefDialogWidth`, which caps a wrap-content dialog window). AOSP's default file says 320dp (`config.xml:189`). The tablet's dialogs measure a 580 dp window. The tablet's value and AOSP's `values-large` / `values-sw600dp` overrides were not read.
- **What label a titleless `AlertDialog` window carries for accessibility** (`AlertController.setTitle`'s window title): not read.
- **The progress indicator's default content description** (`BaseProgressIndicator`): not read.
- **The single-choice list's click behavior** (no dismiss on a tap) and how its scroll is seated at the checked row: not read in AppCompat source. On glass the list scrolled 8 px.
- **The library's selection highlight** (`textColorHighlight`): its resource was not re-read; the glass value fits primary at about 0.6.
- **Figures not opened:** `buttons_specs.pdf`, `text_fields_specs.pdf`, `lists_specs.pdf`, and `progress_indicators_specs.pdf` p.2-6. The numbers came from their text and token tables.
- **Pages read only by grep:** `motion_how-it-works.txt` and `motion_specs_tokens.txt` were not opened. The spring for a dialog button's morph rests on leg A's reading.
- **Glass not captured.** Captures that would settle rows:
  1. The progress dialog during a batch: its bar's track, stop indicator, colors, the 16 dp and 8 dp steps, the count's type, and the card's width.
  2. An acknowledged notice (the OK dialog), one card and two cards: the width, the one action's seat, the message lines.
  3. A snackbar on the main page: its seat above the bottom row and its width.
  4. A snackbar raised while a question or an editor stands: whether it is drawn inside the card over the buttons.
  5. The editor after a refused commit: the error line, the error icon, the stroke and label in error, and the dialog's growth.
  6. The value list's Cancel disabled, if the model can produce it: the 12 % container.
  7. A press held on a dialog button (the 8 dp pressed shape and the ripple) and on a value-list row; a stylus hovering a dialog button and a row.
  8. The enter and exit of a question and of a snackbar, recorded with `screenrecord`.
  9. The same dialogs under `material` and in light mode (the on-surface vs on-surface-variant row text; the radio's secondary vs primary).

## Stale lines seen

- **`ModalSurface.java:31-32`** ("the library's button bar (mtrl_alert_dialog_actions.xml) seats the negative ..."). Under our theme the dialog's layout is `m3expressive_alert_dialog.xml` (`MaterialAlertDialog.Material3Expressive`, `values.xml:5073-5074`). That layout includes `m3_alert_dialog_actions.xml`. The seat order is the same: neutral, spacer, negative, positive.
- **`editor_surface_dialog.xml:14-16`** ("the padding the Material 3 alert dialog's title panel takes: MaterialAlertDialog.Material3.Title.Panel"). Under our theme the title panel is `MaterialAlertDialog.Material3Expressive.Title.Panel` (`ThemeOverlay.Material3Expressive.MaterialAlertDialog`, `values.xml:8258`). That panel sets `dialogPreferredPadding` at the sides and `m3expressive_alert_dialog_top_padding` on top (`:5076-5080`). `MaterialAlertDialog.Material3.Title.Panel` adds no item of its own (`:5060`, an empty style on `MaterialAlertDialog.MaterialComponents.Title.Panel`). The value, 24 dp, is unchanged.
- **`docs/engineering/spec_as_read/ledger/02_dialogs_notices_fields.md:110`** ("not the library's 10 dp inset; the source was not traced"). The source is `values-h480dp-v13.xml:3-6`: `mtrl_alert_dialog_background_inset_*` is 24 dp at the sides and 80 dp at top and bottom on any screen 480 dp or taller.
- **The same file, `:100`** ("config_prefDialogWidth (580 dp on large screens) ... recalled"). AOSP's default is 320dp (`core_res_res_values__config.xml:189`). The 580 dp is what the tablet's dialog windows measure (`d2_editor.xml`, `d1_value_list.xml`); the qualified overrides were not read.
- **The same file, section 4**, "the radio button's page is NOT IN HAND": it is in hand (`reply_specs2/.../radio_button_specs.txt`). Its "Radio colors (Material radio button) ... selected primary" row describes Material's radio button, not the dialog's row. The dialog draws AppCompat's `abc_btn_radio_material` tinted `colorAccent` = `colorSecondary`: C0C6DD on glass.
