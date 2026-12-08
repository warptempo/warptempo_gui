#include "device_config.h"

#include "settings_io.h"       // atomic_write_string_to_path
#include "settings_file.h"     // warptempo_settings::scan_key_value_file
#include "parse_text_util.h"   // warptempo_parse::prefix_line_error

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <fstream>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>

namespace {

// The file's key set, in on-disk order — the writer's order, and THE
// REQUIRED SET, every one of them: EIGHT keys (architect 2026-11-22 /
// 2026-11-26: a tuning number he has settled is a constexpr of the program,
// not a key, device_config.h's head; 2026-11-29: no key scales the GUI, the
// scale being the display's density). THE ORDER IS THE
// ARCHITECT'S OWN (2026-08-30): projects_repo, projects_path,
// last_project. The scanner takes it as a SET: it checks that each key
// ARRIVED, never that it arrived here, so this order is the writer's alone and
// the reader is order-insensitive (the header's schema paragraph owns that
// ruling). ONE LIST SERVES BOTH, the writer's order and the scanner's presence
// check (architect 2026-10-14, every key required), so no key can be written
// and not demanded: "if one of these lines is not in place, it means
// something's wrong with the config or the setup" (architect 2026-10-10).
//
// THE PLATE'S GROW (architect 2026-10-31): `waveform_grow` FOLLOWS
// last_project, the first display key — a permanent key, the canvas's one
// scaling concession (device_config.h's head).
//
// THE WAVEFORM'S HEIGHT (architect 2026-12-08; its seat the planner's,
// 2026-12-08, his to correct): `waveform_height` FOLLOWS `waveform_grow`,
// the waveform's two keys together.
//
// THE PALETTE AND THE BEAT (architect 2026-12-04): `palette` and then
// `frame_beat` FOLLOW the waveform's keys, the display keys together.
//
// THE STICKY LAMPS (architect 2026-11-24): `lit_lamps` FOLLOWS the display
// keys, the last.
constexpr const char* kDeviceConfigKeys[] = {
    "projects_repo",
    "projects_path",
    "last_project",
    "waveform_grow",
    "waveform_height",
    "palette",
    "frame_beat",
    "lit_lamps",
};
// THE REQUIRED KEYS: every key of the writer's order (no key is optional,
// 2026-10-26).
constexpr std::span<const char* const> kDeviceConfigRequiredKeys(
    kDeviceConfigKeys);
} // namespace

// The sticky lamps' canonical spelling (2026-11-24; the grammar's words at
// parse_lit_lamps, device_config.h): the lit lamps' words in kLitLampWords'
// order, joined by `,`, the empty string with every lamp dark — exactly
// what parse_lit_lamps admits back.
std::string format_lit_lamps(const DeviceLitLamps& lamps) {
    const bool bits[] = {lamps.magnify, lamps.follow, lamps.restrict,
                         lamps.release};
    static_assert(std::size(bits) == std::size(kLitLampWords));
    std::string s;
    for (size_t i = 0; i < std::size(bits); ++i) {
        if (!bits[i]) continue;
        if (!s.empty()) s += ',';
        s += kLitLampWords[i];
    }
    return s;
}

// The plate's grow's canonical spelling (2026-10-31; the grammar's words at
// parse_waveform_grow's head, device_config.h): the quarters as the shortest
// exact decimal — the integer part, then the fraction in hundredths with
// its trailing zero cut, and no fraction at a whole number. Every quarter is
// exact in two decimals (n/4 = 25n/100), so nothing rounds.
std::string format_waveform_grow(int quarters) {
    char buf[32];
    const int whole = quarters / 4;
    const int hundredths = (quarters % 4) * 25;
    if (hundredths == 0) {
        std::snprintf(buf, sizeof(buf), "%d", whole);
    } else {
        std::snprintf(buf, sizeof(buf), "%d.%02d", whole, hundredths);
        std::string s(buf);
        while (s.back() == '0') s.pop_back();
        return s;
    }
    return std::string(buf);
}

