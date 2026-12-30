#include "canvas_scroll.h"

#include "app_state.h"
#include "audio.h"
#include "canvas_sink.h"          // gui_canvas_frame, the frame's stretch
#include "gui_theme.h"            // canvas_scheme, the camera's spring
#include "input_handler.h"
#include "platform.h"
#include "stretch_mapping.h"      // gui_stretch_frame_empty, the slide's yield to a stretched frame
#include "viewport.h"
#include "warp_frame_map_view.h"  // painter_samples_per_pixel, nearest_viewport_grid_point

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>

// THE WAVEFORM'S FLING AND STRETCH, THE BODIES (the rule at canvas_scroll.h's
// head; the physics scroll_physics.h's). Every body here runs on the loop
// thread. Each restates the piece of RecyclerView's feed it is
// (androidx recyclerview/widget/RecyclerView.java), by the framework's own
// method name.

namespace {

// CLOCK_MONOTONIC in ns: the clock the vsync frame times are on
// (GuiPlatform::painting_vsync_frame_ns), so a fling started here at the
// lift's delivery and a frame
// stepped at its vsync's time are of one clock (steady_clock is
// CLOCK_MONOTONIC on this platform, monotonic_ms's note, app_state.h).
int64_t scroll_now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

// THE CAMERA AT ITS WALLS: RecyclerView asks canScrollHorizontally(∓1); here
// the left wall is frame 0 and the right the frame-0 lattice's last rest
// (max_viewport_start_grid, the one right-wall owner). With the whole song in
// view the camera stands on both.
bool camera_at_start(const AppState& app) {
    return app.viewport_start_sample <= 0;
}
bool camera_at_end(const AppState& app, const GuiAudio& audio) {
    return app.viewport_start_sample >= max_viewport_start_grid(app, audio);
}

// THE ZOOM AT ITS LIMITS (the barrel's walls, architect 2026-12-01): the
// level on the live floor, the deepest zoom-in (effective_min_zoom_level),
// or on the per-file ceiling, the whole song (effective_max_zoom_level), the
// one owner of each bound, read as nav_drag_zoom_level reads them; the
// ceiling's total the camera's domain's, as clamp_zoom_level's is
// (camera_total_frames, app_state.h).
bool zoom_at_in_limit(const AppState& app, const GuiAudio& audio) {
    return app.zoom_level <= effective_min_zoom_level(audio.working_column());
}
bool zoom_at_out_limit(const AppState& app, const GuiAudio& audio) {
    return app.zoom_level >=
           effective_max_zoom_level(waveform_area(app).w,
                                    camera_total_frames(app, audio),
                                    audio.working_column());
}

// AN EDGE AT ITS WALL (canvas_scroll.h's THE WALLS: an edge knows what fed
// it): the start's edge stands at the camera on frame 0 where a pan fed it,
// at the zoom on its floor where the barrel's zoom fed it; the end's at the
// camera on the right wall, or at the zoom on its ceiling. RecyclerView's
// canScrollHorizontally term, asked of whichever travel made the stretch.
bool start_edge_at_wall(const GuiCanvasScroll& cs, const AppState& app,
                        const GuiAudio& audio) {
    return cs.start_fed_by_zoom ? zoom_at_in_limit(app, audio)
                                : camera_at_start(app);
}
bool end_edge_at_wall(const GuiCanvasScroll& cs, const AppState& app,
                      const GuiAudio& audio) {
    return cs.end_fed_by_zoom ? zoom_at_out_limit(app, audio)
                              : camera_at_end(app, audio);
}

// WHAT FEEDS AN EDGE IS SEATED WHERE IT LEAVES REST (every pull and absorb
// of the hand's road that can start a finished edge calls this first):
// `by_zoom` true for the barrel's zoom, false for a pan or its fling; the
// flight's mark lowered, the edge being the hand's (a key's camera in flight
// seats its own feed, feed_flight_edge below); and FOR THE ZOOM, THE GIVE'S
// PIVOT beside the mark (GuiCanvasScroll::start_pivot / end_pivot: `pivot`,
// the zoom anchor's stem as painted, zoom_anchor_pivot), FOLLOWING THE ANCHOR
// where `follows` (the barrel's drag, which goes on feeding the edge) and
// held where not (the zoom fling's absorb, after which nothing feeds it). An
// edge already in motion keeps the feed, and the pivot, that started it; the
// flags are read only while the edge is not finished.
void seat_edge_feed(GuiCanvasScroll& cs, bool start, bool by_zoom,
                    double pivot = 0.0, bool follows = false) {
    const GuiEdgeStretch& edge = start ? cs.at_start : cs.at_end;
    if (!edge.finished()) return;
    (start ? cs.start_fed_by_zoom : cs.end_fed_by_zoom)         = by_zoom;
    (start ? cs.start_fed_by_flight : cs.end_fed_by_flight)     = false;
    (start ? cs.start_pivot : cs.end_pivot)                     = pivot;
    (start ? cs.start_pivot_follows : cs.end_pivot_follows)     = by_zoom && follows;
}

// THE ZOOM ANCHOR'S STEM AS PAINTED, the give's pivot for the barrel's drag
// and its fling (canvas_scroll.h's THE WALLS): the anchor's song position
// `anchor_sample` through the stem's own place (strip_anchor_stem_x, as
// paint_strip_drag_anchor reads it), on the live camera — the camera every
// frame of the drag and of the fling publishes its plate at (each placement
// owes the plate's synchronous rebuild, Viewport::apply_strip_drag_zoom, and
// at a limit the placement moves nothing), so it is the plate's basis the
// stem is painted on. Device px from the waveform's left edge, which is the
// scrolling rows' (canvas_scroll_rect).
double zoom_anchor_pivot(const AppState& app, const GuiAudio& audio,
                         double anchor_sample) {
    const GuiRect area = waveform_area(app);
    const double  q    = painter_samples_per_pixel(app, audio, area);
    if (area.w <= 0 || !(q > 0.0)) return 0.0;
    return strip_anchor_stem_x(anchor_sample,
                               static_cast<double>(app.viewport_start_sample),
                               q, app.viewport_lattice_origin, area.w);
}

// THE TRAVEL A WALL REFUSED, in device px: after a placement that asked for
// the song frame `anchor_sample` at the column `anchor_col`, how far the
// settled camera stands from the start that placement asked for — POSITIVE
// where the left wall held the content back from moving further right (the
// start edge's pull), NEGATIVE at the right wall (the end edge's), 0 where
// the placement landed. THE TEST IS THE PAN ARM'S OWN (apply_touch_nav_update's
// re-seat (3): a settled start other than the lattice point nearest the
// requested one is the chokepoint's wall, or the whole-song park at 0), with
// the camera read on the wall the travel ran into, and the length is
// measured from the start asked for as a real number, before the lattice's
// snap.
double wall_overshoot_px(const AppState& app, const GuiAudio& audio,
                         double anchor_sample, double anchor_col) {
    const double q = painter_samples_per_pixel(app, audio, waveform_area(app));
    if (!(q > 0.0)) return 0.0;
    const double requested = anchor_sample - anchor_col * q;
    if (nearest_viewport_grid_point(
            static_cast<int64_t>(std::nearbyint(requested)), q,
            app.viewport_lattice_origin) == app.viewport_start_sample)
        return 0.0;
    const double over =
        (static_cast<double>(app.viewport_start_sample) - requested) / q;
    if (over > 0.0) return camera_at_start(app) ? over : 0.0;
    return camera_at_end(app, audio) ? over : 0.0;
}

// THE CAMERA THE FLING LAST SETTLED, recorded and compared (its seven
// fields, GuiCanvasScroll::Fling's: the pan's own five and the two view
// switches that keep them).
void record_fling_camera(GuiCanvasScroll::Fling& f, const AppState& app) {
    f.vp           = app.viewport_start_sample;
    f.origin       = app.viewport_lattice_origin;
    f.level        = app.zoom_level;
    f.tab_view     = app.active_tab_view;
    f.audio_view   = app.active_audio_view;
    f.markers_view = app.active_markers_view;
    f.history      = app.history_mode.active;
}
bool fling_camera_stands(const GuiCanvasScroll::Fling& f, const AppState& app) {
    return f.vp == app.viewport_start_sample &&
           f.origin == app.viewport_lattice_origin &&
           f.level == app.zoom_level &&
           f.tab_view == app.active_tab_view &&
           f.audio_view == app.active_audio_view &&
           f.markers_view == app.active_markers_view &&
           f.history == app.history_mode.active;
}

// ONE EDGE'S SHARE OF A DRAG (RecyclerView.releaseHorizontalGlow, one edge's
// half): `into_px` is the contact's travel this frame toward the edge's wall
// (negative away from it). The edge takes all of it — a pull grows with it
// or shrinks with it — but what would carry the stretch under 0, which is
// returned, still as travel toward the wall (so negative): the part left to
// scroll. A stretch dragged back to 0 is released.
double edge_takes_drag(GuiEdgeStretch& edge, double into_px, double size_px,
                       int64_t now_ns) {
    const double showing = edge.distance;
    const double delta   = into_px / size_px;
    (void)edge.pull_by(delta);
    if (showing + delta > 0.0) return 0.0;
    edge.release(now_ns);
    return into_px + showing * size_px;
}

// THE FRAME'S GIVE WRITTEN FOR THE GL CANVAS (GuiCanvasDrawList::Stretch's
// `give`, `pivot` and the margins' grounds; canvas_scroll.h's THE WALLS): the
// zoom-fed edges' damped vector and its pivot, and the plain grounds a
// shrunk picture's margins show — the slide's two words, the lane's tone
// over the rows above the waveform's first and the waveform's ground under
// them (step_canvas_slide writes the same).
void write_frame_give(GuiCanvasDrawList::Stretch& shown,
                      const GuiCanvasScroll& cs, const AppState& app) {
    shown.give         = static_cast<float>(cs.give_vector());
    shown.pivot        = static_cast<float>(cs.give_pivot());
    shown.lane_word    = argb32_opaque_word(palette().lane_face);
    shown.ground_word  = argb32_opaque_word(palette().waveform_canvas);
    shown.lane_end_row = waveform_area(app).y;
}

// A FLING'S END, every one (canvas_scroll.h's WHAT ENDS A FLING): the bit
// down and, during a play, the playback predictor re-anchored once, as the
// pan's own end re-anchors it (end_touch_nav: the fling's frames are
// mid-gesture placements, which skip the resync). Nothing where no fling
// lives.
void end_canvas_fling(GuiCanvasScroll& cs, GuiPlayback& playback) {
    if (!cs.fling.live) return;
    cs.fling.live = false;
    if (playback.is_playing()) playback.resync_predictor();
}

} // namespace

void canvas_fling_offer(GuiPlatform& gui, const GuiFlingOffer& offer) {
    gui.deliver_fling_offer(offer.velocity_px_s, offer.distance_px,
                            offer.duration_ms);
}

GuiRect canvas_scroll_rect(const AppState& app) {
    const GuiRect wf   = waveform_area(app);
    const GuiRect lane = top_strip_area(app);
    if (wf.w <= 0 || wf.h <= 0 || lane.y >= wf.y + wf.h)
        return GuiRect{0, 0, 0, 0};
    return GuiRect{wf.x, lane.y, wf.w, wf.y + wf.h - lane.y};
}

bool canvas_scroll_veiled(const AppState& app, const GuiAudio& audio,
                          bool editor) {
    return app.prompt.active || app.batch_progress.active ||
           folder_overlay_stands(app) || score_viewer_stands(app) || editor ||
           app.loading || audio.total_frames() <= 0;
}

// THE OFFER, STORED (the platform's hook; canvas_scroll.h's THE OFFER): it
// stands until the navigation's end takes it (a pan's, or the barrel
// zoom's) or the next first down discards it.
void GuiInputHandler::note_fling_offer(const GuiFlingOffer& offer) {
    app.canvas_scroll.offered = true;
    app.canvas_scroll.offer   = offer;
}

// EVERY FIRST CONTACT'S DOWN, at `at`, ahead of anything that down delivers
// (the pan-zone query's hook, main.cpp: the platform's one call at each
// first down). An offer no navigation took dies here. A LIVE FLING ENDS,
// the pan's or the zoom's, wherever
// on the surface the contact landed, where its last frame put it (ON SCREEN
// IS AS PAINTED): the camera never moves under a contact. AND A CONTACT
// ON THE ROWS THAT SCROLL WITH THE SONG IS THE CATCH (RecyclerView's
// ACTION_DOWN: `stopGlowAnimations(e) || mScrollState == SCROLL_STATE_SETTLING`
// makes the touch a drag and no click): each edge whose stretch shows at
// its wall takes a pull of 0, which holds it where it stands, and where the
// contact stopped a fling, a key's camera in flight, a slide (canvas_scroll.h's
// THE SLIDE), a fade or the map's blend (THE MAP'S BLEND) OR ANY EDGE'S
// STRETCH SHOWS the press it delivers is swallowed
// (swallow_caught_press). THE SWALLOW TESTS WHAT IS SHOWN
// (canvas_scroll.h's INPUT DURING A STRETCH): an edge whose wall the camera
// has left since the last frame (a key's camera move over a stretch going
// back; its wall the one that fed it, start_edge_at_wall / end_edge_at_wall)
// is not held, RecyclerView's canScrollHorizontally term, and the next
// frame's step finishes it; but the picture under the contact is still
// stretched, so the contact aims at nothing either. THOSE ROWS ARE THE WHOLE
// CANVAS COLUMN, THE LANE AMONG THEM (canvas_scroll_rect): a caught
// press there acts on nothing, as a caught press on the ruler places no
// playhead (the Material chrome's touches never
// reach here at all). THE HOLD ITSELF CHANGES NOTHING ON SCREEN and
// declares no damage: a held spring, a stopped fling and a stopped flight
// simply stop being stepped. WHAT THE DOWN LANDS CHANGES THE PICTURE TO ITS
// LANDING, each landing owing its own frame: a slide's (land_canvas_slide),
// a fade's (land_canvas_fade) and the map's blend's, the live map shown
// (land_map_blend).
void GuiInputHandler::catch_canvas_scroll(const GuiPointerPlace& at) {
    GuiCanvasScroll& cs = app.canvas_scroll;
    cs.offered = false;
    cs.caught  = false;
    cs.zoomed  = false;
    // A KEY'S CAMERA IN FLIGHT IS CAUGHT THE SAME WAY (canvas_scroll.h's
    // THE CAMERA IN FLIGHT, 5; RecyclerView's ACTION_DOWN reads one
    // SCROLL_STATE_SETTLING for a fling and a smoothScrollBy alike): stopped
    // where it stands, wherever the contact landed, and on the scrolling
    // rows the contact is the catch.
    const bool flying = stop_camera_flight();
    // A SLIDE IN FLIGHT IS LANDED AT THE DOWN AND THE CONTACT IS ITS CATCH
    // (canvas_scroll.h's THE SLIDE, WHAT LANDS IT): the press it would deliver
    // is aimed through a picture in motion, so on the scrolling rows it is
    // swallowed as a fling's catch is; the next frame is the live panel in
    // place. A FADE THE SAME WAY (canvas_scroll.h's THE FADE, WHAT LANDS
    // IT): the picture under the contact is not yet on the glass; the next
    // frame is the plain frame.
    const bool sliding = app.canvas_slide.live;
    land_canvas_slide(viewport);
    const bool fading = app.canvas_fade.live;
    land_canvas_fade(viewport);
    // THE MAP'S BLEND THE SAME WAY (canvas_scroll.h's THE MAP'S BLEND, WHAT
    // LANDS IT AT ONCE): landed at the down, so no press aims through a
    // moving picture and nothing authors against a mid-blend map; on the
    // scrolling rows the contact is its catch.
    const bool blending = app.map_blend.live;
    land_map_blend(viewport);
    if (!cs.live() && !flying && !sliding && !fading && !blending) return;
    const bool on_lanes = rect_contains(canvas_scroll_rect(app), at.x, at.y);
    const bool shows =
        cs.at_start.distance != 0.0 || cs.at_end.distance != 0.0;
    if (on_lanes && cs.at_start.distance != 0.0 &&
        start_edge_at_wall(cs, app, audio))
        (void)cs.at_start.pull_by(0.0);
    if (on_lanes && cs.at_end.distance != 0.0 &&
        end_edge_at_wall(cs, app, audio))
        (void)cs.at_end.pull_by(0.0);
    cs.caught = on_lanes && (flying || sliding || fading || blending ||
                             cs.fling.live || shows);
    end_canvas_fling(cs, playback);
}

// THE CATCHING CONTACT'S PRESS IS NO ACT (on_button_press's arm, right after
// the A/B audition's end and ahead of every veil and claim): asked once per
// press, true for the one press of the contact that caught, which then arms
// nothing, so its release finds nothing to run.
bool GuiInputHandler::swallow_caught_press() {
    if (!app.canvas_scroll.caught) return false;
    app.canvas_scroll.caught = false;
    return true;
}

// A DRAG OVER A STRETCH THAT SHOWS GOES TO THE STRETCH FIRST
// (RecyclerView.releaseHorizontalGlow; the pan arm's call and the barrel
// zoom's, ahead of the placement: one rule for a one-contact drag, pan or
// zoom, whichever made the stretch, architect 2026-12-01): `dx` the
// contact's travel this frame in device px, positive rightward; returns the
// part left for the pan to scroll or the zoom to spend, `dx` itself where no
// stretch shows. A rightward drag runs into the start edge's wall, a
// leftward one into the end edge's (the wall the one that fed the edge,
// start_edge_at_wall / end_edge_at_wall); an edge not standing at its wall is
// released instead and takes nothing. The edge's change is the picture's, so
// it declares the lanes' damage (the placement may be a no-op at the wall).
double GuiInputHandler::stretch_takes_drag_travel(double dx) {
    GuiCanvasScroll& cs = app.canvas_scroll;
    if (cs.at_start.distance == 0.0 && cs.at_end.distance == 0.0) return dx;
    const double size = static_cast<double>(canvas_scroll_rect(app).w);
    if (!(size > 0.0)) return dx;
    const int64_t now = scroll_now_ns();
    double left = dx;
    if (cs.at_start.distance != 0.0) {
        if (!start_edge_at_wall(cs, app, audio)) cs.at_start.release(now);
        else left = edge_takes_drag(cs.at_start, dx, size, now);
    } else {
        if (!end_edge_at_wall(cs, app, audio)) cs.at_end.release(now);
        else left = -edge_takes_drag(cs.at_end, -dx, size, now);
    }
    viewport.invalidate_waveform_area();
    return left;
}

