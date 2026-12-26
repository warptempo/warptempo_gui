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
// the canvas presents one beat of the device's refreshes of the working
// panel (g_frame_beat, platform_android.cpp, the rule and its reason;
// three, the safe beat), so on the 90 Hz panel the fling and the stretch
// run at 30 frames a second, or 45 at two, where a stock list runs at the
// panel's own rate; accepted
// (architect 2026-11-29, the fling on the canvas's one beat; that beat the
// device's `frame_beat`, architect 2026-12-04).
//
// WHAT ENDS A FLING, the pan's and the zoom's alike: its duration; a wall,
// or the zoom's limit (below); A TOUCH — any contact on
// the canvas's surface stops it at the down (the camera never moves under a
// contact; its one exception is the double-tap drop's own flight, THE
// CAMERA IN FLIGHT's THE PEN'S TWO ENDS THAT ARE ACTS), and a contact on the
// rows that scroll with the song is THE
// CATCH: its lift is no tap (a stock list swallows the click that stops a
// fling; a contact that moves is a new pan, or with the barrel held a new
// zoom about the retained anchor), and those rows are the whole
// canvas column, the lane among them (catch_canvas_scroll). The Material
// chrome's rows are views of their own: their touches never reach the
// canvas, so a key's tap neither stops nor catches a fling; ANOTHER CAMERA MOVE — a zoom, a framing, a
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
// THE BARREL'S ZOOM FEEDS THE SAME TWO OBJECTS (architect 2026-12-01), each
// by the pen direction that feeds it in a pan: a rightward pan past the wall
// pulls `at_start`, so the zoom's rightward travel past the deepest zoom-in
// (effective_min_zoom_level) pulls `at_start` too, and its leftward travel
// past the whole song (effective_max_zoom_level) pulls `at_end`. So each
// object is one end's record for a pan and one limit's for a zoom: past the
// deepest zoom-in the give lives in the start's, past the whole song in the
// end's. AN EDGE KNOWS WHAT FED IT: the feed is seated where the edge leaves
// rest (a pull or an absorb on a finished edge, GuiCanvasScroll::
// start_fed_by_zoom / end_fed_by_zoom), and while the edge shows ITS WALL is
// the camera's wall where a pan fed it and the zoom's limit where the zoom
// did; every rule below that says "its wall" reads that one test. The pinch
// feeds neither.
// A PAN'S WALL STRETCHES AT THE WALL; A ZOOM'S LIMIT GIVES ABOUT THE STEM
// (architect 2026-12-03, on his glass of the barrel at the deepest zoom-in:
// "it shhould anchor on the zoom stem, using the wall only when user is at
// 0/eof"; to the one rule for both limits, the barrel's drag, its fling and a
// key's flight alike, "yes"). THE PHYSICS BELOW IS ONE for both feeds — what
// pulls, absorbs, releases, catches and finishes an edge —; ONLY THE PICTURE
// OF A ZOOM-FED EDGE IS ITS OWN: THE LIMIT'S PICTURE SLIGHTLY OVER-ZOOMED
// ABOUT A PIVOT, a uniform horizontal scale of the scrolling rows about the
// pivot's x, MAGNIFIED past the deepest zoom-in by the factor 1 + v and SHRUNK
// past the whole song by 1 / (1 + v), v the edge's distance through
// EdgeEffect's damping (gui_stretch_vector, the stretch's own strength, about
// 0.032 at its greatest; the expression gui_give_scale, stretch_mapping.h),
// going back about the same pivot as the edge recedes. THE PIVOT
// (GuiCanvasScroll::start_pivot / end_pivot) is seated with the feed and held
// until the edge is at rest: for the barrel's drag and its fling THE ZOOM
// ANCHOR'S STEM AS PAINTED (the anchor the drag holds and the fling keeps),
// following it frame by frame while the drag still feeds the edge, and from
// the lift on (the release's spring, a catch held) the last place it had;
// for a key's flight past a zoom limit THE PIVOT ITS PATH ZOOMS ABOUT (THE
// CAMERA IN FLIGHT, 2: its fixed point held to the rows' span). THE CANVAS IS
// OURS AND THIS IS A BORROWING: the strength curve is Android's, the pivot
// and the uniform scale ours — EdgeEffect is a scroll's edge, and the
// platform has no give for a scale's limit (a line of stock_deviations.md).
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
//   * A KEY'S CAMERA IN FLIGHT PAST A WALL OR A LIMIT HOLDS THAT EDGE AT ITS
//     OVERSHOOT (THE CAMERA IN FLIGHT, 3, below), the start's wall and the
//     deepest zoom-in the start's edge, the end's wall and the whole song
//     the end's, the edge the flight's alone until the flight lets it go;
//   * A PINCH FRAME FINISHES BOTH EDGES (GuiInputHandler::zoom_canvas_scroll,
//     every pinch frame of a contact stream): the pinch takes none of the
//     pan's kit, and nothing of a list's stretch survives into it — the
//     stretch is gone at once (EdgeEffect.finish), not run back, so the
//     pinch's held anchor stands on an undistorted picture from its first
//     frame;
//   * AN EDGE WHOSE WALL THE CAMERA HAS LEFT IS FINISHED, whatever moved the
//     camera (a key's zoom or framing over a stretch going back; for an
//     edge the zoom fed, any move of the level off its limit): the frame's
//     step finishes it before the springs are stepped, so that frame is
//     drawn plain (step_canvas_scroll). A stretch shows only at its wall
//     (an edge a key's flight feeds stands at its wall by construction, the
//     camera shown being the clamped one, and the step passes it by).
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
// mapping over the rows that scroll with the song — the lane, its ruler and
// its flags, and the canvas, the trim's scrim on it, as one picture (canvas_scroll_rect; architect 2026-12-01, of the trim at the
// walls: "the trim doesn't follow it. It probably should, right? Otherwise,
// that's the one part that's untruthful": it stands in the song's time and
// pans with the lanes); A GIVE'S FRAME is the frame the app draws at the
// limit shown through the give's scale over the same rows, a place the
// shrunk picture leaves (its two margins) the plain ground of its row — the
// lane's tone over the lane's rows, the waveform's ground under them, the
// slide's gap's rule along x (stretch_mapping.h's THE GIVE); A FRAME WITH A
// PAN'S STRETCH ON ONE EDGE AND A ZOOM'S GIVE ON THE OTHER (plain use hardly
// builds it) shows both, composed in the one pass, the stretch's place
// through the give; the Material chrome does not scroll and does not stretch
// (GuiGlCanvas::present_frame's THE STRETCH PASS, the departure from the
// no-grid rule recorded there, a give's frame among the stretch's).
//
// INPUT DURING A STRETCH, OR A GIVE, IS THE CATCH, stock's answer for a list
// (one rule for both pictures, the edges being one): a contact
// landing on the stretched rows holds the stretch and acts on nothing under
// it — its lift is no tap, so none is aimed through a picture the catch
// holds stretched; a contact that moves pans (or with the barrel held
// zooms), the stretch taking its travel first. THE CATCH TESTS WHAT IS
// SHOWN: any edge whose stretch shows makes
// the contact the catch, wall or no wall — the picture last painted is
// stretched until the next frame's step finishes an edge whose wall the
// camera left, and a contact can land in between (catch_canvas_scroll).
// The hovering pen acts on nothing, and its line and a marker's hover
// answer where the unstretched arithmetic puts them (the stash the last
// paint published).

#include "scroll_physics.h"
#include "spring_physics.h"   // GuiSpring (GuiCameraFlight)
#include "warp_frame_map.h"   // WarpFrameMapSegment (GuiMapBlend)

#include <cstdint>
#include <optional>
#include <vector>

// WHAT THE MAP'S BLEND'S START ANSWERS (GuiInputHandler::start_map_blend; THE
// MAP'S BLEND, WHERE IT STARTS, below): STARTED, the blend runs; NOTHING
// TRAVELS, every term of the start holds and the two maps place every
// instant alike (one word, or two words and no travel: the picture is the
// one painted — A COLD DISPLAYED MAP AMONG THEM: the map as painted reads
// live there, act_painted_target_map, so the two words are one); REFUSED, a
// term of the start fails (another view, a play, a freeze, a tempo drag, a
// page over the lanes, "Remove animations", a live map that did not build).
// In the last two the blend is not started and nothing is written.
enum class GuiMapBlendStart : uint8_t { Started, NothingTravels, Refused };

// WHAT AN ACT'S END LEARNED OF ITS MAP (GuiInputHandler::settle_map_blend,
// read by end_camera_act for the camera's answer): whether the act CHANGED
// the map (its word at the act's two ends), whether the picture's terms of a
// start STOOD (no slide, and the tab, the audio view and the
// history view's bit as the act began), and the start's own answer, REFUSED
// where it was not asked.
struct GuiMapSettle {
    bool             changed = false;
    bool             stood   = false;
    GuiMapBlendStart start   = GuiMapBlendStart::Refused;
};

struct AppState;
struct Viewport;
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
    // AND WHETHER A KEY'S CAMERA IN FLIGHT FEEDS IT (THE CAMERA IN FLIGHT,
    // 3): true while the flight's overshoot past that edge's wall drives its
    // distance, the flight's frame holding the distance to the overshoot. An
    // edge so fed is the flight's alone — the tick's release and the frame
    // step's wall-left finish pass it by — until the flight lets it go:
    // finished with a landing, or handed to the stock road where a contact
    // stops the flight or another writer overtakes it. Raised by the flight's
    // feed, lowered by those two and by every other feed that starts the edge
    // from rest (seat_edge_feed, canvas_scroll.cpp).
    bool           start_fed_by_flight = false;
    bool           end_fed_by_flight   = false;
    // THE GIVE'S PIVOT OF AN EDGE A ZOOM FED (the head's THE WALLS, A ZOOM'S
    // LIMIT GIVES ABOUT THE STEM): the place the picture scales about, in
    // device px from the scrolling rows' left edge (canvas_scroll_rect; the
    // waveform's own left edge), a real number. SEATED WITH THE FEED, where
    // the edge leaves rest beside the zoom's mark (seat_edge_feed,
    // feed_flight_edge, canvas_scroll.cpp): the zoom anchor's stem as painted
    // for the barrel's drag and its fling, the pivot a key's flight zooms
    // about (THE CAMERA IN FLIGHT, 2); HELD UNTIL THE EDGE IS AT REST, read
    // only while it shows and its zoom mark stands. `*_pivot_follows`: the
    // barrel's drag that seated it still feeds it, so the pivot follows the
    // anchor's painted place frame by frame (step_canvas_scroll), lowered at
    // that navigation's end (lift_canvas_scroll) and by every seat; from then
    // on it is the last place it had.
    double         start_pivot         = 0.0;
    double         end_pivot           = 0.0;
    bool           start_pivot_follows = false;
    bool           end_pivot_follows   = false;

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
    // THE FRAME'S STRETCH VECTOR, OF THE EDGES A PAN FED: each edge's
    // distance through EdgeEffect's damping, the start's positive and the
    // end's negative, added as RenderNode.stretch merges two effects on one
    // node; an edge a zoom fed adds nothing here (give_vector).
    double stretch_vector() const {
        return (start_fed_by_zoom ? 0.0 : gui_stretch_vector(at_start.distance)) -
               (end_fed_by_zoom ? 0.0 : gui_stretch_vector(at_end.distance));
    }
    // THE FRAME'S GIVE, OF THE EDGES A ZOOM FED (the head's THE WALLS): the
    // same damped vector, merged the same way, positive past the deepest
    // zoom-in and negative past the whole song (its factor gui_give_scale,
    // stretch_mapping.h).
    double give_vector() const {
        return (start_fed_by_zoom ? gui_stretch_vector(at_start.distance) : 0.0) -
               (end_fed_by_zoom ? gui_stretch_vector(at_end.distance) : 0.0);
    }
    // AND ITS PIVOT: the zoom-fed edge's own; where both edges are zoom-fed
    // and show (a song whose two zoom limits meet), the pivot of the one that
    // shows the more.
    double give_pivot() const {
        if (start_fed_by_zoom && end_fed_by_zoom)
            return at_start.distance >= at_end.distance ? start_pivot
                                                        : end_pivot;
        return start_fed_by_zoom ? start_pivot : end_pivot;
    }
};

// A FLING'S END, every one (the head's WHAT ENDS A FLING): the bit down and,
// during a play, the playback predictor re-anchored once, as the pan's own
// end re-anchors it (end_touch_nav: the fling's frames are mid-gesture
// placements, which skip the resync). Nothing where no fling lives. Defined
// in canvas_scroll.cpp; its one caller outside it is FOLLOW's lit edge
// (GuiPlaybackLifecycle::toggle_follow).
void end_canvas_fling(GuiCanvasScroll& cs, GuiPlayback& playback);

// THE ROWS THAT SCROLL WITH THE SONG, in surface px: from the lane's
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

