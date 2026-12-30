#pragma once

#include "app_state.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <utility>

class GuiAudio;
class GuiPlatform;
class GuiPlayback;

// WHICH ACT ASKS THE LANDING OWNER (Viewport::land_subject) TO LAND ITS
// SUBJECT (architect 2026-09-24). A REQUIRED argument with no default, the
// same discipline as MarkerLandingFrame (app_state.h), so a new caller cannot
// compile without saying which answers it means:
//   * `Walk` — the Tab walk in both audio views, live and `h`, the
//     marker drop's landing (architect 2026-10-29) and the skips' (Go to
//     Start and Go to End, tap and hold, live and `h`; architect
//     2026-12-18): centered at
//     the working zoom, as painted, whether on screen or not, arming the
//     hold; at every other zoom, finer or coarser, nothing on screen and
//     centered where found off screen, arming no hold (architect 2026-12-08;
//     2026-12-30) (the
//     paired marches do not come
//     here: each of their steps centres through bare `c`'s own act, 2026-09-26);
//   * `Restore` — the undo / redo restore, a Load in Place's landing
//     among it (Undo::restore_visual_tail), singleton or group, the
//     phase-reset pastes' landing by the group's body
//     (land_and_frame_active_markers), and, by the group's camera
//     (show_subject_places, input_handler.h; architect 2026-12-30), an edit
//     over a group, a delete's emptied places and a restore's step's that
//     selects none, and Edit's and BPM Iterations' opens by their keys:
//     nothing wholly on screen, and a
//     subject not wholly on screen that fits centered on its midpoint, at
//     every zoom (architect 2026-12-28).
// The full answers, the hold rule and the ruled-out cameras are at the
// definition (viewport.cpp). No `Gui` prefix: a small policy enum like its
// neighbours.
enum class LandingKind { Walk, Restore };

// THE SURFACE-TOP RECT [0, y1) AT THE SURFACE'S WIDTH, damaged now: the
// lanes of the viewport, the zoom and the cursor stand from the surface's
// first row (render.h's THE SURFACE IS THE CANVAS COLUMN). The ONE road for
// every rect that covers them from the top: Viewport::invalidate_waveform_area
// (whose declaration below holds the lane inventory), the viewport routes'
// top-strip damage, and the waveform cache's four (the async publish, the
// synchronous rebuild, the deferred basis repair and the flag cache's stage
// wherever it declares the whole area, waveform_cache.cpp).
void damage_window_top_rows(AppState& app, GuiPlatform& gui, int y1);

// Viewport mutators and invalidation helpers. The struct holds references
// to the long-lived state the methods read and write.
struct Viewport {
    AppState&                       app;
    const GuiAudio&                 audio;
    GuiPlatform&                         gui;
    GuiPlayback&                    playback;

    Viewport(AppState&                       app_,
             const GuiAudio&                 audio_,
             GuiPlatform&                         gui_,
             GuiPlayback&                    playback_)
        : app(app_),
          audio(audio_),
          gui(gui_),
          playback(playback_) {}

    // Trim helpers — THE NAVIGATION RANGE: the trim bounds Home/End jump to
    // and the load-time playhead rests at. THE GUI'S OWN PLAYBACK DOES NOT
    // READ THIS (playback_lifecycle.cpp owns the split: the
    // song's end in source view, the bound preview buffer's in target); TWO
    // PLAYBACK CONSUMERS, both the console's — the car's loop window
    // (GuiPlaybackLifecycle::car_toggle_playback, 2026-09-17), which loops
    // exactly the range Home and End land on, always from its begin, and the
    // console's seek (seek_live_session_by, 2026-11-20), which reads it for a
    // once-through play's lower wall and its degenerate-trim silence. The car
    // shares this range with Home and End by reading the same owner, not by
    // composing their acts. IN SOURCE VIEW IT IS THE WHOLE PIECE, {0, total}
    // (architect 2026-12-03: "build trim belongs to target view whole"; the
    // rule's one statement and its readers at trim_stands_in_view,
    // app_state.h): every reader above follows from this one owner, so in
    // source view Home and End land on the piece's ends (their holds then
    // landing on the same frames, the skips' hover line dropping and their
    // face greying by the landing owner's own compare,
    // playhead_skip_landing_frame), the load-time playhead rests on frame 0,
    // and the car loops the whole piece and walls its seek at its ends.
    std::pair<int64_t, int64_t> trim_range() const;
    int64_t                     trim_begin_sample() const;
    int64_t                     trim_end_sample() const;

    // Worker kick: requests an immediate waveform regeneration instead of
    // waiting for the next platform tick. IT IS NOT THE VIEWPORT'S OWN
    // KICK: viewport changes take the SYNCHRONOUS route, and this is the
    // fallback named below.
    // Set from main.cpp to paint_handler.maybe_enqueue_waveform_render().
    // Held as a std::function rather than a GuiPaintHandler& so viewport.cpp
    // keeps no compile-time edge to paint_handler.h. kick_waveform_render()
    // is null-safe: if the callback is unset (e.g. before main.cpp wires it),
    // it no-ops. The enqueue is idempotent against the on_tick backstop —
    // both dirty-check the same pending fingerprint, so a redundant call is
    // a cheap no-op. Its call sites are the callback-unwired fallbacks of
    // kick_waveform_sync and owe_camera_frame below; the async path's own
    // inventory is stated once at request_waveform_sync_'s block.
    std::function<void()> request_waveform_render_;
    void kick_waveform_render() {
        if (request_waveform_render_) request_waveform_render_();
    }

    // (There is no separate pan kick. Panning routes through
    // kick_waveform_sync below like every other user-driven viewport change,
    // so that moving and resting plates are produced by one path.)

