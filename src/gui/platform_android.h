#pragma once
#include "device_config.h"
#include "gui_input.h"
#include "gui_media.h"
#include "ui_command.h"
#include "input_core.h"
#include "gl_canvas.h"   // GuiGlCanvas, the GL canvas's owner
#include <cairo/cairo.h>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

struct GuiCanvasDrawList;   // canvas_sink.h — the GL canvas's frame
struct GuiAudioOutput;      // playback.h — what audio_output answers

// GuiPlatform: the platform abstraction for the GUI's window, event loop and
// presentation — THE ONE BACKEND (architect 2026-10-30: the tablet the one
// platform; platform.h is its one include). It
// runs inside MainActivity's CanvasView, a SurfaceView, over the activity
// bridge (android_bridge_glue.cpp, architect 2026-11-29: the NDK glue's
// android_app offered to this file unchanged; its head holds the JNI
// contract): the glue's thread owns an ALooper, this class adds its own periodic timerfd
// and the four worker eventfds to it, paints cairo into a persistent ARGB32
// backbuffer and presents it — uploaded by damage rect into one GLES texture
// drawn over an EGL window surface, the canvas drawn from the frame's draw
// list (the GL canvas, GuiGlCanvas, gl_canvas.h; the road at present) — (the
// window the GUI sees is the whole surface; the rule is at width_).
// No Android headers appear here on purpose; member pointer types are spelled
// `struct foo*` so the compiler treats them as forward declarations and the
// real interface headers stay private to platform_android.cpp.
//
// THE PUBLIC API IS THE SEAM the GUI's consumers compile against through
// platform.h (its ten includers: main.cpp, viewport.cpp, canvas_scroll.cpp,
// ui_snapshot.cpp, paint_handler.h, prompt.h, file_loader.h,
// input_handler.h, render_player.h, car_transport.h). EACH CONTRACT IS
// STATED ONCE: the input doors at
// their owner, GuiInputCore (input_core.h); the loop, the hold, the damage
// call and the canvas frame at platform.h's head; every other member's at
// its declaration below.
//
// THE INPUT POLICY IS NOT HERE. It lives in the ONE portable GuiInputCore
// this class holds (input_core.h);
// this class decodes AMotionEvent units and lifecycle commands on its own side
// and hands the core plain values.
//
// THE ONE GLASS HOST is the Galaxy Tab S10 FE (SM-X520): Android 16 / One UI
// 8.0.5, 2304x1440, physically 280 dpi and run at the system's display-size
// override, 400 dpi, density 2.5 since 2026-12-29 (the scale's 250 %,
// render.h's GUI scale), the panel pinned to its top
// rate, 90 Hz under Motion smoothness Adaptive (adopt_window, 2026-11-16;
// 60 under Standard, the vote 60 there too) and the tick 5 ms in both
// (half the panel's period, capped at 5: tick_length_ms),
// PAGE_SIZE 4096 (the APK's 16 KB alignment is headroom), `/storage` 0711
// (traversable, never listable), one USB-C port (cable and any OTG device
// exclusive; wireless adb for the rest), and `block_usb_lock` blocking USB
// while locked (it reads like Auto Blocker and is not). Every number this
// backend hard-codes was measured on it; the provisioning log is the
// architect's, outside the repo.

class GuiPlatform {
public:
    using RedrawCallback       = std::function<void(cairo_t*, int x, int y, int w, int h)>;
    using ResizeCallback       = std::function<void(int w, int h)>;
    // The input callbacks and probes are the core's types, re-exported so a
    // consumer that holds this class needs no second include (contracts at
    // GuiInputCore, input_core.h).
    using ButtonCallback       = GuiInputCore::ButtonCallback;
    using MotionCallback       = GuiInputCore::MotionCallback;
    using CloseCallback        = std::function<void()>;
    using TickCallback         = std::function<void()>;
    using PrePaintCallback     = std::function<void()>;

    GuiPlatform();
    ~GuiPlatform();

    // THE WINDOW ALREADY EXISTS when this runs: android_main pumps the glue
    // until APP_CMD_INIT_WINDOW has landed and only then calls gui_main, so
    // init() adopts a live ANativeWindow rather than waiting for one. The
    // width/height arguments are therefore ADVISORY ONLY — the surface's own
    // size wins, since CanvasView's layout, not the GUI, sizes it.
    bool init(int width, int height);

    // THE DEVICE CONFIG'S FIRST-RUN TEMPLATE — the per-device preferences this
    // backend is born with, stamped into `$XDG_CONFIG_HOME/warptempo_gui/config`
    // on the first launch that finds no file there and never consulted again
    // (device_config.h owns the file, its schema and its keys,
    // kDeviceConfigKeys, every one required). THE SHIPPED DEFAULTS FILE
    // (architect 2026-11-08; device_config.h's THE FIRST-RUN
    // VALUES): the APK's root asset `device_config_defaults` — the
    // repository's tracked assets/device_config_defaults, the tablet's own
    // config as last snapshotted, every key spelled — read through the
    // activity's AAssetManager off the backend's one file-scope pointer
    // (g_android_app), which android_main parks before gui_main asks, and
    // parsed by the config's own reader (parse_device_config_text). STATIC
    // because it is asked before any window exists — gui_main resolves the
    // config ahead of init(). THE ERROR ARM'S PRODUCERS are build defects (an
    // asset not packed or not read whole, a file the reader refuses), which
    // gui_main answers as it answers a bad config. The XDG_CONFIG_HOME the
    // config resolves under is pointed at the app's private internal
    // directory by android_main before gui_main runs, beside the cache home
    // it sets.
    static std::expected<DeviceConfig, std::string> device_config_defaults();

    void shutdown();
    // Pump until an exit or a run stop is requested (the loop contract at
    // platform.h). Re-entrant across the process: the stop bit is cleared at
    // the head, the exit bit never is.
    void run();
    void request_exit();
    // THE REOPEN'S HALF OF THE PAIR: make run() return with the window
    // standing and the exit bit untouched, the stop bit ending pump()'s loop,
    // so gui_main's loop can rebuild the object set and call run() again
    // (platform.h). Nothing else stops. It also ARMS THE OPEN'S PRESENTATION
    // HOLD AND ITS ONE FRAME'S DEBT (platform.h's head): a run stop is a
    // reopen, and the reopen holds the glass.
    void request_run_stop();
    // Has an exit been requested or forced? Read by gui_main after run()
    // returns to tell the two returns apart.
    bool exit_requested() const { return should_exit_; }
    // Fire on_resize with the window's current geometry, for a freshly
    // installed object set whose window will send no INIT_WINDOW of its own —
    // the reopen's case. A no-op with no window adopted. One call, one fire.
    void redeliver_geometry();
    void invalidate_region(int x, int y, int w, int h);
    void drain_events();
    // THE OPEN'S PRESENTATION HOLD (the rule at platform.h's head): whether
    // it stands, armed with its one frame's debt at construction and by
    // request_run_stop; the hold's ONE FRAME, which the GUI asks once per
    // arming at its load's entry — the whole surface damaged, painted past
    // the hold's gate and posted at once, outside the vsync gate, the hold
    // left standing; and the GUI's one release — refused under a pending run
    // stop; otherwise the whole surface damaged and left to the pass's vsync
    // post, the hold standing until that frame's post succeeds (the road out,
    // at the definition).
    bool presentation_held() const { return presentation_held_; }
    void present_held_frame();
    void release_presentation();

