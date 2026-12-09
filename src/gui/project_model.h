#pragma once

#include "device_config.h"
#include "sidecar_set.h"     // the sidecar list and its one composition,
                             // parser-domain

#include <cstddef>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// THE PROJECT MODEL (architect 2026-08-27; the names 2026-12-09): A PROJECT
// IS A FOLDER DIRECTLY UNDER THE PROJECTS PATH, one level deep, and THE
// FOLDER'S NAME IS THE PIECE'S IDENTITY ("550 - 1"), on the tablet and on
// GitHub: the project's name on every surface, and what the history view
// follows (history_diff.h's head). `projects_path` is a DEVICE CONFIG key
// (device_config.h) — the app's external files dir's `projects/`, which is
// its own clone's `projects/`, the clone's root being that dir (placed by
// scripts/warptempo_setup, filled by the pull, by a dropped WAV
// (file_drop.h's head) and by the setup script's audio) — and this file owns
// the three questions the model asks of a filesystem and nothing else: what
// a folder's SOURCE is, which
// folders there are, and which one the program opens at startup — and its
// two writes, a project's removal (remove_project_folder) and its rename
// (rename_project_folder, architect 2026-12-09). It creates
// nothing and reads no sidecar's CONTENT; the strict readers are the loaders'
// (file_loader.{h,cpp} and the frozen parser behind it).
//
// THE THREE RULES OF THE NAMES (architect 2026-12-09: "I think it would be
// good to keep the original name of the original source file, just so that
// there's no confusion ever at any point. But since ... each project can have
// one settings file, only one warp markers, one phase reset markers, etc., we
// could give it just a generic name. It could even just be .settings. ... So
// the settings files is just .settings in the folder. The warp markers files
// is just .warp markers in that folder. No space, of course. All
// lowercase."):
//
// THE SOURCE IS THE FOLDER'S ONE WAV. The root holds EXACTLY ONE regular file
// whose name ends in `.wav` with something before it, and that file is the
// source UNDER WHATEVER NAME IT HAS: the audio keeps its own file name, and
// nothing renames it (a dropped file is placed under the name it was offered
// with, file_drop.h's head). No wav refuses, "No wav in '<name>'"; more than
// one refuses, "Several wavs in '<name>'", the model having no way to say
// which is the source.
//
// THE SIDECARS ARE THE THREE FIXED NAMES, `.warpmarkers`,
// `.phaseresetmarkers` and `.settings` IN THE PROJECT'S FOLDER: no stem, one
// project, one set (kSidecarExtensions, sidecar_set.h, each the whole file
// name under the empty stem: kProjectSidecarStem and project_sidecar_path
// below, the one composition every road of a project's set goes through). A
// folder with one wav and NONE of the three is a NEW project: that wav is the
// source, and the first open writes the three templates beside it. Whether
// ALL THREE stand is the loaders' all-or-nothing question
// (sidecar_set_presence, settings_io.h), not this model's.
//
// A FILE IN THE ROOT THAT CARRIES A SIDECAR'S NAME UNDER A STEM IS A FILE OUT
// OF PLACE AND THE FOLDER IS REFUSED: `<anything>.warpmarkers`,
// `<anything>.phaseresetmarkers`, `<anything>.settings`, the stem non-empty,
// refuses with "Move '<file>' out of the project folder". The product writes
// no such file in a project's root (a batch cell's stemmed set lies in
// `tmp/`, renders_dir.h), so it is a hand's, and the refusal is what keeps a
// folder of stemmed sidecars from opening as a new project beside its own
// markers.
//
// EVERYTHING ELSE IN THE ROOT IS UNREAD: the peaks cache beside the wav
// (below), and any other file. The folder is what names the piece, and its
// final render too (render_output_stem, render_output_naming.h; architect
// approval 2026-12-09: "the tablet should just use the folder name as the
// render output name"). These
// refusals are the adversarial class at the PROJECT boundary, one above the
// sidecar load and no duplicate of it: the program makes none of these
// states, so each is a hand's, refused first error only; the
// unwalkable-folder and failed-status arms are IO.
//
// WHAT DERIVES FROM WHAT: the project's name, the three sidecars' paths,
// the committed paths of its history and its final render's name,
// `<archive>/<folder>.wav` (render_output_stem), from THE FOLDER; and from
// THE WAV'S OWN STEM one thing alone — the peaks cache, ONE FILE
// `<stem>.peaks` beside the wav (cache_path_for, audio.cpp).
//
// A SECOND WAV IN THE ROOT IS A HAND'S. The product's outputs have two homes
// and neither is the project root: the final render in THE ARCHIVE beside the
// projects folder (named by the parser's render_output_naming.h) and the
// batch cells in the project's `tmp/` (named by renders_dir.h, whose head
// says what the product writes and where). So a root with two wavs is a
// folder a hand filled, and the model cannot say which of the two is out of
// place: it names neither, and the folder is not opened until one wav stands
// alone — the archive is no parking place for the other, holding the final
// renders alone.
// THE SOURCE RULE NEVER SEES A DIRECTORY, BY CONSTRUCTION: the walk below
// reads regular files only, so every directory a project folder holds —
// `tmp/`, `score/`, `trim/` (the trim presets' file,
// trim_presets_file.h, 2026-10-28), `score.incoming/` (a dropped score's
// unpack, score_zip.h, 2026-12-08) — can never be a candidate and none needs
// an exclusion rule of its own; the archive is not in a project folder at all.
//
// A PROJECT'S NAME MUST BE ONE THE DEVICE CONFIG CAN CARRY. Validity is folder
// SHAPE (above) AND a config-nameable NAME: every successful open writes the
// folder's name into `last_project` (main.cpp), and that key's grammar is
// strict on the way back in, so a folder the grammar refuses would open once
// and make the NEXT launch fatal on a file only the program writes. The rule
// therefore lives at the MEMBERSHIP rather than at each opening road:
// enumerate_project_names below yields only names is_last_project_name
// (device_config.h) accepts, so the startup fallback and the Open project
// picker inherit it. The remembered road needs no test: the config reader
// already refused a name that fails the grammar.
//
// THE NAMES COMPARE EXACTLY, lowercase `.wav` and the three sidecar spellings
// as written: the product's own writers and the projects repository's
// committed pieces name every file this way, so a `.WAV` is simply not a source, and no case folding or
// other leniency is offered — strict knowledge required, no fallbacks.
//
// WHAT THE MODEL ANSWERS BY ITSELF: which render to print is the final
// render in the archive (batches are auditions);
// there is no recents list — `last_project`
// plus a dozen folder names is the whole of it; the picker's candidates are
// built when it opens and never kept fresh; source versus render is the
// root's one wav versus the outputs' two homes; and how the tablet knows the
// current project is that the app remembers it (`last_project`).

