package com.warptempo.gui;

import android.content.DialogInterface;
import android.view.LayoutInflater;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.ListView;
import android.widget.TextView;
import androidx.annotation.NonNull;
import androidx.appcompat.app.AlertDialog;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import com.google.android.material.listitem.ListItemViewHolder;
import com.google.android.material.slider.Slider;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.function.Consumer;

/**
 * THE PROJECTS PAGE AND THE SETTINGS PAGE'S MATERIAL PART (architect
 * 2026-11-29, the port to real Material 3 components; "SETTINGS: whatever is
 * stock. We don't need anything fancy"): the OVERLAY section's owners 2, 3,
 * 4 and 8 (UiModels.Overlay), each in stock Material over the canvas: the
 * projects page and the settings page full-screen pages, the value list and
 * the add score list floating dialogs (src/gui/folder_overlay.h's head says
 * which list is which, and why).
 *
 * <p>THE PROJECTS PAGE (OWNER_PROJECT_PICKER) is A PAGE (architect
 * 2026-12-06: "the open project drop-down might also just take the same
 * layout that the player and the presets do"; "that page or that layout
 * already shows a list of folders to pick from"; PageShell's class comment
 * states what every page shares: its window, its top bar, Back, its foot
 * row): its way out is the Leave button's act, the bar's arrow and the
 * system's Back alike (the arrow's hover name the button's word, Cancel),
 * its title the page's name, "Projects" (values/picker_settings_strings.xml),
 * its list the model's rows in the model's order (the natural order is the
 * native side's), EACH THE RENDER PLAYER'S FOLDER ROW (PlayerSurface.Rows,
 * layout/player_surface_row.xml: one row for a folder in both pages), THE
 * LIT ROW THE CHECKED ITEM, the open project at the page's open (none where
 * the model lights none). ITS FOOT ROW IS THE TRIM PRESETS' (architect
 * 2026-12-08: "yes, delete I guess should also be an act on the projects
 * page"; AppState::ProjectsButtonAct's head): the model's buttons but the
 * Leave in the model's order, flush right, the highlight's walk pair as
 * keys and Rename and Delete the docked toolbar's text buttons, each an
 * OverlayAct,
 * greyed as the model greys it (PageFoot, the foot row's one owner; no main
 * act, the page's act being a row's tap). A row's tap is RowTap: the native
 * side reopens that project, or closes the page on the open one. THE LIT ROW
 * IS THE MODEL'S, as a key's lamp is (UiHub's class comment), and a tap
 * never moves it: the brain's tap seats nothing under the picker
 * (GuiInputHandler::folder_overlay_highlight_row) and the card never checks
 * itself at a click (MaterialCardView: a client calls setChecked), so
 * nothing in the view changes at the tap but the card's stock press; the
 * walk pair moves it, the walked-to row brought into view by the least
 * move. A question over the page (Delete's, or the unsaved question of the
 * open project's rename) is the questions' surface, the page standing under
 * it. Its scroll keeps the lists' rules (showProjects):
 * a delete's re-list keeps it where the rows allow. THE PAGE STAYS UNDER ITS
 * OWN EDITOR, Rename's (architect 2026-12-09), by PresetsBpmSurface's rule
 * of that name (its class comment): the native side closes the page while a
 * project's new name is edited and reopens it when the editor ends
 * (GuiInputHandler::handle_settings_editor_key), the renamed row lit; the
 * page is kept while the EDITOR section says that editor stands
 * (Editor.WHICH_PROJECT_RENAME), and comes back as a new session's page,
 * its lit row centered. A dropped file's name dialog
 * (Editor.WHICH_PROJECT_NAME) is opened from no list and keeps no page.
 *
 * <p>THE VALUE LIST (OWNER_VALUE_LIST, the settings page's sub-page for a key
 * with a short list of values, the beat's the one that feeds it; architect
 * 2026-12-06: such a key's list the pop-up) is A STOCK SINGLE-CHOICE
 * DIALOG (MaterialAlertDialogBuilder.setSingleChoiceItems) WEARING ITS
 * HEADLINE, as Material's basic dialog shows one (architect 2026-11-30:
 * titles where Material's own components carry one): the name of the
 * settings row whose tap opened it, as the model gave that row ("Refreshes
 * per Frame"; the page stands under the list, and only its row opens one); the
 * model's rows in the model's order, the checked row the model's lit row
 * (the key's value), its one button the overlay's Leave button, whose word
 * the model gives (Cancel). Its checked radio is primary, its rows' text
 * on-surface and a disabled button's container on-surface at 0.1, Material's
 * written spec over the library's defaults (architect 2026-12-07), by an
 * overlay of its own (values/dialogs.xml's ThemeOverlay.Warptempo.ValueList).
 * A row's tap is RowTap: the value list commits
 * the value at once and the settings page comes back. Material's written spec
 * shows a single-choice dialog with Cancel and OK ("Disable confirming
 * actions (1) until a choice is made"; "If a single action is provided, it
 * must be an acknowledgement action": Dialogs, Guidelines, read), and THE
 * VALUE LIST COMMITS AT THE TAP WITH CANCEL ALONE, A KNOWING DEPARTURE
 * (architect 2026-12-07, of the spec's Cancel and OK: "On second thought,
 * this may be a deviation from the way the player works. For example, right,
 * like the player immediately plays on first tap."): every list of the app
 * acts at the tap. THE CHECKED ROW IS THE
 * MODEL'S: the radio moves at the tap as a stock single-choice list's does,
 * which is the model's row too: the brain lights the tapped row and commits
 * its value in the same act, and the next model closes the dialog. A row
 * hovers as a list's row (HoverLayer.rows).
 *
 * <p>THE ADD SCORE LIST (OWNER_ADD_SCORE; architect 2026-12-08: a score's
 * zip opened with the app, "ask which project does the score go into") is
 * THE SAME STOCK SINGLE-CHOICE DIALOG, built and kept by the same code, its
 * headline "Add Score" (values/picker_settings_strings.xml; a list you only
 * pick from is a dialog, folder_overlay.h's head), its rows the projects
 * page's own as the model gives them, the checked row the model's lit row
 * (the open project at the open), its one button the Leave button (Cancel).
 * A row's tap is RowTap: the native side lights that row and picks its
 * project, asking first where it holds a score, the question standing over
 * this dialog. THE CHECKED ROW IS THE MODEL'S, as the value list's is: the
 * radio the stock list moves at the tap is the model's lit row too
 * (folder_overlay.h's head: a tap lights its row here; the projects page's
 * "a tap never moves it" is that page's alone), so the question stands over
 * the tapped row checked, and its Cancel leaves that row checked.
 *
 * <p>THE SETTINGS PAGE (OWNER_SETTINGS_PAGE) is A PAGE (PageShell's class
 * comment states what every page shares: its window, its top bar, Back),
 * with no foot row: its way out is the Leave button's act, the bar's arrow
 * and the system's Back alike (the arrow's hover name the button's word,
 * Close), its title the page's name, "Settings"
 * (values/picker_settings_strings.xml), its list one of TWO-LINE ITEMS
 * (layout/picker_settings_row.xml): the key's name in words over its value,
 * the two fields the native side publishes apart (settings_key_name,
 * src/gui/settings_editor.h). A KEY READ AT THE LAUNCH SAYS SO (architect
 * 2026-12-04, "yes, add it next time"; which keys is the native table's
 * field, settings_editor.h's READ AT THE LAUNCH, published as the row's
 * note): its row is a THREE-LINE ITEM, the supporting text running to two
 * lines, the value on its first and the note, "Takes effect at the next
 * start", on its second, always, not only after a change. Material's Lists
 * guidelines: "A list item can include supporting text below the label
 * text. Both the label and supporting text can wrap", the figure's third
 * size "Label text with supporting text that wraps to two lines", "Limit
 * supporting text to one to three lines"; the library's List.md: "Three-line
 * list items contains a maximum of three lines of text". Its height is the
 * library's measure of its content, one supporting line taller than a
 * two-line row. The note is no trailing text (the guidelines give that slot
 * "a price, count, or date") and no overline (absent from the guidelines'
 * anatomy). Every other row stays a two-line item. AN EMPTY VALUE READS "Not set" (agreed
 * 2026-12-01, as the BPM form's rows read; androidx preference's word for a
 * text preference holding none, values/picker_settings_strings.xml cites
 * it): the words are the row's alone, the model's value stays empty and the
 * value's editor opens on the empty text (its prefill is the native side's
 * recall, GuiSettingsEditor::open). The rows that can be empty are the free
 * text projects_repo and the
 * disabled bpm (no BPM render); scale, projects_path and the value
 * list's frame_beat never are. A disabled row (the BPM key's two) is a
 * disabled item and takes no tap. A row's tap is RowTap: the native side
 * opens that key's value list, which stands over the page, or its line
 * editor, which is the editors' surface: THE PAGE STAYS UNDER BOTH (the
 * model says no page while the editor stands; the page is kept while the
 * EDITOR section says a settings value's editor stands) and the page that
 * comes back when either ends, a new listing under the same or a new
 * session, is shown in the same dialog, scrolled to its lit row, the key
 * just edited. THE PAGE SHOWS NO LIT ROW: a stock settings list marks no row
 * (the model's lit row, folder_overlay.h's head, has no Material counterpart
 * here).
 *
 * <p>A SLIDER ROW (Row.KIND_SLIDER; architect 2026-12-29: "a Settings row
 * that is the stock Material discrete slider, as ScrubFoot's is, its label
 * showing the value", a permanent row of the page and no pop-up; which keys
 * is the native table's, settings_editor.h's THE SLIDER KEYS; the playback
 * trim's the one) is the page's row with THE STOCK SLIDER UNDER ITS TWO
 * LINES, a second view type of the page's list
 * (layout/picker_settings_slider_row.xml, where its size, its gap and its
 * track's seat on the text column are stated): the key's name over its
 * value, as every row reads, and a DISCRETE slider over the row's stops,
 * one step a stop (Row.stops), the handle on the model's stop (Row.stop),
 * its stock floating value label the stop's own words (Row.stopWords), the
 * words the value line shows for that stop. THE ROW TAKES NO TAP AND OPENS
 * NOTHING: its card is not clickable and no hover is seated on it; the
 * slider alone acts. ITS ACCESSIBILITY LABEL IS THE ROW'S NAME (ScrubFoot's
 * class comment has the spec's sentence and the library's road, the
 * slider's content description). LIVE, AND WRITTEN AT THE LIFT
 * (UiCommands.rowSlideMove / rowSlideEnd): each change of the handle's stop
 * under a touch is sent as a Move, which the native side puts in force, and
 * the stop it is lifted on as the End, which commits it. A TAP ON THE TRACK
 * AT ANOTHER STOP IS A MOVE AND AN END, sent together; A TAP ON THE STOP
 * THE HANDLE STANDS ON IS THE END ALONE (the library sends no change for an
 * unchanged stop, BaseSlider.snapThumbToValue, read); a change with no
 * touch (the accessibility node's step) is an End alone. ONE END A TRACKED
 * TOUCH ON AN ENABLED SLIDER WHOSE HOLDER IS BOUND TO A ROW, at its lift or
 * its cancel, whatever the library calls (SliderHolder's touch listener says
 * how, why, and what sends none), A CANCELLED TOUCH'S ON THE STOP THE HANDLE
 * WAS TAKEN AT (endDrag).
 * Material's Sliders guidelines (read): "Changes made with sliders must
 * take effect immediately, so people can understand the effects of their
 * selection as they're moving the slider". THE HANDLE FOLLOWS THE MODEL
 * WHILE NO DRAG HOLDS IT: while one does the model does not move it, and a
 * model that names the row held (Row.held: the native side publishes at
 * its tick, so several Moves between two ticks come back as one model, and
 * a tap's Move and End as the End's alone) rebinds the row in its holder
 * (PageAdapter.refresh), so the drag survives its own models; after a lift
 * that followed a Move the handle stays where it was lifted until a model
 * says the handle is let go, the lift's own answer, and is seated from that
 * one (an older model still on its way names the row held and seats
 * nothing). Every command carries the listing the row was bound under.
 * GREYED WHERE THE MODEL SAYS SO (Row.live false; architect 2026-12-29: the
 * trim is the connected Bluetooth output's, and with none the row stays in
 * its place, greyed): the row's item, its two lines and its slider are
 * disabled, the stock disabled looks of each, as the page's other disabled
 * rows bind, and the disabled slider takes no touch. A change of output
 * under the page is a NEW LISTING (the native side's follow_trim_output), so
 * a drag standing across it ends with the row's old view and nothing it
 * sends is taken.
 *
 * <p>THE MODEL CLOSES THE DIALOG AND EACH PAGE, whoever closed them (the
 * leave button, the lit opener key, a reopen). Each is built only once the
 * model carries its Leave button (the live plan, overlay_buttons.h); the
 * value list's dialog is rebuilt when its listing or session changes, and a
 * page stands across a new listing or session, showing the newest. The
 * dialog's button and the system's dismissal (Back, a tap outside) send the
 * Leave act (UiHub's listener rules), as a page's arrow and Back do
 * (PageShell), so nothing closes by itself. Every command carries the session or listing of
 * the model its view was built from.
 */
