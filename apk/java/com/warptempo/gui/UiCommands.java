package com.warptempo.gui;

import java.nio.charset.StandardCharsets;

/**
 * THE CHROME'S SENDER (architect 2026-11-29, the port to real Material 3
 * components): one typed method per command a Material view sends down to
 * the native side. THE COMMANDS' ONE STATEMENT is src/gui/ui_command.h's
 * GuiUiCommand: the kinds by number and what each kind's fields carry; the
 * methods below fill exactly those fields and nothing here restates their
 * meaning beyond what a caller needs. THE KIND NUMBERS AND THE FLAG VALUES
 * ARE ONE LIST WITH THAT HEADER, EDITED IN ONE ACT (nothing compiles this
 * file against it).
 *
 * <p>EVERY METHOD IS CALLED ON THE UI THREAD and returns at once: the command
 * joins the one ordered queue the canvas's touches ride (the JNI contract,
 * src/gui/android_bridge_glue.cpp's head), so a command and a touch keep
 * their order. NOTHING COMES BACK: the native side answers by publishing
 * the state the command left, which the hub hands to the surfaces.
 *
 * <p>EVERY COMMAND OF A PAGE CARRIES THAT PAGE'S SESSION, read from the model
 * the view was built from, never from a newer one: the native side drops a
 * command whose session is no longer the live page's, so a tap on a view the
 * chrome has not yet replaced cannot act on a page that replaced it under a
 * new session. The picker's pages share one session (the project picker, the
 * settings page, its value list, the trim presets, the BPM form:
 * ui_snapshot.cpp's overlay owner), so between two of them a row tap is
 * told apart by the listing's id alone and a button by its act code alone
 * (the act and the word it was shown with: src/gui/ui_command.h's
 * OverlayAct). A surface therefore keeps, with each view it shows,
 * the session of the model it showed. keyTap carries no session: its door
 * judges the key as last published and the glyph it was tapped on
 * (src/gui/ui_command.h's head).
 */
final class UiCommands {

    private UiCommands() {
    }

    // GuiUiCommand::Kind, by number.
    private static final int KIND_KEY_TAP         = 0;
    private static final int KIND_ANSWER          = 1;
    private static final int KIND_OVERLAY_ACT     = 2;
    private static final int KIND_ROW_TAP         = 3;
    private static final int KIND_CARD_DISMISS    = 4;
    private static final int KIND_PROGRESS_CANCEL = 5;
    private static final int KIND_EDITOR_COMMIT   = 6;
    private static final int KIND_EDITOR_CANCEL   = 7;
    private static final int KIND_EDITOR_KEY      = 8;
    private static final int KIND_SCRUB           = 9;

    // GuiUiCommand's flag bit and values.
    private static final int FLAG_HELD    = 1;
    private static final int SCRUB_BEGIN  = 0;
    private static final int SCRUB_MOVE   = 1;
    private static final int SCRUB_END    = 2;
    private static final int SCRUB_CANCEL = 3;

    /** editorKey's `which`: the tempo (or bound) step up. */
    static final int EDITOR_KEY_UP      = 0;
    /** The step down. */
    static final int EDITOR_KEY_DOWN    = 1;
    /** Toggle Inherit on the text. */
    static final int EDITOR_KEY_INHERIT = 2;
    /** The completion. */
    static final int EDITOR_KEY_TAB     = 3;

    // THE ONE ROAD DOWN (Java_com_warptempo_gui_UiCommands_nativeCommand,
    // src/gui/android_bridge_glue.cpp, bound by name: MainActivity's static
    // initialiser has loaded the library before any view exists to send).
    private static native void nativeCommand(int kind, long session, long a,
                                             long b, int flags, byte[] text);

    /**
     * A ROSTER KEY'S TAP. `key` is its roster index (UiModels.Roster),
     * `glyph` the glyph index the key wore when it was tapped
     * (UiModels.Key.glyph), `held` true for the long click of a key that
     * admits a hold. UiKeys.bind sends all of this for a bound key; a surface
     * calls this only for a key it drives by another view (a menu item).
     */
    static void keyTap(int key, boolean held, int glyph) {
        nativeCommand(KIND_KEY_TAP, 0L, key, glyph, held ? FLAG_HELD : 0, null);
    }

