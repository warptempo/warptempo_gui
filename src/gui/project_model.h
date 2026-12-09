#pragma once

#include "device_config.h"

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// THE PROJECT MODEL (architect 2026-08-27): A PROJECT IS A FOLDER DIRECTLY
// UNDER THE PROJECTS PATH, one level deep, and the folder's NAME is the
// project's name ("550 - 1"). `projects_path` is a DEVICE CONFIG key
// (device_config.h) — the app's external files dir's `projects/`, which is
// its own clone's `projects/`, the clone's root being that dir (placed by
// scripts/warptempo_setup, filled by the pull, by a dropped WAV
// (file_drop.h's head) and by the setup script's audio) — and this file owns
// the three questions the model asks of a filesystem and nothing else: what
// a folder's SOURCE is, which
// folders there are, and which one the program opens at startup — and its
// one write, a project's removal (remove_project_folder). It creates
// nothing and reads no sidecar's CONTENT; the strict readers are the loaders'
// (file_loader.{h,cpp} and the frozen parser behind it).
//
// THE SOURCE IS DEFINED BY THE SIDECAR, AND BY NOTHING ELSE. A folder that
// carries any of the three sidecars — `<stem>.warpmarkers`,
// `<stem>.phaseresetmarkers`, `<stem>.settings` (kSidecarExtensions,
// sidecar_set.h) — names its source by that stem, and `<stem>.wav` must exist;
// whether it carries ALL THREE is the loaders' question
// (sidecar_set_presence, settings_io.h), not this model's, and any other file
// beside the source is unrecognized and unread on every road. A folder with NO
// sidecar at all is a NEW project iff it holds EXACTLY ONE `.wav`: that wav is
// the source, and the first open writes the template sidecars beside it.
// Every other state is INVALID and says why, one sentence each: more than one sidecar
// stem, the whole sorted set named so the words do not depend on the walk's
// order; no wav for the sidecar's stem; several wavs and no sidecar; no wav at
// all. The settings `title=` is never consulted — a title names the RENDER, and
// the sidecar stem is what names the piece. These refusals are the adversarial
// class at the PROJECT boundary, one above the sidecar load and no duplicate of
// it: the program makes none of these states, so each is a hand's, refused
// first error only; the unwalkable-folder and failed-status arms are IO.
//
// A WAV IN THE ROOT THAT IS NOT THE SOURCE IS A FILE OUT OF PLACE. The
// product's outputs have two homes and neither is the project root: the final
// render in THE ARCHIVE beside the projects folder (named by the parser's
// render_output_naming.h because both products write it) and the batch cells
// in the project's `tmp/` (named by renders_dir.h, whose head says what the
// product writes and where). So a second wav beside the source is a hand's,
// and the refusal names the file to move rather than guessing where it
// belongs: "Move '<name>.wav' out of the project folder" — the archive is no
// parking place for it, holding the final renders alone. The folder is not
// opened until it is done.
// THE SOURCE RULE NEVER SEES A DIRECTORY, BY CONSTRUCTION: the walk below
// reads regular files only, so every directory a project folder holds —
// `tmp/`, `peaks/`, `score/`, `trim/` (the trim presets' file,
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
// EXTENSIONS COMPARE EXACTLY, lowercase `.wav` and the three sidecar spellings
// as written: the product's own writers and the projects repository's
// committed pieces name every file this way, so a `.WAV` is simply not a source, and no case folding or
// other leniency is offered — strict knowledge required, no fallbacks.
//
// WHAT THE MODEL ANSWERS BY ITSELF: which render to print is the final
// render in the archive (batches are auditions);
// there is no recents list — `last_project`
// plus a dozen folder names is the whole of it; the picker's candidates are
// built when it opens and never kept fresh; source versus render is the
// sidecar stem versus the outputs' two homes; and how the tablet knows the
// current project is that the app remembers it (`last_project`).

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
// (resolve_project). A missing or unreadable `projects_path` answers EMPTY,
// and the caller's "no project under <projects_path>" is the whole diagnostic.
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
// folder in enumerate_project_names order that resolves; and with none, the
// error "No project under <projects_path>", which the caller prints as its
// blunt terminal line and exits 1 on. A `last_project` naming a folder that
// is gone or invalid is the LOAD-LENIENT class and falls through SILENTLY:
// the program wrote the name, and the user removing or breaking the folder
// afterwards is a state ordinary use produces, not a hand edit of a
// program-written file.
//
// The app always has a project open: there is no empty state and no picker
// at startup — the picker is Open Project, an overlay over a running project.
std::expected<GuiProjectSource, std::string> startup_source(
    const DeviceConfig& config);

// THE PROJECT'S REMOVAL, THE MODEL'S ONE WRITE (architect 2026-12-08: "delete
// I guess should also be an act on the projects page"): the folder
// `<projects_path>/<name>` removed WHOLE — the source, the sidecars,
// `tmp/` with its batch renders, `peaks/`, `trim/`, `score/` and whatever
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
