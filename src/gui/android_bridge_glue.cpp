// THE ACTIVITY BRIDGE: the glue between MainActivity (an AppCompatActivity
// whose layout holds the Material chrome and CanvasView, a SurfaceView) and
// this library's loop (architect 2026-11-29, the port to real Material 3
// components). IT REPLACES THE NDK'S
// android_native_app_glue.c AND OFFERS THE SAME `struct android_app`
// (android_native_app_glue.h, still included for the types), so
// platform_android.cpp — android_main, the loop, the vsync gate and the beat,
// EGL, on_app_cmd, on_input_event and the pen machine — runs on it unchanged.
// What platform_android.cpp reads of the struct (by grep, 2026-11-29):
// `looper`, `window`, `userData`, `onAppCmd`, `onInputEvent`,
// `destroyRequested`, the two poll sources' `process` (the drain and
// pump_glue_until run whatever LOOPER_ID_MAIN / LOOPER_ID_INPUT names), and
// `activity->{vm, clazz, assetManager, internalDataPath}`, and
// `activityState`, which GuiPlatform::init reads once (process_cmd keeps it,
// below). Nothing reads `config`, `savedState`, `contentRect` or
// `inputQueue`, so none is kept.
//
// ===========================================================================
// THE JNI CONTRACT — ITS ONE STATEMENT (the Java half is built from this)
// ===========================================================================
//
// THE CLASS: every native below but one is declared on
// com.warptempo.gui.MainActivity and bound BY NAME
// (Java_com_warptempo_gui_MainActivity_<name>; no JNI_OnLoad, no
// RegisterNatives), the class's static initialiser's
// System.loadLibrary("warptempo_gui") being what makes them findable, as
// nativeMediaCommand and nativeFileOffer are bound. CanvasView
// calls the motion, fling and surface natives through the activity class,
// and CanvasScheme the scheme's. THE
// ONE is nativeCommand, declared on com.warptempo.gui.UiCommands, the chrome's
// sender, and bound by name the same way (the activity's load has run before
// any view can send). Every native is called ON THE UI THREAD.
//
// NATIVES (Java -> C++):
//   static native void nativeCanvasScheme(int[] roles, float hoverOpacity,
//                                         float pressedOpacity,
//                                         float draggedOpacity,
//                                         float disabledContainerOpacity,
//                                         float disabledContentOpacity,
//                                         float scrimOpacity,
//                                         float springDamping,
//                                         float springStiffness,
//                                         float defaultSpringDamping,
//                                         float defaultSpringStiffness,
//                                         float highlightOpacity,
//                                         float fadeThroughThreshold,
//                                         float slowEffectsDamping,
//                                         float slowEffectsStiffness);
//       THE CANVAS'S COLORS (2026-11-30; gui_theme.h's head owns the rule):
//       CanvasScheme.send, from onCreate ONCE, after the tablet's palette
//       (Material dynamic color, apk/res/values/themes.xml's head) and
//       super.onCreate have made the activity's theme final, and BEFORE
//       nativeCreate, so
//       the values are written before the loop thread exists (its creation
//       is the happens-before; no lock, no queue). `roles` is the theme's
//       color roles as ARGB ints, one per GuiSchemeRole in that enum's order
//       (gui_theme.h, the order's one owner; a length other than
//       kGuiSchemeRoleCount is a hard fail; the scrim's role carries an
//       alpha of its own, dropped here as every role's is, its strength
//       crossing apart; colorSurface is the lane's ground and the
//       waveform's, architect 2026-12-04;
//       colorOnSecondary is Magnify's core,
//       android:textColorHighlight the phase reset's lead-in band, whose
//       alpha is dropped and whose strength crosses apart as the scrim's
//       does, both architect 2026-12-03; colorSecondaryContainer and
//       colorOnSecondaryContainer, an unselected enabled marker's flag and
//       its text, and the last two,
//       colorPrimaryContainer and colorOnPrimaryContainer, a selected
//       disabled marker's flag and its text, architect 2026-12-04); the
//       first five floats are the
//       hover's, the press's and the drag's state-layer opacities and the
//       disabled state's container and content opacities
//       (apk/res/values/canvas.xml, all five; architect 2026-12-03, a
//       marker's flag), the sixth the scrim's opacity
//       (the library's m3_comp_scrim_container_opacity, architect
//       2026-12-03: the trim's scrim, paint_trim_scrim), the next two the
//       theme's fast spatial spring, its damping ratio and its stiffness (the
//       library's SpringForce off motionSpringFastSpatial: a flag's corners,
//       FlagCornerMorphs, and its enter, exit and resize and the lane's
//       switch, FlagWidthMotions), the
//       next two the theme's default spatial spring, the same pair off
//       motionSpringDefaultSpatial (architect 2026-12-03: the waveform's
//       grow at MAGNIFY's edge, AppState::magnify_spring, a key's camera
//       move, AppState::camera_flight, the trim's scrim's edges,
//       AppState::trim_scrim, the two slides, AppState::canvas_slide, and a
//       moved flag, FlagWidthMotions' moves; both pairs the Standard
//       scheme's, architect 2026-12-04, CanvasScheme.send states them) —
//       the next float the text highlight's opacity, the alpha of the
//       highlight's color as read, over 255 (CanvasScheme.java; a value
//       outside (0, 1] is a hard fail: the band is a tint) — and then THE
//       CANVAS'S FADE'S THREE (architect 2026-12-06; canvas_scroll.h's THE
//       FADE; gui_theme.h's GuiCanvasScheme says what each is): the
//       fade-through's threshold (FadeThroughProvider's; one outside (0, 1)
//       is a hard fail) and the theme's slow effects spring, the same pair
//       off motionSpringSlowEffects. For each of the three pairs a ratio
//       outside (0, 1] or a stiffness not over 0 is a hard fail, the
//       canvas's spring porting the underdamped and the critically damped
//       arms alone (spring_physics.h).
//       Stored by set_canvas_scheme; nothing is
//       sent after the start, so after a light / dark switch the canvas
//       keeps the launch's tones until the next launch, and the mixed modes
//       are accepted (architect 2026-11-30).
//   static native void nativeDisplayDensity(float density);
//       THE GUI'S SCALE (2026-11-30; render.h's GUI scale block owns the
//       rule): from onCreate ONCE, beside nativeCanvasScheme and BEFORE
//       nativeCreate (the same happens-before), `density` the activity's
//       getResources().getDisplayMetrics().density. Stored by
//       set_display_density as its whole percent; gui_main applies it at
//       its start. Nothing is sent later (a change of the Screen zoom ends
//       the process and is a new launch: AndroidManifest.xml's activity).
//   static native void nativePanelTopRate(float hz);
//       THE PANEL'S TOP RATE (architect 2026-12-10; platform_android.cpp's
//       g_panel_top_rate_hz owns the rule): from onCreate, beside
//       nativeDisplayDensity and BEFORE nativeCreate (the same
//       happens-before), and AGAIN AT EVERY onResume, BEFORE that resume's
//       nativeActivityResumed (the rate follows the system's Motion
//       smoothness, so a return to the front may bring a new one, which the
//       loop's RESUME arm re-votes); `hz` the highest refresh rate of the
//       activity's display's supported modes at the current mode's physical
//       size (MainActivity.panelTopRate), the number adopt_window's
//       frame-rate vote asks. A rate not finite or not over 0 is a hard
//       fail. Stored as sent, a relaxed atomic store; does not block.
//       Defined in platform_android.cpp, beside the rate's store.
//   static native void nativeViewConfiguration(int touchSlopPx,
//                                              int doubleTapSlopPx,
//                                              int doubleTapTimeoutMs,
//                                              int minScalingSpanPx,
//                                              int longPressTimeoutMs,
//                                              int keyRepeatDelayMs);
//       THE CANVAS'S GESTURE NUMBERS (architect 2026-11-30; platform_gestures.h
//       owns the rule): from onCreate ONCE, beside nativeDisplayDensity and
//       BEFORE nativeCreate (the same happens-before): the activity's
//       ViewConfiguration.get(this).getScaledTouchSlop() and
//       getScaledDoubleTapSlop(), DEVICE PX as the platform scaled them,
//       ViewConfiguration.getDoubleTapTimeout(), ms, and
//       getScaledMinimumScalingSpan(), DEVICE PX,
//       ViewConfiguration.getLongPressTimeout(), ms, and
//       ViewConfiguration.getKeyRepeatDelay(), ms. Stored by
//       set_platform_gestures; gui_main checks and logs them at its start.
//       Nothing is sent later.
//   private native void nativeCreate(android.content.res.AssetManager assets,
//                                    String filesDir);
//       INSTANCE method (its `this` becomes ANativeActivity::clazz, a global
//       ref). Called ONCE, from onCreate, after nativeCanvasScheme,
//       nativeDisplayDensity, nativePanelTopRate and nativeViewConfiguration
//       and before every native below. `assets` is
//       getAssets(); `filesDir` is getFilesDir().getAbsolutePath() — what
//       NativeActivity handed as internalDataPath, so the device config, the
//       render cache and the git clone stay where they are. Starts the loop
//       thread (a pthread: GuiPlatform::init / shutdown attach and detach it,
//       and detaching a VM-made thread aborts) and returns once it runs.
//       Resolves AMotionEvent_fromJava, AKeyEvent_fromJava and
//       AInputEvent_release by name (API 31; the build floor is 30): a missing
//       one is a hard fail, one FATAL logcat line and abort.
//   static native void nativeSurfaceChanged(android.view.Surface surface);
//       From CanvasView's SurfaceHolder.Callback.surfaceChanged (every call).
//       The first call on a new surface posts APP_CMD_INIT_WINDOW and BLOCKS
//       until the loop has taken the window (the NDK glue's
//       android_app_set_window); a later call on the same surface posts
//       APP_CMD_WINDOW_RESIZED and returns at once (the window is the size's
//       truth: adopt_window reads it, so no width or height crosses).
//   static native void nativeSurfaceDestroyed();
//       From surfaceDestroyed. Posts APP_CMD_TERM_WINDOW and BLOCKS UNTIL THE
//       LOOP HAS PROCESSED IT (on_app_cmd's TERM arm has run
//       destroy_gl_surface and the glue has cleared `window`), then releases
//       the window: the SurfaceHolder contract ("no longer access the surface
//       after return"), the NDK glue's own blocking. A surface destroyed while
//       the loop is inside a blocking load waits for the load (≈0.5 s), as
//       NativeActivity's did.
//   static native void nativeMotion(android.view.MotionEvent event);
//       From CanvasView's onTouchEvent, onHoverEvent and onGenericMotionEvent
//       (each then returns true). AMotionEvent_fromJava makes a native copy,
//       queued to the loop (THE ORDERED QUEUE, below) and handed to
//       on_input_event there, then AInputEvent_release.
//   static native void nativeFling(int velocityX, int distanceX,
//                                  int durationMs);
//       THE LIFT'S FLING (architect 2026-11-29; canvas_scroll.h's
//       GuiFlingOffer owns the three numbers), from CanvasView's
//       onTouchEvent at an ACTION_UP whose velocity passes the platform's
//       minimum fling velocity, IMMEDIATELY BEFORE that event's own
//       nativeMotion: the lifting pointer's x velocity in px a second
//       (VelocityTracker), and the fling the platform makes of it, its
//       signed distance in px and its duration in ms. The SAME QUEUE as the
//       events, so it is drained just ahead of the lift it belongs to.
//   static native void nativeAnimatorsEnabled(boolean enabled);
//       THE SYSTEM'S ANIMATIONS (architect 2026-11-30; the rule at
//       scroll_physics.h's gui_set_animators_enabled):
//       ValueAnimator.areAnimatorsEnabled() as onResume reads it, every
//       onResume ("Remove animations" on -> false). No queue: one atomic,
//       read by the stretch on the loop thread.
//   static native void nativeKey(android.view.KeyEvent event);
//       THE CLOSE REQUEST: MainActivity.finish, where stock
//       Back would finish the activity (its comment says when), sends a
//       KeyEvent(ACTION_UP, KEYCODE_BACK) (a DOWN may precede it; it acts
//       nothing). AKeyEvent_fromJava, the same queue; on_input_event's BACK
//       arm fires the close request on the UP. No other key is sent.
//   (UiCommands) static native void nativeCommand(int kind, long session,
//                                    long a, long b, int flags, byte[] text);
//       ONE COMMAND OF THE MATERIAL CHROME (ui_command.h's GuiUiCommand, the
//       commands' one statement: the kinds by number and what each kind's
//       fields carry): a key's tap, a question's answer, an overlay button's
//       act, a row's tap, a card's dismissal, the progress page's cancel, an
//       editor's commit or cancel, a scrub's gesture, the end of a held
//       key's run, a row's slider. A RUN'S END MAY BE SENT AS THE WINDOW
//       GOES (UiKeys.Repeat
//       ends a run at its button's detach): with no bridge (before
//       nativeCreate, after nativeDestroy) it returns at once, and between
//       the two the loop drains it or the process ends. `text` is
//       UTF-8 bytes or null (bytes, never a jstring). The SAME QUEUE as the
//       events; a kind outside the list is dropped.
//   static native void nativeActivityResumed(boolean resumed);
//       From onResume (true) and onPause (false): APP_CMD_RESUME /
//       APP_CMD_PAUSE, THE APP'S ACTIVATION (architect 2026-11-29; the rule
//       at GuiPlatform::set_activation_changed_hook). The window's focus is
//       not sent: a Material menu, dialog or page takes it and is no
//       activation edge. Does not block.
//   static native void nativeDestroy();
//       From onDestroy, FIRST (before the media session's release, as
//       NativeActivity's super.onDestroy came first), then killProcess as
//       today. A surface still held is let go first (the TERM exchange
//       above), then APP_CMD_DESTROY is posted and the call BLOCKS until
//       android_main has returned and the loop thread has ended (the NDK
//       glue's android_app_free). Every native after it that reaches the
//       bridge is a no-op; nativeAnimatorsEnabled, which writes its one
//       atomic and touches no bridge, still writes it.
//   static native void nativeFileOffer(int kind, int fd, byte[] name);
//       A FILE OPENED WITH, OR SENT TO, THE APP (architect 2026-12-08;
//       file_drop.h's head owns the road): from onCreate (the launch's
//       intent, after nativeCreate) and onNewIntent (a live activity under
//       singleTask), for an intent that is an offer and not one handed again
//       (MainActivity.takeOffer says which are not), `kind` the shared
//       table's number (file_drop.h's GuiFileOfferKind, MainActivity's
//       FILE_KIND_*: one table by number), read off the intent's MIME type,
//       and `fd` a descriptor the activity opened by its content resolver
//       and detached: from here it is the native side's to close — OR -1,
//       NO DESCRIPTOR, where a URI of a kind the app takes would not open
//       (architect 2026-12-08, "4, agree": the offer still crosses, by this
//       one native, and its take-up tells it on screen; file_drop.h's head,
//       step 1). `name` IS THE OFFERED FILE'S OWN NAME as its provider
//       gives it (architect 2026-12-09; MainActivity.offeredName), UTF-8
//       bytes or null (bytes, never a jstring), which the native side alone
//       judges (file_drop.h's dropped_source_file_name: a dropped WAV is
//       placed under its own name). A
//       PLATFORM ERRAND, NOT A CHROME COMMAND (the media command's class): no
//       GuiUiCommand kind and NOT THE ORDERED QUEUE — it is posted to the
//       offer's one slot, the process's (post_file_offer), under the slot's
//       own lock, and the session's tick takes it up. Touches no bridge, so
//       it is legal before the loop's thread runs and after it ends; does
//       not block. Defined in platform_android.cpp beside the slot.
//   (Declared beside them: nativeMediaCommand and nativeFileOffer,
//   platform_android.cpp, where nativePanelTopRate, above, is defined too.)
//   No START / STOP / FOCUS / CONFIG_CHANGED native exists: on_app_cmd
//   reads none of them (its arms are INIT_WINDOW, TERM_WINDOW,
//   WINDOW_RESIZED, RESUME, PAUSE and DESTROY; a configuration's change
//   that moves the surface reaches it as the surface's change,
//   WINDOW_RESIZED).
//
// UPCALLS (C++ -> Java), all instance methods of MainActivity, all made ON
// THE LOOP THREAD; NONE MAY WAIT ON THE UI THREAD (the UI thread can itself
// be waiting on the loop at a surface's destruction or at nativeDestroy, and
// a wait the other way is a deadlock):
//   public void publish(int section, byte[] data)
//       THE SNAPSHOT (GuiPlatform::publish_ui; ui_snapshot.h): one section's
//       bytes, published only when they differ from the last published copy.
//       Java keeps the newest block per section and posts the work to the UI
//       thread (UiHub). The sections and their numbers are ui_snapshot.h's;
//       their byte layouts are stated at their writers in ui_snapshot.cpp.
//       THE BURST'S END is the same call with section -1 and no bytes
//       (ui_snapshot.h's kUiBurstEnd), once after a tick's last changed
//       section: the hub posts its apply there alone, so a tick's sections
//       reach the surfaces in one pass.
//   public void finishFromNative()
//       THE QUIT (finish_activity_once, platform_android.cpp; at most once):
//       posts the platform's finish (MainActivity.finishForGood) to the UI
//       thread and returns.
//   public float spToPx(float sp)
//       THE CANVAS'S TEXT SIZES (install_fonts_or_die, platform_android.cpp;
//       once a use, before the window): one sp value as device px by stock
//       text's conversion; a pure read of the activity's display metrics.
//   public int fontWeightAdjustment()
//       THE CANVAS'S WEIGHT ADJUSTMENT (install_fonts_or_die; once, before
//       the window): the system's "Bold text" adjustment as stock text
//       applies it; a pure read of the activity's configuration.
//   mediaState(...), clipboardSet(byte[] utf8), clipboardGet(): the car's
//       state and the system clipboard's write and read
//       (GuiPlatform::clipboard_set_text's rule).
//   public boolean shareFile(byte[] pathUtf8)
//       THE SHARE (architect 2026-12-08; GuiPlatform::share_file's rule): a
//       PLATFORM ERRAND, the clipboard's class, no command and no section.
//       The file's absolute path as UTF-8 bytes; the activity makes the
//       provider's content URI on the loop thread, answers false where the
//       provider refuses the path (the system's words on logcat), and
//       otherwise POSTS the share sheet's start to the UI thread and answers
//       true at once — it never waits on the UI thread (the rule above).
//   public byte[] audioOutput(int deviceId)
//       THE STREAM'S OUTPUT (architect 2026-12-29; GuiPlatform::audio_output's
//       rule): a PLATFORM ERRAND of the same class, made at every open of the
//       sound's stream, for the id AAudio granted: the output's type and its
//       address as the platform hands them to this app, which asks no
//       Bluetooth permission. Empty for an id the platform does not list.
//   (FLAG_KEEP_SCREEN_ON is Java's: MainActivity sets the window flag.)
//
// THE ORDERED QUEUE: every nativeMotion, nativeKey, nativeCommand and
// nativeFling item
// joins ONE FIFO in arrival order, drained on the loop thread under
// LOOPER_ID_INPUT, so a chrome command and a touch keep their order. The
// lifecycle commands (the surface, the activation and destroy) ride the
// command pipe under LOOPER_ID_MAIN, as the NDK glue's did, a source of
// their own.
//
// THE BLOCKING RULE: four natives block the UI thread until the loop has
// answered — nativeCreate (until the loop thread raises `running`), the
// first surfaceChanged of a surface, surfaceDestroyed and nativeDestroy —
// and nothing else does. NONE OF THE FOUR IS CALLED HOLDING
// A LOCK AN UPCALL TAKES (the activity's monitor, which the synchronized
// mediaState takes on the loop thread, above all): the loop may make an
// upcall before it answers.
// ===========================================================================

