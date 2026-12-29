#include "platform_android.h"

#include "canvas_sink.h"   // GuiCanvasDrawList, the GL canvas's frame
#include "file_drop.h"     // the file offer's slot (nativeFileOffer)
#include "gui_font.h"
#include "gui_main.h"
#include "playback.h"      // GuiAudioOutput, audio_output's answer

#include <android/asset_manager.h>
#include <android/choreographer.h>
#include <android/configuration.h>
#include <android/input.h>
#include <android/log.h>
#include <android/looper.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <android/window.h>
#include <android_native_app_glue.h>

#include <dlfcn.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include <jni.h>

#include <pthread.h>
#include <sys/eventfd.h>
#include <sys/system_properties.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cassert>
#include <cerrno>
#include <clocale>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// THE ONE BACKEND (architect 2026-10-30, the tablet the one platform). What
// is here is class A of the seam — the mechanics: the glue's lifecycle, the
// ALooper run loop, the cairo -> window present (the GL texture, present),
// the AMotionEvent decode and this platform's stubs. THE WINDOW IT PRESENTS TO
// THE GUI IS THE WHOLE SURFACE, CanvasView's (architect 2026-11-29, the port
// to real Material 3 components: the SurfaceView between the chrome's two
// rows, res/layout/main.xml), and CanvasView hands every pointer event down
// in its own coordinates, so a surface pixel, a GUI pixel and a touch
// coordinate are one grid (the rule is at width_, platform_android.h). The
// POLICY (the touch
// state machine, the logical pointer, the
// containment conversion) is in GuiInputCore; every input
// event decoded below is handed to that object in plain window-pixel doubles.
//
// android_main lives at the bottom of this file: it is this platform's entry
// point and calls the one portable GUI body, gui_main (gui_main.h).
//
// THE WINDOW IS AN ORDINARY sRGB LAYER (architect 2026-11-29; the rule is
// at adopt_window): every authored color is an sRGB byte triple, NOTHING
// CONVERTS (render.h's palette block), and the bytes this file hands the
// window are the authored ones, placed byte for byte, as every Android app
// hands its colors. THE SURFACE IS EGL'S (2026-10-13, the GL canvas): the
// window surface is created with no colorspace attribute, EGL's default
// (ensure_gl_surface), and the bytes reach the layer through a texture that
// places them unfiltered (present).

// ---------------------------------------------------------------------------
// The logcat sink for the GUI's own diagnostics
// ---------------------------------------------------------------------------

// EVERY DIAGNOSTIC THIS PROGRAM WRITES GOES TO stderr, in ~200 fprintf sites
// spread across the GUI, the parser and the engine — none of which knows what
// platform it is on, and none of which should. On Android a bare stderr write
// goes to /dev/null, so the whole diagnostic surface would be silently gone.
// The fix is at the FILE DESCRIPTOR, not at the call sites: stdout and stderr
// are redirected onto a pipe and one detached thread turns each line into an
// __android_log_write. That is the smallest thing that keeps every existing
// message, and it costs one thread that spends its life blocked in read().
namespace {

constexpr const char* kLogTag = "warptempo";

void* log_pump(void* arg) {
    const int read_fd = static_cast<int>(reinterpret_cast<intptr_t>(arg));
    std::string line;
    char        buf[512];
    for (;;) {
        const ssize_t n = read(read_fd, buf, sizeof(buf));
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            break;
        }
        for (ssize_t i = 0; i < n; ++i) {
            if (buf[i] == '\n') {
                __android_log_write(ANDROID_LOG_INFO, kLogTag, line.c_str());
                line.clear();
            } else if (line.size() < 4096) {
                line.push_back(buf[i]);
            }
        }
    }
    if (!line.empty()) {
        __android_log_write(ANDROID_LOG_INFO, kLogTag, line.c_str());
    }
    // EOF means every writer is gone and this pump is finished; the read end
    // is this thread's to close.
    close(read_fd);
    return nullptr;
}

// THE SINK IS THE PROCESS'S, AND THE PROCESS IS ONE ACTIVITY'S: android_main
// runs exactly once per process, because MainActivity.onDestroy ends the
// process with the activity (2026-10-07; the rule and its reason are at
// android_main's tail), so this installs once with no guard against a second
// entry — there is none.
void route_stdio_to_logcat() {
    int fds[2];
    if (pipe(fds) != 0) return;
    // Line-buffer both streams so a message reaches the pump at its newline
    // rather than when a 4 KB block fills.
    setvbuf(stdout, nullptr, _IOLBF, 0);
    setvbuf(stderr, nullptr, _IOLBF, 0);
    // The originals are kept only so the failure arm below can put them back.
    const int saved_out = dup(STDOUT_FILENO);
    const int saved_err = dup(STDERR_FILENO);
    dup2(fds[1], STDOUT_FILENO);
    dup2(fds[1], STDERR_FILENO);
    close(fds[1]);
    pthread_t t;
    if (pthread_create(&t, nullptr, log_pump,
                       reinterpret_cast<void*>(
                           static_cast<intptr_t>(fds[0]))) != 0) {
        // NO READER MEANS THE REDIRECTION MUST COME BACK OUT. Left as it is,
        // every diagnostic in the program would write into a pipe nobody
        // drains, and the GUI thread would block for good on the fprintf that
        // fills the last of the pipe's buffer. Restoring the descriptors costs
        // the logcat sink and keeps the program running.
        if (saved_out >= 0) dup2(saved_out, STDOUT_FILENO);
        if (saved_err >= 0) dup2(saved_err, STDERR_FILENO);
        close(fds[0]);
        if (saved_out >= 0) close(saved_out);
        if (saved_err >= 0) close(saved_err);
        return;
    }
    pthread_detach(t);
    if (saved_out >= 0) close(saved_out);
    if (saved_err >= 0) close(saved_err);
}

// ---------------------------------------------------------------------------
// The glue state, parked for the GuiPlatform the GUI body constructs
// ---------------------------------------------------------------------------

// THE ONE FILE-SCOPE POINTER, and why it has to exist: gui_main constructs its
// GuiPlatform as an ordinary local, through the portable gui_main body, so
// there is no argument through which android_main could hand it the glue's
// `android_app*`. android_main parks it here BEFORE calling gui_main and
// init() adopts it; the one static gui_main asks before any GuiPlatform
// exists (device_config_defaults) reads it too, and nothing
// writes it but android_main. The lifetime is trivially safe — android_main's
// own frame outlives gui_main's — and it is never cleared: nothing reads it
// once gui_main has returned, and android_main runs once per process (its
// tail), so no later entry could find a stale one.
android_app* g_android_app = nullptr;

// FINISHING THE ACTIVITY IS ONE ACT, ASKED AT MOST ONCE PER ACTIVITY. Two
// roads end this process and both must tear the activity down, or the process
// is left with a live activity nobody has asked to go: the GUI's own quit
// (GuiPlatform::request_exit) and a FATAL STARTUP REFUSAL that returns out of
// gui_main before any GuiPlatform exists — a malformed device config, or no
// project under the projects path (device_config.h, project_model.h). The
// second road has no platform object to ask, so the ask lives here at file
// scope beside the glue pointer, and android_main's tail takes it.
// THE ASK IS AN UPCALL (architect 2026-11-29, the activity bridge:
// MainActivity is no NativeActivity, so ANativeActivity_finish has no
// activity to reach): MainActivity.finishFromNative(), which posts the
// platform's finish (MainActivity.finishForGood) to the UI thread and
// returns (the JNI contract, android_bridge_glue.cpp's
// head). The thread may be attached or not — request_exit's ask runs
// attached (init's attach), the tail's after shutdown's detach — so the ask
// attaches for itself where it must and detaches what it attached; the
// method is looked up here, the ask being made once. A Java exception is
// described and cleared, and a missing method is one line: the activity
// then stays until the system takes it (the residual a startup refusal
// would meet), no recovery code.
// The FLAG rather than a second call is what makes the two roads safe to
// share: the first asker wins and every later one is a no-op. NEVER RESET:
// the process ends with the activity (android_main's tail), so no second
// activity in this process exists to be asked anything.
// THE ASK IS ONLY HALF THE ORDERING: the finish is asynchronous, so the
// framework's teardown lands on this thread afterwards and this thread must
// still be there to acknowledge it. Both halves are stated together at
// android_main's tail, where the wait for that teardown lives.
bool g_activity_finish_asked = false;

void finish_activity_once(android_app* app) {
    if (g_activity_finish_asked) return;
    if (!app || !app->activity || !app->activity->vm) return;
    g_activity_finish_asked = true;
    JavaVM* vm = app->activity->vm;
    JNIEnv* env = nullptr;
    bool attached_here = false;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) !=
        JNI_OK) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK || !env) {
            std::fprintf(stderr, "warptempo_gui: AttachCurrentThread failed; "
                                 "the activity was not asked to finish\n");
            return;
        }
        attached_here = true;
    }
    jclass cls = env->GetObjectClass(app->activity->clazz);
    jmethodID finish =
        cls ? env->GetMethodID(cls, "finishFromNative", "()V") : nullptr;
    if (finish) env->CallVoidMethod(app->activity->clazz, finish);
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
    if (!finish)
        std::fprintf(stderr, "warptempo_gui: MainActivity.finishFromNative "
                             "not found; the activity was not asked to "
                             "finish\n");
    if (cls) env->DeleteLocalRef(cls);
    if (attached_here) vm->DetachCurrentThread();
}

// ---------------------------------------------------------------------------
// Damage coalescing
// ---------------------------------------------------------------------------

template <typename Rect>
bool contains_rect(const Rect& outer, const Rect& inner) {
    return outer.x <= inner.x &&
           outer.y <= inner.y &&
           outer.x + outer.w >= inner.x + inner.w &&
           outer.y + outer.h >= inner.y + inner.h;
}

template <typename Rect>
bool append_coalesced_rect(std::vector<Rect>& rects, const Rect& nr) {
    for (const Rect& e : rects) {
        if (contains_rect(e, nr)) return false;
    }
    rects.push_back(nr);
    rects.erase(
        std::remove_if(rects.begin(), rects.end() - 1,
                       [&](const Rect& e) { return contains_rect(nr, e); }),
        rects.end() - 1);
    return true;
}

// ---------------------------------------------------------------------------
// The GL canvas's fatal lines (2026-10-13; the road is at present, its GL
// calls GuiGlCanvas's, gl_canvas.cpp)
// ---------------------------------------------------------------------------

// A FAILURE OF THE GL ROAD'S SETUP IS FATAL: the display, the config, the
// context, the plain window surface, the make current and the shaders have
// no fallback — the GL canvas is the one road (architect 2026-10-30), a rare
// non-silent fault gets no recovery code.
[[noreturn]] void gl_fatal(const char* what, int code) {
    __android_log_print(ANDROID_LOG_FATAL, kLogTag,
                        "the GL canvas: %s (0x%x)", what, code);
    abort();
}

// THE GL CANVAS OWNER'S FATAL LINE (GuiGlCanvasHost, gl_canvas.h): the
// programs, the shaders and the frame's GL calls live in GuiGlCanvas
// (gl_canvas.cpp, 2026-10-14), which names no platform's log; a shader that
// fails to compile or a program that fails to link reaches logcat here,
// its message whole, and the process stops (gl_fatal's rule).
[[noreturn]] void gl_canvas_fatal(const char* message) {
    __android_log_write(ANDROID_LOG_FATAL, kLogTag, message);
    abort();
}

// ---------------------------------------------------------------------------
// The looper identifiers this backend adds
// ---------------------------------------------------------------------------

// LOOPER_ID_MAIN (1) and LOOPER_ID_INPUT (2) are the glue's; everything from
// LOOPER_ID_USER (3) up is ours. The four worker slots are contiguous so the
// dispatch can index them, and the ORDER they are dispatched in is the
// registration order (async renderer, waveform, checkpoint, prefetch). THE MEDIA
// COMMAND SOURCE IS NOT A FIFTH WORKER SLOT: the
// worker fds are per project (re-registered each session, forgotten at its
// tail), while the car's eventfd is this backend's own and lives with the
// process like the timer, so it takes the ident after the worker range and
// is watched once in init() and unwatched in shutdown().
constexpr int kIdentTimer   = LOOPER_ID_USER;       // 3
constexpr int kIdentWorker0 = LOOPER_ID_USER + 1;   // 4..7
constexpr int kWorkerCount  = 4;
constexpr int kIdentMedia   = LOOPER_ID_USER + 1 + kWorkerCount;   // 8

// THE MEDIA COMMAND SINK, reached from the JNI entry below on the UI thread.
// ONE MUTEX GUARDS THE POINTER, THE QUEUE BEHIND IT AND THE WAKE EVENTFD'S
// LIFETIME: init() parks `this` here and shutdown() clears it under the lock,
// the JNI entry reads the pointer, pushes AND WRITES THE EVENTFD under the
// same lock, and pump()'s drain swaps the queue out under it too — so a
// command can never reach an object that is being dismantled, and neither
// side needs a second lock. THE WAKE IS INSIDE THE CRITICAL SECTION ON
// PURPOSE (the rule the whole road rests on: after the synchronized shutdown
// edge no producer can touch the retired wake source): the descriptor is read
// and written with the sink still proved live, so shutdown's close — which
// happens after it has nulled the sink under this lock, and therefore after
// every producer that could still find the fd has finished — can never race a
// write onto a closed or reused descriptor. Holding the lock across the write
// costs nothing: an 8-byte write to a NONBLOCKING eventfd never blocks, it
// either adds to the counter or fails EAGAIN at once, so the drain thread is
// never kept waiting on a producer.
//
// A command that arrives before init() or after shutdown() finds the pointer
// null and is DROPPED (the first drop rule). A file-scope pointer rather than
// g_android_app->userData because that pair is written by the glue thread
// with no lock the UI thread could take.
std::mutex   g_media_mutex;
GuiPlatform* g_media_sink = nullptr;

// UTF-8 TO UTF-16 for the strings that cross into Java. NewStringUTF wants
// MODIFIED UTF-8 — no four-byte sequences, and CheckJNI (live in this
// debuggable build) aborts the process on one — so the conversion is done
// here and NewString takes UTF-16 code units, supplementary planes as
// surrogate pairs. A title is a file name off the disk or a project's folder
// name, free UTF-8; nothing here refuses, since a bad name on the head
// unit's display is a name and a dead app is not.
//
// THE CONTRACT, EXACTLY: every input byte is consumed, and a byte that does
// not open a well-formed sequence yields ONE U+FFFD, after which the scan
// resumes at the NEXT byte — so the tail of a rejected sequence is examined
// again on its own terms and each stray continuation byte becomes its own
// U+FFFD. A sequence is well-formed only if it is the SHORTEST spelling of
// its scalar — an overlong form decodes as no character at all, because
// accepting one would let `C0 AF` spell '/' and `E0 80 80` spell U+0000,
// which is how an overlong sequence smuggles a separator or a terminator past
// a check made on the decoded text. So the lead byte's own range excludes
// C0/C1 and F5..FF, and the decoded scalar is compared against the minimum
// its length may spell; surrogates and anything past U+10FFFF are refused the
// same way.
void append_utf16(std::vector<jchar>& out, std::string_view s) {
    // The smallest scalar a sequence of each length is allowed to spell,
    // indexed by that length.
    static constexpr uint32_t kMinScalar[5] = {0, 0, 0x80, 0x800, 0x10000};
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp   = 0xFFFD;
        size_t   len  = 1;
        if (c < 0x80) {
            cp = c;
        } else if (c >= 0xC2 && c <= 0xDF) { cp = c & 0x1F; len = 2; }
        else if (c >= 0xE0 && c <= 0xEF)   { cp = c & 0x0F; len = 3; }
        else if (c >= 0xF0 && c <= 0xF4)   { cp = c & 0x07; len = 4; }
        // Anything else is a lead byte no well-formed sequence has — a bare
        // continuation byte, the overlong two-byte leads C0 and C1, or
        // F5..FF, which lead only past U+10FFFF — and stays the U+FFFD this
        // started as.
        if (len > 1) {
            if (i + len > s.size()) { len = 1; cp = 0xFFFD; }
            else {
                for (size_t k = 1; k < len; ++k) {
                    const unsigned char cc = static_cast<unsigned char>(s[i + k]);
                    if ((cc & 0xC0) != 0x80) { cp = 0xFFFD; len = 1; break; }
                    cp = (cp << 6) | (cc & 0x3F);
                }
                if (len > 1 &&
                    (cp < kMinScalar[len] || cp > 0x10FFFF ||
                     (cp >= 0xD800 && cp <= 0xDFFF))) {
                    // An overlong, a surrogate or an out-of-range scalar: one
                    // U+FFFD, and the scan resumes at the byte after the lead
                    // rather than swallowing the whole sequence.
                    cp  = 0xFFFD;
                    len = 1;
                }
            }
        }
        if (cp >= 0x10000) {
            const uint32_t v = cp - 0x10000;
            out.push_back(static_cast<jchar>(0xD800 + (v >> 10)));
            out.push_back(static_cast<jchar>(0xDC00 + (v & 0x3FF)));
        } else {
            out.push_back(static_cast<jchar>(cp));
        }
        i += len;
    }
}

// ---------------------------------------------------------------------------
// The panel's rate and the vsync callback's sink
// ---------------------------------------------------------------------------

// THE VOTE'S RATE, AND THE BEAT'S UNIT UNTIL A CALLBACK CARRIES A PERIOD
// (architect 2026-12-10: "Number 1, agree to build it"): THE PANEL'S TOP
// RATE, READ FROM THE PLATFORM, no constant of this tablet — the highest
// refresh rate of the activity's display's modes at the current mode's
// resolution, Hz, as the platform states it (MainActivity.panelTopRate);
// 0 until it is sent. IT FOLLOWS THE SYSTEM'S MOTION SMOOTHNESS as the
// platform shows the display's modes to an app: on this tablet 90 under
// Adaptive and 60 under Standard (measured 2026-12-10, the launch's vote
// logged at each; LEVEL 4, the tablet's own build, seen, not a documented
// platform rule). SO IT IS RE-READ AT EVERY RETURN TO THE FRONT AND THE VOTE
// RE-MADE WHEN IT CHANGED: the JNI contract's nativePanelTopRate hands it
// down on the UI thread from onCreate, before nativeCreate creates the
// loop's thread, and again at every onResume, before that resume's own
// nativeActivityResumed, so the loop finds the new number when it handles
// the resume (on_app_cmd's APP_CMD_RESUME, which re-votes where it differs
// from the rate last voted, GuiPlatform::voted_rate_hz_). ONE NUMBER, NO
// INVARIANT WITH ANOTHER: a relaxed atomic, written on the UI thread while
// the loop's thread reads it. It is the number adopt_window's setFrameRate
// vote asks of the panel (the vote and its ruling are there), and its period
// (vote_period_ns below) is THE BEAT's unit (beat_unit_ns below) while no
// vsync callback has carried the working panel's own period
// (g_working_panel_period_ns below); the loop's tick is derived from that
// unit (tick_length_ms, the rule there).
std::atomic<float> g_panel_top_rate_hz{0.0f};

// THE RATE'S ONE READ (the rule above), every reader's, on the loop's
// thread: a start whose rate was never sent is a program bug, and this is
// its one tripwire, a FATAL line written to logcat directly and abort (the
// fatal lines' road above; render.cpp's display_density_percent is the
// density's twin).
float panel_top_rate_hz() {
    const float hz = g_panel_top_rate_hz.load(std::memory_order_relaxed);
    if (!(hz > 0.0f)) {
        __android_log_write(ANDROID_LOG_FATAL, kLogTag,
                            "the start: the panel's top rate was never sent "
                            "(nativePanelTopRate)");
        abort();
    }
    return hz;
}

// THE VOTE'S PERIOD, ns: 1 s over the rate as stored now, rounded to whole
// ns (11111111 at 90 Hz, 16666667 at 60, this tablet's).
int64_t vote_period_ns() {
    return std::llround(1e9 / static_cast<double>(panel_top_rate_hz()));
}

