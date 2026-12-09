#include "project_model.h"

#include "directory_walk.h"   // the one non-throwing listing walk

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <system_error>
#include <utility>

namespace {

// THE PROJECT NAMES' NATURAL ORDER (architect 2026-11-27, Thunar's way:
// names in natural, case-insensitive order; his caution: "Just make sure
// that this isn't going to pose problems where, for example, a 2-digit
// number is deemed to come after a 3-digit number ... Case blind should be
// fine because I don't plan to use letters, at least not in the first part
// of a project name. It'll be the KV number."). THE RULE, its one statement:
// the two names are walked together; A RUN OF ASCII DIGITS COMPARES BY ITS
// NUMBER — leading zeros skipped, then the longer run the greater, then
// digit by digit (no integer parse: a run of any length compares, with no
// overflow); ANY OTHER BYTE compares with the ASCII letters folded to lower
// case, a byte >= 0x80 as it is; a digit run met by a non-digit byte
// compares as bytes (its first digit against that byte); a proper prefix
// sorts first. So 9 < 10 < 64 < 100 < 550, "K64" < "K550", "a" < "B". No
// locale, no collation library. NAMES EQUAL UNDER THAT RULE ("064" and "64")
// FALL TO PLAIN BYTE ORDER (natural_name_before), so the order is total and
// the same at every walk. THE PRODUCT'S ONE NAME ORDER, read through
// project_name_before (project_model.h) by its two lists: the projects'
// (enumerate_project_names below, the Projects page's rows) and the render
// player's archive (GuiRendersDir::enumerate_archive_renders, renders_dir.h;
// architect 2026-12-08, the archive's list by name).
// A STRICT WEAK ORDER, as std::sort needs: each name maps to a sequence of
// tokens — a digit run's number, or one folded byte — compared
// lexicographically, a prefix first; the tokens are totally preordered (the
// numbers by value among themselves and, since no non-digit byte lies inside
// '0' .. '9', all as one block at the digits' place among the bytes), so the
// lexicographic compare is a total preorder, and the byte tie-break, itself a
// total order, refines it into a total order.
constexpr bool is_ascii_digit(unsigned char c) { return c >= '0' && c <= '9'; }
constexpr unsigned char folded_byte(unsigned char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<unsigned char>(c - 'A' + 'a')
                                  : c;
}
// Negative, zero or positive as `a` sorts before, with or after `b` under
// THE RULE above (the byte tie-break not applied).
constexpr int natural_name_compare(std::string_view a, std::string_view b) {
    std::size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        const auto ca = static_cast<unsigned char>(a[i]);
        const auto cb = static_cast<unsigned char>(b[j]);
        if (is_ascii_digit(ca) && is_ascii_digit(cb)) {
            std::size_t ie = i, je = j;
            while (ie < a.size() &&
                   is_ascii_digit(static_cast<unsigned char>(a[ie])))
                ++ie;
            while (je < b.size() &&
                   is_ascii_digit(static_cast<unsigned char>(b[je])))
                ++je;
            std::size_t iz = i, jz = j;
            while (iz < ie && a[iz] == '0') ++iz;
            while (jz < je && b[jz] == '0') ++jz;
            if (ie - iz != je - jz) return ie - iz < je - jz ? -1 : 1;
            for (std::size_t k = 0; k < ie - iz; ++k)
                if (a[iz + k] != b[jz + k])
                    return a[iz + k] < b[jz + k] ? -1 : 1;
            i = ie;
            j = je;
            continue;
        }
        const unsigned char fa = folded_byte(ca), fb = folded_byte(cb);
        if (fa != fb) return fa < fb ? -1 : 1;
        ++i;
        ++j;
    }
    if (i < a.size()) return 1;
    if (j < b.size()) return -1;
    return 0;
}
// THE COMPARATOR: the natural order, its ties in plain byte order (THE RULE
// above); project_name_before below is its one road out of this file.
constexpr bool natural_name_before(std::string_view a, std::string_view b) {
    const int c = natural_name_compare(a, b);
    return c < 0 || (c == 0 && a < b);
}
// THE RULE's cases, stated at compile time.
static_assert(natural_name_before("9", "10"));
static_assert(natural_name_before("64_x", "550_x"));
static_assert(!natural_name_before("550_x", "64_x"));
static_assert(natural_name_before("K64", "K550"));
static_assert(natural_name_before("a", "B"));
static_assert(natural_name_before("A", "b"));
static_assert(natural_name_compare("064", "64") == 0);
static_assert(natural_name_before("064", "64"));
static_assert(!natural_name_before("64", "064"));
static_assert(natural_name_before("K64", "K64_x"));
static_assert(!natural_name_before("550 - 1", "550 - 1"));
static_assert(natural_name_before("9.wav", "10.wav"));