#include "canvas_scroll.h"   // the fling's offer and its door (nativeFling)
#include "gui_theme.h"       // GuiCanvasScheme, set_canvas_scheme (nativeCanvasScheme)
#include "platform_gestures.h"  // set_platform_gestures (nativeViewConfiguration)
#include "render.h"          // set_display_density (nativeDisplayDensity)
#include "ui_command.h"

#include <android/api-level.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/input.h>
#include <android/log.h>
#include <android/looper.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <android_native_app_glue.h>

#include <jni.h>

#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>

class GuiPlatform;

namespace {

constexpr const char* kLogTag = "warptempo";

// A FAILURE OF THE BRIDGE'S SETUP IS FATAL (no backstops: a pipe, an eventfd
// or a thread that cannot be made, an API this tablet has): one FATAL line,
// to logcat directly — the stdio routing is the loop thread's first act and
// has not run yet — and the process stops, as gl_fatal does.
[[noreturn]] void bridge_fatal(const char* what) {
    __android_log_print(ANDROID_LOG_FATAL, kLogTag, "the activity bridge: %s",
                        what);
    abort();
}

// THE THREE INPUT CONVERTERS, RESOLVED BY NAME (2026-11-29; the house way,
// resolve_frame_timeline in platform_android.cpp): AMotionEvent_fromJava,
// AKeyEvent_fromJava and AInputEvent_release are API 31 and the build floor
// is 30, so none is named as a symbol; each is looked up once, at
// nativeCreate, and called through this table. ALL THREE OR THE PROCESS
// STOPS: the one tablet runs Android 15 / 16, so a missing one is no state
// this app can meet (bridge_fatal).
struct JavaInputApi {
    const AInputEvent* (*motion_from_java)(JNIEnv*, jobject) = nullptr;
    const AInputEvent* (*key_from_java)(JNIEnv*, jobject)    = nullptr;
    void               (*release)(const AInputEvent*)        = nullptr;
};
JavaInputApi g_java_input;

void resolve_java_input() {
    JavaInputApi api;
    api.motion_from_java = reinterpret_cast<decltype(api.motion_from_java)>(
        dlsym(RTLD_DEFAULT, "AMotionEvent_fromJava"));
    api.key_from_java = reinterpret_cast<decltype(api.key_from_java)>(
        dlsym(RTLD_DEFAULT, "AKeyEvent_fromJava"));
    api.release = reinterpret_cast<decltype(api.release)>(
        dlsym(RTLD_DEFAULT, "AInputEvent_release"));
    if (!api.motion_from_java || !api.key_from_java || !api.release)
        bridge_fatal("AMotionEvent_fromJava, AKeyEvent_fromJava or "
                     "AInputEvent_release is missing (API 31)");
    g_java_input = api;
}

// ONE ITEM OF THE ORDERED QUEUE: a native copy of a Java input event (its
// release owed after the dispatch), or one command of the chrome (owned by
// the item: deleted after its delivery, or at the loop's end undelivered),
// or a lift's fling (`fling`, below).
struct BridgeItem {
    const AInputEvent*  event   = nullptr;
    const GuiUiCommand* command = nullptr;
    // THE LIFT'S FLING (nativeFling): `fling` marks the item, no event and
    // no command; the offer is the three numbers as Java read them.
    bool                fling   = false;
    GuiFlingOffer       offer{};
};

// THE BRIDGE'S STATE, one per process (the process ends with the activity,
// MainActivity.onDestroy). `app` is what android_main receives; `activity`
// is the ANativeActivity filled by hand (its `instance` points back here, so
// the loop thread finds the queue through the poll source's app); the input
// queue and its wake are the loop's LOOPER_ID_INPUT source.
struct Bridge {
    android_app              app{};
    ANativeActivity          activity{};
    ANativeActivityCallbacks callbacks{};   // all null: nothing calls them
    std::string              files_dir;
    jobject                  assets_ref     = nullptr;
    int                      input_wake_fd  = -1;
    std::mutex               input_mutex;
    std::deque<BridgeItem>   input_queue;
};

// THE BRIDGE, read and written ON THE UI THREAD ALONE (every native is the
// UI thread's, nativeCreate its writer and nativeDestroy its clearer), so it
// needs no lock; the loop thread reaches the state through its own
// android_app (activity->instance) and never through this pointer.
Bridge* g_bridge = nullptr;

Bridge& bridge_of(android_app* app) {
    return *static_cast<Bridge*>(app->activity->instance);
}

void write_cmd(Bridge& b, int8_t cmd) {
    if (write(b.app.msgwrite, &cmd, sizeof(cmd)) != sizeof(cmd))
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                            "the activity bridge: command %d not written: %s",
                            cmd, std::strerror(errno));
}

