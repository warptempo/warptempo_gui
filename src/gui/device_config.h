#pragma once

#include "failure.h"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

// THE DEVICE CONFIG — the preferences that describe the MACHINE rather than the
// piece (architect 2026-08-27). Six keys live here and nowhere else,
// EVERY ONE REQUIRED (architect 2026-10-12, his "yes" 2026-10-14; the
// strictness paragraph below). (No key sizes the GUI: the scale is the
// display's density, render.h's set_display_density; architect
// 2026-11-29. No key names the palette: the app always wears the tablet's
// own, apk/res/values/themes.xml's head; architect 2026-12-10. No key
// names the waveform's grow: it is the program's constant at density 2.0,
// drawn following the display's density, render.h's THE GROW; architect
// 2026-12-10.)
//
//   projects_repo=<host/path> the repository that is the PROJECTS HOME — the
//                            GitHub recheck's corpus; free text, may be blank
//   projects_path=<path>     the ABSOLUTE folder whose subfolders are the
//                            projects (project_model.h owns the model); the
//                            first-run value the defaults file's literal
//                            path, the tablet's external files dir's
//                            `projects/`
//   last_project=<name>      the folder NAME opened last, written at every
//                            successful open; the defaults file's until the
//                            first (blank means nothing opened yet), a name
//                            the device lacks falling through to the first
//                            valid project, or to none (startup_source,
//                            project_model.h)
//   frame_beat=<refreshes>   THE BEAT, the refreshes of THE WORKING PANEL
//                            (the panel as the system's Motion smoothness
//                            runs it: 90 Hz under Adaptive, 60 under
//                            Standard) that follow every frame (architect
//                            2026-12-04, "Yes on the beat key": "so I could
//                            tune it ... certain things are okay enough at
//                            45 ... I may get a new tablet with better
//                            performance"): one of four words
//                            (parse_frame_beat below) — `4`, `3`, `2` and
//                            `1`, on the 90 Hz panel 22.5, 30, 45 and 90
//                            frames a second, on the 60 Hz panel 15, 20, 30
//                            and 60 (`1` for a later tablet, architect
//                            2026-12-10; `4` for a panel of 120 Hz or more,
//                            30 a second at 120, architect 2026-12-11); the
//                            rule, the gate and the measured reason for
//                            three are g_frame_beat's block
//                            (platform_android.cpp).
//                            SEATED ONCE, AT THE LAUNCH, before the loop runs
//                            (gui_main, GuiPlatform::set_frame_beat), so the
//                            settings page's value list writes it for the
//                            next launch; PERMANENT and REQUIRED; the
//                            first-run value the defaults file's, whatever
//                            its last snapshot held (THE FIRST-RUN VALUES,
//                            below); three is the beat's measured safe value
//                            and its construction state (g_frame_beat's
//                            block)
//   playback_trims=<list>    THE PLAYBACK TRIM, ONE PER BLUETOOTH OUTPUT
//                            (architect 2026-12-29: "Add a playback trim for
//                            the car ... The gain is multiplied into the
//                            project voice at playback ... and applies live
//                            while playing; renders and the engine are
//                            untouched ... the voice is now 0 dB plus this
//                            trim"; and, of one trim for the car and the
//                            AirPods, "Agreed that it's not set and forget
//                            ... So this is a per device key. I'm only
//                            interested in Bluetooth devices"): A GAIN, in
//                            dB, applied to everything sounded through that
//                            output, relative to the files as they are and
//                            no level under full scale (a passage at -12
//                            dBFS sounds at -15 under a trim of -3.0;
//                            playback_common.h's THE VOICE, THE TRIM AND
//                            THE CLIP). The value is a comma-separated list,
//                            EMPTY WITH NO OUTPUT TRIMMED, of
//                            `<key>:<trim>` entries, `454E:-1.5`: the
//                            output's key (THE OUTPUT'S KEY below, the last
//                            two bytes of its address, no name) and its
//                            trim, one of the 60 words `-6.0` to `-0.1`
//                            (parse_playback_trim below, where the range and
//                            its reason are stated), held as whole tenths of
//                            a dB. AN OUTPUT WITH NO ENTRY IS AT 0.0, and an
//                            output that is no Bluetooth one has no trim at
//                            all. IN FORCE AT ONCE: every open of the stream
//                            seats the trim of the output it opened onto,
//                            and the tick hands the engine every change
//                            after (playback.h's THE OUTPUT AND ITS TRIM;
//                            main.cpp's refresh_playback_trim). Its Settings
//                            row is a slider, the connected output's own,
//                            the file written at the handle's lift
//                            (settings_editor.h's THE SLIDER KEYS);
//                            PERMANENT and REQUIRED; the first-run value
//                            EMPTY, ALWAYS (THE FIRST-RUN VALUES, below)
//   lit_lamps=<words>        THE STICKY LAMPS STANDING LIT (architect
//                            2026-11-24: the lamps "constant when opening a
//                            project or opening the program", "the modals
//                            and overlays would be session only"): the words
//                            of the sticky lamps standing lit — `magnify`,
//                            `follow`, `restrict`, `release` (RELEASE,
//                            architect 2026-11-26), the vocabulary's own
//                            order (kLitLampWords) the ONE CANONICAL ORDER
//                            of the value
//                            — comma-separated, no spaces, the EMPTY value
//                            every lamp dark (parse_lit_lamps below); a
//                            word outside the vocabulary, a repeated word, a
//                            word out of order, an empty item and `follow`
//                            beside `restrict` (a radio pair, never lit
//                            together) are the launch's hard fail. SEATED
//                            AT EVERY PROJECT'S OPEN through each lamp's own
//                            owner and WRITTEN AT EVERY EDGE by the tick's
//                            one comparator (GuiInputHandler::seat_lit_lamps
//                            and main.cpp's refresh_lit_lamps hold the
//                            rule; all four seated before the load,
//                            MAGNIFY's with no motion, a loaded piece
//                            always having its gain curve; RELEASE seated
//                            before the load's init, which then opens no
//                            stream); no Settings row (the main-page
//                            rule: the four lamps are their keys);
//                            PERMANENT and REQUIRED; the first-run value the
//                            defaults file's (empty there). TRIM, ADD SEL,
//                            VALUE DRAG, GRID ITERATIONS and every other
//                            lamp, overlay and modal are no word of it:
//                            they stand dark or closed at every open
//
// THAT IS THE WRITER'S ORDER and it is the architect's own (2026-08-30):
// the three of the projects first (projects_repo, projects_path,
// last_project), then the display key (`frame_beat`, 2026-12-04), then the
// sound's (`playback_trims`, 2026-12-29), then the sticky lamps
// (`lit_lamps`, 2026-11-24), the last. The list above is this file's
// telling of it and kDeviceConfigKeys (device_config.cpp) is the one the
// program emits from.
//
// WHY IT EXISTS. The panel's facts are the device's business, not the
// piece's: in the sidecar they would be facts about the PIECE (architect
// 2026-08-27). THE PROJECTS' THREE KEYS are the device's too
// (architect 2026-08-27, with the project model): where the projects live is
// a fact about the device (the app's external files dir's `projects/` on the
// tablet); which repository is the projects home is ONE user's ONE repo, not
// a property of each piece, so `projects_repo` is no sidecar key (architect
// approval 2026-08-27); and what is opened last is what lets the tablet,
// which has no command line, open the right piece without a picker at
// startup. NO TOLERANCE FOR A RETIRED KEY (closed_questions.md): a config
// still carrying a key this list does not hold meets the ordinary
// unknown-key first-error refusal naming its line, with no migration and no
// special arm; the setup script (scripts/warptempo_setup) removes such a
// line on the tablet (its list of the retired keys is the one record of them).
// The sidecar schema keeps everything that is about the music
// (settings_file.h).
//
// WHERE IT LIVES: `$XDG_CONFIG_HOME/warptempo_gui/config`, falling back to
// `$HOME/.config/warptempo_gui/config` — the same resolution shape the render
// cache uses for XDG_CACHE_HOME (render_cache.cpp), and ONE resolver with no
// `#ifdef` in it: the Android backend points XDG_CONFIG_HOME at the app's
// private internal directory before anything reads it (android_main,
// platform_android.cpp), exactly as it already does for the cache home.
//
// THE FIRST-RUN VALUES ARE ONE TRACKED FILE, `assets/device_config_defaults`
// (architect 2026-11-08: "there should be a pipeline in place
// that snapshots it each time we do an arc … so my settings are durable and
// git-historied"; the design the planner's on his "I defer to you"): THIS
// FILE'S OWN GRAMMAR AND KEY ORDER, all six lines, last_project and
// projects_path included, its values the tablet's own config as
// snapshotted BUT `playback_trims`, WHOSE TRACKED LINE IS ALWAYS EMPTY
// (architect 2026-12-29: the list names one tablet's own car and headphones,
// and this repository is public; the snapshot empties it) —
// tools/snapshot_device_defaults.sh refreshes it from the tablet at every
// arc's last commit, and a changed file rides that commit.
// The APK packs it (apk/build_apk.sh's assets step) and the backend's
// template is that asset PARSED BY THIS FILE'S READER
// (parse_device_config_text below, GuiPlatform::device_config_defaults), so
// a defaults file that breaks the grammar fails the launch exactly as a bad
// config does: the file is the program's own, a bad one a program bug. No
// value in the source is a first-run value: the struct's members and the
// beat's seat's initializer (g_frame_beat, platform_android.cpp) are
// CONSTRUCTION STATE, overwritten from the startup read before any use
// (gui_main; the sticky lamps are seated from it at each session's start,
// GuiInputHandler::seat_lit_lamps). The setup script adds the same
// file's lines where a tablet's config lacks a key (its ADDED_LINES,
// derived from the file at run time), appending them at the file's end;
// the next launch writes the file back in the writer's order (THE
// CANONICAL REWRITE, load_device_config below, 2026-11-24), so the snapshot
// taken after it reads the keys in this file's order. A TUNING KEY STAYS A
// KEY: a snapshot is not a retirement.
//
// THE STRICTNESS POSTURE IS THE SIDECAR'S, DELIBERATELY. The file is
// program-written — the first run stamps it from the defaults file, every
// launch rewrites it in the writer's form when it stands otherwise (THE
// CANONICAL REWRITE, load_device_config below, 2026-11-24) and every later
// commit rewrites it — so any violation is a hand edit, which the
// two-category rule makes ADVERSARIAL: whole-file schema, EXACTLY the
// six keys and each at most once, EVERY KEY REQUIRED (architect
// 2026-10-12, deferred, his "yes" 2026-10-14: "if one of these lines is not
// in place, it means something's wrong with the config or the setup" — the
// writer emits every line and the defaults file spells every key, so an absent
// line is the shared scanner's missing-required-key refusal like any other,
// with no migration and no launch-time repair),
// one canonical spelling per
// value, and the FIRST error is fatal at startup with a blunt terminal line
// naming the path and the offending line. No repair, no partial apply, no
// silent fallback to defaults — a fallback would silently discard a value the
// user typed. The lexing itself is not respelled here: the shared scanner
// (warptempo_settings::scan_key_value_file, settings_file.h) owns "split at the
// first '=', no blank/comment/whitespace tolerance, no duplicate key, every
// required key present", and this file owns only the per-key grammar over it.
//
// ORDER IS THE WRITER'S, NOT THE READER'S — the sidecar's own posture again.
// The key list in device_config.cpp is the EMITTED order (the head's list)
// and it is what every file this program writes carries; the shared scanner checks
// MEMBERSHIP, duplicates and presence and never position, so a hand-reordered
// file still loads — and the same launch writes it back in the writer's
// order (THE CANONICAL REWRITE, load_device_config below, 2026-11-24), as it
// does a file the setup script appended a line to. That costs nothing
// and buys the sidecar's symmetry: there, kSettingsOrder owns the write order
// and the reader has always been order-insensitive. A position rule would be
// a second guard for a state the writer cannot produce.
//
// NO UNDO, NO DIRTY, NO Ctrl+S. Every key is history-less, committed through
// its own chokepoint, and each chokepoint writes this file immediately, so the
// file is always the last committed state and a save carries none of them.
// The chokepoints are the callers inventory at write_device_config below.
//
// EVERY EDITABLE KEY HAS AN IN-APP ROAD (architect 2026-09-02): THE
// SETTINGS PAGE's row (settings_editor.h) — its value list, its slider
// (architect 2026-12-29), or the line editor holding the value alone
// (architect 2026-11-19) — for `projects_repo`, `projects_path`,
// `frame_beat` and `playback_trims` (kSettingsEditorKeys) — each committed
// through this file's writer under the key's own grammar below. ONE KEY IS
// EDITED ON THE
// MAIN PAGE ALONE (architect 2026-11-05 night: a key shown and edited on
// the main page gets no Settings row, kSettingsEditorKeys): THE STICKY
// LAMPS, `lit_lamps`, their own four keys (2026-11-30),
// written through the same writer by the tick's comparator (2026-11-24,
// main.cpp's refresh_lit_lamps). A HAND EDIT UNDER A RUNNING APP IS
// CLOBBERED BY THE NEXT IN-APP COMMIT: the live struct is the truth and
// every commit rewrites the whole file from it, ordinary behaviour for a
// program-written config; the in-app road is the sanctioned one and the
// hand edit is the quit-first
// alternative. `last_project` is the one key with no editor that the program
// writes — it is the program's own.

