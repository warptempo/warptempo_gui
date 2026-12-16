#include "file_loader.h"

#include "input_handler.h"   // validate_target_view_entry (load gate below)
#include "prompt.h"
#include "render_output_naming.h"
#include "renders_dir.h"         // remove_unlisted_batch_folders (the open's sweep)
#include "score_pages.h"
#include "score_viewer.h"       // score_folder_changed
#include "score_viewer_file.h"
#include "selection.h"
#include "settings_io.h"
#include "target_render.h"
#include "warp_frame_map_view.h"

#include "marker_store_validate.h"   // first_past_eof_wall_defect

#include "audio_probe.h"
#include "wav_io.h"     // checked_audio_sample_count (the dry-run's allocation arm)

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

void apply_settings_engine_and_prefs(AppState& app, Viewport& viewport,
                                     const SettingsFile& sf) {
    app.engine_settings = sf.engine;
    // NO CAMERA POSTURE OR LAMP LOADS HERE: the hold posture and the follow
    // lamp (AppState::camera_hold / follow) are session state the piece does
    // not determine, and follow left the schema 2026-09-11.
    // Event-synchronized hit geometry: this routine (re)establishes the live
    // view from settings, so the displayed hit map and its viewport mirror go
    // COLD through their one owner — the map on screen reflects the OTHER
    // file's last target item pixels. Membership and the recorded cold-state
    // seam are at reset_displayed_target_basis (app_state.h); the ruling is at
    // the selector.
    reset_displayed_target_basis(app);
    // THE SEATED PINCH'S ANCHOR IS CLEARED HERE. THE SOURCE LOAD IS THIS
    // ROUTINE'S WHOLE POPULATION (the `'` load-in-place writes nothing a
    // source load writes beyond the engine block), and the
    // three assignments below REPLACE the active view state wholesale, and this
    // routine is where that write lives — so the clear lives here rather than at
    // the caller. THE VALUES-ONLY CONTRACT STILL HOLDS otherwise: this is a
    // lifecycle END, not a side effect a caller could time differently, which is
    // why the Viewport parameter buys nothing else here. Membership and
    // derivation at clear_touch_zoom_seat's declaration (input_handler.h). A
    // no-op in practice at the one caller left: the source load runs once from
    // the startup tick before any input exists — and it is also what covers
    // load_file's own two direct writes to these fields (the pre-parse 'W' reset
    // and the forced 'S' of a failed target-view restore).
    clear_touch_zoom_seat(app, viewport);
    app.active_audio_view   = sf.active_audio_view;
    app.active_markers_view = sf.active_markers_view;
    app.active_tab_view     = sf.active_tab_view;
    // (The device's facts — the scale, the display's density, and the
    // projects home, the per-device config's — are gui_main's, applied ONCE
    // at startup before the window exists (render.h's GUI scale block,
    // device_config.h): a per-source routine is the wrong place to apply a
    // fact about the device, and this load must not overwrite them. The picture's gain varies over source time and is no settings
    // field.)
}

void read_score_table(AppState& app,
                      const std::filesystem::path& project_folder) {
    app.score.reset();
    const std::filesystem::path folder = score_folder_of(project_folder);
    auto score = read_score_folder(folder);
    if (!score) {
        std::fprintf(stderr,
            "warptempo_gui: Invalid score in '%s': %s; no score\n",
            (folder / "pages.txt").string().c_str(),
            score.error().c_str());
    } else if (score->pages) {
        app.score = std::move(score->pages);
        std::fprintf(stderr,
            "warptempo_gui: Parsed %d score pages from %s\n",
            app.score->count(), folder.string().c_str());
    } else if (!score->advisory.empty()) {
        std::fprintf(stderr, "warptempo_gui: %s; no score\n",
                     score->advisory.c_str());
    }
    // THE SOUNDTRACK FOLLOWS THE TABLE (score_viewer.h's
    // score_folder_changed): the soundtrack's load starts on its worker for a
    // loaded score — a separate outcome, its own one stderr line where it
    // does not play (score_audio.h) — and never holds this read up.
    score_folder_changed(app);
}

void seat_score_from_disk(AppState& app,
                          const std::filesystem::path& project_folder) {
    const GuiScoreViewerFile vf = read_score_viewer_file(project_folder);
    app.score_first_page     = vf.first_page;
    app.score_last_page      = vf.last_page;
    app.tab_a.score_position = vf.tab_a_position;
    app.tab_b.score_position = vf.tab_b_position;
    read_score_table(app, project_folder);
}

static std::optional<GuiFailure> dry_run_body(
    const std::filesystem::path& source,
    const std::filesystem::path* sidecar_dir);

std::optional<GuiFailure> source_load_dry_run(
        const std::filesystem::path& source) {
    std::filesystem::path parent = source.parent_path();
    if (parent.empty()) parent = std::filesystem::path(".");
    return dry_run_body(source, &parent);
}

std::optional<GuiFailure> source_load_dry_run(
        const std::filesystem::path& source,
        const std::filesystem::path& sidecar_dir) {
    return dry_run_body(source, &sidecar_dir);
}

std::optional<GuiFailure> offered_source_dry_run(
        const std::filesystem::path& staged) {
    return dry_run_body(staged, /*sidecar_dir=*/nullptr);
}

