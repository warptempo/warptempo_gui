#include "input_handler.h"

#include "engine/engine_geometry.h"  // kN
#include "gui_display_context.h"
#include "paint_handler.h"
#include "render.h"
#include "device_config.h"
#include "gui_theme.h"       // canvas_scheme (the spring's two numbers)
#include "scroll_physics.h"  // gui_animators_enabled
#include "settings_io.h"
#include "text_editor.h"
#include "warp_frame_map_view.h"
#include "warpmarkers.h"
#include "warp_frame_map.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <optional>
#include <utility>
#include <vector>

// Keyboard input handler event entry points (on_key, the pointer handlers),
// dispatching into the operation structs through the reference
// members (warpops, phase_resets, flag_editor, renders_dir, active_views,
// playback_lifecycle, save_ops, prompt, selection, undo, viewport).
// compute_base_tempo_scale + BaseTempoScale (and bpm_cell_warp_markers)
// live in input_handler.h so this TU and flag_editor.cpp can reach them.

// THE DRAG REFUSAL'S ONE SENTENCE (architect 2026-08-30), and its producers
// are THE CAR'S TWO ROADS ALONE: the undo / redo road
// run_undo_redo_without_key and the transport gate car_play_refused_by_key_gates
// (the play's and the live seek's),
// each refusing a head unit's press that lands while a pointer gesture holds
// the glass (keyboard_owned_by_pointer_gesture). A KEY never meets a gesture —
// the touch window has one owner and both key producers are touches of their
// own (on_key's statement at the gestures), so on_key carries no drag gate.
// Each road speaks for a chord chord_is_bound admits (its Ctrl+Z pair, its
// Space), as on_key's gates did.
constexpr const char* kKeysDuringDrag = "Keys are ignored during a drag";

// THE REASON CHANNEL'S ONE READER IN THIS TU (architect 2026-08-30): the
// authoring ops compose their own refusal sentences and RETURN them
// (GuiOpRefusal, warpmarkers_ops.h — the split's rationale is stated there),
// and every dispatch arm that calls one raises whatever comes back. An empty
// answer is the act having run, or having refused on something an outer gate
// already carded; either way there is nothing to say.
static void card_op_refusal(GuiNotifications& notifications,
                            GuiOpRefusal reason) {
    if (reason)
        notifications.notify(AppState::NotificationClass::Normal,
                             std::move(*reason));
}

// THE PAIRS' LIT MEMBER IS INERT (architect 2026-12-01: "The view pairs pop,
// let's follow the spec"; the pairs' one statement at redesign_button_enabled's
// view-pair arm, app_state.h). THIS SEAT answers a member the tap's gate let
// through because it was shown unlit, whose value has come to stand
// meanwhile; the gate (GuiInputHandler::ui_key_tap) answers the member shown
// lit. The bare selector whose value already stands —
// 1 / 2 the audio view, 3 / 4 the markers view, 5 / 6 the tab — is no act at
// all, so on_key returns on it AHEAD OF EVERYTHING: no switch, no stop of
// this body's and a double-tap candidate stays. (The tap that reaches here
// was admitted at its door on a face shown unlit, so the door has stopped a
// live play, a standing A/B audition with it: the press is the stop,
// GuiInputHandler::ui_key_tap; a member shown lit is refused there and stops
// nothing.)
// Its one road is the pairs' tap (run_roster_key), and every state where a
// gate below would answer the chord otherwise drops that tap first at
// ui_key_tap: a veil, a modal page, an editor, and the grid iterations lamp,
// under which the view pairs are published greyed whole.
static bool selector_names_standing_value(const AppState& app, GuiKey key,
                                          GuiInputState mods) {
    if (mods.ctrl || mods.shift || mods.alt) return false;
    switch (key) {
        case GuiKeys::Digit1: return app.active_audio_view   == 'S';
        case GuiKeys::Digit2: return app.active_audio_view   == 'T';
        case GuiKeys::Digit3: return app.active_markers_view == 'W';
        case GuiKeys::Digit4: return app.active_markers_view == 'P';
        case GuiKeys::Digit5: return app.active_tab_view     == 'A';
        case GuiKeys::Digit6: return app.active_tab_view     == 'B';
        default:              return false;
    }
}

// THE HANDS-OFF END (the rule and its entries at the declaration): one enum
// compare when no act stands, which is nearly every press.
void GuiInputHandler::end_audition_for_press() {
    if (!audition_sequence_standing(app)) return;
    playback_lifecycle.stop_playback_if_playing();
}

