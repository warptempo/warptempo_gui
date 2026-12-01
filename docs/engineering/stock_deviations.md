# Where the interface departs from stock Material / Android

Material 3 as Google writes it, in Android's own components, is the interface's authority (architect 2026-11-29 / 30; CLAUDE.md's Doctrine): where Material or Android has a default, the app takes it. WHICH DEFAULT, WHERE THEY DIFFER, is the Doctrine's ORDER OF AUTHORITY (architect 2026-12-01): Material's written spec, then Material's library, then the Android platform as Google writes it, then the tablet's own build only where it agrees, then, where none speaks, the nearest analog; "stock's" in the tables below is the highest level that speaks. This file is the ONE list of the places where the program knowingly does something else, so they can be looked at together. One line each: ours, stock's, why, and the owner whose comment holds the rule. What the program takes FROM stock is not listed anywhere: it is simply the component at its defaults.

A line here is not closed: it is a standing choice, open to his word ("If you feel very strongly about one of them, surface to me, but I will likely rule it in stock's favor."; 2026-11-30: "we want stock as much as possible and we consider removing features that seem to go against andoird philosophy even if not stricly against stock"). A new departure gets its line here in the arc that makes it; one that is brought to stock's leaves. THE CANVAS (the trim bar, the ruler, the marker lane, the waveform) is ours by nature, stock having nothing for it, and is listed only where it stands beside a stock behavior: its scrolling, its gestures, its text.

THREE KINDS OF LINE (architect 2026-11-30: "make sure to present to me all deviations from stock and also all choices from options presented in stock"): THE DEPARTURES, where stock does one thing and the program another; THE NUMBERS OF OURS, which no platform value answers and which are kept in proportion to the platform's; and THE CHOICES, where stock itself offers more than one answer and the program took one.

Stock's side of each line is what the coders and reviewers read at the source (Material Components for Android 1.14.0 and AppCompat, the Android Open Source Project at `android-15.0.0_r1`, RecyclerView on `androidx-main`) on 2026-11-29 / 30; each owner's comment cites what it read. THE PORT HAS RUN ON HIS GLASS SINCE 2026-11-30 ("no overt bug"); his notes come one at a time, the hover the first. The last section names the lines he has ruled; every other line is the port's own choice, waiting for him.

(This file was `gtk_deviations.md`, the list of departures from GTK, until the port; those lines went with the painted chrome and are in git.)

## The keys and the rows

| What | Ours | Stock's | Why | Owner |
|---|---|---|---|---|
| A key's touch target | None: a 40 dp cell around a 24 dp icon, the insets and the minimum size set to nothing, rows 40 dp tall | The small icon button in a 48 dp touch target, 4 dp insets | "I don't use touch. So I use the pen always. So we can remove anything that's designed for touch padding." (architect 2026-11-29) | `Widget.Warptempo.Key` (`apk/res/values/styles.xml`) |
| Hover | Drawn by the app on every control Material gives a hovered state, in the control's own shape, as AOSP's `RippleDrawable` draws its hover: 0 to 8 % over 80 ms, out a drop to 3.2 % then 80 ms to nothing | The ripple's own hover layer. Measured on this tablet 2026-11-30: none at all where the ripple is a view's background (keys, pairs, text buttons, menu and choice rows, back arrows), and 24 % on the list item card's foreground ripple (the hovered color's 0.40 times 0.6, where AOSP gives a hover 0.2); the tablet's framework is closed | "what we want is to stay truthful to Google, not Android" (architect 2026-11-30); "build whatever fades Android uses or doesn't use in stock exactly as it would look in a proper implementation with the hover functioning correctly" (2026-12-01) | `HoverLayer`'s head |
| The hover's color on a menu's or a choice list's row, a toolbar's back arrow and the text field's end icon | The Material 3 list of the component each is: the list item's (`m3_list_item_ripple_color_selector`) for the rows, the standard icon button's (`m3_button_ripple_color_selector` under its overlay) for the two round grounds; 8 % like every other control | Their stock grounds' ripples wear AppCompat's pre-Material-3 `colorControlHighlight`, one color for every state: about 4 % in the dark theme, with no drop at the exit | Hover on every control "at Material's 8 %" (architect 2026-12-01); the library gives these roles no Material 3 ground. The way back: feed `colorControlHighlight` in `HoverLayer.row` / `iconButtonList` | `HoverLayer`'s head (THE THREE LAST KINDS) |
| The hover layer against the press wave, on a list item card and a list's row | Above the wave: the tail of the hover's exit (at most 2 % of the pressed color, gone within 80 ms of the press) lies over the wave's first frames | The ripple draws its hover layer under its own wave | The layer's seat is the card's foreground color and the row's background, where the shape comes free; on a button it is the container's tint, under the wave as stock's. A pen's press is an exit either way: the platform ends a view's hover before the tip's down | `HoverLayer`'s head (WHERE THE LAYER STANDS AGAINST THE STOCK WAVE) |
| Keyboard focus's layer | Not drawn by the app | The ripple shows focus at 0.6 of the focused color (0.2 in an unfocused window) | A hardware keyboard is closed for good; the stock ripple keeps whatever focus it draws | `HoverLayer`'s head |
| A lit key's state | Checked from the model alone; a click never toggles it | A checkable button toggles itself on a click | The brain decides what is lit; the view shows what was published | `apk/res/layout/main.xml`'s head, `UiKeys` |
| A key's tap | Admitted on what was last published for the key, dropped where the key's face changed while the tap was in flight, and dropped while a contact is on the canvas | A click acts on the view's own enabled state | The chrome and the brain run on two threads: input acts on what was shown | `ui_snapshot_key_published_live`, `GuiInputHandler::ui_key_tap` |
| A key with no hold | Not long-clickable: its long press shows its hover name and its lift clicks nothing more | (the same tooltip; a long-clickable view would consume the press) | A hold must never look like a second act where there is none | `UiKeys.Binding.bindHold` |
| The view pairs | A press on the lit member selects the other | A press on the checked member of a single-selection group does nothing | A shortcut: one seat switches both ways ("I prefer the pairs", architect 2026-11-29). RULED 2026-12-01 TO BE BROUGHT TO STOCK'S ("let's follow the spec"); not yet built, so this line stands until it is | `MainPageSurface`'s class comment; `handle_tab_switch_keys` |
| The family menus | Built on AppCompat's own menu classes, their icons shown | `PopupMenu`, which keeps its list to itself | The rows' hover layer needs the list | `MainPageSurface`'s families |

