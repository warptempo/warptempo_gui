#include "score_viewer.h"

#include "canvas_sink.h"        // the GPU page: GuiCanvasPage
#include "modal_box.h"          // the box's rects; the page's field is palette().score_pane_face
#include "notifications.h"
#include "score_viewer_file.h"  // the write-through
#include "text_editor.h"   // next_session_id (the one modal counter)

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <vector>

using Transport = AppState::ScoreViewer::Transport;

namespace {

// THE ONE CARD (bare `m` on a piece whose score_path names no loaded score;
// the key itself is grey there).
constexpr const char* kNoScoreCard = "This piece has no score";

// HOW FAR THE NEAR REACH GOES either side of the shown page, inside the range:
// the pages the feed asks first (feed_decoder) and the GPU page's wanted list
// orders first (feed_order), seven at most.
constexpr int kNearReach = 3;

// THE LIKELY ORDER (the feed's, and the GPU page's uploads in the same
// order): `p` first, then forward first while `ahead` (the soundtrack
// sounds, or after NEXT), both ways otherwise, `reach` pages each side.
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

// THE FEED'S WHOLE ORDER over the range (feed_decoder's two passes, the GPU
// page's wanted list): the near reach in the likely order, then the rest
// of the range in it, each page once — the second pass reaching the whole
// score, so a shown page left outside a range typed while the viewer was
// closed still orders every page of it.
std::vector<int> feed_order(const AppState& app) {
    const AppState::ScoreViewer& sv = app.score_viewer;
    const ScoreViewerRange r = score_viewer_range(app);
    const int  p     = sv.page;
    const bool ahead = sv.transport == Transport::Live || sv.forward;
    std::vector<int>  out;
    std::vector<char> seen(static_cast<std::size_t>(app.score->count()), 0);
    const auto take = [&](int i) {
        if (i < r.first || i > r.last) return;
        char& s = seen[static_cast<std::size_t>(i)];
        if (s) return;
        s = 1;
        out.push_back(i);
    };
    for (const int i : likely_order(p, kNearReach, ahead)) take(i);
    for (const int i : likely_order(p, app.score->count(), ahead)) take(i);
    return out;
}

// THE GRAY STORE'S SERIALS (GuiScoreGrayPage::serial): the main thread's
// counter, never reset, so a serial is unique for the process's life.
uint64_t next_gray_serial() {
    static uint64_t serial = 0;
    return ++serial;
}

}  // namespace

void score_viewer_publish_gpu_page(const AppState& app, GuiCanvasPage& out) {
    const AppState::ScoreViewer& sv = app.score_viewer;
    out.stands       = score_viewer_page_stands(app);
    out.session      = sv.session;
    // THE FIELD ROUND THE PAGE IS THE SCORE VIEWER'S PANE, the palette's
    // `score_pane_face` (its line of kArcDarkTones; modal_box.h's head, the
    // one exception to the box's pane).
    out.field        = argb32_opaque_word(display_color(palette().score_pane_face));
    // THE GRAY TABLE (GuiCanvasPage's head, canvas_sink.h): rebuilt beside
    // the field's word where the window's conversion moved since its build
    // (palette_generation), its generation moved where its words did.
    if (out.gray_built_at != palette_generation()) {
        out.gray_built_at = palette_generation();
        std::array<uint32_t, 256> gray{};
        for (uint32_t g = 0; g < gray.size(); ++g)
            gray[g] = display_transform::display_rgb(g * 0x010101u);
        if (gray != out.gray) {
            out.gray = gray;
            ++out.gray_generation;
        }
    }
    out.shown_page   = sv.page;
    out.shown_serial = 0;
    out.shown_failed = false;
    out.last_page    = -1;
    out.last_serial  = 0;
    out.want.clear();
    if (!app.score) return;
    // THE STORE AT THE INTERIOR'S BOX, or nothing (the declaration).
    const GuiRect box = modal_box_interior_rect(app);
    if (box.w <= 0 || box.h <= 0 || box.w != sv.gray_box_w ||
        box.h != sv.gray_box_h)
        return;
    const std::size_t n = static_cast<std::size_t>(app.score->count());
    std::vector<const GuiScoreGrayPage*> gray_at(n, nullptr);
    for (const GuiScoreGrayPage& g : sv.gray)
        if (g.page >= 0 && static_cast<std::size_t>(g.page) < n)
            gray_at[static_cast<std::size_t>(g.page)] = &g;
    const auto at = [&](int page) -> const GuiScoreGrayPage* {
        if (page < 0 || static_cast<std::size_t>(page) >= n) return nullptr;
        return gray_at[static_cast<std::size_t>(page)];
    };
    if (const GuiScoreGrayPage* g = at(sv.page)) {
        if (g->failed()) out.shown_failed = true;
        else             out.shown_serial = g->serial;
    }
    if (sv.painted_page != sv.page) {
        if (const GuiScoreGrayPage* g = at(sv.painted_page);
            g != nullptr && !g->failed()) {
            out.last_page   = sv.painted_page;
            out.last_serial = g->serial;
        }
    }
    for (const int i : feed_order(app)) {
        const GuiScoreGrayPage* g = at(i);
        if (g == nullptr || g->failed()) continue;
        out.want.push_back(
            GuiCanvasPageTexture{g->serial, g->page, g->w, g->h, g->bytes});
    }
}

