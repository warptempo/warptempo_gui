#include "ui_snapshot.h"

#include "app_state.h"
#include "audio.h"
#include "folder_overlay.h"
#include "gui_input.h"
#include "history_diff.h"       // compute_commit_delta, Save's dot in the history view
#include "history_prefetch.h"
#include "icons.h"
#include "input_handler.h"      // ui_scrub_carried, a scrub drag's knob
#include "overlay_buttons.h"    // the OVERLAY section's buttons
#include "phaseresetmarkers.h"
#include "platform.h"
#include "playback.h"
#include "score_viewer.h"
#include "settings_editor.h"    // settings_key_name, the settings rows' names
#include "target_render.h"
#include "text_editor.h"
#include "time_format.h"        // format_timestamp, the timestamp's spelling
#include "warpmarkers.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

// THE LAST PUBLISHED COPY OF EACH SECTION, and whether one was published:
// the process's (one activity per process, one loop thread), so a project's
// reopen compares against what the chrome still shows.
struct Published {
    bool                   valid = false;
    std::vector<std::byte> bytes;
    int64_t                sent_ns = 0;   // when it crossed (moving sections)
};
std::array<Published, kUiSectionCount> g_published;

// WHAT THE CHROME WAS LAST TOLD OF EACH ROSTER KEY: present and enabled, from
// the KEYS section last published. False before the first publish. THE KEYS
// ARE ON SCREEN AS PUBLISHED (architect 2026-11-29, the port to real Material
// 3 components): the chrome draws its keys from the KEYS section alone, so
// the picture a tap was made on is at newest the section last sent (the hub
// posts its apply to the UI thread, so the glass may still show an earlier
// one), and the tap's gate (ui_snapshot_key_published_live,
// GuiInputHandler::ui_key_tap) reads these bits, never the live predicates:
// a key last published dead takes nothing, and a key last published live
// dispatches, its act answering for itself. BESIDE IT, each key's `lit` as
// last published (ui_snapshot_key_published_lit): a pair member shown lit is
// inert as shown (architect 2026-12-01; the pairs' one statement at
// redesign_button_enabled's view-pair arm). The KEYS bytes hold both bits,
// but reading them back would restate the section's layout outside its
// writer, so the writer hands them out as it writes them.
std::array<bool, kRedesignButtonCount> g_published_live{};
std::array<bool, kRedesignButtonCount> g_published_lit{};

// THE NOTICES' EPOCH (ui_snapshot_begin_project); 0 before the first
// project.
uint64_t g_notices_epoch = 0;

// THE ENCODERS, little-endian whatever the host (the tablet is): a byte, a
// 32-bit and a 64-bit unsigned integer, a signed 32-bit and 64-bit integer
// as their two's complement, a double as its IEEE 754 bits in a u64, and a
// string as its UTF-8 bytes after their count in a u32.
void put_u8(std::vector<std::byte>& out, uint8_t v) {
    out.push_back(static_cast<std::byte>(v));
}
void put_bool(std::vector<std::byte>& out, bool v) { put_u8(out, v ? 1 : 0); }
void put_u32(std::vector<std::byte>& out, uint32_t v) {
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFFu));
}
void put_u64(std::vector<std::byte>& out, uint64_t v) {
    for (int i = 0; i < 8; ++i)
        out.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFFu));
}
void put_i32(std::vector<std::byte>& out, int32_t v) {
    put_u32(out, static_cast<uint32_t>(v));
}
void put_i64(std::vector<std::byte>& out, int64_t v) {
    put_u64(out, static_cast<uint64_t>(v));
}
void put_f64(std::vector<std::byte>& out, double v) {
    uint64_t bits = 0;
    static_assert(sizeof(bits) == sizeof(v));
    std::memcpy(&bits, &v, sizeof(bits));
    put_u64(out, bits);
}
void put_str(std::vector<std::byte>& out, std::string_view s) {
    put_u32(out, static_cast<uint32_t>(s.size()));
    const auto* p = reinterpret_cast<const std::byte*>(s.data());
    out.insert(out.end(), p, p + s.size());
}
void put_cstr(std::vector<std::byte>& out, const char* s) {
    put_str(out, s != nullptr ? std::string_view(s) : std::string_view{});
}

// A ROSTER KEY'S NAME, the enumerator's own spelling: what the chrome finds
// the key by (the ROSTER section), a button being bound to it by that name
// and a menu's row naming its key's tap by it (MainPageSurface.java's THE TWO
// MENUS, architect 2026-12-29). Exhaustive with no default, so a key added to
// the roster fails to build here until it is named.
const char* roster_key_name(RedesignButton b) {
    switch (b) {
#define WT_ROSTER_NAME(name) \
        case RedesignButton::name: return #name;
        WT_ROSTER_NAME(OpenProject) WT_ROSTER_NAME(Save)
        WT_ROSTER_NAME(Undo) WT_ROSTER_NAME(Redo) WT_ROSTER_NAME(Render)
        WT_ROSTER_NAME(IconWaveformMagnification)
        WT_ROSTER_NAME(IconRestrict)
        WT_ROSTER_NAME(IconTrimArm) WT_ROSTER_NAME(IconTrimPresets)
        WT_ROSTER_NAME(IconBpm) WT_ROSTER_NAME(IconIter)
        WT_ROSTER_NAME(IconFlatten) WT_ROSTER_NAME(IconListen)
        WT_ROSTER_NAME(IconReadOnly) WT_ROSTER_NAME(IconScore)
        WT_ROSTER_NAME(IconSettings) WT_ROSTER_NAME(IconRelease)
        WT_ROSTER_NAME(IconHistory)
        WT_ROSTER_NAME(SessionHistory) WT_ROSTER_NAME(HistoryCumulative)
        WT_ROSTER_NAME(HistoryRevert) WT_ROSTER_NAME(HistoryOlder)
        WT_ROSTER_NAME(HistoryNewer) WT_ROSTER_NAME(IconLoadInPlace)
        WT_ROSTER_NAME(ViewSource) WT_ROSTER_NAME(ViewTarget)
        WT_ROSTER_NAME(ViewWarp) WT_ROSTER_NAME(ViewPhase)
        WT_ROSTER_NAME(ViewTabA) WT_ROSTER_NAME(ViewTabB)
        WT_ROSTER_NAME(TransportPlayStop)
        WT_ROSTER_NAME(TransportSkipBack)
        WT_ROSTER_NAME(TransportSkipForward)
        WT_ROSTER_NAME(IconMarkerDrop) WT_ROSTER_NAME(IconMarkerDelete)
        WT_ROSTER_NAME(IconMarkerDisable) WT_ROSTER_NAME(IconMarkerInherit)
        WT_ROSTER_NAME(IconJumpToDefiningMarker)
        WT_ROSTER_NAME(IconOpenTextEditor)
        WT_ROSTER_NAME(IconAddToSelection) WT_ROSTER_NAME(IconValueDrag)
        WT_ROSTER_NAME(IconCopyPhaseResets)
        WT_ROSTER_NAME(IconPastePhaseResets)
        WT_ROSTER_NAME(TransportWalkPrevious) WT_ROSTER_NAME(TransportWalk)
        WT_ROSTER_NAME(IconZoomOriginal)
        WT_ROSTER_NAME(TransportDown) WT_ROSTER_NAME(TransportUp)
        WT_ROSTER_NAME(TransportLeft) WT_ROSTER_NAME(TransportRight)
#undef WT_ROSTER_NAME
    }
    return "";
}

// SECTION 0, ROSTER. THE LAYOUT:
//   u32 count              the roster's size (kRedesignButtonCount)
//   then per key, in roster order (its place is its INDEX, the KEYS
//   section's order and the KeyTap command's key):
//     str name             the enumerator's spelling (roster_key_name):
//                          "Save", "IconRestrict", "TransportPlayStop"
// The chrome binds its views by name, so it restates no table.
void write_roster(std::vector<std::byte>& out) {
    put_u32(out, static_cast<uint32_t>(kRedesignButtonCount));
    for (int i = 0; i < kRedesignButtonCount; ++i)
        put_cstr(out, roster_key_name(static_cast<RedesignButton>(i)));
}