// THE STICKY LAMPS' VALUE (architect 2026-11-24; the `lit_lamps` key, the
// head's list): one bit per lamp of the vocabulary, true while that lamp
// stands lit, `follow` and `restrict` never both (the radio); `release`
// the RELEASE lamp, the sound device's stream closed (architect 2026-11-26:
// "It's a lamp, so it should go in the lit lamps config ... Just for
// thoroughness"). The
// comparison the tick's one writer makes is this struct's whole equality
// (main.cpp's refresh_lit_lamps).
struct DeviceLitLamps {
    bool magnify  = false;
    bool follow   = false;
    bool restrict = false;
    bool release  = false;
    bool operator==(const DeviceLitLamps&) const = default;
};

// THE PLAYBACK TRIMS (architect 2026-12-29; the `playback_trims` key, the
// head's list): one entry per trimmed Bluetooth output, its key
// (is_playback_output_key below) to its trim in whole tenths of a dB, NEVER
// 0: an output at 0.0 has no entry (seat_playback_trim below, the one
// writer beside the reader). A map, so the entries stand sorted by key and
// no key stands twice, by construction. A handful of outputs ever, his
// words, so no count is capped.
using PlaybackTrims = std::map<std::string, int, std::less<>>;

// The whole file, typed. The member defaults are CONSTRUCTION STATE, not load
// fallbacks, for every key: each is required, so a successful read always
// assigns them, and NONE IS A FIRST-RUN VALUE: the backend's template
// (GuiPlatform::device_config_defaults) is the shipped defaults file parsed
// (THE FIRST-RUN VALUES above), every key spelled there
// (architect 2026-10-14: every key required). EVERY KEY
// WRITES ITS LINE, so a first run stamps the
// whole file and its read-back loads. (No key names the face: the canvas's
// face is the system's sans-serif, gui_font.h.)
//
// THREE OF THEM MEAN SOMETHING BY BEING EMPTY, each saying so in its own
// grammar below: `last_project` empty is "nothing opened yet",
// `playback_trims` empty "no output trimmed", `lit_lamps` empty "every
// sticky lamp dark". (`projects_repo` also
// ADMITS empty, being free text, but empty is just a value there — one that
// never matches a remote.)
// The key is still REQUIRED in every case: the file admits no absent state,
// only an empty VALUE.
//
// The members are in the writer's order. (No key names a color: every
// canvas color is a role of the theme, gui_theme.h, the tablet's palette
// where dynamic color stands; architect 2026-11-29 / 2026-12-02 /
// 2026-12-10.)
struct DeviceConfig {
    std::string projects_repo;
    std::string projects_path;
    std::string last_project;
    // THE BEAT in refreshes of the working panel (2026-12-04, the head's
    // list): required; the construction state is 3.
    int         frame_beat = 3;
    // THE PLAYBACK TRIM OF EACH TRIMMED BLUETOOTH OUTPUT (2026-12-29, the
    // head's list; the grammar at parse_playback_trims): required; the
    // construction state is empty, no output trimmed.
    PlaybackTrims playback_trims;
    // THE STICKY LAMPS STANDING LIT (2026-11-24, the head's list): required;
    // the construction state is every lamp dark.
    DeviceLitLamps lit_lamps;
};