void GuiInputHandler::on_key(GuiKey key, GuiInputState mods) {
    // A PAIR'S LIT MEMBER: nothing, not even the two entries below
    // (selector_names_standing_value).
    if (selector_names_standing_value(app, key, mods)) return;
    // The double tap's lifecycle, KEY half (the family at DoubleClickSurface,
    // app_state.h): any chord between two taps (a key's tap, an editor's
    // command) breaks EVERY pending candidate (Marker and EmptyLane
    // alike) at this one chokepoint — no legitimate double tap types
    // a key between its two presses, and a cross-context consume (seed a
    // candidate, run a command, click again to consume in a different context)
    // must not fire. The consume lives entirely in on_button_press (nothing on
    // the keyboard path reads the candidate). The pointer-side
    // per-branch clears (the on_button_press top-of-frame clear, the moved-drag
    // clears, the force-end finalizer's clear) stay: they own the pointer half of the
    // lifetime; this owns the keyboard half. THE ONE EXCEPTION: a pair
    // member's selector whose value stands is no act and returned above,
    // clearing nothing (a tap on a member shown lit never arrives:
    // ui_key_tap).
    app.double_click = DoubleClickCandidate{};
    // THE A/B AUDITION IS HANDS-OFF (architect 2026-10-28; the rule at
    // end_audition_for_press's declaration): a bound chord ends a standing act
    // here, ahead of every gate below. THE TWO
    // EXCEPTIONS are bare Space and Shift+Space, the only bound Space chords
    // (chord_is_bound): their own dispatch forks on the standing act and
    // takes its stop side — toggle_playback reading `phase != Idle` as
    // transport-live, GuiAbAudition::start routing into the stop body — so
    // ending it here would turn Space into a launch and Shift+Space into a
    // restart.
    if (key != GuiKeys::Space &&
        chord_is_bound(key, mods, app.history_mode.active))
        end_audition_for_press();
    const bool ctrl  = mods.ctrl;
    const bool shift = mods.shift;
    const bool alt   = mods.alt;

    // THE MODAL PROMPT (the chrome's own dialog, architect 2026-11-29;
    // modal_page_stands, app_state.h) OWNS INPUT WHILE ACTIVE, AND ITS
    // ANSWERS ARE ITS ONE ROAD (architect 2026-10-30: the roster and the
    // editors' keys are the two producers of every key, and neither reaches a
    // standing prompt — an editor's keys arrive only under an editor, which
    // every prompt's raise finds absent or takes down first,
    // GuiPrompt::request_close, and the roster's tap
    // is refused under it: ui_key_tap's question veil). The Answer command (input_ui_commands.cpp)
    // reaches activate_response. This gate consumes whatever key could still arrive, so marker
    // edits / playback / viewport keys cannot sneak in while the prompt is up.
    // THE PLATFORM'S CLOSE (BACK) over a standing prompt is ignored:
    // request_close refuses re-entry while the question stands.
    if (app.prompt.active) return;

    // THE PROGRESS MODAL IS MODAL THE SAME WAY (architect 2026-10-14,
    // AppState::BatchProgress; every commanded render under it, architect
    // 2026-12-08), ranked directly under the prompt (a close
    // request's unsaved-work question can stand over a running render) and
    // above every other gate — no list owner or editor stands beside it. ITS ONE ROAD IS
    // ITS CANCEL BUTTON (the render's cancel road, cancel_batch_progress — the
    // render cancel's own act); no key reaches it (the prompt's reasons, the
    // roster's tap refused under it at roster_arm_veiled), so this gate consumes whatever could,
    // and authoring stays locked for the run's whole length. The
    // platform's close (platform_android.h's set_on_close) is the quit
    // road, and over a running render it asks the unsaved-work question (or
    // proceeds), request_close taking nothing down that the progress modal
    // owns.
    if (app.batch_progress.active) return;

    // THE OVERLAYS — THE RENDER PLAYER (2026-08-28), THE SCORE VIEWER
    // (2026-10-26) AND THE PICKER (2026-08-28: the project picker, the
    // settings page and the value list it swaps in, the trim presets list,
    // the BPM form) — ranked under the prompt (the player's load
    // confirmation, the picker's reopen and the viewer's Reset are prompts
    // and outrank them); at most one stands. While one stands ITS ROUTER IS
    // THE WHOLE VOCABULARY, and the vocabulary is its opener's chords
    // (architect 2026-10-30: no keyboard stands under an overlay, and the
    // roster tap its veil admits is the opener's, run_roster_key; the routers' contracts are at their
    // declarations). No key meets an overlay's own row press or scrub, the
    // touch window having one owner (the statement below at the gestures).
    if (app.render_player.active) {
        route_render_player_key(key, mods);
        return;
    }
    if (app.score_viewer.active) {
        route_score_viewer_key(key, mods);
        return;
    }
    if (app.picker.active) {
        route_picker_key(key, mods);
        return;
    }

    // THE NO-PIECE GATE (no_audio_to_dispatch_on, app_state.h), ITS TWO
    // STATES. A SET BEFORE ITS LOAD HAS INSTALLED THE AUDIO: the open's
    // presentation hold spans that whole state (platform.h's head: armed
    // before the set's run() and released only after its load), and its key
    // hook drops every platform press before this body runs (run_project's
    // hook block, main.cpp); a chrome key's tap is dropped at its own hook
    // (the UI command hook's hold term), and the car's roads at theirs. So
    // no key reaches this gate there, which consumes whatever could and
    // raises no card (the type rule). A close request made during the
    // blocking load (platform_android.h's set_on_close) is read when run()
    // resumes after it. A SESSION WITH NO PROJECT (architect 2026-12-09;
    // no_project_at_rest, app_state.h, the state's one statement) stands
    // released, and two kinds of key arrive: THE TAPS OF THE TWO KEYS THAT
    // LIVE THERE, Open and Settings, each its table chord
    // (no_project_admits_chord), which pass to their own arms below — each
    // opens a page that needs no piece — and AN EDITOR'S OWN KEYS (a device
    // key's line editor off the settings page, a dropped file's Name
    // dialog), which pass to the editor gate and the editor blocks just
    // below, where the editor consumes them. Every other chord is consumed
    // here in silence: its key is published greyed, so no tap spells it.
    if (no_audio_to_dispatch_on(app, audio.total_frames())) {
        if (!no_project_at_rest(app)) return;
        if (!keyboard_modal_editor_active() &&
            !no_project_admits_chord(key, mods))
            return;
    }

    // KEYBOARD-MODAL EDITOR GATE. While ANY editor is open — the
    // single-State one (the settings line, the trim preset's name and the
    // BPM form's line) and the top-strip flag editor
    // (architect 2026-07-28) — only the keys
    // the editor itself consumes (Esc and Enter) get through
    // (modal_editor_key_blocked); everything
    // else — playback, navigation, zoom, mode toggles, tab switches,
    // undo/redo, marker / trim chords, the Ctrl+Alt render chords, and
    // Ctrl+S (NO HATCH, 2026-10-25) — drops HERE, SILENTLY, so no
    // authoring or view change can happen while an edit is up. Admitted keys
    // route through the editor blocks below.
    // This gate is what makes an unbound chord STRUCTURALLY inert rather than
    // merely unlisted: nothing downstream can see it, so nothing downstream can
    // tear an edit down on its way to a command that does not exist.
    // THE POINTER IS VEILED BY THE SAME PREDICATE (2026-10-25; an act
    // that takes the keyboard is a modal — keyboard_modal_editor_active's
    // declaration names every reader). The playback stop rides no predicate
    // at all: each modal surface spells its own at its open site, every
    // editor's open included (architect 2026-11-20;
    // stop_playback_for_modal_open).
    if (keyboard_modal_editor_active() &&
        modal_editor_key_blocked(key, mods)) {
        // A BOUND CHORD UNDER ANY MODAL IS SILENT (architect 2026-10-25:
        // "chords are used with the laptop, and I'm not using the laptop for
        // authoring … silence"): the editors answer a chord they do not own as
        // the prompt and the progress modal do — consumed, nothing said.
        return;
    }

    // The top-flag editor owns the keyboard while active. Only its own editor
    // keys pass the gate above, so
    // this block cannot see a command, and it consumes every key it is handed
    // (route_modal_editor_key answers true throughout, NO HATCH).
    if (text_editor::is_active(app.top_flag_editor)) {
        if (handle_top_flag_editor_key(key, mods)) return;
    }

    // Settings-prompt editor (`;` opener). Same shape as the flag-editor
    // block above. The two editors are mutually exclusive in practice
    // because the flag editor's block returns early while it owns the
    // keyboard, so a stray `;` can't open settings over a live flag
    // edit.
    if (text_editor::is_active(app.settings_editor)) {
        if (handle_settings_editor_key(key, mods)) return;
    }

    // (THE EDITOR BLOCKS ABOVE OWN BARE RETURN AND ESCAPE ALONE
    // (text_editor::classify_key): the field's copy and paste are the
    // system's own text controls, which send no key here. Ctrl+C binds
    // nothing (2026-10-14): the resolved value's copy is Ctrl+Shift+J,
    // beside Ctrl+J's jump in the ordinary dispatch below —
    // is_copy_value_key, gui_input.h.)

    // THE DRAG-MODAL STATEMENT. NO KEY ARRIVES DURING A POINTER GESTURE, and
    // so this dispatch keeps no drag gate (architect 2026-10-30: the roster
    // and the editors' keys are the two producers of every key). THE PROOF IS
    // THE TOUCH WINDOW'S ONE OWNER (GuiInputCore::touch_down, input_core.cpp):
    // a gesture is the first contact's, and a second contact landing while it
    // stands — Pointer, Region, a pen-side Nav — is ignored whole, never
    // routed. A chrome key's tap is refused
    // while a contact is down (ui_key_tap's door), and an editor's keys
    // arrive only under an editor, whose veil swallows every press. None can
    // be delivered while another contact owns a gesture, so every gesture below
    // runs from its press to its release with no key in between. The car's
    // two roads are not keys and can land mid-gesture; they ask the gesture
    // question themselves (keyboard_owned_by_pointer_gesture,
    // run_undo_redo_without_key, car_play_refused_by_key_gates).
    //
    // POINTER GESTURES HAVE NO CANCEL (architect 2026-07-29). The rule, stated
    // once here; every gesture struct and release body carries only its
    // own class plus a pointer back:
    //   * RELEASE ENDS THE GESTURE AND WHAT STANDS STANDS — the release body
    //     commits: the proposed marker position, the trim as swept;
    //   * BUTTON-LOST ENDS IT THE SAME WAY (the !primary_button_held arms in
    //     on_motion all route to the release bodies);
    //   * UNDO IS THE MITIGATION — a drag implies "I am ready to commit", and the
    //     entry each release path pushes is what takes it back. Trim is the one
    //     gesture with no undo entry to offer, which is trim's standing
    //     history-less ruling, not a cancel gap.
    // So no gesture captures pre-gesture bystander state anywhere: there is
    // nothing to restore.
    // main.cpp's resize and close callbacks END the gestures through their
    // release bodies (finalize_active_drags, input_pointer.cpp) before the
    // close flow, so nothing is left live under the prompt to commit on a later
    // motion if the prompt is dismissed.
    // THAT A WINDOW RESIZE OR A CLOSE MID-DRAG THEREFORE COMMITS the gesture is
    // ARCHITECT-ACCEPTED (2026-07-29: "not a real use case - do whatever is easiest
    // to code and has least loopholes"), and the ruling is the reason to keep this
    // shape rather than grow a third behaviour for it: routing every force-end
    // through the SAME release bodies is both the least code and the fewest
    // loopholes, since no path can then leave a gesture half-ended.
    // The touch window's one owner is why no downstream hotkey needs a drag
    // guard of its own: Tab, undo, `t`, and the rest never see a key
    // mid-drag. The gestures it covers are keyboard_owned_by_pointer_gesture's
    // members — the marker, VALUE and TEMPO drags, the region drag, a trim flag's
    // press (architect 2026-12-03), the one nav drag and its pending click (scroll_drag, whose deferred click
    // reads playback state at the release) and the marker flag's pending
    // press — and none of them can meet a key between its press and its
    // release.

    // THE `h` HISTORY MODE — its own keys. Placed HERE, directly over the
    // read-only gate, and the position carries two facts rather than being a
    // convenience.
    //
    // (1) EVERY ENTRY REFUSAL THE MODE NEEDS HAS ALREADY RUN. A prompt,
    // loading-or-absent audio and any of the
    // keyboard-modal editors all swallow the press above this line (and no key
    // meets a live pointer gesture at all), so `h` cannot open the mode in any
    // of those states and no predicate is re-tested here to say so. The full
    // statement is at handle_history_mode_key.
    //
    // (2) THE READ-ONLY BIT IS IRRELEVANT TO THE MODE, and being above that gate
    // is what makes it so: the mode gates by itself, in both tabs and both
    // views, so the mode's whole vocabulary never meets the read-only allowlist
    // and needs no entry in it. A locked tab reads history exactly as a writable
    // one does — it is a viewer either way. (The read-only allowlist happens to
    // admit the same navigation shapes anyway, but that is its own answer for
    // its own reason, not a dependency of this one.) THE ITERATION HALF OF THE
    // LOCK IS THE ONE THING THAT DOES REACH THE MODE (2026-09-10), and this
    // position is why it is spelled at the mode's own ENTRY arm rather than in
    // either allowlist: the view's acts push history, so opening it under a lit
    // lamp refuses with the lock's card, while the CLOSE edge stays ungated.
    // THE VIEW'S ALLOWLIST IS NOT ASKED HERE (architect 2026-10-30): every
    // key that reaches the view is a roster tap, and a key whose chord
    // the allowlist refuses wears the grey (history_mode_disables_button,
    // the allowlist's one reader), its tap dropped at the door — and every
    // modifier twin a lit button can spell is admitted or the mode's own
    // (the account is at history_mode_key_blocked). So a refused chord
    // never arrives, and the press that does falls to the ordinary dispatch.
    if (handle_history_mode_key(key, mods)) return;

    // THE AUTHORING LOCK'S KEYBOARD GATE, and it is ONE GATE FOR TWO LOCKS
    // (2026-09-10): a permitted-keys allowlist that filters out every
    // AUTHORING chord — the marker stores and the engine settings are what the
    // read-only lock protects (architect 2026-08-07), and the whole UNDO
    // DOMAIN is what the ITERATION lock protects (architect 2026-09-10) —
    // while admitting navigation, playback, view-switching, the bare-o
    // toggle-off escape chord, and THE BAND, THE SAVE AND THE RENDER. Runs when the active tab's ViewState carries read_only =
    // true OR grid iterations stands (authoring_locked, app_state.h).
    //
    // THE LIST BELOW IS THE READ-ONLY ONE. The iteration lock's is that list
    // MINUS THE COLUMN SWITCH — the four absolute view selectors, bare
    // 1 / 2 / 3 / 4, which run the S/T and column chokepoint BODIES and so
    // carry the column with them (the selectors are the axis's only road);
    // the mode is lit for the column you are in —
    // MINUS THE TWO PAIRED MARCHES, Ctrl+Tab and Ctrl+Shift+Tab (architect
    // 2026-09-10; both directions 2026-11-24; the
    // ruling's reason at iteration_lock_key_blocked's header; the tab pair's
    // bare 5 / 6 stay admitted in every state, the two tabs sharing both
    // stores) — MINUS BARE `o` ON A WRITABLE TAB, the
    // read-only toggle's lock direction (architect 2026-09-10; narrowed
    // 2026-10-13: the padlock cannot lock the tab the lamp stands lit on, and
    // its unlock is admitted) —
    // AND PLUS FIVE ADMISSIONS: bare `i` (the off edge must always be
    // reachable; the BPM opener, Ctrl+B, is no exit — the architect ruled
    // its own swap-the-mode exit out, 2026-09-10, and the base list refuses
    // it),
    // Up/Down and Return WITH A BOUND AXIS ADDRESSED (the bound cells are the
    // mode's own authoring surface), Ctrl+Z and Ctrl+Shift+Z (admitted not to
    // act but so their own arm can card the sentence that names undo),
    // Ctrl+Shift+N (the tie, bracket state alone) and bare `[` (the value
    // drag lamp, admitted for its own card). THE CLIPBOARD COPY bare P is no
    // delta: the read-only list admits it itself (architect 2026-11-17),
    // the two PASTES, Ctrl+P and Ctrl+Shift+P, refused by both. That
    // list has ONE owner, iteration_lock_key_blocked (input_key_dispatch.cpp),
    // written as this one's complement plus its deltas rather than as a second
    // copy. BOTH LISTS ARE ASKED, the two locks composing on a locked tab
    // reached by a switch under the lamp (the fork below states it). BARE `h`
    // IS REFUSED UNDER
    // THAT LOCK TOO and is not on either list:
    // the history vocabulary is claimed a dispatch above this gate, so the
    // view's entry arm carries the refusal.
    //   - Bare o                 → toggle read-only off (escape chord).
    //                              THE ITERATION LIST SUBTRACTS ITS LOCK
    //                              DIRECTION (2026-09-10; 2026-10-13): the
    //                              padlock cannot lock the tab the lamp
    //                              stands lit on
    //   - Space (no mods)        → playback toggle
    //   - Left/Right (bare)      → playhead step, and ONLY with an
    //                              EMPTY selection (the waveform lane): with one
    //                              the same press also carries the marker — the
    //                              marker-lane position nudge — which
    //                              is authoring and drops here
    //                              (playhead_in_marker_lane)
    //   - Home/End (bare or      → playhead to trim region bounds (bare)
    //     Shift)                   or to the piece's ends (Shift, 2026-10-24)
    //   - c (no mods)            → focused-marker jump (when present) +
    //                              working zoom; with no focused marker,
    //                              working zoom centered on the playhead;
    //                              arms the hold posture
    //   - r (no mods)            → toggle the restrict lamp (toggle_restrict)
    //   - 1/2/3/4 (no mods)      → the absolute selectors, one axis each
    //                              (Source / Target / Warp / Phase Reset), the
    //                              ONE road onto the two view axes: 1 / 2 the
    //                              S/T chokepoint switch_active_audio_view_to,
    //                              3 / 4 the column entry
    //                              GuiActiveViews::select_active_markers_view
    //   - 5/6 (no mods)          → switch A/B tab (the other escape), the
    //                              tab pair (2026-11-24); the key for the
    //                              tab standing returns at on_key's head
    //                              (2026-12-01)
    //   - Tab/Shift+Tab          → cycle marker focus, the landing's camera
    //                              the landing owner's (Viewport::land_subject)
    //   - Ctrl+Tab /             → march paired tabs in lockstep, forward /
    //     Ctrl+Shift+Tab           back, a round trip ending on the starting
    //                              tab (the walk keys' holds, 2026-11-24)
    //   - Ctrl+O                 → the Open project picker (2026-08-28). It
    //                              authors nothing: it lists the projects, and
    //                              choosing one reopens the program around
    //                              another project rather than writing into
    //                              this one. Bare `o` above is the other act
    //                              on the letter, not this one's other half
    //   - Ctrl+S                 → the save (2026-08-07). It writes the state
    //                              the tab already holds and authors nothing —
    //                              and the close prompt's Save answer, which sits
    //                              above this gate, always did save from a
    //                              locked tab through the same owner
    //   - Ctrl+Alt+R,            → the renders (2026-08-07): the Render key's
    //     Ctrl+Alt+Shift+R          tap and hold, every row of the table at
    //                              handle_render_dispatch_keys' head. A render
    //                              READS the authored state
    //   - Shift+T (no ctrl/alt)  → the trim maximizer, Reset Trim (2026-08-07;
    //                              PRESETS' hold). Trim is BAND, view state,
    //                              not content
    //   - l (no mods)            → the render player (2026-08-28): it plays
    //                              a rendered wav and authors nothing; its
    //                              one authoring act, Load in place, refuses
    //                              inside the player on a locked tab
    //   - Shift+L (no ctrl/alt)  → the delete of every batch folder, the
    //                              Play Renders key's hold (architect
    //                              2026-12-18): its renders are output, no
    //                              authored state, as the player's own
    //                              deletes are on a locked tab
    //   - ' (no mods), OUTSIDE  → the same render player (2026-09-01), the
    //     the `h` view              same act on a second key: the state selects
    //                              which act the chord is, so the gate asks the
    //                              mode bit the dispatch below asks. INSIDE the
    //                              view the chord is the LOAD and stays blocked
    //   - ; (no mods)            → the settings page (2026-10-21, the page
    //                              2026-10-28): the lock governs the keys, not
    //                              the surface — a row opens its value's
    //                              sub-page (or a value list), and its keys,
    //                              the device keys alone, commit on a
    //                              locked tab (no piece key is typed there
    //                              since 2026-12-09)
    //   - P (no mods)            → the phase-reset copy (architect
    //                              2026-11-17): the selected run's
    //                              resets into the session clipboard, no
    //                              store written; its two pastes stay blocked
    // Authoring-mutation chords are BLOCKED at this gate, not admitted for a
    // deeper refusal: the marker / tempo / phase-reset drop / nudge /
    // status-toggle chords, Delete, `i`, `'` in the `h` view, the
    // phase-reset propagate's two pastes (Ctrl+P, Ctrl+Shift+P),
    // and undo/redo (Ctrl+Z / Ctrl+Shift+Z) all drop here. (`;`, THE SETTINGS
    // PAGE, IS ADMITTED (2026-10-21) — the lock governs the keys, not
    // the surface, the 2026-09-04 rule: a row opens the settings editor (or
    // a value list, whose rows write device keys alone), and no key the
    // editor writes is the piece's authored content — the device keys and
    // the score's folder, since the piece's four typed keys left,
    // 2026-12-09.) This gate is the ONLY
    // read-only guard on the keyboard path, and trim's pointer gestures carry
    // none (trim is band, view state: architect 2026-08-07). The deeper
    // checks each cover a
    // surface it cannot reach — do_undo / do_redo's target-tab peek (the
    // ACTIVE tab is writable but the top history entry targets the other,
    // read-only tab; this gate tests only the active tab), and the per-gesture
    // pointer AUTHORING guards (a pointer gesture never passes through on_key —
    // the ONE pointer surface that does is the redesigned buttons, which
    // dispatch their chord through on_key precisely so this gate applies to
    // them unchanged: Undo and Redo drop here in a locked tab exactly as their
    // keys do, while Save and Render pass exactly as theirs do). Full
    // rationale at read_only_key_blocked in input_key_dispatch.cpp.
    // THE LOCK IS ONE LOCK WITH TWO REASONS (architect 2026-09-10, the
    // iteration lock; the composed predicate is authoring_locked, app_state.h,
    // which the faces read — here each half spells its own bit, so the pair is
    // not asked twice). The READ-ONLY half is the per-tab bit and its
    // allowlist is read_only_key_blocked below; the ITERATION half is grid
    // iterations standing, whose allowlist is that one plus the bound cells
    // (iteration_lock_key_blocked, input_key_dispatch.cpp, where both deltas
    // are stated).
    //
    // THE TWO REASONS COMPOSE AND READ-ONLY RANKS FIRST (architect
    // 2026-10-13: the lamp lights on a writable ACTIVE tab whatever the other
    // tab's bit, so a tab switch under it can stand on a locked tab; the
    // account is at authoring_locked, app_state.h). The verdict drops a chord
    // either list drops — the wider list carries the read-only refusals, the
    // iteration list delta (a), which read-only admits — and the card names
    // the read-only lock whenever its list is the one that said no: on a
    // locked tab that is the reason the user can fix there. THE OFF EDGE IS
    // NEVER EATEN: bare `i` under a lit lamp is the wider list's own
    // state-dependent admission (is_iteration_off_edge, read_only_key_blocked)
    // and the iteration list admits it too, so the lamp goes out from either
    // tab. The iteration side's other admissions (the bound axis, the undo
    // pair, the tie, bare `[`) stay refused on a locked
    // tab, the wider list eating them as it does with the lamp dark.
    if (authoring_lock_refuses_chord(key, mods, /*read_only_act=*/nullptr)) {
        // THE LOCK SAYS SO, AND THE CARD NAMES THE ACT (architect 2026-10-30:
        // a card never names a key): "<Act> is not available on a read-only
        // tab", said for a chord this product BINDS and for no other, and only
        // where the caller knows the act's name — the car's undo / redo road
        // (WHO REACHES IT, below: this road never meets the read-only
        // sentence, so it passes no act and that half drops in silence). The
        // sentence is kept over a bare "This tab is read-only" because it
        // names what was pressed, which is what the user is looking for after
        // a press that did nothing. THE ENGLISH IS read_only_act_card's
        // (notifications.h) and not this site's: the English has one owner
        // beside its knowing siblings (kTabReadOnlyCard, notifications.h).
        //
        // THE UNBOUND CHORD THIS GATE ALSO MEETS IS SILENT.
        // read_only_key_blocked is the COMPLEMENT OF AN ALLOWLIST, so it
        // answers true both for a bound authoring chord the lock is holding
        // back AND for a chord that binds nothing at all (bare `5`, an unbound
        // modifier decoration), and a bare "This tab is read-only" would state
        // a WRONG CAUSE for the second. THE UNBOUND-KEYS RULING (architect
        // 2026-08-30: bound keys either show an effect or a card, so an
        // unbound key is identified by its silence) answers the chords bound
        // NOWHERE, and THE MODE TERM (architect 2026-09-01) the chords bound
        // nowhere IN THIS STATE: the `h` view's own seven shapes — bare `g`,
        // bare `u`, bare `v`, bare `,`, bare `.` and the two shifted walk
        // jumps — are the view's vocabulary and no part of a locked tab's, so
        // outside the view they take the same silence a writable tab gives
        // them. The two
        // OWNER LINES that make them the view's alone are
        // handle_history_mode_key's mode return (input_key_dispatch.cpp) and
        // the revert arm's own mode test (input_handler.cpp, below this gate);
        // the inventory that reads them is chord_is_bound (gui_input.h), and
        // this gate's MEMBERSHIP — what it blocks — learns nothing and stays
        // the chord's alone.
        //
        // SO WHAT REMAINS IS A SENTENCE ABOUT A CHORD THAT REALLY WOULD HAVE
        // ACTED, OR CARDED ITS OWN REASON, ON A WRITABLE TAB IN THIS SAME
        // STATE. Where the act would ALSO have refused for its own reason —
        // bare `s` on an occupied place, `i` in the P column, a verb with no selection — the
        // lock still speaks, because the lock is the OUTERMOST STATE (a mode
        // entered on purpose, exactly as the `h` view is) and both refusals are
        // true; the ruling's target is the chord that MEANS NOTHING in the
        // state, not the chord that means something and is refused twice. Two
        // standing precedents say the same thing: the faces compose
        // `!read_only && <the act's own predicate>` with the lock first, and
        // ONE CARD PER PRESS raises at the outermost site that has the reason.
        //
        // No membership list of the authoring chords forks the sentence: it
        // would be a second spelling of the bindings, and its drift would lie.
        // (chord_is_bound is a spelling of the BINDINGS' EXISTENCE, not of the
        // lock's allowlist — it decides whether a card is owed, never which
        // cause is named, so its drift costs a missed card and never a wrong
        // one.)
        //
        // WHO REACHES IT (the roster and the editors' commands the two
        // producers of every key, the editors' keys never reaching
        // this gate): a GREYED button never does, its press being consumed at
        // ui_key_tap's as-published gate (the grey IS the message), and
        // every button whose chord — or any modifier twin it can spell — the
        // READ-ONLY list drops greys on that same lock (redesign_button_
        // enabled's read-only arm, the mirror at read_only_key_blocked's
        // head), so the roster never meets the read-only sentence here. Two
        // producers still do: THE CAR'S Previous / Next at rest on a locked
        // tab, which build Ctrl+Z / Ctrl+Shift+Z in run_undo_redo_without_key and take
        // the read-only card naming Undo or Redo, and the ITERATION sentence's
        // lit buttons whose long-press twin the iteration list refuses: the
        // two marches, Ctrl+Tab and Ctrl+Shift+Tab, which it subtracts (Next
        // and Previous Marker, architect 2026-11-24), and the label
        // paste (2026-11-10), Shift+Return, off the Open Text Editor
        // key lit on a bound axis (the list admits the plain Return there
        // alone). The bare literal kTabReadOnlyCard stays the
        // word of the sites that KNOW THEIR ACT and say the tab instead (its
        // readers at notifications.h).
        //
        // AND THE CARD FORKS ON THE REASON AT THIS ONE SITE (architect
        // 2026-09-10), on the REASON THAT ACTUALLY STOOD — the read-only
        // list first where both stand (2026-10-13, the fork's own note
        // above). The
        // read-only sentence names the act for the reason
        // above — this gate drops unbound chords with bound ones, so it has to
        // say which it ate. THE ITERATION SENTENCE NAMES THE WAY OUT INSTEAD
        // (kIterationLockCard, app_state.h — "Turn off grid iterations
        // first"): the mode is one the user turned on deliberately and can see
        // (the lamp is lit, the bound cells are painted), so one clause
        // answers it, and naming the act would add nothing the press did not
        // already say. chord_is_bound gates BOTH halves, for its own reason:
        // an unbound press is identified by its silence in every state.
        // (Ctrl+Z and Ctrl+Shift+Z are NOT answered here under the iteration
        // lock — the allowlist admits them so their own arm can say
        // kIterationLockUndoCard / kIterationLockRedoCard, which name the act
        // a user pressing undo is asking about.)
        // THE VERDICT AND THE CARD ARE authoring_lock_refuses_chord's (defined
        // below on_key), the one body this gate and the car's undo / redo road
        // (run_undo_redo_without_key) both ask.
        return;
    }

    // KEYBOARD AUTHORING ASKS NO AUDIO VIEW: both columns author in both
    // audio views (the phase-reset column architect 2026-10-12, the warp
    // column 2026-12-24; the rule's one statement at
    // horizontal_gesture_warps, app_state.h), so no handler below gates on
    // the view beside the read-only check above. THE ONE FORK ON THE VIEW is
    // bare Left / Right's marker-lane branch on the warp column, whose press
    // is placement in source view and the warp in target view. An act that
    // edits the warp store in target view carries the re-warp and re-land
    // tail in its own op (the contract at the head of warpmarkers_ops.cpp).

    // THE TWO AXES ARE REACHED THROUGH THE FOUR SELECTORS BELOW ALONE — the
    // keys and the chrome's two view pairs. (Bare 5 / 6, the tab pair
    // behind them, are the tab family's, handle_tab_switch_keys; architect
    // 2026-11-24.)

    // BARE 1 / 2 / 3 / 4 ARE THE SELECTORS, ONE AXIS EACH (architect
    // 2026-10-14, the chrome's two radio pairs): `1` is Source and `2`
    // Target (the audio view, the markers view untouched), `3` is Warp and
    // `4` Phase Reset (the markers view, the audio view untouched); the view
    // is the product of the two, both columns pairing with both audio views.
    // Each names a VALUE, and THE KEY FOR THE VALUE ALREADY STANDING NEVER
    // REACHES THIS ARM (architect 2026-12-01; on_key's head returns on it,
    // selector_names_standing_value), so every press here moves its axis to
    // the value it names. The chrome's pairs dispatch the four keys, so the
    // buttons and the keys are one rule by construction.
    //
    // COMPOSED, NEVER RE-SPELLED: each axis is applied by its own chokepoint —
    // switch_active_audio_view_to for S/T and
    // GuiActiveViews::select_active_markers_view for the column — the press
    // handing each the value it names, which never stands already, so the
    // S/T chokepoint's same-view no-op and the column's differs-test are
    // guards a press never meets, kept as each body's own spelling. Every invariant those two
    // own therefore arrives by construction: the target-view entry validation and
    // its error notice, the domain translation of viewport / playhead / zoom,
    // the flag editor teardown and the iter wipe, the selection clear, the
    // coincidence auto-select (the column entry's; the audio switch runs none
    // of its own, the act's end seating it, settle_selection_on_playhead;
    // auto_select_marker_at_playhead), and the synchronous plate rebuild.
    // There is no third view-switch route to keep in step with the other two.
    // A refused target entry (the tripwire class, unreachable from
    // program-written input, silent on screen) leaves the view as it was.
    if ((key == GuiKeys::Digit1 || key == GuiKeys::Digit2 ||
         key == GuiKeys::Digit3 || key == GuiKeys::Digit4) &&
        !ctrl && !shift && !alt) {
        // THE ITEM A SOURCE / TARGET SWITCH CARRIES in the `h` view: the
        // index the view's focus holds before the switch (-1 outside the view
        // and with no focus), handed to the auto-select below.
        int carried = -1;
        if (key == GuiKeys::Digit1 || key == GuiKeys::Digit2) {
            carried = app.history_mode.focus;
            // AND THE CANVAS COLUMN SLIDES VERTICALLY TO THE VIEW ENTERED
            // (architect 2026-12-03; canvas_scroll.h's THE SLIDE): asked
            // here, after the switch, the act itself at once as ever — the
            // pair's key one of the roads into the switch that slide (the
            // rule's WHICH SWITCHES SLIDE, the list). A refused target entry
            // leaves the view standing and asks nothing.
            const char left = app.active_audio_view;
            switch_active_audio_view_to(key == GuiKeys::Digit1 ? 'S' : 'T');
            slide_view_switch(left);
        } else {
            active_views.select_active_markers_view(
                key == GuiKeys::Digit3 ? 'W' : 'P');
        }
        // INSIDE THE `h` VIEW THE SWITCH FLUSHES ITS OWED REBUILD (2026-10-13):
        // the rebuild's history arm replaces app.history_mode.flags with the
        // entering column's list, and a later key of the same drain (Tab's
        // cycle, Center, Revert) reads that list, so it must be the entering
        // one before this press returns — one rebuild per press. Outside the
        // mode nothing reads the rebuild's output at event time, so the
        // pre-paint hook pays it. AND OVER THAT LIST THE ITEM ON THE
        // PLAYHEAD IS SELECTED (architect 2026-12-07;
        // auto_select_history_item_at_playhead): each chokepoint has cleared
        // the view's pair and left the playhead where the switch puts it, and
        // this arm is the view's one road into either (the allowlist admits
        // no other chord that reaches them), so the rule stands here once,
        // after the list it reads. A Source / Target switch hands it the item
        // the view's focus held, on which the switch has landed the playhead
        // (switch_active_audio_view_to; architect 2026-12-07), so that item
        // stays selected, a later member of a stack included; the Warp /
        // Phase Reset switch hands none, its list being another.
        if (app.history_mode.active) {
            paint_handler.flush_owed_waveform_rebuild();
            auto_select_history_item_at_playhead(app, audio, viewport, carried);
        }
        return;
    }

    // Bare `o` toggles the active tab's read-only flag. Always admitted
    // by the read-only allowlist above (the locked-out user must be
    // able to unlock) and REFUSED BY THE ITERATION ONE (architect
    // 2026-09-10): the padlock cannot lock a tab under a lit lamp, because
    // that state would leave the mode's own cells refusing with the TAB's sentence
    // and bare `i` — off the read-only list — unable to put the lamp out. The
    // refusal is the gate's, on kIterationLockCard, with the chrome's Read-Only
    // key greyed beside it (iteration_lock_greys, app_state.h); nothing
    // here forks, the chord never arriving under a lit lamp.
    // Pure view-state mutation: not undoable, not dirty;
    // silently persisted on the next Ctrl+S — WHICH THE LOCKED TAB CAN RUN
    // ITSELF (2026-08-07: the save authors nothing, so it is on the allowlist),
    // so a tab locked here reaches disk without an unlock and without a trip to
    // the other tab. THE TAB'S PADLOCK IS THE WHOLE VISIBLE CUE.
    // The write and the damage that goes with it live in set_tab_read_only
    // (its contract is at the declaration, input_handler.h), and this road
    // is its one caller.
    if (key == GuiKeys::O && !ctrl && !shift && !alt) {
        set_tab_read_only(app.active_tab_view,
                          !active_view_state(app).read_only);
        return;
    }

    // THE WHOLE ESC STORY (architect 2026-10-30): BARE ESC IS THE EDITORS'
    // ALONE. Its one producer is the chrome's editor cancel (the EditorCancel
    // command, input_ui_commands.cpp), sent only while an editor owns a text
    // session, so every Esc arrives under an editor and its one place is THE
    // EDITORS' OWN ROUTE (route_modal_editor_key), which closes / cancels the
    // edit. No roster button spells Esc, so no Esc reaches this line, and
    // every surface that answered it outside the editors answers its own
    // buttons instead: the prompts and the progress modal their answers,
    // the overlays their opener keys and, where the overlay has no scrub,
    // their Close or Cancel (the rule at kModalCancelLabel, app_state.h), a running
    // render the progress page's Cancel, a card its own dismissal.

    // (QUIT has one road, the platform's close request (platform_android.h's
    // set_on_close), GuiPrompt::request_close through on_window_close; no
    // key spells it.)

    // CTRL+O — THE OPEN PROJECT PROMPT (architect 2026-08-28). This is the
    // one spelling the convention allows it: bare `o` is the
    // read-only toggle, and the two are neighbours on a letter rather than two
    // halves of one act. It is a
    // HOTKEY and so acts at the PRESS; ctrl-exact through the shared predicate
    // the read-only allowlist reads, so Ctrl+Shift+O stays the strict rule's
    // consumed no-op. An act on the session as a whole, and the placement is
    // free: every state that must refuse the picker refuses it ABOVE this line
    // (a standing prompt, the player's and the picker's own routers,
    // loading-or-absent audio, any
    // keyboard-modal editor) or inside the opener's own body, which is the
    // road the chrome's Open Project key takes and carries the gates for
    // both. Nothing
    // is restated here. THE `h` VIEW IS NOT ONE OF THOSE STATES (architect
    // 2026-08-29, "admit both"): its allowlist ADMITS this chord,
    // so the Open Project key stands lit in the view and the picker opens over
    // it.
    if (is_open_project_key(key, mods)) {
        open_project_picker();
        return;
    }

    // CTRL+ALT+O — REVERT (architect 2026-09-13): reopen the CURRENT
    // project from disk, discarding unsaved changes and the undo history. It
    // sits beside Open, the other act on the session as a whole, and the
    // placement is free on the same terms as Open's: every state that must
    // refuse it refuses it ABOVE this line (a standing prompt, the render
    // player's, the score viewer's and the picker's routers, each consuming
    // it — no opener's hold under its own page, architect 2026-12-18 — the
    // loading gate, any keyboard-modal editor) or inside
    // the act's own body. The `h` view and both locks ADMIT it (their
    // allowlists name the shared predicate). Ctrl+alt-exact through that
    // predicate (is_revert_project_key, gui_input.h).
    if (is_revert_project_key(key, mods)) {
        revert_project();
        return;
    }

    // Render-trigger chords: Ctrl+Alt+R and Ctrl+Alt+Shift+R, the Render
    // key's tap and hold (the table at handle_render_dispatch_keys' head).
    // (The load-editor opener is bare `'`, handled separately below.)
    if (handle_render_dispatch_keys(key, mods)) return;

    // BARE `v` — THE HISTORY VIEW'S REVERT ACT (architect 2026-08-05; on the
    // bare letter 2026-09-01): apply the view's SELECTED diff flags
    // backwards into the live store and close the view. Outside the mode the
    // key is UNBOUND, which is what the mode test says — there is no second
    // meaning to select between, unlike Ctrl+S's.
    //
    // A BARE LETTER, on the architect's consistency principle: a modified
    // twin of the bare `h` that opens the view would read as the toggle that
    // it is not, and bare `v` carries no other meaning anywhere in the
    // product, so no cross-context clash can exist and the mode's act has the
    // letter outright. CTRL+H IS UNBOUND and takes the silence every
    // unbound chord takes (chord_is_bound, gui_input.h — the deduction rule:
    // bound keys act or card, so silence identifies unbound).
    //
    // IT IS DISPATCHED HERE RATHER THAN CLAIMED BY handle_history_mode_key, and
    // that placement is the whole gate story: this line sits BELOW the read-only
    // gate, so a locked tab drops the press exactly as it drops `'` — the lock
    // means hands off the piece's authored state, and this act writes markers.
    // (The checkpoint act differs: saving and rendering are authoring-free,
    // 2026-08-07, so Ctrl+S runs from a locked tab.) The mode's allowlist above
    // admits the key (and only while there is a subject to revert), which is
    // what lets it reach here at all; the act's own body owns everything past
    // that. history_mode_owns_key's bare list is `h`/`u`/`g`/Home/End/`c` and
    // names no `v`, so the key falls past the mode's own arm to this line.
    //
    // BARE-EXACT.
    if (app.history_mode.active && !ctrl && !shift && !alt &&
        key == GuiKeys::V) {
        run_history_revert();
        return;
    }

    // THE VALUE PAIR (architect 2026-08-29) — CTRL+SHIFT+J copies the FOCUSED
    // marker's resolved value to the system clipboard (2026-10-14),
    // CTRL+J jumps to the marker that value came from on the OTHER A/B tab
    // (2026-09-29). They sit here, in the ordinary dispatch below the
    // read-only gate and below the mode's own claim, because both are read-only-LEGAL (the
    // allowlist admits them, so the gate above passes them through) and both
    // are refused in the `h` view by that view's allowlist, which never names
    // them. Exact through the shared predicates (gui_input.h), so these
    // arms and the allowlist cannot drift; every refusal is the act's own
    // card. The chrome's Jump to Defining Marker key dispatches Ctrl+J through
    // here at its tap, and Ctrl+Shift+J at its hold.
    if (is_copy_value_key(key, mods)) {
        copy_focused_marker_value();
        return;
    }
    if (is_jump_to_value_source_key(key, mods)) {
        jump_to_value_source();
        return;
    }
    // Space is the sole playback toggle, and it is modifier-strict — every
    // modified Space but ONE is unbound (is_play_pause_key owns that test; the
    // one is Shift+Space, the A/B audition, the arm just below this one).
    // Return is NOT a playback key; it opens the flag editor, handled
    // further below.
    if (is_play_pause_key(key, mods)) {
        // A GUI TRANSPORT PRESS, counted AHEAD OF THE REFUSAL below (the
        // count's writers and its one reader at
        // AppState::gui_transport_press_count).
        ++app.gui_transport_press_count;
        app.n2_last_space_ms = monotonic_ms();   // N2's diagnostic (the field)
        // Target-view playback gating: refuse Space-to-play while a
        // target render is in flight (current is stale by
        // definition). Space-to-stop is still honored — if playback
        // happened to be running before an edit, the trigger() helper
        // already froze it, so playback.is_playing() is false in
        // practice. The empty-target-buffer case (no successful target
        // render yet in this session) is also refused so the
        // user can't play stale source-domain samples through a
        // target-view binding. Source view falls through unchanged.
        // Both refusals write NOTHING, so a press inside the sub-tick window
        // between a natural end and the tick that deactivates the scanner
        // leaves that scanner exactly as it found it — the tick's end-of-audio
        // branch has no is_updating gate and deactivates it on its own.
        // THE PREDICATE IS GuiTargetRender::preview_ready (2026-08-26), the
        // one owner both this edge and the A/B audition's gate read.
        // A LAUNCH GATE ALONE (2026-10-28): a
        // STANDING A/B AUDITION is transport-live (the hands-off rule at
        // end_audition_for_press's declaration, which exempts this key so
        // that its own dispatch stops the act) and passes this gate to
        // toggle_playback's stop fork, in every phase — a rest, a live play,
        // or OtherFirst waiting on the other tab's unrendered preview, where
        // nothing plays and the preview is not ready. The readiness question
        // is a launch's alone; without the term the press (or the PLAY key's
        // tap, which dispatches it) would return here silently and
        // the act would go on when the preview landed.
        if (!audition_sequence_standing(app) &&
            app.active_audio_view == 'T' &&
            !playback.is_playing() &&
            !target_render.preview_ready()) {
            // The refusal is silent (architect 2026-09-04): the Play key
            // greys on this very predicate, so no tap of it arrives here
            // while the preview renders; no process line is published
            // (architect 2026-11-29, ui_snapshot.h's head). That is the
            // rule stated in notifications.h's silent list as the second
            // member of the one-dimensional class. Space
            // stays bound: chord_is_bound lists it, so this silence is this
            // rule's and not an unbinding's.
            return;
        }
        // LEAD-IN AUDITION, START EDGE ONLY (architect 2026-07-28): when the
        // phase-reset lead-in overlay has a SUBJECT, Space launches the scanner
        // kPhaseResetLeadInSamples (kN/2) output samples AHEAD of the resting
        // playhead — past the seed grain of a reset dropped at the playhead
        // (to the schedule's rounding, the accepted residue recorded with the
        // derivation: three terms scaling with the LOCAL SEGMENT SLOPE, not a
        // fixed sample count), on the instant the drop's lead-in was derived to
        // protect (the derivation at drop_phase_reset_lead_in_at_playhead,
        // phaseresetmarkers_ops.cpp) — without moving the cursor, so the stop
        // merely deactivates the scanner and the cursor it never touched is
        // exactly where it was. A non-destructive audition of the reset's
        // settled output.
        // THE PREDICATE IS THE SELECTION-STATE ONE (Selection::phase_overlay_
        // subject), never GuiPaintHandler::phase_reset_overlay_band: the band
        // layers geometry gates (area size, samples-per-pixel, sub-pixel forward
        // width, offscreen refusal) on top, so keying Space on it would let a
        // scroll or a zoom silently change what Space does.
        // The kN/2 is EXACT output-sample arithmetic. The painted band is a ±1px
        // approximation for jitter reasons and must never enter this number.
        // THE DERIVATION IS THE ONE OFFSET OWNER
        // (phase_reset_lead_in_launch_offset, selection.cpp — one owner so the
        // PLAY button's face can read the REAL launch position through
        // space_launch_would_play instead of the resting cursor alone).
        const int64_t launch_offset =
            phase_reset_lead_in_launch_offset(app, playback);
        // SPACE ALWAYS PLAYS FROM THE PLAYHEAD (architect 2026-07-30: "drop
        // the left edge launch - play issues from playhead OR scrub - user can
        // click scrub region to preview"): the trim (the model is at
        // RegionDragState, app_state.h) is no launch
        // point, and the SCRUB is the gesture for previewing it — the waveform
        // lower half's plain click, its one entry (the act runs at the
        // motionless release): click inside
        // the trim window and it auditions from there.
        // Space reads no trim bound to launch from.
        playback_lifecycle.toggle_playback(launch_offset);
        return;
    }

    // SHIFT+SPACE IS THE A/B AUDITION (architect 2026-08-26): switch to the
    // other tab, play kAuditionMs from its playhead twice, switch back, play
    // the same span from this tab's playhead twice. A hotkey, so it acts at
    // the PRESS; shift-exact (is_ab_audition_key — no ctrl, no alt, the strict
    // rule's other decorations of Space staying consumed no-ops). THE CHORD IS
    // A TOGGLE (architect 2026-08-31): a press that finds the act standing
    // STOPS it through the one stop body — the same body bare Space's fork
    // reaches — instead of refusing.
    // Every refusal is the act's own AND CARDED THERE
    // (GuiAbAudition::start, whose header holds the inventory): a dead or
    // absent device, and either tab with nothing to play from — a preview not
    // ready in target view among them. Nothing is spelled here; this site only
    // routes. The `h` view consumes the chord at history_mode_key_blocked
    // (playback is removed from the view whole and Space in neither form is
    // on its allowlist); loading-or-absent audio consumed it at the head of
    // this function; a read-only tab ADMITS it (the allowlist's
    // is_ab_audition term — it authors nothing). The play button's long
    // press arrives here through the same chord
    // (redesign_button_shift_admits).
    if (is_ab_audition_key(key, mods)) {
        // A GUI TRANSPORT PRESS, counted ahead of start()'s refusals (the
        // count's writers and its one reader at
        // AppState::gui_transport_press_count).
        ++app.gui_transport_press_count;
        app.n2_last_space_ms = monotonic_ms();   // N2's diagnostic (the field)
        ab_audition.start();
        return;
    }

    // Bare Return opens the ADDRESSED CELL'S editor on the focused
    // marker (architect 2026-09-05) — Enter being the editor's commit key,
    // the open/commit round-trip is symmetric. While any editor is open the
    // editor blocks above consume Enter first (commit), so this is reached only
    // with no editor active. Repair the focus first, then fork on
    // AppState::addressed_cell: the payload by default — every focus reached
    // by a walk, a jump, a clear or a restore is addressed there, with no
    // exception (2026-09-10: the bracket is outside the undo domain, so no
    // restore brings a bound cell back) — opens the
    // canonical-line editor, a bound cell its bound editor, each with its
    // seeded content fully selected
    // (open-selected, like every open route — the first keystroke replaces
    // it). Read-only already dropped Return at the allowlist gate above (every
    // one of these is an authoring surface). Modifier-strict: only the
    // plain, unmodified press opens an editor; Shift+Enter is the label paste, its own arm below this one
    // (2026-11-10), and every other modified Enter is unbound
    // (chord_is_bound's Return arm, gui_input.h) and matches no arm — the
    // phase-reset propagate pair is the letter P's.
    if (key == GuiKeys::Return && !ctrl && !shift && !alt) {
        selection.repair_last_selected();
        // THE WARP COLUMN IS THE PAYLOAD EDITOR'S GATE, IN EITHER AUDIO VIEW
        // (architect
        // 2026-08-24): the flag editor edits the marker's PAYLOAD — tempo,
        // label_def / label_ref, per-marker scale, the disabled bit — and
        // never its position, and it opens in W+target as well as W+source
        // (the commit's own tail carries the target-view re-warp and playhead
        // re-land). P view refuses it — phase resets have no per-flag
        // editor — while the BOUND editor is both columns' (2026-09-09): a bound
        // cell is addressed on either column's eligible flags. THE REFUSALS ARE ONE
        // PREDICATE (flag_editor_open_actionable,
        // app_state.h, forking on the axis). AND
        // THEY SHARE ONE SENTENCE (architect 2026-08-30): the P column and
        // an unfocused selection are the same answer from the user's side —
        // the editor wants a warp marker and does not have one — so the
        // card names the subject it needs rather than forking on which half
        // of the predicate said no.
        //
        // THE TIE'S OWN SENTENCE, RANKED AHEAD OF THE SHARED ONE (architect
        // 2026-09-19): a bound cell addressed on a TIE FOLLOWER refuses
        // through the predicate below — but the predicate's sentence names the
        // subject the editor WANTS, which here it already has. So the tie
        // answers first, in its own words, and the shared sentence keeps
        // meaning what it always meant.
        if (addressed_bound_cell_is_tie_follower(app)) {
            notifications.notify(AppState::NotificationClass::Normal,
                                 kBoundCellTiedCard);
            return;
        }
        if (!flag_editor_open_actionable(app)) {
            notifications.notify(AppState::NotificationClass::Normal,
                                 kSelectWarpMarkerToEditCard);
            return;
        }
        const int focus = app.last_selected_marker;
        switch (app.addressed_cell) {
        case MarkerCell::Payload:
            // THE PAYLOAD AXIS OPENS THE WARP column's line editor
            // (flag_editor_open_actionable refuses P, which authors no payload
            // line at all).
            flag_editor.enter_top_flag_edit(focus, FlagEditorOpen::ByKey);
            return;
        case MarkerCell::Lower:
        case MarkerCell::Upper:
            // A bound cell is addressed only where its cell paints, on a
            // marker whose kind carries a bracket, and while the lamp stands
            // the lock refuses every act that could take the carrier away,
            // Ctrl+D included. This arm opens the addressed cell's editor on
            // either column.
            flag_editor.enter_iter_bound_edit(app.active_markers_view, focus,
                                              app.addressed_cell,
                                              FlagEditorOpen::ByKey);
            return;
        }
        return;
    }

    // SHIFT+RETURN IS THE LABEL PASTE (architect 2026-11-10: "a long press
    // on EDIT replaces the whole label on every selected marker with the
    // system clipboard's text, without opening the editor, through the
    // editor's own validation") — the Open Text Editor key's hold, its one
    // producer (redesign_button_shift_admits; the editor's Enter carries no
    // shift and arrives only under an editor, whose gate takes
    // every modified Return above). Shift-exact (is_label_paste_key). IT IS
    // ADMITTED WHERE THE PLAIN OPEN IS, ON THE PAYLOAD AXIS: both locks
    // dropped it at the lock's gate above — the read-only list names no
    // Return, and the iteration list admits the PLAIN Return on a bound
    // axis alone, so under a lit lamp this chord takes the lock's card —
    // and past it the editor's own question, the focus repaired first
    // (label_paste_actionable: a focus standing in the warp column, the
    // payload addressed), refusing on the plain open's own sentence. The
    // `h` view never sends it: the key stands greyed there
    // (history_mode_disables_button, its plain chord off that allowlist).
    // THE ACT IS GuiFlagEditor::paste_payload_onto_selection, whose
    // declaration holds the contract: every selected marker's line replaced
    // by the clipboard's text through the editor's filter, cap and commit
    // judgment, all or nothing, one undo entry, the selection, the focus and
    // the playhead standing. THE CLIPBOARD IS READ HERE: an empty answer —
    // no clip, no text on it, a failed read — pastes nothing, silently. It
    // acts in W+target as the editor's
    // commit does (the tail's contract at warpmarkers_ops.cpp's head). One
    // act per press.
    if (is_label_paste_key(key, mods)) {
        selection.repair_last_selected();
        if (!label_paste_actionable(app)) {
            notifications.notify(AppState::NotificationClass::Normal,
                                 kSelectWarpMarkerToEditCard);
            return;
        }
        flag_editor.paste_payload_onto_selection(gui.clipboard_get_text());
        return;
    }

    // NO KEY STEPS THE ZOOM (architect 2026-12-08): the zoom is the S Pen's
    // barrel-held drag and the two-finger pinch. C is the DIRECT
    // working-zoom-and-center gesture, while the Tab family changes no zoom
    // (2026-08-05). DIGITS 1 TO 4 are the ABSOLUTE VIEW SELECTORS, one axis
    // each (architect 2026-10-14; their block is up beside the axis handlers
    // they compose); 0 and 7..9 are unbound. RESET TRIM is Shift+T, the
    // PRESETS key's hold (architect 2026-11-08; is_trim_reset_key, its arm
    // further down this body).

    // Ctrl+Z undo / Ctrl+Shift+Z redo — the WHOLE family, SHIFT the one
    // meaningful bit (which is why this arm is one of strict modifier
    // validation's deliberately-untightened families,
    // GuiInputHandler::on_key). Placed
    // before the GuiKeys::S save handling so modifier dispatch reads
    // left-to-right in the source. AN EMPTY STACK SAYS SO (2026-08-30).
    // ALT IS UNBOUND HERE and stays that way (closed_questions.md): an
    // alt-carrying shape is a plain no-op under strict modifier validation.
    if (ctrl && !alt && key == GuiKeys::Z) {
        run_undo_redo_command(/*redo=*/shift, /*to_end=*/false);
        return;
    }
    // THE WALKS TO THE HISTORY'S ENDS (architect 2026-12-05), the Undo and
    // Redo keys' holds on their internal chords (is_history_walk_key,
    // gui_input.h): the same command, walking (Undo::walk_history). Every
    // gate of Ctrl+Z ranks above it as above Ctrl+Z (the editor, the locks,
    // the `h` view's allowlist; the iteration lock admits it for the
    // command's own card).
    if (is_history_walk_key(key, mods)) {
        run_undo_redo_command(/*redo=*/key == GuiKeys::RedoAll,
                              /*to_end=*/true);
        return;
    }

    // The phase-reset clipboard family on the letter P (bare P the copy,
    // Ctrl+P the paste, Ctrl+Shift+P the state paste; architect 2026-10-24),
    // and the I / K / L letter keys (`i` iteration mode,
    // `k` add-to-selection, and `l`, the render player's opener).
    if (handle_mode_keys(key, mods)) return;

    // The platform boundary case-folds letters and delivers the
    // unshifted GuiKey, so a Shift+letter press arrives as the lowercase
    // GuiKeys::* with mods.shift set — disambiguate via the `shift` bool.
    if (key == GuiKeys::S) {
        // bare `s` is the ONE drop in both columns, and it is the AUGMENTED one
        // (architect 2026-07-28). AUGMENTED describes
        // the PAYLOAD — the dropped marker carries the previous marker's
        // effective tempo instead of a plain 1.00. It describes no GESTURE:
        // bare `s` (the Drop key on glass) and the empty marker lane's double
        // tap (create_marker_at_empty_lane, input_pointer.cpp, the same two
        // drop bodies as this arm's) are the only drops there are.
        // In W view it drops an owner carrying the
        // immediate-prior marker's effective tempo: the AUGMENTED drop splits a
        // section WITHOUT changing the map — render-neutral, which is why it
        // beat the plain 1.00 drop, whose mid-warp landing audibly changes the
        // section it falls in. Neutrality is the RULE, not a guarantee: one
        // state breaks it, and it STANDS (architect 2026-07-28). (The drop
        // never builds a coincident run: it refuses a place a warp marker
        // already coincides with, enabled or disabled — the drop coincidence
        // rule, architect 2026-11-11, drop_copy_previous_at_playhead. A
        // nudge or a drag still can, and the struck markers show it.)
        //   - inside a LABEL DEFINITION: only a preceding label REF is
        //     special-cased — stepped over to the marker behind it, as the pass
        //     walk steps over it (architect 2026-09-13) — so a preceding
        //     label_def takes the ordinary numeric arm. Both halves keep their local tempo, but a definition's SPAN
        //     IS ITS MEANING — the parser caches its target duration from where
        //     the section ends (warp_frame_map_build.cpp) — so the split reprices
        //     every reference to that label. A property of definitions, not a
        //     defect.
        // In P view it drops the lead-in reset wherever it lands, a frame or
        // seed window another reset holds included (anything goes on this
        // column, architect 2026-11-17; drop_phase_reset_lead_in_at_playhead's
        // NO PLACE IS TAKEN): a reset placed N/2 before the
        // playhead so the playhead's instant lies past the seed grain and its
        // crossover — full level, the new phase settled, placed on the map
        // (the derivation at drop_phase_reset_lead_in_at_playhead,
        // phaseresetmarkers_ops.cpp) — which composes with Space's lead-in
        // audition — drop then Space cancels the two N/2 offsets and auditions
        // from exactly where the cursor was, to the drop's own whole-frame snap
        // (exact under a speed-up, a few output samples under a slow-down; the
        // one-term arithmetic is at phase_reset_lead_in_launch_offset,
        // selection.cpp).
        // THE LETTER CARRIES FOUR CHORDS: bare `s` is the drop above, Ctrl+S
        // saves, Shift+S (2026-08-28) drops a phase reset from the warp
        // column's either view — the same lead-in drop with the column
        // switch in front of it, one reset from the playhead whatever the
        // selection (architect 2026-12-02) (in the P column it
        // refuses whole as already crossed; the act's head) — and
        // CTRL+SHIFT+S PUBLISHES (below). Every
        // other modifier combination on `s` is unbound and FALLS OUT OF THIS
        // BLOCK (2026-08-30) to the strict-modifier tail: this block claims
        // the four spellings it binds and nothing else, so an unbound one is
        // answered by the tail that answers every other unbound chord, with
        // its silence.
        //
        // CTRL+SHIFT+S IS THE PUBLISH CHORD, IN BOTH VIEWS (architect
        // 2026-11-24), carrying THE TWO ACTS (run_publish_chord's head owns
        // them): on the main page SAVE AND COMMIT, SAVE's long press, and in
        // the `h` view FORCE SAVE AND COMMIT, the view's Save key, whose
        // tap spells this chord there (run_roster_key) — the
        // pull, the check or the save and commit under the default title by
        // the GitHub status. CTRL+S IS THE PLAIN SAVE IN BOTH VIEWS (architect
        // 2026-10-10). Both chords are admitted by the read-only gate — a save
        // and a checkpoint of the state the tab already holds author nothing —
        // and by the `h` view's allowlist; inside a standing PICKER or player
        // the router answers Ctrl+S as the plain save and Ctrl+Shift+S as a
        // consumed nothing, and under an editor the keyboard-modal gate
        // swallows Ctrl+Shift+S.
        if (is_publish_key(key, mods)) {
            run_publish_chord();
            return;
        }
        if (ctrl && !shift && !alt) {
            // A CLEAN SESSION'S CTRL+S IS SILENT (architect 2026-10-05): the
            // greyed Save is the answer (GuiSaveOps::save_from_key).
            save_ops.save_from_key();
            return;
        }
        // SHIFT+S DROPS A PHASE RESET FROM THE WARP COLUMN'S EITHER VIEW,
        // STAYING IN THAT AUDIO VIEW (architect 2026-10-12: S+W lands in S+P,
        // T+W in T+P; the P column refuses it whole as already crossed — the
        // act's
        // leading refusal). Shift-exact through
        // the shared predicate, so this arm and the read-only allowlist cannot
        // drift; the act's own body carries every other refusal.
        if (is_phase_reset_drop_key(key, mods)) {
            drop_phase_reset_crossing();
            return;
        }
        // THE BARE DROP, claimed bare-exact INSIDE its arm: an unbound
        // Alt+S
        // falls past this block to the strict-modifier tail and is answered
        // as the unbound chord it is. One press, one answer, the right one.
        if (!ctrl && !shift && !alt) {
            // THE DROP ACTS IN BOTH AUDIO VIEWS ON EITHER COLUMN, one body
            // each (architect 2026-12-24 for the warp column: the playhead's
            // source instant taken through the live map in target view,
            // drop_at_playhead_source_frame, the copy-previous value whole,
            // the target-view tail in the create body, drop_marker; the
            // phase column's lead-in drop in S+P and T+P alike, architect
            // 2026-10-12). No view refuses it and no card names one. On the
            // P column this is the in-column drop: the CROSSING chord
            // Shift+S refuses
            // in-column and leaves the drop to this key.
            // The drops' reason channel: the warp drop's occupied place
            // (kMarkerDropOccupiedCard — a warp marker already coinciding
            // with the playhead's frame, the same frame or under one
            // millisecond; architect 2026-11-11, the parser's predicate
            // 2026-11-17; the P drop has none, anything goes there)
            // and the off-edge refusal (kMarkerDropOffEdgeCard — End at the
            // whole-song zoom, then `s`). The key's tap reaches either only
            // while the hold would still act: where neither form would, the
            // face is grey (redesign_button_enabled).
            card_op_refusal(notifications,
                            app.active_markers_view == 'P'
                                ? phase_resets.drop_phase_reset_lead_in_at_playhead()
                                : warpops.drop_copy_previous_at_playhead());
            return;
        }
    }
    // Ctrl+N: toggle pass (inherit) status on every selected warp marker,
    // each its own flip (architect 2026-11-19), symmetric with
    // Ctrl+D below — pass, like disabled, is a status toggled on an existing
    // marker, never dropped directly. No
    // phase-reset equivalent (a reset has no tempo source to inherit
    // from), so this refuses in P view — THE PREDICATE IS THE OP'S OWN
    // (inherit_toggle_actionable, app_state.h, which the Toggle inherit
    // button's face reads too), asked HERE AGAIN so the
    // refusal can be NAMED on a card: the fact lives in one owner, and the
    // sentence lives where a press can be answered. Plain `n` and Shift+N are
    // unbound.
    if (key == GuiKeys::N && ctrl && !alt && !shift) {
        // IT DISPATCHES IN W+TARGET AS IN W+SOURCE (2026-08-24): the op's
        // own tail
        // carries the target-view re-warp and the playhead re-land.
        //
        // THE REFUSAL SAYS WHICH ONE IT IS (architect 2026-08-30), forked on
        // the predicate's own first term: the P column has no tempo source to
        // inherit at all — a fact about the column — while a missing
        // selection is a subject the user can supply. ONE CARD PER
        // PRESS: the op's identical leading return is the belt below it and
        // stays silent, and the key greys on this same predicate, so no
        // tap reaches this line.
        if (!inherit_toggle_actionable(app)) {
            const char* card = "Select a marker to convert";
            switch (app.active_markers_view) {
                case 'P': card = "Phase resets carry no tempo to inherit"; break;
                case 'W': break;
            }
            notifications.notify(AppState::NotificationClass::Normal, card);
            return;
        }
        // THE SELECTION IS SPENT (architect 2026-09-12): a press past the
        // refusal above is a marker verb acting on what Add to selection built,
        // so the building pass ends here — at the act's entry, ahead of every
        // changed-path test inside the op. The class
        // and its whole inventory are at selection_consumed (app_state.h).
        selection_consumed(app);
        warpops.toggle_inherits();
        return;
    }
    // CTRL+SHIFT+N: TIE the selected markers into ONE AXIS of the grid
    // iteration sweep, or untie them again (architect 2026-09-19) — every
    // cell of the grid then applies the same delta to each tied member, so
    // three markers with the first two tied make a 3 x 2 grid rather than a
    // 3 x 3 x 2 one. Ctrl-and-shift exact.
    //
    // IT IS THE INHERIT TOGGLE'S OWN LETTER AND ITS OWN BUTTON: the tie has
    // no button of its own — it rides IconMarkerInherit's hold, the
    // system's long click (redesign_button_shift_admits,
    // app_state.h), which is where the two acts' relation is argued.
    //
    // BOTH COLUMNS, and the LIT one: the body takes the active column, which
    // the verdict's lamp test has already narrowed to W or P. THE ITERATION
    // LOCK ADMITS THIS CHORD (iteration_lock_key_blocked's delta (b),
    // input_key_dispatch.cpp) — a tie is bracket state, and the bracket's own
    // acts are what the lock leaves open — while READ-ONLY refuses it with no
    // entry of its own, the base allowlist carrying no `N` at all.
    if (key == GuiKeys::N && ctrl && shift && !alt) {
        // ONE OWNER FOR THE REFUSAL, THE CARD AND THE DIRECTION
        // (iter_tie_toggle_verdict, app_state.h), asked inside the body so
        // the face and the act cannot read it differently.
        this->run_iter_tie_toggle();
        return;
    }
    // CTRL+F: flatten EVERY warp marker's TEMPO DEVIATIONS (architect
    // 2026-09-19) — the terms go. Ctrl-exact; Ctrl+Shift+F binds nothing
    // (architect 2026-12-05: "flatten into one goes away"), and bare `f`
    // nothing.
    //
    // UNIVERSAL, AND NO SELECTION IS READ (architect 2026-09-19, after using
    // the feature: "Universal always. Otherwise I just have to shift-click
    // everything. That's how the old script worked, and I'm comfortable with
    // it."). It acts on every owning warp marker in the piece: nothing
    // needs selecting first, nothing is consulted, and a selection cannot
    // protect a marker from it — which is also why this arm spends no
    // selection (the class and the exclusion are at selection_consumed,
    // app_state.h).
    //
    // BOTH LOCKS RANK ABOVE THIS ARM and neither is spelled here: `F` sits on
    // no read_only_key_blocked and no iteration_lock_key_blocked allowlist
    // entry — both gates are allowlists — so authoring_lock_refuses_chord at
    // the head of on_key eats the chord (the button greying on the same lock), which is
    // the outermost refusal a locked press can get. The Ctrl+D and Ctrl+N
    // arms above take the same order.
    //
    // ONE CARD PER PRESS, AND THE REFUSAL SAYS WHICH ONE IT IS, forked on the
    // predicate's own first term exactly as the Ctrl+N arm above forks: in
    // the W column the sentence is a statement about the PIECE, while the P
    // column gets a fact about the column — a phase reset carries no tempo
    // at all, so the W sentence would be false there whenever warp markers do
    // carry terms. The op's identical leading return is the belt below it
    // and stays silent; the Flatten key greys on the same predicate, so a tap
    // never reaches this card.
    if (key == GuiKeys::F && ctrl && !shift && !alt) {
        if (!tempo_flatten_actionable(app)) {
            const char* card = "No marker carries tempo deviations";
            switch (app.active_markers_view) {
                case 'P': card = "Phase resets carry no tempo to flatten"; break;
                case 'W': break;
            }
            notifications.notify(AppState::NotificationClass::Normal, card);
            return;
        }
        warpops.flatten_tempo_deviations();
        return;
    }
    // Ctrl+D: toggle disabled (warp + phase reset), each selected marker its
    // own flag alone; Ctrl+Shift+D (architect 2026-10-29): the carrying form,
    // a label definition toggled with its references (warp only). Plain `d`
    // and Shift+D are unbound.
    if (key == GuiKeys::D && ctrl && !alt) {
        // NEITHER COLUMN ASKS THE AUDIO VIEW. The WARP arm's disable
        // toggle acts in both views (architect
        // 2026-08-24), its op's tail carrying the target-view re-warp and
        // playhead re-land; the P column answers in both audio views
        // (architect 2026-08-30 and 2026-10-12). So BOTH ARMS'
        // ONE LEADING REFUSAL is the empty selection
        // (marker_selection_verb_actionable, app_state.h), which the Disable
        // button's face reads too, and the one card names the missing
        // subject. ONE CARD PER PRESS — both ops' leading
        // marker_selection_standing returns are the belts below and stay
        // silent — and the Disable key greys on this same predicate, so
        // its tap never reaches here.
        if (!marker_selection_verb_actionable(app)) {
            notifications.notify(
                AppState::NotificationClass::Normal,
                "Select a marker to enable or disable");
            return;
        }
        // THE SHIFTED FORM'S OWN REFUSAL, SECOND (architect 2026-10-29: "Shift
        // Ctrl+D only works if one of the group is a label definition"): past
        // the empty selection's shared card, a selection with no live label
        // definition cards this one — ONE CARD PER PRESS. The P column fails
        // the predicate by grammar (marker_selection_holds_label_definition,
        // app_state.h), so the same card answers there. The Disable button's
        // face stays on the plain predicate above (the twin rule), so its
        // hold reaches this card.
        if (shift && !marker_selection_holds_label_definition(app)) {
            notifications.notify(
                AppState::NotificationClass::Normal,
                "Select a label definition to toggle with its references");
            return;
        }
        // THE SELECTION IS SPENT, ON BOTH COLUMNS (architect 2026-09-12): the
        // line stands past the carded refusals and AHEAD of the column fork, so
        // a disable is a disable whichever store it writes — the co-equal axes
        // rule — and neither op spells the lamp (selection_consumed,
        // app_state.h).
        selection_consumed(app);
        // ONE ARM PER COLUMN; the shifted form is the warp column's alone,
        // the refusal above having answered every P press.
        if (app.active_markers_view == 'P') {
            phase_resets.toggle_phase_reset_disabled();
            return;
        }
        if (shift) {
            warpops.toggle_disabled_with_references();
            return;
        }
        warpops.toggle_disabled();
        return;
    }
    // SHIFT+HOME / SHIFT+END: the WHOLE-PIECE jump (architect 2026-09-26; on
    // SHIFT, 2026-10-24, the Go to Start / Go to End buttons' long press —
    // the glass's Shift). Frame 0 and the ACTIVE DOMAIN's last
    // frame, whatever the trim window is, where the bare pair lands on the
    // trim bounds — the way to reach audio the window has cut off without
    // opening the window first. Same body, same unconditional acts
    // (run_playhead_end_jump, input_key_dispatch.cpp), through the skip's
    // seat and its walk's camera (Viewport::seat_playhead_on_skip).
    //
    // THEY DISPATCH HERE, WITH THE OTHER MODIFIED CHORDS, because the bare
    // pair's arms live in a switch this function reaches only with no modifier
    // held — a chord has no road into handle_plain_bare_keys by construction.
    // Shift is the only modifier they take: Ctrl, Ctrl+Shift and Alt forms
    // bind nothing and are consumed no-ops under strict modifier validation.
    //
    // A TEXT EDITOR NEVER REACHES THIS ARM: Home / End are no editor's keys
    // (text_editor::classify_key names neither), so the keyboard-modal gate
    // at the top of on_key, far above this dispatch, drops the chord before
    // the jump can see it (modal_editor_key_blocked). The render player
    // never reaches it either: its router owns the whole keyboard while it
    // stands, binding its opener's bare `l` alone (route_render_player_key).
    //
    // The `h` history view claims them too, one arm above this whole dispatch:
    // in there a jump ALREADY means the piece's ends, so the chord means the
    // same thing in every state (history_mode_owns_key).
    if ((key == GuiKeys::Home || key == GuiKeys::End) &&
        shift && !ctrl && !alt) {
        run_playhead_end_jump(key == GuiKeys::End, /*whole_piece=*/true);
        return;
    }
    // Delete, and Shift+Delete (architect 2026-10-29): the carrying form,
    // every selected marker plus every reference to every selected label
    // definition (warp only).
    if (key == GuiKeys::Delete && !ctrl && !alt) {
        // Delete acts on the active marker store. No read-only check here:
        // Delete drops at the read-only gate above, which is the keyboard
        // path's single guard, and no pointer path reaches the delete routines.
        // Trim is not part of the selection system, so Delete never acts on a
        // bound (Shift+T is trim's clear; the sweep and the trim presets are
        // its setters).
        // NEITHER COLUMN ASKS THE AUDIO VIEW, the Ctrl+D arm's twin:
        // the WARP arm's delete acts in both views (architect 2026-08-24),
        // its op's tail
        // carrying the target-view re-warp and the playhead re-land, and the
        // P column answers in both audio views (architect 2026-08-30 and
        // 2026-10-12).
        // BOTH ARMS' ONE LEADING REFUSAL is the empty selection
        // (marker_selection_verb_actionable, app_state.h — the Ctrl+D arm's
        // twin), which the Delete button's face reads too; the card names
        // the missing subject. ONE CARD PER PRESS, the ops' own leading
        // returns staying silent below it, and the greyed Delete button
        // never reaching it.
        if (!marker_selection_verb_actionable(app)) {
            notifications.notify(
                AppState::NotificationClass::Normal,
                "Select a marker to delete");
            return;
        }
        // THE SHIFTED FORM'S OWN REFUSAL, SECOND, the Ctrl+Shift+D arm's twin
        // (architect 2026-10-29: "Shift delete should be disabled unless one
        // member of the selected group is a label definition") — one card
        // per press, the P column answered by the same card.
        if (shift && !marker_selection_holds_label_definition(app)) {
            notifications.notify(
                AppState::NotificationClass::Normal,
                "Select a label definition to delete with its references");
            return;
        }
        // THE SELECTION IS SPENT, ON BOTH COLUMNS (architect 2026-09-12), the
        // Ctrl+D arm's twin above: past the carded refusals, ahead of the column
        // fork, and spelled at neither op (selection_consumed, app_state.h).
        selection_consumed(app);
        // ONE ARM PER COLUMN, the Ctrl+D arm's twin.
        if (app.active_markers_view == 'P') {
            phase_resets.delete_selected_phase_reset();
            return;
        }
        if (shift) {
            warpops.delete_selected_with_references();
            return;
        }
        warpops.delete_selected_marker();
        return;
    }

    // Tab family: bare 5 / 6 switch tabs (the tab pair); Ctrl+Tab and
    // Ctrl+Shift+Tab march both tabs forward and back (a round trip, each
    // step centred by bare `c`'s act, the working zoom written); Tab /
    // Shift+Tab cycle marker focus, landing
    // through the landing owner's walk (Viewport::land_subject,
    // LandingKind::Walk), which reads the zoom and never writes it.
    if (handle_tab_switch_keys(key, mods)) return;

    // Tempo nudge, Up / Down (architect 2026-07-28). No view or selection
    // guard here — adjust_tempo_cents returns at once unless the warp view is
    // active with a non-empty selection and a valid focus, and it hands back the sentence for that refusal — and for the singleton's
    // kind refusal (a label ref, in either view) and the group's wall — for this arm to card: the fact is
    // the act's, the card is the dispatch's. THE SINGLETON'S BRACKET END IS
    // SILENT and the Up / Down buttons GREY on it instead
    // (tempo_cent_step_direction_actionable, app_state.h), the kind refusal
    // and the group's wall greying AND carding beside it.
    //
    // ONE UNIT A PRESS, BARE ONLY (architect 2026-11-08: no modified rung,
    // the barrel having no chrome road; gui_input.h's THE ARROW STEP): adjust_tempo_cents takes a signed cent
    // count, here ±1, and its own arms answer — the singleton CLAMPS into
    // the tempo bracket (one already resting on the wall is the silent
    // walled no-op with the greyed button beside it), while the group REFUSES
    // WHOLE unless every selected member can take the step (group rigidity,
    // at the scan). EVERY MODIFIED UP / DOWN SPELLS NOTHING — it falls
    // through to the strict-modifier tail. Read-only tabs refuse upstream:
    // the allowlist does not admit the vertical arrows, and the buttons grey
    // on the same lock.
    //
    // THE ADDRESSED CELL PICKS THE BODY (architect 2026-09-04, the iteration
    // bound cells): with a bound cell addressed (AppState::addressed_cell,
    // written by a marker press on that cell, back on the payload the moment
    // the mode goes off) the same chord at the same magnitude runs the SECOND
    // step body — adjust_iter_bound_cents on the warp column and
    // adjust_iter_bound_hops on the phase-reset one — whose refusal this arm
    // cards exactly as it cards the tempo step's. THIS ARM IS THE VALUE STEP — the chord's name — and the cell
    // is its subject. SAME LADDER: the bound step takes no
    // coalescing at all (2026-09-10 — it records nothing, so a run of taps
    // has no burst to open or merge into and simply steps), while the tempo
    // step coalesces under its own GestureKind (undo.h's tap window). The
    // Up/Down keys' face forks on the same axis.
    //
    // AND UNDER A LIT LAMP ONLY THE BOUND ARM IS REACHED: the composed gate
    // above admits Up/Down exactly on a bound axis (iteration_lock_key_blocked),
    // so the payload step belongs to a dark
    // lamp, and the buttons grey on the same fork.
    if (!alt && !shift && !ctrl &&
        (key == GuiKeys::Up || key == GuiKeys::Down)) {
        const int64_t delta = key == GuiKeys::Up ? +1 : -1;
        switch (app.addressed_cell) {
        case MarkerCell::Payload:
            card_op_refusal(notifications,
                            warpops.adjust_tempo_cents(delta));
            return;
        case MarkerCell::Lower:
        case MarkerCell::Upper:
            // AND THE COLUMN PICKS WHICH BOUND BODY (2026-09-09): the
            // phase-reset column carries an iteration bracket of its own, in
            // HOPS of the analysis lattice, so the same chord at the same
            // magnitude runs that column's step there. It is the one fork this
            // arm makes for the second column — every predicate the faces and
            // the hover names read forks inside its own body — and the ladder
            // is the same on both, each domain reading the signed magnitude as
            // its own unit. NEITHER COALESCES (2026-09-10): the
            // bound step records nothing, so a run of taps has no burst to
            // open or merge into and simply steps.
            if (app.active_markers_view == 'P') {
                card_op_refusal(notifications,
                                phase_resets.adjust_iter_bound_hops(
                                    app.addressed_cell,
                                    static_cast<int>(delta)));
                return;
            }
            card_op_refusal(notifications,
                            warpops.adjust_iter_bound_cents(
                                app.addressed_cell, delta));
            return;
        }
        return;
    }
    // SHIFT+T RESETS THE TRIM to the whole song (architect 2026-11-08: the
    // PRESETS key's hold, its own letter shifted)
    // — the maximizer, the RECOVERY route trim's absence from undo requires.
    // The one predicate is is_trim_reset_key (gui_input.h). ITS POINTER ROUTE
    // IS THE PRESETS KEY'S LONG PRESS (redesign_button_shift_admits), on the
    // main page alone: under the standing trim presets list the hold is not
    // published and the list's router consumes the chord (no opener's hold
    // under its own page, architect 2026-12-18; route_picker_key). A sweep
    // that ends where it began is the other
    // road to the whole song (auto_clear_crossed_trim, input_trim.cpp).
    //
    // The playhead is neither an input nor an output of a trim write: none
    // reads it and none moves it (architect 2026-11-07 — the rule
    // and its membership at the head of input_trim.cpp). Trim's one pointer
    // route is the SWEEP that writes it in one stroke; trim is outside the selection system, so there is no Delete
    // arm.
    if (is_trim_reset_key(key, mods)) {
        handle_trim_maximize();
        return;
    }

    // BARE `;` OPENS THE SETTINGS PAGE (architect 2026-10-28), the Settings
    // button's plain press dispatching the same chord: the editor's keys as
    // `key=value` rows in the folder overlay, a row's tap opening its value's
    // sub-page or value list, a slider key's row taking no tap and its
    // slider acting in place (open_settings_page, the contract at the
    // declaration). The page's open stops a live play as every overlay's
    // does (architect 2026-12-30; the decision table at GuiPlaybackLifecycle::
    // stop_playback_for_modal_open). THE KEY REACHES THE OPENER ON A LOCKED TAB
    // AND UNDER GRID ITERATIONS (read_only_key_blocked's is_settings_page,
    // which the iteration gate inherits): the lock governs the keys, not the
    // surface (the 2026-09-04 rule), and the page is the only road to the
    // device keys, none of whose keys a lock protects (no piece key is typed
    // there since 2026-12-09; settings_editor.cpp's open). The `h` view's
    // allowlist refuses it.
    // Shift+; binds nothing (chord_is_bound), silent.
    if (key == GuiKeys::Semicolon && !shift && !ctrl && !alt) {
        open_settings_page({});
        return;
    }

    // BARE `t` OPENS THE TRIM PRESETS LIST (architect 2026-10-28 night), the
    // TRIM key's plain press dispatching the same chord: the piece's named
    // trim windows in the folder overlay, a row's tap applying one to the
    // active tab's trim and closing the list (architect 2026-11-19;
    // open_trim_presets, the contract at the declaration). THE KEY REACHES THE OPENER ON A LOCKED
    // TAB AND UNDER GRID ITERATIONS (read_only_key_blocked's
    // is_trim_presets, which the iteration gate inherits): trim is band, view
    // state (input_trim.cpp's head). The
    // `h` view's allowlist refuses it. SHIFT+T is the reset (its arm above,
    // the PRESETS key's hold); every other modified `t`
    // binds nothing (chord_is_bound), silent.
    if (key == GuiKeys::T && !shift && !ctrl && !alt) {
        open_trim_presets({});
        return;
    }

    // BARE `'` IS THE `h` VIEW'S LOAD IN PLACE (architect design
    // 2026-08-28): it RAISES THE LOAD CONFIRMATION ON THE VIEWED MEMBER — a
    // commit by its short SHA, or a local member by its number
    // (history_load_in_place; the mode admits this one key through
    // history_mode_key_blocked above) — the view's own road, with no list
    // (architect 2026-08-29: "overengineered; I don't really need it": `,`
    // and `.` already walk the members and the lane shows the one they stand
    // on). THE ONE PRODUCER is the chrome's Load in Place key, which
    // dispatches exactly this bare chord through the chord table, its face
    // dead outside the `h` view (the record is at its roster entry), so
    // outside the view the press does nothing; the PLAYER's pointer opener is
    // Play renders. THE LOCK BLOCKS IT (2026-09-01, read_only_key_blocked).
    // The road is a modal surface and owns its own no-source guard AND its
    // own playback stop, which runs only when the modal actually opens: a
    // refused raise stops nothing OF THE BODY'S OWN. A KEY'S PRESS HAS
    // ALREADY STOPPED AT THE KEY'S DOOR (the stop rule, playback_lifecycle.h;
    // GuiInputHandler::stop_play_at_key_door), refused or not, and this
    // chord's one producer is a key; the body's gate is what a road that is
    // no key's press would meet (the canvas's, the car's).
    if (key == GuiKeys::Apostrophe && !shift && !ctrl && !alt) {
        if (app.history_mode.active) history_load_in_place();
        return;
    }

    // BARE Left / Right, MARKER-LANE half (architect 2026-07-28). The horizontal
    // arrows step one millisecond (a hop on the phase-reset column); the selection
    // decides which LANE that step happens in, and playhead_in_marker_lane is that
    // decision. With a selection the arrows move the FOCUSED MARKER and the
    // always-visible cursor RIDES ALONG — the routes below all re-land the
    // playhead on their focus (finish_position_nudge; the warp nudge's tail,
    // warp_tempo_write_tail), so the marker
    // and the cursor move together, visibly. HORIZONTAL MOVEMENT IS A FOCUS ACT
    // (architect 2026-07-29): a 2+ selection COLLAPSES to its focus in the
    // nudges' shared prologue and the focus alone steps — groups are never moved
    // (the doctrine at the head of position_nudge.h). With no selection the
    // playhead is in
    // the waveform lane and this branch does not match: the press falls through
    // to the bare-key tail, which steps the cursor alone. The lane is left by any
    // DESELECTING route (the lane model at playhead_in_marker_lane; Esc is NOT
    // one — it touches no selection),
    // and there is no fallback, so a
    // refused marker-lane press is a consumed no-op, never a
    // waveform-lane step. (The AUDITION SCRUB is a different gesture entirely — the waveform
    // lower-half one-shot press — and no arrow key reaches it.)
    // ROUTE BEFORE THE STOP: this branch must decide the route ahead of the
    // waveform-lane body's stop / selection-clear, because the two
    // lanes carry DIFFERENT playback regimes — the nudges stop in
    // position_nudge_prologue, past its refusal set, even when a 2+ press
    // later refuses at its focus's wall. Merging the regimes would give a
    // refused press a
    // stop its body does not make. (THE BODIES' OWN STOPS, these: a roster
    // key's press has stopped at the key's door before either body runs,
    // refused or not — the stop rule, playback_lifecycle.h — and the two
    // regimes are what a road that is no key's press meets, the canvas's
    // and the car's.)
    // Trim is not part of the selection system, so the nudge never acts on a
    // bound (trim's one gesture is the sweep; the membership at
    // input_trim.cpp's head).
    // ROUTING — THREE ROUTES AND NO REFUSAL OF A VIEW (architect 2026-07-29;
    // the P column in both audio views, 2026-08-30 and 2026-10-12; the warp
    // column's target view, 2026-12-24): the phase-reset column's POSITION
    // nudge in either view; on the warp column THE TWO MEANINGS OF THE ONE
    // GESTURE, forked on horizontal_gesture_warps (app_state.h, the rule's
    // one statement) — in source view the POSITION nudge, the marker's own
    // frame one millisecond a press; in target view THE WARP NUDGE, the
    // tempo of the focused marker's governor one cent a press, Left earlier
    // (its one exception at the act's head),
    // no frame written (GuiWarpMarkersOps::nudge_governor_tempo). No
    // fallback to the
    // waveform-lane step, by the standing rule that a refused marker-lane press is
    // a consumed no-op. Read-only
    // tabs refuse both routes upstream: the allowlist admits the
    // horizontal arrows only when playhead_in_marker_lane is false, so a locked
    // tab with a selection drops them at the gate, the lock's lane term
    // reading its one owner.
    //
    // BARE ONLY, AND ONE STEP IN THE ACTIVE COLUMN'S UNIT (architect
    // 2026-09-21: no ladder on any column): Shift and
    // Ctrl spell nothing on Left / Right and fall to the strict-modifier tail
    // in silence (chord_is_bound, gui_input.h). THE CAMERA IS THE HOLD
    // POSTURE'S (architect 2026-09-23): nudge_camera (app_state.h) answers
    // HoldColumn while an explicit centring's posture stands and FollowEdge
    // otherwise, carried to the shared tail and changing nothing else the act
    // does. The unit is
    // horizontal_arrow_step's — one millisecond on the warp column, ONE HOP on
    // the phase-reset column — and it travels as a HorizontalArrowStep, its unit
    // beside its count, so the hop step reaches the same twin, prologue and
    // landing owner as the millisecond and takes everything else the nudge
    // does. The WAVEFORM lane's twin is handle_plain_bare_keys' Left / Right
    // case (input_key_dispatch.cpp), which asks the same owner. THE WARP
    // NUDGE READS THE STEP'S SIGN ALONE AND TAKES NO CAMERA: its unit is the
    // governor's cent and its tail the tempo write's, the picture moving on
    // the map's blend.
    //
    // THE NUDGE KEEPS THE HOLD POSTURE ACROSS ITS WHOLE ACT, the posture's
    // first exemption (AppState::camera_hold), on all three routes: the
    // camera is read BEFORE the
    // act and the bit written back after it, because the act lands the
    // playhead through a movement owner and may move the camera, each of
    // which would otherwise put the posture out (the warp nudge's one
    // movement is the collapse's land of a 2+ press; its tail's re-land is a
    // translation and writes no bit).
    if (!ctrl && !alt && !shift &&
        (key == GuiKeys::Left || key == GuiKeys::Right) &&
        playhead_in_marker_lane()) {
        const HorizontalArrowStep step = horizontal_arrow_step(
            key == GuiKeys::Left ? -1 : +1, app.active_markers_view);
        const NudgeCamera camera = nudge_camera(app);
        const bool hold_before = app.camera_hold;
        // The acts' reason channel, raised here where a press is known to
        // have happened (GuiOpRefusal, warpmarkers_ops.h). The two position
        // twins carry
        // ONE payload through it, kMarkerNudgeOffEdgeCard
        // (notifications.h), for the painted-edge refusal
        // (source_frame_off_right_edge — a landing past the last painted
        // column at this zoom), and the warp nudge ONE, the cent step's own
        // sentence for a governor that is a label reference
        // (kLabelRefHasNoTempoCard); std::nullopt otherwise — the rest of the
        // prologue's refusals are belts or an outer gate's card, and a
        // wall is silent, the keys greying on every one of these terms — and
        // the arm stays because the
        // channel is the cluster's contract, not this gesture's private
        // arrangement.
        // ONE BODY PER ROUTE: the phase-reset column's position twin, and on
        // the warp column the fork of the two meanings
        // (horizontal_gesture_warps): the warp in target view, the position
        // twin in source view.
        GuiOpRefusal refusal;
        if (app.active_markers_view == 'P')
            refusal = phase_resets.nudge_selected_phase_resets(step, camera);
        else if (horizontal_gesture_warps(app))
            refusal = warpops.nudge_governor_tempo(step);
        else
            refusal = warpops.nudge_selected_markers(step, camera);
        app.camera_hold = hold_before;
        card_op_refusal(notifications, refusal);
        return;
    }

    // Bare-key dispatch. Every modifier-gated handler above this point
    // returns on match, so by the time we reach here, any modifier being
    // held means the chord had no binding and should be a silent no-op
    // — never fall through into a bare binding (e.g. Ctrl+Shift+Alt+F
    // must not run bare `c` via GuiKeys::C).
    if (!ctrl && !shift && !alt) {
        handle_plain_bare_keys(key);
        return;
    }
    // THE STRICT-MODIFIER TAIL IS SILENT, AND THAT SILENCE IS THE ANSWER
    // (architect 2026-08-30): "bound keys either show an effect or a card, so
    // an unbound key is identified by its silence." Every modifier-gated
    // handler above returned on match, so a modified press that arrives here
    // wears a combination nothing binds, and the product says nothing at all.
    //
    // THIS IS THE RULE'S HOME on the key path, stated once here and pointed at
    // from the gates: an unbound chord is always silent, which is a stronger
    // answer than a sentence saying so and costs no card for a mistyped
    // modifier. THE CONVERSE DOES NOT HOLD: a bound act may be silent at its
    // state too, where its key greys instead (the singleton tempo step's
    // bracket end, the Up / Down arm above), so silence names no binding by
    // itself; the grey face tells the two apart. THE GATES ABOVE ASK chord_is_bound (gui_input.h) FOR EXACTLY
    // THIS REASON: a chord that would be silent here must not be given a
    // sentence by a gate it happened to meet on the way down, or the same
    // press would say two different things depending on the state it landed
    // in. Strict modifier validation makes an unbound combination a no-op
    // (GuiInputHandler::on_key states the rule).
    //
    // THE BARE HALF is handle_plain_bare_keys' default arm, silent in the same
    // words for the same reason.
}