// A PROJECT'S SIDECAR STEM IS THE EMPTY ONE (the head's THE SIDECARS ARE THE
// THREE FIXED NAMES; architect 2026-12-09), THE ONE SPELLING OF IT: under it
// the parser's one composition, `parent / (stem + extension)` (sidecar_path,
// sidecar_set.h), composes the fixed names, and its required-file preflight
// asks them (sidecar_set_presence, settings_io.h). A BATCH CELL'S SET IS NOT
// THIS ONE: many cells share one `tmp/<N>_<tag>/` folder, so each keeps its
// cell's basename as its stem (renders_dir.h's head).
inline constexpr const char* kProjectSidecarStem = "";

// The i-th sidecar's FILE NAME in a project's folder (`.warpmarkers`,
// `.phaseresetmarkers`, `.settings`), `i` one of sidecar_set.h's named
// indices.
inline std::string project_sidecar_name(std::size_t i) {
    return std::string(kProjectSidecarStem) + kSidecarExtensions[i];
}

// The i-th sidecar's PATH in the project folder `folder`. THE ONE COMPOSITION
// OF A PROJECT'S SIDECAR PATH ON DISK: the loaders', the dry run's and the
// history staging's roads all name the set through it.
inline std::filesystem::path project_sidecar_path(
        const std::filesystem::path& folder, std::size_t i) {
    return sidecar_path(folder, kProjectSidecarStem, i);
}

