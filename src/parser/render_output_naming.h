#pragma once

#include <filesystem>
#include <optional>
#include <string>

// Composition of a render's on-disk output path from a directory and a name
// stem. Wav is the only render output, so a render composes exactly one path,
// the `.wav` deliverable NAMED BY ITS PROJECT'S FOLDER (architect approval
// 2026-12-09). Parser-side, beside the settings schema, so every road that
// renders or reads a deliverable composes identical
// paths from one implementation.

// THE DELIVERABLE'S FOLDER NAME: `archive`, ONE FLAT FOLDER BESIDE THE
// PROJECTS FOLDER, holding the final render of every project (architect
// 2026-12-08: "create a sibling folder to projects ... Archive would have no
// subfolders. It would just be a place where all of the final renders are
// placed"; the name, "yes, archive"; architect approval 2026-12-08). The
// project root holds the source and its sidecars and no output at all; the
// folder-named wav and its `.fingerprint` stand in the archive, and the
// project's disposable batch cells stay in its own `tmp/`, whose name
// renders_dir.h keeps — the batch cells are renders_dir.h's, and this owner
// names only the deliverable's folder. What stands in the archive and what
// removes a file from it is stated once, at renders_dir.h's head.
// project_model.h owns the project-layout ruling.
inline constexpr const char* kDeliverableFolderName = "archive";

// The deliverable's directory: THE FOLDER NAMED `archive` BESIDE THE PROJECTS
// FOLDER. The source's parent is its project's folder, that folder's parent
// is the projects folder, and the archive stands in the projects folder's
// parent: `<source parent>/../../archive`, an empty parent (a bare filename)
// read as ".". COMPOSED PURELY FROM THE PATH AS GIVEN — no filesystem query —
// and SPELLED LEXICALLY NORMAL, so the two `..` are resolved in the spelling:
// `<root>/projects/550 - 1/x.wav` gives `<root>/archive`, and a relative path
// keeps the relative spelling the same arithmetic yields (`x.wav` gives
// `../../archive`, `550 - 1/x.wav` gives `../archive`). A path with fewer
// than two parents above the source climbs as far as its spelling lets it:
// an absolute one stops at the root (`/x.wav` gives `/archive`), a relative
// one goes on in `..`. Every road that renders or reads a deliverable
// composes it here and nowhere else, so one command's deliverable lands in one
// place whichever road produced it, and this arithmetic answers every shape of
// path. (architect approval 2026-12-08)
std::filesystem::path render_output_directory(
    const std::string& source_audio_path);

// THE NAMING STEM FOR THE DELIVERABLE: THE NAME OF THE FOLDER THAT HOLDS THE
// SOURCE, its project's folder (architect approval 2026-12-09: "the tablet
// should just use the folder name as the render output name. The project,
// 550-1.wav, that would be the output render name"; the archive's name for it
// "Confirmed"): `<root>/projects/550 - 1/x.wav` gives `550 - 1`, so the
// deliverable is `<root>/archive/550 - 1.wav`. The folder is the piece's
// identity already (project_model.h's head). COMPOSED PURELY FROM THE PATH AS
// GIVEN — no filesystem query — as render_output_directory beside it is: the
// last component of the source's parent as spelled. A path with no named
// parent — a bare file name (`x.wav`), or one directly under the root
// (`/x.wav`) — gives the EMPTY stem and so the deliverable `<archive>/.wav`;
// no project the GUI opens has that shape (its source lies in
// `<projects_path>/<name>/`), so nothing guards it. The fingerprint sidecar
// and the .peaks cache are not composed here — they follow the output path
// directly.
std::string render_output_stem(const std::string& source_audio_path);

// The wav render's output path, composed as `dir / (stem + ".wav")`.
std::filesystem::path compose_render_output_path(
    const std::filesystem::path& dir,
    const std::string& stem);

// The staging name a deliverable publishes through: the final path's spelling
// with ".tmp" appended (path string plus ".tmp", never an extension swap).
// Every deliverable publication — the GUI's wav engine path and reuse rungs
// (architect approval 2026-09-27, comment only) — writes under this name
// first and rename-publishes to the final name. This is the single owner of
// the staging spelling, so no road can drift from another, and
// render_output_source_collision below checks this staging name against the
// source alongside the final.
std::string render_staging_path(const std::string& final_path);