// THE WORKING MARKERS DIFFER FROM THE LAST COMMIT (architect 2026-11-29:
// "it's against the last commit ... The dot should not carry the count"; his
// sanity check "that what I'm working on now, I haven't accidentally messed
// something up"): the answer SAVE'S DOT wears in the history view (write_keys's
// `badge` line, the one dot's composer). True while the working markers
// differ from the last commit — the history view's own answer at its newest
// index, where both readings are the newest checkpoint against the live state
// (history_diff.h's THE TWO COMPARE MODES): the newest member of the walk's
// prefetch store (the newest commit of the local branch that carries this
// piece's sidecars and passes the load gate, GuiHistoryPrefetch, kicked at
// every project open, after every checkpoint that may have committed and
// after every pull) against the live stores spelled by the save's own
// writers, typed by the walk's one diff (compute_commit_delta): true where any
// of its six marker lists, added, removed or changed, warp or phase reset, is
// not empty — the count the walk line prints, never shown. THE SCALE AND EVERY
// OTHER SETTINGS KEY ARE NO PART OF IT (the markers alone, as save_badge_shown
// on the main page). FALSE where the store holds no member for this piece:
// before its first member arrives, a walk that could not be read, a piece
// never committed — there is no last commit to differ from. THE ANSWER IS
// KEPT until one of its inputs moves (the store's run, either marker store's
// generation), so a tick at rest formats nothing; the byte compare first, the
// typed diff only where the bytes differ. IT IS ASKED AT EVERY TICK, IN EITHER
// VIEW (write_keys), though only the history view shows it, so its memo
// stands exactly as it would with the view always shown: the prefetch store
// and both marker stores are a project's own and their generations start
// again at every open (run_project, main.cpp), and an answer kept at one
// visit and compared only at a later one could meet a reopened piece's
// repeated generations with another piece state's answer. AND NOTHING IS
// RECOMPUTED INSIDE A POINTER
// GESTURE where an answer for this piece is kept (g_gesture_live): a value
// drag or a marker drag moves a store's generation on every event, so the
// answer last kept for this piece stands until the gesture ends and settles
// at the first tick after it; with none kept for this piece (a first member
// newly arrived, a piece just opened) the answer is computed even then.
struct UncommittedMarkersSeen {
    bool               valid            = false;
    unsigned long long store_generation = 0;
    std::string        sha;
    std::string        source;
    long long          warp_generation  = 0;
    long long          phase_generation = 0;
    bool               shown            = false;
};
UncommittedMarkersSeen g_uncommitted_markers;

// A POINTER GESTURE IS LIVE this tick (ui_snapshot_publish writes it at the
// burst's head): any pointer act armed (any_pointer_gesture_active) or a
// contact on the canvas (GuiPlatform::touch_contact_active).
bool g_gesture_live = false;

bool markers_differ_from_last_commit(const AppState& app,
                                     const GuiHistoryPrefetch& history) {
    if (history.subject_source_path() != app.source_audio_path ||
        history.members().empty())
        return false;
    const GuiHistoryCommitSidecars& last = history.members().front();
    UncommittedMarkersSeen& seen = g_uncommitted_markers;
    if (g_gesture_live && seen.valid && seen.source == app.source_audio_path)
        return seen.shown;
    if (seen.valid && seen.store_generation == history.generation() &&
        seen.sha == last.sha && seen.source == app.source_audio_path &&
        seen.warp_generation == app.warpmarkers.generation() &&
        seen.phase_generation == app.phaseresetmarkers.generation())
        return seen.shown;
    const std::string warp =
        format_warpmarkers_text(app.warpmarkers.markers());
    const std::string phase =
        format_phaseresetmarkers_text(app.phaseresetmarkers.markers());
    bool shown = false;
    if (warp != last.warpmarkers.text ||
        phase != last.phaseresetmarkers.text) {
        const GuiHistoryCommitDelta d = compute_commit_delta(
            last.sha, last.warpmarkers.text, last.phaseresetmarkers.text,
            last.settings.text, warp, phase, last.settings.text);
        shown = !d.warp_added.empty() || !d.warp_removed.empty() ||
                !d.warp_changed.empty() || !d.phase_reset_added.empty() ||
                !d.phase_reset_removed.empty() ||
                !d.phase_reset_changed.empty();
    }
    seen = UncommittedMarkersSeen{true, history.generation(), last.sha,
                                  app.source_audio_path,
                                  app.warpmarkers.generation(),
                                  app.phaseresetmarkers.generation(), shown};
    return shown;
}

