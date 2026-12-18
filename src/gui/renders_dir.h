#pragma once

#include "app_state.h"
#include "failure.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

// WHAT THE PRODUCT WRITES AND WHERE — this head is the one home of it. A
// project folder holds its source (the folder's one wav, under its own
// name), the project's sidecar set (the three fixed names, `.warpmarkers`,
// `.phaseresetmarkers`, `.settings`: project_model.h's head), the peaks cache
// (one file beside the wav, `<the wav's stem>.peaks`) and the
// architect's own local material; everything the product renders lands in one
// of two homes, the project's own `tmp/` and THE ARCHIVE beside the projects
// folder.
//
// THE BATCH FOLDER (architect 2026-08-27), and this file is the one home of
// its name and the composition of its path: `tmp/` in the project folder is
// THE DISPOSABLE BATCH CELLS — the iteration and BPM sweeps, the
// miscellaneous cell and the trim presets' renders,
// `<N>_<tag>/<basename>.wav` with their per-cell sidecar
// sets — A CELL'S SET KEEPS ITS CELL'S BASENAME AS ITS STEM
// (`<basename>.warpmarkers` and its two siblings), many cells sharing one
// folder, where a project's own set is the folder's three fixed names —
// each tag one constant below (THE BATCH FOLDERS' TOKENS). Lowercase
// and named for what they are: scratch, which the `'` load in
// place deletes wholesale (every batch folder, permanently). The batch cells
// are the GUI's alone, which is why their folder is named here; they stay in
// each project's `tmp/` (architect 2026-12-08: "I agree TMP stays put. And
// only the archive is shared").
//
// THE ARCHIVE (architect 2026-12-08) is the PARSER'S —
// kDeliverableFolderName / render_output_directory,
// render_output_naming.h: ONE FLAT FOLDER, `archive`, beside the projects
// folder, EVERY PROJECT'S, holding each piece's final render under its
// project's folder name, `<folder>.wav` with its `.fingerprint` beside it
// (render_output_stem; architect approval 2026-12-09). THE RENDER PLAYER LISTS IT
// as its second list, behind its Archive lamp (GuiRendersDir::
// enumerate_archive_renders below; render_player.h's head), and SHARES a
// render of it to other apps (GuiPlatform::share_file). NOTHING PRUNES IT. What
// removes a file from it is two acts and no third: THE RENDER PLAYER'S DELETE
// in that list, one render a press (GuiRenderPlayer::delete_archived_render),
// and A FAILED RENDER'S OWN REMOVAL of the pair it was to
// publish (GuiInputHandler::dispatch_single_archival_render's completion,
// input_render_dispatch.cpp). So A RENAMED PROJECT'S EARLIER RENDER STANDS
// beside the new one until he deletes it (a render named by a piece's title
// before 2026-12-09 among them), and TWO PIECES OF ONE FOLDER NAME (two
// projects paths over one archive) WRITE
// ONE FILE, the later render replacing the earlier, with no guard (his words:
// "these projects are hundreds of years old. I'm not going to give them new
// names ... leave the delete key available, and if I make a typo, I can go in
// the archive and delete the wrong one"; "I agree, no guard"). A project's
// Delete and a drop's Replace remove the project's folder and leave its final
// render in the archive, which lies outside it.
//
// The batch root below is composed from the SOURCE path, whose parent IS the
// project folder (the parent is "." for a bare filename, exactly as
// render_output_directory reads it). resolve_project (project_model.h)
// ignores directories, so `tmp/` can never be mistaken for a source and needs
// no exclusion rule of its own; the archive is outside every project folder.
// A second wav in the project root is a layout the project model refuses
// ("Several wavs in '<name>'").
inline constexpr const char* kBatchFolderName = "tmp";

// `<source parent>/tmp` — the batch root every batch dispatcher creates into,
// the RENDER PLAYER lists (its `tmp/` folders) and the load in place's tail
// empties.
std::filesystem::path project_batch_root(const std::string& source_audio_path);

// THE BATCH ROOT'S NUMBERING. It lives here because the scan is pure
// filesystem over the root this file already composes, no AppState reader in
// it, and THE RENDER PLAYER'S OPEN needs the same answer as the input
// handler's dispatchers with no back-pointer into that class. Result of one walk over a batch root: the highest leading-index
// `<digits>_...` folder, and that folder's own filename.
struct RendersBatchScan {
    int         max_index = 0;             // 0 when none / dir missing
    std::string max_index_folder_name;     // filename of the max-index
                                           // folder; empty when none
};

