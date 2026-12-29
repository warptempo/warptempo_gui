package com.warptempo.gui;

import android.animation.ValueAnimator;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.ContentResolver;
import android.content.Intent;
import android.content.res.AssetManager;
import android.database.Cursor;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.media.MediaMetadata;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.os.PowerManager;
import android.provider.OpenableColumns;
import android.util.Log;
import android.view.Display;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewConfiguration;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.WindowMetrics;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.content.FileProvider;
import androidx.core.view.WindowCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.core.view.WindowInsetsControllerCompat;
import com.google.android.material.color.DynamicColors;
import java.io.File;
import java.nio.charset.StandardCharsets;

/**
 * THE ACTIVITY (architect 2026-11-29, the port to real Material 3
 * components): an androidx.appcompat AppCompatActivity whose layout
 * (res/layout/main.xml) holds a top row and a bottom row of Material keys
 * around CanvasView, the SurfaceView on which the native library paints the
 * canvas and takes its touches. The library's loop runs on its own thread
 * behind the activity bridge (src/gui/android_bridge_glue.cpp, whose head is
 * THE JNI CONTRACT this class is built from: every native declared below,
 * every upcall, and the ordering and blocking rules). Its body is the bridge's
 * lifecycle half (nativeCreate at onCreate, the activation at onResume and
 * onPause, the close request where stock Back would finish the activity
 * (finish), nativeDestroy at onDestroy; the surface's half is
 * CanvasView's); THE MATERIAL CHROME'S ONE REGISTRATION SITE (surfaces(): the
 * snapshot's upcall is handed whole to the hub, UiHub, whose class comment is
 * the surfaces' contract, and none of the chrome lives in this class's body);
 * the MediaSession that hands the head unit's buttons down to the render
 * player and its state back up (the block at the end of this comment); the
 * system clipboard; THE SHARE SHEET (architect 2026-12-08: the render
 * player's Share hands an archived render to it, shareFile); THE SOUND'S
 * OUTPUT (architect 2026-12-29: what the stream was opened onto,
 * audioOutput, AudioOutputs); and THE FILE
 * OFFER'S READ (architect 2026-12-08: a WAV
 * or a score's zip opened with the app or shared to it, the manifest's two
 * filters; takeOffer,
 * from onCreate and onNewIntent, hands its descriptor down).
 *
 * <p>THE STATUS BAR IS HIDDEN AND THE BOTTOM BAR SHOWS (architect
 * 2026-12-08 and 2026-12-10, after his own hand on the measurement's four
 * states: "Yes, the reasoning for removing the status bar. Makes sense, and
 * I agree with it."; "I do intend to leave the taskbar turned on, meaning
 * it'll be all the app icons there at the bottom. That'll make all the
 * other pages feel more coherent. Right now they feel like they all have a
 * gap. Not so much the main page, but all the other ones."): this
 * activity's window hides the system's status bar, our own status row
 * standing in its place, and shows the system's navigation bar (on this
 * tablet the taskbar, his own system setting, which he keeps on) over the
 * blank band (seatSystemBars, at onCreate and again at every focus gain,
 * the window's own request restated). THE MEASURED REASON (2026-12-10;
 * docs/engineering/android_notes.md §18.11 holds every count and the
 * instrument): ON THIS TABLET THE STATUS BAR IS THE ONE SYSTEM LAYER THE
 * COMPOSITOR DRAWS ON THE GPU, behind the canvas's lit frame, whenever it
 * shows (cached while it stands still, composed afresh when it changes:
 * the battery's number, the system's location privacy indicator about
 * every five minutes, a burst of late frames at the whole piece); THE
 * BOTTOM BAR COMPOSES NOTHING ON THE GPU (taskbar or the three buttons).
 * Late frames of about 1,110 a run (Magnify lit, the whole piece, 45
 * frames a second): neither bar shown 5, 5, 3; the bottom bar alone shown
 * 4, 4, 3; both shown 5, 16, 3, 3, 15, 3, 3. THE DECOR FITS NO SYSTEM
 * WINDOW (WindowCompat.setDecorFitsSystemWindows(window, false), before
 * setContentView): the page is laid over the whole window whether a bar
 * shows or not, so a bar shown or swiped in moves nothing of the page
 * (res/layout/main.xml's head: the page never relays the canvas); no view
 * of the layout takes an inset, and the page's two system heights are read
 * once (seatPage, below). THE BLANK BAND IS THE BOTTOM BAR'S GROUND: the
 * band is as tall as the bar (seatPage) and the bar stands exactly in its
 * place, its own ground transparent over the band's, colorSurface on the
 * main page (seen on the tablet 2026-12-10). The window's bar colors stay
 * the theme's own items (res/values/themes.xml's
 * Base.Theme.Warptempo.Window, which says which window's bars wear which
 * role). Nothing here names a color: the manifest's theme is Google's own
 * default scheme, the fallback; onCreate lays the tablet's own palette over
 * it, by Material dynamic color (the theme's head says who wins where).
 * THE SAME UNDER EVERY FULL-SCREEN PAGE AND EVERY DIALOG (architect
 * 2026-12-09 and 2026-12-10): the status bar stays hidden and the bottom
 * bar stands, over the page's own blank band (PageShell's THE WINDOW), by
 * the platform's rule THE DIALOGS OVER THE MAIN PAGE AND OVER A PAGE cite
 * below (targetSdk 34; deps/toolchain/00_env.sh owns the number and says
 * why it stays).
 *
 * <p>THE SWIPE-IN IS THE PLATFORM'S TRANSIENT STATUS BAR (architect
 * 2026-12-08: "make sure there's no transparency"; "if I pull down ... I'm
 * going to have two top bars"; the planner's decision, his to correct,
 * 2026-12-08: THE FRAME OUTRANKS THE STRIP'S OPACITY). The bars' behavior
 * is BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE (seatSystemBars): a swipe at the
 * top edge shows the status bar for a moment over the page, this window's
 * requested visibility staying hidden, and THE SYSTEM HIDES IT AGAIN BY
 * ITSELF after a few seconds; no code of ours runs at either edge, and
 * nothing of the page moves. The bottom bar is not transient: it stands.
 * WHAT THE SWIPE SHOWS (seen on the tablet, 2026-12-08): the system's
 * status bar comes in OVER OUR STATUS ROW, ON THE SAME PIXELS (StatusRow's
 * class comment: the row is laid to the real bar's pixels), so THE TWO
 * READ AS ONE BAR, the system's clock, date and battery on ours, its Wi-Fi
 * glyph and its task handle beside them. Its strip is the system's own
 * translucent scrim over our row's seat, which holds nothing else, so
 * nothing of the page shows through it. NOT THE CONTROLLER'S DEFAULT
 * BEHAVIOR (BEHAVIOR_DEFAULT, under which a swipe shows the bar for real
 * and the decor draws an opaque strip under it): under it One UI shows ITS
 * TASK HANDLE (the layer "Caption of Task", the pill at the screen's top
 * center) AT EVERY TOUCH on the app, and SurfaceFlinger composes that
 * layer on the GPU behind the canvas's 19 ms lit frame, the very
 * composition the status bar is hidden to remove. Measured (Magnify lit,
 * the whole piece, three slow pans a run, 45 frames a second; 2026-12-08):
 * under the default behavior 26 and 34 frames late of about 967, about 118
 * a run composed on the GPU; under the transient behavior 3, 2 and 2 late
 * of about 981 in three runs of the built page, none composed on the GPU;
 * and again 2026-12-10, both bars shown under the task handle's setting,
 * 55 late of about 1,110 (android_notes.md §18.11).
 * - THE DIALOGS OVER THE MAIN PAGE AND OVER A PAGE (a question and the
 *   progress page, ModalSurface; an editor, EditorSurface; a failure's
 *   dialog, NoticeSurface; the value list over the settings page,
 *   PickerSettingsSurface) AND THE PAGES THEMSELVES NEED NOTHING: THE
 *   PLATFORM KEEPS THE STATUS BAR HIDDEN UNDER THEM, under either behavior,
 *   the rule reading the windows' requested visibility. Read at
 *   AOSP android-15.0.0_r1 (2026-12-08), InsetsPolicy.getStatusControlTarget
 *   and getNavControlTarget alike: where the focused window cannot be the
 *   top full-screen opaque window (canBeTopFullscreenOpaqueWindow: an
 *   application window whose layout is MATCH_PARENT both ways at 0, 0 —
 *   WindowManager.LayoutParams.isFullscreen — not fully transparent, not in
 *   multi-window) and the top full-screen app window hides the bar
 *   (DisplayPolicy.topAppHidesSystemBar: its requested visibility says
 *   hidden), and the notification shade cannot take keys, the bar's control
 *   goes to that top window, the comment reading: "Non-fullscreen focused
 *   window should not break the state that the top-fullscreen-app window
 *   hides status bar, unless the notification shade can receive keys." (the
 *   navigation bar's twin says "hides navigation bar"). Our dialogs are
 *   MaterialAlertDialogBuilder's, floating, so PhoneWindow.generateLayout
 *   lays them WRAP_CONTENT (MaterialAlertDialogBuilder.create sets no layout;
 *   Material Components 1.14.0, read): none can be the top full-screen
 *   window. NOR CAN A PAGE'S WINDOW: PageShell lays it the full width but
 *   a set height, the screen's less the status row's, at the screen's
 *   bottom (PageShell's THE WINDOW; architect 2026-12-09), so its layout is
 *   not MATCH_PARENT both ways at 0, 0. NOR CAN A MENU'S (MainPageSurface's
 *   THE TWO MENUS): a popup's window is a panel over this one, no
 *   application window (by the same reading; not yet seen on the tablet). So
 *   over the main page, under a page, a menu
 *   and under a dialog over a page alike, THIS window, the one top
 *   full-screen app window, keeps the status bar's control and its hidden
 *   status bar, and the transient swipe-in is its behavior (THE SWIPE-IN).
 *   THE NAVIGATION BAR, which this window does not hide, fails the same
 *   rule's condition (topAppHidesSystemBar), so its control is the focused
 *   window's own, a page's or a dialog's, whose request is the default,
 *   shown: no page, dialog or menu calls an insets controller; seen on the tablet
 *   2026-12-10 (under Settings, under Projects and the render player, under
 *   the value list over Settings, under an editor over the main page with
 *   the system's keyboard up, the status bar hidden and the system's
 *   navigation row under the keyboard, and in the history view). It stands over the blank band, our
 *   ground, the main page's or a page's own (layout/page_shell.xml's THE
 *   BLANK BAND), as it does while the soft keyboard shows (the platform
 *   forces it shown then in any case).
 * - A SWIPE WHILE A DIALOG OR A PAGE STANDS shows the transient status bar
 *   as over the bare main page, over our status row — a transient bar's
 *   control is the platform's own transient target's under any focused
 *   window, the window that had it keeping a fake one (the same file,
 *   updateBarControlTarget and getStatusControlTarget's transient test,
 *   which stands before the rule above; read 2026-12-08) — and the system
 *   hides it again as ever. SEEN UNDER A PAGE (2026-12-10, Settings: a swipe
 *   at the top edge shows the transient status bar over our status row, the
 *   system hides it again by itself, the bottom bar standing). UNDER A
 *   FLOATING DIALOG (an editor over the main page) NOT SEEN: an injected
 *   swipe's lift lands outside the dialog and cancels it, the injected
 *   gesture's own doing; the platform reading above stands as read.
 *
 * <p>THE PAGE IS SEATED ONCE, BEFORE ITS FIRST LAYOUT (seatPage, from
 * onCreate after the layout is inflated; architect 2026-12-08: "we keep the
 * dimensions that we had before we started this whole arc, when we just
 * still allow the top status bar and the bottom toolbar to show up"): THE
 * PAGE IS LAID WHERE THE SYSTEM WOULD LAY IT WITH ITS BARS SHOWING, the
 * status row taking the system status bar's height and the blank band at
 * the page's foot the system navigation bar's (the taskbar on this
 * tablet), both read from the platform ignoring the bars' visibility, no
 * number of ours; the canvas takes all the room between the rows
 * (res/layout/main.xml's head, THE PAGE IS LAID WHERE THE SYSTEM WOULD LAY
 * IT, owns the lay). WITH THE TWO HEIGHTS THE SYSTEM'S OWN, THE TASKBAR
 * STANDS EXACTLY IN THE BLANK BAND AND A SWIPED-IN STATUS BAR EXACTLY OVER
 * OUR STATUS ROW, "without laying anything over our app" (architect
 * 2026-12-08). A change of the navigation mode is the next launch's: nothing
 * here reads the heights again, and the canvas is never relaid after its
 * first layout; a change of the Screen zoom IS a launch (onCreate's note at
 * nativeDisplayDensity). THE
 * SAME READ SEATS EVERY PAGE (architect 2026-12-09; seatPage): its window
 * below the status row, its blank band the navigation bar's height, so a
 * page's rows stand where the system would lay them, the bottom bar in its
 * band, and the status row is the one status row under every screen.
 *
 * <p>THE CLASSES BESIDE THIS ONE: CanvasView, the surface's view, whose head
 * says what it forwards; CanvasScheme, the canvas's colors' one sender; and
 * the chrome's own (UiHub, UiModels, UiCommands, UiKeys, UiSurface, HoverLayer
 * and one class a surface, PresetsBpmRows beside its own; PageShell, the
 * pages' one shell, with PageBarLift, and ScrubFoot, the scrub's foot row,
 * beside the pages); and StatusRow, the status row of ours at the page's
 * top (the clock, the date, the battery), which is no surface and crosses
 * nothing of the contract. The MediaSession.Callback and
 * the focus listener stay inner classes here, each its framework's own
 * listener shape. onDestroy's last act still ENDS THE PROCESS, so every launch
 * is cold (the reason at that act), and onCreate still asks for UNBUFFERED
 * touch and stylus dispatch (the reason at the call). One need is still known
 * and unbuilt: the SAF picker's onActivityResult.
 *
 * <p>THE CAR (architect design 2026-08-28, section 3): the head unit's buttons
 * reach an app over Bluetooth AVRCP as media-button events delivered to
 * whichever app holds an ACTIVE MediaSession, and the head unit's display
 * reads that session's metadata and playback state. This class holds ONE
 * SESSION AT A TIME (createSessionLocked, its one creator, called on the UI
 * thread so the callbacks land there -- by onCreate and again by onStart's
 * rebuild) and releases it in onDestroy; it is ACTIVE FROM THE FIRST TICK OF
 * A PROJECT WHILE ONE IS OPEN (architect 2026-09-17), and a native session
 * with no project that follows one pushes it inactive once (the planner's
 * ruling 2026-12-09: the car shows what stands; GuiPlatform::
 * withdraw_media_state), which the
 * native side says through mediaState(...) -- the same push carrying
 * THE CONSOLE'S THREE LINES, the project as the album on both sides of the
 * fork below, and beneath it either the render player's picture (the folder as
 * the artist and the bare name of the playing or highlighted file as the
 * title) or the main window's (the view as the artist and the undo position
 * around the save as the title)
 * (architect 2026-09-12: the Accord lays the album line above the title, dim,
 * and the artist line below it, so the dim top line takes the project, the
 * least important of the three). The session stays active with the render
 * player closed because the head unit's buttons drive the project's own
 * transport whenever the player is closed, and a session that went away
 * between plays could not carry them. EACH CALLBACK IS ONE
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
 * the native side). onMediaButtonEvent IS
 * OVERRIDDEN and the keycodes are mapped here, at once, rather than left to
 * the framework's default (the reasons are at the override). Audio focus is
 * REQUESTED when a push says playing and none is held and ABANDONED when a
 * push says inactive (the withdrawal, with no project open) or at onDestroy;
 * a loss pauses whatever is sounding through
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
    // nativeMediaCommand and nativeFileOffer. It also starts nothing: the
    // loop's thread is nativeCreate's, from onCreate.
    static {
        System.loadLibrary("warptempo_gui");
    }

    // ---------------------------------------------------------------------
    // THE ACTIVITY BRIDGE'S NATIVES, declared exactly as the JNI contract
    // states them (src/gui/android_bridge_glue.cpp's head, their one
    // statement: what each does, when it blocks). Every one is called ON THE
    // UI THREAD; the static ones are package-private because CanvasView calls
    // the surface, motion and fling natives through this class. THE BLOCKING RULE:
    // the first nativeSurfaceChanged of a surface, nativeSurfaceDestroyed and
    // nativeDestroy wait for the loop, and none is ever called holding a lock
    // an upcall takes (this activity's monitor above all, which mediaState
    // takes on the loop's thread).
    // ---------------------------------------------------------------------

    // THE CANVAS'S COLORS (CanvasScheme.send, from onCreate ONCE, before
    // nativeCreate): the theme's color roles in src/gui/gui_theme.h's
    // GuiSchemeRole order, the hover's, the press's and the drag's
    // state-layer opacities, the disabled state's container and content opacities, the
    // scrim's opacity, the theme's fast spatial spring, its damping ratio
    // and its stiffness, the theme's default spatial spring, its damping
    // ratio and its stiffness, the text highlight's opacity, the
    // fade-through's threshold, and the theme's slow effects spring, its
    // damping ratio and its stiffness (src/gui/gui_theme.h's
    // GuiCanvasScheme; the canvas's fade).
    static native void nativeCanvasScheme(int[] roles, float hoverOpacity,
                                          float pressedOpacity,
                                          float draggedOpacity,
                                          float disabledContainerOpacity,
                                          float disabledContentOpacity,
                                          float scrimOpacity,
                                          float springDamping,
                                          float springStiffness,
                                          float defaultSpringDamping,
                                          float defaultSpringStiffness,
                                          float highlightOpacity,
                                          float fadeThroughThreshold,
                                          float slowEffectsDamping,
                                          float slowEffectsStiffness);
    // THE GUI'S SCALE (from onCreate ONCE, before nativeCreate): the
    // display's density, device px per dp; one dp is the canvas's unit
    // (src/gui/render.h's GUI scale block, the rule's owner).
    static native void nativeDisplayDensity(float density);
    // THE PANEL'S TOP RATE (from onCreate, before nativeCreate, and again at
    // every onResume, before nativeActivityResumed): the
    // highest refresh rate of the display's modes at the current mode's
    // resolution, Hz, the number the window's frame-rate vote asks
    // (panelTopRate below; src/gui/platform_android.cpp's g_panel_top_rate_hz,
    // the rule's owner).
    static native void nativePanelTopRate(float hz);
    // THE CANVAS'S GESTURE NUMBERS (from onCreate ONCE, before nativeCreate):
    // the activity's touch slop and double-tap slop in device px as the
    // platform scaled them, the double-tap timeout in ms, the minimum
    // scaling span in device px, the long-press timeout in ms, and the
    // key-repeat period in ms, the pace of a held key's run on the canvas
    // (src/gui/platform_gestures.h, the rule's owner; UiKeys.Repeat reads
    // the same call at each run's start).
    static native void nativeViewConfiguration(int touchSlopPx,
                                               int doubleTapSlopPx,
                                               int doubleTapTimeoutMs,
                                               int minScalingSpanPx,
                                               int longPressTimeoutMs,
                                               int keyRepeatDelayMs);
    // ONCE, from onCreate, after nativeCanvasScheme, nativeDisplayDensity,
    // nativePanelTopRate and nativeViewConfiguration and before every native
    // below: `this`
    // becomes the native side's activity reference, the assets its asset manager, the files
    // directory its internal data path (where the device config, the render
    // cache and the git clone have always lived). Starts the loop's thread.
    private native void nativeCreate(AssetManager assets, String filesDir);
    static native void nativeSurfaceChanged(Surface surface);
    static native void nativeSurfaceDestroyed();
    static native void nativeMotion(MotionEvent event);
    // THE LIFT'S FLING (CanvasView.offerFling, immediately before the lift's
    // own nativeMotion): the velocity in px a second, the fling's signed
    // distance in px and its duration in ms.
    static native void nativeFling(int velocityX, int distanceX, int durationMs);
    // THE SYSTEM'S ANIMATIONS (onResume's call; the rule at
    // src/gui/scroll_physics.h's gui_set_animators_enabled).
    static native void nativeAnimatorsEnabled(boolean enabled);
    static native void nativeKey(KeyEvent event);
    static native void nativeActivityResumed(boolean resumed);
    static native void nativeDestroy();

    // ---------------------------------------------------------------------
    // THE MATERIAL CHROME (architect 2026-11-29). THE HUB (UiHub) takes the
    // snapshot's upcall and hands each section's model to the surfaces; its
    // class comment is their whole contract. Built in onCreate once the
    // layout is inflated, BEFORE the loop's thread starts, since that thread
    // may publish at once (volatile: written on the UI thread, read by the
    // loop's). `uiHandler` is the UI thread's, for the quit's upcall.
    // ---------------------------------------------------------------------
    private volatile UiHub hub;
    private final Handler uiHandler = new Handler(Looper.getMainLooper());
    // THE STATUS ROW (StatusRow; nothing of it crosses the contract), made in
    // onCreate, started at onStart and stopped at onStop.
    private StatusRow statusRow;

    // THE SURFACES, THE CHROME'S ONE REGISTRATION SITE: ONE LINE A SURFACE,
    // each a class of its own (UiSurface) with its own layout files. Each is
    // attached once, in this order, after the layout is inflated and before
    // the loop's thread starts.
    private static UiSurface[] surfaces() {
        return new UiSurface[] {
            new MainPageSurface(),
            new NoticeSurface(),
            new ModalSurface(),
            new PickerSettingsSurface(),
            new PlayerSurface(),
            new ScoreSurface(),
            new EditorSurface(),
            new PresetsBpmSurface(),
        };
    }

    // THE COMMAND TABLE, SHARED WITH THE NATIVE SIDE BY NUMBER: these are
    // GuiMediaCommand::Kind's enumerator values (src/gui/gui_media.h), in that
    // order, 0-based; the count is the native side's alone
    // (kGuiMediaCommandKindCount, its JNI entry's gate). THE TWO TABLES ARE
    // ONE LIST AND ARE EDITED IN ONE ACT -- the numbers are an in-build
    // identity and nothing persists them. THERE IS A PLAY_PAUSE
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

    // A FILE OPENED WITH, OR SENT TO, THE APP (architect 2026-12-08; the
    // contract's nativeFileOffer, src/gui/android_bridge_glue.cpp's head;
    // src/gui/file_drop.h's head owns the road): the offer's kind and a
    // descriptor this class opened and detached, the native side's to close
    // from here, or FILE_NO_FD where the file would not open (architect
    // 2026-12-08: the offer still crosses, and the native side tells it on
    // screen; takeOffer), and THE FILE'S OWN NAME (architect 2026-12-09;
    // offeredName), UTF-8 bytes or null (bytes, never a String, the
    // clipboard's rule below). Called on the UI thread by takeOffer alone; it
    // posts to the offer's one slot and returns.
    private static native void nativeFileOffer(int kind, int fd, byte[] name);
    // THE OFFER WITH NO DESCRIPTOR: a file of a kind the app takes that
    // would not open (takeOffer).
    private static final int FILE_NO_FD = -1;
    // THE KIND TABLE, SHARED WITH THE NATIVE SIDE BY NUMBER: GuiFileOfferKind's
    // enumerator values (src/gui/file_drop.h), in that order, 0-based; the
    // count is the native side's alone (kGuiFileOfferKindCount, its JNI
    // entry's gate). THE TWO TABLES ARE ONE LIST AND ARE EDITED IN ONE ACT
    // (the media table's rule, below); nothing persists the numbers.
    private static final int FILE_KIND_WAV       = 0;
    private static final int FILE_KIND_SCORE_ZIP = 1;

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
        // THE APP'S EXTERNAL FILES FOLDER IS ASKED FOR, ONCE, FIRST (the
        // outside review of 2026-12-09, Round 39): the tablet's clone lives
        // there, its `projects/` and the `archive/` beside it (the default
        // `projects_path`, assets/device_config_defaults; the setup script's
        // FAR, scripts/warptempo_setup), and the platform makes that folder
        // when an app asks for it and not before (Context.
        // getExternalFilesDir); the setup script's first step waits for it.
        // Asked ahead of every native read of the config (the loop's start,
        // nativeCreate below), so the folder stands whatever the start then
        // does. Its
        // result is used for nothing else: a null — the shared storage not
        // mounted — is one log line.
        if (getExternalFilesDir(null) == null) {
            Log.w(TAG, "the app's external files folder is not available "
                    + "(shared storage not mounted)");
        }
        // THE APP ALWAYS WEARS THE TABLET'S OWN PALETTE, WHOLE (architect
        // 2026-12-02: "I think we can just go back to wearing the palette
        // whole"; 2026-12-10, his ruling quoted at res/values/themes.xml's
        // head, which owns the themes and who wins where): Material dynamic color at the
        // library's defaults over the manifest's Theme.Warptempo as it
        // stands. The call lays the theme's dynamicColorThemeOverlay over the
        // activity's theme, every color role and text color the system's
        // (on the tablet One UI's color palette, from the wallpaper where he
        // sets one, Samsung's own theme where he sets none); it does nothing
        // where DynamicColors.isDynamicColorAvailable is false (below API
        // 31, and at 31 and 32 on a maker the library does not list; from
        // API 33 it is always available, so always on the tablet), and there
        // the manifest's Theme.Warptempo beneath stands: Google's baseline,
        // the fallback, never a choice. THE THEME READS NO SETTING: the
        // device config names no palette. NOTHING OF OURS IS LAID WITH IT
        // (architect 2026-12-07, the pages' foot rows on the tablet's own
        // surface container: "use stock"): the bands' role is surface
        // container (res/values/themes.xml's window items), so the tablet's
        // palette sets it as it sets every role.
        // THE OVERLAY DOES NOT REACH THE DECOR'S OWN CONTEXT: ThemeUtils
        // patches only a decor that already stands (getWindowDecorViewTheme,
        // Window.peekDecorView; Material Components 1.14.0, read), and none
        // does before super.onCreate; the decor made later builds its
        // context from the manifest's theme by resource id
        // (PhoneWindow.generateDecor: a DecorContext over the application
        // context, setTheme(mTheme), the id Activity.setTheme handed the
        // window; AOSP android-15.0.0_r1, read), so that context wears
        // Google's baseline. NO WRONG ROLE FOLLOWS: the window's attributes
        // are read off the activity's own theme (PhoneWindow.generateLayout's
        // Window.getWindowStyle, its context the activity), the layout is
        // inflated with the activity (AppCompatDelegateImpl.setContentView's
        // LayoutInflater.from(mContext), AppCompat 1.7.0, read), and the
        // canvas's scheme reads the activity (CanvasScheme.send below); the
        // decor's context serves what the app never shows (ThemeUtils' own
        // note names the context menu). The one-argument call is the
        // library's defaults whole (DynamicColors.applyToActivityIfAvailable
        // (Activity) hands the two-argument form a default
        // DynamicColorsOptions.Builder().build(): the theme's overlay, the
        // precondition that always allows, no callback; Material Components
        // 1.14.0, read).
        // BEFORE super.onCreate: the palette must be on the theme before
        // setContentView makes the window's decor, which is when the theme's
        // window background and bar colors are read, so their ?attr roles
        // resolve to the palette's; and before CanvasScheme.send below,
        // which reads the roles off this same theme.
        DynamicColors.applyToActivityIfAvailable(this);
        super.onCreate(savedInstanceState);
        // THE SCREEN STAYS ON while this window is shown: a window flag, the
        // activity's to set (the native side has no window of its own to flag;
        // the contract's head).
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        // THE DECOR FITS NO SYSTEM WINDOW (the class comment's THE STATUS
        // BAR IS HIDDEN AND THE BOTTOM BAR SHOWS), asked before the content
        // is set, so the page is laid over the whole window from its first
        // layout.
        WindowCompat.setDecorFitsSystemWindows(getWindow(), false);
        // THE CHROME FIRST, then the loop: the loop's thread may publish at
        // once, and the hub must stand to take it.
        setContentView(R.layout.main);
        seatSystemBars();
        seatPage();
        // THE STATUS ROW (StatusRow's class comment): made once here; its
        // battery receiver is registered at onStart and unregistered at
        // onStop, so it stands while the activity is started.
        statusRow = new StatusRow(this);
        hub = new UiHub(this);
        for (UiSurface surface : surfaces()) surface.attach(hub);

        // THE CANVAS'S COLORS CROSS BEFORE THE LOOP EXISTS (the contract's
        // nativeCanvasScheme): the theme's roles are final by now (the
        // palette laid above, then super.onCreate), and the
        // loop's thread, created below, reads them.
        CanvasScheme.send(this);
        // THE GUI'S SCALE CROSSES THE SAME WAY (the contract's
        // nativeDisplayDensity): the density as the resources state it now.
        // A CHANGE OF THE SCREEN ZOOM RESTARTS THE APP, AND UNSAVED WORK IS
        // LOST, with no ask, LEFT AS IT IS (architect 2026-12-29: "The zoom
        // restart, leave it as is. I won't be changing it."): the change
        // carries CONFIG_SMALLEST_SCREEN_SIZE beside the density, which the
        // manifest's configChanges does not name, so the system relaunches
        // this activity, onDestroy ends the process, and the next launch is
        // cold and reads the new density here (seen on the tablet's log,
        // 2026-12-29).
        nativeDisplayDensity(getResources().getDisplayMetrics().density);
        // THE PANEL'S TOP RATE CROSSES THE SAME WAY (the contract's
        // nativePanelTopRate; architect 2026-12-10, the vote takes the
        // panel's top rate): read here, before the loop's thread exists, and
        // again at every onResume (the rate follows the system's Motion
        // smoothness; panelTopRate says so).
        nativePanelTopRate(panelTopRate());
        // THE CANVAS'S GESTURE NUMBERS CROSS THE SAME WAY (the contract's
        // nativeViewConfiguration; architect 2026-11-30, the canvas's
        // gestures take the platform's numbers): this activity's
        // ViewConfiguration, the scaled values already device px.
        ViewConfiguration gestures = ViewConfiguration.get(this);
        nativeViewConfiguration(gestures.getScaledTouchSlop(),
                                gestures.getScaledDoubleTapSlop(),
                                ViewConfiguration.getDoubleTapTimeout(),
                                gestures.getScaledMinimumScalingSpan(),
                                ViewConfiguration.getLongPressTimeout(),
                                ViewConfiguration.getKeyRepeatDelay());

        // THE LOOP'S THREAD STARTS HERE (the contract: once, from onCreate,
        // after the scheme, the density, the panel's top rate and the gesture
        // numbers and before every
        // other native). The media session
        // and the focus machine below are built after it, which is why that
        // block takes the lock and why mediaState asks whether the focus
        // machine exists yet.
        nativeCreate(getAssets(), getFilesDir().getAbsolutePath());

        // THE LAUNCH'S OWN INTENT MAY BE AN OFFER (takeOffer): a WAV opened
        // with the app, or shared to it, cold-launching it. After
        // nativeCreate by the contract's order, though the offer's slot is
        // the process's and stands before the loop's first session
        // regardless. NOT AFTER A RECREATION: an activity recreated from a
        // saved state (savedInstanceState non-null) is handed the intent
        // that first launched its task again, which is no new offer
        // (takeOffer's comment holds both roads that hand an old intent
        // back).
        if (savedInstanceState == null) takeOffer(getIntent());

        // NO BACK CALLBACK OF THE ACTIVITY'S OWN: a Back that nothing in front
        // takes is the platform's (finish below says what it
        // does and the one part of it this class replaces).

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

    // THE PANEL'S TOP RATE (architect 2026-12-10: "Number 1, agree to build
    // it"; the vote's rule at src/gui/platform_android.cpp's adopt_window):
    // of this activity's display's supported modes (Display.getSupportedModes),
    // those whose physical width and height are the current mode's
    // (Display.getMode), the highest Display.Mode.getRefreshRate, in Hz, as
    // the platform states it; the search starts from the current mode's own
    // rate, so the answer is never below it. LEVEL 3, THE ANDROID PLATFORM AS
    // GOOGLE WRITES IT: the methods' signatures read in the SDK's own
    // android-35 stubs on this host (platforms/android-35's
    // android-stubs-src.jar, which carries no javadoc); their meaning recalled,
    // not read on this host. THE ANSWER FOLLOWS THE SYSTEM'S MOTION
    // SMOOTHNESS: the modes the platform shows this app are the setting's, 90
    // under Adaptive and 60 under Standard on this tablet (measured
    // 2026-12-10; LEVEL 4, the tablet's own build, seen, not a documented
    // platform rule), so it is read at onCreate and again at every onResume.
    private float panelTopRate() {
        final Display display = getDisplay();
        final Display.Mode current = display.getMode();
        float top = current.getRefreshRate();
        for (Display.Mode mode : display.getSupportedModes()) {
            if (mode.getPhysicalWidth() == current.getPhysicalWidth()
                    && mode.getPhysicalHeight() == current.getPhysicalHeight()
                    && mode.getRefreshRate() > top) {
                top = mode.getRefreshRate();
            }
        }
        return top;
    }

    // THE APP'S ACTIVATION IS THIS ACTIVITY'S RESUMED STATE (architect
    // 2026-11-29: "Accept."; the contract's nativeActivityResumed, the rule
    // at GuiPlatform::set_activation_changed_hook): onResume and onPause
    // hand it down, and the window's focus is handed nowhere, so a Material
    // menu, dialog or page, each a window that takes this one's focus,
    // neither ends a RELEASE nor ends a touch, and a pull of the
    // notification shade, which pauses nothing, is no edge either. Neither
    // call blocks.
    // AND EVERY RESUME HANDS DOWN WHETHER THE SYSTEM'S ANIMATIONS ARE ON
    // (architect 2026-11-30: the waveform's stretch honors "Remove
    // animations" as EdgeEffect does, by ValueAnimator.areAnimatorsEnabled;
    // the rule at src/gui/scroll_physics.h's gui_set_animators_enabled): the
    // setting is changed in the system's Settings, another screen, so the
    // return here is where it can have moved.
    // AND THE PANEL'S TOP RATE, FOR THE SAME REASON (the contract's
    // nativePanelTopRate; panelTopRate: it follows the system's Motion
    // smoothness), sent BEFORE nativeActivityResumed, so the loop finds the
    // new number when it handles this resume and re-votes where it changed.
    @Override
    protected void onResume() {
        super.onResume();
        nativeAnimatorsEnabled(ValueAnimator.areAnimatorsEnabled());
        nativePanelTopRate(panelTopRate());
        nativeActivityResumed(true);
    }

    @Override
    protected void onPause() {
        nativeActivityResumed(false);
        super.onPause();
    }

    // A LIVE ACTIVITY'S OFFER: under the manifest's launchMode="singleTask"
    // a WAV opened with the app, or shared to it, while the activity stands
    // reaches it here and not at onCreate (Activity.onNewIntent: the intent
    // that brought a singleTask activity's task to the front). The same read
    // as the launch's (takeOffer).
    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        takeOffer(intent);
    }

    // THE OFFER'S ONE READ (architect 2026-12-08; src/gui/file_drop.h's head
    // owns the road), from onCreate (the launch's intent, not after a
    // recreation) and onNewIntent:
    // - THE ACTIONS are the manifest's two filters': VIEW, the URI its data
    //   (getData), and SEND, the URI its stream (EXTRA_STREAM). Any other
    //   intent (the launcher's MAIN, adb's bare start) is no offer.
    // - THE KIND CROSSES BY THE INTENT'S MIME TYPE (resolveType: the type
    //   the intent carries, else the provider's for its data; normalized to
    //   lower case, as the filter's matching is), the four WAV spellings of
    //   the filters FILE_KIND_WAV and their three zip spellings
    //   FILE_KIND_SCORE_ZIP (architect 2026-12-08, a score's zip); the
    //   filters admit nothing else, and a type
    //   outside them is no offer. The native side judges the bytes.
    // - THE FILE'S OWN NAME CROSSES WITH IT (architect 2026-12-09: a dropped
    //   WAV keeps its file name), read here by offeredName and handed over as
    //   it is; the native side decides what a name it can place is.
    // - THE BYTES ARE OPENED AT ONCE, HERE, ON THE UI THREAD, by the content
    //   resolver (openFileDescriptor, read-only), while the intent's grant to
    //   read the URI stands; the descriptor is DETACHED from its
    //   ParcelFileDescriptor (detachFd) and the int handed down, the native
    //   side's to close from there.
    // - A URI OF A KIND THE APP TAKES THAT WILL NOT OPEN (a provider's
    //   refusal, a file path this app may not read; the open throws or
    //   answers null) IS TOLD ON SCREEN (architect 2026-12-08, "4, agree"):
    //   its cause is one logcat line here, and the offer STILL CROSSES, WITH
    //   NO DESCRIPTOR (fd -1, FILE_NO_FD), by the same native, so the
    //   session's take-up raises the drop's failure notice to be
    //   acknowledged, "The file could not be opened" (the app's notices are
    //   the native side's: the NOTICES section, NoticeSurface). An offer of a
    //   type no kind takes stays a logcat line (the filters admit none).
    // AN OLD INTENT IS NEVER TAKEN TWICE. The platform hands the activity an
    // intent it was handed before on two roads, and neither is an offer
    // (level 3 of the order of authority, the Android platform as Google
    // writes it: its documentation and AOSP's behavior as known to the
    // coder, NOT READ in this round):
    // - A TASK BROUGHT BACK FROM RECENTS AFTER ITS PROCESS DIED is started
    //   again with the intent that first launched it, carrying
    //   Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY (its documentation: "this
    //   activity is being launched from the history"; AOSP's start from
    //   Recents adds the flag to the task's own intent): refused here.
    // - AN ACTIVITY RECREATED FROM A SAVED STATE (savedInstanceState
    //   non-null at onCreate; Activity.getIntent being "the intent that
    //   started this activity") reads its task's first intent again: onCreate
    //   does not call this then.
    private void takeOffer(Intent intent) {
        if (intent == null) return;
        if ((intent.getFlags()
                & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0) return;
        final String action = intent.getAction();
        final Uri uri;
        if (Intent.ACTION_VIEW.equals(action)) {
            uri = intent.getData();
        } else if (Intent.ACTION_SEND.equals(action)) {
            // getParcelableExtra(String) is deprecated in the API 35 jar this
            // compiles against; its typed replacement is API 33 and minSdk
            // is 30 (onMediaButtonEvent's own note).
            @SuppressWarnings("deprecation")
            final Uri stream = intent.getParcelableExtra(Intent.EXTRA_STREAM);
            uri = stream;
        } else {
            return;
        }
        if (uri == null) return;
        final String type = Intent.normalizeMimeType(intent.resolveType(this));
        final int kind = fileKind(type);
        if (kind < 0) {
            Log.w(TAG, "an offer of type " + type + " is no kind this app takes");
            return;
        }
        final byte[] name = offeredName(uri);
        final ParcelFileDescriptor pfd;
        try {
            pfd = getContentResolver().openFileDescriptor(uri, "r");
        } catch (Exception e) {
            Log.w(TAG, "the offered file would not open: " + uri, e);
            nativeFileOffer(kind, FILE_NO_FD, name);
            return;
        }
        if (pfd == null) {
            Log.w(TAG, "the offered file would not open: " + uri);
            nativeFileOffer(kind, FILE_NO_FD, name);
            return;
        }
        nativeFileOffer(kind, pfd.detachFd(), name);
    }

    // THE OFFERED FILE'S OWN NAME (architect 2026-12-09: "it would be good to
    // keep the original name of the original source file"; src/gui/
    // file_drop.h's head), as UTF-8 bytes, or null where there is none to
    // read. STOCK PLATFORM CALLS ALONE (level 3 of the order of authority,
    // the Android platform as Google writes it: its documentation as known to
    // the coder, NOT READ in this round):
    // - A `content:` URI: the provider's DISPLAY NAME, one query of the
    //   content resolver for OpenableColumns.DISPLAY_NAME (the column the
    //   platform's documentation gives for an openable file's name), the
    //   first row's value. A provider that refuses the query, answers no row
    //   or holds no name there gives none.
    // - A `file:` URI: its last path segment (Uri.getLastPathSegment).
    // - Any other scheme: none.
    // THE NAME IS HANDED OVER AS READ, nothing trimmed, folded or checked:
    // the native side decides (file_drop.h's dropped_source_file_name), and
    // with none the file is placed under its project's name.
    private byte[] offeredName(Uri uri) {
        String name = null;
        final String scheme = uri.getScheme();
        if (ContentResolver.SCHEME_CONTENT.equals(scheme)) {
            try (Cursor cursor = getContentResolver().query(
                    uri, new String[] { OpenableColumns.DISPLAY_NAME },
                    null, null, null)) {
                if (cursor != null && cursor.moveToFirst()) {
                    name = cursor.getString(0);
                }
            } catch (Exception e) {
                Log.w(TAG, "the offered file's name could not be read: " + uri, e);
            }
        } else if (ContentResolver.SCHEME_FILE.equals(scheme)) {
            name = uri.getLastPathSegment();
        }
        return name == null ? null : name.getBytes(StandardCharsets.UTF_8);
    }

    // A MIME TYPE'S KIND (the shared table's number), -1 for a type no kind
    // is: the manifest's four WAV spellings are FILE_KIND_WAV, its three zip
    // spellings FILE_KIND_SCORE_ZIP.
    private static int fileKind(String type) {
        if (type == null) return -1;
        switch (type) {
            case "audio/x-wav":
            case "audio/wav":
            case "audio/wave":
            case "audio/vnd.wave":
                return FILE_KIND_WAV;
            case "application/zip":
            case "application/x-zip-compressed":
            case "application/x-zip":
                return FILE_KIND_SCORE_ZIP;
            default:
                return -1;
        }
    }

    // THE BARS' REQUEST RESTATED AT EVERY FOCUS GAIN (the class comment's
    // THE STATUS BAR IS HIDDEN AND THE BOTTOM BAR SHOWS): the notification
    // shade or another app takes the focus, and a page or a dialog in front
    // takes it while asking nothing of the bars, so the main page's window
    // restates its request when it has the focus again; restating a
    // standing request changes nothing.
    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) seatSystemBars();
    }

    // THE BARS SEATED (the class comment's THE STATUS BAR IS HIDDEN AND THE
    // BOTTOM BAR SHOWS and THE SWIPE-IN; architect 2026-12-10): the window's
    // insets controller hides the status bar, our status row in its place,
    // and shows the navigation bar (the taskbar on this tablet) over the
    // blank band: the status bar is the one system layer this tablet
    // composes on the GPU behind the canvas's lit frame, the bottom bar
    // composes nothing there (measured 2026-12-10, android_notes.md
    // §18.11). The behavior is the transient one
    // (BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE, 2026-12-08): a swipe at the
    // top edge shows the status bar for a moment over our row, the window's
    // request staying hidden, and the system hides it again by itself. NOT
    // THE CONTROLLER'S DEFAULT BEHAVIOR: under it One UI shows its task
    // handle at every touch on the app and composes it on the GPU behind
    // the canvas's lit frame (measured 2026-12-08 and 2026-12-10; the class
    // comment's THE SWIPE-IN). One method, so the bars' request has one
    // seat.
    private void seatSystemBars() {
        final WindowInsetsControllerCompat bars = WindowCompat.getInsetsController(
                getWindow(), getWindow().getDecorView());
        bars.setSystemBarsBehavior(
                WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        bars.hide(WindowInsetsCompat.Type.statusBars());
        bars.show(WindowInsetsCompat.Type.navigationBars());
    }

    // THE PAGE SEATED ONCE, BEFORE ITS FIRST LAYOUT (the class comment's
    // THE PAGE IS SEATED ONCE; res/layout/main.xml's head owns the lay):
    // THE TWO SYSTEM HEIGHTS, read by the platform's own road for a bar
    // whether it shows or not (the status bar is hidden, the navigation bar
    // shows): the window's metrics' insets IGNORING VISIBILITY
    // (WindowInsets.getInsetsIgnoringVisibility, API 30, the inset a bar
    // takes whether it shows or not), in px, both from one read:
    // - THE STATUS ROW takes the status bar's (statusBars(), its top), so
    //   the row stands at the real bar's place and height, the bar hidden;
    // - THE BLANK BAND takes the navigation bar's (navigationBars(), its
    //   bottom; the taskbar on this tablet), so the taskbar stands exactly
    //   in the band and the bottom row just above it.
    // The canvas between them takes the rest (its weight). Read once:
    // nothing reseats either.
    // THE PAGES' TWO HEIGHTS COME FROM THE SAME READ (architect 2026-12-09;
    // PageShell's THE WINDOW): EVERY PAGE'S WINDOW is laid from the status
    // row's bottom edge to the screen's bottom edge, its height the
    // metrics' bounds (the window's whole area, the screen's: this window
    // is laid over all of it, the decor fitting no system window) less the
    // status row's; ITS BLANK BAND is the main page's, the navigation bar's.
    // Kept here, handed to every page's shell (pageWindowHeightPx,
    // pageBandHeightPx), so no page reads the platform by a road of its own.
    private void seatPage() {
        final WindowMetrics metrics = getWindowManager().getCurrentWindowMetrics();
        final WindowInsets windowInsets = metrics.getWindowInsets();
        final int statusPx = windowInsets.getInsetsIgnoringVisibility(
                WindowInsets.Type.statusBars()).top;
        final int bandPx = windowInsets.getInsetsIgnoringVisibility(
                WindowInsets.Type.navigationBars()).bottom;
        seatHeight(R.id.status_row, statusPx);
        seatHeight(R.id.blank_band, bandPx);
        pageWindowPx = metrics.getBounds().height() - statusPx;
        pageBandPx = bandPx;
    }

    // seatPage's two numbers for the pages, in px (PageShell's THE WINDOW).
    private int pageWindowPx;
    private int pageBandPx;

    /** A page's window's height: the screen's less the status row's. */
    int pageWindowHeightPx() {
        return pageWindowPx;
    }

    /** A page's blank band's height: the main page's blank band's. */
    int pageBandHeightPx() {
        return pageBandPx;
    }

    // One view's height seated in px (seatPage's two).
    private void seatHeight(int id, int px) {
        final View view = findViewById(id);
        final ViewGroup.LayoutParams params = view.getLayoutParams();
        params.height = px;
        view.setLayoutParams(params);
    }

    // THE SNAPSHOT'S UPCALL (GuiPlatform::publish_ui), ON THE LOOP'S THREAD:
    // one section's bytes, sent only when they changed, or the burst's end
    // (section -1), handed whole to the hub, which keeps the newest block of
    // the section, posts one apply to the UI thread at the burst's end and
    // returns (UiHub.publish; it never waits on the UI thread, the
    // contract's upcall rule).
    public void publish(int section, byte[] data) {
        hub.publish(section, data);
    }

    // THE QUIT'S UPCALL (finish_activity_once, platform_android.cpp; at most
    // once), ON THE LOOP'S THREAD: finishForGood posted to the UI thread,
    // nothing waited for.
    public void finishFromNative() {
        uiHandler.post(this::finishForGood);
    }

    // THE APP'S OWN END: the platform's finish, which finish below replaces
    // for every other caller. Its one caller is finishFromNative, posted by
    // finish_activity_once (platform_android.cpp) on two roads: after the
    // close request has asked (or found nothing to ask), and on a fatal
    // start's refusal, gui_main returning before any GuiPlatform or close
    // request exists.
    private void finishForGood() {
        super.finish();
    }

    // BACK ON THE BARE MAIN PAGE IS THE PLATFORM'S (architect 2026-11-30:
    // "stock back"). A Back that no window in front takes (a dialog, a
    // page, the score viewer's among them, each PageShell's window taking
    // its own; a menu; the keyboard) and no callback takes (MainPageSurface's,
    // enabled only while the history view stands) reaches
    // androidx.activity's ComponentActivity.onBackPressed,
    // whose OnBackPressedDispatcher.onBackPressed, finding no enabled
    // callback, runs its fallback, the framework's Activity.onBackPressed
    // (activity 1.8.0, read from its classes). That is onBackInvoked: it asks
    // the server (ActivityClient.onBackPressed; ActivityClientController.
    // onBackPressed, AOSP android-15.0.0_r1), which MOVES THE TASK TO THE
    // BACK where shouldMoveTaskToBack holds — this activity the task's base,
    // its intent a main entry point (ActivityRecord.isMainIntent: MAIN and
    // LAUNCHER alone), launched by the home process (LAUNCH_SOURCE_TYPE_HOME,
    // the launcher's icon) — so the app goes on running behind the screen
    // it uncovers, exactly as after Home, and nothing of ours runs. Every
    // other launch (adb's `am start -n`, whose intent names no action;
    // another app) takes the server's "default option": the client's finish
    // callback, whose road ends in THIS METHOD (below). The launch that
    // made the activity decides, for the activity's whole life: a later tap
    // on the icon brings the same task forward (singleTask) and changes
    // neither its base intent nor its launch source. (No opt-in to
    // the predictive gesture: enableOnBackInvokedCallback is unset in the
    // manifest, which ParsingPackageUtils.parseBaseAppBasicFlags reads as
    // false at this app's targetSdk, 34 (deps/toolchain/00_env.sh owns the
    // number), and as true above targetSdk 35 (AOSP android-17.0.0_r2), so
    // here the system's Back arrives as a KEYCODE_BACK through
    // Activity.onKeyUp; a raised target would change Back's road.)
    //
    // WHY finish AND NOT finishAfterTransition: it is the one method both
    // roads of that callback reach. AOSP (android-15.0.0_r1 through
    // android-17.0.0_r2) hands the server RequestFinishCallback, whose
    // requestFinish posts the virtual finishAfterTransition, whose stock
    // body is `if (!startExitBackTransition(this)) finish();` (this app
    // starts no activity scene transition, so it finishes). ONE UI 9
    // (Android 17, read 2026-12-11 from the tablet's own framework.jar,
    // build X520XXSBDZK4) hands Activity$BackInvokedFinishCallback instead
    // (under CoreRune.FW_WORKAROUND_PREDICTIVE_BACK_TIMEOUT_FALLBACK), whose
    // requestFinish posts a lambda with that body inlined: it calls finish
    // and never finishAfterTransition, so an override of the latter is
    // passed by (measured the same day: Back over an unsaved marker ended the
    // process unasked). After this finish returns with the activity not
    // finished, that lambda goes on to
    // ActivityClient.startBackInvokedTransitionIfNeeded(token), a binder call
    // to the server's IActivityClientController; its server side (services,
    // not framework.jar) was not read.
    //
    // THE OVERRIDE IS THE ONE DEPARTURE FROM STOCK'S BACK: stock finishes
    // the activity here; this sends THE NATIVE CLOSE REQUEST in its place,
    // the contract's nativeKey KEYCODE_BACK release (on_input_event's BACK
    // arm, GuiInputHandler::on_window_close), which asks over unsaved
    // markers and then ends the app through finishFromNative's
    // finishForGood, the platform's finish, which never comes here. WHY:
    // every destroy ends the process (onDestroy's last act), so stock's
    // finish would end the app with unsaved markers dropped unasked. super
    // is never called here. THE OTHER CALLERS of the public finish, read in
    // AOSP's Activity (android-16.0.0_r1 and android-17.0.0_r2) and in the
    // tablet's framework.jar, now ask first too, the rule's own "the app's
    // own close asking first where stock would finish it": onKeyDown's
    // Escape and Ctrl-W / Close arms and onTouchEvent (each only on a window
    // that closes on an outside touch, which this one is not), onNavigateUp
    // (only with a parent activity named, none here), finishFromChild (an
    // embedded child's), ExitTransitionCoordinator (after a scene
    // transition), and finishAfterTransition itself. finishAndRemoveTask and
    // onWindowDismissed call the private finish(int) and pass this by;
    // neither is reached here (no call of the first in this app; the
    // second answers a swipe-to-dismiss window in AOSP, and its dispatch,
    // Window.dispatchOnWindowDismissed, has no caller in the tablet's
    // framework.jar). Of the libraries' classes,
    // only AppCompatActivity.onSupportNavigateUp (a parent activity named),
    // ActivityCompat.finishAfterTransition (below API 21) and Material's
    // MaterialContainerTransformSharedElementCallback (an activity's shared
    // element transition) call it; none is reached here. Nothing in this
    // app calls it.
    // THE WAY BACK TO STOCK: delete this override and finishForGood, and
    // post this::finish again in finishFromNative; the platform's finish
    // then ends the process unasked.
    @Override
    public void finish() {
        nativeKey(new KeyEvent(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_BACK));
    }

    // THE CANVAS'S TEXT SIZES' UPCALL (install_fonts_or_die,
    // platform_android.cpp; once a use, at the start), ON THE LOOP'S THREAD:
    // one sp value as device px BY STOCK TEXT'S OWN CONVERSION, the system's
    // font scale inside it (what TextView.setTextSize(COMPLEX_UNIT_SP, sp)
    // computes: TypedValue.applyDimension over the activity's display
    // metrics, where Android 14's non-linear font scaling lives), unrounded.
    // Read once: a font scale change relaunches the activity (fontScale is
    // no word of the manifest's configChanges).
    public float spToPx(float sp) {
        return android.util.TypedValue.applyDimension(
                android.util.TypedValue.COMPLEX_UNIT_SP, sp,
                getResources().getDisplayMetrics());
    }

    // THE CANVAS'S WEIGHT ADJUSTMENT'S UPCALL (install_fonts_or_die,
    // platform_android.cpp; once, at the start), ON THE LOOP'S THREAD: the
    // system's "Bold text" adjustment as a stock TextView adds it to its
    // typeface's weight (TextView.setTypeface, AOSP android-15.0.0_r1 and
    // android-16.0.0_r1: the configuration's fontWeightAdjustment, nothing
    // where it is 0 or FONT_WEIGHT_ADJUSTMENT_UNDEFINED), so 0 there, and 0
    // below API 31, where the field does not exist and TextView adds
    // nothing. The sum and its clamp are gui_font_system.cpp's
    // asked_weight. Read once: a change of the adjustment relaunches the
    // activity (fontWeightAdjustment is no word of the manifest's
    // configChanges).
    public int fontWeightAdjustment() {
        if (android.os.Build.VERSION.SDK_INT < 31) return 0;
        final int adjustment =
                getResources().getConfiguration().fontWeightAdjustment;
        return adjustment ==
                android.content.res.Configuration.FONT_WEIGHT_ADJUSTMENT_UNDEFINED
                ? 0 : adjustment;
    }

    // THE SESSION'S ONE CREATOR, with TWO callers -- onCreate's and onStart's
    // rebuild after a step-aside -- and both are on the UI thread, which is the
    // whole reason this is a method and not a native-side road: a MediaSession
    // delivers its callbacks on its CREATING thread's Looper, so a session
    // built anywhere else would hand the head unit's buttons to a thread with
    // no Looper to run them on. INACTIVE as it leaves here: the native side's
    // push is what activates it, which on a first create comes on the first
    // tick of a project and then stands while one is open (architect
    // 2026-09-17), so the head unit's buttons drive the main window's
    // transport while the waveform is being edited. The state is seeded STOPPED with the full action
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
        // THE STATUS ROW'S BATTERY RECEIVER IS REGISTERED (StatusRow.start),
        // first, whatever the session's arm below decides.
        statusRow.start();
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
    // thing I was using is MPV".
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
        // THE STATUS ROW'S BATTERY RECEIVER IS UNREGISTERED (StatusRow.stop),
        // first, whatever the session's gate below decides.
        statusRow.stop();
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
    // the null test is what covers that; `released`
    // is what stops onStart from ever building another.
    // FOCUS IS ABANDONED HERE (2026-09-17), the abandon a running app always
    // reaches, a process ending with something still sounding included; the
    // one other is an inactive push, the native side's withdrawal with no
    // project open (mediaState).
    @Override
    protected void onDestroy() {
        nativeDestroy();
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
        // activity — the app's own close (the native request_exit, reached
        // by Back where the platform would finish the activity: finish),
        // a fatal startup refusal, or the system's own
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
    // basename is ("5_2"). DURATION is the length of what is sounding WHEN THERE IS ONE.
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
    // setActive FOLLOWS THE PUSH, and the push says active while a project is
    // open (architect 2026-09-17): the render player's open and close are the
    // wire changing owners on the native side, not the session coming and
    // going. THE ONE INACTIVE PUSH is the native side's withdrawal
    // (GuiPlatform::withdraw_media_state; the planner's ruling 2026-12-09: the
    // car shows what stands), once, where a session with no project follows
    // one; a launch into no project pushes nothing, so the session onCreate
    // built stays as it was built, inactive and STOPPED. The other two
    // setActive(false) calls are onDestroy's and the step-aside's at onStop,
    // neither of them a push.
    // A PUSH THAT FINDS NO SESSION -- the step-aside's window -- IS STILL A
    // PUSH: it records itself for onStart's re-seed and runs the focus arms
    // below, and only the session's own setters are skipped.
    // Every setter here is a binder call and is callable from
    // any attached thread; the lock is against onDestroy's release on the UI
    // thread. Focus: requested when a push says playing and none is held;
    // abandoned when a push says inactive, the withdrawal with no project
    // open. SO FOCUS, ONCE GRANTED, IS HELD WHILE A PROJECT IS OPEN, until the
    // withdrawal or onDestroy abandons it, unless the system takes it away
    // first (AUDIOFOCUS_LOSS clears focusHeld in the listener below and the
    // next playing push requests again). That is the accepted shape for a
    // kiosk tablet on a stand with this app in the foreground: holding focus
    // across the gaps between plays costs nothing here and keeps the head
    // unit pointed at this session.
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
    // own: 1.0 while active and 0.0 at an inactive push, the withdrawal with
    // no project open.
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

    // THE SYSTEM CLIPBOARD, THE SECOND JNI ROAD UP (the read architect
    // 2026-09-03, "if it's cheap, let's go ahead and build it"; the write
    // 2026-11-30, stock): ClipboardManager is a Java object with no NDK
    // surface, so these two methods are what the native clipboard_set_text
    // and clipboard_get_text call (src/gui/platform_android.cpp), on the
    // native loop's thread, exactly as mediaState is called. setPrimaryClip
    // and getPrimaryClip are binder calls and are legal from any attached
    // thread; neither needs the UI thread and neither is posted to a Looper.
    //
    // THE PROGRAM'S COPY IS THE SYSTEM CLIPBOARD'S (architect 2026-11-30:
    // stock; the rule at clipboard_set_text's declaration,
    // src/gui/platform_android.h): the copy writes it, with the system's own
    // "Copied" chip on Android 13 and later, and the paste reads it, whoever
    // copied there.
    //
    // THE PAYLOAD IS BYTES, NOT A String. JNI's GetStringUTFChars speaks
    // MODIFIED UTF-8 -- a supplementary character as two three-byte surrogate
    // halves, U+0000 as C0 80 -- and the product's text is UTF-8 verbatim and
    // round-trips byte-identically (the text ruling in CLAUDE.md;
    // text_editor::replace_selection is the one incoming filter). So the
    // array crosses raw and the encode and the decode happen here, in real
    // UTF-8.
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

    // THE COPY: the native side's UTF-8 bytes as one plain-text clip
    // (ClipData.newPlainText, no label), the stock write. A throwable is one
    // logcat line and the copy reaches no clipboard, a rare fault the native
    // side answers no further.
    public void clipboardSet(byte[] utf8) {
        try {
            final ClipboardManager clip =
                    (ClipboardManager) getSystemService(CLIPBOARD_SERVICE);
            if (clip == null || utf8 == null) return;
            clip.setPrimaryClip(ClipData.newPlainText(
                    null, new String(utf8, StandardCharsets.UTF_8)));
        } catch (Throwable t) {
            Log.w(TAG, "clipboard write refused", t);
        }
    }

    // AN EMPTY ARRAY IS THE EMPTY ANSWER, never null and never an exception:
    // no clip, an empty clip, a first item carrying no text, or a system that
    // withholds the clip all mean "there is nothing to paste", which is the
    // consumed no-op the GUI already handles (the label paste's arm, on_key
    // in src/gui/input_handler.cpp, states the rule).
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

    // THE SHARE, THE THIRD ERRAND UP (architect 2026-12-08: the render
    // player's Share in the archive's list; the native call is
    // GuiPlatform::share_file, src/gui/platform_android.h, whose declaration
    // owns the rule; the JNI contract's shareFile). Called ON THE NATIVE
    // LOOP'S THREAD, as the clipboard's methods are, and it NEVER WAITS ON
    // THE UI THREAD (the contract's upcall rule): the URI is made here and
    // the sheet's start is POSTED.
    //
    // THE RECIPE IS THE PLATFORM'S OWN GUIDE, "Send simple data to other
    // apps" (level 3 of the order of authority, the Android platform as
    // Google writes it, Material being silent on sharing; KNOWN, NOT READ in
    // this round): an ACTION_SEND intent carrying the file as EXTRA_STREAM,
    // wrapped by Intent.createChooser with NO TITLE OF OUR OWN (null, the
    // sheet's own words stand), started as an activity. The file crosses as
    // a content:// URI from AndroidX's FileProvider.getUriForFile, the
    // manifest's provider (apk/AndroidManifest.xml, its paths file
    // res/xml/share_paths.xml naming the archive alone), never a file://
    // URI, which the platform refuses to hand to another app. THE GRANT IS
    // FLAG_GRANT_READ_URI_PERMISSION, AND THE URI IS ALSO THE INTENT'S
    // ClipData: the flag grants what the intent's data and ClipData name, and
    // EXTRA_STREAM is neither until the platform migrates it at the start, so
    // the ClipData set here is what the grant reaches the sheet with — its
    // own preview of the file (the sheet reads the ClipData for it) and,
    // carried through the chooser (createChooser copies the target's grant
    // flags and its ClipData onto the chooser intent), the target the user
    // picks. THE TYPE IS audio/x-wav: what Android's MimeTypeMap gives `.wav`
    // (and so what the provider answers for the URI), the first of the WAV
    // types the manifest's own filters name for the same reason.
    //
    // WHERE THE TARGET LEAVES THE USER IS THE TARGET'S AND THE SYSTEM'S, NOT
    // OURS (read on the tablet 2026-12-09, the architect's question the same
    // day: a render shared to Drive showed Drive's upload page and then came
    // back to the app, "two quick transitions"). The sheet starts the picked
    // target IN A TASK OF ITS OWN, launched from this package: the started
    // intent, read in `dumpsys activity`, carries FLAG_ACTIVITY_NEW_TASK,
    // FLAG_ACTIVITY_MULTIPLE_TASK and FLAG_ACTIVITY_NEW_DOCUMENT (flags
    // 0x1b880001), which the system's chooser adds to a SEND's target; this
    // activity pauses under it and its task stays the next one down. A target
    // that finishes when its act is done leaves that task empty, and the
    // system shows the task below, this app: Drive's
    // (com.google.android.apps.docs/.common.shareitem.UploadMenuActivity,
    // excluded from the recents by its own manifest) finishes at its Upload
    // and at its cancel, so the user sees its page come and go. NO FLAG OF
    // OURS IS ON THE INTENT BUT THE GRANT, and none would keep another app's
    // page standing; a target that keeps its own page stays in front for as
    // long as it does. The return is what every sharing app gets under that
    // target (the level-3 recipe at its defaults).
    //
    // ANSWERS false where the provider refuses the path (getUriForFile's
    // IllegalArgumentException: a file outside its one root, the archive in
    // this app's external files folder — a `projects_path` elsewhere puts the
    // archive outside it), the system's words on logcat, and the native side
    // raises its one failure notice; true once the start is posted. NO
    // ACTIVITY TAKING THE INTENT IS THE SHEET'S OWN ANSWER: the chooser is
    // the system's activity and stands whether or not any app takes an
    // audio file, saying so itself; a throw at the posted start (the
    // platform's, past the URI) is one logcat line.
    //
    // NO synchronized, the clipboard's reason: no field of this object is
    // touched but the UI thread's handler, which is final.
    private static final String SHARE_AUTHORITY = "com.warptempo.gui.fileprovider";
    private static final String SHARE_TYPE = "audio/x-wav";

    public boolean shareFile(byte[] pathUtf8) {
        if (pathUtf8 == null) return false;
        final File file = new File(new String(pathUtf8, StandardCharsets.UTF_8));
        final Uri uri;
        try {
            uri = FileProvider.getUriForFile(this, SHARE_AUTHORITY, file);
        } catch (IllegalArgumentException e) {
            Log.w(TAG, "the render could not be shared: " + file, e);
            return false;
        }
        final Intent send = new Intent(Intent.ACTION_SEND);
        send.setType(SHARE_TYPE);
        send.putExtra(Intent.EXTRA_STREAM, uri);
        send.setClipData(new ClipData(null, new String[] {SHARE_TYPE},
                new ClipData.Item(uri)));
        send.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        final Intent chooser = Intent.createChooser(send, null);
        uiHandler.post(() -> {
            try {
                startActivity(chooser);
            } catch (RuntimeException e) {
                Log.w(TAG, "the share sheet would not start", e);
            }
        });
        return true;
    }

    // THE STREAM'S OUTPUT, THE FOURTH ERRAND UP (architect 2026-12-29; the
    // native call is GuiPlatform::audio_output, src/gui/platform_android.h,
    // whose declaration owns the rule; the JNI contract's audioOutput).
    // Called ON THE NATIVE LOOP'S THREAD at every open of the sound's stream
    // and never waits on the UI thread. AudioOutputs is the whole answer and
    // states its bytes. NO synchronized and THE MANAGER FETCHED PER CALL, the
    // clipboard's reason: the native loop runs before onCreate has set
    // audioManager. A throwable is one logcat line and the empty answer, an
    // output not known.
    public byte[] audioOutput(int deviceId) {
        try {
            return AudioOutputs.describe(
                    (AudioManager) getSystemService(AUDIO_SERVICE), deviceId);
        } catch (Throwable t) {
            Log.w(TAG, "the audio output could not be read", t);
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
        // player's own play / pause toggle.
        //
        // ACTION_DOWN ONLY. A repeat (a held button) and the matching
        // ACTION_UP are consumed and dropped: every car command is an act at
        // the press, as the chrome's own keys act at their click, and none of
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
    // system took it; the next playing push requests again -- and this
    // listener is the only thing that clears focusHeld while a project is
    // open, the session standing while one is, 2026-09-17), a transient loss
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
    // AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK. It falls to `default`, not to the
    // transient loss's arm, which PAUSES, so a framework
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
