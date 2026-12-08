package com.warptempo.gui;

import android.text.TextPaint;
import android.view.View;
import android.view.ViewGroup;
import android.widget.TextView;
import androidx.activity.OnBackPressedCallback;
import androidx.appcompat.app.AppCompatActivity;
import com.google.android.material.badge.BadgeDrawable;
import com.google.android.material.badge.BadgeUtils;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.loadingindicator.LoadingIndicator;
import java.util.HashMap;
import java.util.Map;
import java.util.Set;

/**
 * THE MAIN PAGE'S MATERIAL HALF (architect 2026-11-29, the port to real
 * Material 3 components; "I like layout 2"): the two rows of res/layout/
 * main.xml around the canvas (CanvasView, the native side's to paint).
 *
 * <p>THE ROWS AS RULED (architect 2026-12-05, the top row 2026-12-08;
 * res/layout/main.xml's head says how they are laid, a run of plain keys
 * with no gap in each row). THE TOP ROW, from its start: Open, the leading
 * key; THE PIECE'S NAME, the row's title and its spare room (below); then
 * Save, Undo, Redo, Render, Magnify, Follow, Restrict, Trim, Presets, BPM
 * Iterations, Grid Iterations, Flatten, Play Renders, Read-Only, Score,
 * Settings, Release, History, trailing against the three PAIRS flush right,
 * Source / Target, Warp / Phase Reset and A / B (architect 2026-12-07, of
 * History: "letting history go back to sitting right next to the Bluetooth
 * icon, the release"; main.xml's head, THE HISTORY KEY'S SEAT, owns the
 * seat and the spec as read). No key steps the zoom (architect 2026-12-08):
 * the pen's barrel and the pinch zoom, the name's cell pushing the run to
 * the right. No info key or three-dot menu stands beside the name (his word:
 * "open can stand as the informational one"). THE BOTTOM ROW: the timestamp
 * at its start (the TIMESTAMP section) and THE UPDATE'S INDICATOR beside it
 * (below); the row's spare room; then, against the row's end ("The bottom
 * must be right aligned because that's where my hand goes"), Copy, Paste,
 * Go to Start, Go to End, Drop Marker, Delete Markers, Toggle Disabled,
 * Toggle Inherit, Jump to Defining Marker, Open Text Editor, Add to
 * Selection, Value Drag, Down, Up, Previous Marker, Next Marker, Center,
 * Left, Right, Play. MAGNIFY SITS IN THE TOP ROW (architect 2026-12-03: "mag
 * icon returned to top row"): with the magnification's inner core its lamp
 * is a display mode read with the waveform, and what is read stands at the
 * top, what is pressed at the bottom.
 *
 * <p>THE PIECE'S NAME (architect 2026-12-08: the title after Open, cut with
 * an ellipsis where it does not fit): the BAR section's `title` (write_bar,
 * the open project's folder name, empty with no piece open), set only where
 * it differs from what the view shows; res/layout/main.xml's head, THE
 * PIECE'S NAME, owns its face, its seat and the spec as read, and WHAT THE
 * TOP ROW IS what the spec calls the row it heads. It presses nothing,
 * takes no focus, wears no tooltip and no hover.
 *
 * <p>NO DROP-DOWN ON THE PAGE (architect 2026-12-05: "play mode is gone.
 * Correct"; of a lit Play Mode key, "there's no on-screen feedback" which of
 * its two it meant): EVERY ROSTER KEY ON A ROW IS ITS OWN KEY, BOUND BY NAME
 * (UiKeys.bind, which owns its face, tap, hold, tooltip and accessibility
 * label), through KEYS
 * below, and every roster key stands on a row in some view: Follow and
 * Restrict are two lamps (the native radio between them puts either out at
 * the other's lighting), BPM Iterations, Grid Iterations and Flatten three
 * keys, Copy and Paste two, Paste State on Paste's hold (its hover name's
 * second line). The system's hover names are always on, so the roster has
 * no tooltip lamp (architect 2026-11-29).
 *
 * <p>THE UPDATE'S INDICATOR (architect 2026-12-04: the target's update shows
 * an indicator; of its size, "i'd want 24dp if that is spec"; of its seat,
 * architect 2026-12-05: "besides the timestamp at the bottom left"; of its
 * distance, architect 2026-12-05: "It's too far away from the timestamp"):
 * its container beginning where the timestamp's cell ends, no margin
 * between, the cell measured so the shape stands as far past the widest
 * words as the first digit stands from the row's start
 * (seatTimestampCell), at the spec's minimum size, the container 24 dp and the shape
 * 19 dp (res/layout/main.xml's head, THE UPDATE'S INDICATOR, owns the seat
 * and the size, with the spec's sentences as read), Material's
 * LoadingIndicator, shown while the BAR section's `updating` stands
 * (write_bar says when: the target's preview rendering in target
 * view, on the main page and in the history view alike). Material's Progress
 * indicators guidelines, the wait table: "Instant (under 200ms): No
 * indicator / Short (between 200ms and 5s): Loading indicator"; the update
 * takes about a second a minute of output, its length unknown, so the
 * indicator is the indeterminate loading indicator. Its seat: the canvas
 * takes none (a line on it or an indicator floating over it are closed),
 * and by his word it stands in the bottom row beside the timestamp, the
 * place the playhead's time is read. IT IS THE LIBRARY'S AT ITS STYLE'S
 * DEFAULTS BUT ITS SIZE (Widget.Material3.LoadingIndicator, the theme's
 * loadingIndicatorStyle; 1.14.0): its colors the theme's, its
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
 * <p>THE HISTORY VIEW KEEPS ITS WHOLE WALK (architect 2026-11-29) AND
 * EVERY KEY ITS SEAT (architect 2026-12-07: "keep as many icons from moving
 * as possible ... leave most icons where they are, replace ones that need
 * to be replaced"): a key stands on its row exactly while the KEYS section
 * says it is seated in the view that stands. Six seats swap their key for
 * a stand-in in the view — Revert Selection in Undo's, Load in Place in
 * Redo's, Cumulative in Follow's, Session History in Restrict's, Older in
 * Left's and Newer in Right's (each laid directly after its seat's key,
 * main.xml's head, THE HISTORY VIEW'S SEATS) — and every other key keeps
 * its seat, live or greyed as the KEYS section publishes it. A seat shows
 * one of its two keys in either view, so neither row changes width and no
 * key moves at the view's edges; nothing relays but the swapped cells, and
 * the canvas never does (main.xml's head).
 *
 * <p>NOTHING OF THE SCORE VIEWER STANDS ON THE MAIN PAGE (architect
 * 2026-12-06, the score a page): it is a full-screen page of its own
 * (ScoreSurface), and the main page's rows stand under its window as under
 * every page's.
 */
