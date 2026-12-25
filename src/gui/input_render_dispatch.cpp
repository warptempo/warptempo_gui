#include "input_handler.h"

#include "directory_walk.h"     // the one non-throwing listing walk
#include "phaseresetmarkers.h"
#include "render_cache.h"          // fingerprint_sidecar_path
#include "render_output_naming.h"  // the deliverable's path composition
#include "render_pipeline.h"
#include "settings_io.h"
#include "time_format.h"
#include "value_format.h"
#include "warp_frame_map_view.h"
#include "warpmarkers.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

// GuiInputHandler render-dispatch / batch-lifecycle methods
// (snapshot_current_authoring_state, the two cell allocators,
// finalize_render_run, start_render_batch, dispatch_next_batch_entry,
// on_batch_entry_complete, render_bpm_sweep), grouped here to keep
// input_handler.cpp focused on the event entry points.

// (max_renders_batch_index lives in renders_dir.h, whose comment lists its
// call sites; this file's reach it unqualified through its own include of
// input_handler.h, which includes renders_dir.h.)

// THE FAILED RENDER'S OWN REMOVAL (architect 2026-09-02) — one body, two
// subjects: the deliverable pair in the archive and a batch cell's file set
// under its `tmp/` folder. Every path is COMPOSED from its own owner
// (compose_render_output_path, render_staging_path, fingerprint_sidecar_path;
// a cell's whole set through batch_cell_file_set, renders_dir.h) and never
// found by walking the folder: a failure removes what THIS render was to
// write and nothing that happens to sit beside it.
//
// A MISSING FILE IS THE ORDINARY CASE, not an error — most failures return
// before anything is written, and do_render unwinds a good deal of the rest
// itself — so a `remove` that finds nothing is silent. A removal that FAILS
// is one stderr line and nothing else: it is a defensive arm (the folder is
// the product's own, under the project the user just rendered from), and the
// card the caller raises has already said the render failed.
static void remove_failed_render_files(
        const std::vector<std::filesystem::path>& paths) {
    for (const std::filesystem::path& p : paths) {
        std::error_code ec;
        std::filesystem::remove(p, ec);
        if (ec) {
            std::fprintf(stderr,
                "warptempo_gui: Could not remove '%s': %s\n",
                p.string().c_str(), ec.message().c_str());
        }
    }
}

// A failed CELL's whole file set, the cell's one enumeration
// (batch_cell_file_set, renders_dir.h), composed from the cell's folder and
// basename, which the dispatch captures before the request is moved onto the
// worker.
static void remove_failed_batch_cell(const std::string& batch_folder,
                                     const std::string& batch_basename) {
    if (batch_folder.empty() || batch_basename.empty()) return;
    remove_failed_render_files(batch_cell_file_set(
        std::filesystem::path(batch_folder), batch_basename));
}

AuthoringSnapshot GuiInputHandler::snapshot_current_authoring_state() const {
    AuthoringSnapshot s;
    s.active_tab        = app.active_tab_view;
    s.trim_begin_frame    = app.trim.begin_frame;
    s.trim_end_frame      = app.trim.end_frame;
    // Session prefs the per-entry .settings writer needs, captured live at
    // dispatch so the file carries the session's real values. The column is
    // taken VERBATIM: the entry's file is an active_audio_view=T state, and
    // both columns pair with target.
    s.active_markers_view = app.active_markers_view;

    // Browse position, captured on the TARGET axis (the entry's .settings is
    // an active_audio_view=T state). Zoom rides through unchanged; the
    // playhead and viewport express where the user was AT THIS DISPATCH.
    s.view_zoom_level = app.zoom_level;
    if (app.active_audio_view == 'T') {
        // Already target-axis: take the live values verbatim. A SWEEP CELL
        // REACHES THIS ARM — a grid iteration's always (the mode lives in
        // target view alone, AppState::iteration_mode_enabled), a BPM
        // iteration's where its form was opened in target view (architect
        // 2026-12-24) — and it diverges here — the
        // cell's own per-cell markers describe a different map than the live
        // one these values are expressed in — with the same answer: the wav-arm
        // writer clamp brings an out-of-domain browse position back in.
        s.view_viewport_start_frame = app.viewport_start_sample;
        s.view_playhead_frame       = app.playhead_cursor_sample;
    } else {
        // Source view: forward-map the playhead through the live target map
        // the same way switch_active_audio_view_to translates it, and keep
        // its screen column as that switch's anchor does where the playhead
        // is on screen (its playhead arm, here always), so the captured
        // position is the target image of the playhead with its screen
        // column preserved. At dispatch
        // the live stores equal the request's stores for plain dispatches,
        // so the live map IS the entry's axis. (A BPM iteration's cell
        // dispatched from source view rewrites its markers per cell and
        // reaches this arm: its position is the live map's image, the target
        // arm's divergence and its answer, the writer's clamp. A grid
        // iteration's never reaches it, the mode living in target
        // view alone.) If the live map cannot build (tripwire-class only),
        // fall back to the untranslated live values: the writer clamp keeps
        // them in-domain, and such a dispatch would surface the worker's own
        // resolve->build stderr refusal.
        const int64_t src_total = audio.total_frames();
        const TargetWarpFrameMapCache& c = target_view_warp_frame_map_cached(
            app, audio.sample_rate(),
            static_cast<long>(src_total));
        if (c.build_error.empty()) {
            // Forward-map the playhead, banker's-rounded, exactly as the
            // toggle does.
            const int64_t ph = app.playhead_cursor_sample < 0
                                   ? 0 : app.playhead_cursor_sample;
            const int64_t tph = static_cast<int64_t>(std::nearbyint(
                map_source_to_target(static_cast<double>(ph),
                                     c.warp_frame_map)));
            s.view_playhead_frame = tph;

            // Derive the viewport so the translated playhead keeps its
            // pre-flip screen column at the unchanged zoom: the zoom being
            // one level in both domains, the column's offset in frames is the
            // same on both sides, so the target-domain start is the
            // translated playhead less the playhead's offset from the source
            // viewport.
            s.view_viewport_start_frame =
                tph - (app.playhead_cursor_sample - app.viewport_start_sample);
        } else {
            s.view_viewport_start_frame = app.viewport_start_sample;
            s.view_playhead_frame       = app.playhead_cursor_sample;
        }
    }
    return s;
}

void GuiInputHandler::attach_shared_render_resources(RenderRequest& req) {
    req.render_cache        = &target_render.render_cache;
    req.source_samples      = audio.samples_shared();
    req.source_load_size  = audio.source_load_size();
    req.source_load_mtime = audio.source_load_mtime();
}

