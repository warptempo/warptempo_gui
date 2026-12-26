#pragma once

#include <android/log.h>  // the start's tripwire writes logcat directly
#include <cstdio>
#include <cstdlib>

// THE CANVAS'S GESTURES TAKE THE PLATFORM'S NUMBERS (architect 2026-11-30:
// "We defer to stock, including in timing of presses ... double-click
// timings"; stock outranks every earlier ruling where Android has a value,
// ours staying only where stock has nothing). The activity reads its
// ViewConfiguration once in onCreate and sends the values down BEFORE THE
// LOOP THREAD EXISTS (android_bridge_glue.cpp's JNI CONTRACT,
// nativeViewConfiguration), the density's and the scheme's road; the thread's
// creation is the happens-before for every read, so no lock and no atomic.
// THE SCALED VALUES CROSS AS DEVICE PIXELS, the platform having scaled them
// by its own rule (ViewConfiguration's constructor: the touch slop off
// config_viewConfigurationTouchSlop, the double-tap slop off its dp constant
// times the density, times 1.5 more on an xlarge screen), and NOTHING HERE
// SCALES THEM AGAIN (no scaled_px). They are read ONCE, at the
// start; a later change of the system's numbers is the next launch's.
//
// THE READERS (each accessor's own owner tells its rule):
//   * touch_slop_px — ViewConfiguration.getScaledTouchSlop(): the travel
//     that turns EVERY press of the canvas into its drag, the pans, the
//     sweeps and the grabs alike (drag_moved_threshold_px, app_state.h), and
//     the touch core's slop, pushed down at gui_main's start
//     (GuiInputCore::set_touch_slop_px, the twin-gate invariant);
//   * double_tap_slop_px — getScaledDoubleTapSlop(): the distance between
//     a double tap's two presses (double_click_slack_px, app_state.h);
//   * double_tap_timeout_ms — ViewConfiguration.getDoubleTapTimeout(): the
//     double tap's window (double_tap_timeout_ms, app_state.h, where what
//     stock measures against it is stated);
//   * min_scaling_span_px — getScaledMinimumScalingSpan(): the finger
//     distance under which a pair neither begins nor continues the pinch,
//     pushed down to the touch core beside the slop at gui_main's start
//     (GuiInputCore::set_min_scaling_span_px; the scale detector's two tests
//     at GuiInputCore::deliver_touch_nav_frame, which also takes the
//     detector's span slop, twice touch_slop_px);
//   * long_press_timeout_ms — ViewConfiguration.getLongPressTimeout(): the
//     undo's tap-coalesce window (long_press_timeout_ms, app_state.h;
//     tap_coalesce_ms, undo.h);
//   * key_repeat_delay_ms — ViewConfiguration.getKeyRepeatDelay(): the
//     period of a held key's run, the pace at which what a step moves on
//     the canvas rides under a run — the picture from cent to cent under
//     tempo steps in target view, the camera, a nudged flag (architect
//     2026-12-25; key_repeat_period_s, app_state.h; canvas_scroll.h's THE
//     PACED SHARE). THE CHROME READS THE SAME CALL AT EACH RUN'S START
//     (UiKeys.Repeat's `delay`, the period its steps are posted at), and
//     this one is read once, as the five above: a change of the system's
//     number inside a launch would reach the chrome's next run and the
//     canvas at the next launch.
// The canvas's other thresholds, and why no platform value is their twin,
// are stated at their own owners (the zoom's rate, kNavZoomPxPerLevel; the
// value drag's step, value_drag_px_per_step, half the touch slop).
struct GuiPlatformGestures {
    int  touch_slop_px         = 0;
    int  double_tap_slop_px    = 0;
    int  double_tap_timeout_ms = 0;
    int  min_scaling_span_px   = 0;
    int  long_press_timeout_ms = 0;
    int  key_repeat_delay_ms   = 0;
    bool sent                  = false;
};

namespace platform_gestures_detail {
    // THE NUMBERS AS SENT (the contract above); unsent until the native
    // nativeViewConfiguration writes them.
    inline GuiPlatformGestures g_platform_gestures{};
} // namespace platform_gestures_detail

// THE ONE WRITE: the native nativeViewConfiguration, on the UI thread,
// before nativeCreate.
inline void set_platform_gestures(int touch_slop_px, int double_tap_slop_px,
                                  int double_tap_timeout_ms,
                                  int min_scaling_span_px,
                                  int long_press_timeout_ms,
                                  int key_repeat_delay_ms) {
    platform_gestures_detail::g_platform_gestures = GuiPlatformGestures{
        touch_slop_px, double_tap_slop_px, double_tap_timeout_ms,
        min_scaling_span_px, long_press_timeout_ms, key_repeat_delay_ms,
        true};
}

// THE READ, every gesture gate's (the accessors in app_state.h). Unchecked:
// the start's one check below has run before any gesture can be delivered.
inline const GuiPlatformGestures& platform_gestures() {
    return platform_gestures_detail::g_platform_gestures;
}

// THE START'S ONE CHECK AND ITS ONE LINE (gui_main, right after the scale's
// application and BEFORE the touch core's slop push, the first read): a
// start whose numbers were never sent is a program bug, this its one
// tripwire, a FATAL line written to logcat DIRECTLY under the app's tag
// (platform_android.cpp's log pump names it) and abort — a stderr line would
// reach logcat only through the pump's thread, which the abort can end first
// (gl_fatal's and bridge_fatal's road); no compiled number stands in for the
// platform's. Otherwise ONE LINE names what the start took: the display's
// density as the percent the canvas's scale applied (`density_percent`,
// gui_main's display_density_percent(), render.h's GUI scale block) and the
// six gesture numbers received (stderr, which the platform routes to
// logcat under the app's tag, as the start's other lines), so the glass can
// read what One UI hands an app.
inline void announce_platform_gestures(int density_percent) {
    const GuiPlatformGestures& g = platform_gestures();
    if (!g.sent) {
        __android_log_write(ANDROID_LOG_FATAL, "warptempo",
                            "the start: the platform's gesture numbers were "
                            "never sent (nativeViewConfiguration)");
        std::abort();
    }
    std::fprintf(stderr,
                 "warptempo_gui: the platform's numbers: density %d %%, "
                 "touch slop %d px, double-tap slop %d px, double-tap "
                 "timeout %d ms, minimum scaling span %d px, long-press "
                 "timeout %d ms, key repeat %d ms\n",
                 density_percent, g.touch_slop_px, g.double_tap_slop_px,
                 g.double_tap_timeout_ms, g.min_scaling_span_px,
                 g.long_press_timeout_ms, g.key_repeat_delay_ms);
}