// THE PROJECTS REPOSITORY AS CONSTRUCTED — AppState's `projects_repo`
// initializer, its one reader, a value gui_main's session seat overwrites
// from the live config before anything reads the field (main.cpp, "THE
// DEVICE CONFIG'S LIVE VALUES"). IT IS NOT THE FIRST-RUN VALUE: that is the
// defaults file's `projects_repo=` line (THE FIRST-RUN VALUES above),
// which names the same repository. It is NOT a load fallback — the key is required, so a
// config either names a repository (blank included) or refuses. THE PROJECTS
// REPOSITORY IS ITS OWN, SEPARATE AND PUBLIC (architect 2026-09-27): the
// pieces' sidecar history lives in warptempo_projects, laid out as
// `projects/<piece>/` inside it, and this program's own repository ignores
// `projects/` (the walk's match, the piece's folder's three paths:
// history_diff.h's head).
inline constexpr const char* kDefaultProjectsRepo =
    "github.com/warptempo/warptempo_projects";

// THE ASCII WHITESPACE SET this file's grammars refuse at a value's edges —
// all six of it, spelled as a byte set rather than asked of the locale, which
// no other grammar surface in the product consults either. ONE owner, TWO
// askers below: the path value grammar and the project name's.
inline constexpr bool is_config_whitespace(char c) {
    return c == ' ' || c == '\t' || c == '\n' ||
           c == '\v' || c == '\f' || c == '\r';
}