// A DRAG PAST A WALL PULLS (RecyclerView.pullGlows, fed the scroll's
// unconsumed part; the pan arm's call, after its placement): the travel the
// wall just refused (wall_overshoot_px, of the placement the arm made) goes
// to that wall's edge as a fraction of the lanes' width. Nothing where the
// placement landed.
void GuiInputHandler::pull_canvas_stretch(double anchor_sample,
                                          double anchor_col) {
    const double over =
        wall_overshoot_px(app, audio, anchor_sample, anchor_col);
    if (over == 0.0) return;
    const double size = static_cast<double>(canvas_scroll_rect(app).w);
    if (!(size > 0.0)) return;
    GuiCanvasScroll& cs = app.canvas_scroll;
    if (over > 0.0) {
        seat_edge_feed(cs, /*start=*/true, /*by_zoom=*/false);
        (void)cs.at_start.pull_by(over / size);
    } else {
        seat_edge_feed(cs, /*start=*/false, /*by_zoom=*/false);
        (void)cs.at_end.pull_by(-over / size);
    }
    viewport.invalidate_waveform_area();
}

// A ZOOM PAST ITS LIMIT PULLS (architect 2026-12-01; RecyclerView.pullGlows
// re-axised: the barrel zoom's call, after its placement): the travel the
// zoom's limit refused (NavZoomStep::over_px, device px signed as the pen's
// travel) goes to the edge THE SAME PEN DIRECTION FEEDS IN A PAN — rightward,
// past the deepest zoom-in, the start's; leftward, past the whole song, the
// end's — as a fraction of the lanes' width, and that edge's wall is the
// zoom's limit while it shows (seat_edge_feed). ITS PICTURE IS THE GIVE ABOUT
// THE STEM (architect 2026-12-03; canvas_scroll.h's THE WALLS): the pivot
// seated with the feed is the anchor's stem as painted, and it follows the
// stem while this drag feeds the edge (step_canvas_scroll).
void GuiInputHandler::pull_zoom_stretch(double over_px) {
    if (over_px == 0.0) return;
    const double size = static_cast<double>(canvas_scroll_rect(app).w);
    if (!(size > 0.0)) return;
    GuiCanvasScroll& cs = app.canvas_scroll;
    const double pivot =
        zoom_anchor_pivot(app, audio, app.touch_nav_zoom.anchor_sample);
    if (over_px > 0.0) {
        seat_edge_feed(cs, /*start=*/true, /*by_zoom=*/true, pivot,
                       /*follows=*/true);
        (void)cs.at_start.pull_by(over_px / size);
    } else {
        seat_edge_feed(cs, /*start=*/false, /*by_zoom=*/true, pivot,
                       /*follows=*/true);
        (void)cs.at_end.pull_by(-over_px / size);
    }
    viewport.invalidate_waveform_area();
}

// A ZOOM FRAME (apply_touch_nav_update's every-zoom-frame call, a pinch's or
// the barrel's, refused or applied): the stream is marked zoomed, so a pan
// that follows the zoom in the stream flings nothing
// (GuiCanvasScroll::zoomed). UNDER THE PINCH BOTH EDGES ARE FINISHED
// (canvas_scroll.h's THE WALLS: the pinch takes none of the pan's kit,
// architect 2026-12-01). FINISHED, NOT RELEASED: a released spring would run
// back over the pinch's frames, distorting the picture about its held
// anchor and its stem while they must stand still, and a stock pinch has no
// stretch whose answer could say otherwise (ScaleGestureDetector keeps no
// velocity and no edge); the framework's own immediate end is
// EdgeEffect.finish. A stretch that showed owes the lanes' damage, so the
// next frame is drawn plain even where this frame's zoom was refused and
// placed nothing. The barrel's zoom finishes nothing here: a stretch that
// shows takes its travel first (stretch_takes_drag_travel). A fling needs no
// end here: the contact's down ended it.
void GuiInputHandler::zoom_canvas_scroll(bool pinch) {
    GuiCanvasScroll& cs = app.canvas_scroll;
    cs.zoomed = true;
    if (!pinch) return;
    if (cs.at_start.finished() && cs.at_end.finished()) return;
    cs.at_start.finish();
    cs.at_end.finish();
    viewport.invalidate_waveform_area();
}

// THE NAVIGATION'S END (end_touch_nav's call, every end: a lift, a cancel,
// focus loss). THE FLING'S FORK FIRST, where the lift brought an offer and
// either A PAN stood at the end (`pan_live`, the pan's seat) AND NO FRAME OF
// THIS CONTACT STREAM ZOOMED (GuiCanvasScroll::zoomed: the pan that follows
// a zoom in the same stream flings nothing; the stream's mark is lowered
// here), or THE BARREL'S ZOOM stood at it (`zoom_live`: the pen lifting with
// the barrel held, its seat kept as the retained anchor, end_touch_nav)
// (RecyclerView.fling: "Flinging while the edge effect is active should
// affect the edge effect, not scrolling"): over an edge whose stretch shows,
// a lift the edge absorbs (gui_stretch_absorbs_lift) goes to its spring and
// nothing flings; every other lift FLINGS — the curve from the platform's
// distance and duration, started now (the lift's delivery on the loop, not
// the event's own time), carrying the pan's held frame from the column it
// stands at (projected through the camera the pan's last frame settled), or
// the zoom's held frame at its held column and the level of the lift, from
// which the curve's travel counts levels (step_canvas_scroll). The fork is
// one for both: the zoom's velocity is the pen's along x, signed as a pan's,
// so it runs into the edge the same direction feeds.
// THEN BOTH EDGES ARE RELEASED (releaseGlows): a stretch still
// held starts back from rest; one just absorbed, or one a fling will take
// down, is left to its own road. Under a page no fling starts.
void GuiInputHandler::lift_canvas_scroll(bool pan_live,
                                         double pan_anchor_sample,
                                         bool zoom_live) {
    GuiCanvasScroll& cs = app.canvas_scroll;
    const bool          offered = cs.offered;
    const GuiFlingOffer offer   = cs.offer;
    const bool          zoomed  = cs.zoomed;
    cs.offered = false;
    cs.zoomed  = false;
    const int64_t now  = scroll_now_ns();
    const double  size = static_cast<double>(canvas_scroll_rect(app).w);
    const double  q    = painter_samples_per_pixel(app, audio,
                                                   waveform_area(app));
    const bool pan_flings = pan_live && !zoomed;
    if ((pan_flings || zoom_live) && offered && offer.duration_ms > 0 &&
        size > 0.0 &&
        q > 0.0 &&
        !canvas_scroll_veiled(app, audio, keyboard_modal_editor_active())) {
        // The velocity is the contact's: rightward runs into the start
        // edge's wall, leftward into the end edge's.
        const double velocity = static_cast<double>(offer.velocity_px_s);
        const double length   = std::fabs(static_cast<double>(offer.distance_px));
        bool flings = true;
        if (cs.at_start.distance != 0.0) {
            if (gui_stretch_absorbs_lift(cs.at_start, velocity, length, size)) {
                cs.at_start.absorb(velocity, now);
                flings = false;
            }
        } else if (cs.at_end.distance != 0.0) {
            if (gui_stretch_absorbs_lift(cs.at_end, -velocity, length, size)) {
                cs.at_end.absorb(-velocity, now);
                flings = false;
            }
        }
        if (flings) {
            GuiCanvasScroll::Fling& f = cs.fling;
            f.live          = true;
            f.curve         = GuiFlingCurve{
                static_cast<double>(offer.distance_px),
                static_cast<double>(offer.duration_ms) / 1000.0};
            f.start_ns      = now;
            f.last_position = 0.0;
            f.zoom          = !pan_flings;
            if (f.zoom) {
                const TouchNavZoomState& z = app.touch_nav_zoom;
                f.anchor_sample = z.anchor_sample;
                f.anchor_col    = z.anchor_col;
                f.zoom_level0   = app.zoom_level;
                f.zoom_travel   = 0.0;
            } else {
                f.anchor_sample = pan_anchor_sample;
                f.anchor_col    =
                    (pan_anchor_sample -
                     static_cast<double>(app.viewport_start_sample)) / q;
            }
            record_fling_camera(f, app);
        }
    }
    // AN EDGE A KEY'S CAMERA IN FLIGHT FEEDS IS NOT THE LIFT'S TO RELEASE
    // (the tick's rule, tick_canvas_scroll: the flight's frame holds it): a
    // flight can stand at a lift — an act of the chrome's while a contact is
    // down, the double-tap drop's own (canvas_scroll.h's THE PEN'S TWO ENDS
    // THAT ARE ACTS).
    if (!cs.start_fed_by_flight) cs.at_start.release(now);
    if (!cs.end_fed_by_flight)   cs.at_end.release(now);
    // THE DRAG NO LONGER FEEDS A GIVE: its pivot stands where it last was,
    // through the release's spring, a catch and whatever drag comes over it
    // (GuiCanvasScroll::start_pivot_follows).
    cs.start_pivot_follows = false;
    cs.end_pivot_follows   = false;
    if (cs.live()) viewport.invalidate_waveform_area();
}

// THE TICK'S HALF, one bool on a still canvas. (1) A PAGE OVER THE LANES ends
// it all at once (canvas_scroll_veiled): the fling ends, both edges are
// finished, and the lanes' damage brings the unstretched frame. (2) A HELD
// STRETCH NO DRAG HOLDS IS RELEASED: no contact is down — the catching
// contact that lifted as a tap ran no navigation end, and a fling another
// camera move ended may leave the edge it was taking down held — or the
// contact that is down drives a pointer gesture, which is no navigation (a
// sweep the catching contact began under TRIM or ADD SEL, whose bound the
// unstretched arithmetic places). A live pan or barrel zoom is never such a
// gesture (its
// frames are refused while one is live, apply_touch_nav_update's state
// refusal), and a catching contact's own press arms nothing
// (swallow_caught_press), so a stretch held still under it stays held. The
// lift's own release is lift_canvas_scroll's, this is every other road's,
// within one tick of it. AN EDGE A KEY'S CAMERA IN FLIGHT FEEDS IS NOT
// RELEASED: no contact holds it, the flight's frame does (canvas_scroll.h's
// THE CAMERA IN FLIGHT, 3), and it is the stock road's only once the flight
// lets it go.
// (3) THE DAMAGE THAT INVITES THE NEXT FRAME: while the fling lives or a
// spring recedes the scrolling lanes' rect is declared each tick (the
// viewport step's own rect, Viewport::invalidate_waveform_area), so the
// vsync gate invites one frame a beat and the pre-paint hook steps it; a
// stretch held still under a contact declares nothing, and nothing is
// damaged at rest.
void GuiInputHandler::tick_canvas_scroll() {
    GuiCanvasScroll& cs = app.canvas_scroll;
    if (!cs.live()) return;
    if (canvas_scroll_veiled(app, audio, keyboard_modal_editor_active())) {
        end_canvas_fling(cs, playback);
        cs.at_start.finish();
        cs.at_end.finish();
        viewport.invalidate_waveform_area();
        return;
    }
    if (!cs.fling.live &&
        (!gui.touch_contact_active() || any_pointer_gesture_active(app))) {
        const int64_t now = scroll_now_ns();
        if (!cs.start_fed_by_flight) cs.at_start.release(now);
        if (!cs.end_fed_by_flight)   cs.at_end.release(now);
    }
    if (cs.fling.live ||
        cs.at_start.state == GuiEdgeStretch::State::Recede ||
        cs.at_end.state == GuiEdgeStretch::State::Recede)
        viewport.invalidate_waveform_area();
}

// THE FRAME'S HALF (the pre-paint hook, ahead of the scanner's
// advance): the fling and the two springs stepped to `frame_ns`,
// the time of the vsync whose frame is about to paint (0 where the paint is
// no due vsync's: then now), and THE FRAME'S STRETCH AND GIVE written for
// the GL canvas (GuiCanvasDrawList::stretch: the pan-fed edges' vector, the
// zoom-fed edges' give and its pivot, canvas_scroll.h's THE WALLS) — both 0
// on every frame with nothing live, which is the whole of a still canvas's
// cost here.
// THE FLING'S STEP, RecyclerView's ViewFlinger.run in the canvas's terms:
//   * ANOTHER CAMERA MOVE ENDS IT: the camera its last frame settled no
//     longer stands, so it ends without placing anything;
//   * the curve's travel since the last frame; A FLING LEAVING A STRETCH
//     takes it down first (gui_fling_destretch on the edge the travel runs
//     away from), and what is left scrolls: the held frame placed at its
//     column plus that travel, through the pan's own placement at the
//     standing level, the lattice kept (Viewport::apply_strip_drag_zoom,
//     never final) — or, for the barrel zoom's fling, zooms: the travel so
//     far turned into the level off the lift's, the held frame placed at
//     its held column (the step's own block below);
//   * A WALL THAT REFUSED THE PLACEMENT ABSORBS THE FLING AND ENDS IT
//     (absorbGlows: the edge takes the curve's speed at this frame's time,
//     where it is at rest; the scroller is stopped where the list can scroll
//     no further), and for the zoom a limit that refused the level;
//   * else the camera is recorded, and the fling ends at its duration.
// THEN AN EDGE WHOSE WALL THE CAMERA HAS LEFT IS FINISHED (canvas_scroll.h's
// THE WALLS; the walls start_edge_at_wall / end_edge_at_wall, the catch's
// own),
// whatever moved the camera since the last frame — a key's zoom, fit or
// framing over a stretch going back, a held edge under a contact whose camera
// another writer moved — and the lanes' damage declared, so THIS frame is
// drawn plain (the hook runs before the damage list is read). The fling's
// own travel never leaves a wall with its edge showing: it takes the stretch
// down first and finishes the edge it empties (gui_fling_destretch). AN EDGE
// A KEY'S CAMERA IN FLIGHT FEEDS IS PASSED BY: the flight's frame, stepped
// ahead of this one, has just held it to this frame's excess, at its wall
// (canvas_scroll.h's THE CAMERA IN FLIGHT, 3); a flight and a fling never
// stand together.
// THEN THE SPRINGS (EdgeEffect.draw's step), after the fling as the
// framework draws after it scrolls: an edge absorbed this frame starts from
// this frame's time and shows nothing until the next.
void GuiInputHandler::step_canvas_scroll(int64_t frame_ns) {
    GuiCanvasScroll& cs = app.canvas_scroll;
    GuiCanvasDrawList::Stretch& shown = gui_canvas_frame().stretch;
    if (!cs.live()) {
        shown.vector = 0.0f;
        shown.give   = 0.0f;
        return;
    }
    const GuiRect rect = canvas_scroll_rect(app);
    const double  size = static_cast<double>(rect.w);
    if (!(size > 0.0) ||
        canvas_scroll_veiled(app, audio, keyboard_modal_editor_active())) {
        end_canvas_fling(cs, playback);
        cs.at_start.finish();
        cs.at_end.finish();
        shown.vector = 0.0f;
        shown.give   = 0.0f;
        return;
    }
    const int64_t now = frame_ns != 0 ? frame_ns : scroll_now_ns();
    if (cs.fling.live) {
        GuiCanvasScroll::Fling& f = cs.fling;
        if (!fling_camera_stands(f, app)) {
            end_canvas_fling(cs, playback);
        } else {
            const double t = static_cast<double>(now - f.start_ns) / 1e9;
            const double position = f.curve.position_at(t);
            double travel = position - f.last_position;
            f.last_position = position;
            // Leftward travel runs away from the start edge's wall,
            // rightward from the end edge's.
            if (travel < 0.0)
                travel = -gui_fling_destretch(cs.at_start, -travel, size);
            else if (travel > 0.0)
                travel = gui_fling_destretch(cs.at_end, travel, size);
            bool walled = false;
            if (travel != 0.0 && f.zoom) {
                // THE BARREL ZOOM'S STEP (architect 2026-12-01): the travel
                // scrolled so far, counted from the lift, turned into the
                // level by the drag's own rule off the lift's level
                // (nav_drag_zoom_level, absolute so nothing accumulates),
                // and placed as a zoom frame places: the held frame at the
                // held column, Exact where the level moves, the walls'
                // refusal re-seating the column (the drag's re-seat (A)).
                f.zoom_travel += travel;
                const NavZoomStep step =
                    nav_drag_zoom_level(f.zoom_level0, f.zoom_travel);
                const ViewportLattice lattice =
                    (step.level != app.zoom_level) ? ViewportLattice::Exact
                                                   : ViewportLattice::Keep;
                viewport.apply_strip_drag_zoom(step.level, f.anchor_sample,
                                               f.anchor_col, /*final=*/false,
                                               lattice);
                reseat_zoom_pivot_after_placement(f.anchor_sample,
                                                  f.anchor_col);
                // THE RETAINED SEAT FOLLOWS (TouchNavZoomState's retained
                // anchor): its stem stands over the fling at the frame it
                // turns about, and the camera it compares at the next
                // barrel landing is the one this frame settled. A seat the
                // platform released meanwhile (the barrel let go in the
                // pen's hover) is gone with its stem, and the fling turns on
                // about its own copy.
                TouchNavZoomState& z = app.touch_nav_zoom;
                if (z.seated && z.one_finger && z.retained) {
                    z.anchor_sample = f.anchor_sample;
                    z.anchor_col    = f.anchor_col;
                    z.zoom_vp       = app.viewport_start_sample;
                    z.zoom_origin   = app.viewport_lattice_origin;
                    z.zoom_level    = app.zoom_level;
                }
                // A LIMIT THAT REFUSED THE TRAVEL ABSORBS THE FLING AND ENDS
                // IT, the pan's wall in the zoom's form: the edge the same
                // pen direction feeds, its wall the zoom's limit.
                if (step.over_px != 0.0) {
                    const bool start = step.over_px > 0.0;
                    GuiEdgeStretch& edge = start ? cs.at_start : cs.at_end;
                    if (edge.finished()) {
                        seat_edge_feed(cs, start, /*by_zoom=*/true,
                                       zoom_anchor_pivot(app, audio,
                                                         f.anchor_sample));
                        edge.absorb(std::fabs(f.curve.velocity_at(t)), now);
                    }
                    walled = true;
                }
            } else if (travel != 0.0) {
                f.anchor_col += travel;
                viewport.apply_strip_drag_zoom(app.zoom_level, f.anchor_sample,
                                               f.anchor_col, /*final=*/false,
                                               ViewportLattice::Keep);
                const double over = wall_overshoot_px(
                    app, audio, f.anchor_sample, f.anchor_col);
                if (over != 0.0) {
                    GuiEdgeStretch& edge =
                        over > 0.0 ? cs.at_start : cs.at_end;
                    if (edge.finished()) {
                        seat_edge_feed(cs, over > 0.0, /*by_zoom=*/false);
                        edge.absorb(std::fabs(f.curve.velocity_at(t)), now);
                    }
                    walled = true;
                }
            }
            if (walled || t >= f.curve.duration_s)
                end_canvas_fling(cs, playback);
            else
                record_fling_camera(f, app);
        }
    }
    if (!cs.at_start.finished() && !cs.start_fed_by_flight &&
        !start_edge_at_wall(cs, app, audio)) {
        cs.at_start.finish();
        viewport.invalidate_waveform_area();
    }
    if (!cs.at_end.finished() && !cs.end_fed_by_flight &&
        !end_edge_at_wall(cs, app, audio)) {
        cs.at_end.finish();
        viewport.invalidate_waveform_area();
    }
    // THE GIVE'S PIVOT FOLLOWS THE BARREL'S ANCHOR while the drag that seated
    // it still feeds its edge (GuiCanvasScroll::start_pivot_follows): the
    // stem's place as this frame paints it; a seat the platform released
    // meanwhile leaves the pivot where it last stood. A moved pivot is a
    // changed picture and owes the rows' damage.
    const TouchNavZoomState& z = app.touch_nav_zoom;
    if ((cs.start_pivot_follows || cs.end_pivot_follows) && z.seated &&
        z.one_finger) {
        const double x = zoom_anchor_pivot(app, audio, z.anchor_sample);
        double* const pivots[2] = {
            cs.start_pivot_follows && !cs.at_start.finished() ? &cs.start_pivot
                                                              : nullptr,
            cs.end_pivot_follows && !cs.at_end.finished() ? &cs.end_pivot
                                                          : nullptr};
        for (double* p : pivots) {
            if (p == nullptr || *p == x) continue;
            *p = x;
            viewport.invalidate_waveform_area();
        }
    }
    cs.at_start.step(now, size);
    cs.at_end.step(now, size);
    shown.rect   = rect;
    shown.vector = static_cast<float>(cs.stretch_vector());
    write_frame_give(shown, cs, app);
}

