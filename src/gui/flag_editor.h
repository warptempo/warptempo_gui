#pragma once

#include "app_state.h"
#include "audio.h"
#include "notifications.h"
#include "selection.h"
#include "text_editor.h"
#include "undo.h"
#include "viewport.h"
#include "warpmarkers.h"

#include <string>

struct GuiTargetRender;

// WHICH ROAD OPENS A MARKER LANE'S EDITOR, said by every caller (a required
// argument, MarkerLandingFrame's discipline, app_state.h). THE CAMERA IS ITS
// ONE READER (GuiFlagEditor::enter_text_edit, enter_iter_bound_edit):
//   * `ByKey` — EDIT on the focused marker. THE OPEN CENTERS THE MARKER IT
//     OPENS ON WHERE IT FINDS IT OFF SCREEN (architect 2026-12-30, every act
//     that has a subject brings it on screen centered: Edit's open among
//     what the rule changes); on screen, nothing moves.
//   * `UnderThePen` — the double tap on the flag or on its bound cell. NO
//     CAMERA: the flag was on the glass under the pen, and a place the pen
//     touched is never found off screen (Viewport's ONE METHOD OF PAGING,
//     viewport.cpp), a flag grabbed by its label while its place hangs past
//     an edge included.
enum class FlagEditorOpen { ByKey, UnderThePen };

// Flag-editor cluster. Covers the marker lane's TWO editors — the flag's
// canonical-line editor (the warp column's alone) and the
// iteration bound editor (the warp and phase-reset columns') — the
// BPM form's field commit and its RENDER gate (architect 2026-10-29), and the
// BPM-mode enter/exit transitions. Damage is reached through viewport.
//
// AN OPEN IS THE CHROME'S TEXT FIELD (a field, architect 2026-10-09; the
// Material chrome's, 2026-11-29; the one-field dialog every editor is,
// 2026-12-03): the EDITOR section (ui_snapshot.cpp) hands it the text, and
// the lane stands as at rest under it (render.h's EDITING paragraph).
struct GuiFlagEditor {
    AppState&             app;
    GuiAudio&             audio;
    Viewport&             viewport;
    Selection&            selection;
    Undo&                 undo;
    GuiTargetRender&   target_render;
    // THE REFUSAL'S REASON (architect 2026-08-30, the strictness ruling;
    // 2026-10-03, no red frame): every commit refusal in this cluster
    // composes ONE sentence and feeds it to the stderr line AND to a normal
    // card, because the refused field itself stands as it was — the card is
    // the refusal's one statement, which the editor door shows on the
    // field's own error line where the commit came from the field
    // (GuiInputHandler::on_ui_command; architect 2026-12-01 / 03).
    // The reference sits here rather than
    // in the dispatcher because the reason is composed where the fact lives —
    // the settings editor's own arrangement, and the mirror image of the
    // freeze-adjacent ops clusters, which return their sentences instead
    // (GuiOpRefusal, warpmarkers_ops.h).
    GuiNotifications&     notifications;
    // THE OPENS' STOP AND THE CHANGED WRITES' STOP. Every editor's open stops
    // play through the modal-open stop (architect 2026-11-20: "play
    // should stop on editor open. i don't use that workflow and never have";
    // enter_text_edit and enter_iter_bound_edit, the decision table at
    // stop_playback_for_modal_open's declaration); a write that changes a
    // marker is a marker mutation and keeps a stop of its own (architect
    // 2026-10-14, the stop rule at stop_playback_if_playing's
    // declaration: commit_top_flag_edit and the label paste,
    // paste_payload_onto_selection, each behind an earlier stop, the
    // editor's open's and the key's door's). The bound commit and the BPM
    // form's field commit write session-only state and spell none.
    GuiPlaybackLifecycle& playback_lifecycle;

    GuiFlagEditor(AppState&             app_,
                  GuiAudio&             audio_,
                  Viewport&             viewport_,
                  Selection&            selection_,
                  Undo&                 undo_,
                  GuiTargetRender&   target_render_,
                  GuiNotifications&     notifications_,
                  GuiPlaybackLifecycle& playback_lifecycle_)
        : app(app_),
          audio(audio_),
          viewport(viewport_),
          selection(selection_),
          undo(undo_),
          target_render(target_render_),
          notifications(notifications_),
          playback_lifecycle(playback_lifecycle_) {}

    void exit_top_flag_edit_no_commit();
    // THE FLAG EDITOR'S OPEN: the marker's plain canonical payload — tempo,
    // scale, labels, the disabled bit — fully selected. It carries no
    // bracket: a bound is authored in its own cell's editor below. `road`
    // says which road opens it, the camera's term (FlagEditorOpen, above).
    void enter_top_flag_edit(int idx, FlagEditorOpen road);
    void commit_top_flag_edit();

