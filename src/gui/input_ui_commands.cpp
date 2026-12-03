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
// THE KEY TAP IS THE ONE COMMAND WITH NO SESSION (the main page is none):
// its door, ui_key_tap in input_pointer.cpp beside the chord table it reads,
// judges the tap instead by the key's bits as last published and the glyph
// the key wore when it was tapped.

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

// A BYTE OFFSET INTO `text`, clamped into it and stepped back onto a UTF-8
// codepoint boundary (the editors' invariant, text_editor.h's head): the
// sender converts whole Java characters, so a well-formed offset is
// untouched.
int editor_offset(const std::string& text, int64_t offset) {
    int at = static_cast<int>(
        std::clamp<int64_t>(offset, 0, static_cast<int64_t>(text.size())));
    while (at > 0 && at < static_cast<int>(text.size()) &&
           (static_cast<unsigned char>(text[static_cast<size_t>(at)]) &
            0xC0u) == 0x80u)
        --at;
    return at;
}

} // namespace

void GuiInputHandler::on_ui_command(const GuiUiCommand& cmd) {
    using Kind = GuiUiCommand::Kind;
    switch (cmd.kind) {
    case Kind::KeyTap:
        ui_key_tap(static_cast<int>(cmd.a),
                   (cmd.flags & GuiUiCommand::kHeld) != 0,
                   static_cast<int>(cmd.b));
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
             overlay_buttons(app, audio, playback)) {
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

    // A CARD'S DISMISSAL: this project's cards (the epoch), then the card's
    // own dismissal (GuiNotifications::dismiss, which asks whether the card
    // still stands).
    case Kind::CardDismiss:
        if (cmd.session != ui_snapshot_notices_epoch()) return;
        if (cmd.a <= 0) return;
        notifications.dismiss(static_cast<uint64_t>(cmd.a));
        return;

    // THE PROGRESS PAGE'S CANCEL: the live page's session, no question over
    // it (a question owns the page while it stands), then the batch's cancel
    // road (cancel_batch_progress).
    case Kind::ProgressCancel:
        if (!app.batch_progress.active ||
            app.batch_progress.session != cmd.session)
            return;
        if (app.prompt.active) return;
        cancel_batch_progress();
        return;

    // THE EDITOR'S THREE. The chrome's field owns the typing, so each
    // command that reads the text BRINGS IT: the field's whole text replaces
    // the editor's through THE ONE INCOMING FILTER (text_editor::
    // replace_selection, the whole text selected first, as the extra keys'
    // rewrite does), a text past the editor's cap refused whole with the
    // field's own card (kFieldFullCard) and nothing run. Then THE EDITOR'S
    // OWN KEY goes through on_key: Return for the commit, Escape for the
    // cancel, Up / Down / the pass key / Tab for the extra keys, each under
    // the keyboard-modal gate and the extra keys' live predicate
    // (step_keys_live, pass_key_live, tab_key_live; flag_editor.h). A REFUSED
    // COMMIT LEAVES THE EDITOR STANDING, its owner's sentence raised, and the
    // EDITOR section says the text it holds.
    //
    // THE REFUSAL'S ROAD IS DECIDED HERE ALONE (architect 2026-12-01: "we
    // follow the spec unless there's a reason to discuss it"; Material's
    // text field shows a refused input on its own error line under the
    // field, TextInputLayout.setError). The refusing owners raise their
    // sentences as cards, as everywhere (notifications.notify; the
    // inventory's EVERY REFUSED FIELD'S REASON, notifications.h), and every
    // commit reaches them through this door, so the fork stands where they
    // meet: OVER A ONE-FIELD DIALOG EDITOR'S COMMIT (a settings value, a
    // trim preset's name, a BPM form field: dialog_editor_session) the
    // normal cards raised are HELD (GuiNotifications::hold_normal_cards),
    // the cap's own kFieldFullCard among them; then, where the same session
    // still stands, the commit was refused and the newest held sentence is
    // THE FIELD'S ERROR LINE (text_editor::State::refusal, its count moved so
    // the same sentence twice crosses twice), and no timed notice is raised
    // for it; every other held card (a commit that closed the editor and
    // carded on its way, the device config's write failure or the projects
    // path's applies card) is pushed as raised. THE MARKER'S ROW (a flag's,
    // an iteration bound's editor) has no room under its field and keeps the
    // timed notice; an extra key's refusal is no commit and stays a timed
    // notice on either shape. THE LINE ENDS AT THE SESSION'S NEXT ACT: every
    // editor command clears it before it runs (the chrome clears its own
    // copy at the user's next change of the text, EditorSurface).
    case Kind::EditorCommit:
    case Kind::EditorCancel:
    case Kind::EditorKey: {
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
        if (cmd.kind == Kind::EditorCommit && app.dialog_editor_session() != 0) {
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
        if (!take_text()) return;
        if (cmd.kind == Kind::EditorCommit) {
            on_key(GuiKeys::Return, GuiInputState{});
            return;
        }
        // THE EXTRA KEY ACTS ON THE TEXT WHERE THE FIELD'S SELECTION STANDS:
        // the anchor and the caret as the field has them, byte offsets
        // seated on codepoint boundaries (a caret alone where they meet).
        const int anchor = editor_offset(ed->pending, cmd.a);
        const int caret  = editor_offset(ed->pending, cmd.b);
        if (ed->cursor_pos != caret ||
            (text_editor::has_selection(*ed) ? ed->selection_anchor
                                             : ed->cursor_pos) != anchor) {
            ed->cursor_pos       = caret;
            ed->selection_anchor = anchor != caret ? anchor : -1;
        }
        GuiKey key = 0;
        switch (cmd.flags) {
            case GuiUiCommand::kEditorKeyUp:      key = GuiKeys::Up; break;
            case GuiUiCommand::kEditorKeyDown:    key = GuiKeys::Down; break;
            case GuiUiCommand::kEditorKeyInherit: key = GuiKeys::Pass; break;
            case GuiUiCommand::kEditorKeyTab:     key = GuiKeys::Tab; break;
            default: return;
        }
        on_key(key, GuiInputState{});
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
    // it: the paused transport plays on from its pause); a Cancel commits
    // nothing and leaves a paused transport paused. `a` is the SCRUB
    // section's position, clamped into its length. A gesture stands between
    // its Begin and its End or Cancel (ui_scrub_). ONE BEGIN TAKES THE KNOB: a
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
                // shows the page holding the paused cursor): a cancel's
                // return and the page road's commit read it.
                ui_scrub_.press_page = app.score_viewer.page;
            }
            return;
        }
        if (!ui_scrub_.active || ui_scrub_.session != cmd.session) return;
        if (phase == GuiUiCommand::kScrubCancel) {
            const UiScrub ended = ui_scrub_;
            ui_scrub_ = UiScrub{};
            if (score) score_viewer->display_page(ended.press_page);
            return;
        }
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
