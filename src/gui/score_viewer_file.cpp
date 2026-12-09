#include "score_viewer_file.h"

#include "app_state.h"
#include "score_pages.h"      // score_folder_of
#include "settings_io.h"      // atomic_write_string_to_path

#include "frame_format.h"     // parse_authored_frame / format_authored_frame
#include "parse_text_util.h"  // warptempo_parse::prefix_line_error
#include "settings_file.h"    // warptempo_settings::scan_key_value_file, bad_value

#include <cstdio>
#include <fstream>
#include <string>
#include <system_error>

std::filesystem::path score_viewer_file_path(
        const std::filesystem::path& project_folder) {
    return score_folder_of(project_folder) / "viewer.txt";
}

std::filesystem::path score_viewer_project_folder(const AppState& app) {
    std::filesystem::path folder =
        std::filesystem::path(app.source_audio_path).parent_path();
    if (folder.empty()) folder = std::filesystem::path(".");
    return folder;
}

std::optional<std::expected<int64_t, std::string>>
validate_score_viewer_value(const std::string& key, const std::string& value) {
    using R = std::expected<int64_t, std::string>;
    if (key == "score_first_page" || key == "score_last_page" ||
        key == "tab_a_score_position" || key == "tab_b_score_position") {
        int64_t v = 0;
        if (!parse_authored_frame(value, v))
            return R(std::unexpected(std::string("must be a non-negative integer")));
        return R(v);
    }
    return std::nullopt;
}

GuiScoreViewerFile read_score_viewer_file(
        const std::filesystem::path& project_folder) {
    const std::filesystem::path path = score_viewer_file_path(project_folder);
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return GuiScoreViewerFile{};

    GuiScoreViewerFile out;
    const auto parsed = [&]() -> std::expected<void, std::string> {
        std::ifstream f(path, std::ios::binary);
        if (!f) return std::unexpected(std::string("could not open it"));
        auto scan = warptempo_settings::scan_key_value_file(
            f, [&out](int ln, const std::string& key, const std::string& value)
                      -> std::expected<void, std::string> {
            auto v = validate_score_viewer_value(key, value);
            if (!v) {
                return warptempo_parse::prefix_line_error(
                    ln, "unknown key '" + key + "'");
            }
            if (!*v)
                return warptempo_settings::bad_value(ln, key, value,
                                                     v->error());
            if (key == "score_first_page")      out.first_page     = **v;
            else if (key == "score_last_page")  out.last_page      = **v;
            else if (key == "tab_a_score_position")
                out.tab_a_position = **v;
            else
                out.tab_b_position = **v;
            return {};
        }, kScoreViewerFileKeys);
        if (!scan) return scan;
        if (score_range_crossed(out.first_page, out.last_page)) {
            return std::unexpected(
                "score_first_page " + std::to_string(out.first_page) +
                " is past score_last_page " + std::to_string(out.last_page));
        }
        return {};
    }();
    if (!parsed) {
        std::fprintf(stderr,
            "warptempo_gui: Ignored the score viewer's file '%s': %s; "
            "its defaults stand\n",
            path.string().c_str(), parsed.error().c_str());
        return GuiScoreViewerFile{};
    }
    return out;
}

GuiScoreViewerFile score_viewer_file_of(const AppState& app) {
    GuiScoreViewerFile f;
    f.first_page     = app.score_first_page;
    f.last_page      = app.score_last_page;
    f.tab_a_position = app.tab_a.score_position;
    f.tab_b_position = app.tab_b.score_position;
    return f;
}

std::optional<std::string> score_viewer_file_value(const GuiScoreViewerFile& f,
                                                   const std::string&        key) {
    if (key == "score_first_page")     return format_authored_frame(f.first_page);
    if (key == "score_last_page")      return format_authored_frame(f.last_page);
    if (key == "tab_a_score_position") return format_authored_frame(f.tab_a_position);
    if (key == "tab_b_score_position") return format_authored_frame(f.tab_b_position);
    return std::nullopt;
}

void write_score_viewer_file(const AppState& app) {
    const GuiScoreViewerFile f = score_viewer_file_of(app);
    const std::filesystem::path path =
        score_viewer_file_path(score_viewer_project_folder(app));
    std::string text;
    for (const char* key : kScoreViewerFileKeys) {
        text += key;
        text += '=';
        text += *score_viewer_file_value(f, key);
        text += '\n';
    }
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
        std::fprintf(stderr,
            "warptempo_gui: Score viewer's file write failed: could not "
            "create '%s': %s\n",
            path.parent_path().string().c_str(), ec.message().c_str());
        return;
    }
    if (!atomic_write_string_to_path(path.string(), text)) {
        std::fprintf(stderr,
            "warptempo_gui: Score viewer's file write failed: could not "
            "write '%s'\n",
            path.string().c_str());
    }
}