// =========================================================================
// THE CAMERA IN FLIGHT, THE BODIES (the rule and its proof at canvas_scroll.h's
// THE CAMERA IN FLIGHT; the spring spring_physics.h's). Every body here runs
// on the loop thread.

GuiCameraPose camera_pose(const AppState& app) {
    return GuiCameraPose{app.zoom_level, app.viewport_start_sample,
                         app.viewport_lattice_origin};
}

// THE SEAT (the rule's 1): a camera a chokepoint already settled written into
// the live fields, with the chokepoint's memory beside them, so the next
// compare measures from it (AppState::camera_posture_identity, whose one
// other writer this is), and the total of the domain the pose stands in
// (AppState::camera_domain_total, whose one writer this is).
void seat_camera_pose(AppState& app, const GuiCameraPose& p,
                      int64_t domain_total) {
    app.zoom_level              = p.zoom_level;
    app.viewport_start_sample   = p.start;
    app.viewport_lattice_origin = p.origin;
    app.camera_domain_total     = domain_total;
    app.camera_posture_identity = AppState::CameraPostureIdentity{
        p.start, p.zoom_level, app.active_tab_view, app.active_audio_view,
        p.origin};
}

namespace {

// WHAT THE CAMERA TRAVELS OVER (GuiCameraPicture): the tab, the audio view,
// the history view's bit, the live domain's total and, in target view, the
// time map's hash — the very map the plate is drawn through
// (target_view_warp_frame_map_cached, the plate's input).
GuiCameraPicture camera_picture(const AppState& app, const GuiAudio& audio) {
    GuiCameraPicture p;
    p.tab_view     = app.active_tab_view;
    p.audio_view   = app.active_audio_view;
    p.history      = app.history_mode.active;
    if (audio.total_frames() <= 0) return p;
    p.total = live_total_frames(app, audio);
    if (app.active_audio_view == 'T')
        p.map_hash = target_view_warp_frame_map_cached(
                         app, audio.sample_rate(),
                         static_cast<long>(audio.total_frames()))
                         .hash;
    return p;
}

// THE PAINTED STEP AT A LEVEL (painter_samples_per_pixel's arithmetic at a
// level other than the live one): the sixteenth-frame grid of the level's
// samples per pixel.
double camera_q_at(const GuiAudio& audio, double level) {
    return painter_quantized_spp(
        samples_per_pixel_at(level, audio.working_column()));
}

// THE PATH'S PIVOT (the rule's 2; THE ONE SITE of the held pivot): for a
// flight between two cameras that paint at two steps (`zooms`), the fixed
// point's column c = (start1 − start0) / (q0 − q1), in px from the scrolling
// rows' left edge (canvas_scroll_rect, the waveform's own columns), and `p`,
// c held to the rows' span [0, w]. Where c stands off that span (`held`),
// the zoom runs about p and `rest`, R = (start1 − start0) − p·(q0 − q1), is
// the travel left to run straight in s. q0 is the painted step of THE LEVEL
// `from` SHOWS, `from_level` (GuiCameraFlight::from_level, the camera
// shown's own level at the flight's start: a retarget's `from` standing past
// a limit shows the limit's). IT IS TAKEN AS GIVEN AND CLAMPED HERE AGAINST
// NO SONG: it is a level of the domain that camera stood in — the map as
// painted's, where the act's map moves —, and the live song's limits, which
// the act may have just moved, say nothing of it; q1 is the landing's, the
// live song's own. The path (camera_at_share), the give's pivot past a limit
// (flight_give_pivot) and the at-rest test (camera_min_visible_change) all
// read it, so the point the picture zooms about and the point a limit's give
// scales about are one by construction, and the path's starting step is one
// number on every frame. Not `zooms`: one level, or one step — a straight
// scroll, no pivot.
struct CameraFlightPivot {
    bool   zooms = false;
    bool   held  = false;
    double q0    = 0.0;
    double q1    = 0.0;
    double c     = 0.0;
    double p     = 0.0;
    double rest  = 0.0;
};
CameraFlightPivot camera_flight_pivot(const AppState& app,
                                      const GuiAudio& audio,
                                      const GuiCameraPose& from,
                                      double from_level,
                                      const GuiCameraPose& to) {
    CameraFlightPivot v;
    v.q0 = camera_q_at(audio, from_level);
    v.q1 = camera_q_at(audio, to.zoom_level);
    if (from_level == to.zoom_level || v.q0 == v.q1) return v;
    v.zooms = true;
    const double travel =
        static_cast<double>(to.start) - static_cast<double>(from.start);
    const double w = static_cast<double>(canvas_scroll_rect(app).w);
    v.c = travel / (v.q0 - v.q1);
    v.held = v.c < 0.0 || v.c > w;
    v.p = std::clamp(v.c, 0.0, w);
    if (v.held) v.rest = travel - v.p * (v.q0 - v.q1);
    return v;
}

// THE PATH AT A SHARE (the rule's 2 and 3): the level linear in s (`asked`,
// the unclamped camera's), held inside the zoom's two limits
// (clamp_zoom_level) for the level shown — THE LIMITS OF THIS FRAME'S OWN
// SONG, the domain the caller seated ahead of the call
// (AppState::camera_domain_total: the shown map's at this share where the
// flight carries the map's blend, place_camera_frame) —, and the start
// straight in s at one
// level; else tied to the painted step q of the level shown — where the fixed
// point stands on the rows, the whole travel, so it keeps its place; where it
// stands off them, the zoom about the held pivot p and the rest R straight in
// s (camera_flight_pivot), so past a zoom limit q stands and R·s goes on as a
// straight scroll's start does. The start is the unclamped camera's: the
// walls are the chokepoint's.
struct CameraAtShare {
    double asked = 0.0;
    double level = 0.0;
    double start = 0.0;
};

// THE SPRING'S OWN LANDING AND THE LEGS' OFFSET (canvas_scroll.h's THE PACED
// SHARE, THE LONG WAY IN; GuiCameraFlight's THE LEG): the landing the
// spring's path runs to — `to`, less the frames a held key's run has added
// to it since the spring started — and the part of those frames the camera
// shown has been brought, at the leg's share while one rides and whole once
// it has arrived. A flight with no leg (`legged` false: every tap's, every
// paced one) answers `to` and nothing, and its path is the spring's alone.
GuiCameraPose flight_spring_landing(const GuiCameraFlight& f) {
    GuiCameraPose to = f.to;
    if (f.legged) to.start -= f.carried;
    return to;
}
double flight_leg_offset(const GuiCameraFlight& f, double carried_from,
                         bool leg_live) {
    const double carried = static_cast<double>(f.carried);
    if (!f.legged) return 0.0;
    if (!leg_live) return carried;
    return carried_from + (carried - carried_from) * f.leg.value;
}

// A LEG THAT CARRIED THE BLEND LANDS WITH IT (GuiCameraFlight's THE LEG;
// canvas_scroll.h's THE PACED SHARE, THE LONG WAY IN): the offset the run's
// steps added to the flight's landing stands whole from here, as the map
// does. The leg's carrier is left as it stands, for an act's put-back.
// Nothing where no blend rides the leg. ITS CALLERS: the blend's one
// landing (land_map_blend) and the flight's step, behind that landing.
void land_flight_blend_leg(GuiCameraFlight& f) {
    if (!f.blend_on_leg) return;
    f.blend_on_leg = false;
    f.leg_live     = false;
    f.carried_from = static_cast<double>(f.carried);
}

// THE FLIGHT'S LEG PUT BY (GuiCameraFlight's THE LEG): with the flight's
// every end, and at a start or a retarget on the spring (fly_camera), whose
// path is the spring's alone again.
void clear_flight_leg(GuiCameraFlight& f) {
    f.legged       = false;
    f.leg_live     = false;
    f.blend_on_leg = false;
    f.carried      = 0;
    f.carried_from = 0.0;
}

CameraAtShare camera_at_share(const AppState& app, const GuiAudio& audio,
                              const GuiCameraFlight& f, double s) {
    // THE SPRING'S PATH RUNS TO ITS OWN LANDING (flight_spring_landing: `to`
    // itself where no leg stands), and the legs' offset is added to the
    // start it gives, below.
    const GuiCameraPose to = flight_spring_landing(f);
    const double start0 = static_cast<double>(f.from.start);
    const double start1 = static_cast<double>(to.start);
    CameraAtShare c;
    c.asked =
        f.from.zoom_level + (to.zoom_level - f.from.zoom_level) * s;
    c.level = clamp_zoom_level(app, audio, c.asked);
    const CameraFlightPivot v =
        camera_flight_pivot(app, audio, f.from, f.from_level, to);
    if (!v.zooms) {
        c.start = start0 + (start1 - start0) * s;
    } else if (!v.held) {
        const double q = camera_q_at(audio, c.level);
        c.start = start0 + (start1 - start0) * (v.q0 - q) / (v.q0 - v.q1);
    } else {
        const double q = camera_q_at(audio, c.level);
        c.start = start0 + v.p * (v.q0 - q) + v.rest * s;
    }
    if (f.legged)
        c.start += flight_leg_offset(f, f.carried_from, f.leg_live);
    return c;
}

// THE AT-REST TEST'S MINIMUM VISIBLE CHANGE, in units of s (the rule's 4): a
// quarter of a device px (the scrim's and Magnify's quarter, the plate's
// subcell) over the picture's travel for a unit of s near the landing — a
// scroll's |start1 − start0| / q1 px; a zoom's, the screen point x moving at
// |x − p| · ln 2 · |level1 − level0| px (q runs as 2^level, p the path's pivot,
// camera_flight_pivot), greatest at the screen edge farther from p, plus,
// where the pivot is held, the rest's straight |R| / q1 px. 0 where nothing
// travels on screen. `from_level` is the level `from` shows, the pivot's
// (camera_flight_pivot): a level of that camera's own domain, so a song the
// act shortened under the whole-song zoom — both starts 0, the old fit's
// level against the new — reads as the zoom it is.
double camera_min_visible_change(const AppState& app, const GuiAudio& audio,
                                 const GuiCameraPose& from, double from_level,
                                 const GuiCameraPose& to) {
    const int w = canvas_scroll_rect(app).w;
    if (w <= 0) return 0.0;
    const CameraFlightPivot v =
        camera_flight_pivot(app, audio, from, from_level, to);
    const double q0 = v.q0;
    const double q1 = v.q1;
    if (!(q0 > 0.0) || !(q1 > 0.0)) return 0.0;
    const double travel =
        static_cast<double>(to.start) - static_cast<double>(from.start);
    double px = 0.0;
    if (!v.zooms) {
        px = std::fabs(travel) / q1;
    } else if (!v.held) {
        const double c = v.c;
        px = std::log(2.0) * std::fabs(to.zoom_level - from.zoom_level) *
             std::max(std::fabs(c), std::fabs(static_cast<double>(w) - c));
    } else {
        const double p = v.p;
        px = std::fabs(v.rest) / q1 +
             std::log(2.0) * std::fabs(to.zoom_level - from.zoom_level) *
                 std::max(std::fabs(p), std::fabs(static_cast<double>(w) - p));
    }
    if (!(px > 0.0)) return 0.0;
    return 0.25 / px;
}

// THE DISPLAYED VIEWPORT MIRROR THE SEAT MADE COLD, BACK: only where the act
// left it as the seat did (an S/T flip or a load in place resets the mirror
// itself, reset_displayed_target_basis's road, and keeps its reset).
void restore_displayed_mirror(AppState& app, const GuiCameraAct& a) {
    if (app.displayed_area_w != 0 ||
        app.displayed_vp_start != a.displayed_vp_start ||
        app.displayed_vp_end != a.displayed_vp_end ||
        app.displayed_lattice_origin != a.displayed_origin)
        return;
    app.displayed_area_w = a.displayed_area_w;
}

int64_t camera_now_ns(int64_t frame_ns) {
    return frame_ns != 0 ? frame_ns : scroll_now_ns();
}

// ONE FRAME OF A PACED SHARE (canvas_scroll.h's THE PACED SHARE): the share
// in the spring that carries it — the blend's own, or the flight's where a
// camera rides — advanced by its pace (its `velocity`, share a second) times
// the frame time since its clock, held at 1, the clock moved to this frame.
// No SpringForce runs. Returns whether it ARRIVED (the share at 1), where
// its caller lands it. ITS TWO CALLERS: step_map_blend and
// step_camera_flight.
bool step_paced_share(GuiSpring& share, int64_t now_ns) {
    const int64_t delta_ns = std::max<int64_t>(0, now_ns - share.last_frame_ns);
    share.last_frame_ns = std::max(share.last_frame_ns, now_ns);
    share.stepped       = true;
    share.value = std::min(
        1.0, share.value +
                 share.velocity * static_cast<double>(delta_ns) / 1e9);
    return !(share.value < 1.0);
}

} // namespace

// ONE FRAME OF A PACED PLACE (the declaration, canvas_scroll.h):
// step_paced_share's arithmetic for a value that runs either way to its
// spring's final position — a flag's Move's place — held at that position,
// never passing it. A pace of nothing has nowhere to go and has arrived.
bool step_paced_place(GuiSpring& place, int64_t now_ns) {
    const int64_t delta_ns = std::max<int64_t>(0, now_ns - place.last_frame_ns);
    place.last_frame_ns = std::max(place.last_frame_ns, now_ns);
    place.stepped       = true;
    const double to = place.final_position;
    const double at =
        place.value + place.velocity * static_cast<double>(delta_ns) / 1e9;
    if (place.velocity > 0.0)      place.value = std::min(to, at);
    else if (place.velocity < 0.0) place.value = std::max(to, at);
    else                           place.value = to;
    return place.value == to;
}

// WHETHER THIS ACT'S MOTIONS ARE PACED, AND ITS LEG (the declarations,
// canvas_scroll.h; the rule at THE PACED SHARE).
bool act_is_paced_run_step(const AppState& app) {
    return app.camera_flight.run_step && key_repeat_period_s() > 0.0;
}

GuiRunLeg act_run_leg(AppState& app, double own_left,
                      const GuiSpringClock& own_clock) {
    GuiCameraFlight& f = app.camera_flight;
    if (f.run_leg_set) return f.run_leg;
    const GuiMapBlend& b = app.map_blend;
    // THE RIDE THE LEG CONTINUES: the asker's own, the flight's where its
    // share is the run's (its spring stands untouched through an act's
    // entry), and the blend the entry landed (its seat). The time left is
    // the longest of them, and the clock the first that has one: rides of
    // one run were stepped by the same frames, so they agree. A SPRING'S
    // MOTION IN THE AIR (a blend's seat that was no ride, a flight on its
    // spring) lends its clock and no time: the step takes its rest in the
    // one period.
    double left = std::max(0.0, own_left);
    GuiSpringClock clock = own_clock;
    if (f.live && f.paced && f.spring.velocity > 0.0) {
        left = std::max(left, std::max(0.0, 1.0 - f.spring.value) /
                                  f.spring.velocity);
        if (clock.last_frame_ns == 0) clock = f.spring.clock();
    }
    if (f.live && f.leg_live && f.leg.velocity > 0.0) {
        // The leg on a spring's flight (GuiCameraFlight's THE LEG), where
        // it carries the camera alone; one that carried a blend was landed
        // with it at the entry, and the blend's seat, next, holds its ride.
        left = std::max(left,
                        std::max(0.0, 1.0 - f.leg.value) / f.leg.velocity);
        if (clock.last_frame_ns == 0) clock = f.leg.clock();
    }
    if (b.seated) {
        if (b.seated_paced) left = std::max(left, b.seated_left);
        if (clock.last_frame_ns == 0) clock = b.seated_clock;
    }
    if (f.live && clock.last_frame_ns == 0) clock = f.spring.clock();
    const int64_t now_ns = scroll_now_ns();
    GuiRunLeg leg;
    leg.clock = GuiSpringClock{
        clock.last_frame_ns != 0 ? clock.last_frame_ns : now_ns, true};
    leg.time = std::max(left, static_cast<double>(
                                  now_ns - leg.clock.last_frame_ns) /
                                  1e9) +
               key_repeat_period_s();
    f.run_leg     = leg;
    f.run_leg_set = true;
    return leg;
}