// Source-clobber guard. The render output must never overwrite the source
// audio itself. Composes the single-render deliverable wav path exactly as a
// render dispatch does (compose_render_output_path over
// render_output_directory / render_output_stem) and returns it when it
// resolves to the source, or nullopt when it does not collide — and its
// render_staging_path sibling is checked as well: publication opens the
// staging name with a truncating write BEFORE the render completes, so a
// staging name that resolves to the source destroys it just as surely as a
// final-name collision would (an existing staging file that is a symlink or
// hard link to the source). When the staging name is the collider, the
// returned path is the staging path itself, so the boundary diagnostics name
// the true colliding path. Two arms answer: std::filesystem::equivalent, an
// inode match that only succeeds when both paths exist, and beside it the
// lexically_normal spelling comparison. An empty source path yields nullopt.
// It reads the source's path alone, the deliverable being named by the
// source's folder (architect approval 2026-12-09), so no setting can move it.
//
// WHAT THE PREDICATE GUARDS, with the deliverable composed in the archive
// beside the projects folder (architect approval 2026-12-08) under its
// project's folder name (architect approval 2026-12-09). THE SPELLING ARM
// matches only where the archive's two `..` cannot climb: the composed path is
// `<archive>/<folder>.wav`, and wherever the source has two folders above it
// the archive stands beside the projects folder and the composed path is one
// component SHORTER than the source's spelling — never equal (and a relative
// source with fewer folders above it composes a path that opens on more `..`
// than its own). The one normal spelling that matches is a source named
// `archive.wav` standing directly in a folder named `archive` at the
// filesystem root, `/archive/archive.wav`, where `/archive/../..` stops at `/`
// and the archive is that folder itself; its staging sibling,
// `/archive/archive.wav.tmp`, is no name the project model reads as a source.
// No project the GUI opens has that shape (its source lies in
// `<projects_path>/<name>/`, and the projects path itself lies inside the
// app's own folder, so the archive is `<app files>/archive`), and a source of
// that shape is refused there rather than overwritten. THE INODE ARM fires
// only when both paths already exist, and what keeps it reachable is a link
// made outside the app: an `archive` that is a symlink to the project folder
// (its `<folder>.wav` is then the source when the source is named after its
// folder — the drop's own fallback name, `<project>.wav`,
// dropped_source_file_name), or an `<archive>/<folder>.wav` (or its staging
// sibling) that is a hard link or symlink to the source. That is a real way
// to lose the source, so the predicate and its two boundary refusals stay.
//
// WHAT THE REFUSAL DOES NOT COVER, RECORDED (architect 2026-09-02; retold for
// the archive, architect approval 2026-12-08, and for the folder-named
// deliverable, architect approval 2026-12-09): the dispatcher deletes the
// deliverable pair on a FAILED archival render, and this refusal is one of the
// six producers that fail BEFORE the up-to-date rung — so under the inode
// arm's first shape (`archive` a symlink to the project folder, the source
// named `<folder>.wav`) the refusal fires and the removal then resolves
// through that same symlink and unlinks the source. It is reachable only by
// symlink work done outside the app after the load, and it is ACCEPTED
// ADVERSARIAL BREAKAGE on his rubric — adversarial use hardfails and we move
// on. The promise this predicate makes holds for every road the app offers: a
// colliding deliverable is refused rather than overwritten, at both surfaces.
//
// Two boundary callers refuse a collision at their own surface: the GUI
// loader at load and its dry run (a source whose deliverable would land on
// itself is refused first-error at the load boundary, the one gate, so a
// file set is loadable on both roads or neither). The `'`
// load-in-place roads skip THIS CHECK and nothing else (retold 2026-09-02;
// architect approval 2026-09-02, comment-only — the older wording said they
// "trust" the entry, which reads wider than the truth): they run the strict
// sidecar readers and the domain walls exactly as a load does, and only the
// collision is left unasked, because the predicate reads the source's path
// alone, which a load in place does not change. Separately, the render
// worker is the breach backstop — its own inode-level check, not this
// predicate: it composes batch-folder paths too and covers write-time races
// only the worker can see, keeping its own exists-gated check.
std::optional<std::filesystem::path> render_output_source_collision(
    const std::string& source_audio_path);
