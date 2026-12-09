#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

// THE PROJECT'S SIDECAR SET AND ITS REQUIRED-FILE PREFLIGHT — the parser-domain
// core (architect approval 2026-09-16, the frozen-touch grant of 2026-09-15).
// A road that read the files one after another without it would refuse a
// PARTIAL set by whichever strict reader happened to run first, wearing that
// reader's cannot-open words, rather than by the set rule ahead of any
// parsing. Every road asks THIS, then reads.
//
// Nothing here parses, opens or writes: it is a stat of the set's three names
// and nothing else. The GUI's
// GuiFailure-composing wrapper is sidecar_set_presence (settings_io.h) and is
// the only thing that knows about cards.

// THE ONE LIST: the three files of a sidecar set,
// `<stem><extension>`, as the product writes them (the set is three since the
// magnification level markers column's deletion, architect approval
// 2026-09-23). TWO KINDS OF SET, ONE COMPOSITION (architect approval
// 2026-12-09, comment only): A PROJECT'S SET IS THE EMPTY STEM'S — the three
// fixed names `.warpmarkers`, `.phaseresetmarkers` and `.settings` in the
// project's folder, each extension below the whole file name, one project one
// set (the GUI's project model owns that rule and spells the stem,
// project_model.h); A BATCH CELL'S SET IS ITS CELL BASENAME'S — many cells
// share one batch folder, each a wav and its three under the cell's own stem
// (renders_dir.h). The project model's root rule (resolve_project), the
// required-file rule below, and the GitHub recheck's
// sidecar-path predicate (is_piece_sidecar_path, the filter the walk, a
// commit's tree listing and the pull hand to their libgit2 reads in
// git_repo.cpp) and checkpoint paths (history_diff.cpp) all read it (architect
// approval 2026-09-27, comment only), and its ORDER
// is the order the recheck indexes its per-sidecar arrays by (warp markers,
// phase reset markers, settings) — and the order the refusal below names its
// first missing member in.
inline constexpr const char* kSidecarExtensions[] = {
    ".warpmarkers", ".phaseresetmarkers", ".settings",
};
inline constexpr std::size_t kSidecarCount = std::size(kSidecarExtensions);

// ONLY WHAT IS REQUIRED IS CHECKED (architect approval 2026-09-23): the set's
// three members are required on every load, and ANY OTHER FILE beside the
// source — a `.magnificationlevelmarkers` left from when the set was four
// included — is unrecognized and unread on every road (the GUI's project open,
// the argument road, Revert, the picker's dry run, the render-entry
// batch cells, the history walk). Nothing is load-fatal for being a file the
// product does not recognize. (ONE NAME IN A PROJECT'S ROOT IS RECOGNIZED AND
// REFUSED, by the GUI's project model and not by this preflight: a member's
// extension under a stem, a file out of place there — project_model.h;
// architect approval 2026-12-09, comment only.)

// WHICH SIDECAR, NAMED ONCE (architect approval 2026-09-16): the three indices
// into the list above are the ONE SPELLING OF "WHICH SIDECAR" everywhere. A
// caller names the member and this header names the file, so the extension
// strings live in this header alone — the composer below, the recheck's
// per-sidecar arrays and every load, save and batch-cell path all go through
// an index. The static_asserts pin each name to its string, so reordering the
// list without reordering these fails the build rather than silently swapping
// two columns' files.
inline constexpr std::size_t kSidecarWarp       = 0;
inline constexpr std::size_t kSidecarPhaseReset = 1;
inline constexpr std::size_t kSidecarSettings   = 2;

static_assert(kSidecarCount == 3);
static_assert(std::string_view(kSidecarExtensions[kSidecarWarp]) ==
              ".warpmarkers");
static_assert(std::string_view(kSidecarExtensions[kSidecarPhaseReset]) ==
              ".phaseresetmarkers");
static_assert(std::string_view(kSidecarExtensions[kSidecarSettings]) ==
              ".settings");