bool GuiInputHandler::allocate_miscellaneous_cell(std::string& out_folder,
                                                  std::string& out_basename) {
    // The source path is process-immutable, so deriving the batch root here
    // equals deriving it at command time.
    const std::filesystem::path queue_root =
        project_batch_root(app.source_audio_path);

    // Append into the most-recent misc folder, else start a new one at the
    // shared first-index convention (max_index + 1 == 1 when empty). The
    // token is kMiscBatchTag's (renders_dir.h, THE BATCH FOLDERS' TOKENS): a
    // folder of another token is never appended into, so a newest folder
    // standing under any other name makes the next `<N + 1>_misc`.
    const RendersBatchScan scan = max_renders_batch_index(queue_root);
    std::filesystem::path target_folder;
    if (!scan.max_index_folder_name.empty() &&
        is_misc_batch_folder(scan.max_index_folder_name)) {
        target_folder = queue_root / scan.max_index_folder_name;
    } else {
        target_folder = queue_root / (std::to_string(scan.max_index + 1) +
                                      "_" + kMiscBatchTag);
    }

    std::error_code ec;
    std::filesystem::create_directories(target_folder, ec);
    if (ec) {
        // THE CARD IS THIS BODY'S, not its callers' (architect 2026-08-30):
        // TWO roads allocate a cell — the Render key's tap (the miscellaneous
        // arm of handle_render_dispatch_keys) and the
        // worker-idle pump's late binding — and both refuse for exactly this
        // reason and add none of their own, so one card here is one card per
        // press on either. Both clauses are the batch folders' one composer's
        // (render_folder_creation_failure, renders_dir.h, whose comment
        // lists its callers): the
        // stderr line keeps the whole path under this road's tag, the card
        // names the folder.
        const GuiFailure f = render_folder_creation_failure(
            "render-miscellaneous", target_folder, ec);
        std::fprintf(stderr, "warptempo_gui: %s\n", f.diagnostic.c_str());
        notifications.notify(AppState::NotificationClass::Normal, f.display);
        return false;
    }

    // Next cell index inside the target folder: max+1 over `<digits>.wav`,
    // starting at 1. Non-numeric wav names are ignored (misc cells are
    // authored only here, always bare-integer names).
    int max_cell = 0;
    for_each_directory_entry(target_folder, ec, [&max_cell](
            const std::filesystem::directory_entry& fe) {
        std::error_code entry_ec;
        if (!fe.is_regular_file(entry_ec) || entry_ec) return;
        if (fe.path().extension() != ".wav") return;
        const std::string stem = fe.path().stem().string();
        if (stem.empty()) return;
        bool all_digits = true;
        int  v          = 0;
        for (char c : stem) {
            if (c < '0' || c > '9') { all_digits = false; break; }
            v = v * 10 + (c - '0');
        }
        if (!all_digits) return;
        if (v > max_cell) max_cell = v;
    });

    out_folder   = target_folder.string();
    out_basename = std::to_string(max_cell + 1);
    return true;
}

// THE TRIM PRESET'S FOLDER (architect 2026-11-25: "A new render all always
// creates a new folder, even if the last folder create was a presets
// folder"; the contract at the declaration): the plain Render joins the
// newest folder when it is a presets folder, else makes `<max+1>_presets`;
// Render All always makes the new one. The miscellaneous allocator's shape,
// its card this body's for its reason (one card per press on either road).
bool GuiInputHandler::allocate_trim_preset_folder(bool always_new,
                                                  std::string& out_folder) {
    const std::filesystem::path queue_root =
        project_batch_root(app.source_audio_path);
    const RendersBatchScan scan = max_renders_batch_index(queue_root);
    const std::filesystem::path target_folder =
        !always_new && !scan.max_index_folder_name.empty() &&
                is_trim_presets_batch_folder(scan.max_index_folder_name)
            ? queue_root / scan.max_index_folder_name
            : queue_root / (std::to_string(scan.max_index + 1) + "_" +
                            kTrimPresetsBatchTag);
    std::error_code ec;
    std::filesystem::create_directories(target_folder, ec);
    if (ec) {
        const GuiFailure f = render_folder_creation_failure(
            "render-presets", target_folder, ec);
        std::fprintf(stderr, "warptempo_gui: %s\n", f.diagnostic.c_str());
        notifications.notify(AppState::NotificationClass::Normal, f.display);
        return false;
    }
    out_folder = target_folder.string();
    return true;
}

// THE TRIM PRESET'S CELL (architect 2026-11-25: "single render always uses
// the n+1 index b/c it's appended a foder"; the contract at the
// declaration): the plain Render's folder (allocate_trim_preset_folder,
// joining the newest presets folder) and the next number in it, n + 1 over
// every wav the listing numbers (render_cell_number, the listing's own
// parse), 1 in a new or empty folder. The number is the bare integer, the
// miscellaneous cell's: the player orders by the parsed number, never the
// text, so no padding is needed for the order, and in a folder Render All
// made n + 1 already has its widest number's digits.
bool GuiInputHandler::allocate_trim_preset_cell(const std::string& name,
                                                std::string&       out_folder,
                                                std::string&       out_basename) {
    std::string folder;
    if (!allocate_trim_preset_folder(/*always_new=*/false, folder))
        return false;
    int max_cell = 0;
    std::error_code ec;
    for_each_directory_entry(std::filesystem::path(folder), ec, [&max_cell](
            const std::filesystem::directory_entry& fe) {
        std::error_code entry_ec;
        if (!fe.is_regular_file(entry_ec) || entry_ec) return;
        if (fe.path().extension() != ".wav") return;
        const std::optional<int> v =
            render_cell_number(fe.path().stem().string());
        if (v && *v > max_cell) max_cell = *v;
    });
    out_folder   = std::move(folder);
    out_basename = std::to_string(max_cell + 1) + "_" + name;
    return true;
}

void GuiInputHandler::finalize_render_run() {
    app.queue_running          = false;
    app.queue_cancel_requested = false;
    // THE RUN'S LAST WORD ON `tmp/` AND THE ARCHIVE IS ON DISK (a batch's
    // failed cells and its unlisted folder already removed, a single run's
    // failed pair and its cell's unlisted folder too; both callers call this
    // after every add and every removal of theirs): the Play Renders key's
    // remembered answers are refreshed here, every run's one terminal
    // (architect 2026-12-07; the enumeration at
    // AppState::RenderPlayer::renders_to_play).
    render_player.refresh_remembered_renders();
    // Worker is now idle — pump the deferred work. maybe_dispatch_pending
    // offers the beat to a parked archival command first, a slot no run
    // leaves armed (no render command arrives under the progress page the
    // run stands under), then to a pending target render the park left
    // queued behind this run (on_render_done's state table, target_render.cpp).
    target_render.maybe_dispatch_pending();
}

