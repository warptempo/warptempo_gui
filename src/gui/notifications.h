#pragma once

// THE NOTIFICATION CARDS (architect design 2026-08-29; THIS HEADER IS THE
// RULING WHOLE — the split, the two classes, the inventory of what is and is
// not notified, and the words on a card; "card" is this side's word for a
// notice). The product's surface for EVENTS: something happened that
// answers an act, or that the user was not watching — and ONE STATE
// NOTIFIED AS IT ARRIVES, the struck warp markers' (THE STRUCK CARD below),
// and ONE STATE ACKNOWLEDGED, a failing GitHub status (THE GITHUB CARD
// below).
// ONE STYLE A CLASS (architect 2026-11-30: "we shoud ahve one style only ...
// if we use snackbar for normal errors, larger ones shoudl become modals
// that require ackenledgement"; the port to real Material 3 components,
// architect 2026-11-29: "Whatever is stock, whatever is normal"): this side
// keeps the stack — newest first, every card with its id, class and words —
// and publishes it whole (the NOTICES section, ui_snapshot.cpp's
// write_notices); the chrome shows a NORMAL card as the stock snackbar, the
// newest one showing, and every CRITICAL card in ONE Material alert dialog
// with one acknowledging button, the platform's OK (NoticeSurface.java).
// NOTHING OF A CARD IS PAINTED HERE AND NO PRESS IN THE CANVAS REACHES ONE:
// a card is dismissed by its own Material view, which sends CardDismiss
// (GuiInputHandler::on_ui_command), the one road to dismiss(). NOTHING
// PREVENTS THE APP'S USE beyond the acknowledgement.
//
// THE SPLIT, STATE AND EVENTS (2026-08-29), which decides the surface: STATE
// is what is true right now, replaced as it changes, never timed out and
// never cleared by a key press — A COMMANDED RENDER'S PROGRESS IS THE
// PROGRESS PAGE'S, a single render's as a batch's (2026-10-14; every render
// he commands, architect 2026-12-08: "Rendering...", the bar and "X of Y"
// from the press to the run's terminal, AppState::BatchProgress, published
// in the MODAL section, ui_snapshot.cpp's write_modal), and NO STANDING LINE
// IS PUBLISHED (architect 2026-11-29: "Selection count, gone. The process
// line, gone. The history walk, none of that stuff is really that
// important."; ui_snapshot.h), so a preview's
// "Updating..." and the `h` walk's line are shown nowhere; an
// EVENT is an act answered with a sentence, or a background act that
// finished badly — a CARD. The state surface has NO TIMEOUTS because nothing
// in it is a claim about a past moment, so nothing there can go stale, and
// NO CARD RETIRES INTO IT (architect 2026-11-19: "No, I decline both of
// those").
//
// THE STRICTNESS RULING (architect 2026-08-30: "go very verbose — a card for
// every refusal / no-op that is silent today") and THE DELIBERATE-PRESS RULE
// beside it: every consumed no-op cards its sentence unless a ruled silence
// below covers it, and a deliberate press whose result nothing paints says
// its failure. ONE CARD PER PRESS: where a refusal is asked twice on one road
// the OUTERMOST site that has the reason raises it and the inner one stays a
// silent belt. The ops do not know about cards: the authoring cluster
// composes its sentence and RETURNS it (GuiOpRefusal, warpmarkers_ops.h) for
// the dispatch arm to raise. A card's sentence has ONE composer and, where
// the site printed one, TWO READERS — its stderr line (which keeps any
// offending text, and alone carries full paths) and the card (which never
// carries the `warptempo_gui: ` prefix).
//
// NORMAL — leaves on its own kNotificationMs after its push (gui_input.h),
// at its dismissal, or at a BUMP.
// THE INVENTORY, by family and owner (each
// family's sentences are literals at their raisers; re-grep `notify(` before
// restating a count):
//   * THE GATES' OWN CARDS, the refused press answered by the state that
//     refused it, each asked only for a chord the product BINDS IN THE
//     STANDING MODE (chord_is_bound, gui_input.h): kKeysDuringDrag
//     (input_handler.cpp: the car's two roads, a head unit's press that lands
//     while a pointer gesture holds the glass — no key can, the touch window
//     having one owner, architect 2026-10-30), read_only_act_card below
//     (the read-only lock, its one producer the car's undo / redo road
//     on a locked tab — the roster's refused chords wear the grey) and
//     kIterationLockCard (the iteration lock, reached by the lit walk keys'
//     holds, the two marches Ctrl+Tab and Ctrl+Shift+Tab, architect
//     2026-11-24, and the car); the lock's own composer
//     authoring_lock_card; kIterationLockUndoCard / kIterationLockRedoCard
//     (app_state.h). A BOUND CHORD UNDER ANY MODAL IS
//     SILENT (architect 2026-10-25: "chords are used with the laptop, and
//     I'm not using the laptop for authoring … silence") — the prompt, the
//     progress page and every editor. The
//     `h` view raises no gate card (architect 2026-10-30): every chord its
//     allowlist refuses greys its button, so no refused chord arrives. NONE
//     of them names a key (architect 2026-10-30): the read-only card names
//     the ACT, by the roster's own word for it. A GATE'S MEMBERSHIP IS THE CHORD'S ALONE
//     (architect 2026-09-01: "look for instances where it lies by saying it's
//     not allowed when, in fact, it's only contextually not allowed") — a
//     chord the state owns is admitted and its ACT answers the contextual
//     refusal with the true reason. A card naming the act refused says what
//     happened, never what to press instead — it is not a gesture hint. (A
//     card, a label or a hover name never names a key (architect 2026-10-30,
//     redesign_button_tooltip's head, app_state.h).)
//   * THE VERBS' OWN REFUSALS, naming a subject or a column, never a chord
//     and never an audio view an act belongs to (both columns author in both,
//     architect 2026-12-24): the crossing's (Shift+S's "Already in phase
//     reset view",
//     2026-11-10); the warp drop's occupied place (kMarkerDropOccupiedCard
//     below, 2026-11-11); the
//     subject refusals ("Select a marker to …", "Select a warp marker to …");
//     the column ("Phase resets carry no tempo to inherit"); the value facts
//     (the GROUP step's "One of the selected markers cannot take this tempo
//     change", and "A label reference has no tempo of its own", the
//     singleton step's and the target-view nudge's for its governor); the
//     clipboard chords'
//     (kSelectOneRun and its siblings, input_key_dispatch.cpp); the value
//     pair's (payload_eligibility — Ctrl+Shift+J and Ctrl+J); undo and redo's
//     ("There is nothing to undo" / "…redo", "That step belongs to the other
//     tab, which is read-only"); the `h` view's
//     kHistoryViewMovesNoMarkersCard; the off-edge pair below; the BPM
//     opener's EIGHT-arm gate (Ctrl+B; bpm_sweep_plan's eight refusals), one
//     card per press carrying the first failure (the ninth guard,
//     enter_bpm_mode's own bail, is unreachable and silent).
//   * THE MODES: kCheckpointPublishing (below — bare `h`, the publish
//     chord, the save owner, the picker, Revert); "History
//     is unavailable[: <reason>]" (the press that asks for git where the
//     remote walk could not bootstrap — bare `g` at set_history_delta and
//     the main page's publish chord, SAVE's long press, at
//     run_publish_chord — plus the failed-scan arrival; the entry opens on
//     the local walk and raises none); playback's kPlaybackDeviceUnavailableCard
//     (playback_lifecycle.h — the one launch body, the two pre-launch gates
//     and the A/B audition's own tick) and the audition's "One of the two
//     tabs has nothing to play from here"; the marches' "Tab B has no next
//     marker" / "Tab A has no previous marker" (GuiInputHandler::
//     refuse_march, architect 2026-11-24: on the main page a march runs only
//     where both tabs have a stop that way, and names the tab that has none;
//     the `h` view runs no march and its holds raise nothing);
//     the render player's (GuiRenderPlayer::
//     status and its load act's `refuse`, render_player.cpp /
//     input_key_dispatch.cpp: "Nothing to play: no renders" — neither of
//     the player's two lists, `tmp/` and the archive, holding one (architect
//     2026-12-08) — which stays though its key greys where it would answer
//     (architect 2026-12-07): the grey reads a remembered bit
//     (AppState::RenderPlayer::renders_to_play), and a render removed from
//     outside the app while it runs is seen by the opener's own walk, as a
//     batch folder removed there is by the Play Renders key's hold's walk
//     (raise_batch_folders_delete, its card below) —
//     "A folder carries no recipe to load in place", the decode's rate /
//     channel, empty and no-device sentences
//     and the frozen reader's own words, "There is no folder to delete" /
//     "There is no render to delete" (the latter in a folder's render list
//     and the archive's; the former also the Play Renders key's hold's over
//     a stale face, architect 2026-12-18, raise_batch_folders_delete),
//     the row keys' taps with no row lit, "No render is selected" / "No
//     folder is selected" (Delete, and Load in place's stale face), and
//     every `Load in place refused: …`); the trim presets list's Render tap
//     with no row lit, "No preset is selected" (architect 2026-11-27,
//     trim_presets_button_enabled; Delete's stale face too, beside its
//     "There is no preset to delete"); the `h` view's `'` and revert
//     refusals (`Load in place refused: …`, `Revert Selection refused: …`,
//     the duplicate-label grammar's `Revert Selection refused: label '<l>'
//     is already defined at another marker`); the Open project picker's
//     three refusals and Revert's three, the same words for the same
//     reasons; the projects page's Delete on the open project's row, its
//     kCheckpointPublishing at the press (architect 2026-12-08;
//     GuiInputHandler::projects_delete) — its answer cards nothing where no
//     other listed project passes the open's tests, the app then standing
//     with no project (architect 2026-12-09; confirm_project_delete,
//     no_project_at_rest, app_state.h); its Rename on the open project's
//     row, the same kCheckpointPublishing at the press (architect 2026-12-09;
//     GuiInputHandler::projects_rename).
//   * THE RENDER ROAD: "Target render failed" (a cancelled preview says
//     nothing); the archival road's "Render failed: <reason>" (GuiFailure's
//     display clause through lowercase_initial) and a sweep's "Rendered N of
//     M" when it produced fewer cells than it counted and was not cancelled
//     (a failed CELL raises nothing of its own — one sweep, one answer);
//     kTrimFallbackCard below; the render chords' refusals, the sweep's
//     alone ("A marker's iteration bracket runs
//     backwards", "No iteration ranges are authored", the sweep's two verdict
//     cards at iteration_sweep_plan, app_state.h) and
//     render_folder_creation_failure (renders_dir.h). THE TWO SWEEPS ARE NOT
//     CARDED FOR THE TRIM FALLBACK, a recorded asymmetry: a cell rewrites the
//     warp markers, so the live verdict is an assertion about maps it cannot
//     see, and a per-cell verdict would be up to 391 cards for one act.
//   * THE WRITES WHOSE RESULT NOTHING PAINTS: the save's failures at the one
//     save owner (GuiSaveOps::save — its three write arms, the numeric-locale
//     refusal and kCheckpointPublishing, every Ctrl+S road inheriting them);
//     the device config's write failure (write_device_config, device_config.h)
//     and kProjectsPathAppliesCard below on a successful persist.
//   * EVERY REFUSED FIELD'S REASON (2026-08-30): the flag-editor cluster's
//     "Edit rejected: …", "Range bound rejected: …", and the BPM form's
//     "BPM edit rejected: …" — its line's three (the row's name, the beats
//     grammar, the low / high grammar: commit_bpm_field) and RENDER's two
//     bracket walls (bpm_sweep_bracket_admits), flag_editor.cpp; the settings editor's
//     one "Settings edit rejected: …" composer (settings_editor.cpp:
//     apply_device_setting's); the text editor's two
//     capacity refusals (kPasteTooLongCard at the EDIT key's hold,
//     GuiFlagEditor::paste_payload_onto_selection, and kFieldFullCard at the
//     Material field's door, GuiInputHandler::on_ui_command — the settings
//     editor's prefill staying silent, that text being the
//     product's). The card drops the offending text, which stands on screen
//     in the refused field as it was (architect 2026-11-27). A REFUSED
//     COMMIT OF AN EDITOR (a marker's flag or iteration bound, a settings
//     value, a trim preset's name with its "Preset name rejected: …", a BPM
//     form field, a dropped file's new project's name with its "Project
//     name rejected: …" (GuiInputHandler::commit_drop_name, architect
//     2026-12-08), and a project's new name on the projects page with the
//     same words, a taken name's "a project named '<name>' exists" among
//     them (GuiInputHandler::commit_project_rename, architect 2026-12-09):
//     every editor the one-field dialog, architect 2026-12-03)
//     IS NO TIMED NOTICE: its sentence stands on the field's own error line,
//     Material's text field error (architect 2026-12-01: "we follow the spec
//     unless there's a reason to discuss it"), the road decided at the one
//     door every commit passes (GuiInputHandler::on_ui_command's editor arm,
//     through hold_normal_cards below).
//   * THE PROPAGATE REPORTS: the phase-reset pastes' "Stopped at …",
//     kNothingMatched (propagate_blocks.h, two readers) and the two
//     "nothing changed" sentences (architect 2026-11-18, "E. Agree."):
//     kPhaseResetStateAlreadyMatches, PASTE's hold that compared resets and
//     flipped none, and kPhaseResetsAlreadyMatch, the tap's byte-equal paste
//     whose blocks held resets (its wording the planner's, pending his
//     word) — blocks that held no reset on either side say nothing; a paste
//     that wrote no
//     block skips the switch to target view,
//     the card being the whole answer, while a paste that paired blocks
//     lands even byte-equal.
//   * A DROPPED SCORE ADDED (architect 2026-12-08; GuiInputHandler::
//     finish_drop_copy): "Score added to '<name>'", the project's name
//     raw and single-quoted — a success that cards, the project being, as
//     often as not, one that is not open, whose score nothing on screen
//     shows.
//   * THE PHASE-RESET COPY, the other class of success that cards (its
//     clipboard is the process's own, which nothing paints):
//     "Copied the selected markers' phase resets" (bare P); and the phase
//     copy that captured nothing, "No labeled, enabled markers are
//     selected, so nothing was copied". THE RESOLVED VALUE'S COPY
//     (Ctrl+Shift+J) raises no card: it writes the system clipboard, whose
//     own confirmation answers it (architect 2026-11-30, stock;
//     copy_focused_marker_value), and no write there refuses
//     (platform_android.h's clipboard_set_text). AN EDITOR'S OWN COPY AND
//     PASTE are the Material field's, the system's text actions, and card
//     nothing here.
//   * THE GITHUB CARDS (2026-09-27), the publish chord, Ctrl+Shift+S, in
//     either view (SAVE's long press on the main page, Save and Commit; the
//     `h` view's Save key, Force Save and Commit) forking on the status
//     (run_publish_chord), each the KEY'S — in the `h` view the Save face
//     greys on the same status, so there these answer a status that moved
//     since the published frame, while on the main page the face says
//     nothing of GitHub: "GitHub is still being checked", "GitHub
//     refused this device", "This device and GitHub have both moved" (stderr
//     names the fix), "GitHub has not been checked"; the pull's synchronous
//     refusals "Pull refused: this device has moved", "Pull refused:
//     GitHub's checkpoint of this piece would not load" and "Pull failed:
//     nothing was changed"; and the checkpoint's clean ending, "Nothing to
//     commit" (architect 2026-11-17: the worker found the sidecars
//     clean and nothing owed, on_history_checkpoint_complete); and under
//     the status that could not be checked "GitHub could not be checked"
//     (architect 2026-11-27). UNDER `offline` THE KEY ASKS GITHUB AGAIN
//     (architect 2026-09-28) and cards nothing in the view, where Save's
//     face greys while the check runs and then wears the answer, and
//     "Asking GitHub again" on the main page, whose Save key says nothing
//     of GitHub.
//     The GitHub CHECK raises no card of its own — its failing readings
//     print one stderr line each — and its failing answer is THE GITHUB
//     CARD below, a state acknowledged.
//
// CRITICAL (ACKNOWLEDGED) — never TIMED OUT and never BUMPED (architect
// 2026-08-30: "critical cards keep standing"): no clock, and a later success
// clears nothing. THE CHROME SHOWS IT AS A MATERIAL ALERT DIALOG TO BE
// ACKNOWLEDGED (architect 2026-11-30, "29 agree"; NoticeSurface's class
// comment): the sentence the message, no title, one button, the platform's
// OK; every critical card standing at once in the one dialog, a sentence a
// line, newest first. Down only by its ACKNOWLEDGEMENT — the dialog's OK,
// or Back or a tap outside, each sending every shown card's CardDismiss —
// THE ONE EXCEPTION the GitHub card below, which also clears by itself, its
// dialog closing with the model. THE PRODUCERS, and nothing else (re-greped
// 2026-11-30): the three checkpoint failures ("Checkpoint failed: nothing
// was committed", "Checkpoint failed: files written but not committed",
// "Checkpoint committed but not pushed") and the three pre-commit refusals
// ("Checkpoint refused: GitHub has newer checkpoints" / "… cannot be
// reached" / "… refused this device"), all at the checkpoint completion
// (input_key_dispatch.cpp), critical because the act is asynchronous; the
// pull's one partial failure, "Pull failed: the files were updated but the
// branch did not move" (execute_history_pull — the clone left for the user
// to finish by hand); the render player's "Could not delete '<folder>':
// <system words>" (GuiRenderPlayer::remove_batch_folders, one card per
// folder, since files may be half gone in each and the card is what names
// it: under the standing player its listing shows what is left, and over
// the main page, the Play Renders key's hold's Delete answered with the
// player down, nothing else names a folder the removal left standing,
// architect 2026-12-18) and its render's
// "Could not delete '<render>': <system words>" (one card for the render; a
// final render in the archive's list named by its file's name, architect
// 2026-12-08, GuiRenderPlayer::delete_archived_render);
// THE RENDER PLAYER'S SHARE THAT COULD NOT BE MADE (architect 2026-12-08;
// GuiRenderPlayer::share): "The render could not be shared", the cause on
// logcat where MainActivity.shareFile prints it, the full path on stderr,
// critical as the dropped file that would not open is, its cause lying in
// the platform's half and nothing of it standing here to show;
// THE DROP'S TWO (architect 2026-12-08; GuiInputHandler::finish_drop_copy):
// a copy that failed, "The file could not be copied" (the system's words on
// stderr), and a copied file the load's own arms refuse, in the dry run's
// own sentence ("Source open failed: <the probe's words>", "Sample rate N
// is below the 44100 floor", "The source is not stereo (N channels)";
// offered_source_dry_run), each critical because the act it answers ran
// on a worker under the progress page and nothing of it stays to show;
// A DROPPED FILE THAT WOULD NOT OPEN (architect 2026-12-08, "4, agree";
// GuiInputHandler::tick_file_drop), either kind's: "The file could not be
// opened", the cause on logcat where MainActivity.takeOffer prints it,
// critical as the drop's other failures are, the offer having been made in
// another app and nothing of it standing here to show;
// A DROPPED SCORE'S THREE (architect 2026-12-08; the same body), for the
// same reason: "Not a score zip" for every refusal of the zip's strict read
// (score_zip.h's head), "The score zip is damaged" for an entry whose bytes
// miss the directory's CRC-32, and "The score could not be added" for the
// IO class of either pass (the reader's or the system's words on stderr);
// THE PROJECTS PAGE'S DELETE'S (architect 2026-12-08): a project's folder
// whose removal failed, "Could not delete '<name>'" (the system's words on
// stderr; GuiInputHandler::confirm_project_delete for a project not open,
// and for the open one the loop between the sessions, carried into the
// next session's open, run_project's `carried_failure`), critical because
// part of the folder may be gone and the listing is all that says what is
// left; THE PROJECTS PAGE'S RENAME'S (architect 2026-12-09): the open
// project's folder whose rename between the sessions failed, "Could not
// rename '<old name>'" (the system's words on stderr; gui_main's loop,
// carried into the next session's open, which opens the piece under its old
// name), critical because the act it answers was asked in a session that is
// gone (a project not open is renamed in the session, its failure the
// editor's refusal); and THE GITHUB CARD below.
//
// THE STRUCK CARD, A STATE NOTIFIED AS IT ARRIVES (architect 2026-11-30,
// "29 agree": "a snackbar when a strike appears or its count changes; the
// struck labels on the marker lane are the standing sign"; its words
// architect 2026-11-19): A NORMAL CARD raised when the count of the open
// piece's warp markers STRUCK BY COINCIDENCE moves to a non-zero count — a
// member of a coincident run, the parser's verdict (warp_coincident_members,
// read through warp_red_flag_set_cached's `collapsed`,
// warp_frame_map_view.h; disabled rows counted). The label-reference strikes
// (`red`'s other members) are no coincidence and raise nothing. What stands
// while a marker is struck is the lane's own struck look, never a card.
// THE STRUCK CARD SAYS WHERE (architect 2026-11-19: "The red
// coincide card should say where the coincident markers are"; put back as
// "'… coincide at <time>', up to three places, then 'and N more'": "Number
// six. Agree."). ITS WORDS, one clause, no key named, no period (the cards'
// style):
//     "2 warp markers coincide at 00:12.345"
//     "4 warp markers coincide at 00:12.345 and 01:23.456"
//     "6 warp markers coincide at 00:12.345, 01:23.456 and 02:05.000"
//     "10 warp markers coincide at 00:12.345, 01:23.456, 02:05.000 and 2 more"
//   * THE COUNT: the members' count (a run has two or more, so it is 2 or
//     more and the plural always holds);
//   * THE PLACES: ONE A COINCIDENT RUN, the run's FIRST member's frame, in
//     the music's order (warp_red_flag_set_cached's coincident_run_firsts,
//     grouped in the verdict's own pass by the classifier's own pair test,
//     so a run here is the parser's run); the first three named, ", "
//     between them and " and " before the last; past three, " and K more",
//     K the runs not named;
//   * EACH PLACE AS THE VIEW ON SCREEN READS IT AT THE RAISE, BARE
//     (format_active_domain_time, phase_reset_propagate.h — the one body the
//     propagate family's labeled register is built on): in source view the
//     source time, in target view the frame's image under the live target
//     map; MM:SS.mmm at the nearest millisecond, the register's own spelling
//     (format_timestamp). No " source time" / " target time" tail: the card
//     follows the view, and the ruler beside it says which (the bare place
//     and its spelling architect 2026-11-20: "agreed").
//     Two runs' first members stand at least one millisecond_frames
//     apart in source frames — 44 frames at 44.1 kHz, 0.998 ms, 48 at 48
//     kHz, exactly one — so two places CAN spell alike at the millisecond:
//     two first members that close can round into one millisecond (the
//     bin's width at 44.1 kHz, a tie rounded to even at 48), and in target
//     view a fast tempo can pack two runs' images into one. Each is what the
//     view's time reads there at that precision, and it stands.
// ITS ONE DERIVATION is GuiNotifications::sync_struck_card, on the run
// loop's tick (main.cpp, beside the cards' clock), from the warp store as it
// stands, ON ONE KEY — everything the count reads: the warp store's
// generation (the members, the runs) and the loaded audio's rate and length
// (the coincidence's millisecond). NOT THE VIEW OR THE TEMPO SCALE (they
// move the places' reading and never the count, and a timed card is never
// re-worded), NOT THE TAB (both tabs share the store) and NOT THE TRIM. A
// tick whose key has not moved answers with three compares:
//   * RAISED WHEN THE COUNT LEAVES ZERO — after an edit, any change of the
//     authored warp markers (a drop, a drag at its release, a nudge, a
//     paste, an undo or redo, a load in place or a revert), and at the
//     project's open with a struck piece, the loaded piece's first look
//     counting from zero — AND WHEN THE COUNT CHANGES WHILE NON-ZERO, each a
//     new card in the stack's way (EVERY PRESS STACKS ITS DUPLICATE, below);
//   * NOTHING for a view flip or a map change (the places would read
//     otherwise, the count does not), for a store bump that moved no marker,
//     or when the count returns to zero. Nothing of it stands and nothing is
//     tapped away: it leaves as every normal card does.
// It follows THE PIECE, not a tab: both tabs read the one warp store. THE
// HISTORY VIEW authors nothing and leaves the live store as it stands; the
// diff's own struck items are a commit's, not the piece's, and raise
// nothing.
//
// THE GITHUB CARD, A FAILING STATUS ACKNOWLEDGED (architect 2026-11-27:
// "I prefer that we show a red card permanently where there's any failure.
// Where the key is grayed, I would expect that it's attempting to negotiate
// a commit. And where it's refused to diverge, I would expect a failure as
// well. A red card. So, in other words, the GitHub word would have no need
// at that point"; its style architect 2026-11-30, "29 agree": the same
// dialog as the act's failures, raised where the card was): ONE CRITICAL
// CARD bound to the project's GitHub status (AppState::github_status,
// GuiGitHubStatus, history_diff.h) while it is a FAILING one. ITS WORDS, one
// a status, one clause, no key named (github_card_words, notifications.cpp,
// the one table; a status with no words is no failing one):
//     Refused    "GitHub refused this device"
//     Diverged   "This device and GitHub have both moved"
//     Unreadable "GitHub could not be checked"
//     Ahead      "This device has checkpoints GitHub does not have"
// No card under UpToDate, Checking, Offline (Save wears Check GitHub),
// Behind (Save wears Pull) or Unchecked (no check yet, or no clone: no
// failure of GitHub's). Save's face in the history view and this card are
// the status's whole report; no standing line carries a GitHub word.
//   * RAISED AT TWO EVENTS AND NO OTHER: THE CHECK'S ANSWER
//     (GuiInputHandler::on_github_check_complete) — wherever he is, the main
//     page included, the check running at every project open — and AN
//     ENTRY TO THE HISTORY VIEW whose standing status is failing
//     (GuiInputHandler::open_history_mode_fresh). A raise while the card
//     stands unacknowledged re-words it in place if the words differ and
//     otherwise does nothing; never a second card.
//   * RE-WORDED IN PLACE OR CLEARED BY ITSELF by the tick's sync
//     (GuiNotifications::sync_github_card, main.cpp), which never raises: a
//     standing card follows the status — another failing status re-words it
//     (a checkpoint's own reading, Ahead after a push that did not land),
//     and the moment the status is no longer failing it goes and its dialog
//     with it, unacknowledged (a check dispatched reads Checking; a push that
//     landed reads UpToDate; a pull reads UpToDate).
//   * ACKNOWLEDGED (its CardDismiss) it STAYS AWAY until the next of the two
//     events with a failing status, or the next project's open (a fresh
//     AppState, whose open runs the check).
// AN ACT'S ANSWER RAISES NO STATUS CARD: the checkpoint's own failure cards
// (on_history_checkpoint_complete), the pull's and the publish key's
// (run_publish_chord) are the act's, and stand or time out as their own.
//
// WHAT IS NOT A CARD, by ruling — these and no others:
//   * A BENIGN REFUSAL OF A ONE-DIMENSIONAL COMMAND ALREADY AT ITS STATE
//     (architect 2026-08-31): a refusal cards UNLESS it alters no output and
//     refuses a command that moves ONE THING IN ONE PLACE, where one glance
//     at that place answers whether anything happened — the Home / End jumps
//     (both forms and the `h` view's), the marker walk at an empty store or a
//     wall, the singleton tempo step at its bracket's end, Space with nothing
//     left to play, the history walk's walls and the diff cycle's ends,
//     Reset Trim over a full window, the picker's row on the project already
//     open, the render player's folder-end skips, Backspace at the root and
//     its idle family (no render loaded, seeking before playback), the
//     position nudge at its wall in both columns, the warp column's
//     target-view nudge at its governor's wall, with no governor and with a
//     coincident one, a clean session's plain Ctrl+S
//     (architect 2026-10-05, GuiSaveOps::save_from_key) and its Save and
//     Commit on the main page (architect 2026-11-24, run_publish_chord).
//     THE COUNTER-CLASS IS THE TEST: a command whose effect
//     would have spread across the screen keeps its card even where its
//     button greys, "because they can be subtle and required me to check the
//     whole screen" — undo / redo over an empty stack on a deliberate press,
//     the GROUP tempo step, Shift+S in the P column, the propagate reports.
//     The act is unchanged where its sentence went; each site carries a
//     one-line comment naming this rule, and a reverse is per item.
//   * A BOUND KEY'S REFUSAL WHILE THE PREVIEW UPDATES (architect
//     2026-09-04): the target preview's two gates, Space's play edge and the
//     waveform scrub's launch, silent with the Play key greyed (its KEYS
//     face); the `Updating...` process line this ruling stood beside is
//     published nowhere (NO STANDING LINE, ui_snapshot.h). It is the ONE
//     RECORDED EXCEPTION to the deduction below: a silent press in target
//     view while the preview updates is this refusal, not an unbound chord.
//   * A SUCCESS WHOSE RESULT IS ON SCREEN (architect 2026-08-31): a success
//     cards only where nothing shows (the clipboard writes above) or where
//     what shows would MISLEAD (kTrimFallbackCard) — and in the second case
//     the misleading thing is fixed where it can be. So: a render's
//     completion ("that would get annoying") and a cancelled one — a
//     complete BATCH's answer is the render player opening on its folder,
//     a single render's success and a cancelled render's the progress page
//     closing (2026-10-14; the single render's, architect 2026-12-21: only
//     a batch opens the player); THE SAVE,
//     the dirty mark going out being its answer (architect 2026-08-30: "the
//     disc writes — there is something that paints"), the Save button
//     greying and its dot going out (plain_save_actionable,
//     save_badge_shown); a clean
//     propagate walk that changed the store, its landing selecting what
//     changed (a clean paste that changed nothing cards, above); a
//     landed checkpoint or pull; and the crossed-trim reset
//     (auto_clear_crossed_trim — the scrim sliding off to the walls in
//     target view is the
//     cue, and a full window changes no output).
//   * A CHORD THIS PRODUCT BINDS NOWHERE IN THE STANDING MODE, wherever it is
//     pressed and whatever swallowed it (architect 2026-08-30, THE DEDUCTION
//     RULE: "bound keys either show an effect or a card, so an unbound key is
//     identified by its silence"); the `h` view's seven shapes are bound only
//     while the view stands (2026-09-01), the render player's and the picker's
//     keys only inside their routers. THE UNBOUND POINTER PRESS goes with it: a
//     modified press the waveform or the top strip binds nothing for says
//     nothing.
//   * THE POINTER'S REFUSALS ON THE FLAGS' STRIP, because a gesture that
//     never begins is its own answer (2026-12-24: both of target view's
//     warp-column gestures act now, the flag's sideways drag as the tempo
//     drag and the empty strip's double tap as the drop): THE TEMPO DRAG'S
//     REFUSALS OF A GOVERNOR (none before the flag, a label reference, a
//     coincident member, a locked tab: tempo_governor_of, app_state.h), THE
//     DOUBLE-TAP DROP'S LOCK ARM, and THE FLAG'S DOUBLE-TAP OPEN'S REFUSALS.
//     Past its lock arm THE DOUBLE-TAP DROP IS THE KEY'S DROP and raises
//     the drop's own cards, the occupied place and the painted edge
//     (create_marker_at_empty_lane). The tempo drag's key, the target-view
//     nudge, greys on the same governor and cards the label reference alone.
//   * A GREYED KEY'S TAP: the grey IS the message; the grey is the
//     PUBLISHED grey (the tap's gate, ui_snapshot_key_published_live), so a
//     key published live whose act refuses by the time its tap lands
//     dispatches and is answered as its act is. A hover name states no
//     reason (2026-09-12: "cards for card-like info; tooltips for tooltips
//     only; disabled — or the lamp off — IS the message").
//   * THE TARGET-VIEW ENTRY GATE — one stderr line with the builder's words
//     (validate_target_view_entry): its refusals are unreachable from
//     program-written input, and a builder / resolver disagreement would
//     surface as "Target render failed".
//   * THE NO-PRODUCER BELTS, where an error arm would exist without a
//     producer (the type rule): the two drops' past-EOF walls, the
//     position nudge's leading state guards, and enter_bpm_mode's five-bail
//     recheck.
//   * The loader's fatal exits (the adversarial class: stderr and exit 1);
//     every QUESTION (the prompts and the dialog editors); the peaks-cache
//     rebuild lines (audio.cpp, stderr — they self-heal); the `h` entry's
//     fallback onto the local walk (its stderr line; the press that asks for
//     git is what cards); and what is TRUE NOW (the struck warp markers and
//     a failing GitHub status the two states that card, above, the first
//     as its count moves, the second to be acknowledged).
//
// THE PRODUCT'S TEXT RULES, STATED ONCE AND HERE (architect 2026-08-01;
// settled 2026-09-03: kdenlive's two-class rule, taken whole — universal
// rules, an exception in user-facing text being the sign that the thing
// carrying it is poorly designed). Every other site states its own class
// and points here.
//
//   * A CONTROL'S NAME IS TITLE CASE — a WORD button ("Copy to
//     Clipboard") and A HOVER NAME THAT NAMES A GLYPH KEY'S
//     ACT ("Drop Marker", "Go to Start", "Toggle Grid Iterations").
//     The evidence is kdenlive's own: the Title Case hover on an icon button
//     IS the QAction's name echoed back by Qt, while every tooltip kdenlive
//     writes by hand is a sentence. A LAMP'S "Toggle <Mode>" IS A NAME
//     under this — Qt names a checkable action the same way ("Show Audio
//     Thumbnails") — the lamp FACE, never the words, carrying the state.
//   * A DESCRIPTION IS SENTENCE CASE — a label, a field prefix, the SECOND
//     modifier line of a hover name (a sentence-case clause with no terminal
//     period, a caption: "Hold for A/B audition"; architect 2026-10-31),
//     a card, a prompt (a question), and a page's row labels and prose.
//     A HOVER NAME'S FIRST LINE IS NEVER IN THIS CLASS (architect
//     2026-09-12): a hover name is the act's NAME, never a state or a reason
//     — the grey is the message and the reason is the key's card — so the
//     only sentence-case text a hover name carries is its second line.
//   * SO ONE ACT SPLITS BY SURFACE, and that is the rule doing its work rather
//     than a carve-out: a CARD naming an act stays a sentence because a card
//     is a description ("BPM iterations work on warp markers"), while the
//     HOVER NAME naming the same act is that control's name ("Render Grid
//     Iterations"), which is also the key's own
//     ("BPM Iterations"). No reader compares any of these as strings, so
//     each surface is free to spell its own class.
//   * TITLE CASE SPELLING: principal words capitalized; articles,
//     conjunctions and prepositions of three letters or fewer lowercase unless
//     they lead ("Copy to Clipboard", "Load in Place", "Force Save and Commit", "Up
//     a Folder", "Toggle Add to Selection"); a hyphenated compound capitalizes
//     both halves ("Toggle Read-Only"); a single word is the same string
//     in either class and settles nothing.
//   * NO CARD, LABEL OR HOVER NAME NAMES A KEY (architect 2026-10-30; the
//     hover name's rule at redesign_button_tooltip's head, app_state.h): a
//     hover name names the act and, on its second line, the glass gesture
//     that reaches a twin ("Hold to …"); the second line's wording has its
//     rule at redesign_button_tooltip's head (app_state.h). A button's
//     word is a plain word, no letter underlined and never a bracket
//     (architect 2026-10-30: an access key has no producer).
//   * ACRONYMS KEEP THEIR CAPS wherever they fall, in either case ("BPM
//     iterations work on warp markers", "GUI Scale", "URL").
//   * DATA IS VERBATIM: user-authored marker labels, titles and filenames,
//     literal settings and config KEY names shown as keys (`projects_path`),
//     and the routing/category tokens that are data rather than prose.
//   * AN APPENDED REASON IS LOWERCASE: "<Act> refused: <reason>" is ONE
//     sentence, so its tail starts no second one. A producer whose string is
//     ever used WHOLE is itself a sentence and capitalizes at that producer;
//     the system's own words (`ec.message()`, `strerror`) arrive capitalized
//     and are the accepted class. The card-side statement is below,
//     and the one seam helper is lowercase_initial.
//
// STDERR / STDOUT PROSE FOLLOWS THE SAME RULES (2026-08-02): ONE set for
// both surfaces.
//
// THE WORDS ON A CARD (the product's text rules are the block above; a card
// is a DESCRIPTION, sentence case):
//   * ONE CLAUSE PER CARD, a statement, not a paragraph: no sentence-final
//     period, no second sentence, no instruction clause after the reason, no
//     number said twice. A PROMPT, by contrast, is always a QUESTION.
//   * NAMES AND PATHS ARE SINGLE-QUOTED ('…'), never backticked — one quoting
//     form across cards, prompts and stderr.
//   * A PATH NAMES THE FILE, never the full path (the basename rule and its
//     two-clause mechanism are GuiFailure's, failure.h).
//   * AN APPENDED REASON IS LOWERCASE (lowercase_initial below); THE SYSTEM'S
//     OWN WORDS (ec.message(), strerror) are appended as they arrive —
//     nothing lowercases libc.
//   * A CARD NEVER NAMES A KEY (architect 2026-10-30): a refused act is named
//     by the roster's own word for it (read_only_act_card below).
//
// ONE PUSH CHOKEPOINT: GuiNotifications::notify. Every producer above calls
// it and nothing else writes a card.
//
// EVERY PRESS STACKS ITS DUPLICATE (architect 2026-09-01): each press pushes
// its OWN card, so a wall hit three times shows three cards — his
// confirmation count, the same fact the roster's grey cannot give him
// because a key's refusal is what he is reading.
//
// THE STACK HOLDS kNotificationCapacity CARDS AND NOTHING QUEUES (architect
// 2026-08-30, "cards bump each other off the screen — newest on top, the
// oldest leaving; critical cards keep standing"). EVERY CARD IS PUBLISHED
// FROM THE MOMENT IT IS PUSHED until it expires, is dismissed or is BUMPED —
// nothing waits in this stack, so a normal card's clock always starts at its
// push (the chrome shows it at its next apply, a stock snackbar after any
// outgoing one), and `notification_visible` is simply "the id is in the
// stack". A push
// past the capacity removes THE OLDEST NORMAL CARD, walking from the back
// and SKIPPING every critical one, which is what "critical cards keep
// standing" means; a stack of criticals alone therefore keeps growing.
//
// THE CLOCK RIDES THE RUN LOOP'S OWN DEADLINE TICK, polled: fire_if_due is
// called at the HEAD of main.cpp's on_tick, above every early return that
// body has — the startup load's, the render player's fork, the loading/blank
// guard and the playing-only guard — because a card is a message about
// something that has already happened, so nothing the tick does below can be
// a precondition for retiring one, while every one of those returns is a mode
// a card can stand over (the render player's own "No audio device to play
// the wav" card) but the loading/blank guard's, which nothing raises a card
// ahead of (the open's hold drops every press until the load, platform.h's
// head). It reads monotonic_ms() — the one clock every software
// deadline in the product is stamped on — and nothing here schedules anything.
//
// THE DISMISSAL IS THE CARD'S OWN VIEW'S (architect 2026-11-29 / 30): the
// stock snackbar keeps no gesture of its own here and leaves at its card's
// expiry, and the critical cards' dialog sends CardDismiss for every card
// it showed at its acknowledgement; the door names the card by the NOTICES
// epoch and its id, and dismiss() asks the live stack whether it still
// stands (a card bumped or expired since the chrome showed it is no longer
// dismissable).
//
// NO DOUBLE SPACE, ANYWHERE THE PRODUCT WRITES TEXT: prompt text and its
// options join with single spaces, and no card, prompt or stderr line carries
// two spaces in a row.