// THE PATH VALUE GRAMMAR — the ONE owner for the path key (`projects_path`,
// below): non-empty, ABSOLUTE, carrying NO LINE
// SEPARATOR anywhere (`\n` or `\r`) and NO ASCII WHITESPACE at either edge,
// and taken verbatim otherwise. A path may legitimately hold a space in the
// middle of a component, so only the edges are refused.
//
// THE TWO LEXICAL CLAUSES ARE `last_project`'s, for its reasons said of a path
// (the full argument is at is_last_project_name): the file is line-based
// `key=value` with NO ESCAPING, so a value carrying a line separator cannot be
// serialized at all, and an edge space is serializable but not canonical — and
// it would compose a DIFFERENT folder than the one the hand meant to name,
// silently. `\r` HAS A REAL PRODUCER:
// std::getline strips the `\n` of a CRLF line and leaves the `\r` on the
// value, so a config saved by a Windows editor refuses out loud here instead
// of aiming an act at `<path>\r`.
//
// EXISTENCE IS DELIBERATELY NOT A GRAMMAR QUESTION: a `projects_path` that
// names no folder is startup's own refusal, "No projects folder at
// <projects_path>" (startup_source, project_model.h) — the config is right
// about WHERE, and the thing may simply not be there yet.
inline bool is_config_path_value(const std::string& v) {
    if (v.empty()) return false;
    if (v.find('\n') != std::string::npos) return false;
    if (v.find('\r') != std::string::npos) return false;
    if (is_config_whitespace(v.front()) || is_config_whitespace(v.back()))
        return false;
    return std::filesystem::path(v).is_absolute();
}

// THE projects_path GRAMMAR — the path value grammar exactly, this key having
// no empty form: the app always has a projects path.
inline bool is_projects_path(const std::string& v) {
    return is_config_path_value(v);
}

// THE GRAMMARS' REASONS, spelled once beside the predicates they explain:
// the config reader's `bad_value` line and the settings editor's refusal
// card are the two readers of each, so a refusal says the same words on the
// terminal at startup and on a card at the commit. THE PATH REASONS NAME THE
// EDGE RULE because that is the fault a hand actually makes: an absolute path
// with a trailing space (or the `\r` a CRLF-saved file leaves on every value)
// is refused, and "must be an absolute path" alone would read as a lie
// against a value that plainly is one.
inline constexpr const char* kProjectsPathGrammarReason =
    "must be an absolute path with no whitespace at either edge";
inline constexpr const char* kProjectsRepoGrammarReason =
    "must not carry a line separator";

// THE projects_repo GRAMMAR — free text, verbatim, EMPTY INCLUDED (a blank
// repository never matches a remote and so disables the GitHub recheck), with
// ONE refusal: a line separator anywhere (`\n` or `\r`), the one thing this
// line-based `key=value` file with no escaping cannot carry — the writer would
// emit more than one physical line and the shared scanner would refuse the
// remainder on the next read. No host/path grammar is enforced here: the
// recheck normalizes the value against the local clone's own `origin` and
// refuses the mismatch there, which is a far better place to judge it than a
// reader that cannot see the clone. The `\r` clause has the same real
// producer the path key's has (std::getline on a CRLF-saved file); the
// editor's own filter drops control bytes, so the only value the clause
// refuses is a hand-edited one.
inline bool is_projects_repo(const std::string& v) {
    if (v.find('\n') != std::string::npos) return false;
    if (v.find('\r') != std::string::npos) return false;
    return true;
}

// THE lit_lamps GRAMMAR (architect 2026-11-24, the head's list) — the one
// owner the reader and the writer read (format_lit_lamps,
// parse_lit_lamps): THE VOCABULARY IS kLitLampWords (MAGNIFY, FOLLOW,
// RESTRICT, RELEASE; RELEASE architect 2026-11-26), whose order is the ONE
// CANONICAL ORDER of the value; the value is the lit lamps' words in that
// order joined by `,` with no space, the empty value every lamp dark. ONE
// SPELLING PER STATE, the file being program-written: the reader admits
// exactly what the writer spells — a word outside the vocabulary, a word
// repeated or out of order (each word's place must stand after the one
// before it), an empty item (a leading, trailing or doubled `,`) and
// `follow` beside `restrict` (the radio: the two are never lit together,
// GuiPlaybackLifecycle::toggle_follow / toggle_restrict) each refuse, the
// launch's hard fail like any key's bad value.
inline constexpr const char* kLitLampWords[] = {
    "magnify", "follow", "restrict", "release",
};
inline constexpr const char* kLitLampsGrammarReason =
    "must be empty or the lit lamps' words, magnify, follow, restrict, "
    "release, in that order, comma-separated, each at most once, follow and "
    "restrict never together";
