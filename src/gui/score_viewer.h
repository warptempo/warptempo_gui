#pragma once

// THE SCORE VIEWER (architect 2026-10-26) — the movement's sheet music ONE
// PAGE AT A TIME, "like the media player, with the page centered, zoomed to
// fit onto the available area". Each movement's score is its project's own
// `score/` folder and nothing else (score_folder_of, score_pages.h;
// architect 2026-12-09: "Yes, the score path should go. I would then upload a
// fresh zip to each project"), the score viewer's own file
// (score_viewer_file.h) holding the range and the positions; the
// folder is tools/score_extract.py's output, read at the load
// (score_pages.h). The
// viewer's page numbers are pages.txt's, never the printed ones.
//
// IT PLAYS ITS OWN SOUNDTRACK AND NEVER FOLLOWS THE GUI (architect
// 2026-10-26: "the score player is essentially a separate media player.
// It has nothing to do with what's going on in the GUI, other than I would
// manually be keeping them both in sync; there's no mechanism for doing that
// automatically"; the afternoon's "no tolerance, no intelligent sync … it's
// not going to work" stands for the GUI's playhead): the viewer plays the
// score folder's audio.wav (score_audio.h, AppState::score_audio — the
// video's own soundtrack, which pages.txt was cut from), and nothing of the
// GUI's transport moves: its open takes the modal-open stop like every
// overlay (GuiPlaybackLifecycle::stop_playback_for_modal_open's table), the
// project's playhead rests where it was, and the engine is
// rebound to the project's own buffer at the close.
//
// WHAT IT IS AND WHERE IT STANDS: an OVERLAY of the interface class — its
// opener key (the SCORE key, bare `m`) sits lit and closes it, and it stands
// under its own questions (CLEAR RANGE's two: its press's range reset, its
// hold's delete) — SHOWN AS A FULL-SCREEN PAGE LIKE EVERY
// OTHER (architect 2026-12-06: "I don't need GPU painting for the score. I
// mean, it's basically a slideshow"; ScoreSurface.java, on the pages' one
// shell, PageShell.java): its top bar, THE PAGE'S PICTURE in a stock image
// view, SCALED TO FIT by the smaller of the two ratios and centered on both
// axes, the rest the page's own ground, and its keys and its scrub in the
// page's foot row, the render player's, off the OVERLAY, SCRUB and SCORE
// PAGE sections (overlay_buttons.h, ui_snapshot.cpp's write_scrub and
// write_score_page); the page's back arrow and the system's Back send the
// SCORE key's tap. NOTHING OF IT IS ON THE CANVAS OR ON THE MAIN PAGE'S
// ROWS: under its page's window the canvas is the main page's picture, as
// under the render player's page. It is an overlay owner of the OVERLAY
// section, ranked with
// the player and the picker, and NO TAB SWITCH HAPPENS UNDER IT ("just like
// with other modals"): its veil admits one key of the roster, the SCORE key
// (overlay_admits_button) and its router that key's chord alone,
// so the active tab is the viewer's for its whole life. Its state is AppState::ScoreViewer and the
// piece's range keys (app_state.h); this struct owns the acts.
//
// HOW IT COMES AND GOES: THE PAGE AS EVERY PAGE DOES, forward in and
// backward out (PageShell's THE MOTION); the open and the close themselves
// are at once.
//
// TWO FACES OF THE VIEWER'S ROW, decided by whether the soundtrack is present
// (loaded or loading, GuiScoreAudio::present; architect 2026-10-26:
// "when there's audio, the scrub should just be a media player scrub, just
// like the render player's. The page numbers should not be included at all
// if there's audio. Everything — the playback, the scrub — should be frame
// and/or time based. No pages. Pages are only kept in the background"):
//   * THE MEDIA PLAYER'S, with the soundtrack (THE TRANSPORT FLUSH RIGHT
//     AND THE OTHER KEYS AT THE LEFT on both faces, the render
//     player's row's sides, architect 2026-11-10; in the row's order START,
//     END and CLEAR RANGE (the trash can, the head's THE VIEWING RANGE and
//     THE DELETE), the scrub, the time
//     label or the page cell, the
//     transport — NO CLOSE (architect 2026-11-11): the lit
//     SCORE key is the way out, its hover name Close there, the page's back
//     arrow and the system's Back sending its tap, ScoreSurface.java): BACK,
//     PLAY / PAUSE and FWD
//     flush right, a deck's order (the render player's transport seats, PLAY
//     its key and its glyph — score_viewer_play_face — in the second as the
//     player's stands between its two skips), THE SKIPS (architect
//     2026-10-27): BACK and FWD skip the soundtrack 3 s back / forward at its
//     own rate, their long press 10 s (score_viewer_skip_landing, the one
//     landing the act and the face ask) — each a seek_to;
//     THE SCRUB (the render player's, its domain
//     the viewing range's FRAMES: the knob at the cursor, a tap on the track
//     jumping it, a drag CARRYING it and seeking nothing, the page
//     holding the frame under it SHOWN LIVE, display only — architect
//     2026-10-27, "the picture follows the thumb, the sound waits for
//     the lift" — THE SEEK AT THE DROP, the position written with it —
//     architect 2026-10-26, "no scrubbing" — and, the score's own, THE SOUND
//     PAUSED WHILE THE SCRUB IS HELD: a live soundtrack paused at the Begin
//     and playing on from where the knob dropped — architect
//     2026-10-26, "it wouldn't start playing until I commit by
//     dropping the thumb"), THE TIME LABEL (the render player's,
//     verbatim: "<elapsed> / <length>", the elapsed time within the range
//     and the range's length in whole seconds, floored, architect
//     2026-11-25; UNDER A HELD SCRUB THE ELAPSED TIME IS THE TIME THE DROP WOULD
//     LAND AT, architect 2026-11-10, the knob's carried position,
//     GuiInputHandler::ui_scrub_carried, the cursor itself untouched until
//     the drop), and START, END and CLEAR RANGE at the row's left. The keys are the acts' one road (architect 2026-10-30: no
//     keyboard stands under the viewer).
//   * THE PAGE ROAD'S, with no soundtrack (no readable audio.wav beside
//     pages.txt — always so on the PDF road, tools/score_extract.py's PDF
//     input, 2026-10-27): PREV and NEXT (the render player's
//     transport seats), THE PAGE SCRUB (its domain the viewing range's
//     pages; the phase-reset overlays' rule, drag anywhere, step quantized —
//     architect 2026-10-27, "the thumb follows the pen continuously, the
//     page under it changes in steps; the lift commits the page under the
//     thumb": the drag CARRIES the knob as the media player's does, the page
//     under it shown as the knob crosses into it, and the drop writes the
//     position), THE PAGE CELL where the player's time label stands ("7 / 15", the
//     shown page's ordinal within the range and the range's count) and the
//     same three keys at the row's left.
//
// THE TRANSPORT (the media player's face) is the render player's model,
// simplified — IDLE (the engine not on the soundtrack), PAUSED, LIVE
// (AppState::ScoreViewer::transport owns the states): PLAY runs [cursor, the
// range's end) ONCE and stops — no loop, no auto-advance, no car hook
// (car_transport.h stays the trim's). AT THE END IT CONTINUES IF THERE IS A
// NEXT TRACK AND STOPS DEAD WHERE IT IS OTHERWISE (architect 2026-10-26,
// "if I'm working at the end of the
// song, I don't want it to go back to the beginning every time it hits the
// end"; the render player, which always loops, always has a next): the soundtrack is one track, so THE NATURAL END RESTS AT THE RANGE'S
// END, PAUSED there so the scrub stays live — the last page shown, the time
// label at the range's length, the knob at the right — and the PLAY key pressed
// at that rest plays from the range's start (a press always sounds; the
// automatic rewind is what goes); a pause keeps the cursor and shows its
// page. A scrub dropped at the end of a live soundtrack reaches the same
// natural end (the drop plays on through the live seek's clamp, never the
// PLAY key's end rule: the Scrub command's door,
// GuiInputHandler::on_ui_command). EVERY
// STOP IS THE ONE STOP BODY'S
// (its score fork parks LIVE at PAUSED with the cursor read first), so the
// fence-before-rebind ordering holds as it does for the player. THE PAGE
// FOLLOWS THE CURSOR: each tick while LIVE the page holding the engine's
// cursor (score_page_for_position over GuiPlayback::cursor(), the one
// position face) is shown when it differs, and at rest every seek and every
// pause shows the page holding the new cursor — the one exception a held
// scrub, which shows the page under the dragged knob until the drop's seek
// lands it (the Scrub command's door). A device that goes away
// mid-play pauses at the held cursor with the playback card (the render
// player's tick's rule).
// THE OPEN lands at the remembered frame clamped into the range, PAUSED, the
// engine rebound to the soundtrack behind the modal stop (the fence) — IDLE
// instead while the soundtrack is still loading, the PLAY press binding
// then. No commanded render stands while the viewer does: every one stands
// under the progress page (architect 2026-12-08), under which neither the
// SCORE key nor bare `m` arrives, and none starts under the viewer, whose
// router admits its opener's chord alone. THE CLOSE (the SCORE key's tap, bare `m`; the row
// carries no Close) takes the render player's close road
// verbatim where the engine was the viewer's: the stop body's fence, the
// transport down, the mode bit down, the source bound first, then the S/T
// flip's re-express.
//
// THE VIEWING RANGE — `score_first_page` / `score_last_page`, 0 the edge's
// placeholder — is THE TRIM'S CLASS ("that would be how we would trim
// effectively", "no undo, just like with regular trim"): START sets the first
// to the shown page, END the last, THE RANGE'S RESET (behind its question,
// "because there's no undo") both to 0 — THE RESET IS CLEAR RANGE'S PLAIN
// PRESS, the trash can in the left group's last seat, whose hold is THE
// DELETE below (architect 2026-12-10: "We can probably combine reset and
// delete, with delete getting the long press. ... it would probably be
// called something like clear and it would sit right where the trash can
// sits. ... I think the trash can says clear and delete pretty clearly";
// its words, "Clear Range" and the question "Clear the page range?" with
// Cancel / Clear, the planner's design, "Agree to all"); no undo entry, no
// dirty mark, each written
// through to the score viewer's file at once (write_score_viewer_file,
// score_viewer_file.h). THE PAGES STAY THE RANGE'S NAMES on both faces (the
// architect sets them "from the page on screen because that's convenient"),
// and once set the range EXCLUDES EVERYTHING OUTSIDE IT: the soundtrack's
// domain is [the first page's begin, the last page's end) — the scrub's
// span, PLAY's window, the open's clamp — and a range changed under playback
// republishes PLAY's end at the cursor (score_viewer.cpp's range_changed).
// THE QUESTION STANDS OVER THE VIEWER as the load confirmation stands over the
// render player (the model for standing), PAUSING a live soundtrack as the
// render player's Delete question pauses its transport, and only the
// question's own Clear resets (a destructive act with no undo behind it; the
// buttons are a prompt's one road, architect 2026-10-30). EITHER QUESTION'S
// CANCEL only takes the prompt down: the range, the score and the cursor
// stand as they did, and a soundtrack the question paused STAYS PAUSED (Play
// resumes it). The three are
// AUTHORING and refused on a
// read-only tab and under grid iterations (score_viewer_range_locked): START
// and END grey there, and CLEAR RANGE's plain press does nothing there, its
// key live for its hold (score_viewer_button_enabled's arm);
// viewing, paging, playing and the position's write are not, and stay live
// under both. The shown page is always inside the range, so START and END can
// never cross the pair.
//
// THE DELETE (architect 2026-12-09: "I would then upload a fresh zip to each
// project ... so I would lean to add a delete button to the score so I can
// manage it. Just a trash can with a, are you sure? Confirmation. I think
// that should do it."; its seat, the left group's last on both faces, and
// its question's words the planner's design, architect's go 2026-12-09):
// THE DELETE IS CLEAR RANGE'S HOLD, the trash can in that seat, the
// system's long click (architect 2026-12-10, "with delete getting the long
// press"; its hover's second line "Hold to delete score", the planner's
// design, "Agree to all", in the hold lines' one voice, architect
// 2026-12-11). It removes THE PROJECT'S SCORE, its own `score/`
// folder whole — the
// pages, pages.txt, audio.wav and viewer.txt, the range and the positions
// going with the score they were — behind its question,
// "Delete the score of '<name>'?" (Cancel / Delete; SCORE_DELETE_CONFIRM),
// which stands over the viewer as the range reset's does and pauses a live
// soundtrack as the range reset's does. The act closes the viewer by its one closer, lets the
// soundtrack go and then removes the folder, on the GUI thread as the
// Projects page's Delete removes a project (one unlink for the soundtrack,
// however large), the piece then a piece with no score, the SCORE key grey
// (GuiScoreViewer::confirm_delete owns the order). No undo, no dirty mark,
// nothing committed and GitHub not told: the projects repository ignores
// `projects/*/score/`. A later score zip dropped on the project seats a
// fresh score as on any project without one. THE HOLD ACTS UNDER EITHER LOCK
// (the recorded asymmetry with the range's acts, at
// score_viewer_button_enabled's arm). THE HISTORY VIEW NEVER MEETS IT: the viewer cannot open there (bare
// `m` is outside the view's allowlist, history_mode_key_blocked's account in
// input_key_dispatch.cpp), so this Delete has no seat in the view, where the
// Projects page — which the view admits, Open's chord — deletes as it does
// outside.
//
// THE REMEMBERED POSITION — ViewState::score_position, the active tab's — is
// the playhead's class, written through to the score viewer's file at once: on
// the page road EVERY PAGE CHANGE writes the new page's `begin` (show_page)
// but a held scrub's, whose page is written at the drop (write_page_position);
// under the soundtrack it IS THE CURSOR'S FRAME
// (architect: "it remembers based on frames. The pages are themselves aliases
// to frames: begin is an alias to the first frame of a page, end to the
// last"), written at every seek, pause, natural end and close and at a page
// turn under playback, at the turn itself (the tick that shows the new
// page). The open shows the page that holds it, clamped into the
// range (score_page_for_position).
//
// THE PAGES' PICTURES ARE THE CHROME'S (architect 2026-12-06, the score a
// page; 2026-10-26: "if there's going to be an additional visual lag on the
// page turning on top of the Bluetooth lag, that's not going to work"): the
// brain decides WHICH PAGE shows and WHICH PAGES TO HOLD READY (the SCORE
// PAGE section: the shown page's file and score_viewer_near_pages), and the
// score's page decodes them off the UI thread and shows them, the page on
// screen standing until the next is ready (ScoreSurface.java's THE PICTURE'S
// ROAD); the native side decodes no page.