// THE COMMAND SOURCE'S PROCESS, the NDK glue's process_cmd with its pre and
// post halves kept where platform_android.cpp depends on them: INIT_WINDOW
// sets `window` from the pending one BEFORE on_app_cmd runs (init() and the
// INIT arm adopt app_->window); TERM_WINDOW leaves `window` standing through
// on_app_cmd (its EGL surface is destroyed there) and clears it AFTER, which
// is the moment the blocked surfaceDestroyed is released; DESTROY raises
// destroyRequested before on_app_cmd, which android_main's two waits and the
// drain read; RESUME and PAUSE are kept in `activityState` before on_app_cmd,
// the NDK glue's own step, because the launch's RESUME is posted before the
// first surface exists and is consumed by android_main's wait for the window,
// which runs with no handler hooked: GuiPlatform::init reads the state it
// left. Every other command passes through untouched.
void process_cmd(android_app* app, android_poll_source* /*source*/) {
    int8_t cmd = 0;
    if (read(app->msgread, &cmd, sizeof(cmd)) != sizeof(cmd)) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                            "the activity bridge: no data on the command pipe");
        return;
    }
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            pthread_mutex_lock(&app->mutex);
            app->window = app->pendingWindow;
            pthread_cond_broadcast(&app->cond);
            pthread_mutex_unlock(&app->mutex);
            break;
        case APP_CMD_DESTROY:
            app->destroyRequested = 1;
            break;
        case APP_CMD_RESUME:
        case APP_CMD_PAUSE:
            app->activityState = cmd;
            break;
        default:
            break;
    }
    if (app->onAppCmd) app->onAppCmd(app, cmd);
    if (cmd == APP_CMD_TERM_WINDOW) {
        pthread_mutex_lock(&app->mutex);
        app->window = nullptr;
        pthread_cond_broadcast(&app->cond);
        pthread_mutex_unlock(&app->mutex);
    }
}

