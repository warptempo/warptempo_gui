#pragma once

#include "app_state.h"
#include "phase_reset_propagate.h"
#include "platform.h"
#include "playback_lifecycle.h"
#include "render_player.h"
#include "save_ops.h"
#include "viewport.h"

// Prompt state machine, extracted from main.cpp's inline lambdas. Owns the
// unsaved-work question and the paste-confirm question, and ANSWERS
// the load confirmation (LOAD_IN_PLACE_CONFIRM — one prompt body over two subjects,
// raised by GuiInputHandler::render_player_load_in_place in the player and by
// GuiInputHandler::history_load_in_place in the `h` view, and answered back
// through the input-handler back-pointer below). Two entry points are exposed:
// request_close (called by the platform's close — stock Back's finish,
// platform_android.h's set_on_close — the Open
// project picker's commit and Revert — the ONE close road, which is why the
// render player's close, the picker's close on the exit road and the modal
// editors' abandon all live inside it) and
// activate_response (called by the Answer command's door,
// GuiInputHandler::on_ui_command, for the Material dialog's buttons). The other two former lambdas (open_unsaved,
// proceed) are private helpers; they have no callers outside this cluster.
//
// The save is reached through save_ops (GuiSaveOps::save). viewport, phase_reset_propagate,
// and gui are reached directly.

// WHAT A CLOSE COMPLETES — the one close road, four targets (architect
// 2026-08-27, with the reopen loop; REVERT 2026-09-13; DROP 2026-12-08).
// EXIT is the
// platform close's (Back): the run loop stops and the process ends. REOPEN is
// Open Project's: the run loop stops and gui_main's loop builds the next
// object set around the project the prompt chose (AppState::reopen_project,
// already seated by the commit) — and the projects page's delete of the
// open project's, which asks it with `question_asked` and seats the folder's
// removal beside the name (AppState::reopen_deletes_project, architect
// 2026-12-08) — and the projects page's rename of the open project's, which
// asks the unsaved-work question as Open Project does and seats the folder's
// rename beside the new name (AppState::reopen_renames_project, architect
// 2026-12-09). ITS CANCEL UNSEATS THE REOPEN, the name and the rename
// (activate_response's CLOSE_WINDOW arm, GuiInputHandler::
// cancel_reopen_close), so no rename outlives its own close; the page stands
// as it stood. The unsaved-work question, its answers,
// its Save-failed rung and its session's rule for an answer are IDENTICAL for
// EXIT and REOPEN — only the act the answer completes differs, which is why
// the target is an enum on the request and not a second prompt.
// REVERT is Revert's (Ctrl+Alt+O): it COMPLETES AS A REOPEN, naming the
// project already open, and differs in the QUESTION alone — a revert never
// saves, so a dirty session is asked "Discard unsaved changes and reload?"
// with Cancel / Reload (REVERT_CONFIRM) instead of Discard / Save,
// and a clean one reopens with no question at all.
// DROP is a dropped file's (architect 2026-12-08; file_drop.h's head;
// GuiInputHandler::close_for_drop): it COMPLETES AS A REOPEN of the name the
// user gave the file's project, the placement seated with it
// (AppState::reopen_drop_file), and the loop places the staged file
// between the two sessions before it opens it. Its question is REOPEN'S,
// asked exactly as the Projects page's open asks it, where the open piece
// holds unsaved work and is not the piece replaced; WHERE THE PIECE
// REPLACED IS THE ONE OPEN, the drop asks nothing more (its Replace
// question was the question: `question_asked`), and nothing of the piece is
// saved on the way out, Revert's completion. ITS CANCEL ENDS THE DROP: the
// staging file removed and the placement unseated (activate_response's
// CLOSE_WINDOW arm, GuiInputHandler::cancel_drop_close), the session as it
// stood.
enum class GuiCloseTarget { Exit, Reopen, Revert, Drop };

struct GuiInputHandler;

struct GuiPrompt {
    AppState&             app;
    GuiPlatform&          gui;
    Viewport&             viewport;
    PhaseResetPropagate&  phase_reset_propagate;
    GuiSaveOps&           save_ops;
    GuiPlaybackLifecycle& playback_lifecycle;
    // THE RENDER PLAYER, held for one line of request_close: a close gesture
    // takes the mode down before it asks anything (the editors' half of that
    // same step goes through the back-pointer below). Constructed ahead of this
    // struct in main.cpp, like every other reference here.
    GuiRenderPlayer&      render_player;
    // Back-pointer to the input handler, wired in main.cpp after both are
    // constructed (the input handler holds this prompt by reference, so the
    // dependency is a cycle resolved with a pointer set post-construction —
    // the settings editor's own shape). TWO READERS: the load
    // confirmation, whose Load and Cancel reach the acts that live on
    // GuiInputHandler (confirm_load_in_place, cancel_load_in_place)
    // — the three load acts being private to that struct — and
    // request_close's own closing steps
    // (close_picker on the exit road, and close_modal_editors_no_commit),
    // the picker's close and each editor's exit body living
    // there beside the surfaces themselves.
    GuiInputHandler*      input = nullptr;

    GuiPrompt(AppState&             app_,
              GuiPlatform&          gui_,
              Viewport&             viewport_,
              PhaseResetPropagate&  phase_reset_propagate_,
              GuiSaveOps&           save_ops_,
              GuiPlaybackLifecycle& playback_lifecycle_,
              GuiRenderPlayer&      render_player_)
        : app(app_),
          gui(gui_),
          viewport(viewport_),
          phase_reset_propagate(phase_reset_propagate_),
          save_ops(save_ops_),
          playback_lifecycle(playback_lifecycle_),
          render_player(render_player_) {}