// A FILE NAME THAT ENDS IN `suffix` WITH SOMETHING BEFORE IT: `x.wav` under
// `.wav`, `x.settings` under `.settings`, and never the bare suffix itself.
// THE WALK'S TESTS ARE WRITTEN ON THE FILE NAME, NOT ON
// std::filesystem::path::extension(), because that splitter gives a name's
// LEADING dot no extension: `path(".settings").extension()` is empty and its
// stem is `.settings`, so an extension compare would never see the three
// fixed names, while `path("x.settings").extension()` is `.settings`. On the
// name the two cases are told apart by length alone: the name EQUAL to a
// member of the list is the set's own file, and a LONGER name that ends in
// one carries it under a stem. For `.wav` the test is extension()'s own
// answer (a name's last dot, where it does not lead the name).
bool ends_in_under_a_stem(std::string_view file_name, std::string_view suffix) {
    return file_name.size() > suffix.size() && file_name.ends_with(suffix);
}

// The source's suffix, compared exactly (project_model.h's THE NAMES COMPARE
// EXACTLY).
constexpr std::string_view kWavSuffix = ".wav";

// WHAT A ROOT FILE'S NAME IS TO THE MODEL (project_model.h's head, the three
// rules of the names): the folder's source candidate; one of the set's three
// fixed names (kSidecarExtensions under the empty stem, project_sidecar_name),
// which the model passes over — whether all three stand is the loaders'
// question; a sidecar's name under a stem, a file out of place; or anything
// else, unread.
enum class RootFileKind { Wav, Sidecar, StemmedSidecar, Other };
RootFileKind root_file_kind(std::string_view file_name) {
    for (std::size_t i = 0; i < kSidecarCount; ++i) {
        if (file_name == project_sidecar_name(i)) return RootFileKind::Sidecar;
        if (ends_in_under_a_stem(file_name, kSidecarExtensions[i])) {
            return RootFileKind::StemmedSidecar;
        }
    }
    if (ends_in_under_a_stem(file_name, kWavSuffix)) return RootFileKind::Wav;
    return RootFileKind::Other;
}

}  // namespace

// THE PRODUCT'S ONE NAME ORDER (the contract at the declaration; THE RULE at
// this file's head).
bool project_name_before(std::string_view a, std::string_view b) {
    return natural_name_before(a, b);
}

