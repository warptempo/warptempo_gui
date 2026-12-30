#pragma once
// THE MATERIAL CHROME'S COMMANDS, UI TO C++ (architect 2026-11-29, the port
// to real Material 3 components): one message per act of a Material view,
// carried down by UiCommands.nativeCommand (the JNI contract's statement is
// at the head of android_bridge_glue.cpp), queued IN THE ONE ORDERED QUEUE
// the input events ride, so a command and a touch keep their arrival order,
// and handed on the loop thread to GuiPlatform::deliver_ui_command, whose
// hook is the project's (main.cpp: GuiInputHandler::on_ui_command, the doors'
// one switch). A COMMAND UNDER THE OPEN'S HOLD IS DROPPED by the hook
// (main.cpp's install), and the keys stand greyed under it (ui_snapshot.cpp's
// write_keys, its `enabled` line); one sent between two projects waits in
// the queue, since nothing drains it between two sessions, and reaches the
// next project's hook under that project's hold, which drops it.
//
// THIS STRUCT IS THE COMMANDS' ONE STATEMENT: the kinds, and what each kind's
// fields carry. The Java sender (UiCommands.java) has one typed method per
// kind and fills exactly these fields. THE KIND NUMBERS ARE SHARED WITH IT BY
// NUMBER (its KIND_* constants): ONE LIST, EDITED IN ONE ACT, an in-build
// identity nothing persists.
//
// EVERY MESSAGE FROM A PAGE CARRIES THAT PAGE'S SESSION and is dropped
// against a page that has since changed (ON SCREEN IS AS PUBLISHED under an
// asynchronous chrome: the view the user touched showed the snapshot that
// carried that id). The ids are the snapshot's (ui_snapshot.cpp's writers):
// a question's and the progress page's `session`, an overlay's `session` and
// its `listing`, an editor's `session`, the notices' `epoch`, the scrub's
// `session`. THE PICKER'S CONTENTS SHARE ONE SESSION (a value list and the
// settings page it returns to among them), so a row's tap and a row's
// slider name their `listing` and a button's act its word (OverlayAct's
// code, ui_snapshot.cpp's overlay_button_id). A KEY TAP carries none: the main
// page is no session, and its
// door reads the key's bits as last published instead, and the face it was
// tapped on, its glyph (GuiInputHandler::ui_key_tap); it carries what the
// chrome is doing, the hold or a step of a held key's run, in its flags. THE
// END OF A HELD KEY'S RUN carries none either: it judges no key and taps
// nothing (GuiTargetRender's THE HELD KEY'S RUN). NOR DOES A MENU'S OPEN, the
// main page's too: it judges no key and stops a live play alone
// (GuiInputHandler::ui_menu_open). THE ONE EXCEPTION to a
// page's session is the leave of the render player and of the score viewer:
// it is the opener's own key tap, an ordinary KeyTap with no session
// (architect 2026-12-07; PageShell.tapOpener owns it and its reason).

#include <cstdint>
#include <string>

