#include "canvas_scroll.h"

#include "app_state.h"
#include "audio.h"
#include "canvas_sink.h"          // gui_canvas_frame, the frame's stretch
#include "input_handler.h"
#include "platform.h"
#include "viewport.h"
#include "warp_frame_map_view.h"  // painter_samples_per_pixel, nearest_viewport_grid_point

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

} // namespace

// A FLING'S END (the rule at its declaration, canvas_scroll.h).
void end_canvas_fling(GuiCanvasScroll& cs, GuiPlayback& playback) {
    if (!cs.fling.live) return;
    cs.fling.live = false;
    if (playback.is_playing()) playback.resync_predictor();
}

void canvas_fling_offer(GuiPlatform& gui, const GuiFlingOffer& offer) {
    gui.deliver_fling_offer(offer.velocity_px_s, offer.distance_px,
                            offer.duration_ms);
}

GuiRect canvas_scroll_rect(const AppState& app) {
    const GuiRect wf    = waveform_area(app);
    const GuiRect ruler = top_ruler_row_area(app);
    if (wf.w <= 0 || wf.h <= 0 || ruler.y >= wf.y + wf.h)
        return GuiRect{0, 0, 0, 0};
    return GuiRect{wf.x, ruler.y, wf.w, wf.y + wf.h - ruler.y};
}

bool canvas_scroll_veiled(const AppState& app, const GuiAudio& audio,
                          bool editor) {
    return app.prompt.active || app.batch_progress.active ||
           folder_overlay_stands(app) || score_viewer_stands(app) || editor ||
           app.loading || audio.total_frames() <= 0;
}

// THE OFFER, STORED (the platform's hook; canvas_scroll.h's THE OFFER): it
// stands until the pan's end takes it or the next first down discards it.
void GuiInputHandler::note_fling_offer(const GuiFlingOffer& offer) {
    app.canvas_scroll.offered = true;
    app.canvas_scroll.offer   = offer;
}