// THE BEAT, ONE NUMBER FOR EVERY FRAME, AND THE NUMBER IS THE DEVICE'S
// (ONE number for every frame is his of 2026-11-16: "If the scanner is going
// to be at 45, everything else can be also pinned at 45", "Good, I agree.";
// the number the device config's `frame_beat`, architect 2026-12-04, "Yes on
// the beat key": "so I could tune it ... certain things are okay enough at
// 45 ... I may get a new tablet with better performance"; three, the
// measured safe value, his of 2026-12-03: "i lean 30fps with core"; the
// first-run value the defaults file's, whatever its last snapshot held,
// device_config.h's THE FIRST-RUN VALUES): EVERY FRAME, WHATEVER IT
// DRAWS, IS FOLLOWED BY ONE BEAT — g_frame_beat refreshes OF THE WORKING
// PANEL, the beat's unit B = beat_unit_ns() each (the period the panel
// really runs at, g_working_panel_period_ns below; the gate built panel-agnostic
// for a later tablet, architect 2026-12-10: "Google says that there's
// already Samsung Galaxy tabs at 120 Hertz. Presumably those also have
// better performance. And I may be able to squeeze more out of them. Let's
// go ahead and do the frame base rate, or the frame skip rate."): on the
// 90 Hz panel FOUR, 44.4 ms, 22.5 a second (`4`), THREE, 33.3 ms, 30 (`3`),
// TWO, 22.2 ms, 45 (`2`), or ONE, 11.1 ms, 90 (`1`); on the 60 Hz panel
// 66.7, 50, 33.3 and 16.7 ms, 15, 20, 30 and 60; on a 120 Hz panel 33.3,
// 25, 16.7 and 8.3 ms, 30, 40, 60 and 120 (`4` IS FOR SUCH A PANEL, where
// `3` gives 40 and no other word about 30, architect 2026-12-11: "Agree to
// all.") — the scanner, a drag under the pen, a pan, a pinch,
// a fling, a spring, a landing and a marker's fade alike. THE
// SYSTEM'S MOTION SMOOTHNESS CHOOSES THE PANEL, THE KEY THE REFRESHES PER
// FRAME (architect 2026-12-10): under Adaptive the panel runs at 90, held
// there by adopt_window's vote, the panel's top rate (g_panel_top_rate_hz,
// on this tablet 90 there); under Standard at 60, the vote 60 too, the top
// rate the platform shows under it.
// THE BEAT IS NO PANEL MODE: the panel runs at its rate and this gate makes
// the frames' rate; ONE BEAT, never one rate for a costly frame and another
// for a cheap one, at any word. THE NUMBER IS SEATED ONCE, AT THE LAUNCH,
// before the loop runs (GuiPlatform::set_frame_beat, from gui_main's device
// config), and a change of the key is the next launch's. Its readers — the
// gate below, the presentation stamp (presentation_stamp_ns) and the
// chrome's moving sections (GuiPlatform::frame_beat_ns) — compute from it
// and from the unit at every use and keep nothing made from either, so
// nothing holds a stale beat when the unit moves between two frames (the
// learned period moves in a vsync callback alone, before its own compare:
// a period first carried, one shorter past the band, the relearn after a
// return to the front; the vote's fallback before any is carried follows
// the stored rate, BEFORE ANY CALLBACK HAS CARRIED A PERIOD below); the
// number itself does not move (no live switch is asked). The
// vsync callback (AndroidCallbacks::vsync_arrived) counts a vsync as due
// only when its frame time is at least g_frame_beat · B less
// kAppFrameToleranceNs past the frame time of the vsync
// that last PAINTED (last_painted_vsync_ns_, pump's tail its one writer). A
// vsync not due leaves the damage standing, and pump's tail re-posts the
// callback as for any damage, so the frame lands on the next due vsync — no
// damage is dropped and nothing spins (one callback per vsync). With no
// frame painted yet, or after a rest longer than a beat, the first vsync is
// due at once.
//
// WHY THREE REFRESHES IS THE SAFE VALUE (architect 2026-12-03; every
// refresh and every measurement of this paragraph the 90 Hz panel's, under
// Adaptive): MAGNIFY'S INNER
// CORE ("inner core is very helpful for orientation"), MEASURED AS A SECOND
// FAMILY OF BARS DRAWN OVER THE FIRST: a lit frame the tablet's GPU did
// not finish inside two refreshes and did inside three, so three was the
// safe value of that picture, the one `2` was not yet fit for. THE CORE
// AS A SWITCH OF THE ONE WAVE'S COLOR (architect 2026-12-07; render.h's WHY
// THE CORE IS A SWITCH OF COLOR owns the reason) aims at a lit frame inside
// two refreshes, "a decent 45"; the lit frame so is MEASURED inside two
// refreshes by injected swipes (2026-12-07, the numbers at render.h's WHY THE
// CORE IS A SWITCH OF COLOR), AND UNDER HIS OWN HAND (2026-12-10: one minute
// of his real use, Magnify lit, the layer's --latency ring joined to his
// pen's samples): a frame's own start to the GPU's fence p50 15.4 ms, p90
// 18.8, p99 about 21 of the 22.2 ms beat; 97.7 % of steps one beat; 1.1 % of
// frames a refresh late (the numbers in full at
// docs/engineering/android_notes.md §18.9). TWO (45 A SECOND) IS THE RATE HE
// WORKS AT (architect 2026-12-10: "45 feels like it's running very
// smoothly"; the tablet's config and the defaults file hold `2`). `3` stays
// a word of the key: the slower beat, for a heavier picture or a slower
// tablet. MEASURED by
// timestats' per-layer post2acquire, SurfaceFlinger's receipt of the buffer
// (moments after the app's swap) to the GPU's fence
// (docs/engineering/android_notes.md §18, the instrument), the core a
// second family of bars in both: at two
// refreshes, 22.2 ms, 30 to 42 ms in every lit run under his pen
// (2026-12-02), every such frame shown one or two refreshes late; at three,
// 33.3 ms, this constant at 3, Magnify lit,
// 2619 frames under his pen, 19.7 ms (15 to 24), 97.0 % of frames on their
// stamp (2026-12-03). His words on that build: "30 fps may be acceptable -
// the wobbly scanner (limp noodle effect) is slightly mitigated by the 4dp
// thickness"; "at 30fps, the soggy noodle effect on scanner is mitigated by
// the 4dp thickness, and i also work with my eyes closed a lot, esp once
// the initial marker is placed down". AN EVEN STEP OVER A FASTER UNEVEN ONE
// (his words, 2026-11-16, on his glass with every frame two refreshes apart:
// "I don't see any drops ... it feels fine because it feels even, the drops.
// It doesn't feel like at 90 where it's mostly smooth and then occasionally
// it'll lag really bad.").
//
// WHY ONE REFRESH A FRAME IS NOT HIS RATE ON THIS TABLET, THOUGH THE WORD
// EXISTS (architect 2026-12-10; 2026-12-09 for 90). THE WORD `1` IS THERE
// FOR A LATER TABLET (the panel-agnostic gate's ruling, 2026-12-10, above).
// ON THIS TABLET IT IS CLOSED AS HIS CHOICE AT BOTH PANELS.
// ON THE PANEL AT 90 (one refresh, 11.1 ms): closed on his glass, "90 is
// too stuttery" (2026-12-09): the frame's GPU job in the fade band is about
// 11 ms, the beat itself, and 6 to 8 % of steps doubled (android_notes.md
// §18.8). ON THE PANEL HELD AT 60 BY THE TABLET'S Motion smoothness AT
// STANDARD (one refresh, 16.7 ms): closed on his glass and by the capture of
// his hand (2026-12-10): "60 felt a little hitchy"; "there's a hitch or a
// latency sometimes that it just doesn't feel quite right". IN HIS USE A
// FRAME'S WORK IS ABOUT 15 ms (p50 14.8, p90 16.4 at 60): 2 ms to spare of
// 16.7 where two refreshes of 90 leave 7 of 22.2; about one frame in eighteen
// runs past the beat, and a frame landed a refresh late holds every frame
// behind it late until the motion pauses (82 frames, 1.4 s, the picture
// 16.7 ms further behind the pen, once in his minute). AND 60 IS NO CLOSER TO
// THE PEN: the system's lead on the 60 Hz panel is 33.3 ms where on the 90 Hz
// panel it is 22.2, so a frame's start to its showing is 33.3 ms at 60 and at
// 45 alike. The number to beat before 60 is asked again: a frame's work in
// his use well under that 15 ms (§18.9). AT `1` THE GATE GIVES THESE RATES
// (a threshold of one working period less the tolerance makes every vsync
// of the working panel due: 90 on the 90 Hz panel, 60 on the 60 Hz panel).
//
// MEASURED on the tablet 2026-11-16 at two refreshes a frame, flat 45 then
// (12 s a state, Motion
// smoothness Adaptive, the panel pinned at 90): a play at fine and at coarse
// zoom, and a play scrolling its picture with MAGNIFY dark and lit, 45.5 fps, every step
// 21-22 ms, none late (the scroll's GPU p50 / max 10 / 12 ms dark, 11 / 14 lit);
// a pan at a landing 43.7 / 43.5 fps (dark / lit) and between levels
// 43.6 / 43.7, 22 ms steps with one or two of 33 ms per 12 s (GPU p50 / max
// 11 / 14 dark and 11 / 13 lit at the landing, 15 / 16 and 20 / 21 between
// levels); an oscillating pinch 41.0 / 41.1 fps, 22 ms steps with about
// twenty of 33 ms per 12 s, dark and lit alike — the dark pinch's GPU at
// 15 ms, so those misses are the loop's side of a pinch frame, not the
// GPU's (unexplored; he zooms with the pen's barrel and does not feel them).
//
// A FRAME PAINTED OUTSIDE THE GATE (the open's hold's one frame,
// present_held_frame — the load's drain presents nothing under the hold)
// records no vsync, so the gate still measures from the last GATED frame's
// vsync (none at a cold launch), which the load that follows the hold's
// frame leaves far more than a beat behind: the first vsync after is due at
// once. A paint that presents nothing (the hold, no window, a failed swap)
// records none either, so the vsync after it is due at once — the vsync it
// is measured from is a whole beat old already.
//
// THE PANEL IDLES AT REST: SurfaceFlinger drops it to 30 Hz once no layer
// has presented for 250 ms (measured 2026-11-13 under the 90 Hz pin, 90 ->
// 30, the vote not holding it; under Standard too, whose range is 30 to 60:
// measured 2026-12-10), and the first frames after a rest land at
// that rate until it climbs back, so the first frame after a rest may land
// late, a contact resting still on the glass included (measured 2026-12-01:
// about 245 ms after the last present). THREE ROADS KEEP IT AWAKE (the
// owner kDisplayKeepAliveFastStopMs, playback_lifecycle.h): two where the
// scanner is about to run (architect 2026-11-16) — the brief window after a
// fast Stop, one frame of the keepers' one cell
// (Viewport::invalidate_keep_alive_cell) per
// GuiPlatform::display_keep_alive_ms(), and the A/B audition's rests, that
// cell at every tick (main.cpp's tick) — and the third while the pen or a
// contact is at the canvas (architect 2026-12-01), that cell per
// display_keep_alive_ms() as in the window — frames on the beat like any
// other.
// Everywhere else at rest nothing presents and the late first frame is
// accepted. THE UNIT ON THE IDLE PANEL: the working period is the shortest
// a callback has carried, within the estimate's noise
// (g_working_panel_period_ns, the rule and WHY THE SHORTEST), so
// the idle panel's slower vsyncs leave the beat counted in the working
// panel's period, and the frame lands on the idle panel's first vsync at or
// past the threshold (THE TOLERANCE's cases below: every idle vsync, 30 a
// second, but at `3` and `4` on the 60 Hz panel's unit and at `4` on the
// 90 Hz panel's, every second, 15 a second, until the panel climbs). The
// three roads above are what keep the panel off idle where it matters;
// none of their numbers is reckoned in a refresh period (they are ms
// against the system's idle timer, 250 ms on this tablet;
// read_display_keep_alive_ms).
//
// THE TOLERANCE, 4 ms, ONE NUMBER FOR EVERY PANEL RATE AND EVERY WORD: the
// threshold g_frame_beat · B − 4 ms (B the beat's unit, beat_unit_ns) must
// stand STRICTLY PAST the vsync that is too early and AT OR BEFORE the one
// that is due: the gate (AndroidCallbacks::vsync_arrived) takes a vsync
// whose distance from the last painted one is at least the threshold, so a
// threshold exactly on the due vsync still takes it, and the strict side is
// the early one.
// ON THE WORKING PANEL ITSELF (the callback's vsyncs B apart): N · B − 4
// stands strictly between the vsync (N − 1) · B and the vsync N · B for
// every period over 4 ms, at every word N: the due vsync 4 ms past the
// threshold, the one before it B − 4 under it — 7.11 at 90 Hz, 12.67 at 60,
// 4.33 at 120 (not this panel) — so the frame lands on every N-th vsync:
// at 90 Hz 90, 45, 30, 22.5 a second at `1`, `2`, `3`, `4`; at 60 Hz 60,
// 30, 20, 15; at 120 Hz 120, 60, 40, 30.
// B IS AN ESTIMATE THE SYSTEM CARRIED, NOT THE PANEL'S EXACT PERIOD P. THE
// BAND (kWorkingPeriodBandDivisor) bounds B against the estimates carried
// after it, not against P: it is what stops the unit from following the
// estimate's noise (every later estimate at least B − B / 16, so B stands at
// most a fifteenth over the shortest of them). WHAT THE MARGINS REST ON is
// the kept estimate standing within the estimator's own error of the real
// period (measured 2026-12-10: 0.33 % at 90 Hz, 11.111 kept against 11.074;
// 0.4 % at 60, 16.667 against 16.60), B over P by 0.04 to 0.07 ms: the due
// vsync N · P is taken while N · B − 4 ≤ N · P, that is N · (B − P) ≤ 4 ms,
// and those numbers cost N times 0.04 to 0.07 ms of the 4, at most 0.27 ms
// (60 Hz, `4`); a B a few microseconds under P costs the early margin
// P − 4 as little. THE BAND'S EDGE IS THE BOUND, NOT A STATE THE TABLET HAS
// SHOWN: a B a full fifteenth over P would cost N · P / 15 — at 90 Hz 0.74,
// 1.48, 2.22, 2.96 ms at `1`, `2`, `3`, `4`, the late margin left at `4`
// 1.04 ms; at 60 Hz 1.11, 2.22, 3.33, the late margin left at `3` 0.67 ms,
// and past the 4 at `4` (4.44); at 120 Hz 0.56, 1.11, 1.67, 2.22; on a
// 30 Hz working panel 2.22 and then past the 4 at `2`, `3` and `4` (4.44,
// 6.67, 8.89) — and on the idle panel's cases below the narrowest (unit
// 11.11 at `3`, unit 16.67 at `2`) would put the threshold at 31.56, 1.78
// under the first idle vsync, and unit 16.67 at `4` at 67.11, 0.44 past
// the second (a frame one idle vsync late).
// ON A PANEL SLOWER THAN THE UNIT (the idle 30 Hz panel, 33.33 ms apart; a
// panel capped while the app stays in front): the frame lands on that
// panel's first vsync at or past the threshold, never earlier than the beat
// less the tolerance. This tablet's cases, on the idle panel:
//   UNIT 11.11 (the 90 Hz panel): at `1` the threshold 7.11, 26.22 under the
//     first idle vsync; at `2` 18.22, 15.11 under it; at `3` 29.33, 4 under
//     it: every idle vsync, 30; at `4` 40.44, 7.11 past the first (33.33)
//     and 26.22 under the second (66.67): every second idle vsync, 15 a
//     second until the panel climbs.
//   UNIT 16.67 (the 60 Hz panel): at `1` the threshold 12.67, 20.67 under
//     the first idle vsync; at `2` 29.33, 4 under it: every idle vsync, 30;
//     at `3` 46.0, 12.67 past the first (33.33) and 20.67 under the second
//     (66.67); at `4` 62.67, 29.33 past the first and 4 under the second:
//     at both every second idle vsync, 15 a second until the panel climbs.
//   The narrowest margin on the late side is 4 (unit 11.11 at `3`, unit
//     16.67 at `2` and at `4`), on the early side 7.11 (unit 11.11 at `4`);
//     over every case above the narrowest early side is the 120 Hz working
//     panel's 4.33.
// BEFORE ANY CALLBACK HAS CARRIED A PERIOD since the launch (callbacks with
// no timeline of their own; on the timeline road the first callback that
// carries one seats it before its own compare) the unit is the vote's
// period, the panel's top rate's as stored now (vote_period_ns): on this
// tablet 11.11 under Adaptive and 16.67 under Standard, each the period of
// the panel that setting runs, so the frame lands on every N-th vsync as on
// the working panel. ON A PANEL BELOW THE VOTE'S RATE (a 60 Hz panel under
// the unit 11.11) `1` takes every vsync, 60 a second, `2` and
// `3` every second, 30 (thresholds 18.22, 1.56 past the first vsync, and
// 29.33, 12.67 past it, each under the second), and `4` every third, 20
// (threshold 40.44, 7.11 past the second and 9.56 under the third). ON THE
// FRAME CALLBACK'S ROAD (FrameTimelineApi absent) NO CALLBACK CARRIES A
// PERIOD FOR THE WHOLE SESSION and the unit is the vote's period
// throughout, following the rate as re-read at each return to the front:
// on the panel at its top rate 1, 2, 3 and 4 refreshes a frame at `1`,
// `2`, `3`, `4`; on a 60 Hz panel under the unit 11.11, 1, 2, 2 and 3.
// A frame time is the vsync's own timestamp (CLOCK_MONOTONIC), its jitter
// well under a millisecond, so with the kept estimate within the
// estimator's measured error (above) no margin is within its reach: the
// beat never takes a vsync early and never skips the one it is due on. At
// the band's edge the 0.67 ms left at 60 Hz, `3`, would be within it, and
// at 60 Hz, `4`, the band's edge alone is past the tolerance (4.44 ms of
// the 4, above): at the band's edge the margins hold through `3` at 60 Hz
// and through `4` at 90 and 120 Hz.
// g_frame_beat'S CONSTRUCTION STATE, 3, IS NO FIRST-RUN VALUE: the defaults
// file's (device_config.h's THE FIRST-RUN VALUES) seats it before the loop
// runs, and only the loop's thread reads it.
int               g_frame_beat         = 3;
constexpr int64_t kAppFrameToleranceNs = 4'000'000LL;

// THE WORKING PANEL'S PERIOD, ns (architect 2026-12-10, the gate built
// panel-agnostic; the rule at g_frame_beat): THE SHORTEST REFRESH PERIOD A
// VSYNC CALLBACK HAS CARRIED SINCE THE APP LAST CAME TO THE FRONT, WITHIN
// THE ESTIMATE'S NOISE (the callback's P, presentation_stamp_ns's terms),
// and 0, NONE, from the launch until one has. A CARRIED PERIOD IS TAKEN IN
// THREE CASES: (1) none is known (the launch); (2) THE RELEARN stands
// (g_working_panel_relearn below, raised at a return to the front): it is
// taken whatever it is and the relearn cleared; (3) it is shorter than the
// one known by more than a sixteenth of it (kWorkingPeriodBandDivisor
// below). Every other carried period is not taken. WHY THE BAND: the
// carried period is the system's running estimate of the panel's period
// and moves by microseconds from callback to callback (measured 2026-12-10
// on the tablet: 11.067 to 11.074 ms at 90 Hz, 16.58 to 16.61 at 60, the
// mode's ideal 11.111 / 16.667 right after a return), while two modes of a
// panel stand a quarter or more apart (120 / 90 / 60 / 30); a sixteenth
// separates the two, so the working period is one number for as long as the
// panel keeps its mode and the trace prints a first period, a real change of
// mode and each relearn's period, the same value included (below). What the
// band costs the gate is THE TOLERANCE's, above: it bounds the kept period
// against the shortest estimate carried after it, not against the panel's
// own period, and gives the margins measured.
// ITS ONE WRITER is the vsync callback (AndroidCallbacks::vsync_arrived),
// where a callback hands a period over, before that callback's own gate
// compare; the frame callback's road carries none and writes nothing. SO
// THE LEARNED UNIT CHANGES ONLY INSIDE A CALLBACK, BEFORE THAT CALLBACK'S OWN
// COMPARE, and a due vsync's gate and its frame's stamp (present, after the
// same drain) read one unit; the vote's fallback, in force only before a
// period is carried, follows the stored rate (BEFORE ANY CALLBACK HAS
// CARRIED A PERIOD, at g_frame_beat), and no stamp reads it. THE RETURN TO THE FRONT RELEARNS, IT DOES NOT
// FORGET: the resume edge (on_app_cmd's APP_CMD_RESUME) leaves the period
// standing and raises the relearn, so the first callback after the return
// that carries a period reads the panel anew (a Motion smoothness changed in
// the system's settings while the app was away), and until it does the
// unit, the moving sections' throttle and the settings row keep the panel
// last learned. WHY THE SHORTEST AND NOT
// THE NEWEST: the panel idles at 30 Hz at rest under both of the system's
// settings and climbs back over the first frames (THE PANEL IDLES AT REST,
// above); a unit that followed the idle period would hold the first frames
// after every rest to N idle periods (66.7 ms at `2`), where with the
// shortest every idle vsync is due. So on this tablet under Adaptive the
// beat is counted in the 90 Hz panel's own period once one such callback
// has been seen, and in the vote's period, the same number within the
// estimate's noise, before. A
// RETURN WHOSE FIRST CALLBACK COMES ON THE IDLE PANEL takes the idle period
// until the panel climbs and a callback carries a period past the band.
// WHAT IT DOES
// NOT FOLLOW: a panel the system slows while the app stays in front (a
// power-saving cap from the shade) keeps the faster unit until the next
// return to the front; the frames then land on that panel's next vsync after
// the beat, as on any slower panel (THE TOLERANCE's slower panel). Nor does
// the relearn follow a return after the system's Motion smoothness was
// lowered whose first carrying callback still carries the faster panel's
// period: the relearn is spent on it (taken whatever it is, then cleared)
// and the faster unit stands until the next return, a later callback taking
// only a shorter period (read at the source 2026-12-10; not seen on the
// tablet, where every return driven read the new mode's period on its first
// carrying callback). Every
// period taken is one stderr line (`working panel period <ns> ns`), a
// relearn that finds the same panel included: the trace of the relearn.
// The loop thread's alone, as g_frame_beat is.
int64_t g_working_panel_period_ns = 0;
// THE RELEARN (the rule above): raised by the resume edge, cleared by the
// callback that takes the next carried period. The loop thread's alone.
bool g_working_panel_relearn = false;
// THE BAND'S DIVISOR: a sixteenth (the rule and its arithmetic above and at
// THE TOLERANCE).
constexpr int64_t kWorkingPeriodBandDivisor = 16;

// THE BEAT'S UNIT, B (the rule at g_frame_beat): the working panel's period
// where one is known, else the vote's (vote_period_ns, the panel's top
// rate's period as stored now; the fallback's rule at g_frame_beat). Every
// reader of the unit reads it here, at every use; the loop's tick alone
// keeps a length made from it, re-derived wherever the unit may move
// (tick_length_ms, retune_playback_timer).
int64_t beat_unit_ns() {
    return g_working_panel_period_ns > 0 ? g_working_panel_period_ns
                                         : vote_period_ns();
}

// THE FRAME TIMELINE'S ENTRY POINTS, RESOLVED BY NAME (architect 2026-11-16,
// the beats' presentation times; the stamp's rule at presentation_stamp_ns
// below). The vsync callback of API 33 (AChoreographer_postVsyncCallback)
// hands, beside the frame time the gate has always read, THE FRAME
// TIMELINES — for each refresh a frame begun now could show at, the time it
// is expected on the glass. The build's floor is API 30 and the five
// functions are API 33's, so none is named as a symbol here: each is looked
// up in the process by its name (dlsym, resolve_frame_timeline, once, at
// init) and called through this table's own pointer types; the NDK's opaque
// data type and callback typedef are declared at every level. ALL FIVE OR
// NONE: with any one absent the table stays empty, init says so in one
// line, the loop keeps the frame callback (AChoreographer_
// postFrameCallback64) and NO FRAME IS STAMPED — the gate works by the
// frame time alone, as it does without the stamps.
struct FrameTimelineApi {
    void    (*post)(AChoreographer*, AChoreographer_vsyncCallback,
                    void*) = nullptr;
    int64_t (*frame_time)(const AChoreographerFrameCallbackData*) = nullptr;
    size_t  (*timelines)(const AChoreographerFrameCallbackData*) = nullptr;
    size_t  (*preferred)(const AChoreographerFrameCallbackData*) = nullptr;
    int64_t (*expected)(const AChoreographerFrameCallbackData*,
                        size_t) = nullptr;
    bool whole() const {
        return post && frame_time && timelines && preferred && expected;
    }
};
FrameTimelineApi g_frame_timeline;

// The lookup: the five names, each cast to its table type; a table not
// whole is emptied, so `whole()` is the one question every reader asks.
bool resolve_frame_timeline() {
    FrameTimelineApi api;
    api.post = reinterpret_cast<decltype(api.post)>(
        dlsym(RTLD_DEFAULT, "AChoreographer_postVsyncCallback"));
    api.frame_time = reinterpret_cast<decltype(api.frame_time)>(
        dlsym(RTLD_DEFAULT,
              "AChoreographerFrameCallbackData_getFrameTimeNanos"));
    api.timelines = reinterpret_cast<decltype(api.timelines)>(
        dlsym(RTLD_DEFAULT,
              "AChoreographerFrameCallbackData_getFrameTimelinesLength"));
    api.preferred = reinterpret_cast<decltype(api.preferred)>(
        dlsym(RTLD_DEFAULT,
              "AChoreographerFrameCallbackData_"
              "getPreferredFrameTimelineIndex"));
    api.expected = reinterpret_cast<decltype(api.expected)>(
        dlsym(RTLD_DEFAULT,
              "AChoreographerFrameCallbackData_"
              "getFrameTimelineExpectedPresentationTimeNanos"));
    g_frame_timeline = api.whole() ? api : FrameTimelineApi{};
    return g_frame_timeline.whole();
}

// The clock of every time in the gate and the stamp: CLOCK_MONOTONIC, in
// nanoseconds (the frame time's and the frame timeline's base, and the
// "system monotonic up-time clock" a presentation time for a display is
// given in, EGL_ANDROID_presentation_time).
int64_t monotonic_now_ns() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<int64_t>(ts.tv_sec) * 1'000'000'000LL +
           static_cast<int64_t>(ts.tv_nsec);
}

// THE PRESENTATION TIME OF A FRAME THE GATE INVITED (architect 2026-11-16,
// the beats; eglPresentationTimeANDROID's argument, GuiPlatform::present its
// one caller): EVERY INVITED FRAME IS TOLD WHEN TO SHOW, SO ITS STEP ON THE
// GLASS IS THE BEAT. WHY: without a time a frame shows at the first refresh
// after it is finished, so of two frames invited one beat apart, one that
// finishes inside a refresh would show a period early and a costly one on
// time — uneven steps on the glass; stamped, each step is exactly the beat
// (g_frame_beat).
// THE TERMS, each of the vsync callback that made the frame due (never
// another's — the reader's rule, present), every one a whole number of
// CLOCK_MONOTONIC nanoseconds:
//   E  the PREFERRED frame timeline's expected presentation time: when a
//      frame begun at that vsync and finished inside the system's deadline
//      shows, the system's own time.
//   P  the real refresh period, the spacing of two neighboring timelines'
//      expected presentation times, BOTH OF THE SAME CALLBACK. A callback
//      whose data holds one timeline carries no period of its own, and none
//      is assumed for it: the beat's unit B (beat_unit_ns) is the panel's
//      period only while the panel runs at the working rate, and a stamp
//      built on it elsewhere names a wrong refresh (the idle 30 Hz panel
//      under the 90 Hz unit at `3`: k = 3 by B, so
//      E + 2 · 11.11 − 5.56 = E + 16.67 ms, which holds the frame to
//      E + 33.33, a whole period late) — so that callback carries NO
//      TIMELINE (AndroidCallbacks::
//      vsync_timeline) and its frame is stamped now, like any frame without
//      one.
//   k  the whole number of real periods until the next frame may begin,
//      ceil((g_frame_beat · B − kAppFrameToleranceNs) / P) and at least 1:
//      the gate's own threshold (AndroidCallbacks::vsync_arrived) counted in
//      the panel's real periods. ON THE WORKING PANEL ITSELF (P = B within
//      the band; THE TOLERANCE's inequality N · (B − P) ≤ 4 ms is this k's
//      too) k IS THE BEAT: on the 90 Hz panel at `4` (40.44 / 11.11 rounds
//      up to 4) the frame shows at E + 3 · P, the stamp E + 5 · P / 2; at
//      `3` (29.33 / 11.11 rounds up to 3)
//      the frame shows at E + 2 · P, the stamp E + 3 · P / 2; at `2` (18.22 /
//      11.11 rounds up to 2) at E + P, the stamp E + P / 2; at `1` at E, the
//      stamp E − P / 2; on the 60 Hz panel the same k's. ON THE IDLE 30 Hz
//      PANEL it is counted in idle periods: k = 1 (at E) at `1`, `2` and `3`
//      under the 90 Hz unit and at `1` and `2` under the 60 Hz unit; k = 2
//      at `4` under the 90 Hz unit (40.44 / 33.33 rounds up to 2) and at `3`
//      and `4` under the 60 Hz unit (46.0 and 62.67 / 33.33 round up to 2:
//      E + P, the gate taking every second idle vsync there).
//   THE FRAME SHOWS AT E + (k − 1) · P, the last refresh before the next
//      frame's own E (the next frame begins k periods on, so its E is
//      E + k · P) — consecutive frames show k · P apart, whatever each cost
//      inside its budget, WHILE THE PANEL KEEPS ITS PERIOD BETWEEN THE TWO
//      INVITATIONS: that is the beat on the working panel (P = B within the
//      band), and k real periods on a panel slower than the unit (the idle
//      example above: `3` under the 60 Hz unit on the idle 30 Hz panel, k = 2,
//      66.67 ms against the beat's 50). Across a change of the carried
//      period (the idle panel's climb, a relearn after a return) the earlier
//      frame keeps the slot it was stamped for on its own callback's
//      timeline, and the step between the two may differ from the beat by a
//      refresh.
//   THE STAMP IS THAT TIME LESS P / 2: SurfaceFlinger shows a stamped
//      buffer at its first refresh whose expected time is strictly after
//      the stamp (it holds the buffer while the stamp is at or after the
//      refresh's expected present, transactionReadyTimelineCheck); half a
//      period under the wanted refresh, no drift between P and the
//      display's own model can push the stamp past it, and no earlier
//      refresh is strictly after it.
// A STAMP ALREADY PAST HOLDS NOTHING (a frame that overran, a callback
// served late): the buffer shows at the first refresh after it is queued,
// as an unstamped one does.
// WHICH FRAMES TAKE IT: every invited frame whose callback carried a
// timeline; every other frame is stamped now (present's rule).
// WHAT THE RULE RESTS ON: with v the vsync's frame time and A = E − v, a
// stamped frame cannot be latched before about E + (k − 1) · P less
// SurfaceFlinger's own lead, while the gate invites the next frame at
// v + k · P; so one finished frame waits in the queue while the next is
// drawn whenever A less that lead exceeds a period — the steady state the
// system's own timeline describes (a frame begun at v and shown at E),
// costing nothing while three buffers leave one free for the frame being
// drawn.
int64_t presentation_stamp_ns(int64_t expected_ns, int64_t period_ns) {
    const int64_t threshold =
        g_frame_beat * beat_unit_ns() - kAppFrameToleranceNs;
    const int64_t k =
        std::max<int64_t>(1, (threshold + period_ns - 1) / period_ns);
    return expected_ns + (k - 1) * period_ns - period_ns / 2;
}

// THE DISPLAY KEEP-ALIVE'S CLOCK (architect 2026-11-13): the
// steady clock in ms, present()'s stamp and display_keep_alive_due's now —
// the platform's two readings compare only with each other (the period,
// GuiPlatform::display_keep_alive_ms; the facts and the ruling at
// kDisplayKeepAliveFastStopMs, playback_lifecycle.h).
int64_t platform_monotonic_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

