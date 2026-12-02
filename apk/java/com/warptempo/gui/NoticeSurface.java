package com.warptempo.gui;

import android.content.DialogInterface;
import android.view.View;
import androidx.appcompat.app.AlertDialog;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import com.google.android.material.snackbar.Snackbar;
import java.util.ArrayList;
import java.util.List;

/**
 * THE NOTICES (architect 2026-11-29, the port to real Material 3 components:
 * "Whatever is stock, whatever is normal"; 2026-11-30: "we shoud ahve one
 * style only ... if we use snackbar for normal errors, larger ones shoudl
 * become modals that require ackenledgement"). The NOTICES section
 * (UiModels.Notices) shown in two stock forms, one a class; THE NATIVE SIDE
 * OWNS THE CARDS (src/gui/notifications.h's head: the ids, the classes, the
 * GitHub card's sync and every card's words), BUT A TIMED CARD'S TIME IS THE
 * SNACKBAR'S OWN.
 *
 * <p>A TIMED CARD IS THE STOCK SNACKBAR, ONE AT A TIME: a timed card new to
 * the section shows as a Snackbar (Material Components 1.14.0) MADE IN THE
 * WINDOW IN FRONT (architect 2026-11-30: a notice is raised in the window the
 * user is looking at; UiHub.noticeParent, the registry's owner): a dialog's
 * or a page's content frame where one stands, at that window's foot, above
 * the page's foot row of keys where it has one (the render player, the trim
 * presets, the BPM form; UiHub.inFront's foot), so an editor's extra key's refusal or a list's
 * "No render is selected" shows over the window that raised it and leaves
 * the page's own controls clear; else the activity's content frame,
 * anchored above the marker's editor row where it stands (over the system
 * keyboard) or the score viewer's row (over the page's foot), a snackbar
 * seated there going when the row goes (anchorGone), and above the main
 * page's bottom row otherwise
 * (UiHub.noticeAnchor; setAnchorView). Snackbar.make seats it in the content
 * frame it is handed. A NOTICE IS RAISED AFTER THE PASS THAT BROUGHT IT
 * (one apply posted behind the hub's pass, which reads the newest section):
 * the list surfaces settle their own windows by a reconcile posted from the
 * same pass, and a window that pass takes down is never the one a card is
 * raised in. A snackbar whose window goes while it shows goes with it, and
 * its card is left to the native side's clock. AT THE SPEC'S DURATION,
 * TIMED_CARD_MS (its comment holds the number, the spec's sentence and the
 * ruling). WHEN THE
 * SNACKBAR LEAVES BY ITS OWN TIMEOUT THE SURFACE DISMISSES ITS CARD
 * (UiCommands.cardDismiss), so the model follows the component. IT ALSO
 * GOES WHEN ITS CARD LEAVES THE SECTION FIRST (a dismissal, the native bump,
 * the native side's own clock where that runs out first). A new
 * card replaces the one showing by the library's own rule (SnackbarManager:
 * a show dismisses the current one and the new one follows it); a burst that
 * brings several new cards shows the newest, the list's head. A CARD IS NEW
 * ONLY WHERE ITS ID IS GREATER THAN EVERY ID THIS SURFACE HAS SEEN IN THE
 * CARD'S EPOCH (UiModels.Notices): the section lists every card in the stack, so a
 * dismissal, which leaves older cards in the list, raises nothing.
 * A NEW CARD WITH THE SHOWING SNACKBAR'S WORDS, ARRIVING IN THE MODEL THAT
 * TOOK THE SHOWING CARD AWAY, TAKES OVER THE SNACKBAR THAT STANDS instead of
 * replacing it (the old card expired by the native side's clock or bumped
 * from the stack in the same delivered change as the push of the same
 * words); every press pushes its own card (GuiNotifications::notify), so a
 * second press while the first card stands shows anew.
 * THE SNACKBAR TAKES NO GESTURE: its swipe exists only inside a
 * CoordinatorLayout (BaseTransientBottomBar sets up its SwipeDismissBehavior
 * only there), and a window's content frame is none.
 *
 * <p>THE CRITICAL CARDS ARE ONE MATERIAL ALERT DIALOG TO BE ACKNOWLEDGED
 * (UiModels.Card.critical: the checkpoint's and the pull's failures, the
 * render player's failed deletes, a failing GitHub status): built as
 * ModalSurface builds a question, MaterialAlertDialogBuilder at its
 * defaults, the cards' sentences its message, one a line in the model's
 * order, newest first, NO TITLE (a question carries none), ONE BUTTON, the
 * platform's own OK (android.R.string.ok) as its positive. It stands while
 * the model lists a critical card and is RE-WORDED IN PLACE as the list or
 * a card's words change (the GitHub card's re-word; a card raised while it
 * stands joins its message). THE BUTTON DISMISSES NOTHING ITSELF (UiHub's
 * class comment; ModalSurface.answerOn): OK sends every shown card's
 * CardDismiss and the next model closes the dialog or re-words it to what
 * still stands. BACK AND A TAP OUTSIDE ACKNOWLEDGE AS OK DOES: the stock
 * cancel of an alert dialog (androidx.appcompat AlertController.AlertParams:
 * mCancelable true; AlertDialog.Builder.create: setCanceledOnTouchOutside
 * where cancelable; android.app.Dialog.onBackPressed: cancel() where
 * cancelable) takes it down at once and sends the same dismissals; the next
 * model shows it again only where a critical card still stands. A card the
 * native side takes down by itself (the GitHub card when its status stops
 * failing) closes the dialog, or leaves its message, unacknowledged. MADE
 * IN FRONT OF WHATEVER WINDOW STANDS (a question, a page, an editor; a
 * dialog shown later stands over the earlier windows), and itself the
 * window in front while it shows (UiHub.inFront), so a timed card raised
 * while it stands is a snackbar at its foot: the critical cards are shown
 * before the timed ones in one apply for that. Nothing else of the app
 * waits on it. A new epoch, a new project, takes the dialog down unanswered
 * and builds it again from the new model, so every dismissal carries the
 * epoch of the model its dialog showed.
 */
