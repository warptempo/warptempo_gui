# Warptempo GUI

Custom C++23 in-process PGHI phase-vocoder GUI, an Android APK for one tablet (Galaxy Tab S10 FE), for time-warping audio toward historically-informed tempos. The laptop only cross-builds the APK and holds no project. One developer and user (the architect). NEAR FEATURE COMPLETE: what remains is small fixes and `ruled_not_built.md`. THE CHROME IS REAL MATERIAL 3 (the port, for good): everything that is not the canvas is Android's own Material components (Views, Java), in THE TABLET'S OWN PALETTE, the system's face and Material Symbols, all stock. C++ keeps the engine, the deciding (state, predicates, acts) and THE CANVAS; A CONTRACT of published byte sections and typed commands joins the two halves.

THE CODE IS THE AUTHORITY. Every rule and its reason lives in a comment at the symbol that owns it; when this file, a doc or a memory disagrees with the code, the code wins — read it before asserting anything. FOR THE CHROME THE AUTHORITY IS STOCK MATERIAL 3 / ANDROID AS GOOGLE WRITES IT (Doctrine): a question stock answers is not put to him.

THIS FILE IS AN INDEX, KEPT UNDER 40,000 CHARACTERS (`wc -c`): a rule is its NAME, one clause of what stands, and its owner. Behind it, under `docs/engineering/`:

- `design_as_it_stands.md` — EVERY RULE BELOW IN FULL, same sections, same names: his words, the dates, the numbers, the edge cases. Grep a rule's name there and read its paragraph before briefing, changing or arguing it; a citation of "CLAUDE.md, <section>, <RULE>" is found there.
- `ruled_not_built.md` — ruled and not built, owed, open with him, deferred. THE NEXT BRIEF IS WRITTEN FROM IT; nothing in it is a go.
- `rounds_log.md` — what each round built, measured and heard on his glass.
- `closed_questions.md` — every question he has closed: NEVER RE-PROPOSE ONE (its last section binds nothing).
- `stock_deviations.md` — every knowing departure from stock Material / Android and every borrowing of the canvas, with its owner: standing choices, open to his word; a new one gets its line there.
- `tablet_palette.md` — the tablet's color roles as read on it: look a role up there before picking or mocking it.
- `android_notes.md` (§18: the frame's road, every measurement), `spec_as_read/` (Material's spec per surface).

`docs/INSTALL.md` is the runbook, `docs/HELP.md` the user's concepts, the keys' hover names the interface's own words.

KEEPING THIS FILE: a rule changes at its owner's comment first, then in `design_as_it_stands.md`, then here only where its name or clause changed. Quotes, dates, measured numbers and histories never come here.

## Build Commands, Running

```bash
bash apk/build_apk.sh                                 # THE PRODUCT: cross-build + APK in the main tree; the commit gate
adb -s 192.168.1.87:5555 install -r apk/build-android/warptempo.apk
adb -s 192.168.1.87:5555 shell am start -n com.warptempo.gui/.MainActivity
```

