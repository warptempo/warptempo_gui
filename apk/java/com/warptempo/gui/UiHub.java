package com.warptempo.gui;

import android.app.Dialog;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import androidx.appcompat.app.AppCompatActivity;
import java.util.ArrayList;
import java.util.List;

/**
 * THE HUB, AND THE SURFACES' WHOLE CONTRACT (architect 2026-11-29, the port to
 * real Material 3 components). The native side publishes its state as
 * sections (src/gui/ui_snapshot.h); the hub decodes each into an immutable
 * model (UiModels) and hands it, ON THE UI THREAD, to the surfaces that
 * subscribed to it. A SURFACE (UiSurface) is one class of its own, with its
 * own layout files, that shows models in Material views and sends commands
 * (UiCommands). It reaches the hub through the calls this comment names, the
 * models through their fields, roster keys through UiKeys.bind and the native
 * side through UiCommands alone; its one line outside its own files is its
 * entry in MainActivity.surfaces().
 *
 * <p>WHAT A SURFACE DOES, in attach(UiHub hub):
 * <pre>
 *   hub.subscribe(UiModels.Modal.class, this::onModal);   // one per section shown
 * </pre>
 * THE MODELS, one class per section: UiModels.Roster (the keys' names),
 * Keys (every roster key's face), Bar (the piece's name, the page), Overlay
 * (the standing overlay's rows and buttons), Modal (the question or the
 * progress page), Editor (the standing editor), Notices (every card), Scrub
 * (the overlay's scrub), Timestamp (the main page's timestamp). Each class's
 * comment says what its fields are.
 *
 * <p>THE LISTENER'S RULES:
 * <ul>
 * <li>It is called on the UI thread, AT ONCE at the subscribe where the
 *   section has already been published, then at every apply that brings a
 *   newer block of the section and at nothing else. The native side sends a
 *   section only when it changed; the apply compares nothing, so two changes
 *   that return a section to the bytes last delivered before one apply hand
 *   the listener a model equal to the last.
 * <li>It is handed THE NEWEST model only. A burst of publishes is one pass
 *   that applies the newest of each section, in section order (Roster before
 *   Keys, so a key is bound by the time its face arrives); an older model of
 *   a section is never delivered after a newer one.
 * <li>THE MODEL IS THE WHOLE TRUTH OF ITS SECTION: a surface shows what the
 *   model says and keeps no state of its own about the native side. A page
 *   that stands is a model that says so (Modal.kind, Overlay.owner,
 *   Editor.active); when the model stops saying so, the surface takes its
 *   views down. A surface never closes a page by itself: it sends the
 *   command (an answer, Cancel, the leave button) and the next model closes
 *   it. A dialog dismissed by the system (Back, a tap outside) sends the
 *   page's own cancel the same way.
 * <li>hub.latest(UiModels.Keys.class) reads the newest model of a section
 *   without subscribing (null before its first publish).
 * </ul>
 *
 * <p>THE WAY BACK is UiCommands, one static typed method per command, called
 * on the UI thread: keyTap, answer, overlayAct, rowTap, cardDismiss,
 * progressCancel, editorCommit, editorCancel, editorKey, scrubBegin /
 * scrubMove / scrubEnd / scrubCancel. EVERY COMMAND OF A PAGE CARRIES THE
 * SESSION OF THE MODEL THE VIEW WAS BUILT FROM (UiCommands' class comment
 * says which field); the native side drops a command sent from a page that
 * has since changed, so a surface needs no guard of its own against a stale
 * tap. A ROSTER KEY is bound by UiKeys.bind(hub, button, "Save", icons),
 * which owns its whole behavior (the face, the tap, the hold, the
 * tooltip); a surface that shows roster keys calls it once a key and writes
 * no listener of its own on that button.
 *
 * <p>WHERE A SURFACE PUTS ITS VIEWS:
 * <ul>
 * <li>hub.activity(): the activity, for a dialog, a page or a menu
 *   (each a window of its own: it takes the activity window's focus, which
 *   the native side does not read; the app's activation is the activity's
 *   pause and resume).
 * <li>hub.root(): the window's content root (res/layout/main.xml's root), the
 *   parent a surface may find its own fixed views under by id.
 * <li>hub.inFront(dialog), right after every show() of a dialog of the
 *   surface's own (a question, an editor, a page): THE FRONT
 *   WINDOW's registry, which NoticeSurface raises a timed card in (the
 *   registry's comment below); hub.inFront(dialog, foot) for a page with
 *   keys at its foot (the render player, the trim presets, the BPM form),
 *   whose timed cards stand above that foot. hub.anchorNotices(view) seats the timed cards
 *   above a view that floats over the canvas (the marker's editor row, the
 *   score viewer's row over the page's foot), and
 *   hub.anchorNotices(null) when it goes (the notices then let go of a timed
 *   card seated above it: hub.onNoticeAnchorGone, NoticeSurface's).
 * <li>hub.canvasOverlayHost(): the FrameLayout that holds the canvas, for a
 *   view that FLOATS OVER THE CANVAS (the marker's editor row pinned to its
 *   foot). A surface adds its own child there with its own
 *   FrameLayout.LayoutParams (a gravity, margins) and removes it when its
 *   model says so. THE CANVAS IS NEVER RELAID: the host's size is fixed by
 *   the layout, the canvas fills it, and a floating child changes neither.
 *   Nothing may be added under the canvas (index 0 is the canvas's), and
 *   nothing may resize, hide or reorder the layout's fixed parts
 *   (main.xml's head says why).
 * </ul>
 * A pointer that goes down on the canvas belongs to the canvas until it
 * lifts, wherever it travels; a view floating over the canvas takes the
 * pointers that go down on it.
 *
 * <p>THE THREADS. publish is the native loop's upcall, on the loop's thread:
 * it keeps the newest bytes of the section, and at the burst's end posts ONE
 * apply to the main Handler, then returns; it never waits on the UI thread, which may itself be
 * waiting on the loop (the JNI contract's upcall rule,
 * src/gui/android_bridge_glue.cpp's head). Everything else here is the UI
 * thread's.
 */
