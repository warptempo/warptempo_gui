// THE MATERIAL CHROME'S COMMANDS, THEIR DOORS (architect 2026-11-29, the port
// to real Material 3 components; ui_command.h's GuiUiCommand is the
// vocabulary's one statement). One command per act of a Material view,
// handed here on the loop thread in its place among the touches (main.cpp's
// hook, which drops a command under the open's hold before this; one sent
// between two projects waits in the queue and meets the next project's
// hold).
//
// THE RULE EVERY DOOR KEEPS: A COMMAND ACTS ONLY ON THE SURFACE IT WAS SENT
// FROM. The view the user touched showed a snapshot (ui_snapshot.cpp), the
// command carries that snapshot's session, and a command whose session is no
// longer the live surface's is dropped whole: INPUT ACTS ON THE PICTURE LAST
// SHOWN (architect 2026-11-29) under an asynchronous chrome. Behind that
// compare EACH DOOR RUNS THE SURFACE'S OWN ACT BODY (an answer's road, a
// row's open, the overlays' one act body, the editor's own key), so its
// refusals, cards and damage are that act's own and nothing is decided
// twice.
//
// THE KEY TAP IS THE ONE ACT WITH NO SESSION (the main page is none):
// its door, ui_key_tap in input_pointer.cpp beside the chord table it reads,
// judges the tap instead by the key's bits as last published and the glyph
// the key wore when it was tapped. A held key's run tells the target render
// its two edges here, each step's run bit and the run's end (KeyRunEnd, no
// session either, which acts on no surface): the preview's dispatch waits
// for the release (GuiTargetRender's THE HELD KEY'S RUN). EACH STEP'S RUN
// BIT, and it alone, also marks its act a run's step
// (GuiCameraFlight::run_step), which paces what the step moves on the
// canvas in place of a spring: the map's blend's share, the camera, a
// flag's Move (canvas_scroll.h's THE PACED SHARE); the run's end tells
// them nothing. A MENU'S OPEN IS THE THIRD WITH NO SESSION (MenuOpen: the
// main page's two menus' keys, no roster keys): its door, ui_menu_open
// beside the key tap's, stops a live play and acts on nothing else.

#include "input_handler.h"

#include "folder_overlay.h"
#include "notifications.h"
#include "overlay_buttons.h"
#include "score_viewer.h"
#include "text_editor.h"
#include "ui_command.h"
#include "ui_snapshot.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace {

// THE EDITOR THAT STANDS, the one whose session the EDITOR section carries
// (ui_snapshot.cpp's write_editor, the same two-rung walk): the value
// sub-page's line editor, else the marker lane's; null with none.
text_editor::State* standing_editor(AppState& app) {
    if (app.dialog_editor_session() != 0) return &app.settings_editor;
    if (text_editor::is_active(app.top_flag_editor))
        return &app.top_flag_editor;
    return nullptr;
}

} // namespace