## Dialogs, pages and lists

| What | Ours | Stock's | Why | Owner |
|---|---|---|---|---|
| A dialog's buttons | Send their command and leave the dialog standing; the next model closes it | A button dismisses its dialog | A command the brain drops leaves the page showing what still stands | `ModalSurface.answerOn`; `UiHub`'s class comment |
| A list row's stock ripple | Never receives the hovered state: wrapped where it sits in the card's foreground; its press, focus and wave are the library's | The card's ripple draws its own hover | On this tablet that hover is 24 %, three times Material's, and a ripple silenced by color still blips at the exit (measured 2026-11-30); the row's hover is the app's layer, as every control's | `HoverLayer.listItemCard` |
| A list row's lift | None: the card's state animator is off | The library's list item card inherits the card's hover lift (`m3_card_state_list_anim`, 1 dp) and never sets it aside | Material's list item has elevation 0 and no hovered elevation (`m3_comp_list_list_item_container_elevation`); the lift left a dark band for 388 ms after a hover. "What do you think material design is intended to do, and what is it going to look like if and when it gets fixed? I think that's what we should do" (architect 2026-12-01) | `Widget.Warptempo.ListItemCardView` (`apk/res/values/hover.xml`) |
| Full-screen pages (the render player, Settings, the trim presets) | A plain dialog window under a theme overlay of ours | The library ships no full-screen dialog | The nearest stock recipe, the date picker's full-screen overlay | `ThemeOverlay.Warptempo.PlayerSurface`, `ThemeOverlay.Warptempo.PickerSettingsPage` |
| The render player's Back | Taps the player's lit opener key, as its back arrow does (the Settings and presets pages take Back as stock's cancel, which sends their Close) | Back cancels the dialog | One way out, the opener's own act | `PlayerSurface` |
| A question's answers | The act's own verb at the right end (Save, Delete, Pull), Cancel on its left | The platform's OK and Cancel, which the one-field editors and the acknowledged notices do wear | A verb says what the answer does; the order is Material's own | `PromptState` (app_state.h) |

## Notices

| What | Ours | Stock's | Why | Owner |
|---|---|---|---|---|
| A timed notice's swipe | None | A snackbar swipes away inside a CoordinatorLayout | A CoordinatorLayout over the canvas would take the canvas's presses | `NoticeSurface` |
| An acknowledged notice whose cause ends | The dialog closes by itself when the brain takes the notice down (a GitHub status that stops failing) | A dialog stands until it is answered | The dialog says what is true now; the model is the whole truth of its section | `GuiNotifications::sync_github_card`, `NoticeSurface` |

## The editors

| What | Ours | Stock's | Why | Owner |
|---|---|---|---|---|
| The marker's editor | A row of ours pinned above the keyboard: the field, Step Down, Step Up, Toggle Inherit, Complete, Cancel | No stock shape for a field with its own keys above the keyboard | The canvas must stay in view and unrelaid | `EditorSurface` |

## The canvas beside stock

| What | Ours | Stock's | Why | Owner |
|---|---|---|---|---|
| The frame rate of a fling and a stretch | The app's one beat, 45 a second | The panel's 90 | One beat for every frame (accepted, architect 2026-11-29) | canvas_scroll.h's head; `kFrameBeat` |
| A caught touch's drag | Waits the canvas's drag gate, then folds that travel in | Drags at once | The canvas's one gate for every drag | canvas_scroll.h |
| The stretch's picture | The app's whole frame drawn to a second target, the stretched rows mapped, the rest placed texel for texel | The framework stretches the list's own layer | One GL surface holds every lane | `GuiGlCanvas::present_frame`'s THE STRETCH PASS |
| A drag's travel | Measured on the pointer's real places | The gesture detector truncates each delta to a whole pixel before squaring | The no-grid rule: a pen act reads the pen's real place | `travel_passes_slop` (input_core.h) |
| The double tap's floor | None: two presses as close in time as the pen can make them count | A second press inside 40 ms of the first's lift is not a double tap | The platform's floor has no public reading | `double_tap_timeout_ms` (app_state.h) |
| The double tap's first test | The second press's own time against the first press's own time | The gesture detector's timer runs on its handler's clock, from the first press's delivery | A press on the pan zone is delivered at its lift; the events' own stamps say when the pen came down | `double_tap_timeout_ms` (app_state.h) |
| The trim bar's hover across its parts | A move between the body and an end keeps the strength, the layer moving at once; at the lift of the bar's own press the caps stay and the layer alone starts from nothing | None: a stock control is one hover target; a new hover starts from nothing | The bar is one control with three parts, and its caps are the press's picture as well as the hover's | `AppState::TrimBarHover` |
| The pen's lift | No leave: the lift's own motion lights the hover at once | A view is not hovered between the lift and the next HOVER_ENTER, a moment later | The pen stays over what it pressed (architect 2026-10-07); one frame's difference | `pointer_focus_at` (platform_android.cpp) |
| The pen's barrel on the waveform | Held, a HORIZONTAL drag is the zoom, at a constant 218 U a doubling, either way from the anchor | The scale detector's stylus-button scale: the button held, a VERTICAL drag, the zoom following the ratio of the pen's distance from the anchor at half strength, down in and up out | His zoom, along the axis the waveform runs (ruled under the old chrome). RULED 2026-12-01 TO BE BROUGHT TO STOCK'S ("The barrel zoom, let's do it. I'll try it"); not yet built, so this line stands until it is | `kNavZoomPxPerLevel`, `nav_drag_zoom_level` |
| The pinch's pivot after it stops and starts again | The pivot of its first start is kept | A new start reads a fresh focus | The seat is the gesture's (he zooms with the barrel) | `deliver_touch_nav_frame` (input_core.cpp) |
| The canvas's text beyond the system's Latin face | A character the face lacks draws its missing glyph; a face picked in One UI's own Font style setting is not seen | Stock text finds another font per script and follows the system's chosen face | The canvas opens one file, the one the system's font matcher answers (settled 2026-11-30: no script fallback wanted, the face is Roboto) | gui_font.h's head, `gui_font_system.cpp` |

## The window and the activity

| What | Ours | Stock's | Why | Owner |
|---|---|---|---|---|
| A light / dark switch, a display size change | The standing page and the canvas keep the launch's mode and size until the next launch; what is made after a light / dark switch (a dialog, a menu) wears the new mode | The activity is recreated and follows at once | A recreate ends the process, every launch being cold; the mixed modes are accepted ("i use always dark, accept default behavior even if seemingly buggy", architect 2026-11-30) | the activity's `configChanges` (`apk/AndroidManifest.xml`); render.h's GUI scale block |
| Every destroy of the activity | Ends the process: every launch is cold | The process lives on and the activity is made again in it | One native loop, started once; no state is rebuilt across a recreate | `MainActivity.onDestroy` |
| Back where stock finishes the activity (the app was not started from the home screen) | The app's own close runs in the finish's place: it asks over unsaved markers, then ends | The activity is finished at once | A finish ends the process, so it is the app's end | `MainActivity.finishAfterTransition` |
| The Recents card after a close | Removed (`autoRemoveFromRecents`) | The card stays | "A closed program leaves the taskbar" (architect 2026-10-11) | `apk/AndroidManifest.xml` |
| The window's shape | Landscape only, either way up; never resized or split | An activity follows the device's rotation and is resizable | One geometry: the canvas's surface never changes size while the app runs | `apk/AndroidManifest.xml` (`screenOrientation`, `resizeableActivity`) |
| The app's activation | The activity's pause and resume | (a window's focus also changes under a dialog, a menu, the shade) | A Material popup is no leave ("Accept.", architect 2026-11-29) | `GuiPlatform::set_activation_changed_hook` |
| The ground | The window and both system bars on the surface-container-highest role | The theme's own background color and the framework's bar colors | The role that holds the tablet's slate ("the slate is sort of like the setting, and then the black is the foreground") | `Theme.Warptempo` (`apk/res/values/themes.xml`) |
| The frame rate | 45 frames a second, the panel pinned at 90 | The panel's own rate | One beat for every frame (architect 2026-11-16) | `kFrameBeat`'s block (platform_android.cpp) |
| The media session | Always reports playing; a bare Play from the car reopens the stream and starts nothing; no notification, no lock-screen transport | A session reports its true state and shows a media notification | The car's console and its connect autoplay; the tablet is a kiosk | `MainActivity`'s head, car_transport.h |

## Numbers of ours kept in proportion to Android's

No platform value means the same thing, so the number stays the program's, sized against the platform's (architect 2026-11-30: "just make sure these are proportional to andoird sotkc - if andoird stock is smaller than our previous, these shuold follow so they are not disproportional").

| What | Ours | Beside which platform number | Owner |
|---|---|---|---|
| The value drag's step | 4 U a step (8 device px on the tablet) | Half the 8 dp touch slop, as the old 9 U was half the old 18 U gate | `kValueDragPxPerStep` (app_state.h) |
| The undo's coalescing window | The platform's long-press timeout, read at the start | The time a key's hold takes (`ViewConfiguration.getLongPressTimeout()`, 400 ms at stock's default); Android has no window for taps that join one undo step | `tap_coalesce_ms` (undo.h) |
| The zoom's rate | 218 U a doubling | None (the barrel's line, above) | `kNavZoomPxPerLevel` (app_state.h) |
| A marker's hit extent | The chip's own 4 U triangle and its label's box, no halo | None taken: Android's one number is the 48 dp touch target, ruled out for the keys | render.h's cue block |
| The trim bar's grab zones | Each end from 2 U outside its bound to 12 U inside | None taken (the same 48 dp target) | render.h's THE TRIM BAR'S CAPS AND GRABS |
| The trim bar's hover across the pen's own leave | Held 10 ms | None: an ordering tolerance of the pen's reports (its HOVER_EXIT comes a millisecond before its DOWN) | `AppState::TrimBarHover` |

