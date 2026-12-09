#include "score_viewer.h"

#include "file_loader.h"       // seat_score_from_disk (the Delete's re-read)
#include "notifications.h"
#include "score_pages.h"       // remove_score_folder (the Delete's removal)
#include "score_viewer_file.h"  // the write-through
#include "text_editor.h"   // next_session_id (the one modal counter)

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

using Transport = AppState::ScoreViewer::Transport;

namespace {

// THE ONE CARD (bare `m` on a piece whose `score/` holds no loaded score;
// the key itself is grey there).
constexpr const char* kNoScoreCard = "This piece has no score";

// HOW FAR THE NEAR REACH GOES either side of the shown page, inside the range:
// the pages the score page holds ready (score_viewer_near_pages), seven at
// most.
constexpr int kNearReach = 3;

// THE LIKELY ORDER (the near reach's): `p` first, then forward first while
// `ahead` (the soundtrack sounds, or after NEXT), both ways otherwise,
// `reach` pages each side.
std::vector<int> likely_order(int p, int reach, bool ahead) {
    std::vector<int> order{p};
    if (ahead) {
        for (int d = 1; d <= reach; ++d) order.push_back(p + d);
        for (int d = 1; d <= reach; ++d) order.push_back(p - d);
    } else {
        for (int d = 1; d <= reach; ++d) {
            order.push_back(p + d);
            order.push_back(p - d);
        }
    }
    return order;
}

}  // namespace

std::vector<int> score_viewer_near_pages(const AppState& app) {
    const AppState::ScoreViewer& sv = app.score_viewer;
    const ScoreViewerRange r = score_viewer_range(app);
    const bool ahead = sv.transport == Transport::Live || sv.forward;
    std::vector<int> out;
    for (const int i : likely_order(sv.page, kNearReach, ahead))
        if (i >= r.first && i <= r.last) out.push_back(i);
    return out;
}

void score_folder_changed(AppState& app) {
    if (app.score) {
        app.score_audio.start(app.score->folder, app.score->rate);
    } else {
        app.score_audio.shutdown();
    }
}

bool GuiScoreViewer::open() {
    AppState::ScoreViewer& sv = app.score_viewer;
    if (sv.active) return false;
    if (app.prompt.active) return false;
    if (!app.score) {
        notifications.notify(AppState::NotificationClass::Normal, kNoScoreCard);
        return false;
    }
    playback_lifecycle.stop_playback_for_modal_open();
    sv.active         = true;
    sv.session        = text_editor::next_session_id();
    sv.transport      = Transport::Idle;
    sv.forward        = false;
    // THE OPEN LANDS, IT DOES NOT CHANGE A PAGE: the remembered position is
    // read (a position inside a page names that page already) and, under the
    // soundtrack, clamped into the range — the cursor the media player rests
    // at — so the open writes nothing.
    int64_t& rest = active_view_state(app).score_position;
    if (score_viewer_has_soundtrack(app)) {
        const ScoreFrameRange fr = score_viewer_frame_range(app);
        rest = std::clamp(rest, fr.begin, fr.end);
        (void)bind_soundtrack();
    }
    sv.page = score_page_for_position(app, rest);
    // THE OPEN DAMAGES THE WHOLE CANVAS, as the render player's open does:
    // the canvas repaints whole under the page.
    viewport.invalidate_all();
    return true;
}

void GuiScoreViewer::close() {
    AppState::ScoreViewer& sv = app.score_viewer;
    if (!sv.active) return;
    // THE RENDER PLAYER'S CLOSE ROAD, its Close arm (unload_item), where the
    // engine was the viewer's: the stop body's fence first — its score fork
    // reads the cursor of a live soundtrack before it parks it — then the
    // transport down, then the mode bit down ahead of the re-express (a
    // target completion resolving inside it must find the viewer gone and
    // rebind, complete_successful_buffer's guard), the source bound first and
    // the S/T flip's own tail fork after it.
    const bool held = sv.transport != Transport::Idle;
    if (held) playback_lifecycle.stop_playback_if_playing();
    sv.transport     = Transport::Idle;
    // THE CURSOR'S FRAME AT THE CLOSE (the head's THE REMEMBERED POSITION);
    // the page road wrote at its last committed page change (a scrub held
    // through the close commits nothing, its drop lost).
    if (score_viewer_has_soundtrack(app)) write_score_viewer_file(app);
    sv.active = false;
    if (held) {
        if (audio.total_frames() > 0) {
            playback.rebind_buffer(GuiBoundAudio::float32(
                audio.samples_ptr(), audio.total_frames(), audio.sample_rate(),
                0));
        }
        if (app.active_audio_view == 'T') {
            target_render.ensure_ready();
        } else {
            target_render.rebind_to_source();
        }
    }
    viewport.invalidate_all();
}