std::filesystem::path device_config_path() {
    // XDG_CONFIG_HOME AND NOTHING ELSE (architect 2026-10-30: the tablet is
    // the one platform), the render cache's own shape (RenderCache::init,
    // render_cache.cpp) one variable over. android_main sets it before
    // gui_main runs, so an unset variable is a program fault: the empty
    // answer, which the reader refuses at startup with one line.
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (!xdg || !xdg[0]) return {};
    return device_config_path_in(xdg);
}

std::filesystem::path device_config_path_in(
        const std::filesystem::path& config_home) {
    return config_home / "warptempo_gui" / "config";
}

std::string format_device_config_text(const DeviceConfig& cfg) {
    std::string s;
    for (const char* key : kDeviceConfigKeys) {
        // EVERY KEY WRITES ITS LINE (architect 2026-10-14: every key is
        // required and always named).
        s += key;
        s += '=';
        const std::string_view k(key);
        // The arms are in the emitted order above, so this reads as the file
        // reads.
        if (k == "projects_repo") {
            // Free text, verbatim; blank is legal and never matches a remote.
            s += cfg.projects_repo;
        } else if (k == "projects_path") {
            // Verbatim: the reader accepted it as an absolute path, and
            // nothing in the program rewrites it.
            s += cfg.projects_path;
        } else if (k == "last_project") {
            // The folder name verbatim, blank until the first successful open.
            s += cfg.last_project;
        } else if (k == "waveform_grow") {
            // The grow's canonical decimal (format_waveform_grow).
            s += format_waveform_grow(cfg.waveform_grow_quarters);
        } else if (k == "waveform_height") {
            // The height's canonical decimal, 0 filling
            // (format_waveform_height).
            s += format_waveform_height(cfg.waveform_height_dp);
        } else if (k == "palette") {
            // The palette's word (format_palette).
            s += format_palette(cfg.palette);
        } else if (k == "frame_beat") {
            // The beat's word (format_frame_beat).
            s += format_frame_beat(cfg.frame_beat);
        } else if (k == "lit_lamps") {
            // The lit lamps' words in the canonical order, empty with every
            // lamp dark (format_lit_lamps).
            s += format_lit_lamps(cfg.lit_lamps);
        }
        s += '\n';
    }
    return s;
}