final class UiHub {

    private static final String TAG = "warptempo";

    /** A surface's listener for one section's model. */
    interface Listener<M> {
        void onModel(M model);
    }

    private final AppCompatActivity activity;
    private final ViewGroup root;
    private final FrameLayout canvasOverlayHost;

    // THE BURST'S END, publish's section number for the signal that closes a
    // tick's sections (src/gui/ui_snapshot.h's kUiBurstEnd: one number,
    // edited in one act).
    private static final int BURST_END = -1;

    // THE NEWEST BLOCK PER SECTION, in two stages under their own small lock
    // (never the activity's monitor, which mediaState takes on the loop's
    // thread and a blocking native's caller must not hold): `burst` gathers
    // the sections of the burst the loop is publishing now, `pending` holds
    // the newest of every burst already ended, which the apply takes whole.
    // A section reaches `pending` only at its burst's end, so an apply never
    // sees part of a burst. `applyPosted` is true while one apply is queued
    // on the main Handler.
    private final Object publishLock = new Object();
    private final byte[][] burst = new byte[UiModels.SECTION_COUNT][];
    private final byte[][] pending = new byte[UiModels.SECTION_COUNT][];
    private boolean applyPosted;
    private final Handler uiHandler = new Handler(Looper.getMainLooper());
    private final Runnable apply = this::applyPending;

    // UI thread only: each section's newest block, its model once somebody
    // has asked for it (a section nobody shows is never decoded), and its
    // listeners.
    private final byte[][] latestBytes = new byte[UiModels.SECTION_COUNT][];
    private final Object[] latest = new Object[UiModels.SECTION_COUNT];
    private final List<List<Listener<Object>>> listeners = new ArrayList<>();

    UiHub(AppCompatActivity activity) {
        this.activity = activity;
        this.root = activity.findViewById(R.id.root);
        this.canvasOverlayHost = activity.findViewById(R.id.canvas_overlay_host);
        for (int s = 0; s < UiModels.SECTION_COUNT; ++s) {
            listeners.add(new ArrayList<>());
        }
    }

    AppCompatActivity activity() {
        return activity;
    }

    ViewGroup root() {
        return root;
    }

    FrameLayout canvasOverlayHost() {
        return canvasOverlayHost;
    }

    // THE FRONT WINDOW (architect 2026-11-30: a notice is raised in the
    // window the user is looking at; stock makes a snackbar on a view of the
    // window in front): every dialog a surface showed, newest last (a later
    // window stands over an earlier one, and a dialog shown again comes to
    // the top), each with the foot its timed cards stand above (null: the
    // window's own foot), and the view the cards stand above in the
    // activity's own window while one floats over the canvas. A DIALOG
    // LEAVES THE FRONT BY ITS DISMISSAL ITSELF, whoever made it (the model,
    // Back, a tap outside): Dialog.isShowing turns false at once,
    // front()'s walk passes over it, and every entry no longer showing is
    // dropped at the next inFront and by that walk, so the registry holds no
    // window that has gone beyond the next show or notice. UI thread only.
    private static final class Front {
        final Dialog dialog;
        final View foot;

        Front(Dialog dialog, View foot) {
            this.dialog = dialog;
            this.foot = foot;
        }
    }

    private final List<Front> fronts = new ArrayList<>();
    private View noticeAnchor;

    /** `dialog`, just shown, is the window in front while it shows. */
    void inFront(Dialog dialog) {
        inFront(dialog, null);
    }

    /**
     * `dialog`, just shown, is the window in front while it shows, and its
     * timed cards stand above `foot`, a view of its own window: the bottom
     * controls of a page that has them (architect 2026-12-01; Material
     * Components 1.14.0, docs/components/Snackbar.md, "Anchoring snackbar":
     * a snackbar sits at its parent's bottom edge, and setAnchorView places
     * it above bottom controls).
     */
    void inFront(Dialog dialog, View foot) {
        fronts.removeIf(f -> f.dialog == dialog || !f.dialog.isShowing());
        fronts.add(new Front(dialog, foot));
    }