struct GuiUiCommand {
    enum class Kind : int32_t {
        // A ROSTER KEY'S TAP. `a` the key's roster index (the ROSTER
        // section's), `b` the glyph index the key wore when it was tapped
        // (the KEYS section's `glyph`), judged against the glyph it wears
        // when the tap lands (GuiInputHandler::ui_key_tap's refusals),
        // `flags` kHeld when the tap is the long click of a key that admits
        // a hold (the hold, fired at the system's delay with the pointer
        // still down) or the tap of the menu's row that is a key's hold
        // (Paste State, MainPageSurface.java's THE TWO MENUS), kRun when the
        // tap is a step of a held key's run (the run's first step, the one its
        // long click sends at once, included; UiKeys.Repeat), neither for a
        // plain click. THE RUN BIT IS READ BY THE DOOR ALONE, ahead of the
        // tap's judgment: it tells the target render the run stands and marks
        // the act a run's step for the canvas's paced motions
        // (GuiCameraFlight::run_step); the tap itself is judged and run as
        // any.
        KeyTap = 0,
        // A QUESTION'S ANSWER. `session` the question's, `a` the answer's
        // key (the MODAL section's per-answer `key`).
        Answer = 1,
        // AN OVERLAY BUTTON'S ACT. `session` the overlay's, `a` the button's
        // act code (the OVERLAY section's per-button `act`: the act and the
        // word it was shown with, so a button whose word has since changed
        // matches nothing; ui_snapshot.cpp's overlay_button_id), `flags`
        // kHeld for the long click.
        OverlayAct = 2,
        // A LIST ROW'S TAP. `session` the listing's id (the OVERLAY
        // section's `listing`), `a` the row's index.
        RowTap = 3,
        // A CARD'S DISMISSAL. `session` the notices' epoch, `a` the card's
        // id.
        CardDismiss = 4,
        // THE PROGRESS PAGE'S CANCEL. `session` the page's.
        ProgressCancel = 5,
        // AN EDITOR'S COMMIT (the field's action key). `session` the
        // editor's, `text` the field's whole text, UTF-8.
        EditorCommit = 6,
        // AN EDITOR'S CANCEL. `session` the editor's.
        EditorCancel = 7,
        // A SCRUB'S GESTURE. `session` the scrub's (the SCRUB section's),
        // `flags` the phase (kScrub*), `a` the knob's position in the
        // section's own units on Move and End.
        Scrub = 8,
        // THE END OF A HELD KEY'S RUN, sent once for every run that stood,
        // at the run's one end (UiKeys.Repeat). `a` the key's roster index,
        // no session (the main page is none). It tells the target render
        // the run has ended and nothing else: no key is judged, nothing is
        // tapped, and it is no act, so it opens no camera act and asks no
        // seat (main.cpp's hook; GuiTargetRender's THE HELD KEY'S RUN).
        KeyRunEnd = 9,
        // A LIST ROW'S SLIDER (architect 2026-12-29; the settings page's
        // slider row, settings_editor.h's THE SLIDER KEYS). `session` the
        // listing's id (the OVERLAY section's `listing`, RowTap's own), `a`
        // the row's index, `b` the stop the handle stands on (an index into
        // the row's stops, the OVERLAY section's per-row `stop`), `flags`
        // the phase (kSlide*): Move at each change of the held handle's
        // stop, End at the end of its touch with the stop it is lifted on.
        // A MOVE WRITES NOTHING AND ITS VALUE IS IN FORCE FROM THE NEXT
        // TICK, which reads the newest alone (several Moves between two
        // ticks show, and seat the gain, as the last; nothing of the
        // project's sounds under the page); THE END COMMITS, and writes
        // only a changed value. A tap on the track at another stop is a
        // Move and an End, a tap on the stop the handle stands on the End
        // alone; a change with no touch is the End alone. NO BEGIN: the
        // handle's taking changes nothing — nothing pauses under it, as a
        // scrub's sound does — so it sends nothing.
        RowSlide = 10,
        // A MENU'S OPEN (architect 2026-12-30): one of the main page's two
        // menus' keys clicked, sent once at the click as its popup opens
        // (MainPageSurface.java's THE TWO MENUS). No session (the main page
        // is none, as KeyTap and KeyRunEnd) and no field: a menu's key is no
        // roster key, the door judges none and asks which menu of nobody. Its
        // press stops a live play as every key's does, and nothing else
        // (GuiInputHandler::ui_menu_open, the door and its refusals); being
        // no act, it opens no camera act and asks no seat (main.cpp's hook).
        // The popup's dismissal with no row taken sends nothing; a row's tap
        // is its roster key's KeyTap.
        MenuOpen = 11,
    };
    Kind        kind    = Kind::KeyTap;
    uint64_t    session = 0;
    int64_t     a       = 0;
    int64_t     b       = 0;
    uint32_t    flags   = 0;
    std::string text;

    // KeyTap's and OverlayAct's flag bit: the long click.
    static constexpr uint32_t kHeld   = 1u << 0;
    // KeyTap's flag bit: a step of a held key's run.
    static constexpr uint32_t kRun    = 1u << 1;
    // Scrub's `flags`: the knob taken, moved, dropped.
    static constexpr uint32_t kScrubBegin  = 0;
    static constexpr uint32_t kScrubMove   = 1;
    static constexpr uint32_t kScrubEnd    = 2;
    // RowSlide's `flags`: the handle moved while held, the handle lifted.
    static constexpr uint32_t kSlideMove   = 0;
    static constexpr uint32_t kSlideEnd    = 1;
};
inline constexpr int32_t kGuiUiCommandKindCount = 12;

class GuiPlatform;
// THE DELIVERY, on the loop thread, of one command taken off the ordered
// queue (android_bridge_glue.cpp's process_input, its one caller): the
// platform's hook (GuiPlatform::set_on_ui_command), or nothing where no
// project has one installed. Defined in platform_android.cpp.
void deliver_ui_command(GuiPlatform& gui, const GuiUiCommand& cmd);