// THE HEAD GATES' SHARED HALVES. keyboard_owned_by_pointer_gesture is the
// CAR'S ROADS' question alone (run_undo_redo_without_key and
// car_play_refused_by_key_gates, below): a head unit's press can land while a
// gesture holds the glass, a key cannot (on_key's statement at the
// gestures). authoring_lock_refuses_chord is on_key's lock gate, hoisted so
// the car's undo / redo road asks the same question rather than a second copy
// of it; its ruling and its ranking stay stated at its site in on_key.
bool GuiInputHandler::keyboard_owned_by_pointer_gesture() const {
    return app.drag.active || app.value_drag.active ||
           app.tempo_drag.active ||
           app.region_drag.active ||
           app.trim_flag_press.active ||
           app.scroll_drag.active ||
           app.pending_marker_press.active;
}

// THE AUTHORING LOCK'S KEYBOARD VERDICT AND ITS CARD (the ruling, the
// composition that ranks the read-only sentence first, and the card's two
// sentences are stated at the gate in on_key): true when the lock drops the
// chord, the card raised for a bound chord alone. THE READ-ONLY SENTENCE
// NAMES THE ACT (architect 2026-10-30: a card never names a key), so it is
// raised only where the caller names one — the car's undo / redo road; on
// on_key's road `read_only_act` is nullptr and the read-only half drops in
// silence, no producer reaching it there (the walk at the gate).
bool GuiInputHandler::authoring_lock_refuses_chord(GuiKey key,
                                                   GuiInputState mods,
                                                   const char* read_only_act) {
    if (!authoring_lock_drops_chord(app, key, mods)) return false;
    const bool read_only_says_no =
        active_view_state(app).read_only && read_only_key_blocked(app, key, mods);
    if (!chord_is_bound(key, mods, app.history_mode.active)) return true;
    if (!read_only_says_no)
        notifications.notify(AppState::NotificationClass::Normal,
                             std::string(kIterationLockCard));
    else if (read_only_act != nullptr)
        notifications.notify(AppState::NotificationClass::Normal,
                             read_only_act_card(read_only_act));
    return true;
}

