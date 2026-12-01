package com.warptempo.gui;

import android.content.DialogInterface;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.Button;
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
 * the value at once and the settings page comes back. The radio moves at the
 * tap, as a stock single-choice list's does, and the model's next lit row
 * then stands. A row hovers as a list row (res/values/hover.xml's road 4).
 *
 * <p>THE SETTINGS PAGE (OWNER_SETTINGS_PAGE) is a FULL-SCREEN DIALOG
 * (values/picker_settings.xml says whose recipe) holding a Material top bar
 * whose back arrow leaves (the Leave button's act; its hover name the
 * button's word, Close) and whose title is the page's name, "Settings"
 * (layout/picker_settings_page.xml), over a list of TWO-LINE ITEMS
 * (layout/picker_settings_row.xml): the key's name in words over its value,
 * the two fields the native side publishes apart (settings_key_name,
 * src/gui/settings_editor.h). A disabled row (the BPM key's two) is a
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
        final ListView list = choice.getListView();
        final int checked = list.getCheckedItemPosition();
        if (model.highlight != checked) {
            if (model.highlight >= 0) {
                list.setItemChecked(model.highlight, true);
            } else if (checked >= 0) {
                list.setItemChecked(checked, false);
            }
        }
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
        // DIAGNOSTIC: B5, the value list's dialog on the stock row style
        // (HoverDiagnostic.choiceTheme; res/values/hover_diagnostic.xml).
        choice = new MaterialAlertDialogBuilder(hub.activity(),
                        HoverDiagnostic.choiceTheme(model.owner))
                .setTitle(headline)
                .setSingleChoiceItems(names, model.highlight,
                        (dialog, row) -> UiCommands.rowTap(listing, row))
                .setNegativeButton(leave.word, null)
                .setOnCancelListener(
                        dialog -> UiCommands.overlayAct(session, act, false))
                .create();
        choiceOwner = model.owner;
        choiceSession = session;
        choiceListing = listing;
        choice.show();
        hub.inFront(choice);
        // The rows' hover (HoverFill.rows; res/values/hover.xml's road 4).
        // DIAGNOSTIC: B5, none on the value list (res/values/hover_diagnostic.xml).
        if (!HoverDiagnostic.choiceStock(model.owner)) HoverFill.rows(choice.getListView());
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
    // DIAGNOSTIC: A, a view type by position, the classic row F's holder
    // beside the card rows' (res/values/hover_diagnostic.xml).
    private static final class PageAdapter extends RecyclerView.Adapter<RecyclerView.ViewHolder> {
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

        // DIAGNOSTIC: A, the row's variant (HoverDiagnostic.settingsRowType).
        @Override
        public int getItemViewType(int position) {
            return HoverDiagnostic.settingsRowType(position);
        }

        @NonNull
        @Override
        public RecyclerView.ViewHolder onCreateViewHolder(@NonNull ViewGroup parent, int type) {
            // DIAGNOSTIC: A, the variant's layout in the variant's context.
            final View view = LayoutInflater.from(
                            HoverDiagnostic.settingsRowContext(parent.getContext(), type))
                    .inflate(HoverDiagnostic.settingsRowLayout(type), parent, false);
            return HoverDiagnostic.settingsRowClassic(type)
                    ? new ClassicHolder(view) : new RowHolder(view);
        }

        @Override
        public void onBindViewHolder(@NonNull RecyclerView.ViewHolder viewHolder, int position) {
            // DIAGNOSTIC: A, the classic row F binds without the list item's
            // position states.
            final PageRow holder = (PageRow) viewHolder;
            if (viewHolder instanceof RowHolder) ((RowHolder) viewHolder).bind();
            final UiModels.Row row = rows.get(position);
            final boolean live = row.kind != UiModels.Row.KIND_DISABLED;
            // DIAGNOSTIC: A, the variant's letter after the name shown.
            holder.name().setText(row.name + HoverDiagnostic.settingsRowLabel(position));
            holder.value().setText(row.value);
            viewHolder.itemView.setEnabled(live);
            holder.card().setEnabled(live);
            holder.name().setEnabled(live);
            holder.value().setEnabled(live);
            final long rowListing = listing;
            holder.card().setOnClickListener(live ? v -> {
                final int at = viewHolder.getBindingAdapterPosition();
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

    // DIAGNOSTIC: A, the two holders' common views.
    private interface PageRow {
        View card();
        TextView name();
        TextView value();
    }

    private static final class RowHolder extends ListItemViewHolder implements PageRow {
        final View card;
        final TextView name;
        final TextView value;

        RowHolder(@NonNull View itemView) {
            super(itemView);
            card = itemView.findViewById(R.id.picker_settings_row_card);
            name = itemView.findViewById(R.id.picker_settings_row_name);
            value = itemView.findViewById(R.id.picker_settings_row_value);
        }

        @Override public View card() { return card; }
        @Override public TextView name() { return name; }
        @Override public TextView value() { return value; }
    }

    // DIAGNOSTIC: A, the classic row F's holder: no ListItemLayout, its root
    // the card's id.
    private static final class ClassicHolder extends RecyclerView.ViewHolder implements PageRow {
        final View card;
        final TextView name;
        final TextView value;

        ClassicHolder(@NonNull View itemView) {
            super(itemView);
            card = itemView.findViewById(R.id.picker_settings_row_card);
            name = itemView.findViewById(R.id.picker_settings_row_name);
            value = itemView.findViewById(R.id.picker_settings_row_value);
        }

        @Override public View card() { return card; }
        @Override public TextView name() { return name; }
        @Override public TextView value() { return value; }
    }
}