// THE VSYNC CALLBACK'S SINK (2026-10-14; the gate's rule at pump's tail).
// The callback is posted with no data pointer and reaches its platform
// through this pointer, which init() sets and shutdown() clears, because a
// posted frame callback CANNOT BE WITHDRAWN: one still pending when the GUI
// is torn down fires inside android_main's tail (pump_glue_until polls the
// same looper after gui_main has destroyed the GuiPlatform), and a `this`
// carried in the post would then be a dangling pointer. Cleared, the late
// callback finds nothing and returns. No lock: the callback runs on this
// thread, inside ALooper_pollOnce, as every reader and writer here does.
GuiPlatform* g_vsync_sink = nullptr;

} // namespace

// THE JNI ENTRY OF THE PANEL'S TOP RATE (name-based resolution, no
// JNI_OnLoad; the contract's nativePanelTopRate, android_bridge_glue.cpp's
// head; the rule at g_panel_top_rate_hz): MainActivity's `static native void
// nativePanelTopRate(float hz)`, called on the UI thread from onCreate,
// before nativeCreate creates the loop's thread, and again at every
// onResume, before that resume's nativeActivityResumed: the rate's one
// writer, a relaxed store. A rate not finite or not over 0 is no rate a
// display states: a hard fail, a FATAL line and abort.
extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativePanelTopRate(JNIEnv* /*env*/,
                                                       jclass /*clazz*/,
                                                       jfloat hz) {
    if (!std::isfinite(hz) || !(hz > 0.0f)) {
        __android_log_print(ANDROID_LOG_FATAL, kLogTag,
                            "nativePanelTopRate: the panel's top rate %f is "
                            "not a rate", static_cast<double>(hz));
        abort();
    }
    g_panel_top_rate_hz.store(hz, std::memory_order_relaxed);
}

// THE BEAT'S LENGTH for an asker off the vsync gate (the declaration's).
int64_t GuiPlatform::frame_beat_ns() { return g_frame_beat * beat_unit_ns(); }

// THE PANEL'S REFRESH PERIOD, THE BEAT'S UNIT (the declaration's).
int64_t GuiPlatform::panel_period_ns() { return beat_unit_ns(); }

// THE WORKING PANEL'S PERIOD OR NONE (the declaration's).
std::optional<int64_t> GuiPlatform::working_panel_period_ns() {
    if (g_working_panel_period_ns > 0) return g_working_panel_period_ns;
    return std::nullopt;
}

// THE BEAT'S ONE SEAT (the declaration's; the rule at g_frame_beat): the
// device config's `frame_beat`, the reader's own word, so a 1, 2, 3 or 4.
void GuiPlatform::set_frame_beat(int refreshes) { g_frame_beat = refreshes; }

// ---------------------------------------------------------------------------
// The glue's C callback table
// ---------------------------------------------------------------------------

struct AndroidCallbacks {
    static void app_cmd(android_app* app, int32_t cmd) {
        auto* self = static_cast<GuiPlatform*>(app->userData);
        if (self) self->on_app_cmd(cmd);
    }
    static int32_t input_event(android_app* app, AInputEvent* event) {
        auto* self = static_cast<GuiPlatform*>(app->userData);
        return self ? self->on_input_event(event) : 0;
    }
    // THE MEDIA COMMAND'S ONE ROAD IN, on the UI THREAD (the JNI entry below
    // is its only caller). ITS WHOLE BODY IS: lock, push, wake, unlock — the
    // write inside the critical section, which is what makes the descriptor
    // safe (the sink's comment above). IT TOUCHES NOTHING ELSE — not the
    // core, not the hook, not the damage list, none of which is synchronized
    // — exactly as the AAudio error callback confines itself to three atomics
    // and a log line (playback_aaudio.cpp). The 8-byte write is the wake;
    // EAGAIN on a saturated counter is ignored, the counter being nonzero is
    // still one wake, and the drain reads it back to zero.
    static void media_command(GuiMediaCommand cmd) {
        std::lock_guard<std::mutex> lock(g_media_mutex);
        if (!g_media_sink) return;   // before init() or after shutdown()
        g_media_sink->media_queue_.push_back(cmd);
        const int fd = g_media_sink->media_command_fd_;
        if (fd < 0) return;
        const uint64_t one = 1;
        (void)write(fd, &one, sizeof(one));
    }
    // THE VSYNC CALLBACK, ONE BODY AND TWO ENTRIES (posted at pump's tail,
    // where the gate's rule is). It runs on the loop thread inside
    // drain_looper's ALooper_pollOnce, and what it leaves for the pass's
    // tail is two bits: the post is spent (vsync_pending_) and a frame is
    // due (vsync_due_), after the period's hand-over below — the paint
    // itself waits for the tail, so the frame carries
    // every event the same drain delivers. THE BEAT (the device's
    // `frame_beat`; the rule at g_frame_beat): A CALLBACK THAT CARRIES A
    // PERIOD HANDS IT OVER FIRST (g_working_panel_period_ns, its one writer:
    // taken where none is known, where the relearn stands, or where it is
    // shorter than the one known past the estimate's noise band, the rule
    // there; one stderr line; the tick follows it, retune_playback_timer),
    // so this callback's own compare reads the unit with it; then
    // the frame is due only when this frame time is ONE BEAT — g_frame_beat
    // periods of the working panel (beat_unit_ns) — less the tolerance past
    // the last painted vsync's (none yet: due at once); a due vsync's frame
    // time is kept for the tail to record if it paints, AND ITS
    // TIMELINE WITH IT (architect 2026-11-16, the presentation times): E
    // and P of this one callback and whether it carried them, for the
    // present of the frame this vsync invites and no other
    // (presentation_stamp_ns; the reader's rule at present). No sink
    // (after shutdown, g_vsync_sink's rule): nothing.
    static void vsync_arrived(int64_t frame_time_ns, bool timeline,
                              int64_t expected_ns, int64_t period_ns) {
        GuiPlatform* self = g_vsync_sink;
        if (!self) return;
        self->vsync_pending_ = false;
        if (timeline &&
            (g_working_panel_period_ns == 0 || g_working_panel_relearn ||
             period_ns < g_working_panel_period_ns -
                             g_working_panel_period_ns /
                                 kWorkingPeriodBandDivisor)) {
            g_working_panel_period_ns = period_ns;
            g_working_panel_relearn   = false;
            std::fprintf(stderr,
                         "warptempo_gui: working panel period %lld ns\n",
                         static_cast<long long>(period_ns));
            // The unit moved: the tick follows it (retune_playback_timer).
            self->retune_playback_timer();
        }
        if (self->last_painted_vsync_ns_ == 0 ||
            frame_time_ns - self->last_painted_vsync_ns_ >=
                g_frame_beat * beat_unit_ns() - kAppFrameToleranceNs) {
            self->vsync_due_             = true;
            self->due_vsync_frame_ns_    = frame_time_ns;
            self->due_vsync_timeline_    = timeline;
            self->due_vsync_expected_ns_ = expected_ns;
            self->due_vsync_period_ns_   = period_ns;
        }
    }
    // THE FRAME CALLBACK'S ENTRY (AChoreographer_postFrameCallback64's): the
    // frame time alone, no timeline — the road where the frame timeline's
    // entry points are absent (FrameTimelineApi).
    static void vsync(int64_t frame_time_ns, void* /*data*/) {
        vsync_arrived(frame_time_ns, /*timeline=*/false, 0, 0);
    }
    // THE VSYNC CALLBACK'S ENTRY (AChoreographer_postVsyncCallback's, API
    // 33, through the table): the frame time, the gate's number as on the
    // other road, and beside it E, the preferred timeline's expected
    // presentation time, and P, its spacing from a neighboring timeline of
    // THIS callback — the one after it where the data holds one, else the
    // one before. P IS KNOWN FROM TWO TIMELINES OR NOT AT ALL
    // (presentation_stamp_ns's P): data with one timeline, or a spacing
    // that is not positive, carries NO TIMELINE — the gate takes its frame
    // time as on the other road and its frame is stamped now — and so does
    // data with no timeline at the preferred index.
    // The data does not outlive the callback, so everything is read here.
    static void vsync_timeline(const AChoreographerFrameCallbackData* data,
                               void* /*user*/) {
        const FrameTimelineApi& api = g_frame_timeline;
        const int64_t frame_time_ns = api.frame_time(data);
        const size_t  count         = api.timelines(data);
        const size_t  at            = api.preferred(data);
        if (at >= count) {
            vsync_arrived(frame_time_ns, /*timeline=*/false, 0, 0);
            return;
        }
        const int64_t expected_ns = api.expected(data, at);
        int64_t period_ns = 0;
        if (at + 1 < count)
            period_ns = api.expected(data, at + 1) - expected_ns;
        else if (at > 0)
            period_ns = expected_ns - api.expected(data, at - 1);
        if (period_ns <= 0) {
            vsync_arrived(frame_time_ns, /*timeline=*/false, 0, 0);
            return;
        }
        vsync_arrived(frame_time_ns, /*timeline=*/true, expected_ns,
                      period_ns);
    }
};

// THE JNI ENTRY (name-based resolution, no JNI_OnLoad): MainActivity's
// `private static native void nativeMediaCommand(int kind, long positionMs)`,
// registered for lookup by the class's `System.loadLibrary("warptempo_gui")`
// initialiser (the one load of the library, every native of the activity
// bridge's contract bound the same way, android_bridge_glue.cpp). `kind` is the shared table's integer (gui_media.h and the MEDIA_*
// constants in MainActivity.java, one table by number); an integer outside
// the table is DROPPED here rather than cast (the second drop rule). The
// third drop rule is the loop's: a command with no hook installed reaches
// nothing (pump); one sent between two projects waits in the queue, which
// nothing drains in that gap, and the next set's hook drops it under its
// open's hold (main.cpp).
extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeMediaCommand(JNIEnv* /*env*/,
                                                        jclass /*clazz*/,
                                                        jint kind,
                                                        jlong position_ms) {
    if (kind < 0 || kind >= kGuiMediaCommandKindCount) return;
    GuiMediaCommand cmd;
    cmd.kind        = static_cast<GuiMediaCommand::Kind>(kind);
    cmd.position_ms = static_cast<int64_t>(position_ms);
    AndroidCallbacks::media_command(cmd);
}

// THE FILE OFFER'S ONE SLOT (file_drop.h's post_file_offer owns the rule:
// the process's, never dropped, a newer offer replacing an older one not yet
// taken up). File-scope, so it stands before the first project's session and
// between any two; no wake is written: the tick, a periodic timer of the
// loop's that runs at every moment (tick_length_ms), asks it
// (GuiInputHandler::tick_file_drop).
namespace {
std::mutex                  g_file_offer_mutex;
std::optional<GuiFileOffer> g_file_offer;
} // namespace

// The older offer's descriptor closed where it has one: a descriptor-less
// offer (fd -1, a file that would not open) replaces or is replaced like any
// other, and no -1 is ever handed to close.
void post_file_offer(GuiFileOffer offer) {
    std::lock_guard<std::mutex> lock(g_file_offer_mutex);
    if (g_file_offer && g_file_offer->fd >= 0) close(g_file_offer->fd);
    g_file_offer = std::move(offer);
}

std::optional<GuiFileOffer> peek_file_offer() {
    std::lock_guard<std::mutex> lock(g_file_offer_mutex);
    return g_file_offer;
}

std::optional<GuiFileOffer> take_file_offer() {
    std::lock_guard<std::mutex> lock(g_file_offer_mutex);
    std::optional<GuiFileOffer> taken = g_file_offer;
    g_file_offer.reset();
    return taken;
}

// THE JNI ENTRY (name-based resolution, no JNI_OnLoad; the contract's
// nativeFileOffer, android_bridge_glue.cpp's head): MainActivity's
// `private static native void nativeFileOffer(int kind, int fd, byte[]
// name)`, A PLATFORM
// ERRAND AND NO CHROME COMMAND (the media command's class: no GuiUiCommand
// kind, no ordered queue, no session). `kind` is the shared table's integer
// (file_drop.h's GuiFileOfferKind and MainActivity's FILE_KIND_*, one table
// by number) and `fd` a descriptor the activity opened by the content
// resolver and detached, this side's from here — OR NONE, ANY NEGATIVE fd,
// WHERE THE FILE WOULD NOT OPEN (architect 2026-12-08, "4, agree"): that
// offer is posted too, as -1, and its take-up tells it on screen
// (GuiInputHandler::tick_file_drop). `name` IS THE OFFERED FILE'S OWN NAME
// (architect 2026-12-09; GuiFileOffer::name), UTF-8 BYTES OR NULL (bytes,
// never a jstring: the contract's rule for text), copied as they are, null
// posting the empty name: THIS ENTRY JUDGES NOTHING OF
// IT (dropped_source_file_name, file_drop.h, is the name's one rule). A kind
// outside the table is no offer:
// its descriptor, where it has one, is closed here and nothing is kept.
// Called on the UI thread; it takes the slot's lock and nothing else, so it
// may run before the loop's thread exists (a cold launch by the intent) or
// after it ends.
extern "C" JNIEXPORT void JNICALL
Java_com_warptempo_gui_MainActivity_nativeFileOffer(JNIEnv* env,
                                                     jclass /*clazz*/,
                                                     jint kind, jint fd,
                                                     jbyteArray name) {
    if (kind < 0 || kind >= kGuiFileOfferKindCount) {
        if (fd >= 0) close(fd);
        return;
    }
    GuiFileOffer offer;
    offer.kind = static_cast<GuiFileOfferKind>(kind);
    offer.fd   = fd >= 0 ? static_cast<int>(fd) : -1;
    if (name != nullptr) {
        const jsize n = env->GetArrayLength(name);
        if (n > 0) {
            offer.name.resize(static_cast<size_t>(n));
            env->GetByteArrayRegion(
                name, 0, n, reinterpret_cast<jbyte*>(offer.name.data()));
        }
    }
    post_file_offer(std::move(offer));
}

// ---------------------------------------------------------------------------
// Construction / destruction
// ---------------------------------------------------------------------------

GuiPlatform::GuiPlatform() {}

GuiPlatform::~GuiPlatform() {
    shutdown();
}

// ---------------------------------------------------------------------------
// init()
// ---------------------------------------------------------------------------

// THE ONE ASSET READ WHOLE (2026-11-09; the defaults file's single read
// below is its one caller): `path` opened through the
// activity's AAssetManager and read to its length. THE ERROR ARM'S
// PRODUCERS: an asset that will not open or not read whole (IO on the
// installed APK, or a build that packed no such file).
static std::expected<std::string, std::string>
read_asset_whole(AAssetManager* mgr, const std::string& path) {
    AAsset* asset = AAssetManager_open(mgr, path.c_str(),
                                       AASSET_MODE_STREAMING);
    if (!asset) {
        return std::unexpected("could not open the APK asset '" + path + "'");
    }
    const off_t len = AAsset_getLength(asset);
    std::string bytes(len > 0 ? static_cast<size_t>(len) : 0, '\0');
    size_t got = 0;
    while (got < bytes.size()) {
        const int n = AAsset_read(asset, bytes.data() + got,
                                  bytes.size() - got);
        if (n <= 0) break;
        got += static_cast<size_t>(n);
    }
    AAsset_close(asset);
    if (got != bytes.size()) {
        return std::unexpected("could not read the APK asset '" + path +
                               "' whole");
    }
    return bytes;
}

// THE SHIPPED DEFAULTS FILE, READ AND JUDGED (2026-11-09; the body of
// GuiPlatform::device_config_defaults below, its one caller, kept apart as
// the read over a manager in hand): the APK's root asset
// `device_config_defaults` read whole through `mgr` and parsed by the
// config's own reader. Its account is the template's, below.
static std::expected<DeviceConfig, std::string>
shipped_device_config_defaults(AAssetManager* mgr) {
    static constexpr const char* kAsset = "device_config_defaults";
    auto text = read_asset_whole(mgr, kAsset);
    if (!text) return std::unexpected(std::move(text.error()));
    auto cfg = parse_device_config_text(*text);
    if (!cfg) {
        return std::unexpected(std::string("invalid shipped defaults in the "
                                           "APK asset '") +
                               kAsset + "': " + cfg.error());
    }
    return *cfg;
}

// The tablet's device-config template (contract at the declaration). THE
// SHIPPED DEFAULTS FILE (architect 2026-11-08; device_config.h's
// THE FIRST-RUN VALUES): the repository's assets/device_config_defaults,
// packed by build_apk.sh's assets step as the APK's root asset
// `device_config_defaults`, read whole and PARSED BY THE CONFIG'S OWN READER
// (parse_device_config_text), so every value — the 200 % scale the tablet
// runs at, the literal projects_path (the external files dir's `projects/`,
// the tablet's projects clone's, where adb pushes with no permission
// granted), last_project — is the tablet's own config as
// last snapshotted, and none is spelled in code. THE ERROR ARM'S PRODUCERS:
// an asset that will not open or read whole, and a file the reader refuses,
// both build defects, the file being the program's own (no manager is
// breach-only: the bridge hands the activity and its manager in at
// nativeCreate, before android_main runs); gui_main answers each exactly as it
// answers a bad config — one line and no window.
// A STATIC THAT READS THE BACKEND'S GLOBAL: this accessor is asked before any
// GuiPlatform exists (gui_main resolves the config ahead of init()), and the
// glue's android_app* reaches it only through g_android_app, parked by
// android_main before gui_main runs — the same road init() takes to adopt the
// window.
std::expected<DeviceConfig, std::string> GuiPlatform::device_config_defaults() {
    AAssetManager* mgr = (g_android_app && g_android_app->activity)
                             ? g_android_app->activity->assetManager
                             : nullptr;
    if (!mgr) return std::unexpected(std::string("no AAssetManager"));
    return shipped_device_config_defaults(mgr);
}

// THE DISPLAY KEEP-ALIVE'S PERIOD, ms (architect 2026-12-11; the period's
// contract at GuiPlatform::display_keep_alive_ms, the keep-alive's facts and
// ruling at kDisplayKeepAliveFastStopMs, playback_lifecycle.h): FOUR FIFTHS
// OF THE BUILD'S IDLE TIMER, the time after which a keep-alive frame is
// ASKED (display_keep_alive_due), a fifth of the timer left for the tick
// that asks it and the beat that presents it, on any panel whose build
// states its timer.
// THE TIMER IS READ FROM THE SYSTEM PROPERTY
// `ro.surface_flinger.set_idle_timer_ms`, THE BUILD'S STATED DEFAULT, NOT
// NECESSARILY THE TIMER IN FORCE: SurfaceFlinger's lookup takes a
// per-display override and then a global override ahead of this read-only
// property, and the property is in Android's platform sysprop schema
// (SurfaceFlingerProperties.sysprop) while outside the public app SDK (the
// outside review's reading of AOSP android-15.0.0_r1 and android-16.0.0_r1,
// 2026-12-11; the order of authority's level 3 / 4: the platform as the
// build carries it, not a documented app contract). Read on this tablet as
// 250 (2026-12-11, readable under the app's identity through `run-as`), it
// agrees with the two measurements on this tablet recorded at
// kDisplayKeepAliveFastStopMs (250 ms 2026-11-13, about 245 ms
// 2026-12-01): 250 gives 200. A WHOLE NUMBER ABOVE 0 gives
// `timer * 4 / 5` in whole ms, never under 1; THE PROPERTY ABSENT, EMPTY,
// NOT A WHOLE NUMBER, OR 0 (a build that states no timer) keeps 200, the
// measured fallback: four fifths of the 250 ms measured on this tablet's
// panel. Read once, at init, and held for the process; its one launch line
// names the period and where it came from.
static int64_t read_display_keep_alive_ms() {
    constexpr int64_t kMeasuredFallbackMs = 200;
    char value[PROP_VALUE_MAX] = {};
    const int len =
        __system_property_get("ro.surface_flinger.set_idle_timer_ms", value);
    int64_t timer_ms = 0;
    if (len > 0) {
        const auto [end, ec] = std::from_chars(value, value + len, timer_ms);
        if (ec != std::errc{} || end != value + len) timer_ms = 0;
    }
    if (timer_ms <= 0) {
        std::fprintf(stderr,
                     "warptempo_gui: keep-alive %lld ms (no idle timer "
                     "stated)\n",
                     static_cast<long long>(kMeasuredFallbackMs));
        return kMeasuredFallbackMs;
    }
    const int64_t period_ms = std::max<int64_t>(1, timer_ms * 4 / 5);
    std::fprintf(stderr,
                 "warptempo_gui: keep-alive %lld ms (the build's idle timer "
                 "%lld ms)\n",
                 static_cast<long long>(period_ms),
                 static_cast<long long>(timer_ms));
    return period_ms;
}

bool GuiPlatform::init(int width, int height) {
    app_ = g_android_app;
    if (!app_) {
        std::fprintf(stderr,
                     "warptempo_gui: no android_app; android_main did not run\n");
        return false;
    }
    app_->userData     = this;
    app_->onAppCmd     = AndroidCallbacks::app_cmd;
    app_->onInputEvent = AndroidCallbacks::input_event;
    // THE ACTIVATION'S FIRST READING (set_activation_changed_hook's head):
    // the launch's RESUME was posted before the first surface and consumed
    // by android_main's wait for the window, ahead of the hook above, so the
    // state the bridge kept for it is read here (android_bridge_glue.cpp's
    // process_cmd). No edge fires: the launch's own resume ends nothing
    // (GuiPlaybackLifecycle::note_window_activation). A RESUME or PAUSE
    // still in the pipe arrives through the hook as an edge.
    window_activated_ = app_->activityState == APP_CMD_RESUME;

    // The panel's own size is the truth; the caller's advisory pair is the
    // cold answer until a window is adopted below.
    width_  = width;
    height_ = height;

    timerfd_ = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    if (timerfd_ < 0) {
        std::fprintf(stderr, "warptempo_gui: timerfd_create failed: %s\n",
                     std::strerror(errno));
        return false;
    }
    if (!arm_playback_timer()) return false;
    watch_fd(timerfd_, kIdentTimer);
    // THE DISPLAY KEEP-ALIVE'S PERIOD, read once for the process, its
    // launch line written (read_display_keep_alive_ms).
    display_keep_alive_ms_ = read_display_keep_alive_ms();

    // THE LOOP'S SECOND WAKE SOURCE, THE VSYNC CALLBACK (2026-10-14; the
    // gate's rule at pump's tail). AChoreographer_getInstance answers THIS
    // THREAD's instance and needs this thread's ALooper: the glue's thread
    // made it (ALooper_prepare, app_->looper) before android_main ran, and
    // this thread — the glue's, which runs the whole loop — is the one every
    // callback must land on, so the instance is taken here, once per process
    // (the platform is), and kept. No instance is a thread without a looper,
    // which the glue cannot hand us: the same refusal as the timer's. The
    // sink is parked beside it (g_vsync_sink's rule).
    choreographer_ = AChoreographer_getInstance();
    if (!choreographer_) {
        std::fprintf(stderr,
                     "warptempo_gui: AChoreographer_getInstance answered "
                     "null on the loop thread\n");
        return false;
    }
    g_vsync_sink = this;
    // THE FRAME TIMELINE (architect 2026-11-16, the presentation times;
    // FrameTimelineApi): API 33's vsync callback, looked up by name. Absent,
    // one line: the frame callback stays the loop's and no frame is stamped.
    if (!resolve_frame_timeline())
        std::fprintf(stderr,
                     "warptempo_gui: no frame timeline "
                     "(AChoreographer_postVsyncCallback and its data's "
                     "getters); the frame callback, frames are not "
                     "stamped\n");

    // (The screen stays lit — a kiosk instrument on a stand — by one window
    // flag, FLAG_KEEP_SCREEN_ON, which MainActivity sets on its own window:
    // the activity bridge has no NativeActivity for
    // ANativeActivity_setWindowFlags to reach, architect 2026-11-29.)

    // ADOPT THE WINDOW THAT IS ALREADY THERE. android_main pumps the glue
    // until APP_CMD_INIT_WINDOW has landed, so this is the ordinary path and
    // the on_app_cmd arm is the one that runs after a TERM/INIT cycle. The
    // resize CALLBACK is owed rather than made (initial_resize_owed_).
    if (app_->window)
        adopt_window(/*fire_resize=*/false, /*resize_callback=*/false);

    // THE CAR'S BRIDGE, BOTH DIRECTIONS, ONCE PER PROCESS (the members'
    // comment, platform_android.h). DOWN: the eventfd the JNI entry wakes the
    // loop with, watched under its own ident for the process's life, and the
    // sink pointer parked under the one mutex — from here on a button press
    // on the UI thread reaches this object. A failed eventfd is logged and
    // leaves the car's buttons dead (the sink stays null); nothing else
    // depends on it.
    media_command_fd_ = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (media_command_fd_ < 0) {
        std::fprintf(stderr,
                     "warptempo_gui: eventfd for media commands failed: %s; "
                     "the head unit's buttons will reach nothing\n",
                     std::strerror(errno));
    } else {
        watch_fd(media_command_fd_, kIdentMedia);
        std::lock_guard<std::mutex> lock(g_media_mutex);
        g_media_sink = this;
    }

    // UP: this thread — the glue's, which runs the whole GUI loop and is NOT
    // attached to the VM by the glue — is attached ONCE here (an
    // already-attached thread gets the same env back, so the call is safe
    // either way), and MainActivity's instance methods are looked up ONCE
    // through the activity object (`clazz` is the ACTIVITY INSTANCE, a global
    // ref the glue holds for the activity's life, despite its name). The
    // activity's own `env` is the UI thread's and is never used from here. A
    // failed attach or lookup logs and leaves the id null, and every call
    // then drops (a paste reads empty, a publish reaches no chrome) with this
    // line already written.
    //
    // THE SIX IDS ARE ONE LOOKUP BLOCK, off one class object: the car's
    // mediaState, the clipboard's write and read, clipboardSet and
    // clipboardGet (the rule at clipboard_set_text's declaration), the
    // share's shareFile (share_file's declaration), the sound's audioOutput
    // (audio_output's declaration), and the
    // snapshot's publish (publish_ui). Each is independent — a missing
    // clipboardGet leaves the head unit's display working and vice versa —
    // so each has its own arm and its own line.
    if (app_->activity && app_->activity->vm) {
        JNIEnv* env = nullptr;
        if (app_->activity->vm->AttachCurrentThread(&env, nullptr) == JNI_OK &&
            env) {
            jni_env_      = env;
            jni_attached_ = true;
            jclass cls = env->GetObjectClass(app_->activity->clazz);
            media_state_method_ = env->GetMethodID(
                cls, "mediaState",
                "(ZZLjava/lang/String;Ljava/lang/String;Ljava/lang/String;JJ)V");
            if (!media_state_method_) {
                if (env->ExceptionCheck()) {
                    env->ExceptionDescribe();
                    env->ExceptionClear();
                }
                std::fprintf(stderr,
                             "warptempo_gui: MainActivity.mediaState not "
                             "found; the head unit's display will show "
                             "nothing\n");
            }
            clipboard_set_method_ =
                env->GetMethodID(cls, "clipboardSet", "([B)V");
            if (!clipboard_set_method_) {
                if (env->ExceptionCheck()) {
                    env->ExceptionDescribe();
                    env->ExceptionClear();
                }
                std::fprintf(stderr,
                             "warptempo_gui: MainActivity.clipboardSet not "
                             "found; a copy will reach no clipboard\n");
            }
            clipboard_get_method_ =
                env->GetMethodID(cls, "clipboardGet", "()[B");
            if (!clipboard_get_method_) {
                if (env->ExceptionCheck()) {
                    env->ExceptionDescribe();
                    env->ExceptionClear();
                }
                std::fprintf(stderr,
                             "warptempo_gui: MainActivity.clipboardGet not "
                             "found; a paste will find nothing\n");
            }
            // THE SHARE (share_file, architect 2026-12-08).
            share_file_method_ =
                env->GetMethodID(cls, "shareFile", "([B)Z");
            if (!share_file_method_) {
                if (env->ExceptionCheck()) {
                    env->ExceptionDescribe();
                    env->ExceptionClear();
                }
                std::fprintf(stderr,
                             "warptempo_gui: MainActivity.shareFile not "
                             "found; a share will fail\n");
            }
            // THE STREAM'S OUTPUT (audio_output, architect 2026-12-29).
            audio_output_method_ =
                env->GetMethodID(cls, "audioOutput", "(I)[B");
            if (!audio_output_method_) {
                if (env->ExceptionCheck()) {
                    env->ExceptionDescribe();
                    env->ExceptionClear();
                }
                std::fprintf(stderr,
                             "warptempo_gui: MainActivity.audioOutput not "
                             "found; no output will be trimmed\n");
            }
            // THE SNAPSHOT'S PUBLISH (publish_ui, architect 2026-11-29).
            publish_method_ = env->GetMethodID(cls, "publish", "(I[B)V");
            if (!publish_method_) {
                if (env->ExceptionCheck()) {
                    env->ExceptionDescribe();
                    env->ExceptionClear();
                }
                std::fprintf(stderr,
                             "warptempo_gui: MainActivity.publish not found; "
                             "the chrome will show nothing of the snapshot\n");
            }
            env->DeleteLocalRef(cls);
        } else {
            std::fprintf(stderr,
                         "warptempo_gui: AttachCurrentThread failed; the "
                         "head unit's display will show nothing and "
                         "pastes read this process's own copies only\n");
        }
    }

    return true;
}

