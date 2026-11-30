package com.warptempo.gui;

import android.content.DialogInterface;
import android.view.LayoutInflater;
import android.view.View;
import android.widget.Button;
import android.widget.TextView;
import androidx.appcompat.app.AlertDialog;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import com.google.android.material.progressindicator.LinearProgressIndicator;
import java.util.List;

/**
 * THE QUESTIONS AND THE PROGRESS PAGE AS MATERIAL DIALOGS (architect
 * 2026-11-29, the port to real Material 3 components: "clicking on an element
 * can reveal a set of options and pop-ups ... the screen wouldn't have to
 * change underneath"). The MODAL section (UiModels.Modal) is the whole truth:
 * a dialog stands while the model says its page stands, and goes when the
 * model stops saying so, whoever ended the page.
 *
 * <p>A QUESTION is Material's alert dialog (MaterialAlertDialogBuilder, at
 * its defaults): the question its message, no title, its answers the
 * dialog's buttons, every word C++'s (the answer tables, app_state.h's
 * PromptAnswer). THE ORDER OF ANSWERS IS MATERIAL'S OWN: the affirmative the
 * positive button at the right end, Cancel the negative on its left, a third
 * answer the neutral at the far left ([Discard] [Cancel] [Save]). The model
 * lists them in that order already, the affirmative last and Cancel second to
 * last on every table (prompt_answers_valid, static_asserted over every
 * table), so the last is the positive, the one before it the negative and a
 * third the neutral. THE STOCK DISMISSAL ANSWERS CANCEL: Back and a tap
 * outside cancel the dialog (an alert dialog's defaults), and the cancel
 * sends Cancel's answer, which every question has.
 *
 * <p>THE PROGRESS PAGE is the same alert dialog with the batch's sentence as
 * its message, a determinate LinearProgressIndicator on the model's fraction
 * and the count beneath it (res/layout/modal_surface_progress.xml), and one
 * button, the model's Cancel word, its negative. A TAP OUTSIDE DOES NOT
 * DISMISS IT (a batch is not stopped by a stray tap); Back cancels it, the
 * stock dismissal, and sends the page's Cancel. A model of the same page
 * (its session unchanged) updates the dialog in place.
 *
 * <p>A BUTTON NEVER DISMISSES ITS DIALOG: its click sends the answer (or the
 * progress page's Cancel) and the next model takes the dialog down, so a
 * command the native side drops (sent from a page that has since changed)
 * leaves the dialog showing what still stands. EVERY COMMAND CARRIES THE
 * SESSION OF THE MODEL ITS DIALOG WAS BUILT FROM; a new session (a question
 * replacing a question, the save-failed rung) is a new dialog. A system
 * dismissal (Back, the outside tap) takes the dialog down at once; the next
 * model closes the page, or, if it still stands, shows it again.
 *
 * <p>THE BARREL HAS NO CHROME ROAD: a stylus-button press on an answer is a
 * consumed no-op, as on every key (UiKeys).
 */
final class ModalSurface implements UiSurface {

    private UiHub hub;
    // The dialog that stands, null with none, and the page it was built
    // from (the model's kind and session).
    private AlertDialog dialog;
    private int shownKind = UiModels.Modal.KIND_NONE;
    private long shownSession;
    // The progress dialog's two views, null while it does not stand.
    private LinearProgressIndicator bar;
    private TextView count;

    @Override
    public void attach(UiHub hub) {
        this.hub = hub;
        hub.subscribe(UiModels.Modal.class, this::onModal);
    }

    private void onModal(UiModels.Modal modal) {
        if (dialog != null
                && (modal.kind != shownKind || modal.session != shownSession)) {
            takeDown();
        }
        if (modal.kind == UiModels.Modal.KIND_QUESTION) {
            if (dialog == null) showQuestion(modal);
        } else if (modal.kind == UiModels.Modal.KIND_PROGRESS) {
            if (dialog == null) showProgress(modal);
            else updateProgress(modal);
        }
    }

    private void showQuestion(UiModels.Modal modal) {
        final long session = modal.session;
        final List<UiModels.Answer> answers = modal.answers;
        final int n = answers.size();
        final MaterialAlertDialogBuilder builder =
                new MaterialAlertDialogBuilder(hub.activity())
                        .setMessage(modal.text)
                        .setPositiveButton(answers.get(n - 1).word, null)
                        .setNegativeButton(answers.get(n - 2).word, null)
                        .setOnCancelListener(d -> {
                            forget(d);
                            UiCommands.answer(session,
                                    UiModels.Answer.KEY_CANCEL);
                        });
        if (n >= 3) builder.setNeutralButton(answers.get(n - 3).word, null);
        show(builder, modal);
        answerOn(DialogInterface.BUTTON_POSITIVE, session, answers.get(n - 1));
        answerOn(DialogInterface.BUTTON_NEGATIVE, session, answers.get(n - 2));
        if (n >= 3) {
            answerOn(DialogInterface.BUTTON_NEUTRAL, session, answers.get(n - 3));
        }
    }

    private void showProgress(UiModels.Modal modal) {
        final long session = modal.session;
        final MaterialAlertDialogBuilder builder =
                new MaterialAlertDialogBuilder(hub.activity());
        final View view = LayoutInflater.from(builder.getContext())
                .inflate(R.layout.modal_surface_progress, null);
        bar = view.findViewById(R.id.modal_surface_progress_bar);
        count = view.findViewById(R.id.modal_surface_progress_count);
        builder.setMessage(modal.text)
                .setView(view)
                .setNegativeButton(modal.cancelWord, null)
                .setOnCancelListener(d -> {
                    forget(d);
                    UiCommands.progressCancel(session);
                });
        fill(modal, false);
        show(builder, modal);
        dialog.setCanceledOnTouchOutside(false);
        final Button cancel = dialog.getButton(DialogInterface.BUTTON_NEGATIVE);
        cancel.setOnClickListener(v -> UiCommands.progressCancel(session));
        cancel.setOnContextClickListener(v -> true);
    }

    private void updateProgress(UiModels.Modal modal) {
        dialog.setMessage(modal.text);
        fill(modal, true);
    }

    // The bar on the model's fraction (of the indicator's stock range) and
    // the count beneath it; an update animates the bar, the stock way.
    private void fill(UiModels.Modal modal, boolean animated) {
        bar.setProgressCompat(
                (int) Math.round(modal.done * bar.getMax()), animated);
        count.setText(modal.count);
    }

    private void show(MaterialAlertDialogBuilder builder, UiModels.Modal modal) {
        dialog = builder.show();
        shownKind = modal.kind;
        shownSession = modal.session;
    }

    // An answer's button sends its answer and leaves the dialog standing
    // (the class comment: the next model takes it down). Set after show(),
    // which is where the dialog seats its own dismissing click.
    private void answerOn(int which, long session, UiModels.Answer answer) {
        final Button button = dialog.getButton(which);
        final int key = answer.key;
        button.setOnClickListener(v -> UiCommands.answer(session, key));
        button.setOnContextClickListener(v -> true);
    }

    // A system dismissal took `d` down: forget it if it is still ours.
    private void forget(DialogInterface d) {
        if (d != dialog) return;
        dialog = null;
        bar = null;
        count = null;
        shownKind = UiModels.Modal.KIND_NONE;
        shownSession = 0;
    }

    // The model no longer says this dialog's page stands: take it down.
    // dismiss() is not a cancel, so no command is sent.
    private void takeDown() {
        final AlertDialog d = dialog;
        forget(d);
        d.dismiss();
    }
}