    // One-shot synchronous rebuild kick: for a discrete viewport/view jump,
    // owe the frame's synchronous plate rebuild, so every layer reflects the
    // new state in the one frame that paints. Set from main.cpp to
    // paint_handler.owe_waveform_rebuild(); the debt is paid at the pre-paint
    // hook, or by an event-time flush where a reader needs the output sooner
    // (THE REBUILD IS OWED, below, owns the contract). Held as a std::function
    // for the same no-compile-time-edge-to-paint_handler.h reason as the kicks
    // above. Null-safe: when unset (before main.cpp wires it) it falls back to
    // the async worker kick, so the path stays correct either way.
    //
    // THE CALLER INVENTORY (grep-derived; this is the ONE authoritative copy —
    // every other site carries only its own class statement plus a pointer here,
    // never a second full list). Two axes.
    //
    // AXIS 1 — WHY the plate must land in one frame with the reclamped geometry
    // below (else the overlays — playhead, markers, flags — jump a frame ahead of
    // a stale plate):
    //  - GENERIC viewport / view jumps: the plate CONTENT is unchanged but the
    //    viewport, zoom, or displayed DOMAIN moved. Viewport's own mutators
    //    (the offscreen-follow shift inside reseat_playhead_to, which
    //    move_playhead_to and the re-land of an edit on its marker both reach,
    //    the latter in both audio views (reseat_playhead_on_written_focus,
    //    architect 2026-12-29),
    //    apply_zoom_change,
    //    apply_zoom_to_start, center_viewport_on_playhead, the discrete move's
    //    other three callers (hold_subject_column_after_nudge,
    //    center_off_screen_launch and land_subject),
    //    apply_strip_drag_zoom;
    //    and the camera's flight, owe_camera_frame below, every frame of a
    //    key's move on its spring and its rest),
    //    ALL THREE VIEW SWITCHES, one class: the S/T audio-view
    //    switch (GuiInputHandler::switch_active_audio_view_to) and the A/B tab
    //    switch (GuiActiveViews::switch_active_tab_view_to — the tab pair and
    //    the audition's legs) (both domain flips) and the W/P marker-column switch
    //    (GuiActiveViews::select_active_markers_view) — the column switch moves
    //    neither viewport nor domain, so its plate render is redundant, but
    //    active_markers_view is a flag-cache FINGERPRINT field and this is the
    //    route that lands the flag rebuild in the damaged frame; it joins the
    //    class rather than growing a second flag-only kick (the reason is stated
    //    at its site, active_views.cpp). Bare 1/2/3/4, the ABSOLUTE VIEW
    //    SELECTORS (2026-08-01), add NO fourth site: they run the audio
    //    view's and the column's handlers themselves, so their kicks are those
    //    two entries and this list is unchanged by them.
    //    THE `h` VIEW'S LANE REPUBLISH (GuiInputHandler::republish_history_lane_now,
    //    input_key_dispatch.cpp) is the column switch's class through the
    //    history view's door: its every edge — the entry, the exit and the
    //    `,`/`.` walk's steps — moves flag-cache FINGERPRINT fields (the
    //    history_mode state) and no viewport, and kicks so the arriving lane
    //    lands in the damaged frame (the reason is stated at its site).
    //    The PROPAGATE PASTE'S LANDING TAIL
    //    (land_paste_in_phase_reset_view, phase_reset_propagate.cpp) is the
    //    column-switch case reached by a different door: it calls
    //    switch_active_markers_view_to('P') directly rather than through the
    //    selector, so it kicks at its own tail — after the changed selection, so the
    //    column and the selection hash rebuild together — its only kick of its
    //    own, as it does not cross the audio view (architect 2026-10-14,
    //    Shift+S's symmetry); the framing of its changed set (architect
    //    2026-11-17) kicks only through land_subject or
    //    apply_zoom_to_start, listed above, when it moves the camera. SHIFT+S — THE DROP FROM THE WARP COLUMN
    //    (staying in its audio view, 2026-10-12,
    //    GuiInputHandler::drop_phase_reset_crossing, input_handler.cpp) — is
    //    that same case through a third door and takes the same tail for the
    //    same reason: it calls switch_active_markers_view_to('P') directly
    //    (the writer's selection clear has to land before the drop's
    //    single-select) and kicks after the drop, so the column, the plate
    //    and the new reset's flag land in one frame — its only kick, no
    //    audio switch running ahead of it. Also here:
    //    the nav drag's ZOOM-PHASE FORCE-END (finalize_active_drags,
    //    input_pointer.cpp — the force-end finalizer, its callers enumerated
    //    at its declaration, input_handler.h; a moved zoom-phase drag owes one
    //    synchronous
    //    rebuild there, having no release coordinates for a final apply;
    //    pointer gestures have no cancel) — and main.cpp's tick backstop for
    //    an ASYNC
    //    total change (a preview completion) live here.
    //  - THE PLATE'S OWN GAIN. The gain is the continuous curve derived from
    //    the source at load (GuiAudio::gain_curve), and the plate's gain
    //    field (waveform_gain_fingerprint, warp_frame_map_view.h) has TWO
    //    LIVE INPUTS, the MAGNIFICATION LAMP and ITS SPRING (architect
    //    2026-12-02; AppState::magnify_spring), the two callers of
    //    kick_waveform_sync_if_gain_changed. The lamp's switch
    //    (GuiInputHandler::set_show_waveform_magnification) takes the
    //    before/after kick below (the open's seat, before any plate, kicks
    //    nothing: GuiInputHandler::seat_waveform_magnification); the spring's frame step
    //    (GuiInputHandler::step_magnify_spring, the pre-paint hook's) kicks
    //    on every frame whose step moved the field, a sustained mover at
    //    one rebuild a frame like the canvas scroll's step, and kicks nothing while
    //    the displayed basis is frozen (displayed_basis_frozen), catching up
    //    on the first frame after it. The S/T flip leaves the gain field as it stands (the
    //    lamp governs both audio views); its plate re-renders through the
    //    fingerprint's target bit and warp-map hash and its own unconditional
    //    kick_waveform_sync. The markers and the zoom are no inputs: no marker store moves the curve or its fingerprint, so
    //    a marker gesture owes the plate nothing on the gain's account.
    //    A gain change dirties the plate fingerprint
    //    BY FIELD — the tick's async backstop would repaint it a frame
    //    late with no kick of its own, and the lamp takes the kick so the
    //    new gain lands in the frame its press does. A gain-only change is a
    //    plate CONTENT change with no geometry behind it, so the reclamp below
    //    is a pure no-op for it. It touches no audio: the gain is the
    //    picture's.
    //  - TARGET-WARP-MAP mutations: a build_warp_frame_map INPUT changed, so the
    //    target-view plate itself re-warps. The members: THE TEMPO WRITES,
    //    through their one shared tail
    //    (warp_tempo_write_tail, warpmarkers_ops.cpp, whose kick is target
    //    view's alone; in source view the tail's re-land can still page, the
    //    generic class above) — the bare Up/Down tempo
    //    step (adjust_tempo_cents, singleton AND group), the bare Left/Right
    //    nudge of target view (nudge_governor_tempo, the same step on the
    //    focus's governor; architect 2026-12-24) and the VALUE
    //    DRAG's commit (value_drag.cpp, once at the release; in target view
    //    its motions have kicked already, next, and this kick re-validates) —
    //    THE TWO DRAGS' WRITES UNDER THE PEN: THE TEMPO DRAG'S
    //    (TempoDragOps::apply_motion, tempo_drag.cpp; architect 2026-12-24),
    //    each motion that moves its governor's nearest cent, and THE VALUE
    //    DRAG'S TEMPO ARM'S IN TARGET VIEW (ValueDragOps::apply_tempo_motion,
    //    value_drag.cpp; architect 2026-12-25), each motion whose write
    //    changes the pressed marker's tempo, each kicking in its own event
    //    with no tail (between two writes the picture is the map's blend
    //    held by the pen, whose frames owe the plate through
    //    owe_camera_frame and no reclamp; AXIS 2 below says what their
    //    cadence costs; the value drag's other arms write no map the plate
    //    is drawn through and kick nothing, under the displayed-basis
    //    freeze),
    //    undo/redo
    //    (Undo::restore_history_entry), and THE LOAD-IN-PLACE
    //    FAMILY, which reaches this through its ONE shared body
    //    (apply_recipe_in_place, input_key_dispatch.cpp — called by
    //    load_render_entry_in_place for the render player's load of a batch
    //    cell,
    //    load_history_commit_in_place for the `h` view's commit load, and
    //    load_history_local_entry_in_place for that view's LOCAL walk, which
    //    puts a state of the session's own undo/redo timeline back), and
    //    THE WARP STORE'S OTHER EDITS IN TARGET VIEW: Ctrl+D
    //    (GuiWarpMarkersOps::toggle_disabled), Ctrl+N (toggle_inherits), Delete
    //    (delete_selected_marker), the flag editor's payload commit
    //    (GuiFlagEditor::commit_top_flag_edit) and THE DROP (drop_marker,
    //    architect 2026-12-24), with the kick/re-land/trigger tail
    //    contracted once at the head of warpmarkers_ops.cpp.
    //    Each kicks so
    //    the plate takes the live map at the command boundary — or, where its
    //    terms hold, the map's blend toward it (canvas_scroll.h's THE MAP'S
    //    BLEND), which a contact on the canvas lands before the press aims
    //    anything — leaving no divergence window for the displayed-basis
    //    gestures (the phase drags) to ride out. THE WARP COLUMN'S TWO
    //    PLACEMENT GESTURES never call this — the marker drag and the
    //    position nudge — because horizontal placement of a warp marker is
    //    the source view's alone (architect 2026-12-24, the rule at
    //    horizontal_gesture_warps, app_state.h), where the source waveform
    //    has no map-dependent plate.
    //
    // AXIS 2 — the CADENCE. EVERY MAP-EDIT SITE ABOVE BUT TWO IS A DISCRETE
    // ONE-SHOT per command. THE TWO MAP EDITS THAT RUN PER POINTER EVENT ARE
    // THE TEMPO DRAG (2026-12-24) AND THE VALUE DRAG'S TEMPO ARM IN TARGET
    // VIEW (2026-12-25), and they pay what the other sustained
    // movers pay: one full rebuild per displayed frame, however many of
    // their motions the frame's drain held, the rebuild being owed, below.
    // (The other live-per-event kick is apply_strip_drag_zoom — a
    // generic viewport rebuild, not a map edit, a sustained pointer gesture
    // paying the same.)
    //
    // The ASYNC worker path (the request_waveform_sync_ fallback above,
    // kick_waveform_render) is not a map-edit route: it serves the UNDRIVEN
    // changes — a window RESIZE and the launch load — and repaints the
    // plate on preview completion. NONE of those is an explicit kick: they are
    // discovered by maybe_enqueue_waveform_render's dirty-detect on the next
    // tick (main.cpp), so kick_waveform_render has NO caller
    // but the callback-unwired fallbacks at the tails of kick_waveform_sync
    // and owe_camera_frame below. A MOVER THE USER SEES RENDERS SYNCHRONOUSLY, like zoom — the pan
    // and the launch's centering: an async move leaves every surface
    // painting the OLD viewport while the scanner's column sits outside it,
    // so the playhead line vanishes for a frame or two at each crossing (the
    // reasoning at center_off_screen_launch).
    //
    // THE REBUILD IS OWED, NEVER RUN HERE (architect 2026-10-13):
    // the callback marks the synchronous rebuild owed
    // (GuiPaintHandler::owe_waveform_rebuild, which also declares the
    // rebuild's rect so the frame that pays it is scheduled) and the
    // pre-paint hook runs it ONCE, at its tail (main.cpp) — after the
    // advance, whose camera steps may kick, and before
    // the owed lane check. Every mover takes the synchronous full rebuild
    // (2026-07-26), once per frame: EVERY FRAME takes one, from
    // the latest state, so no frame paints overlays against a stale plate;
    // the only renders skipped are of states no display ever showed (a
    // drain holds 1.76 touch events per frame on the tablet's pinch,
    // measured 2026-10-13). It is synchronous per frame
    // on the main thread, NEVER A WORKER: the asynchronous pan fast path
    // stays closed (closed_questions.md). The reclamp below still runs at
    // once, every caller expecting clamped geometry on return.
    // THE FLUSH (GuiPaintHandler::flush_owed_waveform_rebuild) is for an
    // event-time READER of what the rebuild publishes — the plate and its
    // fingerprint (plate_viewport_basis), the flag cache, the staged stash,
    // the `h` lane's list (AppState::HistoryMode::flags). The staged stash is
    // promoted only by on_redraw, so a press resolving against the displayed
    // geometry (displayed_or_live_target_map, item_viewport_basis, the
    // promoted hit rects) reads the same thing either way and needs none.
    // THREE SITES FLUSH (every caller class above and
    // every event-time reader of the rebuild's output examined; no caller
    // reads that output after its own kick in the same event — the drop, the
    // camera moves and the edit tails all read live or displayed state — and
    // the readers below read it in a LATER event of the same drain):
    //   * GuiInputHandler::run_waveform_lane_playhead_step, ahead of its
    //     plate-basis read: a second step in the same drain must
    //     read the column the previous step's camera write placed, which the
    //     inline rebuild had published;
    //   * GuiInputHandler::republish_history_lane_now, after its kick: the
    //     history edge's drop and refill of the lane's list stay one swap in
    //     the press, for the keyboard and click readers of that list;
    //   * GuiInputHandler::on_key's bare 1 / 2 / 3 / 4 selector arm, inside the
    //     `h` view alone, after both switches: Tab's cycle, Center and Revert
    //     in a later event of the drain read the lane's list, which must be
    //     the entering column's (the reason at drop_lane_stash_across_history_edge's
    //     view-switch paragraph).
    std::function<void()> request_waveform_sync_;
    void kick_waveform_sync() {
        // Render FINAL clamped geometry: reclamp through the one zoom/viewport
        // chokepoint BEFORE the synchronous rebuild is owed. A target-view map edit
        // (tempo step, a restore of the scale) can change the
        // target total, hence the per-file effective zoom ceiling and the
        // viewport walls; the edit tails call this at the OLD zoom/viewport, so
        // without the reclamp the sync render paints stale geometry and the next
        // tick's live-total backstop (main.cpp) has to re-clamp and render a
        // SECOND time — a structural double synchronous render per press at full
        // zoom-out. clamp_viewport_start clamps the level first (clamp_zoom_level)
        // then snaps/clamps the viewport, and is IDEMPOTENT: for every caller that
        // already clamped before kicking (the zoom paths, move_playhead_to,
        // center-on-playhead, apply_zoom_to_start, apply_strip_drag_zoom, undo, the
        // load-in-place,
        // active_views, the settings editor, the tick backstop) it is a pure no-op.
        // A RE-VALIDATION, SO IT KEEPS THE LATTICE (ViewportLattice::Keep,
        // architect 2026-10-31): it writes no start of its own, so a gesture's
        // rest on its own lattice — every pinch frame reaches this call —
        // stands as the gesture left it (the rule at
        // AppState::viewport_lattice_origin).
        // The tick backstop (main.cpp) remains cheap belt-and-braces insurance
        // for any future total-changing path that skips this reclamp — with
        // every edit tail synchronous, no NAMED asynchronous case drives
        // it: the value drag's tempo arm in target view kicks through this
        // call at each write, as the tempo drag does, and the value drag's
        // other arms, which stand under the displayed-basis freeze and are
        // gated out of that backstop (value_drag_freezes, app_state.h),
        // move no live total.
        // UNDER THE TEMPO DRAG, AND UNDER THE VALUE DRAG'S TEMPO ARM IN
        // TARGET VIEW, THIS RECLAMP IS THE ONE ROAD BY WHICH THE
        // CAMERA MOVES UNDER A PEN THAT IS DOWN: a squeeze that brings the
        // song's end inside the window walls the viewport at the shorter
        // song (tempo_drag.h's THE SONG'S END says what the picture does,
        // and why the drag's count cannot feed back).
        clamp_viewport_start(app, audio, ViewportLattice::Keep);
        // Repair the resting playhead and any live region against the (possibly
        // shrunk) live domain, AFTER the zoom/viewport reclamp so it reads the
        // final geometry and its damage is covered by the rebuild's full-width
        // damage below. Idempotent — a no-op when nothing left
        // the domain — so the callers that already clamp their own playhead pay
        // only two compares. The tick backstop mirrors this call.
        clamp_display_state_to_live_domain();
        if (request_waveform_sync_) request_waveform_sync_();
        else                        kick_waveform_render();
    }

