#include "ui_snapshot.h"

#include "app_state.h"
#include "gui_input.h"
#include "icons.h"
#include "platform.h"
#include "render.h"   // title_bar_run, the title's one spelling

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

// THE SPIKE'S SIX KEYS (ui_snapshot.h's index list): each its roster member
// and ITS CHORD, COPIED FROM ITS kToolbarChords ROW (input_pointer.cpp —
// whose table has internal linkage, so the rows are restated here, read
// 2026-11-29: TransportPlayStop bare Space, Undo Ctrl+Z, Redo Ctrl+Shift+Z,
// IconFollow bare f, IconZoomIn bare =, IconZoomOut bare -). None of the six
// admits the hold's shift and none carries alt, so the row's own chord is the
// whole of what the roster's lift dispatches for a tap
// (finish_chrome_press_release), Play's diagnostic line aside.
struct SpikeKey {
    RedesignButton id;
    GuiKey         key;
    bool           ctrl;
    bool           shift;
};
constexpr std::array<SpikeKey, kUiSpikeKeyCount> kSpikeKeys = {{
    {RedesignButton::TransportPlayStop, GuiKeys::Space, false, false},
    {RedesignButton::Undo,              GuiKeys::Z,     true,  false},
    {RedesignButton::Redo,              GuiKeys::Z,     true,  true},
    {RedesignButton::IconFollow,        GuiKeys::F,     false, false},
    {RedesignButton::IconZoomIn,        GuiKeys::Equal, false, false},
    {RedesignButton::IconZoomOut,       GuiKeys::Minus, false, false},
}};

// THE SYNTHESIZED KEYS' STABLE CODES (synthesize_key's `stable_code`: the
// caller's own per-key identity, never the keysym, which the core's repeat
// cancel compares): this base plus the index, clear of the on-screen
// keyboard's, which are its key indices (claim_onscreen_keyboard_press).
constexpr uint32_t kSpikeStableCodeBase = 0x10000;

// THE LAST PUBLISHED COPY OF EACH SECTION, and whether one was published:
// the process's (one activity per process, one loop thread), so a project's
// reopen compares against what the chrome still shows.
struct Published {
    bool                   valid = false;
    std::vector<std::byte> bytes;
};
Published g_keys;
Published g_title;
Published g_notice;

// WHAT THE CHROME WAS LAST TOLD OF EACH KEY: present and enabled, from the
// KEYS section last published — the tap's as-published gate
// (ui_snapshot_key_tap). False before the first publish.
std::array<bool, kUiSpikeKeyCount> g_published_acts{};

// THE ENCODERS, little-endian whatever the host (the tablet is): a byte, a
// 32-bit and a 64-bit unsigned integer, and a string as its UTF-8 bytes
// after their count in a u32.
void put_u8(std::vector<std::byte>& out, uint8_t v) {
    out.push_back(static_cast<std::byte>(v));
}
void put_u32(std::vector<std::byte>& out, uint32_t v) {
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFFu));
}
void put_u64(std::vector<std::byte>& out, uint64_t v) {
    for (int i = 0; i < 8; ++i)
        out.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFFu));
}
void put_str(std::vector<std::byte>& out, std::string_view s) {
    put_u32(out, static_cast<uint32_t>(s.size()));
    const auto* p = reinterpret_cast<const std::byte*>(s.data());
    out.insert(out.end(), p, p + s.size());
}

// SECTION 1, KEYS. THE LAYOUT:
//   u32 count                       the spike's six (kUiSpikeKeyCount)
//   then per key, in index order (ui_snapshot.h):
//     u8  present   1 when the key stands on the old page now (its painted
//                   box not empty: hidden in the history view, yielded under
//                   a page or the on-screen keyboard, it is 0)
//     u8  enabled   1 when its press acts (the roster's act bit)
//     u8  lit       1 when the key is lit (FOLLOW's lamp)
//     str icon      the drawing the key wears now, by its file's name
//                   (icons.h's kIconNames: "MediaPlaybackStart" /
//                   "MediaPlaybackStop" for Play / Stop, "EditUndo", ...): a
//                   stateful key's drawing follows the act its next press
//                   runs.
// A KEY TAKES A TAP ONLY WHERE present AND enabled ARE BOTH 1 (the gate at
// ui_snapshot_key_tap). THE SOURCE IS THE ROSTER'S AS-PAINTED STASH
// (AppState::redesign_buttons, publish_button_face, paint_handler.cpp): the
// faces the old page last painted, the very bits its own presses read
// (strictly as-painted, architect 2026-09-24), so the chrome and the painted
// row agree and both trail a state edge by the one frame that repaints it.
void write_keys(std::vector<std::byte>& out, const AppState& app,
                std::array<bool, kUiSpikeKeyCount>& acts) {
    put_u32(out, kUiSpikeKeyCount);
    for (int i = 0; i < kUiSpikeKeyCount; ++i) {
        const AppState::RedesignButtonFace& f =
            app.redesign_buttons[static_cast<size_t>(
                redesign_button_index(kSpikeKeys[static_cast<size_t>(i)].id))];
        const bool present = f.rect.w > 0 && f.rect.h > 0;
        put_u8(out, present ? 1 : 0);
        put_u8(out, f.enabled ? 1 : 0);
        put_u8(out, f.selected ? 1 : 0);
        put_str(out, icons::kIconNames[static_cast<int>(f.icon)]);
        acts[static_cast<size_t>(i)] = present && f.enabled;
    }
}

