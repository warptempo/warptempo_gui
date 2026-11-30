package com.warptempo.gui;

import android.content.BroadcastReceiver;
import android.content.ClipData;
import android.content.ClipDescription;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.res.AssetManager;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.media.MediaMetadata;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.os.BatteryManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.PowerManager;
import android.util.Log;
import android.view.Display;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.View;
import android.view.WindowManager;
import androidx.activity.OnBackPressedCallback;
import androidx.appcompat.app.AppCompatActivity;
import com.google.android.material.appbar.MaterialToolbar;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.color.DynamicColors;
import com.google.android.material.snackbar.Snackbar;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;

/**
 * THE ACTIVITY (architect 2026-11-29, the port to real Material 3 components;
 * Package 0, the spike): an androidx.appcompat AppCompatActivity whose layout
 * (res/layout/main.xml) holds a Material top bar, one row of six Material keys
 * and CanvasView, the SurfaceView on which the native library paints the whole
 * old GUI and takes its touches. The library's loop runs on its own thread
 * behind the activity bridge (src/gui/android_bridge_glue.cpp, whose head is
 * THE JNI CONTRACT this class is built from: every native declared below,
 * every upcall, and the ordering and blocking rules). Its body is the bridge's
 * lifecycle half (nativeCreate at onCreate, the window focus, Back,
 * nativeDestroy at onDestroy; the surface's half is CanvasView's); THE
 * SNAPSHOT'S CHROME (publish: the keys, the title, the notices) and the keys'
 * taps back down; the MediaSession that hands the head unit's buttons down to
 * the render player and its state back up (the block at the end of this
 * comment); the system clipboard; and the battery broadcast the old painted
 * title bar still reads.
 *
 * <p>THE SYSTEM'S BARS ARE SHOWN (architect 2026-11-29): the window is laid
 * inside the status bar and the taskbar (targetSdk 34; deps/toolchain/00_env.sh
 * owns the number and says why it stays), the bars wearing the chrome's ground
 * by the theme's own items (res/values/themes.xml). Nothing here hides, sizes
 * or colors a bar; onCreate applies dynamic color, which the theme's bar items
 * then read.
 *
 * <p>TWO TOP-LEVEL CLASSES: this one and CanvasView, the surface's view, whose
 * head says what it forwards (the chrome is views, so the Java side is no
 * longer one class). The MediaSession.Callback, the focus listener and
 * the battery receiver stay inner classes here, each its framework's own
 * listener shape. onDestroy's last act still ENDS THE PROCESS, so every launch
 * is cold (the reason at that act), and onCreate still asks for UNBUFFERED
 * touch and stylus dispatch (the reason at the call). One need is still known
 * and unbuilt: the SAF picker's onActivityResult. The key-repeat cadence stays
 * hard-coded from labwc's numbers in platform_android.cpp because nothing
 * native reports it.
 *
 * <p>THE CAR (architect design 2026-08-28, section 3): the head unit's buttons
 * reach an app over Bluetooth AVRCP as media-button events delivered to
 * whichever app holds an ACTIVE MediaSession, and the head unit's display
 * reads that session's metadata and playback state. This class holds ONE
 * SESSION AT A TIME (createSessionLocked, its one creator, called on the UI
 * thread so the callbacks land there -- by onCreate and again by onStart's
 * rebuild) and releases it in onDestroy; it is ACTIVE FROM THE FIRST TICK OF
 * THE FIRST PROJECT UNTIL THAT onDestroy (architect 2026-09-17), which the
 * native side says through mediaState(...) -- the same push carrying
 * THE CONSOLE'S THREE LINES, the project as the album on both sides of the
 * fork below, and beneath it either the render player's picture (the folder as
 * the artist and the bare name of the playing or highlighted file as the
 * title) or the main window's (the view as the artist and the undo position
 * around the save as the title)
 * (architect 2026-09-12: the Accord lays the album line above the title, dim,
 * and the artist line below it, so the dim top line takes the project, the
 * least important of the three). IT WAS ACTIVE ONLY WHILE THE RENDER PLAYER
 * STOOD until 2026-09-17, the player's close pushing the one inactive state;
 * that push is deleted, because the head unit's buttons now drive the
 * project's own transport whenever the player is closed and a session that
 * went away between plays could not carry them. EACH CALLBACK IS ONE
 * INTEGER DOWN through nativeMediaCommand -- the native side queues it, wakes
 * its own loop and ACTS ON IT DIRECTLY, THE CAR BEING AN INTERFACE OF ITS OWN
 * (architect 2026-09-12): the wheel's three buttons are three acts of the
 * product's own, the native side forking them on whether the render player
 * stands -- ITS toggle between the item and silence and its playlist walk
 * with an up-a-folder exit, or, with it closed, the main window's play/pause
 * (which loops the trim) and UNDO / REDO on the outer two -- and no key is
 * synthesized either way. A BARE PLAY KEY IS NOT THAT TOGGLE ON EITHER SIDE
 * OF THE FORK, THOUGH (architect 2026-09-18): a head unit sends it about a
 * second after the Bluetooth link comes up as its autoplay, so the native
 * side answers it with the audio stream's silent reopen and starts nothing --
 * PAUSE and the undivided PLAY_PAUSE are the toggle instead, which is why
 * onMediaButtonEvent below keeps MEDIA_PLAY a kind of its own rather than
 * folding it into PLAY_PAUSE (the tables are at
 * GuiCarTransport::on_media_command and GuiRenderPlayer::on_media_command on
 * the native side). (Each command pressed one of
 * the player's keys until that day: Space, Home / End, Left / Right, and
 * Page Up / Page Down for the skips before 2026-08-31.) onMediaButtonEvent IS
 * OVERRIDDEN and the keycodes are mapped here, at once, rather than left to
 * the framework's default (the reasons are at the override). Audio focus is
 * REQUESTED when a push says playing and none is held and ABANDONED when a
 * push says inactive or at onDestroy -- and since the session no longer goes
 * inactive while the app runs, the abandon that happens in practice is
 * onDestroy's; a loss pauses whatever is sounding through
 * the same command road ("Android's one imposed interrupt"), a refused
 * request is logged and playback proceeds (the AAudio stream is already
 * running; focus decides who else ducks, not whether we sound).
 *
 * <p>THAT LIFETIME HAS ONE EXCEPTION: THE SESSION STEPS ASIDE WHILE ANOTHER
 * APP HOLDS THE SCREEN (architect 2026-09-18). With this app running behind
 * something else -- his own case is MPV on AirPods -- a pause and then a play
 * on the earbuds started THIS app's loop instead of resuming the app he was
 * watching, because the framework hands the media buttons to the app that is
 * still playing audio and this app's AAudio stream never stops while a project
 * is open. So onStop RELEASES the session -- setActive(false) is not the lever
 * and the machinery, all four links of it, is recorded at that override -- and
 * onStart builds a new one and re-seeds it with the last push. THE GATE IS THE
 * DISPLAY BEING ON, not the wakefulness, and it is deliberately conservative:
 * a wrong KEEP leaves a corner of the earbud bug standing, while a wrong
 * RELEASE takes the head unit away for a whole drive -- in the car this
 * activity is never left and the one lifecycle event of a drive is the cover
 * closing, over a screen that has already gone off. The absence is invisible
 * to the native side: a push that lands while the session is away is CACHED
 * for onStart to re-seed, and its audio-focus arms still run, focus following
 * the sound rather than the session.
 *
 * <p>THIS PHASE IS A MediaSession ALONE, BY RULING: no notification, no
 * foreground service, no background playback, no lock-screen transport. The
 * tablet is a kiosk on a stand -- the window keeps the screen on -- with
 * the app in the foreground and the head unit reading the session over AVRCP,
 * and none of the machinery those would need (a notification's res/ drawable,
 * a service, the FOREGROUND_SERVICE and POST_NOTIFICATIONS permissions) is
 * added to the manifest or the build.
 */
public class MainActivity extends AppCompatActivity {

    private static final String TAG = "warptempo";

    // THE LIBRARY IS LOADED HERE, AND THIS LOAD IS WHAT BINDS EVERY NATIVE
    // BELOW BY NAME (Java_com_warptempo_gui_MainActivity_<name>; the library
    // has no JNI_OnLoad and registers nothing): the activity bridge's natives,
    // nativeMediaCommand and nativeBatteryState. It also starts nothing: the
    // loop's thread is nativeCreate's, from onCreate.
    static {
        System.loadLibrary("warptempo_gui");
    }

