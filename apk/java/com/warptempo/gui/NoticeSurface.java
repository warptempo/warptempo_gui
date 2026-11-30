package com.warptempo.gui;

import android.view.LayoutInflater;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import com.google.android.material.snackbar.Snackbar;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * THE NOTICES (architect 2026-11-29, the port to real Material 3 components:
 * "STANDING ERRORS: Whatever is stock, whatever is normal"). The NOTICES
 * section (UiModels.Notices) shown in two stock forms; THE NATIVE SIDE OWNS
 * THE CARDS (src/gui/notifications.h's head: the ids, the standing cards'
 * sync and words), BUT A TIMED CARD'S TIME IS THE SNACKBAR'S OWN.
 *
 * <p>A TIMED CARD IS THE STOCK SNACKBAR, ONE AT A TIME: a timed card new to
 * the section shows as a Snackbar (Material Components 1.14.0) MADE IN THE
 * WINDOW IN FRONT (architect 2026-11-30: a notice is raised in the window the
 * user is looking at; UiHub.noticeParent, the registry's owner): a dialog's,
 * a page's or the sheet's content frame where one stands, at that window's
 * foot, so a refused commit's reason or a list's "No render is selected"
 * shows over the window that raised it; else the activity's content frame,
 * anchored above the marker's editor row where it stands (over the system
 * keyboard; a snackbar seated there goes when the row goes, anchorGone) and
 * above the main page's bottom row otherwise
 * (UiHub.noticeAnchor; setAnchorView). Snackbar.make seats it in the content
 * frame it is handed. A NOTICE IS RAISED AFTER THE PASS THAT BROUGHT IT
 * (one apply posted behind the hub's pass, which reads the newest section):
 * the list surfaces settle their own windows by a reconcile posted from the
 * same pass, and a window that pass takes down is never the one a card is
 * raised in. A snackbar whose window goes while it shows goes with it, and
 * its card is left to the native side's clock. AT THE STOCK
 * DURATION, Snackbar.LENGTH_LONG (architect 2026-11-30: stock wherever
 * Google's design has an answer; the library's SnackbarManager times it,
 * lengthened where the system's accessibility timeout asks). WHEN THE
 * SNACKBAR LEAVES BY ITS OWN TIMEOUT THE SURFACE DISMISSES ITS CARD
 * (UiCommands.cardDismiss), so the model follows the component. IT ALSO
 * GOES WHEN ITS CARD LEAVES THE SECTION FIRST (a dismissal, the native bump,
 * the native side's own clock where that runs out first). A new
 * card replaces the one showing by the library's own rule (SnackbarManager:
 * a show dismisses the current one and the new one follows it); a burst that
 * brings several new cards shows the newest, the list's head. A CARD IS NEW
 * ONLY WHERE ITS ID IS GREATER THAN EVERY ID THIS SURFACE HAS SEEN IN THE
 * CARD'S EPOCH (UiModels.Notices): the section lists every standing card, so a
 * dismissal, which leaves older cards in the list, raises nothing.
 * A HELD INPUT'S REPEAT IS ONE CARD: the native side answers each repeat of
 * one refusal by removing the card and pushing the same words again under a
 * new id (GuiNotifications::notify's carve-out), so a new card whose words are
 * the showing snackbar's, arriving in the model that took the showing card
 * away, takes over the snackbar that stands instead of replacing it; a
 * deliberate second press leaves the first card standing and shows anew.
 * THE SNACKBAR TAKES NO GESTURE: its swipe exists only inside a
 * CoordinatorLayout (BaseTransientBottomBar sets up its SwipeDismissBehavior
 * only there), and a window's content frame is none (the bottom sheet's
 * CoordinatorLayout stands inside its window's content frame, not above it).
 *
 * <p>THE STANDING CARD: every standing notice (UiModels.Card.standing: the
 * struck card, the GitHub card, the checkpoint's and the pull's failures),
 * ONE LINE EACH in the model's order, newest first, in ONE Material card in
 * the error-container tones floating at the canvas's top right
 * (layout/notice_card.xml, in UiHub.canvasOverlayHost), added while one stands
 * and removed when none does. A LINE IS RE-WORDED IN PLACE as the model
 * re-words its card (the card keeps its id). A TAP ON A LINE DISMISSES THAT
 * CARD (UiCommands.cardDismiss) and the next model takes the line away. A
 * press anywhere on the card is the card's (it consumes what no line takes,
 * as the snackbar's own view does), so nothing reaches the canvas under it.
 * A new epoch, a new project, rebuilds the card from the new model, so every
 * line's dismissal carries the epoch of the model it was built from.
 */
final class NoticeSurface implements UiSurface {

    private UiHub hub;
    private long epoch;
    private long newestSeen;

    // THE SNACKBAR showing, the timed card it shows (its id and words); null
    // with none.
    private Snackbar snackbar;
    private long snackbarId;
    private String snackbarText;

    // THE STANDING CARD, its line container, and each line by its card's id
    // in the order shown; null and empty while no standing card stands.
    private View card;
    private LinearLayout lines;
    private final List<Long> lineIds = new ArrayList<>();
    private final Map<Long, TextView> lineViews = new HashMap<>();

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
    // the editor row's leaving would strand it at the row's old height. It is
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
            removeCard();
        }
        showTimed(notices.cards);
        showStanding(notices.cards);
        for (UiModels.Card c : notices.cards) newestSeen = Math.max(newestSeen, c.id);
    }

    private void showTimed(List<UiModels.Card> cards) {
        UiModels.Card fresh = null;
        UiModels.Card shown = null;
        for (UiModels.Card c : cards) {
            if (c.standing) continue;
            if (fresh == null && c.id > newestSeen) fresh = c;
            if (snackbar != null && c.id == snackbarId) shown = c;
        }
        if (fresh != null) {
            if (snackbar != null && shown == null && fresh.text.equals(snackbarText)) {
                snackbarId = fresh.id;
                return;
            }
            snackbar = Snackbar.make(hub.noticeParent(), fresh.text, Snackbar.LENGTH_LONG);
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
    // follows a held input's repeat, the class comment), in the epoch it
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

    private void showStanding(List<UiModels.Card> cards) {
        final List<UiModels.Card> standing = new ArrayList<>();
        for (UiModels.Card c : cards) {
            if (c.standing) standing.add(c);
        }
        if (standing.isEmpty()) {
            removeCard();
            return;
        }
        if (card == null) {
            final FrameLayout host = hub.canvasOverlayHost();
            card = LayoutInflater.from(host.getContext())
                    .inflate(R.layout.notice_card, host, false);
            card.setOnTouchListener((v, event) -> true);
            lines = card.findViewById(R.id.notice_lines);
            host.addView(card);
        }
        final List<Long> ids = new ArrayList<>(standing.size());
        for (UiModels.Card c : standing) ids.add(c.id);
        if (!ids.equals(lineIds)) {
            lines.removeAllViews();
            final Map<Long, TextView> kept = new HashMap<>();
            for (UiModels.Card c : standing) {
                TextView line = lineViews.get(c.id);
                if (line == null) line = newLine(c.id);
                kept.put(c.id, line);
                lines.addView(line);
            }
            lineViews.clear();
            lineViews.putAll(kept);
            lineIds.clear();
            lineIds.addAll(ids);
        }
        for (UiModels.Card c : standing) {
            final TextView line = lineViews.get(c.id);
            if (!c.text.contentEquals(line.getText())) line.setText(c.text);
        }
    }

    private TextView newLine(long id) {
        final TextView line = (TextView) LayoutInflater.from(lines.getContext())
                .inflate(R.layout.notice_line, lines, false);
        final long builtEpoch = epoch;
        line.setOnClickListener(v -> UiCommands.cardDismiss(builtEpoch, id));
        return line;
    }

    private void removeCard() {
        if (card != null) hub.canvasOverlayHost().removeView(card);
        card = null;
        lines = null;
        lineIds.clear();
        lineViews.clear();
    }
}