// ---------------------------------------------------------------------------
// The window
// ---------------------------------------------------------------------------

// THE VOTE'S ONE SEAT (the declaration's; the rule at adopt_window's PIN
// THE PANEL TO ITS TOP RATE).
void GuiPlatform::vote_panel_rate() {
    const float   rate_hz = panel_top_rate_hz();
    const int32_t rate_rc = ANativeWindow_setFrameRate(
        window_, rate_hz, ANATIVEWINDOW_FRAME_RATE_COMPATIBILITY_FIXED_SOURCE);
    std::fprintf(stderr,
                 "warptempo_gui: ANativeWindow_setFrameRate(%d, "
                 "FIXED_SOURCE) -> %d\n",
                 static_cast<int>(std::lround(rate_hz)),
                 static_cast<int>(rate_rc));
    voted_rate_hz_ = rate_hz;
}

void GuiPlatform::adopt_window(bool fire_resize, bool resize_callback) {
    window_ = app_->window;
    if (!window_) return;

    // THE WINDOW ADOPTS THROUGH EGL (2026-10-13, the GL canvas): EGL owns
    // the buffers' format and their dataspace — the window surface's config
    // sets RGBA_8888, and the surface asks no colorspace, EGL's default
    // (ensure_gl_surface). THE WINDOW IS AN ORDINARY sRGB LAYER (architect
    // 2026-11-29; this file's head): the buffers hold the authored sRGB
    // bytes, which the panel receives as it receives any app's. A
    // re-adoption of the same window keeps its surface unless a resize
    // callback asked for the adoption (THE FRAME AFTER A RESIZE, below).
    const bool surface_kept = (egl_surface_ && egl_window_ == window_);
    ensure_gl_surface();

    // PIN THE PANEL TO ITS TOP RATE (architect 2026-11-16, the pin; architect
    // 2026-12-10, the number the panel's top rate read from the platform,
    // "Number 1, agree to build it"; g_panel_top_rate_hz, the number's owner,
    // on this tablet 90 Hz under Adaptive and 60 under Standard, the rates
    // and the measurements below this tablet's). THE TOP RATE FOLLOWS THE
    // SYSTEM'S MOTION SMOOTHNESS (the rule at g_panel_top_rate_hz), so the
    // vote is made at every adoption AND RE-MADE AT A RETURN TO THE FRONT
    // WHERE THE RATE CHANGED (on_app_cmd's APP_CMD_RESUME); both call
    // vote_panel_rate, the call's and its log line's one seat. THE
    // VOTE HOLDS THE PANEL; THE GATE COUNTS ITS REFRESHES: every frame is
    // followed by one beat of the device's refreshes of the panel as it
    // runs (g_frame_beat, the rule and its measurements; the unit the
    // working panel's period the vsync callbacks carry,
    // g_working_panel_period_ns) — the beat is no panel mode, the gate makes
    // it on whatever panel stands. THE SYSTEM'S RANGE IS THE TABLET'S
    // SETTING, Motion smoothness, and the vote is honored only inside it
    // (THE SYSTEM'S MOTION SMOOTHNESS CHOOSES THE PANEL, THE KEY THE
    // REFRESHES PER FRAME, architect 2026-12-10). UNDER ADAPTIVE (range 30 to
    // 90) THE VOTE IS WHAT HOLDS THE PANEL AT 90, touch or no touch: the Tab
    // S10 FE's panel is variable-refresh and the system otherwise picks a
    // rate from what it sees the app doing, which for a program that paints
    // only on damage reads as "hardly ever" — without the vote the panel sits
    // at 60 and a touch lifts it to 90, two rates. UNDER STANDARD
    // (`refresh_rate_mode 0`) the range tops at 60 and the panel runs at 60
    // whatever this vote, and the vote itself is 60 there, the top rate the
    // platform shows under that setting (measured 2026-12-10: the launch
    // logs `ANativeWindow_setFrameRate(60, FIXED_SOURCE) -> 0`), and the
    // beat is counted in that panel's refreshes
    // (the runbook, docs/INSTALL.md). The scanner and the waveform under a
    // drag are the surfaces that show the rate.
    // UNDER A TOUCH THE VOTE DOES NOT DECIDE:
    // the system's touch boost lifts the panel to the top of the system's
    // range, which under Adaptive is the voted rate itself. MEASURED on
    // the tablet (the planner, 2026-11-14, with a vote of 60): under Adaptive
    // an injected one-finger pan ran at 90 Hz whatever the vote, the
    // window's touch-boost opt-out included; under Standard the same pans
    // ran at 60.
    //
    // FIXED_SOURCE is the honest compatibility: this is not a video player with
    // frames arriving at a fixed cadence that the panel should divide into — it
    // is a program that would like this rate — but FIXED_SOURCE is the value
    // that asks the display to run AT the number rather than at some multiple
    // it finds convenient, which is what the pin is for.
    //
    // THE RESULT IS LOGGED AND NOTHING ELSE: it is a REQUEST, the system is
    // free to refuse it (a battery saver, a thermal cap, another window), and
    // a refusal costs frames rather than correctness — so there is no error arm
    // and no fallback, exactly as the buffers-geometry refusal above has none.
    // API 30 is minSdk, and this symbol landed in 30, so no availability guard
    // is owed.
    //
    // THE RATE IS ASKED AS THE PLATFORM STATED IT, its own float unchanged (a
    // 59.94 or a 90.0003 passes as it is); THE LOG LINE PRINTS IT ROUNDED TO
    // THE NEAREST WHOLE Hz, on this tablet `ANativeWindow_setFrameRate(90,
    // FIXED_SOURCE) -> 0` under Adaptive, the trace of each rate voted.
    vote_panel_rate();

    // THE SURFACE IS THE WINDOW (the rule is at width_, platform_android.h):
    // CanvasView's surface is the GUI's whole geometry, so the GUI is told
    // the surface's own size and nothing is measured or subtracted.
    const int surf_w = ANativeWindow_getWidth(window_);
    const int surf_h = ANativeWindow_getHeight(window_);
    if (surf_w <= 0 || surf_h <= 0) {
        std::fprintf(stderr,
                     "warptempo_gui: ANativeWindow reported %dx%d; "
                     "painting suspended\n", surf_w, surf_h);
        window_ = nullptr;
        return;
    }

    // THE GEOMETRY EDGE, which is not the same thing as an adoption: the
    // bridge posts INIT_WINDOW for a new surface and WINDOW_RESIZED for
    // every later surfaceChanged of the same one (android_bridge_glue.cpp's
    // nativeSurfaceChanged) for a landscape-ONLY activity — either
    // landscape is admitted, never portrait — whose layout never relays the
    // canvas and whose 180° flip keeps the size, so most adoptions move
    // nothing. A WAKE MOVES NOTHING (seen on the tablet 2026-12-08: a sleep
    // and a wake brought no adoption with a move): the page is laid over the
    // whole window and no inset reaches the canvas (architect 2026-12-08,
    // MainActivity's class comment), so the bars' coming and going is no
    // resize of it. A MOVE IS THE WINDOW'S OWN, a resize of the window
    // itself, and the rule below stands for any. Only a real move owes the
    // resize callback (which force-ends every pointer gesture and rebuilds
    // the layout) and the line; the surface's re-making below is owed by
    // the resize callback itself.
    const bool moved = (surf_w != width_ || surf_h != height_ ||
                        !has_initial_configure_);

    // THE FRAME AFTER A RESIZE IS PAINTED, WHOLE, INTO A BUFFER OF THE
    // ADOPTED SIZE (architect 2026-12-05; the callback's own word
    // 2026-12-06): A KEPT SURFACE IS RE-MADE AT EVERY ADOPTION A RESIZE
    // CALLBACK ASKED FOR (`resize_callback`, the WINDOW_RESIZED arm's),
    // WHETHER OR NOT THE SIZE SAMPLED ABOVE MOVED, as the platform's own GL
    // view does (AOSP android-15.0.0_r1, read): GLSurfaceView.surfaceChanged
    // calls GLThread.onWindowResize, which sets mSizeChanged with no
    // comparison of sizes, and GLThread.guardedRun at mSizeChanged sets
    // createEglSurface ("Destroy and recreate the EGL surface";
    // EglHelper.createSurface destroys the old one first). The size read
    // above and an unsized dequeue read the same number, the buffer queue's
    // default size, which the view's resize sets (ANativeWindow_getWidth is
    // BufferQueueProducer::query's NATIVE_WINDOW_WIDTH,
    // mCore->mDefaultWidth; Surface::dequeueBuffer asks width 0, and
    // BufferQueueProducer::dequeueBuffer takes the default and reallocates
    // a slot whose buffer differs), so every buffer dequeued after the
    // resize has its size. The one that may not is the buffer the driver
    // dequeued BEFORE it: the frame painted at the new size fills only its
    // foot rows (GL's origin is the bottom left), and the compositor scales
    // the whole buffer into the view — at a shrink a black band under the
    // top row over a squeezed picture, standing until the next frame, which
    // an idle canvas never asks. THE SAMPLE IS NO TEST OF IT: the callback
    // posts no size (the glue's THE SAME SURFACE, CHANGED), and the adoption
    // reads the size as it stands when the loop takes the command, so where
    // the loop is inside a frame while a grow and a shrink both arrive, both
    // adoptions read the final size and see no move, while a buffer
    // dequeued in the grown interval can still take the next frame. eglDestroySurface lets that buffer go:
    // libEGL disconnects the window (egl_surface_t::disconnect,
    // native_window_api_disconnect; Surface::disconnect frees every buffer),
    // and the new surface's first dequeue is at the size as it stands. A
    // surface made by this adoption (a new window: init()'s, and
    // INIT_WINDOW's after the TERM that destroyed the last) has dequeued
    // nothing. THE RE-MADE SURFACE'S FIRST FRAME IS WHOLE AND ASKED: the
    // full damage this adoption declares at its tail, for which the loop
    // pass's tail posts the vsync callback, an idle canvas included
    // (invalidate_surface_rect's note), the frame uploading that damage, the
    // whole backbuffer, and drawing the whole list (GuiGlCanvas::
    // present_frame); the context, its programs and its texture are kept.
    // THE COST of a re-making, read and not measured: eglDestroySurface,
    // eglCreateWindowSurface, a make current, the fixed state and the swap
    // interval (ensure_gl_surface), and the queue's buffers reallocated at
    // the new surface's first dequeues; one re-making a resize, accepted.
    // THE EDGE LEFT STANDING (architect 2026-12-06: "In that first frame, I'm
    // not able to use the app anyways ... My inclination is to let things
    // settle"): the adoption samples the surface's size once, so where the
    // surface grows and shrinks back within a few ms, a frame painted at the
    // grown size can meet a buffer dequeued after the shrink — one frame at
    // the wrong size — which the shrink's own adoption replaces within a
    // beat (it re-makes the surface, below, and declares full damage, at the
    // tail).
    // Reading the size back from the driver at the present is what
    // GuiPlatform::present avoids on purpose (its note on the viewport).
    if (resize_callback && surface_kept) {
        destroy_gl_surface();
        ensure_gl_surface();
    }

    width_    = surf_w;
    height_   = surf_h;
    ensure_backbuffer(width_, height_);
    has_initial_configure_ = true;

    if (moved) {
        if (fire_resize) {
            if (on_resize_) on_resize_(width_, height_);
        } else {
            initial_resize_owed_ = true;
        }
        std::fprintf(stderr,
                     "warptempo_gui: window %dx%d, tick %d ms\n",
                     width_, height_, playback_tick_ms_);
    }
    // FULL DAMAGE ON EVERY ADOPTION, moved or not: the window hands back
    // buffers whose content is a lost frame's, so the first post after any
    // adoption has to carry the whole picture.
    invalidate_surface_rect(0, 0, width_, height_);
}

/*
 * THE OWED FIRST on_resize_, delivered by whoever gets there first. init()
 * adopts a window before main.cpp has wired a single hook, so the geometry is
 * taken then and the CALLBACK is owed (initial_resize_owed_). Every path that
 * can paint calls this before it paints — pump()'s head, and paint_one_frame,
 * which is the funnel drain_events() goes through too — so the
 * first buffer this process posts can never carry the layout computed from
 * AppState's cold default size.
 */
void GuiPlatform::deliver_owed_resize() {
    if (!initial_resize_owed_) return;
    initial_resize_owed_ = false;
    if (on_resize_) on_resize_(width_, height_);
}

void GuiPlatform::ensure_backbuffer(int w, int h) {
    if (!(back_ && back_w_ == w && back_h_ == h)) {
        destroy_backbuffer();
        back_ = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
        if (cairo_surface_status(back_) != CAIRO_STATUS_SUCCESS) {
            std::fprintf(stderr,
                         "warptempo_gui: backbuffer %dx%d could not be created\n",
                         w, h);
            cairo_surface_destroy(back_);
            back_ = nullptr;
            return;
        }
        back_w_ = w;
        back_h_ = h;
    }
    // The texture follows the backbuffer (GuiGlCanvas::ensure_texture's
    // rule), asked with the context current on a surface.
    if (egl_surface_ && back_) gl_canvas_.ensure_texture(back_w_, back_h_);
}

// THE PROCESS'S EGL OBJECTS (the members' comment, platform_android.h): made
// once, at the first adoption. The config is RGBA 8/8/8/8 EXACTLY, no depth,
// no stencil, window-renderable under ES 3 — taken from eglChooseConfig's
// list by an exact compare of the four sizes, because the list is sorted
// with the deepest color first and a 10-bit config would sort ahead of the
// one asked for.
void GuiPlatform::ensure_gl_context() {
    if (egl_display_) return;
    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (dpy == EGL_NO_DISPLAY) gl_fatal("eglGetDisplay failed", eglGetError());
    if (!eglInitialize(dpy, nullptr, nullptr))
        gl_fatal("eglInitialize failed", eglGetError());
    if (!eglBindAPI(EGL_OPENGL_ES_API))
        gl_fatal("eglBindAPI(EGL_OPENGL_ES_API) failed", eglGetError());
    const EGLint want[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_SURFACE_TYPE,    EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 0, EGL_STENCIL_SIZE, 0,
        EGL_NONE,
    };
    // THE WHOLE LIST, its length asked first (architect 2026-12-11): a
    // driver listing more matching configs than a fixed array holds, deeper
    // ones first, could leave the 8/8/8/8 one past its end.
    EGLint n = 0;
    if (!eglChooseConfig(dpy, want, nullptr, 0, &n))
        gl_fatal("eglChooseConfig failed", eglGetError());
    std::vector<EGLConfig> configs(static_cast<std::size_t>(n));
    if (n > 0 && !eglChooseConfig(dpy, want, configs.data(), n, &n))
        gl_fatal("eglChooseConfig failed", eglGetError());
    EGLConfig chosen = nullptr;
    for (EGLint i = 0; i < n && !chosen; ++i) {
        EGLint r = 0, g = 0, b = 0, a = 0;
        eglGetConfigAttrib(dpy, configs[i], EGL_RED_SIZE,   &r);
        eglGetConfigAttrib(dpy, configs[i], EGL_GREEN_SIZE, &g);
        eglGetConfigAttrib(dpy, configs[i], EGL_BLUE_SIZE,  &b);
        eglGetConfigAttrib(dpy, configs[i], EGL_ALPHA_SIZE, &a);
        if (r == 8 && g == 8 && b == 8 && a == 8) chosen = configs[i];
    }
    if (!chosen) gl_fatal("no RGBA 8/8/8/8 ES 3 window config", n);
    const EGLint ctx_attribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext ctx = eglCreateContext(dpy, chosen, EGL_NO_CONTEXT, ctx_attribs);
    if (ctx == EGL_NO_CONTEXT) gl_fatal("eglCreateContext failed", eglGetError());
    egl_display_ = dpy;
    egl_config_  = chosen;
    egl_context_ = ctx;
    // THE GL CANVAS'S LOG SEAM (GuiGlCanvasHost, gl_canvas.h), named with
    // the process's context, before the first surface builds its programs.
    gl_canvas_.set_host(GuiGlCanvasHost{&gl_canvas_fatal});
}

// THE WINDOW'S SURFACE, made at an adoption of a window this object has no
// surface for (the first, and each after a loss), re-made at an adoption a
// resize callback asked for (adopt_window's THE FRAME AFTER A RESIZE), and
// bound current with the process's context. THE SURFACE ASKS NO COLORSPACE
// (architect 2026-11-29; the file head): it is EGL's default window surface,
// an ordinary app's, and the bytes written go out as they are, never
// encoded. A failure of the
// surface or of the make current is fatal (gl_fatal). The programs are
// built at the first make current and the context's fixed state (no
// dither, no depth or scissor test, the blend
// off at rest and enabled for the canvas list's draw alone) is
// set at each — both GuiGlCanvas's (gl_canvas.cpp) — and the swap interval 1
// per surface.
void GuiPlatform::ensure_gl_surface() {
    ensure_gl_context();
    EGLDisplay dpy = egl_display_;
    if (egl_surface_ && egl_window_ == window_) return;
    destroy_gl_surface();
    EGLSurface surf = eglCreateWindowSurface(dpy, egl_config_, window_, nullptr);
    if (surf == EGL_NO_SURFACE)
        gl_fatal("eglCreateWindowSurface failed", eglGetError());
    if (!eglMakeCurrent(dpy, surf, surf, static_cast<EGLContext>(egl_context_)))
        gl_fatal("eglMakeCurrent failed", eglGetError());
    egl_surface_ = surf;
    egl_window_  = window_;
    gl_canvas_.bind_fixed_state();
    eglSwapInterval(dpy, 1);
    gl_canvas_.ensure_programs();
    // THE DRIVER NAMED ONCE, permanently (the frame-rate line's shape): the
    // EGL vendor and version, the GL renderer and version, at the first
    // surface.
    if (!gl_identity_logged_) {
        gl_identity_logged_ = true;
        std::fprintf(stderr,
                     "warptempo_gui: EGL %s %s; GL %s, %s\n",
                     eglQueryString(dpy, EGL_VENDOR),
                     eglQueryString(dpy, EGL_VERSION),
                     reinterpret_cast<const char*>(glGetString(GL_RENDERER)),
                     reinterpret_cast<const char*>(glGetString(GL_VERSION)));
        // THE EGL CAPABILITY LINE, PERMANENT (architect 2026-11-16), beside
        // the identity: what the present
        // stands on and nothing it does not — the presentation-time
        // extension (the one extension present calls) and the chosen
        // config's samples and red / alpha depths (the byte-space blend's
        // framebuffer, ensure_gl_context). Every frame is drawn whole and
        // swapped plain (present's head), so no buffer-age, partial-update
        // or swap-with-damage extension is asked of the display.
        const char* ext = eglQueryString(dpy, EGL_EXTENSIONS);
        const auto has = [ext](std::string_view name) {
            if (!ext) return false;
            std::string_view list(ext);
            while (!list.empty()) {
                const std::size_t sp = list.find(' ');
                const std::string_view tok = list.substr(0, sp);
                if (tok == name) return true;
                if (sp == std::string_view::npos) break;
                list.remove_prefix(sp + 1);
            }
            return false;
        };
        const bool ptime = has("EGL_ANDROID_presentation_time");
        EGLint samples = -1, red = -1, alpha = -1;
        eglGetConfigAttrib(dpy, static_cast<EGLConfig>(egl_config_),
                           EGL_SAMPLES, &samples);
        eglGetConfigAttrib(dpy, static_cast<EGLConfig>(egl_config_),
                           EGL_RED_SIZE, &red);
        eglGetConfigAttrib(dpy, static_cast<EGLConfig>(egl_config_),
                           EGL_ALPHA_SIZE, &alpha);
        std::fprintf(stderr,
                     "warptempo_gui: EGL capabilities: "
                     "EGL_ANDROID_presentation_time %s; config samples %d, "
                     "red %d, alpha %d\n",
                     ptime ? "present" : "absent",
                     static_cast<int>(samples), static_cast<int>(red),
                     static_cast<int>(alpha));
        // THE PRESENTATION TIME'S EGL (architect 2026-11-16, the beats;
        // the rule at presentation_stamp_ns, the call at present): the
        // extension of the line above, its entry point resolved here, once
        // for the process's display. Absent or unresolved, one line and no
        // frame is stamped.
        if (ptime)
            egl_presentation_time_ = reinterpret_cast<void*>(
                eglGetProcAddress("eglPresentationTimeANDROID"));
        if (!egl_presentation_time_)
            std::fprintf(stderr,
                         "warptempo_gui: no eglPresentationTimeANDROID; "
                         "frames are not stamped\n");
    }
}

// THE WINDOW'S LOSS (APP_CMD_TERM_WINDOW), a new window's adoption and an
// adoption a resize callback asked for (adopt_window's THE FRAME AFTER A
// RESIZE): the surface goes, the context and everything in it — the
// programs, the textures (GuiGlCanvas's, gl_canvas.h) — stay. The context is
// released from the surface first, because EGL destroys a CURRENT surface
// only once it stops being current, and the glue releases the window when the
// command returns: the surface must let go of it now. The next adoption, or
// at a resize the same one, makes the context current on its new surface.
void GuiPlatform::destroy_gl_surface() {
    if (!egl_surface_) return;
    EGLDisplay dpy = egl_display_;
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroySurface(dpy, static_cast<EGLSurface>(egl_surface_));
    egl_surface_ = nullptr;
    egl_window_  = nullptr;
}

// THE PROCESS'S EXIT (shutdown): the surface, then the context — the
// programs and the textures with it, their names then forgotten
// (GuiGlCanvas::forget) — and the display.
void GuiPlatform::destroy_gl() {
    destroy_gl_surface();
    if (egl_display_) {
        EGLDisplay dpy = egl_display_;
        if (egl_context_)
            eglDestroyContext(dpy, static_cast<EGLContext>(egl_context_));
        eglTerminate(dpy);
    }
    egl_display_  = nullptr;
    egl_config_   = nullptr;
    egl_context_  = nullptr;
    gl_canvas_.forget();
}

// THE GL CANVAS'S FRAME, named (the declaration; read at present).
void GuiPlatform::set_canvas_frame(GuiCanvasDrawList* frame) {
    canvas_frame_ = frame;
}

void GuiPlatform::destroy_backbuffer() {
    if (back_) cairo_surface_destroy(back_);
    back_   = nullptr;
    back_w_ = 0;
    back_h_ = 0;
}

// The surface's: the GUI's whole geometry.
int GuiPlatform::width()  const { return width_; }
int GuiPlatform::height() const { return height_; }
// The surface's width is the display's (the contract at the header).
int GuiPlatform::display_width_px() const { return width_; }

// ---------------------------------------------------------------------------
// Lifetime
// ---------------------------------------------------------------------------