void GuiInputHandler::maybe_reestablish_target_buffer() {
    if (app.active_audio_view == 'T' && !target_render.is_updating() &&
        (target_render.is_dirty() || app.target_buffer_frames <= 0)) {
        // Re-establish the target buffer only when it is actually
        // stale or empty/cold. An archival render never touches
        // target_buffer, so a clean, bound buffer needs no
        // re-establishment: calling ensure_ready() there would trip
        // its defensive stop and cut an in-progress target audition
        // for a fully redundant rebind of the same buffer at the same
        // anchor. When re-establishment IS wanted, ensure_ready() may
        // fill from the shared cache when the just-rendered
        // fingerprint is already registered, or render the current
        // target state if the state changed or the freshly rendered
        // entry is still registering on the writer thread. That miss
        // is benign; if finalize_render_run just launched a pending
        // target render, is_updating() is true and we leave it alone.
        // IS_UPDATING() IS THE WHOLE GATE ON THE WORKER: both callers run
        // after finalize_render_run, whose run is over (the commanded
        // session's completion is the one this call stands in), and whose
        // pump can start only a preview (its parked-command slot is empty at
        // every run's end: every park is made at a render command's press,
        // and no render command arrives under the progress page the run
        // stands under), which is_updating() sees. The buffer
        // re-establishment happens through the launched session's own
        // completion path (a preview completion rebinds itself).
        target_render.ensure_ready();
    }
}

void GuiInputHandler::dispatch_single_archival_render(RenderRequest req) {
    app.queue_cancel_requested = false;
    app.queue_running          = true;
    // THE SINGLE RENDER STANDS UNDER THE PROGRESS PAGE, ONE ENTRY (architect
    // 2026-12-08; the rule at AppState::BatchProgress's head): opened here
    // with the run, start_render_batch's own seat, or already standing,
    // opened at the park when this render waited out a killed one
    // (kill_running_render_and_park), the opener keeping that session.
    open_batch_progress(1);
    // WHICH FOLDER THIS REQUEST PUBLISHES INTO, read before the move: an empty
    // batch_folder selects the deliverable naming convention inside do_render
    // (`<archive>/<project folder>.wav`), a set one a batch cell under `tmp/`. It is
    // the whole of the failed render's removal's membership below —
    // the Render key's hold, the final render,
    // is the deliverable arm, and its tap's miscellaneous cell and
    // the trim presets list's Render's cell (architect 2026-11-25), which
    // arrive here with their folder late-bound, are not: a batch cell
    // publishes its cell and nothing else, and its audio is never the live
    // target view's (an archival render never touches target_buffer,
    // maybe_reestablish_target_buffer) nor the project's deliverable (the three
    // presses at handle_render_dispatch_keys' head).
    const bool publishes_deliverable = req.batch_folder.empty();
    // THE PAIR THIS REQUEST WOULD PUBLISH, composed from the REQUEST's own
    // source path (its folder names the deliverable, render_output_stem;
    // architect approval 2026-12-09) and read before the move for the same
    // reason the flag above is: the failure arm below removes what this
    // render was to write, and the request is what it wrote under.
    const std::filesystem::path deliverable_wav =
        publishes_deliverable
            ? compose_render_output_path(
                  render_output_directory(req.source_audio_path),
                  render_output_stem(req.source_audio_path))
            : std::filesystem::path();
    // THE CELL'S FOLDER, read before the move as the captures above are: a
    // batch cell's folder (empty for the deliverable), which the completion
    // asks whether it lists anything once the cell has ended short of a
    // publish.
    const std::filesystem::path cell_folder =
        publishes_deliverable ? std::filesystem::path()
                              : std::filesystem::path(req.batch_folder);
    async_renderer.dispatch(std::move(req),
        [this, publishes_deliverable, deliverable_wav, cell_folder](
                RenderOutcome o, const GuiFailure& failure) {
            const bool success = (o == RenderOutcome::Success);
            // THE CANCEL ACCEPTED, read before finalize_render_run clears it:
            // the page's Cancel (cancel_archival_session) landed while this
            // render stood on the worker. A render that met it before its
            // pipeline's last cancellation read returns Cancelled; one that
            // met it after (the cache's reread, the sidecars) returns
            // Success, its file written, or Failed, a later step failing,
            // and takes the cancelled terminal all the same (the rule at
            // AppState::BatchProgress's head).
            const bool cancel_accepted = app.queue_cancel_requested;
            if (o == RenderOutcome::Cancelled) {
                std::fprintf(stderr, "warptempo_gui: Render cancelled\n");
            }
            // THE THREE OUTCOMES ANSWER THE ARCHIVE DIFFERENTLY (architect
            // 2026-09-02; the archive, every project's and pruned by nothing,
            // architect 2026-12-08 — what stands in it and what removes a file
            // from it is renders_dir.h's head), and the split is the whole
            // ruling:
            //   SUCCESS   leaves the archive as do_render published it: the
            //             request's `<project folder>.wav` and its
            //             `.fingerprint`, replacing a pair of that name, and
            //             nothing else touched.
            //   FAILED    DELETES THE PAIR THIS RENDER WAS TO PUBLISH — "the
            //             missing audio is the clue". The standing file is
            //             stale for every failure PAST THE UP-TO-DATE RUNG:
            //             reaching engine work at all means the fingerprint on
            //             disk did not match this recipe, so what would
            //             survive is a deliverable that no longer matches the
            //             authored state and would be played as if it did.
            //             Silence plus a plausible wav is the shape
            //             that misleads; an absent wav cannot. FOR THE SIX
            //             PRE-RUNG PRODUCERS IT IS UNATTESTED RATHER THAN
            //             STALE (recorded 2026-09-02): the probe, the
            //             phase-reset assembly, the map build, the
            //             source-collision refusal, the projection check and
            //             the folder creation all fail before the fingerprint
            //             is consulted, so a CURRENT pair can be deleted by a
            //             failure that never looked at it. That is accepted —
            //             one rule, one clue, and a re-render restores it.
            //             THE COLLISION SHAPE IS THE ACCEPTED ADVERSARIAL EDGE
            //             (architect 2026-09-02; his rubric: adversarial
            //             use hardfails and we move on): with `archive` made a
            //             symlink to the project folder OUT OF APP and
            //             the source named after its folder, `<folder>.wav`,
            //             the collision refusal fires and this removal then
            //             resolves through that directory symlink and unlinks
            //             the SOURCE. It reaches no in-app road — the loader
            //             and its dry run both refuse a colliding source
            //             while both paths exist — so no `equivalent`
            //             guard and no rung bit were taken for it.
            //   CANCELLED leaves it alone — a cancel is the user's own
            //             deliberate act, he knows the deliverable is the old
            //             one, and taking his audio away for a keypress he
            //             meant would be the product deciding for him.
            // (Deletion AT DISPATCH was weighed and not chosen — "no need to
            // overthink": a render that succeeds replaces the pair anyway, and
            // a cancel would then have destroyed it for nothing.)
            // THE PAIR'S REMOVAL IS THE DELIVERABLE ARM'S ALONE. A FAILED
            // BATCH CELL — the miscellaneous cell or a trim preset's, this
            // dispatcher's other subjects — removes none of its own files
            // here: its output lands in `tmp/`, which is transient by ruling
            // and taken wholesale at the next load-in-place's wipe, and no
            // mirror ships a cell as a deliverable. (A sweep's cells are the
            // one `tmp/` case whose files ARE removed, at
            // on_batch_entry_complete, because a sweep leaves a folder of
            // them to walk.) The cell's FOLDER is the next block's.
            if (o == RenderOutcome::Failed && publishes_deliverable) {
                // The pair, composed at dispatch: the wav this request named
                // and its `.fingerprint` sibling through the sidecar path's
                // one owner (render_cache.h), never a second spelling of the
                // extension. The staging sibling rides with them — do_render
                // unlinks its own on nearly every failure path, and one left
                // by an earlier crash is this render's own file by name. The
                // pair lies in the archive, every project's: under a folder
                // name two pieces share (two projects paths over one
                // archive), a failed render of one removes the pair
                // the other published — accepted, it follows from "no guard"
                // (architect 2026-12-08; renders_dir.h's head).
                remove_failed_render_files({
                    deliverable_wav,
                    std::filesystem::path(
                        render_staging_path(deliverable_wav.string())),
                    std::filesystem::path(fingerprint_sidecar_path(
                        deliverable_wav.string())),
                });
            }
            // A BATCH CELL THAT ENDS SHORT OF ITS PUBLISH LEAVES NO FOLDER
            // THAT LISTS NOTHING (architect 2026-12-15: "deleting a file that
            // leaves an empty folder should be the main check"). The cell's
            // folder was bound at dispatch, and its allocator may have MADE
            // it, a fresh `<N>_misc/` or `<N>_presets/`
            // (allocate_miscellaneous_cell, allocate_trim_preset_folder); a
            // cell Cancelled or Failed before its wav was listed leaves that
            // folder holding nothing the render player lists, and it would
            // still number the next folder. It goes HERE, through the one
            // test and the one bounded removal
            // (remove_batch_folder_if_unlisted, renders_dir.h, whose comment
            // lists every seat), stderr alone; a folder that still lists a
            // cell, another's or this one's own wav, keeps it (the helper's
            // own test). A SUCCESS is not asked, its cancel accepted or not:
            // its wav stands published under a numbered stem, a listed cell.
            // This is the cell's completion, the worker done with it (its
            // cache writer writes the private cache alone), so nothing writes
            // into the folder as it goes.
            if (!success && !cell_folder.empty()) {
                remove_batch_folder_if_unlisted(
                    project_batch_root(app.source_audio_path), cell_folder,
                    "render-single");
            }
            // THE RUN ENDS AFTER EVERYTHING THAT ADDS OR REMOVES A RENDER: the
            // worker's publish is behind it, and the failed pair's removal and
            // the unlisted cell folder's just above, so finalize_render_run's
            // refresh of the Play Renders key's answer reads the archive and
            // `tmp/` as this run leaves them.
            finalize_render_run();
            // A FAILED RENDER WHOSE CANCEL WAS ACCEPTED TAKES THE CANCELLED
            // TERMINAL (AppState::BatchProgress's head, the sweep's own
            // answer): the page closes below with no card, the failed pair
            // removed above all the same and the worker's `Render error:`
            // line on stderr.
            if (o == RenderOutcome::Failed && !cancel_accepted) {
                // THE FAILURE'S CARD (architect 2026-09-02): an act finishing
                // badly is an EVENT (notifications.h), and the progress page
                // closing is no answer of its own — a cancel closes it too,
                // and so does a success (architect 2026-12-21) — so the page
                // closes under this card. The reason is do_render's own
                // composition,
                // ITS DISPLAY CLAUSE (GuiFailure, failure.h — the worker
                // printed the diagnostic with the full paths on its `Render
                // error:` line; this thread raises the clause whose paths are
                // named the project's way, so the card never ends
                // mid-path on his pieces' names), appended under the appended-reason
                // rule — lowercased initial through the one composer, the
                // system's words left as they arrive. A Failed return with no
                // composed reason (no site produces one) says the bare
                // sentence rather than a dangling colon. BOTH ARMS CARD: the
                // deliverable's failure and a batch cell's alike,
                // each an explicit command of his that produced nothing.
                close_batch_progress();
                notifications.notify(
                    AppState::NotificationClass::Normal,
                    failure.display.empty()
                        ? std::string("Render failed")
                        : "Render failed: " +
                              lowercase_initial(failure.display));
                return;
            }
            // THE PAGE'S END, the batch's terminals with one entry
            // (AppState::BatchProgress's head; dispatch_next_batch_entry's
            // order: after the run is finalized). FAILED closed it above
            // under its card; CANCELLED closes it and nothing more — the
            // cancel is his deliberate act and the page leaving is its
            // answer — and so do a SUCCESS WHOSE CANCEL WAS ACCEPTED, its
            // file kept, the batch's own answer to a cancel that finds an
            // entry published, and a FAILED one, its pair removed and no
            // card. SUCCESS, a render made or served by a reuse rung alike,
            // re-establishes a cold/stale target buffer
            // (maybe_reestablish_target_buffer has the full rationale) and
            // CLOSES THE PAGE AND NOTHING MORE (architect 2026-12-21: "make
            // the render button stop opening the player on a single
            // miscellaneous render. have it only open the player
            // automatically on batch renders that currently already open
            // the player", the final render's hold with it): no player and
            // no notice — the page leaving is the answer, a render's
            // completion is not notified (notifications.h), and the Play
            // Renders key, refreshed by finalize_render_run above, is the
            // road to what was written. ONLY A BATCH OPENS THE PLAYER
            // (swap_batch_progress_for_player).
            if (success && !cancel_accepted) maybe_reestablish_target_buffer();
            close_batch_progress();
        });
}