final class MainPageSurface implements UiSurface {

    // THE DRAWINGS: the native drawings' names (src/gui/icons.h) the bound
    // keys wear, to their Material Symbols (tools/icons/material_symbols.txt
    // names what each serves, and its head the faces' rule, Material 3's
    // Icon buttons guidelines; architect 2026-12-01, "Accept all"; each key's
    // drawing as ruled, architect 2026-12-05): a key that can stand lit, a
    // toggle, wears its glyph's toggle selector, the outlined face unchecked
    // and the filled one checked, or the semibold one where the glyph has no
    // filled face of its own (the list's head says which rule and why;
    // architect 2026-12-02); every other key, a default icon button, wears
    // the filled face alone. Restrict and Jump to Defining Marker wear the
    // app's own drawings in the same two forms (drawable/ic_own_*.xml, each
    // file's head its geometry; the list's `#own` lines). THE TAB PAIR'S TWO
    // ARE LETTERS (its members' labels), so TabA and TabB have no row: their
    // keys are bound with no table (LETTERED, UiKeys.bind's null). The native
    // names are the contract's and stay; only the drawable each maps to is
    // the chrome's.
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
            .put("ZoomInY", R.drawable.ic_volume_up_toggle)
            .put("GoJump", R.drawable.ic_step_toggle)
            .put("TimelineUseZoneOn", R.drawable.ic_own_restrict_toggle)
            .put("EditCut", R.drawable.ic_content_cut_toggle)
            .put("Bookmarks", R.drawable.ic_bookmark_toggle)
            .put("MusicNote16th", R.drawable.ic_music_note_toggle)
            .put("Mathmode", R.drawable.ic_grid_on_toggle)
            .put("Merge", R.drawable.ic_cleaning_services_filled)
            .put("BlackSum", R.drawable.ic_functions_toggle)
            .put("DeepHistory", R.drawable.ic_cloud_off_toggle)
            .put("AudioHeadphones", R.drawable.ic_headphones_toggle)
            .put("Lock", R.drawable.ic_lock_toggle)
            .put("ViewMediaLyrics", R.drawable.ic_music_note_2_toggle)
            .put("SettingsConfigure", R.drawable.ic_settings_toggle)
            .put("BluetoothPaired", R.drawable.ic_bluetooth_connected_toggle)
            .put("ShallowHistory", R.drawable.ic_history_toggle)
            .put("ViewMediaTrack", R.drawable.ic_album_toggle)
            .put("ViewMediaVisualization", R.drawable.ic_graphic_eq_toggle)
            .put("Speedometer", R.drawable.ic_speed_toggle)
            .put("ChronometerStart", R.drawable.ic_timer_toggle)
            .put("EditCopy", R.drawable.ic_content_copy_filled)
            .put("EditPaste", R.drawable.ic_content_paste_filled)
            .put("MediaSkipBackward", R.drawable.ic_skip_previous_filled)
            .put("MediaSkipForward", R.drawable.ic_skip_next_filled)
            .put("ListAdd", R.drawable.ic_add_filled)
            .put("ListRemove", R.drawable.ic_remove_filled)
            .put("ViewHidden", R.drawable.ic_visibility_off_filled)
            .put("InsertLink", R.drawable.ic_link_filled)
            .put("Link", R.drawable.ic_add_link_filled)
            .put("GoJumpDeclaration", R.drawable.ic_own_jump_to_defining_marker)
            .put("DocumentEdit", R.drawable.ic_edit_filled)
            .put("EditSelect", R.drawable.ic_add_box_toggle)
            .put("TransformMoveVertical", R.drawable.ic_height_toggle)
            .put("GoDown", R.drawable.ic_arrow_downward_filled)
            .put("GoUp", R.drawable.ic_arrow_upward_filled)
            .put("BboxPrev", R.drawable.ic_first_page_filled)
            .put("BboxNext", R.drawable.ic_last_page_filled)
            .put("ZoomOriginal", R.drawable.ic_center_focus_weak_filled)
            .put("GoPrevious", R.drawable.ic_arrow_back_filled)
            .put("GoNext", R.drawable.ic_arrow_forward_filled)
            .put("GoPreviousViewPage", R.drawable.ic_navigate_before_filled)
            .put("GoNextViewPage", R.drawable.ic_navigate_next_filled)
            .put("MediaPlaybackStart", R.drawable.ic_play_arrow_filled)
            .put("MediaPlaybackStop", R.drawable.ic_stop_filled);

