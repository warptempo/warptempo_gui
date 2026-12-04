package com.warptempo.gui;

import android.content.DialogInterface;
import android.graphics.drawable.Drawable;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.Button;
import android.widget.Checkable;
import android.widget.ListView;
import android.widget.TextView;
import androidx.annotation.NonNull;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatDialog;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;
import com.google.android.material.appbar.MaterialToolbar;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import com.google.android.material.listitem.ListItemViewHolder;
import java.util.Collections;
import java.util.List;
import java.util.function.Consumer;

/**
 * THE PROJECT PICKER AND THE SETTINGS PAGE'S MATERIAL PART (architect
 * 2026-11-29, the port to real Material 3 components; "SETTINGS: whatever is
 * stock. We don't need anything fancy"): the OVERLAY section's owners 2, 3
 * and 4 (UiModels.Overlay), each in a stock Material dialog over the
 * canvas: the picker and the value list floating dialogs, the settings page
 * a full-screen one, by the lists' rule (src/gui/folder_overlay.h's head: a
 * list you only pick from is a dialog, a list with keys of its own a
 * full-screen page).
 *
 * <p>THE PROJECT PICKER (OWNER_PROJECT_PICKER) and THE VALUE LIST
 * (OWNER_VALUE_LIST, the settings page's sub-page for a key with a short
 * list of values) are ONE SHAPE: a stock single-choice dialog
 * (MaterialAlertDialogBuilder.setSingleChoiceItems) WEARING ITS HEADLINE, as
 * Material's basic dialog shows one (architect 2026-11-30: titles where
 * Material's own components carry one): the picker's "Open Project"
 * (values/picker_settings_strings.xml), a value list's the name of the
 * settings row whose tap opened it, as the model gave that row ("Waveform
 * Grow"; the page stands under the list, and only its row opens one); the
 * model's rows in the model's order (the picker's natural order is the native
 * side's), the checked row the model's lit row (the open project, the key's
 * value; none where none is lit), its one button the overlay's Leave button,
 * whose word the model gives (Cancel). A row's tap is RowTap: the picker
 * reopens that project (or closes, on the open one), the value list commits
 * the value at once and the settings page comes back. THE CHECKED ROW IS THE
 * MODEL'S, as a key's lamp is (UiHub's class comment): under the PICKER the
 * radio stays on the open project at a tap (keepModelCheck: the brain's tap
 * seats nothing there, GuiInputHandler::folder_overlay_highlight_row), and
 * under a VALUE LIST the radio moves at the tap as a stock single-choice
 * list's does, which is the model's row there too: the brain lights the
 * tapped row and commits its value in the same act, and the next model
 * closes the dialog. A row hovers as a list's row (HoverLayer.rows).
 *
 * <p>THE SETTINGS PAGE (OWNER_SETTINGS_PAGE) is a FULL-SCREEN DIALOG
 * (values/picker_settings.xml says whose recipe) holding a Material top bar
 * whose back arrow leaves (the Leave button's act; its hover name the
 * button's word, Close) and whose title is the page's name, "Settings"
 * (layout/picker_settings_page.xml), over a list of TWO-LINE ITEMS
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
 * texts notes, url, cover, score_path (no score) and projects_repo, and the
 * disabled bpm (no BPM render); title, scale, projects_path and the value
 * lists' waveform_grow, palette and frame_beat never are. A disabled row (the BPM key's two) is a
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
 * <p>THE MODEL CLOSES EVERY DIALOG, whoever closed the page (the leave
 * button, the lit opener key, a reopen). A dialog is built only once the
 * model carries its Leave button (the live plan, overlay_buttons.h) and is
 * rebuilt when its listing or session changes; the button's tap and the system's dismissal (Back, a tap outside a
 * floating dialog) send the Leave act (UiHub's listener rules), so the leave
 * button never closes a dialog by itself. Every command carries the session
 * or listing of the model its view was built from.
 */
final class PickerSettingsSurface implements UiSurface {

    private static final String LEAVE = "Leave";