void GuiPlatform::shutdown() {
    // Unhook first so the glue's own teardown cannot reach a dismantled
    // object, then drop everything this class owns. Idempotent: the
    // destructor calls it after gui_main's explicit call.
    if (app_ && app_->userData == this) {
        app_->onAppCmd     = nullptr;
        app_->onInputEvent = nullptr;
        app_->userData     = nullptr;
    }
    // THE CAR'S BRIDGE COMES DOWN FIRST: the sink is cleared under the one
    // mutex, so a button press on the UI thread from here on finds nothing
    // (the first drop rule), and only then is the eventfd unwatched and
    // closed and whatever was still queued discarded. THE CLOSE IS SAFE
    // OUTSIDE THE LOCK BECAUSE THE WAKE IS INSIDE IT: a producer reads the
    // descriptor and writes it with the sink still proved live, so once this
    // critical section has ended no producer can reach the fd at all, and the
    // close cannot land under one (the whole rule is at g_media_sink). The
    // glue thread detaches from the VM if init() attached it — a thread that
    // exits attached is a VM abort — and the pair goes null so a push after
    // this drops.
    {
        std::lock_guard<std::mutex> lock(g_media_mutex);
        if (g_media_sink == this) g_media_sink = nullptr;
        media_queue_.clear();
    }
    if (media_command_fd_ >= 0) {
        unwatch_fd(media_command_fd_);
        close(media_command_fd_);
        media_command_fd_ = -1;
    }
    media_fired_ = false;
    if (jni_attached_ && app_ && app_->activity && app_->activity->vm) {
        app_->activity->vm->DetachCurrentThread();
    }
    jni_attached_          = false;
    jni_env_               = nullptr;
    media_state_method_    = nullptr;
    clipboard_set_method_  = nullptr;
    clipboard_get_method_  = nullptr;
    share_file_method_     = nullptr;
    audio_output_method_   = nullptr;
    publish_method_        = nullptr;
    if (timerfd_ >= 0) {
        unwatch_fd(timerfd_);
        close(timerfd_);
        timerfd_ = -1;
    }
    // THE VSYNC SINK COMES DOWN: a callback still pending cannot be
    // withdrawn and finds nothing when it fires (g_vsync_sink's rule).
    if (g_vsync_sink == this) g_vsync_sink = nullptr;
    choreographer_ = nullptr;
    vsync_pending_ = false;
    vsync_due_     = false;
    due_vsync_frame_ns_    = 0;
    due_vsync_timeline_    = false;
    due_vsync_expected_ns_ = 0;
    due_vsync_period_ns_   = 0;
    painting_due_vsync_    = false;
    last_painted_vsync_ns_ = 0;
    unwatch_fd(worker_completion_fd_);
    unwatch_fd(waveform_worker_completion_fd_);
    unwatch_fd(history_worker_completion_fd_);
    unwatch_fd(history_prefetch_completion_fd_);
    worker_completion_fd_           = -1;
    waveform_worker_completion_fd_  = -1;
    history_worker_completion_fd_   = -1;
    history_prefetch_completion_fd_ = -1;
    destroy_gl();
    destroy_backbuffer();
    window_ = nullptr;
    app_    = nullptr;
}

void GuiPlatform::request_run_stop() {
    // The reopen's stop (platform.h): pump()'s loop ends, the activity and
    // the window stay exactly as they are, and the next run() carries on
    // with them. Deliberately NOT finish_activity_once — that is an exit.
    run_stop_requested_ = true;
    // A run stop is a reopen: the open's hold and its one frame's debt
    // (platform.h's head). A release still owed is the old set's and dies
    // here: the new set's hold is its own to release.
    presentation_held_ = true;
    held_frame_owed_   = true;
    release_owed_      = false;
}

void GuiPlatform::redeliver_geometry() {
    // The reopened set's owed geometry, fired directly: the window is the
    // same window, so no INIT_WINDOW will come to fire it. The first run's
    // owed fire (initial_resize_owed_) is consumed here too when both stand,
    // so a set never receives its cold size twice.
    if (!window_ || width_ <= 0 || height_ <= 0) return;
    initial_resize_owed_ = false;
    if (on_resize_) on_resize_(width_, height_);
}

void GuiPlatform::request_exit() {
    should_exit_ = true;
    // ALSO ASK THE ACTIVITY TO GO. run() returning is only half of a quit
    // here: without the ask the process would sit with a live activity nobody
    // tears down. The platform's finish makes the system tear the activity
    // down, which is
    // what the user asked for when they pressed Quit, and the teardown it
    // makes the framework deliver — onPause through onDestroy — is what
    // android_main's tail then services before it returns (the ordering rule
    // is stated there). Through the one asker (finish_activity_once above),
    // which that tail shares.
    finish_activity_once(app_);
}

// ---------------------------------------------------------------------------
// Damage and painting
// ---------------------------------------------------------------------------

void GuiPlatform::invalidate_region(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;

    // Never called from inside the paint loop (the hazard and the supported
    // pre-paint route are stated at that loop, paint_one_frame).

    invalidate_surface_rect(x, y, w, h);
}

void GuiPlatform::invalidate_surface_rect(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;
    // Each surviving rect costs one on_redraw call downstream, so the damage
    // signal is coalesced by containment (append_coalesced_rect).
    // THERE IS NO PER-BUFFER LIST HERE: the backbuffer is persistent, so the
    // one accumulator is the whole story and a rect never has to be replayed
    // for a second buffer that missed it.
    const DamageRect nr{x, y, w, h};
    append_coalesced_rect(damage_, nr);

    // Nothing is scheduled HERE: a declaration lands inside a loop pass (an
    // event, the tick, a worker, the car, the pre-paint),
    // and that pass's tail posts the vsync callback the damage waits for
    // (the gate's rule, pump's tail) — one post site, one callback in
    // flight. A
    // declaration ahead of a pass's drain (the owed resize at pump's head, a
    // reopen's set-up between two runs) is posted for at that pass's tail,
    // the drain's block bounded by the tick.
}

/*
 * Paint every damaged rect into the persistent backbuffer, then present: the
 * GL canvas uploads the damage list rect by rect and swaps the whole frame
 * (present).
 */
bool GuiPlatform::paint_one_frame(bool held_frame) {
    // BEFORE ANY PIXEL: the owed first resize, so the layout the frame is
    // painted from is the panel's and not the cold default. It runs ahead of
    // the guards below because the hook it fires declares its own damage.
    deliver_owed_resize();

    if (!has_initial_configure_ || !window_ || !back_) return false;
    // THE OPEN'S HOLD (platform.h's head): no paint and no post — the damage
    // waits for the release — but for the hold's one frame
    // (present_held_frame), which paints here, and THE RELEASE'S FRAME
    // (release_owed_, release_presentation), which paints here under the
    // hold and ends it at its post (the tail).
    if (presentation_held_ && !held_frame && !release_owed_) return false;
    if (damage_.empty()) return false;

    // Pre-paint hook: gives the application a chance to update model state
    // (e.g. re-read the playback predictor) and declare additional damage
    // based on the freshly-updated state. It runs BEFORE the damage list is
    // read precisely so it may add to it; invalidate_region needs no
    // suppression here, since it schedules nothing (the post is pump's
    // tail's).
    if (on_pre_paint_) on_pre_paint_();

    // THE PAINT LOOP MUST NOT DECLARE DAMAGE. It range-fors over damage_ — the
    // same vector invalidate_region appends to — so an invalidate_region call
    // from inside on_redraw would push_back into the vector being iterated and
    // invalidate the loop. No paint pass does: painting is pure pixel
    // production, and anything that needs to declare damage around a frame
    // does it BEFORE this loop through the pre-paint hook above, or from
    // ordinary event/tick code after the frame.
    // Each rect is handed to the GUI on a context clipped to it, the
    // surface being the GUI's whole geometry.
    cairo_t* cr = cairo_create(back_);
    for (const DamageRect& d : damage_) {
        cairo_save(cr);
        cairo_rectangle(cr, d.x, d.y, d.w, d.h);
        cairo_clip(cr);
        if (on_redraw_) on_redraw_(cr, d.x, d.y, d.w, d.h);
        cairo_restore(cr);
    }
    cairo_destroy(cr);
    cairo_surface_flush(back_);

    // THE DAMAGE LIVES UNTIL THE POST SUCCEEDS. The pixels are in the
    // backbuffer either way, but the damage list is the only record of what
    // the WINDOW has not yet been shown: clearing it on a failed present
    // would leave the texture stale with nothing left to re-upload it, and a
    // later, disjoint invalidation would never upload the lost rectangle.
    // Kept, it simply goes out again with the next frame.
    // Under the vsync gate (pump's tail) the kept damage posts the next
    // callback at the same pass's tail, so the retry is the next vsync's
    // frame.
    // THE HOLD ENDS HERE, AT THE RELEASE'S POST (release_presentation): the
    // release's frame is on the glass (the finished picture, or the open's
    // fade's first frame, canvas_scroll.h's THE FADE), so the hold and the
    // owed release clear together and the GUI's open_unseen() gates open.
    // A failed post
    // keeps both, as it keeps the damage, and the next vsync's frame retries.
    // A FRAME WITH NOTHING VISIBLE TO SHOW (present's PresentOutcome::
    // NothingVisible: every damage rect off the surface, the change
    // described; architect 2026-11-16) CONSUMES ITS DAMAGE as
    // a presented frame does — so the gate's tail posts no callback for it
    // and nothing retries — and answers false: nothing reached the window,
    // so the gate records no painted vsync. The hold's frames are never
    // this one: the release, the hold's one frame and every adoption damage
    // the whole surface, which no damage clear but this function's reaches
    // before their frame, and the whole surface always clips to itself.
    const PresentOutcome outcome = present();
    if (outcome == PresentOutcome::Kept) return false;
    damage_.clear();
    if (outcome == PresentOutcome::NothingVisible) return false;
    if (release_owed_) {
        presentation_held_ = false;
        release_owed_      = false;
    }
    return true;
}

GuiPlatform::PresentOutcome GuiPlatform::present() {
    if (!window_ || !back_) return PresentOutcome::Kept;

    // THE GL CANVAS (2026-10-13; the design record is
    // docs/engineering/gpu_canvas_2026_10.md). The damage list itself, the
    // rects paint_one_frame just painted, goes to the GL canvas's frame —
    // the upload walk less the canvas clip, the clear, the list's draw and
    // the texture's (GuiGlCanvas::present_frame, gl_canvas.cpp, where the
    // upload and draw rules are) — and the frame swaps. A frame that would
    // draw nothing (no texture yet, a backbuffer without data;
    // GuiGlCanvas::ready) swaps nothing and keeps the damage.
    //
    // THE SWAP WOULD BLOCK with the queue full (swap interval 1), and the
    // paint's gate keeps the queue from filling: a gated
    // paint runs only at a due vsync callback, at most one per beat — the
    // device's refreshes of the working panel (THE BEAT, g_frame_beat; the gate
    // and its measurement at pump's tail), so the unbuffered
    // pen's ~500 events a second cost drains and never an extra swap. No
    // glFinish, no glFlush beyond the swap's own, no readback.
    //
    // EVERY PRESENTED FRAME IS DRAWN WHOLE AND SWAPPED PLAIN (architect
    // 2026-11-16: "given that we've gone to 45, one of the
    // luxuries that it buys us is not having to worry about this stuff";
    // "the power draw shouldn't be the deciding factor"). present_frame
    // clears and composes the whole surface every frame, and the swap is
    // eglSwapBuffers — his ruling on the swap: the compositor is told the
    // whole frame changed, so any frame that presents shows the whole
    // picture and nothing downstream can skip a region. No damage is handed
    // to EGL. THE DAMAGE STAYS THE FRAME'S INVITATION AND THE CPU'S
    // NARROWING: a frame paints only when damage stands (the gate), cairo's
    // lanes are repainted only under it (paint_one_frame's on_redraw calls)
    // and the texture takes only its rects (present_frame's upload walk);
    // it does not select what the GPU composes: a scissored recompose of a
    // narrow region came out one level off the whole
    // composite of the same inputs on the plate's antialiased edge, cause
    // unknown, and the beat (g_frame_beat) pays for the whole draw.
    // NOTHING PRESENTS AT REST, which is what made the present's own cost
    // matter. MEASURED (2026-11-04, the planner's measurement on the tablet,
    // a free fading line at rest, the panel pinned at 90 Hz and a frame
    // presented every refresh): 90 presents a second, per second of wall
    // time the swap 160 ms, the present 30, cairo 15, the upload 3, the list
    // 1.7, top ~50 % app / ~50 % SurfaceFlinger; with only the changed
    // pixels redrawn, ~46 % / ~53 % — THE PRESENT IS THE COST (the swap
    // ~1.7 ms of the loop thread a frame), the pixels were not.
    //
    // NOTHING VISIBLE CHANGED, NOTHING PRESENTS (architect 2026-11-16): a
    // frame whose every damage rect lies off the surface, and
    // whose change the damage describes (GuiGlCanvas::change_undescribed
    // false), draws nothing, stamps nothing and swaps nothing; it answers
    // NothingVisible, and paint_one_frame consumes its damage as a presented
    // frame's (its tail). The last present's clock does not move. A change
    // the damage does not describe (a moved clip, the grow's program, no
    // walk yet) presents whatever its damage.
    //
    // A FAILED SWAP: a lost context is a rare non-silent fault and is fatal
    // (no recovery code); any other failure is one line and Kept, the
    // damage kept and re-posted (paint_one_frame's tail), the retry a whole
    // frame like every other.
    EGLDisplay dpy  = egl_display_;
    EGLSurface surf = egl_surface_;
    if (!surf) return PresentOutcome::Kept;
    if (!gl_canvas_.ready(back_)) return PresentOutcome::Kept;
    // THE VIEWPORT IS THE BACKBUFFER'S SIZE (back_w_ x back_h_, the size the
    // frame was painted at and the texture follows), never eglQuerySurface's
    // answer, which a driver may latch stale; the two are equal at every
    // adoption (the window's own size).
    const int sw = back_w_;
    const int sh = back_h_;

    // ANY DAMAGE ON THE SURFACE (paint_one_frame's guard: damage_ is never
    // empty here).
    bool visible = false;
    for (const DamageRect& d : damage_) {
        const int x0 = std::max(d.x, 0);
        const int y0 = std::max(d.y, 0);
        const int x1 = std::min(d.x + d.w, sw);
        const int y1 = std::min(d.y + d.h, sh);
        if (x1 > x0 && y1 > y0) {
            visible = true;
            break;
        }
    }
    if (!visible && !gl_canvas_.change_undescribed(canvas_frame_))
        return PresentOutcome::NothingVisible;

    if (!gl_canvas_.present_frame(back_, damage_, canvas_frame_, sw, sh))
        return PresentOutcome::Kept;
    // THE FRAME IS TOLD WHEN TO SHOW (architect 2026-11-16, the beats; the
    // rule and every term at presentation_stamp_ns), where both the frame
    // timeline and the extension stand; with either absent no frame is ever
    // stamped and the surface keeps its own timing. EVERY PRESENT ON THIS
    // ROAD SETS ITS OWN STAMP, because Android keeps a surface's
    // presentation time until it is set again:
    //   * A FRAME THE GATE INVITED — this present is the paint of pump's
    //     tail for the vsync that just came due (painting_due_vsync_, the
    //     tail's bit round its one paint) AND that vsync's callback carried
    //     a timeline (due_vsync_timeline_) — takes the beat's stamp from
    //     THAT callback's E and P. E AND P BELONG TO ONE CALLBACK: they are
    //     written with the due bit and the tail consumes that bit in the
    //     pass that set it, so the pair read here is the inviting vsync's,
    //     and no other present reads them.
    //   * EVERY OTHER FRAME — the open's hold's one frame, painted outside
    //     the gate, or a gated frame whose callback carried no timeline
    //     (none at the preferred index, or one alone: no period of its own)
    //     — is stamped with NOW, "at once": a future stamp the frame before
    //     left on the surface never holds it.
    // A NEW SURFACE NEEDS NOTHING RESET for the same reason: its first
    // frame sets its own stamp before its swap. A refused call leaves the
    // surface's last stamp, by then past, and the frame shows at once.
    // Nothing else of the frame moves: the draw above was made without it.
    if (egl_presentation_time_ && g_frame_timeline.whole()) {
        const bool invited = painting_due_vsync_ && due_vsync_timeline_;
        const int64_t stamp_ns =
            invited ? presentation_stamp_ns(due_vsync_expected_ns_,
                                            due_vsync_period_ns_)
                    : monotonic_now_ns();
        reinterpret_cast<PFNEGLPRESENTATIONTIMEANDROIDPROC>(
            egl_presentation_time_)(dpy, surf,
                                    static_cast<EGLnsecsANDROID>(stamp_ns));
    }
    if (!eglSwapBuffers(dpy, surf)) {
        const EGLint err = eglGetError();
        if (err == EGL_CONTEXT_LOST) gl_fatal("the context was lost", err);
        std::fprintf(stderr, "warptempo_gui: eglSwapBuffers failed (0x%x)\n",
                     static_cast<unsigned>(err));
        return PresentOutcome::Kept;
    }
    // THE LAST PRESENT, the keep-alive's clock (display_keep_alive_due).
    last_present_ms_ = platform_monotonic_ms();
    return PresentOutcome::Presented;
}

// THE DISPLAY KEEP-ALIVE'S QUESTION (the contract at the declaration; the
// facts and the ruling at kDisplayKeepAliveFastStopMs, playback_lifecycle.h).
// THE GATES BEFORE THE CLOCK: a window adopted and THE ACTIVITY RESUMED
// (window_activated_: doze and a task switch pause it, and a window gone
// takes window_) with its first configure
// done, the open's hold not standing (it withholds every paint; its release
// frame presents), and NO DAMAGE WAITING — a frame already owed presents by
// itself, so a play, a pan or the audition rest's every-tick cell damage is
// never doubled. Asked by the GUI's tick at its head (main.cpp) and only
// inside the brief window or while the pointer is at the canvas; the damage
// it owes posts the vsync callback at the pass's tail like any other.
bool GuiPlatform::display_keep_alive_due() const {
    if (!window_ || !window_activated_ || !has_initial_configure_) return false;
    if (presentation_held_ || !damage_.empty()) return false;
    return platform_monotonic_ms() - last_present_ms_ >= display_keep_alive_ms_;
}

// THE OPEN'S HOLD'S ONE FRAME (the rule at platform.h's head): painted and
// posted AT ONCE, OUTSIDE THE VSYNC GATE and touching neither of its bits
// (pump's tail): the load the GUI runs next blocks the loop, so a callback posted now would land only after
// the load, and the frame with it. The swap waits at most for a free buffer,
// as any post does; nothing has been posted under the hold, so the queue
// holds at most the frames the last picture left. Called from the loop's
// tick (inside a pump() pass) at the load's entry, outside any paint walk.
// At a cold launch it is the first post, and the glass leaves the system's
// starting window for it. A window gone at the call (TERM_WINDOW) paints
// nothing (paint_one_frame's own answer) and keeps the damage for the next
// adoption, the debt paid all the same.
void GuiPlatform::present_held_frame() {
    assert(presentation_held_ && held_frame_owed_);
    held_frame_owed_ = false;
    invalidate_surface_rect(0, 0, width_, height_);
    paint_one_frame(/*held_frame=*/true);
}

// THE OPEN'S RELEASE (the rule at platform.h's head). THE ROAD OUT IS THE
// VSYNC GATE: the window is shown whether or not it was ever posted to, so
// nothing is owed a paint outside the gate, and the
// release is called inside a pump() pass (the tick), whose tail posts the
// callback for the damage declared here (pump's tail, the gate's rule). THE
// RELEASE IS OWED, NOT DONE (2026-10-28): it sets release_owed_
// and LEAVES THE HOLD STANDING, so presentation_held() reads true — and
// every open_unseen() gate drops (main.cpp's hook block) — through the vsync
// wait and the frame's paint: a touch frame in that wait and a car command
// drained in this same pass after on_tick_ (pump) act on no picture the
// glass has not shown. The paint's hold gate lets the owed frame through,
// and its post's success clears both bits (paint_one_frame's tail). A
// window lost under the hold (or gone at the owed frame's paint) keeps the
// damage and the owed release for the next adoption, which adds its own
// damage and whose pass's tail posts the callback. Asked again while owed
// (the tick asks every pass the hold stands), it does nothing.
void GuiPlatform::release_presentation() {
    if (!presentation_held_ || release_owed_ || run_stop_requested_) return;
    release_owed_ = true;
    invalidate_surface_rect(0, 0, width_, height_);
}

// ---------------------------------------------------------------------------
// The tick
// ---------------------------------------------------------------------------

// THE TICK'S LENGTH, ms: NO LONGER THAN HALF A REFRESH OF THE WORKING PANEL,
// DERIVED FROM THE BEAT'S UNIT, CAPPED AT 5 (the 5 architect 2026-08-27; the
// derivation architect 2026-12-11, asked how the tick could follow "that
// next tablet ... more adaptive to the tablet's needs": "Yes, build it
// now"): half the unit (beat_unit_ns, the working panel's period where a
// callback has carried one, else the vote's), rounded down to a whole ms,
// never over 5 and never under 1.
//
// WHAT THE TICK IS: the loop's other cadence (the vsync callback is the
// paint's gate, pump's tail, and comes only while damage asks for one); it
// runs whether or not anything paints, POLLS deadlines (the audition's
// rests, the cards' clock, the file offer) and drives the playback scanner.
// WHY HALF A REFRESH: a tick slower than that would visibly step the
// playhead, while one faster is wasted work and never a wrong frame (the
// paint waits for the vsync callback either way) — so the rounding is
// downward, the direction that costs nothing.
// WHY THE CAP: the tick is never raised above the 5 this tablet has run
// since 2026-08-27, so a slower panel leaves it as it was.
//
// THE PANELS (the unit's period, half of it, the tick):
//   60 Hz   16.67 ms   8.33   5 (capped; this tablet under Standard)
//   90 Hz   11.11 ms   5.56   5 (this tablet under Adaptive)
//   120 Hz   8.33 ms   4.17   4
//   144 Hz   6.94 ms   3.47   3
// (the idle 30 Hz panel's 33.3 ms, should a relearn ever carry it, 5,
// capped). So on this tablet the tick is 5 ms in either Motion smoothness;
// the faster arms are unproven on glass, this tablet's panel topping at
// 90 Hz.
//
// WHEN IT IS READ: at init (arm_playback_timer), where the vote's rate is
// already sent (nativePanelTopRate runs from onCreate before nativeCreate
// creates the loop's thread, the rule at g_panel_top_rate_hz), so the
// launch's tick is derived from the vote's period and the rate's tripwire
// cannot trip; and again wherever the unit may move (retune_playback_timer).
int GuiPlatform::tick_length_ms() {
    constexpr int64_t kTickCapMs = 5;
    const int64_t half_ms = beat_unit_ns() / 2 / 1'000'000;
    return static_cast<int>(std::clamp<int64_t>(half_ms, 1, kTickCapMs));
}

// ARM THE TICK at tick_length_ms(), the periodic form, and record the length
// armed in playback_tick_ms_ (its one writer) only once the timer took it.
bool GuiPlatform::arm_playback_timer() {
    const int ms = tick_length_ms();
    if (timerfd_ < 0) return true;

    struct itimerspec its{};
    its.it_value.tv_sec     = ms / 1000;
    its.it_value.tv_nsec    = (ms % 1000) * 1000000L;
    its.it_interval.tv_sec  = its.it_value.tv_sec;
    its.it_interval.tv_nsec = its.it_value.tv_nsec;
    if (timerfd_settime(timerfd_, 0, &its, nullptr) < 0) {
        std::fprintf(stderr, "warptempo_gui: timerfd_settime failed: %s\n",
                     std::strerror(errno));
        return false;
    }
    playback_tick_ms_ = ms;
    return true;
}

// THE TICK FOLLOWS THE UNIT (the rule at tick_length_ms): asked wherever the
// beat's unit may have moved, on the loop thread — the vsync callback that
// took a working period (AndroidCallbacks::vsync_arrived, inside
// drain_looper's poll) and the resume's arm after its vote (on_app_cmd's
// APP_CMD_RESUME, where a new top rate moves the vote's period, the unit
// while no callback has carried one). Where the derived length differs from
// the armed one the timer is re-armed and one stderr line names the new
// length; where it is the same (this tablet: always), nothing. A failed
// re-arm leaves the old tick armed and recorded, its own line written.
void GuiPlatform::retune_playback_timer() {
    if (timerfd_ < 0 || tick_length_ms() == playback_tick_ms_) return;
    if (arm_playback_timer())
        std::fprintf(stderr, "warptempo_gui: tick %d ms\n", playback_tick_ms_);
}

// ---------------------------------------------------------------------------
// The run loop
// ---------------------------------------------------------------------------

void GuiPlatform::watch_fd(int fd, int ident) {
    if (!app_ || !app_->looper || fd < 0) return;
    ALooper_addFd(app_->looper, fd, ident, ALOOPER_EVENT_INPUT, nullptr,
                  nullptr);
}

void GuiPlatform::unwatch_fd(int fd) {
    if (!app_ || !app_->looper || fd < 0) return;
    ALooper_removeFd(app_->looper, fd);
}

/*
 * THE DRAIN. The window-system sources (the glue's cmd pipe and its input
 * queue) are processed ON THE SPOT — their process() bodies are the glue's own,
 * and deferring one would mean holding an unfinished AInputEvent — while the
 * timer, the FOUR worker fds and the car's media eventfd are only RECORDED,
 * because the looper hands events back in readiness order and the order they
 * are acted on in is policy (see pump). Drained to empty at timeout 0 after
 * the first poll, so a busy source can never starve the repaint.
 */