final class PickerSettingsSurface implements UiSurface {

    private static final String LEAVE = "Leave";

    private UiHub hub;
    private UiModels.Overlay overlay;
    private UiModels.Editor editor;

    // THE PROJECTS PAGE, its rows, and the session and Leave button of the
    // picker model it shows now.
    private PageShell projects;
    private PlayerSurface.Rows projectRows;
    private PageFoot projectsFoot;
    private UiModels.Overlay projectsShown;
    private long projectsSession;
    private UiModels.Button projectsLeave;

    // THE VALUE LIST'S SINGLE-CHOICE DIALOG and the model it was built from.
    private AlertDialog choice;
    private long choiceSession;
    private long choiceListing;

    // THE SETTINGS PAGE and the session and Leave button of the page model
    // it shows now.
    private PageShell page;
    private RecyclerView pageList;
    private PageAdapter pageAdapter;
    private long pageSession;
    private long pageListing;
    private UiModels.Button pageLeave;
    // The name of the page's row last tapped: the headline of the value list
    // that row opens.
    private String tappedName = "";

    @Override
    public void attach(UiHub hub) {
        this.hub = hub;
        hub.subscribe(UiModels.Overlay.class, this::onOverlay);
        hub.subscribe(UiModels.Editor.class, this::onEditor);
    }