// EVERY FIRST CONTACT'S DOWN, at `at`, ahead of anything that down delivers
// (the pan-zone query's hook, main.cpp: the platform's one call at each
// first down). An offer no pan took dies here. A LIVE FLING ENDS, wherever
// on the surface the contact landed, where its last frame put it (ON SCREEN
// IS AS PAINTED): the camera never moves under a contact, the rule the
// follow scroll's pause keeps (main.cpp's pre_paint_advance). AND A CONTACT
// ON THE ROWS THAT SCROLL WITH THE SONG IS THE CATCH (RecyclerView's
// ACTION_DOWN: `stopGlowAnimations(e) || mScrollState == SCROLL_STATE_SETTLING`
// makes the touch a drag and no click): each edge whose stretch shows at
// its wall takes a pull of 0, which holds it where it stands, and where the
// contact stopped a fling OR ANY EDGE'S STRETCH SHOWS the press it delivers
// is swallowed (swallow_caught_press). THE SWALLOW TESTS WHAT IS SHOWN
// (canvas_scroll.h's INPUT DURING A STRETCH): an edge whose wall the camera
// has left since the last frame (a key's camera move over a stretch going
// back) is not held, RecyclerView's canScrollHorizontally term, and the next
// frame's step finishes it; but the picture under the contact is still
// stretched, so the contact aims at nothing either. A CONTACT OFF THOSE ROWS,
// ON THE TRIM TROUGH, is another surface's, as a toolbar is beside a stock
// list: its press acts, and a stretch in flight runs on (the Material
// chrome's touches never reach here at all). Nothing on screen changes at the catch,
// so it declares no damage: a held spring simply stops being stepped.
void GuiInputHandler::catch_canvas_scroll(const GuiPointerPlace& at) {
    GuiCanvasScroll& cs = app.canvas_scroll;
    cs.offered = false;
    cs.caught  = false;
    cs.zoomed  = false;
    if (!cs.live()) return;
    const bool on_lanes = rect_contains(canvas_scroll_rect(app), at.x, at.y);
    const bool shows =
        cs.at_start.distance != 0.0 || cs.at_end.distance != 0.0;
    if (on_lanes && cs.at_start.distance != 0.0 && camera_at_start(app))
        (void)cs.at_start.pull_by(0.0);
    if (on_lanes && cs.at_end.distance != 0.0 && camera_at_end(app, audio))
        (void)cs.at_end.pull_by(0.0);
    cs.caught = on_lanes && (cs.fling.live || shows);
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
// (RecyclerView.releaseHorizontalGlow; the pan arm's call, ahead of its
// placement): `dx` the contact's travel this frame in device px, positive
// rightward; returns the part left for the pan to scroll, `dx` itself where
// no stretch shows. A rightward drag runs into the start edge's wall (the
// camera on frame 0), a leftward one into the end edge's; an edge whose wall
// the camera no longer stands on is released instead and takes nothing. The
// edge's change is the picture's, so it declares the lanes' damage (the
// pan's own placement may be a no-op at the wall).
double GuiInputHandler::stretch_takes_pan_travel(double dx) {
    GuiCanvasScroll& cs = app.canvas_scroll;
    if (cs.at_start.distance == 0.0 && cs.at_end.distance == 0.0) return dx;
    const double size = static_cast<double>(canvas_scroll_rect(app).w);
    if (!(size > 0.0)) return dx;
    const int64_t now = scroll_now_ns();
    double left = dx;
    if (cs.at_start.distance != 0.0) {
        if (!camera_at_start(app)) cs.at_start.release(now);
        else left = edge_takes_drag(cs.at_start, dx, size, now);
    } else {
        if (!camera_at_end(app, audio)) cs.at_end.release(now);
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
    if (over > 0.0) (void)cs.at_start.pull_by(over / size);
    else            (void)cs.at_end.pull_by(-over / size);
    viewport.invalidate_waveform_area();
}

// A ZOOM FRAME (apply_touch_nav_update's every-zoom-frame call, a pinch's or
// the barrel's, refused or applied): the stream is marked zoomed, so its lift
// flings nothing (GuiCanvasScroll::zoomed), and BOTH EDGES ARE FINISHED
// (canvas_scroll.h's THE WALLS: a zoom is no scroll). FINISHED, NOT RELEASED:
// a released spring would run back over the zoom's frames, distorting the
// picture about the zoom's held anchor and its stem while they must stand
// still, and a list has no zoom whose stock answer could say otherwise; the
// framework's own immediate end is EdgeEffect.finish. A stretch that showed
// owes the lanes' damage, so the next frame is drawn plain even where this
// frame's zoom was refused and placed nothing. A fling needs no end here:
// the contact's down ended it.
void GuiInputHandler::zoom_canvas_scroll() {
    GuiCanvasScroll& cs = app.canvas_scroll;
    cs.zoomed = true;
    if (cs.at_start.finished() && cs.at_end.finished()) return;
    cs.at_start.finish();
    cs.at_end.finish();
    viewport.invalidate_waveform_area();
}

// THE NAVIGATION'S END (end_touch_nav's call, every end: a lift, a cancel,
// focus loss). THE FLING'S FORK FIRST, only where a pan stood at the end
// (`pan_live`, the pan's seat) and its lift brought an offer, AND NO FRAME OF
// THIS CONTACT STREAM ZOOMED (GuiCanvasScroll::zoomed: a zoom never ends in a
// fling, the pan that follows it in the same stream included; the stream's
// mark is lowered here)
// (RecyclerView.fling: "Flinging while the edge effect is active should
// affect the edge effect, not scrolling"): over an edge whose stretch shows,
// a lift the edge absorbs (gui_stretch_absorbs_lift) goes to its spring and
// nothing flings; every other lift FLINGS — the curve from the platform's
// distance and duration, started now (the lift's delivery on the loop, not
// the event's own time), carrying the pan's held frame from the column it
// stands at (projected through the camera the pan's last frame settled).
// THEN BOTH EDGES ARE RELEASED (releaseGlows): a stretch still
// held starts back from rest; one just absorbed, or one a fling will take
// down, is left to its own road. Under a page no fling starts.
void GuiInputHandler::lift_canvas_scroll(bool pan_live,
                                         double pan_anchor_sample) {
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
    if (pan_live && offered && !zoomed && offer.duration_ms > 0 &&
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
            f.anchor_sample = pan_anchor_sample;
            f.anchor_col    =
                (pan_anchor_sample -
                 static_cast<double>(app.viewport_start_sample)) / q;
            record_fling_camera(f, app);
        }
    }
    cs.at_start.release(now);
    cs.at_end.release(now);
    if (cs.live()) viewport.invalidate_waveform_area();
}

// THE TICK'S HALF, one bool on a still canvas. (1) A PAGE OVER THE LANES ends
// it all at once (canvas_scroll_veiled): the fling ends, both edges are
// finished, and the lanes' damage brings the unstretched frame. (2) A HELD
// STRETCH NO PAN HOLDS IS RELEASED: no contact is down — the catching
// contact that lifted as a tap ran no navigation end, and a fling another
// camera move ended may leave the edge it was taking down held — or the
// contact that is down drives a pointer gesture, which is no pan (a sweep
// the catching contact began under TRIM or ADD SEL, whose bound the
// unstretched arithmetic places; a press on the trim trough during a fling
// that was taking a stretch down). A live pan is never such a gesture (its
// frames are refused while one is live, apply_touch_nav_update's state
// refusal), and a catching contact's own press arms nothing
// (swallow_caught_press), so a stretch held still under it stays held. The
// lift's own release is lift_canvas_scroll's, this is every other road's,
// within one tick of it.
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
        cs.at_start.release(now);
        cs.at_end.release(now);
    }
    if (cs.fling.live ||
        cs.at_start.state == GuiEdgeStretch::State::Recede ||
        cs.at_end.state == GuiEdgeStretch::State::Recede)
        viewport.invalidate_waveform_area();
}