// Scan `renders_dir` for the highest leading-index batch folder. FIVE CALL
// SITES share this one walk (the one list of them; every other site points
// here): the iteration sweep (run_iteration_sweep_render) and the BPM sweep
// (render_bpm_sweep) use `max_index + 1` alone for their next batch folder (a
// missing/empty dir yields max_index 0, so the first folder is index 1); the
// miscellaneous cell's allocator (allocate_miscellaneous_cell, the Render
// key's tap) also reads `max_index_folder_name` to decide
// append-vs-new; the trim presets' allocator (allocate_trim_preset_folder)
// reads it for the plain Render's append-vs-new and `max_index + 1` alone
// for Render All's always-new folder; and THE RENDER PLAYER'S OPEN
// (GuiRenderPlayer::open) reads `max_index_folder_name` to name the NEWEST
// batch folder to enter (architect 2026-09-15) — "most recent" being this
// index, never a filesystem timestamp a sync or a copy can disturb. A tie keeps the first
// `<digits>_` folder at that index (strict `>` update), exact for the
// always->=1 product folders.
RendersBatchScan max_renders_batch_index(
    const std::filesystem::path& renders_dir);

// THE BATCH FOLDERS' TOKENS (architect 2026-12-08: "the folder names should
// be BPM, grid, and MISC, short for miscellaneous, lowercase"), the `<tag>`
// of `<N>_<tag>/`, FOUR, each ONE CONSTANT, the one spelling every composer
// and every reader takes: `grid` the iteration sweep's
// (run_iteration_sweep_render, Grid Iterations' sweep),
// `bpm` the BPM sweep's (render_bpm_sweep), `misc` the miscellaneous cell's
// (allocate_miscellaneous_cell) and `presets` the trim presets' (below). A
// token is DATA, lowercase whatever the prose around it capitalizes (the
// display's "BPM" is a word, the folder's `bpm` a file name). A FOLDER OF
// ANOTHER TOKEN IS AN ORDINARY BATCH FOLDER: every folder under `tmp/` is
// listed, played, loaded in place and deleted by its leading number alone
// (GuiRendersDir::enumerate_render_entries, max_renders_batch_index), and no
// reader classifies one by a token but the two allocators that append, each
// into its own token's folder alone (is_misc_batch_folder,
// is_trim_presets_batch_folder) — so a folder standing under a token no
// product writes is never appended into and nothing renames it: while it
// lists a cell it stays until he deletes it, and once it lists nothing the
// project open's sweep takes it as any other (remove_unlisted_batch_folders).
inline constexpr const char* kGridBatchTag = "grid";
inline constexpr const char* kBpmBatchTag  = "bpm";
inline constexpr const char* kMiscBatchTag = "misc";

// THE MISCELLANEOUS CELL'S FOLDER, `<N>_misc/`: the Render key's tap joins
// the newest folder when it is one, else makes a new one
// (GuiInputHandler::allocate_miscellaneous_cell).
inline bool is_misc_batch_folder(const std::string& folder_name) {
    return folder_name.ends_with(std::string("_") + kMiscBatchTag);
}

// THE TRIM PRESETS' BATCH FOLDER (architect 2026-11-25: "New render folder
// category"), `<N>_presets/`: the presets list's Render joins the newest
// folder when it is one, else makes a new one, and its Render All always makes
// a new one (GuiInputHandler::trim_presets_render). The token is DATA,
// lowercase (THE BATCH FOLDERS' TOKENS above). ITS CELLS
// TAKE THE SWEEPS' INDEX STYLE, `<number>_<name>.wav` (trim_presets_render's
// cell naming: Render All numbers from 1, a Render takes the folder's next
// number), so the folder lists by every folder's one numbered rule
// (GuiRendersDir::enumerate_render_entries).
inline constexpr const char* kTrimPresetsBatchTag = "presets";
inline bool is_trim_presets_batch_folder(const std::string& folder_name) {
    return folder_name.ends_with(std::string("_") + kTrimPresetsBatchTag);
}