void GuiPlatform::drain_looper(int timeout_ms) {
    if (!app_) return;   // after shutdown there is nothing left to drain

    int timeout = timeout_ms;
    for (;;) {
        int   events = 0;
        void* data   = nullptr;
        const int ident =
            ALooper_pollOnce(timeout, nullptr, &events, &data);
        // WAKE, TIMEOUT, CALLBACK or ERROR: nothing owed. A CALLBACK has
        // already run inside the poll that returns it — the vsync callback's
        // two bits are set (AndroidCallbacks::vsync), the pass's tail reads
        // them — and the looper hands back every ident-carrying fd its poll
        // found before that answer, so the break strands none.
        if (ident < 0) break;
        timeout = 0;            // the rest of the drain never waits

        if (ident == LOOPER_ID_MAIN || ident == LOOPER_ID_INPUT) {
            auto* source = static_cast<android_poll_source*>(data);
            if (source) source->process(app_, source);
        } else if (ident == kIdentTimer) {
            uint64_t expirations = 0;
            (void)read(timerfd_, &expirations, sizeof(expirations));
            timer_fired_ = true;
        } else if (ident == kIdentMedia) {
            // The car's wake: the counter is read back to zero and the drain
            // itself waits for pump()'s fixed order, like the workers'.
            if (media_command_fd_ >= 0) {
                uint64_t cnt = 0;
                (void)read(media_command_fd_, &cnt, sizeof(cnt));
                media_fired_ = true;
            }
        } else if (ident >= kIdentWorker0 &&
                   ident < kIdentWorker0 + kWorkerCount) {
            const int slot = ident - kIdentWorker0;
            const int fds[kWorkerCount] = {worker_completion_fd_,
                                           waveform_worker_completion_fd_,
                                           history_worker_completion_fd_,
                                           history_prefetch_completion_fd_};
            if (fds[slot] >= 0) {
                uint64_t cnt = 0;
                (void)read(fds[slot], &cnt, sizeof(cnt));
                worker_fired_[slot] = true;
            }
        }

        if (app_ && app_->destroyRequested != 0) {
            // The system is tearing the activity down and android_main must
            // return. THE CLOSE CALLBACK IS NOT FIRED HERE: the hook is a
            // REQUEST to close, and a destroy is the system stating that the
            // activity is already going — there is nobody left to answer a
            // prompt, and nothing may block here anyway. THE CLOSE REQUEST
            // ASKS; A DESTROY CANNOT, and that is the residual loss in one
            // sentence: a dirty session killed from the task switcher or by
            // the system goes unasked, while a Back the platform would answer
            // with a finish takes the unsaved-work road (the arm is at
            // on_input_event). The GUI's own teardown still runs on the way
            // out of gui_main.
            should_exit_ = true;
            break;
        }
    }
}

/*
 * ONE PASS of the loop body, and the ONE place the dispatch order lives.
 *
 * The arbitration it encodes is the product's and not the platform's:
 *
 *   1. the window-system sources, drained to empty (drain_looper);
 *   2. the TICK: on_tick_ (the core has no deadline of its own: the touch
 *      window is decided by geometry alone);
 *   3. the four worker completions, in registration order;
 *   4. the MEDIA COMMANDS, drained under the mutex and dispatched outside it,
 *      after the workers, so a car button acts before the pass's paint
 *      decision (the reasoning is at the block; its frame
 *      joins this pass IF a vsync is due, else the next callback's, one vsync
 *      at most);
 *   5. paint-if-dirty AT THE VSYNC CALLBACK (2026-10-14): the pass paints
 *      only when damage stands and a vsync callback landed in its drain, and
 *      damage with no callback in flight posts one (the rule at the tail).
 */
void GuiPlatform::pump() {
    if (!app_) return;

    // The first on_resize_ of the process is owed here rather than at the
    // adoption that took the geometry, and it lands BEFORE the drain so the
    // first event of the process acts on the panel's own layout (one owner,
    // deliver_owed_resize).
    deliver_owed_resize();

    // THE POLL BLOCKS until the first of the loop's wake sources: the
    // window-system sources, the four workers, the car's eventfd, and the
    // loop's TWO CADENCES — the timerfd tick (tick_length_ms) and the vsync callback, posted only while
    // damage waits (the tail).
    drain_looper(-1);

    if (timer_fired_) {
        timer_fired_ = false;
        if (on_tick_) on_tick_();
    }

    for (int i = 0; i < kWorkerCount; ++i) {
        if (!worker_fired_[i]) continue;
        worker_fired_[i] = false;
        switch (i) {
            case 0: if (on_worker_completion_)          on_worker_completion_();          break;
            case 1: if (on_waveform_worker_completion_) on_waveform_worker_completion_(); break;
            case 2: if (on_history_worker_completion_)  on_history_worker_completion_();  break;
            case 3: if (on_history_prefetch_ready_)     on_history_prefetch_ready_();     break;
        }
    }

    // THE CAR'S COMMANDS, after the workers and before the paint, so a
    // button acts before the pass's paint decision (the hook's contract, at
    // its declaration; the tail paints
    // only with the vsync bit, so the command's frame joins this pass if a
    // vsync is due and otherwise the next callback's, one vsync at most — the
    // dispatch order is the reason it sits here). The queue is swapped out
    // under the one mutex and the hook fired per command OUTSIDE it — a
    // command runs a whole act, and that road is long. With no hook installed
    // the commands are discarded: the third drop rule (a command sent between
    // two projects is not this case: no pump runs in that gap, so it waits
    // here for the next set's hook and its open's hold).
    if (media_fired_) {
        media_fired_ = false;
        std::vector<GuiMediaCommand> commands;
        {
            std::lock_guard<std::mutex> lock(g_media_mutex);
            commands.swap(media_queue_);
        }
        if (on_media_command_) {
            for (const GuiMediaCommand& cmd : commands) on_media_command_(cmd);
        }
    }

    // THE PAINT'S GATE IS THE VSYNC CALLBACK (architect 2026-10-14
    // evening; AChoreographer_postVsyncCallback where API 33's frame
    // timeline resolved, else AChoreographer_postFrameCallback64 — the
    // post at this block's foot — on the instance taken in init()). THE STATE MACHINE, two bits: a pass that ends with damage and
    // no callback in flight posts one (vsync_pending_); the callback, run
    // inside the next drain, spends the post and sets vsync_due_
    // (AndroidCallbacks::vsync); the tail of the pass it woke paints iff
    // damage stands and the bit is set, clearing the bit, with every event
    // the same drain delivered already in the core's coalesced motion. Damage
    // that arrives while a callback is in flight accumulates into that
    // frame; damage left after a paint (a failed present keeps its damage,
    // paint_one_frame's tail) or arriving later posts the next callback at
    // its own pass's tail, so the first damage after idle waits at most one
    // vsync and every frame paints on a due vsync — one beat after the last
    // painted (THE BEAT, g_frame_beat: the device's refreshes of the working
    // panel, three, two or one). A vsync not due leaves its damage standing and the tail
    // re-posts. A CALLBACK WITH NO DAMAGE TO
    // PAINT (none came) simply clears the bit: a vsync with nothing to show
    // is gone, and the next damage waits for its own. NOTHING ELSE IS GATED:
    // the open's hold's one frame (present_held_frame, painted and posted at
    // once ahead of the blocking load) and drain_events' paint (that load's,
    // which the hold withholds — platform.h's head) touch neither bit.
    // UNDER THE OPEN'S HOLD, NO POST: the damage waits for the release, whose
    // pass posts it here (a callback already in flight lands, and its paint
    // returns at once). NO WINDOW, NO POST: with the window gone (TERM_WINDOW,
    // or an adoption that read a zero size) the post is withheld, so a
    // backgrounded app's damage does not spin the callback at the panel's
    // rate; a callback already in flight still lands, its pass calls
    // paint_one_frame, which returns at once without a window and keeps the
    // damage, and the bit clears; the next adoption's full damage posts
    // afresh. A run stop leaves both bits to the next run() on this same
    // object; shutdown clears them and the sink (g_vsync_sink's rule).
    //
    // WHY A VSYNC GATE AND NOT A CLOCK (measured 2026-10-14 on his glass
    // with `dumpsys SurfaceFlinger --timestats`, the display's own per-layer
    // record, the panel pinned at 90 Hz): presents spaced by a clock — at
    // least 10.51 ms, the pinned period less a 0.6-ms slack, from the
    // previous present's RETURN to the next paint's START — run present to
    // present at that spacing PLUS the paint (3 ms flagless, 4 to 7 ms with
    // flags), 14 to 17 ms, free-running against the 11.11-ms vsync: during a
    // pen pan 52 % of frame-to-frame intervals one vsync and 39 % TWO with
    // flags, 74 % and 20 % flagless — every other display frame doubled,
    // worse with flags because the paint's cost adds to the spacing. The GPU
    // was never the limit (post to acquire 3 ms). THE INSTRUMENT LESSON: an
    // app-side counter (return to return) bucketed ≤ 13 ms, 13 to 24 ms and
    // on hid exactly this 11/22-ms alternation in its 13-to-24-ms bucket.
    // THE PROOF OF RECORD FOR CADENCE IS SurfaceFlinger's timestats, never
    // the app's own counter.
    //
    // So the loop has two wake sources, the tick and the vsync callback
    // (architect 2026-10-14). The unbuffered dispatch MainActivity.onCreate
    // requests stays — it removes the input holes, and this gate is what
    // makes its ~500 pen events a second cost drains and not frames.
    //
    // THE PAINT RUNS AT THE TAIL OF THE PASS THE CALLBACK WOKE, at most once
    // per due vsync (the beat, g_frame_beat), invited, never by a clock — so
    // the frame also carries the input the same drain delivered.
    if (damage_.empty()) {
        vsync_due_ = false;
    } else if (vsync_due_) {
        vsync_due_ = false;
        // THE LAST PAINTED VSYNC'S ONE WRITER (the rule at g_frame_beat): the
        // due vsync's frame time is recorded only when its frame reached the
        // window; a paint that presents nothing (the hold, no window, a
        // failed post, a frame with nothing visible to show) records nothing
        // and leaves the next vsync due at once.
        // THE GATED PAINT'S BIT (architect 2026-11-16, the presentation
        // times): raised round this one call, so present knows the frame
        // it is posting is the due vsync's own and may read that vsync's
        // timeline (its rule there).
        painting_due_vsync_ = true;
        const bool presented = paint_one_frame();
        painting_due_vsync_ = false;
        if (presented) last_painted_vsync_ns_ = due_vsync_frame_ns_;
    }
    // UNDER THE OPEN'S HOLD NO CALLBACK IS POSTED, but for the owed release's
    // frame (release_presentation), which is paced here like any damage.
    if (!damage_.empty() && !vsync_pending_ && window_ &&
        (!presentation_held_ || release_owed_)) {
        // THE POST'S TWO ROADS, ONE BODY (AndroidCallbacks::vsync_arrived):
        // the vsync callback with its frame timeline where API 33's entry
        // points resolved, else the frame callback.
        if (g_frame_timeline.whole())
            g_frame_timeline.post(choreographer_,
                                  &AndroidCallbacks::vsync_timeline, nullptr);
        else
            AChoreographer_postFrameCallback64(
                choreographer_, &AndroidCallbacks::vsync, nullptr);
        vsync_pending_ = true;
    }
}

void GuiPlatform::run() {
    // THE LOOP HAS TWO WAKE SOURCES of its own (architect 2026-10-14; the
    // reason at pump's tail):
    // the periodic timerfd, so the blocking poll never waits longer than one
    // tick period for the tick's work (its deadlines), and the
    // vsync callback, posted while damage
    // waits, so declared damage paints at the next DUE vsync (the callback
    // whose frame time the gate in vsync_arrived finds one beat past the
    // last painted one; pump's tail posts the next callback while damage
    // still waits). The stop bit is this
    // run's alone (platform.h): cleared here, set by the reopen, never by an
    // exit — which sets should_exit_ and is never cleared.
    run_stop_requested_ = false;
    while (!should_exit_ && !run_stop_requested_) pump();
}

void GuiPlatform::drain_events() {
    // IT PAINTS, AND IT DOES NOTHING ELSE.
    //
    // ITS LIVE CALLER IS A BLOCKING LOAD'S PROGRESS CALLBACK (file_loader.cpp),
    // which calls it many times per load. EVERY LOAD IS A PROJECT OPEN, so
    // the open's hold stands across it (platform.h's head) and the paint
    // returns at once: a load shows nothing of the half-built model, the
    // glass keeping the hold's one frame, the empty waveform, until the
    // finished picture. A load observes no new input, no focus change and no
    // close: the looper's window-system sources hold the glue's own
    // process() bodies, and stepping one would deliver a touch or a
    // lifecycle command straight into a GUI whose AppState is explicitly
    // half-built. So no source is processed at all — neither LOOPER_ID_MAIN
    // nor LOOPER_ID_INPUT — and the periodic tick and the worker completions
    // likewise wait for the next pump().
    //
    // THE ACCEPTED COST is Android's ANR watchdog, which fires after ~5 s of
    // an input event nobody services. The product's loads measure ~0.5 s for a
    // 101 MB source, so a touch has to land inside a load an order of
    // magnitude longer than that to be at risk — and a touch during a load
    // that long is the user interrupting his own load, which is his to answer.
    //
    // NOT GATED BY THE VSYNC CALLBACK and touching neither of its bits
    // (pump's tail): no looper source is processed here, so no callback can
    // land.
    paint_one_frame();
}

// ---------------------------------------------------------------------------
// Lifecycle commands
// ---------------------------------------------------------------------------

void GuiPlatform::on_app_cmd(int32_t cmd) {
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            // A window arriving after init()'s adoption — the TERM/INIT cycle
            // a task switch produces. The resize fires on the spot: every hook
            // is wired by now.
            if (app_->window)
                adopt_window(/*fire_resize=*/true, /*resize_callback=*/false);
            break;

        case APP_CMD_TERM_WINDOW:
            // PAINTING SUSPENDS AND NOTHING ELSE HAPPENS. The window is
            // borrowed, so it is dropped rather than released; the backbuffer
            // survives, holding the last frame, and the next INIT_WINDOW's
            // adoption declares full damage, so its first frame repaints and
            // posts the whole picture. Input state is untouched:
            // a lost window is not a lost touch stream (the hard end has its
            // own edge, APP_CMD_PAUSE below and touch_cancel).
            // THE GL CANVAS LETS GO OF THE WINDOW HERE: its EGL surface is
            // destroyed before the glue releases the window, the context and
            // the texture kept — the texture's content goes back up with the
            // full damage the next adoption declares, in that frame's
            // repaint (destroy_gl_surface).
            destroy_gl_surface();
            window_ = nullptr;
            break;

        case APP_CMD_WINDOW_RESIZED:
            // THE RESIZE CALLBACK: every surfaceChanged of the surface the
            // loop already holds (the glue's THE SAME SURFACE, CHANGED), the
            // one producer. The activity is landscape-ONLY — either
            // landscape, never portrait — and resizeableActivity="false": a
            // 180° flip keeps the surface's size and moves nothing but its
            // transform, which the compositor owns, and a wake moves nothing
            // (adopt_window's THE GEOMETRY EDGE); a resize of the window
            // itself is the move this arm meets. It adopts, because the
            // surface is the window (width_'s rule) and a re-read is how a
            // move is seen, and the adoption RE-MAKES THE KEPT SURFACE
            // whether or not the size moved (adopt_window's THE FRAME AFTER A
            // RESIZE); where nothing moved, ensure_backbuffer is a no-op and
            // the resize hook is not fired. No other command adopts but INIT_WINDOW: the
            // bridge posts no CONFIG_CHANGED and no CONTENT_RECT_CHANGED
            // (nothing on this side reads the content rect; the surface is
            // CanvasView's whole view), so each falls to the switch's silence
            // like every other one this backend has no use for.
            if (app_->window)
                adopt_window(/*fire_resize=*/true, /*resize_callback=*/true);
            break;

        // ACTIVATION IS THE ACTIVITY'S RESUMED STATE (architect 2026-11-29;
        // set_activation_changed_hook's head owns the rule): the bridge
        // posts these two from onResume and onPause, and the window's focus
        // is not read at all, so a Material menu, dialog or page taking it
        // reaches nothing here.
        case APP_CMD_RESUME:
        case APP_CMD_PAUSE: {
            const bool active = (cmd == APP_CMD_RESUME);
            if (active == window_activated_) break;
            window_activated_ = active;
            // THE RETURN TO THE FRONT RELEARNS THE WORKING PANEL'S PERIOD
            // (g_working_panel_period_ns, the rule there): the period
            // stands and the relearn is raised, so the next callback that
            // carries a period reads the panel the system's Motion
            // smoothness now gives, and the unit moves only inside it.
            if (active) g_working_panel_relearn = true;
            // AND THE VOTE IS RE-MADE WHERE THE PANEL'S TOP RATE CHANGED
            // (g_panel_top_rate_hz, the rule there: the activity's onResume
            // sent the rate it reads now before this command): with a window
            // standing, a rate other than the one last voted is voted here
            // (vote_panel_rate, the vote's one seat); with none, the next
            // adopt_window votes it by itself.
            if (active && window_ && panel_top_rate_hz() != voted_rate_hz_)
                vote_panel_rate();
            // AND THE TICK FOLLOWS THE UNIT (retune_playback_timer): a new
            // top rate moves the vote's period, the unit while no callback
            // has carried one.
            if (active) retune_playback_timer();
            // What the edge does is the caller's business (main.cpp's
            // activation hook: RELEASE's return watch reads
            // window_activated() — a gain after a loss seen
            // under the lit lamp ends the release, architect 2026-11-26);
            // this hook is the EDGE.
            if (activation_changed_hook_) activation_changed_hook_();
            // THE ACTIVITY'S PAUSE STOPS NO SOUND, and that is recorded rather than
            // fixed (2026-09-02): "no background playback" is BUILD scope —
            // no service ships to keep sound alive properly — not behaviour,
            // so a backgrounded tablet keeps sounding, which is right for the
            // car (the head unit's own screen is what is in front). The
            // MediaSession is not touched on this edge either; its step-aside
            // is the activity's onStop (MainActivity.java). A stop-body arm
            // here is the shape if the architect ever wants the other answer.
            if (!active) {
                // THE PAUSE IS A HARD END FOR TOUCH: the activity is leaving
                // the front (a task switch, the screen going off) and the
                // window system has taken the contacts. The contract is the
                // core's, shared whole with touch_cancel. A TOUCH LOST WITH
                // NO PAUSE (a pull of the notification shade) is the
                // framework's ACTION_CANCEL, the cancel arm's own.
                input_.touch_capability_lost();
                // AND A HOVERING PEN LEAVES WITH IT: no HOVER_EXIT is owed to
                // a paused activity, so the pointer's leave (the leave hook's
                // own list, main.cpp) is delivered here, and
                // the pen's Ctrl bit drops.
                end_pen_hover();
                set_pen_ctrl(false);
                // AND THE PEN'S RETAINED ZOOM ANCHOR DIES WITH IT (release
                // inventory (d), set_pen_zoom_anchor_release_hook): the
                // contacts are gone and the button is unobserved until the
                // pen reports again, so no anchor is carried across the
                // window's absence. The pen's contact record goes with the
                // contacts. A pending hover release is dropped, the release
                // firing regardless (pen_hover_release_pending_).
                pen_on_glass_ = false;
                pen_hover_release_pending_ = false;
                release_pen_zoom_anchor();
            }
            break;
        }

        case APP_CMD_DESTROY:
            // The activity is going. run() leaves at the next pass and
            // gui_main's teardown follows.
            should_exit_ = true;
            break;

        default:
            break;
    }
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

int32_t GuiPlatform::on_input_event(AInputEvent* event) {
    const int32_t type = AInputEvent_getType(event);

    if (type == AINPUT_EVENT_TYPE_KEY) {
        // A KEYCODE_BACK IS THIS PLATFORM'S CLOSE REQUEST (architect
        // 2026-08-29), and it is the ONE KeyEvent this backend answers. It
        // fires the seam's CloseCallback, which asks the unsaved-work
        // question: the consumer routes it through GuiPrompt::request_close,
        // which prompts on a dirty tab and completes at once on a clean one,
        // and the EXIT that follows is request_exit's own — should_exit_ plus
        // finish_activity_once, the one asker android_main's tail shares — so
        // run() returns, gui_main returns and the activity goes.
        // ITS ONE PRODUCER IS STOCK BACK'S FINISH (architect 2026-11-30:
        // "stock back"; the rule and its proof at MainActivity.finish):
        // a Back nothing in front takes is the
        // framework's, which on a launch from the home screen moves the task
        // to the back (nothing arrives here; the app runs on behind) and on
        // any other launch asks the activity to finish — and that finish is
        // replaced by this KEYCODE_BACK release (the JNI contract's nativeKey,
        // android_bridge_glue.cpp), so a dirty session is never torn down by
        // the platform's finish. It therefore arrives here only from the bare
        // main page.
        //
        // THE CALLBACK FIRES ON THE ACTION_UP alone, where the gesture is
        // complete and where the platform's own convention puts it; a DOWN
        // acts nothing. The answer returned here has no queue to finish into
        // (the bridge's process_input drops it). Firing here is safe under
        // drain_looper's "nothing may block" rule: the callback raises a
        // question or requests an exit and
        // returns — it waits on nothing, exactly as the motion path's GUI
        // hooks below do not.
        //
        // EVERY OTHER KEY RETURNS 0: THE HARDWARE KEYBOARD IS CLOSED FOR GOOD
        // (architect 2026-10-30; this arm owns the ruling, the mouse's own
        // below): determinism is per display width (of the arithmetic on the
        // delivered events, not of the physical gesture — the scope at
        // input_core.h's head), so consistency across
        // sessions commits him to this one panel, and a keyboard at the tablet
        // would duplicate the pen and the finger and lose the car form factor.
        // No KeyEvent but BACK is sent down (the JNI contract's nativeKey),
        // and any other answers 0. (The chrome's keys reach the dispatch's chords
        // through the KeyTap command, GuiInputHandler::ui_key_tap, and the
        // car's commands are direct acts, GuiRenderPlayer::on_media_command.)
        //
        // (THE SYSTEM DESTROY IS NOT THIS ROAD and cannot be: APP_CMD_DESTROY
        // / destroyRequested is the system stating the activity is already
        // going, so the close request asks and a destroy cannot — the
        // residual loss is recorded at that site, drain_looper.)
        if (AKeyEvent_getKeyCode(event) == AKEYCODE_BACK) {
            if (AKeyEvent_getAction(event) == AKEY_EVENT_ACTION_UP &&
                on_close_) {
                on_close_();
            }
            return 1;
        }
        return 0;
    }

    if (type != AINPUT_EVENT_TYPE_MOTION) return 0;

    // THE MOUSE IS CLOSED FOR GOOD AND IS CONSUMED (architect 2026-10-30, the
    // keyboard arm's reasoning above: the pen and the finger are the whole
    // input, and the core has no mouse door at all). A USB mouse or a trackpad
    // delivers motion on AINPUT_SOURCE_MOUSE/TOUCHPAD, and nothing here
    // translates it (CanvasView answers every event it sends down itself).
    //
    // THE S PEN IS NOT IN THAT CLASS: IT IS A FINGER WITH THREE AMENDMENTS
    // (architect 2026-09-25; GuiTouchTool, gui_input.h). The architect uses the
    // Tab S10 FE's pen daily, and Samsung reports it as a touchscreen source
    // with the stylus bits beside (TOUCHSCREEN|STYLUS), so its contacts ride
    // the finger road — the phone-model pan, the armed sweep,
    // the tap-at-lift and every fingertip-tuned number, which he ruled it
    // keeps. What this backend adds for it is read per event in
    // on_motion_event: the TOOL TYPE (STYLUS or ERASER is the pen, handed to
    // the core's touch_down), the SIDE BUTTON (the Ctrl bit, through the
    // modifier door), the mid-stroke BUTTON_PRESS / BUTTON_RELEASE edges and
    // the HOVER actions (the pointer's enter / motion / leave, so the
    // canvas's hovers — the marker's face and the waveform's hover line —
    // run under a hovering pen). A source
    // carrying the STYLUS bits WITHOUT the touchscreen's is admitted too, so
    // a pen reported that way is not silently eaten; a mouse or touchpad is
    // neither and stays consumed above.
    const int32_t source = AInputEvent_getSource(event);
    const bool touchscreen =
        (source & AINPUT_SOURCE_TOUCHSCREEN) == AINPUT_SOURCE_TOUCHSCREEN;
    const bool stylus =
        (source & AINPUT_SOURCE_STYLUS) == AINPUT_SOURCE_STYLUS;
    if (!touchscreen && !stylus) {
        return 1;
    }

    on_motion_event(event);
    return 1;
}