    // ---------------------------------------------------------------------
    // THE ACTIVITY BRIDGE'S NATIVES, declared exactly as the JNI contract
    // states them (src/gui/android_bridge_glue.cpp's head, their one
    // statement: what each does, when it blocks). Every one is called ON THE
    // UI THREAD; the static ones are package-private because CanvasView calls
    // the surface and motion natives through this class. THE BLOCKING RULE:
    // the first nativeSurfaceChanged of a surface, nativeSurfaceDestroyed and
    // nativeDestroy wait for the loop, and none is ever called holding a lock
    // an upcall takes (this activity's monitor above all, which mediaState
    // takes on the loop's thread).
    // ---------------------------------------------------------------------

    // ONCE, from onCreate, before anything below: `this` becomes the native
    // side's activity reference, the assets its asset manager, the files
    // directory its internal data path (where the device config, the render
    // cache and the git clone have always lived). Starts the loop's thread.
    private native void nativeCreate(AssetManager assets, String filesDir);
    static native void nativeSurfaceChanged(Surface surface);
    static native void nativeSurfaceDestroyed();
    static native void nativeMotion(MotionEvent event);
    static native void nativeKey(KeyEvent event);
    static native void nativeKeyTap(int index);
    static native void nativeWindowFocus(boolean hasFocus);
    static native void nativeDestroy();

    // ---------------------------------------------------------------------
    // THE SNAPSHOT'S CHROME (src/gui/ui_snapshot.h; the byte layouts are
    // stated at their writers, ui_snapshot.cpp's write_keys, write_title and
    // write_notice, and the decoders below read them exactly).
    // ---------------------------------------------------------------------

    // The section numbers (kUiSectionKeys / Title / Notice) and the spike's key
    // count (kUiSpikeKeyCount): ONE LIST WITH ui_snapshot.h, EDITED IN ONE ACT
    // (the media command table's rule: nothing compiles this file against the
    // header).
    private static final int SECTION_KEYS   = 1;
    private static final int SECTION_TITLE  = 2;
    private static final int SECTION_NOTICE = 3;
    private static final int SECTION_COUNT  = 4;   // the array below, 1-based
    private static final int KEY_COUNT      = 6;
    private static final int KEY_PLAY_STOP  = 0;
    private static final int KEY_FOLLOW     = 3;

    // THE ICON TABLE: the snapshot's icon NAMES (icons.h's kIconNames, the
    // drawing the old painted key wears now) to the Material Symbols drawings
    // under res/drawable/. Each of the six keys can wear only these
    // (redesign_button_icon, app_state.h: Play / Stop's two faces, the other
    // five one each). AN UNKNOWN NAME is one logcat line and the key keeps its
    // drawing.
    private static final String[] ICON_NAMES = {
        "MediaPlaybackStart", "MediaPlaybackStop", "EditUndo", "EditRedo",
        "GoJump", "ZoomIn", "ZoomOut",
    };
    private static final int[] ICON_DRAWABLES = {
        R.drawable.ic_play_arrow, R.drawable.ic_stop, R.drawable.ic_undo,
        R.drawable.ic_redo, R.drawable.ic_my_location_toggle,
        R.drawable.ic_zoom_in, R.drawable.ic_zoom_out,
    };

    // THE NEWEST BLOCK PER SECTION, written by publish on the loop's thread
    // and taken by applySnapshot on the UI thread, under their own small lock
    // (NEVER this activity's monitor, which mediaState takes on the loop's
    // thread and a blocking native's caller must not hold). `applyPosted` is
    // true while one apply is queued on the main Handler, so a burst of
    // publishes costs one pass that applies only the newest of each.
    private final Object publishLock = new Object();
    private final byte[][] pendingSections = new byte[SECTION_COUNT][];
    private boolean applyPosted;
    private final Handler uiHandler = new Handler(Looper.getMainLooper());
    private final Runnable applySnapshot = this::applyPendingSections;

    // The chrome's views (onCreate, from res/layout/main.xml), the key whose
    // drawing each wears now, and the last notice's id (0 before any).
    private MaterialToolbar toolbar;
    private final MaterialButton[] keys = new MaterialButton[KEY_COUNT];
    private final int[] keyDrawables = new int[KEY_COUNT];
    private long lastNoticeId;

    // THE COMMAND TABLE, SHARED WITH THE NATIVE SIDE BY NUMBER: these are
    // GuiMediaCommand::Kind's enumerator values (src/gui/gui_media.h), in that
    // order, 0-based, and MEDIA_KIND_COUNT is its kGuiMediaCommandKindCount.
    // THE TWO TABLES ARE ONE LIST AND ARE EDITED IN ONE ACT -- the numbers are
    // an in-build identity and nothing persists them. THERE IS A PLAY_PAUSE
    // ROW because onMediaButtonEvent below maps the keycodes itself: the
    // undivided toggle key goes down as its own kind and the native side
    // answers it with its own toggle, rather than the framework guessing a
    // direction from the published state. ACTION_PLAY_PAUSE stays declared
    // below all the same -- the routing dispatches a key only for a declared
    // action, and that is true of the override's keys too.
    private static final int MEDIA_PLAY                 = 0;
    private static final int MEDIA_PAUSE                = 1;
    private static final int MEDIA_PLAY_PAUSE           = 2;
    private static final int MEDIA_STOP                 = 3;
    private static final int MEDIA_NEXT                 = 4;
    private static final int MEDIA_PREVIOUS             = 5;
    private static final int MEDIA_FAST_FORWARD         = 6;
    private static final int MEDIA_REWIND               = 7;
    private static final int MEDIA_SEEK_TO              = 8;
    private static final int MEDIA_FOCUS_LOST           = 9;
    private static final int MEDIA_FOCUS_LOST_TRANSIENT = 10;
    private static final int MEDIA_FOCUS_GAINED         = 11;
    private static final int MEDIA_KIND_COUNT           = 12;

    // THE ONE ROAD DOWN (Java_com_warptempo_gui_MainActivity_nativeMediaCommand,
    // src/gui/platform_android.cpp): lock, push, wake. Called on the UI thread
    // by the session's callbacks and the focus listener; safe before the
    // native loop's init and after its shutdown, where the native side drops
    // the command.
    private static native void nativeMediaCommand(int kind, long positionMs);

    // The actions the session declares, always all of them: the framework's
    // default media-button routing dispatches a key only when its action is
    // declared, and the native side decides what each one means.
    private static final long SESSION_ACTIONS =
            PlaybackState.ACTION_PLAY
            | PlaybackState.ACTION_PAUSE
            | PlaybackState.ACTION_PLAY_PAUSE
            | PlaybackState.ACTION_STOP
            | PlaybackState.ACTION_SKIP_TO_NEXT
            | PlaybackState.ACTION_SKIP_TO_PREVIOUS
            | PlaybackState.ACTION_FAST_FORWARD
            | PlaybackState.ACTION_REWIND
            | PlaybackState.ACTION_SEEK_TO;

    // The session and the focus machine. `this` is the one lock: mediaState
    // runs on the native loop's thread while the callbacks, the focus listener
    // and the lifecycle overrides that touch them run on the UI thread.
    private MediaSession      session;
    private AudioManager      audioManager;
    private AudioFocusRequest focusRequest;
    private boolean           focusHeld;
    private boolean           released;

    // THE STEP-ASIDE LATCH: true exactly while there is no session BECAUSE
    // ANOTHER APP HAS THE SCREEN. onStop's gate is its only writer and
    // onStart's rebuild its only clearer, so it is what tells a null `session`
    // apart from the process ending (`released`) and from the moments before
    // onCreate has built one. A push that lands while it stands touches no
    // session and cannot resurrect one: the two creators are onCreate and
    // onStart, both on the UI thread, because a session delivers its callbacks
    // on its creating thread's Looper.
    private boolean steppedAside;

    // THE LAST PUSH, FOR EXACTLY ONE READER: onStart's re-seed, a fresh session
    // carrying no metadata of its own while the native side's publisher pushes
    // only on CHANGE. EVERY push records itself here, including one that lands
    // while the session is away. `playing` is NOT among them and needs no
    // field: it is read for the audio focus alone, the focus arms run on the
    // push itself in either state, and the re-seed asks nothing of it.
    private boolean havePushed;
    private boolean lastActive;
    private String  lastTitle;
    private String  lastArtist;
    private String  lastAlbum;
    private long    lastDurationMs;
    private long    lastPositionMs;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // THE APP FOLLOWS THE TABLET'S SYSTEM PALETTE (architect 2026-11-29:
        // "Number 1, follow"; "yes, Brave does look better"): Material dynamic
        // color, what Brave applies by default. This supersedes his earlier
        // ruling that Material You was "an optional for later". The call
        // overlays the activity's theme with the theme's
        // dynamicColorThemeOverlay (res/values/themes.xml's head says what that
        // replaces and where each tone then comes from); it is a no-op below
        // API 31 (DynamicColors.isDynamicColorAvailable; from API 33 it is
        // always available, so always on the tablet). BEFORE super.onCreate, as
        // Chromium's ChromeBaseAppCompatActivity does: the overlay must be on the
        // theme before setContentView makes the window's decor, which is when
        // the theme's window background and bar colors are read, so their
        // ?attr roles resolve to the system's.
        DynamicColors.applyToActivityIfAvailable(this);
        super.onCreate(savedInstanceState);
        logSystemPalette();
        // THE SCREEN STAYS ON while this window is shown: a window flag, the
        // activity's to set (the native side has no window of its own to flag;
        // the contract's head).
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        // THE CHROME FIRST, then the loop: the loop's thread may publish at
        // once, and the posted apply reads these views.
        setContentView(R.layout.main);
        bindChrome();

