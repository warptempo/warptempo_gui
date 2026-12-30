// on_key dispatch helpers. Each is a GuiInputHandler method declared in
// input_handler.h; on_key calls them in sequence (if (handle_X(...))
// return;). Grouped here to keep input_handler.cpp focused on the event
// entry points and the pointer paths.

#include "input_handler.h"

#include "file_loader.h"     // source_load_dry_run (the Open project picker's act)
#include "folder_overlay.h"  // the player's and the picker's key routers (the list walk)
#include "frame_format.h"    // format_authored_frame (the revert act's line)
#include "marker_store_validate.h"  // first_past_eof_wall_defect (the three
                                    // promote roads' shared wall guard)
#include "project_model.h"   // resolve_project / enumerate_project_names
#include "prompt.h"          // GuiCloseTarget (the Open project picker's reopen)
#include "renders_dir.h"     // project_batch_root (the sweep's and the load
                             // in place's batch root)
#include "history_diff.h"
#include "phase_reset_clipboard.h"  // warp_marker_label_name / warp_marker_propagates
#include "phase_reset_propagate.h"  // format_domain_timestamp (the family's one register)
#include "paint_handler.h"
#include "render.h"
#include "render_pipeline.h"
#include "settings_io.h"
#include "score_pages.h"     // score_folder_of (the add score list's question)
#include "score_viewer_file.h"  // score_viewer_project_folder (the trim presets' file)
#include "trim_presets_file.h"
#include "text_editor.h"
#include "warp_frame_map_view.h"  // source_frame_to_active_domain (the diff-flag
                                  // cycle's playhead-anchored seed)
#include "warpmarkers.h"
#include "warp_frame_map_build.h"  // slice_to_warp_markers

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// (THE HISTORY-UNAVAILABLE SENTENCE lives at history_diff.h, beside the module
// that composes the reason it prefixes; THE CHECKPOINT-PUBLISHING SENTENCE at
// notifications.h, the save owner raising it too: the account of each one's
// readers is there.)

// The lane model's one predicate — see the declaration for the two readers and
// the rationale. A non-empty selection IS the marker lane: with a focus standing,
// the bare horizontal arrows move that MARKER and the cursor rides along. The
// expression lives at marker_selection_standing (app_state.h), where the
// keys' faces (the KEYS section's enabled bits) can read it too.
bool GuiInputHandler::playhead_in_marker_lane() const {
    return marker_selection_standing(app);
}

// Source-view read-only allowlist. True when key+mods is not on the allowlist
// and should be dropped.
//
// AN INPUT ROUTING GATE, outside the guard topology: it decides whether a
// press reaches a command at all, judges no data, and has no error arm and no
// producer; the swallowed press cards only for a chord chord_is_bound admits
// in the standing mode, a message rather than an error arm. Where the gate is
// the SOLE defense for a mutation it says so (the is_playhead_step entry
// below), and a deeper check on the same route is justified or deleted —
// an unreachable one is deleted rather than the gate's inventory widened.
//
// WHAT READ-ONLY PROTECTS, in one sentence (architect 2026-08-07): read-only
// protects the AUTHORED
// MUSICAL CONTENT — the two marker stores and the engine settings — AND NOTHING
// ELSE. The per-tab BAND is not content: viewport, zoom, playhead, TRIM and the
// read_only bit itself are all read-only-LEGAL, and so are SAVE and RENDER,
// which author nothing — a save writes the state the tab already holds and a
// render reads it — and so is THE OPEN PROJECT PICKER on Ctrl+O (2026-08-28),
// which leaves this session for another project rather than writing
// into it.
// THE DRIVING CASE IS TRIM'S (the architect's own): a finished section's tab
// locked against accidental marker movement, while its trim window is moved
// freely to compare a passage against the other tab in target view, re-rendered,
// and saved. TRIM'S OWN DATA MODEL SAYS BAND RATHER THAN CONTENT — it
// lives in ViewState beside the viewport and the zoom, it has NO undo, and it
// never dirties the session.
// ADMITTING Ctrl+S IS CONSISTENT with the close prompt's Save answer, which
// saves from a locked tab —
// GuiPrompt::activate_response calls GuiSaveOps::save with no read-only check of its own,
// and the prompt block sits at the TOP of on_key, far above this gate.
// WHAT STAYS BLOCKED, the authoring vocabulary, dropped here at the gate rather
// than admitted for a deeper owner refusal: the marker drop / status-toggle /
// position-nudge / Delete chords, the flag editor's and the BPM form's openers,
// the label paste (Shift+Return, the Open Text Editor key's hold, 2026-11-10), `i`,
// undo/redo (Ctrl+Z / Ctrl+Shift+Z), the propagate's two PASTES (Ctrl+P and
// Ctrl+Shift+P, the PASTE key's tap and hold — each rewrites a store and
// pushes; their COPY, bare P, is admitted, is_phase_reset_copy below) — and
// `'`, the `h` view's load-in-place, which replaces the whole authored state
// (2026-09-01).
// `;`, THE SETTINGS PAGE, IS ADMITTED (2026-10-21, by the architect's
// 2026-09-04 rule — THE LOCK GOVERNS THE KEYS, NOT THE
// EDITOR): the settings editor authors the device keys and the score's
// folder, none of them a key the lock protects (the piece's four typed
// engine keys left, 2026-12-09; settings_editor.cpp's open), so dropping
// the opener here would leave a locked
// tab no road to the device keys at all. THE FACE FOLLOWS: the Settings
// button is in neither redesign_button_enabled's read-only arm nor
// iteration_lock_greys.
// The deeper owner refusals — do_undo / do_redo's per-entry target-tab check
// (undo.cpp), and the pointer AUTHORING refusals (input_pointer.cpp: the marker
// drag arm, the flag editor's double-click open, the empty-lane marker drop) —
// are the cross-tab and pointer paths' own refusals, not the
// primary surface for these chords.
// THE POINTER TRIM ROUTE CARRIES NO READ-ONLY REFUSAL either (the sweep,
// write_trim_from_sweep, input_trim.cpp), so the whole trim family — keyboard and pointer — is read-only-legal by ONE
// rule with no site to disagree with it.
// THE LOCK HAS A FACE, AND THIS FUNCTION OWNS THE CHORD HALF OF IT (architect
// 2026-08-15): a roster button wears the disabled face while the active tab is
// locked exactly where its chord is one this allowlist drops, so the toggle
// looks the way the `h` history view already looks. THE BUTTON SET IS
// ENUMERATED ONCE, at redesign_button_enabled's read-only mode statement
// (app_state.h); THE CHORDS, derived against the return below,
// are the FOUR marker verbs (bare `s`, Delete, Ctrl+D, Ctrl+N), FLATTEN in the
// iteration group (Ctrl+F), THE ITERATION PAIR in that same
// group (Ctrl+B and bare `i`), UNDO and REDO (Ctrl+Z, Ctrl+Shift+Z, and
// their holds' internal UndoAll / RedoAll riding the same faces), the LOAD IN PLACE
// (bare `'`, the `h` view's),
// and THE FOUR CARDINAL ARROWS (Up/Down dropped outright; Left/Right dropped
// only in the marker lane, through the is_playhead_step entry, whose lane term
// is the shared owner horizontal_arrow_step_lock_admits that the face reads
// too). FLATTEN is the one whose face does not read the lock directly —
// tempo_flatten_actionable composes authoring_locked itself — and it greys
// with the rest all the same. The drop's SHIFTED
// chord (Shift+S, 2026-08-28) rides that face rather than asking for a second
// one: the button is greyed by the same arm, and a greyed button's shift press
// is consumed with its plain one.
// THE PROPAGATE FAMILY ON THE MIRROR: its two PASTES, blocked here, are the
// PASTE key's tap and hold (2026-11-08), a face that greys on the lock; its
// COPY, bare P, admitted here, is the COPY key, lit on a locked tab
// (architect 2026-11-17). The other direction — a button lit on a
// locked tab whose chord drops here — is EMPTY. THE MIRROR IS
// HAND-LISTED at
// redesign_button_enabled (app_state.h) rather than derived by walking the
// chord table through this predicate, and the two classes that walk gets wrong
// are recorded there — chords claimed ABOVE this gate, whose "blocked" here is
// vacuous, and the buttons the ruling deliberately leaves lit. SO A CHANGE TO
// THE ADMISSIONS BELOW NEEDS A HAND EDIT THERE; nothing else in the product
// reads this gate for a face — and the TWO STATE-DEPENDENT admissions a face
// mirrors are each read off their own owner rather than off this gate: the
// horizontal arrows' lane term (horizontal_arrow_step_lock_admits) and
// bare `i`'s off edge, whose admission turns on the lamp's own bit, which the
// Grid Iterations key's arm composes for itself.
bool read_only_key_blocked(const AppState& app, GuiKey key,
                           GuiInputState mods) {
    const bool ctrl  = mods.ctrl;
    const bool shift = mods.shift;
    const bool alt   = mods.alt;
    const bool is_o =
        (key == GuiKeys::O && !ctrl && !shift && !alt);
    // THE OPEN PROJECT PICKER (architect 2026-08-28), Ctrl+O — the same letter
    // as the escape chord above and a wholly different act, which is why each
    // gets its own term rather than one loosened test. It is admitted on the
    // header's own standard, exactly as Ctrl+S is: the picker
    // authors nothing — it lists the projects, and choosing one REOPENS the
    // program around another project, discarding this session rather than
    // writing into it, so there is no marker and no engine setting for the lock
    // to protect. Ctrl-exact, through the shared predicate the dispatch arm
    // reads, so the key and this gate cannot drift.
    const bool is_open_project = is_open_project_key(key, mods);
    // REVERT, Ctrl+Alt+O (architect 2026-09-13), admitted on Open's own
    // standard: the act reopens this project from disk, discarding the
    // session rather than writing into it, so there is no marker and no engine
    // setting on disk for the lock to protect. Ctrl+alt-exact through the
    // shared predicate the dispatch arm reads. THE ITERATION LOCK INHERITS
    // THE ADMISSION (iteration_lock_key_blocked falls through to this list),
    // exactly as it inherits Ctrl+O's: the reopen wipes the session's
    // brackets with every other per-project posture, the same thing Ctrl+O's
    // reopen does.
    const bool is_revert_project = is_revert_project_key(key, mods);
    const bool is_play_pause = is_play_pause_key(key, mods);
    // THE A/B AUDITION (2026-08-26) is admitted on the header's own standard:
    // it plays and switches tabs — playback and navigation, both already on
    // this list — and writes no store, no setting and no trim. Shift-exact,
    // the dispatch arm's own spelling through the shared predicate.
    const bool is_ab_audition = is_ab_audition_key(key, mods);
    // The horizontal arrows step the PLAYHEAD one step in the active column's
    // unit (bare only), and
    // they are admitted ONLY in the waveform lane, where that step is pure
    // navigation. In the MARKER lane (a non-empty selection) the very same press
    // steps the playhead AND the marker under it — a position nudge in either
    // column, or on the warp column in target view the warp nudge, the
    // governor's cent — which is authoring, and this
    // gate is the sole read-only defense on ALL THREE routes:
    // position_nudge_prologue carries
    // no internal read-only check of its own. So a locked tab holding a selection REFUSES the
    // arrows outright (a consumed no-op); it does not fall back to the
    // waveform-lane step — this project has no gesture fallbacks. Leaving the
    // marker lane is any DESELECTING route (the lane model at
    // playhead_in_marker_lane).
    // NOT the audition scrub: that is the waveform's one-shot POINTER act
    // (scrub_act_at — the lower half's motionless-release click act, its one
    // entry), a different act on a different surface, untouched here
    // and the sole owner of the "scrub" name.
    // THE LANE TERM READS ITS ONE OWNER (horizontal_arrow_step_lock_admits,
    // app_state.h — 2026-08-30): the Left / Right
    // buttons' disabled face reads the same owner, so the lock's refusal and
    // the grey are one decision.
    // IT ADMITS THE BARE FORM, the one the horizontal pair binds
    // (chord_is_bound, gui_input.h); an unbound modified arrow needs no
    // admission and is
    // silent whichever side of this gate it lands on.
    const bool is_playhead_step =
        ((key == GuiKeys::Left || key == GuiKeys::Right) &&
         !ctrl && !alt && !shift &&
         horizontal_arrow_step_lock_admits(app));
    // HOME / END IN BOTH FORMS — bare (the trim-bound jump) and SHIFT (the
    // whole-piece jump, architect 2026-09-26; on Shift 2026-10-24). Both are
    // pure navigation: they move the cursor, stop
    // an audition and clear a selection, and write no store at all, so the
    // shifted shape is admitted on exactly the reason the bare one is. Ctrl
    // and alt forms bind nothing and stay refused.
    const bool is_home_end =
        ((key == GuiKeys::Home || key == GuiKeys::End) &&
         !ctrl && !alt);
    // WAVEFORM MAGNIFICATION, the bare backtick (architect 2026-09-22): a
    // display
    // posture about the picture, authoring nothing the lock protects, so it
    // is admitted on a locked tab — and under the grid-iterations lock, whose
    // gate falls through to this list, where it toggles as anywhere else.
    const bool is_waveform_magnification =
        is_waveform_magnification_key(key, mods);
    // THE CENTRE KEY, bare `c`: navigation, writing no store — a camera and
    // the hold posture — so it is admitted here, and under the
    // grid-iterations lock, whose gate falls through to this list.
    const bool is_center =
        (key == GuiKeys::C && !ctrl && !shift && !alt);
    // RESTRICT, bare `r` (architect 2026-10-29): a
    // sticky lamp about where the user's play may run, authoring nothing
    // the lock protects, so it is admitted on a locked tab and under the
    // grid-iterations lock, whose gate falls through to this list.
    const bool is_restrict =
        (key == GuiKeys::R && !ctrl && !shift && !alt);
    // Bare 1 / 2 / 3 / 4, the ABSOLUTE selectors, one axis each (Source /
    // Target / Warp / Phase Reset, architect 2026-10-14), the axes' only
    // keyboard road: PURE NAVIGATION, WRITING NO STORE AT ALL. They RUN the
    // `t`/`p` handler BODIES (switch_active_audio_view_to,
    // switch_active_markers_view_to) and nothing else, and those reach no
    // store write — iteration mode is TARGET-LEGAL, so entering target view
    // wipes nothing (switch_active_audio_view_to, input_handler.cpp).
    const bool is_view_selector =
        ((key == GuiKeys::Digit1 || key == GuiKeys::Digit2 ||
          key == GuiKeys::Digit3 || key == GuiKeys::Digit4) &&
         !ctrl && !shift && !alt);
    // BARE 5 / 6, THE TAB PAIR (architect 2026-11-24): the A/B tab switch,
    // navigation — the tab's value-shaped band alone, no store — so a locked
    // tab admits it, the switch out of a locked tab among it.
    const bool is_tab_selector = is_tab_selector_key(key, mods);
    // THE WALK: bare Tab / Shift+Tab — pure navigation, its camera the
    // landing owner's (Viewport::land_subject). No ctrl: the two marches are
    // their own entry below. No alt: no Alt spelling of Tab binds.
    const bool is_tab_cycle = (!ctrl && !alt && key == GuiKeys::Tab);
    // THE TWO MARCHES, Ctrl+Tab forward and Ctrl+Shift+Tab back (architect
    // 2026-11-24, the walk keys' holds): two tab switches, two marker steps
    // and two `c`s, all navigation, one answer for both directions.
    const bool is_march = is_march_key(key, mods);
    // (Esc needs no admission: it never reaches this gate, the editor's
    // cancel arriving only under an editor, whose route takes it above —
    // architect 2026-10-30, the roster and the editors' keys the two
    // producers of every key.)
    // THE SAVE (architect 2026-08-07). It writes the state the tab already
    // holds — it authors nothing — and the close prompt's Save answer saves
    // from a locked tab through the very same owner (the header's consistency
    // note). Ctrl-exact, exactly the dispatch arm's own spelling.
    const bool is_save =
        (ctrl && !shift && !alt && key == GuiKeys::S);
    // THE PUBLISH CHORD, Ctrl+Shift+S through its shared predicate, in both
    // views (architect 2026-11-24: Save and Commit on the main page, Force
    // Save and Commit in the `h` view), admitted for the save's
    // reason: a checkpoint, a pull's fast-forward or a check authors
    // nothing on this tab (a pull that changes the open piece asks first and
    // reopens it through the Revert road, which this gate admits too).
    const bool is_publish = is_publish_key(key, mods);
    // THE RENDER CHORDS (architect 2026-08-07), both of them, spelled as their
    // dispatch arms are (handle_render_dispatch_keys). A render READS the
    // authored state and writes audio; it changes no marker
    // and no engine setting, so the lock has nothing to protect from it.
    // What each chord renders is that body's table (the Render key's tap and
    // hold, architect 2026-12-08), and the lock admits every row of it. THE TWO
    // COMMIT ACTS ARE ADMITTED THROUGH THEIR ONE CHORD, Ctrl+Shift+S
    // (is_publish above): a save and a checkpoint publish
    // the state the tab already holds and author nothing.
    // ONE ADMITTED ROUTE WRITES A STORE, and it is RATIFIED rather than merely
    // tolerated (architect 2026-08-07): the ITERATION SWEEP's success tail wipes every
    // marker's iter bracket (wipe_iter_state).
    // The bit is global rather than per-tab, so a tab locked while iteration
    // mode already stood can reach that write. THE ARCHITECT'S THREE REASONS:
    // (1) iteration brackets are NEVER SAVED — session-only, outside the undo
    // domain (2026-09-10), excluded from the render recipe, so nothing the
    // lock protects reaches disk; (2) the wipe MUTATES NO MARKER PERMANENTLY, clearing
    // session-only fields and leaving every authored position, tempo and label
    // exactly as it found them; and (3) the sweep LEAVES ITS OWN TRACE in the
    // tmp/ folder — the act is self-documenting output, not silent
    // authoring, which is the property that makes it unlike everything the gate
    // blocks. A locked tab that renders a sweep ends it in the same bracketless
    // state a writable one does. `i` is admitted ONLY AS THE OFF EDGE
    // (is_iteration_off_edge, below), so the mode cannot be entered by key in
    // a locked tab, and can always be left.
    const bool is_render =
        (ctrl && alt && !shift && key == GuiKeys::R);
    const bool is_render_misc =
        (ctrl && alt && shift && key == GuiKeys::R);
    // RESET TRIM (architect 2026-08-07; on its key 2026-11-08):
    // Shift+T, the PRESETS key's hold, maximizes the trim window back to the
    // full song. Trim is
    // BAND, not content (the header), so it is admitted, and the lock
    // changes nothing of it: the maximizer's identity guard, its
    // trim-mutation playback stop and the framing of the whole song its
    // write ends with (handle_trim_clear_both, architect 2026-12-30) are
    // the same code taking the same decisions. The term is named for the ACT
    // rather than a key, so a move of its key is a spelling change here.
    const bool is_trim_maximize = is_trim_reset_key(key, mods);
    // BARE `t`, THE TRIM PRESETS LIST (architect 2026-10-28): the
    // list's acts write the TRIM, which is band (the header's 2026-08-07
    // ruling, the maximizer's admission above), and the list's own
    // device-local file, never the piece — so the opener is admitted on a
    // locked tab and, the iteration gate falling through to this list, under
    // grid iterations, the trim family's answer there too. Bare-exact, the
    // dispatch arm's own spelling.
    const bool is_trim_presets =
        (key == GuiKeys::T && !ctrl && !shift && !alt);
    // BARE `w`, THE TRIM ARM LAMP (architect 2026-11-07): the
    // sweep it arms writes the TRIM, which is band (the header's 2026-08-07
    // ruling, the maximizer's admission above), so the lamp is admitted on a
    // locked tab and, the iteration gate falling through to this list, under
    // grid iterations — `t`'s answer. Bare-exact, the dispatch arm's own
    // spelling.
    const bool is_trim_arm =
        (key == GuiKeys::W && !ctrl && !shift && !alt);
    // ADD TO SELECTION (architect 2026-08-18), and it is admitted on the
    // header's own standard rather than a new one: the chord flips a session
    // bit that changes what a PLAIN FLAG CLICK means, and the click it enables
    // — the ctrl-branch membership toggle — is a SELECTION act, which this
    // gate has never blocked. A locked tab selects markers by the plain flag
    // press, by the barrel's membership toggle and by the roster's marker
    // walk (Next / Previous Marker); this lamp is the toggle's sticky form,
    // the one spelling of that vocabulary a finger alone can reach (architect
    // 2026-10-30, the pen and the finger the whole input). Nothing it
    // enables writes a store: membership, focus and the playhead are all
    // navigation. Bare-exact, exactly the dispatch arm's own spelling.
    const bool is_add_to_selection =
        (!ctrl && !shift && !alt && key == GuiKeys::K);
    // BARE `l` — THE RENDER PLAYER (2026-08-28) — is admitted on the header's
    // own standard: it plays a rendered wav through the engine and authors
    // nothing; the player's one authoring act, the Load in place button,
    // refuses on a locked tab inside the player (the lock's rule, at the act).
    const bool is_play_renders =
        (!ctrl && !shift && !alt && key == GuiKeys::L);
    // SHIFT+L — THE DELETE OF EVERY BATCH FOLDER, the Play Renders key's
    // hold (architect 2026-12-18) — is admitted on bare `l`'s own standard:
    // the renders under `tmp/` are output, never authored state, and the
    // player's own deletes already run on a locked tab. Exact through the
    // shared predicate the dispatch arm reads; the iteration lock inherits
    // the admission (iteration_lock_key_blocked falls through to this list).
    const bool is_delete_batch_renders = is_delete_batch_renders_key(key, mods);
    // THE VALUE PAIR — Ctrl+Shift+J and Ctrl+J (2026-08-29) — is
    // admitted on the header's own standard: neither authors anything. The
    // copy composes the focused marker's resolved value and hands it to the
    // platform's clipboard; the jump switches the A/B tab, selects the
    // marker that value came from, lands the playhead on it and centres it —
    // a tab switch, a selection, a playhead and a camera, every one of them
    // navigation this gate has never blocked.
    // Exact through the shared predicates, so these two entries and the
    // dispatch arms cannot drift. THE FACE FOLLOWS THE KEYS: Jump to Defining
    // Marker, the button that carries both (the copy its shift twin), is not
    // in redesign_button_enabled's read-only arm, so a locked tab leaves it
    // lit exactly as it leaves both chords live.
    const bool is_copy_value          = is_copy_value_key(key, mods);
    const bool is_jump_to_value_source = is_jump_to_value_source_key(key, mods);
    // BARE P, THE PHASE-RESET COPY (architect 2026-11-17: "We should
    // allow copy in read-only, the copy phase resets button."), admitted on
    // the header's own standard, the value copy's beside it: it reads the
    // selected run's phase resets into the session clipboard and writes no
    // store, no setting and no trim. ITS TWO PASTES STAY BLOCKED (Ctrl+P and
    // Ctrl+Shift+P, each rewriting a store and pushing; the PASTE key greys
    // on the lock): a clipboard filled on a locked tab pastes on a writable
    // one. Bare-exact through the shared predicate the dispatch arm reads,
    // so the ctrl-bearing pastes cannot reach this admission. THE FACE
    // FOLLOWS: the COPY key's arm in redesign_button_enabled reads no lock.
    // THE ITERATION LOCK INHERITS THE ADMISSION (iteration_lock_key_blocked
    // falls through to this list).
    const bool is_phase_reset_copy = is_phase_reset_copy_key(key, mods);
    // BARE `;`, THE SETTINGS PAGE (2026-10-28; the header's ruling): the page
    // authors nothing of the piece. Its rows open the settings editor or a
    // value list, or carry a slider the page itself commits at the lift
    // (settings_page_slide, architect 2026-12-29), and every key the three
    // write is the device's, which no lock protects. Bare-exact, the
    // dispatch arm's own
    // spelling. THE ITERATION LOCK INHERITS THE ADMISSION
    // (iteration_lock_key_blocked falls through to this list).
    const bool is_settings_page =
        (key == GuiKeys::Semicolon && !ctrl && !shift && !alt);
    // THE RELEASE LAMP (architect 2026-11-26), its internal chord: device
    // state — whether the sound device's stream stands — authoring nothing
    // the lock protects, so it is admitted on a locked tab and under the
    // grid-iterations lock, whose gate falls through to this list.
    const bool is_release_lamp = is_release_lamp_key(key, mods);
    // BARE `m`, THE SCORE VIEWER (architect 2026-10-26): viewing a page,
    // paging and the remembered position's write author nothing the lock
    // protects, so the opener is admitted on a locked tab and, the iteration
    // gate falling through to this list, under grid iterations; the viewer's
    // range acts (START, END, the range reset that is CLEAR RANGE's plain
    // press) are authoring and carry both locks themselves
    // (score_viewer_range_locked, score_viewer.h). Bare-exact, the
    // dispatch arm's own spelling.
    const bool is_score_viewer =
        (key == GuiKeys::M && !ctrl && !shift && !alt);
    // BARE `i` WHILE GRID ITERATIONS STANDS — THE OFF EDGE, a STATE-DEPENDENT
    // admission like the arrows' lane term (architect 2026-10-13: the mode
    // lights on a tab whose own bit is clear even while the other tab is
    // locked, "all other modifications are allowed in this configuration in
    // the open tab, only iterations mode … singled out"; a tab switch under
    // the lamp then stands on a locked tab with the lamp lit). The lamp must
    // always be put out — a lock that cannot be left by the switch that
    // entered it is a trap — and putting it out wipes session-only brackets
    // alone, nothing this lock protects. The ON edge stays refused here: `i`
    // with the lamp dark falls to the default, so a locked tab never lights
    // the mode. Bare-exact, the dispatch arm's own spelling.
    const bool is_iteration_off_edge =
        (key == GuiKeys::I && !ctrl && !shift && !alt &&
         app.iteration_mode_enabled);
    // SHIFT+S IS BLOCKED, and it needs no term of its own to be: it drops a
    // phase reset from the warp column (2026-08-28) — authored content, exactly what
    // bare `s` drops and exactly what this gate refuses — and the is_save
    // entry above is ctrl-exact, so the shifted spelling reaches no admission
    // and falls out at the default. THE FACE FOLLOWS THE KEY WITH NO SECOND
    // EDIT: the Drop Marker key is already one of the marker verbs the lock
    // greys, and the tap's door drops any tap on a key last published
    // disabled (ui_key_tap's as-published gate), so the key's hold refuses
    // where the chord refuses.
    // Ctrl+Z (undo) and Ctrl+Shift+Z (redo) — the whole family, alt binding
    // nothing on it — are NOT on the allowlist: both drop at this gate, so
    // that authoring mutations stop uniformly there, though an undo entry
    // may target the OTHER (writable) tab: undoing from a read-only tab
    // first requires switching to the writable tab (the tab pair), accepted for
    // gate legibility. The target-tab peek in undo.cpp (do_undo / do_redo)
    // stands as a backstop for entries that outlive a mid-history lock.
    // Delete, `i`'s ON edge, `[` (the value drag lamp, 2026-10-11: on a locked
    // tab every flag drag refuses, so the lamp would arm nothing — Toggle
    // Value Drag greys with the verbs) and the phase-reset propagate's two
    // paste chords (Ctrl+P, Ctrl+Shift+P) are likewise absent (blocked
    // here); so is `'`, the `h` view's LOAD (architect 2026-09-01), which
    // rewrites the whole authored state — the outermost refusal for that
    // press, the mode's allowlist admitting the chord while the walk carries
    // a member; the Load in place button's lock term rides the history
    // group's arm (redesign_button_enabled, app_state.h).
    return !(is_o || is_open_project || is_revert_project ||
             is_play_pause || is_ab_audition ||
             is_playhead_step ||
             is_home_end ||
             is_waveform_magnification ||
             is_center || is_restrict ||
             is_view_selector || is_tab_selector ||
             is_tab_cycle || is_march ||
             is_save || is_publish || is_render || is_render_misc ||
             is_trim_maximize || is_trim_presets || is_trim_arm ||
             is_add_to_selection ||
             is_play_renders || is_delete_batch_renders ||
             is_copy_value || is_jump_to_value_source ||
             is_phase_reset_copy ||
             is_settings_page ||
             is_release_lamp || is_score_viewer ||
             is_iteration_off_edge);
}

// -- THE ITERATION LOCK'S ALLOWLIST ------------------------------------------

// THE PIECE IS LOCKED WHILE GRID ITERATIONS STANDS (architect 2026-09-10:
// "Nothing that can ever land in the undo history should be allowed, because
// the undo history is not allowed. Basically only the brackets are turned on
// at that point. Anything I want to do, I do before going to iterations mode.
// Iterations mode is just for fine tuning."). The bound cells are the mode's
// only authoring surface; every act that would push an undo entry refuses, and
// undo and redo refuse with it, because the mode's own surface pushes nothing
// and an entry made under a lit lamp could not be told from one made before it.
//
// IT IS THE ALLOWLIST ABOVE PLUS TWO DELTAS, NOT A SECOND COPY, which is what
// keeps "everything the read-only lock refuses the iteration lock refuses too"
// one statement rather than two lists that drift. THE GATE ASKS BOTH LISTS
// (authoring_lock_drops_chord, below): the two locks COMPOSE (2026-10-13;
// authoring_locked, app_state.h — the lamp lights on a writable tab whatever
// the other tab's bit, and a tab switch under it can stand on a locked one),
// so a chord either list drops is dropped, the read-only sentence first. The
// one chord the wider list must not eat under a lit lamp, bare `i`'s off
// edge, is that list's own state-dependent admission (is_iteration_off_edge,
// read_only_key_blocked above).
//
// DELTA (a) — WHAT THE ITERATION LOCK REFUSES THAT READ-ONLY ADMITS, THREE
// MEMBERS: THE COLUMN SWITCH's four chords — the
// ABSOLUTE VIEW SELECTORS, bare 1 / 2 / 3 / 4, which run the `t` and `p` handler
// BODIES and so carry the column
// with them (architect 2026-09-10: the mode is lit for the column you are
// IN) — THE TWO PAIRED MARCHES, Ctrl+Tab forward and Ctrl+Shift+Tab back
// (architect 2026-11-02:
// "walk both not useful under grid b/c grid is for localize troubleshooting
// of phase or setting or warp" — grid iterations is for localized
// troubleshooting of one phase reset, setting or warp, so walking both tabs
// has no use there, in either direction, 2026-11-24) — and BARE `o`, THE
// READ-ONLY TOGGLE, IN ITS LOCK DIRECTION ALONE (architect 2026-10-13).
// The padlock is the odd one out in what it protects: a lock writes no store
// and pushes nothing, so the undo domain has no interest in it. What it keeps
// is the ACTIVE tab's exclusion — the mode lights only on a writable tab
// (architect 2026-10-13, the subject the active tab's like every other
// read-only refusal), so the tab it stands lit on cannot be locked under it,
// and the padlock greys and cards `Turn off grid iterations first` there. ITS
// UNLOCK DIRECTION IS ADMITTED: on a locked tab reached by a switch under the
// lamp, `o` is the read-only lock's own way out — the reason that tab's
// authoring cards name — and an unlock only widens what is reachable.
//
// (BARE `k`, ADD TO SELECTION, IS NO MEMBER (architect 2026-09-19, by
// NARROWING THE MODE): a modified press on a Lower or Upper cell is the
// pointer's SILENT NO-OP, so the sticky ctrl's fold reaches the PAYLOAD BOX
// alone (the `toggle` term at run_marker_click_act, input_pointer.cpp), a
// cell's plain press survives the lamp, and the mode's own authoring
// surface stays addressable by pointer — nothing for a refusal to protect,
// and the IconAddToSelection button is no member of iteration_lock_greys
// either. THE TWO LAMPS STAND TOGETHER, which is what the pointer road onto a
// multi-marker selection under the lamp wants: several markers barrel-pressed
// on their flag boxes, and on glass this lamp is the fingertip's road to ctrl,
// the S Pen's side button the other. Bare
// `i`'s ON edge still PUTS ADD TO SELECTION OUT (architect 2026-09-12, its own
// arm calling selection_consumed — raising the cells is an act that ends a
// selecting pass), which is a use case ending rather than a refusal, so
// neither direction cards.)
//
// THE CLIPBOARD COPY, bare P, IS NO DELTA: the base admits it (architect
// 2026-11-17; is_phase_reset_copy, read_only_key_blocked), and this
// gate inherits it — clipboard-only, it writes no store, no undo entry and
// no dirty bit, nothing this lock protects. The two PASTES, Ctrl+P and
// Ctrl+Shift+P, stay refused by the base, each rewriting a store and
// pushing; the COPY key's face takes no iteration term
// (redesign_button_enabled's arm), so under the lamp the COPY key copies
// and the PASTE key greys.
//
// THE OTHER HALF IS THE WIDER LIST'S: bare `i` with the lamp dark is off
// read_only_key_blocked's allowlist, so a locked ACTIVE tab cannot light the
// mode, and the other tab's bit is no part of the question (architect
// 2026-10-13: "allow iterations mode … on a tab if it does not have readonly
// set, even if the other does").
//
// THE TAB PAIR'S BARE 5 / 6 ARE NOT ONE of them (architect 2026-11-24), and
// that is by construction rather than by exception — the two tabs SHARE the
// warp and phase-reset stores, so a bracket is common to both tabs and a
// plain switch can strand nothing: the base admits both (is_tab_selector,
// read_only_key_blocked) and this gate inherits it in every state, where the
// view selectors' 1..4 are dead.
//
// EVERY OTHER AUTHORING CHORD this mode has to hold back is already off the
// list above — the vertical arrows on any modifier, bare Return, bare `/`,
// Delete, Ctrl+D, Ctrl+N, bare `s` and Shift+S, the two propagate PASTES
// (Ctrl+P, Ctrl+Shift+P), and Ctrl+Z / Ctrl+Shift+Z — so the base answers for
// all of them and
// this delta subtracts its own members alone. BARE `h` IS THE ONE AUTHORING
// ROAD THIS GATE DOES NOT ANSWER, and it is refused a dispatch earlier
// instead: the history vocabulary is claimed above this gate
// (handle_history_mode_key, below), so the view's ENTRY carries the lock's
// refusal at its own arm and nothing here can see the chord.
//
// DELTA (b) — WHAT THE ITERATION LOCK ADMITS THAT READ-ONLY REFUSES, FIVE
// entries, each with its own reason. Bare `i` is the only exit: the BPM
// opener, Ctrl+B, falls to the base list, which refuses it (architect
// 2026-09-10: "we should card the exit, because it is still one button
// automatically affecting the other"):
//   * BARE `i` — the off edge. A lock that could not be left by the switch
//     that entered it is a trap; the mode's own lamp stays live for exactly
//     this reason (IconIter's face, app_state.h).
//   * UP / DOWN AND RETURN WITH A BOUND AXIS ADDRESSED — the bound cells, the
//     mode's own authoring surface. The axis is AppState::addressed_cell:
//     Lower or Upper runs the bound step or opens that cell's editor, while
//     the payload axis is the TEMPO step or the payload editor, both of
//     which push and both of which stay refused. The arrows are admitted
//     bare and ctrl alike (the ctrl form binds nothing, the dispatch arm
//     being bare-exact) and Return
//     admits its plain form alone. The bound EDITOR's own
//     keys need no entry here: an open editor claims the keyboard above this
//     gate (keyboard_modal_editor_active).
//   * CTRL+Z AND CTRL+SHIFT+Z — admitted NOT TO ACT but so that their own
//     dispatch arm can raise the sentence that names undo
//     (kIterationLockUndoCard / kIterationLockRedoCard, app_state.h). This
//     gate's card names the way out of the mode, which is the right answer for
//     every other chord and the wrong one for the two the user pressed to ask
//     about history. The arm refuses first, ahead of its own two terms, and
//     history_step_actionable greys both buttons on the same fact.
//   * CTRL+SHIFT+N — THE TIE (architect 2026-09-19), and it belongs here for
//     the lock's own reason rather than as an exception to it: a tie says
//     which markers are ONE AXIS of the sweep, which is BRACKET state and
//     nothing else (GuiWarpMarker::iter_tie_group, warpmarkers.h) — session
//     only, stripped from every snapshot, wiped with the mode, pushing no
//     undo entry and moving no dirty mark — and the bound cells being the
//     mode's only authoring surface is precisely why the bracket's own acts
//     stay open. Ctrl-and-shift exact, the dispatch arm's own spelling, so
//     the PLAIN Ctrl+N — the inherit toggle, which writes a store and pushes
//     — stays refused by the base list beside it. OUTSIDE A LIT LAMP the
//     chord refuses at its own arm instead, a tie existing only where
//     brackets do.
//   * BARE `[` — THE VALUE DRAG LAMP (architect 2026-10-11): ADMITTED FOR
//     ITS OWN CARD — under the lock the lamp is permanently lit
//     (value_drag_armed: every flag drag the value drag on the bound cells,
//     the mode's own authoring surface, value_drag_target admitting them and
//     refusing the payload), so the arm changes nothing and answers with
//     kValueDragIterationsCard, the undo pair's shape (a sentence about the
//     act, not the lock's way out). The base list refuses it: on a locked
//     tab no flag drag of either axis acts.
//
// THE FACES MIRROR IT BY HAND, exactly as they mirror the base, and the
// ITERATION HALF OF THAT MIRROR HAS ONE OWNER (iteration_lock_greys,
// app_state.h — the membership the ENABLED ARMS read, and they alone: a
// greyed button
// names its own act, the grey is the message, and the reason lives at the
// key's card). Its members are THREE of the marker verbs — the DROP, DELETE
// and DISABLE buttons (TOGGLE INHERIT is none, on the twin rule — its
// shifted chord Ctrl+Shift+N, the
// TIE, is admitted above, so the button stays lit wherever a tie or an untie
// is possible and its arm composes the fork itself; nor is FLATTEN — its
// face reads
// tempo_flatten_actionable, which composes authoring_locked itself, so the
// grey falls out of the act's own predicate with no membership here), the
// PASTE key, the Toggle History View button, the
// Up/Down pair and the EDIT key on a PAYLOAD axis, Left/Right in the marker
// lane, THE VIEW PAIRS' FOUR SELECTORS (two radio pairs, 2026-10-14: bare
// 1 / 2 the audio view, bare 3 / 4 the column switch, a press on the lit
// member doing nothing), THE PADLOCK, delta (a)'s third member, and
// BPM ITERATIONS (2026-09-10). The members whose chords the base admits or
// never sees compose no
// read-only half (the padlock forks on the active tab's bit for its lock
// direction alone), and the members that do compose one do it for their act.
// Undo and Redo take the mode through
// history_step_actionable instead, their sentence naming the act. GRID
// ITERATIONS — the only exit — is lit under the lamp and otherwise asks
// the ACTIVE tab's read-only bit (architect 2026-10-13), the base's own
// answer for its ON edge. A change here needs a hand edit there.
//
// TWO ROSTER SURFACES THE GATE EATS ANSWER IT IN THEIR OWN WAY. THE VIEW
// PAIRS' four selectors ARE in the membership (2026-09-10), so their
// PRESS dies at ui_key_tap's as-published gate as a standing overlay's
// does and their FACE is the KEYS section's disabled one; their hover name
// names the act, so this gate's card is the only thing that SPEAKS the reason (the
// account is at their arm in redesign_button_enabled). The propagate
// family's surface is the COPY / PASTE duo: COPY's face is
// the copy's — admitted by the base — so it stays lit under the lamp, and
// PASTE greys on the membership (iteration_lock_greys).
bool iteration_lock_key_blocked(const AppState& app, GuiKey key,
                                GuiInputState mods) {
    const bool ctrl  = mods.ctrl;
    const bool shift = mods.shift;
    const bool alt   = mods.alt;
    // DELTA (a), ahead of every admission: the view selectors (bare 1/2/3/4,
    // two radio pairs — 1 / 2 the audio view, 3 / 4 the
    // column switch, the key for the standing value doing nothing; the
    // column switch's only road), BARE `o` ON A
    // WRITABLE TAB (the lock direction alone, the
    // header; on a locked tab it falls through to the base, which admits the
    // unlock) and the two marches. Bare-exact on the selectors and `o`, and
    // the marches through their shared predicate (is_march_key: ctrl-exact,
    // either shift), exactly as their dispatch arms spell
    // them. (Bare `k` is no member; the header says why. The tab pair's
    // bare 5 / 6 are none either: they fall through to the base, which
    // admits them.)
    if (!alt && !ctrl && !shift &&
        ((key == GuiKeys::O && !active_view_state(app).read_only) ||
         key == GuiKeys::Digit1 || key == GuiKeys::Digit2 ||
         key == GuiKeys::Digit3 || key == GuiKeys::Digit4))
        return true;
    if (is_march_key(key, mods)) return true;
    // Bare `i` — the off edge, bare-exact as its dispatch arm is.
    if (key == GuiKeys::I && !ctrl && !shift && !alt) return false;
    // The undo pair, admitted for its own card (the whole family, alt binding
    // nothing on it — the dispatch arm's own spelling), and the walks to the
    // history's ends, the Undo and Redo keys' holds, admitted for the same
    // card (architect 2026-12-05; is_history_walk_key).
    if (key == GuiKeys::Z && ctrl && !alt) return false;
    if (is_history_walk_key(key, mods)) return false;
    // THE TIE, ctrl-and-shift exact as its dispatch arm is — which is what
    // keeps the plain Ctrl+N, the inherit toggle, out of this admission.
    if (key == GuiKeys::N && ctrl && shift && !alt) return false;
    // THE VALUE DRAG LAMP, bare-exact as its dispatch arm is (2026-10-11),
    // admitted for its own card: the lamp is permanently lit under the mode,
    // so the arm cards that it is (delta (b)).
    if (key == GuiKeys::BracketLeft && !ctrl && !shift && !alt) return false;
    // THE BOUND AXIS, and it is a STATE-DEPENDENT admission like the base's
    // one (the arrows' lane term): the same chords mean two different acts and
    // the gate has to ask the same question the dispatch asks.
    const bool bound_axis = (app.addressed_cell == MarkerCell::Lower ||
                             app.addressed_cell == MarkerCell::Upper);
    if (bound_axis) {
        // Up / Down, bare-exact as the dispatch arm is (input_handler.cpp).
        if ((key == GuiKeys::Up || key == GuiKeys::Down) &&
            !ctrl && !shift && !alt)
            return false;
        // Return, plain only, the editor-open arm's own test.
        if (key == GuiKeys::Return && !ctrl && !shift && !alt)
            return false;
    }
    return read_only_key_blocked(app, key, mods);
}

// THE AUTHORING LOCK'S VERDICT, card-free — either lock's list dropping the
// chord drops it; the two can stand together (2026-10-13;
// authoring_locked, app_state.h).
// ONE READER: the lock's verdict-and-card
// (authoring_lock_refuses_chord), which on_key's gate and the car's undo /
// redo road both ask.
bool authoring_lock_drops_chord(const AppState& app, GuiKey key,
                                GuiInputState mods) {
    return (active_view_state(app).read_only &&
            read_only_key_blocked(app, key, mods)) ||
           (app.iteration_mode_enabled &&
            iteration_lock_key_blocked(app, key, mods));
}

// -- THE TIE TOGGLE, CTRL+SHIFT+N (architect 2026-09-19) --------------------

namespace {

// Apply the tie act to ONE store. `untie` is the direction the verdict owner
// chose (iter_tie_toggle_verdict, app_state.h) and this body takes it rather
// than re-deriving it, so the card the user was shown and the store write can
// never describe different acts. Returns whether anything moved.
//
// IT IS ONE BODY FOR BOTH COLUMNS, over the tie's shared walk
// (iter_tie_leader_index, warpmarkers.h) and the same-named per-column bracket
// copy the untie arm makes (copy_iter_bracket, one overload per GUI marker
// type) — the naming-symmetry rule met by construction rather than by a twin
// that could drift.
template <typename GuiM>
bool apply_iter_tie(std::vector<GuiM>& v, const std::set<int>& selected,
                    bool untie) {
    const auto in_range = [&](int i) {
        return i >= 0 && i < static_cast<int>(v.size());
    };
    if (untie) {
        // ONE GROUP, by the verdict's own spanning refusal: a selection
        // reaching two ties never gets here.
        int  group           = 0;
        bool leader_selected = false;
        for (int idx : selected) {
            if (!in_range(idx)) continue;
            if (v[static_cast<size_t>(idx)].iter_tie_group == 0) continue;
            group = v[static_cast<size_t>(idx)].iter_tie_group;
            if (iter_tie_leader_index(v, idx) == idx) leader_selected = true;
        }
        if (group == 0) return false;
        int leader = -1;
        for (int i = 0; i < static_cast<int>(v.size()); ++i)
            if (v[static_cast<size_t>(i)].iter_tie_group == group) {
                leader = i;
                break;
            }
        if (leader < 0) return false;
        // NOTHING POPS: every member leaving keeps A COPY of the bracket that
        // governed it, so the cells read exactly what they read a moment
        // earlier and only their grey goes. The leader's own pair is read
        // once, ahead of any write.
        //
        // AND EVERY COPY IS LEGAL FOR THE MARKER THAT KEEPS IT, with no guard
        // owed here: the bracket was authored on a STANDING tie, so both of
        // its authoring roads walled it into the INTERSECTION of the members'
        // windows (iter_bound_tie_window and its phase twin, app_state.h),
        // and inside the intersection is inside every member's own window —
        // so a leaver's copy is a bracket that marker could have authored for
        // itself.
        const GuiM governing = v[static_cast<size_t>(leader)];
        if (leader_selected) {
            // THE LEADER DISSOLVES THE WHOLE GROUP: it is the tie's one
            // bracket, so untying it leaves no bracket for the rest to follow.
            for (GuiM& m : v) {
                if (m.iter_tie_group != group) continue;
                copy_iter_bracket(m, governing);
                m.iter_tie_group = 0;
            }
            return true;
        }
        for (int idx : selected) {
            if (!in_range(idx)) continue;
            GuiM& m = v[static_cast<size_t>(idx)];
            if (m.iter_tie_group != group) continue;
            copy_iter_bracket(m, governing);
            m.iter_tie_group = 0;
        }
        // A TIE OF ONE IS NOT A TIE: the last member left behind leaves too,
        // keeping what it already had.
        if (iter_tie_group_size(v, group) == 1)
            for (GuiM& m : v)
                if (m.iter_tie_group == group) m.iter_tie_group = 0;
        return true;
    }
    // THE TIE. A fresh id on every selected marker, and NOTHING ELSE IS
    // WRITTEN: the group the walk reads is the tie, and the leader falls out
    // of it (iter_tie_leader_index, warpmarkers.h — the earliest member in
    // store order, which is store time order) rather than out of a field.
    //
    // IT BLANKS NO BRACKET, because there is none to blank: the verdict
    // refuses this press if ANY selected marker carries a range
    // (iter_tie_verdict_over, app_state.h — a tie may not silently eat
    // session work the undo domain cannot restore), so every member arrives
    // blank and a clear here could never clear anything. The FIELD's contract
    // — a follower holds no bracket of its own — is kept by the verdict, and
    // a write that cannot write is residue.
    const int fresh = next_free_iter_tie_group(v);
    bool changed = false;
    for (int idx : selected) {
        if (!in_range(idx)) continue;
        v[static_cast<size_t>(idx)].iter_tie_group = fresh;
        changed = true;
    }
    return changed;
}

// THE ROWS A TIE ACT WROTE — THE SUBJECT OF ITS CAMERA (run_iter_tie_toggle;
// architect 2026-12-25: "we must always show affected markers"): every row
// whose tie the act changed, the store before it against the one it
// proposes, row for row (apply_iter_tie writes fields in place and moves no
// row). THEY ARE NOT THE SELECTION: an untie from the leader dissolves the
// whole group, an untie that leaves one member behind unties that one too,
// and a selected marker outside the tie is written nothing. THE TIE'S CHANGE
// NAMES EVERY ROW WRITTEN: a bracket is written only by the untie's copy,
// onto a row whose tie the same write clears. READ OFF THE TWO STORES and
// not reported by the body, so the answer cannot drift from the writes: an
// arm the body gains is covered with no line of its own.
template <typename GuiM>
std::vector<int> iter_tie_rows_written(const std::vector<GuiM>& before,
                                       const std::vector<GuiM>& after) {
    std::vector<int> rows;
    const std::size_t n = std::min(before.size(), after.size());
    for (std::size_t i = 0; i < n; ++i)
        if (before[i].iter_tie_group != after[i].iter_tie_group)
            rows.push_back(static_cast<int>(i));
    return rows;
}

} // namespace

// THE ACT. Its refusals, its direction and its card all come from the ONE
// verdict owner, which the Toggle inherit button's face reads too, so a lit
// button and an acting press are one decision.
//
// IT PUSHES NO UNDO ENTRY AND MOVES NO DIRTY MARK, exactly as a bound step
// does: a tie is bracket state (GuiWarpMarker::iter_tie_group, warpmarkers.h),
// session-only, stripped from every snapshot and wiped with the mode. There is
// no gesture stamp either — there is no entry for a burst to merge into.
//
// THE DAMAGE IS THE TOP STRIP'S ALONE: the cells' numbers and their grey are
// all that moved, the store's generation carrying the flag cache's rebuild. No
// map input changed, so no image and no render. ITS CAMERA SHOWS EVERY
// MARKER IT TIED OR UNTIED, AND ONLY THOSE (architect 2026-12-30; the body's
// tail), a camera that moves paying its own damage and rebuild.
void GuiInputHandler::run_iter_tie_toggle() {
    const IterTieVerdict verdict = iter_tie_toggle_verdict(app);
    if (verdict.refusal) {
        notifications.notify(AppState::NotificationClass::Normal,
                             verdict.refusal);
        return;
    }
    // THE SELECTION IS SPENT, Ctrl+N's own clause at its own arm: a press past
    // the refusal is a marker verb acting on what Add to selection built, so
    // the building pass ends here (selection_consumed, app_state.h).
    selection_consumed(app);
    const bool untie = verdict.act == IterTieAct::Untie;
    bool changed = false;
    // THE ROWS THE ACT WROTE (iter_tie_rows_written), read ahead of the
    // install, the store standing against the one proposed.
    std::vector<int> written;
    // The column axis has two letters, so this fork is W or P.
    if (app.active_markers_view == 'P') {
        std::vector<GuiPhaseResetMarker> proposed =
            app.phaseresetmarkers.markers();
        changed = apply_iter_tie(proposed, app.selected_markers, untie);
        if (changed) {
            written = iter_tie_rows_written(app.phaseresetmarkers.markers(),
                                            proposed);
            app.phaseresetmarkers.markers_mut() = std::move(proposed);
        }
    } else {
        std::vector<GuiWarpMarker> proposed = app.warpmarkers.markers();
        changed = apply_iter_tie(proposed, app.selected_markers, untie);
        if (changed) {
            written = iter_tie_rows_written(app.warpmarkers.markers(),
                                            proposed);
            app.warpmarkers.markers_mut() = std::move(proposed);
        }
    }
    if (!changed) return;
    viewport.invalidate_top_strip();
    // THE CAMERA SHOWS WHAT THE TIE WAS MADE ON (architect 2026-12-30, every
    // act that has a subject brings it on screen centered, the tie toggle
    // as an edit over a group). THE SUBJECT IS EVERY MARKER THE PRESS TIED
    // OR UNTIED, AND ONLY THOSE (`written`: a leader's whole group, a member
    // left alone, never a selected marker the press did not write). WHERE
    // IT IS THE FOCUS ALONE it re-lands as a bound's
    // step does, for the keep-visible alone (Viewport::
    // reseat_playhead_on_written_focus: no image moves, a tie being no map
    // input, so the cursor is written the value it holds; on screen nothing
    // moves, found off screen it is centered). EVERY OTHER SUBJECT — two
    // markers or more, or one that is not the focus (a follower untied out
    // of a selection whose focus stands outside the tie) — takes the group's
    // camera, the restore's answer over the rows' range: on screen nothing
    // moves, one place found off screen is centered, a range is centered or
    // zoomed out for (reland_written_group,
    // input_handler.h, the rule). The selection, the focus and the playhead
    // stand either way, the hold out only where the camera moves.
    const int n = active_marker_count(app);
    const int f = app.last_selected_marker;
    if (written.size() == 1 && written.front() == f) {
        if (f >= 0 && f < n)
            viewport.reseat_playhead_on_written_focus(
                source_frame_to_active_domain(
                    app, audio, active_marker_time_frame(app, f)));
    } else if (!written.empty()) {
        reland_written_group(app, audio, viewport, written);
    }
}

// -- THE HISTORY MODE'S OWN KEYS AND ITS ONE KEYBOARD ALLOWLIST -------------
//
// The mode itself, what opens and closes it and why the frozen now side is safe
// are all stated ONCE, at AppState::HistoryMode (app_state.h). What lives here
// is the mechanism.

// Leave the mode, clearing it WHOLE — the commit walk with it, so the next entry
// re-inits and measures against the state at THAT moment. The one exit owner:
// every closer calls this rather than clearing fields themselves. Idempotent, so
// a closer may fire with the mode already down.
//
// THE CALLER INVENTORY, and the ONE authoritative site for it (derived by
// grep) — SEVEN callers, every one of which can run with the view up:
//   * handle_history_mode_key — bare `h`, the toggle's close arm;
//   * on_history_prefetch_ready — THE ONE CLOSER THAT IS NOT A USER ACT
//     (2026-08-09): a scan that finishes FAILED while the view stands ends the
//     visit, the view's premise being that this session knows the piece's
//     history. It is also the one closer that can fire with a QUESTION'S PAGE
//     up (below);
//   * run_history_commit — Force Save and Commit, once its save has landed;
//   * execute_history_pull — the pull, on its Pulled ending and its three
//     late failures (the walk just changed under the view);
//   * run_history_revert — bare `v`, which rewrites the state the now side was
//     measured against and so must not leave the lane describing it (its
//     two closes: the one of a revert that changed nothing, and the one
//     ahead of its store write);
//   * load_history_commit_in_place and load_history_local_entry_in_place —
//     the mode's own `'`, one act per walk (the local one the session
//     walk's, 2026-10-26).
// There is no pointer closer, and no closer outside this file. THE RENDER
// PLAYER'S LOAD IS NONE: the view refuses the player's opener (architect
// 2026-12-07, history_mode_key_blocked), so that load never runs with the
// view up.
//
// IT DOES NOT TOUCH THE WINDOW (architect 2026-08-18, "this removes
// machinery"): the window is the USER'S throughout, entry and exit
// included, so the view leaves it exactly where the review left it and each A/B
// tab keeps whatever band it had. THE THREE LOAD-IN-PLACES all route through
// apply_recipe_in_place (2026-08-24), which writes the two marker columns
// and the engine block and then lands them as a redo of its own entry lands
// (Undo::land_load_in_place, architect 2026-12-06: the playhead carried to
// its instant and clamped into the domain the load left, the rows it
// changed selected, the camera brought onto them) — the load's own act on
// the window standing, writing no tab band and no view bit — so there is no
// restore of the view's window under or over any of them. REVERT LANDS BY
// THAT SAME BODY, after this close (run_history_revert, architect
// 2026-12-30).
// AppState::HistoryMode's field block owns the ruling.
//
// THE EXIT MOVES THE LANE WHERE THE PICTURE STANDS (architect 2026-12-04;
// render.h's THE COLUMN'S SWITCH; republish_history_lane_now asks it):
// `lane_moves` true, the view's items collapse as the live column's flags
// expand — bare `h`, the scan's failure, the commit act's close on its save
// and a Revert that changed nothing. FALSE, THE CLOSE ASKING NOTHING, where
// the close is part of a load in place, a revert that writes the store, or
// a pull: the history view's two load-in-places
// (load_history_commit_in_place, load_history_local_entry_in_place) and
// Revert's changed arm (run_history_revert), whose
// motion is the same one asked after their store writes — each captures
// the view's lane ahead of this close and asks it after its writes, the
// view's items collapsing as the LOADED or reverted flags expand (architect 2026-12-06: a Load
// in Place "should be like a mass undo event", and his "shouldn't it slide
// in?"; apply_recipe_in_place's declaration, IT MOVES AS A RESTORE), an ask
// here starting it over the live flags the load replaces; and the pull's
// two closes, the walk replaced under the view, at once (architect
// 2026-12-04: "For now, leave that instant").
void GuiInputHandler::close_history_mode(bool lane_moves) {
    if (!app.history_mode.active) return;
    // THE OUTGOING LANE, AHEAD OF THE RESET (capture_flag_lane): the view's
    // items as the last pass painted them, in the listing the exit leaves.
    const std::shared_ptr<FlagLaneInk> outgoing =
        lane_moves ? capture_flag_lane(app) : nullptr;
    // A CLOSE THAT ASKS NOTHING LANDS EVERY RECORD (render.h's
    // FlagWidthMotions): a lane motion or a flag's own record the view
    // started (its walk, its column switch) must not outlive the view over
    // the live flags. The load-in-places land them again at their own apply
    // (apply_recipe_in_place), whose history roads then ask the lane's
    // motion from the lane they captured ahead of this close; the pull's
    // closes have no load behind them, and this is theirs.
    if (!lane_moves) app.flag_widths.land_all();
    // (NO OVERLAY HIDE, architect 2026-08-19, here or at the walk step or the
    // reading switch — THE MODE'S THREE OWN EDGES as one
    // class: this view never touches the trim, so its edges have nothing of
    // the trim's to put away.)
    // THE SESSION COUNTER SURVIVES THE RESET, alone among the fields, because it
    // counts VISITS rather than describing one: letting it fall back to zero
    // would let a close-then-open pair reissue a number the flag cache has
    // already seen, which is the very collision the counter exists to prevent
    // (an `h` off and an `h` on delivered in one dispatch batch reach the paint as
    // a single edge, with no intervening rebuild to notice `active` blinking).
    const unsigned long long generation = app.history_mode.generation;
    // NOTHING OF THE VISIT'S POSITION OUTLIVES IT (architect 2026-11-10):
    // the next entry opens on the most recent commit
    // (open_history_mode_fresh), so the exit remembers no viewed member.
    // (NOTHING IS RESTORED — architect 2026-08-18, "this removes machinery".
    // THE VIEW OWNS NO NAVIGATION STATE — the window is the
    // user's across both edges, which is what lets one A/B tab stand framed
    // wide while the other stands zoomed — so there is nothing to read out,
    // nothing to translate and nothing to put back; a live selection the
    // playhead has left ends below, and nothing of the entry comes back in
    // its place, the coincidence alone re-acquiring a selection there. The
    // field block at AppState::HistoryMode owns the ruling.)
    app.history_mode = AppState::HistoryMode{};
    app.history_mode.generation = generation;
    drop_lane_stash_across_history_edge();
    // A LIVE SELECTION THE PLAYHEAD HAS LEFT ENDS HERE, AND THE MARKER ON THE
    // PLAYHEAD IS SELECTED (architect 2026-12-07, of a phase reset left
    // selected after the exit with the playhead elsewhere: "the phase reset
    // overlay is present but not the stem"; to the recommendation, "I
    // agree"): the view writes none of the live markers' selection, while
    // its own playhead moves (a tap, an item's landing, its walk, its skips,
    // its step) leave the cursor where the page's would have ended that
    // selection, so the exit ends it as a view switch ends one
    // (switch_active_tab_view_to), and the coincidence re-acquires: the
    // marker of the live column standing exactly on the playhead, if any,
    // selected, no camera and no playhead move — BY THE SEAT AT THE ACT'S
    // END (GuiInputHandler::settle_selection_on_playhead, architect
    // 2026-12-17: the exit is a change of the lane shown), not here. WHERE
    // THE PLAYHEAD STILL STANDS ON THE FOCUS (playhead_coincides_with_focus,
    // the land's own equality) NOTHING CHANGES, a group standing whole with
    // its focus. No entry-time state is kept, because the main page cannot
    // hold a selection off the playhead: every road that seats a focus lands
    // the playhead on it, and every road that moves the playhead off it
    // clears the selection.
    // AFTER THE RESET, so the focus test and the trim flag's arm below read
    // the live column with the mode down (the cursor is a frame of the live
    // domain on both sides, the view landing its items through the live map:
    // history_diff_flag_landing_domain_frame), and AHEAD OF THE REPUBLISH,
    // which lays the live lane with the selection this leaves. THE MARKERS'
    // CLEAR ALONE (Selection::clear_marker_selection): a trim flag the view
    // selected is the arm's to decide. THE CORNERS SEAT (render.h's
    // FlagCornerMorphs: the history view's exit lands them at once) wherever
    // the exit may select: the republish lays the live lane, and the flag
    // the seat then selects would otherwise morph from that layout; the
    // seat is lowered only at the pre-paint hook, after the act's end.
    // The lane's motion is asked after these writes (the ask in
    // republish_history_lane_now), as a restore asks it after its selection.
    // A LOAD IN PLACE'S CLOSE runs this too, and the close of a Revert that
    // writes the store, which takes the load's order (run_history_revert):
    // the republish below lays the
    // live lane over the selection this leaves (the flag cache reads it),
    // and that lane is the load's to replace in the same press. Nothing of
    // the load reads that selection: each load captured its outgoing lane,
    // the view's, ahead of this close; its restore head
    // (Undo::read_restore_head) takes the view, the cursor, the item basis as
    // painted and the playhead's instant, and its undo entry the stores and
    // the engine settings; and its apply clears the selection and seats the
    // corners again before its own landing, then lays the lane again
    // (apply_recipe_in_place), the seat at the act's end answering the
    // final state.
    // AND WHERE NO LIVE SELECTION STANDS THE MARKER ON THE PLAYHEAD IS
    // SELECTED TOO (architect 2026-12-17, of a moved marker reverted in the
    // view: "when I hit revert, the cursor stands under the restored marker,
    // but it's not selecting the marker"): wherever the playhead stands on no
    // live focus, not only where a stale selection had to end, so an exit
    // with the live selection empty — a plain exit with none standing, and
    // a Revert whose landing selects nothing (it only deleted, or changed
    // nothing: run_history_revert) — re-acquires
    // the marker standing exactly on the playhead at the act's end, as a
    // restore selecting nothing does, the seat moving no camera and no
    // playhead. THE ONE
    // CASE IT DOES NOT: no live selection and A TRIM FLAG SELECTED
    // (AppState::trim_flag_selected): with no live marker selection to return
    // to the screen the flag is the whole selection, and on the main page a
    // selected trim flag the playhead rests on, a marker coinciding at its
    // landing unselected, is a legal state (the flag's tap selects it
    // alone), so the exit keeps it and the seat, finding a selection, selects
    // no marker. Where a live selection stood and the playhead left it, the
    // arm below hands the flag to the coincidence (cleared, then
    // re-acquired; a marker on the playhead ends the flag).
    const bool live_selection_standing = marker_selection_standing(app);
    const bool live_selection_left =
        live_selection_standing && !playhead_coincides_with_focus(app, audio);
    if (live_selection_standing ? live_selection_left
                                : app.trim_flag_selected == GuiTrimFlag::None) {
        app.flag_corners.seat_all();
        selection.clear_marker_selection();
    }
    // A TRIM FLAG'S SELECTION AT THE EXIT (AppState::trim_flag_selected's IT
    // ENDS; architect 2026-12-04): the live markers' selection returns to
    // the screen here, and a marker selection ends a trim flag's (a trim
    // flag never joins a set), so where one stands, or a live focus, the
    // flag's ends; where none does the flag stays selected. WHERE THE EXIT
    // ENDED A LIVE SELECTION THE PLAYHEAD LEFT, THE MARKER ON THE PLAYHEAD
    // IS THAT SELECTION'S RETURN: where one stands exactly there
    // (coincident_marker_at, the seat's own scan), the flag ends here and
    // the seat selects that marker at the act's end; where none does, the
    // flag stays. Its damage is the trim flags' comparator's, under the
    // exit's whole-window damage.
    if (marker_selection_standing(app) || marker_focus_standing(app) ||
        (live_selection_left &&
         coincident_marker_at(app, audio, app.playhead_cursor_sample) >= 0))
        app.trim_flag_selected = GuiTrimFlag::None;

    // AND THE LIVE LANE IS REPUBLISHED IN THIS SAME PRESS (architect 2026-08-07,
    // the FOURTH REPUBLISHING EDGE — so the close is symmetric with the three
    // in-view ones and shows no one-tick blank). THE MODE IS ALREADY DOWN at
    // this point (the
    // whole-struct reset ran above), so the rebuild takes the flag cache's LIVE
    // arm and publishes the session's own markers, their hit rects and their
    // stem record — exactly what the leaving view owes the editor.
    //
    // IT IS THE EXIT'S ONLY PLATE RENDER: the exit writes no viewport at
    // all, so there is nothing above it to order it against (a selection the
    // playhead left, ended above, rebuilds the flags alone, through its
    // publishes, ahead of this).
    //
    // THE LOAD-IN-PLACE CLOSERS PAY A REDUNDANT REBUILD HERE and are
    // deliberately not special-cased: each calls this closer on the first line
    // past its last refusal and then rebuilds again at its own tail, over the
    // top of this, at the price of one plate render on a keypress that is
    // already loading a state — not wasted either, since the press is loading a
    // whole state and the second rebuild is what publishes it.
    republish_history_lane_now(outgoing);

    // A DISCRETE COMMAND, so FULL-WINDOW DAMAGE (the CADENCE rule's discrete
    // class): the lane swaps its whole content and the playhead's line's
    // stem swaps with it.
    // Narrow damage would have to know both, and neither is worth a
    // rect. It covers the republication's own damage too, which is why the
    // rebuild above emits its own and nothing here has to widen for it.
    viewport.invalidate_all();
}

// DROP THE LANE'S PUBLISHED CONTENT AT EVERY MODE EDGE — all THREE members of
// it, at the entry, the exit, each walk step and each SWITCH (the fourth edge,
// 2026-08-05: a different walk or a different reading is a different list, so a
// switch replaces the lane's content exactly as a step does — one edge whether
// it arrived from bare `g`, the walk lamp's tap or bare `u`, all of them
// going through set_history_delta): the pointer stash (flag_hit_rects), the
// stem record (marker_stem — paint-only by the stem-inert ruling,
// 2026-08-12, but its key still changes listing across the edge and the
// playhead's line takes its tone from it) and the diff-flag LIST their
// indices name.
//
// The stashes (app.flag_hit_rects, app.marker_stem) are STAGED by the flag
// cache's rebuild and promoted at the frame that blits its surface (architect
// 2026-09-24, the contract at the field), so they describe exactly the flags
// on screen and legitimately run one frame behind the rebuild. What the
// product cannot accept is what a MODE EDGE would otherwise do to them: across
// this one edge the entries change DOMAIN, `marker_index` meaning a store
// index on one side and an index into app.history_mode.flags on the other. A
// press landing in the frame between the edge and the promote would read the
// old side's indices under the new side's rules — after an exit, selecting or
// landing on whatever store marker happens to share a diff flag's ordinal, or
// none at all. So the drop empties the promoted pair AND the staged one (with
// its bit): a stage left over from before the edge carries the leaving side's
// indices just as surely, and would otherwise promote at the next frame.
//
// THE LIST ITSELF IS THE SAME ARGUMENT WIDENED (2026-08-05): app.history_mode.-
// flags is paint-cache OUTPUT, rebuilt only by that same once-per-tick pass, so
// between an edge and the next tick it still holds the LEAVING commit's flags —
// and the keyboard reaches it directly, with no stash in between. Key events
// arrive in BATCHES (a loop pass's drain delivers them whole before the
// tick, pump's order, the same batching the mode's session counter already argues from), so a
// `,` and a Tab delivered together would cycle the old commit's list: the
// playhead lands on a flag that is no longer shown, and the ordinal it stored
// then selects whatever flag the NEW commit has at that ordinal once the
// rebuild lands — focus and playhead describing different flags, which is
// exactly what `focus` indexes the painted list to prevent.
//
// Clearing is the whole fix and it is the lane's own rule applied: nothing is
// clickable OR NAVIGABLE that is not drawn, and for as long as the lane stands
// empty the answer to every lane hit and every cycle step is "nothing", which is
// the correct cold answer rather than a wrong warm one. The cost is a frame's
// flags, absent instead of stale — and the edge's own full-window damage is
// already repainting. (That span is a handful of LINES at every one of the
// four edges; the next paragraph is the whole of it.)
//
// A SYNCHRONOUS FLAG REBUILD AT EVERY EDGE (architect 2026-08-07): the window
// is VISIBLE. Nothing else in a step or a
// reading switch republishes the lane inside the press — no edge writes a
// viewport — so without it each would paint a BLANK
// lane for a frame before the arriving commit's flags landed, and a blank frame
// between two contents is a flicker whatever removing it costs. All four edges
// call republish_history_lane_now (below) as their last act — the three
// in-view ones as the tail of the press, the EXIT after the whole-struct reset,
// where the mode is already down and the rebuild publishes the LIVE lane the
// editor is coming back to. So the
// lane's new content is drawn and staged inside the press and lands at the
// very next frame, surface and stash together, with no blank frame between the
// two contents, and the ENTER and LEAVE edges are symmetric. The one sub-frame
// between the press and that frame answers every lane hit with "nothing" (the
// drop has emptied the promoted pair and the promote has not run): the cold
// answer below, never a stale one, over pixels the frame is about to replace.
//
// THE DROP IS that rebuild's own pre-step, and the COLD ANSWER for the
// frames the rebuild cannot serve: maybe_rebuild_flag_cache refuses while the
// audio is loading or absent and before the first plate has published, and an
// edge reached in any of those states leaves the emptied lane exactly as
// described. So the empty answer is not confined to the press: every reader
// above has to answer "nothing" correctly, and does.
//
// A VIEW SWITCH INSIDE THE MODE IS DELIBERATELY NOT ONE OF THESE EDGES
// (2026-08-04; the four bare selectors 1 / 2 / 3 / 4 its whole keyboard road):
// it already ends in kick_waveform_sync, whose owed rebuild rebuilds the flag
// cache before the next frame paints — the same republication every edge
// reaches for, arrived at as part of the switch itself — so there is no frame
// to protect. THE SWITCH FLUSHES THAT OWED REBUILD ITSELF (2026-10-13, the
// selector arm at on_key's bare 1 / 2 / 3 / 4), the way republish_history_lane_now
// does, though it drops nothing: the rebuild is what replaces
// app.history_mode.flags with the ENTERING column's list, and a later key of
// the same drain — Tab's cycle (cycle_history_diff_flag_focus), Center,
// Revert — reads that list at event time, so it has to be the entering
// column's before the press returns, never the departing one the pre-paint
// hook would otherwise leave standing until the frame.
// Nor is there a domain change to protect against: on both sides of a view
// switch `marker_index` indexes app.history_mode.flags, the mode owning the lane
// throughout. Dropping anyway would be worse than redundant if it ran after a
// flushed kick, erasing the geometry that rebuild had just published. (The LIVE lane leans
// on the very same synchronous rebuild across `p`, where its stash genuinely
// does change domain — warp store index to phase-reset store index — so the
// mode is asking no more of that route than the live columns already do.)
//
// AND THE A/B TAB SWITCH JOINS THAT CLASS RATHER THAN THIS ONE
// (2026-08-18). BOTH HALVES OF THE VIEW
// SWITCH'S ARGUMENT HOLD FOR IT, checked rather than assumed: the mode still
// owns the lane on both sides, so `marker_index` indexes
// app.history_mode.flags throughout and no domain changes; and
// switch_active_tab_view_to ends in the same kick_waveform_sync, so the
// arriving band's flags are republished before the frame paints. THE LIST ITSELF DOES
// NOT CHANGE ACROSS A TAB SWITCH AT ALL, which is the stronger fact: the two
// tabs share both marker stores and the engine settings, so the delta a
// switch arrives at is the delta it left — only the WINDOW the flags are laid
// on moves. (Its arm in the view flushes that rebuild in the press, as the
// selectors' arm does, for the coincidence auto-select's lay over it:
// handle_tab_switch_keys, auto_select_history_item_at_playhead.)
void GuiInputHandler::drop_lane_stash_across_history_edge() {
    app.flag_hit_rects.clear();
    app.marker_stem.reset();
    app.staged_flag_hit_rects.clear();
    app.staged_marker_stem.reset();
    app.flag_stash_staged = false;
    app.history_mode.flags.clear();
}

// REPUBLISH THE LANE INSIDE THE PRESS — the last act of ALL FOUR mode edges
// (architect 2026-08-07: the entry, the walk step, the reading switch and the
// close; the drop above carries the argument).
//
// IT IS THE SAME CALL AT ALL FOUR, and WHICH lane it publishes falls out of where
// each caller puts it rather than out of an argument here: the three in-view
// edges call it with the mode standing, so the rebuild takes its history arm and
// publishes the arriving delta's flags; the exit calls it with the mode already
// down, so the rebuild takes a live-column arm and publishes the session's own
// markers. One function, one route, and the flag cache's own arm selection is the
// only thing that differs.
//
// IT IS THE VIEW SWITCH'S OWN ROUTE, unforked: Viewport::kick_waveform_sync
// owes the synchronous rebuild, which renders the plate, publishes the
// displayed fingerprint and rebuilds the flag cache at its tail — and that
// tail is the whole point of this call, the mode's lane content
// (app.history_mode.flags plus the two pointer stashes over it) being that
// rebuild's history arm's output. THIS CALL FLUSHES IT IN THE PRESS
// (2026-10-13), where a view switch OUTSIDE the history mode leaves it to the
// pre-paint hook (inside the mode the selector arm at on_key's bare 1 / 2 / 3 / 4
// flushes in its press too, as the paragraph above records): the
// edge has just DROPPED the list (drop_lane_stash_across_history_edge), and
// its keyboard and click readers (AppState::HistoryMode::flags names them)
// in a later event of the same drain must find the arriving list, not the
// emptied one — the drop and the refill stay one swap inside the press. There
// is deliberately NO flag-only reach: the column switch (`p`'s body) is of
// the view-switch class rather than a second kick (2026-07-30), the
// redundant plate render being one discrete
// keypress's cost — and the mode is asking no more of that route than the live
// columns already do.
//
// NO EDGE PAYS A DOUBLE RENDER: no edge writes a viewport, so this call is
// every edge's only render. ONE SHAPE AT EVERY EDGE, with no test of whether
// another function's write moved something. The load-in-place closers pay a
// redundant rebuild for a different
// reason, stated at the exit (which owns the closer inventory).
//
// THE ORDER IS FIXED at every caller, ONE rule at all four, the view writing
// no viewport anywhere: this call comes LAST of the acts that
// change what the lane should show. In view that is the state write (the walk
// index, or the source/reading pair), the focus clear and the stash drop,
// THEN this; at the exit it is the whole-struct reset, the stash
// drop, THEN this. Everything the rebuild reads must already be true —
// `history_mode.active` decides which arm of the flag cache runs, and the
// index, focus and compare fields decide what that arm publishes, so a call
// placed above any of them publishes the state the press is leaving.
// THERE IS NO VIEWPORT PREREQUISITE (2026-08-18), the view owning no
// navigation state. Only `viewport.invalidate_all()` follows this call at every
// caller, damage being the last thing every edge does — save, at the three
// in-view edges, the view's coincidence auto-select between the two
// (architect 2026-12-07; auto_select_history_item_at_playhead): it reads the
// list this call refills, so it comes after it, and lays the focus it seats
// with the flag cache alone, no second plate render.
//
// AND THE LANE MOVES HERE, AT EVERY EDGE THAT ASKS IT (architect 2026-12-04,
// of the view: "it should work like going into warp or phase, switching from
// one to the other, because it's just the waveform doesn't change"; of a
// step of the walk, "Two, yes"; render.h's THE COLUMN'S SWITCH): `outgoing`
// is the lane its edge captured at its head (capture_flag_lane, ahead of the
// edge's state write, so it names the listing the edge leaves), and the ask
// runs HERE, after every write the edge makes and ahead of the kick, so the
// rebuild below lays the incoming flags at the motion's first share. Null
// where the close asks nothing (a close that is part of a Load in Place,
// whose history roads ask the motion after their store writes, or of a
// pull: close_history_mode's `lane_moves`): the ask's own first term. The
// ask's other terms decide the rest ("Remove animations", a slide in
// flight, the same listing, nothing on either side).
void GuiInputHandler::republish_history_lane_now(
        const std::shared_ptr<FlagLaneInk>& outgoing) {
    ask_flag_lane(app, outgoing);
    viewport.kick_waveform_sync();
    // The refill now, not at the pre-paint hook (the reason in the block
    // above): the drop left the list empty for its readers.
    paint_handler.flush_owed_waveform_rebuild();
}

// ENTER THE MODE ON A FRESH SESSION — the one entry owner, the mirror of
// close_history_mode. Everything about a visit is built here and nowhere else:
// a new commit walk, and a NOW SIDE CAPTURED AT THIS INSTANT, which is what
// makes the deltas describe the state the user is actually looking at.
//
// ONE CALLER — bare `h`, the toggle's open arm (the commit act CLOSES the
// view, architect 2026-08-05). This stays a function rather than eight
// lines inside the toggle because it is the ENTRY OWNER: everything a visit is
// made of is here, so a future entry inherits the whole shape — walk, index,
// cleared focus, generation bump, lane-stash drop, the coincidence
// auto-select over the republished lane — instead of
// reproducing part of it.
//
// EVERY ENTRY OPENS ON THE MOST RECENT COMMIT (architect 2026-11-10, "more
// intuitive"): the commit walk's index is 0 at every entry, whatever member
// the last visit left on — no viewed member is remembered across visits and
// no landing waits on the prefetch. The local walk opens where the session
// stands (local_index, below).
//
// A BOOTSTRAP THAT REFUSES OPENS THE VIEW ANYWAY, ON THE LOCAL WALK (architect
// 2026-09-04: where git cannot answer he does not need git history, and `h`
// must still open). LOCAL HISTORY IS THE
// FALLBACK — the session's own undo/redo timeline as states — and everything
// that walk supports works exactly as it does when bare `g` chooses it:
// `,`/`.`, the diff lane, `'`, bare `v`, the diff-flag cycle, the tab switch.
// WHAT NEEDS GIT IS REFUSED TRUTHFULLY AND ELSEWHERE, at the press that asks
// for it: the walk lamp's own chord and the checkpoint act each card the
// bootstrap's reason, and both faces grey off the one predicate
// (history_remote_walk_available, app_state.h). SO THE ENTRY RAISES NO CARD —
// init() has already put its one line on stderr naming the reason, and the lit
// local lamp beside a greyed Save is the cue that this visit has no git. (The
// tablet has its own clone, so this fallback is for a source
// outside every clone, or a clone that is not the projects home.)
//
// THE ENTRY CHECKS GITHUB WHERE NO ANSWER STANDS (architect 2026-10-28: "every
// time I pop in and out of the history it says checking"): a visit that bootstrapped a clone dispatches
// the GitHub check (dispatch_github_check) when the status reads UNCHECKED (no
// reading taken), UNREADABLE (the clone could not be read or
// fetched into, architect 2026-11-27 — what may have cleared since) or
// OFFLINE (the link may have come up since — the publish chord asks again on
// the same reasoning, run_publish_chord, architect 2026-09-28). UP TO DATE,
// AHEAD, BEHIND, DIVERGED and REFUSED STAND, and Save's face and the GitHub
// card (notifications.h's THE GITHUB CARD, raised again at this entry for a
// failing status) say "as of the last check" truthfully, because
// every act of this program that can move either side writes its own reading:
// the PROJECT OPEN dispatches the check (main.cpp's open arm); the CHECKPOINT'S
// completion writes the act's own fetched reading
// (on_history_checkpoint_complete); a PULL writes UpToDate, and its plan and
// its delayed refusals write what the refs show (run_history_pull_press,
// execute_history_pull). THE OTHER DEVICE MOVING GITHUB BETWEEN TWO VISITS is
// met by the act, not the status: the checkpoint fetches first and refuses on a
// moved remote (RemoteMoved), the pull's plan refuses a branch no longer
// strictly behind the refs the last fetch left (plan_history_pull's Moved).
// The cost is a stale face (and a stale card) until the next act or project
// open.
void GuiInputHandler::open_history_mode_fresh() {
    // THE ENTRY MOVES THE LANE (architect 2026-12-04; render.h's THE
    // COLUMN'S SWITCH; republish_history_lane_now asks it): the live
    // column's flags as the last pass painted them, captured here, at the
    // owner's head, ahead of every write of the visit, collapse as the
    // viewed commit's items expand.
    const std::shared_ptr<FlagLaneInk> outgoing = capture_flag_lane(app);
    // THE STALENESS KICK, ABOVE EVERYTHING (2026-08-07): the walk lives in the
    // prefetch store, and a store describing another source, another
    // projects_repo or a branch tip that has moved would answer this visit out
    // of the wrong history. It runs BEFORE the bind below, so init() binds to
    // the fresh generation — and before `active` goes up, so the kick is not
    // the deferred one.
    kick_history_prefetch_if_stale();
    AppState::HistoryMode fresh;
    if (!fresh.session.init(app, history_prefetch)) {
        // THE FALLBACK, IN ONE ASSIGNMENT. The session keeps the verdict and
        // its reason (GuiHistoryDiff::available), so every surface that needs
        // git reads one stored answer for the visit's whole life and nothing
        // re-runs git per frame. The walk source is written HERE rather than
        // through the switch owner for the reason local_index is: the mode is
        // not `active` yet — set_history_delta returns on that — and the entry
        // already does everything a switch does (focus cleared below, the lane
        // stash dropped, the lane republished, the window damaged), so routing
        // through it would only run that work twice.
        //
        // NO CARD: this press opens the view. The fact has its other
        // reporters (kHistoryUnavailable, history_diff.h, enumerates them).
        fresh.source = GuiHistoryWalkSource::Local;
    }
    // THE SECOND WALK, BOUND TO THE SAME NOW SIDE (2026-08-07). It costs no git
    // and no formatting here — the undo stack's size, the settings writer's GUI
    // half and a copy of the three frozen strings — because every member text is
    // serialized on first ask. It is bound BELOW the session's init for the one
    // reason that matters: the now side it takes is the session's own capture,
    // so the two walks cannot come to disagree about what "now" is.
    //
    // IT CARRIES THE MODE WHERE THE COMMIT SIDE CANNOT (architect 2026-09-04).
    // The commit walk may be empty — a piece whose every checkpoint refuses
    // the strict load opens just as one with a hundred good ones does, beside
    // a blank Remote lane (architect 2026-08-09; the empty walk's ruling is at
    // GuiHistoryDiff::init) — and where the COMMIT side's HEADER itself
    // refuses (which repository, which piece, which source) the view opens on
    // this walk alone, which is what makes
    // `h` a working key where there is no git at all — the fallback's ruling is
    // at the head of this owner.
    fresh.local.init(app, fresh.session.now_side());
    // AND IT OPENS WHERE THE SESSION STANDS (architect 2026-08-08), which is the
    // one place the two walks' entry positions differ. The commit walk opens at
    // 0 because its newest member is where the session is; the LOCAL walk's 0 is
    // the FURTHEST FUTURE state — the far end of the redo stack — and the state
    // on screen is the LIVE member, at the captured redo count. With no redo
    // entries the two coincide, which is why this reads as "still the newest" on
    // an ordinary session. The whole-struct reset zeroes local_index, so this is
    // an assignment the entry makes rather than a default the initializer could
    // carry: only a bound walk knows where its live member is.
    fresh.local_index = fresh.local.live_index();
    // THE ENTRY STOPS A LIVE AUDITION (architect 2026-08-05, the view having
    // no playback): the mode consumes bare Space and never runs a
    // scrub act, so a session still running from before `h` could not be stopped
    // from inside — it would play on under a view that offers no transport at
    // all. THE OWNER IS THIS ENTRY OWNER rather than the toggle's arm, for the
    // reason everything else about a visit lives here: a future second entry
    // inherits the whole shape. It sits past the body's refusal, as every
    // body's own stop does (the stop rule at stop_playback_if_playing's
    // declaration) — below init()'s UNAVAILABLE return. The History key's
    // press has stopped at its door either way, so this finds nothing
    // playing on that road.
    playback_lifecycle.stop_playback_if_playing();
    // THE ENTRY PUTS OUT TRIM AND ADD SEL (architect 2026-11-25;
    // GuiInputHandler::darken_sweep_lamps): the view arrives with no sweep
    // armed. In here TRIM stays dark (its key off the view's allowlist); ADD
    // SEL may be lit again for the diff flags (bare `k`), its click and its
    // waveform sweep building the view's own selection (architect
    // 2026-11-27, GuiInputHandler::touch_sweep_armed). RESTRICT IS LEFT AS
    // IT STANDS: a lit one stays lit through the view
    // and does nothing there (its chord off the allowlist, its seat a
    // stand-in's, the view having no playback) and acts again on leaving.
    darken_sweep_lamps();
    // A TRIM FLAG'S SELECTION STANDS ACROSS THE ENTRY (AppState::
    // trim_flag_selected's IT ENDS; architect 2026-12-04): the flags stand
    // in the view too, the same flag on the same live trim — save where the
    // view's coincidence auto-select at the tail seats an item, which ends
    // it as a tap on that item would.
    fresh.active = true;
    fresh.index  = 0;      // the most recent commit, at every entry
    // The focus seated by the tail's coincidence auto-select, if any, once
    // the list stands.
    fresh.focus  = -1;
    // EVERY ENTRY IS A NEW GENERATION. The flag cache identifies the mode's
    // content by (active, index, focus, compare) plus this, and two sessions of
    // the same piece open in the same shape — the same index, the same focus
    // (none, or the item the tail seats under an unmoved playhead), the
    // same reading, `active` true — so a
    // close and a reopen the paint never sees between would otherwise be
    // indistinguishable from no change at all, leaving the previous session's
    // diff flags on screen. The bump is HERE rather than at the call site
    // because this is the one entry owner, so a second caller inherits it.
    fresh.generation = app.history_mode.generation + 1;
    // (THE ENTRY PARKS NOTHING AND FRAMES NOTHING — architect 2026-08-18, "this
    // removes machinery": the view owns no navigation state at all, so it
    // opens over whatever window the user is already in and leaves it there.)
    app.history_mode = std::move(fresh);
    // THE GITHUB CHECK, at an entry that bootstrapped a clone WHERE NO ANSWER
    // STANDS (the ruling and its proof are at the head of this owner):
    // Unchecked, Unreadable or Offline dispatches, and the status reads
    // Checking until the worker answers, Save's face greying meanwhile (and a
    // GitHub card not yet acknowledged going with the failing status, the
    // tick's sync_github_card); every other reading (Checking itself included — an
    // answer is already on its way) is shown as it stands, a Refused one
    // until the piece is reopened or an act re-reads it (architect
    // 2026-10-28).
    if (history_remote_walk_available(app) &&
        (app.github_status == GuiGitHubStatus::Unchecked ||
         app.github_status == GuiGitHubStatus::Unreadable ||
         app.github_status == GuiGitHubStatus::Offline)) {
        dispatch_github_check();
    }
    // AN ENTRY WHOSE STANDING STATUS IS FAILING RAISES THE GITHUB CARD
    // (architect 2026-11-27; notifications.h's THE GITHUB CARD — Refused,
    // Diverged, Ahead, and Unreadable on a visit with no clone to re-ask): a
    // card acknowledged stands again here; a status the dispatch above just
    // turned to Checking raises nothing, the check's answer being its raise.
    notifications.raise_github_card();
    drop_lane_stash_across_history_edge();
    // AND THE LANE IS REPUBLISHED IN THIS PRESS (2026-08-07): the view opens
    // showing the viewed checkpoint's flags rather than an empty lane that fills
    // on the next tick. The edges' one shape — its owner carries the reasoning.
    republish_history_lane_now(outgoing);
    // AND THE ITEM ON THE PLAYHEAD IS SELECTED (architect 2026-12-07; the
    // rule and its edges at auto_select_history_item_at_playhead), over the
    // list just republished: the entry moves no playhead, so a marker the
    // main page left selected under it enters as the item at its frame.
    auto_select_history_item_at_playhead(app, audio, viewport);
    viewport.invalidate_all();
}

// -- THE PREFETCH'S THREE EDGES (architect 2026-08-07) ----------------------

// START A FRESH SCAN — the ONE funnel. Its five call sites over four
// kickers, re-derived by grep on this name: main.cpp's startup load tail
// (once the source has settled), on_history_checkpoint_complete for every
// outcome that MAY have committed (two of the eight — that site owns the
// derivation), kick_history_prefetch_if_stale below, and
// execute_history_pull's two — the Pulled ending and the three late failures
// that wrote the working tree (FilesFailed / IndexFailed / BranchFailed).
//
// IT SUPERSEDES WHATEVER IS RUNNING, and no caller has to ask: the store's kick
// bumps the generation, clears the queue and replaces the pending run, so a scan
// begun against an older tip is abandoned between candidates and its queued
// members are dropped by tag. The freshness short-circuit that can DECLINE to
// kick lives one function down, and only the `h` entry and the main page's
// publish chord (run_publish_chord's transient bind, architect 2026-11-24)
// go through it.
//
// NO KICK CAN ARRIVE WHILE THE VIEW STANDS, and the four kickers are the whole
// proof: the startup load tail runs once with the view down and no way to have
// opened it; the `h` ENTRY's own kick_history_prefetch_if_stale runs BEFORE
// `active` goes up, deliberately, so init binds to the fresh generation; the
// checkpoint completion's re-warm runs after run_history_commit has already
// closed the view, which bare `h` then refuses to reopen while the bit
// stands; both of the pull's kicks run straight after it closes any
// standing view, on the GUI thread, in the same call; and the main page's
// publish chord kicks through the staleness test only with the view down
// (run_publish_chord). (So no kick is parked
// for later. A visit is BOUND to the store's generation and a restart would
// clear the deque its indices name, which is why the entry kicker's placement
// above `active` is load-bearing rather than incidental: a future kicker that
// could fire under a standing visit has to answer this question.)
void GuiInputHandler::kick_history_prefetch() {
    history_prefetch.kick(app.source_audio_path, app.projects_repo);
}

// THE STALENESS TEST, the `h` entry's own kick and the main page's publish
// chord's (run_publish_chord's transient bind). The store is FRESH for this
// visit when all three of its subject terms still hold: the same source, the
// same projects_repo, and the same branch tip it was built against. Anything
// else and the walk describes a repository this session is no longer asking
// about.
//
// A RUN STILL IN FLIGHT IS FRESH BY DEFINITION, which is what covers the window
// before its header (and with it the tip it read) has arrived: the run was
// kicked for THIS subject and started against a tip nobody has read yet, so
// re-kicking it would only restart the scan the entry is about to stream from.
// THE RUNNING SCAN IS ALWAYS THE NEWEST KICK'S, which is what keeps that
// shortcut honest across a checkpoint or a pull: the checkpoint's completion
// and the pull re-warm through the FUNNEL, which supersedes rather than asking
// this question, and no kick is ever parked for later — none can arrive while
// a view stands (the funnel's own proof above).
//
// THE TIP READ IS A DISCOVERY AND A HEAD READ on this thread, in process — one
// deriving the clone from the loaded source and one for the tip itself — which
// is the whole of what an ordinary entry pays in git; the walk and its
// per-candidate strict loads are the prefetch's.
void GuiInputHandler::kick_history_prefetch_if_stale() {
    const bool same_subject =
        history_prefetch.subject_source_path() == app.source_audio_path &&
        history_prefetch.subject_projects_repo() == app.projects_repo;
    if (same_subject) {
        if (history_prefetch.running()) return;
        if (!history_prefetch.tip_sha().empty() &&
            history_prefetch.tip_sha() ==
                read_history_walk_tip(app.source_audio_path)) {
            return;
        }
    }
    kick_history_prefetch();
}

// THE ARRIVAL HOOK — the platform's prefetch ready fd, once per POLLIN, whatever
// the counter said (the signal means "the queue has something", never how much).
//
// The DRAIN is unconditional: the store is the app's, not the view's, and it
// must stay current whether or not anyone is looking. What is conditional is the
// REACTION, and it is the whole of what a growing walk needs while the view
// stands: the window is damaged, because the diff lane reads a walk that
// just grew — through the flag cache's own fingerprint
// field (it carries the count), which is why an empty-walk entry's first
// member repaints rather than sitting blank.
// FULL-WINDOW DAMAGE, the mode edges' own class: the lane is not worth a
// rect.
//
// TWO EDGES REACT, NOT ONE (2026-08-09): an APPEND, above, and the run BECOMING
// DONE, the walk's count then final. A header arriving alone still costs
// nothing.
//
// AND A RUN THAT FINISHES FAILED ENDS THE VISIT (2026-08-09). The view's premise
// is that this session knows the piece's history; a walk of the history that
// could not be read means it does not, and the empty window's blank lane would
// then be a LIE — it says "no checkpoints" where the truth is "unknown" —
// with no account anywhere of why. So the failure gets the refusal it would have got
// a moment earlier: init's own one-line stderr shape, printed here from the
// reason the store recorded, and the view CLOSED through the one exit owner, so
// the lane republishes exactly as any other close does. The next `h` meets init's stable refusal with the same line.
//
// IT IS NOT A MODAL and raises nothing: nothing asynchronous in this product
// does. It is a visit ending because what it was reading stopped existing.
//
// AND IT SETTLES ANY HELD POINTER GESTURE FIRST, which is what makes it safe to
// be the product's ONE ASYNCHRONOUS CLOSER. Every OTHER closer is a keyboard
// route below on_key's DRAG-MODAL GATE, so none of them can run with a gesture
// live — the whole reason close_history_mode ends none. This one arrives on a
// poll and bypasses that gate, and the view has gestures live in it (the
// region drag and the one nav drag, pan and ctrl-zoom phases alike): left held across the
// reset, the next motion would grow a VIEW-LOCAL region in the EDITOR from an
// anchor the view took, or pan on behalf of a view that is no longer up.
// finalize_active_drags is the existing force-end — the same release bodies
// main.cpp's resize and close callbacks run — so "any end
// commits" stays true, no cancel semantics appear, and by the time the mode
// resets the gate's invariant holds again exactly as it does for a key. It runs
// BEFORE the close so each gesture ends against the state it was made in.
//
// ONE PRODUCER, and it is narrow: a view opened mid-scan ON A BOOTSTRAPPED
// REMOTE WALK whose run then fails. A run that had already failed lands the
// entry on the LOCAL fallback instead (2026-09-04), and such a visit is carved
// out at the site
// below — it never had the premise this closer protects.
//
// AND IT DROPS THE VIEW'S OWN STANDING QUESTION BEFORE IT CLOSES (2026-08-29).
// TWO SURFACES CAN BE UP WHEN THIS FIRES, and the visit's end has to answer for
// each:
//   * THE LOAD CONFIRMATION raised by bare `'` on the viewed member
//     (history_load_in_place). close_history_mode's whole-struct reset clears
//     pending_load_member, so a question left painted would name a subject that
//     no longer exists and its Load would load nothing, silently. The prompt is
//     dropped through the answer's own Cancel body first
//     (GuiPrompt::cancel_load_confirmation). THE HISTORY SUBJECT IS THE TERM
//     and the player's cannot be standing here: the player and this view
//     exclude each other — bare `l` and the Play renders button are outside the
//     mode's allowlist, and route_render_player_key consumes bare `h` — so the
//     only LOAD_IN_PLACE_CONFIRM reachable under a standing visit is this one.
//   * THE PULL'S CONFIRMATION (PULL_CONFIRM, 2026-09-27), which is left standing
//     too: its plan is parked whole on AppState (pending_history_pull — the
//     clone, the directory and both commits), so its answers
//     need nothing the close takes, and the pull re-reads the refs at the act.
void GuiInputHandler::on_history_prefetch_ready() {
    const GuiHistoryPrefetch::DrainResult r = history_prefetch.drain();
    if (!app.history_mode.active) return;
    // A VISIT ON THE LOCAL FALLBACK IS NOT ENDED BY THIS (2026-09-04). The
    // closer below exists because the view's premise — that this session knows
    // the piece's committed history — failed under it; a visit whose bootstrap
    // never answered opened without that premise, on the session's own
    // undo/redo timeline, and a run failing behind it takes nothing away. Its
    // remote half is already refused truthfully at the walk lamp and at the
    // checkpoint act (history_remote_walk_available), which is where that fact
    // belongs.
    if (r.became_done && history_prefetch.run_failed() &&
        history_remote_walk_available(app)) {
        // A view closing under the user is an event he was not watching, so
        // the arrival's sentence is a notification card beside its stderr
        // line (2026-08-29), the store's own reason appended on both — its
        // diagnostic clause on the line, its display clause on the card
        // (GuiFailure, failure.h).
        std::fprintf(stderr, "warptempo_gui: %s: %s\n", kHistoryUnavailable,
                     history_prefetch.scan_failure_reason().diagnostic.c_str());
        notifications.notify(AppState::NotificationClass::Normal,
                             std::string(kHistoryUnavailable) + ": " +
                                 history_prefetch.scan_failure_reason().display);
        if (app.history_mode.pending_load_member)
            prompt.cancel_load_confirmation();
        finalize_active_drags();
        close_history_mode(/*lane_moves=*/true);
        return;
    }
    if (r.members_appended == 0 && !r.became_done) return;
    viewport.invalidate_all();
}

// SWITCH WHAT THE LANE SHOWS — the ONE owner of the (WALK SOURCE, READING)
// pair (architect 2026-08-07), and its callers: TWO ARMS OF
// handle_history_mode_key and nothing else — bare `g`, which steps the WALK in
// kRow's order, and bare `u`, which flips the READING. THE WALK LAMP AND THE
// CUMULATIVE TOGGLE REACH IT THROUGH THOSE SAME ARMS, dispatching their chords
// on_key like every other roster button, so there is no pointer call site to
// keep in step with a key.
//
// SWITCHING SOURCE DOES NOT MOVE THE OTHER WALK'S POSITION — neither field is
// touched here at all, which is what makes the two walks two places a visit can
// come back to (AppState::HistoryMode's `source` owns that rule).
//
// A SWITCH IS A MODE EDGE, with the `,` / `.` step's shape exactly — the same
// acts in the same order, for the same reasons, because the same thing is true
// of it: the lane is about to show a DIFFERENT LIST.
//   * the mode focus AND ITS SELECTION clear, through the one clearer that
//     always takes the pair — both index the painted list, so carrying either
//     would light an unrelated flag; the playhead it landed stays where it is,
//     the step's own rule;
//   * the lane's published content is dropped — the two pointer stashes and the
//     diff-flag list they index describe the reading that is LEAVING — AND
//     REPUBLISHED IN THIS SAME PRESS (2026-08-07, republish_history_lane_now):
//     the arriving reading's list, rects and stem record are standing before the press
//     returns, so the swap is atomic and shows no blank frame;
//   * the arriving list's item on the playhead is selected over it
//     (architect 2026-12-07; auto_select_history_item_at_playhead), the
//     step's own tail;
//   * THE VIEWPORT IS NOT TOUCHED — the step's own rule (architect
//     2026-08-08), and
//     it applies here for the step's own reason: the window is the USER'S while
//     the view stands, so every walk and reading shares one viewport and a
//     switch shows
//     the arriving reading through exactly the frame the leaving one was read
//     in, which is what makes the two readings of one member comparable at a
//     glance;
//   * full-window damage, a discrete command.
//
// IDEMPOTENT AT THE TOP: a
// switch to the walk already shown changes nothing and damages nothing, so it
// is a consumed nothing without the call site testing for it — and it is what
// makes bare `g`'s step safe to express as a plain "the next one" without a
// live-walk test of its own. With one
// button over the chord there is no wrong half and this owner is the whole
// rule. The `!active` guard is defensive — the callers are gated by the mode
// already.
//
// AND IT REFUSES ONE SWITCH (2026-09-04): toward the REMOTE walk on a
// visit that could not bootstrap it. That is the local fallback's other half —
// the entry lands such a visit on Local, and this is what keeps it there for
// the visit's life whatever route asks. The refusal is here rather than in
// bare `g`'s arm because the SOURCE WRITE is this owner's, so the answer is
// one line covering every present and future route; the reasoning and the card
// are at the site.
//
// IT WRITES THE PAIR, both halves per-visit state on HistoryMode (the walk
// SOURCE and the READING, `cumulative`, each reset at both mode edges —
// architect 2026-11-17; the contracts at those fields). Both halves
// arrive here and only here — the `g` step passes (the next walk, the current
// reading) and the `u` toggle passes (the current walk, the flipped reading).
//
// The name covers both axes (architect 2026-09-04): the pair this writes is read back through one accessor,
// AppState::HistoryMode::displayed_delta, so what the switch selects is which
// delta the lane displays — the reading is only half of it.
void GuiInputHandler::set_history_delta(GuiHistoryWalkSource source,
                                        GuiHistoryCompare    compare) {
    if (!app.history_mode.active) return;
    // THE REMOTE WALK NEEDS GIT, AND THIS VISIT MAY NOT HAVE HAD IT (architect
    // 2026-09-04). A bootstrap that could not answer opens the view on the
    // LOCAL walk (open_history_mode_fresh), and the half that reads committed
    // checkpoints then has nothing behind it for the visit's whole life — so
    // the refusal lives at the ONE switch owner rather than at bare `g`'s arm,
    // and no route toward the remote walk, present or future, can get past it.
    // The card is the bootstrap's own reason under the product's one spelling
    // of the fact (kHistoryUnavailable, history_diff.h); the
    // walk lamp's face reads the same predicate and greys, so the press that
    // reaches here is the KEY's.
    if (source == GuiHistoryWalkSource::Commit &&
        !history_remote_walk_available(app)) {
        notifications.notify(
            AppState::NotificationClass::Normal,
            std::string(kHistoryUnavailable) + ": " +
                app.history_mode.session.unavailable_reason().display);
        return;
    }
    const bool cumulative = (compare == GuiHistoryCompare::Cumulative);
    if (app.history_mode.source == source &&
        app.history_mode.cumulative == cumulative) {
        return;
    }
    // THE SWITCH MOVES THE LANE (architect 2026-12-04; render.h's THE
    // COLUMN'S SWITCH; republish_history_lane_now asks it): the leaving
    // delta's items, captured ahead of the pair's write, collapse as the
    // arriving delta's expand.
    const std::shared_ptr<FlagLaneInk> outgoing = capture_flag_lane(app);
    app.history_mode.source     = source;
    app.history_mode.cumulative = cumulative;
    clear_history_mode_focus(app.history_mode);
    drop_lane_stash_across_history_edge();
    // (NO OVERLAY HIDE, architect 2026-08-19: a walk-or-reading switch is one of
    // THE MODE'S THREE OWN EDGES — the record is at close_history_mode.)
    republish_history_lane_now(outgoing);
    // The arriving delta's item on the playhead is selected (architect
    // 2026-12-07; auto_select_history_item_at_playhead).
    auto_select_history_item_at_playhead(app, audio, viewport);
    viewport.invalidate_all();
}

// THE MODE'S OWN KEYBOARD SURFACE — the whole membership, derived from the
// arms below:
//   * bare `h`             — the toggle, the ONE shape bound outside the mode;
//   * bare `u`             — the CUMULATIVE reading's toggle (2026-08-08);
//   * bare `g`             — the WALK's toggle (2026-08-18), the top icon
//     row's WALK LAMP's chord;
//   * bare `,` / `.`       — the walk;
//   * bare Tab / Shift+Tab — the diff-flag cycle, its landing's camera the
//     landing owner's exactly as the live walk's is (Viewport::land_subject);
//   * Ctrl+Tab / Ctrl+Shift+Tab — the TWO PAIRED MARCHES' chords, CLAIMED
//     AND CONSUMED AS NOTHING (architect 2026-11-24: no march runs in the
//     view);
//   * bare Home / End and Shift+Home / Shift+End — the ABSOLUTE ends of the
//     song, both forms (the shifted pair's whole-piece jump is what a jump
//     already means in here, architect 2026-09-26);
//   * bare `c`             — working zoom, centered on the mode's own focus;
//   * bare Left / Right    — the playhead step (2026-09-26).
// NO ALT SHAPE and ONE CTRL FAMILY, the marches' two chords, claimed only
// to be consumed (architect 2026-11-24). The tab switch, bare 5 / 6, is not
// the mode's:
// the allowlist admits it as an ordinary A/B switch. Returns true when the
// press was consumed.
//
// THE ENTRY GATES ARE POSITIONAL, NOT RE-TESTED, and that is the point: this is
// reached from on_key's main body, BELOW every gate that must refuse an entry,
// so each refusal is the existing gate's and there is no second copy to
// drift. In on_key's own order — the prompt swallow (returns unconditionally),
// loading-or-absent audio (returns), the
// keyboard-modal editor gate (keyboard_modal_editor_active + modal_editor_key_-
// blocked: the editor's own keys are its session keys, Escape and Return,
// the chrome's field taking the typing, so an `h` there is dropped
// silently); a live pointer gesture is never live beside a key at all (the one
// touch owner, on_key's statement). Every other key above inherits the
// identical list.
//
// ONLY `h` IS BOUND OUTSIDE THE MODE — the toggle arm sits ABOVE the `!active`
// check and every other arm below it, so with the mode down `u`, `g`, `,`, `.`,
// Tab, the two march chords, Home/End and `c` fall through to the ordinary
// dispatch and behave exactly as the ordinary dispatch binds them. Bare `u`
// and bare `g` are
// bound NOWHERE there, so falling through is the unbound key's own consumed
// nothing, and Ctrl+Tab / Ctrl+Shift+Tab out there are the LIVE marches,
// reached through their own arm in handle_tab_switch_keys. A claim costs a shape outside the mode nothing: it is
// a membership test, and the arm below it is not reached with the mode down.
//
// THE SHAPE IS ITS OWN PREDICATE (history_mode_owns_key) because it has a SECOND
// reader: the roster's mode-scoped grey in the KEYS section
// (history_mode_disables_button, input_pointer.cpp) asks "would this button's
// chord act in the mode", and the answer for the history button's own bare `h`
// is decided HERE — one line above the allowlist — rather than in it. Spelling
// the membership twice is exactly how that face would come to lie about the
// button that opens the view.
// MOST OF THESE SHAPES ARE ALSO BUTTON CHORDS, and the membership is
// RE-DERIVED BY READING kToolbarChords rather than remembered:
//   * BARE `g` — the chrome's WALK LAMP (2026-08-18); this claim is
//     what answers its face
//     LIVE inside the view, its resting grey outside it being its own arm's;
//   * BARE `,` / BARE `.` — the walk's own two buttons (2026-08-05), the
//     roster's first RESTING-DISABLED entries. Outside the view they do not
//     stand (the history stand-ins are seated in the view alone,
//     roster_key_seated),
//     so no tap reaches them; their ENABLED BIT still answers
//     dead out there (redesign_button_enabled reads `history_mode.active` for
//     them);
//   * BARE `u` — the Cumulative toggle's own button (2026-08-08), of
//     that family on exactly the same terms and sharing that arm;
//   * BARE Home / BARE End and SHIFT+HOME / SHIFT+END — the chrome's
//     START and END keys (2026-10-24; their taps
//     bare, their holds the whole-piece pair), claimed
//     below, so both stand in the view;
//   * BARE `c` — the chrome's Center key, likewise;
//   * BARE Tab and SHIFT+TAB — the chrome's NEXT and PREVIOUS
//     MARKER buttons (TransportWalk / TransportWalkPrevious), answered LIVE in
//     the view by this predicate: they step the mode's own diff-flag cycle,
//     greying only at its walls (their arm in redesign_button_enabled).
//     CTRL+TAB and CTRL+SHIFT+TAB, their holds' chords (architect
//     2026-11-24), are claimed here too, and consumed as nothing;
//   * BARE Left / BARE Right — the chrome's LEFT and RIGHT arrows, the
//     playhead step (2026-09-26), answered LIVE by this predicate and greyed
//     by their own arm (horizontal_arrow_step_actionable's `h` arm: a diff
//     flag focused, or the wall).
// Which leaves BARE `h` — the history button's own chord, and the one shape
// here bound outside the mode at all.
bool history_mode_owns_key(GuiKey key, GuiInputState mods) {
    // EVERY ALT SHAPE IS REFUSED: the mode claims no alt chord.
    if (mods.alt) return false;
    // THE ONE CTRL FAMILY: CTRL+TAB AND CTRL+SHIFT+TAB, THE TWO PAIRED
    // MARCHES' CHORDS, CLAIMED TO BE CONSUMED AS NOTHING (architect
    // 2026-11-24: "I don't use the walk in history view, so we can just
    // refuse the walk in all cases in history view"). They arrive as the
    // holds of Next and Previous Marker (the hold's ctrl translation,
    // run_roster_key), which stay live in the view for their
    // plain steps; the view's handle_history_mode_key consumes them silently,
    // no card. CLAIMED, NOT LEFT UNCLAIMED, because an unclaimed key falls
    // past this mode to the ordinary dispatch (on_key keeps no gate on the
    // view's allowlist, architect 2026-10-30), whose handle_tab_switch_keys
    // binds these very chords to the LIVE marches.
    //
    // THE SPELLING IS THE LIVE MARCHES' EXACTLY (is_march_key), the two
    // shapes the live arm binds.
    if (is_march_key(key, mods)) return true;
    // EVERY OTHER CTRL SHAPE IS REFUSED, and the branch stands as a REFUSAL
    // because every shape below it is BARE (or
    // shift-carrying, on Tab, the walk and Home / End), so a ctrl press falling past this
    // line would reach the bare list and be read as its unmodified twin — a
    // Ctrl+H, which binds nothing anywhere and must therefore be as silent as
    // any unbound chord, would
    // come out as the mode's own `h` toggle and close the view. One line, and
    // strict modifier validation holds.
    //
    // (The tab switch, bare 5 / 6, falls through to the allowlist, which
    // ADMITS it — an A/B tab switch works normally in the view, the
    // architect's own ruling.)
    if (mods.ctrl) return false;
    // THE CYCLE IS ONE OF THREE SHIFT-CARRYING SHAPES, and it is admitted in the
    // live cycle's own two spellings: bare Tab forward, Shift+Tab back.
    if (key == GuiKeys::Tab) return true;
    // THE WALK IS THE SECOND (2026-08-07): bare `,` / `.` STEP and shift-exact
    // `,` / `.` JUMP TO THE WALLS — oldest and newest. Both shapes are the
    // walk's own vocabulary, so both are admitted here and the arm below reads
    // the bit; every other combination stays the consumed no-op strict modifier
    // validation makes it (ctrl and alt are already refused above).
    if (key == GuiKeys::Comma || key == GuiKeys::Period) return true;
    // THE THIRD IS SHIFT+HOME / SHIFT+END, THE WHOLE-PIECE JUMP (architect
    // 2026-09-26; on Shift 2026-10-24, the Go to Start / Go to End
    // keys' hold; the bare pair is claimed in the
    // list below). Claimed so the chord means the SAME thing in every
    // state — in this view the bare pair already jumps to the piece's own
    // ends, so the shifted form lands on exactly the same frames and the arm
    // below needs no shape of its own — and claimed rather than left to the
    // allowlist because that is how the bare pair already answers, both for
    // the key and for the roster face derived from this predicate.
    if (mods.shift && (key == GuiKeys::Home || key == GuiKeys::End))
        return true;
    if (mods.shift) return false;
    // BARE `u` IS THE READING'S TOGGLE (2026-08-08) and BARE `g` THE WALK'S
    // (2026-08-18) — BARE ONLY, like `h` and the three below them: a modified
    // `u` or `g` binds nothing anywhere in the product, so strict modifier
    // validation leaves each the consumed nothing it already was and these
    // claims add no shape.
    //
    // BARE LEFT / RIGHT ARE THE PLAYHEAD STEP (architect 2026-09-26, the
    // symmetry with T+W), BARE ONLY as they bind outside: Ctrl / Shift spell
    // nothing on them, so a modified
    // arrow falls past this claim to the allowlist, which admits no arrow and
    // answers the unbound chord with the silence chord_is_bound gives it.
    // CLAIMED RATHER THAN ADMITTED because on_key's marker-lane branch reads
    // the LIVE selection, and a live selection may stand in the view: an
    // admitted arrow would reach it and nudge a live marker. The mode's arm
    // decides the lane over the diff flags instead.
    return key == GuiKeys::H || key == GuiKeys::U || key == GuiKeys::G ||
           key == GuiKeys::Home || key == GuiKeys::End || key == GuiKeys::C ||
           key == GuiKeys::Left || key == GuiKeys::Right;
}

// THE DIFF-FLAG CYCLE'S ONE ACT — the mode's Tab, its one caller the Tab arm
// of handle_history_mode_key below (the view runs no march, architect
// 2026-11-24). Every rule
// the cycle carries — the no-wrap walls, the empty-list nothing, the
// focus-replaces-selection rest, the landing and its damage — is stated at the
// arm that spells it, and this is the one body that runs them.
// EVERY REFUSAL HERE IS SILENT (architect 2026-08-31): a benign
// one-dimensional refusal
// already at its state says nothing — the diff lane is on screen, and one
// glance at it shows both an empty list and a focus resting at its end. The
// walls and the empty arm are consumed no-ops.
void GuiInputHandler::cycle_history_diff_flag_focus(bool forward,
                                                    MarkerLandingFrame frame) {
    // THE STOP IS ONE OWNER'S (history_diff_cycle_target, app_state.h), the
    // walk keys' faces in the view asking it too (architect 2026-11-24), so
    // a key greys exactly where this refuses.
    // The seed, the walls and the empty arm are stated there; each is a
    // silent consumed no-op here.
    const int there = history_diff_cycle_target(app, audio, forward);
    if (there < 0) return;
    playback_lifecycle.stop_playback_if_playing();
    // THE CYCLE REPLACES THE SELECTION WITH ITS STOP, the live cycle's own
    // shape: the set clears and the focus alone stands, which is the plain
    // click's rest too. Ordered so the clearer cannot undo the focus it
    // writes. THE STOP IS AN ITEM, ONE CUE (2026-11-11).
    clear_history_mode_focus(app.history_mode);
    app.history_mode.focus = there;
    // A TRIM FLAG'S SELECTION ENDS, as the main page's walk ends it
    // (AppState::trim_flag_selected's IT ENDS).
    app.trim_flag_selected = GuiTrimFlag::None;
    // THE SELECTED LOOK IN THIS EVENT (2026-11-05, paint_playheads'
    // ONE-STATE RULE): the mode's focus and selection are the diff lane's
    // selected look, so the flag cache is rebuilt here, before the land
    // below can paint the playhead beside the old look; the land's own move
    // of the flags under the playhead, and with it the line's stem, is the
    // pre-paint hook's check (main.cpp) (Viewport::refresh_flag_cache,
    // fingerprint-guarded).
    viewport.refresh_flag_cache();
    // Every branch that reaches here lands, through the movement owner.
    land_playhead_on_domain_frame(
        app, audio, viewport,
        history_diff_flag_landing_domain_frame(
            app, audio,
            app.history_mode.flags[static_cast<std::size_t>(there)]));
    // THE CAMERA IS THE CALLER'S STATEMENT, the live walk's own
    // MarkerLandingFrame and its own switch (jump_playhead_to_focused_marker),
    // and THE LIVE FAMILY'S LANDING IS MIRRORED ARM FOR ARM (architect
    // 2026-09-16; "navigation commands that can be symmetric in the history
    // view should be", 2026-09-22): the mode's Tab arm states Land, the
    // landing owner's walk (Viewport::land_subject,
    // LandingKind::Walk, architect 2026-09-24) over the cursor just seated —
    // at the working zoom, as painted, it centers the flag, on screen or not
    // (arming the hold posture); at every other zoom, finer or coarser, an
    // on-screen flag moves nothing and one found off screen is centered
    // (architect 2026-12-30); the zoom is never written. A single
    // flag always fits, so the owner's cannot-fit verdict is dropped. The
    // Center arm centres at the standing zoom, as the live jump's does; no
    // caller in the view states it today (the view runs no march, architect
    // 2026-11-24), and the frame stays the caller's statement, the live
    // walk's required-frame rule mirrored.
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
    // A DISCRETE COMMAND and the focus ALWAYS moved to get here (every branch
    // above either returned or picked a different index), so the full-window
    // damage the mode's focus click emits on a move is unconditional.
    viewport.invalidate_all();
}

bool GuiInputHandler::handle_history_mode_key(GuiKey key, GuiInputState mods) {
    if (!history_mode_owns_key(key, mods)) return false;

    if (key == GuiKeys::H) {
        if (app.history_mode.active) {
            close_history_mode(/*lane_moves=*/true);
            return true;
        }
        // NOT WHILE GRID ITERATIONS STANDS (architect 2026-09-10, the
        // iteration lock — the rule is at authoring_locked, app_state.h): the
        // view's own acts push history (the revert, the two loads, the
        // checkpoint's save), and TWO MODAL VIEWS ARE NOT COMPOSED, so the
        // ENTRY refuses rather than the seven chords inside it. IT IS THIS
        // ARM'S OWN REFUSAL rather than the composed gate's because THIS
        // DISPATCH RUNS ABOVE THAT GATE (on_key, input_handler.cpp) and must:
        // the read-only bit is irrelevant to the mode — a locked tab reads
        // history exactly as a writable one does — which is the whole reason
        // the mode sits above the lock. So the ITERATION HALF is spelled here
        // and the read-only half is not; asking authoring_locked would close
        // the view to a locked tab, which no ruling does.
        //
        // IT IS RANKED FIRST, above the publishing guard, because the lock is
        // the OUTERMOST STATE (a mode the user turned on deliberately, exactly
        // as the gate's own card ranks it), and the CLOSE above stays ungated:
        // leaving a view is always allowed, and the composed state this arm
        // refuses to create cannot arise for it to leave.
        //
        // THE FACE FOLLOWS THE KEY: the Toggle History View button greys while
        // the lamp stands (iteration_lock_greys, app_state.h), and the grey is
        // all it says — the sentence is this press's, a hover name reporting
        // no state. The view's OWN buttons — Load in place, Revert Selection
        // and the walk's four — need nothing: they are dead outside the view
        // by their own resting term, and the view cannot open under a lit
        // lamp for them to light in.
        if (app.iteration_mode_enabled) {
            notifications.notify(AppState::NotificationClass::Normal,
                                 kIterationLockCard);
            return true;
        }
        // NOT WHILE A CHECKPOINT IS PUBLISHING (2026-08-07). The walk and the
        // now side are both measured against the repository at
        // init(), and the worker is mid-mutation on that repository: a view
        // opened now would show a commit list the act is about to add to, or
        // worse, catch it half-written. One consumed no-op and one line, the
        // mode's own unavailable shape — the wait is seconds and the bit falls
        // by itself. The CLOSE above is deliberately not gated: leaving a view
        // is always allowed.
        //
        // AND IT SAYS SO ON A CARD (architect 2026-08-30): a silent refusal
        // would leave `h` reading as a dead key
        // for the seconds the worker takes. ONE COMPOSER FEEDS BOTH — the
        // stderr line stays, and the words are the picker's own
        // (kCheckpointPublishing, notifications.h), the same fact met
        // one act over. THE FACE FOLLOWS THE KEY here too (architect
        // 2026-09-24): the Toggle History View button greys outside the view
        // on the same predicate (history_view_open_refused_by_publishing,
        // app_state.h).
        if (history_view_open_refused_by_publishing(app)) {
            std::fprintf(stderr, "warptempo_gui: history: %s\n",
                         kCheckpointPublishing);
            notifications.notify(AppState::NotificationClass::Normal,
                                 kCheckpointPublishing);
            return true;
        }
        // ENTRY RE-INITS, always: the diff's now side is frozen at init(), so
        // the visit must measure against the state the user is looking at.
        // AND IT ALWAYS OPENS (2026-09-04) — a bootstrap the remote walk
        // refuses lands on the LOCAL one, so this arm has no refusal to
        // report.
        open_history_mode_fresh();
        return true;
    }

    if (!app.history_mode.active) return false;

    // BARE `g` — THE WALK'S TOGGLE (architect 2026-08-18), the chord the
    // chrome's walk lamp dispatches: it steps the WALK SOURCE in kRow's order
    // with wrap — Git (the committed checkpoints), Session (this session's own
    // undo/redo timeline) — through the ONE switch owner, so the key and the
    // lamp cannot diverge, and it passes the CURRENT reading through
    // untouched (`u` is the only thing that moves that bit).
    //
    // ONE CHORD, ONE BUTTON, ONE AXIS (2026-09-04): the walk lamp is this
    // chord's twin and flips the axis in both directions; with one button
    // there is no wrong half to press.
    //
    // A STEP TOWARD A WALK THIS VISIT NEVER BOOTSTRAPPED IS REFUSED AT THE
    // SWITCH OWNER (2026-09-04), which is why this arm carries no term of its
    // own: it names the next walk in row order and the owner answers whether
    // that walk exists for this visit, carding the bootstrap's reason when it
    // does not — one decision, which the lamp's greyed face reads too.
    //
    // THE WALK ORDER IS SPELLED ONCE, as a table (kRow) read by this step and
    // by nothing else, and the arithmetic is left general so a third walk
    // would need no new shape; the lamp lights on its own walk at the face
    // (redesign_button_selected).
    if (key == GuiKeys::G) {
        static constexpr GuiHistoryWalkSource kRow[] = {
            GuiHistoryWalkSource::Commit,
            GuiHistoryWalkSource::Local,
        };
        constexpr std::size_t kCount = std::size(kRow);
        std::size_t here = 0;
        for (std::size_t i = 0; i < kCount; ++i) {
            if (kRow[i] == app.history_mode.source) {
                here = i;
                break;
            }
        }
        set_history_delta(kRow[(here + 1) % kCount],
                          app.history_mode.compare());
        return true;
    }

    // BARE `u` — THE CUMULATIVE READING'S TOGGLE (architect 2026-08-08). It
    // flips the visit's
    // reading through the same switch owner the walk toggle above uses, so a
    // reading change is
    // the SAME MODE EDGE a walk change is — focus and selection cleared, lane
    // stash dropped, lane republished synchronously, window
    // damaged — and the two can never come to do different amounts of work.
    //
    // THE BIT IS THE VISIT'S (architect 2026-11-17: CUMUL "like
    // session already does"): HistoryMode::cumulative, reset to Iterative at
    // both mode edges with the walk source (its contract at that field), so
    // this toggle lasts the visit. Its KEY is the chrome's
    // HistoryCumulative,
    // which dispatches this same bare chord.
    if (key == GuiKeys::U) {
        set_history_delta(app.history_mode.source,
                          app.history_mode.cumulative
                              ? GuiHistoryCompare::Iterative
                              : GuiHistoryCompare::Cumulative);
        return true;
    }

    // `,` steps OLDER (further back in the walk, index+1), `.` steps NEWER
    // (index-1). Each CLAMPS at its wall as a consumed no-op — the walk has
    // ends, and running off one must not wrap or refuse loudly.
    // SHIFT JUMPS TO THE WALL INSTEAD OF STEPPING TOWARD IT (architect
    // 2026-08-07): Shift+`,` goes to the OLDEST member and Shift+`.` to the
    // NEWEST, the same key naming the same direction. A jump is the STEP'S OWN
    // ACT — the same mode edge below, in the same order — so the two shapes
    // differ in one expression and in nothing else; and standing at the wall it
    // names, it is the step's own consumed nothing.
    // THE STEP KEYS' LONG PRESS IS THE JUMP (architect 2026-10-30).
    // THE TWO STEP BUTTONS ARE THESE KEYS (RedesignButton::HistoryOlder /
    // HistoryNewer, in the Left / Right arrows' seats
    // in the view, which keeps bare Left /
    // Right as its playhead step below): they dispatch the
    // bare chords through on_key like every other button, so this is the one
    // body and a click at a wall is the same consumed nothing a key press is —
    // behind a DEAD FACE, the buttons greying at the wall
    // they stand on through the same two predicates (the truthful-buttons
    // ruling, 2026-08-30; redesign_button_enabled's companions arm) — and
    // they are SHIFT-ADMITTING (redesign_button_shift_
    // admits, app_state.h), so the long press reaches the jump through that same
    // one route and their hover names carry the hold's line that names it; a
    // greyed arrow loses no jump, the jump onto the wall it stands on moving
    // nothing either.
    //
    // THE ACTIVE WALK'S POSITION, never a named one (2026-08-07): the step reads
    // walk_count / walk_index and writes through set_walk_index, so the same body
    // walks the committed history or the session's own undo/redo timeline
    // depending on which tab is lit, and each walk keeps the position
    // the other one left alone. On the Local tab `.` walks INTO FUTURE STATES
    // when redo entries exist, the walk opening at the live member rather than at
    // its newest one (GuiHistoryLocalWalk owns that model). A ONE-MEMBER walk —
    // a session that has authored nothing — clamps at both walls and every press
    // is the same consumed nothing a wall is, as does the commit side's empty
    // window.
    if (key == GuiKeys::Comma || key == GuiKeys::Period) {
        const bool older = (key == GuiKeys::Comma);
        // THE WALL IS ONE PREDICATE PER DIRECTION FOR BOTH SHAPES
        // (history_walk_older_actionable / history_walk_newer_actionable,
        // app_state.h — the Older / Newer buttons' face reads the same walls
        // under the truthful-buttons ruling, 2026-08-30): a step
        // that would run off the end and a jump made while already standing
        // at that end are the same consumed no-op, with no edge and nothing
        // moved, and the EMPTY walk — one address (0), stood at — answers
        // false in both directions with no case of its own. The walk has ends,
        // and reaching one must not wrap — it moves nothing. (The predicate
        // is the step's own compare, named once for the act and the face.)
        //
        // AND THE WALL IS SILENT (architect 2026-08-31): a benign one-dimensional refusal already at its
        // state says nothing — the Older / Newer keys grey on these very
        // predicates, so the grey is the cue and the unmoved lane is the
        // answer.
        if (!(older ? history_walk_older_actionable(app.history_mode)
                    : history_walk_newer_actionable(app.history_mode))) {
            return true;
        }
        // THE DESTINATION HAS ONE OWNER (history_walk_step_landing,
        // app_state.h): the step's index + 1 / − 1 and the twins' walls are
        // spelled there, past the wall check above, which is that owner's
        // precondition. The keys' hover names read the same body to decide
        // whether the twin lands anywhere else, so the hold's line cannot
        // drift from what this press does.
        // THE STEP MOVES THE LANE (architect 2026-12-04, of a step of the
        // walk: "Two, yes"; render.h's THE COLUMN'S SWITCH;
        // republish_history_lane_now asks it): the leaving member's items,
        // captured ahead of the index's write, collapse as the arriving
        // member's expand. A second step while it runs lands it there and
        // starts its own from the widths as painted.
        const std::shared_ptr<FlagLaneInk> outgoing = capture_flag_lane(app);
        app.history_mode.set_walk_index(
            history_walk_step_landing(app.history_mode, older, mods.shift));
        // THE MODE FOCUS AND ITS SELECTION CLEAR ON EVERY STEP, through the one
        // clearer that always takes them together: both index into the list the
        // step is about to replace, so carrying either would light an unrelated
        // flag — and the playhead it landed stays where it is, which is the
        // navigation the click was.
        clear_history_mode_focus(app.history_mode);
        // The lane's published content — the diff-flag list and the two pointer
        // stashes over it — describes the commit that is LEAVING. Same domain on
        // both sides, so no index can be misread, but the FRAMES behind them are
        // the old commit's: dropping all three is what stops a lane press or a
        // Tab step landing the playhead on a flag that is no longer shown. The
        // refill is this press's own (republish_history_lane_now, at the tail),
        // so the emptied state lives only across the handful of lines between.
        drop_lane_stash_across_history_edge();
        // (NO OVERLAY HIDE, architect 2026-08-19: a `,` / `.` step is one of THE
        // MODE'S THREE OWN EDGES — the record is at close_history_mode.)
        // THE VIEWPORT IS THE USER'S ACROSS A STEP (architect 2026-08-08): he
        // pans
        // and zooms once and reads the SAME WINDOW through every step of the
        // walk, so a checkpoint's flags are compared against the previous one's
        // at the magnification he chose rather than at an overview he has to
        // re-establish after each press. NO EDGE FRAMES AT ALL (2026-08-18),
        // the view owning no navigation state: the camera is the user's
        // zoom and pan, in here exactly as outside. So this edge writes NO
        // viewport at all.
        //
        // THE ARRIVING COMMIT'S LANE, PUBLISHED IN THIS PRESS (2026-08-07): the
        // drop above emptied the lane and
        // nothing else in this press republishes it — the step moves no
        // viewport, so no kick rides along — and without this the step would
        // show a blank lane, a flicker, until the next tick.
        republish_history_lane_now(outgoing);
        // The arriving member's item on the playhead is selected (architect
        // 2026-12-07; auto_select_history_item_at_playhead).
        auto_select_history_item_at_playhead(app, audio, viewport);
        viewport.invalidate_all();
        return true;
    }

    // THE ARMS BELOW ARE THE MODE'S OWN RE-EXPRESSIONS of the live commands
    // (architect 2026-08-05 for the Tab family, Home / End and `c`; 2026-09-26
    // for Left / Right). Each is the live arm's gesture read against the
    // mode's own data — the diff-flag list and the mode's own focus — never the
    // live-marker machinery, which navigates by markers the lane is not showing.
    // THEY KEEP THE LIVE ARMS' PLAYBACK REGIME: a body that
    // commits a new cursor position keeps a stop of its own (the stop
    // rule at stop_playback_if_playing's declaration, THE BODIES KEEP THEIR
    // OWN STOPS: the skips, the walk, the center command) and writes through
    // the movement owners. That is where they part from the mode's diff-flag CLICK on the
    // STOP alone — the click lands through the same owner, and it is the stop
    // it deliberately omits.
    // THE STOP HALF HAS NO REACHABLE PRODUCER IN HERE, and is kept anyway:
    // the entry owner stops any session running before `h` and nothing in the
    // view can start one — bare Space is consumed and no scrub act exists in
    // here — so
    // these calls are formalities. They stay because the REGIME is what these
    // arms re-express: a mode-local command that commits a cursor position looks
    // exactly like its live twin, and a future route that could audition in here
    // would inherit the right shape instead of a missing call. The revert act's
    // own stop carries the same note at its site.

    // THE TAB FAMILY IN THE VIEW — the diff-flag cycle, and above it the two
    // march chords, consumed as nothing.
    //
    // BARE TAB / SHIFT+TAB — THE DIFF-FLAG CYCLE, mode-local. Tab
    // steps to the next flag, Shift+Tab to the previous, in the
    // list's own order: rebuild_history_diff_flags leaves `flags` sorted
    // ASCENDING BY time_frame, so list order IS reading order and no second
    // ordering is derived here (the hit stash indexes this same list).
    // NO WRAP, mirroring the live cycle: it lands on the nearest stop in the
    // walk direction and does nothing at all with none ahead, so a Tab on the
    // last flag is a consumed no-op here too. With NO focus standing the
    // PLAYHEAD is the anchor (architect 2026-08-22): Tab takes the nearest flag
    // strictly past it and Shift+Tab the nearest strictly before it, the live
    // cycle's own seed, and a playhead with nothing ahead in the walk direction
    // lands nothing. An empty list is a consumed no-op, in all three of its
    // shapes: an empty delta, an active column whose half of the delta is empty,
    // and the DROPPED-AND-NOT-YET-REBUILT list, whose window every mode edge
    // closes by republishing inside its own press — the rebuild's
    // own refusals (loading or absent audio, no plate yet) still leave it open, so
    // the cold answer stays this arm's, and it is what a step and a Tab arriving in
    // one key batch would have cycled the leaving commit's flags with
    // (drop_lane_stash_across_history_edge owns the whole argument).
    //
    // THE ACT IS ITS OWN MEMBER (cycle_history_diff_flag_focus); this arm is
    // its spelling, not its body.
    //
    // NO MARCH RUNS IN THE VIEW (architect 2026-11-24: "I don't use the walk
    // in history view, so we can just refuse the walk in all cases in
    // history view"): Ctrl+Tab and Ctrl+Shift+Tab, the holds of Next and
    // Previous Marker, are a silent consumed no-op here — nothing moves, no
    // card. WHY: the tabs share one diff-flag focus in the view, so a march
    // could only land both tabs on the one flag the other tab's step
    // reached, which with the playheads apart can move the tab on screen
    // against the march's direction. The hover names drop the hold's line
    // here (redesign_button_tooltip_forks' march roads).
    //
    // THIS ARM RANKS ABOVE THE CYCLE and must: the test below reads the KEY
    // alone, so a march chord's Tab would fall into a step there.
    if (is_march_key(key, mods)) return true;
    // THE STEP'S CAMERA IS THE LIVE WALK'S OWN ANSWER (architect 2026-09-16,
    // the sibling's rule; "navigation commands that can be symmetric in the
    // history view should be", 2026-09-22): MarkerLandingFrame::Land, the
    // landing owner's walk (Viewport::land_subject, LandingKind::Walk), so the
    // walks frame alike at every level in both worlds. No alt term here:
    // history_mode_owns_key refuses every alt shape ahead of this body; the
    // march chords' arm above ranks first.
    if (key == GuiKeys::Tab) {
        cycle_history_diff_flag_focus(!mods.shift, MarkerLandingFrame::Land);
        return true;
    }

    // HOME / END — THE ABSOLUTE ENDS OF THE SONG, deliberately NOT the trim
    // bounds the live BARE arms jump to (architect 2026-08-05). The view reviews
    // the WHOLE piece: a checkpoint's delta is laid out across every authored
    // frame, trimmed window or not, so an End that stopped at a trim bound would
    // hide the flags past it. With a full trim window the two answers coincide
    // (trim_window_is_full), so the difference shows only under a set trim.
    // BOTH SHAPES LAND HERE, bare and SHIFT (history_mode_owns_key claims the
    // shifted pair — architect 2026-09-26, on Shift 2026-10-24): outside the
    // view shift is what asks for the piece's ends,
    // and in here that is what a jump already means, so the chord means one
    // thing in every state and this arm needs no fork. The Go to Start / Go
    // to End buttons stand in the view for this reason, their plain and
    // shifted presses one jump here.
    if (key == GuiKeys::Home || key == GuiKeys::End) {
        // A JUMP THAT WOULD CHANGE NOTHING IS SILENT here too (architect
        // 2026-08-31, the live body's rule): a benign one-dimensional
        // refusal already at its state says nothing, the playhead's own
        // position being the tell. The actionability owner's mode arm reads
        // the diff-flag focus this body clears, the trim flag's selection it
        // writes and the piece's-ends landing its mode bit already selects,
        // so the refusal is exactly "no write below would move anything".
        if (!playhead_end_jump_actionable(app, audio, key == GuiKeys::End,
                                          /*whole_piece=*/false)) {
            return true;
        }
        playback_lifecycle.stop_playback_if_playing();
        // THE MODE ANALOG OF THE LIVE ARMS' SELECTION CLEAR: the playhead is
        // leaving the focused flag for a spot nothing marks, so the focus — and
        // the selection with it, through the one clearer — goes with it;
        // otherwise the flag would keep claiming to be the playhead at its own
        // position. Full-window damage for the face swap, as the mode's click
        // emits on a focus move.
        if (clear_history_mode_focus(app.history_mode)) {
            viewport.invalidate_all();
            // The selected look and the stem record leave with the focus in
            // this event (paint_playheads' ONE-STATE RULE, 2026-11-05),
            // before the playhead moves.
            viewport.refresh_flag_cache();
        }
        // THE TRIM FLAG'S SELECTION THE SKIP LEAVES, the live body's rule
        // (architect 2026-12-04; playhead_skip_trim_flag, which asks no
        // mode): the flag the jump lands on, or none. The view writes none
        // of the live markers' selection (the live world's, standing under
        // the view untouched), so this arm writes the trim flag's alone.
        // Every jump here lands on the piece's ends, so it selects a flag
        // only where that bound of the trim is the piece's own end, and
        // ends a selected one elsewhere; its damage is the trim flags'
        // comparator's (damage_trim_flags).
        app.trim_flag_selected = playhead_skip_trim_flag(
            app, audio, key == GuiKeys::End, /*whole_piece=*/false);
        // The ACTIVE domain's own ends: live_total_frames is what the displayed
        // timeline runs to in either view, and it is the same total the
        // full-window trim range resolves to. THE ARITHMETIC LIVES AT THE
        // SHARED OWNER (playhead_skip_landing_frame,
        // viewport.cpp), whose whole-piece arm this mode bit already selects —
        // which is why `whole_piece` is passed FALSE here and nothing is
        // duplicated: one spelling for every jump in the product. The
        // chrome's two SKIP keys grey in this view through
        // playhead_end_jump_actionable, whose `h` arm reads this same
        // landing and the mode's diff-flag clear. The owner's clamp is
        // idempotent on a value the skip's seat clamps anyway, so this
        // jump is byte-identical to the hand-spelled one.
        // THE CAMERA IS THE WALK'S, as on the main page (architect
        // 2026-12-18, the rule at run_playhead_end_jump): the skip's seat,
        // a movement with no viewport write, then the landing owner's walk
        // over the landing — centered at the working zoom, arming the hold;
        // elsewhere centered only where found off screen (architect
        // 2026-12-30); the zoom never written. The
        // view's diff-flag Tab walk lands by the same walk.
        viewport.seat_playhead_on_skip(
            playhead_skip_landing_frame(app, audio, key == GuiKeys::End,
                                        /*whole_piece=*/false));
        return true;
    }

    // BARE LEFT / RIGHT — THE PLAYHEAD STEP, THE LIVE PAGE'S LANE SPLIT OVER
    // THE MODE'S FOCUS (architect 2026-09-26). With NO diff flag focused (or
    // selected — history_mode_revert_subject_standing, the pair
    // clear_history_mode_focus tests and the mode arm of
    // playhead_end_jump_actionable reads as the live selection's analog) the
    // press is the live waveform lane's step, the SAME BODY
    // (run_waveform_lane_playhead_step): one step in the active column's unit
    // (a painted column on W, a hop on P), the camera the hold posture's
    // (nudge_camera — `c` and the diff-flag walk at the working zoom arm it in
    // here), the hold kept across the step.
    // That body's live-selection clear is skipped in the view: the live
    // selection is the live world's and the view writes none of it, and the
    // mode's own pair is empty by this very branch, so the step clears
    // nothing.
    // With a diff flag focused the press is the MARKER LANE's, and the view
    // authors nothing, so it refuses on a card and stops
    // nothing. The Left / Right keys grey on the same term
    // (horizontal_arrow_step_actionable's `h` arm, app_state.h), so a tap
    // never reaches the card.
    if (key == GuiKeys::Left || key == GuiKeys::Right) {
        if (history_mode_revert_subject_standing(app.history_mode)) {
            notifications.notify(AppState::NotificationClass::Normal,
                                 kHistoryViewMovesNoMarkersCard);
            return true;
        }
        run_waveform_lane_playhead_step(horizontal_arrow_step(
            key == GuiKeys::Left ? -1 : +1, app.active_markers_view));
        return true;
    }

    // BARE `c` — the live arm's recipe with the MODE's focus in place of the
    // live marker's, and the BODY IS NOT HERE: run_center_command owns both
    // recipes and picks between them on the mode bit (2026-08-05). This arm
    // is the
    // CLAIM alone — `c` is the mode's own vocabulary, so it must return true
    // here rather than fall to the allowlist, which does not admit it.
    if (key == GuiKeys::C) {
        run_center_key_command();
        return true;
    }

    return false;
}

// THE MODE'S KEYBOARD ALLOWLIST — the shape read_only_key_blocked has, and for
// the same reason: one gate with a stated membership beats twenty scattered
// refusals. True when the chord is NOT admitted, and its button greys (the
// faces' reader, below).
//
// WHAT IS ADMITTED, the whole list. SPACE IS NOT ON IT (architect 2026-08-05):
// THE VIEW HAS NO PLAYBACK — it is slow there, the mode's full-song trim
// forcing a full target preview render, and was buggy besides — so bare Space
// is a consumed no-op in here, the lower half's pointer press is the mode's
// own navigation press rather than a scrub, and the one entry owner stops a session that was already running
// (open_history_mode_fresh), since a view that consumes Space could not otherwise
// stop one.
//   - 1 / 2 / 3 / 4 (bare)  → THE VIEW SWITCHES (architect 2026-08-04), which
//                             run the `t` and `p` handler bodies. THE
//                             DELTA IS
//                             VIEW-INDEPENDENT AND THE PAINTED SUBSET IS NOT,
//                             which is the whole reason they belong here: a
//                             commit's typed delta is a LINE diff over the three
//                             sidecar texts (history_diff.h), computed once and
//                             identical in every view, while the lane paints
//                             only the ACTIVE COLUMN's half of it
//                             (rebuild_history_diff_flags picks warp or
//                             phase-reset entries by active_markers_view). So
//                             switching views is how both halves of a
//                             checkpoint's delta get read, and it is a REPAINT
//                             rather than a re-init: no session work, no new
//                             walk, no re-measured now side.
//                             THEY RUN THEIR ORDINARY HANDLERS WHOLE, side
//                             effects and all, each weighed against the mode's
//                             own invariants. NONE OF THEM WRITES A STORE OR
//                             PUSHES AN UNDO ENTRY: iteration mode is
//                             target-legal, so the S->T entry wipes nothing
//                             (switch_active_audio_view_to,
//                             input_handler.cpp). `i` is not on this allowlist,
//                             so the bit cannot toggle in here either, and the
//                             view has NO undo-stack producer at all.
//                             `p`'s body clears the live
//                             selection and runs the coincidence auto-select;
//                             the mode neither reads nor paints that selection
//                             (the lane suppresses every live flag while it
//                             stands, and the mode's focus is its own field), so
//                             those land unseen and leave exactly the state the
//                             same press leaves outside the mode. `t`'s body
//                             moves no playhead (a view switch never moves
//                             it, switch_active_audio_view_to): its
//                             translation, and its exact re-express on a
//                             focus the playhead rests on, are
//                             navigation, which is already this mode's
//                             vocabulary — its own diff-flag click lands the
//                             playhead too. The
//                             playback stop is running state, and the flag-
//                             editor teardown is unreachable here (no editor can
//                             be open while this gate is reached at all — see
//                             the modal note below). The S->T tail's target
//                             PREVIEW render is derived data, not authoring
//                             state, and the mode already tolerates one: a
//                             render live from before `h` runs on, and the
//                             load-in-place's own tail triggers one from inside the
//                             mode. The synchronous plate
//                             rebuild each switch ends in is load-bearing rather
//                             than incidental: it is what republishes the lane's
//                             hit rects in the same press (drop_lane_stash_-
//                             across_history_edge states why that means a view
//                             switch is NOT one of the stash-dropping edges).
//                             WHAT THIS COSTS THE FROZEN SIDE is one more
//                             producer of SETTINGS-file drift — active_audio_-
//                             view= and active_markers_view= are persisted keys
//                             — which the commit act already answers by
//                             rebuilding the now side fresh (the drift inventory
//                             is at AppState::HistoryMode).
//                             THE CHROME'S TWO VIEW PAIRS need no rule
//                             of their own: their keys reach these very chords
//                             through the key tap's door
//                             (run_roster_key), like every other
//                             roster key.
//   - k (bare)              → ADD TO SELECTION, the sticky ctrl (architect
//                             2026-09-17, from the tablet: the key "does not
//                             work, it's grayed out, Toggle Add to Selection.
//                             It should work in the Git history… so that I can
//                             select two events — the diff consists of two
//                             events, and I need to select them both if I want
//                             to revert, for example"). THE LAMP IS A PRODUCER
//                             OF THE MODE'S OWN MULTI-SELECTION: while it
//                             stands a PLAIN diff-flag press runs the mode's
//                             CTRL body (select_history_diff_flags_modified
//                             with extend=false, at the router's plain lane
//                             claim, input_pointer.cpp), which is exactly what
//                             the sticky ctrl does to a live flag, AND A
//                             WAVEFORM DRAG IS ITS SWEEP over the diff items
//                             (architect 2026-11-27: "The add to selection
//                             button in history doesn't allow me to drag on
//                             the waveform to select multiple, but it
//                             should."; GuiInputHandler::touch_sweep_armed,
//                             apply_selection_sweep_to). THE REASON
//                             IS THE RIG: the view's multi-selection's other
//                             road is the barrel's ctrl click, which the
//                             fingertip lacks, so the two-flag selection
//                             bare `v` reverts wants the sticky ctrl, the
//                             exact gap it exists to close
//                             (AppState::add_to_selection).
//                             ADMITTED ON THE HEADER'S OWN STANDARD, the
//                             read-only allowlist's argument repeated: the
//                             chord flips a session bit and the click and the
//                             sweep it enables are SELECTION acts over the
//                             mode's own ordinals — no store, no undo entry,
//                             no dirty bit, and the LIVE store selection stays
//                             as untouched as the plain click leaves it. It is
//                             not dispatched from here and not from a mode arm
//                             either: the admission lets the press fall
//                             through to on_key's ordinary body, below the
//                             read-only gate, which admits it too. THE BUTTON
//                             LIGHTS FROM THIS LINE WITH NO ARM OF ITS OWN —
//                             history_mode_disables_button walks
//                             IconAddToSelection's chord through this
//                             predicate.
//   - ' (bare)              → THE LOAD CONFIRMATION on the VIEWED walk member,
//                             and the mode's one admitted
//                             MUTATOR (2026-08-04). It is admitted because in
//                             the mode it loads something else in place: the
//                             key names the member the walk stands on and its
//                             Load answer loads THAT MEMBER's state in place,
//                             which is
//                             the mode's own
//                             act rather than an authoring chord that would
//                             leave the frozen now side describing a state that
//                             no longer exists — and the load-in-place closes
//                             the mode
//                             as part of itself, so the mode never outlives the
//                             state it was measured against. The chrome's
//                             Load in Place key reaches it here, like every
//                             other roster key, through this same bare
//                             chord.
//                             IT IS ADMITTED ON BOTH WALKS (architect
//                             2026-08-08): it raises the load question on
//                             the viewed walk's member, and its Load on
//                             the REMOTE tab loads the commit's
//                             three sidecars (load_history_commit_in_place),
//                             on the LOCAL tab that state of the session's own
//                             timeline as a new undo entry
//                             (load_history_local_entry_in_place). It is one
//                             of the TWO session-conditional admissions, on
//                             THE ACTIVE WALK CARRYING A MEMBER — one term for
//                             both walks, the empty Remote walk being a legal
//                             standing state (the term at the predicate says
//                             why).
//   - Ctrl+Shift+S          → FORCE SAVE AND COMMIT, the mode's second
//                             admitted mutator — THE PUBLISH CHORD, in here
//                             the view's own act (architect 2026-11-24; the
//                             two acts at run_publish_chord's head: the pull,
//                             the check, or a save of whatever the dirty mark
//                             says and a commit of any change git sees, under
//                             the default title with no question asked). The
//                             act is save-FIRST by definition — it runs the
//                             ordinary save through its own owner and only
//                             then writes, commits and pushes. The dispatch
//                             is the `s` arm in on_key (input_handler.cpp);
//                             nothing is dispatched from here. The Save
//                             key reaches it by spelling this chord at its
//                             tap while the mode stands
//                             (run_roster_key) and wears the
//                             commit drawing and the hover name "Force Save
//                             and Commit".
//   - Ctrl+S                → THE PLAIN DISK SAVE (architect 2026-10-10). It
//                             writes the state the session already holds and
//                             touches nothing the view froze; it has no
//                             button in here.
//                             THE ACT'S ADMISSION IS UNCONDITIONAL (architect
//                             2026-09-01: a gate's membership is the chord's
//                             alone): the GitHub status is the act's fork
//                             (run_publish_chord), the SAVE button's grey
//                             reading the same status through
//                             history_checkpoint_actionable and its two
//                             siblings (app_state.h) instead of through this
//                             line. The GLOBAL save lockout while a
//                             checkpoint publishes is GuiSaveOps::save's own
//                             term, mirrored by the Save button's grey.
//   - Bare `v`              → THE REVERT ACT, the mode's THIRD admitted mutator
//                             (architect 2026-08-05; on the bare letter
//                             2026-09-01) and admitted on the same
//                             reasoning as the two above: in the mode it is not
//                             an authoring chord that would leave the frozen now
//                             side describing a state that no longer exists, but
//                             the view's OWN act — it applies the SELECTED diff
//                             flags backwards into the live store and then
//                             CLOSES the view, so the mode never outlives the
//                             state it was measured against.
//                             IT IS THE OTHER ADMISSION CONDITIONAL ON THE
//                             SESSION: with no diff flag selected and none
//                             focused there is nothing to revert, so the chord
//                             drops here as a consumed no-op
//                             (history_revert_actionable, app_state.h — the
//                             subject AND the lock, 2026-08-30,
//                             whose one code reader is this line). THE FACE
//                             MIRRORS IT: the Revert Selection button greys
//                             from this same line — one decision for the chord
//                             and the glyph, the cleanest shape the enabled
//                             predicate has — though the bit MOVES DURING A
//                             VISIT (every click that selects or clears
//                             changes it), by the truthful-buttons ruling
//                             ("Any time a button would be a no-op, grey it",
//                             2026-08-30); the rule is at the history
//                             companions' arm in redesign_button_enabled,
//                             app_state.h. IT IS NOT DISPATCHED FROM HERE, and
//                             not from a mode arm either: admitting it lets
//                             the press fall through to on_key's ordinary
//                             body, which is what puts it BELOW the read-only
//                             gate — a backstop, this admission refusing a
//                             locked tab first (the lock
//                             means hands off the piece's authored state, and
//                             this act writes it; Save-and-Commit, which
//                             authors nothing, is admitted by that gate
//                             instead).
// (Esc is not on it: it never reaches this gate — architect 2026-10-30, the
// roster and the editors' keys the two producers of every key, the editor's
// cancel arriving only under an editor.)
//
// WHILE THAT EDITOR IS OPEN THIS GATE IS NOT REACHED AT ALL: the keyboard-modal
// editor gate sits ABOVE the mode in on_key, so the editor owns every key its
// modality owns, exactly as it does under any other editor.
//
// WHAT THE MODE CLAIMS ONE LINE ABOVE THIS GATE, and so never reaches it:
// handle_history_mode_key's own vocabulary — bare `h` (the toggle), bare `u`
// (the CUMULATIVE READING's toggle, 2026-08-08), bare `g` (the WALK's toggle,
// 2026-08-18), bare `,` and
// `.` (the walk), bare Tab / Shift+Tab (the DIFF-FLAG CYCLE),
// bare Home / End and Shift+Home / Shift+End (the ABSOLUTE ends of the song,
// not the trim bounds), bare `c` (working zoom centered on the mode's own
// focus) and bare Left / Right (the PLAYHEAD STEP, 2026-09-26, refused on a
// card while a diff flag is focused). They are claimed rather than admitted
// for one reason: each is a MODE-LOCAL re-expression,
// reading the diff-flag list, the mode's focus or the reading bit instead of the
// live stores and the live tab band the ordinary arms would reach. That
// function's declaration comment carries the membership; this gate never sees
// any of it.
//
// WHAT IS DELIBERATELY OUT, beyond the obvious authoring chords: `r` (a
// lamp about playback), `o` and bare `m`, THE SCORE
// VIEWER (architect 2026-10-26: the `h` view is a view of its own, so the
// viewer does not open over it; the SCORE key is hidden in here by the
// derived partition, Settings' own answer). (BARE LEFT / RIGHT, the view's
// T+W PLAYHEAD STEP (architect 2026-09-26), are CLAIMED one line above
// rather than admitted here because in the marker lane the very same press
// nudges a marker — an admitted arrow would reach on_key's marker-lane
// branch, which reads the live selection, while the mode's arm decides the
// lane over its own diff flags.)
//
// AND BOTH RENDER CHORDS ARE OUT (architect 2026-08-08): a
// render is an authoring-adjacent act with no meaning in a viewer, so the
// chord has no in-mode meaning to admit. The
// consequence is the roster's, and it is the derived partition working: the
// Render key wears its ORDINARY drawing in here, greyed by the mode,
// joining Undo, Redo and the rest of the consumed roster with no
// hand entry anywhere.
//
// VIEWS AND A/B TAB SWITCHES ARE BOTH ADMITTED (the views architect
// 2026-08-04; the tabs architect 2026-08-18: the tab switch "should work as
// normal in history view"; the tab pair's bare 5 / 6, 2026-11-24). A view switch
// re-reads THE SAME piece — the same three sidecar texts the now side was
// frozen from, the same delta, another column of it — and SO DOES A TAB SWITCH,
// which is what makes the admission cheap rather than a re-entry: the tabs hold
// a value-shaped band alone and share both marker stores and the engine
// settings, so nothing the delta is made of moves with them. The BAND a switch
// moves is not what the session is measured with, and it is the user's own
// for the whole visit, the view owning no navigation state. The bare Tab
// cycle and `c` are the mode's own (2026-08-05), navigating by the diff flags,
// so nothing walks a live marker in here.
//
// THIS LIST IS THE FACES' ALONE (architect 2026-10-30: the roster and the
// editors' keys are the two producers of every key, so the press that
// reaches the view is a roster tap, and on_key keeps no gate on this list):
// a key whose chord this predicate blocks wears the DISABLED face
// while the mode stands and its press is consumed at the arm, so the roster
// says what it will do and a refused chord is never dispatched at all. The
// partition is DERIVED from this function, never hand-listed —
// history_mode_disables_button, input_pointer.cpp, which carries the whole
// inventory. THE DERIVATION ASKS THE BASE CHORD, so a lit button's modifier
// twins are this list's members too, and every one is: Open Project's
// Ctrl+Alt+O and the tab pair's bare 5 / 6 are
// admitted below, Save's tap is the publish chord in here, and the walk's,
// the skips' and the history steps' forms are the mode's own vocabulary
// (history_mode_owns_key), the walk pair's holds — the march chords — claimed
// there and consumed as nothing (architect 2026-11-24) — so no press a lit
// button makes is one this list refuses.
//
// THE PREDICATE IS FREE, NOT A MEMBER, for exactly that reader: it is
// pure, and the KEYS section's writer asks it about a table of chords with no press
// and no handler in hand. IT TAKES THE WHOLE AppState alongside key+mods because
// TWO admissions are conditional on session state (the revert act's, on a
// subject standing on a writable tab, and the load-in-place's, on the active
// walk carrying a member). THE COMMIT ACT'S CHORD CARRIES NO TERM HERE
// (architect 2026-09-01: a gate's membership is the chord's alone — a state
// term here makes the gate answer the view's own chord with "not available in
// the history view"). Each
// condition is decided HERE and restated nowhere, so the face that greys is
// one decision. The whole AppState is taken because the
// REVERT admission composes the active tab's lock, which is not the mode's.
bool history_mode_key_blocked(GuiKey key, GuiInputState mods,
                              const AppState& app) {
    const bool ctrl  = mods.ctrl;
    const bool shift = mods.shift;
    const bool alt   = mods.alt;
    const bool bare  = !ctrl && !shift && !alt;
    // RESET TRIM, Shift+T, the PRESETS key's hold, is not admitted: the
    // view names neither `t` chord — the key is greyed here, bare `t`'s
    // refusal its one road's — so the view refuses it as it refuses every
    // trim write. SHIFT+L, the Play Renders key's hold (architect
    // 2026-12-18), is not admitted either, on bare `l`'s own refusal
    // (architect 2026-12-07: "render player doesn't need to be reachable in
    // history"): the key is greyed here, tap and hold.
    // THE LOAD-IN-PLACE IS EITHER WALK'S ACT (architect 2026-08-08: a local
    // member is a STATE of
    // this session's timeline, and loading a state in place is exactly what the
    // act does). The two differ only in how the member is SPELLED in the
    // confirmation — a short SHA on the Remote tab, the state's signed
    // distance from the save on the Local one (member_label) — and the routing lives at confirm_load_in_place, not here.
    //
    // THE TERM IS THE ACTIVE WALK'S, ONE TERM FOR BOTH (2026-08-09): the walk
    // must have a member. The act names THE VIEWED one,
    // so a walk with none has nothing to name and
    // nothing to load, and one decision refuses the key and greys the top
    // icon row's load-in-place button. Both walks can be empty: the Local walk
    // carries U + R + 1 members and is empty only UNBOUND, and the Remote one
    // opens on an empty window whenever a piece has no eligible checkpoint, a
    // legal standing state (the vocabulary fork is at member_label's spelling and at
    // confirm_load_in_place).
    const bool is_load_in_place =
        (key == GuiKeys::Apostrophe && bare &&
         app.history_mode.walk_count() > 0);
    // THE REVERT ACT (2026-08-05; on the bare letter 2026-09-01, the
    // dispatch arm in input_handler.cpp), the mode's THIRD admitted mutator
    // and its other session-conditional admission: BARE `v` is admitted only
    // while there is a subject to revert — a selected diff flag, or the
    // focused one — so with nothing selected the key drops here as a consumed
    // no-op. THE REVERT SELECTION BUTTON TAKES ITS ROW'S DISABLED FACE FROM
    // THIS SAME LINE — one decision for the chord and the glyph, through
    // history_mode_disables_button's walk of the chord (the truthful-buttons
    // ruling, 2026-08-30). THE TERM IS history_revert_actionable: the subject
    // AND the lock composed once, so a locked tab's Revert Selection greys
    // from this line too rather than lighting a button whose chord the
    // read-only gate below would drop. Unlike
    // the two mutators above it, this key is NOT dispatched from a mode arm:
    // it falls through to on_key's ordinary body, below the read-only gate,
    // which is a backstop for it rather than its first refusal.
    const bool is_revert_act =
        (key == GuiKeys::V && bare && history_revert_actionable(app));
    // CTRL+SHIFT+S IS THE ACT IN HERE (the publish chord, in this view FORCE
    // SAVE AND COMMIT, architect 2026-11-24), AND IT IS ADMITTED UNCONDITIONALLY
    // (architect 2026-09-01: a gate's membership test is the CHORD'S ALONE —
    // a chord the mode owns is admitted as vocabulary, and its ACT answers
    // whatever the session cannot do right now, run_publish_chord, by the
    // GitHub status: the pull while GitHub is BEHIND, the check while
    // offline, the commit while up to date or ahead, a card on the rest).
    //
    // THE FACE IS THE ACT'S TOO: the Save button greys inside the view
    // through history_checkpoint_actionable and its two siblings (app_state.h)
    // read by redesign_button_enabled's own Save arm, instead of through this
    // line and the derived partition. One decision for the key and the glyph.
    //
    // CTRL+S IS THE PLAIN DISK SAVE IN HERE (architect 2026-10-10), admitted
    // for the read-only gate's reason: it writes the state the session already
    // holds and moves nothing the view froze.
    const bool is_publish = is_publish_key(key, mods);
    const bool is_save =
        (ctrl && !shift && !alt && key == GuiKeys::S);
    // CTRL+O IS ADMITTED (architect 2026-08-29, "admit both"), an ACT ON THE
    // SESSION AS A WHOLE: an open TEARS THIS VIEW DOWN, which is not a reason
    // to refuse it but a description of what a reopen does to everything.
    // The picker it raises stands OVER the mode — its router runs ahead of
    // this gate in on_key, its veil consumes the view's presses, and its
    // Material page covers the canvas (PickerSettingsSurface.java), its
    // opener key the one live key (overlay_admits_button) — so a Cancel
    // leaves the view exactly as it stood, this view owning no navigation
    // state to disturb.
    //
    // IT IS THE SHARED PREDICATE'S SHAPE and not a second spelling of it
    // (is_open_project_key, gui_input.h — ctrl-exact, so Ctrl+Shift+O stays
    // the strict rule's consumed no-op here as everywhere), which is also what
    // keeps this admission and the read-only allowlist's answering the same
    // question the same way. The Open Project button's face reads this line
    // by the derived partition.
    const bool is_open_project = is_open_project_key(key, mods);
    // REVERT IS ADMITTED BESIDE IT (Ctrl+Alt+O, architect 2026-09-13,
    // the planner's default): the same act on the session as a whole aimed at
    // the project already open, so Open's reasoning is its reasoning — a
    // reopen tears this view down.
    const bool is_revert_project = is_revert_project_key(key, mods);
    // THE VIEW SWITCH, in EXACTLY the shape the ordinary dispatch requires —
    // bare-exact, read off its own arm in on_key: the four absolute selectors
    // on bare 1/2/3/4 (one axis each, architect 2026-10-14), which run the
    // `t`/`p` handler bodies
    // and are their only road (architect 2026-09-15). Admitting a shape the
    // dispatch does not bind would admit a press that then does nothing, which
    // is the allowlist telling a lie about itself.
    const bool is_view_selector =
        ((key == GuiKeys::Digit1 || key == GuiKeys::Digit2 ||
          key == GuiKeys::Digit3 || key == GuiKeys::Digit4) && bare);
    // ADD TO SELECTION (architect 2026-09-17), bare-exact — exactly the
    // dispatch arm's own spelling and the roster row's, so the key, the button
    // and this admission cannot drift. The argument is in the header's bullet:
    // the lamp turns a plain diff-flag press into the mode's ctrl body and a
    // waveform drag into its sweep (architect 2026-11-27), a finger's roads to
    // a multi-item selection.
    const bool is_add_to_selection = (key == GuiKeys::K && bare);
    // THE A/B TAB SWITCH (architect 2026-08-18): the tab switch "should work
    // as normal in history view — it becomes essentially another view but in
    // mostly readonly mode, with no playback since trim is not mutable". So
    // the tab pair's bare 5 / 6 (architect 2026-11-24, is_tab_selector_key)
    // are an ORDINARY tab switch in here — not a special case and not a
    // closer: the view stays up, the newly active tab's band goes live, and the
    // switch's own tail (kick_waveform_sync) republishes the lane over it.
    //
    // THE MODE RE-BINDS NOTHING, and that is why this is one allowlist entry
    // rather than a re-entry: the A/B tabs hold a VALUE-SHAPED BAND ALONE
    // (viewport, zoom, playhead, trim, read_only) and share the warp store, the
    // phase-reset store and the engine settings,
    // while the displayed delta's whole vocabulary is those two stores plus
    // the scale — so the two walks and the frozen now side describe
    // the same piece on either tab.
    // The undo/redo stacks the LOCAL walk indexes are session-global for the
    // same reason. What the switch does move is the WINDOW, which the view
    // does not own: its entry frames nothing and its exit restores nothing.
    //
    // THE TWO MARCH CHORDS NEVER REACH THIS LIST — Ctrl+Tab and
    // Ctrl+Shift+Tab are claimed by the mode (history_mode_owns_key) and
    // consumed as nothing by handle_history_mode_key one line above this
    // gate: no march runs in the view (architect 2026-11-24).
    const bool is_tab_selector = is_tab_selector_key(key, mods);
    // THE MAGNIFICATION LAMP (architect 2026-10-12: he wants to magnify while
    // walking history), the bare backtick through the shared predicate: a
    // display posture about the picture, authoring nothing the view froze, so
    // the view admits it and the Waveform Magnification button stands in its
    // seat in there by the derived partition. It
    // ADMITS UNCONDITIONALLY, the chord's membership alone, as outside the
    // view (a loaded piece always has its gain curve, GuiAudio::gain_curve).
    const bool is_waveform_magnification =
        is_waveform_magnification_key(key, mods);
    // PLAY RENDERS — BARE `l`, THE RENDER PLAYER'S OPENER — IS NOT ADMITTED
    // (architect 2026-12-07: "render player doesn't need to be reachable in
    // history, so we can gray that out to keep it simple"): its key greys in
    // its seat by the derived partition, and the player never stands over
    // the view. Bare `'` is the view's own load.
    // THE RELEASE LAMP (architect 2026-11-26), its internal chord through
    // the shared predicate: device state, touching nothing the view froze,
    // so the view admits it and the key stands live in here by the derived
    // partition.
    const bool is_release_lamp = is_release_lamp_key(key, mods);
    return !(is_view_selector || is_add_to_selection || is_tab_selector ||
             is_load_in_place || is_revert_act ||
             is_save || is_publish || is_open_project ||
             is_revert_project ||
             is_release_lamp ||
             is_waveform_magnification);
}


// -- THE PUBLISH CHORD'S GUI HALF (Ctrl+Shift+S, both views) ---------------
//
// The act itself is commit_history_checkpoint (history_diff.h): the fetch
// first, the three writes, the three-path commit, the push, and every stderr
// line about them. What lives here is THE CHORD'S FORK in front of it (the
// GitHub status), THE SAVE in front of the act (2026-08-04 — the act saves
// first), the CLOSE of a standing `h` view behind the save (2026-08-07), and
// the DISPATCH onto the background worker with the report that comes back
// from it.

// THE TWO ACTS, ONE CHORD, ONE BODY (architect 2026-11-24: "the history save
// and commit should really be a forced save and commit, because it saves,
// it's the only act that's allowed to violate the view only authoring rule
// for what counts as dirty dot or not ... So in history, it should really be
// called forced save and commit. And so then we're talking about two separate
// acts"). This is their one statement; the other owners point here.
//   1. SAVE AND COMMIT — THE MAIN PAGE'S, SAVE'S LONG PRESS (the twin,
//      redesign_button_shift_admits; architect 2026-11-24: "save should
//      retain both save and save plus commit ... the long press should stay
//      on save"). A CONVENIENCE OVER THE PLAIN SAVE: it exists only while
//      SAVE is lit, i.e. while there is anything to save
//      (plain_save_actionable, live whenever anything is unsaved, architect
//      2026-11-29; his words: "the long press is a convenience if the dirty
//      dot rule means the save is gray, then the convenience is not
//      available"). It
//      saves, then commits and pushes. A grey SAVE refuses the hold with the
//      tap.
//   2. FORCE SAVE AND COMMIT — THE `h` VIEW'S SAVE KEY, whose tap
//      spells this chord there (save_button_publishes,
//      run_roster_key). The one act allowed to write a view-only
//      change: it saves whatever the dirty mark says and commits any change
//      git sees in the sidecars, the view band and the trim included
//      (architect 2026-11-17).
// Both run under THE DEFAULT TITLE (history_checkpoint_title, the one owner
// of the `Update <id>` spelling) with no question asked (architect
// 2026-10-10, the commit-title editor retired). ONE CALLER, on_key's `s` arm
// for Ctrl+Shift+S (is_publish_key, gui_input.h), the two producers being
// the Save key's hold and its tap in the view, above. Ctrl+S is the plain
// save in both views.
//
// THE SESSION IS THE VIEW'S OR THE PRESS'S: inside the `h` view the act reads
// the visit's own; outside it the press binds a TRANSIENT session to the
// prefetch store exactly as the `h` entry does — the staleness kick first,
// then GuiHistoryDiff::init on a local, a discovery and two config reads at
// worst and no strict load — which dies with the press (run_history_commit
// and the pull's plan take its strings by value). One body for both, so the
// forks below cannot come to read differently in the two views.
//
// THE FORK, in order:
//   - A CHECKPOINT ALREADY IN FLIGHT cards the publishing sentence
//     (kCheckpointPublishing) — single in flight, the wait seconds — and is
//     asked BEFORE the transient bind, so no press kicks a scan of a clone the
//     worker is mid-mutation on (bare `h`'s own refusal, for its reason). The
//     face greys on the same bit, but the tap's gate asks the face as last
//     published, so a checkpoint that rose since is answered here. (A standing
//     view never meets it: the act closes the view before the bit rises and
//     bare `h` refuses to reopen one while it stands.)
//   - OUTSIDE THE VIEW, NOTHING TO SAVE IS A SILENT CONSUMED NO-OP — the
//     face's own predicate, plain_save_actionable, asked by the act too, so
//     the face and the act are one decision; the plain save's own answer to a
//     clean session (GuiSaveOps::save_from_key). Asked ahead of the transient
//     bind, so no press on a clean piece kicks a scan.
//   - NO CLONE TO COMMIT INTO (architect 2026-09-04) cards the bootstrap's
//     reason under the product's one spelling of the fact,
//     kHistoryUnavailable — a main-page press's answer; in the view the face
//     greys without a clone for the whole visit.
//   - THE GITHUB STATUS (architect 2026-09-27), read live: in the view the
//     face (history_checkpoint_actionable and its two siblings, app_state.h)
//     greys every status the act cannot run, and on the main page the face is
//     plain_save_actionable alone, so every status reaches here — Checking, Refused,
//     Unchecked, Diverged and Unreadable each card their sentence; OFFLINE
//     ASKS GITHUB AGAIN (dispatch_github_check; architect 2026-09-28) and
//     nothing else, the answer being what the next press acts on — silent in
//     the view, where Save's face greys while the check runs and then wears
//     the answer, and a card outside it, where Save's face says nothing of
//     GitHub; BEHIND is the PULL
//     (run_history_pull_press, its Cancel / Pull confirmation when the pull
//     changes the open piece; the press owns the one road); UP TO DATE OR
//     AHEAD COMMITS: the act saves first, and the worker commits whatever git
//     sees in the three sidecars and pushes, or pushes what the branch already
//     owes; a tree git sees clean and a branch owing nothing end
//     NothingToCommit, which cards (on_history_checkpoint_complete).
void GuiInputHandler::run_publish_chord() {
    if (app.history_checkpoint_in_flight) {
        notifications.notify(AppState::NotificationClass::Normal,
                             kCheckpointPublishing);
        return;
    }
    const bool in_view = app.history_mode.active;
    if (!in_view && !plain_save_actionable(app)) return;
    GuiHistoryDiff        transient;
    const GuiHistoryDiff* session = &app.history_mode.session;
    if (!in_view) {
        kick_history_prefetch_if_stale();
        transient.init(app, history_prefetch);
        session = &transient;
    }
    if (!session->available()) {
        notifications.notify(
            AppState::NotificationClass::Normal,
            std::string(kHistoryUnavailable) + ": " +
                session->unavailable_reason().display);
        return;
    }
    switch (app.github_status) {
    case GuiGitHubStatus::Checking:
        notifications.notify(AppState::NotificationClass::Normal,
                             "GitHub is still being checked");
        return;
    case GuiGitHubStatus::UpToDate:
        // UP TO DATE COMMITS (below): the act fetches first and reads
        // Behind / Diverged before committing.
        break;
    case GuiGitHubStatus::Offline:
        // OFFLINE ASKS GITHUB AGAIN (architect 2026-09-28): THE READING MAY
        // BE STALE — a view opened while the link was still coming up would
        // read offline for its whole life — so the act never answers from it.
        // The press asks again through the check's one dispatcher and does
        // nothing else: in the view Save's face greys while the check runs
        // and then wears the answer, and the next press acts on it (Behind
        // puts the Pull face up; the Save key reads CHECK on these terms in
        // the view, redesign_button_glyph's fourth glyph, 2026-10-28). No
        // card in the view — the face shows the asking; OUTSIDE IT Save's
        // face says nothing of GitHub, so the press says what it did.
        dispatch_github_check();
        if (!in_view) {
            notifications.notify(AppState::NotificationClass::Normal,
                                 "Asking GitHub again");
        }
        return;
    case GuiGitHubStatus::Refused:
        notifications.notify(AppState::NotificationClass::Normal,
                             "GitHub refused this device");
        return;
    case GuiGitHubStatus::Unchecked:
        // No reading at all: the project's check has not answered (it was
        // cancelled) — a source with no clone never reaches here, refused
        // above as unavailable.
        notifications.notify(AppState::NotificationClass::Normal,
                             "GitHub has not been checked");
        return;
    case GuiGitHubStatus::Unreadable:
        // THE CLONE COULD NOT BE READ OR FETCHED INTO (architect
        // 2026-11-27): the check's stderr line says which. The view's entry
        // asks again (open_history_mode_fresh).
        notifications.notify(AppState::NotificationClass::Normal,
                             "GitHub could not be checked");
        return;
    case GuiGitHubStatus::Diverged:
        // FAST-FORWARD ONLY: no in-app resolution. The fix is named on stderr.
        // The tablet is the only committer (architect 2026-09-28), so a
        // diverged tablet is re-placed after its sidecars are copied off.
        std::fprintf(stderr,
            "warptempo_gui: Save and Commit refused: this device and GitHub "
            "have both moved; copy its sidecars off and re-place its clone "
            "with 'warptempo_setup'\n");
        notifications.notify(AppState::NotificationClass::Normal,
                             "This device and GitHub have both moved");
        return;
    case GuiGitHubStatus::Behind:
        run_history_pull_press(*session);
        return;
    case GuiGitHubStatus::Ahead:
        break;
    }
    const std::string& dir = session->project_directory();
    if (dir.empty()) return;
    run_history_commit(*session, history_checkpoint_title(dir));
}

// THEN DO IT — the one caller is run_publish_chord, above, which hands it the
// session it read (the `h` visit's own, or the transient one it bound for a
// main-page press) and the default title.
//
// THE BYTES ARE REBUILT FRESH, NEVER THE SESSION'S FROZEN NOW SIDE, and this is
// the one place in the mode where the difference between them is real. The
// frozen side is honest about AUTHORED state — the mode's gates refuse every
// route that could change a marker or an engine setting — but the settings file
// also carries the per-tab VIEW BAND, and both allowlists admit routes that move
// it (2026-10-30): zoom,
// the touch pan and pinch on the mode's whole navigation surface, and the
// mode's own cursor-moving acts
// — the diff-flag click, the deferred click act and the walk's Tab cycle,
// Home/End and `c`. Committing the
// frozen text
// would therefore write a checkpoint whose view band is a stale copy of one the
// user has since moved — invisible in the diff (which displays only `scale=`)
// and wrong on disk. Rebuilding costs one serialization and is exactly what a
// Ctrl+S at this instant would write.
//
// AND IT IS WHAT KEEPS THE CHECKPOINT HONEST: what lands is exactly what a
// Ctrl+S at this instant would write, view band and all, rather than a snapshot
// the user has since navigated away from — invisible in the diff (which displays
// only `scale=`) and wrong on disk.
//
// THE ACT CLOSES A STANDING VIEW (architect 2026-08-05; from the main page
// there is none to close). The view asks one question —
// what differs between this session and a checkpoint — and an act that has just
// made the answer "nothing" has answered it; leaving the user inside an empty
// view to press `h` is ceremony.
//
// THE PARTITION IS THE SAVE'S (architect 2026-08-07): THE VIEW
// CLOSES IFF THE SAVE LANDED. That is the last thing this thread knows — the
// checkpoint's own verdict arrives seconds later, on a worker, and a view held
// open until then would be a modal wait dressed as a review. So a failed save
// leaves the view exactly as it was (every refusal's shape) and a successful one
// closes it, whatever the repository then says; the three failing verdicts
// report through a CRITICAL NOTIFICATION CARD (architect 2026-08-29) instead
// of through a view left standing.
//
// AND THE ACT IS ASYNCHRONOUS FROM THAT POINT (same ruling). The save is the
// user's own bytes and stays synchronous; the checkpoint is a stage, a commit
// and a network push, which on this thread would freeze the window for as long
// as the remote took. Everything the act needs is CAPTURED BY VALUE here, on the main
// thread — the two path strings, the projects_repo setting, the title, and the
// freshly rebuilt now side — and handed to GuiHistoryCommitWorker, so the user
// can edit, render, undo and even load in place while the checkpoint publishes,
// and what lands is what was on screen when he asked. The capture happens BEFORE
// the close, deliberately: the two strings are the closing session's.
//
// SINGLE IN FLIGHT: the in-flight bit goes up at the dispatch below and comes
// down at the completion, and while it stands the chord's act refuses ahead of
// this function (run_publish_chord's publishing card; Save's grey in both
// views derives from that same bit — see the note at the dispatch) and bare
// `h` will not open a new view.
//
// AND THE BIT ALSO LOCKS OUT EVERY SAVE, globally (2026-08-08), which is
// what makes the coincident-write paragraph below safe rather than merely
// unlucky: the worker writes the three sidecars into projects/<id>/ off the main
// thread, and under the project-folder law a concurrent Ctrl+S would write the
// very same paths through the same fixed temp name. The refusal lives at the one save
// owner (GuiSaveOps::save) and its face is the Save button's grey, the
// commit glyph on it.
// THE PRELUDE SAVE BELOW IS EXEMPT BY ORDERING ALONE — it runs before the bit
// goes up, three statements down — so the act's own save needs no flag and no
// second entry point.
//
// THE ACT SAVES FIRST (architect 2026-08-04): the checkpoint is what you see,
// SAVED and published, one sentence. A commit without the save would leave
// the session claiming unsaved changes over bytes exactly a save's —
// incoherent in the architect's own workflow, where the loaded source LIVES in
// the matched projects/<id>/ and the act's repo write therefore IS the
// working sidecar set. So the prelude below is the REAL Ctrl+S, through its one owner
// (GuiSaveOps::save — the same three atomic writes beside the source, the same
// per-write stderr, the same note_saved tail — the reference move, the
// coalescing stamp's clear and the dirty refold), never a second
// writer or a partial imitation of it.
//
// A FAILED SAVE REFUSES THE WHOLE ACT, and by construction rather than by
// discipline: the refusal returns ABOVE commit_history_checkpoint, the only
// remaining call in this body that writes bytes or runs git, so no
// checkpoint-side write happens and no git is touched. That is
// narrower than "nothing reaches the repository": the save's own three
// writes are sequential, not cross-file transactional (save_ops.cpp), so a
// save that fails partway through can leave earlier atomic renames on disk
// exactly as any ordinary Ctrl+S failure can — and under the project-folder law
// those are repository working-tree paths. The
// save's own failure line has already named the path; this one names the
// act that declined because of it. No modal stands over it (the chord asks
// nothing), which is every other failure's shape in this act too.
//
// THE DOUBLE WRITE IS DELIBERATE AND HARMLESS, AND THE COINCIDENCE IS THE ONLY
// CASE THERE IS. The project-folder law puts the source inside the matched
// projects/<id>/ — the source's parent folder under the clone's projects/ IS the
// project directory, which is the act's own bootstrap rule — so the save and the
// act's own write always hit THE SAME THREE PATHS with BYTE-IDENTICAL CONTENT:
// the now side is built from the save writers' own string halves
// (build_history_now_side mirrors refresh_active_tab_view_from_app onto local
// copies, so a save running first changes none of its bytes), and both writers
// are the atomic tmp + fsync + rename, so the second rename simply replaces a
// file with its own contents. It is not deduped, and no arm here forks on the
// coincidence: recognizing it would mean canonicalizing three absolute paths
// against the repo root and then carrying a skip, to save three renames of bytes
// we already hold.
//
// AND THE PLAIN SAVE STAYS (architect's explicit reasoning): saving to disk is
// its own act and the common one; this act is a save that also PUBLISHES. One
// SAVE key carries both on the main page — its tap the plain save, its long
// press Save and Commit — and in the `h` view its tap is Force Save and
// Commit; Ctrl+S is the plain save in both views and Ctrl+Shift+S the
// publish chord in both (the two acts at run_publish_chord's head).
void GuiInputHandler::run_history_commit(const GuiHistoryDiff& session,
                                         const std::string&    title) {
    // A SECOND ACT CANNOT ARRIVE HERE — the chord's act refuses while one is
    // in flight — and a GitHub check holds the worker only while the status
    // reads Checking, which the act cards; so this guard is unreachable, and
    // it asks THE WORKER rather than
    // the AppState mirror the act reads, because what it protects is that
    // worker's single-job slot. (The two answer the same question a hair apart:
    // the slot frees at the completion event, the bit one call later, inside the
    // callback that event runs.)
    if (history_commit_worker.is_busy()) return;
    GuiHistoryCommitJob job;
    job.repo_root         = session.repo_root();
    job.project_directory = session.project_directory();
    if (job.repo_root.empty() || job.project_directory.empty()) {
        return;
    }

    // THE SAVE SAYS WHY, THE ACT SAYS WHAT IT COST: the owner cards the write
    // it could not do (save_ops.cpp, 2026-09-02), so this prelude raises no
    // second card and keeps the stderr line that names what did NOT happen —
    // the commit — for the terminal.
    if (!save_ops.save()) {
        std::fprintf(stderr,
            "warptempo_gui: Save and commit refused: the save failed, so "
            "nothing was committed\n");
        return;
    }

    // THE REST OF THE CAPTURE, all by value and all on this thread: the setting
    // the guard and the push will read, the default title, and the bytes
    // — rebuilt AFTER the save (which changes none of them, the coincident-write
    // paragraph above) and BEFORE the close (which is a viewport act and touches
    // none of them either), so the checkpoint is exactly this instant's state.
    job.projects_repo = app.projects_repo;
    job.title         = title;
    job.bytes         = build_history_now_side(app);

    // A STANDING VIEW CLOSES ON THE SAVE, and the session's two strings —
    // the derived clone and the project directory — are
    // already captured above, so the close cannot take them with it. (A
    // main-page press has no view to close; its transient session dies with
    // the press.)
    if (app.history_mode.active) close_history_mode(/*lane_moves=*/true);

    // THE BIT GOES UP AFTER THE SAVE, WHICH IS THE WHOLE EXEMPTION the act's own
    // prelude needs: from here on every save is refused at GuiSaveOps::save, and
    // the save three statements above ran while nothing was in flight.
    app.history_checkpoint_in_flight = true;
    // TWO FACES COME OFF THIS ONE BIT AND ONLY ONE OF THEM IS VISIBLE. The
    // FORCE SAVE AND COMMIT face greys on it through history_checkpoint_actionable
    // (app_state.h, the act's own predicate), and that
    // face exists only inside the view — the view has just closed and `h`
    // refuses to reopen one while the bit stands — so that half is structural,
    // kept because it is not a second decision. What the user actually sees is
    // the GLOBAL one: the same bit greys the Save button in every view, and
    // the grey is the whole of it — no label, and no hover name, a hover
    // name reporting no state (redesign_button_enabled and
    // redesign_button_glyph_swapped are the live readers), mirroring the save
    // lockout above.
    job.kind = GuiHistoryJobKind::Checkpoint;
    history_commit_worker.dispatch(
        std::move(job),
        [this](GuiHistoryJobResult result) {
            on_history_checkpoint_complete(result.outcome, result.github);
        });
}

// THE CHECKPOINT'S REPORT, back on the main thread (the platform's completion
// eventfd, main.cpp's wiring). The act has already said everything it has to say
// on stderr — every verdict prints its own line from the worker thread — so what
// this owns is the ONE thing a background act cannot do for itself: telling the
// user, at the window, when the checkpoint he asked for did not happen — failed,
// or had nothing to carry.
//
// IT RAISES A CRITICAL NOTIFICATION CARD (architect 2026-08-29): a failed
// checkpoint is critical, so its card STANDS UNTIL IT IS ACKNOWLEDGED — no
// clock, and nothing that comes after takes it down, a later success
// included: a card is an EVENT, not a slot holding the repository's last
// answer, and the user acknowledges it once he has read it, whatever the
// next act answered (the architect: persistent, dismissed only deliberately,
// 2026-10-01; the chrome's dialog and its OK, 2026-11-30). GuiNotifications
// owns the card and enumerates the critical class's producers
// (notifications.h's CRITICAL).
//
// THE PARTITION, over the act's EIGHT verdicts (GuiHistoryCommitOutcome,
// history_diff.h, whose contract comment owns what each one means):
//   THE TWO ENDINGS — Committed (the branch carries these bytes and the push
//   succeeded), which raises nothing, and NothingToCommit (git saw the three
//   sidecars clean and the branch was not ahead of its remote), which raises
//   ONE NORMAL CARD, "Nothing to commit" (architect 2026-11-17: the
//   face is lit whenever a commit can be made, so a press on a clean tree is
//   told so). Neither is a failure; each says what it has to say on stderr.
//   THE THREE FAILURES — WriteFailed (nothing was committed), CommitFailed (a
//   step refused before anything was published) and CommittedNotPushed (the
//   bytes are in the local branch and the push did not land).
//   THE THREE PRE-COMMIT REFUSALS — RemoteMoved, RemoteUnreachable and
//   RemoteRefused (the act's fetch-first step, or the guard and HEAD tests
//   before it, ended the act with the save landed and nothing committed).
//   WHAT EACH ONE MEANS IS THE ENUM CONTRACT'S TO SAY, and it says it once
//   (GuiHistoryCommitOutcome, history_diff.h) — this end of the wire needs
//   only which class each falls in, so the arms are not re-enumerated here.
//   The six non-endings each raise a critical card, and their texts differ
//   exactly where the user's next move does, which is why the act
//   distinguishes them at all. They are SHORT because a card is one line and
//   the detail is already on stderr, verbatim.
//
// THERE IS NO RETRY KEY AND NOTHING TO ACKNOWLEDGE, AND THE RETRY IS THE
// ACT ITSELF (architect 2026-09-27): a checkpoint that committed and failed to push leaves the GitHub
// status AHEAD, and the `h` view's Save key, Force Save and Commit, runs the
// act again (the save having landed, the main page's hold greys with SAVE),
// whose pre-flight finds the branch still ahead of its remote and
// pushes it.
//
// THE GITHUB STATUS TAKES THE ACT'S OWN READING (`github`, the reading its
// fetch-first step took, and its push's verdict): UpToDate after a push or an
// in-sync ending, Ahead after a failed push, Behind / Diverged / Offline /
// Refused from the three pre-commit refusals — Refused too for a HEAD off
// main and the guard's refusals, which end the act before its fetch. Only an
// act answering Unchecked leaves the status as it stood: one that ended as
// WriteFailed before any reading was taken (the clone would not open, the
// fetch failed in the clone itself, the comparison after it could not be
// read).
//
// AND NOTHING ASYNCHRONOUS RAISES A MODAL WITHOUT CLEARING THE WAY FIRST, so
// this function owes no park or clear on anyone's behalf. The one asynchronous
// modal opener is the platform's close request (Back; main.cpp's
// set_on_close), and it
// owes those guards in its own body: it force-ends every live gesture before
// raising the unsaved-work prompt. This function raises a
// card, which can be pushed from any clock at all, because it takes nothing
// from anyone.
void GuiInputHandler::on_history_checkpoint_complete(
        GuiHistoryCommitOutcome outcome, GuiGitHubStatus github) {
    app.history_checkpoint_in_flight = false;
    if (github != GuiGitHubStatus::Unchecked) app.github_status = github;

    // RE-WARM THE WALK FOR EVERY OUTCOME THAT MAY HAVE MOVED HEAD
    // (2026-09-27). The prefetch store
    // describes the repository as of one tip, so the next `h` must see a
    // checkpoint this act made — and "made" is not the same set as "succeeded".
    //   TWO MAY HAVE COMMITTED: Committed and CommittedNotPushed — each also
    //   reaches its push arm over CLEAN paths the branch was merely ahead with,
    //   where this act committed nothing and HEAD is where the scan already
    //   found it, so the kick is free there.
    //   SIX PROVABLY DID NOT: WriteFailed never commits (a clone that would
    //   not open, an uncomparable branch or a failed write), the three
    //   pre-commit refusals (RemoteRefused, a detached HEAD's among them) end
    //   before the write,
    //   NothingToCommit is the clean, not-ahead ending, which stages and
    //   commits nothing by construction, and CommitFailed is a stage or a
    //   commit that refused — moving the branch is the commit step's LAST act
    //   and no hook runs after it (libgit2, git_repo.h), so a refused commit
    //   left HEAD where it was.
    // Kicking CommittedNotPushed costs one scan on a rare failure and buys the
    // walk being TRUE after it.
    //
    // THE KICK SUPERSEDES AN IN-FLIGHT SCAN rather than being swallowed by one,
    // and that is the funnel's own idiom rather than anything spelled here:
    // GuiHistoryPrefetch::kick BUMPS THE GENERATION, clears the queue and
    // replaces the pending run, so a scan started against the pre-commit tip is
    // abandoned mid-walk and its remaining members are dropped by tag. (The
    // freshness SHORT-CIRCUIT that treats a running scan as fresh lives at
    // kick_history_prefetch_if_stale, the `h` ENTRY's path, and this route does
    // not go through it — which is what keeps a completion-time re-warm from
    // being answered by the very scan it is meant to replace.) The scan's git
    // READS may also have raced this act's mutations — the accepted overlap
    // recorded at GuiHistoryPrefetch — and this kick is what rebuilds whatever
    // did. The view is already closed by now: run_history_commit closed it,
    // and bare `h` refuses to reopen it while the act is in flight (the
    // funnel's own proof).
    if (outcome == GuiHistoryCommitOutcome::Committed ||
        outcome == GuiHistoryCommitOutcome::CommittedNotPushed) {
        kick_history_prefetch();
    }

    switch (outcome) {
    case GuiHistoryCommitOutcome::Committed:
        // THE COMMITTED ENDING raises nothing: the checkpoint is committed and
        // the push succeeded, and a clean ending is not an event the user
        // needs a card for (a render's completion is ruled the same way). A
        // failure card standing from an earlier act stands on — it is the
        // user's to acknowledge.
        break;
    case GuiHistoryCommitOutcome::NothingToCommit:
        // A TREE GIT SEES CLEAN CARDS (architect 2026-11-17): Force Save and
        // Commit's face is lit whenever a commit can be made
        // (history_checkpoint_actionable), and the main page's Save and
        // Commit whenever SAVE is (plain_save_actionable), neither on a
        // change git was asked about, so the press that found nothing says
        // so — the NORMAL class, an answer to the press, not a failure.
        notifications.notify(AppState::NotificationClass::Normal,
                             "Nothing to commit");
        break;
    case GuiHistoryCommitOutcome::WriteFailed:
        notifications.notify(AppState::NotificationClass::Critical,
                             "Checkpoint failed: nothing was committed");
        break;
    case GuiHistoryCommitOutcome::CommitFailed:
        notifications.notify(
            AppState::NotificationClass::Critical,
            "Checkpoint failed: files written but not committed");
        break;
    case GuiHistoryCommitOutcome::CommittedNotPushed:
        // The bytes are in the branch and the push did not land. The status
        // reads Ahead and the publish chord retries; the card stands until
        // the user acknowledges it. ONE CLAUSE like its siblings (2026-09-01).
        notifications.notify(AppState::NotificationClass::Critical, "Checkpoint committed but not pushed");
        break;
    // THE THREE PRE-COMMIT REFUSALS (architect 2026-09-27, the act fetching
    // first): critical like the family, the act being asynchronous. The save
    // has landed; nothing was committed.
    case GuiHistoryCommitOutcome::RemoteMoved:
        notifications.notify(AppState::NotificationClass::Critical,
                             "Checkpoint refused: GitHub has newer checkpoints");
        break;
    case GuiHistoryCommitOutcome::RemoteUnreachable:
        notifications.notify(AppState::NotificationClass::Critical,
                             "Checkpoint refused: GitHub cannot be reached");
        break;
    case GuiHistoryCommitOutcome::RemoteRefused:
        notifications.notify(AppState::NotificationClass::Critical,
                             "Checkpoint refused: GitHub refused this device");
        break;
    }
}

// -- THE GITHUB CHECK AND THE PULL (architect 2026-09-27) --------------------

void GuiInputHandler::dispatch_github_check() {
    if (history_commit_worker.is_busy()) return;
    GuiHistoryCommitJob job;
    job.kind              = GuiHistoryJobKind::Check;
    job.source_audio_path = app.source_audio_path;
    job.projects_repo     = app.projects_repo;
    app.github_status     = GuiGitHubStatus::Checking;
    // Save's face reads the status through the KEYS section at the tick's
    // publish, and a GitHub card not yet acknowledged leaves with the
    // failing status through the tick's sync (sync_github_card); this damage
    // repaints the view while it stands.
    if (app.history_mode.active) viewport.invalidate_all();
    history_commit_worker.dispatch(
        std::move(job),
        [this](GuiHistoryJobResult result) {
            on_github_check_complete(result.github);
        });
}

// THE CHECK'S ANSWER, on the main thread: the status, and A FAILING ONE
// RAISES THE GITHUB CARD (architect 2026-11-27: "I prefer that we show a red
// card permanently where there's any failure"; 2026-11-30, a dialog to
// acknowledge; notifications.h's THE GITHUB CARD) wherever he is, the main
// page included — the check runs at every
// project open. Save's face and the card are the whole report; the failing
// readings printed their cause on stderr from the worker.
void GuiInputHandler::on_github_check_complete(GuiGitHubStatus status) {
    app.github_status = status;
    notifications.raise_github_card();
    if (app.history_mode.active) viewport.invalidate_all();
}

// THE PULL'S PRESS (architect 2026-09-27) — the publish chord, Ctrl+Shift+S,
// in either view (SAVE's long press on the main page, the `h` view's Save
// key), with the GitHub status BEHIND, reached from run_publish_chord's status
// fork with the session that press read (the `h` visit's own, or the main
// page's transient one; the plan copies its strings, so the question may
// outlive it). SYNCHRONOUS AND NETWORK-FREE: the plan reads the local refs the last
// check fetched (plan_history_pull) and refuses unless the branch is still
// strictly behind them — a terminal commit or pull since the check is
// `Pull refused: this device has moved`, the status taking what the refs now
// show. THE QUESTION IS ASKED ONLY WHEN THE PULL CHANGES THE OPEN PIECE, and
// only here, by the key — never by an asynchronous arrival: "Pull GitHub's
// newer checkpoint and reload this piece?", Cancel / Pull (architect
// 2026-10-19: one road, Pull reloads — a confirmation whose Pull discards
// the session). A pull that leaves
// the open piece alone runs at once: the face said Pull, and the piece's
// stores, undo and unsaved edits stay as they were; pressed in the `h` view,
// the view closes, and its exit writes the live selection by its own rule
// (a selection the playhead left ends, the marker standing on the playhead
// is selected: close_history_mode), which the session keeps.
void GuiInputHandler::run_history_pull_press(const GuiHistoryDiff& session) {
    GuiHistoryPullPlan              plan;
    GuiGitHubStatus                 reading = app.github_status;
    const GuiHistoryPullPlanVerdict v       = plan_history_pull(
        session.repo_root(), session.project_directory(), plan, reading);
    if (v == GuiHistoryPullPlanVerdict::Unreadable) {
        notifications.notify(AppState::NotificationClass::Normal,
                             "Pull failed: nothing was changed");
        return;
    }
    if (v == GuiHistoryPullPlanVerdict::Moved) {
        std::fprintf(stderr,
                     "warptempo_gui: Pull refused: the branch is no longer "
                     "strictly behind its upstream\n");
        app.github_status = reading;
        viewport.invalidate_all();
        notifications.notify(AppState::NotificationClass::Normal,
                             "Pull refused: this device has moved");
        return;
    }
    // HEAD NO LONGER ON MAIN (a terminal checkout since the check): the
    // status reads Refused, and the card is the one the publish chord says under that
    // status. The cause is on stderr.
    if (v == GuiHistoryPullPlanVerdict::Refused) {
        app.github_status = reading;
        viewport.invalidate_all();
        notifications.notify(AppState::NotificationClass::Normal,
                             "GitHub refused this device");
        return;
    }
    if (!plan.touches_open_piece) {
        execute_history_pull(plan);
        return;
    }
    app.pending_history_pull = std::move(plan);
    playback_lifecycle.stop_playback_for_modal_open();
    app.prompt.present("Pull GitHub's newer checkpoint and reload this piece?",
                       kPromptCancelPull,
                       DialogTrigger::PULL_CONFIRM);
    viewport.invalidate_all();
}

void GuiInputHandler::answer_history_pull() {
    if (!app.pending_history_pull) return;
    const GuiHistoryPullPlan plan = std::move(*app.pending_history_pull);
    app.pending_history_pull.reset();
    execute_history_pull(plan);
}

void GuiInputHandler::cancel_history_pull() {
    app.pending_history_pull.reset();
}

// THE PULL ITSELF, and its report. Every path the pull changes is forced to
// GitHub's bytes (run_history_pull). A PULL THAT CHANGES THE OPEN PIECE — the
// one the question confirmed — forces all three of its sidecars to the pulled
// checkpoint and reopens the project through the Revert road with no second
// question (the prompt was it), so undo and unsaved edits go; one that leaves
// the open piece alone moves the branch and every other changed file and
// leaves the session's stores, undo and unsaved edits as they were, where
// the view stood its close alone writing the live selection by its exit's rule
// (close_history_mode), which the session keeps. EITHER WAY THE VIEW CLOSES (the walk
// just changed; every mutator closes the view, so no visit outlives a write
// to what it was measured against) and the walk is re-warmed through the
// funnel, HEAD having moved. Success is silent; the status reads UpToDate.
//
// THE RELOAD IS GATED ON ITS OWN REOPEN (run_history_pull's reopen gate): the
// pull hands this body the upstream's sidecars for the open piece, staged, and
// the gate answers them with the Revert road's own two refusals — the project
// model, then the strict dry run against the live source with the sidecars
// read from the staging (source_load_dry_run's sidecar-folder form, the EOF
// walls included) — so a checkpoint the reopen would refuse is refused BEFORE
// the pull writes anything, and the session stands as it was.
void GuiInputHandler::execute_history_pull(const GuiHistoryPullPlan& plan) {
    const GuiHistoryReopenGate reopen_gate =
        [this](const std::filesystem::path& sidecar_dir)
        -> std::optional<GuiFailure> {
        const std::filesystem::path folder =
            std::filesystem::path(app.device_config->projects_path) /
            app.project_name;
        auto project = resolve_project(folder);
        if (!project) return plain_failure(project.error());
        return source_load_dry_run(project->source, sidecar_dir);
    };
    GuiGitHubStatus             reading = GuiGitHubStatus::Unchecked;
    const GuiHistoryPullOutcome outcome =
        run_history_pull(plan, reopen_gate, reading);
    switch (outcome) {
    case GuiHistoryPullOutcome::Pulled:
        app.github_status = GuiGitHubStatus::UpToDate;
        if (app.history_mode.active) close_history_mode(/*lane_moves=*/false);
        kick_history_prefetch();
        viewport.invalidate_all();
        if (plan.touches_open_piece) revert_project(/*question_asked=*/true);
        return;
    // THE TWO DELAYED REFUSALS take what the refs show NOW (`reading`,
    // run_history_pull's re-read), as the press's immediate refusals do: the
    // question may have stood for minutes, and the face must spell what the
    // next press will do.
    case GuiHistoryPullOutcome::Moved:
        app.github_status = reading;
        viewport.invalidate_all();
        notifications.notify(AppState::NotificationClass::Normal,
                             "Pull refused: this device has moved");
        return;
    case GuiHistoryPullOutcome::Refused:
        app.github_status = reading;
        viewport.invalidate_all();
        notifications.notify(AppState::NotificationClass::Normal,
                             "GitHub refused this device");
        return;
    case GuiHistoryPullOutcome::Unreadable:
        notifications.notify(AppState::NotificationClass::Normal,
                             "Pull failed: nothing was changed");
        return;
    case GuiHistoryPullOutcome::WouldNotLoad:
        // THE REOPEN WOULD REFUSE THE PULLED PIECE, so nothing moved: the
        // session, the files, the index and the branch are as they were, and
        // stderr carries the dry run's own reason. Normal, like the other
        // refusals that wrote nothing.
        notifications.notify(AppState::NotificationClass::Normal,
                             "Pull refused: GitHub's checkpoint of this piece "
                             "would not load");
        return;
    case GuiHistoryPullOutcome::FilesFailed:
    case GuiHistoryPullOutcome::IndexFailed:
    case GuiHistoryPullOutcome::BranchFailed:
        // THE FILES MOVED AND THE BRANCH DID NOT — the one pull failure that
        // leaves the clone for the user to finish by hand (stderr says what
        // happened), so it is CRITICAL. The view closes: the walk it was
        // measured against no longer describes the working tree. The
        // session is not reopened, so the live selection the exit writes
        // by its own rule (close_history_mode) stands in it.
        if (app.history_mode.active) close_history_mode(/*lane_moves=*/false);
        kick_history_prefetch();
        viewport.invalidate_all();
        notifications.notify(
            AppState::NotificationClass::Critical,
            "Pull failed: the files were updated but the branch did not move");
        return;
    }
}


namespace {

// THE REVERT'S ONE APPLY BODY (2026-09-16), generic over
// the two marker stores — they are one template, GuiMarkerStore — so the
// column arms in run_history_revert differ only in how a then line becomes a
// marker, which `restore` answers: the marker, or nothing after its own
// stderr line for the unreachable refused line. It writes the PROPOSED copy
// only; the install is the act's.
//
// EVERY FLAG NAMES ITS OWN ROW — (frame, ordinal within the frame's run),
// HistoryDiffFlag::then_ordinal / now_ordinal, render.h; the contract at
// GuiHistoryWarpEntry::ordinal, history_diff.h — and the two passes address
// by those identities so that no earlier edit can shift a later target,
// every item at its one frame (HistoryDiffFlag::time_frame, render.h; one
// item, one frame, architect 2026-11-11):
//   1. DELETIONS. Every flag with an ADDED half (an added-only flag, a changed
//      item) names the now-side row (time_frame, now_ordinal). Each resolves
//      against the store AS IT STOOD WHEN THE ACT BEGAN — the run's first
//      index by lower_bound plus the ordinal, present iff that index still
//      carries the frame (an absent row — the live run shorter than the
//      flag's now side, reachable in the iterative reading — is nothing to
//      delete, never a refusal). The resolved indices are erased in
//      DESCENDING order, so each erase shifts only rows above it, which
//      nothing left to erase names.
//   2. RESTORES. Every flag with a REMOVED half puts its then line back at
//      (time_frame, then_ordinal) within the frame's run as it stands after the
//      deletions — the run's first index plus min(then_ordinal, run length) —
//      applied in ASCENDING (frame, then_ordinal). Ascending is what makes a
//      whole-delta revert reproduce the checkpoint's run byte for byte: after
//      the deletions the run holds exactly the lines both sides shared, in
//      order, and seating the removed lines from the lowest then-ordinal up
//      finds every slot below each one already filled by the line the
//      checkpoint had there. The min clamps a PARTIAL revert — a subset of a
//      run's flags — to the end of the run the live store actually has,
//      which is as much of the checkpoint's order as that subset can name.
// Frames are disjoint runs, so the order across frames is immaterial; a seat
// inside a run keeps the store ascending by construction and nothing is
// re-sorted. A restored marker is FRESH, the load's own shape: the
// session-only scratch on a warp marker is at its defaults exactly as a load
// delivers it (the at-most-one-bpm-owner invariant survives trivially — this
// never sets the bit).
template <typename GuiM, typename Restore>
void apply_history_revert_column(GuiMarkerStore<GuiM>&               proposed,
                                 const std::vector<HistoryDiffFlag>& flags,
                                 const std::vector<int>&             subject,
                                 Restore                             restore) {
    std::vector<GuiM>& mv = proposed.markers_mut();
    const auto run_begin = [&mv](int64_t frame) {
        return std::lower_bound(
            mv.begin(), mv.end(), frame,
            [](const GuiM& m, int64_t t) { return m.time_frame < t; });
    };
    const auto run_end = [&mv](int64_t frame) {
        return std::upper_bound(
            mv.begin(), mv.end(), frame,
            [](int64_t t, const GuiM& m) { return t < m.time_frame; });
    };

    // Pass 1: the now-side rows, every one resolved against the pre-act store
    // before the first erase, then erased from the highest index down. Two
    // flags cannot name one row (each added line has its own now ordinal);
    // the unique is the defensive floor under that.
    std::vector<std::size_t> doomed;
    for (int idx : subject) {
        const HistoryDiffFlag& f = flags[static_cast<std::size_t>(idx)];
        if (!f.added) continue;
        const std::size_t at =
            static_cast<std::size_t>(run_begin(f.time_frame) - mv.begin()) +
            static_cast<std::size_t>(f.now_ordinal);
        if (at < mv.size() && mv[at].time_frame == f.time_frame) {
            doomed.push_back(at);
        }
    }
    std::sort(doomed.begin(), doomed.end(),
              [](std::size_t a, std::size_t b) { return a > b; });
    doomed.erase(std::unique(doomed.begin(), doomed.end()), doomed.end());
    for (const std::size_t at : doomed) {
        mv.erase(mv.begin() + static_cast<std::ptrdiff_t>(at));
    }

    // Pass 2: the then lines, seated from the lowest ordinal up.
    struct Restored {
        int64_t frame;
        int     ordinal;
        GuiM    marker;
    };
    std::vector<Restored> restores;
    for (int idx : subject) {
        const HistoryDiffFlag& f = flags[static_cast<std::size_t>(idx)];
        if (!f.removed) continue;
        std::optional<GuiM> nm = restore(f);
        if (!nm) continue;
        restores.push_back({f.time_frame, f.then_ordinal, std::move(*nm)});
    }
    std::stable_sort(restores.begin(), restores.end(),
                     [](const Restored& a, const Restored& b) {
                         return (a.frame != b.frame) ? a.frame < b.frame
                                                     : a.ordinal < b.ordinal;
                     });
    for (Restored& r : restores) {
        const auto           begin = run_begin(r.frame);
        const std::ptrdiff_t len   = run_end(r.frame) - begin;
        const std::ptrdiff_t seat =
            std::min<std::ptrdiff_t>(static_cast<std::ptrdiff_t>(r.ordinal), len);
        mv.insert(begin + seat, std::move(r.marker));
    }
}

}  // namespace

// -- THE REVERT ACT --------------------------------------------------------
//
// BARE `v`, THE HISTORY VIEW'S THIRD MUTATOR (architect 2026-08-05; on the
// bare letter 2026-09-01): apply the
// SELECTED diff flags' INVERSES to the live store of the active column, close
// the view, and land on what the act changed as a Load in Place lands
// (architect 2026-12-30; the body's tail). The one caller is on_key's own
// `v` arm, which is reached
// only while the mode stands, only past the read-only gate, and only with the
// allowlist having admitted the chord — which it does only while a subject
// stands on a WRITABLE tab (history_revert_actionable, app_state.h, whose
// ONE code reader is that key gate; the lock joins the subject there,
// 2026-08-30). The Revert Selection BUTTON'S grey reads the same decision
// through the derived `h` partition (the truthful-buttons ruling,
// 2026-08-30), so the button greys with no subject and a click on
// it is the dead face's consumed nothing. The rule is at the history companions'
// arm in redesign_button_enabled, app_state.h; the predicate keeps its one code
// reader, the face reaching it through the partition's walk.
//
// IT IS FULLY MANUAL AND IT ALWAYS FORCES — the architect's explicit ruling, and
// the reason there is not one coherence check in this body. The user may select
// any subset of any commit's delta, in either compare reading, and the act
// applies each member blindly: it may well produce a state that is not the
// checkpoint's and not the session's, and that is the tool working as ruled
// rather than a hole in it. The mitigation is the one every authoring act has —
// ONE undo entry for the whole act, so Ctrl+Z takes back the lot.
//
// ITS ONE REFUSAL IS THE PAST-EOF WALL, whole and ahead of everything (the
// body's first block). IT ASKS NOTHING OF LABELS: one label defined at two
// rows loads and renders, both definitions and every reference struck
// (warpmarkers.h's label-definition note), so no store this act can build is
// unloadable and nothing of it is vetoed — the states the always-forcing
// rule is about (coincident frames, an ambiguous label, the red-flag
// normalizations) all load and render.
//
// THE PER-CLASS INVERSE, read off the flag's own two bits, EACH HALF NAMING
// ITS OWN ROW (2026-09-16 — the identity is (frame,
// ordinal within the frame's run), HistoryDiffFlag::then_ordinal /
// now_ordinal, render.h; the contract at GuiHistoryWarpEntry::ordinal,
// history_diff.h):
//   * ADDED ONLY (a plain label, the newer side has this line and the older
//     did not) →
//     DELETE the live row at (frame, now_ordinal). None there is NOTHING
//     HAPPENING for that flag — never a refusal, never a diagnostic.
//   * REMOVED ONLY (a struck label, the older side had it and the newer
//     dropped it) →
//     PUT THE THEN SIDE BACK at (frame, then_ordinal) within the live run.
//   * CHANGED (a marker changed in place) → BOTH: delete the now row, put the
//     then line back at its own ordinal. It is not an in-place write, because
//     the two halves may sit at different ordinals of one run, and only the
//     two inverses composed put the then line where the checkpoint had it.
//   A MOVED marker is two items (architect 2026-11-11): its
//   removed item restores the then line at the old frame and its added item
//   deletes the now row at the new frame, each its own act, in either order —
//   each resolves against the store as that act finds it, the restore's seat
//   clamped to the run it finds: reverting both (one act over both, or two
//   acts) puts the marker back at its old frame alone; reverting the removed
//   item alone leaves a marker at both frames, the added item alone at
//   neither, as asked (the act always forces).
//
// ONE FLAG IS ONE LINE, AND COINCIDENT LINES ARE LEGAL, which is what the
// ordinal is for: the frame alone would reach a run's FIRST pre-act row
// whichever row the flag showed, so a `4 → 3` flag on the second of two
// coincident rows would replace the first (`100|1, 100|4` against
// `100|1, 100|3` reverting to `100|4, 100|3` — the visible gain unchanged and
// an untouched row rewritten) and reverting an added `3` beside a common `1`
// would delete the `1`. The one apply
// body, apply_history_revert_column above, resolves every subject against the
// PRE-ACT store and states the order that keeps the identities valid.
//
// A WRITE THAT CHANGES NOTHING IS NOT A CHANGE: `changed` is the proposed
// column's canonical text against the pre-act's through the column's ONE
// serializer — "the state differed", never "a store call happened". A subject
// whose every flag names a change the live state already carries — reachable
// in the ITERATIVE reading, whose delta is between two commits and blind to
// the live store — comes out byte-identical and installs nothing, pushes no
// undo entry whose restore would do nothing and re-triggers no render; and an
// order-only change on a coincident run reads as the change it is — the
// sidecar text differs, which is the whole test here, whether or not any
// surface HEARS or SHOWS the difference (no column does: W, P and M all
// collapse a coincident run to a neutral value).
//
// THE COLUMN IS THE ACTIVE ONE BY CONSTRUCTION: the lane paints only the active
// column's half of a delta (rebuild_history_diff_flags), so every ordinal in the
// subject names a flag of that column and the store to write is decided once,
// here, rather than per flag.
//
// THE THEN SIDE TRAVELS AS TEXT AND IS JUDGED BY THE FROZEN PARSER. A warp
// flag's then value is the sidecar's own payload token, verbatim, so this body
// RECONSTITUTES THE LINE — `[#]<frame>|<token>` — and hands it to
// parse_single_canonical_line, the loader's own per-line entry point. That is
// what keeps pass markers, label definitions, label references and typed scales
// working with no vocabulary of their own here: whatever the file could hold,
// the line holds, and the ONE grammar that reads it is the parser's — a
// comment included, since the token is rest-of-line. The phase reset
// column needs no such trip: frame and the disable bit ARE its line, and both
// travel typed on the flag.
void GuiInputHandler::run_history_revert() {
    if (!app.history_mode.active) return;

    // THE SUBJECT: the selected ordinals, else the focused one alone. Ordinals
    // out of the list's range are dropped — the list is paint-cache output and
    // a mode edge empties it, so "nothing there" is the standing cold answer
    // every reader of it takes.
    const std::vector<HistoryDiffFlag>& flags = app.history_mode.flags;
    const int n = static_cast<int>(flags.size());
    std::vector<int> subject;
    if (!app.history_mode.selection.empty()) {
        for (int idx : app.history_mode.selection) {
            if (idx >= 0 && idx < n) subject.push_back(idx);
        }
    } else if (app.history_mode.focus >= 0 && app.history_mode.focus < n) {
        subject.push_back(app.history_mode.focus);
    }
    if (subject.empty()) return;

    // THE COLUMN, hoisted above the wall guard below because both read it:
    // the active one by construction (the lane paints only that half of a
    // delta), so the store is chosen once for the whole act. BOTH COLUMNS
    // REVERT.
    const bool phase = (app.active_markers_view == 'P');

    // THE PAST-EOF WALL, ahead of everything (2026-08-29): the flags' THEN
    // side is a commit's sidecar text, authored against whatever audio stood
    // at that checkpoint, so a removed flag can carry a frame past this
    // session's `total - 1` exactly as a whole checkpoint load can. THE ACT
    // REFUSES WHOLE rather than skipping the offender: a revert applies a
    // delta, and a partially applied one leaves a state the user did not ask
    // for and cannot name. THE FRAME IS THE ITEM'S ONE — the phase arm
    // copies f.time_frame into the fresh marker and the warp arm re-spells it with
    // format_authored_frame, so the parsed line lands on exactly this value —
    // which is what lets the check run before the loop parses anything.
    // The refusal is a notification card beside its stderr line
    // (2026-08-29). It sits ABOVE the
    // stop below because a refusal is not the act; in this mode the stop is a
    // formality either way (its own comment says why).
    {
        std::vector<GuiWarpMarker>       restored_warp;
        std::vector<GuiPhaseResetMarker> restored_phase;
        for (int idx : subject) {
            const HistoryDiffFlag& f = flags[static_cast<std::size_t>(idx)];
            if (!f.removed) continue;   // an added flag DELETES; it lands none
            if (phase) {
                GuiPhaseResetMarker nm;
                nm.time_frame = f.time_frame;
                restored_phase.push_back(nm);
            } else {
                GuiWarpMarker nm;
                nm.time_frame = f.time_frame;
                restored_warp.push_back(nm);
            }
        }
        if (auto defect = in_place_load_wall_defect(
                restored_warp, restored_phase)) {
            // AN APPENDED REASON IS LOWERCASE (the rule and its one owner
            // lowercase_initial are at notifications.h): the wall defect is a
            // sentence at its frozen producer because two consumers use it
            // WHOLE, and this seam is one of the four that append it.
            const std::string reason = lowercase_initial(*defect);
            std::fprintf(stderr,
                "warptempo_gui: Revert Selection refused: %s\n",
                reason.c_str());
            notifications.notify(AppState::NotificationClass::Normal,
                                 "Revert Selection refused: " + reason);
            return;
        }
    }

    // ONE SNAPSHOT FOR THE WHOLE ACT, taken before the first write — the shape
    // every multi-marker single-store mutation in the product takes (the two
    // delete-selected bodies, the two status toggles). The undo push is at the
    // tail, after the last write, so a subject that changed nothing leaves no
    // entry behind.
    std::vector<GuiWarpMarker>       warp_pre =
        phase ? std::vector<GuiWarpMarker>{} : app.warpmarkers.markers();
    std::vector<GuiPhaseResetMarker> phase_pre =
        phase ? app.phaseresetmarkers.markers()
              : std::vector<GuiPhaseResetMarker>{};

    // THE PLAYHEAD'S OWN MUSICAL INSTANT, in SOURCE frames and read while the
    // OLD map still stands — the subject of the target-view re-land at the
    // tail (architect 2026-09-02; the landing's instant,
    // Undo::land_load_in_place). A WARP revert removes and re-inserts warp
    // markers wholesale, which re-warps the target domain under a resting
    // cursor; the act clears the selection below, so it keeps no focus whose
    // image could be the subject and the cursor's own instant is what has to
    // survive where the landing then lands the playhead on no marker (the act
    // only deleted). Read unconditionally — the inverse is the identity in
    // source
    // view and two compares there — and used only on the warp arm below.
    // WHERE THE VIEW'S FOCUSED ITEM IS ONE THIS ACT RESTORES AND THE PLAYHEAD
    // STANDS ON IT, THE INSTANT IS THAT ITEM'S OWN FRAME (architect
    // 2026-12-17, the coincidence selecting the restored marker): a
    // focused item of the subject with a then side the act puts back (a
    // removed or a changed item; HistoryDiffFlag::removed), the playhead on
    // its landing by the view's one exact test (history_diff_flag_on_playhead,
    // app_state.h, under the old map as the inverse is). The inverse of a
    // landing is rounded twice, once each way through two different maps, and
    // can seat the cursor a target frame beside the restored marker's own
    // landing (a 4.00 segment landing source 1003 at 250.75, so 251; 251
    // inverses to 1004, which the restored map lands at 251.75, so 252, while
    // the restored marker at 1003 lands at 251); the item's frame IS the
    // restored marker's, so the re-land below lands the cursor through the
    // same forward map and clamp the coincidence scan compares
    // (coincident_marker_at) and the scan finds it. Every other case keeps
    // the inverse.
    const int64_t playhead_source_frame = [&]() -> int64_t {
        const int focus = app.history_mode.focus;
        if (focus >= 0 && focus < n &&
            std::find(subject.begin(), subject.end(), focus) != subject.end()) {
            const HistoryDiffFlag& f = flags[static_cast<std::size_t>(focus)];
            if (f.removed && history_diff_flag_on_playhead(app, audio, f))
                return f.time_frame;
        }
        return active_domain_to_source_frame(app, audio,
                                             app.playhead_cursor_sample);
    }();

    // THE PROPOSED STORE, BUILT WHOLE BEFORE ANYTHING IS INSTALLED (2026-09-06).
    // The apply below writes THESE copies and the live stores are untouched
    // until the install at the tail, which is what lets `changed` judge the
    // finished state against the pre-act's with nothing to undo — and what
    // lets every flag resolve against the PRE-ACT rows
    // (apply_history_revert_column). Both columns are copied
    // and the act writes exactly one; the other copy is a vector's worth
    // of allocation on a keypress and is discarded.
    GuiWarpMarkers       proposed_warp  = app.warpmarkers;
    GuiPhaseResetMarkers proposed_phase = app.phaseresetmarkers;

    // THE APPLY, one body for the two columns (apply_history_revert_column
    // above owns the identity and the order); each arm supplies only how its
    // then line becomes a marker.
    if (phase) {
        // The phase reset column needs no trip through a parser: frame and
        // the disable bit ARE its line, and both travel typed on the flag.
        apply_history_revert_column(
            proposed_phase, flags, subject,
            [](const HistoryDiffFlag& f) -> std::optional<GuiPhaseResetMarker> {
                GuiPhaseResetMarker nm;
                nm.time_frame = f.time_frame;
                nm.disabled   = f.then_disabled;
                return nm;
            });
    } else {
        apply_history_revert_column(
            proposed_warp, flags, subject,
            [](const HistoryDiffFlag& f) -> std::optional<GuiWarpMarker> {
                // The sidecar line this flag's then side came off, rebuilt:
                // the disable prefix, the canonical frame spelling
                // (format_authored_frame, the one serializer), the '|' and the
                // verbatim payload token — `then_text`, the bare token the
                // label (`then_label`, its `#` already composed) is built
                // beside and never this line's source, which is rest-of-line —
                // so the rebuilt line is the sidecar's line byte for byte.
                std::string line;
                if (f.then_disabled) line += '#';
                line += format_authored_frame(f.time_frame);
                line += '|';
                line += f.then_text;
                auto parsed =
                    warpmarkers_internal::parse_single_canonical_line(line);
                if (!parsed) {
                    // UNREACHABLE BY CONSTRUCTION and stated loudly rather
                    // than recovered from: every walk member is strict-load
                    // clean, so the token was sliced out of a line this very
                    // parser accepted and the frame re-spells canonically.
                    // One line, then on to the next flag — there is nothing
                    // to repair and nothing partial to undo.
                    std::fprintf(stderr,
                        "warptempo_gui: Revert Selection skipped a warp line "
                        "the parser refused: '%s'\n", line.c_str());
                    return std::nullopt;
                }
                // A FRESH GuiWarpMarker, not a patch of any occupant: the
                // then side is a different marker, so it arrives with the
                // session-only iteration and bpm scratch at its defaults
                // exactly as a load would deliver it.
                GuiWarpMarker nm;
                static_cast<WarpMarker&>(nm) = *parsed;
                return nm;
            });
    }

    // `changed` IS "THE STATE DIFFERED": the proposed column's canonical text
    // against the pre-act's through the column's ONE serializer — the line
    // vocabulary the delta itself is computed in (history_diff.h) — which
    // reads exactly the serialized fields, order included, and ignores the
    // session-only scratch. A subject that found the live state already
    // carrying its then side comes out byte-identical, and the four effects
    // below stay off.
    const bool changed =
        phase ? format_phaseresetmarkers_text(proposed_phase.markers()) !=
                    format_phaseresetmarkers_text(phase_pre)
              : format_warpmarkers_text(proposed_warp.markers()) !=
                    format_warpmarkers_text(warp_pre);

    // THE MODE'S OWN STOP-UP-FRONT REGIME, unconditional and ahead of the
    // INSTALL — the shape its Tab cycle, its Home/End and its `c` all take, and
    // the load-in-place's reason besides (a store rewrite under a live
    // audition). It sits BELOW the wall refusal above because a refusal is not
    // the act, and below the loop because the loop writes only the proposed
    // copies; nothing live has moved yet. NO LABEL CHECK STANDS HERE
    // (2026-10-29): two definitions of one label load (the loader asks no
    // label uniqueness), so the act can build no unloadable store and is
    // fully manual, always forcing — an ambiguous label it
    // re-creates renders struck like any other the user authors. NOT gated on anything this act finds:
    // the stop is refusal-gated at its own owner, and in this mode it is a
    // formality either way — the entry owner stops a session that was running
    // before `h` and nothing in the view can start one
    // (open_history_mode_fresh; bare Space is consumed and no scrub act exists
    // here). The doc says exactly this rather than folding the stop into the
    // "only when something changed" claim below, which covers the four effects
    // that do wait on a change.
    playback_lifecycle.stop_playback_if_playing();

    // THE SELECTION HAS BEEN SPENT (architect 2026-09-17): the act's subject
    // IS the mode's multi-selection,
    // so a revert is exactly the "I have already acted" the class is named for,
    // and the ADD TO SELECTION lamp goes out. THE REASON IS WHERE THE PRESS
    // LEAVES THE USER: the act closes the view and returns him to the LIVE
    // lane, where a lamp still lit would make his next plain flag click ADD to
    // a selection instead of replacing it — the surprise this rule exists to
    // prevent. THE PLACEMENT IS THE CLASS'S OWN (selection_consumed,
    // app_state.h): past every refusal — the past-EOF wall returns above
    // this line, and a refused act consumes nothing — and AHEAD of the changed-path test below, because a
    // revert whose subject found the live state already carrying its then side
    // was still an act the user performed. It is owed no damage: the lamp
    // follows through the KEYS section's publish, and close_history_mode below
    // invalidates the window whole in any case.
    selection_consumed(app);

    // THE FOUR EFFECTS THAT WAIT ON A CHANGE, the install among them, and
    // `changed` is "the state DIFFERED", not "a store call happened": a subject
    // whose every member found the live state already carrying its then side
    // leaves no undo entry, no dirty bit and no re-render behind, exactly as one
    // that found nothing at all does — and no store bump either, the proposed
    // copy being discarded unread. (The stop above is the one effect that does
    // not wait — its own comment says why.)
    //
    // THE VIEW CLOSES EITHER WAY, AND WHERE NOTHING CHANGED THAT IS THE WHOLE
    // ACT — a subject of added flags with no live markers under them, the
    // always-force rule's own quiet case. The act ran and answered; leaving
    // the view standing would say it had not. The exit moves the lane, the
    // view's items collapsing as the live flags expand, and the act's end
    // seats the marker on the playhead (close_history_mode, the rule).
    if (!changed) {
        close_history_mode(/*lane_moves=*/true);
        return;
    }

    // A REVERT THAT CHANGES THE STORE TAKES THE HISTORY VIEW'S LOAD IN
    // PLACE'S ORDER AND ITS LANDING (architect 2026-12-30: "a held, undo,
    // redo, reverse selection, and load in place, these are all the same
    // concept. And a single undo, for that matter. They should all take the
    // same behavior"): THE VIEW CLOSES FIRST, asking no lane motion, its lane
    // captured ahead of the close (capture_flag_lane); then the store's
    // write, the one undo entry and THE LANDING AS A REDO OF THAT ENTRY
    // (Undo::land_load_in_place); and the lane's motion asked last, the
    // view's items collapsing as the reverted flags expand
    // (apply_recipe_in_place's own sequence, whose reasons are there). The
    // close runs on the first line past the last refusal and the proposed
    // store is built: `flags` and `subject` name the view's list, which the
    // close empties, and nothing below reads them.
    const std::shared_ptr<FlagLaneInk> lane_outgoing = capture_flag_lane(app);
    close_history_mode(/*lane_moves=*/false);

    // THE CORNERS SEAT, EVERY FLAG RECORD LANDS AND A SLIDE IN FLIGHT LANDS,
    // as at a load (apply_recipe_in_place): the reverted flags come onto the
    // lane in their state, and the restore's pairing is not asked, the live
    // lane never having been on the glass under the view.
    app.flag_corners.seat_all();
    app.flag_widths.land_all();
    land_canvas_slide(viewport);
    // THE PICTURE BEFORE THE WRITE (Undo::read_restore_head), with the view
    // down and ahead of the store's write, as the load reads it. ITS INSTANT
    // IS THE ONE READ ABOVE (2026-12-17): the playhead's own, or the restored
    // item's frame where the playhead stood on it.
    Undo::RestoreHead head = undo.read_restore_head();
    head.instant = playhead_source_frame;

    // THE INSTALL, the act's one live write: the proposed column moves into
    // the store whole. THE ORDER IS ASCENDING BY CONSTRUCTION — the apply
    // body erased rows and seated restores INSIDE their frame's run
    // (apply_history_revert_column) — so the store's resting invariant
    // needs no reorder pass here. markers_mut() is what
    // bumps the generation, which is what the map memo and the flag cache
    // read.
    if (phase) {
        app.phaseresetmarkers.markers_mut() =
            std::move(proposed_phase.markers_mut());
    } else {
        app.warpmarkers.markers_mut() =
            std::move(proposed_warp.markers_mut());
    }
    // THE LIVE SELECTION GOES, the wholesale-store-change convention (the
    // load-in-place's own line, and the deletes'): it is a set of STORE
    // indices, and this act inserts and removes under them. The landing
    // below selects what the act changed.
    selection.clear_selection();
    if (phase) undo.push_undo_phase_reset(std::move(phase_pre));
    else       undo.push_undo_warp(std::move(warp_pre));
    undo.recompute_dirty();

    // THE SELECTION, THE PLAYHEAD AND THE CAMERA ARE A REDO'S OF THIS ACT'S
    // OWN ENTRY (Undo::land_load_in_place, the rule there and at
    // Undo::restore_visual_tail): the live markers the act put back or
    // rewrote are selected, the playhead landed on the earliest, and the
    // camera shows them with the places the act emptied — a marker it
    // deleted cannot be selected, so its place is shown; where it only
    // deleted, the camera shows those places and the act's end selects the
    // marker standing on the playhead (settle_selection_on_playhead,
    // architect 2026-12-17). THE PLAYHEAD'S INSTANT FIRST, under a standing
    // target view, ON THE WARP ARM ALONE: the warp arm has just rewritten
    // the map the cursor's NUMBER was expressed in, and keeping that number
    // would move the cursor in the music — a TRANSLATION, not a movement
    // (the restore's map-change re-land, Undo::reland_playhead_on). THE
    // PHASE ARM IS CARVED OUT BY THE MAP: phase resets are no warp-map
    // input, so a phase revert moves no image and the cursor's number still
    // names the same instant; a re-land there would only pay the inverse's
    // rounding for nothing. The exit of the view is a switch of picture, so
    // a camera this landing moves stands at once (canvas_scroll.h's THE
    // PICTURE IS THE SAME).
    undo.land_load_in_place(head, /*reland_instant=*/!phase);
    // THE LANE'S MOTION, asked after every write above and ahead of the
    // kick, whose rebuild lays the reverted flags at the motion's first
    // share (ask_flag_lane, app_state.h).
    ask_flag_lane(app, lane_outgoing);
    viewport.kick_waveform_sync();
    viewport.invalidate_waveform_area();
    target_render.trigger();
}

// Any text editor consuming printable keys — the settings prompt, the
// top-strip flag editor in ANY of its
// kinds (the FlagPayload editor takes typed letters too); the
// Kinds are listed at text_editor::Kind.
bool GuiInputHandler::any_text_editor_active() const {
    // Every kind's one membership, AppState::text_editor_session (the
    // settings editor and the top-strip editor in every kind).
    return app.text_editor_session() != 0;
}

// A keyboard-taking modal stands — the one predicate (its readers and the
// ruling at the declaration, input_handler.h). It is EXACTLY
// any_text_editor_active, and that identity is structural rather than
// coincidental: an editor that swallows printable letters MUST own the
// keyboard, or typing `c` into a flag would recentre the camera — and owns
// the pointer too (2026-10-25). So this delegates instead of restating
// the membership — one expression, two names, and the two concepts can only
// ever be the same set.
bool GuiInputHandler::keyboard_modal_editor_active() const {
    return any_text_editor_active();
}

// The KEYBOARD-MODAL editor key gate, the sibling of read_only_key_blocked's
// allowlist shape. True when key+mods is not on the allowlist and should be
// dropped. It serves EVERY editor kind (text_editor::Kind is the list) — the
// settings prompt (with the trim preset's name and the BPM form's field on
// the same buffer), the ITERATION BOUND editor (2026-09-05)
// and (architect 2026-07-28) the
// top-strip flag editor, which this ruling brought
// under the same contract. While one is open the user can
// reach the editor itself, bare Esc (exit) and Enter (commit) — nothing
// else, NO HATCH (2026-10-25): Ctrl+S, Space-as-playback, zoom,
// mode toggles, tab switches, undo/redo, the marker / trim chords, and the
// Ctrl+Alt render chords all drop here. "The editor
// itself" CONSUMES the one editor-key owner:
// text_editor::classify_key — the gate admits exactly the non-NotEditorKey
// set (architect 2026-10-30): BARE Escape / Enter (the editor's cancel and
// commit; the chrome's field owns the typing, 2026-11-29). NO admitted key
// carries a modifier.
// The strict-modifier rule therefore holds by ONE route: a press wearing a
// modifier its arm does not bind (Ctrl+Enter, Ctrl+Shift+V, Ctrl+BackSpace —
// none has a producer) is NotEditorKey like any
// other unbound chord and drops right here, so it cannot cancel, commit,
// paste or erase. Admitted keys flow into the editor routing unchanged; no
// chord outside the editor's keys reaches the editors' routes at all.
bool GuiInputHandler::modal_editor_key_blocked(GuiKey key,
                                               GuiInputState mods) {
    // NO HATCH (architect 2026-10-25: "we can even block Ctrl+Q — we are
    // letting the window manager handle everything now … block all gestures
    // except the one escape, or anything that closes the modal"): the
    // editor's own keys, Esc and Enter, are the whole admitted set; every
    // other chord is consumed, silently (on_key's gate). The platform's
    // close — Back — is the quit road under every modal
    // (GuiPrompt::request_close).
    return text_editor::classify_key(key, mods) ==
           text_editor::KeyClass::NotEditorKey;
}

// THE RENDER'S ONE CANCEL, as a callable body (architect 2026-12-08: "Every
// render goes to the progress page."): the progress page's Cancel
// (cancel_batch_progress) is its one caller, and no key wears a cancel. The
// page stands over a running commanded render or over a parked command
// waiting out the killed preview's drain, and in both the worker is busy:
// a commanded run sets queue_running in the call that dispatches it onto
// the idle worker and clears it in finalize_render_run, inside the
// completion callback that finds the worker idle, and a park is made on a
// busy worker and dispatched in the preview's own completion callback.
// Requesting cancellation has two effects:
//   1. async_renderer.request_cancel() sets the worker's cancel flag,
//      which do_render passes through to the engine.
//   2. app.queue_cancel_requested = true so that on_batch_entry_complete
//      finalizes the batch instead of dispatching the next entry, and a
//      single render's completion takes the cancelled terminal.
// Both are needed: (1) interrupts the current render mid-stream;
// (2) stops the batch state machine from advancing after the
// cancelled render's on_done fires, and holds the cancel for a render
// that has passed its last cancellation read and completes with Success
// (the rule at AppState::BatchProgress's head).
// Cancel also disarms both parked slots that the worker-idle pump would
// otherwise start: the parked archival command (app.pending_archival)
// and the parked target preview (GuiTargetRender::pending_, cleared via
// cancel_in_flight_update).
void GuiInputHandler::cancel_archival_session() {
    async_renderer.request_cancel();
    app.queue_cancel_requested = true;
    // Cancel means stop rendering: a parked archival command (a dispatch
    // that killed the preview and is waiting out its drain) AND a parked
    // target preview are both disarmed, or the worker-idle pump
    // (maybe_dispatch_pending) would start a render the moment the cancel
    // lands. The preview slot is cleared through cancel_in_flight_update,
    // which also covers the updating... progress text and the case where
    // the busy render is the preview's own.
    // A PARKED BATCH DROPPED HERE TAKES ITS FOLDER WITH IT (architect
    // 2026-12-15: "deleting a file that leaves an empty folder should be the
    // main check"): a sweep or Render All makes its folder at the press and
    // then parks (run_iteration_sweep_render, render_bpm_sweep,
    // trim_presets_render), so a batch disarmed before it ran leaves that
    // folder with nothing in it; it goes now, through the one test and the
    // one bounded removal (remove_batch_folder_if_unlisted, renders_dir.h,
    // whose comment lists every seat), stderr alone. THIS IS THE ONE ROAD
    // THAT DROPS A PARKED BATCH (the pump's take of a batch always starts it,
    // dispatch_pending_archival_command; no render command arrives under the
    // page to replace it; a process that ends with one parked leaves the
    // folder to the project open's sweep). A parked single carries no folder:
    // its cell binds at the pump, or it is the final render, which publishes
    // into the archive; the pump's take can also drop a parked miscellaneous
    // or trim preset single, when its late-bound folder cannot be made
    // (dispatch_pending_archival_command), and that drop leaves no folder.
    const AppState::PendingArchivalCommand& parked = app.pending_archival;
    if (parked.armed && !parked.single && !parked.reqs.empty() &&
        !parked.reqs.front().batch_folder.empty()) {
        remove_batch_folder_if_unlisted(
            project_batch_root(app.source_audio_path),
            std::filesystem::path(parked.reqs.front().batch_folder),
            "render-batch");
    }
    app.pending_archival = {};
    target_render.cancel_in_flight_update();
}

// THE ITERATION SWEEP — the Cartesian product of the per-marker iter ranges
// authored in grid iterations, ON THE COLUMN THE LAMP WAS LIT IN AND ON THAT
// ONE ALONE (architect 2026-09-10: "the iterations land wherever I'm
// looking"). That column is simply the LIVE one: the W/P switch is one of the
// acts the iteration lock refuses, so it cannot have moved since the press
// that lit the lamp.
// Output lands in `<source parent>/tmp/<N>_grid/` (kGridBatchTag,
// renders_dir.h's THE BATCH FOLDERS' TOKENS), one cell per product
// point; each cell renders one `.wav`.
//
// THE BASENAME IS `<seq>_<csv>`, one CSV because there is one column: a warp
// sweep reads `03_+1.50,-0.50` and a phase sweep `03_+2,-3`. The CSV holds the lit column's swept deltas in
// timeline order through that
// column's ONE composer — format_signed_delta_cents for the warp bounds and
// format_signed_hops for the phase ones — so THE ABSENT DECIMALS ARE WHAT TELL
// THE COLUMNS APART in a file name, which is what the name is for ("the tmp/
// file names are what I remember"). Nothing anywhere parses a basename.
// Markers with no range authored are excluded from the CSV and contribute
// one fixed value to the product (a warp marker its authored tempo_cents, a
// phase reset its authored frame). Per-cell progress and cancellation are
// handled by the batch runner (start_render_batch and the ActiveBatch
// lifecycle).
//
// ONE CALLER, the Render key's tap with the mode lit (handle_render_dispatch_keys'
// table; architect 2026-08-02: with the mode on that press IS the sweep). The
// caller has
// already established both of this body's outer facts — a non-empty
// source_audio_path and iteration mode ON — so they are not re-tested here; the
// refusals below (no brackets authored, the inverted-bracket breach, the cell
// cap) are the SWEEP'S OWN and are stated where they fire. THE WALLS ARE NOT
// AMONG THEM: a bracket is authored inside its column's window and the lock
// freezes everything that window is made of while the lamp stands, so there is
// no wall to re-verify here (a cell where two resets cross or meet is legal —
// the per-cell sort below is what carries it).
void GuiInputHandler::run_iteration_sweep_render() {
    // Dispatch validates nothing: the render worker's own resolve->build
    // chain is the tripwire surface (marker arrangements normalize to
    // tempo 1.00, trim never refuses). The per-cell tempo_cents mutations
    // below need no validation either — they are in-bracket by
    // construction, the bracket riding its base (the retroactive
    // clamp, warpmarkers.h), so nothing here leans on the async stderr
    // backstop.

    // Snapshot markers in timeline order (the GuiWarpMarkers store is
    // sorted by time_frame, with coincident frames legal). For each AXIS —
    // one owning, enabled marker, or a whole TIE of them — build its per-cell
    // delta list in integer cents: a single 0 when no iter range is authored,
    // otherwise the cents enumeration from iter_start_cents to iter_end_cents
    // inclusive. Deltas and tempos share the one integer-cents domain, so the
    // per-cell base + delta below is plain integer addition — no conversion
    // anywhere.
    const std::vector<GuiWarpMarker> base_warp_markers =
        app.warpmarkers.markers();
    // Snapshot phase resets once too: every cell starts from this same
    // configuration, and a SWEPT reset's time_frame is the only thing a cell
    // moves in it.
    const std::vector<GuiPhaseResetMarker> base_phase_resets =
        app.phaseresetmarkers.markers();
    // THE INVERTED-BRACKET BREACH, ONE COMPOSER FOR BOTH COLUMNS (architect
    // 2026-08-30). The
    // editors enforce start <= end and both brackets are session-only, so
    // start > end is an internal breach — refuse the dispatch loudly and
    // enqueue nothing, repairing no iter state (the state is evidence; the
    // bracket lifecycle owns wiping). The stderr line keeps the COLUMN and the
    // index, which is the evidence; the card says the fact, which is the
    // answer to the press, and names no index because the sweep's whole
    // dispatch refused rather than one cell of it. Pre-mutation on both arms:
    // nothing above has touched app state or the queue. A breach-only check,
    // loud here because the engine cannot see it: an inverted bracket
    // enumerates no cells, a silently wrong cell set over valid maps.
    const auto refuse_inverted_bracket = [&](const char* column, int index) {
        std::fprintf(stderr,
            "warptempo_gui: render-iterations refused: %s %d "
            "iter bracket start exceeds end\n", column, index);
        notifications.notify(
            AppState::NotificationClass::Normal,
            "A marker's iteration bracket runs backwards");
    };
    // THE LIT COLUMN, and it selects WHICH OF THE TWO WALKS BELOW RUNS
    // (architect 2026-09-10). Exactly one dimension family is built: the other
    // store contributes no axis, no CSV part and no per-cell write, and its
    // vectors stay empty for the loops below to walk zero times.
    const bool phase_column = iteration_column_lit(app, 'P');

    // AN AXIS IS A TIE, AND A TIE MAY HOLD SEVERAL MARKERS (architect
    // 2026-09-19), so each axis carries a LIST of store indices rather than
    // one: the tie's members in store order, the LEADER FIRST, straight out of
    // the tie's own walk (for_each_iter_tie_member, warpmarkers.h), which
    // yields the marker alone where no tie stands. One cell of the grid
    // chooses ONE value per axis and applies it to every index on that axis.
    //
    // THE AXES STAND IN STORE ORDER OF THEIR LEADERS, because the walks below
    // visit the store in order and fold an axis only at a leader. That is what
    // puts a tie's CSV entry at its FIRST member's position in the basename,
    // with no sort and no second rule.
    std::vector<std::vector<int>>     eligible_indices;
    std::vector<std::vector<int64_t>> per_marker_delta_cents;
    std::vector<bool>                 is_swept;
    std::vector<std::vector<int>>     phase_eligible_indices;
    // ONE FRAME LIST PER MEMBER PER AXIS — `per_phase_cell_frames[k][mp][c]`
    // is the frame the axis's c-th hop puts the k-th axis's mp-th member on. A
    // hop is a COUNT OF LATTICE STEPS, not a frame delta, so every member
    // takes its own displacement for the axis's chosen count rather than the
    // leader's.
    std::vector<std::vector<std::vector<int64_t>>> per_phase_cell_frames;
    std::vector<std::vector<int>>     per_phase_hops;
    std::vector<bool>                 phase_is_swept;

    // The unlit column's walk runs zero times: its bound is zero.
    const int warp_axis_n =
        phase_column ? 0 : static_cast<int>(base_warp_markers.size());
    const int phase_axis_n =
        phase_column ? static_cast<int>(base_phase_resets.size()) : 0;

    for (int i = 0; i < warp_axis_n; ++i) {
        const GuiWarpMarker& m = base_warp_markers[i];
        // A DISABLED OWNER IS INVISIBLE TO THE SWEEP (architect 2026-09-02,
        // the `m` sweep's rule): the eligibility carries the effective
        // disabled verdict, so a disabled owner neither multiplies the product
        // nor names a cell, and it
        // keeps its authored tempo in every cell (render-filtered
        // either way). IT CARRIES NO BRACKET EITHER, and by construction: no
        // disable road is admitted while a bracket can stand — Ctrl+D is one
        // of the acts the iteration lock refuses — and the mode's own wipe
        // clears every bracket before ordinary disablement is reachable
        // again.
        if (!iter_popup_eligible_marker(base_warp_markers, i)) continue;
        // A TIE IS ONE AXIS and the LEADER folds it: a follower carries no
        // bracket of its own and its delta arrives through the axis its leader
        // built, so it names no axis here. The plan's own walk skips it on the
        // same predicate, which is what keeps the two counts one product.
        if (marker_is_tie_follower(base_warp_markers, i)) continue;
        std::vector<int> axis_members;
        for_each_iter_tie_member(base_warp_markers, i,
                                 [&](int j) { axis_members.push_back(j); });
        eligible_indices.push_back(std::move(axis_members));
        const bool swept =
            m.iter_start_cents.has_value() && m.iter_end_cents.has_value();
        is_swept.push_back(swept);
        std::vector<int64_t> delta_cents;
        if (swept) {
            const int64_t start_cents = *m.iter_start_cents;
            const int64_t end_cents   = *m.iter_end_cents;
            // The editor commit enforces start <= end and the bracket is
            // session-only (wiped on mode exit), so an inverted bracket
            // here is an internal breach — refuse the dispatch loudly and
            // enqueue nothing, repairing no iter state (the state is
            // evidence; the bracket lifecycle owns wiping). Pre-mutation:
            // nothing above has touched app state or the queue.
            if (start_cents > end_cents) {
                refuse_inverted_bracket("warp marker", i);
                return;
            }
            for (int64_t c = start_cents; c <= end_cents; ++c) {
                delta_cents.push_back(c);
            }
        } else {
            delta_cents.push_back(0);
        }
        per_marker_delta_cents.push_back(std::move(delta_cents));
    }

    // THE PHASE DIMENSIONS, the same walk in the hop domain. A
    // swept reset's per-cell list is the integers lo..hi inclusive; the
    // AUTHORED FRAME each of them names is resolved HERE, ONCE per reset per
    // hop, under the LIVE warp map — the same map every cell of this sweep
    // renders under, the warp store being untouched by a phase sweep, and the
    // same one the overlay band shows and the walls were checked against. The
    // frames below are read out of these lists.
    // A COPY, not the cache's reference: the plan below asks the hop window,
    // which goes back through the same accessor, and a rebuild there would
    // leave a held reference dangling. The map is tens of segments and this is
    // a one-shot dispatch — and it is not built at all under a warp stamp,
    // where nothing reads it.
    const std::vector<WarpFrameMapSegment> sweep_map =
        phase_column ? live_warp_frame_map(app, audio)
                     : std::vector<WarpFrameMapSegment>{};
    for (int i = 0; i < phase_axis_n; ++i) {
        // A DISABLED RESET IS INVISIBLE TO THE ACT, the warp arm's rule on
        // this column: it neither multiplies the product nor names a cell, and
        // it carries no bracket, disablement and a standing bracket being
        // mutually unreachable (the warp arm above carries the whole reason).
        if (!phase_reset_iter_eligible_marker(base_phase_resets, i)) continue;
        // A TIE IS ONE AXIS, the warp arm's rule and its one walk: the leader
        // folds the axis and the followers ride it.
        if (marker_is_tie_follower(base_phase_resets, i)) continue;
        std::vector<int> axis_members;
        for_each_iter_tie_member(base_phase_resets, i,
                                 [&](int j) { axis_members.push_back(j); });
        const GuiPhaseResetMarker& p = base_phase_resets[i];
        const bool swept =
            p.iter_start_hops.has_value() && p.iter_end_hops.has_value();
        phase_is_swept.push_back(swept);
        std::vector<int> hops;
        if (swept) {
            const int lo = *p.iter_start_hops;
            const int hi = *p.iter_end_hops;
            if (lo > hi) {
                refuse_inverted_bracket("phase reset", i);
                return;
            }
            for (int k = lo; k <= hi; ++k) hops.push_back(k);
        } else {
            hops.push_back(0);
        }
        // EACH MEMBER TAKES ITS OWN DISPLACEMENT FOR THE AXIS'S HOP COUNT: a
        // hop is a step of the analysis lattice, so the frame two hops later
        // is a different distance for each reset. The unswept axis keeps its
        // members' resting frames verbatim — that cell IS the piece at rest,
        // and the lattice body is not asked where nothing moves.
        std::vector<std::vector<int64_t>> member_frames;
        member_frames.reserve(axis_members.size());
        for (int mi : axis_members) {
            const GuiPhaseResetMarker& member = base_phase_resets[mi];
            std::vector<int64_t> frames;
            frames.reserve(hops.size());
            if (swept) {
                for (int k : hops)
                    frames.push_back(phase_reset_hop_step_frame(
                        member.time_frame, k, sweep_map));
            } else {
                frames.push_back(member.time_frame);
            }
            member_frames.push_back(std::move(frames));
        }
        phase_eligible_indices.push_back(std::move(axis_members));
        per_phase_hops.push_back(std::move(hops));
        per_phase_cell_frames.push_back(std::move(member_frames));
    }

    // THE VERDICT IS ONE OWNER'S (architect 2026-09-02). All three refusals
    // below are decided by iteration_sweep_plan (app_state.h), this dispatch
    // its one reader, and EACH IS ANSWERED BY ITS CARD AT THE TAP: the
    // Render key stays lit over a refused sweep under the twin rule, its
    // hold rendering the final render in every state (architect 2026-12-08;
    // redesign_button_enabled's Render arm), so the card below is the whole
    // answer to the tap. Nothing is counted twice:
    // the owner walks the same store through the same eligibility predicate
    // this body does, and no hand-rolled product survives here — the LIT
    // COLUMN'S store in both cases, the owner and this body forking on the one
    // stamp. THE BREACH ABOVE IS NOT ITS
    // BUSINESS — the owner counts an inverted bracket as one swept cell, and
    // the loud refusal is the dispatch's alone, raised above before the plan
    // is asked.
    const IterationSweepPlan plan = iteration_sweep_plan(app);
    if (plan.refusal == IterationSweepRefusal::NoBracketAuthored) {
        // AND IT SAYS SO (architect 2026-08-30): with iteration mode on,
        // the Render key's tap IS the sweep (handle_render_dispatch_keys'
        // table), so a chord that renders nothing at all
        // must not look like a chord that rendered silently. THE CARD IS THE
        // WHOLE ANSWER (2026-09-12): a hover name states no reason, and the
        // key stays lit for its hold (the twin rule), so this card is the
        // tap's.
        std::fprintf(stderr,
            "warptempo_gui: render-iterations: No iter ranges "
            "authored; nothing to render\n");
        notifications.notify(AppState::NotificationClass::Normal,
                             kIterSweepNoBracketCard);
        return;
    }
    if (plan.refusal == IterationSweepRefusal::OverCellCap) {
        // Refuse before any allocation, batch-folder creation, request
        // materialization, or render kill/park. Iteration mode and the
        // brackets survive for correction — the wipe-and-exit tail below does
        // not run. The cap, the checked product and the lower-bound reading of
        // the count are the owner's (kMaxIterSweepCells, app_state.h).
        //
        // A NORMAL CARD (architect 2026-08-30): a refusal that answers an act
        // the user just gave is an EVENT, and events are cards
        // (notifications.h's split). Its subject is the command's own name,
        // which the Grid Iterations key's hover name owns (the name wears
        // Title Case and this card keeps sentence case).
        //
        // ONE CLAUSE, ONE NUMBER, NO PERIOD (architect 2026-09-01, the
        // capitalization sweep's sentence-shape rule — notifications.h's card
        // section): no instruction, the fix implied by the reason, the card
        // naming the brackets as what makes too many cells.
        notifications.notify(AppState::NotificationClass::Normal,
                             kIterSweepOverCapCard);
        return;
    }
    if (plan.refusal == IterationSweepRefusal::CellWouldNotLoad) {
        // A CELL WOULD SPELL A PAYLOAD THE LOADER REFUSES (2026-09-19). The
        // whole rule — why the judge is the parser and not a new wall on the
        // bound, and why two parses bound a whole bracket — is at the arm
        // (iteration_sweep_plan, app_state.h). Here, as at the cap above:
        // refuse before any allocation, batch folder, request or render kill,
        // so iteration mode and every bracket survive for correction.
        //
        // THE STDERR LINE NAMES THE CAUSE IN FULL because a terminal can carry
        // it; the card is the one clause (kIterSweepUnloadableCellCard,
        // app_state.h, which argues its wording), the tap's whole answer as
        // at the other two.
        std::fprintf(stderr,
            "warptempo_gui: render-iterations: a marker already carries the "
            "most tempo deviation terms a payload may spell, so the term a "
            "swept cell appends would spell one more than the loader accepts; "
            "nothing rendered\n");
        notifications.notify(AppState::NotificationClass::Normal,
                             kIterSweepUnloadableCellCard);
        return;
    }
    // NO ARM ASKS A PHASE RESET'S HOP BRACKET AGAINST ITS WALLS: while a
    // bracket stands the mode is lit, and while it is lit the ITERATION LOCK
    // holds the piece (2026-09-10), so those walls hold by construction. The
    // arm above is a different question: it asks the LOADER about a warp
    // payload's spelling, which no lock can hold by construction.

    // The delta lists built above and the owner's count are the same product
    // by construction — the same two stores, the same two eligibility walks,
    // THE SAME TIE SKIP (a follower names no axis on either road), the same
    // bracket arithmetic — and a zero-length list can only come from an
    // inverted bracket, which returned at the breach. So the count is taken
    // from the owner rather than re-accumulated, and it is at least one.
    const size_t total_cells = plan.cells;

    const std::filesystem::path queue_root =
        project_batch_root(app.source_audio_path);

    // Resolve the next batch index: max+1 over `<digits>_<anything>`
    // entries (the shared batch-folder scan).
    std::error_code ec;
    const int next_index =
        max_renders_batch_index(queue_root).max_index + 1;

    const std::filesystem::path batch_folder =
        queue_root /
        (std::to_string(next_index) + "_" + kGridBatchTag);
    // The batch folder is created BEFORE requests are built here, the
    // reverse of the bpm sweep (which creates AFTER building): the
    // iteration sweep's delta enumeration is total, so no cell can be
    // rejected and the build always yields requests. The bpm sweep's
    // cells can be bracket-rejected, so it creates after building, so a
    // build that yields no request makes no folder. REQUESTS BUILT ARE NOT
    // CELLS PUBLISHED: this folder stands with nothing listed while the
    // batch is parked behind a killed preview, and after a run whose every
    // cell failed or that was cancelled before one published; the terminals
    // take it (cancel_archival_session for the parked batch,
    // dispatch_next_batch_entry's for the run; remove_batch_folder_if_unlisted,
    // renders_dir.h).
    std::filesystem::create_directories(batch_folder, ec);
    if (ec) {
        // ONE COMPOSER FOR BOTH CLAUSES, shared with every other batch
        // folder a render can fail to create
        // (render_folder_creation_failure, renders_dir.h, whose comment lists
        // its callers — the basename rule is its own). The stderr line keeps the WHOLE path under this road's
        // tag, which is what a terminal is for; the card names the folder.
        const GuiFailure f = render_folder_creation_failure(
            "render-iterations", batch_folder, ec);
        std::fprintf(stderr, "warptempo_gui: %s\n", f.diagnostic.c_str());
        notifications.notify(AppState::NotificationClass::Normal, f.display);
        return;
    }

    // The verdict above bounds total_cells at kMaxIterSweepCells
    // (<= 1000), so this narrowing to int is exact — no truncation and
    // no negative wrap can reach the reserve/enumeration below.
    const int total = static_cast<int>(total_cells);
    int pad_width = 1;
    for (int n = total; n >= 10; n /= 10) ++pad_width;
    if (pad_width > 9) pad_width = 9;

    // Cartesian product enumeration over ONE DIMENSION FAMILY — the lit
    // column's (2026-09-10), in that store's timeline order. `indices[k]` holds
    // the current cell coordinate along the k-th swept axis and the rightmost
    // dimension increments fastest, so consecutive cells differ in the last
    // axis's own value first. AN AXIS IS A TIE (2026-09-19), so the product is
    // over TIES and not over markers — several tied markers spend one
    // dimension between them. `dim_sizes` is the flat list of axis lengths,
    // read straight out of whichever family was built above — the other one is
    // empty, so the sum is that family's own count.
    const size_t num_dims =
        per_marker_delta_cents.size() + per_phase_hops.size();
    std::vector<size_t> dim_sizes(num_dims, 0);
    for (size_t k = 0; k < num_dims; ++k) {
        dim_sizes[k] = phase_column ? per_phase_hops[k].size()
                                    : per_marker_delta_cents[k].size();
    }
    std::vector<size_t> indices(num_dims, 0);

    std::vector<RenderRequest> reqs;
    reqs.reserve(total);
    for (int cell = 0; cell < total; ++cell) {
        // ONE CSV, through the LIT COLUMN'S one composer: signed two-decimal
        // text straight from cents on the warp side (format_signed_delta_cents,
        // warpmarkers.h) or the signed integer hop on the phase side
        // (format_signed_hops) — no double round-trip on either, and the
        // absent decimals are what tell a phase sweep's names from a warp
        // sweep's.
        //
        // ONE ENTRY PER AXIS, so a TIE spells ONE entry for all its members
        // and it stands at the tie's FIRST member's position — which falls out
        // of the axes standing in store order of their leaders (the build
        // above) rather than out of a rule here. The composer never asks
        // whether an axis is one marker or a tie.
        std::string csv;
        for (size_t k = 0; k < num_dims; ++k) {
            if (!(phase_column ? phase_is_swept[k] : is_swept[k])) continue;
            if (!csv.empty()) csv += ',';
            csv += phase_column
                       ? format_signed_hops(per_phase_hops[k][indices[k]])
                       : format_signed_delta_cents(
                             per_marker_delta_cents[k][indices[k]]);
        }

        char num_buf[16];
        std::snprintf(num_buf, sizeof(num_buf),
                      "%0*d", pad_width, cell + 1);
        std::string basename = num_buf;
        // The CSV cannot be empty past the plan (a sweep with nothing swept
        // refused above as "no iteration ranges are authored"), so the
        // separator is unconditional in practice and the test is the belt that
        // keeps a bare `<seq>` from growing a trailing underscore.
        if (!csv.empty()) { basename += '_'; basename += csv; }

        std::vector<GuiWarpMarker> cell_warp_markers = base_warp_markers;
        for (size_t k = 0; k < per_marker_delta_cents.size(); ++k) {
            // Per-cell tempo is a computed value, not an authored one, and
            // it needs no bracket gate HERE because it cannot leave the
            // bracket: the bracket rides the marker's resting tempo
            // (architect 2026-08-02 — the tempo window, held by the two
            // authoring roads, called by both base-tempo authoring
            // surfaces), so both endpoints rest inside
            // [kTempoMinCents - tempo_cents, kTempoMaxCents - tempo_cents]
            // and every cell between them lands in the tempo bracket. No
            // downstream backstop is load-bearing for this sum. Base and
            // delta live in the one integer-cents domain, so the sum is
            // plain integer addition and the cell sidecar's N.NN spelling
            // re-parses to exactly this value — render-entry promotion
            // (the `'` load-in-place) stays closed under the grammar by type AND
            // by VOCABULARY: the cell values a sweep can write are exactly
            // the values the strict sidecar parse accepts.
            // A CELL MOVES THE TOTAL AND APPENDS ITS DELTA AS A DEVIATION
            // TERM (architect 2026-09-19), and the two together leave the
            // SPELLED BASE exactly where it was — the base is DERIVED at
            // format time as the total less the chain's sum (warp_tempo_run,
            // warpmarkers.h), so `1.23+0.01` swept at -0.02 writes
            // `1.23+0.01-0.02`. The section's main speed never moves under a
            // sweep, and the cell's sidecar spells the decision that produced
            // it, so a `'` load in place of that cell brings the decision home
            // written out. A ZERO delta appends NOTHING: that cell IS the
            // resting marker — the `0` inside a bracket, and every
            // unbracketed eligible marker — and its payload stays
            // byte-identical to the resting one. WHAT THE PARAGRAPH ABOVE
            // PROMISES IS NOT THE CHAIN'S BY ITSELF: the bracket rides the
            // TOTAL, so the total lands in the tempo window by arithmetic,
            // but the cell's chain is one term longer and a marker already at
            // the term cap would spell a line the strict parser refuses. The
            // plan asks the product's own loader about both ends of every
            // chained MEMBER of every axis and refuses the whole press when
            // either would not load (iteration_sweep_plan's CellWouldNotLoad
            // arm, app_state.h, which carries the rule) — so past that arm
            // this line is one the strict parse accepts and it re-parses to
            // exactly this total.
            //
            // THE AXIS'S ONE DELTA REACHES EVERY MEMBER OF THE TIE (architect
            // 2026-09-19), each RELATIVE TO ITS OWN TEMPO: the same number is
            // added to each member's own total and appended to each member's
            // own chain, so a tie moves as one while the markers keep whatever
            // they differ by. An untied marker is the loop's degenerate form —
            // a one-member axis — so there is no second body here.
            const int64_t cell_delta_cents =
                per_marker_delta_cents[k][indices[k]];
            for (int mi : eligible_indices[k]) {
                cell_warp_markers[mi].tempo_cents =
                    base_warp_markers[mi].tempo_cents + cell_delta_cents;
                if (cell_delta_cents != 0)
                    cell_warp_markers[mi].tempo_deviation_cents.push_back(
                        cell_delta_cents);
                // The engine doesn't consume iter values; clear them
                // so the request is quiet. THE TIE GOES WITH THE BRACKET
                // (2026-09-19): it is the same kind of session state and
                // travels the same way nowhere, so the cell carries neither —
                // strip_iter_fields' own pairing, one scope over.
                cell_warp_markers[mi].iter_start_cents.reset();
                cell_warp_markers[mi].iter_end_cents.reset();
                cell_warp_markers[mi].iter_tie_group = 0;
            }
        }

        // THE PHASE CELL: each swept reset takes the authored frame its hop
        // named, precomputed above under the live map. A displaced frame is
        // an ORDINARY whole authored frame, so the per-cell
        // `.phaseresetmarkers` sidecar needs no new grammar and the `'` load
        // in place recalls the cell exactly — which is what makes the file
        // names the thing worth remembering. The engine doesn't consume the
        // hop bracket; clear it so the request is quiet, the warp arm's own
        // word.
        std::vector<GuiPhaseResetMarker> cell_phase_resets = base_phase_resets;
        for (size_t k = 0; k < per_phase_hops.size(); ++k) {
            // THE AXIS'S ONE HOP COUNT DISPLACES EVERY MEMBER OF THE TIE, each
            // by its own lattice distance for that count — resolved per member
            // above, which is why the frame is read out of the member's own
            // list rather than the leader's.
            const std::vector<int>& axis_members = phase_eligible_indices[k];
            for (size_t mp = 0; mp < axis_members.size(); ++mp) {
                const int pi = axis_members[mp];
                cell_phase_resets[pi].time_frame =
                    per_phase_cell_frames[k][mp][indices[k]];
                cell_phase_resets[pi].iter_start_hops.reset();
                cell_phase_resets[pi].iter_end_hops.reset();
                cell_phase_resets[pi].iter_tie_group = 0;
            }
        }
        // THE VECTOR IS SORTED HERE because the cells MAY CROSS (architect
        // 2026-09-11): a neighbouring reset is no wall, so two adjacent
        // ranges may cross or meet and a cell can displace a reset past the
        // one beside it. A TIE REACHES MORE ROWS AT ONCE (2026-09-19) — one
        // cell displaces every member of its axis — so the sort has
        // more to do and no new rule to learn: it is the same one pass over
        // the whole vector, whatever moved it. A crossed cell is the user's
        // own deliberate
        // contortion and renders exactly where its cells put the resets, in
        // swapped order; a cell where two enabled resets land on ONE frame
        // renders them as one reset, the parser's exact-coincidence collapse
        // with its stderr line — the same answer two resets resting on one
        // frame get. What the sort protects is the SORT INVARIANT every consumer
        // reads: the load parser rejects decreasing times as a corruption
        // tripwire, so an unsorted per-cell sidecar would be unloadable, and
        // the engine's phase reset validator (strictly ascending) is the
        // backstop behind that, never a wall of its own. Disabled rows sort
        // with the rest — the sidecar's grammar is non-decreasing over EVERY
        // row, participation not being a term of it. Stable so equal frames
        // keep the store's own order. A normalizer, not a guard: it judges
        // nothing and has no error arm, and non-decreasing is its whole claim.
        std::stable_sort(cell_phase_resets.begin(), cell_phase_resets.end(),
                         [](const GuiPhaseResetMarker& a,
                            const GuiPhaseResetMarker& b) {
                             return a.time_frame < b.time_frame;
                         });

        RenderRequest req = build_render_request(
            app.source_audio_path, std::move(cell_warp_markers),
            std::move(cell_phase_resets),
            app.engine_settings,
            app.trim.begin_frame, app.trim.end_frame,
            batch_folder.string(), std::move(basename));
        req.authoring = snapshot_current_authoring_state();
        attach_shared_render_resources(req);
        reqs.push_back(std::move(req));

        // Increment rightmost dimension; carry left on overflow.
        // The last cell leaves indices in an overflowed state but
        // the loop exits before that's read.
        for (int k = static_cast<int>(num_dims) - 1; k >= 0; --k) {
            ++indices[k];
            if (indices[k] < dim_sizes[static_cast<size_t>(k)]) break;
            indices[k] = 0;
        }
    }

    // The batch's label — the stderr summary's tag. "grid iterations", the
    // command's own name for this mode (the Grid Iterations key's hover name
    // owns it), the label naming what the summary's two numerals count
    // (architect 2026-08-29). The progress page shows "Rendering..." and the
    // count alone (AppState::BatchProgress). It falls
    // mid-sentence and so is lowercase by the sentence-case
    // rule itself, no exception to anything (the product's text rules are
    // stated once at notifications.h's text-rules block); the BPM batch's twin label
    // capitalizes its acronym and lowercases its noun for the same reason.
    if (async_renderer.is_busy()) {
        // A render dispatch kills the running render. Park the fully
        // built batch for the worker-idle pump.
        AppState::PendingArchivalCommand cmd;
        cmd.reqs        = std::move(reqs);
        cmd.batch_label = "grid iterations";
        kill_running_render_and_park(std::move(cmd));
    } else {
        start_render_batch(std::move(reqs), "grid iterations");
    }
    // The sweep is committed to run either way (dispatched, or parked
    // behind the killed render's drain): iteration mode turns off after
    // fire, and exiting the mode IS the bracket clear on BOTH COLUMNS
    // (wipe_iter_state, the chokepoint every other iter-mode exit runs). Safe
    // here: every request above carries its own per-cell marker AND
    // phase-reset copies, so nothing dispatched reads the live iter fields.
    //
    // THIS TAIL RUNS IN TARGET VIEW
    // (architect 2026-08-07), the only view the mode, and
    // so the sweep, can stand in (2026-09-13: AppState::iteration_mode_enabled).
    // The wipe writes the WARP store and OWES NO TARGET-VIEW TAIL (the
    // contract at the head of warpmarkers_ops.cpp is a map edit's): iter
    // brackets are SESSION-ONLY fields on both
    // columns — never serialized (no sidecar key, and the two slices drop them
    // at the render boundary), excluded from the render recipe, and outside
    // the undo domain (2026-09-10, so the wipe pushes nothing at all) — so the
    // write can reach neither disk nor a render nor a history entry, and the
    // state it clears is the very state this command just consumed. Every
    // other route out of the mode runs this same clear.
    flag_editor.wipe_iter_state();
    app.iteration_mode_enabled = false;
    // LEAVING THE MODE PUTS THE VALUE DRAG LAMP OUT (architect 2026-10-11,
    // "it's simpler that way"; AppState::value_drag_lamp): this tail
    // is the mode's second exit road beside bare `i`'s toggle, which clears it
    // at both edges. The bottom lane is damaged so the button's lit face (the
    // mode's, value_drag_armed) goes dark in this frame.
    app.value_drag_lamp = false;
    viewport.invalidate_top_strip();
}

// Render-trigger chords. See the declaration for the chord list.
void GuiInputHandler::card_trim_fallback_if_any(int64_t begin_frame,
                                                int64_t end_frame) {
    // THE TRIM FALLBACK CARD'S ARCHIVAL HALF (architect 2026-09-02). do_render
    // prints the
    // "…; rendering untrimmed" line from the WORKER thread, which is the
    // engineering log and nothing the user sees: the deliverable comes out the
    // full length of the piece while the scrim goes on showing the hairline
    // window that produced it in target view. The strictness ruling's test is what shows, and
    // what shows here would mislead — so the press answers with a sentence.
    //
    // AT THE COMMAND, NOT AT THE DISPATCH. Every single render may PARK
    // behind the running preview (kill_running_render_and_park) and reach
    // dispatch_single_archival_render only when the worker drains; carding at
    // the dispatcher would therefore fire once for a direct press and once
    // more for the parked one. One press, one card, at the site that reads
    // the live trim to build the request.
    //
    // ONE CARD PER PRESS, NO EDGE — the deliberate-press rule (notifications.h):
    // a second press under the same tiny window is a second explicit
    // command producing a second untrimmed render, and it gets its own
    // card. The card and THE PROGRESS PAGE the render then stands under
    // (architect 2026-12-08, every commanded render under it) arrive in one
    // publish, and the notice is raised in the window in front
    // (NoticeSurface's class comment). The PREVIEW's edge gate exists because its dispatches are not
    // presses at all (last_dispatch_trim_fallback_, target_render.h — the edge
    // scoped to the tab and trim pair that produced the verdict).
    //
    // THE PAIR JUDGED IS THE REQUEST'S: the Render key's two single renders
    // (handle_render_dispatch_keys' table) pass the live trim,
    // the trim presets list's Render (architect 2026-11-25) THE PRESET'S
    // PAIR, its request carrying the live stores and that pair, so the verdict
    // is exactly the worker's for that cell.
    //
    // THE TWO SWEEPS ARE NOT CARDED, and the asymmetry is deliberate rather
    // than an omission. A sweep cell rewrites the warp markers per cell, so the
    // map its plan_trim consults is NOT the live one this verdict reads: at
    // tempo x scale near the threshold some cells fall back and some do not,
    // and a card raised from the live state would be an assertion about cells
    // it cannot see — the truthfulness rule refuses that more firmly than it
    // asks for the card. The honest alternative is a per-cell verdict, which is
    // the worker's, and that is N cards for one act. The sweeps keep
    // do_render's per-cell stderr line; their output is disposable `tmp/` batch
    // material the architect auditions in the render player, where the length
    // of the cell is the answer.
    // THE PRESETS' RENDER ALL IS NOT CARDED EITHER (architect 2026-11-25),
    // for the second half of that reason: its cells keep the live markers, so
    // each verdict is exact, but one sentence for one of several cells cannot
    // say which, and a card per cell is N cards for one act. Its cells, too,
    // are auditioned in the render player, the cell's length the answer.
    if (target_render.trim_would_fall_back(begin_frame, end_frame)) {
        notifications.notify(AppState::NotificationClass::Normal,
                             kTrimFallbackCard);
    }
}

// THE RENDER KEY'S TWO PRESSES — THE ONE TABLE (architect 2026-12-08: "the
// long press on render should go to the archival render because it's the
// more rare one. Single press should be miscellaneous render"; "Yes, with
// grid iterations lit, it hijacks the meaning of render"). The two chords are
// the dispatch's internal key (no hardware keyboard reaches the app) and the
// key's hold is its shift (run_roster_key), so the roster's row spells
// Ctrl+Alt+R and its hold Ctrl+Alt+Shift+R, and THE MEANINGS ARE SET HERE;
// every other site points at this table:
//
//   press  chord             Grid Iterations  act
//   tap    Ctrl+Alt+R        dark             THE MISCELLANEOUS CELL, a
//                                             numbered cell in the newest
//                                             `<N>_misc` folder under `tmp/`,
//                                             or a new one
//   tap    Ctrl+Alt+R        lit              THE GRID SWEEP
//                                             (run_iteration_sweep_render)
//   hold   Ctrl+Alt+Shift+R  either           THE FINAL RENDER,
//                                             `<project folder>.wav` into
//                                             the archive
//
// EVERY ONE STANDS UNDER THE PROGRESS PAGE FROM THE PRESS TO ITS END
// (architect 2026-12-08; the rule at AppState::BatchProgress's head): the two
// single renders through dispatch_single_archival_render, their success
// closing the page alone, no player (architect 2026-12-21), the sweep through
// start_render_batch, its complete end in the player. THEIR SHARED REFUSALS: a blank piece (no
// source) is each arm's first line, silent; NEITHER CHORD ARRIVES IN THE
// HISTORY VIEW — both are off that view's allowlist, which is also where the
// key's grey in there comes from (the view's Force Save and Commit is the
// publish chord, Ctrl+Shift+S, the two acts at run_publish_chord's head);
// BOTH ARE ADMITTED UNDER THE READ-ONLY AND ITERATION LOCKS (a render reads
// the authored state; read_only_key_blocked's THE RENDER CHORDS). The sweep's
// own refusals are the tap's alone, with the mode lit.
bool GuiInputHandler::handle_render_dispatch_keys(GuiKey key,
                                                  GuiInputState mods) {
    const bool ctrl  = mods.ctrl;
    const bool shift = mods.shift;
    const bool alt   = mods.alt;
    // THE TAP, Ctrl+Alt+R.
    //
    // ITERATION MODE RE-AIMS IT (architect 2026-08-02; the table above): with
    // that mode on, the tap IS the grid sweep — the same body, the same output
    // under tmp/, the same refusals — and there is no second chord for it.
    // The miscellaneous cell below is the mode-off meaning. THE SWEEP
    // DISPATCHES FROM TARGET VIEW, the one view the mode can stand in
    // (2026-09-13; AppState::iteration_mode_enabled): the bit alone selects
    // the command, and no view clause is owed. This is also what keeps the
    // Render key honest, its "Render Grid Iterations" name following the same
    // bit. The sweep's own body
    // carries no view assumption (it builds per-cell marker copies off the
    // LIT COLUMN'S store and renders are view-independent); its success-tail
    // wipe is argued at run_iteration_sweep_render.
    //
    // THE MISCELLANEOUS CELL renders the current authoring
    // state — the SAME recipe the final render captures (live stores + the
    // active tab's trim) — into a numbered cell inside a `_misc` batch folder
    // under tmp/: the final render's single-dispatch path with an extra mkdir
    // and a different output location, no batch runner. Folder logic (in
    // allocate_miscellaneous_cell): look at the most-recent folder BY INDEX
    // in tmp/; if it is a `_misc` folder, append into it; otherwise (or tmp/
    // empty/missing) create `<max+1>_misc`. The cell is the next
    // `<N>.wav` inside that folder. Because the target is a batch folder,
    // do_render writes the FULL entry sidecar set (.warpmarkers /
    // .phaseresetmarkers / .settings / .fingerprint), so each misc cell is a
    // first-class entry the player plays and loads in place. Repeat presses
    // with unchanged state are DELIBERATE — each is an explicit command that
    // produces one more cell; identical bytes come cheap from do_render's reuse
    // rungs (render_cache, then the on-disk artifact against its .fingerprint).
    //
    // The AUTHORING recipe (markers, settings, trim, snapshot, resources) is
    // frozen here at command time; only the OUTPUT naming (batch_folder /
    // batch_basename) is late-bound, at dispatch-to-worker time, on BOTH
    // routes. On the busy route — the target view's preview on the worker,
    // killed and the command parked — the cell is allocated at the pump,
    // where the command is sure to run, so a command cancelled while parked
    // makes no folder (PendingArchivalCommand::miscellaneous). The idle route
    // allocates here inline through the same one implementation
    // (allocate_miscellaneous_cell, whose scan no publication can race).
    if (ctrl && alt && !shift &&
        key == GuiKeys::R) {
        if (app.source_audio_path.empty()) return true;
        if (app.iteration_mode_enabled) {
            run_iteration_sweep_render();
            return true;
        }

        // Dispatch validates nothing (the final render's arm below says why):
        // the render worker's own resolve->build chain is the tripwire
        // surface.

        // Build EXACTLY the final render's request; batch_folder/basename
        // stay empty here and are assigned at dispatch-to-worker time.
        RenderRequest req = build_render_request(
            app.source_audio_path, app.warpmarkers.markers(),
            app.phaseresetmarkers.markers(), app.engine_settings,
            app.trim.begin_frame, app.trim.end_frame);
        req.authoring = snapshot_current_authoring_state();
        attach_shared_render_resources(req);

        // The cell this press produces may be the WHOLE piece under a hairline
        // trim — the final render's recipe, so the same answer (definition
        // above).
        card_trim_fallback_if_any(app.trim.begin_frame, app.trim.end_frame);

        // The final render's single-dispatch path: kill the running preview
        // and park when busy, else dispatch now.
        if (async_renderer.is_busy()) {
            AppState::PendingArchivalCommand cmd;
            cmd.single        = true;
            cmd.miscellaneous = true;   // late-bind the cell at the pump
            cmd.reqs.push_back(std::move(req));
            kill_running_render_and_park(std::move(cmd));
            return true;
        }
        std::string folder, basename;
        if (!allocate_miscellaneous_cell(folder, basename)) {
            // Folder creation failed; the allocator's stderr line and card
            // are already raised, and no page opened.
            return true;
        }
        req.batch_folder   = std::move(folder);
        req.batch_basename = std::move(basename);
        dispatch_single_archival_render(std::move(req));
        return true;
    }

    // THE HOLD, Ctrl+Alt+Shift+R: THE FINAL RENDER into the archive beside
    // the projects folder (render_output_directory, render_output_naming.h),
    // named by the project's folder (render_output_stem; architect approval
    // 2026-12-09). Empty batch_folder/batch_basename selects
    // the deliverable naming convention inside do_render, which creates that
    // folder if it is missing. A successful deliverable publish emits
    // the .fingerprint sidecar, but not batch-only sidecars
    // (.warpmarkers / .phaseresetmarkers / .settings).
    //
    // IN EVERY STATE (architect 2026-12-08, the table above): no mode bit
    // re-aims the hold, Grid Iterations lit included — the mode's brackets
    // are session-only and the request carries none of them (the slices drop
    // them at the render boundary), so the final render under a lit lamp is
    // the piece as authored, the lamp and its brackets standing after it.
    if (ctrl && alt && shift &&
        key == GuiKeys::R) {
        if (app.source_audio_path.empty()) return true;

        // Dispatch validates nothing: the render worker's own resolve->build
        // chain is the tripwire surface (the resolver normalizes ambiguous
        // marker arrangements to tempo 1.00, and trim never refuses — crossed
        // cannot rest, an ambiguous trim falls back to untrimmed inside
        // do_render, maps ignore trim), with its stderr as the backstop.

        // Empty batch_folder/basename selects the deliverable naming
        // convention inside do_render.
        RenderRequest req = build_render_request(
            app.source_audio_path, app.warpmarkers.markers(),
            app.phaseresetmarkers.markers(), app.engine_settings,
            app.trim.begin_frame, app.trim.end_frame);
        req.authoring = snapshot_current_authoring_state();
        attach_shared_render_resources(req);

        // The deliverable this press produces may be the WHOLE piece under a
        // hairline trim; say so once, here (definition above).
        card_trim_fallback_if_any(app.trim.begin_frame, app.trim.end_frame);

        if (async_renderer.is_busy()) {
            // A render dispatch kills the running render. Park this command;
            // the worker-idle pump dispatches it once the cancellation drains.
            AppState::PendingArchivalCommand cmd;
            cmd.single      = true;
            cmd.reqs.push_back(std::move(req));
            kill_running_render_and_park(std::move(cmd));
            return true;
        }

        // The dispatch hands the request to the worker thread; on_done
        // fires on the GUI thread when the render finishes (success,
        // failure, or cancel).
        dispatch_single_archival_render(std::move(req));
        return true;
    }

    // The BPM sweep render fires from render_bpm_sweep(), triggered by the
    // BPM form's RENDER (bpm_form_render); there is no key-dispatch handler
    // for it here.

    return false;
}

// The promote roads' past-EOF wall guard (contract at the declaration): the
// loader's own shared check, asked of a candidate marker set against this
// session's audio. The live trim pair rides along because the guard's six
// checks are one call; only the two marker arms can answer here.
std::optional<std::string> GuiInputHandler::in_place_load_wall_defect(
        const std::vector<GuiWarpMarker>& warp,
        const std::vector<GuiPhaseResetMarker>& phase_resets) const {
    auto trim_of = [](const TrimState& t) {
        SettingsTrim s;
        s.begin_frame = t.begin_frame;
        s.end_frame   = t.end_frame;
        return s;
    };
    return first_past_eof_wall_defect(
        slice_to_warp_markers(warp), slice_to_phase_reset_markers(phase_resets),
        trim_of(app.tab_a.trim), trim_of(app.tab_b.trim),
        audio.total_frames(), audio.sample_rate());
}

// -- THE RECIPE APPLY, the two sidecar load-in-places' one body -------
//
// The RULE this body exists to state once — a load in place writes exactly what
// its one undo entry restores, everything else of the view stays live, and its
// selection, playhead and camera are a redo's of that entry — is at the
// declaration (input_handler.h; 2026-08-24, 2026-12-06). This comment
// carries only the sequence's own reasons.
void GuiInputHandler::apply_recipe_in_place(
        std::vector<GuiWarpMarker> warp,
        std::vector<GuiPhaseResetMarker> phase_resets,
        const EngineSettings& engine,
        const std::shared_ptr<FlagLaneInk>& lane_outgoing) {
    // A LOAD SEATS THE CORNERS (render.h's FlagCornerMorphs): the loaded
    // flags come onto the lane in their state, every corner landing at once
    // this frame, whatever layout a rebuild on the way here made (the
    // history view's close republishes the live lane this body replaces),
    // and every flag record standing lands with them (FlagWidthMotions),
    // ahead of the lane's motion the tail asks where a caller hands one.
    // THE RESTORE'S PAIRING IS NOT ASKED: no road reaches this body with the
    // live lane on the glass, so its motions would start from a picture
    // never shown (the declaration's IT MOVES AS A RESTORE).
    app.flag_corners.seat_all();
    app.flag_widths.land_all();
    // THE CAMERA FLIES OR STANDS AT ONCE AS A REDO'S DOES (canvas_scroll.h's
    // THE CAMERA IN FLIGHT, WHICH MOVES): this body raises no mark of its
    // own; the restore's tail below raises the landing owners' (an animated
    // move, or the held column's at-once one), and the act's end flies it
    // only over the same picture — which a history road's exit of the view
    // and a load that changes the target view's map are not (THE PICTURE IS
    // THE SAME), so there it stands at once; the render player's caller
    // marks its own at once (load_render_entry_in_place).
    // AND A SLIDE IN FLIGHT IS LANDED AT ONCE (canvas_scroll.h's THE SLIDE,
    // WHAT LANDS IT): the loaded state changes the picture by another road.
    // NO FADE STARTS: a Load in Place is a restore, not an open (the
    // declaration's IT MOVES AS A RESTORE).
    land_canvas_slide(viewport);
    // THE PICTURE BEFORE THE LOAD (Undo::read_restore_head), ahead of every
    // write below, as a restore reads its own: the view, the cursor and the
    // item basis as painted, and the playhead's source instant under the
    // map the load replaces — what the restore's landing below decides on.
    const Undo::RestoreHead head = undo.read_restore_head();
    std::vector<GuiWarpMarker>       warp_pre = app.warpmarkers.markers();
    std::vector<GuiPhaseResetMarker> phase_reset_pre =
        app.phaseresetmarkers.markers();

    app.warpmarkers.markers_mut()       = std::move(warp);
    app.phaseresetmarkers.markers_mut() = std::move(phase_resets);
    // Wholesale authoring reset: the ONE selection goes, and there is nothing
    // else to reset — no per-tab per-mode slot holds a copy, so no stale
    // index set waits in either ViewState.
    selection.clear_selection();

    // ONE cross-file undo entry: the two marker columns plus the OUTGOING engine
    // settings, which push_undo_both captures from `app` — so it must run
    // BEFORE the incoming block is applied below. It files under the LIVE tab
    // and the LIVE column — W or P (the restore writes the entry's column
    // first and its own audio-view tag after, whichever column it names,
    // Undo::restore_history_entry) — which are the only ones this act
    // touches: it performs no tab or column switch at all.
    undo.push_undo_both(std::move(warp_pre), std::move(phase_reset_pre),
                        app.active_markers_view);
    undo.recompute_dirty();

    // THE LOAD IS NOT AN ITERATION-MODE EXIT ROUTE (architect 2026-09-02:
    // "iteration mode is where you stand"), and IT CANNOT RUN UNDER A LIT
    // LAMP AT ALL (2026-09-10): the load rewrites both marker stores and the
    // engine block and pushes the entry above, so the ITERATION LOCK refuses
    // it — by key, by the player's button and by the `h` view's own road
    // (authoring_locked, app_state.h). So this block resets nothing: the two
    // sweep-mode bits are VIEW STATE, exactly like the S/T and W/P bits this
    // act leaves alone, and the mode bit stays as the user set it — dark, on
    // every road that reaches here; the mode's exits run the one chokepoint
    // wipe_iter_state (flag_editor.cpp).
    //
    // NO BRACKET IS RESET HERE, and each of the three callers' vectors says
    // why: the two sidecar roads (load_render_entry_in_place,
    // load_history_commit_in_place) build theirs through GuiWarpMarkers::load,
    // whose GuiWarpMarker is upcast from a parsed WarpMarker — the sidecar
    // grammar has no bracket field, so every session-only field keeps its
    // default (warpmarkers.cpp) — and the timeline road
    // (load_history_local_entry_in_place) copies a typed undo-timeline
    // snapshot, whose session-only bracket fields are EMPTY by construction,
    // every push stripping them (strip_iter_fields, 2026-09-10). So no
    // road can carry a bracket in, and the lock means none can be standing to
    // be carried out.
    //
    // THE BPM SCRATCH WIPE STAYS, and it is scratch, not mode: the fields it
    // clears are about the markers this body replaced, and it writes no mode
    // bit — exit_bpm_mode stays the mode's one off-chokepoint. bpm mode is
    // exactly the BPM form's session (AppState::bpm_mode_enabled), and no
    // load-in-place road runs beside the form or an editor, so the mode is off here and
    // every vector the three roads hand in already carries default bpm fields
    // (the sidecar has no bpm field either; every timeline snapshot carries
    // defaults — the argument at wipe_bpm_state). The call finds nothing by
    // construction and stands as the explicit statement that a loaded set
    // enters with no bpm scratch.
    flag_editor.wipe_bpm_state();

    // The engine block, VALUES ONLY — the third and last piece the undo entry
    // carries. The map rebuild and the target preview are the tail's, below,
    // exactly as they are an undo restore's.
    app.engine_settings = engine;

    // The store and the engine block that built the displayed target basis are
    // both gone, so the basis goes cold through its one owner
    // (reset_displayed_target_basis, app_state.h, which carries the membership
    // and names its two callers).
    reset_displayed_target_basis(app);

    // THE SELECTION, THE PLAYHEAD AND THE CAMERA ARE A REDO'S OF THIS ACT'S
    // OWN ENTRY (Undo::land_load_in_place, the restore's own bodies; the rule
    // at the declaration): after the stores', the entry's and the engine
    // block's writes, as the restore runs them after its own — the playhead
    // carried to its instant across a re-warp in target view (the clamp of
    // the cursor and the camera into a domain the load changed is that
    // translation's own, Viewport::translate_playhead_to), the rows the load
    // changed in the column shown selected, the playhead landed on their
    // focus and the camera brought onto them and the places the load
    // emptied beside them, the framer zooming out where
    // they cannot fit; where the restore selects nothing (the load changed
    // nothing in the column shown, or only removed rows there) the camera
    // shows the places it emptied there (architect 2026-12-30; none emptied,
    // no camera),
    // and the act's end seats the marker standing on the playhead as a view
    // switch selects it, as a redo of the entry does (Undo::
    // restore_visual_tail's empty arm; settle_selection_on_playhead,
    // architect 2026-12-17). The parked band is not
    // touched: the tab switch's restore clamps it on the way in
    // (active_views.cpp), the inventory at clamp_playhead_to_live_domain's
    // declaration.
    undo.land_load_in_place(head, /*reland_instant=*/true);
    // THE LANE'S MOTION, where the caller captured the lane the glass shows
    // (the declaration's IT MOVES AS A RESTORE: the history view's two
    // roads): asked here, after every write of this body — the stores, the
    // seat and the land above, the selection, the playhead's land and the
    // camera — and ahead of the kick, whose rebuild lays the loaded flags at
    // the motion's first share (ask_flag_lane, app_state.h). Null asks
    // nothing.
    ask_flag_lane(app, lane_outgoing);
    viewport.kick_waveform_sync();
    viewport.invalidate_waveform_area();

    // The trigger owns the rebind for a session standing in TARGET view: it
    // marks the buffer stale and dispatches the loaded-in-place state's target
    // preview, which rebinds playback on completion.
    target_render.trigger();
}

// -- Standalone render-entry load-in-place (the render player's load) ------
//
// Load render entry `e`'s frozen sidecar recipe in place as the new authoring
// baseline, view-agnostic: callable from source OR target authoring view. It
// takes an explicit entry, and THE ACT ITSELF OWNS THE VISIBLE REFUSAL — the
// local `refuse` below, whose contract is stated further down; the caller
// says nothing at either end. ONE
// CALLER: confirm_load_in_place's player arm, the Load in place
// button through its confirmation, which acts on the HIGHLIGHTED batch cell
// and so has no name to fail to resolve — its own refusals (the lock, a
// highlight that is not a batch cell) all run before the prompt is raised.
// The `tmp/` wipe races no render: none publishes there while the player
// stands (render_player_load_in_place).
//
// Reads-then-checks BEFORE any mutation: the entry wav must exist and all
// three sidecars (.warpmarkers, .phaseresetmarkers, .settings) must read and
// validate — all three REQUIRED, and a MISSING one is caught by the set rule's own preflight
// (sidecar_set_presence_core, sidecar_set.h) ahead of every reader
// (2026-09-16), so an absence is named as an absence rather than wearing the
// first strict loader's cannot-open words. On ANY failure — a missing wav,
// an incomplete recipe, or a malformed / unreadable
// sidecar — return false with NO state mutation, so a failure leaves authoring
// untouched. Every false arm is one of two kinds: an IO
// refusal (the wav or a sidecar vanished since the listing: the trusted-
// sidecar rule covers a file's content, not its continued existence), or
// the reader's own adversarial grammar arm, making no new judgment here —
// the reader's words, printed verbatim, say which.
//
// THE ACT OWNS ITS REFUSALS, on BOTH surfaces (architect 2026-08-30): every
// arm names its cause once
// through the local `refuse` below, which writes the STDERR line (architect
// 2026-08-02 — with the offending path, the debugging surface) AND the
// NOTIFICATION CARD "Load in place refused: <reason>", which is the `h`
// view's own load acts' form, so the product's load-in-place roads answer
// alike. First-error-only holds by construction (each arm returns), and the
// card names the file the BASENAME RULE's way (failure.h) — the cell's own
// id, or a sidecar through shown_project_path (device_config.h), the SAME
// folder-and-file composer the loaders and the dry run use, never a full path
// — SINGLE-QUOTED like every other name in a sentence (2026-09-01: one path
// form on a card, no unquoted name beside quoted ones). Returns true after
// the recipe is applied and tmp/ wiped, and the caller then says nothing at
// all.
bool GuiInputHandler::load_render_entry_in_place(
        const AppState::RenderEntry& e) {
    // THE ONE REFUSAL OWNER for both surfaces: the sentence is composed once
    // and the full path rides along for stderr alone.
    auto refuse = [&](const std::string& reason,
                      const std::filesystem::path& full) {
        if (full.empty())
            std::fprintf(stderr, "warptempo_gui: Load in place refused: %s\n",
                         reason.c_str());
        else
            std::fprintf(stderr,
                         "warptempo_gui: Load in place refused: %s ('%s')\n",
                         reason.c_str(), full.string().c_str());
        notifications.notify(AppState::NotificationClass::Normal,
                             "Load in place refused: " + reason);
        return false;
    };

    // NOT a modal open, so NOT the modal-open owner's business
    // (stop_playback_for_modal_open belongs to the sites that open a surface):
    // this is the standalone mutator's own self-guard. The player's load act
    // already paused its transport when it raised the confirmation; stopping
    // again here keeps the mutator correct from any caller.
    playback_lifecycle.stop_playback_if_playing();

    // -- Read + validate every input BEFORE touching a store. --
    std::error_code ec;
    if (!std::filesystem::is_regular_file(e.wav_path, ec)) {
        return refuse("the wav for '" + render_entry_id(e) +
                          "' is missing or is not a regular file",
                      e.wav_path);
    }

    // THE REQUIRED-SIDECAR PREFLIGHT, AHEAD OF EVERY STRICT READER (architect
    // 2026-09-16): the cell's recipe is the SAME THREE-FILE SET a project source
    // carries, so it asks the set rule's one owner
    // (sidecar_set_presence_core, sidecar_set.h) before it opens anything — a
    // partial cell is then refused as the MISSING MEMBER it is, named on the
    // card, instead of by whichever strict reader ran first wearing that
    // reader's cannot-open words. NONE REFUSES HERE: `None` is the GUI
    // source load's new-project fork, which answers
    // by WRITING three templates, and this act authors nothing at all — a cell
    // with no sidecars is three missing files. The refusal keeps this body's own
    // shape: `refuse` puts the full path on stderr and the card names the file
    // the folder-and-file way, lowercase, single-quoted.
    {
        auto presence = sidecar_set_presence_core(e.batch_folder, e.basename);
        if (!presence) {
            const SidecarSetDefect& d = presence.error();
            if (d.kind == SidecarSetDefect::Kind::Missing) {
                return refuse("the recipe file '" + shown_project_path(d.path) +
                                  "' is missing",
                              d.path);
            }
            return refuse("cannot read '" + shown_project_path(d.path) +
                              "': " + d.reason,
                          d.path);
        }
        if (*presence == SidecarSetPresence::None) {
            // The refusal names the FIRST member of kSidecarExtensions' order,
            // exactly as a partial set's does, and it names it BY THE NAMED
            // INDEX (kSidecarWarp, pinned to its string by the static_asserts
            // in sidecar_set.h) rather than by a raw ordinal, so this spelling
            // is under the same protection as every other composed sidecar
            // path.
            const std::filesystem::path first =
                sidecar_path(e.batch_folder, e.basename, kSidecarWarp);
            return refuse("the recipe file '" + shown_project_path(first) +
                              "' is missing",
                          first);
        }
    }

    // THE STRICT LOADERS' REFUSALS NAME THE CELL'S FILE ONCE (the two-clause
    // rule of 2026-09-02, failure.h): each arm below already names the file
    // the project's folder-and-file way in its own clause, and `refuse` puts
    // the FULL path on the stderr line, so an open or read refusal — which
    // names the very path this road handed the loader — contributes its WORDS
    // alone through `path_free_reason` (the granted frozen touch of
    // 2026-09-02) instead of its composed sentence, which would have printed
    // the path a second time in a second spelling. A line-numbered parse
    // error carries no path and its whole sentence is the reason.
    std::optional<std::string> load_reason;
    const auto load_words = [&load_reason](const std::string& composed) {
        return load_reason ? *load_reason : composed;
    };

    const std::filesystem::path sidecar = renders_dir.settings_path(e);
    const auto settings = read_settings_file(sidecar.string(), &load_reason);
    if (!settings) {
        return refuse("invalid settings in '" +
                          shown_project_path(sidecar) + "': " +
                          load_words(settings.error()),
                      sidecar);
    }

    std::vector<GuiWarpMarker>       src_warp;
    std::vector<GuiPhaseResetMarker> src_phase_resets;
    {
        GuiWarpMarkers m;
        const std::filesystem::path wm =
            sidecar_path(e.batch_folder, e.basename, kSidecarWarp);
        auto r = m.load(wm.string(), &load_reason);
        if (!r) {
            return refuse("invalid warp markers in '" +
                              shown_project_path(wm) + "': " +
                              load_words(r.error()),
                          wm);
        }
        src_warp = m.markers();
    }
    {
        GuiPhaseResetMarkers t;
        const std::filesystem::path tm =
            sidecar_path(e.batch_folder, e.basename, kSidecarPhaseReset);
        auto r = t.load(tm.string(), &load_reason);
        if (!r) {
            return refuse("invalid phase reset markers in '" +
                              shown_project_path(tm) + "': " +
                              load_words(r.error()),
                          tm);
        }
        src_phase_resets = t.markers();
    }

    // THE PAST-EOF WALL, the loader's own adversarial guard asked of the
    // parsed columns before anything is installed (in_place_load_wall_defect
    // carries the whole reasoning). A cell authored against a longer take
    // would otherwise land markers past `total - 1` in the live store, Ctrl+S
    // would write them, and the next launch would refuse the file. The
    // refusal is WHOLE — not a dropped marker — and names its cause on both
    // surfaces like every other arm here.
    // The defect is a sentence at its frozen producer (two consumers use it
    // whole) and this is an APPENDING seam, so it lowercases through the one
    // owner lowercase_initial like its three siblings — notifications.h states
    // the rule, and every other reason handed to `refuse` is already lowercase.
    if (auto defect = in_place_load_wall_defect(src_warp, src_phase_resets)) {
        return refuse(lowercase_initial(*defect), {});
    }

    // Every input is in hand and valid; nothing below refuses. WHAT IS APPLIED
    // IS THE RECIPE AND NOTHING ELSE — the two marker columns and the engine
    // block —
    // through the shared owner apply_recipe_in_place, whose declaration
    // (input_handler.h) states the rule. The file's view keys, its two tab bands
    // and its session prefs are READ PAST: the entry sidecar carries them
    // because it is a whole standard-schema `.settings` a plain source load
    // could read, not because this act wants them.

    // NO `h` VIEW STANDS HERE: the view refuses the player's opener
    // (architect 2026-12-07: "render player doesn't need to be reachable in
    // history"; history_mode_key_blocked), so this act, the player's alone,
    // never meets a visit and closes none (the closer inventory at
    // close_history_mode). The view's own bare `'` never reaches this act:
    // its confirmation forks at confirm_load_in_place to one of the mode's
    // own two loads.

    // NO LANE IS HANDED AND THE CAMERA LANDS AT ONCE: the page's leaving is
    // this act's one motion (the declaration's IT MOVES AS A RESTORE). The
    // page lifts inside the act (the confirmation's close of the player), so
    // without the mark the act's end would fly the restore's camera under
    // the page's leaving (canvas_scroll.h's THE CAMERA IN FLIGHT, WHICH
    // MOVES: the at-once mark).
    app.camera_flight.at_once_write = true;
    apply_recipe_in_place(std::move(src_warp), std::move(src_phase_resets),
                          settings->engine, nullptr);

    const std::filesystem::path batch_root =
        project_batch_root(app.source_audio_path);

    // WIPE tmp/ AFTER THE SUCCESSFUL LOAD IN PLACE: every batch folder under
    // it is DELETED PERMANENTLY (architect 2026-09-29), through the one
    // batch-folder deletion the render player's Delete also runs
    // (remove_batch_folder, renders_dir.h) — so the same bounds hold: only a
    // directory standing directly under the project's `tmp/` goes, `tmp/`
    // itself stays, and nothing else in it is touched. The loaded render
    // survives through the render cache, not as a folder artifact. (No
    // trash: the tablet has none to recover from, and by the time a cell is
    // loaded in place its keeper has been chosen.)
    //
    // The folders are listed WHOLE before the first remove (list_batch_folders),
    // so no iterator is live while the folder changes. A failed listing and a
    // failed remove each print their own stderr line and drop the tail's
    // clause; the load succeeded either way. An absent `tmp/` is the ordinary
    // empty listing.
    bool wiped = true;
    const std::vector<std::filesystem::path> batch_folders =
        list_batch_folders(batch_root, ec);
    if (ec) {
        std::fprintf(stderr,
            "warptempo_gui: load-in-place: Could not list '%s': %s\n",
            batch_root.string().c_str(), ec.message().c_str());
        wiped = false;
    }
    for (const std::filesystem::path& f : batch_folders) {
        if (remove_batch_folder(batch_root, f, ec) ==
            BatchFolderRemoval::Removed)
            continue;
        std::fprintf(stderr,
            "warptempo_gui: load-in-place: Could not delete '%s'%s%s\n",
            f.string().c_str(), ec ? ": " : "",
            ec ? ec.message().c_str() : "");
        wiped = false;
    }

    std::fprintf(stderr,
        "warptempo_gui: load-in-place: Loaded render in place%s\n",
        wiped ? " and wiped tmp/" : "");
    gui.invalidate_region(0, 0, app.width, app.height);
    return true;
}

// -- Load-in-place from a COMMIT (the `'` editor in the `h` history mode) --
//
// WHAT IT IS: the same act load_render_entry_in_place performs, with the committed
// history as its source instead of a render entry. `member` is the VIEWED
// member's INDEX in the commit walk — the one caller (confirm_load_in_place)
// hands it the index it parked and nothing else; no address is typed
// (architect 2026-08-28). ONE STATE IN, ONE STATE OUT:
// the four sidecars THAT checkpoint carried become the live session, in
// memory, and the disk is never touched — not the corpus, not the working
// sidecars, not tmp/.
//
// WHAT GATES, all of it BEFORE any store is touched — the validate-before-mutate
// contract load_render_entry_in_place states and this path mirrors: ONE call,
// load_commit_sidecars_strict (history_diff.h) — the address resolution, the
// missing-sidecar refusals and the STRICT WHOLE-FILE LOADERS in one
// predicate, and WALK MEMBERSHIP itself (2026-08-04). So a walk member passes
// by construction and every refusal arm (an unresolvable spelling, a partial
// checkpoint, a sidecar the loaders
// refuse) can fire only on a change under the walk between the scan and the
// act. That strictness is the point
// rather than a side effect — exactly the parse-gating the architect ruled,
// and the reason no second, looser grammar is written anywhere on this path. A
// refusal is one stderr line naming its cause with the file it is about (first
// error only — the gates' own contract) AND a notification card carrying the
// same sentence (2026-08-29).
//
// THE WAV IS NOT COMPARED, and there is nothing to compare it to: a checkpoint
// is three sidecars and no audio at all, so the LOADED SOURCE IS
// THE SOURCE — this loads a recipe in place for the file already open, exactly
// as the mode's
// diff measures a checkpoint against the session for that same file. The render-entry
// load-in-place's wav-existence check has no counterpart here.
//
// NO RUNNING-RENDER GUARD, deliberately. load_render_entry_in_place's self-guard
// protects ITS TAIL — the tmp/ wipe, which must never race a batch
// publishing into that directory — and this path has no tail to protect: it
// wipes nothing and reads no render entry. A render dispatched BEFORE the mode
// opened (the mode blocks the launchers, not a render already in flight) renders
// from the request snapshot it was built with, publishes into tmp/ and the
// render cache, and is untouched by and untouching of this act; its entries then
// describe the state from before the load-in-place exactly as they do after
// any other authoring
// edit.
//
// WHAT IS APPLIED is THE RECIPE — the commit's two marker columns and its
// engine block,
// through the shared owner apply_recipe_in_place, which is also
// load_render_entry_in_place's body and whose declaration (input_handler.h)
// states the rule: a load in place writes exactly what its one undo entry
// restores. Everything else the commit's `.settings` carries is READ PAST, the
// three-sidecar set being a whole standard-schema state rather than a request:
// its tab bands (the checkpoint's trim included), its S/T, W/P and A/B keys, its
// camera, and its session prefs — `projects_repo` among them, so a commit whose
// settings named a different projects home does not install that answer, and
// the next `h` reads the live one.
//
// AND THE MODE CLOSES, at the first line past the last refusal — the placement
// load_render_entry_in_place states and for its reason: this is the other route that
// replaces the very state the frozen now side was measured against, so leaving
// the mode standing would leave every flag in the lane describing a session that
// no longer exists.
bool GuiInputHandler::load_history_commit_in_place(std::size_t member) {
    // The mode is the route's precondition, not a courtesy: the piece's
    // directory comes from the session (init() owns that derivation), and the
    // close below is part of the act.
    if (!app.history_mode.active) return false;
    const std::string project_directory =
        app.history_mode.session.project_directory();

    // THE MEMBER'S ADDRESS IS READ HERE, INSIDE THE ACT AND AHEAD OF THE CLOSE
    // (2026-09-17): the close drops the session these accessors read, so the
    // caller hands over an INDEX and the SHA is resolved here.
    //
    // The address is the store's full SHA and the clone is the session's own,
    // derived from the loaded source at init (history_diff.h), so the `'` act
    // reads the same repository the lane was built from, AT THE PIECE'S OWN
    // THREE PATHS (architect 2026-12-09: the piece is its folder), the walk's
    // own predicate: the commit's tree carries the three there or the gate
    // refuses.
    //
    // VALIDATE BEFORE MUTATE: the strict load runs AGAIN here, at the act,
    // because the clone may have changed since the scan gated this member —
    // the refusal is whole, one stderr line and one card, with nothing touched
    // and the view standing.
    GuiHistoryCommitLoad loaded;
    GuiFailure           failure;
    const bool           gated = load_commit_sidecars_strict(
        app.history_mode.session.repo_root(),
        app.history_mode.session.sha_at(member), project_directory, loaded,
        failure);
    if (!gated) {
        // The two clauses of the one refusal (GuiFailure, failure.h): the
        // line keeps every path in full, the card names a committed sidecar by
        // its repo-relative path.
        std::fprintf(stderr, "warptempo_gui: Load in place refused: %s\n",
                     failure.diagnostic.c_str());
        notifications.notify(AppState::NotificationClass::Normal,
                             "Load in place refused: " + failure.display);
        return false;
    }
    const SettingsFile& settings = loaded.settings;
    std::vector<GuiWarpMarker>       src_warp = std::move(loaded.warp_markers);
    std::vector<GuiPhaseResetMarker> src_phase_resets =
        std::move(loaded.phase_reset_markers);

    // THE PAST-EOF WALL, the sibling's own line and for its reason: a
    // checkpoint's sidecars are state authored against whatever audio stood
    // when it was committed, and the gate above — whichever road's — reads
    // them against no audio at all (in_place_load_wall_defect carries the
    // whole reasoning). The refusal is WHOLE and names its cause on stderr and
    // on a notification card like every other arm here.
    if (auto defect = in_place_load_wall_defect(src_warp, src_phase_resets)) {
        // Appended, so lowercase through the one owner (notifications.h).
        const std::string reason = lowercase_initial(*defect);
        std::fprintf(stderr,
            "warptempo_gui: Load in place refused: %s\n", reason.c_str());
        notifications.notify(AppState::NotificationClass::Normal, "Load in place refused: " + reason);
        return false;
    }

    // Every input is in hand and valid; nothing below refuses.

    // NOT a modal open, so NOT the modal-open owner's business — the standalone
    // mutator's own self-guard, exactly as the render-entry load-in-place
    // spells it. The `'` raise already froze playback through
    // that owner on the keyboard route; stopping again here keeps the mutator
    // correct from any caller.
    playback_lifecycle.stop_playback_if_playing();

    // THE MODE ENDS HERE, on the first line past the last refusal and before the
    // first store write — the render-entry load-in-place's placement and its
    // reason (see the
    // paragraph at the head of this function). It also clears the session this
    // function read its piece's directory from, which is why that read is at
    // the top.
    // THE VIEW'S LANE IS CAPTURED AHEAD OF IT (capture_flag_lane) and handed
    // to the apply, which asks the lane's motion after its writes: the
    // view's items collapse as the loaded flags expand (the declaration's IT
    // MOVES AS A RESTORE). The close itself asks nothing.
    const std::shared_ptr<FlagLaneInk> lane_outgoing = capture_flag_lane(app);
    close_history_mode(/*lane_moves=*/false);

    apply_recipe_in_place(std::move(src_warp), std::move(src_phase_resets),
                          settings.engine, lane_outgoing);

    // NO tmp/ WIPE. That step is the render-entry load-in-place's cleanup
    // of the folder it
    // consumed an entry from; this path consumed a commit and tmp/ is none of
    // its business.
    std::fprintf(stderr,
        "warptempo_gui: load-in-place: Loaded the sidecar state of commit "
        "%s in place\n",
        loaded.sidecars.sha.c_str());
    gui.invalidate_region(0, 0, app.width, app.height);
    return true;
}

// -- Load-in-place from a LOCAL HISTORY MEMBER (the `'` confirmation on a
//    Local tab) --
//
// WHAT IT IS: the third of the load-in-place family (architect 2026-08-08),
// with A STATE OF THIS SESSION'S OWN UNDO/REDO TIMELINE as its source.
// `member` is the VIEWED MEMBER'S INDEX in the local walk — what the one
// caller (confirm_load_in_place) parked and hands over, the same currency its
// commit sibling takes (2026-09-17), so the fork passes ONE number and
// neither arm maps it on the way (the member's NUMBER — member_number,
// app_state.h, which the question's signed spelling and this act's stderr
// line read — is a naming of the index rather than a second address).
//
// IT IS NEVER A ROLLBACK. The member's state is applied ON TOP of the current
// one as ONE NEW UNDO ENTRY, exactly as loading a commit is, so Ctrl+Z
// afterwards returns to the state from immediately before the load — walking to
// the oldest member and loading it gives you the file-open state to audition,
// with one keystroke back out of it. push_undo_both CLEARS THE REDO STACK, which
// is correct and ruled: the load forks the timeline, and the walk it forked was
// already closed with the mode a few lines above.
//
// WHAT GATES, all of it BEFORE any store is touched — the family's
// validate-before-mutate contract: the index must name a member of the walk
// (`member < entry_count()`), and the walk must hand back that member's state.
// Anything else is ONE stderr line and a false return, the view standing.
// There is no grammar and nothing to resolve: the bound is the walk's own
// member count, and the index is a subscript into it.
//
// WHAT IS APPLIED: an undo entry carries the two MARKER COLUMNS and the
// ENGINE BLOCK and nothing else (the carry-everywhere shape at UndoEntry), so that is
// exactly what this restores — the same three pieces the walk's delta vocabulary
// is built from, and exactly what BOTH SIBLINGS write too: a load in place
// writes what its undo entry restores, so the family's three acts differ only
// in where the three pieces come from, and in NOTHING ELSE, all three on the
// one apply owner (2026-08-24; GuiInputHandler::apply_recipe_in_place,
// input_handler.h, which carries the rule and the sequence): what is spelled
// here is the validation, the mode close and the stderr line, and the apply
// itself is read there. NO tab bands, NO trim, NO read_only, NO session
// prefs — here because a timeline state does not carry them at all, there
// because the act reads past the ones a sidecar set does.
//
// THE STATE IS TAKEN AS TYPED SNAPSHOTS, never through the member's three TEXTS:
// those are the DIFF's medium, and re-parsing them would put the strict loaders
// in a path with nothing to parse. It is COPIED before anything is written,
// which is what makes THE IDENTITY LOAD (loading the live member, the one the
// session is standing in) an ordinary case rather than a store assigned to
// itself. That load is deliberately NOT refused: it pushes an undo entry whose
// restore puts back what is already there, which is honest — the user asked for
// that member — and costs one Ctrl+Z to leave.
//
// AND THE MODE CLOSES, at the first line past the last refusal, for the reason
// both siblings state: this replaces the very state the frozen now side was
// measured against.
bool GuiInputHandler::load_history_local_entry_in_place(std::size_t member) {
    // The mode is the route's precondition — the walk lives on it, and the close
    // below is part of the act. The source test is the routing's own fact
    // restated defensively: confirm_load_in_place sends only Local-tab
    // members here.
    if (!app.history_mode.active) return false;
    if (app.history_mode.source != GuiHistoryWalkSource::Local) return false;

    // THE WHOLE VALIDATION: the index names a member of the walk.
    const std::size_t count = app.history_mode.local.entry_count();

    // THE WALK'S OWN ANSWER IS THE SECOND HALF OF THE GATE. It is empty only for
    // an UNBOUND walk or a stack shorter than its capture (the blank-lane state,
    // which a live Local tab cannot reach — the mode's entry binds the walk and
    // the allowlist refuses the chord on an empty one), so this is the
    // unreachable arm stated rather than assumed, refusing in the same shape an
    // out-of-range index does.
    std::optional<GuiHistoryLocalWalk::MemberState> state;
    if (member < count) state = app.history_mode.local.member_state(member);
    if (!state) {
        // THE MEMBER IS NAMED BY THE WALK, NOT BY A NUMBER THE USER TYPED:
        // no number is typed, so an index past the end has no displayed
        // number to quote and the refusal says what is true of it — the walk
        // does not carry it.
        std::fprintf(stderr,
            "warptempo_gui: Load in place refused: the local history walk has "
            "no member at index %zu (%zu members)\n", member, count);
        notifications.notify(
            AppState::NotificationClass::Normal,
            "Load in place refused: that history entry is not in the walk");
        return false;
    }

    // THE MEMBER'S NUMBER IS READ WHILE THE WALK STILL STANDS — the close
    // below resets HistoryMode whole, and member_number counts against the
    // walk's own member count — and it is used by the stderr line at the tail,
    // which runs long after that close. The stderr line is a diagnostic and
    // keeps the number; the interface names a local state by its signed
    // distance from the save (member_label, app_state.h). One owner for the
    // number, here as everywhere (member_number, app_state.h).
    const std::size_t number = app.history_mode.member_number(member);

    // COPIED BEFORE ANYTHING IS WRITTEN (see the header): the pointers name the
    // live stores themselves on the identity load, and the close below ends the
    // visit they are valid for.
    std::vector<GuiWarpMarker>       src_warp   = *state->warp_markers;
    std::vector<GuiPhaseResetMarker> src_phase_resets =
        *state->phase_reset_markers;
    EngineSettings                   src_engine = *state->engine_settings;

    // Every input is in hand and valid; nothing below refuses.

    // NOT a modal open, so NOT the modal-open owner's business — the standalone
    // mutator's own self-guard, exactly as both siblings spell it. The history
    // picker's open already froze playback through that owner on the keyboard
    // route; stopping again here keeps the mutator correct from any caller.
    playback_lifecycle.stop_playback_if_playing();

    // THE MODE ENDS HERE, on the first line past the last refusal and before the
    // first store write — the family's placement. It also drops the walk the
    // state was read out of, which is why the copies are above it, AND it is
    // what keeps this act inside the walk's frozen-timeline premise: the push
    // below happens with no visit standing, so the entry it adds is not one any
    // walk had captured. THE VIEW'S LANE IS CAPTURED AHEAD OF IT and handed to
    // the apply below, the commit sibling's line and for its reason.
    const std::shared_ptr<FlagLaneInk> lane_outgoing = capture_flag_lane(app);
    close_history_mode(/*lane_moves=*/false);

    // THE APPLY IS THE ONE OWNER'S (apply_recipe_in_place), the same body both
    // siblings hand their three pieces to: the outgoing snapshot, both store
    // replacements, the selection clear, the ONE cross-file undo entry, the
    // bpm scratch wipe (a statement over a set already at its defaults; the
    // snapshot's own iteration brackets ride in untouched, as a restore's do,
    // and neither sweep-mode bit moves — the record at the body), the engine
    // block, the displayed target basis reset, the landing as a redo of the
    // entry (the re-land, the selection, the land and the camera), the lane's
    // motion from the lane handed in, and the sync / invalidate / trigger
    // tail. What is left below is this act's own.
    //
    // THE SHARED BODY'S RE-LAND AND BASIS RESET ARE CORRECT FOR THIS ACT TOO,
    // not a cost of sharing: a wholesale store replace can move the ACTIVE
    // domain's total under a resting cursor whatever the three pieces came
    // from, so the playhead's re-land across the re-warp and the cold
    // displayed target basis belong to every recipe apply — a timeline
    // state's included.
    apply_recipe_in_place(std::move(src_warp), std::move(src_phase_resets),
                          src_engine, lane_outgoing);

    // NO tmp/ WIPE and NO DISK WRITE of any kind: this act moved state that
    // was already in memory from one place in memory to another.
    std::fprintf(stderr,
        "warptempo_gui: load-in-place: Loaded local history entry %zu of %zu "
        "in place\n",
        number, count);
    gui.invalidate_region(0, 0, app.width, app.height);
    return true;
}

// Shared key route for EVERY keyboard-modal editor — all seven
// text_editor::Kind kinds: the settings editor, the trim preset's name
// editor, the BPM form's line editor, a dropped file's new project's name and
// a project's new name (all five on the settings editor's buffer), and the
// marker lane's flag
// editor and iteration bound editor.
// All spell ONE modal contract: the on_key gate (modal_editor_key_blocked)
// admits only the editor's own keys, Esc and Enter — NO HATCH (2026-10-25),
// every other chord consumed at the gate — so a NotConsumed key here is
// swallowed and this route answers true for every key. A DIALOG'S BACK (or a
// tap outside it) is the dialog's own dismissal: EditorSurface's cancel
// listener sends EditorCancel with the dialog's session, whose door reaches
// this route as Escape, the cancel. THE ACTIVITY'S CLOSE (on_window_close,
// the platform's finish) is another road, which tears a standing editor down
// uncommitted on its own step (close_modal_editors_no_commit). Every editor's veil swallows every roster
// press, so the editor's own commands (input_ui_commands.cpp) are the one
// producer of the keys this route sees.
//
// NO KEY COMPLETES ANYTHING (architect 2026-12-03: "remove all autocomplete
// from text input"): the field is the system's, its keyboard the system's,
// and Cancel is the road back to the value the editor opened on.
//
// EVERY KEY IS THE EDITOR'S OWN (text_editor::handle_key): Enter the
// commit, Esc the cancel. Commit and cancel own their own invalidations.
bool GuiInputHandler::route_modal_editor_key(
        text_editor::State& ed, GuiKey key, GuiInputState mods,
        const std::function<void()>& commit,
        const std::function<void()>& cancel) {
    const auto action = text_editor::handle_key(ed, key, mods);
    if (action == text_editor::KeyAction::CommitRequested) {
        commit();
        return true;
    }
    if (action == text_editor::KeyAction::CancelRequested) {
        cancel();
        return true;
    }
    // (The activity's close over a standing editor tears it down
    // uncommitted on the close road itself — GuiPrompt::request_close,
    // through close_modal_editors_no_commit — and asks the unsaved-work
    // question.)
    return true;  // modal: swallow
}

// WHAT CLOSES BEFORE THE QUIT QUESTION, the editors' half — the contract and
// the one caller are at the declaration (input_handler.h).
//
// THE SETTINGS EDITOR'S TEARDOWN HERE REOPENS NO PAGE, LIST OR FORM: its
// return to the settings page, the trim presets list, the BPM form or the
// projects page is the editor's key route's (handle_settings_editor_key),
// which this road never passes, an exit having nothing to return to (and a
// project's rename abandoned here seats nothing: its reopen is seated only
// by its commit).
//
// THE STEP LIVES ON THE CLOSE ROAD (2026-08-28): the PLATFORM'S CLOSE (Back)
// arrives with no key at all (main.cpp's set_on_close), so a closer on the
// key route would leave a standing editor alive beneath the unsaved-work
// question and back on screen at Cancel. One road, one closer, the render
// player's own close's argument exactly.
//
// EACH EDITOR IS ABANDONED THROUGH ITS OWN EXIT BODY, never through a second
// spelling of what abandoning means: those bodies own their damage and their
// is_active guards, so the
// chain is a no-op when nothing stands. THE PICKER IS NOT AN EDITOR and is
// not here: the close road's exit takes it down through close_picker beside
// the player's line, one close body each (a reopen asked from the picker, a
// row's pick or the open project's rename, leaves it standing under its
// question, GuiPrompt::request_close; the revert is asked over the main page
// and meets no picker).
void GuiInputHandler::close_modal_editors_no_commit() {
    flag_editor.exit_top_flag_edit_no_commit();
    // A DROPPED FILE'S NAME'S EDITOR IS ABANDONED BY ITS OWN EXIT BODY, the
    // drop's end with it (cancel_drop_name), so no descriptor outlives the
    // editor that named it.
    if (text_editor::is_active(app.settings_editor) &&
        app.settings_editor.kind == text_editor::Kind::ProjectName)
        cancel_drop_name();
    settings_editor.exit_no_commit();
    // THE BPM MODE GOES WITH ITS FORM (architect 2026-10-29): the mode is
    // exactly the form's session — the form standing, which the close road
    // took down one line earlier through close_picker, or its line editor,
    // just abandoned above — so mode-without-form stays unreachable. The
    // exit is the mode's one off-chokepoint and a no-op with the mode down.
    flag_editor.exit_bpm_mode();
}

// -- THE PICKER (the contract is at the declaration) --------------------------
//
// The openers, the list builders and the open acts of the picker's contents
// (AppState::FolderOverlay::Owner, their one enumeration: the project
// picker, the settings page, whose rows for the keys with a value list open
// that key's value list, the trim presets list and the BPM form here; the
// add score list, which no key opens, at THE DROP below, its rows
// build_project_rows'), and the machinery every content shares: the
// highlight, the close and the key router.

// The Open project picker's opener. Every guard returns without touching
// playback (a refused open makes no stop of this body's own); the shared
// modal stop runs only once the picker is definitely opening. A KEY'S PRESS
// HAS STOPPED AT THE KEY'S DOOR ALREADY, refused or not (the stop rule,
// playback_lifecycle.h), so the body's gate is what a road that is no key's
// press meets (the canvas's, the car's). TWO ROADS
// REACH IT and both are the same chord: Ctrl+O's own dispatch arm in on_key
// and the chrome's Open Project key, whose tap dispatches that
// chord through on_key (its face at redesign_button_enabled). The guards
// below serve both — the prompt, the standing picker and the loading
// refusals, which the key road meets earlier too. A THIRD CALLER, THE
// RENAME'S RETURN (handle_settings_editor_key, architect 2026-12-09), hands
// over `return_seat`, the name the page comes back lit on; it runs on a
// closed editor with no prompt or picker standing, so the guards pass.
void GuiInputHandler::open_project_picker(
        std::optional<std::string_view> return_seat) {
    // A PROMPT IS SILENT: it VEILS everything and is itself the answer on
    // screen. No editor arm is needed: every editor is a modal, its veil
    // swallowing the Open Project key's press and its key gate Ctrl+O.
    if (app.prompt.active) return;
    // THE `h` HISTORY VIEW ADMITS IT (architect 2026-08-29, "admit both";
    // Ctrl+O is on the mode's allowlist): TEARING THE VIEW DOWN IS WHAT A
    // REOPEN DOES to everything. The picker stands OVER the view (its router
    // runs ahead of the mode's gate in on_key, its veil consumes the view's
    // presses, and its Material page covers the canvas, PickerSettingsSurface.java), a
    // Cancel leaves the view exactly as it stood — this view owns no
    // navigation state — and a successful open reaches the reopen through
    // the one close request, whose teardown joins the prefetch and the commit
    // worker with everything else per project. What the act refuses in here
    // is what it refuses everywhere: a publishing checkpoint, at
    // open_project_commit.
    // THE RENDER PLAYER HAS NO ARM HERE: this act cannot be reached under it,
    // Ctrl+O being consumed by route_render_player_key's catch-all (the
    // player's whole vocabulary is its router's), so the two modes never
    // stand together.
    // A STANDING PICKER IS SILENT: the picker IS this act, so a second
    // Open project over one asks for what is already on screen — the settings
    // editor's own already-open silence, and a one-dimensional refusal at the
    // state it refuses on. Its key road answers earlier (route_picker_key
    // answers Ctrl+O with the picker's close, and the Open Project key's tap
    // under the panel is that chord), so this arm is the opener's own shape
    // (the gate lives with the act it refuses) rather than a road anything
    // takes.
    if (picker_active()) return;
    // A LOAD IN FLIGHT REFUSES; A SESSION WITH NO PROJECT DOES NOT (architect
    // 2026-12-09; no_project_at_rest, app_state.h, whose list this door
    // heads): the page needs no piece — its rows are the projects path's
    // folders, none lit with none open, and the stop below finds nothing
    // playing.
    if (app.loading) return;

    playback_lifecycle.stop_playback_for_modal_open();
    app.picker.active  = true;
    app.picker.session = text_editor::next_session_id();
    // THE BAND RISES WITH THE PICKER and IS its whole state: the rows and
    // the highlight, nothing beside them — no field and no keyboard, the
    // architect's "neither use needs typing" (2026-08-28).
    build_project_rows(AppState::FolderOverlay::Owner::ProjectPicker);
    // THE RENAME'S RETURN IS SEATED BY NAME (the presets' THE HIGHLIGHT
    // FOLLOWS, commit_trim_preset_name's return): the renamed row wherever
    // the order put it, or the row the editor was opened over — never the
    // open project's seat build_project_rows took, which a rename of
    // another row would leave lit.
    if (return_seat) {
        int seat = -1;
        const auto& rows = app.folder_overlay.rows;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            if (rows[i].name == *return_seat) {
                seat = static_cast<int>(i);
                break;
            }
        }
        (void)folder_overlay::set_highlight(app, seat);
    }
    // A modal OPEN damages the whole window (the settings opener carries the
    // rule).
    viewport.invalidate_all();
}

void GuiInputHandler::build_project_rows(AppState::FolderOverlay::Owner owner) {
    AppState::FolderOverlay& ov = app.folder_overlay;
    ov       = AppState::FolderOverlay{};
    ov.owner = owner;
    // ONE LIST, AND THIS BODY IS ITS ONE OWNER (the project picker's and the
    // add score list's, architect 2026-12-08): the folder names under
    // projects_path are enumerated here (in the model's own order,
    // project_model.h), filtered by the model (resolve_project), and the
    // survivors become the band's ROWS. A row that would refuse at the open
    // is not a row, so the band and the act AGREE BY CONSTRUCTION: an invalid
    // folder simply does not show up (architect 2026-08-28). THE NAME GRAMMAR
    // IS NOT ASKED HERE: is_last_project_name (device_config.h) is the
    // ENUMERATION's own membership rule — a folder the device config
    // cannot name is not a project on any opening road — so the walk this
    // loop reads has already
    // dropped those names, and a second copy of the test here would be a
    // duplicate predicate with no producer of its own. The act's remaining
    // arms are not filters either: the same-project no-op is a legal answer
    // and the dry run reads the disk, which this walk does not re-do per row.
    // No `..` row and no folder inside a project: the picker's tree is one
    // level deep. BUILT AT THE OPEN AND NEVER KEPT FRESH — a project that
    // appears or vanishes while the picker stands shows at the next open.
    const std::filesystem::path root(app.device_config->projects_path);
    for (const std::string& name :
             enumerate_project_names(app.device_config->projects_path)) {
        const std::filesystem::path folder = root / name;
        if (!resolve_project(folder)) continue;
        AppState::FolderOverlayRow row;
        row.kind = AppState::FolderOverlayRow::Kind::Folder;
        row.name = name;
        row.path = folder;
        ov.rows.push_back(std::move(row));
    }
    // THE BAND OPENS ON THE CURRENT PROJECT — name to name on both sides, the
    // model's resolved folder name here and the same string assigned verbatim
    // by the field's one producer there (AppState::project_name). NO ROW LIT
    // when the open project is somehow not listed (a folder renamed under a
    // running session; a row is lit only where it reflects something,
    // folder_overlay.h's head), which the same-project no-op then simply
    // never takes.
    int current = -1;
    for (size_t i = 0; i < ov.rows.size(); ++i) {
        if (ov.rows[i].name == app.project_name) {
            current = static_cast<int>(i);
            break;
        }
    }
    // Seated: the open's landing (the chrome centers it, folder_overlay.h's
    // head; architect 2026-10-26).
    folder_overlay::set_highlight(app, current);
}

// THE OPEN ACT on row `index`. A publishing checkpoint refuses first, then
// validity through the project model, then the strict sidecar dry-run, each
// refusal a notification card with the picker still open; the project already
// open is a consumed no-op that closes it; and a project that passes reaches
// the reopen through the one close request, REOPEN-targeted.
// (THE CHECKPOINT SENTENCE is kCheckpointPublishing, notifications.h, where
// its readers are listed.)

void GuiInputHandler::open_project_commit(int index) {
    if (!app.picker.active) return;
    if (app.folder_overlay.owner !=
        AppState::FolderOverlay::Owner::ProjectPicker) return;
    const int n = static_cast<int>(app.folder_overlay.rows.size());
    if (index < 0 || index >= n) return;
    const std::string name =
        app.folder_overlay.rows[static_cast<size_t>(index)].name;

    // THE THREE REFUSALS BELOW ARE NOTIFICATION CARDS (2026-08-29), visible
    // in the `h` view like anywhere else, and the picker STAYS OPEN on every one of them, which is the answer the
    // user can act on: press another row, or Cancel. EACH IS A GuiFailure
    // (failure.h, 2026-09-02): the card raises the display clause and the
    // stderr line prints the diagnostic — the same words for the state
    // refusal and the project model's (which name folders and files, never
    // a path), and the FULL PATH where the dry run's clause names a file the
    // card names by the project's folder-and-file form.
    auto refuse = [&](const GuiFailure& failure) {
        std::fprintf(stderr, "warptempo_gui: Open project refused: %s\n",
                     failure.diagnostic.c_str());
        notifications.notify(AppState::NotificationClass::Normal,
                             failure.display);
    };

    // NOT WHILE A CHECKPOINT IS PUBLISHING (2026-08-29), bare `h`'s own
    // refusal one act over and in the same words. A reopen JOINS the commit
    // worker in the teardown (main.cpp's run_project) — and the teardown
    // forgets the completion fd first, so the worker's verdict never reaches
    // on_history_checkpoint_complete: a CommittedNotPushed or CommitFailed
    // would go to stderr alone, invisible on the tablet, with the critical
    // card that verdict owes the user never shown. The wait is seconds and
    // the bit falls by itself. THE PICKER STAYS OPEN, like its other two
    // refusals, so the answer is one card and another tap.
    if (app.history_checkpoint_in_flight) {
        refuse(plain_failure(kCheckpointPublishing));
        return;
    }

    // The row's name is ONE folder name by construction (the enumeration's own
    // membership rule, project_model.h), so the model is the first real test.
    const std::filesystem::path folder =
        std::filesystem::path(app.device_config->projects_path) / name;
    auto project = resolve_project(folder);
    if (!project) {
        refuse(plain_failure(project.error()));
        return;
    }
    if (project->name == app.project_name) {
        // Choosing the project that is open: nothing to reopen, the picker
        // simply closes. NAME TO NAME on both sides — the model's resolved
        // folder name here, and the same string assigned verbatim by the
        // field's one producer there (AppState::project_name) — so the no-op
        // cannot be missed by a link in the way of either spelling.
        //
        // AND IT IS SILENT (architect 2026-08-31): a benign one-dimensional
        // refusal already at its state says nothing — the picker opened
        // seated on the open project's row, so the row pressed is the one
        // its highlight named, one glance at one place.
        close_picker();
        return;
    }
    if (auto failure = source_load_dry_run(project->source)) {
        refuse(*failure);
        return;
    }

    // THE REOPEN. The chosen name is seated for gui_main's loop and the close
    // request runs with the REOPEN target — the unsaved-tab prompt exactly as
    // Back's when the tab is dirty, an immediate completion when it is
    // clean. THE PICKER STAYS STANDING UNDER ITS QUESTION (architect
    // 2026-10-25, the render player's precedent made one rule for the
    // overlays: an overlay stays standing under its own question, Cancel
    // returning to it, the affirmative ending it — the classes' record at
    // redesign_button_enabled's head): the question stands over the list
    // and owns the keys and the pointer ahead of the picker's router and
    // veil, and its Cancel finds the picker as it stood, its highlight
    // untouched: the lit row is still where the open or the page's walk
    // pair left it, since the tap that reached here seated nothing
    // (folder_overlay_highlight_row's project picker arm, architect
    // 2026-12-02), as every refusal above leaves it. THE
    // PICKER ENDS WITH ITS SESSION
    // WHEN THE REOPEN IS CERTAIN: a clean tab's immediate completion or the
    // question's Save / Discard asks the platform to stop run(), and the
    // picker's state — a member of the per-project AppState, built and
    // destroyed by main.cpp's run_project like the player's and every other
    // per-session posture — dies with that frame, so no close is spelled
    // here and none can carry into the next project's session. The prompt's
    // Cancel unseats the name (cancel_reopen_close, the REOPEN target's
    // Cancel, architect 2026-12-09: the open project's rename seated beside
    // it must not outlive its close); the loop reads it only after run()
    // returns, and run() returns for a reopen only through a request's own
    // completion. OVER THE `h` VIEW the question stands over
    // the picker over the view, and the view's own load question
    // (history_load_in_place, pending_load_member) is never beside it: no
    // opener runs under a standing prompt, and the view's `'` is the
    // picker's consumed nothing while the picker stands, so the two
    // questions cannot coexist.
    // A RUNNING RENDER IS KILLED WHERE THE REOPEN IS CERTAIN, not here: this
    // act only ASKS to close, and the question can be answered Cancel — a kill
    // spelled at the click would have taken a running sweep down for a reopen
    // that never happened. The teardown's own worker join kills it (main.cpp's
    // run_project), on the reopen road and the exit road alike, so both
    // completions kill exactly once and nothing here needs a kill of its own.
    app.reopen_project = project->name;
    prompt.request_close(GuiCloseTarget::Reopen);
}

// -- THE PROJECTS PAGE'S DELETE (architect 2026-12-08; the contract is at the
//    declaration, input_handler.h's THE PICKER) -----------------------------

// THE PAGE'S FACES (the contract is at the declaration, app_state.h).
bool projects_button_enabled(const AppState& a,
                             AppState::ProjectsButtonAct act) {
    using Act = AppState::ProjectsButtonAct;
    const AppState::FolderOverlay& ov = a.folder_overlay;
    switch (act) {
        case Act::HighlightDown:
            return folder_overlay::move_highlight_actionable(ov, +1);
        case Act::HighlightUp:
            return folder_overlay::move_highlight_actionable(ov, -1);
        case Act::Rename:
        case Act::Delete: {
            const int h = ov.highlight_row;
            return h >= 0 && h < static_cast<int>(ov.rows.size());
        }
        case Act::None:
            return false;
    }
    return false;
}

void GuiInputHandler::projects_delete() {
    if (!app.picker.active || app.prompt.active) return;
    AppState::FolderOverlay& ov = app.folder_overlay;
    if (ov.owner != AppState::FolderOverlay::Owner::ProjectPicker) return;
    // THE BUTTON'S OWN PREDICATE, stated once more at the act: the OverlayAct
    // door has already dropped a command on a button the live plan greys.
    if (!projects_button_enabled(app, AppState::ProjectsButtonAct::Delete))
        return;
    const std::string& name =
        ov.rows[static_cast<size_t>(ov.highlight_row)].name;
    if (name == app.project_name && app.history_checkpoint_in_flight) {
        std::fprintf(stderr, "warptempo_gui: Delete project refused: %s\n",
                     kCheckpointPublishing);
        notifications.notify(AppState::NotificationClass::Normal,
                             kCheckpointPublishing);
        return;
    }
    ov.project_pending = ov.highlight_row;
    // THE QUESTION NAMES THE PROJECT, single-quoted and spelled raw, the
    // render player's delete's words. Cancel / Delete, the affirmative last
    // (PromptState's fact (i)).
    app.prompt.present("Delete '" + name + "'?", kPromptCancelDelete,
                       DialogTrigger::PROJECT_DELETE_CONFIRM);
    viewport.invalidate_all();
}

void GuiInputHandler::confirm_project_delete() {
    AppState::FolderOverlay& ov = app.folder_overlay;
    const int index = ov.project_pending;
    ov.project_pending = -1;
    if (!app.picker.active ||
        ov.owner != AppState::FolderOverlay::Owner::ProjectPicker)
        return;
    const int n = static_cast<int>(ov.rows.size());
    if (index < 0 || index >= n) return;
    const std::string name = ov.rows[static_cast<size_t>(index)].name;
    const std::filesystem::path projects_path(app.device_config->projects_path);

    if (name == app.project_name) {
        // THE PROJECT TO OPEN IN ITS PLACE: the first listed row past the
        // model's and the dry run's tests, open_project_commit's two; NONE
        // where no other row passes them, and the app then stands with no
        // project (architect 2026-12-09; no_project_at_rest, app_state.h).
        std::optional<std::string> next;
        for (const AppState::FolderOverlayRow& row : ov.rows) {
            if (row.name == name) continue;
            auto project = resolve_project(projects_path / row.name);
            if (!project) {
                std::fprintf(stderr,
                             "warptempo_gui: Delete project passed over "
                             "'%s': %s\n",
                             row.name.c_str(), project.error().c_str());
                continue;
            }
            if (auto failure = source_load_dry_run(project->source)) {
                std::fprintf(stderr,
                             "warptempo_gui: Delete project passed over "
                             "'%s': %s\n",
                             row.name.c_str(), failure->diagnostic.c_str());
                continue;
            }
            next = project->name;
            break;
        }
        // THE REOPEN WITH THE REMOVAL SEATED, nothing asked and nothing
        // saved (the declaration's); the page ends with the session. THE
        // NAME IS WRITTEN EITHER WAY, empty for none: an earlier Revert
        // whose question was answered Cancel may have left a name seated
        // (AppState::reopen_project), and this reopen must not carry it.
        app.reopen_project         = next ? *next : std::string();
        app.reopen_deletes_project = name;
        if (next) {
            std::fprintf(stderr,
                         "warptempo_gui: deleting the open project '%s', "
                         "opening '%s'\n",
                         name.c_str(), next->c_str());
        } else {
            std::fprintf(stderr,
                         "warptempo_gui: deleting the open project '%s', "
                         "no other project to open\n",
                         name.c_str());
        }
        prompt.request_close(GuiCloseTarget::Reopen, /*question_asked=*/true);
        return;
    }

    // A PROJECT THAT IS NOT OPEN, removed here. Nothing of the open piece
    // lies in it: its score is its own `score/` (score_folder_of; architect
    // 2026-12-09, no key names another project's).
    if (auto failure = remove_project_folder(projects_path, name)) {
        std::fprintf(stderr, "warptempo_gui: %s\n", failure->c_str());
        notifications.notify(AppState::NotificationClass::Critical,
                             "Could not delete '" + name + "'");
    } else {
        std::fprintf(stderr, "warptempo_gui: deleted the project '%s'\n",
                     name.c_str());
    }
    // AFTER EVERY DELETE NO ROW IS LIT (folder_overlay.h's head; architect
    // 2026-11-27: "None"): the listing rebuilt, the open project's seat
    // undone. The chrome keeps the page's scroll where the rows allow.
    build_project_rows(AppState::FolderOverlay::Owner::ProjectPicker);
    (void)folder_overlay::set_highlight(app, -1);
    viewport.invalidate_all();
}

void GuiInputHandler::cancel_project_delete() {
    app.folder_overlay.project_pending = -1;
}

// -- THE PROJECTS PAGE'S RENAME (architect 2026-12-09; the contract is at the
//    declaration, input_handler.h's THE PICKER) -----------------------------

// RENAME: the name editor on the lit row (the declaration's contract). The
// greyed button's road is silent — run_overlay_button drops a command on a
// button the live plan greys — so this guard is the button's own predicate,
// stated once more at the act (projects_delete's shape).
void GuiInputHandler::projects_rename() {
    if (!app.picker.active || app.prompt.active) return;
    const AppState::FolderOverlay& ov = app.folder_overlay;
    if (ov.owner != AppState::FolderOverlay::Owner::ProjectPicker) return;
    if (!projects_button_enabled(app, AppState::ProjectsButtonAct::Rename))
        return;
    const std::string& name =
        ov.rows[static_cast<size_t>(ov.highlight_row)].name;
    // THE OPEN PROJECT'S RENAME ENDS THE SESSION, whose teardown would lose
    // the commit worker's verdict: Delete's refusal, in its words. No
    // checkpoint can start while the editor stands (the roster greyed
    // whole), so the commit asks it no more.
    if (name == app.project_name && app.history_checkpoint_in_flight) {
        std::fprintf(stderr, "warptempo_gui: Rename project refused: %s\n",
                     kCheckpointPublishing);
        notifications.notify(AppState::NotificationClass::Normal,
                             kCheckpointPublishing);
        return;
    }
    open_project_rename_editor();
}

// THE NAME EDITOR'S OPEN (the declaration's contract), the trim preset's
// name editor's open for Rename (open_trim_preset_name_editor): the lit
// row's name kept, the page closed, the editor entered holding the name.
// The editor's modal stop is a no-op, playback stopped at the page's open;
// it is spelled for the opener's shape.
void GuiInputHandler::open_project_rename_editor() {
    const AppState::FolderOverlay& ov = app.folder_overlay;
    project_rename_seat_ =
        ov.rows[static_cast<size_t>(ov.highlight_row)].name;
    project_rename_closes_ = false;
    // THE SUB-PAGE'S LIST'S OPENER (AppState::value_page): the projects
    // page, its OPEN key lit under the editor.
    seat_value_page();
    close_picker();
    playback_lifecycle.stop_playback_for_modal_open();
    text_editor::enter(app.settings_editor,
                       /*target=*/0,
                       /*initial_pending=*/"",
                       text_editor::Kind::ProjectRename);
    // THE PREFILL IS THE ROW'S NAME, landing as the presets' Rename's does:
    // through the one incoming filter into the empty entry, then selected
    // whole, the caret at its end (text_editor::select_whole_text).
    (void)text_editor::replace_selection(app.settings_editor,
                                         project_rename_seat_);
    text_editor::select_whole_text(app.settings_editor);
    // A MODAL OPEN damages the whole window (the settings editor's open
    // carries the rule).
    viewport.invalidate_all();
}

// THE NAME EDITOR'S COMMIT (the declaration's contract, its order). The
// refusal is the drop's name's shape (commit_drop_name): the editor standing
// as it was, one composed sentence on stderr and the card, which the editor
// door seats on the field's own error line (GuiInputHandler::on_ui_command).
void GuiInputHandler::commit_project_rename() {
    if (!text_editor::is_active(app.settings_editor) ||
        app.settings_editor.kind != text_editor::Kind::ProjectRename)
        return;
    const std::string name = app.settings_editor.pending;
    const std::string from = project_rename_seat_;
    // THE SAME NAME BACK IS NO CHANGE (the presets' rule,
    // commit_trim_preset_name): nothing judged or written, the return seated
    // on the row.
    if (name == from) {
        text_editor::deactivate(app.settings_editor);
        return;
    }
    const auto reject = [&](const std::string& reason) {
        const std::string refusal = "Project name rejected: " + reason;
        std::fprintf(stderr, "warptempo_gui: %s\n", refusal.c_str());
        notifications.notify(AppState::NotificationClass::Normal, refusal);
    };
    // THE DROP'S NAME'S TWO TESTS, in its words.
    if (auto why = project_name_refusal(name)) {
        reject(*why);
        return;
    }
    if (name == kDropStagingName) {
        reject("the name is '" + name + "'");
        return;
    }
    const std::filesystem::path projects_path(
        app.device_config->projects_path);
    const std::filesystem::path folder = projects_path / name;
    // A TAKEN NAME IS REFUSED (architect 2026-12-09: "reject if name already
    // exists"), by THE STORAGE'S OWN ANSWER as the drop asks it: anything at
    // the name, whatever its shape (the link itself, never its target), a
    // listed project or not, THE FOLDER ITSELF INCLUDED: on a storage that
    // folds case, a change of case alone finds the folder itself at the new
    // name and is refused as a taken name, the storage's own answer
    // (measured on the tablet 2026-12-09: its rename of a name onto its own
    // other case answers success and changes nothing).
    std::error_code ec;
    const std::filesystem::file_status status =
        std::filesystem::symlink_status(folder, ec);
    if (status.type() != std::filesystem::file_type::not_found) {
        if (ec) {
            std::fprintf(stderr,
                         "warptempo_gui: could not ask the storage of '%s': "
                         "%s\n",
                         folder.string().c_str(), ec.message().c_str());
            reject("the storage cannot hold the name");
            return;
        }
        reject("a project named '" + name + "' exists");
        return;
    }
    // A PROJECT THAT IS NOT OPEN, renamed here: THE RENAME IS THE STORAGE'S
    // ANSWER, a refusal of it the editor's ("the storage cannot hold the
    // name", the system's words on stderr). On success the return lights
    // the renamed row (project_rename_seat_, read by the return).
    if (from != app.project_name) {
        if (auto failure = rename_project_folder(projects_path, from, name)) {
            std::fprintf(stderr, "warptempo_gui: %s\n", failure->c_str());
            reject("the storage cannot hold the name");
            return;
        }
        std::fprintf(stderr,
                     "warptempo_gui: renamed the project '%s' to '%s'\n",
                     from.c_str(), name.c_str());
        project_rename_seat_ = name;
        text_editor::deactivate(app.settings_editor);
        return;
    }
    // THE OPEN PROJECT: ASK THE STORAGE ITSELF whether it can carry the new
    // name — the drop's probe, the folder made and removed again — before
    // the session is asked to end.
    ec.clear();
    std::filesystem::create_directory(folder, ec);
    if (ec) {
        std::fprintf(stderr,
                     "warptempo_gui: could not create '%s': %s\n",
                     folder.string().c_str(), ec.message().c_str());
        reject("the storage cannot hold the name");
        return;
    }
    // A folder that will not go again is a stderr line and no refusal: the
    // storage carried the name (commit_drop_name's own rule).
    std::filesystem::remove(folder, ec);
    if (ec) {
        std::fprintf(stderr,
                     "warptempo_gui: could not remove '%s' again: %s\n",
                     folder.string().c_str(), ec.message().c_str());
    }
    // THE REOPEN WITH THE RENAME SEATED (AppState::reopen_renames_project:
    // seated here alone, unseated by the question's Cancel). The editor
    // closes and the return asks the close once the page is back under it
    // (handle_settings_editor_key): the question stands over the page, never
    // with the editor.
    app.reopen_project         = name;
    app.reopen_renames_project = from;
    project_rename_closes_     = true;
    // THE LINE SAYS WHAT IS TRUE NOW: the rename is asked of the close, which
    // the question may still cancel; the loop's own line reports the act.
    std::fprintf(stderr,
                 "warptempo_gui: asking the close to rename the open project "
                 "'%s' to '%s'\n",
                 from.c_str(), name.c_str());
    text_editor::deactivate(app.settings_editor);
}

void GuiInputHandler::cancel_reopen_close() {
    app.reopen_project.clear();
    app.reopen_renames_project.clear();
}

// -- THE SETTINGS PAGE (architect 2026-10-28; the contract is at the
//    declaration) ---------------------------------------------------------------
//
// The picker's second content: the opener, its list and its open act. The
// highlight, the close and the key router are the picker's shared machinery
// below.

// THE OPENER — bare `;`, and the Settings key's tap, which
// dispatches that chord, both with no seat key (no row lit, the listing at
// its top); and THE LINE EDITOR'S RETURN, seated on the key the editor was
// opened from (handle_settings_editor_key, architect 2026-10-28). The
// project picker's own guards, for its reasons: a prompt veils everything, a
// standing picker is what is already on screen (its router answers `;` with
// the close before this body is reached), and a load has no window to paint
// a page into. THE OPEN STOPS A LIVE PLAY, AS EVERY OVERLAY'S DOES
// (architect 2026-12-30, SETTINGS IS NO EXCEPTION: the shared modal stop,
// past the guards, the decision table and his words at
// GuiPlaybackLifecycle::stop_playback_for_modal_open), so the playback trim
// its slider sets is set at rest. Behind the Settings key's door the stop
// finds nothing playing, and on the line editor's return it rides the stop
// the editor's open took; the value list's return is a rebuild under the
// page's standing session and spells none. A DROPPED STREAM IS BROUGHT BACK HERE, ahead of the rows (architect
// 2026-12-29; GuiPlayback::reopen_dropped_stream, the rule: a stream that
// stands is left alone, a released one stays closed), so the slider's row
// meets the output connected now. A
// SESSION WITH NO PROJECT OPENS IT (architect 2026-12-09; no_project_at_rest,
// app_state.h, the list's second member): the device's keys need no piece,
// and the page then lists them alone (build_settings_page_rows).
void GuiInputHandler::open_settings_page(std::string_view seat_key) {
    if (app.prompt.active) return;
    if (picker_active()) return;
    if (app.loading) return;

    playback_lifecycle.stop_playback_for_modal_open();
    playback.reopen_dropped_stream();
    app.picker.active  = true;
    app.picker.session = text_editor::next_session_id();
    build_settings_page_rows(seat_key);
    viewport.invalidate_all();
}

// THE LIST: kSettingsEditorKeys exactly, the device's four (architect
// 2026-10-28: the per-tab keys and every key with a GUI lever stay off —
// "I won't set it manually"; the sticky lamps, shown and edited on their
// own keys, too — the main-page rule; 2026-12-09, A SETTING THAT EXISTS
// HAS ITS ROW, settings_editor.h) AND the piece's two, the two the BPM key
// writes, `scale` and `bpm`, listed
// as DISABLED rows (architect 2026-10-29: "bpm and scale should be viewable
// but disabled. they are useful for notes"); the device keys first and the
// piece rows after (the order he verified), these in the settings file's
// order (kSettingsPagePieceKeys, settings_editor.h), NO TITLE ROW OVER
// EITHER (architect 2026-11-22: "the user is expected to have expert
// knowledge"). Every key's text is ITS `key=value` LINE
// (GuiSettingsEditor::setting_line, the recall's one owner), an editable
// key's on a Plain row — or, for a key with a slider
// (settings_key_has_slider, architect 2026-12-29), on a Slider row, inert
// to the tap, its slider its one act (settings_page_slide), whose line is
// the value of the output the stream stands on and not the key's whole list
// (spell_slider_row) — a disabled
// one's on an inert Disabled row, which is
// never seated and opens nothing (folder_overlay::row_is_inert). THE SEAT is
// `seat_key`'s row — a value list's return (return_to_settings_page) seats
// the key it was showing, the line editor's return (open_settings_page from
// handle_settings_editor_key) the key it was opened with — and, with no seat
// key (`;` and the Settings key), NONE, the listing at its top (a row is lit only
// where it reflects something, folder_overlay.h's head, architect
// 2026-11-27); either through the one set_highlight, a lit row landing
// centered as far as the listing's ends allow (the chrome's,
// folder_overlay.h's head).
// IN A SESSION WITH NO PROJECT THE PIECE'S ROWS ARE ABSENT (architect
// 2026-12-09; no_project_at_rest, app_state.h, the state's one statement):
// the listing is the device's keys alone, which need no piece. ABSENT, NOT
// DISABLED: a disabled row still shows its `key=value` line, and with no
// piece that value would be no piece's (a fresh set's defaults), where the
// page's two disabled rows over a piece show that piece's own `scale` and
// `bpm`; and with no row there is no road to a sidecar's key, so nothing of
// this page can write a settings file for no piece.
void GuiInputHandler::build_settings_page_rows(std::string_view seat_key) {
    AppState::FolderOverlay& ov = app.folder_overlay;
    ov       = AppState::FolderOverlay{};
    ov.owner = AppState::FolderOverlay::Owner::SettingsPage;
    int seat = -1;
    const auto add = [&](const char* key) {
        const bool editable = is_settings_editor_key(key);
        if (editable && !seat_key.empty() && seat_key == key)
            seat = static_cast<int>(ov.rows.size());
        AppState::FolderOverlayRow row;
        row.kind = !editable ? AppState::FolderOverlayRow::Kind::Disabled
                   : settings_key_has_slider(key)
                       ? AppState::FolderOverlayRow::Kind::Slider
                       : AppState::FolderOverlayRow::Kind::Plain;
        row.name = settings_editor.setting_line(key);
        ov.rows.push_back(std::move(row));
    };
    for (const SettingsEditorKey& k : kSettingsEditorKeys) add(k.key);
    ov.trim_output = playback.output_key();
    spell_slider_row();
    if (!no_project_at_rest(app))
        for (const char* key : kSettingsPagePieceKeys) add(key);
    folder_overlay::set_highlight(app, seat);
}

// THE RETURN FROM A VALUE LIST (architect 2026-10-28: "the cancel
// button should return to the main setup panel … otherwise it's assumed i
// am editing one key only. setting a value should also return to the main
// page"): the list is a SUB-PAGE of the settings page. Its two roads —
// Cancel (the OverlayAct door, run_overlay_button) and a value's commit
// (value_list_commit's tail) — both land here: THE PAGE'S
// ROWS ARE REBUILT under the SAME picker session (no new session, the
// Settings key lit throughout; nothing plays under the page, whose open
// stopped), SEATED ON `seat_key`'s ROW,
// the key the list was showing, whose text is its line as it now stands.
// The way out of the whole panel is the opener's, bare `;` and the Settings
// key's tap (route_picker_key). The key is taken by value: the rebuild
// resets the overlay that holds the list's own `value_key`.
void GuiInputHandler::return_to_settings_page(std::string seat_key) {
    if (!app.picker.active) return;
    if (app.folder_overlay.owner !=
        AppState::FolderOverlay::Owner::ValueList) return;
    build_settings_page_rows(seat_key);
    viewport.invalidate_all();
}

// THE OPEN ACT on row `index` — the row's tap (the RowTap door), its one
// road (no Enter reaches a row). AN INERT ROW OPENS
// NOTHING (its tap never reaches here and the highlight never stands on
// it; the guard states the rule). THE ROW'S KEY is its line's text up to the
// first `=` (a key carries none). On the row of a key with a value list
// (settings_key_has_value_list, kSettingsValueListKeys) THAT KEY'S VALUE
// LIST IS SWAPPED IN,
// in place, under this same picker session (build_value_list_rows), a
// sub-page whose commit and Cancel return to this page
// (return_to_settings_page); the list's swap-in spells no stop, being the
// page's own sub-page over nothing playing (the decision table at
// GuiPlaybackLifecycle::stop_playback_for_modal_open). On every other row
// THE PAGE
// CLOSES (close_picker — an overlay and an editor never both stand, and the
// editor is a modal that takes the page's place)
// AND THE SETTINGS EDITOR
// OPENS ON THE ROW'S KEY, ITS ENTRY THE VALUE THE KEY HOLDS, selected whole,
// the caret at its end (GuiSettingsEditor::open; architect 2026-11-19: "One,
// agree." — the value alone; its label the key's name, editor_label,
// ui_snapshot.cpp, architect 2026-11-30), THE LINE
// EDITOR (architect 2026-11-20; the chrome's, 2026-11-29): its Enter and
// Esc reopen this page on the row's key
// (handle_settings_editor_key, architect 2026-10-28).
void GuiInputHandler::settings_page_commit(int index) {
    if (!app.picker.active) return;
    if (app.folder_overlay.owner !=
        AppState::FolderOverlay::Owner::SettingsPage) return;
    const int n = static_cast<int>(app.folder_overlay.rows.size());
    if (index < 0 || index >= n) return;
    if (folder_overlay::row_is_inert(app, index)) return;
    const std::string line =
        app.folder_overlay.rows[static_cast<size_t>(index)].name;
    const std::string key = line.substr(0, line.find('='));
    if (settings_key_has_value_list(key)) {
        build_value_list_rows(key);
        viewport.invalidate_all();
        return;
    }
    // THE SUB-PAGE'S LIST'S OPENER (AppState::value_page): the settings
    // page.
    seat_value_page();
    close_picker();
    settings_editor.open(key);
}

// THE SLIDER ROW'S ACT (architect 2026-12-29; settings_editor.h's THE
// SLIDER KEYS; the contract at the declaration) — the RowSlide door's body,
// the slider's one road: row `index`'s handle on stop `stop` of the key's
// stops (settings_slider_stops, which turns the stop back into the key's
// word), held (`lift` false) or lifted. A ROW THAT IS NO SLIDER'S AND A STOP
// OFF THE LIST MEET SILENCE (a command names what its listing showed, so
// neither has a producer). HELD: the overlay's hold takes the row and the
// word (AppState::FolderOverlay::slider_hold) and NOTHING IS WRITTEN — the
// row's value line shows the word at the next publish and the tick hands the
// engine its gain (sounding_playback_trim_tenths), so the value the handle
// stands on is in force from the next tick (of several taken between two
// ticks, the last); NOTHING OF THE PROJECT'S SOUNDS UNDER THE PAGE (its open
// stopped, architect 2026-12-30), so the gain is set at rest and heard at
// the next play. LIFTED: the hold ends and the word is committed
// through the device keys' one body (GuiSettingsEditor::
// apply_device_setting: the live struct, THE CONFIG FILE'S ONE WRITE and
// only for a changed value, a
// failed write its card, no card on success; the value the key already
// holds the unchanged no-op), then the row's line is spelled anew from the
// config (spell_slider_row), IN PLACE UNDER THE LISTING IT STANDS IN: the rows are
// the same rows, so the page rebinds the one row and a second drag finds
// the same listing. THE TRIM IS THE ROW'S OUTPUT'S (AppState::FolderOverlay::
// trim_output): the lift writes that output's entry of the list and no other
// (settings_slider_commit_value), A GREYED ROW TAKES NO SLIDE (its slider is
// disabled, so a slide reaches it only from a model already behind), and an
// output that went away since the last tick is met first
// (follow_trim_output): nothing is held or written for it.
void GuiInputHandler::settings_page_slide(int index, int64_t stop, bool lift) {
    if (!app.picker.active) return;
    AppState::FolderOverlay& ov = app.folder_overlay;
    if (ov.owner != AppState::FolderOverlay::Owner::SettingsPage) return;
    if (follow_trim_output() || ov.trim_output.empty()) return;
    const int n = static_cast<int>(ov.rows.size());
    if (index < 0 || index >= n) return;
    const AppState::FolderOverlayRow& row = ov.rows[static_cast<size_t>(index)];
    if (row.kind != AppState::FolderOverlayRow::Kind::Slider) return;
    const std::string key = row.name.substr(0, row.name.find('='));
    const std::vector<std::string> stops = settings_slider_stops(key);
    if (stop < 0 || stop >= static_cast<int64_t>(stops.size())) return;
    const std::string& value = stops[static_cast<size_t>(stop)];
    if (!lift) {
        ov.slider_hold = AppState::FolderOverlay::SliderHold{index, value};
        return;
    }
    ov.slider_hold.reset();
    (void)settings_editor.apply_device_setting(
        key, settings_slider_commit_value(app, key, value));
    spell_slider_row();
}

// THE SLIDER ROW'S LINE (the contract at the declaration): the row the
// page's one slider key stands on, its line `key=value` with the value its
// output's own (settings_slider_value), `0.0` with no output, which is what
// sounds.
void GuiInputHandler::spell_slider_row() {
    for (AppState::FolderOverlayRow& row : app.folder_overlay.rows) {
        if (row.kind != AppState::FolderOverlayRow::Kind::Slider) continue;
        const std::string key = row.name.substr(0, row.name.find('='));
        row.name = key + "=" + settings_slider_value(app, key);
    }
}

// THE ROW FOLLOWS THE OUTPUT (the contract at the declaration). THE NEW
// LISTING IS WHAT KEEPS ONE OUTPUT'S HANDLE OFF ANOTHER'S TRIM: the pen may
// still be down on the old handle, or have taken it and sent nothing yet, and
// every command it goes on to send names the old listing.
bool GuiInputHandler::follow_trim_output() {
    AppState::FolderOverlay& ov = app.folder_overlay;
    if (ov.owner != AppState::FolderOverlay::Owner::SettingsPage) return false;
    std::string output = playback.output_key();
    if (output == ov.trim_output) return false;
    ov.slider_hold.reset();
    ov.listing     = text_editor::next_session_id();
    ov.trim_output = std::move(output);
    spell_slider_row();
    return true;
}

// -- THE VALUE LIST (architect 2026-10-25, 2026-10-28 for its keys;
//    the contract is at the declaration) -------------------------------------
//
// The picker's third content, the settings page's row for a key with a value
// list: its list and its open act. Its opener is that row
// (settings_page_commit), and every exit but the opener key's returns to
// that page (return_to_settings_page).

// THE LIST: the key's values (GuiSettingsEditor::value_choices, the
// domains' one owner), one Plain row per value, no title row,
// the row showing the value's text (settings_value_text: a beat word with
// its rate on the working panel as known at the list's open, any other
// value as spelled; made once here,
// so a period taken while the list stands shows at its next open, the
// stock single-choice dialog keeping the names it was built with) and its
// tap committing the
// value; the overlay
// records THE KEY (`value_key`), which the commit routes the value to. The
// band opens on THE LIVE VALUE — the row whose value is the key's current
// one (GuiSettingsEditor::setting_value, the writer's spelling, which every
// row value shares), seated by the one set_highlight and centered by the
// chrome (folder_overlay.h's head, architect 2026-10-26). Every listed key's live
// value is in its list by the load wall's own grammar, so its row is lit (a
// row is lit only where it reflects something, folder_overlay.h's head,
// architect 2026-11-27).
void GuiInputHandler::build_value_list_rows(const std::string& key) {
    AppState::FolderOverlay& ov = app.folder_overlay;
    ov           = AppState::FolderOverlay{};
    ov.owner     = AppState::FolderOverlay::Owner::ValueList;
    ov.value_key = key;
    const std::string live_value = settings_editor.setting_value(key);
    int live = -1;
    for (std::string& value : settings_editor.value_choices(key)) {
        if (value == live_value)
            live = static_cast<int>(ov.rows.size());
        AppState::FolderOverlayRow row;
        row.kind  = AppState::FolderOverlayRow::Kind::Plain;
        row.name  = settings_value_text(key, value);
        row.value = std::move(value);
        ov.rows.push_back(std::move(row));
    }
    folder_overlay::set_highlight(app, live);
}

// THE OPEN ACT on row `index` — the row's tap (the RowTap door), its one
// road (no Enter reaches a row): THE ROW'S VALUE IS
// COMMITTED AT ONCE through the device keys' one body for the listed key,
// `frame_beat` (GuiSettingsEditor::apply_device_setting — the grammar, the
// stored value and the device-config write, a failure carding as the line
// editor's; nothing on the canvas changes, the beat is the next launch's,
// seated by gui_main before the loop runs; the row already live is its
// unchanged no-op and commits nothing), THEN THE SETTINGS PAGE RETURNS
// whatever the outcome, seated on the key's row, its line now carrying the
// value (return_to_settings_page, architect 2026-10-28: "setting a value
// should also return to the main page"). No card on success (architect
// 2026-10-25): the answer on screen is the row's own text.
void GuiInputHandler::value_list_commit(int index) {
    if (!app.picker.active) return;
    if (app.folder_overlay.owner !=
        AppState::FolderOverlay::Owner::ValueList) return;
    const int n = static_cast<int>(app.folder_overlay.rows.size());
    if (index < 0 || index >= n) return;
    const std::string key = app.folder_overlay.value_key;
    const std::string value =
        app.folder_overlay.rows[static_cast<size_t>(index)].value;
    (void)settings_editor.apply_device_setting(key, value);
    return_to_settings_page(key);
}

// -- THE TRIM PRESETS LIST (architect 2026-10-28; the contract is at
//    the declaration) ---------------------------------------------------------
//
// The picker's fourth content: the opener, its rows, its open act (the
// apply), its controls row's three acts, the name editor's commit and the two
// confirmations' answers. The highlight, the close and the key router are the
// picker's shared machinery below.

// THE OPENER — bare `t` and the TRIM key's plain press, a FRESH OPEN
// (`return_seat` std::nullopt); and THE NAME EDITOR'S RETURN, handing over
// the seat it left (handle_settings_editor_key): a preset's name, or EMPTY
// FOR NONE — the list stood with no row lit when the editor opened and the
// Esc or a failed write brings it back so (no preset is named empty: the
// name grammar's first refusal). The project picker's own guards, for its
// reasons, and the shared modal stop once the open is certain. THE FILE IS
// READ HERE, at the list's open and nowhere else (trim_presets_file.h's three
// outcomes against the piece's frame count); the acts keep the overlay's copy
// and write it whole.
void GuiInputHandler::open_trim_presets(
        std::optional<std::string_view> return_seat) {
    if (app.prompt.active) return;
    // NOT IN SOURCE VIEW, silently (the trim is target view's, whole:
    // trim_stands_in_view, app_state.h, architect 2026-12-03): a PRESETS tap
    // the chrome showed live in target view can arrive after the switch to
    // source view and before the next publication (ui_snapshot_key_published_
    // live: the act answers for itself). The list's own return roads (an
    // editor's close) cannot meet source view: the view pair is veiled
    // under the list and its editors (overlay_admits_button,
    // roster_greyed_whole), so a standing list never sees the view change and
    // a row's apply never runs in source view.
    if (!trim_stands_in_view(app)) return;
    if (picker_active()) return;
    if (app.loading) return;

    playback_lifecycle.stop_playback_for_modal_open();
    app.picker.active  = true;
    app.picker.session = text_editor::next_session_id();
    AppState::FolderOverlay& ov = app.folder_overlay;
    ov              = AppState::FolderOverlay{};
    ov.owner        = AppState::FolderOverlay::Owner::TrimPresets;
    ov.trim_presets = read_trim_presets_file(
        score_viewer_project_folder(app), audio.total_frames());
    // THE SEAT (a row is lit only where it reflects something,
    // folder_overlay.h's head, architect 2026-11-27): THE RETURN'S is the
    // seat it hands over — the named preset's row, or none — and is never
    // derived from the trim, so a list that stood with none comes back with
    // none; A FRESH OPEN'S is the preset whose pair is the active tab's
    // trim — the window on screen named, the first in the list's order when
    // two names share the pair — else NONE, the list at its top.
    int seat = -1;
    if (return_seat) {
        for (std::size_t i = 0; i < ov.trim_presets.size(); ++i) {
            if (!return_seat->empty() && ov.trim_presets[i].name == *return_seat) {
                seat = static_cast<int>(i);
                break;
            }
        }
    } else {
        for (std::size_t i = 0; i < ov.trim_presets.size(); ++i) {
            const GuiTrimPreset& p = ov.trim_presets[i];
            if (p.begin == app.trim.begin_frame &&
                p.end == app.trim.end_frame) {
                seat = static_cast<int>(i);
                break;
            }
        }
    }
    build_trim_presets_rows(seat);
    viewport.invalidate_all();
}

// THE ROWS: one Plain row per preset, in the list's order — THE
// MUSIC'S ORDER (trim_preset_before, trim_presets_file.h; architect
// 2026-10-28), the overlay's presets kept sorted by the read and the
// write road (persist_trim_presets) — the text THE PRESET'S NAME ALONE
// (architect 2026-10-28: "names are descriptive enough and the odd
// proportional spacing looks bad") — no span; the list's open seat (the
// preset whose pair is the active tab's trim) is how a match shows. The highlight is seated through
// the one set_highlight, clamped onto the listing's last row, -1 (none) for
// an empty one and for a seat of none.
void GuiInputHandler::build_trim_presets_rows(int highlight) {
    AppState::FolderOverlay& ov = app.folder_overlay;
    ov.rows.clear();
    // A NEW LISTING (FolderOverlay::listing): the rows refilled are new
    // rows, a tap on the last listing's dropped at the RowTap door.
    ov.listing = text_editor::next_session_id();
    for (const GuiTrimPreset& p : ov.trim_presets) {
        AppState::FolderOverlayRow row;
        row.kind = AppState::FolderOverlayRow::Kind::Plain;
        row.name = p.name;
        ov.rows.push_back(std::move(row));
    }
    folder_overlay::set_highlight(app, highlight);
}

// THE OPEN ACT on row `index` — the row's tap (the RowTap door, whose first
// half already highlighted it), the one road to
// it (no Enter reaches a folder-overlay row: no editor stands under the
// list): THE ROW'S PAIR BECOMES THE ACTIVE TAB'S LIVE TRIM, THE
// PRESET IS FRAMED, AND THE LIST CLOSES (architect 2026-11-19: "On
// selecting a trim preset, the overlay should close."; the walk, DOWN / UP,
// moves the highlight without applying). Both bounds are written and
// the trim family's one commit tail runs ONCE (commit_trim_mutation), the
// selection left alone (architect 2026-12-17). NO PLAYBACK STOP OF ITS
// OWN: the list's open took the modal stop and nothing plays under it, and
// the close resumes nothing. THE PAIR THE TAB ALREADY HOLDS is the store's
// own no-op, nothing written. The pair is in its walls by the read's own
// rule (a pair past the source's last frame reads the file malformed),
// strictly begin < end, so the tail's crossed reset never fires here.
// THE APPLY ALSO FRAMES THE PRESET (architect 2026-10-28): the one span
// framer, run_span_framing_command, a camera act alone (no bound, the
// playhead and the selection untouched; its applier's chokepoint clears the
// hold; it puts out no lamp, a zoom putting out none, architect
// 2026-11-25), a proper sub-window framed
// with the edge margin, the full window the whole song, idempotent where the
// camera already rests there. A WRITTEN PAIR PUTS TRIM OUT, through the
// shared tail (commit_trim_mutation, architect 2026-11-17). The
// framing and the close run on the no-op arm too: the act is "select this
// preset", and framing and leaving the list are part of it.
// THE ORDER: the write and its commit tail, the framing, THEN THE CLOSE. The
// framing is a camera act that reads and writes the viewport alone, blind to
// the box; the close comes last because its damage is the whole window
// (close_picker), so the scrim, the waveform and the framing, all under
// the box until then, show at once in the frame the list leaves. THE CLOSE IS
// THE PRESETS KEY'S OWN (route_picker_key's bare `t` arm): close_picker, the
// one close body — nothing else is owed. The lit PRESETS
// key goes dark through the KEYS section's publish, and the
// next open seats on the preset whose pair is the tab's trim
// (open_trim_presets' own seat), so no highlight is written here.
void GuiInputHandler::trim_presets_apply(int index) {
    if (!app.picker.active) return;
    AppState::FolderOverlay& ov = app.folder_overlay;
    if (ov.owner != AppState::FolderOverlay::Owner::TrimPresets) return;
    const int n = static_cast<int>(ov.trim_presets.size());
    if (index < 0 || index >= n) return;
    const GuiTrimPreset p = ov.trim_presets[static_cast<std::size_t>(index)];
    if (app.trim.begin_frame != p.begin || app.trim.end_frame != p.end) {
        app.trim.begin_frame = p.begin;
        app.trim.end_frame   = p.end;
        commit_trim_mutation();
        // THE SELECTION STANDS (architect 2026-12-17: the trim setters
        // leave every selection alone, input_handler.h's THE TRIM SETTERS
        // AND THE SELECTION).
    }
    run_span_framing_command();
    close_picker();
}

// RENDER AND ITS HOLD, RENDER ALL (architect 2026-11-25: "Add 'render'
// button to presets page with long press as render all. New render folder
// category - "01_presets". A new render all always creates a new folder, even
// if the last folder create was a presets folder"; the declaration's
// contract). The greyed button's road is silent — run_overlay_button drops
// a command on a button the live plan greys — so this guard is the
// button's own predicate, stated once more at the act (trim_presets_save's
// shape).
//
// THE REQUEST IS THE MISCELLANEOUS RENDER'S (handle_render_dispatch_keys'
// tap arm) BUT FOR THE TRIM: the live stores and engine
// settings, the authoring snapshot and the shared resources, with THE
// PRESET'S PAIR in the request and in the snapshot, so the cell's own
// `.settings` records the trim it was rendered with. NOTHING IS WRITTEN TO
// THE TRIM STORE — app.trim, the tabs' trims, the undo history, the scrim
// and the TRIM lamp stand as they were, and nothing is damaged for a trim.
// The cell is a first-class batch cell (`<number>_<name>.wav`, the cell
// naming below; its sidecar set under the same stem, composed by appending: a
// name holding a dot is no extension), which the player lists, plays, loads
// in place and deletes as every cell. No press overwrites a cell: each is one
// more, the miscellaneous render's rule, identical bytes coming cheap from
// do_render's reuse rungs.
void GuiInputHandler::trim_presets_render(bool all) {
    if (!app.picker.active || app.prompt.active) return;
    const AppState::FolderOverlay& ov = app.folder_overlay;
    if (ov.owner != AppState::FolderOverlay::Owner::TrimPresets) return;
    if (!trim_presets_button_enabled(app,
                                     AppState::TrimPresetsButtonAct::Render))
        return;
    // THE TAP WITH NO ROW LIT CARDS (architect 2026-11-27; the rule and the
    // reason at trim_presets_button_enabled's declaration): the key is live
    // for Render All alone, so its plain press names what it lacks, in the
    // words' shape "No <subject> is selected", and does nothing else, the
    // list standing.
    const int lit = ov.highlight_row;
    if (!all &&
        (lit < 0 || lit >= static_cast<int>(ov.trim_presets.size()))) {
        notifications.notify(AppState::NotificationClass::Normal,
                             "No preset is selected");
        return;
    }
    // THE SUBJECTS: the highlighted preset, or every preset in the list's
    // order (the music's, trim_preset_before). A NAME THAT IS NO FILE NAME
    // (trim_preset_file_name_refusal; a preset saved before the name editor
    // refused one) is refused on a card that says to rename it — the plain
    // press refused whole, the list standing; Render All skips it and runs
    // the rest, one card naming it or counting several.
    //
    // THE CELL'S NAME IS `<number>_<name>`, THE SWEEPS' INDEX STYLE
    // (architect 2026-11-25: "other renders have an index precisely to avoid
    // alphabetical listing ordering - preset render shuld use same index
    // style"; render_bpm_sweep's and run_iteration_sweep_render's
    // basenames): a number, an underscore, the preset's name verbatim. THE
    // NUMBER FOLLOWS THE FOLDER (architect 2026-11-25: "single render always
    // uses the n+1 index b/c it's appended a foder. bathc always uses 1 as
    // starting point b/c its ina a new folder"): RENDER ALL, always a new
    // folder, numbers its cells from 1 in sequence in the list's order,
    // advancing per cell it renders (render_bpm_sweep's `seq`), so a preset
    // it skips takes no number, zero-padded to the digit count of the cells
    // it renders (capped at 9, the sweeps' rule); A RENDER, appended to its
    // folder, takes the folder's next number, n + 1, bound with the folder
    // when the worker is idle (allocate_trim_preset_cell), so it never
    // overwrites a cell.
    std::vector<GuiTrimPreset> subjects;
    if (all) {
        subjects = ov.trim_presets;
    } else {
        subjects.push_back(
            ov.trim_presets[static_cast<std::size_t>(ov.highlight_row)]);
    }
    std::vector<std::string> unrenderable;
    std::erase_if(subjects, [&](const GuiTrimPreset& p) {
        if (!trim_preset_file_name_refusal(p.name)) return false;
        unrenderable.push_back(p.name);
        return true;
    });
    if (!unrenderable.empty()) {
        notifications.notify(
            AppState::NotificationClass::Normal,
            unrenderable.size() == 1
                ? "Rename '" + unrenderable.front() + "' to render it"
                : "Rename " + std::to_string(unrenderable.size()) +
                      " presets to render them");
    }
    if (subjects.empty()) return;

    const auto request_for = [&](const GuiTrimPreset& p, std::string folder,
                                 std::string basename) {
        RenderRequest req = build_render_request(
            app.source_audio_path, app.warpmarkers.markers(),
            app.phaseresetmarkers.markers(), app.engine_settings,
            p.begin, p.end, std::move(folder), std::move(basename));
        req.authoring = snapshot_current_authoring_state();
        req.authoring.trim_begin_frame = p.begin;
        req.authoring.trim_end_frame   = p.end;
        attach_shared_render_resources(req);
        return req;
    };

    // RENDER ALL: ALWAYS A NEW FOLDER, `<max+1>_presets/`, made at the press
    // as the sweeps make theirs (the render a busy press kills is the
    // preview, which publishes nothing under `tmp/`); one
    // cell per preset through the batch runner, its counted noun "trim
    // presets" — the label is the stderr summary's tag alone ("trim presets:
    // Rendered 3 of 8 entries"), while the page itself shows
    // AppState::BatchProgress::sentence() ("Rendering...") and its count
    // ("3 of 8"); the sweeps' labels at dispatch_next_batch_entry.
    // A folder the press cannot make cards (the allocator) and the list
    // stands. Otherwise the list closes BEFORE the progress page opens: the
    // batch's terminal opens the render player on the folder, and the list
    // must not stand under it (a cancelled or short batch's end is the main
    // page, the list gone).
    static constexpr const char* kRenderAllLabel = "trim presets";
    if (all) {
        std::string folder;
        if (!allocate_trim_preset_folder(/*always_new=*/true, folder)) return;
        int pad_width = 1;
        for (int n = static_cast<int>(subjects.size()); n >= 10; n /= 10)
            ++pad_width;
        if (pad_width > 9) pad_width = 9;
        std::vector<RenderRequest> reqs;
        reqs.reserve(subjects.size());
        int seq = 1;
        for (const GuiTrimPreset& p : subjects) {
            char num_buf[16];
            std::snprintf(num_buf, sizeof(num_buf), "%0*d", pad_width, seq);
            reqs.push_back(request_for(
                p, folder, std::string(num_buf) + "_" + p.name));
            ++seq;
        }
        close_picker();
        if (async_renderer.is_busy()) {
            // A render dispatch kills the running render. Park the fully
            // built batch for the worker-idle pump.
            AppState::PendingArchivalCommand cmd;
            cmd.reqs        = std::move(reqs);
            cmd.batch_label = kRenderAllLabel;
            kill_running_render_and_park(std::move(cmd));
        } else {
            start_render_batch(std::move(reqs), kRenderAllLabel);
        }
        return;
    }

    // RENDER: ONE CELL, `<n + 1>_<name>`, joining the newest folder when it
    // is a presets folder, else a new one (allocate_trim_preset_cell). THE
    // FOLDER AND THE NUMBER ARE BOUND WHEN THE WORKER IS IDLE, the
    // miscellaneous cell's rule and reason (PendingArchivalCommand::
    // miscellaneous: a command cancelled while parked makes no folder): on
    // the busy road the parked command carries the
    // request and the preset's name, and the pump binds both; on the idle
    // road they are bound here, and a folder the press cannot make cards and
    // the list stands. THE TRIM FALLBACK'S CARD judges THE PRESET'S PAIR
    // (card_trim_fallback_if_any, one per press). RENDER ALL'S ROAD BUT FOR
    // THE COUNT (architect 2026-12-08: "Every render goes to the progress
    // page."): the list closes at the dispatch, BEFORE the progress page
    // opens with one entry (dispatch_single_archival_render, or the park),
    // and the render's end is the main page, the list gone, whatever the
    // render answered — a single render opens no player (architect
    // 2026-12-21), so its success closes the page alone.
    const GuiTrimPreset& p = subjects.front();
    if (async_renderer.is_busy()) {
        RenderRequest req = request_for(p, std::string(), std::string());
        card_trim_fallback_if_any(p.begin, p.end);
        close_picker();
        AppState::PendingArchivalCommand cmd;
        cmd.single           = true;
        cmd.trim_preset      = true;   // late-bind the cell at the pump
        cmd.trim_preset_name = p.name;
        cmd.reqs.push_back(std::move(req));
        kill_running_render_and_park(std::move(cmd));
        return;
    }
    std::string folder, basename;
    if (!allocate_trim_preset_cell(p.name, folder, basename)) return;
    RenderRequest req = request_for(p, std::move(folder), std::move(basename));
    card_trim_fallback_if_any(p.begin, p.end);
    close_picker();
    dispatch_single_archival_render(std::move(req));
}

// SAVE AS: the list closes and the name editor opens EMPTY (the
// declaration's contract), the list and the highlighted name kept for the
// commit and the return.
void GuiInputHandler::trim_presets_save_as() {
    if (!app.picker.active) return;
    if (app.folder_overlay.owner != AppState::FolderOverlay::Owner::TrimPresets)
        return;
    open_trim_preset_name_editor(/*rename=*/false);
}

// RENAME (architect 2026-11-25: "need way to rename preset"): Save As's name
// editor HOLDING THE HIGHLIGHTED PRESET'S NAME (the declaration's contract).
// The greyed button's road is silent — run_overlay_button drops a command on
// a button the live plan greys — so this guard is the button's own
// predicate, stated once more at the act (trim_presets_save's shape).
void GuiInputHandler::trim_presets_rename() {
    if (!app.picker.active || app.prompt.active) return;
    if (app.folder_overlay.owner != AppState::FolderOverlay::Owner::TrimPresets)
        return;
    if (!trim_presets_button_enabled(app,
                                     AppState::TrimPresetsButtonAct::Rename))
        return;
    open_trim_preset_name_editor(/*rename=*/true);
}

// THE NAME EDITOR'S OPEN, Save As's and Rename's one body (the declaration's
// contract). The editor's modal stop is a no-op, playback stopped at the
// list's open; it is spelled for the opener's shape (GuiSettingsEditor::open's).
void GuiInputHandler::open_trim_preset_name_editor(bool rename) {
    const AppState::FolderOverlay& ov = app.folder_overlay;
    const int h = ov.highlight_row;
    trim_name_seat_ =
        h >= 0 && h < static_cast<int>(ov.trim_presets.size())
            ? ov.trim_presets[static_cast<std::size_t>(h)].name
            : std::string();
    trim_name_presets_ = ov.trim_presets;
    trim_name_rename_  = rename;
    const std::string held = rename ? trim_name_seat_ : std::string();
    // THE SUB-PAGE'S LIST'S OPENER (AppState::value_page): the trim presets
    // list.
    seat_value_page();
    close_picker();
    playback_lifecycle.stop_playback_for_modal_open();
    text_editor::enter(app.settings_editor,
                       /*target=*/0,
                       /*initial_pending=*/"",
                       text_editor::Kind::TrimPresetName);
    // RENAME'S PREFILL IS THE PRESET'S NAME and it lands as a settings
    // value's does (GuiSettingsEditor::open): through the one incoming filter
    // into the empty entry, then selected whole, the caret at its end
    // (text_editor::select_whole_text, every editor's open; Save As's empty
    // field selects nothing). A name the list holds passed that filter at its
    // read (trim_preset_name_refusal), so the land is whole.
    if (rename) (void)text_editor::replace_selection(app.settings_editor, held);
    text_editor::select_whole_text(app.settings_editor);
    // A MODAL OPEN damages the whole window (the settings editor's open
    // carries the rule).
    viewport.invalidate_all();
}

// THE NAME EDITOR'S COMMIT (the declaration's contract). The refusal is the
// editors' own shape and the settings editor's words' shape — the editor
// standing as it was, one composed sentence on stderr and the card, which
// the editor door seats on the field's own error line
// (GuiInputHandler::on_ui_command).
void GuiInputHandler::commit_trim_preset_name() {
    if (!text_editor::is_active(app.settings_editor) ||
        app.settings_editor.kind != text_editor::Kind::TrimPresetName)
        return;
    const std::string name = app.settings_editor.pending;
    // RENAME (architect 2026-11-25): THE SAME NAME BACK IS NO CHANGE — nothing
    // judged or written, the return seated on the preset's row. Otherwise the
    // name is judged AGAINST THE OTHER PRESETS (the preset's own current name
    // is no clash), and the preset keeps its pair.
    if (trim_name_rename_ && name == trim_name_seat_) {
        text_editor::deactivate(app.settings_editor);
        return;
    }
    std::vector<GuiTrimPreset> others = trim_name_presets_;
    if (trim_name_rename_)
        std::erase_if(others, [&](const GuiTrimPreset& p) {
            return p.name == trim_name_seat_;
        });
    // THE NAME MUST ALSO BE A FILE NAME (architect 2026-11-25: "ok to
    // restrict chars in preset name"), the preset's render being
    // `<number>_<name>.wav`
    // (trim_preset_file_name_refusal, asked here and not inside the grammar
    // the reader asks), refused in the grammar's own words and shape.
    auto why = trim_preset_name_refusal(name, others);
    if (!why) why = trim_preset_file_name_refusal(name);
    if (why) {
        const std::string refusal = "Preset name rejected: " + *why;
        std::fprintf(stderr, "warptempo_gui: %s\n", refusal.c_str());
        notifications.notify(AppState::NotificationClass::Normal, refusal);
        return;
    }
    if (trim_name_rename_) {
        for (GuiTrimPreset& p : trim_name_presets_)
            if (p.name == trim_name_seat_) p.name = name;
    } else {
        trim_name_presets_.push_back(
            GuiTrimPreset{app.trim.begin_frame, app.trim.end_frame, name});
    }
    // The write road sorts the new or renamed preset into the list's order
    // (a rename moves it only among the presets on its own pair, the name
    // being the order's last key); the return reads the file and seats it
    // BY NAME wherever it landed — THE HIGHLIGHT FOLLOWS THE PRESET (Save's
    // rule, confirm_trim_preset_save). A WRITE THAT FAILED cards its two
    // clauses (persist_trim_presets) and the return reads the file as it
    // stands, the change absent and the seat the one the name editor was
    // opened over (open_trim_preset_name_editor).
    if (persist_trim_presets(trim_name_presets_)) trim_name_seat_ = name;
    text_editor::deactivate(app.settings_editor);
}

// SAVE: its question over the list on the highlighted preset (the
// declaration's contract), or, WITH NO PRESET TO SAVE INTO — an empty list;
// with no row lit on a list that holds presets the face greys — SAVE AS's
// name editor, no question, there being nothing to
// overwrite (architect 2026-10-28: "with no presets yet, both create a new
// preset"). The greyed button's road is silent
// — run_overlay_button drops a command on a button the live plan greys — so
// this guard is the button's own predicate, stated once more at the act.
void GuiInputHandler::trim_presets_save() {
    if (!app.picker.active || app.prompt.active) return;
    AppState::FolderOverlay& ov = app.folder_overlay;
    if (ov.owner != AppState::FolderOverlay::Owner::TrimPresets) return;
    if (!trim_presets_button_enabled(app,
                                     AppState::TrimPresetsButtonAct::Save))
        return;
    const int h = ov.highlight_row;
    if (h < 0 || h >= static_cast<int>(ov.trim_presets.size())) {
        trim_presets_save_as();
        return;
    }
    ov.trim_pending = h;
    // THE QUESTION NAMES THE PRESET, single-quoted and spelled raw as the
    // player's delete names its folder: nothing takes a save into it back.
    // Cancel / Save, the affirmative last (PromptState's fact (i)).
    app.prompt.present(
        "Save the current trim as '" +
            ov.trim_presets[static_cast<std::size_t>(ov.trim_pending)].name +
            "'?",
        kPromptCancelSave,
        DialogTrigger::TRIM_PRESET_SAVE_CONFIRM);
    viewport.invalidate_all();
}

// DELETE: the button. With no highlight — the button grey: an empty list,
// or no row lit (architect 2026-11-27, a row key with no hold) — a command
// that reaches the act anyway cards, the render
// player's own words one surface over: "There is no preset to delete" on an
// empty list, "No preset is selected" with presets listed and none lit.
void GuiInputHandler::trim_presets_delete() {
    if (!app.picker.active || app.prompt.active) return;
    AppState::FolderOverlay& ov = app.folder_overlay;
    if (ov.owner != AppState::FolderOverlay::Owner::TrimPresets) return;
    if (!trim_presets_button_enabled(
            app, AppState::TrimPresetsButtonAct::Delete)) {
        notifications.notify(AppState::NotificationClass::Normal,
                             ov.trim_presets.empty()
                                 ? "There is no preset to delete"
                                 : "No preset is selected");
        return;
    }
    ov.trim_pending = ov.highlight_row;
    // Cancel / Delete, the affirmative last (PromptState's fact (i)).
    app.prompt.present(
        "Delete '" +
            ov.trim_presets[static_cast<std::size_t>(ov.trim_pending)].name +
            "'?",
        kPromptCancelDelete,
        DialogTrigger::TRIM_PRESET_DELETE_CONFIRM);
    viewport.invalidate_all();
}

void GuiInputHandler::confirm_trim_preset_delete() {
    AppState::FolderOverlay& ov = app.folder_overlay;
    const int index = ov.trim_pending;
    ov.trim_pending = -1;
    if (!app.picker.active ||
        ov.owner != AppState::FolderOverlay::Owner::TrimPresets)
        return;
    const int n = static_cast<int>(ov.trim_presets.size());
    if (index < 0 || index >= n) return;
    ov.trim_presets.erase(ov.trim_presets.begin() + index);
    (void)persist_trim_presets(ov.trim_presets);
    // AFTER A DELETE NO ROW IS LIT (architect 2026-11-27: "None" — "Like a
    // file manager, for example, if I delete a file, it won't automatically
    // select the first file on the list. It'll just have no selection.";
    // folder_overlay.h's head). The chrome keeps the list's scroll where
    // the rows allow (folder_overlay.h's head).
    build_trim_presets_rows(-1);
    viewport.invalidate_all();
}

void GuiInputHandler::confirm_trim_preset_save() {
    AppState::FolderOverlay& ov = app.folder_overlay;
    const int index = ov.trim_pending;
    ov.trim_pending = -1;
    if (!app.picker.active ||
        ov.owner != AppState::FolderOverlay::Owner::TrimPresets)
        return;
    const int n = static_cast<int>(ov.trim_presets.size());
    if (index < 0 || index >= n) return;
    GuiTrimPreset& p = ov.trim_presets[static_cast<std::size_t>(index)];
    p.begin = app.trim.begin_frame;
    p.end   = app.trim.end_frame;
    const std::string saved = p.name;
    (void)persist_trim_presets(ov.trim_presets);
    // THE HIGHLIGHT FOLLOWS THE PRESET, NOT THE INDEX (architect
    // 2026-10-28): the new pair may move it in the list's order (the write road's
    // sort), so the saved preset is found BY NAME at its new row, the
    // re-list's seat (folder_overlay::set_highlight), the chrome scrolling
    // it into view.
    int seat = index;
    for (std::size_t i = 0; i < ov.trim_presets.size(); ++i) {
        if (ov.trim_presets[i].name == saved) {
            seat = static_cast<int>(i);
            break;
        }
    }
    build_trim_presets_rows(seat);
    viewport.invalidate_all();
}

void GuiInputHandler::cancel_trim_preset_confirm() {
    app.folder_overlay.trim_pending = -1;
}

bool GuiInputHandler::persist_trim_presets(
        std::vector<GuiTrimPreset>& presets) {
    std::ranges::sort(presets, trim_preset_before);
    const auto failure =
        write_trim_presets_file(score_viewer_project_folder(app), presets);
    if (failure) {
        std::fprintf(stderr, "warptempo_gui: %s\n",
                     failure->diagnostic.c_str());
        notifications.notify(AppState::NotificationClass::Normal,
                             failure->display);
    }
    return !failure;
}

// WOULD RENDER ALL ACT (the contract at the declaration, app_state.h).
bool trim_presets_render_all_actionable(const AppState& a) {
    return !a.folder_overlay.trim_presets.empty() &&
           !a.source_audio_path.empty();
}

// THE LIST'S ROW FACES (the contract is at the declaration, app_state.h).
bool trim_presets_button_enabled(const AppState& a,
                                 AppState::TrimPresetsButtonAct act) {
    using Act = AppState::TrimPresetsButtonAct;
    const AppState::FolderOverlay& ov = a.folder_overlay;
    const int h = ov.highlight_row;
    const bool seated =
        h >= 0 && h < static_cast<int>(ov.trim_presets.size());
    switch (act) {
        case Act::HighlightDown:
            return folder_overlay::move_highlight_actionable(ov, +1);
        case Act::HighlightUp:
            return folder_overlay::move_highlight_actionable(ov, -1);
        case Act::SaveAs:
        case Act::Close:
            return true;
        case Act::Render:
            // THE HOLD'S OWN ELIGIBILITY, the plain press's implying it:
            // Render All needs no lit row, so with none the key stays live
            // for its hold and its tap cards (the rule at the declaration,
            // architect 2026-11-27).
            return trim_presets_render_all_actionable(a);
        case Act::Save: {
            // NO ROW LIT: live only on an empty list, where it creates (Save
            // As's act, "both create", 2026-10-28); greyed beside Save As on
            // a list that holds presets (architect 2026-11-27).
            if (!seated) return ov.trim_presets.empty();
            const GuiTrimPreset& p = ov.trim_presets[static_cast<std::size_t>(h)];
            return p.begin != a.trim.begin_frame || p.end != a.trim.end_frame;
        }
        case Act::Rename:
        case Act::Delete:
            return seated;
        case Act::None:
            return false;
    }
    return false;
}

// -- THE BPM FORM (architect 2026-10-29; the contract is at the
//    declaration) ---------------------------------------------------------------
//
// The picker's fifth content: the opener, its rows, its open act (the line
// editor), RENDER and the close. The highlight and the key router are the
// picker's shared machinery below; the field's commit is the flag editor
// cluster's (GuiFlagEditor::commit_bpm_field), beside the mode it serves.

// THE OPENER — the Ctrl+B arm's tail, seated on NONE (std::nullopt: a row
// is lit only where it reflects something, folder_overlay.h's head,
// architect 2026-11-27), and the line editor's return, seated on its field
// (handle_settings_editor_key). No
// guards of its own (the declaration says why); the shared modal stop, a
// no-op at the return.
void GuiInputHandler::open_bpm_form(std::optional<GuiBpmField> seat) {
    playback_lifecycle.stop_playback_for_modal_open();
    app.picker.active  = true;
    app.picker.session = text_editor::next_session_id();
    build_bpm_form_rows(seat);
    viewport.invalidate_all();
}

// THE ROWS: the settings page's shape — one Plain row per field in
// GuiBpmField's order, no title row (architect 2026-11-22: "the user is
// expected to have expert knowledge"), its text the field's name and
// value, `<name>=<value>` (bpm_field_text: an unset field the empty value,
// `Beats=`; the chrome shows the name over the value, PresetsBpmRows; the
// line editor opens on the value past the `=` alone, bpm_form_commit), so
// row f is field f. THE SEAT is `seat`'s row, none
// for std::nullopt (the listing at its top),
// through the one set_highlight, a lit row landed centered as far as the
// listing's ends allow (the chrome's, folder_overlay.h's head), the settings
// page's landing.
void GuiInputHandler::build_bpm_form_rows(std::optional<GuiBpmField> seat) {
    AppState::FolderOverlay& ov = app.folder_overlay;
    ov       = AppState::FolderOverlay{};
    ov.owner = AppState::FolderOverlay::Owner::BpmForm;
    const auto& mv = app.warpmarkers.markers();
    const GuiWarpMarker& owner = mv[bpm_owner_index(mv)];
    for (int f = 0; f < kBpmFieldCount; ++f) {
        AppState::FolderOverlayRow row;
        row.kind = AppState::FolderOverlayRow::Kind::Plain;
        row.name = std::string(kBpmFieldNames[f]) + "=" +
                   bpm_field_text(owner, static_cast<GuiBpmField>(f));
        ov.rows.push_back(std::move(row));
    }
    folder_overlay::set_highlight(app, seat ? static_cast<int>(*seat) : -1);
}

// THE OPEN ACT on row `index` — the row's tap (the RowTap door), its one
// road (no Enter reaches a row): THE FORM CLOSES
// (close_picker, the mode standing) AND THE LINE EDITOR OPENS PREFILLED WITH
// THE ROW'S VALUE as listed — its line past the first `=`, the value alone
// (architect 2026-11-19; the sub-page 2026-11-20; its label the row's name,
// editor_label, ui_snapshot.cpp, 2026-11-30) —
// selected whole, the caret at its end, the
// settings editor's open (GuiSettingsEditor::open): an empty session, then
// the value through the one incoming filter, silent on capacity (the text is
// the product's own recall, within its field's cap by the reader's own
// spelling), then text_editor::select_whole_text (every editor's open;
// architect 2026-11-27); row `index` is field `index`. The editor's modal stop is a no-op, playback
// stopped at the form's open; it is spelled for the opener's shape
// (open_trim_preset_name_editor's).
void GuiInputHandler::bpm_form_commit(int index) {
    if (!app.picker.active) return;
    if (app.folder_overlay.owner !=
        AppState::FolderOverlay::Owner::BpmForm) return;
    const int n = static_cast<int>(app.folder_overlay.rows.size());
    if (index < 0 || index >= n) return;
    const std::string line =
        app.folder_overlay.rows[static_cast<size_t>(index)].name;
    const std::size_t eq = line.find('=');
    // THE SUB-PAGE'S LIST'S OPENER (AppState::value_page): the BPM form.
    seat_value_page();
    close_picker();
    playback_lifecycle.stop_playback_for_modal_open();
    text_editor::enter(app.settings_editor,
                       /*target=*/index,
                       /*initial_pending=*/"",
                       text_editor::Kind::BpmField);
    (void)text_editor::replace_selection(
        app.settings_editor,
        eq == std::string::npos ? std::string() : line.substr(eq + 1));
    text_editor::select_whole_text(app.settings_editor);
    // A MODAL OPEN damages the whole window (the settings editor's open
    // carries the rule).
    viewport.invalidate_all();
}

// RENDER (the declaration's contract). The greyed face's road is silent —
// the button's press never arms — so the face's predicate here is that same
// rule stated for the body. The form closes BEFORE the dispatch: the batch's progress
// modal never stands beside it.
void GuiInputHandler::bpm_form_render() {
    if (!app.picker.active) return;
    if (app.folder_overlay.owner !=
        AppState::FolderOverlay::Owner::BpmForm) return;
    if (!bpm_form_button_enabled(app, AppState::BpmFormButtonAct::Render))
        return;
    if (!flag_editor.bpm_sweep_bracket_admits()) return;
    close_picker();
    // render_bpm_sweep owns the mode teardown on its success path: after the
    // batch is built and accepted (dispatched, or parked behind a killed
    // render's drain — a busy worker does not bail) it wipes the
    // session-only bpm state and exits bpm mode, so an accepted sweep leaves
    // no marker carrying bpm state. A guard-bail (false) is an environmental
    // backstop — batch-folder creation failure, no valid cells; the
    // stale-endpoint class is unreachable because the form freezes the store
    // between mode entry and this press — and the form is already down, so
    // the bail exits the mode here: mode-without-form stays unreachable.
    if (!render_bpm_sweep()) flag_editor.exit_bpm_mode();
}

// THE FORM'S CLOSE — Cancel and Ctrl+B (the BPM key's tap): the one
// close body, then the mode's one off-chokepoint, which wipes the owner's
// fields (the next open is blank).
void GuiInputHandler::close_bpm_form() {
    close_picker();
    flag_editor.exit_bpm_mode();
}

// THE FORM'S ROW FACES (the contract is at the declaration, app_state.h).
bool bpm_form_button_enabled(const AppState& a,
                             AppState::BpmFormButtonAct act) {
    using Act = AppState::BpmFormButtonAct;
    switch (act) {
        case Act::Render: {
            const auto& mv = a.warpmarkers.markers();
            const GuiWarpMarker& m =
                mv[static_cast<std::size_t>(bpm_owner_index(mv))];
            return m.bpm_beats > 0 && m.bpm_lo > 0.0 && m.bpm_hi > 0.0 &&
                   m.bpm_lo <= m.bpm_hi;
        }
        case Act::Cancel:
            return true;
        case Act::None:
            return false;
    }
    return false;
}

// REVERT (the contract is at the declaration, input_handler.h). THE
// PICKER'S SAME-PROJECT NO-OP IS NOT ON THIS ROAD: that arm lives inside
// open_project_commit, and this act never passes through it — it seats the
// open project's own name for gui_main's loop and asks the close road with
// the REVERT target, whose only difference from REOPEN is the question a dirty
// session is asked (GuiPrompt::request_close). It runs on the main page
// alone, no overlay standing (no opener's hold under its own page, architect
// 2026-12-18; the roads at the declaration).
void GuiInputHandler::revert_project(bool question_asked) {
    auto refuse = [&](const GuiFailure& failure) {
        std::fprintf(stderr, "warptempo_gui: Revert refused: %s\n",
                     failure.diagnostic.c_str());
        notifications.notify(AppState::NotificationClass::Normal,
                             failure.display);
    };
    // NOT WHILE A CHECKPOINT IS PUBLISHING, open_project_commit's own refusal
    // for its own reason: the reopen's teardown joins the commit worker after
    // forgetting its completion fd, so the verdict the user is owed would go
    // to stderr alone.
    if (app.history_checkpoint_in_flight) {
        refuse(plain_failure(kCheckpointPublishing));
        return;
    }
    // A LOAD THAT FAILS NEVER REACHES A REOPEN (the loop's contract, main.cpp):
    // the folder is asked of the project model and the strict dry run before
    // anything is torn down, exactly as the picker's commit asks them, so a
    // sidecar changed on disk under the session refuses here with the session
    // still standing rather than ending the process in the loop.
    const std::filesystem::path folder =
        std::filesystem::path(app.device_config->projects_path) /
        app.project_name;
    auto project = resolve_project(folder);
    if (!project) {
        refuse(plain_failure(project.error()));
        return;
    }
    if (auto failure = source_load_dry_run(project->source)) {
        refuse(*failure);
        return;
    }
    // THE REOPEN, named on the project that is open. The prompt's Cancel
    // leaves the seated name behind harmlessly: the loop reads it only after
    // run() returns, and run() returns for a reopen only through a request's
    // own completion, every other road seating its own name first.
    app.reopen_project = project->name;
    prompt.request_close(GuiCloseTarget::Revert, question_asked);
}

// -- THE DROP (architect 2026-12-08; file_drop.h's head owns the road, the
//    contracts at the declarations, input_handler.h's THE DROP) ------------

// The staging file of the device's projects path (file_drop.h).
static std::filesystem::path drop_staging_of(const AppState& app) {
    return drop_staging_path(
        std::filesystem::path(app.device_config->projects_path));
}

// THE STAGING FILE REMOVED, its name and nothing else (never a folder's
// contents: a directory standing at the name is no staging file and stays,
// the copy then refusing to write over it). A removal that fails is a
// stderr line; the next take-up asks again.
static void remove_drop_staging(const std::filesystem::path& staging) {
    std::error_code ec;
    std::filesystem::remove(staging, ec);
    if (ec) {
        std::fprintf(stderr,
                     "warptempo_gui: could not remove the staging file '%s': "
                     "%s\n",
                     staging.string().c_str(), ec.message().c_str());
    }
}

void GuiInputHandler::tick_file_drop() {
    // THE COPY STANDING: the page's count follows the worker; its end is
    // judged on the tick that finds it.
    if (drop_.stage == FileDrop::Stage::Copying) {
        AppState::BatchProgress& bp = app.batch_progress;
        if (bp.active && bp.copy) bp.copy_done = drop_copy_.done_bytes();
        // A SCORE'S TOTAL FOLLOWS ITS WORKER (GuiDropCopy's class comment:
        // known exactly once its second pass has read the zip).
        if (bp.active && bp.copy && drop_.kind == GuiFileOfferKind::ScoreZip)
            bp.copy_total = drop_copy_.total_bytes();
        if (drop_copy_.finished()) finish_drop_copy();
        return;
    }
    if (drop_.stage != FileDrop::Stage::Idle) return;
    const std::optional<GuiFileOffer> waiting = peek_file_offer();
    if (!waiting) return;
    // THE TAKE-UP'S GATES (the declaration's): a piece loaded or the session
    // standing with no project (no_project_at_rest, app_state.h: the
    // take-up lives there, an empty tablet's first project), no modal, no
    // checkpoint publishing. Each waits; the offer stays in the slot.
    if (no_audio_to_dispatch_on(app, audio.total_frames()) &&
        !no_project_at_rest(app))
        return;
    if (modal_page_stands(app) || app.text_editor_session() != 0) return;
    if (app.history_checkpoint_in_flight) return;
    // AN OFFER WITH NO DESCRIPTOR LEAVES NO PAGE (architect 2026-12-08, "4,
    // agree"; the planner left the choice to the coder): its whole answer
    // is a notice to be acknowledged, and a critical notice stands in front
    // of whatever window stands, a page included (NoticeSurface's class
    // comment), so leaving the page would take the user's place away for a
    // drop that begins nothing.
    if (waiting->fd >= 0 && !leave_overlay_for_drop()) return;
    std::optional<GuiFileOffer> offer = take_file_offer();
    if (!offer) return;
    // A FILE THAT WOULD NOT OPEN (file_drop.h's head, step 1): ONE FAILURE
    // NOTICE TO BE ACKNOWLEDGED, the drop's other failures' class, for either
    // kind, and the drop ends here, never begun: no editor, no list, nothing
    // on disk (no stale staging file is touched either). Its cause is
    // MainActivity.takeOffer's logcat line.
    if (offer->fd < 0) {
        std::fprintf(stderr,
                     "warptempo_gui: a file offered to the app would not "
                     "open\n");
        notifications.notify(AppState::NotificationClass::Critical,
                             "The file could not be opened");
        return;
    }
    // A newer offer, with a descriptor, that replaced a descriptor-less one
    // between the look and the take: its page is left now, as above.
    if (waiting->fd < 0) (void)leave_overlay_for_drop();
    drop_.kind         = offer->kind;
    drop_.fd           = GuiOfferFd(offer->fd);
    drop_.offered_name = std::move(offer->name);
    std::fprintf(stderr, "warptempo_gui: took up a file offered to the app\n");
    // A STALE STAGING FILE (the process ended mid-copy or under the close's
    // question) goes now, before anything of this drop can write one.
    remove_drop_staging(drop_staging_of(app));
    finalize_active_drags();
    // THE KIND'S FIRST STEP, one arm a kind (file_drop.h's GuiFileOfferKind).
    switch (drop_.kind) {
        case GuiFileOfferKind::Wav:
            open_drop_name_editor(std::string());
            return;
        case GuiFileOfferKind::ScoreZip:
            open_add_score_list();
            return;
    }
}

// THE ADD SCORE LIST'S OPEN (the contract is at the declaration): the
// take-up's gates have left no modal and no overlay standing, over a piece
// loaded or over the page with no project, so the open asks nothing more.
// WITH NO PROJECT the list is the projects that stand, none lit (no row
// reflects an open project), and a pick adds the score to that project,
// which is not open, so nothing of the session reads it again
// (seat_added_score re-reads the open project's alone); on a tablet with no
// project it is an empty list, left by its Cancel.
void GuiInputHandler::open_add_score_list() {
    playback_lifecycle.stop_playback_for_modal_open();
    app.picker.active  = true;
    app.picker.session = text_editor::next_session_id();
    build_project_rows(AppState::FolderOverlay::Owner::AddScore);
    drop_.stage = FileDrop::Stage::Choosing;
    // A modal OPEN damages the whole window (the settings opener carries the
    // rule).
    viewport.invalidate_all();
}

void GuiInputHandler::add_score_pick(int index) {
    if (!app.picker.active ||
        app.folder_overlay.owner != AppState::FolderOverlay::Owner::AddScore ||
        drop_.stage != FileDrop::Stage::Choosing)
        return;
    const int n = static_cast<int>(app.folder_overlay.rows.size());
    if (index < 0 || index >= n) return;
    const std::string name =
        app.folder_overlay.rows[static_cast<size_t>(index)].name;
    drop_.name = name;
    // THE TAPPED ROW IS LIT ALREADY, the tap's first half
    // (folder_overlay_highlight_row, ahead of this open at the RowTap door),
    // so the question below stands over the list with that row checked.
    // A PROJECT THAT HOLDS A SCORE, by the storage's own answer: the
    // question over the list (a stat that fails reads as none, and the
    // work's own writes then meet the storage).
    const std::filesystem::path pages_txt =
        score_folder_of(
            std::filesystem::path(app.device_config->projects_path) / name) /
        "pages.txt";
    std::error_code ec;
    if (std::filesystem::exists(pages_txt, ec)) {
        drop_.stage = FileDrop::Stage::Asking;
        // THE QUESTION NAMES THE PROJECT, single-quoted and spelled raw, as
        // the WAV's Replace names its piece. Cancel / Replace, the
        // affirmative last (PromptState's fact (i)).
        app.prompt.present("Replace the score of '" + name + "'?",
                           kPromptCancelReplace,
                           DialogTrigger::DROP_REPLACE_CONFIRM);
        viewport.invalidate_all();
        return;
    }
    // THE WORK, its page opening over the list and the list going down
    // under it in the same tick: the drop has left its list (Copying), so
    // the close ends nothing (close_add_score_list).
    start_drop_copy();
    close_picker();
}

// The drop stands at its list while it chooses and while the pick's question
// stands over the list (the exit road's close is the one that can close the
// list then); every pick that goes on moves the drop to Copying first.
void GuiInputHandler::close_add_score_list() {
    if (drop_.stage == FileDrop::Stage::Choosing ||
        drop_.stage == FileDrop::Stage::Asking)
        end_file_drop();
}

bool GuiInputHandler::leave_overlay_for_drop() {
    if (app.render_player.active) render_player.close();
    if (app.score_viewer.active) close_score_viewer();
    if (app.picker.active) {
        if (app.folder_overlay.owner ==
            AppState::FolderOverlay::Owner::BpmForm)
            close_bpm_form();
        else
            close_picker();
    }
    return !app.render_player.active && !app.score_viewer.active &&
           !app.picker.active;
}

void GuiInputHandler::open_drop_name_editor(const std::string& held) {
    // OPENED FROM NO LIST: no opener stands lit under it (AppState::
    // value_page).
    app.value_page.opener = AppState::FolderOverlay::Owner::None;
    playback_lifecycle.stop_playback_for_modal_open();
    text_editor::enter(app.settings_editor,
                       /*target=*/0,
                       /*initial_pending=*/"",
                       text_editor::Kind::ProjectName);
    // THE NAME AS TYPED, where the Replace question's Cancel returns to it:
    // through the one incoming filter into the empty entry, as Rename's
    // prefill lands (open_trim_preset_name_editor); it passed that filter
    // at the commit that took it. The take-up's field is empty.
    if (!held.empty())
        (void)text_editor::replace_selection(app.settings_editor, held);
    text_editor::select_whole_text(app.settings_editor);
    drop_.stage = FileDrop::Stage::Naming;
    // A MODAL OPEN damages the whole window (the settings editor's open
    // carries the rule).
    viewport.invalidate_all();
}

void GuiInputHandler::commit_drop_name() {
    if (!text_editor::is_active(app.settings_editor) ||
        app.settings_editor.kind != text_editor::Kind::ProjectName ||
        drop_.stage != FileDrop::Stage::Naming)
        return;
    const std::string name = app.settings_editor.pending;
    // THE REFUSAL, the editors' own shape (commit_trim_preset_name's): the
    // editor standing as it was, one composed sentence on stderr and the
    // card, which the editor door seats on the field's own error line.
    const auto reject = [&](const std::string& reason) {
        const std::string refusal = "Project name rejected: " + reason;
        std::fprintf(stderr, "warptempo_gui: %s\n", refusal.c_str());
        notifications.notify(AppState::NotificationClass::Normal, refusal);
    };
    if (auto why = project_name_refusal(name)) {
        reject(*why);
        return;
    }
    if (name == kDropStagingName) {
        reject("the name is '" + name + "'");
        return;
    }
    const std::filesystem::path folder =
        std::filesystem::path(app.device_config->projects_path) / name;
    // THE STORAGE'S OWN ANSWER: is anything at the name, whatever its shape
    // (the link itself, never its target).
    std::error_code ec;
    const std::filesystem::file_status status =
        std::filesystem::symlink_status(folder, ec);
    if (status.type() != std::filesystem::file_type::not_found) {
        if (ec) {
            std::fprintf(stderr,
                         "warptempo_gui: could not ask the storage of '%s': "
                         "%s\n",
                         folder.string().c_str(), ec.message().c_str());
            reject("the storage cannot hold the name");
            return;
        }
        // A NAME TAKEN: the question, the editor down first (a question
        // never stands with an editor).
        drop_.name           = name;
        drop_.replacing_open = name == app.project_name;
        settings_editor.exit_no_commit();
        drop_.stage = FileDrop::Stage::Asking;
        // THE QUESTION NAMES THE PIECE, single-quoted and spelled raw, as the
        // player's delete names its folder. Cancel / Replace, the affirmative
        // last (PromptState's fact (i)).
        app.prompt.present("Replace '" + name + "'?", kPromptCancelReplace,
                           DialogTrigger::DROP_REPLACE_CONFIRM);
        viewport.invalidate_all();
        return;
    }
    // A FREE NAME: ASK THE STORAGE ITSELF whether it can carry it — the
    // folder made and removed again, no table of characters of ours.
    ec.clear();
    std::filesystem::create_directory(folder, ec);
    if (ec) {
        std::fprintf(stderr,
                     "warptempo_gui: could not create '%s': %s\n",
                     folder.string().c_str(), ec.message().c_str());
        reject("the storage cannot hold the name");
        return;
    }
    // A folder that will not go again is a stderr line and no refusal: the
    // storage carried the name, and the placement removes the name's folder
    // whole before it makes it anew.
    std::filesystem::remove(folder, ec);
    if (ec) {
        std::fprintf(stderr,
                     "warptempo_gui: could not remove '%s' again: %s\n",
                     folder.string().c_str(), ec.message().c_str());
    }
    drop_.name           = name;
    drop_.replacing_open = false;
    settings_editor.exit_no_commit();
    start_drop_copy();
}

void GuiInputHandler::cancel_drop_name() {
    settings_editor.exit_no_commit();
    end_file_drop();
}

void GuiInputHandler::answer_drop_replace() {
    if (drop_.stage != FileDrop::Stage::Asking) return;
    start_drop_copy();
    // A SCORE'S LIST, which stood under the question, goes down under the
    // work's page (add_score_pick's order); a WAV's road has no list.
    if (drop_.kind == GuiFileOfferKind::ScoreZip) close_picker();
}

void GuiInputHandler::cancel_drop_replace() {
    if (drop_.stage != FileDrop::Stage::Asking) return;
    switch (drop_.kind) {
        case GuiFileOfferKind::Wav:
            open_drop_name_editor(drop_.name);
            return;
        case GuiFileOfferKind::ScoreZip:
            // THE LIST AS IT STOOD, still standing under the question that
            // has gone: its rows untouched and its lit row the row tapped
            // (folder_overlay_highlight_row lit it at the tap).
            drop_.name.clear();
            drop_.stage = FileDrop::Stage::Choosing;
            return;
    }
}

void GuiInputHandler::start_drop_copy() {
    drop_.size_bytes = offered_size_bytes(drop_.fd.get());
    // A modal surface is opening: the shared modal stop (a no-op, playback
    // stopped at the name's editor; spelled for the opener's shape,
    // open_batch_progress's).
    playback_lifecycle.stop_playback_for_modal_open();
    AppState::BatchProgress& bp = app.batch_progress;
    bp            = AppState::BatchProgress{};
    bp.active     = true;
    bp.session    = text_editor::next_session_id();
    bp.copy       = true;
    bp.copy_done  = 0;
    bp.copy_total = drop_.size_bytes;
    switch (drop_.kind) {
        case GuiFileOfferKind::Wav:
            drop_copy_.start(drop_.fd.get(), drop_staging_of(app));
            break;
        case GuiFileOfferKind::ScoreZip:
            // THE TWO PASSES, into the picked project; the bar's first total
            // the worker's (twice the zip's size, GuiDropCopy's class
            // comment).
            drop_copy_.start_score(
                drop_.fd.get(), drop_staging_of(app),
                std::filesystem::path(app.device_config->projects_path) /
                    drop_.name,
                drop_.size_bytes);
            bp.copy_total = drop_copy_.total_bytes();
            break;
    }
    drop_.stage = FileDrop::Stage::Copying;
    // A modal OPEN damages the whole window (open_batch_progress's rule).
    viewport.invalidate_all();
}

void GuiInputHandler::cancel_drop_copy() {
    if (drop_.stage != FileDrop::Stage::Copying) return;
    // Refused only past a score's swap's claim, which then runs whole.
    if (drop_copy_.request_cancel()) drop_.cancel_asked = true;
}

void GuiInputHandler::finish_drop_copy() {
    const GuiDropCopy::Result result = drop_copy_.take_result();
    const std::filesystem::path staging = drop_staging_of(app);
    drop_.fd.reset();
    close_batch_progress();
    // A CANCEL TAKEN IS A CANCEL (the declaration's): the WAV's copy whole
    // is placed nowhere, and a score's failure is not told. A score swapped
    // in never meets a taken cancel: the swap's claim refuses every cancel
    // after it and is refused by every cancel before it (GuiDropCopy).
    const GuiDropCopy::Outcome outcome =
        drop_.cancel_asked ? GuiDropCopy::Outcome::Cancelled : result.outcome;
    switch (outcome) {
        case GuiDropCopy::Outcome::Cancelled:
            remove_drop_staging(staging);
            end_file_drop();
            return;
        case GuiDropCopy::Outcome::Failed:
            if (drop_.kind == GuiFileOfferKind::ScoreZip) {
                // A SCORE'S IO CLASS, either pass (the copy, the unpack's
                // reads and writes, the swap's renames): one clause that
                // names no step, the step on stderr.
                std::fprintf(stderr,
                             "warptempo_gui: The offered score could not be "
                             "added: %s\n",
                             result.diagnostic.c_str());
                remove_drop_staging(staging);
                // THE LIVE STATE FOLLOWS THE DISK (the score's Delete's rule,
                // score_viewer.h's THE DELETE): a failure inside the swap
                // may have replaced files already, so the open project's
                // score is read again by the seat's own body, before the
                // notice.
                seat_added_score();
                notifications.notify(AppState::NotificationClass::Critical,
                                     "The score could not be added");
                end_file_drop();
                return;
            }
            std::fprintf(stderr,
                         "warptempo_gui: The offered file could not be "
                         "copied: %s\n",
                         result.diagnostic.c_str());
            remove_drop_staging(staging);
            notifications.notify(AppState::NotificationClass::Critical,
                                 "The file could not be copied");
            end_file_drop();
            return;
        // A SCORE'S THREE OWN ENDS (the declaration's): the strict read's
        // refusal and a wrong CRC-32, each one failure notice in words of
        // its own, the project as it stood; and the score swapped in.
        case GuiDropCopy::Outcome::Refused:
            std::fprintf(stderr,
                         "warptempo_gui: The offered zip is not a score "
                         "zip: %s\n",
                         result.diagnostic.c_str());
            remove_drop_staging(staging);
            notifications.notify(AppState::NotificationClass::Critical,
                                 "Not a score zip");
            end_file_drop();
            return;
        case GuiDropCopy::Outcome::Damaged:
            std::fprintf(stderr,
                         "warptempo_gui: The offered score zip is damaged: "
                         "%s\n",
                         result.diagnostic.c_str());
            remove_drop_staging(staging);
            notifications.notify(AppState::NotificationClass::Critical,
                                 "The score zip is damaged");
            end_file_drop();
            return;
        case GuiDropCopy::Outcome::ScoreAdded:
            remove_drop_staging(staging);
            seat_added_score();
            std::fprintf(stderr,
                         "warptempo_gui: added a dropped score to '%s'\n",
                         drop_.name.c_str());
            notifications.notify(AppState::NotificationClass::Normal,
                                 "Score added to '" + drop_.name + "'");
            end_file_drop();
            return;
        case GuiDropCopy::Outcome::Copied:
            break;
    }
    if (auto failure = offered_source_dry_run(staging)) {
        std::fprintf(stderr,
                     "warptempo_gui: The offered file was refused: %s\n",
                     failure->diagnostic.c_str());
        remove_drop_staging(staging);
        notifications.notify(AppState::NotificationClass::Critical,
                             failure->display);
        end_file_drop();
        return;
    }
    close_for_drop();
}

// THE CHOSEN PROJECT'S SCORE IS ITS OWN FOLDER (the contract is at the
// declaration): the swap into it was the seat, and only the open project
// has anything to read again — after a swap completed, and after a failed
// one, which may have replaced files already (finish_drop_copy's two ends).
void GuiInputHandler::seat_added_score() {
    // THE OPEN PROJECT: its score read again as the load reads it (the
    // viewer stands closed: the take-up left it, and neither the list nor
    // the page lets it open).
    if (drop_.name == app.project_name)
        read_score_table(app, score_viewer_project_folder(app));
}

void GuiInputHandler::close_for_drop() {
    app.reopen_project = drop_.name;
    // THE FILE'S NAME IN ITS FOLDER, decided here and nowhere else, before
    // the close and so before the placement removes anything: the offered
    // file's own where it is one the folder can take as its source and the
    // storage takes, else the project's (dropped_source_file_name,
    // file_drop.h, the rule).
    app.reopen_drop_file = dropped_source_file_name(
        drop_.offered_name, drop_.name,
        std::filesystem::path(app.device_config->projects_path));
    drop_.stage = FileDrop::Stage::Closing;
    prompt.request_close(GuiCloseTarget::Drop,
                         /*question_asked=*/drop_.replacing_open);
}

void GuiInputHandler::cancel_drop_close() {
    if (drop_.stage != FileDrop::Stage::Closing) return;
    app.reopen_project.clear();
    app.reopen_drop_file.clear();
    remove_drop_staging(drop_staging_of(app));
    end_file_drop();
}

void GuiInputHandler::end_file_drop() {
    drop_ = FileDrop{};
}

// THE `h` VIEW'S LOAD IN PLACE — bare `'` there, and its road alone (architect
// 2026-08-28: "we can keep the single quote for load in place because that
// still works in the history view"). IT ACTS ON THE VIEWED MEMBER WITH NO LIST
// (architect 2026-08-29, retiring the one-day history picker as
// "overengineered; I don't really need it"): `,` and `.` already walk the
// members and the lane already shows the one the walk stands on, so the key
// raises THE CONFIRMATION straight away — the render player's own prompt body
// with the walk member as its subject, "Load '<member label>' in place?",
// Cancel / Load, the buttons its one road (architect 2026-10-30).
//
// THE MODE IS THE CALLER'S GATE rather than a term of this body: the one key
// caller is on_key's `'` arm under history_mode.active, which is where the
// fork between this act and the player lives. THE EMPTY WALK IS THE
// ALLOWLIST'S: the mode opens on an EMPTY commit walk, and the honest gate
// against a walk with no member is the `'` admission's own term
// (history_mode_key_blocked — the chord is refused and the Load in Place
// key greys from the same line), restated below as a guard so the body is
// correct from any caller. No-op with no source loaded. Its own stop runs
// only when the prompt actually opens (after every guard), so a refused
// raise makes none of this body's; its key's press has stopped at the key's
// door already (the stop rule, playback_lifecycle.h), and the gate is what
// a road that is no key's press would meet.
void GuiInputHandler::history_load_in_place() {
    if (!app.history_mode.active) return;
    if (app.prompt.active || keyboard_modal_editor_active()) return;
    if (render_player_active() || picker_active()) return;
    if (app.source_audio_path.empty()) return;
    const std::size_t count = app.history_mode.walk_count();
    if (count == 0) return;
    const std::size_t member = app.history_mode.walk_index();
    if (member >= count) return;

    playback_lifecycle.stop_playback_for_modal_open();
    // THE SUBJECT IS PARKED, not the act: the prompt answers back through the
    // input-handler back-pointer and confirm_load_in_place forks on which of
    // the two subjects is standing (the player's entry, or this member).
    app.history_mode.pending_load_member = member;
    // The member in the ONE spelling both walks share (member_label — the
    // short SHA on the Remote tab, on the Local one the state's signed
    // distance from the save, "Load '+1' in place?"; architect 2026-11-27).
    // THE TEXT IS COMPOSED
    // HERE, ONCE, and the parked index is what the answer acts on; neither
    // can drift apart
    // while the question stands, the local timeline and its saved reference
    // being frozen under the view and every act that could move them silent
    // under a question (the car console's admits() refuses under a prompt
    // and in the view). Cancel / Load, the affirmative last, as on every
    // prompt.
    app.prompt.present(
        "Load '" + app.history_mode.member_label(member, app.history) +
            "' in place?",
        kPromptCancelLoad,
        DialogTrigger::LOAD_IN_PLACE_CONFIRM);
    viewport.invalidate_all();
}

// -- The picker's shared machinery --------------------------------------------

// The list's two highlight mechanics (folder_overlay.h's set_highlight and
// move_highlight). They damage nothing: the list and its buttons are the
// Material chrome's, republished through the OVERLAY section
// (ui_snapshot.cpp). THE SEAT IS THE ROW TAP'S (its one caller,
// folder_overlay_highlight_row), the walk the highlight pair's.
void GuiInputHandler::picker_set_highlight(int index) {
    if (!app.picker.active) return;
    (void)folder_overlay::set_highlight(app, index);
}

void GuiInputHandler::picker_move_highlight(int delta) {
    if (!app.picker.active) return;
    (void)folder_overlay::move_highlight(app, delta);
}

// THE LINE EDITOR'S ONE WORD (AppState::value_page, the contract
// there): the standing list's owner tag — written by the four openers of a
// line editor from a list just before their close_picker.
void GuiInputHandler::seat_value_page() {
    app.value_page.opener = app.folder_overlay.owner;
}

// THE ONE CLOSE BODY (the caller inventory is at the
// declaration). THE OVERLAY LEAVES WITH THE PICKER: the reset restores
// Owner::None, which IS the band's standing predicate answering false. The
// damage is the whole window, as the open's is; the roster's grey lifts
// through the KEYS section's publish.
// THE ADD SCORE LIST CLOSED IS ITS DROP'S END where the drop still stands at
// it (close_add_score_list).
void GuiInputHandler::close_picker() {
    if (!app.picker.active) return;
    const bool add_score =
        app.folder_overlay.owner == AppState::FolderOverlay::Owner::AddScore;
    app.picker         = AppState::Picker{};
    app.folder_overlay = AppState::FolderOverlay{};
    viewport.invalidate_all();
    if (add_score) close_add_score_list();
}


// THE PICKER'S KEY ROUTER — the whole chord vocabulary while a picker
// stands, in route_render_player_key's shape (the contract is at the
// declaration).
void GuiInputHandler::route_picker_key(GuiKey key, GuiInputState mods) {
    const bool ctrl  = mods.ctrl;
    const bool shift = mods.shift;
    const bool alt   = mods.alt;
    const bool bare  = !ctrl && !shift && !alt;

    // THE OPENER ARMS ARE THE WHOLE VOCABULARY
    // (architect 2026-10-30: the
    // roster and the editors' keys are the two producers of every key;
    // no editor stands under a picker, every content's editor opening only
    // after its close, and the one roster tap the picker's veil admits
    // is the content's own opener's,
    // overlay_admits_button at
    // run_roster_key). Every other act the picker has is its
    // row's tap or a button, reached through the chrome's RowTap and
    // OverlayAct commands (input_ui_commands.cpp), never here.
    // Every picker content (AppState::FolderOverlay::Owner) shares this
    // router and the overlay's tag says
    // whose opener a chord is, so each content's opener chords act under it
    // alone. The settings page and the value list it swaps in share ONE
    // opener, the Settings key (is_folder_overlay_opener, 2026-10-28); the
    // add score list has none, so no chord acts under it.
    const bool project_picker =
        app.folder_overlay.owner == AppState::FolderOverlay::Owner::ProjectPicker;
    const bool settings_opener =
        app.folder_overlay.owner == AppState::FolderOverlay::Owner::SettingsPage ||
        app.folder_overlay.owner == AppState::FolderOverlay::Owner::ValueList;
    const bool trim_presets =
        app.folder_overlay.owner == AppState::FolderOverlay::Owner::TrimPresets;
    const bool bpm_form =
        app.folder_overlay.owner == AppState::FolderOverlay::Owner::BpmForm;

    // CTRL+O CLOSES THE PROJECT PICKER (architect 2026-10-25: the key that
    // opens an overlay is the way out of it, as bare `l` is the player's):
    // the act the picker's Cancel button runs (close_picker, the one close
    // body), dispatched by the Open Project key's tap under the picker.
    if (project_picker && ctrl && !shift && !alt && key == GuiKeys::O) {
        close_picker();
        return;
    }

    // BARE `;` CLOSES THE SETTINGS PAGE AND THE VALUE LIST (architect
    // 2026-10-25 for the list, 2026-10-28 for the page, the same rule one
    // content over): the Settings key's tap under either, the opener's own
    // chord, runs the one close body — under the swapped-in list too, the
    // whole panel closing with nothing applied, the opener key being the way
    // out of the panel where Cancel returns to the page (architect
    // 2026-10-28: "setup button still should close the whole panel").
    if (settings_opener && bare && key == GuiKeys::Semicolon) {
        close_picker();
        return;
    }

    // BARE `t` CLOSES THE TRIM PRESETS LIST (architect 2026-10-28, the
    // same rule one content over): the PRESETS key's tap under the list, the
    // opener's own chord, runs the one close body.
    if (trim_presets && bare && key == GuiKeys::T) {
        close_picker();
        return;
    }

    // CTRL+B CLOSES THE BPM FORM AND THE MODE WITH IT (architect 2026-10-29,
    // the same rule one content over): the BPM key's tap under the form,
    // the opener's own chord, runs the form's close (close_bpm_form), as its
    // Cancel does.
    if (bpm_form && ctrl && !shift && !alt && key == GuiKeys::B) {
        close_bpm_form();
        return;
    }

    // NO OPENER'S HELD CHORD HAS AN ARM HERE (architect 2026-12-18: no
    // opener's hold under its own page, the rule and its reason at
    // redesign_button_hold_published, app_state.h): every picker content's
    // page covers the roster, so OPEN PROJECT's Ctrl+Alt+O (Revert) and
    // PRESETS' Shift+T (Reset Trim) have no producer while it stands and
    // are not published there; a held tap that crossed the page's opening
    // publish is consumed here as every other key is.
}

// The phase-reset clipboard family and the I / K / L letter-key handlers. See
// the declaration for the chord list.
// THE CLIPBOARD CHORDS' SHARED SENTENCES (architect 2026-08-30, the
// strictness ruling). THREE CHORDS — the phase-reset propagate's copy and its
// two pastes: where two chords refuse on the same fact they say the same
// words and the literal lives once.
//
// kSelectOneRun's readers: the PHASE copy's contiguity
// arm and the BPM sweep's below — the same test on the same set for the same
// reason (the run must have one span meaning), so they answer in one
// sentence.
constexpr const char* kSelectOneRun =
    "Select one consecutive run of markers";
// The two pastes' empty-clipboard answer.
constexpr const char* kNothingCopiedYet = "Nothing has been copied yet";
// The pastes' anchor gate, two readers — the paste is anchored on a selected
// warp marker.
constexpr const char* kSelectOneAnchor =
    "Select exactly one marker to paste onto";
constexpr const char* kPastePhaseOntoWarp =
    "Phase resets are pasted onto warp markers";
// THE PHASE COPY'S "NOTHING TO CAPTURE" SENTENCE (2026-08-30), the
// kNothingMatched twin on the copy side (propagate_blocks.h): its membership
// is warp_marker_propagates — labeled AND effectively enabled — so a run of
// unlabeled or disabled markers captures nothing. That is a REFUSAL asked
// before the clipboard is touched (2026-09-24; phase_reset_copy_captures),
// so the clipboard keeps what it held. It names the membership rather than the label alone because a
// labeled but disabled marker propagates nothing either. ONE READER, the
// phase copy.
constexpr const char* kNothingToCopy =
    "No labeled, enabled markers are selected, so nothing was copied";
// THE FAMILY'S STRUCK-RANGE SENTENCE (architect 2026-11-17: "phase rest copy
// and apste shoudl fails and card saying something like 'range contains
// struck marker'"): the struck rung of both ladders (phase_reset_propagate.h,
// where both ranges are defined), ONE CONSTANT FOR THREE READERS — the bare P
// arm and the two pastes through card_phase_reset_paste_refusal. Nothing is
// copied or pasted and the clipboard stands.
constexpr const char* kRangeHoldsStruckMarker =
    "The range contains a struck marker";

// THE TWO PASTES' SHARED LADDER, CARDED — phase_reset_paste_refusal
// (phase_reset_propagate.h) is the decision, read by both arms below; this
// is its sentences, the struck rung's (2026-11-17) asked here, ahead of the
// confirmation prompt and of either paste's first write. True = refused and
// carded.
bool GuiInputHandler::card_phase_reset_paste_refusal() {
    const char* sentence = nullptr;
    switch (phase_reset_paste_refusal(app, audio)) {
        case PhaseResetPasteRefusal::NotWarpColumn:
            sentence = kPastePhaseOntoWarp;
            break;
        case PhaseResetPasteRefusal::ClipboardEmpty:
            sentence = kNothingCopiedYet;
            break;
        case PhaseResetPasteRefusal::NotOneAnchor:
            sentence = kSelectOneAnchor;
            break;
        case PhaseResetPasteRefusal::StruckInRange:
            sentence = kRangeHoldsStruckMarker;
            break;
        case PhaseResetPasteRefusal::None:
            return false;
    }
    notifications.notify(AppState::NotificationClass::Normal, sentence);
    return true;
}

bool GuiInputHandler::handle_mode_keys(GuiKey key, GuiInputState mods) {
    const bool ctrl  = mods.ctrl;
    const bool shift = mods.shift;
    const bool alt   = mods.alt;

    // BARE P: copy phase reset placements from the selected warp markers
    // into the session clipboard (architect 2026-10-24, the Copy Phase Resets
    // key's plain press). Section-based (architect 2026-07-23):
    // each selected marker contributes the block it owns — its time to the next
    // EFFECTIVELY-ENABLED marker's time, or to the song end when none follows
    // (a disabled marker never reaches the warp map, so it bounds no section;
    // the extent rule is stated in full at section_end_index,
    // warpmarkers.h). The set
    // must be a CONTIGUOUS run: the paste walks every labeled
    // destination block from the anchor and matches the clipboard in strict
    // lockstep, so a disjoint clipboard (labeled blocks A, C with a labeled B
    // unselected in the gap) would diverge at the first gap and never paste C.
    // The clipboard carries no gap representation, so contiguity is what keeps
    // the two label sequences aligned — the SAME gate the `m` sweep takes
    // (extent == count). Unlabeled markers inside the run still contribute no
    // block, and the paste's destination walk skips unlabeled markers
    // identically, so the two label sequences stay aligned regardless.
    // W-mode only. EVERY REFUSAL IN THE THREE CLIPBOARD CHORDS SAYS SO ON A
    // CARD (architect 2026-08-30, the strictness ruling), each naming the
    // gate it failed.
    if (is_phase_reset_copy_key(key, mods)) {
        // THE LADDER IS phase_reset_copy_refusal (phase_reset_propagate.h),
        // the one decision the Copy Phase Resets key greys on (2026-10-24,
        // phase_reset_copy_actionable), so a lit key's press passes it and a
        // keyboard press cards each rung. Its first rung is the WARP COLUMN
        // (architect 2026-10-21: "phase clipboard only in warp"). Each rung
        // cards in its own sentence. The contiguity rung is the `m` sweep's
        // own test. THE NOTHING-TO-COPY RUNG IS ASKED BEFORE THE CLIPBOARD IS
        // TOUCHED (2026-09-24): a run holding no labeled, enabled marker
        // captures nothing, and a copy that ran would erase whatever the
        // clipboard held, so it refuses on kNothingToCopy and the clipboard
        // stands. PAST IT THE
        // STRUCK RUNG (architect 2026-11-17: "phase rest copy and apste
        // shoudl fails and card saying something like 'range contains struck
        // marker'"): a struck warp row in the copy's range refuses on
        // kRangeHoldsStruckMarker, the clipboard standing too.
        switch (phase_reset_copy_refusal(app, audio)) {
            case PhaseResetCopyRefusal::NotWarpColumn:
                notifications.notify(AppState::NotificationClass::Normal,
                                     "Phase resets are copied from warp markers");
                return true;
            case PhaseResetCopyRefusal::NothingSelected:
                notifications.notify(
                    AppState::NotificationClass::Normal,
                    "Select the markers whose phase resets to copy");
                return true;
            case PhaseResetCopyRefusal::NotOneRun:
                notifications.notify(AppState::NotificationClass::Normal,
                                     kSelectOneRun);
                return true;
            case PhaseResetCopyRefusal::NothingToCopy:
                notifications.notify(AppState::NotificationClass::Normal,
                                     kNothingToCopy);
                return true;
            case PhaseResetCopyRefusal::StruckInRange:
                notifications.notify(AppState::NotificationClass::Normal,
                                     kRangeHoldsStruckMarker);
                return true;
            case PhaseResetCopyRefusal::None:
                break;
        }
        // THE SELECTION IS SPENT (architect 2026-09-12, the lamps resolved by
        // use case): a copy is one of the acts he named — "copy/paste
        // reset/measure" — so a copy that runs ends Add to selection's
        // building pass. Past every refusal, the nothing-to-copy rung
        // included (selection_consumed, app_state.h,
        // where the class lives).
        selection_consumed(app);
        phase_reset_propagate.copy_from_selection();
        // THE COPY SAYS SO (architect 2026-08-30, the strictness ruling's
        // invariant that an accepted press shows something): the captured
        // blocks are this process's own clipboard (PhaseResetPropagate),
        // which no surface paints and the system does not see, so the card
        // is the press's one answer. The card is
        // the ARM'S: the propagate's COPY body carries no sentence of its own
        // (unlike the pastes beside it). THE KEY INHERITS IT: the Copy Phase
        // Resets button's plain press is this chord.
        notifications.notify(AppState::NotificationClass::Normal,
                             "Copied the selected markers' phase resets");
        return true;
    }

    // CTRL+P: paste clipboard phase resets onto the destination anchored at
    // the single selected warp marker (architect 2026-10-24; the PASTE key's
    // base chord, 2026-11-08). W-mode only; the four gates — the P view, an
    // empty clipboard, a selection that is not exactly one marker and a
    // struck warp row in the destination range (2026-11-17; the ladder's
    // struck rung, asked before the prompt opens) — EACH SAY SO ON A CARD
    // (2026-08-30, the strictness ruling; the sentences are the family's
    // shared literals, so the three clipboard chords answer one state in one
    // wording). NO GESTURE-CLASS STDERR: a wrong selection count is an ordinary "not ready
    // yet" state the user can see on screen, not a fault worth a terminal
    // line — the card is the whole answer.
    // Opens a confirmation prompt before any mutation.
    if (is_phase_reset_paste_key(key, mods)) {
        if (card_phase_reset_paste_refusal()) return true;
        phase_reset_propagate.open_paste_confirmation();
        return true;
    }

    // CTRL+SHIFT+P: propagate the enabled/disabled *state* of clipboard
    // placements onto the matching destination region's phase resets, in
    // order (architect 2026-10-24; the PASTE key's hold, 2026-11-08).
    // Positions are not modified. W-mode only; its four gates are its Ctrl+P
    // sibling's term for term and CARD in that sibling's own sentences
    // (2026-08-30), where the rationale is stated. Unlike Ctrl+P, no
    // confirmation question — applies directly. Divergence/mismatch is
    // reported on a notification card.
    if (is_phase_reset_state_paste_key(key, mods)) {
        // THE FOUR GATES ARE ITS SIBLING'S, TERM FOR TERM, so they answer in
        // its sentences (2026-08-30): it is the same family, and a silent arm
        // beside two that speak would be drift.
        if (card_phase_reset_paste_refusal()) return true;
        phase_reset_propagate.paste_state_apply();
        return true;
    }

    // `i` (no modifiers) toggles grid iterations, IN EITHER COLUMN (the arm
    // below carries the ruling), AND IT LIGHTS THE MODE FOR THE COLUMN IT IS
    // PRESSED IN, which the lock then holds still — IN TARGET VIEW, crossing
    // there first when pressed in source (2026-09-13). The
    // editor-active branch above already swallows any
    // keystroke while an editor stands, so this code only
    // runs with no active editor. Toggling repaints the top strip
    // so the bound cells appear or vanish in one frame.
    if (key == GuiKeys::I && !ctrl && !shift && !alt) {
        // THE MODE IS ONE LAMP ADMITTED IN BOTH COLUMNS (architect
        // 2026-09-09): the phase-reset column has an iteration bracket of its
        // own — a HOP bracket over the reset's position — and one `I` admits
        // both. So this arm has NO COLUMN TEST at all.
        //
        // AND THE LAMP IS LIT FOR ONE COLUMN AT A TIME — the column it was
        // pressed in (architect 2026-09-10: "I'm usually in target mode, and
        // then, either in warp or phase, I press iterations mode in whatever
        // mode I want it to be located in. So the iterations land wherever I'm
        // looking, and they stay there for the duration of the lamp being
        // lit."). It needs NO STAMP: THE W/P SWITCH IS ONE OF THE ACTS THE ITERATION LOCK REFUSES
        // (the four absolute view selectors, bare 1/2/3/4, at
        // iteration_lock_key_blocked; the view pairs' four buttons grey with
        // the key carding the sentence), so the column cannot move while the lamp stands
        // and `iteration_column_lit` reads the LIVE column. There is no
        // second lamp, no second key and no column term on this button — and
        // no other column to stand on while lit.
        //
        // AND THE MODE LIVES IN TARGET VIEW ALONE (architect 2026-09-13), so
        // the ON edge pressed in SOURCE view CROSSES TO TARGET FIRST, through
        // the S/T chokepoint, below, past every refusal, a refused entry
        // stopping the whole press. The column is unchanged: S+W lights in
        // T+W and S+P in T+P (S+P a source view too, architect 2026-10-12).
        // While the lamp
        // stands the lock refuses every road back to source (the four
        // selectors are iteration_lock_key_blocked's
        // delta (a)), so the OFF edge always runs in target and needs no
        // crossing;
        // the invariant is stated once at AppState::iteration_mode_enabled.
        // THE READ-ONLY LOCK IS THE WHOLE OF WHAT
        // THE GRID ITERATIONS KEY'S FACE READS (redesign_button_enabled,
        // app_state.h) — a press in source view is live, its crossing being
        // part of the act, so the face greys for no view (the twin rule) —
        // and the lock refuses the ON edge for the same one reason in every
        // view: with the lamp dark the key is not on read_only_key_blocked's
        // allowlist, a view-independent gate that runs above this dispatch,
        // which answers whenever the ACTIVE tab is locked.
        //
        // THE LOCK'S SUBJECT IS THE ACTIVE TAB, LIKE EVERY OTHER READ-ONLY
        // REFUSAL (architect 2026-10-13: "allow iterations mode … on a tab if
        // it does not have readonly set, even if the other does. reasoning:
        // all other modifications are allowed in this configuration in the
        // open tab, only iterations mode … singled out"), so this arm asks no
        // lock of its own: the other tab's bit is no part of the question.
        // A TAB SWITCH UNDER THE LAMP CAN THEN STAND ON A LOCKED TAB with the
        // lamp lit (the composition is at authoring_locked, app_state.h); the
        // OFF EDGE reaches this arm there too, the wider list admitting bare
        // `i` while the lamp stands (is_iteration_off_edge), so the toggle-off
        // below is always reachable. The Grid Iterations key is lit under
        // the lamp and greys on the active tab's bit otherwise
        // (redesign_button_enabled's IconIter arm, app_state.h), so the face
        // and the key refuse together.
        // ADD TO SELECTION NEEDS NO REFUSAL HERE (architect 2026-09-12, the
        // lamps resolved by use case: "most of the conflicts are conflicts
        // because they indicate different use cases; we analyze the use cases
        // and target them as such"). The USE CASES are sequential rather than
        // rival: raising the bound cells is an act that says the selecting is
        // over. So the ON EDGE below PUTS THAT LAMP OUT, through the act
        // class's own writer. THE OTHER DIRECTION IS NO REFUSAL EITHER
        // (2026-09-19): the pair CAN stand together, the sticky ctrl folding a
        // plain press into the toggle on the PAYLOAD BOX alone, so a bound
        // cell keeps the plain press it is addressed by; bare `k` is outside
        // the lock's delta (a) (iteration_lock_key_blocked, above) and Add to
        // Selection greys nowhere.
        // THE CROSSING, ON THE ON EDGE ALONE AND PAST EVERY REFUSAL ABOVE (the
        // gate's read-only and modal refusals), so a refused `i` switches
        // nothing. switch_active_audio_view_to
        // is the SAME chokepoint the absolute selectors run, so
        // every invariant it owns — the entry validation, the domain
        // translation of playhead and viewport, the editor teardown, the
        // re-warp — arrives by construction. A REFUSED ENTRY STOPS THE WHOLE
        // PRESS with the mode still dark: the entry gate refuses silently on
        // one stderr line (the tripwire class, unreachable from
        // program-written input), and lighting the mode in source view is the
        // one state the ruling deletes. The verdict is read off the state the
        // chokepoint writes, as Shift+S and the absolute selectors read it.
        // AND THE CANVAS COLUMN SLIDES UP TO TARGET (architect 2026-12-04;
        // canvas_scroll.h's THE SLIDE, WHICH SWITCHES SLIDE): asked right
        // after the crossing, the act itself at once as ever. The off edge
        // crosses nothing, so it asks nothing.
        if (!app.iteration_mode_enabled && app.active_audio_view == 'S') {
            switch_active_audio_view_to('T');
            if (app.active_audio_view != 'T') return true;   // entry refused
            slide_view_switch('S');
        }
        if (app.iteration_mode_enabled) {
            // Turning iteration mode OFF wipes BOTH stores' session-only iter
            // brackets — exiting the mode is the clear (wipe_iter_state,
            // shared with the sweep's success tail so the two exit routes
            // cannot drift). Runs before the flag flips.
            // THE WIPE IS THE ONE THE SWEEP'S SUCCESS
            // TAIL RUNS (architect 2026-08-07, argued at
            // run_iteration_sweep_render's tail in
            // full): iter brackets are session-only fields, never serialized
            // and excluded from the render recipe, so the write reaches
            // neither disk nor a render — and it pushes no undo entry either
            // (2026-09-10), the bracket being outside the undo domain, so the
            // clear is FINAL and the mode's own lamp is the warning.
            flag_editor.wipe_iter_state();
        }
        app.iteration_mode_enabled = !app.iteration_mode_enabled;
        // ENTERING OR LEAVING THE MODE PUTS THE VALUE DRAG LAMP OUT (architect
        // 2026-10-11, "it's simpler that way"; AppState::value_drag_lamp):
        // through the mode the drag is armed by the mode itself
        // (value_drag_armed), and on the way out the lamp is dark. Both
        // edges, the same write; the sweep's success tail, the mode's other
        // exit road, makes it too. The bottom lane's damage below, on both
        // edges, covers the button's face.
        app.value_drag_lamp = false;
        // AND THE ON EDGE SPENDS THE SELECTION, ON BOTH COLUMNS (architect
        // 2026-09-12): the bound cells are addressed one marker at a time and
        // by a PLAIN press, so entering the mode is exactly the moment a built
        // selection has been handed over to the act — the same use-case edge
        // every marker verb takes, said through the one writer
        // (selection_consumed, app_state.h, where the class's inventory and its
        // placement rule live). BOTH COLUMNS because both paint cells: the warp
        // column's cents and the phase column's hops are addressed by the same
        // press. The ON edge alone: leaving the mode leaves add to selection
        // exactly as it stands.
        //
        // THE DAMAGE IS THE TOP STRIP'S on both edges: the bound cells
        // appear or vanish in the marker lane in one frame. The Grid
        // Iterations lamp, the Add to Selection lamp and the Toggle Value
        // Drag key (lit and grey through the mode, 2026-10-11) are the
        // chrome's, following the bits at the KEYS section's publish.
        if (app.iteration_mode_enabled) selection_consumed(app);
        viewport.invalidate_top_strip();
        return true;
    }

    // Ctrl+B: open the BPM form on the FIRST of a contiguous
    // run of selected markers whose sections define the sweep span. The warp
    // column only, in either audio view (architect 2026-12-24), and the P
    // column is answered on a card. MUTUAL EXCLUSION WITH
    // GRID ITERATIONS IS A REFUSAL AND NOT A SWAP (architect 2026-09-10:
    // "we should card the exit, because it is still one button automatically
    // affecting the other"): this arm cannot be reached under a lit lamp at
    // all — the keyboard gate eats this chord with the lock's card and the BPM
    // Iterations button greys — so nothing here turns the other lamp off.
    // The section rule (architect 2026-07-23, in its EFFECTIVE-PARTICIPATION
    // form, 2026-08-24):
    // a marker owns the section from itself to the next marker that
    // PARTICIPATES IN THE RENDER, and a marker trailed only by disabled ones
    // owns the section to the song end — so the selected run's LAST section is
    // INCLUDED, and it may run PAST disabled markers. section_end_index
    // (warpmarkers.h) is that rule's one owner, shared with the phase-reset
    // propagate. The gate requires a NON-EMPTY, CONTIGUOUS run of selected
    // markers with no effectively-enabled label_ref in
    // [owner .. boundary marker] inclusive, ONE TEMPO across the run
    // (2026-08-26; each selected marker a pass or the owner's own value) and
    // no enabled coincident member in the selected run; any other selection
    // is refused, and SAYS WHICH RULE IT BROKE (the arm-by-arm ruling is at
    // the first test below). THE LADDER IS bpm_sweep_plan, a const owner this
    // arm and the BPM Iterations key's face share (the contract is at its
    // declaration, app_state.h).
    // Under the contiguity rule every in-span marker up to the last
    // selected one IS selected, so a selected span-internal marker may be
    // disabled — and the sweep cell LEAVES IT EXACTLY AS IT IS (2026-08-29)
    // rather than converting it to a plain pass, as it leaves the disabled
    // markers the extended boundary sweeps in past it (a disabled marker is
    // invisible to the act in the span and out of it, the ruling at
    // bpm_cell_warp_markers, input_handler.h); a disabled OWNER is rejected
    // (bpm_popup_eligible_marker excludes disabled — a disabled owner's
    // rewrite would be render-inert).
    // There is no toggle-off branch: while the BPM FORM stands Ctrl+B is its
    // router's close (route_picker_key, close_bpm_form), while its line
    // editor stands the chord is consumed at the modal gate, and bpm mode
    // never rests without one of the two (AppState::bpm_mode_enabled names
    // every road out).
    if (key == GuiKeys::B && ctrl && !shift && !alt) {
        // EVERY ARM OF THIS GATE NAMES THE RULE IT BROKE (architect
        // 2026-08-30, the strictness ruling). The ladder is EIGHT tests deep
        // (bpm_sweep_plan's eight refusals; the ninth guard past them,
        // enter_bpm_mode's own bail, is the silent belt below),
        // and one indistinguishable non-response for all of them is the
        // state a card exists for. Each arm returns on its own sentence, so
        // ONE press raises ONE card carrying the FIRST rule the selection
        // failed; the sweep's own later refusals (the RENDER gate's bracket
        // walls) belong to the form and are untouched.
        //
        // THE LADDER IS bpm_sweep_plan (2026-09-04; warpmarkers_ops.cpp,
        // declared in app_state.h), because the BPM ITERATIONS KEY's face
        // needs the same verdict: one const walk this arm switches on for its
        // card and redesign_button_enabled asks for its grey — the roster's own
        // rule that a face never restates an act's condition. THE SENTENCES
        // STAY HERE, where the notifications are; the plan carries the verdict
        // and the two indices the act needs past it, the span's OWNER and its
        // section BOUNDARY. Each arm's reasoning follows its case.
        const BpmSweepPlan plan = bpm_sweep_plan(app, audio);
        switch (plan.refusal) {
            // THE WARP COLUMN, IN EITHER AUDIO VIEW (architect 2026-12-24:
            // the form writes renders, not the map on screen). Nothing of
            // the form or its sweep reads the view: the span's durations are
            // source frames of the store (bpm_sweep_bracket_admits,
            // render_bpm_sweep), every cell is a marker list and a settings
            // block of its own handed to the render worker, and the batch
            // stands under the progress page and ends in the render player
            // as every commanded render does from either view. The live
            // store is written by the form's session fields alone, which are
            // no input of the map.
            case BpmSweepRefusal::WrongColumn:
                notifications.notify(AppState::NotificationClass::Normal,
                                     "BPM iterations work on warp markers");
                return true;
            // Section-based span gate. A non-empty, contiguous run of selected
            // markers; the first owns, and the run covers the sections owned
            // by every selected marker (the last one's section included).
            case BpmSweepRefusal::NothingSelected:
                notifications.notify(
                    AppState::NotificationClass::Normal,
                    "Select the markers whose sections to sweep");
                return true;
            // A BELT against the selection layer's own invariant (indices in
            // range), carded like the rest rather than left mute: it is the
            // one arm whose sentence describes a state the user cannot read
            // off the screen, so silence here would be the worst of the eight.
            case BpmSweepRefusal::StaleSelection:
                notifications.notify(
                    AppState::NotificationClass::Normal,
                    "The selection no longer matches the markers");
                return true;
            // Contiguity: the sweep writes ONE owner tempo over ONE contiguous
            // span, and the shift-range select produces exactly contiguous
            // runs; a disjoint set has no single-span meaning here. The COPY
            // takes the SAME contiguity gate (its paste walks labeled blocks
            // in lockstep, so a gap would misalign the two label sequences).
            case BpmSweepRefusal::NotOneRun:
                notifications.notify(AppState::NotificationClass::Normal,
                                     kSelectOneRun);
                return true;
            // No EFFECTIVELY-ENABLED label_ref anywhere in
            // [owner .. min(boundary, n-1)] inclusive: every in-span marker
            // rewrites its tempo (a ref cannot take one), and the boundary
            // marker (when it exists) still cannot bound the span cleanly. An
            // effectively-disabled ref does not refuse — it takes no part in
            // the render, so it neither receives a rewritten tempo nor bounds
            // anything, which is exactly how the plan's boundary walk reads
            // it. That walk also covers the disabled markers between the last
            // selected one and the boundary, and passes over each for the same
            // reason.
            case BpmSweepRefusal::LabelRefInSpan:
                notifications.notify(
                    AppState::NotificationClass::Normal,
                    "A label reference lies inside or at the end of the span");
                return true;
            // Owner must satisfy the BPM-eligibility predicate (owning, no
            // ref, enabled).
            case BpmSweepRefusal::OwnerIneligible:
                notifications.notify(
                    AppState::NotificationClass::Normal,
                    "The first selected marker must own its tempo and be enabled");
                return true;
            // NO ENABLED SELECTED MARKER MAY BE A COINCIDENT MEMBER
            // (2026-11-17; the ref refusal's own class): the resolver's
            // stage 2 renders every enabled member of a coincident run — the
            // same frame or under one millisecond from a neighbor, disabled
            // rows counted — as a plain 1.00 owner, so a selected run holding
            // one, the owner or any later row, renders that cell at 1.00
            // whatever the editor derived and the span does not play at the
            // swept tempo (and when the owner's coincident partner is the
            // boundary itself the span is shorter than a millisecond or
            // empty). A disabled member renders nothing and passes. The
            // verdict is the classifier's, warp_coincident_members
            // (warp_frame_map_build.h — the render's stage 2 and the lane's
            // red cue consult the same one, and the plan reads it off that
            // cue's own cache), never re-spelled here.
            case BpmSweepRefusal::SpanCoincident:
                notifications.notify(
                    AppState::NotificationClass::Normal,
                    "A selected marker coincides with another");
                return true;
            // ONE TEMPO IN THE RUN (architect 2026-08-26): every selected
            // marker is a pass or carries the owner's own tempo — cents AND
            // typed scale, the effective value — else `m` refuses and says so,
            // like the other arrangement refusals above. The sweep rewrites
            // the span to ONE tempo and rescales everything outside it by THE
            // OWNER'S change (bpm_cell_warp_markers, input_handler.h), so a
            // run whose members disagreed would have its internal differences
            // erased while the rest of the map kept its shape — the very
            // deformation the rescale exists to prevent — and the rule is what
            // makes the owner's change the whole span's. Effectively-disabled
            // members pass over for the reason the ref scan passes over them:
            // they contribute no tempo to the render, and the cell never
            // rewrites them (2026-08-29), so a disagreeing disabled member has
            // nothing to erase. The scan covers the SELECTED run
            // [owner .. last_sel]; the disabled markers the boundary walk
            // sweeps in past it are render-inert by construction and were
            // never selected.
            case BpmSweepRefusal::MixedTempos:
                notifications.notify(AppState::NotificationClass::Normal,
                                     "Selected markers carry different tempos");
                return true;
            case BpmSweepRefusal::None:
                break;
        }
        const int owner    = plan.owner;
        const int boundary = plan.boundary;
        // enter_bpm_mode tags the owner and flips the mode flag; the span
        // endpoint is explicit, so record it on the owner and keep the whole
        // selected run highlighted as the span cue.
        flag_editor.enter_bpm_mode();
        // THE NINTH GUARD, THE ONE SILENT ONE, and unreachable (by
        // enter_bpm_mode's head): that route's five bails are the
        // W column, an empty selection, an out-of-range owner and
        // bpm_popup_eligible_marker — every one of them re-asked from the
        // ladder above, which has already carded it — plus a bpm mode already
        // standing, which cannot be: the mode never rests without its form,
        // and while the form stands Ctrl+B is its router's close and while
        // its line editor stands a consumed chord, neither reaching this
        // dispatch. So there is no state in which this fires and
        // no sentence to invent for it; it stays a defensive belt.
        if (!app.bpm_mode_enabled) return true;
        {
            auto& mvw = app.warpmarkers.markers_mut();
            mvw[owner].bpm_endpoint = boundary;
        }
        const std::set<int> span_selection = app.selected_markers;
        // THE BPM FORM OPENS (architect 2026-10-29), an overlay, so its open
        // takes the shared modal stop (stop_playback_for_modal_open, inside
        // open_bpm_form). Position is load-bearing: every refusal in the
        // guard ladder above — the column, the span's contiguity /
        // label_ref / eligibility tests, and enter_bpm_mode's own bail —
        // returns before reaching here, the open's own gating; the menu
        // row's tap has stopped a live play at the key's door whatever the
        // ladder answers (the stop rule at GuiPlaybackLifecycle::
        // stop_playback_if_playing's declaration). Space is the picker router's consumed
        // nothing and the line editor's typed character, so playback cannot
        // restart until the form closes.
        open_bpm_form(std::nullopt);
        // The open FOCUSES the owner and LANDS the playhead on it — the
        // marker lane owns the playhead (land_playhead_on_marker,
        // input_pointer.cpp), and the open hands the lane a new focus: the
        // EARLIEST selected (`owner` is the set's first member,
        // bpm_sweep_plan), while the focus that built this span sits
        // wherever the multi-select click left it. THE MEMBERSHIP STAYS THE
        // SPAN'S, through the whole-set replace (2026-11-05): one write, so
        // the select publishes every member's selected look in the same
        // event (the ONE-STATE RULE, paint_playheads) and no frame shows the
        // owner's alone. NOTHING re-derives a region here: the group's cue is
        // its members' selected flags plus the visible cursor on `owner`,
        // its line the owner's stem. No second land.
        selection.replace_selection(span_selection, owner);
        land_playhead_on_marker(app, audio, viewport, owner);
        // THE OPEN CENTERS THE OWNER IT MOVES THE PLAYHEAD TO, WHERE IT FINDS
        // IT OFF SCREEN (architect 2026-12-30, every act that has a subject
        // brings it on screen centered: BPM Iterations' open among what the
        // rule changes): the landing owner's Restore over the cursor just
        // landed (Viewport::land_subject — on screen nothing moves, off
        // screen centered at the zoom standing, no hold armed; one place
        // always fits, so the verdict is dropped). AT ONCE: the form's page
        // stands over the lanes at the act's end (canvas_scroll.h's WHICH
        // MOVES), so the camera's answer is the picture the main page shows
        // when the page leaves, the owner and the playhead on it in view.
        (void)viewport.land_subject(app.playhead_cursor_sample,
                                    app.playhead_cursor_sample,
                                    LandingKind::Restore);
        return true;
    }

    // `k` (no modifiers): toggle ADD TO SELECTION, the sticky ctrl (architect
    // 2026-08-18). It is `i`'s and `p`'s shape exactly — one bit, flipped both
    // ways by one key, with the chrome's key dispatching this
    // same chord — and THE ONLY ROUTE THAT LIGHTS THE BIT: no selection
    // mutator clears it (architect 2026-09-10); its off roads (an act that
    // spends the selection, its own sweep's lift, TRIM's lit edge and the
    // `h` view's entry), the posture and the shift rule are at
    // AppState::add_to_selection.
    //
    // IT HAS NO GATE AT ALL (architect 2026-09-19). GRID ITERATIONS IS
    // NARROWED INSTEAD, so a bound cell stays reachable under the sticky
    // ctrl (a modified press on a bound cell is the pointer's silent no-op):
    // the fold reaches the PAYLOAD BOX alone
    // (run_marker_click_act, input_pointer.cpp), a bound cell's plain press is
    // a plain press with both lamps lit, and the two stand together — which is
    // what a pointer road onto a multi-marker selection under the lamp needs,
    // this lamp being glass's fingertip road to ctrl (the S Pen's side button
    // is the other). Bare `i`'s ON edge puts
    // THIS lamp out (architect 2026-09-12), a use case ending rather than a
    // refusal.
    // THE VALUE DRAG LAMP IS NO GATE EITHER: the two may stand lit together
    // harmlessly by construction — with this one lit a PAYLOAD press arms
    // nothing, so no drag of a tempo begins there, the value drag's or the
    // tempo drag's, and the cursor answers Arrow on that box
    // (value_drag_posture, tempo_drag_posture, app_state.h); a bound cell's
    // drag is the posture's as usual.
    //
    // EVERY OTHER OMISSION IS DELIBERATE: it is legal in both
    // columns and both audio views, legal on a LOCKED
    // tab (read_only_key_blocked admits it, where it drops the marker verbs'
    // own chords), and LEGAL IN THE `h` VIEW (architect 2026-09-17: "it
    // should work in the Git history… so that I can select two events") —
    // history_mode_key_blocked admits the chord, so the press reaches this
    // arm from in there too and the lamp lights the same bit for the mode's
    // DIFF flags: a plain diff-flag press then runs the mode's ctrl body and
    // a waveform drag its sweep (architect 2026-11-27), a finger's roads onto
    // that multi-selection. It spells no stop of its own: its key's press has
    // stopped a live play at the door, as every key's does (architect
    // 2026-12-30; the stop rule at GuiPlaybackLifecycle::
    // stop_playback_if_playing's declaration), and the click that follows
    // runs the marker act's own stop.
    //
    // NO DAMAGE: nothing on the canvas reads the bit, and the key's lit
    // state is the chrome's, the KEYS section following the bit at the
    // tick's publish (ui_snapshot.cpp's write_keys).
    //
    // THE RADIO WITH TRIM (architect 2026-11-10, "1 radio"):
    // the lit edge puts the TRIM arm lamp out through its one writer
    // — each lamp arms the
    // next waveform drag, the two sweeps one drag apart; TRIM's key darkens
    // at the same publish. The off edge puts nothing
    // out. In the `h` view TRIM stands dark: the view's entry puts it out
    // (darken_sweep_lamps, architect 2026-11-25) and bare `w` is off
    // the view's allowlist.
    if (key == GuiKeys::K && !ctrl && !shift && !alt) {
        app.add_to_selection = !app.add_to_selection;
        if (app.add_to_selection && app.trim_armed) set_trim_armed(false);
        return true;
    }

    // BARE `[` (no modifiers): toggle THE VALUE DRAG LAMP (architect
    // 2026-10-11), the one-shot that arms the flag's value drag — lit,
    // every flag drag is the value drag in every view; dark, none is, each
    // a sideways one (the marker drag, or in T+W the tempo drag;
    // value_drag_posture and tempo_drag_posture, app_state.h, own the rule). `k`'s shape exactly:
    // one bit flipped both ways by one key, the chrome's Toggle
    // Value Drag key
    // dispatching this same chord. Its OTHER writer is the drag it arms
    // (ValueDragOps::commit puts it out at the lift of a value drag that
    // began). ITS GATES ARE ABOVE THIS DISPATCH: the read-only gate drops it
    // on a locked tab with the lock's card (every flag drag refuses there, so
    // the lamp would arm nothing), the grid-iterations gate admits it (the
    // bound cells are the drag's targets — delta (b)), and the `h` view's
    // allowlist refuses it (its flags arm no drag). UNDER GRID ITERATIONS IT
    // CHANGES NOTHING AND CARDS WHY (architect 2026-10-11): the lamp is
    // permanently lit there (value_drag_armed, app_state.h), the stored bit
    // dark and unread through the mode, and a bound chord is never silent —
    // kValueDragIterationsCard; the button greys lit there, so its press dies
    // before reaching this arm. IN THE PHASE RESET VIEW WITH THE MODE DARK
    // IT CHANGES NOTHING AND CARDS WHY (architect 2026-10-11, "it has
    // no meaning there"): no flag there is a target, the button greys unlit
    // (value_drag_armed), and the stored bit is left as it was —
    // kValueDragPhaseResetViewCard. It spells no stop of its own (its key's
    // press has stopped a live play at the door, as every key's does,
    // architect 2026-12-30) and
    // writes no store, no undo entry and no dirty mark. THE REPAINT IS THE
    // BOTTOM LANE'S, `k`'s reason: the lamp must light in the frame it was
    // asked for.
    if (key == GuiKeys::BracketLeft && !ctrl && !shift && !alt) {
        if (app.iteration_mode_enabled) {
            notifications.notify(AppState::NotificationClass::Normal,
                                 kValueDragIterationsCard);
            return true;
        }
        if (app.active_markers_view == 'P') {
            notifications.notify(AppState::NotificationClass::Normal,
                                 kValueDragPhaseResetViewCard);
            return true;
        }
        app.value_drag_lamp = !app.value_drag_lamp;
        return true;
    }

    // `l` (no modifiers): "Play renders" — THE RENDER PLAYER (architect
    // design 2026-08-28): the in-app player over the project's `tmp/` batch
    // cells, through the product's own engine. ONE PRODUCER: the chrome's
    // Play Renders key, whose tap dispatches exactly this bare chord (the
    // hardware keyboard is closed for good, platform_android.cpp's key arm).
    // The modal / editor / loading gates in on_key run before this handler,
    // so `l` is inert while any of them owns the keyboard. The `h` view's
    // allowlist does not admit it (architect 2026-12-07), and is read where
    // the roster is published (history_mode_disables_button), not here: the
    // key stands greyed in its seat in the view, so its tap never arrives
    // from there. Inside the player the key is the mode's own closer
    // (route_render_player_key) and never reaches here, so this arm opens.
    // The opener's card refusals are its own (GuiRenderPlayer::open).
    if (key == GuiKeys::L && !ctrl && !shift && !alt) {
        open_render_player();
        return true;
    }

    // SHIFT+L: THE PLAY RENDERS KEY'S HOLD (architect 2026-12-18: "on long
    // press, give the same prompt that a long press on delete inside the
    // render player would give. Similar to how the presets icon lets me
    // reset the trim") — the delete of every batch folder of this project,
    // never the archive, after the player's own question, with the player
    // down (raise_batch_folders_delete, the contract at the declaration).
    // ONE PRODUCER, bare `l`'s shape: the chrome's key's held tap, which
    // dispatches exactly this chord (redesign_button_shift_admits; the
    // hardware keyboard is closed for good, platform_android.cpp's key arm).
    // The modal / editor / loading gates in on_key stand ahead of it, and
    // the standing player's router consumes it (route_render_player_key: no
    // opener's hold under its own page, architect 2026-12-18).
    // The `h` view's allowlist does not admit it, and is read where the
    // roster is published (history_mode_disables_button), not here: the key
    // stands greyed in its seat in the view, so the held tap never arrives
    // from there. Both locks admit it (read_only_key_blocked's
    // is_delete_batch_renders).
    if (is_delete_batch_renders_key(key, mods)) {
        raise_batch_folders_delete();
        return true;
    }

    // `m` (no modifiers): THE SCORE VIEWER (architect 2026-10-26,
    // score_viewer.h) — TWO PRODUCERS, ONE ROUTE: this key and the chrome's
    // SCORE key, which dispatches exactly this bare chord. The modal /
    // editor / loading gates in on_key run before it; the `h` view's
    // allowlist refuses it (the view is a view of its own); a locked tab and
    // grid iterations admit it (read_only_key_blocked's is_score_viewer).
    // Under the standing viewer the key is its router's close
    // (route_score_viewer_key) and never reaches here, so this arm opens.
    if (key == GuiKeys::M && !ctrl && !shift && !alt) {
        if (score_viewer != nullptr) (void)score_viewer->open();
        return true;
    }

    return false;
}

// -- THE RENDER PLAYER'S KEYBOARD HALF (2026-08-28) ----------------------------
//
// The contracts are at the declarations (input_handler.h); the acts are
// GuiRenderPlayer's (render_player.h). What lives here is the routing.

void GuiInputHandler::open_render_player() {
    (void)render_player.open();
}

// THE PLAYER'S ONE CHORD IS ITS OPENER'S (architect 2026-10-30: the roster
// and the editors' keys are the two producers of every key; no editor
// stands under the player, its opener refusing under every editor, and the
// one roster tap its veil admits is Play Renders', bare `l`,
// overlay_admits_button at roster_arm_veiled). Bare `l` closes
// it (the opener key the way out, architect 2026-10-25). Every other act the
// player has is a row's tap or a button, reached through the chrome's RowTap
// and OverlayAct commands (input_ui_commands.cpp), or the car's
// (on_media_command), never here. SHIFT+L, THE KEY'S HOLD, HAS NO ARM HERE
// (architect 2026-12-18: no opener's hold under its own page, the rule and
// its reason at redesign_button_hold_published, app_state.h): the player's
// page covers the key, so under the standing player the hold has no
// producer and is not published, and a held tap that crossed the player's
// opening publish meets silence here. Inside the player the batch folders go
// by its own Delete (the way there at delete_batch_renders_would_act,
// app_state.h).
void GuiInputHandler::route_render_player_key(GuiKey key, GuiInputState mods) {
    if (key == GuiKeys::L && !mods.ctrl && !mods.shift && !mods.alt)
        render_player.close();
}

// -- THE SCORE VIEWER'S KEYBOARD HALF (2026-10-26) ----------------------------
//
// The contract is at the declaration (input_handler.h); the acts are
// GuiScoreViewer's (score_viewer.h). THE VIEWER'S ONE CHORD IS ITS
// OPENER'S, the player's reasons (route_render_player_key, above; architect
// 2026-10-30): bare `m`, the SCORE key's tap, closes it — the one roster
// arm the viewer's veil admits. Every other act is a controls-row button's
// (the OverlayAct door, run_overlay_button) or the page scrub's (the Scrub
// door).
void GuiInputHandler::route_score_viewer_key(GuiKey key, GuiInputState mods) {
    if (score_viewer == nullptr) return;
    if (key == GuiKeys::M && !mods.ctrl && !mods.shift && !mods.alt)
        score_viewer->close();
}

void GuiInputHandler::close_score_viewer() {
    if (score_viewer != nullptr) score_viewer->close();
}

void GuiInputHandler::confirm_score_reset() {
    if (score_viewer != nullptr) score_viewer->confirm_reset();
}

void GuiInputHandler::confirm_score_delete() {
    if (score_viewer != nullptr) score_viewer->confirm_delete();
}

// -- THE VALUE PAIR: Ctrl+Shift+J copies, Ctrl+J jumps ---------------------
//
// (architect 2026-08-29; the copy is Ctrl+Shift+J, Jump to Defining Marker's
// shift twin, 2026-10-14.)
// BOTH ACT ON THE SELECTION'S FOCUS, and both compose through the ONE parser
// composer resolved_marker_payload (warp_frame_map_build.h), which returns the
// pasteable value and — through its out-parameter — the marker that value came
// FROM: a pass's immediate prior owner, a ref's definition. One resolve, two
// answers, so the value copied and the marker jumped to can never name
// different markers.
//
// THE ELIGIBILITY IS THE ONE GATE, payload_eligibility (app_state.h): warp
// view, and a coincident member of any kind or bit (architect 2026-11-17: it
// reads 1.00, "they both get 1.0 as their effective tempo" — the copy hands
// "1.00", the render's truth, and the jump finds no source) or an effectively
// enabled pass or ref (effective_disabled, the own flag). An ineligible
// focus — an owner, a phase reset, a disabled marker, the `P` column, nothing
// focused — and an empty payload alike SAY SO ON A CARD (architect
// 2026-08-30, the strictness ruling), and they say the SAME words: from the
// user's side both are "this marker has no resolved value", the difference
// between them being which layer discovered it. Iteration mode is no term of
// the gate: a marker with a resolved value has it in either mode. THE JUMP TO
// DEFINING MARKER BUTTON, which carries both acts (the copy its shift twin,
// 2026-10-14), GREYS ONLY WHERE BOTH REFUSE (redesign_button_enabled, the twin
// rule), so a tap can reach either act's cards wherever the other would act;
// the empty payload stays behind a lit face, needing the composer run.

// THE COPY'S ONE SENTENCE, said by BOTH of its no-value refusals
// (2026-08-30).
constexpr const char* kNoResolvedValueToCopy =
    "The focused marker has no resolved value to copy";

void GuiInputHandler::copy_focused_marker_value() {
    switch (payload_eligibility(app, audio, app.last_selected_marker)) {
        case PayloadEligibility::NoResolvedValue:
            notifications.notify(AppState::NotificationClass::Normal,
                                 kNoResolvedValueToCopy);
            return;
        case PayloadEligibility::Eligible:
            break;
    }
    const std::string payload = resolved_marker_payload(
        slice_to_warp_markers(app.warpmarkers.markers()),
        app.last_selected_marker, audio.sample_rate(), audio.total_frames());
    // THE CLIPBOARD HAS ONE REPRESENTATION, the platform's: this composes the
    // string and hands it straight over, holding no copy of its own
    // (platform_android.h's clipboard_set_text).
    if (payload.empty()) {
        notifications.notify(AppState::NotificationClass::Normal,
                             kNoResolvedValueToCopy);
        return;
    }
    // THE WRITE NEVER REFUSES: the copy goes to the system clipboard
    // (architect 2026-11-30, the rule at platform_android.h's
    // clipboard_set_text). The button's face reads no half of this question;
    // it is the press's own answer. THE SUCCESS IS THE SYSTEM'S TO SAY
    // (architect 2026-11-30, stock): from Android 13 the system shows its own
    // confirmation whenever an app writes the clipboard, and Android's
    // guidance is that an app does not duplicate
    // it, so the app raises no card of its own. Jump to Defining Marker's
    // hold dispatches this same Ctrl+Shift+J through on_key
    // (2026-10-14), so every road copies alike.
    gui.clipboard_set_text(payload);
}

// THE JUMP — Ctrl+J: stand the OTHER A/B tab on the marker this one's
// focused value came from, so a reference and its definition can be read side
// by side one tab switch apart. FIVE ACTS IN THIS ORDER, each through its own
// chokepoint and none of them spelled twice — and the ORDER is the whole of
// what makes the act land where it says it does:
//   * run_center_command ON THE CURRENT TAB FIRST (architect 2026-08-29, "with
//     the c on the current tab first to ensure it gets done"): the working
//     zoom centred on THIS tab's focused marker — the reference or the pass
//     the value was read off — done BEFORE the tab is left, so the origin tab
//     is framed on its own subject whether or not the user ever comes back to
//     it. IT IS THE A/B AUDITION'S OWN SHAPE, each half of that act opening
//     with `c` on the tab it plays (ab_audition.h). AND IT LANDS THE PLAYHEAD:
//     `c` re-lands the cursor on the focused marker before it centres, so the
//     origin tab's playhead comes to rest on the reference — the audition's
//     behaviour too, and wanted here for the same reason: the tab you leave is
//     left standing on the thing you were reading;
//   * the TAB SWITCH through switch_active_tab_view_to, the tab pair's road,
//     which clears the selection as every tab switch does, re-lands the
//     window's own state and runs the COINCIDENCE AUTO-SELECT at the entering
//     tab's own parked cursor — which may seat a marker that has nothing to do
//     with this value, and is exactly why the two steps below come AFTER it;
//   * THE SINGLE-SELECT, Selection::set_single_selection on the returned
//     index: the plain marker click's own road (run_marker_click_act's plain
//     arm, input_pointer.cpp), so the source is the whole selection and the
//     focus. BY INDEX, never by frame — with markers sharing the source's
//     frame the selected member is the exact marker the value came from, which
//     a coincidence scan cannot promise — and it overwrites whatever the
//     switch's auto-select seated, so the act cannot end on the entering tab's
//     previously parked marker;
//   * land_playhead_on_marker on that same index — the landing owner the plain
//     click uses, the selection road above landing nothing of its own — and,
//     being one of the MOVEMENT owners (GuiAuditionSequence's inventory), it ends a standing audition, so
//     this body writes none of that;
//   * run_center_command AGAIN, now on the tab that landed, which puts the
//     working zoom on the FOCUSED marker — the source, by the single-select
//     above, so the camera and the cursor cannot come to name two different
//     markers. BOTH TABS END FRAMED, each on its own half of the pair.
// NO UNDO ENTRY: a tab switch, a selection and a playhead move record nothing
// anywhere in the product, so there is nothing here to push.
//
// IT HAS A SECOND SUBJECT AND ONE TAIL (architect 2026-09-19): with a
// BOUND CELL addressed on a TIE FOLLOWER the destination is that tie's LEADER
// — "he looks at the leader on the other tab without losing his place among
// the followers on this one" — and the five acts above run on it unchanged.
// The fork is at the HEAD, ahead of the payload gates, and it is the whole
// fork: a follower's eligibility is a fact about its TIE, not about a resolved
// value, so an owner or a phase reset is a legal subject on this road where
// the payload road refuses it. On the PAYLOAD axis the destination is the
// value's source. The destination is an index into
// the ACTIVE column's store on either road, which is what the tail's two
// owners resolve against.
void GuiInputHandler::jump_to_value_source() {
    // NO ITERATION-LOCK REFUSAL, though the act ENDS on the other tab: a tab
    // switch under a lit lamp is never refused, INTO A LOCKED TAB included
    // (architect 2026-10-13, the lamp lighting on a writable tab whatever the
    // other's bit); there the read-only lock refuses that tab's authoring and
    // bare `i` still puts the lamp out (authoring_locked, app_state.h).
    //
    // THE TIE ROAD, asked first and answering with the destination itself
    // (jump_tie_leader_destination, app_state.h — the one owner Jump to
    // Defining Marker's face reads too, so a lit face and this act name one
    // destination). A −1 is "not this road" and the payload gates below take
    // the press.
    int destination = jump_tie_leader_destination(app);
    if (destination < 0) {
        // THE PAYLOAD ROAD, unchanged: its gates answer only where the tie
        // road did not, so neither road ever sees the other's refusals.
        switch (payload_eligibility(app, audio, app.last_selected_marker)) {
            case PayloadEligibility::NoResolvedValue:
                // THE COPY'S OWN GATE, in the JUMP's words: there is no
                // resolved value here, so there is no marker the value came
                // from either. It says "value" and not "value to copy"
                // because this chord copies nothing (architect 2026-08-30).
                notifications.notify(
                    AppState::NotificationClass::Normal,
                    "The focused marker has no resolved value");
                return;
            case PayloadEligibility::Eligible:
                break;
        }
        // AN EMPTY PAYLOAD IS THE COPY'S OWN REFUSAL and the jump's too — an
        // unresolvable ref or a carve-out with no successor — and a payload
        // that names NO SOURCE is the value's own fallback (a first-marker
        // pass, a walk that ended on a ref, a synthetic prior, a normalized
        // ref): there is nothing to jump to, so the press is a consumed
        // nothing.
        // AND THEY SAY SO (2026-08-30), all three in ONE sentence:
        // whichever of them answered, the fact the press needs is that this
        // value names no marker to stand on. (The third is a belt — a source
        // index past the store — and shares the sentence rather than earning
        // one, since a separate wording would describe an invariant breach to
        // the user.)
        // THE THREE ARE ONE OWNER — value_source_marker (app_state.cpp),
        // which wraps the composer call and which Jump to Defining Marker's face reads too
        // (jump_to_value_source_actionable), so the button greys exactly
        // where this cards.
        destination = value_source_marker(app, audio);
        if (destination < 0) {
            notifications.notify(AppState::NotificationClass::Normal,
                                 "There is no source marker to jump to");
            return;
        }
    }
    // THE ONE TAIL, reached by both roads: the five acts in their ruled order.
    run_center_command();
    // AND THE CANVAS COLUMN SLIDES TO THE TAB ENTERED (architect 2026-12-04;
    // canvas_scroll.h's THE SLIDE, WHICH SWITCHES SLIDE): asked right after
    // the switch, the act itself at once as ever; the tail's selection, land
    // and centring are the live panel's picture as it comes in.
    const char left_tab = app.active_tab_view;
    active_views.switch_active_tab_view_to(left_tab == 'A' ? 'B' : 'A');
    slide_tab_switch(left_tab);
    selection.set_single_selection(destination);
    land_playhead_on_marker(app, audio, viewport, destination);
    run_center_command();
    // Its closing `c` is an explicit centring, so the jump arms the HOLD
    // posture behind it (AppState::camera_hold).
    app.camera_hold = true;
}

void GuiInputHandler::render_player_load_in_place() {
    if (!app.render_player.active) return;
    if (app.prompt.active) return;
    // THE LOCK REFUSES AND SAYS SO (architect 2026-08-30): a load in place
    // writes the marker stores and the engine block, exactly what the
    // read-only tab protects. THE BUTTON GREYS on this refusal and on a
    // recipe-less highlight (render_player_button_enabled — a greyed face
    // never arms, the grey being the message), so this card and the
    // highlight one below are the KEYBOARD's,
    // bare `'`'s own (the roster's shape: the grey is the button's message,
    // the key keeps its card). A
    // command that reaches this body when one of these refusals stands
    // takes the same card (architect 2026-09-24: the act answers for
    // itself). It is
    // one of the readers of kTabReadOnlyCard (notifications.h) — the
    // sites that KNOW THEIR ACT and so need no chord in the sentence. The
    // keyboard gate is not among them: it drops an unbound chord and a bound
    // authoring one alike, so it names the chord instead ("<chord> is not
    // available on a read-only tab"). One lock; the wording differs exactly
    // where what the site knows differs.
    //
    // AND IT IS BOTH LOCKS (2026-09-10; authoring_locked, app_state.h):
    // the load rewrites both marker stores and the engine block and
    // pushes one undo entry, so grid iterations refuses it exactly as the
    // read-only bit does — through the one composer that forks the sentence
    // (authoring_lock_card). Bare `'` still OPENS the player under a lit lamp,
    // the key being admitted; it is the LOAD that refuses, by key and by
    // button, the same division the read-only lock keeps here.
    if (authoring_locked(app)) {
        notifications.notify(AppState::NotificationClass::Normal,
                             authoring_lock_card(app));
        return;
    }
    // THE LOAD WIPES `tmp/` AND NO RENDER PUBLISHES THERE WHILE THE PLAYER
    // STANDS: every commanded render stands under the progress page and ends
    // before the player opens (GuiRenderPlayer::open's head), and the target
    // view's preview writes nothing under `tmp/`.
    const AppState::RenderEntry* entry = render_player.highlighted_entry();
    if (entry == nullptr) {
        // THE BUTTON GREYS HERE (render_player_button_enabled's Load in place
        // arm: a folder row, or NO ROW LIT — architect 2026-11-27, its act
        // needing a row and its press no hold), so this card answers a
        // command that reaches the act anyway. The act's own
        // subject test, input routing: it judges no data, and the load's
        // data guards are its mutator's. THE SENTENCE NAMES WHAT IS MISSING
        // AND ONLY WHAT IS REACHABLE (2026-09-01, the gates-stop-lying rule —
        // a refusal's wording, like a gate's membership, must describe the
        // state the user can actually be in): with no row lit, no render is
        // selected — Delete's tap's own words (render_player_delete); on a
        // row, the batch lists carry no `..` row and the archive's list,
        // whose renders carry no entry, has no Load in Place in its plan
        // (Share stands in its seat, architect 2026-12-08; a Load command
        // there matches no button at the OverlayAct door), so a
        // FOLDER ROW is the rest of what can reach this arm. ONE CLAUSE
        // (2026-09-01, the sentence-shape rule).
        notifications.notify(
            AppState::NotificationClass::Normal,
            app.folder_overlay.highlight_row < 0
                ? "No render is selected"
                : "A folder carries no recipe to load in place");
        return;
    }
    // A modal surface is opening over a possibly live transport: PAUSE it
    // through the player's own pause (which takes the one stop body through
    // the player's fork and keeps the resume point) — the recorded exception
    // at stop_playback_for_modal_open.
    if (app.render_player.transport == AppState::RenderPlayer::Transport::Live)
        render_player.toggle_pause();
    app.render_player.pending_load = *entry;
    // THE CONFIRMATION: the entry's id in its one spelling (render_entry_id,
    // renders_dir.h) and SINGLE-QUOTED like every other name in a sentence
    // (2026-09-01, the product's one quoting form on cards and prompts alike),
    // Cancel / Load — the affirmative last like every prompt's; `l` is
    // Load's dispatch char. The ONE LOAD PROMPT, raised from its TWO subjects
    // (architect 2026-08-28): it is this same prompt body that the `h` view's
    // Load in Place raises on its viewed member; the buttons are its one road
    // (architect 2026-10-30). Through PromptState::present, the one raise
    // route, so its new session names this question at the Answer door.
    app.prompt.present("Load '" + render_entry_id(*entry) + "' in place?",
                       kPromptCancelLoad,
                       DialogTrigger::LOAD_IN_PLACE_CONFIRM);
    viewport.invalidate_all();
}

// THE FOLDERS' QUESTION, ITS WORDS' ONE OWNER (architect 2026-09-29; one
// item is all, architect 2026-12-02): over the batch folders a press parked,
// "Delete all N folders?" for more than one, and for exactly one the folder
// named by its own name, the path's last component, single-quoted and
// spelled raw, "Delete '<folder name>'?" — the deletion is permanent and the
// question its only safeguard, so the subject is named or counted. TWO
// RAISES ASK IT: the render player's Delete over folders
// (render_player_delete) and the Play Renders key's hold over every batch
// folder (raise_batch_folders_delete, architect 2026-12-18: "the same
// prompt"). `folders` is never empty (each raise cards an empty set first).
static std::string batch_folders_delete_question(
        const std::vector<std::filesystem::path>& folders) {
    return folders.size() > 1
               ? "Delete all " + std::to_string(folders.size()) + " folders?"
               : "Delete '" + folders.front().filename().string() + "'?";
}

// THE RENDER PLAYER'S DELETE (architect 2026-09-29; in both lists
// 2026-11-25; the contract is at the declaration). The raise: park the
// subject, ask the question.
void GuiInputHandler::render_player_delete(bool all) {
    if (!app.render_player.active) return;
    if (app.prompt.active) return;
    // THE ARCHIVE'S LIST (architect 2026-12-08): THE LIT RENDER ALONE, AND
    // THE HOLD IS THE PLAIN PRESS THERE, A DELIBERATE ASYMMETRY with the
    // batch lists' hold (the rule and its reason at RenderPlayerHintState::
    // delete_shift_differs, app_state.h: one press would otherwise take
    // every final render of every piece). The face shows no hold line there
    // and so sends no held act; `all` is read as the plain press whatever
    // road brings it, so no command reaches "every row" from the archive.
    if (app.render_player.folder == AppState::RenderPlayer::Folder::Archive) {
        // NOTHING LIT CARDS, THE BATCH LISTS' WORDS (the face greys there,
        // so these answer a command over a face that has since gone dead):
        // an empty list has no render to delete, a list with none lit no
        // render selected.
        if (!render_player_delete_actionable(app)) {
            notifications.notify(AppState::NotificationClass::Normal,
                                 app.folder_overlay.rows.empty()
                                     ? "There is no render to delete"
                                     : "No render is selected");
            return;
        }
        const std::filesystem::path wav =
            app.folder_overlay
                .rows[static_cast<size_t>(app.folder_overlay.highlight_row)]
                .path;
        // The load question's opening step, as below.
        if (app.render_player.transport ==
            AppState::RenderPlayer::Transport::Live)
            render_player.toggle_pause();
        app.render_player.pending_delete.clear();
        app.render_player.pending_delete_render.reset();
        app.render_player.pending_delete_archived = wav;
        // THE QUESTION NAMES THE FILE ALONE, single-quoted and spelled raw:
        // a final render spells itself by its file's name in the archive —
        // the row's own name — since render_entry_id is a batch cell's
        // folder-qualified spelling and the archive is flat.
        app.prompt.present("Delete '" + wav.filename().string() + "'?",
                           kPromptCancelDelete,
                           DialogTrigger::RENDER_PLAYER_DELETE_CONFIRM);
        viewport.invalidate_all();
        return;
    }
    const bool in_folder =
        app.render_player.folder == AppState::RenderPlayer::Folder::Batch;
    // NOTHING TO DELETE CARDS (the face greys on the same question,
    // render_player_delete_all_actionable — the plain press's own implying
    // it): a command that reaches the act anyway, the
    // listing holding nothing its list deletes.
    if (!render_player_delete_all_actionable(app)) {
        notifications.notify(AppState::NotificationClass::Normal,
                             in_folder ? "There is no render to delete"
                                       : "There is no folder to delete");
        return;
    }
    // THE TAP WITH NO ROW LIT CARDS (architect 2026-11-27; the rule and the
    // reason at render_player_delete_actionable's declaration): the key is
    // live for its long press alone, so its plain press names what it lacks,
    // in the words' shape "No <subject> is selected", and does nothing else —
    // no question, no pause, the list standing.
    if (!all && !render_player_delete_actionable(app)) {
        notifications.notify(AppState::NotificationClass::Normal,
                             in_folder ? "No render is selected"
                                       : "No folder is selected");
        return;
    }
    const AppState::FolderOverlay& ov = app.folder_overlay;
    // THE SUBJECT, from the listing's own rows: in a folder's render list the
    // highlighted render, its long press the listed folder itself (architect
    // 2026-11-25: "Long press on delete in render list would delete the
    // folder"); in the folder list the highlighted folder, its long press
    // every folder listed (architect 2026-09-29).
    std::optional<AppState::RenderEntry> render;
    std::vector<std::filesystem::path>   folders;
    if (in_folder) {
        if (all) folders.push_back(app.render_player.batch_dir);
        else     render = *render_player.highlighted_entry();
    } else if (all) {
        for (const AppState::FolderOverlayRow& r : ov.rows)
            if (r.kind == AppState::FolderOverlayRow::Kind::Folder)
                folders.push_back(r.path);
    } else {
        folders.push_back(
            ov.rows[static_cast<size_t>(ov.highlight_row)].path);
    }
    // A modal surface is opening over a possibly live transport: PAUSE it
    // through the player's own pause (which takes the one stop body through
    // the player's fork and keeps the resume point) — the load confirmation's
    // own opening step, for its reason (the recorded exception at
    // stop_playback_for_modal_open). Inside a folder an item may be bound and
    // live; at the root nothing is bound (Up unloads on the way there, the
    // open binds nothing), so the arm passes there.
    if (app.render_player.transport == AppState::RenderPlayer::Transport::Live)
        render_player.toggle_pause();
    app.render_player.pending_delete          = folders;
    app.render_player.pending_delete_render   = render;
    app.render_player.pending_delete_archived.clear();
    // THE QUESTION (a prompt is a question, notifications.h): the subject is
    // NAMED, SINGLE-QUOTED and spelled raw — a render by its entry id in its
    // one spelling (render_entry_id, as the load question names it), folders
    // in the folders' question (batch_folders_delete_question, its words'
    // one owner) — because the deletion is permanent and the question is its
    // only safeguard; the count is the rows the press parked. Cancel /
    // Delete, the affirmative last: nothing takes a deletion back, so only
    // the Delete answer's own press confirms.
    // Through PromptState::present, the one raise route, so its new session
    // names this question at the Answer door. ONE ITEM IS ALL (architect
    // 2026-12-02; RenderPlayerHintState::delete_shift_differs, app_state.h):
    // a held press over a one-folder root parks that one folder — the sole
    // listed one, lit or not — and asks the named question, "all" of one
    // folder being that folder; a held press in a one-render list parks the
    // listed folder and asks the folder's own question, lit row or none,
    // while the tap there asks with the render's name and its answered act
    // removes the whole folder through the same body the hold's answer runs
    // (GuiRenderPlayer::delete_render: with one render listed it delegates to
    // delete_batch_folders before any per-file work).
    const std::string question =
        render ? "Delete '" + render_entry_id(*render) + "'?"
               : batch_folders_delete_question(folders);
    app.prompt.present(question,
                       kPromptCancelDelete,
                       DialogTrigger::RENDER_PLAYER_DELETE_CONFIRM);
    viewport.invalidate_all();
}

// THE QUESTION'S DELETE: the parked subject decides the act — a render to
// its own delete, a final render to the archive's, folders to the folder
// delete.
void GuiInputHandler::confirm_render_player_delete() {
    // Moved out before the act: the act's own listing rebuild and any close
    // must find the slots empty.
    const std::vector<std::filesystem::path> folders =
        std::move(app.render_player.pending_delete);
    app.render_player.pending_delete.clear();
    const std::optional<AppState::RenderEntry> render =
        std::move(app.render_player.pending_delete_render);
    app.render_player.pending_delete_render.reset();
    const std::filesystem::path archived =
        std::move(app.render_player.pending_delete_archived);
    app.render_player.pending_delete_archived.clear();
    if (!app.render_player.active) return;
    if (render)                 render_player.delete_render(*render);
    else if (!archived.empty()) render_player.delete_archived_render(archived);
    else                        render_player.delete_batch_folders(folders);
}

// THE QUESTION'S CANCEL: every parked subject dropped, whichever was parked;
// a transport the rise paused stays paused, as under the load question's
// Cancel.
void GuiInputHandler::cancel_render_player_delete() {
    app.render_player.pending_delete.clear();
    app.render_player.pending_delete_render.reset();
    app.render_player.pending_delete_archived.clear();
}

// THE PLAY RENDERS KEY'S HOLD (architect 2026-12-18; the contract is at the
// declaration). The raise: read the root's folders from disk, park them, ask
// the player's own question.
void GuiInputHandler::raise_batch_folders_delete() {
    // THE FOLDER SET IS THE ROOT LISTING'S, READ AT THE PRESS through the
    // listing's own enumeration (GuiRendersDir::enumerate_batch_folders, the
    // one owner of "the root's folders"): every batch folder that lists a
    // render, never the archive. The remembered bit the face reads is a
    // memory of the same walk (AppState::RenderPlayer::batch_render_stands),
    // so NOTHING TO DELETE is a face gone stale — a held tap that crossed a
    // publish, or a folder removed from outside the app — answered with the
    // player's own card for the same command (render_player_delete's words)
    // and THE REMEMBERED BITS REFRESHED, as the opener refreshes ahead of its
    // own refusal (GuiRenderPlayer::open): the stale face is corrected at
    // this press (the enumeration at AppState::RenderPlayer::renders_to_play).
    std::vector<std::filesystem::path> folders =
        renders_dir.enumerate_batch_folders();
    if (folders.empty()) {
        notifications.notify(AppState::NotificationClass::Normal,
                             "There is no folder to delete");
        render_player.refresh_remembered_renders();
        return;
    }
    // A modal surface is opening over the main page, where the project's own
    // audio may be playing: the shared modal stop (stop_playback_for_modal_
    // open — its declaration owns the decision table and names this raise),
    // past the one refusal above, as the rule demands.
    playback_lifecycle.stop_playback_for_modal_open();
    const std::string question = batch_folders_delete_question(folders);
    app.render_player.pending_batch_folders_delete = std::move(folders);
    // Through PromptState::present, the one raise route, so its new session
    // names this question at the Answer door.
    app.prompt.present(question,
                       kPromptCancelDelete,
                       DialogTrigger::BATCH_FOLDERS_DELETE_CONFIRM);
    viewport.invalidate_all();
}

// THE HOLD'S QUESTION'S DELETE: the parked folders through the one batch
// folder removal (GuiRenderPlayer::remove_batch_folders: the bounds, the
// remove, the failure notices), then THE REMEMBERED BITS REFRESHED, this
// answer being one of their refreshes (the enumeration at
// AppState::RenderPlayer::renders_to_play). The player stays down: nothing
// opened, nothing listed, no notice of a success; the main page stands.
void GuiInputHandler::confirm_batch_folders_delete() {
    const std::vector<std::filesystem::path> folders =
        std::move(app.render_player.pending_batch_folders_delete);
    app.render_player.pending_batch_folders_delete.clear();
    render_player.remove_batch_folders(folders);
    render_player.refresh_remembered_renders();
}

// THE HOLD'S QUESTION'S CANCEL: the parked folders dropped, nothing else; a
// transport the raise stopped stays stopped, as under every question.
void GuiInputHandler::cancel_batch_folders_delete() {
    app.render_player.pending_batch_folders_delete.clear();
}

// THE LOAD CONFIRMATION'S LOAD — ONE PROMPT BODY, TWO SUBJECTS (architect
// 2026-08-29). The raise parks exactly one of them and this fork runs the act
// that subject names: the PLAYER's highlighted batch entry
// (AppState::RenderPlayer::pending_load, raised by its Load in place button or
// bare `'` inside it) or the `h` VIEW's viewed walk member
// (AppState::HistoryMode::pending_load_member, raised by bare `'` there). The
// two raises cannot coexist — the view refuses the player's opener
// (architect 2026-12-07), so the player never stands over the view — so the
// order between the arms is free, and each arm re-asks its own mode live because the prompt outlives neither.
void GuiInputHandler::confirm_load_in_place() {
    if (app.render_player.pending_load) {
        if (!app.render_player.active) return;
        // Copied before the act: its tail wipes tmp/, and the player's close
        // resets the slot.
        const AppState::RenderEntry entry = *app.render_player.pending_load;
        app.render_player.pending_load.reset();
        if (load_render_entry_in_place(entry)) {
            // SUCCESS CLOSES THE PLAYER: the close binds the source, then its
            // re-express fork hands the engine the VIEW's buffer, then frees
            // the item. In SOURCE view that fork rebinds source.wav; in TARGET
            // view the load's own trigger() has already dispatched (or
            // parked) the preview for the generation this load made, so the
            // fork's ensure_ready HONOURS that standing dispatch and its
            // completion rebinds — it does not cancel and redispatch the
            // identical render (architect 2026-09-02; the guard and its
            // state table at GuiTargetRender).
            render_player.close();
            return;
        }
        // NOTHING IS SAID HERE (2026-08-30): the act names every refusal on
        // its own route, on a card and on stderr alike — the same rule the
        // `h` view's two arms below follow — so a sentence composed here
        // could only be a vaguer copy of one already on screen.
        return;
    }
    if (app.history_mode.pending_load_member) {
        const std::size_t member = *app.history_mode.pending_load_member;
        app.history_mode.pending_load_member.reset();
        if (!app.history_mode.active) return;
        if (member >= app.history_mode.walk_count()) return;
        // THE FORK ON THE WALK SOURCE, and the one site of it: the Remote tab
        // loads the commit walk's member at that INDEX through
        // load_history_commit_in_place, the Local tab the local walk's member
        // at the same index through load_history_local_entry_in_place. THE
        // INDEX IS ALL THAT CROSSES, on both arms (2026-09-17) — the commit
        // walk has two roads and two spellings of a member's address, so that
        // act reads the address inside itself, ahead of the close that drops
        // the session, and the local arm maps the index onto no number or
        // spelling (both are namings of the index, HistoryMode::member_number
        // and member_label).
        // Each act owns every refusal on its own route and names it on stderr
        // AND on a notification card (2026-08-29), so nothing is said here.
        (void)(app.history_mode.source == GuiHistoryWalkSource::Local
                   ? load_history_local_entry_in_place(member)
                   : load_history_commit_in_place(member));
    }
}

// THE CONFIRMATION'S CANCEL: both subjects dropped, whichever was parked —
// one body, so a subject cannot outlive the question that named it.
void GuiInputHandler::cancel_load_in_place() {
    app.render_player.pending_load.reset();
    app.history_mode.pending_load_member.reset();
}

// THE MARCHES' REFUSAL — contract at the declaration (input_handler.h); the
// gate is march_refusing_tab (app_state.h).
bool GuiInputHandler::refuse_march(bool forward) {
    const char tab = march_refusing_tab(app, audio, forward);
    if (tab == '\0') return false;
    notifications.notify(AppState::NotificationClass::Normal,
                         std::string("Tab ") + tab + " has no " +
                             (forward ? "next" : "previous") + " marker");
    return true;
}

// Tab-key family. See the declaration for the chord list.
bool GuiInputHandler::handle_tab_switch_keys(GuiKey key, GuiInputState mods) {
    const bool ctrl  = mods.ctrl;
    const bool shift = mods.shift;
    const bool alt   = mods.alt;

    // BARE 5 / 6, THE TAB PAIR (architect 2026-11-24: the chrome's
    // third radio pair, Tab A / Tab B): each names a tab, and THE KEY FOR THE
    // TAB ALREADY STANDING NEVER REACHES HERE (architect 2026-12-01; on_key's
    // head returns on it, selector_names_standing_value, input_handler.cpp),
    // so every press switches to the tab it names. The act is the A/B
    // switch: stops playback, saves the current
    // viewport / zoom / playhead to the leaving tab, restores the target
    // tab, and re-dispatches the preview for the entering tab's trim. Does
    // not mark the document dirty. Bare-exact through the shared predicate
    // (is_tab_selector_key): a modified 5 or 6 binds nothing.
    //
    // THE ITERATION LOCK ADMITS IT IN EVERY STATE, and by construction rather
    // than by exception: the two tabs SHARE both marker stores, so a
    // bracket is common to both and a switch strands nothing. A SWITCH INTO
    // A LOCKED TAB under the lamp is admitted too (architect 2026-10-13: the
    // lamp lights on a writable tab whatever the other's bit, and no tab
    // switch is refused): there the read-only lock refuses the tab's
    // authoring, its sentence first, and bare `i` still puts the lamp out
    // (authoring_locked, app_state.h).
    //
    // AND THE CANVAS COLUMN SLIDES TO THE TAB ENTERED (architect 2026-12-03;
    // canvas_scroll.h's THE SLIDE): asked here, after the switch, the act
    // itself at once as ever — the pair's key is one of the roads that
    // slide (the rule's WHICH SWITCHES SLIDE, the list), the history view's
    // tab switch being this very arm.
    //
    // IN THE `h` VIEW THE ITEM ON THE ARRIVING PLAYHEAD IS SELECTED (architect
    // 2026-12-07; auto_select_history_item_at_playhead): the switch has
    // cleared the view's pair and seated the entered tab's parked playhead,
    // the list it shows unchanged (the tabs share both stores); the owed
    // rebuild is flushed first, as the view selectors' arm flushes its own,
    // so the item's selected look is laid on the entered tab's window. This
    // arm is the view's one road into the tab switch (the marches are
    // consumed there, and the allowlist admits no other road).
    if (is_tab_selector_key(key, mods)) {
        const char left = app.active_tab_view;
        active_views.switch_active_tab_view_to(
            key == GuiKeys::Digit5 ? 'A' : 'B');
        target_render.trigger();
        slide_tab_switch(left);
        if (app.history_mode.active) {
            paint_handler.flush_owed_waveform_rebuild();
            auto_select_history_item_at_playhead(app, audio, viewport);
        }
        return true;
    }

    // THE TWO MARCHES, A ROUND TRIP (architect 2026-09-26; both directions,
    // 2026-11-24): Ctrl+Tab, THE PAIRED MARCH FORWARD, advances both tabs'
    // marker focus one step in lockstep and ENDS ON THE TAB IT STARTED FROM,
    // and Ctrl+Shift+Tab, THE PAIRED MARCH BACKWARD, is the forward one
    // mirrored and nothing else — each tab's focus one marker BACK. "If I'm
    // in tab B and I [march], I should
    // advance one marker next in both tabs and then end up in tab B. So
    // basically I should not see tab A at all." Showing the other tab is the
    // A/B audition's business (Shift+Space, GuiAbAudition), which switches to
    // it to play a portion and back; the march walks the pair in lockstep.
    // Their pointer roads are the walk keys' holds (Next Marker's the
    // forward march, Previous Marker's the backward one; the hold's ruled
    // translation, run_roster_key). ON THE MAIN PAGE ALONE: the
    // `h` view claims both chords ahead of this family and consumes them as
    // nothing (handle_history_mode_key, architect 2026-11-24).
    //
    // THE ORDER: switch to the OTHER tab, step its focus one marker in the
    // march's direction and centre it as bare `c` does; switch HOME, step its
    // focus and centre it the same way. The visible tab's own step is the
    // last camera write.
    // Each tab steps from its OWN focus: the switch clears the selection and
    // the coincidence auto-select re-seats whatever marker stands under that
    // tab's parked cursor, so two tabs resting on one marker both advance to
    // the same neighbor.
    //
    // EACH STEP CENTRES THROUGH `c`'s OWN ACT (run_center_key_command): the
    // working zoom, centred on the focused marker, the playhead on it, the
    // hold posture armed. THE MARCH WRITES THE ZOOM — the working zoom, on
    // both tabs — where the bare Tab walk (below) still writes none and lands
    // through the landing owner's walk. The step states
    // MarkerLandingFrame::Center, `c`'s own statement to the jump, so the
    // step itself frames nothing `c` does not immediately re-frame.
    //
    // A MARCH RUNS ONLY WHERE BOTH TABS HAVE A STOP THAT WAY (architect
    // 2026-11-24: "The walk is useless unless both tabs have a marker in
    // front of, ahead or behind the current position"). THE GATE IS ASKED
    // BEFORE ANYTHING MOVES — march_refusing_tab (app_state.h), a pure
    // predicate whose answer for each tab is that tab's own step right
    // after its entry, by construction (the argument is there). Where either
    // tab has none THE MARCH DOES NOTHING — no tab switch, no step, no
    // centring, no zoom write, the selection untouched; its key's hold has
    // stopped a live play at the door, as every key's press does —
    // and says so on ONE timed card naming the tab that has none, "Tab B
    // has no next marker" / "Tab A has no previous marker" (the tab on
    // screen named where both have none; one clause, no key named,
    // notifications.h's head). With the gate in front neither step below
    // refuses; each still asks cycle_marker_focus's own gate, the same
    // answer.
    //
    // THE USER NEVER SEES THE OTHER TAB: the whole act runs inside this one
    // key dispatch, and nothing in it commits a frame — each switch's and
    // each zoom's synchronous rebuild (kick_waveform_sync) renders into the
    // off-screen plate cache and posts damage, and the platform paints once
    // after the dispatch returns, of the home tab. The other tab's
    // centred band persists: switch_active_tab_view_to pushes the live
    // viewport / zoom / playhead into the LEAVING tab's band
    // (refresh_active_tab_view_from_app) before pulling the entering one's, so
    // the switch home saves the other tab's landing, and that tab restores it
    // at the next tab switch. Do not collapse the two steps into one.
    //
    // NO PREVIEW TRIGGER: the tab switch's target_render.trigger() (above)
    // re-dispatches the preview for the ENTERING tab's trim, and the round
    // trip ENDS on the tab whose trim the preview is already bound to, and
    // plays nothing on the other one in between, so there is nothing for a
    // re-dispatch to serve.
    // (The A/B audition, which PLAYS on the other tab, takes the trigger at
    // both of its switches, ab_audition.h.) The playback
    // stop is the switch's own (switch_active_tab_view_to).
    //
    // NEITHER RUNS WHILE GRID ITERATIONS IS LIT (architect 2026-09-10): the
    // marches are delta (a)'s members at the authoring lock's keyboard
    // gate, refused on kIterationLockCard (iteration_lock_key_blocked, above,
    // whose header carries the ruling's reason) — the walk keys' holds
    // dispatching these chords and meeting the same card. Both steps
    // here are ordinary MARKER steps, as every walk step is (2026-11-02,
    // cycle_marker_focus).
    if (is_march_key(key, mods)) {
        const bool forward = march_key_forward(mods);
        if (refuse_march(forward)) return true;
        const char home = app.active_tab_view;
        active_views.switch_active_tab_view_to(home == 'A' ? 'B' : 'A');
        cycle_marker_focus(forward, MarkerLandingFrame::Center);
        run_center_key_command();
        active_views.switch_active_tab_view_to(home);
        cycle_marker_focus(forward, MarkerLandingFrame::Center);
        run_center_key_command();
        return true;
    }

    // Bare Tab / Shift+Tab: cycle focus onto the next/prev
    // marker, moving the playhead to it through THE LANDING OWNER
    // (MarkerLandingFrame::Land — Viewport::land_subject's walk, architect
    // 2026-09-24), in both audio views alike: at the working zoom, as
    // painted, the landing is centered, on screen or not, arming the hold
    // posture; at every other zoom, finer or coarser, an on-screen landing
    // moves nothing and one found off screen is centered, arming nothing
    // (architect 2026-12-08; 2026-12-30). The zoom is never written. Grid iterations
    // changes nothing here: the walk steps markers only (architect
    // 2026-11-02, marker_walk_landing).
    //
    // The `h` view's own Tab arm states the same Land over its diff-flag
    // cycle (handle_history_mode_key), which also consumes both march chords
    // as nothing, so neither the marches nor this arm run there (architect
    // 2026-11-24). The marches' branch above runs first
    // and returns, so both ctrl forms are consumed before reaching here; the
    // explicit !ctrl guards below say so at the cycle path, and the !alt
    // guards make every Alt spelling of Tab an unbound no-op.
    constexpr MarkerLandingFrame walk_frame = MarkerLandingFrame::Land;
    if (!ctrl && !alt && key == GuiKeys::Tab && !shift) {
        cycle_marker_focus(true,  walk_frame); return true;
    }
    if (!ctrl && !alt && key == GuiKeys::Tab && shift)  {
        cycle_marker_focus(false, walk_frame); return true;
    }

    return false;
}

// Bare-key (no-modifier) dispatch. See the declaration for the binding list;
// the caller gates on no modifiers held.
// THE Home / End JUMP, one body for four arms — bare Home, bare End and their
// two SHIFT forms (2026-10-24), the chrome's START and END
// keys' taps and holds — so the three unconditional acts are
// spelled once and the landings differ only in the flags handed to the
// arithmetic owner.
//
// IT IS A ROUTE OUT OF THE MARKER LANE: the playhead is leaving the focused flag
// for a spot nothing marks, so the selection must go with it — the lane rule's
// second clause (a route that empties the selection leaves the playhead where it
// lands, for the cursor to paint again; the rule itself is stated at
// land_playhead_on_marker in input_pointer.cpp). UNLIKE the bare Left/Right
// arms, this clear does real MEMBERSHIP work: those reach their body only with
// an empty selection (the marker-lane branch in on_key claims them first), so
// theirs is a focus-only repair, while Home/End reach this with ANY selection.
// Without it the flag would keep claiming to be the playhead at its own
// position and the next bare arrow would tow the playhead back onto the marker,
// silently discarding the jump. A SKIP THAT LANDS ON A TRIM FLAG'S LANDING
// FRAME SELECTS THAT FLAG instead, as its tap does (architect 2026-12-04;
// playhead_skip_trim_flag, the rule): the markers' selection goes all the
// same, and the flag the playhead lands on is the selection it leaves. A
// SKIP NEVER SELECTS A MARKER (architect 2026-12-17, "3 b"): a marker on
// the landing — the piece's first frame in source view, the norm — stays
// unselected, the skip changing neither the lane shown nor the picture, so
// the act's end seats nothing (settle_selection_on_playhead, input_handler.h).
//
// THE LANDING FRAME COMES FROM THE SHARED OWNER
// (playhead_skip_landing_frame, viewport.cpp), whose two arms this body selects
// between with `whole_piece`: FALSE takes Viewport::trim_range's own bounds (the
// bare pair), TRUE forces the piece's ends whatever the trim is (the shift
// pair). Both come back pre-clamped, and the clamp is idempotent
// on what the skip's seat (Viewport::seat_playhead_on_skip) clamps anyway.
//
// THE STEPS STILL RUN UNGATED past the head refusal: the audition stop and
// the selection the skip leaves (its trim flag, or none) are written
// wherever the body runs and would change something, and the head refusal
// fires only when both WOULD do nothing and the jump would not move — the
// actionability owner's terms are this body's own writes, so the two
// cannot disagree: the side acts are folded into
// playhead_end_jump_actionable (the truthful-buttons ruling and the twin
// rule, 2026-08-30), so the grey, this body's refusal and the body are one
// decision — the rule is at the skips' case in redesign_button_enabled.
//
// THE CAMERA IS THE WALK'S (architect 2026-12-18, of Go to Start and Go to
// End, tap and hold: "They should follow the previous and next marker rule
// ... treat 0 and EOF as well as begin and end trim flags as if they were
// just regular flags being tabbed next or previous onto"): the landing is
// seated by the skip's seat (Viewport::seat_playhead_on_skip), a movement
// with no viewport write, and THE LANDING OWNER'S WALK over it is the act's
// camera (Viewport::land_subject, LandingKind::Walk): at the working zoom,
// as painted, the landing is CENTERED, on screen or not, arming the hold
// posture; at every other zoom, finer or coarser, an on-screen landing
// moves nothing and one found off screen is centered, arming nothing
// (architect 2026-12-30, the walk class). THE ZOOM
// IS NEVER WRITTEN. Only the camera is the walk's: the landings, the stop
// and the selection are the skips' own, and the walk keys still stop at
// markers alone. Nothing else in the body writes the camera (the stop and
// the selection's writes do not), so the act's end reads the walk's landing
// and the camera flies once from the picture as shown (canvas_scroll.h's
// THE CAMERA IN FLIGHT); near a wall the clamp stands it on the wall. The
// greying and this body's refusal stay the jump's own terms: a skip whose
// playhead already rests on its landing, nothing playing and the selection
// already the one it leaves (its flag alone, or nothing), is greyed and
// silent though its landing may stand off screen, or off the center at the
// working zoom — Center is the key beside it.
void GuiInputHandler::run_playhead_end_jump(bool forward, bool whole_piece) {
    // A FORM THAT WOULD CHANGE NOTHING IS SILENT (architect 2026-08-31): a
    // benign one-dimensional refusal
    // already at its state says nothing — the playhead is one mark in one
    // place, and the glance that asks "did it move?" is the same glance that
    // answers it; the greyed skip button is the standing cue. The owner's
    // terms are exactly this body's writes — the stop, the clear and the
    // landing — so past this return at least one act
    // below does real work or the jump moves. THE STOP'S TERM IS THE PLAY AS
    // THE PRESS MET IT (architect 2026-12-30, EVERY KEY'S PRESS STOPS A LIVE
    // PLAY): the key's tap has stopped at its door, ahead of this body
    // (GuiInputHandler::ui_key_tap), so the owner's own term reads nothing
    // live here and the door's answer stands in for it
    // (key_door_stopped_play_): a skip pressed over the user's play or the
    // car's loop with nothing else to change still runs whole, its seat and
    // its walk's camera with it, as the lit key says it will. (Over a
    // standing A/B audition the press ends the act and this body reads
    // nothing live, the hands-off rule's order: on_key's head.)
    if (!key_door_stopped_play_ &&
        !playhead_end_jump_actionable(app, audio, forward, whole_piece)) {
        return;
    }
    playback_lifecycle.stop_playback_if_playing();
    // THE SELECTION THE SKIP LEAVES (architect 2026-12-04;
    // playhead_skip_trim_flag, the rule): THE TRIM FLAG IT LANDS ON, selected
    // as its tap selects it (Selection::select_trim_flag: the markers'
    // selection and focus cleared, then the flag's), or, landing on no
    // flag's frame, nothing — the markers' clear, a trim flag's with it
    // (AppState::trim_flag_selected: it ends wherever a marker's does). It
    // is written BEFORE the landing, which writes no selection: the skip's
    // seat moves the cursor and its walk the camera alone. The
    // flag's tone, corners, stem and the playhead's line are the trim
    // flags' comparator's damage (GuiPaintHandler::damage_trim_flags, at
    // the tick's end), as for its tap; rest and selection are one corner
    // shape, so a selection by a key starts no morph.
    const GuiTrimFlag lands_on =
        playhead_skip_trim_flag(app, audio, forward, whole_piece);
    if (!app.selected_markers.empty() || app.last_selected_marker != -1 ||
        app.trim_flag_selected != lands_on) {
        selection.select_trim_flag(lands_on);
        viewport.invalidate_waveform_area();
    }
    // The seat and the walk's camera (the paragraph above).
    viewport.seat_playhead_on_skip(
        playhead_skip_landing_frame(app, audio, forward, whole_piece));
}

// THE WAVEFORM-LANE PLAYHEAD STEP, one act owner: ONE STEP IN THE ACTIVE
// COLUMN'S UNIT (architect 2026-09-21). The unit is horizontal_arrow_step's
// (gui_input.h): one millisecond on the warp column, ONE HOP — kRs target
// frames — on the phase-reset column, the recorded exception keyed on the
// column and never on the subject. The landing owner forks on the unit
// (playhead_arrow_step_landing, app_state.h); everything below — the stop,
// the clear, the camera — is the same for both. TWO CALLERS:
// handle_plain_bare_keys' Left / Right case below, and the `h` view's own
// Left / Right arm (handle_history_mode_key, 2026-09-26), the history view
// stepping the playhead like T+W. It stays extracted because the stop, the
// stale-focus clear, the step and the camera read as one act.
//
// LIVE IT IS REACHED ONLY WITH AN EMPTY SELECTION, because on_key's
// marker-lane branch claims the press first and returns; in the `h` view only
// with no diff flag focused or selected, the mode's arm refusing otherwise.
// A STEP NEVER SELECTS (architect 2026-12-17): landing exactly on a marker
// it leaves that marker unselected — a step that selected would turn the
// walk, and a held key's repeats, into nudges of that marker — the step
// changing neither the lane shown nor the picture, so the act's end seats
// nothing (settle_selection_on_playhead, input_handler.h).
void GuiInputHandler::run_waveform_lane_playhead_step(
    HorizontalArrowStep step) {
    // THE CAMERA IS THE HOLD POSTURE'S, read BEFORE the act, and the posture
    // is KEPT across it — the nudge's exemption (AppState::camera_hold):
    // the step lands through a movement owner and may move the camera, each
    // of which would otherwise put it out.
    const NudgeCamera camera = nudge_camera(app);
    const bool hold_before = app.camera_hold;
    // The membership half of the clear below is therefore already satisfied;
    // the FOCUS half is not — last_selected_marker survives an empty selection
    // (a ctrl-toggle that empties the set repairs the focus rather than
    // dropping it, and sanitize can leave one behind), and clearing it is what
    // stops a stale focus from re-entering the marker lane on the next
    // selection gesture.
    // The stop lives HERE, in this lane only: the marker-lane routes carry
    // their own playback regime (the nudges stop in their shared prologue,
    // past its refusal set), which is
    // exactly why on_key routes before reaching this body.
    // IN THE `h` VIEW THE LIVE CLEAR IS SKIPPED (architect 2026-09-26): the
    // live selection belongs to the live world and the view writes none of
    // it — it may stand under the view untouched, and the mode's Left /
    // Right claim is what keeps it from being nudged — while the mode's own
    // pair (focus and selection) is empty by the arm's refusal, so there is
    // nothing of the view's to clear either. A TRIM FLAG'S SELECTION ENDS
    // IN BOTH (AppState::trim_flag_selected's IT ENDS; architect
    // 2026-12-04, its flags standing in the view): in the view by its own
    // write, its damage the trim flags' comparator's.
    playback_lifecycle.stop_playback_if_playing();
    if (app.history_mode.active) {
        app.trim_flag_selected = GuiTrimFlag::None;
    } else if (!app.selected_markers.empty() ||
               app.last_selected_marker != -1 ||
               app.trim_flag_selected != GuiTrimFlag::None) {
        selection.clear_selection();
        viewport.invalidate_waveform_area();
    }
    // Navigation playhead step, through the MOVEMENT OWNER
    // (move_playhead_by_arrow_step -> move_playhead_to). AT THE WALL the
    // landing is the cursor itself (playhead_arrow_step_landing, the owner the
    // Left button's face reads): the key still runs
    // the stop and the clear, the greyed button neither of them. THE
    // WALL IS THE SAME WALL IN BOTH UNITS — the landing owner clamps into the
    // live domain, so a hop near the end lands exactly ON the end and one
    // already resting there moves nothing; the buttons' face asks the same
    // step the press takes (horizontal_arrow_step_actionable).
    // THE CAMERA, AT EVERY ZOOM, IS THE HOLD POSTURE'S (architect
    // 2026-09-23): dark, the step's camera
    // is the landing's own keep-visible edge-align and nothing more,
    // so the camera holds while the cursor stays on screen and walks with it
    // at the edge once it would leave, and a cursor the step finds off screen
    // is centered (architect 2026-12-29, ONE METHOD OF PAGING,
    // viewport.cpp). Standing, the step HOLDS THE COLUMN
    // (the rule at Viewport::hold_subject_column_after_nudge):
    // the subject's place is captured BEFORE the step — the cursor's COLUMN
    // AS PAINTED, the landing's edge-align being free to scroll the live
    // viewport — and a step that moved the cursor then places the
    // viewport so the cursor paints in that same column, clamped to the
    // waveform's edge columns (never changing the zoom), in every view,
    // target view on the warp column included; a walled step moved nothing
    // and moves no camera. Every press runs through this body, so the
    // posture is kept and read again at each step.
    //
    // THE PRIOR COLUMN IS THE PAINTED ONE (architect 2026-09-24, strictly as
    // painted): the column the playhead's pixels stand in, on the basis they
    // were painted with — the PLATE basis (GuiPaintHandler::
    // plate_viewport_basis, the one paint_playheads draws the cursor through,
    // playhead_pixel_x's contract), rounded once through displayed_column_at
    // as the stem's own placement — never the live viewport, which a viewport
    // job in flight has moved ahead of the pixels. The plate rather than the
    // item basis because this site reaches the paint handler and the plate is
    // the playhead's own registration: every user-driven camera write
    // (this hold's own included) rebuilds the plate synchronously, so the
    // key's next tap reads the column the last step's write placed even
    // before a frame promotes the item mirror. THAT REBUILD IS OWED (the
    // pre-paint hook pays it, Viewport::kick_waveform_sync),
    // so this site FLUSHES it before the read: a tap delivered in the same
    // drain as the previous step would otherwise read the plate that step's
    // camera write replaced, and the held column would creep by the step.
    // Cold (no plate built yet —
    // nothing painted, so no painted column), the item basis, which is then
    // the live viewport by its own contract. The camera write itself stays a
    // live clamp_viewport_start write (hold_subject_column_after_nudge, the
    // marker nudge's shape).
    paint_handler.flush_owed_waveform_rebuild();
    const int64_t cursor_before = app.playhead_cursor_sample;
    double  painted_vp_start = 0.0;
    double  painted_spp      = 0.0;
    int64_t painted_origin   = 0;
    if (paint_handler.wf_cache.fp_area_w > 0) {
        const GuiPaintHandler::PlateViewportBasis plate =
            paint_handler.plate_viewport_basis();
        painted_vp_start = plate.vp_start;
        painted_spp      = plate.spp;
        painted_origin   = plate.lattice_origin;
    } else {
        const ItemViewportBasis basis = item_viewport_basis(app, audio);
        painted_vp_start = basis.vp_start;
        painted_spp      = basis.spp;
        painted_origin   = basis.lattice_origin;
    }
    viewport.move_playhead_by_arrow_step(step);
    if (camera == NudgeCamera::HoldColumn && painted_spp > 0.0 &&
        app.playhead_cursor_sample != cursor_before)
        viewport.hold_subject_column_after_nudge(
            displayed_x_at(static_cast<double>(cursor_before),
                           painted_vp_start, painted_spp, painted_origin),
            /*flies=*/false);
    app.camera_hold = hold_before;
}

void GuiInputHandler::handle_plain_bare_keys(GuiKey key) {
    switch (key) {
    // (NO ESCAPE ARM: bare Esc is the editors' alone (2026-10-30), the
    // editor's cancel its one producer — on_key's Esc statement.)
    case GuiKeys::Left:
        // THE WAVEFORM-LANE STEP — one step back in the active column's unit
        // (horizontal_arrow_step, gui_input.h: a painted column, or a hop on
        // the phase-reset column), through the act owner directly above this
        // dispatch, whose camera is the hold posture's.
        run_waveform_lane_playhead_step(
            horizontal_arrow_step(-1, app.active_markers_view));
        break;
    case GuiKeys::Right:
        run_waveform_lane_playhead_step(
            horizontal_arrow_step(+1, app.active_markers_view));
        break;
    case GuiKeys::R:
        // Toggle the restrict lamp (architect 2026-10-29).
        // The whole body lives in GuiPlaybackLifecycle::
        // toggle_restrict, shared with the chrome key's
        // chord and, for its lit edge alone, the open's seat
        // (seat_lit_lamps). History-less, legal on a locked tab and
        // under the grid-iterations lock; refused in the `h` view at that
        // mode's allowlist, where a lit lamp stays lit, doing nothing
        // (architect 2026-11-25). Inside the render player bare `r` is Repeat One,
        // taken by the player's router before this dispatch is reached.
        playback_lifecycle.toggle_restrict();
        break;
    case GuiKeys::W:
        // Toggle the TRIM arm lamp (architect 2026-11-07). The setter is
        // GuiInputHandler::set_trim_armed, shared with the chrome's
        // TRIM key's chord and the off edges its
        // declaration lists (the sweep's commit, ADD SEL's lit edge, every
        // other trim write and the `h` view's entry); its own
        // lit edge puts ADD SEL out (the radio, 2026-11-10).
        // History-less, legal on a locked tab and under the grid-iterations
        // lock (trim is band); refused in the `h` view at that mode's
        // allowlist. Silent: the lamp's face shows the new state.
        // IN SOURCE VIEW IT ACTS ON NOTHING, silently (the trim is target
        // view's, whole: trim_stands_in_view, app_state.h, architect
        // 2026-12-03): a tap the chrome showed live in target view can arrive
        // after the switch to source view and before the next publication
        // (the KEYS are as published, ui_snapshot_key_published_live: the
        // act answers for itself).
        if (!trim_stands_in_view(app)) break;
        set_trim_armed(!app.trim_armed);
        break;
    case GuiKeys::Grave:
        // Toggle the Waveform Magnification lamp (architect 2026-09-24; the
        // bare backtick 2026-09-23): lit shows the continuous gain derived from the source
        // (GuiAudio::gain_curve) in both audio views, dark the raw picture.
        // The one bare form reaches here (is_waveform_magnification_key, the
        // caller having gated on no modifiers). Silent: the lamp's face shows
        // the new state, and the picture goes to it on the magnification's
        // spring (architect 2026-12-02; AppState::magnify_spring). The
        // switch is GuiInputHandler::set_show_waveform_magnification, shared
        // with the chrome key's chord and with nothing else.
        // History-less, one-shot, legal on a locked tab and under the
        // read-only lock and in the `h` view (admitted at that mode's
        // allowlist, 2026-10-12). NO REFUSAL OF ITS OWN (architect
        // 2026-12-07): this dispatch runs on a loaded piece alone (on_key's
        // head gate), and a loaded piece always has its gain curve
        // (GuiAudio::gain_curve, a member of the load and of its `.peaks`
        // cache).
        set_show_waveform_magnification(!app.show_waveform_magnification);
        break;
    case GuiKeys::Release:
        // Toggle the release of the sound device (architect 2026-11-26, the
        // RELEASE lamp; GuiPlaybackLifecycle::toggle_device_release, the
        // one chokepoint: dark, the stop body and the release; lit, the
        // reopen). The one bare form reaches here, its one producer the
        // chrome key's chord. Silent: the lamp's face shows
        // the new state. History-less, legal on a locked tab, under the
        // grid-iterations lock and in the `h` view (all three allowlists
        // admit it; the view's claim above this dispatch does not own it).
        // The face's mirror is settled here, in the press's own pass, so
        // the tick's publish shows the new lamp (settle_device_release_lamp).
        playback_lifecycle.toggle_device_release();
        settle_device_release_lamp();
        break;
    case GuiKeys::C:
        // The center command, whose recipe and whose history-mode twin both live
        // at its owner (run_center_command), through the centre key's act,
        // which arms the hold posture an explicit centring arms
        // (run_center_key_command; AppState::camera_hold). This arm is
        // unreachable while the mode stands — handle_history_mode_key claims
        // `c` above this dispatch — so the owner's fork decides nothing for it.
        run_center_key_command();
        break;
    case GuiKeys::Home:
        // The trim-begin jump. The body is shared with End and with the two
        // SHIFT forms (run_playhead_end_jump, above this dispatch).
        run_playhead_end_jump(/*forward=*/false, /*whole_piece=*/false);
        break;
    case GuiKeys::End:
        // The owner's `forward` arm, which is trim_range's END minus one — the
        // last frame INSIDE the window.
        run_playhead_end_jump(/*forward=*/true, /*whole_piece=*/false);
        break;
    default:
        // THE UNBOUND BARE KEY IS SILENT (architect 2026-08-30, the
        // unbound-keys ruling), the strict-modifier tail's other half and its
        // identical answer — this dispatch is the end of the bare road, so a
        // key reaching here binds nothing at all in this state (bare `u`, `g`,
        // `v`, `,` and `.` outside the `h` view; the digits 4..9; a keysym with
        // no spelling), and saying nothing is what identifies it as unbound.
        // AND THE GATES AGREE WITH THIS ARM (2026-09-01): the read-only lock,
        // the two drag gates and the loading gate ask chord_is_bound, which
        // reads the mode bit (gui_input.h), so each answers those five (and
        // the walk's two shifted spellings) outside the `h` view with this
        // default's silence, never a card. The rule and its consequences for the gates are at the
        // tail this arm pairs with (the end of on_key, input_handler.cpp).
        break;
    }
}

// Top-flag editor key routing. See the declaration for the consumed/command
// contract. BOTH kinds take the shared modal route (architect 2026-07-28)
// and differ only in their commit / cancel bodies: the FlagPayload editor
// commits the flag's own payload and the IterBound editor commits its bound.
// Esc / Enter are the session's only exits: NO HATCH (2026-10-25), every
// other chord consumed at the gate.
bool GuiInputHandler::handle_top_flag_editor_key(GuiKey key,
                                                 GuiInputState mods) {
    if (app.top_flag_editor.kind == text_editor::Kind::IterBound) {
        // The ITERATION BOUND editor: the payload editor's route — the same
        // modal route.
        return route_modal_editor_key(
            app.top_flag_editor, key, mods,
            [this] { flag_editor.commit_iter_bound_edit(); },
            [this] { flag_editor.exit_top_flag_edit_no_commit(); });
    }
    // FlagPayload: the same modal route.
    return route_modal_editor_key(
        app.top_flag_editor, key, mods,
        [this] { flag_editor.commit_top_flag_edit(); },
        [this] { flag_editor.exit_top_flag_edit_no_commit(); });
}

// Settings-prompt editor key routing, through the shared modal route.
//
// THE EDITOR'S CLOSE RETURNS TO THE SETTINGS PAGE (architect 2026-10-28:
// "otherwise it's assumed I am editing one key only" — the
// line editor a sub-page of the page, as the value lists are), and THIS IS
// ITS ONE HOOK: every road that closes the editor without leaving the
// program passes through this route — the editor's Enter and Esc, its only
// controls (architect 2026-11-20) — so an
// editor standing before the key and gone after it is Enter applied, Enter
// unchanged or Esc, and the page reopens through its own open road
// (open_settings_page: its guards, a fresh session, its modal-open stop a
// no-op, playback already stopped at the editor's open), seated on the row the
// editor was opened from (GuiSettingsEditor::page_key — the open's key, the
// one the commit wrote, nothing typed naming another; architect 2026-11-19).
// A REFUSED commit leaves the editor standing and reopens nothing. THE EXIT
// ROAD does not come here (GuiPrompt::request_close tears the editor down
// through close_modal_editors_no_commit, the picker already closed for the
// quit): a quit reopens no page.
// THE TRIM PRESET'S NAME EDITOR RIDES THIS ROUTE AND THIS HOOK (architect
// 2026-10-28): the line editor's buffer carries its kind
// (Kind::TrimPresetName, AppState::settings_editor), so the same roads reach
// here — the editor's Enter and Esc —
// and the KIND, read before the route (a close resets it), forks the route
// and the return: the name's commit (commit_trim_preset_name), and on the close THE TRIM PRESETS LIST
// REOPENS (open_trim_presets) seated on the name the commit or the name
// editor's open left (trim_name_seat_; empty for a list that stood with no
// row lit, which comes back with none), the settings page's return one content over; a refused
// name leaves the editor standing and reopens nothing.
// THE BPM FORM'S LINE EDITOR RIDES IT THE SAME WAY (architect 2026-10-29):
// Kind::BpmField, read before the route like the name's, forks the route
// and the return — the field's commit (GuiFlagEditor::commit_bpm_field), and on the close THE BPM FORM
// REOPENS (open_bpm_form) seated on the field's row, the session's target,
// read before the close resets it; a refused field leaves the editor
// standing and reopens nothing. The BPM mode stands across the edit: the form's
// session is the form or this editor.
// A DROPPED FILE'S NEW PROJECT'S NAME RIDES IT TOO (architect 2026-12-08):
// Kind::ProjectName forks the route — the drop's commit (commit_drop_name)
// and its cancel (cancel_drop_name, the drop's end) — and its close reopens
// nothing, the editor having been opened from no list.
// THE PROJECTS PAGE'S RENAME RIDES IT AS THE PRESETS' NAME DOES (architect
// 2026-12-09): Kind::ProjectRename forks the route — the rename's commit
// (commit_project_rename) — and on the close THE PROJECTS PAGE REOPENS
// (open_project_picker) seated on the name the commit or the editor's open
// left (project_rename_seat_: the renamed row, else the row the editor was
// opened over); where the commit seated the open project's reopen, the
// close is asked then, REOPEN-targeted, its question over the page back
// under it (project_rename_closes_). A refused name leaves the editor
// standing and reopens nothing.
bool GuiInputHandler::handle_settings_editor_key(GuiKey key,
                                                 GuiInputState mods) {
    const bool was_active = text_editor::is_active(app.settings_editor);
    const text_editor::Kind kind = app.settings_editor.kind;
    const int target = app.settings_editor.target;
    const bool consumed = [&] {
        switch (kind) {
            case text_editor::Kind::TrimPresetName:
                return route_modal_editor_key(
                    app.settings_editor, key, mods,
                    [this] { commit_trim_preset_name(); },
                    [this] { settings_editor.exit_no_commit(); });
            case text_editor::Kind::BpmField:
                return route_modal_editor_key(
                    app.settings_editor, key, mods,
                    [this] { flag_editor.commit_bpm_field(); },
                    [this] { settings_editor.exit_no_commit(); });
            case text_editor::Kind::ProjectName:
                return route_modal_editor_key(
                    app.settings_editor, key, mods,
                    [this] { commit_drop_name(); },
                    [this] { cancel_drop_name(); });
            case text_editor::Kind::ProjectRename:
                return route_modal_editor_key(
                    app.settings_editor, key, mods,
                    [this] { commit_project_rename(); },
                    [this] { settings_editor.exit_no_commit(); });
            default:
                return route_modal_editor_key(
                    app.settings_editor, key, mods,
                    [this] { settings_editor.commit(); },
                    [this] { settings_editor.exit_no_commit(); });
        }
    }();
    if (was_active && !text_editor::is_active(app.settings_editor)) {
        switch (kind) {
            case text_editor::Kind::TrimPresetName:
                open_trim_presets(trim_name_seat_);
                break;
            case text_editor::Kind::BpmField:
                open_bpm_form(static_cast<GuiBpmField>(target));
                break;
            case text_editor::Kind::ProjectName:
                // OPENED FROM NO LIST, IT RETURNS TO NONE: its commit went on
                // to the question or the copy, its cancel ended the drop.
                break;
            case text_editor::Kind::ProjectRename:
                open_project_picker(project_rename_seat_);
                // THE OPEN PROJECT'S RENAME ASKS ITS CLOSE NOW, the page back
                // under the question (the declaration's contract).
                if (project_rename_closes_) {
                    project_rename_closes_ = false;
                    prompt.request_close(GuiCloseTarget::Reopen);
                }
                break;
            default:
                open_settings_page(settings_editor.page_key());
                break;
        }
    }
    return consumed;
}