#include "app_state.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

class GuiAudio;

// -- SENTENCES MORE THAN ONE TRANSLATION UNIT RAISES -------------------------
//
// A card's words live at the site that raises them. These two do not, because
// SEVERAL sites raise each and they must not drift: a sentence spelled twice
// is two sentences the moment one of them is edited. Everything else stays a
// literal where it fires (a sentence with ONE producer has nothing to agree
// with), and a family whose several sites share ONE translation unit keeps its
// constant there (kKeysDuringDrag; the two mode routers' catch-all tails were
// a second until their catch-alls went silent with the unbound-keys ruling). A THIRD HOME EXISTS for a sentence that
// belongs beside the VERDICT it spells rather than beside its one raiser: the
// grid-iteration sweep's three cards live at app_state.h next to
// iteration_sweep_plan, the owner whose refusal each of them names, because
// this header includes app_state.h and not the reverse. They are raised from
// one translation unit — the sweep's own dispatch, which raises each at the
// Render key's tap; the key stays lit over a refused sweep for its hold, the
// final render (architect 2026-12-08, the twin rule). The third item below is
// not a sentence at all
// but the one COMPOSER several sites share, lowercase_initial, homed here for
// the same reason.
//
// THE LOCK'S SENTENCE — the read-only tab, said by the sites that KNOW THEIR
// ACT and so need no chord in it: the render player's Load in place, and
// the `h` view's bare `v`, whose admission composes the subject with this
// same lock. (The settings editor's engine-key commit arm, a third, left
// with the piece's four typed keys, architect 2026-12-09.) THE FIRST READS
// IT THROUGH authoring_lock_card BELOW — the
// lock's second reason is grid iterations, and that act refuses under
// both — while the
// `h` view's fork keeps the literal, the view being unreachable under the
// second reason. THE LOCK GATE IS
// NOT A READER: it says "<Act> is not available on a read-only tab" through
// the composer below instead, naming what was pressed, which is what a user
// who just pressed it is looking for. Its predicate is the
// complement of an allowlist and so drops an unbound chord with a bound
// authoring one, which is why that gate asks chord_is_bound first and answers
// the unbound half with silence. The full reasoning is at that gate
// (input_handler.cpp).
inline constexpr const char* kTabReadOnlyCard = "This tab is read-only";