std::string format_lit_lamps(const DeviceLitLamps& lamps);
inline std::optional<DeviceLitLamps> parse_lit_lamps(std::string_view v) {
    DeviceLitLamps out;
    if (v.empty()) return out;
    bool* const bits[] = {&out.magnify, &out.follow, &out.restrict,
                          &out.release};
    static_assert(std::size(bits) == std::size(kLitLampWords));
    constexpr int kWords = static_cast<int>(std::size(kLitLampWords));
    int last = -1;
    for (;;) {
        const size_t comma = v.find(',');
        const std::string_view item = v.substr(0, comma);
        int at = -1;
        for (int i = last + 1; i < kWords; ++i)
            if (item == kLitLampWords[i]) { at = i; break; }
        if (at < 0) return std::nullopt;   // unknown, repeated, out of order, empty
        *bits[at] = true;
        last = at;
        if (comma == std::string_view::npos) break;
        v.remove_prefix(comma + 1);
    }
    if (out.follow && out.restrict) return std::nullopt;
    return out;
}

// THE frame_beat GRAMMAR (architect 2026-12-04, the head's list) — the one
// owner the reader, the writer, the settings editor's commit and its recall
// read, and the settings page's value list (format_frame_beat,
// parse_frame_beat): THE VOCABULARY IS kFrameBeatWords, each word the
// refreshes of the working panel a frame it names, `4` first (for a panel
// of 120 Hz or more, where `3` gives 40 a second and no other word about
// 30: `4` gives 30 at 120, architect 2026-12-11), `3` (the safe beat on
// this tablet's 90 Hz panel), `2`, then `1` (for a later tablet, architect
// 2026-12-10), the list's order too; the reader admits exactly the four
// words, anything else the launch's hard fail as every key's off-spelling
// is.
struct FrameBeatWord {
    int         refreshes;
    const char* word;
};
inline constexpr FrameBeatWord kFrameBeatWords[] = {
    {4, "4"}, {3, "3"}, {2, "2"}, {1, "1"},
};
inline constexpr const char* kFrameBeatGrammarReason =
    "must be 4, 3, 2 or 1";
// The word of `refreshes`, one of the vocabulary's by the reader's own
// admission (every value the struct holds came through parse_frame_beat or
// is the construction state).
inline constexpr const char* format_frame_beat(int refreshes) {
    for (const FrameBeatWord& w : kFrameBeatWords)
        if (w.refreshes == refreshes) return w.word;
    return kFrameBeatWords[0].word;
}
inline std::optional<int> parse_frame_beat(std::string_view v) {
    for (const FrameBeatWord& w : kFrameBeatWords)
        if (v == w.word) return w.refreshes;
    return std::nullopt;
}

// ONE TRIM'S GRAMMAR (architect 2026-12-29) — the one owner the list's
// grammar below and the settings page's slider read (format_playback_trim,
// parse_playback_trim): A DECIMAL IN dB FROM -6.0 TO 0.0 IN STEPS OF 0.1,
// ONE SPELLING, THE WRITER'S: one digit, the point, one digit, a `-` ahead
// of every value under zero and of no other — `0.0`, `-0.1` ... `-6.0`, 61
// words, the slider's stops (`0.0` the one the file never spells: the
// list's grammar, below). No `+`, no `-0.0`, no second digit either side of
// the point, no space: the reader admits exactly what the writer spells.
// THE RANGE SPANS ONE
// STEP OF THE COARSEST VOLUME CONTROL HE TRIMS UNDER (architect 2026-12-29:
// the trim's two uses, "the in-between spot between knob 29 and 30 in my
// Honda 21 Accord" and his AirPods Pro at "max, then ... down to 6 clicks
// on my Galaxy Tab"; one click of the tablet's media volume is about 3 dB,
// which 6 dB spans with room), and kPlaybackTrimMinTenths below is its one
// owner: the reader, the writer's belt and the slider's stops all read it
// (settings_slider_stops, settings_editor.cpp). THE VALUE IS HELD AS
// WHOLE TENTHS OF A dB, an int from kPlaybackTrimMinTenths to
// kPlaybackTrimMaxTenths, so the value's own questions — the grammar, the
// commit's unchanged test, the seat's — are asked of whole numbers; the
// linear gain is derived from the tenths at one site, the engine's seat
// (playback_set_trim, playback_common.cpp), and that gain is a float the
// audio thread holds against the one it last applied
// (playback_trim_block).
inline constexpr int kPlaybackTrimMinTenths = -60;
inline constexpr int kPlaybackTrimMaxTenths = 0;
// The word of `tenths`, a value inside the range by the reader's own
// admission (every value the struct holds came through parse_playback_trim
// or is the construction state; a value outside is clamped onto the range,
// the belt).
inline std::string format_playback_trim(int tenths) {
    if (tenths < kPlaybackTrimMinTenths) tenths = kPlaybackTrimMinTenths;
    if (tenths > kPlaybackTrimMaxTenths) tenths = kPlaybackTrimMaxTenths;
    const int magnitude = -tenths;
    std::string word;
    if (magnitude > 0) word += '-';
    word += static_cast<char>('0' + magnitude / 10);
    word += '.';
    word += static_cast<char>('0' + magnitude % 10);
    return word;
}
inline std::optional<int> parse_playback_trim(std::string_view v) {
    const bool negative = !v.empty() && v.front() == '-';
    if (negative) v.remove_prefix(1);
    if (v.size() != 3 || v[1] != '.') return std::nullopt;
    if (v[0] < '0' || v[0] > '9' || v[2] < '0' || v[2] > '9')
        return std::nullopt;
    const int magnitude = (v[0] - '0') * 10 + (v[2] - '0');
    // ONE SPELLING PER VALUE: zero wears no sign, and every other value is
    // under zero and wears one.
    if (negative != (magnitude > 0)) return std::nullopt;
    const int tenths = -magnitude;
    if (tenths < kPlaybackTrimMinTenths) return std::nullopt;
    return tenths;
}