void score_folder_changed(AppState& app) {
    AppState::ScoreViewer& sv = app.score_viewer;
    sv.decoder.reset();
    sv.gray.clear();
    sv.gray_asked_at.reset();
    sv.asked.clear();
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
    sv.painted_page   = -1;
    sv.scrub          = AppState::ScoreViewer::ScrubDrag{};
    sv.transport      = Transport::Idle;
    sv.painted_cursor = -1;
    sv.position_owed  = false;
    sv.forward        = false;
    sv.asked.clear();
    sv.seen_audio     = app.score_audio.state();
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
    feed_decoder();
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
    sv.scrub         = AppState::ScoreViewer::ScrubDrag{};
    sv.position_owed = false;
    // THE CURSOR'S FRAME AT THE CLOSE (the head's THE REMEMBERED POSITION);
    // the page road wrote at its last committed page change (a scrub held
    // through the close commits nothing, its lift lost).
    if (score_viewer_has_soundtrack(app)) write_score_viewer_file(app);
    sv.active = false;
    if (held) {
        if (audio.total_frames() > 0) {
            playback.rebind_buffer(GuiBoundAudio::float32(
                audio.samples_ptr(), audio.total_frames(), audio.sample_rate(),
                0));
        }
        // The source is bound: the limiter lamp's snapshot goes with the
        // bind (AppState::bound_limiter_frames); ensure_ready re-takes it.
        app.bound_limiter_frames.clear();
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
    damage_interior();
    damage_row();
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
    if (!app.score_audio.ready() || load_in_place_render_blocked(app))
        return false;
    // THE FENCE, then the bind (the render player's play_wav order): nothing
    // sounds under the viewer — its open took the modal stop — so the stop
    // body finds nothing to stop, and the engine's quiescence is the stop
    // that ended the project's last play.
    playback_lifecycle.stop_playback_if_playing();
    playback.rebind_buffer(GuiBoundAudio::pcm16(app.score_audio.samples(),
                                                app.score_audio.frames(),
                                                app.score_audio.rate()));
    // The bind has left the target buffer: the limiter lamp's snapshot goes
    // (AppState::bound_limiter_frames; the soundtrack carries no sidecar).
    app.bound_limiter_frames.clear();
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
    // the previous page shown under the next page's clock for the whole
    // pause. EVERY PAUSE IS THIS BODY (2026-10-27): toggle_play —
    // PAUSE / Space, and RESET's question through it — the scrub's press and
    // the tick's dead device; the natural end follows its own rest.
    playback_lifecycle.stop_playback_if_playing();
    follow_cursor(active_view_state(app).score_position);
    write_score_viewer_file(app);
    damage_row();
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
    // RULE IS THE KEY'S ALONE: the scrub's lift plays on through play_from,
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
    sv.painted_cursor = -1;
    playback.play(from, score_viewer_frame_range(app).end);
    if (playback.device_unavailable()) {
        rest_at_refused_launch(from);
        return false;
    }
    sv.transport = Transport::Live;
    follow_cursor(from);
    damage_row();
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
// page shown, the frame written through, the row damaged, and the refused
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
    damage_row();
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
        sv.painted_cursor = -1;
        playback.play(*landing, score_viewer_frame_range(app).end);
    }
    rest = *landing;
    follow_cursor(rest);
    damage_row();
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
    damage_interior();
    return true;
}