void GuiInputHandler::kill_running_render_and_park(
        AppState::PendingArchivalCommand cmd) {
    // THE RENDER KILLED IS THE TARGET VIEW'S PREVIEW, the one render that
    // runs outside the progress page: a commanded render stands under the
    // page from its press to its end (AppState::BatchProgress's head), where
    // no render command arrives, so every park finds the preview on the
    // worker. Its cancel is the worker's flag alone; the batch's sentinel
    // (queue_cancel_requested) has no batch to stop here, and the parked
    // command's own start clears it.
    async_renderer.request_cancel();
    // A PARKED COMMAND OPENS ITS PROGRESS PAGE HERE, AT THE PRESS (architect
    // 2026-10-14 for a batch, 2026-12-08 for every render he commands), not
    // at the start the drain's pump gives it later: the page is the press's
    // answer whichever road the render takes (open_batch_progress's
    // contract), a single one entry.
    open_batch_progress(static_cast<int>(cmd.reqs.size()));
    cmd.armed = true;
    app.pending_archival = std::move(cmd);
}

bool GuiInputHandler::dispatch_pending_archival_command() {
    if (!app.pending_archival.armed) return false;
    if (async_renderer.is_busy())    return false;
    AppState::PendingArchivalCommand cmd = std::move(app.pending_archival);
    app.pending_archival = {};
    // Every park site fills reqs; an empty slot dispatches nothing and
    // must report false so the caller's own pending work still runs.
    if (cmd.reqs.empty()) return false;
    if (cmd.single) {
        if (cmd.miscellaneous) {
            // Late-bind the output cell now that the command runs
            // (PendingArchivalCommand::miscellaneous). A creation failure
            // drops the command (the allocator's stderr line and card already
            // raised), CLOSES THE PROGRESS PAGE the park opened — a command
            // that will never run reaches no terminal of its own, the parked
            // cancel's own reason (cancel_batch_progress) — and reports false
            // so the caller's own pending target preview still gets the idle
            // beat.
            std::string folder, basename;
            if (!allocate_miscellaneous_cell(folder, basename)) {
                close_batch_progress();
                return false;
            }
            cmd.reqs.front().batch_folder   = std::move(folder);
            cmd.reqs.front().batch_basename = std::move(basename);
        } else if (cmd.trim_preset) {
            // A TRIM PRESET'S RENDER late-binds its folder AND its number,
            // for the same reason (PendingArchivalCommand::trim_preset): the
            // cell `<n + 1>_<name>` composed here from the parked name
            // (allocate_trim_preset_cell). A creation failure drops the
            // command and closes the page as the miscellaneous one's does.
            std::string folder, basename;
            if (!allocate_trim_preset_cell(cmd.trim_preset_name, folder,
                                           basename)) {
                close_batch_progress();
                return false;
            }
            cmd.reqs.front().batch_folder   = std::move(folder);
            cmd.reqs.front().batch_basename = std::move(basename);
        }
        dispatch_single_archival_render(std::move(cmd.reqs.front()));
    } else {
        start_render_batch(std::move(cmd.reqs), std::move(cmd.batch_label));
    }
    return true;
}