// THE OUTPUT'S KEY (architect 2026-12-29: "the MAC address seems like it's
// the more robust idea"; "I don't know if we want to hook onto names"; "the
// last 4 should be plenty to differentiate 2 devices"): A BLUETOOTH OUTPUT'S
// KEY IS THE LAST TWO BYTES OF ITS ADDRESS, four hex digits, UPPER CASE,
// `454E`. No name of a device is stored, shown or compared anywhere.
// THE APP ASKS NO BLUETOOTH PERMISSION, and to a caller without
// BLUETOOTH_CONNECT AOSP's audio service hands the address MASKED,
// `XX:XX:XX:XX:45:4E`, the last two bytes kept and the same every time; the
// whole address, `AA:BB:CC:DD:45:4E`, gives the same key, so the key holds
// whichever form comes. playback_output_key_of_address DERIVES IT AND IS THE
// ONE SITE THAT DOES: the 17 characters of six pairs parted by `:`, the
// first four pairs all `XX` or all hex, the last two hex. ANY OTHER ADDRESS
// GIVES NO KEY, the empty string, and its output is untrimmed as a wired one
// is: no fallback to a name, no permission asked. What the tablet's own
// build hands over is on every open's log line (seat_output,
// playback_aaudio.cpp).
inline constexpr bool is_playback_output_key(std::string_view v) {
    if (v.size() != 4) return false;
    for (const char c : v)
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) return false;
    return true;
}
inline std::string playback_output_key_of_address(std::string_view address) {
    constexpr size_t kPairs = 6;
    constexpr size_t kMaskedPairs = 4;
    if (address.size() != kPairs * 3 - 1) return {};
    const auto upper = [](char c) {
        return c >= 'a' && c <= 'f' ? static_cast<char>(c - 'a' + 'A') : c;
    };
    const auto hex = [&](char c) {
        c = upper(c);
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F');
    };
    const bool masked = address.front() == 'X';
    for (size_t pair = 0; pair < kPairs; ++pair) {
        const size_t at = pair * 3;
        if (pair > 0 && address[at - 1] != ':') return {};
        const char a = address[at], b = address[at + 1];
        const bool good = masked && pair < kMaskedPairs ? a == 'X' && b == 'X'
                                                        : hex(a) && hex(b);
        if (!good) return {};
    }
    return {upper(address[12]), upper(address[13]),
            upper(address[15]), upper(address[16])};
}

// THE playback_trims GRAMMAR (architect 2026-12-29, the head's list) — the
// one owner the reader, the writer, the settings editor's commit and its
// recall read (format_playback_trims, parse_playback_trims): EMPTY, or
// `<key>:<trim>` entries parted by `,` with no space, `17A0:-3.0,454E:-1.5`,
// ONE SPELLING PER STATE, the file being program-written: each key an
// output's key, each trim a word of its own grammar above, THE ENTRIES
// SORTED BY KEY AND NO KEY TWICE, AND NO ENTRY AT `0.0` (an output at 0.0 is
// an output with no entry). The reader admits exactly what the writer
// spells; anything else — an empty item among them — is the launch's hard
// fail as every key's off-spelling is.
inline constexpr const char* kPlaybackTrimsGrammarReason =
    "must be empty or key:trim entries, comma-separated, sorted by key, each "
    "key four upper-case hex digits and at most once, each trim a level in "
    "dB from -6.0 to -0.1 with one digit after the point";
inline std::string format_playback_trims(const PlaybackTrims& trims) {
    std::string s;
    for (const auto& [key, tenths] : trims) {
        if (!s.empty()) s += ',';
        s += key;
        s += ':';
        s += format_playback_trim(tenths);
    }
    return s;
}
inline std::optional<PlaybackTrims> parse_playback_trims(std::string_view v) {
    PlaybackTrims out;
    if (v.empty()) return out;
    for (;;) {
        const size_t comma = v.find(',');
        const std::string_view item = v.substr(0, comma);
        const size_t colon = item.find(':');
        if (colon == std::string_view::npos) return std::nullopt;
        const std::string_view key = item.substr(0, colon);
        if (!is_playback_output_key(key)) return std::nullopt;
        // Sorted, no key twice: each key stands after the one before it.
        if (!out.empty() && key <= out.rbegin()->first) return std::nullopt;
        const std::optional<int> tenths =
            parse_playback_trim(item.substr(colon + 1));
        if (!tenths || *tenths == 0) return std::nullopt;
        out.emplace_hint(out.end(), std::string(key), *tenths);
        if (comma == std::string_view::npos) return out;
        v.remove_prefix(comma + 1);
    }
}
// THE TRIM OF THE OUTPUT `key`, whole tenths of a dB: its entry's, 0 where
// it has none — and for the empty key, the output that has no key.
inline int playback_trim_of(const PlaybackTrims& trims, std::string_view key) {
    const auto at = trims.find(key);
    return at == trims.end() ? 0 : at->second;
}
// THE OUTPUT `key`'S TRIM PUT IN THE LIST, a trim of 0 taking its entry out
// (AN ENTRY EXISTS IFF ITS TRIM IS NOT 0.0).
inline void seat_playback_trim(PlaybackTrims& trims, const std::string& key,
                               int tenths) {
    if (tenths == 0) {
        trims.erase(key);
    } else {
        trims.insert_or_assign(key, tenths);
    }
}

