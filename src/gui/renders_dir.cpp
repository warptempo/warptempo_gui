#include "renders_dir.h"

#include "directory_walk.h"         // the one non-throwing listing walk
#include "project_model.h"          // project_name_before (the archive's order)
#include "render_cache.h"           // fingerprint_sidecar_path
#include "render_output_naming.h"   // compose_render_output_path,
                                    // render_staging_path,
                                    // render_output_directory
#include "sidecar_set.h"            // sidecar_path + its named indices

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// The batch folder's path composition and its enumeration: the flat list of
// valid render entries under <source parent>/tmp/, the archive's listing,
// plus the per-entry .settings path helper. The render player's listings and
// its load road call the latter three. Beside them, the batch folder's
// removal, a cell's file set, an archived render's file set, a cell's number,
// the test of a listed cell and the removal of a folder that lists nothing
// (each contract at its declaration).

// The project folder: the source's parent, or "." for a bare filename.
static std::filesystem::path project_folder_of(
        const std::string& source_audio_path) {
    std::filesystem::path parent =
        std::filesystem::path(source_audio_path).parent_path();
    if (parent.empty()) parent = std::filesystem::path(".");
    return parent;
}

std::filesystem::path project_batch_root(
        const std::string& source_audio_path) {
    return project_folder_of(source_audio_path) / kBatchFolderName;
}

// THE BATCH ROOT'S NUMBERING (moved here 2026-09-15; the contract, its four
// readers and the tie rule are at the declaration, renders_dir.h).
RendersBatchScan max_renders_batch_index(
        const std::filesystem::path& renders_dir) {
    RendersBatchScan scan;
    std::error_code ec;
    if (!std::filesystem::is_directory(renders_dir, ec)) return scan;
    // NON-THROWING (directory_walk.h): a batch root edited under the dispatch —
    // the load in place's wipe, the player's Delete, an external sync, a
    // folder unmounted — answers what it
    // saw, which is the same "highest index seen" this scan is, rather than
    // terminating the process out of a range-for's increment.
    for_each_directory_entry(renders_dir, ec, [&scan](
            const std::filesystem::directory_entry& de) {
        std::error_code entry_ec;
        if (!de.is_directory(entry_ec) || entry_ec) return;
        const std::string name = de.path().filename().string();
        int v = 0;
        size_t i = 0;
        while (i < name.size() && name[i] >= '0' && name[i] <= '9') {
            v = v * 10 + (name[i] - '0');
            ++i;
        }
        if (i == 0 || i >= name.size() || name[i] != '_') return;
        if (v > scan.max_index) {
            scan.max_index             = v;
            scan.max_index_folder_name = name;
        }
    });
    return scan;
}

// THE ONE DELETION OF A BATCH FOLDER (the contract, its verdicts and its three
// callers are at the declaration, renders_dir.h).
BatchFolderRemoval remove_batch_folder(const std::filesystem::path& batch_root,
                                       const std::filesystem::path& folder,
                                       std::error_code& ec) {
    ec.clear();
    // The parent test is lexical, so a last component of `.` or `..` would
    // pass it while naming `tmp/` itself or the project folder: both are
    // refused beside the empty name, and the bound holds of this body alone.
    const std::filesystem::path name = folder.filename();
    std::error_code status_ec;
    if (folder.parent_path() != batch_root || name.empty() || name == "." ||
        name == ".." ||
        !std::filesystem::is_directory(folder, status_ec) || status_ec)
        return BatchFolderRemoval::OutOfBounds;
    std::filesystem::remove_all(folder, ec);
    return ec ? BatchFolderRemoval::Failed : BatchFolderRemoval::Removed;
}

// THE BATCH CELL'S FILE SET (the contract and its two readers are at the
// declaration).
std::vector<std::filesystem::path> batch_cell_file_set(
        const std::filesystem::path& folder, const std::string& basename) {
    const std::filesystem::path wav =
        compose_render_output_path(folder, basename);
    return {
        wav,
        std::filesystem::path(render_staging_path(wav.string())),
        std::filesystem::path(fingerprint_sidecar_path(wav.string())),
        sidecar_path(folder, basename, kSidecarWarp),
        sidecar_path(folder, basename, kSidecarPhaseReset),
        sidecar_path(folder, basename, kSidecarSettings),
    };
}

// AN ARCHIVED RENDER'S FILE SET (the contract and its reader are at the
// declaration).
std::vector<std::filesystem::path> archived_render_file_set(
        const std::filesystem::path& wav) {
    return {
        wav,
        std::filesystem::path(render_staging_path(wav.string())),
        std::filesystem::path(fingerprint_sidecar_path(wav.string())),
    };
}