// =========================================================================
// THE CAMERA IN FLIGHT — A KEY'S CAMERA MOVE RUNS TO ITS LANDING ON THE
// THEME'S DEFAULT SPATIAL SPRING (architect 2026-12-03, on his glass with the
// canvas redrawn: "we should also add animations for fit, center, next/prev
// marker and other similar moves"; "use material specs for the animation
// overshoot"; and his rule for motion, "In general, we want to animate
// because that's what Expressive Material 3 does. We only don't animate where
// Material 3 would also not animate"; and 2026-12-04, the theme's motion
// scheme Material's Standard, "adopt standard everywhere",
// apk/res/values/hover.xml's Base.Theme.Warptempo). THE RULE'S ONE
// STATEMENT; its state GuiCameraFlight below (AppState::camera_flight), its
// bodies GuiInputHandler's in canvas_scroll.cpp.
//
// THE CANVAS IS OURS AND BORROWS: Material moves a position on its spatial
// spring (the Motion "How it works" page, read: "Spatial spring tokens are
// used for animations that move something on screen, for example the x and y
// position"), and the canvas's camera is a position Material has no
// component for. THE SPEED IS THE SPEC'S TABLE (the same page's "Speed", read
// 2026-12-03: "Most motion should use the default speed"; default spatial,
// "Animations that partially cover the screen, such as bottom sheet and
// expanded navigation rail"): the canvas covers the screen between the two
// rows of keys, so the pair is motionSpringDefaultSpatial, the waveform's
// grow's (canvas_scheme()'s default_spatial_damping and _stiffness, read
// from the theme, gui_theme.h; CanvasScheme.send states the Standard pair
// and its arithmetic: the camera crosses its landing once and comes back, a
// small share of the travel past it at its crest).
//
// WHICH MOVES. THE MOVES A KEY MAKES OVER THE SAME PICTURE: an act of the
// chrome's commands (GuiInputHandler::on_ui_command — every key, its hold, a
// menu's item, a question's answer, a page's row and act; the end of a held
// key's run is none, main.cpp's hook), of the car's
// buttons (the media hook) or of the platform's close is ONE ACT
// (begin_camera_act / end_camera_act, main.cpp's hooks) — AND SO ARE THE
// PEN'S TWO ENDS THAT ARE ACTS, below —, and its camera FLIES
// where, at the act's end, all of these hold:
//   * AN ANIMATED WRITER RAN (GuiCameraFlight::animated_write, raised by the
//     landing owners that land a subject: Viewport::land_subject — the walk,
//     the restore (a Load in Place's landing among it), the drop's
//     landing, the skips' (Go to Start and Go to End, whose camera is the
//     walk's, architect 2026-12-18) —, center_viewport_on_playhead — `c` —,
//     the reseat's keep-visible
//     edge-align — a step that pages —, apply_zoom_change — `c` —,
//     apply_zoom_to_start — the span framer: a
//     preset's apply, a group restore's zoom-out — and A MOVING FLAG'S
//     HELD COLUMN, Viewport::hold_subject_column_after_nudge asked to fly by
//     the marker nudge and by the undo / redo singleton restore of the
//     marker the playhead stood on (Undo::restored_focus_stood; the rule at
//     AppState::camera_hold) whose focus the step moves (architect
//     2026-12-04, of the nudge under the hold:
//     "It's the waveform that's sliding behind": the picture scrolls under
//     the marker, its flag, stem and line standing in their column on this
//     flight's share, render.h's FlagWidthMotions, A MOVE);
//   * AND NO AT-ONCE ONE (GuiCameraFlight::at_once_write: THE PLAYHEAD'S
//     HELD COLUMN, Viewport::hold_subject_column_after_nudge for the
//     waveform lane's playhead step, the drop's seat and a singleton
//     restore of the marker the playhead stood on that moved no flag (the
//     restore holds the column for that marker alone, architect 2026-12-25,
//     AppState::camera_hold; landing on any other it takes the landing
//     owner's Restore, an animated writer) — the subject is the playhead
//     alone, which never slides (render.h's THE PLAYHEAD IS THE SLIDER'S
//     HANDLE), and never leaves its column, so nothing travels —;
//     playback's cameras, the
//     launch's centering and FOLLOW's scroll, center_off_screen_launch and
//     follow_scanner — the picture follows the scanner —; the gesture's own
//     road, apply_strip_drag_zoom; and THE RENDER PLAYER'S LOAD IN PLACE,
//     load_render_entry_in_place, whose page's leaving is its one motion — a
//     Load in Place's camera is a redo's of its entry,
//     Undo::land_load_in_place, and the history view's two change the
//     picture, below);
//   * THE PICTURE IS THE SAME (GuiCameraPicture: the tab, the audio view, the
//     history view's bit, the live domain's total and, in target view, the
//     time map's hash — what the camera travels over is what it left: a
//     switch of the tab, of the audio view or of the history view's bit and
//     a piece's load move the camera at once; a switch of the Warp / Phase
//     Reset column is no change of it, THE LADDER below; AND A MAP THE ACT
//     WROTE UNDER WHICH NOTHING TRAVELS IS THE SAME PICTURE, every instant
//     standing where it was painted: the blend's start says so,
//     GuiMapBlendStart::NothingTravels);
//   * NO PAGE OF THE CHROME STANDS OVER THE LANES (canvas_scroll_veiled);
//   * AND THE SYSTEM'S ANIMATIONS ARE ON (gui_animators_enabled, the rule of
//     every spring of the canvas).
// Else the act's camera stands at once. AND WHERE THE ACT'S MAP MOVES, THE
// CAMERA RIDES ITS BLEND, WHATEVER WRITER MOVED IT AND WHATEVER ITS MARK (THE
// LADDER's THE CAMERA RIDES THE BLEND, below): the two marks are this list's
// alone, read where the picture is the same. EVERYTHING UNDER
// THE HAND IS ITS OWN MOTION and passes no act: the pan, the pinch, the
// barrel's zoom, their fling and stretch. A launch's camera is its centering
// or FOLLOW's scroll, at once by its mark.
//   THE PEN'S TWO ENDS THAT ARE ACTS (architect 2026-12-25; each body opens
// and closes the bracket itself, begin_camera_act / end_camera_act, the
// pointer's hooks carrying none): THE VALUE DRAG'S LIFT
// (GuiInputHandler::lift_value_drag; his word 2026-12-25, of its re-land
// paging: "that is a real use case, so good that it's fixed") — its commit's
// tail is the tempo step's with the other hand, and the contact has left —,
// and THE EMPTY STRIP'S DOUBLE-TAP DROP
// (GuiInputHandler::create_marker_at_empty_lane, at the second tap's
// press; put to him: "The double tap's drop jumps the picture under the
// pen ... I recommend it flies. The cost in rules is that the camera would
// move during the last moment of a contact; nothing is armed after that
// tap, so nothing can be mis-aimed."; his word: "Number 3, I agree."), in
// both audio views: its camera is the drop's seat's, the walk's centering
// of the new marker at the working zoom (Viewport::seat_playhead_on_drop,
// land_subject), an animated writer. THE DROP'S FLIGHT IS THE ONE CAMERA
// THAT MOVES UNDER A CONTACT, and the rule it departs from (WHAT ENDS A
// FLING, at this file's head: the camera never moves under a contact; 5,
// below) guards nothing here. That rule keeps the picture still under a
// press that will be converted through the camera at a later moment (a
// pending click's column at its lift, a drag's every motion); THIS PRESS
// SPENDS ITSELF ON THE CREATE AND ARMS NOTHING, so no later event of its
// contact is converted at all: its motion is dead (on_button_press's lane
// arm), the lane is off the navigation surface, so the contact pans and
// zooms nothing (touch_point_in_pan_zone), and its lift delivers no act.
// The flight therefore runs on under a pen that stays down or moves, to its
// rest. THE CATCH IS A FIRST CONTACT'S DOWN ALONE (catch_canvas_scroll):
// the next contact stops this flight where it stands as it stops any, and a
// second finger landing beside the pen is no first contact — a pinch it
// makes writes the camera, and the flight ends where that writer left it
// (camera_flight_overtaken). The first tap of the pair and every other
// press of the pointer fly nothing: a tap's placement moves no camera, and
// a marker drag's commit and the tempo drag's lift stand at once.
//
// THE LADDER — WHERE TWO MOTIONS OF ONE ACT MEET: A SLIDE OF THE CANVAS
// COLUMN IS OVER EVERYTHING, AND EVERY OTHER MOTION OF THE ACT RUNS, COMBINED
// (architect 2026-12-04, the rule of the larger motion: "should viewport
// move trump flag? i think so, since it's larger, no? so the rule becomes
// larger move trumps smaller?"; to the ladder and to its holding on one
// column too, "yes and yes"; and 2026-12-25, his frame, "Once we started
// having animations, any instant jump is jarring ... The purpose of the
// animations is not so that I see what is happening ... They're purely
// psychosomatic", with which an act's flags landing at once under its
// flight were put to him, the recommendation that they run under the flight
// everywhere, combined, not dropped: "Number two, agree."; the Doctrine's
// ONE ANIMATION AN ACT: motions that would stack are combined into one,
// never dropped). THE RULE'S ONE STATEMENT. Its two rungs:
//   1. A SLIDE OF THE CANVAS COLUMN (THE SLIDE, below: a tab's, an audio
//      view's): the larger motion, and the one that shows alone — it
//      carries another picture in, so the act's camera and its map stand at
//      once inside it and nothing enters after it;
//   2. EVERYTHING ELSE, IN UNISON, from the act's one instant: THE CAMERA'S
//      FLIGHT (this rule), THE MAP'S BLEND (THE MAP'S BLEND, below: a
//      re-warp of the picture in target view), the camera riding it where
//      the act moved one (THE CAMERA RIDES THE BLEND, below), THE LANE'S
//      SWITCH (render.h's FlagWidthMotions, THE COLUMN'S SWITCH: the Warp /
//      Phase Reset column's, the history view's edges and its walk) and
//      EACH FLAG'S OWN ENTER, EXIT, RESIZE OR MOVE (the same rule's records:
//      ask_flag_enter, ask_flag_exits, ask_flag_restore, ask_flag_moves, and
//      the pass's resize). The camera, the blend and a Move run on the
//      theme's default spatial pair, the lane and a flag's size on the fast
//      spatial pair a flag's size always takes.
// THE ACT ITSELF IS AT ONCE EITHER WAY: every decision reads the stored
// state, so the ladder is presentation alone.
//
// THE CAMERA RIDES THE BLEND — WHERE AN ACT CHANGES THE MAP IN TARGET VIEW
// AND MOVES ITS CAMERA, THE CAMERA FLIES TO ITS LANDING WHILE THE MAP BLENDS,
// ONE MOTION ON ONE SPRING (architect 2026-12-25, of that camera standing at
// once: "You're talking about a jump, an instantaneous jump. We try to avoid
// those as much as possible"; to the one motion, both on one spring: "yes, we
// need to fix this as well. The fix that you named sounds good."; and his
// frame for every motion of the canvas: "The flying camera is to avoid the
// jarring instant jump. Once we started having animations, any instant jump
// is jarring ... The purpose of the animations is not so that I see what is
// happening. They're not informative. They're purely psychosomatic. With
// them, everything in the tablet is designed to have this interactive,
// bouncy, skeuomorphic feel, and the animations are part of that."). THE
// RULE'S ONE STATEMENT; its bodies end_camera_act, fly_camera and
// place_camera_frame (canvas_scroll.cpp).
//   TWO STATES, ONE SHARE. The flight keeps the camera's path (2 to 5,
// below) and the blend its two maps (THE MAP'S BLEND, below); where both
// start at one act's end THE FLIGHT'S SPRING IS THE SHARE OF BOTH
// (GuiCameraFlight::carries_blend), and the blend's own spring does not run
// (GuiMapBlend::flown: the flight sets its share, as the pen sets a held
// one's; under a held key's run that share is PACED, the flight's spring
// carrying it and the run's pace stepping it, THE MAP'S BLEND's THE PACED
// SHARE). Each frame the flight steps makes the shown map at its share, then
// places the camera at it. So at s = 0 the frame is the camera shown over
// the map as painted — the picture on the glass, its bars cut again on the
// live map's lattice (render.h's THE PLATE'S BARS UNDER THE MAP'S BLEND) —,
// at s = 1 the landing over the live map, and between them, at one zoom,
// EVERY SOURCE INSTANT ON SCREEN TRAVELS STRAIGHT FROM WHERE IT WAS PAINTED
// TO WHERE IT LANDS: the camera's start and the instant's shown place are
// both linear in s, so its x is (a zoom's path turns about its pivot, 2,
// both ends exact).
//   WHICH CAMERA RIDES (end_camera_act, on the verdict of the blend's start,
// GuiMapSettle): where the act CHANGED THE MAP and its blend STARTED (and
// where the blend that started runs to a map written ahead of the act, no
// blend seated at its entry: the value drag's lift, THE MAP'S BLEND, AT THE
// VALUE DRAG'S LIFT), a
// camera the act moved BY ANY WRITER, the two marks unread — an animated
// one (a restore's page of a marker off screen, 5 % in from its edge, its
// framing of a group and the zoom-out among it, the drop's centering at the
// working zoom, the keep-visible page of a delete's or a tempo step's
// re-land: Viewport's ONE METHOD OF PAGING, viewport.cpp), THE HELD
// COLUMN'S AT-ONCE WRITE (the drop's seat and a singleton restore under the
// hold posture, which holds the column only for the marker the playhead
// stood on, AppState::camera_hold: the playhead stands in its column from
// the first frame to the last, its instant's shown place and the camera on
// one share, and the picture moves under it — it does not slide), and THE
// KICK'S RECLAMP, which
// carries no mark (Viewport::kick_waveform_sync: a song the edit shortened
// under a camera at its end or at the whole-song zoom) —, and A FLIGHT
// STANDING AT THE ACT'S ENTRY, retargeted to its landing over the new blend
// whether the act moved it or not. Where the act CHANGED NO MAP and a blend
// its entry landed goes on (A RE-WARP WHILE ONE MOVES): the camera this act
// flies by its own two marks, and a flight it left unmoved; a camera its
// mark holds at once stands, and the blend goes on alone under it. WHERE THE
// BLEND DOES NOT START the camera's own rule answers (WHICH MOVES): over a
// map under which NOTHING TRAVELS it may fly by its marks; where a term of
// the start refuses (a slide, a play, a page, "Remove
// animations") it stands at once with the map. A CAMERA WITH NO
// VISIBLE TRAVEL OF ITS OWN STANDS (fly_camera's own answer) and the blend
// runs alone.
//   THE WALLS ARE THE SHOWN SONG'S. The camera shown is a camera of the
// shown map's domain, whose total runs from the painted map's to the live
// one's with the share, so THE CHOKEPOINT, THE ZOOM'S LIMITS AND THE EDGES'
// FEED MEASURE EACH FRAME AGAINST THE SHOWN MAP'S TOTAL
// (AppState::camera_domain_total, seated with the camera shown; 1, below):
// both ends of the motion are legal cameras of their own songs, and a
// straight path stays inside walls that move straight with it — a camera on
// the song's end rides the moving wall, the end pinned at the window's edge
// while the picture gathers. Against the live total a song the edit
// shortened would clamp the first moving frame at once. A landing the live
// wall clamps overshoots into that wall's stretch by its excess past the
// moving wall (3).
//   AND EACH LEVEL IS MEASURED AGAINST ITS OWN SONG, the zoom's limits being
// walls like the others: THE LEVEL `from` SHOWS is the camera shown's own at
// the flight's start, a legal level of the map as painted's song, kept and
// never clamped again (GuiCameraFlight::from_level: the path's pivot, the
// give's and the at-rest test read it, camera_flight_pivot); the landing's
// is the live song's; each frame's is held to the shown map's limits at its
// share (camera_at_share, under the total place_camera_frame seats). SO THE
// WHOLE-SONG ZOOM RIDES A SONG THE ACT SHORTENED (the kick's reclamp, the
// fit level lowered under a start of 0): the old fit's level and the new
// are two levels, the flight is a zoom about the window's left edge (the
// fixed point of two cameras that both start at 0), and the song's end
// stays at the window's right edge while the music gathers inside — at both
// ends exactly, and between them past the edge by the path's own curvature
// alone, the level running linear in s under a fit that follows the shown
// total: (1 + (r − 1)·s) / r^s − 1 of the width, r the two totals' ratio,
// 0.14 % at its middle for a song a tenth shorter. Measured against the live
// song the old fit's level would read as the new one, no camera would
// travel, and the first frame would show the map as painted at the new fit,
// its end thrown past the edge. A SONG THE ACT LENGTHENED UNDER THE
// WHOLE-SONG ZOOM MOVES NO CAMERA (the standing level is legal under the
// longer song, AppState::camera_hold's one exception): the blend runs alone
// and the song's end glides out past the window's right edge.
//   THE FLAGS (render.h's A MOVE UNDER A MAP CHANGE) run in unison with it,
// as beside every flight and every blend (THE LADDER, above), the lane's
// switch among them. A Move runs in the displayed domain from its flag's
// place under
// the map as painted to its committed place under the live map, and laid
// through a camera on the same share it leaves from the x it was painted at;
// A MOVE OF THE HOLD POSTURE STAYS HELD and rides the share itself
// (GuiCameraFlight::act its own act's), flag, stem and line on it from the x
// the flag was painted at to the held column while the picture comes to
// them. The pass lays a moving flag at its Move's place alone, so none moves
// twice.
//   AN ACT THAT LEFT IT UNTOUCHED (it moved no camera, changed no map and
// left every term of the blend standing — a lamp's key) PUTS BOTH BACK AS
// THEY STOOD: the camera shown and its domain's total into the fields, the
// shown map out of the act's seat, the flight's spring never touched
// (end_camera_act's THE PUT-BACK). Nothing is re-based, so a motion that
// zooms keeps its velocity too. THE BLEND'S LINE ALONE IS JUDGED AGAIN
// there (GuiMapBlend::line): such an act may have moved the playhead onto
// another flag with no camera move, or switched the lane's column, and the
// line is the flag's the playhead rests on now.
//   WHAT ENDS IT. The flight's rest lands both on one frame. A CONTACT ON THE
// CANVAS stops the flight where it stands and lands the blend
// (catch_canvas_scroll: the brain cannot take a mid-blend map), so the
// picture goes to the live map from the camera shown, which is re-validated
// against the live song's walls. A PLAY'S START, A PAGE OVER THE LANES, the
// system's animations going off: each motion by its own rule (5, and the
// blend's WHAT LANDS IT AT ONCE); a blend landed alone lets go of its flight,
// which flies on over the live map (land_map_blend) FROM A CAMERA OF THE
// LIVE SONG: the camera shown as it stands where the live walls and limits
// hold it, the path going on unbroken; and where they do not — the camera
// rode the song's moving end, or the whole-song zoom's moving fit, and the
// map's landing took the rest of that move at once — that camera brought
// inside them (camera_in_live_domain: on the wall or the limit it passed,
// which is where the landed map puts the picture it was showing, the song's
// end still at the window's edge) and the path started again from there, a
// retarget to the landing it had, or its landing where nothing visible is
// left (end_camera_act's arm for a flight the act left unmoved, a play's
// start among them; step_camera_flight's for the blend's own comparator).
// The picture's one jump there is the map's remainder, the landing's own.
//
// How each holds:
//   * THE SLIDE OVER THE FLIGHT, THE BLEND AND THE FLAGS: a switch of tab or
//     audio view is another picture (THE PICTURE IS THE SAME, above), so the
//     act's camera stands at once and its map lands at once (THE MAP'S
//     BLEND, WHERE IT STARTS: a slide standing is a term of the start); and
//     nothing enters after a switch of picture (each switch lands every flag
//     record, ask_flag_lane asks nothing while a slide flies, and the
//     restore asks no flag motion on a crossed step,
//     Undo::restore_history_entry).
//   * THE FLIGHT WITH THE LANE AND THE FLAGS: an act's flag motions and its
//     lane's switch run as asked beside its flight, in either audio view and
//     whether or not it wrote a map — an undo or a redo into the other
//     column, the phase-reset pastes and Drop's hold from the warp column
//     fly their camera while the outgoing column's flags collapse and the
//     incoming column's expand; an undo that restores a far marker flies to
//     it while its flag enters or slides; a nudge whose keep-visible
//     edge-align pages flies while its flag slides to its committed place,
//     each record a mark in the song's time on the moving picture. THE HELD
//     COLUMN'S MOVE (render.h's A MOVE, THE HOLD POSTURE: the nudge under
//     the hold, the undo's or the redo's singleton whose focus the step
//     moves) rides the flight's own share — the flight itself, no second
//     spring — and stands.
//   * THE LANE OVER ONE FLAG: the switch lands every flag record before the
//     lane starts, and a marker the switching act makes or puts back is one
//     of the incoming flags (ask_flag_lane) — the lane's own rule for the
//     records it replaces, whatever flies beside it.
//   * THE LANE WITH THE MAP'S BLEND: an act whose lane switches and that
//     changed the map (a restore into the other column in target view)
//     starts its blend as any act does, its camera riding it, and the
//     lane's flags are laid through the shown map frame by frame.
//   * THE FLIGHT AND THE MAP'S BLEND ARE ONE MOTION WHERE THEY MEET (THE
//     CAMERA RIDES THE BLEND, above). An act that changes the map and moves
//     its camera, an act that changes the map under a flight standing, and
//     an act that flies its camera while a blend goes on each end in one
//     share for both.
//   * THE MAP'S BLEND WITH ONE FLAG'S: a Move asked on a map change runs
//     from its place under the map as painted to its place under the live
//     map, the blend's own arithmetic on its two frames, and the pass lays a
//     moving flag at its Move's place alone, so no flag moves twice (THE
//     MAP'S BLEND, ONE ANIMATION AN ACT).
//   * ACROSS ACTS: a flag motion an earlier act asked runs on through a
//     later act's flight (4 below), and an act that moves no camera while
//     an earlier act's flight stands leaves that flight running (5 below).
//   * NOT ON THE LADDER: a flag's corners changing shape in place at a
//     selection or a press (render.h's FlagCornerMorphs) run beside a flight
//     as their own rule says.
//
// A RUN'S STEP PACES ITS CAMERA — NO SPRING IS STARTED AGAIN BY THE STEPS OF
// A HELD KEY'S RUN, AND NONE SETTLES AT ITS RELEASE (architect 2026-12-25:
// "The held left-right nudge doesn't feel like it's on a spring. It feels
// like it stops dead when I release. And the drags have always felt like
// stop dead. The dead stop seems the more natural one. I don't think a
// spring at release would make sense. So if a spring on release is used in
// source view ... then it should be removed."). THE PACE'S ONE STATEMENT IS
// THE MAP'S BLEND's THE PACED SHARE, below — the period, the leg and its
// clock, each frame, the run's end, "Remove animations" —; this paragraph
// says only what is the camera's. WHERE AN ACT IS A STEP OF A HELD KEY'S RUN
// (GuiCameraFlight::run_step) AND ITS CAMERA FLIES BY ITS MARKS OVER THE
// SAME PICTURE (WHICH MOVES, above: no map of the act's moves the picture —
// source view, and the phase-reset column's nudge and the playhead's own
// step in either view), THE FLIGHT'S SHARE IS PACED (GuiCameraFlight::paced;
// end_camera_act's `run_paces`, fly_camera): this spring only carries it,
// from 0 at the camera shown to 1 at the landing on the step's leg
// (act_run_leg), moved by the pace each frame and landed at its arrival
// (step_camera_flight): a scroll at one speed that stops dead on its
// landing. A spring retargeted at every step, the form it replaces, rippled
// the picture's speed as the tempo step's did and settled after the last.
// WHICH CAMERA MOVES THESE ARE: THE HELD COLUMN'S FLYING WRITE under the
// hold posture (the marker nudge: its flag stands in its column on this
// share, render.h's A MOVE, THE HOLD POSTURE, while the waveform scrolls
// under it at the pace) and THE KEEP-VISIBLE'S EDGE FOLLOW (a nudged marker
// or the stepped playhead carried past an edge: Viewport's ONE METHOD OF
// PAGING, the carried placement). NOT PACED: a step that FOUND its subject
// off screen (GuiCameraFlight::found_write: its page, 5 % in, is a tap's
// flight on the spring); the playhead's held column, an at-once write
// (WHICH MOVES); and a period never sent (act_is_paced_run_step). OVER A
// SPRING'S FLIGHT IN THE AIR (a found step's page, a tap's tail the run
// begins inside) NO STEP TOUCHES THE SPRING: a step that moves its camera
// re-bases the landing at the pace, its travel added to the spring's path
// (THE PACED SHARE's THE LONG WAY IN, the rule, for both audio views), and
// one that moves none leaves the spring flying. WHERE THE STEP'S MAP MOVES
// THE PICTURE the camera
// rides the blend's paced share as it did (THE LADDER's THE CAMERA RIDES THE
// BLEND; THE PACED SHARE's WHERE THE SHARE LIVES), the bit raised there by
// the same body. THE RULES OF A FLIGHT HOLD OF IT (4 and 5, below) BUT THE
// SPRING'S OWN: it has no at-rest test and no overshoot, it is held at 1 and
// lands there; "Remove animations" neither refuses nor lands it; THE RUN'S
// END TELLS IT NOTHING, so it reaches its landing at the pace and stands, as
// at a wall where the key greys and no step comes. AND WHAT ANOTHER ACT DOES
// TO IT INSIDE THE RUN, as to the paced share: an act that moves no camera
// (a lamp's key, a car's key that changes nothing here) leaves it riding to
// its landing at its pace; A TAP FROM ANOTHER KEY THAT FLIES ITS CAMERA
// retargets it on the spring, the pace carried as the camera's rate
// (fly_camera: a tap, no step of the run); one whose camera stands at once
// lands it first (the entry's seat); a switch of picture lands it; a contact
// on the canvas stops it where it stands, as it stops any flight. A SINGLE
// TAP PACES NOTHING: its KeyTap carries no run bit, and its flight is the
// spring's.
//
// 1. THE LANDING IS THE ACT'S, AND THE BRAIN DECIDES ON IT. The act runs on
// the live fields exactly as it always has — every writer, its clamp, its
// lattice, the chokepoint's compare, the hold it arms — so the landing is
// byte for byte today's, and the act's end puts THE CAMERA SHOWN back into
// the fields and holds the landing here (`to`). THE PROOF THAT EVERY DECISION
// READS THE LANDING: the brain decides on the camera at four seats only —
//   (a) INSIDE AN ACT (the three hooks above and the pen's two ends that
//       are acts, at each of which a contact's down has already stopped any
//       flight, so their seat finds none): its entry SEATS THE LANDING
//       (seat_camera_landing, canvas_scroll.cpp) — the live zoom_level,
//       viewport_start_sample and viewport_lattice_origin, the chokepoint's
//       memory beside them (AppState::camera_posture_identity), the displayed
//       viewport mirror made cold (displayed_area_w 0, so item_viewport_basis
//       reads the live fields, the landing; only a frame's promote warms the
//       mirror, and no frame paints inside an act) — and owes the plate's
//       rebuild, so every in-act flush of it (Viewport::kick_waveform_sync's
//       THE FLUSH: the playhead step's plate-basis read, the history lane's
//       republish and the history view's selector arm) publishes the landing's
//       plate to the reader after it. The hold
//       posture and follow's suspension are the brain's own and
//       stand as the acts leave them; no frame of the flight writes them. So
//       an act pressed mid-flight decides as if the move had landed, and its
//       own move flies from the picture as shown. AND THE BLEND IT CARRIES IS
//       LANDED BESIDE IT (seat_map_blend), so the act decides on the live
//       map from the landing, a camera of the live song;
//   (b) IN THE SNAPSHOT'S PUBLISH (the KEYS section: SAVE's liveness
//       through the settings text, PLAY's start gate under
//       RESTRICT), under the same seat without the rebuild
//       (land_camera_for_reading) and put back after;
//   (c) IN A FRAME'S OWN DECISION, RESTRICT's stop at the window's right
//       edge (main.cpp's pre_paint_advance): its edge is the landing's while
//       the flight stands, and on the frames after a landing written back
//       until the hook's flush has published the landing's plate
//       (camera_flight_deciding_basis), the plate's basis otherwise — so on
//       the flight's last frame it reads the landing, and on the frame after a
//       contact stopped it, the plate last painted, which is the camera the
//       contact left standing;
//   (d) NEVER IN THE CANVAS'S INPUT, which acts on the picture as painted:
//       its first contact stops the flight (5 below), and the brain then takes
//       the camera shown.
// AND THE CAMERA IN THE FIELDS IS MEASURED AGAINST ITS OWN SONG
// (AppState::camera_domain_total, written with every seat, seat_camera_pose):
// the landing and every camera of a flight over one picture are cameras of
// the live domain, and the camera shown of a flight that carries the map's
// blend is a camera of the shown map's, seated with that map's total at each
// frame. Every seat above that puts the landing in the fields puts the live
// domain beside it, and each put-back of the camera shown puts its own back
// (GuiCameraAct::shown_total), so a re-validation that runs between two
// frames on the camera shown — a kick's Keep clamp from Magnify's step, the
// tick's live-total backstop on the tick after an act that changed the
// total (main.cpp) — measures it against the walls it was placed inside and
// moves nothing.
//
// 2. THE PATH. One share s runs from 0 to 1 on GuiSpring (spring_physics.h,
// androidx's SpringAnimation ported) between the camera shown at the act,
// `from`, and the landing, `to`. A MOVE AT ONE ZOOM IS A STRAIGHT SCROLL, the
// start linear in s. A MOVE THAT CHANGES THE ZOOM IS A ZOOM ABOUT ONE POINT:
// the level linear in s (the barrel zoom's own axis, a constant travel a
// doubling) and the zoom's share of the start tied to the painted step q the
// level paints at (the sixteenth-frame grid, painter_quantized_spp). Its
// point is THE FIXED POINT, the column c = (start1 − start0) / (q0 − q1) from
// the scrolling rows' left edge at which the one song frame paints under both
// cameras (q0 the step of the level `from` shows, kept at the flight's start,
// GuiCameraFlight::from_level: a retarget's `from` may stand past a zoom
// limit, 3, and shows the limit's; a level of the song that camera stood in,
// THE LADDER's THE WALLS ARE THE SHOWN SONG'S), HELD TO THE ROWS' SPAN
// [0, w], p = clamp(c, 0, w) (camera_flight_pivot, canvas_scroll.cpp, the one
// site the path, the give's pivot, 3, and the at-rest test, 4, read):
//   * WHERE THE FIXED POINT STANDS ON THE ROWS (p = c), THE WHOLE TRAVEL IS
//     THE ZOOM: start(s) = start0 + (start1 − start0)·(q0 − q(s)) / (q0 − q1),
//     so that song frame keeps its place on every frame between;
//   * WHERE IT STANDS OFF THEM, THE ZOOM IS ABOUT p AND THE REST OF THE
//     TRAVEL RUNS STRAIGHT IN s ON THE SAME SPRING (architect 2026-12-09, the
//     exception ruled with the rule: "agree to all"): R = (start1 − start0) −
//     p·(q0 − q1), start(s) = start0 + p·(q0 − q(s)) + R·s. THE REASON: a
//     fixed point off the screen keeps a place nobody sees, and tying the
//     whole travel to q's grid moves the picture in as many jumps as the two
//     steps are sixteenths apart (seen on the tablet: Center about 1 % off
//     the working zoom, two screens from the playhead, seven jumps of about
//     396 px); about p a sixteenth is at most a few px at the far edge, the
//     barrel zoom's own grain, and the pan's share R is continuous.
// Either way s = 0 and s = 1 are the two cameras exactly. Each
// frame passes the chokepoint under the exact lattice (ViewportLattice::Exact,
// the gesture's zoom frames' rule), and the rest is the landing as the act
// left it, written back whole, lattice and memory included.
// WHERE IT CARRIES THE MAP'S BLEND the path is this same arithmetic on the
// two cameras' numbers, `from` a camera of the map as painted and `to` one
// of the live map, each frame's camera one of the shown map between them
// (THE LADDER's THE CAMERA RIDES THE BLEND). A zoom's fixed point is then
// the column where one displayed frame NUMBER paints under both, no one
// instant of the music; where a map change shifted everything past an early
// marker it falls off the rows and the held pivot's rule above takes it.
//
// 3. THE OVERSHOOT IS THE SPRING'S OWN, AND AT A SONG WALL IT SHOWS AS THAT
// WALL'S STRETCH, AT A ZOOM LIMIT AS THAT LIMIT'S GIVE ABOUT THE PATH'S
// PIVOT (THE WALLS above, A ZOOM'S LIMIT GIVES ABOUT THE STEM, its pivot p of
// 2, the point the picture was zooming about, seated where the edge leaves
// rest and held until it rests) (architect 2026-12-03, on his glass, of the
// skips at the walls: "They should travel and overshoot. They shouldn't stop
// first"; one rule "congruent with other rules like stretch and overshoot,
// which allow untruthful states briefly for purposes of animating"; "yes, 1
// rule for every move that ends there"; and 2026-12-04, the theme's motion
// scheme Material's Standard, so the overshoot the rule shows is that
// spring's own, minimal, and the mechanism stands as built): for every move
// that runs past one —
// the skips, a walk or a march onto a marker near an end, a step that pages,
// CENTER near a wall, a framing against the zoom's limit, an undo's
// landing, the car's alike —, one rule and no list of keys. EACH FRAME THE PATH GIVES THE
// UNCLAMPED CAMERA (GuiCameraFlight::path: the level linear in s with no
// clamp, and the start the path gives at the level the picture shows, so
// past a limit q stands and the zoom about the pivot with it, while a held
// pivot's R·s goes on as a straight scroll's start does); the chokepoint
// clamps it as it clamps every camera, so the camera shown stands on the
// wall; and THE EXCESS, the
// unclamped camera's distance past the wall in px of the picture as painted —
// the start's past a song wall over the painted step, the level's past a zoom
// limit at the barrel's own rate (nav_zoom_px_per_level, the rule that turns
// a zoom's travel into an edge's pull, NavZoomStep::over_px) —, IS THAT
// EDGE'S PULL ON THAT FRAME: the edge's distance is held to it through the
// edge's own pull road (GuiEdgeStretch::pull_by, EdgeEffect.onPullDistance's
// port, read: a signed delta, a negative one taking a showing stretch back,
// the platform's road for a finger that reverses), as a fraction of the
// lanes' width as a drag's pull is. ONE MOTION, NO SECOND SPRING: the stretch
// grows with the spring's excursion past the wall and goes as the spring
// swings back, the edge at rest when the excess is nothing, with no release
// spring run for it. WHICH EDGE is the walls' own (THE WALLS above): the
// start's wall pulls the start's edge, the end's wall the end's; past the
// deepest zoom-in the start's edge, past the whole song the end's; a frame
// past a wall and a limit at once feeds each edge its own (the larger of the
// two where both fall on one edge). AN EDGE KEEPS WHAT FED IT: while the
// flight feeds an edge (GuiCanvasScroll::start_fed_by_flight /
// end_fed_by_flight) the edge is the flight's, and the tick's release and the
// frame step's wall-left finish pass it by; that finish stands for every
// edge the flight does not feed (4). THE EDGE'S RANGE IS A PULL OF 1, the
// lanes' whole width, held there as EdgeEffect holds it ("Don't allow
// stretch beyond 1"): at one zoom the excess's distance is (s − 1) times the
// travel in windows, so with the theme's pair (CanvasScheme.send: 0.152 % of
// the travel at the crest) a move of more than about 657 windows asks more
// than the whole range near the crest and the stretch stands at its greatest
// while it does — about 70 ms at 1,000 windows, 115 ms at 2,000, 180 ms at
// 10,000, inside the overshoot's excursion of 272 ms (233 ms to 506 ms in);
// its picture, dampStretchVector's, stands within an eighth of its greatest
// at the crest from about 490 windows, and a move of ten windows shows about
// a fifteenth of it. THE WALL AND THE LIMIT A FRAME IS MEASURED AGAINST ARE
// ITS OWN SONG'S: where the flight carries the map's blend, the shown map's
// (1; THE LADDER's THE WALLS ARE THE SHOWN SONG'S), which move with the
// share, so the excess is the path's distance past the wall as shown on that
// frame. THE BRAIN NEVER SEES THE
// UNCLAMPED CAMERA: it lives in the flight's state alone, read by the
// flight's frame, the edges' feed and a retarget's start (5). (RecyclerView,
// androidx's, read 2026-12-03: its ViewFlinger runs a fling and a
// smoothScrollBy alike, and a settling scroll that runs into the end,
// unconsumed travel left, stops there and hands the scroller's velocity to
// the edge, absorbGlows, so a stock list's scroll into its end ends in that
// end's stretch; a smooth scroll's default interpolator,
// sQuinticInterpolator, never passes its target. The overshoot held as the
// edge's pull is ours: a line of stock_deviations.md.)
//
// 4. IN FLIGHT. Stepped at each painting frame's own time in the pre-paint
// hook with the canvas's other springs (step_camera_flight, AHEAD OF THE
// FLING'S STEP, so that step's edge check finishes on the very frame an edge
// whose wall this frame's camera has left, THE WALLS' rule above, and holds
// the edges this frame's excess feeds, 3, to this frame's distance; with no
// flight the step returns at its first test and the fling's and the stretch's
// frames are their own), the first frame of a flight begun recording the
// time and moving nothing (androidx's doAnimationFrame), a retarget's
// stepping at once by the time since the last frame (5); while it lives the
// tick declares the scrolling rows'
// damage (tick_camera_flight), which invites each frame. Every moving frame
// is placed as a fling's is: the chokepoint, the plate's synchronous rebuild
// owed, no predictor resync until the end; and its excess fed to the edges
// (3). A frame of a stretch or a give is the stretch pass's frame, as a
// fling's at a wall is (GuiGlCanvas::present_frame's THE STRETCH PASS). WHILE IT FLIES THE LIVE FIELDS ARE
// THE CAMERA SHOWN, AND SO IS THE CHOKEPOINT'S MEMORY (a re-validation that
// writes no start — a kick's Keep clamp, Magnify's step, the tick's
// live-total backstop — then moves and clears nothing: it measures the
// camera shown against its own domain's total, 1), and each frame's
// placement keeps the hold posture and follow's suspension as they stood.
// ITS AT-REST TEST is SpringForce's, its minimum visible change the canvas's
// quarter of a device px (the scrim's and Magnify's) of the picture's travel
// near the landing for a unit of s: |start1 − start0| / q1 px for a scroll,
// ln 2 · |level1 − level0| · the farther screen edge's distance from the
// pivot p for a zoom (2), plus the rest's |R| / q1 px where the pivot is
// held; WHERE IT CARRIES THE MAP'S BLEND, THE SUM OF THAT TRAVEL AND THE
// MAP'S (the largest travel of any source instant in px, GuiMapBlend::
// travel_px): no instant on screen travels further than the two together, so
// the landing moves nothing by a visible amount (fly_camera). It runs with
// Magnify's spring, the scrim's, a
// flag's corners and every flag motion, its own act's and an earlier
// act's, and stops none of them (THE LADDER);
// FOLLOW's scroll is paused while it flies, as under a fling (main.cpp's
// pre-paint).
//
// 5. WHAT ENDS IT, AND HOW. ITS REST: the landing written back (land), an
// edge it fed finished with it (its excess is by then under the least visible
// change, the spring's own at-rest test, so the picture does not jump), and
// a blend it carries landed on the same frame (land_camera_flight_now). A
// PAGE OVER THE LANES, the system's animations going off (no edge then
// stretches either), or no audio: landed at once, a fed edge finished with
// it. A CONTACT ON THE CANVAS STOPS IT WHERE IT STANDS, and on the rows that
// scroll with the song it is THE CATCH a fling's is (RecyclerView's
// onInterceptTouchEvent, read 2026-12-03: at ACTION_DOWN "stopGlowAnimations(e)
// || mScrollState == SCROLL_STATE_SETTLING" makes the touch a drag, and
// setScrollState(SCROLL_STATE_DRAGGING) stops the settling scroller where it
// stands; SETTLING is a fling's and a smoothScrollBy's alike), so the camera
// never moves under a contact and the brain's camera becomes the one shown:
// the chokepoint's rule for a changed camera then puts the hold out and
// suspends follow (catch_canvas_scroll); where it carried the map's blend
// the catch lands that blend, and the camera shown is measured against the
// live song's walls from that instant (stop_camera_flight). THERE THE CAMERA SHOWN IS THE WALL,
// AND AN EDGE THE FLIGHT FED STANDS SHOWING at the distance it has, passing
// to the stock road at that instant: the flight's mark is lowered and the
// edge is left in its pull, a stretch held as a finger holds one, so the
// catch's pull of 0 holds it where it stands (stopGlowAnimations' answer);
// from there it is an ordinary showing stretch under a contact — a drag's
// travel goes to it first, and the lift lets it spring back on the edge's
// own spring (or, for a contact that only caught, the tick's release once no
// contact is down). AN AT-ONCE MOVE OUTSIDE AN ACT LANDS IT
// FIRST: the A/B audition's legs, run from the tick, take their camera
// through the tab's stash (its switch-back) and the launch's centering (its
// bounded plays), and each lands a standing flight before it reads or parks
// a camera (land_camera_flight_ahead, its two seats); no other road outside
// the three hooks writes the camera or the picture while a flight can stand
// (a worker's completion writes neither; FOLLOW's scroll is paused), and a
// writer that did would end it where it left the camera
// (camera_flight_overtaken, no landing seated over another picture), an edge
// it fed handed to the stock road as at the catch. AN ACT
// MID-FLIGHT decides on the landing (1), then: a move that flies RETARGETS
// from the picture as shown toward its own landing, ITS PATH STARTING FROM
// THE UNCLAMPED CAMERA THE OLD ONE STOOD AT (`path`, 3: the camera shown
// where the old path stood inside the walls, past them where it overshot),
// so an edge the old flight fed goes on as the new one's, at the distance it
// had, and recedes as the new path leaves the wall: nothing jumps — carrying
// the motion's velocity, in frames a second, where both moves are scrolls at
// one level, and from rest where either zooms —, AND KEEPING THE CLOCK either
// way (GuiSpring::hand_over, architect 2026-12-09: the picture is moving, so
// the new path's first frame steps by the time since the last frame instead
// of standing a beat in mid-air); a move at once LANDS THE
// FLIGHT FIRST (the entry's seat, a fed edge finished with it) and does what
// it does today; an act that moves no camera leaves the flight running, its
// own flag motions running beside it (THE LADDER) — WHERE THE PICTURE IS
// STILL THE ONE IT FLIES OVER: an act that moves no camera and CHANGES THE
// MAP retargets it to its landing over that map's blend (THE CAMERA RIDES THE
// BLEND), and one that changes the picture another way (a switch of tab, of
// audio view or of the history view; a map change whose blend a term
// refuses) lands it at once at the act's entry's seat. A RETARGET OVER THE
// BLEND carries the picture's velocity by one least squares over the new
// pair's breakpoints, the camera's rate and the landed share's among its
// terms (fly_camera); with no map travel it is the scroll's ratio above. A FLING LIVE AT A KEY'S MOVE ENDS
// (another camera move ends a fling) and the spring starts from the camera
// it left; a stretch then follows its own rule, gone on the frame whose
// camera leaves its wall (4).
// THE PLAYHEAD, THE SELECTION AND EVERY MARK MOVE AT ONCE: the act's state
// lands at its instant, a play it starts starts at once, and the marks stand
// at their exact places on the moving picture.
struct GuiCameraPose {
    double  zoom_level = 0.0;
    int64_t start      = 0;
    int64_t origin     = 0;
    bool operator==(const GuiCameraPose&) const = default;
};