// THE PASTE'S OVER-CAPACITY SENTENCE (architect 2026-08-30, the head's
// refused-field list): the one incoming filter refused a paste that would
// grow the field past its byte cap (text_editor::replace_selection's false).
// ONE READER: the label paste, the EDIT key's hold
// (GuiFlagEditor::paste_payload_onto_selection).
inline constexpr const char* kPasteTooLongCard =
    "The pasted text is too long for this field";

// THE FIELD'S OVER-CAPACITY SENTENCE (architect 2026-08-30): the editor had
// no room for what was put in and left its text as it stood. ONE READER: the
// Material chrome's field handing in a whole text past the cap
// (GuiInputHandler::on_ui_command's editor door): a free-text kind's field
// has no limit of its own, and an ASCII kind's counts characters, not bytes
// (EditorSurface's seatLengthLimit).
inline constexpr const char* kFieldFullCard = "This field is full";

// THE SAME LOCK'S SENTENCE WITH THE ACT IN IT, composed once — "<Act> is
// not available on a read-only tab" (architect 2026-10-30: a card never
// names a key, so the refused press is named by its ACT, the roster's own
// word for it, redesign_button_tooltip's line 1 — "Undo is not available on
// a read-only tab"; the reasoning for naming the press rather than the tab is
// at the gate, input_handler.cpp).
//
// ONE CALLER, the lock's verdict-and-card (authoring_lock_refuses_chord), and
// ONE PRODUCER, the car's undo / redo road on a locked tab — on_key's road
// never meets the sentence, the roster's refused chords greying on the same
// lock — whose subject is the ACTIVE tab's bit (architect 2026-10-13: the
// lamp's exclusion is the active tab's like every other read-only refusal,
// authoring_locked, app_state.h).
//
// THE TAIL IS A CONSTANT IN app_state.h (kReadOnlyActCardSuffix), this header
// including app_state.h and not the reverse.
inline std::string read_only_act_card(std::string_view act) {
    return std::string(act) + kReadOnlyActCardSuffix;
}

