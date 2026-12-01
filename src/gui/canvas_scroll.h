#pragma once
// THE WAVEFORM FLINGS AND STRETCHES AT THE SONG'S ENDS LIKE A STOCK ANDROID
// LIST (architect 2026-11-29, the port to real Material 3 components: "I
// wouldn't mind letting the waveform ride with that [the stock fling]. I
// think that would make it feel more stock. The fact that we don't have
// Fling right now ... is one of those usability things that makes it feel
// counterfeit"; on the walls, "I think eventually I will want the waveform
// to stretch, and I don't care that it's a distortion. I think that's the
// point of the stretch"). THIS FILE OWNS THE RULE; its state is
// AppState::canvas_scroll, its bodies GuiInputHandler's in canvas_scroll.cpp.
//
// WHOSE NUMBERS. The velocity is Android's (VelocityTracker, in CanvasView);
// the fling's distance and duration are Android's on this device, asked once
// at the lift in CanvasView (the scroll friction and the display's density
// are inside them): the distance android.widget.OverScroller's fling ends
// at, the one a stock list's fling ends at (RecyclerView flings with it;
// architect 2026-12-01), and the duration android.widget.Scroller's for the
// same velocity, the same formula on the same inputs (OverScroller's own
// getter is hidden; CanvasView's class comment states the proof); the curve
// between
// them, the edge's spring and the stretch's picture are ports of the
// framework's own code (scroll_physics.h, stretch_mapping.h), and how a
// list feeds them is RecyclerView's, restated at each body.
//
// THE FLING IS THE PAN CONTINUED. A one-contact pan (the pen's or a
// finger's; the main page's and the history view's alike) that ends at a
// lift carrying Android's fling goes on as if the contact kept travelling:
// the song frame the pan held (TouchNavZoomState::pan_anchor_sample) is
// placed each frame at the column it stands at under the camera the pan's
// last frame settled (the held frame projected through that camera, at the
// lift's delivery) plus the curve's travel so far, through the pan's own
// placement
// (Viewport::apply_strip_drag_zoom at the standing level, the lattice kept),
// so the lattice, the walls and the follow's suspension are the live pan's.
//
// AND THE BARREL'S ZOOM IS ITS COMPANION (architect 2026-12-01: "it should
// really feel like a companion to the pan"; "We want to mimic the pan as
// much as we can"). THE CANVAS IS OURS, AND THIS IS A BORROWING RE-AXISED,
// NO STOCK BEHAVIOR: Android's fling and edge stretch are a list's, and its
// zoom gesture, ScaleGestureDetector, keeps no velocity and feeds no edge,
// so the list's kit is fed the zoom's travel. A lift
// that ends a live one-contact zoom — the pen lifting with its barrel still
// held, its seat kept as the retained anchor (TouchNavZoomState) — takes
// the very offer a pan's lift takes (the platform's velocity along x, its
// minimum-fling gate, the OverScroller's distance, the Scroller's duration),
// and the curve's travel is turned into levels at the drag's standing rate
// by the drag's own rule (nav_drag_zoom_level off the lift's level: "a flick
// that throws a list 2,000 pixels throws a zoom about 4.6 doublings ... that
// sounds about right", 2,000 device px over the tablet's 436 a level), each
// frame placed as a zoom frame places, the held song frame at its held
// column, so the fling turns about the anchor the drag zoomed about and its
// stem stands over it. A barrel let go before the tip lifts flings nothing
// (GuiCanvasScroll::zoomed). NOTHING ELSE HAS INERTIA: the pinch (a stock
// pinch has none: ScaleGestureDetector keeps no velocity; "I don't use the
// fingers at all"), the trim sweep, a marker drag, the scrubs.
//
// THE OFFER (GuiFlingOffer below): CanvasView sends the lift's numbers as
// one message placed immediately before the lift's own event in the bridge's
// ordered queue, and only where the velocity passes the platform's minimum
// fling velocity. It stands in AppState until the navigation's end takes it
// (GuiInputHandler::end_touch_nav, inside that lift's delivery: a pan's or
// the barrel zoom's) and no longer than the next first contact's down, which
// discards one no navigation took (a tap's, a sweep's): no navigation's end
// runs between a last lift and the next first down, so an offer is only ever
// taken by the lift it was read at.
//
// AT ITS FRAME'S OWN TIME. The fling and the springs are state on the loop
// thread, evaluated in the pre-paint hook at the time of the vsync whose
// frame is about to paint (GuiPlatform::painting_vsync_frame_ns; the
// scanner's rule, main.cpp's pre_paint_advance), so a frame's step is the
// curve's travel over the spacing of two vsyncs exactly, whatever ran ahead
// of the hook. While either lives the tick declares the scrolling lanes'
// damage, which is what invites each frame (tick_canvas_scroll). THE BEAT:
// the canvas presents every second refresh of the 90 Hz panel (kFrameBeat,
// platform_android.cpp), so the fling and the stretch run at 45 frames a
// second where a stock list runs at the panel's 90; accepted (architect
// 2026-11-29).
//
// WHAT ENDS A FLING, the pan's and the zoom's alike: its duration; a wall,
// or the zoom's limit (below); A TOUCH — any contact on
// the canvas's surface stops it at the down (the camera never moves under a
// contact), and a contact on the rows that scroll with the song is THE
// CATCH: its lift is no tap (a stock list swallows the click that stops a
// fling; a contact that moves is a new pan, or with the barrel held a new
// zoom about the retained anchor), and those rows are the whole
// canvas, the trim trough among them, its lines placed in the song's time
// and panning with the lanes under it (catch_canvas_scroll). The Material
// chrome's rows are views of their own: their touches never reach the
// canvas, so a key's tap neither stops nor catches a fling; ANOTHER CAMERA MOVE — a zoom, a fit, a framing, a
// switch of the tab, of Source / Target, of Warp / Phase, or into or out of
// the history view: the camera the fling last settled (its seven fields,
// GuiCanvasScroll::Fling) no longer stands, and it ends instead of
// re-seating; a page standing over the lanes (canvas_scroll_veiled); and
// FOLLOW LIT DURING A PLAY (GuiPlaybackLifecycle::toggle_follow): the lit
// edge resumes the play's follow, which the fling's next placement would
// suspend again. FOLLOW's scroll is paused while a fling lives, as it is
// under a contact (main.cpp's pre_paint_advance); after it the play's follow
// is whatever a pan leaves.
//
// THE WALLS ARE STOCK'S STRETCH (Android 12 and later). Each end of the song
// holds one edge effect (GuiEdgeStretch), `at_start` the left wall's (the
// camera at frame 0) and `at_end` the right's (the camera on
// max_viewport_start_grid), fed as RecyclerView feeds its two.
// THE BARREL'S ZOOM FEEDS THE SAME TWO (architect 2026-12-01), each by the
// pen direction that feeds it in a pan: a rightward pan past the wall pulls
// `at_start`, so the zoom's rightward travel past the deepest zoom-in
// (effective_min_zoom_level) pulls `at_start` too, and its leftward travel
// past the whole song (effective_max_zoom_level) pulls `at_end`. AN EDGE
// KNOWS WHAT FED IT: the feed is seated where the edge leaves rest (a pull
// or an absorb on a finished edge, GuiCanvasScroll::start_fed_by_zoom /
// end_fed_by_zoom), and while the edge shows ITS WALL is the camera's wall
// where a pan fed it and the zoom's limit where the zoom did; every rule
// below that says "its wall" reads that one test. The pinch feeds neither.
//   * A DRAG PAST A WALL PULLS (pullGlows): the travel the wall refused, as
//     a fraction of the waveform's width; A ZOOM PAST ITS LIMIT PULLS the
//     same way, the travel the limit refused (NavZoomStep::over_px);
//   * A DRAG OVER A STRETCH THAT SHOWS GOES TO THE STRETCH FIRST
//     (releaseHorizontalGlow), the pan's and the barrel zoom's alike, one
//     rule whichever made the stretch: the edge takes the travel, either
//     way, and only what it leaves scrolls or zooms; a stretch dragged back
//     to 0 is released, and so is one whose wall the camera has left;
//   * THE LIFT RELEASES both edges (releaseGlows), after the fling's fork:
//     over a stretch that shows, a lift whose velocity runs into the wall,
//     or whose fling would be shorter than the stretch, is ABSORBED and
//     flings nothing (shouldAbsorb); any other flings;
//   * A FLING LEAVING A STRETCH takes it down first, four times as fast as it
//     travels (consumeFlingInStretch);
//   * A FLING THAT REACHES A WALL IS ABSORBED at the curve's velocity there
//     and ends (absorbGlows; RecyclerView's ViewFlinger stops its scroller
//     where the list can scroll no further); a zoom's fling that reaches a
//     limit, the same, by the edge its direction feeds;
//   * A TOUCH CATCHES a stretch in flight (stopGlowAnimations): it holds
//     where it stands under the contact and goes back at the lift;
//   * A PINCH FRAME FINISHES BOTH EDGES (GuiInputHandler::zoom_canvas_scroll,
//     every pinch frame of a contact stream): the pinch takes none of the
//     pan's kit, and nothing of a list's stretch survives into it — the
//     stretch is gone at once (EdgeEffect.finish), not run back, so the
//     pinch's held anchor stands on an undistorted picture from its first
//     frame;
//   * AN EDGE WHOSE WALL THE CAMERA HAS LEFT IS FINISHED, whatever moved the
//     camera (a key's zoom, fit or framing over a stretch going back; for an
//     edge the zoom fed, any move of the level off its limit): the frame's
//     step finishes it before the springs are stepped, so that frame is
//     drawn plain (step_canvas_scroll). A stretch shows only at its wall.
// WITH THE WHOLE SONG IN VIEW (the camera parked at 0, on both walls) every
// drag and every fling is refused whole and goes to an edge, the start's for
// rightward travel and the end's for leftward: RecyclerView stretches a list
// too short to scroll the same way (its pulls ask only that the over-scroll
// mode is not OVER_SCROLL_NEVER).
// WITH THE SYSTEM'S ANIMATIONS OFF ("Remove animations"; architect
// 2026-11-30) no edge stretches: a pull takes nothing, a wall absorbs
// nothing and a fling stops at it, EdgeEffect's own rule
// (gui_set_animators_enabled, scroll_physics.h); the zoom's fling stops at
// its limit the same way. The fling itself still runs, the pan's and the
// zoom's, as a stock list's scroller does.
// THE PICTURE is the frame the app draws at the wall shown through HWUI's
// mapping over the rows that scroll with the song — the trim bar, the
// ruler, the marker lane and the canvas as one picture (canvas_scroll_rect;
// architect 2026-12-01, of the trim bar at the walls: "the trim doesn't
// follow it. It probably should, right? Otherwise, that's the one part
// that's untruthful": its lines stand in the song's time and pan with the
// lanes under it); the Material chrome does not scroll and does not stretch
// (GuiGlCanvas::present_frame's THE STRETCH PASS, the departure from the
// no-grid rule recorded there).
//
// INPUT DURING A STRETCH IS THE CATCH, stock's answer for a list: a contact
// landing on the stretched rows holds the stretch and acts on nothing under
// it — its lift is no tap, so none is aimed through a picture the catch
// holds stretched; a contact that moves pans (or with the barrel held
// zooms), the stretch taking its travel first. THE CATCH TESTS WHAT IS
// SHOWN: any edge whose stretch shows makes
// the contact the catch, wall or no wall — the picture last painted is
// stretched until the next frame's step finishes an edge whose wall the
// camera left, and a contact can land in between (catch_canvas_scroll).
// The hovering pen acts on nothing, and its line, a marker's hover and the
// trim bar's hovered part answer where the unstretched arithmetic puts
// them (the zones the last paint published).