    // The notices' road for an anchor that goes (NoticeSurface.attach).
    private Listener<View> noticeAnchorGone;

    /**
     * The view the timed cards stand above in the activity's window, a view
     * floating over the canvas (the marker's editor row, the score viewer's
     * row); null when it goes (the bottom row then). The view it replaces is
     * handed to the listener onNoticeAnchorGone set.
     */
    void anchorNotices(View anchor) {
        final View gone = noticeAnchor;
        noticeAnchor = anchor;
        if (gone != null && gone != anchor && noticeAnchorGone != null) {
            noticeAnchorGone.onModel(gone);
        }
    }

    /**
     * `listener` is handed every floating view anchorNotices ceases to name,
     * at once (the one listener: NoticeSurface's).
     */
    void onNoticeAnchorGone(Listener<View> listener) {
        noticeAnchorGone = listener;
    }

    // The newest dialog still showing, null with none.
    private Front front() {
        for (int i = fronts.size() - 1; i >= 0; --i) {
            final Front f = fronts.get(i);
            if (f.dialog.isShowing() && f.dialog.getWindow() != null) return f;
            fronts.remove(i);
        }
        return null;
    }

    /**
     * THE VIEW A SNACKBAR IS MADE ON: the content frame of the window in
     * front (Snackbar.make seats it in that frame), the activity's root
     * where no dialog shows.
     */
    View noticeParent() {
        final Front f = front();
        return f == null ? root : f.dialog.getWindow().findViewById(android.R.id.content);
    }

    /**
     * THE VIEW A SNACKBAR STANDS ABOVE (setAnchorView), always a view of the
     * window noticeParent names (the library measures the anchor's top
     * against its parent's bottom on the screen, BaseTransientBottomBar
     * .calculateBottomMarginForAnchorView): in the activity's window the
     * floating view anchorNotices named, else the main page's bottom row; in
     * a dialog's window the foot its inFront named, else none, the window's
     * foot.
     */
    View noticeAnchor() {
        final Front f = front();
        if (f != null) return f.foot;
        return noticeAnchor != null ? noticeAnchor : root.findViewById(R.id.bottom_row);
    }

    /**
     * Subscribe `listener` to the section whose model is `model`. Called at
     * once with the newest model where one has been published.
     */
    @SuppressWarnings("unchecked")
    <M> void subscribe(Class<M> model, Listener<? super M> listener) {
        final int section = UiModels.sectionOf(model);
        listeners.get(section).add((Listener<Object>) listener);
        final Object newest = model(section);
        if (newest != null) listener.onModel(model.cast(newest));
    }

    /** The newest model of a section, null before its first publish. */
    <M> M latest(Class<M> model) {
        return model.cast(model(UiModels.sectionOf(model)));
    }

    // A section's newest model, decoded from its newest block at the first
    // ask; null before the section's first publish.
    private Object model(int section) {
        if (latest[section] == null && latestBytes[section] != null) {
            latest[section] = UiModels.decode(section, latestBytes[section]);
        }
        return latest[section];
    }

    /**
     * THE SNAPSHOT'S UPCALL (MainActivity.publish hands it on), ON THE LOOP'S
     * THREAD: one section's bytes, sent only when they changed, or THE
     * BURST'S END (BURST_END, no bytes), sent once after a tick's last
     * changed section. A section is gathered into the burst; the burst's end
     * hands the burst's sections over and posts the one apply, so A BURST IS
     * ONE PASS (the listener's rules above). A section the chrome does not
     * know is one logcat line.
     */
    void publish(int section, byte[] data) {
        if (section == BURST_END) {
            synchronized (publishLock) {
                for (int s = 0; s < UiModels.SECTION_COUNT; ++s) {
                    if (burst[s] == null) continue;
                    pending[s] = burst[s];
                    burst[s] = null;
                }
                if (applyPosted) return;
                applyPosted = true;
            }
            uiHandler.post(apply);
            return;
        }
        if (section < 0 || section >= UiModels.SECTION_COUNT || data == null) {
            Log.w(TAG, "snapshot: section " + section + " is not the chrome's");
            return;
        }
        synchronized (publishLock) {
            burst[section] = data;
        }
    }

    // THE APPLY, ON THE UI THREAD: every section's newest block taken at
    // once, then decoded and delivered in section order. A listener may
    // subscribe while it is called (the list is copied for the walk).
    private void applyPending() {
        final byte[][] taken = new byte[UiModels.SECTION_COUNT][];
        synchronized (publishLock) {
            for (int s = 0; s < UiModels.SECTION_COUNT; ++s) {
                taken[s] = pending[s];
                pending[s] = null;
            }
            applyPosted = false;
        }
        for (int s = 0; s < UiModels.SECTION_COUNT; ++s) {
            if (taken[s] == null) continue;
            latestBytes[s] = taken[s];
            latest[s] = null;
            if (listeners.get(s).isEmpty()) continue;
            final Object model = model(s);
            for (Listener<Object> listener : new ArrayList<>(listeners.get(s))) {
                listener.onModel(model);
            }
        }
    }
}
