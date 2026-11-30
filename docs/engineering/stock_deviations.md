# Where the interface departs from stock Material / Android

Material 3 as Google writes it, in Android's own components, is the interface's authority (architect 2026-11-29 / 30; CLAUDE.md's Doctrine): where Material or Android has a default, the app takes it. This file is the ONE list of the places where the program knowingly does something else, so they can be looked at together. One line each: ours, stock's, why, and the owner whose comment holds the rule. What the program takes FROM stock is not listed anywhere: it is simply the component at its defaults.

A line here is not closed: it is a standing choice, open to his word ("If you feel very strongly about one of them, surface to me, but I will likely rule it in stock's favor."). A new departure gets its line here in the arc that makes it; one that is brought to stock's leaves. THE CANVAS (the trim bar, the ruler, the marker lane, the waveform) is ours by nature, stock having nothing for it, and is listed only where it stands beside a stock behavior: its scrolling, its gestures, its text.

Stock's side of each line is what the coders and reviewers of the port read at the source (Material Components for Android 1.14.0 and AppCompat, the Android Open Source Project at `android-15.0.0_r1`, RecyclerView on `androidx-main`) on 2026-11-29 / 30; each owner's comment cites what it read. NOTHING HERE HAS BEEN JUDGED ON THE GLASS YET: the port's first run is his. The last section names the lines he has ruled; every other line is the port's own choice, waiting for him.

(This file was `gtk_deviations.md`, the list of departures from GTK, until the port; those lines went with the painted chrome and are in git.)

## The keys and the rows

| What | Ours | Stock's | Why | Owner |
|---|---|---|---|---|
| A key's touch target | None: a 40 dp cell around a 24 dp icon, the insets and the minimum size set to nothing, rows 40 dp tall | The small icon button in a 48 dp touch target, 4 dp insets | "I don't use touch. So I use the pen always. So we can remove anything that's designed for touch padding." (architect 2026-11-29) | `Widget.Warptempo.Key` (`apk/res/values/styles.xml`) |
| Hover | A state-driven fill in the control's own shape, its content color at 0.08, on every control Material gives a hovered state | The ripple's own hover layer, which this tablet's One UI does not draw under the pen | "what we want is to stay truthful to Google, not Android" (architect 2026-11-30) | `apk/res/values/hover.xml`'s head, `HoverFill` |
| A lit key's state | Checked from the model alone; a click never toggles it | A checkable button toggles itself on a click | The brain decides what is lit; the view shows what was published | `apk/res/layout/main.xml`'s head, `UiKeys` |
| A key's tap | Admitted on what was last published for the key, dropped where the key's face changed while the tap was in flight, and dropped while a contact is on the canvas | A click acts on the view's own enabled state | The chrome and the brain run on two threads: input acts on what was shown | `ui_snapshot_key_published_live`, `GuiInputHandler::ui_key_tap` |
| A key with no hold | Not long-clickable: its long press shows its hover name and its lift clicks nothing more | (the same tooltip; a long-clickable view would consume the press) | A hold must never look like a second act where there is none | `UiKeys.Binding.bindHold` |
| The view pairs | A press on the lit member selects the other | A press on the checked member of a single-selection group does nothing | A shortcut: one seat switches both ways ("I prefer the pairs", architect 2026-11-29) | `MainPageSurface`'s class comment; `handle_tab_switch_keys` |
| The family menus | Built on AppCompat's own menu classes, their icons shown | `PopupMenu`, which keeps its list to itself | The rows' hover fill needs the list | `MainPageSurface`'s families |

## Dialogs, pages and lists

| What | Ours | Stock's | Why | Owner |
|---|---|---|---|---|
| A dialog's buttons | Send their command and leave the dialog standing; the next model closes it | A button dismisses its dialog | A command the brain drops leaves the page showing what still stands | `ModalSurface.answerOn`; `UiHub`'s class comment |
| The progress dialog | A tap outside does nothing (Back cancels) | A tap outside cancels a dialog | "a batch is not stopped by a stray tap" | `ModalSurface` |
| Full-screen pages (the render player, Settings) | A plain dialog window under a theme overlay of ours | The library ships no full-screen dialog | The nearest stock recipe, the date picker's full-screen overlay | `ThemeOverlay.Warptempo.PlayerSurface`, `ThemeOverlay.Warptempo.PickerSettingsPage` |
| The render player's Back | Taps the player's lit opener key, as its back arrow does | Back cancels the dialog | One way out, the opener's own act | `PlayerSurface` |
| The trim presets' sheet | Opens expanded | Opens at its peek height, about one row on this landscape window | The peek would show one row and no button | `PresetsBpmSurface` |
| A question's answers | The act's own verb at the right end (Save, Delete, Pull), Cancel on its left | The platform's OK and Cancel, which the one-field editors do wear | A verb says what the answer does; the order is Material's own | `PromptState` (app_state.h) |

## Notices

| What | Ours | Stock's | Why | Owner |
|---|---|---|---|---|
| A standing error | One line of one card in the error container's tones over the canvas's top right, dismissed by a tap | No stock component for a standing error | "Whatever is stock, whatever is normal." (architect 2026-11-29); the nearest stock pieces | `NoticeSurface`, `apk/res/layout/notice_card.xml` |
| A timed notice's swipe | None | A snackbar swipes away inside a CoordinatorLayout | A CoordinatorLayout over the canvas would take the canvas's presses | `NoticeSurface` |

## The editors

| What | Ours | Stock's | Why | Owner |
|---|---|---|---|---|
| The marker's editor | A row of ours pinned above the keyboard: the field, Step Down, Step Up, Toggle Inherit, Complete, Cancel | No stock shape for a field with its own keys above the keyboard | The canvas must stay in view and unrelaid | `EditorSurface` |
| A field at its open | Its whole text selected | Nothing selected | The usual act is to replace the value (architect 2026-11-27) | `text_editor::select_whole_text`, `apk/res/layout/editor_surface_row.xml` |
| A field's keyboard | No suggestions, no extract view | Suggestions on; the extract view in landscape | The fields hold grammars, not prose | `apk/res/layout/editor_surface_row.xml`, `editor_surface_dialog.xml` |
| A field's label | None | A text field carries a label | No titles on an editor (ruling of 2026-11-22, not yet re-judged under stock) | `apk/res/layout/editor_surface_dialog.xml` |

## The canvas beside stock

| What | Ours | Stock's | Why | Owner |
|---|---|---|---|---|
| The frame rate of a fling and a stretch | The app's one beat, 45 a second | The panel's 90 | One beat for every frame (accepted, architect 2026-11-29) | canvas_scroll.h's head; `kFrameBeat` |
| A touch that catches a fling | Swallowed on the rows that scroll with the song; a touch on the trim bar acts | Any touch on the list stops it | The trim bar does not scroll | `catch_canvas_scroll` |
| A caught touch's drag | Waits the canvas's drag gate, then folds that travel in | Drags at once | The canvas's one gate for every drag | canvas_scroll.h |
| The whole song in view | A drag still stretches | (RecyclerView stretches; ScrollView shows nothing) | RecyclerView's feed, taken whole | canvas_scroll.h's THE WALLS |
| The stretch's picture | The app's whole frame drawn to a second target, the stretched rows mapped, the rest placed texel for texel | The framework stretches the list's own layer | One GL surface holds every lane | `GuiGlCanvas::present_frame`'s THE STRETCH PASS |
| A drag's start | Measured on the larger axis from the press, at the platform's touch slop | The gesture detector measures the straight-line distance | The canvas's old measure kept under the platform's number | `drag_moved_threshold_px` (app_state.h) |
| The double tap's floor | None: two presses as close in time as the pen can make them count | A second press inside 40 ms of the first's lift is not a double tap | The platform's floor has no public reading | `double_tap_timeout_ms` (app_state.h) |
| A marker's hover | A 200 ms fade of the chip into Material's hovered tone | (the chrome's own hover has no fade of ours) | The canvas's fade road, kept | `AppState::FaceFades` |
| The pen after a lift | No hover until 18 U of travel or a leave | Hover returns at once | A lifted pen must not re-light what it just pressed | `GuiInputHandler::kPenHotRearmPx` |
| The pen's barrel on the waveform | Held, a drag is the zoom | (no stock road) | His zoom (the barrel, not a pinch) | `kNavZoomPxPerLevel` |
| The canvas's text beyond the system's Latin face | A character the face lacks draws its missing glyph; a face picked in One UI's own Font style setting is not seen | Stock text finds another font per script and follows the system's chosen face | The canvas opens one file, the one the system's font matcher answers | gui_font.h's head, `gui_font_system.cpp` |

## The window and the activity

| What | Ours | Stock's | Why | Owner |
|---|---|---|---|---|
| A light / dark switch, a display size change | Show at the next launch | The activity is recreated and follows at once | A recreate ends the process, every launch being cold (the light / dark half ruled 2026-11-30: keep) | the activity's `configChanges` (`apk/AndroidManifest.xml`); render.h's GUI scale block |
| Back on the main page | Leaves the score viewer or the history view where one stands; then asks the unsaved-work question and ends the app | Since Android 12, Back on a launcher's root activity sends the app to the background | The app's end is what lets go of the Bluetooth stream and the car's session | `MainPageSurface`'s Back callback, `MainActivity.onCreate`, `GuiPrompt::request_close` |
| The app's activation | The activity's pause and resume | (a window's focus also changes under a dialog, a menu, the shade) | A Material popup is no leave ("Accept.", architect 2026-11-29) | `GuiPlatform::set_activation_changed_hook` |
| The ground | The window and both system bars on the surface-container-highest role | The theme's own background color and the framework's bar colors | The role that holds the tablet's slate ("the slate is sort of like the setting, and then the black is the foreground") | `Theme.Warptempo` (`apk/res/values/themes.xml`) |
| The frame rate | 45 frames a second, the panel pinned at 90 | The panel's own rate | One beat for every frame (architect 2026-11-16) | `kFrameBeat`'s block (platform_android.cpp) |
| The media session | Always reports playing; a bare Play from the car reopens the stream and starts nothing; no notification, no lock-screen transport | A session reports its true state and shows a media notification | The car's console and its connect autoplay; the tablet is a kiosk | `MainActivity`'s head, car_transport.h |

## Ruled by him, and not

RULED (his words are in the lines above): the touch target; the hover as a fill; the view pairs; the fling's 45 frames a second; the activation; the ground; the frame rate; the light / dark switch at the next launch; a field's text selected at its open (ruled under the old chrome, kept). EVERY OTHER LINE is the port's own choice of 2026-11-29 / 30, made while he slept under his rule of that night ("the decisions should always be, stock Android as Google writes it, and we'll pick up any loose ends in the morning"), and is his to keep or to bring to stock's when he has seen it.