#include "app_state.h"
#include "audio.h"
#include "playback.h"
#include "playback_lifecycle.h"
#include "target_render.h"
#include "viewport.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

// THE VIEWING RANGE, RESOLVED: page INDICES into `score->pages`, `first` to
// `last` inclusive, never crossing. A stored 0 is the edge (the first page,
// the last page); a stored number past the page count (a regenerated
// pages.txt) clamps to the last page — the display-scratch convention the
// viewport and the playhead follow. Precondition: a score is loaded.
struct ScoreViewerRange {
    int first = 0;
    int last  = 0;
    int count() const { return last - first + 1; }
};
inline ScoreViewerRange score_viewer_range(const AppState& a) {
    const int n = a.score->count();
    const auto edge = [n](int64_t stored, int at_zero) {
        if (stored <= 0) return at_zero;
        return static_cast<int>(std::min<int64_t>(stored, n)) - 1;
    };
    ScoreViewerRange r;
    r.first = edge(a.score_first_page, 0);
    r.last  = edge(a.score_last_page, n - 1);
    // The score viewer's file never yields a crossed nonzero pair (its
    // reader takes the defaults for one, score_range_crossed) and the keys
    // never write one, so this holds by construction; a first past the page count beside a
    // last of 0 resolves to the last page on both.
    if (r.first > r.last) r.first = r.last;
    return r;
}