// THE ITERATION LOCK'S SENTENCE IS kIterationLockCard AND IT LIVES IN
// app_state.h, beside the sweep's verdict cards: this header includes
// app_state.h and not the reverse, so the literal is reachable where it
// stands. It is the read-only sentence's sibling all the same, and the
// composer below is where the two meet.

// THE ONE COMPOSER THE LOCK'S CARD FORKS AT, and READ-ONLY RANKS FIRST: the
// two locks compose (2026-10-13; authoring_locked, app_state.h — the
// lamp lit on a writable tab, a switch under it onto a locked one), and
// there the active tab's lock is the reason the user can fix where he
// stands, so its sentence is the one said.
// Its reader is ONE of the two
// sites that KNOW THEIR ACT and so need no chord in the sentence — the
// render player's Load in
// place; the other, the `h` view's bare `v`, keeps the bare literal because
// the view cannot stand under a lit lamp at all (its entry refuses with the
// iteration sentence), so a fork there would have one live arm. The keyboard
// gate composes its own, the read-only half of it carrying the spelled
// chord.
inline const char* authoring_lock_card(const AppState& a) {
    return active_view_state(a).read_only ? kTabReadOnlyCard
                                          : kIterationLockCard;
}

// THE CHECKPOINT-PUBLISHING SENTENCE, ONE LITERAL (2026-08-30), homed here
// because the save owner raises it from its own translation unit. ONE FACT, ONE
// WORDING, and its readers are: the SAVE OWNER's in-flight refusal
// (GuiSaveOps::save, save_ops.cpp), which its three roads reach — the Save
// key's tap (Ctrl+S, GuiSaveOps::save_from_key), the checkpoint's prelude
// and the close question's Save answer; bare `h`'s entry refusal
// (which also prints it on stderr); and the Open project picker's open act and
// the Revert act (revert_project); the projects page's Delete on the open
// project's row (projects_delete, architect 2026-12-08), whose answer ends
// the session, and its Rename there (projects_rename, architect
// 2026-12-09), whose commit ends it; and the commit acts' own fork
// (run_publish_chord), the publish chord, reached from the main page's SAVE
// hold (no `h` view stands while one publishes). All of them meet
// AppState::history_checkpoint_in_flight.
// ONE CLAUSE (architect 2026-09-01, the capitalization sweep's sentence
// shape): the sentence is the instruction.
inline constexpr const char* kCheckpointPublishing =
    "Wait for the checkpoint to finish publishing";

