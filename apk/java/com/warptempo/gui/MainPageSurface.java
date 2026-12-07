package com.warptempo.gui;

import android.text.TextPaint;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.TextView;
import androidx.activity.OnBackPressedCallback;
import androidx.appcompat.app.AppCompatActivity;
import androidx.transition.TransitionManager;
import com.google.android.material.badge.BadgeDrawable;
import com.google.android.material.badge.BadgeUtils;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.loadingindicator.LoadingIndicator;
import com.google.android.material.slider.Slider;
import com.google.android.material.transition.MaterialFadeThrough;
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
 * <p>THE ROWS AS RULED (architect 2026-12-05; res/layout/main.xml's head
 * says how they are laid, a run of plain keys with no gap in each row).
 * THE TOP ROW, from its start: Open, Save, Undo, Redo, Render, Zoom In,
 * Zoom Out, Magnify, Follow, Restrict, Trim, Presets, BPM Iterations, Grid
 * Iterations, Flatten, Play Renders, Read-Only, Score, Settings, Release,
 * History; the row's spare room; the three PAIRS flush right, Source /
 * Target, Warp / Phase Reset and A / B. NO NAME OF THE PIECE stands on it
 * (architect 2026-12-05: "does material say that we have to have the project
 * title up in the top left? Because if not, let's just remove that";
 * Material's App bars, Guidelines, read: "Use an app bar to provide content
 * and actions related to the current page, such as page navigation actions,
 * headlines, images, and 1–2 essential actions", a headline among what
 * it can hold), and no info key or three-dot menu beside it (his word:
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
 * <p>NO DROP-DOWN ON THE PAGE (architect 2026-12-05: "play mode is gone.
 * Correct"; of a lit Play Mode key, "there's no on-screen feedback" which of
 * its two it meant): EVERY ROSTER KEY ON A ROW IS ITS OWN KEY, BOUND BY NAME
 * (UiKeys.bind, which owns its face, tap, hold and tooltip), through KEYS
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
 * <p>THE HISTORY VIEW KEEPS ITS WHOLE WALK (architect 2026-11-29): a key
 * stands on its row exactly while the KEYS section says it is seated in the
 * view that stands, so the view's stand-ins (Revert and Load in Place after
 * Render, in the seats of Undo, Redo and Render; Cumulative and Session
 * History after Flatten, in the seats of the iteration keys; Older and
 * Newer in Left's and Right's seats) take the seats of the keys the view
 * hides, and a key gone leaves no gap: the top row's run closes up toward
 * its start, the bottom row's toward its end. Only the rows relay for it;
 * the canvas never does (main.xml's head).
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
 * cards stand above it while it shows (attachScoreRow, onOverlay). IT COMES
 * AND GOES BY THE LIBRARY'S FADE-THROUGH (architect 2026-12-06;
 * ROWS_FADE_THROUGH): at the viewer's open the bottom row's keys fade out
 * over the row's band and the viewer's row fades in, the mirror at its
 * close, as the canvas fades through between the main page's picture and the
 * page (src/gui/canvas_scroll.h's THE FADE); the top row changes at once.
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
            .put("ZoomIn", R.drawable.ic_zoom_in_filled)
            .put("ZoomOut", R.drawable.ic_zoom_out_filled)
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
        R.id.key_open, R.id.key_save, R.id.key_undo, R.id.key_redo,
        R.id.key_render, R.id.key_revert, R.id.key_load_in_place,
        R.id.key_zoom_in, R.id.key_zoom_out, R.id.key_magnify,
        R.id.key_follow, R.id.key_restrict, R.id.key_trim, R.id.key_presets,
        R.id.key_bpm, R.id.key_grid, R.id.key_flatten,
        R.id.key_cumulative, R.id.key_session,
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
        "OpenProject", "Save", "Undo", "Redo",
        "Render", "HistoryRevert", "IconLoadInPlace",
        "IconZoomIn", "IconZoomOut", "IconWaveformMagnification",
        "IconFollow", "IconRestrict", "IconTrimArm", "IconTrimPresets",
        "IconBpm", "IconIter", "IconFlatten",
        "HistoryCumulative", "SessionHistory",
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

    // The score viewer's buttons before its slider (the leading three of
    // score_buttons' order, src/gui/overlay_buttons.cpp); the rest follow
    // its label.
    private static final String[] SCORE_LEAD = {"Reset", "SetStart", "SetEnd"};

    private UiHub hub;
    private UiModels.Roster roster;
    private final Map<Integer, String> keyNames = new HashMap<>();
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
        final TextView timestamp = root.findViewById(R.id.timestamp);
        final LoadingIndicator update = root.findViewById(R.id.update_indicator);
        seatTimestampCell(timestamp, root.findViewById(R.id.bottom_main), update);
        hub.subscribe(UiModels.Bar.class, bar -> {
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
    // getIndicatorSize (1.14.0, read). The ten digits are each measured,
    // since the face's digits need not be tabular. THE WIDTH IS STATIC:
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
    // among them, the pages, the keyboard);
    // THE TWO STANDING PAGES THAT ARE NO WINDOW, the score viewer (its page
    // the canvas's, its keys its own row) and the history view (these
    // rows with their stand-ins), take it here: while one stands Back sends
    // ITS OWN LEAVE, the tap its user would make on the key that opened it,
    // the Score key for the viewer and the History key for the view (each
    // tap the page's close, which asks nothing), the glyph the key wears now
    // carried as every key tap carries it (UiKeys' tap, PageShell.tapOpener).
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

    // ---- THE SCORE VIEWER'S ROW -------------------------------------------

    // THE ROWS FADE THROUGH AT THE SCORE VIEWER'S COMING AND GOING (architect
    // 2026-12-06, the transitions' design, agreed: "I agree with your design
    // for the transitions."; his question it answers, "how would the icons
    // change without fading?"): the main page's bottom row's keys fade out
    // and the viewer's taller row fades in, and the mirror at its close, by
    // the library's own transition, while the canvas fades through between
    // the two pictures on the theme's slow effects spring
    // (src/gui/canvas_scroll.h's THE FADE); the top row changes at once, as
    // published.
    // MaterialFadeThrough AT ITS DEFAULTS (Material Components 1.14.0, read):
    // its duration motionDurationLong1 and its easing
    // motionEasingEmphasizedInterpolator, applied off the scene root's
    // context, the activity, by MaterialVisibility.maybeApplyThemeValues
    // through TransitionUtils. THE LIBRARY'S OWN CLOCK STANDS (architect
    // 2026-12-06): the chrome's component transitions are stock's own, as a
    // dialog's and a snackbar's are, where stock has a default it being
    // taken; the canvas's half rides the theme's slow effects spring instead
    // (src/gui/canvas_scroll.h's THE FADE), so THE TWO HALVES ARE NOT ONE
    // CLOCK: both turn at the fade-through's threshold, each on its own
    // progress. Its primary provider,
    // FadeThroughProvider: the leaving row's alpha 1 to 0 over the eased
    // progress [0, 0.35], the entering row's 0 to 1 over [0.35, 1]
    // (FADE_THROUGH_THRESHOLD; createFadeThroughAnimator's lerp), never a
    // cross fade. ONE KNOWING DEPARTURE, a line of stock_deviations.md: ITS
    // SECONDARY PROVIDER, THE ENTERING ROW'S GROW FROM 92 % (ScaleProvider,
    // DEFAULT_START_SCALE 0.92), IS SET TO NONE
    // (MaterialVisibility.setSecondaryAnimatorProvider, which takes null and
    // whose createAnimator then adds no animator for it): the spec's words
    // name the fades alone (Transitions, Clean fades, read: "Fully fade out
    // content before fading new content in") and its Stable layouts says
    // "Avoid content shifting positions or instantly popping in as it
    // loads"; the canvas does not take the grow either. The way back: drop
    // the setSecondaryAnimatorProvider call.
    // THE TARGETS ARE THE TWO ROWS ALONE (Transition.addTarget by id:
    // bottom_main and bottom_score), so nothing else of the page animates
    // with them. THE SCENE ROOT IS THE PAGE'S ROOT (R.id.root), the nearest
    // view holding both: bottom_main stands inside bottom_row inside
    // main_page, and bottom_score is the root's last child; the
    // TransitionManager captures the start values under the root it is
    // handed and the end values there at the next pre-draw
    // (beginDelayedTransition; androidx.transition 1.5.0, the closure's).
    // HOW A ROW GOES (androidx.transition's Visibility.onDisappear, read): a
    // view turning GONE that stays in its parent is kept in place, in no
    // overlay, visible to drawing and to touch until its animator ends
    // (View.setTransitionVisibility; DisappearListener sets it GONE then), its
    // parent's layout suppressed meanwhile (bottom_row's at the open, the
    // root's at the close: a layout asked in there runs at the transition's
    // end). So THE BOTTOM 40 dp NEVER LOSES ITS BAND: bottom_row stays shown
    // and wears the band itself, the main page's keys fade over it, and the
    // viewer's row carries the band itself and fades whole, its upper 24 dp
    // over the canvas's foot. NOTHING RELAYS THE CANVAS: both rows are fixed
    // heights and the transition animates alpha alone. A SECOND SWITCH
    // WHILE ONE RUNS IS THE LIBRARY'S: a call while one is pending on the
    // root is ignored (TransitionManager.beginDelayedTransition's
    // sPendingTransitions); while one runs it is paused for the new start
    // values and the new one cancels its animators of the same rows
    // (Transition.playTransition), FadeThroughProvider's end restoring each
    // row's alpha, and fades them from there. A ROW AT PARTIAL ALPHA TAKES
    // A TAP: alpha gates no touch (View.canReceivePointerEvents reads the
    // visibility alone), and the viewer's row, the root's last child,
    // stands over the bottom row taking every touch and hover in its 64 dp
    // while shown or fading out (attachScoreRow) — at the close its keys
    // send the closed viewer's session, which meets silence (the contract's
    // stale command), until its animator ends. Under the system's "Remove
    // animations" the library's own answer: every animator's duration is
    // scaled to 0 (ValueAnimator.getScaledDuration) and ends at its first
    // animation frame, so the new row stands one display frame after the
    // swap's.
    private static final MaterialFadeThrough ROWS_FADE_THROUGH = rowsFadeThrough();

    private static MaterialFadeThrough rowsFadeThrough() {
        final MaterialFadeThrough t = new MaterialFadeThrough();
        t.setSecondaryAnimatorProvider(null);
        t.addTarget(R.id.bottom_main);
        t.addTarget(R.id.bottom_score);
        return t;
    }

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
            // ONE BEGIN A TOUCH (ScrubFoot's start callback says why): a start while
            // the slider is held is the library's second call and sends
            // nothing.
            @Override
            public void onStartTrackingTouch(Slider s) {
                if (scoreTracking || scrub == null) return;
                scoreTracking = true;
                scoreMoved = false;
                UiCommands.scrubBegin(scrub.session);
            }

            // The End, then the knob as the player's is (ScrubFoot's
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
        // THE ROWS FADE THROUGH at the viewer's coming and going alone
        // (ROWS_FADE_THROUGH says how), asked before the swap it animates.
        if (score != scoreStands) {
            TransitionManager.beginDelayedTransition(root, ROWS_FADE_THROUGH);
        }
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