// THE PAGE AT A POSITION (the open's landing, and under the soundtrack the
// page that follows the cursor): the first page whose range
// holds `pos` or lies after it — a frame no page holds (a fade's gap, a
// regenerated pages.txt) landing on the nearest page at or after it — else
// the range's last, then clamped into the range.
inline int score_page_for_position(const AppState& a, int64_t pos) {
    const ScoreViewerRange r = score_viewer_range(a);
    int at = r.last;
    for (int i = 0; i < a.score->count(); ++i) {
        if (a.score->pages[static_cast<std::size_t>(i)].end > pos) {
            at = i;
            break;
        }
    }
    return std::clamp(at, r.first, r.last);
}

// THE RANGE KEYS' LOCK: START, END and the range's reset (CLEAR RANGE's
// plain press) author the piece's range, so a
// read-only active tab and grid iterations refuse them — the trim gestures'
// sibling made authoring by the architect's ruling (the head) — through the
// one lock predicate (authoring_locked).
inline bool score_viewer_range_locked(const AppState& a) {
    return authoring_locked(a);
}

// WHICH FACE THE ROW WEARS (the head's TWO FACES): the media player's while
// the soundtrack is present — loaded or loading — the page road's otherwise.
inline bool score_viewer_has_soundtrack(const AppState& a) {
    return a.score_audio.present();
}