// WHAT THE CAMERA TRAVELS OVER (the rule's THE PICTURE IS THE SAME): every
// field an at-once move changes. NOT THE WARP / PHASE RESET COLUMN (THE
// LADDER above; architect 2026-12-04): its switch changes the lane's flags
// and the lead-in's band, which is the focused reset's and rides its flag
// (render.h's THE PHASE-RESET LEAD-IN BAND), and nothing the camera travels
// over — the plate, the scrim and the time map read no column — so an act
// that switches the column and moves the camera flies. THE HISTORY VIEW'S
// BIT STANDS: its entry and its exit write no camera (the view owns no
// navigation state, open_history_mode_fresh, close_history_mode), so they
// never fly, and a flight standing at either lands. THE MAP'S HASH AND THE
// TOTAL are what a flight in the air is compared on (camera_flight_overtaken)
// and what a slide's live panel shows; at an act's end a map the act wrote
// is answered by its blend's start, under which the camera rides the blend,
// flies over the same picture, or stands (THE LADDER's THE CAMERA RIDES THE
// BLEND).
struct GuiCameraPicture {
    char     tab_view     = 'A';
    char     audio_view   = 'S';
    bool     history      = false;
    int64_t  total        = 0;
    uint64_t map_hash     = 0;
    bool operator==(const GuiCameraPicture&) const = default;
};