// SECTION 1, KEYS. THE LAYOUT:
//   u32 count              the roster's size
//   then per key, in roster order:
//     u8  present          1 when the key is on the page now: seated in the
//                          view that stands (roster_key_seated, app_state.h,
//                          the same answer as `seated` below; every surface
//                          over the page leaves the rows standing under it,
//                          their keys dead by the roster's own grey)
//     u8  enabled          1 when its press acts (redesign_button_enabled);
//                          0 ON EVERY KEY UNDER THE OPEN'S HOLD (2026-11-30;
//                          `open_held`, GuiPlatform::presentation_held: the
//                          hold and its owed release's frame alike), whatever
//                          the predicate says, because the command hook drops
//                          every command the hold sees (main.cpp's install of
//                          set_on_ui_command): a key the door will drop is a
//                          no-op, and EVERY BUTTON IS TRUTHFUL. Every other
//                          field stands as the live state says, so the rows
//                          keep their places, greyed, and light at the first
//                          tick after the hold ends
//     u8  lit              1 when the key is lit (redesign_button_selected: a
//                          lamp, a view pair's standing member, an overlay's
//                          opener)
//     u8  glyph            the glyph index the key wears (redesign_button_
//                          glyph: 0 its own, 1 its second face, 2 and 3
//                          Save's Pull and Check): what a KeyTap carries
//                          back as the glyph it was tapped on and is judged
//                          against (a tap on a face the key no longer wears
//                          is dropped, GuiInputHandler::ui_key_tap)
//     u8  admits_hold      1 when the key's hold acts now
//                          (redesign_button_hold_published: the structural
//                          admission, redesign_button_shift_admits, less
//                          where its hold does nothing now, every opener
//                          under its own page among them): its long click
//                          is sent with the
//                          command's held bit; at 0 the long press is the
//                          framework's, the key's tooltip. PASTE's, a key of
//                          a menu, is sent by the menu's Paste State row
//                          (MainPageSurface's THE TWO MENUS)
//     u8  repeats          1 when the key repeats while held
//                          (redesign_button_repeats, app_state.h: the four
//                          arrows; architect 2026-12-11): at 1, admits_hold
//                          being 0, its long click starts a run of plain taps
//                          at the system's key-repeat rate (UiKeys.Repeat), each
//                          step a KeyTap with `held` 0 and the run bit, the
//                          run's end a KeyRunEnd (the preview's render
//                          waiting for it: GuiTargetRender's THE HELD KEY'S
//                          RUN)
//     str icon             the drawing the key wears now, by its name
//                          (icons.h's kIconNames: "MediaPlaybackStart" /
//                          "MediaPlaybackStop" for Play / Stop, "EditUndo";
//                          redesign_button_icon's stateful overload): a
//                          stateful key's drawing follows the act its next
//                          press runs
//     str tooltip          the key's name as its hover name words it now
//                          (redesign_button_tooltip's stateful overload: the
//                          forks, and the leave word on a lit opener)
//     str tooltip_hold     the hover name's second line, what the hold does;
//                          empty where the key has no hold or its hold would
//                          do nothing different now
//     u8  badge            1 while the key wears THE ONE DIRTY DOT, which
//                          only Save wears (architect 2026-12-02: "the dot
//                          really needs to be on save. And so it takes the
//                          meaning of unsaved changes, which translates to
//                          uncommitted changes for the history view"; the
//                          History key, a view toggle, wears none, since a
//                          dot "implies clicking on that item, which would
//                          perform an action"). ON THE MAIN PAGE, while the
//                          markers differ from the last save
//                          (save_badge_shown, save_ops.cpp); IN THE HISTORY
//                          VIEW, whatever face the GitHub status gives the
//                          key, while they differ from the last commit
//                          (markers_differ_from_last_commit above). BOTH
//                          PREDICATES ARE ASKED AT EVERY TICK, the standing
//                          view's answer published (the second one's head
//                          says why its memo needs every tick). 0 on every
//                          other key
//     u8  seated           1 when the key stands on its row, or in its menu,
//                          in the view that
//                          stands, the main page or the history view
//                          (roster_key_seated, app_state.h: the history
//                          view's stand-ins and the keys whose seats they
//                          take); a key not seated is no part of that view's
//                          rows. THE SEAT'S BIT, AS `present` ABOVE IS: the
//                          two fields carry one answer, the chrome reading
//                          `present` for the tap (UiModels.Key.live) and
//                          this for the key's place on its row
//                          (MainPageSurface.onKeys)
// A KEY TAKES A TAP ONLY WHERE present AND enabled ARE BOTH 1 (the gate at
// GuiInputHandler::ui_key_tap, read off `live` below as last published), and
// a pair member only where it is not lit (`lit` below, the same gate).
// EVERY FIELD IS THE LIVE STATE'S (but `enabled` under the open's hold, its
// line above), the roster's own predicates asked on the
// tick that builds the section (architect 2026-11-29: the chrome is the
// keys' one picture, and nothing is painted for them here). THE HOVER NAME'S
// WORDS ARE PUBLISHED FOR EVERY KEY: the chrome shows them as the system's
// hover name on a key bound to a button, and a menu's row shows the chrome's
// own string in their place (MainPageSurface.java's THE TWO MENUS, architect
// 2026-12-29).
void write_keys(std::vector<std::byte>& out, const AppState& app,
                const GuiAudio& audio, const GuiPlayback& playback,
                const GuiTargetRender& target_render,
                const GuiHistoryPrefetch& history, bool open_held,
                std::array<bool, kRedesignButtonCount>& live,
                std::array<bool, kRedesignButtonCount>& lit) {
    put_u32(out, static_cast<uint32_t>(kRedesignButtonCount));
    const int64_t total_frames = audio.total_frames();
    for (int i = 0; i < kRedesignButtonCount; ++i) {
        const RedesignButton id = static_cast<RedesignButton>(i);
        const bool present = roster_key_seated(id, app.history_mode.active);
        const bool enabled = !open_held && redesign_button_enabled(
            app, audio, total_frames, playback, target_render, id);
        const RedesignTooltipText tip =
            redesign_button_tooltip(app, audio, total_frames, id);
        put_bool(out, present);
        put_bool(out, enabled);
        const bool selected = redesign_button_selected(app, total_frames, id);
        put_bool(out, selected);
        put_u8(out, static_cast<uint8_t>(redesign_button_glyph(app, id)));
        put_bool(out, redesign_button_hold_published(app, id));
        put_bool(out, redesign_button_repeats(id));
        put_cstr(out, icons::kIconNames[static_cast<int>(
                          redesign_button_icon(app, id))]);
        put_cstr(out, tip.line1);
        put_cstr(out, tip.line2);
        bool badge = false;
        if (id == RedesignButton::Save) {
            const bool unsaved = save_badge_shown(app);
            const bool uncommitted =
                markers_differ_from_last_commit(app, history);
            badge = app.history_mode.active ? uncommitted : unsaved;
        }
        put_bool(out, badge);
        put_bool(out, roster_key_seated(id, app.history_mode.active));
        live[static_cast<size_t>(i)] = present && enabled;
        lit[static_cast<size_t>(i)]  = selected;
    }
}

// SECTION 2, BAR. THE LAYOUT (no name of the piece: the top row holds none,
// architect 2026-12-29):
//   u8  page    0 the main page, 1 the history view
//   u8  updating  1 WHILE THE TARGET'S PREVIEW UPDATES IN TARGET VIEW
//                 (architect 2026-12-04: the target's update shows an
//                 indicator): GuiTargetRender::is_updating, a preview render
//                 running or parked behind a busy worker, a reuse never
//                 setting it, asked only while target view stands (source
//                 view has no preview to wait on, and a cancelled render's
//                 completion still owed after a switch to Source is no
//                 update of what is shown). The chrome's indicator beside
//                 the timestamp follows it (MainPageSurface's THE UPDATE'S
//                 INDICATOR); a superseded update keeps the bit up through
//                 the hand-over (`pending_` stands until the next dispatch
//                 sets `in_flight_`), so the section crosses at the update's
//                 two edges alone. It is an indicator, no words: NO STANDING
//                 LINE (ui_snapshot.h's head).
void write_bar(std::vector<std::byte>& out, const AppState& app,
               const GuiTargetRender& target_render) {
    put_u8(out, app.history_mode.active ? 1 : 0);
    put_bool(out, app.active_audio_view == 'T' && target_render.is_updating());
}

// THE OVERLAY THAT STANDS, by its owner code (the OVERLAY section's `owner`)
// and its modal session: the render player, one of the picker's six
// contents (AppState::FolderOverlay::Owner), or the score viewer. No two
// stand together; standing_overlay asks them in that order.
constexpr uint8_t kOverlayNone          = 0;
constexpr uint8_t kOverlayPlayer        = 1;
constexpr uint8_t kOverlayProjectPicker = 2;
constexpr uint8_t kOverlaySettingsPage  = 3;
constexpr uint8_t kOverlayValueList     = 4;
constexpr uint8_t kOverlayTrimPresets   = 5;
constexpr uint8_t kOverlayBpmForm       = 6;
constexpr uint8_t kOverlayScore         = 7;
constexpr uint8_t kOverlayAddScore      = 8;
struct StandingOverlay {
    uint8_t  owner   = kOverlayNone;
    uint64_t session = 0;
};
StandingOverlay standing_overlay(const AppState& app) {
    using Owner = AppState::FolderOverlay::Owner;
    if (app.render_player.active)
        return {kOverlayPlayer, app.render_player.session};
    if (app.picker.active) {
        switch (app.folder_overlay.owner) {
            case Owner::ProjectPicker:
                return {kOverlayProjectPicker, app.picker.session};
            case Owner::SettingsPage:
                return {kOverlaySettingsPage, app.picker.session};
            case Owner::ValueList:
                return {kOverlayValueList, app.picker.session};
            case Owner::TrimPresets:
                return {kOverlayTrimPresets, app.picker.session};
            case Owner::BpmForm:
                return {kOverlayBpmForm, app.picker.session};
            case Owner::AddScore:
                return {kOverlayAddScore, app.picker.session};
            case Owner::None:
            case Owner::Player:
                break;
        }
        return {};
    }
    if (app.score_viewer.active)
        return {kOverlayScore, app.score_viewer.session};
    return {};
}