        // THE LOOP'S THREAD STARTS HERE (the contract: once, from onCreate,
        // before every other native). The media session and the focus machine
        // below are built after it, which is why that block takes the lock and
        // why mediaState asks whether the focus machine exists yet.
        nativeCreate(getAssets(), getFilesDir().getAbsolutePath());

        // BACK IS THE NATIVE SIDE'S CLOSE REQUEST (the contract's nativeKey):
        // a callback always enabled takes every Back, the key's and the
        // gesture's, and sends it down as a KEYCODE_BACK release, on which
        // on_input_event's BACK arm asks the unsaved-work question or exits.
        // The framework's own handling never runs, so a dirty session is never
        // torn down by the system's default finish.
        getOnBackPressedDispatcher().addCallback(this,
                new OnBackPressedCallback(true) {
                    @Override
                    public void handleOnBackPressed() {
                        nativeKey(new KeyEvent(KeyEvent.ACTION_UP,
                                               KeyEvent.KEYCODE_BACK));
                    }
                });

        // UNBUFFERED TOUCH AND STYLUS DISPATCH (2026-10-14). The window's
        // ViewRootImpl otherwise BATCHES motion: it consumes the queued MOVE
        // samples once per Choreographer vsync, one MotionEvent per vsync with
        // the rest in its history (the S Pen samples every ~2 ms, so five to an
        // event), and that consumption occasionally STALLS three to seven
        // vsyncs, after which ONE event arrives carrying 16 to 37 history
        // samples and the picture jumps by the whole travel. Measured on the
        // tablet under the pen: 30 such holes in 4 min of panning, the native
        // loop idle through every one (no damage, no stall, no failed post) --
        // the pan hitch was this input hole, not app work; flags only made the
        // jump visible, a flag being a landmark on a near-uniform waveform.
        // Unbuffered, every sample comes down as it arrives (2.04 ms apart,
        // history 0): no hole in 2 min of the same panning, and the
        // architect's glass, "no stutter".
        //
        // THE SOURCE OVERLOAD ON THE DECOR VIEW: it sets the ViewRootImpl's
        // unbuffered source mask, which the batching consults, for the whole
        // window and from its first event, where the per-event overload acts
        // only from inside a dispatch already batched; CanvasView's events,
        // which the native side reads, come through that same ViewRootImpl.
        // POSTED, because the request needs the view attached to its
        // ViewRootImpl, which happens after onCreate returns. API 30; minSdk
        // is 30.
        //
        // THE COST: events at the digitizer's own rate (~500/s for the pen)
        // and unresampled, which the native loop absorbs -- since 2026-10-14
        // its paint is gated by the vsync callback (AChoreographer;
        // platform_android.cpp, pump's tail, where the measurement is), one
        // paint per vsync, so the extra events cost a drain and the core's
        // motion coalescing, never an extra frame.
        final View decor = getWindow().getDecorView();
        decor.post(() -> decor.requestUnbufferedDispatch(
                InputDevice.SOURCE_TOUCHSCREEN | InputDevice.SOURCE_STYLUS));

        // THE MEDIA SESSION, through its ONE owner below and on the UI thread,
        // which is why the call is here and not on the native side's road: a
        // session delivers its callbacks on its creating thread's Looper. The
        // lock is taken because nativeCreate above has already started the
        // native loop's thread, and that thread's mediaState is the other
        // writer of every field the owner touches.
        synchronized (this) {
            createSessionLocked();
        }