// THE LEG OF A RUN'S STEP (THE MAP'S BLEND's THE PACED SHARE, THE START,
// below: the rule): the time `time`, in seconds, in which what the step
// moves goes from where it is shown to where the step put it, counted from
// `clock` — the last painted frame's where a ride of the run was in the
// air, the step's instant from rest. ONE AN ACT (GuiCameraFlight::run_leg,
// act_run_leg below), so the step's map, its camera and its flag share it.
struct GuiRunLeg {
    double         time = 0.0;
    GuiSpringClock clock{};
};

// THE FLIGHT (AppState::camera_flight), the loop thread's alone.
struct GuiCameraFlight {
    bool          live = false;
    GuiSpring     spring;            // the share s, 0 at `from`, 1 at `to`
    GuiCameraPose from{};
    // THE LEVEL `from` SHOWS (the rule's 2, q0's level): the camera shown's
    // own level at the flight's start — `from`'s where the path starts
    // inside the zoom's limits, the limit's where a retarget's `from`
    // stands past one. A LEVEL OF THE DOMAIN THAT CAMERA STOOD IN (the map
    // as painted's where the flight carries the map's blend, the live one's
    // otherwise), written by fly_camera and clamped against no song after:
    // the path's starting step is this one number on every frame.
    double        from_level = 0.0;
    GuiCameraPose to{};               // the landing, the brain's camera
    GuiCameraPose placed{};           // the pose the last frame placed
    // THE UNCLAMPED CAMERA THE PATH GAVE AT THE LAST FRAME (the rule's 3):
    // the level with no clamp, the start the path gives at the level shown;
    // `placed` where the path stood inside the walls and the limits. Read by
    // a retarget alone, as its `from` (the rule's 5); the brain never reads it.
    GuiCameraPose path{};
    GuiCameraPicture picture{};       // the picture it flies over
    // THE ACT THAT LAST STARTED OR RETARGETED IT (FlagWidthMotions' `act`,
    // end_camera_act): a held Move rides this flight's share only where
    // this is its own act (render.h's A MOVE, THE HOLD POSTURE).
    uint64_t      act = 0;
    // THE ACT'S TWO MARKS, lowered at every act's entry and read at its end
    // (the rule's WHICH MOVES); a writer outside an act raises them unread.
    bool          animated_write = false;
    bool          at_once_write  = false;
    // THE ACT'S THIRD MARK: ITS KEEP-VISIBLE FOUND ITS SUBJECT OFF SCREEN
    // (Viewport::reseat_playhead's found branch, ONE METHOD OF PAGING,
    // viewport.cpp) and paged it 5 % in. Lowered with the two above, and by
    // the held column's write, the last word over that page
    // (Viewport::hold_subject_column_after_nudge); read at the act's end,
    // where a run's step that found its subject does not pace its camera (A
    // RUN'S STEP PACES ITS CAMERA, above: that page is a tap's flight).
    bool          found_write    = false;
    // THIS ACT IS A STEP OF A HELD KEY'S RUN (THE MAP'S BLEND's THE PACED
    // SHARE, the rule): raised by the commands' door on a KeyTap that
    // carries the run bit (GuiInputHandler::on_ui_command), lowered at
    // every act's entry with the marks (begin_camera_act, which runs ahead
    // of the door) and at its end (end_camera_act, which reads it once).
    // ITS READERS, THE ONE ENUMERATION, each pacing what the step moves in
    // place of a spring: the map's blend's start (start_map_blend, through
    // settle_map_blend), the camera's flight where no map moves
    // (end_camera_act, fly_camera) and a flag's Move
    // (act_is_paced_run_step, read by ask_flag_moves, app_state.cpp).
    bool          run_step = false;
    // THE ACT'S LEG (GuiRunLeg, above; act_run_leg, below): seated by the
    // act's first paced motion and read by the rest; `run_leg_set` lowered
    // at every act's entry, so a leg is never read past its own act's end.
    bool          run_leg_set = false;
    GuiRunLeg     run_leg{};
    // PACED BY A HELD KEY'S RUN (A RUN'S STEP PACES ITS CAMERA, above; THE
    // PACED SHARE): this spring only CARRIES the share — its `velocity` the
    // pace, share a second, its clock the last frame's — and
    // step_camera_flight moves it by that pace in place of SpringForce,
    // landing the flight at its arrival. Raised by fly_camera, where the
    // flight takes a paced blend's share or a run's step paces its camera
    // with no blend; put back with a flown paced blend an act left
    // untouched (end_camera_act); lowered where the blend it carried lands
    // (land_map_blend), by a retarget on the spring, and with the flight's
    // every end.
    bool          paced = false;
    // INSIDE AN ACT (begin_camera_act to end_camera_act): the landing is
    // seated, so an at-once writer's landing ahead (land_camera_flight_ahead)
    // has nothing to do.
    bool          in_act = false;
    // THE ACT'S ENTRY, FOR THE KEEP-VISIBLE'S TEST (Viewport's ONE METHOD OF
    // PAGING, viewport.cpp: "before the act" is the brain's camera and the
    // cursor at the act's entry): the camera the entry seated (the landing
    // where a flight stood) and the cursor as it stood there, written by
    // begin_camera_act and meaningful while `in_act`. ITS ONE READER:
    // Viewport::reseat_playhead, which a write of the act itself may reach
    // only after the camera and the cursor have already moved (the kick's
    // reclamp of a song the edit shortened, ahead of the re-land).
    GuiCameraPose entry{};
    int64_t       entry_cursor = 0;
    // IT CARRIES THE MAP'S BLEND (THE LADDER's THE CAMERA RIDES THE BLEND):
    // this spring is the share of both, each frame setting the blend's shown
    // map and the shown domain's total ahead of its own placement
    // (place_camera_frame); the blend's bit beside it is GuiMapBlend::flown.
    // Raised by fly_camera where the act's end joins the two, lowered with
    // the blend's landing (land_map_blend) and with the flight's every end.
    bool          carries_blend = false;
    // THE LEG ON A SPRING'S FLIGHT (THE MAP'S BLEND's THE PACED SHARE, THE
    // LONG WAY IN, the rule; architect 2026-12-25): what the steps of a
    // held key's run add to a flight that stands on its spring, never
    // touching that spring. `legged`: the path has a paced part (set by the
    // first such step, cleared by fly_camera and with the flight's every
    // end; false, the path is the spring's alone, exactly as written before
    // the rule). `carried`: the frames those steps have added to the
    // landing since the spring started, so the spring's own landing is
    // `to` less it. `leg`: the carrier of the leg's share p, 0 to 1 at the
    // run's pace on the step's leg (act_run_leg), stepped by
    // step_camera_flight and never by SpringForce; `leg_live` while it
    // rides; `carried_from` the offset shown where this leg began. THE
    // CAMERA SHOWN IS THE SPRING'S PATH TO ITS OWN LANDING PLUS THE OFFSET
    // SHOWN (camera_at_share): `carried_from` + (`carried` − `carried_from`)
    // · p while the leg rides, `carried` once it has arrived.
    // `blend_on_leg`: the blend this flight carries takes ITS share from
    // the leg, not from the spring (the step's own re-warp, paced);
    // lowered, with the leg landed, wherever that blend lands
    // (land_map_blend). ITS WRITERS: fly_camera (the long way's start in
    // target view, the blend on the leg from the first frame),
    // rebase_flight_leg (every later step), the put-back (end_camera_act),
    // land_map_blend and the flight's ends.
    bool          legged       = false;
    bool          leg_live     = false;
    bool          blend_on_leg = false;
    int64_t       carried      = 0;
    double        carried_from = 0.0;
    GuiSpring     leg;
    // THE LANDING WRITTEN BACK AND NOT YET PAINTED (land_camera_flight_now),
    // lowered by the pre-paint hook once its flush has published the landing's
    // plate: until then the plate's basis is a camera the brain has left
    // (camera_flight_deciding_basis).
    bool          landing_unpainted = false;
};

// WHAT AN ACT'S ENTRY KEPT (begin_camera_act, read by end_camera_act): the
// camera shown and the total of the domain it stands in
// (AppState::camera_domain_total, put back with it), the brain's camera the
// act starts from, the picture, and the displayed viewport mirror the seat
// made cold.
struct GuiCameraAct {
    bool             flying = false;
    // THE FLIGHT'S OWN BITS AS THE ENTRY FOUND THEM, read ahead of the
    // blend's seat, whose landing lowers them with a blend the flight
    // carried (land_map_blend): whether its spring carried a run's paced
    // share (`paced`), and its leg where it stood on its spring (`leg_live`,
    // `carried_from`, `blend_on_leg`; GuiCameraFlight's THE LEG). The act's
    // end puts them back with a blend it puts back, and re-bases a leg from
    // them.
    bool             paced        = false;
    bool             leg_live     = false;
    bool             blend_on_leg = false;
    double           carried_from = 0.0;
    GuiCameraPose    shown{};
    int64_t          shown_total = 0;
    GuiCameraPose    before{};
    GuiCameraPicture picture{};
    int64_t          displayed_vp_start = 0;
    int64_t          displayed_vp_end   = 0;
    int              displayed_area_w   = 0;
    int64_t          displayed_origin   = 0;
};

// THE CAMERA'S POSE, read from the live fields, and THE SEAT: a pose a
// chokepoint already settled written back into them with the chokepoint's
// memory beside it (AppState::camera_posture_identity), so the next compare
// measures from it — the flight's own road (the rule's 1 and 5), and the
// walk to a history's end's, which seats the camera before the walk for its
// one decision (Undo::walk_history, THE CAMERA ONCE). THE SEAT NAMES THE
// POSE'S DOMAIN WITH IT (`domain_total`, AppState::camera_domain_total, whose
// one writer this is; architect 2026-12-25): 0, the live domain's, which
// every landing and every camera of a flight over one picture is; the shown
// map's total for the camera shown of a flight that carries the map's blend
// (fly_camera, place_camera_frame); and a camera shown put back takes the
// total its seat kept beside it (GuiCameraAct::shown_total). Defined in
// canvas_scroll.cpp.
GuiCameraPose camera_pose(const AppState& app);
void seat_camera_pose(AppState& app, const GuiCameraPose& p,
                      int64_t domain_total = 0);

// THE LANDING WRITTEN BACK AT ONCE (the rule's 5): the landing and its memory
// into the live fields, the frame's picture
// owed and the predictor re-anchored during a play — the flight's rest, a page
// over the lanes, and an at-once move arriving outside an act. Defined in
// canvas_scroll.cpp.
void land_camera_flight_now(Viewport& viewport);

// AN AT-ONCE MOVE OUTSIDE AN ACT LANDS THE FLIGHT FIRST (the rule's 5): with a
// flight standing and no act's seat over it, the landing written back
// (land_camera_flight_now) before the caller reads or parks a camera; nothing
// otherwise. Its two seats are the roads such a move can take outside the
// three hooks: the tab's stash (GuiActiveViews::refresh_active_tab_view_from_app,
// every tab switch's first step — the A/B audition's switch-back from the tick)
// and the launch's centering (Viewport::center_off_screen_launch — the
// audition's bounded launch from the tick).
void land_camera_flight_ahead(Viewport& viewport);

// THE CAMERA A RIGHT-EDGE DECISION OF A FRAME READS (the rule's 1 (c)): the
// landing's basis — its start, the painted step the plate would carry at its
// level (recovered_painter_spp over viewport_end_sample, the plate's own
// arithmetic) and its lattice origin — while a flight stands, and on the
// frames after its landing until the pre-paint hook's flush has published
// the landing's plate, so long as the live camera is still that landing;
// nothing otherwise, the caller then reading the plate's basis as it always
// has. Its one reader is RESTRICT's stop (main.cpp's pre_paint_advance).
struct GuiCameraBasis {
    double  vp_start       = 0.0;
    double  spp            = 0.0;
    int64_t lattice_origin = 0;
};
std::optional<GuiCameraBasis> camera_flight_deciding_basis(
    const AppState& app, const GuiAudio& audio);

