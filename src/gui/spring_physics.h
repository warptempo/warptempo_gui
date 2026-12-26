#pragma once
// ANDROIDX'S SPRING, PORTED (architect 2026-12-02, of the waveform at
// MAGNIFY's edge: "just add an animation, something like a something
// expressive style, where the waveform would grow or shrink with a little bit
// of an overshoot"; its spring the theme's default spatial one by his word of
// 2026-12-03, AppState::magnify_spring; the theme's motion scheme Material's
// Standard by his word of 2026-12-04, apk/res/values/hover.xml's
// Base.Theme.Warptempo). Material moves a size on its SPATIAL spring (the
// Motion "How it works" page, read 2026-12-02: spatial springs are for "x
// and y position, rotation, size, rounded corners"),
// and Material Components 1.14.0 runs its own springs through androidx
// dynamicanimation's SpringAnimation over a SpringForce (MaterialButton's
// press morph: MotionUtils.resolveThemeSpringForce on the theme's
// motionSpringFastSpatial). The canvas is no Android view and holds no
// SpringAnimation, so the arithmetic that runs one is held here, a port of
// the Android Open Source Project's own code (Apache-2.0; THIRD_PARTY.md),
// androidx.dynamicanimation 1.1.0, the version the APK links
// (deps/toolchain/material_closure.txt), read at androidx-main's source and
// checked against the 1.1.0 classes' constants:
//   * SpringForce — the underdamped and the critically damped arms of
//     updateValues (the closed forms, each its ratio's as init and
//     updateValues choose them), isAtEquilibrium and setValueThreshold;
//   * SpringAnimation — animateToFinalPosition and updateValueAndVelocity
//     (a final position changed while running: half the step toward the old
//     one, half toward the new);
//   * DynamicAnimation — doAnimationFrame's first frame (it records the
//     time and moves nothing), getValueThreshold (the minimum visible
//     change times THRESHOLD_MULTIPLIER) and setStartVelocity (the velocity
//     a start begins with, mVelocity, which start() keeps);
// and ONE RULE OF THE PLATFORM'S OWN ANIMATOR, restated, not of androidx's
// spring: ValueAnimator.commitAnimationFrame's start adjustment (AOSP
// android-15.0.0_r1, read; commit_first_frame below), for the canvas's fade
// alone.
// THE TWO NUMBERS ARE THE THEME'S, never restated here: the damping ratio and
// the stiffness the activity's theme gives a spring —
// motionSpringDefaultSpatial for the waveform's grow, a key's camera move,
// the trim's scrim, the two slides, a moved flag and the map's blend,
// motionSpringFastSpatial
// for a flag's corners, its enter, exit and resize and the lane's switch,
// motionSpringSlowEffects for the canvas's fade
// (gui_theme.h's canvas_scheme() names every reader) — read
// at the start
// (CanvasScheme.java; the JNI contract's nativeCanvasScheme,
// android_bridge_glue.cpp), which carry the mass of 1 SpringForce assumes.
// NOTHING HERE ASSUMES ANY PAIR: every step takes its pair as an argument.
// TWO ARMS ARE PORTED, THE RATIO CHOOSING AS SpringForce CHOOSES: the
// theme's spatial springs damp under 1, the underdamped arm's, and its
// effects springs at exactly 1, the critically damped arm's (CanvasScheme.send
// states the three pairs as the library's tokens give them); the overdamped
// arm (a ratio over 1) is not ported, no pair the canvas reads having one,
// and the native refuses the start on a ratio outside (0, 1]
// (Java_com_warptempo_gui_MainActivity_nativeCanvasScheme).
// WHAT IS NOT PORTED: SpringAnimation's float storage of the value and the
// velocity (MassState; here doubles, the no-grid rule's), the millisecond
// clock (here the frame's own nanoseconds, the fling's rule,
// scroll_physics.h), its min and max clamp (unset by every caller of ours, as
// the library's default ±Float.MAX_VALUE leaves it), and the animator
// duration scale other than off (the canvas reads the system's "Remove
// animations" alone, gui_animators_enabled, scroll_physics.h; its caller
// lands the spring at once there, as AnimationHandler's zero scale does).