// THE PROJECTS PATH COMMIT'S SENTENCE (2026-09-02): a `projects_path=` commit
// from the settings editor rewrites the device config and changes nothing on
// screen — the open project stays open on its absolute paths — while Open
// project and the next launch read the new folder at once (the whole
// account is at GuiSettingsEditor::apply_device_setting,
// settings_editor.cpp). A press whose result nothing paints says where it
// applies; one clause. It is raised only when the config write succeeded
// (2026-09-04): the next launch reads the file, so a failed write makes that
// half of the sentence false, and the write's own failure card is then the
// press's whole answer.
inline constexpr const char* kProjectsPathAppliesCard =
    "Projects path applies at the next Open project and the next launch";

// THE TRIM FALLBACK'S SENTENCE (architect 2026-09-02) — a
// proper sub-window whose TARGET span rounds below one output sample, which
// plan_trim refuses and every orchestrator answers by rendering the FULL,
// untrimmed piece (the window's purpose is at TrimState, app_state.h). The
// scrim goes on showing the hairline window the user drew in target view,
// so the
// screen says "this span" while the audio is the whole movement — the shape
// the strictness ruling's "what shows would mislead" test cards. A MINIMUM
// TRIM SIZE IS REJECTED (2026-08-19, write_trim_from_sweep's record: a floor
// quantized the sweep unpleasantly) — the sweep authors
// exactly the span it draws and the outcome is announced instead.
//
// TWO TRANSLATION UNITS RAISE IT, which is why it is homed here: the preview's
// own dispatch (target_render.cpp, once per FALLBACK-SUBJECT edge — the whole
// record {fell_back, tab, trim begin, trim end} changing INTO a fallback, so a
// distinct tab or a distinct trim pair cards again under a verdict that stays
// true, and a non-fallback dispatch re-stamps fell_back = false so re-entry
// into the same tab and pair cards again; the contract is at
// TrimFallbackSubject, target_render.h) and the two archival commands
// (input_key_dispatch.cpp, once per press). It names
// the OUTCOME rather than either producer, so the one sentence covers both
// plan_trim refusals the verdict carries (only the sub-sample span is
// reachable from a resting store; the crossed pair is the breach mirror).
//
// AND IT IS PRESENT TENSE, because no producer raises it after the fact: the
// two archival commands card AT THE PRESS and the preview at its dispatch,
// both ahead of the synthesis, so "rendering untrimmed" is true at every raise
// while a past tense would assert work that has not run yet.
inline constexpr const char* kTrimFallbackCard =
    "Trim window too small to render; rendering untrimmed";