// =========================================================================
// THE SLIDE — THE TWO TABS ARE TWO PANELS SIDE BY SIDE, THE TWO AUDIO VIEWS
// TWO PANELS ONE ABOVE THE OTHER, AND A SWITCH BETWEEN THEM SLIDES THE CANVAS
// COLUMN (architect 2026-12-03: "like on a Mac how the
// screen switch ... we would treat the two tabs almost as if they're two
// different screens of the tablet and residing side by side"; "even though
// only one of them can be on screen at a time, the other one is virtually
// present"; of the A/B audition's first play against the slide, "Yes, it
// should wait"; of the audio views, "tab is horizontal and source target is
// vertical ... if they don't have it specified as a no-go", and to Source
// above, Target below, "1, agree to both"). THE RULE'S ONE STATEMENT; its
// state GuiCanvasSlide below
// (AppState::canvas_slide), its bodies GuiInputHandler's in canvas_scroll.cpp,
// its picture GuiGlCanvas::present_frame's THE SLIDE PASS.
//
// THE CANVAS IS OURS AND BORROWS: Material's LATERAL transition (the
// Transitions page, "Transition patterns", read 2026-12-03: "This pattern is
// used for navigating between peer content at the same level of hierarchy,
// like swiping between tabs of a content library"; "Lateral transitions use a
// sliding motion similar to a forward and backward pattern, but it does not
// use a fade or parallax effect. Instead elements are grouped and slide in
// unison, creating a strong peer relationship"; "A lateral transition is used
// when tapping or swiping a Tab component"). The same page says "M3
// transitions use the legacy easing and duration system. They'll eventually
// be updated to use the motion physics system": THE SLIDE RIDES THE THEME'S
// DEFAULT SPATIAL SPRING, the canvas's one spring for a picture that
// partially covers the screen (motionSpringDefaultSpatial, canvas_scheme()'s
// default pair, the Standard scheme's by his word of 2026-12-04; the Speed
// table's reading at AppState::magnify_spring): a small share of the panel's
// length past the landing at its crest (CanvasScheme.send's arithmetic). A
// borrowing, a line of stock_deviations.md. NO FADE, NO SCALE, NO PARALLAX
// AND NOTHING BETWEEN THE PANELS (the page's own "no fade or parallax").
// THE VERTICAL SLIDE IS THE LATERAL ONE RE-AXISED, another borrowing and its
// own line: Material names no pattern for peer views stacked one above the
// other and says nothing against one (the "Applying transitions" page, read
// 2026-12-03: "Coherent spatial model ... Transitions are used to establish a
// coherent spatial model. This helps users understand the physical layout of
// an app"; "Unified direction ... A transition should have a unified
// direction of movement. Elements are grouped and move along a primary axis
// instead of moving in independent directions"; its Do, "This transition has
// a simple vertical motion that's easy to follow"; "For most common
// transitions, jump cuts are jarring and disorienting").
//
// THE PANELS. TAB A STANDS LEFT OF TAB B: a switch to B brings B in from the
// right while A leaves to the left, a switch to A the mirror. SOURCE STANDS
// ABOVE TARGET: a switch to Target brings Target up from the foot while
// Source leaves upward, a switch to Source the mirror; the axis's length is
// the canvas column's height. THE PLAYHEAD'S LINE HOLDS STILL THROUGH A
// VIEW'S SLIDE WHERE IT IS ON SCREEN, which is why that axis reads well: the
// switch keeps the playhead at its column at the same zoom
// (switch_active_audio_view_to's THE ANCHOR, the rule's one statement; near
// a song's wall the clamp moves that column toward the edge), so its line
// stands at one x in both panels and the vertical motion carries it along
// itself; with the playhead off screen (the cameras' test of its rounded
// column) the music at the painted center holds its x (architect
// 2026-12-18), and the playhead's line, wherever a panel shows it (a sliver
// at the edge, or the translated playhead the map brings on screen in the
// arriving panel), rides that panel. THE AXIS AND THE
// DIRECTION ARE PARAMETERS (GuiSlideAxis, `dir`), one road for both pairs.
// The trim's scrim and flags and the lead-in's band are target view's
// (trim_stands_in_view) and stand in the Target panel alone, as its picture,
// live or still, shows them.
// THE WHOLE CANVAS COLUMN SLIDES AS ONE PICTURE, the lane with the waveform
// (canvas_scroll_rect, the stretch's own unit); the two rows of keys are the
// chrome's and change at once.
//
// THE ACT IS AT ONCE; THE SLIDE IS PRESENTATION ALONE. The switch runs its one
// road (GuiActiveViews::switch_active_tab_view_to) at the act's instant, so
// the state, the keys, the playhead, the selection and every decision are the
// entered tab's from then; nothing of the deciding half reads the slide, no
// camera is split, and the contract's sections publish as they always do.
// THE OUTGOING PANEL IS A STILL of the last picture presented before the
// switch; THE INCOMING PANEL IS THE LIVE PICTURE, drawn every frame as every
// frame is, so whatever moves in the entered tab (the scanner, Magnify's
// grow, a flag's corners, the scrim, a key's camera in flight) moves inside
// its panel, and nothing compounds: a fling or a flight in the tab left ends
// at the switch as it always has.
//
// WHICH SWITCHES SLIDE: EVERY SWITCH OF TAB OR AUDIO VIEW ON THE MAIN PAGE
// BETWEEN TWO WHOLE PICTURES, WHATEVER ROAD MAKES IT (architect 2026-12-04:
// his "yes" to an undo's and a redo's switch sliding as the pair's own key
// does, and by his rule for motion the other roads that switch a whole
// picture; the transition belongs to the change of picture, not to the key
// that asks it). The slide is never started inside either one road
// (switch_active_tab_view_to, switch_active_audio_view_to): each road that
// slides asks it after its switch —
//   THE TAB'S (GuiInputHandler::slide_tab_switch): the tab pair's key
//   (handle_tab_switch_keys' arm, the history view's tab switch being that
//   arm too), the A/B audition's two legs (GuiAbAudition::start and
//   advance_after_natural_end), JUMP's switch to the value's source
//   (jump_to_value_source) and an undo's or a redo's tab restore
//   (Undo::restore_history_entry);
//   THE AUDIO VIEW'S (GuiInputHandler::slide_view_switch): the Source /
//   Target pair's key (on_key's selectors, the history view's being that arm
//   too), the grid iterations lamp's crossing into target view (bare `i`'s
//   on edge; its off edge crosses nothing) and an undo's or a redo's
//   audio-view restore (Undo::restore_history_entry).
// A STEP THAT CHANGES BOTH PAIRS IS ONE SLIDE, THE TAB'S (the planner's
// ruling 2026-12-04, told to him: the tabs are the two screens side by side
// and the view arrives inside its panel — never one slide after another,
// never a diagonal); the undo's and the redo's restore is the one road that
// can. AT ONCE, each for its reason: THE MARCHES' ROUND TRIP
// (handle_tab_switch_keys' march arm: it ends on the tab it started from, so
// no picture is switched); A PIECE'S OPEN AND THE PULL'S RELOAD, WHICH TAKE
// THE FADE INSTEAD (THE FADE below: the open's one road, platform.h's THE
// OPEN'S PRESENTATION HOLD); LOAD IN PLACE, which switches no tab and no
// audio view and moves as a restore of the same piece
// (GuiInputHandler::apply_recipe_in_place's declaration, input_handler.h;
// architect 2026-12-06); and, where the slide
// is asked, under the system's "Remove animations" (gui_animators_enabled),
// under a page of the chrome over the lanes (canvas_scroll_veiled), with no
// audio, and where the switch left its
// pair standing (a refused target entry). WARP / PHASE RESET NEVER SLIDES:
// its flags collapse and expand over the standing picture (the three pairs'
// asymmetry, stated at redesign_button_enabled's view-pair arm; render.h's
// FlagWidthMotions, THE COLUMN'S SWITCH, whose roads are this rule's shape:
// the switch's one road, the motion asked after it by the roads that move);
// a switch of tab or audio view that also switches the column carries the
// entered column whole in its panel.
//
// THE MOTION. One share s on GuiSpring from 0 to 1; along the axis, of length
// L (the rect's width, or its height), the still stands at −dir · s · L and
// the live panel at dir · (1 − s) · L, at their exact real places (the pass
// samples linearly between two texels, as the stretch's does: the no-grid
// rule's softness in motion, accepted). THE OVERSHOOT SHOWS THE PLAIN
// GROUNDS behind the panels, no line — along x the lane's tone over the
// lane's rows and the waveform's ground under them; along y the tone of the
// panel edge the gap adjoins, the lane's in a gap at the column's top and the
// waveform's ground in one at its foot (kSlideFragmentShader). Stepped at
// each painting frame's own
// time in the pre-paint hook with the canvas's other springs, after the
// fling's step (step_canvas_slide), a new slide's first frame recording the
// time and moving nothing (the springs' common start: the still in place, the
// live panel one length off; a turn's steps, below); while it lives the tick
// declares the canvas
// column's damage (tick_canvas_slide), which invites each frame. ITS AT-REST
// TEST is SpringForce's, its minimum visible change the canvas's quarter of a
// device px of the panel's travel, 0.25 / L of s. AT REST THE STILL IS
// DROPPED and the frame is the plain frame.
//
// A SECOND SWITCH MID-SLIDE TURNS IT AROUND WITH ITS VELOCITY: the panel left
// a moment ago is live again and the one just entered becomes the still —
// the live panel's last frame as drawn, which the GL canvas's live target
// holds, so the two targets trade roles and nothing is redrawn — and the
// share runs back from where it stands, s' = 1 − s, its velocity negated,
// THE SPRING'S CLOCK KEPT (GuiSpring::hand_over, architect 2026-12-09: the
// panels are moving, so the turn's first frame steps by the time since the
// last frame instead of standing a beat in mid-air). A
// turn before the slide's first frame was stepped leaves no slide at all: the
// picture last presented is the panel that is live again. THE OTHER PAIR
// MID-SLIDE (a tab switched while a view's slide flies, or a view while a
// tab's): THE FIRST IS LANDED AT ONCE AND THE SECOND STARTS ITS OWN, its
// still the live panel as last drawn.
//
// WHAT LANDS IT AT ONCE (the still dropped, the live panel in place on the
// next frame): A CONTACT ON THE CANVAS, then SWALLOWED as the catch of a fling
// is (catch_canvas_scroll: it places no playhead and grabs nothing); the
// system's animations going off; a page of the chrome over the lanes; no
// audio, or a load; the other pair's switch, which then starts its own (THE
// OTHER PAIR MID-SLIDE, above); ANY CHANGE OF THE PICTURE BY ANOTHER ROAD
// while it flies
// — the picture the live panel shows (GuiCameraPicture: the tab, the audio
// view, the history view's bit, the domain, the time map)
// moved, or an undo's or a redo's restore and a Load in Place, which land it
// themselves (land_canvas_slide) — save a restore whose own slide runs on
// the flying slide's axis, which TURNS it as the pair's second press does
// (Undo::restore_history_entry's head); THE FIRST FRAME THAT NEEDS THE STRETCH
// PASS (a stretched frame and a sliding frame are never one frame; a showing
// stretch at the wall the entered tab stands on, a give at a zoom limit, or
// a key's flight into a wall or a limit, lands it: gui_stretch_frame_empty
// reads the stretch and the give alike). A SWITCH OF WARP / PHASE RESET
// MID-SLIDE CHANGES THE LIVE PANEL AT ONCE AND THE SLIDE GOES ON: the flags'
// own motion is not asked while a slide flies (ask_flag_lane, app_state.h:
// the picture is in motion, and nothing enters during a switch of
// picture). THE GL CANVAS'S OWN FALLBACK: a frame whose still it
// cannot hold (no frame drawn on the texture standing, which an adoption at
// a new size remakes) is drawn plain, the slide then presenting nothing
// until it rests.
//
// THE CANVAS'S HOVER IS OFF WHILE A SLIDE FLIES (main_page_takes_press_at_
// pointer's slide term): the picture under the pen is in motion and a press
// there is the catch; it comes back by the gate's own walk once it lands.
// THE A/B AUDITION'S PLAY WAITS FOR A SLIDE IN FLIGHT TO LAND (GuiAbAudition::
// fire_if_due's gate, beside the preview's readiness).
enum class GuiSlideAxis : uint8_t { Horizontal, Vertical };

// THE SLIDE (AppState::canvas_slide), the loop thread's alone.
struct GuiCanvasSlide {
    bool         live = false;
    GuiSpring    spring;    // the share s: 0 the still in place, 1 the live panel
    GuiSlideAxis axis = GuiSlideAxis::Horizontal;
    // +1: the live panel comes in from the axis's far end (the right, or the
    // foot) and the still leaves toward its near end; −1 the mirror.
    int          dir  = 1;
    // THE PANELS' NAMES (the tabs' letters): the live one and the still,
    // traded at a turn; with `serial`, raised at every fresh start, the GL
    // canvas's ids for what its two targets hold (GuiCanvasDrawList::Slide).
    char         live_panel  = 0;
    char         still_panel = 0;
    uint64_t     serial      = 0;
    // The picture the live panel shows (the rule's WHAT LANDS IT).
    GuiCameraPicture picture{};
};

// THE SLIDE LANDED AT ONCE (the rule's WHAT LANDS IT): the still dropped and
// the canvas column damaged, so the next frame is the plain frame. Nothing
// where none flies. Its callers outside canvas_scroll.cpp are the roads that
// change the picture inside an act with no switch of the picture's own
// fields to tell it: an undo's or a redo's restore (Undo::restore_history_
// entry) and a Load in Place (GuiInputHandler::apply_recipe_in_place).
void land_canvas_slide(Viewport& viewport);

// =========================================================================
// THE FADE — MATERIAL'S FADE-THROUGH'S INCOMING HALF ON THE CANVAS, ON THE
// THEME'S SLOW EFFECTS SPRING: AT EVERY OPEN THE FINISHED PICTURE FADES IN
// OVER THE EMPTY PAGE (architect 2026-12-06, the transitions' design,
// agreed: "I agree with your design for the transitions."; of the opens, "I
// had said we could leave them instant, but that was mostly because I
// couldn't think of what to do"). THE RULE'S ONE
// STATEMENT; its state GuiCanvasFade below (AppState::canvas_fade), its
// bodies GuiInputHandler's in canvas_scroll.cpp beside the slide's, its
// picture GuiGlCanvas::present_frame's THE FADE PASS. THE SLIDE's sibling,
// in its shape wherever the same question arises.
//
// THE CANVAS IS OURS AND BORROWS: Material's fade-through, its top-level
// pattern (the Transitions page, "Transition patterns", read: "The exiting
// screen quickly fades out and then the entering screen fades in. Since the
// content of top level destinations isn't necessarily related, the motion
// intentionally does not use grouping or persistent elements"; "Applying
// transitions", Clean fades, read: "Fully fade out content before fading new
// content in"), and the skeleton loader's own words for a launch (read: "A
// skeleton loader is used after an app launches to indicate content is
// loading"; "Once content is loaded, it quickly fades in on top of the
// skeleton loader"). A borrowing, a line of stock_deviations.md.
// IT RIDES THE THEME'S SLOW EFFECTS SPRING, AS THE SLIDES RIDE ITS DEFAULT
// SPATIAL ONE (architect 2026-12-06, of the fade's clock: "we should just
// follow whatever we're doing with the other animations"; "I guess the
// closest ones would be the source target or AB transitions. And those look
// smooth and are timed well. So ... not to say that it should be the exact
// same time as the others, but it should follow the same whatever
// guidelines were used for those"; "Don't feel like they need to be fast so
// I can start working. On a tablet especially, I expect latency in a small
// settling in period. For example, on opening the app or on switching apps
// or switching projects."). The slides'
// guideline is Material's motion physics system, which the Transitions page
// names as the system its transitions are moving to (THE SLIDE's head), and
// that system's spring for opacity is the effects spring (Motion physics
// system, How it works, Style, read: "Effects spring tokens are used to
// animate properties such as color and opacity animations, where there
// shouldn't be any overshoot."), AT THE SLOW SPEED: the Speed table's effects
// example for slow is "Full-screen content refresh", default's "Opacity of
// the content within a navigation rail" (the same page, Speed, read: "Most
// motion should use the default speed, while smaller elements may use fast
// and larger elements may use slow"), and a fade of the whole canvas column
// at an open refreshes the screen's content whole, with his word that it
// need not be fast. THE SLOW SPEED STANDS BY HIS WORD (architect 2026-12-07,
// having read the default speed on his glass: "the fade speed I think is a
// little too fast. I prefer to revert that."), which settles his reading of
// 2026-12-06 that the slow speed felt a little slow and wanted something in
// between: the Standard scheme offers no effects speed between its default
// and its slow. THE TWO SPEEDS
// DIFFER BY THE TABLE'S TWO COLUMNS, A RECORDED ASYMMETRY: the slides read
// the spatial column, whose default example is "Animations that partially
// cover the screen" (AppState::magnify_spring's reading), and the fade the
// effects column, whose slow example names this case. THE SPRING is
// `motionSpringSlowEffects`, the Standard scheme's (canvas_scheme()'s slow
// effects pair, CanvasScheme.send, which states the numbers and their
// character, read; level 2): critically damped, no crossing and no crest.
// THE SHARE AND THE ALPHA: one share s on GuiSpring, as the slide's, run
// through FadeThroughProvider's own arithmetic (createFadeThroughAnimator's
// lerp) with its threshold (gui_theme.h's GuiCanvasScheme; level 2): the
// incoming content's alpha (s − threshold) / (1 − threshold) over
// [threshold, 1]. THE LIBRARY'S INCOMING GROW FROM 92 % (MaterialFadeThrough's
// secondary provider, ScaleProvider at DEFAULT_START_SCALE 0.92) IS NOT
// TAKEN: the spec's words name the fades alone, and its Stable layouts says
// "Avoid content shifting positions or instantly popping in as it loads";
// his to ask back. THE PLAIN GROUND is the empty page's own, the slide's
// gap's along x: the lane's tone over the lane's rows and the waveform's
// ground under them, colorSurface both (gui_theme.h's lane_face and
// waveform_canvas).
//
// WHICH ROADS FADE, AND HOW MUCH OF IT: EVERY OPEN, THE ONE ROAD IN
// (platform.h's THE OPEN'S PRESENTATION HOLD: the cold launch, the picker's
// choice, Revert and the pull's reload through Revert's road, a drop's
// placement, the open project's delete and its rename), THE INCOMING
// HALF ALONE. THE OUTGOING PICTURE IS THE EMPTY PAGE ALREADY — the hold's
// one frame (main.cpp's THE HOLD'S ONE FRAME), at once as ever — so AN
// OPEN'S FADE ENTERS AT THE THRESHOLD: its share starts at rest at the
// threshold and runs to 1, the incoming alpha (s − threshold) /
// (1 − threshold) — the spring's own response from rest, over the incoming
// half's span, scaled to it. NO FADE-OUT OF THE OLD PROJECT: the load
// blocks the loop thread, which paints, so a fade-out first would delay the
// load (THE ACT IS NEVER DELAYED). A LOAD IN PLACE FADES NOTHING: it is a
// restore of a state of the same piece, not an open (architect 2026-12-06:
// "load in place should be like a mass undo event. In other words, no
// fade, just the normal undo redo type of action"): from the history view
// its markers come onto the live lane on the lane's motion as the view's
// items leave, the standing view unchanged ("shouldn't it slide in? also,
// remember that revert changes the standing view, while load in place
// should not"), and under the render player's page they stand at once, the
// page's leaving its one motion (GuiInputHandler::apply_recipe_in_place's
// declaration, input_handler.h). THE RECT is the canvas column
// (canvas_scroll_rect).
//
// ITS FIRST FRAME IS THE RELEASE'S FRAME: started once a set
// where main.cpp's THE OPEN'S RELEASE asks release_presentation (asked every
// tick while owed, so the start is gated once a set there), and the
// release's frame is the one frame the hold lets through, its pre-paint
// hook run under the hold (GuiPlatform::paint_one_frame's hold gate). That
// frame records the time and moves nothing, the springs' common start
// (GuiSpring::do_frame's first frame), and shows alpha 0: in the canvas
// column it is the empty page again, so the hold ends on a picture the glass
// already shows. A FAILED POST OF THAT FRAME (the damage kept, the retry at
// the next vsync) LEAVES THE TIME RECORDED: the spring steps on from it, and
// the retry shows the fade where its share stands.
// THE START IS COMMITTED AFTER THAT FRAME'S DRAW, AS THE PLATFORM'S OWN
// ANIMATOR COMMITS ITS START (architect 2026-12-06: the fade need not be
// fast and should read as the slides do; the platform's rule taken as AOSP
// writes it). THE FIRST FRAME IS THE HEAVY ONE — the project's first full
// draw (the list's first upload, the plate's bounds texture, the live
// target made) — and a spring timed from that frame's vsync would spend
// the frame's cost before its second frame shows, its first steps never on
// the glass. THE PLATFORM'S LINES, read (AOSP android-15.0.0_r1):
// ValueAnimator.doAnimationFrame clears mStartTimeCommitted on an
// animation's first frame, and AnimationHandler.doAnimationFrame then posts
// a Choreographer.CALLBACK_COMMIT callback that calls
// ValueAnimator.commitAnimationFrame(the Choreographer's frame time), which,
// once, moves mStartTime forward by that frame time less the first frame's
// ("to compensate for jank between when the animation first ran and when
// the frame was drawn"), never backward; and Choreographer.doCallbacks'
// commit arm hands the commit the frame's own vsync time unless it runs
// TWO OR MORE REFRESH INTERVALS LATE, where it hands now − (jitter mod
// interval + interval), jitter = now − the frame's vsync time ("ensuring
// the commit time is always at least one frame behind"). THE FADE'S
// ARITHMETIC, ITS ONE STATEMENT: at the first tick after the start's first
// frame has been painted (pump's order: that frame's pre-paint step
// records the time, its CPU walk, upload, draw and swap run inside the same
// paint call, and the tick runs at the next pass's head, ahead of the next
// frame's step), with the interval the panel's refresh period
// (GuiPlatform::panel_period_ns, the beat's unit, read at the commit: the
// working panel's period, 11.1 ms on the 90 Hz panel) and now the frames'
// own clock
// (scroll_now_ns, CLOCK_MONOTONIC as the vsync times are), the spring's
// recorded time moves to the commit's frame time where the jitter is two
// intervals or more, and stays where it is under that (fade_commit_frame_ns;
// GuiSpring::commit_first_frame, forward only, while nothing has moved).
// So on the 90 Hz panel a commit under 22.2 ms after the first frame's
// vsync changes nothing, and a first frame drawn in 60 or 100 ms (its
// commit at the draw's end) leaves a step of 22.2 ms to the next frame's
// vsync at the beat of three refreshes (the safe beat),
// where it would otherwise be 67 or 111 ms. A tick that comes
// only after the second frame finds the spring moved and commits nothing.
// THE SLIDES AND EVERY OTHER SPRING OF THE CANVAS TIME THEIR FIRST FRAME
// FROM ITS VSYNC, uncommitted.
//
// THE MOTION. The share stepped on the slow effects pair at each painting
// frame's own time in the pre-paint hook, after the slide's step
// (step_canvas_fade); while it lives the tick declares the canvas column's
// damage (tick_canvas_fade), which invites each frame on the beat; AT REST
// IT COSTS NOTHING (one bool in the tick and in the step). IT LANDS AT THE
// SPRING'S REST, SpringForce's own test (isAtEquilibrium), its minimum
// visible change HALF AN 8-BIT STEP OF THE INCOMING ALPHA: that alpha moves
// 1 / (1 − threshold) for a unit of s, so the change is
// (1 − threshold) · 0.5 / 255 of s, 0.00127 at 0.35 (its value threshold
// 0.75 times that, the incoming alpha within 0.375 of a step of 1, and its
// velocity threshold 62.5 times the value's); the landed frame is the plain
// frame, drawn into the window's own buffer. AT THE BEAT OF THREE REFRESHES OF THE 90 Hz PANEL (33.3 ms, the safe beat),
// computed on the pair CanvasScheme.send states: an open's incoming alpha
// 0, 0.24, 0.56, 0.77, 0.89, 0.95, 0.98, 0.99, 1.00, 1.00 over the release's
// frame and the nine after it, landing on the tenth, 333 ms in. The test is
// read at each frame's time, so the beat sets the frame it lands on. These
// beats are a first frame drawn inside its beat, where the commit (ITS
// FIRST FRAME) changes nothing.
//
// THE ACT IS AT ONCE; THE FADE IS PRESENTATION ALONE. Nothing of the deciding
// half reads it but the canvas's hover gate; the keys are live from the
// release's post as at every open; THE INCOMING PICTURE IS THE LIVE PICTURE,
// drawn every frame as every frame is, so whatever it does while it fades
// in (a key's camera in flight, the scanner, a flag's motion, Magnify) shows
// inside it. A CHANGE OF THE PICTURE BY ANOTHER ROAD DOES NOT LAND IT: the
// slide lands on one because its spatial model names the picture its live
// panel carries in (A left of B, Source above Target), and a fade carries
// in whatever the live frame shows.
//
// WHAT LANDS IT AT ONCE (the next frame the plain frame): A CONTACT ON THE
// CANVAS, then SWALLOWED as the catch of a fling is (catch_canvas_scroll: it
// places no playhead and grabs nothing; the planner's settlement 2026-12-06,
// told to him: the standing rule "a contact that catches a motion is
// swallowed", the slide's own arm — in the fade's first frames the picture
// under the contact is not yet on the glass, and ON SCREEN IS AS PAINTED) —
// a key of a row is the chrome's and its touch never reaches the canvas: it
// acts at once, and the fade goes on;
// the system's animations going off (gui_animators_enabled: under "Remove
// animations" no fade starts and the release's frame is the plain frame);
// A SLIDE'S START (start_canvas_slide lands it first, and the slide starts its
// own from the last frame drawn again, as the other pair's slide does: a
// fading frame and a sliding frame are never one frame); THE FIRST FRAME THAT
// NEEDS THE STRETCH PASS (a fading frame and a stretched frame are never one
// frame, the slide's rule against the stretch the model); no audio, or a
// load; and A PAGE OF THE CHROME OVER THE LANES (canvas_scroll_veiled: a
// question, the progress page, an editor, an overlay — the picture over the
// column is then another surface's).
//
// THE CANVAS'S HOVER IS OFF WHILE IT FLIES (main_page_takes_press_at_
// pointer's fade term, beside the slide's): the picture under the pen is
// coming in and a press there is the catch; it comes back by the gate's own
// walk once it lands.