// The set's i-th path beside `parent`/`stem`, `i` named by the constants
// above. THE ONE COMPOSITION, so no road spells a sidecar name by hand
// (architect approval 2026-09-16). AN EMPTY `stem` COMPOSES A PROJECT'S FIXED
// NAME, `parent/.settings` (the list's head, architect approval 2026-12-09,
// comment only); a batch cell hands its cell basename.
inline std::filesystem::path sidecar_path(const std::filesystem::path& parent,
                                          const std::string&           stem,
                                          std::size_t                  i) {
    return parent / (stem + kSidecarExtensions[i]);
}

// SIDECAR PRESENCE IS ONE PREDICATE (the ONE owner). "Present" is EXISTS — not
// "is a regular file": a load skips its template creation for anything standing
// at a sidecar's name and then hands that name to the strict reader, so a
// directory or a socket wearing a set's `.settings` name is a PARSE FAILURE
// and not an absence, and the answer has to be the same on every road that asks or a
// preflight would approve a load the reader then refuses. A stat that FAILS is
// neither present nor absent: it answers with THE SYSTEM'S OWN WORDS, PATH-FREE
// (the caller owns the spelling of the path — full on a terminal line, the
// folder-and-file way on a card).
inline std::expected<bool, std::string> sidecar_exists(
        const std::filesystem::path& p) {
    std::error_code ec;
    const bool here = std::filesystem::exists(p, ec);
    if (ec) return std::unexpected(ec.message());
    return here;
}

// THE REQUIRED-FILE RULE, ONE OWNER (architect 2026-09-15: "we never support
// legacy — strictly migrate to the new and require manual update"): a source's
// sidecar set is ALL OR NOTHING. `None` — no sidecar present at all — and `All`
// are the two verdicts; SOME AND NOT ALL is the Missing defect below, naming
// the first absent file in kSidecarExtensions order. The adversarial class:
// the GUI writes all three on every save and every new project's open, so a
// partial set is a hand-built or pre-rule folder, refused first error only
// (a crash between the three template writes aside, which the next open
// answers the same way). Every road CALLS this one owner.
//
// WHAT `None` MEANS IS THE CALLER'S, and the callers differ by what they
// are allowed to author: the GUI's source load treats it as a NEW PROJECT and
// writes the three templates; the render-entry load in place authors
// nothing at all, so for it None is simply "all three missing" and refuses.
enum class SidecarSetPresence { None, All };

struct SidecarSetDefect {
    enum class Kind {
        Missing,     // `path` exists nowhere and at least one sibling does
        Unreadable,  // the stat on `path` itself failed; `reason` is its words
    };
    Kind                  kind = Kind::Missing;
    std::filesystem::path path;
    std::string           reason;  // Unreadable only; path-free by contract
};

// The preflight: stat the three names and answer before anything is parsed.
// Pure but for the stats; no file is opened, read or created, and no name
// outside the set is asked (architect approval 2026-09-23).
inline std::expected<SidecarSetPresence, SidecarSetDefect>
sidecar_set_presence_core(const std::filesystem::path& parent,
                          const std::string&           stem) {
    std::size_t                          present = 0;
    std::optional<std::filesystem::path> first_missing;
    for (std::size_t i = 0; i < kSidecarCount; ++i) {
        const std::filesystem::path p = sidecar_path(parent, stem, i);
        auto here = sidecar_exists(p);
        if (!here) {
            return std::unexpected(SidecarSetDefect{
                SidecarSetDefect::Kind::Unreadable, p,
                std::move(here.error())});
        }
        if (*here) {
            ++present;
        } else if (!first_missing) {
            first_missing = p;
        }
    }
    if (present == 0)             return SidecarSetPresence::None;
    if (present == kSidecarCount) return SidecarSetPresence::All;
    return std::unexpected(SidecarSetDefect{SidecarSetDefect::Kind::Missing,
                                            *first_missing, {}});
}

// THE GIT-TREE DOMAIN ASKS THE SAME QUESTION AND CANNOT ASK IT HERE: the
// GitHub recheck's whole-set gate (load_commit_sidecars_strict,
// history_diff.h) requires the same three members of a COMMIT's tree, where
// "present" is a blob listed at the path rather than a name on this disk, and
// it refuses a partial set for the identical reason (a load-in-place is a
// whole-state replace, and inheriting some members from the checkpoint and the
// rest from nowhere composes a state no checkpoint ever was). Two domains, one
// rule, stated in both places on purpose — there is no filesystem to stat in
// that one.
