package com.warptempo.gui;

import android.content.DialogInterface;
import android.text.Editable;
import android.text.InputFilter;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import android.widget.FrameLayout;
import androidx.activity.OnBackPressedCallback;
import androidx.appcompat.app.AlertDialog;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowCompat;
import androidx.core.view.WindowInsetsCompat;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import com.google.android.material.textfield.TextInputEditText;
import com.google.android.material.textfield.TextInputLayout;

/**
 * THE EDITORS (architect 2026-11-29, the port to real Material 3 components:
 * "our on-screen keyboard [goes] (the system's: '5. Accept.')"): EVERY EDITOR
 * IS A STOCK TEXT FIELD WITH THE SYSTEM KEYBOARD, shown from the EDITOR
 * section (UiModels.Editor) while it says an editor stands. STOCK DECIDES THE
 * SHAPE (architect 2026-11-29: "Just do whatever is normal with Android. I
 * closed OK because of the GTK language."), two shapes for the section's
 * kinds, and EVERY FIELD CARRIES MATERIAL'S LABEL (architect 2026-11-30:
 * "no labels was due to lack of design precedent/rule - now we have a rule.
 * ok to add label"): the TextInputLayout's hint at the library's defaults
 * (hintEnabled true, TextInputLayout's constructor), its words the model's
 * (Editor.label; editor_label, ui_snapshot.cpp, composes them). The label
 * floats onto the outline while the field is focused or holds text
 * (TextInputLayout.updateLabelState), so on these fields, which open focused,
 * it stands in its small form on the outline from the open:
 * <ul>
 * <li>THE FORM EDITORS (a settings value, a trim preset's name, a BPM form
 *   field) are the platform's one-field dialog (MaterialAlertDialogBuilder,
 *   layout/editor_surface_dialog.xml): the platform's own Cancel and OK, OK
 *   and the keyboard's Done the commit, Cancel, Back and a tap outside the
 *   cancel. Where the completion acts (Editor.tabLive: a settings value) it
 *   is the field's end icon. A dialog is a window of its own and seats itself
 *   above the keyboard; its window asks for the keyboard at once.
 * <li>THE MARKER'S EDITOR (a flag's, an iteration bound's), for which stock
 *   has no shape, is A ROW PINNED ABOVE THE SYSTEM KEYBOARD
 *   (layout/editor_surface_row.xml), floating over the canvas in the
 *   overlay host: the field, the keys the system keyboard does not have (the
 *   step down and up, Toggle Inherit, the completion), each greyed where the
 *   model says it means nothing, then Cancel; the keyboard's Done commits and
 *   Back cancels. THE WINDOW IS adjustNothing AND THE CANVAS IS NEVER RELAID:
 *   the row stands at the host's foot and is lifted by the keyboard's
 *   overlap of the host, a translation, no layout, re-seated at every inset
 *   dispatch the window's decor view hears (seatRow, where the platform's
 *   road for the keyboard's inset is stated), so it rises with the keyboard
 *   and comes back down when the keyboard goes.
 * </ul>
 *
 * <p>THE TEXT IS JAVA'S WHILE IT IS TYPED AND THE NATIVE SIDE'S AT EVERY ACT:
 * Done and OK send the field's text (UiCommands.editorCommit), Cancel and
 * Back send the cancel (editorCancel), an extra key sends the text and the
 * field's selection (editorKey), and the native side rewrites it and commits
 * nothing. THE FIELD TAKES THE MODEL'S TEXT AND SELECTION ONLY WHEN THE
 * SECTION'S REVISION MOVES (Editor.revision: a new editor, opening with its
 * text selected whole; an extra key's rewrite), and keeps its own typing
 * otherwise. A COMMIT THE NATIVE SIDE REFUSES LEAVES THE FIELD AS IT STANDS
 * (the editor doors in input_ui_commands.cpp own the rule): the
 * section stays active, and the revision that moves because the native side
 * took the committed text in is passed over where that text is the field's,
 * so the caret and the selection stay the field's own. THE REFUSAL'S
 * SENTENCE (architect 2026-12-01: "we follow the spec unless there's a
 * reason to discuss it") stands ON A FORM EDITOR'S OWN ERROR LINE, Material's
 * TextInputLayout.setError at the library's defaults (seatRefusal), and a
 * timed notice over the marker's row, which has no room under its field;
 * the native side decides the road and publishes the line (Editor.refusal,
 * Editor.refusals). The field closes when
 * the section goes inactive or a new editor's session replaces it, never by
 * this class's own decision: the commands are sent and the next model closes
 * it (UiHub's listener rules), but for a dialog the system dismisses itself
 * (Back, a tap outside), whose cancel is then sent.
 *
 * <p>The system's own copy and paste serve the fields.
 */
