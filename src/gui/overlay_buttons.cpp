#include "overlay_buttons.h"

#include "audio.h"
#include "playback.h"
#include "score_viewer.h"

#include <string>
#include <string_view>

namespace {

using Button = AppState::ModalDialogButton;

// THE RENDER PLAYER'S TEN (PlayerButtonAct's head, app_state.h): each a
// key with its act, its word and hold line off the hint composers
// (render_player_button_hint / _shift_hint) and its face off
// render_player_button_enabled; the fifth lead key LOAD IN PLACE in the
// batch lists and SHARE in the archive's list, the one list each stands in
// (architect 2026-12-08), and the two lamps lit off their own state. On
// this builder and the three below, each button's repeat bit is its
// surface's own predicate (player_button_repeats and its kin, app_state.h;
// the rule at redesign_button_repeats' head): the highlight pairs and the
// score's Prev / Next Page repeat while held.
// THE HINTS' STATE BITS (RenderPlayerHintState, app_state.h), each a
// predicate the act or the face reads:
//   THE PLAY FACE is render_player_play_face (the act's own two forks read
//     without acting): "Pause" only where the press would pause, "Open
//     Folder" on a highlighted folder row (architect 2026-08-31 / 09-01);
//   THE SKIPS' HOLD LINES COMPARE LANDINGS (architect 2026-12-05, the score
//     viewer's rule): the 10 s form's landing against the 3 s form's
//     (render_player_skip_landing, the act's own), so the line drops where
//     the hold lands where the tap does — the item's first 3 s for Skip
//     Back, its last 3 s for Skip Forward — and on a greyed skip;
//   DELETE'S LINE names its list's subjects (in a folder's render list the
//     highlighted render, held the folder; in the folder list the
//     highlighted folder, held every folder), the line standing in both
//     wherever the hold acts, one row or many, lit row or none: one item is
//     all, the rule and its reason at RenderPlayerHintState::
//     delete_shift_differs (app_state.h); in the archive's list the lit
//     render and no line (the asymmetry recorded there, 2026-12-08).
void player_buttons(std::vector<Button>& out, const AppState& app,
                    const GuiPlayback& playback) {
    using Act = AppState::PlayerButtonAct;
    using Folder = AppState::RenderPlayer::Folder;
    const AppState::RenderPlayer& rp = app.render_player;
    RenderPlayerHintState hint;
    hint.play_face = render_player_play_face(app);
    const int64_t rate = rp.rate;
    const auto hold_differs = [&](bool forward) {
        return render_player_skip_landing(app, playback, rate, forward,
                                          /*long_form=*/false) !=
               render_player_skip_landing(app, playback, rate, forward,
                                          /*long_form=*/true);
    };
    hint.skip_back_hold_differs    = hold_differs(/*forward=*/false);
    hint.skip_forward_hold_differs = hold_differs(/*forward=*/true);
    const bool in_archive = rp.folder == Folder::Archive;
    hint.delete_names_render  = rp.folder != Folder::Root;
    hint.delete_shift_differs = render_player_delete_all_actionable(app);
    const auto key = [&](Act act, bool lit = false) {
        Button b;
        b.player_act = act;
        b.lit        = lit;
        b.repeats    = player_button_repeats(act);
        b.enabled    = render_player_button_enabled(app, playback, act);
        b.tooltip    = render_player_button_hint(act, hint);
        b.tooltip2   = render_player_button_shift_hint(act, hint);
        out.push_back(std::move(b));
    };
    key(Act::RepeatOne, rp.repeat_one);
    key(Act::HighlightDown);
    key(Act::HighlightUp);
    key(Act::Up);
    key(in_archive ? Act::Share : Act::LoadInPlace);
    key(Act::Delete);
    key(Act::Archive, in_archive);
    key(Act::SkipBack);
    key(Act::PlayPause);
    key(Act::SkipForward);
}

// THE SCORE VIEWER'S KEYS (ScoreButtonAct's head), on its two faces: the
// three leading keys, Start, End and Clear Range (the trash can, architect
// 2026-12-10), then the soundtrack's transport or the page road's pair;
// PLAY's word the render player's Play key's by the face
// (score_viewer_play_face).
void score_buttons(std::vector<Button>& out, const AppState& app,
                   const GuiPlayback& playback) {
    using Act = AppState::ScoreButtonAct;
    const PlayerPlayFace face = score_viewer_play_face(app);
    const auto key = [&](Act act) {
        Button b;
        b.score_act = act;
        b.repeats   = score_button_repeats(act);
        b.enabled   = score_viewer_button_enabled(app, playback, act);
        b.tooltip   = score_viewer_button_hint(act, face);
        b.tooltip2  = score_viewer_button_shift_hint(app, playback, act);
        out.push_back(std::move(b));
    };
    for (const Act act : {Act::SetStart, Act::SetEnd, Act::ClearRange})
        key(act);
    if (score_viewer_has_soundtrack(app)) {
        key(Act::SkipBack);
        key(Act::PlayPause);
        key(Act::SkipForward);
    } else {
        key(Act::PrevPage);
        key(Act::NextPage);
    }
}

// THE TRIM PRESETS LIST'S EIGHT (TrimPresetsButtonAct's head): the
// highlight pair wearing the player's pair's words, then the six words;
// RENDER'S HOLD LINE "Hold to render all" wherever the hold would act
// (trim_presets_render_all_actionable; architect 2026-11-25).
void trim_presets_buttons(std::vector<Button>& out, const AppState& app) {
    using Act = AppState::TrimPresetsButtonAct;
    for (const Act act : {Act::HighlightDown, Act::HighlightUp}) {
        Button b;
        b.trim_act = act;
        b.repeats  = trim_presets_button_repeats(act);
        b.enabled  = trim_presets_button_enabled(app, act);
        b.tooltip  = render_player_button_hint(
            act == Act::HighlightDown ? AppState::PlayerButtonAct::HighlightDown
                                      : AppState::PlayerButtonAct::HighlightUp,
            RenderPlayerHintState{});
        out.push_back(std::move(b));
    }
    const auto word = [&](Act act, std::string_view w) {
        Button b;
        b.trim_act = act;
        b.repeats  = trim_presets_button_repeats(act);
        b.tooltip  = std::string(w);
        b.enabled  = trim_presets_button_enabled(app, act);
        out.push_back(std::move(b));
    };
    word(Act::Save, "Save");
    word(Act::SaveAs, "Save As");
    word(Act::Rename, "Rename");
    word(Act::Delete, "Delete");
    word(Act::Render, "Render");
    out.back().tooltip2 = trim_presets_button_shift_hint(
        Act::Render,
        /*hold_acts=*/trim_presets_render_all_actionable(app));
    word(Act::Close, kModalCloseLabel);
}

// THE BPM FORM'S TWO (BpmFormButtonAct's head): Cancel, then Render, the
// affirmative last (architect 2026-11-27).
void bpm_form_buttons(std::vector<Button>& out, const AppState& app) {
    using Act = AppState::BpmFormButtonAct;
    const auto word = [&](Act act, std::string_view w) {
        Button b;
        b.bpm_act = act;
        b.tooltip = std::string(w);
        b.enabled = bpm_form_button_enabled(app, act);
        out.push_back(std::move(b));
    };
    word(Act::Cancel, kModalCancelLabel);
    word(Act::Render, "Render");
}

// THE PROJECTS PAGE'S FIVE (ProjectsButtonAct's head; architect
// 2026-12-08, Rename 2026-12-09): the highlight pair wearing the player's
// pair's words, Rename and Delete, the presets' order, then the page's leave
// word, Cancel, the picker's own bit-less button (kModalCancelLabel's rule),
// last as the trim presets' Close is.
void projects_buttons(std::vector<Button>& out, const AppState& app) {
    using Act = AppState::ProjectsButtonAct;
    for (const Act act : {Act::HighlightDown, Act::HighlightUp}) {
        Button b;
        b.projects_act = act;
        b.repeats      = projects_button_repeats(act);
        b.enabled      = projects_button_enabled(app, act);
        b.tooltip      = render_player_button_hint(
            act == Act::HighlightDown ? AppState::PlayerButtonAct::HighlightDown
                                      : AppState::PlayerButtonAct::HighlightUp,
            RenderPlayerHintState{});
        out.push_back(std::move(b));
    }
    const auto word = [&](Act act, std::string_view w) {
        Button b;
        b.projects_act = act;
        b.repeats      = projects_button_repeats(act);
        b.tooltip      = std::string(w);
        b.enabled      = projects_button_enabled(app, act);
        out.push_back(std::move(b));
    };
    word(Act::Rename, "Rename");
    word(Act::Delete, "Delete");
    Button leave;
    leave.tooltip = kModalCancelLabel;
    out.push_back(std::move(leave));
}

} // namespace

std::vector<Button> overlay_buttons(const AppState& app,
                                    const GuiPlayback& playback) {
    using Owner = AppState::FolderOverlay::Owner;
    std::vector<Button> out;
    if (app.render_player.active) {
        player_buttons(out, app, playback);
    } else if (app.picker.active) {
        switch (app.folder_overlay.owner) {
            case Owner::TrimPresets:
                trim_presets_buttons(out, app);
                break;
            case Owner::BpmForm:
                bpm_form_buttons(out, app);
                break;
            case Owner::ProjectPicker:
                projects_buttons(out, app);
                break;
            case Owner::SettingsPage:
            case Owner::ValueList:
            case Owner::AddScore: {
                // THE LEAVE WORD, no act of its own: what leaving does
                // (kModalCancelLabel's rule, app_state.h).
                Button b;
                b.tooltip = app.folder_overlay.owner == Owner::SettingsPage
                                ? kModalCloseLabel
                                : kModalCancelLabel;
                out.push_back(std::move(b));
                break;
            }
            case Owner::None:
            case Owner::Player:
                break;
        }
    } else if (app.score_viewer.active && app.score) {
        score_buttons(out, app, playback);
    }
    return out;
}