// THE UNDO / REDO COMMAND — Ctrl+Z's and Ctrl+Shift+Z's arm (on_key), whose
// caller has already passed every head gate. The Undo / Redo roster keys
// reach it through their chord on on_key, so the gates above hold for them
// unchanged. `to_end` is THE WALK TO THE HISTORY'S END (architect
// 2026-12-05), the two keys' holds on their internal chords: the same
// refusals, asked of the walk's first step, then Undo::walk_history; a walk
// that stopped short of the stack's end at a step the single press would
// refuse cards that refusal, once (architect 2026-12-05, the planner's
// reading: the single press's own card). The car never walks
// (run_undo_redo_without_key).
void GuiInputHandler::run_undo_redo_command(bool redo, bool to_end) {
    // THE ITERATION LOCK REFUSES FIRST (architect 2026-09-10: "They just
    // don't go in the undo stack at all; they're considered transient by
    // design" — so while the lamp is lit the history is frozen whole, both
    // stacks and both tabs, exactly as the `h` view freezes the local
    // walk's). It is ranked ahead of the two terms below because the lock
    // is the OUTERMOST STATE, a mode entered on purpose, and because those
    // two would otherwise answer a full stack with the other tab's
    // sentence — a wrong cause. The pair NAMES THE ACT rather than saying
    // "turn off grid iterations first" like every other site under this
    // lock: a user who just pressed Ctrl+Z is asking about undo. Both
    // keys grey on the same fact (history_step_actionable's third term),
    // so no tap reaches this line; the sentence is THIS KEY'S alone
    // (2026-09-12: no hover name carries a refusal's reason) — the greyed
    // pair names its own act and nothing more.
    // The chord IS admitted by iteration_lock_key_blocked precisely so
    // this arm can speak.
    if (app.iteration_mode_enabled) {
        notifications.notify(AppState::NotificationClass::Normal,
                             redo ? kIterationLockRedoCard
                                  : kIterationLockUndoCard);
        return;
    }
    // THE REFUSAL SAYS WHICH ONE IT IS (architect 2026-08-30). The
    // authoritative test is history_step_actionable (app_state.h), the
    // one predicate do_undo / do_redo run and the Undo / Redo buttons
    // grey on; asked here it can also NAME what it refused, forked on
    // its own two terms — an empty stack (nothing recorded in that
    // direction) and a top entry whose TARGET tab is locked, which is
    // the cross-tab case the active tab's own lock cannot explain (the
    // keyboard gate ahead of this body already answers a locked ACTIVE tab). ONE CARD
    // PER PRESS: the ops' own guard is the belt behind this and stays
    // silent, and both keys grey on the same predicate.
    const std::vector<UndoEntry>& stack =
        redo ? app.history.redo_stack : app.history.undo_stack;
    if (!history_step_actionable(app, stack)) {
        notifications.notify(
            AppState::NotificationClass::Normal,
            stack.empty()
                ? (redo ? "There is nothing to redo"
                        : "There is nothing to undo")
                : "That step belongs to the other tab, which is "
                  "read-only");
        return;
    }
    if (to_end) {
        undo.walk_history(redo);
        if (!stack.empty())
            notifications.notify(AppState::NotificationClass::Normal,
                                 "That step belongs to the other tab, which "
                                 "is read-only");
        return;
    }
    if (redo) undo.do_redo();
    else      undo.do_undo();
}