// AN OVERLAY BUTTON'S NAME, what a surface binds a view to: the act's own
// enumerator, unique inside its overlay ("PlayPause", "Save", "Leave").
// THE FAMILIES, each with its act vocabulary (app_state.h): 1 the render
// player's (PlayerButtonAct), 2 the score viewer's (ScoreButtonAct), 3 the
// trim presets list's (TrimPresetsButtonAct), 4 the BPM form's
// (BpmFormButtonAct), 5 the one leave word of the project picker, the
// settings page, the value list and the add score list (Cancel or Close,
// kModalCancelLabel's
// rule; the picker's one bit-less button, no enumerator of its own: value 0
// of family 5, matched by the OverlayAct door like any other and run by
// run_overlay_button as the leave), 6 the projects page's keys beside its
// leave word (ProjectsButtonAct, architect 2026-12-08; its Rename architect
// 2026-12-09).
// THE ACT CODE (ui_overlay_button_act) NAMES THE ACT AND THE WORD IT WAS
// SHOWN WITH (architect 2026-11-29, INPUT ACTS ON THE PICTURE LAST SHOWN):
// the enumerator's value in the first byte, the family in the second, and
// in bits 16 to 30 a 15-bit hash of the button's word as it stands now (its
// `tooltip`, the OVERLAY section's `word`: "Pause", "Play", "Close",
// "Cancel"; FNV-1a over its bytes, folded to 15 bits); bit 31 stays clear,
// the chrome holding the code in an int. So a command built from a button
// whose word has since changed matches no button of the live plan and the
// OverlayAct door drops it: the player's or the score viewer's Pause tapped
// as the item ends (the live face Play), the value list's Cancel tapped
// after its row's tap returned the settings page under the same session
// (the live leave Close). An in-build identity nothing persists, as the
// command kinds' numbers are (ui_command.h's head).
struct OverlayButtonId {
    uint32_t    act  = 0;
    const char* name = "";
};
OverlayButtonId overlay_button_id(const AppState& app,
                                  const AppState::ModalDialogButton& b) {
    using P = AppState::PlayerButtonAct;
    using S = AppState::ScoreButtonAct;
    using T = AppState::TrimPresetsButtonAct;
    using B = AppState::BpmFormButtonAct;
    uint32_t hash = 2166136261u;                 // FNV-1a's offset basis
    for (const char c : b.tooltip) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 16777619u;                       // FNV-1a's prime
    }
    const uint32_t word = (hash ^ (hash >> 15)) & 0x7FFFu;
    const auto code = [word](uint32_t family, int value) {
        return (word << 16) | (family << 8) | static_cast<uint32_t>(value);
    };
    if (b.player_act != P::None) {
        const char* name = "";
        switch (b.player_act) {
            case P::SkipBack:      name = "SkipBack"; break;
            case P::PlayPause:     name = "PlayPause"; break;
            case P::SkipForward:   name = "SkipForward"; break;
            case P::RepeatOne:     name = "RepeatOne"; break;
            case P::HighlightDown: name = "HighlightDown"; break;
            case P::HighlightUp:   name = "HighlightUp"; break;
            case P::Up:            name = "Up"; break;
            case P::LoadInPlace:   name = "LoadInPlace"; break;
            case P::Delete:        name = "Delete"; break;
            case P::Share:         name = "Share"; break;
            case P::Archive:       name = "Archive"; break;
            case P::None:          break;
        }
        return {code(1, static_cast<int>(b.player_act)), name};
    }
    if (b.score_act != S::None) {
        const char* name = "";
        switch (b.score_act) {
            case S::PrevPage:    name = "PrevPage"; break;
            case S::NextPage:    name = "NextPage"; break;
            case S::SkipBack:    name = "SkipBack"; break;
            case S::PlayPause:   name = "PlayPause"; break;
            case S::SkipForward: name = "SkipForward"; break;
            case S::SetStart:    name = "SetStart"; break;
            case S::SetEnd:      name = "SetEnd"; break;
            case S::ClearRange:  name = "ClearRange"; break;
            case S::None:        break;
        }
        return {code(2, static_cast<int>(b.score_act)), name};
    }
    if (b.trim_act != T::None) {
        const char* name = "";
        switch (b.trim_act) {
            case T::HighlightDown: name = "HighlightDown"; break;
            case T::HighlightUp:   name = "HighlightUp"; break;
            case T::Save:          name = "Save"; break;
            case T::SaveAs:        name = "SaveAs"; break;
            case T::Rename:        name = "Rename"; break;
            case T::Delete:        name = "Delete"; break;
            case T::Render:        name = "Render"; break;
            case T::Close:         name = "Close"; break;
            case T::None:          break;
        }
        return {code(3, static_cast<int>(b.trim_act)), name};
    }
    if (b.bpm_act != B::None) {
        const char* name = "";
        switch (b.bpm_act) {
            case B::Cancel: name = "Cancel"; break;
            case B::Render: name = "Render"; break;
            case B::None:   break;
        }
        return {code(4, static_cast<int>(b.bpm_act)), name};
    }
    if (b.projects_act != AppState::ProjectsButtonAct::None) {
        using J = AppState::ProjectsButtonAct;
        const char* name = "";
        switch (b.projects_act) {
            case J::HighlightDown: name = "HighlightDown"; break;
            case J::HighlightUp:   name = "HighlightUp"; break;
            case J::Rename:        name = "Rename"; break;
            case J::Delete:        name = "Delete"; break;
            case J::None:          break;
        }
        return {code(6, static_cast<int>(b.projects_act)), name};
    }
    if (app.picker.active) return {code(5, 0), "Leave"};
    return {};
}