// EVERY DIRECTORY DIRECTLY UNDER THE BATCH ROOT (the contract is at the
// declaration).
std::vector<std::filesystem::path> list_batch_folders(
        const std::filesystem::path& batch_root, std::error_code& ec) {
    std::vector<std::filesystem::path> out;
    ec.clear();
    // THE STATUS, NOT is_directory: libstdc++ sets the error_code on a plain
    // ENOENT too, so an absent root would read as a failed query. Absence is
    // the ordinary empty answer; any other fault is the caller's to say.
    std::error_code root_ec;
    const std::filesystem::file_status st =
        std::filesystem::status(batch_root, root_ec);
    if (st.type() == std::filesystem::file_type::not_found) return out;
    if (root_ec) {
        ec = root_ec;
        return out;
    }
    if (st.type() != std::filesystem::file_type::directory) return out;
    for_each_directory_entry(batch_root, ec, [&out](
            const std::filesystem::directory_entry& de) {
        // A child's failed status query leaves it out, its fault kept off
        // `ec` (the declaration's contract).
        std::error_code entry_ec;
        if (!de.is_directory(entry_ec) || entry_ec) return;
        out.push_back(de.path());
    });
    return out;
}

// A BATCH CELL'S NUMBER (the contract and its readers are at the
// declaration).
std::optional<int> render_cell_number(std::string_view stem) {
    int v = 0;
    std::size_t i = 0;
    while (i < stem.size() && stem[i] >= '0' && stem[i] <= '9') {
        v = v * 10 + (stem[i] - '0');
        ++i;
    }
    if (i == 0) return std::nullopt;
    if (i != stem.size() && stem[i] != '_') return std::nullopt;
    return v;
}

// A LISTED CELL (the contract and its two readers are at the declaration).
std::optional<int> listed_cell_number(
        const std::filesystem::directory_entry& entry) {
    // A failed status query is no listed cell, its fault not reported.
    std::error_code entry_ec;
    if (!entry.is_regular_file(entry_ec) || entry_ec) return std::nullopt;
    if (entry.path().extension() != ".wav") return std::nullopt;
    return render_cell_number(entry.path().stem().string());
}

// A BATCH FOLDER THAT LISTS NOTHING GOES (the contract and the one list of
// its seats are at the declaration).
bool remove_batch_folder_if_unlisted(const std::filesystem::path& batch_root,
                                     const std::filesystem::path& folder,
                                     const char*                  tag) {
    std::error_code ec;
    if (!std::filesystem::is_directory(folder, ec) || ec) return false;
    bool lists = false;
    for_each_directory_entry(folder, ec, [&lists](
            const std::filesystem::directory_entry& fe) {
        if (!lists && listed_cell_number(fe)) lists = true;
    });
    // A cell seen keeps the folder silently, a later walk fault unasked; a
    // walk fault with none seen keeps it under one stderr line; a walk that
    // completes with none seen goes to the removal (the declaration's
    // verdicts).
    if (lists) return false;
    if (ec) {
        std::fprintf(stderr,
            "warptempo_gui: %s: Could not list '%s': %s\n",
            tag, folder.string().c_str(), ec.message().c_str());
        return false;
    }
    switch (remove_batch_folder(batch_root, folder, ec)) {
        case BatchFolderRemoval::Removed:
            return true;
        case BatchFolderRemoval::OutOfBounds:
            std::fprintf(stderr,
                "warptempo_gui: %s: '%s' is not a batch folder under '%s'\n",
                tag, folder.string().c_str(), batch_root.string().c_str());
            return false;
        case BatchFolderRemoval::Failed:
            std::fprintf(stderr,
                "warptempo_gui: %s: Could not delete '%s': %s\n",
                tag, folder.string().c_str(), ec.message().c_str());
            return false;
    }
    return false;
}

// THE PROJECT OPEN'S SWEEP (the contract and its one seat are at the
// declaration).
void remove_unlisted_batch_folders(const std::filesystem::path& batch_root) {
    std::error_code ec;
    const std::vector<std::filesystem::path> folders =
        list_batch_folders(batch_root, ec);
    if (ec) {
        std::fprintf(stderr,
            "warptempo_gui: open-sweep: Could not list '%s': %s\n",
            batch_root.string().c_str(), ec.message().c_str());
    }
    for (const std::filesystem::path& f : folders) {
        if (remove_batch_folder_if_unlisted(batch_root, f, "open-sweep")) {
            std::fprintf(stderr,
                "warptempo_gui: open-sweep: Removed '%s', which listed no "
                "render\n",
                f.string().c_str());
        }
    }
}