final class EditorSurface implements UiSurface {

    private UiHub hub;

    // THE SHOWN EDITOR: its session (0 with none), its shape, the revision
    // the field last took, and whether the last command sent was a commit
    // (the refusal's rule in the class comment). A dialog the system has
    // dismissed leaves `session` standing with no field, so a model of the
    // same session still in flight shows nothing until its cancel lands.
    private long session;
    private boolean rowShape;
    private int takenRevision;
    private int takenRefusals;
    private boolean commitSent;
    private TextInputEditText field;
    private TextInputLayout fieldLayout;

    // The form editors' dialog.
    private AlertDialog dialog;

    // The marker's editor's row, its keys, and its Back while it stands.
    private View row;
    private MaterialButton down;
    private MaterialButton up;
    private MaterialButton inherit;
    private MaterialButton tab;
    private OnBackPressedCallback back;

    @Override
    public void attach(UiHub hub) {
        this.hub = hub;
        hub.subscribe(UiModels.Editor.class, this::onEditor);
    }

    private void onEditor(UiModels.Editor model) {
        if (!model.active) {
            close();
            return;
        }
        if (model.session != session) {
            close();
            open(model);
        }
        apply(model);
    }

    // -- opening and closing ------------------------------------------------

    private void open(UiModels.Editor model) {
        session = model.session;
        rowShape = model.which == UiModels.Editor.WHICH_FLAG
                || model.which == UiModels.Editor.WHICH_BOUND;
        commitSent = false;
        takenRefusals = model.refusals;
        if (rowShape) {
            openRow();
        } else {
            openDialog();
        }
        // THE LABEL, the model's words (Editor.label), as the layout's hint:
        // TextInputLayout.setHint, the hint set on the layout and never on
        // its EditText (the library's TextField.md). A session's label does
        // not change, so it is set once, at the open.
        fieldLayout.setHint(model.label);
        seatLengthLimit(model);
        takeText(model);
    }

    // THE FIELD NEVER TAKES MORE THAN ITS EDITOR ALLOWS (architect
    // 2026-11-30): the editor's cap (Editor.cap, text_editor::pending_cap) is
    // in UTF-8 bytes and the stock InputFilter.LengthFilter counts chars, so
    // it is the field's limit WHERE THE KIND'S GRAMMAR IS ASCII and a byte is
    // a char: a marker's flag (the canonical line, warpmarkers_parse.h's
    // parse_single_canonical_line), an iteration bound (parse_signed_2dp_cents
    // and parse_signed_hops, flag_editor.cpp) and a BPM form field
    // (read_bpm_beats and read_bpm_tempo, warpmarkers.h). A settings value and
    // a trim preset's name are free text, UTF-8: their limit is the commit's
    // refusal alone (input_ui_commands.cpp's editor doors).
    private void seatLengthLimit(UiModels.Editor model) {
        final boolean ascii = model.which == UiModels.Editor.WHICH_FLAG
                || model.which == UiModels.Editor.WHICH_BOUND
                || model.which == UiModels.Editor.WHICH_BPM_FIELD;
        if (!ascii) return;
        field.setFilters(new InputFilter[] {new InputFilter.LengthFilter(model.cap)});
    }