#include <cstdint>

// DynamicAnimation.THRESHOLD_MULTIPLIER (0.75f): the value threshold is the
// minimum visible change times it (getValueThreshold). Public because a
// caller that bounds the rest's distance itself (the trim's scrim,
// trim_scrim_min_visible_change, app_state.h) inverts it.
inline constexpr double kSpringValueThresholdMultiplier = 0.75;

// THE SPRING'S TWO NUMBERS as SpringForce takes them: the damping ratio
// (setDampingRatio, in (0, 1], the two arms ported, here) and the stiffness
// (setStiffness, mass 1).
struct GuiSpringParams {
    double damping_ratio = 0.0;
    double stiffness     = 0.0;
};

// A SPRING'S CLOCK (GuiSpring::clock, read by GuiSpring::hand_over): the time
// its last frame stood at (0 before its first) and whether a frame has
// stepped it. The empty clock is a cold start's.
struct GuiSpringClock {
    int64_t last_frame_ns = 0;
    bool    stepped       = false;
};

// ONE SPRING ANIMATION: `value` and `velocity` (units a second) the state
// SpringAnimation keeps, `final_position` its spring's, `running` its
// isRunning(), and the time it was last stepped to (0 before its first
// frame). `value_threshold` is what SpringForce.setValueThreshold stores at
// start(); its velocity threshold is VELOCITY_THRESHOLD_MULTIPLIER (1000 /
// 16) times it.
struct GuiSpring {
    double  value            = 0.0;
    double  velocity         = 0.0;
    double  final_position   = 0.0;
    double  value_threshold  = 0.0;
    bool    running          = false;
    bool    pending          = false;   // mPendingPosition set
    double  pending_position = 0.0;
    int64_t last_frame_ns    = 0;
    // Whether a frame has stepped the spring since its start (false from
    // a fresh start through its first frame, which records the time alone;
    // a hand-over keeps the replaced motion's).
    bool    stepped          = false;