// THE CAR'S UNDO / REDO (architect 2026-09-17: the head unit's Previous and
// Next with the render player closed are Ctrl+Z and Ctrl+Shift+Z WHOLE — at
// rest (architect 2026-11-19), a live session's being a seek; the fork is
// GuiCarTransport::car_skip's). A
// deliberate press of the chord that never passes through on_key, so it asks
// the HEAD GATES on_key asks ahead of the arm, in on_key's order and through
// the same verdicts and sentences — and one gate on_key has no need of,
// since a head unit's press, unlike a key, can land mid-gesture: a pointer
// gesture holding the glass (kKeysDuringDrag), an open
// editor swallowing the chord — SILENTLY (2026-10-25), a bound chord
// under any modal saying nothing (the editor gate in on_key), and the editor
// a belt here, the caller dropping every editor first — and the
// authoring lock (a read-only tab cards the act by name; the iteration lock admits
// it so the command's own arm names undo). The routers ranked above those
// gates — the prompt, the two folder-overlay contents, every editor —
// and the `h` view's gate are the CALLER'S to drop (GuiCarTransport::admits),
// and chord_is_bound answers true for both chords, which the helpers ask
// anyway. Then the command itself, as a deliberate press.
// ON_KEY'S NO-PIECE GATE IS NOT ASKED: the car's hook drops every command
// under the open's presentation hold (run_project's hook block, main.cpp),
// which stands until the load has installed the audio, and every command of
// a session with no project (the same hook, no_project_at_rest), so no car
// press reaches here without a piece.
//
// THE STEP IS THE WHOLE PRESS (architect 2026-11-19 night: "when using undo
// redo, the user should have to hit play again"): a refused press ends here
// with its card, a restored one with the restore, and nothing plays
// after either.
void GuiInputHandler::run_undo_redo_without_key(bool redo) {
    const GuiKey key = GuiKeys::Z;
    GuiInputState mods{};
    mods.ctrl  = true;
    mods.shift = redo;
    const auto card_bound = [&](std::string sentence) {
        if (chord_is_bound(key, mods, app.history_mode.active))
            notifications.notify(AppState::NotificationClass::Normal,
                                 std::move(sentence));
    };
    // AN EDITOR SWALLOWS THE CHORD IN SILENCE (2026-10-25; the one predicate
    // for a keyboard-taking modal).
    if (keyboard_modal_editor_active()) return;
    if (keyboard_owned_by_pointer_gesture()) {
        card_bound(kKeysDuringDrag);
        return;
    }
    // THE READ-ONLY CARD NAMES THE ACT by the roster's own word for it, the
    // Undo / Redo key's hover name (redesign_button_tooltip's line 1).
    const char* act =
        redesign_button_tooltip(redo ? RedesignButton::Redo
                                     : RedesignButton::Undo).line1;
    if (authoring_lock_refuses_chord(key, mods, act)) return;
    run_undo_redo_command(redo, /*to_end=*/false);
}

// THE CAR'S PLAY AND ITS LIVE SEEK MEET SPACE'S OWN GATES (architect
// 2026-09-17: "look at how undo/redo and play work in the GUI under an open
// flag editor or a drag, and follow that rule" — EACH CAR BUTTON IS ITS KEY;
// the seek a transport act, 2026-11-20). Bare Space's head gates in
// on_key's order, with the gesture gate the undo / redo road above adds, through
// the same verdicts and the same sentences, answered for the caller: TRUE
// means the press died here,
// having already said whatever the key says. The routers ranked above these
// gates and the `h` view's are the caller's to drop
// (GuiCarTransport::admits).
//
// ON_KEY'S NO-PIECE GATE IS NOT ASKED, as at the undo / redo road above: no
// car press reaches here without a piece.
//
// IT IS THE GATES AND NOT THE KEY WHOLE: Previous and Next at rest run
// Ctrl+Z's own command body, while the play's ACT is the car's alone — a loop
// of the trim from its begin, GuiPlaybackLifecycle::car_toggle_playback — and
// so is the live seek's (GuiPlaybackLifecycle::seek_live_session_by), so the
// cluster keeps the acts (and Space's target-view readiness gate, which ranks
// below these and which the seek, over a session already sounding, never
// asks) and takes only the gates from here.
//
// THE EDITOR ARM RAISES NO CARD: a bound chord under any modal is silent
// (2026-10-25), and Space is a PRINTABLE key the field takes as a typed
// space. It reads the one predicate for a keyboard-taking modal, its text
// drag with it, and is a belt — the caller drops every editor first
// (GuiCarTransport::admits).
//
// THE AUTHORING LOCK IS NOT ASKED, and that too is the key's answer: both its
// reasons ADMIT Space — read_only_key_blocked carries is_play_pause on its
// allowlist and iteration_lock_key_blocked falls through to that list — so a
// call would be a branch with no true arm.
bool GuiInputHandler::car_play_refused_by_key_gates() {
    const GuiKey key = GuiKeys::Space;
    GuiInputState mods{};
    const auto card_bound = [&](std::string sentence) {
        if (chord_is_bound(key, mods, app.history_mode.active))
            notifications.notify(AppState::NotificationClass::Normal,
                                 std::move(sentence));
    };
    if (keyboard_modal_editor_active()) return true;
    if (keyboard_owned_by_pointer_gesture()) {
        card_bound(kKeysDuringDrag);
        return true;
    }
    return false;
}

void GuiInputHandler::cycle_marker_focus(bool forward,
                                         MarkerLandingFrame frame) {
    // THE WALK REFUSES WHOLE AT A WALL (architect 2026-08-30, the strictness
    // ruling), and the test is THE LANDING OWNER'S — marker_walk_landing
    // (app_state.h), -1 where the step would land nothing. A step with
    // nothing ahead writes NOTHING: no select, no playhead land, no
    // recentre. THE WALK STEPS MARKERS ONLY, in grid iterations as outside it
    // (architect 2026-11-02, the declaration's rule): a tap addresses a
    // bound cell, never the walk. THE TWO MARCHES ask this gate at each of
    // their two cycles, after their own gate has proved both landings;
    // neither reads anything back.
    //
    // THE REFUSAL IS SILENT (architect 2026-08-31): a benign
    // one-dimensional refusal already at its state says nothing — one glance
    // at the marker lane shows the focus is at its end, and the walk key's
    // face greys there (redesign_button_enabled, architect 2026-11-24), so
    // no press of it reaches this wall. THE MARCHES' GATE
    // (march_refusing_tab) proves both their steps before either runs, so
    // neither reaches it either.
    if (marker_walk_landing(app, audio, forward) < 0) return;

    // The marker step. Selection::cycle_selection asks marker_walk_landing
    // again on the way through, which is the same landing the gate above
    // proved; the select seats the focus on the marker's PAYLOAD
    // (Selection::seat_focus), which is where the walk comes to rest.
    if (forward) selection.select_next_marker();
    else         selection.select_prev_marker();

    // The select above establishes the focused marker; the shared jump tail
    // moves the playhead onto it and treats the camera as `frame` says.
    //
    // THIS BODY DOES NOT DECIDE THE FRAMING and asks no preference of its own
    // (architect 2026-09-04). The walk moves focus and lands the playhead; the
    // camera is its caller's statement, forwarded untouched: the two Tab
    // arms state MarkerLandingFrame::Land, the landing owner's walk
    // (Viewport::land_subject, LandingKind::Walk, architect 2026-09-24),
    // which reads the zoom and never writes it; both steps of each
    // paired march (Ctrl+Tab and Ctrl+Shift+Tab) state Center and run bare
    // `c`'s act behind it (2026-09-26).
    // A policy read in here would let a caller inherit one, which is the
    // shape the required parameter exists to prevent: framing cannot be
    // acquired by saying nothing. `c` is the direct route to the working
    // zoom.
    // A CYCLE STEP THAT LANDS NOTHING CHANGES NOTHING: with no marker to focus
    // the jump returns false having touched neither playhead nor viewport — a
    // Tab in an empty collection is a consumed nothing.
    // The jump's own false return — a missing or out-of-range focus — cannot
    // happen behind the gate above: the select just focused the landing that
    // gate proved. Nothing here reads it; the return exists for the other
    // caller (run_center_command).
    // A step is a movement like any other through the land owner.
    // THE HOLD POSTURE is the landing owner's to arm, on the walk's landing
    // at the working zoom (AppState::camera_hold); nothing here arms it.
    jump_playhead_to_focused_marker(frame);
}

bool GuiInputHandler::jump_playhead_to_focused_marker(MarkerLandingFrame frame) {
    // The walk is markers-only (trim is not a cycle stop). The playhead lands on
    // the focused marker unconditionally, and the camera below does whatever
    // `frame` says — this body resolves nothing, asking no lamp, no camera
    // posture and no mode (architect 2026-09-04).
    // FOCUS RESOLUTION, kept for the `false` RETURN ALONE: a missing or
    // out-of-range focus aborts the WHOLE jump, stop included, and the land
    // owner's silent no-op cannot express that, so the two refusals stay spelled
    // here. The FRAME is not resolved here at all — that is the owner's.
    {
        const int idx = app.last_selected_marker;
        if (idx < 0) return false;
        if (idx >= active_marker_count(app)) return false;
    }

    playback_lifecycle.stop_playback_if_playing();

    // THE LAND GOES THROUGH ITS ONE OWNER (2026-07-30): the two-step placement
    // basis, the direct cursor write with NO viewport move, and the damage that
    // follows it are land_playhead_on_marker's (input_pointer.cpp, where the
    // marker-lane-owns-the-playhead rule and the caller inventory live). NOT
    // move_playhead_to, which
    // would scroll the viewport a second time before the centering below.
    // The owner OWNS the damage: the full waveform area on a land that
    // MOVES, and an early return on a land onto the sample the playhead already
    // holds — nothing moved there, so nothing needs erasing. IT ALSO ENDS THE
    // A/B AUDITION, being one of the playhead movement owners (the inventory at
    // GuiAuditionSequence, app_state.h; the rule at
    // Viewport::move_playhead_to, viewport.cpp). What stays
    // HERE is exactly what the owner does not provide: the stop above and the
    // recenter below.
    land_playhead_on_marker(app, audio, viewport, app.last_selected_marker);

    // Center the viewport on the focused marker at the current zoom. THE ZOOM
    // IS THE CALLER'S, and the two callers answer differently: `c` snaps to the
    // working zoom right after this returns, the Tab walk sets nothing
    // (architect 2026-08-05, "no zoom on Tab", at every level), and the
    // paired marches' steps run `c`'s act behind this — so this tail frames the stop at whatever level it was
    // called at, and only `c`'s zoom write re-centres after it.
    // center_viewport_on_playhead is the SOLE viewport write in this arm: it
    // reads the cursor we just set and scrolls once to center it, emitting one
    // coherent set of waveform + top-strip damage against the final viewport.
    // center_viewport_on_playhead routes through kick_waveform_sync (whose
    // installed callback OWES the frame's synchronous rebuild,
    // GuiPaintHandler::owe_waveform_rebuild) inside its own moved guard, so a
    // recenter that scrolls already gets its one rebuild before the frame —
    // no second call in this function's tail. The unmoved path (EOF-clamped
    // no-op) needs none.
    //
    // `frame` IS THE CALLER'S TOO (architect 2026-09-04), and it selects among the switch's arms and nothing else:
    // the land above already happened, so a Land that moves no camera (off
    // the working zoom a landing on screen; at it one at the center already,
    // or held where it stands by the walls) still moves the focus and the
    // playhead.
    // THE Land ARM IS THE LANDING OWNER'S WALK (Viewport::land_subject,
    // LandingKind::Walk, architect 2026-09-24) over the cursor just seated
    // (lo == hi; playback is stopped above): at the working zoom, as painted,
    // it centers the landing, on screen or not, arming the hold posture; at
    // every other zoom, finer or coarser, an on-screen landing moves nothing
    // and one found off screen is centered, arming nothing (architect
    // 2026-12-08; 2026-12-30). A single marker always
    // fits, so the owner's cannot-fit verdict is dropped.
    //
    // WHO PASSES WHAT: `c` (run_center_command) states
    // Center; cycle_marker_focus forwards Land from the two live Tab arms
    // (Tab and Shift+Tab) and Center from the two steps of each paired march
    // (Ctrl+Tab and Ctrl+Shift+Tab), each followed by `c`'s own act. Ctrl+J reaches the camera
    // through run_center_command by name and the A/B audition through the
    // centre key's act (run_center_key_command), and so both take its
    // Center with it.
    switch (frame) {
        case MarkerLandingFrame::Center:
            viewport.center_viewport_on_playhead();
            break;
        case MarkerLandingFrame::Land:
            (void)viewport.land_subject(app.playhead_cursor_sample,
                                        app.playhead_cursor_sample,
                                        LandingKind::Walk);
            break;
    }
    return true;
}

void GuiInputHandler::run_center_command() {
    // THE BARE `c` COMMAND, WHOLE — playback stopped, then the working zoom
    // centered on the playhead, with a focused stop re-landed under it first —
    // and THE ONE PLACE THE MODE
    // FORK LIVES. TWO CALLERS: the centre keys' act run_center_key_command
    // (the one road of the live `c` key arm in handle_plain_bare_keys, the
    // history mode's own `c` arm in handle_history_mode_key — which must
    // claim the key to keep it off the mode's allowlist — and the writer of
    // the hold posture a centring key arms; also run by both steps of each
    // paired march (the main page's alone), and by the A/B audition's
    // GuiAbAudition::apply_working_zoom, which opens each half of the act with
    // this command on the tab that half plays, inside the tab switch's own
    // frame, and arms the hold as the key does — the rule and the ordering it
    // owes the audition's sequence are at ab_audition.h), and the jump to
    // the value's source
    // (CTRL+J, jump_to_value_source, input_key_dispatch.cpp), WHICH CALLS THIS
    // TWICE — it is still ONE caller: once on the
    // CURRENT tab before it leaves (the audition's own shape, so the origin
    // tab is framed on the reference it was read from) and once as its last
    // act, after the single-select, so the focused arm below centers on
    // exactly the marker the jump named.
    //
    // THE LEVEL IS ALWAYS kWorkingZoomLevel: no caller substitutes one.
    //
    // THE FORK IS HERE RATHER THAN AT THE CALLERS because that makes it ONE
    // decision for all of them: the audition and Ctrl+J are refused inside
    // the mode, while the centre keys' act is reached from both, the live `c`
    // arm and the mode's own `c` claim. One owner, one answer.
    if (app.history_mode.active) {
        // THE MODE'S RE-EXPRESSION: the live recipe read against the mode's own
        // data. With a focus standing the playhead re-lands on that diff flag
        // first (idempotent when it is already there, which after a click or a
        // Tab step it is). The live arm's repair_last_selected /
        // jump_playhead_to_focused_marker pair is deliberately NOT run: it walks
        // the live stores, which the lane is not showing. `c` with nothing
        // focused is a zoom and a recenter, camera and nothing else.
        // THE RANGE TEST IS THE FORK'S ONE OWNER
        // (center_command_lands_on_focus, app_state.h — the Center key's
        // hover name reads it too, "Center on Focus" / "Center on Playhead").
        if (center_command_lands_on_focus(app)) {
            const int focus = app.history_mode.focus;
            // The stop stands on the focused arm alone here, while the live
            // recipe stops on both of its arms. NO REACHABLE PRODUCER: the
            // entry owner stops any session running
            // before `h` and nothing in the view can start one, so this call
            // is a formality kept for the regime's shape — the same note the
            // mode's Tab cycle, its Home/End and the revert act carry at their
            // own stops (input_key_dispatch.cpp) — and the no-focus arm, which
            // spells none, centres the resting playhead all the same.
            playback_lifecycle.stop_playback_if_playing();
            // On the focused item's one cue.
            land_playhead_on_domain_frame(
                app, audio, viewport,
                history_diff_flag_landing_domain_frame(
                    app, audio,
                    app.history_mode.flags[static_cast<std::size_t>(focus)]));
        }
        viewport.apply_zoom_change(kWorkingZoomLevel);
        viewport.center_viewport_on_playhead();
        return;
    }

    // THE LIVE RECIPE. Jump to kWorkingZoomLevel, the ideal warp-authoring
    // zoom. When a marker is focused, first
    // jump the playhead
    // exactly onto it — the same jump the Tab family runs, after the same
    // last-selected repair — then set that level and center on it; with no
    // focused marker, keep the plain zoom-and-center-on-playhead
    // behavior.
    // The focused arm's jump lands the playhead through the land owner, a
    // movement; the NO-FOCUS arm only zooms and recenters, a camera move.
    // THE COMMAND ALWAYS STOPS PLAYBACK BEFORE IT CENTRES (architect
    // 2026-09-29), on both arms, so the centring is always on the resting
    // playhead and the hold the centre key arms behind it
    // (run_center_key_command) stands on the playhead it centred — never on
    // a moving scanner that leaves a resting cursor uncentred, perhaps off
    // screen. ONE STOP PER
    // ROAD: the focused arm's stop is the jump's own (the Tab walk's, which
    // it shares), and the jump returns false exactly when it touched nothing,
    // stop included, so the no-focus arm spells its stop on that return,
    // ahead of the zoom and the centre. Every caller inherits it here — bare
    // `c`, the Center button, both steps of each paired march, Ctrl+J's two
    // calls and the A/B audition's three, each of which runs with the act's
    // sequence Idle and none of the act's plays sounding — the first ahead of
    // the switch that would stop a play the press found anyway, the other two
    // behind a switch — so the stop ends no play of the act's own
    // (ab_audition.h).
    // A GROUP CARRIES (architect 2026-07-30): no collapse to the focus — the
    // jump below is a jump TO THE FOCUS and accepts a group's focus as-is;
    // the playhead lands there, the other members keeping their selected
    // look.
    // (The jump's own no-focus return is center_command_lands_on_focus's live
    // arm — the focus atom — plus an out-of-range belt the faces accept
    // reading unrepaired; the Center key's hover name reads that predicate.)
    // THE CAMERA IS STATED, NOT INHERITED (architect 2026-09-04): `c` frames,
    // always and by its own name, so it hands the jump
    // MarkerLandingFrame::Center rather than taking a default. Its own
    // center_viewport_on_playhead below the zoom is the post-zoom re-centre
    // and is a separate act from this one.
    selection.repair_last_selected();
    if (!jump_playhead_to_focused_marker(MarkerLandingFrame::Center))
        playback_lifecycle.stop_playback_if_playing();
    viewport.apply_zoom_change(kWorkingZoomLevel);
    viewport.center_viewport_on_playhead();
}

// THE CENTRE KEY'S ACT (contract at the declaration).
void GuiInputHandler::run_center_key_command() {
    run_center_command();
    app.camera_hold = true;
}