void GuiPlatform::on_motion_event(AInputEvent* event) {
    const int32_t action = AMotionEvent_getAction(event);
    const int32_t masked = action & AMOTION_EVENT_ACTION_MASK;
    const size_t  index  =
        static_cast<size_t>((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                            AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    const size_t  count  = AMotionEvent_getPointerCount(event);

    // COORDINATES ARE WINDOW PIXELS AS DOUBLES, unscaled. A surface pixel IS
    // a panel pixel (setBuffersGeometry(0,0) takes the window's own size), and
    // the window the GUI sees is the whole surface (width_'s rule), so an
    // AMotionEvent's coordinate — measured from CanvasView's own corner, the
    // surface's — is the GUI's with no factor and no offset. These two lambdas are every
    // coordinate this backend hands the core (the key path carries none, the
    // pen's hover actions below take the same two, and scrolls are dropped),
    // which is what keeps GuiInputCore's coordinates the window's.
    //
    // They are handed over FRACTIONAL because that is what the panel reports
    // and what the core carries through the whole seam: the real place, with
    // its containing pixel beside it (GuiPointerPlace, input_core.h).
    auto px = [&](size_t i) {
        return static_cast<double>(AMotionEvent_getX(event, i));
    };
    auto py = [&](size_t i) {
        return static_cast<double>(AMotionEvent_getY(event, i));
    };
    // THE EVENT'S OWN TIME, ms — what MotionEvent.getEventTime() returns (its
    // nanoseconds over 1e6, truncated): the stamp a contact's down and up
    // hand the core, the double tap's (GuiInputCore::ButtonCallback).
    const int64_t event_ms = AMotionEvent_getEventTime(event) / 1000000;

    // THE PEN, read per event (the three amendments' platform half; the
    // ruling is at the source gate above). A pointer whose tool type is
    // STYLUS or ERASER is the pen — the eraser end is the same instrument
    // turned over, so it is the pen too — and anything else is a finger.
    auto is_pen = [&](size_t i) {
        const int32_t tool = AMotionEvent_getToolType(event, i);
        return tool == AMOTION_EVENT_TOOL_TYPE_STYLUS ||
               tool == AMOTION_EVENT_TOOL_TYPE_ERASER;
    };
    auto tool_of = [&](size_t i) {
        return is_pen(i) ? GuiTouchTool::Pen : GuiTouchTool::Finger;
    };
    bool   pen_present = false;
    size_t pen_index   = 0;   // the first pen pointer, where one is present
    for (size_t i = 0; i < count && !pen_present; ++i) {
        if (is_pen(i)) {
            pen_present = true;
            pen_index   = i;
        }
    }
    // WHETHER THIS EVENT REPORTS THE PEN IN RANGE — the platform's own range,
    // HOVER_ENTER to HOVER_EXIT (pen_report_in_range, the rule and the
    // per-action table; architect 2026-11-23). False when the event carries
    // no pen. The sampling below reads it: the Ctrl bit and the retained
    // anchor's release (b) and (c).
    const bool pen_in_range = pen_present && pen_report_in_range(masked);

    // THE SIDE BUTTON IS THE CTRL BIT, set BEFORE this event's delivery so
    // the press and the motions read the state this event reported (the
    // door's contract, GuiInputCore::set_ctrl). STYLUS_PRIMARY is the platform's name for
    // the barrel button since API 23; SECONDARY is accepted beside it because
    // pens of the S Pen's lineage reported the barrel button that way before
    // STYLUS_PRIMARY existed. Both bits are accepted, verified working on
    // this tablet 2026-09-25. Read only on events that carry the pen, so a
    // finger's event never speaks for it.
    //
    // THE BUTTON STEERS ONLY WHAT THE PEN OWNS: the pen's hover (nothing on
    // the glass) or a gesture whose owning contact is the pen
    // (GuiInputCore::touch_owner_tool, asked before this event's delivery).
    // While a FINGER owns the gesture — or the owner has lifted and only
    // ignored contacts drain — the pen is an ignored contact and its button
    // reaches the door as released, so it never converts the finger's pan
    // to a zoom nor makes the finger's pending window cross as one. Nothing
    // pen-set can be standing to drop there: a finger becomes the owner only
    // at a first down, and that down drops the hover's Ctrl before its own
    // delivery (the DOWN arm below); every later pen event under that finger
    // passes "released". Two actions are NOT sampled: the pen's OWN lift,
    // whose final leg runs under the Ctrl bit the stroke last had and whose
    // clear follows the lift (so a firmware reporting buttons=0 on the up
    // cannot flip the last leg from zoom to pan), and a cancel, which clears
    // unconditionally. The bit is otherwise dropped at a hover exit and focus
    // loss.
    //
    // EVERY REPORT OF THE PEN IN RANGE IS SAMPLED (pen_report_in_range;
    // architect 2026-11-23, the platform's own range): a hovering button
    // edge at any height in range steers the bit exactly as one near the
    // glass. A cancel and a HOVER_EXIT are never in range, which is what
    // keeps them unsampled here; the exit's arm drops the bit, so a pen back
    // in range samples the button afresh.
    //
    // AND THE BUTTON UP, SAMPLED IN RANGE, RELEASES THE PEN'S RETAINED
    // ZOOM ANCHOR (release inventory (b) and (c),
    // set_pen_zoom_anchor_release_hook): a CONTACT report AT ONCE — the
    // pen's DOWN sampled released, a mid-stroke report — and a HOVERING
    // report (a hover, a hovering button edge) ONE SYNC LATE: the first arms
    // a pending release, the next hovering sync still showing the button up
    // fires it, and a HOVER_EXIT between them drops it — the firmware's
    // release at every range leave (the rule, its drops and the measurement
    // at pen_hover_release_pending_). "Hovering" is keyed on the ACTION, not
    // on pen_on_glass_ alone: the pen's DOWN is sampled here before its arm
    // sets pen_on_glass_. A report showing the
    // button held, one the pen does not steer, and every contact report drop
    // the pending. Only while the pen steers: an ignored pen's button reads
    // released by rule, not by the hand, and the finger that owns the
    // gesture already released any anchor at its own first down. A release
    // meeting a live stroke's seat is inert (the GUI clears a RETAINED seat
    // alone); that stroke's own ctrl edge is what clears it there.
    const bool pen_own_lift =
        (masked == AMOTION_EVENT_ACTION_UP ||
         masked == AMOTION_EVENT_ACTION_POINTER_UP) &&
        index < count && is_pen(index);
    if (pen_in_range && !pen_own_lift) {
        const int32_t buttons = AMotionEvent_getButtonState(event);
        const bool held = (buttons & (AMOTION_EVENT_BUTTON_STYLUS_PRIMARY |
                                      AMOTION_EVENT_BUTTON_SECONDARY)) != 0;
        const std::optional<GuiTouchTool> owner = input_.touch_owner_tool();
        const bool pen_steers =
            !input_.touch_contact_active() ||
            (owner && *owner == GuiTouchTool::Pen);
        set_pen_ctrl(held && pen_steers);
        const bool hovering_report =
            masked == AMOTION_EVENT_ACTION_HOVER_ENTER ||
            masked == AMOTION_EVENT_ACTION_HOVER_MOVE ||
            ((masked == AMOTION_EVENT_ACTION_BUTTON_PRESS ||
              masked == AMOTION_EVENT_ACTION_BUTTON_RELEASE) &&
             !pen_on_glass_);
        if (!pen_steers || held) {
            pen_hover_release_pending_ = false;
        } else if (!hovering_report) {
            pen_hover_release_pending_ = false;
            release_pen_zoom_anchor();
        } else {
            const int64_t time_ns = AMotionEvent_getEventTime(event);
            if (!pen_hover_release_pending_) {
                pen_hover_release_pending_ = true;
                pen_hover_release_time_ns_ = time_ns;
            } else if (time_ns > pen_hover_release_time_ns_) {
                pen_hover_release_pending_ = false;
                release_pen_zoom_anchor();
            }
        }
    }

    switch (masked) {
        case AMOTION_EVENT_ACTION_HOVER_ENTER:
        case AMOTION_EVENT_ACTION_HOVER_MOVE:
        case AMOTION_EVENT_ACTION_HOVER_EXIT:
            // THE HOVERING PEN IS THE POINTER'S MOTION (architect 2026-09-25:
            // Samsung's own apps light items under a hovering pen, so hovers
            // reach apps on this tablet), so the canvas's hovers — the
            // marker's face and the waveform's hover line — run under it through the core's own pointer doors — enter,
            // motion, leave.
            // ONLY THE PEN HOVERS (a finger never does, and a mouse is
            // consumed above), and A HOVER NEVER OVERLAPS A TOUCH THE CORE IS
            // TRANSLATING: while any contact is down a hover motion would
            // carry the touch translation's held button to the hover's
            // position and drag whatever that contact holds, so hovers are
            // dropped then. THE SEQUENCE WITH THE TIP is therefore always
            // enter .. leave, then the touch: the platform sends HOVER_EXIT
            // before the tip's DOWN, and ANY first down below — the pen's or
            // a finger's — ends a hover that still stands, so the touch
            // translation's synthesized
            // entry motion never meets a pointer already in. The EXIT
            // drops the Ctrl bit — the pen has left the glass's reach.
            //
            // THE PEN'S LIFT IS NOT A LEAVE (architect 2026-10-07, his S Pen
            // on a toggle: "it blinks the bright color for an
            // instant as I release or just after; my pen still near the
            // screen: it is sunken and the color is dark"). A tip leaving the
            // glass is still in the platform's range (a contact report is in
            // range, pen_report_in_range), so the pen goes on being the
            // pointer where it lifted: when its up leaves the glass EMPTY
            // (ACTION_UP — the last contact) the UP arm focuses the core's
            // pointer at the lift
            // BEFORE the up (pointer_focus_at, which delivers nothing while
            // the contact is still translated) and the hover stands from that
            // moment (pen_hovering_), so the lift's translation end takes the
            // core's focus fork — the release, then a MOTION at the lift
            // instead of the leave (deliver_touch_translation_end) — and the
            // pointer stays on the marker it tapped; the HOVER_ENTER the platform
            // sends after the up is then a MOTION here, not an enter. A
            // leave there would blink: a face that read the pointer would
            // change between the lift and the re-entry for a frame or more.
            // The hover so begun stands until the platform's HOVER_EXIT
            // (architect 2026-11-23: the app reads no height). THE HOVER
            // ENDS — a HOVER_EXIT, a first down, the activity's pause — through
            // end_pen_hover's leave (the exit the platform sends just before
            // every tip DOWN arrives in its own delivery, so a frame may
            // paint before the
            // DOWN, the record at THE POINTER LEAVE'S THREE FIRES,
            // input_core.h; the leave carries no reason, every fire read
            // alike). A pen
            // lifting while another contact stays on the glass is no hover
            // (hovers are dropped under a contact): its end takes the leave and its next hover is an enter;
            // so does every finger's lift (a finger never hovers). A pen
            // withdrawn out of range before the platform reports any hover
            // leaves the pointer resting at the lift until the pen's next
            // report or the next contact. WHAT HOVERS FROM THE LIFT ON is the
            // GUI's, under its gate alone (the rule at
            // GuiInputHandler::hover_admitted).
            //
            // THE PEN IS THE POINTER WHEREVER THE PLATFORM REPORTS IT IN RANGE
            // (architect 2026-11-23, the tablet's defaults; the range at
            // pen_report_in_range): every HOVER_ENTER / HOVER_MOVE is an
            // enter or a motion, at any height. THE HOVER_EXIT is the pen
            // leaving range: a standing hover ENDS through the core's leave
            // (the marker's face fades out, the hover line goes — the leave
            // hook's own list, main.cpp; end_pen_hover),
            // the Ctrl bit drops, and the pen's next hover report is a fresh
            // enter. The exit releases no retained zoom anchor; it DROPS a
            // pending hover release — the exit is what tells the firmware's
            // button release at a range leave from the hand's
            // (pen_hover_release_pending_). A hover showing the button up
            // arms or fires that pending in the sampling above.
            if (!pen_present) return;
            if (masked == AMOTION_EVENT_ACTION_HOVER_EXIT) {
                end_pen_hover();
                set_pen_ctrl(false);
                pen_hover_release_pending_ = false;
                return;
            }
            if (input_.touch_contact_active()) return;
            if (!pen_hovering_) {
                pen_hovering_ = true;
                input_.pointer_enter(px(pen_index), py(pen_index));
            } else {
                input_.pointer_motion(px(pen_index), py(pen_index));
            }
            return;

        case AMOTION_EVENT_ACTION_BUTTON_PRESS:
        case AMOTION_EVENT_ACTION_BUTTON_RELEASE:
            // A MID-STROKE BUTTON EDGE. The bit itself was set above (as
            // released when the pen owns nothing it could steer); that
            // is the whole of it — the door delivers the staged motion under
            // the old bit and announces the edge to a live single-finger nav
            // itself, so there is no position to hand over and no frame owed.
            // A release the pen steers was sampled above too: on the glass it
            // released the retained zoom anchor at once, hovering it armed or
            // fired the pending hover release (pen_hover_release_pending_ —
            // the firmware's release at every range leave arrives as just
            // such a hovering edge). A BUTTON EDGE IS ALWAYS IN RANGE, on the
            // glass or hovering at any height (the platform sends none for a
            // pen out of range; pen_report_in_range, architect 2026-11-23),
            // so every one carrying the pen was sampled, and nothing here
            // ends a hover.
            return;

        case AMOTION_EVENT_ACTION_DOWN:
        case AMOTION_EVENT_ACTION_POINTER_DOWN:
            // ANY FIRST DOWN ENDS A STANDING PEN HOVER FIRST, the pen's tip
            // or a finger (the hover arm's sequencing): HOVER NEVER OVERLAPS A
            // TRANSLATED CONTACT, so the touch below is the only pointer the
            // core is translating, its synthesized entry motion never meets a
            // pointer already in, and its lift's translation end never
            // restores the stale hover point (it takes the leave, or — the
            // pen's own lift off an empty glass — the pointer the UP arm
            // focuses at the lift itself). A hover
            // stands only while nothing is on the glass (hover motion is
            // dropped under a contact), so ending it here unconditionally is
            // ending it at the first down. WHEN THE FIRST DOWN IS A FINGER,
            // the hover's Ctrl goes with it before the finger's delivery: the
            // finger owns this gesture and the pen's button steers only what
            // the pen owns (the sampling above). A pen's first down keeps the
            // bit its own DOWN just reported.
            //
            // THE RETAINED ZOOM ANCHOR (release inventory (a),
            // set_pen_zoom_anchor_release_hook): EVERY FINGER DOWN RELEASES
            // IT — any finger contact ends the pen's lifted zoom, at the
            // contact itself, whatever the glass already holds. A finger
            // landing while THE PEN OWNS a live stroke is an ignored contact:
            // the release still fires (a seat retained by an earlier stroke
            // that this one has not yet reached with a nav frame dies here,
            // and the stem with it), and it is inert on the stroke's own live
            // seat (the GUI clears a RETAINED seat alone), which the stroke
            // keeps; the stroke is marked (pen_stroke_shared_), so its lift
            // keeps nothing. The pen's own first down opens a fresh stroke,
            // unmarked; whether it releases the anchor is the sampling's
            // answer above (b).
            {
                const bool finger_down = index < count && !is_pen(index);
                if (!input_.touch_contact_active()) {
                    end_pen_hover();
                    if (finger_down) set_pen_ctrl(false);
                    else pen_stroke_shared_ = false;
                } else if (finger_down) {
                    const std::optional<GuiTouchTool> owner =
                        input_.touch_owner_tool();
                    if (owner && *owner == GuiTouchTool::Pen)
                        pen_stroke_shared_ = true;
                }
                if (finger_down) release_pen_zoom_anchor();
                if (index < count && is_pen(index)) pen_on_glass_ = true;
            }
            if (index < count) {
                // EVERY AMotionEvent CARRIES EVERY LIVE POINTER'S CURRENT
                // POSITION, not only the one its action names, and the fingers
                // already down have moved since the last MOVE was delivered.
                // Their fresh positions go FIRST, before the new finger's
                // down: the core's two-finger upgrade seats the pinch's pan
                // and distance bases on the positions it holds AT THE JOIN,
                // so a stale first finger would start the pinch from a place
                // the hand had already left and jump on its first frame. The
                // new pointer takes touch_down alone — a down IS its position.
                for (size_t i = 0; i < count; ++i) {
                    if (i == index) continue;
                    input_.touch_motion(AMotionEvent_getPointerId(event, i),
                                        px(i), py(i));
                }
                input_.touch_down(AMotionEvent_getPointerId(event, index),
                                  px(index), py(index), tool_of(index),
                                  event_ms);
            }
            break;

        case AMOTION_EVENT_ACTION_MOVE:
            // EVERY POINTER'S CURRENT POSITION IS DELIVERED before the frame
            // that closes the batch — the core's motion-then-frame grouping,
            // and what lets the core's
            // two-finger machine read a consistent pair. (The down and up arms
            // deliver the same snapshot for the same reason; this is the arm
            // that carries nothing else.)
            //
            // HISTORY SAMPLES ARE NOT REPLAYED. AMotionEvent carries the
            // positions the sensor produced between deliveries
            // (getHistoricalX/Y), and every one of them would be a separate
            // core motion. They are dropped deliberately: the core coalesces
            // motion to the frame boundary anyway (one delivery per logical
            // frame, whatever the sensor rate), so replaying them would cost
            // work to produce the same single delivery.
            // NOR IS ANY POSITION PREDICTED (architect 2026-10-27): what is
            // delivered is the pen's or the finger's last reported position,
            // never an extrapolation ahead of it (Android's MotionPredictor),
            // so the playhead and both scrub thumbs are carried there.
            for (size_t i = 0; i < count; ++i) {
                input_.touch_motion(AMotionEvent_getPointerId(event, i),
                                    px(i), py(i));
            }
            break;

        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_POINTER_UP:
            if (index < count) {
                // WHY THE UP NEEDS THE MOTION: the core's touch_up takes no
                // coordinates. It delivers whatever motion is STAGED for this
                // frame — the nav pair's completed leg, the region former's
                // final leg — and then ends the gesture, so a finger's LAST
                // MOTION IS ITS LIFT POSITION. That is the core's touch shape
                // (its up carries no coordinates), while an AMotionEvent up
                // carries the whole current snapshot, and a
                // short gesture can have its only travel present in the up
                // event alone. The snapshot is therefore delivered for every
                // pointer INCLUDING the lifting one, and only then the up.
                for (size_t i = 0; i < count; ++i) {
                    input_.touch_motion(AMotionEvent_getPointerId(event, i),
                                        px(i), py(i));
                }
                // THE PEN LIFTING WITH ITS BUTTON HELD KEEPS ITS ZOOM ANCHOR
                // (architect 2026-09-27; the GUI half at TouchNavZoomState,
                // app_state.h): the stroke's last sampled Ctrl bit (pen_ctrl_
                // — this lift is unsampled, so it is the bit the stroke's
                // final leg runs under) held, and no finger joined the
                // stroke. The answer is true exactly while the lift's own
                // delivery runs, which is where the gesture's end asks it
                // (pen_lift_keeps_zoom_anchor); an ignored pen's bit is
                // released, so its lift keeps nothing.
                const bool pen_lift  = is_pen(index);
                const bool keep_seat =
                    pen_lift && pen_ctrl_ && !pen_stroke_shared_;
                // THE PEN'S LIFT OFF AN EMPTY GLASS IS ITS HOVER'S ENTER
                // (architect 2026-10-07; the rule at the hover arm): the
                // pointer is focused at the lift before the up, so the
                // translation end restores a motion here instead of leaving,
                // and the hover that follows continues as a motion.
                const bool pen_stays = pen_lift &&
                                       masked == AMOTION_EVENT_ACTION_UP;
                if (pen_stays) {
                    input_.pointer_focus_at(px(index), py(index));
                    pen_hovering_ = true;
                }
                pen_lift_keeps_anchor_ = keep_seat;
                input_.touch_up(AMotionEvent_getPointerId(event, index),
                                event_ms);
                pen_lift_keeps_anchor_ = false;
                // THE PEN'S LIFT DROPS THE CTRL BIT, after the lift's own
                // delivery: this event was not sampled (the sampling above),
                // so the final leg and the release ran under the bit the
                // stroke last had, whatever buttons the up reports. A hover
                // that follows reports the button afresh. A LIFT THAT KEEPS
                // NOTHING FIRES NO RELEASE: every road to it already released
                // at its own edge — a button up sampled in range (b, c) or
                // a finger's down (a), the one reason a pen that held its
                // button keeps nothing — and the lift's own nav end cleared
                // any live seat.
                if (pen_lift) {
                    pen_on_glass_ = false;
                    input_.touch_frame();
                    set_pen_ctrl(false);
                    return;
                }
            }
            break;

        case AMOTION_EVENT_ACTION_CANCEL:
            // The window system claims the touches. One contract with
            // touch-capability loss, and the core owns it whole; a pen-set Ctrl
            // bit goes with them UNCONDITIONALLY — the clear reads the
            // backend's own record (pen_ctrl_), not whether this cancel
            // still enumerates a stylus, and the event was not sampled.
            // THE PEN'S RETAINED ZOOM ANCHOR GOES TOO (release inventory
            // (d), set_pen_zoom_anchor_release_hook): a live stroke's seat
            // was cleared by the cancel's own nav end (the lift query
            // answers false outside a lift), and this release takes one a
            // tap had left standing. The pen's contact record goes with the
            // contacts, UNCONDITIONALLY like the Ctrl clear. A pending hover
            // release is dropped, the release firing regardless
            // (pen_hover_release_pending_).
            input_.touch_cancel();
            set_pen_ctrl(false);
            pen_on_glass_ = false;
            pen_hover_release_pending_ = false;
            release_pen_zoom_anchor();
            return;   // a cancel closes its own batch; no frame is owed

        default:
            return;   // scrolls and the rest: nothing to translate
    }

    // THE BATCH BOUNDARY. One AMotionEvent is one logical touch frame (the
    // core's touch_frame), and the core's per-frame
    // drain (one motion delivery, one nav update or one region update) hangs
    // off it. It follows every translated action, not just MOVE: a down and an
    // up each close their own batch too.
    input_.touch_frame();
}

void GuiPlatform::set_pen_ctrl(bool held) {
    // A release clears only a Ctrl the pen set (pen_ctrl_); a press always
    // brings the modeled bit to held.
    const bool was_pen_set = pen_ctrl_;
    pen_ctrl_ = held;
    if (!held && !was_pen_set) return;
    if (input_.current_mods().ctrl == held) return;
    input_.set_ctrl(held);
}

void GuiPlatform::end_pen_hover() {
    if (!pen_hovering_) return;
    pen_hovering_ = false;
    // THE PEN'S OWN LEAVE: the pen has left the GUI — the hovers, the
    // in-window bit and the arms go. The HOVER_EXIT the platform
    // sends just before every tip DOWN comes through here in a delivery of
    // its own (the trace that measured the gap at THE POINTER LEAVE'S THREE
    // FIRES, input_core.h); the leave carries no reason, every fire read
    // alike.
    input_.pointer_leave();
}

// THE PEN'S RANGE IS THE PLATFORM'S OWN (architect 2026-11-23, "I want the
// tablet defaults"): the pen is the GUI's pointer from the platform's
// HOVER_ENTER to its HOVER_EXIT, and the app reads no distance at all. On
// this tablet's sec_e-pen that range is about 8 to 13 mm above the glass
// (AXIS_DISTANCE is the raw driver count, 0..255, about 10 per mm: the pen
// is detected at 81..117, lost at 84..129, and reads 2..8 just before the
// tip lands; a raw capture of 2026-09-27). NO THRESHOLD OF OURS: the
// driver's own detect-near / release-far pair is the hysteresis, so a pen
// held still at the range's edge does not flicker in and out. The answer is
// therefore a pure function of the action:
//   - every CONTACT action (DOWN, POINTER_DOWN, MOVE, UP, POINTER_UP)
//     carrying the pen: in range;
//   - HOVER_ENTER / HOVER_MOVE: in range;
//   - BUTTON_PRESS / BUTTON_RELEASE carrying the pen: in range, on the glass
//     or hovering alike (the platform sends no button edge for a pen out of
//     range);
//   - HOVER_EXIT and CANCEL: not in range;
//   - every other action: not in range.
// TWO FACTS OF THE STREAM that other rules lean on, measured on the raw
// stylus stream and kept here as their one record:
//   - THE PLATFORM SENDS HOVER_EXIT both at a range leave and just before
//     every tip DOWN (harmless: the DOWN that follows is a contact, in
//     range), and at a range leave the driver writes distance 0 beside the
//     tool going up. Distance 0 is therefore not "touching", which is why
//     on-glass is keyed on the contact actions (pen_on_glass_).
//   - IN ITS OWN SYNC JUST BEFORE A RANGE LEAVE (0.15 ms, measured
//     2026-10-31) the firmware reports the barrel button RELEASED, the hand
//     never having let go: a hovering BUTTON_RELEASE, in range like every
//     button edge, which is why the anchor's hovering release waits one sync
//     for the exit (pen_hover_release_pending_).
// ONE CALLER, on_motion_event's `pen_in_range`, read by the sampling there
// (the Ctrl bit and the retained anchor's release (b) and (c)). (The GUI
// reads no distance of the pen's: a hover face shows for a pen in range,
// AppState::FaceFades.)
bool GuiPlatform::pen_report_in_range(int32_t masked) {
    switch (masked) {
        case AMOTION_EVENT_ACTION_DOWN:
        case AMOTION_EVENT_ACTION_POINTER_DOWN:
        case AMOTION_EVENT_ACTION_MOVE:
        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_POINTER_UP:
        case AMOTION_EVENT_ACTION_HOVER_ENTER:
        case AMOTION_EVENT_ACTION_HOVER_MOVE:
        case AMOTION_EVENT_ACTION_BUTTON_PRESS:
        case AMOTION_EVENT_ACTION_BUTTON_RELEASE:
            return true;
        case AMOTION_EVENT_ACTION_HOVER_EXIT:
        case AMOTION_EVENT_ACTION_CANCEL:
        default:   // every other action
            return false;
    }
}

void GuiPlatform::set_pen_zoom_anchor_release_hook(std::function<void()> cb) {
    pen_zoom_anchor_release_hook_ = std::move(cb);
}

void GuiPlatform::release_pen_zoom_anchor() {
    if (pen_zoom_anchor_release_hook_) pen_zoom_anchor_release_hook_();
}

// THE MATERIAL CHROME'S COMMANDS (the declarations' contract; ui_command.h):
// the hook's seat, and the delivery the activity bridge calls on the loop
// thread for each command it takes off the ordered queue.
void GuiPlatform::set_on_ui_command(
        std::function<void(const GuiUiCommand&)> cb) {
    on_ui_command_ = std::move(cb);
}
void GuiPlatform::deliver_ui_command(const GuiUiCommand& cmd) {
    if (on_ui_command_) on_ui_command_(cmd);
}
void deliver_ui_command(GuiPlatform& gui, const GuiUiCommand& cmd) {
    gui.deliver_ui_command(cmd);
}

// ---------------------------------------------------------------------------
// The car's two seam members (contracts at the declarations)
// ---------------------------------------------------------------------------

void GuiPlatform::set_on_media_command(std::function<void(GuiMediaCommand)> cb) {
    on_media_command_ = std::move(cb);
}

// THE PUSH UP, on the glue thread attached at init(): the seven fields go into
// MainActivity.mediaState, which builds the session's metadata and playback
// state, sets it active or inactive and owns the audio-focus machine
// (MainActivity.java). MediaSession's setters are binder calls, callable from
// any attached thread; the session itself was created on the UI thread so its
// CALLBACKS land there, which is what the queue above is for. A local frame
// bounds the references this creates — the attached thread's frame would
// otherwise hold every string until detach. A Java exception out of the call
// is described, cleared and logged, never propagated: the head unit's display
// is not worth the process.
void GuiPlatform::publish_media_state(const GuiMediaState& state) {
    if (!app_ || !app_->activity || !jni_env_ || !media_state_method_) return;
    JNIEnv* env = jni_env_;
    if (env->PushLocalFrame(8) != 0) {
        env->ExceptionClear();
        return;
    }
    // THE THREE STRINGS ARE THE CONSOLE'S THREE LINES — the project, the
    // folder and the name (gui_media.h) — and all three take the same UTF-16
    // road inside this one frame.
    std::vector<jchar> u16;
    append_utf16(u16, state.title);
    jstring title = env->NewString(u16.data(), static_cast<jsize>(u16.size()));
    u16.clear();
    append_utf16(u16, state.artist);
    jstring artist = env->NewString(u16.data(), static_cast<jsize>(u16.size()));
    u16.clear();
    append_utf16(u16, state.album);
    jstring album = env->NewString(u16.data(), static_cast<jsize>(u16.size()));
    if (title && artist && album) {
        env->CallVoidMethod(app_->activity->clazz, media_state_method_,
                            static_cast<jboolean>(state.session_active),
                            static_cast<jboolean>(state.playing),
                            title, artist, album,
                            static_cast<jlong>(state.duration_ms),
                            static_cast<jlong>(state.position_ms));
        media_published_active_ = state.session_active;
    }
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        std::fprintf(stderr,
                     "warptempo_gui: MainActivity.mediaState threw; the head "
                     "unit's display was not updated\n");
    }
    env->PopLocalFrame(nullptr);
}

// THE WITHDRAWAL (the declaration's contract): the inactive push, only over
// an active one.
void GuiPlatform::withdraw_media_state() {
    if (!media_published_active_) return;
    publish_media_state(GuiMediaState{});
}

// THE SNAPSHOT'S PUSH UP (the declaration's contract): the bytes into a new
// byte[] inside one local frame, the one call, an exception described,
// cleared and logged.
void GuiPlatform::publish_ui(int32_t section, std::span<const std::byte> bytes) {
    if (!app_ || !app_->activity || !jni_env_ || !publish_method_) return;
    JNIEnv* env = jni_env_;
    if (env->PushLocalFrame(2) != 0) {
        env->ExceptionClear();
        return;
    }
    const jsize n = static_cast<jsize>(bytes.size());
    jbyteArray data = env->NewByteArray(n);
    if (data) {
        if (n > 0)
            env->SetByteArrayRegion(
                data, 0, n, reinterpret_cast<const jbyte*>(bytes.data()));
        env->CallVoidMethod(app_->activity->clazz, publish_method_,
                            static_cast<jint>(section), data);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        std::fprintf(stderr,
                     "warptempo_gui: MainActivity.publish threw; section %d "
                     "was not shown\n", static_cast<int>(section));
    }
    env->PopLocalFrame(nullptr);
}

// ---------------------------------------------------------------------------
// The clipboard: the system clipboard's write and read (contract at the
// declaration)
// ---------------------------------------------------------------------------

// THE CLIPBOARD'S JNI ROAD UP (the read architect 2026-09-03, "if it's cheap,
// let's go ahead and build it"; the write 2026-11-30, stock), the car's
// mediaState being the first and this one riding exactly its shape: the
// glue thread's env, ids looked up once in init(), a local frame per call,
// an exception described, cleared and swallowed. ClipboardManager is a Java
// object with no NDK surface, so MainActivity.clipboardSet / .clipboardGet
// are the whole mechanism and the reasoning that belongs to Java — the
// UTF-8 encode and decode, the throwable arm, the empty answer — lives at
// those methods.

// THE COPY (the declaration's rule): the text's bytes into a new byte[] and
// the one call; nothing kept here.
void GuiPlatform::clipboard_set_text(const std::string& text) {
    if (!app_ || !app_->activity || !jni_env_ || !clipboard_set_method_)
        return;
    JNIEnv* env = jni_env_;
    if (env->PushLocalFrame(2) != 0) {
        env->ExceptionClear();
        return;
    }
    const jsize n = static_cast<jsize>(text.size());
    jbyteArray bytes = env->NewByteArray(n);
    if (bytes) {
        if (n > 0)
            env->SetByteArrayRegion(
                bytes, 0, n, reinterpret_cast<const jbyte*>(text.data()));
        env->CallVoidMethod(app_->activity->clazz, clipboard_set_method_,
                            bytes);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        std::fprintf(stderr,
                     "warptempo_gui: MainActivity.clipboardSet threw; the "
                     "copy reached no clipboard\n");
    }
    env->PopLocalFrame(nullptr);
}

// THE PASTE: the system clipboard's text, whoever copied it.
//
// THE EMPTY STRING IS THE EMPTY ANSWER — no clip, no text in it, a system
// that withholds it, a payload past the bound, or a throw — and every caller
// already reads that as "nothing to paste" (a paste of nothing must not
// delete the selection).
//
// AND THE PAYLOAD IS BOUNDED HERE (2026-09-03): kClipboardMaxBytes
// (gui_input.h) is the seam's one number. THE ARRAY'S LENGTH IS ASKED BEFORE THE STRING IS RESIZED, so
// an external clip of any size costs one jsize and not two allocations of it
// on the single GUI/glue thread. The Java side refuses the same size FIRST
// (MainActivity.MAX_CLIPBOARD_BYTES), so in practice nothing this big ever
// crosses; this arm is what makes the bound true rather than trusted, since
// the two numbers live in different builds.
std::string GuiPlatform::clipboard_get_text() {
    if (!app_ || !app_->activity || !jni_env_ || !clipboard_get_method_)
        return std::string();
    JNIEnv* env = jni_env_;
    if (env->PushLocalFrame(4) != 0) {
        env->ExceptionClear();
        return std::string();
    }
    std::string text;
    jobject answer = env->CallObjectMethod(app_->activity->clazz,
                                           clipboard_get_method_);
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        std::fprintf(stderr,
                     "warptempo_gui: MainActivity.clipboardGet threw; there "
                     "is nothing to paste\n");
    } else if (answer) {
        jbyteArray bytes = static_cast<jbyteArray>(answer);
        const jsize n = env->GetArrayLength(bytes);
        if (n > 0 && static_cast<size_t>(n) > kClipboardMaxBytes) {
            // One line, and the empty answer.
            std::fprintf(stderr,
                         "warptempo_gui: Clipboard payload exceeded %zu bytes; "
                         "paste abandoned\n", kClipboardMaxBytes);
        } else if (n > 0) {
            text.resize(static_cast<size_t>(n));
            env->GetByteArrayRegion(bytes, 0, n,
                                    reinterpret_cast<jbyte*>(text.data()));
        }
    }
    env->PopLocalFrame(nullptr);
    return text;
}

