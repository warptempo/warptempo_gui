#pragma once
// THE SNAPSHOT (architect 2026-11-29, the port to real Material 3
// components): the C++ state the Material chrome shows, carried up to
// MainActivity.publish(int section, byte[] data) (GuiPlatform::publish_ui;
// the JNI contract's one statement is at the head of
// android_bridge_glue.cpp), where the hub (UiHub.java) decodes each section
// into a model and hands it to the surfaces that show it. The way back down
// is the commands' (ui_command.h; GuiInputHandler::on_ui_command).
//
// TEN SECTIONS, each a little-endian byte block (ints, length-prefixed
// UTF-8 bytes; bytes, never a jstring, the rule recorded at
// MainActivity.clipboardGet), each PUBLISHED ALONE AND ONLY WHEN ITS BYTES
// DIFFER from the last published copy, a tick's changed sections closed by
// the burst's end (kUiBurstEnd). EACH LAYOUT IS STATED ONCE, AT ITS
// WRITER in ui_snapshot.cpp (write_roster, write_keys, write_bar,
// write_overlay, write_modal, write_editor, write_notices, write_scrub,
// write_timestamp, write_score_page),
// which is the Java decoder's contract (UiModels.java reads them field for
// field). A surface that needs one more field of its section adds it at the
// end of that writer and of its decoder, in one act.
//
// WHAT EACH SECTION IS:
//   ROSTER   every RedesignButton by index and NAME, so the chrome binds a
//            key by name and mirrors no table;
//   KEYS     every roster key's face (present, enabled, lit, drawing, glyph,
//            hold), its hover name's words, Save's dirty dot and its seat in
//            the view that stands;
//   BAR      the piece's name (the top row's title after Open), the page
//            (main or the history view) and whether the target's preview
//            updates (the indicator beside the timestamp; both
//            apk/res/layout/main.xml's head);
//   OVERLAY  the standing overlay: its rows, its highlight and its buttons;
//   MODAL    the question or the progress page that stands;
//   EDITOR   the editor that stands: its text, selection, label and refusal;
//   NOTICES  every card, newest first;
//   SCRUB    the standing overlay's scrub: position, length, playing. It is
//            a section of its own because its position moves on every tick
//            of a play, and the overlay's rows must not be republished with
//            it;
//   TIMESTAMP the main page's timestamp, the bottom left's words: a section
//            of its own for the scrub's reason, its words moving with every
//            tick of a play;
//   SCORE PAGE the score viewer's page to show and the pages to hold ready,
//            by their files (the score page, ScoreSurface.java): a section of
//            its own because it moves at a page change alone, and the
//            overlay's buttons must not be republished with it.
// NO STANDING LINE IS PUBLISHED (architect 2026-11-29: "Selection count,
// gone. The process line, gone. The history walk, none of that stuff is
// really that important."). The update's indicator in the BAR section is
// no line: a stock loading indicator with no words on screen, its words its
// content description (MainPageSurface's THE UPDATE'S INDICATOR); nor is
// the piece's name, the top row's title, which names the piece open and
// changes only at an open.

#include "app_state.h"

#include <cstdint>
#include <string>

class GuiHistoryPrefetch;
class GuiPlatform;
class GuiPlayback;
struct GuiInputHandler;
struct GuiTargetRender;

// The section numbers (publish's `section`); the Java decoder's SECTION_*
// constants are this list, edited in one act.
inline constexpr int32_t kUiSectionRoster  = 0;
inline constexpr int32_t kUiSectionKeys    = 1;
inline constexpr int32_t kUiSectionBar     = 2;
inline constexpr int32_t kUiSectionOverlay = 3;
inline constexpr int32_t kUiSectionModal   = 4;
inline constexpr int32_t kUiSectionEditor  = 5;
inline constexpr int32_t kUiSectionNotices = 6;
inline constexpr int32_t kUiSectionScrub   = 7;
inline constexpr int32_t kUiSectionTimestamp = 8;
inline constexpr int32_t kUiSectionScorePage = 9;
inline constexpr int32_t kUiSectionCount   = 10;
// THE BURST'S END (architect 2026-11-30: a burst is one pass): no section,
// publish's `section` -1 with no bytes, sent once after the tick's last
// changed section and never on a tick that changed none. The hub posts its
// apply at this alone (UiHub.publish), so a tick's sections reach the
// surfaces in one pass. The Java hub's BURST_END is this number.
inline constexpr int32_t kUiBurstEnd       = -1;

// A PROJECT'S OPEN (main.cpp, once per project set, before its first tick):
// mints the notices' epoch, since a project's cards number from 1 again
// (AppState::Notifications is the project's), so a card is named by its
// epoch and its id together. The id source is the one session counter
// (text_editor::next_session_id), unique for the process's life.
void ui_snapshot_begin_project();
// The epoch the NOTICES section carries now (CardDismiss's session).
uint64_t ui_snapshot_notices_epoch();

// THE PUBLISH, from the tick (main.cpp), and once more in a set's first tick
// just before the open's held frame (the empty state, so the old project's
// chrome leaves at the switch): each section built from the live state and
// sent only where its bytes changed, the two moving sections at most once a
// frame beat (THE MOVING SECTIONS at the definition), then the burst's end
// (kUiBurstEnd) where any section went. `playback` and `target_render` are
// the keys' enabled predicate's (redesign_button_enabled), `target_render`
// also the BAR section's update bit (write_bar); `history` is the
// history walk's prefetch store, which Save's dirty dot reads in the history
// view (write_keys); `input` carries a scrub drag's knob (write_scrub); `gui`'s
// presentation_held() greys every key under the open's hold (write_keys's
// `enabled` line). Loop thread only.
void ui_snapshot_publish(GuiPlatform& gui, const AppState& app,
                         const GuiAudio& audio, const GuiPlayback& playback,
                         const GuiTargetRender& target_render,
                         const GuiHistoryPrefetch& history,
                         const GuiInputHandler& input);

// WAS THE ROSTER KEY AT `index` LAST PUBLISHED PRESENT AND ENABLED? The
// key tap's as-published gate (GuiInputHandler::ui_key_tap; the rule at
// ui_snapshot.cpp's record of what the chrome was last told). False before
// the first KEYS publish and outside the roster.
bool ui_snapshot_key_published_live(int index);

// WAS THE ROSTER KEY AT `index` LAST PUBLISHED LIT (the KEYS section's
// `lit`)? The same gate's second read: a pair member shown lit takes no tap
// (GuiInputHandler::ui_key_tap). False before the first KEYS publish and
// outside the roster.
bool ui_snapshot_key_published_lit(int index);

// AN OVERLAY BUTTON'S ACT CODE, the OVERLAY section's per-button `act` and
// the OverlayAct command's `a`: a button of the standing overlay's live plan
// (overlay_buttons.h) named by its act and the word it wears now, never by
// its place in the row, so a command names the same act whatever the row
// holds when it lands, and names nothing once the button's word has changed
// (GuiInputHandler::on_ui_command's OverlayAct door finds the button that
// carries the code). 0 for a button that carries no overlay's act. The
// codes' table is at the definition.
uint32_t ui_overlay_button_act(const AppState& app,
                               const AppState::ModalDialogButton& button);
