package com.warptempo.gui;

import android.animation.Animator;
import android.animation.AnimatorListenerAdapter;
import android.animation.AnimatorSet;
import android.animation.ValueAnimator;
import android.content.Context;
import android.view.Gravity;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowManager;
import android.widget.ImageView;
import androidx.activity.OnBackPressedCallback;
import androidx.appcompat.app.AppCompatDialog;
import androidx.core.view.WindowCompat;
import androidx.recyclerview.widget.RecyclerView;
import com.google.android.material.animation.AnimatorSetCompat;
import com.google.android.material.appbar.MaterialToolbar;
import com.google.android.material.color.MaterialColors;
import com.google.android.material.motion.MotionUtils;
import com.google.android.material.transition.FadeThroughProvider;
import com.google.android.material.transition.SlideDistanceProvider;
import java.util.ArrayList;
import java.util.List;

/**
 * THE PAGE, ONE SHELL FOR EVERY FULL-SCREEN PAGE (architect 2026-12-06: "the
 * goal is to unify things so that we're not taking different rules for
 * different subpages. We're taking a standard rule. Any subpage that is one
 * click away from the main page has a unified look. At least as far as the
 * back button, the title, and then the content area."): the projects page
 * and the settings page (PickerSettingsSurface), the render player's
 * (PlayerSurface), the score's (ScoreSurface), the trim presets' and the
 * BPM form's (PresetsBpmSurface). THE ONE STATEMENT OF WHAT A PAGE SHARES;
 * each surface keeps its models, its rows, its keys and its commands, and
 * the shell decides nothing a model decides.
 *
 * <ul>
 * <li>THE WINDOW: a stock AppCompatDialog under ONE OVERLAY of ours,
 *   ThemeOverlay.Warptempo.Page (values/page_shell.xml says each item and
 *   why: not floating, colorSurface, no dim, the window animation THE
 *   MOTION names, nothing moving for the keyboard, the spec's back arrow),
 *   its child ThemeOverlay.Warptempo.Page.Foot on a page with a foot row.
 *   THE STATUS BAR STAYS HIDDEN AND THE BOTTOM BAR STANDS UNDER EVERY PAGE,
 *   AND THE PAGE IS LAID BELOW THE STATUS ROW OF OURS (architect 2026-12-09
 *   for the status bar and the page's place; architect 2026-12-10 for the
 *   bottom bar, his words at MainActivity's class comment, THE STATUS BAR
 *   IS HIDDEN AND THE BOTTOM BAR SHOWS):
 *   <ul>
 *   <li>THE PLACE: the full width, from the status row's bottom edge to
 *     the screen's bottom edge (the window's height the screen's less the
 *     status row's, gravity BOTTOM), both numbers MainActivity.seatPage's
 *     one read of the platform, handed over (pageWindowHeightPx), never
 *     read again here. ITS FRAME IS THE SCREEN'S WHATEVER BAR SHOWS:
 *     fitInsetsTypes 0, which PhoneWindow.generateLayout sets for every
 *     window that does not float (AOSP, recalled, not read on this host),
 *     restated here so that the page's place leans on no recollection: the
 *     navigation bar standing under the page never moves the window. So THE
 *     STATUS ROW, the main window's (StatusRow), IS THE ONE STATUS ROW UNDER
 *     EVERY PAGE, and the page's rows stand where the system would lay them
 *     with its bars showing: the top bar where the status bar's foot would
 *     be, the foot row at its 64 dp above the blank band, the system's
 *     bottom bar in the band (THE BLANK BAND, below).
 *   <li>THE BARS: THE PAGE'S WINDOW ASKS NOTHING OF THEM, no insets
 *     controller call. Its layout is not MATCH_PARENT both ways at 0, 0, so
 *     it cannot be the top full-screen opaque window, and THE STATUS BAR'S
 *     control stays with the top full-screen app window, the activity's,
 *     which hides it, the transient swipe-in its behavior (MainActivity's
 *     class comment, THE DIALOGS OVER THE MAIN PAGE AND OVER A PAGE:
 *     InsetsPolicy.getStatusControlTarget and getNavControlTarget, AOSP
 *     android-15.0.0_r1, read there). THE NAVIGATION BAR, which the
 *     activity's window does not hide, is the page's own to control by the
 *     same rule's condition, and the page's request is the default, shown:
 *     the bar stands under the page (seen on the tablet 2026-12-10). The
 *     dialogs over a page are under the same rule.
 *   <li>THE PAGE TAKES NO INSET FROM THE SYSTEM: the decor fits no system
 *     window (WindowCompat.setDecorFitsSystemWindows(window, false)), as
 *     the activity's own does (MainActivity's class comment). The room the
 *     system's insets would give the page with the bars shown is the two
 *     fixed heights: the window's top below the status row, the blank band
 *     at its foot. The list's own stock padding stands. WITH THE DECOR
 *     FITTING NONE, NO VIEW OF THE PAGE TAKES ONE, the navigation bar that
 *     stands under the page included: the dialog's content root is
 *     AppCompat's, a FitWindowsLinearLayout with fitsSystemWindows true
 *     (abc_screen_simple.xml, AppCompat 1.7.0, read), which AppCompat makes
 *     an optional fit (AppCompatDelegateImpl.createSubDecor's
 *     makeOptionalFitsSystemWindows), and an optional fit takes an inset
 *     only through the decor's content applier, which a decor fitting no
 *     system window does not have (View.computeSystemWindowInsets; both
 *     recalled, AppCompat's from its sources and AOSP's, not read on this
 *     host); the activity's window stands on the same road.
 *   <li>NOT THE CLOSED QUESTION of a page's window laid between the
 *     system's bars with the main window recoloring them: there the status
 *     bar showed and the grounds divided; here the status bar is hidden and
 *     the one row above the page is ours, on the main page's one ground,
 *     and the bottom bar stands over the page's own blank band, on the
 *     page's own ground (THE BLANK BAND, below), which no other window
 *     recolors.
 *   </ul>
 *   THE SCREEN STAYS ON while a page stands, as under the activity's own
 *   window (MainActivity.onCreate's flag).
 * <li>THE MOTION, ONE STATEMENT FOR EVERY PAGE: A PAGE ENTERS FORWARD AND
 *   LEAVES BACKWARD, WHOLE SCREEN (architect 2026-12-06, after Material's
 *   Transitions page was read to him: "I said settings was canonical on the
 *   assumption that it was implemented correctly. Looks like we didn't
 *   follow the spec."; "In cases where the design overlaps with the main
 *   page, or with other pages, it does seem odd to have it fade in like
 *   that. And grow."). Material's Forward and Backward, "for navigating
 *   between screens at consecutive levels of hierarchy": "A horizontal
 *   sliding motion indicates moving forward or backward between screens ...
 *   Android uses a fade as screens slide" (Transitions, Transition
 *   patterns, read); a page carries no scrim (values/page_shell.xml). Material
 *   Components 1.14.0 builds it as MaterialSharedAxis on X (read):
 *   SlideDistanceProvider moves a screen by
 *   mtrl_transition_shared_axis_slide_distance (30 dp), forward to the left,
 *   backward to the right; FadeThroughProvider takes the outgoing screen's
 *   alpha to 0 over the EASED progress up to its FADE_THROUGH_THRESHOLD
 *   (0.35) and brings the incoming one's from 0 over the rest; both on the
 *   theme's motionDurationLong1 (m3_sys_motion_duration_long1, 450 ms) and
 *   motionEasingEmphasizedInterpolator (m3_sys_motion_easing_emphasized),
 *   MaterialSharedAxis' DEFAULT_THEMED_DURATION_ATTR and
 *   DEFAULT_THEMED_EASING_ATTR, which MaterialVisibility hands the whole
 *   AnimatorSet. The class is a transition of a view's visibility and a
 *   page is a window of its own, so the two screens stand on the class's
 *   parts:
 *   <ul>
 *   <li>THE PAGE'S WINDOW runs its half as the window's animation
 *     (values/page_shell.xml's Animation.Warptempo.Page):
 *     anim/page_forward_enter.xml in from the right as the window first shows,
 *     anim/page_backward_exit.xml out to the right at the close, their
 *     alphas the provider's arithmetic written on the elapsed fraction
 *     (interpolator/page_fade_through_appear.xml and
 *     page_fade_through_disappear.xml say how). The system runs it,
 *     scaled by the system's window animation scale.
 *   <li>THE MAIN PAGE (layout/main.xml's main_page: the two rows, the
 *     canvas and the blank band) runs the other half on the library's providers themselves
 *     (mainPageHalf): forward, sliding left and fading out; backward,
 *     sliding back from the left and fading in. THE STATUS ROW TAKES NO
 *     PART IN EITHER HALF: it is main_page's sibling, not its child
 *     (layout/main.xml's THE STATUS ROW STANDS OUTSIDE main_page), and
 *     stands at rest, opaque, through both, the page's window, laid below
 *     it, never crossing it in its slide and fade.
 *     main_page never becomes invisible or gone (a SurfaceView not visible
 *     gives up its surface, CanvasView's head). THE CANVAS FADES ON ITS OWN
 *     ALPHA, beside main_page's: an ancestor's alpha never reaches a
 *     SurfaceView's surface, which shows through the hole its view punches
 *     at the view's OWN alpha (SurfaceView.clearSurfaceViewPort; HWUI's
 *     RenderNodeDrawable punches a layer's holes into its parent at that
 *     recorded alpha; AOSP android-15.0.0_r1, read; SurfaceView's class
 *     comment: from Android 14 a Z-below SurfaceView's alpha "is applied to
 *     the hole punch directly"). So the canvas view runs the same fade, and
 *     the hole, cut only that far, lets the window's ground under it,
 *     colorSurface (values/themes.xml's windowBackground), show as the rows
 *     fade on the same ground; the surface itself is never touched, neither
 *     resized nor given up, and the native side paints on.
 *   <li>EACH SCREEN CARRIES ITS BANDS' GROUNDS; THE CLOCK STAYS WHERE IT IS
 *     (architect 2026-12-06, of the strip of the main page's band standing
 *     at the left of the bars as a page came: "there is an asymmetry
 *     there"; and the ruling: "Basically leave the clock and the taskbar
 *     where they are, but move the background since we're the ones setting
 *     that", after a stock Google app on his phone, where "the clock stays
 *     where it is. The background just moves out from under it": his word
 *     of that app, the nearest analog, level 5, not read; said of the
 *     system's clock and taskbar: true of our clock, the status bar hidden
 *     under every page, architect 2026-12-09, and of the system's taskbar
 *     itself, which stands under every screen, architect 2026-12-10). THE
 *     TOP BAND IS ONE GROUND UNDER ONE ROW FOR EVERY SCREEN: the status
 *     row of ours, on the main window's colorSurface, stands at rest above
 *     both screens through both halves,
 *     and no page's window reaches it (THE WINDOW). THE BOTTOM'S CHANGE OF
 *     GROUND, from the main page's blank band, the main window's surface, to
 *     a page's foot row and its blank band, the bands' role, one ground
 *     (architect 2026-12-07: "just make sure to nail the transition that the
 *     bar now needs to transition at the bottom ... the background needs to
 *     transition"), IS THE PAGE'S OWN SLIDE AND FADE THROUGH: THE PAGE'S
 *     BLANK BAND IS THE PAGE'S OWN VIEW AND TRAVELS WITH THE PAGE'S WINDOW,
 *     THE FOOT ROW ON IT, the whole window one surface under one transform
 *     and one alpha, so the band comes in from the right as the page's
 *     alpha rises from 0 and leaves to the right as it falls to 0, no frame
 *     showing one screen's ground under the other screen's foot, nothing at
 *     the motion's ends but alpha 0 or the page at rest. THE SYSTEM'S BOTTOM
 *     BAR STANDS STILL THROUGH BOTH HALVES, over the main page's blank band
 *     and over a page's alike, its own ground transparent, so the ground
 *     under it is the band that travels: the page's with the page's window,
 *     the main page's with the main page's half. The system's bars are the
 *     system's windows above the app's and nothing of ours touches them.
 *   </ul>
 *   THE TWO HALVES SHARE A START. THE FORWARD HALF STARTS AT THE PAGE'S
 *   WINDOW'S FIRST FRAME (ViewTreeObserver.registerFrameCommitCallback on
 *   its decor view: ViewRootImpl.performDraw takes the callbacks once, and
 *   they run on the UI thread, posted at the front of its queue, when the
 *   frame has been handed to the swap chain; that first draw is the one the
 *   window manager waits on to start the window's enter animation,
 *   ViewRootImpl's report of it reaching
 *   WindowStateAnimator.finishDrawingLocked and then
 *   WindowState.performShowLocked's applyEnterAnimationLocked; AOSP
 *   android-15.0.0_r1, read). The page's first traversal, behind that
 *   frame, its layout the most of it, holds the UI thread about 70 ms on
 *   the tablet (2026-12-06), longer than the fade through's outgoing part
 *   (0.161 of the 450 ms, interpolator/page_fade_through_disappear.xml), so
 *   a half started at the show would lose its fade to that traversal. THE
 *   BACKWARD HALF STARTS AT THE DISMISS, the window's exit animation
 *   starting with it. A page closed before its first frame drops the
 *   pending start and runs no backward half: nothing moved, and the page's
 *   window never showed.
 *   BOTH ENDS EXACT: the providers' own end restores the rest values (alpha
 *   1, translation 0), so under a standing page main_page stands at rest
 *   beneath an opaque window, and the leave's half starts from alpha 0 and
 *   the slide distance, as the glass shows it, the page over everything. A
 *   motion still running when the next starts (a page left within the
 *   duration of its open) is cancelled first, its end restoring the rest
 *   values the next starts from. Under the system's "Remove animations"
 *   (ValueAnimator.areAnimatorsEnabled false) the main page does not move,
 *   as the window animation does not run.
 * <li>THE WAY OUT, ONE ROAD: the page hands the shell its leave, and THE
 *   BAR'S BACK ARROW AND THE SYSTEM'S BACK BOTH RUN IT. Back reaches it
 *   through a callback always enabled on the dialog's
 *   OnBackPressedDispatcher (ComponentDialog.onBackPressed hands every Back
 *   to the dispatcher, whose fallback, the dialog's cancel, runs only where
 *   no enabled callback stands; androidx.activity 1.8.0, read), so THE
 *   DIALOG NEVER CLOSES ITSELF: the leave sends the page's command and the
 *   next model closes the page (UiHub's class comment: a surface never
 *   closes a page by itself). A PAGE'S OUTSIDE IS THE STATUS ROW'S STRIP,
 *   AND A TOUCH THERE DOES NOTHING (architect 2026-12-09, the page laid
 *   below the row): the dialog is NOT CANCELED ON A TOUCH OUTSIDE
 *   (Dialog.setCanceledOnTouchOutside(false), stated at the build: only
 *   the model closes a page), and the touch never reaches the main page,
 *   the window keeping the dialog's default touch modality, TOUCH-MODAL (no
 *   FLAG_NOT_TOUCH_MODAL: a touch-modal window takes every touch in its
 *   activity's task, its own bounds or not, so no window behind it is
 *   handed one; the Android platform's documentation of the flag, level 3,
 *   not read on this host); the status row presses nothing either way.
 * <li>THE TOP BAR (layout/page_shell.xml: the library's documented
 *   arrangement, the lift's account, the spec's geometry): the back arrow,
 *   ic_arrow_back_filled, and the page's title; the bar follows the list
 *   (PageBarLift) and never lifts over a picture.
 * <li>THE CONTENT, one of two (layout/page_shell.xml lays both in the bar's
 *   arrangement and says why): LIST, a RecyclerView the page gives its
 *   layout manager and adapter; or PICTURE, a stock ImageView the page
 *   fills (the score's page).
 * <li>THE FOOT ROW, where the page has one: a band, Material's docked
 *   toolbar's height, 64 dp (m3_comp_toolbar_docked_container_height, the
 *   minHeight of Material Components 1.14.0's
 *   Base.Widget.Material3.DockedToolbar; architect 2026-12-01: the scrubs
 *   get their room; architect 2026-12-07: the foot keeps its ground, "it
 *   needs a bar there"), wearing the bands' role, the app's bandColor, THE
 *   BLANK BAND under it with it (values/themes.xml's
 *   Base.Theme.Warptempo.Window owns the rule), its glyph keys and its words
 *   the docked toolbar's (values/styles.xml's Widget.Warptempo.FootKey and
 *   Widget.Warptempo.FootWord), its one main act where it has one the
 *   filled button (Widget.Warptempo.FootMain), with THE ROWS' OWN ENDS,
 *   4 dp at each (layout/main.xml's head owns the rule for every row of
 *   keys); its content the page's layout, inflated into it
 *   (layout/scrub_foot.xml, layout/presets_bpm_foot.xml).
 * <li>THE BLANK BAND, EVERY PAGE'S (architect 2026-12-09: "on both the main
 *   page and the other pages, the taskbar should have enough room to show
 *   up completely. Just enough room and no more"): the page's last view,
 *   under the foot row where there is one, as tall as the system's
 *   navigation bar (the taskbar on this tablet), the main page's blank
 *   band's own number (MainActivity.seatPage, pageBandHeightPx), holding
 *   nothing and pressing nothing, THE SYSTEM'S BOTTOM BAR STANDING OVER IT
 *   ALWAYS (architect 2026-12-10), so THE BAND IS THE BAR'S GROUND, the
 *   bar's own transparent; its ground the bands' role under a foot row, so
 *   the row, the band and the bar's ground read as one, and the window's
 *   colorSurface on a page with none (layout/page_shell.xml's THE BLANK
 *   BAND).
 * <li>THE HOVER (HoverLayer.seat on the page's window at its show) and THE
 *   NOTICES' ANCHOR (UiHub.inFront: the page is the window in front, its
 *   timed cards above the foot row where there is one, else above the blank
 *   band: the window's content frame reaches the screen's bottom, no inset
 *   holding it above the taskbar, and the band keeps a card above the
 *   taskbar). Both read the page's own window.
 * </ul>
 */