void GuiScoreViewer::show_page(int index) {
    if (display_page(index)) write_page_position();
}

bool GuiScoreViewer::display_page(int index) {
    AppState::ScoreViewer& sv = app.score_viewer;
    if (!sv.active || !app.score) return false;
    const ScoreViewerRange r = score_viewer_range(app);
    index = std::clamp(index, r.first, r.last);
    if (index == sv.page) return false;
    sv.page = index;
    return true;
}

void GuiScoreViewer::write_page_position() {
    AppState::ScoreViewer& sv = app.score_viewer;
    if (!sv.active || !app.score) return;
    // THE PAGE ROAD'S POSITION WRITE (the head's THE REMEMBERED POSITION):
    // the active tab's view state, the shown page's own begin — display
    // scratch, nothing dirtied — and the score viewer's file at once.
    active_view_state(app).score_position =
        app.score->pages[static_cast<std::size_t>(sv.page)].begin;
    write_score_viewer_file(app);
}

void GuiScoreViewer::step(int delta) {
    app.score_viewer.forward = delta > 0;
    show_page(app.score_viewer.page + delta);
}

bool GuiScoreViewer::bind_soundtrack() {
    AppState::ScoreViewer& sv = app.score_viewer;
    if (sv.transport != Transport::Idle) return true;
    if (!app.score_audio.ready()) return false;
    // THE FENCE, then the bind (the render player's play_wav order): nothing
    // sounds under the viewer — its open took the modal stop — so the stop
    // body finds nothing to stop, and the engine's quiescence is the stop
    // that ended the project's last play.
    playback_lifecycle.stop_playback_if_playing();
    playback.rebind_buffer(GuiBoundAudio::pcm16(app.score_audio.samples(),
                                                app.score_audio.frames(),
                                                app.score_audio.rate()));
    sv.transport = Transport::Paused;
    return true;
}

void GuiScoreViewer::toggle_play() {
    if (!score_viewer_button_enabled(app, playback,
                                     AppState::ScoreButtonAct::PlayPause))
        return;
    if (app.score_viewer.transport == Transport::Live) pause();
    else play();
}

void GuiScoreViewer::pause() {
    if (app.score_viewer.transport != Transport::Live) return;
    // The one stop body, whose score fork reads the engine's cursor into the
    // resting position before the fence and parks the transport at PAUSED;
    // the frame written through. THE PAGE FOLLOWS THE RESTING CURSOR
    // (architect 2026-10-27): the tick follows the cursor only while LIVE, so
    // a cursor that crossed a page boundary since the last tick would leave
    // the previous page shown under the next page's time for the whole
    // pause. EVERY PAUSE IS THIS BODY (2026-10-27): toggle_play —
    // PAUSE, and RESET's question through it — the scrub's Begin and
    // the tick's dead device; the natural end follows its own rest.
    playback_lifecycle.stop_playback_if_playing();
    follow_cursor(active_view_state(app).score_position);
    write_score_viewer_file(app);
}

void GuiScoreViewer::play() {
    AppState::ScoreViewer& sv = app.score_viewer;
    if (sv.transport == Transport::Live) return;
    if (!score_viewer_button_enabled(app, playback,
                                     AppState::ScoreButtonAct::PlayPause))
        return;
    if (!bind_soundtrack()) return;
    // PLAY: [cursor, the range's end) once. THE PLAY KEY AT THE END
    // (architect 2026-10-26, "next track if there is one, otherwise
    // play from the start"): the soundtrack has no next track, so a cursor
    // resting in the range's last frame or at its end (the End key's seek,
    // the natural end's rest) plays from the range's start in the same press
    // — a user act, which always sounds, and never the automatic rewind. THE
    // RULE IS THE KEY'S ALONE: the scrub's drop plays on through play_from,
    // which never runs it.
    const ScoreFrameRange fr = score_viewer_frame_range(app);
    if (fr.length() < 2) return;
    int64_t from = score_viewer_position(app, playback);
    if (from >= fr.end - 1) from = fr.begin;
    (void)play_live_from(from);
}