    // THE CAMERA'S FLIGHT'S FRAME (canvas_scroll.h's THE CAMERA IN FLIGHT):
    // the viewport's lanes damaged and the synchronous rebuild owed, WITH NO
    // RECLAMP — the cameras the flight writes are ones a chokepoint already
    // settled (the landing, the camera shown) or its own frame just passed —
    // so no re-validation runs between the flight's memory and its fields.
    // Its callers are the flight's bodies (canvas_scroll.cpp): the landing
    // seated for an act, a flight begun or going on, each frame, the rest;
    // AND THE MAP'S BLEND'S (canvas_scroll.h's THE MAP'S BLEND), whose start,
    // moving frames and landing change the plate's map and write no camera
    // of their own (a camera that rides the blend is the flight's frame's),
    // so they owe the same frame and no reclamp.
    // The generic viewport jumps' class of the caller inventory above.
    void owe_camera_frame() {
        invalidate_waveform_area();
        if (request_waveform_sync_) request_waveform_sync_();
        else                        kick_waveform_render();
    }

    // THE GAIN CATEGORY'S ONE OWNER (the category is inventoried in the caller
    // inventory above): a gain input's writer kicks the synchronous rebuild
    // ONLY WHEN THE PLATE'S GAIN FIELD (waveform_gain_fingerprint, which owns
    // the gate that can answer flat) ACTUALLY CHANGED across it. The caller
    // captures `waveform_gain_hash()` BEFORE its write and hands it to
    // `kick_waveform_sync_if_gain_changed` AFTER — the magnification
    // spring's frame step hands the word last kicked
    // (AppState::magnify_kicked_word), so a frame the freeze held is paid on
    // the next — and the comparison of a kick lives here and nowhere else
    // (the spring's tick compares the same two words only to invite the
    // frame whose step kicks, GuiInputHandler::tick_magnify_spring). A write
    // the picture cannot see must not drain the worker and re-render the
    // whole plate.
    uint64_t waveform_gain_hash() const;
    void     kick_waveform_sync_if_gain_changed(uint64_t prior_hash);