// THE RANGE IN FRAMES (the media player's domain, the head's THE VIEWING
// RANGE): [the first page's begin, the last page's end), at pages.txt's rate,
// which is the soundtrack's by its admitted shape (score_audio.h).
// Precondition: a score is loaded.
struct ScoreFrameRange {
    int64_t begin = 0;
    int64_t end   = 0;
    int64_t length() const { return end - begin; }
};
inline ScoreFrameRange score_viewer_frame_range(const AppState& a) {
    const ScoreViewerRange r = score_viewer_range(a);
    return ScoreFrameRange{
        a.score->pages[static_cast<std::size_t>(r.first)].begin,
        a.score->pages[static_cast<std::size_t>(r.last)].end};
}

// THE SOUNDTRACK'S POSITION, the one reader the time label, the scrub's knob,
// the page follow and the acts share: the engine's cursor while LIVE (through
// GuiPlayback::cursor(), the one position face — its window is inside the
// range), the resting cursor otherwise (the active tab's remembered
// position), clamped into the range.
inline int64_t score_viewer_position(const AppState& a,
                                     const GuiPlayback& playback) {
    const ScoreFrameRange fr = score_viewer_frame_range(a);
    const int64_t pos =
        a.score_viewer.transport == AppState::ScoreViewer::Transport::Live
            ? playback.cursor()
            : active_view_state(a).score_position;
    return std::clamp(pos, fr.begin, fr.end);
}

// THE PLAY KEY'S FACE, NAMING ITS NEXT PRESS (the render player's rule and
// its PlayerPlayFace): PAUSE while LIVE, PLAY otherwise — at rest anywhere,
// the press playing on from the cursor, and from the range's start at its
// end, never a no-op there (architect 2026-10-26: play / pause only, "keep it
// simple"; the end, THE TRANSPORT's rule at the head).
inline PlayerPlayFace score_viewer_play_face(const AppState& a) {
    return a.score_viewer.transport == AppState::ScoreViewer::Transport::Live
               ? PlayerPlayFace::Pause
               : PlayerPlayFace::Play;
}

