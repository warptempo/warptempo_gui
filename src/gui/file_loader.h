#pragma once

#include "app_state.h"
#include "audio.h"
#include "paint_handler.h"   // for GuiPaintHandler
#include "playback.h"
#include "platform.h"
#include "project_model.h"   // GuiProjectSource (the load request)
#include "viewport.h"

#include <filesystem>
#include <optional>
#include <string>

struct GuiTargetRender;
struct Selection;

// File-lifecycle operations, extracted from main.cpp's inline
// lambdas. Owns the audio-load → markers-parse → settings-parse →
// playback-init pipeline (load_file), the sole loader, invoked once per
// project from the startup tick of gui_main's loop: a project is opened by
// REBUILDING the object set around its source (the reopen loop, main.cpp),
// never by loading into a standing one, so a failed load exits rather than
// reverting to a blank window — and it can fail only by a change on disk
// between the Open project picker's dry-run below and the load.
struct GuiFileLoader {
    AppState&          app;
    GuiAudio&          audio;
    GuiPlatform&       gui;
    GuiPlayback&       playback;
    Viewport&          viewport;
    GuiTargetRender&   target_render;
    // The load re-clamps the zoom and the viewport against the strip
    // geometry through GuiPaintHandler::on_resize, the same
    // geometry-and-cache rebuild path a window resize takes.
    GuiPaintHandler&   paint_handler;
    Selection&         selection;

    GuiFileLoader(AppState&          app_,
                  GuiAudio&          audio_,
                  GuiPlatform&       gui_,
                  GuiPlayback&       playback_,
                  Viewport&          viewport_,
                  GuiTargetRender&   target_render_,
                  GuiPaintHandler&   paint_handler_,
                  Selection&         selection_)
        : app(app_),
          audio(audio_),
          gui(gui_),
          playback(playback_),
          viewport(viewport_),
          target_render(target_render_),
          paint_handler(paint_handler_),
          selection(selection_) {}

    // THE LOAD TAKES THE RESOLVED PROJECT, not a bare path: the project's NAME
    // is the folder's name under the projects path (project_model.h) and is a
    // fact the caller already holds, so the load is HANDED it rather than
    // deriving one from the source's parent — a derivation that answers a
    // different name whenever a link is in the way. The source is the same
    // object's `source`, so the pair can never be mismatched.
    // `held_display_width_px` is the PROCESS's held display width (gui_main
    // owns it beside the device config): 0 until the first project's load,
    // which writes gui.display_width_px() into it (the window's width when the
    // platform has no figure yet); every load then computes its source's
    // working column from it (working_column_frames, app_state.h), so the
    // column never re-derives on a resize, a mode change or a later open.
    bool load_file(const GuiProjectSource& project, int& held_display_width_px);
};