final class PageShell {

    private final UiHub hub;
    private final AppCompatDialog dialog;
    private final MaterialToolbar bar;
    private final RecyclerView list;
    private final ImageView picture;
    private final ViewGroup foot;
    private final View band;

    /** A page whose content is a list (list()). */
    static final int LIST = 0;
    /** A page whose content is a picture (picture()). */
    static final int PICTURE = 1;

    /**
     * A page titled `title`, its content LIST or PICTURE, its foot row's
     * content `footLayout` (0 for no foot row), whose way out is `leave`;
     * built, not yet shown.
     */
    PageShell(UiHub hub, int title, int content, int footLayout, Runnable leave) {
        this.hub = hub;
        dialog = new AppCompatDialog(hub.activity(), footLayout != 0
                ? R.style.ThemeOverlay_Warptempo_Page_Foot
                : R.style.ThemeOverlay_Warptempo_Page);
        dialog.setContentView(R.layout.page_shell);
        // THE WINDOW BELOW THE STATUS ROW, TAKING NO INSET (the class
        // comment's THE WINDOW): the full width, the height seatPage keeps,
        // at the screen's bottom, its frame the screen's whatever bar shows;
        // nothing asked of the bars.
        final MainActivity main = (MainActivity) hub.activity();
        final Window window = dialog.getWindow();
        final WindowManager.LayoutParams params = window.getAttributes();
        params.width = ViewGroup.LayoutParams.MATCH_PARENT;
        params.height = main.pageWindowHeightPx();
        params.gravity = Gravity.BOTTOM;
        params.setFitInsetsTypes(0);
        window.setAttributes(params);
        WindowCompat.setDecorFitsSystemWindows(window, false);
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        // THE STATUS ROW'S STRIP IS THE PAGE'S OUTSIDE, AND A TOUCH THERE
        // DOES NOTHING (the class comment's THE WAY OUT).
        dialog.setCanceledOnTouchOutside(false);
        dialog.getOnBackPressedDispatcher().addCallback(new OnBackPressedCallback(true) {
            @Override
            public void handleOnBackPressed() {
                leave.run();
            }
        });

        bar = dialog.findViewById(R.id.page_shell_bar);
        bar.setTitle(title);
        bar.setNavigationOnClickListener(v -> leave.run());

        final RecyclerView shellList = dialog.findViewById(R.id.page_shell_list);
        final ImageView shellPicture = dialog.findViewById(R.id.page_shell_picture);
        if (content == LIST) {
            list = shellList;
            PageBarLift.follow(list);
            ((ViewGroup) shellPicture.getParent()).removeView(shellPicture);
            picture = null;
        } else {
            ((ViewGroup) shellList.getParent()).removeView(shellList);
            list = null;
            picture = shellPicture;
        }

        final ViewGroup shellFoot = dialog.findViewById(R.id.page_shell_foot);
        if (footLayout != 0) {
            foot = shellFoot;
            foot.setVisibility(View.VISIBLE);
            LayoutInflater.from(foot.getContext()).inflate(footLayout, foot, true);
        } else {
            foot = null;
        }

        // THE BLANK BAND (the class comment's THE BLANK BAND): the
        // navigation bar's height as seatPage keeps it, the bar standing
        // over it; the foot's ground under a foot row, else none of its own.
        band = dialog.findViewById(R.id.page_shell_band);
        final ViewGroup.LayoutParams bandParams = band.getLayoutParams();
        bandParams.height = main.pageBandHeightPx();
        band.setLayoutParams(bandParams);
        if (foot != null) {
            band.setBackgroundColor(MaterialColors.getColor(band, R.attr.bandColor));
        }
    }