// THE OFF-EDGE MARKER'S TWO SENTENCES (architect 2026-09-26, strictly as
// painted: a marker may not be authored where its column would not paint).
// One owner decides the refusal, source_frame_off_right_edge
// (warp_frame_map_view.h — a frame in the song's last half-column when the
// song fills the window, whose column no viewport paints at this zoom: a
// marker there shows its flag's left border alone on the last column, no
// stem, and a border is not the marker's column); each act says it in its
// own verb.
// The NUDGE's is raised by the two nudge twins through their reason channel
// (the singleton's only past its Right key's grey, a tap the published
// face let through; a
// group's after its collapse); the
// DROP's by the two at-playhead drop bodies through theirs (bare `s` in
// either column and Shift+S's lead-in drop; the empty lane's double tap,
// through the same bodies, meets it only at the right wall's last half px,
// create_marker_at_empty_lane). "At this
// zoom" is the sentence's truth: zooming in brings the column on screen.
inline constexpr const char* kMarkerNudgeOffEdgeCard =
    "The marker would move past the edge at this zoom";
inline constexpr const char* kMarkerDropOffEdgeCard =
    "The marker would sit past the edge at this zoom";

// THE OCCUPIED PLACE'S SENTENCE (architect 2026-11-11, THE DROP COINCIDENCE
// RULE: "coincident markers are always unintentional"; the test's owner
// warp_marker_in_vicinity_of, warp_frame_map_view.h, over the parser's
// warp_frames_coincide): a warp marker, a disabled one included, already
// coincides with the playhead's frame — the same frame or under one
// millisecond (architect 2026-11-17). ONE RAISER: the W column's drop body
// through its reason channel
// (GuiWarpMarkersOps::drop_copy_previous_at_playhead). THE PHASE-RESET
// COLUMN HAS NO OCCUPIED PLACE (architect 2026-11-17: "let's do
// anything-goes for phase"), so it has no sentence. Where both this and the
// painted edge would refuse a drop, this is the sentence: no zoom frees an
// occupied place. The Drop key greys where neither of its forms would act
// (redesign_button_enabled), so a tap reaches this only while its other
// form is live.
inline constexpr const char* kMarkerDropOccupiedCard =
    "A marker already stands here";

