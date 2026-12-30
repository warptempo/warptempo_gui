package com.warptempo.gui;

import android.content.DialogInterface;
import android.text.Editable;
import android.text.InputFilter;
import android.text.TextWatcher;
import android.view.LayoutInflater;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import androidx.appcompat.app.AlertDialog;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import com.google.android.material.textfield.TextInputEditText;
import com.google.android.material.textfield.TextInputLayout;

/**
 * THE EDITORS (architect 2026-11-29, the port to real Material 3 components:
 * "our on-screen keyboard [goes] (the system's: '5. Accept.')"): EVERY EDITOR
 * IS A STOCK TEXT FIELD WITH THE SYSTEM KEYBOARD, shown from the EDITOR
 * section (UiModels.Editor) while it says an editor stands. STOCK DECIDES THE
 * SHAPE (architect 2026-11-29: "Just do whatever is normal with Android. I
 * closed OK because of the GTK language."), and IT IS ONE SHAPE FOR EVERY
 * EDITOR (architect 2026-12-03, of the marker's editor: "could we just use
 * the normal pop-up, like in settings? If I go to projects repository, there
 * we see a little pop-up and the screen goes dark"; "make the flag editor a
 * regular osk like the settings osks and remove all autocomplete from text
 * input"): THE PLATFORM'S ONE-FIELD DIALOG (MaterialAlertDialogBuilder at its
 * defaults but for the space it keeps above and below itself, next; its
 * stock dim behind it, layout/editor_surface_dialog.xml), for
 * a marker's flag, an iteration bound, a settings value, a trim preset's
 * name, a BPM form field and a dropped file's new project's name (architect
 * 2026-12-08: its field opens empty) alike, nothing of it branching on the kind but
 * what the model says (the label, the text, the cap). The platform's own
 * Cancel and OK; OK and the keyboard's Done the commit; Cancel, Back and a
 * tap outside the cancel. A dialog is a window of its own and seats itself
 * above the keyboard; its window asks for the keyboard at once. THE SPACE
 * ABOVE AND BELOW IT IS THE LIBRARY'S FOR A SHORT SCREEN, 10 dp, in the place
 * of the 80 dp the library gives a screen at least 480 dp tall (architect
 * 2026-12-29: "The keyboard takes up a lot of that space. If we could make
 * the text box larger, I mean, I think that's the only option. We need to do
 * that."): the library reads the SCREEN's height, never the room the keyboard
 * leaves the window, and this dialog always stands over the keyboard, where,
 * at the tablet's largest Screen zoom (the screen 576 dp tall, density 2.5),
 * the 80 dp squeeze the field until its text does not show
 * (@dimen/editor_dialog_inset_vertical, values/dialogs.xml, the number and
 * its source). The sides, the centering in the room above the keyboard and
 * the field's height stay the library's. EVERY FIELD
 * CARRIES MATERIAL'S LABEL (architect 2026-11-30: "no labels was due to lack
 * of design precedent/rule - now we have a rule. ok to add label"): the
 * TextInputLayout's hint at the library's defaults (hintEnabled true,
 * TextInputLayout's constructor), its words the model's (Editor.label;
 * editor_label, ui_snapshot.cpp, composes them). The label floats onto the
 * outline while the field is focused or holds text
 * (TextInputLayout.updateLabelState), so on these fields, which open focused,
 * it stands in its small form on the outline from the open. NOTHING
 * COMPLETES: the field has no end icon and no key of ours.
 *
 * <p>THE TEXT IS JAVA'S WHILE IT IS TYPED AND THE NATIVE SIDE'S AT EVERY ACT:
 * Done and OK send the field's text (UiCommands.editorCommit), Cancel, Back
 * and a tap outside send the cancel (editorCancel). THE FIELD TAKES THE
 * MODEL'S TEXT AND SELECTION ONLY WHEN THE SECTION'S REVISION MOVES
 * (Editor.revision: a new editor, opening with its text selected whole), and
 * keeps its own typing otherwise. A COMMIT THE NATIVE SIDE REFUSES LEAVES THE
 * FIELD AS IT STANDS (the editor doors in input_ui_commands.cpp own the
 * rule): the section stays active, and the revision that moves because the
 * native side took the committed text in is passed over where that text is
 * the field's, so the caret and the selection stay the field's own. THE
 * REFUSAL'S SENTENCE (architect 2026-12-01: "we follow the spec unless
 * there's a reason to discuss it") stands ON THE FIELD'S OWN ERROR LINE,
 * Material's TextInputLayout.setError at the library's defaults but the
 * line's announcement (seatRefusal); the native side publishes the line (Editor.refusal,
 * Editor.refusals). The field closes when the section goes inactive or a new
 * editor's session replaces it, never by this class's own decision: the
 * commands are sent and the next model closes it (UiHub's listener rules),
 * but for a dialog the system dismisses itself (Back, a tap outside), whose
 * cancel is then sent.
 *
 * <p>The system's own copy and paste serve the fields.
 */
