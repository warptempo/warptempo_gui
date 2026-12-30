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
 * ui_snapshot.cpp's overlay owner), so between two of them a row tap and
 * a row's slider are told apart by the listing's id alone and a button by
 * its act code alone
 * (the act and the word it was shown with: src/gui/ui_command.h's
 * OverlayAct). A surface therefore keeps, with each view it shows,
 * the session of the model it showed. keyTap carries no session: its door
 * judges the key as last published and the glyph it was tapped on
 * (src/gui/ui_command.h's head); keyRunStep is keyTap with the run bit, and
 * keyRunEnd and menuOpen carry none either, judging no key. THE ONE
 * EXCEPTION to a page's session is the leave of the render player and of the score viewer:
 * the opener's own keyTap, with no session (architect 2026-12-07;
 * PageShell.tapOpener owns it and its reason).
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
    private static final int KIND_SCRUB           = 8;
    private static final int KIND_KEY_RUN_END     = 9;
    private static final int KIND_ROW_SLIDE       = 10;
    private static final int KIND_MENU_OPEN       = 11;

    // GuiUiCommand's flag bits and values.
    private static final int FLAG_HELD    = 1;
    private static final int FLAG_RUN     = 2;
    private static final int SCRUB_BEGIN  = 0;
    private static final int SCRUB_MOVE   = 1;
    private static final int SCRUB_END    = 2;
    private static final int SLIDE_MOVE   = 0;
    private static final int SLIDE_END    = 1;

    // THE ONE ROAD DOWN (Java_com_warptempo_gui_UiCommands_nativeCommand,
    // src/gui/android_bridge_glue.cpp, bound by name: MainActivity's static
    // initialiser has loaded the library before any view exists to send).
    private static native void nativeCommand(int kind, long session, long a,
                                             long b, int flags, byte[] text);

    /**
     * A ROSTER KEY'S TAP. `key` is its roster index (UiModels.Roster),
     * `glyph` the glyph index the key wore when it was tapped
     * (UiModels.Key.glyph), `held` true for the long click of a key that
     * admits a hold, or for the menu's row that is its hold. UiKeys.bind sends
     * all of this for a bound key; a surface
     * calls this only for a key's tap made by another road (a menu's row,
     * MainPageSurface's THE TWO MENUS; the system's
     * Back as the open page's leave: MainPageSurface's, PageShell.tapOpener).
     */
    static void keyTap(int key, boolean held, int glyph) {
        nativeCommand(KIND_KEY_TAP, 0L, key, glyph, held ? FLAG_HELD : 0, null);
    }

    /**
     * A STEP OF A HELD KEY'S RUN: the roster key's plain tap carrying the
     * run bit, every step of the run its first included (UiKeys.Repeat, the
     * roster's Binding). The native side is told the run stands, which holds
     * the preview's render back until the run's end (GuiTargetRender's THE
     * HELD KEY'S RUN, src/gui/target_render.h) and, where the step re-warps
     * the picture, moves it at the run's own pace in place of a tap's
     * spring (src/gui/canvas_scroll.h's THE PACED SHARE), and judges the
     * step as any tap.
     */
    static void keyRunStep(int key, int glyph) {
        nativeCommand(KIND_KEY_TAP, 0L, key, glyph, FLAG_RUN, null);
    }

    /**
     * THE END OF A HELD KEY'S RUN, sent once for every run that stood, at
     * the run's one end (UiKeys.Repeat): `key` the roster index, no session.
     * The preview's render the run held back starts here.
     */
    static void keyRunEnd(int key) {
        nativeCommand(KIND_KEY_RUN_END, 0L, key, 0L, 0, null);
    }

    /**
     * A MENU'S OPEN: one of the main page's two menus' keys clicked, sent
     * once at the click as its popup opens (MainPageSurface's THE TWO
     * MENUS). No session and no field. The native side stops a live play,
     * as at every key's press, and does nothing else; a row then tapped is
     * its roster key's keyTap, and the popup's dismissal sends nothing.
     */
    static void menuOpen() {
        nativeCommand(KIND_MENU_OPEN, 0L, 0L, 0L, 0, null);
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

    /**
     * A LIST ROW'S SLIDER: UiModels.Overlay.listing, the row's index and
     * the stop the handle stands on (an index into UiModels.Row.stops).
     * Move at each change of the held handle's stop: the native side puts
     * the newest value in force at its next tick and writes nothing. End
     * at its lift, with the stop it is lifted on: the value is committed. A
     * tap on the track at another stop is a Move and an End, a tap on the
     * stop the handle stands on the End alone; the handle's taking sends
     * nothing.
     */
    static void rowSlideMove(long listing, int row, int stop) {
        nativeCommand(KIND_ROW_SLIDE, listing, row, stop, SLIDE_MOVE, null);
    }

    static void rowSlideEnd(long listing, int row, int stop) {
        nativeCommand(KIND_ROW_SLIDE, listing, row, stop, SLIDE_END, null);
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
     * still active) and says why on the field's own error line
     * (Editor.refusal).
     */
    static void editorCommit(long session, CharSequence text) {
        nativeCommand(KIND_EDITOR_COMMIT, session, 0L, 0L, 0, utf8(text));
    }

    /** AN EDITOR'S CANCEL: nothing is committed and the editor closes. */
    static void editorCancel(long session) {
        nativeCommand(KIND_EDITOR_CANCEL, session, 0L, 0L, 0, null);
    }

    /**
     * A SCRUB'S GESTURE: Begin when the knob is taken, Move with each
     * position it is carried to, End with the position it is dropped at.
     * `session` is UiModels.Scrub.session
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

    // TEXT CROSSES AS UTF-8 BYTES, never a jstring (the rule recorded at
    // MainActivity.clipboardGet).
    private static byte[] utf8(CharSequence text) {
        return text.toString().getBytes(StandardCharsets.UTF_8);
    }
}