    // Route a close through the unsaved-work prompt when history is dirty;
    // otherwise complete `target` immediately. Centralizes the decision so
    // the platform's close and the Open prompt's commit share
    // identical behaviour, each naming what its close completes — AND WHAT
    // CLOSES BEFORE THE QUIT QUESTION IS STATED HERE, ONCE, for every road:
    // a standing render player comes down at this road's head, a standing
    // picker with it on the EXIT road (close_picker), and with them every
    // standing modal editor, abandoned uncommitted through the input
    // handler's one body (close_modal_editors_no_commit). No caller restates
    // any step, which is what keeps the platform's close (Back) — arriving with
    // no key, so it can run no keyboard arm of its own — from raising the
    // unsaved-work prompt over a mode or an editor that is still up.
    // The platform's close, the Open project picker's open act and
    // Revert share the road; what differs is the target. THE PICKER STAYS
    // UNDER THE REOPEN (architect 2026-10-25, an overlay
    // stands under its own question): with a picker up, the reopen comes
    // only from the picker itself (its pick, its Delete and Rename of the
    // open project — the Delete asking nothing, `question_asked`), so its
    // question stands over its list, Cancel returns to it, and the
    // completion ends it with the session. The revert never meets a picker:
    // its roads are the Open Project key's hold on the main page (no
    // opener's hold under its own page, architect 2026-12-18), and the
    // pull's reload, raised by the Save key's press, which no overlay
    // admits.
    //
    // THE REVERT TARGET ASKS A DIFFERENT QUESTION AND NOTHING ELSE: every step
    // above runs for it unchanged, and a dirty session is
    // asked the discard-only confirmation (open_revert_confirm) where the other
    // three targets ask the unsaved-work question.
    //
    // `question_asked` SKIPS THE QUESTION, for the three roads that have
    // asked their own already: the pull's reload (architect 2026-09-27), whose
    // confirmation "Pull GitHub's newer checkpoint and reload this piece?"
    // (Cancel / Pull) is the discard question, completes its
    // Revert with no second one; the drop replacing the piece that is
    // open (architect 2026-12-08), whose "Replace '<name>'?" was its question
    // (GuiCloseTarget's DROP); and the projects page's delete of the open
    // project (architect 2026-12-08), whose "Delete '<name>'?" was its
    // question, completing its REOPEN of another project with nothing saved
    // (GuiInputHandler::confirm_project_delete).
    void request_close(GuiCloseTarget target, bool question_asked = false);
    void activate_response(char k);

    // EVERY PROMPT IN THE PRODUCT IS A QUESTION, the messaging split's own
    // rule read back into the type (notifications.h): a refusal that answers
    // an act is an EVENT and cards, so no prompt merely shows a sentence. The
    // questions are the unsaved-work question with its save-failed rung, the
    // phase reset paste's confirmation, the load confirmation, the revert
    // confirmation and the pull's, the render player's delete, the Play
    // Renders key's hold's delete, the score viewer's reset and delete, the
    // trim presets' save and delete, the drop's replace and the projects
    // page's delete (DialogTrigger, app_state.h, the one list). The two commit
    // acts, Save and Commit and
    // Force Save and Commit, ask nothing (GuiInputHandler::run_publish_chord,
    // the default title).
    //
    // TWO ASYNCHRONOUS MODAL OPENERS, each CLEARING THE WAY IN ITS OWN BODY
    // first — the rule is that nothing asynchronous raises a modal without
    // doing that: (1) the platform's close (Back) raises the unsaved-work
    // prompt (GuiPrompt::request_close from main.cpp's set_on_close) on the
    // platform's clock, with no key and no gesture behind it, force-ending
    // every live gesture through their release bodies and hiding the floating
    // hint (GuiInputHandler::on_window_close); (2) a complete batch opens
    // the RENDER PLAYER (a single render's success opens nothing, architect
    // 2026-12-21), which raises no modal over the user's work: it
    // REPLACES the progress modal that has stood since the render's press
    // (GuiInputHandler::swap_batch_progress_for_player): the native side
    // resets the progress model and opens the player model, and the Java
    // side shows the player page and dismisses the progress dialog in the
    // same apply pass (OVERLAY before MODAL).

    // Real abandon for an active PASTE_CONFIRM prompt: dismiss the
    // prompt and clear the pending paste anchor, which is the phase reset
    // paste's whole pending state. ONE CALLER: activate_response's cancel
    // answer (the prompt's Cancel button). Safe to call only when a
    // PASTE_CONFIRM prompt is up.
    void cancel_paste_confirmation();

    // Real abandon for a standing LOAD_IN_PLACE_CONFIRM, for a subject that
    // has just been destroyed under it. Its ONE caller is the history
    // prefetch's FAILED-SCAN arrival (GuiInputHandler::on_history_prefetch_ready),
    // which closes the `h` view off a poll and with it clears the walk member
    // the question names — leaving an actionable "Load '<member>' in place?"
    // over the ordinary editor whose Load would find no subject and load
    // nothing, silently. This drops the question and both parked subjects
    // through the answer's own Cancel body, so a subject cannot outlive its
    // question on the asynchronous edge either.
    //
    // IT IS THIS ONE PROMPT KIND AND NOT A GENERAL DISMISS: the trigger test
    // is what makes it safe to call from an edge that knows nothing about
    // which question is standing — an unsaved-work or paste question is left
    // exactly where it was.
    void cancel_load_confirmation();

private:
    void open_unsaved(DialogTrigger t);
    void open_revert_confirm();
    void proceed(DialogTrigger t);

    // The completion the standing CLOSE_WINDOW prompt will run — seated at
    // request_close and read at proceed. A prompt cannot be raised over a
    // prompt (request_close refuses re-entry), so the standing question and
    // this target always belong to the same request.
    GuiCloseTarget close_target_ = GuiCloseTarget::Exit;
};