// THE FADE (AppState::canvas_fade), the loop thread's alone.
struct GuiCanvasFade {
    bool      live = false;
    // THE SHARE s on the slow effects pair (the rule's THE SHARE AND THE
    // ALPHA), toward 1, from the threshold at rest.
    GuiSpring spring;
    // THE START'S COMMIT IS OWED (the rule's ITS FIRST FRAME): raised at a
    // start, paid at the first tick after its first frame was painted
    // (GuiInputHandler::tick_canvas_fade), dropped once a frame has stepped
    // the share.
    bool      commit_owed = false;
};

// THE FADE LANDED AT ONCE (the rule's WHAT LANDS IT): the canvas column
// damaged, so the next frame is the plain frame. Nothing where none lives.
void land_canvas_fade(Viewport& viewport);

// =========================================================================
// THE MAP'S BLEND — A RE-WARP OF THE PICTURE IN TARGET VIEW MOVES (architect
// 2026-12-07: "I noticed that the marker edit in target view that rewarps
// the picture is redrawn at once. Can we give that a little animation? ...
// give it a little bounce and make it obey the rules. Essentially, as a
// horizontal version of the magnification toggle"; and, the collisions put
// to him, "using the magnified lid animation, I think is enough of a
// ruling"). THE RULE'S ONE STATEMENT; its state GuiMapBlend below
// (AppState::map_blend), its bodies GuiInputHandler's in canvas_scroll.cpp.
//
// THE CANVAS IS OURS AND BORROWS: Material moves a position on its spatial
// spring (the Motion "How it works" page, read: "Spatial spring tokens are
// used for animations that move something on screen, for example the x and y
// position"), and a source instant's place on the target timeline is a
// position Material has no component for. THE SPRING IS MAGNIFY'S EDGE'S,
// the theme's default spatial pair (motionSpringDefaultSpatial,
// canvas_scheme()'s default_spatial_damping and _stiffness; why the default,
// by the spec's own speed table, at AppState::magnify_spring: the waveform
// partially covers the screen): no new spring and no new number.
//
// THE PICTURE. Where the time map changes in target view, the picture goes
// from THE MAP AS PAINTED (`from`, the displayed map,
// AppState::displayed_target_warp_frame_map) to THE LIVE MAP (`to`) on one
// share s, 0 to 1, overshooting as the spring does and settling: the shown
// map is blend_warp_frame_maps(from, to, s) (warp_frame_map_view.h, THE ONE
// FUNCTION: each source instant at (1 − s) of its old place and s of its new,
// in target frames, the breakpoints the union of both maps', non-decreasing
// on every frame by its hold on the share, proved there). THE CAMERA STANDS
// WHILE IT RUNS WHERE THE ACT MOVED NONE, AND RIDES THE SHARE WHERE IT DID
// (THE LADDER's THE CAMERA RIDES THE BLEND, the rule's one statement: the
// flight's spring is then the share of both). Under a camera standing, a
// tempo step of a marker that defines no label changes the map after its
// marker alone, so what lies left of it stands and what lies right of it
// stretches or gathers into its new place (one that DEFINES A LABEL re-times
// every reference to it too, the earlier ones among them, so there the
// picture before the marker moves with the blend as well). THE ACT IS AT
// ONCE: the
// stores, the live map, the domain's total, the cursor, the selection, the
// camera, the walls, the render's trigger and every decision read the live
// map from the act's instant; the shown map is presentation alone.
//   ITS ONE READER FOR THE PICTURE is the plate's input
// (GuiPaintHandler::compute_waveform_render_inputs: the shown map in place
// of the live map, the live map beside it as the map the bars are cut
// through, and one word naming both), and EVERYTHING LAID
// THROUGH THE PLATE'S MAP OR THE DISPLAYED MAP IT PROMOTES FOLLOWS with no
// code of its own (read 2026-12-07): the flags (the flag pass lays through
// the plate's map; an exit's record at its frame's place on it), the trim's
// scrim and its Begin flag (trim_scrim_columns, trim_flag_places, through the
// displayed map), the phase-reset lead-in's band (phase_reset_overlay_band,
// the displayed map), the flags' hit boxes (the pass's stash) and the item
// hit tests (displayed_or_live_target_map). TWO PLACES ON SCREEN ARE A LIVE
// FRAME'S AND TAKE THE ONE ARM (shown_sample_of_live_frame, app_state.h: a
// live frame's source instant through the live map, then its place on the
// shown map): THE PLAYHEAD — its line and its bar (playhead_exact_x,
// playhead_shown_sample) — and THE TRIM'S END FLAG, which stands on the
// trim's last live frame (trim_flag_places). WHERE THE ACT LEFT THE PLAYHEAD
// RESTING ON A FLAG (`line`, judged at the start on the live map,
// playhead_flags), its line stands on that flag's painted place on every
// frame — the flag painters' own expression through the very map the plate
// was drawn through (frame_to_paint_sample on `shown`) — so flag, stem and
// line are one thing and the bar stays out of the lane over it (the one
// predicate, playhead_rests_on_flag, judged as painted); at the landing the
// place is the cursor's exactly. The ruler and the hover line read the
// target time and no map: they stand, truthful. THE SCANNER RUNS UNDER NO
// BLEND: its place is the bound buffer's live frame, so a play standing
// starts none and a play's start lands one (an act's entry; the step's
// comparator for a play the tick starts, the A/B audition's legs); every
// marker edit stops play first in any case.
//
// ONE ANIMATION AN ACT (THE LADDER's rung, above). IN UNISON with the act's
// own flag motions, which start on the same frame: an enter, an exit (its
// record at its frame's place on the shown map), a resize, and A MOVE ASKED
// ON A MAP CHANGE — an undo's, a redo's or their held walk's moved marker
// (ask_flag_restore; FlagMoveBasis::to_map) — which runs from its place
// under the map as painted to its committed place under the live map on the
// blend's own spring, so its place is the blend's arithmetic on its two
// frames and the pass, which lays a moving flag at its Move's place alone,
// never moves it twice (render.h's A MOVE is the blend's one-mark case).
// UNDER THE SLIDE: an act with a slide standing lands its map at once, a
// re-render, and the Moves it asked with it, each flag at its committed
// place (settle_map_blend); a switch of tab, of audio view or of the history
// view's bit is another picture and lands it too. BESIDE THE LANE'S SWITCH
// IT RUNS (THE LADDER): an act that switches the Warp / Phase Reset column
// and changes the map glides as any does, the collapsing and the expanding
// flags laid through the shown map. UNDER A
// CAMERA THE ACT MOVED THE CAMERA RIDES THE BLEND (architect 2026-12-25; THE
// LADDER's THE CAMERA RIDES THE BLEND), AND A MOVE RUNS WITH BOTH: a Move's
// two places are the displayed domain's, its start its flag's place under
// the map as painted, and the first frame's camera is the camera shown, so
// the flag leaves from the x it was painted at and flag and picture travel
// together; A MOVE OF THE HOLD POSTURE STAYS HELD AND RIDES THE FLIGHT'S
// SHARE (render.h's A MOVE, THE HOLD POSTURE), standing in the held column
// while the picture comes to it. WHERE THE BLEND RUNS AND NO CAMERA RIDES IT
// (the act moved none, or one with no visible travel) a held Move is let go
// of its hold and runs as asked (end_camera_act).
//
// WHERE IT STARTS (start_map_blend, the start's one body). ITS TWO CALL
// SITES, THE ONE ENUMERATION:
// THE END OF AN ACT (end_camera_act's settle_map_blend), where the picture's
// terms hold — no slide stands and its picture is
// the one it began on but for the map (GuiInputHandler::map_blend_stands_over)
// — WHATEVER ITS CAMERA DID: the act changed the map (THE ACT THAT CHANGED
// THE MAP, below), or its entry landed a blend that goes on (A RE-WARP WHILE
// ONE MOVES, below); an act that did neither finds the two maps' words equal
// and starts nothing —, the acts being the chrome's, the car's and the
// close's and THE PEN'S TWO ENDS THAT ARE ACTS (THE CAMERA IN FLIGHT, WHICH
// MOVES): THE VALUE DRAG'S LIFT (GuiInputHandler::lift_value_drag; AT THE
// VALUE DRAG'S LIFT, below: from the mix its tempo arm's pen held in target
// view, as painted, the hand having let go of the share ahead of the act)
// and THE EMPTY STRIP'S DOUBLE-TAP DROP —, and THE TEMPO DRAG'S LIFT
// (GuiInputHandler::lift_tempo_drag; architect 2026-12-24), outright, from
// the mix the pen held, as painted (THE HAND-HELD SHARE, below), which moves
// no camera and is no act. AND WHERE ALL OF THESE HOLD: target view with
// audio and no load; the live map's word differs from the map as painted (a
// change the plate has not yet shown; over a cold displayed map the map as
// painted reads live, act_painted_target_map, so there is nothing to leave
// and nothing travels); the live map built; no play standing (the scanner,
// above); no page of the chrome over the lanes (canvas_scroll_veiled); the
// system
// animates (gui_animators_enabled; the one term a PACED start does not
// answer to, THE PACED SHARE, below); NO HAND HOLDING THE SHARE
// (map_blend_hand_holds, app_state.h: the tempo drag, or the value drag's
// tempo arm in target view — a spring starts under no pen that holds the
// share, THE HAND-HELD SHARE); and some instant
// travels on screen's scale. Else the live map is painted at once, as every
// road painted it. ITS ANSWER SAYS WHICH (GuiMapBlendStart): STARTED;
// NOTHING TRAVELS, every term holding and the two maps placing every instant
// alike, which an act's end reads as the same picture for its camera (THE
// CAMERA IN FLIGHT, WHICH MOVES); or REFUSED, a term failing. WHAT IT
// MEASURES IT KEEPS for a flight that takes its share (GuiMapBlend::
// travel_px and Carry; fly_camera). THE ACTS THAT REACH IT THROUGH AN ACT'S
// END, with nothing special to them and nothing raised in their
// bodies (read 2026-12-07, and again 2026-12-25: every writer of the live
// map's key — the warp store, the engine scale, the audio): the tempo step,
// Up and Down, singleton or group (warp_tempo_write_tail), the Left / Right
// nudge of target view (the same tail on the focus's governor; architect
// 2026-12-24), the value drag's lift (the same tail), the flag editor's
// commit and the label paste (one tail), Disable, Toggle Inherit, Delete
// and the drop, undo and redo, the car's two, and the held walk (its Moves,
// asked at its head through the map as painted, re-aimed at its last step
// at the map it lands on, Undo::walk_history; the walk shows its last map's
// blend). THE WRITERS THAT STAND UNDER ANOTHER TERM, at once: the history
// view's warp revert leaves the view, another picture; Load in Place leaves
// the view too, or, from the render player's page, replaces the stores the
// map as painted was drawn from, which goes cold with them
// (reset_displayed_target_basis); a piece's load the same. (No engine key
// is committed under the Settings page since 2026-12-09: the engine scale
// is written by the load, Load in Place and the undo restore alone. Flatten,
// the iteration bounds and the tie write spelling or session fields: the
// map's word stands.)
//   THE ACT THAT CHANGED THE MAP — ITS RE-WARP GLIDES WHATEVER ITS CAMERA
// DID, AND A CAMERA IT MOVED GLIDES WITH IT (architect 2026-12-24, of the
// warp drop and the warp delete: "then just apply the same gliding motion
// after the drop. So a drop or a delete happens instantly, but then causes a
// gliding motion so that the waveform catches up."; 2026-12-25, every act:
// undo and redo, their held walk, the editor's commit, Disable, Toggle
// Inherit, a tempo step whose re-land pages; and the camera, THE LADDER's THE
// CAMERA RIDES THE BLEND). THE TERM IS DERIVED AT THE
// ACT'S END AND RAISED BY NO BODY (settle_map_blend): the live map's word
// there against the word the act's entry read (GuiCameraPicture::map_hash),
// so a new writer of the map inside an act glides with no line of its own.
// THE ACT IS AT ONCE: the store, the selection, the cursor and the brain's
// camera, its landing, stand on the live map from the act's instant, AND THE
// PICTURE RUNS FROM THE MAP AS PAINTED TO THE LIVE MAP — under the camera
// standing where the act moved none, and from the camera shown to that
// landing on the one share where it moved one (the drop's centering at the
// working zoom, its held column under the hold posture, the keep-visible
// page of a delete's or a tempo step's re-land, the kick's reclamp of a
// shortened song, a restore's page of a marker off screen, its framing
// of a group, the zoom-out among it, its singleton's held column, a flight
// standing at the act's entry). So the first frame shows the picture as it
// was painted, from the camera it was painted from. EACH SOURCE INSTANT GOES
// FROM ITS PLACE UNDER THE OLD MAP TO ITS PLACE UNDER THE NEW, and on screen
// from where it was painted to where it lands: a focus whose image the
// change left standing (a tempo step's marker that defines no label, its
// undo) travels by the camera's move alone, what the map re-timed gathering
// or stretching beside it, and a focus whose image moved (a definition
// re-timing an earlier reference, a cut piece, a nudged marker) arrives in
// the column the act's camera chose for it — the center, the held column,
// the page's place (the edge column where the act carried it out, 5 % in
// where it found it out) — from where it stood on the glass, off screen where that
// is, its flag, laid through the shown map (a new or restored one entering
// in unison), and the playhead's line on it (the blend's `line`) one thing;
// a delete's or a restore's exits stand at their frames' places on the shown
// map, and a restore's Moves run with it (ONE ANIMATION AN ACT, above).
// EVERY OTHER TERM OF THE START STANDS (a slide, a change
// of tab, audio view or the history view's bit, a play, a page, "Remove
// animations", a hand holding the share): there the live map is painted at
// once, and the act's camera stands at once with it.
//   A WALK KEEPS THE MAP AS PAINTED AT ITS HEAD (architect 2026-12-25;
// keep_act_painted_map, Undo::walk_history's one call). A held Undo or Redo
// runs every step's switches, and a step of the other audio view between two
// of this one flips the view twice; the S/T chokepoint clears the displayed
// map at each flip (the picture it described is the view's it left), and no
// frame paints inside the walk to promote another. So a walk that begins and
// ends in target view on one tab would find no map as painted at its end and
// land its re-warp at once, where its rule is ONE GLIDE FROM THE PICTURE
// BEFORE THE WALK TO ITS LAST MAP: the picture on the glass is still the one
// painted before the hold. The walk therefore puts that map in THE ACT'S SEAT
// at its head (GuiMapBlend's seat, the map a running blend's entry keeps
// there in any case), and the act's end starts from it through the one
// reader (act_painted_target_map), under the seat's own picture terms: a
// walk that ends on another tab, audio view or history bit reads no seat and
// stands at once by its own term. NO OTHER ROAD KEEPS IT: every writer that
// stands at once on the cold basis (Load in Place from the render player, a
// piece's load, a single step that crosses the audio view) is no walk, and a
// walk's steps reset no basis but through that flip. THE FLAGS OF SUCH A
// WALK HAVE NO MOTION OF THEIR OWN (Undo::walk_history asks the pairing only
// where every step stands in the picture and the column it began in): each
// is laid through the shown map at its committed frame from the first
// frame, riding the picture as every mark does.
//   AN ACT THAT CHANGED NO MAP STARTS NOTHING OF ITS OWN, AND THAT IS WHY
// THE TERM IS THE MAP'S OWN WORD and never an ask raised in a tail: with no
// blend landed at its entry the two maps' words are equal at its end and
// the start answers that nothing travels, so an undo or a redo that changes
// no map keeps its camera's flight exactly. OVER A RUNNING BLEND its entry
// landed, a zoom key, Center or an undo of a phase-reset entry lets it go on
// (A RE-WARP WHILE ONE MOVES, below).
//   AT THE VALUE DRAG'S LIFT THE MAP'S WORD DOES NOT CHANGE INSIDE THE ACT
// (GuiInputHandler::lift_value_drag; architect 2026-12-25): the drag's
// motions wrote the store, and in target view its tempo arm held the blend
// at the hand's real value between two cents (THE HAND-HELD SHARE, below).
// THE HAND LETS GO OF THE SHARE AHEAD OF THE ACT'S ENTRY, with no landing,
// so the entry seats no blend and the term there is the start's own — the
// map as painted, the mix the last painted frame showed, is not the live
// one, the nearest cent's, and the start is no hand-over —, and a camera
// the commit's tail moved (the reseat's page where the flag rode the picture
// off the window, the kick's reclamp) rides that blend as under any map
// that moves the picture (end_camera_act). HOW FAR: half a cent of travel
// at most where the last motion's mix was painted. A lift that wrote no
// map and held no mix (a bound's drag, a drag in source view, a hold an
// act's entry landed while the pen rested) finds the two maps' words equal
// and starts nothing; where the hold was let go and a term refuses the
// start, the live map is painted at once.
//   WHAT RUNS WHERE A DROP CHANGES NO PICTURE (the usual copy, the new
// breakpoint on the line that was there; the Drop key's and the double
// tap's alike): the map's word differs, so the start is asked and finds a
// travel of floating-point residue, far under its at-rest test. A camera
// the drop's seat moved rides that blend, the motion the camera's own
// travel; where the residue is exactly nothing the picture is the same and
// that camera flies by its marks, the new flag entering alike in both; and
// with no camera moved the blend's own spring shows the picture as painted
// on its first frame and rests at its first stepped one — nothing moves. (A
// drop onto the frame-0 seed changes no word: that act changed no map, and
// its camera flies by its own rule.)
//   THE HAND-HELD SHARE — THE TEMPO DRAG'S PICTURE, AND THE VALUE DRAG'S
// TEMPO ARM'S IN TARGET VIEW (architect 2026-12-24, the tempo drag, its
// rule at the head of tempo_drag.h; 2026-12-25, the value drag: "value drag
// should stretch the waveform continuously and then round at the end, just
// like horizontal drag of the next marker does right now", its rule at the
// head of value_drag.h; GuiMapBlend::held, its one writer hold_map_blend,
// whose two callers are those drags' motions; WHICH HANDS HOLD IT is one
// predicate, map_blend_hand_holds, app_state.h). While the pen drags a warp
// flag in target view — sideways with the lamp dark, the tempo of the
// marker before it; vertically under the lamp, its own — THE BLEND IS HELD
// BY THE HAND: `from` is the candidate map of the cent beside the one in
// the store, `to` the live map as ever, and THE PEN SETS THE SHARE at every
// motion — the tempo drag's so that the grabbed flag stands exactly under
// the pen, the value drag's the fraction of a cent the hand's travel stands
// at —; no spring steps. IT IS THIS BLEND AND NO SIBLING, so its one reader
// for the picture and everything that follows the plate's or the displayed
// map (THE PICTURE, above) read the held mix with no term of their own, and
// EACH RULE HERE HOLDS OF IT AT THE RULE'S OWNER:
//   * `to` IS THE LIVE MAP: the drag writes the store when the nearest cent
//     changes and seats the hold again in that same event, so the step's
//     comparator ("a live map that is not the one it runs to") never finds
//     it stale, the bars are cut through the store's map (a new cut at each
//     cent, as a re-warp's first render) and a live frame's shown place
//     (the playhead off its flag, the trim's End flag) reads true;
//   * THE STEP (step_map_blend) lands it on every comparator term a spring's
//     blend lands on but one, and on one of its own: held with no hand
//     holding it (the force-end's commit alone); it steps no spring, and THE
//     SYSTEM'S ANIMATIONS GOING OFF IS A SPRING'S TERM ALONE — the hand's
//     own motion is no animation, as a pan is none;
//   * THE TICK invites no frame for it: each motion owes its own, one
//     rebuild a painted frame, and a pen at rest asks none;
//   * THE ONE LANDING lands it as any (an act's entry, a contact on the
//     canvas): the live map painted, and the pen's next motion holds the mix
//     again. AN ACT'S ENTRY LANDS IT EVEN WHILE ITS DRAG STANDS, AND THAT
//     STAYS (2026-12-24): an act decides on the live map, and acts do run
//     under a standing gesture — the platform's close, which ends the
//     gesture itself and then asks and saves, and the chrome's dismissal of
//     a timed notice. So an event that opens an act while the pen rests
//     mid-drag — also one its owner then consumes, as a returning audio
//     focus is (the media hook's bracket opens before the car's transport
//     reads the kind) — snaps the held picture to the store's whole cent
//     until the pen's next motion, and A LIFT BEFORE THAT MOTION IS AT ONCE
//     (nothing is held to glide from). The store and the drag's undo
//     payload are untouched by it;
//   * NO SPRING STARTS UNDER IT (the start's term, above), and NONE IS
//     RUNNING WHEN THE DRAG BEGINS: its contact's down landed one;
//   * THE LIFT lets go of the share and STARTS THE BLEND as any is started,
//     from rest, FROM THE MAP AS PAINTED to the live map, the nearest
//     cent's — half a cent of travel at most where the last motion's mix
//     was painted, more where a last motion arrived with the release and
//     was never painted (tempo_drag.h's THE LIFT) — or paints the live map
//     at once where the start's terms refuse (lift_tempo_drag). THE VALUE
//     DRAG'S LIFT lets go the same way AHEAD OF ITS ACT'S ENTRY, and the
//     act's end starts it, a camera the commit's tail moved riding it (AT
//     THE VALUE DRAG'S LIFT, above; lift_value_drag).
// A share of 1 (a wall, a pair of one cent, the hand's value on a whole
// cent, a marker whose tempo moves no picture) is no mix and stands landed.
//   THE FLOWN SHARE (GuiMapBlend::flown; THE LADDER's THE CAMERA RIDES THE
// BLEND, the rule) is the hand-held share's sibling: THE CAMERA'S FLIGHT
// SETS THE SHARE at each frame it steps (place_camera_frame), and this
// blend's own spring does not run. `from`, `to`, the shown map, the line and
// the one reader for the picture are as ever. The step's comparator lands
// it as any, and it then lets go of its flight; the tick invites no frame of
// its own (the flight's does); the flight's rest, and each landing of the
// flight at once, land it on the same frame; an act's entry lands it beside
// the flight's seated landing, and the act's end puts both back as they
// stood, retargets both, or leaves it landed, by THE CAMERA RIDES THE BLEND.
// (Where a held key's run paces the share, the flight's spring only carries
// it, OR THE FLIGHT'S LEG DOES where that flight stands on its spring: THE
// PACED SHARE, next, WHERE THE SHARE LIVES and THE LONG WAY IN. The flight
// then sets the blend's share from the leg, and its own spring is the
// camera's alone.)
//   THE PACED SHARE — UNDER A HELD KEY'S RUN THE PICTURE RIDES FROM CENT TO
// CENT AT A STRAIGHT PACE, NO SPRING (architect 2026-12-25, of the held
// tempo step: "it
// should move fluidly when key repeat is held, though it should continue to
// step when a single step is given"; GuiMapBlend::paced; THE RULE'S ONE
// STATEMENT, its bodies start_map_blend and step_paced_share,
// canvas_scroll.cpp). A key that repeats while held
// (redesign_button_repeats, app_state.h; the chrome's run, UiKeys.Repeat)
// sends a step every period of the system's key repeat, and a spring started
// again at each step ripples the picture's speed, the period beating against
// the frame. So WHERE AN ACT IS A STEP OF A RUN AND CHANGED THE MAP — Up and
// Down's tempo step and the Left / Right nudge of target view, through their
// one tail (warp_tempo_write_tail) and by no line of their own: the term is
// the act's, never a key's — THE SHARE IS PACED. THE RUN'S RIDE IS UNDER THE
// HAND, AS A DRAG IS, SO IT RIDES NO SPRING (the Doctrine's ANIMATE BY
// DEFAULT: under the hand everything is at once), AND ITS PACE IS THE
// SYSTEM'S, NO NUMBER OF OURS (key_repeat_period_s, app_state.h:
// ViewConfiguration's key-repeat delay, the period the chrome posts the
// steps at).
//   AND EVERYTHING ELSE A RUN'S STEP MOVES ON THE CANVAS RIDES THE SAME
// PACE, ON THE SAME LEG (architect 2026-12-25, of the run's stop: "The dead
// stop seems the more natural one. I don't think a spring at release would
// make sense. So if a spring on release is used in source view ... then it
// should be removed."): THE CAMERA where the step moves it and no map moves
// the picture (THE CAMERA IN FLIGHT's A RUN'S STEP PACES ITS CAMERA, above:
// the held column's scroll, the edge follow) and A FLAG'S MOVE (render.h's
// A MOVE, UNDER A HELD KEY'S RUN: the nudged marker's flag). THE PACE, THE
// PERIOD, THE LEG AND ITS CLOCK, THE RUN'S END AND "REMOVE ANIMATIONS" ARE
// STATED HERE, ONCE, FOR ALL THREE; those two paragraphs say only what is
// the camera's and the flag's. Where the bullets below say "the share" and
// "the store's cent", read for them the flight's share and its landing, the
// Move's place and its committed place.
//   * A STEP IS STILL AN ACT, AT ONCE: the store, the label, the cursor,
//     the brain's camera and its landing stand on the live map from each
//     step's instant, every decision as ever; no step is delayed and none
//     dropped. ONLY THE PICTURE'S ROAD from the map as shown to the live map
//     changes: a straight pace in place of a spring started again at each
//     step.
//   * THE START (start_map_blend, at the step's act's end; the act's bit,
//     GuiCameraFlight::run_step, raised by the commands' door on the
//     KeyTap's run bit; THE LEG, T and its clock, is the act's, one body
//     for every motion of the step, act_run_leg): the share from 0 on the
//     map as shown to 1 on the live map
//     in the time T, at the pace 1 / T, ON A CLOCK: the seated one, the
//     last painted frame's, so the leg's first frame steps from the map as
//     shown; from rest, the step's instant. T IS ONE PERIOD AFTER THE
//     LARGER OF TWO TIMES, both counted from that clock: the time the ride
//     it lands on still had (the seat's; nothing from rest, or over a
//     spring's blend), and the time since the clock.
//     WHAT THAT GUARANTEES, AND NO MORE:
//       - WITHIN A LEG THE SHARE IS LINEAR IN FRAME TIME: every source
//         instant moves at one speed from the leg's first frame to its
//         arrival;
//       - A LEG ENDS ONE PERIOD AFTER THE RIDE BEFORE IT WOULD HAVE, ONLY
//         WHERE ITS STEP CAME BEFORE THAT RIDE RAN OUT; there the step's
//         own earliness changes nothing;
//       - IN THE USUAL STATE IT DID NOT. The chrome posts each step a
//         period after the last one ran (UiKeys.Repeat), so the steps come
//         a little slower than the pace, and each finds the ride before it
//         just arrived or a fraction of a frame short. Where no frame has
//         painted that arrival, the seat finds the ride live at the last
//         painted frame's share, a fraction of a cent short, and the leg
//         covers that fraction and the new cent in THE TIME SINCE THAT
//         FRAME'S CLOCK AND ONE PERIOD. Where a frame did paint inside the
//         wait, the ride has landed and the picture stands on its cent
//         until the step; the leg then starts from rest at the step's
//         instant and takes one period;
//       - SO A LEG'S PACE FOLLOWS ITS OWN STEP'S LATENESS, lower by about
//         the lateness over the period, and two legs differ in speed as
//         their steps differ in lateness: the ride is straight within each
//         step's leg, and from leg to leg only as even as the chrome's
//         steps are regular. No frame steps backward (the clock never runs
//         back, step_paced_share).
//     OVER A SPRING'S BLEND IN MOTION (a glide the run begins inside; the
//     car's Previous under a run, an undo's glide) THE STEP TAKES THAT
//     GLIDE'S REST WITH ITS OWN CENT IN ITS ONE PERIOD.
//   * EACH FRAME (step_map_blend; step_camera_flight where a camera rides;
//     step_flag_widths for a Move's place, step_paced_place)
//     moves the share by the pace times the frame time since its clock,
//     HELD AT 1, NEVER PASSING THE STORE'S CENT, where it lands as any
//     blend lands: a run whose next step has not come (the wall where the
//     key greys; the wait for a late step with a frame inside it) stands on
//     the store's cent, and the next step starts from rest. THE TICK
//     INVITES ITS FRAMES as a moving blend's (tick_map_blend, or the
//     flight's): no timer of ours.
//   * WHERE THE SHARE LIVES: in the spring that carries it, its velocity
//     the pace and its clock the last frame's; the bit says who steps it.
//     THREE CARRIERS, by what flies beside it: the blend's own spring where
//     no camera rides it; the flight's spring where a paced flight carries
//     it (THE FLOWN SHARE, above: a paced share may be flown;
//     GuiCameraFlight::paced); and THE FLIGHT'S LEG where the flight stands
//     on its spring (THE LONG WAY IN, below; GuiCameraFlight::leg,
//     blend_on_leg), that spring then no carrier of the share at all. So the seat's velocity and clock, a retarget's rate, a
//     held Move's place and the camera's placement read it with no term of
//     their own, and A CAMERA A STEP MOVED RIDES THE SAME SHARE, ONE MOTION
//     (THE LADDER's THE CAMERA RIDES THE BLEND, unchanged in which camera
//     rides: the keep-visible edge-align of a re-land, the kick's reclamp
//     of a shortened song, the held column), the flight taking the start's
//     pace and clock in place of its least squares (fly_camera).
//   * THE LONG WAY IN — A RUN BEGUN WITH ITS SUBJECT OFF SCREEN BRINGS ITS
//     CAMERA IN ON A TAP'S FLIGHT, AND NO STEP OF THE RUN TOUCHES THAT
//     SPRING (architect 2026-12-25, of a hold that brought the camera in
//     over one period where a tap flies it in over about 350 ms: "the
//     motion is not bad ... it's not instant. That would have been the
//     problem. But ... why can't we slow down the hold to the 350
//     milliseconds? ... The 100 seems neither here nor there."; and, to a
//     form that would have hidden the steps' ripple inside the flight: "I
//     think the 350 milliseconds or so sounds right. But not as a means of
//     hiding a defect. The even pace should be applied there too. I'm
//     asking, does wobble to be removed, not because I can see it, but
//     because it should just not be there in practice if we can be avoided
//     at all."). THE RULE'S ONE STATEMENT, IN EITHER AUDIO VIEW; its state
//     GuiCameraFlight's THE LEG, its bodies end_camera_act, fly_camera,
//     rebase_flight_leg, camera_at_share and step_camera_flight
//     (canvas_scroll.cpp). TWO MOTIONS AT ONCE, ADDED:
//       - THE LONG WAY IS ONE FLIGHT ON THE SPRING, A TAP'S, STARTED ONCE.
//         What tells it is a fact of the act and no number: the step FOUND
//         its subject off screen (GuiCameraFlight::found_write, Viewport's
//         ONE METHOD OF PAGING) and its keep-visible paged it 5 % in. That
//         step starts the flight as a tap starts it — from rest, or as a
//         tap retargets one in the air —, its at-rest test the camera's
//         own. Where the step's map moves the picture the flight still
//         carries the blend (the shown song's walls each frame, every
//         landing as ever), BUT THE BLEND'S SHARE IS THE PACE, in the
//         flight's leg and not in its spring.
//       - EVERY LATER STEP OF THE RUN, WHILE A SPRING'S FLIGHT STANDS IN
//         THE AIR, RE-BASES THE LANDING AT THE PACE AND NEVER STARTS OR
//         RETARGETS THE SPRING (rebase_flight_leg): what the step added to
//         the brain's landing — the little an edge follow, a held column or
//         a shortened song's reclamp moves it, or nothing — goes into the
//         flight's leg, a share p on the step's own leg (act_run_leg), and
//         THE CAMERA SHOWN IS THE SPRING'S PATH TO ITS OWN LANDING PLUS THE
//         OFFSET THE LEGS HAVE BROUGHT. So the subject's road on the glass
//         is the tap's flight exactly, and what a step carries rides the
//         pace exactly, as with no flight at all. A SPRING'S FLIGHT A TAP
//         LEFT IN THE AIR IS SERVED ALIKE (Center, then a hold at once):
//         its tail runs out on its spring under the steps.
//       - THE LEG AND THE SPRING END EACH IN ITS OWN TIME: the leg arrives
//         at the pace and stops dead, landing its blend alone, and the
//         flight flies on; the spring rests by its own test, and a leg
//         still riding goes on under it; the flight lands when both have.
//         THE RUN'S END TELLS NEITHER ANYTHING: a release inside the
//         fly-in lets both run to their ends.
//       - WHAT STILL RIDES ONE SHARE: a run's step that moves its camera
//         with NO spring's flight in the air and found nothing — the edge
//         follow, the reclamp, the held column from rest — rides the paced
//         share as above (WHERE THE SHARE LIVES; A RUN'S STEP PACES ITS
//         CAMERA), and later steps over that paced flight hand it on at the
//         pace, as ever: no spring is in it.
//       - "REMOVE ANIMATIONS": no spring runs, so the long way stands at
//         once, a tap's own answer there, and the step's leg paces on under
//         the camera standing.
//       - EVERY LANDING OF A FLIGHT OR OF A BLEND LANDS THE LEG WITH IT, BY
//         ITS OWNER: an act's entry seats the brain's landing, the legs'
//         whole offset in it, and lands a blend on the leg with its leg
//         (land_map_blend), the seat keeping both for the act's end; an act
//         that left them untouched puts them back as they stood; A TAP FROM
//         ANOTHER KEY THAT FLIES ITS CAMERA OR CHANGES THE MAP retargets
//         the spring by a tap's rule, from the camera shown to its landing
//         (fly_camera clears the leg: a tap, no step of the run); a play's
//         start, a page and a switch of picture land the map and its leg
//         by the blend's own comparator and landing; a contact stops the
//         flight where it stands, the leg with it.
//       - WHERE IT DOES NOT REACH, AND THE SHARE IS ONE AS ABOVE, TWO
//         CASES. A STEP THAT CHANGES THE ZOOM'S LEVEL UNDER A SPRING'S
//         FLIGHT: the leg carries frames at one level, so there the step
//         takes the flight (fly_camera with the blend's paced share: the
//         spring is replaced, the leg put by) and the rest of the page and
//         the zoom run together in that step's one period. PLAIN USE BUILDS
//         IT ONE WAY: a run begun zoomed in so far that the song is a
//         little longer than the window, whose first step pages (the
//         subject past the edge) and whose next shortens the song until it
//         fits, the kick's reclamp lowering the level to the whole song —
//         a held Up on a selection that re-times the whole piece, about a
//         hundredth of it a step. The page it cuts short is no longer than
//         the song stood out past the window when the run began. AND A
//         STEP THAT MOVES ITS CAMERA AND CHANGES NO MAP
//         OVER A TAP'S FLIGHT STILL CARRYING THAT TAP'S BLEND ON ITS
//         SPRING, which is retargeted with that blend as a tap retargets
//         it; no press of plain use was found for it.
//   * THE RUN'S END TELLS THE BLEND NOTHING (KeyRunEnd is the target
//     render's alone, GuiInputHandler::on_ui_command): THE RIDE GOES ON TO
//     THE STORE'S CENT AND STANDS THERE, as it does at a wall, and no spring
//     takes it. So every run ends the same way: the picture reaches the
//     last cent at its leg's straight pace and stops on it. WHY NO SPRING SETTLES IT:
//     the chrome learns of the release only at the next step's own time
//     (UiKeys.Repeat's run() finds the button no longer pressed), so the
//     end reaches the door about one period after the last step, which is
//     when the ride arrives on its cent, each leg ending one period after
//     its step. A spring handed the share there would carry the whole pace
//     with nothing, or a varying fraction of a frame's travel, left to go,
//     and would pass the cent and come back by an amount that changes from
//     run to run. And the run's ride is under the hand: it rides no spring,
//     to its end.
//   * "REMOVE ANIMATIONS" STOPS NO PACED SHARE (the hand's own motion is no
//     animation, as a pan and a held share are none): the start waives that
//     one term (map_blend_may_run) and neither step lands on it. The ride
//     runs to its cent there too; nothing of it is a spring's at any time.
//   * EVERY OTHER RULE HERE HOLDS OF IT AS OF ANY BLEND: the start's other
//     terms (a slide, a play, a page, a hand holding the share) refuse it
//     and the live map is painted at once; the one landing lowers the bit;
//     an act's entry (the car's keys under a run) lands it and keeps the map
//     as shown, the pace as its velocity and its clock, with the time it
//     still had; AN ACT THAT CHANGES NO MAP LETS IT GO ON PACED in that time
//     (a flown one is put back as it stood, the bit with it), and one that
//     changes the map and is no step of the run starts the spring from the
//     map as shown with the pace carried, as over any moving blend; a
//     contact on the canvas lands it, and the door then refuses the run's
//     steps; the comparator lands it at a play, a page or a switch.
//   * A SINGLE TAP IS NO RUN: its KeyTap carries no run bit, the act's bit
//     stays down and the start is the spring's.
// THE STORE LEADS THE PAINTED PICTURE BY MORE THAN ONE CENT between a step's
// arrival and the next paint: by the new cent and whatever the ride before
// had left at the last painted frame (up to a frame's travel where that
// ride was on time, more where legs were stretched), the lead then falling
// straight through the leg to nothing at its arrival. Every act's entry
// lands the ride, so no decision reads a picture behind the store.
//   A RE-WARP WHILE ONE MOVES (Magnify's toggle mid-flight the precedent: never
// restarted from rest) starts again FROM THE MAP AS SHOWN, the motion's
// velocity carried — the old share's velocity on its travel, re-based on the
// new travel by least squares over every breakpoint of the two (one source
// instant is the camera's re-base exactly, its velocity over the travel's
// ratio; where a camera rides the new blend its travel and its rate are
// terms of the same sums, fly_camera) AND ITS CLOCK KEPT (GuiSpring::
// hand_over, the seat's clock;
// architect 2026-12-09: the picture is moving, so the first frame steps by
// the time since the map as shown was painted instead of standing a beat in
// mid-air). AN ACT THAT CHANGES NO MAP WHILE ONE MOVES LETS IT GO ON: where
// that act moves no camera, it starts again from
// the map as shown to the same map, its velocity so re-based and its clock
// kept, which for a linear spring is the same motion: it goes on, frame for
// frame (with the share inside blend_warp_frame_maps' hold, the new pair's
// travel is (1 − s) of the old at every breakpoint, so
// the re-based velocity is the old over (1 − s), the at-rest test the same in
// px, and the trajectory the old one to the floating point's rounding) — a
// flown one is instead put back exactly as it stood, with its flight (THE
// CAMERA RIDES THE BLEND, AN ACT THAT LEFT IT UNTOUCHED) —; where that act
// flies its camera, the blend goes on as that flight's (one share for both);
// and where its camera stands at once by its mark, it goes on alone under
// that camera.
//
// WHAT LANDS IT AT ONCE — land_map_blend, the one landing; ITS CALLERS, THE
// ONE ENUMERATION:
//   * EVERY ACT'S ENTRY (begin_camera_act's seat_map_blend): inside an act
//     the displayed map reads live, so no act decides on or authors against
//     a mid-blend map (the nudge's millisecond, the Moves' committed places,
//     the trim's framing), the map as shown (the blend's own shown map,
//     GuiMapBlend::shown, the picture on the glass whether or not a frame
//     has painted since the last act: seat_map_blend) and the share's
//     velocity and clock (read from the carrier it lives in, THE PACED
//     SHARE's WHERE THE SHARE LIVES: its own spring's; where flown, its
//     flight's spring's, or the flight's leg's where the blend rides the
//     leg)
//     kept for the
//     act's end to start again from, or to put back (above). THE MAP AS
//     SHOWN IS ONE MAP
//     INSIDE THE ACT (act_painted_target_map, app_state.h, its readers'
//     one enumeration): the blend's start and every Move's start read it,
//     so a Move asked meanwhile leaves from where its flag stood on screen
//     and the plate from the picture around it — no flag ahead of the
//     picture, none moving twice;
//   * A CONTACT ON THE CANVAS (catch_canvas_scroll): landed at the down and,
//     on the rows that scroll with the song, the contact swallowed as a
//     fling's catch is — no press aims through a moving picture, ON SCREEN
//     IS AS PAINTED;
//   * THE STEP'S COMPARATOR (step_map_blend; map_blend_picture_left, which
//     the flight's step reads too for a blend it carries), every frame: a
//     switch of tab, of audio view or of the history view; a play standing;
//     a live map that is not the one it runs to (a load, a store write
//     outside an act); a page over the lanes, no audio or a load; the
//     system's animations going off (a spring's term: neither a held nor a
//     paced share lands on it); and its own rest, or a paced share's
//     arrival at its cent;
//   * THE FLIGHT THAT CARRIES IT, at its rest and at each of its own
//     landings at once (land_camera_flight_now), where a writer outside
//     an act overtakes it (camera_flight_overtaken), and in its step
//     (step_camera_flight) where the blend's comparator says its picture
//     left, and where THE LEG IT RIDES ARRIVES: the leg's own end lands the
//     blend alone, the live map painted, and the flight flies on on its
//     spring (THE PACED SHARE's THE LONG WAY IN);
//   * THE HAND'S HOLD WITH NO MIX TO HOLD (hold_map_blend's own landing: a
//     share of 1, an empty candidate map, a live map that did not build,
//     another audio view), THE TEMPO DRAG'S MOTION OVER A PAIR OF ONE
//     CENT OR WITH NO CANDIDATE (TempoDragOps::apply_motion, tempo_drag.cpp)
//     and THE VALUE DRAG'S TEMPO ARM'S MOTION IN TARGET VIEW ON A WHOLE
//     CENT, AT A WALL OR ON A MARKER WITH NO CARRIERS
//     (ValueDragOps::apply_tempo_motion, value_drag.cpp): THE HAND-HELD
//     SHARE's "a share of 1 is no mix and stands landed".
// The landing writes the live map into the displayed one (the map the next
// frame paints, the brain's from that instant) and owes the frame.
//
// THE STEP AND ITS FRAMES (Magnify's pattern, AppState::magnify_spring):
// stepped at each painting frame's own time in the pre-paint hook beside
// Magnify's (step_map_blend), a start from rest's first frame recording the
// time and moving nothing (a hand-over's steps, above); each frame that moves
// it recomputes the shown map and owes the
// plate's synchronous rebuild (Viewport::owe_camera_frame: the lanes damaged,
// no reclamp), whose flush re-lays the flags and
// stages the shown map as the displayed one; while it lives the tick declares
// the waveform's area (tick_map_blend), which invites each frame. A FLOWN
// SHARE'S FRAMES ARE THE FLIGHT'S (THE FLOWN SHARE, above): stepped in the
// flight's step, ahead in the hook, the shown map made there with the
// camera's placement. A PACED SHARE'S FRAMES ARE THESE SAME FRAMES, in
// whichever of the two steps carries it, the share moved by its pace in
// place of the spring and its first frame stepping at once (THE PACED
// SHARE, above). THE PLATE
// MOVES AS THE ZOOM MOVES IT (architect 2026-12-07, on his glass of this
// motion: "I feel like I see some pixelation. Is it using the same engine as
// the zoom for example would? Because if not, it should. That engine has
// been specifically tuned for this type of movement."; render.h's THE
// PLATE'S BARS UNDER THE MAP'S BLEND, the one owner): NO BAR'S CONTENT
// CHANGES FROM FRAME TO FRAME. The bars are cut through THE LIVE MAP it runs
// to, on that map's own target lattice — the landing picture's bars — and
// kept under that map's word (WaveformKeptBars, render.h), the rest
// picture's own key, so the stores hold the rest rows through the blend and
// its landing finds them warm; each moving frame only places them, piece by
// piece of the shown map, each piece at its own step by the zoom's own rung,
// fade band and weight. NO FREEZE STANDS UNDER IT: every member of displayed_basis_frozen
// begins at a contact's down, whose catch lands the blend first, and none
// starts while one stands (start_map_blend's term: nothing publishes a plate
// under the freeze); A TEMPO DRAG, AND A VALUE DRAG'S TEMPO ARM IN TARGET
// VIEW, HOLD THE BLEND ITSELF and are no members (THE HAND-HELD SHARE,
// above), each of their frames placed by this same engine. ITS AT-REST
// TEST is SpringForce's, its least visible change the canvas's quarter of a
// device px (the scrim's, Magnify's and the camera's quarter) of the largest
// travel of any source instant, in px at the zoom standing at the start
// (under its own spring no zoom moves under it: a key's lands it at the
// act's entry, a pinch's contact at the catch; a flown share's test is its
// flight's, the camera's travel summed with this one, THE CAMERA IN FLIGHT,
// 4). AT REST NOTHING: no frame asked, no damage, no
// branch that rebuilds. ITS COST, a moving frame: the shown map's knots
// placed, the bars that enter asked of the producer (the first frame the
// window's bars on the live map, as any map edit's first render; under a
// camera that rides it, each frame the bars its travel brings in, a pan's or
// a zoom's own), the rows
// copied and sent to the GPU, one record a piece a band; the flags' strip
// re-laid. Whether it reads as the zoom does is his glass's to say.