void GuiScoreViewer::set_start() {
    if (!score_viewer_button_enabled(app, playback,
                                     AppState::ScoreButtonAct::SetStart))
        return;
    app.score_first_page = app.score_viewer.page + 1;
    range_changed();
    write_score_viewer_file(app);
    damage_row();
}

void GuiScoreViewer::set_end() {
    if (!score_viewer_button_enabled(app, playback,
                                     AppState::ScoreButtonAct::SetEnd))
        return;
    app.score_last_page = app.score_viewer.page + 1;
    range_changed();
    write_score_viewer_file(app);
    damage_row();
}

void GuiScoreViewer::range_changed() {
    AppState::ScoreViewer& sv = app.score_viewer;
    // THE GRAY STORE NEEDS NOTHING HERE: the next tick's drain and feed scope
    // it to the new range (scope_gray_to_range, the one owner).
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
        sv.painted_cursor = -1;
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
    damage();
}

void GuiScoreViewer::on_natural_end() {
    // THE FENCE FIRST, through the one stop body (the session word's playing
    // bit is already down; stop() is the quiescence proof), its score fork
    // parking the transport at PAUSED; then, the soundtrack being one track
    // with nothing to continue to, THE REST AT THE RANGE'S END (architect
    // 2026-10-26, "it stops dead where it is otherwise"; the head's
    // THE TRANSPORT): the last page shown, the clock at the range's length,
    // the thumb at the right, written.
    playback_lifecycle.stop_playback_if_playing();
    const ScoreFrameRange fr = score_viewer_frame_range(app);
    active_view_state(app).score_position = fr.end;
    follow_cursor(fr.end);
    write_score_viewer_file(app);
    damage_row();
}

void GuiScoreViewer::tick() {
    AppState::ScoreViewer& sv = app.score_viewer;
    drain_decoder();
    if (!sv.active || !app.score) return;
    take_gpu_page_report();

    // THE SOUNDTRACK'S ARRIVAL OR FAILURE repaints the face it decides: the
    // PLAY key lights, or a load that failed takes the page road's face.
    const GuiScoreAudio::State audio_state = app.score_audio.state();
    if (audio_state != sv.seen_audio) {
        sv.seen_audio = audio_state;
        damage();
    }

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
            // THE PAGE FOLLOWS THE CURSOR, the turn's position owed until the
            // turn is on screen; THE SCRUB tracks every position change and
            // THE CLOCK every change of its label's text (the render player's
            // damage rule, GuiRenderPlayer::tick: the two cells the painter
            // published, the row before its first paint; the label the
            // painter's own, time_label_text over score_viewer_position's
            // clamp into the range, at the soundtrack's rate).
            const int64_t cur = playback.cursor();
            if (follow_cursor(cur)) sv.position_owed = true;
            if (cur != sv.painted_cursor) {
                const ScoreFrameRange fr = score_viewer_frame_range(app);
                const int64_t rate = app.score_audio.rate();
                const auto label_at = [&](int64_t c) {
                    return time_label_text(
                        std::clamp(c, fr.begin, fr.end) - fr.begin,
                        fr.length(), rate);
                };
                const bool label_moved =
                    sv.painted_cursor < 0 ||
                    label_at(cur) != label_at(sv.painted_cursor);
                sv.painted_cursor = cur;
                const GuiRect clock = app.modal_dialog.clock;
                const GuiRect scrub = app.modal_dialog.scrub;
                if (label_moved && clock.w > 0 && clock.h > 0)
                    viewport.invalidate_rect(clock);
                if (scrub.w > 0 && scrub.h > 0) viewport.invalidate_rect(scrub);
                if ((clock.w <= 0 || clock.h <= 0) &&
                    (scrub.w <= 0 || scrub.h <= 0))
                    damage_row();
            }
        }
    }

    // A PAGE TURN UNDER PLAYBACK WRITES THE CURSOR'S FRAME (the head), once
    // the turn has been painted, so the write never stands between the tick
    // and the turn's frame.
    if (sv.position_owed && sv.painted_page == sv.page) {
        sv.position_owed = false;
        if (sv.transport == Transport::Live)
            active_view_state(app).score_position = playback.cursor();
        write_score_viewer_file(app);
    }

    feed_decoder();
}