    /** The top bar: the page names its arrow (the leave's word). */
    MaterialToolbar bar() {
        return bar;
    }

    /**
     * THE WAY OUT OF A PAGE WHOSE OVERLAY HAS A SCRUB, the render player's
     * and the score's (src/gui/app_state.h's THE LEAVE WORDS: an overlay
     * with a scrub leaves by its lit opener alone, architect 2026-11-11): the
     * tap of the roster key named `opener`, the glyph it wears carried as
     * every key tap carries it (the native side refuses it where the opener
     * is not live, under a question). The page hands it to the shell as its
     * leave. The leave is the opener's own tap and carries no session
     * (architect 2026-12-07): a second press inside the frame of the close is
     * the opener's press.
     */
    static void tapOpener(UiHub hub, String opener) {
        final UiModels.Roster roster = hub.latest(UiModels.Roster.class);
        final UiModels.Keys faces = hub.latest(UiModels.Keys.class);
        if (roster == null || faces == null) return;
        final int index = roster.indexOf(opener);
        if (index < 0 || index >= faces.keys.size()) return;
        UiCommands.keyTap(index, false, faces.keys.get(index).glyph);
    }

    /**
     * Such a page's arrow named by its opener's tooltip, which reads the
     * leave word there (overlay_leave_word); called at the page's build and
     * at every KEYS model while it stands.
     */
    void nameArrowByOpener(String opener) {
        final UiModels.Roster roster = hub.latest(UiModels.Roster.class);
        final UiModels.Keys faces = hub.latest(UiModels.Keys.class);
        if (roster == null || faces == null) return;
        final int index = roster.indexOf(opener);
        if (index < 0 || index >= faces.keys.size()) return;
        bar.setNavigationContentDescription(faces.keys.get(index).tooltip);
    }