std::expected<GuiProjectSource, std::string> resolve_project(
        const std::filesystem::path& folder) {
    // EVERY REFUSAL BELOW NAMES THE FOLDER BY ITS NAME AND A FILE BY ITS
    // BASENAME, never the projects path (the basename rule, failure.h):
    // these sentences are the Open project picker's second refusal, a
    // short notice with no room for a path, and the leading
    // `/home/.../projects/` is the one part of them the reader already knows —
    // it is the device config's own key, the same for every project on the
    // machine. ONE SENTENCE PER REASON, on every road: the FATAL road
    // (gui_main's reopen, stderr + exit 1) prints the same words, and
    // startup's own refusal is what names the projects path out loud (a
    // projects folder not there to list, startup_source below).
    const std::string name = folder.filename().string();
    std::error_code ec;
    if (!std::filesystem::is_directory(folder, ec)) {
        return std::unexpected("'" + name + "' is not a folder" +
                               (ec ? " (" + ec.message() + ")" : ""));
    }

    // ONE WALK, regular files only, names compared exactly. The walk
    // refuses out loud: a folder that passes is_directory can still refuse
    // to be enumerated (a mode this uid cannot read), and that is a different
    // fact from "no wav in there", so every error code is read and the
    // system's own words are the diagnosis. The step is the loop's tail rather
    // than the increment expression so the code it sets is read before the end
    // test can hide it. IT SPELLS ITS OWN increment rather than routing through
    // the walk owner (for_each_directory_entry, directory_walk.h) for exactly
    // that reason: this walk refuses MID-WALK with the offending entry's own
    // sentence, which a void callback cannot return.
    std::vector<std::string> wavs;
    std::vector<std::string> out_of_place;

    std::filesystem::directory_iterator it(folder, ec);
    if (ec) {
        return std::unexpected("Cannot read '" + name + "': " + ec.message());
    }
    const std::filesystem::directory_iterator walk_end;
    while (it != walk_end) {
        const std::filesystem::path entry = it->path();
        std::error_code entry_ec;
        const bool regular = it->is_regular_file(entry_ec);
        if (entry_ec) {
            return std::unexpected("Cannot read '" +
                                   entry.filename().string() + "' in '" +
                                   name + "': " + entry_ec.message());
        }
        if (regular) {
            std::string file_name = entry.filename().string();
            switch (root_file_kind(file_name)) {
                case RootFileKind::Wav:
                    wavs.push_back(std::move(file_name));
                    break;
                case RootFileKind::StemmedSidecar:
                    out_of_place.push_back(std::move(file_name));
                    break;
                case RootFileKind::Sidecar:
                case RootFileKind::Other:
                    break;
            }
        }
        it.increment(ec);
        if (ec) {
            return std::unexpected("Cannot read '" + name + "': " +
                                   ec.message());
        }
    }
    // The walk's order is unspecified, so the files out of place are sorted
    // before the refusal names one: the same folder always refuses with the
    // same words, on any filesystem. (Both vectors are a handful of names and
    // the sort is free.)
    std::sort(out_of_place.begin(), out_of_place.end());

    // A SIDECAR'S NAME UNDER A STEM IS A FILE OUT OF PLACE (the rule at the
    // head of project_model.h), refused ahead of the wav count: first error
    // only, the first name in plain byte order. Single-quoted like its
    // sibling refusals in this function (the product's one quoting form); the
    // IMPERATIVE stands — this refusal IS the instruction.
    if (!out_of_place.empty()) {
        return std::unexpected("Move '" + out_of_place.front() +
                               "' out of the project folder");
    }
    // THE SOURCE IS THE FOLDER'S ONE WAV, under whatever name it has.
    if (wavs.empty()) {
        return std::unexpected("No wav in '" + name + "'");
    }
    if (wavs.size() > 1) {
        return std::unexpected("Several wavs in '" + name + "'");
    }
    GuiProjectSource out;
    out.name   = name;
    out.folder = folder;
    out.source = folder / wavs.front();
    return out;
}

std::vector<std::string> enumerate_project_names(
        const std::filesystem::path& projects_path) {
    // A MISSING OR UNREADABLE projects_path ANSWERS EMPTY, and a walk that
    // fails mid-way answers what it saw — an empty or short list to its
    // readers, neither of them a throw (directory_walk.h owns
    // the non-throwing walk; the entry query takes its error_code overload
    // here for the same reason). Startup has refused a folder that is not
    // there to list before it asks (startup_source below); the Projects
    // page asks in a running session, where a folder gone since lists
    // nothing.
    std::vector<std::string> names;
    std::error_code ec;
    for_each_directory_entry(projects_path, ec, [&names](
            const std::filesystem::directory_entry& de) {
        std::error_code entry_ec;
        if (!de.is_directory(entry_ec) || entry_ec) return;
        // A FOLDER THE DEVICE CONFIG CANNOT NAME IS NOT A PROJECT, whatever
        // its shape, because every successful open writes that name into
        // `last_project` (main.cpp) — so the ONE membership list every opening
        // road walks yields only names the config can carry. The grammar's own
        // owner answers (is_last_project_name, device_config.h); this walk
        // spells no rule of its own.
        std::string name = de.path().filename().string();
        if (is_last_project_name(name)) names.push_back(std::move(name));
    });
    // THE NATURAL ORDER (project_name_before, THE RULE at this file's head).
    std::sort(names.begin(), names.end(), [](const std::string& x,
                                             const std::string& y) {
        return project_name_before(x, y);
    });
    return names;
}