// HOW A PATH UNDER THE PROJECTS PATH IS NAMED IN A SENTENCE — the basename
// rule's composer for everything the project model and the loaders say
// (failure.h). A sentence that carries a path names THE PROJECT FOLDER
// AND THE FILE — `550 - 1/.settings` — and never the projects
// path itself, because every one of those sentences is one line on a
// notification card that CLIPS, and the leading `/home/.../projects/` is the
// one part of it the reader already knows: it is this file's own key, the
// same for every project on the device. A path with no parent falls back to
// its filename. Lexical, following no link.
//
// IT LIVES BESIDE THE KEY IT REFUSES TO SPELL rather than in the project
// model, so the sidecar readers (settings_io.cpp) can compose the same
// sentence without depending on the model; the model's own refusals name the
// FOLDER NAME alone, which is `folder.filename()` and needs nothing from here.
inline std::string shown_project_path(const std::filesystem::path& p) {
    const std::string parent = p.parent_path().filename().string();
    if (parent.empty()) return p.filename().string();
    return parent + "/" + p.filename().string();
}

// THE last_project GRAMMAR — the ONE owner: EMPTY, or exactly ONE path
// component — no `/`, not `.`, not `..`, no LINE SEPARATOR anywhere in it
// (`\n` or `\r`), and no leading or trailing ASCII WHITESPACE (all six of it,
// through the byte-set owner is_config_whitespace above). The name is
// otherwise verbatim, since a project folder may legitimately end in any
// other character. A separator or a
// dot-name is the ADVERSARIAL class and refuses at load like every other schema
// violation: the program writes this key with one folder NAME, so a `/` or a
// `..` is a state its one producer cannot make — and a name carrying a
// separator would compose a path that LEAVES the folder it claims to name
// (`../other` resolves outside the projects path entirely), after which the
// program would open and EDIT a piece that was never a project here. So the
// composition happens only after the name is known to be a single component,
// and anything else refuses the whole config out loud.
//
// THE LINE SEPARATOR IS REFUSED ANYWHERE, not just at the edges, because the
// file is line-based `key=value` with NO ESCAPING: a name carrying a `\n` or a
// `\r` cannot be serialized at all — the writer would emit more than one
// physical line and the shared scanner would refuse the remainder as "not a
// key=value line" on the next read. The edge-whitespace rule stays exactly as
// it is (a trailing space is serializable but not canonical); this clause is
// about what the FORMAT can carry.
//
// THE GRAMMAR IS ALSO A MEMBERSHIP TEST, not only a reader's: a folder whose
// name this predicate refuses is not a project on any road, because every
// successful open writes that name into this key (enumerate_project_names,
// project_model.{h,cpp}, is the other caller).
//
// THE CLAUSES ARE SPELLED ONCE, WITH THEIR REASONS, at
// project_name_refusal below, and this predicate is that composer's answer
// with the empty name admitted (the key's "no project remembered").
inline std::optional<std::string> project_name_refusal(const std::string& v);
inline bool is_last_project_name(const std::string& v) {
    return v.empty() || !project_name_refusal(v);
}

// A PROJECT'S NAME, REFUSED IN ITS REASON (architect 2026-12-08, the drop's
// name: "An unusable name is refused on the field's own error line"): the
// last_project grammar's clauses above, each answered by its own clause in
// the refusals' house form (trim_preset_name_refusal's, trim_presets_file.h:
// "the name is empty"), and THE EMPTY NAME REFUSED, a project having a name.
// nullopt for a name the device config can carry as a project's. THE ONE
// OWNER OF THE CLAUSES: is_last_project_name above reads it, and so does the
// drop's name commit (GuiInputHandler::commit_drop_name), which shows the
// reason on the field's error line.
inline std::optional<std::string> project_name_refusal(const std::string& v) {
    if (v.empty()) return std::string("the name is empty");
    if (v == "." || v == "..") return "the name is '" + v + "'";
    if (v.find('/') != std::string::npos)
        return std::string("the name holds a slash");
    if (v.find('\n') != std::string::npos || v.find('\r') != std::string::npos)
        return std::string("the name holds a line break");
    if (is_config_whitespace(v.front()) || is_config_whitespace(v.back()))
        return std::string("the name begins or ends with a space");
    return std::nullopt;
}

// The resolved config path, or an EMPTY path when neither XDG_CONFIG_HOME nor
// HOME is set (the loader turns that into its own fatal line; the writer
// reports the failure and writes nothing).
std::filesystem::path device_config_path();

// The file's exact bytes for this value set — the string half write_device_config
// hands to the atomic writer, and the first-run template's bytes too (the
// defaults file's lines as this writer spells them back), so the
// stamped file and a committed one are one format by construction.
std::string format_device_config_text(const DeviceConfig& cfg);

// Parse and validate the whole config file at `path` under the schema at the
// head of this file. Errors carry a "line N: " prefix where a line is at fault;
// the caller adds the path context. ONE READ: the file's bytes as read land in
// `bytes` and are what the schema judges (parse_device_config_text below), so
// the startup's canonical compare (load_device_config) reads the very bytes
// that loaded (2026-11-24).
std::expected<DeviceConfig, std::string> read_device_config(
    const std::filesystem::path& path, std::string& bytes);