        // THE BATTERY, for the old painted title bar's legend (still shown
        // inside the canvas in the spike): the registration answers
        // the sticky ACTION_BATTERY_CHANGED intent at once, so the native
        // side's cold answer (level and plug unknown) is replaced within the
        // activity's first moments, and the receiver keeps it current (the
        // block at batteryReceiver). No permission is needed, and no export
        // flag: the action is a protected system broadcast, which a
        // context-registered receiver may take without one.
        final Intent sticky = registerReceiver(batteryReceiver,
                new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
        if (sticky != null) pushBattery(sticky);

        // AUDIO FOCUS: the request carries the attributes the AAudio stream
        // opens with (USAGE_MEDIA / CONTENT_TYPE_MUSIC, playback_aaudio.cpp),
        // so the system ranks this app's sound the way the stream declares
        // it, and the listener is pinned to the MAIN LOOPER explicitly rather
        // than left to the requesting thread's, since the request is made from
        // the native loop's thread (mediaState) and that thread has no Looper.
        // Ducking is left to the framework's default (the system lowers the
        // volume itself for AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK and the listener
        // is not called for it), so a navigation prompt ducks the music rather
        // than pausing it.
        audioManager = (AudioManager) getSystemService(AUDIO_SERVICE);
        focusRequest = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                .setAudioAttributes(new AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_MEDIA)
                        .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                        .build())
                .setOnAudioFocusChangeListener(
                        new FocusListener(), new Handler(Looper.getMainLooper()))
                .build();
    }

    // THE PALETTE PROBE (2026-11-29; one logcat line a name, no picture
    // change): the device's system palette, both the dark and the light set,
    // each line `palette: <name> #RRGGBB` (the alpha appended where it is not
    // opaque), under the app's tag. What it is for: the chrome's ground wears
    // colorSurfaceContainerHigh as the first guess for the tone of Brave's tab
    // strip (24262E measured on the tablet in dark, 2026-11-29; the canvas will
    // wear colorSurface, Brave's toolbar tone 17171A), and these values tell
    // which container role that tone really is on this tablet (High or
    // Highest), and give the numbers should the architect want them. IT LEAVES
    // ONCE THAT IS SETTLED. The names are the android-35 jar's API 34
    // android.R.color.system_* roles; below API 34 none exists and nothing is
    // logged.
    private static final String[] PALETTE_NAMES = {
        "system_surface", "system_surface_dim", "system_surface_bright",
        "system_surface_container_lowest", "system_surface_container_low",
        "system_surface_container", "system_surface_container_high",
        "system_surface_container_highest", "system_on_surface",
        "system_on_surface_variant", "system_outline", "system_outline_variant",
        "system_primary", "system_on_primary", "system_primary_container",
        "system_on_primary_container", "system_secondary",
        "system_secondary_container", "system_on_secondary_container",
        "system_tertiary", "system_tertiary_container", "system_error",
    };
    private static final int[] PALETTE_DARK = {
        android.R.color.system_surface_dark,
        android.R.color.system_surface_dim_dark,
        android.R.color.system_surface_bright_dark,
        android.R.color.system_surface_container_lowest_dark,
        android.R.color.system_surface_container_low_dark,
        android.R.color.system_surface_container_dark,
        android.R.color.system_surface_container_high_dark,
        android.R.color.system_surface_container_highest_dark,
        android.R.color.system_on_surface_dark,
        android.R.color.system_on_surface_variant_dark,
        android.R.color.system_outline_dark,
        android.R.color.system_outline_variant_dark,
        android.R.color.system_primary_dark,
        android.R.color.system_on_primary_dark,
        android.R.color.system_primary_container_dark,
        android.R.color.system_on_primary_container_dark,
        android.R.color.system_secondary_dark,
        android.R.color.system_secondary_container_dark,
        android.R.color.system_on_secondary_container_dark,
        android.R.color.system_tertiary_dark,
        android.R.color.system_tertiary_container_dark,
        android.R.color.system_error_dark,
    };
    private static final int[] PALETTE_LIGHT = {
        android.R.color.system_surface_light,
        android.R.color.system_surface_dim_light,
        android.R.color.system_surface_bright_light,
        android.R.color.system_surface_container_lowest_light,
        android.R.color.system_surface_container_low_light,
        android.R.color.system_surface_container_light,
        android.R.color.system_surface_container_high_light,
        android.R.color.system_surface_container_highest_light,
        android.R.color.system_on_surface_light,
        android.R.color.system_on_surface_variant_light,
        android.R.color.system_outline_light,
        android.R.color.system_outline_variant_light,
        android.R.color.system_primary_light,
        android.R.color.system_on_primary_light,
        android.R.color.system_primary_container_light,
        android.R.color.system_on_primary_container_light,
        android.R.color.system_secondary_light,
        android.R.color.system_secondary_container_light,
        android.R.color.system_on_secondary_container_light,
        android.R.color.system_tertiary_light,
        android.R.color.system_tertiary_container_light,
        android.R.color.system_error_light,
    };

    private void logSystemPalette() {
        if (Build.VERSION.SDK_INT < 34) return;
        for (int pass = 0; pass < 2; ++pass) {
            final String suffix = pass == 0 ? "_dark" : "_light";
            final int[] ids = pass == 0 ? PALETTE_DARK : PALETTE_LIGHT;
            for (int i = 0; i < ids.length; ++i) {
                final int argb = getColor(ids[i]);
                final int alpha = argb >>> 24;
                Log.i(TAG, String.format("palette: %s%s #%06X%s",
                        PALETTE_NAMES[i], suffix, argb & 0xFFFFFF,
                        alpha == 0xFF ? "" : String.format(" alpha %02X", alpha)));
            }
        }
    }

    // THE WINDOW'S FOCUS, handed down as the native side's activation
    // (APP_CMD_GAINED_FOCUS / LOST_FOCUS: exactly NativeActivity's meaning,
    // kept in the spike; the contract's nativeWindowFocus). Does not block.
    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        nativeWindowFocus(hasFocus);
    }

    // THE CHROME'S BINDING (onCreate, after setContentView): the bar, and the
    // six keys in the snapshot's index order, each tap sent down as its index
    // (nativeKeyTap, into the ordered queue, so a key tap and a touch keep
    // their order; the door that refuses a tap on a key last published dead,
    // or made while a contact is on the canvas, is ui_snapshot_key_tap's).
    // EVERY KEY STARTS DISABLED, the truth until the first KEYS section says
    // otherwise. THE BARREL HAS NO CHROME ROAD: a stock button clicks on a tap
    // made with the stylus button held, so each key takes that tap's context
    // click and consumes it, and View then ignores the lift that follows.
    private void bindChrome() {
        toolbar = findViewById(R.id.toolbar);
        final int[] ids = {
            R.id.key_play_stop, R.id.key_undo, R.id.key_redo,
            R.id.key_follow, R.id.key_zoom_in, R.id.key_zoom_out,
        };
        final int[] drawings = {   // as res/layout/main.xml dresses them
            R.drawable.ic_play_arrow, R.drawable.ic_undo, R.drawable.ic_redo,
            R.drawable.ic_my_location_toggle, R.drawable.ic_zoom_in,
            R.drawable.ic_zoom_out,
        };
        for (int i = 0; i < KEY_COUNT; ++i) {
            final int index = i;
            final MaterialButton key = findViewById(ids[i]);
            keys[i] = key;
            keyDrawables[i] = drawings[i];
            key.setEnabled(false);
            key.setOnClickListener(v -> nativeKeyTap(index));
            key.setOnContextClickListener(v -> true);
        }
    }

    // THE SNAPSHOT'S UPCALL (GuiPlatform::publish_ui), ON THE LOOP'S THREAD:
    // one section's bytes, sent only when they changed. It keeps the newest
    // block of the section and posts ONE apply to the main Handler, then
    // returns: it never waits on the UI thread, which may itself be waiting
    // on the loop (the contract's upcall rule). A section the chrome does not
    // know is one logcat line.
    public void publish(int section, byte[] data) {
        if (section < SECTION_KEYS || section >= SECTION_COUNT || data == null) {
            Log.w(TAG, "snapshot: section " + section + " is not the chrome's");
            return;
        }
        synchronized (publishLock) {
            pendingSections[section] = data;
            if (applyPosted) return;
            applyPosted = true;
        }
        uiHandler.post(applySnapshot);
    }

    // THE APPLY, ON THE UI THREAD: every section's newest block taken at once
    // and applied, so a burst of publishes is one pass and an older block of a
    // section is never shown after a newer one.
    private void applyPendingSections() {
        final byte[][] taken = new byte[SECTION_COUNT][];
        synchronized (publishLock) {
            for (int s = 0; s < SECTION_COUNT; ++s) {
                taken[s] = pendingSections[s];
                pendingSections[s] = null;
            }
            applyPosted = false;
        }
        if (taken[SECTION_KEYS] != null)   applyKeys(taken[SECTION_KEYS]);
        if (taken[SECTION_TITLE] != null)  applyTitle(taken[SECTION_TITLE]);
        if (taken[SECTION_NOTICE] != null) applyNotice(taken[SECTION_NOTICE]);
    }

    // A SECTION'S BYTES ARE LITTLE-ENDIAN, a string its UTF-8 bytes after
    // their count in a u32 (ui_snapshot.cpp's encoders). A block that does
    // not decode is a program bug and fails as one (the exception's stack in
    // logcat): both sides are this build's own.
    private static ByteBuffer sectionBuffer(byte[] data) {
        return ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
    }

    private static String readString(ByteBuffer b) {
        final int length = b.getInt();
        final byte[] utf8 = new byte[length];
        b.get(utf8);
        return new String(utf8, StandardCharsets.UTF_8);
    }

    // SECTION 1, KEYS (write_keys): a u32 count, then per key in index order
    // present, enabled and lit (one byte each) and the icon's name. A KEY IS
    // LIVE WHERE IT IS PRESENT AND ENABLED, as the native door gates its tap;
    // a key absent from the old page (hidden in the history view, yielded
    // under a page) shows disabled, never hidden, so the row never relays.
    // FOLLOW's lit byte is its checked state, the one writer of it. Play /
    // Stop's tooltip follows its face: the drawing names the act its next
    // press runs.
    private void applyKeys(byte[] data) {
        final ByteBuffer b = sectionBuffer(data);
        final int count = b.getInt();
        if (count != KEY_COUNT) {
            throw new IllegalStateException("snapshot KEYS carries " + count
                    + " keys; the chrome has " + KEY_COUNT);
        }
        for (int i = 0; i < KEY_COUNT; ++i) {
            final boolean present = b.get() != 0;
            final boolean enabled = b.get() != 0;
            final boolean lit     = b.get() != 0;
            final String  icon    = readString(b);
            final MaterialButton key = keys[i];
            key.setEnabled(present && enabled);
            if (i == KEY_FOLLOW) key.setChecked(lit);
            setKeyIcon(i, icon);
            if (i == KEY_PLAY_STOP) {
                key.setTooltipText("MediaPlaybackStop".equals(icon) ? "Stop"
                                                                    : "Play");
            }
        }
    }

    private void setKeyIcon(int index, String name) {
        for (int k = 0; k < ICON_NAMES.length; ++k) {
            if (!ICON_NAMES[k].equals(name)) continue;
            if (keyDrawables[index] != ICON_DRAWABLES[k]) {
                keys[index].setIconResource(ICON_DRAWABLES[k]);
                keyDrawables[index] = ICON_DRAWABLES[k];
            }
            return;
        }
        Log.w(TAG, "snapshot KEYS: key " + index + " wears '" + name
                + "', which no drawing maps; it keeps its drawing");
    }

    // SECTION 2, TITLE (write_title): the old title bar's run,
    // "<piece> - Warptempo" or "Warptempo", the top bar's title.
    private void applyTitle(byte[] data) {
        toolbar.setTitle(readString(sectionBuffer(data)));
    }

    // SECTION 3, NOTICE (write_notice): the newest standing card's id (0 for
    // none), its standing byte and its words. A SNACKBAR FOR EACH NEW NOTICE,
    // a changed id with words, at the stock LONG duration, while the old
    // painted card still shows inside the canvas (the spike proves the
    // strings crossing, not the replacement). The id is remembered whatever
    // it carries, so a card re-worded in place, which republishes under its
    // own id, raises nothing new.
    private void applyNotice(byte[] data) {
        final ByteBuffer b = sectionBuffer(data);
        final long id = b.getLong();
        b.get();   // the standing byte: the spike's snackbar is one kind
        final String text = readString(b);
        if (id != lastNoticeId && !text.isEmpty()) {
            Snackbar.make(findViewById(R.id.root), text, Snackbar.LENGTH_LONG)
                    .show();
        }
        lastNoticeId = id;
    }

    // THE QUIT'S UPCALL (finish_activity_once, platform_android.cpp; at most
    // once), ON THE LOOP'S THREAD: finish() posted to the UI thread, nothing
    // waited for.
    public void finishFromNative() {
        uiHandler.post(this::finish);
    }

    // THE SESSION'S ONE CREATOR, with TWO callers -- onCreate's and onStart's
    // rebuild after a step-aside -- and both are on the UI thread, which is the
    // whole reason this is a method and not a native-side road: a MediaSession
    // delivers its callbacks on its CREATING thread's Looper, so a session
    // built anywhere else would hand the head unit's buttons to a thread with
    // no Looper to run them on. INACTIVE as it leaves here: the native side's
    // push is what activates it, which on a first create comes on the first
    // tick of the first project and then stands for the app's life (architect
    // 2026-09-17) -- it stayed inactive until the render player stood until
    // that day, and the head unit's buttons reached nothing while the waveform
    // was being edited, which is exactly what changed: they drive the main
    // window's transport now. The state is seeded STOPPED with the full action
    // set so the framework's default media-button routing has actions to
    // dispatch against from the first activation. SPEED 0: nothing is playing,
    // and the speed a state carries is the RATE OF PLAYBACK, off which a
    // controller extrapolates the position from the moment of the push (the
    // rule at mediaState).
    private void createSessionLocked() {
        session = new MediaSession(this, TAG);
        session.setCallback(new TransportCallback());
        session.setPlaybackState(new PlaybackState.Builder()
                .setActions(SESSION_ACTIONS)
                .setState(PlaybackState.STATE_STOPPED, 0L, 0.0f)
                .build());
        session.setActive(false);
    }

    // THE OTHER HALF OF THE STEP-ASIDE: the session comes back when this
    // activity is in front again. A FRESH SESSION CARRIES NO METADATA AND NO
    // STATE OF ITS OWN, and the native side's publisher is a per-tick
    // COMPARATOR that pushes only when a field changes (GuiCarTransport::tick;
    // the render player publishes at the edges of its own display), so without
    // this re-seed the head unit would show nothing at all until something
    // happened to change. It is applied exactly as a push is, through the one
    // publisher below. THE CACHED POSITION IS STALE by however long the step
    // aside lasted; the next change-push corrects it, and the car never reaches
    // this path at all -- the session is not released there (the gate is at
    // onStop).
    @Override
    protected void onStart() {
        super.onStart();
        synchronized (this) {
            if (released || !steppedAside) return;
            steppedAside = false;
            createSessionLocked();
            Log.i(TAG, "onStart rebuilt the media session (cached push "
                    + (havePushed ? "re-seeded)" : "none yet)"));
            if (havePushed) {
                publishToSessionLocked(lastActive, lastTitle, lastArtist,
                                       lastAlbum, lastDurationMs,
                                       lastPositionMs);
            }
        }
    }

    // THE SESSION STEPS ASIDE WHILE ANOTHER APP HOLDS THE SCREEN (architect
    // 2026-09-18). THE SYMPTOM: with this app running behind MPV on AirPods, a
    // pause and then a play on the earbuds started THIS app's loop instead of
    // resuming MPV, "even though the GUI is not focused, and the most recent
    // thing I was using is MPV". Before the car transport drove the project's
    // own playback the same press did nothing at all.
    //
    // THE MECHANISM IS FOUR LINKS, and each one was read rather than assumed
    // (reproduced on the tablet with `dumpsys media_session`, which named
    // `com.warptempo.gui` the media button session while MPV was the resumed
    // activity and paused):
    //   1. OUR AUDIO PLAYER NEVER STOPS. `dumpsys audio` with this activity
    //      STOPPED still reports our AAudio stream `state:started` against
    //      MPV's `state:paused` -- the no-click lifecycle the crackle ruling
    //      keeps, the stream being started at a project's open and stopped only
    //      where it is about to be closed. In the framework's eyes this app is
    //      playing audio at every moment it runs.
    //   2. THE FRAMEWORK PROMOTES THE ONLY APP THAT IS STILL PLAYING.
    //      AudioPlayerStateMonitor keeps its uid list most-recently-started
    //      first and then moves the first uid that is ACTIVELY playing to the
    //      head of it. With MPV paused, that uid is ours.
    //   3. THE SESSION AT THAT UID IS THEN CHOSEN AND ITS ACTIVE FLAG IS NEVER
    //      CONSULTED. MediaSessionStack walks that list and takes the first uid
    //      that HAS a session; the match tests the uid and the playback state
    //      and nothing else, the active-state change only drops a cache, and
    //      the dispatch site sends the button to whatever that walk returned.
    //   4. NOR DOES THE APP SIDE GATE IT: MediaSession's dispatch posts the
    //      button straight to the callback without reading its own active bit.
    // SO setActive(false) CANNOT BE THE LEVER -- an inactive session goes on
    // receiving media buttons. release() is: the record leaves the stack, and a
    // uid with no session is SKIPPED, so the walk falls through to the next
    // app, which is the one the user is watching. Verified on the device: with
    // our session gone the earbud press resumed MPV at its own position.
    //
    // THE AAUDIO STREAM IS NOT A LEVER HERE AND WILL NOT BE MADE ONE (architect
    // 2026-09-18, after verifying this fix on his AirPods Pro): stopping it so
    // the tablet stops reading as a player was proposed and REFUSED -- "I can
    // accept closing the GUI. I prefer that to crackling issues in the car or a
    // wild goose chase for a fix that won't happen" -- the crackle ruling
    // standing. Nor is it needed: with this app in the background and its
    // session released, three earbud presses reached MPV and MPV obeyed all
    // three. WHAT REMAINS IS ANOTHER APP'S CHURN: the tablet's AVRCP layer moves
    // its "active player" between every app holding an active session, and
    // YouTube Music holds one permanently, so a press can land there. CLOSING
    // THIS APP is the accepted answer when the buds misbehave; our own release
    // is honoured within 43 ms of onStop. The diagnosis road costs no build:
    // `dumpsys media_session` (the media-button session and its key-event log),
    // `dumpsys bluetooth_manager`'s AvrcpTargetService section (the controllers,
    // the active-player events, every key the buds sent and where it went) and
    // `dumpsys audio` (which players are started or paused).
    //
    // THE GATE IS THE DISPLAY, NOT THE WAKEFULNESS, AND IT IS CONSERVATIVE BY
    // DESIGN: it steps aside only when BOTH the activity's own display reads
    // STATE_ON AND PowerManager.isInteractive() agrees the screen is up, and
    // EITHER of them saying otherwise KEEPS the session. A wrong KEEP leaves a
    // corner of the earbud bug standing; a wrong RELEASE takes the head unit
    // away for a whole drive -- and his car fact is what makes that the worse
    // failure (2026-09-18): "in the car, I use only the GUI. I shut the cover
    // but I never change apps." WHY isInteractive() CANNOT STAND ALONE: the
    // cover close is ordered, and the DISPLAY goes off long before this
    // override runs while the WAKEFULNESS follows it. Measured from his own
    // cover close with this activity resumed -- `Going to sleep due to
    // cover_close` at .578, `screenTurnedOff()` and the Display-off sleep token
    // (which is what pauses the activity) at .955, `wm_on_paused_called` at
    // .960, `wm_on_stop_called` at 54.003, `Dozing...` at 54.267 -- so at our
    // onStop the display is already off and isInteractive() still reads true. A
    // gate on the wakefulness alone would release the session at every cover
    // close.
    @Override
    protected void onStop() {
        super.onStop();
        synchronized (this) {
            if (released || session == null) return;

            // A NULL DISPLAY IS "WE CANNOT SEE THE SCREEN" and keeps the
            // session, the same answer the conservative gate gives to every
            // other uncertainty.
            final Display display = getDisplay();
            final int displayState = display == null
                    ? Display.STATE_UNKNOWN
                    : display.getState();
            final PowerManager power =
                    (PowerManager) getSystemService(POWER_SERVICE);
            final boolean interactive = power != null && power.isInteractive();
            if (displayState != Display.STATE_ON || !interactive) {
                Log.i(TAG, "onStop keeps the media session (display state "
                        + displayState + ", interactive " + interactive + ")");
                return;
            }

            // THE ONE RESIDUAL CORNER, and it is Android's own answer rather
            // than ours: if this app is in front and the user moves to an app
            // that is playing NOTHING, the released session leaves the
            // framework with no media button session at all, and the next press
            // reaches its last media-button receiver instead. That is what
            // "nobody is playing" means to the framework, and it is what any
            // app that releases its session produces.
            Log.i(TAG, "onStop releases the media session (display state "
                    + displayState + ", interactive " + interactive + ")");
            steppedAside = true;
            session.setActive(false);
            session.release();
            session = null;
            // AUDIO FOCUS IS NOT TOUCHED HERE: the stream is still running and
            // still sounding, and focus follows the sound rather than the
            // session.
        }
    }

    // THE LIFECYCLE OVERRIDE THAT TAKES THE SESSION DOWN FOR GOOD, and it
    // exists for the session: a MediaSession is a system-side object that
    // outlives a released-without-release() activity and keeps its
    // media-button claim, so it is released here. nativeDestroy() FIRST (the
    // contract's own order): it lets go of a surface still held, posts
    // APP_CMD_DESTROY and BLOCKS until the native loop's thread has ended, so
    // by the time it returns no mediaState call can still be in flight and the
    // session may be taken down under the one lock with nothing racing it. It
    // is called holding no lock: the loop may still make an upcall before it
    // answers. THE SESSION MAY ALREADY BE GONE -- a step-aside
    // released it and the process is ending behind another app's screen -- and
    // the null test that has always been here is what covers that; `released`
    // is what stops onStart from ever building another.
    // FOCUS IS ABANDONED HERE AND, IN PRACTICE, ONLY HERE (2026-09-17):
    // the native side's inactive push was what released it at the render
    // player's close, and that push is gone with the session's new lifetime
    // (the session stands for the app's life, the step-aside apart), so this is
    // the abandon a running app always reaches -- which is also why it was
    // already written to cover a process ending with something still sounding.
    // THE BATTERY, THE SECOND JNI ROAD DOWN (architect 2026-10-24): one call
    // per ACTION_BATTERY_CHANGED, the car's road (nativeMediaCommand) rather
    // than a native read up into Java at each refresh, because the broadcast
    // IS the change (the reasoning is at GuiPlatform::battery_status,
    // src/gui/platform_android.h). The native side stores the reading in one
    // atomic word, so the call is safe before the native loop's init and after
    // its shutdown and needs no lock here. `percent` is 0..100, or -1 for a
    // level the intent did not carry (a missing or negative EXTRA_LEVEL, or no
    // usable EXTRA_SCALE); `plugged` is pushBattery's composed answer to
    // "is the cable attached" (the rule at pushBattery) -- 1 attached, 0
    // unplugged, -1 for no answer, which the legend shows as the battery
    // (gui_battery.h's GuiLogoGlyph).
    private static native void nativeBatteryState(boolean present, int percent,
                                                  int plugged);

    // THE PLUGGED ANSWER MEANS THE CABLE IS ATTACHED, NOT THAT CURRENT FLOWS
    // (architect 2026-11-05 night: the glyph is there "to tell me if I've
    // successfully plugged in or not. Sometimes the connection may be weak or
    // the plug may have come loose. So if that little sign is there, it tells
    // me that the plug, I don't need to worry about plugging it in"). THIS IS
    // THE ONE PLACE THE INTENT IS READ, and the answer is composed here:
    //   * EXTRA_PLUGGED > 0 -> 1: Android says a source is attached;
    //   * else Samsung's `online` >= 2 -> 1: the cable is attached while
    //     Android's flag is down;
    //   * else EXTRA_PLUGGED == 0 -> 0: unplugged;
    //   * else -1: neither extra carried, Unknown.
    // EXTRA_PLUGGED ALONE FAILS: One UI's battery protection pauses the
    // charge with the cable in and zeroes it (measured on the tablet
    // 2026-11-05 night: plugged 0, status DISCHARGING, the level falling,
    // for half an hour on the charger). `online` is SAMSUNG'S VENDOR EXTRA on
    // the same sticky intent, the sec_battery cable type (the kernel's power
    // supply online type): 1 none, the battery alone, on every true unplug;
    // >= 2 a cable, measured 3 and 6 during the charger's negotiation and 19
    // and 38 the settled HV / PD types, the whole protection pause included;
    // 0 unknown, read as no answer. Its neighbors charger_type and hv_charger
    // are not the key: they read 0 / false through the negotiation's first
    // seconds while `online` already says 3. A host without the extra falls
    // back to Android's flag alone.
    private void pushBattery(Intent intent) {
        final boolean present =
                intent.getBooleanExtra(BatteryManager.EXTRA_PRESENT, true);
        final int level = intent.getIntExtra(BatteryManager.EXTRA_LEVEL, -1);
        final int scale = intent.getIntExtra(BatteryManager.EXTRA_SCALE, -1);
        final int percent = (level >= 0 && scale > 0) ? level * 100 / scale : -1;
        final int androidPlugged =
                intent.getIntExtra(BatteryManager.EXTRA_PLUGGED, -1);
        final int samsungOnline = intent.getIntExtra("online", -1);
        final int plugged = androidPlugged > 0  ? 1
                          : samsungOnline >= 2  ? 1
                          : androidPlugged == 0 ? 0
                                                : -1;
        nativeBatteryState(present, percent, plugged);
    }

    // THE RECEIVER keeps the reading current for the activity's life:
    // registered in onCreate (whose registration also answers the sticky
    // intent) and unregistered in onDestroy. onReceive runs on the UI thread.
    private final BroadcastReceiver batteryReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            if (intent != null) pushBattery(intent);
        }
    };

    // THE BATTERY RECEIVER IS UNREGISTERED right after the loop has ended
    // (2026-10-24): its pushes touch one native atomic and nothing the
    // session's lock guards, and unregistering a receiver registered in
    // onCreate is the pairing the framework expects.
    @Override
    protected void onDestroy() {
        nativeDestroy();
        unregisterReceiver(batteryReceiver);
        super.onDestroy();
        synchronized (this) {
            released = true;
            if (focusHeld && audioManager != null && focusRequest != null) {
                audioManager.abandonAudioFocusRequest(focusRequest);
                focusHeld = false;
            }
            if (session != null) {
                session.setActive(false);
                session.release();
                session = null;
            }
        }
        // THE PROCESS ENDS WITH THE ACTIVITY (2026-10-07), as this method's
        // last act. Android keeps a process after its activity is destroyed
        // and the next launch makes a new activity in it, which runs the
        // native android_main a second time; every once-per-process state
        // there (the font install answered false and the launch aborted, his
        // "the window flashes and goes away") would meet it. Ending the
        // process here makes every launch cold, whichever road destroyed the
        // activity — Quit and BACK (one route, through the
        // native request_exit), a fatal startup refusal, or the system's own
        // destroy; the whole rule is at android_main's tail
        // (src/gui/platform_android.cpp). IT IS HERE AND NOT AT THAT TAIL
        // because this is the activity's true end: nativeDestroy() above
        // has waited out the native thread, so the GUI's teardown, the
        // bridge's acknowledgements and this method's own release have run, and
        // the framework expects nothing of the process after onDestroy.
        // killProcess (SIGKILL to this pid), NOT System.exit: exit runs the
        // shutdown hooks and then libc's exit(), whose static destructors and
        // atexit handlers in every loaded library would race the threads still
        // running (binder, the renderer, the native log pump) — and there is
        // nothing left for them to do. A diagnostic the native side wrote
        // before its tail had that whole teardown to reach logcat; this line
        // goes to logd directly, so it is the last one the pid writes.
        Log.i(TAG, "onDestroy ends the process; the next launch is cold");
        android.os.Process.killProcess(android.os.Process.myPid());
    }

    // THE ROAD UP (GuiPlatform::publish_media_state, src/gui/platform_android.cpp),
    // called on the native loop's thread whenever what the head
    // unit shows changes -- never per tick: a PLAYING state advances on the
    // head unit's own clock from `positionMs` at speed 1.0, which is what the
    // (state, position, speed) triple means. THE NATIVE SIDE HAS TWO CALLERS
    // (2026-09-17), one live at a time: the render player, which calls at the
    // edges of its own display, and the project transport, which compares its
    // derived state on every tick and calls only when a field changed.
    //
    // METADATA IS THE CONSOLE'S THREE LINES (architect 2026-09-12, from the
    // car): the Accord lays them out as ALBUM above the title, dim, and
    // ARTIST below it, and fills all three whatever is in them, so each says
    // something different -- ALBUM the project's name, the dim top line
    // taking the LEAST important of the three; ARTIST the folder (the
    // playing item's own while it sounds, otherwise the one the listing is
    // in -- or, with the render player closed, THE A/B TAB AND THE VIEW,
    // "A) T+W"), the console's bottom line; TITLE the bare name of the
    // playing file or of the highlighted row -- or, with the player closed,
    // WHERE THE SESSION STANDS IN THE UNDO HISTORY, spelled as a batch cell's
    // basename is ("5_2"). (The first try had it backwards: ARTIST
    // carried the project's name and ALBUM the folder, on the assumption that
    // ARTIST was the top line -- it is the bottom one, and the ruling above
    // swapped the two strings once the layout was seen on the console
    // itself.) DURATION is the length of what is sounding WHEN THERE IS ONE.
    //
    // THE STATE IS A DUMMY AND SAYS PLAYING WHENEVER THE APP IS RUNNING
    // (architect 2026-09-12, from the car, widened 2026-09-17 with the
    // session's lifetime): `active` is the whole fork --
    // inactive is STOPPED, anything else is PLAYING at speed 1.0 -- because a
    // console reads the still-streaming Bluetooth link as playing and
    // OVERRIDES a session that says PAUSED, so its PAUSE stuck every time. The
    // session tells it what it already believes and its one button becomes a
    // plain toggle. `playing` is the TRUE transport bit and is read HERE FOR
    // THE AUDIO FOCUS ALONE. A DURATION OF 0 OR LESS PUTS NO DURATION KEY AT
    // ALL, which is Android's "unknown", AND A LENGTH ARRIVES ONLY WHILE
    // SOMETHING SOUNDS: with nothing sounding under the render player the
    // native side
    // sends a SILENCE TRACK naming the highlighted row at position 0 with the
    // duration unknown, so the console counts up from zero with no length to
    // run into (the rule is at GuiRenderPlayer::publish_media_state), and the
    // PROJECT TRANSPORT sends THE TRIM WINDOW'S LENGTH while its loop is live
    // -- the trim is the whole lap, so the bar here fills through it and
    // refills at each wrap, its clock being the loop's position inside the
    // trim, re-sent at each lap -- and the duration unknown at rest, where a
    // length under a PLAYING state would run this clock into a track end that
    // is not sounding (GuiCarTransport::derive).
    // setActive FOLLOWS THE PUSH, and the push says active for the app's life
    // (architect 2026-09-17): the render player's open and close are the wire
    // changing owners on the native side, not the session coming and going, so
    // the two setActive(false) calls a running app reaches are onDestroy's and
    // the step-aside's at onStop, neither of them a push.
    // A PUSH THAT FINDS NO SESSION -- the step-aside's window -- IS STILL A
    // PUSH: it records itself for onStart's re-seed and runs the focus arms
    // below, and only the session's own setters are skipped.
    // Every setter here is a binder call and is callable from
    // any attached thread; the lock is against onDestroy's release on the UI
    // thread. Focus: requested when a push says playing and none is held;
    // abandoned when a push says inactive -- AN ARM WITH NO PRODUCER WHILE THE
    // APP RUNS since that day, kept because it is the honest pair to the
    // request and because a future inactive push must still let go. SO FOCUS,
    // ONCE GRANTED, IS HELD UNTIL onDestroy ABANDONS IT, unless the system
    // takes it away first (AUDIOFOCUS_LOSS clears focusHeld in the listener
    // below and the next playing push requests again). That is the accepted
    // shape for a kiosk tablet on a stand with this app in the foreground:
    // holding focus across the gaps between plays costs nothing here and
    // keeps the head unit pointed at this session.
    public synchronized void mediaState(boolean active, boolean playing,
                                        String title, String artist,
                                        String album,
                                        long durationMs, long positionMs) {
        if (released) return;

        // EVERY PUSH RECORDS ITSELF, the ones that land while the session has
        // stepped aside included: what onStart re-seeds must be the last
        // picture the native side MEANT, not the last one that reached a
        // session.
        havePushed     = true;
        lastActive     = active;
        lastTitle      = title;
        lastArtist     = artist;
        lastAlbum      = album;
        lastDurationMs = durationMs;
        lastPositionMs = positionMs;

        if (session != null) {
            publishToSessionLocked(active, title, artist, album,
                                   durationMs, positionMs);
        }

        // THE FOCUS ARMS RUN WHETHER OR NOT THERE IS A SESSION, because focus
        // follows THE SOUND and not the session: the AAudio stream goes on
        // sounding through a step-aside, so a push that says playing still asks
        // for focus and an inactive push still lets it go. THE MACHINE IS ASKED
        // FOR RATHER THAN ASSUMED, the same test onDestroy's abandon makes:
        // onCreate builds it BELOW the session and the native loop's thread is
        // already running by then, so a first push can reach here before it
        // exists.
        if (audioManager == null || focusRequest == null) return;

        if (active && playing && !focusHeld) {
            // A REFUSED REQUEST IS LOGGED AND PLAYBACK PROCEEDS: the AAudio
            // stream is already running and focus decides who else ducks,
            // not whether this app sounds. DELAYED is not asked for (the
            // builder's default), so the answer is GRANTED or FAILED.
            final int result = audioManager.requestAudioFocus(focusRequest);
            if (result == AudioManager.AUDIOFOCUS_REQUEST_GRANTED) {
                focusHeld = true;
            } else {
                Log.w(TAG, "audio focus request refused (" + result
                        + "); playing without it");
            }
        } else if (!active && focusHeld) {
            audioManager.abandonAudioFocusRequest(focusRequest);
            focusHeld = false;
        }
    }

    // THE PICTURE'S ONE WRITER ONTO THE SESSION, with TWO callers -- a push
    // above and onStart's re-seed after a step-aside -- so a rebuilt session
    // carries exactly what a push carries and the two can never come to
    // disagree. It touches the session and nothing else: the audio focus is the
    // push's own business (the rule is above) and is no part of re-seeding a
    // display. The caller holds the lock.
    //
    // THE SPEED IS THE RATE OF PLAYBACK, not a constant: a controller
    // EXTRAPOLATES the position from `positionMs` at this speed and the moment
    // of this call. The clock is meant to run whenever the app is running --
    // that is the dummy display's other half -- so the speed is the state's
    // own: 1.0 while active and 0.0 at an inactive push, which no running app
    // makes any more.
    private void publishToSessionLocked(boolean active,
                                       String title, String artist,
                                       String album,
                                       long durationMs, long positionMs) {
        final MediaMetadata.Builder meta = new MediaMetadata.Builder()
                .putString(MediaMetadata.METADATA_KEY_TITLE, title)
                .putString(MediaMetadata.METADATA_KEY_ARTIST, artist)
                .putString(MediaMetadata.METADATA_KEY_ALBUM, album);
        if (durationMs > 0) {
            meta.putLong(MediaMetadata.METADATA_KEY_DURATION, durationMs);
        }
        session.setMetadata(meta.build());

        final int state = active ? PlaybackState.STATE_PLAYING
                                 : PlaybackState.STATE_STOPPED;
        final float speed = active ? 1.0f : 0.0f;
        session.setPlaybackState(new PlaybackState.Builder()
                .setActions(SESSION_ACTIONS)
                .setState(state, positionMs, speed)
                .build());
        session.setActive(active);
    }

    // THE SYSTEM CLIPBOARD'S READ, THE SECOND JNI ROAD UP (architect
    // 2026-09-03, "if it's cheap, let's go ahead and build it"):
    // ClipboardManager is a Java object with no NDK surface, so these two
    // methods are what the native clipboard_get_text calls
    // (src/gui/platform_android.cpp), on the native loop's thread, exactly as
    // mediaState is called. getPrimaryClip and getPrimaryClipDescription are
    // binder calls and are legal from any attached thread; neither needs the
    // UI thread and neither is posted to a Looper.
    //
    // THERE IS NO WRITE (architect 2026-10-29): Android 13 and later show a
    // system "Copied" chip on every setPrimaryClip, which no app can turn
    // off, and he does not want it. The program's copy stays in the native
    // process with a wall-clock stamp, and the paste takes whichever was
    // copied later, that copy or the system clip (clipboardTime is the
    // system side's stamp; the rule at clipboard_set_text's declaration,
    // src/gui/platform_android.h).
    //
    // THE PAYLOAD IS BYTES, NOT A String. JNI's GetStringUTFChars speaks
    // MODIFIED UTF-8 -- a supplementary character as two three-byte surrogate
    // halves, U+0000 as C0 80 -- and the product's text is UTF-8 verbatim and
    // round-trips byte-identically (the text ruling in CLAUDE.md;
    // text_editor::replace_selection is the one incoming filter). So the
    // array crosses raw and the encode happens here, in real UTF-8.
    //
    // NO synchronized, AND THAT IS DELIBERATE: mediaState takes `this`
    // because it touches the session, the focus request and `released`, all
    // shared with the UI thread's onDestroy. These two touch NO field of this
    // object -- the manager is fetched per call (getSystemService is a cached
    // lookup) -- so there is nothing for a lock to protect, and taking `this`
    // would put a clipboard binder call in the way of onDestroy's release.
    private static final byte[] NO_BYTES = new byte[0];

    // THE PASTE'S ONE PAYLOAD BOUND, MIRRORED FROM THE NATIVE SIDE:
    // kClipboardMaxBytes (src/gui/gui_input.h), the number the native read
    // enforces. THE TWO ARE ONE NUMBER AND ARE EDITED IN ONE
    // ACT -- the media command table's rule (gui_media.h) for the same reason
    // it applies there: the APK build compiles this file against no C++
    // header, so no assert can hold them together. The native reader checks
    // the array it is handed as well; this copy is what keeps an oversized
    // clip from being encoded and crossing JNI at all.
    private static final int MAX_CLIPBOARD_BYTES = 1024 * 1024;

    // THE SYSTEM CLIP'S STAMP, ms since the epoch in System.currentTimeMillis'
    // base (ClipDescription.getTimestamp, API 26; minSdk is 30) -- the base
    // the native copy's own stamp is taken in, so the two compare directly.
    // 0 with no clip, no description or a throwable: 0 loses to any copy the
    // program made, which is what an unreadable stamp should do.
    public long clipboardTime() {
        try {
            final ClipboardManager clip =
                    (ClipboardManager) getSystemService(CLIPBOARD_SERVICE);
            if (clip == null) return 0L;
            final ClipDescription desc = clip.getPrimaryClipDescription();
            if (desc == null) return 0L;
            return desc.getTimestamp();
        } catch (Throwable t) {
            Log.w(TAG, "clipboard stamp refused", t);
            return 0L;
        }
    }

    // AN EMPTY ARRAY IS THE EMPTY ANSWER, never null and never an exception:
    // no clip, an empty clip, a first item carrying no text, or a system that
    // withholds the clip all mean "there is nothing to paste", which is the
    // consumed no-op the GUI already handles (the paste's arm,
    // apply_editor_clipboard in src/gui/input_handler.cpp, states the rule).
    // On Android 10 and later
    // getPrimaryClip answers null unless the
    // app has window focus; this one is a foreground kiosk, so the withheld
    // case is the same empty answer rather than a state to detect.
    //
    // getText(), NOT coerceToText(): the paste takes text and nothing else,
    // so a clip whose first item is a URI or an Intent reads as nothing to
    // paste -- and coerceToText would open a ContentResolver on the GUI
    // loop's thread to find that out.
    public byte[] clipboardGet() {
        try {
            final ClipboardManager clip =
                    (ClipboardManager) getSystemService(CLIPBOARD_SERVICE);
            if (clip == null) return NO_BYTES;
            final ClipData data = clip.getPrimaryClip();
            if (data == null || data.getItemCount() == 0) return NO_BYTES;
            final CharSequence text = data.getItemAt(0).getText();
            if (text == null || text.length() == 0) return NO_BYTES;
            // TWO CHECKS, THE CHEAP ONE FIRST: UTF-8 is at least one byte per
            // char, so a char count past the bound cannot encode under it and
            // the encoding is skipped altogether; the encoded array is then
            // measured for the char counts that could go either way. An
            // oversized clip is the same empty answer every other refusal is
            // (the native reader logs the abandonment; this side keeps the
            // bytes out of the process).
            if (text.length() > MAX_CLIPBOARD_BYTES) return NO_BYTES;
            final byte[] utf8 = text.toString().getBytes(StandardCharsets.UTF_8);
            if (utf8.length > MAX_CLIPBOARD_BYTES) return NO_BYTES;
            return utf8;
        } catch (Throwable t) {
            Log.w(TAG, "clipboard read refused", t);
            return NO_BYTES;
        }
    }

    // THE HEAD UNIT'S BUTTONS, one integer each. The transport methods below
    // remain because a controller can call them directly (a system UI, an
    // AVRCP command that arrives as an action rather than as a key), but the
    // MEDIA KEYS DO NOT REACH THEM: onMediaButtonEvent takes them first. Every
    // callback runs on the UI thread (the session's creating Looper).
    private final class TransportCallback extends MediaSession.Callback {
        @Override public void onPlay()           { nativeMediaCommand(MEDIA_PLAY, 0L); }
        @Override public void onPause()          { nativeMediaCommand(MEDIA_PAUSE, 0L); }
        @Override public void onStop()           { nativeMediaCommand(MEDIA_STOP, 0L); }
        @Override public void onSkipToNext()     { nativeMediaCommand(MEDIA_NEXT, 0L); }
        @Override public void onSkipToPrevious() { nativeMediaCommand(MEDIA_PREVIOUS, 0L); }
        @Override public void onFastForward()    { nativeMediaCommand(MEDIA_FAST_FORWARD, 0L); }
        @Override public void onRewind()         { nativeMediaCommand(MEDIA_REWIND, 0L); }
        @Override public void onSeekTo(long pos) { nativeMediaCommand(MEDIA_SEEK_TO, pos); }

        // THE KEYS ARE MAPPED HERE, AT ONCE, AND THE FRAMEWORK'S DEFAULT IS
        // BYPASSED. That default is not this product's behaviour: given a
        // declared ACTION_SKIP_TO_NEXT it HOLDS a KEYCODE_MEDIA_PLAY_PAUSE
        // press for ViewConfiguration.getDoubleTapTimeout() to see whether a
        // second press follows, and turns two quick presses into
        // onSkipToNext. That is a delay between the wheel button and the
        // sound with nothing on screen to explain it, and a double-tap-to-Next
        // gesture nobody ruled -- Next is its own button on the wheel. So the
        // key is read straight off the intent and sent down undivided
        // (MEDIA_PLAY_PAUSE), and the native side answers it with the
        // player's own Space toggle.
        //
        // ACTION_DOWN ONLY. A repeat (a held button) and the matching
        // ACTION_UP are consumed and dropped: every car command is an act at
        // the press, exactly as the product's own hotkeys are, and none of
        // them repeats. A keycode this does not map -- anything that is not a
        // transport key -- goes to super, which is where a controller's own
        // handling still belongs.
        @Override
        public boolean onMediaButtonEvent(Intent intent) {
            // getParcelableExtra(String) is deprecated in the API 35 jar this
            // compiles against; its typed replacement landed in API 33 and
            // the manifest's minSdk is 30, so the deprecated call is the one
            // that runs on every device this ships to. One javac warning is
            // expected.
            @SuppressWarnings("deprecation")
            final KeyEvent key = intent == null
                    ? null
                    : (KeyEvent) intent.getParcelableExtra(Intent.EXTRA_KEY_EVENT);
            if (key == null) return super.onMediaButtonEvent(intent);

            final int kind;
            switch (key.getKeyCode()) {
                case KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE:
                case KeyEvent.KEYCODE_HEADSETHOOK:
                    kind = MEDIA_PLAY_PAUSE;      break;
                case KeyEvent.KEYCODE_MEDIA_PLAY:
                    kind = MEDIA_PLAY;            break;
                case KeyEvent.KEYCODE_MEDIA_PAUSE:
                    kind = MEDIA_PAUSE;           break;
                case KeyEvent.KEYCODE_MEDIA_STOP:
                    kind = MEDIA_STOP;            break;
                case KeyEvent.KEYCODE_MEDIA_NEXT:
                    kind = MEDIA_NEXT;            break;
                case KeyEvent.KEYCODE_MEDIA_PREVIOUS:
                    kind = MEDIA_PREVIOUS;        break;
                case KeyEvent.KEYCODE_MEDIA_FAST_FORWARD:
                    kind = MEDIA_FAST_FORWARD;    break;
                case KeyEvent.KEYCODE_MEDIA_REWIND:
                    kind = MEDIA_REWIND;          break;
                default:
                    return super.onMediaButtonEvent(intent);
            }
            if (key.getAction() == KeyEvent.ACTION_DOWN
                    && key.getRepeatCount() == 0) {
                nativeMediaCommand(kind, 0L);
            }
            return true;
        }
    }

    // THE FOCUS MACHINE'S OTHER HALF: a permanent LOSS releases the hold (the
    // system took it; the next playing push requests again -- and since
    // 2026-09-17 this listener is the only thing that ever clears focusHeld
    // while the app runs, the inactive push that used to abandon it having
    // gone with the session's new lifetime), a transient loss
    // keeps it (GAIN returns it), and each is forwarded so the native side
    // STOPS WHATEVER IS SOUNDING -- the render player's item, or the project's
    // own transport with the player closed, the fork being the native side's;
    // GAIN is forwarded and the native side does nothing with it --
    // NOTHING RECOVERS BY ITSELF, the user presses play.
    //
    // THERE IS NO CAN_DUCK ARM, and its absence is the policy (2026-09-02,
    // the four-tier review's R-18(e)). Ducking is the framework's, as the
    // request above says: with setWillPauseWhenDucked left false the system
    // lowers this app's volume itself and never calls this listener for
    // AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK. The arm that stood here forwarded it
    // as a transient loss, which PAUSES -- the opposite of the stated policy,
    // in a case with no producer. It falls to `default` now, so a framework
    // that ever did deliver it would duck the music rather than stop it, which
    // is what a navigation prompt over this player should do.
    private final class FocusListener
            implements AudioManager.OnAudioFocusChangeListener {
        @Override
        public void onAudioFocusChange(int change) {
            switch (change) {
                case AudioManager.AUDIOFOCUS_LOSS:
                    synchronized (MainActivity.this) { focusHeld = false; }
                    nativeMediaCommand(MEDIA_FOCUS_LOST, 0L);
                    break;
                case AudioManager.AUDIOFOCUS_LOSS_TRANSIENT:
                    nativeMediaCommand(MEDIA_FOCUS_LOST_TRANSIENT, 0L);
                    break;
                case AudioManager.AUDIOFOCUS_GAIN:
                    synchronized (MainActivity.this) { focusHeld = true; }
                    nativeMediaCommand(MEDIA_FOCUS_GAINED, 0L);
                    break;
                default:
                    break;
            }
        }
    }
}