void GuiScoreViewer::play_from(int64_t frame) {
    if (app.score_viewer.transport == Transport::Live) return;
    if (!score_viewer_button_enabled(app, playback,
                                     AppState::ScoreButtonAct::PlayPause))
        return;
    if (!bind_soundtrack()) return;
    // THE SCRUB'S DROP (architect 2026-10-27, the render player's resume_at):
    // the live seek's clamp and never the PLAY key's end rule — a target in
    // the range's last frame or at its end stops one short of the last frame,
    // so the natural end takes over at once and rests at the range's end. The
    // drop is a seek, so the position is written with it — here on a launch,
    // by the refused launch's rest otherwise (one write either way).
    const ScoreFrameRange fr = score_viewer_frame_range(app);
    if (fr.length() < 2) return;
    const int64_t from = std::clamp(frame, fr.begin, fr.end - 2);
    active_view_state(app).score_position = from;
    if (play_live_from(from)) write_score_viewer_file(app);
}

bool GuiScoreViewer::play_live_from(int64_t from) {
    AppState::ScoreViewer& sv = app.score_viewer;
    playback.play(from, score_viewer_frame_range(app).end);
    if (playback.device_unavailable()) {
        rest_at_refused_launch(from);
        return false;
    }
    sv.transport = Transport::Live;
    follow_cursor(from);
    return true;
}

// A LAUNCH OVER A REFUSED DEVICE RESTS WHERE IT WAS TO PLAY FROM (architect
// 2026-11-26). The Play face is enabled while the device came up once
// (device_absent false), but the press's reopen can still be refused — or
// the reopened stream's start, or a drop seen at the publish's own re-check
// (GuiPlayback::launch_window) — and play() then returns with NOTHING
// SOUNDING. Marked LIVE there, the transport met the tick's no-device arm,
// whose pause() runs the stop body's score fork, which reads the ENGINE'S
// OLD CURSOR into the resting position: a paused move (the scrub, a skip, a
// page step) was lost. So the transport stays PAUSED, as bind_soundtrack
// left it (both callers, play() and play_from(), bind first), and the
// pause's own seating is taken here at `from`: the position written, its
// page shown, the frame written through, and the refused
// device's own card said once (play() itself cards nothing). Never LIVE,
// the stop body never replaces the position and the tick's no-device arm
// never runs for this launch; the next Play reopens from here.
// THE READ, device_unavailable right after play() on this thread: every
// refusal inside play() leaves the stream null, and the null stream is
// written on this thread alone (a refused open sets nothing, a refused start
// and the publish's dead re-check close it), so a refused launch answers
// true and a good one false. The one other writer is the error callback's
// latch, on the device's thread: a drop landing between play()'s return and
// this read answers true for a launch that did start — a real drop, after
// which nothing sounds (the callback lowers the playing bit itself), so the
// rest here is the tick's pause with the cursor at `from`, where the engine's
// held cursor all but stands.
void GuiScoreViewer::rest_at_refused_launch(int64_t from) {
    active_view_state(app).score_position = from;
    follow_cursor(from);
    write_score_viewer_file(app);
    notifications.notify(AppState::NotificationClass::Normal,
                         kPlaybackDeviceUnavailableCard);
}

void GuiScoreViewer::seek_to(int64_t frame) {
    AppState::ScoreViewer& sv = app.score_viewer;
    // THE LANDING IS score_viewer_seek_landing's (the clamp, the live arm's
    // one-short stop, the refusals), the one body the skips' face reads.
    const std::optional<int64_t> landing =
        score_viewer_seek_landing(app, frame);
    if (!landing) return;
    int64_t& rest = active_view_state(app).score_position;
    if (sv.transport == Transport::Live) {
        // A LIVE RESEEK IS play() OVER THE LIVE SESSION (the render player's
        // seek_to): no stop-and-restart, the window still the range's; a
        // target in its last frame stops one short so the natural end takes
        // over.
        playback.play(*landing, score_viewer_frame_range(app).end);
    }
    rest = *landing;
    follow_cursor(rest);
    write_score_viewer_file(app);
}