    // THE DECISION WAITS FOR THE PASS'S END: the hub hands a burst's sections
    // over one by one, the OVERLAY before the EDITOR, so the overlay that
    // says no page while a settings value's editor opens arrives before the
    // editor that keeps the page; the one apply posted behind the pass reads
    // both newest models.
    private boolean applyPosted;

    private void onOverlay(UiModels.Overlay model) {
        overlay = model;
        postApply();
    }

    private void onEditor(UiModels.Editor model) {
        editor = model;
        postApply();
    }

    private void postApply() {
        if (applyPosted) return;
        applyPosted = true;
        hub.root().post(() -> {
            applyPosted = false;
            apply();
        });
    }

    // THE ONE DECISION, from the newest overlay and editor models.
    private void apply() {
        final int owner =
                overlay == null ? UiModels.Overlay.OWNER_NONE : overlay.owner;
        if (owner == UiModels.Overlay.OWNER_SETTINGS_PAGE) {
            showPage(overlay);
        } else if (owner != UiModels.Overlay.OWNER_VALUE_LIST
                   && !editorStands(owner, UiModels.Editor.WHICH_SETTING_VALUE)) {
            closePage();
        }
        if (owner == UiModels.Overlay.OWNER_PROJECT_PICKER) {
            showProjects(overlay);
        } else if (!editorStands(owner, UiModels.Editor.WHICH_PROJECT_RENAME)) {
            closeProjects();
        }
        if (owner == UiModels.Overlay.OWNER_VALUE_LIST) {
            showChoice(overlay, tappedName);
        } else if (owner == UiModels.Overlay.OWNER_ADD_SCORE) {
            showChoice(overlay, hub.activity().getString(
                    R.string.picker_settings_add_score_title));
        } else {
            closeChoice();
        }
    }