void GuiInputHandler::start_render_batch(std::vector<RenderRequest> reqs,
                                         std::string batch_label) {
    if (reqs.empty()) return;

    batch_.reqs       = std::move(reqs);
    batch_.label      = std::move(batch_label);
    // Every cell of a batch carries the same folder (each sweep composes one
    // and stamps it on all of its requests), so the first request names it for
    // the whole run — kept because the requests are moved out one by one.
    batch_.folder     = batch_.reqs.front().batch_folder;
    batch_.next_index = 0;
    batch_.rendered   = 0;
    batch_.active     = true;

    app.queue_cancel_requested = false;
    app.queue_running          = true;

    // THE PROGRESS MODAL OPENS WITH THE BATCH (architect 2026-10-14) — or is
    // already standing, opened at the park when this batch waited out a
    // killed render (kill_running_render_and_park), the opener keeping that
    // session.
    open_batch_progress(static_cast<int>(batch_.reqs.size()));

    dispatch_next_batch_entry();
}

// -- THE PROGRESS MODAL (architect 2026-10-14; the contracts at the
//    declarations, input_handler.h, and the model at AppState::BatchProgress)

void GuiInputHandler::open_batch_progress(int total) {
    AppState::BatchProgress& bp = app.batch_progress;
    if (bp.active) return;
    // A modal surface is opening: the shared modal stop (the picker's and the
    // player's openers take the same one).
    playback_lifecycle.stop_playback_for_modal_open();
    bp.active  = true;
    bp.session = text_editor::next_session_id();
    bp.index   = 1;
    bp.total   = total;
    // A modal OPEN damages the whole window, the prompts' own open; the
    // page is the Material chrome's (ModalSurface.java), the keys greyed
    // under it through the KEYS section (roster_greyed_whole).
    viewport.invalidate_all();
}

void GuiInputHandler::set_batch_progress_index(int index) {
    AppState::BatchProgress& bp = app.batch_progress;
    if (!bp.active || bp.index == index) return;
    // A STEP DAMAGES NOTHING: the bar and the count are the Material page's,
    // republished through the MODAL section (ui_snapshot.cpp's write_modal).
    // THE BAR STARTS AGAIN WITH THE ENTRY (AppState::BatchProgress's
    // `percent`): the worker's slot is reset by the entry's dispatch just
    // after this call, and the page's own copy here, so no publish shows the
    // last entry's percent under the new count.
    bp.index   = index;
    bp.percent = 0;
}

void GuiInputHandler::tick_render_progress() {
    AppState::BatchProgress& bp = app.batch_progress;
    // A COMMANDED RENDER ON THE WORKER ALONE: the copy's page has its own
    // tick (tick_file_drop), a parked command's bar stands at 0 (the worker
    // still drains the killed preview, whose writes this never reads), and
    // queue_running stands exactly from a commanded render's dispatch to its
    // finalize (finalize_render_run).
    if (!bp.active || bp.copy || !app.queue_running) return;
    bp.percent = async_renderer.progress_percent();
}

void GuiInputHandler::close_batch_progress() {
    if (!app.batch_progress.active) return;
    app.batch_progress = AppState::BatchProgress{};
    // The page leaves: a whole-window damage, as a prompt's answer takes;
    // the keys come back live through the KEYS section.
    viewport.invalidate_all();
}

void GuiInputHandler::swap_batch_progress_for_player() {
    close_batch_progress();
    // THE RENDER PLAYER ON THE BATCH JUST RENDERED (GuiRenderPlayer::open's
    // seat; a complete batch's terminal alone, architect 2026-12-21: a single
    // render opens no player): open() enters the newest batch folder
    // (max_renders_batch_index, renders_dir.h), which is this batch's — the
    // sweep minted its folder with that very next index, and nothing can
    // write a newer one under the page — with no row lit. Its refusals card
    // as they do on every road; the run is finalized ahead of this call.
    render_player.open();
}

void GuiInputHandler::cancel_batch_progress() {
    if (!app.batch_progress.active) return;
    // THE PAGE'S SECOND PRODUCER, THE DROP'S COPY (architect 2026-12-08;
    // AppState::BatchProgress's head): its Cancel is the copy's, the worker
    // told to stop, and the copy's end takes the page down and leaves
    // nothing (cancel_drop_copy, finish_drop_copy).
    if (app.batch_progress.copy) {
        cancel_drop_copy();
        return;
    }
    // THE RENDER'S ONE CANCEL (architect 2026-12-08: "Every render goes to
    // the progress page."; the page's own Cancel is the cancel, no key wears
    // one): cancel_archival_session interrupts the running render, tells the
    // batch to stop at its next completion and disarms a parked command.
    cancel_archival_session();
    // A RENDER THAT NEVER STARTED reaches no terminal of its own — it was the
    // parked command the road just disarmed, waiting out a killed preview —
    // so its page closes here; a STANDING RUN's closes at its terminal, once
    // the worker has acknowledged the cancel: a batch's at
    // dispatch_next_batch_entry, a single render's at its completion
    // (dispatch_single_archival_render), queue_running standing until then.
    if (!batch_.active && !app.queue_running) close_batch_progress();
}