void GuiScoreViewer::skip(bool forward, bool long_form) {
    // THE FORM'S OWN WALL, the face's term (by the clamp's monotony the two
    // forms move or stand together, so the face's OR and this agree).
    if (!score_viewer_skip_actionable(app, playback, forward, long_form))
        return;
    seek_to(*score_viewer_skip_landing(app, playback, forward, long_form));
}

bool GuiScoreViewer::follow_cursor(int64_t pos) {
    AppState::ScoreViewer& sv = app.score_viewer;
    const int p = score_page_for_position(app, pos);
    if (p == sv.page) return false;
    sv.page = p;
    return true;
}

void GuiScoreViewer::set_start() {
    if (!score_viewer_button_enabled(app, playback,
                                     AppState::ScoreButtonAct::SetStart))
        return;
    app.score_first_page = app.score_viewer.page + 1;
    range_changed();
    write_score_viewer_file(app);
}

void GuiScoreViewer::set_end() {
    if (!score_viewer_button_enabled(app, playback,
                                     AppState::ScoreButtonAct::SetEnd))
        return;
    app.score_last_page = app.score_viewer.page + 1;
    range_changed();
    write_score_viewer_file(app);
}

void GuiScoreViewer::range_changed() {
    AppState::ScoreViewer& sv = app.score_viewer;
    if (!score_viewer_has_soundtrack(app)) return;
    // THE RANGE EXCLUDES EVERYTHING OUTSIDE IT (the head): the range narrows
    // around the shown page, which holds the cursor, so the cursor stays
    // inside and only the window's end moves — republished LIVE at the
    // engine's own cursor (play() is safe over a live session), clamped at
    // rest.
    const ScoreFrameRange fr = score_viewer_frame_range(app);
    int64_t& rest = active_view_state(app).score_position;
    if (sv.transport == Transport::Live) {
        if (fr.length() < 2) return;
        const int64_t at = std::clamp(playback.cursor(), fr.begin, fr.end - 2);
        playback.play(at, fr.end);
        rest = at;
    } else {
        rest = std::clamp(rest, fr.begin, fr.end);
    }
    follow_cursor(rest);
}

void GuiScoreViewer::raise_reset() {
    if (app.prompt.active) return;
    if (!score_viewer_button_enabled(app, playback,
                                     AppState::ScoreButtonAct::Reset))
        return;
    // THE QUESTION PAUSES A LIVE SOUNDTRACK (the head): the render player's
    // Delete question's own step, a modal surface opening over its transport.
    if (app.score_viewer.transport == Transport::Live) toggle_play();
    app.prompt.present("Reset the page range to every page?",
                       kPromptCancelReset,
                       DialogTrigger::SCORE_RESET_CONFIRM);
    viewport.invalidate_all();
}

void GuiScoreViewer::confirm_reset() {
    if (!app.score_viewer.active) return;
    app.score_first_page = 0;
    app.score_last_page  = 0;
    range_changed();
    write_score_viewer_file(app);
}

void GuiScoreViewer::raise_delete() {
    if (app.prompt.active) return;
    if (!score_viewer_button_enabled(app, playback,
                                     AppState::ScoreButtonAct::Delete))
        return;
    // THE QUESTION PAUSES A LIVE SOUNDTRACK, RESET's raise's own step (the
    // head's THE DELETE), so Cancel leaves the viewer as RESET's Cancel does.
    if (app.score_viewer.transport == Transport::Live) toggle_play();
    // THE QUESTION NAMES THE PROJECT, single-quoted and spelled raw, as the
    // Projects page's Delete names it. Cancel / Delete, the affirmative last
    // (PromptState's fact (i)).
    app.prompt.present("Delete the score of '" + app.project_name + "'?",
                       kPromptCancelDelete,
                       DialogTrigger::SCORE_DELETE_CONFIRM);
    viewport.invalidate_all();
}

