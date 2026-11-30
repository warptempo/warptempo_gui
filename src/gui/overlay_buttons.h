#pragma once

// THE STANDING OVERLAY'S BUTTONS, LIVE (architect 2026-11-29, the port to
// real Material 3 components): the one plan of an overlay's buttons, a
// function of the model with no painter in the road. Its readers are the
// OVERLAY section's writer (ui_snapshot.cpp's write_overlay, the buttons a
// Material surface shows), the OverlayAct door (input_ui_commands.cpp, the
// button a command names, its act run through
// GuiInputHandler::run_overlay_button) and the score viewer's painted row
// (paint_handler.cpp's paint_modal_dialog, which seats these on its row and
// publishes them with their boxes in AppState::modal_dialog).
//
// ON SCREEN IS AS PUBLISHED: a Material surface shows the snapshot it was
// built from, and every command it sends carries that snapshot's session;
// a command whose session is no longer the standing overlay's is dropped
// whole (ui_command.h's head), so the act a command runs is decided here,
// against the live model, the moment it arrives.
//
// THE PLAN, by the standing overlay (the render player, then the picker's
// contents, then the score viewer: no two stand together), in the order its
// surface lays it:
//   THE RENDER PLAYER: Repeat One, Highlight Next, Highlight Previous, Up a
//     Folder, Load in Place, Delete, then the transport's Home, Play / Pause
//     and Next Track (PlayerButtonAct's head, app_state.h);
//   THE SCORE VIEWER: Reset, Start and End, then the soundtrack's Back,
//     Play / Pause and Forward, or the page road's Previous and Next
//     (ScoreButtonAct's head);
//   THE TRIM PRESETS LIST: the highlight pair, then Save, Save As, Rename,
//     Delete, Render and Close (TrimPresetsButtonAct's head);
//   THE BPM FORM: Cancel, then Render (BpmFormButtonAct's head);
//   THE PROJECT PICKER, THE SETTINGS PAGE AND THE VALUE LIST: their one
//     leave word, no act vocabulary of its own (Close under the settings
//     page, Cancel under the other two: kModalCancelLabel's rule,
//     app_state.h).
// Each button carries its act, its word (`tooltip`: the act's own name as
// it stands now, the player's and the score viewer's off their hint
// composers), its hold line (`tooltip2`: what the long press does, empty
// where it does nothing different), its live face (`enabled`, the act's own
// truthful predicate; `lit`, the player's Repeat One) and no box. Empty
// where no overlay stands.

#include "app_state.h"

#include <vector>

class GuiAudio;
class GuiPlayback;

std::vector<AppState::ModalDialogButton> overlay_buttons(
    const AppState& app, const GuiAudio& audio, const GuiPlayback& playback);