// THE SEEK'S LANDING — where GuiScoreViewer::seek_to(frame) leaves the
// cursor, or nullopt where it refuses (no viewer, no score, no soundtrack;
// LIVE, a range shorter than two frames): `frame` clamped into the range,
// and LIVE no further than one short of the range's last frame (the render
// player's rule, so the natural end takes over). The act and the skips' face
// read this one body, so the face cannot promise a landing the act refuses.
inline std::optional<int64_t> score_viewer_seek_landing(const AppState& a,
                                                        int64_t frame) {
    if (!a.score_viewer.active || !a.score || !score_viewer_has_soundtrack(a))
        return std::nullopt;
    const ScoreFrameRange fr = score_viewer_frame_range(a);
    const int64_t target = std::clamp(frame, fr.begin, fr.end);
    if (a.score_viewer.transport != AppState::ScoreViewer::Transport::Live)
        return target;
    const int64_t live_target = std::min(target, fr.end - 2);
    if (live_target < fr.begin) return std::nullopt;
    return live_target;
}

// THE SKIPS' TWO STEPS (architect 2026-10-27): a tap 3 s, its long press
// 10 s — kMediaSkipSeconds / kMediaSkipLongSeconds (app_state.h), the media
// pages' one pair, the render player's skips reading it too (architect
// 2026-12-05) — in seconds at THE SOUNDTRACK'S OWN RATE
// (GuiScoreAudio::rate, valid while the soundtrack is present — loaded or
// loading, the media face's condition), nothing converted. The buttons'
// words (score_viewer_button_hint, score_viewer_button_shift_hint) spell the
// two, in the pair's own words (media_skip_hint, media_skip_hold_hint).

// WHERE A SKIP LANDS — `forward` FWD over BACK, `long_form` the 10 s form:
// the seek's landing (score_viewer_seek_landing) from the cursor
// (score_viewer_position) plus or minus the step. THE EDGE IS seek_to's
// CLAMP: within the last step of the range a resting FWD lands on the
// range's end (the natural end's rest, PLAY there playing the range from its
// start) and a LIVE one one short of the last frame, the natural end taking
// over at once; within the first step BACK lands on the range's first frame.
inline std::optional<int64_t> score_viewer_skip_landing(
        const AppState& a, const GuiPlayback& playback, bool forward,
        bool long_form) {
    if (!a.score_viewer.active || !a.score || !score_viewer_has_soundtrack(a))
        return std::nullopt;
    const int64_t step =
        static_cast<int64_t>(long_form ? kMediaSkipLongSeconds
                                       : kMediaSkipSeconds) *
        static_cast<int64_t>(a.score_audio.rate());
    const int64_t pos = score_viewer_position(a, playback);
    return score_viewer_seek_landing(a, forward ? pos + step : pos - step);
}

// WOULD THIS FORM OF THE SKIP MOVE THE CURSOR, in its own direction: a
// landing past the cursor for FWD, short of it for BACK. The direction is the
// LIVE arm's term: in the range's last two frames a live FWD's landing (one
// short of the last frame) lies behind the cursor, which is no forward skip.
// At rest the clamp is monotone, so "moves" and "moves its way" agree.
inline bool score_viewer_skip_actionable(const AppState& a,
                                         const GuiPlayback& playback,
                                         bool forward, bool long_form) {
    const std::optional<int64_t> landing =
        score_viewer_skip_landing(a, playback, forward, long_form);
    if (!landing) return false;
    const int64_t pos = score_viewer_position(a, playback);
    return forward ? *landing > pos : *landing < pos;
}

// WOULD THE RANGE'S RESET ACT (CLEAR RANGE's plain press, the head's THE
// VIEWING RANGE): the viewer standing with a score, the range not under the
// lock and not already every page. Only the reset's raise asks it
// (GuiScoreViewer::raise_reset); the key's face does not, the hold's delete
// already making the key live wherever the page stands with a score
// (score_viewer_button_enabled's arm).
inline bool score_viewer_range_reset_actionable(const AppState& a) {
    if (!a.score_viewer.active || !a.score) return false;
    const ScoreViewerRange r = score_viewer_range(a);
    return !score_viewer_range_locked(a) &&
           !(r.first == 0 && r.last == a.score->count() - 1);
}