    private void openDialog() {
        final MaterialAlertDialogBuilder builder =
                new MaterialAlertDialogBuilder(hub.activity());
        final View content = LayoutInflater.from(builder.getContext())
                .inflate(R.layout.editor_surface_dialog, null);
        fieldLayout = content.findViewById(R.id.editor_surface_dialog_layout);
        field = content.findViewById(R.id.editor_surface_dialog_field);
        bindField();
        clearRefusalOnEdit(fieldLayout);
        final long shown = session;
        dialog = builder.setView(content)
                .setNegativeButton(android.R.string.cancel, null)
                .setPositiveButton(android.R.string.ok, null)
                // THE SYSTEM'S DISMISSAL (Back, a tap outside) is the
                // cancel: the dialog has already gone, so the field goes
                // with it and the session stands until the model closes it.
                .setOnCancelListener(d -> {
                    dropField();
                    dialog = null;
                    UiCommands.editorCancel(shown);
                })
                .create();
        // THE KEYBOARD AT ONCE: the dialog's window asks for it while its
        // field holds the focus.
        final Window window = dialog.getWindow();
        if (window != null) {
            window.setSoftInputMode(
                    WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
        }
        field.requestFocus();
        dialog.show();
        hub.inFront(dialog);
        HoverLayer.seat(dialog);
        // The two buttons send their command and leave the dialog standing
        // for the model to close (AlertDialog's own listener would dismiss
        // it at once; the listener set after show replaces that one).
        bindButton(dialog.getButton(DialogInterface.BUTTON_POSITIVE), v -> commit());
        bindButton(dialog.getButton(DialogInterface.BUTTON_NEGATIVE),
                   v -> UiCommands.editorCancel(shown));
    }

    private void openRow() {
        final FrameLayout host = hub.canvasOverlayHost();
        row = LayoutInflater.from(hub.activity())
                .inflate(R.layout.editor_surface_row, host, false);
        fieldLayout = row.findViewById(R.id.editor_surface_row_layout);
        field = row.findViewById(R.id.editor_surface_row_field);
        down = row.findViewById(R.id.editor_surface_row_down);
        up = row.findViewById(R.id.editor_surface_row_up);
        inherit = row.findViewById(R.id.editor_surface_row_inherit);
        tab = row.findViewById(R.id.editor_surface_row_tab);
        final MaterialButton cancel = row.findViewById(R.id.editor_surface_row_cancel);
        bindField();
        bindKey(down, UiCommands.EDITOR_KEY_DOWN);
        bindKey(up, UiCommands.EDITOR_KEY_UP);
        bindKey(inherit, UiCommands.EDITOR_KEY_INHERIT);
        bindKey(tab, UiCommands.EDITOR_KEY_TAB);
        final long shown = session;
        cancel.setOnClickListener(v -> UiCommands.editorCancel(shown));

        // AT THE HOST'S FOOT, over the canvas, lifted by the keyboard
        // (seatRow) at every inset dispatch the window makes. THE DISPATCH
        // IS HEARD ON THE WINDOW'S DECOR VIEW, the one view of the window
        // every dispatch reaches (seatRow says why no view of the layout
        // hears one): its listener runs the decor's own policy first and
        // hands on what that policy returns, the listener pattern
        // View.onApplyWindowInsets' documentation gives, so the decor and
        // everything under it receive what they receive with no listener;
        // close takes it off.
        host.addView(row, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM));
        HoverLayer.seat(row);
        final View decor = hub.activity().getWindow().getDecorView();
        decor.setOnApplyWindowInsetsListener((v, insets) -> {
            final WindowInsets out = v.onApplyWindowInsets(insets);
            seatRow();
            return out;
        });
        decor.requestApplyInsets();
        // The timed cards stand above the row while it stands
        // (UiHub.noticeAnchor).
        hub.anchorNotices(row);

        // BACK WHILE THE ROW STANDS IS ITS CANCEL: its callback, tied to the
        // activity's lifecycle and registered after MainPageSurface's, is
        // asked before it at every start
        // (MainPageSurface's THE ORDER OF THE BACK CALLBACKS), so a stop and
        // a start while the row stands keep Back the row's. With the
        // keyboard up, the keyboard takes the first Back and goes down, as
        // everywhere on the platform. close removes it, observer and all.
        back = new OnBackPressedCallback(true) {
            @Override
            public void handleOnBackPressed() {
                UiCommands.editorCancel(shown);
            }
        };
        hub.activity().getOnBackPressedDispatcher().addCallback(hub.activity(), back);

        // THE KEYBOARD AT ONCE, once the focused field is attached.
        field.requestFocus();
        final View focused = field;
        field.post(() -> WindowCompat.getInsetsController(
                hub.activity().getWindow(), focused).show(WindowInsetsCompat.Type.ime()));
    }