// THE BLEND (AppState::map_blend), the loop thread's alone.
struct GuiMapBlend {
    bool      live = false;
    // HELD BY THE HAND (the rule's THE HAND-HELD SHARE; architect
    // 2026-12-24, 2026-12-25): the pen of the tempo drag, or of the value
    // drag's tempo arm in target view, sets the share and no spring steps
    // it. `from` is then the candidate map of the neighboring cent, `to` the
    // live map as ever (the nearest cent's, the store's), `shown` their mix
    // at the pen's share. Written by hold_map_blend alone, cleared by the
    // one landing and by either drag's lift.
    bool      held = false;
    // FLOWN BY THE CAMERA'S FLIGHT (the rule's THE CAMERA RIDES THE BLEND;
    // architect 2026-12-25): the flight's spring sets the share and this
    // blend's own spring does not run; `from`, `to` and `shown` are as ever.
    // Raised by fly_camera, cleared by the one landing.
    bool      flown = false;
    // PACED BY A HELD KEY'S RUN (the rule's THE PACED SHARE; architect
    // 2026-12-25): the share advances at a straight pace of frame time, set
    // at each leg's start, and no
    // SpringForce runs. It says WHO STEPS the share, not where it lives: the
    // share stays in the carrier it rides — `spring` below; where `flown`,
    // the flight's spring (GuiCameraFlight::paced) or the flight's leg
    // (GuiCameraFlight::blend_on_leg: a flight on its spring under the
    // run) — its `velocity` the pace (share a second) and its clock the
    // last frame's (step_paced_share). Raised by the start
    // (start_map_blend), put back with a flown blend an act left untouched
    // (end_camera_act), lowered by the one landing alone, its arrival on
    // the store's cent among that landing's callers (the run's end tells
    // the blend nothing). Never with `held`. (WHETHER AN ACT IS A RUN'S
    // STEP is the act's own bit, GuiCameraFlight::run_step, handed to the
    // start by the act's end.)
    bool      paced = false;
    // (NO FIELD SAYS AN ACT CHANGED THE MAP: the act's end derives it from
    // the map's word at its two ends, the rule's THE ACT THAT CHANGED THE
    // MAP, settle_map_blend.)
    // THE SHARE s, 0 at `from`, 1 at `to`, on the default spatial pair.
    GuiSpring spring;
    std::vector<WarpFrameMapSegment> from;   // the map as painted at the start
    std::vector<WarpFrameMapSegment> to;     // the live map it runs to
    uint64_t  to_hash = 0;
    // THE SHOWN MAP at the share the last step left (blend_warp_frame_maps)
    // and its word (warp_frame_map_hash): the plate's input while it lives,
    // and the playhead's arm's map.
    std::vector<WarpFrameMapSegment> shown;
    uint64_t  shown_hash = 0;
    // WHAT THE START MEASURED, for a flight that takes the share
    // (fly_camera): `travel_px`, the largest travel of any source instant in
    // px at the zoom standing at the start (the at-rest test's term); and
    // THE CARRY'S SUMS over the new pair's breakpoints, d_new a breakpoint's
    // travel under the new pair and d_old under the pair the act's entry
    // landed (0 where none ran), in displayed frames — their count, the sum
    // of d_new, of d_new squared, of d_old and of d_old times d_new — with
    // the landed share's velocity and its clock (the seat's).
    double    travel_px = 0.0;
    struct Carry {
        double n = 0.0;
        double sum_new = 0.0;
        double sum_new_new = 0.0;
        double sum_old = 0.0;
        double sum_old_new = 0.0;
        double share_velocity = 0.0;
        bool   handed = false;
        GuiSpringClock clock{};
    } carry;
    // THE PICTURE IT RUNS IN (the comparator's terms): the tab and the
    // history view's bit, in target view.
    char      tab_view = 'A';
    bool      history  = false;
    // THE LINE: where the start found the playhead resting on a flag (on the
    // live map), that flag's authored frame; the cursor at the start, the
    // arm's while the cursor stands there.
    bool      line       = false;
    int64_t   line_frame = 0;
    int64_t   cursor     = 0;
    // THE ACT'S SEAT (seat_map_blend, read through act_painted_target_map
    // inside the act and cleared by the act's end): whether the entry landed
    // a running blend and whether a flight carried it (`seated_flown`, the
    // put-back's term, end_camera_act), the map as shown then (`shown`, the
    // blend's own), the share's velocity it had and its carrier's clock
    // (GuiSpring::clock, read before
    // the landing cleared it: its own spring's; where flown, the flight's
    // spring's, or the flight's leg's where the blend rode the leg),
    // handed to the start at the act's end. THE MAP HAS TWO
    // WRITERS AND CARRIES ITS OWN PICTURE (`seated_tab`, `seated_history`,
    // in target view): the entry, for a running blend (that blend's picture),
    // and a walk's head, where none ran (keep_act_painted_map, the displayed
    // map: the picture
    // standing; `seated` then stays false, so the start is a fresh one, from
    // rest). The one reader hands it out only while that picture stands.
    // OF A PACED SHARE THE SEAT KEEPS TWO MORE (the rule's THE PACED
    // SHARE): that the blend landed was a run's ride (`seated_paced`), and
    // the time that ride still had at its clock, in seconds (`seated_left`:
    // what was left of its share over its pace).
    bool      seated          = false;
    bool      seated_flown    = false;
    bool      seated_paced    = false;
    double    seated_left     = 0.0;
    double    seated_velocity = 0.0;
    GuiSpringClock seated_clock{};
    std::vector<WarpFrameMapSegment> seated_painted;
    char      seated_tab     = 'A';
    bool      seated_history = false;
};