    // A PAGE'S OWN EDITOR STANDS IN THE PAGE'S PLACE: the native side
    // closes the page and opens the editor, and the page comes back when the
    // editor ends (handle_settings_editor_key): a settings value's editor
    // over the settings page (settings_page_commit), a project's new name
    // over the projects page (projects_rename). `which` names the page's
    // editor.
    private boolean editorStands(int owner, int which) {
        return owner == UiModels.Overlay.OWNER_NONE && editor != null
                && editor.active && editor.which == which;
    }

    // -- The projects page -------------------------------------------------

    // THE PAGE SHOWS THE NEWEST MODEL: built once the model carries its Leave
    // button, it stands across a new listing or session as the settings page
    // does; A NEW LISTING opens on its lit row centered, or at its top with
    // none lit (folder_overlay.h's head), save a delete's re-list, which
    // keeps the scroll; a lit row that moves within a listing (the walk
    // pair) is rebound in place and brought into view. A row's tap changes
    // nothing in the view:
    // it sends RowTap, the brain seats nothing under the picker
    // (GuiInputHandler::folder_overlay_highlight_row) and the card never
    // checks itself (the class comment), so the lit row stays the model's,
    // the open project, and the list does not move.
    private void showProjects(UiModels.Overlay model) {
        final UiModels.Button leave = model.button(LEAVE);
        final boolean fresh = projects == null;
        if (fresh) {
            if (leave == null) return;
            projects = new PageShell(hub, R.string.picker_settings_projects_title,
                                     PageShell.LIST, R.layout.presets_bpm_foot,
                                     this::leaveProjects);
            final RecyclerView list = projects.list();
            list.setLayoutManager(new LinearLayoutManager(list.getContext()));
            projectRows = new PlayerSurface.Rows(UiCommands::rowTap);
            list.setAdapter(projectRows);
            projectsFoot = new PageFoot(projects, this::projectsAct);
        }
        // A NEW LISTING UNDER THE SESSION SHOWN is the page's Delete's
        // re-list (the native side's only one while the page stands): it
        // keeps the scroll where the rows allow (folder_overlay.h's head).
        final boolean relisted = !fresh && model.session == projectsSession;
        projectsShown = model;
        projectsSession = model.session;
        projectsLeave = leave;
        if (leave != null) projects.bar().setNavigationContentDescription(leave.word);
        final RecyclerView list = projects.list();
        if (model.listing != projectRows.listing) {
            projectRows.show(model.rows, model.highlight, model.listing);
            // A re-list's scroll stands, the list clamping it to its new end.
            if (!relisted) {
                if (model.highlight >= 0) {
                    projectRows.center(list, model.highlight);
                } else {
                    list.scrollToPosition(0);
                }
            }
        } else if (model.highlight != projectRows.highlight) {
            // A WALKED-TO ROW is brought into view by the least move (a tap
            // seats nothing here, so only the walk pair moves the lit row).
            projectRows.light(model.highlight);
            if (model.highlight >= 0) list.scrollToPosition(model.highlight);
        }
        final List<UiModels.Button> foot = new ArrayList<>(model.buttons.size());
        for (UiModels.Button b : model.buttons) {
            if (!b.name.equals(LEAVE)) foot.add(b);
        }
        projectsFoot.bind(foot);
        if (fresh) projects.show();
    }

    private void leaveProjects() {
        if (projectsLeave != null) {
            UiCommands.overlayAct(projectsSession, projectsLeave.act, false);
        }
    }

    // A foot button's act, looked up by name in the model shown (an act
    // whose button has left that model finds nothing).
    private void projectsAct(String name, boolean held) {
        if (projectsShown == null) return;
        final UiModels.Button b = projectsShown.button(name);
        if (b == null) return;
        UiCommands.overlayAct(projectsShown.session, b.act, held);
    }