// A resolved project: the folder's NAME (the project's name), the folder
// itself, and the SOURCE wav's full path — everything gui_main reads.
struct GuiProjectSource {
    std::string           name;
    std::filesystem::path folder;
    std::filesystem::path source;
};

// THE SOURCE OF ONE FOLDER, by the rule at the head of this file, or the one
// sentence that says why the folder is not a project (proper capitalization,
// no trailing period — a notification card and the terminal both print it
// verbatim). EVERY ONE OF THOSE SENTENCES NAMES THE FOLDER BY ITS NAME AND A
// FILE BY ITS BASENAME, never the projects path: they are one line on a card
// that clips, and the leading path is the one part the reader already knows
// (the basename rule, failure.h; the loaders' own composer for a file
// under a project is shown_project_path, device_config.h). The directory is
// walked ONCE (std::filesystem::directory_iterator,
// regular files only); a folder that cannot be walked refuses with the
// system's own words. Never creates anything; never reads a file's bytes.
std::expected<GuiProjectSource, std::string> resolve_project(
    const std::filesystem::path& folder);

// EVERY DIRECTORY DIRECTLY UNDER `projects_path` WHOSE NAME THE DEVICE CONFIG
// CAN CARRY, BY NAME, in NATURAL ORDER — a digit run by its number, the
// letters case-blind, ties in plain byte order (architect 2026-11-27;
// project_name_before, project_model.cpp, the rule's one statement) — the
// ONE order of the project names, so the startup fallback's "first valid
// project" and the Open project picker's row walk agree on what "first"
// means. THE NAME GRAMMAR IS THE ONE MEMBERSHIP TEST HERE
// (is_last_project_name, device_config.h — see the head of this file); folder
// SHAPE is not asked, because shape is asked where a name is CHOSEN
// (resolve_project). A missing or unreadable `projects_path` answers EMPTY:
// startup refuses such a folder before it asks (startup_source below), and
// in a running session the Projects page then lists nothing.
std::vector<std::string> enumerate_project_names(
    const std::filesystem::path& projects_path);

// THE PRODUCT'S ONE NAME ORDER: true where `a` sorts before `b` in the
// natural order (THE RULE at project_model.cpp's head: a digit run by its
// number, the letters case-blind, ties in plain byte order). TWO READERS,
// the two lists the product orders by name: the projects'
// (enumerate_project_names above, so the Projects page's rows) and the
// render player's archive (GuiRendersDir::enumerate_archive_renders,
// renders_dir.h; architect 2026-12-08, the archive's list by name), so a
// piece's final render stands where its project stands.
bool project_name_before(std::string_view a, std::string_view b);