final class NoticeSurface implements UiSurface {

    // A TIMED CARD STANDS 4 s, THE SPEC'S (architect 2026-12-01, "Accept
    // all"): Material's snackbar guidelines, Behavior, "Snackbars without
    // actions can auto-dismiss after 4–10 seconds, depending on platform";
    // the range's first value. Set by the library's own means, a duration in
    // milliseconds (BaseTransientBottomBar.setDuration; SnackbarManager
    // .scheduleTimeoutLocked times any positive duration as given, where
    // LENGTH_LONG is its LONG_DURATION_MS, 2750). The system's accessibility
    // timeout still applies on top: Snackbar.getDuration hands the duration
    // to AccessibilityManager.getRecommendedTimeoutMillis, which returns the
    // larger of it and the user's timeout for content without controls.
    // The native side's own clock is longer (kNotificationMs, gui_input.h),
    // so the snackbar's timeout is the card's ordinary end.
    private static final int TIMED_CARD_MS = 4000;

    private UiHub hub;
    private long epoch;
    private long newestSeen;

    // THE SNACKBAR showing, the timed card it shows (its id and words); null
    // with none.
    private Snackbar snackbar;
    private long snackbarId;
    private String snackbarText;

    // THE CRITICAL CARDS' DIALOG, the ids it shows in the order shown and
    // its message; null and empty while no critical card stands.
    private AlertDialog dialog;
    private final List<Long> dialogIds = new ArrayList<>();
    private String dialogText;

    // The newest model, applied by the one apply posted behind the pass (the
    // class comment).
    private UiModels.Notices pending;
    private boolean applyPosted;

    @Override
    public void attach(UiHub hub) {
        this.hub = hub;
        hub.subscribe(UiModels.Notices.class, this::onNotices);
        hub.onNoticeAnchorGone(this::anchorGone);
    }

    // A SNACKBAR SEATED ABOVE A FLOATING VIEW GOES WITH THAT VIEW: the library
    // computes its height above the anchor once, at its show (BaseTransient
    // BottomBar's anchor margin; its layout listener is off by default), so
    // a row's leaving would strand it at the row's old height. It is
    // dismissed the stock way, a manual dismissal, which sends nothing
    // (timedOut) and leaves its card to the native side's clock.
    private void anchorGone(View gone) {
        if (snackbar != null && snackbar.getAnchorView() == gone) snackbar.dismiss();
    }

    private void onNotices(UiModels.Notices notices) {
        pending = notices;
        if (applyPosted) return;
        applyPosted = true;
        hub.root().post(() -> {
            applyPosted = false;
            apply(pending);
        });
    }