    // THE KEYBOARD'S OVERLAP OF THE HOST LIFTS THE ROW: the window's ime
    // inset less the room between the host's foot and the window's, so the
    // row's foot stands on the keyboard's top edge (and at the host's foot
    // where the keyboard reports no overlap: down, floating or split). A
    // translation: nothing is laid out. Where the inset comes from and why
    // it is heard on the decor view, as read in AOSP android-15.0.0_r1:
    // - THE KEYBOARD'S INSET REACHES THIS adjustNothing WINDOW. The server
    //   hands the window the keyboard's source among the sources of the
    //   windows above it (WindowState.updateAboveInsetsState, getInsetsState;
    //   InsetsPolicy.enforceInsetsPolicyForTarget strips it from the
    //   keyboard's own window alone), and the client's
    //   InsetsState.calculateInsets puts every source into getInsets(type):
    //   the soft input mode only chooses whether the ime joins the legacy
    //   system window insets (ime under SOFT_INPUT_ADJUST_RESIZE alone)
    //   and calculateVisibleInsets' pan. The keyboard's inset is its height
    //   over the window (InsetsSource.calculateInsets: ime, the bottom), and
    //   the window is the whole display: an activity's decor sets
    //   FLAG_LAYOUT_IN_SCREEN and fits no insets (PhoneWindow.generateLayout,
    //   setFitInsetsTypes(0)), so the keyboard never resizes it and the
    //   inset is the keyboard's top edge's distance from the display's foot.
    // - NO VIEW OF THE LAYOUT HEARS AN INSET DISPATCH. The decor fits the
    //   system windows (setDecorFitsSystemWindows is never called; targetSdk
    //   34 enforces no edge to edge), so the window's content root (the
    //   platform's screen_simple, fitsSystemWindows, made framework-optional
    //   by PhoneWindow.installDecor) takes the bars' insets as its padding
    //   through PhoneWindow's sDefaultContentInsetsApplier, which returns
    //   them consumeSystemWindowInsets(): every type's map dropped, so
    //   WindowInsets.isConsumed, and ViewGroup.dispatchApplyWindowInsets
    //   goes no further. Only the decor view (ViewRootImpl.dispatchApplyInsets'
    //   host) and that root hear one, at every change of the window's insets
    //   (InsetsController.onStateChanged and notifyVisibilityChanged, then
    //   ViewRootImpl.notifyInsetsChanged): the keyboard's coming and its
    //   going each land as its slide starts (InsetsSourceConsumer.
    //   onAnimationStateChanged applies the source's requested visibility
    //   once the animation runs): the row rises at once and the keyboard
    //   slides up to it, and the row drops at once and the keyboard, whose
    //   window stands above the app's, slides down off it; no follower of
    //   the slide is built. So the row is seated from the decor's dispatch
    //   (openRow), and the inset is read off the root's insets
    //   (View.getRootWindowInsets: ViewRootImpl.getWindowInsets, recomputed
    //   by that same dispatch before the decor hears it).
    private void seatRow() {
        if (row == null) return;
        final FrameLayout host = hub.canvasOverlayHost();
        final WindowInsetsCompat insets = ViewCompat.getRootWindowInsets(host);
        final int ime = insets == null ? 0 : insets.getInsets(WindowInsetsCompat.Type.ime()).bottom;
        final int[] at = new int[2];
        host.getLocationInWindow(at);
        final int below = host.getRootView().getHeight() - (at[1] + host.getHeight());
        row.setTranslationY(-Math.max(0, ime - below));
    }

    private void close() {
        if (dialog != null) {
            final AlertDialog going = dialog;
            dialog = null;
            going.dismiss();
        }
        if (row != null) {
            if (field != null) {
                WindowCompat.getInsetsController(hub.activity().getWindow(), field)
                        .hide(WindowInsetsCompat.Type.ime());
            }
            hub.activity().getWindow().getDecorView().setOnApplyWindowInsetsListener(null);
            hub.anchorNotices(null);
            hub.canvasOverlayHost().removeView(row);
            row = null;
            down = up = inherit = tab = null;
        }
        if (back != null) {
            back.remove();
            back = null;
        }
        dropField();
        session = 0;
    }

    private void dropField() {
        field = null;
        fieldLayout = null;
    }

    // -- the field and the keys ---------------------------------------------

    // THE KEYBOARD'S DONE IS THE COMMIT; the keyboard stays up, so a refused
    // commit leaves the field ready to type on.
    private void bindField() {
        field.setOnEditorActionListener((v, actionId, event) -> {
            if (actionId != EditorInfo.IME_ACTION_DONE) return false;
            commit();
            return true;
        });
    }

    private void bindKey(MaterialButton key, int which) {
        key.setOnClickListener(v -> sendKey(which));
    }

    private void commit() {
        if (field == null) return;
        commitSent = true;
        UiCommands.editorCommit(session, field.getText() == null ? "" : field.getText());
    }

    private void sendKey(int which) {
        if (field == null) return;
        final Editable text = field.getText();
        if (text == null) return;
        commitSent = false;
        UiCommands.editorKey(session, text, field.getSelectionStart(),
                             field.getSelectionEnd(), which);
    }

    // -- the model onto the views -------------------------------------------

