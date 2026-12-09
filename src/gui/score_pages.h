#pragma once

// THE SCORE FOLDER'S TABLE AND ITS READER (architect 2026-10-26, the built-in
// page viewer, score_viewer.h): the pages in a project's OWN `score/` folder
// (score_folder_of below; architect 2026-12-09, no key names another), one
// row per page with its audio-frame range, read at the project load
// (file_loader.cpp, beside the sidecars) and again when a dropped score is
// swapped into the open project's folder (read_score_table's callers,
// file_loader.h), never kept fresh otherwise. The folder's
// SOUNDTRACK, audio.wav, is a separate outcome started from the same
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
//   * NO pages.txt IN THE FOLDER (the folder absent included, a stat that
//     fails read as none) — no score, the SCORE key greys, SILENTLY: most
//     pieces have no score, and nothing names a folder that could lag. AND
//     A pages.txt STANDING BUT UNREADABLE — no score, ONE stderr line naming
//     the path (class 5, advisory). `advisory` carries that line's words,
//     empty for the silent case.
//   * A pages.txt PRESENT BUT OUT OF THE GRAMMAR — a header the grammar does
//     not name or out of its order, a missing `# rate`, a page line out of
//     grammar, page numbers not 1, 2, 3 …, a begin not under its end, a range
//     overlapping its predecessor, zero pages — or a page's file missing:
//     ALSO NO SCORE AND ONE stderr line at the read, the SCORE key
//     grey, never a load failure (class 5, architect 2026-10-26 night: "score
//     should not be load-fatal: other users shouldn't need the exact same
//     file I use"). It is the ERROR ARM, the first error only, its words the
//     fault's (the reader prints them).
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

// A PROJECT'S SCORE FOLDER, THE ONE OWNER: `<project_folder>/score`
// (architect 2026-12-09: "Yes, the score path should go. I would then upload
// a fresh zip to each project" — no key names a score folder, and no
// movement reads another's). Its readers: the score's read
// (read_score_table, file_loader.h), the score viewer's file
// (score_viewer_file_path), a dropped score's swap (score_zip.cpp) and the
// add score list's question whether a project holds a score
// (GuiInputHandler::add_score_pick).
std::filesystem::path score_folder_of(
    const std::filesystem::path& project_folder);

// THE SCORE'S REMOVAL (architect 2026-12-09, the score's Delete): the
// project's score folder (score_folder_of) removed WHOLE — the pages,
// pages.txt, audio.wav, viewer.txt and whatever else stands in it (a link at
// the name removed as a link, its target untouched) — by the one primitive
// the project's own removal takes (remove_project_folder, project_model.h:
// std::filesystem::remove_all, no walker of ours), an absent folder no
// fault. ONE CALLER, GuiScoreViewer::confirm_delete, on the GUI thread as
// the Projects page's Delete removes a project. Answers the failure's
// stderr clause (the full path and the system's words; a removal that fails
// mid-way may leave part of the folder standing), nullopt on success.
std::optional<std::string> remove_score_folder(
    const std::filesystem::path& project_folder);

// THE READ (the head's three outcomes): the error arm is the malformed
// folder's sentence, naming the fault and, where a line is at fault, its
// number (the read's advisory line); an
// engaged table is a score; a disengaged one is no score, `advisory` then
// holding the stderr line's words (a pages.txt standing but unreadable), or
// empty where no pages.txt stands (silent).
struct GuiScoreRead {
    std::optional<GuiScorePages> pages;
    std::string                  advisory;
};
std::expected<GuiScoreRead, std::string> read_score_folder(
    const std::filesystem::path& folder);