// THE INPUT SOURCE'S PROCESS: the wake read back to zero, then the queue
// drained to empty in arrival order, each item taken out under the lock and
// dispatched outside it (the dispatch is the whole GUI's input road). An
// event goes to onInputEvent — on_input_event, or nothing when no platform is
// hooked (android_main's two waits) — and is released; its answer has no
// queue to finish into and is dropped (Java's view answers true itself). A
// command goes to the hooked platform's delivery (deliver_ui_command,
// ui_command.h), `userData` being GuiPlatform::init's `this`; with none
// hooked it is dropped.
void process_input(android_app* app, android_poll_source* /*source*/) {
    Bridge& b = bridge_of(app);
    uint64_t count = 0;
    (void)read(b.input_wake_fd, &count, sizeof(count));
    for (;;) {
        BridgeItem item;
        {
            std::lock_guard<std::mutex> lock(b.input_mutex);
            if (b.input_queue.empty()) return;
            item = b.input_queue.front();
            b.input_queue.pop_front();
        }
        // A FLING'S OFFER goes to its door (canvas_fling_offer,
        // canvas_scroll.h) with the hooked platform, in its place in the
        // order: ahead of the lift's event, the item behind it. With none
        // hooked it is dropped.
        if (item.fling) {
            if (app->userData)
                canvas_fling_offer(*static_cast<GuiPlatform*>(app->userData),
                                   item.offer);
            continue;
        }
        if (item.event) {
            // The copy is const in the NDK's signature; the dispatch reads it
            // through the AInputEvent_* getters alone and writes nothing.
            if (app->onInputEvent)
                (void)app->onInputEvent(app,
                                        const_cast<AInputEvent*>(item.event));
            g_java_input.release(item.event);
        } else if (item.command) {
            if (app->userData)
                deliver_ui_command(*static_cast<GuiPlatform*>(app->userData),
                                   *item.command);
            delete item.command;
        }
    }
}