// SECTION 3, OVERLAY. THE LAYOUT:
//   u8  owner        0 none, 1 the render player, 2 the project picker,
//                    3 the settings page, 4 a value list, 5 the trim presets
//                    list, 6 the BPM form, 7 the score viewer, 8 the add
//                    score list (UiModels.Overlay's OWNER_*, one list)
//   u64 session      the overlay's modal session (the player's, the picker's
//                    or the score viewer's): OverlayAct's session, 0 with
//                    none
//   u64 listing      the listing's id (AppState::FolderOverlay::listing):
//                    RowTap's session; a new id whenever the rows are another
//                    listing's; 0 under the score viewer, which lists
//                    nothing
//   u8  covered      1 while a question or the progress page stands over
//                    the overlay (the MODAL section says which)
//   i32 highlight    the lit row, -1 for none (A ROW IS LIT ONLY WHERE IT
//                    REFLECTS SOMETHING, folder_overlay.h's head)
//   u8  place        WHICH LIST THE RENDER PLAYER'S LISTING IS (architect
//                    2026-12-08, its two lists): 1 the root (`tmp/`'s batch
//                    folders), 2 a batch folder's renders, 3 the archive's
//                    renders (AppState::RenderPlayer::Folder, in its order,
//                    plus one; UiModels.Overlay's PLACE_*, one list); 0 under
//                    every other owner. The chrome's scroll rule reads it: a
//                    new listing in another place rests at its top, one in
//                    the same place (a delete's rebuild) keeps the scroll —
//                    the row kinds cannot say it, the archive's rows and a
//                    batch folder's being renders alike and an empty list
//                    having none
//   u32 row_count
//   then per row, in the listing's order:
//     u8  kind       0 a folder, 1 a wav, 2 a plain row, 3 a disabled row,
//                    4 a slider row (AppState::FolderOverlayRow::Kind; a
//                    disabled row takes no tap, and a slider row none: its
//                    slider alone acts)
//     str name       the row's words; a settings page row its key's name
//                    (settings_key_name, settings_editor.h: "Projects Path")
//     str value      a value list's row: the value its tap commits; a
//                    settings page row: its key's value as shown, the
//                    page's line's value through settings_value_text
//                    (settings_editor.h: "2 (45 FPS)"), and on a slider row
//                    THE VALUE UNDER THE HANDLE while it is held
//                    ("-0.8 dB"), the key's own from its lift on;
//                    empty elsewhere
//     str note       a settings page row of a key READ AT THE LAUNCH
//                    (settings_key_read_at_launch, the table's field at
//                    kSettingsEditorKeys; architect 2026-12-04):
//                    kSettingsNextStartNote, "Takes effect at the next
//                    start", the chrome's second line of the row's
//                    supporting text; empty on every other row
//     a slider row (kind 4; architect 2026-12-29, settings_editor.h's THE
//     SLIDER KEYS) then carries:
//       u8  live     1 while its slider acts: the stream stands on an output
//                    that takes a trim (AppState::FolderOverlay::
//                    trim_output); 0 and the row is GREYED, its slider
//                    disabled, `value` and `stop` then 0.0 dB's, which is
//                    what sounds
//       u8  held     1 while the handle is under the pen
//                    (AppState::FolderOverlay::slider_hold on this row):
//                    `value` and `stop` are then the handle's, in force
//                    and not yet written; 0 from its lift on, when they
//                    are the key's own again
//       u32 stop     the stop the handle stands on, an index into the
//                    stops below, 0 the track's start: RowSlide's `b`
//       u32 stop_count
//       then per stop, in the slider's order (settings_slider_stops):
//         str text   the stop's value as shown (settings_value_text),
//                    the words of `value` when the handle stands on it:
//                    the slider's value label
//   u32 button_count
//   then per button, in the plan's order (overlay_buttons.h):
//     u32 act        the act's code (ui_overlay_button_act): the act and the
//                    word it is shown with (overlay_button_id's head);
//                    OverlayAct's `a`, which the chrome carries back opaque
//     str name       the act's name, unique in its overlay
//                    (overlay_button_id): what a surface binds a view to
//     str word       the button's word as it stands now ("Pause", "Save As",
//                    "Close"): a key's hover name, a word button's face
//     str hold       what the hold does, the hover name's second line; empty
//                    where the button has no hold or its hold would do
//                    nothing different now. A button with a hold line sends
//                    its long click with the command's held bit
//     u8  enabled    1 when its press acts
//     u8  lit        1 when it is lit (the player's two lamps, Repeat One
//                    and Archive)
//     u8  repeats    1 when it repeats its plain act while held
//                    (ModalDialogButton::repeats: every highlight pair and
//                    the score viewer's Prev / Next Page; architect
//                    2026-12-11, the rule at redesign_button_repeats): its
//                    hold line is empty, and its long click starts a run of
//                    plain acts at the system's key-repeat rate
//                    (UiKeys.Repeat), each step an OverlayAct not held, no
//                    run bit and no run's end (no page's repeating act
//                    reaches the preview)
// THE BUTTONS' SOURCE IS THE LIVE PLAN (overlay_buttons, overlay_buttons.h):
// the buttons as the model says them now, the very plan the OverlayAct door
// matches a command against, so both read one source; under a question or
// the progress page they are the overlay's own, waiting under it. With no
// overlay standing the section is the owner byte 0 and zeros.
void write_overlay(std::vector<std::byte>& out, const AppState& app,
                   const GuiPlayback& playback) {
    const StandingOverlay ov = standing_overlay(app);
    put_u8(out, ov.owner);
    put_u64(out, ov.session);
    if (ov.owner == kOverlayNone) {
        put_u64(out, 0);
        put_u8(out, 0);
        put_i32(out, -1);
        put_u8(out, 0);
        put_u32(out, 0);
        put_u32(out, 0);
        return;
    }
    const bool lists = ov.owner != kOverlayScore;
    put_u64(out, lists ? app.folder_overlay.listing : 0);
    put_bool(out, modal_page_stands(app));
    put_i32(out, lists ? app.folder_overlay.highlight_row : -1);
    put_u8(out, ov.owner == kOverlayPlayer
                    ? static_cast<uint8_t>(
                          static_cast<int>(app.render_player.folder) + 1)
                    : 0);
    if (lists) {
        const auto& rows = app.folder_overlay.rows;
        put_u32(out, static_cast<uint32_t>(rows.size()));
        for (size_t at = 0; at < rows.size(); ++at) {
            const AppState::FolderOverlayRow& row = rows[at];
            put_u8(out, static_cast<uint8_t>(row.kind));
            if (ov.owner == kOverlaySettingsPage) {
                // A SETTINGS ROW IS PUBLISHED IN TWO LINES (architect
                // 2026-11-29, the Material page's two-line list): its
                // `key=value` line (build_settings_page_rows) split at the
                // first `=`, as the row's open reads its key
                // (settings_page_commit): the key's name, then the value as
                // shown (settings_value_text: a beat word with its rate on
                // the working panel, any other value as spelled; architect
                // 2026-12-10), and the
                // next start's note on a key read at the launch alone. THE
                // PAGE'S TEXT IS COMPUTED AT EVERY PUBLISH, so a working
                // panel's period taken under the standing page changes the
                // section's bytes, the section crosses, and the page
                // rebinds that row in place under the listing it shows
                // (PickerSettingsSurface.showPage). THE VALUE LIST'S ROWS
                // (the arm below) carry their names as made at the list's
                // open (GuiInputHandler::build_value_list_rows), and its
                // dialog shows the rates as known then.
                // A SLIDER ROW'S VALUE IS THE HELD HANDLE'S WHILE ONE IS
                // HELD (architect 2026-12-29; AppState::FolderOverlay::
                // slider_hold), the line's own otherwise, and the row then
                // carries the handle's stop and every stop's shown text
                // (the layout above), the stops the key's own list
                // (settings_slider_stops), so the slider's stops, its value
                // label and the row's value line are one spelling.
                const std::string_view line = row.name;
                const size_t eq = line.find('=');
                const std::string_view key = line.substr(0, eq);
                const auto& hold = app.folder_overlay.slider_hold;
                const bool held =
                    row.kind == AppState::FolderOverlayRow::Kind::Slider &&
                    hold && hold->row == static_cast<int>(at);
                const std::string_view value =
                    held ? std::string_view(hold->value)
                    : eq == std::string_view::npos ? std::string_view{}
                                                   : line.substr(eq + 1);
                put_str(out, settings_key_name(key));
                put_str(out, eq == std::string_view::npos
                                 ? std::string{}
                                 : settings_value_text(key, value));
                put_str(out, settings_key_read_at_launch(key)
                                 ? std::string_view(kSettingsNextStartNote)
                                 : std::string_view{});
                if (row.kind == AppState::FolderOverlayRow::Kind::Slider) {
                    const std::vector<std::string> stops =
                        settings_slider_stops(key);
                    uint32_t stop = 0;
                    for (size_t i = 0; i < stops.size(); ++i)
                        if (stops[i] == value) stop = static_cast<uint32_t>(i);
                    put_bool(out, !app.folder_overlay.trim_output.empty());
                    put_bool(out, held);
                    put_u32(out, stop);
                    put_u32(out, static_cast<uint32_t>(stops.size()));
                    for (const std::string& s : stops)
                        put_str(out, settings_value_text(key, s));
                }
                continue;
            }
            put_str(out, row.name);
            put_str(out, row.value);
            put_str(out, std::string_view{});
        }
    } else {
        put_u32(out, 0);
    }
    const std::vector<AppState::ModalDialogButton> buttons =
        overlay_buttons(app, playback);
    put_u32(out, static_cast<uint32_t>(buttons.size()));
    for (const AppState::ModalDialogButton& b : buttons) {
        const OverlayButtonId id = overlay_button_id(app, b);
        put_u32(out, id.act);
        put_cstr(out, id.name);
        put_str(out, b.tooltip);
        put_str(out, b.tooltip2);
        put_bool(out, b.enabled);
        put_bool(out, b.lit);
        put_bool(out, b.repeats);
    }
}