void GuiScoreViewer::drain_decoder() {
    AppState::ScoreViewer& sv = app.score_viewer;
    bool gray_landed = false;
    for (GuiScorePageResult& r : sv.decoder.drain()) {
        const GuiScorePageKey& k = r.work.key;
        // THE GRAY BYTES into the store, under its box and inside the range
        // as they stand (a result made for another box or a page the range
        // has since dropped is let go); a failed decode stands as an entry
        // with no bytes.
        if (app.score && k.box_w == sv.gray_box_w &&
            k.box_h == sv.gray_box_h) {
            const ScoreViewerRange range = score_viewer_range(app);
            if (k.page >= range.first && k.page <= range.last) {
                GuiScoreGrayPage g = std::move(r.gray);
                if (g.failed())
                    g = GuiScoreGrayPage{k.page, k.box_w, k.box_h, 0, 0, {}};
                g.serial = next_gray_serial();
                std::erase_if(sv.gray, [&](const GuiScoreGrayPage& e) {
                    return e.page == k.page;
                });
                sv.gray.push_back(std::move(g));
                gray_landed = true;
            }
        }
    }
    if (gray_landed) {
        scope_gray_to_range();
        note_gray_complete();
    }
}

void GuiScoreViewer::scope_gray_to_range() {
    AppState::ScoreViewer& sv = app.score_viewer;
    if (!app.score) return;
    // THE RANGE SCOPES THE GRAY STORE (score_viewer.h's head, architect
    // 2026-10-27): every page outside the range as it stands now goes, so
    // every road that moves a bound — START, END, RESET's confirm — is
    // covered without being named. Two ints against a vector of at most the score's pages.
    const ScoreViewerRange r = score_viewer_range(app);
    std::erase_if(sv.gray, [&](const GuiScoreGrayPage& g) {
        return g.page < r.first || g.page > r.last;
    });
}

void GuiScoreViewer::settle_gray_on_gpu() {
    AppState::ScoreViewer& sv = app.score_viewer;
    GuiCanvasPage& gp = gui_canvas_frame().page;
    // THE REPORT'S HELD SERIALS (ascending, GuiGlCanvas::reconcile_pages) are
    // the textures as the last present left them: a serial leaves the list
    // only when that present deleted its texture, so a released entry absent
    // from it has no picture anywhere.
    const auto held = [&](uint64_t serial) {
        return std::binary_search(gp.held.begin(), gp.held.end(), serial);
    };
    // THE ENTRY AND THE TEXTURE LEAVE TOGETHER (the head's TWO HOLDINGS): a
    // released entry whose texture went — the request stopped naming it
    // while the store stood: the interior left the store's box and came
    // back with no feed clearing the store between, the viewer closed or
    // the interior empty (the feed's early return) — goes, and the feed
    // asks its page from the file again.
    std::erase_if(sv.gray, [&](const GuiScoreGrayPage& g) {
        return g.released && !held(g.serial);
    });
    // THE BYTES GO ONCE THE TEXTURE IS HELD: the store's copy and the
    // request's, the two owners left (no job carries the bytes: every job
    // reads the file), so the buffer is freed here; the request's next publish carries the entry with no bytes,
    // which the reconciliation skips, the texture being held.
    for (GuiScoreGrayPage& g : sv.gray) {
        if (!g.bytes || !held(g.serial)) continue;
        for (GuiCanvasPageTexture& w : gp.want)
            if (w.serial == g.serial) w.bytes.reset();
        g.bytes.reset();
        g.released = true;
    }
}