// THE FAILURE WHEN A BATCH FOLDER CANNOT BE MADE (architect 2026-08-30; the
// two-clause shape 2026-09-02). FOUR CALL SITES create one under the root
// above (the one list of them; every other site points here) — the
// iteration sweep (run_iteration_sweep_render), the BPM sweep
// (render_bpm_sweep), the miscellaneous cell's allocator
// (allocate_miscellaneous_cell) and the trim presets' allocator
// (allocate_trim_preset_folder, serving Render and Render All; architect
// 2026-11-25). This composes BOTH halves of
// their failure once, so they cannot drift on either surface
// (GuiFailure, failure.h): the diagnostic is the tagged stderr line with the
// WHOLE path (`render-bpm: Could not create '/…/tmp/3_bpm': Permission
// denied`), and the display is the card's. A PATH IN A SENTENCE IS ITS BASENAME (failure.h), which on the
// card is the folder the render would have gone into — `3_grid`,
// `2_misc` — the only part of it the user authored. SINGLE-QUOTED,
// the product's one quoting form on a card (notifications.h's card rules).
// `tag` is the road's own stderr tag, the
// one thing the lines differ by. Advisory in class: the dispatch
// refuses and cards, and no partial batch is left.
inline GuiFailure render_folder_creation_failure(
        const char*                  tag,
        const std::filesystem::path& folder,
        const std::error_code&       ec) {
    GuiFailure f;
    f.diagnostic = std::string(tag) + ": Could not create '" +
                   folder.string() + "': " + ec.message();
    f.display    = "Could not create the render folder '" +
                   folder.filename().string() + "': " + ec.message();
    return f;
}

// THE ONE DELETION OF A BATCH FOLDER (architect 2026-09-29): PERMANENT — a
// native remove_all, never a trash — and BOUNDED: `folder` goes
// only if it is a directory standing DIRECTLY under `batch_root` (the
// project's `tmp/`, project_batch_root), so nothing outside `tmp/` and never
// `tmp/` itself can go. The verdict says which way it went, and the callers
// report it on their own surfaces (the answers differ by act):
//   Removed     — the folder is gone;
//   OutOfBounds — not a directory directly under `batch_root` (a stray path,
//                 `tmp/` itself, a last component of `.` or `..`, a file,
//                 or a status query that failed — indeterminate is not a
//                 directory), left alone;
//   Failed      — the remove itself failed, `ec` holding the system's words
//                 (a partial removal leaves what it could not take).
// The bounds test is a BREACH-CLASS BELT on a destructive act: every
// caller's path comes from that root's own listing or is composed under it
// (project_batch_root, a batch's own folder), so no producer reaches
// OutOfBounds, which each answers on stderr alone; Failed is IO.
// THREE CALLERS: the parked batch folders' removal (GuiRenderPlayer::
// remove_batch_folders — the render player's Delete, the folders a listing
// parked: the root's, the listed folder from inside it, a folder's last
// render's; and the Play Renders key's hold, every folder of the root
// listing, the player down or standing, architect 2026-12-18), the load in
// place's tail (load_render_entry_in_place, every folder under `tmp/` through
// list_batch_folders below) and the unlisted folder's removal
// (remove_batch_folder_if_unlisted below, whose comment lists its seats). No
// trash: the tablet's trash cannot be recovered, and by the time he loads a
// cell in place he has chosen his keeper.
enum class BatchFolderRemoval { Removed, OutOfBounds, Failed };
BatchFolderRemoval remove_batch_folder(const std::filesystem::path& batch_root,
                                       const std::filesystem::path& folder,
                                       std::error_code& ec);

// THE BATCH CELL'S FILE SET, the one enumeration of what a cell is on disk:
// the wav, its staging sibling, the fingerprint attestation, and the three
// load-in-place sidecars do_render writes beside a batch wav
// (render_pipeline.cpp's publish_load_in_place_critical_batch_sidecars
// authors them; the load road composes the same three,
// input_key_dispatch.cpp). Every path is COMPOSED from its own owner
// (compose_render_output_path, render_staging_path, fingerprint_sidecar_path,
// sidecar_path) from the cell's folder and basename, never found by walking
// the folder, so a removal takes what that cell is and nothing that happens
// to sit beside it. TWO READERS, each removing the set with its own report:
// a failed cell's removal (remove_failed_batch_cell,
// input_render_dispatch.cpp) and the render player's one-render delete
// (GuiRenderPlayer::delete_render, architect 2026-11-25).
std::vector<std::filesystem::path> batch_cell_file_set(
    const std::filesystem::path& folder, const std::string& basename);