#include "scroll_physics.h"

#include <cstdint>

struct AppState;
class GuiAudio;
class GuiPlatform;
class GuiPlayback;
struct GuiRect;

// THE LIFT'S FLING, AS ANDROID ANSWERED IT (CanvasView; the JNI contract's
// nativeFling line at android_bridge_glue.cpp's head): the lifting pointer's
// velocity along x (VelocityTracker, device px a second, positive
// rightward), and the fling the platform makes of it: its signed distance
// in device px (OverScroller.fling's getFinalX from 0, unbounded, as a stock
// list flings) and its duration in milliseconds (Scroller.getDuration for
// the same velocity, OverScroller's being hidden), one fling's pair
// (CanvasView's class comment says why the two classes answer as one).
struct GuiFlingOffer {
    int velocity_px_s = 0;
    int distance_px   = 0;
    int duration_ms   = 0;
};

// THE BRIDGE'S DOOR (android_bridge_glue.cpp's fling item, drained on the
// loop thread in the ordered queue): the offer handed to the platform's
// hook, GuiPlatform::deliver_fling_offer. Defined in canvas_scroll.cpp.
void canvas_fling_offer(GuiPlatform& gui, const GuiFlingOffer& offer);

// THE STATE (AppState::canvas_scroll), the loop thread's alone.
struct GuiCanvasScroll {
    // THE OFFER, standing from its message until the navigation's end (a
    // pan's or the barrel zoom's) takes it or the next first contact's down
    // discards it.
    bool          offered = false;
    GuiFlingOffer offer{};