// THE `h` VIEW'S ARROW REFUSAL (architect 2026-09-26), the marker lane's
// sentence in the history view: with a diff flag focused (or selected) bare
// Left / Right would be the live nudge's press, and the view authors nothing,
// so the press refuses on this card, over the mode's own
// focus. ONE RAISER, handle_history_mode_key's Left / Right arm
// (input_key_dispatch.cpp); the Left / Right buttons grey on the same term
// (horizontal_arrow_step_actionable's `h` arm, app_state.h), so a tap never
// reaches it.
inline constexpr const char* kHistoryViewMovesNoMarkersCard =
    "The history view moves no markers";

// AN APPENDED REASON IS LOWERCASE (architect 2026-09-01, the capitalization
// sweep; the rule is stated once in this header's card section, over the one
// statement of the product's text rules at notifications.h's text-rules
// block). A sentence composed as "<Act> refused: <reason>" is ONE sentence, so
// its tail does not start a second one; a producer whose string is ever used
// WHOLE is a sentence in its own right and capitalizes at that producer.
//
// ITS FIRST FAMILY IS THE ONE THAT IS BOTH — the past-EOF wall
// defects (first_past_eof_wall_defect, src/parser/marker_store_validate.cpp),
// which are used WHOLE by the picker's dry-run card and APPENDED by four GUI
// seams: "Revert Selection refused: " (the `h`
// view's revert of the selected diff items), the render entry load's
// own `refuse`, the `h` view's "Load in place refused: " and the loader's
// "Source load aborted: ". The producer is under the parser's
// PERMANENT HARD FREEZE, so the case moves at the APPENDING seams instead of
// at the producer, which is also what keeps the whole-message consumer
// right without a second edit.
//
// SIX CALLERS ACROSS THREE PRODUCER FAMILIES (re-grep `lowercase_initial(`
// before restating it): beside the wall defects' four, the loader's
// sidecar-set refusal (file_loader.cpp, "Source load aborted: " over
// sidecar_set_presence's diagnostic) and the FAILED RENDER'S CARD
// (input_render_dispatch.cpp), which appends `GuiFailure`'s display clause
// after "Render failed: ". Those two families compose their own text and
// take the helper for the same reason, an appended reason is lowercase, and
// for no other.
//
// ONE OWNER, homed here because a card composer is what asks for it and
// notifications.h is the header every one of those seams already sees. ASCII
// ONLY, by construction: it lowers `A`-`Z` and touches nothing else, so a
// reason opening with a digit, a quote or a UTF-8 lead byte passes through
// unchanged (every producer it serves is ASCII prose).
//
// THE TERMINAL'S CASES (architect approval 2026-08-02, the terminal
// capitalization pass — text-only, otherwise byte-identical; stderr / stdout
// prose follows the product's one set of text rules, notifications.h's
// text-rules block): the first prose word after the program-name prefix
// capitalizes (`warptempo_gui:` and any routing tag keep
// their spelling); a new sentence after ". " capitalizes; text
// after ":" or ";" stays lowercase; a message headed by an identifier, key
// name, path or expression keeps that token verbatim and starts
// uncapitalized (`tab_%c`, `projects_repo set:` — the underscore spelling is
// a key, the spaced one prose); the engine's dot-leader progress rows and
// bracketed status tags are STRUCTURED READOUT and unchanged; a feeder string
// printed whole anywhere carries its capital AT ITS DEFINITION, the embedded
// mid-clause capital being the accepted cost, while an embedded-ONLY clause
// vocabulary (the settings and parse rejection reasons, the flag editor's
// clauses) stays lowercase. BPM capitalizes always as an acronym, "iterations"
// never, and every bpm DATA token (the `<N>_bpm` folder tag, `bpm=`, the
// schema key) stays lowercase; flag labels are lowercase by grammar
// (is_valid_label_format).
inline std::string lowercase_initial(std::string_view s) {
    std::string out(s);
    if (!out.empty() && out[0] >= 'A' && out[0] <= 'Z')
        out[0] = static_cast<char>(out[0] - 'A' + 'a');
    return out;
}