    private UiHub hub;
    private UiModels.Overlay overlay;
    private UiModels.Editor editor;

    // THE SINGLE-CHOICE DIALOG (the picker or the value list) and the model
    // it was built from.
    private AlertDialog choice;
    private int choiceOwner;
    private long choiceSession;
    private long choiceListing;
    // The lit row of the model the dialog shows now (-1 for none).
    private int choiceHighlight = -1;

    // THE SETTINGS PAGE's dialog and the session and Leave button of the
    // page model it shows now.
    private AppCompatDialog page;
    private MaterialToolbar pageBar;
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
                   && !settingsEditorStands(owner)) {
            closePage();
        }
        if (owner == UiModels.Overlay.OWNER_PROJECT_PICKER
                || owner == UiModels.Overlay.OWNER_VALUE_LIST) {
            showChoice(overlay);
        } else {
            closeChoice();
        }
    }

    // A SETTINGS VALUE'S EDITOR STANDS IN THE PAGE'S PLACE: the native side
    // closes the page and opens the editor on the row's key, and the page
    // comes back when the editor ends (settings_page_commit,
    // handle_settings_editor_key).
    private boolean settingsEditorStands(int owner) {
        return owner == UiModels.Overlay.OWNER_NONE && editor != null
                && editor.active
                && editor.which == UiModels.Editor.WHICH_SETTING_VALUE;
    }

    // -- The single-choice dialog -------------------------------------------

    private void showChoice(UiModels.Overlay model) {
        if (choice != null && (choiceOwner != model.owner
                               || choiceSession != model.session
                               || choiceListing != model.listing)) {
            closeChoice();
        }
        final UiModels.Button leave = model.button(LEAVE);
        if (choice == null) {
            if (leave == null) return;
            buildChoice(model, leave);
            return;
        }
        choiceHighlight = model.highlight;
        seatCheck(choice.getListView(), choiceHighlight);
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

    private void buildChoice(UiModels.Overlay model, UiModels.Button leave) {
        final long session = model.session;
        final long listing = model.listing;
        final int act = leave.act;
        final CharSequence[] names = new CharSequence[model.rows.size()];
        for (int i = 0; i < names.length; ++i) names[i] = model.rows.get(i).name;
        final CharSequence headline =
                model.owner == UiModels.Overlay.OWNER_PROJECT_PICKER
                        ? hub.activity().getString(R.string.picker_settings_picker_title)
                        : tappedName;
        final boolean picker =
                model.owner == UiModels.Overlay.OWNER_PROJECT_PICKER;
        choiceHighlight = model.highlight;
        choice = new MaterialAlertDialogBuilder(hub.activity())
                .setTitle(headline)
                .setSingleChoiceItems(names, model.highlight,
                        (dialog, row) -> {
                            UiCommands.rowTap(listing, row);
                            if (picker) {
                                keepModelCheck(((AlertDialog) dialog).getListView());
                            }
                        })
                .setNegativeButton(leave.word, null)
                .setOnCancelListener(
                        dialog -> UiCommands.overlayAct(session, act, false))
                .create();
        choiceOwner = model.owner;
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

    // THE PICKER'S CHECK STAYS THE MODEL'S AT A TAP (architect 2026-12-02:
    // "Fix anything that's an out and out bug"; the lit row is the open
    // project, folder_overlay.h's head, and the model is the whole truth of
    // the check as it is of a key's lamp, UiHub's class comment). The stock
    // list checks the tapped row BEFORE this listener runs
    // (AbsListView.performItemClick, CHOICE_MODE_SINGLE: its check states,
    // then updateOnScreenCheckedViews, then AdapterView.performItemClick,
    // which reaches AppCompat's AlertController list listener and so this
    // one), so the check goes back to the model's row in the same pass: the
    // list's states (seatCheck), then the visible rows at once
    // (Checkable.setChecked; the layout seatCheck asks would set them only
    // after the radios began to move). THE ROWS' RADIOS ARE LANDED, NOT
    // ANIMATED: the row's radio is the platform's animated selector
    // (android:listChoiceIndicatorSingle, btn_radio_material_anim, the
    // single-choice row's drawableStartCompat), whose
    // AnimatedStateListDrawable.selectTransition starts a transition at the
    // tap's check and, its transitions not reversible, answers the reseat by
    // a second transition from the checked picture, so the tapped radio would
    // paint filled; Drawable.jumpToCurrentState lands each radio on its state.
    // Only the rows' compound drawables are jumped: the list-wide
    // View.jumpDrawablesToCurrentState would also end the row's press ripple,
    // and the press wave stays the stock one, whole.
    private void keepModelCheck(ListView list) {
        seatCheck(list, choiceHighlight);
        final int first = list.getFirstVisiblePosition();
        for (int i = 0; i < list.getChildCount(); ++i) {
            final View child = list.getChildAt(i);
            if (!(child instanceof Checkable)) continue;
            ((Checkable) child).setChecked(list.isItemChecked(first + i));
            if (child instanceof TextView) {
                final TextView row = (TextView) child;
                jump(row.getCompoundDrawables());
                jump(row.getCompoundDrawablesRelative());
            }
        }
    }

    private static void jump(Drawable[] drawables) {
        for (Drawable d : drawables) {
            if (d != null) d.jumpToCurrentState();
        }
    }

    // -- The settings page --------------------------------------------------

    private void showPage(UiModels.Overlay model) {
        final UiModels.Button leave = model.button(LEAVE);
        if (page == null) {
            if (leave == null) return;
            buildPage();
        }
        pageSession = model.session;
        pageLeave = leave;
        if (leave != null) pageBar.setNavigationContentDescription(leave.word);
        if (model.listing != pageListing) {
            pageListing = model.listing;
            pageAdapter.show(model.rows, model.listing);
            if (model.highlight >= 0) pageList.scrollToPosition(model.highlight);
        }
        if (!page.isShowing()) {
            page.show();
            hub.inFront(page);
            HoverLayer.seat(page);
        }
    }

    private void buildPage() {
        page = new AppCompatDialog(hub.activity(),
                R.style.ThemeOverlay_Warptempo_PickerSettingsPage);
        page.setContentView(R.layout.picker_settings_page);
        final Window window = page.getWindow();
        if (window != null) {
            window.setLayout(ViewGroup.LayoutParams.MATCH_PARENT,
                             ViewGroup.LayoutParams.MATCH_PARENT);
        }
        pageBar = page.findViewById(R.id.picker_settings_bar);
        pageBar.setNavigationOnClickListener(v -> leavePage());
        pageList = page.findViewById(R.id.picker_settings_list);
        pageList.setLayoutManager(new LinearLayoutManager(page.getContext()));
        pageAdapter = new PageAdapter(name -> tappedName = name);
        pageList.setAdapter(pageAdapter);
        // The top bar follows the list (PageBarLift).
        PageBarLift.follow(pageList);
        pageListing = 0;
        page.setOnCancelListener(dialog -> leavePage());
    }

    private void leavePage() {
        if (pageLeave != null) {
            UiCommands.overlayAct(pageSession, pageLeave.act, false);
        }
    }

    private void closePage() {
        if (page == null) return;
        page.dismiss();
        page = null;
        pageBar = null;
        pageList = null;
        pageAdapter = null;
        pageLeave = null;
    }

    // THE PAGE'S ROWS: one two-line item a row, the listing's id kept with
    // them for the row's tap, which also hands the row's name to `tapped`.
    private static final class PageAdapter extends RecyclerView.Adapter<RowHolder> {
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

        @NonNull
        @Override
        public RowHolder onCreateViewHolder(@NonNull ViewGroup parent, int type) {
            return new RowHolder(LayoutInflater.from(parent.getContext())
                    .inflate(R.layout.picker_settings_row, parent, false));
        }

        @Override
        public void onBindViewHolder(@NonNull RowHolder holder, int position) {
            holder.bind();
            final UiModels.Row row = rows.get(position);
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
}