// THE LOOP THREAD (the NDK glue's android_app_entry): its looper, the two
// sources registered with their poll sources as data (what the drain and
// pump_glue_until hand to `process`), `running` raised for nativeCreate's
// wait, android_main, and the end: the sources unwatched, every queued event
// released and every queued command deleted, `destroyed` raised for
// nativeDestroy's wait.
void* bridge_entry(void* param) {
    android_app* app = static_cast<android_app*>(param);
    Bridge& b = bridge_of(app);
    ALooper* looper = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
    ALooper_addFd(looper, app->msgread, LOOPER_ID_MAIN, ALOOPER_EVENT_INPUT,
                  nullptr, &app->cmdPollSource);
    ALooper_addFd(looper, b.input_wake_fd, LOOPER_ID_INPUT,
                  ALOOPER_EVENT_INPUT, nullptr, &app->inputPollSource);
    app->looper = looper;

    pthread_mutex_lock(&app->mutex);
    app->running = 1;
    pthread_cond_broadcast(&app->cond);
    pthread_mutex_unlock(&app->mutex);

    android_main(app);

    ALooper_removeFd(looper, app->msgread);
    ALooper_removeFd(looper, b.input_wake_fd);
    {
        std::lock_guard<std::mutex> lock(b.input_mutex);
        for (const BridgeItem& item : b.input_queue) {
            if (item.event) g_java_input.release(item.event);
            delete item.command;
        }
        b.input_queue.clear();
    }
    pthread_mutex_lock(&app->mutex);
    app->destroyed = 1;
    pthread_cond_broadcast(&app->cond);
    pthread_mutex_unlock(&app->mutex);
    return nullptr;
}