    /** A QUESTION'S ANSWER: UiModels.Modal.session and the Answer's key. */
    static void answer(long session, int key) {
        nativeCommand(KIND_ANSWER, session, key, 0L, 0, null);
    }

    /**
     * AN OVERLAY BUTTON'S ACT: UiModels.Overlay.session and the Button's
     * act; `held` true for the long click of a button whose `hold` is not
     * empty.
     */
    static void overlayAct(long session, int act, boolean held) {
        nativeCommand(KIND_OVERLAY_ACT, session, act, 0L,
                      held ? FLAG_HELD : 0, null);
    }

    /** A LIST ROW'S TAP: UiModels.Overlay.listing and the row's index. */
    static void rowTap(long listing, int row) {
        nativeCommand(KIND_ROW_TAP, listing, row, 0L, 0, null);
    }

    /** A CARD'S DISMISSAL: UiModels.Notices.epoch and the Card's id. */
    static void cardDismiss(long epoch, long id) {
        nativeCommand(KIND_CARD_DISMISS, epoch, id, 0L, 0, null);
    }

    /** THE PROGRESS PAGE'S CANCEL: UiModels.Modal.session. */
    static void progressCancel(long session) {
        nativeCommand(KIND_PROGRESS_CANCEL, session, 0L, 0L, 0, null);
    }

    /**
     * AN EDITOR'S COMMIT: UiModels.Editor.session and the field's whole
     * text. A refused commit leaves the editor standing (the EDITOR section
     * still active) and says why: on a form editor's own error line
     * (Editor.refusal), over the marker's row a timed notice.
     */
    static void editorCommit(long session, CharSequence text) {
        nativeCommand(KIND_EDITOR_COMMIT, session, 0L, 0L, 0, utf8(text));
    }

    /** AN EDITOR'S CANCEL: nothing is committed and the editor closes. */
    static void editorCancel(long session) {
        nativeCommand(KIND_EDITOR_CANCEL, session, 0L, 0L, 0, null);
    }

    /**
     * ONE OF THE EDITOR'S EXTRA KEYS (`which` an EDITOR_KEY_*), on the
     * field's text as it stands: the whole text and the field's selection,
     * JAVA INDICES into it (Selection.getSelectionStart / End; equal for a
     * caret alone). The native side rewrites the text and commits nothing;
     * the new text comes back in the EDITOR section under a new revision.
     */
    static void editorKey(long session, CharSequence text, int selectionStart,
                          int selectionEnd, int which) {
        final String s = text.toString();
        nativeCommand(KIND_EDITOR_KEY, session, byteOffset(s, selectionStart),
                      byteOffset(s, selectionEnd), which, utf8(s));
    }

    /**
     * A SCRUB'S GESTURE: Begin when the knob is taken, Move with each
     * position it is carried to, End with the position it is dropped at,
     * Cancel when the gesture is lost. `session` is UiModels.Scrub.session
     * and a position is in that model's units. The sound pauses while the
     * knob is held and the drop commits; a knob dropped with no Move sent
     * seeks nothing.
     */
    static void scrubBegin(long session) {
        nativeCommand(KIND_SCRUB, session, 0L, 0L, SCRUB_BEGIN, null);
    }

    static void scrubMove(long session, long position) {
        nativeCommand(KIND_SCRUB, session, position, 0L, SCRUB_MOVE, null);
    }

    static void scrubEnd(long session, long position) {
        nativeCommand(KIND_SCRUB, session, position, 0L, SCRUB_END, null);
    }

    static void scrubCancel(long session) {
        nativeCommand(KIND_SCRUB, session, 0L, 0L, SCRUB_CANCEL, null);
    }

    // TEXT CROSSES AS UTF-8 BYTES, never a jstring (the rule recorded at
    // MainActivity.clipboardGet), and a selection as byte offsets into them.
    private static byte[] utf8(CharSequence text) {
        return text.toString().getBytes(StandardCharsets.UTF_8);
    }

    private static long byteOffset(String text, int javaIndex) {
        final int n = Math.max(0, Math.min(javaIndex, text.length()));
        return text.substring(0, n).getBytes(StandardCharsets.UTF_8).length;
    }
}
