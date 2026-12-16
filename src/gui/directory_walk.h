#pragma once

#include <filesystem>
#include <system_error>
#include <utility>

// THE NON-THROWING DIRECTORY WALK — the GUI's one owner for "list a folder
// without letting the filesystem terminate the process".
//
// WHY IT EXISTS. std::filesystem's default overloads throw
// std::filesystem::filesystem_error, and a range-for over a directory_iterator
// throws in THREE places, only one of which is obvious: the construction (which
// the error_code overload silences), the INCREMENT the loop performs after
// every entry (which has no error_code form inside a range-for at all), and
// every query asked of the entry — is_regular_file(), is_directory(),
// file_size() — whose bare overloads throw on a stat failure. Handing the
// constructor an error_code therefore buys nothing on its own: a folder removed,
// unmounted or made unreadable WHILE a listing is being built still throws out
// of the loop, and the GUI has no handler anywhere above it, so the process
// dies. The events are ordinary here, not adversarial: the render player
// lists `tmp/` on a project an `adb push` or the wipe is editing under it, a
// render dispatch scans the batch root.
//
// THE CONTRACT. Construct with `ec`; walk to the end; increment with `ec` and
// stop at the FIRST error; hand every entry to `fn` in between. `ec` is the
// caller's own — cleared before the walk, and left holding the fault when one
// happened, so a caller that cares can say so and a caller that does not simply
// answers WHAT IT SAW (the empty or partial listing its normal empty/refusal
// behaviour already handles). `fn` takes a const directory_entry& and asks it
// with the ERROR_CODE overloads: this owner cannot ask for the caller, and an
// entry query that throws would defeat the whole point.
//
// EVERY WALK IN src/gui, and which ones spell their own increment instead
// (re-grep `directory_iterator` when this list is retold):
//
//   THROUGH THIS OWNER
//     renders_dir.cpp          enumerate_render_entries — the batch roots and,
//                              per batch, its cells (two walks);
//                              list_batch_folders — the batch root's folders,
//                              classified whole before a caller removes any,
//                              so no iterator is live while the folder
//                              changes;
//                              max_renders_batch_index — the batch root's
//                              numbering, here beside the root it scans so
//                              the render player's open() and the input
//                              handler's allocators read one answer
//                              (architect 2026-09-15: the open enters the
//                              newest batch folder);
//                              remove_batch_folder_if_unlisted — one batch
//                              folder's cells, asked whether it lists
//                              anything before it goes; and
//                              GuiRendersDir::enumerate_archive_renders — the
//                              archive's final renders, the render player's
//                              second list (architect 2026-12-08)
//     input_render_dispatch.cpp  the miscellaneous cell's own next-index scan
//                              and GuiInputHandler::allocate_trim_preset_cell's
//                              (two walks, one each)
//     project_model.cpp        enumerate_project_names — the projects list
//     render_cache.cpp         RenderCache::sweep_orphans — the stale PID dirs
//     git_repo.cpp             GuiGitRepo::clear_stale_locks — the pack
//                              folder's names, the libgit2 indexer's
//                              leftover `pack_git2_*` files; a listing fault
//                              ignored (a folder it cannot list has nothing
//                              it can clear)
//     score_zip.cpp            swap_into_score — the score folder's stale
//                              pages and audio; an entry's own status fault
//                              kept apart and every later entry passed over,
//                              so either fault returns "could not list
//                              '<folder>'"
//
//   ITS OWN, FOR A REASON
//     project_model.cpp        resolve_project — refuses MID-WALK with the
//                              offending entry's own sentence ("Cannot read
//                              '<name>' in '<folder>'"), which a void callback
//                              cannot return;
//                              startup_source — a PROBE: the iterator is
//                              constructed only to learn that the projects
//                              folder will open, and reads no entry, so there
//                              is no walk for the owner to run.
//
// No backend walks a directory.
//
// This header is GUI-side and header-only on purpose: the frozen directories
// walk no directories, and there is nothing here to link.
template <typename Fn>
void for_each_directory_entry(const std::filesystem::path& dir,
                              std::error_code&             ec,
                              Fn&&                         fn) {
    ec.clear();
    std::filesystem::directory_iterator it(dir, ec);
    if (ec) return;
    const std::filesystem::directory_iterator end;
    while (it != end) {
        fn(*it);
        it.increment(ec);
        if (ec) return;
    }
}