    // THE BOUND KEYS: each row key's view and its roster key, by name, in
    // the rows' order (the top row's, its pairs', then the bottom row's).
    private static final int[] KEY_VIEWS = {
        R.id.key_open, R.id.key_save, R.id.key_undo, R.id.key_revert,
        R.id.key_redo, R.id.key_load_in_place, R.id.key_render,
        R.id.key_magnify,
        R.id.key_follow, R.id.key_cumulative, R.id.key_restrict,
        R.id.key_session, R.id.key_trim, R.id.key_presets,
        R.id.key_bpm, R.id.key_grid, R.id.key_flatten,
        R.id.key_player, R.id.key_read_only, R.id.key_score,
        R.id.key_settings, R.id.key_release, R.id.key_history,
        R.id.key_source, R.id.key_target, R.id.key_warp,
        R.id.key_phase, R.id.key_tab_a, R.id.key_tab_b,
        R.id.key_copy, R.id.key_paste,
        R.id.key_skip_back, R.id.key_skip_forward, R.id.key_drop,
        R.id.key_delete, R.id.key_disable, R.id.key_inherit, R.id.key_jump,
        R.id.key_edit, R.id.key_add_sel, R.id.key_value_drag, R.id.key_down,
        R.id.key_up, R.id.key_walk_previous, R.id.key_walk_next,
        R.id.key_center, R.id.key_left, R.id.key_older, R.id.key_right,
        R.id.key_newer, R.id.key_play,
    };
    private static final String[] KEY_NAMES = {
        "OpenProject", "Save", "Undo", "HistoryRevert",
        "Redo", "IconLoadInPlace", "Render",
        "IconWaveformMagnification",
        "IconFollow", "HistoryCumulative", "IconRestrict",
        "SessionHistory", "IconTrimArm", "IconTrimPresets",
        "IconBpm", "IconIter", "IconFlatten",
        "IconListen", "IconReadOnly", "IconScore",
        "IconSettings", "IconRelease", "IconHistory",
        "ViewSource", "ViewTarget", "ViewWarp",
        "ViewPhase", "ViewTabA", "ViewTabB",
        "IconCopyPhaseResets", "IconPastePhaseResets",
        "TransportSkipBack", "TransportSkipForward", "IconMarkerDrop",
        "IconMarkerDelete", "IconMarkerDisable", "IconMarkerInherit", "IconJumpToDefiningMarker",
        "IconOpenTextEditor", "IconAddToSelection", "IconValueDrag", "TransportDown",
        "TransportUp", "TransportWalkPrevious", "TransportWalk",
        "IconZoomOriginal", "TransportLeft", "HistoryOlder", "TransportRight",
        "HistoryNewer", "TransportPlayStop",
    };