void GuiScoreViewer::note_gray_complete() {
    AppState::ScoreViewer& sv = app.score_viewer;
    if (!app.score || sv.gray_box_w <= 0 || sv.gray_box_h <= 0) return;
    // THE STORE HOLDS ONLY THE RANGE'S PAGES AT ITS BOX, one entry a page
    // (the drain's rule, the feed's box rule, and scope_gray_to_range ahead
    // of both of this body's callers), so it is whole exactly when it counts
    // the range.
    const bool whole =
        static_cast<int>(sv.gray.size()) == score_viewer_range(app).count();
    const auto now = std::chrono::steady_clock::now();
    if (!whole) {
        if (!sv.gray_asked_at) sv.gray_asked_at = now;
        return;
    }
    if (!sv.gray_asked_at) return;
    // THE COMPLETION'S TIMING LINE (architect 2026-10-26): the pages
    // held (a failed decode holds none), their bytes in decimal megabytes —
    // w x h a page, the gray page's size wherever it is held, so a page the
    // store has released to its texture (settle_gray_on_gpu)
    // still counts — the seconds since the store found itself short.
    int         held  = 0;
    std::size_t bytes = 0;
    for (const GuiScoreGrayPage& g : sv.gray) {
        if (g.failed()) continue;
        ++held;
        bytes += static_cast<std::size_t>(g.w) * static_cast<std::size_t>(g.h);
    }
    std::fprintf(stderr,
                 "warptempo_gui: score pages %d held as gray, %.1f MB, %.1f s "
                 "since asked\n",
                 held, static_cast<double>(bytes) / 1e6,
                 std::chrono::duration<double>(now - *sv.gray_asked_at).count());
    sv.gray_asked_at.reset();
}