// EACH BUTTON'S TRUTHFUL FACE (the roster's rule: a button greys whenever
// its act would be a no-op): PREV and NEXT at the range's edges; BACK and FWD
// where NEITHER form would move the cursor (the roster skips' twin rule,
// playhead_end_jump_actionable asked of both forms) — BACK at the range's
// first frame, FWD at its end (LIVE, its last two frames); PLAY / PAUSE
// until the soundtrack is loaded, on a device that never came up
// (GuiPlayback::device_absent, the render player's own term: a press reopens
// one that went away); START at the range's first page, END at
// its last, both under the lock; CLEAR RANGE, the skips' rule on this row,
// where NEITHER form would act, which is never: its hold's delete acts
// wherever the page stands with a score (its arm says why). The act asks the
// same: each form its own predicate, the plain press's reset
// score_viewer_range_reset_actionable, the hold's delete this key's face.
inline bool score_viewer_button_enabled(const AppState& a,
                                        const GuiPlayback& playback,
                                        AppState::ScoreButtonAct act) {
    using Act = AppState::ScoreButtonAct;
    if (!a.score_viewer.active || !a.score) return false;
    const ScoreViewerRange r = score_viewer_range(a);
    const int p = a.score_viewer.page;
    switch (act) {
        case Act::PrevPage: return p > r.first;
        case Act::NextPage: return p < r.last;
        case Act::SkipBack:
        case Act::SkipForward: {
            const bool forward = act == Act::SkipForward;
            return score_viewer_skip_actionable(a, playback, forward, false) ||
                   score_viewer_skip_actionable(a, playback, forward, true);
        }
        case Act::PlayPause:
            return a.score_audio.ready() && !playback.device_absent();
        case Act::SetStart:
            return !score_viewer_range_locked(a) && p != r.first;
        case Act::SetEnd:
            return !score_viewer_range_locked(a) && p != r.last;
        // CLEAR RANGE IS LIVE WHENEVER EITHER FORM WOULD ACT (architect
        // 2026-12-10, the planner's design, "Agree to all"): its plain
        // press's reset where score_viewer_range_reset_actionable holds, its
        // hold's delete WHENEVER THE PAGE STANDS WITH A SCORE (the head's THE
        // DELETE) — so always here. THE HOLD IS NOT UNDER THE RANGE KEYS'
        // LOCK — A RECORDED ASYMMETRY WITH THE RANGE'S RESET, START AND END:
        // the range is the piece's authoring (the trim's class), while the
        // score itself is no part of the piece — never committed, never in a
        // sidecar (score_viewer_file.h's head) — so a read-only tab and grid
        // iterations refuse it no more than they refuse the Projects page's
        // Delete. A plain press where the reset would not act does nothing
        // (GuiScoreViewer::raise_reset asks its predicate).
        case Act::ClearRange: return true;
        case Act::None:  break;
    }
    return false;
}

// THE BUTTONS' WORDS (the plan's `tooltip`, overlay_buttons.h): the act's
// name alone, Title Case, no key named, in the roster's and the player's own form (render_player_button_hint; architect
// 2026-10-30); PLAY / PAUSE names its face as the player's does; the skips
// name their 3 s step, their 10 s form the modifier line's
// (score_viewer_button_shift_hint); the trash can names its plain press,
// Clear Range, its hold the modifier line's (architect 2026-12-10).
inline const char* score_viewer_button_hint(AppState::ScoreButtonAct act,
                                            PlayerPlayFace face) {
    using Act = AppState::ScoreButtonAct;
    switch (act) {
        case Act::PrevPage: return "Previous Page";
        case Act::NextPage: return "Next Page";
        case Act::SkipBack:    return media_skip_hint(/*forward=*/false);
        case Act::SkipForward: return media_skip_hint(/*forward=*/true);
        case Act::PlayPause:
            switch (face) {
                case PlayerPlayFace::Pause:      return "Pause";
                case PlayerPlayFace::OpenFolder:
                case PlayerPlayFace::Play:       break;
            }
            return "Play";
        case Act::SetStart:   return "Set as Start";
        case Act::SetEnd:     return "Set as End";
        case Act::ClearRange: return "Clear Range";
        case Act::None:       break;
    }
    return "";
}

// THE HOLD LINE (the plan's `tooltip2`; the roster's form, "Hold …"; the player's
// render_player_button_shift_hint): non-empty on exactly the buttons
// score_button_shift_admits names (app_state.h) — the two skips, "Hold to
// skip back 10 s" / "Hold to skip forward 10 s" (media_skip_hold_hint),
// DROPPING WHERE THE TWO FORMS LAND ON ONE FRAME,
// the roster skips' rule (redesign_button_tooltip's stateful overload): the
// range's last 3 s for FWD, its first 3 s for BACK, and a greyed skip; and
// CLEAR RANGE, "Hold to delete score" (the skips' form; architect
// 2026-12-10, the planner's design, "Agree to all"; the hold lines' one
// voice at redesign_button_tooltip's head, architect 2026-12-11), STANDING
// WHEREVER THE KEY STANDS, its hold's delete acting wherever the page stands
// with a score (score_viewer_button_enabled's arm). The line is what binds a
// key's long click (ScrubFoot.java). The first line never forks.
inline const char* score_viewer_button_shift_hint(
        const AppState& a, const GuiPlayback& playback,
        AppState::ScoreButtonAct act) {
    using Act = AppState::ScoreButtonAct;
    switch (act) {
        case Act::SkipBack:
        case Act::SkipForward: {
            const bool forward = act == Act::SkipForward;
            if (score_viewer_skip_landing(a, playback, forward, false) ==
                score_viewer_skip_landing(a, playback, forward, true))
                return "";
            return media_skip_hold_hint(forward);
        }
        case Act::ClearRange:
            return "Hold to delete score";
        case Act::PrevPage:
        case Act::NextPage:
        case Act::PlayPause:
        case Act::SetStart:
        case Act::SetEnd:
        case Act::None:
            break;
    }
    return "";
}

// THE PAGE STANDS: the viewer stands with a score loaded — under a question
// too (CLEAR RANGE's Material dialogs stand over the viewer as it stands,
// architect 2026-11-29): the SCORE PAGE section then names a page to show
// (write_score_page, ui_snapshot.cpp).
inline bool score_viewer_page_stands(const AppState& a) {
    return a.score_viewer.active && a.score.has_value();
}