namespace {
// WHERE THE SPAN FRAMER WOULD LAND — the level and the unsnapped start
// frame_span_into_view hands apply_zoom_to_start, as a pure question.
// ONE READER: frame_span_into_view below. No
// landing (nullopt) where there is nothing to frame on: no piece loaded, a
// zero-width waveform, an empty live domain — the framer's three head returns.
struct SpanFramingLanding {
    double  level = 0.0;
    int64_t start = 0;
};

std::optional<SpanFramingLanding> span_framing_landing(const AppState& app,
                                                       const GuiAudio& audio,
                                                       int64_t lo, int64_t hi,
                                                       bool margin) {
    // The shared span framer's arithmetic (frame_span_into_view, declared in
    // input_handler.h, applies it). Computes the fit level of the span's
    // window (its margined window under `margin`), then ALWAYS derives the
    // start by CENTERING the bare span in the PAINTED window at that level
    // (W·q_t, q_t the sixteenth-frame grid step — the span the waveform will
    // show); the start itself is left unsnapped, clamp_viewport_start owning
    // the viewport grid and the walls (see the centering block below). A span
    // too small for the floor (effective_min_zoom_level) to fill (the
    // floor-saturated case) rests centered, or on the wall it is near. Ends
    // at apply_zoom_to_start.
    if (audio.total_frames() <= 0) return std::nullopt;
    const GuiRect area = waveform_area(app);
    const int     W    = area.w;
    if (W <= 0) return std::nullopt;
    const int64_t column = audio.working_column();
    const int64_t total = live_total_frames(app, audio);
    if (total <= 0) return std::nullopt;

    if (hi < lo) std::swap(lo, hi);   // defensive; monotone callers keep order
    // THE MARGIN IS THE EDGE MARGIN, AT MOST A FRACTION OF THE WINDOW A SIDE
    // (architect 2026-11-21: "it really should just be a 5% maximum on
    // either side ... Combined."): the window fitted is
    // the span's MARGINED WINDOW, edge_margined_window_frames (app_state.h,
    // the rule and its arithmetic beside kViewportEdgeMarginFraction, the
    // one geometry land_subject's fit test also reads), so a side on the
    // song's wall shows what exists there and hands nothing to the other.
    // Without the margin (the whole song) the window is the span itself.
    //
    // Fit level: effective_max_zoom_level's own solve (fit_zoom_level, main.cpp
    // — the level whose painted span W·q covers the window) with the
    // window in place of total, clamped into [effective floor, per-file
    // effective ceiling]. A zoom-OUT ceiling and a zoom-IN floor, so framing a
    // tiny span may go deep (down to effective_min_zoom_level), while the
    // margined window never exceeds the live domain (its fourth line) and
    // the whole song's window solves to the ceiling itself.
    double span = margin ? edge_margined_window_frames(lo, hi, total)
                         : static_cast<double>(hi - lo);
    if (span < 1.0) span = 1.0;  // guard log2 of <= 0 (degenerate lo == hi)
    const double raw_level = fit_zoom_level(span, W, column);
    const double ceiling = effective_max_zoom_level(W, total, column);
    const double target_level =
        std::clamp(raw_level, effective_min_zoom_level(column), ceiling);

    // CENTER: place the BARE span's midpoint at the centre of the PAINTED
    // window at the target level, visible_t = W·q_t (samples_visible's span at
    // that level, the one geometry land_subject's fit test and centring read) —
    // at the fit level and at every whole level (column × 2^(L − 2), a whole
    // number of frames or a half at level 1) q_t is the level's spp itself,
    // and a level clamped to the floor or the ceiling centres on the window it
    // will actually paint. Only the FINAL start is nearbyint'd;
    // the viewport grid and the song's two walls are clamp_viewport_start's
    // (the chokepoint). THE WALLS PLACE THE MARGINS, NO RULE HERE: in the
    // ordinary UNCLAMPED fit W·q_t is the margined window V rounded UP to the
    // sixteenth-frame grid (under W/16 frames over, fit_zoom_level), so with
    // neither side walled each side shows f·V plus half that residue; with
    // the left wall short (lo < f·V) the centred start is (lo − f·V) / 2
    // less half the residue, under 0, and the left wall rests it at 0: lo
    // shown on the left, f·V plus the residue on the right; the right wall
    // the mirror (the rest max_viewport_start_grid, the strip's end within a
    // column q_t past the song's end, so the left shows f·V to within that
    // column). The ceiling-saturated whole-song case (mid = total/2,
    // W·q_t >= total -> start <= 0) is clamped to 0 by clamp_viewport_start's
    // whole-song branch (whole_song_fits_painted_span, main.cpp: q·w >= total).
    const double mid = 0.5 * (static_cast<double>(lo) + static_cast<double>(hi));
    const double visible_t =
        painter_quantized_spp(samples_per_pixel_at(target_level, column)) *
        static_cast<double>(W);
    const int64_t target_start =
        static_cast<int64_t>(std::nearbyint(mid - visible_t / 2.0));
    return SpanFramingLanding{target_level, target_start};
}

// THE SPAN A PRESET'S APPLY AND RESET TRIM FRAME — the target of
// run_span_framing_command as a pure question. ONE READER:
// run_span_framing_command below. No span (nullopt) where the command has
// nothing to dispatch on: no piece, a zero-width waveform, no sample rate, an
// empty live domain — its head returns. Its callers run in target view
// alone, where the trim is (trim_stands_in_view, app_state.h: the PRESETS
// key greyed in source view, its list veiling the view pair and its hold
// refused there, handle_trim_maximize).
struct TrimFramingSpan {
    int64_t lo     = 0;
    int64_t hi     = 0;
    bool    margin = false;
};

std::optional<TrimFramingSpan> trim_framing_span(const AppState& app,
                                                 const GuiAudio& audio) {
    if (audio.total_frames() <= 0) return std::nullopt;

    const GuiRect area = waveform_area(app);
    const int     W    = area.w;
    const int     sr   = audio.sample_rate();
    if (W <= 0 || sr <= 0) return std::nullopt;
    const int64_t total = live_total_frames(app, audio);
    if (total <= 0) return std::nullopt;

    // The target span in ACTIVE-domain frames [lo, hi], and whether it takes the
    // framing margin (the trim window) or none (the whole song already fills
    // the window at the effective ceiling).
    TrimFramingSpan span{0, total, false};
    if (!trim_is_full_window(app.trim, audio.total_frames())) {
        // A proper SUB-WINDOW frames itself. A FULL window has nothing to
        // frame beyond the whole song, so it falls through to the whole-song
        // arm (the recognition is the shared owner trim_window_is_full,
        // settings_file.h). The bounds come from compute_trim_samples, which
        // owns the range in source frames. Express both bounds in the ACTIVE
        // domain, target view's: each mapped through
        // displayed_or_live_target_map — the same basis the flags and the
        // trim's scrim paint at.
        const std::pair<long long, long long> trim_src =
            compute_trim_samples(app, audio.total_frames());
        const std::vector<WarpFrameMapSegment>& dmap =
            displayed_or_live_target_map(app, audio);
        span.lo = static_cast<int64_t>(std::nearbyint(
            map_source_to_target(static_cast<double>(trim_src.first), dmap)));
        span.hi = static_cast<int64_t>(std::nearbyint(
            map_source_to_target(static_cast<double>(trim_src.second), dmap)));
        if (span.hi < span.lo)
            std::swap(span.lo, span.hi);  // defensive; the monotone map keeps order
        span.margin = true;
    }
    return span;
}
}  // namespace

void frame_span_into_view(AppState& app, const GuiAudio& audio,
                          Viewport& viewport, int64_t lo, int64_t hi,
                          bool margin) {
    // The shared span framer (declared in input_handler.h): the landing above,
    // then level + start through the two clamp chokepoints and the repaint like
    // the other zoom commands; the idempotent current-vs-target no-op lives
    // there (zoom_to_start_would_move). NOT apply_zoom_change (which would
    // recenter on the playhead).
    if (const std::optional<SpanFramingLanding> landing =
            span_framing_landing(app, audio, lo, hi, margin)) {
        viewport.apply_zoom_to_start(landing->level, landing->start);
    }
}

// THE AUTHORED FRAMES OF ROWS OF THE ACTIVE COLUMN'S STORE, a stale index
// skipped (the stale-index belt's skip): the places show_subject_places takes,
// for its two callers that name standing markers by row
// (land_and_frame_active_markers, reland_written_group).
template <class Rows>
static std::vector<int64_t> active_rows_source_frames(const AppState& app,
                                                      const Rows& rows) {
    std::vector<int64_t> frames;
    const int n = active_marker_count(app);
    for (const int idx : rows) {
        if (idx < 0 || idx >= n) continue;
        frames.push_back(active_marker_time_frame(app, idx));
    }
    return frames;
}

void land_and_frame_active_markers(AppState& app, const GuiAudio& audio,
                                   Viewport& viewport,
                                   const std::set<int>& indices,
                                   const std::vector<int64_t>& emptied) {
    // The group visual language's one body (the contract at the
    // declaration, input_handler.h; architect 2026-11-17). An empty
    // set is no subject: nothing at all, the hold included.
    if (indices.empty()) return;
    // THE HOLD IS DROPPED, explicitly: a group framing is not a hold, and a
    // subject already wholly on screen moves no camera, so the chokepoint
    // alone would not put it out (AppState::camera_hold's CLEARED arm).
    app.camera_hold = false;
    // LAND on the FOCUS, the earliest member (the stores are time-ordered,
    // so the smallest index is the earliest): all members are equal, so
    // there is no clicked marker to prefer. land_playhead_on_marker is
    // bounds-guarded (an out-of-range index no-ops the land) and writes NO
    // viewport, so the camera below is this body's own; the callers have
    // stopped playback or play nothing (the land's scanner-inactive premise).
    land_playhead_on_marker(app, audio, viewport, *indices.begin());
    // THE CAMERA IS THE GROUP'S, OVER THE SET'S OWN PLACES (show_subject_
    // places, below): the members' authored frames from the active column's
    // one selector pair (active_marker_count / active_marker_time_frame,
    // app_state.h), both columns; a one-member set's range is exactly the
    // cursor the land just seated. Every index stale (degenerate, unreachable
    // from the callers) names no place and moves no camera. THE PLACES
    // EMPTIED BESIDE THE SET JOIN ITS RANGE (`emptied`, the declaration).
    std::vector<int64_t> places = active_rows_source_frames(app, indices);
    places.insert(places.end(), emptied.begin(), emptied.end());
    show_subject_places(app, audio, viewport, places);
}

// THE GROUP'S CAMERA (the contract and the callers at the declaration,
// input_handler.h).
void show_subject_places(AppState& app, const GuiAudio& audio,
                         Viewport& viewport,
                         const std::vector<int64_t>& source_frames) {
    if (source_frames.empty()) return;
    // THE RANGE IS THE PLACES' OWN [earliest, latest] ACTIVE-DOMAIN EXTENT,
    // each through the LAND'S formula —
    // clamp_playhead_to_live_domain(source_frame_to_active_domain(...)) —
    // so the endpoints are the playable frames a land would seat.
    int64_t lo = 0, hi = 0;
    bool    have = false;
    for (const int64_t src_f : source_frames) {
        const int64_t pos = clamp_playhead_to_live_domain(
            source_frame_to_active_domain(app, audio, src_f), app, audio);
        if (!have) { lo = hi = pos; have = true; }
        else { if (pos < lo) lo = pos; if (pos > hi) hi = pos; }
    }
    // THE CAMERA IS THE LANDING OWNER'S RESTORE OVER THE RANGE (the fit test
    // and the answers at Viewport::land_subject, viewport.cpp), zooming out
    // only when the range's margined window cannot fit: the false verdict
    // hands it to the span framer's margin arm, which then only ever zooms
    // out (the argument is at the fit test). A one-place range always fits.
    // ACCEPTED COST: the landing's changed path and the framer each owe one
    // synchronous rebuild, and each caller's own tail kicks again over the
    // same final state — the debt is one, paid at the pre-paint hook
    // (Viewport::kick_waveform_sync), on a discrete act.
    if (!viewport.land_subject(lo, hi, LandingKind::Restore))
        frame_span_into_view(app, audio, viewport, lo, hi, /*margin=*/true);
}

// AN EDIT OVER A GROUP RE-LANDS (the contract and the callers at the
// declaration, input_handler.h).
void reland_written_group(AppState& app, const GuiAudio& audio,
                          Viewport& viewport, const std::vector<int>& rows) {
    // THE EDIT'S OWN HALF: the cursor onto the focus's image under the map
    // as written, the hold out where it moved, and no scroll toward it.
    const int f = app.last_selected_marker;
    if (f >= 0 && f < active_marker_count(app))
        viewport.translate_playhead_on_written_focus(
            source_frame_to_active_domain(
                app, audio, active_marker_time_frame(app, f)));
    // THE RESTORE'S HALF: the camera over the rows' range. A camera it moved
    // found its subject off screen (GuiCameraFlight::found_write, lowered at
    // the act's entry): a step of a held key's run then lands as a tap does.
    const int64_t start_before  = app.viewport_start_sample;
    const int64_t origin_before = app.viewport_lattice_origin;
    const double  level_before  = app.zoom_level;
    show_subject_places(app, audio, viewport,
                        active_rows_source_frames(app, rows));
    if (app.viewport_start_sample != start_before ||
        app.viewport_lattice_origin != origin_before ||
        app.zoom_level != level_before)
        app.camera_flight.found_write = true;
}

void GuiInputHandler::run_span_framing_command() {
    // TWO CALLERS (no gesture on
    // the canvas frames the trim, architect 2026-12-03): a trim preset's
    // apply (trim_presets_apply), whichever arm its trim takes, and RESET
    // TRIM (handle_trim_clear_both, architect 2026-12-30), whose full
    // window is always the whole-song arm. It ZOOMS TO A SPAN,
    // its own route beside `c`'s marker-jump working zoom.
    // It only ever FRAMES a span,
    // never the fine working zoom. TWO ARMS: a proper trim
    // SUB-WINDOW, else the whole song (full zoom-out — which is also where the
    // FULL trim window lands, it being the whole song). The framing is
    // idempotent — an apply with
    // the viewport unchanged frames nothing (apply_zoom_to_start's
    // current-vs-target compare, zoom_to_start_would_move), while any
    // pan/zoom between applies re-frames.
    // The span is trim_framing_span's (above), framed through the shared
    // framer (the edge
    // margin per side for the trim window, none for the whole song — already
    // whole-song at the effective ceiling, start 0). Centering + the wall
    // clamp make the whole-song arm degenerate to the effective ceiling at
    // start 0.
    // The framing puts out no lamp (a zoom puts out none, architect
    // 2026-11-25; darken_sweep_lamps).
    if (const std::optional<TrimFramingSpan> span =
            trim_framing_span(app, audio)) {
        frame_span_into_view(app, audio, viewport, span->lo, span->hi,
                             span->margin);
    }
}

std::expected<std::vector<WarpFrameMapSegment>, std::string>
validate_target_view_entry(const std::vector<GuiWarpMarker>& markers,
                           double scale, int sample_rate, long total_frames) {
    // Contract and caller list in input_handler.h: this is the shared
    // entry-half validity predicate for target view — the keyboard S → T
    // toggle below and GuiFileLoader::load_file's active_audio_view=T
    // restore gate on exactly this walk. The resolver normalizes ambiguous
    // marker arrangements to tempo 1.00 (one stderr line per timestamp),
    // and trim plays no part (crossed/equal cannot rest; an ambiguous trim
    // at render time falls back to untrimmed), so entry effectively gates
    // only on the tripwire-class build failures.
    auto resolved = resolve_warp_markers_for_render(
        slice_to_warp_markers(markers), sample_rate, total_frames);
    auto r = build_warp_frame_map(resolved, scale, sample_rate, total_frames);
    if (!r) return std::unexpected(std::move(r.error()));
    return std::move(*r);
}