void GuiScoreViewer::confirm_delete() {
    if (!app.score_viewer.active || !app.score) return;
    const std::filesystem::path project = score_viewer_project_folder(app);
    // THE VIEWER CLOSED BY ITS ONE CLOSER: the stop body's fence, the
    // transport down, the engine rebound to the project's own buffer, the
    // mode bit down — the page leaving backward as every page does, its
    // model saying no viewer.
    close();
    // THE SOUNDTRACK LET GO BEFORE THE FOLDER GOES, so no reader holds
    // audio.wav: the table emptied, then its follower stops the soundtrack's
    // load and frees its samples (score_folder_changed).
    app.score.reset();
    score_folder_changed(app);
    // THE FOLDER REMOVED WHOLE, here on the GUI thread as the Projects
    // page's Delete removes a project (one unlink for a soundtrack of
    // hundreds of MB). A FAILURE IS ONE NOTICE TO BE ACKNOWLEDGED, the
    // Projects page's delete's form, the system's words on stderr.
    if (auto failure = remove_score_folder(project)) {
        std::fprintf(stderr, "warptempo_gui: %s\n", failure->c_str());
        notifications.notify(AppState::NotificationClass::Critical,
                             "Could not delete the score of '" +
                                 app.project_name + "'");
    } else {
        std::fprintf(stderr, "warptempo_gui: deleted the score of '%s'\n",
                     app.project_name.c_str());
    }
    // THE LIVE STATE FOLLOWS THE DISK, never a guess: the range, the
    // positions and the table read again as the load reads them — after a
    // removal no score (the SCORE key grey at once) and 0 / 0 and 0; after
    // a failed one whatever still stands.
    seat_score_from_disk(app, project);
    viewport.invalidate_all();
}

void GuiScoreViewer::on_natural_end() {
    // THE FENCE FIRST, through the one stop body (the session word's playing
    // bit is already down; stop() is the quiescence proof), its score fork
    // parking the transport at PAUSED; then, the soundtrack being one track
    // with nothing to continue to, THE REST AT THE RANGE'S END (architect
    // 2026-10-26, "it stops dead where it is otherwise"; the head's
    // THE TRANSPORT): the last page shown, the time label at the range's
    // length, the knob at the right, written.
    playback_lifecycle.stop_playback_if_playing();
    const ScoreFrameRange fr = score_viewer_frame_range(app);
    active_view_state(app).score_position = fr.end;
    follow_cursor(fr.end);
    write_score_viewer_file(app);
}

void GuiScoreViewer::tick() {
    AppState::ScoreViewer& sv = app.score_viewer;
    if (!sv.active || !app.score) return;

    if (sv.transport == Transport::Live) {
        // THE PLAYING BIT IS SAMPLED FIRST, THE DEVICE READ AFTER IT
        // (architect 2026-11-26, the review's round; the render player's
        // tick carries the ordering: the error callback's latch is published
        // before its release RMW lowers the bit, and is_playing() is an
        // acquire load), so a drop never reads as a natural end — the rest
        // at the range's end with no card.
        const bool playing = playback.is_playing();
        if (playback.device_unavailable()) {
            // NO DEVICE PAUSES (the render player's tick's rule): the pause
            // body itself — the held cursor parked, its page followed, the
            // frame written — and the one card said. Nothing here retries:
            // the next PLAY press reopens through play().
            pause();
            notifications.notify(AppState::NotificationClass::Normal,
                                 kPlaybackDeviceUnavailableCard);
        } else if (!playing) {
            on_natural_end();
        } else {
            // THE PAGE FOLLOWS THE CURSOR, and A PAGE TURN UNDER PLAYBACK
            // WRITES THE CURSOR'S FRAME AT THE TURN (the head's THE
            // REMEMBERED POSITION), the cursor read once for both. (The scrub
            // and its label are the chrome's: the SCRUB section carries the
            // live position, ui_snapshot.cpp.)
            const int64_t at = playback.cursor();
            if (follow_cursor(at)) {
                active_view_state(app).score_position = at;
                write_score_viewer_file(app);
            }
        }
    }
}