    // THE DISPLAY KEEP-ALIVE'S PERIOD, ms (architect 2026-11-13; the
    // derivation architect 2026-12-11; the facts and the ruling — the brief
    // window after a fast Stop, and the pointer at the canvas — at
    // kDisplayKeepAliveFastStopMs, playback_lifecycle.h): UNDER THE PANEL'S
    // IDLE TIMER, so a window kept awake ASKS one frame after this long
    // without a present (display_keep_alive_due), the tick and the beat
    // deciding when it presents, and the panel never drops to its idle rate.
    // FOUR FIFTHS OF THE IDLE TIMER THE BUILD STATES AS ITS DEFAULT (not
    // necessarily the timer in force: the reader's comment), else the
    // measured 200; read once at init (read_display_keep_alive_ms,
    // platform_android.cpp, the whole rule) and held for the process.
    int64_t display_keep_alive_ms() const { return display_keep_alive_ms_; }

    // IS A KEEP-ALIVE FRAME DUE NOW (architect 2026-11-13):
    // true when the window stands in front — adopted, the activity resumed
    // (window_activated_) and its first configure done — no hold withholds
    // the paint, no damage already waits for its frame, and no frame has
    // presented for display_keep_alive_ms(). The platform answers WHEN; the GUI
    // decides WHETHER a keep-alive is wanted (it asks only inside the brief
    // window, GuiPlaybackLifecycle::display_keep_alive_wanted, or while the
    // pen or a contact is at the canvas, main.cpp's tick head) and owns WHAT
    // is damaged (main.cpp's tick head, the keepers' one cell,
    // Viewport::invalidate_keep_alive_cell), so a true answer
    // owes one damage that changes no pixel, and the vsync gate presents it,
    // due at the first vsync (the last frame is a whole period of this
    // keep-alive old, past the beat).
    bool display_keep_alive_due() const;

    // THE COPY WRITES THE SYSTEM CLIPBOARD AND THE PASTE READS IT (architect
    // 2026-11-30: stock, the system clipboard being Android's one clipboard;
    // the system's own confirmation, which Android 13 and later show at
    // every write, is the copy's whole answer, the app raising no card of
    // its own beside it, copy_focused_marker_value): clipboard_set_text hands the
    // text to MainActivity.clipboardSet (ClipboardManager.setPrimaryClip) and
    // RETURNS NOTHING — no road refuses it, so no refusal arm exists (the
    // type rule: an error arm exists iff a producer exists);
    // clipboard_get_text answers the system clipboard's text
    // (MainActivity.clipboardGet), whoever copied it, this app or another —
    // a label copied in a browser onto the selected markers' flag lines (the
    // EDIT key's hold, GuiFlagEditor::paste_payload_onto_selection, the
    // read's one caller). THIS PROCESS HOLDS NO COPY OF ITS OWN.
    //
    // THE SYSTEM ROAD: ClipboardManager is a Java object with no NDK surface,
    // so the write and the read go up the MediaSession's own JNI road — the
    // glue thread's env, two method ids looked up once beside mediaState's
    // (the init block), a local frame per call, an exception described,
    // cleared and swallowed. THE PAYLOAD CROSSES AS BYTES, never as a jstring: JNI
    // strings are MODIFIED UTF-8 and the product's text is UTF-8 verbatim
    // (the Java side carries the whole reasoning). The bytes are not
    // filtered here: the paste runs them through the editor's own incoming
    // filter, text_editor::replace_selection, the boundary that validates
    // UTF-8 well-formedness and drops control bytes.
    // WITH A ROAD ABSENT (a failed attach or lookup, the line logged at
    // init) the copy goes nowhere and the paste reads nothing, a rare fault
    // already said once. `get` answers the empty string where there is
    // nothing to paste, the legal cold answer every caller already handles,
    // and a system clip past kClipboardMaxBytes (gui_input.h, the seam's one
    // bound, mirrored in MainActivity so the bytes never cross) is one more
    // of them.
    void        clipboard_set_text(const std::string& text);
    std::string clipboard_get_text();

    // A FILE HANDED TO ANDROID'S SHARE SHEET (architect 2026-12-08: the
    // render player's Share, its one caller, GuiRenderPlayer::share) — A
    // PLATFORM ERRAND of the clipboard's class: no chrome command and no
    // section, one upcall on the clipboard's own JNI road (the glue thread's
    // env, the id looked up once in init(), a local frame, an exception
    // described, cleared and swallowed), MainActivity.shareFile, which hands
    // the file to the sheet by the platform's own recipe and states it.
    // THE PATH CROSSES AS UTF-8 BYTES, never a jstring (the clipboard's
    // reason: JNI strings are modified UTF-8). ANSWERS WHETHER THE SHEET
    // WAS ASKED FOR: false where the Java side refused the path — THE
    // PROVIDER'S ONE ROOT IS THE ARCHIVE in the app's external files folder
    // (apk/res/xml/share_paths.xml), so an archive elsewhere (a
    // `projects_path` outside that folder) is refused, the system's words on
    // logcat — and where the road is absent or threw; the caller's one
    // failure notice answers it. THE FOLDER'S NAME IS SPELLED TWICE AND THE
    // TWO MUST AGREE: kDeliverableFolderName (render_output_naming.h, the
    // name's one owner in C++) and the paths file's `archive/`, which an XML
    // resource cannot read from C++ and is resolved by AndroidX's
    // FileProvider at its own start; a rename of the one is a rename of the
    // other, or every share is refused.
    bool        share_file(const std::filesystem::path& path);

    // WHAT THE PLATFORM SAYS OF THE AUDIO OUTPUT `device_id` (architect
    // 2026-12-29; playback.h's THE OUTPUT AND ITS TRIM, whose open is the
    // one asker, through GuiPlayback::OutputAsks) — A PLATFORM ERRAND of the
    // clipboard's class, AAudio naming the output it granted by an id alone:
    // one upcall on the clipboard's own JNI road, MainActivity.audioOutput,
    // made on the loop thread, which is the thread that opens every stream.
    // The answer crosses as bytes (the layout at that method), the address
    // exactly as Android hands it to an app with no Bluetooth permission.
    // `listed` false where the platform lists no output of that id, and
    // where the road is absent or threw (its line on logcat): the output is
    // then an untrimmed one.
    GuiAudioOutput audio_output(int32_t device_id);

    int width()  const;
    int height() const;
    bool has_initial_configure() const { return has_initial_configure_; }

    // THE DISPLAY'S HORIZONTAL RESOLUTION in device px (architect 2026-10-06),
    // its one reader the working column's per-process hold
    // (working_column_frames, app_state.h; read once at the first project's
    // load, file_loader.cpp): the zoom grid is the device's, never the
    // window's. It is the surface's width, width_ — the activity is
    // landscape-only and CanvasView spans the window's whole width
    // (res/layout/main.xml), so the surface's width is the display's,
    // 2304 on the tablet. Known
    // from init() on, since init adopts a live window, so it is never 0 by
    // the first load.
    int display_width_px() const;

