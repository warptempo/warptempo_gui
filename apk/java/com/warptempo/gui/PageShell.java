package com.warptempo.gui;

import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowManager;
import android.widget.ImageView;
import androidx.activity.OnBackPressedCallback;
import androidx.appcompat.app.AppCompatDialog;
import androidx.recyclerview.widget.RecyclerView;
import com.google.android.material.appbar.MaterialToolbar;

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
 *   why: not floating, colorSurface, the library's dialog dim round the page
 *   while its window animates, the status bar colorSurface, the library's
 *   dialog animation, nothing moving for the keyboard, the spec's back
 *   arrow), its child ThemeOverlay.Warptempo.Page.NoFoot on a
 *   page with no foot row (the navigation bar colorSurface, no band beside
 *   it); laid MATCH_PARENT both ways. THE SCREEN STAYS ON while a page
 *   stands, as under the activity's own window (MainActivity.onCreate's
 *   flag).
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
 *   get their room), wearing the bands' role, the app's bandColor, the
 *   navigation bar beside it with it (values/themes.xml's
 *   Base.Theme.Warptempo.Window owns the rule), with THE ROWS' OWN ENDS,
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
                ? R.style.ThemeOverlay_Warptempo_Page
                : R.style.ThemeOverlay_Warptempo_Page_NoFoot);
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
     * leave.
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
        hub.inFront(dialog, foot);
        HoverLayer.seat(dialog);
    }

    /** The page taken down, the model having said so. */
    void close() {
        dialog.dismiss();
    }
}