// THE DRY-RUN IS THE REAL LOAD'S FAILURE VOCABULARY MINUS THE DECODE
// (architect 2026-08-27, with the project model) — the rule, stated here once:
// EVERY DETERMINISTIC REFUSAL load_file CAN RAISE FROM WHAT THE PROBE AND THE
// SIDECARS ALREADY KNOW IS RAISED HERE FIRST. The Open project picker's open
// act asks this BEFORE anything is torn down, so a project that would refuse
// in load_file refuses in the picker instead — its first error on the status
// line, the picker still open and the old session still standing — and the
// reopened
// session's load can then fail only on a CHANGE ON DISK between this check and
// that load, which is the adversarial class and takes load_file's own fatal
// exit — WITH ONE STANDING GAP the dry-run cannot see (recorded 2026-09-02,
// ADVERSARIAL by his rubric and left as it is):
// a NEW project whose folder is not writable passes here — nothing is
// created at this stage, and the load's own template creation is advisory —
// and then dies at load_file's strict read of the sidecar that was never
// written, whose sentence names the missing file rather than the failed
// create. An unwritable folder under his own projects path is not a
// supported state, so no writability probe was added. It writes nothing and keeps nothing: every parsed value is discarded.
// Returns the first refusal's one line, or nothing when the load would succeed.
// A second boundary for the load's own class-1 refusals within one product,
// justified as shared implementation: it adds no predicate, every arm CALLING
// the owner the load calls, so nothing is re-derived and nothing can drift.
//
// THE INVENTORY, walked in load_file's own order, each refusal through the same
// owner the load calls, so the words are the load's words — WITH ONE
// DELIBERATE EXCEPTION, the STEREO arm, whose card is a proper sentence
// ("The source is not stereo (N channels)") where the load's stderr line is
// the terminal's own "N channels (stereo sources only)": a card is prose and
// a diagnostic is not, the capitalization sweep's rule (recorded 2026-09-02;
// the verdict is identical, only the wording differs):
//
//   (NO PEAKS-CACHE PATH REFUSAL opens the load's walk, 2026-09-02, and none
//   is mirrored here: it has no producer, every source being the project
//   model's own answer, the folder's one `.wav` by that model's exact-name
//   rule (project_model.h).)
//
//   * `audio_probe` — the container magic and the malformed-but-recognized WAV
//     diagnostics. Mirrored (the load's convert-once acquisition hint is the
//     terminal's alone).
//   * the 44100 sample-rate floor. Mirrored.
//   * the stereo-only channel count. Mirrored.
//   * `GuiAudio::load`, the full decode. Its ALLOCATION arm is mirrored — the
//     `checked_audio_sample_count` ceiling (wav_io.h) asked of the probed frame
//     and channel counts, a pure shape check needing no bytes. Its other arms
//     are THE DECODE ITSELF (an unstattable file, a truncated or unreadable
//     payload) and are deliberately not mirrored: a wav the probe accepts and
//     the decoder refuses is a corrupt-media fault of the class the load's own
//     exit answers.
//   * THE REQUIRED-FILE RULE (architect 2026-09-15), through the load's own
//     owner `sidecar_set_presence` (settings_io.h): all three sidecars — the
//     folder's three fixed names, project_model.h's head — or
//     none, any other file beside the source unread, presence being
//     `sidecar_present`'s EXISTS — so a non-regular object at a sidecar's name
//     is a parse failure here exactly as it is there — a partial set refusing
//     "Missing '<file>'", a stat that fails refusing in the system's words, and a set with no sidecar at all
//     being what the load will template, so a new project passes trivially.
//     Mirrored.
//   * the two STRICT marker readers and the STRICT whole-file settings
//     schema, on an existing set. Mirrored.
//   * `render_output_source_collision`, the source-clobber predicate, asked
//     of the source's path alone (the deliverable named by its folder,
//     architect approval 2026-12-09), on an existing set. Mirrored.
//   * `first_past_eof_wall_defect`, the six walls, against the probe's frame
//     count and rate (with no settings on disk the load's own full-window stamp
//     is what the walls see, which is inside them by construction). Mirrored.
//
// WHAT THE LOAD DOES THAT IS NOT A REFUSAL needs no arm here and has none: the
// template creation is advisory, a crossed trim pair NORMALIZES to the full
// window, a target-view restore that will not build forces source view
// silently, and a failed playback init only disables playback.
//
// EVERY REASON IT RETURNS IS TWO CLAUSES (GuiFailure, failure.h): the
// display is a NOTIFICATION CARD'S ONE LINE (the picker's third refusal), so
// a path in it names THE PROJECT FOLDER AND THE FILE and never the projects
// path — shown_project_path, device_config.h, the basename rule's one
// composer (failure.h) — and the diagnostic, which the picker prints on
// stderr, names the full path.
std::optional<GuiFailure> source_load_dry_run(
    const std::filesystem::path& source);

// THE SAME DRY RUN WITH THE SIDECARS READ FROM `sidecar_dir` in place of the
// source's own folder — every other term unchanged: the source is probed where
// it is, the render-output collision is asked against its real path, and the
// walls are its frame count and rate. Its one caller is the pull's RELOAD
// (GuiInputHandler::execute_history_pull, through run_history_pull's reopen
// gate), which stages the upstream's three sidecars for the open piece, under
// their fixed names, in a scratch folder named like the piece's own, so the
// reopen the pull promises
// is judged by the very checks the Revert road will run BEFORE the pull writes
// anything. A sentence naming a sidecar names it by `sidecar_dir`'s leaf and
// the file — the piece's folder name, by that staging.
std::optional<GuiFailure> source_load_dry_run(
    const std::filesystem::path& source,
    const std::filesystem::path& sidecar_dir);