// Enumerate the flat render-entry list under <source parent>/tmp/.
// Returns an empty vector if no source path is set or if the batch root
// contains no valid entries.
std::vector<AppState::RenderEntry>
GuiRendersDir::enumerate_render_entries() {
    std::vector<AppState::RenderEntry> out;
    if (app.source_audio_path.empty()) return out;
    const std::filesystem::path batch_root =
        project_batch_root(app.source_audio_path);
    std::error_code ec;
    if (!std::filesystem::is_directory(batch_root, ec)) return out;

    auto leading_int = [](const std::string& s, size_t& end_out) -> int {
        int v = 0;
        size_t i = 0;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
            v = v * 10 + (s[i] - '0');
            ++i;
        }
        end_out = i;
        return v;
    };

    // BOTH WALKS ARE NON-THROWING (directory_walk.h). A batch folder removed
    // by the wipe or the player's Delete, or the whole batch root swept
    // away, while the player
    // is listing or a dispatch is numbering answers WHAT IT SAW — a partial or
    // empty entry list, which every caller already treats as "no cells" —
    // instead of terminating the process out of a range-for's increment.
    struct BatchSlot { int idx; std::filesystem::path path; };
    std::vector<BatchSlot> batches;
    for_each_directory_entry(batch_root, ec, [&](
            const std::filesystem::directory_entry& de) {
        std::error_code entry_ec;
        if (!de.is_directory(entry_ec) || entry_ec) return;
        const std::string name = de.path().filename().string();
        size_t end = 0;
        const int v = leading_int(name, end);
        if (end == 0 || end >= name.size() || name[end] != '_') return;
        batches.push_back({v, de.path()});
    });
    std::sort(batches.begin(), batches.end(),
              [](const BatchSlot& a, const BatchSlot& b) {
                  return a.idx < b.idx;
              });

    for (const auto& b : batches) {
        struct WavSlot {
            int idx;
            std::filesystem::path path;
            std::string basename;
        };
        std::vector<WavSlot> wavs;
        for_each_directory_entry(b.path, ec, [&](
                const std::filesystem::directory_entry& fe) {
            // THE LISTING'S TEST, the unlisted folder's removal's too
            // (listed_cell_number).
            const std::optional<int> v = listed_cell_number(fe);
            if (!v) return;
            wavs.push_back({*v, fe.path(), fe.path().stem().string()});
        });
        // EVERY FOLDER'S CELLS IN THEIR LEADING NUMBER'S ORDER, the number
        // read up to the first underscore and nothing of the descriptor
        // after it (render_cell_number; a trim preset's name may itself
        // begin with digits, `03_2nd theme`). The product's allocators give
        // a folder's cells distinct numbers (a Render takes its folder's
        // next one, trim_presets_render's cell naming; architect
        // 2026-11-25), so a folder is in its numbers' order alone; A TIE —
        // two cells sharing a number, `1_a` and `01_b`, which no press
        // writes — is the basename's byte order, so the listing is the same
        // at every walk.
        std::sort(wavs.begin(), wavs.end(),
                  [](const WavSlot& a, const WavSlot& b) {
                      if (a.idx != b.idx) return a.idx < b.idx;
                      return a.basename < b.basename;
                  });
        for (auto& w : wavs) {
            AppState::RenderEntry e;
            e.batch_folder = b.path;
            e.basename     = std::move(w.basename);
            e.wav_path     = std::move(w.path);
            out.push_back(std::move(e));
        }
    }
    return out;
}

// THE ROOT'S FOLDERS (the contract is at the declaration): the entries'
// folders, each once — the enumeration lists a folder's cells together.
std::vector<std::filesystem::path> GuiRendersDir::enumerate_batch_folders() {
    std::vector<std::filesystem::path> out;
    for (const AppState::RenderEntry& e : enumerate_render_entries()) {
        if (!out.empty() && e.batch_folder == out.back()) continue;
        out.push_back(e.batch_folder);
    }
    return out;
}

// THE ARCHIVE'S LISTING (the contract is at the declaration).
std::vector<std::filesystem::path> GuiRendersDir::enumerate_archive_renders() {
    std::vector<std::filesystem::path> out;
    if (app.source_audio_path.empty()) return out;
    const std::filesystem::path archive =
        render_output_directory(app.source_audio_path);
    // NON-THROWING (directory_walk.h): a missing archive ends the walk at its
    // construction with `ec` set and the list empty, the answer for "no final
    // render yet"; a walk that fails mid-way answers what it saw.
    std::error_code ec;
    for_each_directory_entry(archive, ec, [&out](
            const std::filesystem::directory_entry& de) {
        std::error_code entry_ec;
        if (!de.is_regular_file(entry_ec) || entry_ec) return;
        if (de.path().extension() != ".wav") return;
        out.push_back(de.path());
    });
    std::sort(out.begin(), out.end(),
              [](const std::filesystem::path& a,
                 const std::filesystem::path& b) {
                  return project_name_before(a.filename().string(),
                                             b.filename().string());
              });
    return out;
}

// The entry's <basename>.settings path, beside its wav. The .settings snapshot
// is frozen at dispatch (the dispatch writer writes it once, seeding the
// queue/dispatch-moment tab/zoom/viewport/playhead/W-P) and never rewritten;
// the `'` load-in-place reads it for the ENGINE BLOCK, which with the marker
// pair is the whole of what that act applies (the rule at
// GuiInputHandler::apply_recipe_in_place, input_handler.h) — the view keys
// beside it are there because the schema is whole, not because the load wants
// them.
std::filesystem::path GuiRendersDir::settings_path(
        const AppState::RenderEntry& e) {
    return sidecar_path(e.batch_folder, e.basename, kSidecarSettings);
}