// One item into the ordered queue, and the loop woken (UI thread). The wake
// fd lives until nativeDestroy, which is this thread's own, so no producer
// can meet it closed.
void enqueue(Bridge& b, BridgeItem item) {
    {
        std::lock_guard<std::mutex> lock(b.input_mutex);
        b.input_queue.push_back(item);
    }
    const uint64_t one = 1;
    (void)write(b.input_wake_fd, &one, sizeof(one));
}

// THE SURFACE'S END (nativeSurfaceDestroyed, and nativeDestroy for a surface
// still held): TERM_WINDOW posted, the wait until the loop has cleared
// `window` (process_cmd's TERM tail), then the reference
// ANativeWindow_fromSurface took is released. Nothing held: nothing.
void release_surface(Bridge& b) {
    android_app& app = b.app;
    pthread_mutex_lock(&app.mutex);
    ANativeWindow* old = app.pendingWindow;
    if (!old) {
        pthread_mutex_unlock(&app.mutex);
        return;
    }
    app.pendingWindow = nullptr;
    write_cmd(b, APP_CMD_TERM_WINDOW);
    while (app.window != nullptr) pthread_cond_wait(&app.cond, &app.mutex);
    pthread_mutex_unlock(&app.mutex);
    ANativeWindow_release(old);
}

} // namespace

// THE CANVAS'S COLORS (the contract's nativeCanvasScheme): each role's
// ARGB int to its sRGB word (the alpha byte is dropped: a scheme role is
// opaque, and the scrim's and the text highlight's strengths cross as their
// own opacities), the
// opacities, the two spatial springs' four numbers (the fast pair, then the
// default pair, each its damping and its stiffness), the text highlight's
// opacity, the fade-through's threshold and the slow effects spring's pair as
// sent, stored once on this thread before the loop thread is created.
extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeCanvasScheme(JNIEnv* env,
                                                       jclass /*clazz*/,
                                                       jintArray roles,
                                                       jfloat hover_opacity,
                                                       jfloat pressed_opacity,
                                                       jfloat dragged_opacity,
                                                       jfloat disabled_container_opacity,
                                                       jfloat disabled_content_opacity,
                                                       jfloat scrim_opacity,
                                                       jfloat spring_damping,
                                                       jfloat spring_stiffness,
                                                       jfloat default_spring_damping,
                                                       jfloat default_spring_stiffness,
                                                       jfloat highlight_opacity,
                                                       jfloat fade_through_threshold,
                                                       jfloat slow_effects_damping,
                                                       jfloat slow_effects_stiffness) {
    if (!roles || env->GetArrayLength(roles) !=
                      static_cast<jsize>(kGuiSchemeRoleCount))
        bridge_fatal("nativeCanvasScheme: the roles do not match GuiSchemeRole");
    if (!(spring_damping > 0.0f && spring_damping <= 1.0f) ||
        !(spring_stiffness > 0.0f))
        bridge_fatal("nativeCanvasScheme: the fast spatial spring has no "
                     "ported arm");
    if (!(default_spring_damping > 0.0f && default_spring_damping <= 1.0f) ||
        !(default_spring_stiffness > 0.0f))
        bridge_fatal("nativeCanvasScheme: the default spatial spring has no "
                     "ported arm");
    if (!(highlight_opacity > 0.0f && highlight_opacity <= 1.0f))
        bridge_fatal("nativeCanvasScheme: the text highlight has no alpha "
                     "in (0, 1]");
    if (!(fade_through_threshold > 0.0f && fade_through_threshold < 1.0f))
        bridge_fatal("nativeCanvasScheme: the fade-through's threshold is "
                     "not in (0, 1)");
    if (!(slow_effects_damping > 0.0f && slow_effects_damping <= 1.0f) ||
        !(slow_effects_stiffness > 0.0f))
        bridge_fatal("nativeCanvasScheme: the slow effects spring has no "
                     "ported arm");
    jint argb[kGuiSchemeRoleCount];
    env->GetIntArrayRegion(roles, 0, static_cast<jsize>(kGuiSchemeRoleCount),
                           argb);
    GuiCanvasScheme scheme;
    for (std::size_t i = 0; i < kGuiSchemeRoleCount; ++i)
        scheme.rgb[i] = static_cast<uint32_t>(argb[i]) & 0xFFFFFFu;
    scheme.hover_opacity   = static_cast<double>(hover_opacity);
    scheme.pressed_opacity = static_cast<double>(pressed_opacity);
    scheme.dragged_opacity = static_cast<double>(dragged_opacity);
    scheme.disabled_container_opacity =
        static_cast<double>(disabled_container_opacity);
    scheme.disabled_content_opacity =
        static_cast<double>(disabled_content_opacity);
    scheme.scrim_opacity   = static_cast<double>(scrim_opacity);
    scheme.fast_spatial_damping   = static_cast<double>(spring_damping);
    scheme.fast_spatial_stiffness = static_cast<double>(spring_stiffness);
    scheme.default_spatial_damping   =
        static_cast<double>(default_spring_damping);
    scheme.default_spatial_stiffness =
        static_cast<double>(default_spring_stiffness);
    scheme.text_highlight_opacity = static_cast<double>(highlight_opacity);
    scheme.fade_through_threshold = static_cast<double>(fade_through_threshold);
    scheme.slow_effects_damping   = static_cast<double>(slow_effects_damping);
    scheme.slow_effects_stiffness = static_cast<double>(slow_effects_stiffness);
    set_canvas_scheme(scheme);
}

