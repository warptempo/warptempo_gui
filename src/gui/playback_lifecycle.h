#pragma once

#include "app_state.h"
#include "audio.h"
#include "notifications.h"
#include "playback.h"
#include "viewport.h"

// Playback-orchestration operations, extracted from main.cpp's inline lambdas.
// Owns the GUI-level wrappers around GuiPlayback's mechanism: the one stop body
// (both stop edges and every gesture stop), the modal-open stop that names it,
// toggle play/stop, the audition launch, the bounded audition the A/B sequence
// plays (its sequencing is GuiAbAudition's, ab_audition.h — this cluster owns
// the one play) and the restrict lamp's toggle — a sticky
// lamp, the device's (architect 2026-11-24: seated from the device key
// `lit_lamps` at every open through this toggle and stored at every edge,
// GuiInputHandler::seat_lit_lamps and main.cpp's refresh_lit_lamps).
// AppState, Viewport and GuiAudio are captured directly.
// GuiPlayback stays a pure mechanism class — these operations live one layer up.
// (No GuiPlatform& member: every damage this cluster emits goes through
// Viewport.)
struct GuiRenderPlayer;

// THE DEAD DEVICE'S SENTENCE, ONE SPELLING AND FOUR SITES (2026-08-30,
// 2026-09-04): the one launch body's own device gate — the BELT,
// which every road that plays passes — and the TWO PRE-LAUNCH GATES that decide
// something before reaching it and so must ask the same question first:
// toggle_playback's target-view
// pre-sum position gate (which would otherwise answer a dead device with the
// POSITION sentence) and GuiAbAudition::start's press-time preflight (which
// would otherwise run `c` and switch tabs before the belt refused). Only one of
// the three fires per press — each returns — so the shared literal is what
// keeps one fact one sentence.
// THE FOURTH SITE IS NOT A PRESS AT ALL and is the one exception to the
// launch-road reading below: GuiAbAudition::fire_if_due, the A/B audition's
// tick, which ends the whole act on device_unavailable and raises this same
// sentence (architect 2026-09-04). It reads rather than reopens, being a tick,
// and it says what the three launch sites say because a device lost mid-act
// and a device that was never there are one fact to the user. It cannot double
// with them: it returns, and the stop body it takes leaves the act Idle, so no
// launch of the act's follows it.
// BESIDE THOSE FOUR: the car's Play
// (car_toggle_playback's play arm, its prologue) and the score viewer's tick
// (a dead device mid-soundtrack pauses, the render player's rule).
// It lives here rather than in notifications.h
// because the fact is this cluster's: the question is GuiPlayback::
// ensure_device_available_for_play's — THE REOPEN AT THE PRESS (architect
// 2026-09-02): each PRESS site (the three launch sites and the car's Play)
// reopens a dead AAudio stream before it asks, and
// cards only when that reopen failed. The
// reads: the THREE TICKS keep device_unavailable — the render player's (a
// dead stream mid-play must pause), the A/B
// audition's (a dead stream mid-act must end the act, the fourth site
// above) and the score viewer's (a dead stream under a playing soundtrack
// pauses it and cards this sentence) — and the
// two PLAY-face predicates (space_launch_would_play,
// ab_audition_preflight_ok) read device_absent, the never-came-up half alone
// — a face is a read, never a reopen, and it must not grey what the press
// would reopen.
inline constexpr const char* kPlaybackDeviceUnavailableCard =
    "Playback is unavailable on this device";

// THE DISPLAY KEEP-ALIVE, A BRIEF WINDOW AFTER A FAST STOP (architect
// 2026-11-13) — THE ONE OWNER OF ITS FACTS AND ITS RULING.
// THE FACTS (measured 2026-11-13, under the 90 Hz pin): the tablet's panel
// (Galaxy Tab S10 FE) drops 90 -> 30 Hz once no layer has presented for
// 250 ms (SurfaceFlinger's idle timer), and the first frames after it land
// at 30 Hz cadence; neither the window's frame-rate vote (adopt_window) nor
// a preferred display mode outranks the timer, and `min_refresh_rate` is a
// System setting no app may write. The architect saw it as a CATCH — the
// scanner's first beat stepping late — only when tapping play and stop
// frantically on a transient: recorded over 127 plays, 14
// late first frames (41..60 ms against a 27 ms median), 13 of them
// 0.34..1.06 s after the previous Stop, 12 of those after a play that ran
// under 0.15 s; calm use never showed one.
// THE FORMS NOT TAKEN: a keep-alive at every vsync cost ~46 % app / ~53 %
// SurfaceFlinger (the panel pinned at 90 Hz); a permanent
// sparse keep-alive (one frame after GuiPlatform::display_keep_alive_ms()
// without a present, about five a second at rest) held 90 Hz but cost about
// 11 % battery.
// THE RULING: the sparse keep-alive, ARMED ONLY BRIEFLY — A STOP LANDING
// WITHIN kDisplayKeepAliveFastStopMs OF ITS PLAY keeps the panel awake for
// kDisplayKeepAliveWindowMs PAST THAT STOP, each such Stop re-arming it;
// calm use never arms it, and the first tap after a rest stays uncovered,
// accepted ("cover a little more than I can physically do ... comfortable
// hitting it as hard and fast as I want"). IT STANDS (architect
// 2026-11-16: "the whole point
// would be that the scanner would be the one thing that gets the special
// treatment. And the keep alives are about the scanner, in particular the AB
// audition and the frantic play press"): the panel kept awake at its working
// rate (90 under Motion smoothness Adaptive, 60 under Standard), the
// scanner's first frames after the Stop land on the beat
// (g_frame_beat, platform_android.cpp), not on the idle 30 Hz panel's late
// first refresh. THE FRAMES IT PRESENTS are the keepers' one cell alone
// (Viewport::invalidate_keep_alive_cell), small frames, one per
// GuiPlatform::display_keep_alive_ms() inside the window (four fifths of
// the idle timer the build states as its default, not necessarily the
// timer in force, 200 ms on this tablet; read_display_keep_alive_ms,
// platform_android.cpp). TWO CONSTEXPRS, NO
// DEVICE KEY ("I'm not going to be able to test this reliably": he
// recompiles with either raised). The arming is GuiPlaybackLifecycle's (the
// stamp at the user's launch entries, the window at the one stop body's
// project arm, display_keep_alive_wanted), the period and the question the
// platform's (GuiPlatform::display_keep_alive_due), the damage main.cpp's
// tick head. The A/B audition's own rest keep-alive (main.cpp's "A REST
// KEEPS THE PAINT CLOCK RUNNING") is another road, standing under the same
// ruling.
// THE THIRD ROAD, THE POINTER AT THE CANVAS (architect 2026-12-01, on the
// pan's hitches on his glass: "even dragging against wall might not keep
// refresh at 45 if paused long enough. also the hitches happen often at turn
// arounds on the wall"; then "make rulings as needed to fix, ok to use more
// bttery/cpu/gpu for smoother experience"; the ruling under that word: THE
// PANEL IS KEPT AWAKE WHILE THE PEN OR A FINGER IS AT THE CANVAS). MEASURED
// on the tablet 2026-12-01 (his own pen, SurfaceFlinger's per-frame stamps
// and logcat): the panel drops to 30 Hz about 245 ms after the last
// presented frame ALSO WHILE A CONTACT RESTS ON THE GLASS — a pen held still
// presents nothing (one capture: the mode at 30 Hz 344 ms into a still
// contact, back at 90 Hz 650 ms later, the frames around it one 1063 ms
// step) — and the first frames after any rest wait on the switch back (33
// and 44 ms steps, 65 to 275 ms after the next down, in injected runs). SO
// WHILE A CONTACT IS ON THE CANVAS (a finger's or the pen's tip, whatever
// the gesture: a pan, a stretch held at a wall, a marker's drag, a sweep, a
// still press; GuiPlatform::touch_contact_active) OR THE PEN IS IN RANGE
// OVER IT (the platform's hover, HOVER_ENTER to HOVER_EXIT, the pointer's
// in-window bit the canvas's hover gate reads, AppState::pointer_in_window),
// the tick head asks the same question and damages the same cell: one small
// frame per GuiPlatform::display_keep_alive_ms() only where nothing else
// presented, on the beat like any frame. IT ENDS WITH ITS CONDITION — the
// last contact's lift with the pen out of range, the hover's exit, the
// activity's pause (a hard end for touch and hover) — WITH NO TAIL WINDOW
// after it (the smaller choice). Not under a page of the chrome: every page
// and question is a window of its own over the activity's, which takes the
// pen, and the canvas is sent its hover's exit. A PERMANENT KEEP-ALIVE STAYS
// CLOSED (the forms not taken, above): this road is bounded by the pointer's
// presence at the canvas.
inline constexpr int64_t kDisplayKeepAliveFastStopMs = 1000;
inline constexpr int64_t kDisplayKeepAliveWindowMs   = 1500;