    // NO WINDOW CHROME OF ITS OWN (architect 2026-10-24): the tablet's
    // window has no caption, no sizing frame
    // and no window verb on the seam; Android's own navigation minimizes, and
    // the close road is set_on_close's below.

    // THE GL CANVAS'S FRAME (2026-10-13; the seam's contract at platform.h's
    // head): present() reads the list it names — its records, drawn under a
    // scissor to its clip, its clip left out of every upload but where a
    // floater's hull meets it — until the next call names another.
    void set_canvas_frame(GuiCanvasDrawList* frame);

    void set_on_redraw(RedrawCallback cb);
    void set_on_resize(ResizeCallback cb);
    void set_on_button_press(ButtonCallback cb);
    void set_on_button_release(ButtonCallback cb);
    void set_on_motion(MotionCallback cb);
    // THE CLOSE HOOK'S PRODUCER HERE IS STOCK BACK'S FINISH (architect
    // 2026-08-29; 2026-11-30, "stock back"): a Back nothing in front takes
    // (a window of its own, the score viewer's page among them, or the
    // history view, each leave first; MainPageSurface's THE SYSTEM'S BACK) is
    // the framework's, which on a launch from the home screen moves the task
    // to the back, the app running on behind as after Home and this hook
    // never fired, and on any other launch asks the activity to finish;
    // MainActivity.finish (the rule and its proof) replaces
    // that finish with a KEYCODE_BACK release sent down (the JNI contract's
    // nativeKey, android_bridge_glue.cpp), which on_input_event's BACK arm
    // turns into this callback — a REQUEST the program answers
    // (GuiInputHandler::on_window_close) with the unsaved-work prompt when
    // the tab is dirty and with an immediate exit when it is clean — the one
    // quit road (no chord spells it, architect 2026-10-30).
    // WHAT IS STILL NOT THIS HOOK is APP_CMD_DESTROY / destroyRequested: that
    // is the system stating the activity is already going, with nobody left to
    // answer a prompt and nothing allowed to block, so the loop returns at
    // once and the teardown runs on the way out of gui_main. The close
    // request asks; a destroy cannot (a session killed from the task
    // switcher, or a backgrounded process the system kills, goes unasked,
    // the accepted residual loss).
    void set_on_close(CloseCallback cb);

    // Contract at GuiInputCore::set_pointer_left_hook, input_core.h.
    void set_pointer_left_hook(std::function<void()> cb);

    // Fired ONLY on a CHANGE of the window's activation. ACTIVATION IS THE
    // ACTIVITY'S RESUMED STATE (architect 2026-11-29: "Accept."), from the
    // activity's onResume and onPause (APP_CMD_RESUME / APP_CMD_PAUSE; the
    // bridge's nativeActivityResumed), NEVER THE WINDOW'S FOCUS: a Material
    // menu, dialog or page is a window of its own and takes the activity
    // window's focus, and none of them is the app leaving, so none is an
    // edge here; nor is a pull of the notification shade, which pauses
    // nothing. No face takes an inactive look, so the edge is the only
    // consumer: main.cpp wires it to RELEASE's return watch and its lamp's
    // settle, the same shape the pointer-leave hook takes for the same reason
    // (a platform edge with no other event to carry its effect). Null-safe.
    void set_activation_changed_hook(std::function<void()> cb);
    // THE ACTIVATION THE EDGE LEFT (window_activated_), read by the hook to
    // tell a loss from a gain: RELEASE's return watch (main.cpp's hook,
    // GuiPlaybackLifecycle::note_window_activation, architect 2026-11-26).
    bool window_activated() const { return window_activated_; }

    // THE TOUCH NAVIGATION HOOKS. Contract at
    // GuiInputCore::set_touch_nav_hooks, input_core.h.
    void set_touch_nav_hooks(
        std::function<void(const GuiTouchNavFrame&)> update,
        std::function<void()> end,
        std::function<bool(const GuiPointerPlace& at)> pan_zone,
        std::function<bool()> sweep_armed,
        std::function<void(const GuiPointerPlace& at)> region_begin,
        std::function<void(const GuiPointerPlace& at)> region_update,
        std::function<void()> region_end);

    // TRUE WHILE ANY CONTACT IS ON THE GLASS, a finger or the pen's tip.
    // Contract at GuiInputCore::touch_contact_active, input_core.h.
    bool touch_contact_active() const;

    // THE TIME OF THE FRAME BEING PAINTED (architect 2026-11-16, the beats:
    // the scanner's position at its frame's own time): the frame time,
    // CLOCK_MONOTONIC ns, of the vsync whose frame the gate is painting
    // now — the due vsync's own (due_vsync_frame_ns_, the number the gate
    // spaces frames by) while pump's tail runs its gated paint
    // (painting_due_vsync_, the bit raised round that one call: "this paint
    // is the due vsync's own") — and 0 for a paint that is no due vsync's
    // (the open's hold's one frame) and outside any paint. ONE ASKER: the
    // pre-paint hook's scanner advance (main.cpp), which evaluates the play
    // position at this time where it is given one and at `now` otherwise.
    int64_t painting_vsync_frame_ns() const {
        return painting_due_vsync_ ? due_vsync_frame_ns_ : 0;
    }
    // THE BEAT'S LENGTH, ns (g_frame_beat, platform_android.cpp, the one
    // owner): the device's `frame_beat` periods of the working panel
    // (beat_unit_ns there), on the 90 Hz panel 33.3 ms at three, the safe
    // beat, 22.2 ms at two, 11.1 ms at one. Computed at every call: the
    // learned unit moves inside a vsync callback (a period first carried, a
    // relearn after a return to the front, a shorter mode) and the vote's
    // fallback follows the stored rate wherever the loop next reads it
    // (platform_android.cpp's g_frame_beat, BEFORE ANY CALLBACK HAS CARRIED A
    // PERIOD), so an asker keeps nothing made from it. ONE ASKER: the Material chrome's moving sections, which cross at
    // most once a beat (ui_snapshot_publish).
    static int64_t frame_beat_ns();
    // THE PANEL'S REFRESH PERIOD, ns: the beat's unit (beat_unit_ns,
    // platform_android.cpp), the working panel's period where a vsync
    // callback has carried one, else the vote's (vote_period_ns, the panel's
    // top rate's period, 11.1 ms under Motion smoothness Adaptive on this
    // tablet and 16.7 under Standard);
    // computed at every call, as frame_beat_ns is. ONE
    // ASKER: the canvas's fade's commit (GuiInputHandler::tick_canvas_fade),
    // the refresh interval the Choreographer's commit arm reckons its
    // lateness in (canvas_scroll.h's THE FADE, ITS FIRST FRAME).
    static int64_t panel_period_ns();
    // THE WORKING PANEL'S PERIOD, ns, OR NONE (g_working_panel_period_ns,
    // platform_android.cpp, the rule): the shortest period a vsync callback
    // has carried since the app last came to the front, within the
    // estimate's noise (the band, there); across a return the period last
    // learned until a callback relearns it; nullopt from the launch until
    // one has carried a period — never the vote's number. ONE ASKER: the settings page's
    // `frame_beat` text (settings_value_text, settings_editor.h), which shows
    // a rate only off a period the panel really carried.
    static std::optional<int64_t> working_panel_period_ns();
    // THE BEAT'S ONE SEAT (architect 2026-12-04; the rule at g_frame_beat):
    // gui_main hands the device config's `frame_beat` here ONCE, before the
    // loop runs, the parsed word's refreshes (parse_frame_beat,
    // device_config.h); nothing seats it again, so a change is the next
    // launch's.
    static void set_frame_beat(int refreshes);