namespace {

// ONE EDGE HELD TO THE FLIGHT'S EXCESS (the rule's 3): `excess_px` the
// unclamped camera's distance past this edge's wall on this frame, in px of
// the picture as painted, `by_zoom` whether a zoom limit gave it (the edge's
// wall then the limit, as for the barrel's zoom). An excess makes the edge
// the flight's — a stretch the hand's road left showing at that wall taken
// as it stands, EdgeEffect's catch — and the distance is moved to the excess
// over the lanes' width through the edge's own pull (pull_by: a negative
// delta takes it back, and one that reaches 0 leaves the edge at rest), so
// the flight lets go of the edge the excess leaves at nothing. Nothing where
// the edge is not the flight's and the excess is nothing. A ZOOM'S EXCESS
// SEATS THE GIVE'S PIVOT, `flight_pivot` (flight_give_pivot), where the edge
// leaves rest or turns from a wall's stretch to a limit's give, and holds it
// (canvas_scroll.h's THE WALLS); an edge already giving keeps its own (a
// give the hand's road left showing, or one the flight before a retarget
// fed).
void feed_flight_edge(GuiEdgeStretch& edge, bool& fed_by_zoom,
                      bool& fed_by_flight, double& pivot, bool& pivot_follows,
                      double excess_px, bool by_zoom, double flight_pivot,
                      double size_px) {
    if (!fed_by_flight) {
        if (!(excess_px > 0.0)) return;
        fed_by_flight = true;
    }
    if (by_zoom && (edge.finished() || !fed_by_zoom)) {
        pivot         = flight_pivot;
        pivot_follows = false;
    }
    fed_by_zoom = by_zoom;
    (void)edge.pull_by(std::max(0.0, excess_px) / size_px - edge.distance);
    if (edge.finished()) fed_by_flight = false;
}

// THE GIVE'S PIVOT FOR A KEY'S FLIGHT PAST A ZOOM LIMIT (canvas_scroll.h's
// THE WALLS; THE CAMERA IN FLIGHT, 2 and 3): THE PATH'S OWN PIVOT, p of
// camera_flight_pivot — the fixed point held to the scrolling rows' span
// [0, w] (a pivot far off the screen would throw the picture sideways by a
// share of that distance; the planner's pick, 2026-12-03) — so the give
// scales about the very point the picture was zooming about. A flight whose
// two cameras paint at one step has no pivot; its give, reachable only where
// a retarget's path still stands past a limit, scales about the rows' middle.
double flight_give_pivot(const AppState& app, const GuiAudio& audio,
                         const GuiCameraFlight& f, double w) {
    const CameraFlightPivot v = camera_flight_pivot(
        app, audio, f.from, f.from_level, flight_spring_landing(f));
    if (!v.zooms) return w / 2.0;
    return v.p;
}

// THE FRAME'S EXCESS FED TO THE EDGES (the rule's 3), after the frame's
// placement: the zoom's — the asked level past the limit the chokepoint held
// it to, at the barrel's rate (nav_zoom_px_per_level, NavZoomStep::over_px's
// rate), the start's edge past the deepest zoom-in, the end's past the whole
// song — and the walls' — the path's start past the wall the settled camera
// stands on, over the painted step (with the whole song in view the camera
// stands on both, and the side the start ran out tells the wall) —, each edge
// taking the larger of what falls on it; a zoom's excess gives about the
// path's pivot (flight_give_pivot).
void feed_flight_edges(AppState& app, const GuiAudio& audio,
                       const CameraAtShare& c) {
    GuiCanvasScroll& cs = app.canvas_scroll;
    const double size = static_cast<double>(canvas_scroll_rect(app).w);
    if (!(size > 0.0)) return;
    const double over_levels = c.asked - c.level;
    const double zoom_px = std::fabs(over_levels) * nav_zoom_px_per_level();
    const double zoom_start = over_levels < 0.0 ? zoom_px : 0.0;
    const double zoom_end   = over_levels > 0.0 ? zoom_px : 0.0;
    double wall_start = 0.0;
    double wall_end   = 0.0;
    const double q = painter_samples_per_pixel(app, audio, waveform_area(app));
    if (q > 0.0) {
        const double settled = static_cast<double>(app.viewport_start_sample);
        if (c.start < settled && camera_at_start(app))
            wall_start = (settled - c.start) / q;
        else if (c.start > settled && camera_at_end(app, audio))
            wall_end = (c.start - settled) / q;
    }
    const double pivot =
        flight_give_pivot(app, audio, app.camera_flight, size);
    feed_flight_edge(cs.at_start, cs.start_fed_by_zoom, cs.start_fed_by_flight,
                     cs.start_pivot, cs.start_pivot_follows,
                     std::max(wall_start, zoom_start), zoom_start > wall_start,
                     pivot, size);
    feed_flight_edge(cs.at_end, cs.end_fed_by_zoom, cs.end_fed_by_flight,
                     cs.end_pivot, cs.end_pivot_follows,
                     std::max(wall_end, zoom_end), zoom_end > wall_end, pivot,
                     size);
}

// THE FLIGHT LETS ITS EDGES GO (the rule's 5). `finish`: a landing, every
// edge it fed finished at once with it (the landing owes the lanes' frame,
// owe_camera_frame, so the next frame is drawn plain); else the edge is
// handed to the hand's road as it stands — the catch, a writer overtaking
// the flight —, its mark lowered and the edge left in its pull, a stretch
// held as a contact holds one.
void let_go_flight_edges(GuiCanvasScroll& cs, bool finish) {
    if (finish && cs.start_fed_by_flight) cs.at_start.finish();
    if (finish && cs.end_fed_by_flight)   cs.at_end.finish();
    cs.start_fed_by_flight = false;
    cs.end_fed_by_flight   = false;
}

// THE CAMERA SHOWN AS A CAMERA OF THE LIVE SONG (canvas_scroll.h's THE CAMERA
// RIDES THE BLEND, WHAT ENDS IT): a blend landed alone under the flight that
// carried it leaves the camera shown standing in the shown map's domain, and
// the map's landing moved the song under it. `shown` ITSELF where it is a
// legal camera of the live domain as it stands — its level inside the live
// zoom's two limits and its start inside the live walls, on whatever
// lattice it rests —; else THE CHOKEPOINT'S OWN ANSWER FOR IT THERE: the
// level held to the limit it passed and the start rested at that level
// under the exact lattice (clamp_zoom_level,
// resting_viewport_start_at_level), which stands it on the wall it passed.
// Asked with the live domain in the fields (AppState::camera_domain_total
// 0), as an act's end and a landed blend leave them.
GuiCameraPose camera_in_live_domain(const AppState& app, const GuiAudio& audio,
                                    const GuiCameraPose& shown) {
    const double level = clamp_zoom_level(app, audio, shown.zoom_level);
    if (level == shown.zoom_level && shown.start >= 0 &&
        shown.start <= max_viewport_start_grid_at_level(app, audio, level))
        return shown;
    const ViewportRest rest = resting_viewport_start_at_level(
        app, audio, level, shown.start, ViewportLattice::Exact);
    return GuiCameraPose{level, rest.start, rest.lattice_origin};
}

// THE BLEND'S LINE JUDGED (GuiMapBlend::line; canvas_scroll.h's THE MAP'S
// BLEND, THE PICTURE): on the live map with no blend standing (the one
// predicate, playhead_rests_on_flag, through playhead_flags), the first flag
// in the lane's order the playhead rests on, its authored frame, and the
// cursor it was judged at. ITS TWO CALLERS: the start (start_map_blend) and
// the put-back of a flown blend at an act's end (end_camera_act), whose act
// may have moved the playhead or switched the lane's column while it left
// the blend untouched.
void judge_map_blend_line(AppState& app,
                          const std::vector<WarpFrameMapSegment>& live_map) {
    GuiMapBlend& b = app.map_blend;
    std::vector<int> under;
    playhead_flags(app, &live_map, under);
    b.line       = !under.empty();
    b.line_frame = 0;
    if (b.line) {
        const int i = under.front();
        b.line_frame =
            app.history_mode.active
                ? app.history_mode.flags[static_cast<std::size_t>(i)].time_frame
                : active_marker_time_frame(app, i);
    }
    b.cursor = app.playhead_cursor_sample;
}

} // namespace

// THE LANDING SEATED FOR A DECISION (the rule's 1, (a) and (b)): with a
// flight standing, the landing and its memory into the live fields, and the
// displayed viewport mirror made cold (item_viewport_basis then reads the live fields); for an act
// (`owe`), the plate's rebuild owed, so a flush before a plate-basis read
// publishes the landing's plate. Kept: the camera shown, its domain's total
// and the mirror.
GuiCameraAct GuiInputHandler::seat_camera_landing(bool owe) {
    GuiCameraFlight& f = app.camera_flight;
    GuiCameraAct a;
    a.shown              = camera_pose(app);
    a.shown_total        = app.camera_domain_total;
    a.displayed_vp_start = app.displayed_vp_start;
    a.displayed_vp_end   = app.displayed_vp_end;
    a.displayed_area_w   = app.displayed_area_w;
    a.displayed_origin   = app.displayed_lattice_origin;
    a.flying             = f.live;
    a.paced              = f.live && f.paced;
    a.leg_live           = f.live && f.leg_live;
    a.blend_on_leg       = f.live && f.blend_on_leg;
    a.carried_from       = f.carried_from;
    if (f.live) {
        seat_camera_pose(app, f.to);
        app.displayed_area_w = 0;
        if (owe) viewport.owe_camera_frame();
    }
    a.before = camera_pose(app);
    return a;
}

GuiCameraAct GuiInputHandler::begin_camera_act() {
    GuiCameraFlight& f = app.camera_flight;
    f.animated_write = false;
    f.at_once_write  = false;
    f.found_write    = false;
    // THE RUN'S BIT AND THE ACT'S LEG, lowered with the marks: the commands'
    // door raises the bit after this entry where the act is a step of a
    // held key's run (on_ui_command), and the act's first paced motion
    // seats the leg (act_run_leg).
    f.run_step       = false;
    f.run_leg_set    = false;
    GuiCameraAct a = seat_camera_landing(/*owe=*/true);
    a.picture = camera_picture(app, audio);
    f.in_act  = true;
    // THE ENTRY THE KEEP-VISIBLE'S TEST READS (GuiCameraFlight::entry): the
    // brain's camera, seated above, and the cursor, before any write of the
    // act.
    f.entry        = a.before;
    f.entry_cursor = app.playhead_cursor_sample;
    // THE MAP'S BLEND SEATED FOR THE ACT (canvas_scroll.h's THE MAP'S BLEND,
    // WHAT LANDS IT AT ONCE): landed, so the act decides on the live map,
    // the map as shown and its velocity kept for the act's end.
    seat_map_blend();
    // THE ACT'S NAME FOR THE FLAGS' RECORDS (THE LADDER, canvas_scroll.h):
    // every record and ask made until the act's end carries it.
    FlagWidthMotions& m = app.flag_widths;
    m.act = ++m.acts;
    return a;
}

// THE ACT'S END (the rule's WHICH MOVES and 5; THE LADDER's THE CAMERA RIDES
// THE BLEND). IN ITS ORDER: a flown blend the act left untouched is PUT BACK
// with its flight; else the map's blend is settled (settle_map_blend) and
// the camera answers on its verdict — WHERE THE BLEND STARTED AND A CAMERA
// IS TO RIDE IT, the flight begun or retargeted with the blend's share
// (fly_camera); else THE CAMERA'S OWN RULE: it FLIES where an animated
// writer moved it, no at-once one ran, the picture is the one it started on
// (or one under whose new map nothing travels), no page stands over the
// lanes and the system animates — AT THE RUN'S PACE, and whether or not the
// system animates, where the act is a step of a held key's run that did not
// find its subject off screen (`run_paces`; canvas_scroll.h's A RUN'S STEP
// PACES ITS CAMERA) —; a flight the act left unmoved GOES ON from
// the camera shown; else the act's camera stands at once and a flight
// standing has LANDED (the entry's seat). AND UNDER A HELD KEY'S RUN, THE
// LONG WAY IN (canvas_scroll.h's THE PACED SHARE): a step that FOUND its
// subject off screen starts a tap's flight on the spring, the blend's share
// on the flight's leg where its map moves the picture; a step under a
// spring's flight in the air re-bases that flight's landing at the pace and
// never touches its spring (rebase_flight_leg), in the riding arm and in
// the arm for a camera moved by its marks alike. THE ACT'S FLAG MOTIONS RUN AS
// ASKED IN EVERY ARM (THE LADDER), a held Move riding the share of the
// flight this act started or retargeted.
void GuiInputHandler::end_camera_act(const GuiCameraAct& a) {
    GuiCameraFlight& f = app.camera_flight;
    GuiMapBlend&     b = app.map_blend;
    f.in_act = false;
    // THE RUN'S BIT, READ ONCE AND LOWERED (GuiCameraFlight::run_step): this
    // end's every arm reads the copies — whether the act is a run's step,
    // and whether such a step's motions are paced (the period known).
    const bool run_step   = f.run_step;
    const bool step_paces = act_is_paced_run_step(app);
    f.run_step = false;
    const uint64_t act = app.flag_widths.act;
    app.flag_widths.act = 0;
    const GuiCameraPose after = camera_pose(app);
    const bool moved = after != a.before;
    const GuiCameraPicture now = camera_picture(app, audio);
    // THE PUT-BACK (THE LADDER's THE CAMERA RIDES THE BLEND, AN ACT THAT
    // LEFT IT UNTOUCHED): the entry landed a blend its flight carried, and
    // the act moved no camera, changed no map and left every term of the
    // blend standing, so both go on AS THEY STOOD — the shown map back from
    // the seat, the camera shown and its domain's total back in the fields,
    // the flight's spring never touched — and nothing is re-based. THE LINE
    // ALONE IS JUDGED AGAIN (judge_map_blend_line, while no blend stands):
    // it is the playhead's and the lane's, and such an act may have moved
    // the one (a walk onto a flag whose centering the walls refuse) or
    // switched the other's column, so flag, stem and line stay one thing on
    // the flag the playhead rests on now.
    if (a.flying && !moved && b.seated_flown && now == a.picture &&
        b.to_hash == now.map_hash && !b.seated_painted.empty() &&
        map_blend_stands_over(a) && map_blend_may_run(b.seated_paced)) {
        judge_map_blend_line(
            app, target_view_warp_frame_map_cached(
                     app, audio.sample_rate(),
                     static_cast<long>(audio.total_frames()))
                     .warp_frame_map);
        b.live            = true;
        b.flown           = true;
        // A PACED SHARE GOES ON PACED (canvas_scroll.h's THE PACED SHARE):
        // the flight's spring, untouched, still holds its value, its pace
        // and its clock.
        b.paced           = b.seated_paced;
        // THE FLIGHT'S OWN BITS BACK AS THE ENTRY FOUND THEM
        // (GuiCameraAct): whether its spring carries the paced share, and
        // a leg on a spring's flight with the blend it carries — the leg's
        // carrier, like the spring, was never touched.
        f.paced           = a.paced;
        f.leg_live        = a.leg_live;
        f.blend_on_leg    = a.blend_on_leg;
        f.carried_from    = a.carried_from;
        b.shown           = std::move(b.seated_painted);
        b.shown_hash      = warp_frame_map_hash(b.shown);
        b.seated          = false;
        b.seated_flown    = false;
        b.seated_paced    = false;
        b.seated_left     = 0.0;
        b.seated_velocity = 0.0;
        b.seated_clock    = GuiSpringClock{};
        b.seated_painted.clear();
        f.carries_blend = true;
        seat_camera_pose(app, a.shown, a.shown_total);
        restore_displayed_mirror(app, a);
        viewport.owe_camera_frame();
        return;
    }
    // THE MAP'S BLEND AT THE ACT'S END (canvas_scroll.h's THE MAP'S BLEND,
    // WHERE IT STARTS), ahead of the camera's answer, which reads its
    // verdict.
    const GuiMapSettle st = settle_map_blend(a, act, run_step);
    const bool started = st.start == GuiMapBlendStart::Started;
    const bool by_marks = moved && f.animated_write && !f.at_once_write;
    // THE CAMERA RIDES THE BLEND (THE LADDER): where the blend that started
    // MOVES THE PICTURE'S MAP AT THIS END — the act changed the map, or the
    // map as painted is not the live one and no blend ran at the entry (the
    // value drag's lift: its motions wrote the store, and its hand let go
    // of the share ahead of the entry, lift_value_drag) —, a camera the act
    // moved BY ANY WRITER — an
    // animated one, the held column's at-once write, the kick's reclamp,
    // which carries no mark — and a flight standing at its entry; where a
    // blend its entry landed merely goes on, the camera this
    // act flies by its own two marks and a flight it left unmoved.
    const bool map_moves = st.changed || !b.carry.handed;
    const bool rides_blend =
        started && (map_moves ? moved || a.flying
                              : by_marks || (a.flying && !moved));
    // THE LONG WAY IN (canvas_scroll.h's THE PACED SHARE, THE LONG WAY IN,
    // the rule), where the act is a step of a held key's run whose own
    // paced blend has just started:
    //   * `long_way`: the step FOUND its subject off screen and centered it.
    //     Its camera is a tap's flight on the spring, the blend's share in
    //     the flight's leg (fly_camera's `leg_blend`) — or, with the
    //     system's animations off, no flight at all: the camera stands at
    //     once on its landing, a tap's answer there, and the blend paces on
    //     alone under it (`rides` is then let go);
    //   * `under_spring`: it found nothing, and a flight stands in the air
    //     ON ITS SPRING (the entry's `paced` false), at the level the step
    //     left: the landing is re-based at the pace and that spring is not
    //     touched (rebase_flight_leg).
    // Every other riding camera takes the one share, as written below.
    const bool run_blend = step_paces && started && st.changed && b.paced;
    const bool long_way  = run_blend && moved && f.found_write;
    const bool under_spring =
        run_blend && !long_way && a.flying && !a.paced &&
        after.zoom_level == a.before.zoom_level;
    const bool rides = rides_blend && !(long_way && !gui_animators_enabled());
    bool joined = false;
    if (rides && under_spring) {
        rebase_flight_leg(a, after, act, /*with_blend=*/true);
        joined = f.live;
    } else if (rides) {
        if (a.flying) restore_displayed_mirror(app, a);
        fly_camera(a.shown, after, a.flying, /*with_blend=*/true,
                   /*run_paces=*/false, /*leg_blend=*/long_way);
        joined = f.live;
        if (joined) f.act = act;
    }
    if (started && st.changed && act != 0) {
        // THE ACT'S MOVES UNDER ITS BLEND (render.h's A MOVE UNDER A MAP
        // CHANGE). A MOVE OF THE HOLD POSTURE RIDES THE FLIGHT'S SHARE WHERE
        // THE CAMERA RIDES THE BLEND (f.act above) and IS LET GO OF ITS HOLD
        // WHERE IT DOES NOT, running as asked from its place under the map
        // as painted. AND A MOVE ASKED FRESH OVER A MOVING PICTURE STARTS ON
        // THE SHARE'S CLOCK (GuiSpring::hand_over): the share stepped the
        // last frame and steps this one, so the flag's first frame steps
        // with it instead of standing a beat while the picture moves on.
        const GuiSpringClock clock =
            joined ? f.spring.clock() : b.spring.clock();
        for (FlagWidthMotions::Move& mv : app.flag_widths.moves) {
            if (mv.act != act) continue;
            if (!joined) mv.held = false;
            GuiSpring& sp = mv.spring;
            if (mv.held || clock.last_frame_ns == 0 || !sp.running ||
                sp.pending || sp.last_frame_ns != 0)
                continue;
            sp.hand_over(sp.final_position, sp.value, 0.0,
                         sp.value_threshold / kSpringValueThresholdMultiplier,
                         clock);
        }
    }
    // (A camera that was to ride and that nothing visible separates from its
    // landing stands at once, fly_camera's own answer, and the blend runs
    // alone.)
    if (rides) return;
    if (!a.flying && !moved) return;
    if (a.flying) restore_displayed_mirror(app, a);
    // THE PICTURE IS THE SAME (canvas_scroll.h's WHICH MOVES): the one the
    // act began on, or one whose map the act wrote and NOTHING TRAVELS under
    // (the start's own answer: every instant stands where it was painted).
    const bool same_picture =
        (now == a.picture || st.start == GuiMapBlendStart::NothingTravels) &&
        !app.loading && audio.total_frames() > 0 &&
        !canvas_scroll_veiled(app, audio, keyboard_modal_editor_active());
    const bool can_fly = same_picture && gui_animators_enabled();
    // A RUN'S STEP PACES ITS CAMERA (canvas_scroll.h's THE CAMERA IN FLIGHT,
    // A RUN'S STEP PACES ITS CAMERA): the act is a step of a held key's run
    // that flies by its marks, and it did not find its subject off screen
    // (that centering is a tap's flight). THE HAND'S OWN MOTION ANSWERS TO NO
    // "Remove animations" (THE PACED SHARE): the paced flight starts, and
    // one in the air goes on, with the system's animations off.
    const bool run_paces = step_paces && by_marks && !f.found_write;
    // A FLIGHT WHOSE BLEND THE ENTRY LANDED AND NO ARM ABOVE TOOK UP AGAIN
    // FLIES ON OVER THE LIVE MAP, FROM A CAMERA OF THE LIVE SONG (THE
    // LADDER's THE CAMERA RIDES THE BLEND, WHAT ENDS IT; a play's start under
    // a flight that rode the song's moving end, or the whole-song zoom's
    // moving fit). Its camera shown stood in the shown map's domain
    // (GuiCameraAct::shown_total), and the map's landing moved the song
    // under it: where that camera is no legal one of the live domain it is
    // brought inside the live walls and limits (camera_in_live_domain) —
    // the place the landed map itself puts the picture, the song's end
    // still at the window's edge — and THE PATH STARTS AGAIN FROM THERE
    // (`path`, a retarget's `from`), so no frame is clamped off a path the
    // live walls cut and no edge is fed the cut as an overshoot.
    GuiCameraPose shown = a.shown;
    if (a.flying && a.shown_total != 0 && can_fly) {
        shown = camera_in_live_domain(app, audio, a.shown);
        if (shown != a.shown) f.path = shown;
    }
    const bool rebased = shown != a.shown;
    // THE LONG WAY IN, WHERE NO MAP MOVES THE PICTURE (the rule, as above):
    // a run's step that found nothing and moves its camera by its marks
    // UNDER A SPRING'S FLIGHT IN THE AIR re-bases that flight's landing at
    // the pace and leaves its spring alone. (A step that FOUND its subject
    // takes the arm below: a tap's flight, started from rest or retargeted
    // as a tap retargets.)
    if (run_paces && a.flying && !a.paced && can_fly && !rebased &&
        after.zoom_level == a.before.zoom_level) {
        rebase_flight_leg(a, after, act, /*with_blend=*/false);
        return;
    }
    if (by_marks && (can_fly || (same_picture && run_paces))) {
        fly_camera(shown, after, a.flying, /*with_blend=*/false, run_paces,
                   /*leg_blend=*/false);
        // THE ACT'S FLAG MOTIONS RUN BESIDE ITS FLIGHT (THE LADDER), a held
        // Move on the flight's own share (its act the flight's).
        if (f.live) f.act = act;
        return;
    }
    if (!moved && a.flying && can_fly && rebased) {
        // THE FLIGHT THE ACT LEFT UNMOVED, RE-BASED: a retarget from the
        // live camera to the landing it had, its clock kept and the
        // camera's rate carried (fly_camera); where nothing visible is left
        // between them it has landed, the landing in the fields. A held
        // Move of the act that flew it leaves the share and goes on from
        // where it was painted (the flight is this act's from here,
        // step_flag_widths' one rule).
        fly_camera(shown, after, /*was_flying=*/true, /*with_blend=*/false,
                   /*run_paces=*/false, /*leg_blend=*/false);
        if (f.live) f.act = act;
        else        f.landing_unpainted = true;
        return;
    }
    if (!moved && a.flying && (can_fly || (same_picture && f.paced))) {
        seat_camera_pose(app, a.shown);
        viewport.owe_camera_frame();
        return;
    }
    if (a.flying) {
        // LANDED AT THE ENTRY: the act's camera (the landing, or what an
        // at-once move made of it) stands, an edge the flight fed is
        // finished, and the frame owes its picture.
        f.live          = false;
        f.carries_blend = false;
        f.paced         = false;
        clear_flight_leg(f);
        f.spring.land(1.0);
        let_go_flight_edges(app.canvas_scroll, /*finish=*/true);
        f.landing_unpainted = true;
        viewport.owe_camera_frame();
        if (playback.is_playing()) playback.resync_predictor();
    }
}