    // The page taken down; its rows and its foot go with it.
    private void closeProjects() {
        if (projects == null) return;
        projects.close();
        projects = null;
        projectRows = null;
        projectsFoot = null;
        projectsShown = null;
        projectsLeave = null;
    }

    // -- The value list's dialog, and the add score list's ------------------

    // `title` the dialog's headline, taken when it is built: the value list's
    // settings row's name, or "Add Score".
    private void showChoice(UiModels.Overlay model, CharSequence title) {
        if (choice != null && (choiceSession != model.session
                               || choiceListing != model.listing)) {
            closeChoice();
        }
        final UiModels.Button leave = model.button(LEAVE);
        if (choice == null) {
            if (leave == null) return;
            buildChoice(model, leave, title);
            return;
        }
        seatCheck(choice.getListView(), model.highlight);
        if (leave != null) {
            final Button button = choice.getButton(DialogInterface.BUTTON_NEGATIVE);
            button.setText(leave.word);
            button.setEnabled(leave.enabled);
        }
        if (!choice.isShowing()) {
            choice.show();
            hub.inFront(choice);
        }
    }

    private void buildChoice(UiModels.Overlay model, UiModels.Button leave,
                             CharSequence title) {
        final long session = model.session;
        final long listing = model.listing;
        final int act = leave.act;
        final CharSequence[] names = new CharSequence[model.rows.size()];
        for (int i = 0; i < names.length; ++i) names[i] = model.rows.get(i).name;
        // THE SPEC'S RADIO, ROW TEXT AND DISABLED BUTTON CONTAINER, the
        // value list's own overlay over the library's dialog theme
        // (values/dialogs.xml's ThemeOverlay.Warptempo.ValueList says each).
        choice = new MaterialAlertDialogBuilder(hub.activity(),
                                                R.style.ThemeOverlay_Warptempo_ValueList)
                .setTitle(title)
                .setSingleChoiceItems(names, model.highlight,
                        (dialog, row) -> UiCommands.rowTap(listing, row))
                .setNegativeButton(leave.word, null)
                .setOnCancelListener(
                        dialog -> UiCommands.overlayAct(session, act, false))
                .create();
        choiceSession = session;
        choiceListing = listing;
        choice.show();
        hub.inFront(choice);
        // The dialog's hover: its rows and its button (HoverLayer.seat).
        HoverLayer.seat(choice);
        // The button sends the act and leaves the closing to the model
        // (a stock dialog button dismisses its dialog at the tap).
        final Button button = choice.getButton(DialogInterface.BUTTON_NEGATIVE);
        button.setEnabled(leave.enabled);
        button.setOnClickListener(v -> UiCommands.overlayAct(session, act, false));
    }

    private void closeChoice() {
        if (choice == null) return;
        choice.dismiss();
        choice = null;
    }

    // The list's check onto the model's lit row, or onto none. A change goes
    // through AbsListView.setItemChecked, which asks a layout, where
    // ListView.setupChild sets each row's Checkable from the list's states
    // (clearChoices alone asks none).
    private static void seatCheck(ListView list, int highlight) {
        final int checked = list.getCheckedItemPosition();
        if (highlight == checked) return;
        if (highlight >= 0) {
            list.setItemChecked(highlight, true);
        } else {
            list.setItemChecked(checked, false);
        }
    }

    // -- The settings page --------------------------------------------------

    private void showPage(UiModels.Overlay model) {
        final UiModels.Button leave = model.button(LEAVE);
        final boolean fresh = page == null;
        if (fresh) {
            if (leave == null) return;
            buildPage();
        }
        pageSession = model.session;
        pageLeave = leave;
        if (leave != null) page.bar().setNavigationContentDescription(leave.word);
        // THE PAGE SHOWS THE NEWEST MODEL'S ROWS (UiHub's class comment). A
        // NEW LISTING is a new list: its rows handed over whole and the list
        // scrolled to its lit row, the one thing the listing decides. UNDER
        // THE LISTING SHOWN the rows are the same rows (a listing is minted
        // with its rows, AppState::FolderOverlay's `listing`), and a row's
        // shown text can still move: the native side computes a value's
        // text at every publish (write_overlay; the beat's word with its
        // rate on the working panel, settings_value_text), so a changed row
        // is rebound in place and nothing scrolls.
        if (model.listing != pageListing) {
            pageListing = model.listing;
            pageAdapter.show(model.rows, model.listing);
            if (model.highlight >= 0) pageList.scrollToPosition(model.highlight);
        } else {
            pageAdapter.refresh(model.rows);
        }
        if (fresh) page.show();
    }

    private void buildPage() {
        page = new PageShell(hub, R.string.picker_settings_page_title, PageShell.LIST, 0,
                this::leavePage);
        pageList = page.list();
        pageList.setLayoutManager(new LinearLayoutManager(pageList.getContext()));
        pageAdapter = new PageAdapter(name -> tappedName = name);
        pageList.setAdapter(pageAdapter);
        pageListing = 0;
    }