struct GuiPlaybackLifecycle {
    AppState&         app;
    const GuiAudio&   audio;
    GuiPlayback&      playback;
    Viewport&         viewport;
    // THE CARD (2026-08-30, the strictness ruling; ONE sentence,
    // 2026-08-31): the ONE LAUNCH BODY is where a play that will not sound is
    // discovered, and the DEVICE half is what it says — a dead or absent
    // device is the one refusal the screen cannot show for itself. The
    // launch position with nothing left to play from is SILENT (2026-08-31:
    // a benign one-dimensional refusal already at its state; the rule is at
    // playback_lifecycle.cpp's head).
    GuiNotifications& notifications;
    // THE RENDER PLAYER'S BACK-POINTER (2026-08-28, the car's state push),
    // wired in main.cpp once both exist — the settings editor's and the
    // prompt's own shape, since the player holds this cluster and is built
    // after it. ONE READER: the stop body's player fork, which is the one
    // place every player stop passes and so the one place the head unit's
    // "paused" is published from (the inventory is at
    // GuiRenderPlayer::publish_media_state). Null until wired; the fork tests
    // it.
    GuiRenderPlayer*  render_player = nullptr;
    // IS THE PLAY IN FLIGHT ONE RESTRICT GOVERNS? (architect 2026-10-29,
    // AppState::restrict.) RESTRICT stops and gates THE USER'S OWN PLAY OF THE
    // WAVEFORM — Space's play edge and the scrub's — and nothing else, and
    // which ENTRY a launch came through is what says so (the launch body's
    // structural rule: the body branches by no act). Written by the three
    // entries into the one launch body: SET by launch_playback_from (the
    // view-end entry Space and the scrub ride) to whether its launch
    // succeeded; CLEARED by car_toggle_playback's play arm and launch_bounded_audition
    // ahead of their launches. THE TWO EXEMPT: the CAR'S LOOP of the trim
    // starts off screen by design (its begin a fixed point screens upstream
    // of the passage under work) and loops forever, so a stop at the edge
    // would end the console's play the first time it reached it; the A/B
    // AUDITION's four bounded plays are each framed by their own `c` and
    // already end at their span. (The render player and the score viewer play
    // their own buffers and never reach the launch body.) TWO READERS: the
    // stop in main.cpp's pre_paint_advance, and the console's seek
    // (seek_live_session_by: under a lit RESTRICT a restrictable play's
    // forward landing past the window's right edge ends the play).
    // Meaningful only while a project play runs; its value at rest is never
    // read.
    bool restrictable_play = false;
    // THE SEEK'S FRAME IS OWED ITS ADVANCE (2026-11-20): SET by
    // seek_live_session_by on a seek that moved, its one
    // writer of true; READ AND CLEARED by the next pre-paint advance
    // (main.cpp's pre_paint_advance, its one reader, at its top, whatever
    // that frame then does), so the bit lives for one frame. What it buys:
    // the seek seeds the scanner at its landing and the publish floors the
    // predictor there, so the due frame's integer position can equal the
    // seed and the advance's "nothing moved" early return would skip
    // RESTRICT's stop for that frame. With the bit the
    // seek's own frame runs the advance's whole body. No other road sets it:
    // a launch, a loop wrap and a stop leave it alone.
    bool seek_frame_owed = false;
    // THE DISPLAY KEEP-ALIVE'S TWO STAMPS (architect 2026-11-13;
    // the facts and the ruling at kDisplayKeepAliveFastStopMs above), both
    // monotonic_ms() (app_state.h, the application layer's one clock).
    // `user_play_launched_ms` is THE USER'S PLAY'S START: written by the two
    // user entries into the launch body on a launch that ran —
    // launch_playback_from (bare Space's play edge, the chord the PLAY
    // key's tap dispatches, and the scrub)
    // and car_toggle_playback's play arm (the car's play) — set to -1 by the A/B
    // audition's launch (the act's plays never arm), and CONSUMED (-1) by
    // the one stop body's project arm, which is the one seat every stop of a
    // project play crosses: there a stop landing within
    // kDisplayKeepAliveFastStopMs of the stamp sets
    // `display_keep_alive_until_ms` to that stop + kDisplayKeepAliveWindowMs.
    // NOTHING ELSE WRITES THE DEADLINE, so once it passes this road asks the
    // platform nothing (the pointer's road is the tick head's own term,
    // main.cpp). Per project
    // session, as this cluster is: a reopen starts with neither standing.
    int64_t user_play_launched_ms       = -1;
    int64_t display_keep_alive_until_ms = 0;
    // IS THE BRIEF WINDOW OPEN AT `now_ms` (monotonic_ms())? The window's
    // term of the tick head's question before it asks the platform's
    // (main.cpp), the pointer at the canvas its other.
    bool display_keep_alive_wanted(int64_t now_ms) const {
        return now_ms < display_keep_alive_until_ms;
    }
    // N2, THE STOP THAT PLAYS (architect 2026-11-17: "add the two lines - i
    // assume these will run only when the button face shows stop and the
    // button actually does a play?"): a diagnostic for N2, to be removed once
    // N2 is understood. `n2_launch_count` counts the one launch body's
    // launches that ran; `n2_toggle_branch` names the exit toggle_playback
    // took last (the PLAY key's tap resets it before its dispatch). Their
    // readers are the two stderr lines alone: the PLAY key's tap
    // (GuiInputHandler::n2_play_key_dispatch) and the media roads (main.cpp).
    uint64_t    n2_launch_count  = 0;
    const char* n2_toggle_branch = "not reached";

