package com.warptempo.gui;

import android.content.DialogInterface;
import android.view.LayoutInflater;
import android.view.View;
import android.widget.Button;
import android.widget.TextView;
import androidx.activity.OnBackPressedCallback;
import androidx.appcompat.app.AlertDialog;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import com.google.android.material.progressindicator.LinearProgressIndicator;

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
 * PromptAnswer). TWO ACTIONS, MATERIAL'S OWN ORDER (architect 2026-12-01,
 * "Take the spec"; the Dialogs guidelines, Buttons: "Dialogs should contain a
 * maximum of two actions."; "Don't place dismissive actions to the right of
 * confirming actions."): the affirmative the positive button at the right
 * end, the dismissing action the negative on its left ([Cancel] [Delete],
 * [Discard] [Save]). The model lists them in that order already, two on every
 * table and the affirmative last (prompt_answers_valid, static_asserted over
 * every table), so the first is the negative and the last the positive; the
 * library's button bar seats the negative, button2, beside the positive,
 * button1, at the trailing end (the theme's materialAlertDialogTheme,
 * ThemeOverlay.Material3Expressive.MaterialAlertDialog, sets alertDialogStyle
 * MaterialAlertDialog.Material3Expressive, whose android:layout is
 * m3expressive_alert_dialog.xml, which includes m3_alert_dialog_actions.xml:
 * Material Components 1.14.0, read). THE STOCK
 * DISMISSAL ANSWERS CANCEL: Back and a tap outside cancel the dialog (an
 * alert dialog's defaults: Dialog.onBackPressed cancels a cancelable dialog,
 * and AlertController.AlertParams.mCancelable starts true), and the cancel
 * sends Cancel's answer, every question's dismissal, a button or not
 * (app_state.h, PromptState's fact (ii)).
 *
 * <p>THE PROGRESS PAGE (a commanded render's, a single one's as a batch's,
 * or a dropped file's copy's: the model says which by its words alone,
 * AppState::BatchProgress) is the same alert
 * dialog with the model's sentence as
 * its message, the library's LinearProgressIndicator and the count beneath
 * it (res/layout/modal_surface_progress.xml), and one
 * button, the model's Cancel word, its negative. THE BAR'S MODE IS THE
 * MODEL'S (its `indeterminate` bit; the rule and the spec's words, read, at
 * BatchProgress::indeterminate): DETERMINATE on the model's fraction where
 * progress is counted (every render, the running render's own percent under
 * its count of entries, "1 of 1" for a single one, architect 2026-12-09; a
 * copy's bytes of a known size), INDETERMINATE at the library's default
 * animation where nothing can be counted (a copy with no size), nothing
 * custom. The mode is set at the show; ONE SWITCH HAS A PRODUCER,
 * indeterminate to determinate (a dropped score's zip offered with no size
 * learning its total), and it is the library's own (fill); the other
 * direction has none and is not handled. THE COUNT LINE ALWAYS STANDS:
 * every model carries one. A TAP OUTSIDE DOES NOT
 * DISMISS IT (a render is not stopped by a stray tap), AND BACK IS CANCEL'S
 * OWN ACT AND NOTHING MORE: it sends the page's Cancel, exactly as the
 * button does, and the dialog stands until the model closes the page — a
 * surface never closes a page by itself (UiHub's class comment). The
 * page's Cancel does not close it at once: a running render's page stands
 * until the worker answers the cancel, and a system dismissal ahead of
 * that would uncover the main page under a render still standing, with no
 * new model to show the dialog again while its bytes stay unchanged. So
 * Back is taken on the dialog's own back dispatcher (showProgress), the
 * stock road PageShell's pages take, and the dialog is never cancelled. A
 * model of the same page (its session unchanged) updates the dialog in
 * place.
 *
 * <p>A BUTTON NEVER DISMISSES ITS DIALOG: its click sends the answer (or the
 * progress page's Cancel) and the next model takes the dialog down, so a
 * command the native side drops (sent from a page that has since changed)
 * leaves the dialog showing what still stands. EVERY COMMAND CARRIES THE
 * SESSION OF THE MODEL ITS DIALOG WAS BUILT FROM; a new session (a question
 * replacing a question, the save-failed rung) is a new dialog. A QUESTION'S
 * system dismissal (Back, the outside tap) takes its dialog down at once:
 * the Cancel it sends closes the question in the same call on the native
 * side (every arm of GuiPrompt::activate_response's Cancel), so the next
 * model is the page closed; a Cancel the native side drops (a stale
 * session) meets a model that has already moved on.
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
        final UiModels.Answer dismissing = modal.answers.get(0);
        final UiModels.Answer affirmative = modal.answers.get(1);
        final MaterialAlertDialogBuilder builder =
                new MaterialAlertDialogBuilder(hub.activity())
                        .setMessage(modal.text)
                        .setPositiveButton(affirmative.word, null)
                        .setNegativeButton(dismissing.word, null)
                        .setOnCancelListener(d -> {
                            forget(d);
                            UiCommands.answer(session,
                                    UiModels.Answer.KEY_CANCEL);
                        });
        show(builder, modal);
        answerOn(DialogInterface.BUTTON_POSITIVE, session, affirmative);
        answerOn(DialogInterface.BUTTON_NEGATIVE, session, dismissing);
    }

    private void showProgress(UiModels.Modal modal) {
        final long session = modal.session;
        final MaterialAlertDialogBuilder builder =
                new MaterialAlertDialogBuilder(hub.activity());
        final View view = LayoutInflater.from(builder.getContext())
                .inflate(R.layout.modal_surface_progress, null);
        bar = view.findViewById(R.id.modal_surface_progress_bar);
        count = view.findViewById(R.id.modal_surface_progress_count);
        // The bar's mode as the model gives it, set before the dialog shows
        // (the class comment: the library's own indeterminate animation).
        bar.setIndeterminate(modal.indeterminate);
        builder.setMessage(modal.text)
                .setView(view)
                .setNegativeButton(modal.cancelWord, null);
        fill(modal, false);
        show(builder, modal);
        dialog.setCanceledOnTouchOutside(false);
        final Button cancel = dialog.getButton(DialogInterface.BUTTON_NEGATIVE);
        cancel.setOnClickListener(v -> UiCommands.progressCancel(session));
        // BACK IS CANCEL'S OWN ACT AND NOTHING MORE (the class comment): a
        // callback always enabled on the dialog's OnBackPressedDispatcher
        // takes every Back, so the dispatcher's fallback, the dialog's own
        // cancel, never runs (PageShell's road, read there). Added after
        // show(), on this thread, before any Back can reach the dialog.
        dialog.getOnBackPressedDispatcher().addCallback(
                new OnBackPressedCallback(true) {
                    @Override
                    public void handleOnBackPressed() {
                        UiCommands.progressCancel(session);
                    }
                });
    }

    private void updateProgress(UiModels.Modal modal) {
        dialog.setMessage(modal.text);
        fill(modal, true);
    }

    // The bar on the model's fraction (of the indicator's stock range) and
    // the count beneath it; an update that raises the bar animates it, the
    // stock way (A RISE RIDES ... below).
    // THE BAR'S ACCESSIBILITY LABEL IS THE DIALOG'S MESSAGE, the batch's
    // sentence that names the process (architect 2026-12-07, "5 agree";
    // Progress indicators, Accessibility, read: "write an accessibility
    // label that describes the purpose of the progress indicator. The label
    // should include the process ... and the affected content"), set here
    // from the same model text as the message beside it, at the show and at
    // every update, so the two never disagree; the amount is the platform's
    // own, ProgressBar's range and state description.
    // AN INDETERMINATE MODEL SETS NO PROGRESS: on an indeterminate bar the
    // library's setProgressCompat is its own switch to determinate (it holds
    // the value and changes mode at the end of the animation's cycle), so a
    // determinate model arriving over an indeterminate bar — the one switch
    // with a producer, the class comment — takes the stock switch here, and
    // nothing else sets the mode after the show.
    // A RISE RIDES THE LIBRARY'S OWN ANIMATION, A FALL JUMPS (architect
    // 2026-12-09, the bar the running render's own progress): with
    // `animated` the library's determinate drawable springs from the length
    // it shows to the new one in either direction, and without it it jumps
    // there (setProgressCompat's own fork, the drawable's
    // jumpToCurrentState). Inside one render the model's fraction only rises
    // (the engine's percent, then 100), so every update there animates; the
    // one fall is a batch's next entry starting again at 0, which would
    // otherwise run the bar visibly backward from full, so it takes the
    // stock jump. A copy's bar only grows.
    private void fill(UiModels.Modal modal, boolean animated) {
        if (!modal.indeterminate) {
            final int progress = (int) Math.round(modal.done * bar.getMax());
            bar.setProgressCompat(
                    progress, animated && progress >= bar.getProgress());
        }
        bar.setContentDescription(modal.text);
        count.setText(modal.count);
    }

    // Shown, it is the window in front (UiHub.inFront).
    private void show(MaterialAlertDialogBuilder builder, UiModels.Modal modal) {
        dialog = builder.show();
        hub.inFront(dialog);
        HoverLayer.seat(dialog);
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
