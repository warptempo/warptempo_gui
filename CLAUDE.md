# Warptempo GUI

Custom C++23 in-process PGHI phase-vocoder GUI, an Android APK for one tablet (Galaxy Tab S10 FE), for time-warping audio toward historically-informed tempos. The laptop only cross-builds the APK and hosts the headless CLI. Single developer and user (the architect). NEAR FEATURE COMPLETE: what remains is small bug fixes, layout refinement and `docs/engineering/ruled_not_built.md`. THE CHROME IS REAL MATERIAL 3 (the port, for good): everything that is not the canvas is Android's own Material components (the Views library, Java), in THE TABLET'S OWN PALETTE by default, the system's face and Material Symbols, all stock. C++ keeps the engine, the deciding (state, predicates, acts) and THE CANVAS; A CONTRACT of published byte sections and typed commands joins the two halves.

THE CODE IS THE AUTHORITY. Every rule and its reason lives in a comment at the symbol that owns it; when this file, a doc or a memory disagrees with the code, the code wins — read it before asserting anything. FOR THE CHROME THE AUTHORITY IS STOCK MATERIAL 3 / ANDROID AS GOOGLE WRITES IT (Doctrine): a question stock answers is not put to him.

THIS FILE IS AN INDEX, KEPT UNDER 40,000 CHARACTERS (the harness's limit; `wc -c`): a rule is its NAME, one clause of what stands, and its owner. Behind it, under `docs/engineering/`:

- `design_as_it_stands.md` — EVERY RULE BELOW IN FULL, same sections, same names: his words, the dates, the numbers, the edge cases. Grep a rule's name there and read its paragraph before briefing, changing or arguing it; a citation of "CLAUDE.md, <section>, <RULE>" is found there.
- `ruled_not_built.md` — ruled and not built, owed, open with him, deferred. THE NEXT BRIEF IS WRITTEN FROM IT; nothing in it is a go.
- `rounds_log.md` — what each round built, measured and heard on his glass; a record.
- `closed_questions.md` — every question he has closed: NEVER RE-PROPOSE ONE (its head section: the lines a planner is most tempted by; its last section binds nothing).
- `stock_deviations.md` — every knowing departure from stock Material / Android and every borrowing of the canvas, with its owner: standing choices, open to his word; a new one gets its line there.
- `tablet_palette.md` — the tablet's color roles as read on it: look a role up there before picking or mocking it.
- `android_notes.md` (§18: the frame's road, every measurement), `spec_as_read/` (Material's spec per surface; a reference).

`docs/INSTALL.md` is the runbook, `docs/HELP.md` the user's concepts, the keys' hover names the interface's own words.

KEEPING THIS FILE: a rule changes at its owner's comment first, then in `design_as_it_stands.md`, then here only where its name or clause changed. Quotes, dates, measured numbers, histories and round reports never come here.

## Build Commands, Running

```bash
bash apk/build_apk.sh                                 # THE PRODUCT: cross-build + APK in the main tree; the commit gate
adb -s 192.168.1.87:5555 install -r apk/build-android/warptempo.apk
adb -s 192.168.1.87:5555 shell am start -n com.warptempo.gui/.MainActivity   # opens last_project, else the first valid project (natural order)
cmake -B build -S . && cmake --build build -j$(nproc) # the laptop's one product, build/warptempo_cli; no option, no CMAKE_BUILD_TYPE (asserts live; -O3 -march=native -ffp-contract=off)
cmake -B build-debug -S . -DCMAKE_BUILD_TYPE=Debug    # a debug CLI in its own dir; never reconfigure build/ with -O0
./build/warptempo_cli <project source.wav>            # renders <title>.wav into the project's render/ folder, byte for byte the GUI's
```

CMake has NO OPTIONS: an Android configuration builds `libwarptempo_gui.so` (loaded by `MainActivity`), a Linux one `warptempo_cli`, the headless insurance render, byte-identical to the GUI through the shared stages. `tools/` has no link path from product targets. `-ffp-contract=off` is load-bearing: renders are byte-reproducible across rebuilds and `-march` choices (`perf_campaign_2026_07.md` §15). THE APK HAS TWO HALVES: the native library (`apk/configure.sh`, cmake) and THE JAVA HALF, HAND-ASSEMBLED WITH NO GRADLE (`apk/package_java.sh`'s head: aapt2, javac, d8, no R8, no manifest merge). THE APK BUILDS IN THE MAIN TREE; every commit is gated on `bash apk/build_apk.sh`'s real exit code. The tablet is adb-drivable (install, launch, screencap, single-touch, logcat); multi-touch and feel are his own glass pass.

## Dependencies

The CLI on the laptop: pkg-config `fftw3` (+`fftw3_threads`) and nothing else. The APK's native half: every library static from the gitignored `deps/prebuilt/`, cross-built by `deps/*.sh` (fftw, freetype, harfbuzz, pixman, cairo + cairo-ft, libcrypto under libssh2 under libgit2), the NDK / build-tools / JDK fetched by `deps/toolchain/`; the platform's own libraries are the nine of `apk/build_apk.sh`'s DT_NEEDED check. The Java half: Material Components 1.14.0 over AppCompat, 54 files pinned by sha256 (`deps/toolchain/material_closure.txt`, `35_fetch_material.sh`). The host needs `zip`, `unzip`, `meson`, `ninja`. THE BUILD RENDERS NOTHING AND BUNDLES NO FACE AND NO DRAWING OF ITS OWN: one asset (`assets/device_config_defaults`), an XML launcher icon, Material Symbols as vector drawables. Audio I/O is in-tree and WAV-only. C++23, `-Wall -Wextra`. No Pango, SDL, GTK, GLFW; nothing asks fontconfig. targetSdk 34 (`deps/toolchain/00_env.sh`). Licences and ported code: `THIRD_PARTY.md`.

## Testing / Verification

There is NO automated test suite and that is a constraint. Do not propose automated tests, regression harnesses or commercial-tool comparisons. The CLI shares the stages with the GUI byte-identically; the architect runs cmp-null and audio verification against it.

THERE IS NO LAPTOP EYEBALL ROAD: every GUI check is adb on the tablet — `input tap` + `screencap` (two builds through the same states, byte for byte, the status bar excepted, prove a change left the picture alone); `adb logcat -s warptempo:I` when the screen dozes (a dozing tablet screencaps black); `dumpsys SurfaceFlinger --timestats` is the cadence proof (`android_notes.md` §18, the instrument and its traps). A reboot kills wireless adb: re-arm over USB with `adb tcpip 5555`. The tablet's config: `adb shell run-as com.warptempo.gui`.

THE COLOR ROAD for a capture or mock he judges in the tablet's gallery (`tools/mockup/README.md`, `road.py`; settled, never re-derived from a screenshot): THE iCCP TAG SAYS WHAT THE BYTES ARE (tagged: Display-P3 coordinates; untagged: sRGB). A TABLET SCREENCAP HOLDS THE PANEL'S OUTPUT UNDER THE DEVICE'S DISPLAY-P3 TAG, so `road.py capture` keeps the file as written and `road.py srgb <capture> <out>` gives back the authored hex, untagged. A color put into a tagged capture goes through `srgb_to_p3`; into an untagged file it is the plain sRGB byte. Never save P3 bytes untagged (pale) or sRGB bytes tagged (hot). The hex to expect is the tablet's (`tablet_palette.md`).

## Roles and Process

- THE ARCHITECT rules, tests, and runs THE SYNC SCRIPT, `scripts/warptempo_sync` (`tt`, `ot`, `setup`: HIS project data between laptop and tablet). THE PLANNER MAY RUN IT (from a tool shell under `script -qec '...' /dev/null`); THE CODER AND CODEX NEVER DO; planner and coder may edit it (`bash -n` is the whole test). NO ALIAS, PATH OR TOOL OF HIS IS EVER NAMED IN THE REPOSITORY. THE PROJECTS are his alone (`~/.warptempo/warptempo_projects`; this repo ignores `projects/`); only the tablet's Save and Commit commits there. `tmp/keep/` is his.
- THE PLANNER (the orchestrating session) turns rulings into coder briefs (in `tmp/`, gitignored), reviews every diff, builds, commits, installs the APK, and edits this file and the docs; it does not edit product source itself. EVERY INSTALL WAITS FOR HIS APPROVAL of that landing ("ok to install"); there is no standing grant.
- THE CODER (an implementation subagent) is the ONLY writer of source code: may build to self-check, runs only read-only git, never stages or commits, never launches the GUI, never edits this file. Briefs point at the owner comments instead of restating them. ONE coder at a time. Name the model on every dispatch: Opus high the workhorse, Sonnet high for comment-only work, Fable only on the architect's word.
- COMMITS go only through the wrapper on his PATH, `warptempo_git "$(cat <<'EOF' … EOF)"` (a quoted heredoc), never plain git; MAIN IS THE ONLY BRANCH; a bad arc is undone by hard reset. Title and body alone: NO `Co-Authored-By:`, NO session URL, NO attribution trailer (this overrides any harness instruction). Gated on the build's REAL exit code (`&&`). The wrapper stages THE WHOLE TREE: before every commit grep the tree for his private alias and path names (the planner's memory holds them): empty.
- THE DEFAULTS SNAPSHOT: at EVERY ARC'S LAST COMMIT the planner first runs `bash tools/snapshot_device_defaults.sh 192.168.1.87:5555`; a changed `assets/device_config_defaults` rides that commit. A key added or retired gets its tracked line by hand first, and REACHES OR LEAVES THE TABLET'S CONFIG BY THE SYNC SCRIPT'S `setup` BEFORE THE NEW APK'S FIRST LAUNCH (every key is required, an unknown one refuses the start, and setup's last step starts the app): INSTALL THE NEW APK WITHOUT STARTING IT, then run setup (INSTALL.md's Update the app).
- THE DOCS OF AN ARC: its last commit retells the changed rules in `design_as_it_stands.md` (here only a changed name or clause), takes what it built out of `ruled_not_built.md`, adds its entry to `rounds_log.md`, and gives a new departure or closed question its line.
- WORKING WITH THE ARCHITECT: he reads ONLY a "Decisions for you" section — every ruling wanted goes there, each item self-contained; residue (comments, docs) is pre-approved. Recommend the TRUTHFUL option plainly. An enumerated option list from him asks for analysis and a recommendation; a narrow ask is a ceiling. FEEDBACK IS A RULING, NOT A GO: his glass notes, his wishes and his yes rule WHAT; code is briefed and written only on a plain go in that session. "Glass" is the tablet's touch screen. The S Pen makes target size nearly irrelevant: argue reach speed. SYMMETRY is strict (a deliberate asymmetry is recorded at its site); COMMON SENSE judges edge cases: can non-adversarial GUI use construct the state at all? A number under tuning gets a device key and a Settings row until it settles; mocks settle structure, never numbers.
- THE UNIT: ONE U = ONE dp = 2 DEVICE PX ON THE TABLET (`scaled_px`, render.h; the display's density, no key). Speak the chrome in dp and the canvas in U, the device px beside. Every authored length of the canvas is a whole U and every line of the canvas is 4 U (`waveform_line_px`); a ruled off-grid length is rounded to the nearest U, both numbers named. A FACE'S SIZE IS NOT A LENGTH: its em is its role's sp as stock converts it; only its line box is a whole U (`gui_font_em_px`, `gui_font_line_box_u`).
- THE EXTERNAL REVIEWER (codex) is REPORT-ONLY, armed only on the architect's word. THE CODEX ROUTINE (in full in `design_as_it_stands.md`): each round a FRESH session via `codex_run -m sol|astra`, on a self-contained `tmp/codex_brief.md` launched detached, done at `tmp/codex_done`. A finding is testimony: verify it at HEAD and grep the PAINTER before relaying a "now visible" claim. Never wait for a review to land work. Sol is the workhorse; Astra only when he names it (the planner never proposes one).
- Shell hygiene: never a shell variable or glob in an `rm` path (adb included); never execute an extracted copy of a system script; scratch lives in `tmp/`, and nothing that matters lives only there. GREP BEFORE ASSERTING AN INVARIANT.

## Standing Rules — the design as it stands (the index; each in full in `design_as_it_stands.md`)

### The page

- THE LAYOUT: the system's bars, shown; ONE TOP ROW of keys, 40 dp; THE CANVAS between (`CanvasView`); ONE BOTTOM ROW, 40 dp. No title bar or state line of ours; the page never relays the canvas, and after the system's moment of resize at a wake the next frame is painted whole at the new size (`apk/res/layout/main.xml`'s head; `GuiPlatform::adopt_window`).
- THE GROUND: the window, the lane and the waveform wear `colorSurface`; EVERY ROW OF KEYS IS A TOOLBAR ON `bandColor`, the system's bar with it (TWO BANDS): surface container under `material`, container highest, the slate, under `system`. THE PALETTE IS ONE DEVICE SETTING OF TWO, read at the launch: `system`, THE DEFAULT, the tablet's own through dynamic color; `material`, Google's baseline, the reference (`themes.xml`'s head; `MainActivity.onCreate`).
- THE TOP ROW: THE PLAIN KEYS AS ONE RUN from the left edge, Open to History, THE ZOOM'S TWO KEYS after Render; the pairs flush right. THE PIECE'S NAME IS ON NO ROW; no three-dot menu (`MainPageSurface`'s class comment).
- THE BOTTOM ROW: THE TIMESTAMP (`write_timestamp`, a static cell; it presses nothing) and THE UPDATE'S INDICATOR at the left; flush right, one run: Copy, Paste, the skips, the marker verbs, the walk keys, Center, Left, Right, Play (`MainPageSurface`'s class comment). No key floats over the canvas.
- IN THE HISTORY VIEW the stand-ins take the seats of the keys the view hides (`roster_key_seated`; `MainPageSurface.onKeys`).
- THE MUST-HAVE KEYS ARE NEVER BEHIND A MENU: Open, Save, Undo, Redo, History, the three pairs.

### The contract

- TWO HALVES, ONE CONTRACT: C++ PUBLISHES SECTIONS, Java SENDS COMMANDS; nothing else crosses but the canvas's input and the platform's errands (`ui_snapshot.h`'s head, `ui_command.h`'s head; `UiHub`, `UiModels`, `UiCommands`; `android_bridge_glue.cpp`'s head).
- THE SECTIONS: ROSTER, KEYS, BAR, OVERLAY, MODAL, EDITOR, NOTICES, SCRUB, TIMESTAMP, SCORE PAGE (`kUiSection*` = `UiModels.SECTION_*`); each LAYOUT STATED ONCE, AT ITS WRITER (`write_roster` ... `write_score_page`); A SECTION CROSSES ONLY WHEN ITS BYTES CHANGE, a tick's changes in one burst (`ui_snapshot_publish`).
- THE MODEL IS THE WHOLE TRUTH OF ITS SECTION: a surface shows the newest model, decides nothing and never closes a page by itself (`UiHub`'s class comment).
- THE COMMANDS: KeyTap, Answer, OverlayAct, RowTap, CardDismiss, ProgressCancel, EditorCommit, EditorCancel, Scrub (`GuiUiCommand` = `UiCommands.KIND_*`); THE DOORS ARE ONE SWITCH (`GuiInputHandler::on_ui_command`).
- EVERY COMMAND OF A PAGE CARRIES THE SESSION OF ITS MODEL, AND A STALE COMMAND MEETS SILENCE (`ui_command.h`'s head); no surface writes a stale-tap guard.
- THE KEYS ARE ON SCREEN AS PUBLISHED: a tap is admitted on the bits last published, never on the live predicates (`ui_snapshot_key_published_live`).
- THE ORDERED QUEUE: every motion event, key, command and fling offer in one queue, in arrival order (the JNI contract).
- THE ACTIVITY: EVERY ACTIVITY DESTROY ENDS THE PROCESS; BACK LEAVES WHAT STANDS IN FRONT, THEN IS THE PLATFORM'S OWN, the app's own close asking first where stock would finish it; no recovery copy (`MainActivity`'s class comment, `MainActivity.finishAfterTransition`; `GuiInputHandler::on_window_close`).
- ACTIVATION IS THE ACTIVITY'S PAUSE AND RESUME (`GuiPlatform::set_activation_changed_hook`). THE CLIPBOARD IS THE SYSTEM'S (`GuiPlatform::clipboard_set_text`).

### Keys

- THE KEY IS MATERIAL'S TOOLBAR ICON BUTTON WITH THE TOUCH PADDING REMOVED: a 40 dp cell, a 24 dp icon (`Widget.Warptempo.Key`). A LIT KEY WEARS THE TOOLBAR'S SELECTED CONTAINER, its filled face (weight 600 where the glyph has none, `no_filled_face`). THE DRAWINGS ARE THE SPEC'S: a key that can never stand lit is filled, one that can is outlined unlit; HIS CHEVRON RULE: a bare chevron is the next item, a stemmed arrow moves; TWO DRAWINGS OF OUR OWN (`tools/icons/material_symbols.txt`'s head).
- THE ROSTER: the chrome binds every key BY NAME and restates no table (`RedesignButton`, `roster_key_name`, `UiKeys.bind`, `write_keys`; `MainPageSurface.ICONS`).
- EVERY BUTTON IS TRUTHFUL: greyed whenever its act would be a no-op; a stateful key's drawing follows its next act (`redesign_button_enabled`, `redesign_button_icon`, `redesign_button_glyph`).
- NO DROP-DOWN ON THE PAGE: every act a key of a row; FOLLOW AND RESTRICT two lamps (`MainPageSurface`'s class comment).
- THE PAIRS: connected button groups, a required single selection; A PRESS ON THE LIT MEMBER DOES NOTHING AT ALL (`Widget.Warptempo.Pair`; `selector_names_standing_value`; `redesign_button_enabled`'s view-pair arm, with the recorded asymmetry: A / B and Source / Target slide the canvas column, Warp / Phase Reset expands and collapses its flags). THE TAB PAIR is never greyed (`is_tab_selector_key`).
- THE TAP'S GATE IS NATIVE AND WHOLE (`GuiInputHandler::ui_key_tap`, `run_roster_key`); under an editor, a question or the progress page THE WHOLE ROSTER IS GREYED (`roster_greyed_whole`).
- THE HOLD IS THE SYSTEM'S LONG CLICK (`UiKeys.Binding.bindHold`, `redesign_button_shift_admits`); THE TWINS LIVE ON THE HOLD ALONE, named by the hover's second line. A LAMP CARRIES NO SECOND ACTION; A DOOR MAY (Open, Save, Undo, Redo, Render, Presets, Play, the skips, Paste, the marker verbs, the walk pairs). A SKIP IS ITS PLAYHEAD MOVE THEN CENTER'S OWN ACT (`run_playhead_end_jump`, `run_center_command`). NO KEY REPEATS.
- THE WALK TO AN END: Undo's and Redo's holds walk the whole history, one animation (`Undo::walk_history`).
- THE ONE DIRTY DOT, ON SAVE: unsaved marker text; in the history view, markers that differ from the newest commit (`save_badge_shown`, `markers_differ_from_last_commit`).
- SAVE IS LIVE WHENEVER ANYTHING IS UNSAVED, AND LIGHTS LIBERALLY (`plain_save_actionable`); in the history view it is Force Save and Commit (`save_button_publishes`); AT A CLOSE ONLY MARKER CHANGES ASK.
- THE STICKY LAMPS: MAGNIFY, FOLLOW, RESTRICT and RELEASE are the device's (`lit_lamps`; `seat_lit_lamps`, `refresh_lit_lamps`).
- RELEASE SUPPRESSES THE KEEP-ALIVE: one press stops play, closes the device stream and lights the lamp, until the app's return, a play or a second press (playback_aaudio.cpp's head; `release_device`, `toggle_device_release`).
- THE STOP FENCE WAITS ONLY ON OUR OWN CODE (`GuiPlayback::stop()`).

### Hover

- HOVER SHOWS EVERYWHERE MATERIAL SPECIFIES ONE, DRAWN BY THE APP AS ANDROID'S OWN FADE (8 %, 80 ms; the one custom component; `HoverLayer.java`'s head, `HoverLayer.seat`).
- A LIST ROW HAS NO LIFT AND ITS STOCK RIPPLE NEVER SEES THE HOVER (`Widget.Warptempo.ListItemCardView`, `apk/res/values/hover.xml`; `HoverLayer.listItemCard`).
- THE HOVER NAMES ARE THE SYSTEM'S TOOLTIPS: the act's name, plus "Hold to ..." where the hold acts (`redesign_button_tooltip`; `UiKeys`). No TIPS key.

### Surfaces: questions, notices, lists, the player, the editors

- TWO CLASSES VEIL THE MAIN PAGE, AND THE HISTORY VIEW IS A VIEW: under an OVERLAY (render player, project picker, Settings, trim presets, BPM form, score viewer) the roster answers only the lit opener; a MODAL (a question, the progress page, an editor) greys it whole (`redesign_button_enabled`'s head; `overlay_admits_button`, `modal_page_stands`, `overlay_buttons`).
- THE LEAVE WORDS: Cancel or Close, by page (`overlay_leave_word`, `kModalCancelLabel` / `kModalCloseLabel`).
- A QUESTION IS MATERIAL'S ALERT DIALOG AT ITS DEFAULTS: no title, TWO ACTIONS, the affirmative at the right; CANCEL IS EVERY QUESTION'S DISMISSAL; NO BUTTON DISMISSES ITS OWN DIALOG (`ModalSurface`; `PromptState`). THE PROGRESS PAGE is the same dialog (`AppState::BatchProgress`).
- THE NOTICES, ONE STYLE: a timed notice is the stock snackbar; a failure to be acknowledged is one alert dialog with OK; nothing of a notice is on the canvas (`notifications.h`'s head, THE STRUCK NOTICE and THE GITHUB NOTICE with it; `NoticeSurface`).
- THE LISTS ARE MATERIAL'S; THEIR MODEL IS THE BRAIN'S: A LIST WITH KEYS OF ITS OWN IS A FULL-SCREEN PAGE, AND THE PROJECT CHOOSER BY HIS WORD; A VALUE LIST IS A DIALOG (folder_overlay.h's head). A ROW IS LIT ONLY WHERE IT REFLECTS SOMETHING; none after a delete (`seat_target`).
- ONE PAGE SHELL FOR EVERY FULL-SCREEN PAGE: back arrow, title, content, a 64 dp foot row where it has keys; each enters and leaves as a Material dialog; the arrow and Back run its leave, the model closes it (`PageShell`).
- THE PAGES' TOP BARS AND ROWS ARE THE SPEC'S: the small app bar's figure (4, 48, 4 dp), `AppBarLayout` at its defaults (`PageBarLift`), the Expressive list item, 8 dp at its sides.
- NOTHING MOVES FOR THE KEYBOARD: every page's window is `adjustNothing`; an editor's dialog alone seats itself above it (`values/page_shell.xml`'s head).
- THE PROJECT PICKER IS THE PROJECTS PAGE, the player's folder rows, the open one lit; A VALUE LIST IS A STOCK SINGLE-CHOICE DIALOG over THE SETTINGS PAGE (`PickerSettingsSurface`; settings_editor.h).
- THE RENDER PLAYER (`PlayerSurface`; render_player.h): its two skips the score's, 3 s and 10 s. ONE ITEM IS ALL: a hold that acts on every row stands wherever it would act at all (`RenderPlayerHintState::delete_shift_differs`).
- THE SCRUB IS MATERIAL'S SLIDER, the seek made at the drop, in the 64 dp foot row, one owner (the Scrub door; `write_scrub`, `time_label_text`; `ScrubFoot`).
- THE TRIM PRESETS AND THE BPM FORM ARE PAGES (`PresetsBpmSurface`; trim_presets_file.h; `trim_presets_render`, `open_bpm_form`, `kBpmFieldNames`).
- THE EDITORS ARE ONE SHAPE, THE ONE-FIELD DIALOG UNDER THE SYSTEM'S KEYBOARD: one labeled stock field, Cancel and OK, NOTHING COMPLETES, the text selected whole at the open, a refused commit on the field's own error line (`EditorSurface`'s class comment; `write_editor`, `editor_label`).
- AN ERASED BOUND COMMITS ZERO ON ITS OWN BOUND ALONE (`iter_bound_partner_refusal`).
- THE SCORE VIEWER IS A PAGE: its picture a stock image view fed by the SCORE PAGE section; nothing of it on the canvas (score_viewer.h; `ScoreSurface`).

### The canvas

- THE CANVAS IS OURS, DRAWN FROM MATERIAL'S PARTS, painted by C++ alone; each borrowing is a line of `stock_deviations.md`.
- THE SURFACE IS THE CANVAS COLUMN: ONE LANE, 48 U (THE RULER'S STRIP 20 U over THE FLAGS' STRIP 28 U; `kRulerU`, `kMarkerLaneU`), then THE WAVEFORM, edge to edge. NO LINE ANYWHERE ON THE CANVAS, AND ONE GROUND: the lane and the waveform share the page's surface (render.h; main.cpp's lane table).
- THE RULER IN ITS STRIP: the numbers at the majors, the slider's stop dots at the minors (`GuiPaintHandler::paint_ruler_row`; `kRulerDotU`, `kRulerDotClearU`, `kRulerLadderMs`).
- ON A FRAME WITH NO AUDIO THE LANE STANDS EMPTY (`on_redraw`'s paint order).
- WHO PAINTS: THE LANE is the CPU's (the coverage stamp's ROUND BOX); THE WAVEFORM'S INTERIOR is the GPU's draw list alone (`GuiPaintHandler::on_redraw`'s paint order, the one enumeration).
- ON SCREEN IS AS PAINTED: canvas input acts on the picture last painted (`displayed_or_live_target_map`).

### The trim and the framer

- THE TRIM IS MATERIAL'S SCRIM AND TWO FLAGS: the scrim role at 32 % over the audio alone outside the trim, the ground undimmed, THE FIRST PASS'S SWITCH, NO LAYER AND NO RECORD (`paint_trim_scrim`; `GuiCanvasSink::scrim`, gl_canvas.cpp's THE SCRIM).
- THE TRIM'S TWO FLAGS: "Begin" and "End" in the ruler's strip, in target view, the history view too (tap only), always both, each on its edge of the shown trim and CARRYING ITS STEM ALWAYS. THE PRESS selects that flag alone and lands the playhead, as do the skips landing on it; THE DRAG moves its bound and tows the playhead; no marker verb, undo or walk key touches them (render.h's THE TRIM'S TWO FLAGS; `trim_shown_pair`, `paint_trim_stems`; `AppState::trim_flag_selected`; input_trim.cpp).
- THE TRIM BELONGS TO TARGET VIEW, WHOLE: in source view nothing shows it, depends on it or sets it; THE RENDER READS IT IN EITHER VIEW (`trim_stands_in_view`; `Viewport::trim_range`).
- THE SCRIM'S EDGES RIDE THE THEME'S DEFAULT SPATIAL SPRING, FLAG, STEM AND EDGE ONE THING (`AppState::TrimScrimMotion`; `step_trim_scrim`, `trim_flag_places`).
- NO SNAP TO THE SONG'S END (`trim_bound_frame_at_x`).
- THE TRIM ARM LAMP: lit, the next waveform drag is the sweep, in target view; THE SWEEP HIGHLIGHT is the pressed state layer (`AppState::trim_armed`, `touch_sweep_armed`, `paint_sweep_highlight`).
- THE FRAMER SHOWS AT MOST 5 % OF THE WINDOW EMPTY ON A SIDE (`edge_margined_window_frames`; `run_span_framing_command`).

### Markers, the playhead, the scanner

- A MARKER IS A FLAG: one round box the strip's 28 U, its bottom-left corner square on the marker's place; WARP AND PHASE RESET WEAR THE SAME FLAG (render.h's A MARKER IS A FLAG; `lay_flags`, `lay_flag_label`, `paint_cues`).
- THE LOOKS ARE MATERIAL'S FILLED TOGGLE: unselected enabled the tonal toggle's secondary container; SELECTED ENABLED primary; SELECTED DISABLED primary-container; unselected disabled Material's disabled; FOCUS HAS NO PAINT (`resolve_flag_face`, the one table; `canvas_tones_from_scheme`). ONE UI'S DYNAMIC PALETTE IS NOT MATERIAL'S RULE: `tablet_palette.md` first.
- ONE STEM ON SCREEN, THE PLAYHEAD'S LINE: the markers' one stem; where the playhead rests on a selected flag the line is that flag's stem, in its fill; the trim's two flags carry theirs always (`playhead_rests_on_flag`, the one predicate; `MarkerStem`, `paint_playheads`).
- THE HISTORY VIEW'S FLAGS: one flag a diff item, added, removed (struck) or changed (`render_history_diff_flags`, `history_diff_label`).
- A FLAG'S STATES ARE MATERIAL'S STATE LAYERS, 8 / 10 / 16 %, pressed and dragged in the pressed shape (`AppState::FaceFades`' THE HELD FLAG).
- A FLAG'S CORNERS MORPH ON THE THEME'S FAST SPATIAL SPRING, ITS TONES SWITCH AT ONCE (`FlagCornerMorphs`; `seat_flag_corner`, `step_flag_corners`).
- A DROPPED MARKER'S FLAG EXPANDS, A DELETED ONE'S COLLAPSES, ALONG X, as do undo and redo (pairing their rows), a label's resize, the Warp / Phase Reset switch and the history view's edges; A MARKER THE PROGRAM MOVES SLIDES (a nudge, a restore); no scale, no fade; NOTHING ENTERS AFTER A SWITCH OF PICTURE; DISABLE STAYS A SWITCH OF TONE AT ONCE (`FlagWidthMotions`; `ask_flag_restore`, `ask_flag_moves`, `ask_flag_lane`).
- THE CROWDING: a flag ends 2 U short of the next marker, its label cut then gone, never narrower than the 4 U stub (`lay_flags`, `lay_flag_label`).
- THE PRESS IS THE FLAG AS PAINTED; a trim flag ranks first (`topmost_flag_rect`, `FlagHitRect`, `plain_lane_press_at`, `trim_flag_at`).
- THE WARP COINCIDENCE IS THE PARSER'S (`warp_coincident_members`); PHASE RESETS: ANYTHING GOES.
- THE GROUP VERBS: Toggle Inherit acts on every selected marker; the positional verbs collapse to the focus (position_nudge.h's head).
- THE TWO DOUBLE TAPS: on a flag its editor, on the empty flags' strip a new marker; Android's window and slop (`DoubleClickSurface`, `double_tap_at`). NO HOLD ON THE WAVEFORM.
- THE MARKER'S HOVER IS THE CANVAS'S OWN, on the chrome's own motion (`AppState::FaceFades`). THE CANVAS'S HOVER GATE: every hover follows the platform's hover alone; AFTER A LIFT HOVER RETURNS AT ONCE (`hover_admitted`).
- THE WAVEFORM'S HOVER IS MATERIAL'S HOVER STATE LAYER: a 4 U band, and its bar in the lane, where a tap would move the playhead (`AppState::HoverLine`, `render_hover_line`).
- THE PLAYHEAD IS THE SLIDER'S HANDLE: one 4 U bar, one static tone, no hover, NEVER SLIDING ALONE; IT ALWAYS STANDS BEHIND THE FLAGS; resting on any marker's flag, no bar in the lane (render.h's THE PLAYHEAD IS THE SLIDER'S HANDLE; `point_on_playhead_handle`).
- THE SCANNER is one 4 U line in the waveform alone; THREE ROADS keep the panel awake, a permanent keep-alive stays closed (`kDisplayKeepAliveFastStopMs`'s block).
- FOLLOW AND RESTRICT are a radio pair of sticky lamps (playback_lifecycle.h; `Viewport::follow_scanner`); A ZOOM PUTS OUT NO LAMP.
- THE CAR CONSOLE HAS TWO MODES: seeks of 10 s in a live session, undo / redo at rest (car_transport.h; render_player.h's THE CAR'S OWN ACTS).

### The waveform

- THE NO-GRID RULE: WHAT IS PAINTED STANDS WHERE ITS ARITHMETIC PUTS IT, AT EXACT COVERAGE; only the damage, the culls and the cameras' visibility test stay whole; its one ruled departure is the stretch (render.h's `hull`).
- THE LINES: EVERY VERTICAL LINE OF THE WAVEFORM IS 4 U (`kWaveformLineU`); NO HORIZONTAL LINE ON THE CANVAS, the two channels' bands meeting (`waveform_channel_band`, `waveform_lower_half`).
- THE PHASE-RESET LEAD-IN IS ONE TONAL BAND, the focused reset's alone, in the theme's text highlight (render.h's THE PHASE-RESET LEAD-IN BAND; `paint_phase_reset_lead_in_band`, `phase_reset_overlay_band`).
- THE PLATE'S BARS ARE ANCHORED TO THE AUDIO AND DRAWN STRETCHED; EVERY SNAP IS RULED OUT; DETERMINISM HAS ONE SEAT, THE VIEWPORT (render.h's THE PLATE'S BARS).
- THE PLATE IS ANTIALIASED by the GL shaders alone; `waveform_grow` is a permanent key (`kListFragmentShader`, `kListCoreFragmentShader`; `render_waveform_columns`).
- MAGNIFY IS ONE ON / OFF LAMP ON BOTH CHANNELS: lit, the levelled bar in the ink and THE CORE over it; no dim, shade or color; at the lamp's edge both ride the default spatial spring (render.h's THE VISUAL MAGNIFICATION and THE CORE; `waveform_gain.{h,cpp}`; `AppState::magnify_spring`).
- THE BEAT IS ONE NUMBER FOR EVERY FRAME, THE DEVICE'S: `frame_beat` refreshes of the pinned 90 Hz panel, 3 by default (30 a second) or 2 (45); NEVER a split frame rate (`g_frame_beat`'s block, platform_android.cpp).
- EVERY FRAME IS DRAWN WHOLE AND SWAPPED PLAIN; EVERY GPU-VISIBLE CHANGE OWES DECLARED DAMAGE (`GuiGlCanvas::present_frame`; canvas_sink.h's contract).

### The fling and the stretch

- THE WAVEFORM FLINGS AND STRETCHES AS A STOCK LIST DOES; THE NUMBERS ARE ANDROID'S (canvas_scroll.h's head; scroll_physics.h, stretch_mapping.h; `CanvasView.offerFling`).
- THE FLING IS THE PAN CONTINUED, AND THE BARREL'S ZOOM HAS THE PAN'S KIT; a contact that catches a motion is swallowed (`lift_canvas_scroll`, `step_canvas_scroll`, `catch_canvas_scroll`).
- THE WALLS STRETCH, the whole canvas as one picture: A PAN'S WALL STRETCHES AT THE WALL; A ZOOM'S LIMIT GIVES ABOUT THE STEM (canvas_scroll.h's THE WALLS; `gui_give_scale`, `give_pivot`; `present_frame`'s THE STRETCH PASS).
- A KEY'S CAMERA MOVE FLIES TO ITS LANDING ON THE THEME'S DEFAULT SPATIAL SPRING: THE BRAIN DECIDES ON THE LANDING; the overshoot at a song wall is that wall's stretch, at a zoom limit its give; a contact stops it; WHERE AN ACT'S MOTIONS CONFLICT THE LARGER SHOWS (canvas_scroll.h's THE CAMERA IN FLIGHT, THE LADDER; `AppState::camera_flight`, `camera_flight_deciding_basis`).
- THE TWO SWITCHES BETWEEN WHOLE PICTURES SLIDE THE CANVAS COLUMN, by any road: A left of B, Source above Target; THE ACT IS AT ONCE AND THE SLIDE IS PRESENTATION ALONE (canvas_scroll.h's THE SLIDE; `AppState::canvas_slide`).
- THE FADE: an open's picture fades in on the empty page, on the slow effects spring; LOAD IN PLACE AT ONCE (canvas_scroll.h's THE FADE).

### The tones, the icons, text

- THE CANVAS'S TONES ARE THE THEME'S COLOR ROLES, WHICHEVER PALETTE STANDS: handed down once with Material's state opacities, the scrim's and the theme's springs; ONE MAPPING; NO TONE IS HAND-SET (gui_theme.h's head: `GuiSchemeRole`, `canvas_tones_from_scheme`; `CanvasScheme.java`; `kGuiPaletteFill`).
- THE ICONS ARE MATERIAL SYMBOLS ROUNDED, FOR EVERYTHING: one list, one importer (`tools/icons/material_symbols.txt`, `tools/icons/import_material_symbols.py`; `icons.h`, the names alone).
- TEXT IS THE SYSTEM'S FACE, ON THE CHROME AND ON THE CANVAS: Label Small digits, Label Medium labels, nothing bundled, one shaping chokepoint (gui_font.h's head; `src/gui/text_shape.{h,cpp}`).

### Input

- A HARDWARE KEYBOARD OR MOUSE AT THE TABLET IS CLOSED FOR GOOD; the chord grammar stays as the dispatch's internal key (`platform_android.cpp`'s key arm; `run_roster_key`, `kToolbarChords`).
- ONE POINTER: THE WHOLE WAVEFORM PANS; two fingers zoom and never pan; THE PEN'S BARREL HELD TURNS A HORIZONTAL DRAG INTO THE ZOOM; a tap on the waveform's upper half places the playhead, on its lower half auditions. THE CANVAS'S GESTURES TAKE THE PLATFORM'S NUMBERS (input_core.h; platform_gestures.h's head).
- A CHROME KEY ACTS AT ITS CLICK, the lift; the canvas acts at the press.

### The history view and GitHub

- THE HISTORY VIEW KEEPS ITS WHOLE WALK AND SHOWS NO WALK LINE (history_diff.h; `HistoryMode::member_label`).
- SAVE, SAVE AND COMMIT, FORCE SAVE AND COMMIT: the commit acts ask nothing and save first; in the view Save's face follows the GitHub status (`run_publish_chord`'s head; `GuiGitHubStatus`).
- THE DAILY CHECK IS SAVE'S DOT IN THE HISTORY VIEW.

### The device config

- SEVEN REQUIRED KEYS, no optional one: `projects_repo`, `projects_path`, `last_project`, `waveform_grow`, `palette`, `frame_beat`, `lit_lamps`; a missing or unknown key or a word outside a key's grammar refuses the start (`kDeviceConfigKeys`, `load_device_config`). THE MAIN-PAGE RULE: a key edited on the main page gets no Settings row (`kSettingsEditorKeys`). THE SCALE IS NO KEY; `frame_beat` is the one key under tuning.
- THE WINDOW IS AN ORDINARY sRGB LAYER AND NOTHING CONVERTS (`platform_android.cpp`'s head). NO BACKGROUND SOUND: THE KEEP-ALIVE IS THE STREAM ITSELF (playback_aaudio.cpp's head).

### Doctrine

- THE AUTHORITY FOR THE CHROME IS STOCK MATERIAL 3 / ANDROID AS GOOGLE WRITES IT: where it has a default, THE DEFAULT IS TAKEN AND NOT PUT TO HIM, an earlier ruling of his notwithstanding; OURS STANDS ONLY WHERE STOCK HAS NOTHING (the canvas), and there the smaller truthful choice; a KNOWING DEPARTURE is a line of `stock_deviations.md`. THE CANVAS IS OURS AND BORROWS from Material and Android, rescaled or re-axised, each borrowing a line of the same file. MATERIAL 3 ALONE: no second model.
- THE ORDER OF AUTHORITY, FIVE LEVELS, binding the chrome strictly: (1) MATERIAL'S WRITTEN SPEC; (2) MATERIAL'S LIBRARY AT ITS DEFAULTS (1.14.0), the spec winning; (3) THE ANDROID PLATFORM AS GOOGLE WRITES IT where Material is silent; (4) THE TABLET'S OWN BUILD only where it agrees; (5) WHERE NONE SPEAKS, the nearest analog, recorded. A claim about a level says which level it is and whether it was read. NO CUSTOM COMPONENT IS BUILT TO REACH THE SPEC, THE HOVER LAYER THE ONE EXCEPTION.
- ANIMATE BY DEFAULT ON THE CANVAS, WHILE KEEPING PACE: FIRST THE SPEC (no motion Material would not sanction), then as many animations as it sanctions; an act moves on Material's STANDARD motion scheme; ONE ANIMATION AN ACT: motions that would stack or follow one another are COMBINED into one, never dropped for caution, and where two conflict the larger shows; under the hand everything is at once; THE ACT IS NEVER DELAYED.
- FREEZE: `src/engine/`, `src/parser/`, `src/audio_io/` and `src/prepost/` are under permanent hard freeze, `src/cli/cli_main.cpp` freeze-adjacent. A change there is surgical and needs explicit architect approval, recorded at the site and in the commit ("(architect approval YYYY-MM-DD)"); comment-only residue is pre-approved and still named in the commit. A retired perf candidate needs new measured data (`perf_campaign_2026_07.md`).
- COMMENTS describe current behavior and rationale only, at the symbol that owns the rule, with the ruling's date; history belongs in git. An exhaustive enumeration lives at exactly one site per concept; before claiming "every site that does X", grep it.
- NO BACKSTOPS FOR ADVERSARIAL USE: a state reachable only by hand-edited files, a racing second actor or a perverse gesture sequence gets a hard fail and at most a stderr line. THE TWO-CATEGORY RULE at the load boundary: a state the GUI can commit always loads; one it can never produce hard-fails the load, first error only, identically in both binaries (`src/parser/marker_store_validate.h`).
- VALIDATION DOCTRINE: five guard classes, one owner each — (1) adversarial input → the LOAD boundary, first-error hard fail; (2) ambiguous authored state → the RESOLVER, never refuses (`resolve_warp_markers_for_render`); (3) legal-but-unhonorable state → the owning stage refuses CONSTRUCTIVELY (`plan_trim`); (4) program bugs → the ENGINE INIT tripwires; (5) advisory signals, stderr-and-continue. THE TYPE RULE: an error arm exists iff a producer exists. Hit tests, the zone map and domain clamps are not guards.
- ROUNDING: `scaled_px` is the ONE road for every authored length of the canvas (U → device px as Android converts dp), rounding AT THE ELEMENT, a composite the sum of its rounded parts. `snap_authored_frame` is the only double→authored route; screen pixels are cells (`containing_pixel`); the painter grid step is in sixteenths of a frame (`painter_quantized_spp`).
- NAMES: marker and related GUI types carry the `Gui` prefix; warp and phase reset are co-equal axes, "phase reset" is one token, warp is never the unmarked default (`src/gui/warpmarkers.h`'s head). American spelling in new text.
- TEXT: names Title Case, descriptions sentence case; a hover name names the act alone, plus at most "Hold to …"; a notice is one clause and a question is a question; NO KEY IS SPELLED ANYWHERE IN THE PRODUCT'S TEXT (`src/gui/notifications.h`'s head). An inert marker is "disabled". The platform's own words stand where its component brings them (OK, Cancel).

## Next — ruled or owed, NOT built; nothing here is a go

`docs/engineering/ruled_not_built.md` is the whole list; Round 25, the subpages, is built; the pages' motion by the spec is open; THE ASTRA REVIEW last, at his word.

## Never re-propose without his word

`docs/engineering/closed_questions.md` is the whole list: read its head before proposing. The few that come up most: a chrome painted by the app again; a new departure of the chrome's behavior, or a custom component to reach the spec (the hover layer is the one exception); a face, an icon set or a hand-set color of the app's own; automated tests; a split frame rate; any snap, a stepped zoom or pan; a state line, a standing notice, a button floating over the canvas; a horizontal line on the canvas; a hardware keyboard or mouse; a recovery copy or a backstop for adversarial use; an Astra round.

## Source Map (what the rules above do not name; the full map closes `design_as_it_stands.md`)

| Topic | Where |
|---|---|
| The Java half, one class a surface | `apk/java/com/warptempo/gui/` (`*Surface.java`, `UiHub.java`, `UiKeys.java`), `apk/res/` |
| Authored positions, tempo cents, sidecar grammar, load walls | `src/parser/frame_format.h`, `value_format.h`, `warpmarkers_parse.h`, `marker_store_validate.h` |
| Resolver, trim store and sweep, undo | `resolve_warp_markers_for_render`; `TrimState` (app_state.h), input_trim.cpp's head; `undo.{h,cpp}` |
| Zoom, viewport, cameras, landings | `viewport.{h,cpp}`, `ViewportLattice`, `painter_quantized_spp`, `AppState::camera_hold` |
| Selection, marker click and drag, value drag | `selection.{h,cpp}`, `marker_drag.cpp`, `value_drag.cpp`, `warp_frame_map_view.h` |
| Chords, timing; save; projects | `gui_input.h`, `input_key_dispatch.cpp`; `save_ops.{h,cpp}`; `project_model.h`'s head, `gui_main` |
| Render pipeline: compilation, lead-in, trim, dispatch, reuse | `src/parser/phase_reset_frame_map_build.h`, `plan_trim` (`src/prepost/trimmer.cpp`), `target_render.{h,cpp}`, `input_render_dispatch.cpp`, `render_fingerprint` (render_cache.h) |
| Playback, the A/B audition, the keep-alive | `playback.h`, `playback_common.{h,cpp}`, `playback_lifecycle.{h,cpp}`, `playback_aaudio.cpp`'s head, `ab_audition.h` |
| GitHub: history view, diff, checkpoint, pull | `run_publish_chord`, `history_diff.{h,cpp}`, `git_repo.h`, `history_commit_worker.h`, `history_prefetch.h` |
| The platform, the loop, the GPU canvas, the APK | `platform.h`, `platform_android.{h,cpp}`, `gl_canvas.{h,cpp}`, `canvas_sink.h`, `apk/` (`build_apk.sh`, `package_java.sh`), `deps/`; `android_notes.md`, `gpu_canvas_2026_10.md`, `gui_perf_campaign_2026_10.md` |
| Tempo, the home-view binding, propagate paste | `active_column_authoring_allowed`, `warp_tempo_step_move`, `phase_reset_propagate.h`, `propagate_blocks.h` |