    private void leavePage() {
        if (pageLeave != null) {
            UiCommands.overlayAct(pageSession, pageLeave.act, false);
        }
    }

    private void closePage() {
        if (page == null) return;
        page.close();
        page = null;
        pageList = null;
        pageAdapter = null;
        pageLeave = null;
    }

    // THE PAGE'S ROWS: one two-line item a row, the listing's id kept with
    // them for the row's tap, which also hands the row's name to `tapped`;
    // a slider row (Row.KIND_SLIDER) a view type of its own, the two-line
    // item with its slider under it (SliderHolder).
    private static final class PageAdapter
            extends RecyclerView.Adapter<ListItemViewHolder> {
        private static final int TYPE_ROW = 0;
        private static final int TYPE_SLIDER = 1;
        // The payload of a row rebound in place (refresh): the default
        // payload bind runs the whole bind on the holder it is given.
        private static final Object REWORDED = new Object();
        private final Consumer<String> tapped;
        private List<UiModels.Row> rows = Collections.emptyList();
        private long listing;

        PageAdapter(Consumer<String> tapped) {
            this.tapped = tapped;
        }

        void show(List<UiModels.Row> newRows, long newListing) {
            rows = newRows;
            listing = newListing;
            notifyDataSetChanged();
        }

        // THE SAME LISTING'S ROWS ANEW (showPage's rule): each row whose
        // words differ is rebound IN ITS OWN HOLDER — a payload, so the stock
        // animator reuses the holder and does not cross-fade a new view in,
        // and a press standing on the row keeps its view and its click. A
        // model whose rows all match (a change elsewhere in the section, or
        // the editor's model re-running the apply) rebinds nothing.
        void refresh(List<UiModels.Row> newRows) {
            final List<UiModels.Row> before = rows;
            rows = newRows;
            for (int i = 0; i < newRows.size(); ++i) {
                if (!sameWords(before.get(i), newRows.get(i))) {
                    notifyItemChanged(i, REWORDED);
                }
            }
        }

        private static boolean sameWords(UiModels.Row a, UiModels.Row b) {
            return a.kind == b.kind && a.name.equals(b.name)
                    && a.value.equals(b.value) && a.note.equals(b.note)
                    && a.live == b.live
                    && a.held == b.held && a.stop == b.stop
                    && a.stops.equals(b.stops);
        }

        @Override
        public int getItemViewType(int position) {
            return rows.get(position).kind == UiModels.Row.KIND_SLIDER
                    ? TYPE_SLIDER : TYPE_ROW;
        }

        @NonNull
        @Override
        public ListItemViewHolder onCreateViewHolder(@NonNull ViewGroup parent,
                                                     int type) {
            final LayoutInflater inflater = LayoutInflater.from(parent.getContext());
            if (type == TYPE_SLIDER) {
                return new SliderHolder(inflater.inflate(
                        R.layout.picker_settings_slider_row, parent, false));
            }
            return new RowHolder(inflater.inflate(
                    R.layout.picker_settings_row, parent, false));
        }

        @Override
        public void onBindViewHolder(@NonNull ListItemViewHolder bound,
                                     int position) {
            bound.bind();
            final UiModels.Row row = rows.get(position);
            if (bound instanceof SliderHolder) {
                ((SliderHolder) bound).show(row, listing);
                return;
            }
            final RowHolder holder = (RowHolder) bound;
            final boolean live = row.kind != UiModels.Row.KIND_DISABLED;
            holder.name.setText(row.name);
            // AN EMPTY VALUE READS "Not set" (the class comment). A KEY READ
            // AT THE LAUNCH (the row's note) shows the note as its supporting
            // text's second line, the item a three-line one (the class
            // comment); every other row keeps its one line.
            final CharSequence value = row.value.isEmpty()
                    ? holder.value.getContext().getText(R.string.picker_settings_not_set)
                    : row.value;
            if (row.note.isEmpty()) {
                holder.value.setMaxLines(1);
                holder.value.setText(value);
            } else {
                holder.value.setMaxLines(2);
                holder.value.setText(value + "\n" + row.note);
            }
            holder.itemView.setEnabled(live);
            holder.card.setEnabled(live);
            holder.name.setEnabled(live);
            holder.value.setEnabled(live);
            final long rowListing = listing;
            holder.card.setOnClickListener(live ? v -> {
                final int at = holder.getBindingAdapterPosition();
                if (at == RecyclerView.NO_POSITION) return;
                tapped.accept(rows.get(at).name);
                UiCommands.rowTap(rowListing, at);
            } : null);
        }

        @Override
        public int getItemCount() {
            return rows.size();
        }
    }

    private static final class RowHolder extends ListItemViewHolder {
        final View card;
        final TextView name;
        final TextView value;

        RowHolder(@NonNull View itemView) {
            super(itemView);
            card = itemView.findViewById(R.id.picker_settings_row_card);
            HoverLayer.seat(card);
            name = itemView.findViewById(R.id.picker_settings_row_name);
            value = itemView.findViewById(R.id.picker_settings_row_value);
        }
    }