    // SpringAnimation.animateToFinalPosition: while running, the new final
    // position waits for the next frame (pending), the value and the
    // velocity going on as they stand; else the spring starts from
    // `start_value` at rest (DynamicAnimation.start reading the property, the
    // velocity at rest) and takes its value threshold from
    // `min_visible_change` (DynamicAnimation.setMinimumVisibleChange's
    // number: getValueThreshold, times THRESHOLD_MULTIPLIER 0.75).
    void animate_to(double final, double start_value, double min_visible_change);
    // A FRESH START WITH A VELOCITY: DynamicAnimation.cancel, then
    // setStartVelocity(`start_velocity`, units a second) and start() from
    // `start_value` toward `final` — the first frame records the time and
    // moves nothing, as every start's does. ITS CALLERS, AND hand_over's
    // (below), THE ONE ENUMERATION — each says at its site which it is:
    //   * the camera's flight (GuiCameraFlight, canvas_scroll.h): a start
    //     from rest is fresh; A RETARGET is a hand-over, re-basing the share
    //     on a new path, the motion's velocity carried where both moves are
    //     scrolls at one level, from rest in s otherwise;
    //   * the map's blend (GuiMapBlend, canvas_scroll.h): a start from rest
    //     is fresh; A START OVER A BLEND THE ACT'S ENTRY LANDED is a hand-over,
    //     re-basing the share on the new travel from the map as shown; A
    //     PACED START (a step of a held key's run) is a hand-over on its own
    //     clock, its velocity the run's pace: the spring then CARRIES the
    //     share and do_frame never steps it, the pace taking it to its
    //     landing (canvas_scroll.h's THE PACED SHARE; step_paced_share), and the
    //     flight that takes such a share, or whose camera a run's step paces
    //     with no blend, carries its share the same way, as does THE LEG a
    //     run's steps put on a flight that stands on its spring
    //     (GuiCameraFlight::leg: a hand-over at each step, on the step's
    //     leg, while that flight's own spring is not touched);
    //   * a flag's Move under a held key's run (FlagWidthMotions, render.h's
    //     A MOVE; ask_flag_moves, app_state.cpp): a hand-over on the step's
    //     leg, its velocity the pace, the spring carrying the shown place
    //     (step_paced_place); and a Move asked fresh over a moving picture
    //     (GuiInputHandler::end_camera_act), a hand-over on the share's
    //     clock;
    //   * the slide (GuiCanvasSlide, canvas_scroll.h): a new slide is fresh;
    //     ITS TURN is a hand-over, running the share back from where it
    //     stands with its velocity negated;
    //   * a flag's resize (FlagWidthMotions, render.cpp): a resize over a
    //     standing resize or enter is a hand-over, the edge's velocity carried
    //     onto the new width's share; one from rest is fresh;
    //   * the fade (GuiCanvasFade, canvas_scroll.h), always fresh: its share
    //     starts from rest at 0 or at the threshold and starts again there,
    //     from rest, after a wait.
    void start_from(double final, double start_value, double start_velocity,
                    double min_visible_change);
    // THE CLOCK of a running spring; the empty clock where it does not run.
    GuiSpringClock clock() const;
    // A HAND-OVER: start_from, then the clock of the motion it replaces kept
    // (`was`, that motion's clock() read before it was landed or re-based).
    // OURS, NOT androidx's: SpringAnimation has no re-based start, and its
    // start() always spends a first frame recording the time. A picture
    // ALREADY MOVING that a caller re-bases (a turn, a retarget, a blend
    // continued, a resize over a moving edge) would then stand one whole beat
    // in mid-air; with the clock kept, the first frame steps by the real time
    // since the picture on screen was placed, from the position and velocity
    // the caller transformed (architect 2026-12-09). An empty `was` (the
    // motion replaced had not yet recorded a frame) is start_from's cold
    // first frame.
    void hand_over(double final, double start_value, double start_velocity,
                   double min_visible_change, GuiSpringClock was);
    // DynamicAnimation.doAnimationFrame at `frame_ns`: the first frame of a
    // fresh start records the time alone (a hand-over's has its time
    // already); every later one steps the spring by the time
    // since the last (updateValueAndVelocity) and, at equilibrium, lands it
    // on its final position and stops it. Returns whether it stepped: false
    // where the spring is not running or the frame is its first, true on
    // every later frame, a zero-length step included.
    bool do_frame(int64_t frame_ns, const GuiSpringParams& p);
    // The spring at rest on `final` at once (SpringAnimation.skipToEnd's
    // landing, without its next frame).
    void land(double final);
    // THE START COMMITTED LATER (ValueAnimator.commitAnimationFrame's
    // adjustment, AOSP android-15.0.0_r1, read: "to compensate for jank
    // between when the animation first ran and when the frame was drawn";
    // the time its next step is measured from, mStartTime's role here):
    // the recorded first-frame time moved forward to `commit_frame_ns`, ONLY
    // while the spring runs and has recorded its first frame and not yet
    // stepped (nothing has moved, so the start and the recorded time are one
    // instant), and NEVER BACKWARD — anywhere else nothing. Its one caller
    // is the canvas's fade (GuiInputHandler::tick_canvas_fade, the rule at
    // canvas_scroll.h's THE FADE, ITS FIRST FRAME), which computes the
    // commit's frame time as the Choreographer does.
    void commit_first_frame(int64_t commit_frame_ns);
    // THE VALUE THRESHOLD RE-READ IN FLIGHT from a new minimum visible
    // change, the same arithmetic as animate_to's (getValueThreshold, times
    // THRESHOLD_MULTIPLIER). OURS, NOT androidx's: SpringAnimation applies
    // the threshold to its spring at start() alone (its own setValueThreshold
    // is empty, and DynamicAnimation.setMinimumVisibleChange mid-run changes
    // only the number start() reads). Its two callers are the trim's scrim
    // (AppState::trim_scrim), whose visible change is a quarter of a device
    // px in source frames at the zoom standing, which a zoom in flight moves,
    // and the flags' lane motion (render.h's FlagWidthMotions, THE COLUMN'S
    // SWITCH), whose visible change is a quarter of a device px of the
    // widest flag it moves, read by its first pass ahead of its first frame.
    void set_min_visible_change(double min_visible_change);
};