// THE LANDING RE-BASED AT THE PACE (canvas_scroll.h's THE PACED SHARE, THE
// LONG WAY IN; GuiCameraFlight's THE LEG) — a step of a held key's run under
// a flight that stands in the air on its spring. THE SPRING IS NOT TOUCHED:
// its share, its velocity, its clock, its `from` and its own landing stand.
// What the step added to the brain's landing (`after` against the landing
// the entry seated, `to`; nothing where it moved no camera) goes into
// `carried`, the offset shown at this instant becomes the leg's start
// (`carried_from`: what the leg before had brought, read from the entry's
// seat where a blend's landing lowered it), and THE LEG starts again at 0 on
// THE STEP'S LEG — `with_blend`, the pace and the clock the blend's paced
// start has just taken (start_map_blend; the blend's own spring is then put
// by and the blend is this flight's, its share the leg's); with none, the
// act's leg (act_run_leg, the one a flag's Move asked in this act took).
// The camera shown goes back into the fields, a camera of the shown map's
// domain where the blend rides. ITS TWO CALLERS, both end_camera_act: the
// riding arm under a spring (`under_spring`) and the arm for a camera moved
// by its marks where no map moves the picture.
void GuiInputHandler::rebase_flight_leg(const GuiCameraAct& a,
                                        const GuiCameraPose& after,
                                        uint64_t act, bool with_blend) {
    GuiCameraFlight& f = app.camera_flight;
    GuiMapBlend&     b = app.map_blend;
    const double shown_offset =
        flight_leg_offset(f, a.carried_from, a.leg_live);
    double         pace = 0.0;
    GuiSpringClock clock{};
    if (with_blend) {
        pace  = b.spring.velocity;
        clock = b.spring.clock();
    } else {
        const GuiRunLeg leg = act_run_leg(app, 0.0, GuiSpringClock{});
        pace  = leg.time > 0.0 ? 1.0 / leg.time : 0.0;
        clock = leg.clock;
    }
    f.carried_from = shown_offset;
    f.carried     += after.start - f.to.start;
    f.legged       = true;
    f.to           = after;
    f.leg.hand_over(1.0, 0.0, pace, 1.0, clock);
    // (A leg with no pace has nowhere to ride: its offset stands whole at
    // once. Unreachable past the callers' terms, a period known and a
    // blend's paced start; a belt against a leg that never arrives.)
    f.leg_live     = pace > 0.0;
    if (!f.leg_live) f.carried_from = static_cast<double>(f.carried);
    f.blend_on_leg = with_blend && f.leg_live;
    f.paced        = false;
    f.picture      = camera_picture(app, audio);
    f.act          = act;
    int64_t shown_total = 0;
    if (with_blend) {
        b.flown         = true;
        b.spring.land(0.0);
        f.carries_blend = true;
        shown_total =
            target_total_frames_for_map(audio.total_frames(), b.shown);
    }
    restore_displayed_mirror(app, a);
    seat_camera_pose(app, a.shown, shown_total);
    viewport.owe_camera_frame();
}

GuiCameraAct GuiInputHandler::land_camera_for_reading() {
    return seat_camera_landing(/*owe=*/false);
}

void GuiInputHandler::restore_camera_after_reading(const GuiCameraAct& a) {
    if (!a.flying) return;
    seat_camera_pose(app, a.shown, a.shown_total);
    restore_displayed_mirror(app, a);
}

// A FLIGHT BEGUN, OR RETARGETED (the rule's 2 and 5): from the camera shown to
// the act's landing, the landing held and the camera shown written back. A
// FLING ENDS HERE, another camera move (its own test would read the camera
// shown, written back, as its own). THE VELOCITY CARRIES where the flight
// standing and this move are both scrolls at the one level — the flight's
// frames a second, (start1 − start0) times its share's velocity, re-based on
// the new travel — and the new spring starts from rest otherwise. A flight
// begun is a fresh start, its first frame recording the time; A RETARGET
// KEEPS THE CLOCK (GuiSpring::hand_over), so the picture in motion does not
// stand a beat at the hand-over. A RETARGET'S PATH STARTS FROM THE UNCLAMPED
// CAMERA THE OLD ONE STOOD AT (GuiCameraFlight::path, the rule's 3 and 5), so
// an edge the old flight fed goes on as the new one's at the distance it
// had; the camera written back is the one shown (`shown`, the clamped). A
// landing nothing visible separates from where the flight starts stands at
// once, an edge a flight fed finished with it.
// `run_paces` (end_camera_act's alone, and never with `with_blend`): THE
// ACT IS A STEP OF A HELD KEY'S RUN AND ITS CAMERA RIDES THE RUN'S PACE
// (canvas_scroll.h's A RUN'S STEP PACES ITS CAMERA): the share is handed
// over at the pace of the act's leg on the leg's clock (act_run_leg) in
// place of the camera's rate on the spring, and the flight is marked paced
// (GuiCameraFlight::paced), as it is where it takes a paced blend's share.
// `leg_blend`, with `with_blend` (end_camera_act's `long_way` alone): THE
// LONG WAY IN'S START (canvas_scroll.h's THE PACED SHARE) — the flight
// carries the blend as below (the shown song's walls, the blend marked
// flown) BUT TAKES NOTHING OF IT INTO THIS SPRING: the camera's own at-rest
// test and rate, from rest or a tap's retarget, and the blend's paced share
// on the flight's leg (GuiCameraFlight's THE LEG).
// `with_blend`: THE FLIGHT TAKES THE SHARE OF THE MAP'S BLEND the act's end
// has just started (THE LADDER's THE CAMERA RIDES THE BLEND; end_camera_act
// its one caller with it): the at-rest test over the sum of the two travels,
// the velocity by the one least squares over camera and map, the blend's
// clock kept where it was the moving one, the blend marked flown, and the
// camera shown seated as a camera of the shown map's domain.
// ITS CALLERS: the act's end (end_camera_act), and the flight's own step
// where a blend it carried landed alone and the camera shown had to be
// brought inside the live walls (step_camera_flight): there, as in the act's
// end's arm for the same case, `path` is first seated on that live camera,
// so the retarget starts from it and not from a path the live walls cut.
void GuiInputHandler::fly_camera(const GuiCameraPose& shown,
                                 const GuiCameraPose& landing,
                                 bool was_flying, bool with_blend,
                                 bool run_paces, bool leg_blend) {
    GuiCameraFlight& f = app.camera_flight;
    GuiMapBlend&     b = app.map_blend;
    end_canvas_fling(app.canvas_scroll, playback);
    const GuiCameraPose from = was_flying ? f.path : shown;
    const bool one_level =
        from.zoom_level == landing.zoom_level &&
        (!was_flying || (f.from.zoom_level == f.to.zoom_level &&
                         f.to.zoom_level == landing.zoom_level));
    // THE CAMERA'S RATE AS IT STOOD, frames a second: the flight standing's
    // travel times its share's velocity, where both moves are scrolls at the
    // one level; nothing from rest or where either zooms.
    const double camera_rate =
        was_flying && one_level
            ? (static_cast<double>(flight_spring_landing(f).start) -
               static_cast<double>(f.from.start)) * f.spring.velocity
            : 0.0;
    // THE LEVEL `from` SHOWS (GuiCameraFlight::from_level): the camera
    // shown's own, a level of the domain that camera stood in — the map as
    // painted's where the act's map moves, whose song the act may have just
    // shortened under it —, read here once and measured against no other.
    const double from_level = shown.zoom_level;
    const double camera_change =
        camera_min_visible_change(app, audio, from, from_level, landing);
    if (!(camera_change > 0.0)) {
        f.live          = false;
        f.carries_blend = false;
        f.paced         = false;
        clear_flight_leg(f);
        f.spring.land(1.0);
        let_go_flight_edges(app.canvas_scroll, /*finish=*/true);
        if (was_flying) {
            viewport.owe_camera_frame();
            if (playback.is_playing()) playback.resync_predictor();
        }
        return;
    }
    const double travel = static_cast<double>(landing.start) -
                          static_cast<double>(from.start);
    // THE AT-REST TEST'S CHANGE AND THE VELOCITY CARRIED. ALONE: the
    // camera's own quarter px, and its rate re-based on the new travel. WITH
    // THE BLEND (the rule's 4 and 5): a quarter px over THE SUM of the two
    // travels in px for a unit of s — no instant on screen travels further
    // than the camera's travel plus the map's — and ONE LEAST SQUARES over
    // the new pair's breakpoints for the velocity: each breakpoint's rate as
    // it stood, relative to the camera (the landed share's velocity times
    // its old travel, less the camera's rate), against its new travel
    // relative to the camera (d_new less the camera's), Σ v d / Σ d², from
    // the sums the blend's start took (GuiMapBlend::Carry). With no map
    // travel it is the camera's ratio and with no camera travel the blend's
    // own.
    double change   = camera_change;
    double velocity = travel != 0.0 ? camera_rate / travel : 0.0;
    GuiSpringClock clock = was_flying ? f.spring.clock() : GuiSpringClock{};
    // (A flight standing in the air by its leg alone, its spring at rest:
    // the leg's clock is the moving picture's.)
    if (was_flying && f.leg_live && clock.last_frame_ns == 0)
        clock = f.leg.clock();
    // WHETHER THE SHARE IS PACED (GuiCameraFlight::paced): the blend's paced
    // share taken below, or a run's step's own leg where no blend is taken.
    // THE LONG WAY IN (`leg_blend`; canvas_scroll.h's THE PACED SHARE) takes
    // neither into this spring: the flight is a tap's, the camera's own
    // at-rest test and rate, and the blend's paced share goes to the leg,
    // below.
    bool paced = false;
    if (with_blend && !leg_blend) {
        const GuiMapBlend::Carry& c = b.carry;
        change = 0.25 / (0.25 / camera_change + b.travel_px);
        const double num =
            c.share_velocity * (c.sum_old_new - travel * c.sum_old) -
            camera_rate * (c.sum_new - c.n * travel);
        const double den = c.sum_new_new - 2.0 * travel * c.sum_new +
                           c.n * travel * travel;
        velocity = one_level && den > 0.0 ? num / den : 0.0;
        // A BLEND THE ACT'S ENTRY LANDED WAS MOVING TOO: with no flight
        // standing its clock is the picture's.
        if (!was_flying && c.handed) clock = c.clock;
        // A PACED SHARE COMES AS THE START MADE IT (canvas_scroll.h's THE
        // PACED SHARE; start_map_blend): its pace and its clock, read from
        // the blend's own spring before that spring is put by below, in
        // place of the least squares and whatever the levels are — the
        // share is one for camera and map, and the run's period sets it.
        if (b.paced) {
            velocity = b.spring.velocity;
            clock    = b.spring.clock();
            paced    = true;
        }
    } else if (run_paces) {
        // A RUN'S STEP PACES ITS CAMERA (canvas_scroll.h's THE CAMERA IN
        // FLIGHT; end_camera_act says when): the share from 0 at `from` to
        // 1 at the landing on THE ACT'S LEG (act_run_leg, read here while
        // this spring still holds the ride it replaces: the time that ride
        // had left and its clock), its pace 1 / T, in place of the camera's
        // rate re-based on the spring. One leg for everything the step
        // moves, so a flag's Move asked in the same act arrives with it.
        const GuiRunLeg leg = act_run_leg(app, 0.0, GuiSpringClock{});
        if (leg.time > 0.0) {
            velocity = 1.0 / leg.time;
            clock    = leg.clock;
            paced    = true;
        }
    }
    f.from       = from;
    f.from_level = from_level;
    f.to         = landing;
    f.picture    = camera_picture(app, audio);
    // A RETARGET IS A HAND-OVER (GuiSpring::hand_over): the picture is
    // moving — a flight standing, or a blend the act's entry landed — so the
    // moving share's clock is kept, carried velocity or none, and the new
    // path's first frame steps from `from`, the camera the last frame
    // placed; from rest it is a fresh start (an empty clock is one).
    f.spring.hand_over(1.0, 0.0, velocity, change, clock);
    f.live          = true;
    f.carries_blend = with_blend;
    f.paced         = paced;
    // THE PATH IS THE SPRING'S ALONE AGAIN: a leg a run's steps had put on
    // the flight it replaces is put by (the retarget's `from` is the camera
    // as that leg left it shown, and the landing the brain's whole one).
    // THE LONG WAY'S START PUTS THE BLEND ON A LEG OF ITS OWN: the pace and
    // the clock the blend's paced start took (read before that spring is
    // put by, below), no frames carried yet.
    clear_flight_leg(f);
    if (with_blend && leg_blend) {
        f.leg.hand_over(1.0, 0.0, b.spring.velocity, 1.0, b.spring.clock());
        f.legged       = true;
        f.leg_live     = true;
        f.blend_on_leg = true;
    }
    // THE FLIGHT TAKES THE BLEND'S SHARE: the blend's own spring is put by,
    // and the camera shown goes back into the fields as a camera of the
    // SHOWN map's domain (the map as painted at this instant), its total
    // seated with it.
    int64_t shown_total = 0;
    if (with_blend) {
        b.flown = true;
        b.spring.land(0.0);
        shown_total =
            target_total_frames_for_map(audio.total_frames(), b.shown);
    }
    seat_camera_pose(app, shown, shown_total);
    f.placed = shown;
    f.path   = from;
    viewport.owe_camera_frame();
}

