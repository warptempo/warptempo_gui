#pragma once
// ANDROID'S SCROLL PHYSICS, PORTED (architect 2026-11-29, the port to real
// Material 3 components: "I wouldn't mind letting the waveform ride with that
// [the stock fling]. I think that would make it feel more stock"; on the
// song's ends, "I will want the waveform to stretch, and I don't care that
// it's a distortion. I think that's the point of the stretch"). The canvas is
// no Android view, so the two pieces of a stock list's motion that live
// inside the framework's widgets are held here, each a port of the Android
// Open Source Project's own code (Apache-2.0; THIRD_PARTY.md), read at the
// tag android-15.0.0_r1 of platform/frameworks/base, every constant beside
// the symbol that owns it in scroll_physics.cpp:
//   * THE FLING'S CURVE — core/java/android/widget/OverScroller.java, the
//     spline arm of SplineOverScroller (its table and its update);
//   * THE EDGE'S STRETCH — core/java/android/widget/EdgeEffect.java, the
//     stretch type's arms alone (onPull, onPullDistance, onRelease,
//     onAbsorb, finish, draw's spring step, dampStretchVector).
// HOW A STOCK LIST FEEDS THEM is RecyclerView's
// (androidx recyclerview/widget/RecyclerView.java, androidx-main read
// 2026-11-29: fling, shouldAbsorb, consumeFlingInStretch,
// releaseHorizontalGlow, pullGlows, absorbGlows, stopGlowAnimations), whose
// two arithmetic rules are here too (gui_fling_destretch,
// gui_stretch_absorbs_lift); the feed itself is canvas_scroll.cpp's.
// WHAT IS NOT PORTED BECAUSE IT IS ANDROID'S OWN AT RUN TIME: the velocity
// (VelocityTracker) and the fling's distance and duration (the distance
// android.widget.OverScroller's fling ends at, the duration
// android.widget.Scroller's for the same velocity, asked once at the lift),
// all three read by CanvasView, whose class comment says why.
//
// EVERY QUANTITY IS EVALUATED AT A TIME IT IS HANDED, never at a clock of
// its own: the canvas evaluates both at each frame's own vsync time (the
// scanner's rule, GuiPlatform::painting_vsync_frame_ns), where the
// framework reads its millisecond animation clock at each draw. NO INTEGER
// PIXEL: the framework's positions are whole px (its views scroll by whole
// px); here they are doubles, the no-grid rule (render.h's `hull`).

#include <cstdint>

// THE FLING'S CURVE: the travel a lift at some velocity still has in it, as
// the platform answered it (signed device px, the finger's own direction:
// positive is rightward; seconds), and its place and speed at a time since
// the lift. SplineOverScroller's SPLINE state: position = distance x
// SPLINE_POSITION(t / duration), linear between the table's 101 samples, the
// velocity that segment's slope — what OverScroller.getCurrVelocity()
// answers during a fling, the number an edge absorbs. Past the duration the
// position is the distance and the velocity 0; AT OR BEFORE THE START (a
// time ≤ 0) the position is 0 (position_at's rule).
struct GuiFlingCurve {
    double distance_px = 0.0;
    double duration_s  = 0.0;
    double position_at(double seconds) const;
    double velocity_at(double seconds) const;
};

// THE SYSTEM'S ANIMATIONS, ON OR OFF (architect 2026-11-30: the stretch
// honors "Remove animations", stock): EdgeEffect asks
// ValueAnimator.areAnimatorsEnabled() at each use and, with the animator
// duration scale at 0, behaves as TYPE_NONE — onPullDistance takes nothing,
// onAbsorb does nothing, draw ends the effect at rest — so a list shows no
// stretch and a fling stops at the wall. MainActivity reads the same answer
// at every onResume (the setting lives in the system's Settings, another
// screen, so the app's return is where it can have changed) and hands it
// down (the JNI contract's nativeAnimatorsEnabled, android_bridge_glue.cpp);
// GuiEdgeStretch's pull_by, absorb and step read it as EdgeEffect does.
// True until the first answer. Any thread (an atomic).
void gui_set_animators_enabled(bool enabled);
bool gui_animators_enabled();

// ONE EDGE'S STRETCH: EdgeEffect's stretch type, one object an end of the
// song as a stock list holds one an edge. `distance` is the framework's
// mDistance, the pull as a fraction of the list's size along the scroll
// (the waveform's width), in [0, 1]; `velocity` its mVelocity, device px a
// second, the spring's own; `pull_distance` its mPullDistance; `time_ns`
// its mStartTime, the instant the spring was last stepped to.
// THREE STATES of the framework's five (STATE_PULL_DECAY and STATE_ABSORB
// are the glow's): Idle, Pull (a contact holds the stretch) and Recede (the
// spring runs it back to 0).
struct GuiEdgeStretch {
    enum class State { Idle, Pull, Recede };
    State   state         = State::Idle;
    double  distance      = 0.0;
    double  velocity      = 0.0;
    double  pull_distance = 0.0;
    int64_t time_ns       = 0;

    // EdgeEffect.isFinished().
    bool finished() const { return state == State::Idle; }
    // EdgeEffect.finish(): at rest at once.
    void finish();
    // EdgeEffect.onPullDistance(deltaDistance, displacement): the pull moved
    // by `delta` (a fraction of the size; negative back toward the edge),
    // never under 0; returns the part of `delta` taken. A pull of 0 on a
    // live stretch CATCHES it: the spring stops and the stretch holds where
    // it stands. (The displacement steers the glow alone.)
    double pull_by(double delta);
    // EdgeEffect.onRelease(): a held stretch starts back, from rest.
    void release(int64_t now_ns);
    // EdgeEffect.onAbsorb(velocity): a fling meets the edge at `velocity`
    // (device px a second, positive into the edge).
    void absorb(double velocity_px_s, int64_t now_ns);
    // EdgeEffect.draw()'s stretch arm, less the drawing: the spring stepped
    // to `frame_ns` over a list `size_px` long (updateSpring), and the state
    // Idle once it rests.
    void step(int64_t frame_ns, double size_px);
};

// EdgeEffect.dampStretchVector: the stretch a pull of `distance` (a fraction
// of the size, clamped to [0, 1] as draw() clamps it) shows — the stretch
// vector's length HWUI is handed, at most about 0.032.
double gui_stretch_vector(double distance);

// RecyclerView.consumeFlingInStretch, one edge's half: a fling travelling
// AWAY from an edge whose stretch still shows takes the stretch down first,
// FLING_DESTRETCH_FACTOR times as fast as it travels. `away_px` is this
// frame's travel away from the edge (positive), `size_px` the list's size;
// returns the travel left to scroll. An edge the travel empties is finished.
double gui_fling_destretch(GuiEdgeStretch& edge, double away_px,
                           double size_px);

// RecyclerView.shouldAbsorb: a lift over an edge whose stretch shows is
// ABSORBED by it — no fling — where its velocity runs into the edge, or
// where the fling it would make is shorter than the stretch showing.
// `into_edge_px_s` the lift's velocity, positive into the edge;
// `fling_distance_px` the length of the fling the platform answered for it.
bool gui_stretch_absorbs_lift(const GuiEdgeStretch& edge,
                              double into_edge_px_s,
                              double fling_distance_px, double size_px);
