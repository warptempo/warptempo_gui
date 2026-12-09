package com.warptempo.gui;

import android.os.Handler;
import android.os.Looper;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;
import java.util.ArrayList;
import java.util.List;

/**
 * THE TRIM PRESETS AND THE BPM FORM, MATERIAL'S (architect 2026-11-29, the
 * port to real Material 3 components): the OVERLAY section's two owners
 * OWNER_TRIM_PRESETS and OWNER_BPM_FORM, each A FULL-SCREEN PAGE over the
 * main page, which stays as it stands under it. Every rule of either list is
 * the native side's (the trim presets': trim_presets_file.h and
 * AppState::TrimPresetsButtonAct's head; the BPM form's:
 * AppState::BpmFormButtonAct's head and GuiInputHandler::open_bpm_form);
 * this class shows the model and sends its commands, and every word it
 * shows is the model's but the pages' titles and the form's empty value
 * (res/values/presets_bpm_strings.xml). Both are pages by the lists' rule
 * (src/gui/folder_overlay.h's head: a list with keys of its own is a
 * full-screen page; architect 2026-11-30, "make preset full page", and
 * 2026-12-01, the BPM form: "i agree to all on this").
 *
 * <p>ONE PAGE, TWO OWNERS, a page as every page is (PageShell's class
 * comment states what every page shares: its window, its top bar, Back, its
 * foot row): THE TOP BAR titled "Presets" or "BPM Iterations"; THE WAY OUT,
 * the bar's back arrow and the system's Back alike, the model's leave act,
 * the presets' Close and the form's Cancel, as the settings page's way out
 * is its Leave (PickerSettingsSurface), the arrow named by the leave act's
 * word; the rows (PresetsBpmRows: a preset's row wearing the ruler,
 * `straighten`, architect 2026-12-05: "the ruler"; a field's row the
 * settings page's two-line row, the field's name over its value; the lit row
 * checked), A ROW'S TAP its RowTap (a preset: the native side applies its
 * pair, frames it and closes the list; a field: the native side opens the
 * field's editor); and in the page's foot row THE MODEL'S OTHER BUTTONS IN
 * THE MODEL'S ORDER, flush right, each an OverlayAct, greyed as the model
 * greys it: the presets' highlight walk pair as keys, THE PAGE'S MAIN ACT,
 * Render on either page, the foot's one filled button, and every other
 * button the docked toolbar's text button, each wearing its word (the words
 * the live plan gives, overlay_buttons.h), held where the model gives a hold
 * line — the foot row's one owner, PageFoot, states each rule (architect
 * 2026-12-07). THE LEAVE ACT IS THE ARROW AND NO FOOT BUTTON, as the
 * settings page's Leave is its arrow alone.
 *
 * <p>WHAT CLOSES A WINDOW (the hub's rule: the model is the whole truth):
 * <ul>
 * <li>A window stands while the OVERLAY section's owner is its own, and its
 *   views are rebound in place at every change of the model (a new listing,
 *   a new session, a lit row, a face), so a list that comes back from its
 *   question or its editor stands where it stood.
 * <li>THE WINDOW STAYS UNDER ITS OWN EDITOR. The native side closes the list
 *   while a preset's name or a BPM field is edited (Save As, Rename, a
 *   field's row) and reopens it when the editor ends
 *   (GuiInputHandler::handle_settings_editor_key); the EDITOR section says
 *   that editor stands (Editor.WHICH_PRESET_NAME, WHICH_BPM_FIELD), and the
 *   window stays on screen under the editor's own dialog (another surface's)
 *   until the list comes back. A question over the list (Save, Delete)
 *   leaves the owner standing, the section's `covered` set: the window stays
 *   under it the same way.
 * <li>Every other model that names neither owner nor the window's editor
 *   takes the window down.
 * </ul>
 * A window is shown with its model's buttons: the buttons are the live plan
 * (overlay_buttons.h, written whole by ui_snapshot.cpp's write_overlay
 * whenever either owner stands; the editor's interval publishes neither
 * owner, and the window stands under the editor by the rule above); a
 * window that stands keeps its button views, their acts looked up in the
 * model shown, so an act whose button has left finds nothing to send.
 *
 * <p>THE TWO SECTIONS ARRIVE IN ONE BURST, the OVERLAY before the EDITOR (the
 * hub's section order), so each listener only posts ONE RECONCILE to the UI
 * thread's queue, which runs after the burst and reads the newest of both.
 */
