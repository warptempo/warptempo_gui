#pragma once

// THE SCORE FOLDER'S TABLE AND ITS READER (architect 2026-10-26, the built-in
// page viewer, score_viewer.h): the pages a project's `score_path` names
// (the score viewer's own file, score_viewer_file.h), one row per page with
// its audio-frame range, read once at the project load (file_loader.cpp,
// beside the sidecars) and at a typed `score_path=` commit
// (settings_editor.cpp), never kept fresh otherwise. The folder's
// SOUNDTRACK, audio.wav, is a separate outcome started from the same two
// reads (score_audio.h, through score_viewer.h's score_folder_changed): a
// table without a playable soundtrack is a score all the same.
//
// THE GRAMMAR IS tools/score_extract.py'S, its head comment's "THE GRAMMAR OF
// pages.txt" block the one statement of it; this reader cites it and spells
// no second copy. Read here as it stands there, with two readings of the
// code the tool runs (the code is the authority): the `# src` line's text is
// FREE TEXT to the line's end (the tool writes the video's or the PDF's
// basename verbatim, which may carry any byte a file name does), and a page's
// file name pads its number to max(3, the page count's digits) — `page_name`,
// which pads EVERY page of a run of 1000 or more to four — and is a .jpg
// (page001.jpg, the tool's grayscale JPEG pre-sized to the viewer's box,
// 2026-10-26).
//
// THE THREE OUTCOMES, by the validation doctrine's classes:
//   * NO FOLDER, OR NO READABLE pages.txt IN IT — no score, the SCORE key
//     greys, ONE stderr line naming the path (class 5, advisory: the folder
//     arrives by a score zip's drop (score_zip.h) or the setup script and
//     may lawfully lag the piece that names it). `advisory` carries the
//     line's words.
//   * A pages.txt PRESENT BUT OUT OF THE GRAMMAR — a header the grammar does
//     not name or out of its order, a missing `# rate`, a page line out of
//     grammar, page numbers not 1, 2, 3 …, a begin not under its end, a range
//     overlapping its predecessor, zero pages — or a page's file missing:
//     ALSO NO SCORE AND ONE stderr line at the project load, the SCORE key
//     grey, never a load failure (class 5, architect 2026-10-26 night: "score
//     should not be load-fatal: other users shouldn't need the exact same
//     file I use"). It stays the ERROR ARM, the first error only, because it
//     has a producer that reads it differently from the first outcome: the
//     settings editor's `score_path=` commit REFUSES a malformed folder with
//     these words (its own immediate truth, a courtesy at the typing) where
//     it commits an absent one with a card; the load prints either.
//   * A WELL-FORMED FOLDER — the table, every page's file stat'ed present.
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// ONE PAGE: its range in audio frames at the table's rate, begin inclusive,
// end exclusive (the grammar's own words).
struct GuiScorePage {
    int64_t begin = 0;
    int64_t end   = 0;
};

// THE TABLE. `pages` is never empty for a loaded score (zero pages is the
// grammar's refusal); index i is page number i + 1 — THE VIEWER'S PAGE
// NUMBERS ARE pages.txt's, never the printed ones.
struct GuiScorePages {
    std::filesystem::path     folder;
    int64_t                   rate = 0;
    std::vector<GuiScorePage> pages;

    int count() const { return static_cast<int>(pages.size()); }
    // Page index `i`'s file, the tool's own spelling (page_name).
    std::filesystem::path page_file(int i) const;
};

// PAGE INDEX `i`'S FILE NAME in a table of `count` pages, THE TOOL'S OWN
// SPELLING (tools/score_extract.py's page_name: `page` and the number padded
// to max(3, the count's digits), `.jpg`): page_file's name, and the names the
// score zip's reader asks for (score_zip.h).
std::string score_page_file_name(int i, int count);

// THE GRAMMAR'S READ OF pages.txt'S BYTES (the head's second outcome's
// refusals, first error only, a faulty line named by its number): the table
// with its `folder` empty, the pages' files not asked. ONE READER, TWO
// CALLERS: the folder's read below, which then stats the pages, and the
// score zip's strict read (score_zip.h), which asks its own entries for them
// (architect 2026-12-08: a score dropped as a zip is read by the product's
// own pages.txt reader).
std::expected<GuiScorePages, std::string> parse_score_pages(
    std::string_view bytes);

// THE FOLDER A `score_path` NAMES: the value resolved LEXICALLY against the
// project folder (the source's own folder), `./score` or `../550 - 1/score`
// alike; an empty value names none (an empty path).
std::filesystem::path score_folder_of(const std::filesystem::path& project_folder,
                                      const std::string&           score_path);

// IS THE FOLDER A `score_path` NAMES `folder` ITSELF — by the same lexical
// resolution (score_folder_of) against `folder` made lexically normal, a
// final separator on either side naming the same folder (`./score/` names
// what `./score` names); false for an empty value. ONE CALLER: a dropped
// score's seat asking whether a project's value already names its own
// `score/` and so keeps its spelling (GuiInputHandler::seat_added_score).
bool score_folder_is(const std::filesystem::path& project_folder,
                     const std::string&           score_path,
                     const std::filesystem::path& folder);

// DOES THE FOLDER A `score_path` NAMES LIE IN `folder` — the folder itself or
// anything under it — by the same lexical resolution (score_folder_of)
// against `folder` made lexically normal; false for an empty value. THE ONE
// QUESTION "DID A CHANGE ON DISK REACH THE OPEN PIECE'S SCORE?", asked by
// the two acts that change another project's folder while a piece stands
// open, each then reading the open piece's score again (read_score_table):
// the Projects page's Delete of a project not open, `folder` the project's
// folder (GuiInputHandler::confirm_project_delete), and a dropped score
// swapped into a project not open, `folder` its `score/` (architect
// 2026-12-08: movements 2 to 4 name `../<movement 1>/score`;
// GuiInputHandler::seat_added_score).
bool score_folder_lies_in(const std::filesystem::path& project_folder,
                          const std::string&           score_path,
                          const std::filesystem::path& folder);

// THE READ (the head's three outcomes): the error arm is the malformed
// folder's sentence, naming the fault and, where a line is at fault, its
// number (the load's advisory line, the editor's refusal); an
// engaged table is a score; a disengaged one is no score, `advisory` then
// holding the stderr line's words (the folder or its pages.txt absent or
// unreadable).
struct GuiScoreRead {
    std::optional<GuiScorePages> pages;
    std::string                  advisory;
};
std::expected<GuiScoreRead, std::string> read_score_folder(
    const std::filesystem::path& folder);