std::expected<std::optional<GuiProjectSource>, std::string> startup_source(
        const DeviceConfig& config) {
    const std::filesystem::path projects_path(config.projects_path);

    // THE PROJECTS FOLDER MUST BE THERE TO LIST (the declaration's one
    // refusal), asked first because every answer below is a reading of it: a
    // path that is no folder, then a folder whose listing will not open (a
    // mode this uid cannot read), each with the system's own words. The
    // iterator is a probe and reads no entry.
    std::error_code ec;
    if (!std::filesystem::is_directory(projects_path, ec)) {
        return std::unexpected("No projects folder at " +
                               projects_path.string() +
                               (ec ? " (" + ec.message() + ")" : ""));
    }
    const std::filesystem::directory_iterator probe(projects_path, ec);
    if (ec) {
        return std::unexpected("Cannot read the projects folder " +
                               projects_path.string() + ": " + ec.message());
    }

    // THE REMEMBERED PROJECT FIRST, silently falling through when the folder
    // it names is gone or invalid (the load-lenient class — the program wrote
    // the name; what happened to the folder since is ordinary use, not a hand
    // edit). A name that fails last_project's own grammar never reaches here:
    // the config reader refuses it at startup.
    if (!config.last_project.empty()) {
        auto remembered = resolve_project(projects_path / config.last_project);
        if (remembered) return std::optional<GuiProjectSource>(*remembered);
    }
    // Then the FIRST VALID project in the membership list's natural order.
    for (const std::string& name : enumerate_project_names(projects_path)) {
        auto candidate = resolve_project(projects_path / name);
        if (candidate) return std::optional<GuiProjectSource>(*candidate);
    }
    // NONE: the folder stands and holds no valid project, so the program
    // starts with no project.
    return std::optional<GuiProjectSource>();
}

std::optional<std::string> remove_project_folder(
        const std::filesystem::path& projects_path, const std::string& name) {
    // A NAME OF THE MEMBERSHIP ALONE, the empty one refused with the rest
    // (project_name_refusal: no slash, never "." or ".."), so the removal
    // never reaches past the one folder; every caller holds a listed name.
    if (auto why = project_name_refusal(name)) {
        return "refused to delete the project '" + name + "': " + *why;
    }
    const std::filesystem::path folder = projects_path / name;
    std::error_code ec;
    std::filesystem::remove_all(folder, ec);
    if (ec) {
        return "could not delete the project '" + folder.string() +
               "': " + ec.message();
    }
    return std::nullopt;
}

std::optional<std::string> rename_project_folder(
        const std::filesystem::path& projects_path, const std::string& from,
        const std::string& to) {
    // NAMES OF THE MEMBERSHIP ALONE (the removal's guard), so the rename
    // never reaches past the projects folder on either side.
    if (auto why = project_name_refusal(from)) {
        return "refused to rename the project '" + from + "': " + *why;
    }
    if (auto why = project_name_refusal(to)) {
        return "refused to rename the project '" + from + "' to '" + to +
               "': " + *why;
    }
    const std::filesystem::path old_folder = projects_path / from;
    const std::filesystem::path new_folder = projects_path / to;
    std::error_code ec;
    std::filesystem::rename(old_folder, new_folder, ec);
    if (ec) {
        return "could not rename the project '" + old_folder.string() +
               "' to '" + new_folder.string() + "': " + ec.message();
    }
    return std::nullopt;
}