// THE PAGES TO HOLD READY (the SCORE PAGE section, ui_snapshot.cpp's
// write_score_page; architect 2026-12-06, the score a page): THE NEAR REACH
// — the shown page and up to kNearReach either side of it inside the range
// (score_viewer.cpp) — in THE LIKELY ORDER (likely_order), the shown page
// first, so the page's picture cache (ScoreSurface.java) decodes the likely
// next page first.
// Precondition: the page stands (score_viewer_page_stands).
std::vector<int> score_viewer_near_pages(const AppState& app);

// THE SCORE FOLDER CHANGED (the writers of AppState::score: the project
// load and a dropped score's seat on the open project, architect
// 2026-12-08, through read_score_table, file_loader.h, its caller list; and
// the score's Delete, architect 2026-12-09, which empties the table and
// asks this BEFORE it removes the folder, GuiScoreViewer::confirm_delete):
// the soundtrack's load restarted
// for the new folder (GuiScoreAudio::start) or stopped with no score. Never
// while the viewer stands: no caller runs under it (the Delete closes it
// first).
void score_folder_changed(AppState& app);

struct GuiScoreViewer {
    AppState&             app;
    const GuiAudio&       audio;
    GuiPlayback&          playback;
    Viewport&             viewport;
    GuiPlaybackLifecycle& playback_lifecycle;
    GuiTargetRender&      target_render;
    GuiNotifications&     notifications;

    GuiScoreViewer(AppState& app_, const GuiAudio& audio_,
                   GuiPlayback& playback_, Viewport& viewport_,
                   GuiPlaybackLifecycle& playback_lifecycle_,
                   GuiTargetRender& target_render_,
                   GuiNotifications& notifications_)
        : app(app_),
          audio(audio_),
          playback(playback_),
          viewport(viewport_),
          playback_lifecycle(playback_lifecycle_),
          target_render(target_render_),
          notifications(notifications_) {}

    // THE ONE OPENER — the SCORE key's tap, bare `m` (the dispatch arm,
    // input_key_dispatch.cpp). A piece with no score cards why (the key is
    // grey, so only a tap on a face published live before its act went dead
    // reaches that refusal); a standing prompt is silent (it veils
    // everything). The folder overlay's contents never stand
    // under it: under them the SCORE key is grey, so no road reaches here (the player's and the
    // picker's own mutual exclusion, input_key_dispatch.cpp's
    // open_project_picker). Takes the modal-open stop, mints the session,
    // lands on the active tab's remembered position (the soundtrack bound,
    // PAUSED, where it can be: the head's THE OPEN) and damages the canvas
    // whole, as the render player's open does.
    bool open();
    // THE ONE CLOSER — the SCORE key (its tap, bare `m`; the row has no
    // Close, architect 2026-11-11), and the exit
    // road's teardown (GuiPrompt::request_close): the render player's close
    // road where the engine was the viewer's (the head's THE CLOSE), the
    // cursor's frame written through, the whole canvas damaged, as the render
    // player's close damages it.
    void close();

    // -- The page road --------------------------------------------------------
    // THE ONE PAGE CHANGE: `index` clamped into the viewing range; a change
    // is displayed and its position written (display_page, then
    // write_page_position). The same page is a no-op.
    void show_page(int index);
    // ITS TWO HALVES, apart for the held scrub (architect 2026-10-27,
    // "the picture follows the thumb, the sound waits for the lift" — the
    // Scrub command's door, GuiInputHandler::on_ui_command): display_page
    // clamps `index` into the viewing range and, where it differs, makes it
    // the shown page, returning whether it changed,
    // nothing written, nothing seeked — the held scrub's on BOTH FACES, under
    // the soundtrack the page holding the frame under the knob, the cursor
    // untouched (the time label shows the drop's time off the knob's carried
    // position, write_scrub); write_page_position writes the shown page's
    // begin as the active tab's remembered position, through to the file —
    // the page road's drop alone.
    bool display_page(int index);
    void write_page_position();
    // PREV / NEXT: one page, walled at the range's edges; NEXT biases the
    // near reach forward.
    void step(int delta);