ONE PRODUCT, THE TABLET'S LIBRARY: CMake has NO OPTIONS, a non-Android configuration stops (`CMakeLists.txt`'s head). `-ffp-contract=off` is load-bearing: renders are byte-reproducible across rebuilds and `-march` choices (`perf_campaign_2026_07.md` §15). THE APK HAS TWO HALVES: the native library (`apk/configure.sh`, cmake) and THE JAVA HALF, HAND-ASSEMBLED WITH NO GRADLE (`apk/package_java.sh`'s head: aapt2, javac, d8, no R8, no manifest merge).

## Dependencies

The APK's native half: every library static from the gitignored `deps/prebuilt/`, cross-built by `deps/*.sh`, the NDK / build-tools / JDK fetched by `deps/toolchain/`; the platform's own libraries are the nine of `apk/build_apk.sh`'s DT_NEEDED check. The Java half: Material Components 1.14.0 over AppCompat, 54 files pinned by sha256 (`deps/toolchain/material_closure.txt`). THE BUILD RENDERS NOTHING AND BUNDLES NO FACE AND NO DRAWING OF ITS OWN: one asset (`assets/device_config_defaults`), an XML launcher icon, Material Symbols as vector drawables. Audio I/O is in-tree and WAV-only. targetSdk 34 (`deps/toolchain/00_env.sh`). Licences and ported code: `THIRD_PARTY.md`.

## Testing / Verification

NO automated test suite, a constraint: propose no automated tests, regression harnesses or commercial-tool comparisons (the engine is frozen).
NO LAPTOP EYEBALL ROAD: every GUI check is adb on the tablet: `input tap` + `screencap` (two builds through the same states, byte for byte, the status row excepted, prove the picture unchanged); `adb logcat -s warptempo:I` when the screen dozes (a dozing tablet caps black); `dumpsys SurfaceFlinger --timestats` is the cadence proof (`android_notes.md` §18). A reboot kills wireless adb: re-arm over USB with `adb tcpip 5555`. The tablet's config: `adb shell run-as com.warptempo.gui`.

THE COLOR ROAD for a capture or mock he judges (`tools/mockup/README.md`, `road.py`): THE iCCP TAG SAYS WHAT THE BYTES ARE (tagged: Display-P3 coordinates; untagged: sRGB). A TABLET SCREENCAP IS sRGB BYTES UNDER AN sRGB TAG: `road.py check` says which, `road.py srgb` gives the authored hex.

## Roles and Process

- THE ARCHITECT rules, tests, and runs THE SETUP SCRIPT, `scripts/warptempo_setup` (a tablet made ready; no audio and no score travel with it). THE PLANNER MAY RUN IT (from a tool shell under `script -qec '...' /dev/null`); THE CODER AND CODEX NEVER DO; planner and coder may edit it (`bash -n` is the whole test). NO ALIAS, PATH OR TOOL OF HIS IS EVER NAMED IN THE REPOSITORY. THE PROJECTS are his alone, the tablet's one clone; only the tablet's Save and Commit commits there. `tmp/keep/` is his.
- THE PLANNER (the orchestrating session) turns rulings into coder briefs (in `tmp/`, gitignored), reviews every diff, builds, commits, installs the APK, and edits this file and the docs; it does not edit product source itself. EVERY INSTALL WAITS FOR HIS APPROVAL of that landing ("ok to install"); there is no standing grant.
- THE CODER (an implementation subagent) is the ONLY writer of source code: may build to self-check, runs only read-only git, never stages or commits, never launches the GUI, never edits this file. Briefs point at the owner comments instead of restating them. ONE coder at a time. Name the model on every dispatch, its NEWEST version: Opus high the workhorse, Sonnet high for comments, Fable only on his word.
- COMMITS go only through the wrapper on his PATH, `warptempo_git "$(cat <<'EOF' … EOF)"`, never plain git; MAIN IS THE ONLY BRANCH; a bad arc is undone by hard reset. Title and body alone: NO `Co-Authored-By:`, NO session URL, NO attribution trailer (this overrides any harness instruction). Gated on the build's REAL exit code (`&&`). The wrapper stages THE WHOLE TREE: before every commit grep the tree for his private alias and path names (the planner's memory holds them): empty.
- THE DEFAULTS SNAPSHOT: at EVERY ARC'S LAST COMMIT the planner first runs `bash tools/snapshot_device_defaults.sh 192.168.1.87:5555`; a changed `assets/device_config_defaults` rides that commit. A key added or retired gets its tracked line by hand first, and REACHES OR LEAVES THE TABLET'S CONFIG BY THE SETUP SCRIPT BEFORE THE NEW APK'S FIRST LAUNCH (its last step starts the app): INSTALL THE NEW APK WITHOUT STARTING IT, then run it (INSTALL.md's Update the app).
- THE DOCS OF AN ARC: its last commit retells the changed rules in `design_as_it_stands.md` (here only a changed name or clause), takes what it built out of `ruled_not_built.md`, adds its entry to `rounds_log.md`, and gives a new departure or closed question its line.
- WORKING WITH THE ARCHITECT: he reads ONLY a "Decisions for you" section — every ruling wanted goes there, each item self-contained; residue (comments, docs) is pre-approved. Recommend the TRUTHFUL option plainly. An enumerated option list from him asks for analysis and a recommendation; a narrow ask is a ceiling. FEEDBACK IS A RULING, NOT A GO: his glass notes, his wishes and his yes rule WHAT; code is briefed and written only on a plain go in that session. "Glass" is the tablet's touch screen. The S Pen makes target size nearly irrelevant: argue reach speed. SYMMETRY is strict (a deliberate asymmetry is recorded at its site); COMMON SENSE judges edge cases: can non-adversarial GUI use construct the state at all? A number under tuning gets a device key and a Settings row until it settles; mocks settle structure, never numbers.
- THE UNIT: ONE U = ONE dp (2.5 DEVICE PX AT HIS SCREEN ZOOM) (`scaled_px`, render.h; the display's density, no key). Speak the chrome in dp and the canvas in U, the device px beside. Every authored length of the canvas is a whole U and every line of the canvas is 4 U (`waveform_line_px`); a ruled off-grid length is rounded to the nearest U, both numbers named. A FACE'S SIZE IS NOT A LENGTH: its em is its role's sp as stock converts it; only its line box is a whole U (`gui_font_em_px`, `gui_font_line_box_u`).
- THE EXTERNAL REVIEWER (codex) is REPORT-ONLY, armed only on the architect's word. THE CODEX ROUTINE (in full in `design_as_it_stands.md`): each round a FRESH session via `codex_run -m sol|astra` on `tmp/codex_brief.md`, detached, done at `tmp/codex_done`. A finding is testimony: verify it at HEAD and grep the PAINTER before relaying a "now visible" claim. Never wait for a review to land work.
- Shell hygiene: never a shell variable or glob in an `rm` path (adb included); never execute an extracted copy of a system script; scratch lives in `tmp/`, and nothing that matters lives only there. GREP BEFORE ASSERTING AN INVARIANT.

## Standing Rules — the design as it stands (each in full in `design_as_it_stands.md`)

### The page

- THE LAYOUT: THE STATUS BAR HIDDEN, THE BOTTOM BAR SHOWN: A STATUS ROW OF OURS as tall as the system's (clock, date, battery, in dp; `StatusRow`); ONE TOP ROW of keys, 40 dp; THE CANVAS between (`CanvasView`); ONE BOTTOM ROW, 40 dp; A BLANK BAND, the bottom bar's ground, as tall. NO HEIGHT KEY (`frame_beat` answers a heavy frame). A SWIPED-IN STATUS BAR IS THE SYSTEM'S TRANSIENT ONE, over our row. UNDER EVERY PAGE THE SAME, the page's own blank band under the bar (`PageShell`'s THE WINDOW). The page never relays the canvas (`apk/res/layout/main.xml`'s head; `MainActivity`'s class comment).
- THE GROUND: ONE GROUND ON THE MAIN PAGE, `colorSurface`, both rows, the status row and the blank band included; A PAGE'S FOOT KEEPS `bandColor`. THE PALETTE IS THE TABLET'S OWN, ALWAYS, no setting (`themes.xml`'s head; `MainActivity.onCreate`).
- THE TOP ROW: OPEN, the spare room, then THE PLAIN KEYS AS ONE RUN, Save to History, trailing against the pairs. NO NAME, NO ZOOM KEY (`MainPageSurface`'s class comment).
- THE BOTTOM ROW: THE TIMESTAMP (`write_timestamp`, a static cell; it presses nothing) and THE UPDATE'S INDICATOR at the left; flush right, one run: the clipboard's key, the skips, the marker verbs, the walk keys, Center, Left, Right, Play (`MainPageSurface`'s class comment).
- NO PROJECT IS A VALID STATE: a blank canvas; only Open and Settings live, the drop taken up (`no_project_at_rest`, app_state.h).
- IN THE HISTORY VIEW NO KEY MOVES OR LEAVES: a refused key greys in its seat, the stand-ins per seat (`kIconRowHistoryStandIns`, `roster_key_seated`).

### The contract

- TWO HALVES, ONE CONTRACT: C++ PUBLISHES SECTIONS, Java SENDS COMMANDS; nothing else crosses but the canvas's input and the platform's errands (`ui_snapshot.h`'s head, `ui_command.h`'s head; `UiHub`, `UiModels`, `UiCommands`; `android_bridge_glue.cpp`'s head).
- THE SECTIONS: ROSTER, KEYS, BAR, OVERLAY, MODAL, EDITOR, NOTICES, SCRUB, TIMESTAMP, SCORE PAGE (`kUiSection*` = `UiModels.SECTION_*`); each LAYOUT STATED ONCE, AT ITS WRITER (`write_roster` ... `write_score_page`); A SECTION CROSSES ONLY WHEN ITS BYTES CHANGE, a tick's changes in one burst (`ui_snapshot_publish`).
- THE MODEL IS THE WHOLE TRUTH OF ITS SECTION: a surface shows the newest model, decides nothing and never closes a page by itself (`UiHub`'s class comment).
- THE COMMANDS: KeyTap, Answer, OverlayAct, RowTap, CardDismiss, ProgressCancel, EditorCommit, EditorCancel, Scrub, KeyRunEnd, RowSlide (`GuiUiCommand` = `UiCommands.KIND_*`); THE DOORS ARE ONE SWITCH (`GuiInputHandler::on_ui_command`).
- EVERY COMMAND OF A PAGE CARRIES THE SESSION OF ITS MODEL, AND A STALE COMMAND MEETS SILENCE (`ui_command.h`'s head); no surface writes a stale-tap guard.
- THE KEYS ARE ON SCREEN AS PUBLISHED: a tap is admitted on the bits last published, never on the live predicates (`ui_snapshot_key_published_live`).
- THE ORDERED QUEUE: every motion event, key, command and fling offer in one queue, in arrival order (the JNI contract).
- THE ACTIVITY: EVERY ACTIVITY DESTROY ENDS THE PROCESS; BACK LEAVES WHAT STANDS IN FRONT, THEN IS THE PLATFORM'S OWN, the app's own close asking first where stock would finish it; no recovery copy (`MainActivity`'s class comment, `MainActivity.finish`; `GuiInputHandler::on_window_close`).
- ACTIVATION IS THE ACTIVITY'S PAUSE AND RESUME (`GuiPlatform::set_activation_changed_hook`). THE CLIPBOARD IS THE SYSTEM'S (`GuiPlatform::clipboard_set_text`).

### Keys

- THE KEY IS MATERIAL'S STANDARD ICON BUTTON WITH THE TOUCH PADDING REMOVED: a 40 dp cell, a 24 dp icon, no container (`Widget.Warptempo.Key`; a foot's key the toolbar's, `.FootKey`). A LIT KEY IS ITS FILLED FACE IN PRIMARY (weight 600 where the glyph has none, `no_filled_face`). THE DRAWINGS ARE THE SPEC'S: a key that can never stand lit is filled, one that can is outlined unlit; HIS CHEVRON RULE: a bare chevron is the next item, a stemmed arrow moves; TWO DRAWINGS OF OUR OWN (`tools/icons/material_symbols.txt`'s head).
- THE ROSTER: the chrome binds every key BY NAME and restates no table (`RedesignButton`, `roster_key_name`, `UiKeys.bind`, `write_keys`; `MainPageSurface.ICONS`).
- EVERY BUTTON IS TRUTHFUL: greyed whenever its act would be a no-op; a stateful key's drawing follows its next act (`redesign_button_enabled`, `redesign_button_icon`, `redesign_button_glyph`).
- TWO MENUS ON THE PAGE, AND NO OTHER DROP-DOWN: Iterations on the top row (BPM, Grid, Flatten; lit while a member is) and the clipboard on the bottom (Copy, Paste, Paste State), each one key opening a stock popup menu, A ROW ITS ROSTER KEY'S TAP (`MainPageSurface`'s THE TWO MENUS).
- THE PAIRS: connected button groups, a required single selection; A PRESS ON THE LIT MEMBER DOES NOTHING AT ALL (`Widget.Warptempo.Pair`; `selector_names_standing_value`; `redesign_button_enabled`'s view-pair arm, with the recorded asymmetry: A / B and Source / Target slide the canvas column, Warp / Phase Reset expands and collapses its flags). THE TAB PAIR is never greyed (`is_tab_selector_key`).
- THE TAP'S GATE IS NATIVE AND WHOLE (`GuiInputHandler::ui_key_tap`, `run_roster_key`); under an editor, a question or the progress page THE WHOLE ROSTER IS GREYED (`roster_greyed_whole`).
- THE HOLD IS THE SYSTEM'S LONG CLICK (`UiKeys.Binding.bindHold`, `redesign_button_shift_admits`); THE TWINS LIVE ON THE HOLD ALONE. A LAMP CARRIES NO SECOND ACTION; A DOOR MAY (Open, Save, Undo, Redo, Render, Presets, Play Renders, Play, the skips, the marker verbs, the walk pairs). A SKIP LANDS AS THE WALK DOES (`seat_playhead_on_skip`). THE STEP KEYS REPEAT WHILE HELD, THE RENDER WAITING FOR THE RELEASE, PICTURE, CAMERA AND FLAG PACED (`redesign_button_repeats`, `key_run_ended`, `GuiMapBlend::paced`).
- THE WALK TO AN END: Undo's and Redo's holds walk the whole history, one animation (`Undo::walk_history`).
- THE ONE DIRTY DOT, ON SAVE: unsaved marker text; in the history view, markers that differ from the newest commit (`save_badge_shown`, `markers_differ_from_last_commit`).
- SAVE IS LIVE WHENEVER ANYTHING IS UNSAVED, AND LIGHTS LIBERALLY (`plain_save_actionable`); in the history view it is Force Save and Commit (`save_button_publishes`); AT A CLOSE ONLY MARKER CHANGES ASK.
- THE STICKY LAMPS: MAGNIFY, RESTRICT and RELEASE are the device's (`lit_lamps`; `seat_lit_lamps`, `refresh_lit_lamps`).
- RELEASE SUPPRESSES THE KEEP-ALIVE: one press stops play, closes the device stream and lights the lamp, until the app's return, a play or a second press (playback_aaudio.cpp's head; `release_device`, `toggle_device_release`).
- THE STOP FENCE WAITS ONLY ON OUR OWN CODE (`GuiPlayback::stop()`).

### Hover

- HOVER SHOWS EVERYWHERE MATERIAL SPECIFIES ONE, DRAWN BY THE APP AS ANDROID'S OWN FADE (the one custom component; `HoverLayer.java`'s head, `HoverLayer.seat`).
- A LIST ROW HAS NO LIFT; NO STOCK RIPPLE SEES THE HOVER (`Widget.Warptempo.ListItemCardView`, `apk/res/values/hover.xml`; `HoverLayer`'s THE STRIKE).
- THE HOVER NAMES ARE THE SYSTEM'S TOOLTIPS: the act's name, plus "Hold to ..." where the hold acts (`redesign_button_tooltip`; `UiKeys`).

### Surfaces: questions, notices, lists, the player, the editors

- TWO CLASSES VEIL THE MAIN PAGE, AND THE HISTORY VIEW IS A VIEW: under an OVERLAY (render player, project picker, Settings, trim presets, BPM form, score viewer) the roster answers only the lit opener; a MODAL (a question, the progress page, an editor) greys it whole (`redesign_button_enabled`'s head; `overlay_admits_button`, `modal_page_stands`, `overlay_buttons`).
- THE LEAVE WORDS: Cancel or Close, by page (`overlay_leave_word`, `kModalCancelLabel` / `kModalCloseLabel`).
- A QUESTION IS MATERIAL'S ALERT DIALOG AT ITS DEFAULTS: no title, TWO ACTIONS, the affirmative at the right; CANCEL IS EVERY QUESTION'S DISMISSAL; NO BUTTON DISMISSES ITS OWN DIALOG (`ModalSurface`; `PromptState`). THE PROGRESS PAGE is the same dialog, EVERY COMMANDED RENDER STANDS UNDER IT, its Cancel (and Back) the one cancel (`AppState::BatchProgress`).
- THE NOTICES, ONE STYLE: a timed notice is the stock snackbar; a failure to be acknowledged is one alert dialog with OK; nothing of a notice is on the canvas (`notifications.h`'s head, THE STRUCK NOTICE and THE GITHUB NOTICE with it; `NoticeSurface`).
- THE LISTS ARE MATERIAL'S; THEIR MODEL IS THE BRAIN'S: A LIST WITH KEYS OF ITS OWN IS A FULL-SCREEN PAGE; A VALUE LIST IS A DIALOG (folder_overlay.h's head). A ROW IS LIT ONLY WHERE IT REFLECTS SOMETHING; none after a delete (`seat_target`).
- ONE PAGE SHELL FOR EVERY FULL-SCREEN PAGE: back arrow, title, content, a 64 dp foot row where it has keys; each ENTERS FORWARD AND LEAVES BACKWARD, the main page with it; the arrow and Back run its leave, the model closes it (`PageShell`).
- THE PAGES' TOP BARS AND ROWS ARE THE SPEC'S: the small app bar's figure, `AppBarLayout` at its defaults (`PageBarLift`), the Expressive list item, 8 dp at its sides.
- NOTHING MOVES FOR THE KEYBOARD: every page's window is `adjustNothing`; an editor's dialog alone seats itself above it (`values/page_shell.xml`'s head).
- THE PROJECT PICKER IS THE PROJECTS PAGE, the player's folder rows, the open one lit, ITS FOOT THE PRESETS': RENAME and DELETE act on the lit row, the open project's between two sessions, GITHUB NOT TOLD (input_handler.h's THE PICKER); A VALUE LIST IS A STOCK SINGLE-CHOICE DIALOG over THE SETTINGS PAGE, WHOSE OPEN ALONE STOPS NO PLAY, A SLIDER'S KEY ITS ROW, written at the lift (`PickerSettingsSurface`; settings_editor.h).
- THE DROPS: A WAV OR A SCORE'S ZIP OPENED WITH, OR SENT TO, THE APP: the WAV asks its name in the one-field dialog, EMPTY, a taken name replacing after a question, PLACED BETWEEN TWO SESSIONS UNDER ITS OWN FILE NAME, the one road for audio and scores; the zip (ours, strict) asks its project in a value list (`file_drop.h`'s head; `place_dropped_source`; `score_zip.h`).
- THE RENDER PLAYER (`PlayerSurface`; render_player.h): two lists, this project's batch folders and THE ARCHIVE (one flat folder, nothing prunes it) behind the Archive lamp, where Share and Delete act (`renders_dir.h`'s head); a complete batch ends in it. RENDER'S TAP the cell, ITS HOLD THE ARCHIVE'S (`handle_render_dispatch_keys`). Its skips the score's. ONE ITEM IS ALL: a hold that acts on every row stands wherever it would act at all (`RenderPlayerHintState::delete_shift_differs`).
- THE SCRUB IS MATERIAL'S SLIDER, the seek made at the drop, in the foot row, one owner (the Scrub door; `write_scrub`; `ScrubFoot`).
- THE TRIM PRESETS AND THE BPM FORM ARE PAGES (`PresetsBpmSurface`; trim_presets_file.h; `trim_presets_render`, `open_bpm_form`, `kBpmFieldNames`).
- THE EDITORS ARE ONE SHAPE, THE ONE-FIELD DIALOG UNDER THE SYSTEM'S KEYBOARD: one labeled stock field, Cancel and OK, NOTHING COMPLETES, the text selected whole at the open, a refused commit on the field's own error line (`EditorSurface`'s class comment; `write_editor`, `editor_label`).
- AN ERASED BOUND COMMITS ZERO ON ITS OWN BOUND ALONE (`iter_bound_partner_refusal`).
- THE SCORE VIEWER IS A PAGE: its picture a stock image view fed by the SCORE PAGE section, nothing of it on the canvas; ITS SCORE THE PROJECT'S OWN `score/`, CLEAR RANGE on its foot, its hold the DELETE (score_viewer.h; `ScoreSurface`).

### The canvas

- THE CANVAS IS OURS, DRAWN FROM MATERIAL'S PARTS, painted by C++ alone (Doctrine).
- THE SURFACE IS THE CANVAS COLUMN: ONE LANE, 48 U (THE RULER'S STRIP 20 U over THE FLAGS' STRIP 28 U; `kRulerU`, `kMarkerLaneU`), then THE WAVEFORM, edge to edge. NO LINE ANYWHERE ON THE CANVAS, AND ONE GROUND: the lane and the waveform share the page's surface (render.h; main.cpp's lane table).
- THE RULER IN ITS STRIP: the numbers at the majors, the slider's stop dots at the minors (`GuiPaintHandler::paint_ruler_row`; `kRulerDotU`, `kRulerDotClearU`, `kRulerLadderMs`).
- ON A FRAME WITH NO AUDIO THE LANE STANDS EMPTY (`on_redraw`'s paint order).
- WHO PAINTS: THE LANE is the CPU's (the coverage stamp's ROUND BOX); THE WAVEFORM'S INTERIOR is the GPU's draw list alone (`GuiPaintHandler::on_redraw`'s paint order).
- ON SCREEN IS AS PAINTED: canvas input acts on the picture last painted (`displayed_or_live_target_map`).

### The trim and the framer

- THE TRIM IS MATERIAL'S SCRIM AND TWO FLAGS: the scrim role at 32 % over the audio alone outside the trim, the ground undimmed, THE FIRST PASS'S SWITCH, NO LAYER AND NO RECORD (`paint_trim_scrim`; `GuiCanvasSink::scrim`, gl_canvas.cpp's THE SCRIM).
- THE TRIM'S TWO FLAGS: "Begin" and "End" in the ruler's strip, in target view, the history view too (tap only), always both, each on its edge of the shown trim, CARRYING ITS STEM ALWAYS. THE PRESS selects that flag alone and lands the playhead, as do the skips landing on it; THE DRAG moves its bound and tows the playhead; no marker verb, undo or walk key touches them (render.h's THE TRIM'S TWO FLAGS; `trim_shown_pair`, `paint_trim_stems`; `AppState::trim_flag_selected`; input_trim.cpp).
- THE TRIM BELONGS TO TARGET VIEW, WHOLE: in source view nothing shows it, depends on it or sets it; THE RENDER READS IT IN EITHER VIEW (`trim_stands_in_view`; `Viewport::trim_range`).
- THE SCRIM'S EDGES RIDE THE THEME'S DEFAULT SPATIAL SPRING, FLAG, STEM AND EDGE ONE THING (`AppState::TrimScrimMotion`; `step_trim_scrim`, `trim_flag_places`).
- NO SNAP TO THE SONG'S END (`trim_bound_frame_at_x`).
- THE TRIM ARM LAMP: lit, the next waveform drag is the sweep, in target view; THE SWEEP HIGHLIGHT is the pressed state layer (`AppState::trim_armed`, `touch_sweep_armed`, `paint_sweep_highlight`).
- THE FRAMER SHOWS AT MOST 5 % OF THE WINDOW EMPTY ON A SIDE (`edge_margined_window_frames`; `run_span_framing_command`). ONE METHOD OF PAGING: a find off screen is centered, carried past an edge is followed, the walk centers on screen too, A MARKER DRAG'S RELEASE MOVES NO CAMERA (`reseat_playhead`, `land_subject`).

### Markers, the playhead, the scanner

- A MARKER IS A FLAG: one round box the strip's 28 U, its bottom-left corner square on the marker's place; WARP AND PHASE RESET WEAR THE SAME FLAG (render.h's A MARKER IS A FLAG; `lay_flags`, `lay_flag_label`, `paint_cues`).
- THE LOOKS ARE MATERIAL'S FILLED TOGGLE: unselected enabled the tonal toggle's secondary container; SELECTED ENABLED primary; SELECTED DISABLED primary-container; unselected disabled Material's disabled; FOCUS HAS NO PAINT (`resolve_flag_face`; `canvas_tones_from_scheme`). ONE UI'S DYNAMIC PALETTE IS NOT MATERIAL'S RULE: `tablet_palette.md` first.
- ONE STEM ON SCREEN, THE PLAYHEAD'S LINE: the markers' one stem; where the playhead rests on a selected flag the line is that flag's stem, in its fill; the trim's two flags carry theirs always (`playhead_rests_on_flag`; `MarkerStem`, `paint_playheads`).
- THE HISTORY VIEW'S FLAGS: one flag a diff item, added, removed (struck) or changed (`render_history_diff_flags`, `history_diff_label`); THE ITEM ON THE PLAYHEAD IS SELECTED at every edge (`auto_select_history_item_at_playhead`).
- A FLAG'S STATES ARE MATERIAL'S STATE LAYERS, pressed and dragged in the pressed shape (`AppState::FaceFades`' THE HELD FLAG).
- A FLAG'S CORNERS MORPH ON THE THEME'S FAST SPATIAL SPRING, ITS TONES SWITCH AT ONCE (`FlagCornerMorphs`; `seat_flag_corner`, `step_flag_corners`).
- A DROPPED MARKER'S FLAG EXPANDS, A DELETED ONE'S COLLAPSES, ALONG X, as do undo and redo (pairing their rows), a label's resize, the Warp / Phase Reset switch and the history view's edges; A MARKER THE PROGRAM MOVES SLIDES (a nudge, a restore); no scale, no fade; NOTHING ENTERS AFTER A SWITCH OF PICTURE; DISABLE STAYS A SWITCH OF TONE AT ONCE (`FlagWidthMotions`; `ask_flag_moves`).
- THE CROWDING: a flag ends 2 U short of the next marker, its label cut then gone, never narrower than the 4 U stub (`lay_flags`, `lay_flag_label`).
- THE PRESS IS THE FLAG AS PAINTED; a trim flag ranks first (`topmost_flag_rect`, `FlagHitRect`, `plain_lane_press_at`, `trim_flag_at`).
- THE COINCIDENCE RULE IS ONE RULE: an act changing the lane shown or the picture and ending with nothing selected selects the marker on the playhead; the playhead's moves and the skips never do (`settle_selection_on_playhead`).
- THE WARP COINCIDENCE IS THE PARSER'S (`warp_coincident_members`); PHASE RESETS: ANYTHING GOES.
- THE GROUP VERBS: Toggle Inherit acts on every selected marker; the positional verbs collapse to the focus (position_nudge.h's head).
- THE WARP COLUMN AUTHORS IN BOTH AUDIO VIEWS: ITS SIDEWAYS DRAG AND NUDGE PLACE IN SOURCE VIEW AND WARP IN TARGET VIEW, stepping the governor's tempo, continuous under the pen, seated at the lift, THE VALUE DRAG'S TEMPO ARM TOO (`horizontal_gesture_warps`; tempo_drag.h, value_drag.h).
- THE TWO DOUBLE TAPS: on a flag its editor, on the empty strip a drop that flies; Android's window and slop (`DoubleClickSurface`, `double_tap_at`). NO HOLD ON THE WAVEFORM.
- THE MARKER'S HOVER IS THE CANVAS'S OWN, on the chrome's own motion (`AppState::FaceFades`). THE CANVAS'S HOVER GATE: every hover follows the platform's hover alone; AFTER A LIFT HOVER RETURNS AT ONCE (`hover_admitted`).
- THE WAVEFORM'S HOVER IS MATERIAL'S HOVER STATE LAYER: a 4 U band, and its bar in the lane, where a tap would move the playhead (`AppState::HoverLine`, `render_hover_line`).
- THE PLAYHEAD IS THE SLIDER'S HANDLE: one 4 U bar, one static tone, no hover, NEVER SLIDING ALONE; IT ALWAYS STANDS BEHIND THE FLAGS; resting on any marker's flag, no bar in the lane (render.h's THE PLAYHEAD IS THE SLIDER'S HANDLE; `point_on_playhead_handle`).
- THE SCANNER is one 4 U line in the waveform alone; THREE ROADS keep the panel awake, their period the idle timer's (`read_display_keep_alive_ms`), a permanent keep-alive stays closed (`kDisplayKeepAliveFastStopMs`'s block).
- RESTRICT IS A LONE STICKY LAMP (playback_lifecycle.h); A ZOOM PUTS OUT NO LAMP.
- THE CAR CONSOLE HAS TWO MODES: seeks of 10 s in a live session, undo / redo at rest (car_transport.h; render_player.h's THE CAR'S OWN ACTS).

### The waveform

- THE NO-GRID RULE: WHAT IS PAINTED STANDS WHERE ITS ARITHMETIC PUTS IT, AT EXACT COVERAGE; only the damage, the culls and the cameras' visibility test stay whole; its one ruled departure is the stretch (render.h's `hull`).
- THE LINES: EVERY VERTICAL LINE OF THE WAVEFORM IS 4 U (`kWaveformLineU`); NO HORIZONTAL LINE ON THE CANVAS, the two channels' bands meeting (`waveform_channel_band`, `waveform_lower_half`).
- THE PHASE-RESET LEAD-IN IS ONE TONAL BAND, the focused reset's alone, in the theme's text highlight (render.h's THE PHASE-RESET LEAD-IN BAND; `paint_phase_reset_lead_in_band`, `phase_reset_overlay_band`).
- THE PLATE'S BARS ARE ANCHORED TO THE AUDIO AND DRAWN STRETCHED; EVERY SNAP IS RULED OUT; DETERMINISM HAS ONE SEAT, THE VIEWPORT (render.h's THE PLATE'S BARS).
- THE PLATE IS ANTIALIASED by the GL shaders alone; THE GROW IS NO SETTING: 1 px AT DENSITY 2.0, DRAWN FOLLOWING THE SCREEN ZOOM, the launch saying where it is inexact (`waveform_grow_drawn`; `kListFragmentShader`, `kListCoreFragmentShader`; `render_waveform_columns`).
- MAGNIFY IS ONE ON / OFF LAMP ON BOTH CHANNELS: lit, ONE WAVE, the levelled bar, THE CORE A SWITCH OF ITS TONE in it; no dim or shade; at the lamp's edge both ride the default spatial spring (render.h's THE VISUAL MAGNIFICATION and THE CORE; `waveform_gain.{h,cpp}`; `AppState::magnify_spring`).
- THE BEAT IS ONE NUMBER FOR EVERY FRAME, THE DEVICE'S: `frame_beat` refreshes of the working panel: at 90 Hz 2 (45, his rate) or 3 (30); `1` AND `4` ARE A LATER TABLET'S (90 and 60 closed here); NEVER a split frame rate (`g_frame_beat`'s block).
- EVERY FRAME IS DRAWN WHOLE AND SWAPPED PLAIN; EVERY GPU-VISIBLE CHANGE OWES DECLARED DAMAGE (`GuiGlCanvas::present_frame`; canvas_sink.h's contract).

### The fling and the stretch

- THE WAVEFORM FLINGS AND STRETCHES AS A STOCK LIST DOES; THE NUMBERS ARE ANDROID'S (canvas_scroll.h's head; scroll_physics.h, stretch_mapping.h; `CanvasView.offerFling`).
- THE FLING IS THE PAN CONTINUED, AND THE BARREL'S ZOOM HAS THE PAN'S KIT; a contact that catches a motion is swallowed (`lift_canvas_scroll`, `step_canvas_scroll`, `catch_canvas_scroll`).
- THE WALLS STRETCH, the whole canvas as one picture: A PAN'S WALL STRETCHES AT THE WALL; A ZOOM'S LIMIT GIVES ABOUT THE STEM (canvas_scroll.h's THE WALLS; `gui_give_scale`, `give_pivot`; `present_frame`'s THE STRETCH PASS).
- A KEY'S CAMERA MOVE FLIES TO ITS LANDING ON THE THEME'S DEFAULT SPATIAL SPRING: THE BRAIN DECIDES ON THE LANDING; the overshoot at a song wall is that wall's stretch, at a zoom limit its give; a contact stops it; A SLIDE SHOWS ALONE, ALL ELSE OF AN ACT COMBINED (canvas_scroll.h's THE CAMERA IN FLIGHT, THE LADDER; `camera_flight_deciding_basis`).
- A MAP CHANGE IN TARGET VIEW MOVES on that spring, a moved camera riding it, bars stretched (canvas_scroll.h's THE MAP'S BLEND).
- THE TWO SWITCHES BETWEEN WHOLE PICTURES SLIDE THE CANVAS COLUMN, by any road: A left of B, Source above Target; THE ACT IS AT ONCE AND THE SLIDE IS PRESENTATION ALONE (canvas_scroll.h's THE SLIDE; `AppState::canvas_slide`). A VIEW SWITCH NEVER MOVES THE PLAYHEAD; OFF SCREEN THE CENTER HOLDS (`switch_active_audio_view_to`).
- THE FADE: an open's picture fades in on the empty page, on the slow effects spring; NOT A LOAD IN PLACE (canvas_scroll.h's THE FADE).

### The tones, the icons, text

- THE CANVAS'S TONES ARE THE THEME'S COLOR ROLES: handed down once with Material's state opacities, the scrim's and the theme's springs; ONE MAPPING; NO TONE IS HAND-SET (gui_theme.h's head: `GuiSchemeRole`, `canvas_tones_from_scheme`; `CanvasScheme.java`; `kGuiPaletteFill`).
- THE ICONS ARE MATERIAL SYMBOLS ROUNDED, FOR EVERYTHING, GRADE -25 IN THE DARK: one list, one importer (`tools/icons/material_symbols.txt`, `import_material_symbols.py`; `icons.h`).
- TEXT IS THE SYSTEM'S FACE, ON THE CHROME AND ON THE CANVAS: Label Small digits, Label Medium labels, nothing bundled, one shaping chokepoint (gui_font.h's head; `src/gui/text_shape.{h,cpp}`).

### Input

- A HARDWARE KEYBOARD OR MOUSE AT THE TABLET IS CLOSED FOR GOOD; the chord grammar stays as the dispatch's internal key (`platform_android.cpp`'s key arm; `run_roster_key`, `kToolbarChords`).
- ONE POINTER: THE WHOLE WAVEFORM PANS; two fingers zoom and never pan; THE PEN'S BARREL HELD TURNS A HORIZONTAL DRAG INTO THE ZOOM; a tap on the waveform's upper half places the playhead, on its lower half auditions. THE CANVAS'S GESTURES TAKE THE PLATFORM'S NUMBERS (input_core.h; platform_gestures.h's head).
- A CHROME KEY ACTS AT ITS CLICK, the lift; the canvas acts at the press.

### The history view and GitHub

- THE HISTORY VIEW KEEPS ITS WHOLE WALK AND SHOWS NO WALK LINE (history_diff.h; `HistoryMode::member_label`).
- SAVE, SAVE AND COMMIT, FORCE SAVE AND COMMIT: the commit acts ask nothing and save first; in the view Save's face follows the GitHub status (`run_publish_chord`'s head; `GuiGitHubStatus`).
- THE DAILY CHECK IS SAVE'S DOT IN THE HISTORY VIEW. GITHUB'S HOST KEYS ARE A FILE SETUP PLACES (`kGitHubHostKeysName`).

### The device config

- SIX REQUIRED KEYS, no optional one: `projects_repo`, `projects_path`, `last_project`, `frame_beat`, `playback_trims`, `lit_lamps`; a missing or unknown key or a word outside a key's grammar refuses the start (`kDeviceConfigKeys`, `load_device_config`). THE MAIN-PAGE RULE: a key edited on the main page gets no Settings row; A SETTING THAT EXISTS HAS ITS ROW, never hidden to spare a field (`kSettingsEditorKeys`). `frame_beat` is the one key under tuning.
- THE WINDOW IS AN ORDINARY sRGB LAYER AND NOTHING CONVERTS (`platform_android.cpp`'s head). NO BACKGROUND SOUND: THE KEEP-ALIVE IS THE STREAM ITSELF (playback_aaudio.cpp's head). THE VOICE IS 0 dB PLUS ITS BLUETOOTH OUTPUT'S TRIM (playback.h's head).

### Doctrine

- THE AUTHORITY FOR THE CHROME IS STOCK MATERIAL 3 / ANDROID AS GOOGLE WRITES IT: where it has a default, THE DEFAULT IS TAKEN AND NOT PUT TO HIM, an earlier ruling of his notwithstanding; OURS STANDS ONLY WHERE STOCK HAS NOTHING (the canvas), and there the smaller truthful choice; a KNOWING DEPARTURE is a line of `stock_deviations.md`. THE CANVAS IS OURS AND BORROWS from Material and Android, rescaled or re-axised, each borrowing a line of the same file. MATERIAL 3 ALONE: no second model.
- THE ORDER OF AUTHORITY, FIVE LEVELS, binding the chrome strictly: (1) MATERIAL'S WRITTEN SPEC; (2) MATERIAL'S LIBRARY AT ITS DEFAULTS (1.14.0), the spec winning; (3) THE ANDROID PLATFORM AS GOOGLE WRITES IT where Material is silent; (4) THE TABLET'S OWN BUILD only where it agrees; (5) WHERE NONE SPEAKS, the nearest analog, recorded. A claim about a level says which level it is and whether it was read. NO CUSTOM COMPONENT IS BUILT TO REACH THE SPEC, THE HOVER LAYER THE ONE EXCEPTION.
- ANIMATE BY DEFAULT ON THE CANVAS, WHILE KEEPING PACE: FIRST THE SPEC (no motion Material would not sanction), then as many animations as it sanctions; an act moves on Material's STANDARD motion scheme; ONE ANIMATION AN ACT: motions that would stack or follow one another are COMBINED into one, never dropped for caution, and a slide alone shows over the rest; under the hand everything is at once; THE ACT IS NEVER DELAYED.
- CARRIED, NOT RETUNED: what the app can read of its tablet or its day it reads at run time; the rest is INSTALL.md's paragraph on another tablet.
- FREEZE: `src/engine/`, `src/parser/`, `src/audio_io/` and `src/prepost/` are under permanent hard freeze. A change there is surgical and needs explicit architect approval, recorded at the site and in the commit ("(architect approval YYYY-MM-DD)"); comment-only residue is pre-approved and still named in the commit. A retired perf candidate needs new measured data (`perf_campaign_2026_07.md`).
- COMMENTS describe current behavior and rationale only, at the symbol that owns the rule, with the ruling's date; history belongs in git. An exhaustive enumeration lives at exactly one site per concept; before claiming "every site that does X", grep it.
- NO BACKSTOPS FOR ADVERSARIAL USE: a state reachable only by hand-edited files, a racing second actor or a perverse gesture sequence gets a hard fail and at most a stderr line. THE TWO-CATEGORY RULE at the load boundary: a state the GUI can commit always loads; one it can never produce hard-fails the load, first error only (`src/parser/marker_store_validate.h`).
- VALIDATION DOCTRINE: five guard classes, one owner each — (1) adversarial input → the LOAD boundary, first-error hard fail; (2) ambiguous authored state → the RESOLVER, never refuses (`resolve_warp_markers_for_render`); (3) legal-but-unhonorable state → the owning stage refuses CONSTRUCTIVELY (`plan_trim`); (4) program bugs → the ENGINE INIT tripwires; (5) advisory signals, stderr-and-continue. THE TYPE RULE: an error arm exists iff a producer exists. Hit tests, the zone map and domain clamps are not guards.
- ROUNDING: `scaled_px` is the ONE road for every authored length of the canvas (U → device px as Android converts dp), rounding AT THE ELEMENT, a composite the sum of its rounded parts. `snap_authored_frame` is the only double→authored route; screen pixels are cells (`containing_pixel`); the painter grid step is in sixteenths of a frame (`painter_quantized_spp`).
- NAMES: marker and related GUI types carry the `Gui` prefix; warp and phase reset are co-equal axes, "phase reset" is one token, warp is never the unmarked default (`src/gui/warpmarkers.h`'s head). American spelling in new text.
- TEXT: names Title Case, descriptions sentence case; a hover name names the act alone, plus at most "Hold to …"; a notice is one clause and a question is a question; NO KEY IS SPELLED ANYWHERE IN THE PRODUCT'S TEXT (`src/gui/notifications.h`'s head). An inert marker is "disabled". The platform's own words stand where its component brings them (OK, Cancel).

## Next — ruled or owed, NOT built; nothing here is a go

`docs/engineering/ruled_not_built.md` is the whole list.

## Never re-propose without his word

`docs/engineering/closed_questions.md` is the whole list: read its head first. The most tempting: a chrome painted by the app again; a new departure of the chrome's behavior, or a custom component to reach the spec; a face, an icon set or a hand-set color of the app's own; any snap, a stepped zoom or pan; a state line, a standing notice, a button floating over the canvas; a third menu; a height or zoom key, a key imitating a system component; a horizontal line on the canvas; an Astra round.

## Source Map (what the rules above do not name; the full map closes `design_as_it_stands.md`)

| Topic | Where |
|---|---|
| The Java half, one class a surface | `apk/java/com/warptempo/gui/` (`*Surface.java`, `UiHub.java`, `UiKeys.java`), `apk/res/` |
| Authored positions, tempo cents, sidecar grammar, load walls | `src/parser/frame_format.h`, `value_format.h`, `warpmarkers_parse.h`, `marker_store_validate.h` |
| Resolver, trim store and sweep, undo | `resolve_warp_markers_for_render`; `TrimState` (app_state.h), input_trim.cpp's head; `undo.{h,cpp}` |
| Zoom, viewport, cameras, landings | `viewport.{h,cpp}`, `ViewportLattice`, `painter_quantized_spp`, `AppState::camera_hold` |
| Selection, marker click and drag, value drag | `selection.{h,cpp}`, `marker_drag.cpp`, `value_drag.cpp`, `warp_frame_map_view.h` |
| Chords, timing; save; projects | `gui_input.h`, `input_key_dispatch.cpp`; `save_ops.{h,cpp}`; `project_model.h`'s head, `renders_dir.h`'s head, `gui_main` |
| Render pipeline: compilation, lead-in, trim, dispatch, reuse | `src/parser/phase_reset_frame_map_build.h`, `plan_trim` (`src/prepost/trimmer.cpp`), `target_render.{h,cpp}`, `input_render_dispatch.cpp`, `render_fingerprint` (render_cache.h) |
| Playback, the A/B audition, the keep-alive | `playback.h`, `playback_common.{h,cpp}`, `playback_lifecycle.{h,cpp}`, `playback_aaudio.cpp`'s head, `ab_audition.h` |
| GitHub: history view, diff, checkpoint, pull | `run_publish_chord`, `history_diff.{h,cpp}`, `git_repo.h`, `history_commit_worker.h`, `history_prefetch.h` |
| The platform, the loop, the GPU canvas, the APK | `platform.h`, `platform_android.{h,cpp}`, `gl_canvas.{h,cpp}`, `canvas_sink.h`, `apk/` (`build_apk.sh`, `package_java.sh`), `deps/`; `android_notes.md`, `gpu_canvas_2026_10.md`, `gui_perf_campaign_2026_10.md` |
| Tempo, propagate paste | `warp_tempo_step_move`, `phase_reset_propagate.h`, `propagate_blocks.h` |
