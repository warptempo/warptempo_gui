#pragma once

// THE SCORE VIEWER'S FILE (architect 2026-10-26: "score should not be
// load-fatal: other users shouldn't need the exact same file I use") — the
// score's four keys in a GUI-OWNED file the piece's own score folder holds,
// `<project>/score/viewer.txt`, and in no sidecar: the `.settings` schema
// does not know them (settings_file.cpp's key record) and the render reads
// none of this. THE FILE NEVER TRAVELS AND IS NEVER COMMITTED: the projects
// repository ignores `projects/*/score/`, a score's zip (score_zip.h) and the
// setup script carry the pages and the audio and never this file, and the
// tablet makes its own ("not hard to recreate").
//
// NO KEY NAMES THE SCORE'S FOLDER (architect 2026-12-09: "Yes, the score path
// should go. I would then upload a fresh zip to each project"): a project's
// score is its own `score/` folder and nothing else (score_folder_of,
// score_pages.h), and no movement reads another's.
//
// THE GRAMMAR is the device config's shape (device_config.h's head): one
// `key=value` line each, LF, ASCII keys, lexed by the shared scanner
// (warptempo_settings::scan_key_value_file — split at the first '=', no
// blank, comment or whitespace tolerance, no duplicate, every key required),
// THE FOUR ALWAYS WRITTEN in kScoreViewerFileKeys's order:
//   score_first_page=<n>       THE VIEWING RANGE in pages.txt's own 1-based
//   score_last_page=<n>        page numbers, whole non-negative numbers in
//                              the canonical frame spelling
//                              (parse_authored_frame), 0 THE EDGE (first 0
//                              the first page, last 0 the last); both nonzero
//                              and crossed (first > last) is a pair the GUI
//                              never writes (score_range_crossed). A number
//                              past the page count reads: the viewer clamps
//                              at use (score_viewer_range).
//   tab_a_score_position=<f>   EACH TAB'S REMEMBERED POSITION, an audio frame
//   tab_b_score_position=<f>   at the score's own `# rate` (pages.txt), the
//                              canonical frame spelling, display scratch with
//                              no range check (score_page_for_position clamps,
//                              and the viewer's open under the soundtrack):
//                              under the soundtrack THE CURSOR'S FRAME
//                              (architect 2026-10-26, "it remembers
//                              based on frames"), on the page road the shown
//                              page's begin (score_viewer.h's THE REMEMBERED
//                              POSITION)
//
// THE READ'S THREE OUTCOMES, at the project load beside the sidecars
// (read_score_viewer_file, GuiFileLoader::load_file):
//   * ABSENT — the defaults (GuiScoreViewerFile's member defaults): the
//     range 0 / 0, both positions 0. No stderr line (most pieces have no
//     score), and the read creates no file.
//   * PRESENT AND WELL-FORMED — its values.
//   * PRESENT AND MALFORMED (an unknown or missing key, a bad value, a
//     crossed range, an unreadable file) — ONE stderr line naming the file
//     and the first fault, then the ABSENT road. Class 5, advisory: the
//     load goes on, and the next write overwrites the file whole. A FILE
//     STILL CARRYING `score_path=` IS THIS OUTCOME, the unknown key
//     (architect 2026-12-09, the key's departure): no migration and no
//     leniency.
//
// WRITE-THROUGH (write_score_viewer_file): every change of any of the four
// writes the whole file at once — the device config's `last_project` road,
// never the save's — from GuiScoreViewer's page change, START, END and
// RESET, and under the soundtrack its seek, pause, natural end, close and
// page turn under playback (score_viewer.cpp). A dropped score's seat
// writes nothing here (GuiInputHandler::seat_added_score): the range and the
// positions stand as they are. No dirty mark and no undo: the range is the
// trim's class, the positions the playhead's. The `score/` folder is created
// when absent. A failed write is one stderr line and nothing else (class 5).

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>

struct AppState;

// The four keys in the writer's order (the head's list), the shared
// scanner's required set.
inline constexpr const char* kScoreViewerFileKeys[] = {
    "score_first_page",
    "score_last_page",
    "tab_a_score_position",
    "tab_b_score_position",
};

// The whole file, typed, in the writer's order; the member defaults are THE
// ABSENT ROAD (the head's first outcome).
struct GuiScoreViewerFile {
    int64_t     first_page     = 0;
    int64_t     last_page      = 0;
    int64_t     tab_a_position = 0;
    int64_t     tab_b_position = 0;
};

// `<project_folder>/score/viewer.txt`, in the project's score folder
// (score_folder_of, score_pages.h).
std::filesystem::path score_viewer_file_path(
    const std::filesystem::path& project_folder);

// The project folder the live piece's file lives under: the source's own
// folder (`.` for a bare file name, the loader's convention).
std::filesystem::path score_viewer_project_folder(const AppState& app);

// THE READ (the head's three outcomes); the malformed outcome prints its one
// stderr line here and returns the defaults, so the caller has one road.
GuiScoreViewerFile read_score_viewer_file(
    const std::filesystem::path& project_folder);

// THE RANGE'S ONE CROSS-KEY RULE: both bounds named and the first past the
// last. The reader refuses such a file (the malformed outcome); the viewer's
// START and END, the range's one in-app road, grey before it
// (score_viewer_button_enabled).
inline bool score_range_crossed(int64_t first, int64_t last) {
    return first != 0 && last != 0 && first > last;
}

// THE PER-KEY GRAMMAR, the one owner the reader asks for all four (the
// range and the positions are the viewer's own writes, 2026-11-19: no typed
// road): std::nullopt when `key` is none of the four;
// an error carrying the refusal's reason (no line number) when the value is
// out of its grammar; otherwise the number. The crossing rule is cross-key
// and is the caller's (score_range_crossed).
std::optional<std::expected<int64_t, std::string>>
validate_score_viewer_value(const std::string& key, const std::string& value);

// THE LIVE FOUR, typed: the open piece's values as the file would hold them.
GuiScoreViewerFile score_viewer_file_of(const AppState& app);

// ONE KEY'S VALUE IN THE FILE'S SPELLING (the canonical frame spelling,
// format_authored_frame), or std::nullopt for a key that is none of the
// four: THE ONE SPELLING, which the writer reads.
std::optional<std::string> score_viewer_file_value(const GuiScoreViewerFile& f,
                                                   const std::string&        key);

// THE WRITE-THROUGH (the head): the live four, the whole file, atomically
// (tmp + fsync + rename, atomic_write_string_to_path), the `score/` folder
// created first. A failure prints its one stderr line.
void write_score_viewer_file(const AppState& app);