// HOW MANY CARDS THE STACK HOLDS, and so what a push bumps past (architect
// 2026-08-30, the bump): 12, a count no stack the architect builds
// reaches. A COUNT, not a length: it does not scale.
inline constexpr int kNotificationCapacity = 12;

// Whether `id` names a card that is IN THE LIVE STACK — which is the same as
// "published", no card waiting unseen (2026-08-30): a push publishes a card
// at once and only an expiry, a dismissal or a bump removes it. The one live
// test dismiss() asks of its argument — the chrome showed a snapshot, and a
// card can expire or be bumped between that snapshot and its dismissal.
bool notification_visible(const AppState& a, uint64_t id);

// -- The operations ---------------------------------------------------------

struct GuiNotifications {
    AppState& app;

    explicit GuiNotifications(AppState& app_) : app(app_) {}

    // THE ONE PUSH. A card goes on TOP and is published at once, its clock
    // started here; then THE BUMP brings the stack back inside
    // kNotificationCapacity by removing the oldest NORMAL card, never a
    // critical one and never the card just pushed (the full argument is at the
    // site). A DUPLICATE STACKS (2026-09-01) — the ruling is at the site and
    // at the head of this file.
    void notify(AppState::NotificationClass cls, std::string text);

    // THE HOLD (architect 2026-12-01, a refused edit on the field's own
    // error line): while `into` is non-null every NORMAL card notify is
    // handed is appended to it, in raise order, instead of being pushed; a
    // critical card is pushed as ever. null ends the hold. Its one holder is
    // the editor door (GuiInputHandler::on_ui_command's editor arm), which
    // holds over every editor's commit and decides each held
    // sentence's road there: the field's error line where the commit was
    // refused, else the stack through notify.
    void hold_normal_cards(std::vector<std::string>* into) { held_ = into; }

    // THE CARD'S DISMISSAL (architect 2026-10-01), the CardDismiss door's
    // (GuiInputHandler::on_ui_command): remove the named card whatever its
    // class, where the live test below still finds it.
    void dismiss(uint64_t id);

    // THE CLOCK, on the run loop's deadline tick: retire every normal card
    // whose life has elapsed.
    void fire_if_due();

    // THE STRUCK CARD'S ONE DERIVATION (the head's THE STRUCK CARD; architect
    // 2026-11-30), on the run loop's tick once a piece is loaded: when THE
    // KEY has moved since the last look (the warp store's generation and the
    // loaded audio's rate and length), the struck count
    // (warp_red_flag_set_cached's `collapsed`) against the last look's, and
    // where it moved to a non-zero count a normal card raised, the runs'
    // places (`coincident_run_firsts`) each spelled by
    // format_active_domain_time. `audio` the loaded piece (the strike's
    // cache key and the places' domain). A tick whose key has not moved asks
    // nothing more than three compares.
    void sync_struck_card(const GuiAudio& audio);

    // THE GITHUB CARD (the head's THE GITHUB CARD; architect 2026-11-27 /
    // 30). RAISE: at the check's answer and at an entry to the history view
    // (their two callers, GuiInputHandler::on_github_check_complete and
    // open_history_mode_fresh) — a failing status raises the card, or
    // re-words one not yet acknowledged in place where the words differ; a
    // status that is not failing does nothing here (the sync takes the card
    // down).
    void raise_github_card();
    // SYNC: on the run loop's tick, never raising — a standing card is
    // re-worded in place to a failing status's words or cleared by itself
    // when the status is no longer failing; with no card standing (never
    // raised, or acknowledged) one id compare.
    void sync_github_card();

private:
    std::vector<std::string>* held_ = nullptr;  // THE HOLD's sink, null with none
    AppState::Notification* find(uint64_t id);
    // THE GITHUB CARD'S TWO STEPS (the one critical card a state takes
    // down): RETIRE card `id` from the stack; RE-WORD a standing card in
    // place where `words` differ — the same card, its id kept, so the
    // chrome re-words its dialog's line in place.
    void retire_state_card(uint64_t id);
    void reword_state_card(AppState::Notification& card, std::string words);
};
