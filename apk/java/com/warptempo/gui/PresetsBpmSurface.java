package com.warptempo.gui;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.view.LayoutInflater;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import androidx.appcompat.app.AppCompatDialog;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;
import com.google.android.material.appbar.MaterialToolbar;
import com.google.android.material.button.MaterialButton;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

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
 * <p>ONE PAGE, TWO OWNERS (layout/presets_bpm_page.xml), a stock
 * AppCompatDialog laid MATCH_PARENT under the render player's window overlay
 * (values/player_surface.xml says why that one), as the settings page and
 * the render player are pages: A TOP BAR titled "Presets" or "BPM
 * Iterations" whose BACK ARROW sends the model's leave act, the presets'
 * Close and the form's Cancel, as the settings page's arrow sends its Leave
 * (PickerSettingsSurface), the arrow named by the leave act's word; the rows
 * (PresetsBpmRows: a preset's row wearing the ruler, `straighten`,
 * architect 2026-12-05: "the ruler"; a field's row the
 * settings page's two-line row, the field's name over its value; the lit row
 * checked), A ROW'S TAP its RowTap (a preset: the native side applies its
 * pair, frames it and closes the list; a field: the native side opens the
 * field's editor); and at the page's foot THE MODEL'S OTHER BUTTONS IN THE
 * MODEL'S ORDER, flush right, each an OverlayAct, greyed as the model greys
 * it: the presets' highlight walk pair as keys (their drawings this class's
 * table, GLYPHS; their hover names the model's words), every other button a
 * Material text button wearing its word (the words the live plan gives,
 * overlay_buttons.h). THE LEAVE ACT IS THE ARROW AND NO FOOT BUTTON, as
 * the settings page's Leave is its arrow alone. The screen stays on while a
 * page stands, as it does under the player's page (PlayerSurface.open) and
 * the activity's own window.
 *
 * <p>THE HOLD: a button whose model carries a hold line (Button.hold; the
 * trim presets' Render, whose hold is Render All) sends its long click held,
 * at the system's delay, the pointer still down, and the lift then sends
 * nothing; its hover name is its word and that line. Every other button
 * takes no long-click listener: its long press is a tap at the lift, or, on
 * a key, the system's tooltip (UiKeys' class comment, the same rule).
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
 * <li>THE SYSTEM'S DISMISSAL (Back; a page has no outside to tap) is the
 *   window's own cancel (Dialog.onBackPressed cancels a cancelable dialog,
 *   and Dialog.cancel dismisses it; AOSP android-15.0.0_r1), the settings
 *   page's road (PickerSettingsSurface.buildPage): the window's leave act,
 *   the trim presets' Close and the BPM form's Cancel, is sent once, and a
 *   window the system took down is not shown again for that session
 *   (pageLeft / formLeft, marked where the leave was sent: a model of
 *   either owner carries the owner's whole plan, a question over the list
 *   included, so its leave button is there to send).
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

    /** The glyph buttons' drawings, by the overlay button's name: each a
     *  default icon button's filled face (MainPageSurface's THE DRAWINGS). */
    private static final Map<String, Integer> GLYPHS = new HashMap<>();
    static {
        GLYPHS.put("HighlightDown", R.drawable.ic_keyboard_arrow_down_filled);
        GLYPHS.put("HighlightUp", R.drawable.ic_keyboard_arrow_up_filled);
    }

    private UiHub hub;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable reconcile = this::reconcile;
    private boolean reconcilePosted;

    private Page page;
    private Page form;
    // The session whose window the system took down (its leave act sent).
    private long pageLeft;
    private long formLeft;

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

        if (page != null && !page.showing()) page = null;
        if (owner == UiModels.Overlay.OWNER_TRIM_PRESETS) {
            if (page != null) {
                page.bind(ov);
            } else if (ov.session != pageLeft && !ov.buttons.isEmpty()) {
                page = new Page(ov, PAGE_LEAVE, R.string.presets_bpm_page_title,
                        false);
            }
        } else if (page != null && !editing(ed, UiModels.Editor.WHICH_PRESET_NAME)) {
            page.close();
            page = null;
        }

        if (form != null && !form.showing()) form = null;
        if (owner == UiModels.Overlay.OWNER_BPM_FORM) {
            if (form != null) {
                form.bind(ov);
            } else if (ov.session != formLeft && !ov.buttons.isEmpty()) {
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
        private final AppCompatDialog dialog;
        private final MaterialToolbar bar;
        private final PresetsBpmRows rows;
        private final LinearLayout buttonRow;
        // The foot row's buttons, by name, in the order last laid out.
        private final List<String> names = new ArrayList<>();
        private final Map<String, MaterialButton> views = new HashMap<>();

        Page(UiModels.Overlay model, String leaveName, int title, boolean isForm) {
            this.leaveName = leaveName;
            dialog = new AppCompatDialog(hub.activity(),
                    R.style.ThemeOverlay_Warptempo_PlayerSurface);
            dialog.setContentView(R.layout.presets_bpm_page);
            final Window window = dialog.getWindow();
            if (window != null) {
                window.setLayout(ViewGroup.LayoutParams.MATCH_PARENT,
                                 ViewGroup.LayoutParams.MATCH_PARENT);
                window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            }
            final Context context = dialog.getContext();
            bar = dialog.findViewById(R.id.presets_bpm_page_bar);
            bar.setTitle(title);
            bar.setNavigationOnClickListener(v -> act(leaveName, false));
            final RecyclerView list = dialog.findViewById(R.id.presets_bpm_page_rows);
            list.setLayoutManager(new LinearLayoutManager(context));
            rows = isForm ? PresetsBpmRows.form(this::row)
                          : PresetsBpmRows.presets(R.drawable.ic_straighten, this::row);
            list.setAdapter(rows);
            // The top bar follows the list (PageBarLift).
            PageBarLift.follow(list);
            buttonRow = dialog.findViewById(R.id.presets_bpm_page_buttons);
            dialog.setOnCancelListener(d -> {
                if (!act(leaveName, false)) return;
                if (isForm) {
                    formLeft = shown.session;
                } else {
                    pageLeft = shown.session;
                }
            });
            bind(model);
            dialog.show();
            // The page's timed notices stand above its foot row of buttons.
            hub.inFront(dialog, buttonRow);
            HoverLayer.seat(dialog);
        }

        /**
         * The act of the button named `name` in the model shown; whether it
         * was sent (an act whose button has left the model shown finds
         * nothing, the class comment).
         */
        boolean act(String name, boolean held) {
            final UiModels.Button b = shown.button(name);
            if (b == null) return false;
            UiCommands.overlayAct(shown.session, b.act, held);
            return true;
        }

        void row(int row) {
            UiCommands.rowTap(shown.listing, row);
        }

        void bind(UiModels.Overlay model) {
            shown = model;
            rows.show(model.rows, model.highlight);
            if (model.buttons.isEmpty()) return;
            final UiModels.Button leave = model.button(leaveName);
            if (leave != null) bar.setNavigationContentDescription(leave.word);
            final List<UiModels.Button> foot = new ArrayList<>(model.buttons.size());
            for (UiModels.Button b : model.buttons) {
                if (!b.name.equals(leaveName)) foot.add(b);
            }
            if (!sameNames(foot)) {
                buttonRow.removeAllViews();
                names.clear();
                views.clear();
                final LayoutInflater inflater = LayoutInflater.from(buttonRow.getContext());
                for (UiModels.Button b : foot) {
                    final Integer glyph = GLYPHS.get(b.name);
                    final MaterialButton view = (MaterialButton) inflater.inflate(
                            glyph != null ? R.layout.presets_bpm_key : R.layout.presets_bpm_word,
                            buttonRow, false);
                    if (glyph != null) view.setIconResource(glyph);
                    final String name = b.name;
                    view.setOnClickListener(v -> act(name, false));
                    buttonRow.addView(view);
                    HoverLayer.seat(view);
                    names.add(name);
                    views.put(name, view);
                }
            }
            for (UiModels.Button b : foot) {
                face(views.get(b.name), b, GLYPHS.containsKey(b.name));
            }
        }

        /**
         * A button's face from its model: enabled, the word (a word button
         * wears it, a key names itself by it on hover), the hold.
         */
        private void face(Button view, UiModels.Button b, boolean glyph) {
            view.setEnabled(b.enabled);
            final String named = b.hold.isEmpty() ? b.word : b.word + "\n" + b.hold;
            if (glyph) {
                view.setTooltipText(named);
            } else {
                view.setText(b.word);
                view.setTooltipText(b.hold.isEmpty() ? null : named);
            }
            if (!b.hold.isEmpty()) {
                final String name = b.name;
                view.setOnLongClickListener(v -> {
                    act(name, true);
                    return true;
                });
            } else {
                view.setOnLongClickListener(null);
                view.setLongClickable(false);
            }
        }

        private boolean sameNames(List<UiModels.Button> buttons) {
            if (buttons.size() != names.size()) return false;
            for (int i = 0; i < buttons.size(); ++i) {
                if (!buttons.get(i).name.equals(names.get(i))) return false;
            }
            return true;
        }

        boolean showing() {
            return dialog.isShowing();
        }

        void close() {
            dialog.dismiss();
        }
    }
}