    // A SLIDER ROW'S HOLDER (the class comment's A SLIDER ROW): the row's
    // two lines and its slider, the row and the listing it shows now, and
    // its drag. No hover is seated on its card and the card takes no click.
    private static final class SliderHolder extends ListItemViewHolder {
        private final View card;
        private final TextView name;
        private final TextView value;
        private final Slider slider;

        // The row shown and the listing it was bound under.
        private UiModels.Row row;
        private long listing;

        // A DRAG: from the handle's taking to the end of its touch (endDrag,
        // whose End goes out only from a holder bound to a row: send),
        // under the listing of its taking, the stop the handle stood on
        // there, and whether it sent a Move; `cancelled` while the touch
        // event the slider is handling is its cancel; `lifted` from a lift
        // that followed a Move until the model says the handle is let go
        // (show).
        private boolean dragging;
        private long dragListing;
        private int dragTakenStop;
        private boolean cancelled;
        private boolean dragMoved;
        private boolean lifted;

        SliderHolder(@NonNull View itemView) {
            super(itemView);
            card = itemView.findViewById(R.id.picker_settings_slider_row_card);
            name = itemView.findViewById(R.id.picker_settings_slider_row_name);
            value = itemView.findViewById(R.id.picker_settings_slider_row_value);
            slider = itemView.findViewById(R.id.picker_settings_slider_row_slider);
            slider.setLabelFormatter(at -> row == null
                    ? "" : row.stopWords(Math.round(at)));
            slider.addOnSliderTouchListener(new Slider.OnSliderTouchListener() {
                // ONE TAKING A TOUCH (ScrubFoot's listener says why the
                // library calls this twice): the drag acts under the
                // listing the row shows at its taking, and the handle still
                // stands where it is taken (the library calls this ahead of
                // its first snap). The taking sends nothing.
                @Override
                public void onStartTrackingTouch(@NonNull Slider s) {
                    if (dragging) return;
                    dragging = true;
                    dragMoved = false;
                    dragListing = listing;
                    dragTakenStop = Math.round(s.getValue());
                }

                // THE LIBRARY'S OWN WORD FOR THE LIFT: the drag's end
                // (endDrag), where it says it.
                @Override
                public void onStopTrackingTouch(@NonNull Slider s) {
                    endDrag();
                }
            });
            // THE DRAG ENDS AT EVERY LIFT AND CANCEL OF AN ENABLED SLIDER'S
            // TOUCH, WHATEVER THE LIBRARY CALLS OR SKIPS: the listener marks
            // whether the event is a CANCEL, hands it to the slider itself,
            // answers as the slider answered, and after an UP or a CANCEL
            // ends the drag (endDrag, which the library's own stop, called
            // inside that handling, has already run on the ordinary lift
            // and at a cancel: never two Ends a touch; the mark, set
            // ahead of both, is what tells a cancel to whichever comes
            // first). THE
            // LIBRARY CAN SKIP ITS STOP AT AN UP: it calls it only while
            // its active thumb stands (BaseSlider.onTouchEvent's ACTION_UP),
            // and two things take the active thumb down under a touch, the
            // delayed reset an accessibility scroll step schedules, 10 s or
            // more behind it and removed by no touch (scheduleTooltipTimeout,
            // resetActiveThumbIndex), and the slider's loss of focus
            // (onFocusChanged; Material Components 1.14.0, all read). The
            // native hold would then stand past the lift with nothing
            // written, so the end is taken here, off the touch itself. (At
            // a CANCEL an enabled slider's library always calls its stop,
            // and what the same two things make it skip is putting the
            // handle back: endDrag's to do. A
            // pen that moves again after that reset meets the library's
            // own fault, an index of -1 in its snap; that is the library's
            // and nothing here answers it. NOR DOES ANYTHING HERE ANSWER
            // THE HANDLE'S WIDTH: after the delayed reset (a loss of focus
            // restores the width first, onFocusChanged) a CANCEL, or a lift
            // after a move, leaves the library's handle in its pressed
            // width until the next ordinary touch, the lift not reaching
            // its width reset and the cancel's matching no thumb at an
            // active index of -1 (resetThumbWidth, setThumbSize; read). At
            // that cancel the holder puts the handle's STOP back regardless,
            // and nothing the touch previewed is written.) THE ONE EVENT
            // THE SLIDER DECLINES, a move inside the slop while its list
            // could scroll, returns before it changes anything, so the
            // platform's second offer of a declined event to the slider
            // changes nothing either (View.dispatchTouchEvent offers the
            // view's own onTouchEvent whatever a listener declines; read).
            //
            // ONE END A TRACKED TOUCH ON AN ENABLED SLIDER WHOSE HOLDER IS
            // BOUND TO A ROW. Outside it: a touch that never took the handle
            // has no drag to end (endDrag returns where none stands); a
            // DISABLED (greyed) slider takes no touch at all, the platform
            // skipping a disabled view's touch listener
            // (View.dispatchTouchEvent) and the library's onTouchEvent
            // returning at once, so neither of endDrag's callers runs for
            // it; and a holder bound to no row sends nothing (send, at
            // NO_POSITION). NO DRAG IS LEFT STANDING ACROSS THE ROW'S
            // GREYING in ordinary use: the greying comes with a new listing
            // (the native side's follow_trim_output mints one at every
            // change of output); a new listing replaces the list's rows
            // (PageAdapter.show's notifyDataSetChanged); the list marks the
            // rows it holds invalid and, at its next layout, takes an
            // invalid row's view out ahead of binding it anew
            // (markKnownViewsInvalid; LinearLayoutManager's
            // scrapOrRecycleView, the adapter having no stable ids;
            // recyclerview 1.2.1, read off its classes); and a view taken
            // out of its parent under a touch is sent a CANCEL by the
            // platform first (ViewGroup.removeViewInternal,
            // cancelTouchTarget; read). That reaches the slider, still
            // enabled, and ends the drag through endDrag; the holder is by
            // then invalid, bound to no position, and sends nothing
            // (getBindingAdapterPosition answers NO_POSITION; the same
            // classes). The native hold needs no End there: the listing's
            // change has already let it go (follow_trim_output).
            slider.setOnTouchListener((v, e) -> {
                final int action = e.getActionMasked();
                cancelled = action == MotionEvent.ACTION_CANCEL;
                final boolean taken = v.onTouchEvent(e);
                if (action == MotionEvent.ACTION_UP
                        || action == MotionEvent.ACTION_CANCEL) {
                    endDrag();
                }
                return taken;
            });
            slider.addOnChangeListener((s, at, fromUser) -> {
                if (!fromUser) return;
                // A CHANGE WITH NO TOUCH (the accessibility node's step) is
                // a taking and a lift at once: the End alone.
                if (!dragging) {
                    send(true, Math.round(at), listing);
                    return;
                }
                dragMoved = true;
                send(false, Math.round(at), dragListing);
            });
        }