void GuiInputHandler::dispatch_next_batch_entry() {
    if (!batch_.active) return;

    const int total = static_cast<int>(batch_.reqs.size());

    // The batch terminates when its cancel was accepted since the last
    // dispatch (queue_cancel_requested: the page's Cancel, or an entry's
    // cancelled completion) OR when it ran out of entries. Either way: log a
    // summary and clean up.
    // A FINISHED SWEEP OPENS THE RENDER PLAYER ON ITS FOLDER (architect
    // 2026-10-14): THE PROGRESS PAGE opens at the Render press and stands
    // until this terminal, so the player's arrival interrupts nothing.
    // THREE TERMINALS, the modal's three
    // ends (AppState::BatchProgress): COMPLETE — every counted cell rendered —
    // swaps the modal for the player; CANCELLED closes it; SHORT — fewer cells
    // than counted, the failure road's card below — closes it.
    const bool out_of_entries = (batch_.next_index >= total);
    const bool cancelled      = app.queue_cancel_requested;
    if (out_of_entries || cancelled) {
        const bool complete = !cancelled && total > 0 &&
                              batch_.rendered >= total;
        if (cancelled) {
            std::fprintf(stderr,
                "warptempo_gui: %s: Rendered %d of %d entries (cancelled)\n",
                batch_.label.c_str(), batch_.rendered, total);
        } else {
            std::fprintf(stderr,
                "warptempo_gui: %s: Rendered %d of %d entries\n",
                batch_.label.c_str(), batch_.rendered, total);
            // A SHORT SWEEP SAYS SO (architect 2026-09-02). The stderr line
            // stays whole; the card is the sweep's own answer on screen, since
            // a run that produced fewer cells than it counted up to looks
            // exactly like one that produced them all — the progress page is
            // gone by then either way. A COMPLETE sweep says nothing (a
            // render's completion is not notified), and a CANCELLED one says
            // nothing either: the cancel is his deliberate act, and the
            // progress page closing as the cancel lands is its answer
            // (2026-10-14) — the page stands from the batch's dispatch until
            // this terminal, whichever branch reaches it, and this terminal's
            // close or swap (close_batch_progress,
            // swap_batch_progress_for_player, just below) takes it down.
            // WHAT M COUNTS IS DISPATCHED CELLS (recorded 2026-09-02):
            // `batch_.reqs` holds the cells the BUILD produced, and a cell the
            // build itself rejected (compute_base_tempo_scale or
            // bpm_cell_warp_markers refusing, one stderr "Rejected cell" line)
            // never entered the vector — so it is outside M rather than a
            // shortfall inside it. That is a backstop only: the flag
            // editor pre-validates both bracket ends, so a rejection here
            // means an authored state the editor would not have committed.
            if (batch_.rendered < total) {
                notifications.notify(
                    AppState::NotificationClass::Normal,
                    "Rendered " + std::to_string(batch_.rendered) +
                        " of " + std::to_string(total));
            }
        }
        // AND A BATCH THAT LISTS NOTHING LEAVES NO FOLDER (architect
        // 2026-09-02 for the failed sweep; 2026-12-15 for the cancelled one:
        // "deleting a file that leaves an empty folder should be the main
        // check"). A SHORT batch whose every cell failed (each failed cell has
        // already removed its own files, on_batch_entry_complete) or a
        // CANCELLED one that published no listed render leaves the folder the
        // dispatcher created before the first cell ran — `3_bpm/`,
        // `3_presets/` — holding nothing the render player lists; it goes
        // HERE, at the terminal, through the one test and the one bounded
        // removal (remove_batch_folder_if_unlisted, renders_dir.h), stderr
        // alone. Not at the failing cell, precisely because do_render does
        // NOT create a batch folder: taking it away mid-sweep would fail every
        // cell that followed. A cancelled or short batch that published cells
        // keeps its folder and them; a COMPLETE batch lists every cell it
        // counted, so it is not asked. The worker has finished the batch's
        // last cell by now (this terminal runs from that cell's completion,
        // on_batch_entry_complete), so nothing writes into the folder as it
        // goes.
        if (!complete && !batch_.folder.empty()) {
            remove_batch_folder_if_unlisted(
                project_batch_root(app.source_audio_path),
                std::filesystem::path(batch_.folder), "render-batch");
        }
        batch_.active = false;
        batch_.folder.clear();
        batch_.reqs.clear();
        batch_.reqs.shrink_to_fit();
        finalize_render_run();
        // The batch's own terminal re-establishes a cold buffer, exactly
        // like a single archival success. A cancelled batch stays symmetric
        // with a single render's cancelled terminal and never re-establishes
        // (the page's Cancel hands the user control; any edit re-previews).
        if (!cancelled) maybe_reestablish_target_buffer();
        // THE PROGRESS MODAL'S END, LAST — after the run is finalized, so the
        // player opens over no standing run (GuiRenderPlayer::open's head).
        // A COMPLETE batch swaps the modal for the render player
        // on the batch's folder (the progress model reset, then the player
        // opened); a cancelled or
        // short one closes it back to the main window, the short one under
        // its "Rendered N of M" card above, a cancelled one keeping every
        // cell it published.
        // THE PLAYER OPENS ON ITS FOLDER WITH NO ROW LIT (architect
        // 2026-12-08); a batch is the one commanded render whose end opens
        // the player (architect 2026-12-21).
        if (complete) swap_batch_progress_for_player();
        else          close_batch_progress();
        return;
    }

    // THE PROGRESS PAGE'S COUNT AND BAR FOLLOW THE ENTRY NOW STARTING
    // (2026-10-14; AppState::BatchProgress's two lines): "X of Y", X this
    // dispatch's 1-based entry, and the bar back at 0, the new entry's own
    // percent to come (architect 2026-12-09).
    set_batch_progress_index(batch_.next_index + 1);

    RenderRequest req = std::move(batch_.reqs[batch_.next_index]);
    // The cell's own names, read BEFORE the request is moved onto the worker
    // (a moved-from request names nothing): they are what a failed cell's
    // removal composes its paths from.
    const std::string cell_folder   = req.batch_folder;
    const std::string cell_basename = req.batch_basename;
    async_renderer.dispatch(std::move(req),
        [this, cell_folder, cell_basename](RenderOutcome o,
                                           const GuiFailure&) {
            on_batch_entry_complete(o, cell_folder, cell_basename);
        });
}

void GuiInputHandler::on_batch_entry_complete(RenderOutcome outcome,
                                              const std::string& cell_folder,
                                              const std::string& cell_basename) {
    if (!batch_.active) return;

    if (outcome == RenderOutcome::Success)   ++batch_.rendered;
    if (outcome == RenderOutcome::Cancelled) app.queue_cancel_requested = true;
    if (outcome == RenderOutcome::Failed) {
        // A FAILED CELL'S PARTIAL OUTPUT GOES WITH IT (architect 2026-09-02),
        // the deliverable's rule one folder over: what a failure leaves under
        // `tmp/` is a cell that does not render the recipe its name and its
        // sidecars claim — the `'` load in place would apply that recipe, and
        // the player would offer the wav. do_render unwinds much of this
        // itself (it removes what IT created before returning Failed); the
        // removal here is the whole set by composition, so a cell that
        // inherited an older run's files under the same name goes too. The
        // CELL'S OWN card is not raised: a sweep's answer is the tail's
        // "Rendered N of M", one sentence for a run of up to 391 cells.
        remove_failed_batch_cell(cell_folder, cell_basename);
    }

    ++batch_.next_index;
    dispatch_next_batch_entry();
    // dispatch_next_batch_entry either dispatched the next batch
    // entry (worker is busy → pending target render stays queued) or
    // finalized via finalize_render_run (which already pumps the
    // pending target render). Either way we don't need to call
    // maybe_dispatch_pending here.
}