    // -- The media player's face ---------------------------------------------
    // PLAY / PAUSE: refused, silent, where its key is grey; else
    // pause() where LIVE, play() otherwise.
    void toggle_play();
    // THE PAUSE: LIVE parks at PAUSED through the one stop body, the cursor
    // kept, its page shown and the frame written; a no-op at rest. Its
    // callers are toggle_play, the scrub's Begin (architect 2026-10-26:
    // the sound pauses while the scrub is held) and the tick's dead
    // device.
    void pause();
    // THE PLAY: the engine bound to the soundtrack where it is not yet, and
    // [the cursor, the range's end) played once — from the range's first
    // frame where the cursor rests in its last frame or at its end (THE PLAY
    // KEY AT THE END, the head's THE TRANSPORT). Refused, silent, where the
    // PLAY / PAUSE key is grey; a no-op where LIVE. Its one caller is
    // toggle_play: THE END RULE IS THE KEY'S ALONE.
    void play();
    // THE SCRUB'S PLAY ON (architect 2026-10-27, the render player's
    // resume_at): the soundtrack LIVE from `frame`, clamped as seek_to's live
    // arm clamps — a target in the range's last frame or at its end stops
    // one short of the last frame, so the natural end takes over — and
    // never the PLAY key's end rule; the page follows and the position is
    // written. Refused, silent, where the PLAY / PAUSE key is grey; a no-op
    // where LIVE. Its one caller is the scrub's End where its Begin paused
    // a live soundtrack.
    void play_from(int64_t frame);
    // THE SEEK: `frame` clamped into the range; LIVE republishes PLAY's window
    // from there (a target in the range's last frame stops one short of it,
    // the render player's rule, so the natural end takes over), at rest the
    // cursor moves; the page follows either way; the position written
    // through. The landing is score_viewer_seek_landing's, the one body the
    // skips' face asks too. Its callers are the skips and the
    // scrub's End where its Begin found the soundtrack paused (architect
    // 2026-10-26, "no scrubbing": the drag carries the knob and seeks
    // nothing; a drop that plays on is play_from's).
    void seek_to(int64_t frame);
    // THE SKIPS (architect 2026-10-27) — BACK / FWD, their long press the
    // `long_form`: the
    // cursor 3 s back (`forward` false) or forward, 10 s in the long form, at
    // the soundtrack's own rate, through seek_to, so
    // LIVE plays on from the landing and at rest the cursor moves, the page
    // following and the position written. Refused, silent, where this form
    // would not move the cursor its way (score_viewer_skip_actionable, the
    // face's own term); the end rule, the held scrub's pause and the natural
    // end's rest are untouched.
    void skip(bool forward, bool long_form);

    // -- The range ------------------------------------------------------------
    // START / END: the range's first / last bound set to the shown page —
    // each refused, silently, where its key is grey.
    void set_start();
    void set_end();
    // THE RANGE'S RESET, CLEAR RANGE's plain press: raises its question
    // (DialogTrigger::SCORE_RESET_CONFIRM, "Clear the page range?", Cancel /
    // Clear, only Clear's own press resetting — the head), pausing a live
    // soundtrack first, where the reset would act
    // (score_viewer_range_reset_actionable), nothing otherwise;
    // confirm_reset is the question's Clear.
    void raise_reset();
    void confirm_reset();

    // -- The score itself (the head's THE DELETE) -------------------------
    // THE DELETE, CLEAR RANGE's hold: raises its question
    // (DialogTrigger::SCORE_DELETE_CONFIRM,
    // Cancel / Delete, "Delete the score of '<name>'?", the project's folder
    // name), pausing a live soundtrack first as the reset's raise does, where
    // the key is live; confirm_delete is the question's Delete, the act whole:
    // the viewer closed by its one closer (close: the stop body's fence,
    // the engine rebound to the project's own buffer, the mode bit down),
    // the table emptied and the soundtrack let go (score_folder_changed)
    // BEFORE the project's `score/` is removed whole (remove_score_folder,
    // score_pages.h), and then the piece's score state read again from
    // what is on disk (seat_score_from_disk, file_loader.h) — no score and
    // the range and positions 0 after a removal, whatever a failed one left
    // otherwise, its one failure notice to be acknowledged, "Could not
    // delete the score of '<name>'", the system's words on stderr.
    void raise_delete();
    void confirm_delete();

    // THE RUN LOOP'S TICK (main.cpp's on_tick, every tick while the viewer
    // stands, as the render player's tick runs while the player stands): the
    // LIVE transport's dead device, natural end and page follow (the
    // render player's tick's shape; the scrub and its time label are the
    // SCRUB section's), a page turn under playback writing the cursor's
    // frame at the turn.
    void tick();

private:
    // The engine bound to the soundtrack where it is not yet: IDLE to PAUSED
    // behind the stop body's fence. False where it cannot be (the
    // soundtrack not loaded).
    bool bind_soundtrack();
    // The page holding `pos` shown where it differs. Returns whether the
    // page changed.
    bool follow_cursor(int64_t pos);
    // After START / END / the range's reset: the cursor clamped into the new range and,
    // LIVE, PLAY's window republished at the cursor to the new end.
    void range_changed();
    // THE RESUME ROAD'S ONE LAUNCH: the soundtrack LIVE from `from` to the
    // range's end, the page following. Its two callers have
    // chosen `from` and passed their guards: play() through the PLAY key's
    // end rule, play_from() through the live seek's clamp. Over a refused
    // device it rests PAUSED at `from` instead (rest_at_refused_launch).
    // Answers whether it launched.
    bool play_live_from(int64_t from);
    // A refused launch's rest at `from`, never LIVE (the rule at the
    // definition, architect 2026-11-26).
    void rest_at_refused_launch(int64_t from);
    // The natural end: the fence through the one stop body, the rest at the
    // range's end, written.
    void on_natural_end();
};