void GuiInputHandler::on_ui_command(const GuiUiCommand& cmd) {
    using Kind = GuiUiCommand::Kind;
    switch (cmd.kind) {
    // A KEY'S TAP. A STEP OF A HELD KEY'S RUN (kRun) tells the target render
    // the run stands ON ARRIVAL, before the tap is judged and whether or not
    // the door then admits it: the bit says what the chrome is doing, not
    // what the tap did (GuiTargetRender's THE HELD KEY'S RUN). AND IT MARKS
    // THIS ACT A RUN'S STEP (GuiCameraFlight::run_step, lowered at the
    // act's entry, which main.cpp's hook ran ahead of this door, and read
    // by the act's paced motions and at its end: canvas_scroll.h's THE
    // PACED SHARE), on arrival too: a step that moves nothing paces
    // nothing. The step is then judged as any tap is; a tap without the
    // bit raises neither.
    case Kind::KeyTap:
        if ((cmd.flags & GuiUiCommand::kRun) != 0) {
            target_render.key_run_stands();
            app.camera_flight.run_step = true;
        }
        ui_key_tap(static_cast<int>(cmd.a),
                   (cmd.flags & GuiUiCommand::kHeld) != 0,
                   static_cast<int>(cmd.b));
        return;

    // THE END OF A HELD KEY'S RUN: the target render is told, and nothing
    // else — no key is judged, nothing is tapped, and it reaches here with
    // no camera act around it, being no act (main.cpp's hook;
    // GuiTargetRender's THE HELD KEY'S RUN). THE CANVAS IS NOT TOLD: a
    // paced ride — the map's share, the camera's, a flag's Move — goes on
    // to its landing and stands there (canvas_scroll.h's THE PACED SHARE,
    // THE RUN'S END). One pointer, one
    // run: `a` names the key and is not read.
    case Kind::KeyRunEnd:
        target_render.key_run_ended();
        return;

    // A MENU'S OPEN: its door (ui_menu_open, input_pointer.cpp, beside the
    // key tap's, whose page terms it shares), which stops a live play and
    // does nothing else. Like the run's end it reaches here with no camera
    // act around it (main.cpp's hook says why).
    case Kind::MenuOpen:
        ui_menu_open();
        return;

    // A QUESTION'S ANSWER: the live question's session, and Cancel's '\x1b'
    // (every question's dismissal, Back or a tap outside, whether or not its
    // table shows a Cancel button: PromptState's fact (ii)) or a key of its
    // live answers (PromptState::answers), then the prompt's one answer
    // road (GuiPrompt::activate_response). The answer names its question by
    // session, so it cannot answer one the user has not seen (a question
    // replacing a question, the save-failed rung, takes a new session).
    case Kind::Answer: {
        if (!app.prompt.active || app.prompt.session != cmd.session) return;
        if (cmd.a == static_cast<int64_t>(
                         static_cast<unsigned char>('\x1b'))) {
            prompt.activate_response('\x1b');
            return;
        }
        for (const PromptAnswer& live : app.prompt.answers) {
            if (static_cast<int64_t>(static_cast<unsigned char>(live.key)) ==
                cmd.a) {
                prompt.activate_response(live.key);
                return;
            }
        }
        return;
    }

    // AN OVERLAY BUTTON'S ACT: the standing overlay's session (the OVERLAY
    // section's: the render player's, the picker's or the score viewer's),
    // no question or progress page over it (the overlay waits under the
    // page, its acts with it), the button of the LIVE PLAN that carries the
    // act code — its act and the word it wears now, so a button tapped on a
    // word it has since left finds none (overlay_buttons.h,
    // ui_overlay_button_act) — and then THE
    // OVERLAYS' ONE ACT BODY (run_overlay_button), which reads the live
    // plan's enabled bit and hands the hold to the acts that admit one.
    case Kind::OverlayAct: {
        const uint64_t live =
            app.render_player.active ? app.render_player.session
            : app.picker.active      ? app.picker.session
            : app.score_viewer.active ? app.score_viewer.session
                                      : 0;
        if (live == 0 || live != cmd.session) return;
        if (modal_page_stands(app)) return;
        if (cmd.a == 0) return;
        for (const AppState::ModalDialogButton& b :
             overlay_buttons(app, playback)) {
            if (static_cast<int64_t>(ui_overlay_button_act(app, b)) != cmd.a)
                continue;
            (void)run_overlay_button(b, (cmd.flags & GuiUiCommand::kHeld) != 0);
            return;
        }
        return;
    }

    // A LIST ROW'S TAP: the listing must be the one the row was shown in
    // (FolderOverlay::listing) and no question or progress page may stand
    // over it; then the row's tap, both halves (an inert row is no choice,
    // the highlight seats on the row where its owner seats one — never under
    // the project picker, folder_overlay_highlight_row — the row opens).
    case Kind::RowTap: {
        if (!folder_overlay::stands(app) ||
            app.folder_overlay.listing != cmd.session)
            return;
        if (modal_page_stands(app)) return;
        const int n = static_cast<int>(app.folder_overlay.rows.size());
        if (cmd.a < 0 || cmd.a >= n) return;
        const int row = static_cast<int>(cmd.a);
        if (folder_overlay::row_is_inert(app, row)) return;
        folder_overlay_highlight_row(row);
        folder_overlay_open_row(row);
        return;
    }

    // A LIST ROW'S SLIDER (architect 2026-12-29; the settings page's slider
    // row, settings_editor.h's THE SLIDER KEYS): the listing must be the one
    // the slider was shown in, as a row's tap; then the slider's own act
    // (settings_page_slide), a Move putting the held handle's value in
    // force and an End committing the value it is lifted on. UNDER A
    // QUESTION OR THE PROGRESS PAGE THE PAGE TAKES NO ACT, as a row's tap
    // takes none, AND THE END STILL LETS THE HANDLE GO, committing nothing:
    // the hold never outlives its drag (AppState::FolderOverlay::
    // slider_hold), so the row and the gain are the config's value again.
    case Kind::RowSlide: {
        if (!folder_overlay::stands(app) ||
            app.folder_overlay.listing != cmd.session)
            return;
        const bool lift = cmd.flags == GuiUiCommand::kSlideEnd;
        if (!lift && cmd.flags != GuiUiCommand::kSlideMove) return;
        if (modal_page_stands(app)) {
            if (lift) app.folder_overlay.slider_hold.reset();
            return;
        }
        const int n = static_cast<int>(app.folder_overlay.rows.size());
        if (cmd.a < 0 || cmd.a >= n) return;
        settings_page_slide(static_cast<int>(cmd.a), cmd.b, lift);
        return;
    }

    // A CARD'S DISMISSAL: this project's cards (the epoch), then the card's
    // own dismissal (GuiNotifications::dismiss, which asks whether the card
    // still stands).
    case Kind::CardDismiss:
        if (cmd.session != ui_snapshot_notices_epoch()) return;
        if (cmd.a <= 0) return;
        notifications.dismiss(static_cast<uint64_t>(cmd.a));
        return;

    // THE PROGRESS PAGE'S CANCEL: the live page's session, no question over
    // it (a question owns the page while it stands), then the render's cancel
    // road, a single render's or a batch's (cancel_batch_progress), whose
    // copy arm is the drop's copy's.
    case Kind::ProgressCancel:
        if (!app.batch_progress.active ||
            app.batch_progress.session != cmd.session)
            return;
        if (app.prompt.active) return;
        cancel_batch_progress();
        return;

    // THE EDITOR'S TWO, ITS COMMIT AND ITS CANCEL, ONE RULE FOR EVERY
    // EDITOR (each the one-field dialog, EditorSurface). The chrome's field
    // owns the typing, so the commit BRINGS THE TEXT: the field's whole text
    // replaces the editor's through THE ONE INCOMING FILTER (text_editor::
    // replace_selection, the whole text selected first), a text past the
    // editor's cap refused whole with the field's own card (kFieldFullCard)
    // and nothing run. Then THE EDITOR'S OWN KEY goes through on_key: Return
    // for the commit, Escape for the cancel, under the keyboard-modal gate. A
    // REFUSED COMMIT LEAVES THE EDITOR STANDING, its owner's sentence raised,
    // and the EDITOR section says the text it holds.
    //
    // THE REFUSAL'S ROAD IS DECIDED HERE ALONE (architect 2026-12-01: "we
    // follow the spec unless there's a reason to discuss it"; 2026-12-03, the
    // marker's editor the same dialog as the others: "make the flag editor a
    // regular osk like the settings osks"; Material's text field shows a
    // refused input on its own error line under the field,
    // TextInputLayout.setError). The refusing owners raise their sentences as
    // cards, as everywhere (notifications.notify; the inventory's EVERY
    // REFUSED FIELD'S REASON, notifications.h), and every commit reaches them
    // through this door, so the fork stands where they meet: OVER EVERY
    // EDITOR'S COMMIT the normal cards raised are HELD
    // (GuiNotifications::hold_normal_cards), the cap's own kFieldFullCard
    // among them; then, where the same session still stands, the commit was
    // refused and the newest held sentence is THE FIELD'S ERROR LINE
    // (text_editor::State::refusal, its count moved so the same sentence
    // twice crosses twice), and no timed notice is raised for it; every other
    // held card (a commit that closed the editor and carded on its way, the
    // device config's write failure or the projects path's applies card) is
    // pushed as raised. THE LINE ENDS AT THE SESSION'S NEXT ACT: every editor
    // command clears it before it runs (the chrome clears its own copy at the
    // user's next change of the text, EditorSurface).
    case Kind::EditorCommit:
    case Kind::EditorCancel: {
        text_editor::State* ed = standing_editor(app);
        if (ed == nullptr || ed->session != cmd.session) return;
        if (app.prompt.active || app.batch_progress.active) return;
        ed->refusal.clear();
        if (cmd.kind == Kind::EditorCancel) {
            on_key(GuiKeys::Escape, GuiInputState{});
            return;
        }
        const auto take_text = [&]() {
            if (ed->pending == cmd.text) return true;
            const text_editor::State before = *ed;
            if (ed->pending.empty()) {
                ed->selection_anchor = -1;
                ed->cursor_pos       = 0;
            } else {
                ed->selection_anchor = 0;
                ed->cursor_pos = static_cast<int>(ed->pending.size());
            }
            if (!text_editor::replace_selection(*ed, cmd.text)) {
                *ed = before;
                notifications.notify(AppState::NotificationClass::Normal,
                                     kFieldFullCard);
                return false;
            }
            return true;
        };
        std::vector<std::string> held;
        notifications.hold_normal_cards(&held);
        if (take_text()) on_key(GuiKeys::Return, GuiInputState{});
        notifications.hold_normal_cards(nullptr);
        text_editor::State* still = standing_editor(app);
        if (!held.empty() && still != nullptr &&
            still->session == cmd.session) {
            still->refusal = std::move(held.back());
            ++still->refusals;
            held.pop_back();
        }
        for (std::string& card : held)
            notifications.notify(AppState::NotificationClass::Normal,
                                 std::move(card));
        return;
    }

    // A SCRUB'S GESTURE, THE SCRUBS' ONE RULE on a position instead of a
    // pixel (input_pointer.cpp's THE SCORE VIEWER'S SCRUB block states the
    // rule and its rulings): THE SOUND PAUSES WHILE THE KNOB IS HELD, a
    // sounding transport paused at Begin; a Move seeks nothing (the score
    // viewer shows the page under the knob, display only); THE DROP COMMITS,
    // End seeking to the dropped position and a transport the gesture paused
    // playing on from it, never through the play key's end rule; A KNOB
    // DROPPED WHERE IT WAS TAKEN SEEKS NOTHING (an End with no Move before
    // it: the paused transport plays on from its pause). `a` is the SCRUB
    // section's position, clamped into its length. A gesture stands between
    // its Begin and its End (ui_scrub_). ONE BEGIN TAKES THE KNOB: a
    // Begin of the session whose gesture already stands changes nothing
    // (the chrome sends one a touch, and the door does not let a second one
    // reset the pause it records). WHILE A DRAG HOLDS THE KNOB THE SECTION
    // FOLLOWS IT: each Move on a time scrub carries its position
    // (UiScrub::carried), and write_scrub spells the position and the time
    // label from it, so the time beside the slider is the drop's time; the
    // page road's Move shows its page itself.
    case Kind::Scrub: {
        const uint32_t phase = cmd.flags;
        const bool player = app.render_player.active &&
                            app.render_player.session == cmd.session;
        const bool score  = !player && app.score_viewer.active &&
                            score_viewer != nullptr && app.score &&
                            app.score_viewer.session == cmd.session;
        if (!player && !score) {
            if (ui_scrub_.session == cmd.session) ui_scrub_ = UiScrub{};
            return;
        }
        if (modal_page_stands(app)) return;
        if (phase == GuiUiCommand::kScrubBegin) {
            if (ui_scrub_.active && ui_scrub_.session == cmd.session) return;
            if (player ? !player_scrub_takes_press()
                       : !score_scrub_takes_press())
                return;
            ui_scrub_ = UiScrub{};
            ui_scrub_.active  = true;
            ui_scrub_.session = cmd.session;
            if (player) {
                ui_scrub_.was_live =
                    app.render_player.transport ==
                    AppState::RenderPlayer::Transport::Live;
                if (ui_scrub_.was_live) render_player.pause();
            } else {
                ui_scrub_.was_live =
                    score_viewer_has_soundtrack(app) &&
                    app.score_viewer.transport ==
                        AppState::ScoreViewer::Transport::Live;
                if (ui_scrub_.was_live) score_viewer->pause();
                // The page the knob's taking found, after the pause (which
                // shows the page holding the paused cursor): the page road's
                // commit reads it.
                ui_scrub_.press_page = app.score_viewer.page;
            }
            return;
        }
        if (!ui_scrub_.active || ui_scrub_.session != cmd.session) return;
        if (phase != GuiUiCommand::kScrubMove &&
            phase != GuiUiCommand::kScrubEnd)
            return;
        if (player) {
            const int64_t frames = app.render_player.frames;
            const int64_t at = std::clamp<int64_t>(cmd.a, 0, frames);
            if (phase == GuiUiCommand::kScrubMove) {
                ui_scrub_.moved    = true;
                ui_scrub_.carried  = true;
                ui_scrub_.position = at;
                return;
            }
            const UiScrub ended = ui_scrub_;
            ui_scrub_ = UiScrub{};
            const std::optional<int64_t> drop =
                ended.moved ? std::optional<int64_t>(at) : std::nullopt;
            if (ended.was_live &&
                app.render_player.transport !=
                    AppState::RenderPlayer::Transport::Live) {
                render_player.resume_at(
                    drop ? *drop : app.render_player.resume_frame);
            } else if (drop) {
                render_player.seek_to(*drop);
            }
            return;
        }
        if (!score_viewer_has_soundtrack(app)) {
            // THE PAGE ROAD: the position is a page of the range.
            const ScoreViewerRange r = score_viewer_range(app);
            const int page = r.first + static_cast<int>(std::clamp<int64_t>(
                                           cmd.a, 0, r.count() - 1));
            if (phase == GuiUiCommand::kScrubMove) {
                ui_scrub_.moved = true;
                score_viewer->display_page(page);
                return;
            }
            const UiScrub ended = ui_scrub_;
            ui_scrub_ = UiScrub{};
            if (ended.moved) score_viewer->display_page(page);
            if (app.score_viewer.page != ended.press_page)
                score_viewer->write_page_position();
            return;
        }
        const ScoreFrameRange fr = score_viewer_frame_range(app);
        const int64_t at =
            fr.begin + std::clamp<int64_t>(cmd.a, 0, fr.length());
        if (phase == GuiUiCommand::kScrubMove) {
            ui_scrub_.moved    = true;
            ui_scrub_.carried  = true;
            ui_scrub_.position = at - fr.begin;
            score_viewer->display_page(score_page_for_position(app, at));
            return;
        }
        const UiScrub ended = ui_scrub_;
        ui_scrub_ = UiScrub{};
        const std::optional<int64_t> drop =
            ended.moved ? std::optional<int64_t>(at) : std::nullopt;
        if (ended.was_live) {
            score_viewer->play_from(
                drop ? *drop : active_view_state(app).score_position);
        } else if (drop) {
            score_viewer->seek_to(*drop);
        }
        return;
    }
    }
}