    // THE PEN'S RETAINED ZOOM ANCHOR (architect 2026-09-27): a zoom seat the
    // S Pen made with its side button held outlives the pen's lift while the
    // button stays held, so the next stroke zooms about the same anchor. The
    // platform owns the pen facts (its
    // button, its range, its contacts) and the GUI owns the seat
    // (TouchNavZoomState, app_state.h); these two members are the whole of
    // the traffic between them.
    //
    // THE QUERY — TRUE ONLY WHILE THE PEN'S OWN LIFT IS BEING DELIVERED WITH
    // ITS SIDE BUTTON HELD (the stroke's last sampled Ctrl bit, pen_ctrl_;
    // the lift itself is unsampled) and no finger landed during the stroke,
    // false at every other moment. GuiInputHandler::end_touch_nav asks it:
    // a one-finger seat standing at that end is RETAINED rather than cleared.
    bool pen_lift_keeps_zoom_anchor() const { return pen_lift_keeps_anchor_; }
    // THE RELEASE HOOK — fired (null-safe) where a retained anchor must die,
    // and this is the inventory (on_motion_event and on_app_cmd, by grep of
    // release_pen_zoom_anchor):
    //   (a) A FINGER'S CONTACT — every finger down, at the contact itself.
    //       A finger landing while the PEN owns a live stroke is an ignored
    //       contact: this still fires (taking a seat an earlier stroke
    //       retained, inert on the live stroke's own), and the stroke is
    //       marked so its lift keeps nothing;
    //   (b) THE PEN LANDING WITHOUT ITS BUTTON (its DOWN, sampled released);
    //   (c) THE SECOND CONSECUTIVE HOVERING SYNC SHOWING THE BUTTON UP, at
    //       any height in the platform's range (pen_report_in_range,
    //       architect 2026-11-23) (the first arms a pending release; the
    //       firmware reports the barrel button released at every range
    //       leave, in its own sync just before the HOVER_EXIT, which drops
    //       the pending — architect 2026-10-31, measured on the raw stream;
    //       the rule and its drops at pen_hover_release_pending_); ON THE
    //       GLASS, THE FIRST REPORT SHOWING IT UP. A HOVER_EXIT, or nothing
    //       at all (out of range), releases nothing (the exit drops a
    //       pending);
    //   (d) THE HARD ENDS — a CANCEL and the activity's pause.
    // The GUI's body (GuiInputHandler::release_pen_zoom_anchor) clears only a
    // RETAINED seat, so a fire that meets a live gesture's seat is inert.
    void set_pen_zoom_anchor_release_hook(std::function<void()> cb);

    // THE TOUCH SLOP, in device pixels — the GUI's scaled press-becomes-drag
    // gate pushed down. Contract, uses, twin-gate invariant and the two-call-site
    // inventory are all at GuiInputCore::set_touch_slop_px, input_core.h.
    void set_touch_slop_px(double px);
    // THE MINIMUM SCALING SPAN, in device pixels, pushed down beside the
    // slop (the contract at GuiInputCore::set_min_scaling_span_px).
    void set_min_scaling_span_px(double px);

    void set_on_tick(TickCallback cb);
    void set_on_pre_paint(PrePaintCallback cb);

    // GuiAsyncRenderer integration. The renderer creates its own eventfd (it
    // owns the lifetime) and registers it here; the run loop's ALooper watch
    // set grows a source for it. On readiness the loop reads the 8-byte
    // counter to clear the fd and then invokes the registered callback.
    void set_worker_completion_fd(int fd, std::function<void()> on_event);

    // The GuiWaveformWorker's completion eventfd; same shape as the async
    // renderer's above.
    void set_waveform_worker_completion_fd(int fd, std::function<void()> on_event);

    // And the GuiHistoryCommitWorker's completion eventfd.
    void set_history_worker_completion_fd(int fd, std::function<void()> on_event);

    // And the FOURTH, the history walk's prefetch worker — the one whose eventfd
    // is a READY signal rather than a completion (the callback DRAINS whatever
    // has queued; the loop's read of the counter is unchanged, the value being
    // the count of nothing the callback needs).
    void set_history_prefetch_completion_fd(int fd,
                                            std::function<void()> on_event);

    // -- THE CAR'S TWO SEAM MEMBERS (architect design 2026-08-28 §3;
    // gui_media.h is the vocabulary) --------------------------------------
    //
    // A head unit's buttons reach the product over Bluetooth as media-button
    // events delivered to whichever app holds an ACTIVE media session, and
    // the head unit's display reads that session's metadata and playback
    // state back. Both are a PLATFORM SERVICE and not a GUI surface — the
    // session object, its callbacks, the audio focus and the thread they all
    // run on are the backend's — so the seam carries exactly two doors: a
    // hook the loop fires for each button the platform received, and a push
    // the GUI makes when what the display should show has changed. THE
    // CONSUMERS ARE TWO (2026-09-17), and main.cpp's hook forks the
    // commands between them on the render player's mode bit: the PLAYER
    // while it stands (GuiRenderPlayer::on_media_command /
    // publish_media_state) and the PROJECT TRANSPORT while it is closed
    // (GuiCarTransport::on_media_command / tick). Each holds the platform for
    // exactly these two calls, and exactly one of them is the live publisher
    // at any moment.
    //
    // THE HOOK IS FIRED ON THE LOOP'S OWN THREAD, one call per command, in
    // arrival order, from the same pass that dispatches the worker
    // completions and before that pass's paint — so a
    // button acts and its frame paints in one pass, and nothing the GUI holds
    // needs a lock. main.cpp installs the hook per project, its body dropping
    // every command under the open's hold, and clears it at the session
    // tail; NOTHING DRAINS THE QUEUE BETWEEN TWO PROJECTS, so a button pressed
    // then waits there and reaches the next set's hook under its open's hold,
    // which drops it. THE STATE PUSH is called from the loop thread only —
    // at the edges the render player inventories while it stands, and, with
    // it closed, from the car transport's per-tick comparator, which calls
    // only when a field changed, so neither owner pushes per tick (the
    // consuming side advances a playing position on its own clock from the
    // last push).
    //
    // THE PRODUCER: the activity's MediaSession (MainActivity.java) receives
    // the head unit's buttons on the UI thread and hands each down through
    // JNI as one command, which the JNI entry queues and signals over this
    // backend's own per-process eventfd (media_command_fd_ below); pump()
    // drains the queue on the glue thread and fires the hook once per
    // command. The push goes the other way up the same bridge, into
    // MainActivity.mediaState, from the glue thread attached to the VM once at
    // init(). The whole mechanism — the queue, the wake, the attach, the
    // method lookup and the three drop rules — is stated at the definitions.
    // THE SESSION STANDS WHILE A PROJECT IS OPEN (architect 2026-09-17): the
    // push carries `session_active` true from the first tick of a project
    // onward — the render player's close pushes no inactive state, and the
    // car transport's tick publishes the project's own transport whenever
    // the player is closed. THE CAR SHOWS WHAT STANDS: a session with no
    // project withdraws it (withdraw_media_state below), and the activity's
    // onDestroy releases it.
    void set_on_media_command(std::function<void(GuiMediaCommand)> cb);
    void publish_media_state(const GuiMediaState& state);
    // THE WITHDRAWAL, ONE INACTIVE PUSH (GuiMediaState's defaults:
    // `session_active` false, the strings empty), made only where the last
    // push this process made said active; nothing where none did, so a
    // launch into a session with no project, which has published nothing,
    // pushes nothing. ITS ONE CALLER is the session with no project, after
    // its hold's release (run_project's tick, main.cpp): the deleted
    // project's lines leave the head unit, the activity's session goes
    // inactive and STOPPED, and the audio focus it holds is abandoned
    // (MainActivity.mediaState's inactive arm).
    void withdraw_media_state();