    // THE FLING: the curve and its start, the monotonic time at which the
    // loop delivered the lift (CLOCK_MONOTONIC ns, the vsync times' clock;
    // lift_canvas_scroll); the curve's travel as of the last frame; WHICH
    // NAVIGATION IT CONTINUES (`zoom`: the barrel's zoom, else the pan); the
    // seat it carries on — for the pan the held song frame (active domain)
    // and its column, the frame projected through the camera the pan's last
    // frame settled plus the travel scrolled so far, absolute like the pan's
    // own seat so the lattice's snap never accumulates; for the zoom the held
    // song frame and its held column (the retained anchor's, re-seated only
    // where the walls refuse a placement), the level of the lift
    // (`zoom_level0`) and the travel scrolled so far (`zoom_travel`), from
    // which each frame's level is counted afresh; and the camera its last frame
    // settled, which another writer's move is told by: the pan's own five
    // (TouchNavZoomState::pan_vp .. pan_audio_view) and the two view
    // switches that keep all five, Warp / Phase (AppState::active_markers_view)
    // and the history view (AppState::HistoryMode::active), so a fling never
    // scrolls on under a lane that just changed (the head's WHAT ENDS A
    // FLING); a fling begun inside the history view keeps the bit its whole
    // life.
    struct Fling {
        bool          live = false;
        GuiFlingCurve curve{};
        int64_t       start_ns      = 0;
        double        last_position = 0.0;
        bool          zoom          = false;
        double        anchor_sample = 0.0;
        double        anchor_col    = 0.0;
        double        zoom_level0   = 0.0;
        double        zoom_travel   = 0.0;
        int64_t       vp     = 0;
        int64_t       origin = 0;
        double        level  = 0.0;
        char          tab_view   = 'A';
        char          audio_view = 'S';
        char          markers_view = 'W';
        bool          history      = false;
    } fling;

