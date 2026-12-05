package com.warptempo.gui;

import android.view.Gravity;
import android.view.LayoutInflater;
import android.view.Menu;
import android.view.MenuItem;
import android.view.View;
import android.view.ViewGroup;
import android.widget.TextView;
import androidx.activity.OnBackPressedCallback;
import androidx.appcompat.app.AppCompatActivity;
import androidx.appcompat.view.menu.MenuBuilder;
import androidx.appcompat.view.menu.MenuPopupHelper;
import com.google.android.material.badge.BadgeDrawable;
import com.google.android.material.badge.BadgeUtils;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.loadingindicator.LoadingIndicator;
import com.google.android.material.slider.Slider;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * THE MAIN PAGE'S MATERIAL HALF (architect 2026-11-29, the port to real
 * Material 3 components; "I like layout 2"): the two rows of res/layout/
 * main.xml around the canvas (CanvasView, the native side's to paint).
 *
 * <p>THE TOP ROW, left to right: Open; THE PIECE'S NAME ALONE (the BAR
 * section's `title`: "550 - 1"; a name too long for the room ends in the
 * stock single-line ellipsis); THE UPDATE'S INDICATOR, its seat held
 * whether it shows or not (below); Save, Undo, Redo, Render; Zoom In, Zoom
 * Out, Magnify, the PLAY MODE family; Trim, Presets, the ITERATIONS family;
 * Play Renders, Read-Only, Score, Settings, Release (architect 2026-12-02);
 * History; the three PAIRS, Source / Target, Warp / Phase Reset and A / B,
 * the row's last. THE BOTTOM ROW:
 * the timestamp at the left (the TIMESTAMP section), then flush right, one
 * run of keys with no gap between its groups (res/layout/main.xml's head):
 * the PHASE RESET CLIPBOARD family; Go to Start, Go to End; the
 * eight marker verbs; Down, Up, Previous Marker, Next Marker;
 * Center, Left, Right, Play. MAGNIFY SITS IN THE TOP ROW AFTER ZOOM OUT
 * (architect 2026-12-03: "mag icon returned to top row"): with the
 * magnification's inner core its lamp is a display mode read with the
 * waveform, and what is read stands at the top, what is pressed at the
 * bottom.
 *
 * <p>THE UPDATE'S INDICATOR (architect 2026-12-04: the target's update shows
 * an indicator; of its seat and size, "i'd want 24dp if that is spec. next
 * to title would be firts choice"): right after the name's last letter, 8 dp
 * on (the planner's pick, his to correct), at the spec's minimum size, the
 * container 24 dp and the shape 19 dp (res/layout/main.xml's head, THE NAME
 * AND ITS INDICATOR, owns the seat, the gap and the size, with the spec's
 * sentences as read), Material's LoadingIndicator, shown while the BAR
 * section's `updating`
 * stands (write_bar says when: the target's preview rendering in target
 * view, on the main page and in the history view alike). Material's Progress
 * indicators guidelines, the wait table: "Instant (under 200ms): No
 * indicator / Short (between 200ms and 5s): Loading indicator"; the update
 * takes about a second a minute of output, its length unknown, so the
 * indicator is the indeterminate loading indicator. Its seat: those pages
 * put a page's indicator "at the top of a page" or on what loads, and the
 * canvas takes none (a line on it or an indicator floating over it are
 * closed), so it stands in the top row beside the name of what updates. IT
 * IS THE LIBRARY'S AT ITS STYLE'S DEFAULTS BUT ITS SIZE
 * (Widget.Material3.LoadingIndicator, the theme's loadingIndicatorStyle;
 * 1.14.0): its colors the theme's, its
 * show and hide the component's own (LoadingIndicator.show / hide, which
 * switch it VISIBLE / INVISIBLE, the drawable's animation starting and
 * stopping with no show or hide motion), minHideDelay at the library's
 * none. ONE CHOICE AMONG WHAT STOCK OFFERS: a show delay of 200 ms
 * (main.xml's showDelay; the library's default is none), the table's
 * "Instant" row, so an update that ends sooner shows nothing (hide() before
 * the delayed show runs takes it back, LoadingIndicator.hide). Its words are
 * its content description alone, "Updating the target" (the Progress
 * indicators accessibility page: the label names the process and the content
 * it affects); no words stand on screen (ui_snapshot.h's head, NO STANDING
 * LINE). It presses nothing, takes no focus, wears no tooltip and no hover.
 * While it shows, the window redraws at the panel's rate for its animation,
 * the cost of an update alone, while the target's preview is stale and no
 * play of it can start (GuiTargetRender::preview_ready); at rest it costs
 * nothing.
 *
 * <p>EVERY ROSTER KEY ON A ROW IS BOUND BY NAME (UiKeys.bind, which owns its
 * face, tap, hold and tooltip), through KEYS below; every other roster key
 * is an item of a family's menu. The system's hover names are always on, so
 * the roster has no tooltip lamp (architect 2026-11-29).
 *
 * <p>THE THREE FAMILIES (architect 2026-11-29: "Number 4, agree"): ONE KEY EACH
 * that opens a stock popup menu (AppCompat's PopupMenu as it composes
 * itself, the Material 3 menu under the theme, its icons shown; Family.show
 * says why from its two parts): PLAY MODE (Normal, Follow,
 * Restrict: a radio, Normal neither lamp lit), ITERATIONS (BPM Iterations,
 * Grid Iterations, Flatten, Flatten into One) and PHASE RESET CLIPBOARD
 * (Copy, Paste, Paste State). A FAMILY KEY WEARS A GLYPH OF ITS OWN, ONE NO
 * ITEM OF ITS MENU WEARS (architect 2026-12-02: the key "that sits on the top
 * row, that should have a different face from all the others"): PLAY MODE
 * play_circle, ITERATIONS layers, PHASE RESET CLIPBOARD assignment
 * (res/layout/main.xml; tools/icons/material_symbols.txt), so the key never
 * reads as one of its items. IT ALWAYS WEARS THAT DRAWING AND
 * IS LIT AS A LAMP WHILE A MEMBER OF ITS MENU IS LIT (architect 2026-12-01:
 * "just light it as a lamp if either follow or restrict is on"; confirmed
 * 2026-12-02): checked, its own glyph's toggle (res/layout/main.xml), as
 * every lit key of the rows. Material's Menus guidelines: "Choosing a menu
 * option doesn't change the icon generating the menu"; its Icon buttons
 * guidelines: "Use toggle icon buttons when the icon can be selected", and
 * not "for actions that don't have a selected state, such as an icon button
 * for an overflow menu": a family with a lit member has one. So PLAY MODE is
 * lit while Follow or Restrict is, ITERATIONS while Grid Iterations is (or
 * BPM Iterations' opener, under its own page), and PHASE RESET CLIPBOARD,
 * whose members never stand lit, never is: it is a default icon button and
 * wears its glyph's filled face alone (THE DRAWINGS, below). AN
 * ITEM IS ITS ROSTER KEY'S TAP (UiCommands.keyTap with the glyph the key
 * wears), enabled where the key is live and checked where it is lit, as
 * the KEYS model stood when the menu opened. A KEY'S TWIN LIVES ON ITS HOLD
 * ALONE (architect 2026-11-29: "the hover pop-up will tell about the long
 * press, in which case we don't need a doubled entry in the menu"), so only
 * a twin whose key is itself a menu item is an item, sent held and enabled
 * where the key's hold line stands: Flatten into One, Paste State. A
 * family key is live where any of its items is, and stands where any of its
 * members stands. Its hover name is the family's (main_page_strings.xml).
 *
 * <p>THE PAIRS stay pairs, both members shown (architect 2026-11-29: "I
 * prefer the pairs"): each a connected button group whose two members are
 * two roster keys, their checked state their lit bit, so the group shows
 * what KEYS says and decides nothing (a press on the lit member sends its
 * tap, which the native side answers with nothing: a single selection
 * required, architect 2026-12-01). Every key's and member's hover is
 * HoverLayer's, seated once at the attach.
 *
 * <p>THE ONE DIRTY DOT: Material's badge with no number on SAVE alone (the
 * KEYS section's `badge`; architect 2026-12-02: the History key, a view
 * toggle, wears none): the markers against the last save on the main page,
 * and against the last commit in the history view (write_keys and the two
 * predicates it names say what each compares).
 *
 * <p>THE HISTORY VIEW KEEPS ITS WHOLE WALK (architect 2026-11-29): a key
 * stands on its row exactly while the KEYS section says it is seated in the
 * view that stands, so the view's stand-ins (Revert and Load in Place in
 * Undo's group, Cumulative and Session History in the iteration group,
 * Older and Newer in Left's and Right's seats) take the seats of the keys
 * the view hides; a group with no key standing stands with them. Only the
 * rows relay for it; the canvas never does (main.xml's head).
 *
 * <p>THE SCORE VIEWER'S ROW: while the score viewer is the overlay
 * (UiModels.Overlay.OWNER_SCORE), its own row shows its buttons where the
 * main page's bottom row stands, as keys in the model's order (Reset, Set as Start and
 * Set as End before Material's Slider, the rest after its label), each the
 * overlay act of the session it was built from, held where its hold line
 * stands; THE SLIDER is the SCRUB section's (Scrub commands, a time scrub
 * on its fraction of the length, a page scrub on its page index), its stock
 * floating value label, shown while the knob is held, worded as the place
 * the drop goes to (the time, or the page's number: Scrub.positionWords),
 * and THE LABEL beside it the scrub's clock or its page cell, as the model
 * spells them. The page
 * itself stays on the canvas. THE ROW STANDS TALLER THAN THE BOTTOM ROW, OVER
 * THE PAGE'S FOOT (architect 2026-12-01, the scrubs get their room;
 * res/layout/main.xml's head gives its height and the score page's box that
 * stands shorter for it): it takes the pen wherever it stands, and the timed
 * cards stand above it while it shows (attachScoreRow, onOverlay).
 */
final class MainPageSurface implements UiSurface {

    // THE DRAWINGS: the native drawings' names (src/gui/icons.h) the bound
    // keys wear, to their Material Symbols (tools/icons/material_symbols.txt
    // names what each serves, and its head the faces' rule, Material 3's
    // Icon buttons guidelines; architect 2026-12-01, "Accept all"): a key
    // that can stand lit, a toggle, wears its glyph's toggle selector, the
    // outlined face unchecked and the filled one checked, or the semibold one
    // where the glyph has no filled face of its own (the list's head says
    // which rule and why; architect 2026-12-02); every other key, a
    // default icon button, wears the filled face alone. THE TAB PAIR'S
    // TWO ARE LETTERS (its members' labels), so TabA and TabB have no row:
    // their keys are bound with no table (LETTERED, UiKeys.bind's null).
    private static final UiKeys.Icons ICONS = new UiKeys.Icons()
            .put("DocumentOpen", R.drawable.ic_folder_open_toggle)
            .put("DocumentSave", R.drawable.ic_save_filled)
            .put("VcsPull", R.drawable.ic_cloud_download_filled)
            .put("NetworkConnect", R.drawable.ic_cloud_sync_filled)
            .put("VcsCommit", R.drawable.ic_commit_filled)
            .put("EditUndo", R.drawable.ic_undo_filled)
            .put("EditRedo", R.drawable.ic_redo_filled)
            .put("MediaRecord", R.drawable.ic_fiber_manual_record_filled)
            .put("DialogCancel", R.drawable.ic_cancel_filled)
            .put("DocumentRevert", R.drawable.ic_restore_page_filled)
            .put("DialogOkApply", R.drawable.ic_check_filled)
            .put("ZoomIn", R.drawable.ic_zoom_in_filled)
            .put("ZoomOut", R.drawable.ic_zoom_out_filled)
            .put("ZoomInY", R.drawable.ic_expand_toggle)
            .put("EditCut", R.drawable.ic_content_cut_toggle)
            .put("Bookmarks", R.drawable.ic_bookmarks_toggle)
            .put("BlackSum", R.drawable.ic_functions_toggle)
            .put("DeepHistory", R.drawable.ic_manage_history_toggle)
            .put("AudioHeadphones", R.drawable.ic_headphones_toggle)
            .put("Lock", R.drawable.ic_lock_toggle)
            .put("ViewMediaLyrics", R.drawable.ic_menu_book_toggle)
            .put("SettingsConfigure", R.drawable.ic_settings_toggle)
            .put("BluetoothPaired", R.drawable.ic_bluetooth_connected_toggle)
            .put("ShallowHistory", R.drawable.ic_history_toggle)
            .put("ViewMediaTrack", R.drawable.ic_input_toggle)
            .put("ViewMediaVisualization", R.drawable.ic_output_toggle)
            .put("Speedometer", R.drawable.ic_speed_toggle)
            .put("ChronometerStart", R.drawable.ic_restart_alt_toggle)
            .put("MediaSkipBackward", R.drawable.ic_skip_previous_filled)
            .put("MediaSkipForward", R.drawable.ic_skip_next_filled)
            .put("ListAdd", R.drawable.ic_add_filled)
            .put("ListRemove", R.drawable.ic_delete_filled)
            .put("ViewHidden", R.drawable.ic_visibility_off_filled)
            .put("InsertLink", R.drawable.ic_link_filled)
            .put("Link", R.drawable.ic_add_link_filled)
            .put("GoJumpDeclaration", R.drawable.ic_jump_to_element_filled)
            .put("DocumentEdit", R.drawable.ic_edit_filled)
            .put("EditSelect", R.drawable.ic_library_add_check_toggle)
            .put("TransformMoveVertical", R.drawable.ic_swap_vert_toggle)
            .put("GoDown", R.drawable.ic_keyboard_arrow_down_filled)
            .put("GoUp", R.drawable.ic_keyboard_arrow_up_filled)
            .put("BboxPrev", R.drawable.ic_keyboard_tab_rtl_filled)
            .put("BboxNext", R.drawable.ic_keyboard_tab_filled)
            .put("ZoomOriginal", R.drawable.ic_center_focus_strong_filled)
            .put("GoPrevious", R.drawable.ic_arrow_back_filled)
            .put("GoNext", R.drawable.ic_arrow_forward_filled)
            .put("GoPreviousViewPage", R.drawable.ic_navigate_before_filled)
            .put("GoNextViewPage", R.drawable.ic_navigate_next_filled)
            .put("MediaPlaybackStart", R.drawable.ic_play_arrow_filled)
            .put("MediaPlaybackStop", R.drawable.ic_stop_filled);

    // THE BOUND KEYS: each row key's view and its roster key, by name.
    private static final int[] KEY_VIEWS = {
        R.id.key_open, R.id.key_save, R.id.key_undo, R.id.key_redo,
        R.id.key_render, R.id.key_revert, R.id.key_load_in_place,
        R.id.key_zoom_in, R.id.key_zoom_out, R.id.key_magnify,
        R.id.key_trim, R.id.key_presets, R.id.key_cumulative, R.id.key_session,
        R.id.key_player, R.id.key_read_only, R.id.key_score,
        R.id.key_settings, R.id.key_release,
        R.id.key_history, R.id.key_source, R.id.key_target, R.id.key_warp,
        R.id.key_phase, R.id.key_tab_a, R.id.key_tab_b,
        R.id.key_skip_back, R.id.key_skip_forward, R.id.key_drop,
        R.id.key_delete, R.id.key_disable, R.id.key_inherit, R.id.key_jump,
        R.id.key_edit, R.id.key_add_sel, R.id.key_value_drag, R.id.key_down,
        R.id.key_up, R.id.key_walk_previous, R.id.key_walk_next,
        R.id.key_center, R.id.key_left, R.id.key_older, R.id.key_right,
        R.id.key_newer, R.id.key_play,
    };
    private static final String[] KEY_NAMES = {
        "OpenProject", "Save", "Undo", "Redo",
        "Render", "HistoryRevert", "IconLoadInPlace",
        "IconZoomIn", "IconZoomOut", "IconWaveformMagnification",
        "IconTrimArm", "IconTrimPresets", "HistoryCumulative", "SessionHistory",
        "IconListen", "IconReadOnly", "IconScore",
        "IconSettings", "IconRelease",
        "IconHistory", "ViewSource", "ViewTarget", "ViewWarp",
        "ViewPhase", "ViewTabA", "ViewTabB",
        "TransportSkipBack", "TransportSkipForward", "IconMarkerDrop",
        "IconMarkerDelete", "IconMarkerDisable", "IconMarkerInherit", "IconJumpToDefiningMarker",
        "IconOpenTextEditor", "IconAddToSelection", "IconValueDrag", "TransportDown",
        "TransportUp", "TransportWalkPrevious", "TransportWalk",
        "IconZoomOriginal", "TransportLeft", "HistoryOlder", "TransportRight",
        "HistoryNewer", "TransportPlayStop",
    };

    // THE KEYS THAT WEAR NO DRAWING, their faces their layout's letters.
    private static final Set<String> LETTERED = Set.of("ViewTabA", "ViewTabB");

    // THE ROWS' GROUPS: a group with no key standing stands with them.
    private static final int[] GROUPS = {
        R.id.group_file, R.id.group_zoom, R.id.group_trim, R.id.group_player,
        R.id.group_history, R.id.pair_audio, R.id.pair_markers, R.id.pair_tab,
        R.id.group_clipboard, R.id.group_skips,
        R.id.group_verbs, R.id.group_walk, R.id.group_nudge,
    };

    // The score viewer's buttons before its slider (the leading three of
    // score_buttons' order, src/gui/overlay_buttons.cpp); the rest follow
    // its label.
    private static final String[] SCORE_LEAD = {"Reset", "SetStart", "SetEnd"};

    private UiHub hub;
    private UiModels.Roster roster;
    private final Map<Integer, String> keyNames = new HashMap<>();
    private final List<Family> families = new ArrayList<>();
    private BadgeDrawable saveBadge;

    // THE SCORE ROW, built from the session and the button names of the
    // OVERLAY model it shows; `scoreTracking` while the slider is held, when
    // the model's position is not applied under the pen; `scoreMoved` when
    // the touch that holds it sent a Move; `scoreAtDrop` from a drop that
    // sent one until the next SCRUB model, the knob left where it was dropped
    // (the stop callback says why).
    private long scoreSession;
    private List<String> scoreNames = new ArrayList<>();
    private final Map<String, MaterialButton> scoreKeys = new HashMap<>();
    private final Map<String, UiModels.Button> scoreFaces = new HashMap<>();
    private UiModels.Scrub scrub;
    private boolean scoreTracking;
    private boolean scoreMoved;
    private boolean scoreAtDrop;
    // The row's slider and label, held; and whether the score viewer is the
    // overlay that stands (the SCRUB section is another overlay's otherwise).
    private Slider scoreSlider;
    private TextView scoreLabel;
    private boolean scoreStands;
    // Whether the history view stands (the BAR section's page).
    private boolean historyStands;
    // The BAR section's update bit as last applied to the indicator.
    private boolean updateShown;

    @Override
    public void attach(UiHub hub) {
        this.hub = hub;
        final ViewGroup root = hub.root();
        final TextView name = root.findViewById(R.id.piece_name);
        final TextView timestamp = root.findViewById(R.id.timestamp);
        final LoadingIndicator update = root.findViewById(R.id.update_indicator);
        hub.subscribe(UiModels.Bar.class, bar -> {
            name.setText(bar.title);
            historyStands = bar.page == UiModels.Bar.PAGE_HISTORY;
            syncBack();
            // THE UPDATE'S INDICATOR, at the bit's two edges alone: a second
            // show() would restart the show delay (LoadingIndicator.show
            // reposts its delayed show).
            if (bar.updating != updateShown) {
                updateShown = bar.updating;
                if (updateShown) update.show();
                else update.hide();
            }
        });
        // The timestamp's words, set only where they differ from what it shows
        // (the section changes at every tick of a play; showScoreScrub says
        // why).
        hub.subscribe(UiModels.Timestamp.class, t -> {
            if (!t.text.contentEquals(timestamp.getText())) timestamp.setText(t.text);
        });

        for (int i = 0; i < KEY_VIEWS.length; ++i) {
            keyNames.put(KEY_VIEWS[i], KEY_NAMES[i]);
            UiKeys.bind(hub, root.findViewById(KEY_VIEWS[i]), KEY_NAMES[i],
                        LETTERED.contains(KEY_NAMES[i]) ? null : ICONS);
        }
        buildFamilies(root);
        // The page's hover, every key and pair member of both rows
        // (HoverLayer.seat; the score row's keys as it lays them out).
        HoverLayer.seat(root);
        saveBadge = badge(root.findViewById(R.id.key_save));

        hub.subscribe(UiModels.Roster.class, r -> {
            roster = r;
            final UiModels.Keys keys = hub.latest(UiModels.Keys.class);
            if (keys != null) onKeys(keys);
        });
        hub.subscribe(UiModels.Keys.class, this::onKeys);
        attachScoreRow(root);
        attachBack();
    }

    // ---- THE SYSTEM'S BACK ------------------------------------------------

    // BACK LEAVES THE PAGE IN FRONT; ON THE BARE MAIN PAGE IT IS THE
    // PLATFORM'S (architect 2026-11-30: stock Android as Google writes it;
    // "stock back"). Every surface that is
    // a window of its own takes Back in that window (the dialogs, the editors
    // among them, the pages, the menus, the keyboard);
    // THE TWO STANDING PAGES THAT ARE NO WINDOW, the score viewer (its page
    // the canvas's, its keys its own row) and the history view (these
    // rows with their stand-ins), take it here: while one stands Back sends
    // ITS OWN LEAVE, the tap its user would make on the key that opened it,
    // the Score key for the viewer and the History key for the view (each
    // tap the page's close, which asks nothing), the glyph the key wears now
    // carried as every key tap carries it (Family.tap, PlayerSurface.leave).
    // The viewer is asked first: it is the page in front wherever it stands.
    // THE CALLBACK IS ENABLED EXACTLY WHILE that key is live, so where its tap
    // would be refused (a question, an editor or the progress page in front,
    // the whole roster published disabled) Back passes on, and with neither
    // page standing no callback is enabled and Back is the framework's own
    // (MainActivity.finishAfterTransition says what it does).
    private final OnBackPressedCallback back = new OnBackPressedCallback(false) {
        @Override
        public void handleOnBackPressed() {
            final UiModels.Keys keys = hub.latest(UiModels.Keys.class);
            final String leave = backLeaveKey();
            if (keys == null || roster == null || leave == null) return;
            final int index = roster.indexOf(leave);
            if (index < 0 || index >= keys.keys.size()) return;
            UiCommands.keyTap(index, false, keys.keys.get(index).glyph);
        }
    };

    // THE ORDER OF THE BACK CALLBACKS ON THE ACTIVITY'S DISPATCHER: the
    // dispatcher asks the newest enabled callback first, and a callback tied
    // to the activity's lifecycle (addCallback with the activity as its
    // owner) is added anew, at the end, at every start, in the order those
    // callbacks were registered, while one added with no owner keeps its
    // place and so falls behind them after a stop and a start. THE ONE
    // CALLBACK ON IT IS THEREFORE TIED TO THE ACTIVITY'S LIFECYCLE: this
    // page's, registered at its attach from onCreate. The activity registers
    // none of its own (MainActivity.finishAfterTransition).
    private void attachBack() {
        final AppCompatActivity activity = hub.activity();
        activity.getOnBackPressedDispatcher().addCallback(activity, back);
    }

    /** The roster key whose tap leaves the page that stands; null for none. */
    private String backLeaveKey() {
        if (scoreStands) return "IconScore";
        if (historyStands) return "IconHistory";
        return null;
    }

    private void syncBack() {
        final UiModels.Keys keys = hub.latest(UiModels.Keys.class);
        final String leave = backLeaveKey();
        final UiModels.Key k = keys == null || leave == null ? null : key(keys, leave);
        final boolean enabled = k != null && k.live();
        if (back.isEnabled() != enabled) back.setEnabled(enabled);
    }

    // ---- THE KEYS: seats, families, the dot -----------------------------

    /** The face of the roster key named `name`, null before it is known. */
    private UiModels.Key key(UiModels.Keys keys, String name) {
        if (roster == null) return null;
        final int i = roster.indexOf(name);
        return i < 0 || i >= keys.keys.size() ? null : keys.keys.get(i);
    }

    private void onKeys(UiModels.Keys keys) {
        if (roster == null) return;
        final ViewGroup root = hub.root();
        for (int id : KEY_VIEWS) {
            final UiModels.Key k = key(keys, keyNames.get(id));
            if (k != null) setShown(root.findViewById(id), k.seated);
        }
        for (Family f : families) f.apply(keys);
        final UiModels.Key save = key(keys, "Save");
        saveBadge.setVisible(save != null && save.badge);
        for (int id : GROUPS) {
            final ViewGroup g = root.findViewById(id);
            boolean any = false;
            for (int c = 0; c < g.getChildCount(); ++c) {
                any |= g.getChildAt(c).getVisibility() != View.GONE;
            }
            setShown(g, any);
        }
        syncBack();
    }

    private static void setShown(View v, boolean shown) {
        final int want = shown ? View.VISIBLE : View.GONE;
        if (v.getVisibility() != want) v.setVisibility(want);
    }

    // SAVE'S DOT: Material's badge with no number (a 6 dp dot at the
    // anchor's top end, Widget.Material3.Badge), attached to the key once
    // it is laid out and re-placed whenever it is laid out again.
    private static BadgeDrawable badge(MaterialButton key) {
        final BadgeDrawable dot = BadgeDrawable.create(key.getContext());
        dot.setVisible(false);
        final boolean[] attached = {false};
        key.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            if (!attached[0]) {
                BadgeUtils.attachBadgeDrawable(dot, v);
                attached[0] = true;
            } else {
                BadgeUtils.setBadgeDrawableBounds(dot, v, null);
            }
        });
        return dot;
    }

    // ---- THE FAMILIES ----------------------------------------------------

    // WHAT AN ITEM IS: a plain act, a lamp (a check box, its lit bit), a
    // radio member (PLAY MODE's), or an overlay's opener (checked while its
    // overlay stands, the item then its close).
    private static final int PLAIN = 0;
    private static final int LAMP = 1;
    private static final int RADIO = 2;
    private static final int OPENER = 3;

    /** One menu item: a roster key's tap, or held. */
    private static final class Item {
        final String key;       // the roster key it taps
        final boolean held;     // sent held: the key's twin
        final int title;
        final int icon;
        final int kind;
        final boolean radio;    // a member of the menu's one radio group

        Item(String key, boolean held, int title, int icon, int kind) {
            this.key = key;
            this.held = held;
            this.title = title;
            this.icon = icon;
            this.kind = kind;
            this.radio = kind == RADIO;
        }
    }

    /** One family: its key, its items. The key's drawing is its own,
     *  set once in res/layout/main.xml. */
    private final class Family {
        final MaterialButton button;
        final List<Item> items = new ArrayList<>();
        final boolean normalItem;     // PLAY MODE's Normal heads the menu

        Family(MaterialButton button, CharSequence name, boolean normalItem) {
            this.button = button;
            this.normalItem = normalItem;
            button.setEnabled(false);
            button.setTooltipText(name);
            button.setOnClickListener(v -> show());
        }

        Family add(Item item) {
            items.add(item);
            return this;
        }

        boolean live(UiModels.Key k, Item item) {
            if (k == null || !k.live()) return false;
            return !item.held || !k.tooltipHold.isEmpty();
        }

        void apply(UiModels.Keys keys) {
            boolean enabled = false;
            boolean seated = false;
            boolean lit = false;
            for (Item item : items) {
                final UiModels.Key k = key(keys, item.key);
                if (k == null) continue;
                enabled |= live(k, item);
                seated |= k.seated;
                lit |= k.lit;
            }
            button.setEnabled(enabled);
            setShown(button, seated);
            button.setChecked(lit);
        }

        void show() {
            final UiModels.Keys keys = hub.latest(UiModels.Keys.class);
            if (keys == null || roster == null) return;
            // THE MENU IS APPCOMPAT'S PopupMenu AS IT COMPOSES ITSELF (its
            // two-argument constructor: a MenuBuilder shown by a
            // MenuPopupHelper on the anchor under the theme's popupMenuStyle,
            // no gravity), built here from those two parts because PopupMenu
            // keeps its list to its own package and the rows' hover needs it
            // (HoverLayer.rows). An item's own
            // click listener runs and the menu closes as PopupMenu's do
            // (MenuBuilder.performItemAction).
            final MenuBuilder menu = new MenuBuilder(button.getContext());
            final MenuPopupHelper popup = new MenuPopupHelper(button.getContext(),
                    menu, button, false, androidx.appcompat.R.attr.popupMenuStyle, 0);
            popup.setGravity(Gravity.NO_GRAVITY);
            popup.setForceShowIcon(true);
            boolean anyLit = false;
            for (Item item : items) {
                final UiModels.Key k = key(keys, item.key);
                anyLit |= item.radio && k != null && k.lit;
            }
            if (normalItem) {
                final MenuItem normal = menu.add(1, Menu.NONE, Menu.NONE,
                        R.string.main_page_play_mode_normal);
                normal.setIcon(R.drawable.ic_trending_flat);
                normal.setChecked(!anyLit);
                boolean live = false;
                for (Item item : items) live |= live(key(keys, item.key), item);
                normal.setEnabled(live);
                normal.setOnMenuItemClickListener(mi -> {
                    // Normal is neither lamp lit: the lit one's own tap
                    // puts it out.
                    for (Item item : items) {
                        final UiModels.Key k = key(keys, item.key);
                        if (k != null && k.lit) tap(item, k);
                    }
                    return true;
                });
            }
            for (Item item : items) {
                final UiModels.Key k = key(keys, item.key);
                final MenuItem mi = menu.add(item.radio ? 1 : 0, Menu.NONE,
                        Menu.NONE, item.title);
                mi.setIcon(item.icon);
                mi.setEnabled(live(k, item));
                if (k != null && (item.kind == RADIO || item.kind == LAMP
                                  || (item.kind == OPENER && k.lit))) {
                    mi.setCheckable(true);
                    mi.setChecked(k.lit);
                }
                mi.setOnMenuItemClickListener(x -> {
                    // A radio member already chosen stays chosen.
                    if (k != null && !(item.radio && k.lit)) tap(item, k);
                    return true;
                });
            }
            if (normalItem) menu.setGroupCheckable(1, true, true);
            popup.show();
            HoverLayer.seat(popup.getListView());
        }

        private void tap(Item item, UiModels.Key k) {
            final int index = roster.indexOf(item.key);
            if (index >= 0) UiCommands.keyTap(index, item.held, k.glyph);
        }
    }

    private void buildFamilies(ViewGroup root) {
        families.add(new Family(root.findViewById(R.id.key_play_mode),
                root.getContext().getString(R.string.main_page_play_mode), true)
                .add(new Item("IconFollow", false,
                        R.string.main_page_play_mode_follow, R.drawable.ic_my_location, RADIO))
                .add(new Item("IconRestrict", false,
                        R.string.main_page_play_mode_restrict, R.drawable.ic_arrow_range, RADIO)));
        families.add(new Family(root.findViewById(R.id.key_iterations),
                root.getContext().getString(R.string.main_page_iterations), false)
                .add(new Item("IconBpm", false,
                        R.string.main_page_iterations_bpm, R.drawable.ic_music_note, OPENER))
                .add(new Item("IconIter", false,
                        R.string.main_page_iterations_grid, R.drawable.ic_grid_on, LAMP))
                .add(new Item("IconFlatten", false,
                        R.string.main_page_iterations_flatten, R.drawable.ic_merge, PLAIN))
                .add(new Item("IconFlatten", true,
                        R.string.main_page_iterations_flatten_into_one, R.drawable.ic_compress, PLAIN)));
        families.add(new Family(root.findViewById(R.id.key_clipboard),
                root.getContext().getString(R.string.main_page_clipboard), false)
                .add(new Item("IconCopyPhaseResets", false,
                        R.string.main_page_clipboard_copy, R.drawable.ic_content_copy, PLAIN))
                .add(new Item("IconPastePhaseResets", false,
                        R.string.main_page_clipboard_paste, R.drawable.ic_content_paste, PLAIN))
                .add(new Item("IconPastePhaseResets", true,
                        R.string.main_page_clipboard_paste_state,
                        R.drawable.ic_content_paste_go, PLAIN)));
    }

    // ---- THE SCORE VIEWER'S ROW -------------------------------------------

    private void attachScoreRow(ViewGroup root) {
        // THE ROW TAKES THE PEN WHERE IT STANDS: a touch or a hover on its
        // ground, which no key, slider or label takes (a ViewGroup hands each
        // to its children first, ViewGroup.dispatchTouchEvent /
        // dispatchHoverEvent), is the row's, never the canvas's under its
        // overhang (main.xml's head).
        final View row = root.findViewById(R.id.bottom_score);
        row.setOnTouchListener((v, event) -> true);
        row.setOnHoverListener((v, event) -> true);
        scoreSlider = root.findViewById(R.id.score_slider);
        scoreLabel = root.findViewById(R.id.score_label);
        // The stock floating value label, worded as the place the drop
        // goes to: the time, or the page's number (Scrub.positionWords).
        scoreSlider.setLabelFormatter(value -> scrub == null
                ? "" : scrub.positionWords(position(value)));
        scoreSlider.addOnSliderTouchListener(new Slider.OnSliderTouchListener() {
            // ONE BEGIN A TOUCH (PlayerSurface's scrub says why): a start while
            // the slider is held is the library's second call and sends
            // nothing.
            @Override
            public void onStartTrackingTouch(Slider s) {
                if (scoreTracking || scrub == null) return;
                scoreTracking = true;
                scoreMoved = false;
                UiCommands.scrubBegin(scrub.session);
            }

            // The End, then the knob as the player's is (PlayerSurface's
            // stop callback says why): left where it was dropped after a
            // Move, back on the model's place after none.
            @Override
            public void onStopTrackingTouch(Slider s) {
                if (!scoreTracking) return;
                scoreTracking = false;
                if (scrub != null) UiCommands.scrubEnd(scrub.session, position(s.getValue()));
                if (scoreMoved) scoreAtDrop = true;
                scoreMoved = false;
                showScoreScrub();
            }
        });
        scoreSlider.addOnChangeListener((s, value, fromUser) -> {
            if (fromUser && scoreTracking && scrub != null) {
                scoreMoved = true;
                UiCommands.scrubMove(scrub.session, position(value));
            }
        });
        hub.subscribe(UiModels.Overlay.class, this::onOverlay);
        hub.subscribe(UiModels.Scrub.class, this::onScrub);
    }

    private void onOverlay(UiModels.Overlay overlay) {
        final ViewGroup root = hub.root();
        final boolean score = overlay.owner == UiModels.Overlay.OWNER_SCORE;
        setShown(root.findViewById(R.id.bottom_main), !score);
        setShown(root.findViewById(R.id.bottom_score), score);
        // The timed cards above the row while it stands, at its coming and
        // its going alone (UiHub.anchorNotices).
        if (score != scoreStands) {
            hub.anchorNotices(score ? root.findViewById(R.id.bottom_score) : null);
        }
        scoreStands = score;
        syncBack();
        if (!score) return;
        final List<String> names = new ArrayList<>();
        for (UiModels.Button b : overlay.buttons) names.add(b.name);
        if (overlay.session != scoreSession || !names.equals(scoreNames)) {
            buildScoreKeys(root, overlay.session, names);
        }
        for (UiModels.Button b : overlay.buttons) {
            scoreFaces.put(b.name, b);
            final MaterialButton key = scoreKeys.get(b.name);
            key.setEnabled(b.enabled);
            key.setIconResource(scoreIcon(b));
            key.setTooltipText(b.hold.isEmpty() ? b.word : b.word + "\n" + b.hold);
            key.setLongClickable(!b.hold.isEmpty());
        }
        // The newest SCRUB model onto the row: it may have come while the
        // row did not stand (the hub hands the OVERLAY over before it).
        showScoreScrub();
    }

    private void buildScoreKeys(ViewGroup root, long session, List<String> names) {
        final ViewGroup lead = root.findViewById(R.id.score_lead);
        final ViewGroup trail = root.findViewById(R.id.score_trail);
        lead.removeAllViews();
        trail.removeAllViews();
        scoreKeys.clear();
        scoreFaces.clear();
        scoreSession = session;
        scoreNames = names;
        final LayoutInflater inflater = LayoutInflater.from(root.getContext());
        for (String name : names) {
            final boolean leads = java.util.Arrays.asList(SCORE_LEAD).contains(name);
            final ViewGroup parent = leads ? lead : trail;
            final MaterialButton key = (MaterialButton) inflater.inflate(
                    R.layout.main_page_score_key, parent, false);
            key.setOnClickListener(v -> act(session, name, false));
            key.setOnLongClickListener(v -> {
                final UiModels.Button b = scoreFaces.get(name);
                if (b == null || b.hold.isEmpty()) return false;
                act(session, name, true);
                return true;
            });
            parent.addView(key);
            HoverLayer.seat(key);
            scoreKeys.put(name, key);
        }
    }

    private void act(long session, String name, boolean held) {
        final UiModels.Button b = scoreFaces.get(name);
        if (b != null) UiCommands.overlayAct(session, b.act, held);
    }

    // A score button's drawing, by its act's name (the overlay's buttons
    // carry none; tools/icons/material_symbols.txt's score viewer lines), the
    // play key's off the word its next press says.
    private static int scoreIcon(UiModels.Button b) {
        switch (b.name) {
            case "PrevPage":    return R.drawable.ic_navigate_before_filled;
            case "NextPage":    return R.drawable.ic_navigate_next_filled;
            case "SkipBack":    return R.drawable.ic_fast_rewind_filled;
            case "SkipForward": return R.drawable.ic_fast_forward_filled;
            case "Reset":       return R.drawable.ic_settings_backup_restore_filled;
            case "SetStart":    return R.drawable.ic_bookmark_add_filled;
            case "SetEnd":      return R.drawable.ic_bookmark_remove_filled;
            case "PlayPause":
                return "Pause".equals(b.word) ? R.drawable.ic_pause_filled
                                              : R.drawable.ic_play_arrow_filled;
            default:            return R.drawable.ic_play_arrow_filled;
        }
    }

    // THE SCRUB SECTION IS THE ROW'S ONLY WHILE THE SCORE VIEWER STANDS (the
    // render player's scrub is the same section): the model is kept, and
    // shown only then.
    private void onScrub(UiModels.Scrub model) {
        scrub = model.kind == UiModels.Scrub.KIND_NONE ? null : model;
        scoreAtDrop = false;
        if (scoreStands) showScoreScrub();
    }

    // THE MODEL ONTO THE ROW, DOING NO WORK THAT SHOWS NOTHING: the section
    // changes at every tick of a play, so the label's text is set only where
    // its words differ from what it shows (a set text asks the window for a
    // layout, the label's width wrapping its words) and each of the slider's
    // setters runs only for a value that changed.
    private void showScoreScrub() {
        if (scrub == null) {
            if (scoreSlider.isEnabled()) scoreSlider.setEnabled(false);
            showScoreLabel("");
            return;
        }
        showScoreLabel(scrub.kind == UiModels.Scrub.KIND_TIME ? scrub.label : scrub.pages);
        final boolean live = scrub.live && scrub.length > 0;
        if (scoreSlider.isEnabled() != live) scoreSlider.setEnabled(live);
        if (scoreTracking || scoreAtDrop) return;
        if (scrub.kind == UiModels.Scrub.KIND_PAGES) {
            final float last = Math.max(1, scrub.length);
            seatSlider(0f, last, 1f, Math.min(last, Math.max(0, scrub.position)));
        } else {
            seatSlider(0f, 1f, 0f, scrub.length > 0
                    ? Math.min(1f, Math.max(0f, (float) scrub.position / scrub.length))
                    : 0f);
        }
    }

    private void showScoreLabel(String words) {
        if (!words.contentEquals(scoreLabel.getText())) scoreLabel.setText(words);
    }

    // The slider's range, step and value, each set only where it changed.
    private void seatSlider(float from, float to, float step, float value) {
        if (scoreSlider.getValueFrom() != from) scoreSlider.setValueFrom(from);
        if (scoreSlider.getValueTo() != to) scoreSlider.setValueTo(to);
        if (scoreSlider.getStepSize() != step) scoreSlider.setStepSize(step);
        if (scoreSlider.getValue() != value) scoreSlider.setValue(value);
    }

    // A slider value as the scrub's position, in the model's units.
    private long position(float value) {
        if (scrub == null) return 0L;
        if (scrub.kind == UiModels.Scrub.KIND_PAGES) return Math.round(value);
        return Math.round((double) value * scrub.length);
    }
}