    // THE MARKER DRAG RELEASE'S SEAM (2026-09-14; the rule
    // is at MarkerDragOps::commit_drag's tail), and every same-event
    // rebuild of the playhead line's ONE-STATE RULE — the selection's
    // publish among them (2026-11-05; the inventory is at
    // GuiPaintHandler::paint_playheads, paint_handler.cpp).
    // refresh_flag_cache: the FLAG CACHE ALONE, synchronously — the same
    // fingerprint-guarded GuiPaintHandler::maybe_rebuild_flag_cache the
    // synchronous plate rebuild's tail and the tick run, with no plate render.
    // Wired in main.cpp; a no-op unwired (the tick then catches the flags).
    std::function<void()> refresh_flag_cache_;
    void refresh_flag_cache() {
        if (refresh_flag_cache_) refresh_flag_cache_();
    }
    // THE PLAYHEAD'S COLUMN ON THE PLATE BASIS (architect 2026-11-16):
    // playhead_pixel_x of the cursor as it stands, on
    // GuiPaintHandler::plate_viewport_basis — the column the cursor's line
    // and its bar in the lane are PAINTED on, which this struct cannot compute
    // (it sees no paint handler; the playheads' damage rule,
    // playhead_pixel_x, app_state.h). Wired in main.cpp beside the hook
    // above; TWO READERS, the two narrow playhead writes below —
    // tow_playhead_to and drag_playhead_to (through reseat_playhead) — each
    // of which widens to the whole area unwired.
    std::function<int()> plate_playhead_column_;
    // THE SCANNER'S EXACT PLACE ON THE PLATE BASIS (architect 2026-11-16):
    // scanner_exact_x of the scanner as it stands, on
    // GuiPaintHandler::plate_viewport_basis — the place its line is PAINTED
    // at (paint_scanner), which this struct cannot compute for the same
    // reason (it sees no paint handler; the playheads' damage rule,
    // playhead_pixel_x, app_state.h). The playhead column hook's twin, wired
    // in main.cpp beside it. Meaningful only while
    // app.playhead_scanner_active (scanner_exact_x's contract). ONE READER,
    // invalidate_standing_scanner below, which widens to the whole area
    // unwired.
    std::function<double()> plate_scanner_x_;
    // Viewport mutators.
    // THE MOVEMENT OWNER — the cursor's live chokepoint, and one of the
    // owners that END THE A/B AUDITION (the full inventory is at
    // GuiAuditionSequence, app_state.h). A command
    // that reaches this function is moving the playhead's position in the
    // music; the rule and its exemptions are stated once at the definition
    // (viewport.cpp). UNCONDITIONAL — a write onto the frame the cursor already
    // holds still ends the act.
    void move_playhead_to(int64_t new_sample);
    // THE MOVEMENT OWNER AT A DRAG'S CADENCE (architect 2026-11-16):
    // move_playhead_to's act whole — the audition's end, the hold
    // put out, the reseat — with the playhead's own narrow damage where the
    // move scrolled nothing. ONE CALLER, the bar's drag
    // (GuiInputHandler::place_playhead_at_click_column); the contract is at
    // the definition (viewport.cpp).
    void drag_playhead_to(int64_t new_sample);
    // THE MOVEMENT OWNER'S ACT FOR A PLACE THE PEN TOUCHED (derived from
    // ONE METHOD OF PAGING, architect 2026-12-25): move_playhead_to's act
    // whole, its landing never "found off screen" — a tap in the window's last half
    // column is brought into the last column, wherever the playhead stood
    // before it. TWO CALLERS, the taps' placements
    // (GuiInputHandler::place_playhead_at_click_column and
    // create_marker_at_empty_lane); the contract is at the definition
    // (viewport.cpp).
    void place_playhead_to(int64_t new_sample);
    // A marker drop's seat of the playhead: move_playhead_to's act with no
    // keep-visible scroll (architect 2026-12-08), then the landing owner's
    // walk over the seated playhead (the drop lands as Tab does, architect
    // 2026-10-29), keeping a standing hold where the walk did not arm (the
    // posture's third exemption; the rule and body are at the definition,
    // viewport.cpp).
    void seat_playhead_on_drop(int64_t new_sample);
    // A skip's seat of the playhead (Go to Start and Go to End, tap and
    // hold, live and in the `h` view; architect 2026-12-18): the movement's
    // act with no keep-visible scroll — the audition's end, the hold put out
    // where the cursor moves, as the walk's land puts it out — then the
    // landing owner's walk over the seated playhead, the skips landing as
    // Tab does (the rule and body at the definition, viewport.cpp).
    void seat_playhead_on_skip(int64_t new_sample);
    // A marker drag's end's seat of the playhead (MarkerDragOps::commit_drag,
    // the release and a force-end alike; architect 2026-12-29): the
    // movement's act with no keep-visible scroll — the audition's end and the
    // hold put out, at every call — and NO landing owner after it: a marker
    // drag's release moves no camera (the rule and body at the definition,
    // viewport.cpp).
    void seat_playhead_on_drag_end(int64_t new_sample);
    // The three seats' core: the cursor on the live-domain clamp and the
    // whole waveform area's damage, no viewport write and no audition or
    // hold term (the definition, viewport.cpp). Not an entry of its own.
    void seat_playhead_unscrolled(int64_t new_sample);
    // THE RESEAT — the identical write with NO audition end, for the callers whose write
    // is not a movement (contract at the definition, viewport.cpp). Named rather
    // than spelled as a flag on the mover: "skip the rule this time" would be the
    // old hand-listed inventory in disguise. Its callers are named at the
    // definition; do not add one without an argument for why the cursor is not
    // moving in the music.
    void reseat_playhead_to(int64_t new_sample);
    // THE RESEAT ON THE FOCUS A WRITE WAS MADE ON, AND THE HOLD OUT WHERE
    // THAT MARKER'S OWN PLACE MOVED (architect 2026-12-25; the rule at
    // AppState::camera_hold, THE HOLD BELONGS TO THE HELD MARKER'S PLACE ON
    // SCREEN): reseat_playhead_to(`image`), the focus's image under the map
    // as written, and, where that moved the cursor, the hold posture put
    // out. ASKED IN BOTH AUDIO VIEWS (architect 2026-12-29): where no image
    // moves its keep-visible alone acts, a focus found off screen centered.
    // Its callers and the reason are at the definition (viewport.cpp).
    void reseat_playhead_on_written_focus(int64_t image);
    // The reseat's one body for its three entries (reseat_playhead_to,
    // place_playhead_to and drag_playhead_to): `own_columns` chooses the
    // no-scroll branch's damage, the whole waveform area or the playhead's
    // own columns on the plate basis; `placed` says the landing is a place
    // the pen touched, which the keep-visible never reads as found off
    // screen (the definition, viewport.cpp). Not an entry of its own.
    // THE OWNER OF THE KEEP-VISIBLE'S PAGE AND ITS TEST (architect
    // 2026-12-25 and 2026-12-29, ONE METHOD OF PAGING, viewport.cpp): a
    // cursor left off
    // screen is followed in the edge column where the act carried it there,
    // and centered, at every zoom, where the act found it off screen.
    void reseat_playhead(int64_t new_sample, bool own_columns, bool placed);
    // THE TRANSLATION — the reseat's cursor write with NO keep-visible scroll
    // either (architect 2026-09-22): the cursor follows its own musical
    // instant into a rebuilt domain and the camera stays where it stands,
    // however far off screen the cursor lands. Named rather than a flag on the
    // reseat, the movement owners' convention. ITS CALLERS, each one whose
    // camera answers to a range of markers and never to the playhead: the
    // undo/redo restore's map-change re-land (undo.cpp), a group edit's
    // re-land of its focus (translate_playhead_on_written_focus, next) and
    // a group delete's of the playhead's instant
    // (GuiWarpMarkersOps::delete_selected_body), with the whole waveform
    // area's damage; the contract is at the definition (viewport.cpp).
    void translate_playhead_to(int64_t new_sample);
    // THE TRANSLATION ONTO THE FOCUS A GROUP'S WRITE WAS MADE ON (architect
    // 2026-12-30, A GROUP IS ONE SUBJECT): reseat_playhead_on_written_focus's
    // cursor write and its hold test (the bit out where the write moved the
    // focus's own image), with NO KEEP-VISIBLE: the camera of an edit over
    // a group answers to the range of the markers written, the restore's
    // answer (reland_written_group, input_handler.h, its one caller), and a
    // scroll toward the focus alone ahead of it would decide that camera
    // first.
    void translate_playhead_on_written_focus(int64_t image);
    // THE TOW — the translation's write for A FLAG DRAG'S PLAYHEAD (no scroll
    // under a held hand, architect 2026-09-24),
    // WITH THE PLAYHEAD'S OWN NARROW DAMAGE (architect 2026-11-16): the
    // cursor's old and new columns on the plate basis, nothing else. A
    // second entry rather than a flag on the
    // translation, the movement owners' convention again; FOUR CALLERS, THE
    // ONE ENUMERATION, each a drag of a flag towing the playhead as it
    // writes: MarkerDragOps::apply_drag_motion (marker_drag.cpp), a trim
    // flag's drag (GuiInputHandler::apply_trim_flag_drag, input_trim.cpp),
    // the tempo drag (TempoDragOps::apply_motion, tempo_drag.cpp) and the
    // value drag's tempo arm in target view
    // (ValueDragOps::apply_tempo_motion, value_drag.cpp). The contract is at
    // the definition (viewport.cpp).
    void tow_playhead_to(int64_t new_sample);
    // The waveform lane's Left / Right step, in the step's own unit
    // (playhead_arrow_step_landing, app_state.h): one millisecond, or on
    // the phase-reset column one hop.
    void move_playhead_by_arrow_step(HorizontalArrowStep step);
    void apply_zoom_change(double new_zoom_level);
    // Strip-drag apply: set the level and place the song anchor (anchor_sample,
    // frames) at anchor_x (its drifted column, window px in fractional pixels) —
    // rather than centering on the playhead the way apply_zoom_change does.
    // TWO callers: the touch-nav body
    // apply_touch_nav_update (which folds its pan into the placement itself —
    // the anchor is the song frame the pan seated, placed at the current
    // fractional finger centroid) and the canvas scroll's step
    // (step_canvas_scroll: the pan's fling and the barrel zoom's, never
    // final). Both pre-clamp the level; this
    // places the anchor at
    // the new level and clamps. For a pure pan
    // (level unchanged) the placement reproduces the caller's post-pan viewport
    // exactly. Never touches the playhead or selection. Repaint dispatch: a
    // mid-gesture event (final=false) with the level AND viewport both unchanged
    // after the clamp is a true NO-OP and returns without repainting; a
    // moved event runs one full synchronous rebuild, whichever axis moved
    // (a pan-only frame has no incremental fast path). The terminating event (final=true) always runs the one
    // synchronous rebuild plus the predictor resync so the rest state is exact.
    // `lattice` is the chokepoint's lattice rule for the placement (architect
    // 2026-10-31; the rules at AppState::viewport_lattice_origin): the
    // touch-nav body passes Exact on a frame that changes the level (the
    // pivot's frame then sits at its column to one frame) and Keep on a pan
    // frame; the canvas scroll's step the same per frame.
    void apply_strip_drag_zoom(double new_zoom_level, double anchor_sample,
                               double anchor_x, bool final,
                               ViewportLattice lattice);
    // Zoom-to-span apply: set the level AND the viewport start EXPLICITLY (the
    // start is a framed span's left edge, NOT a playhead recenter — the sole
    // difference from apply_zoom_change), then funnel both through the clamp
    // chokepoints (the lattice rule + range clamp every zoom/viewport write
    // uses) and repaint exactly as apply_zoom_change does. IDEMPOTENT: if the resting
    // (level, start) after clamping equals the current viewport, it is a true
    // no-op — no repaint and no state left behind — so a second identical framing
    // does nothing, while any pan/zoom in between
    // makes the target differ and this re-frames; the test is
    // zoom_to_start_would_move (app_state.h), asked at the head before any
    // write (2026-10-25). Its callers: the span
    // framer frame_span_into_view (run_span_framing_command, a trim
    // preset's apply and Reset Trim, and the cannot-fit arm of the group's
    // camera, show_subject_places, input_handler.h).
    void apply_zoom_to_start(double new_zoom_level, int64_t new_start);
    void center_viewport_on_playhead();
    // THE NUDGE HOLDS ITS SUBJECT'S COLUMN while the HOLD posture stands
    // (architect 2026-09-17, 2026-09-23; chosen by AppState::camera_hold,
    // which an explicit centring arms): a step that moved something places the viewport so the playhead it just
    // landed paints at the exact place the subject held before the step,
    // held between the waveform's first and last columns, never changing the
    // zoom. No centring, no lamp, no view term. The prior place is the
    // subject's PAINTED EXACT x (architect 2026-09-24, strictly as painted;
    // the exact place, not its column: architect 2026-11-15, the no-grid
    // rule),
    // each caller deriving it on its subject's painted basis — the marker
    // nudge on the item basis its step anchored on, the playhead step on the
    // plate basis the cursor is drawn with, the undo / redo singleton
    // restore under the hold (a nudge for the camera's purposes, 2026-09-25)
    // on the item basis before the restore — reduced to one held sample
    // offset and written through clamp_viewport_start. The clamp derivation
    // and the callers are at the definition. `flies`: the camera's move is a
    // key's camera move that flies (a moving flag's hold — the marker nudge's,
    // a restore's whose focus the step moves — the flag riding the flight:
    // render.h's FlagWidthMotions, A MOVE) or stands at once (the subject the
    // playhead alone, which never slides).
    void hold_subject_column_after_nudge(double prior_x, bool flies);
    // The changed-path tail the one-shot playhead camera moves share (the two
    // above and the two below).
    void finish_discrete_viewport_move();
    // THE LAUNCH FROM AN OFF-SCREEN PLACE IS CENTERED (architect 2026-12-08;
    // LaunchCamera::CenterOffScreen): a launch position that paints off
    // screen, on either side, is placed at the window's center, at once; one
    // on screen moves nothing. Its call site at the definition.
    void center_off_screen_launch();
    // THE LANDING OWNER (architect 2026-09-24): the one camera that brings a
    // walked or restored subject — the active-domain range [lo, hi], lo == hi
    // for a single marker — on screen, READING THE ZOOM at the discrete act,
    // its answers chosen by `kind`. WALK: at the working zoom, as painted,
    // the subject is CENTERED, on screen or not; at every other zoom, finer or
    // coarser, an on-screen subject moves nothing and one found off screen is
    // CENTERED (architect 2026-12-08; 2026-12-30, the working zoom a category
    // of its own, the rule at the definition). RESTORE: a subject WHOLLY
    // ON SCREEN moves
    // nothing at every zoom; one not wholly on screen that fits is CENTERED
    // on its midpoint, at every zoom (architect 2026-12-28); a range that
    // CANNOT FIT (its margined window,
    // edge_margined_window_frames in app_state.h, wider than the live painted
    // window) returns FALSE having written nothing. The
    // WALK AT THE WORKING ZOOM ARMS THE HOLD POSTURE, so the hold stands only
    // at the working zoom (architect 2026-09-28; its centering off it arms
    // nothing, 2026-12-08); a restore's centering never arms
    // it (architect 2026-09-24), and a singleton restore reaches it with the
    // hold dark, across a tab or audio-view switch, or landing on another
    // marker than the one the playhead stood on (under a hold in the view it
    // started in, a restore of that marker holds the column instead,
    // 2026-09-25, 2026-12-25). The
    // zoom is never written. Its readers, the one
    // caller of the false verdict and the ruled-out cameras are at the
    // definition (viewport.cpp).
    [[nodiscard]] bool land_subject(int64_t lo, int64_t hi, LandingKind kind);