// AN ARCHIVED RENDER'S FILE SET, the one enumeration of what a final render
// is on disk in the archive (architect 2026-12-08): the wav, its staging
// sibling and its fingerprint attestation — a final render carries no marker
// files. Every path is COMPOSED from its own owner (render_staging_path,
// fingerprint_sidecar_path) from the wav's own path, never found by walking
// the archive, so a removal takes what that render is and nothing that
// happens to sit beside it (another piece's render shares the folder). ONE
// READER: the render player's Delete in the archive's list
// (GuiRenderPlayer::delete_archived_render).
std::vector<std::filesystem::path> archived_render_file_set(
    const std::filesystem::path& wav);

// EVERY DIRECTORY DIRECTLY UNDER `batch_root`, classified WHOLE before the
// caller removes anything, so no iterator is live while the folder changes.
// Non-throwing (directory_walk.h): `ec` holds the fault the root's own status
// query or the walk met, and the list is what the walk saw. An absent root,
// or a root that is not a directory, is an empty list with `ec` clear.
// Entries that are not directories — no product writes a file there — are
// left out and left alone, and so is a child whose own status query fails,
// its fault not reaching `ec` (indeterminate is not a directory).
std::vector<std::filesystem::path> list_batch_folders(
    const std::filesystem::path& batch_root, std::error_code& ec);

// A BATCH CELL'S NUMBER, the one parse of it: a wav stem's leading run of
// digits, followed by `_` or the stem's end (`3`, `03_2nd theme` -> 3; the
// digits after the first underscore are the descriptor's, a trim preset's
// name may begin with them), or std::nullopt for a stem that is no numbered
// cell. TWO READERS: the listed cell's test below (listed_cell_number, the
// listing's order, GuiRendersDir::enumerate_render_entries, and the unlisted
// folder's removal) and the trim preset's cell allocator, whose next
// number is the folder's highest plus one (GuiInputHandler::
// allocate_trim_preset_cell; architect 2026-11-25), so the number a cell is
// listed by is the number the allocator counts.
std::optional<int> render_cell_number(std::string_view stem);

// A LISTED CELL, the one test of it (architect 2026-12-15): an entry of a
// batch folder is a cell the render player lists when it is a REGULAR FILE
// with extension `.wav` whose stem render_cell_number parses; the answer is
// that number, std::nullopt for anything else (a staging `.wav.tmp`, a
// sidecar, a fingerprint, a directory, an unnumbered wav, an entry whose
// status query fails). TWO READERS, so they cannot drift: the listing's
// per-folder walk (GuiRendersDir::enumerate_render_entries) and the unlisted
// folder's removal below (remove_batch_folder_if_unlisted).
std::optional<int> listed_cell_number(
    const std::filesystem::directory_entry& entry);

// A BATCH FOLDER THAT LISTS NOTHING GOES (architect 2026-12-15: "deleting a
// file that leaves an empty folder should be the main check"): `folder`, a
// directory directly under `batch_root`, is removed through the one bounded
// deletion (remove_batch_folder above) when a whole walk of it finds no
// listed cell (listed_cell_number) — WHOLE-UNLISTED, NOT STRICTLY EMPTY: a
// folder with no listed render holds nothing any act of his can reach (a
// killed or cancelled cell can leave a staging file or sidecars), the render
// player never shows it, and it would still number the next folder
// (max_renders_batch_index counts every `<digits>_` folder). THE WALK'S
// VERDICTS: a folder that is not there, not a directory, or whose status
// query fails is left silently (nothing to remove); a listed cell seen keeps
// the folder silently, the walk's later fault unasked; a walk that fails with
// none seen is no verdict, and the folder stays under one stderr line; an
// entry whose own status query fails counts as no listed cell
// (listed_cell_number), so a walk that completes past it reaches the
// removal. Every refusal and failure is stderr alone under `tag`, NO CARD:
// the folder held nothing he can see. Returns whether the folder was
// removed.
// THE ACTS THAT LEAVE A FOLDER WITH NO LISTED RENDER REMOVE IT, EACH AT ITS
// OWN TERMINAL (the one list of them): the render player's one-render delete
// hands the folder's last render to the folder delete
// (GuiRenderPlayer::delete_render, through delete_batch_folders, not this
// body); and through this body, a batch whose run ends short or cancelled
// with nothing listed (GuiInputHandler::dispatch_next_batch_entry's
// terminal), a single render's batch cell — the miscellaneous cell or a trim
// preset's — that ends Cancelled or Failed, its folder bound and perhaps made
// at its dispatch (GuiInputHandler::dispatch_single_archival_render's
// completion), a parked batch the page's Cancel drops before it ran, its
// folder made at the press (GuiInputHandler::cancel_archival_session), and
// the project's open (remove_unlisted_batch_folders below) for what no act
// can clean.
bool remove_batch_folder_if_unlisted(const std::filesystem::path& batch_root,
                                     const std::filesystem::path& folder,
                                     const char*                  tag);