    private void apply(UiModels.Editor model) {
        if (field == null) return;
        if (model.revision != takenRevision) {
            final String mine = field.getText() == null ? "" : field.getText().toString();
            if (!(commitSent && model.text.equals(mine))) takeText(model);
            takenRevision = model.revision;
            commitSent = false;
        }
        if (rowShape) {
            down.setEnabled(model.stepLive);
            up.setEnabled(model.stepLive);
            inherit.setEnabled(model.inheritLive);
            tab.setEnabled(model.tabLive);
        } else {
            seatCompletion(model.tabLive);
            seatRefusal(model);
        }
    }

    // THE REFUSAL ON THE FORM EDITOR'S ERROR LINE (Editor.refusal; the road
    // is the native editor door's, input_ui_commands.cpp): a moved count with
    // a sentence shows it, so the same refusal twice shows twice; an empty
    // line clears it. TextInputLayout.setError at the library's defaults
    // (Material Components 1.14.0, TextInputLayout / IndicatorViewController
    // / EndCompoundLayout): errorEnabled is false until the first sentence,
    // which enables it and adds the error line under the box, so the dialog
    // grows by that line once and keeps its room while it stands (hideError
    // leaves the line INVISIBLE, errorEnabled true); the box's stroke, the
    // label and the line wear colorError; the error icon (mtrl_ic_error)
    // takes the end's place while the line shows, the completion's end icon
    // coming back as the line clears (EndCompoundLayout.
    // updateEndLayoutVisibility), which every edit does; the line is a polite
    // accessibility live region (errorAccessibilityLiveRegion) with no
    // content description of its own, so the sentence itself is read.
    private void seatRefusal(UiModels.Editor model) {
        if (model.refusal.isEmpty()) {
            if (fieldLayout.getError() != null) fieldLayout.setError(null);
        } else if (model.refusals != takenRefusals) {
            fieldLayout.setError(model.refusal);
        }
        takenRefusals = model.refusals;
    }

    // THE LINE GOES AT THE USER'S NEXT CHANGE OF THE TEXT, as a stock form's
    // does: the typing is the field's and the native side does not see it,
    // so the field clears its own line, and the native side's copy ends at
    // the editor's next command.
    private static void clearRefusalOnEdit(TextInputLayout layout) {
        final EditText edit = layout.getEditText();
        if (edit == null) return;
        edit.addTextChangedListener(new TextWatcher() {
            @Override
            public void beforeTextChanged(CharSequence s, int start, int count, int after) {}

            @Override
            public void onTextChanged(CharSequence s, int start, int before, int count) {}

            @Override
            public void afterTextChanged(Editable s) {
                if (layout.getError() != null) layout.setError(null);
            }
        });
    }

    // THE MODEL'S TEXT AND SELECTION INTO THE FIELD, the selection's fixed
    // end first (Selection takes an anchor past the caret).
    private void takeText(UiModels.Editor model) {
        takenRevision = model.revision;
        final String mine = field.getText() == null ? "" : field.getText().toString();
        if (!model.text.equals(mine)) field.setText(model.text);
        final int n = model.text.length();
        field.setSelection(Math.min(model.anchor, n), Math.min(model.caret, n));
    }

    // THE COMPLETION ON A FORM EDITOR: the field's end icon where it acts
    // (Material's custom end icon, the glyph's outlined face: an end icon is
    // no icon button, tools/icons/material_symbols.txt's head), none
    // elsewhere. Its hover name is the system's tooltip on the icon's own view.
    private void seatCompletion(boolean live) {
        final boolean shown =
                fieldLayout.getEndIconMode() == TextInputLayout.END_ICON_CUSTOM;
        if (live == shown) return;
        if (!live) {
            fieldLayout.setEndIconMode(TextInputLayout.END_ICON_NONE);
            return;
        }
        final CharSequence name = hub.activity().getString(R.string.editor_surface_complete);
        fieldLayout.setEndIconMode(TextInputLayout.END_ICON_CUSTOM);
        fieldLayout.setEndIconDrawable(R.drawable.ic_keyboard_tab);
        fieldLayout.setEndIconContentDescription(name);
        fieldLayout.setEndIconOnClickListener(v -> sendKey(UiCommands.EDITOR_KEY_TAB));
        final View icon = fieldLayout.findViewById(
                com.google.android.material.R.id.text_input_end_icon);
        if (icon != null) {
            icon.setTooltipText(name);
        }
    }

    // A dialog's button: its click.
    private static void bindButton(View button, View.OnClickListener click) {
        button.setOnClickListener(click);
    }
}