namespace {
// THE ONE BODY under both readers (read_device_config, the file;
// parse_device_config_text, the shipped defaults' bytes, 2026-11-09): the
// shared scanner and this file's per-key grammar over one stream, so the
// defaults file and a config are judged by the same words.
std::expected<DeviceConfig, std::string> read_device_config_stream(
        std::istream& f) {
    DeviceConfig out;

    auto scan = warptempo_settings::scan_key_value_file(
        f, [&out](int ln, const std::string& key, const std::string& value)
                  -> std::expected<void, std::string> {
        using warptempo_settings::bad_value;

        // The arms are in the writer's order (kDeviceConfigKeys above); the
        // scanner hands them over in the FILE's order, which is nobody's
        // business but the file's.
        if (key == "projects_repo") {
            // Free text, taken verbatim in UTF-8 under the one grammar in the
            // header (is_projects_repo: no line separator, the format's own
            // limit, and nothing about hosts or paths — the GitHub recheck
            // judges the value against the clone's `origin`). An empty value
            // is legal and simply never matches, disabling the feature. (The
            // arm moved here verbatim from the sidecar schema, architect
            // approval 2026-08-27; the predicate joined 2026-09-02 with the
            // settings editor's three device-key arms.)
            if (!is_projects_repo(value)) {
                return bad_value(ln, key, value, kProjectsRepoGrammarReason);
            }
            out.projects_repo = value;
            return {};
        }
        if (key == "projects_path") {
            // Absolute, under the shared path-value grammar — the one owner
            // in the header, whose reason is spelled there too (it names the
            // edge rule, for the reason said beside it); existence is
            // startup's question, not this reader's.
            if (!is_projects_path(value)) {
                return bad_value(ln, key, value, kProjectsPathGrammarReason);
            }
            out.projects_path = value;
            return {};
        }
        if (key == "last_project") {
            // Empty, or one path component — the grammar and the reason a
            // separator is adversarial are at is_last_project_name.
            if (!is_last_project_name(value)) {
                return bad_value(ln, key, value,
                    "must be one folder name, not a path");
            }
            out.last_project = value;
            return {};
        }
        // No key names a color: every canvas color is a role of the theme
        // (gui_theme.h), `palette` below naming which palette fills them.
        // THE PLATE'S GROW (2026-10-31, a permanent key): under its one
        // grammar owner (parse_waveform_grow, device_config.h), required
        // like every key; any other spelling the launch's hard fail.
        if (key == "waveform_grow") {
            const std::optional<int> quarters = parse_waveform_grow(value);
            if (!quarters) {
                return bad_value(ln, key, value, kWaveformGrowGrammarReason);
            }
            out.waveform_grow_quarters = *quarters;
            return {};
        }
        // THE WAVEFORM'S HEIGHT (2026-12-08): under its one grammar owner
        // (parse_waveform_height, device_config.h), required like every
        // key; any other spelling the launch's hard fail.
        if (key == "waveform_height") {
            const std::optional<int> dp = parse_waveform_height(value);
            if (!dp) {
                return bad_value(ln, key, value, kWaveformHeightGrammarReason);
            }
            out.waveform_height_dp = *dp;
            return {};
        }
        // THE PALETTE (2026-12-04, a permanent key): under its one grammar
        // owner (parse_palette, device_config.h), required like every key;
        // any other word the launch's hard fail.
        if (key == "palette") {
            const std::optional<DevicePalette> palette = parse_palette(value);
            if (!palette) {
                return bad_value(ln, key, value, kPaletteGrammarReason);
            }
            out.palette = *palette;
            return {};
        }
        // THE BEAT (2026-12-04, a permanent key): under its one grammar
        // owner (parse_frame_beat, device_config.h), required like every
        // key; any other word the launch's hard fail.
        if (key == "frame_beat") {
            const std::optional<int> beat = parse_frame_beat(value);
            if (!beat) {
                return bad_value(ln, key, value, kFrameBeatGrammarReason);
            }
            out.frame_beat = *beat;
            return {};
        }
        // THE STICKY LAMPS (2026-11-24, a permanent key): under their one
        // grammar owner (parse_lit_lamps, device_config.h), required like
        // every key; any other spelling the launch's hard fail.
        if (key == "lit_lamps") {
            const std::optional<DeviceLitLamps> lamps = parse_lit_lamps(value);
            if (!lamps) {
                return bad_value(ln, key, value, kLitLampsGrammarReason);
            }
            out.lit_lamps = *lamps;
            return {};
        }
        return warptempo_parse::prefix_line_error(
            ln, "unknown key '" + key + "'");
    }, kDeviceConfigRequiredKeys);
    if (!scan) return std::unexpected(std::move(scan.error()));
    return out;
}
} // namespace

std::expected<DeviceConfig, std::string> read_device_config(
        const std::filesystem::path& path, std::string& bytes) {
    // ONE READ (2026-11-24): the file's bytes land in `bytes` and the very
    // bytes the startup's canonical compare judges are the ones judged here
    // (load_device_config). A read that fails partway is the scanner's own
    // refusal word, kept.
    std::ifstream f(path);
    if (!f) {
        return std::unexpected("could not open '" + path.string() + "'");
    }
    bytes.assign(std::istreambuf_iterator<char>(f),
                 std::istreambuf_iterator<char>());
    if (f.bad()) {
        return std::unexpected(std::string("i/o read error"));
    }
    return parse_device_config_text(bytes);
}

std::expected<DeviceConfig, std::string> parse_device_config_text(
        const std::string& text) {
    std::istringstream in(text);
    return read_device_config_stream(in);
}