    // THE SNAPSHOT'S PUSH UP (architect 2026-11-29, the port to real Material
    // 3 components; ui_snapshot.h owns the sections, their numbers and their
    // byte layouts): one section's bytes into MainActivity.publish(int,
    // byte[]), from the loop thread, publish_media_state's shape — the
    // thread's env and a method id looked up once in init(), a local frame
    // per call, a Java exception described, cleared and logged. Its one
    // caller is ui_snapshot_publish, which calls only on a change and then
    // once with the burst's end (kUiBurstEnd, no bytes). With the
    // road absent (a failed attach or lookup, the line logged at init) it
    // drops.
    void publish_ui(int32_t section, std::span<const std::byte> bytes);

    // THE MATERIAL CHROME'S COMMANDS, DOWN (architect 2026-11-29;
    // ui_command.h owns the vocabulary): the hook each command taken off the
    // ordered queue is handed to on the loop thread (deliver_ui_command,
    // ui_command.h). INSTALLED PER PROJECT AND CLEARED AT THE SESSION'S TAIL
    // (main.cpp), as the car's hook is and for its reason: no hook outlives
    // the set it captures. The producer is another thread that keeps
    // producing between two projects; nothing drains the queue in that gap,
    // so a command that lands there waits and meets the next set's open's
    // hold, which drops it.
    void set_on_ui_command(std::function<void(const GuiUiCommand&)> cb);
    void deliver_ui_command(const GuiUiCommand& cmd);

private:
    // The glue's callback tables are C function pointers taking `android_app*`,
    // so dispatch lives in file-static functions that cast `app->userData` to
    // `GuiPlatform*` and call into private member functions. This struct is the
    // friend through which those statics reach the privates.
    friend struct AndroidCallbacks;

    // -- The glue and the window --
    // app_ is the glue's state, adopted at init() from the file-scope pointer
    // android_main parks there (the reason is at that pointer's definition).
    // window_ is BORROWED and never ANativeWindow_acquire()d — the glue owns
    // it between APP_CMD_INIT_WINDOW and APP_CMD_TERM_WINDOW, and a null here
    // means painting is suspended.
    struct android_app*   app_    = nullptr;
    struct ANativeWindow* window_ = nullptr;
    // THE RATE LAST VOTED (vote_panel_rate, its one writer), Hz, 0 before
    // the first vote: the resume's arm re-votes where the panel's top rate
    // now differs from it (g_panel_top_rate_hz, platform_android.cpp, the
    // rule). The loop thread's alone.
    float voted_rate_hz_ = 0.0f;

    // -- Damage accumulator --
    // Set by invalidate_region() at any time; consumed by the next paint pass
    // and cleared once the damaged pixels have been posted. The rect is the
    // GL owner's own (GuiGlRect: x, y, w, h), so present hands the list to it
    // in place.
    using DamageRect = GuiGlRect;
    std::vector<DamageRect> damage_;

    // -- The backbuffer (pattern: ONE persistent surface, not a pool) --
    // Cairo paints into this ARGB32 image surface and present uploads its
    // damaged rects into the GL canvas's texture. THE PERSISTENCE IS WHAT
    // MAKES PARTIAL DAMAGE CORRECT: a frame repaints only its damage, so the
    // surface holds the WHOLE last frame and every upload reads current
    // pixels.
    cairo_surface_t* back_   = nullptr;
    int              back_w_ = 0;
    int              back_h_ = 0;

    // -- THE GL CANVAS (the one canvas road, architect 2026-10-30) --
    // The window goes through EGL / GLES 3.0: the backbuffer above is
    // uploaded into ONE texture by damage rect and the whole frame drawn at
    // every swap (present's head, architect 2026-11-16).
    // The EGL handles are spelled void* (each EGL type is one on this
    // platform) so no EGL header reaches this file. THE DISPLAY, CONFIG,
    // CONTEXT AND PROGRAMS ARE THE PROCESS'S, made at the first adoption and
    // kept until shutdown; THE SURFACE IS THE WINDOW'S (egl_window_ names
    // the window it was made on): made at an adoption of a new window,
    // re-made at an adoption a resize callback asked for (adopt_window's THE
    // FRAME AFTER A RESIZE), destroyed at the window's loss. EVERYTHING GLES AND NEITHER EGL NOR
    // WINDOW — the programs, the texture that follows the backbuffer's size,
    // the canvas list's objects, the upload walk and the frame's draw — is
    // gl_canvas_'s (GuiGlCanvas, gl_canvas.h), the one owner
    // present drives; what stays here is the platform's.
    void*                 egl_display_ = nullptr;
    void*                 egl_config_  = nullptr;
    void*                 egl_context_ = nullptr;
    void*                 egl_surface_ = nullptr;
    struct ANativeWindow* egl_window_  = nullptr;
    // The one-time line naming the driver (adopt_window's road).
    bool                  gl_identity_logged_ = false;
    // THE PRESENTATION TIME'S ENTRY POINT (architect 2026-11-16, the beats;
    // EGL_ANDROID_presentation_time, resolved at the capability line by
    // eglGetProcAddress and spelled void* for this header's no-EGL rule;
    // present casts it to eglext.h's PFNEGLPRESENTATIONTIMEANDROIDPROC).
    // Null where the extension is absent: no frame is stamped.
    void*                 egl_presentation_time_  = nullptr;
    // THE LAST SUCCESSFUL PRESENT, steady-clock ms (platform_monotonic_ms;
    // present's tail, the one writer: every frame that reaches the window
    // posts through it, gated or not, the hold's one frame included); 0
    // before the first. display_keep_alive_due's one reading.
    int64_t               last_present_ms_ = 0;
    GuiGlCanvas           gl_canvas_;
    void ensure_gl_context();
    void ensure_gl_surface();
    void destroy_gl_surface();
    void destroy_gl();
    // The GL canvas's frame (set_canvas_frame): the GUI's one process-wide
    // list (gui_canvas_frame, canvas_sink.h), null until the first frame
    // names it.
    GuiCanvasDrawList* canvas_frame_ = nullptr;