    GuiPlaybackLifecycle(AppState&         app_,
                         const GuiAudio&   audio_,
                         GuiPlayback&      playback_,
                         Viewport&         viewport_,
                         GuiNotifications& notifications_)
        : app(app_),
          audio(audio_),
          playback(playback_),
          viewport(viewport_),
          notifications(notifications_) {}

    // THE GESTURE STOP (teardown contract at the definition).
    // THE STOP RULE, A RULE OF DOORS (architect 2026-12-30: "Any interactive
    // part of the GUI stops live play. So only the pan and zoom don't stop
    // live play. That's my normal use case. If I'm panning or zooming, I'm
    // expecting to continue audio. If I'm pressing buttons, I'm expecting
    // audio to stop. It seems like a simpler rule.") — the authoritative
    // statement of WHAT STOPS A LIVE PLAY OF THE PROJECT'S: the user's play,
    // the car's loop of the trim and the A/B audition, which this one stop
    // body takes alike. Other sites state their own stop and point here; no
    // site re-enumerates.
    //   * EVERY KEY'S PRESS STOPS: tap, hold and each step of a held key's
    //     run, a menu's row among the taps, AT THE ONE DOOR EVERY ADMITTED
    //     KEY TAP PASSES (GuiInputHandler::ui_key_tap, its stop
    //     stop_play_at_key_door), ahead of the key's act, so a key added to
    //     the roster inherits the stop; and a menu's own key, which is no
    //     roster key, at its door (GuiInputHandler::ui_menu_open, the
    //     MenuOpen command). THE PRESS IS THE STOP: a key shown live whose
    //     act then refuses inside its body, a card or a silent return, has
    //     stopped the play all the same. ITS TWO EXCEPTIONS:
    //       - PLAY'S OWN ACTS. The play is that key's act: its tap is the
    //         toggle (toggle_playback, below), which a stop ahead of it
    //         would turn into a relaunch, and its hold the A/B audition's
    //         start and stop (GuiAbAudition::start; the hands-off rule at
    //         GuiInputHandler::end_audition_for_press owns what ends a
    //         standing audition). The door runs no stop ahead of either. A
    //         HOLD THE AUDITION REFUSES IS THE STOP, as every key's press
    //         whose act then refuses (architect 2026-12-30): the audition's
    //         refusing arms make it, ahead of their card.
    //       - A REFUSED TAP. A tap the door refuses stops nothing: a key
    //         published greyed or absent, a face the key no longer wears, a
    //         contact on the canvas, a veil (a question, an editor, an
    //         overlay, the progress page), a pair's lit member. A GREYED KEY
    //         STAYS GREYED AND DOES NOTHING, a play live or not (architect
    //         2026-12-30): no key is lit because its press would stop, a
    //         skip on its landing and Left / Right at a wall greyed under a
    //         play as at rest, and among the keys Play's face alone reads a
    //         live play.
    //     Under an overlay the one tap the door admits is the opener's, the
    //     page's leave, and no stop runs for it: nothing of the project's
    //     plays under an overlay, and the page's own sound is the page's
    //     (stop_play_at_key_door; the pages' buttons, rows and scrubs are
    //     their page's commands and no key taps).
    //   * ON THE CANVAS ONLY THE PAN, THE ZOOM AND THE FLING LEAVE A PLAY
    //     RUNNING: the one-pointer pan, its fling and the contact that
    //     catches one, the pen's barrel zoom and the two-finger zoom — they
    //     move the window onto the audio, not the audio. THE CANVAS'S OTHER
    //     CONTACTS, each stopping at its own body, past that body's refusals
    //     and ahead of its first write (a contact that does nothing stops
    //     nothing):
    //       - A FLAG'S PRESS, plain, by the barrel or under Add to Selection
    //         (GuiInputHandler::run_marker_click_act,
    //         run_marker_plain_select), at the press; so every drag of a
    //         flag, the marker's, the value's and the tempo's, and the
    //         double tap's editor begin stopped.
    //       - A TRIM FLAG'S PRESS (run_trim_flag_press), at the press, and
    //         so its drag.
    //       - THE UPPER-HALF TAP and the other placements of the playhead
    //         (architect 2026-10-06: the waveform's upper half, the ruler's
    //         and the empty lane's placement, the playhead bar's drag), at
    //         the one placement body (place_playhead_at_click_column), past
    //         the gutter refusal.
    //       - THE LOWER-HALF TAP STOPS AND LAUNCHES FROM THERE
    //         (scrub_act_at): the play's own act on the canvas, as Play's is
    //         among the keys.
    //       - THE TWO SWEEPS: the trim sweep at its first accepted write
    //         (write_trim_from_sweep; in both views, a target play sounding
    //         the very window the write replaces and a source one stopping
    //         on the symmetry; no trim write moves the playhead, architect
    //         2026-11-07, input_trim.cpp's head), the sweep select at its
    //         lift where it added a member (commit_region_sweep). Neither
    //         stops at its begin: each begins only behind its lamp's key,
    //         whose press has stopped (architect 2026-12-30: "how can they
    //         begin with audio playing if I have to tap their button, which
    //         causes the audio to stop?"), so these stops answer a play
    //         started after the lamp was lit.
    //       - THE EMPTY LANE'S DOUBLE TAP: its first tap is a placement and
    //         its second the drop, each stopping by its own body.
    //       - THE NON-EVENTS STOP NOTHING: hover; a tap on a gutter column,
    //         in either half; a barrel press on the empty lane or the
    //         waveform; a barrel or Add-to-Selection press on a bound cell;
    //         a press on the ruler or the empty lane that crosses the slop.
    //     THE A/B AUDITION ALONE ENDS AT MORE: any press on the canvas and
    //     the first frame of a pan or a pinch end a standing one, hover
    //     alone leaving it (the hands-off rule,
    //     GuiInputHandler::end_audition_for_press).
    //   * THE BODIES KEEP THEIR OWN STOPS, each at the one place every road
    //     onto its act passes, past its refusals and ahead of its first
    //     write. Their classes: the writers of either marker store
    //     (architect 2026-10-14,
    //     "we want to aggressively stop audio": the drops, the deletes, the
    //     status toggles, the flatten, the tempo step and its two pointer
    //     hands, the marker drag, the flag editor's payload commit, both
    //     phase-reset pastes, the position nudges, undo and redo, the
    //     whole-store rewrites), the bound cells' step (architect
    //     2026-12-30: "we make the bound step stop a live play for
    //     symmetry"), the trim's writers, the walk's landing and the center
    //     command (jump_playhead_to_focused_marker; run_center_command,
    //     architect 2026-09-29: on the main page it stops with a focus
    //     standing or not, so its centering is on the resting playhead; the
    //     history view, where nothing plays, spells its own arm), the two
    //     switches that change what sounds or whose playhead it is (Source /
    //     Target, the tab), the skips, the playhead's step, the history view's entry and
    //     Release. BEHIND THE KEY'S DOOR THEY FIND NOTHING PLAYING. THE ROADS
    //     THAT ARE NO KEY'S TAP, WHICH THEY SERVE: the canvas's, above (a
    //     flag's drags behind its press, the trim sweep, the double tap's
    //     drop); PLAY'S HOLD, the one key road the door leaves alone, whose
    //     audition stops a play it found at its first centering
    //     (run_center_command) and at each tab switch of its own, or,
    //     refused, at its refusing arms (GuiAbAudition::start); the car at
    //     rest, whose Previous and Next are undo and redo (the restore
    //     body); an editor's commit and a page's command, each behind its
    //     surface's open (the modal-open stop, below); and a road added
    //     later.
    //   * THE REFUSAL-GATING IS THE BODIES' AND THE OPENS', NOT THE KEY'S
    //     DOOR'S: a canvas contact that writes nothing stops nothing, and a
    //     refused open leaves a play running where no key's press made it (a
    //     dropped file, the platform's close); a key's press has stopped at
    //     its door whatever its act then answers, and Play's refused hold
    //     stops in its body.
    //   * NOT THIS RULE'S, each at its own owner: THE CAR'S KEYS (Pause and
    //     Stop stop, Previous and Next seek a live play: car_toggle_playback
    //     and seek_live_session_by, below; GuiCarTransport); THE APP LEAVING
    //     THE FRONT, which stops no sound (platform_android.cpp's
    //     APP_CMD_PAUSE); a surface's open (the modal-open stop, below); and
    //     the program's own stops, a play's natural end and RESTRICT's edge
    //     (main.cpp's tick and pre-paint).
    // THE ARCHITECT'S CONTEXT, recorded because it is what makes the rule cheap:
    // "not stopping audio is not a big priority; audio is constantly being
    // relaunched to audition the impact of decisions."
    void stop_playback_if_playing();