// THE FRAME'S HALF (the pre-paint hook, ahead of the scanner's advance and
// the follow scroll): the fling and the two springs stepped to `frame_ns`,
// the time of the vsync whose frame is about to paint (0 where the paint is
// no due vsync's: then now), and THE FRAME'S STRETCH written for the GL
// canvas (GuiCanvasDrawList::stretch) — the vector 0 on every frame with
// nothing live, which is the whole of a still canvas's cost here.
// THE FLING'S STEP, RecyclerView's ViewFlinger.run in the canvas's terms:
//   * ANOTHER CAMERA MOVE ENDS IT: the camera its last frame settled no
//     longer stands, so it ends without placing anything;
//   * the curve's travel since the last frame; A FLING LEAVING A STRETCH
//     takes it down first (gui_fling_destretch on the edge the travel runs
//     away from), and what is left scrolls: the held frame placed at its
//     column plus that travel, through the pan's own placement at the
//     standing level, the lattice kept (Viewport::apply_strip_drag_zoom,
//     never final);
//   * A WALL THAT REFUSED THE PLACEMENT ABSORBS THE FLING AND ENDS IT
//     (absorbGlows: the edge takes the curve's speed at this frame's time,
//     where it is at rest; the scroller is stopped where the list can scroll
//     no further);
//   * else the camera is recorded, and the fling ends at its duration.
// THEN AN EDGE WHOSE WALL THE CAMERA HAS LEFT IS FINISHED (canvas_scroll.h's
// THE WALLS; the walls camera_at_start / camera_at_end, the catch's own),
// whatever moved the camera since the last frame — a key's zoom, fit or
// framing over a stretch going back, a held edge under a contact whose camera
// another writer moved — and the lanes' damage declared, so THIS frame is
// drawn plain (the hook runs before the damage list is read). The fling's
// own travel never leaves a wall with its edge showing: it takes the stretch
// down first and finishes the edge it empties (gui_fling_destretch).
// THEN THE SPRINGS (EdgeEffect.draw's step), after the fling as the
// framework draws after it scrolls: an edge absorbed this frame starts from
// this frame's time and shows nothing until the next.
void GuiInputHandler::step_canvas_scroll(int64_t frame_ns) {
    GuiCanvasScroll& cs = app.canvas_scroll;
    GuiCanvasDrawList::Stretch& shown = gui_canvas_frame().stretch;
    if (!cs.live()) {
        shown.vector = 0.0f;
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
            if (travel != 0.0) {
                f.anchor_col += travel;
                viewport.apply_strip_drag_zoom(app.zoom_level, f.anchor_sample,
                                               f.anchor_col, /*final=*/false,
                                               ViewportLattice::Keep);
                const double over = wall_overshoot_px(
                    app, audio, f.anchor_sample, f.anchor_col);
                if (over != 0.0) {
                    GuiEdgeStretch& edge =
                        over > 0.0 ? cs.at_start : cs.at_end;
                    if (edge.finished())
                        edge.absorb(std::fabs(f.curve.velocity_at(t)), now);
                    walled = true;
                }
            }
            if (walled || t >= f.curve.duration_s)
                end_canvas_fling(cs, playback);
            else
                record_fling_camera(f, app);
        }
    }
    if (!cs.at_start.finished() && !camera_at_start(app)) {
        cs.at_start.finish();
        viewport.invalidate_waveform_area();
    }
    if (!cs.at_end.finished() && !camera_at_end(app, audio)) {
        cs.at_end.finish();
        viewport.invalidate_waveform_area();
    }
    cs.at_start.step(now, size);
    cs.at_end.step(now, size);
    shown.rect   = rect;
    shown.vector = static_cast<float>(cs.stretch_vector());
}
