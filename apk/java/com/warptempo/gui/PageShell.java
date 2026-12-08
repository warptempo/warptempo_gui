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
import androidx.recyclerview.widget.RecyclerView;
import com.google.android.material.animation.AnimatorSetCompat;
import com.google.android.material.appbar.MaterialToolbar;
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
 *   MOTION names, nothing moving for the keyboard, the spec's back arrow;
 *   the bars the activity's, colorSurface), its child
 *   ThemeOverlay.Warptempo.Page.Foot on a page with a foot row (the
 *   navigation bar the bands' role, the foot's band beside it); laid
 *   MATCH_PARENT both ways. THE SCREEN STAYS ON while a page
 *   stands, as under the activity's own window (MainActivity.onCreate's
 *   flag).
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
 *   <li>THE MAIN PAGE (layout/main.xml's main_page: the status row, the
 *     two rows, the canvas and the blank band) runs the other half on the library's providers themselves
 *     (mainPageHalf): forward, sliding left and fading out; backward,
 *     sliding back from the left and fading in.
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
 *   <li>EACH SCREEN CARRIES ITS BANDS' GROUNDS; THE SYSTEM'S OWN CONTENT OF
 *     THE BARS STAYS (architect 2026-12-06, of the strip of the main
 *     page's band standing at the left of the bars as a page came: "there is
 *     an asymmetry there"; and the ruling: "Basically leave the clock and
 *     the taskbar where they are, but move the background since we're the
 *     ones setting that", after a stock Google app on his phone, where "the
 *     clock stays where it is. The background just moves out from under
 *     it": his word of that app, the nearest analog, level 5, not read). A
 *     window's status bar and navigation bar (on the tablet, the taskbar's
 *     area) are grounds its decor draws as two views of its own beside the
 *     content, android.R.id.statusBarBackground and
 *     navigationBarBackground (DecorView's mStatusColorViewState and
 *     mNavigationColorViewState, made and colored by updateColorViewInt;
 *     AOSP android-15.0.0_r1, read). THE PAGE'S WINDOW'S two go with its
 *     window's animation, the whole window one surface under one transform
 *     and one alpha: so A FOOT ROW'S BAND AND THE NAVIGATION BAR'S GROUND
 *     UNDER IT TRAVEL AS ONE, and the change of the bottom's ground from
 *     the main page's surface to a foot's band (architect 2026-12-07: "just
 *     make sure to nail the transition that the bar now needs to transition
 *     at the bottom ... the background needs to transition") IS THE PAGE'S
 *     OWN SLIDE AND FADE THROUGH: the band comes in from the right as the
 *     page's alpha rises from 0 and leaves to the right as it falls to 0,
 *     no frame showing one screen's ground at the taskbar under the other
 *     screen's foot, nothing at the motion's ends but alpha 0 or the page
 *     at rest. THE MAIN WINDOW'S TWO are colorSurface over the decor's own
 *     background, the window background, colorSurface, which spans the bars'
 *     areas too (DecorView.updateBackgroundDrawable insets it only for a
 *     window that does not draw its bars' backgrounds, read): one ground
 *     with the main page's (values/themes.xml's window items), so they stand
 *     and no half moves them, nothing of them being a ground of their own to
 *     show moving. The clock, the icons and the taskbar are the system's
 *     windows above the app's and nothing of ours touches them.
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
 *   closes a page by itself). A page has no outside to tap.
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
 *   needs a bar there"), wearing the bands' role, the app's bandColor, the
 *   navigation bar beside it with it (values/themes.xml's
 *   Base.Theme.Warptempo.Window owns the rule), its glyph keys and its words
 *   the docked toolbar's (values/styles.xml's Widget.Warptempo.FootKey and
 *   Widget.Warptempo.FootWord), its one main act where it has one the
 *   filled button (Widget.Warptempo.FootMain), with THE ROWS' OWN ENDS,
 *   4 dp at each (layout/main.xml's head owns the rule for every row of
 *   keys); its content the page's layout, inflated into it
 *   (layout/scrub_foot.xml, layout/presets_bpm_foot.xml).
 * <li>THE HOVER (HoverLayer.seat on the page's window at its show) and THE
 *   NOTICES' ANCHOR (UiHub.inFront: the page is the window in front, its
 *   timed cards above the foot row where there is one).
 * </ul>
 */
final class PageShell {

    private final UiHub hub;
    private final AppCompatDialog dialog;
    private final MaterialToolbar bar;
    private final RecyclerView list;
    private final ImageView picture;
    private final ViewGroup foot;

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
        final Window window = dialog.getWindow();
        window.setLayout(ViewGroup.LayoutParams.MATCH_PARENT,
                         ViewGroup.LayoutParams.MATCH_PARENT);
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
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
        hub.inFront(dialog, foot);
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
     * clock. The main window's two bar strips are no part of it (the class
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