// SECTION 4, MODAL: the question or the progress page that stands, the
// question first where both do (a question owns the page while it stands,
// input_ui_commands.cpp's ProgressCancel door). THE
// LAYOUT:
//   u8  kind         0 none, 1 a question, 2 the progress page
//   u64 session      the page's modal session (PromptState::session,
//                    BatchProgress::session): Answer's and ProgressCancel's
//                    session; 0 with none
//   a question then carries:
//     str text       the question, one line
//     u32 answer_count
//     then per answer, in its table's order, the dialog's buttons left to
//     right (two, the affirmative last: AppState::PromptState's fact (i)):
//       u32 key      the answer's dispatch char (PromptAnswer::key; 27 is
//                    Cancel's, every question's dismissal whether or not a
//                    button carries it: fact (ii)): Answer's `a`
//       str word     the answer's word, the act's own verb
//   the progress page carries (a commanded render's, single or batch, or the
//   drop's copy's, its two producers: AppState::BatchProgress's head):
//     str sentence   BatchProgress::sentence, "Rendering..." or "Copying..."
//     str count      BatchProgress::count, the entries for a render, "3 of
//                    11" or "1 of 1", or "12 of 48 MB" / "12 MB" for a copy
//     f64 done       BatchProgress::done_fraction, 0 to 1: the running
//                    render's own percent, or a copy's bytes; not shown
//                    while the bar is indeterminate
//     u8  indeterminate  BatchProgress::indeterminate, 1 for a copy with no
//                    size alone: the bar's mode, the rule at that predicate
//     str cancel     its one button's word, kModalCancelLabel
void write_modal(std::vector<std::byte>& out, const AppState& app) {
    if (app.prompt.active) {
        put_u8(out, 1);
        put_u64(out, app.prompt.session);
        put_str(out, app.prompt.text);
        put_u32(out, static_cast<uint32_t>(app.prompt.answers.size()));
        for (const PromptAnswer& a : app.prompt.answers) {
            put_u32(out, static_cast<uint32_t>(
                             static_cast<unsigned char>(a.key)));
            put_cstr(out, a.word);
        }
        return;
    }
    if (app.batch_progress.active) {
        put_u8(out, 2);
        put_u64(out, app.batch_progress.session);
        put_str(out, app.batch_progress.sentence());
        put_str(out, app.batch_progress.count());
        put_f64(out, app.batch_progress.done_fraction());
        put_u8(out, app.batch_progress.indeterminate() ? 1 : 0);
        put_cstr(out, kModalCancelLabel);
        return;
    }
    put_u8(out, 0);
    put_u64(out, 0);
}

// THE EDITOR'S TEXT REVISION: a count that moves whenever the standing
// editor's text or selection moves on this side (a commit's text taken in),
// and with every new session. The chrome's own field owns the typing between
// two commands, so it takes the section's text only when this count has
// moved, never on a change of the section's other bytes (a refusal's line).
struct EditorSeen {
    uint64_t    session  = 0;
    std::string text;
    int         anchor   = 0;
    int         caret    = 0;
    uint32_t    revision = 0;
};
EditorSeen g_editor_seen;

// THE FIELD'S LABEL (architect 2026-11-30: "no labels was due to lack of
// design precedent/rule - now we have a rule. ok to add label"): EVERY TEXT
// FIELD CARRIES MATERIAL'S LABEL, and its words are the interface's own name
// for the value being edited, composed here alone:
//   a settings value   the key's name as its row on the Settings page shows
//                      it (settings_key_name: "Projects Path"), the open's
//                      key (GuiSettingsEditor::page_key);
//   a trim preset's    "Name";
//   name
//   a BPM form field   its row's own name on the form ("Beats", "Low",
//                      "High": kBpmFieldNames, as build_bpm_form_rows lists
//                      it), the session's target the field;
//   a marker's flag    "Label", the interface's word for the flag's line:
//                      EDIT's hover name ("Hold to paste label",
//                      redesign_button_tooltip) and the help's ("A label
//                      being edited");
//   an iteration bound "Lower Bound" or "Upper Bound" by the session's side
//                      bit, the bound keys' hover names' words ("Lower Bound
//                      Up", redesign_button_tooltip's stateful overload);
//   a dropped file's   "Name", the trim preset's name's word, the nearest
//   new project's name precedent (architect 2026-12-08; file_drop.h);
//   a project's new    "Name", the dropped file's project's own (architect
//   name               2026-12-09, the projects page's Rename).
// Each a string of static storage.
std::string_view editor_label(const text_editor::State& ed,
                              const GuiInputHandler& input) {
    switch (ed.kind) {
        case text_editor::Kind::FlagPayload:
            return "Label";
        case text_editor::Kind::IterBound:
            return ed.iter_upper ? "Upper Bound" : "Lower Bound";
        case text_editor::Kind::SettingsAssignment:
            return settings_key_name(input.settings_editor.page_key());
        case text_editor::Kind::TrimPresetName:
            return "Name";
        case text_editor::Kind::BpmField:
            return kBpmFieldNames[ed.target];
        case text_editor::Kind::ProjectName:
        case text_editor::Kind::ProjectRename:
            return "Name";
    }
    return {};
}

// SECTION 5, EDITOR. THE LAYOUT:
//   u8  active       1 while an editor stands; 0 and nothing after it
//                    otherwise
//   u64 session      the editor's session (text_editor::State::session): the
//                    editor commands' session
//   u8  which        0 a marker's flag, 1 an iteration bound, 2 a settings
//                    value, 3 a trim preset's name, 4 a BPM form field, 5 a
//                    dropped file's new project's name, 6 a project's new
//                    name on the projects page (text_editor::Kind;
//                    UiModels.Editor's WHICH_*, one list)
//   str text         the editor's whole text
//   u32 anchor       the selection's fixed end, a BYTE offset into `text`
//   u32 caret        its moving end, the caret, a BYTE offset; equal to the
//                    anchor where nothing is selected (an editor opens with
//                    its text selected whole, text_editor::select_whole_text)
//   u32 revision     the text revision (EditorSeen above)
//   u32 cap          the editor's text cap in BYTES (text_editor::pending_cap):
//                    the chrome's field limits its typing by it where the
//                    kind's grammar is ASCII (EditorSurface)
//   str label        the field's label, the words editor_label composes: the
//                    chrome sets it as the text field's label (Material's
//                    floating hint) and decides nothing
//   str refusal      the field's error line (text_editor::State::refusal):
//                    the sentence of the commit last refused, empty with
//                    none — the editor door's road
//                    (GuiInputHandler::on_ui_command); empty at an
//                    editor's open
//   u32 refusals     the count of those refusals in this session
//                    (text_editor::State::refusals): the chrome shows the
//                    line where the count has moved and the line is not
//                    empty, so the same sentence refused twice shows twice,
//                    and clears it where the line is empty
void write_editor(std::vector<std::byte>& out, const AppState& app,
                  const GuiInputHandler& input) {
    const text_editor::State* ed = nullptr;
    if (app.dialog_editor_session() != 0)
        ed = &app.settings_editor;
    else if (text_editor::is_active(app.top_flag_editor))
        ed = &app.top_flag_editor;
    if (ed == nullptr) {
        put_u8(out, 0);
        return;
    }
    const int caret  = ed->cursor_pos;
    const int anchor = text_editor::has_selection(*ed) ? ed->selection_anchor
                                                       : caret;
    EditorSeen& seen = g_editor_seen;
    if (seen.session != ed->session) {
        seen = EditorSeen{ed->session, ed->pending, anchor, caret,
                          seen.revision + 1};
    } else if (seen.text != ed->pending || seen.anchor != anchor ||
               seen.caret != caret) {
        seen.text   = ed->pending;
        seen.anchor = anchor;
        seen.caret  = caret;
        ++seen.revision;
    }
    uint8_t which = 0;
    switch (ed->kind) {
        case text_editor::Kind::FlagPayload:        which = 0; break;
        case text_editor::Kind::IterBound:          which = 1; break;
        case text_editor::Kind::SettingsAssignment: which = 2; break;
        case text_editor::Kind::TrimPresetName:     which = 3; break;
        case text_editor::Kind::BpmField:           which = 4; break;
        case text_editor::Kind::ProjectName:        which = 5; break;
        case text_editor::Kind::ProjectRename:      which = 6; break;
    }
    put_u8(out, 1);
    put_u64(out, ed->session);
    put_u8(out, which);
    put_str(out, ed->pending);
    put_u32(out, static_cast<uint32_t>(anchor));
    put_u32(out, static_cast<uint32_t>(caret));
    put_u32(out, seen.revision);
    put_u32(out, static_cast<uint32_t>(text_editor::pending_cap(*ed)));
    put_str(out, editor_label(*ed, input));
    put_str(out, ed->refusal);
    put_u32(out, ed->refusals);
}