    // THE MODAL-OPEN PLAYBACK STOP, ONE OWNER (architect 2026-07-28). Called
    // at the moment a modal surface ACTUALLY opens. THE CALLER INVENTORY —
    // TWENTY-ONE sites: THE LANE
    // EDITORS' TWO OPENS (flag_editor.cpp: GuiFlagEditor::enter_text_edit,
    // the flag editor's one open chokepoint, and enter_iter_bound_edit, the
    // iteration bound editor's; architect 2026-11-20); in
    // input_key_dispatch.cpp THE TRIM PRESETS LIST (open_trim_presets), and
    // its name editor under Save As and Rename
    // (open_trim_preset_name_editor) and the BPM form's line
    // editor (bpm_form_commit), each of those two a dialog editor opened
    // over a closed picker; THE
    // PROGRESS MODAL's open (GuiInputHandler::open_batch_progress,
    // input_render_dispatch.cpp, every commanded render's press, a single
    // one's or a batch's);
    // GuiSettingsEditor::open (settings_editor.cpp); in
    // input_key_dispatch.cpp the `h` view's `'` LOAD CONFIRMATION
    // (history_load_in_place), THE BPM FORM (open_bpm_form,
    // the Ctrl+B arm's tail and its line editor's return, whose open rides
    // the stop already taken), the OPEN PROJECT PICKER
    // (open_project_picker), THE SETTINGS PAGE (open_settings_page,
    // architect 2026-12-30: the Settings key's tap and its line editor's
    // return, whose open rides the stop already taken), THE PROJECTS PAGE'S RENAME
    // EDITOR (open_project_rename_editor, opened as the page closes, the
    // stop a no-op after the page's own), THE DROPS' THREE (the zip's
    // project list, open_add_score_list; the WAV's name editor,
    // open_drop_name_editor; and the copy's progress page,
    // start_drop_copy, a no-op after the name editor's or the list's stop)
    // and the PULL confirmation
    // (run_history_pull_press, Cancel / Pull) and THE PLAY RENDERS KEY'S
    // HOLD's question (GuiInputHandler::raise_batch_folders_delete, Cancel /
    // Delete, raised over the main page with the player down, architect
    // 2026-12-18); THE SCORE VIEWER's open
    // (GuiScoreViewer::open, score_viewer.cpp); the TWO
    // prompt opens (prompt.cpp: unsaved, and Revert's confirmation); THE
    // RENDER PLAYER's open (GuiRenderPlayer::open, render_player.cpp — the
    // project's audition ends where the player's transport
    // begins, and the player's own stops all take stop_playback_if_playing
    // through the fork inside it).
    // THE SETTINGS EDITOR'S STOP IS INSIDE GuiSettingsEditor::open, one owner
    // for whatever doors reach it, refusable or not: a caller-side stop
    // ahead of a refusable open would kill an audition and open nothing (the
    // refusal-gating rule below). Its one door is the settings page's typed
    // rows, behind the page's own open, which has stopped, so it finds
    // nothing playing.
    // THREE MODAL OPENS ARE NOT CALLERS, and each is a recorded exception
    // rather than a gap: the PASTE_CONFIRM prompt is built outside prompt.cpp
    // (PhaseResetPropagate::open_paste_confirmation, its one opener) and
    // stops through
    // stop_playback_if_playing directly, which is mechanically this same stop;
    // and the render player's two prompts — its LOAD_IN_PLACE_CONFIRM
    // (GuiInputHandler::render_player_load_in_place) and its DELETE question
    // (render_player_delete, input_key_dispatch.cpp) — each PAUSE the
    // player's own transport through GuiRenderPlayer::toggle_pause, which
    // takes that same body through the player's fork — a stop that must keep
    // the resume point the ordinary modal stop would not — so the RULE holds
    // for every modal surface even though this function's caller set is not
    // literally every opener.
    // Authoring or answering a dialog over a live audition is the wrong default,
    // and Space is inside each of those surfaces' blocked sets, so playback
    // cannot restart until the surface closes.
    // THE DECISION TABLE lives here, so a new modal surface inherits an ANSWER
    // instead of an absence:
    //   * THE MODAL FAMILY'S SURFACES — the one dialog editor, the prompts
    //     and the progress modal — and THE TWO OVERLAYS, the picker (the
    //     project picker, the settings page, whose line editor's open finds
    //     playback already stopped and whose value list, its own sub-page
    //     swapped in under the same session, opens over nothing playing,
    //     the trim presets list, whose name editor's open
    //     finds playback already stopped, the BPM form, whose line editor's
    //     likewise, and the add score list) and the
    //     render player (whose own transport begins where the project's
    //     audition ends), and THE SCORE VIEWER (whose own soundtrack
    //     likewise begins where the project's audition ends), all standing
    //     in the modal family's box —
    //     STOP.
    //   * THE LANE EDITORS' OPEN — the flag editor in every kind and the
    //     iteration bound editor — STOPS TOO (architect 2026-11-20:
    //     "play should stop on editor open. i don't use that workflow and
    //     never have"): EVERY EDITOR'S OPEN STOPS, so nothing of the
    //     project's plays while an editor stands. The stop is this one,
    //     whole: the scanner down, the transport's state, the car's console
    //     (whose admits() takes no command under an editor) and the fast-Stop
    //     keep-alive's arming as for any modal open. Its two sites
    //     (GuiFlagEditor::enter_text_edit, enter_iter_bound_edit) sit past
    //     their opens' guards and the re-open on the live session's own
    //     target, ahead of the select and the land. EDIT's hold, the label
    //     paste, opens no editor: its press has stopped at the key's door
    //     (the stop rule above), and its body's own stop sits on a changed
    //     write (GuiFlagEditor::paste_payload_onto_selection).
    //   * THE SETTINGS PAGE IS NO EXCEPTION (architect 2026-12-30: "I
    //     already have to effectively go back and forth. So I prefer not to
    //     break the rule just for a use case that I'm not going to really
    //     benefit from, because I still have to go back and forth to adjust
    //     the playback, because I need to keep playing back from the same
    //     spot to judge it against itself in volume."): an ordinary member
    //     of the overlays above, its open stops, and the playback trim its
    //     slider sets is set at rest and heard at the next play. So NOTHING
    //     OF THE PROJECT'S PLAYS UNDER ANY SURFACE OF THIS TABLE, and no key
    //     starts a play under one (the roster answers an overlay's opener
    //     alone, overlay_admits_button; the car's console is dropped,
    //     GuiCarTransport::admits, but for its Play, which reopens a dead
    //     stream silent and starts nothing).
    // REFUSAL-GATED (the standing rule): the stop is the price of an OPEN, so
    // each site calls this only once its own guards have passed — a refused open
    // must leave a listening session untouched, where no key's press made
    // it (a dropped file, the platform's close); an open a
    // key's tap asks for stands behind that key's door, which has stopped
    // whatever the open then answers (the stop rule above). Do NOT hoist a
    // call above a guard ladder.
    // Mechanically this IS stop_playback_if_playing (a modal open needs no
    // teardown the gesture stop does not already do); the separate name is what
    // gives the rule a greppable home. The NON-modal stops
    // (gesture stops, the S/T toggle, the load-in-place mutator's self-guard)
    // keep
    // calling stop_playback_if_playing directly.
    void stop_playback_for_modal_open();