## Choices between options stock itself offers

| What | Taken | Stock's other option | Why | Owner |
|---|---|---|---|---|
| How a drag's start is measured | The gesture detector's: the straight-line distance from the press, strictly past the touch slop | The scrolling views' (ScrollView, RecyclerView): one axis's travel past the slop | One gate for every drag of the canvas, pans and grabs alike, as the gesture detector's is one gate for every gesture it starts | `travel_passes_slop` (input_core.h), `drag_moved_threshold_px` |
| The whole song in view | A drag still stretches | RecyclerView stretches; ScrollView shows nothing | RecyclerView's feed, taken whole | canvas_scroll.h's THE WALLS |
| Back's predictive gesture | Not opted in | `android:enableOnBackInvokedCallback`, off by default at this targetSdk | The platform's default | `apk/AndroidManifest.xml` |
| The progress dialog | A tap outside does nothing (Back cancels) | A tap outside cancels a dialog (the default) | "a batch is not stopped by a stray tap"; a stock switch (kept, architect 2026-11-30) | `ModalSurface` |
| A field at its open | Its whole text selected (`selectAllOnFocus`) | Nothing selected (the default) | The usual act is to replace the value; a stock switch (kept, architect 2026-11-30) | `text_editor::select_whole_text`, the editors' layouts |
| A field's keyboard | No suggestions, no extract view | Suggestions on; the extract view in landscape (the defaults) | The fields hold grammars, not prose; stock switches (kept, architect 2026-11-30) | the editors' layouts |
| An acknowledged notice | No headline, the platform's OK | A dialog may carry a headline | A question carries none; one sentence is the whole notice | `NoticeSurface` |
| A list's surface | A list with keys of its own is a full-screen page; a list you only pick from is a dialog | A bottom sheet, a menu | One rule for every list (architect 2026-11-30: "make preset full page and i agree with the rule you suggest") | folder_overlay.h's head |

## Ruled by him, and not

RULED (his words are in the lines above): the touch target; the hover drawn by the app, its fades, the card's ripple kept from it and the list row's lift off (2026-12-01, after the capture of 2026-11-30); the view pairs; the fling's 45 frames a second; the activation; the ground; the frame rate; the Recents card (under the old chrome); the mixed modes after a light / dark switch; the canvas's one face; and on 2026-11-30 the stock switches kept (the progress dialog's outside tap, a field's text selected at its open, no suggestions), the lists' rule, and the proportion rule for the numbers that stay ours. BROUGHT TO STOCK'S ON 2026-11-30 BY HIS WORD, and gone from this list: Back ending the app from the bare main page ("stock back"); the trim presets' bottom sheet opened whole; the floating standing card (failures are acknowledged in a dialog, "we shoud ahve one style only"); the fields without a label ("now we have a rule. ok to add label"); the pen's hover latch after a lift; the drag's larger-axis measure; the marker's 200 ms hover fade. EVERY OTHER LINE is the port's own choice, made under his rule that stock is taken wherever it has an answer, and is his to keep or to bring to stock's when he has seen it.