    // THE LABEL PASTE — THE EDIT KEY'S HOLD, Shift+Return (architect
    // 2026-11-10: "a long press on EDIT replaces the whole label on every
    // selected marker with the system clipboard's text, without opening the
    // editor, through the editor's own validation"). THE LABEL IS THE FLAG'S
    // WHOLE LINE, the payload the editor above opens on — tempo, scale,
    // labels — and never the position or the disabled bit, which stay each
    // marker's own. For every member of the live selection, in the store's
    // order, `clipboard_text` replaces that line as select-all, paste and Enter
    // in the marker's own editor would: through the one incoming filter and
    // the kind's byte cap (text_editor::replace_selection on a scratch
    // session) and through the commit's one judgment and write (the body
    // commit_top_flag_edit runs), each marker judged against the store as
    // the paste's earlier markers left it. ALL OR NOTHING — the first
    // refusal cards (kPasteTooLongCard, or the commit's "Edit rejected: …")
    // and nothing is written; an empty `clipboard_text` is a silent nothing;
    // a paste that moves no serialized field writes nothing and pushes
    // nothing. Otherwise ONE UNDO ENTRY, the changed commit's stop and tail;
    // the selection, the focus and the playhead stand. No editor opens.
    // THE CALLER OWNS THE GATES (the Shift+Return arm, input_handler.cpp:
    // both locks at the lock's gate, label_paste_actionable past it) and the
    // clipboard read.
    void paste_payload_onto_selection(const std::string& clipboard_text);

    // THE ITERATION BOUND EDITOR'S ONE ENTRY (text_editor::Kind::IterBound,
    // architect 2026-09-05: "each should be like a mini flag with its own
    // double-click" — its double tap, or EDIT on the addressed cell).
    // `column` is 'P' for the phase-reset store and anything
    // else for the warp store, and it is the ACTIVE markers view at every call
    // site, the bound editor being BOTH COLUMNS' (2026-09-09). `side` is Lower or Upper, the cell the editor
    // opens over, and the open takes the cell's own eligibility (that column's
    // sweep predicate under a lit mode: no cell, no editor), refusing on the
    // bound step's kind sentence where the marker carries no live bracket. The
    // mechanics are the payload editor's open's, over two stores: the focus repaired,
    // the marker single-selected and landed, the addressed cell written to
    // `side` behind that select, the seed the cell's own token (`+0.00` or
    // `+0` on a blank bracket, the column deciding) fully selected.
    // A modal (keyboard, pointer and touch, 2026-10-25) whose open stops
    // play past its guards, as every editor's open does (architect
    // 2026-11-20; stop_playback_for_modal_open). Read-only refuses
    // at the callers, as the flag editor's open does. `road` is the payload
    // editor's open's (FlagEditorOpen, above): by its key the marker found
    // off screen is centered, under the pen no camera moves.
    void enter_iter_bound_edit(char column, int idx, MarkerCell side,
                               FlagEditorOpen road);
    // Commit the open bound session, ON THE LIVE COLUMN (which is the open's
    // column — the view cannot move under an open session): AN EMPTY BUFFER
    // IS THE NUMBER ZERO for its own bound, the other bound left as it
    // stands (architect 2026-11-21: "erased bound should not affect
    // the other one"), a non-empty one must parse as that column's grammar —
    // the signed two-decimal cent bound on warp, the signed whole hop on
    // phase — and either must satisfy the walls, which are the partner bound
    // plus the tempo window on warp and the partner bound plus the reset's
    // HOP WINDOW on phase (zero always inside the window, so an erase is
    // refused by the partner alone), else the editor stands, its text
    // selected, and a card says which (an
    // editor-owned refusal: a bracket is session state no parser reads, its
    // backstops the sweep's inverted-bracket breach arm). On success
    // the pair is written through that column's one write site
    // (iter_bound_step_write / phase_iter_bound_step_write, so two zeroes
    // clear there too: an erase beside a zero bound is the blank). NOTHING
    // ELSE IS WRITTEN: no undo entry, no dirty
    // re-derive, no render — a bracket is outside the undo domain on both
    // columns. A COMMIT THAT CHANGED THE BOUND RE-LANDS THE EDITED MARKER for
    // the keep-visible alone, as the bound's step does (architect 2026-12-29;
    // GuiWarpMarkersOps::adjust_iter_bound_cents' head): on screen nothing
    // moves, a marker found off screen is centered. The editor closes on
    // every path except the refusal.
    void commit_iter_bound_edit();