// ONE FRAME OF THE FLIGHT (the rule's 4): the camera at the share through the
// chokepoint under the exact lattice — its walls and the zoom's limits holding
// the camera shown, the overshoot past them fed to their edges (the rule's 3)
// — the hold kept as it stood, the memory on the
// camera placed, the unclamped camera kept for a retarget (`path`), and the
// plate's rebuild owed. No predictor resync: a flight's frame is no discrete
// event (a fling's rule). THE WALLS AND THE LIMITS ARE THE CAMERA'S OWN
// DOMAIN'S (AppState::camera_domain_total): the live song's, and for a
// flight that carries the map's blend the shown map's at this frame's share,
// seated here ahead of the clamp and kept on the camera placed.
void GuiInputHandler::place_camera_frame(double share) {
    GuiCameraFlight& f = app.camera_flight;
    // WHERE IT CARRIES THE BLEND, THE SHOWN MAP FIRST (THE LADDER's THE
    // CAMERA RIDES THE BLEND): the map at this share, and the camera shown
    // seated in ITS domain, so the chokepoint below, the zoom's limits and
    // the edges' feed measure this frame against the song as shown.
    if (f.carries_blend) {
        GuiMapBlend& b = app.map_blend;
        // (The blend's share is the leg's where the flight stands on its
        // spring under a held key's run: GuiCameraFlight's THE LEG.)
        const double map_share = f.blend_on_leg ? f.leg.value : share;
        b.shown      = blend_warp_frame_maps(b.from, b.to, map_share);
        b.shown_hash = warp_frame_map_hash(b.shown);
        seat_camera_pose(app, f.placed,
                         target_total_frames_for_map(audio.total_frames(),
                                                     b.shown));
    }
    const int64_t domain_total = app.camera_domain_total;
    const CameraAtShare c = camera_at_share(app, audio, f, share);
    const bool hold = app.camera_hold;
    app.zoom_level            = c.level;
    app.viewport_start_sample = static_cast<int64_t>(std::nearbyint(c.start));
    clamp_viewport_start(app, audio, ViewportLattice::Exact);
    app.camera_hold = hold;
    f.placed = camera_pose(app);
    seat_camera_pose(app, f.placed, domain_total);
    f.path = GuiCameraPose{c.asked,
                           static_cast<int64_t>(std::nearbyint(c.start)),
                           f.placed.origin};
    feed_flight_edges(app, audio, c);
    viewport.owe_camera_frame();
}

// THE REST, OR A LANDING AT ONCE (the declaration, canvas_scroll.h): the
// landing written back whole with its memory, a camera of the live domain,
// an edge the flight fed finished, a blend it carried landed with it, the
// frame's picture owed, and the predictor
// re-anchored once during a play, as a fling's end does.
void land_camera_flight_now(Viewport& viewport) {
    AppState&        app = viewport.app;
    GuiCameraFlight& f   = app.camera_flight;
    f.live  = false;
    f.paced = false;
    f.spring.land(1.0);
    let_go_flight_edges(app.canvas_scroll, /*finish=*/true);
    seat_camera_pose(app, f.to);
    // THE BLEND IT CARRIED LANDS WITH IT, the live map painted from the
    // landing on the one frame; a leg on its spring is put by with it (the
    // landing seated above is the whole one, the legs' offset in it).
    if (f.carries_blend) land_map_blend(viewport);
    f.carries_blend = false;
    clear_flight_leg(f);
    f.landing_unpainted = true;
    viewport.owe_camera_frame();
    if (viewport.playback.is_playing()) viewport.playback.resync_predictor();
}

// AN AT-ONCE MOVE OUTSIDE AN ACT LANDS THE FLIGHT FIRST (the declaration,
// canvas_scroll.h; its seats named there).
void land_camera_flight_ahead(Viewport& viewport) {
    const GuiCameraFlight& f = viewport.app.camera_flight;
    if (!f.live || f.in_act) return;
    land_camera_flight_now(viewport);
}

// THE CAMERA A RIGHT-EDGE DECISION READS (the declaration, canvas_scroll.h).
std::optional<GuiCameraBasis> camera_flight_deciding_basis(
        const AppState& app, const GuiAudio& audio) {
    const GuiCameraFlight& f = app.camera_flight;
    if (!f.live && !(f.landing_unpainted && camera_pose(app) == f.to))
        return std::nullopt;
    const int w = waveform_area(app).w;
    if (w <= 0) return std::nullopt;
    const int64_t end = viewport_end_sample(
        f.to.start,
        samples_per_pixel_at(f.to.zoom_level, audio.working_column()), w);
    return GuiCameraBasis{static_cast<double>(f.to.start),
                          recovered_painter_spp(end - f.to.start, w),
                          f.to.origin};
}

// STOPPED WHERE IT STANDS (the rule's 5; catch_canvas_scroll's call, every
// first contact's down): the camera shown becomes the brain's; then
// the chokepoint's own compare, measured from the landing, finds the changed
// camera — the hold out — a re-validation that
// moves nothing (the frame's rest is the exact lattice's own point). AN EDGE
// THE FLIGHT FED STANDS SHOWING, handed to the hand's road as it stands
// (let_go_flight_edges: its mark lowered, the edge left in its pull), so the
// catch's pull of 0 holds it, a drag's travel goes to it first and the lift
// lets it spring back (canvas_scroll.h's THE CAMERA IN FLIGHT, 5); the camera
// shown is the wall it stretches at. A FLIGHT THAT CARRIED THE MAP'S BLEND
// leaves a camera of the shown map's domain, which the catch's landing of
// that blend makes a camera of the live one: it is seated so ahead of the
// re-validation, which may then move it onto the live song's wall. Returns
// whether a flight stood.
bool GuiInputHandler::stop_camera_flight() {
    GuiCameraFlight& f = app.camera_flight;
    if (!f.live) return false;
    if (camera_flight_overtaken()) return true;
    f.live  = false;
    f.paced = false;
    clear_flight_leg(f);
    f.spring.land(1.0);
    let_go_flight_edges(app.canvas_scroll, /*finish=*/false);
    // A CAMERA SHOWN IN THE SHOWN MAP'S DOMAIN BECOMES A CAMERA OF THE LIVE
    // ONE: the catch lands the blend it rode (catch_canvas_scroll), so the
    // re-validation below measures it against the live song's walls.
    if (app.camera_domain_total != 0) seat_camera_pose(app, camera_pose(app));
    app.camera_posture_identity = AppState::CameraPostureIdentity{
        f.to.start, f.to.zoom_level, app.active_tab_view,
        app.active_audio_view, f.to.origin};
    clamp_viewport_start(app, audio, ViewportLattice::Keep);
    if (playback.is_playing()) playback.resync_predictor();
    return true;
}

// A WRITER OUTSIDE AN ACT MOVED THE CAMERA OR CHANGED THE PICTURE since the
// last frame, no seat having landed the flight first. NO ROAD OF GUI USE
// REACHES IT WITH A FLIGHT STANDING: an act's change is landed at its entry
// and ended at its end, the pen's two ends that are acts among them (the
// value drag's lift, the double-tap drop); the pointer's other writers —
// the tempo drag's motions and its commit, the value drag's motions where
// its tempo arm rides the picture — each
// follow a contact's down, which stopped the flight (catch_canvas_scroll),
// and a marker drag writes neither camera nor map;
// a second contact's pinch beside the pen of a double-tap drop is the one
// writer that can meet a flight, and ends it here;
// the A/B audition's tick-driven legs land it first
// (land_camera_flight_ahead's two seats); the tick's live-total backstop and
// Magnify's kick re-validate the camera shown against its own domain and
// move nothing; and no worker's completion writes the camera or the live
// map. Were one to, the flight ends where that writer left the camera,
// placing nothing and seating no landing (a landing is its own picture's,
// and a changed picture is not it), as a fling ends at another camera move;
// a blend it carried is landed, and an edge it fed
// goes to the hand's road as it stands, the tick's release and the frame
// step's wall-left finish then taking it as any other. Returns whether it
// ended.
bool GuiInputHandler::camera_flight_overtaken() {
    GuiCameraFlight& f = app.camera_flight;
    if (camera_pose(app) == f.placed &&
        camera_picture(app, audio) == f.picture)
        return false;
    f.live  = false;
    f.paced = false;
    f.spring.land(1.0);
    let_go_flight_edges(app.canvas_scroll, /*finish=*/false);
    if (f.carries_blend) land_map_blend(viewport);
    f.carries_blend = false;
    clear_flight_leg(f);
    if (playback.is_playing()) playback.resync_predictor();
    return true;
}

// THE TICK'S HALF (the declaration, input_handler.h): a page over the lanes
// lands the flight; while it flies, the scrolling rows' damage invites the
// next frame (Viewport::invalidate_waveform_area, the fling's rect).
void GuiInputHandler::tick_camera_flight() {
    if (!app.camera_flight.live) return;
    if (camera_flight_overtaken()) return;
    if (canvas_scroll_veiled(app, audio, keyboard_modal_editor_active())) {
        land_camera_flight_now(viewport);
        return;
    }
    viewport.invalidate_waveform_area();
}

// THE FRAME'S HALF (the declaration, input_handler.h): the share stepped to
// the painting frame's own time on the theme's default spatial pair and the
// camera placed at it; a flight begun records the time on its first frame
// and moves nothing, a retarget steps at once (fly_camera); the rest lands.
// Landed at once with no audio, under a page or with the
// system's animations off (the last a spring's term: a share a held key's
// run paces is stepped by that pace instead, canvas_scroll.h's THE PACED
// SHARE, and lands at its arrival). A BLEND IT CARRIES is landed here first where
// that blend's own comparator says its picture left, the flight then flying
// on over the live map. A LEG ON A SPRING'S FLIGHT (canvas_scroll.h's THE
// PACED SHARE, THE LONG WAY IN) is stepped by its pace beside the spring,
// each to its own end, and the flight lands when the spring rests and no
// leg rides.
void GuiInputHandler::step_camera_flight(int64_t frame_ns) {
    GuiCameraFlight& f = app.camera_flight;
    if (!f.live) return;
    if (camera_flight_overtaken()) return;
    // (THE SYSTEM'S ANIMATIONS GOING OFF IS A SPRING'S TERM: a flight whose
    // share a held key's run paces runs under it, the hand's own motion,
    // canvas_scroll.h's THE PACED SHARE.)
    if (app.loading || audio.total_frames() <= 0 ||
        canvas_scroll_veiled(app, audio, keyboard_modal_editor_active()) ||
        (!gui_animators_enabled() && !f.paced && !f.leg_live)) {
        land_camera_flight_now(viewport);
        return;
    }
    // (WHERE A LEG RIDES A SPRING'S FLIGHT and the system's animations go
    // off, THE SPRING ALONE LANDS, at its end, and the leg, the hand's own
    // motion, paces on to its arrival: THE PACED SHARE's "REMOVE
    // ANIMATIONS".)
    if (!gui_animators_enabled() && !f.paced && f.spring.running)
        f.spring.land(1.0);
    // A BLEND IT CARRIES WHOSE PICTURE NO LONGER STANDS IS LANDED AHEAD OF
    // THIS FRAME'S PLACEMENT (the blend's own comparator,
    // map_blend_picture_left), and the flight flies on over the live map —
    // FROM A CAMERA OF THE LIVE SONG, as at an act's end (end_camera_act):
    // the camera shown as it stands where the live domain holds it, else
    // that camera brought inside the live walls and limits and the path
    // started again from there, a retarget to the landing it had, or its
    // landing where nothing visible is left. No act's flag rides the
    // re-based share.
    if (f.carries_blend &&
        (!app.map_blend.live || map_blend_picture_left())) {
        land_map_blend(viewport);
        land_flight_blend_leg(f);
        f.carries_blend = false;
        f.paced         = false;
        const GuiCameraPose shown = camera_pose(app);
        seat_camera_pose(app, shown);
        const GuiCameraPose live = camera_in_live_domain(app, audio, shown);
        if (live != shown) {
            f.path = live;
            seat_camera_pose(app, f.to);
            fly_camera(live, f.to, /*was_flying=*/true, /*with_blend=*/false,
                       /*run_paces=*/false, /*leg_blend=*/false);
            f.act = 0;
            if (!f.live) {
                f.landing_unpainted = true;
                return;
            }
        }
    }
    // A PACED SHARE (canvas_scroll.h's THE PACED SHARE; GuiCameraFlight::
    // paced: a paced blend's share it carries, or its own where a run's
    // step paces its camera with no blend): the run's even pace steps the
    // share this spring carries, no SpringForce; at its arrival the flight
    // lands, a blend it carries with it, as at a rest.
    if (f.paced) {
        if (step_paced_share(f.spring, camera_now_ns(frame_ns))) {
            land_camera_flight_now(viewport);
            return;
        }
        place_camera_frame(f.spring.value);
        return;
    }
    // THE LEG ON THE SPRING'S FLIGHT (canvas_scroll.h's THE PACED SHARE, THE
    // LONG WAY IN; GuiCameraFlight's THE LEG), stepped by the run's pace
    // ahead of the spring: AT ITS ARRIVAL IT STOPS DEAD — the offset it
    // brought stands whole from here — and A BLEND ON IT LANDS ALONE, the
    // live map painted; the flight flies on.
    bool leg_stepped = false;
    if (f.leg_live) {
        leg_stepped = true;
        if (step_paced_share(f.leg, camera_now_ns(frame_ns))) {
            if (f.carries_blend && f.blend_on_leg) land_map_blend(viewport);
            f.blend_on_leg = false;
            f.leg_live     = false;
            f.carried_from = static_cast<double>(f.carried);
        }
    }
    const GuiCanvasScheme& theme = canvas_scheme();
    const bool stepped = f.spring.do_frame(
        camera_now_ns(frame_ns),
        GuiSpringParams{theme.default_spatial_damping,
                        theme.default_spatial_stiffness});
    if (!stepped && !leg_stepped) return;
    // ITS REST: the spring's own, and no leg still riding (a leg under a
    // spring at rest goes on at the pace to its arrival, the spring's share
    // standing at 1).
    if (!f.spring.running && !f.leg_live) {
        land_camera_flight_now(viewport);
        return;
    }
    place_camera_frame(f.spring.value);
}

// =========================================================================
// THE SLIDE, THE BODIES (the rule at canvas_scroll.h's THE SLIDE). Every body
// here runs on the loop thread.

namespace {

// THE PANEL'S LENGTH ALONG THE AXIS, in device px: the canvas column's width
// or its height (canvas_scroll_rect).
double slide_length(const GuiRect& rect, GuiSlideAxis axis) {
    return static_cast<double>(axis == GuiSlideAxis::Horizontal ? rect.w
                                                                : rect.h);
}

// A PANEL'S ID FOR THE GL CANVAS (GuiCanvasDrawList::Slide): the slide's
// serial with the panel's name, so no id of one slide names a panel of
// another.
uint64_t slide_panel_id(uint64_t serial, char panel) {
    return (serial << 8) | static_cast<uint8_t>(panel);
}

} // namespace

// THE SLIDE LANDED AT ONCE (the declaration, canvas_scroll.h).
void land_canvas_slide(Viewport& viewport) {
    GuiCanvasSlide& s = viewport.app.canvas_slide;
    if (!s.live) return;
    s.live = false;
    s.spring.land(1.0);
    viewport.invalidate_waveform_area();
}

// THE TAB PAIR'S AND THE AUDITION'S ASK (the declaration, input_handler.h):
// TAB A STANDS LEFT OF TAB B (the rule's THE PANELS), so a switch into B
// brings its panel in from the right, +1, and a switch into A from the left.
// Nothing where the switch left the tab standing.
void GuiInputHandler::slide_tab_switch(char left_tab) {
    const char entered = app.active_tab_view;
    if (entered == left_tab) return;
    start_canvas_slide(GuiSlideAxis::Horizontal, entered == 'B' ? 1 : -1,
                       left_tab, entered);
}

// THE SOURCE / TARGET PAIR'S ASK (the declaration, input_handler.h): SOURCE
// STANDS ABOVE TARGET (the rule's THE PANELS), so a switch into Target brings
// its panel up from the foot, +1, and a switch into Source down from the top.
// Nothing where the switch left the view standing (a refused target entry).
void GuiInputHandler::slide_view_switch(char left_view) {
    const char entered = app.active_audio_view;
    if (entered == left_view) return;
    start_canvas_slide(GuiSlideAxis::Vertical, entered == 'T' ? 1 : -1,
                       left_view, entered);
}

// A SLIDE STARTED, OR TURNED (the rule's THE MOTION and its turn). AT ONCE
// where the rule says so — "Remove animations", no room, no audio or a load,
// a page over the lanes — a slide standing then landed. A TURN, the panel
// left a moment ago asked back along the same axis: the panels trade names
// and the share runs back from where it stands, s' = 1 − s with its velocity
// negated, the direction mirrored (dir' = −dir), so every panel keeps its
// place at the turn: the new still at −dir' · s' · L stands
// where the old live panel stood, dir · (1 − s) · L, and the new live panel
// at dir' · (1 − s') · L where the old still stood, −dir · s · L; the turn
// keeps the spring's clock (GuiSpring::hand_over), so its first frame steps
// from there by the time since the last frame. A turn
// that finds the share untouched at 0 with no
// velocity leaves nothing to show and lands. ANY OTHER ASK IS A FRESH START,
// its serial raised — THE OTHER PAIR'S SLIDE STANDING (a tab's under a view's
// switch, or a view's under a tab's) IS LANDED FIRST, AT ONCE, and this one
// starts from the picture the landing leaves, the live panel as last drawn
// (the GL canvas draws that frame again for the still): the share at 0 at
// rest, its first frame recording the time.
void GuiInputHandler::start_canvas_slide(GuiSlideAxis axis, int dir,
                                         char still_panel, char live_panel) {
    // A SLIDE'S START LANDS THE FADE FIRST (canvas_scroll.h's THE FADE, WHAT
    // LANDS IT): a fading frame and a sliding frame are never one frame, and
    // the slide's still is the last frame drawn again, as the other pair's
    // landing leaves it.
    land_canvas_fade(viewport);
    GuiCanvasSlide& s = app.canvas_slide;
    const double length = slide_length(canvas_scroll_rect(app), axis);
    if (!gui_animators_enabled() || !(length > 0.0) || app.loading ||
        audio.total_frames() <= 0 ||
        canvas_scroll_veiled(app, audio, keyboard_modal_editor_active())) {
        land_canvas_slide(viewport);
        return;
    }
    // THE AT-REST TEST'S MINIMUM VISIBLE CHANGE (the rule's THE MOTION): a
    // quarter of a device px of the panel's travel, L px for a unit of s.
    const double min_visible = 0.25 / length;
    if (s.live && s.axis == axis && s.live_panel == still_panel &&
        s.still_panel == live_panel) {
        const double back     = 1.0 - s.spring.value;
        const double velocity = -s.spring.velocity;
        if (back == 1.0 && velocity == 0.0) {
            land_canvas_slide(viewport);
            return;
        }
        s.dir         = dir;
        s.live_panel  = live_panel;
        s.still_panel = still_panel;
        // THE TURN IS A HAND-OVER (GuiSpring::hand_over): the panels are
        // moving, so the clock is kept and the turn's first frame steps.
        s.spring.hand_over(1.0, back, velocity, min_visible, s.spring.clock());
    } else {
        land_canvas_slide(viewport);
        s.live        = true;
        s.axis        = axis;
        s.dir         = dir;
        s.live_panel  = live_panel;
        s.still_panel = still_panel;
        ++s.serial;
        s.spring.start_from(1.0, 0.0, 0.0, min_visible);
    }
    s.picture = camera_picture(app, audio);
    viewport.invalidate_waveform_area();
}