// THE SAME READER OVER BYTES IN HAND: the shipped defaults
// file's text (assets/device_config_defaults, THE FIRST-RUN VALUES above),
// judged by read_device_config's one body — the shared scanner and every
// per-key grammar — so a defaults file is loadable iff a config holding its
// lines is. Errors carry the same "line N: " prefix; the caller (the
// backend's template, GuiPlatform::device_config_defaults) adds the asset's
// name.
std::expected<DeviceConfig, std::string> parse_device_config_text(
    const std::string& text);

// Write the live values atomically (temp + fsync + rename, through the shared
// atomic writer), creating the parent directory if it is missing. Answers
// nothing on success and THE FAILURE ON ANY I/O FAILURE — both clauses
// composed here at the one failure point (GuiFailure, failure.h: the
// diagnostic with the full path and the system's words where there are any,
// the display naming the file by its basename, `config`), this writer
// printing nothing itself; each caller prints the diagnostic and, where it
// has a card surface, raises the display. A failed persist is advisory, never
// fatal: the live value stands for this session and the next launch reads
// whatever the file last held.
//
// The card stands (architect 2026-09-04): a failed persist is not
// adversarial reach, for each of these writes is a deliberate press whose
// result nothing paints, and the deliberate-press rule (notifications.h) is
// what decides such a case — so the failure says its sentence, on a NORMAL
// card, where the caller has a card surface.
//
// THE LIVE CONFIG HAS ONE OWNER, gui_main's loop (main.cpp): the ONE
// DeviceConfig it reads at startup outlives every project the process opens,
// and AppState reaches it through `AppState::device_config` (a pointer, seated
// at each AppState's construction). That is what lets a value typed in one
// project survive the reopen that tears that AppState down — a failed persist
// is advisory, so re-reading the FILE at each reopen could lose a value the
// user committed in the session — and it is why the callers below write the
// struct they were handed rather than composing one from AppState's fields.
//
// TWO CALL SITES CARRY THE KEY COMMITS, and this is their inventory:
// the settings editor's ONE persist (GuiSettingsEditor::persist_device_config),
// which serves two committers, its ONE device-key body (GuiSettingsEditor::
// apply_device_setting, settings_editor.cpp) — four keys, `projects_repo=`,
// `projects_path=`, `frame_beat=` (no live act: the next launch reads
// it) and `playback_trims=` (the slider's lift, 2026-12-29; the engine is
// handed the value by the tick, main.cpp's refresh_playback_trim) — and the
// sticky lamps' comparator
// (main.cpp's refresh_lit_lamps: `lit_lamps=`, the tick's one
// writer of the lamps' edges, 2026-11-24); and gui_main's `last_project` write on the success path
// of every open (main.cpp). A same-value commit never reaches any of them —
// each gates the no-op ahead of the write (the lamps' comparator writes on
// a difference alone) — so a commit's rewrite means a value actually moved.
// ONE MORE CALLER COMMITS NO VALUE: the startup's canonical rewrite
// (load_device_config below, 2026-11-24), which writes the config just read
// back in the writer's form when the file as read is not already that.
// `last_project` is the one key with no editor: it is the program's own.
std::optional<GuiFailure> write_device_config(const DeviceConfig& cfg);

// STARTUP: the config, created from `first_run_template` if the file does not
// exist yet and then read back like any other. The template is the running
// BACKEND's answer (GuiPlatform::device_config_defaults): the shipped
// defaults file parsed, every key spelled there, its values the tablet's
// own config as last snapshotted (THE FIRST-RUN VALUES above), so a first run lands
// a file that is already right for it and the user edits from there rather
// than from a wrong guess. A missing parent directory is created.
//
// THE CANONICAL REWRITE (architect 2026-11-24): once the file has loaded,
// WHEN ITS BYTES AS READ ARE NOT BYTE FOR BYTE WHAT THE WRITER WOULD WRITE
// FOR THE CONFIG JUST READ (format_device_config_text), THE FILE IS WRITTEN
// ONCE, by the config's own atomic writer (write_device_config) — so after
// any launch the file on the tablet stands in the writer's order and
// spelling, whoever added a line: the setup script, which appends a
// missing key's line at the file's end, or a hand edit through `run-as`
// (the reader takes the lines in any order, ORDER IS THE WRITER'S above).
// tools/snapshot_device_defaults.sh compares the ordered key lists, and this
// is what lets a launch after setup satisfy it. THE VALUES ARE UNTOUCHED BY
// CONSTRUCTION: the bytes written are the writer's for the very values the
// reader just loaded, and every grammar's writer spells back the value it
// was read as. Every key's reader admits its canonical spelling alone (a
// non-canonical value refuses the load, THE STRICTNESS POSTURE above), so
// the rewrite moves lines (their order, a missing final newline) and
// nothing else. A first run's stamp is already the writer's text
// and rewrites nothing; a file in the writer's form costs one string
// compare. A FAILED REWRITE IS ADVISORY
// (the validation doctrine's class 5): one stderr line, no card (there is
// no window yet), no retry, and the launch goes on with the config as read;
// the next in-app commit rewrites the file whole anyway.
//
// The error is the whole failure vocabulary of this file: an unresolvable
// config home, a create that failed, an unopenable file, or the reader's first
// schema refusal. Every one of them is FATAL at the caller (gui_main) — the
// blunt terminal line and no window. (The canonical rewrite's failure is not
// in it: advisory, above.)
std::expected<DeviceConfig, std::string> load_device_config(
    const DeviceConfig& first_run_template);