void GuiInputHandler::switch_active_audio_view_to(char target_view) {
    // Audio must be loaded — the switch is a silent no-op in blank state.
    // (The blank/loading guard near the top of on_key already covers
    // this, but the helper is defensive in case future callers reach
    // it from elsewhere.)
    if (audio.total_frames() <= 0) return;

    // THE SAME-VIEW NO-OP, the set-to form's own first line: naming the view you
    // are already in changes nothing — no stop, no translation, no editor
    // teardown, no kick. It is what lets a caller that names a COMBINATION (the
    // four view selectors, the undo restore) hand this axis its tag unconditionally
    // instead of spelling the guard by hand. The flip above can never reach it.
    if (target_view != 'S' && target_view != 'T') return;
    if (target_view == app.active_audio_view) return;
    // THE CORNERS' SEAT (render.h's FlagCornerMorphs): the entered view's
    // flags come onto the lane in their state, the selection its entry's,
    // so every flag's corners land at once this frame, and every flag
    // entering, exiting or resizing with them (FlagWidthMotions).
    app.flag_corners.seat_all();
    app.flag_widths.land_all();

    // Build the current warp_frame_map from the live warp marker store.
    // Same resolve-then-build pipeline the render pipeline runs, so the
    // visible deformity in target view matches what the engine would emit.
    // Trim is a render-time cut, not a view-time concept: build_warp_frame_map
    // builds the WHOLE-song map, and the toggle translates source-frame
    // viewport / playhead / total_frames across the whole song against it —
    // see the matching comment in paint_handler.cpp's per-paint recompute.
    //
    // Validity gate, entry half: entering target view (S → T) gates only on
    // the tripwire-class build failures — marker arrangements always enter,
    // because the parser resolver normalizes ambiguous arrangements to
    // tempo 1.00 at resolve time (one stderr line per timestamp), and trim
    // plays no part (crossed/equal cannot rest, and an ambiguous trim at
    // render time falls back to the full, untrimmed deliverable, so there
    // is no unrenderable window to protect playback from); nothing gates or
    // modals in the GUI. The predicate is validate_target_view_entry
    // (definition above): resolve, then build; it returns the built map, so
    // entry validation and the translation map below are one build.
    // GuiFileLoader::load_file gates its active_audio_view=T restore on the
    // SAME predicate — a load restore and a keystroke entry block
    // identically, AND THEY ALSO REFUSE ALIKE: a refusal
    // leaves the view in source and says one stderr line with the builder's
    // own words, and nothing appears on screen. The predicate's declaration
    // (input_handler.h) owns the ruling and its reason — the refusals are
    // unreachable from program-written input, so there is no on-screen
    // surface for them by ruling.
    //
    // Leaving target view (T → S) never gates: a resolve/build failure is
    // ignored — the exit falls back to the empty map — identity translation
    // for the playhead/viewport — and always succeeds.
    const bool entering_target = (app.active_audio_view == 'S');
    std::vector<WarpFrameMapSegment> warp_frame_map;
    auto entry = validate_target_view_entry(
        app.warpmarkers.markers(),
        app.engine_settings.scale,
        audio.sample_rate(), static_cast<long>(audio.total_frames()));
    if (entry) {
        warp_frame_map = std::move(*entry);
    } else if (entering_target) {
        // THE SILENT REFUSAL, the load road's own (file_loader.cpp): stay in
        // source view and name the cause on stderr, one line, the same
        // sentence at both entry surfaces.
        std::fprintf(stderr,
                     "warptempo_gui: Target view entry refused: %s\n",
                     entry.error().c_str());
        return;
    }

    // THE COLUMN IS NOT THIS AXIS'S BUSINESS: both columns pair with both
    // audio views (architect 2026-10-12), so the switch carries the phase-reset column across S <-> T exactly as it
    // carries the warp column, selection and all (the group-carry block
    // below).

    // THE HISTORY MODE'S OWN FOCUS CLEARS ON THIS SWITCH, exactly as it clears
    // on a `,` / `.` step and for the identical reason — it is an ordinal into
    // the PAINTED diff-flag list, and the switch is about to rebuild that list
    // (the contract, and the full clearer list, are at AppState::HistoryMode::
    // focus). This axis's clear lives HERE, at the S/T chokepoint, so the bare
    // four view selectors and every other caller of this chokepoint inherit it
    // with no second route; the column axis clears at its own switch. Placed
    // BELOW the refusal above (a switch that never
    // happened must not clear anything) and far above the kick at the tail,
    // which is what rebuilds the flag cache — `focus` is one of that cache's
    // fingerprint fields, so it has to be settled before the rebuild reads it.
    // Unconditional: with the mode down the pair already rests empty, the
    // whole-struct reset at close_history_mode having put it there. It goes
    // through the ONE clearer, which takes the mode's multi-selection with the
    // focus for the identical reason (clear_history_mode_focus, app_state.h).
    // THE VIEW'S FOCUSED ITEM IS TAKEN AHEAD OF THE CLEAR (architect
    // 2026-12-07): the switch lands the playhead on it in the arriving domain
    // (the re-express below), the list the rebuild lays being the same list
    // in the same order. Empty outside the view (close_history_mode's reset)
    // and where the view's focus stands on nothing.
    std::optional<HistoryDiffFlag> view_item;
    {
        const AppState::HistoryMode& mode = app.history_mode;
        if (mode.focus >= 0 &&
            mode.focus < static_cast<int>(mode.flags.size())) {
            view_item = mode.flags[static_cast<std::size_t>(mode.focus)];
        }
    }
    clear_history_mode_focus(app.history_mode);
    // A TRIM FLAG'S SELECTION ENDS ON THIS SWITCH (AppState::
    // trim_flag_selected; architect 2026-12-03): the flags stand in target
    // view alone, so leaving it leaves none to select, and entering it from
    // source view finds none selected. Below the refusal, as the focus's.
    app.trim_flag_selected = GuiTrimFlag::None;

    // A LIVE TOP-STRIP EDITOR CLOSES ON EVERY S<->T FLIP, WITHOUT COMMITTING
    // (the exact Esc teardown), IN BOTH DIRECTIONS: the payload editor is
    // legal in both audio views, and the reason
    // to close is symmetric by nature: the flip RE-EXPRESSES the marker
    // lane in the other domain, and this editor is the flag UNROLLED from its
    // marker's painted column with the playhead landed there, so a survivor
    // would have to be re-derived in the new domain. Closing it is simpler
    // than re-landing it, and it is what the flip already does to everything
    // else around the caret. Guarded internally on an active editor, so this
    // is a no-op when none is open. The tab switch never changes
    // active_audio_view, so this is the one place either edge is handled.
    // THE CLOSE IS KIND-AGNOSTIC: every top-strip editor kind tears down on
    // either edge (architect 2026-08-25: "we want symmetry as much as
    // possible").
    flag_editor.exit_top_flag_edit_no_commit();

    // NOTHING HAPPENS TO ITERATION MODE ON THIS EDGE: the mode lives in
    // target view alone (the invariant is at AppState::iteration_mode_enabled)
    // — bare `i` crosses S -> T through this very chokepoint before it
    // lights, and every caller that could name 'S' under a lit lamp refuses
    // ahead of it (bare 1 and its three fellow selectors at the iteration
    // lock's gate, and the undo/redo restore, which the lock refuses whole) —
    // so this body takes no term for it.

    // Target-view playback is rebound to the rendered target buffer once it is
    // ready, and Space is gated while that buffer is unavailable or updating.
    // Stop on every toggle so playback never chases a playhead in the other
    // domain. Mirrors the viewport-mutator pattern of
    // "stop_playback_if_playing before mutating playhead state".
    playback_lifecycle.stop_playback_if_playing();

    // DOES THE PLAYHEAD REST ON THE LIVE FOCUS, asked HERE, in the LEAVING
    // domain, before the view bit flips (playhead_coincides_with_focus,
    // app_state.h, the land's own equality): the gate of the exact
    // re-express below (A VIEW SWITCH NEVER MOVES THE PLAYHEAD, the rule
    // there). The flip's own writes above touch neither the cursor nor the
    // live selection.
    const bool playhead_on_focus = playhead_coincides_with_focus(app, audio);

    // THE ANCHOR — WHAT HE IS LOOKING AT HOLDS STILL (architect 2026-12-18:
    // "If the playhead is on screen, I guess the playhead should remain where
    // it is ... but if the playhead is off screen, then the center of the
    // screen should be treated as the part that's static"). THE RULE'S ONE
    // STATEMENT: the other tab's stored camera below and every other comment
    // on the switch's anchor point here. THE ANCHOR IS A PAIR, a frame
    // of the leaving domain and the column it stands at, and ONE ARITHMETIC
    // carries it: the frame goes through the map in the switch's direction and
    // the new start puts it back on its column, start = frame − column · step,
    // at the kept zoom, the step the one the column is measured in.
    //   * THE PLAYHEAD ON SCREEN: the playhead and its column (ph_px, measured
    //     in the level's spp), its frame the playhead's own translated,
    //     clamped frame (new_playhead below), its step the arriving spp —
    //     the playhead's line holds its column;
    //   * THE PLAYHEAD OFF SCREEN: THE PAINTED CENTER — the frame the painter
    //     shows at x = w / 2 of the waveform's columns (the center the
    //     landings place at, viewport.cpp) on the leaving
    //     picture, displayed_frame_at_x on the test's own basis (the start,
    //     the painted step, the lattice origin), kept a double, carried
    //     through the same map under the playhead's own guards (carry's
    //     non-negative query, clamp_dest's double clamp before any int64
    //     conversion); its column w / 2 at the ARRIVING painted step, read
    //     at the kept level before clamp_viewport_start settles it (where
    //     the arriving ceiling is lower the settled level shows the whole
    //     song and the Exact rest parks the start at zero whatever was
    //     subtracted), the start
    //     t − (w / 2) · q, t the carried frame, which the Exact rest
    //     below paints at w / 2 to its rounding (the start's integer
    //     rounding plus the rest's lattice rounding, one frame in all) —
    //     the music at the painted center holds it.
    // THE REASON: with the playhead off screen an anchor on its unseen column
    // moves the picture by the map's whole stretch between the view and the
    // playhead, and the switch lands far from anything that was shown; what
    // he is looking at is the subject.
    // ON SCREEN IS AS PAINTED: the cameras' one visibility test
    // (displayed_frame_on_screen, warp_frame_map_view.h) on the live start,
    // lattice origin, painted step and waveform width, as
    // center_off_screen_launch asks it, judged HERE, before the flip, in the
    // leaving domain; degenerate geometry (no width) keeps the playhead's
    // arm. THE LIVE FIELDS ARE THE BRAIN'S CAMERA: every caller (the
    // inventory below) runs inside one act, whose entry seats a key's camera
    // in flight at its landing (canvas_scroll.h's THE CAMERA IN FLIGHT,
    // 1 (a)), so the test reads the landing and owes no
    // land_camera_flight_ahead.
    // The zoom is kept (the visible span differs by the map's net stretch —
    // the deformity made visible), and clamp_viewport_start below pins the
    // start to the new domain's walls: near a wall the clamp moves the
    // anchor's column toward the edge instead of forcing the start outside the
    // file. This anchor is what lets the pair's vertical slide read
    // (canvas_scroll.h's THE SLIDE, THE PANELS): the anchor's music stands at
    // one x in both panels and holds still while they move.
    const double cur_spp = current_samples_per_pixel(app, audio);
    const double ph_px =
        (cur_spp > 0.0)
        ? (static_cast<double>(app.playhead_cursor_sample -
                               app.viewport_start_sample) / cur_spp)
        : 0.0;
    const GuiRect area = waveform_area(app);
    const double  live_q = painter_samples_per_pixel(app, audio, area);
    const bool playhead_on_screen =
        live_q <= 0.0 ||
        displayed_frame_on_screen(
            static_cast<double>(app.playhead_cursor_sample),
            static_cast<double>(app.viewport_start_sample), live_q,
            app.viewport_lattice_origin, area.w);
    const double center_px = static_cast<double>(area.w) / 2.0;
    const double center_frame = playhead_on_screen
        ? 0.0
        : displayed_frame_at_x(center_px,
                               static_cast<double>(app.viewport_start_sample),
                               live_q, app.viewport_lattice_origin);

    // THE OTHER TAB'S ANCHOR, taken here too, in the leaving domain its
    // stored band speaks (the rule above; the block after clamp_dest below
    // applies it), ON THE BAND AS ITS RESTORE WOULD SHOW IT (architect
    // 2026-12-18, his yes to the cure as put to him: the S/T switch settles
    // the stored view exactly as returning to the tab does, then asks the
    // rule of that; view_band_as_shown, app_state.h, the rule's owner): the settled cursor, the rested start,
    // its lattice origin and its painted step. The on-screen test is the
    // cameras' one test on that picture, and the pair is
    //   * ON SCREEN: the settled cursor and its column, its offset from the
    //     rested start in the band's painted step;
    //   * OFF SCREEN: the painted center (displayed_frame_at_x at w / 2 on
    //     that picture's basis) and the center column.
    // Every term is in-domain (the cursor in [0, total − 1], the start inside
    // the walls), so the column's int holds whatever the stored band says.
    // Where the band's painted step is 0 (other_shown.q, 0 where the area
    // has no width) the test is not asked: the playhead's arm stands, at
    // column 0.
    const ViewState& other_band =
        (app.active_tab_view == 'B') ? app.tab_a : app.tab_b;
    const GuiBandAsShown other_shown =
        view_band_as_shown(app, audio, other_band);
    bool   other_playhead_on_screen = true;
    double other_anchor_frame = static_cast<double>(other_shown.cursor);
    double other_anchor_px    = 0.0;
    if (other_shown.q > 0.0) {
        const double shown_start = static_cast<double>(other_shown.start);
        other_playhead_on_screen = displayed_frame_on_screen(
            other_anchor_frame, shown_start, other_shown.q,
            other_shown.lattice_origin, area.w);
        if (other_playhead_on_screen) {
            other_anchor_px =
                (other_anchor_frame - shown_start) / other_shown.q;
        } else {
            other_anchor_frame = displayed_frame_at_x(
                center_px, shown_start, other_shown.q,
                other_shown.lattice_origin);
            other_anchor_px = center_px;
        }
    }

    // The translated playhead stays a DOUBLE until clamp_dest below: the
    // int64 conversion happens only inside the clamp, whose bound is the
    // post-flip destination total.
    double new_playhead_d = static_cast<double>(app.playhead_cursor_sample);

    bool going_to_target = false;
    if (app.active_audio_view == 'S') {
        // S → T: forward-translate the playhead. The deformed-domain
        // total is derived from the warp_frame_map cache by live_total_frames,
        // so the post-flip viewport math needs no cached total here.
        new_playhead_d = map_source_to_target(
            static_cast<size_t>(app.playhead_cursor_sample < 0
                                ? 0 : app.playhead_cursor_sample),
            warp_frame_map);

        app.active_audio_view = 'T';
        going_to_target = true;
    } else {
        // T → S: inverse-translate the playhead.
        new_playhead_d = map_target_to_source(
            static_cast<size_t>(app.playhead_cursor_sample < 0
                                ? 0 : app.playhead_cursor_sample),
            warp_frame_map);

        app.active_audio_view              = 'S';
    }

    // Event-synchronized hit geometry: the live view just flipped, so the
    // displayed hit map's previous contents describe the OTHER view's last item
    // pixels. Clear it — AND the staged value, or a stale staged map would
    // promote the wrong geometry at the next paint — to the cold live-map
    // fallback for the one tick until the flag item cache rebuilds,
    // stage the new view's map, and a frame promotes it — the recorded
    // cold-state seam, not a new one. This is the sole S/T chokepoint, every
    // caller routing here (the inventory below). Ruling at the selector.
    app.displayed_target_warp_frame_map.clear();
    app.staged_displayed_target_warp_frame_map.clear();
    // The displayed-viewport mirror (sibling of the map) resets to cold too, so
    // the lane geometry falls back to the live viewport until the new view's
    // item caches stage a fresh basis and a frame promotes it.
    app.displayed_vp_start = 0;
    app.displayed_vp_end   = 0;
    app.displayed_area_w   = 0;
    app.displayed_lattice_origin = 0;
    app.staged_displayed_vp_start = 0;
    app.staged_displayed_vp_end   = 0;
    app.staged_displayed_area_w   = 0;
    app.staged_displayed_lattice_origin = 0;
    app.staged_displayed_valid = false;

    // THE TRIM RIDES THE FLIP UNTOUCHED (architect 2026-08-19): it is the
    // same per-tab pair in both audio views, so a domain flip has nothing to
    // put away — and it is TARGET VIEW'S, WHOLE (trim_stands_in_view,
    // app_state.h, architect 2026-12-03): nothing reads it in source view,
    // and the pair set in target view is there again at the return.
    // THE TRIM LAMP GOES OUT AT EVERY SWITCH INTO SOURCE VIEW, through its
    // one writer, as the history view's entry puts it out
    // (darken_sweep_lamps): a lamp lit over a key that cannot act there would
    // be untruthful, and with it dark no TRIM sweep arms in source view
    // (touch_sweep_armed reads the lamp). This chokepoint is the view's one
    // switch (its callers' inventory above; a load builds a fresh AppState,
    // the lamp dark, and a tab switch keeps the view), so the rule stands
    // here once. ADD SEL is untouched.
    if (app.active_audio_view == 'S' && app.trim_armed) set_trim_armed(false);
    // THE SEATED PINCH'S ANCHOR IS CLEARED HERE, a flip making it a stale
    // song frame: TouchNavZoomState::anchor_sample is an ACTIVE-DOMAIN
    // song frame, and nothing about two fingers resting on the glass stops a
    // flip from reaching here — so a
    // pinch held across this flip would go on zooming about a SOURCE frame read
    // as a TARGET one, seating the view on an unrelated song point. THIS IS THE
    // CORRECTNESS member of the rule: it is the one view write that changes what
    // the stored number MEANS. It sits here, beside the two assignments above,
    // because the clear rides the WRITES of the active view
    // state rather than the commands that reach them — the derivation, the whole
    // membership and the do-not-add-touch-to-any_pointer_gesture_active note are
    // at the free function's declaration (input_handler.h).
    clear_touch_zoom_seat(app, viewport);

    // THE GROUP CARRIES ACROSS THE FLIP (architect 2026-07-30): the flip
    // translates the same markers into another domain rather than changing
    // which column is addressed, so a 2+ selection survives it BY IDENTITY,
    // never collapsed to its focus: the group's cue is its members' selected
    // flags plus the playhead resting on its focus (every road that seats a
    // group lands the playhead on the focus), and the re-express below keeps
    // it there EXACTLY. The trim's scrim
    // paints from the trim's source-frame bounds every frame, crossing them
    // into the target domain, and stands in target view alone
    // (paint_trim_scrim); the whole-window damage below brings or takes it
    // with the view's picture, so the flip owes it nothing more.
    // EVERY CALLER OF THIS CHOKEPOINT GETS IT: the absolute Source / Target
    // selectors on bare 1 / 2 (and the chrome's Source / Target pair,
    // which dispatches them), bare `i`'s own crossing into target, and the
    // undo/redo restore's audio-view tag. A carried PHASE-RESET selection
    // rides it exactly as a warp one does, both columns pairing with both
    // views.

    // The S/T toggle translates the active tab's live playhead across the
    // domain flip; the inactive tab's stored playhead must translate too, or
    // a later tab switch loads a stale-domain position that gets read in the
    // new domain. Same warp_frame_map, same direction as the active
    // translation.
    // THE INACTIVE TAB'S STORED CAMERA TAKES THE SAME ANCHOR (the rule's one
    // statement at THE ANCHOR above, architect 2026-12-18) on the band as its
    // restore would show it (the pair taken above): its stored start becomes
    // the start that puts the pair's carried frame back on its column at the
    // step its restore will paint it with in the ARRIVING domain — one
    // arithmetic for both arms, never both endpoints translated
    // independently, which through the nonlinear warp_frame_map would slide
    // the picture. Where the ARRIVING domain's effective zoom-out ceiling
    // clamps the band's level the whole song fits and its restore parks the
    // start at zero whatever is written. The band's zoom request and its
    // parked pair are not written: the restore settles the request in the
    // domain it finds, and a moved start no longer holds the parked pair.
    // The active tab's own slot is left stale on purpose — it resyncs at the
    // next stash boundary.
    // Playhead domain clamp on the domain flip, both tabs, applied to each
    // translated cursor BEFORE its anchor math is computed from it (in
    // either tab's on-screen arm the anchor's frame is the clamped cursor
    // itself): a nearbyint of a translated in-domain playhead can land
    // exactly on the destination total (e.g. a playhead parked on the last
    // frame). The destination total is the post-flip live_total_frames —
    // active_audio_view flipped above, so this is exactly the total the
    // subsequent viewport math (current_samples_per_pixel,
    // clamp_viewport_start) reads; move_playhead_to holds the domain
    // ruling ([0, total - 1]). Both tabs live in the one global domain, so
    // one total clamps both.
    //
    // The clamp runs in the DOUBLE domain, before the nearbyint/int64
    // conversion: the cast's domain must be guaranteed at the cast itself,
    // not by callers' store hygiene — a translated extreme value (the map's
    // identity tail extrapolates any query, and float→int64 conversion of a
    // result at or past 2^63 is undefined) is defused here regardless of
    // how it got in. For every finite input whose old post-cast conversion
    // was defined this is byte-identical: the bound double(dest_total - 1)
    // is an exact integer double for any product-reachable total, so
    // nearbyint(clamp(v)) == clamp(nearbyint(v)) — in-domain values are
    // unchanged. The `!(v >= 0.0)` spelling also rests a NaN at 0.
    // THE ANCHOR'S CENTER FRAME takes the same clamp, kept a double
    // (clamp_dest_d): the anchor's frame is never rounded, only the start it
    // gives.
    const int64_t dest_total = live_total_frames(app, audio);
    const auto clamp_dest_d = [dest_total](double v) -> double {
        const double hi =
            static_cast<double>(dest_total > 0 ? dest_total - 1 : 0);
        if (!(v >= 0.0)) v = 0.0;
        if (v > hi) v = hi;
        return v;
    };
    const auto clamp_dest = [&clamp_dest_d](double v) -> int64_t {
        return static_cast<int64_t>(std::nearbyint(clamp_dest_d(v)));
    };
    const int64_t new_playhead = clamp_dest(new_playhead_d);

    // THE CARRY: a frame of the leaving domain through the map in the
    // switch's direction, the query held non-negative as the playhead's
    // own translation holds it. Returns the raw translated DOUBLE; the int64
    // conversion happens only after clamp_dest_d (the double-domain guard
    // above). Both tabs' anchors and the inactive tab's playhead take it.
    const auto carry = [&](double f) -> double {
        if (!(f >= 0.0)) f = 0.0;
        return going_to_target
            ? map_source_to_target(f, warp_frame_map)
            : map_target_to_source(f, warp_frame_map);
    };

    {
        ViewState& other = (app.active_tab_view == 'B') ? app.tab_a : app.tab_b;

        const double arriving_q = view_band_as_shown(app, audio, other).q;
        // THE CURSOR, the SETTLED one (other_shown.cursor, the cursor its
        // restore would seat in the leaving domain) translated and clamped as
        // the active playhead is: the stored camera and the stored playhead
        // speak one instant. A stored cursor a contraction made from the other
        // tab left past the leaving end would otherwise go through the map's
        // identity tail to another frame than the anchor's. For a stored cursor
        // inside the leaving domain the settled cursor is the stored one.
        const int64_t other_cursor =
            clamp_dest(carry(static_cast<double>(other_shown.cursor)));
        other.playhead_cursor_sample = other_cursor;
        // THE START, the anchor's one arithmetic: the pair's frame carried
        // (on screen the cursor just written, the anchor's frame being the
        // settled cursor; off screen the painted center through clamp_dest_d,
        // kept a double), less its column at the arriving painted step
        // (view_band_as_shown asked again now, in the domain its restore
        // will find), rounded once and floored at zero. THE BAND STAYS
        // LOAD-SHAPED with no add that can overflow: the carried frame lies
        // in [0, dest_total - 1], the column in (−1, w + 1) (an on-screen
        // column's real offset, or w / 2) and the arriving step at most the
        // ceiling's, so the start is a bounded double before its one
        // rounding, and max(0, .) keeps it non-negative. No domain clamp of
        // the start beyond that: the restore's own clamps own the domain fit
        // in the domain it finds (a slowing map legitimately persists
        // positions past the source total).
        const double carried = other_playhead_on_screen
            ? static_cast<double>(other_cursor)
            : clamp_dest_d(carry(other_anchor_frame));
        other.viewport_start_sample = std::max<int64_t>(
            0, static_cast<int64_t>(std::nearbyint(
                   carried - other_anchor_px * arriving_q)));
    }

    // Domain is flipped — current_samples_per_pixel below reads the
    // post-flip live_total_frames against the preserved zoom_level.
    // THE ANCHOR'S PAIR (the rule above): the playhead's translated frame
    // and its column in the level's spp where it was on screen, else the
    // carried painted center and the center column at the arriving painted
    // step (painter_samples_per_pixel, read after the flip as new_spp is, at
    // the kept level before clamp_viewport_start below settles it: THE
    // ANCHOR above); the new start puts the frame back on its column.
    app.playhead_cursor_sample = new_playhead;
    const double new_spp = current_samples_per_pixel(app, audio);
    const double anchor_frame = playhead_on_screen
        ? static_cast<double>(new_playhead)
        : clamp_dest_d(carry(center_frame));
    const double anchor_px = playhead_on_screen ? ph_px : center_px;
    const double anchor_step = playhead_on_screen
        ? new_spp
        : painter_samples_per_pixel(app, audio, area);
    const double new_vp_d = anchor_frame - anchor_px * anchor_step;
    app.viewport_start_sample =
        static_cast<int64_t>(std::nearbyint(new_vp_d));

    // Clamp viewport into the new domain's bounds, then full-window
    // invalidate so the waveform surface and the playhead column repaint
    // in one frame (the lit S/T pair is the chrome's, the KEYS section's).
    // THE FLIP PUTS THE HOLD OUT HERE AND DERIVES NOTHING (architect
    // 2026-09-29): an S/T flip is always a changed camera at the chokepoint,
    // and unlike the tab switch it does not re-derive the bit on arrival —
    // by ruling ("then just remove that"; hold_derived_on_arrival,
    // viewport.cpp): the anchored start is the anchor's prior place carried
    // across the map (THE ANCHOR above: the playhead's on screen, the
    // center's off it), not a centring of the playhead. Bare 1/2/3/4 across
    // S and T therefore drop the hold; the
    // W/P column switch moves no camera and keeps it.
    clamp_viewport_start(app, audio, ViewportLattice::Exact);
    // A VIEW SWITCH NEVER MOVES THE PLAYHEAD (architect 2026-12-07: "shoudl
    // we have a broader rule, that a view siwtch doens't move the playhead
    // ever? i think that is the intention"; the rule put to him and taken):
    // it stays on the same musical moment, at the same screen column where
    // it is on screen (THE ANCHOR above; off screen the center's music holds
    // and the playhead is where the map puts it), and where it rests on a
    // selected marker or item it stays exactly on it.
    // THE RULE OF EVERY VIEW SWITCH, stated here once: this one's playhead is
    // translated (above) and, where it rests on the focus, re-expressed on it
    // (below); the Warp / Phase Reset switch writes no playhead
    // (GuiActiveViews::switch_active_markers_view_to); the A / B tab switch
    // moves neither tab's playhead, parking the leaving tab's and bringing
    // the entering tab's back where that tab left it
    // (GuiActiveViews::switch_active_tab_view_to).
    // WHERE THE PLAYHEAD RESTS ON THE FOCUS IT RE-EXPRESSES THROUGH THE FOCUS,
    // NOT THROUGH THE CURSOR. The generic translation above is a double round
    // trip — the cursor is already an integer frame in the OLD domain, and
    // mapping it plus rounding again need not return the focused marker's
    // image: at a legal 1/4 slope a marker at source 1001 paints at target
    // 250, whose inverse is source 1000, so the collapse would leave the focus
    // at 1001 with the cursor written to 1000 and every later Space / arrow
    // reading the stale point. So landing on the focus in the new domain IS
    // the correct re-expression of a cursor that rested on it — a correction
    // of the translation's rounding, never a move — the map-change re-land
    // form the singleton tempo step's label-coupling fix established. It
    // lands on the FOCUS whatever the selection's size (architect 2026-07-30,
    // with the collapse dropped): a carried GROUP re-expresses through its
    // focus exactly as a singleton does, which is the whole reason the
    // collapse was droppable.
    // THE GATE IS THE PLAYHEAD ON THE FOCUS BEFORE THE FLIP
    // (playhead_on_focus, asked above in the leaving domain), not a
    // selection standing: where the cursor does not rest on the focus the
    // generic translation stands alone and the selection is not written. On
    // the main page the two gates agree, a selection never standing off the
    // playhead (every road that seats a focus lands the playhead on it, and
    // every road that moves the playhead off it clears the selection;
    // close_history_mode states it); inside the `h` view the live selection
    // stands hidden while the view's own moves leave it, and the gate keeps
    // its focus from pulling a playhead that has left it. An EMPTY selection
    // has no focus and keeps the translation. THE UNDO / REDO RESTORE
    // (Undo::restore_history_entry) settles its selection before this
    // switch with the cursor not yet on it, so the switch translates, and
    // the restore's visual tail lands on the restored focus after it, its
    // own act.
    // PLACED HERE by domain validity: active_audio_view flipped far above and the
    // collapse has run, so source_frame_to_active_domain reads the NEW view's map
    // (the live target-view map cache, which rebuilds on demand and does not wait
    // for the kick below). A pure cursor write with no viewport move, so the
    // viewport anchoring computed just above stands: the landed frame and the
    // generic translation can differ by SEVERAL frames — the double round trip
    // has no one-frame bound, and a more compressed legal product widens it (at
    // the 1/4 slope, source 1002 maps to target 250.5, rounds to 250, and
    // inverses to source 1000) — but the gap stays well under one PAINTED COLUMN,
    // which is what the anchoring cares about: a column is at least ~27 frames at
    // the deepest zoom the product allows. The frame count is not the premise;
    // the column is.
    // THROUGH THE RESEAT, NOT THE LAND (2026-08-19): a TRANSLATION IS NOT A
    // MOVEMENT — the flip maps the same musical instant into the other domain,
    // the closest it can come to not moving the playhead at all, so it must not
    // end an A/B audition as a movement would. The land owner ends it;
    // reseat_playhead_on_marker is the identical lookup and write without it
    // (the rule and the whole exemption set are at Viewport::move_playhead_to,
    // viewport.cpp).
    // INSIDE THE `h` VIEW, WHERE THE VIEW'S FOCUS STANDS, THE ITEM IS THE
    // SUBJECT (architect 2026-12-07: the switch follows the view's selected
    // item), ranking first: THE SAME RULE STATED FOR THE VIEW'S ITEM, the
    // view's focus standing only where the playhead rests on that item's
    // landing (every setter lands it there, and every road that moves the
    // playhead in the view clears the focus: AppState::HistoryMode::focus's
    // clearers, the Left / Right step refusing under it). The live
    // selection is hidden there, so the re-express lands on the item taken
    // above instead — its one frame mapped FORWARD into the arriving domain
    // (history_diff_flag_landing_domain_frame, app_state.h, the view's one
    // landing formula) through the seat's clamp, never a round trip through
    // the inverse map — by the same reasoning and the same reseat, its
    // frame-shaped twin (reseat_playhead_on_domain_frame), the camera the
    // anchoring above, as for a focused marker. The view's coincidence rule
    // at the selectors' arm then seats that item again
    // (auto_select_history_item_at_playhead's carried item). The hidden live
    // selection is not written: the view's exit ends it where the playhead
    // has left it (close_history_mode). With no view focus standing the
    // live focus's gated reseat stands as on the main page.
    if (view_item) {
        reseat_playhead_on_domain_frame(
            app, audio, viewport,
            history_diff_flag_landing_domain_frame(app, audio, *view_item));
    } else if (playhead_on_focus) {
        reseat_playhead_on_marker(app, audio, viewport, app.last_selected_marker);
    }
    // One-shot discrete jump with a domain change: is_target, the viewport, and
    // the warp_frame_map hash all flip, so the displayed plate must change. Render it
    // synchronously and publish the displayed fingerprint now, so the
    // playhead column does not repaint a frame
    // ahead of the deformed waveform. The plate is built from source audio plus
    // the live warp_frame_map, independent of the target render buffer, so this is
    // unaffected by the ensure_ready / rebind_to_source below.
    viewport.kick_waveform_sync();
    gui.invalidate_region(0, 0, app.width, app.height);

    // THIS FORK IS THE RENDER PLAYER'S CLOSE RE-EXPRESS TOO (2026-08-28):
    // GuiRenderPlayer::close takes the same two-arm fork verbatim to hand
    // the engine back to the VIEW's buffer after the player's item, so a
    // change here is a change there.
    if (going_to_target) {
        // S → T: ensure playback is bound to a current target buffer.
        // ensure_ready short-circuits to a clean rebind if no edits
        // have invalidated the cached buffer since the last successful
        // render; waits when a dispatch already stands for the current
        // dirty generation (its completion rebinds — the generation guard
        // at GuiTargetRender, 2026-09-02); otherwise it falls through to
        // trigger()'s cancel-clear-dispatch sequence so a fresh render
        // runs against the current engine input.
        target_render.ensure_ready();
    } else {
        // T → S: cancel any in-flight target render and rebind
        // playback to source.wav. No replacement dispatch — source
        // view's playback reads source.wav across archival renders.
        target_render.rebind_to_source();
    }
}