    // THE BPM FORM'S FIELD COMMIT (architect 2026-10-29): the dialog line
    // editor's buffer on a BpmField session (AppState::settings_editor,
    // `target` the field, GuiBpmField) judged and written onto the BPM
    // owner's field. THE BUFFER IS THE FIELD'S VALUE ALONE, the name the
    // row's own (kBpmFieldNames; architect 2026-11-19, the line editor's
    // value alone; its label the row's name, editor_label, ui_snapshot.cpp,
    // 2026-11-30); an EMPTY value CLEARS the
    // field (zero, its unset sentinel); any other value is judged by THE
    // FIELD'S OWN READER (read_bpm_beats, read_bpm_tempo — warpmarkers.h). A
    // refusal leaves the editor standing as it was, one sentence on stderr
    // and the card — two classes: the beats grammar, the
    // tempo grammar (the low / high order is the RENDER key's grey, not a
    // field's refusal). On success the field is written — session-only, no undo, no
    // dirty, as every bpm value — and the editor closes; its route's close
    // hook returns to the form (handle_settings_editor_key).
    void commit_bpm_field();
    // THE BPM FORM'S RENDER GATE (the derived-value bracket gate, at the
    // RENDER press, 2026-10-29): with the three fields set and in order
    // (the key's face, bpm_form_button_enabled), true iff the sweep's two
    // ends derive in bracket — the base tempo and scale
    // (compute_base_tempo_scale) and every rescaled marker outside the span
    // (bpm_cell_warp_markers). False cards which wall refused and changes
    // nothing: the form stands. A refusal is not a no-op, so the key does not
    // grey for it.
    bool bpm_sweep_bracket_admits();
    void enter_bpm_mode();
    void exit_bpm_mode();
    // Wipe BOTH stores' session-only iter brackets AND THEIR TIES
    // (2026-09-19, a tie being the bracket's own kind of state) — the single
    // clear every iteration-mode exit route shares, TWO routes: the `i`
    // toggle's turning-off branch and the iteration sweep's success tail
    // (bare `m` is a refusal, not an exit; the load in place is NOT a route
    // — it leaves the mode bit alone, the record at apply_recipe_in_place).
    // It also puts an addressed BOUND cell back on the payload, the cells
    // going with the mode. HISTORY-LESS (2026-09-10): the clear pushes
    // nothing at all, the bracket being outside the undo domain whole, so a
    // wipe is final; callers own the mode flip and repaint.
    void wipe_iter_state();
    // Wipe every marker's session-only bpm state (owner flag, beats,
    // bracket bounds, endpoint). History-less; callers own the repaint. TWO
    // CALLERS: exit_bpm_mode, the mode's one
    // off-chokepoint, and apply_recipe_in_place, where it is a statement
    // over a set that already carries defaults.
    void wipe_bpm_state();

  private:
    // THE PAYLOAD WRITE'S TWO SHARED TAILS (2026-11-10, the editor's commit
    // and the label paste one road each): the refusal's one sentence on
    // stderr and the card, and the changed write's tail — the dirty mark,
    // the lanes' repaint, the target-view re-warp, the re-land on
    // `reland_idx` in both audio views, the render trigger. `group` is the
    // rows a paste over a selection was made on: two or more, the camera is
    // the group's (architect 2026-12-30; reland_written_group,
    // input_handler.h); the editor's commit, one marker's, hands none.
    void card_payload_refusal(const std::string& err);
    void payload_commit_tail(int reland_idx, const std::vector<int>& group);
    // The phase-reset arm of commit_iter_bound_edit above, split out so the
    // two columns' walls and grammars each read straight through. Called with
    // the session's target, side and pending; every belt, refusal and tail is
    // the warp arm's in this column's terms.
    void commit_phase_iter_bound_edit(int idx, MarkerCell side,
                                      const std::string& next);
    // Shared core for the "enter editor on idx" flows. The
    // public wrappers handle their kind-specific eligibility gates
    // and seed-text builders, then delegate here for the rest:
    // target-switching (selection + editor reseat), open-selected
    // seeding, top-strip invalidate, and the camera `road` asks.
    void enter_text_edit(int idx,
                         text_editor::Kind kind,
                         std::string initial_pending,
                         FlagEditorOpen road);
    // THE OPEN'S CAMERA (the definition; FlagEditorOpen, above): by the
    // key, the landing owner's Restore over the marker the open has just
    // landed the playhead on; under the pen, nothing.
    void center_opened_marker(FlagEditorOpen road);
};
