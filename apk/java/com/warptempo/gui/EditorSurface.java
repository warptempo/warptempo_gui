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
import androidx.core.view.WindowInsetsAnimationCompat;
import androidx.core.view.WindowInsetsCompat;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import com.google.android.material.textfield.TextInputEditText;
import com.google.android.material.textfield.TextInputLayout;
import java.util.Collections;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Set;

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
 *   overlap of the host, a translation, no layout. THE ROW RIDES THE
 *   KEYBOARD'S SLIDE (architect 2026-12-02: the row follows the keyboard's
 *   slide, no motion of its own): while the platform's default show or hide
 *   animation of the keyboard runs, every frame seats it from the
 *   animation's own animated inset, the platform's insets animation
 *   callback on the window's decor view (slideFollower, which also says
 *   what the row does not promise); at rest every inset dispatch the decor
 *   view hears re-seats it (seatRow, where the platform's road for the
 *   keyboard's inset and for its slide is stated), so the row's foot stands
 *   on a docked keyboard's top edge as the keyboard rises and as it goes
 *   back down.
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

    // THE KEYBOARD'S SLIDES UNDER WAY: each ime animation whose prepare the
    // follower heard and whose end it has not, by identity (the compat
    // wrapper the proxy keeps for the platform's animation from its prepare
    // to its end, WindowInsetsAnimationCompat.Impl30.ProxyCallback's
    // mAnimations). While one stands the slide seats the row and the decor's
    // inset dispatch does not (seatRow says why).
    private final Set<WindowInsetsAnimationCompat> slides =
            Collections.newSetFromMap(new IdentityHashMap<>());

    // THE ROW RIDES THE KEYBOARD'S SLIDE (seatRow holds the proof): on the
    // decor view while the row stands, DISPATCH_MODE_CONTINUE_ON_SUBTREE so
    // the walk goes on under the decor as it would with no callback there.
    // THE ROW IS WHERE THE PLATFORM'S FRAMES PUT IT, and the follower
    // promises nothing more: (a) a slide turned around in flight (the
    // keyboard's Back while it rises, a tap on the field while it falls)
    // cancels the running one and starts the opposite slide from the full
    // shown or hidden bound (InsetsController.controlAnimationUncheckedInner,
    // InternalAnimationControlListener.onReady), the platform's own jump,
    // and the row jumps with it; (b) with a callback standing, the platform
    // runs the keyboard's default slide on this thread, with its own
    // duration and curve (InsetsController.applyAnimation); (c) the foot on
    // the keyboard's top edge holds for a docked keyboard, whose inset is
    // the height of the ime source's intersection with the window
    // (InsetsSource.calculateInsets), a keyboard that reports none leaving
    // the row at the host's foot.
    private final WindowInsetsAnimationCompat.Callback slideFollower =
            new WindowInsetsAnimationCompat.Callback(
                    WindowInsetsAnimationCompat.Callback.DISPATCH_MODE_CONTINUE_ON_SUBTREE) {
                @Override
                public void onPrepare(WindowInsetsAnimationCompat animation) {
                    if ((animation.getTypeMask() & WindowInsetsCompat.Type.ime()) != 0) {
                        slides.add(animation);
                    }
                }

                @Override
                public WindowInsetsCompat onProgress(WindowInsetsCompat insets,
                        List<WindowInsetsAnimationCompat> running) {
                    for (WindowInsetsAnimationCompat a : running) {
                        if (slides.contains(a)) {
                            seatRowAt(insets.getInsets(WindowInsetsCompat.Type.ime()).bottom);
                            break;
                        }
                    }
                    return insets;
                }

                @Override
                public void onEnd(WindowInsetsAnimationCompat animation) {
                    if (slides.remove(animation) && slides.isEmpty()) seatRow();
                }
            };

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
        // (seatRow): at rest at every inset dispatch the window makes, while
        // the keyboard slides at every frame of the slide. THE DISPATCH
        // IS HEARD ON THE WINDOW'S DECOR VIEW, the one view of the window
        // every dispatch reaches (seatRow says why no view of the layout
        // hears one): its listener runs the decor's own policy first and
        // hands on what that policy returns, the listener pattern
        // View.onApplyWindowInsets' documentation gives, so the decor and
        // everything under it receive what they receive with no listener.
        // THE SLIDE IS HEARD ON THE SAME VIEW (slideFollower), seated before
        // the keyboard is asked for below: the platform samples whether the
        // window has a callback when it makes a NEW default animation
        // (InsetsController.applyAnimation's hasAnimationCallbacks), and the
        // app's show waits for the keyboard and is made then, by either of
        // the platform's deferred roads (seatRow). While a slide runs the
        // decor's dispatch leaves the row to it. close takes both off.
        host.addView(row, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM));
        HoverLayer.seat(row);
        final View decor = hub.activity().getWindow().getDecorView();
        slides.clear();
        ViewCompat.setWindowInsetsAnimationCallback(decor, slideFollower);
        decor.setOnApplyWindowInsetsListener((v, insets) -> {
            final WindowInsets out = v.onApplyWindowInsets(insets);
            if (slides.isEmpty()) seatRow();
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
    // row's foot stands on a docked keyboard's top edge (and at the host's
    // foot where the keyboard reports no overlap: down, or a keyboard whose
    // source has none). A translation: nothing is laid out. Where the inset comes from and why
    // it is heard on the decor view, as read in AOSP android-15.0.0_r1:
    // - THE KEYBOARD'S INSET REACHES THIS adjustNothing WINDOW. The server
    //   hands the window the keyboard's source among the sources of the
    //   windows above it (WindowState.updateAboveInsetsState, getInsetsState;
    //   InsetsPolicy.enforceInsetsPolicyForTarget strips it from the
    //   keyboard's own window alone), and the client's
    //   InsetsState.calculateInsets puts every source into getInsets(type):
    //   the soft input mode only chooses whether the ime joins the legacy
    //   system window insets (ime under SOFT_INPUT_ADJUST_RESIZE alone)
    //   and calculateVisibleInsets' pan. The keyboard's inset is the height
    //   of its source's intersection with the window (InsetsSource.
    //   calculateInsets: ime, the bottom), and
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
    //   ViewRootImpl.notifyInsetsChanged). So at rest the row is seated from
    //   the decor's dispatch (openRow), and the inset is read off the root's
    //   insets (View.getRootWindowInsets: ViewRootImpl.getWindowInsets,
    //   recomputed by that same dispatch before the decor hears it).
    // - THE KEYBOARD'S DEFAULT SHOW AND HIDE IS THE APP WINDOW'S OWN ANIMATION,
    //   AND ITS FRAMES REACH THE DECOR'S CALLBACK. The server makes the focused
    //   full-screen app window the keyboard's control target (DisplayContent.
    //   computeImeControlTarget, through isImeControlledByApp and the input
    //   target's WindowState.shouldControlIme, the app window itself unless the
    //   display's remote insets target hosts the keyboard; the soft input mode
    //   is read nowhere on that road). The app's own show and hide (openRow,
    //   close) and the keyboard's own hide (its Back: ViewRootImpl's
    //   MSG_HIDE_INSETS) each run InsetsController.show or hide, then
    //   applyAnimation, which makes a client animation and samples
    //   ViewRootInsetsControllerHost.hasAnimationCallbacks (the decor's
    //   hasWindowInsetsAnimationCallback) at that moment: with a callback an
    //   InsetsAnimationControlImpl on this thread, without one the insets
    //   animation thread, which hands a view no prepare, start or progress.
    //   The sample belongs to the NEW animation alone: the app's show waits
    //   for the keyboard and is made when it answers, by either of the
    //   platform's deferred roads (the PendingControlRequest the keyboard's
    //   answer runs, or applyAnimation from onControlsChanged once the leash
    //   arrives), so openRow's callback stands before both; a hide already
    //   running keeps its runner; and an animation cancelled for a new one
    //   still has its end dispatched to the decor (InsetsController.
    //   cancelAnimation), which the follower ignores as an animation it never
    //   recorded. The adjustResize the documentation names is backward
    //   compatibility below API 30 (WindowInsetsAnimationCompat.Impl21 builds
    //   the slide from inset dispatches); the API 30 and later default
    //   animation has no gate on the adjustment mode. The callback stands on
    //   the decor because the content root stops the walk (ViewGroup.
    //   dispatchWindowInsetsAnimationPrepare and hasWindowInsetsAnimationCallback:
    //   a framework-optional root with the content insets listener and no
    //   callback of its own counts as having none and sets DISPATCH_MODE_STOP),
    //   so no view of the layout could hear the slide; the decor, the walk's
    //   first view (ViewRootInsetsControllerHost's mViewRoot.mView), is the seat
    //   reachable with this root's default policy. Under it nothing hears more
    //   or less than with no callback: the content root stops the walk as
    //   before, and the decor's other children, the bars' backgrounds, carry
    //   no callback.
    // - THE DEFAULT ANIMATION'S ORDER (InsetsController.
    //   controlAnimationUncheckedInner and startAnimation, ViewRootImpl.
    //   performTraversals): the runner's constructor dispatches onPrepare; then
    //   onAnimationStateChanged applies the source's requested visibility and
    //   asks for an inset dispatch, which the next traversal makes with the END
    //   state (the shown keyboard's whole height, or zero for a hide:
    //   LAYOUT_INSETS_DURING_ANIMATION_SHOWN / HIDDEN), before that traversal's
    //   pre-draw dispatches onStart and starts the slide, whose first onProgress
    //   (the default animator's frame at zero, applied at once while the start
    //   is being dispatched: InsetsController.scheduleApplyChangeInsets) comes
    //   before that frame is drawn; then, on that animator, one onProgress per
    //   frame (Choreographer.CALLBACK_INSETS_ANIMATION), and onEnd after the
    //   last, or at a cancel (InsetsController.cancelAnimation, onEnd dispatched
    //   whether or not the start was). So from onPrepare to onEnd the decor's
    //   dispatch, which carries the end, does not seat the row (openRow's
    //   listener), and each onProgress seats it from the insets it hands over:
    //   the window's insets of that frame, the ime source's frame moved by the
    //   slide's offset (InsetsAnimationControlImpl.updateLeashesForSide) and
    //   measured against the same window frame by the same InsetsState.
    //   calculateInsets as the root's insets, so the same window pixels
    //   seatRowAt's room below is reckoned in. At onEnd seatRow reads the last
    //   dispatched root insets, which on this road hold the end state (the
    //   traversal that began the slide applied it), and seats the row there; a
    //   later change of the source or of its visibility (the server's frame
    //   change during the slide: InsetsSourceConsumer.onAnimationStateChanged's
    //   pending frame) arrives by an ordinary dispatch, heard with no slide
    //   standing, and seats the row then. A window that dispatches no slide
    //   seats the row from the decor's dispatch alone, at once, as at rest.
    private void seatRow() {
        if (row == null) return;
        final FrameLayout host = hub.canvasOverlayHost();
        final WindowInsetsCompat insets = ViewCompat.getRootWindowInsets(host);
        seatRowAt(insets == null ? 0 : insets.getInsets(WindowInsetsCompat.Type.ime()).bottom);
    }

    // The row's foot on the keyboard's top edge, `ime` the keyboard's inset
    // over the window (seatRow).
    private void seatRowAt(int ime) {
        if (row == null) return;
        final FrameLayout host = hub.canvasOverlayHost();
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
            // The follower comes off before the keyboard is sent down, so a
            // new default hide made by this call samples no callback and runs
            // as it runs with no follower (seatRow: the insets animation
            // thread); a hide already running keeps its runner.
            final View decor = hub.activity().getWindow().getDecorView();
            ViewCompat.setWindowInsetsAnimationCallback(decor, null);
            slides.clear();
            if (field != null) {
                WindowCompat.getInsetsController(hub.activity().getWindow(), field)
                        .hide(WindowInsetsCompat.Type.ime());
            }
            decor.setOnApplyWindowInsetsListener(null);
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