final class EditorSurface implements UiSurface {

    private UiHub hub;

    // THE SHOWN EDITOR: its session (0 with none), the revision the field
    // last took, and whether the last command sent was a commit (the
    // refusal's rule in the class comment). A dialog the system has
    // dismissed leaves `session` standing with no field, so a model of the
    // same session still in flight shows nothing until its cancel lands.
    private long session;
    private int takenRevision;
    private int takenRefusals;
    private boolean commitSent;
    private TextInputEditText field;
    private TextInputLayout fieldLayout;
    private AlertDialog dialog;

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
        commitSent = false;
        takenRefusals = model.refusals;
        openDialog();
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
    // (read_bpm_beats and read_bpm_tempo, warpmarkers.h). A settings value,
    // a trim preset's name and a new project's name are free text, UTF-8:
    // their limit is the commit's refusal alone (input_ui_commands.cpp's
    // editor doors).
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
        // THE SPACE ABOVE AND BELOW (the class comment): the library's
        // short-screen inset, the sides left as its style resolves them.
        final int inset = hub.activity().getResources()
                .getDimensionPixelSize(R.dimen.editor_dialog_inset_vertical);
        dialog = builder.setView(content)
                .setBackgroundInsetTop(inset)
                .setBackgroundInsetBottom(inset)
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

    private void close() {
        if (dialog != null) {
            final AlertDialog going = dialog;
            dialog = null;
            going.dismiss();
        }
        dropField();
        session = 0;
    }

    private void dropField() {
        field = null;
        fieldLayout = null;
    }

    // -- the field ----------------------------------------------------------

    // THE KEYBOARD'S DONE IS THE COMMIT; the keyboard stays up, so a refused
    // commit leaves the field ready to type on.
    private void bindField() {
        field.setOnEditorActionListener((v, actionId, event) -> {
            if (actionId != EditorInfo.IME_ACTION_DONE) return false;
            commit();
            return true;
        });
    }

    private void commit() {
        if (field == null) return;
        commitSent = true;
        UiCommands.editorCommit(session, field.getText() == null ? "" : field.getText());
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
        seatRefusal(model);
    }

    // THE REFUSAL ON THE FIELD'S ERROR LINE (Editor.refusal; the road
    // is the native editor door's, input_ui_commands.cpp): a moved count with
    // a sentence shows it, so the same refusal twice shows twice; an empty
    // line clears it. TextInputLayout.setError at the library's defaults,
    // but the announcement below (Material Components 1.14.0, TextInputLayout / IndicatorViewController
    // / EndCompoundLayout): errorEnabled is false until the first sentence,
    // which enables it and adds the error line under the box, so the dialog
    // grows by that line once and keeps its room while it stands (hideError
    // leaves the line INVISIBLE, errorEnabled true); the box's stroke, the
    // label and the line wear colorError; the error icon (mtrl_ic_error)
    // stands at the field's end while the line shows and goes as the line
    // clears (EndCompoundLayout.updateErrorIconVisibility), which every edit
    // does; the line is an accessibility live region with no content
    // description of its own, so the sentence itself is read, and it is an
    // ASSERTIVE one where the library's default is polite (the layout's
    // errorAccessibilityLiveRegion, layout/editor_surface_dialog.xml says
    // why).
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

    // A dialog's button: its click.
    private static void bindButton(View button, View.OnClickListener click) {
        button.setOnClickListener(click);
    }
}
