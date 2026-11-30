package com.warptempo.gui;

import android.content.Context;
import android.content.DialogInterface;
import android.os.Handler;
import android.os.Looper;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import androidx.appcompat.app.AlertDialog;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;
import com.google.android.material.bottomsheet.BottomSheetBehavior;
import com.google.android.material.bottomsheet.BottomSheetDialog;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * THE TRIM PRESETS AND THE BPM FORM, MATERIAL'S (architect 2026-11-29, the
 * port to real Material 3 components: "pop-ups return and the page
 * underneath stays", "the screen wouldn't have to change underneath"): the
 * OVERLAY section's two owners OWNER_TRIM_PRESETS and OWNER_BPM_FORM, each a
 * stock Material window over the page, which stays as it stands. Every rule
 * of either list is the native side's (the trim presets':
 * trim_presets_file.h and AppState::TrimPresetsButtonAct's head; the BPM
 * form's: AppState::BpmFormButtonAct's head and GuiInputHandler::
 * open_bpm_form); this class shows the model and sends its commands, and
 * every word it shows is the model's but the BPM form's headline, the
 * dialog's own (res/values/presets_bpm_strings.xml).
 *
 * <p>THE TRIM PRESETS ARE A MODAL BOTTOM SHEET (BottomSheetDialog; Material
 * Components 1.14.0, docs/components/BottomSheet.md; layout/
 * presets_bpm_sheet.xml): the presets' rows (PresetsBpmRows, each wearing
 * the bookmark, the lit row checked), A ROW'S TAP its RowTap (the native
 * side applies the preset's pair, frames it and closes the list), and under
 * them THE MODEL'S BUTTONS IN THE MODEL'S ORDER, flush right, each an
 * OverlayAct, greyed as the model greys it: the highlight's walk pair as
 * keys (their drawings this class's table, GLYPHS; their hover names the
 * model's words), every other button a Material text button wearing its
 * word. THE SHEET OPENS WHOLE (its behavior's skipCollapsed and the expanded
 * state): the stock auto peek (BottomSheetBehavior.calculatePeekHeight: the
 * larger of the library's 64 dp floor and the window's height less 9/16 of
 * its width) is about 72 dp on this tablet's landscape window, a strip that
 * would show a row at most and no button.
 *
 * <p>THE BPM FORM IS A MATERIAL ALERT DIALOG (MaterialAlertDialogBuilder;
 * docs/components/Dialog.md; layout/presets_bpm_form.xml) wearing its
 * headline, the form's name "BPM Iterations" (architect 2026-11-30: titles
 * where Material's own components carry one; the sheet above takes none, a
 * stock bottom sheet having no headline): its rows as
 * two-line list items, the field's key over its value (each wearing the
 * note; A ROW'S TAP its RowTap, which opens the field's editor), and THE
 * MODEL'S BUTTONS AS THE DIALOG'S OWN, BY THEIR PLACE IN THE MODEL'S ORDER:
 * the last the positive (the right end), the one before it the negative on
 * its left, a third the neutral at the far left, the order of the model's
 * answers and of the platform's dialog alike (Cancel then Render). A
 * dialog's button would dismiss the dialog itself; here each sends its
 * OverlayAct and nothing else, and the model closes the form.
 *
 * <p>THE HOLD: a button whose model carries a hold line (Button.hold; the
 * trim presets' Render, whose hold is Render All) sends its long click held,
 * at the system's delay, the pointer still down, and the lift then sends
 * nothing; its hover name is its word and that line. Every other button
 * takes no long-click listener: its long press is a tap at the lift, or, on
 * a key, the system's tooltip (UiKeys' class comment, the same rule).
 *
 * <p>WHAT CLOSES A PAGE (the hub's rule: the model is the whole truth):
 * <ul>
 * <li>A page stands while the OVERLAY section's owner is its own, and its
 *   views are rebound in place at every change of the model (a new listing,
 *   a new session, a lit row, a face), so a list that comes back from its
 *   question or its editor stands where it stood.
 * <li>THE PAGE STAYS UNDER ITS OWN EDITOR. The native side closes the list
 *   while a preset's name or a BPM field is edited (Save As, Rename, a
 *   field's row) and reopens it when the editor ends
 *   (GuiInputHandler::handle_settings_editor_key); the EDITOR section says
 *   that editor stands (Editor.WHICH_PRESET_NAME, WHICH_BPM_FIELD), and the
 *   page stays on screen under the editor's own dialog (another surface's)
 *   until the list comes back. A question over the list (Save, Delete)
 *   leaves the owner standing, the section's `covered` set: the page stays
 *   under it the same way.
 * <li>THE SYSTEM'S DISMISSAL (Back, a tap outside, the sheet dragged down)
 *   is the page's own leave act, the trim presets' Close and the BPM form's
 *   Cancel, sent once; a page the system took down is not shown again for
 *   that session (sheetLeft / formLeft, marked where the leave was sent: a
 *   model of either owner carries the owner's whole plan, a question over
 *   the list included, so its leave button is there to send).
 * <li>Every other model that names neither owner nor the page's editor
 *   takes the page down.
 * </ul>
 * A page is shown with its model's buttons: the buttons are the live plan
 * (overlay_buttons.h, written whole by ui_snapshot.cpp's write_overlay
 * whenever either owner stands; the editor's interval publishes neither
 * owner, and the page stands under the editor by the rule above); a page
 * that stands keeps its button views, their acts looked up in the
 * model shown, so an act whose button has left finds nothing to send.
 *
 * <p>THE TWO SECTIONS ARRIVE IN ONE BURST, the OVERLAY before the EDITOR (the
 * hub's section order), so each listener only posts ONE RECONCILE to the UI
 * thread's queue, which runs after the burst and reads the newest of both.
 */
final class PresetsBpmSurface implements UiSurface {

    /** The trim presets' leave act, its Close (TrimPresetsButtonAct). */
    private static final String SHEET_LEAVE = "Close";
    /** The BPM form's leave act, its Cancel (BpmFormButtonAct). */
    private static final String FORM_LEAVE = "Cancel";

    /** The glyph buttons' drawings, by the overlay button's name. */
    private static final Map<String, Integer> GLYPHS = new HashMap<>();
    static {
        GLYPHS.put("HighlightDown", R.drawable.ic_keyboard_arrow_down);
        GLYPHS.put("HighlightUp", R.drawable.ic_keyboard_arrow_up);
    }

    /** The dialog's button slots by the model's order from its end. */
    private static final int[] DIALOG_SLOTS = {
        DialogInterface.BUTTON_POSITIVE, DialogInterface.BUTTON_NEGATIVE,
        DialogInterface.BUTTON_NEUTRAL,
    };

    private UiHub hub;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable reconcile = this::reconcile;
    private boolean reconcilePosted;

    private Sheet sheet;
    private Form form;
    // The session whose page the system took down (its leave act sent).
    private long sheetLeft;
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

        if (sheet != null && !sheet.showing()) sheet = null;
        if (owner == UiModels.Overlay.OWNER_TRIM_PRESETS) {
            if (sheet != null) {
                sheet.bind(ov);
            } else if (ov.session != sheetLeft && !ov.buttons.isEmpty()) {
                sheet = new Sheet(ov);
            }
        } else if (sheet != null && !editing(ed, UiModels.Editor.WHICH_PRESET_NAME)) {
            sheet.close();
            sheet = null;
        }

        if (form != null && !form.showing()) form = null;
        if (owner == UiModels.Overlay.OWNER_BPM_FORM) {
            if (form != null) {
                form.bind(ov);
            } else if (ov.session != formLeft && !ov.buttons.isEmpty()) {
                form = new Form(ov);
            }
        } else if (form != null && !editing(ed, UiModels.Editor.WHICH_BPM_FIELD)) {
            form.close();
            form = null;
        }
    }

    private static boolean editing(UiModels.Editor ed, int which) {
        return ed != null && ed.active && ed.which == which;
    }

    /** One page: the model it shows, whose session every command carries. */
    private abstract static class Page {
        UiModels.Overlay shown;

        abstract void bind(UiModels.Overlay model);

        abstract boolean showing();

        abstract void close();

        /**
         * The act of the button named `name` in the model shown; whether it
         * was sent (an act whose button has left the model shown finds
         * nothing, the class comment).
         */
        final boolean act(String name, boolean held) {
            final UiModels.Button b = shown.button(name);
            if (b == null) return false;
            UiCommands.overlayAct(shown.session, b.act, held);
            return true;
        }

        final void row(int row) {
            UiCommands.rowTap(shown.listing, row);
        }

        /**
         * A button's face from its model: enabled, the word (a word button
         * wears it, a key names itself by it on hover), the hold.
         */
        final void face(Button view, UiModels.Button b, boolean glyph) {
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
    }

    /** THE TRIM PRESETS' SHEET (the class comment). */
    private final class Sheet extends Page {
        private final BottomSheetDialog dialog;
        private final PresetsBpmRows rows;
        private final LinearLayout buttonRow;
        private final List<String> names = new ArrayList<>();
        private final Map<String, MaterialButton> views = new HashMap<>();

        Sheet(UiModels.Overlay model) {
            dialog = new BottomSheetDialog(hub.activity());
            final Context context = dialog.getContext();
            final View content = LayoutInflater.from(context)
                    .inflate(R.layout.presets_bpm_sheet, null, false);
            final RecyclerView list = content.findViewById(R.id.presets_bpm_sheet_rows);
            list.setLayoutManager(new LinearLayoutManager(context));
            rows = new PresetsBpmRows(R.drawable.ic_bookmark, false, this::row);
            list.setAdapter(rows);
            buttonRow = content.findViewById(R.id.presets_bpm_sheet_buttons);
            dialog.setContentView(content, new ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT));
            dialog.getBehavior().setSkipCollapsed(true);
            dialog.getBehavior().setState(BottomSheetBehavior.STATE_EXPANDED);
            dialog.setOnCancelListener(d -> {
                if (act(SHEET_LEAVE, false)) sheetLeft = shown.session;
            });
            bind(model);
            dialog.show();
            hub.inFront(dialog);
        }

        @Override
        void bind(UiModels.Overlay model) {
            shown = model;
            rows.show(model.rows, model.highlight);
            if (model.buttons.isEmpty()) return;
            if (!sameNames(model.buttons)) {
                buttonRow.removeAllViews();
                names.clear();
                views.clear();
                final LayoutInflater inflater = LayoutInflater.from(buttonRow.getContext());
                for (UiModels.Button b : model.buttons) {
                    final Integer glyph = GLYPHS.get(b.name);
                    final MaterialButton view = (MaterialButton) inflater.inflate(
                            glyph != null ? R.layout.presets_bpm_key : R.layout.presets_bpm_word,
                            buttonRow, false);
                    if (glyph != null) view.setIconResource(glyph);
                    final String name = b.name;
                    view.setOnClickListener(v -> act(name, false));
                    buttonRow.addView(view);
                    names.add(name);
                    views.put(name, view);
                }
            }
            for (UiModels.Button b : model.buttons) {
                face(views.get(b.name), b, GLYPHS.containsKey(b.name));
            }
        }

        private boolean sameNames(List<UiModels.Button> buttons) {
            if (buttons.size() != names.size()) return false;
            for (int i = 0; i < buttons.size(); ++i) {
                if (!buttons.get(i).name.equals(names.get(i))) return false;
            }
            return true;
        }

        @Override
        boolean showing() {
            return dialog.isShowing();
        }

        @Override
        void close() {
            dialog.dismiss();
        }
    }

    /** THE BPM FORM'S DIALOG (the class comment). */
    private final class Form extends Page {
        private final AlertDialog dialog;
        private final PresetsBpmRows rows;
        // The button named in each of DIALOG_SLOTS, null where none stands.
        private final String[] slots = new String[DIALOG_SLOTS.length];

        Form(UiModels.Overlay model) {
            shown = model;
            final MaterialAlertDialogBuilder builder =
                    new MaterialAlertDialogBuilder(hub.activity());
            final Context context = builder.getContext();
            final RecyclerView list = (RecyclerView) LayoutInflater.from(context)
                    .inflate(R.layout.presets_bpm_form, null, false);
            list.setLayoutManager(new LinearLayoutManager(context));
            rows = new PresetsBpmRows(R.drawable.ic_music_note, true, this::row);
            list.setAdapter(rows);
            builder.setTitle(R.string.presets_bpm_form_title);
            builder.setView(list);
            final int n = model.buttons.size();
            for (int k = 0; k < slots.length && k < n; ++k) {
                final UiModels.Button b = model.buttons.get(n - 1 - k);
                slots[k] = b.name;
                switch (DIALOG_SLOTS[k]) {
                    case DialogInterface.BUTTON_POSITIVE:
                        builder.setPositiveButton(b.word, null);
                        break;
                    case DialogInterface.BUTTON_NEGATIVE:
                        builder.setNegativeButton(b.word, null);
                        break;
                    default:
                        builder.setNeutralButton(b.word, null);
                        break;
                }
            }
            builder.setOnCancelListener(d -> {
                if (act(FORM_LEAVE, false)) formLeft = shown.session;
            });
            dialog = builder.create();
            dialog.show();
            hub.inFront(dialog);
            // The buttons exist once the dialog is shown: each sends its act
            // and leaves the dialog standing.
            for (int k = 0; k < slots.length; ++k) {
                if (slots[k] == null) continue;
                final String name = slots[k];
                final Button view = dialog.getButton(DIALOG_SLOTS[k]);
                view.setOnClickListener(v -> act(name, false));
            }
            bind(model);
        }

        @Override
        void bind(UiModels.Overlay model) {
            shown = model;
            rows.show(model.rows, model.highlight);
            if (model.buttons.isEmpty()) return;
            for (int k = 0; k < slots.length; ++k) {
                if (slots[k] == null) continue;
                final UiModels.Button b = model.button(slots[k]);
                if (b != null) face(dialog.getButton(DIALOG_SLOTS[k]), b, false);
            }
        }

        @Override
        boolean showing() {
            return dialog.isShowing();
        }

        @Override
        void close() {
            dialog.dismiss();
        }
    }
}