// WHAT THE PROGRAM OPENS AT STARTUP, one road (the tablet has no command
// line):
// `last_project`, when it is non-empty and resolves; otherwise the FIRST
// folder in enumerate_project_names order that resolves; AND WITH NONE,
// NOTHING: the answer is the empty optional and the program starts with no
// project, its main page standing with a blank canvas (architect 2026-12-09:
// "I think the program should open without any audio files. It should allow
// no loaded project as a valid state"; no_project_at_rest, app_state.h,
// states what lives there). THAT IS THE EMPTY TABLET, a projects folder that
// stands and holds no valid project, and its first project arrives by a
// dropped WAV (file_drop.h's head) or by the setup script. A `last_project`
// naming a folder that
// is gone or invalid is the LOAD-LENIENT class and falls through SILENTLY:
// the program wrote the name, and the user removing or breaking the folder
// afterwards is a state ordinary use produces, not a hand edit of a
// program-written file; the key keeps the word it holds until the next
// successful open writes one (main.cpp).
//
// THE ONE REFUSAL IS A PROJECTS FOLDER THAT IS NOT THERE TO LIST: a
// `projects_path` that names no folder, or one this process cannot read,
// answers the error — "No projects folder at <projects_path>" or "Cannot
// read the projects folder <projects_path>", each with the system's words —
// which the caller prints as its blunt terminal line and exits 1 on. The
// device config's grammar judges the key's spelling alone (device_config.h's
// path grammar: existence is no grammar question), so here is where a config
// that names no usable folder is refused: with no folder nothing can be
// listed and no dropped file placed, and that is not the state of a tablet
// with no project. NO PICKER STANDS AT STARTUP in either case: the picker is
// Open Project, a page over the main page.
std::expected<std::optional<GuiProjectSource>, std::string> startup_source(
    const DeviceConfig& config);

// THE PROJECT'S REMOVAL, THE MODEL'S FIRST WRITE (architect 2026-12-08:
// "delete I guess should also be an act on the projects page"): the folder
// `<projects_path>/<name>` removed WHOLE — the source, the sidecars, the
// peaks cache, `tmp/` with its batch renders, `trim/`, `score/` and whatever
// else stands in it (a link at the name removed as a link, its target
// untouched); the piece's final render stays in the archive, which lies
// outside the folder (architect 2026-12-08: a project's Delete leaves its
// final render; renders_dir.h's head) — for a
// `name` the membership can carry (project_name_refusal, device_config.h),
// any other refused before anything is touched. TWO CALLERS, one per case:
// the projects page's delete of a project that is not open, on the GUI
// thread (GuiInputHandler::confirm_project_delete), and of THE OPEN ONE,
// between two sessions (gui_main's loop). THE TABLET'S OWN: nothing is
// staged or committed, so GitHub keeps the piece (the act's owner says
// what follows). Answers the failure's stderr clause (the full path and the
// system's words; a removal that fails mid-way may leave part of the folder
// standing), nullopt on success.
std::optional<std::string> remove_project_folder(
    const std::filesystem::path& projects_path, const std::string& name);

// THE PROJECT'S RENAME, THE MODEL'S SECOND WRITE (architect 2026-12-09: "yes,
// build rename, similar to presets rename. nothing fancy, reject if name
// already exists"; "the simple version"): the folder `<projects_path>/<from>`
// renamed to `<projects_path>/<to>` WHOLE, by the storage's own rename,
// everything in it carried along — the source under its own file name, the
// sidecars, the peaks cache, `tmp/`, `trim/`, `score/` — and nothing outside
// it touched: the piece's final render in the archive keeps its old name
// (`<archive>/<from>.wav` and its fingerprint; renders_dir.h's head). BOTH
// NAMES the membership can carry (project_name_refusal, device_config.h),
// either refused before anything is touched. THE CALLER HAS ASKED THE
// STORAGE that nothing stands at `to` (GuiInputHandler::
// commit_project_rename). TWO CALLERS, one per case: the
// projects page's rename of a project that is not open, on the GUI thread
// (commit_project_rename), and of THE OPEN ONE, between two sessions
// (gui_main's loop). THE TABLET'S OWN, as the removal is: nothing is staged
// or committed, so GitHub keeps the piece under its old name and its
// history; the renamed folder's walk starts over at its next commit
// (continuity rides the folder, resolve_history_walk_header,
// history_diff.h). Answers the failure's stderr clause (the two full paths
// and the system's words), nullopt on success.
std::optional<std::string> rename_project_folder(
    const std::filesystem::path& projects_path, const std::string& from,
    const std::string& to);