    // launch_offset shifts the SCANNER's launch position (and the play() launch
    // bound) forward in the active paint domain WITHOUT moving the resting
    // cursor, so stop just deactivates the scanner and the cursor is unmoved. Non-zero
    // only for the target-view lead-in audition Space performs when the
    // phase-reset overlay has a subject (start from cursor + N/2);
    // the default 0 keeps plain Space and every other caller byte-identical.
    // The offset is applied only in the target-view branch; the offset launch
    // is re-validated against the target buffer's domain, so an offset landing
    // at or past the buffer end is a SILENT no-op (the pre-sum gate, whose
    // verdict is the launch body's own — architect 2026-08-31: a benign
    // one-dimensional refusal already at its state says nothing, the playhead
    // resting visibly at the view's end and the Play button greying on that
    // very predicate. The rule is at the head of playback_lifecycle.cpp).
    // THE FORK IS "TRANSPORT-LIVE", NOT playback.is_playing(): a REST of the A/B
    // audition takes the stop arm too, the act being one transport session from
    // its first play to its last (the ruling and its face argument at the
    // definition).
    void toggle_playback(int64_t launch_offset = 0);

    // THE CAR'S SPACE (architect 2026-09-17): the head unit's play/pause with
    // the render player CLOSED, reached from GuiCarTransport::car_toggle and
    // nowhere else — THE FORK, THEN THE PLAY. STOP ARM: exactly
    // toggle_playback's — the same transport-live term (a live project play
    // OR a standing A/B audition, a rest of the act stopping as a play does)
    // through the one stop body, and PAUSE IS THE GUI'S STOP: no pause
    // semantics, no resume point — the console's pause runs
    // stop_playback_if_playing as Space's stop does, because the car's
    // transport is to be as close to the GUI's as the car allows and, with
    // the trim narrowed to what he is working on, he goes back to the
    // beginning anyway. PLAY ARM: the window is the ACTIVE DOMAIN'S TRIM,
    // Viewport::trim_range — the navigation range (in target view the trim
    // mapped through the live map, the full window normalized to the whole
    // domain) — and THE PLAY LOOPS IT FOREVER, in every view (his one
    // difference from the GUI's transport), STARTING AT THE TRIM'S BEGIN
    // ALWAYS (architect 2026-09-17): the resting playhead is no term of it,
    // and a restart is the button itself — pause, then play. NO LEAD-IN
    // OFFSET: the phase-reset overlay's N/2 is Space's authoring aid, and the
    // car's play takes none. The gates are toggle_playback's own — the device
    // reopen (carding a failed one) — ahead of the user-launch clear (owner
    // (2) at GuiAuditionSequence: this is the second road into the launch
    // body that is not the act's), and the launch through
    // launch_playback_window with the trim's begin as the loop target.
    // THE CAMERA STAYS WHERE IT IS (architect
    // 2026-09-18): this is the ONE launch that may start OFF SCREEN — the
    // trim's begin is a fixed point and the passage he is working on is
    // habitually a couple of screens downstream of it, so a camera move on
    // every console press would cost him a manual recentre per audition. The
    // launch states `LaunchCamera::Leave` — nothing moves, at the
    // launch or at any loop wrap (the wrap's consumer resyncs the predictor
    // and damages, and writes no camera — main.cpp's tick).
    // A trim under two frames refuses in the body's own playable gate,
    // silently (the benign one-dimensional class: the playhead and the grey
    // say it). The target view's preview-readiness gate is THE CALLER'S, as
    // it is on_key's for Space — car_toggle asks it as Space's edge does.
    //
    // THE LOOP IS A PROPERTY OF THIS LAUNCH, NOT A LAMP: any GUI act that
    // stops (Space, Home / End, a marker touch, a modal open, the S/T flip,
    // a GUI undo or redo — the restore body's own stop) or relaunches (a
    // scrub) ends it, and every GUI launch plays once as it always has. The
    // head unit's Previous / Next SEEK a live loop
    // GuiCarTransport::kCarSeekSeconds back or forward (seek_live_session_by
    // below, architect 2026-11-20; the length architect 2026-12-03) and undo /
    // redo only at rest (GuiCarTransport), so the console's own buttons never
    // restore over the loop: they move its cursor and leave it looping.
    void car_toggle_playback();
    // THE CONSOLE'S SEEK OVER A LIVE SESSION (architect 2026-11-20:
    // "when audio is playing, the rewind and fast forward buttons ... should
    // ... just go back ... and forward ..."; "it wraps around on the end, but
    // not at the beginning"; the length is the caller's,
    // GuiCarTransport::kCarSeekSeconds, architect 2026-12-03): move the
    // playing session's read position by `delta_frames` of the bound buffer
    // — negative back,
    // positive forward — and answer whether it moved. ONE CALLER,
    // GuiCarTransport::car_skip's live arm, which has dropped the A/B
    // audition and asked the play's key gates first.
    // THE ROAD OF A SEEK THAT MOVES IS A NEW PUBLISH OVER THE LIVE SESSION —
    // the render player's
    // live seek's road (GuiRenderPlayer::seek_to): the same window, the same
    // loop target, a new start (live_window_ below, the launch's record), so
    // the stream keeps running, no stop and no fence, and the next callback
    // seats the new start (the definition owns the splice's argument).
    // THE WALLS (his words above):
    //   * A LOOP (the car's): FORWARD TO OR PAST THE WINDOW'S END LANDS ON THE
    //     LOOP TARGET, the lap's start (the trim's begin), as the loop's own
    //     wrap does, THE OVERSHOOT DROPPED: a step from 5 s before the end
    //     lands on the begin, never 5 s after it (architect 2026-12-26: "if
    //     you're 5 seconds from the end of the song and it has a 10-second
    //     jump, you'd never expect to start at the 5 seconds at the beginning
    //     of the song ... it should always start at the beginning of the
    //     song"). BACK STOPS AT THE SAME PLACE, the loop target (no backward
    //     wrap), so the two buttons are symmetric at the lap's two ends.
    //   * ONCE THROUGH (Space's play, the scrub's): BACK STOPS AT THE
    //     SESSION'S LOWER WALL — the trim's begin when the session started
    //     inside the trim, else the session's own start (a source-view play
    //     launched outside the trim never seeks onto ground it did not start
    //     from; that fallback architect 2026-11-20: ruled as built);
    //     FORWARD PAST THE PLAY'S OWN END ENDS THE PLAY NOW, through the one
    //     stop body, as it would have ended by itself a few seconds later
    //     and as a playlist with no repeat ends (architect 2026-12-26: "It's
    //     safer but less truthful. Let's go with the truthful answer,
    //     because realistically, I'm not mixing. If I'm using the tablet, my
    //     hands and eyes are both are all on the tablet. And if I'm driving
    //     or using the car console, it's because the tablet's
    //     unavailable."); the cost he accepted: the press after it meets the
    //     transport at rest, where the console's forward is Redo. The play's
    //     own end is the window's end (fewer than two frames left, the launch
    //     body's remainder rule) or, UNDER A LIT RESTRICT, a restrictable
    //     play's painted window's right edge (the pre-paint stop, main.cpp),
    //     so a forward landing past that edge ends the play too; a back
    //     landing left of the window runs on into it, as a play does after a
    //     pan carried the camera past it.
    // THE ANSWER is whether the read position moved in a play that goes on:
    // a step that ends the play answers false, nothing having moved, and the
    // console's push rides the playing bit's own edge (GuiCarTransport::
    // tick), as after the console's Stop.
    // A seek that cannot move — nothing playing (the natural end in flight
    // before the tick tears the scanner down), already at the back wall, a
    // degenerate or crossed trim, an unknown rate — is SILENT and writes
    // nothing. NOTHING AUTHORED IS WRITTEN, the end of a play included: the
    // resting playhead stays where it was, no undo entry, the restrict
    // lamp untouched. NO SEEK MOVES THE CAMERA.
    bool seek_live_session_by(int64_t delta_frames);
    // THE AUDITION LAUNCH ENTRY: launch the scanner from `frame`, an ABSOLUTE
    // position in the active paint domain, leaving the resting cursor untouched.
    // ONE CALLER CLASS — the waveform SCRUB act (the
    // launch that follows its stop in the same click, the scrub always
    // playing), which is also the gesture for
    // previewing the trim window: click inside it and it auditions from
    // there. That act has ONE entry (the lower-half plain press's
    // MOTIONLESS RELEASE, the waveform's two halves being one surface),
    // funneled through scrub_act_at, so this stays one caller class. (Space
    // always toggles from the playhead, architect 2026-07-30.)
    // Delegates
    // to the same launch body as toggle_playback's play edge, so the standing
    // gates apply identically: a frame outside the active view's range — the
    // SONG in source view, the target buffer's domain in target view — or one
    // leaving fewer than two playable frames of remainder, is a SILENT no-op
    // (the launch body's position gate, silent, 2026-08-31) —
    // exactly Space's conventions,
    // this being the one launch road with no outer gate of its own. A DEAD OR
    // ABSENT DEVICE still cards there, being the one refusal the screen cannot
    // show. A live session never
    // launches (defensive; the caller reaches here only with
    // playback stopped — the scrub act runs the one stop body first).
    void scrub_launch_at(int64_t frame);
    // THE BOUNDED AUDITION (architect 2026-08-26), the A/B audition's play:
    // launch the scanner from `start` — an ABSOLUTE position in the active
    // paint domain — and play `span` frames, the session's end being
    // `start + span` clamped to the active view's own end (the song's in
    // source view, the bound preview buffer's in target) rather than that end
    // itself. NOTHING LOOPS — the rule has exactly TWO sanctioned
    // exceptions, the render player, which always loops (its item under the
    // REPEAT ONE lamp, its folder with the lamp dark; 2026-08-28 and
    // 2026-12-26, render_player.h, which reaches no project audio) and the CAR'S LOOP OF
    // THE TRIM (2026-09-17, car_toggle_playback above, which reaches this
    // project's audio through a launch of its own) — and NEITHER IS THIS
    // BODY'S: this is a discrete play to ITS end, the
    // natural-end teardown is its one terminal, and the resting cursor is
    // untouched exactly as under Space — the same launch body, the same
    // gates (playback_launch_playable, so a start at or past the domain end
    // or leaving fewer than two frames refuses), the same scanner, each play
    // framed by its own `c`. Returns whether it launched; the refusals are the
    // launch body's own two — the POSITION gate, silent (2026-08-31), and
    // the DEAD-DEVICE gate, which still cards — and the audition's press-time
    // preflight has already asked both ahead of the act (so a refusal here is
    // unreachable in practice and would merely end the act).
    // ONE CALLER: GuiAbAudition::launch_phase (ab_audition.cpp), which owns the
    // sequence this play is one step of, WRITES THE PHASE BEFORE CALLING HERE
    // and clears it again on false. A live session never launches (the caller
    // always arrives stopped — the tick's natural end or the act's own tab
    // switch precede every call).
    bool launch_bounded_audition(int64_t start, int64_t span);