    // THE KEYS THAT WEAR NO DRAWING, their faces their layout's letters.
    private static final Set<String> LETTERED = Set.of("ViewTabA", "ViewTabB");

    private UiHub hub;
    private UiModels.Roster roster;
    private final Map<Integer, String> keyNames = new HashMap<>();
    private BadgeDrawable saveBadge;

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
        seatTimestampCell(timestamp, root.findViewById(R.id.bottom_main), update);
        hub.subscribe(UiModels.Bar.class, bar -> {
            // THE PIECE'S NAME, set only where it differs (the section crosses
            // at every edge of the update bit, the name the same).
            if (!bar.title.contentEquals(name.getText())) name.setText(bar.title);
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
        // (the section changes at every tick of a play; its static width,
        // res/layout/main.xml's head, keeps a set text to an invalidate).
        hub.subscribe(UiModels.Timestamp.class, t -> {
            if (!t.text.contentEquals(timestamp.getText())) timestamp.setText(t.text);
        });

        for (int i = 0; i < KEY_VIEWS.length; ++i) {
            keyNames.put(KEY_VIEWS[i], KEY_NAMES[i]);
            UiKeys.bind(hub, root.findViewById(KEY_VIEWS[i]), KEY_NAMES[i],
                        LETTERED.contains(KEY_NAMES[i]) ? null : ICONS);
        }
        // The page's hover, every key and pair member of both rows
        // (HoverLayer.seat).
        HoverLayer.seat(root);
        saveBadge = badge(root.findViewById(R.id.key_save));

        hub.subscribe(UiModels.Roster.class, r -> {
            roster = r;
            final UiModels.Keys keys = hub.latest(UiModels.Keys.class);
            if (keys != null) onKeys(keys);
        });
        hub.subscribe(UiModels.Keys.class, this::onKeys);
        attachBack();
    }

    // ---- THE TIMESTAMP'S CELL ---------------------------------------------

    // The shape of every word the timestamp can show, a digit standing for
    // each digit place: format_timestamp's MM:SS.mmm (src/time_format.h),
    // which caps at 59:59.999 and so never writes a third minute digit; the
    // section's words are that or nothing (timestamp_text, ui_snapshot.cpp).
    private static final String TIMESTAMP_SHAPE = "00:00.000";

    // THE TIMESTAMP'S CELL IS MEASURED FROM THE FACE, ONCE, BEFORE THE FIRST
    // LAYOUT (architect 2026-12-05, of the indicator's distance from the
    // digits: "we avoid hacking material by using negative margin - if this
    // is as close as we can get, that's fine. if we can get closer within
    // spec, lets do it"): the indicator stays the library's, no margin; the
    // cell, which is ours, is as wide as its words need and no wider, so
    //
    //   cell = the widest words, TIMESTAMP_SHAPE with the face's widest
    //          digit in every digit place, as the view's own paint advances
    //          them, plus the view's own padding
    //        + the row's start padding (the room before the first digit)
    //        - the indicator's inset, its container's width less its
    //          shape's size, halved (LoadingIndicatorDrawingDelegate draws
    //          the shape centered in its bounds; Material Components 1.14.0,
    //          read)
    //
    // rounded up to a whole px, and the indicator's SHAPE begins as far past
    // the widest words' end as the first digit stands from the row's start,
    // on any face and at any font scale, no number tied to the face. Every
    // length is read from its owner: the paint (TextView.getPaint, which
    // carries the text appearance's size and its letter spacing, set at
    // construction by TextView.applyTextAppearance through setRawTextSize
    // and setLetterSpacing; Paint.measureText's advances are minikin's, the
    // letter spacing in them; AOSP android-15.0.0_r1, read), the row's
    // getPaddingStart, and LoadingIndicator.getContainerWidth and
    // getIndicatorSize (1.14.0, read). THE PAINT CARRIES THE TABULAR
    // FIGURES the layout asks for (android:fontFeatureSettings tnum,
    // res/layout/main.xml's head, THE TIMESTAMP), put on it by the TextView's
    // constructor at the inflation, before this measure, and Paint.measureText
    // shapes with the paint's font features (hwui's MinikinUtils,
    // prepareMinikinPaint, copies them into the paint minikin shapes with;
    // AOSP android-15.0.0_r1, read); the ten digits are still each
    // measured, since a face with no tabular figures ignores the feature
    // and its digits need not then share one advance. THE WIDTH IS STATIC:
    // TextView.setWidth sets the minimum and the maximum width to one number
    // in px, the static branch of TextView.checkForRelayout (res/layout/
    // main.xml's head, THE TIMESTAMP), so a set text stays a new text layout
    // and an invalidate; it is set here, where attach binds the row in the
    // activity's onCreate, so the row is laid once.
    private static void seatTimestampCell(TextView timestamp, View row,
                                          LoadingIndicator update) {
        final TextPaint paint = timestamp.getPaint();
        char widest = '0';
        float most = -1f;
        for (char d = '0'; d <= '9'; ++d) {
            final float advance = paint.measureText(String.valueOf(d));
            if (advance > most) {
                most = advance;
                widest = d;
            }
        }
        final float cell = paint.measureText(TIMESTAMP_SHAPE.replace('0', widest))
                + timestamp.getCompoundPaddingLeft() + timestamp.getCompoundPaddingRight()
                + row.getPaddingStart()
                - (update.getContainerWidth() - update.getIndicatorSize()) / 2f;
        timestamp.setWidth((int) Math.ceil(cell));
    }

    // ---- THE SYSTEM'S BACK ------------------------------------------------

    // BACK LEAVES THE PAGE IN FRONT; ON THE BARE MAIN PAGE IT IS THE
    // PLATFORM'S (architect 2026-11-30: stock Android as Google writes it;
    // "stock back"). Every surface that is
    // a window of its own takes Back in that window (the dialogs, the editors
    // among them, the pages, the score's among them, the keyboard);
    // THE ONE STANDING PAGE THAT IS NO WINDOW, the history view (these
    // rows with their stand-ins), takes it here: while it stands Back sends
    // ITS OWN LEAVE, the tap its user would make on the key that opened it,
    // the History key (its tap the view's close, which asks nothing), the
    // glyph the key wears now carried as every key tap carries it (UiKeys'
    // tap, PageShell.tapOpener).
    // THE CALLBACK IS ENABLED EXACTLY WHILE that key is live, so where its tap
    // would be refused (a question, an editor or the progress page in front,
    // the whole roster published disabled) Back passes on, and with the view
    // not standing no callback is enabled and Back is the framework's own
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
        return historyStands ? "IconHistory" : null;
    }

