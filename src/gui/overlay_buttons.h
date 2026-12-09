#pragma once

// THE STANDING OVERLAY'S BUTTONS, LIVE (architect 2026-11-29, the port to
// real Material 3 components): the one plan of an overlay's buttons, a
// function of the model with no painter in the road. Its two readers are
// the OVERLAY section's writer (ui_snapshot.cpp's write_overlay, the buttons
// a Material surface shows) and the OverlayAct door (input_ui_commands.cpp,
// the button a command names, its act run through
// GuiInputHandler::run_overlay_button); both name a button by the one act
// code (ui_overlay_button_act) computed from the same live plan.
//
// ON SCREEN IS AS PUBLISHED: a Material surface shows the snapshot it was
// built from, and every command it sends carries that snapshot's session;
// a command whose session is no longer the standing overlay's is dropped
// whole (ui_command.h's head), AND ONE WHOSE BUTTON'S WORD HAS SINCE
// CHANGED MATCHES NO BUTTON OF THE LIVE PLAN, the act code naming the word
// the button was shown with (architect 2026-11-29; ui_snapshot.cpp's
// overlay_button_id), so a tap on a face the button has left runs nothing.
// The act a command runs is decided here, against the live model, the
// moment it arrives.
//
// THE PLAN, by the standing overlay (the render player, then the picker's
// contents, then the score viewer: no two stand together), in the order its
// surface lays it:
//   THE RENDER PLAYER: Repeat One, Highlight Next, Highlight Previous, Up a
//     Folder, Load in Place — Share in its seat in the archive's list
//     (architect 2026-12-08) — Delete and the Archive lamp, then the
//     transport's Skip Back, Play / Pause and Skip Forward (PlayerButtonAct's
//     head, app_state.h);
//   THE SCORE VIEWER: Reset, Start and End, then the soundtrack's Back,
//     Play / Pause and Forward, or the page road's Previous and Next
//     (ScoreButtonAct's head);
//   THE TRIM PRESETS LIST: the highlight pair, then Save, Save As, Rename,
//     Delete, Render and Close (TrimPresetsButtonAct's head);
//   THE BPM FORM: Cancel, then Render (BpmFormButtonAct's head);
//   THE PROJECT PICKER (the projects page): the highlight pair, Delete, then
//     its leave word, Cancel (ProjectsButtonAct's head, architect
//     2026-12-08);
//   THE SETTINGS PAGE, THE VALUE LIST AND THE ADD SCORE LIST: their one
//     leave word, no act vocabulary of its own (Close under the settings
//     page, Cancel under the other two: kModalCancelLabel's rule,
//     app_state.h).
// Each button carries its act, its word (`tooltip`: the act's own name as
// it stands now, the player's and the score viewer's off their hint
// composers), its hold line (`tooltip2`: what the long press does, empty
// where it does nothing different), its live face (`enabled`, the act's own
// truthful predicate; `lit`, the player's two lamps, Repeat One and Archive)
// and no box. Empty
// where no overlay stands.

#include "app_state.h"

#include <vector>

class GuiAudio;
class GuiPlayback;

std::vector<AppState::ModalDialogButton> overlay_buttons(
    const AppState& app, const GuiAudio& audio, const GuiPlayback& playback);