    private void apply(UiModels.Notices notices) {
        if (notices.epoch != epoch) {
            epoch = notices.epoch;
            newestSeen = 0;
            if (snackbar != null) snackbar.dismiss();
            snackbar = null;
            takeDownDialog();
        }
        showCritical(notices.cards);
        showTimed(notices.cards);
        for (UiModels.Card c : notices.cards) newestSeen = Math.max(newestSeen, c.id);
    }

    private void showTimed(List<UiModels.Card> cards) {
        UiModels.Card fresh = null;
        UiModels.Card shown = null;
        for (UiModels.Card c : cards) {
            if (c.critical) continue;
            if (fresh == null && c.id > newestSeen) fresh = c;
            if (snackbar != null && c.id == snackbarId) shown = c;
        }
        if (fresh != null) {
            if (snackbar != null && shown == null && fresh.text.equals(snackbarText)) {
                snackbarId = fresh.id;
                return;
            }
            snackbar = Snackbar.make(hub.noticeParent(), fresh.text, TIMED_CARD_MS);
            snackbar.setAnchorView(hub.noticeAnchor());
            snackbar.addCallback(new Snackbar.Callback() {
                @Override
                public void onDismissed(Snackbar gone, int event) {
                    timedOut(gone, event);
                }
            });
            snackbarId = fresh.id;
            snackbarText = fresh.text;
            snackbar.show();
            return;
        }
        if (snackbar == null) return;
        if (shown == null) {
            snackbar.dismiss();
            snackbar = null;
        } else if (!shown.text.equals(snackbarText)) {
            snackbarText = shown.text;
            snackbar.setText(shown.text);
        }
    }

    // THE SNACKBAR'S OWN TIMEOUT DISMISSES THE CARD IT SHOWS NOW (its id
    // follows a takeover, the class comment), in the epoch it
    // stands in. A snackbar already replaced or dropped by the section is no
    // longer the one this surface shows: it sends nothing. The one this
    // surface shows, gone by anything but its timeout (its window taken down
    // under it: the library's detach, a manual dismissal), is forgotten and
    // sends nothing.
    private void timedOut(Snackbar gone, int event) {
        if (gone != snackbar) return;
        snackbar = null;
        if (event == Snackbar.Callback.DISMISS_EVENT_TIMEOUT) {
            UiCommands.cardDismiss(epoch, snackbarId);
        }
    }

    private void showCritical(List<UiModels.Card> cards) {
        final List<Long> ids = new ArrayList<>();
        final StringBuilder text = new StringBuilder();
        for (UiModels.Card c : cards) {
            if (!c.critical) continue;
            if (!ids.isEmpty()) text.append('\n');
            text.append(c.text);
            ids.add(c.id);
        }
        if (ids.isEmpty()) {
            takeDownDialog();
            return;
        }
        dialogIds.clear();
        dialogIds.addAll(ids);
        final String message = text.toString();
        if (dialog != null) {
            if (!message.equals(dialogText)) dialog.setMessage(message);
            dialogText = message;
            return;
        }
        dialogText = message;
        dialog = new MaterialAlertDialogBuilder(hub.activity())
                .setMessage(message)
                .setPositiveButton(android.R.string.ok, null)
                .setOnCancelListener(this::cancelled)
                .show();
        hub.inFront(dialog);
        HoverLayer.seat(dialog);
        // Set after show(), which is where the dialog seats its own
        // dismissing click (ModalSurface.answerOn).
        dialog.getButton(DialogInterface.BUTTON_POSITIVE)
                .setOnClickListener(v -> acknowledge());
    }

    // EVERY CARD THE DIALOG SHOWS NOW, ACKNOWLEDGED: each one's dismissal in
    // the epoch the dialog was built in.
    private void acknowledge() {
        for (long id : new ArrayList<>(dialogIds)) UiCommands.cardDismiss(epoch, id);
    }

    // THE STOCK CANCEL (Back, a tap outside) took `d` down: if it is still
    // the dialog shown, its cards are acknowledged and it is forgotten.
    private void cancelled(DialogInterface d) {
        if (d != dialog) return;
        acknowledge();
        forgetDialog();
    }

    // The model lists no critical card, or a new epoch began: take the
    // dialog down. dismiss() is not a cancel, so nothing is sent.
    private void takeDownDialog() {
        if (dialog == null) return;
        final AlertDialog d = dialog;
        forgetDialog();
        d.dismiss();
    }

    private void forgetDialog() {
        dialog = null;
        dialogIds.clear();
        dialogText = null;
    }
}