// THE SAME DRY RUN OF A DROPPED FILE, STAGED BUT NO PROJECT'S YET (architect
// 2026-12-08; file_drop.h's head): `staged` the staging file
// (drop_staging_path), judged as the load would judge a NEW project's
// source. AN OFFERED FILE HAS NO SIDECARS, AND THE AUDIO ALONE IS READ: no
// folder is asked for a set (the staging file lies directly under the
// projects path, where the three fixed names would be no project's), so the
// audio's own refusals are the whole of it — the probe, the rate, the
// channels, the allocation's ceiling — and the walls see the full window a
// new project's first open stamps. ITS
// SENTENCES NAME NOTHING FALSE: the staging file is no project's file, so
// where the other forms' display names the source by its project's folder
// and file, this one's names no file ("Source open failed: <the probe's
// words>"); its diagnostic, the stderr line's, still names the full staged
// path. Its one caller is the drop's judge (GuiInputHandler::
// finish_drop_copy).
std::optional<GuiFailure> offered_source_dry_run(
    const std::filesystem::path& staged);

// THE SCORE'S TABLE READ FOR THE OPEN PIECE (architect 2026-10-26 night:
// "score should not be load-fatal"): the project's own `score/` folder
// under `project_folder` (score_folder_of; architect 2026-12-09, no key
// names another), score_pages.h's three outcomes — no pages.txt is no
// score, silently; a malformed or unreadable pages.txt or a page's file
// missing is no score and ONE stderr line, the SCORE key grey — into
// AppState::score, and then the soundtrack restarted for it
// (score_folder_changed). Never refuses.
// ITS CALLERS: seat_score_from_disk below, right after the score viewer's
// own file has set the four keys; and A DROPPED SCORE'S SEAT on the open
// project (architect 2026-12-08: "whatever the load read of the old score is
// read again"; GuiInputHandler::seat_added_score). None runs with the viewer
// standing (score_folder_changed's precondition: the load opens none, the
// drop's take-up closed it and neither the add score list nor the progress
// page lets it open, and the score's Delete closes it first).
void read_score_table(AppState& app,
                      const std::filesystem::path& project_folder);

// THE PIECE'S WHOLE SCORE STATE READ FROM DISK: the score viewer's own file
// (score_viewer_file.h's three outcomes — absent and malformed both the
// defaults, malformed with its one line) into the four keys, each tab's
// remembered position applied verbatim like the playhead (the viewer clamps
// at use, score_viewer.h), then the table (read_score_table). ITS TWO
// CALLERS: the load (GuiFileLoader::load_file), and THE SCORE'S DELETE after
// its removal (GuiScoreViewer::confirm_delete; architect 2026-12-09), so
// what the piece shows is what the disk holds — no score and the range and
// positions 0 where the folder went, whatever a failed removal left
// otherwise, never a guess.
void seat_score_from_disk(AppState& app,
                          const std::filesystem::path& project_folder);

// Apply a parsed settings file's engine block and the scalar session prefs
// (active_audio_view, active_markers_view, active_tab_view) into `app`. VALUES ONLY — no side effects: the
// caller runs on_resize itself, owning its own side-effect timing. (The
// per-DEVICE values — the scale (the display's density), projects_repo —
// are gui_main's, applied before the window exists; a source load writes
// none of them.) THE SOURCE LOAD IS THE ONLY CALLER (2026-08-24): a load in place
// applies only what its undo entry restores — the two marker columns and the
// engine block — and none of a file's view keys, tab bands and session prefs
// (the rule is stated at
// GuiInputHandler::apply_recipe_in_place, input_handler.h). The routine stays a
// named routine rather than folding into load_file: it is the whole-file
// values-only apply, and that is one act worth reading as one. SettingsFile is
// visible here via app_state.h -> settings_file.h.
// THE VIEWPORT IS FOR ONE THING AND NOTHING ELSE: this routine
// is the product's ONLY wholesale write of the three active-view fields, so it
// carries the seated pinch's clear (clear_touch_zoom_seat, input_handler.h,
// whose declaration owns the membership) with its own damage. That is a
// lifecycle end rather than a side effect a caller could time differently, so
// the values-only contract above stands.
void apply_settings_engine_and_prefs(AppState& app, Viewport& viewport,
                                     const SettingsFile& sf);