// SECTION 2, TITLE. THE LAYOUT:
//   str title     the old title bar's run (title_bar_run, render.h, the
//                 spelling's one owner): "<piece> - Warptempo", or
//                 "Warptempo" alone with no piece open.
void write_title(std::vector<std::byte>& out, const AppState& app) {
    put_str(out, title_bar_run(app.project_name));
}

// SECTION 3, NOTICE. THE LAYOUT:
//   u64 id        the newest standing card's id (AppState::Notifications::
//                 cards, newest first), 0 when no card stands (ids start at
//                 1)
//   u8  standing  1 for a standing card (NotificationClass::Critical: the
//                 struck card, the GitHub card, ...), 0 for a timed one
//   str text      its words, empty when no card stands
// A CARD RE-WORDED IN PLACE (the struck card's count) republishes under its
// id; a dismissal that leaves an older card newest publishes that card's id,
// lower than one already sent. Ids restart at 1 with each project's open.
void write_notice(std::vector<std::byte>& out, const AppState& app) {
    const auto& cards = app.notifications.cards;
    if (cards.empty()) {
        put_u64(out, 0);
        put_u8(out, 0);
        put_str(out, std::string_view{});
        return;
    }
    const AppState::Notification& card = cards.front();
    put_u64(out, card.id);
    put_u8(out, card.cls == AppState::NotificationClass::Critical ? 1 : 0);
    put_str(out, card.text);
}

// One section's publish: sent only where the bytes differ from the last
// published copy (or none was published), then kept as that copy.
bool publish_if_changed(GuiPlatform& gui, int32_t section, Published& last,
                        std::vector<std::byte>&& bytes) {
    if (last.valid && last.bytes == bytes) return false;
    gui.publish_ui(section, std::span<const std::byte>(bytes));
    last.bytes = std::move(bytes);
    last.valid = true;
    return true;
}

} // namespace

void ui_snapshot_publish(GuiPlatform& gui, const AppState& app) {
    {
        std::vector<std::byte> bytes;
        std::array<bool, kUiSpikeKeyCount> acts{};
        write_keys(bytes, app, acts);
        if (publish_if_changed(gui, kUiSectionKeys, g_keys, std::move(bytes)))
            g_published_acts = acts;
    }
    {
        std::vector<std::byte> bytes;
        write_title(bytes, app);
        publish_if_changed(gui, kUiSectionTitle, g_title, std::move(bytes));
    }
    {
        std::vector<std::byte> bytes;
        write_notice(bytes, app);
        publish_if_changed(gui, kUiSectionNotice, g_notice, std::move(bytes));
    }
}

// THE TAP, AS THE ROSTER'S LIFT WOULD DISPATCH IT, through the platform's
// public key door (GuiPlatform::synthesize_key: the core's key_event, the
// open's-hold drop in main.cpp's key hook, then GuiInputHandler::on_key,
// whose gates — a question, the progress page, an overlay's router, the
// editor veil — each act's own body answers): the press with the row's own
// modifiers, then at once the release on the same stable code, which ends a
// repeat the press armed (Undo and Redo are repeat-eligible; the spike's tap
// is one act). TWO REFUSALS AT THE DOOR, each a dropped tap:
//   * AS PUBLISHED: a key the chrome was last told is absent or disabled
//     takes nothing (the lift's own "a face painted grey is a consumed
//     nothing", finish_chrome_press_release, read off what the chrome
//     shows); a face shown live whose act has since become refused
//     dispatches and its act answers for itself, the roster's rule;
//   * A CONTACT ON THE CANVAS: no key arrives while a touch is down — the
//     touch window has one owner (main.cpp's key hook, on_key) — which
//     the chrome's layout keeps by sending every further pointer of a
//     gesture to the canvas (motion-event splitting off on its root), and
//     this keeps at the door.
// The core ORs its tracked modifiers in (the pen's barrel, its Ctrl): a tap
// made with the barrel held is then a chord no key binds, silent.
void ui_snapshot_key_tap(GuiPlatform& gui, int index) {
    if (index < 0 || index >= kUiSpikeKeyCount) return;
    if (!g_published_acts[static_cast<size_t>(index)]) return;
    if (gui.touch_contact_active()) return;
    const SpikeKey& k = kSpikeKeys[static_cast<size_t>(index)];
    const uint32_t code = kSpikeStableCodeBase + static_cast<uint32_t>(index);
    gui.synthesize_key(k.key, code, /*pressed=*/true, /*codepoint=*/0,
                       GuiCarriedMods{k.ctrl, k.shift});
    gui.synthesize_key(k.key, code, /*pressed=*/false, /*codepoint=*/0,
                       GuiCarriedMods{});
}