// THE GUI'S SCALE (the contract's nativeDisplayDensity): the density as
// sent, stored once on this thread before the loop thread is created.
extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeDisplayDensity(JNIEnv* /*env*/,
                                                         jclass /*clazz*/,
                                                         jfloat density) {
    set_display_density(static_cast<double>(density));
}

// THE CANVAS'S GESTURE NUMBERS (the contract's nativeViewConfiguration): the
// values as sent, device px and ms, stored once on this thread before the
// loop thread is created.
extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeViewConfiguration(
    JNIEnv* /*env*/, jclass /*clazz*/, jint touch_slop_px,
    jint double_tap_slop_px, jint double_tap_timeout_ms,
    jint min_scaling_span_px, jint long_press_timeout_ms,
    jint key_repeat_delay_ms) {
    set_platform_gestures(static_cast<int>(touch_slop_px),
                          static_cast<int>(double_tap_slop_px),
                          static_cast<int>(double_tap_timeout_ms),
                          static_cast<int>(min_scaling_span_px),
                          static_cast<int>(long_press_timeout_ms),
                          static_cast<int>(key_repeat_delay_ms));
}

extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeCreate(JNIEnv* env, jobject thiz,
                                                 jobject assets,
                                                 jstring files_dir) {
    // ONE CREATE PER PROCESS: onDestroy ends the process, so a second create
    // is no state this app reaches.
    if (g_bridge) bridge_fatal("nativeCreate called twice");
    resolve_java_input();

    Bridge* b = new Bridge();
    JavaVM* vm = nullptr;
    if (env->GetJavaVM(&vm) != JNI_OK || !vm) bridge_fatal("no JavaVM");

    // THE ANativeActivity, FILLED AS NativeActivity FILLED IT: the VM, the UI
    // thread's env, the activity instance as `clazz` (a global ref for the
    // activity's life: init()'s GetObjectClass and its method lookups, and
    // every upcall, take it), the asset manager (the Java object held by a
    // global ref so its native twin outlives every read), the files
    // directory as internalDataPath, the device's API level.
    b->activity.callbacks = &b->callbacks;
    b->activity.vm        = vm;
    b->activity.env       = env;
    b->activity.clazz     = env->NewGlobalRef(thiz);
    b->assets_ref         = env->NewGlobalRef(assets);
    b->activity.assetManager = AAssetManager_fromJava(env, b->assets_ref);
    if (!b->activity.assetManager) bridge_fatal("no AAssetManager");
    // The system's files path is ASCII, so the modified-UTF-8 read is exact.
    if (files_dir) {
        const char* chars = env->GetStringUTFChars(files_dir, nullptr);
        if (chars) {
            b->files_dir = chars;
            env->ReleaseStringUTFChars(files_dir, chars);
        }
    }
    b->activity.internalDataPath = b->files_dir.c_str();
    b->activity.externalDataPath = nullptr;
    b->activity.obbPath          = nullptr;
    b->activity.sdkVersion       = android_get_device_api_level();
    b->activity.instance         = b;

    android_app& app = b->app;
    app.activity = &b->activity;
    pthread_mutex_init(&app.mutex, nullptr);
    pthread_cond_init(&app.cond, nullptr);
    int msgpipe[2];
    if (pipe2(msgpipe, O_CLOEXEC) != 0) bridge_fatal("no command pipe");
    app.msgread  = msgpipe[0];
    app.msgwrite = msgpipe[1];
    b->input_wake_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (b->input_wake_fd < 0) bridge_fatal("no input eventfd");
    app.cmdPollSource.id        = LOOPER_ID_MAIN;
    app.cmdPollSource.app       = &app;
    app.cmdPollSource.process   = process_cmd;
    app.inputPollSource.id      = LOOPER_ID_INPUT;
    app.inputPollSource.app     = &app;
    app.inputPollSource.process = process_input;

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&app.thread, &attr, bridge_entry, &app) != 0)
        bridge_fatal("no loop thread");
    pthread_attr_destroy(&attr);

    pthread_mutex_lock(&app.mutex);
    while (!app.running) pthread_cond_wait(&app.cond, &app.mutex);
    pthread_mutex_unlock(&app.mutex);

    g_bridge = b;
}

extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeSurfaceChanged(JNIEnv* env,
                                                         jclass /*clazz*/,
                                                         jobject surface) {
    Bridge* b = g_bridge;
    if (!b) return;
    ANativeWindow* win = ANativeWindow_fromSurface(env, surface);
    if (!win) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                            "the activity bridge: no ANativeWindow for the "
                            "surface");
        return;
    }
    android_app& app = b->app;
    pthread_mutex_lock(&app.mutex);
    if (win == app.pendingWindow) {
        // THE SAME SURFACE, CHANGED: the extra reference goes back and the
        // loop re-reads the window (adopt_window), nothing waited for.
        pthread_mutex_unlock(&app.mutex);
        ANativeWindow_release(win);
        write_cmd(*b, APP_CMD_WINDOW_RESIZED);
        return;
    }
    // A NEW SURFACE: the old one's TERM first where one is held (the NDK
    // glue's android_app_set_window), then INIT, and the wait until the loop
    // has taken the new window; the old reference is released only after,
    // its TERM processed by then.
    ANativeWindow* old = app.pendingWindow;
    if (old) write_cmd(*b, APP_CMD_TERM_WINDOW);
    app.pendingWindow = win;
    write_cmd(*b, APP_CMD_INIT_WINDOW);
    while (app.window != app.pendingWindow)
        pthread_cond_wait(&app.cond, &app.mutex);
    pthread_mutex_unlock(&app.mutex);
    if (old) ANativeWindow_release(old);
}

extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeSurfaceDestroyed(JNIEnv* /*env*/,
                                                           jclass /*clazz*/) {
    if (g_bridge) release_surface(*g_bridge);
}

extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeMotion(JNIEnv* env,
                                                 jclass /*clazz*/,
                                                 jobject event) {
    Bridge* b = g_bridge;
    if (!b || !event) return;
    const AInputEvent* copy = g_java_input.motion_from_java(env, event);
    if (copy) enqueue(*b, BridgeItem{copy, nullptr});
}

extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeFling(JNIEnv* /*env*/,
                                                jclass /*clazz*/,
                                                jint velocity_x,
                                                jint distance_x,
                                                jint duration_ms) {
    Bridge* b = g_bridge;
    if (!b) return;
    BridgeItem item;
    item.fling = true;
    item.offer = GuiFlingOffer{static_cast<int>(velocity_x),
                               static_cast<int>(distance_x),
                               static_cast<int>(duration_ms)};
    enqueue(*b, item);
}

// THE SYSTEM'S ANIMATIONS (the contract's nativeAnimatorsEnabled): one
// atomic, no queue item — the stretch reads it where EdgeEffect reads its
// own (gui_animators_enabled, scroll_physics.h).
extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeAnimatorsEnabled(JNIEnv* /*env*/,
                                                           jclass /*clazz*/,
                                                           jboolean enabled) {
    gui_set_animators_enabled(enabled == JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeKey(JNIEnv* env, jclass /*clazz*/,
                                              jobject event) {
    Bridge* b = g_bridge;
    if (!b || !event) return;
    const AInputEvent* copy = g_java_input.key_from_java(env, event);
    if (copy) enqueue(*b, BridgeItem{copy, nullptr});
}

// ONE COMMAND OF THE CHROME (the contract's nativeCommand; ui_command.h): the
// six arguments are GuiUiCommand's fields as they stand, the text's bytes
// copied out. A kind outside the list is dropped here, the one test the
// boundary owes (both sides are this build's own, so it is a program bug's
// tripwire and no more).
extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_UiCommands_nativeCommand(JNIEnv* env, jclass /*clazz*/,
                                                jint kind, jlong session,
                                                jlong a, jlong b_value,
                                                jint flags, jbyteArray text) {
    Bridge* b = g_bridge;
    if (!b) return;
    if (kind < 0 || kind >= kGuiUiCommandKindCount) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                            "the activity bridge: command kind %d is not "
                            "one of the chrome's", static_cast<int>(kind));
        return;
    }
    GuiUiCommand* cmd = new GuiUiCommand();
    cmd->kind    = static_cast<GuiUiCommand::Kind>(kind);
    cmd->session = static_cast<uint64_t>(session);
    cmd->a       = static_cast<int64_t>(a);
    cmd->b       = static_cast<int64_t>(b_value);
    cmd->flags   = static_cast<uint32_t>(flags);
    if (text) {
        const jsize n = env->GetArrayLength(text);
        if (n > 0) {
            cmd->text.resize(static_cast<size_t>(n));
            env->GetByteArrayRegion(
                text, 0, n, reinterpret_cast<jbyte*>(cmd->text.data()));
        }
    }
    enqueue(*b, BridgeItem{nullptr, cmd});
}

extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeActivityResumed(JNIEnv* /*env*/,
                                                          jclass /*clazz*/,
                                                          jboolean resumed) {
    Bridge* b = g_bridge;
    if (!b) return;
    write_cmd(*b, resumed == JNI_TRUE ? APP_CMD_RESUME : APP_CMD_PAUSE);
}

extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeDestroy(JNIEnv* env,
                                                  jclass /*clazz*/) {
    Bridge* b = g_bridge;
    if (!b) return;
    // A SURFACE STILL HELD IS LET GO FIRST (a destroy that came before its
    // surfaceDestroyed): its TERM exchange while the loop still answers, so
    // EGL lets go of the window before it is released.
    release_surface(*b);
    android_app& app = b->app;
    pthread_mutex_lock(&app.mutex);
    write_cmd(*b, APP_CMD_DESTROY);
    while (!app.destroyed) pthread_cond_wait(&app.cond, &app.mutex);
    pthread_mutex_unlock(&app.mutex);

    // The loop thread has ended: nothing reads the state any more.
    g_bridge = nullptr;
    close(app.msgread);
    close(app.msgwrite);
    close(b->input_wake_fd);
    pthread_cond_destroy(&app.cond);
    pthread_mutex_destroy(&app.mutex);
    env->DeleteGlobalRef(b->activity.clazz);
    env->DeleteGlobalRef(b->assets_ref);
    delete b;
}