    // THE RESTRICT KEY'S ONE CHOKEPOINT (architect 2026-10-29), shared by bare
    // `r` (the chord the RESTRICT key's tap dispatches) and the open's
    // seat of the sticky lamp (GuiInputHandler::seat_lit_lamps, architect
    // 2026-11-24: lit from the device key `lit_lamps` at rest, before the
    // first tick) — the lamp
    // AppState::restrict's one writer. It
    // flips the lamp and writes nothing else. THE KEY'S PRESS HAS STOPPED A
    // LIVE PLAY AT ITS DOOR (the stop rule, above), so the lamp is flipped at
    // rest and governs the next play: the lamp says a play stays in the
    // window, and the stop at the window's edge is the tick's alone. The key's
    // face is republished by the tick's KEYS section (ui_snapshot.cpp), so
    // this mutator owes no
    // damage. Refused in the `h` view by the dispatch (bare `r` is off that
    // mode's allowlist), never here; the view neither puts the lamp out nor
    // runs a play it governs (architect 2026-11-25; the view has no
    // playback), so a lit lamp stands through it and acts again on leaving.
    void toggle_restrict();

    // THE RELEASE KEY'S ONE CHOKEPOINT (architect 2026-11-26; the rule and
    // its three ends at playback_aaudio.cpp's lifecycle block), THE KEY'S
    // ACT ALONE: the RELEASE key's internal chord (is_release_lamp_key,
    // gui_input.h) is its one caller. The open's seat of the sticky lamp is
    // no toggle and does not come here (GuiInputHandler::seat_lit_lamps
    // calls GuiPlayback::release_device itself). DARK, IT RELEASES: whatever plays stopped through the
    // ONE STOP BODY (stop_playback_if_playing: the scanner, the A/B act, a
    // transport's state), then GuiPlayback::release_device — the fence, the
    // close, the drop's state, the fact. LIT, IT IS THE SECOND PRESS:
    // GuiPlayback::end_device_release, the stream reopened and started with
    // no play, no card on a refused reopen (the lamp is the whole surface;
    // the next play's gate cards). The lamp is the backend's fact
    // (GuiPlayback::device_released), mirrored for the face by the tick's
    // settle (GuiInputHandler::settle_device_release_lamp), whose bit the
    // KEYS section publishes at every edge, so this mutator owes no damage.
    void toggle_device_release();