// THE THREE FORMS' ONE BODY (the declarations' contracts, file_loader.h).
// `sidecar_dir` is the folder the project's three sidecars are read from
// (project_sidecar_path, project_model.h), or NULL FOR A DROPPED FILE
// (offered_source_dry_run), WHICH IS NO PROJECT'S AND HAS NO SIDECARS: no
// folder is asked for a set — the staging file's own parent is the projects
// folder, where the fixed names would be nobody's — and the walls see what a
// new project's first open stamps, the no-sidecar arm below; and THE SOURCE'S
// TWO NAMING ARMS, the probe's and the allocation's, name no file on the
// display (the staging file is no project's), the diagnostic naming the full
// path as ever.
static std::optional<GuiFailure> dry_run_body(
        const std::filesystem::path& source,
        const std::filesystem::path* sidecar_dir) {
    const bool source_has_project = sidecar_dir != nullptr;
    // EVERY REASON BELOW IS TWO CLAUSES (GuiFailure, failure.h — the
    // universal shape, 2026-09-02): the display is a NOTIFICATION
    // CARD'S ONE LINE — the Open project picker's third refusal — so every
    // path in it is named by the basename rule's composer
    // (shown_project_path, device_config.h: the project folder and the file,
    // never the projects path), while the diagnostic names the full path for
    // the stderr line the picker prints. A reason with no path in it is the
    // same words on both. The full spelling stays in `path`, which is what
    // the probe and the collision check are ASKED of.
    const std::string path = source.string();
    // THE SOURCE'S OPEN REFUSAL, its two arms' one composer: the source named
    // by its project's folder and file, or, for a dropped file that is no
    // project's yet, by nothing on the display.
    const auto source_failure = [&](const std::string& words) {
        GuiFailure f = path_failure("Source open failed for ", source,
                                    shown_project_path(source),
                                    ": " + words);
        if (!source_has_project) f.display = "Source open failed: " + words;
        return f;
    };
    auto info = audio_probe(path);
    if (!info) return source_failure(info.error());
    if (info->sample_rate < 44100) {
        return plain_failure("Sample rate " +
                             std::to_string(info->sample_rate) +
                             " is below the 44100 floor");
    }
    // A PROPER SENTENCE (architect 2026-09-01, the capitalization sweep): this
    // read "<N> channels (stereo sources only)", which opened a card with a
    // digit and misagreed in number at one channel. Its sample-rate sibling
    // above already had the shape.
    if (info->channels != 2) {
        return plain_failure("The source is not stereo (" +
                             std::to_string(info->channels) + " channels)");
    }
    // THE DECODER'S ALLOCATION ARM, ASKED OF THE PROBED SHAPE. The decode
    // itself is deliberately not run here, but the predicate it would refuse
    // on is a PURE SHAPE CHECK — frames times channels against the decoded
    // float32 ceiling — and both numbers are already in hand, so the refusal
    // that would otherwise arrive after the old session was torn down arrives
    // at Enter instead. The same owner the read path calls (wav_io.h), so the
    // words are the load's own.
    if (auto samples = checked_audio_sample_count(info->frames,
                                                  info->channels);
        !samples) {
        return source_failure(samples.error());
    }

    // THE REQUIRED-FILE RULE FIRST, through the load's own owner
    // (sidecar_set_presence, settings_io.h — all three sidecars or none): a
    // partial set refuses here with the load's own "Missing '<file>'", a stat
    // that fails refuses in the system's words, and a set with NO sidecar is
    // what the load will template, so a new project passes trivially.
    //
    // Then the three strict readers on an existing set, into fresh stores and a
    // fresh SettingsFile discarded at the return — a non-regular object
    // wearing a sidecar's name having counted as PRESENT, so it is parsed and
    // refused here exactly as the load would refuse it.
    //
    // EACH REFUSAL NAMES THE FILE ONCE (the two-clause rule of 2026-09-02,
    // failure.h: the diagnostic carries the full path, the card the project's
    // folder-and-file form, and neither is parsed out of the other). The
    // strict loaders' own open and read refusals name the path the composer
    // below already names — it handed them that very path — so they publish
    // their words apart from it (`path_free_reason`, the granted frozen touch
    // of 2026-09-02) and this composer takes the words alone; a line-numbered
    // parse error carries no path and its whole sentence is the reason. One
    // lambda for the three readers, so the choice cannot drift between them.
    GuiWarpMarkers                warp;
    GuiPhaseResetMarkers          phase_resets;
    SettingsTrim tab_a_trim;
    SettingsTrim tab_b_trim;
    std::optional<std::string> load_reason;
    const auto sidecar_failure = [&load_reason](
            std::string_view before, const std::filesystem::path& file,
            const std::string& composed) {
        return path_failure(before, file, shown_project_path(file),
                            ": " + (load_reason ? *load_reason : composed));
    };
    // A DROPPED FILE'S SET IS NONE BY WHAT IT IS (the head of this body): no
    // folder is asked.
    SidecarSetPresence presence = SidecarSetPresence::None;
    if (sidecar_dir != nullptr) {
        auto asked = sidecar_set_presence(*sidecar_dir);
        if (!asked) return std::move(asked.error());
        presence = *asked;
    }
    if (presence == SidecarSetPresence::All) {
        // The set's three paths, the fixed names in the sidecars' folder: the
        // project's own on every road but the pull's reload gate, which hands
        // its scratch staging (the declaration).
        const std::filesystem::path wm_path =
            project_sidecar_path(*sidecar_dir, kSidecarWarp);
        const std::filesystem::path tm_path =
            project_sidecar_path(*sidecar_dir, kSidecarPhaseReset);
        const std::filesystem::path set_path =
            project_sidecar_path(*sidecar_dir, kSidecarSettings);
        if (auto r = warp.load(wm_path.string(), &load_reason); !r) {
            return sidecar_failure("Invalid warp markers in ", wm_path,
                                   r.error());
        }
        if (auto r = phase_resets.load(tm_path.string(), &load_reason); !r) {
            return sidecar_failure("Invalid phase reset markers in ", tm_path,
                                   r.error());
        }
        auto sf = read_settings_file(set_path.string(), &load_reason);
        if (!sf) {
            return sidecar_failure("Invalid settings in ", set_path,
                                   sf.error());
        }
        // The source's own path composes the deliverable, its folder's name
        // (render_output_source_collision; architect approval 2026-12-09), so
        // the refusal names the output alone: no setting made it.
        if (auto collision = render_output_source_collision(path)) {
            return path_failure(
                "The render output ", *collision,
                shown_project_path(*collision),
                " would overwrite the source audio file");
        }
        tab_a_trim = sf->tab_a.trim;
        tab_b_trim = sf->tab_b.trim;
    } else {
        // No sidecar yet: the load stamps the full window on both tabs, which
        // is inside the wall by construction, as the marker templates are.
        const TrimState full = full_trim_window(info->frames);
        tab_a_trim.begin_frame = tab_b_trim.begin_frame = full.begin_frame;
        tab_a_trim.end_frame   = tab_b_trim.end_frame   = full.end_frame;
    }
    if (auto defect = first_past_eof_wall_defect(
            slice_to_warp_markers(warp.markers()),
            slice_to_phase_reset_markers(phase_resets.markers()),
            tab_a_trim, tab_b_trim, info->frames, info->sample_rate)) {
        return plain_failure(std::move(*defect));
    }
    return std::nullopt;
}