    // -- Window state --
    // THE SURFACE IS THE WINDOW (architect 2026-10-01; the window is
    // CanvasView's surface, architect 2026-11-29): width_/height_ are the
    // size ANativeWindow reports, what the GUI is told the window is and
    // what every rect that crosses the seam is measured in. The chrome's
    // rows stand beside the surface, never over it, and so do the system's
    // bars: the status bar hidden, our status row in its place (a swiped-in
    // one standing over that row for a moment), the bottom bar over the
    // blank band
    // (res/layout/main.xml; MainActivity's class comment), and
    // CanvasView hands its events down in its own
    // coordinates, so this backend reads no content rect and subtracts no
    // inset — the GUI's coordinates are the surface's.
    int  width_  = 0;
    int  height_ = 0;
    // One rect of SURFACE damage, coalesced (invalidate_region's body; the
    // adoption's whole surface).
    void invalidate_surface_rect(int x, int y, int w, int h);
    bool should_exit_ = false;
    // The run-stop request, cleared at the head of every run() (platform.h).
    bool run_stop_requested_ = false;
    // THE OPEN'S PRESENTATION HOLD (platform.h's head): standing from
    // construction — the cold launch's open — and re-armed by every
    // request_run_stop; cleared at the post of the frame release_presentation
    // owes (paint_one_frame's tail), never at the release itself. Its ONE
    // FRAME'S DEBT is armed beside it at the same two points and paid by
    // present_held_frame alone. THE RELEASE OWED:
    // set by release_presentation alone, the hold left standing; it opens
    // the paint's hold gate and the vsync post at pump's tail, and clears
    // with the hold, both bits together, only once that frame's post
    // succeeds — so every open_unseen() gate (main.cpp's hook block) drops
    // input until the release's frame is on the glass (the finished picture,
    // or the open's fade's first frame, canvas_scroll.h's THE FADE).
    // request_run_stop
    // clears it (the next set's hold is its own to release).
    bool presentation_held_ = true;
    bool held_frame_owed_   = true;
    bool release_owed_      = false;
    bool has_initial_configure_ = false;
    // THE ACTIVATION (set_activation_changed_hook's head): the activity's
    // resumed state as last told. Seated by init() from the state the bridge
    // kept (the launched activity resumes before its surface exists, so that
    // RESUME is consumed ahead of init's hook; the reading's reason is at
    // the seat), then moved by each APP_CMD_RESUME / APP_CMD_PAUSE.
    bool window_activated_ = false;
    // THE S PEN IS HOVERING AS THE POINTER (2026-09-25): true between the
    // pen's translated HOVER_ENTER (the core's pointer_enter) — or the pen's
    // lift off an empty glass, which is that enter (pointer_focus_at; the
    // rule at on_motion_event's hover arm, architect 2026-10-07) — and the
    // edge that ends it — HOVER_EXIT (the pen leaving the platform's range,
    // pen_report_in_range), ANY first contact down (the pen's tip or a
    // finger), or the activity's pause, each delivering the core's pointer_leave
    // (end_pen_hover). What
    // makes the doors sequence sanely is that one owner: a hover never
    // overlaps a touch the core is translating (on_motion_event's hover and
    // down arms), so a first down's synthesized entry motion never meets a
    // pointer already "in".
    bool pen_hovering_ = false;
    // THE STANDING CTRL BIT WAS SET BY THE PEN'S BUTTON (set_pen_ctrl's
    // record): true from a sampled pen event reporting the button, while the
    // pen owns what it would steer, until the pen's lift, a cancel, a hover
    // exit, a finger's first down or the activity's pause clears it. The clears read
    // this record rather than the clearing event's own stylus metadata, so a
    // cancel that does not enumerate the pen still drops the bit.
    bool pen_ctrl_ = false;
    // THE PEN IS A CONTACT ON THE GLASS: true from a down whose acting
    // pointer is the pen until its own lift, a cancel or the activity's pause. KEYED ON
    // THE ACTIONS, never on the distance axis (the driver writes distance 0
    // when the pen leaves range, so 0 is not "touching"); read by
    // on_motion_event's sampling (its `hovering_report`) for the one action
    // that can arrive either way, a BUTTON_PRESS / BUTTON_RELEASE.
    bool pen_on_glass_ = false;
    // A FINGER LANDED DURING THE PEN'S LIVE STROKE (release inventory (a) at
    // set_pen_zoom_anchor_release_hook): set at such a finger's down, reset
    // at the pen's first down; the stroke's lift then keeps no anchor.
    bool pen_stroke_shared_ = false;
    // pen_lift_keeps_zoom_anchor's answer: set immediately around the pen's
    // own touch_up and false everywhere else.
    bool pen_lift_keeps_anchor_ = false;
    // THE PEN'S PENDING HOVER RELEASE (release inventory (c) at
    // set_pen_zoom_anchor_release_hook; architect 2026-10-31). THE RULE: a
    // HOVERING pen releases the retained zoom anchor at the SECOND
    // CONSECUTIVE HOVERING SYNC SHOWING THE BUTTON UP. The first such report
    // the pen steers (a HOVER_ENTER / HOVER_MOVE or a hovering
    // BUTTON_RELEASE) arms the pending, stamped with its event time; the
    // next hovering report still showing the button up with a STRICTLY
    // LATER event time fires the release (the reports of one sync share a
    // time, so the deferral is one sync, about 2 ms at the pen's ~480 Hz
    // hover rate, invisible). Anything that breaks the run DROPS it, no
    // release: a HOVER_EXIT (the hover arm), a hovering report showing the
    // button held or one the pen does not steer, every contact report (the
    // pen's DOWN: sampled released it releases at once, (b); sampled held the
    // anchor stands), a CANCEL and the activity's pause. WHY (measured 2026-10-31 on
    // the raw stylus stream, `getevent -lt` on sec_e-pen): the S Pen's
    // firmware reports the barrel button RELEASED the instant the pen leaves
    // sensing range — the hand never let go — in its own sync, the last
    // sampled height still standing, and 0.15 ms later the range leave
    // Android turns into the HOVER_EXIT. That release is in range like every
    // button edge (pen_report_in_range), so the one-sync wait is what carries
    // the rule at EVERY height (architect 2026-11-23): the app reads no
    // height, and none would tell the firmware's release from the hand's (a
    // slow lift's arrives at 101 counts, but a fast one outruns the sampler
    // and leaves from 61-66 counts). The SIGNATURE does tell: the
    // firmware's is followed by the range leave and never by another
    // hovering report with the button up; a real release in reach is
    // followed within ~2 ms by further hover reports showing it up.
    bool    pen_hover_release_pending_ = false;
    // The pending's event time (AMotionEvent_getEventTime, ns).
    int64_t pen_hover_release_time_ns_ = 0;
    std::function<void()> pen_zoom_anchor_release_hook_;