// THE TICK'S HALF (the declaration, input_handler.h): the landings the tick
// sees — the system's animations off, no audio or a load, a page over the
// lanes, the live panel's picture changed by another road — and while it
// flies the canvas column's damage (Viewport::invalidate_waveform_area, the
// fling's rect), which invites the next frame. One bool at rest.
void GuiInputHandler::tick_canvas_slide() {
    const GuiCanvasSlide& s = app.canvas_slide;
    if (!s.live) return;
    if (!gui_animators_enabled() || app.loading || audio.total_frames() <= 0 ||
        canvas_scroll_veiled(app, audio, keyboard_modal_editor_active()) ||
        !(slide_length(canvas_scroll_rect(app), s.axis) > 0.0) ||
        !(camera_picture(app, audio) == s.picture)) {
        land_canvas_slide(viewport);
        return;
    }
    viewport.invalidate_waveform_area();
}

// THE FRAME'S HALF (the declaration, input_handler.h): the tick's landings
// asked again for the frame about to paint, and THE FRAME THAT NEEDS THE
// STRETCH PASS (this frame's stretch or give, written by the fling's step
// just before) lands it; else the share stepped to the frame's own time on the
// theme's default spatial pair — a new slide's first frame records the time
// and moves nothing, a turn's steps — and landed at its rest; and the frame's
// slide written for the GL
// canvas (GuiCanvasDrawList::Slide), `active` false on every frame with none.
void GuiInputHandler::step_canvas_slide(int64_t frame_ns) {
    GuiCanvasDrawList& frame = gui_canvas_frame();
    GuiCanvasDrawList::Slide& shown = frame.slide;
    GuiCanvasSlide& s = app.canvas_slide;
    shown.active = false;
    if (!s.live) return;
    const GuiRect rect   = canvas_scroll_rect(app);
    const double  length = slide_length(rect, s.axis);
    if (!gui_animators_enabled() || app.loading || audio.total_frames() <= 0 ||
        canvas_scroll_veiled(app, audio, keyboard_modal_editor_active()) ||
        !(length > 0.0) || !(camera_picture(app, audio) == s.picture) ||
        !gui_stretch_frame_empty(frame.stretch.vector, frame.stretch.give)) {
        land_canvas_slide(viewport);
        return;
    }
    const GuiCanvasScheme& theme = canvas_scheme();
    (void)s.spring.do_frame(camera_now_ns(frame_ns),
                            GuiSpringParams{theme.default_spatial_damping,
                                            theme.default_spatial_stiffness});
    if (!s.spring.running) {
        land_canvas_slide(viewport);
        return;
    }
    const double share = s.spring.value;
    const double dir   = static_cast<double>(s.dir);
    const GuiRect wf   = waveform_area(app);
    shown.active       = true;
    shown.axis         = s.axis == GuiSlideAxis::Horizontal ? 0 : 1;
    shown.rect         = rect;
    // THE TWO OFFSETS AND THE ONE SEAM (GuiCanvasDrawList::Slide's): each
    // offset its double's float, and the seam the greater double — the
    // panels stand one length apart, so it is where they meet — taken
    // before either is rounded.
    const double still_at = -dir * share * length;
    const double live_at  = dir * (1.0 - share) * length;
    shown.still_offset = static_cast<float>(still_at);
    shown.live_offset  = static_cast<float>(live_at);
    shown.seam         = std::max(still_at, live_at);
    shown.lane_word    = argb32_opaque_word(palette().lane_face);
    shown.ground_word  = argb32_opaque_word(palette().waveform_canvas);
    shown.lane_end_row = wf.y;
    shown.live_id      = slide_panel_id(s.serial, s.live_panel);
    shown.still_id     = slide_panel_id(s.serial, s.still_panel);
}

// =========================================================================
// THE FADE, THE BODIES (the rule at canvas_scroll.h's THE FADE). Every body
// here runs on the loop thread.

namespace {

// THE SPRING'S PAIR (the rule's THE SPRING): the theme's slow effects pair as
// handed down.
GuiSpringParams fade_spring_params(const GuiCanvasScheme& theme) {
    return GuiSpringParams{theme.slow_effects_damping,
                           theme.slow_effects_stiffness};
}

// THE AT-REST TEST'S MINIMUM VISIBLE CHANGE (the rule's THE MOTION, which
// states its arithmetic once): half an 8-bit step of the incoming alpha, in
// units of the share.
double fade_min_visible_change(const GuiCanvasScheme& theme) {
    return (1.0 - theme.fade_through_threshold) * 0.5 / 255.0;
}

// THE COMMIT'S FRAME TIME (the rule's ITS FIRST FRAME, which states the
// arithmetic and the platform's lines once): for a first frame recorded at
// `frame_ns` and a commit at `now_ns`, the frame time Choreographer.
// doCallbacks' commit arm would hand the commit — `frame_ns` itself where
// the commit is under two panel refreshes late, else now less the
// jitter's remainder and one refresh.
int64_t fade_commit_frame_ns(int64_t frame_ns, int64_t now_ns) {
    const int64_t interval = GuiPlatform::panel_period_ns();
    const int64_t jitter   = now_ns - frame_ns;
    if (!(interval > 0) || jitter < 2 * interval) return frame_ns;
    return now_ns - (jitter % interval + interval);
}

} // namespace

// THE FADE LANDED AT ONCE (the declaration, canvas_scroll.h).
void land_canvas_fade(Viewport& viewport) {
    GuiCanvasFade& f = viewport.app.canvas_fade;
    if (!f.live) return;
    f.live = false;
    f.spring.land(1.0);
    viewport.invalidate_waveform_area();
}

// AN OPEN'S FADE STARTED (the declaration, input_handler.h; the rule's WHICH
// ROADS FADE and ITS FIRST FRAME): AT ONCE where the rule says so — "Remove
// animations", no room, a page over the lanes, no audio or a load
// (canvas_scroll_veiled carries the last two) — a fade standing landed and
// nothing started; else the incoming half, its share started afresh at the
// threshold at rest (its first frame stepped records the time), its commit
// owed, and the canvas column damaged.
void GuiInputHandler::start_canvas_fade() {
    GuiCanvasFade& f = app.canvas_fade;
    const GuiRect rect = canvas_scroll_rect(app);
    if (!gui_animators_enabled() || !(rect.w > 0 && rect.h > 0) ||
        canvas_scroll_veiled(app, audio, keyboard_modal_editor_active())) {
        land_canvas_fade(viewport);
        return;
    }
    const GuiCanvasScheme& theme = canvas_scheme();
    f.live        = true;
    f.commit_owed = true;
    f.spring.start_from(1.0, theme.fade_through_threshold, 0.0,
                        fade_min_visible_change(theme));
    viewport.invalidate_waveform_area();
}

// THE TICK'S HALF (the declaration, input_handler.h): the landings the tick
// sees — the system's animations off, no room, a page over the lanes, no
// audio or a load — then THE START'S COMMIT, paid at the
// first tick after the start's first frame has been painted (the rule's ITS
// FIRST FRAME: the frame's pre-paint step recorded the time, and the whole
// paint and its present run inside that one paint call, ahead of this
// tick), once; and while it lives the canvas column's damage
// (Viewport::invalidate_waveform_area), which invites the next frame. One
// bool at rest.
void GuiInputHandler::tick_canvas_fade() {
    GuiCanvasFade& f = app.canvas_fade;
    if (!f.live) return;
    const GuiRect rect = canvas_scroll_rect(app);
    if (!gui_animators_enabled() || !(rect.w > 0 && rect.h > 0) ||
        canvas_scroll_veiled(app, audio, keyboard_modal_editor_active())) {
        land_canvas_fade(viewport);
        return;
    }
    if (f.commit_owed && f.spring.last_frame_ns != 0) {
        f.commit_owed = false;
        f.spring.commit_first_frame(
            fade_commit_frame_ns(f.spring.last_frame_ns, scroll_now_ns()));
    }
    viewport.invalidate_waveform_area();
}

// THE FRAME'S HALF (the declaration, input_handler.h): the tick's landings
// asked again for the frame about to paint, and THE FRAME THAT NEEDS THE
// STRETCH PASS (this frame's stretch or give, written by the fling's step
// before) lands it; else the share stepped to the frame's own time on the
// slow effects pair — the first frame of a start records the time and moves
// nothing, and the start's commit (tick_canvas_fade) is dropped once a frame
// has stepped it — or the fade landed where the spring came to rest (the
// rule's THE MOTION); then the incoming alpha (s − threshold) /
// (1 − threshold); and the frame's fade written for the GL canvas
// (GuiCanvasDrawList::Fade), `active` false on every frame with none.
void GuiInputHandler::step_canvas_fade(int64_t frame_ns) {
    GuiCanvasDrawList& frame = gui_canvas_frame();
    GuiCanvasDrawList::Fade& shown = frame.fade;
    GuiCanvasFade& f = app.canvas_fade;
    shown.active = false;
    if (!f.live) return;
    const GuiRect rect = canvas_scroll_rect(app);
    if (!gui_animators_enabled() || !(rect.w > 0 && rect.h > 0) ||
        canvas_scroll_veiled(app, audio, keyboard_modal_editor_active()) ||
        !gui_stretch_frame_empty(frame.stretch.vector, frame.stretch.give)) {
        land_canvas_fade(viewport);
        return;
    }
    const GuiCanvasScheme& theme = canvas_scheme();
    const double th = theme.fade_through_threshold;
    if (f.spring.do_frame(camera_now_ns(frame_ns), fade_spring_params(theme)))
        f.commit_owed = false;
    if (!f.spring.running) {
        land_canvas_fade(viewport);
        return;
    }
    const double share = f.spring.value;
    const double alpha = std::clamp((share - th) / (1.0 - th), 0.0, 1.0);
    shown.active       = true;
    shown.rect         = rect;
    shown.alpha        = static_cast<float>(alpha);
    shown.lane_word    = argb32_opaque_word(palette().lane_face);
    shown.ground_word  = argb32_opaque_word(palette().waveform_canvas);
    shown.lane_end_row = waveform_area(app).y;
}

// =========================================================================
// THE MAP'S BLEND, THE BODIES (the rule, its one enumeration of what starts
// it and what lands it, at canvas_scroll.h's THE MAP'S BLEND; the shown map's
// one function blend_warp_frame_maps, warp_frame_map_view.h). Every body here
// runs on the loop thread.

// THE ONE LANDING (the declaration, canvas_scroll.h): the spring at rest on
// its end, a flight that carried it let go (GuiMapBlend::flown), the shown
// map dropped (the plate's input is the live map again),
// the live map written into the displayed one where the blend's picture
// stands warm (the map the next frame paints, the brain's from this instant:
// inside an act the displayed map reads live), and the frame owed.
namespace {
// THE LIVE MAP PAINTED AT ONCE, the landing's second half and the lift's
// where nothing glides (lift_tempo_drag): written into the displayed map
// where the blend's picture stands warm, and the frame owed.
void paint_live_map_at_once(Viewport& viewport, const GuiMapBlend& b) {
    AppState&       app   = viewport.app;
    const GuiAudio& audio = viewport.audio;
    if (app.active_audio_view == 'T' && app.active_tab_view == b.tab_view &&
        app.history_mode.active == b.history && !app.loading &&
        audio.total_frames() > 0 &&
        !app.displayed_target_warp_frame_map.empty())
        app.displayed_target_warp_frame_map =
            target_view_warp_frame_map_cached(
                app, audio.sample_rate(),
                static_cast<long>(audio.total_frames()))
                .warp_frame_map;
    viewport.owe_camera_frame();
}
}  // namespace

void land_map_blend(Viewport& viewport) {
    AppState&    app = viewport.app;
    GuiMapBlend& b   = app.map_blend;
    if (!b.live) return;
    b.live  = false;
    b.held  = false;
    b.paced = false;
    // A FLOWN BLEND LETS GO OF ITS FLIGHT (the rule's THE CAMERA RIDES THE
    // BLEND): the flight, where it flies on, flies over the live map, and
    // the camera in the fields is measured against the live domain from
    // here; the two roads on which it flies on bring a camera shown the
    // live walls or limits do not hold inside them first (end_camera_act,
    // step_camera_flight; camera_in_live_domain). Inside an act the landing
    // is in the fields, the live domain's already.
    if (b.flown) {
        b.flown = false;
        app.camera_flight.carries_blend = false;
        app.camera_flight.paced         = false;
        // A LEG THAT CARRIED IT LANDS WITH IT (land_flight_blend_leg).
        land_flight_blend_leg(app.camera_flight);
        if (app.camera_domain_total != 0)
            seat_camera_pose(app, camera_pose(app));
    }
    b.spring.land(1.0);
    b.shown.clear();
    b.shown_hash = 0;
    paint_live_map_at_once(viewport, b);
}

// THE BLEND HELD BY THE HAND (the declaration, canvas_scroll.h; the rule's
// THE HAND-HELD SHARE). `to` is the live map read here, at the call, so the
// step's comparator ("a live map that is not the one it runs to") holds of
// the held state by rule: each of the two drags that hold it (the
// declaration's enumeration) calls this in the event of its own store
// write, after it. The spring is landed on the share: it runs nothing while
// the pen holds, and an act's entry that seats this blend finds no velocity
// to carry.
void hold_map_blend(Viewport& viewport,
                    const std::vector<WarpFrameMapSegment>& other,
                    double share, bool line, int64_t line_frame) {
    AppState&       app   = viewport.app;
    const GuiAudio& audio = viewport.audio;
    GuiMapBlend&    b     = app.map_blend;
    const TargetWarpFrameMapCache& live = target_view_warp_frame_map_cached(
        app, audio.sample_rate(), static_cast<long>(audio.total_frames()));
    if (app.active_audio_view != 'T' || other.empty() ||
        live.warp_frame_map.empty() || !(share < 1.0)) {
        land_map_blend(viewport);
        return;
    }
    std::vector<WarpFrameMapSegment> shown = blend_warp_frame_maps(
        other, live.warp_frame_map, std::max(0.0, share));
    const uint64_t shown_hash = warp_frame_map_hash(shown);
    const bool same = b.live && b.held && b.shown_hash == shown_hash &&
                      b.to_hash == live.hash;
    b.live       = true;
    b.held       = true;
    b.spring.land(share);
    b.from       = other;
    b.to         = live.warp_frame_map;
    b.to_hash    = live.hash;
    b.shown      = std::move(shown);
    b.shown_hash = shown_hash;
    b.tab_view   = app.active_tab_view;
    b.history    = app.history_mode.active;
    b.line       = line;
    b.line_frame = line_frame;
    b.cursor     = app.playhead_cursor_sample;
    if (!same) viewport.owe_camera_frame();
}

// THE ACT'S ENTRY (the rule's WHAT LANDS IT AT ONCE): a running blend landed
// for the act's decisions, the map as shown, the share's velocity and the
// spring's clock kept for the act's end — its own spring's, or the flight's
// where the flight carried it (`seated_flown`) —, the clock read before the
// landing clears it. THE MAP KEPT IS THE BLEND'S OWN SHOWN MAP
// (GuiMapBlend::shown), the picture on the glass in every state a living
// blend has: the start's map at s = 0 until its first frame, the last
// stepped mix after it, the map an act's put-back restored. NOT THE
// DISPLAYED MAP: the landing below writes the live map into that one, and
// only a painted frame's promote makes it the mix again, so a second act
// arriving before any frame painted (a repeating key against one late
// frame) would seat the live map of before the first as the picture. The
// act's end starts it again from there, puts it back with its flight, or
// leaves it landed (end_camera_act, settle_map_blend).
// NOTHING ELSE IS SEATED: whether the act changes the map is read at its end
// from the map's own word, which the camera's seat keeps
// (GuiCameraAct::picture, begin_camera_act).
void GuiInputHandler::seat_map_blend() {
    GuiMapBlend& b = app.map_blend;
    b.seated          = b.live;
    b.seated_flown    = b.live && b.flown;
    b.seated_velocity = 0.0;
    b.seated_clock    = GuiSpringClock{};
    b.seated_painted.clear();
    // THE PACED SHARE'S SEAT (canvas_scroll.h's THE PACED SHARE): whether
    // the blend landed here was a run's ride, and the time that ride still
    // had at its clock (what is left of the share over its pace). (The
    // act's own bit, whether it is a step of a held key's run, is the
    // flight's mark, lowered with the marks: begin_camera_act.)
    b.seated_paced = b.live && b.paced;
    b.seated_left  = 0.0;
    if (!b.live) return;
    // (A blend on the leg of a spring's flight has its share in that leg:
    // GuiCameraFlight's THE LEG.)
    const GuiCameraFlight& fl = app.camera_flight;
    const GuiSpring& share =
        !b.flown ? b.spring : fl.blend_on_leg ? fl.leg : fl.spring;
    if (b.seated_paced && share.velocity > 0.0)
        b.seated_left = std::max(0.0, 1.0 - share.value) / share.velocity;
    b.seated_velocity = share.velocity;
    b.seated_clock    = share.clock();
    b.seated_painted  = b.shown;
    b.seated_tab      = b.tab_view;
    b.seated_history  = b.history;
    land_map_blend(viewport);
}

// THE MAP AS PAINTED KEPT IN THE ACT'S SEAT (the declaration, canvas_scroll.h;
// the rule's A WALK KEEPS THE MAP AS PAINTED AT ITS HEAD). Where the entry
// already kept one (a blend ran: the map as shown, with its velocity) that
// one stands, the walk's start as any act's.
void keep_act_painted_map(AppState& app) {
    GuiMapBlend& b = app.map_blend;
    if (app.active_audio_view != 'T' || !b.seated_painted.empty() ||
        app.displayed_target_warp_frame_map.empty())
        return;
    b.seated_painted = app.displayed_target_warp_frame_map;
    b.seated_tab     = app.active_tab_view;
    b.seated_history = app.history_mode.active;
}

// THE ACT'S END (the rule's WHERE IT STARTS and ONE ANIMATION AN ACT;
// architect 2026-12-25). THE START IS ASKED WHERE THE PICTURE'S TERMS STAND
// (map_blend_stands_over: no slide, and the tab, the audio view and the
// history view's bit as the act began), WHATEVER THE
// ACT'S CAMERA DID; the start's own terms then answer (start_map_blend):
// STARTED where the act changed the map (`changed`: the live map's word now
// against the one the act's entry read, both camera_picture's, so no body of
// any act raises anything for it) or its entry landed a blend that goes on
// (the rule's A RE-WARP WHILE ONE MOVES); NOTHING TRAVELS where the act did
// neither, or wrote a map that moves no instant. THE VERDICT GOES TO THE
// CAMERA (GuiMapSettle; end_camera_act, THE LADDER's THE CAMERA RIDES THE
// BLEND), which rides a started blend, flies over a picture under which
// nothing travels, or stands. WHERE THE ACT CHANGED THE MAP AND A TERM
// REFUSES THE START, its Moves land (a re-render: each flag at its committed
// place, the plate's); where nothing travels they stand, their two maps
// placing alike. The seat is spent either way.
GuiMapSettle GuiInputHandler::settle_map_blend(const GuiCameraAct& a,
                                               uint64_t act, bool run_step) {
    GuiMapBlend& b = app.map_blend;
    const GuiCameraPicture now = camera_picture(app, audio);
    GuiMapSettle st;
    st.changed = now.map_hash != a.picture.map_hash;
    st.stood   = map_blend_stands_over(a);
    if (st.stood) st.start = start_map_blend(st.changed, run_step);
    b.seated          = false;
    b.seated_flown    = false;
    b.seated_paced    = false;
    b.seated_left     = 0.0;
    b.seated_velocity = 0.0;
    b.seated_clock    = GuiSpringClock{};
    b.seated_painted.clear();
    if (act != 0 && st.changed && st.start == GuiMapBlendStart::Refused)
        std::erase_if(app.flag_widths.moves,
                      [&](const FlagWidthMotions::Move& mv) {
                          return mv.act == act;
                      });
    return st;
}