    private void syncBack() {
        final UiModels.Keys keys = hub.latest(UiModels.Keys.class);
        final String leave = backLeaveKey();
        final UiModels.Key k = keys == null || leave == null ? null : key(keys, leave);
        final boolean enabled = k != null && k.live();
        if (back.isEnabled() != enabled) back.setEnabled(enabled);
    }

    // ---- THE KEYS: seats, the dot ------------------------------------------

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
        final UiModels.Key save = key(keys, "Save");
        saveBadge.setVisible(save != null && save.badge);
        syncBack();
    }

    private static void setShown(View v, boolean shown) {
        final int want = shown ? View.VISIBLE : View.GONE;
        if (v.getVisibility() != want) v.setVisibility(want);
    }

    // SAVE'S DOT SITS WHERE MATERIAL SEATS A SMALL BADGE, INSIDE THE ICON'S
    // BOUNDING BOX ON ITS TOP-TRAILING CORNER (architect 2026-12-07, on two
    // full-frame mocks: "agree"). The spec, read: "Small badge: distance from
    // top trailing icon corner to bottom leading badge corner (HxW) 6x6dp"
    // (Badges, Specs, Measurements); "Badge containers are anchored inside
    // the icon bounding box."; "Badges have fixed positions." (Badges,
    // Guidelines). The dot is the library's: BadgeDrawable at the theme's
    // badgeStyle, Widget.Material3.Badge (a 6 dp dot, gravity TOP_END,
    // offsetAlignmentMode edge, horizontalOffset and verticalOffset 6 dp),
    // its size, shape, color and showing untouched.
    //
    // THE SEAT, BY THE LIBRARY'S OWN OFFSETS (BadgeDrawable at 1.14.0,
    // calculateCenterAndBounds and getTotal*OffsetForState, read): in the
    // edge mode, gravity TOP_END and the default fixed edge START, the
    // horizontal offset counts from the anchor's end edge to the badge's
    // leading edge and the vertical offset from the anchor's top edge to the
    // badge's bottom edge, so an offset of 6 dp on each axis puts the
    // badge's bottom-leading corner 6 dp in from the anchor's top-trailing
    // corner: the spec's figure, when the anchor is the icon box. The anchor
    // here is the key, its whole cell (Widget.Warptempo.Key, the touch
    // padding removed), and the library offers no road that anchors a badge
    // on a MaterialButton's icon (BadgeUtils, read: a view or a Toolbar's
    // menu item, whose road adds the icon's inset in a 48 dp item as its
    // package-private additional offsets, setToolbarOffset). So each offset
    // is the style's own plus the icon box's inset inside the key, read from
    // the key at every layout: (the laid-out width or height less
    // MaterialButton.getIconSize) / 2, the icon centered in the cell by the
    // key's symmetric paddings (iconGravity textStart, no text, no icon
    // padding; MaterialButton.getIconLeft). The dot never carries a number,
    // so the without-text offsets alone are set. Under a right-to-left layout
    // the library counts the same offsets from the anchor's left edge
    // (calculateCenterAndBounds' LAYOUT_DIRECTION arms), so the seat mirrors
    // as the guidelines ask. Attached to the key once it is laid out, and
    // re-seated and re-placed whenever it is laid out again.
    //
    // THE DOT CARRIES NO ACCESSIBILITY LABEL OF ITS OWN (architect
    // 2026-12-07): BadgeUtils.attachBadgeDrawable on a plain view adds the
    // drawable to the view's overlay alone; the library gives a badge its
    // description only on the toolbar menu-item road
    // (attachBadgeContentDescription, BadgeUtils at 1.14.0, read), and a
    // delegate of ours was not built. Save's own label is its act's name
    // (UiKeys.name).
    private static BadgeDrawable badge(MaterialButton key) {
        final BadgeDrawable dot = BadgeDrawable.create(key.getContext());
        dot.setVisible(false);
        final int styleH = dot.getHorizontalOffsetWithoutText();
        final int styleV = dot.getVerticalOffsetWithoutText();
        final boolean[] attached = {false};
        key.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            final int icon = key.getIconSize();
            dot.setHorizontalOffsetWithoutText(styleH + (r - l - icon) / 2);
            dot.setVerticalOffsetWithoutText(styleV + (b - t - icon) / 2);
            if (!attached[0]) {
                BadgeUtils.attachBadgeDrawable(dot, v);
                attached[0] = true;
            } else {
                BadgeUtils.setBadgeDrawableBounds(dot, v, null);
            }
        });
        return dot;
    }
}
