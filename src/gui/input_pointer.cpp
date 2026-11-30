#include "input_handler.h"
#include "notifications.h"

#include "gui_display_context.h"
#include "warp_frame_map_view.h"
#include "marker_drag.h"
#include "folder_overlay.h"
#include "paint_handler.h"
#include "render.h"
#include "text_editor.h"
#include "ui_snapshot.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

// GuiInputHandler pointer-gesture handlers (on_button_press,
// on_button_release, on_motion), lifted verbatim from input_handler.cpp. The
// methods are declared on GuiInputHandler in input_handler.h, and the
// platform layer's pointer callbacks dispatch to them unchanged, so this is a
// pure definition move.
namespace {

// monotonic_ms() (the press-driven CLOCK_MONOTONIC ms time base for the
// double tap and the holds) is the shared reader declared in app_state.h — one owner, no
// per-TU clock copy.

// THE PRESS CLAIM'S HALF OF THE BUTTON ROSTER (the roster itself is
// RedesignButton, app_state.h): the KEYBOARD CHORD each button on the top
// icon row and the bottom icon row fires. The
// painter's label/icon table (paint_handler.cpp) is the other half; both key off
// the same ids. NO ROSTER ENTRY IS ABSENT; the static_assert below this
// table makes "the table's length IS the roster" a build-time fact.
//
// The `ctrl` column likewise is each button's OWN chord (Save's Ctrl+S,
// PASTE's Ctrl+P and the rest): the pointer carries no ctrl into a chord
// (architect 2026-11-08: the barrel is no chrome modifier;
// redesign_button_shift_admits' head), save the walk pair's hold, whose
// ruled translation adds the ctrl at the lift (architect 2026-11-24;
// run_roster_key). The `shift` column is each button's
// OWN chord — TWO rows set it: Redo's Ctrl+Shift+Z and PREVIOUS MARKER's
// Shift+Tab (2026-09-29), the walk's direction bit, which the backward
// march, Ctrl+Shift+Tab, keeps under the hold's ctrl. It is not
// the whole shift story: the SHIFT-ADMITTING buttons OR the long press's shift
// into this field to reach their twins, and which buttons those are lives at
// redesign_button_shift_admits (app_state.h), which the tooltip's own table is
    // static_asserted against.
struct ToolbarChord {
    RedesignButton id;
    GuiKey         key;
    bool           ctrl;
    bool           shift;
    bool           alt;
    // (WHICH BUTTONS ADMIT A MODIFIER is NOT a column here: it is
    // redesign_button_shift_admits, app_state.h, the hold's shift the one
    // admission, because the TOOLTIP's
    // MODIFIER LINE must appear exactly where a modified press does something —
    // a static_assert beside that table enforces it. One fact, two readers.)
    //
    // (NO RADIO COLUMN (architect 2026-10-23 night: "pushing a button in, I
    // would expect always to cause it to pop out … building a suction on the
    // other one is the right way to go"): the lift dispatches the member's own
    // bare digit like every
    // roster button, and the selector's arm in GuiInputHandler::on_key
    // resolves a press on the standing value to its axis's other value, so
    // the button and its key are one rule with no flag here. A hold on the
    // lit member keeps it lit.)
};

// THE PRESS CLAIM'S HALF OF THE BUTTON ROSTER — every CHORD-DISPATCHING button
// — the top icon row and the bottom icon row — in one
// table. The flags above
// are the
// only axes the rows differ on, so they share one act body
// (run_roster_key) instead of accumulating a special case per row.
//
// EVERY BUTTON OF BOTH ICON ROWS IS HERE, and quit has one road, BACK (no
// chord spells it, architect 2026-10-30).
constexpr ToolbarChord kToolbarChords[] = {
    // THE TOP ICON ROW's first keys: Open Project, Save, Undo, Redo, Render.
    //
    // OPEN PROJECT (architect 2026-10-07), the row's first button, a group
    // of its own: Ctrl+O, the project picker.
    // It admits SHIFT — Revert, the one translated twin (the lift's chord
    // build below) — and nothing else.
    {RedesignButton::OpenProject, GuiKeys::O,  true,  false, false},   // Ctrl+O (+Shift: Ctrl+Alt+O)
    // SAVE ADMITS SHIFT on the main page (architect 2026-11-24): its long
    // press is Ctrl+Shift+S, the publish chord — Save and Commit
    // (run_publish_chord's head owns the two acts) — the row's own key under
    // both modifiers, the shift carried rather than tabled, no translation. In
    // the `h` view its plain lift is already that chord, Force Save and Commit
    // (save_button_publishes), so there the hold runs the same act.
    {RedesignButton::Save,       GuiKeys::S,   true,  false, false},   // Ctrl+S (+Shift, and in `h`: Ctrl+Shift+S, save_button_publishes)
    {RedesignButton::Undo,       GuiKeys::Z,   true,  false, false},   // Ctrl+Z
    {RedesignButton::Redo,       GuiKeys::Z,   true,  true,  false},   // Ctrl+Shift+Z
    {RedesignButton::Render,     GuiKeys::R,   true,  false, true},   // Ctrl+Alt+R (+Shift)
    // (The view axes' buttons are the two radio pairs
    // below, architect 2026-10-14, each member its own absolute chord; the
    // four selectors are the axes' only road.)
    // THIS TABLE DOES NOT DECIDE
    // PAINTED ORDER — every one of its readers matches by id or by published
    // rect, never by position — but it is kept in the row's order so nobody
    // reads a mismatch here as the layout's truth; that truth is the
    // painter's kIconRowButtons, with each group's leader at
    // redesign_button_opens_icon_group (app_state.h).
    // ZOOM IN AND ZOOM OUT (architect 2026-10-27, the pair's return in
    // front of Zoom to Fit): bare `=` and bare `-`, the zoom step one level
    // about the viewport's centre (Viewport::zoom_step), two momentary
    // navigation chords. NEITHER ADMITS A MODIFIER (architect 2026-11-08)
    // and NEITHER REPEATS. Both stay LIVE in the `h` view and under
    // both locks — the chords are on all three allowlists (is_zoom_step_key)
    // — so the derived partition answers live with nothing hand-listed.
    {RedesignButton::IconZoomIn,
     GuiKeys::Equal,  false, false, false},                             // bare =
    {RedesignButton::IconZoomOut,
     GuiKeys::Minus,  false, false, false},                             // bare -
    // ZOOM TO FIT (2026-08-12): a momentary
    // navigation chord, the command's pointer home, click face like
    // the rest of the row. It stays LIVE in the `h` view — `0` and Shift+0
    // are on the mode's allowlist — which the derived partition answers with nothing
    // hand-listed.
    // IT ADMITS SHIFT (2026-10-24, redesign_button_shift_admits): its long
    // press dispatches
    // Shift+0, FRAME THE TRIM (the trim bar's double tap). (RESET TRIM is
    // the PRESETS row's Shift+T, below.)
    {RedesignButton::IconZoomFitBest,  GuiKeys::Digit0, false, false, false}, // bare 0 (+Shift: Shift+0)
    // WAVEFORM MAGNIFICATION (architect 2026-09-22) — the bare
    // backtick, a TOGGLE with
    // a lamp, right after Zoom to Fit. Live in both audio views, on a locked tab and
    // under the read-only lock (a display posture on that allowlist), and
    // DEAD in the `h` view, whose allowlist does not name it.
    {RedesignButton::IconWaveformMagnification,
     GuiKeys::Grave, false, false, false},                            // bare `
    // FOLLOW (architect 2026-09-23) — bare `f`, a TOGGLE with a lamp
    // (AppState::follow), behind the magnification lamp. Live on a locked tab
    // and under the grid-iterations lock (navigation), DEAD in the `h` view,
    // whose allowlist does not name it.
    {RedesignButton::IconFollow, GuiKeys::F,   false, false, false},   // bare f
    // RESTRICT (architect 2026-10-29) — bare `r`, a TOGGLE with a lamp
    // (AppState::restrict), behind Follow, its radio partner. Live on a
    // locked tab and under the grid-iterations lock (navigation), DEAD in
    // the `h` view, whose allowlist does not name it. No modifier, no repeat.
    {RedesignButton::IconRestrict, GuiKeys::R, false, false, false},   // bare r
    // THE TRIM ARM LAMP (architect 2026-11-07) — bare `w`, a
    // TOGGLE with a lamp (AppState::trim_armed), behind Restrict: lit, the
    // next single-contact drag on the waveform is the trim sweep. Live on a
    // locked tab and under the grid-iterations lock (trim is band,
    // read_only_key_blocked), DEAD and hidden in the `h` view, whose
    // allowlist does not name it. No modifier, no repeat, no long-press act.
    {RedesignButton::IconTrimArm, GuiKeys::W, false, false, false},    // bare w
    // THE PRESETS KEY (architect 2026-10-28 night; 2026-11-07),
    // the zoom group's tail behind the TRIM lamp: bare `t`, the trim
    // presets list's opener through on_key
    // like every row, so the `h` view refuses the lift as it refuses the key
    // (the face hidden there by the derived partition) while a locked tab
    // and grid iterations admit both (read_only_key_blocked, trim being
    // band). Under the standing list the key is lit and its lift is the
    // picker router's close (route_picker_key). No repeat. IT ADMITS SHIFT
    // (architect 2026-11-08): its long press dispatches
    // SHIFT+T, RESET TRIM (handle_trim_maximize) — under the standing list
    // too, where the router runs the reset and the list stays.
    {RedesignButton::IconTrimPresets, GuiKeys::T, false, false, false}, // bare t (+Shift: Shift+T)
    // THE ITERATION GROUP (architect 2026-09-04): BPM and grid iterations
    // are BUTTONS and this table is their chord half. BPM'S KEY IS
    // CTRL+B (architect 2026-09-15): a Ctrl chord guards
    // against a stray bare press, as Ctrl+D and Ctrl+N do (the arm is at
    // handle_mode_keys, input_key_dispatch.cpp); the button is its chord.
    //
    // NEITHER ADMITS A FURTHER MODIFIER and neither repeats: the BPM opener
    // raises a modal editor, which a repeat could only raise onto itself, and
    // the mode toggle is one bit. Both are TOGGLES-or-acts rather than radios
    // — the mode flag presses through in both directions — and both are
    // consumed by the `h` view, which answers them dead through the derived
    // partition below with nothing hand-listed.
    {RedesignButton::IconBpm,  GuiKeys::B,   true,  false, false},     // Ctrl+B
    {RedesignButton::IconIter, GuiKeys::I,   false, false, false},     // bare i
    // FLATTEN CLOSES THE GROUP (architect 2026-09-19): CTRL+F, which clears
    // EVERY warp marker's tempo deviation terms. ITS SEAT IS A
    // CLASSIFICATION BY SUBJECT — a deviation term exists because a GRID SWEEP
    // APPENDED ONE to every cell it wrote, so the act that takes those terms
    // off again stands beside the mode that produces them, and both read the
    // piece rather than a selection (the full reasoning is at the roster
    // entry, app_state.h).
    //
    // BUTTON-IS-ITS-CHORD HOLDS LITERALLY: the press dispatches Ctrl+F
    // through on_key at the LIFT like every other chrome button. The ACT is on_key's own
    // arm and there is no second body, so both locks, the W-column rule, the
    // nothing-to-flatten refusal and the card are all inherited whole.
    //
    // AND IT ADMITS SHIFT, alone in this group: its twin is CTRL+SHIFT+F,
    // which COLLAPSES those
    // terms into their one sum instead of removing them — so a LONG PRESS
    // (the system's long click) reaches the second act. The row's own `shift`
    // bit stays FALSE: the shift is the hold's, ORed in at the lift
    // (run_roster_key); the membership is
    // redesign_button_shift_admits (app_state.h) and the tooltip's second
    // line is bound to it by that predicate's static_assert.
    //
    // NOT A RADIO AND NO LAMP (an act, not a mode).
    {RedesignButton::IconFlatten, GuiKeys::F,   true,  false, false},  // Ctrl+F
    // THE RENDER-ENTRY GROUP (architect 2026-08-14): LISTEN AND THE PADLOCK.
    // Bare `l` is the player's one BUTTON; bare `'` outside the
    // `h` view opens the same player from the keyboard, which is why
    // listen stays lit in every state this row is live in but a running
    // render, which the open refuses (redesign_button_enabled).
    {RedesignButton::IconListen, GuiKeys::L,   false, false, false},   // bare l
    // THE READ-ONLY TOGGLE (2026-08-14): bare
    // `o` toggles the ACTIVE tab's read-only bit. A TOGGLE like
    // iteration — its selected face reads the live bit its own chord flips —
    // and NOT a radio: it presses through in both directions. The button is
    // its chord with no exception (the roster record is at
    // RedesignButton::IconReadOnly).
    {RedesignButton::IconReadOnly, GuiKeys::O, false, false, false},   // bare o
    // THE SCORE (architect 2026-10-26), between the padlock and Settings
    // (architect 2026-11-10): bare `m`,
    // the score viewer's opener through on_key like every row, so the `h`
    // view refuses the lift as it refuses the key (the face hidden there by
    // the derived partition, Settings' own answer) while a locked tab and
    // grid iterations admit both (read_only_key_blocked). Under the standing
    // viewer the key is lit and its lift is the viewer's own router's close
    // (route_score_viewer_key). No modifier, no repeat.
    {RedesignButton::IconScore, GuiKeys::M, false, false, false},      // bare m
    // SETTINGS (architect 2026-09-29), between the Score key and the
    // release lamp (architect 2026-11-10): bare
    // `;`, the settings page (2026-10-28), through on_key like every row, so
    // the `h` view refuses the lift exactly as it refuses the key, the face
    // greying there first (redesign_button_enabled); a locked tab and grid
    // iterations admit both (the lock governs the keys, not
    // the editor — read_only_key_blocked). No repeat, NO MODIFIER (architect
    // 2026-10-28: "plain press only. retire long press"). The key sits lit
    // while the page or the value list it swaps in stands, its lift the
    // close (redesign_button_selected, route_picker_key).
    {RedesignButton::IconSettings, GuiKeys::Semicolon, false, false, false}, // bare ;
    // THE RELEASE LAMP (architect 2026-11-26), behind Settings, the
    // third run's last: its INTERNAL CHORD, GuiKeys::Release bare —
    // no key spells it and no editor has it, so this row is its one
    // producer — a TOGGLE with a lamp (GuiPlayback::
    // device_released). Live on a locked tab, under the grid-iterations
    // lock and in the `h` view (all three allowlists admit it). No
    // modifier, no repeat, no hold (a lamp carries no second action).
    {RedesignButton::IconRelease, GuiKeys::Release, false, false, false},  // the internal chord
    // THE HISTORY MODE (2026-08-04): bare `h`, a TOGGLE like
    // iteration — its chord opens the mode and closes it, and the button
    // dispatches on both edges because the top icon row's claim sits ABOVE the
    // mode's pointer gate (the rows' presses are covered by the KEYBOARD gate
    // instead, which admits `h` through handle_history_mode_key one line before
    // the allowlist). It stands right-anchored, the view pairs' run's first
    // case (2026-10-06, kIconRowHistoryOpener, paint_handler.cpp).
    {RedesignButton::IconHistory, GuiKeys::H, false, false, false},     // bare h
    // THE WALK LAMP (architect 2026-08-18; 2026-10-26) — which walk the `h`
    // view's lane reads: the committed
    // checkpoint history or this session's own undo/redo timeline. BARE `g`,
    // a TOGGLE over the two walks, the button flipping the same axis through
    // the same switch owner (set_history_delta).
    {RedesignButton::SessionHistory,
     GuiKeys::G,      false, false, false},                             // bare g
    // THE HISTORY COMPANIONS — the history group behind the opener
    // (2026-08-18), standing only in the `h` view (2026-10-05; the
    // stand-ins, kIconRowHistoryStandIns and kTransportHistoryStandIns).
    //
    // THE CUMULATIVE READING'S TOGGLE (2026-08-08; architect 2026-10-26):
    // bare `u` flips the history view's delta between ITERATIVE
    // (off) and CUMULATIVE (on). A TOGGLE like the history button — the
    // selected face reads the live bit its own chord flips. Its key, like the
    // walk lamp's and the three entries' below, is bound ONLY inside the
    // view; WHAT KEEPS THEM FROM DISPATCHING OUTSIDE ONE IS THEIR ENABLED BIT
    // (2026-08-05): outside the view they do not
    // stand, publishing empty rects, and a press is consumed at
    // ui_key_tap's as-published gate (the arm and its reasoning are at
    // redesign_button_enabled).
    {RedesignButton::HistoryCumulative,
     GuiKeys::U,      false, false, false},                             // bare u
    // THE REVERT ACT (2026-08-05): BARE `v` (2026-09-01, the dispatch arm,
    // input_handler.cpp) applies the view's SELECTED diff
    // flags backwards into the live state and closes the view. Momentary like
    // the two
    // below — not a radio, not a toggle, click face only. It is one of the TWO
    // entries here whose chord is NOT claimed by the mode's own vocabulary
    // (the load-in-place at the group's tail is the other):
    // it dispatches from on_key's ordinary body, BELOW the read-only gate, so
    // a locked tab refuses the click exactly as it refuses the key. BOTH OF ITS
    // IN-VIEW REFUSALS WEAR THE GREY (2026-08-30) — the lock's and the
    // mode's empty-subject one, both composed into this entry's own admission
    // (history_revert_actionable) and reaching the face through the DERIVED
    // partition, which walks the chord through this very table — so the click
    // is consumed with no card and the grey is the message (the
    // truthful-buttons ruling).
    // OUTSIDE the view the button does not stand, like its
    // neighbours, and there is no click to consume at all.
    {RedesignButton::HistoryRevert,
     GuiKeys::V,      false, false, false},                             // bare v
    // THE WALK'S TWO STEPS (2026-08-05): bare `,` steps OLDER and bare `.`
    // NEWER, through the same dispatch and therefore through
    // handle_history_mode_key's own arm — walls clamped as consumed no-ops
    // there, exactly as the keys behave. Neither is a radio and neither is a
    // toggle: they are momentary steps, so both flags read like copy's and
    // paste's, and only the CLICK face is set. Outside the view they never
    // dispatch at all — the dead face's consumed press, per the Cumulative
    // entry's note above; and even reached, bare `,` and `.` are bound in
    // handle_history_mode_key alone, so there is nothing for them to fire.
    //
    // NO HOLD-REPEAT, THOUGH THEY STAND IN THE ARROWS' SEATS (architect
    // 2026-10-11): in the `h` view the two take the Left / Right arrows' places
    // on the bottom icon row (kTransportHistoryStandIns). They are
    // shift-admitting: the long press IS the shifted press, the jump to the
    // walk's end. A deliberate asymmetry with the arrows, whose hold has no
    // act.
    {RedesignButton::HistoryOlder,
     GuiKeys::Comma,  false, false, false},                             // bare ,
    {RedesignButton::HistoryNewer,
     GuiKeys::Period, false, false, false},                             // bare .
    // THE LOAD IN PLACE, the group's last (architect 2026-09-01: "move
    // the button to the history section"). It synthesizes bare `'`, and the
    // chord's own fork is what makes the seat safe: inside the view
    // `'` raises the confirmation on the viewed member, which is this button's
    // whole act, and outside it the press never reaches dispatch at all, the
    // face being dead there (ui_key_tap's as-published gate) exactly as
    // the companions above. Momentary like Revert and the two steps: click face
    // only.
    // It is the group's second entry whose chord is not the mode's own
    // vocabulary — `'` is an ALLOWLIST admission, so a locked tab's click is
    // refused below the mode gate exactly as the key is, Revert's own shape.
    {RedesignButton::IconLoadInPlace,
     GuiKeys::Apostrophe, false, false, false},  // bare '
    // THE VIEW PAIRS, the icon row's last, flush at its right edge (architect
    // 2026-10-14): Source and Target on bare 1 / 2 (the audio view, the
    // markers view untouched), Warp and Phase Reset on bare 3 / 4 (the markers
    // view, the audio view untouched), in the painter's order
    // (kIconRowViewPairs, paint_handler.cpp). Everything
    // the selectors own arrives by construction through on_key's own handler —
    // each key's one axis, the refused target entry, the coincidence
    // auto-select, the read-only admission (they are navigation), the modal
    // swallow, and THE POP (2026-10-23 night): a press on the lit member
    // selects its pair's other member, the key's own resolution. There is no
    // second route to keep in step. The row's click face, no flag.
    {RedesignButton::ViewSource, GuiKeys::Digit1, false, false, false}, // bare 1
    {RedesignButton::ViewTarget, GuiKeys::Digit2, false, false, false}, // bare 2
    {RedesignButton::ViewWarp,   GuiKeys::Digit3, false, false, false}, // bare 3
    {RedesignButton::ViewPhase,  GuiKeys::Digit4, false, false, false}, // bare 4
    // THE TAB PAIR (architect 2026-11-24), behind the view pairs, the row's
    // last: Tab A and Tab B on bare 5 / 6, the selectors' digits continued,
    // the A/B tab switch through on_key's tab family
    // (handle_tab_switch_keys) — THE POP, the key for the tab standing
    // selecting the other, the key's own resolution. ITS GATES ARE THE TAB
    // SWITCH'S (is_tab_selector_key, gui_input.h): admitted on a locked tab,
    // in the `h` view and under the grid iterations lamp in every state. No
    // modifier, no repeat, the row's click face.
    {RedesignButton::ViewTabA,   GuiKeys::Digit5, false, false, false}, // bare 5
    {RedesignButton::ViewTabB,   GuiKeys::Digit6, false, false, false}, // bare 6
    // THE BOTTOM ICON ROW (architect 2026-08-11). TWENTY
    // ordinary rows (Older / Newer, the history stand-ins, stand apart),
    // every chord already bound elsewhere: the row adds no semantics
    // anywhere — each button is its key, through this one table like the rest
    // of the roster, so the keyboard-modal editor gate, the history-mode
    // allowlists, the read-only gate and every refusal apply by construction, a
    // refusal being a consumed no-op on click exactly as on key. The
    // mid-render Cancel is the RENDER button's stateful face.
    //
    // PLAY AND STOP ARE ONE BUTTON OVER THE ONE Space BINDING (architect
    // 2026-08-15, at his live look at the row), so BUTTON-IS-ITS-CHORD HOLDS
    // EXACTLY here: the lift dispatches bare Space, Space toggles, and the
    // button's GLYPH and TOOLTIP swap on the live audition bit. There is no
    // wrong half to press, which is why this row carries no lamp: two
    // buttons over one chord would leave a press on Stop while stopped
    // STARTING playback, the glyph contradicting the act, and one button has
    // no wrong half. Bare Space, toggle_playback and playback_launch_playable
    // are untouched by construction.
    //
    // The rows below carry the PLAIN chord, as every row does; the
    // admission and its modifier are the roster's, never a column here.
    {RedesignButton::TransportPlayStop,
     GuiKeys::Space,  false, false, false},                             // bare Space
    // GO TO START / GO TO END (architect 2026-10-24): bare Home /
    // End, the trim bounds' jump (run_playhead_end_jump), the press
    // dispatching the key at the lift. THEY ADMIT SHIFT
    // (redesign_button_shift_admits): the long press
    // dispatches SHIFT+HOME / SHIFT+END, the whole piece's 0 and EOF — the
    // glass's road to them — and a ctrl press is refused at the modifier
    // gate (chrome_band_modifiers_refused; Ctrl+Home / Ctrl+End bind
    // nothing). No lamp, no repeat
    // (a jump has one destination, so the long press is free to be the
    // shift). Both locks admit both forms, and in the `h` view the mode owns
    // both (history_mode_owns_key), so the buttons stand there.
    {RedesignButton::TransportSkipBack,
     GuiKeys::Home,   false, false, false},                             // Home (+Shift: Shift+Home)
    {RedesignButton::TransportSkipForward,
     GuiKeys::End,    false, false, false},                             // End (+Shift: Shift+End)
    // THE SINGLE-MARKER VERBS (2026-08-12; the bottom icon row's, architect
    // 2026-08-18): drop, delete, disable toggle and the inherit toggle —
    // authoring chords that OWN THEIR REFUSALS AND CARDS (read-only,
    // the home view, an empty selection, the warp drop's occupied place,
    // architect 2026-11-11), inherited whole through on_key; EACH BUTTON'S
    // PUBLISHED FACE IS ITS OWN ARM in redesign_button_enabled (app_state.h)
    // — the Drop key greying where neither of its forms would act, the
    // occupied place included. The `h` view consumes every one of these chords
    // outright — none of
    // them is on history_mode_key_blocked's allowlist — and answers their
    // faces dead through the derived partition, and the READ-ONLY lock greys
    // them too (2026-08-15), both the BUTTONS' gates rather than the row's.
    {RedesignButton::IconMarkerDrop,    GuiKeys::S,      false, false, false}, // bare s
    // DELETE AND DISABLE ADMIT SHIFT (architect 2026-10-29,
    // redesign_button_shift_admits): the long press
    // dispatches SHIFT+DELETE and CTRL+SHIFT+D, the label definition's
    // references carried with it. Their faces cannot fork per chord, so the
    // shifted lift with no definition selected reaches its arm's card.
    {RedesignButton::IconMarkerDelete,  GuiKeys::Delete, false, false, false}, // Delete (+Shift: Shift+Delete)
    {RedesignButton::IconMarkerDisable, GuiKeys::D,      true,  false, false}, // Ctrl+D (+Shift: Ctrl+Shift+D)
    {RedesignButton::IconMarkerInherit, GuiKeys::N,      true,  false, false}, // Ctrl+N
    // JUMP TO DEFINING MARKER (architect 2026-09-29), the verb group's FIFTH:
    // CTRL+J, the jump to the marker the focused value came from on the other
    // A/B tab (jump_to_value_source). Its row carries the ctrl as Ctrl+D's and
    // Ctrl+N's do. IT ADMITS SHIFT (architect 2026-10-14,
    // redesign_button_shift_admits), Toggle Inherit's shape: the long press
    // ORs the shift into the row's ctrl and dispatches
    // CTRL+SHIFT+J, COPY RESOLVED VALUE — the focused marker's resolved value
    // to the system clipboard (copy_focused_marker_value), the copy's own
    // refusals and card. A ctrl press is refused at the modifier gate (the row
    // already carries its ctrl). NOT A RADIO AND NO LAMP (an act), and it does
    // NOT repeat (a jump has one destination, a copy repeats onto itself), so
    // its long press is its shift. ITS GATES ARE NOT THE VERBS': both locks
    // admit both chords (a tab switch, a select, a land, two `c`s and a
    // clipboard write author nothing), so it is lit on a locked tab and under
    // grid iterations wherever either act would run (the twin rule at its
    // enabled arm), while the `h` view consumes both chords and greys it
    // through the derived partition.
    {RedesignButton::IconJumpToDefiningMarker,
     GuiKeys::J,      true,  false, false},                             // Ctrl+J (+Shift: Ctrl+Shift+J)
    // OPEN TEXT EDITOR (architect 2026-10-09: "resurrect the Open Text Editor
    // button. It should go between jump to defining marker and toggle add to
    // selection and the shortcut of course is enter"), the verb group's SIXTH:
    // BARE Return, the key that opens the addressed cell's editor on the
    // focused marker (input_handler.cpp's Return arm) — the on-screen
    // keyboard stands only under an editor, so this button and the double
    // tap on a flag are the opener's roads. THE PRESS
    // DISPATCHES BARE Return THROUGH on_key AT THE LIFT and the act is that
    // arm's exactly, ONE ROAD with no second editor-open body, so every gate
    // the chord meets is the button's by construction: the load, the modal
    // routes, the `h` view's allowlist (which does not name Return, so the
    // derived partition greys it there and the view hides it), the read-only
    // allowlist (which does not name it either — every editor is an
    // authoring surface), the grid-iterations gate (Return admitted on a bound
    // axis alone), the tie's card and flag_editor_open_actionable. NOT A
    // RADIO AND NO LAMP (an act whose editor session is the state), and it
    // does NOT repeat (an opener). IT ADMITS SHIFT (2026-11-10,
    // redesign_button_shift_admits): the long press ORs the hold's shift
    // into this bare row, SHIFT+Return, THE LABEL PASTE — the clipboard's
    // text onto every selected marker's line, no editor opened (the arm
    // below bare Return's, input_handler.cpp). It admits no ctrl: the
    // phase resets' copy and paste are the letter P's (the COPY / PASTE
    // rows, below).
    {RedesignButton::IconOpenTextEditor,
     GuiKeys::Return, false, false, false},                             // bare Return (+Shift: Shift+Return)
    // ADD TO SELECTION (architect 2026-08-18), the verb group's SEVENTH,
    // behind Open Text Editor: BARE `k` — he picked it over `n`
    // (reading as INHERIT) and over `a` (too easy to hit by accident).
    // It is a MODE toggle, so the button's lamp reads the same bit the chord
    // flips and button-is-its-chord holds literally: the press dispatches bare
    // `k` through on_key at the LIFT like every other chrome button, with no
    // timing code of its own anywhere.
    //
    // ITS GATES DIVERGE FROM THE FOUR ABOVE IT and that is the point: the
    // READ-ONLY lock ADMITS it (read_only_key_blocked's allowlist) — a
    // selection is navigation, not authored content — and SO DOES THE `h`
    // VIEW (2026-09-17, history_mode_key_blocked's own admission), where
    // the four above it stay grey: the lamp produces that view's own
    // multi-selection, so this button is lit in there while they are not.
    // The face needs no arm for either fact — the walk below asks each gate
    // about this row's chord.
    {RedesignButton::IconAddToSelection,
     GuiKeys::K,      false, false, false},                             // bare k
    // TOGGLE VALUE DRAG (architect 2026-10-11 ~00:40), the verb group's
    // EIGHTH and last, immediately right of Add to Selection: BARE `[`, the
    // one-shot lamp that arms the flag's value drag, permanently
    // lit under grid iterations (AppState::value_drag_lamp, value_drag_armed;
    // the rule at value_drag_posture). Add to
    // Selection's shape exactly — the lamp reads the bit the chord flips, the
    // press dispatches the chord at the LIFT. ITS
    // GATES ARE THE CHORD'S BY CONSTRUCTION: the read-only allowlist does not
    // name it (the lock refuses both flag drags, so the lamp would arm
    // nothing), the iteration gate admits it (the bound cells are its
    // targets), and the `h` view's allowlist does not name it, so the derived
    // partition greys it there and the view hides it. The phase reset view
    // greys it unlit outside grid iterations at its enabled arm (2026-10-11
    // ~02:05, value_drag_armed). NOT A RADIO, NO REPEAT
    // (a toggle repeats onto itself), NO MODIFIER ADMITTED.
    {RedesignButton::IconValueDrag,
     GuiKeys::BracketLeft, false, false, false},                        // bare [
    // THE COPY / PASTE DUO (architect 2026-11-08), the bottom icon row's
    // leftmost run (kPhaseResetPropagateGroup, paint_handler.cpp; no reader
    // of this table partitions by lane). COPY (architect 2026-10-24): BARE P,
    // the propagate's copy (handle_mode_keys), ADMITTING NOTHING (Ctrl+P
    // and Ctrl+Shift+P are PASTE's chords). PASTE: CTRL+P,
    // PASTE PHASE RESETS, its row carrying the ctrl (Jump to Defining Marker's
    // shape), and
    // IT ADMITS SHIFT (redesign_button_shift_admits): the long press ORs the
    // shift into the row's ctrl and dispatches CTRL+SHIFT+P, PASTE PHASE
    // RESET STATE, through the propagate's own arms with their gates and
    // cards. No lamp, no repeat. THEIR GATES ARE THE CHORDS': both lock
    // allowlists admit the copy alone (architect 2026-11-17; PASTE
    // greys on the lock and under the lamp, COPY on neither), and the `h`
    // view's allowlist names none, so the derived partition hides both
    // there.
    {RedesignButton::IconCopyPhaseResets,
     GuiKeys::P,      false, false, false},                             // bare P
    {RedesignButton::IconPastePhaseResets,
     GuiKeys::P,      true,  false, false},                             // Ctrl+P (+Shift: Ctrl+Shift+P)
    // THE MARKER WALK'S THREE (architect 2026-08-15): PREVIOUS MARKER, NEXT
    // MARKER (the walk) and CENTER, kept together here for the
    // reader though the bottom icon row paints them in two
    // groups (the walk pair behind Down / Up, Center ahead of Left / Right —
    // kTransportStepWalkGroup / kTransportNudgePlayGroup, paint_handler.cpp;
    // the lookup is by id).
    //
    // PREVIOUS MARKER'S ROW CARRIES SHIFT+TAB AS ITS OWN BASE CHORD, Redo's
    // shape: a Shift- or Ctrl-modified chord may have its own dedicated
    // button (architect 2026-09-29, "an artificial constraint; the
    // tablet is the only real development surface now" — this button is
    // Next Marker's Shift form). ITS HOLD IS THE BACKWARD MARCH, Ctrl+Shift+Tab
    // (architect 2026-11-24; redesign_button_shift_admits): the lift's ruled
    // translation adds the ctrl and keeps the row's shift. It
    // does not repeat, as the walk does not: its long press is its march.
    {RedesignButton::TransportWalkPrevious,
     GuiKeys::Tab,    false, true,  false},                             // Shift+Tab (hold: Ctrl+Shift+Tab)
    // THE WALK IS ONE ROW (architect 2026-09-22; Previous Marker its own row
    // above): bare Tab, ITS HOLD THE FORWARD MARCH, Ctrl+Tab (architect
    // 2026-11-24; the lift's ruled translation adds the ctrl). It does NOT
    // repeat: its long press is its march.
    //
    // IT IS LIVE INSIDE THE `h` VIEW and the derived partition says so with
    // nothing hand-listed — history_mode_owns_key claims bare Tab and
    // Shift+Tab as the diff-flag cycle forward and back (and Ctrl+Tab and
    // Ctrl+Shift+Tab, the holds, to consume them as nothing: no march runs
    // in the view, architect 2026-11-24).
    //
    // ITS CAMERA IS THE LANDING OWNER'S (Viewport::land_subject), the same in
    // both audio views, so one row reaches the walk on glass.
    {RedesignButton::TransportWalk,
     GuiKeys::Tab,    false, false, false},                             // bare Tab (hold: Ctrl+Tab)
    // CENTER (bare `c`; the bottom icon row's, architect 2026-09-29): a
    // momentary navigation
    // chord, no repeat. LIVE in the `h` view, `c` being that mode's
    // own vocabulary. IT ADMITS NO MODIFIER (2026-10-14: no modified `c`
    // binds on the main page), so a modified press is refused at the
    // modifier gate and the long press reaches nothing.
    {RedesignButton::IconZoomOriginal,
     GuiKeys::C,      false, false, false},                             // bare c
    // The arrows, in the architect's order (2026-08-14: down, up, left,
    // right), painted in two pairs — Down / Up at the step-and-walk group's
    // head, Left / Right in the nudge-and-play group (paint_handler.cpp). The
    // lookup is by id, so this order is for the reader alone.
    //
    // THEIR MODIFIER COLUMNS STAY FALSE and that is the split these four make
    // visible (2026-08-31): the table's `shift` and
    // `ctrl` columns spell a row's OWN base chord (Redo's Ctrl+Shift+Z, the
    // Undo's Ctrl+Z), while an ADMISSION is the hold's shift the lift moves
    // into the dispatched chord. The bare row here is the one-unit step, and
    // THE ARROWS ADMIT NOTHING (architect 2026-10-30): a press is one step
    // and their hold has no act (NO KEY REPEATS, architect 2026-11-30;
    // ui_key_tap), and Ctrl+Up / Ctrl+Down bind nothing (architect
    // 2026-11-08).
    // LEFT / RIGHT's one step is the active column's unit, a hop on P
    // (2026-09-21), and Ctrl+Left / Ctrl+Right bind nothing (2026-09-23) —
    // the camera their step takes is the hold posture's
    // (AppState::camera_hold).
    // Setting a column here instead would make the modified form the
    // button's ONLY act.
    {RedesignButton::TransportDown,
     GuiKeys::Down,   false, false, false},                             // bare Down
    {RedesignButton::TransportUp,
     GuiKeys::Up,     false, false, false},                             // bare Up
    {RedesignButton::TransportLeft,
     GuiKeys::Left,   false, false, false},                             // bare Left
    {RedesignButton::TransportRight,
     GuiKeys::Right,  false, false, false},                             // bare Right
};

// THE TABLE IS TOTAL OVER THE ROSTER, ENFORCED AT COMPILE TIME (2026-08-06):
// every RedesignButton carries a chord here — the table's length is
// kRedesignButtonCount, and the static_assert below is the check, so no number
// is restated here. It is
// keyed by id and every reader
// matches by id or by published rect, so the row order it is kept in is for
// the reader alone; a button moving BETWEEN ROWS moves no count. The check is not
// bookkeeping — history_mode_disables_button walks this table and DEFAULTS AN UNLISTED BUTTON
// TO LIVE, so a roster entry added without its row here would silently wear a
// live face in the `h` view while its press claimed nothing. This makes that
// drift a build error instead.
static_assert(std::size(kToolbarChords) ==
                  static_cast<std::size_t>(kRedesignButtonCount),
              "kToolbarChords must cover every RedesignButton");

// THE VEIL HAS NO REACH-THROUGH (architect 2026-08-13, "we can drop the
// Save reach through"): no editor on GLASS is exit-less — every editor is
// the chrome's own, its Esc and Enter its way out — so while an editor
// stands, EVERY press on the canvas is consumed, a roster key's included,
// and the roster hovers nothing. THE
// VEIL IS BEHAVIOURAL AND PAINTS NOTHING (architect 2026-08-12): no dim layer
// — the palette is fully opaque and kdenlive's own parent window stays
// undimmed under its dialogs. EVERY
// EDITOR TAKES THE VEIL (2026-10-25), the lane editors with the line editors
// (keyboard_modal_editor_active); the editor's keys' contract is
// modal_editor_key_blocked's, Esc and the editor's own keys, NO HATCH.

// THE WAVEFORM'S HALF SPLIT is waveform_lower_half (render.h, beside the
// wells' rows), its rule there: read once at the live press below and
// stashed on the pending (ScrollDragState::scrub_release), and asked by the
// hover line's triangle (GuiPaintHandler::hover_triangle_x).

// THE PLACEMENT LANES block — THE TOP STRIP'S TWO PLACEMENT LANES, the RULER
// and the MARKER lane, each claimed by the press router's own rect test (a
// point is in the lanes iff it is in either lane's PRESS RECT, BOTH AXES:
// ruler_press_area / marker_lane_press_area, main.cpp — the lane's rows on
// the waveform area's columns, the panel's whole width, architect
// 2026-11-19 — "ground is not a button", architect 2026-11-02). THEY ARE
// OFF THE NAVIGATION SURFACE (architect 2026-09-25: "out of both — we want
// symmetry as much as possible; the
// horizontal zoom ... was designed to unify the motions for zoom on both
// devices"): off a flag, a motionless click or tap there places the playhead
// and the marker lane's empty-stretch double-click creates, and EVERY DRAG
// DOES NOTHING — no pan, no zoom, no sweep — WITH ONE
// EXCEPTION, THE PLAYHEAD'S HEAD (architect 2026-10-09 ~17:40, Cool Edit's
// cursor grabbed by its head): a plain press on the head as painted
// (point_on_playhead_head, below) is the HEAD DRAG, every motion past the
// slop the placement act at the pointer's place (ScrollDragState::head_drag). The
// press's order: a flag first (a cue's triangle or label over the head is
// a flag act, hit_test_flag), then the head, then the lane's placement. The FLAG BOXES
// carve themselves out (the press router's own flag claims), and the TRIM BAR
// is a disjoint row that never answers
// true here (it has its own claim and its own cue). Deliberately NOT the
// flexible gap 1 (under the top icon row, zero on the tablet) — that ground
// is chrome, not surface, and stays inert.

// THE PLAYHEAD'S HEAD AS PAINTED (architect 2026-10-09 ~17:40, the head drag;
// the lanes' one drag, above): the head's box at its exact place — the
// chip's hit extent, cut to the waveform's columns — over its device rows of
// the ruler's, tested half-open with THE POINTER'S REAL PLACE (architect
// 2026-11-15, the no-grid arc), NO INVISIBLE HIT BOX beyond them ("I don't think we should
// get in the habit of making invisible hitboxes"), read from the ruler
// pass's own publication (AppState::playhead_head_hit, paint_ruler_row) as
// every flag rect is (ON SCREEN IS AS PAINTED). Its callers ask the flags
// first, so a cue standing over the head keeps the press. TWO READERS: the
// plain press's ruler claim in on_button_press and in
// handle_history_mode_press (each arming arm_placement_press with the head
// drag).
bool point_on_playhead_head(const AppState& app, double x, double y) {
    return rect_contains(app.playhead_head_hit, x, y);
}

// THE NAVIGATION SURFACE, THE ONE OWNER OF ITS GEOMETRY: THE WHOLE WAVEFORM
// AND NOTHING ELSE — both halves (architect 2026-08-13, THE WAVEFORM'S TWO
// HALVES BECOME ONE), in every view, the `h` history view's surface and the
// live views' being the same rect. The ruler and the marker lane's empty
// stretches are placement surfaces (2026-09-25, the PLACEMENT LANES block
// above). On it a
// motionless click = the half's act; the finger's pan, pinch and hold are the
// touch road's (touch_point_in_pan_zone reads this owner).
//
// The waveform is THE CANVAS'S INTERIOR, waveform_area exactly
// (2026-10-09): the panel's whole width (architect 2026-11-19, edge to
// edge); the well's lines above and below answer nothing. The TRIM
// BAR, the lanes and the flexible gaps are outside it.
//
// LESS THE STEREO DIVIDER'S ROWS (architect 2026-10-16, "chrome is not
// waveform, for any surface"): the divider is drawn at the chrome's scale in
// the flat ground (render.h's stereo divider paragraph), so it is chrome, and its rows answer the pen and the
// finger exactly as the well's lines do: no claim, no pan zone
// (point_on_waveform_divider, render.h, read here for every claim). A gesture
// that began in a well runs on when it crosses them.
//
// AND ONLY WHERE THE WAVEFORM IS PAINTED (2026-10-10, ON SCREEN IS AS
// PAINTED): the extent is the waveform's painted rect,
// waveform_paint_area — waveform_area less the score viewer's box (nothing
// at all while the box stands, modal_box.h). Those rows answer nothing: what lies under a surface is covered. ONE RECT
// FOR
// THE PIXELS AND THE PRESS, rather than a press rect of its
// own beside the paint rect: the press then cannot answer where the waveform
// is not painted, whatever later stands over it. The COORDINATES stay
// waveform_area's (every column conversion reads it, the half split
// included) — this rect is only where the surface ends.
//
// ITS READERS: the press router (its
// `inside_waveform`, the waveform arm at the router's foot, which arms the
// pending click and picks the release act), the `h` view's own press router,
// the hovers' one hit test (plain_lane_press_at) and the barrel's hover line
// (walk_hover_line_on), and the TOUCH PAN ZONE (touch_point_in_pan_zone, the
// one-finger pan surface
// by ruling, which must not drift from the press's — so a finger on the lanes
// resolves to the pointer translation, where a tap places and a drag does
// nothing).
bool point_on_nav_surface(const AppState& app, int x, int y) {
    return rect_contains(waveform_paint_area(app), x, y) &&
           !point_on_waveform_divider(waveform_area(app), y);
}

// THE CLICK FAMILY'S ONE CONVERSION: the active-domain playhead frame UNDER
// THE PEN'S REAL PLACE (architect 2026-11-15, the no-grid arc, ruling B: "B,
// yes, also the exact frame there") — `x` the click's real x on the strip,
// waveform-relative, a parameter of its own so no caller can pair a place
// with a stale one; the displayed frame there is displayed_frame_at_x
// (warp_frame_map_view.h, displayed_x_at's inverse, unrounded) in BOTH
// views, and the playhead's whole frame its nearest (llrint), so the
// playhead's line is painted where the pen stood to that one rounding,
// 0.5 / q px at most, at exact coverage. A PEN AT A WHOLE PIXEL COORDINATE
// stands on that pixel's left edge, the lattice point origin + (m + c)·q:
// wherever that point is a whole frame (every whole step) the answer is the
// column landing's own frame, and otherwise the whole frame nearest it.
// EVERY DROP INHERITS IT: a drop at the playhead authors at the playhead's
// frame and converts no place itself (drop_at_playhead_source_frame,
// warp_frame_map_view.cpp), so a marker dropped where the pen put the
// playhead stands under the pen.
// THE VIEWPORT IS THE ITEM BASIS (architect 2026-09-24, strictly as painted —
// "reality to the face" reads the same for a click as for a drag):
// item_viewport_basis's integer vp_start_frame, its spp and its lattice
// origin, the span the
// displayed items were painted on, so a click converts its place against the
// picture ON SCREEN and never against the live viewport a viewport-dispatched
// worker job in flight at the press (a pan or a zoom gesture, then a quick
// click) has already moved ahead of the pixels. Cold, the basis is the live
// viewport by its own contract. This is
// the whole click-placement family's one conversion — the nav click act
// (place_playhead_at_click_column, run_nav_click_act), the ruler head's drag
// through it, the
// scrub click (scrub_press_at), the empty-lane double-click create and the
// waveform's hover line; ONE ROAD reads it, playhead_landing_at_click_x
// (app_state.h, defined below), which refuses a place off the strip, the
// real x against [0, w), and clamps the answer into the live domain
// (clamp_playhead_to_live_domain).
// The fallback covers degenerate geometry only (no strip width / no zoom), where
// there is no painted grid to land on.
int64_t playhead_frame_at_click_x(const AppState& app, const GuiAudio& audio,
                                  double x) {
    const ItemViewportBasis basis = item_viewport_basis(app, audio);
    if (basis.spp > 0.0)
        return static_cast<int64_t>(std::llrint(displayed_frame_at_x(
            x, static_cast<double>(basis.vp_start_frame), basis.spp,
            basis.lattice_origin)));
    return basis.vp_start_frame;
}

} // namespace

// THE CLICK FAMILY'S ONE ROAD (the declaration, app_state.h): the strip's
// refusal, then playhead_frame_at_click_x's frame clamped into the live
// domain — one function, so the hover line reads the tap's own answer.
std::optional<int64_t> playhead_landing_at_click_x(const AppState& app,
                                                   const GuiAudio& audio,
                                                   double x) {
    const GuiRect area = waveform_area(app);
    if (x < 0 || x >= area.w) return std::nullopt;
    return clamp_playhead_to_live_domain(
        playhead_frame_at_click_x(app, audio, x), app, audio);
}

// THE `h` HISTORY VIEW'S DEAD SET — the roster's ONE mode-scoped disabled-face
// partition, and THE AUTHORITATIVE INVENTORY of it (every other site carries a
// pointer here). The architect's principle, 2026-08-04: while the view stands,
// EVERY BUTTON WHOSE ACT THE VIEW CONSUMES WEARS ITS ROW'S DISABLED FACE and
// ignores the pointer, and the ones that stay lit are exactly the ones that
// still work.
//
// IT IS DERIVED, NOT LISTED. Each roster button IS a chord
// (run_roster_key synthesizes it and calls on_key at the lift),
// so "the view
// consumes this button's act" is exactly "the view's keyboard gate consumes this
// button's chord" — this walks kToolbarChords and asks that gate. So the faces
// cannot drift from the allowlist: admit a chord there and its button lights on
// the next frame with nothing to remember here; every roster button is a
// chord.
//
// THE MODE'S OWN KEYS ARE ASKED FIRST, and that is not a detail: the allowlist
// never sees the mode's own vocabulary — handle_history_mode_key consumes it one
// line above — so asking the allowlist alone would call bare `h` blocked and
// grey out THE VERY BUTTON THAT LEAVES THE VIEW. history_mode_owns_key is that
// line's own predicate, shared rather than re-spelled, and its membership is
// re-derived at its own definition.
//
// THE MODE'S VOCABULARY COVERS ROSTER BUTTONS TOO: bare Home / End (the
// bottom icon row's SKIPS), bare `c` (Center) and bare Tab / Shift+Tab with
// their holds' chords Ctrl+Tab / Ctrl+Shift+Tab (Next Marker and Previous
// Marker; the holds consumed as nothing there, no march running in the
// view, architect 2026-11-24).
// Every one of them is a chord the MODE OWNS, which is exactly what makes
// this walk answer LIVE for its button with nothing hand-listed — the same
// free derivation the walk's two steps, the walk lamp and the Cumulative
// toggle ride.
//
// TWO ENTRIES ARE A FUNCTION OF THE SESSION, not of the chord alone
// (2026-08-05, both of them), which is why this takes the state rather than
// only a button. Every other gate's membership is the CHORD'S ALONE
// (architect 2026-09-01: a state term there made the gate answer the view's
// own save chord with "not available in the history view"), so the
// publish chord (Ctrl+Shift+S) is admitted outright, this walk answers LIVE
// for Save, and the face greys from redesign_button_enabled's own Save arm
// through history_checkpoint_actionable (app_state.h) — the GitHub status
// and the in-flight bit, the act's own predicate. The allowlist admits BARE
// `v` only while a diff flag is selected on a writable tab
// (history_revert_actionable), so this walk answers DEAD for REVERT with an
// empty subject or a locked tab — AN ANSWER THE FACE READS (2026-08-30, the
// truthful-buttons ruling; the companions' arm in redesign_button_enabled,
// app_state.h, and the note below on the revert act say the same where the
// entry is spelled); and bare `'` only while THE ACTIVE WALK CARRIES A
// MEMBER — one term for both walks (2026-08-09: the empty Remote walk is a
// legal standing state) — so the load-in-place button greys over a blank
// lane, which the Remote tab reaches whenever a piece has no eligible
// checkpoint and a live Local tab cannot reach at all. The derivation
// carries all of it for free — this function restates no term of any of
// them. They differ in cadence and that is the honest difference: the
// active walk's count grows as the prefetch streams and the revert subject
// moves with every click.
//
// THE PARTITION THIS PRODUCES (the walk is the authority; re-derive it
// against the roster both ways — no button is hand-answered):
//   LIVE — the top icon row's view pairs, ViewSource/ViewTarget/ViewWarp/
//   ViewPhase (bare 1/2/3/4, the admitted view selectors), and the tab
//   pair, ViewTabA/ViewTabB (bare 5/6, the admitted tab switch, architect
//   2026-11-24); Save (its lift
//   Ctrl+Shift+S in this mode — save_button_publishes — Force Save and
//   Commit, the checkpoint act, wearing the "Force Save and Commit" face, its own arm in
//   redesign_button_enabled greying it on the GitHub status or a checkpoint
//   in flight (history_checkpoint_actionable), greyed rather than
//   relabelled); ZOOM IN AND ZOOM OUT (2026-10-27; `=` / `-` on the
//   allowlist through is_zoom_step_key); ZOOM TO FIT (bare
//   `0` is the allowlist's own zoom admission, Shift+0's frame beside it);
//   the load-in-place opener (bare `'`, which in this mode loads THE VIEWED
//   WALK'S MEMBER in place — the commit's sidecars on the Remote tab, the
//   timeline state on the Local one — a session-dependent entry, dead on a
//   walk with no member); the history button itself (bare `h`, the mode's
//   own key, selected while it stands); THE WALK LAMP (bare `g`, the mode's
//   own vocabulary); THE WALK'S TWO STEPS — older (bare `,`) and newer (bare
//   `.`), the mode's own vocabulary again; THE CUMULATIVE TOGGLE (bare `u`,
//   the same vocabulary); on the bottom icon row THE WALK (bare Tab and
//   Shift+Tab, Next and Previous Marker, the mode's own vocabulary, stepping
//   the DIFF-FLAG cycle forward and back; their holds, Ctrl+Tab and
//   Ctrl+Shift+Tab, claimed by the mode and consumed as nothing, no march
//   running in the view, architect 2026-11-24), THE SKIPS
//   and CENTER (bare
//   Home / End are the mode's absolute jumps, bare `c` its own centring) and
//   the LEFT / RIGHT CHORDS (bare Left / Right, the mode's own playhead step,
//   admitted; the hide predicate leaves them be, but
//   kTransportHistoryStandIns seats Older / Newer in the arrow BUTTONS'
//   places in this view, the painted pair there); and THE REVERT ACT (bare
//   `v`) — the SECOND session-dependent entry, DEAD with an empty subject or
//   a locked tab and LIVE the moment a click selects a diff flag: the
//   chord's refusal on an empty subject and the button's grey are one
//   decision, this walk's (the truthful-buttons ruling, "Any time a button
//   would be a no-op, grey it"). The walk lamp, the two steps, Cumulative
//   and Revert are the roster's RESTING-DISABLED family: their own arm in
//   redesign_button_enabled answers the RESTING face this partition cannot
//   reach and the walk's two WALLS for Older / Newer (which this partition
//   cannot see either, both chords being the mode's own vocabulary). Ctrl+O
//   and Ctrl+Alt+O stay admitted.
//   DEAD — Undo (Ctrl+Z) and Redo (Ctrl+Shift+Z); RENDER (Ctrl+Alt+R, off
//   the allowlist with its shifted twin — so the button wears its ordinary
//   Render face over this partition's dead one, and the walk says so with
//   nothing hand-listed); the BPM opener (Ctrl+B), iteration mode (bare
//   `i`), listen (bare `l`); OPEN TEXT EDITOR (bare Return); COPY PHASE
//   RESETS (bare P) and PASTE (Ctrl+P and
//   Ctrl+Shift+P, the paste and the state paste — none of the three chords
//   on the view's allowlist, so the walk hides them there); the FOUR MARKER
//   VERBS (bare `s`, Delete, Ctrl+D, Ctrl+N — authoring, consumed like the
//   rest: this walk asks about a chord, never about a row) — ADD TO
//   SELECTION, the verb group's seventh, is NOT here: bare `k` is on the
//   view's allowlist (2026-09-17), the lamp producing the view's own
//   multi-selection, so it answers LIVE; and the top icon row's SETTINGS
//   BUTTON (bare `;`, off the mode's allowlist).
//
// TWO THINGS IT DELIBERATELY DOES NOT SAY. (1) The base chord decides the
// face, and nothing is left for it to arbitrate: Render is dead on both
// shapes, and Save's shifted press (admitted, architect 2026-11-24) is the
// very publish chord its plain lift spells in the view, so its two shapes are
// one answer here (the walk asks Save's chord with the shift set,
// save_button_publishes below). (2) A
// button the READ-ONLY tab bit refuses is not this function's business: that
// refusal is the lock's, and it applies inside the view exactly as outside it.
// THE LOCK GREYS ITS OWN SET (2026-08-15; redesign_button_enabled's
// read-only arm — the architect's second MODE statement, which owns that
// membership; no count is restated here), so the two greys can
// land on the same button and simply agree; but they are still two facts
// with two owners, and neither reaches into the other. Only the VIEW's own
// consumption greys anything HERE.
//
// A DEAD ANSWER IS PAINTED GREY WHERE IT IS A STATE, AND NOT PAINTED WHERE
// IT IS THE CHORD'S (architect 2026-10-07): a button this walk answers
// DEAD in EVERY session — its chord never admitted in the view — is absent
// from both icon rows while the view stands (history_mode_hides_button,
// below, the same walk asked about every state), and a button it answers
// dead only for THIS session (Revert, Load in Place — the two conditional
// admissions) wears the grey face. ONE SWAP STANDS beside it (architect
// 2026-10-05): in the `h` view the history companions stand in the top icon
// row's slots of the two groups THIS WALK answers DEAD whole — Revert and
// Load in Place in Undo's (Undo, Redo and Render), Cumulative and the walk
// lamp in the iteration group's (BPM, Grid, Flatten) — and outside it
// they do not stand (kIconRowHistoryStandIns, which
// names this walk as the membership's derivation). A change here that
// answers one of those six LIVE in the view is a change to that table
// too.
// THE BOTTOM ICON ROW HAS ITS OWN (architect 2026-10-11): in the view Older
// / Newer stand in the Left / Right arrows' seats (kTransportHistoryStandIns) — a seat ruling, not this walk's: the arrows' chords
// stay live in the view, only their buttons stand down there.
//
// THE ONE CHORD WALK BOTH `h` ANSWERS TAKE (architect 2026-10-07): the grey
// (history_mode_disables_button) asks the allowlist about THIS session, the
// hide (history_mode_hides_button, below) about EVERY session
// (history_mode_key_blocked_in_every_state, input_key_dispatch.cpp, the
// allowlist's same body); the mode's own vocabulary answers LIVE for both.
// THE `h` VIEW'S SAVE BUTTON SPELLS THE PUBLISH CHORD (architect 2026-10-10:
// "in history view the hotkey for save then becomes ctrl s and save and
// commit becomes ctrl shift s. however the icons in history remain the
// same"): while the view stands its lift is Ctrl+Shift+S (is_publish_key,
// gui_input.h) — Force Save and Commit, the pull or the check — and
// Ctrl+S, its table chord, is the plain save there, with no button of its
// own. Outside the view the tap is that plain save and the LONG PRESS spells
// the publish chord, Save and Commit (architect 2026-11-24: SAVE admits
// shift, redesign_button_shift_admits; the two acts at run_publish_chord's
// head), so in the view the tap and the hold run one act. Asked by the lift's
// chord build (run_roster_key) and by the `h` chord walk below,
// so the face and the press read one chord.
static bool save_button_publishes(RedesignButton id, bool history_view) {
    return id == RedesignButton::Save && history_view;
}

static bool history_mode_refuses_button_chord(const AppState* state,
                                              RedesignButton b) {
    for (const ToolbarChord& tc : kToolbarChords) {
        if (tc.id != b) continue;
        GuiInputState chord{};
        chord.ctrl  = tc.ctrl;
        chord.shift = tc.shift;
        chord.alt   = tc.alt;
        // Both readers ask only while the view stands (the grey from
        // redesign_button_enabled's `h` term, the hide on its own mode term).
        if (save_button_publishes(tc.id, /*history_view=*/true))
            chord.shift = true;
        if (history_mode_owns_key(tc.key, chord)) return false;
        return state != nullptr
                   ? history_mode_key_blocked(tc.key, chord, *state)
                   : history_mode_key_blocked_in_every_state(tc.key, chord);
    }
    // Not in the table: nothing to consume. Unreachable (the table is the
    // whole roster, its static_assert) and stated rather
    // than asserted, so a future button defaults to LIVE — the face it already
    // had — instead of greying on a chord nobody has written yet.
    return false;
}

bool history_mode_disables_button(const AppState& app, RedesignButton b) {
    return history_mode_refuses_button_chord(&app, b);
}

bool history_view_hides_button(RedesignButton b) {
    return history_mode_refuses_button_chord(nullptr, b);
}

// NO MODE COLLAPSES THE ROSTER (architect 2026-08-14, "no more
// hiding/showing icons in top icon row"): what a mode refuses GREYS, through
// `history_mode_disables_button` above and the enabled predicate that reads
// it — save in the `h` view, where a button refused in every session is not
// painted (2026-10-07; history_mode_hides_button, above: one chord walk).
// `redesign_button_opens_icon_group` is the painter's divider owner.

// THE MARKER LANE OWNS THE PLAYHEAD (architect 2026-07-28) — the rule this
// helper serves, stated ONCE here; the other landing sites carry only their own
// class plus a pointer back to this comment. With a non-empty selection the bare
// horizontal arrows move the FOCUSED MARKER rather than the playhead column (the
// lane model, GuiInputHandler::playhead_in_marker_lane), so:
//   * any route that changes WHICH marker is focused while the lane is active
//     LANDS the playhead on the new focus — otherwise the arrows would move a
//     marker while playhead_cursor_sample rested somewhere else entirely, and
//     Space would play from that stale spot;
//   * any route that LEAVES the lane (empties the selection) leaves the playhead
//     exactly where it is — Home/End clear rather than land for precisely that
//     reason.
// THE CURSOR PLAYHEAD IS ALWAYS PAINTED (architect 2026-07-30), which is what
// makes the rule legible rather than merely correct: the land is VISIBLE, so a
// nudge shows the cursor riding the marker it moves.
// A LAND IS ALWAYS ON THE FOCUS (architect 2026-07-28, closing the rule): both
// ctrl-toggle arms land on whichever marker the toggle leaves focused. So
// there is no such thing as a focus set whose land went somewhere
// else: the "towed" category is empty, and the nudge/drag follow tows nothing.
// The landing sites are enumerated below (they are this function's callers, plus
// the image-moving gestures that re-land through move_playhead_to at their own
// commits: the two position nudges, and both arms of the Up/Down cent step in
// their target-view re-warp tails).
//
// THE LAND IS A MOVEMENT OWNER: it ENDS THE A/B AUDITION, and that is the
// land's own act rather than every caller's. The act ends when the playhead's
// position in the music changes — so the two functions that change it are the
// two that end it, this one and Viewport::move_playhead_to (the rule and its
// exemptions at Viewport::move_playhead_to's definition, viewport.cpp; the
// RESEAT entry points serve the callers whose write is not a movement). What is
// worth stating at the land is only this: the end sits ABOVE the write, so it
// is unconditional even where the seat early-returns.
//
// LANDS the playhead exactly onto marker `hit` (active column's store), with
// NO viewport move — the sole difference from Tab (which recenters) and `c`
// (which re-zooms and recenters), so the view holds perfectly still while the
// playhead seats. THE CALLER INVENTORY, THE ONE AUTHORITATIVE ENUMERATION
// (other sites state their own class and point here; do not copy this list,
// re-derive it by grep):
//   * THE POINTER CLICKS — the plain marker click (run_marker_plain_select)
//     and the ctrl TOGGLE click (run_marker_click_act's toggle arm), both
//     acting AT THE PRESS (2026-08-17). Each lands on the FOCUS its own arm
//     just set: the clicked marker, the toggled-in marker, or the focus
//     repaired after a toggle-out (an empty post-toggle selection lands
//     nothing). THE ADD SEL SWEEP joins them (architect 2026-11-10,
//     commit_region_sweep): at its lift it lands on the focus its last swept
//     member took, behind the click's own stop — a sweep that added no member
//     lands and stops nothing. Horizontal movement is a focus act (the
//     doctrine at the head of position_nudge.h), so no group drag lands;
//   * THE FOCUS JUMPS, which land and then recenter: the Tab / `c` family
//     (jump_playhead_to_focused_marker, input_handler.cpp) and the
//     value-source jump (jump_to_value_source, input_key_dispatch.cpp);
//   * THE KEYBOARD FOCUS-COLLAPSE COMMANDS, which collapse a 2+ selection to its
//     focus and land there — BOTH POSITION NUDGES through their shared prologue
//     (position_nudge.cpp). Bare Esc lands nothing: it does nothing at all
//     outside the editors, the prompts, the drag swallow and the render
//     cancel;
//   * EVERY MARKER-LANE EDITOR OPEN — flag_editor.cpp's enter_text_edit and
//     enter_iter_bound_edit — and the BPM form's open, which focuses its
//     span's owner (handle_mode_keys, input_key_dispatch.cpp);
//   * THE RESTORES, which hand the lane a focus it did not have: BOTH undo/redo
//     marker arms (undo.cpp's visual tail — the singleton lands on its touched
//     marker, the group on its focus, which IS the earliest touched member,
//     through land_and_frame_active_markers, input_handler.cpp) and the
//     propagate pastes' CHANGED-SET arm, on the FIRST reset the paste created
//     or flipped, through the same body (phase_reset_propagate.cpp,
//     architect 2026-11-17 — its empty arm lands nothing).
// NOT CALLERS: THE S<->T FLIP and THE COINCIDENCE AUTO-SELECT take the
// RESEAT (reseat_playhead_on_marker, below: a translation and a provable
// no-op, neither a movement); the `p` swap, the `h` history view's exit and
// the tab switch land nothing (the swap empties the selection; the exit
// restores no navigation state; the tab switch restores its tab's stored
// cursor VERBATIM,
// its only land the auto-select's); the MAP CHANGERS (the settings
// engine-commit, the settings-only 'S' undo/redo arm) CLEAR THE SELECTION at
// their own tails, and the map-change re-land lives entirely off this entry
// point — its membership is the caller list at Viewport::reseat_playhead_to
// (viewport.cpp): a re-land onto a marker whose IMAGE moved is a
// translation, not a movement, so it must not end an A/B audition (the
// undo/redo restore through its no-scroll twin,
// Viewport::translate_playhead_to).
// The two-step placement
// basis the Tab family lands with (source_frame_to_active_domain then
// clamp_playhead_to_live_domain), against the active column's store, so the
// placement is exactly coincident for a subsequent nudge/drag ride. Direct
// cursor write mirroring jump_playhead_to_focused_marker's non-recenter part —
// NOT move_playhead_to, whose keep-visible edge-align could scroll for a
// half-offscreen flag, and the ruling is NO viewport write of any kind (the
// playhead may rest at a slightly offscreen column when the clicked flag hung
// half off the edge — accepted). Read-only allowed (selection + playhead are
// navigation). Some callers stop playback first (the marker click owns that
// stop at its one act site, Tab-family symmetry; the restores; every
// editor's open, stop_playback_for_modal_open); a land DURING playback is
// safe because the
// land is a direct RESTING-cursor write and a live scanner is untouched by
// cursor writes (move_playhead_to's scanner-inactive
// convention). External linkage (declared in input_handler.h) so undo.cpp and
// the ops/views TUs can reach it.
// THE STORE LOOKUP IS ALL THIS FUNCTION ADDS to the one below it. Resolving the
// index to an authored frame is the marker-shaped half; the two-step placement
// basis and the damage are the frame-shaped half, hoisted into
// seat_playhead_on_source_frame, whose domain-shaped tail
// (seat_playhead_on_domain_frame) is the write a caller holding a DISPLAYED
// frame that belongs to NO store entry — the `h` history mode's diff flags,
// whose removed lines exist in no store at all — seats through instead of a
// second copy of
// it, and so the land / reseat pair cannot drift either. Everything the list above says about WHEN a land happens and what
// it must not touch governs both halves alike.
// The shared write, defined below the two entry points that share it.
static void seat_playhead_on_source_frame(AppState& app, const GuiAudio& audio,
                                          Viewport& viewport, int64_t src_frame);
static void seat_playhead_on_domain_frame(AppState& app, const GuiAudio& audio,
                                          Viewport& viewport,
                                          int64_t domain_frame);

void land_playhead_on_marker(AppState& app, const GuiAudio& audio,
                             Viewport& viewport, int hit) {
    // THE A/B AUDITION ENDS ON THIS MOVEMENT — a land is the marker-shaped
    // spelling of "the playhead's position in the music changes", and the
    // act's premise is a resting cursor that cannot move under it. Here in
    // the entry point rather than in the shared seat below, because
    // reseat_playhead_on_marker shares that seat and its land is a
    // TRANSLATION or a provable no-op, neither of which is a movement. It sits
    // ABOVE the store lookup and the frame half's idempotence return, so a
    // land that seats nothing still ends the act. A class statement: the
    // complete clearing-owner inventory is at GuiAuditionSequence
    // (app_state.h).
    clear_audition_sequence(app);
    // AND THE HOLD POSTURE GOES OUT WHEN THE LAND MOVES THE PLAYHEAD
    // (architect 2026-09-26): one of its three movement-owner clears (the rule
    // and its three exemptions — the nudge's, the undo/redo restore's and the
    // drop's — are at AppState::camera_hold). Unlike the audition's end it is gated on the
    // seat's own outcome, read after the frame half's clamp and idempotence
    // return: a land onto the sample the cursor already holds (an editor
    // opening on the marker under the playhead — Enter, the flag
    // double-click, a bound cell, `m`) leaves the column the centring asked
    // for where it stood, so the hold stands.
    const int64_t sample_before = app.playhead_cursor_sample;
    reseat_playhead_on_marker(app, audio, viewport, hit);
    if (app.playhead_cursor_sample != sample_before) app.camera_hold = false;
}

// THE MARKER RESEAT — the same store lookup and the same write with NO
// audition end, for
// the callers whose land is not a movement (2026-08-19). RE-DERIVED BY GREP —
// two:
//   * THE S/T AUDIO-VIEW FLIP's re-express of a surviving focus
//     (switch_active_audio_view_to, input_handler.cpp). A TRANSLATION IS NOT
//     A MOVEMENT: the flip maps the same musical instant into the other domain
//     and this call is the accurate spelling of that map for a focused marker,
//     the generic double round trip being the inaccurate one. The user has not
//     turned to other work; the work has changed domain.
//   * THE COINCIDENCE AUTO-SELECT (auto_select_marker_at_playhead, below), whose
//     land is a PROVABLE NO-OP — its selection predicate IS the frame half's
//     equality test — so there is no movement to answer for. Its callers are the
//     tab and column entries, which are restores and switches, not
//     movements.
// Named rather than spelled as a flag on the land: a parameter meaning "skip the
// rule this time" is the hand-listed inventory in disguise.
void reseat_playhead_on_marker(AppState& app, const GuiAudio& audio,
                               Viewport& viewport, int hit) {
    // Both columns through the one store selector pair (active_marker_count
    // / active_marker_time_frame, app_state.h).
    if (hit < 0 || hit >= active_marker_count(app)) return;
    seat_playhead_on_source_frame(app, audio, viewport,
                                  active_marker_time_frame(app, hit));
}

// The frame-shaped half, above — the MOVEMENT owner's frame form: the
// audition's end, then the seat. Every caller of this one is a command whose
// subject is the playhead (the `h` mode's Tab cycle, its `c`, its two
// diff-flag click bodies and the ADD SEL sweep's lift, commit_region_sweep),
// so none of them wants the reseat. IT TAKES A
// DISPLAYED-DOMAIN FRAME (2026-10-11): its callers land a diff flag's cue
// where it is painted, its frame mapped into the displayed domain once by the
// one owner (history_diff_flag_landing_domain_frame, app_state.h).
void land_playhead_on_domain_frame(AppState& app, const GuiAudio& audio,
                                   Viewport& viewport, int64_t domain_frame) {
    // The A/B audition's end, this entry point's half of it — the argument is
    // at the marker form above, the inventory at GuiAuditionSequence. The
    // hold posture's clear too, but only when the seat moves the cursor
    // (AppState::camera_hold).
    clear_audition_sequence(app);
    const int64_t sample_before = app.playhead_cursor_sample;
    seat_playhead_on_domain_frame(app, audio, viewport, domain_frame);
    if (app.playhead_cursor_sample != sample_before) app.camera_hold = false;
}

// The write itself, shared by the marker entry points above: the forward map,
// then the domain tail below, whose two decisions follow.
static void seat_playhead_on_source_frame(AppState& app, const GuiAudio& audio,
                                          Viewport& viewport,
                                          int64_t src_frame) {
    seat_playhead_on_domain_frame(
        app, audio, viewport,
        source_frame_to_active_domain(app, audio, src_frame));
}

// The domain-shaped tail of the seat: the clamp, the idempotence return and
// the damage, shared by the source form above and the domain land.
static void seat_playhead_on_domain_frame(AppState& app, const GuiAudio& audio,
                                          Viewport& viewport,
                                          int64_t domain_frame) {
    const int64_t sample =
        clamp_playhead_to_live_domain(domain_frame, app, audio);
    // IDEMPOTENCE ONLY, carrying no semantics: a land onto the sample the
    // playhead already holds writes the same value and moves no pixel, so
    // there is nothing to damage. It decides nothing about the audition — its
    // end is the LAND's, one level up, and runs above this return either way.
    // The hold's clear is the land's too, one level up, and reads this
    // return's outcome: a land that returns here keeps camera_hold.
    // Compared AFTER the clamp, because the clamp is what decides where the land
    // actually seats.
    if (sample == app.playhead_cursor_sample) return;
    app.playhead_cursor_sample = sample;
    // FULL WAVEFORM-AREA DAMAGE (architect 2026-07-30, replacing the narrow
    // old/new column pair computed on the LIVE viewport): the cursor's
    // pixels are PLATE-registered, and this free helper takes no
    // GuiPaintHandler, so it widens rather than adding one — a land is a
    // discrete command and a full-area invalidate cannot ride the wrong
    // epoch. Rule and per-site shape table at playhead_pixel_x
    // (app_state.h).
    viewport.invalidate_waveform_area();
}

// COINCIDENCE AUTO-SELECT (architect 2026-07-29, the entry half of THE SELECTION
// IS NEVER PARKED). Nothing stashes a selection, so a route that ENTERS
// a column or a tab re-acquires one from the PLAYHEAD: scan the active column's
// store and single-select the marker the playhead is already sitting exactly on.
// The payoff is the lane model — with that marker selected, its stem (every
// selected marker's, enabled or disabled, 2026-11-11) and the
// cursor standing on it say the same thing, which is precisely the
// state the entry's stored cursor
// describes — and the price is nothing, because a selection recovered this way is
// derived from live data instead of remembered from a store that has since moved.
//
// THE TEST IS THE LAND'S OWN FORMULA, EXACTLY: clamp_playhead_to_live_domain(
// source_frame_to_active_domain(time_frame)) == app.playhead_cursor_sample,
// reusing land_playhead_on_marker's two helpers rather than re-deriving the
// mapping (a second spelling of the same conversion would drift). It is an EXACT
// int64 compare with no tolerance: the auto-select must fire only where a land
// would leave the playhead unmoved, and the whole point of the two-step basis is
// that a landed playhead is bit-exactly a marker's image. So this reads "is the
// playhead standing on a marker", not "is it near one" — a cursor one frame away
// selects nothing, which is right, since selecting it would move nothing while
// silently arming the marker lane.
// FIRST-IN-STORE WINS on a tie: markers may coincide exactly (legal in both
// stores) and in target view distinct source frames can share one target image
// under a compressing segment, so the scan is ordered and stops at the first
// match — an arbitrary but total rule, and the stores are time-ordered, so
// "first" is the earliest-authored of the coincident group.
// THE LAND AFTERWARD IS THE ORDINARY ADJACENCY, and it is a provable no-op here:
// the predicate that selected the marker is the land's own equality test, so the
// land early-returns on `sample == app.playhead_cursor_sample` and writes nothing.
// It stays because the marker lane owns the playhead — a route that hands the lane
// a focus pays the land, and this route paying it in the degenerate case is what
// keeps the rule exceptionless.
// NO MOVEMENT, AND THAT IS A RULING RATHER THAN AN OBSERVATION (2026-08-19):
// the callers are ENTRIES — the A/B tab switch, the `p` column swap, the
// loads — and an entry is a restore or a switch, neither of which moves the
// playhead in the music. So this route reseats rather than lands.
// THE SCAN IS SELECT-FIRST, AND IT STAYS THAT WAY (architect 2026-09-02): it
// walks the store in ORDER and takes the first
// marker on the frame, with no disabled term — so where a stack shares one
// frame it can land the focus on a member the marker WALK would skip (that
// walk skips disabled) and on the BOTTOM of a stack whose top a click would
// grab (hit_test_flag walks backwards). Neither is a defect to fix: a
// coincident stack is a state you delete down until it is not coincident, and
// any other behaviour there is adversarial and unsupported, so the scan
// takes no enabled-member preference.
// Read-only allowed (selection and playhead are navigation). Bounds-safe by
// construction — the index comes from the scan itself.
void auto_select_marker_at_playhead(AppState& app, const GuiAudio& audio,
                                    Selection& selection, Viewport& viewport) {
    // THE SCAN IS ONE BODY, coincident_marker_at (app_state.h), both columns
    // through the one store selector pair (active_marker_count /
    // active_marker_time_frame): the marches' gate reads the focus this
    // writer will seat on a tab's entry through the same body
    // (marker_walk_landing_on_entry, architect 2026-11-24).
    const int hit = coincident_marker_at(app, audio, app.playhead_cursor_sample);
    if (hit < 0) return;
    selection.set_single_selection(hit);
    // THROUGH THE RESEAT, NOT THE LAND (2026-08-19): the land ENDS AN A/B
    // AUDITION and this route must not, its callers being the tab and column
    // ENTRIES — restores and switches, not movements (the audition's own two
    // tab switches among them). The exemption is free of judgement here: this
    // land is a PROVABLE NO-OP (the predicate that selected the marker IS the
    // write's own equality test), so there is no movement for the rule to
    // answer. The rule is at Viewport::move_playhead_to (viewport.cpp), the
    // reseat's two callers at reseat_playhead_on_marker (input_pointer.cpp).
    reseat_playhead_on_marker(app, audio, viewport, hit);
}

// One scrub ACT: THE SCRUB ALWAYS PLAYS (architect 2026-09-21). EVERY scrub
// click launches
// from the clicked frame: a click over a LIVE session first ends it through
// the one stop body and then launches at the click IN THE SAME ACT, so the
// click never merely stops. Each launch re-captures its end_sample there — so
// a scrub after a mid-session trim edit auditions the NEW window instead of
// riding a stale capture — and plays ONCE to that end; no GUI launch loops
// (the two sanctioned exceptions are the render player's Repeat One and the
// car's loop of the trim, neither a road from here).
// WHAT THE STOP ENDS, stated here because the click always goes on to
// launch:
//   * THE A/B AUDITION (Shift+Space) is one transport session, and the stop
//     body clears it ahead of its own guard (GuiAuditionSequence's inventory,
//     app_state.h), so a scrub over the act — mid-play or in a rest — ends
//     it and plays once from the click; the launch entry's own user-launch
//     clear would end it too.
//   * THE CAR'S LOOP OF THE TRIM (car_toggle_playback) is a property of its
//     launch and any GUI stop ends it: a scrub over a running car loop stops
//     the loop and plays ONCE from the click (launch_playback_from passes
//     kPlaybackNoLoop). The console's own buttons and bodies are untouched
//     (GuiCarTransport); its comparator simply publishes the new session.
//   * FOLLOW: the scrub's launch pages while the lamp is lit, as every
//     project launch does, and starts unsuspended (the launch body's clear,
//     AppState::follow_suspended); the lamp itself is untouched.
//   * COST: the stop's quiescence fence is paid on EVERY click over a
//     live session (at most one per click; a stopped session pays none).
// The stop body is called unconditionally: it is a no-op on a stopped
// session past its audition clear, which the launch entry makes anyway.
// No exact-same-frame skip: every click relaunches, so there
// is no in-place audition to preserve, and a stopped scanner's fields are
// stale by contract (no non-playing validity window exists). A refused launch
// (out-of-window frame; target update in flight; a dead device) ends the
// click STOPPED — a live session it interrupted is not revived — the launch
// body's own sentence answering the dead device under it (this scrub is the
// one launch road with no outer gate of its own), and a later click at a
// launchable frame launches. The target gate below is silent, by the rule
// stated at that gate.
void GuiInputHandler::scrub_act_at(int64_t frame) {
    // A GUI TRANSPORT PRESS, counted FIRST, ahead of every ending of this act
    // — the launch, the is_updating refusal below, a launch the device
    // refuses (the count's writers and its one reader at
    // AppState::gui_transport_press_count).
    ++app.gui_transport_press_count;
    // The stop half, through the standing stop machinery — side-effect-clean
    // here (the scrub never moved the cursor) and the owner of the scanner's
    // visible-identity teardown. It runs FIRST so scrub_launch_at's defensive
    // live-session guard always finds the session stopped.
    playback_lifecycle.stop_playback_if_playing();
    // Outer is_updating gate, mirroring the two Space handlers: a NEW launch
    // while a target update is in flight would audition the stale target
    // buffer, which Space refuses — so the scrub launch refuses it too,
    // silently (2026-09-04). The status bar already carries the
    // preview render's own `Updating...` for as long as that render runs,
    // which is the rule stated in notifications.h's silent list as the second
    // member of the one-dimensional class — a bound key's refusal is silent
    // when the status bar's process line already names the reason. (The greyed
    // Play
    // button is the other half of the answer here too: its face reads
    // preview_ready, which folds is_updating in (target_render.h), so the face
    // and this gate cannot disagree.) The click is still consumed, and
    // chord_is_bound still lists Space, so nothing about this
    // silence says the road is unbound. It is asked AFTER the stop above
    // (architect 2026-09-21), so a click over a live session while the
    // preview updates ends STOPPED, as every refused launch below does.
    if (app.active_audio_view == 'T' && target_render.is_updating()) {
        return;
    }
    playback_lifecycle.scrub_launch_at(frame);
}

// The scanner scrub body. ONE CALLER: the DEFERRED CLICK ACT's scrub arm
// (run_nav_click_act), reached by a motionless release of a plain LOWER-HALF
// waveform press — at the release because the two halves are one surface
// (architect 2026-08-13: "we do everything on lift the finger or on mouse
// up, but the playhead scrub, we do right on mouse down. We should remove
// that"); the act is one act per click. The caller owns only its own gate — the
// half, read at the press and stashed on the pending — and everything below is
// shared. See the declaration for the full contract. ONE-SHOT per click
// (architect 2026-07-23, the Ableton model): derive the clicked place's frame
// and run one scrub act — the press arms only the pending click, a held press
// does nothing further, and CROSSING the threshold cancels the act outright by
// making the gesture a pan (each click pays scrub_act_at's stop quiescence
// fence AT MOST once — a stopped session's launch pays none — so there is
// no per-column fence cadence). The press claims
// nothing and stops nothing, and no key arrives while the pending stands
// (on_key's drag-modal statement), so the act sees the session as it stands at the
// release; since the scrub always plays (architect 2026-09-21) that reading
// decides only whether the act pays the stop's fence, never whether it
// launches.
void GuiInputHandler::scrub_press_at(double click_rel_x) {
    // Gutter / invalid column: no launch position exists, silent no-op.
    // The clicked column converts on the PAINTED viewport, the item basis
    // (playhead_frame_at_click_x; architect 2026-09-24, strictly as
    // painted), so the scrub launches at the frame the pixels under the
    // pointer showed; cold, the live viewport by the basis's own contract —
    // both the click family's one road (playhead_landing_at_click_x).
    const std::optional<int64_t> frame =
        playhead_landing_at_click_x(app, audio, click_rel_x);
    if (!frame) return;
    scrub_act_at(*frame);
}

// THE WAVEFORM'S COLUMN BOUNDS — the ONE clamp the zoom pivot's held column
// goes through, at its seat (apply_touch_nav_update) and at its two re-seats
// (rebind_zoom_pivot_into_waveform), and the same bounds
// render_strip_anchor_stem draws the stem inside.
static double clamp_col_into_waveform(const GuiRect& wf_area, double col) {
    const double col_max =
        wf_area.w > 0 ? static_cast<double>(wf_area.w) - 1.0 : 0.0;
    if (col < 0.0)     col = 0.0;
    if (col > col_max) col = col_max;
    return col;
}

// THE ZOOM'S SEAT CONVERSION (the declaration, app_state.h): the place
// clamped into the waveform's columns, the song position under it on the
// live viewport — one function, so the hover line with the barrel held reads
// the seat's own answer.
ZoomAnchorSeat zoom_anchor_seat_at(const AppState& app, const GuiAudio& audio,
                                   double x) {
    const GuiRect wf_area = waveform_area(app);
    const double  spp     = painter_samples_per_pixel(app, audio, wf_area);
    const double  vp      = static_cast<double>(app.viewport_start_sample);
    ZoomAnchorSeat seat;
    seat.col    = clamp_col_into_waveform(wf_area, x);
    seat.sample = vp + seat.col * spp;
    return seat;
}

// THE ONE-FINGER ZOOM'S LEVEL RULE — read by apply_touch_nav_update's ctrl
// arm (the S Pen's button, 2026-09-25: "port the fork, reuse the applier, no
// second zoom rule"). dx zooms plain linear off the LIVE level, RIGHT zooming
// in (`zoom_level - dx/rate` — the sign's derivation from the pinch is at
// ScrollDragState's head, app_state.h), pre-clamped
// into the chokepoint's own [effective floor, effective ceiling] window exactly as
// every apply_strip_drag_zoom caller pre-clamps. The divisor is the RESOLVED
// rate — device px per level at the live scale — and never the authored
// constant; why the rate scales is at nav_zoom_px_per_level(), app_state.h.
double GuiInputHandler::nav_drag_zoom_level(double dx) const {
    const GuiRect wf_area = waveform_area(app);
    const int64_t total = live_total_frames(app, audio);
    double new_level = app.zoom_level - dx / nav_zoom_px_per_level();
    const int64_t column = audio.working_column();
    const double min_l = effective_min_zoom_level(column);
    const double max_l = effective_max_zoom_level(wf_area.w, total, column);
    if (new_level < min_l) new_level = min_l;
    if (new_level > max_l) new_level = max_l;
    return new_level;
}

// THE ZOOM PIVOT'S RE-SEAT: its column under the LIVE viewport, with the
// Ableton EDGE TRICK — one owner, read by the pinch and the one-finger touch
// zoom (apply_touch_nav_update) at their two RE-SEATS alone, never every
// frame: (A) after a placement the walls refused and (B) before a placement
// under a camera another writer moved (architect 2026-10-31; the seat holds
// the column with the frame, contract at TouchNavZoomState). The caller
// STORES the column it returns as the held one. A zoom never moves the
// viewport itself, so the resting `viewport_start_sample` IS the viewport
// the column is read against and there is no local `vp` to clamp first.
// Clamping the column into [0, W-1] and REBINDING the anchor to that edge
// pixel's frame is what keeps the focus on screen once a wall has pushed it
// past an edge.
// WHAT THE REVERSIBILITY PROPERTY IS, stated exactly: THE ANCHORED FRAME IS
// INVARIANT FOR THE PHASE, so zooming out and back in by the same travel
// pivots about the SAME song position both ways and the gesture reverses into
// the section it came from. AWAY FROM THE WALLS that is the strict identity
// BY CONSTRUCTION — the frame and its column are both held, so the return
// event places the same frame at the same column and reproduces the earlier
// viewport. AT A SATURATED WALL the viewport cannot
// come back the same way (while `vp` is pinned the view is determined by the
// level alone), and what survives is the FOCUS: the stem's column slides
// left/right with the content and the frame under it never changes. Holding
// the COLUMN at the wall instead would let the song walk out from under it,
// so the way back would zoom into a later section entirely
// (TouchNavZoomState, app_state.h). WHERE
// THE PROPERTY STOPS: the edge REBIND, the one lasting mutation here — once
// the anchored frame has been pushed off the visible span the anchor becomes
// the edge pixel's content, and the return trip pivots about that instead.
// A KNOWN LIMIT, ACCEPTED (architect 2026-11-06): the column held after a wall
// re-seat is fractional
// (A / q, e.g. 100.5), and reversing the zoom, the camera's whole-frame
// rounding moves the anchor frame's projection by a fraction of a px, so
// the painted anchor stem (strip_anchor_stem_x, warp_frame_map_view.h,
// which reprojects the frame to its exact place each paint; architect
// 2026-11-14) may alternate by that fraction, never by a whole
// device px: it stands on no rounded column. A held raster tie choice or a
// subframe camera phase would remove it and is NOT TAKEN: it needs a pan
// or zoom all the way out against a wall and back in.
// Returns the pivot's (clamped) column; the caller guards a live waveform
// and a positive spp.
double GuiInputHandler::rebind_zoom_pivot_into_waveform(
        double& anchor_sample) const {
    const GuiRect wf_area = waveform_area(app);
    const double  spp     = painter_samples_per_pixel(app, audio, wf_area);
    const double  vp      = static_cast<double>(app.viewport_start_sample);
    double anchor_col = (anchor_sample - vp) / spp;
    const double clamped_col = clamp_col_into_waveform(wf_area, anchor_col);
    if (clamped_col != anchor_col) {
        anchor_sample = vp + clamped_col * spp;
        anchor_col    = clamped_col;
    }
    return anchor_col;
}


// THE TOUCH NAVIGATION BODY — two-finger frames and the phone model's
// single-finger frames land here alike; contract, the ONE FINGER PANS,
// TWO FINGERS ZOOM ruling (and the one-finger zoom under ctrl), delivery-shape
// justification and refusal rationale at the declaration (input_handler.h).
// One delivered frame = at most one placement through the strip-drag family's
// own application chokepoint.
void GuiInputHandler::apply_touch_nav_update(const GuiTouchNavFrame& f) {
    // THE A/B AUDITION IS HANDS-OFF (architect 2026-10-28; the rule at
    // end_audition_for_press's declaration): the pan and the pinch deliver no
    // button press, so their frames are a press entry of their own — the
    // first frame of a gesture ends a standing act, every later one finds it
    // ended (one enum compare).
    end_audition_for_press();
    // THE FRAME'S MEANING, three and only three: TWO fingers are the PINCH;
    // ONE finger under the ctrl bit is THE ONE-FINGER ZOOM (2026-09-25, the S
    // Pen's side button, a live fork mid-gesture; the frame's ctrl is ignored
    // on two fingers); one
    // finger without it is the PAN. The fork keys on the bit, never the tool:
    // a fingertip simply has no ctrl to hold.
    const bool one_finger_zoom = !f.two_finger && f.ctrl;
    // THE SEATED PIVOT IS CLEARED BY ANY FRAME WHOSE MEANING IS NOT THE
    // SEAT'S — a pan frame, or a zoom of the other kind (the seat records its
    // kind, TouchNavZoomState::one_finger) — and that clear LEADS THE BODY:
    // it is the one thing here that happens above the refusal (contract at
    // TouchNavZoomState, app_state.h). THE TWO
    // HALVES SIT ON OPPOSITE SIDES OF THE REFUSAL DELIBERATELY: SEATING is a
    // navigation act and takes the refusal with everything else (the ordering
    // rule at the seat below), while CLEARING is bookkeeping — a frame of
    // another meaning means the zoom phase is OVER whether or not this frame
    // gets to navigate, and holding the anchor through a refused stretch of the
    // survivor's pan would let a later upgrade zoom about a song frame the
    // fingers had long since left behind. Refusing to navigate is not refusing
    // to notice that the pinch ended.
    // THE CLEAR OWES THE ERASE, the pinch being the anchor stem's third
    // producer (2026-08-14) — and that is exactly why it is a body with an
    // early return rather than an assignment here: this line runs on EVERY
    // one-finger frame, while the stem must be rubbed out once, on the frame
    // the seat actually dies (contract at clear_touch_zoom_seat).
    // AND THE DOWNGRADE REACHES THIS LINE BY CONSTRUCTION: the platform
    // delivers one single-finger frame at the two-to-one transition even when
    // both of its deltas are no-ops (the exemption at set_touch_nav_hooks'
    // update contract), so a survivor left standing still cannot keep the dead
    // pinch's pivot seated and its stem painted under one finger — which
    // would let a later upgrade zoom about the OLD song point.
    // THE ONE-FINGER ZOOM REACHES THIS LINE AT BOTH CTRL EDGES BY
    // CONSTRUCTION TOO: the platform delivers one exempt frame carrying the
    // new bit at every ctrl edge under a live single-finger nav (the same
    // exemption's second clause), so a ctrl-up clears the seat and erases the
    // stem at the edge rather than at the next motion.
    if ((!f.two_finger && !one_finger_zoom) ||
        app.touch_nav_zoom.one_finger != one_finger_zoom)
        clear_touch_zoom_seat(app, viewport);
    // A SEAT THE PEN'S LIFT RETAINED IS A LIVE GESTURE'S AGAIN from the first
    // frame that survives the clear above — which, for the pen's next
    // button-held landing, is its first one-finger zoom frame: the seat is of
    // its own kind, so nothing clears and nothing re-seats below, and the
    // zoom continues about the same song frame (contract at
    // TouchNavZoomState, app_state.h). Whether it outlives THIS gesture is
    // decided afresh at this gesture's end.
    app.touch_nav_zoom.retained = false;
    // THE PAN'S SEAT DIES AT EVERY ZOOM FRAME (2026-10-22; the seat's record
    // at the one-finger arm below): a zoom — two fingers, or one under ctrl —
    // moves the content under the finger by the level, refused or applied or
    // not, so the pan that follows it (the pinch's downgrade, the pen's ctrl
    // edge back to the pan) seats afresh on its own first frame, which is
    // what keeps the downgrade clean.
    if (f.two_finger || one_finger_zoom) app.touch_nav_zoom.pan_seated = false;
    // AND THE STREAM IS MARKED ZOOMED, so its lift flings nothing, and a
    // stretch that shows is finished: a zoom is no scroll (architect
    // 2026-11-29; GuiInputHandler::zoom_canvas_scroll, canvas_scroll.h).
    if (f.two_finger || one_finger_zoom) zoom_canvas_scroll();

    // THE GESTURE'S SURFACE IS DECIDED AT ITS START (architect 2026-10-16:
    // "all gestures that start on waveform can continue on chrome"). Every
    // frame reaching this body belongs to a gesture that OPENED ON THE PAN
    // ZONE — the platform opens a window only on the zone's down answer, and
    // the pan, the pinch and the pen's pan and zoom are all born in that
    // window (touch_point_in_pan_zone; the touch state block, input_core.h) —
    // so where the frame's point lies now decides nothing: the finger, the
    // pair's centroid or the pen may travel over the stereo divider, the
    // lanes, either icon row, a card or the keys and
    // the gesture keeps navigating the waveform until the lift, exactly as
    // the pinch's zoom holds its seated pivot.
    // WHAT THE FRAME STILL ASKS IS STATE, NEVER PLACE — the modal
    // refusals, which can come to stand mid-gesture without the finger
    // choosing a surface: a prompt, the progress modal, a
    // live pointer gesture (a pen press — no two writers), a
    // dialog editor, loading or empty audio, and THE FOLDER OVERLAY, the
    // render player or the picker, standing whole (a complete batch swaps the
    // progress modal for the player, and the band's veil would otherwise be
    // punched by a pan from under it). A refused
    // frame navigates nothing AND SEATS NOTHING; the gesture resumes when the
    // state clears. The `h` view refuses nothing, entered before the
    // gesture or toggled under it (bare `h`): the same
    // waveform navigates either way. EVERY EDITOR REFUSES (2026-10-25;
    // keyboard_modal_editor_active, the one predicate the armed sweep reads
    // too): every editor wears the veil, so no pan or pinch punches through
    // one.
    // A REFUSED FRAME ALSO BREAKS THE PAN'S HOLD (2026-10-22): the finger
    // travels on while nothing navigates, so the first frame after the state
    // clears seats afresh where the finger then is and the pan resumes from
    // there — the content never jumps to catch up with travel the refusal
    // swallowed.
    if (app.prompt.active || app.batch_progress.active ||
        any_pointer_gesture_active(app) ||
        folder_overlay_stands(app) || score_viewer_stands(app) ||
        keyboard_modal_editor_active() ||
        app.loading || audio.total_frames() <= 0) {
        app.touch_nav_zoom.pan_seated = false;
        return;
    }
    // Defensive only: the platform guarantees a positive ratio (a degenerate
    // finger distance delivers 1.0).
    double dist_ratio = f.dist_ratio;
    if (!(dist_ratio > 0.0)) dist_ratio = 1.0;

    // ONE FINGER PANS, TWO FINGERS ZOOM — architect 2026-08-14, the whole
    // gesture model on glass (the ruling and its friction argument at the
    // declaration, which is authoritative). The terms
    // are NEVER two at once: a two-finger frame's centroid travel is
    // discarded outright, which is what kills the accordion, and a
    // single-finger frame carries no distance to zoom by. The one-finger
    // side's 1.0 RESTATES the model rather than guarding — the platform
    // already pins the ratio there, one finger having no finger gap. UNDER
    // CTRL THE ONE FINGER'S TRAVEL IS THE ZOOM'S instead of the pan's
    // (zoom_dx), the nav drag's own rotation: the same horizontal travel, the
    // modifier deciding what it MEANS.
    const double eff_dx    = (f.two_finger || one_finger_zoom) ? 0.0 : f.dx;
    const double eff_ratio = f.two_finger ? dist_ratio : 1.0;
    const double zoom_dx   = one_finger_zoom ? f.dx : 0.0;

    // The geometry the pivot is measured in, HOISTED ABOVE THE NO-OP RETURN
    // for the seat below: cheap reads, and the guard is a validity gate (there
    // is no waveform to anchor a pivot in) rather than a policy about this
    // frame's deltas.
    const GuiRect wf_area = waveform_area(app);
    const double  W       = static_cast<double>(wf_area.w);
    const int64_t total   = live_total_frames(app, audio);
    if (W <= 0.0 || total <= 0) return;

    const double spp_old = painter_samples_per_pixel(app, audio, wf_area);
    const double vp      = static_cast<double>(app.viewport_start_sample);

    // THE SEAT — TAKEN THE MOMENT THE PINCH REGISTERS, NOT WHEN THE FINGER GAP
    // FIRST CHANGES (architect 2026-08-14, from the rig: "when the two-finger
    // touch is first registered, it picks the point on the waveform"). ITS
    // ORDERING RULE, the matched half of the clear's at the top of the body:
    // the seat sits ABOVE the exact-no-op return and BELOW the state refusal.
    // Seating is a NAVIGATION act, so it takes the refusal with everything else
    // — a pinch whose frame lands under a prompt, the progress modal,
    // the folder overlay, a dialog editor or a load anchors
    // nothing, and seats once the state clears. Where the pair lands is no
    // question here: the gesture's one surface answer was the pan zone's at
    // its down (architect 2026-10-16, the refusal's paragraph above), so a
    // second finger joining over a lane or an icon row seats as it would over
    // the waveform. And "this frame's deltas apply nothing" is a statement
    // about
    // the FRAME and says nothing about where the GESTURE is anchored: the
    // zoom-only ruling forces eff_dx to a literal zero on every two-finger
    // frame, so a pair landing and sliding TOGETHER — pure centroid travel,
    // gap unchanged — meets the no-op return, and a seat below it would be
    // taken only at the first frame whose finger DISTANCE changed, at
    // whatever column the centroid had drifted to by then rather than at the
    // point the fingers grabbed, with no stem until then.
    // THE ONE-FINGER ZOOM SEATS ON THE SAME LINE, at the finger's point: the
    // PREVIOUS centroid column (x - dx), which is the finger's position when
    // the zoom began — on the ctrl edge's exempt frame (dx 0) the finger
    // itself; on a single nav whose FIRST frame already carries the bit
    // (the button held at the down, then the slop crossed) the DOWN point.
    if ((f.two_finger || one_finger_zoom) && !app.touch_nav_zoom.seated) {
        TouchNavZoomState& z = app.touch_nav_zoom;
        // The waveform's own column AS A REAL PLACE (the centroid's real
        // window x less the area's x — architect 2026-11-15, the no-grid arc:
        // the pivot is where the fingers are, not the pixel that holds them),
        // CLAMPED
        // INTO THE WAVEFORM'S COLUMNS before the frame is read under it: the
        // second finger may join over chrome and the pen's previous point may
        // lie off the canvas, and the seat HOLDS this column for the phase
        // (architect 2026-10-31, contract at TouchNavZoomState). The camera
        // the seat was taken against is recorded for re-seat (B) below.
        // ONE CONVERSION, zoom_anchor_seat_at (app_state.h), which the
        // waveform's hover line reads with the barrel held, so the anchor stem
        // takes the hover line's place when the zoom starts.
        const ZoomAnchorSeat seat = zoom_anchor_seat_at(
            app, audio,
            (f.cx - static_cast<double>(wf_area.x)) -
                (one_finger_zoom ? f.dx : 0.0));
        z.anchor_sample = seat.sample;
        z.anchor_col    = seat.col;
        z.zoom_vp       = app.viewport_start_sample;
        z.zoom_origin   = app.viewport_lattice_origin;
        z.zoom_level    = app.zoom_level;
        z.seated        = true;
        z.one_finger    = one_finger_zoom;
        // THE SEAT OWES ITS FIRST FRAME'S DAMAGE —
        // the seat is the anchor stem's gate (2026-08-14,
        // paint_strip_drag_anchor, paint_handler.cpp) and it is NOT free. A
        // seating frame need not be an APPLIED frame (it may be exactly
        // the centroid-only frame above, which the ordering seats), and even
        // where it is, apply_strip_drag_zoom's own MID-GESTURE TRUE-NO-OP
        // return drops any frame whose post-clamp level AND viewport both
        // stand — every frame of a pinch that begins saturated at a wall
        // (pinching further out at full zoom-out, or further in at the floor),
        // which is precisely the edge the stem was asked for. Without this line
        // such a pinch would show no stem until it turned around. Once per
        // phase, and it merges with the apply's own damage on every frame that
        // does move.
        viewport.invalidate_waveform_area();
    }

    // A frame whose surviving delta is an exact no-op applies nothing: the
    // platform suppresses frames where BOTH raw deltas are no-ops, so a
    // two-finger frame carrying pure centroid travel arrives here and dies
    // here — having seated the pivot on its way past, which is the whole of
    // the ordering above. THE DOWNGRADE'S TRANSITION FRAME IS THE PLATFORM'S
    // ONE EXEMPTION FROM THAT SUPPRESSION and dies here too, which is exactly
    // what it is for: its whole errand is the CLEAR at the top of this body,
    // and it must apply nothing, seat nothing and consume no double-click
    // candidate on its way to that return. Below the seat, above the
    // double-click clear (motion breaks a candidate only on APPLIED
    // frames).
    if (eff_dx == 0.0 && eff_ratio == 1.0 && zoom_dx == 0.0) return;

    // An applied navigation frame moves content between two taps, so a
    // pending double-click candidate must not survive it (motion breaks a
    // candidate, the key road's own rule at on_key's top). It stays BELOW the
    // no-op return
    // deliberately — a frame that applies nothing must not consume a pending
    // candidate — which is why the seat was hoisted around it rather than the
    // return moved.
    app.double_click = DoubleClickCandidate{};

    // THE PIVOT, and the two finger counts answer it DIFFERENTLY (2026-08-14,
    // the seated pinch; contract at TouchNavZoomState, app_state.h).
    double anchor_sample = 0.0;   // active-domain song frame the pivot holds
    double anchor_col    = 0.0;   // the column the placement puts it at
    const bool pan = !f.two_finger && !one_finger_zoom;
    double pan_col = 0.0;   // the pan's placement column (fractional)
    if (pan) {
        // ONE FINGER — THE PAN, PLACED LIKE THE MARKER DRAG (architect
        // 2026-10-22: "I don't understand why the pan can't just use whatever
        // math the marker drag is using, because that's basically flawless").
        // WHY ABSOLUTE (measured that day on the tablet over adb with
        // injected motion, finger and stylus sources alike): a STATELESS pan,
        // placing the content under the previous centroid column (x - dx) at
        // the current one every frame, has the viewport's grid snap
        // (clamp_viewport_start) round each frame's travel to a whole column
        // and drop the rest — steps of 0.3 px a frame moved nothing, 0.6 px a
        // frame moved a whole px each (an expected +45 px measured +75), 1
        // and 2 px were exact — so a pan slower than half a device px a frame
        // (45 px/s at 90 Hz) stands still, and the S Pen's smooth 480-Hz
        // stream shows it whenever he creeps. The marker drag never stalls
        // because it is ABSOLUTE: it seats the
        // grabbed frame once and places by the travel from that seat, so its
        // snap rounds a cumulative value (marker_drag.cpp's anchor).
        // THE SEAT, TAKEN ONCE PER PAN PHASE: on the phase's first applied
        // frame, the content under the PREVIOUS centroid column (cx - dx) —
        // the latch folds the slop's travel into that frame's dx, so this is
        // the content under the DOWN point — and every frame after places
        // that one song frame at the LIVE FRACTIONAL centroid column
        // (GuiTouchNavFrame::cx), no delta arithmetic at all. THE RE-SEATS,
        // wherever the finger's hold on the content is broken: (1) every zoom
        // frame and every refused frame (above), so a pan after a pinch's
        // downgrade or a refused stretch seats afresh; (2) the gesture's end
        // (end_touch_nav); (3) A PLACEMENT THE WALLS REFUSED (below the
        // apply): the seat moves to the content now under the finger, so the
        // travel spent past the song's end is the stretch's alone
        // (pull_canvas_stretch) and never the pan's to give back; (4) a
        // camera another writer moved under the
        // finger (a key, a view switch, a load — the camera the last pan frame
        // settled no longer stands), seated afresh exactly as on a first
        // frame; and (5) A STRETCH SHOWING AT THE SONG'S END TOOK PART OF THIS
        // FRAME'S TRAVEL (below the seat): the seat becomes the content the
        // rest of the travel brings under the finger, so a reversal takes the
        // stretch back first and then moves the content, as a stock list's
        // does. The column convention is the zooms' own (the
        // waveform's column, window x less the area's x, against the live
        // viewport), and no clamp is needed on the column: the placement runs
        // through the viewport chokepoint's own clamps, and (3) reads them.
        TouchNavZoomState& z = app.touch_nav_zoom;
        pan_col = f.cx - static_cast<double>(wf_area.x);
        const bool hold_stands =
            z.pan_seated &&
            z.pan_vp == app.viewport_start_sample &&
            z.pan_origin == app.viewport_lattice_origin &&
            z.pan_level == app.zoom_level &&
            z.pan_tab_view == app.active_tab_view &&
            z.pan_audio_view == app.active_audio_view;
        if (!hold_stands) {
            z.pan_anchor_sample = vp + (pan_col - eff_dx) * spp_old;
            z.pan_seated        = true;
        }
        // RE-SEAT (5), A STRETCH THAT SHOWS TAKES THE TRAVEL FIRST (architect
        // 2026-11-29; canvas_scroll.h's THE WALLS, RecyclerView's
        // releaseHorizontalGlow): the edge takes this frame's travel, either
        // way, and answers the part left to scroll. Where it took any, the
        // camera stands on its wall, so the seat is the content that
        // remaining travel brings under the finger; where it took all of it,
        // that is the content under the finger now, and the placement below
        // asks for the camera as it stands.
        if (const double scrolls = stretch_takes_pan_travel(eff_dx);
            scrolls != eff_dx)
            z.pan_anchor_sample = vp + (pan_col - scrolls) * spp_old;
        anchor_sample = z.pan_anchor_sample;
        anchor_col    = pan_col;
    } else {
        // A ZOOM — TWO FINGERS, OR ONE UNDER CTRL — PIVOTS ABOUT THE POINT ON
        // THE WAVEFORM THE GESTURE GRABBED, held for the phase's life: the
        // song frame AND ITS COLUMN seated above (on the phase's FIRST
        // unrefused frame, whether or not that frame applies anything) and
        // placed together here, the held frame at the held column (architect
        // 2026-10-31, the pan's absolute seat the model; contract at
        // TouchNavZoomState). The centroid's own travel is discarded by the
        // fork above (eff_dx is 0), so moving both fingers together still
        // applies nothing — it only seats — while the one finger's travel is
        // the zoom itself (zoom_dx).
        TouchNavZoomState& z = app.touch_nav_zoom;
        // RE-SEAT (B), A CAMERA ANOTHER WRITER MOVED under the gesture: the
        // camera the seat or the last zoom frame settled no longer stands (a
        // following play scrolled the view under the pen's retained anchor, or
        // between the seat and the first applied frame), so the held column
        // would yank the view back to the section it left. The column is
        // re-read from the live viewport through the edge trick's one owner,
        // which pins a frame the scroll carried off the waveform at the edge
        // pixel and rebinds it to that pixel's content.
        // A REBIND THAT MOVES THE ANCHOR'S FRAME OWES THE STEM'S DAMAGE
        // (architect 2026-11-14; canvas_sink.h's damage contract):
        // the stem is painted at the frame's exact place
        // (paint_strip_drag_anchor), and the rebound frame's place can lie a
        // fraction of a px off the edge the old frame's was clamped to (the
        // start's rounding residue, at most 0.5 / q px), while this frame
        // may apply nothing — the applier's true-no-op return — and so
        // damage nothing of its own. Paint's debt alone: the gesture reads
        // nothing of it.
        if (z.zoom_vp != app.viewport_start_sample ||
            z.zoom_origin != app.viewport_lattice_origin ||
            z.zoom_level != app.zoom_level) {
            const double held = z.anchor_sample;
            z.anchor_col = rebind_zoom_pivot_into_waveform(z.anchor_sample);
            if (z.anchor_sample != held) viewport.invalidate_waveform_area();
        }
        anchor_col    = z.anchor_col;
        anchor_sample = z.anchor_sample;
    }

    // The distance ratio maps to the level LOGARITHMICALLY — spreading the
    // fingers by 2x is one level in (spp halves, so the content between the
    // fingers scales with the finger gap; no feel constant). Pre-clamped into
    // the same [effective floor, effective ceiling] window clamp_viewport_start
    // re-applies, exactly as every other caller pre-clamps — the chokepoint's
    // level_changed compare requires a real request (its contract names the
    // callers).
    // THE ONE-FINGER ZOOM TAKES ITS OWN LEVEL RULE instead
    // (nav_drag_zoom_level — linear in travel at the scale-resolved rate,
    // RIGHT zooming in).
    double new_level = 0.0;
    if (one_finger_zoom) {
        new_level = nav_drag_zoom_level(zoom_dx);
    } else {
        new_level = app.zoom_level - std::log2(eff_ratio);
        const int64_t column = audio.working_column();
        const double min_l = effective_min_zoom_level(column);
        const double max_l = effective_max_zoom_level(wf_area.w, total, column);
        if (new_level < min_l) new_level = min_l;
        if (new_level > max_l) new_level = max_l;
    }

    // ONE placement carries whichever axis is live, and the fork above decided
    // both of its anchor terms: a ONE-FINGER frame places the pan's SEATED
    // frame at the CURRENT fractional centroid column, which is the pan, while
    // a ZOOM frame places its HELD frame at its HELD column, which is a pure
    // zoom about the grabbed point (the ratio is 1.0 on the first, and the
    // zoom's column moves only at its two re-seats). Everything downstream is the strip drag's own
    // — level clamp, viewport clamp, the synchronous per-frame rebuild, the
    // camera chokepoint's compare on either axis, and the mid-gesture true-no-op
    // skip.
    // THE LATTICE RULE (architect 2026-10-31; the rules at
    // AppState::viewport_lattice_origin): a frame that CHANGES THE LEVEL
    // places EXACTLY — the requested start is the rest, its lattice origin
    // derived from it, so the held frame sits at the held column to one frame
    // rather than within half a column — and a frame at an unchanged level (a
    // pan, or a zoom pinned at a level bound) KEEPS the camera's lattice, so a
    // pan is a pure index shift on it and a pan after a pinch does not jump.
    const ViewportLattice lattice = (new_level != app.zoom_level)
                                        ? ViewportLattice::Exact
                                        : ViewportLattice::Keep;
    // A zoom frame puts out no lamp, the pinch and the pen barrel's
    // one-finger zoom alike (architect 2026-11-25; darken_sweep_lamps).
    viewport.apply_strip_drag_zoom(new_level, anchor_sample, anchor_col,
                                   /*final=*/false, lattice);

    if (pan) {
        // THE WALLS' REFUSAL RE-SEATS (re-seat (3) at the arm above): the
        // placement asked for the lattice point nearest the seat's start (on
        // the lattice the frame settled on, the live origin, through the one
        // snap owner — architect 2026-10-31), and a
        // settled start anywhere else is the chokepoint's wall (or the
        // whole-song park at 0). The seat then becomes the content under the
        // finger NOW, so the travel spent pushing past the end is the
        // stretch's (the pull below) and never the pan's to give back. The
        // applier's
        // true-no-op skip and the camera compare are untouched by this: it
        // reads only where the start settled.
        TouchNavZoomState& z = app.touch_nav_zoom;
        const double spp_now = painter_samples_per_pixel(app, audio, wf_area);
        if (spp_now > 0.0) {
            const int64_t requested = static_cast<int64_t>(
                std::nearbyint(anchor_sample - anchor_col * spp_now));
            // THE TRAVEL THE WALL REFUSED PULLS THE STRETCH (architect
            // 2026-11-29; canvas_scroll.h's THE WALLS, RecyclerView's
            // pullGlows): the same refusal the re-seat below reads, measured
            // by its owner off the placement just made; nothing where the
            // placement landed.
            pull_canvas_stretch(anchor_sample, anchor_col);
            if (nearest_viewport_grid_point(requested, spp_now,
                                            app.viewport_lattice_origin) !=
                app.viewport_start_sample)
                z.pan_anchor_sample =
                    static_cast<double>(app.viewport_start_sample) +
                    pan_col * spp_now;
        }
        // The camera this frame settled, which re-seat (4) compares.
        z.pan_vp         = app.viewport_start_sample;
        z.pan_origin     = app.viewport_lattice_origin;
        z.pan_level      = app.zoom_level;
        z.pan_tab_view   = app.active_tab_view;
        z.pan_audio_view = app.active_audio_view;
    } else {
        // RE-SEAT (A), A PLACEMENT THE WALLS REFUSED — the pan's re-seat (3)
        // in the zoom's form, the same test: a settled start other than the
        // point nearest the requested one ON THE LATTICE THE FRAME SETTLED ON
        // (the live origin, through the one snap owner; under Exact the
        // requested start itself, architect 2026-10-31) is the chokepoint's
        // wall (or the whole-song park at 0). The viewport is pinned, so the held frame
        // slides across the glass with the content and THE HELD COLUMN
        // FOLLOWS IT, re-read from the settled viewport through the edge
        // trick's one owner, which pins a frame pushed off the waveform at
        // the edge pixel and rebinds both — the reversibility paragraph at
        // TouchNavZoomState: at a saturated wall the focus survives. Off the
        // walls nothing here fires and the column stays held. Every read is
        // valid on every frame: apply_strip_drag_zoom assigns the level and
        // the clamped start before its mid-gesture true-no-op return.
        TouchNavZoomState& z = app.touch_nav_zoom;
        const double spp_now = painter_samples_per_pixel(app, audio, wf_area);
        if (spp_now > 0.0) {
            const int64_t requested = static_cast<int64_t>(
                std::nearbyint(anchor_sample - anchor_col * spp_now));
            if (nearest_viewport_grid_point(requested, spp_now,
                                            app.viewport_lattice_origin) !=
                app.viewport_start_sample) {
                // The stem's damage where the rebind moved the anchor's
                // frame, re-seat (B)'s rule above.
                const double held = z.anchor_sample;
                z.anchor_col = rebind_zoom_pivot_into_waveform(z.anchor_sample);
                if (z.anchor_sample != held)
                    viewport.invalidate_waveform_area();
            }
        }
        // The camera this frame settled, which re-seat (B) compares.
        z.zoom_vp     = app.viewport_start_sample;
        z.zoom_origin = app.viewport_lattice_origin;
        z.zoom_level  = app.zoom_level;
    }
}

// THE SEATED PINCH'S CLEAR AND ITS ERASE (contract at the declaration,
// input_handler.h): the early return is what makes the damage fire exactly
// once per phase, and the damage is owed because a clear can land on a frame
// that applies nothing and so rebuilds nothing.
void clear_touch_zoom_seat(AppState& app, Viewport& viewport) {
    if (!app.touch_nav_zoom.seated) return;
    app.touch_nav_zoom = TouchNavZoomState{};
    viewport.invalidate_waveform_area();
}

void GuiInputHandler::end_touch_nav() {
    // Any end commits, and every applied frame already rebuilt synchronously;
    // the one deferred piece is the playback predictor (mid-gesture frames
    // skip the resync).
    // AND THE PINCH'S SEATED PIVOT IS CLEARED HERE, the gesture's one GUI-side
    // record (TouchNavZoomState, app_state.h, 2026-08-14). Every end
    // reaches this one body — a finger lift, the platform's cancel and
    // touch-capability loss alike — so no later gesture can inherit a dead
    // pinch's anchor; a fresh pair seats its own. It goes through
    // clear_touch_zoom_seat because the clear owes the STEM'S ERASE: an end
    // rebuilds nothing of its own, so without the damage a hard end would
    // leave the pivot mark painted over a settled view.
    // THE ONE END THAT KEEPS THE SEAT (architect 2026-09-27; contract at
    // TouchNavZoomState, app_state.h): the pen lifting with its side button
    // held leaves a ONE-FINGER seat standing, marked retained, so the next
    // button-held landing zooms on about the same anchor. The pen facts are the
    // platform's and it answers them here, true only inside the pen's own
    // lift (GuiPlatform::pen_lift_keeps_zoom_anchor), so every other end
    // clears. Nothing on screen changes at a retention, so it owes
    // no damage; the stem the seat gates simply stays.
    // THE PAN'S SEAT DIES AT EVERY END, the pen's retained lift included
    // (2026-10-22; its record at apply_touch_nav_update's one-finger arm): a
    // fresh landing grabs fresh content.
    TouchNavZoomState& z = app.touch_nav_zoom;
    // THE PAN'S END IS WHERE THE FLING STARTS AND THE STRETCH IS RELEASED
    // (architect 2026-11-29; canvas_scroll.h, lift_canvas_scroll): asked
    // while the pan's seat still says whether a pan stood at this end and
    // which song frame it held. A zoom's end, an end under a page and a
    // cancel fling nothing (no seat, or no offer).
    lift_canvas_scroll(z.pan_seated, z.pan_anchor_sample);
    z.pan_seated = false;
    if (z.seated && z.one_finger && gui.pen_lift_keeps_zoom_anchor())
        z.retained = true;
    else
        clear_touch_zoom_seat(app, viewport);
    if (playback.is_playing()) playback.resync_predictor();
}

void GuiInputHandler::release_pen_zoom_anchor() {
    // A RETAINED SEAT ALONE: a seat a live gesture holds is that gesture's to
    // clear (its own frames and its end), so a release reaching one — a pen
    // report showing the button up mid-stroke, whose ctrl edge has already
    // cleared it, or a finger landing on a live pen stroke, which the
    // platform marks so that stroke's lift keeps nothing — changes nothing.
    // The erase is clear_touch_zoom_seat's.
    if (!app.touch_nav_zoom.retained) return;
    clear_touch_zoom_seat(app, viewport);
}

// The pan-zone query's body (contract at the declaration): THE NAVIGATION
// SURFACE, DERIVED rather than restated (2026-08-13) — one call to
// the surface's own geometry owner, point_on_nav_surface, which is the same
// predicate the press router and the ctrl claim read, so the zone and the
// press cannot drift apart. Surface geometry only, save the yields to the
// surfaces standing over the waveform (the clauses below); every other
// refusal stays downstream (the update
// body's per-frame state refusal, the armed sweep's begin gate list). The
// zone's answer at the down is the nav gesture's one surface answer
// (architect 2026-10-16): what it admits navigates until the lift wherever
// the point travels (apply_touch_nav_update).
//
// SO THE WHOLE WAVEFORM IS THE PAN ZONE (architect 2026-08-13, embracing
// the consequence: "currently finger down works in the upper half by waiting
// for the finger up, but on the lower half it immediately dispatches the
// scanner — so there's an asymmetry, and now that I understand it we should
// eliminate the asymmetry"). A one-finger drag pans anywhere on the waveform
// (the armed sweep, under the lit TRIM lamp, reaches anywhere on it), and a
// motionless tap on the
// lower half is the tap-at-lift burst whose motionless press-release IS the
// deferred scrub act — the pointer road's own machinery, with no touch code.
//
// AND THE WAVEFORM IS THE WHOLE PAN ZONE (architect 2026-09-25, "out of
// both — we want symmetry as much as possible"): the ruler and the marker
// lane left the navigation surface, so they left this zone
// through the owner with no clause here. A finger landing on either resolves
// to the POINTER TRANSLATION, where the lanes' own press arms answer it: a
// tap places the playhead (a double tap on the empty marker lane creates)
// and a drag does nothing — the placement pending begins no pan.
bool GuiInputHandler::touch_point_in_pan_zone(
        const GuiPointerPlace& at) const {
    const int x = at.x;
    const int y = at.y;
    // (THE OPEN MARKER-LANE EDITOR needs no clause: the lane is off the
    // zone (2026-09-25) by the owner below, and every editor is a pure modal
    // whose veil consumes a press there and closes nothing, on_button_press's
    // veil. A question, the progress page, the cards and the Material
    // overlays stand in the chrome's own windows and views, over which the
    // canvas takes no touch.)
    // AND UNDER THE SCORE VIEWER'S PANEL (2026-10-26): the page covers the
    // waveform whole and takes no gesture, so a finger there resolves to the
    // pointer translation, whose press the viewer's veil consumes, rather
    // than to a pan or an armed sweep the viewer refuses.
    if (score_viewer_stands(app) &&
        rect_contains(modal_box_rect(app), x, y))
        return false;
    return point_on_nav_surface(app, x, y);
}

// --- The touch region formers (the TRIM and ADD SEL lamps' sweeps) ---------
//
// THE ARMED SWEEP (architect 2026-11-07) — the full contract and the refusal
// list are at the
// declarations (input_handler.h). These three ARE the region record's
// machinery driven from the platform's region hooks: no pending and no
// threshold wait at the begin — the lit lamp and the slop crossing already
// disambiguated, so the begin runs a former's press half directly. TWO
// FORMERS ON ONE RECORD (architect 2026-11-10: "can reuse
// trim's mechanism largely"): the TRIM sweep and THE ADD SEL SWEEP
// (RegionDragState::select), the begin choosing by the one lit lamp of the
// radio pair; one core phase, one motion path, one end owner.

bool GuiInputHandler::touch_sweep_armed() const {
    // EITHER LAMP ARMS THE DRAG (the radio pair, so at most one stands).
    // IN THE `h` VIEW ADD SEL ALONE (architect 2026-11-27: "The add to
    // selection button in history doesn't allow me to drag on the waveform
    // to select multiple, but it should."): its sweep there builds the
    // view's own selection over the diff items (apply_selection_sweep_to's
    // `history` arm). TRIM ARMS NOTHING THERE: the view cannot edit the trim
    // ("history cannot edit trim", architect 2026-11-07) — its entry puts
    // the lamp out (darken_sweep_lamps, architect 2026-11-25) and its key is
    // hidden there (the history allowlist naming no bare `w`), so the term
    // below states the refusal the view's lamps already keep.
    if (app.history_mode.active) return app.add_to_selection;
    return app.trim_armed || app.add_to_selection;
}

void GuiInputHandler::begin_touch_region(const GuiPointerPlace& at) {
    const int x = at.x;
    // THE A/B AUDITION IS HANDS-OFF (architect 2026-10-28; the rule at
    // end_audition_for_press's declaration): the armed sweep delivers no
    // button press, so its begin is a press entry of its own, ahead of the
    // gates below.
    end_audition_for_press();
    // The press path's own gates, restated because this gesture never passes
    // through on_button_press: a prompt or modal editor owns the input, unloaded audio has no columns to span, and a live
    // pointer gesture must not be torn by a second writer. THE EDITOR GATE
    // IS THE ONE PREDICATE FOR A KEYBOARD-TAKING MODAL
    // (keyboard_modal_editor_active), every editor a modal (2026-10-25),
    // the touch navigation reading the same one. (The `h` view reaches here
    // under ADD SEL alone, touch_sweep_armed; its sweep is the selection
    // former's, on the view's own selection.)
    // A refused begin arms nothing — the update/end hooks then no-op on the
    // drag's own !active guard, so the refused stream is dead rather than a
    // fallback pan, and the lamp stays lit.
    if (app.prompt.active) return;
    // THE RENDER PLAYER'S AND THE PICKER'S VEILS (2026-08-28), restated here
    // for the gesture that skips the press path: a drag on the waveform under
    // either mode begins no sweep.
    if (app.render_player.active || app.picker.active) return;
    if (app.score_viewer.active) return;
    // AND THE PROGRESS MODAL'S (2026-10-14), for the same gesture's reason.
    if (app.batch_progress.active) return;
    if (keyboard_modal_editor_active()) return;
    if (app.loading || audio.total_frames() <= 0) return;
    if (any_pointer_gesture_active(app)) return;
    // THE ADD SEL SWEEP'S PRESS HALF (architect 2026-11-10) when
    // that lamp is the lit one (the radio pair: TRIM lit wins only because it
    // is asked first, the two never standing together). NO DESELECT — the
    // sweep only adds — and nothing else at the down: the arm on a waveform
    // column, a gutter down point arming nothing (the lamp stays lit).
    if (!app.trim_armed && app.add_to_selection) {
        const GuiRect sel_area = waveform_area(app);
        const int sel_rel = x - sel_area.x;
        if (sel_rel < 0 || sel_rel >= sel_area.w) return;
        arm_selection_sweep_at(at.rx - static_cast<double>(sel_area.x), at);
        return;
    }
    // THE FORMER'S PRESS HALF at the DOWN point; the platform stages the
    // crossing position as the drag's first frame. THE ARMED DRAG IS THE ONE
    // ROUTE TO A SWEEP (architect 2026-11-07). The deselect runs
    // FIRST, ahead of the gutter refusal, so a gutter begin still deselects
    // but arms nothing. NO PLAYHEAD SEAT (architect 2026-11-07:
    // "Setting the trim should not move the playhead"; the rule at the head
    // of input_trim.cpp) and so NO PLAYBACK STOP HERE: the stop a placement
    // owed is the trim write's own, at the sweep's first accepted change
    // (write_trim_from_sweep), and a stroke that changes no bound stops
    // nothing, the one claim of every trim route.
    selection.clear_selection();
    const GuiRect area = waveform_area(app);
    const int rel = x - area.x;
    if (rel < 0 || rel >= area.w) return;
    arm_region_drag_at(at.rx - static_cast<double>(area.x), at);
}

void GuiInputHandler::update_touch_region(const GuiPointerPlace& at) {
    // The drag's ONE motion path (apply_region_drag_motion): the shared
    // Chebyshev gate from the down point, the trim's moving end, no playhead
    // write. Self-guarded on the drag's own active bit,
    // which is what makes a refused begin's stream free — and what covers a
    // lost-button motion that ended it mid-gesture.
    if (!app.region_drag.active) return;
    apply_region_drag_motion(at);
}

void GuiInputHandler::end_touch_region() {
    // The release path's own body (any end commits — finger up, the
    // platform's cancel; the platform's end split delivers or
    // drops the staged final frame, its record): the moved sweep runs the
    // shared trim commit tail through the gesture's one end owner, which puts
    // the TRIM arm lamp out — or, on the ADD SEL former, puts ADD SEL out and
    // lands the playhead on the swept focus. The owner is self-guarded like
    // the update.
    commit_region_sweep();
}

// -- The modal dialog's pointer half (2026-08-12) ---------------------------
//
// The dialog itself is the painter's (paint_modal_dialog, which publishes
// AppState::modal_dialog every frame); these are the pointer's readers
// and the buttons' dispatch. The full veil contract is at the press gates in
// on_button_press.

// THE OVERLAYS' ONE ACT BODY for the button `b` of the standing overlay — a
// button of the live plan (overlay_buttons.h) the OverlayAct door matched a
// command to, or the painted score row's stash entry — and its hold
// (`shifted`: the long press, handed on only where the act admits one). THE
// FACE DECIDES: a button whose `enabled` bit is false is a consumed nothing
// (the live plan's bit is the act's own truthful predicate; the painted
// row's the face as painted, architect 2026-09-24). Returns true iff
// something dispatched.
bool GuiInputHandler::run_overlay_button(const AppState::ModalDialogButton& b,
                                         bool shifted) {
    // THE RENDER PLAYER'S BUTTONS (2026-08-28): the act the stash names,
    // decided against the live player — each act's own body re-asks its own
    // state (an item to pause, an item to seek inside, a load-capable
    // highlight) and answers its own refusal.
    if (app.render_player.active) {
        // THE CLAIM IS THE PAINTED FACE (architect 2026-09-24, strictly
        // as-painted): a
        // button painted grey never arms — the pointer's press claim selects
        // on ModalDialogButton::enabled —
        // and the lift asks the same painted bit once more (a face the
        // comparator repainted grey under the hold is consumed, the roster
        // lift's rule), so what passes was painted live and DISPATCHES.
        // Where the act has become refused since that paint (at most one tick,
        // the per-tick comparator in main.cpp repainting the row on drift),
        // the act's own body answers: carding where it cards (the load in
        // place's three refusals), silent where the silence is ruled (the
        // folder walks' and the seeks' benign refusals at their state,
        // 2026-08-31). THE CAR never comes through here: on_media_command runs the
        // player's bodies DIRECT, so a head unit's button reaches neither this
        // line nor a button's face.
        if (!b.enabled) return true;
        switch (b.player_act) {
            // THE TWO SKIPS ARE THE ROW'S SHIFT-ADMITTING PAIR (2026-08-28):
            // their keys are Home and End (2026-08-31: the main page's own
            // transport pair, "just like the regular GUI"), the plain acts
            // home() and next_track() (the right one a NEXT TRACK,
            // 2026-09-04); THIS IS EACH ACT'S ONE ROAD on the glass (the car's
            // own Previous and Next are the car's
            // acts and reach neither of these buttons — architect 2026-09-12,
            // "the car is a separate interface"), and
            // their shifted twin — the long press — is the item folder's END.
            // THE
            // ARMS THAT READ `shifted` ARE THE ADMISSION'S OWN MEMBERS
            // (player_button_shift_admits, app_state.h): every other act below
            // ignores the bit, so a held Play or Load in Place is its plain act — the
            // roster's rule that a button with no twin may be held for as long
            // as you like.
            case AppState::PlayerButtonAct::Home:
                if (shifted) render_player.first_in_item_folder();
                else         render_player.home();
                return true;
            case AppState::PlayerButtonAct::PlayPause:
                render_player.play_button_act();
                return true;
            case AppState::PlayerButtonAct::NextTrack:
                if (shifted) render_player.last_in_item_folder();
                else         render_player.next_track();
                return true;
            case AppState::PlayerButtonAct::RepeatOne:
                render_player.toggle_repeat_one();
                return true;
            // THE HIGHLIGHT PAIR (architect 2026-10-10): the band walk and
            // nothing else — a silent wall
            // at either end of the listing, in every transport state.
            case AppState::PlayerButtonAct::HighlightDown:
                render_player.move_highlight(+1);
                return true;
            case AppState::PlayerButtonAct::HighlightUp:
                render_player.move_highlight(-1);
                return true;
            case AppState::PlayerButtonAct::Up:
                // THE UP BUTTON'S ACT (the listings carry no `..` row,
                // render_player.h), with its own silent wall at the root.
                render_player.up();
                return true;
            case AppState::PlayerButtonAct::LoadInPlace:
                render_player_load_in_place();
                return true;
            // DELETE (architect 2026-09-29; in both lists 2026-11-25), the
            // row's third shift-admitting button: in the folder list the
            // plain press asks for the highlighted batch folder and the
            // shifted one (the long press) for every batch folder; in a
            // folder's render list the plain press asks for the highlighted
            // render and the shifted one for the folder.
            case AppState::PlayerButtonAct::Delete:
                render_player_delete(/*all=*/shifted);
                return true;
            case AppState::PlayerButtonAct::None:
                return false;
        }
        return false;
    }
    // THE PICKER'S ONE BUTTON (architect 2026-08-29): its row is one button,
    // because a click on a row is the open act — so this arm reads no
    // bit. Its word is what leaving does (kModalCancelLabel's rule,
    // app_state.h, architect 2026-10-28 night): Cancel under the project
    // picker and the value list, Close under the settings page (the trim
    // presets list's row is its own arm, below). Under a VALUE LIST it RETURNS TO THE SETTINGS PAGE, seated on
    // the list's key, nothing applied (return_to_settings_page, architect
    // 2026-10-28 night: the list is the page's sub-page); under every other
    // content it runs the one close body.
    // THE TRIM PRESETS LIST'S ROW IS THE PLAYER'S SHAPE (architect
    // 2026-10-28 night): its published face decides as the player's does — a
    // key painted dead is consumed — and each act is the list's own: the
    // highlight pair the band walk alone (picker_move_highlight), Save, Save
    // As, Rename, Delete and Render their bodies, Close the one close body.
    // RENDER IS THE ROW'S ONE SHIFT-ADMITTING MEMBER (architect 2026-11-25,
    // trim_presets_button_shift_admits): `shifted` — a press held past the
    // hold delay — is RENDER ALL, handed on only where the admission says
    // so; every other arm ignores it.
    if (app.picker.active &&
        app.folder_overlay.owner == AppState::FolderOverlay::Owner::TrimPresets) {
        if (!b.enabled) return true;
        switch (b.trim_act) {
            case AppState::TrimPresetsButtonAct::HighlightDown:
                picker_move_highlight(+1);
                return true;
            case AppState::TrimPresetsButtonAct::HighlightUp:
                picker_move_highlight(-1);
                return true;
            case AppState::TrimPresetsButtonAct::Save:
                trim_presets_save();
                return true;
            case AppState::TrimPresetsButtonAct::SaveAs:
                trim_presets_save_as();
                return true;
            case AppState::TrimPresetsButtonAct::Rename:
                trim_presets_rename();
                return true;
            case AppState::TrimPresetsButtonAct::Delete:
                trim_presets_delete();
                return true;
            case AppState::TrimPresetsButtonAct::Render:
                trim_presets_render(
                    /*all=*/shifted && trim_presets_button_shift_admits(
                                           b.trim_act));
                return true;
            case AppState::TrimPresetsButtonAct::Close:
                close_picker();
                return true;
            case AppState::TrimPresetsButtonAct::None:
                return false;
        }
        return false;
    }
    // THE BPM FORM'S ROW (architect 2026-10-29), the trim list's shape: its
    // published face decides — a key painted dead is consumed — RENDER its
    // body (bpm_form_render), CANCEL the form's close with the mode
    // (close_bpm_form). No member admits a modifier.
    if (app.picker.active &&
        app.folder_overlay.owner == AppState::FolderOverlay::Owner::BpmForm) {
        if (!b.enabled) return true;
        switch (b.bpm_act) {
            case AppState::BpmFormButtonAct::Render:
                bpm_form_render();
                return true;
            case AppState::BpmFormButtonAct::Cancel:
                close_bpm_form();
                return true;
            case AppState::BpmFormButtonAct::None:
                return false;
        }
        return false;
    }
    if (app.picker.active) {
        if (app.folder_overlay.owner ==
            AppState::FolderOverlay::Owner::ValueList)
            return_to_settings_page(app.folder_overlay.value_key);
        else
            close_picker();
        return true;
    }
    // THE SCORE VIEWER'S ROW (2026-10-26): the published face decides, as
    // the player's does — a key painted dead is consumed — and each act is
    // the viewer's own (score_viewer.h). THE SKIPS ARE THE ROW'S
    // SHIFT-ADMITTING PAIR (architect 2026-10-27, score_button_shift_admits):
    // `shifted` — a press held past the hold delay — is
    // the 10 s form; every other arm ignores it.
    if (app.score_viewer.active) {
        if (!b.enabled || score_viewer == nullptr) return true;
        switch (b.score_act) {
            case AppState::ScoreButtonAct::PrevPage: score_viewer->step(-1);     return true;
            case AppState::ScoreButtonAct::SkipBack:
                score_viewer->skip(/*forward=*/false, shifted);
                return true;
            case AppState::ScoreButtonAct::PlayPause: score_viewer->toggle_play(); return true;
            case AppState::ScoreButtonAct::SkipForward:
                score_viewer->skip(/*forward=*/true, shifted);
                return true;
            case AppState::ScoreButtonAct::NextPage: score_viewer->step(+1);     return true;
            case AppState::ScoreButtonAct::Reset:    score_viewer->raise_reset(); return true;
            case AppState::ScoreButtonAct::SetStart: score_viewer->set_start();   return true;
            case AppState::ScoreButtonAct::SetEnd:   score_viewer->set_end();     return true;
            case AppState::ScoreButtonAct::None:     return false;
        }
        return false;
    }
    return false;
}

// THE DOUBLE TAP'S ONE TEST (the family at DoubleClickSurface, app_state.h;
// the window and the slack at double_tap_timeout_ms, which states what each
// test takes from GestureDetector): does this press complete the candidate
// the snapshot holds on `surface` — the same surface; before the timer the
// first press started runs out and within the timeout of the first lift; and
// strictly inside the slack from the first press, the straight distance
// between the two real places? FOUR READERS, all
// reached through on_button_press: the marker's (run_marker_click_act, which
// also asks the seed's target), the empty lane's, the live trim bar's and
// the `h` view's trim bar (handle_history_mode_press), so the gesture has one
// spelling on every surface. It takes the press's SNAPSHOT rather than
// app.double_click, because the press clears that field at its top: only
// the snapshot still holds the previous tap.
static bool double_tap_at(const DoubleClickCandidate& dc,
                          DoubleClickSurface surface,
                          const GuiPointerPlace& at) {
    const int64_t now     = monotonic_ms();
    const int64_t timeout = double_tap_timeout_ms();
    const double  dx      = at.rx - dc.press_x;
    const double  dy      = at.ry - dc.press_y;
    const double  slop    = static_cast<double>(double_click_slack_px());
    return dc.surface == surface &&
           now - dc.press_ms < timeout &&    // the first DOWN's TAP timer
           now - dc.time_ms <= timeout &&    // isConsideredDoubleTap's delta
           dx * dx + dy * dy < slop * slop;  // its slop, DOWN to DOWN
}

// DOES A MARKER CELL CARRY A DOUBLE-TAP ACT ON THE ACTIVE COLUMN — NO DOUBLE
// TAP WHERE THERE IS NO DOUBLE-TAP ACT (architect 2026-11-21; the
// family at DoubleClickSurface, app_state.h): every cell does but A PHASE
// RESET'S PAYLOAD, which authors no line and has no editor (EDIT's own
// fork), so a pair of taps there is two plain taps — the second selects,
// lands and arms the pending drag like any press. Asked at both ends of the
// marker's double tap: the motionless release seeds nothing on such a cell
// and the consume pairs nothing there, so nothing a press seeds on it can be
// consumed later.
static bool marker_cell_double_taps(const AppState& a, MarkerCell cell) {
    return cell != MarkerCell::Payload || a.active_markers_view == 'W';
}

// THE PLAIN MARKER SELECT — the plain click's act, factored out of
// run_marker_click_act (architect 2026-09-14); it arms no PendingMarkerPress
// and seeds or consumes no double-click (its caller does). Its clauses are the
// plain click's, in the click's order, and their arguments stay at
// run_marker_click_act, which runs the same clauses on its modified arm: the
// playback stop, the single-select, the land and the addressed cell.
// Read-only does not refuse it — a select is navigation, the click's own rule.
void GuiInputHandler::run_marker_plain_select(int hit, MarkerCell cell) {
    if (hit < 0) return;
    playback_lifecycle.stop_playback_if_playing();
    // ONE PLAIN MARKER CLICK, NO SPECIAL CASE FOR A SELECTED MEMBER
    // (architect 2026-07-29, HORIZONTAL MOVEMENT IS A FOCUS ACT — the
    // doctrine is at the head of position_nudge.h): a click on a member of a
    // 2+ selection single-selects and lands like a click on any other marker,
    // and the drag it may become is an ordinary singleton drag. The clicked
    // marker takes THE SELECTED LOOK here (its stem, render.h's THE STATES;
    // the land below puts the playhead on its frame, the focus's mark)
    // — set_single_selection publishes the change, the flag cache rebuilt
    // IN THIS EVENT with the waveform's damage
    // (Selection::publish_selection_change), so the new stem and the land's
    // playhead paint in one frame and no stem work is owed here.
    selection.set_single_selection(hit);
    // THE LAND IS THE MOVEMENT OWNER HERE, as it is on the modified arms.
    land_playhead_on_marker(app, audio, viewport, hit);
    // THE ADDRESSED CELL, written AFTER the select because the select resets
    // the axis to the payload as it seats the focus (Selection::seat_focus);
    // it paints nothing (2026-11-02), so it owes no damage.
    app.addressed_cell = cell;
}

// THE MARKER CLICK ACT — the whole flag click, AT THE PRESS (architect
// 2026-08-17: CONTENT ACTS THE MOMENT ITS IDENTITY IS CERTAIN — a flag press
// can only mean one thing, so nothing here waits for the lift; the reasoning
// at PendingMarkerPress, app_state.h). ONE owner with TWO call sites, both in
// on_button_press's marker claims: the ctrl-exact toggle branch and the
// plain branch. BOTH ARE FLAG HITS AND NOTHING ELSE: each sits behind a
// resolved `mh_index >= 0` inside the top
// strip, so the empty marker lane — its plain click, its double-click create —
// never reaches this body, and the `h` view's diff flags are a different press
// router with its own mode-local multi-selection. THE TOGGLE ARM HAS TWO
// PRODUCERS (2026-08-18): a real ctrl press, and a plain press while the
// ADD TO SELECTION mode stands (the fold is at the `toggle` term below).
//
// THE SELECTION MODIFIER ACTS ON THE FLAG BOX ALONE (architect 2026-09-10:
// the bound cells "are considered outside of undo, and so in many ways
// they're a separate system"; "iterations mode is by design targeting each
// marker individually"). THE PAYLOAD IS THE MEMBERSHIP SURFACE; EVERY OTHER
// BOX TAKES THE PLAIN PRESS ONLY — a toggle press on a Lower or
// Upper box is a SILENT NO-OP, the guard below returning ahead of the stop:
// no toggle, no land, no address, no arm and no playback stop, the
// pointer's own non-event. A membership toggle addressed off a
// bound cell would build the very 2+ selection with a bound axis the cells'
// single-marker model has no meaning for. The PLAIN press on
// those boxes is untouched — single-select, address the cell, land — which is
// what makes a cell reachable at all. AND THE `k` FOLD STOPS AT THE PAYLOAD
// BOX FOR THAT REASON (architect 2026-09-19): the sticky ctrl turns a plain
// press on the PAYLOAD into the toggle and leaves the two BOUND cells' plain
// press exactly as it is — single-select, address, land — so the mode's own
// authoring surface stays reachable by pointer with both lamps lit, which is
// what admits bare `k` under grid iterations at all. The lamp therefore
// cannot produce a `toggle` for the guard below to eat, and what that guard
// still eats is the REAL ctrl press (the S Pen's barrel) this paragraph is
// about. (Bare `i`'s ON edge still PUTS ADD TO SELECTION OUT — architect
// 2026-09-12, selection_consumed — because raising the cells is an act that
// ends a selecting pass, not because the cells would be unreachable under
// it.)
// It runs the stop, the two-way selection fork, the
// land and — plain only — the double tap's consume-open (architect
// 2026-11-21), and then ARMS the pending for the two things that
// genuinely belong to a later edge: the reposition DRAG a plain press may
// become (the crossing begins it; its gates live there) and the double tap's
// SEED only a motionless release may write.
//
// THE HIT INDEX IS THE PRESS'S OWN live hit test — the act runs in the same
// event that resolved it, so nothing can be stale. The DOUBLE TAP's verdict
// reads the press-time candidate SNAPSHOT (dc_at_press), because
// on_button_press's top-of-frame clear has already emptied the shared field.
//
// THE CONSUME PREEMPTS THE DRAG ARM: a recognized second press returns before
// the arm whether its open ran or refused — a double tap is never a drag
// (the rule at DoubleClickSurface, app_state.h) — so no drag can begin under
// the editor it just opened (the editor owns input and veils the pointer, so
// the press's motion and lift are the veil's). It seeds nothing either — the
// family rule.
void GuiInputHandler::run_marker_click_act(int hit, const GuiPointerPlace& at,
                                           bool ctrl,
                                           const DoubleClickCandidate&
                                               dc_at_press) {
    if (hit < 0) return;
    // WHICH CELL THE PRESS LANDED ON, from the painter's published boundaries
    // (hit_test_flag_cell; the MarkerCell block at PendingMarkerPress,
    // app_state.h), asked ONCE for the press's THREE readers: the toggle
    // press's own surface test just below, the addressed cell written under
    // the selection fork and the pending press the plain arm arms at the
    // tail (the value drag's subject and the double-tap seed). It is a pure geometry read, which is what lets it stand ahead
    // of the stop.
    const MarkerCell cell = hit_test_flag_cell(app, audio, at.rx, at.ry);
    // ADD TO SELECTION IS THE TOGGLE ARM'S SECOND PRODUCER (architect
    // 2026-08-18): while the mode stands, a PLAIN press on a flag's PAYLOAD
    // BOX is a ctrl press in every respect — same branch, same land, same
    // nothing-armed tail — because the mode's whole definition is "run the
    // ctrl branch". Folding it into the term rather than growing a fourth arm
    // is what makes that true by construction instead of by two bodies
    // agreeing.
    //
    // AND IT STOPS AT THAT BOX (architect 2026-09-19): a plain press on a
    // LOWER or UPPER cell is a plain press however the mode stands, so a cell
    // keeps the single-select, the addressed cell and the land it has with the
    // lamp dark. The bound cells are a separate system, authored one marker at
    // a time, so a mode whose whole job is to BUILD a multi-marker selection
    // has nothing to say about them — and the narrowing is what lets this lamp
    // stand lit under grid iterations at all, the sticky ctrl never taking
    // away the plain press the cells are addressed by
    // (iteration_lock_key_blocked, input_key_dispatch.cpp, the keys' side).
    // (No shift reaches this owner: the core raises no shift on a pointer
    // event, architect 2026-10-30.)
    const bool toggle = ctrl || plain_marker_press_toggles(cell);
    // THE PAYLOAD IS THE MEMBERSHIP SURFACE, and this is the whole of that
    // rule (the head of this body argues it): a toggle press — on either of
    // its producers — landing on any box but the flag is a silent no-op. It
    // returns ABOVE THE STOP deliberately: a
    // press that does nothing must not stop the audition either, which is
    // what "the pointer's non-event" means everywhere else in this file. The
    // plain press falls straight through, so a cell keeps its select, its
    // address and its land.
    if (toggle && cell != MarkerCell::Payload) return;
    // THE PLAIN ARM IS ITS OWN BODY (run_marker_plain_select, 2026-09-14,
    // above — the stop, the single-select, the land and the addressed cell);
    // the toggle arm keeps the same four clauses here.
    if (!toggle) {
        run_marker_plain_select(hit, cell);
    } else {
        // The stop leads on every shape THAT ACTS: selecting or editing under a
        // live audition is the case the top-strip stop exists for, and no arm
        // below refuses (read-only still selects and lands, and the index came
        // from a live hit test).
        playback_lifecycle.stop_playback_if_playing();
        // The individual membership TOGGLE. Whether it ADDED or REMOVED, the
        // playhead lands on the FOCUS the toggle leaves behind (architect
        // 2026-07-28): an ADD focuses the
        // clicked marker, a REMOVE of the focused member repairs the focus to
        // the largest remaining index, and a REMOVE of any other member leaves
        // the focus alone — so app.last_selected_marker is the one expression
        // for all three, and it is always a live member on a non-empty
        // selection.
        selection.toggle_selection_membership(hit);
        if (!app.selected_markers.empty())
            land_playhead_on_marker(app, audio, viewport,
                                    app.last_selected_marker);
        // THE ADDRESSED CELL RIDES THE PRESS (architect 2026-09-04, the iteration
        // bound cells; every cell, 2026-09-05): the cell the press landed
        // on becomes the focus's addressed cell — the one the arrows step, the
        // one Enter opens — on BOTH click shapes, because the press already
        // selects and lands on every shape and the axis is one more thing the
        // press says. Written AFTER the fork, because every mutator above resets
        // the axis to the payload as it seats the focus (Selection::seat_focus),
        // and a press is one of the TWO routes that name a cell — the bound
        // editor's open is the other, writing behind its own selection write;
        // a focus reached by neither (the walk included, 2026-11-02) is
        // addressed at its payload. Read-only does not refuse
        // it: the axis is navigation, as the selection is, and the act it
        // addresses meets the lock at its own gate. The axis paints nothing
        // (2026-11-02, render.h's THE STATES), so it owes no damage.
        app.addressed_cell = cell;
    }
    // THE TOGGLE CLICK ENDS HERE: it has no double-tap meaning and no drag
    // to become, and its click has just committed whole — so it arms
    // NOTHING (an armed marker pending is plain by construction).
    // THE MODE REACHES THIS RETURN THROUGH `toggle`, and that is INTENDED
    // rather than tolerated (2026-08-18): while Add to selection stands, a
    // plain press is a ctrl press in every respect, so it must arm neither the
    // reposition DRAG nor the double tap's SEED — a marker cannot be dragged
    // and a flag editor cannot be double-tapped open while the mode is
    // accumulating a selection, exactly as neither can be under a held ctrl.
    // Turning the mode off restores both in the same press.
    if (toggle) return;
    // THE PLAIN ARM'S DOUBLE-TAP CONSUME, AT THIS PRESS (architect
    // 2026-11-21: "double tap the flag to open it"): a candidate for
    // the SAME index within the window and the slack opens the addressed
    // cell's editor, exactly as EDIT (bare Return) does on the focused marker
    // — the fork above already single-selected it, landed the playhead on it
    // and addressed the cell. ONE OPEN ROAD WITH EDIT'S: the same two opens
    // (enter_top_flag_edit / enter_iter_bound_edit), so the double tap's open
    // takes every editor's open as EDIT's does — THE MODAL-OPEN STOP
    // (stop_playback_for_modal_open, inside the opens; architect 2026-11-20,
    // "play should stop on editor open"), the chrome's editor over the
    // canvas. THE
    // GATES ARE READ LIVE AT THIS PRESS and refuse SILENTLY — the gesture
    // class's own answer, the one place this road parts from EDIT, whose
    // refusals card (the lock at the key gate, the subject at the arm) —
    // and a refused consume is still the double tap's second press, so it
    // arms nothing either (below). THE SILENT REFUSALS, re-checked
    // 2026-11-21, each refuse the drag the second press would otherwise arm
    // too (the crossing's own gates, on_motion), so the consume costs no
    // gesture: READ-ONLY, a locked tab, on any cell (authoring_locked
    // refuses the horizontal drag and the payload's value drag, the tab's
    // read-only bit a bound cell's); THE ITERATION LOCK on the W payload
    // (authoring_locked, both drags); A TIE FOLLOWER'S bound cell, the
    // open's own belt (value_drag_target refuses its value drag,
    // authoring_locked the horizontal drag under the lit mode). THE P
    // COLUMN'S PAYLOAD IS NO DOUBLE-TAP CELL AT ALL (marker_cell_double_taps:
    // no editor, and its horizontal drag, S+P and T+P with iterations dark,
    // acts), so a second press there is an ordinary press. THE OFF-HOME COLUMN DOES NOT REFUSE
    // (architect 2026-08-24): the payload editor edits a marker's VALUES and
    // never its position, so it is a member of the fifth ruled exception to
    // the home-view binding and opens in W+target too (the inventory is at
    // active_column_authoring_allowed, app_state.h).
    // A RECOGNIZED SECOND PRESS ARMS NOTHING AND SEEDS NOTHING, OPENED OR
    // REFUSED — A DOUBLE TAP IS NEVER A DRAG (the rule and its inventory at
    // DoubleClickSurface, app_state.h): the return ahead of the arm below is
    // what makes "nothing arms a marker drag after a double tap" structural
    // rather than policed — the architect's "not feel like I may
    // accidentally drag a marker sideways".
    //
    // AND THE CELL DECIDES WHICH EDITOR (every cell its own, 2026-09-05). The
    // seed carries which cell of the run the FIRST tap landed on
    // (MarkerCell): the flag box opens the payload editor, a bound cell its
    // bound editor, and a pair straddling a seam opens the one the first tap
    // named. The gates differ with them: the PAYLOAD editor keeps the LOCK
    // (the W column's alone), the BOUND editor read-only and the cell's own
    // eligibility (a cell that paints is eligible, and the open is a belt
    // behind that, the tie follower's included) on EITHER column; a
    // phase-reset bound cell's double tap authors a session-only render
    // parameter rather than content. Every open route opens fully SELECTED
    // (open-selected), so there is no tapped-glyph caret to seat.
    // THE EDITOR OPENS ON THE FIRST TAP'S CELL AND ADDRESSES IT: both opens
    // write the addressed cell themselves past their guards (the payload's
    // select seats it on the payload, Selection::seat_focus; the bound
    // editor writes its side), so after a pair straddling a seam the axis is
    // the cell the editor opened on, not the second press's.
    const bool double_click =
        dc_at_press.target == hit &&
        marker_cell_double_taps(app, dc_at_press.cell) &&
        double_tap_at(dc_at_press, DoubleClickSurface::Marker, at);
    if (double_click &&
        // THE LOCK, WITH THE BOUND CELLS CARVED OUT (architect 2026-09-10).
        // Read-only refuses every one of the marker-lane editors. The ITERATION
        // lock refuses the payload — it opens
        // over serialized content and pushes —
        // and ADMITS a bound cell, the
        // mode's own authoring surface, which is the keyboard's own delta at
        // iteration_lock_key_blocked (input_key_dispatch.cpp) written for the
        // pointer. Silent either way: a pointer gesture's non-event is its own
        // answer, and this surface does not card (the keys do).
        !active_view_state(app).read_only &&
        (!app.iteration_mode_enabled ||
         dc_at_press.cell == MarkerCell::Lower ||
         dc_at_press.cell == MarkerCell::Upper)) {
        switch (dc_at_press.cell) {
        case MarkerCell::Payload:
            // THE PAYLOAD AXIS OPENS THE WARP column's canonical-line editor.
            // A phase reset authors no payload line at all, so the P
            // column's payload is no double-tap cell (marker_cell_double_taps,
            // asked above): a Payload seed is the W column's here. (The
            // bare-Return arm makes the same fork, carding.)
            flag_editor.enter_top_flag_edit(hit);
            return;
        case MarkerCell::Lower:
        case MarkerCell::Upper:
            // A bound cell paints on EITHER column's eligible markers under
            // a lit mode (2026-09-09 — the phase-reset column's own hop
            // bracket), so the open takes the ACTIVE column and its own belts
            // re-ask the eligibility.
            flag_editor.enter_iter_bound_edit(app.active_markers_view, hit,
                                              dc_at_press.cell);
            return;
        }
    }
    if (double_click) return;
    // ARM THE PENDING — the drag the plain press may become (the crossing
    // begins it, its gates there) and the SEED its motionless
    // release owes. UNCONDITIONAL past the double tap's return above: even a
    // locked tab or an off-home column arms, because the release still seeds — only the DRAG is gated, at the
    // crossing (a locked tab still selects and lands; read-only protects the
    // authored musical content, and a selection is navigation).
    app.pending_marker_press = PendingMarkerPress{};
    app.pending_marker_press.active  = true;
    app.pending_marker_press.marker  = hit;
    app.pending_marker_press.press_x = at.rx;
    app.pending_marker_press.press_y = at.ry;
    // WHICH CELL THIS PRESS LANDED ON, resolved at the head and carried to
    // the seed at the motionless release AND to the VALUE DRAG at the
    // threshold crossing (2026-09-10), whose subject IS the cell. The
    // horizontal marker drag reads it nowhere: that gesture is the same
    // act from any cell.
    app.pending_marker_press.cell = cell;
}

// ARM THE ONE DEFERRED CLICK — the trim bar's ctrl bound set (the
// contract, and why it alone defers, is at PendingClickAct, app_state.h:
// its press IS the endcap drag's arm, the one click with genuine press
// ambiguity — every other click acts at the press, 2026-08-17). It writes the
// pending and does NOTHING ELSE: the act is the lift's,
// or the crossing's.
//
// THE ARM IS UNCONDITIONAL BY SHAPE. Every gate the set meets — the
// on-its-own-cap no-op, the partner wall, the degenerate-geometry returns —
// lives INSIDE the
// act and is therefore re-asked LIVE at the lift, which is the chrome lift's
// own rule: a gate may change under a held button and the LIFT decides.
// Nothing is carried but the press POINT: which bound the click writes is
// decided where the act runs, the end cap nearest the press's place on the
// painted columns
// (trim_bound_click, input_trim.cpp; architect 2026-11-10 — no clock is
// read, no hold meaning anything on the trim bar, architect 2026-11-21).
// THE POINT'S BASIS DOES NOT MOVE UNDER IT: the armed record is a member of
// the displayed-basis freeze (displayed_basis_frozen, app_state.h —
// architect 2026-09-24), because the lift and the crossing both convert the
// stored press_x through the displayed map, the crossing arming the trim drag
// at it too — so the gates are live and the aim's geometry is the epoch the
// user pressed in, like every other aimed press.
void GuiInputHandler::arm_pending_click_act(const GuiPointerPlace& at) {
    app.pending_click = PendingClickAct{};
    app.pending_click.kind     = PendingClickKind::TrimBoundSet;
    app.pending_click.press_x  = at.rx;
    app.pending_click.press_y  = at.ry;
}

// RUN THE ARMED ACT — the motionless lift's whole body. Its ONE caller is
// on_button_release (the THRESHOLD CROSSING runs its act inline instead,
// because there it is the drag's own prologue rather than a click — the fork
// is stated at that site).
//
// THE ACT RUNS ON THE ARMED SUBJECT — the PRESS COLUMN — and never on a re-hit
// at the release's coordinates (touch's down-point press, and the press point
// is what the user aimed at, sub-threshold travel being jitter).
//
// THE PENDING IS TAKEN BY VALUE so the caller can follow the release bodies'
// STANDING SHAPE — read the fields, DISARM, then act, so the act runs with no
// gesture live. The set writes viewport, trim and playhead state that other
// code reads through the live-gesture predicates, which is exactly what that
// shape exists for.
void GuiInputHandler::run_pending_click_act(PendingClickAct press) {
    if (press.kind != PendingClickKind::TrimBoundSet) return;
    // The barrel bound set — the END CAP NEAREST THE PRESS'S PLACE, the
    // act's own verdict (architect 2026-11-10) — WHOLE AND UNSPLIT:
    // set_trim_bound_at_click owns every refusal (a degenerate
    // audio/geometry state, a click exactly on its cap and the partner
    // wall, each of which writes
    // nothing, deselects nothing and stops nothing), the playback stop that sits
    // past those refusals, the write, the commit tail (the crossed
    // reset, the repaint and the target trigger; no playhead write) and the
    // setter's deselect.
    // Moving the act meant moving that unit, never a piece of it.
    (void)set_trim_bound_at_click(press.press_x);
}

// THE ROW TAP'S FIRST HALF: the highlight seats on the tapped row, the
// list's own seat per content (the RowTap door, input_ui_commands.cpp).
void GuiInputHandler::folder_overlay_highlight_row(int index) {
    switch (app.folder_overlay.owner) {
        case AppState::FolderOverlay::Owner::None:
            return;
        case AppState::FolderOverlay::Owner::Player:
            render_player.set_highlight(index);
            return;
        case AppState::FolderOverlay::Owner::ProjectPicker:
        case AppState::FolderOverlay::Owner::SettingsPage:
        case AppState::FolderOverlay::Owner::ValueList:
        case AppState::FolderOverlay::Owner::TrimPresets:
        case AppState::FolderOverlay::Owner::BpmForm:
            picker_set_highlight(index);
            return;
    }
}

// THE OPEN ACT (the row tap's own second half, the one road to it: no Enter
// reaches a folder-overlay row).
// Under the player a folder enters and a wav plays; under the project picker
// the row's project is reopened; under the settings page (2026-10-28) the
// page closes and the settings editor opens on the row's key, its entry the
// key's value (its Enter and Esc reopening the page on that row,
// handle_settings_editor_key),
// or the row of a key with a value list swaps that list in; under the value
// list (2026-10-25) the row's value is
// committed to the listed key and the settings page returns, seated on that
// key's row; under the trim presets list (2026-10-28 night) the row's preset
// becomes the active tab's trim, framed, and the list closes (architect
// 2026-11-19); under the BPM form
// (2026-10-29) the form closes and the line editor opens prefilled on the
// row's line (its Enter and Esc reopening the form on that row) — one body
// per content, which the row's tap reaches (the RowTap door,
// input_ui_commands.cpp, the one caller).
void GuiInputHandler::folder_overlay_open_row(int index) {
    switch (app.folder_overlay.owner) {
        case AppState::FolderOverlay::Owner::None:
            return;
        case AppState::FolderOverlay::Owner::Player:
            // The row's tap: its play leaves the scroll where the tap found
            // it (GuiRenderPlayer::play_wav's band seat).
            render_player.open_row(index, /*tapped=*/true);
            return;
        case AppState::FolderOverlay::Owner::ProjectPicker:
            open_project_commit(index);
            return;
        case AppState::FolderOverlay::Owner::SettingsPage:
            settings_page_commit(index);
            return;
        case AppState::FolderOverlay::Owner::ValueList:
            value_list_commit(index);
            return;
        case AppState::FolderOverlay::Owner::TrimPresets:
            trim_presets_apply(index);
            return;
        case AppState::FolderOverlay::Owner::BpmForm:
            bpm_form_commit(index);
            return;
    }
}

void GuiInputHandler::on_window_close() {
    // The window close (Android's Back, the one quit road) routes
    // through the unsaved-work dialog when dirty. END any
    // in-flight pointer
    // gesture before the prompt goes up: while the prompt is up the pointer
    // handlers swallow motion
    // and release, so a gesture left alive would commit on the next motion
    // if the user dismisses the prompt. ENDING IS COMMITTING (pointer
    // gestures have no cancel — the rule is at on_key's drag-modal statement
    // in input_handler.cpp): each gesture runs its own release body here.
    // finalize_active_drags is a no-op when nothing is live, so the clean and
    // non-gesture close paths are unaffected. A live editor text-selection
    // drag is finalized there too (collapsed to a caret, selection-only,
    // nothing to revert), so there is no motion-free interval where it would
    // swallow keys until a later pointer motion noticed the lost button.
    finalize_active_drags();
    // THE RENDER PLAYER, THE PICKER AND EVERY STANDING MODAL EDITOR GO
    // DOWN INSIDE request_close, not here: the close road owns those
    // steps for every road into it, so neither a mode
    // nor an editor — nor either overlay — is left standing under
    // the unsaved-work prompt.
    prompt.request_close(GuiCloseTarget::Exit);
}

// -- THE PAINTED SCRUB'S SHARED HELPERS (the score viewer's scrub below) ------
//
// Over the painter's published item (AppState::ModalDialogGeometry::scrub,
// the whole SCALE ITEM, read only through a stash that names the live
// score viewer session). The mapping between a place and a frame runs the
// knob's center from half a knob inside the trough's left end to half a
// knob inside its right (scrub_travel_x0 / _usable_span,
// app_state.h; render.h's scrub block, Arc's scale), the resting knob at
// its frame's exact place, a held one at the real place the pointer carries
// it to (architect 2026-11-15, the no-grid arc).

// -- THE SCORE VIEWER'S SCRUB (2026-10-26; the contract at the declaration,
//    input_handler.h), ON ITS TWO FACES (score_viewer.h's head), ONE RULE:
//    THE PICTURE FOLLOWS THE THUMB, THE SOUND WAITS FOR THE LIFT (architect
//    2026-10-27 ~19:45: "the picture follows the thumb, the sound waits for
//    the lift" — the waveform's playhead drag's own rule). THE THUMB DRAGS
//    FROM ANYWHERE ON THE ITEM (architect 2026-10-02, on "the thumb doesn't
//    drag"; GTK's warping slider, architect 2026-11-27): a press on the knob
//    takes it where it stands, the grab offset kept so it does not jump
//    under the pointer, a press anywhere else on the item jumps it to the
//    press's real place and the same press continues as the drag; the
//    motion CARRIES it (clamp_scrub_marker_x, the travel's one owner),
//    the painter drawing it at the carried center, a real place, while
//    armed. THE
//    PAGE UNDER THE CARRIED CENTER IS SHOWN LIVE, DISPLAY ONLY
//    (score_scrub_page_under, the one mapping per face; GuiScoreViewer::
//    display_page): at an off-thumb press and at every motion, nothing
//    seeked, nothing written — a press on the thumb takes
//    it at the shown page and shows nothing new. UNDER THE SOUNDTRACK THE
//    CLOCK'S ELAPSED TIME IS THE TIME THE DROP WOULD LAND AT (architect
//    2026-11-10; score_scrub_drop_frame, the lift's own derivation, which
//    the lift below and the painter both ask; every edge that moves that
//    answer damages the clock's rect, invalidate_scrub_clock), the cursor
//    untouched; the page road's cell
//    reads the shown page. On the page road the pages
//    are the steps (architect 2026-10-27: "the thumb follows the pen
//    continuously, the page under it changes in steps; the lift commits the
//    page under the thumb"); under the soundtrack the page is the one holding
//    the column's frame. THE LIFT COMMITS: on the page road the position
//    written once (write_page_position) where the shown page differs from the
//    page the press found, the thumb then resting at the shown page's column
//    (score_scrub_x_of) — the step; under the soundtrack THE SEEK AT THE LIFT
//    to the column the motion last painted the thumb at (architect
//    2026-10-26, "no scrubbing": audio jumping under the drag is not
//    helpful), the position written with it, the seek's page the page the
//    drag showed (the same column, the same frame, the same page), so
//    nothing changes at the drop. THE SOUND PAUSES WHILE THE SCRUB IS HELD
//    (architect 2026-10-26 ~23:00: "when I'm scrubbing, I would expect the
//    audio to stop playing because I'm no longer at the scrub position. And
//    then it wouldn't start playing until I commit by dropping the thumb"): a
//    LIVE transport is paused at the press (GuiScoreViewer::pause, the key
//    reading PLAY while held) and the lift PLAYS ON FROM THE DROPPED COLUMN
//    (GuiScoreViewer::play_from, architect 2026-10-27: the live seek's clamp,
//    never the PLAY key's end rule), so a drop at the range's end reaches
//    the natural end and rests there (architect 2026-10-26 ~23:55: "it stops
//    dead where it is"), never the PLAY key's replay from the start; a
//    motionless tap on the thumb of a live transport pauses at the press and
//    plays on from the pause's cursor at the lift, nothing seeked, a no-op in
//    effect. A HARD END COMMITS NOTHING on either face: the page the press
//    found is shown again, nothing written, seeked or played. NOTHING ELSE
//    MOVES THE PAGE UNDER A HELD SCRUB: the tick's page follow runs only
//    while LIVE, which the press ended, and the keyboard belongs to the
//    gesture (the score viewer's key gate, input_handler.cpp). THE SOUND'S
//    RULE IS EVERY SCRUB'S (architect 2026-10-26 ~23:15, the render
//    player's scrub taking it: "we should make them both the same"): the
//    render player's Material slider keeps it through the Scrub door
//    (GuiInputHandler::on_ui_command, input_ui_commands.cpp), its drop
//    resuming at the dropped frame (GuiRenderPlayer::resume_at); the picture
//    is the score's own. --


void GuiInputHandler::on_button_press(const GuiPointerPlace& at,
                                      GuiInputState mods) {
    const int x = at.x;
    const int y = at.y;
    // THE HELD BIT FIRST (AppState::pointer_button_held), so NOTHING HOVERS
    // UNDER A CONTACT (AppState::FaceFades): the walk below answers none, and
    // a marker the pen still hovered fades out from here (the pen's
    // HOVER_EXIT, a millisecond before its DOWN, already began that).
    app.pointer_button_held = mods.primary_button_held;
    walk_hover_face();
    // A DOUBLE TAP IS TWO CONSECUTIVE TAPS (the family at DoubleClickSurface,
    // app_state.h): snapshot the standing candidate and clear the shared field
    // here, so ANY intervening press — a veil's swallow, a press anywhere
    // else — breaks it. The consume checks below read this snapshot; each surface
    // then re-seeds its own fresh candidate at a motionless RELEASE (only the
    // release knows the press stayed a tap).
    // THE SEEDS ARE SPLIT ACROSS THE TWO EDGES on every surface, which is
    // unusual enough to state here: the press consumes against this
    // snapshot (it is gone by the release), while the seed written at the
    // lift carries the PRESS's place and stamp (pointer_press_ms, stamped
    // just below) beside the RELEASE's own stamp — the window's two tests
    // and the slack between the two presses, GestureDetector's measures
    // (double_tap_timeout_ms, app_state.h). The full reasoning is at the
    // marker's seed itself (on_button_release's marker-pending arm). One
    // closed point: the clear covers every press that consumes nothing,
    // without a clear scattered on each path, and it sits ABOVE every claim
    // and veil below.
    const DoubleClickCandidate dc_at_press = app.double_click;
    app.double_click = DoubleClickCandidate{};
    app.pointer_press_ms = monotonic_ms();

    // THE A/B AUDITION IS HANDS-OFF (architect 2026-10-28; the rule at
    // end_audition_for_press's declaration): a press on the canvas column
    // ends a standing act ABOVE EVERY CLAIM BELOW, so no claim can turn the
    // press into a gesture under a standing act. (The PLAY key is the
    // chrome's: its tap dispatches bare Space, or Shift+Space held, through
    // on_key, the two chords whose own dispatch forks on the act and takes
    // its stop side.)
    end_audition_for_press();

    // THE CONTACT THAT CAUGHT THE WAVEFORM'S FLING OR STRETCH IS NO TAP
    // (architect 2026-11-29; canvas_scroll.h's WHAT ENDS A FLING and INPUT
    // DURING A STRETCH, GuiInputHandler::catch_canvas_scroll): a stock list
    // swallows the click that stops it, so this press arms nothing and its
    // release finds nothing to run — a press on the rows that scroll with
    // the song, the one place a contact catches, above every claim.
    if (swallow_caught_press()) return;

    // THE MODALS' VEIL: while a question or the progress page stands (the
    // Material chrome's dialog, ModalSurface.java, which takes its own
    // answers) every press here is swallowed — the main page, the history
    // view and the score viewer's page under it alike. No key reaches a
    // prompt (on_key's gate).
    if (app.prompt.active || app.batch_progress.active) return;

    // THE OVERLAYS' VEIL (the render player, the picker in its five
    // contents — the project picker, the settings page, the value list, the
    // trim presets list, the BPM form — and the score viewer): each is the
    // Material chrome's, with its own rows, buttons and scrub
    // (PlayerSurface.java, PickerSettingsSurface.java, PresetsBpmSurface.java,
    // MainPageSurface.java's score row; their commands' doors at
    // on_ui_command), and EVERY PRESS THAT REACHES THE CANVAS WHILE ONE
    // STANDS IS CONSUMED — the score viewer's page among them, which takes
    // no gesture. The whole rule is stated at render_player_active and
    // picker_active (input_handler.h).
    if (app.render_player.active || app.picker.active ||
        app.score_viewer.active)
        return;

    // THE VEIL HAS NO EXCEPTION (architect 2026-08-13: "we can drop the Save
    // reach through"; 2026-10-25: "once I've done that pop-up modal, I can't
    // do anything else in the window behind it"): while an editor stands
    // every press here is consumed — every modifier, every surface: the trim
    // bar, the ruler, the marker lane (no press on another flag), the
    // waveform (no pan, scrub, placement, marker or strip drag) — and CLOSES
    // NOTHING. The editor's field, its keys and its way out are the Material
    // chrome's (EditorSurface.java, the system keyboard; the editor's
    // commands' doors at on_ui_command). It asks THE ONE PREDICATE for "a
    // keyboard-taking modal stands" (keyboard_modal_editor_active,
    // input_handler.h, whose declaration names its readers) rather than
    // spelling the editors again, so a new editor is veiled here by existing
    // rather than by an edit. EVERY EDITOR IS A PURE MODAL, the lane editors
    // (the flag editor, the iteration bound editor) with the line editors.
    if (keyboard_modal_editor_active()) return;

    if (app.loading || audio.total_frames() <= 0) return;
    const GuiRect area = waveform_area(app);
    const GuiRect top  = top_strip_area(app);
    // The waveform is the navigation surface, point_on_nav_surface
    // exactly — the canvas's interior where the waveform is painted
    // (2026-10-09): a press off it (the stereo divider) falls to the tail's
    // consumed nothing. `area` stays the coordinate origin.
    const bool inside_waveform = point_on_nav_surface(app, x, y);
    const bool inside_top = rect_contains(top, x, y);
    const bool ctrl = mods.ctrl;

    // Defensive: a second press during a drag is ignored (the button
    // should still be held down for a drag to exist).
    if (app.drag.active) return;
    if (app.trim_drag.active) return;
    // The region drag joins the pair (2026-08-12): a
    // live TOUCH region gesture holds no logical button, so a press arriving
    // mid-gesture would arm a second writer over the same state. Consumed
    // instead, the trim guard's own shape; the gesture ends by its own hooks
    // or the button-lost motion arm.
    if (app.region_drag.active) return;

    // THE `h` HISTORY MODE's pointer gate — the sibling of the on_key allowlist,
    // and the second and last of the mode's two gates.
    //
    // PLACED BELOW THE TWO ICON ROWS' CLAIMS ON PURPOSE. Those rows
    // dispatch their buttons as synthesized CHORDS through on_key, so they are
    // already covered by the keyboard gate — Save, Undo, Redo, Render and the
    // view pairs drop there exactly as their keys do, with no second membership to
    // keep in step — and letting them through here is what keeps that single
    // coverage true.
    // The double tap's SNAPSHOT is handed in because the mode has a double
    // tap of its own (the trim bar's framing) and this function's own field
    // was cleared at the top of the press; nothing else about the call is
    // special.
    if (app.history_mode.active &&
        handle_history_mode_press(at, mods, dc_at_press)) {
        return;
    }

    // Pointer authoring is home-view gated like the keyboard: the marker DRAG
    // never moves a warp flag in T+W — selecting and landing but MOVING
    // NOTHING, the one off-home state (the P column authors in both audio
    // views, 2026-10-12) — the crossing refusing the horizontal move there
    // (horizontal_flag_drag_refused, 2026-10-11). THE GATE LIVES AT THE
    // THRESHOLD CROSSING (2026-08-15), not at the press:
    // the press acts and arms unconditionally (its click is navigation and the
    // release still owes the seed), so the gate
    // sits where the drag actually begins (on_motion). The
    // click-playhead / region-drag family below is
    // navigation, not authoring, and stays view-independent.

    {
        // The marker hit, computed ONLY on the path that consumes it. The
        // marker is ONE pointer item, its FLAG BOX (hit_test_flag against
        // the painter's stash).
        // The TOP-STRIP hit feeds the plain and Ctrl marker-press branches,
        // both of which run the CLICK ACT AT THE PRESS (2026-08-17 — content
        // acts the moment its identity is certain; the acts are at
        // run_marker_click_act: plain = single-select + land + the double-click
        // consume-open, Ctrl = the individual membership toggle + land on the
        // resulting focus), so it is resolved once here — each lands on its
        // own focus.
        // The WAVEFORM never SELECTS a marker by HIT — a plain press splits by half
        // (upper: deselect-all + playhead placement + the pending click; lower:
        // the scanner scrub, which touches no selection at all) — so no marker
        // scan runs on the waveform at all. THE MARKER STEMS ARE
        // POINTER-INERT (architect 2026-08-12 — "I
        // definitely don't want to be concerned about accidentally touching a
        // marker"): the FLAG BOX is the marker's ONE pointer surface, in every
        // view, so a plain upper-half press over a stem column is the ordinary
        // placement press, stem or no stem — marker work happens in the
        // marker lane, and the waveform is purely trim / playhead / pan /
        // zoom. The stem still
        // PAINTS on every selected marker (2026-11-05: the selection
        // stem), a disabled one's too (2026-11-11).
        // The plain DRAG never selects markers either
        // (SELECTION FLOWS DOWNWARD ONLY, architect 2026-07-23 — a trim span
        // does not select its contents).
        // Trim bounds are grabbed by the trim bar's endcaps /
        // the inter-endcap bridge on a PLAIN trim-bar press (route_trim_bar_press
        // below) alone; a click over a stem on the waveform is an ordinary
        // waveform click. Resolved ONCE here, ahead of every branch that
        // consumes it: the ctrl arm, the plain arm, and the
        // empty-top-strip fallthrough (mh_index < 0 is what makes a spot EMPTY)
        // all read this one hit.
        int mh_index = -1;
        if (inside_top) mh_index = hit_test_flag(app, audio, at.rx, at.ry);

        // A top-strip gesture stops playback WHEN IT CLAIMS SOMETHING, never
        // merely because it landed in the strip (architect 2026-07-27). The
        // stop is the price of an authoring or a navigation act — a marker
        // select, a trim bound set, a trim-bar consume — and continuing audio
        // during authoring / text editing is the wrong default, so each of
        // those acts calls stop_playback_if_playing ITSELF at its own site.
        // THE MARKER'S STOP LEADS ITS CLICK ACT, which runs AT THE PRESS
        // (2026-08-17, run_marker_click_act), so a marker press stops on the
        // way down.
        // THE STOP IS INTENTIONAL, NOT POSITIONAL: a press that claims
        // NOTHING changes no state at all, so there is nothing for a stop to
        // protect and a live audition survives it. A claim that can still
        // REFUSE goes one step further (architect 2026-07-27): its stop sits
        // INSIDE the refusal gate, at the latest point before the mutation, so
        // a claimed-but-refused press (a bound set over a
        // degenerate audio/geometry state, on its own end cap or at its
        // partner wall)
        // is as playback-inert as an unclaimed one. That covers a ctrl press
        // off a flag and off the trim bar and the inter-lane gaps — all of
        // which end at an inert return below.
        // The plain presses on the EMPTY MARKER LANE, the ruler and the waveform
        // are PLACEMENT presses that stop nothing AT THE PRESS: each arms a
        // pending whose DEFERRED CLICK ACT (arm_placement_press for the
        // lanes, 2026-09-25; arm_nav_press for the waveform, 2026-08-12)
        // places the playhead at the lift,
        // and the stop is the PLACEMENT BODY's own
        // (place_playhead_at_click_column, architect 2026-10-06, the class at
        // stop_playback_if_playing's declaration), so a pan or a gutter click
        // stops nothing.

        // Clicks in iter/BPM mode route through the unified marker
        // hit-test below.

        // Only presses inside the waveform or the top strip do anything.
        if (!inside_waveform && !inside_top) return;

        // A CTRL PRESS — the S Pen's barrel, the pointer's one modifier —
        // splits by surface. On a top-strip MARKER it is the individual
        // membership toggle + land on the resulting focus (the marker claim
        // below); on the TRIM BAR it is the bound set (the claim below).
        // EVERYWHERE ELSE IT IS A CONSUMED NOTHING, stopping no playback: the
        // ruler, the marker lane's empty stretches and THE WAVEFORM (architect
        // 2026-10-30: the barrel tap there arms nothing — the one-finger ctrl
        // zoom is the touch road's, GuiTouchNavFrame::ctrl, and a motionless
        // ctrl press-release on the waveform commits nothing, as it always
        // did). It says nothing either: an unbound gesture is identified by
        // its silence (architect 2026-08-30).
        if (ctrl) {
            // Ctrl on a top-strip MARKER is the individual membership
            // toggle (architect 2026-07-23). It becomes no drag,
            // seeds/consumes no double-click,
            // opens no editor. Whether the toggle ADDED or REMOVED, the playhead lands
            // on the FOCUS the toggle leaves behind (architect 2026-07-28): an
            // ADD focuses the clicked
            // marker, a REMOVE of the focused member repairs the focus to the
            // largest remaining index, and a REMOVE of any other member leaves
            // the focus alone — so app.last_selected_marker is the one expression
            // for all three, and it is always a live member here (a non-empty
            // selection always carries a focus after either arm). Read-only
            // allowed
            // (selection + playhead are navigation).
            //
            // THE FLAG IS THE WHOLE SURFACE HERE — `inside_top` alone: a stem
            // stands ON the waveform, where no press resolves one
            // (2026-08-12). A markerless
            // top-strip ctrl press claims only the trim bar (the bound set,
            // next block) and is a strict no-op on every other lane — no-op in
            // the playback sense too, since only a CLAIM stops playback.
            if (inside_top && mh_index >= 0) {
                // THE PRESS ACTS (2026-08-17): the toggle, its stop and its land
                // are the CLICK, run here through the one
                // act owner (run_marker_click_act). A ctrl click has no
                // gesture to become and no double-click meaning, so nothing is
                // armed — the act's own modified-shape return.
                run_marker_click_act(mh_index, at, /*ctrl=*/true, dc_at_press);
                return;
            }
            // Markerless top-strip ctrl press: the TRIM BAR sets a trim bound
            // at the click (architect 2026-08-01, on the bar's whole rect;
            // THE END CAP NEAREST THE PEN, architect 2026-11-10 — below);
            // set_trim_bound_at_click moves that cap to the click — inward
            // from inside the trim, outward from outside it, a click on the
            // cap itself, or one that would land it on or past its partner,
            // a no-op; the click ADJUSTS the window that always
            // rests, it never creates one — and, being
            // a SETTER, deselects past its refusals. IT DOES NOT REFUSE A
            // READ-ONLY TAB: trim is view state, not authored content
            // (2026-08-07). EVERY other lane is a
            // strict no-op, falling through to the return below (the barrel
            // tap arms nothing there, architect 2026-10-30). The top icon row
            // was claimed far above and never reaches here.
            //
            // THE BAR'S PRESS RECT IS trim_bar_press_area (main.cpp) — the
            // exact rect the plain endcap/bar drags and the span-framing
            // double tap claim, so every trim press reads ONE accessor: the
            // lane's rows on the waveform area's columns, the panel's whole
            // width (the canvas edge to edge, 2026-11-19); a barrel press
            // outside it falls to the return below.
            if (inside_top) {
                const GuiRect trim_band = trim_bar_press_area(app);
                if (rect_contains(trim_band, x, y)) {
                    // THE PRESS ONLY ARMS — THE ONE SURVIVING DEFERRED CLICK
                    // (2026-08-17; contract at PendingClickAct, app_state.h —
                    // this press IS the endcap drag's arm, the genuine press
                    // ambiguity the deferral exists for): the bound set, its
                    // refusals, its stop, its commit tail and its deselect
                    // are the CLICK, and the click runs at the MOTIONLESS LIFT
                    // through the one act owner (run_pending_click_act), at
                    // the PRESS's place. A
                    // CROSSING runs that same set and then hands the gesture to
                    // the single-bound endcap drag on the bound it just wrote.
                    // THE BOUND IS THE NEAREST END CAP (architect 2026-11-10):
                    // whichever cap is nearest the press's place on the
                    // painted columns, a tie the
                    // begin's but right of both caps, where it is the
                    // end's, decided where the set runs (trim_bound_click,
                    // input_trim.cpp); a held press means nothing more than
                    // a tap.
                    // NO stop here, for the reason it was never here: the bound
                    // set has its own refusals (a degenerate audio/geometry
                    // state, a click on its own cap, the partner wall), and a
                    // refused click changes nothing, so there is nothing for a
                    // stop to protect. The stop lives INSIDE
                    // set_trim_bound_at_click, past every refusal and
                    // immediately ahead of the bound write.
                    arm_pending_click_act(at);
                    return;
                }
            }
            return;
        }

        // The plain press, under the PAN-PRIMARY vocabulary (architect
        // 2026-08-12; THE WAVEFORM'S TWO HALVES ONE SURFACE, 2026-08-13). On
        // the NAVIGATION SURFACE
        // — the WHOLE waveform and nothing else (2026-09-25) — a PLAIN
        // press is a PENDING CLICK (arm_nav_press): a motionless
        // release runs THE HALF'S OWN ACT as the DEFERRED CLICK ACT (upper =
        // the playhead placement, lower = the audition scrub), and a contact
        // crossing the slop is the touch layer's pan in either half before
        // this road sees a press (architect 2026-10-30; the region sweep is
        // the TRIM arm lamp's touch drag, begin_touch_region). On the two
        // PLACEMENT LANES — the RULER and the MARKER lane's empty stretches,
        // off the surface (2026-09-25) — a plain press is the PLACEMENT
        // PENDING (arm_placement_press): the motionless release places, a drag
        // does nothing. Neither ever SELECTS a marker. In the top strip a
        // plain TRIM-BAR press arms a trim endcap/bridge drag (claimed ahead
        // of the marker select); a marker click — its FLAG BOX, the marker's
        // one pointer item — is the whole selection interface, BOTH views:
        // plain click: single-select and LAND the playhead
        // on the marker, both AT
        // THE PRESS (2026-08-17 — content acts the moment its identity is
        // certain), the press also arming the pending that becomes the
        // reposition drag past the threshold. The individual membership
        // TOGGLE is Ctrl+click (the ctrl marker claim above; whether it adds
        // or removes it lands on the focus it leaves, an empty selection
        // landing nothing). The plain / ctrl land makes every such marker
        // click a land route alongside the Tab family and `c` (which
        // additionally recenter / re-zoom), and both land ON THEIR FOCUS
        // (architect 2026-07-28), so the playhead and the focused flag are
        // coincident before any subsequent drag or nudge — nothing is towed.

        if (inside_top) {
            // TOP-STRIP ONLY (the stems are pointer-inert, architect
            // 2026-08-12: a plain waveform press over a stem column falls
            // through to the waveform block below and is the placement press
            // there).
            //
            // The TRIM BAR (trim_bar_press_area) is trim's lane
            // and is claimed BEFORE the marker single-select. The canvas
            // column's lanes — the trim bar, the ruler (ruler_press_area)
            // and the marker lane (marker_lane_press_area), main.cpp's lane
            // table, each pressed on the waveform area's columns alone — are
            // disjoint y-bands, so
            // this contends with nothing: a marker-part press falls to the marker
            // handling below. The PLAIN press frames the trim where it is a
            // double tap's second (architect 2026-11-21), else records the
            // double tap's first half (TrimBarPressSeed; the lift decides)
            // and arms the cap/bridge drag every plain press takes where it
            // lands on one; a tap that never becomes a drag, held for any
            // length, is a CONSUMED NOTHING whose lift seeds the double tap;
            // the bound-set click
            // is the ctrl claim above. The plain press stops no playback: the
            // trim bar's stop belongs to the DRAG's first accepted bound change
            // (input_trim.cpp).
            // THE RULER BAND'S PLAIN PRESS IS THE PLACEMENT PENDING
            // (architect 2026-09-25: the ruler and the marker lane are off the
            // navigation surface — "out of both — we want
            // symmetry as much as possible"). The press arms ScrollDragState
            // (arm_placement_press) and does NOTHING ELSE; a motionless
            // release runs the deferred click act (deselect + playhead to the
            // column), and a drag that crosses the slop does nothing at all —
            // no pan, no zoom — but the head drag on the playhead's head.
            // No double-tap surface here: the span-framing one lives on the
            // TRIM lane, and the marker-create one on the MARKER lane's empty
            // stretches — the ruler seeds nothing.
            //
            // THE BAND IS EXACTLY ruler_press_area AND NOTHING BELOW IT (the
            // claim reads the press accessor and only it), ITS RECT ON BOTH
            // AXES: the lane's rows on the waveform area's columns (the
            // panel's whole width, 2026-11-19); anything beside them
            // would fall to the empty spot's consumed nothing below (the PLACEMENT LANES block, above
            // point_on_playhead_head). The `h` VIEW never reaches this arm —
            // its own gate armed the same pending with the mode's deferred
            // land far above.
            // ON THE PLAYHEAD'S HEAD AS PAINTED the same pending is THE HEAD
            // DRAG (architect 2026-10-09; point_on_playhead_head,
            // ScrollDragState::head_drag): past the slop every motion places
            // the playhead at the pointer's place. The flags rank first
            // (mh_index, the one hit above — a cue never stands in the ruler,
            // and the order is stated rather than left to geometry).
            {
                const GuiRect ruler = ruler_press_area(app);
                if (rect_contains(ruler, x, y)) {
                    arm_placement_press(
                        at, /*history=*/false, /*seed_empty_lane=*/false,
                        /*head_drag=*/mh_index < 0 &&
                            point_on_playhead_head(app, at.rx, at.ry));
                    return;
                }
            }
            const GuiRect trim_bar = trim_bar_press_area(app);
            const bool in_trim_bar = rect_contains(trim_bar, x, y);
            if (in_trim_bar) {
                // Plain trim-bar press. An endcap/bridge hit ARMS the trim drag
                // and commits nothing at the press: only the threshold crossing
                // begins it, and a quick MOTIONLESS release here runs NO act
                // at all — the consumed nothing stated in the paragraph below.
                // Armed IN EITHER TAB (2026-08-07; read-only does not reach
                // the bar, below). Either
                // way the trim bar CONSUMES the press — it never falls to the
                // marker handling.
                // A PLAIN TRIM-BAR TAP THAT NEVER BECOMES A DRAG IS A
                // CONSUMED NOTHING (architect 2026-07-30) but for the double
                // tap's seed its lift writes, however long it was held (the
                // bar has no long press, architect 2026-11-21); a
                // second tap inside the window frames the trim at its press.
                // The tap publishes nothing and stops nothing: a no-op click
                // must not stop an audition or destroy a selection. The drag
                // does both — it takes the setter's deselect
                // and the trim-mutation stop at its FIRST ACCEPTED bound change
                // (input_trim.cpp), which is where a trim commit actually happens.
                //
                // THE DOUBLE TAP FRAMES THE TRIM (architect 2026-11-21;
                // TrimBarPressSeed, the contract; the window's owner at
                // double_tap_timeout_ms, app_state.h): run_span_framing_command on
                // the whole bar — endcaps, body and bare trough alike, since
                // it frames rather than grabs — its test the one the `h`
                // view's own arm asks (double_tap_at). It is pure navigation,
                // allowed in read-only for that reason; no bound is touched,
                // and playhead and selection are untouched. It DIVERGES from
                // the bare `0` key, which only ever reaches the whole song
                // (and, from there, `c`); it frames a proper trim sub-window,
                // else the whole song. THE CONSUME ACTS AT THIS PRESS AND
                // ARMS NOTHING — A DOUBLE TAP IS NEVER A DRAG (the rule at
                // DoubleClickSurface): no pending trim drag, no held look, no
                // press record, so its lift is inert and no pending stands to
                // hold the staged viewport's promote under the new framing.
                // It seeds nothing (a consumed press never seeds).
                if (double_tap_at(dc_at_press, DoubleClickSurface::TrimBar,
                                  at)) {
                    run_span_framing_command();
                    return;
                }
                // THE DOUBLE TAP'S FIRST HALF: the press's place, which the
                // lift seeds if the press never became a drag
                // (on_button_release).
                app.trim_bar_press = TrimBarPressSeed{
                    .active = true, .press_x = at.rx, .press_y = at.ry};
                // READ-ONLY DOES NOT REACH THE TRIM BAR (architect
                // 2026-08-07): read-only protects the AUTHORED MUSICAL
                // CONTENT (the marker stores and the engine settings), while
                // trim is view state, no more locked than the viewport or the
                // zoom beside it in ViewState. So a locked tab arms the
                // endcap and bridge drags here exactly as a writable one
                // does, and route_trim_bar_press below carries no read-only
                // check. The full ruling is at read_only_key_blocked
                // (input_key_dispatch.cpp).
                route_trim_bar_press(at.rx, at.ry);
                return;
            }
            if (mh_index >= 0) {
                // THE MARKER CLICK ACTS AT THE PRESS (architect 2026-08-17:
                // CONTENT ACTS THE MOMENT ITS IDENTITY IS CERTAIN — a flag
                // press can only mean one thing). ONE act owner,
                // run_marker_click_act: the stop, the selection fork, the
                // land and the plain arm's double-tap open (architect
                // 2026-11-21), which otherwise
                // arms the pending that becomes the reposition drag past
                // the threshold. The drag's gates (the lock; the home view
                // through the value-drag posture) live at the crossing, never here: a
                // locked tab and an off-home column still select and still
                // land. The contract is at PendingMarkerPress (app_state.h).
                run_marker_click_act(mh_index, at, /*ctrl=*/false,
                                     dc_at_press);
            } else {
                // Empty top-strip spot — no marker flag under the point (the
                // trim bar already returned above; mh_index < 0 here).
                // ONE lane to test: the marker lane, pressed on the waveform
                // area's columns alone (marker_lane_press_area; the panel's
                // whole width, 2026-11-19).
                const GuiRect marker_lane = marker_lane_press_area(app);
                const bool in_flag_or_tri =
                    rect_contains(marker_lane, x, y);
                if (in_flag_or_tri) {
                    // The empty marker-lane stretch — a PLACEMENT SURFACE
                    // (architect 2026-09-25: the lanes are off the
                    // navigation surface). Plain by
                    // construction here: a ctrl press returned in its claim
                    // above. TWO acts:
                    // A DOUBLE TAP's second press (architect 2026-11-21; the
                    // window at double_tap_timeout_ms, app_state.h) creates a
                    // marker at the tapped place, SELECTS it and LANDS the
                    // playhead on it — THE DROP, the same bodies bare `s` and
                    // the Drop key run (create_marker_at_empty_lane: the drop
                    // itself single-selects and re-seats the playhead, so one
                    // body serves key and tap). THE CREATE RUNS AT THIS SECOND
                    // PRESS: the press spends itself on the create and arms NO
                    // pending, so it can never become a drag and motion after
                    // it is DEAD — the create is undoable, and undo is its
                    // recovery (a double tap is never a drag, the rule at
                    // DoubleClickSurface).
                    // Otherwise the press is the PLACEMENT PENDING
                    // (arm_placement_press): nothing at press, the deferred
                    // click act at a motionless release — WHICH ALSO SEEDS the
                    // EmptyLane candidate there (the release-side owner; a
                    // crossed press seeds nothing) — and NOTHING past the
                    // threshold: a drag on the lane does nothing.
                    // THE STOP IS THE PLACEMENT BODY'S, NOT THIS BRANCH'S
                    // (architect 2026-10-06): the deferred click act runs
                    // place_playhead_at_click_column, which stops a live play
                    // before it seats the playhead — the one stop on every
                    // pointer and touch placement, as on the waveform's upper
                    // half — so a double tap's first tap has already stopped
                    // any play by its second press. The press itself
                    // stops nothing (a crossed press leaves the play
                    // running); the audition scrub on the waveform's lower
                    // half keeps play-from-here.
                    if (double_tap_at(dc_at_press,
                                      DoubleClickSurface::EmptyLane, at)) {
                        create_marker_at_empty_lane(
                            at.rx - static_cast<double>(area.x));
                        return;
                    }
                    arm_placement_press(at, /*history=*/false,
                                        /*seed_empty_lane=*/true);
                    return;
                }
                // Every other empty top-strip spot: NOTHING AT ALL — no
                // playhead, no marker, no selection or region change, and no
                // stop of its own, because this press claimed nothing and the
                // stops all live at the claims; a standing A/B audition still
                // ends, as at every press, before any claim
                // (end_audition_for_press, the global A/B rule). That covers
                // any ground beside the trim bar, the ruler and the marker
                // lane in their rows (off the three press rects, main.cpp's
                // well_lane_press_rect; none on a full window, 2026-11-19),
                // the inter-lane gaps, and FLEXIBLE GAP 1 (the centering
                // rule's remainder, main.cpp's vertical rule; zero on every
                // window): inside top_strip_area but in no lane, so it falls
                // to exactly this return with no code of its own. A box under
                // the point is a marker hit and never reaches this branch.
                return;
            }
            return;
        }

        // Waveform-area press: marker-blind — the waveform resolves NO marker
        // on any press (the stems are pointer-inert, 2026-08-12, and
        // hit_test_flag runs only for top-strip presses), so a press over a
        // stem column is the ordinary press for its half. PLAIN ONLY here by
        // construction: a ctrl press returned in its claim above.
        //
        // THE TWO HALVES ARE ONE SURFACE (architect 2026-08-13: "the playhead
        // scrub is an outlier. We do everything
        // on lift the finger or on mouse up, but the playhead scrub, we do right
        // on mouse down. We should remove that"). BOTH halves arm the same
        // PENDING CLICK — nothing at press, a crossed press runs nothing (the
        // pan is the touch layer's, architect 2026-10-30: a waveform contact
        // past the slop is Nav before this road sees it) — and the HALF, read
        // once here and stashed on the
        // pending, picks which act a MOTIONLESS release runs: the UPPER half's
        // playhead placement or the LOWER half's audition scrub. That act is
        // the ONLY difference between the halves, two read honestly:
        // the placement also DESELECTS and MOVES THE CURSOR, while the scrub
        // act touches no selection and no cursor.
        //
        // WHAT THE LOWER HALF GAINS BY BEING A PENDING: for the press's whole
        // life it is a live pointer gesture like the upper half's — every
        // chord is swallowed and follow's scroll is paused — which is exactly
        // the symmetry the
        // ruling asked for and not a new rule of its own.
        arm_nav_press(at, /*history=*/false, /*seed_empty_lane=*/false,
                      /*scrub_release=*/waveform_lower_half(area, y));
    }
}

// "WHAT WOULD A PLAIN PRESS HERE DO IN THE LANES?" — THE ONE HIT THE HOVER
// READS (architect 2026-11-21): Places where it would arm the
// pending click whose motionless release runs run_nav_click_act — THE
// PLAYHEAD PLACED AT THE PLACE, OR ON THE WAVEFORM'S LOWER HALF PLAY STARTED
// FROM IT — the waveform's hover line's place test (walk_hover_line_on: the
// line shows "whenever a tap at the pen's place would move the playhead");
// Marker, with the hit cue's key, where it would run that flag's click (the
// marker's hover, AppState::FaceFades' THE MARKER'S FACE); None everywhere
// else. ONE ANSWER FOR THE LINE AND THE MARKER'S FACE: walk_hover_face asks
// it once and hands it to both, so the line's "no line over a marker" and
// the face's "this marker hovers" are one hit with one set of arguments.
// A MIRROR OF THE TWO PRESS ROUTERS' OWN TESTS, not a list of rectangles of
// its own: the routers interleave the double taps' consumes, the trim bar's
// seed and the marker's act-at-press with these tests, so they read no
// predicate of this shape, and factoring them to would touch every claim of
// the lane walk for no change in behavior. What it mirrors, past the main
// page's refusals (main_page_takes_press_at_pointer, its callers'), each a
// plain press:
//   on_button_press's lane walk — `inside_waveform` (point_on_nav_surface)
//   and `inside_top` (top_strip_area), the marker hit `mh_index` resolved for
//   the top strip alone (hit_test_flag's walk at the pointer's real place,
//   hit_test_flag_rect, whose rect carries the cue's key); in the top strip,
//   THE RULER BAND (ruler_press_area) arms the placement pending — on the
//   playhead's head as painted (point_on_playhead_head) the head drag
//   besides, whose motionless release is the same placement, so the whole
//   band is Places (architect 2026-11-21: the triangle has no
//   hover of its own, and the hover line and its triangle stand over the
//   head as over the rest of the ruler; a cue never stands in the ruler) —
//   THE TRIM BAR
//   (trim_bar_press_area) takes its own grab or framing, A FLAG (mh_index >=
//   0) its click at the press: Marker, THE EMPTY MARKER LANE
//   (marker_lane_press_area) the placement pending, every other top-strip
//   spot nothing; below the top strip THE WAVEFORM (inside_waveform) arms
//   arm_nav_press, both halves, and any other place nothing (the stereo
//   divider's rows among them: chrome is not waveform);
//   handle_history_mode_press, the `h` view's — the ruler band the same arm
//   on the same head term (Places),
// the trim bar its framing double tap alone, the
//   marker lane a diff flag's focus click (hit_test_flag >= 0: every item
//   acts, whatever its style) or the mode's placement pending on an empty
//   stretch, the waveform the mode's pending click (no scrub half there:
//   both halves land the playhead) — which answers every place as the live
//   walk does (a cue's rects stand on the marker lane's rows alone, so a
//   flag hit is in the lane in both), so ONE TEST SERVES BOTH VIEWS.
// THE LAMPS CHANGE NO ANSWER: a tap under TRIM or ADD SEL is the same click
// act (the sweeps are drags), ADD SEL forking only a press on a flag, which
// acts either way.
// ITS HITS READ THE STASHES AS PAINTED (the flag rects), so where the
// picture carries a chip under or from under a still pen (FOLLOW's
// scroll), the frame that first shows it there paints it at its old look
// and the next tick's walk turns it — one frame, about 22 ms, as for a card
// newly painted over the pen.
GuiInputHandler::PlainLanePress GuiInputHandler::plain_lane_press_at(
        const GuiPointerPlace& at) const {
    using Kind = PlainLanePress::Kind;
    const int x = at.x;
    const int y = at.y;
    if (rect_contains(top_strip_area(app), x, y)) {
        if (rect_contains(ruler_press_area(app), x, y))
            return PlainLanePress{Kind::Places};
        if (rect_contains(trim_bar_press_area(app), x, y))
            return PlainLanePress{};
        const FlagHitRect* flag = hit_test_flag_rect(app, at.rx, at.ry);
        if (flag != nullptr && flag->marker_index >= 0)
            return PlainLanePress{Kind::Marker, flag->key};
        return PlainLanePress{rect_contains(marker_lane_press_area(app), x, y)
                                  ? Kind::Places
                                  : Kind::None};
    }
    return PlainLanePress{point_on_nav_surface(app, x, y) ? Kind::Places
                                                         : Kind::None};
}

void GuiInputHandler::arm_region_drag_at(double anchor_x,
                                         const GuiPointerPlace& at) {
    app.region_drag = RegionDragState{};
    app.region_drag.active       = true;
    // THE ANCHOR IS AUTHORED HERE, at the one arm, from the press's REAL
    // PLACE on the strip: the whole source frame through the sweep's one
    // column->trim route (the field's declaration). No playhead is seated
    // (2026-11-07).
    app.region_drag.anchor_source_frame = sweep_trim_frame_at_x(anchor_x);
    app.region_drag.press_x      = at.rx;
    app.region_drag.press_y      = at.ry;
    // THIS ARM WRITES NOTHING ELSE: the trim is written by the motion path
    // from the first crossing on, and the trim bar and the canvas highlight,
    // the sweep's picture (RegionDragState, app_state.h), show each write as
    // it lands.
}

// THE ADD SEL SWEEP'S ARM (contract at the declaration): the record armed
// on its `select` former with the down's real place and the selection
// standing now.
void GuiInputHandler::arm_selection_sweep_at(double anchor_x,
                                             const GuiPointerPlace& at) {
    app.region_drag = RegionDragState{};
    app.region_drag.active        = true;
    app.region_drag.select        = true;
    app.region_drag.anchor_x      = anchor_x;
    app.region_drag.press_x       = at.rx;
    app.region_drag.press_y       = at.ry;
    // THE `h` VIEW'S ARM SNAPSHOTS THE VIEW'S OWN SELECTION (architect
    // 2026-11-27; RegionDragState::history): its set — a focus standing alone
    // counting as a selection of one, so a plain-tapped item stays in
    // (history_mode_selection_as_set) — and its focus, the base the sweep
    // adds to; never the live selection, which the view leaves untouched.
    if (app.history_mode.active) {
        app.region_drag.history       = true;
        app.region_drag.prior_members =
            history_mode_selection_as_set(app.history_mode);
        app.region_drag.prior_focus   = app.history_mode.focus;
        return;
    }
    app.region_drag.prior_members = app.selected_markers;
    app.region_drag.prior_focus   = app.last_selected_marker;
}

// THE ADD SEL SWEEP — THE MEMBERSHIP RULE (architect 2026-11-10:
// "add sel should allow sweep like trim"; "sweep is in waveform area only";
// "2 agree" — live membership; "disagree - include. they might be the
// target"; "make the last selected in sweep the selection/focus. that's what
// file managers do"). Asked at every motion past the shared gate, from the
// snapshot, so the result is a pure function of the down's place and the
// pen's:
//   * THE MEMBERS are the selection standing at the down (the snapshot,
//     RegionDragState::prior_members) UNION every marker of the ACTIVE
//     COLUMN (the store the marker click selects in, W or P) whose EXACT
//     PAINTED PLACE lies in the swept span — the CLOSED interval between
//     the down's real place and the pen's, either direction (architect
//     2026-11-15, the no-grid arc: the span is where the pen is, never the
//     pixels that hold it). PULLING BACK drops only what this sweep
//     added, never a prior member; the sweep ADDS ONLY (removal stays the
//     marker click's toggle). DISABLED MARKERS ARE INCLUDED ("they might be
//     the target"; a selected disabled marker stands the selection's stem
//     as an enabled one does, 2026-11-11).
//   * THE PLACE IS THE PAINTER'S (ON SCREEN IS AS PAINTED): the marker's
//     source frame through painted_x_of_source_frame_on_basis on the
//     ITEM basis over the displayed map (displayed_or_live_target_map,
//     item_viewport_basis) — the flag iterator's own number
//     (iterate_visible_flags_impl, render.cpp: the chip's apex, the stem's
//     center), so a marker whose stem stands inside the lit span is in, and
//     one past either edge of the waveform (a place outside [0, w], where
//     the pen's place is held) is never spanned.
//   * THE FOCUS is the last marker the sweep selected: the swept member that
//     was NOT a prior member nearest the pen's end of the span — rightward
//     (or on the down's place) the largest place, leftward the smallest — a
//     tie on one place taking the largest store index (the topmost chip, the
//     one a tap there grabs, hit_test_flag), re-seated as the span recomputes.
//     With no such member the focus is the prior one (or none).
//   * THE WRITE IS THE SELECTION MUTATOR'S (Selection::replace_selection, its
//     publish the damage), and only when the membership or the focus moved,
//     so a motion that spans no new mark republishes nothing.
//   * IN THE `h` VIEW (architect 2026-11-27: "The add to selection button in
//     history doesn't allow me to drag on the waveform to select multiple,
//     but it should."; RegionDragState::history) THE ITEMS ARE THE VIEW'S
//     DIFF ITEMS (HistoryMode::flags) and the selection the view's own, the
//     rule above unchanged over them: EVERY ITEM IS ELIGIBLE, removed, added
//     or changed alike, as every item is to the view's tap
//     (select_history_diff_flags_modified admits any item of the list); the
//     place is the same road on the same map and basis, the item's one frame
//     (HistoryDiffFlag::time_frame, a source frame like a marker's) being
//     what the diff lane's painter maps through the flag iterator
//     (render_history_diff_flags); the same closed span, the same focus and
//     tie rule over the list's ordinals. THE WRITE IS THE VIEW'S PAIR, as
//     the tap writes it: HistoryMode::selection and its focus, then the flag
//     cache refreshed (Viewport::refresh_flag_cache), whose fingerprint
//     carries the view's selection hash and whose `h` rebuild declares the
//     lane and the waveform whole (the stems' damage). NOTHING ELSE IS
//     WRITTEN: no store, no live selection, no undo entry, no dirty mark —
//     the view's selection is session scratch, as its tap's is. THE SWEEP'S
//     PICTURE is the stems appearing AND THE CANVAS HIGHLIGHT on the swept
//     span while the pointer is down (architect 2026-11-12: "the add selection
//     relies on the marker stems, which are dark in color, and they don't
//     show exactly the bound that's being swept"; RegionDragState's head,
//     sweep_highlight_columns), on this same span, so a marker is selected iff
//     its stem's center is lit. The playhead and playback wait for the lift
//     (commit_region_sweep), which takes the highlight away.
void GuiInputHandler::apply_selection_sweep_to(double pen_x) {
    RegionDragState& d = app.region_drag;
    // THE HIGHLIGHT'S MOVING END FIRST (RegionDragState::pen_x; the span's
    // one owner sweep_highlight_columns, app_state.h), ahead of the membership
    // and its early return, with the damage its move owes on the canvas's
    // rows (canvas_sink.h's damage contract): at the first crossing the
    // whole new span, after it the stretch from the old pen place to the
    // new — the anchor fixed, that stretch holds the two spans' symmetric
    // difference — as THE HULL of its real edges (render.h's hull: the
    // pixels the highlight's two edges partly cover are in it). A motion
    // that does not move the place damages nothing.
    if (pen_x != d.pen_x) {
        const GuiRect area = waveform_area(app);
        const double from = d.pen_x < 0.0 ? d.anchor_x : d.pen_x;
        const double dlo  = std::min(from, pen_x);
        const double dhi  = std::max(from, pen_x);
        d.pen_x = pen_x;
        viewport.invalidate_rect(hull(GuiRectF{
            static_cast<double>(area.x) + dlo, static_cast<double>(area.y),
            dhi - dlo, static_cast<double>(area.h)}));
    }
    const ItemViewportBasis basis = item_viewport_basis(app, audio);
    if (basis.spp <= 0.0) return;
    const std::vector<WarpFrameMapSegment>& dmap =
        displayed_or_live_target_map(app, audio);
    const double lo = std::min(d.anchor_x, pen_x);
    const double hi = std::max(d.anchor_x, pen_x);
    const bool leftward = pen_x < d.anchor_x;
    std::set<int> members = d.prior_members;
    int    swept_focus = -1;
    double focus_x     = 0.0;
    const std::vector<HistoryDiffFlag>& items = app.history_mode.flags;
    const int n = d.history ? static_cast<int>(items.size())
                            : active_marker_count(app);
    for (int i = 0; i < n; ++i) {
        const int64_t frame =
            d.history ? items[static_cast<std::size_t>(i)].time_frame
                      : active_marker_time_frame(app, i);
        const double c = painted_x_of_source_frame_on_basis(
            app, audio, static_cast<double>(frame),
            dmap, basis.vp_start, basis.spp, basis.lattice_origin);
        if (c < lo || c > hi) continue;
        members.insert(i);
        if (d.prior_members.count(i)) continue;
        // Ascending i, so a tie replaces: the largest index on one place.
        if (swept_focus < 0 || (leftward ? c <= focus_x : c >= focus_x)) {
            swept_focus = i;
            focus_x     = c;
        }
    }
    d.swept_focus = swept_focus;
    const int focus = swept_focus >= 0 ? swept_focus : d.prior_focus;
    if (d.history) {
        AppState::HistoryMode& mode = app.history_mode;
        if (members == mode.selection && focus == mode.focus) return;
        mode.selection = std::move(members);
        mode.focus     = focus;
        viewport.refresh_flag_cache();
        return;
    }
    if (members == app.selected_markers && focus == app.last_selected_marker)
        return;
    selection.replace_selection(std::move(members), focus);
}

// THE SWEEP'S ONE END OWNER (contract at the declaration). Every end path calls
// it — the clean release, on_motion's button-lost arm, the touch hook's end and
// the force-end finalizer — so the disarm and the commit cannot fork. BOTH
// FORMERS END HERE (the ADD SEL sweep's arm below the disarm).
//
// SELF-GUARDED, so the touch hooks' refused-begin streams and the force-end's
// unconditional call are all free.
void GuiInputHandler::commit_region_sweep() {
    if (!app.region_drag.active) return;
    // THE HIGHLIGHT GOES AT THE END (architect 2026-11-12: shown only while
    // the sweep's pointer is down): its standing rect damaged BEFORE the
    // record resets, both formers, read through its one owner
    // (sweep_highlight_rect) while the record still answers it.
    viewport.invalidate_rect(sweep_highlight_rect(app, audio));
    const bool wrote = app.region_drag.wrote_trim;
    // THE SWEPT LOOK — the moving end's cap in `selected_fill`, both caps
    // showing — ENDS WITH A SWEEP THAT WROTE (trim_bar_look's `swept`,
    // app_state.h; architect 2026-11-20): its edge damages the
    // trim lane here, whatever the commit tail below damages.
    if (wrote && !app.region_drag.select)
        viewport.invalidate_rect(top_trim_row_area(app));
    const bool moved = app.region_drag.moved;
    const bool select = app.region_drag.select;
    const bool history = app.region_drag.history;
    const int swept_focus = app.region_drag.swept_focus;
    app.region_drag = RegionDragState{};
    if (select) {
        // THE ADD SEL SWEEP IS A ONE-SHOT, TRIM'S RULE (architect 2026-11-10:
        // "drag once, it's spent"): a sweep that MOVED past the
        // slop puts ADD SEL out, whatever it spanned — a refused or gutter
        // begin arms nothing and never reaches here, the lamp lit. Its off
        // edge damages the lamp's bottom icon row face in this frame,
        // as bare `k`
        // does. This also ends the lamp's sticky-ctrl click posture (the
        // ruling's accepted consequence: press it again to keep adding).
        if (moved && app.add_to_selection) {
            app.add_to_selection = false;
        }
        // IN THE `h` VIEW THE LANDING IS THE VIEW TAP'S OWN (architect
        // 2026-11-27; select_history_diff_flags_modified's tail): the
        // focused item's one frame through the movement owner's domain form,
        // under the same "a member this sweep added" condition — and no
        // playback stop, the view having no playback, as its tap stops none.
        if (history) {
            if (swept_focus >= 0 && app.history_mode.focus >= 0) {
                land_playhead_on_domain_frame(
                    app, audio, viewport,
                    history_diff_flag_landing_domain_frame(
                        app, audio,
                        app.history_mode.flags[static_cast<std::size_t>(
                            app.history_mode.focus)]));
            }
            return;
        }
        // THE PLAYHEAD LANDS ON THE FOCUS AT THE LIFT, the way a marker click
        // lands it (the playhead is the focus's one mark), behind the click's
        // own playback stop — and only where the span holds a member this
        // sweep added: a sweep that selected nothing moves neither focus nor
        // playhead and stops nothing. The membership was written per motion,
        // so nothing selection-shaped is owed here.
        if (swept_focus >= 0 && app.last_selected_marker >= 0) {
            playback_lifecycle.stop_playback_if_playing();
            land_playhead_on_marker(app, audio, viewport,
                                    app.last_selected_marker);
        }
        return;
    }
    // A COMMITTED SWEEP PUTS THE TRIM ARM LAMP OUT (architect 2026-11-07;
    // AppState::trim_armed): a sweep that moved past the slop is
    // the act the lamp armed, whatever it wrote — the coincident stroke's
    // reset to the whole song included. A begin that never moved (a refused
    // or gutter begin arms nothing and never reaches here) leaves it lit.
    if (moved && app.trim_armed) set_trim_armed(false);
    // THE COMMIT TAIL IS THE ENDCAP DRAG'S, verbatim and for its own reason:
    // auto_clear_crossed_trim, the repaint, the target-render trigger — at the
    // end only. NO PLAYHEAD WRITE, at the end or before it (architect
    // 2026-11-07, the rule at the head of input_trim.cpp).
    //
    // AND THAT TAIL IS WHERE THE SWEEP'S DEGENERATE CASE IS ANSWERED (architect
    // 2026-08-19: the sweep has no minimum width): a stroke that ends
    // where it began rests begin == end, which auto_clear_crossed_trim's
    // `end <= begin` compare resets to the WHOLE SONG — the endcap drag's own
    // escape, made global by pointing the sweep at it rather than by copying it
    // (the rule at auto_clear_crossed_trim, input_trim.cpp). So the shared tail
    // is not merely convenient here; it is the sweep's whole answer to a
    // collapsed span, and nothing in this function tests a width.
    //
    // A sweep that WROTE NOTHING owes none of THAT TAIL: a motionless
    // press-release and a stroke refused by degenerate geometry end here with
    // the trim exactly as they found it, so no render triggers behind them.
    if (wrote) commit_trim_mutation();
}

// ARM THE NAVIGATION SURFACE'S PLAIN PRESS — the pending click (contract at
// ScrollDragState, app_state.h). The press records its point and its surface
// facts and does NOTHING ELSE: no playhead, no deselect, no hide, NO SCRUB —
// nothing pops at press. The three surface
// facts are the press's, because only the press knows where it landed:
// `history` marks the `h` view's arm (the deferred act is the mode's land);
// `seed_empty_lane` marks the marker lane's empty stretch (the motionless
// release seeds the marker-create double-click candidate beside its click
// act); `scrub_release` marks the waveform's LOWER half (the motionless
// release runs the audition scrub instead of the placement — 2026-08-13). The
// three are mutually exclusive by geometry: a lane is not the waveform, and
// the `h` view has no scrub half.
void GuiInputHandler::arm_nav_press(const GuiPointerPlace& at, bool history,
                                    bool seed_empty_lane, bool scrub_release) {
    app.scroll_drag = ScrollDragState{};
    app.scroll_drag.active          = true;
    app.scroll_drag.press_x         = at.rx;
    app.scroll_drag.press_y         = at.ry;
    app.scroll_drag.history         = history;
    app.scroll_drag.seed_empty_lane = seed_empty_lane;
    app.scroll_drag.scrub_release   = scrub_release;
}

// ARM A PLACEMENT LANE'S PRESS (architect 2026-09-25: the ruler and the marker
// lane left the navigation surface) — the same pending, the click act and the
// seed unchanged; a crossed press is the no-op every pending's crossing is
// (architect 2026-10-30, on_motion's branch), so a lane's only drag is the
// head drag. FOUR CALLERS: the live router's ruler
// and its empty marker-lane stretch (the one that seeds), and the `h` view's
// router's ruler and empty lane stretch. `head_drag` (architect 2026-10-09)
// is the two rulers' alone, true where the plain press landed on
// the playhead's head as painted (point_on_playhead_head): the lanes' one
// drag, the playhead riding the pointer past the slop
// (ScrollDragState::head_drag).
void GuiInputHandler::arm_placement_press(const GuiPointerPlace& at,
                                          bool history,
                                          bool seed_empty_lane,
                                          bool head_drag) {
    arm_nav_press(at, history, seed_empty_lane, /*scrub_release=*/false);
    app.scroll_drag.head_drag = head_drag;
}

// THE DEFERRED CLICK ACT — what a motionless navigation-surface press does at
// its RELEASE (2026-08-12: the press cannot know it is a click until the
// release says so, and a pan must move no playhead and clear nothing). Runs
// at the PRESS's place — sub-threshold travel is jitter, and the
// press point is what the user aimed at. A live play is stopped HERE, inside
// the placement body, never at the press (the press touched nothing, so a
// pan or a gutter click leaves the play running; architect 2026-10-06).
//   LIVE arm: deselect-all, then the placement body — playhead to the column,
//   the play stopped first (place_playhead_at_click_column).
//   The placement writes through the movement owner move_playhead_to, which
//   ends an A/B audition (a placement moves the playhead's position in the
//   music). A GUTTER column deselects and seats nothing.
//   `h`-VIEW arm: the mode's land — clear the mode focus + selection (the
//   pair clearer, the deselect's mode analog; store selection untouched),
//   then the same placement body, through the same movement owner.
//   The empty-lane and ruler
//   stretches take this too — PLACEMENT SURFACES (2026-09-25), this act
//   their one click act (arm_placement_press) — so a click on the waveform's upper half
//   or on either lane moves the playhead, in the view as outside it.
//   SCRUB arm (2026-08-13, the waveform's LOWER half): ONE scrub act at the
//   press column and NOTHING ELSE, at the release so that nothing on this
//   surface pops at a press. It is deliberately the FIRST arm and returns
//   ahead of the
//   other two: the scrub selects nothing and moves no cursor, which is the
//   halves' ONE difference (two, read honestly — the
//   omissions are the second). It cannot coincide with the `h` arm (that view
//   has no scrub half), and the scrub's own gutter no-op lives inside
//   scrub_press_at.
// NO SWEEP ARM on any path — the sweep is the TRIM arm lamp's touch drag
// (begin_touch_region), and a click is not a drag. A tap under the lit lamp
// is this same act, the lamp staying lit (architect 2026-11-07).
void GuiInputHandler::run_nav_click_act(double press_x, bool history,
                                        bool scrub_release, bool head_drag) {
    const GuiRect area = waveform_area(app);
    if (scrub_release) {
        scrub_press_at(press_x - static_cast<double>(area.x));
        return;
    }
    if (history) {
        if (clear_history_mode_focus(app.history_mode)) {
            // A discrete command: full-window damage for the face swap, the
            // mode's placement-press shape.
            viewport.invalidate_all();
            // The stems leave with the focus in this event (paint_marker_stems'
            // ONE-STATE RULE, 2026-11-05), before the playhead moves.
            viewport.refresh_flag_cache();
        }
        place_playhead_at_click_column(press_x - static_cast<double>(area.x),
                                       head_drag);
        return;
    }
    selection.clear_selection();
    place_playhead_at_click_column(press_x - static_cast<double>(area.x),
                                   head_drag);
}

void GuiInputHandler::place_playhead_at_click_column(double click_rel_x,
                                                     bool head_drag) {
    // THE PLACEMENT PRESS'S PLAYHEAD HALF — the column-to-cursor recipe alone,
    // with no selection in it, so the `h` history mode can seat a playhead by
    // exactly the arithmetic and exactly the playback regime the live click
    // uses (run_nav_click_act's mode arm clears the MODE's focus where the
    // live arm clears the store selection). A gutter column seats nothing.
    // THE CLICK FAMILY'S ONE ROAD (playhead_landing_at_click_x, app_state.h;
    // the waveform's hover line reads it too), the gutter refusal and
    // the clamp below its own.
    const std::optional<int64_t> landing =
        playhead_landing_at_click_x(app, audio, click_rel_x);
    if (!landing) return;
    // Clamp the click place's frame into the live domain: move_playhead_to
    // clamps internally, but the clamp here stays required because the
    // conversion reads ItemViewportBasis::spp, the PAINTED item epoch, which
    // can extend past the CURRENT live domain — a resize or a target-domain
    // contraction after the last item commit leaves the lagging painted
    // basis's last column computing to domain_total or beyond, one past
    // [0, domain_total-1], which the display-state validator would clear
    // wholesale. THE COLUMN CONVERTS ON THE PAINTED VIEWPORT, the item basis
    // (playhead_frame_at_click_x; architect 2026-09-24, strictly as
    // painted): the playhead seats at the frame the clicked pixels showed even
    // while a viewport job in flight has moved the live viewport ahead of
    // them; cold, the live viewport by the basis's own contract.
    const int64_t sample = *landing;
    // A POINTER OR TOUCH PLACEMENT STOPS A LIVE PLAY (architect 2026-10-06; the
    // class is stated at stop_playback_if_playing's declaration): past the
    // gutter refusal above and ahead of the first write, so a click that seats
    // nothing stops nothing. This is the ONE site for every placement route,
    // the click act's (the sweep seats no playhead, architect 2026-11-07;
    // its stop is the trim write's own).
    playback_lifecycle.stop_playback_if_playing();
    // THE MOVEMENT OWNER, IN THE SHAPE THE ACT'S CADENCE ASKS (architect
    // 2026-11-16, the beats): a click is discrete and takes move_playhead_to
    // and its whole-area damage; THE RULER HEAD'S DRAG runs this act at
    // every motion (`head_drag`; ScrollDragState::head_drag) and takes the
    // owner's drag entry — the same movement, the playhead's own narrow
    // damage where the camera stood (Viewport::drag_playhead_to).
    if (head_drag) viewport.drag_playhead_to(sample);
    else           viewport.move_playhead_to(sample);
}

void GuiInputHandler::create_marker_at_empty_lane(double click_rel_x) {
    // The empty marker lane's double tap (architect 2026-11-21: the
    // third of the three double taps), AT THE SECOND PRESS — a
    // recognized second press acts immediately; its one caller is the lane's
    // consume in on_button_press, which passes the press's real place and
    // arms nothing after the create.
    // CREATE the marker, SELECT it, LAND the playhead on it — THE DROP,
    // ONE ROAD WITH THE KEY'S: in the W column
    // the copy-previous drop (drop_copy_previous_at_playhead, the previous
    // owner's value), in the P column the lead-in reset
    // (drop_phase_reset_lead_in_at_playhead, kN/2 output samples before the
    // playhead in either audio view) — the two bodies bare `s` and the Drop
    // key run, so every rule the drop owns lives there and holds here with
    // nothing restated: the warp coincidence refusal, the phase resets'
    // anything-goes, the painted edge, the stop (a drop is a marker
    // mutation), ADD SEL's spend (selection_consumed), the single-select and
    // the playhead's re-seat. The gates in front are the key's, answered
    // SILENTLY where the key cards (the pointer's non-event): the lock and
    // the home view. Place the playhead at the tapped place first — the
    // first tap's deferred click act already moved it there at its lift, so
    // this re-seats it at the second press's own place, inside the slack of
    // the first. The standing _at_playhead drops then author at that
    // playhead, taking the full create path (walls, undo, selection, and the
    // movement the drop's own playhead seat carries).
    // The placement converts on the PAINTED viewport, the item basis
    // (playhead_frame_at_click_x; architect 2026-09-24, strictly as
    // painted), so the drop below authors at the place the double tap
    // pressed on screen; cold, the live viewport by the basis's own contract
    // — the click family's one road (playhead_landing_at_click_x), whose
    // gutter refusal is this act's first. The drops themselves convert no
    // column: they author at the playhead's frame.
    const std::optional<int64_t> landing =
        playhead_landing_at_click_x(app, audio, click_rel_x);
    if (!landing) return;
    // THE LOCK, both reasons (authoring_locked, app_state.h): a drop is
    // authored content on a read-only tab and an undo entry under a lit grid
    // iterations lamp, and the iteration lock admits no drop at all. Silent,
    // as the read-only half has always been here — the pointer's non-event is
    // its answer.
    if (authoring_locked(app)) return;
    if (!active_column_authoring_allowed(app)) return;
    viewport.move_playhead_to(*landing);
    // active_column_authoring_allowed admits W only in source view (warp
    // drops legal there alone) and P in both audio views (S+P and T+P, each
    // with the lead-in, architect 2026-10-12), so the
    // view dispatch below needs no extra audio-view guard on either column.
    // The drops' reason channel carries up to two refusals. THE OCCUPIED
    // PLACE (architect 2026-11-11, the drop coincidence rule;
    // kMarkerDropOccupiedCard) is the W column's alone: a marker coinciding
    // with the clicked place (under one millisecond, the parser's predicate,
    // 2026-11-17) paints its cue over that place (the millisecond is under
    // two px at every zoom, inside the chip), so the press is ordinarily the
    // cue's and not the empty lane's. The P column has none (anything goes,
    // architect 2026-11-17): a second double tap where the first just
    // dropped drops a second reset there. THE OFF-EDGE
    // REFUSAL (kMarkerDropOffEdgeCard) this road meets in ONE PLACE on the W
    // column (architect 2026-11-15, the no-grid arc: the playhead was just
    // seated on the frame under the pen's real place): a double tap in the
    // strip's last half px at the right wall seats the playhead in the song's
    // last half-column, where no marker paints, and the drop there is
    // refused on its card; on the P column the lead-in lies further left
    // still. Whatever comes back is raised, the channel's contract.
    const GuiOpRefusal refusal =
        app.active_markers_view == 'P'
            ? phase_resets.drop_phase_reset_lead_in_at_playhead()
            : warpops.drop_copy_previous_at_playhead();
    if (refusal)
        notifications.notify(AppState::NotificationClass::Normal, *refusal);
}

// `mods` HAS ONE READER, the tooltip's held bit at the top. No button is
// named: the touch translation's press is the one the core delivers
// (architect 2026-10-30). THE LIFT'S PLACE HAS NO READER: every lift
// resolves at its press's place (the click acts and the double tap's seeds,
// whose slack GestureDetector measures between the two presses).
void GuiInputHandler::on_button_release(const GuiPointerPlace& /*at*/,
                                        GuiInputState mods) {
    // THE HELD BIT, above every return: the platform's own answer with this
    // release (the release reads up), so the hovers' gate may admit again
    // (AppState::pointer_button_held).
    app.pointer_button_held = mods.primary_button_held;
    // THE TRIM BAR'S LIFTED PART STARTS OVER WITH EVERY RELEASE, above every
    // return (AppState::TrimBarHover's `lifted`): only the bar's own grab
    // arms below write it, so the pen latch's arm after any other lift
    // installs none; a lift's pending answer ends here too (none can stand at a
    // release: the press before it came through a leave, which ends it).
    app.trim_bar_hover.lifted       = TrimBarPart::None;
    app.trim_bar_hover.lift_pending = false;
    // THE MODALS' VEIL, the press's mirror: under a question or the
    // progress page every lift is consumed.
    if (app.prompt.active || app.batch_progress.active) return;
    // THE OVERLAYS' VEIL, the press block's mirror (the render player, the
    // picker's contents and the score viewer): every lift consumed.
    if (app.render_player.active || app.picker.active ||
        app.score_viewer.active)
        return;
    if (text_editor::is_active(app.settings_editor)) return;

    // THE TRIM BAR'S DOUBLE TAP'S SEED, resolved here for every release
    // (architect 2026-11-21; the contract at TrimBarPressSeed,
    // app_state.h). THE BAR HAS NO LONG PRESS: no clock is read, so a press
    // held for any length lifts as a tap. THE SEED FOLLOWS THE MARKER'S RULE
    // (PendingMarkerPress's seed, below): a lift that never became a drag is
    // a first tap — the record still standing (on_motion drops it at the drag
    // gate, the bar's and the flag's) and no trim drag gone live — wherever
    // inside the gate it lifts. The seed stands at the PRESS's place, the
    // marker's choice and reason (press-to-press pairing; the touch layer's
    // release carries the finger's last position), with the press's stamp and
    // this lift's, the window's two tests. Nothing here returns: the lift falls
    // through to the pending's disarm below, the consumed nothing a trim-bar
    // tap has always been. The record is consumed either way.
    {
        const TrimBarPressSeed seed = app.trim_bar_press;
        app.trim_bar_press = TrimBarPressSeed{};
        if (seed.active && !app.trim_drag.active) {
            app.double_click = DoubleClickCandidate{
                .surface  = DoubleClickSurface::TrimBar,
                .time_ms  = monotonic_ms(),
                .press_ms = app.pointer_press_ms,
                .press_x  = seed.press_x, .press_y = seed.press_y,
                .target   = -1};
        }
    }

    if (app.scroll_drag.active) {
        // The pending press resolves at its release (contract at
        // ScrollDragState, app_state.h). A MOVED press was no click and began
        // nothing, so it owes nothing: no act — the head drag's included
        // (2026-10-09), its every motion past the slop having run the act
        // already, so its lift ends it where the last motion placed it.
        // A MOTIONLESS press is THE DEFERRED CLICK — run_nav_click_act at the
        // press column, running THE PRESSED HALF'S OWN ACT: the upper half's
        // placement (deselect / mode-land, play stop, playhead)
        // or the lower half's audition SCRUB (2026-08-13),
        // plus the EmptyLane double tap's seed when the press was the marker
        // lane's empty stretch (release-side seeding: only
        // the release knows it stayed a tap). THE ACT IS PRESS-TIME: a
        // plain-armed press runs its act even with ctrl down at the release
        // (press-time modifiers arm the act — the statement at
        // AppState::ChromePress, THE RULE'S SCOPE; architect 2026-10-30).
        const bool moved     = app.scroll_drag.moved;
        const bool history   = app.scroll_drag.history;
        const bool seed_lane = app.scroll_drag.seed_empty_lane;
        const bool scrub     = app.scroll_drag.scrub_release;
        const double press_x = app.scroll_drag.press_x;
        const double press_y = app.scroll_drag.press_y;
        app.scroll_drag = ScrollDragState{};
        if (moved) return;
        run_nav_click_act(press_x, history, scrub, /*head_drag=*/false);
        // The lane's seed at the PRESS's place with both stamps, the marker's
        // seed's shape (GestureDetector's slop is DOWN to DOWN;
        // double_tap_timeout_ms, app_state.h).
        if (seed_lane) {
            app.double_click = DoubleClickCandidate{
                .surface  = DoubleClickSurface::EmptyLane,
                .time_ms  = monotonic_ms(),
                .press_ms = app.pointer_press_ms,
                .press_x  = press_x, .press_y = press_y,
                .target   = -1};
        }
        return;
    }
    // (No scrub branch of its own: the scrub has no drag state (2026-08-13)
    // — it rides ScrollDragState like every other act on the navigation
    // surface, and the branch above runs it, at the LOWER half's motionless
    // release, through the `scrub` flag the press stashed; the contract is
    // at ScrollDragState, app_state.h.)
    if (app.region_drag.active) {
        // THE SWEEP wrote the trim (or ADD SEL's, the selection) live during
        // the drag (see on_motion); the release runs the shared commit tail
        // through the gesture's ONE end owner, which every end path calls. A MOTIONLESS press-release (never
        // crossed the threshold) wrote nothing, so the owner just disarms —
        // the begin was the placement and its own act is done.
        commit_region_sweep();
        return;
    }
    // THE BAR'S OWN GRAB ENDS AT THIS LIFT (the two arms below): the part
    // it held is recorded for the pen latch's frozen answer, which keeps it
    // as hovered, where the pen lifted on it, until the pen rearms or
    // leaves (AppState::TrimBarHover's
    // `lifted`; architect 2026-11-20 — a finger's lift arms no
    // latch, and its leave drops the record). Read before the arms end the
    // records it is read off.
    if (app.trim_drag.active || app.pending_trim_drag.active)
        app.trim_bar_hover.lifted = trim_bar_look(app).held;
    if (app.trim_drag.active) {
        commit_trim_drag();
        return;
    }
    if (app.pending_trim_drag.active) {
        // The pending trim drag never crossed the threshold: a motionless
        // endcap/bridge press, which on THE TRIM BAR is a CONSUMED NOTHING
        // (architect 2026-07-30). It publishes nothing, and a deselect or a
        // playback stop would be pure cost on a click that commits nothing.
        // (A crossed pending became app.trim_drag
        // and commits through the branch above, where the setter's deselect and
        // the trim-mutation stop live.)
        disarm_pending_trim_drag();
        return;
    }
    if (app.pending_click.active()) {
        // THE MOTIONLESS LIFT OF THE ONE SURVIVING DEFERRED CLICK — the trim
        // bar's ctrl bound set (the contract is at PendingClickAct,
        // app_state.h; the 2026-08-17 ruling took the record's other four
        // kinds back to the press). The act runs at the PRESS's place,
        // re-asking every gate live inside set_trim_bound_at_click, where
        // the nearest end cap is chosen too (architect 2026-11-10).
        // THE RELEASE BODIES' STANDING SHAPE: read the pending, DISARM, then
        // act, so the act runs with no gesture live.
        // (A crossed pending is spent at the crossing — it ran its set and
        // became app.trim_drag, which commits through the branch above.)
        const PendingClickAct press = app.pending_click;
        app.pending_click = PendingClickAct{};
        run_pending_click_act(press);
        return;
    }
    if (app.pending_marker_press.active) {
        // THE FLAG'S UNCROSSED LIFT OWES ONLY THE SEED — the click itself
        // acted at the press (2026-08-17; the contract is at
        // PendingMarkerPress, app_state.h), and only the release can tell a
        // click from a drag, so the next Marker double-click candidate is
        // written here and nowhere else. A lift that never crossed the drag
        // gate is a click however far short of it the press travelled
        // (drag_moved_threshold_px, app_state.h); the second press pairs with
        // this seed only within the double-tap slack of it.
        // THE POSITION IS THE PRESS'S, not this release's: it keeps the
        // SPATIAL pairing press-to-press, GestureDetector's (its slop runs
        // from the first DOWN to the second), and it is the honest one for
        // the touch layer, whose synthesized release carries the finger's
        // LAST position while the press carries its down point. THE TWO
        // STAMPS are the press's and this release's, the window's two tests,
        // the family's rule on every surface (double_tap_timeout_ms). (A consumed open armed nothing, so it cannot reach
        // this seed; a crossed pending became app.drag and seeds nothing, the
        // moved-drag rule.)
        const PendingMarkerPress press = app.pending_marker_press;
        app.pending_marker_press = PendingMarkerPress{};
        // A CELL WITH NO DOUBLE-TAP ACT SEEDS NOTHING (marker_cell_double_taps:
        // the P column's payload), so the next press there is a plain one.
        if (!marker_cell_double_taps(app, press.cell)) return;
        // THE CELL IS THE PRESS'S TOO, for the position's own reason: the seed
        // describes the press, and the box may be repainted at a different
        // width before the second click arrives.
        app.double_click = DoubleClickCandidate{
            .surface  = DoubleClickSurface::Marker,
            .time_ms  = monotonic_ms(),
            .press_ms = app.pointer_press_ms,
            .press_x  = press.press_x, .press_y = press.press_y,
            .target   = press.marker,
            .cell     = press.cell};
        return;
    }
    if (app.value_drag.active) {
        // THE VALUE DRAG'S OWN END, beside the marker drag's below and on the
        // same rule: the release commits what the motion wrote — the tempo
        // arm's one undo entry, or nothing at all on a bound.
        value_drag.commit();
        return;
    }
    if (!app.drag.active) return;
    // The marker reposition drag's own end.
    marker_drag.commit_drag();
}

// END every in-flight pointer gesture THROUGH ITS OWN RELEASE BODY. The one
// force-end route in the product: the window's close road (on_window_close),
// main.cpp's resize callback and the history prefetch's failed-scan closer
// (the no-cancel rule is stated in full at on_key's drag-modal statement,
// input_handler.cpp). POINTER GESTURES
// HAVE NO CANCEL (architect 2026-07-29), so there is nothing to restore anywhere
// here: every live gesture COMMITS what stands, and undo is the mitigation.
// Homed beside on_button_release deliberately — these are the same bodies in the
// same order, each a call to the gesture's own end owner.
// The gestures are mutually exclusive in practice, so this reads as a chain of
// no-ops around the one that is live.
// ITS MEMBERSHIP IS any_pointer_gesture_active's, EXACTLY: the two lists
// must agree, because a caller's whole promise is
// that what follows lands on a gesture-free state, and that predicate is what
// "gesture-free" means to the keyboard and the touch navigation. THE
// TWELVE, in this body's order: the editor text drag, the marker reposition
// drag, THE VALUE DRAG (2026-09-10, the flag's vertical one), the
// trim drag, the sweep (region_drag), the pending click (scroll_drag),
// the three pendings (marker press, trim, deferred click), and THE RENDER
// PLAYER'S TWO ARMS — the folder overlay's row press and the play-scrub's
// marker drag (2026-08-28), through their own hard-end
// clears — and THE SCORE VIEWER'S PAGE SCRUB (2026-10-26), its own clear,
// which commits nothing: both faces show the press's page again, nothing
// written, and the soundtrack's face seeks nothing. WHAT EACH LEAVES DIFFERS
// AND EACH ARM SAYS SO: the drags COMMIT what stands, and the pendings and
// the player's arms commit NOTHING (a force-end is not a click — the
// standing abnormal-end rule).
void GuiInputHandler::finalize_active_drags() {
    // The marker reposition drag commits its PROPOSED positions (the overlay
    // becomes the store) and pushes the one undo entry iff the drag netted a
    // change — the release path exactly, so Undo reverts it.
    if (app.drag.active) marker_drag.commit_drag();
    // THE VALUE DRAG COMMITS TOO (2026-09-10) — the release path exactly, so
    // a resize or the window's close leaves the value the hand had
    // reached and, on the tempo arm, the one undo entry that takes it back.
    if (app.value_drag.active) value_drag.commit();
    // The trim drag keeps its live bounds and runs the full commit tail (
    // auto_clear_crossed_trim, the repaint/trigger, the
    // setter's deselect). TRIM IS HISTORY-LESS BY RULING, so these bounds are not
    // undoable — that is the standing trim gap (every trim gesture commits
    // outside undo), not something this force-end introduces.
    if (app.trim_drag.active) commit_trim_drag();
    // THE SWEEP wrote the trim live; the force-end COMMITS it exactly as the
    // release would, through the gesture's one end owner. Trim is history-less
    // by ruling, so what it wrote is not undoable — the standing trim gap, not
    // something this force-end introduces. The ADD SEL sweep's selection
    // stands as written and its end runs as the release's (the lamp out, the
    // land), the same owner.
    commit_region_sweep();
    // The pending click MERELY DISARMS, moved or not — a force-end is not a
    // click, so the deferred click act does NOT run, and a crossed press began
    // nothing (ScrollDragState, app_state.h), the head drag's steps already
    // placed.
    if (app.scroll_drag.active) app.scroll_drag = ScrollDragState{};
    // THE PENDINGS DISARM AND COMMIT NOTHING, which is not a cancel: there is
    // no release here (the button is still held), and a force-end is not a
    // click — the same rule the arms above state for their own unmoved
    // presses, and the same one the touch layer's ABNORMAL end (a hard end —
    // cancel, capability or the activity's pause — on a live pointer translation,
    // hard_end_touch_stream) delivers by leaving the button unheld. A pending
    // otherwise resolves only by the threshold crossing or a real release /
    // button loss.
    //
    // WHAT EACH PENDING LEAVES UNDONE DIFFERS, and stating it keeps this
    // honest (2026-08-17): the MARKER pending's click already committed at its
    // press — what dies here is only the drag it might have become and the
    // double-click SEED its clean release would have written, and neither is a
    // loss a force-end owes anyone (the committed click stands; undo is the
    // mitigation, the 2026-07-29 accepted answer for this exact shape). The
    // TRIM pendings — the endcap/bridge arm and the deferred BOUND-SET click,
    // the one lift-deferred act — really do commit nothing. Trim is
    // history-less; there is simply nothing to be history-less about on this
    // path.
    app.pending_marker_press = PendingMarkerPress{};
    disarm_pending_trim_drag();
    app.pending_click        = PendingClickAct{};
    // A force-end is not a clean tap sequence, so no double-tap candidate may
    // survive to pair with a later tap (the standing rule at every
    // non-release gesture end) — and neither may the trim bar's press record,
    // which the next release would otherwise resolve as a double tap's seed.
    app.double_click   = DoubleClickCandidate{};
    app.trim_bar_press = TrimBarPressSeed{};
}

void GuiInputHandler::arm_pen_hot_latch() {
    // Armed and unanchored (the rule at pen_hot_latch_): the hook fires after
    // the lift's own delivery, whose restore motion walked the hover
    // unlatched — it may have named the key under the pen the hovered face,
    // a fade no step has advanced — so the latched answer, NONE, is
    // installed here before any frame paints: the hover's re-walk
    // (walk_hover_face, whose gate reads the latch) ends that fade without
    // a trace (set_hover_face), and the key the pen tapped goes toward its
    // resting or lit look from the lift on ("withholding the color change
    // until the pen moves away makes it too slow"; Arc's fade out of the
    // accent, AppState::FaceFades). The roster's tooltip walk runs again
    // beside it, as it always did at the arm.
    // THE TRIM BAR'S FROZEN ANSWER (AppState::TrimBarHover; architect
    // 2026-11-20: no blink of the caps at the lift): the part the
    // bar's own grab held at this lift — `lifted`, written by that release
    // — is to read as hovered ONLY WHERE THE PEN LIFTED ON IT, ON THE
    // PICTURE THE NEXT PAINT SHOWS: the lift's delivery ran the drag's last
    // motion (the bound moved), the release, the restore motion and now
    // this arm with no paint between, so the stash every hit reads still
    // holds the zones where the bound was, and the restore motion's walk
    // answered against them. So the answer is not decided here: `part` goes
    // none, and where a grab lifted and the frozen answer's terms admit one
    // (trim_bar_frozen_part_kept) `lifted` is kept, the lift's exact place
    // recorded and the answer marked pending — resolved by the trim
    // painter's publishing pass of the next frame on the new stash
    // (resolve_trim_bar_lift: `lifted` where the lift's place is on that
    // part, none anywhere else — a body run on past a wall onto an end's
    // zone, an end past its partner, the ruler); every other lift, and a
    // lift whose terms fail, ends with none and nothing pending. The walk
    // below keeps the pending under the latch while those terms hold
    // (AppState::TrimBarHover's `lift_pending`, the rule and its every end).
    // No frame has painted since the release damaged the lane, so these
    // writes ride that one repaint.
    pen_hot_latch_ = PenHotLatch{.armed = true, .anchored = false,
                                 .x = 0.0, .y = 0.0};
    set_trim_bar_hover(TrimBarPart::None);
    if (app.trim_bar_hover.lifted != TrimBarPart::None &&
        trim_bar_frozen_part_kept()) {
        app.trim_bar_hover.lift_pending = true;
        app.trim_bar_hover.lift_rx      = app.last_mouse_rx;
        app.trim_bar_hover.lift_ry      = app.last_mouse_ry;
    } else {
        app.trim_bar_hover.lifted = TrimBarPart::None;
    }
    walk_hover_face();
}

void GuiInputHandler::clear_pen_hot_latch() {
    pen_hot_latch_.armed = false;
    // The bar's lifted part and its pending answer belong to the lift the
    // latch would hold: every leave — a finger's lift among them, which arms
    // no latch — drops them (AppState::TrimBarHover).
    app.trim_bar_hover.lifted       = TrimBarPart::None;
    app.trim_bar_hover.lift_pending = false;
}

// -- THE MARKER'S HOVER AND ITS FADE: THE BODIES OF THEIR ONE OWNER
//    (architect 2026-11-21). The rule — the gate, the fade, what does not
//    fade and the frames' cost — is at AppState::FaceFades (app_state.h),
//    the contracts at the declarations (input_handler.h). What is here is
//    each body's own clause. --------------------------------------------------

// THE POINTER'S HALF OF THE GATE (the declaration). The held bit is the
// logical button as the last pointer event delivered it
// (AppState::pointer_button_held: every press, release and motion writes it,
// a lost button's unheld motion among them); the barrel's is the last
// motion's too (pointer_barrel_held_, whose declaration says where it lags
// the button and what the screen shows then).
bool GuiInputHandler::hover_admitted() const {
    return pen_hovers_unlatched() && !pointer_barrel_held_;
}

// THE POINTER'S HALF LESS THE BARREL (the declaration): the hover line's,
// which reads the barrel on its own terms (walk_hover_line).
bool GuiInputHandler::pen_hovers_unlatched() const {
    return app.pointer_in_window && !app.pointer_button_held &&
           !pen_hot_latch_holds();
}

bool GuiInputHandler::hover_admitted_on_main_page() const {
    return hover_admitted() && main_page_takes_press_at_pointer();
}

bool GuiInputHandler::main_page_takes_press_at_pointer() const {
    // THE MODALS' VEIL and THE OVERLAYS (the press router's own ranks,
    // on_button_press): under either, nothing of the main page answers a
    // press.
    if (app.prompt.active || keyboard_modal_editor_active() ||
        app.batch_progress.active)
        return false;
    if (app.render_player.active || app.picker.active ||
        app.score_viewer.active)
        return false;
    // THE ROUTER'S TWO REFUSALS ABOVE EVERY MAIN-PAGE TARGET'S CLAIM
    // (2026-11-20): no audio or a load running,
    // and a live drag — "a second press during a drag is ignored".
    if (app.loading || audio.total_frames() <= 0) return false;
    return !app.drag.active && !app.trim_drag.active &&
           !app.region_drag.active;
}

// THE TWO SCRUBS' "a gesture here takes the knob" — each one's own refusal,
// ONE OWNER EACH, read by the Scrub door's Begin (input_ui_commands.cpp):
// the render player's with an item bound (the silent no-item refusal,
// architect 2026-08-31); the score viewer's with a score and either its
// soundtrack or a range of more than one page.
bool GuiInputHandler::player_scrub_takes_press() const {
    return app.render_player.frames > 0 && !app.render_player.item.empty();
}
bool GuiInputHandler::score_scrub_takes_press() const {
    if (!app.score) return false;
    return score_viewer_has_soundtrack(app) ||
           score_viewer_range(app).count() > 1;
}

// THE FACE'S HALF OF THE GATE — "would a press on this marker act now?"
// (architect 2026-11-21; AppState::FaceFades' THE GATE): the main page
// taking a press at the pointer (its refusals: no veil, no overlay, audio
// and no load, no live drag) and a cue of the face's key standing in the
// published stash (on screen as painted): every flag a tap acts on, the live
// columns' and the `h` view's items alike. It asks nothing of the pointer's
// place: the walk asks it of the face its hit found, the settle of the
// hovered face.
bool GuiInputHandler::hover_face_live(
        const AppState::FaceFades::Face& face) const {
    if (face.none() || !main_page_takes_press_at_pointer()) return false;
    const CueKey key = face.cue_key();
    for (const FlagHitRect& r : app.flag_hit_rects)
        if (r.marker_index >= 0 && r.key == key) return true;
    return false;
}

// THE FACE UNDER THE POINTER (the declaration): the marker the lanes' one
// hit found (`lane`, plain_lane_press_at's answer for this walk), where a
// press on it would act.
AppState::FaceFades::Face GuiInputHandler::hover_face_under_pointer(
        const PlainLanePress& lane) const {
    using Face = AppState::FaceFades::Face;
    if (lane.kind != PlainLanePress::Kind::Marker) return Face{};
    const Face found = Face::marker(lane.key);
    return hover_face_live(found) ? found : Face{};
}

// THE HOVER'S SETTER (the declaration; AppState::FaceFades' head): the one
// writer of `hovered`, every fade's one start, at the input's own instant.
// The face the pen left turns from Hover to Rest and the face it reached
// from Rest to Hover, each from its stored mix: a marker at rest holds no
// record, so each is seated first at the look it shows (the face left at
// Hover, the face reached at Rest). Nothing is damaged here: the clock's
// compare (GuiPaintHandler::damage_lane_hovers) damages each cue whose
// weight as painted differs.
void GuiInputHandler::set_hover_face(const AppState::FaceFades::Face& face) {
    using FaceFades = AppState::FaceFades;
    FaceFades& h = app.face_fades;
    if (face == h.hovered) return;
    const int64_t now = monotonic_ms();
    const FaceFades::Face left = h.hovered;
    h.hovered = face;
    const auto turn = [&](const FaceFades::Face& f, FaceLook from_look,
                          FaceLook to_look) {
        FaceFades::Record* r = h.find(f);
        if (r == nullptr || r->target != from_look) return;
        r->retarget(to_look, now);
    };
    if (!left.none()) {
        h.seat_at(left, FaceLook::Hover);
        turn(left, FaceLook::Hover, FaceLook::Rest);
    }
    if (!face.none()) {
        h.seat_at(face, FaceLook::Rest);
        turn(face, FaceLook::Rest, FaceLook::Hover);
    }
}

// THE WALK (the declaration): the lanes' one hit, asked once
// (plain_lane_press_at, under the pointer's gate less the barrel and the
// main page's press terms), answers for the marker's hover and the hover
// line together; then the trim bar's part, on its own rule.
void GuiInputHandler::walk_hover_face() {
    const PlainLanePress lane =
        pen_hovers_unlatched() && !pointer_barrel_held_ &&
                main_page_takes_press_at_pointer()
            ? plain_lane_press_at(app.last_mouse_place())
            : PlainLanePress{};
    set_hover_face(hover_admitted() ? hover_face_under_pointer(lane)
                                    : AppState::FaceFades::Face{});
    // THE TRIM BAR'S WALK RIDES THIS ONE (AppState::TrimBarHover), so it has
    // this walk's every caller.
    walk_trim_bar_hover();
    // AND THE WAVEFORM'S HOVER LINE'S (AppState::HoverLine), so it has this
    // walk's every caller too, on the lanes' one hit above.
    walk_hover_line_on(lane);
}

// -- THE TRIM BAR'S HOVER (AppState::TrimBarHover, the rule; the look and
//    the one table at render.h's trim_bar_tones; architect 2026-11-19 /
//    2026-11-20) ----------------------------------------------------------

// "WOULD A PRESS ON THE BAR ARM A GRAB NOW?" past the main page's refusals
// (main_page_takes_press_at_pointer, which the walk asks through the gate):
// the stash published (a cold bar has nothing to grab: route_trim_bar_press
// reads it), NOT THE `h` VIEW (its router takes only the framing double tap
// on the bar, handle_history_mode_press: the zones and the bridge are
// painted geometry with no grab there), and NOT THE BARREL (a barrel press
// on the bar is the bound-set click, set_trim_bound_at_click, another act
// than the grab the caps promise).
bool GuiInputHandler::trim_bar_takes_grab() const {
    return app.trim_bar_hit.published && !app.history_mode.active &&
           !pointer_barrel_held_;
}

// THE FROZEN ANSWER'S TERMS (the declaration): the pointer's half of the
// gate less the latch — the pen in range, no contact down — the main
// page taking a press at the pointer and the bar's own.
bool GuiInputHandler::trim_bar_frozen_part_kept() const {
    return app.pointer_in_window && !app.pointer_button_held &&
           trim_bar_part_terms_hold();
}

// THE TERMS A STANDING PART KEEPS WITHOUT RE-READING THE PEN'S PLACE (the
// declaration): the main page taking a press at the place and the bar's
// own — what the frozen answer and the leave's held clear both re-ask, each
// adding its own pointer terms.
bool GuiInputHandler::trim_bar_part_terms_hold() const {
    return main_page_takes_press_at_pointer() && trim_bar_takes_grab();
}

// THE LEAVE'S STAMP (the declaration; AppState::TrimBarHover's `leave_ms`,
// the 10 ms hold, architect 2026-11-20): the pointer-leave
// hook calls it ahead of its walk; a standing part is stamped, so the walk
// that follows keeps it for kTrimBarLeaveHoldMs instead of clearing it.
// No part standing, nothing to hold and nothing stamped.
void GuiInputHandler::stamp_trim_bar_leave() {
    if (app.trim_bar_hover.part != TrimBarPart::None)
        app.trim_bar_hover.leave_ms = monotonic_ms();
}

// THE PART UNDER THE POINTER BY THE PRESS'S OWN TWO HITS (trim_bar_part_at,
// app_state.h) — the same stash the press reads, so the part that lights is
// the part a press there takes, strictly as painted.
TrimBarPart GuiInputHandler::trim_bar_part_under_pointer() const {
    const GuiPointerPlace at = app.last_mouse_place();
    return trim_bar_part_at(app, at.rx, at.ry);
}

// THE ONE SETTER: a change damages the trim lane, once (trim_bar_look's
// head: every edge of the bar's state is one lane damage); the same part
// again damages nothing, so a pen resting in one part costs nothing. Every
// write answers the part afresh, so it ends a leave's held clear (`leave_ms`)
// and a lift's pending answer (`lift_pending`, `lifted` with it) whatever it
// writes.
void GuiInputHandler::set_trim_bar_hover(TrimBarPart part) {
    app.trim_bar_hover.leave_ms.reset();
    if (app.trim_bar_hover.lift_pending) {
        app.trim_bar_hover.lift_pending = false;
        app.trim_bar_hover.lifted       = TrimBarPart::None;
    }
    if (app.trim_bar_hover.part == part) return;
    app.trim_bar_hover.part = part;
    viewport.invalidate_rect(top_trim_row_area(app));
}

// THE WALK (the declaration). UNLATCHED, the part under the pen where the
// main page's gate (hover_admitted_on_main_page) and the bar's own
// (trim_bar_takes_grab) admit one, else none. WHILE THE PEN LATCH
// HOLDS, THE ANSWER IS FROZEN: the part standing — none from the latch's
// arm (arm_pen_hot_latch) and, after a grab's lift, the held part the trim
// painter's next publishing pass resolves the pending answer to where the
// lift was on it (resolve_trim_bar_lift) — and that pending answer are
// kept while trim_bar_frozen_part_kept holds (the
// latch freezes the pointer's place, never the other terms) and go
// otherwise, never re-read off the pen's place; the walk after the rearm,
// or the leave that clears the latch, answers the truth. AFTER A LEAVE
// (`leave_ms` stamped, stamp_trim_bar_leave), first: the standing part is
// kept, nothing damaged, while the stamp is younger than
// kTrimBarLeaveHoldMs, the pointer is still out, no contact is down and
// trim_bar_part_terms_hold; past any of those the stamp goes and the walk
// below answers — the pointer out or a contact down, none (one lane
// damage), the pointer back in, the part under it (the same part again
// damaging nothing).
void GuiInputHandler::walk_trim_bar_hover() {
    if (app.trim_bar_hover.leave_ms) {
        if (!app.pointer_in_window && !app.pointer_button_held &&
            monotonic_ms() - *app.trim_bar_hover.leave_ms <
                AppState::TrimBarHover::kTrimBarLeaveHoldMs &&
            trim_bar_part_terms_hold())
            return;
        app.trim_bar_hover.leave_ms.reset();
    }
    if (pen_hot_latch_holds()) {
        if (!trim_bar_frozen_part_kept())
            set_trim_bar_hover(TrimBarPart::None);
        return;
    }
    set_trim_bar_hover(hover_admitted_on_main_page() && trim_bar_takes_grab()
                           ? trim_bar_part_under_pointer()
                           : TrimBarPart::None);
}

// THE SETTLE (the declaration): a standing part over a bar no press would
// grab any more — a veil raised, the `h` view entered, the stash gone cold,
// a load begun, a drag gone live — goes at once, ahead of the frame that
// would paint it (the faces' settle, settle_face_fades, runs this, from the
// pre-paint hook and from the tick). AND
// A LIFT'S PENDING ANSWER (AppState::TrimBarHover's `lift_pending`) whose
// frozen terms no longer hold (trim_bar_frozen_part_kept: a contact, the
// pointer out besides the above) goes here too, ahead of the
// frame whose publishing pass would otherwise resolve it.
void GuiInputHandler::settle_trim_bar_hover() {
    const AppState::TrimBarHover& h = app.trim_bar_hover;
    if ((h.part != TrimBarPart::None &&
         !(main_page_takes_press_at_pointer() && trim_bar_takes_grab())) ||
        (h.lift_pending && !trim_bar_frozen_part_kept()))
        set_trim_bar_hover(TrimBarPart::None);
}

// -- THE WAVEFORM'S HOVER LINE (AppState::HoverLine, the state; the look,
//    the order and the place rule at render.h's render_hover_line;
//    architect 2026-11-21) -------------------------------------------------

// THE WALK (the declaration). THE LINE STANDS IFF the pen hovers in range
// with no contact and the pen latch not holding (pen_hovers_unlatched:
// "it should wait to prevent every lift turning into a hover blip"; a finger
// never hovers — the platform's hover doors take the pen's
// HOVER actions alone, and a finger's motions carry its held button — so a
// finger never shows one), the main page takes a press at the place
// (main_page_takes_press_at_pointer: no modal, no overlay, no card there,
// audio and no load, no live drag), the zoom's seat does not stand (a zoom
// running, a pinch, the pen's retained anchor: THE ANCHOR STEM IS THE MARK)
// and then, BY THE BARREL:
//   NOT HELD — a plain press there would place the playhead, or on the main
//     page's waveform's lower half audition and place none
//     (plain_lane_press_at's Places, the routers' own tests: the whole
//     navigation surface, both halves): Tap. The line stands over both
//     halves; ITS TRIANGLE IN THE RULER IS THE PLACEMENT'S ALONE, so none
//     stands over the audition half (GuiPaintHandler::hover_triangle_x; in
//     the `h` view both halves land the playhead and the triangle stands);
//   HELD — "the hover with the barrel would only work in the place where the
//     barrel works": over the waveform, the navigation surface
//     (point_on_nav_surface, the pan zone's own surface — a barrel tip-down
//     there seats the one-finger zoom in every view and under every lamp,
//     apply_touch_nav_update, the sweeps' fork yielding to the barrel), the
//     line where the zoom would anchor: Anchor; everywhere else — the ruler,
//     the marker lane — the barrel hides it as it hides every hover.
// NO FADE, NO CLOCK: the answer is handed to the one setter.
// THE PLAIN PRESS'S PLACE IS THE LANES' ONE HIT (`lane`, plain_lane_press_at:
// Places), asked by walk_hover_face for this walk and the marker's face
// together, or by walk_hover_line below for this walk alone (the settle's).
void GuiInputHandler::walk_hover_line_on(const PlainLanePress& lane) {
    using Place = AppState::HoverLine::Place;
    Place place = Place::None;
    if (pen_hovers_unlatched() && main_page_takes_press_at_pointer() &&
        !app.touch_nav_zoom.seated) {
        const GuiPointerPlace at = app.last_mouse_place();
        if (pointer_barrel_held_) {
            if (point_on_nav_surface(app, at.x, at.y)) place = Place::Anchor;
        } else if (lane.kind == PlainLanePress::Kind::Places) {
            place = Place::Tap;
        }
    }
    set_hover_line(place);
}

void GuiInputHandler::walk_hover_line() {
    walk_hover_line_on(
        pen_hovers_unlatched() && !pointer_barrel_held_ &&
                main_page_takes_press_at_pointer()
            ? plain_lane_press_at(app.last_mouse_place())
            : PlainLanePress{});
}

// THE ONE SETTER (AppState::HoverLine's `declared_x`, the rule): the place
// stored, then the line's place derived as the paint derives it
// (GuiPaintHandler::hover_line_x, on the picture standing now); where that
// differs from the place the last damage declared, the line's cells AS LAST
// PAINTED (`painted_x`) and its new cells are damaged — the canvas's rows
// alone (Viewport::invalidate_hover_line) — and the new place is declared.
// AND ITS TRIANGLE'S, BY ITS OWN PAIR (`triangle_declared_x`; architect
// 2026-11-21): the triangle's place derived
// (GuiPaintHandler::hover_triangle_x, none where no triangle stands), where
// it differs from the one declared, the triangle's box AS LAST PAINTED IN
// THE RULER (`triangle_painted_x`) and its box at the new place damaged —
// the ruler's last rows over the head's painted reach
// (GuiPaintHandler::ruler_head_box through Viewport::invalidate_hover_triangle)
// — and the new place declared. Two compares, not one: the line's
// declaration is rewritten by every canvas list build, which repaints no
// ruler cell, and the triangle's edge Tap <-> Anchor at one x is no edge of
// the line's.
// The painter declares too, at every list build, the place it drew
// (paint_hover_line), so this compare is against the glass even where the
// picture moved under a still pen since this setter's last write.
// The same place again damages nothing: a pen resting, or away, invites no
// frame. A pen moving in hover range moves the place on nearly every report
// that moves its real x — the Tap place within half a frame of it, a frame
// being 1/20 px at most (kDeepestZoomMinFramesPerPx), the Anchor place with
// it — so each such report costs a frame at the beat (the cost accepted,
// AppState::HoverLine's head).
void GuiInputHandler::set_hover_line(AppState::HoverLine::Place place) {
    AppState::HoverLine& h = app.hover_line;
    h.place = place;
    const std::optional<double> x = paint_handler.hover_line_x();
    if (x != h.declared_x) {
        h.declared_x = x;
        viewport.invalidate_hover_line(h.painted_x, x);
    }
    const std::optional<double> tri = paint_handler.hover_triangle_x();
    if (tri != h.triangle_declared_x) {
        h.triangle_declared_x = tri;
        const auto box_at = [&](const std::optional<double>& at) {
            return at ? paint_handler.ruler_head_box(containing_pixel(*at))
                      : GuiRect{0, 0, 0, 0};
        };
        viewport.invalidate_hover_triangle(box_at(h.triangle_painted_x),
                                           box_at(tri));
    }
}

// THE SETTLE (the declaration): THE HOVERED SLOT GOES where no press would
// act on its face (a veil rose, an overlay opened, its cue left the stash),
// so the next walk re-answers. A MARKER'S RECORD (AppState::FaceFades): one
// that has landed at rest and is not the hovered face goes (a resting marker
// holds no record); a marker's goes too where no laid-out cue holds its key
// (cue_pass_holds: deleted, moved, off the lane — no ghost, the rebuild that
// took the cue away having painted without it). And the trim bar's hovered
// part, on its own rule, and the hover line's walk. TWO CALLERS: the
// pre-paint hook, ahead of every frame (main.cpp), and the clock's first
// half (tick_face_fades). NEITHER REPAINTS THE LANES HERE (architect
// 2026-11-21): the flag cache's repaint (GuiPaintHandler::sync_lane_hovers)
// is the pre-paint hook's own step AFTER THE OWED PLATE REBUILD, so a
// hover this settle cleared, a record it dropped and every step the clock
// stored since the last frame are painted into the cache that frame shows
// — once, on the geometry it is drawn at (a FOLLOW scroll in the same hook
// rebuilds the cache at these weights, and the sync then finds nothing to
// repaint); the clock's changes are compared and damaged at its end
// (damage_lane_hovers) and repainted by the frame that damage invites.
// WHY NO CUE STAYS LIT FOR A DROPPED RECORD: a record dropped
// AT REST has landed at Hover weight 0, and with no record the face's
// weight is 0 (not the hovered face), so the drop moves no weight — the
// cue is painted at 0 by the repaint the landing step's damage invited, or
// was already, or has no pixel to paint and was retired at the compare
// (cue_hover_regions); a record dropped because NO LAID-OUT CUE HOLDS ITS KEY names
// no cue the cache shows (the rebuild that took the cue away painted the
// whole surface without it), and the lanes' at-rest exit cannot skip a cue
// still painted lit, its count (cue_pass_hovered_cues) holding it.
void GuiInputHandler::settle_face_fades() {
    using FaceFades = AppState::FaceFades;
    FaceFades& h = app.face_fades;
    std::erase_if(h.records, [&](const FaceFades::Record& r) {
        // AT REST (landed there and not the hovered face: a resting marker
        // holds no record), or a marker whose cue the lane no longer lays
        // out.
        if (!r.fading && r.target == FaceLook::Rest && !(r.face == h.hovered))
            return true;
        return !cue_pass_holds(r.face.cue_key());
    });
    if (!h.hovered.none() && !hover_face_live(h.hovered))
        set_hover_face(FaceFades::Face{});
    settle_trim_bar_hover();
    // THE HOVER LINE'S SETTLE IS ITS WALK (AppState::HoverLine): no fade and
    // no frozen answer, so re-answering it ahead of the frame is its truth —
    // a veil, a load, a drag gone live or the zoom's seat that came with no
    // pointer event takes it away in the frame that paints them.
    walk_hover_line();
}

// THE CLOCK (the declaration; AppState::FaceFades' THE PAINT AND THE
// FRAMES). The walk first — the stash moves under a resting pen (FOLLOW's
// scroll, a zoom, an edit) — then the settle (settle_face_fades, the
// pre-paint hook's own), then each fading record's value at now, STORED
// ALONE: the lanes' compare at the body's end
// (GuiPaintHandler::damage_lane_hovers) damages the own extent of every cue
// the flag cache shows at a weight that is not its face's now — COMPARE AND
// DAMAGE ONLY: the cue is repainted into the cache once, by the frame that
// damage invites, at the weights of that frame's moment
// (GuiPaintHandler::sync_lane_hovers, the pre-paint hook's step after the
// owed plate rebuild) — or, a cue whose extent has no pixel on the
// waveform's columns, retired at the compare itself (cue_hover_regions).
// With no fade running the body is the walk's few compares, one pass over
// the records, and the lanes' one walk of them (their at-rest exit).
void GuiInputHandler::tick_face_fades() {
    walk_hover_face();
    settle_face_fades();
    using FaceFades = AppState::FaceFades;
    FaceFades& h = app.face_fades;
    const int64_t now = monotonic_ms();
    for (FaceFades::Record& r : h.records) {
        if (!r.fading) continue;
        r.mix = r.value_at(now);
        if (now - r.start_ms >= FaceFades::kFadeMs) r.fading = false;
    }
    paint_handler.damage_lane_hovers();
}

// THE ROSTER KEY'S VEIL (the declaration): a tap is dropped under an editor,
// under an overlay that does not admit the key (overlay_admits_button: its
// lit opener alone) and under the progress page. The
// question's veil is ui_key_tap's own term beside it.
bool GuiInputHandler::roster_arm_veiled(int index) const {
    const bool overlay_refuses =
        (app.render_player.active || app.picker.active ||
         score_viewer_stands(app)) &&
        !overlay_admits_button(app, static_cast<RedesignButton>(index));
    return keyboard_modal_editor_active() || overlay_refuses ||
           app.batch_progress.active;
}

// THE ROSTER KEY'S ACT (the declaration names the arguments), what
// ui_key_tap runs once its own refusals have passed: Render's Cancel off
// the glyph the key wore, the chord from the key's kToolbarChords row with
// the hold's shift, the walk pair's and Open Project's translations, the
// history view's Save, then on_key, where every gate the chord meets is
// asked.
void GuiInputHandler::run_roster_key(int index, int glyph, bool held) {
    for (const ToolbarChord& tc : kToolbarChords) {
        if (redesign_button_index(tc.id) != index) continue;
        // THE RENDER BUTTON IS CANCEL WHILE A RENDER IS LIVE (architect
        // 2026-08-11) — THE ROSTER'S ONE RULED EXCEPTION TO "THE BUTTON IS ITS
        // CHORD": while the key WEARS Cancel (the glyph it was tapped on,
        // whose Render arm at redesign_button_glyph is queue_running and
        // holds the face's contract) the tap runs THE CANCEL ACT ITSELF
        // (cancel_archival_session, the render cancel's one body) and
        // dispatches no chord at all. The divergence is his ruling, both
        // halves: Ctrl+Alt+R keeps its own semantics unchanged (a dispatch
        // kills the running render and starts a new one — the
        // render-dispatch rule), while the BUTTON "doesn't need to exist
        // while nothing's rendering" and so becomes the cancel — the one
        // road to a single render's cancel (architect 2026-10-30).
        // THE HOLD CANCELS TOO: one face, one act — while the button IS
        // Cancel, letting the hold slip through to the miscellaneous render
        // would start a render from a button that says Cancel; this branch
        // returns ABOVE the chord build where the hold is read.
        if (tc.id == RedesignButton::Render && glyph != 0) {
            // BOTH HALVES OF THE FACE-MIRRORS-THE-ACT HONESTY (architect
            // 2026-09-24): the CLAIM reads the glyph as shown, so a tap on a
            // shown Cancel never dispatches a render; the ACT is gated on
            // the LIVE explicit-act bit, so it can never reach a PREVIEW
            // session through cancel_archival_session's wider is_busy
            // branch — the face never advertised one. NEITHER STALE EDGE
            // REACHES HERE: ui_key_tap drops a tap whose glyph is not the
            // one the key wears now (architect 2026-11-29, INPUT ACTS ON THE
            // PICTURE LAST SHOWN), so a shown Cancel arrives here only while
            // queue_running stands, and a shown Render only while it does
            // not.
            if (app.queue_running) cancel_archival_session();
            return;
        }
        // THE HOLD IS THE KEY'S SHIFT (architect 2026-08-13; the system's
        // long click, architect 2026-11-29, "yes, accept the stock"): a
        // hold on a shift-admitting key reaches that key's shifted twin. IT
        // IS THE POINTER'S ONE SHIFT (architect 2026-10-30: no pointer
        // carries a shift bit). THE MEMBERSHIP IS
        // redesign_button_shift_admits AND NOT A LIST, so a key with no
        // shifted chord held for as long as you like still gets its plain
        // act.
        const bool held_to_shift = redesign_button_shift_admits(tc.id) && held;
        // The shift term ORs the table's own (Redo's Ctrl+Shift+Z, PREV's
        // Shift+Tab) with the hold, so this one expression spells both
        // members of each shifted pair — for every row but PREVIOUS MARKER,
        // the one row that sets both the table bit and the admission, whose
        // hold the walk pair's translation below spells. THE CTRL IS
        // THE ROW'S OWN (Save's Ctrl+S, PASTE's Ctrl+P, whose hold is
        // then Ctrl+Shift+P), save that translation: the pointer carries none
        // into a chord.
        GuiInputState chord{};
        chord.ctrl  = tc.ctrl;
        chord.shift = tc.shift || held_to_shift;
        chord.alt   = tc.alt;
        // THE WALK PAIR'S HOLD IS CTRL (architect 2026-11-24: "walk both
        // tabs" is Next Marker's hold and a backward march Previous
        // Marker's), THE ROSTER'S SECOND RULED TRANSLATION beside Open
        // Project's below: the hold ADDS THE CTRL to the row's own chord and
        // the shift stays the row's direction bit — Next's bare Tab becomes
        // CTRL+TAB, the forward march, and Previous's Shift+Tab
        // CTRL+SHIFT+TAB, the backward march (is_march_key, gui_input.h). A
        // plain OR of the hold's shift would spell Next's hold as Shift+Tab,
        // Previous Marker's own press, and Previous's row already carries
        // the shift, so the hold could not reach its march either way. The
        // translation is stateless, the admission's structural fact: in the
        // `h` view the chord it spells is consumed as nothing
        // (handle_history_mode_key, architect 2026-11-24: no march runs in
        // the view).
        if (held_to_shift && (tc.id == RedesignButton::TransportWalk ||
                              tc.id == RedesignButton::TransportWalkPrevious)) {
            chord.ctrl  = true;
            chord.shift = tc.shift;
        }
        // OPEN PROJECT'S TWIN TRANSLATES (architect 2026-10-07), the roster's
        // first exception to "a modified press spells its button's own key
        // under those modifiers" (the walk pair's, above, the second): its
        // hold — exactly as on every shift-admitting key — runs
        // REVERT, whose chord is Ctrl+Alt+O with no shift (is_revert_project_key,
        // gui_input.h; Ctrl+Shift+O binds nothing). So the shift
        // becomes alt here: the key's twin is the key's road. The act's own
        // prompt guards it and its refusals card at revert_project.
        if (tc.id == RedesignButton::OpenProject && chord.shift) {
            chord.shift = false;
            chord.alt   = true;
        }
        // THE `h` VIEW'S SAVE IS THE PUBLISH CHORD (save_button_publishes).
        if (save_button_publishes(tc.id, app.history_mode.active))
            chord.shift = true;
        if (tc.id == RedesignButton::TransportPlayStop) {
            n2_play_key_dispatch(glyph, tc.key, chord, held_to_shift);
            return;
        }
        on_key(tc.key, chord);
        return;
    }
}

// THE MATERIAL KEY'S TAP (architect 2026-11-29; GuiUiCommand::Kind::KeyTap,
// ui_command.h), the roster key's one road to its act. ITS REFUSALS, each a
// dropped tap:
//   * AS PUBLISHED: a key the chrome was last told is absent or disabled
//     takes nothing (ui_snapshot_key_published_live, the rule's one
//     statement at ui_snapshot.cpp's record of what the chrome was told;
//     Android itself delivers no click to a disabled button, so this is the
//     tap that crossed a publish in flight). A key shown live whose act has
//     since become refused dispatches and its act answers for itself, the
//     roster's rule;
//   * A FACE THE KEY NO LONGER WEARS (architect 2026-11-29, INPUT ACTS ON
//     THE PICTURE LAST SHOWN): the glyph the tap carries (the KEYS
//     section's `glyph`, the face the user tapped) is not the glyph the key
//     wears now (redesign_button_glyph, the function the KEYS writer
//     publishes). A stateful key's drawing follows the act its next press
//     runs, so a tap on a face the key has since left asks for an act that
//     has already happened or no longer exists — the Stop of an audition
//     that ended by itself, the Cancel of a render that finished, Save's
//     Pull or Check once the status has moved;
//   * A CONTACT ON THE CANVAS: no key arrives while a touch is down — the
//     touch window has one owner (GuiInputCore::touch_down) — which the
//     chrome's layout keeps by sending every further pointer of a gesture to
//     the canvas (motion-event splitting off on its root), and this keeps at
//     the door;
//   * THE VEILS: a question, and the key's veil (roster_arm_veiled) — a
//     surface raised while the tap was in flight.
// THE HOLD IS THE SYSTEM'S (`held`): the chrome's long click, sent while the
// pointer is still down. NO KEY REPEATS (architect 2026-11-30: "There's no
// need for key repeats because I can drag markers. And for nudge, I don't do
// key repeats because I'm precise placing."): a press is one act.
void GuiInputHandler::ui_key_tap(int index, bool held, int glyph) {
    if (index < 0 || index >= kRedesignButtonCount) return;
    if (!ui_snapshot_key_published_live(index)) return;
    if (glyph != redesign_button_glyph(app, static_cast<RedesignButton>(index)))
        return;
    if (gui.touch_contact_active()) return;
    if (app.prompt.active || roster_arm_veiled(index)) return;
    run_roster_key(index, glyph, held);
}

// N2, THE STOP THAT PLAYS (architect 2026-11-17: "add the two lines - i
// assume these will run only when the button face shows stop and the button
// actually does a play?"): a diagnostic for N2, to be removed once N2 is
// understood. The PLAY key's tap dispatches its chord through on_key as every
// key does, and one stderr line follows ONLY when the face the user tapped
// WORE Stop (the glyph the tap carries) and the transport is still live
// after the dispatch (playing, the scanner standing or an A/B act standing)
// — a launch, or a Stop that did not stop. Silent on every Stop that stops
// and on every tap of a Play face.
static const char* n2_phase_name(GuiAuditionSequence::Phase p) {
    using Phase = GuiAuditionSequence::Phase;
    switch (p) {
        case Phase::Idle:        return "Idle";
        case Phase::OtherFirst:  return "OtherFirst";
        case Phase::OtherSecond: return "OtherSecond";
        case Phase::HomeFirst:   return "HomeFirst";
        case Phase::HomeSecond:  return "HomeSecond";
    }
    return "?";
}

void GuiInputHandler::n2_play_key_dispatch(int tapped_glyph, GuiKey key,
                                           GuiInputState chord,
                                           bool held_to_shift) {
    using Phase = GuiAuditionSequence::Phase;
    const bool live_stop_face =
        redesign_button_glyph_swapped(app, RedesignButton::TransportPlayStop);
    const bool scanner_before  = app.playhead_scanner_active;
    const bool playing_before  = playback.is_playing();
    const Phase phase_before   = app.audition_sequence.phase;
    const bool dead_before     = playback.device_unavailable();
    const uint64_t launches    = playback_lifecycle.n2_launch_count;
    playback_lifecycle.n2_toggle_branch = "not reached";
    on_key(key, chord);
    const Phase phase_after = app.audition_sequence.phase;
    const bool live_after = playback.is_playing() ||
                            app.playhead_scanner_active ||
                            phase_after != Phase::Idle;
    if (tapped_glyph == 0 || !live_after) return;
    const char* branch = playback_lifecycle.n2_toggle_branch;
    if (chord.shift) {
        branch = phase_before != Phase::Idle ? "ab stop"
               : phase_after  != Phase::Idle ? "ab started"
                                             : "ab refused";
    }
    const int64_t now = monotonic_ms();
    std::fprintf(stderr,
        "N2 stop-that-plays: t=%lld ms; face tapped=%s live=%s; "
        "chord=%s; before: scanner=%d playing=%d ab=%s "
        "dead=%d; branch=%s; after: playing=%d scanner=%d ab=%s "
        "launches=%llu; start=%lld playhead=%lld trim_begin=%lld; "
        "view=%c%c tab=%c follow=%d restrict=%d\n",
        static_cast<long long>(now),
        tapped_glyph != 0 ? "Stop" : "Play",
        live_stop_face ? "Stop" : "Play",
        chord.shift ? (held_to_shift ? "Shift+Space (held)" : "Shift+Space")
                    : "Space",
        scanner_before ? 1 : 0, playing_before ? 1 : 0,
        n2_phase_name(phase_before), dead_before ? 1 : 0, branch,
        playback.is_playing() ? 1 : 0, app.playhead_scanner_active ? 1 : 0,
        n2_phase_name(phase_after),
        static_cast<unsigned long long>(playback_lifecycle.n2_launch_count -
                                        launches),
        static_cast<long long>(app.playhead_scanner_sample),
        static_cast<long long>(app.playhead_cursor_sample),
        static_cast<long long>(viewport.trim_range().first),
        app.active_audio_view, app.active_markers_view, app.active_tab_view,
        app.follow ? 1 : 0, app.restrict ? 1 : 0);
}

// THE `h` HISTORY MODE's POINTER ALLOWLIST and its acts. True = the press is
// CONSUMED here (refused outright, or handled as one of the mode's own acts);
// false = the press is one of the navigation gestures the mode leaves alone, and
// on_button_press proceeds with it untouched.
//
// THE VIEW MIRRORS THE LIVE VOCABULARY THROUGH ITS OWN GATES (2026-08-12,
// pan-primary — the view admits pan/zoom, consumes authoring): its NAVIGATION
// SURFACE is the WHOLE waveform (both halves — the view has no scrub,
// 2026-08-05) and nothing else, and on it plain drag = the grab-pan,
// motionless plain click = THE MODE'S LAND at the column (deferred to the
// release like everywhere else), and the waveform takes no hold (2026-11-07,
// live or here). The RULER and the MARKER lane's empty
// stretches are PLACEMENT SURFACES in here as outside (architect 2026-09-25,
// the lanes leaving the navigation surface): a motionless
// plain click lands the playhead through the mode's land, and every
// drag there does nothing.
//
// THE VIEW IS SILENT (architect 2026-08-05): NO PRESS IN HERE STARTS AUDIO —
// the mode's full-song trim forces a full target preview render for an
// audition the view never needed. Playback removal is whole: no play chord is
// on the mode's keyboard allowlist (the same ruling), and the entry owner
// stops a session that was already running. (The mode's deferred click act
// runs the shared placement body, whose play stop is a no-op in here.)
//
// NO MODIFIED PRESS PASSES THROUGH (architect 2026-10-30: the barrel tap on
// the waveform arms nothing, live or here): a ctrl press is the diff flag's
// membership toggle or a consumed nothing — over the TRIM BAR it would set a
// bound, which is a write.
//
// THE ACTS, all pure navigation:
//   * a PLAIN press on the NAVIGATION SURFACE arms the mode's own PENDING
//     CLICK (arm_nav_press with the history flag): nothing at
//     press; a motionless release runs THE MODE'S LAND — clear the mode focus
//     + selection (the deselect's mode analog, through the one pair clearer),
//     seat the playhead at the press's place (run_nav_click_act's history arm — the
//     live recipe through the shared placement body, whose play stop has
//     nothing to stop in the silent view); a crossed press runs nothing,
//     moving no playhead and clearing nothing (the pan is the touch layer's,
//     architect 2026-10-30). The ruler and the empty lane stretches
//     take the same pending as PLACEMENT SURFACES (arm_placement_press,
//     2026-09-25), so their motionless clicks land the playhead and a drag
//     there does nothing but the ruler's head drag.
//   * a DOUBLE TAP anywhere on the TRIM BAR FRAMES THE TRIM SPAN
//     (TrimBarPressSeed; architect 2026-11-21: the bar has no long press)
//     — the span the bar is displaying, the tab's own window in
//     here as everywhere else (2026-08-18) — through the live bar's own
//     framing owner (run_span_framing_command): the second press here (the
//     one test the live bar asks, double_tap_at), the first tap seeded at
//     its lift by the live release's one resolver. It is the ONLY framing
//     gesture on the canvas a standing view has, the internal edges
//     writing no viewport at all and the window being the user's for the whole
//     visit. It moves the viewport and nothing else, and a single tap on
//     the bar, held for any length, stays the consumed nothing a trim-bar
//     tap is everywhere.
//   * a press on a DIFF FLAG in the MARKER LANE takes the mode's focus (at most
//     one, painted in its class's selected pair) and LANDS THE PLAYHEAD on that
//     flag's authored frame, through the same owner every marker land uses —
//     AT THE PRESS (2026-08-17: the mode has NO drag for the press to become
//     and the flag box claims the press whole, so the click's identity is
//     certain, as the live flag clicks' is).
//     It touches NOTHING else: no store selection,
//     no live focus, no auto-select, no playback stop.
//     ADD TO SELECTION FORKS THIS ACT (architect 2026-09-17): with the
//     lamp lit the very same press runs the CTRL click below instead — the
//     membership toggle over the mode's list — which is the sticky ctrl's own
//     meaning applied to this router, and a finger's click road onto a
//     two-flag selection (AppState::add_to_selection; its drag road the
//     ADD SEL sweep, below).
//   * the MARKER LANE's CTRL click, on its FLAG BOXES: it toggles one flag's
//     membership in the view's selection as a set (a focus standing alone a
//     selection of one, architect 2026-11-27), the focus and the land the
//     main page's toggle's (select_history_diff_flags_modified)
//     (the live selection model over the mode's own list; the store selection
//     stays as untouched as the plain click leaves it). IT HAS A SECOND
//     PRODUCER (2026-09-17) — a PLAIN press while Add to selection stands,
//     the plain claim's own fork above. A ctrl lane press that hits NO flag
//     answers exactly as in the live views: a consumed nothing — the lanes
//     being placement surfaces (2026-09-25).
//   * THE ADD SEL SWEEP (architect 2026-11-27: "The add to selection button
//     in history doesn't allow me to drag on the waveform to select
//     multiple, but it should."): with that lamp lit a waveform drag past
//     the pan's slop is the sweep, not the pan, adding every diff item it
//     spans to this view's own selection — the platform's region hooks, not
//     this router (GuiInputHandler::touch_sweep_armed; the rule at
//     apply_selection_sweep_to). NO TRIM SWEEP: the view cannot edit the
//     trim, the TRIM lamp dark in here (touch_sweep_armed).
//
// THE SYMMETRY RULING (architect 2026-08-06) is why the acts read as they do:
// THE HISTORY VIEW AND THE REGULAR VIEWS ANSWER A WAVEFORM CLICK IDENTICALLY,
// and the regular views' standing model is the model. THE WAVEFORM RESOLVES NO
// FLAG AT ALL — SELECTION is LANE vocabulary (the flag boxes' plain and ctrl
// clicks), the stems pointer-inert in all contexts (2026-08-12); the one
// waveform road to a selection is the lit ADD SEL lamp's sweep, which spans
// rather than resolves, in both views alike (architect 2026-11-27).
//
// EVERYTHING ELSE IS A CONSUMED NO-OP — the marker clicks' drag arm, the
// diff flag's double tap (a diff flag seeds no Marker candidate: its press is
// this router's, which seeds nothing, so no editor opens in here), the
// empty-lane marker-CREATE double tap (the EmptyLane candidate is never
// seeded in here — the mode's pending never sets seed_empty_lane — so the
// create cannot fire; authoring), the trim bar's WRITING routes (the endcap
// and bridge drags and the ctrl bound-set click, none of which the framing
// gesture above touches — it is the bar's second tap alone, exactly as
// outside), and every ctrl press that is not the claim above.
bool GuiInputHandler::handle_history_mode_press(
        const GuiPointerPlace& at, GuiInputState mods,
        const DoubleClickCandidate& dc_at_press) {
    const int x = at.x;
    const int y = at.y;
    const bool ctrl = mods.ctrl;

    // THE MODE'S NAVIGATION SURFACE, from the ONE geometry owner: the whole
    // waveform and nothing else (the lanes are placement surfaces,
    // 2026-09-25). The LIVE surface is the same rect (2026-08-13), so the
    // mode's surface is no special case and no mode term is needed.
    // It is also the plain press's waveform at the walk's foot below
    // (2026-10-10, the live router's own reading): where the waveform is
    // painted, so rows the modal family's box covers take no press.
    const bool on_nav_surface = point_on_nav_surface(app, x, y);

    // THE MULTI-SELECTION'S MODIFIED CLICK (architect 2026-08-05), the one
    // modified press in this mode that hits an ITEM: ctrl toggles one flag's
    // membership, the focus and the land the main page's toggle's
    // (select_history_diff_flags_modified) —
    // the live selection model re-expressed over the mode's own list, with the
    // store selection as untouched as the plain click leaves it. FLAG BOXES
    // ONLY (the symmetry ruling, 2026-08-06). EVERY OTHER CTRL PRESS IS A
    // CONSUMED NOTHING, as in the live views (architect 2026-10-30: the
    // barrel tap on the waveform arms nothing; the lanes being placement
    // surfaces, 2026-09-25).
    if (ctrl) {
        const GuiRect lane = marker_lane_press_area(app);
        if (rect_contains(lane, x, y)) {
            const int hit = hit_test_flag(app, audio, at.rx, at.ry);
            if (hit >= 0) {
                // THE PRESS ACTS (2026-08-17: a diff-flag press has no drag to
                // become — nothing in this mode drags a marker and the flag
                // box claims the press whole — so its identity is certain):
                // the toggle, the focus move and the land run HERE, on the
                // live hit.
                select_history_diff_flags_modified(hit);
            }
        }
        return true;
    }

    // PLAIN FROM HERE. The lane walk mirrors the live press router's: the
    // ruler is a placement lane (arm_placement_press, 2026-09-25) whose
    // playhead head is the head drag in here as outside (2026-10-09,
    // the mode's land at every placement; the diff flags rank first), the
    // trim bar keeps its framing double tap, the marker lane splits
    // flag-vs-stretch, and the waveform is the navigation surface. Each lane
    // is its PRESS RECT on both axes, the live walk's (main.cpp's
    // well_lane_press_rect: anything beside the lanes falls to the tail's
    // consumed nothing — the PLACEMENT LANES
    // block, above point_on_playhead_head).
    {
        const GuiRect ruler = ruler_press_area(app);
        if (rect_contains(ruler, x, y)) {
            arm_placement_press(
                at, /*history=*/true, /*seed_empty_lane=*/false,
                /*head_drag=*/hit_test_flag(app, audio, at.rx, at.ry) < 0 &&
                    point_on_playhead_head(app, at.rx, at.ry));
            return true;
        }
    }
    // THE TRIM BAR'S DOUBLE TAP FRAMES THE TRIM SPAN — THE ORDINARY ACT
    // (architect 2026-11-21, the bar's one framing gesture; the bar shows
    // the tab's real trim window in here, 2026-08-18, so the gesture that
    // reads "zoom to what the bar shows" frames that window and nothing
    // else).
    // There is no mode command. THE DOUBLE TAP'S SECOND PRESS frames here
    // through the live owner (run_span_framing_command) on the live bar's
    // own test (double_tap_at, against the snapshot the press took before
    // clearing the field) and arms nothing, a double tap never being a drag
    // (DoubleClickSurface, app_state.h). Any other press records the live
    // bar's own TrimBarPressSeed, and the live release's one resolver seeds
    // the double tap by the marker's rule (a lift whose press never crossed
    // the drag gate, at the press's place), NO trim drag being able to go
    // live in here, so nothing differs from outside. A single tap here, held
    // for any length, is the consumed nothing a trim-bar tap is everywhere in
    // the product (architect 2026-07-30). The WHOLE bar, endcaps
    // included: those endcaps are painted geometry with no gesture in here, so
    // splitting the bar would be a distinction nothing acts on. Read-only does
    // not refuse it — framing is navigation, exactly as the pan and the zoom
    // above are.
    //
    // THE WAY TO SEE A WHOLE DELTA is to zoom out and come back: bare `0` is on
    // the mode's allowlist and the delta's flags are laid across the whole
    // piece, so a full zoom out shows all of it — the product's own navigation
    // rather than a gesture that meant something different in one mode.
    {
        const GuiRect trim_bar = trim_bar_press_area(app);
        if (rect_contains(trim_bar, x, y)) {
            if (double_tap_at(dc_at_press, DoubleClickSurface::TrimBar, at)) {
                run_span_framing_command();
                return true;
            }
            app.trim_bar_press = TrimBarPressSeed{
                .active = true, .press_x = at.rx, .press_y = at.ry};
            return true;
        }
    }
    const GuiRect lane = marker_lane_press_area(app);
    if (rect_contains(lane, x, y)) {
        // hit_test_flag SERVES THE MODE UNCHANGED: while the mode stands the
        // painter's stash holds the diff flags' rects, published by the same
        // pass that built app.history_mode.flags, so the index it returns is an
        // index into that list — every item claiming as the one rect it is
        // painted as (one item, one cue, 2026-11-11). A
        // cold stash answers -1, which is the
        // empty-stretch answer and is correct: nothing is clickable that is not
        // drawn. A FLAG runs the focus click AT THE PRESS (2026-08-17, like
        // the two modified clicks above — no drag to become, so nothing needs
        // the lift); an EMPTY STRETCH is
        // a placement lane (2026-09-25) — the placement pending, whose
        // motionless release lands the playhead at the column through the
        // mode's land, a drag there doing nothing. No EmptyLane seed — the
        // marker create is authoring, consumed in here.
        const int hit = hit_test_flag(app, audio, at.rx, at.ry);
        if (hit >= 0) {
            // THE PRESS ACTS (2026-08-17): the focus move and the land are the
            // CLICK, run here on the live hit.
            //
            // ADD TO SELECTION FORKS IT (architect 2026-09-17): while the
            // sticky ctrl stands, a plain press on a diff flag runs the MODE'S
            // OWN CTRL BODY instead — the membership toggle, the focus and the
            // land, everything else left standing. THE LIVE MODEL'S SHAPE IS
            // RE-EXPRESSED OVER THE MODE'S LIST, exactly as
            // select_history_diff_flags_modified already re-expresses the live
            // selection model: out there the fold is
            // `ctrl || (add_to_selection && cell == MarkerCell::Payload)` at
            // run_marker_click_act's one toggle term, and in here its extra
            // half costs nothing to spell, because the structure already
            // guarantees it: the router's ctrl branch claims every ctrl press
            // above, so PLAIN is all this arm ever sees, and A DIFF
            // FLAG PAINTS NO CELLS: it publishes both cell boundaries at its
            // own rect's right edge, so hit_test_flag_cell answers Payload
            // over the whole of one and the payload half is vacuously true in
            // here. THE EMPTY-LANE STRETCH IS UNTOUCHED, the lamp governing
            // FLAG presses alone as it does on the live lane
            // (AppState::add_to_selection's scope rule).
            if (app.add_to_selection)
                select_history_diff_flags_modified(hit);
            else
                focus_history_diff_flag(hit);
        } else {
            arm_placement_press(at, /*history=*/true,
                                /*seed_empty_lane=*/false);
        }
        return true;
    }

    // THE WAVEFORM, FULL HEIGHT, reached by elimination: the lanes above
    // all returned, so what is left is the navigation surface's floor.
    // Both halves take the same pending — there is no scrub half in here.
    if (on_nav_surface) {
        // NO STEM CLAIM (2026-08-12 — stems pointer-inert in
        // all contexts): the press is the surface's own at EVERY column,
        // stems included. The diff flag's LANE BOX is its one pointer
        // surface, above.
        arm_nav_press(at, /*history=*/true, /*seed_empty_lane=*/false,
                      /*scrub_release=*/false);
        return true;
    }

    return true;
}

// THE MODE'S PLAIN FOCUS CLICK — the diff flag's box in the marker lane, the
// flag's ONE pointer surface (the stems are pointer-inert, 2026-08-12).
// `hit` is an index into app.history_mode.flags, RESOLVED AND ACTED ON AT THE
// PRESS (2026-08-17 — the mode has no drag for a flag press to become, so the
// click's identity is certain): its ONE caller is handle_history_mode_press's
// plain flag claim,
// which reaches it while ADD TO SELECTION IS DARK — with that lamp lit the
// same claim runs the mode's ctrl body instead (2026-09-17, the fork at the
// claim).
// The router resolves a flag only (an empty lane stretch arms the
// PLACEMENT pending — arm_placement_press, 2026-09-25 — whose deferred land
// clears the focus through the same pair clearer and then PLACES the playhead,
// where
// this body's out-of-range arm lands nothing);
// out-of-range tolerance kept, answering clear-and-land-nothing — and it is what
// makes an armed index that the walk somehow outran harmless.
//
// IT CLEARS THE MULTI-SELECTION (architect 2026-08-05), which is the live
// model's own shape rather than a rule of the mode's: a plain click REPLACES the
// selection with what it hit, so the focus alone is then a selection of one, and
// the revert act's subject falls back to that focus with nothing to remember;
// an ADD SEL or ctrl click, or the ADD SEL sweep, after it adds to that
// selection of one (architect 2026-11-27: "Agree. Match the main page.";
// history_mode_selection_as_set, app_state.h — the main page's plain tap
// leaving its marker a member, Selection::set_single_selection).
//
// IT LANDS THROUGH THE MOVEMENT OWNER (land_playhead_on_domain_frame). The
// out-of-range arm (`hit` < 0, tolerance the router cannot produce) lands
// nothing; the empty-lane click the router DOES produce goes to the placement
// pending's act (run_nav_click_act), which places the playhead there.
// The rest of the minimalism STANDS: no store selection, no live focus, no
// auto-select, no playback stop.
void GuiInputHandler::focus_history_diff_flag(int hit) {
    const int was = app.history_mode.focus;
    const bool had_selection = !app.history_mode.selection.empty();
    // THROUGH THE ONE PAIR CLEARER (2026-08-06): the EMPTY-LANE answer below
    // is a clear of both
    // fields, so it goes through the owner like every other clearer, and the
    // hit arm simply re-seats the focus over it. The return is deliberately
    // unread — the damage decision below is finer than "anything stood".
    clear_history_mode_focus(app.history_mode);
    if (hit >= 0 && hit < static_cast<int>(app.history_mode.flags.size())) {
        app.history_mode.focus = hit;
    }
    // THE STEMS IN THIS EVENT (2026-11-05, paint_marker_stems' ONE-STATE
    // RULE): the mode's focus and selection are the diff lane's selected
    // look, its stems among it, so the flag cache is rebuilt here, before the
    // land below can paint the playhead beside the old stems
    // (Viewport::refresh_flag_cache, fingerprint-guarded).
    viewport.refresh_flag_cache();
    if (app.history_mode.focus >= 0) {
        // THE ITEM THE PRESS HIT is the landing, at its one frame.
        land_playhead_on_domain_frame(
            app, audio, viewport,
            history_diff_flag_landing_domain_frame(
                app, audio,
                app.history_mode.flags[
                    static_cast<std::size_t>(app.history_mode.focus)]));
    }
    // A DISCRETE COMMAND: full-window damage when the focus actually moved
    // (the selected look moves — the stems, the chips keeping their fill,
    // render.h's THE STATES; the columns stay put), and none when it
    // did not — a re-click on the focused flag re-lands a playhead that is
    // already there, and the land owner is itself idempotent. A DROPPED
    // SELECTION is that
    // same stem change over more flags, so it damages too.
    if (was != app.history_mode.focus || had_selection) viewport.invalidate_all();
}

// THE MODE'S MODIFIED CLICK, the CTRL toggle — `hit` is an ordinal into
// app.history_mode.flags that the PRESS resolved from the flag's LANE BOX, the
// only surface this click has (architect 2026-08-06, the symmetry ruling:
// selection is lane vocabulary in both views). IT RUNS AT THE PRESS
// (2026-08-17 — the mode has no drag for the press to become, so nothing
// needs the lift). TWO CALLERS (2026-09-17): the router's ctrl flag
// claim, and its PLAIN flag claim while ADD TO SELECTION stands — the sticky
// ctrl's whole meaning, and a finger's road onto this multi-selection
// (AppState::add_to_selection). It is the LIVE selection model re-expressed
// over the mode's own list (run_marker_click_act, AppState::add_to_selection):
// the clicked flag's membership alone toggles, everything else untouched — the
// one gesture that can leave an arbitrary subset standing, which is why the
// set is a set. (No pointer range-extends here, architect 2026-10-30: no
// pointer carries a shift bit.)
//
// THE SET IT TOGGLES IN IS THE VIEW'S SELECTION AS A SET (architect
// 2026-11-27: "Agree. Match the main page."; history_mode_selection_as_set,
// app_state.h): a plain tap's or a Tab step's focus standing alone is a
// selection of one, so a click on another item after it holds both — tap A,
// then ADD SEL on B, is {A, B} — and a click on that same item toggles it out.
//
// THE FOCUS AND THE LAND ARE THE MAIN PAGE'S TOGGLE'S
// (Selection::toggle_selection_membership, run_marker_click_act's toggle
// arm): an add focuses the clicked item; a removal of the focused item
// repairs the focus to the largest remaining ordinal, or to none where the
// set is left empty; a removal of another item leaves the focus — and the
// playhead lands on the focus the toggle leaves whenever the set stands
// non-empty, through the movement owner. So the focus is a member of every
// non-empty set this click leaves, and a click that toggles the last member
// out leaves nothing selected and the playhead where it was. It leaves the
// STORE selection exactly as untouched as the plain click does — the mode
// owns no live marker.
//
// DAMAGE IS THE FOCUS CLICK'S: full-window, unconditional here, because the
// toggle always flips the clicked flag's face.
void GuiInputHandler::select_history_diff_flags_modified(int hit) {
    const int n = static_cast<int>(app.history_mode.flags.size());
    if (hit < 0 || hit >= n) return;
    AppState::HistoryMode& mode = app.history_mode;
    std::set<int> sel = history_mode_selection_as_set(mode);
    if (sel.erase(hit) == 0) {
        sel.insert(hit);
        mode.focus = hit;
    } else if (mode.focus == hit) {
        mode.focus = sel.empty() ? -1 : *sel.rbegin();
    }
    mode.selection = std::move(sel);
    // THE STEMS IN THIS EVENT (2026-11-05, paint_marker_stems' ONE-STATE
    // RULE): the mode's focus and selection are the diff lane's selected
    // look, its stems among it, so the flag cache is rebuilt here, before the
    // land below can paint the playhead beside the old stems
    // (Viewport::refresh_flag_cache, fingerprint-guarded).
    viewport.refresh_flag_cache();
    if (!mode.selection.empty()) {
        land_playhead_on_domain_frame(
            app, audio, viewport,
            history_diff_flag_landing_domain_frame(
                app, audio,
                mode.flags[static_cast<std::size_t>(mode.focus)]));
    }
    viewport.invalidate_all();
}

// THE REGION DRAG'S ONE MOTION PATH (2026-08-12), for
// its TWO DRIVERS: on_motion's region branch below (pointer motion under the
// held button, past its own button-lost arm) and update_touch_region (the
// platform's per-frame region hook, which holds no button and has none to
// lose). Both callers guard on region_drag.active.
void GuiInputHandler::apply_region_drag_motion(const GuiPointerPlace& at) {
    const GuiRect area = waveform_area(app);
    if (area.w <= 0) return;
    // Sub-threshold: the press has not yet become a sweep. Below the shared
    // Chebyshev gate NOTHING HAS HAPPENED AT ALL beyond the begin's deselect —
    // no trim is written, and the release owes no commit tail (the armed
    // sweep begins past the slop, so its first frame crosses at once). Once
    // a drag, always a drag
    // (moved never re-engages).
    if (!app.region_drag.moved) {
        if (real_travel_px(app.region_drag.press_x,
                           app.region_drag.press_y, at.rx, at.ry) <
                drag_moved_threshold_px()) {
            return;
        }
    }
    app.region_drag.moved = true;
    // A moved sweep drops any double-click candidate: this press
    // became a drag, not the first click of a double-click. No former
    // seeds a candidate itself (the EmptyLane seed is the plain pending
    // click's motionless-release act), so this clear covers only a candidate a
    // PREVIOUS clean click left resting — the standing moved-drag clear
    // route.
    app.double_click = DoubleClickCandidate{};
    // The MOVING endpoint at THE PEN'S REAL PLACE, waveform-relative
    // (architect 2026-11-15, the no-grid arc), held between the strip's two
    // real edges like the other drags' live tracking; the trim former reads
    // it as the whole SOURCE frame under that place
    // through the sweep's one place->trim route (sweep_trim_frame_at_x,
    // on the painted item basis, architect 2026-09-24), so the writer needs no
    // domain hop — a pen at or past the strip's right edge answers the frame
    // there, the wall holding it on the source's last frame where it is past
    // it and nothing raising it otherwise (trim_bound_frame_at_x's head,
    // architect 2026-11-19).
    const double rel = std::clamp(at.rx - static_cast<double>(area.x), 0.0,
                                  static_cast<double>(area.w));
    // THE TRIM WRITE — the sweep IS a trim write (architect 2026-08-18): from
    // the drag's fixed ANCHOR to the frame under the pointer, ordered and clamped to
    // the song walls, through the one owner that carries all of that
    // (write_trim_from_sweep, input_trim.cpp). NO WIDTH RULE stands between the
    // two ends (2026-08-19), so a stroke authors whatever span it draws
    // — including none at all, which
    // the release turns into the whole song. It owns its own same-pair
    // short-circuit, so a jitter event inside one frame writes and
    // repaints nothing; `wrote_trim` latches for the release's commit gate.
    // THE WRITE'S REPAINT IS DECLARED HERE, WHAT IT MOVED AND NOTHING ELSE
    // (architect 2026-11-16, the beats; below the write): THE TRIM BAR'S
    // LANE, WHOLE — the bar is the trim's painter, and its hit stash
    // republishes only under a clip that covers the lane (paint_trim's
    // gate), which also keeps each of its real-edged fills in one clip
    // rectangle — and THE HIGHLIGHT'S MOVED EDGES on the canvas's rows: the
    // highlight's span read BEFORE the write and after it (the latch first:
    // the span is empty until `wrote_trim`), the cells each edge crossed
    // (sweep_highlight_change, app_state.h — the first accepted write the
    // whole new span). Nothing else painted reads the trim (paint_trim and
    // the highlight's span are its two paint-time readers); the keys whose
    // face reads it are the tick's comparator's. The write's own first-event
    // acts declare theirs: a live play's stop the scanner's own rect and the
    // clock cell (Viewport::invalidate_standing_scanner), the deselect
    // its stems and ring (the flag rebuild's tail).
    //
    // (The `h` view needs no carve-out here: no trim sweep begins in the
    // view, touch_sweep_armed — "history cannot edit trim", architect
    // 2026-11-07 — and its ADD SEL sweep takes the branch below.)
    //
    // THE ADD SEL FORMER TAKES THE SAME COLUMN AND WRITES THE SELECTION
    // INSTEAD (architect 2026-11-10; the rule at
    // apply_selection_sweep_to) — no trim write, so nothing below runs.
    if (app.region_drag.select) {
        apply_selection_sweep_to(rel);
        return;
    }
    const SweepHighlightColumns before = sweep_highlight_columns(app, audio);
    const int64_t anchor_source = app.region_drag.anchor_source_frame;
    const int64_t moving_source = sweep_trim_frame_at_x(rel);
    if (write_trim_from_sweep(anchor_source, moving_source)) {
        app.region_drag.wrote_trim = true;
        // THE MOVING BOUND, by the write's own order (RegionDragState's
        // `moving_begin`): the pen sets the begin left of the anchor, the
        // end right of it, and an equal pair keeps the side. The lane
        // damage below covers its change.
        if (moving_source != anchor_source)
            app.region_drag.moving_begin = moving_source < anchor_source;
        viewport.invalidate_rect(top_trim_row_area(app));
        const SweepHighlightChange moved = sweep_highlight_change(
            app, before, sweep_highlight_columns(app, audio));
        viewport.invalidate_rect(moved.lo);
        viewport.invalidate_rect(moved.hi);
    }
    // SELECTION FLOWS DOWNWARD ONLY (architect 2026-07-23): sweeping a TRIM
    // span does NOT select the markers it contains (the reverse coupling — a
    // region selecting its contents — is closed; do not
    // re-propose) — the begin already deselected all and the trim write
    // deselects again on the setter rule, so the selection is EMPTY
    // throughout. (Selecting a span's markers is ADD SEL's own sweep,
    // architect 2026-11-10, the branch above, which writes no trim.)
    //
    // THE PLAYHEAD STAYS WHERE IT IS (architect 2026-11-07:
    // "Setting the trim should not move the playhead — I usually use scrub
    // now, so moving playhead is just distracting"; the rule at the head of
    // input_trim.cpp). So nothing here writes the cursor or damages the clock.
    // PLAYBACK IS
    // UNTOUCHED per motion by THIS body: the trim write's own first-accepted-
    // change STOP is the whole playback story of this gesture.
    // (NO MINIMUM WIDTH (2026-08-19): a jitter drag dissolves nothing and is
    // widened to nothing — it commits the sliver it drew, and Reset Trim is
    // the way back.)
}

// Motion handler. Drives the active pointer gesture: editor-text drag,
// strip-row zoom/pan drag, trim drag (or
// a pending trim drag arming past the threshold), region-select drag, or
// marker reposition drag (or a PendingMarkerPress crossing the threshold —
// the flag's click acts at its PRESS (2026-08-17), so the crossing only
// begins the drag); with no gesture it
// recomputes hover at the pointer (the pen's hover, the one hover). The
// marker drag applies the pointer delta to the grabbed marker; the playhead
// follows the grabbed marker unconditionally (apply_drag_motion owns that —
// the ARMING PRESS's click act landed the playhead on the marker, so the drag
// tows it by construction).
void GuiInputHandler::on_motion(const GuiPointerPlace& at,
                                GuiInputState mods) {
    const int mouse_x = at.x;
    const int mouse_y = at.y;
    // Record the latest pointer coords so viewport mutators can re-evaluate
    // hover at the pointer's last position.
    app.last_mouse_x = mouse_x;
    app.last_mouse_y = mouse_y;
    app.last_mouse_rx = at.rx;
    app.last_mouse_ry = at.ry;
    app.pointer_in_window = true;
    // THE PEN'S HOT-FACE LATCH ANCHORS AT THE FIRST HOVER REPORT AND CLEARS
    // ON MOTION OFF THAT ANCHOR (pen_hot_latch_, the rule at its
    // declaration), here above every branch so the hover's walk this motion
    // runs (walk_hover_face, below) already answers at the pen — the face
    // under it begins its fade in. The latch arms after the lift's
    // own delivery, so the first motion met here unanchored is the pen's
    // first hover report: it sets the anchor and clears nothing.
    if (pen_hot_latch_.armed && !pen_hot_latch_.anchored) {
        pen_hot_latch_.anchored = true;
        pen_hot_latch_.x = at.rx;
        pen_hot_latch_.y = at.ry;
    } else if (pen_hot_latch_.armed &&
               real_travel_px(pen_hot_latch_.x, pen_hot_latch_.y, at.rx,
                              at.ry) >= scaled_px(kPenHotRearmPx)) {
        pen_hot_latch_.armed = false;
    }
    // THE HELD BIT, at the same placement for the same reason (every branch
    // below returns, and the hovers' walk reads it): the platform's button
    // state with this motion, so a button lost without a release (the touch
    // layer's abnormal end) cannot leave the hovers refused
    // (AppState::pointer_button_held).
    app.pointer_button_held = mods.primary_button_held;
    // THE BARREL'S BIT, at the same placement for the trim bar's hover
    // (pointer_barrel_held_, the rule at its declaration).
    pointer_barrel_held_ = mods.ctrl;
    // THE HOVERS' WALK, at the same placement (every branch below returns):
    // the marker the pen is on now, under its gate — none under a held
    // button, so a contact's every motion hovers nothing; none while the pen
    // latch holds, read after the latch's own anchoring and clear above, so
    // the motion that rearms it lights what is under the pen
    // (walk_hover_face; AppState::FaceFades).
    walk_hover_face();
    // THE MODALS', THE OVERLAYS' AND THE EDITORS' MOTION (a question, the
    // progress page, the render player, the picker's contents, the score
    // viewer, any editor): nothing of the canvas answers under one, and
    // nothing below this branch runs.
    if (app.prompt.active || app.batch_progress.active ||
        app.render_player.active || app.picker.active ||
        app.score_viewer.active || keyboard_modal_editor_active())
        return;
    // THE NAVIGATION SURFACE'S AND THE PLACEMENT LANES' PENDING CLICK
    // (contract at ScrollDragState, app_state.h): the press did nothing, and
    // the motionless release runs the deferred click act. PAST THE SLOP THE
    // PRESS IS NO CLICK AND BEGINS NOTHING (architect 2026-10-30: on glass a
    // waveform contact past the slop is the touch
    // layer's pan before the pointer road sees it, and the tap's drift is
    // delivered only inside the slop, resolve_touch_window_to_pointer), but
    // for the HEAD DRAG, whose every motion is a step. A lost button: an
    // UNMOVED press is NOT a clean click, so the deferred act does not run and
    // no seed is left — the standing abnormal-end rule; a moved one owes
    // nothing but the disarm.
    if (app.scroll_drag.active) {
        ScrollDragState& sd = app.scroll_drag;
        if (!mods.primary_button_held) {     // button lost
            app.scroll_drag = ScrollDragState{};
            return;
        }
        // THE HEAD DRAG'S ONE STEP (architect 2026-10-09; contract at
        // ScrollDragState::head_drag): THE CLICK ACT ITSELF at the pointer's
        // column — run_nav_click_act, the motionless release's own body, the
        // `h` view's mode land with it — the pen's real place held between
        // the first and the last columns' left edges, so a pointer past
        // either end of the canvas holds the playhead at that end's column
        // (the place the keep-visible edge-align rests a subject at,
        // Viewport's edge_aligned_viewport_start: no page under a held pen)
        // rather than meeting the act's gutter.
        // No second placement road: the play's stop, the deselect and the
        // movement owner are the act's — the act told it is this drag's
        // step, so its movement declares the playhead's own narrow damage
        // (architect 2026-11-16, the beats; place_playhead_at_click_column):
        // the head and the line where they stood and where they stand, and
        // the clock cell. A FIRST STEP MAY DECLARE MORE, each by its own
        // owner and once: a live play's stop (the scanner's own rect and
        // the clock cell), a standing
        // selection's clear (its stems and ring, the flag rebuild's tail),
        // the `h` view's focus clear (the whole window).
        const auto head_drag_step = [&] {
            const GuiRect area = waveform_area(app);
            const double col = std::clamp(
                at.rx - static_cast<double>(area.x), 0.0,
                static_cast<double>(std::max(0, area.w - 1)));
            run_nav_click_act(static_cast<double>(area.x) + col, sd.history,
                              /*scrub_release=*/false, /*head_drag=*/true);
        };
        // Sub-threshold: still the pending click. The press did nothing, so
        // nothing happens here either — the fork IS the threshold.
        if (!sd.moved) {
            if (real_travel_px(sd.press_x, sd.press_y, at.rx, at.ry) <
                    drag_moved_threshold_px()) {
                return;
            }
            // THE CROSSING ENDS THE CLICK AND BEGINS NOTHING: `moved` is what
            // tells the release the press was not a click — the held button
            // stays this pending's until the release.
            sd.moved = true;
        }
        // Past the crossing the pending does nothing, ever — but the head
        // drag, whose crossing is its first step and every motion after it
        // one more (2026-10-09).
        if (sd.head_drag) head_drag_step();
        return;
    }
    // (No scrub motion branch: the scrub is a ONE-SHOT act at the motionless
    // RELEASE (2026-08-13), with no held-drag per-column re-scrub (architect
    // 2026-07-23, the Ableton model).)
    // Trim-boundary drag motion. Handled before the marker-drag branch;
    // active in BOTH views (begin_trim_drag has no view gate, and
    // update_trim_drag / commit_trim_drag carry the target-view cached-map
    // machinery). A lost button commits at the current position, mirroring the
    // marker-drag motion handler.
    if (app.trim_drag.active) {
        if (!mods.primary_button_held) {
            commit_trim_drag();
            return;
        }
        update_trim_drag(at.rx);
        return;
    }
    // THE TRIM BAR'S PRESS RECORD ENDS AT THE DRAG GATE (TrimBarPressSeed,
    // app_state.h; the marker's rule for the double tap's first tap,
    // architect 2026-11-21): a motion whose real travel from the
    // press reaches drag_moved_threshold_px — the gate the pill's drag and a
    // flag's drag begin at — drops the record, so a press that moved that far
    // and came back seeds nothing at its lift, as a flag's pending that
    // crossed seeds nothing; on the pill the same motion begins its drag
    // below, on the bare trough it begins nothing. A LOST BUTTON drops it too: an
    // unclean end leaves no record for a later release to resolve, the
    // force-end finalizer's rule. Falls through: the pill's pending reads its
    // own fields below.
    if (app.trim_bar_press.active &&
        (!mods.primary_button_held ||
         real_travel_px(app.trim_bar_press.press_x,
                        app.trim_bar_press.press_y, at.rx, at.ry) >=
             drag_moved_threshold_px())) {
        app.trim_bar_press = TrimBarPressSeed{};
    }
    // THE ONE SURVIVING DEFERRED CLICK (PendingClickAct, app_state.h): the trim
    // bar's ctrl bound set. Nothing has been committed yet — the
    // set acts at the LIFT or here at the crossing — so this branch owns both
    // ways it can end early. Placed ABOVE the pending trim drag
    // below because the crossing HANDS OVER to it and falls
    // through, so the same motion event begins and applies the drag.
    if (app.pending_click.active()) {
        if (!mods.primary_button_held) {
            // A LOST BUTTON COMMITS NOTHING and simply disarms — the standing
            // rule for every lift-act surface, the same answer the force-end
            // finalizer gives, and the way the TOUCH layer's ABNORMAL end (a
            // hard end — cancel, capability or the activity's pause — on a live pointer
            // translation, hard_end_touch_stream) reaches this state for
            // free: it delivers a motion with the button unheld precisely so
            // an unmoved press commits nothing.
            app.pending_click = PendingClickAct{};
            return;
        }
        // THE DRAG GATE (drag_moved_threshold_px, app_state.h): the trim
        // bar is one surface with one gate, so this crossing and the pending
        // trim drag's below read the same distance and the set and the drag
        // it hands to resolve on one event.
        if (real_travel_px(app.pending_click.press_x,
                           app.pending_click.press_y, at.rx, at.ry) <
                drag_moved_threshold_px()) {
            return;   // still a click; leave the pending armed, do nothing
        }
        // THE CROSSING SPENDS THE ARM. Read, disarm, then
        // act — the release bodies' standing shape.
        const PendingClickAct press = app.pending_click;
        app.pending_click = PendingClickAct{};
        // THE BOUND SET RUNS HERE AND THEN BECOMES THE DRAG — the act first,
        // at the PRESS's place, then the
        // gesture it was always the prologue to. set_trim_bound_at_click_then_
        // arm_drag is the one owner of that pair — its arm RIDES the set's
        // verdict, so a refused set (a degenerate audio/geometry state, a
        // click on its own cap, the partner wall) arms nothing and the
        // crossing is a
        // consumed nothing, exactly as the motionless lift would have been.
        // The bound is written at the press's place, the drag
        // anchors there, and begin_trim_drag's orig_* capture is the click-set
        // value.
        // WHICH BOUND IS THE NEAREST RULE'S, AT THE DOWN'S COLUMN (architect
        // 2026-11-10): the set picks the end cap nearest the press's place
        // and the drag takes the bound the set moved, however long the press
        // was held before it crossed.
        // FALL THROUGH (no return) so the pending trim drag armed just now
        // crosses on this same event and applies its first delta, folding the
        // whole press->crossing travel.
        set_trim_bound_at_click_then_arm_drag(press.press_x, press.press_y);
    }
    // Pending trim drag (armed by a plain trim-bar press, or by the crossing of
    // a barrel bound set just above): the trim reposition
    // begins only once the pointer travels past the DRAG GATE
    // (drag_moved_threshold_px, the platform's touch slop, every drag's,
    // architect 2026-11-30).
    // A lost button before the crossing ends it as a motionless click (nothing
    // committed). Placed after the trim_drag branch above: on the crossing this
    // begins the drag AND applies its first update inline, so it does not fall
    // back into that branch this event.
    if (app.pending_trim_drag.active) {
        if (!mods.primary_button_held) {   // button lost -> just the click
            // The motionless endcap/bridge press commits NOTHING (architect
            // 2026-07-30): it publishes nothing either, so a press that
            // never travelled leaves the trim exactly as it found it.
            disarm_pending_trim_drag();
            return;
        }
        if (real_travel_px(app.pending_trim_drag.press_x,
                           app.pending_trim_drag.press_y, at.rx, at.ry) <
                drag_moved_threshold_px()) {
            return;   // still a click; leave the pending armed, do nothing
        }
        // Threshold crossed: begin the trim drag anchored at the PRESS's place so
        // the bound(s) track from the grab, this first update folding the whole
        // press->crossing delta (the marker-pending / strip catch-up pattern).
        // begin_trim_drag captures the anchor at press_x now — exact, since
        // nothing mutated the trim store between press and crossing — and sets
        // app.trim_drag.active.
        // THREE FIELDS CROSS, and that is the whole transfer (2026-07-29):
        // pointer gestures have no cancel (the rule at on_key's drag-modal
        // statement), so no restore origin crosses with them. A bound-set-armed
        // drag is indistinguishable from a plain one here — correctly:
        // its click-set already committed, and
        // begin_trim_drag's orig_* capture (the click-set values) is exactly the
        // basis the drag mechanics want, both for the rigid pair delta and for
        // commit's moved-bound test.
        const bool is_begin = app.pending_trim_drag.is_begin;
        const bool both     = app.pending_trim_drag.both;
        const double press_x = app.pending_trim_drag.press_x;
        app.pending_trim_drag = PendingTrimDrag{};
        begin_trim_drag(is_begin ? TrimHit::Begin : TrimHit::End, press_x, both);
        if (!app.trim_drag.active) {
            // A REFUSED BEGIN IS A GESTURE END TOO (no pair / no audio): the
            // pending was cleared a line above and nothing took its place, so
            // the trim cue it was holding goes with it at the loop's tail, the
            // same route every other end takes — and the bar's held look with
            // it, its edge damaged (trim_bar_look, app_state.h).
            viewport.invalidate_rect(top_trim_row_area(app));
            return;
        }
        update_trim_drag(at.rx);
        return;
    }
    // Motion just continues whatever the press already armed — the drag's
    // gates ran once at the threshold crossing, so nothing here re-checks view
    // or column; the
    // SWEEP below writes TRIM, which is not authored content, so neither the
    // home-view gate nor read-only reaches it.
    // Per-site translation (drag anchor capture, motion delta
    // conversion, hit tests) lives in the handlers below.
    if (app.region_drag.active) {
        // Left button must still be held; if not, the release was lost —
        // end the gesture, committing the trim (or, on the ADD SEL former,
        // the selection) it has written (as a clean release would). Modifier changes mid-drag are ignored.
        // THIS ARM ALSO ENDS A LIVE TOUCH REGION GESTURE that a pointer
        // motion interrupts (the hook gesture holds no logical button, so
        // primary_button_held reads false here), every end a commit.
        if (!mods.primary_button_held) {
            commit_region_sweep();
            return;
        }
        // The drag's ONE motion path, shared with the touch region hook
        // (update_touch_region) — the body just above on_motion.
        apply_region_drag_motion(at);
        return;
    }
    // THE MARKER FLAG'S PENDING PRESS (armed by the PLAIN flag press alone —
    // its click already acted at the press; contract at PendingMarkerPress,
    // app_state.h). What is still open is the reposition DRAG and the
    // release-side double-click SEED, so this branch owns both ways the
    // gesture can end early. Handled before the hover
    // fallthrough below and after the other drag branches (this pending and any
    // other pointer gesture are mutually exclusive — the arming press does no
    // other work).
    if (app.pending_marker_press.active) {
        if (!mods.primary_button_held) {
            // A LOST BUTTON DISARMS AND SEEDS NOTHING — it is not a clean
            // click sequence. The CLICK is not taken back: it committed at the
            // press (2026-08-17), so the touch layer's ABNORMAL end (a hard
            // end — cancel, capability or the activity's pause — on a live pointer
            // translation, hard_end_touch_stream, reaching here with the
            // button unheld) leaves the flag press committed — the accepted
            // cost of press-time acting, with undo as the mitigation
            // (2026-07-29).
            app.pending_marker_press = PendingMarkerPress{};
            return;
        }
        // THE DRAG GATE (drag_moved_threshold_px, app_state.h; the
        // platform's touch slop, every drag's, architect 2026-11-30) — and
        // this one crossing is where BOTH of the flag's drags fork, the value
        // drag and the horizontal reposition below.
        if (real_travel_px(app.pending_marker_press.press_x,
                           app.pending_marker_press.press_y, at.rx, at.ry) <
                drag_moved_threshold_px()) {
            return;   // still a click; leave the pending armed, do nothing
        }
        // THE CROSSING SPENDS THE ARM into the drag. Read, disarm, then act —
        // the release bodies' standing shape. NO CLICK ACT RUNS HERE: it ran
        // at the press, so the stop, the select and the land
        // all already stand — the select is what stands the dragged marker's
        // stem, and the stop is why no live playback needs handling
        // below (nothing can restart playback under the held button: no key
        // arrives while this pending stands, on_key's drag-modal statement).
        const PendingMarkerPress press = app.pending_marker_press;
        app.pending_marker_press = PendingMarkerPress{};
        // THE DRAG'S GATES LIVE HERE, not at the arm: they guard the DRAG
        // (marker motion is authoring), never the click, so a LOCKED tab and
        // an off-home column still selected and landed at the press and simply
        // refuse to move anything. THE LOCK IS BOTH LOCKS (2026-09-10;
        // authoring_locked, app_state.h): a drag writes a position and pushes
        // an entry, so grid iterations refuses it exactly as the read-only bit
        // does, and silently for the same reason. THE HOME-VIEW BINDING'S ONE
        // OFF-HOME FLAG DRAG — a WARP flag in target view (the P column drags
        // in both audio views, S+P and T+P, 2026-10-12) — is the
        // view refusal's below, behind the lamp's fork.
        // THE VALUE DRAG FORKS AHEAD OF THE LOCK (architect 2026-09-10): while
        // the VALUE DRAG LAMP stands lit (value_drag_posture, app_state.h,
        // where the whole rule is stated; the lamp 2026-10-11) the flag's
        // plain drag is the VERTICAL one
        // in every view, so the crossing begins that gesture or NONE — "we
        // never allow multi-axis dragging; flags move up and down or not at
        // all". The return is unconditional for that reason: a flag the value
        // drag cannot act on does not fall back to the horizontal move under
        // the lamp, it simply does not drag, and the lamp stays lit (only a
        // drag that BEGAN spends it, at its commit). The
        // two AUTHORING GATES are not skipped, they are ASKED INSIDE the
        // target rule instead — value_drag_target reads
        // authoring_locked for the payload and the tab's read-only bit for a
        // bound cell, each cell answering for what it authors — and the
        // home-view gate has nothing to say here, this gesture moving no
        // marker at all. Silent either way, as this whole surface is.
        if (value_drag_posture(app)) {
            // THE TRAVEL COUNTS FROM THE CROSSING, NOT THE PRESS (architect
            // 2026-09-29): the origin handed to begin is THIS EVENT'S y, so
            // the drag gate's own travel is not spent on steps and the first
            // step lands one full kValueDragPxPerStep (scaled) past the
            // crossing. The begin is still
            // followed by this event's own apply, the marker drag's
            // fall-through said as a call, and that apply now lands on step
            // zero and writes nothing: it is kept so the one motion body owns
            // every event from the crossing on.
            if (value_drag.begin(press.marker, press.cell, at.ry))
                value_drag.apply_motion(at.ry);
            return;
        }
        // THE DARK LAMP WHERE THE VIEW REFUSES THE HORIZONTAL MOVE (architect
        // 2026-10-11): T+W, the home-view binding's one off-home flag state,
        // and T+P under grid iterations, whose lock refuses the move — the
        // drag is NOTHING there, silent as this whole surface is, the press's
        // click acts standing (horizontal_flag_drag_refused, app_state.h).
        // The view never makes it the value drag there: a sideways drag
        // would change a tempo unnoticed.
        if (horizontal_flag_drag_refused(app)) return;
        // No home-view test: T+W returned above, so S+W, S+P (its drag
        // taking no lead-in offset and riding no overlay, architect
        // 2026-10-12) and T+P with grid iterations dark reach here, all of
        // them authoring views.
        if (authoring_locked(app)) return;
        // Begin the drag anchored at the PRESS's place so the marker tracks the
        // pointer 1:1, this first apply folding the whole press->crossing delta
        // (the strip/region catch-up pattern). begin_drag captures the pre-drag
        // snapshot and the wall math now — exact, since nothing mutated the
        // store between press and crossing — and sets app.drag.active. Fall
        // through (no return) so this same motion event applies the first delta
        // through the marker-drag branch below.
        // NO DOUBLE-CLICK CLEAR IS OWED HERE: the seed is the motionless
        // release's alone, so a press that becomes a drag never seeded one,
        // and on_button_press's own
        // top-of-frame clear emptied the field before this press did anything —
        // with the button held, nothing can re-seed it in between.
        if (!marker_drag.begin_drag(press.marker, press.press_x)) {
                // Begin refused (bad index / no audio): the gesture is DROPPED,
                // its pending already cleared above, so this is a gesture end
                // like any other and takes the loop tail's re-resolve like one.
                return;
        }
        // No live playback to handle: the arming press ran the click act's
        // stop, and nothing can have restarted playback since (on_key's
        // drag-modal statement: no key arrives mid-gesture).
    }
    // THE VALUE DRAG'S LIVE ARM (2026-09-10), ahead of the marker drag's own
    // and in its shape exactly: a lost button ends the gesture through its
    // commit (every end of a pointer gesture commits what stands), and a held
    // one applies the motion. The two are mutually exclusive by construction —
    // the crossing above begins one or the other — so this arm's rank costs
    // the marker drag nothing.
    if (app.value_drag.active) {
        if (!mods.primary_button_held) {
            value_drag.commit();
            return;
        }
        value_drag.apply_motion(at.ry);
        return;
    }
    // No gesture stands: the hovers were walked at this body's head
    // (walk_hover_face), and nothing else answers a bare motion.
    if (!app.drag.active) return;
    // Left button must still be held down — otherwise release was lost.
    if (!mods.primary_button_held) {
        marker_drag.commit_drag();
        return;
    }
    const int sr = audio.sample_rate();
    if (sr <= 0) return;
    const GuiRect area = waveform_area(app);
    // The delta handed to apply_drag_motion is an ACTIVE-domain frame delta:
    // mouse_frame is the pointer's plain active-domain position — one
    // expression, both views, no inverse map anywhere in its derivation.
    // The displayed-map hops that carry the delta into the source domain
    // live inside apply_drag_motion, which anchors the proposal in the
    // DISPLAYED target domain so the painted flag tracks the pointer 1:1 —
    // exactly one px per device px at a whole q in source view away from
    // the walls, within the whole-frame rounding residue (a fraction of a
    // px) at a fractional q and in target view (the painter's frame
    // rounding; the qualification at apply_drag_motion's head,
    // marker_drag.cpp).
    // The position is taken on the ITEM viewport basis, begin_drag's anchor's
    // own (architect 2026-09-24, strictly as painted — the rationale at that
    // anchor, marker_drag.cpp), so the delta is pure pointer travel on the
    // painted grid.
    const ItemViewportBasis basis = item_viewport_basis(app, audio);
    const double mouse_frame =
        basis.vp_start + (at.rx - static_cast<double>(area.x)) * basis.spp;
    marker_drag.apply_drag_motion(mouse_frame - app.drag.anchor_mouse_time_frame);
    // Playhead rule: the playhead follows the dragged marker through the drag
    // inside apply_drag_motion (the crossing's click act landed it on the
    // marker, so the drag tows it by construction — the DragState ruling). The
    // selection was named at the THRESHOLD CROSSING by that same CLICK ACT, which
    // is its ONE owner (begin_drag asserts no selection of its own), and the
    // act is unconditional there, so a
    // wall-saturated drag still names what it grabbed. apply_drag_motion here only
    // writes the proposal and slides the playhead. Nothing further tracks here.
}