std::optional<GuiFailure> write_device_config(const DeviceConfig& cfg) {
    // THE TWO CLAUSES ARE COMPOSED HERE (GuiFailure, failure.h — 2026-09-02,
    // the two-clause rule applied to this writer when the settings
    // editor's device-key arms began carding its failure): the diagnostic
    // carries the full path and the system's words where a call gave any,
    // the display names the file the basename rule's way — `config`, the one
    // file this program writes outside a project — and the same tag opens
    // both. Nothing is printed here; the caller owns its surfaces.
    static constexpr std::string_view kTag =
        "Device config write failed: could not write ";
    const std::filesystem::path path = device_config_path();
    if (path.empty()) {
        // Unreachable after a startup that read the config through the same
        // resolver — the environment does not change under the process — and
        // kept as the belt it always was, with no path to name.
        return plain_failure(
            "Device config write failed: no config home (XDG_CONFIG_HOME "
            "is not set)");
    }
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
        return path_failure(kTag, path, path.filename().string(),
                            ": " + ec.message());
    }
    // The same atomic writer the sidecars use (tmp + fsync + rename), so a
    // crash mid-write cannot leave a torn file that refuses the next startup.
    // It reports by its bool alone, so this arm has no system words to
    // append — the save's own three arms are in the same position.
    if (!atomic_write_string_to_path(path.string(),
                                     format_device_config_text(cfg))) {
        return path_failure(kTag, path, path.filename().string(), "");
    }
    return std::nullopt;
}

std::expected<DeviceConfig, std::string> load_device_config(
        const DeviceConfig& first_run_template) {
    const std::filesystem::path path = device_config_path();
    if (path.empty()) {
        return std::unexpected(
            std::string("no config home: XDG_CONFIG_HOME is not set"));
    }

    // A FAILED STAT READS AS ABSENCE HERE, AND THAT IS ACCEPTED ADVERSARIAL
    // (recorded 2026-09-02): `exists` answers
    // false both when the file is not there and when the query itself failed
    // (an unreadable config directory, say), and this arm then goes on to
    // stamp the template — the opposite of `sidecar_present`'s rule one layer
    // up, which treats a failed stat as its own refusal. It is harmless in
    // practice: whatever broke the stat breaks the write on the next line,
    // and startup refuses there with the system's words. Not worth a second
    // error road on a path only a broken config home reaches.
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) {
            return std::unexpected("could not create '" +
                                   path.parent_path().string() + "': " +
                                   ec.message());
        }
        // FIRST RUN: stamp the backend's template — the shipped defaults
        // file's values, already through this reader once
        // (parse_device_config_text, GuiPlatform::device_config_defaults) —
        // and then read it back like any other file, so the very first
        // session takes exactly the path every later one does — there is no
        // "apply the template directly" shortcut that could drift from what
        // the reader accepts.
        if (!atomic_write_string_to_path(
                path.string(), format_device_config_text(first_run_template))) {
            return std::unexpected("could not create '" + path.string() + "'");
        }
        std::fprintf(stderr,
            "warptempo_gui: Device config created: %s\n",
            path.string().c_str());
    }

    std::string bytes;
    auto cfg = read_device_config(path, bytes);
    if (!cfg) {
        return std::unexpected("invalid device config in '" + path.string() +
                               "': " + cfg.error());
    }

    // THE CANONICAL REWRITE (architect 2026-11-24; the rule at the
    // declaration, device_config.h's STARTUP): the file as read, unless it is
    // byte for byte the writer's text for the config just read, is written
    // once through the config's own writer. Advisory: a failure is one
    // stderr line and the launch goes on with the config as read.
    if (bytes != format_device_config_text(*cfg)) {
        if (auto failure = write_device_config(*cfg)) {
            std::fprintf(stderr, "warptempo_gui: %s\n",
                         failure->diagnostic.c_str());
        } else {
            std::fprintf(stderr,
                "warptempo_gui: Device config rewritten in the writer's "
                "order: %s\n",
                path.string().c_str());
        }
    }
    return *cfg;
}
