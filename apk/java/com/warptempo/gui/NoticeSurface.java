package com.warptempo.gui;

import com.google.android.material.snackbar.Snackbar;

/**
 * THE NOTICES' MATERIAL PART (architect 2026-11-29, the port to real Material
 * 3 components): A SNACKBAR FOR EACH NEW CARD, at the stock LONG duration,
 * anchored on the window's root, while the painted card still shows inside
 * the canvas. A CARD IS NEW ONLY WHERE ITS ID IS GREATER THAN EVERY ID THIS
 * SURFACE HAS SEEN IN THE CARD'S EPOCH (UiModels.Notices): the section lists
 * every standing card, so a dismissal, which leaves older cards standing and
 * the list's head an older card, raises nothing, and neither does a card
 * re-worded in place, which keeps its id. A burst that brings several new
 * cards shows the newest, the list's head.
 */
final class NoticeSurface implements UiSurface {

    private UiHub hub;
    private long epoch;
    private long newestSeen;

    @Override
    public void attach(UiHub hub) {
        this.hub = hub;
        hub.subscribe(UiModels.Notices.class, this::onNotices);
    }

    private void onNotices(UiModels.Notices notices) {
        if (notices.epoch != epoch) {
            epoch = notices.epoch;
            newestSeen = 0;
        }
        if (notices.cards.isEmpty()) return;
        final UiModels.Card head = notices.cards.get(0);
        if (head.id <= newestSeen) return;
        newestSeen = head.id;
        if (head.text.isEmpty()) return;
        Snackbar.make(hub.root(), head.text, Snackbar.LENGTH_LONG).show();
    }
}