    // THE APP'S RETURN ENDS A RELEASE (architect 2026-11-26: "Number 1,
    // agree"): the activation edge (GuiPlatform's activation hook,
    // main.cpp), `active` its new value. THE ACTIVATION IS THE ACTIVITY'S
    // RESUMED STATE, its onPause the loss and its onResume the gain
    // (architect 2026-11-29: "Accept."; GuiPlatform::
    // set_activation_changed_hook owns the rule).
    // A LOSS with the lamp lit is remembered; the NEXT GAIN, the lamp still
    // lit, ends the release (GuiPlayback::end_device_release, Return) — the
    // stream reopened with silence before any play. A gain with no loss
    // seen under the lamp ends nothing, so the launch's own first resume
    // over a seated lamp leaves it lit. Every pause counts: Settings and
    // every other screen, the task switcher, the screen dozing. WHAT TAKES
    // THE WINDOW'S FOCUS AND PAUSES NOTHING ENDS NO RELEASE: a Material
    // menu, dialog or page of the app's own, and a pull of the
    // notification shade.
    void note_window_activation(bool active);

private:
    // A PAUSE SEEN WITH RELEASE LIT, not yet answered by a gain
    // (note_window_activation, its one writer and reader). Per project
    // session, as this cluster is.
    bool left_while_released_ = false;
    // The active view's PLAY END — the song's end in source view, the bound
    // preview buffer's domain end in target (the split and its ruling are at
    // the launch body's definition). The one owner of that split for the
    // launch family: the view-end launch reads it as its end, the bounded
    // launch as its clamp.
    int64_t active_view_play_end() const;
    // The view-end launch (contract at the definition): validate an absolute
    // paint-domain launch position and play from it to active_view_play_end.
    // Returns whether it launched. Callers: toggle_playback's play edge and
    // scrub_launch_at. A thin caller of
    // launch_playback_window below, adding the end and
    // THE USER-LAUNCH CLEAR of the A/B audition sequence ahead of the
    // delegation (owner (2) of the edge inventory at GuiAuditionSequence): a
    // launch of the user's own transport is a fresh session, refused or not,
    // and this entry is the only road into the body that is not the act's.
    bool launch_playback_from(int64_t launch_pos);
    // THE LAUNCH'S CAMERA TERM, THE CALLER'S WORD (architect 2026-09-18):
    //   * `CenterOffScreen` — if the launch position paints off screen, on
    //     either side, center the viewport on it before the scanner issues
    //     forth (Viewport::center_off_screen_launch; architect 2026-12-08,
    //     playback's cameras among WHO CENTERS, the rule at
    //     Viewport::land_subject). A launch position
    //     is ordinarily on screen, so this is a no-op on the ordinary press;
    //     THE CENTERING ANSWERS IT WHERE IT IS NOT, THE CASES: the resting
    //     cursor itself standing off screen (Space) — the camera carried the
    //     view off it (a pan, say), or an act seated it there with no camera
    //     of its own (a marker's flag pressed, a tap included, or let go, by
    //     its label while its place stands off the left edge;
    //     Viewport::seat_playhead_on_drag_end is the release's seat) —; a
    //     focused phase reset's launch (the cursor plus
    //     phase_reset_lead_in_launch_offset, which can lie past a cursor
    //     resting near the right edge); and a lower-half tap in the view's
    //     last half-column (the scrub's frame rounds to grid point w, which
    //     the cameras' test counts off screen, displayed_frame_on_screen).
    //     THE RESCUE IS THE UNRESTRICTED PLAY'S (architect 2026-10-29): under
    //     a lit RESTRICT the view-end entry refuses an offscreen launch
    //     position on a card before the body is reached, so no centering ever
    //     follows the playhead out of the window there. Asked by the
    //     view-end entry and by the A/B audition.
    //   * `Leave` — the launch writes no camera at all: the car's play
    //     (car_toggle_playback).
    // NO DEFAULT ARGUMENT: every caller states its own, as MarkerLandingFrame
    // is stated at cycle_marker_focus (MarkerLandingFrame's precedent — a
    // camera term that defaults is a camera term nobody reads).
    enum class LaunchCamera { CenterOffScreen, Leave };
    // THE ONE LAUNCH BODY FOR THE PROJECT'S AUDIO (contract at the
    // definition): validate `start`, seed the scanner, and play [start, end)
    // — ONCE with `loop_begin` = kPlaybackNoLoop, or wrapping to `loop_begin`
    // forever (the car's loop of the trim, 2026-09-17; the parameter is
    // REQUIRED so every caller states which). Every launch OF THE PROJECT'S
    // WAVEFORM ends here — the view-end launch above, the bounded audition
    // and the car's play — so the gates, the scanner seed, the camera term
    // and the launch damage are written once. It clears no sequence: the
    // view-end entry and the car's entry have already cleared it for a user
    // launch, and the bounded audition arrives with the act's phase already
    // standing — the body itself reads no phase and branches by no act; the
    // distinction between a user launch and the act's own is structural
    // alone, carried by which entry reached it (the contract at the
    // definition).
    // THE PRODUCT HAS A SECOND LAUNCH BODY (2026-08-28), and it is
    // recorded here as well as at its own head: the RENDER PLAYER's
    // (GuiRenderPlayer::play_wav / toggle_pause / seek_to, render_player.h)
    // plays a decoded render over ITS OWN buffer and calls playback.play
    // directly, because everything this body seeds belongs to the project's
    // waveform, which the player does not display — the resting playhead
    // does not move, the scanner never runs, and the item's domain is the
    // buffer's own. The two share the ONE STOP BODY above, which carries the
    // player's fork.
    bool launch_playback_window(int64_t start, int64_t end, int64_t loop_begin,
                                LaunchCamera camera);

    // THE LIVE SESSION'S WINDOW AS LAUNCHED (architect 2026-11-20, the
    // console's seek): the domain start, exclusive end and loop target
    // (kPlaybackNoLoop for a once-through window) the one launch body handed
    // the engine, WRITTEN BY THAT BODY ALONE, in its success tail, and READ
    // BY seek_live_session_by ALONE, which republishes the same end and loop
    // target from a new start and never writes the record — so `start` stays
    // the launch's own, the once-through session's lower wall where it began
    // outside the trim. The engine's main-thread mirror (playback_common.h)
    // is buffer-local and the predictor's: its floor is the LAST publish's
    // start until a resync on the wrapped read lowers it to the loop target,
    // and its loop target is read by that resync alone, so neither is the
    // launch's own
    // domain window; this cluster made the launch, so the record is the
    // launch's. Meaningful
    // only while a project play runs; its value at rest is never read.
    struct LiveWindow {
        int64_t start      = 0;
        int64_t end        = 0;
        int64_t loop_begin = kPlaybackNoLoop;
    };
    LiveWindow live_window_;
};