void GuiScoreViewer::feed_decoder() {
    AppState::ScoreViewer& sv = app.score_viewer;
    if (!sv.active || !app.score) return;
    const GuiRect box = modal_box_interior_rect(app);
    if (box.w <= 0 || box.h <= 0) return;
    // THE BOX PRINTED (architect 2026-10-26): the fit box every page job
    // carries, ONE stderr line per geometry (the tablet's logcat
    // warptempo:I), again only when the pair changes. It is
    // the figure tools/score_extract.py's --fit W:H takes to pre-size the
    // pages for this device's screen and gui_scale: the box is the program's
    // layout (modal_box_interior_rect), which no tool recomputes. The main
    // thread's alone, as this body is.
    static int printed_w = 0;
    static int printed_h = 0;
    if (box.w != printed_w || box.h != printed_h) {
        printed_w = box.w;
        printed_h = box.h;
        std::fprintf(stderr, "warptempo_gui: score page box %dx%d\n", box.w,
                     box.h);
    }
    const ScoreViewerRange r = score_viewer_range(app);
    const int p = sv.page;
    const auto in_reach = [&](int i) {
        return i >= r.first && i <= r.last && i >= p - kNearReach &&
               i <= p + kNearReach;
    };
    // THE GRAY STORE'S SCOPE (score_viewer.h's head), enforced at every
    // feed: a box change drops the store whole, and the pages outside the
    // range go.
    if (box.w != sv.gray_box_w || box.h != sv.gray_box_h) {
        sv.gray.clear();
        sv.gray_box_w = box.w;
        sv.gray_box_h = box.h;
        sv.gray_asked_at.reset();
    }
    scope_gray_to_range();
    settle_gray_on_gpu();
    note_gray_complete();
    // THE LIKELY ORDER (likely_order): the shown page, then forward first
    // while the soundtrack sounds or after NEXT, both ways otherwise.
    const bool ahead = sv.transport == Transport::Live || sv.forward;
    // The store by page (one entry a page, at the store's box: the head).
    const std::size_t n = static_cast<std::size_t>(app.score->count());
    std::vector<const GuiScoreGrayPage*> gray_at(n, nullptr);
    for (const GuiScoreGrayPage& g : sv.gray)
        if (g.page >= 0 && static_cast<std::size_t>(g.page) < n)
            gray_at[static_cast<std::size_t>(g.page)] = &g;
    std::vector<GuiScorePageWork> works;
    std::vector<char>             queued(n, 0);
    // THE NEAR REACH FIRST: the shown page and up to kNearReach either side
    // of it in the range, in the likely order, each the store lacks; a page
    // whose store entry failed is never asked for again (the entry stands).
    for (const int i : likely_order(p, kNearReach, ahead)) {
        if (!in_reach(i)) continue;
        if (gray_at[static_cast<std::size_t>(i)] != nullptr) continue;
        queued[static_cast<std::size_t>(i)] = 1;
        works.push_back(
            GuiScorePageWork{GuiScorePageKey{i, box.w, box.h}});
    }
    // THEN THE REST OF THE RANGE: every page the store lacks, in the same
    // likely order reaching the whole range.
    for (const int i : likely_order(p, r.count(), ahead)) {
        if (i < r.first || i > r.last) continue;
        const std::size_t at = static_cast<std::size_t>(i);
        if (queued[at] || gray_at[at] != nullptr) continue;
        works.push_back(GuiScorePageWork{GuiScorePageKey{i, box.w, box.h}});
    }
    if (works == sv.asked) return;
    // The jobs made only for a changed order, each the page's path.
    std::vector<GuiScorePageJob> jobs;
    jobs.reserve(works.size());
    for (const GuiScorePageWork& w : works) {
        GuiScorePageJob job;
        job.work = w;
        job.file = app.score->page_file(w.key.page);
        jobs.push_back(std::move(job));
    }
    sv.asked = std::move(works);
    sv.decoder.request(std::move(jobs));
}

void GuiScoreViewer::damage() {
    viewport.invalidate_rect(modal_area_rect(app));
}

void GuiScoreViewer::damage_interior() {
    if (score_viewer_page_stands(app)) {
        request_frame();
        return;
    }
    viewport.invalidate_rect(modal_box_interior_rect(app));
}

void GuiScoreViewer::request_frame() {
    const GuiRect box = modal_box_interior_rect(app);
    if (box.w <= 0 || box.h <= 0) return;
    viewport.invalidate_rect(GuiRect{box.x, box.y, 1, 1});
}

void GuiScoreViewer::take_gpu_page_report() {
    AppState::ScoreViewer& sv = app.score_viewer;
    const GuiCanvasPage& gp = gui_canvas_frame().page;
    // THE PAGE ON SCREEN (the head's THE GPU PAGE): the last present's
    // for this session; a report from before the open is another session's.
    if (gp.drawn_session == sv.session) sv.painted_page = gp.drawn_page;
    if (!score_viewer_page_stands(app)) return;
    const GuiRect box = modal_box_interior_rect(app);
    if (box.w != sv.gray_box_w || box.h != sv.gray_box_h) return;
    // Only an entry with bytes can be uploaded: a failed one has none, and a
    // released one is held (settle_gray_on_gpu).
    for (const GuiScoreGrayPage& g : sv.gray) {
        if (!g.bytes) continue;
        if (!std::binary_search(gp.held.begin(), gp.held.end(), g.serial)) {
            request_frame();
            return;
        }
    }
}

void GuiScoreViewer::damage_row() {
    viewport.invalidate_rect(modal_controls_row_rect(app));
}