// ---------------------------------------------------------------------------
// The share: a file handed to Android's share sheet (contract at the
// declaration)
// ---------------------------------------------------------------------------

// THE SHARE (architect 2026-12-08), the clipboard's road up and its shape:
// the path's bytes into a new byte[], the one call, its boolean the answer.
// The sheet's whole recipe, the provider's refusal and the platform's level
// are MainActivity.shareFile's. An absent road or a throw answers false, so
// the caller's one notice says the share was not made.
bool GuiPlatform::share_file(const std::filesystem::path& path) {
    if (!app_ || !app_->activity || !jni_env_ || !share_file_method_)
        return false;
    JNIEnv* env = jni_env_;
    if (env->PushLocalFrame(2) != 0) {
        env->ExceptionClear();
        return false;
    }
    const std::string text = path.string();
    const jsize n = static_cast<jsize>(text.size());
    bool asked = false;
    jbyteArray bytes = env->NewByteArray(n);
    if (bytes) {
        if (n > 0)
            env->SetByteArrayRegion(
                bytes, 0, n, reinterpret_cast<const jbyte*>(text.data()));
        asked = env->CallBooleanMethod(app_->activity->clazz,
                                       share_file_method_, bytes) == JNI_TRUE;
    }
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        std::fprintf(stderr,
                     "warptempo_gui: MainActivity.shareFile threw; nothing "
                     "was shared\n");
        asked = false;
    }
    env->PopLocalFrame(nullptr);
    return asked;
}

// ---------------------------------------------------------------------------
// The stream's output: its type and its address (contract at the
// declaration)
// ---------------------------------------------------------------------------

// THE OUTPUT'S ERRAND (architect 2026-12-29), the clipboard's road up and
// its shape: the id in, a byte[] back, whose layout is
// MainActivity.audioOutput's — empty for an id the platform does not list,
// else one byte, 1 for a Bluetooth output and 0 for any other, then UTF-8
// text: the type's name, a line feed, the address (the rest, empty where the
// output has none).
GuiAudioOutput GuiPlatform::audio_output(int32_t device_id) {
    GuiAudioOutput output;
    if (!app_ || !app_->activity || !jni_env_ || !audio_output_method_)
        return output;
    JNIEnv* env = jni_env_;
    if (env->PushLocalFrame(2) != 0) {
        env->ExceptionClear();
        return output;
    }
    std::string bytes;
    jobject answer = env->CallObjectMethod(app_->activity->clazz,
                                           audio_output_method_,
                                           static_cast<jint>(device_id));
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        std::fprintf(stderr,
                     "warptempo_gui: MainActivity.audioOutput threw; the "
                     "output is not known\n");
    } else if (answer) {
        jbyteArray array = static_cast<jbyteArray>(answer);
        const jsize n = env->GetArrayLength(array);
        if (n > 0) {
            bytes.resize(static_cast<size_t>(n));
            env->GetByteArrayRegion(array, 0, n,
                                    reinterpret_cast<jbyte*>(bytes.data()));
        }
    }
    env->PopLocalFrame(nullptr);
    if (bytes.empty()) return output;
    const size_t line = bytes.find('\n', 1);
    output.listed    = true;
    output.bluetooth = bytes.front() == 1;
    output.type      = bytes.substr(1, line == std::string::npos
                                           ? line : line - 1);
    if (line != std::string::npos) output.address = bytes.substr(line + 1);
    return output;
}

// ---------------------------------------------------------------------------
// Callback registration and the forwards to the core
// ---------------------------------------------------------------------------

void GuiPlatform::set_on_redraw(RedrawCallback cb)              { on_redraw_ = std::move(cb); }
void GuiPlatform::set_on_resize(ResizeCallback cb)              { on_resize_ = std::move(cb); }
void GuiPlatform::set_on_close(CloseCallback cb)                { on_close_ = std::move(cb); }
void GuiPlatform::set_activation_changed_hook(std::function<void()> cb) { activation_changed_hook_ = std::move(cb); }
void GuiPlatform::set_on_tick(TickCallback cb)                  { on_tick_ = std::move(cb); }
void GuiPlatform::set_on_pre_paint(PrePaintCallback cb)         { on_pre_paint_ = std::move(cb); }

// EACH SETTER UNWATCHES THE FD IT REPLACES: the workers are per project and
// their eventfds die with them, so a reopen's teardown hands -1 in (forgetting
// the slot) before the old fd is closed, and the next set's own fd is watched
// afresh — a number the kernel reuses can never be found still registered
// under the previous project's identity (the loop contract, platform.h).
void GuiPlatform::set_worker_completion_fd(int fd, std::function<void()> on_event) {
    unwatch_fd(worker_completion_fd_);
    worker_completion_fd_ = fd;
    on_worker_completion_ = std::move(on_event);
    watch_fd(fd, kIdentWorker0 + 0);
}
void GuiPlatform::set_waveform_worker_completion_fd(int fd, std::function<void()> on_event) {
    unwatch_fd(waveform_worker_completion_fd_);
    waveform_worker_completion_fd_ = fd;
    on_waveform_worker_completion_ = std::move(on_event);
    watch_fd(fd, kIdentWorker0 + 1);
}
void GuiPlatform::set_history_worker_completion_fd(int fd, std::function<void()> on_event) {
    unwatch_fd(history_worker_completion_fd_);
    history_worker_completion_fd_ = fd;
    on_history_worker_completion_ = std::move(on_event);
    watch_fd(fd, kIdentWorker0 + 2);
}
void GuiPlatform::set_history_prefetch_completion_fd(int fd, std::function<void()> on_event) {
    unwatch_fd(history_prefetch_completion_fd_);
    history_prefetch_completion_fd_ = fd;
    on_history_prefetch_ready_ = std::move(on_event);
    watch_fd(fd, kIdentWorker0 + 3);
}

// -- The input doors: every one of them is the core's, forwarded --
void GuiPlatform::set_on_button_press(ButtonCallback cb)        { input_.set_on_button_press(std::move(cb)); }
void GuiPlatform::set_on_button_release(ButtonCallback cb)      { input_.set_on_button_release(std::move(cb)); }
void GuiPlatform::set_on_motion(MotionCallback cb)              { input_.set_on_motion(std::move(cb)); }
void GuiPlatform::set_pointer_left_hook(std::function<void()> cb) { input_.set_pointer_left_hook(std::move(cb)); }
void GuiPlatform::set_touch_nav_hooks(
    std::function<void(const GuiTouchNavFrame&)> update,
    std::function<void()> end,
    std::function<bool(const GuiPointerPlace& at)> pan_zone,
    std::function<bool()> sweep_armed,
    std::function<void(const GuiPointerPlace& at)> region_begin,
    std::function<void(const GuiPointerPlace& at)> region_update,
    std::function<void()> region_end) {
    input_.set_touch_nav_hooks(std::move(update), std::move(end),
                               std::move(pan_zone), std::move(sweep_armed),
                               std::move(region_begin), std::move(region_update),
                               std::move(region_end));
}
bool GuiPlatform::touch_contact_active() const { return input_.touch_contact_active(); }
void GuiPlatform::set_touch_slop_px(double px)              { input_.set_touch_slop_px(px); }
void GuiPlatform::set_min_scaling_span_px(double px)        { input_.set_min_scaling_span_px(px); }

// ---------------------------------------------------------------------------
// android_main — this platform's entry point
// ---------------------------------------------------------------------------

namespace {

// ASK THE SYSTEM FOR THE CANVAS'S FACES, or die (gui_font.h's head: the
// canvas wears the face the chrome wears, nothing is bundled; architect
// 2026-11-29). TWO STEPS, both on this thread, the loop's, before the
// window: (1) THE EMS — each use's sp (gui_font.h's kGuiFaceRoles, the
// numbers' one statement) converted to device px by MainActivity.spToPx,
// stock text's own conversion with the system's font scale inside it, one
// upcall a use — AND THE WEIGHT ADJUSTMENT, the system's "Bold text" as
// stock text reads it (MainActivity.fontWeightAdjustment, one upcall;
// gui_font_system.cpp's asked_weight adds it to each role's weight); every
// upcall checked for a throw (die_unless below); this thread is attached
// for the calls and detached after them, as finish_activity_once does
// (GuiPlatform::init makes the loop's
// standing attach later); (2) THE INSTALL — gui_font_install_system asks
// the font matcher, opens each file and sets its variation coordinates.
//
// THE INSTALL IS OBSERVED, not assumed, AND ITS ONE LINE IS LOGGED EITHER
// WAY under the app's tag: on success, per use, the file's path, its
// collection index, the em, the weight asked and the weight the matcher
// reported, the design coordinates set, and whether the file carries
// `HVAR`; on a refusal — a missing or throwing upcall, a face the system
// cannot give, a file FreeType or cairo will not take — what failed and the path, FATAL, and THE PROCESS STOPS. NO
// FALLBACK FACE: painting in cairo's default face is worse than not
// starting, and a system with no sans-serif the canvas can open is no
// state to recover from. The install's once-per-process false cannot meet
// this caller: android_main runs once per process (its tail says why).
void install_fonts_or_die(android_app* app) {
    double  em_px[kGuiFaceCount] = {};
    JavaVM* vm  = app->activity ? app->activity->vm : nullptr;
    JNIEnv* env = nullptr;
    bool attached_here = false;
    if (vm && vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) !=
                  JNI_OK) {
        attached_here = vm->AttachCurrentThread(&env, nullptr) == JNI_OK;
        if (!attached_here) env = nullptr;
    }
    // THE UPCALLS' ONE FAILURE, checked after every GetMethodID and every
    // call as finish_activity_once checks its own: a method not found or a
    // call that threw is a hard fail, the throwable described to the log
    // and one line naming the upcall — never a number of 0 handed on.
    const auto die_unless = [&](bool found, const char* upcall) {
        const bool threw = env != nullptr && env->ExceptionCheck();
        if (found && !threw) return;
        if (threw) env->ExceptionDescribe();
        const std::string line = std::string("the canvas's faces: ") +
                                 "MainActivity." + upcall +
                                 (threw ? " threw" : " could not be called");
        __android_log_write(ANDROID_LOG_FATAL, kLogTag, line.c_str());
        abort();
    };
    jclass    cls = env ? env->GetObjectClass(app->activity->clazz) : nullptr;
    jmethodID sp_to_px = cls ? env->GetMethodID(cls, "spToPx", "(F)F") : nullptr;
    die_unless(sp_to_px != nullptr, "spToPx");
    for (std::size_t i = 0; i < kGuiFaceCount; ++i) {
        em_px[i] = static_cast<double>(env->CallFloatMethod(
            app->activity->clazz, sp_to_px,
            static_cast<jfloat>(kGuiFaceRoles[i].sp)));
        die_unless(true, "spToPx");
    }
    // THE WEIGHT ADJUSTMENT (step 1's second upcall).
    const jmethodID weight_adjustment_of =
        env->GetMethodID(cls, "fontWeightAdjustment", "()I");
    die_unless(weight_adjustment_of != nullptr, "fontWeightAdjustment");
    const int weight_adjustment = static_cast<int>(
        env->CallIntMethod(app->activity->clazz, weight_adjustment_of));
    die_unless(true, "fontWeightAdjustment");
    env->DeleteLocalRef(cls);
    if (attached_here) vm->DetachCurrentThread();

    std::string report;
    const bool installed =
        gui_font_install_system(em_px, weight_adjustment, report);
    __android_log_write(installed ? ANDROID_LOG_INFO : ANDROID_LOG_FATAL,
                        kLogTag, report.c_str());
    if (!installed) abort();
}

// SERVICING THE GLUE, ONE SHAPE FOR BOTH WAITS. android_main brackets the GUI
// with two stretches in which this thread has nothing of its own to run and
// must still answer the glue: the HEAD waits for the first window, the TAIL
// waits for the framework's destroy (both below, the tail's comment carrying
// the ordering rule). The body is the same either way — block on the looper
// with no timeout, because the only wakes owed are the glue's, and run
// whatever window-system source the poll names — so it is written here once
// and each caller states only its own predicate. THE PREDICATE IS ASKED
// BEFORE THE FIRST POLL: either condition can already hold on entry (a destroy
// delivered while the GUI still ran has set destroyRequested, at
// drain_looper's own arm), and an untimed poll would then wait for a wake
// nobody owes. The glue pointer is the whole argument — at the tail the
// GuiPlatform is already torn down and there is no platform state to consult.
template <typename Predicate>
void pump_glue_until(android_app* app, Predicate reached) {
    while (!reached()) {
        int   events = 0;
        void* data   = nullptr;
        const int ident = ALooper_pollOnce(-1, nullptr, &events, &data);
        if (ident == LOOPER_ID_MAIN || ident == LOOPER_ID_INPUT) {
            auto* source = static_cast<android_poll_source*>(data);
            if (source) source->process(app, source);
        }
    }
}

} // namespace

void android_main(android_app* app) {
    // ONE ENTRY PER PROCESS: the process ends with the activity (the tail
    // below, MainActivity.onDestroy), so every launch is a cold process and
    // nothing once-per-process — the font install, the stdio sink, the
    // finish flag, every other static — ever meets a second android_main.
    // gui_main builds and tears down the whole GUI inside this frame — every
    // project it opens in turn, through its own reopen loop (a run stop, not
    // a new entry).
    route_stdio_to_logcat();

    // THE ENVIRONMENT, BEFORE ANYTHING READS IT. The render cache is
    // XDG_CACHE_HOME's tenant (render_cache.cpp) and the device config
    // XDG_CONFIG_HOME's (device_config.cpp), each read with no fallback (an
    // unset variable is their hard fail); on Android no such variable is set
    // at all, so they are pointed at the app's private directory here — the
    // one place that is guaranteed writable and is wiped with the app. This
    // must precede gui_main, which builds the cache directory during
    // construction.
    // THE NUMERIC LOCALE, MADE `C` BEFORE THE GUARD ASKS. On Linux a process
    // starts in `C` and verify_c_numeric_locale (locale_check.h) is a pure
    // TRIPWIRE for a linked library moving it; on bionic the process starts in
    // `C.UTF-8`, so the same guard refuses to run at all — observed on the
    // device, and the first thing this port hit. The two locales are the same
    // locale numerically (bionic supports only C, POSIX and C.UTF-8, and its
    // decimal point is `.` in every one), so this is not a relaxation of the
    // invariant but the platform's way of SPELLING it: setlocale(LC_ALL, "C")
    // makes bionic's own name for the current locale "C" and the guard then
    // passes on truth rather than on a widened test. It runs HERE, before
    // gui_main, for the same reason the environment below does — the backend
    // owns whatever its platform does not hand the GUI already true — and it
    // leaves the tripwire's real job intact: a library that moves the locale
    // AFTER this line is still caught, since the guard runs later.
    std::setlocale(LC_ALL, "C");

    const char* internal = app->activity ? app->activity->internalDataPath : nullptr;
    if (internal && *internal) {
        setenv("XDG_CACHE_HOME", internal, 1);
        // XDG_CONFIG_HOME is the device config's (device_config.h), for
        // the same reason and by the same rule: the
        // GUI has ONE resolver for that file, the variable alone, and pointing
        // it here is what keeps that resolver free of an Android arm.
        setenv("XDG_CONFIG_HOME", internal, 1);
        // HOME STAYS FOR A LINKED LIBRARY: libgit2 seeks its global and XDG
        // config under it (its sysdir guess), so it is pointed at the same
        // private directory rather than left to the library's own fallback.
        // TMPDIR the same.
        setenv("HOME", internal, 1);
        setenv("TMPDIR", internal, 1);
    }

    g_android_app = app;

    install_fonts_or_die(app);

    // WAIT FOR THE WINDOW before handing over. gui_main constructs its
    // GuiPlatform and expects init() to have geometry — the whole GUI layout
    // is computed from it — so the glue is pumped here (pump_glue_until above)
    // until APP_CMD_INIT_WINDOW has landed. The bootstrap command handler is
    // the glue's default (none): app->window is set by the glue itself before
    // it posts the command, so simply draining until it is non-null is the
    // whole wait. A destroy arriving first ends it and takes the early return
    // — the activity is going before there is anything to show in it, and the
    // teardown that follows is the glue's own.
    pump_glue_until(app, [app] {
        return app->window != nullptr || app->destroyRequested != 0;
    });
    if (app->destroyRequested != 0) return;

    // WHAT TO OPEN is the project model's question, answered inside gui_main
    // (which takes no argument: the tablet has no command line) from the
    // device config (startup_source, project_model.h; with no project to
    // open it runs with none, the main page blank). It answers with a
    // terminal line and a nonzero status when the projects folder is not
    // there to list, or
    // when the device config is malformed — both before any GuiPlatform
    // exists, so neither can have asked the activity to go, and the tail
    // below is the only asker for them. The status itself carries nowhere:
    // the line is already in logcat (the stdio routing is per process), and
    // the activity going is the whole of what the user sees.
    gui_main();

    // WHATEVER ENDED THE GUI, THE ACTIVITY GOES WITH IT. A quit has already
    // asked through GuiPlatform::request_exit and this call is the no-op the
    // one asker makes it; a fatal startup refusal returned before there was a
    // platform to ask, and this is its ask. Either way the ask is made before
    // the wait below, which is the wait for what the ask sets in motion.
    finish_activity_once(app);

    // The GUI is gone; unhook whatever it left. The handlers going null does
    // NOT stop the glue answering the framework: the activity bridge's
    // command source still performs every acknowledgement (the window's
    // take and release), and its input source still releases every event
    // unhandled and drops every chrome command (android_bridge_glue.cpp's
    // process_cmd / process_input) — which is exactly what a departing app
    // owes.
    app->onAppCmd     = nullptr;
    app->onInputEvent = nullptr;
    app->userData     = nullptr;

    // THE LOOP OUTLIVES THE ACTIVITY, NEVER THE REVERSE. The UI thread's
    // callbacks that hand this thread a command and then BLOCK on the glue's
    // condition until it is acknowledged — under the activity bridge
    // (architect 2026-11-29) a surface's first change, its destruction and
    // nativeDestroy (android_bridge_glue.cpp's BLOCKING RULE); under
    // NativeActivity, whose measurement follows, onPause, onStop and the
    // window's and the input queue's destruction too. The finish is
    // asynchronous, so those
    // callbacks arrive AFTER the GUI has ended, and a loop thread that left
    // first strands the UI thread in that wait for good: the finishing
    // window's focus-loss event is never consumed and the system kills the
    // process ten seconds later (six data_app_anr records on the tablet, all
    // "Waited 10000ms for FocusEvent(hasFocus=false)", the UI thread in
    // pthread_cond_wait under NativeActivity.onPause with no loop thread in
    // the process; reproduced over adb through the fatal-startup road, both
    // 2026-09-06). So this thread stays and services the glue until the
    // destroy the finish asked for has landed — which is also the whole
    // reason the ask above is unconditional. Returning then lets the glue's
    // own end run (the bridge's bridge_entry tail), satisfying
    // nativeDestroy's wait; a
    // destroy already delivered (the system's own road, drain_looper's arm)
    // leaves the predicate true and this returns at once.
    //
    // AND THEN THE PROCESS ENDS — not here but at the end of
    // MainActivity.onDestroy, where the rule's act lives (2026-10-07, his
    // report: "closing the app and reopening — the window flashes and goes
    // away"). Android keeps a process after its activity finishes, and the
    // next launch creates a new activity in it and runs android_main again on
    // a fresh glue thread; that second entry met the font install's
    // once-per-process answer (false, the FreeType library already standing)
    // and install_fonts_or_die aborted (logcat 2026-10-07 03:45:40, the
    // SIGABRT in the same pid as the session just quit). Ending the process
    // with the activity closes the whole class, not that one static: every
    // launch is cold. THE EXIT CANNOT BE HERE: destroyRequested is set while
    // the UI thread is still inside MainActivity.onDestroy's nativeDestroy,
    // waiting on the glue's `destroyed`, which the bridge sets only after
    // this function returns — so an exit at this line would cut MainActivity's
    // own onDestroy (the session's release, focus's abandon) short; the
    // process ends once that has run. WHAT THE USER SEES: the app's close is
    // one route (the close prompt, then
    // GuiCloseTarget::Exit, then GuiPlatform::request_exit), so it ends the
    // process, and a relaunch is always cold. The project
    // picker's reopen is a run stop inside gui_main, not a destroy, and stays
    // in this process.
    pump_glue_until(app, [app] { return app->destroyRequested != 0; });
}