    /** The page's list; null on a page with none. */
    RecyclerView list() {
        return list;
    }

    /** The page's picture; null on a page with none. */
    ImageView picture() {
        return picture;
    }

    /** A view of the page's own, its foot row's content among them. */
    <T extends View> T find(int id) {
        return dialog.findViewById(id);
    }

    /**
     * The page on screen, once, after the page has filled it: the window in
     * front, its notices above its foot row, its controls' hover seated.
     */
    void show() {
        dialog.show();
        final Animator forward = mainPageHalf(hub, true);
        if (forward != null) {
            dialog.getWindow().getDecorView().getViewTreeObserver()
                    .registerFrameCommitCallback(() -> {
                        if (mainPageMotion == forward && !forward.isStarted()) {
                            forward.start();
                        }
                    });
        }
        hub.inFront(dialog, foot != null ? foot : band);
        HoverLayer.seat(dialog);
    }

    /** The page taken down, the model having said so. */
    void close() {
        dialog.dismiss();
        if (mainPageMotion != null && !mainPageMotion.isStarted()) {
            mainPageMotion = null;
            return;
        }
        final Animator backward = mainPageHalf(hub, false);
        if (backward != null) backward.start();
    }

    // THE MAIN PAGE'S MOTION, one for every page, since the main page is one
    // (the class comment's THE MOTION): a forward half built at a show and
    // PENDING, not started, until the page's window's first frame; then
    // running; or a backward half running from a close; null at rest (a
    // motion's end empties it). A late frame callback starts only the
    // pending half it was registered for.
    private static Animator mainPageMotion;