bool GuiFileLoader::load_file(const GuiProjectSource& project,
                              int& held_display_width_px) {
    const std::string path = project.source.string();
    // NO EXTENSION REFUSAL STANDS HERE, and none is wanted (2026-09-02): a
    // project's source is `resolve_project`'s own answer, the folder's one
    // `.wav`, on both roads (startup's remembered/first-valid folder and the
    // picker's reopen), so nothing can hand this function a peaks path. A stray
    // `.samples` or `.peaks` file reaching a future road has no RIFF magic and
    // takes the generic unknown-magic refusal below — no special-cased handling.
    //
    // Preflight. Print the probe owner's diagnostic verbatim in the unified
    // shape: a malformed but recognized WAV (duplicate chunk, truncated
    // header) must not be misread as an unsupported format. The convert-once
    // acquisition hint applies only when the magic
    // matched no container at all (kUnknownAudioMagicError), so it is
    // appended in that one case.
    auto source_info = audio_probe(path);
    if (!source_info) {
        if (source_info.error() == kUnknownAudioMagicError) {
            std::fprintf(stderr,
                "warptempo_gui: Source open failed for '%s': %s; inputs are "
                "WAV only, so convert once at acquisition (e.g. with ffmpeg) "
                "and load the converted file\n",
                path.c_str(), source_info.error().c_str());
        } else {
            std::fprintf(stderr,
                "warptempo_gui: Source open failed for '%s': %s\n",
                path.c_str(), source_info.error().c_str());
        }
        return false;
    }

    // Rates below 44.1k are out of scope by ruling, and the whole-frame gesture
    // pixel guarantees assume the 44100 floor (higher rates only widen the margins).
    if (source_info->sample_rate < 44100) {
        std::fprintf(stderr,
            "warptempo_gui: Source load failed for '%s': sample rate %d is "
            "below the 44100 floor\n",
            path.c_str(), source_info->sample_rate);
        return false;
    }

    // The corpus is stereo, and mono-for-sale is delivered as locked stereo, so
    // off-corpus channel counts are refused rather than supported (convert once
    // outside, e.g. with ffmpeg). The stereo invariant also makes every
    // product-written wav payload even (see WavWriter::close), so the RIFF
    // odd-payload pad byte stays unreachable.
    if (source_info->channels != 2) {
        std::fprintf(stderr,
            "warptempo_gui: Source load failed for '%s': %d channels (stereo "
            "sources only)\n",
            path.c_str(), source_info->channels);
        return false;
    }

    // NOTHING IS PAINTED FOR THE LOAD: it runs under the open's presentation
    // hold (platform.h's head), the glass keeping the hold's one frame — the
    // empty waveform, presented at this load's entry (main.cpp) — until the
    // finished picture.
    app.loading       = true;

    // THE WORKING COLUMN (working_column_frames, app_state.h, the rule): the
    // process holds THE DISPLAY'S WIDTH (gui.display_width_px(), the contract
    // at platform_android.h), read here once at its first project's load, and
    // every load computes its own rate's column from that held width,
    // published on the audio and handed to the gain derivation. The figure is
    // known by now: it is the surface init() adopted. A width of 0 (no window
    // adopted) would take the window's width, with a stderr line — the same
    // figure on the tablet's full-screen window. One stderr line per load
    // names the column and the held width, which the tablet reads in logcat.
    if (held_display_width_px <= 0) {
        held_display_width_px = gui.display_width_px();
        if (held_display_width_px <= 0) {
            held_display_width_px = app.width;
            std::fprintf(stderr,
                         "warptempo_gui: no display width reported; the "
                         "working column holds the window's %d px\n",
                         held_display_width_px);
        }
    }
    assert(held_display_width_px > 0);
    const int64_t working_column = working_column_frames(
        source_info->sample_rate, held_display_width_px);
    std::fprintf(stderr,
                 "warptempo_gui: working_column=%lld (display_w=%d, %d Hz)\n",
                 static_cast<long long>(working_column), held_display_width_px,
                 source_info->sample_rate);

    GuiAudio next;
    const auto t0 = std::chrono::steady_clock::now();
    // Loading is a blocking, uninterruptible phase: the run loop is suspended
    // for the whole synchronous decode/pyramid/install, so the callback below
    // only asks the platform's paint (drain_events processes no looper
    // source; the paint it reaches is withheld by the open's hold) and never
    // reports cancel. A close request made during loading (a Back the
    // platform answers with a finish: platform_android.h's set_on_close)
    // is not observed until the load completes; the queued event is then read when run()
    // resumes and the deferred quit is honored on completion (the hold drops
    // every other queued press — run_project's hook block, main.cpp). An
    // urgent abort is the system's force-stop.
    const bool ok = next.load(path, working_column, [&](float) {
        // The platform's drain_events, across a multi-frame load (its
        // contract at its definition, platform_android.cpp).
        gui.drain_events();
    });
    const auto t1 = std::chrono::steady_clock::now();

    if (!ok) {
        // The sole source load (at launch) failed to decode. GuiAudio::load
        // already printed the reason; there is no prior project to fall back
        // to and no in-session way to load another, so exit — the user reads
        // the terminal and relaunches.
        app.loading       = false;
        gui.request_exit();
        return false;
    }

    audio = std::move(next);
    app.loading       = false;

    app.playhead_cursor_sample       = 0;
    app.viewport_start_sample = 0;
    // Open at the working zoom (one working column per pixel) for normal
    // files; a file too short for it opens at its effective ceiling
    // (whole-song-visible) instead.
    app.zoom_level = std::min(kWorkingZoomLevel, effective_max_zoom_level(
        waveform_area(app).w, audio.total_frames(), audio.working_column()));
    clamp_viewport_start(app, audio, ViewportLattice::Exact);

    // (NO SCALE RESET HERE: the scale is the DISPLAY's density, and gui_main
    // has already applied it before this load begins, so re-seeding it to 100
    // here would throw away the live value.)
    // THE SIDECARS: the three fixed names in the source's folder, the
    // project's (`.warpmarkers`, `.phaseresetmarkers`, `.settings`:
    // project_sidecar_path, project_model.h, whose head owns the rule,
    // architect 2026-12-09), and the three templates written for a NEW
    // project alone. THE WAV'S OWN STEM names one thing and no sidecar: the
    // peaks cache beside it (cache_path_for, audio.cpp); the final render is
    // named by the project's folder (render_output_stem, architect approval
    // 2026-12-09).
    std::filesystem::path apath(path);
    std::filesystem::path parent = apath.parent_path();
    if (parent.empty()) parent = std::filesystem::path(".");
    const std::filesystem::path wm_path =
        project_sidecar_path(parent, kSidecarWarp);
    const std::filesystem::path tm_path =
        project_sidecar_path(parent, kSidecarPhaseReset);
    const std::filesystem::path set_path =
        project_sidecar_path(parent, kSidecarSettings);
    app.warpmarkers_path      = wm_path.string();
    app.phaseresetmarkers_path = tm_path.string();
    app.settings_path         = set_path.string();
    app.source_audio_path     = path;
    // THE PROJECT NAME (architect 2026-08-01): the name of the project's
    // folder under the projects path — `<projects_path>/K551/take3.wav` is
    // "K551". The folder is what the architect calls the project, and it reads
    // and versions better than the audio filename; it names the final render
    // too (render_output_stem, architect approval 2026-12-09). The chrome's top row shows it as its title after Open (the
    // BAR section, ui_snapshot.cpp's write_bar; architect 2026-12-08), and
    // the window has no title surface; the dirty indicator is the Save key's dot (the KEYS section's badge,
    // save_badge_shown).
    //
    // TAKEN FROM THE RESOLVED PROJECT, never derived from the source's parent:
    // the model already answered which folder this is, and a derivation off the
    // canonical source would answer the LINK TARGET's folder wherever a symlink
    // is in the way — a name the user never chose, and one the Open project
    // picker's already-open compare would then miss. This is the field's ONE producer
    // (the statement is at AppState::project_name).
    app.project_name = project.name;

    // THE REQUIRED-FILE RULE (architect 2026-09-15, "we never support legacy
    // — strictly migrate to the new and require manual update"; the one owner
    // is sidecar_set_presence, settings_io.h, which source_load_dry_run asks
    // too): a folder carrying NO sidecar is a new project and gets the three
    // templates; a folder carrying ALL THREE loads them; a folder carrying some
    // and not all is refused naming the missing file, and NOTHING is written —
    // a project missing a sidecar of the set is migrated by hand. Any other
    // file beside the source is unrecognized and unread (architect
    // 2026-09-23). The refusal is this load's own class, FATAL, like every
    // refusal below.
    {
        auto presence = sidecar_set_presence(parent);
        if (!presence) {
            // An APPENDED reason is lowercase (notifications.h).
            std::fprintf(stderr,
                "warptempo_gui: Source load aborted: %s\n",
                lowercase_initial(presence.error().diagnostic).c_str());
            gui.request_exit();
            return false;
        }
        if (*presence == SidecarSetPresence::None) {
            create_if_missing(wm_path, "0|1.00\n");
            // The empty file is the canonical blank phase reset sidecar:
            // resets have no mandatory first marker, so the seed is empty
            // content, unlike warp's seeded first-marker line.
            create_if_missing(tm_path, "");
            // The first-open template stamps the FULL trim window for this
            // source on both tabs, so it needs the loaded total (the grammar
            // has no unset spelling; format_default_settings_template).
            create_if_missing(set_path,
                              format_default_settings_template(
                                  audio.total_frames()));
        }
    }

    // Load the markers file. A present-but-malformed sidecar aborts the
    // load: GuiWarpMarkers::load clears the store before parsing, so a parse
    // failure would leave an empty in-memory store while the authored file
    // sits on disk. GuiSaveOps::save writes the stores unconditionally on
    // Ctrl+S, so continuing would let one later save overwrite the authored
    // sidecar. Aborting preserves the on-disk file, the same contract as a
    // corrupt audio file or invalid engine settings below.
    app.warpmarkers.clear();
    app.phaseresetmarkers.clear();
    selection.clear_selection();
    app.active_markers_view    = 'W';
    app.drag = DragState{};
    // The flag's OTHER drag, cleared with its sibling. Its lamp
    // (value_drag_lamp) and the sticky ctrl below are lamps
    // this body leaves standing — the fresh AppState's own, both dark: it
    // resets the in-flight GESTURE state alone.
    app.value_drag = ValueDragState{};
    app.region_drag = RegionDragState{};
    app.pending_marker_press = PendingMarkerPress{};
    app.scroll_drag = ScrollDragState{};
    app.double_click = DoubleClickCandidate{};
    // The STICKY CTRL is not cleared here (architect 2026-09-10). It is a
    // session TOOL POSTURE now, in the session lamps' family (AppState::follow
    // among them) — this body does not clear `add_to_selection`, and it has
    // nothing to clear either: this is the FRESH AppState's own first load,
    // load_file having exactly one caller (main.cpp's project entry), so the
    // bit is already dark when it runs. Its writers are its own toggle and
    // the act class at selection_consumed — and a project reopen builds a new
    // AppState rather than loading into this one; the contract is at
    // AppState::add_to_selection.
    // (The displayed hit map is reset in apply_settings_engine_and_prefs, this
    // load's own view-establishment routine, not here.)
    // Project trim is not cleared implicitly by the fresh-ViewState assignment
    // (it lives on AppState now). SEED IT TO THE FULL WINDOW explicitly before
    // the initial-playhead read: the window is always set (2026-07-30), so
    // "reset" means [0, total-1] for THIS source, through the one seeding owner
    // full_trim_window (app_state.h). The audio is already loaded above, so the
    // total is known here. A .settings always carries the four trim keys, so its
    // parse always overwrites this; the seed covers the no-.settings /
    // first-open path and keeps a launch from reading a leftover pair out of the
    // base-state struct.
    app.trim = full_trim_window(audio.total_frames());
    // Fresh file = fresh history. Both stacks cleared; the loaded state
    // is the saved baseline (signed_distance = 0, valid).
    app.history.reset();
    app.dirty                     = false;
    app.warp_dirty                = false;
    app.phase_reset_dirty         = false;
    // The load is the ONE dirty transition that does not go through
    // Undo::recompute_dirty (it assigns the three flags outright); that tail is
    // the other transition site, and those two are the whole inventory, since
    // the three flags above have no other writer in the tree.
    // The flag's picture, Save's grey (plain_save_actionable; Save's dot,
    // save_badge_shown, compares against the baseline the open takes after
    // this load), needs no damage call here: this body
    // invalidates the WHOLE WINDOW at its return below, and the open's
    // release paints the whole window again (platform.h's head).
    if (auto r = app.warpmarkers.load(wm_path.string()); !r) {
        std::fprintf(stderr,
            "warptempo_gui: Source load aborted: invalid warp markers in "
            "'%s': %s\n",
            wm_path.string().c_str(), r.error().c_str());
        gui.request_exit();
        return false;
    } else {
        std::fprintf(stderr, "warptempo_gui: Parsed %zu markers from %s\n",
                     app.warpmarkers.markers().size(), wm_path.string().c_str());
    }

    // Load the phase reset markers file. The empty file is the canonical
    // no-resets form and parses to an empty list; the required-file rule
    // above guarantees the file is present, so the load is unconditional. A
    // present-but-malformed sidecar aborts the load: GuiPhaseResetMarkers::load
    // clears the store before parsing, so a parse failure would leave an empty
    // in-memory store while the authored file sits on disk, and an unconditional
    // Ctrl+S save would later overwrite it. Aborting preserves the on-disk file,
    // the same contract as the warp load above.
    if (auto r = app.phaseresetmarkers.load(tm_path.string()); !r) {
        std::fprintf(stderr,
            "warptempo_gui: Source load aborted: invalid phase reset "
            "markers in '%s': %s\n",
            tm_path.string().c_str(), r.error().c_str());
        gui.request_exit();
        return false;
    } else {
        std::fprintf(stderr, "warptempo_gui: Parsed %zu phase_resets from %s\n",
                     app.phaseresetmarkers.markers().size(),
                     tm_path.string().c_str());
    }


    // THE PRELIMINARY CURSOR SEED: the navigation range's begin
    // (Viewport::trim_range), which here is frame 0 in either view — the
    // trim is still the full window seeded above, the `.settings` read
    // below — and the viewport's start with it. THE PARSED TAB'S OWN SAVED
    // CURSOR, VIEWPORT AND TRIM REPLACE ALL THREE below (the parsed-tab
    // activation block); where no `.settings` exists the tabs are seeded
    // from this state just below, so the activation hands it back.
    // Deliberately unclamped: frame 0 is inside the playhead's
    // [0, total - 1] domain (move_playhead_to holds the ruling).
    app.playhead_cursor_sample = viewport.trim_begin_sample();
    app.viewport_start_sample = app.playhead_cursor_sample;
    clamp_viewport_start(app, audio, ViewportLattice::Exact);

    // Seed both tabs with the freshly-computed default post-load state.
    // Parsed .settings values overwrite per-key below.
    ViewState default_tab;
    default_tab.viewport_start_sample = app.viewport_start_sample;
    default_tab.zoom_level            = app.zoom_level;
    default_tab.playhead_cursor_sample       = app.playhead_cursor_sample;
    // Per-tab trim seeds the FULL window for this source, exactly like the live
    // app.trim seed above: a ViewState's default-constructed pair is [0, 0],
    // canonical only at total == 1, so the total has to be applied here rather
    // than left to the struct default.
    default_tab.trim                  = full_trim_window(audio.total_frames());
    app.tab_a          = default_tab;
    app.tab_b          = default_tab;
    app.engine_settings = EngineSettings{};

    // The whole-file strict settings schema (read_settings_file,
    // settings_file.h), shared verbatim with the dry run so a sidecar set
    // is loadable on both roads or neither. Any schema violation —
    // unknown key, duplicate, malformed value, missing required
    // key — aborts the load with the first error,
    // the same shape as a corrupt audio file: the load fails and the
    // process exits, so the user never sees a half-loaded state. Persisted
    // viewport/playhead positions are display scratch, not authored data:
    // they carry no audio-relative range check and apply verbatim, the
    // runtime clamps owning any out-of-range value — clamp_viewport_start for
    // the viewport, and the live-domain playhead clamp
    // (clamp_playhead_to_live_domain, both tab snapshots) at the end of this
    // block, the earliest point the persisted S/T domain is computable. Trim
    // bound ordering is normalized, not checked: a per-tab pair with end <=
    // begin RESETS both of that tab's bounds to the song edges after the
    // adversarial walls run (the crossed-reset block below the past-EOF guard),
    // and the render's ambiguous-trim fallback renders untrimmed — never a
    // refusal.
    {
        auto sf_r = read_settings_file(app.settings_path);
        if (!sf_r) {
            std::fprintf(stderr,
                "warptempo_gui: Source load aborted: invalid settings in "
                "'%s': %s\n",
                app.settings_path.c_str(), sf_r.error().c_str());
            gui.request_exit();
            return false;
        }
        const SettingsFile& sf = *sf_r;
        // Source-clobber guard, load-fatal: a source whose folder-named
        // deliverable resolves onto the source audio itself would be
        // overwritten at render time. The deliverable is composed from the
        // source's path alone (render_output_stem, its folder's name;
        // architect approval 2026-12-09), so no setting reaches it; what
        // keeps the refusal reachable is a link made outside the app, stated
        // at the predicate (render_output_source_collision,
        // render_output_naming.h). Refused here at load, the earliest
        // boundary, in the same abort-and-exit shape as the other load
        // refusals, and by the dry run alike (source_load_dry_run).
        if (auto collision =
                render_output_source_collision(app.source_audio_path)) {
            std::fprintf(stderr,
                "warptempo_gui: Source load aborted: the render output '%s' "
                "would overwrite the source audio file\n",
                collision->string().c_str());
            gui.request_exit();
            return false;
        }
        // The schema already enforced syntax, non-negativity, and the zoom
        // vocabulary; the per-tab view scratch applies verbatim here. Viewport
        // and playhead positions are display scratch, not authored data, so
        // there is no audio-relative range check on them — the runtime clamps
        // own any out-of-range value.
        auto apply = [&](const SettingsFileTab& src, ViewState& dst) {
            dst.viewport_start_sample = src.viewport_start;
            dst.zoom_level            = src.zoom;
            // Applied verbatim here; the live-domain clamp runs on both tab
            // snapshots after this settings block, once the persisted S/T
            // domain is computable (the clamp site below).
            dst.playhead_cursor_sample = src.playhead;
        };
        apply(sf.tab_a, app.tab_a);
        apply(sf.tab_b, app.tab_b);
        // Engine block plus the scalar view state (active_audio_view,
        // active_markers_view, active_tab_view), VALUES ONLY. The
        // one side effect that consumes these (on_resize) stays below where it
        // always ran.
        apply_settings_engine_and_prefs(app, viewport, sf);
        // Per-tab trim: both bounds are always meaningful in the schema (the
        // `-1` unset spelling died 2026-07-30 and is now a load-fatal malformed
        // value), so the pair applies verbatim, overwriting the full-window
        // seed above. A crossed/equal pair normalizes in the reset block after
        // the past-EOF guard below (order rationale there).
        app.tab_a.trim.begin_frame = sf.tab_a.trim.begin_frame;
        app.tab_a.trim.end_frame   = sf.tab_a.trim.end_frame;
        app.tab_b.trim.begin_frame = sf.tab_b.trim.begin_frame;
        app.tab_b.trim.end_frame   = sf.tab_b.trim.end_frame;
        app.tab_a.read_only = sf.tab_a.read_only;
        app.tab_b.read_only = sf.tab_b.read_only;
        // Persisted viewport/playhead positions are display scratch, not
        // authored data: they apply verbatim (above) with no load-range
        // check. The runtime clamps own any out-of-range value harmlessly —
        // clamp_viewport_start for the viewport, and the live-domain
        // playhead clamp (clamp_playhead_to_live_domain, both tab snapshots)
        // immediately after this block.
    }
    // THE SCORE (architect 2026-10-26 night: "score should not be
    // load-fatal"), read beside the sidecars and never refusing the load:
    // the score viewer's own file (score_viewer_file.h's three outcomes —
    // absent and malformed both the defaults, malformed with its one line)
    // sets the four keys, each tab's remembered position applied verbatim
    // like the playhead (the viewer clamps at use, score_viewer.h); then the
    // project's own `score/` folder (score_folder_of; architect 2026-12-09,
    // no key names another), score_pages.h's three outcomes: no pages.txt is
    // no score, silently; a malformed or unreadable pages.txt or a page's
    // file missing is no score and ONE stderr line, the SCORE key grey
    // (seat_score_from_disk, the two reads in that order).
    seat_score_from_disk(app, parent);

    // If the parsed .settings landed us in target view, the deformed
    // total the viewport clamp below needs is derived on demand from the
    // warp_frame_map cache by live_total_frames (the markers and engine_settings
    // it derives from are already loaded at this point). No cached total
    // to populate here — a file that *opens* in target view gets the
    // correct deformed length on first read, same as the S→T toggle path.

    // Persisted playheads clamp into the live domain HERE — the earliest
    // point the persisted S/T domain is computable (active_audio_view and
    // the markers/engine settings the target total derives from are all
    // applied above; both tabs live in that one global domain, so one
    // total clamps both). Load-lenient stays: clamping is the ruling, not
    // a refusal — in-domain values pass through unchanged, and a
    // load-legal playhead == total silently rests at
    // total - 1, the ruled rest domain ([0, total - 1],
    // move_playhead_to). This bounds the value BEFORE any consumer's
    // translation arithmetic (the S/T toggle's double->int64 conversion,
    // Space's lead-in launch offset) rather than at first gesture use.
    app.tab_a.playhead_cursor_sample = clamp_playhead_to_live_domain(
        app.tab_a.playhead_cursor_sample, app, audio);
    app.tab_b.playhead_cursor_sample = clamp_playhead_to_live_domain(
        app.tab_b.playhead_cursor_sample, app, audio);

    // Activate the parsed-tab: copy its snapshot into the live AppState
    // fields. active_tab_view was set from the parsed-settings block above.
    {
        const ViewState& parsed_tab = (app.active_tab_view == 'B')
                                      ? app.tab_b : app.tab_a;
        app.viewport_start_sample = parsed_tab.viewport_start_sample;
        app.zoom_level            = parsed_tab.zoom_level;
        // Already clamped into the live domain by the tab-snapshot clamp
        // above, so the live copy is in [0, total - 1] by construction.
        app.playhead_cursor_sample       = parsed_tab.playhead_cursor_sample;
        app.trim                = parsed_tab.trim;
        clamp_viewport_start(app, audio, ViewportLattice::Exact);
    }

    // Adversarial past-EOF guard: hard-fail the load like a corrupt audio
    // file when any marker or any tab's trim sits past its wall. Such a
    // position is uncommittable through the GUI (the marker EOF walls and the
    // per-bound trim walls) and a sidecar applies only to the audio it was
    // authored against, so a past-EOF position means the audio was swapped
    // outside the GUI. BOTH tabs' trim is checked — trim is per-tab, and an
    // inactive-tab bound would otherwise load and go live on the next tab
    // switch. The seven wall comparisons live in first_past_eof_wall_defect
    // (marker_store_validate.h), the one implementation the dry run runs too —
    // a file set is loadable or not, the same on both roads. The
    // render-boundary EOF refusals downstream stay as breach backstops for
    // hand-edited maps.
    {
        auto trim_of = [](const TrimState& t) {
            SettingsTrim s;
            s.begin_frame = t.begin_frame;
            s.end_frame   = t.end_frame;
            return s;
        };
        const auto detail = first_past_eof_wall_defect(
            slice_to_warp_markers(app.warpmarkers.markers()),
            slice_to_phase_reset_markers(app.phaseresetmarkers.markers()),
            trim_of(app.tab_a.trim), trim_of(app.tab_b.trim),
            audio.total_frames(), audio.sample_rate());
        if (detail) {
            // An APPENDED reason is lowercase (the rule and its one owner
            // lowercase_initial are at notifications.h): this seam appends
            // the frozen producer's sentence, while the dry-run card above
            // uses that same string WHOLE and so leaves it capitalized.
            std::fprintf(stderr,
                "warptempo_gui: Source load aborted: %s\n",
                lowercase_initial(*detail).c_str());
            gui.request_exit();
            return false;
        }
    }

    // Load crossed-reset: a persisted per-tab trim pair with end <= begin —
    // exact integer compare — RESETS BOTH of that tab's bounds to the song
    // edges, one stderr line per reset tab (crossed/equal cannot REST anywhere;
    // the trim sibling of the marker normalizations, gesture half at
    // auto_clear_crossed_trim, which spells the same full-window-first
    // precedence so a one-frame source's canonical [0, 0] is not read as
    // crossed).
    //
    // THIS ARM HAS NO GUI PRODUCER LEFT, AND IS KEPT ANYWAY (architect
    // 2026-08-02). No gesture can write a crossed pair into a .settings any
    // more: every trim commit route runs auto_clear_crossed_trim before it
    // rests, and the SWEEP orders its pair. What reaches here is
    // therefore a HAND-EDITED pair only — the shape the load boundary otherwise
    // hard-fails (the -1 spelling, font_size, a past-EOF bound). The architect
    // ruled the exception deliberately: a crossed pair is a plausible
    // slip of the hand in an editable file, and the answer to it is the Reset Trim
    // full-window reset applied at load rather than a refused source. This is
    // the ONE crossed-pair recovery, and it is semantically Reset Trim — the same
    // full window, through the same full_trim_window formula.
    //
    // Deliberately AFTER the adversarial past-EOF
    // hard-fail above: a crossed pair containing a past-EOF bound must
    // still abort the load, identically in the dry run (which reads the
    // same values, runs the same wall check, and has no reset) — resetting
    // first would swallow the adversarial defect on one road only. The
    // live app.trim mirror was copied from the active tab at activation
    // above, so it re-syncs after the resets. Render-entry sidecars reach
    // memory through load_render_entry_in_place's own application path and
    // deliberately skip this: they are written once at dispatch from a live
    // store that can never rest crossed — trusted, no re-check.
    {
        const int64_t total = audio.total_frames();
        const auto clear_crossed_tab = [total](TrimState& t, char tab_name) {
            if (trim_is_full_window(t, total)) return;
            if (t.end_frame <= t.begin_frame) {
                t = full_trim_window(total);
                std::fprintf(stderr,
                    "warptempo_gui: Tab %c trim bounds crossed or equal; "
                    "both reset to the song edges\n",
                    tab_name);
            }
        };
        clear_crossed_tab(app.tab_a.trim, 'A');
        clear_crossed_tab(app.tab_b.trim, 'B');
        app.trim = (app.active_tab_view == 'B') ? app.tab_b.trim
                                                : app.tab_a.trim;
    }

    // Bring up the audio device bound to the new sample buffer. Init
    // failure disables playback but leaves the rest of the GUI usable.
    // Domain offset 0: the source is its own domain origin.
    if (!playback.init(audio.sample_rate(), audio.channels(),
                       audio.samples_ptr(), audio.total_frames(), 0)) {
        std::fprintf(stderr,
            "warptempo_gui: Playback disabled; space bar will no-op.\n");
    }
    // Route the load's geometry consequences through the same rebuild path a
    // window resize performs: on_resize re-clamps zoom/viewport against
    // the strip geometry, the next redraw re-measures
    // the grid metrics, and the cache fingerprints (area dims keyed off the
    // strip heights, which sum the per-lane metrics — main.cpp's
    // lane table, lane_height, is the one place that enumerates which metric
    // sizes which lane) rebuild the waveform/flag surfaces. The full-window
    // invalidation at the end of this load supplies the damage, mirroring the
    // resize path's full-surface damage.
    //
    // (NO SCALE OR TOUCH-SLOP PUSH HERE: the scale is the display's density,
    // applied by gui_main before the window is even created, so it is
    // installed — and right on the first painted frame — long before this
    // load runs. Both pushes have that one place; the touch slop's is named
    // at GuiInputCore::set_touch_slop_px.)
    paint_handler.on_resize(app.width, app.height);

    const double load_ms =
        std::chrono::duration<double, std::milli>(t1 - t0).count();
    // The load's time includes the gain curve, read from the `.peaks` cache
    // or, on a miss, derived inside it (whose own `gain_derive=` line names
    // the derivation's share, GuiAudio::load).
    std::fprintf(stderr,
                 "warptempo_gui: Loaded %s: sr=%d, channels=%d, frames=%lld, "
                 "pyramid_levels=%d, load_time=%.1f ms\n",
                 path.c_str(), audio.sample_rate(), audio.channels(),
                 static_cast<long long>(audio.total_frames()),
                 audio.num_levels(), load_ms);

    // Target-view validity gate, load half: restoring active_audio_view=T
    // from .settings is an entry into target view and is gated by EXACTLY
    // the predicate that gates a keyboard S → T entry —
    // validate_target_view_entry (input_handler.h): resolve the loaded warp
    // store (the resolver normalizes ambiguous arrangements to tempo 1.00,
    // one stderr line per timestamp — marker arrangements always enter) and
    // build the whole-song warp_frame_map with the loaded scale. Trim plays
    // no part (crossed/equal reset above; an ambiguous trim at render
    // time falls back to untrimmed), so a persisted T view restores
    // whenever the map builds. Every input the walk consumes is in place by
    // this point: markers (parsed above, default zero-marker seeded) and
    // engine settings (strict block above). On failure — the tripwire-class
    // build failures only — force source view SILENTLY, naming the cause on
    // stderr and nowhere else. THE `t` ENTRY REFUSES IDENTICALLY (architect
    // 2026-08-30): one predicate, one answer, the same stderr
    // sentence at both surfaces (the ruling is at the predicate's
    // declaration, input_handler.h). Forcing 'S' intentionally means a later
    // save persists active_audio_view=S — the saved line reflects the view
    // actually shown.
    if (app.active_audio_view == 'T') {
        auto entry = validate_target_view_entry(
            app.warpmarkers.markers(),
            app.engine_settings.scale,
            audio.sample_rate(),
            static_cast<long>(audio.total_frames()));
        if (!entry) {
            std::fprintf(stderr,
                         "warptempo_gui: Target view entry refused: %s\n",
                         entry.error().c_str());
            app.active_audio_view = 'S';
            // The column stays as the file names it: T+P forced to source is
            // S+P, a view in its own right (architect 2026-10-12).
            // The tab-activation and playhead clamps above ran against the
            // target-domain total (live_total_frames consults the target map
            // cache while active_audio_view=='T'); with the view forced back
            // to source the source total governs, so re-clamp the viewport
            // and both tabs' playheads plus the live copy — cheap insurance
            // for the forced-S path (with the map unbuildable the earlier
            // clamps already fell back to the source total, so this is
            // usually a no-op).
            clamp_viewport_start(app, audio, ViewportLattice::Exact);
            app.tab_a.playhead_cursor_sample = clamp_playhead_to_live_domain(
                app.tab_a.playhead_cursor_sample, app, audio);
            app.tab_b.playhead_cursor_sample = clamp_playhead_to_live_domain(
                app.tab_b.playhead_cursor_sample, app, audio);
            app.playhead_cursor_sample = clamp_playhead_to_live_domain(
                app.playhead_cursor_sample, app, audio);
        }
    }

    // COINCIDENCE AUTO-SELECT, the load chokepoint (the rule, the formula and the
    // authoritative call-site inventory live at auto_select_marker_at_playhead,
    // input_pointer.cpp / input_handler.h). A
    // parsed `.settings` carries a playhead but never a selection, so the
    // session opens with a marker selected exactly when the restored cursor lands
    // on one — the entry reads like a marker click, with the cursor standing on
    // the selected flag from the first frame. PLACED HERE, past the target-view
    // validity gate and its forced-S re-clamps: the scan's conversion is
    // domain-dependent (source view identity, target view through the warp map),
    // so it must read the view the session actually opens in and the playhead's
    // final value. The full-window invalidate at the tail paints the result.
    auto_select_marker_at_playhead(app, audio, selection, viewport);

    // THE PROJECT OPEN'S SWEEP (architect 2026-12-15; its one seat, this
    // load, and why are at remove_unlisted_batch_folders, renders_dir.h):
    // every batch folder under the project's `tmp/` that lists no render
    // goes — what a process killed mid-cell left, which no act's terminal
    // ran to clean. Ahead of the session's first render, the preview below.
    remove_unlisted_batch_folders(project_batch_root(app.source_audio_path));

    // If the load landed us in target view — the parsed settings said 'T'
    // AND the loaded state passed the same validity walk that gates a
    // keyboard S → T entry (the gate above) — dispatch a fresh target
    // render now so the first Space press is ready without a first-edit
    // wait. The target buffer is empty on this sole load; ensure_ready's
    // is_dirty_=true (its construction default) falls through to
    // trigger(). No-op if active_audio_view=='S', including an invalid
    // target-view load just forced to source view: the eager preview waits
    // for a clean `t` entry. A load just loads — whatever the marker
    // stores hold, the parser resolver normalizes ambiguous arrangements
    // to tempo 1.00 when they first resolve (one stderr line per
    // timestamp); nothing gates or modals in the GUI.
    target_render.ensure_ready();

    gui.invalidate_region(0, 0, app.width, app.height);
    return true;
}