// Human-readable provenance descriptor for a BPM cell,
// e.g. "36 beats at 220 bpm from 00:32.008 to 00:46.562" — "at" spelled out,
// never "@" (architect 2026-10-29). Beats is an
// integer; bpm is a double printed in plain shortest round-trip form
// ("220" stays "220", "220.5" stays "220.5"); the two timestamps are the
// span's owner time and its END (the boundary marker's time, or the song
// end when the span reaches the store-final marker's section) in display
// seconds (frame / sample_rate, converted by the caller), formatted via the shared
// mm:ss.mmm formatter. Stored verbatim in the cell's per-entry .settings
// bpm= field and promoted into the source .settings on the cell's
// load-in-place.
// DATA, NOT DISPLAY, and so verbatim by the text rules' own data clause (the
// one statement is at notifications.h's text-rules block): no paint site reads
// this string — it is a sidecar value that also feeds the render fingerprint
// (render_cache.cpp's EngineField::Bpm arm), so its " bpm " stays lowercase
// where the display label capitalizes the acronym, and capitalizing it would
// move sidecar bytes and mint fresh cache keys. A sidecar carrying the older
// "@" spelling is free text and loads unchanged: nothing parses this string,
// so no reader and no migration exist for it.
static std::string format_bpm_descriptor(int beats, double bpm,
                                         double start_seconds,
                                         double end_seconds) {
    return std::to_string(beats) + " beats at " +
           format_value_double(bpm, 0) + " bpm from " +
           format_timestamp(start_seconds) + " to " +
           format_timestamp(end_seconds);
}