    // THE SONG'S TWO ENDS, and WHAT FED EACH (the head's THE WALLS: an edge
    // knows what fed it): true where the barrel's zoom started the edge from
    // rest, so its wall is the zoom's limit (the floor for the start's, the
    // ceiling for the end's); false where a pan or its fling did, the
    // camera's wall. Seated where the edge leaves rest, read only while it
    // is not finished.
    GuiEdgeStretch at_start{};
    GuiEdgeStretch at_end{};
    bool           start_fed_by_zoom = false;
    bool           end_fed_by_zoom   = false;

    // THE CATCH: the contact now on the glass landed on the scrolling rows
    // over a live fling or a showing stretch, so the press its lift (or its
    // down, off the pan zone) delivers is swallowed. Written at every first
    // contact's down, cleared by the swallow.
    bool caught = false;

    // THE CONTACT STREAM ZOOMED: raised by every zoom frame of the stream
    // (GuiInputHandler::zoom_canvas_scroll, apply_touch_nav_update's
    // every-zoom-frame call: a pinch's, the barrel's), lowered at every
    // first contact's down and at the stream's end. A PAN AFTER A ZOOM IN ONE
    // STREAM FLINGS NOTHING: the stream's own pan after its zoom — the barrel
    // let go a moment before the tip lifts, a pinch's survivor — seats a pan
    // whose lift carries the zoom drag's velocity, and the lift's fork
    // refuses the pan's fling here (lift_canvas_scroll). The barrel zoom's
    // own fling is no pan's: it asks the zoom's seat at the lift, which the
    // barrel's release before the lift has already cleared.
    bool zoomed = false;

    // Whether any of it is in motion or showing: the one test every tick
    // and every pre-paint of a still canvas pays.
    bool live() const {
        return fling.live || !at_start.finished() || !at_end.finished();
    }
    // THE FRAME'S STRETCH VECTOR: each edge's distance through
    // EdgeEffect's damping, the start's positive and the end's negative,
    // added as RenderNode.stretch merges two effects on one node.
    double stretch_vector() const {
        return gui_stretch_vector(at_start.distance) -
               gui_stretch_vector(at_end.distance);
    }
};

// A FLING'S END, every one (the head's WHAT ENDS A FLING): the bit down and,
// during a play, the playback predictor re-anchored once, as the pan's own
// end re-anchors it (end_touch_nav: the fling's frames are mid-gesture
// placements, which skip the resync). Nothing where no fling lives. Defined
// in canvas_scroll.cpp; its one caller outside it is FOLLOW's lit edge
// (GuiPlaybackLifecycle::toggle_follow).
void end_canvas_fling(GuiCanvasScroll& cs, GuiPlayback& playback);

// THE ROWS THAT SCROLL WITH THE SONG, in surface px: from the trim lane's
// first row, the surface's first, through the canvas's last, on the
// waveform area's columns (the panel's whole width) — the whole canvas
// column, the stretch's rect, the rect a contact catches on and the size its
// edges measure pulls against (its width). Empty where the canvas has no
// room.
GuiRect canvas_scroll_rect(const AppState& app);

// A PAGE STANDS OVER THOSE ROWS, or there is nothing to scroll: the states in
// which a pan frame navigates nothing (apply_touch_nav_update's state
// refusal, less the live pointer gesture, which is no page). Under them a
// fling ends and a stretch is finished at once: the frame's picture over the
// rect is then another surface's, not the lanes'. `editor` is the handler's
// keyboard_modal_editor_active.
bool canvas_scroll_veiled(const AppState& app, const GuiAudio& audio,
                          bool editor);