// SECTION 6, NOTICES. THE LAYOUT:
//   u64 epoch        the project's notices epoch (ui_snapshot_begin_project):
//                    CardDismiss's session. A card is named by its epoch and
//                    its id together: a project's ids start at 1 again
//   u32 count
//   then per card, NEWEST FIRST (AppState::Notifications::cards):
//     u64 id         the card's id; inside one epoch a later card's id is
//                    greater, and a card re-worded in place keeps its id
//     u8  critical   1 for a card to be acknowledged (NotificationClass::
//                    Critical: the chrome's dialog), 0 for a timed one
//     str text       its words
// A CARD IS NEW TO THE CHROME ONLY WHERE ITS ID IS GREATER THAN EVERY ID THE
// CHROME HAS SEEN IN THE EPOCH: a dismissal leaves older cards standing, and
// those were shown already.
void write_notices(std::vector<std::byte>& out, const AppState& app) {
    const auto& cards = app.notifications.cards;
    put_u64(out, g_notices_epoch);
    put_u32(out, static_cast<uint32_t>(cards.size()));
    for (const AppState::Notification& card : cards) {
        put_u64(out, card.id);
        put_bool(out, card.cls == AppState::NotificationClass::Critical);
        put_str(out, card.text);
    }
}

// SECTION 7, SCRUB: the standing overlay's scrub. THE LAYOUT:
//   u8  kind         0 none (no overlay with a scrub stands), 1 a time scrub
//                    (the render player's item, the score viewer's
//                    soundtrack), 2 a page scrub (the score viewer with no
//                    soundtrack)
//   u64 session      the overlay's modal session: the Scrub command's
//                    session; 0 with none
//   u8  live         1 where the scrub takes a press (an item bound; a score
//                    with more than one page to show)
//   u8  playing      1 while the transport sounds
//   i64 position     a time scrub: the play position in frames from the
//                    scrub's start (render_player_position; the soundtrack's
//                    position less its range's begin); a page scrub: the
//                    shown page's index in the range, from 0
//   i64 length       a time scrub: the length in frames; a page scrub: the
//                    last index (the range's page count less one). position
//                    stands in [0, length]
//   u32 rate         a time scrub: frames per second, for a time label —
//                    the render player's item's own (RenderPlayer::rate, 0
//                    with no item), the soundtrack's; 0 on a page scrub
//   str label        a time scrub: its time label, `mm:ss / mm:ss`
//                    (time_label_text over this position, length and rate:
//                    whole seconds, floored); empty on a page scrub and with
//                    none
//   str pages        a page scrub: its page words, "<ordinal> / <count>"
//                    (the shown page's ordinal in the range and the range's
//                    page count, spelled here); empty on a time scrub and
//                    with none
// THE POSITION IS THE LIVE ONE, EXACT, BUT WHILE A DRAG HOLDS THE KNOB (architect
// 2026-11-30): then a time scrub's position and its label are THE KNOB'S
// CARRIED POSITION (GuiInputHandler::ui_scrub_carried, the Scrub door's),
// so the time beside the slider is the time the drop will seek to. While
// the transport sounds or a drag
// carries the knob the section moves, and it crosses at most once a frame
// beat (ui_snapshot_publish's THE MOVING SECTIONS). A Scrub command's `a` is
// a position in these units.
void write_scrub(std::vector<std::byte>& out, const AppState& app,
                 const GuiPlayback& playback, const GuiInputHandler& input) {
    if (app.render_player.active) {
        const AppState::RenderPlayer& rp = app.render_player;
        put_u8(out, 1);
        put_u64(out, rp.session);
        put_bool(out, rp.frames > 0 && !rp.item.empty());
        put_bool(out,
                 rp.transport == AppState::RenderPlayer::Transport::Live);
        const int64_t pos    = input.ui_scrub_carried(rp.session).value_or(
            render_player_position(app, playback));
        const int64_t length = rp.frames > 0 ? rp.frames : 0;
        put_i64(out, pos);
        put_i64(out, length);
        put_u32(out, static_cast<uint32_t>(rp.rate));
        put_str(out, time_label_text(pos, length, rp.rate));
        put_str(out, {});
        return;
    }
    if (app.score_viewer.active && app.score) {
        const AppState::ScoreViewer& sv = app.score_viewer;
        if (score_viewer_has_soundtrack(app)) {
            const ScoreFrameRange fr = score_viewer_frame_range(app);
            put_u8(out, 1);
            put_u64(out, sv.session);
            put_bool(out, true);
            put_bool(out,
                     sv.transport == AppState::ScoreViewer::Transport::Live);
            const int64_t at = input.ui_scrub_carried(sv.session).value_or(
                score_viewer_position(app, playback) - fr.begin);
            put_i64(out, at);
            put_i64(out, fr.length());
            put_u32(out, static_cast<uint32_t>(app.score_audio.rate()));
            put_str(out, time_label_text(at, fr.length(),
                                         app.score_audio.rate()));
            put_str(out, {});
            return;
        }
        const ScoreViewerRange r = score_viewer_range(app);
        put_u8(out, 2);
        put_u64(out, sv.session);
        put_bool(out, r.count() > 1);
        put_bool(out, false);
        put_i64(out, static_cast<int64_t>(
                         std::clamp(sv.page, r.first, r.last) - r.first));
        put_i64(out, static_cast<int64_t>(r.count() - 1));
        put_u32(out, 0);
        put_str(out, {});
        put_str(out, std::to_string(sv.page - r.first + 1) + " / " +
                         std::to_string(r.count()));
        return;
    }
    put_u8(out, 0);
    put_u64(out, 0);
    put_u8(out, 0);
    put_u8(out, 0);
    put_i64(out, 0);
    put_i64(out, 0);
    put_u32(out, 0);
    put_str(out, {});
    put_str(out, {});
}

// THE TIMESTAMP'S WORDS: "MM:SS.mmm" (format_timestamp, time_format.h, the
// spelling's and the cap's one owner: a source past 59:59.999 truncates) AT
// THE SCANNER WHILE IT RUNS, what the user hears, AND AT THE CURSOR
// OTHERWISE (the scanner's sample means something only while it is active);
// the playheads' samples are source frames and the rate the loaded file's.
// WITH NO PIECE THE WORDS ARE EMPTY (architect 2026-10-27: blank, not
// 00:00.000, a time of no piece; the one owner no_audio_to_dispatch_on).
std::string timestamp_text(const AppState& app, const GuiAudio& audio) {
    if (no_audio_to_dispatch_on(app, audio.total_frames())) return {};
    const int64_t ts_sample = app.playhead_scanner_active
        ? app.playhead_scanner_sample
        : app.playhead_cursor_sample;
    const int sr = audio.sample_rate();
    double seconds = 0.0;
    if (sr > 0) {
        seconds = static_cast<double>(ts_sample) /
                  static_cast<double>(sr);
    }
    if (seconds < 0.0) seconds = 0.0;
    return format_timestamp(seconds);
}

// SECTION 8, TIMESTAMP: the main page's timestamp. THE LAYOUT:
//   str text         the bottom left's words (timestamp_text above)
// A SECTION OF ITS OWN (architect 2026-11-29: the timestamp's string moves
// with every tick of a play, so it rides no section the other faces ride):
// compared every tick like every section and sent only when its words
// differ from the words last sent, at most once a frame beat while the
// scanner runs (ui_snapshot_publish's THE MOVING SECTIONS).
void write_timestamp(std::vector<std::byte>& out, const AppState& app,
                     const GuiAudio& audio) {
    put_str(out, timestamp_text(app, audio));
}