// Sweep every BPM in the BPM owner's [bpm_lo, bpm_hi] range, computing
// (base_tempo, scale) per cell and rendering one `.wav` per cell into
// `<source parent>/tmp/<N>_bpm/`. The per-cell engine
// values land in the per-entry `.settings` sidecar's engine block (written
// by do_render); the `'` load-in-place (load_render_entry_in_place) applies
// them when loading a BPM cell in place. The
// substantive difference from the iter render handler is per-cell
// mutation of cell_settings.scale, in addition to per-cell marker mutation —
// which reaches the WHOLE map, not the span alone (2026-08-26): every
// effectively enabled owning marker outside the span is rescaled by the
// owner's own change (bpm_cell_warp_markers, input_handler.h, which
// leaves every disabled marker untouched in the span and out).
// Returns true iff a batch was dispatched; every guard bail returns false.
bool GuiInputHandler::render_bpm_sweep() {
    if (app.active_markers_view != 'W') return false;
    if (!app.bpm_mode_enabled) return false;
    if (app.source_audio_path.empty()) return false;
    if (audio.sample_rate() <= 0) return false;
    if (audio.total_frames() <= 0) return false;

    const std::vector<GuiWarpMarker> base_warp_markers =
        app.warpmarkers.markers();

    // Dispatch validates nothing: the render worker's own resolve->build
    // chain (resolve_warp_markers_for_render, which normalizes ambiguous
    // marker arrangements to tempo 1.00, then build_warp_frame_map) is the
    // tripwire surface, and its per-cell scale/tempo mutations stay on the
    // async stderr backstop. Trim never refuses (crossed/equal bounds cannot
    // rest; an ambiguous trim renders untrimmed).
    // The session bpm-mode owner FLAG (bpm_owner, bpm_owner_index): the index
    // of the marker the sweep rewrites, in the base store's own coordinates.
    const int bpm_owner_idx = bpm_owner_index(base_warp_markers);
    if (bpm_owner_idx < 0) return false;
    const GuiWarpMarker& owner = base_warp_markers[bpm_owner_idx];
    if (owner.bpm_beats <= 0)   return false;
    if (!(owner.bpm_lo > 0.0))  return false;
    if (!(owner.bpm_hi > 0.0))  return false;

    // Span endpoint is explicit (set on the `m` section gate). It is the index
    // of the first EFFECTIVELY-ENABLED marker after the last selected one
    // (section_end_index, warpmarkers.h): endpoint_idx == store size is the
    // SONG-END sentinel (no enabled marker follows, so the last section runs
    // to total_frames), endpoint_idx < size means the marker there is the
    // closing boundary. A value <= owner or past the size is
    // missing/malformed.
    const int store_size = static_cast<int>(base_warp_markers.size());
    const int endpoint_idx = owner.bpm_endpoint;
    if (endpoint_idx <= bpm_owner_idx || endpoint_idx > store_size) {
        return false;   // missing or malformed span: no sweep
    }
    // Span end frame: the boundary marker's time when one exists — the next
    // effectively-enabled marker's — else the song end. Named once here and
    // reused for the duration and the descriptor's endpoint seconds.
    const int64_t span_end_frame =
        (endpoint_idx < store_size)
            ? base_warp_markers[endpoint_idx].time_frame
            : audio.total_frames();
    // The span duration is a musical (seconds-domain) quantity — the BPM
    // math needs beats per minute — so this is a genuine display/physics
    // conversion, not a persistence one: frames / sample_rate.
    const double duration_seconds =
        (span_end_frame - owner.time_frame) /
        static_cast<double>(audio.sample_rate());
    if (!(duration_seconds > 0.0)) return false;

    // One cell per whole-bpm step from lo up to hi inclusive, generated by
    // integer index (b = lo + i, a fresh product each iteration) so the walk
    // never accumulates float error. A fractional lo keeps its fraction
    // across the walk (72.5, 73.5, ...). read_bpm_tempo (warpmarkers.h) —
    // the sole route into bpm_lo/bpm_hi, the BPM form's field commit —
    // bounds each end to the bpm bracket [kBpmMin, kBpmMax], and the RENDER
    // key that fires this greys until lo <= hi (bpm_form_button_enabled), so
    // the count is bounded by floor(kBpmMax - kBpmMin) + 1 = 391 and >= 1.
    const double cell_count = std::floor(owner.bpm_hi - owner.bpm_lo) + 1.0;

    std::vector<double> bpm_values;
    bpm_values.reserve(static_cast<size_t>(cell_count));
    for (double i = 0.0; i < cell_count; i += 1.0) {
        const double b = owner.bpm_lo + i;
        if (b <= owner.bpm_hi) {
            bpm_values.push_back(b);
        } else {
            break;
        }
    }
    if (bpm_values.empty()) return false;

    const std::filesystem::path queue_root =
        project_batch_root(app.source_audio_path);

    std::error_code ec;
    const int next_index = max_renders_batch_index(queue_root).max_index + 1;

    // FILENAME TOKEN, therefore DATA and lowercase: it names the on-disk
    // batch folder `<N>_bpm/` (kBpmBatchTag, renders_dir.h's THE BATCH
    // FOLDERS' TOKENS). The display label below is the separate, capitalized
    // "BPM" — the case ruling reaches every PROSE surface, the terminal
    // included since the 2026-08-02 pass, so the split here is prose versus
    // DATA rather than display versus stderr.
    const std::filesystem::path batch_folder =
        queue_root /
        (std::to_string(next_index) + "_" + kBpmBatchTag);

    int pad_width = 1;
    for (int n = static_cast<int>(bpm_values.size());
         n >= 10; n /= 10) ++pad_width;
    if (pad_width > 9) pad_width = 9;

    const std::vector<GuiPhaseResetMarker> base_phase_resets =
        app.phaseresetmarkers.markers();

    std::vector<RenderRequest> reqs;
    reqs.reserve(bpm_values.size());
    int seq = 1;
    for (double bpm : bpm_values) {
        const auto computed = compute_base_tempo_scale(
            duration_seconds, owner.bpm_beats, bpm);
        if (!computed) {
            std::fprintf(stderr,
                "warptempo_gui: render-bpm: Rejected cell "
                "bpm=%s (duration=%.6f, beats=%d)\n",
                format_value_double(bpm, 0).c_str(),
                duration_seconds, owner.bpm_beats);
            continue;
        }

        // The cell's marker vector, whole, from its one owner
        // (bpm_cell_warp_markers, input_handler.h): the owner stamped with
        // the derived base tempo, the span's enabled markers passed, and
        // EVERY ENABLED OWNING MARKER OUTSIDE THE SPAN rescaled by the
        // owner's own change so the map keeps its shape — a disabled marker
        // is untouched wherever it sits. The RENDER gate (bpm_form_render,
        // through GuiFlagEditor::bpm_sweep_bracket_admits) already ran the
        // same rewrite at both bracket ends (monotone in bpm), so in
        // practice every cell rescales in-bracket; the refusal here is the
        // per-cell backstop, reported like a refused derivation.
        auto cell_warp_markers = bpm_cell_warp_markers(
            base_warp_markers, bpm_owner_idx, endpoint_idx,
            computed->base_tempo_cents);
        if (!cell_warp_markers) {
            std::fprintf(stderr,
                "warptempo_gui: render-bpm: Rejected cell "
                "bpm=%s: a rescaled marker tempo leaves the tempo "
                "bracket [%s, %s]\n",
                format_value_double(bpm, 0).c_str(),
                format_tempo_cents(kTempoMinCents).c_str(),
                format_tempo_cents(kTempoMaxCents).c_str());
            continue;
        }

        EngineSettings cell_settings = app.engine_settings;
        cell_settings.scale = computed->scale;
        // Provenance descriptor for this cell's per-entry .settings; promoted
        // verbatim into the source .settings on the `'` load-in-place
        // (load_render_entry_in_place).
        cell_settings.bpm =
            format_bpm_descriptor(
                owner.bpm_beats, bpm,
                owner.time_frame /
                    static_cast<double>(audio.sample_rate()),
                span_end_frame /
                    static_cast<double>(audio.sample_rate()));

        char num_buf[16];
        std::snprintf(num_buf, sizeof(num_buf),
                      "%0*d", pad_width, seq);
        // Filename embeds the exact cell values (bpm plain shortest, tempo
        // straight from cents via format_tempo_cents, scale min-4 padded
        // shortest), so the name never rounds away stored precision.
        std::string basename = num_buf;
        basename += '_';
        basename += format_value_double(bpm, 0);
        basename += ',';
        basename += format_tempo_cents(computed->base_tempo_cents);
        basename += ',';
        basename += format_value_double(computed->scale, 4);

        RenderRequest req = build_render_request(
            app.source_audio_path, std::move(*cell_warp_markers), base_phase_resets,
            std::move(cell_settings),
            app.trim.begin_frame, app.trim.end_frame,
        batch_folder.string(), std::move(basename));
        req.authoring = snapshot_current_authoring_state();
        attach_shared_render_resources(req);
        reqs.push_back(std::move(req));
        ++seq;
    }

    if (reqs.empty()) {
        std::fprintf(stderr,
            "warptempo_gui: render-bpm: No valid cells; "
            "nothing to render\n");
        return false;
    }

    std::filesystem::create_directories(batch_folder, ec);
    if (ec) {
        // The iteration sweep's own arm, in the same shared composition: the
        // two sweeps fail the same way and must not answer differently.
        const GuiFailure f =
            render_folder_creation_failure("render-bpm", batch_folder, ec);
        std::fprintf(stderr, "warptempo_gui: %s\n", f.diagnostic.c_str());
        notifications.notify(AppState::NotificationClass::Normal, f.display);
        return false;
    }

    // The batch's label — the stderr summary's tag (the progress page shows
    // "Rendering..." and the count alone, AppState::BatchProgress). "BPM
    // iterations" (the architect's naming, 2026-08-31) puts ONE noun through
    // the control's own name and the sweep's twin: the counted things
    // ARE the command's iterations — the summary says what the numbers
    // count, the cells, not a quantity. It is NOT that name's constant — the
    // key says "BPM Iterations" in the Title Case a control's name takes
    // and this string is a description, so they share the words and
    // not the spelling. "BPM" is
    // capitalized always (architect 2026-08-02): it is an acronym, not a
    // sentence position, and "iterations"
    // beside it stays lowercase for the reason the grid batch's does. It is
    // NOT the folder token above.
    if (async_renderer.is_busy()) {
        // A render dispatch kills the running render. Park the fully built
        // batch for the worker-idle pump.
        AppState::PendingArchivalCommand cmd;
        cmd.reqs        = std::move(reqs);
        cmd.batch_label = "BPM iterations";
        kill_running_render_and_park(std::move(cmd));
    } else {
        start_render_batch(std::move(reqs), "BPM iterations");
    }
    // Batch fully built and committed to run (dispatched, or parked behind
    // the killed render's drain): every request carries its own moved
    // marker snapshot and its cell_settings.bpm descriptor string, so nothing
    // downstream reads the live bpm marker state. Wipe it and close bpm mode
    // together (exit_bpm_mode is the chokepoint — it wipes the state and
    // repaints both strips). Wiping while the mode stayed on would leave an
    // ownerless bpm mode painting a blank bracket with no owner to re-edit;
    // the sweep is the end of the workflow, and re-sweeping re-selects a span
    // anyway. Every guard bail above returns false and leaves the bpm state
    // untouched here — the RENDER press (bpm_form_render) then exits the mode
    // itself, since the form already closed and bpm mode is exactly the
    // form's session.
    flag_editor.exit_bpm_mode();
    return true;
}