// SHIFT+S — DROP A PHASE RESET FROM THE WARP COLUMN, STAYING IN THE AUDIO
// VIEW (architect 2026-10-12). The contract is at the declaration (input_handler.h); what lives
// here is the order and why each step is where it is.
//
// THE COLUMN SWITCH FIRST AND THE DROP LAST: switch_active_markers_view_to('P')
// is the W/P WRITER rather than the column entry, the propagate paste's reason
// exactly — the writer's own selection CLEAR must land before the drop, and the
// entry's coincidence auto-select would only be overwritten by the drop's
// single-select one line later. Which is also the whole answer to "does the
// new reset end up selected": the drop single-selects what it creates and
// re-seats the playhead onto it, and nothing after it touches either. THE
// AUDIO VIEW IS NOT TOUCHED (architect 2026-10-12, "source stays source,
// target stays target"): S+W lands in S+P and T+W in T+P, and the one drop
// body (drop_phase_reset_lead_in_at_playhead, phaseresetmarkers_ops.cpp)
// takes the kN/2 OUTPUT-sample lead-in in either view — through the live map
// in source view, one calculation at the drop (drop_at_playhead_source_frame)
// — so the reset lands where it would land in target view, with no domain
// flip under the waveform the reader is holding steady.
//
//   * ONE UNDO ENTRY, and it is the DROP'S OWN push — this body adds none.
//     The entry's three view tags are therefore the standing audio view / P /
//     the standing tab, the view the act LANDED in, which is where Ctrl+Z
//     lands the reader (the restore's contract, the landing-view rule with
//     it, is at UndoEntry, app_state.h). The column he pressed the key IN is
//     not recoverable from a phase-reset entry — op_mode is that entry's KIND
//     and its landing_column its column tag — and the whole act is one press
//     either way.
//   * THE KICK IS LAST, after the drop: the column swap moves a flag-cache
//     FINGERPRINT field, and this kick lands the plate, the column and the
//     new selection's flag in the same frame (the paste's reason,
//     land_paste_in_phase_reset_view — the paste stays in its audio view
//     too, this act's symmetry).
//
// ONE RESET FROM THE PLAYHEAD, WHATEVER THE SELECTION (architect 2026-12-02:
// "dropping a marker should always be from the playhead's position. So the
// long press is always just one marker, one phase reset from the playhead";
// "the expectation is that you'd get one phase reset per drop"): none, one or
// many warp markers selected, the act is the same — the column switch, whose
// clear takes whatever selection stands, then the P drop, which
// single-selects the reset it creates. NO PLACE IS TAKEN (architect
// 2026-11-17, anything goes on the phase-reset column). THE PAINTED EDGE is
// asked after the switch: it is asked in the geometry the reset would paint
// in, and the act that asked for the P column and got there is honest even
// when the reset could not be placed.
void GuiInputHandler::drop_phase_reset_crossing() {
    // The blank/loading guard near the top of on_key already covers this; the
    // helper is defensive for the same reason the S/T chokepoint's own copy is
    // — nothing below it should run against an empty session.
    if (app.loading || audio.total_frames() <= 0) return;
    // ALREADY CROSSED, NOTHING TO DO (architect 2026-08-30): the chord IS
    // the crossing from the warp column, so with the P column standing — S+P
    // or T+P — the act refuses WHOLE, before any switch, and says so. Bare `s`
    // is untouched (in the P column it is the drop). The Drop key's hold
    // dispatches this same chord and meets this
    // same refusal; its face greys past the lock only where NEITHER form
    // would act (the twin rule's arm at redesign_button_enabled): in the P
    // column the plain drop is live wherever its own refusals leave it so,
    // and this refusal alone never greys it; in the warp column this chord
    // is live and the face stands lit with it (architect 2026-12-02: one
    // reset from the playhead whatever the selection). Its
    // hover name's hold line drops exactly where the chord would refuse (the
    // stateful overload, on this same predicate).
    if (!phase_reset_drop_crossing_actionable(app)) {
        notifications.notify(AppState::NotificationClass::Normal,
                             "Already in phase reset view");
        return;
    }
    // THE FLAGS MOVE WITH THE SWITCH, THE NEW RESET AMONG THEM (render.h's
    // FlagWidthMotions, THE COLUMN'S SWITCH; architect 2026-12-04): the
    // warp column's flags captured as painted ahead of the writer's clear,
    // the lane's motion asked after the drop, whose own enter it lands, so
    // the reset expands with the column on the one motion.
    const std::shared_ptr<FlagLaneInk> outgoing = capture_flag_lane(app);
    active_views.switch_active_markers_view_to('P');
    // The drop's remaining refusals — no sample rate, a frame past the EOF
    // wall, silent; a lead-in frame past the painted edge at this zoom,
    // carded (kMarkerDropOffEdgeCard, asked in the P column after the
    // switch, the geometry the reset would paint in) — leave the view where
    // the switch put it: the act asked for the P column and got there, which
    // is honest even when the reset could not be placed, and the act's end
    // seats the reset standing exactly on the playhead there, if any, the
    // column switch being a change of the lane shown
    // (settle_selection_on_playhead, architect 2026-12-17). THE SPENT SELECTION'S LAMP EDGE
    // is the create body's, on its accepted path alone (selection_consumed's
    // inventory, app_state.h): a refusal here leaves Add to Selection lit.
    card_op_refusal(notifications,
                    phase_resets.drop_phase_reset_lead_in_at_playhead());
    ask_flag_lane(app, outgoing);
    viewport.kick_waveform_sync();
}

void GuiInputHandler::set_tab_read_only(char tab_view, bool value) {
    // The contract — sole writer, the tab's state resolved by its letter,
    // damage only when the named tab is the active one, history-less — is at
    // the declaration
    // (input_handler.h). The one caller is the bare-`o` arm above, which the
    // chrome's Read-Only key reaches through that chord.
    ViewState& band = (tab_view == 'B') ? app.tab_b : app.tab_a;
    if (band.read_only == value) return;
    band.read_only = value;
    if (tab_view == app.active_tab_view) viewport.invalidate_top_strip();
}

namespace {
// THE SPRING'S MINIMUM VISIBLE CHANGE, the canvas's (AppState::magnify_spring's
// AT-REST TEST): a quarter of a device px, the plate's subrow, over the
// channel band's half height in device px; 0 where no band is drawn.
double magnify_min_visible_change(const AppState& app) {
    const GuiRect area = waveform_area(app);
    if (area.h <= 0) return 0.0;
    const WaveformChannelBand band = waveform_channel_band(area.h, 0);
    const double half = band.h * 0.5;
    if (!(half > 0.0)) return 0.0;
    return (1.0 / kWaveformSubcells) / half;
}
} // namespace

void GuiInputHandler::set_show_waveform_magnification(bool desired) {
    // The contract — the switch, one of the bit's two writers, sticky,
    // history-less, the gain kick, the spring at the key's edge — is at the
    // declaration (input_handler.h). ONE CALLER: the bare-backtick arm,
    // which the chrome's MAGNIFY key reaches through that chord.
    const uint64_t prior_gain_hash = viewport.waveform_gain_hash();
    // The share on screen now: the spring's value in flight, else the
    // lamp's end (SpringAnimation.start reads its property's value).
    const double from = waveform_magnify_share(app);
    app.show_waveform_magnification = desired;
    const double to     = desired ? 1.0 : 0.0;
    const double change = magnify_min_visible_change(app);
    GuiSpring& spring = app.magnify_spring;
    if (gui_animators_enabled() && change > 0.0)
        spring.animate_to(to, from, change);
    else
        spring.land(to);
    viewport.kick_waveform_sync_if_gain_changed(prior_gain_hash);
    app.magnify_kicked_word = viewport.waveform_gain_hash();
}

void GuiInputHandler::seat_waveform_magnification(bool lit) {
    // The contract — the open's seat, the bit's other writer, before the
    // load, no motion and NO KICK — is at set_show_waveform_magnification's
    // declaration (input_handler.h; architect 2026-12-07). ONE CALLER:
    // seat_lit_lamps.
    app.show_waveform_magnification = lit;
    app.magnify_spring.land(lit ? 1.0 : 0.0);
    app.magnify_kicked_word = viewport.waveform_gain_hash();
}

void GuiInputHandler::tick_magnify_spring() {
    // The rule is at the declaration (input_handler.h; AppState::
    // magnify_spring owns the spring's).
    if (app.magnify_spring.running ||
        (viewport.waveform_gain_hash() != app.magnify_kicked_word &&
         !displayed_basis_frozen(app)))
        viewport.invalidate_waveform_area();
}

void GuiInputHandler::step_magnify_spring(int64_t frame_ns) {
    // The rule is at the declaration (input_handler.h; AppState::
    // magnify_spring owns the spring's).
    GuiSpring& spring = app.magnify_spring;
    if (spring.running) {
        if (!gui_animators_enabled()) {
            spring.land(spring.pending ? spring.pending_position
                                       : spring.final_position);
        } else {
            const GuiCanvasScheme& theme = canvas_scheme();
            const int64_t now =
                frame_ns != 0
                    ? frame_ns
                    : std::chrono::duration_cast<std::chrono::nanoseconds>(
                          std::chrono::steady_clock::now().time_since_epoch())
                          .count();
            spring.do_frame(now,
                            GuiSpringParams{theme.default_spatial_damping,
                                            theme.default_spatial_stiffness});
        }
    }
    if (displayed_basis_frozen(app)) return;
    viewport.kick_waveform_sync_if_gain_changed(app.magnify_kicked_word);
    app.magnify_kicked_word = viewport.waveform_gain_hash();
}

// THE CORNERS' STEP AND THE SEAT'S END (the declarations, input_handler.h;
// the rule at FlagCornerMorphs, render.h).
void GuiInputHandler::step_flag_corners(int64_t frame_ns) {
    FlagCornerMorphs& m = app.flag_corners;
    if (!m.records.empty()) {
        const GuiCanvasScheme& theme = canvas_scheme();
        const GuiSpringParams p{theme.fast_spatial_damping,
                                theme.fast_spatial_stiffness};
        const int64_t now =
            frame_ns != 0
                ? frame_ns
                : std::chrono::duration_cast<std::chrono::nanoseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count();
        for (FlagCornerMorphs::Record& r : m.records) {
            GuiSpring& sp = r.spring;
            if (!sp.running) continue;
            if (!gui_animators_enabled())
                sp.land(sp.pending ? sp.pending_position : sp.final_position);
            else
                sp.do_frame(now, p);
        }
    }
}

// THE ENTERS' AND EXITS' STEP (the declaration, input_handler.h; the rule
// at FlagWidthMotions, render.h).
void GuiInputHandler::step_flag_widths(int64_t frame_ns) {
    FlagWidthMotions& m = app.flag_widths;
    const long long warp_gen  = app.warpmarkers.generation();
    const long long phase_gen = app.phaseresetmarkers.generation();
    if (warp_gen != m.warp_generation || phase_gen != m.phase_generation) {
        m.land_enters_and_exits();
        m.warp_generation  = warp_gen;
        m.phase_generation = phase_gen;
    }
    if (m.rest() && m.asked.empty()) return;
    if (canvas_scroll_veiled(app, audio, keyboard_modal_editor_active())) {
        m.land_all();
        return;
    }
    // THE SYSTEM'S ANIMATIONS GOING OFF IS A SPRING'S TERM: every record
    // lands BUT A MOVE A HELD KEY'S RUN PACES, the hand's own motion, which
    // rides on to its place (render.h's A MOVE, UNDER A HELD KEY'S RUN;
    // canvas_scroll.h's THE PACED SHARE).
    if (!gui_animators_enabled()) {
        std::vector<FlagWidthMotions::Move> paced;
        for (const FlagWidthMotions::Move& mv : m.moves)
            if (mv.paced) paced.push_back(mv);
        m.land_all();
        m.moves = std::move(paced);
        if (m.moves.empty()) return;
    }
    // THE `h` VIEW MOVES THE LANE ALONE (render.h's THE COLUMN'S SWITCH;
    // architect 2026-12-04): each flag's own record lands, the lane's motion
    // steps below.
    if (app.history_mode.active) m.land_flag_records();
    const GuiCanvasScheme& theme = canvas_scheme();
    const GuiSpringParams p{theme.fast_spatial_damping,
                            theme.fast_spatial_stiffness};
    const int64_t now =
        frame_ns != 0
            ? frame_ns
            : std::chrono::duration_cast<std::chrono::nanoseconds>(
                  std::chrono::steady_clock::now().time_since_epoch())
                  .count();
    for (FlagWidthMotions::Enter& e : m.enters)
        if (e.spring.running) e.spring.do_frame(now, p);
    for (FlagWidthMotions::Resize& r : m.resizes)
        if (r.spring.running) r.spring.do_frame(now, p);
    // THE LANE'S MOTION (render.h's THE COLUMN'S SWITCH): the outgoing
    // record ends at the share's first crossing of 1 (no bounce at the end
    // of a collapse), and the motion lands where its spring rests.
    if (m.lane.live) {
        if (m.lane.spring.running) m.lane.spring.do_frame(now, p);
        if (m.lane.spring.value >= 1.0) m.lane.outgoing.reset();
        if (!m.lane.spring.running) m.land_lane();
    }
    for (FlagWidthMotions::Exit& e : m.exits) {
        if (!e.spring.running) continue;
        e.spring.do_frame(now, p);
        if (e.spring.value <= 0.0) e.spring.land(0.0);
    }
    // THE MOVES (render.h's FlagWidthMotions, A MOVE; architect 2026-12-04),
    // each on its own. IN THE HOLD POSTURE, WHILE ITS ACT'S FLIGHT STANDS
    // (GuiCameraFlight::act its own act's, the act that started or last
    // retargeted it, and its landing the one the act left), the shown place
    // is the flight's own share of the way from the x the flag was painted
    // at to the x its committed place paints at on the landing — this
    // frame's share, the
    // flight stepped ahead of this hook (main.cpp's pre-paint): one motion,
    // no second spring (a paced Move's own place stepped beside it on its
    // leg, and `rode_spring` noting whether this frame's share was still a
    // spring's, both read only where its ride is cut short, below). A HELD
    // MOVE OFF THE FLIGHT'S SHARE: a paced one by its own rule (A PACED
    // MOVE OFF ITS FLIGHT'S SHARE, below, which may hand it to the next);
    // ONE RULE FOR EVERY OTHER, whether the flight
    // ended (its rest, a contact's catch, another act's retarget) or never
    // began (the camera did not move, or the landing was the camera shown,
    // or the flight standing is an earlier act's whose landing the hold
    // met): THE FLAG GOES ON FROM WHERE IT WAS PAINTED, on its own spring
    // from the displayed place its shown x (its anchor's, where no flight
    // frame moved it) stands on under the camera as it stands now, so
    // nothing jumps. ELSE ITS OWN SPRING, ON THE TRIM'S PAIR
    // (the theme's default spatial spring, AppState::TrimScrimMotion's), its
    // at-rest test a quarter of a device px in displayed frames at the zoom
    // standing, re-read every frame; it lands where the spring rests.
    const double quarter = item_viewport_basis(app, audio).spp / 4.0;
    const GuiSpringParams spatial{theme.default_spatial_damping,
                                  theme.default_spatial_stiffness};
    const GuiCameraFlight& f = app.camera_flight;
    for (FlagWidthMotions::Move& mv : m.moves) {
        if (!mv.held) continue;
        const double target = mv.spring.pending ? mv.spring.pending_position
                                                : mv.spring.final_position;
        const double q =
            painter_samples_per_pixel(app, audio, waveform_area(app));
        const GuiCameraPose land{mv.land_zoom, mv.land_start, mv.land_origin};
        if (f.live && f.act == mv.act && f.to == land) {
            mv.engaged = true;
            mv.rode_spring = !f.paced && f.spring.running;
            if (mv.paced) (void)step_paced_place(mv.spring, now);
            const double x_to = displayed_x_at(
                target, static_cast<double>(mv.land_start), q, mv.land_origin);
            mv.shown_x = mv.x_from + f.spring.value * (x_to - mv.x_from);
            // THE SAME PLACE IN THE DISPLAYED DOMAIN, on the camera this
            // frame places (the live fields while the flight stands): what
            // an exit or a lane capture taken now collapses at.
            if (q > 0.0)
                mv.shown_place = displayed_frame_at_x(
                    mv.shown_x, static_cast<double>(app.viewport_start_sample),
                    q, app.viewport_lattice_origin);
            continue;
        }
        // A PACED MOVE OFF ITS FLIGHT'S SHARE (render.h's A MOVE, UNDER A
        // HELD KEY'S RUN) leaves its hold in one of two ways. ITS RIDE CUT
        // SHORT — the camera standing is not the landing the hold seated
        // and no live flight goes to it (a contact's catch, any other end
        // of the flight short of it) —: the flag GOES ON FROM WHERE IT WAS
        // PAINTED, its shown x's place on the camera as it stands now, in
        // one of two ways by what carried it last. THE RUN'S OWN PACED RIDE
        // (a paced flight; a spring's flight whose spring had come to rest,
        // its leg alone moving the camera; or no flight, its own leg at a
        // wall): AT THE RUN'S STRAIGHT PACE to its committed place over the
        // time its leg had left (its paced place's, stepped on the act's
        // one leg, act_run_leg, whichever carried it), and stops dead; it
        // is then a paced Move not held (the erase pass below), so a step
        // that follows continues it (ask_flag_moves' `goes_on`). A SPRING'S
        // FLIGHT STILL ON ITS SPRING (`rode_spring`: the flight a step's
        // leg was re-based onto in the air, rebase_flight_leg — under the
        // lit hold the car's undo or redo inside the run): the travel left
        // is that spring's, which the leg's time says nothing about, so the
        // record is paced no more and goes by THE ONE RULE FOR EVERY OTHER,
        // below, on its own spring (the erase pass, `goes_on` and "Remove
        // animations" then read it as the spring's Move it is; under
        // "Remove animations" no flight's spring is left running here,
        // step_camera_flight landing it ahead of this hook). So too a paced
        // ride with no time left (a pace of nothing): its spring rests at
        // once where the flag already stands at its place, and nothing
        // lands it short of it. ITS
        // LANDING STANDING (the camera on it, or a flight going to it):
        // WHERE IT RODE ITS ACT'S FLIGHT, that flight arrived and it LANDS.
        // WHERE NO FLIGHT OF ITS ACT CARRIES IT — the step could not move
        // the camera, the hold at a song's wall, an earlier step's flight
        // perhaps still in the air — IT STAYS HELD ON THE SCREEN AND
        // LEAVES ITS COLUMN FROM THE PLACE AS SHOWN: from the x its flag
        // was painted at (`x_from`) to the x its committed place paints at
        // on the brain's landing, on ITS OWN LEG'S SHARE, its paced place
        // read as a share of its travel from `leg_from`. Its x is then that
        // share's alone, whatever camera still moves under it, so it never
        // jumps to its committed frame and never steps back; at its arrival
        // the camera stands on that landing and the record lands, the flag
        // where it was last laid.
        if (mv.paced && q > 0.0 && camera_pose(app) != land &&
            !(f.live && f.to == land)) {
            const double v = mv.spring.velocity;
            const double left =
                v != 0.0 ? std::fabs(target - mv.spring.value) / std::fabs(v)
                         : 0.0;
            if (!mv.rode_spring && left > 0.0) {
                mv.held = false;
                const double from = displayed_frame_at_x(
                    mv.shown_x, static_cast<double>(app.viewport_start_sample),
                    q, app.viewport_lattice_origin);
                mv.spring.hand_over(target, from, (target - from) / left,
                                    quarter, mv.spring.clock());
                continue;
            }
            mv.paced = false;
        }
        if (mv.paced) {
            if (mv.engaged) {
                mv.held = false;
                mv.spring.land(target);
                continue;
            }
            const bool arrived = step_paced_place(mv.spring, now);
            const double span = target - mv.leg_from;
            const double share =
                span != 0.0 ? (mv.spring.value - mv.leg_from) / span : 1.0;
            if (q > 0.0) {
                const double x_to = displayed_x_at(
                    target, static_cast<double>(mv.land_start), q,
                    mv.land_origin);
                mv.shown_x = mv.x_from + share * (x_to - mv.x_from);
                mv.shown_place = displayed_frame_at_x(
                    mv.shown_x, static_cast<double>(app.viewport_start_sample),
                    q, app.viewport_lattice_origin);
            }
            if (arrived) mv.held = false;
            continue;
        }
        mv.held = false;
        if (!(q > 0.0) || !(quarter > 0.0)) continue;
        const double from = displayed_frame_at_x(
            mv.shown_x, static_cast<double>(app.viewport_start_sample), q,
            app.viewport_lattice_origin);
        mv.spring = GuiSpring{};
        mv.spring.animate_to(target, from, quarter);
    }
    std::erase_if(m.moves, [&](FlagWidthMotions::Move& mv) {
        if (mv.held) return false;
        if (!(quarter > 0.0)) return true;
        // THE RUN'S PACE IN PLACE OF THE SPRING, landed at its arrival.
        if (mv.paced) return step_paced_place(mv.spring, now);
        mv.spring.set_min_visible_change(quarter);
        mv.spring.do_frame(now, spatial);
        return !mv.spring.running;
    });
}

// THE MOVE'S DAMAGE (the declaration, input_handler.h; render.h's
// FlagWidthMotions, A MOVE): while it runs, the waveform's area — the rows
// from the surface's first down the waveform, so the flags' strip the flag
// crosses and the playhead's line riding it — which invites each frame (the
// trim's slide's pattern, tick_trim_scrim); AND WHILE THE LEAD-IN'S BAND
// RIDES ITS FLAG'S MOTION (GuiPaintHandler::lead_in_band_moving; render.h's
// THE PHASE-RESET LEAD-IN BAND), the same area, the band's every place in
// it; nothing at rest.
void GuiInputHandler::tick_flag_move() {
    if (!app.flag_widths.moves.empty() || paint_handler.lead_in_band_moving())
        viewport.invalidate_waveform_area();
}

void GuiInputHandler::lower_flag_seats() {
    app.flag_corners.seat        = false;
    app.flag_corners.rekey       = false;
}

void GuiInputHandler::tick_trim_scrim() {
    // The rule is at the declaration (input_handler.h; AppState::trim_scrim
    // owns the springs').
    if (app.trim_scrim.begin.running || app.trim_scrim.end.running)
        viewport.invalidate_waveform_area();
}

void GuiInputHandler::step_trim_scrim(int64_t frame_ns) {
    // The rule — land, hold, slide, in that order — is at AppState::
    // trim_scrim (app_state.h).
    AppState::TrimScrimMotion& m = app.trim_scrim;
    const double begin = static_cast<double>(app.trim.begin_frame);
    const double end   = static_cast<double>(app.trim.end_frame);
    const bool shows = !app.loading && audio.total_frames() > 0 &&
                       trim_stands_in_view(app);
    if (!shows || !m.seated || m.tab != app.active_tab_view) {
        m.begin.land(begin);
        m.end.land(end);
        m.seated = shows;
        m.tab    = app.active_tab_view;
        return;
    }
    const bool animate = gui_animators_enabled();
    const auto retarget = [&](GuiSpring& spring, double to) {
        const double standing_end =
            spring.pending ? spring.pending_position : spring.final_position;
        if (standing_end == to) return;
        const double change = trim_scrim_min_visible_change(app, audio, to);
        if (!animate || !(change > 0.0)) {
            spring.land(to);
            return;
        }
        spring.animate_to(to, spring.value, change);
    };
    const bool hold = app.region_drag.active && !app.region_drag.select;
    // A TRIM FLAG'S DRAG HOLDS ITS BOUND UNDER THE HAND: that edge lands on
    // the store at once at every frame (AppState::trim_scrim's drag case).
    const AppState::TrimFlagPress& flag = app.trim_flag_press;
    const bool flag_drag = flag.active && flag.moved;
    if (!hold) {
        if (flag_drag && flag.which == GuiTrimFlag::Begin) m.begin.land(begin);
        else retarget(m.begin, begin);
        if (flag_drag && flag.which == GuiTrimFlag::End) m.end.land(end);
        else retarget(m.end, end);
    }
    const GuiCanvasScheme& theme = canvas_scheme();
    const GuiSpringParams params{theme.default_spatial_damping,
                                 theme.default_spatial_stiffness};
    const int64_t now =
        frame_ns != 0
            ? frame_ns
            : std::chrono::duration_cast<std::chrono::nanoseconds>(
                  std::chrono::steady_clock::now().time_since_epoch())
                  .count();
    for (GuiSpring* spring : {&m.begin, &m.end}) {
        if (!spring->running) continue;
        const double to = spring->pending ? spring->pending_position
                                          : spring->final_position;
        const double change = trim_scrim_min_visible_change(app, audio, to);
        if (!animate || !(change > 0.0)) {
            spring->land(to);
            continue;
        }
        spring->set_min_visible_change(change);
        spring->do_frame(now, params);
    }
}

void GuiInputHandler::set_trim_armed(bool desired) {
    // The contract — sole writer, per-project, history-less — is at the
    // declaration (input_handler.h). The key's face is the chrome's: the
    // KEYS section follows the bit at the next tick (ui_snapshot.cpp).
    app.trim_armed = desired;
    // THE RADIO (architect 2026-11-10: "1 radio"): TRIM's lit
    // edge puts ADD SEL out — the two lamps each arm the next waveform
    // drag. The off edge puts nothing out.
    if (desired && app.add_to_selection) {
        app.add_to_selection = false;
    }
}

void GuiInputHandler::darken_sweep_lamps() {
    // The contract — the two sweep lamps, each through its own off road, the
    // one caller — is at the declaration (input_handler.h; architect
    // 2026-11-25).
    if (app.trim_armed) set_trim_armed(false);
    if (app.add_to_selection) {
        app.add_to_selection = false;
    }
}

void GuiInputHandler::seat_lit_lamps(const DeviceLitLamps& lamps) {
    // The rule — each bit through its own owner, MAGNIFY seated, not
    // switched — is at the declaration (input_handler.h; architect
    // 2026-11-24, MAGNIFY's seat 2026-12-07).
    if (lamps.restrict) playback_lifecycle.toggle_restrict();
    if (lamps.release)  playback.release_device();
    seat_waveform_magnification(lamps.magnify);
}

void GuiInputHandler::settle_device_release_lamp() {
    // The rule — the lamp's bit's one writer — is at the declaration
    // (input_handler.h; architect 2026-11-26).
    app.device_released = playback.device_released();
}