    // Repair the LIVE display-state fields after a map edit that changed the
    // active-domain total (a target-view tempo cent step, undo/redo, the
    // load-in-place — every
    // total-changing warp-map edit; the full grep-derived caller inventory lives
    // at kick_waveform_sync above).
    // Clamps the resting cursor playhead back into [0, live_total - 1] through
    // the shared clamp_playhead_to_live_domain chokepoint. Called from kick_waveform_sync
    // (the one chokepoint every total-changing sync tail funnels through) and
    // mirrored in main.cpp's tick backstop; idempotent and cheap, which is why a
    // held cent step pays nothing when nothing is out of domain. A structural
    // no-op in source view (the source total never changes).
    void clamp_display_state_to_live_domain();

    // Invalidation.
    //
    // THE VIEWPORT'S LANES (ON SCREEN IS AS PAINTED): the rect runs, at the
    // surface's whole width, from its first row through the waveform's
    // bottom — the surface whole — and holds every lane that DRAWS the
    // viewport, the zoom or the cursor: the lane — the ruler's strip (its
    // dots and digits, the cursor's head) and the flags' strip (the cues and
    // their labels) — and the canvas (the plate, the trim's scrim, the
    // playheads, the overlays).
    void invalidate_waveform_area();
    // THE PAINT-CLOCK KEEPERS' DAMAGE: ONE CELL OF THE WAVEFORM AREA, its
    // first, which changes no pixel and invites a frame (a frame is
    // presented only where damage lies on the surface, GuiPlatform::present).
    // ITS CALLERS are main.cpp's tick: the playing heartbeat's OFFSCREEN
    // FALLBACK (the scanner's line yielding no damage), the A/B audition's
    // REST (every tick while a rest stands, so the display's idle timer
    // never fires inside the act) and the display keep-alive's two timed
    // roads, the brief window after a fast Stop and the pen or a contact at
    // the canvas (the tick's head, one damage per
    // GuiPlatform::display_keep_alive_ms()). (The timestamp is the chrome's,
    // the TIMESTAMP section, ui_snapshot.cpp: it owes the canvas no damage.)
    void invalidate_keep_alive_cell();
    // Narrow PLAYHEAD damage: the union (or the pair) of the two given
    // COLUMNS' rects (playhead_invalidate_rect; playhead_pixel_x's
    // columns, each holding the line and the head painted at the exact
    // place within half a px of it). The columns must be resolved on the PLATE basis — the
    // playheads' pixels are plate-registered, and damage follows the basis of
    // the pixels it erases (the rule, and the table of which sites take a
    // narrow shape versus a full-area widening, live at playhead_pixel_x in
    // app_state.h). TWO CALLERS, the two
    // per-motion cursor writes, each reaching the plate's column through
    // plate_playhead_column_: the flag drags' tow (tow_playhead_to above)
    // and the bar's drag (drag_playhead_to, in reseat_playhead's
    // no-scroll branch); the
    // scanner's sites — the per-frame advance, the launch and the stop —
    // take the scanner's own rect below, and every other playhead write is
    // discrete and widens.
    void invalidate_playhead_columns(int old_px, int new_px);
    // THE SCANNER'S NARROW DAMAGE (architect 2026-11-16): the
    // scanner's own rect (scanner_invalidate_rect, main.cpp: the hull of its
    // line's span over the canvas's rows, nothing above the canvas) at its
    // old and its new EXACT PLACE, the two united into one rect where they
    // touch (overlap or abut: one region, one redraw) and declared apart
    // otherwise; a place whose line has no part inside the waveform area
    // declares nothing. The places must be resolved on the PLATE basis
    // (scanner_exact_x through GuiPaintHandler::plate_viewport_basis) — the
    // scanner's pixels are plate-registered, and damage follows the basis of
    // the pixels it erases (the rule and the per-site table at
    // playhead_pixel_x, app_state.h). THE CALLERS ARE EXACTLY THE TWO
    // PER-FRAME SCANNER SITES, THE STANDING SCANNER'S DAMAGE AND THE HOVER
    // LINE'S DAMAGE BELOW: main.cpp's
    // tick heartbeat (the one place twice) and its pre-paint scanner advance
    // (old, then new), both narrow BY NECESSITY at the frame's cadence and
    // both inside a scope that reaches paint_handler;
    // invalidate_standing_scanner (the one place twice), the launch's, the
    // stop's and the console's seek's, reaching the plate basis through
    // plate_scanner_x_; and invalidate_hover_line (its old and new places as
    // painted and derived, or one of them alone). IT SERVES THE
    // SCANNER'S OWN EDGES — the per-frame advance, the launch's seed,
    // the stop's teardown, the seek's jump (its old place, then its new):
    // a move of the scanner's place by a move of the viewport or of the
    // plate's basis carries that mover's own full-area damage — AND THE ONE
    // OTHER CANVAS LINE THAT MOVES BY ITSELF, the waveform's hover line
    // (invalidate_hover_line below, its one road here; its bar in the lane,
    // a separate box with a separate compare, takes its own road,
    // invalidate_hover_handle). A playhead write is no caller of this: the
    // cursor has a bar in the lane, and its narrow shape is
    // invalidate_playhead_columns above.
    void invalidate_scanner_line(double old_x, double new_x);
    // THE WAVEFORM'S HOVER LINE'S DAMAGE (architect 2026-11-21;
    // AppState::HoverLine, the state): the line's cells as last painted and
    // its cells at its new place, each the scanner's rect at that place
    // (scanner_invalidate_rect, main.cpp, the one rect owner: the hull of a
    // 4-U line's span over the canvas's rows, NOTHING ABOVE THE CANVAS)
    // through invalidate_scanner_line — united where they touch; a side
    // that is none declares nothing (the line not painted, or gone). The
    // rows are the area's whole.
    // ONE CALLER, GuiInputHandler::set_hover_line, which calls it only where
    // the line's place changed. The line's cells alone: its bar in the lane
    // is invalidate_hover_handle's (below).
    void invalidate_hover_line(std::optional<double> old_x,
                               std::optional<double> new_x);
    // THE HOVER'S BAR'S DAMAGE (architect 2026-11-21, the bar 2026-12-03;
    // AppState::HoverLine's bar pair, the state; render.h's
    // render_hover_line, the rule): the bar's box as last painted in the
    // lane and its box at its new place, each the bar's box
    // (GuiPaintHandler::lane_handle_box: the bar's painted reach round the
    // place's column, cut to the waveform's columns, over its lane rows —
    // 10 x 92 device px at density 2.0) — united where they touch, an empty
    // side declaring nothing. THE LANE'S ROWS ALONE, nothing of the canvas:
    // the ruler's painter and the flag blit redraw under that clip alone
    // (paint_ruler_row, paint_flag_annotations). A SIBLING of
    // invalidate_hover_line, not an extension of it: the line's rect is the
    // scanner's (scanner_invalidate_rect, the canvas's rows, its callers an
    // enumerated list) and its compare the canvas list's, while the bar's
    // box is the ruler painter's, on the plate's published width, and its
    // compare its own pair's. ONE CALLER, GuiInputHandler::set_hover_line,
    // where the bar's place changed.
    void invalidate_hover_handle(const GuiRect& old_box,
                                   const GuiRect& new_box);
    // THE STANDING SCANNER'S DAMAGE (architect 2026-11-16: "number
    // 3, narrowing agree"): the scanner's own rect at its place as it stands
    // — invalidate_scanner_line(x, x), x from plate_scanner_x_, the place the
    // last paint drew it at (the seed's place right after a launch's seed) —
    // and, with the hook unwired, the whole waveform area (the tow's and the
    // bar's drag's fallback shape). PRECONDITION: the scanner is
    // active; the caller checks (scanner_exact_x's contract). THREE
    // CALLERS, GuiPlaybackLifecycle's three
    // discrete scanner edges: the stop body's teardown (the place before the
    // bit clears), the launch body's success tail (a scanner still standing
    // before the seed, then the seeded place after the camera) and THE
    // CONSOLE'S SEEK, seek_live_session_by (architect 2026-11-20: the place
    // the last paint drew before the publish, then the seeded target).
    void invalidate_standing_scanner();
    // (There is no stem-column invalidator in this struct: the selection
    // stem (2026-11-05) rides the flag cache's selection fingerprint, whose
    // rebuild damages each stem it moved at the stem's own exact place, on
    // the basis it was laid out on (maybe_rebuild_flag_cache's tail) — run
    // in the selecting event itself by every Selection mutator's publish,
    // Selection::publish_selection_change.)
    void invalidate_top_strip();
    void invalidate_all();
    // (THE WHOLE SURFACE IS THE CANVAS COLUMN, render.h's THE SURFACE IS THE
    // CANVAS COLUMN, so invalidate_all covers everything the native side
    // paints; the Material chrome around the surface is the system's to
    // draw and owes this damage nothing.)

    // Damage ONE arbitrary rect, for a change that is not the viewport's
    // lanes whole: the waveform's area alone (a TRIM sweep's write, its scrim
    // and its highlight, apply_region_drag_motion) and the sweep highlight's
    // standing span at the lift (sweep_highlight_rect), among others. A
    // zero/negative rect is a no-op.
    void invalidate_rect(const GuiRect& r);
    // NO MARKER HOVER STATE IS THE VIEWPORT'S: a marker's value is written on
    // its flag, and nothing else shows it.
};