    /**
     * THE MAIN PAGE'S HALF OF THE MOTION (the class comment's THE MOTION):
     * forward, main_page and the canvas leave
     * as MaterialSharedAxis(X, forward) takes a disappearing view out;
     * backward, they return as
     * MaterialSharedAxis(X, backward) brings an appearing one in. Built as
     * MaterialVisibility.createAnimator builds it (Material Components
     * 1.14.0, read): the slide's provider and the fade through's, played
     * together by AnimatorSetCompat.playTogether, the set given the theme's
     * duration and easing the way TransitionUtils.maybeApplyThemeDuration and
     * maybeApplyThemeInterpolator resolve them (MotionUtils), the fallbacks
     * the very resources the theme's two attributes name; the slide's
     * provider builds one animator for main_page, the fade through's one
     * for main_page and one for the canvas view, all on the set's one
     * clock. The status row is no part of it, main_page's sibling (the class
     * comment's EACH SCREEN CARRIES ITS BANDS' GROUNDS). The motion standing is
     * cancelled first, its end restoring the rest values the new half is
     * built from; the new half is seated in mainPageMotion and handed back
     * unstarted (the caller starts it, the class comment's THE TWO HALVES
     * SHARE A START), null under "Remove animations".
     */
    private static Animator mainPageHalf(UiHub hub, boolean forward) {
        if (mainPageMotion != null) mainPageMotion.cancel();
        mainPageMotion = null;
        if (!ValueAnimator.areAnimatorsEnabled()) return null;
        final ViewGroup root = hub.root();
        final View page = root.findViewById(R.id.main_page);
        final View canvas = root.findViewById(R.id.canvas);
        final SlideDistanceProvider slide =
                new SlideDistanceProvider(forward ? Gravity.END : Gravity.START);
        final FadeThroughProvider fade = new FadeThroughProvider();
        final List<Animator> parts = new ArrayList<>();
        if (forward) {
            parts.add(slide.createDisappear(root, page));
            parts.add(fade.createDisappear(root, page));
            parts.add(fade.createDisappear(root, canvas));
        } else {
            parts.add(slide.createAppear(root, page));
            parts.add(fade.createAppear(root, page));
            parts.add(fade.createAppear(root, canvas));
        }
        final AnimatorSet set = new AnimatorSet();
        AnimatorSetCompat.playTogether(set, parts);
        final Context context = hub.activity();
        set.setDuration(MotionUtils.resolveThemeDuration(
                context, com.google.android.material.R.attr.motionDurationLong1,
                context.getResources().getInteger(
                        com.google.android.material.R.integer.m3_sys_motion_duration_long1)));
        set.setInterpolator(MotionUtils.resolveThemeInterpolator(
                context, com.google.android.material.R.attr.motionEasingEmphasizedInterpolator,
                android.view.animation.AnimationUtils.loadInterpolator(
                        context,
                        com.google.android.material.R.interpolator.m3_sys_motion_easing_emphasized)));
        set.addListener(new AnimatorListenerAdapter() {
            @Override
            public void onAnimationEnd(Animator animation) {
                if (mainPageMotion == set) mainPageMotion = null;
            }
        });
        mainPageMotion = set;
        return set;
    }
}