// THE BLEND LANDED AT ONCE (the rule's WHAT LANDS IT AT ONCE, the one
// enumeration of its callers): the live map written into the displayed one
// where the blend's picture stands, and the frame owed. Nothing where none
// lives.
void land_map_blend(Viewport& viewport);

// WHETHER THIS ACT'S MOTIONS ARE PACED (the rule's THE PACED SHARE): the act
// is a step of a held key's run (GuiCameraFlight::run_step) and the system's
// key-repeat period is known (key_repeat_period_s, app_state.h; a period
// never sent is no pace, and every motion is the spring's as at a tap). ITS
// READERS: the camera's flight with no blend (end_camera_act) and a flag's
// Move (ask_flag_moves, app_state.cpp). Defined in canvas_scroll.cpp.
bool act_is_paced_run_step(const AppState& app);

// THE ACT'S LEG, THE PERIOD ARITHMETIC'S ONE BODY (the rule's THE PACED
// SHARE, THE START): T = ONE PERIOD AFTER THE LARGER OF TWO TIMES, both
// counted from the leg's clock — the time the ride it continues still had,
// and the time since that clock —, the clock the ride's own (the last
// painted frame's) or, from rest, this instant's. THE RIDE IS WHICHEVER OF
// THE RUN'S STANDS: the asker's own (`own_left` seconds, `own_clock`: a
// flag's Move in the air), the flight's where its share is paced (read from
// its spring, which an act's entry leaves untouched), and the blend the
// act's entry landed (its seat). COMPUTED ONCE AN ACT, by its first asker,
// and kept (GuiCameraFlight::run_leg) for the rest: a step's map, camera
// and flag leave on one clock and arrive together. ITS CALLERS, THE ONE
// ENUMERATION: the blend's paced start (start_map_blend), the flight a
// run's step paces with no blend (fly_camera) and a Move's paced ask
// (ask_flag_moves, app_state.cpp). Defined in canvas_scroll.cpp.
GuiRunLeg act_run_leg(AppState& app, double own_left,
                      const GuiSpringClock& own_clock);

// ONE FRAME OF A PACED PLACE (the rule's THE PACED SHARE, EACH FRAME; render.h's
// A MOVE, UNDER A HELD KEY'S RUN): `place`, a spring that only carries a
// value, moved by its pace (its `velocity`, units a second) times the frame
// time since its clock toward its final position, held there, the clock
// moved to this frame; no SpringForce runs. Returns whether it ARRIVED. ITS
// ONE CALLER: a paced Move's step (GuiInputHandler::step_flag_widths); the
// shares' own stepper is step_paced_share (canvas_scroll.cpp). Defined in
// canvas_scroll.cpp.
bool step_paced_place(GuiSpring& place, int64_t now_ns);

// THE MAP AS PAINTED KEPT IN THE ACT'S SEAT (the rule's A WALK KEEPS THE MAP
// AS PAINTED AT ITS HEAD; architect 2026-12-25) — ITS ONE CALLER the head of
// a walk to a history's end (Undo::walk_history), inside its act and ahead
// of its first step: in target view, where the displayed map is warm and
// the act's entry kept none (no blend ran), the displayed map copied into
// the seat with the tab and the history bit standing, so the act's end
// reads the picture before the walk whatever its steps' flips of the audio
// view cleared. Nothing otherwise. The act's end clears the seat
// (settle_map_blend). Defined in canvas_scroll.cpp.
void keep_act_painted_map(AppState& app);

// THE BLEND HELD BY THE HAND (the rule's THE HAND-HELD SHARE; architect
// 2026-12-24, 2026-12-25) — the held state's one writer, ITS TWO CALLERS,
// THE ONE ENUMERATION: the tempo drag's every motion
// (TempoDragOps::apply_motion, tempo_drag.cpp) and the motion of the value
// drag's tempo arm in target view (ValueDragOps::apply_tempo_motion,
// value_drag.cpp). The shown map is the mix of `other`, the
// candidate map of the cent beside the one in the store, and the live map,
// at `share` of the live one (0 to 1, the pen's), with no spring. `line` and
// `line_frame` are the blend's own: whether the playhead rests on the
// held flag, and that flag's authored frame, so the line stands on the
// flag's painted place. A share of 1, an empty `other` or a live map that
// did not build is no mix: the one landing, the live map painted. The frame
// is owed where the shown map moved (Viewport::owe_camera_frame: one
// rebuild a painted frame, however many motions it holds), and nothing
// where it did not.
void hold_map_blend(Viewport& viewport,
                    const std::vector<WarpFrameMapSegment>& other,
                    double share, bool line, int64_t line_frame);