        // THE DRAG'S END, ONCE A TOUCH (its two callers: the library's stop
        // and the touch listener's UP and CANCEL): ONE END A TRACKED TOUCH
        // ON AN ENABLED SLIDER WHOSE HOLDER IS BOUND TO A ROW (the touch
        // listener says what stands outside that). THE LIFT COMMITS, on the
        // stop the handle stands on. A CANCELLED TOUCH IS LIFTED WHERE IT
        // WAS TAKEN: the handle is put back on the taking's stop here and
        // the End names that stop, so nothing the touch only previewed is
        // written. It is this holder's own doing because the library's is
        // not sure: its rollback does nothing once its active thumb is down
        // (BaseSlider.snapThumbToPreviousDownTouchEventValue; the touch
        // listener says what takes it down). After a Move
        // the handle waits there for the lift's own model (show); a lift
        // under another listing than the drag's is sent to no page, so the
        // handle goes back on the model at once. Nothing where no drag
        // stands.
        private void endDrag() {
            if (!dragging) return;
            dragging = false;
            if (cancelled) slider.setValue(dragTakenStop);
            send(true, Math.round(slider.getValue()), dragListing);
            lifted = dragMoved && dragListing == listing;
            dragMoved = false;
            if (!lifted) seat();
        }

        // The slider's command, a Move or the End, for the row this holder
        // is bound to; nothing from a holder bound to none.
        private void send(boolean end, int stop, long underListing) {
            final int at = getBindingAdapterPosition();
            if (at == RecyclerView.NO_POSITION) return;
            if (end) {
                UiCommands.rowSlideEnd(underListing, at, stop);
            } else {
                UiCommands.rowSlideMove(underListing, at, stop);
            }
        }

        // THE NEWEST MODEL'S ROW ONTO THE HOLDER: its words and whether it
        // is live always; the
        // handle only while no drag holds it and no lift waits for its
        // answer (the class comment's THE HANDLE FOLLOWS THE MODEL). A new
        // listing is another page's row: nothing of a lift waits across it.
        void show(UiModels.Row newRow, long newListing) {
            if (newListing != listing) {
                listing = newListing;
                lifted = false;
            }
            row = newRow;
            name.setText(row.name);
            value.setText(row.value);
            slider.setContentDescription(row.name);
            itemView.setEnabled(row.live);
            card.setEnabled(row.live);
            name.setEnabled(row.live);
            value.setEnabled(row.live);
            slider.setEnabled(row.live);
            if (lifted && !row.held) lifted = false;
            if (!dragging && !lifted) seat();
        }

        // The handle onto the model's stop, its range the row's stops (the
        // setters in any order and only for a value that changed:
        // ScrubFoot.showScrub says why).
        private void seat() {
            if (row == null) return;
            final float to = Math.max(1, row.stops.size() - 1);
            final float at = Math.max(0f, Math.min((float) row.stop, to));
            if (slider.getValueTo() != to) slider.setValueTo(to);
            if (slider.getValue() != at) slider.setValue(at);
        }
    }
}