// THE PROJECT OPEN'S SWEEP (architect 2026-12-15): every directory directly
// under `batch_root` (list_batch_folders, classified whole before anything
// goes) passes through remove_batch_folder_if_unlisted. ITS ONE SEAT is the
// project's load (GuiFileLoader::load_file, every project's one load, a
// fresh launch or a switch alike), for what no act can clean: a process
// killed mid-run (the app swiped away during a render) ran no terminal, and
// its folder goes here only if it lists nothing — a batch that had listed
// cells keeps them and its folder, and so does one killed after the running
// cell's wav was renamed into place but before its sidecars were written,
// that wav already listed (render_pipeline.cpp's publish order). NO RUN STANDS
// THERE: the render worker is the session's own (run_project), built with
// the session and joined at its teardown, so at the load no commanded render
// stands and none is parked, and no folder a run has just made can be swept.
// A failed listing is one stderr line and sweeps what it saw.
void remove_unlisted_batch_folders(const std::filesystem::path& batch_root);

// The render player's two listings' scans and the per-entry .settings path
// helper. THE BATCH SCAN, `<source parent>/tmp/<batch>/<basename>.wav`, and
// THE ARCHIVE'S, `<archive>/<folder>.wav`, are the RENDER PLAYER's (its two
// lists and its "is there anything to play" question, render_player.cpp,
// and the batch folders the Play Renders key's hold deletes);
// the .settings helper is the load act's (load_render_entry_in_place,
// input_key_dispatch.cpp). Reads only AppState (the source path); holds no
// audio, playback, or view state.
struct GuiRendersDir {
    AppState& app;

    explicit GuiRendersDir(AppState& app_) : app(app_) {}

    std::vector<AppState::RenderEntry> enumerate_render_entries();
    // THE ROOT'S FOLDERS, ONE OWNER (architect 2026-12-18): the batch
    // folders the render player's root listing shows — every folder of the
    // entry enumeration above, each once, in its order (the leading
    // integer) — so a folder that lists no render is no folder here, and
    // the archive is never one. THREE READERS: the root listing's rows
    // (GuiRenderPlayer::rebuild_rows), the Play Renders key's hold, which
    // parks exactly these at its press (GuiInputHandler::
    // raise_batch_folders_delete), and the remembered bit of whether any
    // stands (GuiRenderPlayer::has_batch_render, refresh_remembered_renders).
    std::vector<std::filesystem::path> enumerate_batch_folders();
    // THE ARCHIVE'S LISTING (architect 2026-12-08, the render player's
    // second list): every `.wav` REGULAR FILE standing DIRECTLY in the
    // archive (render_output_directory, render_output_naming.h — every
    // project's final renders, flat), the full paths, IN THE PRODUCT'S ONE
    // NAME ORDER over the file names (project_name_before, project_model.h:
    // the order the Projects page lists its names by). A staging name
    // (`<folder>.wav.tmp`), a `.fingerprint` and a directory are no
    // render and are not listed. A missing archive, or no source, is the
    // empty list; the walk is non-throwing (directory_walk.h) and answers
    // what it saw. No file is opened: a render of another rate or channel
    // count is listed and meets the decode's own refusal when played.
    std::vector<std::filesystem::path> enumerate_archive_renders();
    std::filesystem::path settings_path(
        const AppState::RenderEntry& e);
};

// THE RENDER ENTRY'S ID — its path relative to tmp/, `<batch_dir>/<basename>
// .wav`, always folder-qualified. One path per file, so the id is unique by
// filesystem construction, and the folder-qualified spelling is the entry's
// real on-disk path under tmp/. FOUR READERS, the load in place's two
// (input_key_dispatch.cpp) — the RENDER PLAYER's load confirmation, which
// spells the entry it asks about with it, single-quoted ("Load
// '3_bpm/02.wav' in place?", render_player_load_in_place), and the load's
// missing-wav refusal (load_render_entry_in_place) — and one render's
// delete's two (architect 2026-11-25): its question ("Delete
// '3_bpm/02.wav'?", render_player_delete) and its failure card
// (GuiRenderPlayer::delete_render). It lives here because
// the id is a property of the entry, which this header owns.
inline std::string render_entry_id(const AppState::RenderEntry& e) {
    return e.batch_folder.filename().string() + "/" + e.basename + ".wav";
}