    // THE FLING'S OFFER, PASSED THROUGH (architect 2026-11-29; the rule and
    // the numbers at canvas_scroll.h's head and its GuiFlingOffer): the
    // bridge's fling item (android_bridge_glue.cpp, drained on the loop
    // thread in the ordered queue, immediately ahead of the lift's own
    // event) is handed here and goes on to the GUI's hook as it stands — the
    // lifting pointer's velocity in device px a second, the fling's signed
    // distance in device px and its duration in ms. The platform keeps
    // nothing of it and decides nothing: whether a pan or the barrel's zoom
    // ended at that lift is the GUI's to know
    // (GuiInputHandler::note_fling_offer, end_touch_nav).
    // Installed per project like every other handler; null-safe, so an offer
    // with no hook is dropped. ONE BLOCK, its two doors public beside their
    // member, so the hook's whole surface reads in one place.
public:
    void set_fling_offer_hook(std::function<void(int, int, int)> cb) {
        fling_offer_hook_ = std::move(cb);
    }
    void deliver_fling_offer(int velocity_px_s, int distance_px,
                             int duration_ms) {
        if (fling_offer_hook_)
            fling_offer_hook_(velocity_px_s, distance_px, duration_ms);
    }
private:
    std::function<void(int, int, int)> fling_offer_hook_;

    // THE FIRST on_resize_ FIRE IS OWED RATHER THAN MADE. init() adopts a
    // window that already exists (android_main waits for it), which is BEFORE
    // main.cpp has wired a single hook — so the geometry is taken at once and
    // the CALLBACK is deferred to whichever comes first of the first loop pass
    // and the first paint, by which time every hook is installed
    // (deliver_owed_resize is the one owner). Every later adoption (an
    // APP_CMD_INIT_WINDOW after a TERM) fires it on the spot and never sets
    // this.
    bool initial_resize_owed_ = false;

    // THE DEFERRABLE SOURCES — the timer, the four workers and the car's
    // media eventfd below — recorded by the drain and consumed by the
    // loop pass's tail. They are MEMBERS rather than locals because the drain
    // hands the looper's events back in readiness order while the ORDER THEY
    // ARE ACTED ON IN IS POLICY (stated at pump): a tick and a worker
    // completion that arrive mid-drain are recorded here and dispatched at the
    // pass's tail, after the window-system sources are empty.
    bool timer_fired_ = false;
    bool worker_fired_[4] = {false, false, false, false};
    // The media command source's own readiness flag, the same shape: recorded
    // by the drain, consumed by pump() after the worker completions.
    bool media_fired_ = false;

    // -- THE CAR'S BRIDGE (set_on_media_command / publish_media_state) --
    // DOWN: the JNI entry (Java_com_warptempo_gui_MainActivity_nativeMediaCommand,
    // platform_android.cpp) pushes onto media_queue_ under the file-scope
    // mutex that also guards the sink pointer it reaches this object through,
    // then writes media_command_fd_ — an eventfd this object CREATES in init()
    // and closes in shutdown(), watched on the looper under its own ident for
    // the process's life (unlike the four worker fds, which are per project).
    // pump() swaps the queue out under the same mutex and fires the hook per
    // command on the glue thread, outside the lock.
    int                          media_command_fd_ = -1;
    std::vector<GuiMediaCommand> media_queue_;
    std::function<void(GuiMediaCommand)> on_media_command_;
    // `session_active` OF THE LAST PUSH THAT REACHED THE ACTIVITY
    // (publish_media_state), false before any: withdraw_media_state's test.
    bool media_published_active_ = false;
    // The Material chrome's command hook (set_on_ui_command).
    std::function<void(const GuiUiCommand&)> on_ui_command_;
    // UP: the glue thread's JNIEnv (attached once in init(), detached in
    // shutdown() — a thread that exits attached is a VM abort) and the
    // method ids, looked up once. Null when the attach or the lookup failed,
    // and every push then drops with the line already logged. Spelled as
    // `struct` pointers so no JNI header reaches this file.
    // SIX IDS SHARE THE ONE LOOKUP BLOCK off the one class object, each
    // independent of the others: the car's mediaState, the clipboard's
    // write and read, clipboardSet and clipboardGet (the rule at
    // clipboard_set_text), the share's shareFile (share_file, architect
    // 2026-12-08), the sound's audioOutput (audio_output, architect
    // 2026-12-29), and the snapshot's publish.
    struct _JNIEnv*   jni_env_            = nullptr;
    bool              jni_attached_       = false;
    struct _jmethodID* media_state_method_   = nullptr;
    struct _jmethodID* clipboard_set_method_  = nullptr;
    struct _jmethodID* clipboard_get_method_  = nullptr;
    struct _jmethodID* share_file_method_     = nullptr;
    struct _jmethodID* audio_output_method_   = nullptr;
    // MainActivity.publish(int, byte[]), the snapshot's (publish_ui), looked
    // up in the same block.
    struct _jmethodID* publish_method_        = nullptr;

    // -- Idle-tick timing --
    // The tick: a periodic timerfd (bionic has them), one of the loop's TWO
    // wake sources, the vsync callback below the other (the reason at pump's
    // tail). Its length is derived from the beat's unit, its whole rule at
    // tick_length_ms(); playback_tick_ms_ is the length armed now, the
    // record arm_playback_timer() alone writes.
    int  playback_tick_ms_ = 5;
    int  timerfd_ = -1;
    // THE DISPLAY KEEP-ALIVE'S PERIOD (display_keep_alive_ms), written once
    // by init() from read_display_keep_alive_ms; the measured 200 until then.
    int64_t display_keep_alive_ms_ = 200;

    // -- THE PAINT'S GATE, THE VSYNC CALLBACK --
    // The loop thread's AChoreographer, taken once in init(); the two bits
    // of the gate's state machine, whose whole rule is at pump's tail:
    // vsync_pending_ — a frame callback is posted and has not fired (set at
    // the post, cleared by the callback); vsync_due_ — a callback fired and
    // its frame is not yet painted (set by the callback, cleared at the
    // tail's paint, or there when no damage stands). The callback reaches
    // this object through a file-scope sink, never a `this` in the post
    // (g_vsync_sink, platform_android.cpp, has the reason).
    struct AChoreographer* choreographer_ = nullptr;
    bool vsync_pending_ = false;
    bool vsync_due_     = false;
    // THE BEAT (the device's `frame_beat`; g_frame_beat,
    // platform_android.cpp, the rule): the frame time (CLOCK_MONOTONIC ns)
    // of the vsync that set vsync_due_, and that of the vsync whose frame
    // last presented through the gate (pump's tail its one writer), the
    // next frame waiting one beat after it; 0 = none yet.
    int64_t due_vsync_frame_ns_    = 0;
    int64_t last_painted_vsync_ns_ = 0;
    // THE DUE VSYNC'S TIMELINE (architect 2026-11-16, the presentation
    // times; the rule at presentation_stamp_ns, platform_android.cpp):
    // whether the callback that set vsync_due_ carried a frame timeline,
    // and its E (the preferred timeline's expected presentation time) and P
    // (the real refresh period, the spacing of two timelines of that same
    // callback — a callback holding one timeline carries none and sets the
    // bit false), CLOCK_MONOTONIC ns — written with the due
    // bit by that one callback, read by the present of the frame that vsync
    // invites and by no other. painting_due_vsync_ is that invitation:
    // raised by pump's tail round its gated paint and nowhere else, so a
    // present outside the gate (the open's hold's one frame) reads no
    // timeline and stamps its own time.
    bool    due_vsync_timeline_    = false;
    int64_t due_vsync_expected_ns_ = 0;
    int64_t due_vsync_period_ns_   = 0;
    bool    painting_due_vsync_    = false;