// THE PICTURE'S TERMS OF A START AT AN ACT'S END (settle_map_blend's, and the
// put-back's in end_camera_act): no slide stands, and the tab, the audio
// view and the history view's bit are the ones the act began on. A SWITCH OF
// THE WARP / PHASE RESET COLUMN IS NO TERM: the lane's motion runs beside
// the blend, as every flag's does (canvas_scroll.h's THE LADDER).
bool GuiInputHandler::map_blend_stands_over(const GuiCameraAct& a) const {
    return !app.canvas_slide.live &&
           app.active_tab_view == a.picture.tab_view &&
           app.active_audio_view == a.picture.audio_view &&
           app.history_mode.active == a.picture.history;
}

// THE START'S ONE BODY (the rule's WHERE IT STARTS, which holds the one
// enumeration of its call sites): from the map as painted
// (act_painted_target_map, app_state.h: the act's seat's, where the act's
// entry landed a running blend or a walk kept the map at its head, else the
// displayed map; the Moves' start reads the same) to the live map, where
// every term the rule names holds; else nothing is written, and the answer
// says which it was (GuiMapBlendStart, canvas_scroll.h): REFUSED where a
// term fails, NOTHING TRAVELS where every term holds and the two maps place
// every instant alike. `act_changed_map` is the act's end's derivation
// (settle_map_blend; false from the tempo drag's lift, which is no act):
// with the act's run bit (`run_step`: GuiCameraFlight::run_step as the
// act's end read it, false from that lift) it says whether the start is
// PACED (the rule's THE PACED SHARE), and neither is read for anything
// else.
GuiMapBlendStart GuiInputHandler::start_map_blend(bool act_changed_map,
                                                  bool run_step) {
    GuiMapBlend& b = app.map_blend;
    // WHETHER THIS START IS PACED (canvas_scroll.h's THE PACED SHARE, the
    // rule): the act is a step of a held key's run and changed the map, or
    // it changed no map over a ride its entry landed, which goes on as it
    // was. Every other start is the spring's, as written below.
    const bool pace = (run_step && act_changed_map) ||
                      (b.seated_paced && !act_changed_map);
    if (!map_blend_may_run(pace)) return GuiMapBlendStart::Refused;
    const std::vector<WarpFrameMapSegment>& painted =
        act_painted_target_map(app, audio);
    const TargetWarpFrameMapCache& live = target_view_warp_frame_map_cached(
        app, audio.sample_rate(), static_cast<long>(audio.total_frames()));
    if (painted.empty() || live.warp_frame_map.empty())
        return GuiMapBlendStart::Refused;
    if (warp_frame_map_hash(painted) == live.hash)
        return GuiMapBlendStart::NothingTravels;
    const double q = painter_samples_per_pixel(app, audio, waveform_area(app));
    if (!(q > 0.0)) return GuiMapBlendStart::Refused;
    // THE SHOWN MAP AT s = 0 (the painted picture on the union's breakpoints)
    // and THE TRAVEL: the largest distance any source instant goes, at the
    // union's breakpoints (the two maps' difference is linear between them,
    // and constant past both ends), in px at the zoom standing.
    std::vector<WarpFrameMapSegment> at_start =
        blend_warp_frame_maps(painted, live.warp_frame_map, 0.0);
    // AND THE CARRY'S SUMS (GuiMapBlend::Carry; the rule's A RE-WARP WHILE
    // ONE MOVES): each breakpoint's travel under the new pair, d_new, and
    // under the pair the act's entry landed, d_old (0 where none ran or it
    // stood at rest), summed for the one least squares that re-bases a
    // moving picture's velocity on a new travel — here for the blend alone,
    // v · Σ d_old d_new / Σ d_new², 0 from rest; in fly_camera with the
    // camera's travel beside the map's.
    GuiMapBlend::Carry carry;
    carry.handed         = b.seated;
    carry.clock          = b.seated_clock;
    carry.share_velocity = b.seated ? b.seated_velocity : 0.0;
    const bool old_pair = carry.share_velocity != 0.0 && !b.from.empty() &&
                          !b.to.empty();
    double travel = 0.0;
    for (const WarpFrameMapSegment& p : at_start) {
        const double d_new =
            map_source_to_target(p.src_frame, live.warp_frame_map) -
            p.tgt_frame;
        const double d_old =
            old_pair ? map_source_to_target(p.src_frame, b.to) -
                           map_source_to_target(p.src_frame, b.from)
                     : 0.0;
        travel = std::max(travel, std::fabs(d_new));
        carry.n           += 1.0;
        carry.sum_new     += d_new;
        carry.sum_new_new += d_new * d_new;
        carry.sum_old     += d_old;
        carry.sum_old_new += d_old * d_new;
    }
    const double travel_px = travel / q;
    if (!(travel_px > 0.0)) return GuiMapBlendStart::NothingTravels;
    const double velocity =
        carry.sum_new_new > 0.0
            ? carry.share_velocity * carry.sum_old_new / carry.sum_new_new
            : 0.0;
    // THE LINE, judged on the live map with no blend standing
    // (judge_map_blend_line).
    judge_map_blend_line(app, live.warp_frame_map);
    b.from     = painted;
    b.to       = live.warp_frame_map;
    b.to_hash  = live.hash;
    b.tab_view = app.active_tab_view;
    b.history  = app.history_mode.active;
    // THE PACED START (canvas_scroll.h's THE PACED SHARE): the share from 0
    // on the map as shown to 1 on the live map in the time T, its pace
    // 1 / T. A RUN'S STEP THAT CHANGED THE MAP takes ONE PERIOD of the
    // system's key repeat (key_repeat_period_s, app_state.h) after the
    // LARGER of two times counted from the leg's clock: the time the ride
    // it lands on still had (nothing from rest, or over a spring's blend) —
    // a step that came before that ride ran out ends its leg one period
    // after that ride would have — and the time since the clock — a step
    // that came after it, the usual state, ends its leg one period after
    // its own instant, so the leg's pace follows that step's lateness (the
    // rule's WHAT THAT GUARANTEES). AN ACT THAT CHANGED NO MAP
    // lets the ride go on in the time it had. ITS CLOCK is the seated one,
    // the last painted frame's, so its first frame steps from the map as
    // shown; from rest it is this instant's. A time of nothing (a period
    // never sent) is no pace: the spring's start below.
    double paced_time = 0.0;
    GuiSpringClock paced_clock{};
    if (pace && run_step && act_changed_map) {
        // THE ACT'S LEG (act_run_leg, the arithmetic's one body): the ride
        // it continues is the seat's, read there.
        const GuiRunLeg leg = act_run_leg(app, 0.0, GuiSpringClock{});
        paced_time  = leg.time;
        paced_clock = leg.clock;
    } else if (pace) {
        // A RIDE THAT GOES ON, in the time it had, on the seat's clock.
        const int64_t now_ns = scroll_now_ns();
        paced_clock = GuiSpringClock{
            b.seated && b.seated_clock.last_frame_ns != 0
                ? b.seated_clock.last_frame_ns
                : now_ns,
            true};
        paced_time = b.seated_paced ? b.seated_left : 0.0;
    }
    // A START OVER A BLEND THE ACT'S ENTRY LANDED IS A HAND-OVER
    // (GuiSpring::hand_over): the picture was moving, so the seated clock is
    // kept and the first frame steps from the map as shown by the time since
    // it was painted; a start from rest (no seat, the value drag's lift) is a
    // fresh start. A PACED START is a hand-over on its own clock, its
    // velocity the pace; the spring then only carries the share
    // (step_paced_share steps it).
    const bool paced = pace && paced_time > 0.0;
    if (paced)
        b.spring.hand_over(1.0, 0.0, 1.0 / paced_time, 0.25 / travel_px,
                           paced_clock);
    else if (b.seated)
        b.spring.hand_over(1.0, 0.0, velocity, 0.25 / travel_px,
                           b.seated_clock);
    else
        b.spring.start_from(1.0, 0.0, velocity, 0.25 / travel_px);
    b.live       = true;
    b.flown      = false;
    b.paced      = paced;
    b.travel_px  = travel_px;
    b.carry      = carry;
    b.shown      = std::move(at_start);
    b.shown_hash = warp_frame_map_hash(b.shown);
    viewport.owe_camera_frame();
    return GuiMapBlendStart::Started;
}

// WHILE IT LIVES, THE DAMAGE THAT INVITES EACH FRAME (the rule's THE STEP AND
// ITS FRAMES): the waveform's area from the surface's first row, the lane's
// flags and the playhead's bar with it. Nothing at rest.
void GuiInputHandler::tick_map_blend() {
    // ITS OWN SPRING'S FRAMES ALONE: the held share's frames are the pen's
    // motions', each owing its own (hold_map_blend), and a pen at rest asks
    // none; a flown share's are the flight's (tick_camera_flight).
    const GuiMapBlend& b = app.map_blend;
    if (b.live && !b.held && !b.flown) viewport.invalidate_waveform_area();
}

namespace {
// THE HAND LETS GO OF THE SHARE (the two drags' lifts, below): the hold
// dropped WITH NO LANDING, so the displayed map stays the mix the last
// painted frame showed and a start made after it runs from the map as
// painted. Returns whether a hold stood.
bool let_go_of_map_hold(GuiMapBlend& b) {
    if (!b.live || !b.held) return false;
    b.live = false;
    b.held = false;
    b.shown.clear();
    b.shown_hash = 0;
    return true;
}
}  // namespace

// THE TEMPO DRAG'S LIFT (the declaration, input_handler.h; tempo_drag.h's
// THE LIFT): the commit, then THE HAND LETS GO OF THE SHARE — the hold
// dropped with no landing, and the blend started as any is (start_map_blend,
// from rest), from the map AS PAINTED, which is the mix the last painted
// frame showed, to the live map, the nearest cent's. Where the start's terms
// refuse (nothing travels, the system's animations are off, a page stands
// over the lanes) the live map is painted at once.
void GuiInputHandler::lift_tempo_drag() {
    tempo_drag.commit();
    GuiMapBlend& b = app.map_blend;
    if (!let_go_of_map_hold(b)) return;
    if (start_map_blend(/*act_changed_map=*/false, /*run_step=*/false) !=
        GuiMapBlendStart::Started)
        paint_live_map_at_once(viewport, b);
}

// THE VALUE DRAG'S LIFT (the declaration, input_handler.h): THE HAND LETS GO
// OF THE SHARE, THEN THE COMMIT INSIDE ONE ACT FOR THE CAMERA (architect
// 2026-12-25; canvas_scroll.h's THE CAMERA IN FLIGHT, THE PEN'S TWO ENDS
// THAT ARE ACTS, and THE MAP'S BLEND's AT THE VALUE DRAG'S LIFT). The step
// and the drag are one write with two hands (warp_tempo_write_tail's head),
// so the lift ends as Up / Down's act does: the picture glides the rest of
// the way to the live map, the nearest cent's, and a camera the commit's
// tail moved — the reseat's page to keep the focus in view where the flag
// rode the picture off the window, the kick's reclamp of a shortened song —
// rides that blend from the camera shown.
// THE HOLD IS LET GO AHEAD OF THE ACT'S ENTRY, AND WITH NO LANDING, as the
// tempo drag's lift lets go of it: the entry then seats no blend, so the
// act's end starts from THE MAP AS PAINTED (the displayed map: the mix the
// last painted frame showed where the tempo arm rode the picture in target
// view, half a cent of travel at most where the last motion's mix was
// painted; the map the drag stood frozen on otherwise) and the start is no
// hand-over, which is what lets a camera moved by ANY writer ride it
// (end_camera_act's `map_moves`: an entry that seated the held mix would
// mark the start handed, and only a marked camera would ride). THE MAP'S
// WORD DOES NOT CHANGE INSIDE THIS ACT (the motions wrote the store), so
// the blend's start answers from the two maps themselves; the tail's kicks
// only STAGE a basis, which a frame promotes; the travel is read at the
// live zoom, which no drag writes. WHAT THE ACT'S END READS: the gesture
// has ended — the commit clears app.value_drag ahead of its tail —, so no
// freeze stands and no hand holds the share. A lift that moved no map the
// picture reads starts no blend: a bound's drag, which moves no camera
// either, and a drag in source view, WHERE THE COMMIT'S TAIL MAY STILL
// CENTER THE FLAG (architect 2026-12-29: its place found off screen, a stem
// left of the window grabbed by its label): the picture is the one the act
// began on, so that camera flies by its own mark (end_camera_act's
// `by_marks`), the flight the playhead's own step off screen takes there. A
// riding drag brought back to the
// begin's cent still glides the fraction of a cent the pen held. WHERE THE HOLD WAS LET
// GO AND NO BLEND STARTED (a term refuses: the system's animations off, a
// page over the lanes), the live map is painted at once, the tempo drag's
// lift's own answer. A force-end (finalize_active_drags) runs the commit
// alone, outside this wrapper (under the close, still inside the close's own
// act), and the blend's step lands the hold at once.
void GuiInputHandler::lift_value_drag() {
    GuiMapBlend& b = app.map_blend;
    const bool held = let_go_of_map_hold(b);
    const GuiCameraAct act = begin_camera_act();
    value_drag.commit();
    end_camera_act(act);
    if (held && !b.live) paint_live_map_at_once(viewport, b);
}

// ONE FRAME (the rule's WHAT LANDS IT AT ONCE, the comparator, and THE STEP
// AND ITS FRAMES): landed where its picture no longer stands
// (map_blend_picture_left) or, a spring's share alone, the system's
// animations are off; a held share is the pen's and a flown one the
// flight's, neither stepped here; A PACED SHARE moved by its pace and landed
// at its arrival (the rule's THE PACED SHARE; step_paced_share); else the
// share stepped at the frame's own time on the default spatial pair, the
// shown map recomputed and the plate's rebuild owed on a frame that moved
// it; landed at its rest.
void GuiInputHandler::step_map_blend(int64_t frame_ns) {
    GuiMapBlend& b = app.map_blend;
    if (!b.live) return;
    if (map_blend_picture_left()) {
        land_map_blend(viewport);
        return;
    }
    // THE PEN SETS THE SHARE: no spring steps a held blend, and the system's
    // animations going off, the next term, stops a SPRING alone (the hand's
    // own motion is no animation).
    if (b.held) return;
    // (A PACED SHARE RUNS UNDER IT TOO, the hand's own motion on a held
    // key, to its cent: canvas_scroll.h's THE PACED SHARE.)
    if (!b.paced && !gui_animators_enabled()) {
        land_map_blend(viewport);
        return;
    }
    // THE FLIGHT SETS THE SHARE: its step, ahead of this one in the hook,
    // made this frame's shown map (place_camera_frame) or landed both; a
    // flown blend no flight carries has no share and lands.
    if (b.flown) {
        const GuiCameraFlight& f = app.camera_flight;
        if (!f.live || !f.carries_blend) land_map_blend(viewport);
        return;
    }
    // THE RUN PACES THE SHARE (canvas_scroll.h's THE PACED SHARE): the
    // leg's pace in place of the spring, landed at its arrival.
    if (b.paced) {
        if (step_paced_share(b.spring, camera_now_ns(frame_ns))) {
            land_map_blend(viewport);
            return;
        }
        b.shown      = blend_warp_frame_maps(b.from, b.to, b.spring.value);
        b.shown_hash = warp_frame_map_hash(b.shown);
        viewport.owe_camera_frame();
        return;
    }
    const GuiCanvasScheme& theme = canvas_scheme();
    const bool stepped = b.spring.do_frame(
        camera_now_ns(frame_ns),
        GuiSpringParams{theme.default_spatial_damping,
                        theme.default_spatial_stiffness});
    if (!b.spring.running) {
        land_map_blend(viewport);
        return;
    }
    if (!stepped) return;
    b.shown      = blend_warp_frame_maps(b.from, b.to, b.spring.value);
    b.shown_hash = warp_frame_map_hash(b.shown);
    viewport.owe_camera_frame();
}

// THE COMPARATOR'S TERMS OF EVERY BLEND — its own spring's, the hand's and
// the flight's — AND THE HELD STATE'S OWN (the rule's WHAT LANDS IT AT ONCE):
// a switch of tab, of audio view or of the history view; a play standing; a
// page over the lanes, no audio or a load; a live map that is not the one it
// runs to; and the hold with no hand holding it (map_blend_hand_holds,
// app_state.h: neither the tempo drag nor the value drag's riding arm
// stands — the force-end's commit alone, finalize_active_drags). Read each
// frame by the blend's step, and by the flight's step for a blend it carries.
bool GuiInputHandler::map_blend_picture_left() const {
    const GuiMapBlend& b = app.map_blend;
    return app.active_audio_view != 'T' || app.active_tab_view != b.tab_view ||
           app.history_mode.active != b.history ||
           app.playhead_scanner_active ||
           canvas_scroll_veiled(app, audio, keyboard_modal_editor_active()) ||
           target_view_warp_frame_map_cached(
               app, audio.sample_rate(),
               static_cast<long>(audio.total_frames()))
                   .hash != b.to_hash ||
           (b.held && !map_blend_hand_holds(app));
}

// THE START'S STANDING TERMS (the rule's WHERE IT STARTS): target view, no
// play standing, no freeze of the displayed basis, no hand holding the
// share (map_blend_hand_holds, app_state.h: the tempo drag and the value
// drag's riding arm re-warp the picture at once at every motion, under the
// hand, and are no members of the freeze beside it, so they are named here —
// an act that ends while one stands, a car console's press refused
// mid-gesture, starts nothing between a motion's write and the frame that
// paints it), no page over the lanes, and the system animates. Read by the
// start and by the put-back of a flown blend at an act's end.
bool GuiInputHandler::map_blend_may_run(bool paced) const {
    return app.active_audio_view == 'T' && !app.playhead_scanner_active &&
           !displayed_basis_frozen(app) && !map_blend_hand_holds(app) &&
           !canvas_scroll_veiled(app, audio, keyboard_modal_editor_active()) &&
           (paced || gui_animators_enabled());
}