// SECTION 9, SCORE PAGE: the score viewer's page as the score page shows it
// (ScoreSurface.java; architect 2026-12-06, the score a page, "it's
// basically a slideshow"). THE LAYOUT:
//   u64 session      the viewer's session (AppState::ScoreViewer::session);
//                    0 with none
//   str shown        THE SHOWN PAGE'S FILE (AppState::ScoreViewer::page, the
//                    page under a held scrub's knob among its roads:
//                    GuiScorePages::page_file), the path as the native side
//                    opens it, UTF-8; empty with none
//   u32 ready_count
//   then per page to hold ready, most likely first:
//     str file       its file, as `shown`: THE NEAR REACH in the likely
//                    order, the shown page left out (score_viewer_near_pages:
//                    up to kNearReach either side inside the range, six at
//                    most)
// EMPTY (0, an empty string, no pages) unless the viewer stands with a score
// loaded (score_viewer_page_stands). THE BRAIN DECIDES WHICH PAGE: the
// surface shows the newest model and decides nothing. It changes at a page
// change, a range change and a turn of the likely order's direction alone,
// never at a tick, so it crosses on change.
void write_score_page(std::vector<std::byte>& out, const AppState& app) {
    if (!score_viewer_page_stands(app)) {
        put_u64(out, 0);
        put_str(out, {});
        put_u32(out, 0);
        return;
    }
    const int shown = app.score_viewer.page;
    std::vector<int> ready = score_viewer_near_pages(app);
    std::erase(ready, shown);
    put_u64(out, app.score_viewer.session);
    put_str(out, app.score->page_file(shown).string());
    put_u32(out, static_cast<uint32_t>(ready.size()));
    for (const int i : ready) put_str(out, app.score->page_file(i).string());
}

// CLOCK_MONOTONIC in ns (steady_clock is CLOCK_MONOTONIC on this platform,
// monotonic_ms's note, app_state.h): the clock the beat's spacing is read
// on here.
int64_t snapshot_now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

// One section's publish: sent only where the bytes differ from the last
// published copy (or none was published), then kept as that copy with the
// time it crossed. A MOVING SECTION (`moving`, ui_snapshot_publish's THE
// MOVING SECTIONS) whose last crossing is less than one frame beat old
// waits: nothing is sent or kept, so the next tick compares again and the
// newest bytes cross once the beat has passed.
bool publish_if_changed(GuiPlatform& gui, int32_t section,
                        std::vector<std::byte>& bytes, bool moving = false,
                        int64_t now_ns = 0) {
    Published& last = g_published[static_cast<size_t>(section)];
    if (last.valid && last.bytes == bytes) return false;
    if (moving && last.valid &&
        now_ns - last.sent_ns < GuiPlatform::frame_beat_ns())
        return false;
    gui.publish_ui(section, std::span<const std::byte>(bytes));
    last.bytes.swap(bytes);
    last.valid   = true;
    last.sent_ns = now_ns;
    return true;
}

} // namespace

void ui_snapshot_begin_project() {
    g_notices_epoch = text_editor::next_session_id();
}

uint64_t ui_snapshot_notices_epoch() { return g_notices_epoch; }

bool ui_snapshot_key_published_live(int index) {
    if (index < 0 || index >= kRedesignButtonCount) return false;
    return g_published_live[static_cast<size_t>(index)];
}

bool ui_snapshot_key_published_lit(int index) {
    if (index < 0 || index >= kRedesignButtonCount) return false;
    return g_published_lit[static_cast<size_t>(index)];
}

uint32_t ui_overlay_button_act(const AppState& app,
                               const AppState::ModalDialogButton& button) {
    return overlay_button_id(app, button).act;
}

// THE ROSTER FIRST, so the chrome can bind its keys by name before the KEYS
// section that follows in the same burst is applied (the hub applies a
// burst's sections in section order). One scratch buffer serves every
// section, its bytes swapped into the published copy on a change.
// A BURST IS ONE PASS (architect 2026-11-30; UiHub's listener rules): every
// changed section of the tick is handed up, and then, where any was, THE
// BURST'S END (kUiBurstEnd), at which alone the hub posts its apply, so the
// UI thread never applies a tick's sections in two passes.
// THE MOVING SECTIONS (architect 2026-11-30): SCRUB and TIMESTAMP move with
// every tick of a play — the transport's exact position, the scanner's
// milliseconds — and, under a drag, with every Move of the knob, so while
// they move they cross AT MOST ONCE A FRAME BEAT (GuiPlatform::frame_beat_ns,
// the canvas's own beat, g_frame_beat), the chrome showing what the canvas
// would at its own cadence; AT REST a change crosses at once, so a resting
// value is never late. Moving is: the TIMESTAMP while the scanner runs
// (timestamp_text's own fork); the SCRUB while its transport sounds or a
// drag carries its knob. Every other section crosses on change.
void ui_snapshot_publish(GuiPlatform& gui, const AppState& app,
                         const GuiAudio& audio, const GuiPlayback& playback,
                         const GuiTargetRender& target_render,
                         const GuiHistoryPrefetch& history,
                         const GuiInputHandler& input) {
    static std::vector<std::byte> bytes;
    const int64_t now = snapshot_now_ns();
    g_gesture_live =
        any_pointer_gesture_active(app) || gui.touch_contact_active();
    bool sent = false;

    // THE ROSTER CROSSES ONCE A PROCESS (architect 2026-12-09): its bytes are
    // the build's constant (write_roster spells roster_key_name for every
    // key, an exhaustive switch on the enumerator), and the published copy
    // is never put out, so after its one publish every compare would find
    // them equal; it is written and compared until that publish alone.
    if (!g_published[static_cast<size_t>(kUiSectionRoster)].valid) {
        bytes.clear();
        write_roster(bytes);
        sent |= publish_if_changed(gui, kUiSectionRoster, bytes);
    }

    bytes.clear();
    std::array<bool, kRedesignButtonCount> live{};
    std::array<bool, kRedesignButtonCount> lit{};
    write_keys(bytes, app, audio, playback, target_render, history,
               gui.presentation_held(), live, lit);
    if (publish_if_changed(gui, kUiSectionKeys, bytes)) {
        g_published_live = live;
        g_published_lit  = lit;
        sent = true;
    }

    bytes.clear();
    write_bar(bytes, app, target_render);
    sent |= publish_if_changed(gui, kUiSectionBar, bytes);

    bytes.clear();
    write_overlay(bytes, app, playback);
    sent |= publish_if_changed(gui, kUiSectionOverlay, bytes);

    bytes.clear();
    write_modal(bytes, app);
    sent |= publish_if_changed(gui, kUiSectionModal, bytes);

    bytes.clear();
    write_editor(bytes, app, input);
    sent |= publish_if_changed(gui, kUiSectionEditor, bytes);

    bytes.clear();
    write_notices(bytes, app);
    sent |= publish_if_changed(gui, kUiSectionNotices, bytes);

    bytes.clear();
    write_scrub(bytes, app, playback, input);
    const bool scrub_moving =
        (app.render_player.active &&
         (app.render_player.transport ==
              AppState::RenderPlayer::Transport::Live ||
          input.ui_scrub_carried(app.render_player.session))) ||
        (!app.render_player.active && app.score_viewer.active &&
         (app.score_viewer.transport ==
              AppState::ScoreViewer::Transport::Live ||
          input.ui_scrub_carried(app.score_viewer.session)));
    sent |= publish_if_changed(gui, kUiSectionScrub, bytes, scrub_moving, now);

    bytes.clear();
    write_timestamp(bytes, app, audio);
    sent |= publish_if_changed(gui, kUiSectionTimestamp, bytes,
                               app.playhead_scanner_active, now);

    bytes.clear();
    write_score_page(bytes, app);
    sent |= publish_if_changed(gui, kUiSectionScorePage, bytes);

    if (sent) gui.publish_ui(kUiBurstEnd, {});
}