final class PresetsBpmSurface implements UiSurface {

    /**
     * The trim presets' leave act, its Close (TrimPresetsButtonAct): the
     * page's back arrow, and no foot button (the class comment).
     */
    private static final String PAGE_LEAVE = "Close";
    /**
     * The BPM form's leave act, its Cancel (BpmFormButtonAct): the page's
     * back arrow, and no foot button (the class comment).
     */
    private static final String FORM_LEAVE = "Cancel";

    private UiHub hub;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable reconcile = this::reconcile;
    private boolean reconcilePosted;

    private Page page;
    private Page form;

    @Override
    public void attach(UiHub hub) {
        this.hub = hub;
        hub.subscribe(UiModels.Overlay.class, model -> post());
        hub.subscribe(UiModels.Editor.class, model -> post());
    }

    private void post() {
        if (reconcilePosted) return;
        reconcilePosted = true;
        handler.post(reconcile);
    }

    private void reconcile() {
        reconcilePosted = false;
        final UiModels.Overlay ov = hub.latest(UiModels.Overlay.class);
        final UiModels.Editor ed = hub.latest(UiModels.Editor.class);
        final int owner = ov == null ? UiModels.Overlay.OWNER_NONE : ov.owner;

        if (owner == UiModels.Overlay.OWNER_TRIM_PRESETS) {
            if (page != null) {
                page.bind(ov);
            } else if (!ov.buttons.isEmpty()) {
                page = new Page(ov, PAGE_LEAVE, R.string.presets_bpm_page_title,
                        false);
            }
        } else if (page != null && !editing(ed, UiModels.Editor.WHICH_PRESET_NAME)) {
            page.close();
            page = null;
        }

        if (owner == UiModels.Overlay.OWNER_BPM_FORM) {
            if (form != null) {
                form.bind(ov);
            } else if (!ov.buttons.isEmpty()) {
                form = new Page(ov, FORM_LEAVE, R.string.presets_bpm_form_title,
                        true);
            }
        } else if (form != null && !editing(ed, UiModels.Editor.WHICH_BPM_FIELD)) {
            form.close();
            form = null;
        }
    }

    private static boolean editing(UiModels.Editor ed, int which) {
        return ed != null && ed.active && ed.which == which;
    }

    /**
     * ONE PAGE (the class comment): the trim presets' or the BPM form's, the
     * model it shows, whose session every command carries.
     */
    private final class Page {
        private UiModels.Overlay shown;
        private final String leaveName;
        private final PageShell shell;
        private final PresetsBpmRows rows;
        private final PageFoot foot;

        Page(UiModels.Overlay model, String leaveName, int title, boolean isForm) {
            this.leaveName = leaveName;
            shell = new PageShell(hub, title, PageShell.LIST, R.layout.presets_bpm_foot,
                    () -> act(leaveName, false));
            final RecyclerView list = shell.list();
            list.setLayoutManager(new LinearLayoutManager(list.getContext()));
            rows = isForm ? PresetsBpmRows.form(this::row)
                          : PresetsBpmRows.presets(R.drawable.ic_straighten, this::row);
            list.setAdapter(rows);
            foot = new PageFoot(shell, this::act);
            bind(model);
            shell.show();
        }

        /**
         * The act of the button named `name` in the model shown (an act
         * whose button has left the model shown finds nothing, the class
         * comment).
         */
        void act(String name, boolean held) {
            final UiModels.Button b = shown.button(name);
            if (b == null) return;
            UiCommands.overlayAct(shown.session, b.act, held);
        }

        void row(int row) {
            UiCommands.rowTap(shown.listing, row);
        }

        void bind(UiModels.Overlay model) {
            shown = model;
            rows.show(model.rows, model.highlight);
            if (model.buttons.isEmpty()) return;
            final UiModels.Button leave = model.button(leaveName);
            if (leave != null) shell.bar().setNavigationContentDescription(leave.word);
            final List<UiModels.Button> buttons = new ArrayList<>(model.buttons.size());
            for (UiModels.Button b : model.buttons) {
                if (!b.name.equals(leaveName)) buttons.add(b);
            }
            foot.bind(buttons);
        }

        void close() {
            shell.close();
        }
    }
}