    // -- Async renderer completion fd (owned by GuiAsyncRenderer; this is just
    // a watch handle, not a lifetime claim). -1 when none is registered.
    int  worker_completion_fd_ = -1;
    std::function<void()> on_worker_completion_;

    // Waveform-worker completion fd. Same lifetime story as above.
    int  waveform_worker_completion_fd_ = -1;
    std::function<void()> on_waveform_worker_completion_;

    // Checkpoint-worker completion fd. Same lifetime story again.
    int  history_worker_completion_fd_ = -1;
    std::function<void()> on_history_worker_completion_;

    // History-prefetch ready fd. Same lifetime story again.
    int  history_prefetch_completion_fd_ = -1;
    std::function<void()> on_history_prefetch_ready_;


    // -- THE PORTABLE INPUT POLICY (input_core.h) --
    // Every input event this class decodes is handed to this object in plain
    // units, and every input door on the public surface above forwards to it.
    GuiInputCore input_;

    // -- Callbacks --
    RedrawCallback       on_redraw_;
    ResizeCallback       on_resize_;
    CloseCallback        on_close_;
    // Fired at each window_activated_ EDGE (see set_activation_changed_hook).
    std::function<void()> activation_changed_hook_;
    TickCallback         on_tick_;
    PrePaintCallback     on_pre_paint_;

    // -- Internal helpers --

    // Take the glue's current ANativeWindow as ours: the surface geometry
    // (re-read every time — it is the window, width_'s rule), the backbuffer,
    // the core's surface width, has_initial_configure_, and full damage.
    // `fire_resize` is false for init()'s adoption alone (see
    // initial_resize_owed_) and true everywhere else; `resize_callback` is
    // true for the WINDOW_RESIZED arm's alone, whose adoption re-makes a kept
    // surface (adopt_window's THE FRAME AFTER A RESIZE).
    void adopt_window(bool fire_resize, bool resize_callback);
    // THE WINDOW'S FRAME-RATE VOTE, ITS ONE SEAT (the vote's rule at
    // adopt_window's PIN THE PANEL TO ITS TOP RATE): asks window_ for the
    // panel's top rate as stored now, logs the call's line and remembers the
    // rate in voted_rate_hz_. Called by adopt_window and by the resume's arm
    // (on_app_cmd's APP_CMD_RESUME) where that rate changed; window_ stands
    // at every call.
    void vote_panel_rate();
    void ensure_backbuffer(int w, int h);
    void destroy_backbuffer();
    // `held_frame` is the open's hold's one frame (present_held_frame), the
    // one call the hold's gate lets through (platform.h's head). True iff
    // the frame was presented (the gate's stamp reads it, pump's tail).
    bool paint_one_frame(bool held_frame = false);
    // Upload every rect of damage_ into the GL canvas's texture, draw the
    // whole frame and swap it plain (the definition). THREE ANSWERS, the
    // caller's damage following each (the rule at the call site,
    // paint_one_frame's tail): PRESENTED — the pixels reached the window,
    // the damage is cleared; NOTHING VISIBLE — every damage rect lay off
    // the surface and the change is one the damage describes, so nothing
    // was drawn or swapped and the damage is consumed all the same (architect
    // 2026-11-16); KEPT — nothing reached the window (no
    // window, no backbuffer, no EGL surface, no texture yet, a failed swap)
    // and the damage stays for the next frame.
    enum class PresentOutcome { Presented, NothingVisible, Kept };
    PresentOutcome present();
    // Deliver the owed first on_resize_ if one is owed. THE ONE OWNER, called
    // from pump()'s head and from paint_one_frame's (contract at its
    // definition).
    void deliver_owed_resize();
    // THE TICK (the rule at tick_length_ms, platform_android.cpp): its
    // length from the beat's unit; the arm at that length; the re-arm where
    // the unit may have moved, which acts only when the length changes.
    int  tick_length_ms();
    bool arm_playback_timer();
    void retune_playback_timer();
    // Add one fd to the glue's looper under `ident`; a negative fd is the
    // "nothing registered" answer and is a silent no-op. SEVEN REGISTRATIONS
    // GO THROUGH IT (re-grepped 2026-08-28): the timerfd and the car's media
    // eventfd, both once per PROCESS in init(), and the FOUR worker
    // completion fds, each re-registered per project by its own
    // set_*_worker_completion_fd setter. unwatch_fd is its counterpart at
    // shutdown (a looper holding a closed fd is the one thing teardown must
    // not leave behind).
    void watch_fd(int fd, int ident);
    void unwatch_fd(int fd);
    // Drain the looper into the flag members above. Window-system sources
    // (the glue's cmd pipe and input queue) are processed ON THE SPOT — their
    // process() bodies are the glue's own and deferring one would mean holding
    // an unfinished AInputEvent — while the timer, the four worker fds and the
    // car's media eventfd are only recorded. `timeout_ms` is -1 to block for the first event and 0 to take
    // whatever is already there.
    void drain_looper(int timeout_ms);
    // One pass of the loop body: the blocking drain, then the fixed dispatch
    // order and the paint at the vsync callback (its gate).
    void pump();

    // -- Lifecycle and input handlers (called from the file-static glue hooks) --
    void on_app_cmd(int32_t cmd);
    // Returns 1 when the event was consumed, 0 to let the system have it.
    int32_t on_input_event(struct AInputEvent* event);
    void on_motion_event(struct AInputEvent* event);
    // THE PEN'S SIDE BUTTON THROUGH THE CTRL DOOR — the ctrl bit set to
    // `held`; a no-op when the bit already stands, and a release is a no-op
    // unless the pen set the bit (pen_ctrl_ above). The door's one producer
    // (the contract at GuiInputCore::set_ctrl).
    void set_pen_ctrl(bool held);
    // END A PEN HOVER — the core's pointer_leave (THE POINTER LEAVE'S THREE
    // FIRES, input_core.h), and its frame, iff one stands (pen_hovering_ above).
    void end_pen_hover();
    // THE PEN'S RANGE — whether a pen-carrying event of this masked action
    // reports the pen in the platform's own range (architect 2026-11-23): a
    // pure function of the action, no distance read and no state. One
    // caller, on_motion_event's `pen_in_range`; the per-action table, the
    // range's measured extent and the stream's two facts are at its
    // definition, platform_android.cpp.
    static bool pen_report_in_range(int32_t masked);
    // Fire the release hook (set_pen_zoom_anchor_release_hook), null-safe.
    void release_pen_zoom_anchor();
};
