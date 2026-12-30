#include "viewport.h"

#include "audio.h"
#include "playback.h"
#include "render.h"
#include "text_editor.h"
#include "warp_coincidence.h"   // millisecond_frames (the arrow step's unit)
#include "warp_frame_map_view.h"
#include "platform.h"

#include <algorithm>
#include <cassert>
#include <cmath>

// THE NAVIGATION RANGE (contract at the declaration): Home/End's jump bounds and
// the load-time playhead; no GUI playback consumer, and ONE playback
// consumer — the car's loop window, which is this range by ruling (the
// declaration).
//
// ITS BODY IS A FREE FUNCTION and the member DELEGATES, so there is exactly
// ONE arithmetic: playhead_skip_landing_frame (below, declared in
// app_state.h) must answer the same bounds the two Home/End arms jump to,
// and it is a free function itself for the same reason.
namespace {
std::pair<int64_t, int64_t> navigation_trim_range(const AppState& app,
                                                  const GuiAudio& audio) {
    if (audio.total_frames() <= 0) return {0, 0};
    // SOURCE VIEW: THE WHOLE PIECE, {0, total} (the trim is target view's,
    // whole: trim_stands_in_view, app_state.h, architect 2026-12-03) — so Go
    // to Start and Go to End land on the piece's ends there, the load-time
    // playhead rests on frame 0, and the car loops the whole piece and walls
    // its seek at the piece's ends. The store keeps its pair for target view.
    if (!trim_stands_in_view(app))
        return {0, audio.total_frames()};
    {
        // Target view: trim is authored source-domain (both bounds store
        // whole int64 source frames, every writer crossing into that domain at
        // its own site — the inventory is at the head of input_trim.cpp) but
        // Home/End needs to land
        // the playhead in the active target-frame domain. Build
        // the live warp_frame_map and forward-translate the source-domain
        // trim boundaries.
        //
        // THE FULL-WINDOW NORMALIZATION (architect 2026-07-30), the target-view
        // half of the rule compute_trim_samples records in full: a full source
        // pair [0, total-1] is the unset state, so it returns the whole live
        // domain {0, live_total} — mapping total-1 through the map instead would
        // land an EXCLUSIVE end one target frame short and cost the last frame
        // of the deformed timeline. The recognition is the shared owner
        // trim_window_is_full (settings_file.h), asked on the SOURCE pair
        // against the SOURCE total, exactly as the render orchestrators ask it.
        const int64_t live_total =
            live_total_frames(app, audio);
        if (trim_window_is_full(app.trim.begin_frame, app.trim.end_frame,
                                audio.total_frames())) {
            return {0, live_total};
        }
        int64_t begin_tgt =
            source_frame_to_active_domain(app, audio, app.trim.begin_frame);
        int64_t end_tgt =
            source_frame_to_active_domain(app, audio, app.trim.end_frame);
        // Per-side clamp to the deformed timeline only — no ordering clamp:
        // inverted bounds pass through as authored, mirroring
        // compute_trim_samples' contract (crossed cannot rest, but
        // mid-gesture crossing is free and this runs per frame, so
        // consumers must not assume begin <= end).
        if (begin_tgt < 0) begin_tgt = 0;
        if (begin_tgt > live_total) begin_tgt = live_total;
        if (end_tgt < 0) end_tgt = 0;
        if (end_tgt > live_total) end_tgt = live_total;
        return {begin_tgt, end_tgt};
    }
}
}  // namespace

std::pair<int64_t, int64_t> Viewport::trim_range() const {
    return navigation_trim_range(app, audio);
}

int64_t Viewport::trim_begin_sample() const { return trim_range().first; }
int64_t Viewport::trim_end_sample()   const { return trim_range().second; }

// WHERE A Home / End JUMP WOULD LAND THE CURSOR — the contract, the two arms,
// the clamp's purpose and the four readers are all at the declaration
// (app_state.h): the live Home / End, their shift forms (the chrome's
// START and END keys' taps and holds) and the mode's absolute
// jumps spell one bound once instead of once per route, and
// playhead_end_jump_actionable just below, the jump acts' "would this form
// change anything" owner, is how the acts' own no-op refusals read this
// landing.
int64_t playhead_skip_landing_frame(const AppState& app, const GuiAudio& audio,
                                    bool forward, bool whole_piece) {
    if (whole_piece || app.history_mode.active) {
        // THE WHOLE-PIECE ARM, ONE ARM WITH TWO ENTRANTS. The `h` history view
        // takes it for every jump (architect 2026-08-05: the view reviews the
        // WHOLE piece, so an End stopping at a trim bound would hide the flags
        // past it), and the SHIFT forms take it anywhere (architect 2026-09-26:
        // frame 0 and the last frame whatever the trim window is). The ends
        // are the ACTIVE DOMAIN's own: live_total_frames is what the
        // displayed timeline runs to in either audio view. With a full trim
        // window, and in source view (the navigation range the whole piece
        // there, trim_stands_in_view), the two arms coincide.
        return clamp_playhead_to_live_domain(
            forward ? live_total_frames(app, audio) - 1 : 0, app, audio);
    }
    // THE TRIM ARM IS THE TRIM FLAG'S LANDING, one frame by construction
    // (trim_flag_landing_frame, just below).
    return trim_flag_landing_frame(
        app, audio, forward ? GuiTrimFlag::End : GuiTrimFlag::Begin);
}

// A TRIM FLAG'S LANDING — the contract at the declaration (app_state.h):
// the navigation range's begin, or its end less one, clamped to the live
// domain, asking no mode, so the flag's place, its stem and its tap's
// landing are one frame in the history view as on the main page (the
// scrim's inner edge Begin's x, and right of End's by the trim's last
// frame: render.h's THE TRIM'S TWO FLAGS, THE PLACE); the bare skip's trim
// arm above is this.
int64_t trim_flag_landing_frame(const AppState& app, const GuiAudio& audio,
                                GuiTrimFlag flag) {
    const std::pair<int64_t, int64_t> range =
        navigation_trim_range(app, audio);
    return clamp_playhead_to_live_domain(
        flag == GuiTrimFlag::End ? range.second - 1 : range.first, app,
        audio);
}

// THE TRIM FLAG THIS FORM LEAVES SELECTED — the rule, the direction's pick
// and the readers are at the declaration (app_state.h): the direction's
// flag, where the flags stand and this form's landing is that flag's.
GuiTrimFlag playhead_skip_trim_flag(const AppState& app, const GuiAudio& audio,
                                    bool forward, bool whole_piece) {
    if (!trim_flags_stand(app, audio)) return GuiTrimFlag::None;
    const GuiTrimFlag flag = forward ? GuiTrimFlag::End : GuiTrimFlag::Begin;
    return playhead_skip_landing_frame(app, audio, forward, whole_piece) ==
                   trim_flag_landing_frame(app, audio, flag)
               ? flag
               : GuiTrimFlag::None;
}

// WOULD THIS FORM OF THE JUMP CHANGE ANYTHING — the contract and the reader
// inventory are at the declaration (app_state.h). Each term is an act write
// read from that write's own owner: the stop's (transport_session_live), the
// trim flag's selection the act leaves (playhead_skip_trim_flag), the
// selection clear's (the live arms' marker selection-or-focus pair, or the
// mode arm's diff-flag pair through history_mode_revert_subject_standing —
// the same two fields clear_history_mode_focus tests), and the landing
// compare against the resting cursor.
bool playhead_end_jump_actionable(const AppState& app, const GuiAudio& audio,
                                  bool forward, bool whole_piece) {
    if (transport_session_live(app)) return true;
    if (app.trim_flag_selected !=
        playhead_skip_trim_flag(app, audio, forward, whole_piece))
        return true;
    const bool clear_would_act =
        app.history_mode.active
            ? history_mode_revert_subject_standing(app.history_mode)
            : (marker_selection_standing(app) || marker_focus_standing(app));
    if (clear_would_act) return true;
    return playhead_skip_landing_frame(app, audio, forward, whole_piece) !=
           app.playhead_cursor_sample;
}

// Viewport changes repaint the waveform area and the top strip together:
// flag positions depend on the viewport, so any pan/zoom has to refresh
// flags as well as waveform. The scanner keeps its own narrow rect — its
// per-frame advance, its launch and its stop (invalidate_scanner_line and
// invalidate_standing_scanner below). The rect and the lanes it holds are at
// the declaration (viewport.h). THE AREA WHOLE.
void Viewport::invalidate_waveform_area() {
    const GuiRect a = waveform_area(app);
    damage_window_top_rows(app, gui, a.y + a.h);
}

// THE SURFACE-TOP RECT (the rule at the declaration, viewport.h).
void damage_window_top_rows(AppState& app, GuiPlatform& gui, int y1) {
    gui.invalidate_region(0, 0, app.width, y1);
}

// THE KEEPERS' ONE CELL (the declaration).
void Viewport::invalidate_keep_alive_cell() {
    const GuiRect a = waveform_area(app);
    gui.invalidate_region(a.x, a.y, 1, 1);
}

void Viewport::invalidate_playhead_columns(int old_px, int new_px) {
    const GuiRect area = waveform_area(app);
    const GuiRect r_old = playhead_invalidate_rect(area, old_px);
    const GuiRect r_new = playhead_invalidate_rect(area, new_px);
    // Union when close (common case: 1px nudges overlap) — one expose.
    if (rects_intersect(r_old, r_new) ||
        std::abs(new_px - old_px) < 4) {
        const GuiRect u = union_rect(r_old, r_new);
        if (u.w > 0 && u.h > 0) {
            gui.invalidate_region(u.x, u.y, u.w, u.h);
        }
    } else {
        if (r_old.w > 0) gui.invalidate_region(r_old.x, r_old.y, r_old.w, r_old.h);
        if (r_new.w > 0) gui.invalidate_region(r_new.x, r_new.y, r_new.w, r_new.h);
    }
}

// The scanner's old and new rects, united where they touch (the rule and
// the callers at the declaration, viewport.h; the rect's at
// scanner_invalidate_rect, main.cpp). Both stand on the area's rows, so
// they touch exactly when their column intervals overlap or abut. Every
// scanner caller rides a standing scanner, so the rows are the area's
// whole.
void Viewport::invalidate_scanner_line(double old_x, double new_x) {
    const GuiRect area  = waveform_area(app);
    const GuiRect r_old = scanner_invalidate_rect(area, old_x);
    const GuiRect r_new = scanner_invalidate_rect(area, new_x);
    if (r_old.w > 0 && r_new.w > 0 &&
        std::max(r_old.x, r_new.x) <=
            std::min(r_old.x + r_old.w, r_new.x + r_new.w)) {
        const GuiRect u = union_rect(r_old, r_new);
        gui.invalidate_region(u.x, u.y, u.w, u.h);
        return;
    }
    if (r_old.w > 0) gui.invalidate_region(r_old.x, r_old.y, r_old.w, r_old.h);
    if (r_new.w > 0) gui.invalidate_region(r_new.x, r_new.y, r_new.w, r_new.h);
}

// The hover line's old cells as painted and its new ones (the rule at the
// declaration): one place given, that place's rect alone.
void Viewport::invalidate_hover_line(std::optional<double> old_x,
                                     std::optional<double> new_x) {
    if (old_x && new_x) invalidate_scanner_line(*old_x, *new_x);
    else if (old_x)     invalidate_scanner_line(*old_x, *old_x);
    else if (new_x)     invalidate_scanner_line(*new_x, *new_x);
}

// The hover's bar's old box as painted and its new one (the rule at the
// declaration), united where they touch: both stand on the lane's same
// rows, so they touch exactly when their column intervals overlap or abut.
void Viewport::invalidate_hover_handle(const GuiRect& old_box,
                                         const GuiRect& new_box) {
    const bool has_old = old_box.w > 0 && old_box.h > 0;
    const bool has_new = new_box.w > 0 && new_box.h > 0;
    if (has_old && has_new &&
        std::max(old_box.x, new_box.x) <=
            std::min(old_box.x + old_box.w, new_box.x + new_box.w)) {
        const GuiRect u = union_rect(old_box, new_box);
        gui.invalidate_region(u.x, u.y, u.w, u.h);
        return;
    }
    if (has_old) gui.invalidate_region(old_box.x, old_box.y, old_box.w, old_box.h);
    if (has_new) gui.invalidate_region(new_box.x, new_box.y, new_box.w, new_box.h);
}

// The standing scanner's own rect, or the whole area unwired (the rule and
// the two callers at the declaration, viewport.h).
void Viewport::invalidate_standing_scanner() {
    assert(app.playhead_scanner_active);
    if (!plate_scanner_x_) {
        invalidate_waveform_area();
        return;
    }
    const double x = plate_scanner_x_();
    invalidate_scanner_line(x, x);
}

// move_playhead_to: THE MOVEMENT OWNER — the A/B audition's END in front of the
// reseat below. A PLAYHEAD MOVEMENT ENDS THE A/B AUDITION: what the act
// promises is that the pair of plays it makes on each tab is identical, which
// is exactly a resting cursor that cannot move under it. Reaching this function
// means the playhead's POSITION IN THE MUSIC is changing. THE RULE'S SECOND
// OWNER is the land (land_playhead_on_marker / land_playhead_on_domain_frame,
// input_pointer.cpp), and it has THREE EXEMPTIONS, none of which reaches an
// owner: a TRANSLATION (reseat_playhead_to below, translate_playhead_to — the
// undo/redo restore's re-land, which scrolls nothing — its twin
// tow_playhead_to, the flag drags' tow, and
// reseat_playhead_on_marker — the S/T flip, the map-change re-lands, the
// coincidence auto-select's no-op — with its frame-shaped twin
// reseat_playhead_on_domain_frame, the S/T flip's re-express of the `h`
// view's item), a RESTORE (the tab switch's view swap,
// which writes the cursor direct — the act's own two tab switches are
// restores) and THE CAMERA, which writes no playhead at all. The trim family
// writes no cursor at all (architect 2026-11-07, the rule at the
// head of input_trim.cpp), and a trim write stops playback through the one
// stop body, which ends the act anyway. UNCONDITIONAL, never gated on whether the write moved
// anything. This is a class statement: the complete clearing-owner inventory is at
// GuiAuditionSequence (app_state.h) and is not to be restated here.
//
// A PLAYHEAD MOVEMENT ALSO PUTS OUT THE HOLD POSTURE (architect 2026-09-23):
// the column an explicit centring asked to keep belonged to the subject where
// it stood, so a movement puts it out — this owner at every call, as the
// marker drag's end's seat (seat_playhead_on_drag_end, below) does, the lands
// and the skips' seat (seat_playhead_on_skip, below) only when they change the
// cursor (architect 2026-09-26: a land onto the sample already held is no
// movement of the posture's subject; the skip's seat clears as the lands do).
// The three exemptions are the nudge, which
// keeps the bit across its whole act, the undo/redo singleton restore
// under the hold that acts on the marker the playhead stood on, which holds
// the column after its land and re-arms the bit (one that lands on another
// marker takes no exemption: its land puts the bit out where it moves the
// cursor and keeps it where it moves none, a deleted marker restored under
// the playhead's own sample — architect 2026-12-25,
// AppState::camera_hold's (a); but
// the restore of a target-view nudge's or a tempo drag's
// entry, which
// re-arms the bit and pins no column: Undo::restore_visual_tail's THE HOLD
// POSTURE),
// and the marker drop where the walk it lands by does not arm
// (seat_playhead_on_drop, below, this owner's act with no keep-visible
// scroll; at the working zoom that walk arms the bit itself, architect
// 2026-10-29); the rule is at AppState::camera_hold.
void Viewport::move_playhead_to(int64_t new_sample) {
    clear_audition_sequence(app);
    app.camera_hold = false;
    reseat_playhead_to(new_sample);
}

// drag_playhead_to: THE MOVEMENT OWNER'S ACT AT A DRAG'S CADENCE — THE
// BAR'S DRAG, the head drag (architect 2026-11-16, the beats: a motion's frame repaints
// what it moved and nothing else, so it is a small repaint, less of the
// lanes redrawn and uploaded; the GPU draws every frame whole,
// GuiPlatform::present). ONE CALLER, the
// head drag's step (GuiInputHandler::place_playhead_at_click_column under
// its `head_drag`; ScrollDragState::head_drag, app_state.h): every motion of
// that drag is the placement act, and through move_playhead_to above each
// one would damage the whole waveform area.
// THE ACT IS move_playhead_to's, WHOLE — the audition's end, the hold put
// out, then the reseat's own body: the live-domain clamp, the keep-visible
// edge-align and its synchronous plate render, the
// predictor's resync where a play is in flight (none is: the
// placement stops a live play ahead of its first write,
// place_playhead_at_click_column). ONLY THE DAMAGE OF A MOVE THAT SCROLLED
// NOTHING IS NARROWED (reseat_playhead's `own_columns`): the playhead's own
// rect at the cursor's old and new columns on the plate basis, the tow's
// shape and for the tow's reason (tow_playhead_to, below), in place of the
// whole waveform area. A second entry rather than a flag on the mover, the
// movement owners' convention; every other caller keeps move_playhead_to
// and the whole area, being discrete (a tap's placement through its own
// entry, place_playhead_to, below; the drop's seat, the skips' seat and the
// marker drag's end's, below, each its own entry with no keep-visible
// scroll).
void Viewport::drag_playhead_to(int64_t new_sample) {
    clear_audition_sequence(app);
    app.camera_hold = false;
    reseat_playhead(new_sample, /*own_columns=*/true, /*placed=*/true);
}

// place_playhead_to: THE MOVEMENT OWNER'S ACT FOR A PLACE THE PEN TOUCHED —
// A TAP'S PLACEMENT (derived from ONE METHOD OF PAGING, below, architect
// 2026-12-25: its centering is for what an act FINDS off screen, and a tap finds
// nothing there). move_playhead_to's act whole — the audition's end, the hold put out, the
// reseat's body and its whole-area damage — and ONE TERM OF THE KEEP-VISIBLE
// SAID: THE LANDING WAS ON THE GLASS, UNDER THE PEN, SO IT IS NEVER "FOUND
// OFF SCREEN" (reseat_playhead's `placed`). The one tap whose landing the
// camera calls off screen is a tap in the window's last half column, whose
// frame's column rounds to the grid point w (displayed_frame_on_screen): the
// keep-visible brings it into the last column, half a column of travel
// (edge_aligned_viewport_start), wherever the playhead stood before the tap.
// Read by the cursor's place before, as every other movement is, that tap
// would throw the picture half a window, a centering, whenever the playhead
// had been left off screen, for a place the pen had just touched. A second entry rather than a flag
// on the mover, the movement owners' convention (drag_playhead_to above, the
// bar's drag, the same placement at a drag's cadence, which says the same
// term). ITS TWO CALLERS, the click family's two discrete placements:
// GuiInputHandler::place_playhead_at_click_column (a tap on the waveform's
// upper half, the lane's or the ruler's empty stretch, live and in the `h`
// view) and the empty strip's double-tap drop's placement
// (create_marker_at_empty_lane), both input_pointer.cpp.
void Viewport::place_playhead_to(int64_t new_sample) {
    clear_audition_sequence(app);
    app.camera_hold = false;
    reseat_playhead(new_sample, /*own_columns=*/false, /*placed=*/true);
}

// THE DROP'S SEAT AND ITS CAMERA, the one owner for every drop body
// (GuiWarpMarkersOps::drop_marker,
// GuiPhaseResetMarkersOps::drop_phase_reset_at_position).
// THE SEAT IS A MOVEMENT WITH NO VIEWPORT WRITE (architect 2026-12-08: the
// drop's landing follows the walk, one owner): the movement owner's act
// (move_playhead_to above) — the A/B audition's end and the hold put out, at
// every call — then the cursor on the live-domain clamp with the reseat's
// no-scroll damage, the whole waveform area (seat_playhead_unscrolled, below,
// the seats' shared core), and NO keep-visible edge-align
// (ONE METHOD OF PAGING, below: the edits' camera, not the walk's), which
// would follow a seat carried past an edge in that edge's column, and the
// walk below would then find it on screen; so THE LANDING OWNER DECIDES THE
// CAMERA, as
// the walk's own seat leaves it to (land_playhead_on_marker,
// input_pointer.cpp). A second entry rather than a flag on the mover, the
// movement owners' convention (drag_playhead_to above). No predictor resync:
// every drop body stops playback ahead of its insert, so no play is in
// flight.
// THE DROP THEN LANDS AS TAB DOES (architect 2026-10-29, "drop should be
// another action that centers when you're at working zoom … like Tab"): the
// landing owner's walk (land_subject, LandingKind::Walk) over the playhead
// AFTER the seat — the new marker, and on the P column's lead-in drop the
// reset itself, the playhead seated back onto it. AT THE WORKING ZOOM AS
// PAINTED (the walk's own term) the marker is CENTERED, on screen or not, and
// the hold ARMED by the walk; at every other zoom, finer or coarser, an
// on-screen marker moves nothing and one found off screen is centered by the
// walk's own rule, arming nothing (architect 2026-12-08; 2026-12-30, the
// walk class, the rule at land_subject).
// A single sample always fits, so the verdict is dropped, as the walk's other
// callers drop it.
// THE HOLD POSTURE'S THIRD EXEMPTION (architect 2026-10-12, "if the playhead
// has a hold bit and a new marker is dropped, it inherits the hold bit": a
// drop under the hold is authored on the held column) STANDS WHERE THE WALK
// DID NOT ARM. The walk asks first and its centering supersedes the
// exemption at the working zoom: the center becomes the held column and the
// walk's own arm the bit, so a bit standing after the walk is that arm (the
// seat having put it out) and the exemption asks nothing — no column is held
// only to be centered over. Off the working zoom the hold stands only on a
// file too short for it (`c`'s clamped level, AppState::camera_hold), where
// the seat ordinarily paints on screen (every pan and zoom having put a
// standing bit out, and the level showing the whole song), so the walk,
// which centers there only a landing found off screen, moves nothing, and the
// exemption runs as ruled: the bit, the
// cursor and the AS-PAINTED item basis are read BEFORE the seat; a seat that
// moved the cursor (the lead-in drop seats the playhead
// kPhaseResetLeadInSamples before where it stood) holds the column the cursor
// painted in before the drop, the undo singleton restore's precedent
// (restore_history_entry, undo.cpp), so the bit stays truthful
// (hold_derived_on_arrival): the playhead paints in the held column, as far
// as the walls let the camera move; a seat
// that moved nothing (the warp drop in source view, any same-sample
// re-affirm) only re-arms. (The warp drop in TARGET view seats the new
// marker's image under the map after its insert, architect 2026-12-24: the
// frame the playhead held, or a few frames off it by the round trip's
// rounding, or further where the drop cut a label reference's piece or a
// label definition's with a reference before it
// (GuiWarpMarkersOps::drop_marker), the moved-cursor arm then.)
// WHERE THE WALK DOES CENTER THERE UNDER A BIT THAT STOOD (a lead-in seat
// left of the window, which that level reaches only once a target-view map
// edit has lengthened the domain under the standing level and camera, the
// bit kept), THE HELD COLUMN IS THE LAST WORD: its write follows the walk's
// in the one act, and its at-once mark outranks the walk's animated one, so
// the act's camera stands at once on the held column (canvas_scroll.h's THE
// CAMERA IN FLIGHT), the playhead in the column it was held in. (Where the
// drop's map moves the picture the camera rides that blend whatever its
// mark: canvas_scroll.h's THE CAMERA RIDES THE BLEND.)
// A dark bit off the working zoom leaves the movement and the walk's answer.
void Viewport::seat_playhead_on_drop(int64_t new_sample) {
    const bool held = app.camera_hold;
    const int64_t cursor_before = app.playhead_cursor_sample;
    const ItemViewportBasis painted = item_viewport_basis(app, audio);
    clear_audition_sequence(app);
    app.camera_hold = false;
    seat_playhead_unscrolled(new_sample);
    (void)land_subject(app.playhead_cursor_sample, app.playhead_cursor_sample,
                       LandingKind::Walk);
    if (!held || app.camera_hold) return;
    if (painted.spp > 0.0 && app.playhead_cursor_sample != cursor_before)
        hold_subject_column_after_nudge(
            displayed_x_at(static_cast<double>(cursor_before),
                           painted.vp_start, painted.spp,
                           painted.lattice_origin),
            /*flies=*/false);
    app.camera_hold = true;
}

// THE SKIP'S SEAT AND ITS CAMERA, the one owner for both skip bodies —
// GuiInputHandler::run_playhead_end_jump (Go to Start and Go to End, tap and
// hold, on the main page) and the `h` view's Home / End arm
// (handle_history_mode_key) — THE SKIPS LAND AS THE WALK DOES (architect
// 2026-12-18: "They should follow the previous and next marker rule ...
// treat 0 and EOF as well as begin and end trim flags as if they were just
// regular flags being tabbed next or previous onto"). THE SEAT IS A MOVEMENT
// WITH NO VIEWPORT WRITE, the drop's shape (seat_playhead_on_drop above): the
// A/B audition's end, then the cursor on the live-domain clamp with the
// whole waveform area's damage (seat_playhead_unscrolled), and NO
// keep-visible edge-align (ONE METHOD OF PAGING, below: the edits' camera,
// not the walk's), which would follow a landing the skip carries past an
// edge in that edge's column, and the walk below would then find it on
// screen; so THE LANDING
// OWNER DECIDES THE CAMERA (land_subject, LandingKind::Walk, over the seated
// playhead): AT THE WORKING ZOOM AS PAINTED the landing is CENTERED, on
// screen or not, the walls resting it, and the hold ARMED by the walk; at
// every other zoom, finer or coarser, an on-screen landing moves nothing and
// one found off screen is centered, arming nothing (architect 2026-12-08;
// 2026-12-30, the walk class, the rule at land_subject). THE ZOOM IS NEVER
// WRITTEN.
// A single sample always fits, so the verdict is dropped.
// THE HOLD POSTURE IS THE WALK'S SEAT'S (land_playhead_on_marker,
// input_pointer.cpp): put out where the cursor moves, kept where it does not
// — a skip already on its landing that only stops a play or changes the
// selection moves no subject of the posture, so a column it held stays held
// (architect 2026-09-26, the land's rule); the walk re-arms it at the working
// zoom. THE DROP'S HOLD EXEMPTION IS THE DROP'S ALONE: a skip has none. No
// predictor resync: both bodies stop playback ahead of the seat.
void Viewport::seat_playhead_on_skip(int64_t new_sample) {
    clear_audition_sequence(app);
    const int64_t cursor_before = app.playhead_cursor_sample;
    seat_playhead_unscrolled(new_sample);
    if (app.playhead_cursor_sample != cursor_before) app.camera_hold = false;
    (void)land_subject(app.playhead_cursor_sample, app.playhead_cursor_sample,
                       LandingKind::Walk);
}

// THE MARKER DRAG'S END'S SEAT, WITH NO CAMERA AT ALL (architect 2026-12-29:
// "The alternative would be to not centrate it at all because the marker is
// still reachable, it's grabbable, as evidenced by the fact that the user
// placed it there."; WHY IT FINDS NOTHING: ONE METHOD OF PAGING, below, A
// MARKER DRAG'S RELEASE MOVES NO CAMERA). ONE CALLER,
// MarkerDragOps::commit_drag (marker_drag.cpp), at every end of that drag,
// the release and a force-end alike, in S+W, S+P and T+P (a warp marker's
// drag never begins in target view, marker_drag.cpp).
// THE SEAT IS A MOVEMENT WITH NO VIEWPORT WRITE: the movement owner's two
// clears (move_playhead_to above) — the A/B audition's end and the hold put
// out, at every call —, then the cursor on the live-domain clamp with the
// whole waveform area's damage. That write (seat_playhead_unscrolled, below)
// is what it shares with the drop's and the skip's seats. NO LANDING OWNER IS
// ASKED AFTER IT, where those two ask the
// walk: nothing decides a camera and the camera stands, the playhead's line
// off screen with its marker's place where the pen left it there. Which key
// acts find that marker there and center it: ONE METHOD OF PAGING's ONE RULE
// IN BOTH AUDIO VIEWS, below. A second entry rather than a flag on the
// mover, the movement owners' convention.
// NO RE-VALIDATION OF THE CAMERA AND NO PREDICTOR RESYNC, the reseat's other
// two acts: the drag writes no domain — its store write is a warp marker's
// frame in source view, the identity domain, or a phase reset's, no input of
// the time map — and a resize, which moves the walls, ends the drag first and
// clamps after; and the drag runs under no play (its arming press's stop,
// with every launch swallowed until the release).
void Viewport::seat_playhead_on_drag_end(int64_t new_sample) {
    clear_audition_sequence(app);
    app.camera_hold = false;
    seat_playhead_unscrolled(new_sample);
}

// THE UNSCROLLED SEAT, the core of the three seats above (the drop's, the
// skip's and the marker drag's end's), each owning its own audition end and
// hold posture: the cursor on
// the live-domain clamp (clamp_playhead_to_live_domain, idempotent on a
// landing that comes pre-clamped) and the reseat's no-scroll damage, the
// whole waveform area (the cursor's pixels are plate-registered; the rule at
// playhead_pixel_x), with NO viewport write — for the drop and the skip the
// landing owner asked next decides the camera, and for the drag's end none is
// asked and the camera stands. Nothing with no audio loaded.
void Viewport::seat_playhead_unscrolled(int64_t new_sample) {
    if (audio.total_frames() <= 0) return;
    app.playhead_cursor_sample =
        clamp_playhead_to_live_domain(new_sample, app, audio);
    invalidate_waveform_area();
}

namespace {
// THE CENTERED PLACEMENT, `target` at the window's center, spelled once for
// the cameras that share it (WHO CENTERS, the rule at land_subject): the
// keep-visible's found branch (reseat_playhead, ONE METHOD OF PAGING, next),
// the centering body (center_viewport_on_playhead), the landing owner, walk
// and restore alike (land_subject), the launch's centering
// (center_off_screen_launch) and the arrival derivation's rest
// (hold_derived_on_arrival). The start it returns is unclamped: the
// caller writes it and passes clamp_viewport_start under
// ViewportLattice::Exact, which owns the song's two ends and RESTS THE START
// AS ASKED (architect 2026-11-15, the no-grid arc: no snap to a frame-0
// lattice, the origin derived from the start) — so a centered target stands
// at x = w / 2 to the whole-frame rounding of visible / 2, exactly there at
// the working zoom's whole q and even w.
int64_t centred_viewport_start(int64_t target, int64_t visible) {
    return target - visible / 2;
}

// ONE METHOD OF PAGING — WHAT AN EDIT OR THE PLAYHEAD'S OWN MOVE FINDS OFF
// SCREEN IS CENTERED; WHAT IT CARRIES PAST AN EDGE IS FOLLOWED AT THAT EDGE
// (architect 2026-12-25, on his glass: "if I select the marker, pan so
// that the marker's off screen, and then I tempo step, the marker pages in at
// just the edge of the screen ... We should have a uniform method of
// paging."; of the carried case, "the only time the camera should chase with
// it off screen is the nudge that's going to get carried past the edge. I
// mean, a marker drag up to the edge already stops at the edge. It doesn't
// follow along"; and architect 2026-12-29, of the found one: "my tendency is
// to just put things roughly in the center of the screen when I'm working
// with them. So really, things should just be centered when I'm working with,
// especially an individual marker that's off screen. I press tempo up, for
// example. I'd expect it to be centered, actually."). THE RULE'S ONE
// STATEMENT, for the edits' and the playhead's own moves' camera: the
// movement owners' keep-visible (reseat_playhead, below:
// THE KEEP-VISIBLE EDGE-ALIGN, or its PAGE, wherever the source names it, the
// names for its two placements together).
//   * FOUND OFF SCREEN: a subject that stood off screen before the act is
//     placed at the window's center, the walk's own placement
//     (centred_viewport_start, above), AT EVERY ZOOM: no arm of this rule
//     reads the zoom. It ARMS NO HOLD (architect 2026-12-29; WHY at
//     land_subject's THE HOLD POSTURE).
//   * CARRIED PAST AN EDGE: a subject that stood on screen before the act
//     and that the act's own write takes off it is followed at that edge, in
//     the edge column (edge_aligned_viewport_start, below): a nudge, a held
//     run that pushes its marker out, a playhead step past the edge. A PLACE
//     THE PEN TOUCHED IS FOLLOWED LIKEWISE, never found: a tap's placement
//     in the window's last half column (place_playhead_to, above). The
//     carried subject is not centered: that would throw the picture half a
//     window inside a run of nudges (architect 2026-12-29).
//   * A MARKER DRAG'S RELEASE MOVES NO CAMERA, its place off screen or not
//     (architect 2026-12-29, of a flag grabbed by its label while its place
//     stands off the left edge and let go there: "The alternative would be to
//     not centrate it at all because the marker is still reachable, it's
//     grabbable, as evidenced by the fact that the user placed it there."):
//     it takes no keep-visible (seat_playhead_on_drag_end, above). THREE
//     REASONS: the drag's bounds let a marker grabbed half off screen rest
//     where it is and move inward, never further out
//     (MarkerDragOps::begin_drag); a place the pen touched is never found
//     (above); and the target-view tempo drag ends with no keep-visible
//     either (TempoDragOps). THE VALUE DRAG'S LIFT IS NO SUCH END: the pen
//     sets a number there and the flag leaves the window as a side effect,
//     so the lift of a drag that changed the value, a tempo or an iteration
//     bound, finds that flag and centers it (reseat_playhead, below, A DRAG'S
//     END; an unchanged value asks no re-land, ValueDragOps::commit).
//   * ONE RULE IN BOTH AUDIO VIEWS (architect 2026-12-29: "number 2 agree"),
//     AND WHICH ACTS CENTER THE SELECTED MARKER, THE ONE STATEMENT: an edit
//     that WRITES on it and re-lands — the Left / Right nudge, the tempo
//     step, Disable, Toggle Inherit, the flag editor's changed commit, the
//     label paste, AN ITERATION BOUND'S STEP AND ITS CELL'S CHANGED COMMIT on
//     either column, the value drag's changed lift, the tempo's and a bound's
//     — centers it where it found
//     it off screen, and the playhead's own step centers the playhead so, in
//     source view as in target view, though no image moves in the song in
//     source view (the head of warpmarkers_ops.cpp). THE BOUNDS' ARE TARGET
//     VIEW'S ALONE, the bounds being Grid Iterations'
//     (AppState::iteration_mode_enabled), and no image moves under them there
//     either (architect 2026-12-29, of a bound stepped on a marker panned off
//     screen: "2 agree."), AND SO IS THE TIE TOGGLE'S, where the one marker
//     it wrote is the selected one
//     (architect 2026-12-30; GuiInputHandler::run_iter_tie_toggle). LEFT OUT
//     is an edit that writes nothing (a
//     wall, an unchanged commit): it runs no tail and the camera stands.
//   * AN EDIT OVER A GROUP IS NOT THIS RULE'S (architect 2026-12-30, A GROUP
//     IS ONE SUBJECT): where Disable, Toggle Inherit, the tempo step, the
//     label paste or the tie toggle writes two markers or more, the cursor is
//     translated onto the focus's image with no keep-visible
//     (translate_playhead_on_written_focus) and the camera is the restore's
//     over the range written (reland_written_group, input_handler.h; WHO
//     CENTERS, at land_subject). THE RANGE IS THE ROWS WRITTEN, WHICH FOR
//     THE TIE TOGGLE ARE NOT THE SELECTION (a leader's untie dissolves its
//     whole group; a selected marker outside the tie is written nothing:
//     run_iter_tie_toggle), so its one written row that is not the focus
//     takes this camera too. NOR IS A DELETE'S CAMERA, which answers to
//     the places it emptied (the same paragraph).
//   * WHO CENTERS is stated once at land_subject, below (WHO CENTERS): this
//     rule's found case beside the walk's landing, the restore, the
//     centering acts and playback's camera, the launch's.
//   * "BEFORE THE ACT" IS THE BRAIN'S CAMERA AND THE LIVE MAP AT THE ACT'S
//     ENTRY, never the glass mid-motion: an act's entry lands the map's blend
//     and seats a flight's landing in the fields (canvas_scroll.h's THE
//     CAMERA IN FLIGHT, 1: the brain decides on the landing), and each test
//     reads those — the subject's place then, on the camera the act began
//     on. So a step that follows a centering still in flight finds its subject
//     where the centering landed it, on screen, and what it then takes past an
//     edge is carried. AND NEVER THE FIELDS AS THE ACT'S OWN WRITES LEFT
//     THEM: an edit that shortens the target reclamps the camera and the
//     cursor into the shorter song ahead of its re-land (the tails' kick,
//     Viewport::kick_waveform_sync), so the keep-visible reads the entry's
//     pair as the entry kept it (GuiCameraFlight::entry, entry_cursor;
//     reseat_playhead says who reads which).
//   * THE FRAMER'S 5 % MARGIN IS NO PART OF THIS RULE
//     (kViewportEdgeMarginFraction, app_state.h: a framed span's alone,
//     architect 2026-12-29).
//   * THE SONG'S WALLS WIN, as for the walk: a subject nearer a wall than
//     half a window stands where the wall puts it (clamp_viewport_start). AND
//     AT THE RIGHT WALL THE CENTERING CAN FALL SHORT OF "ON SCREEN" (THE ONE
//     STATEMENT; the right wall's other mentions in this file point here):
//     at the maximum start (max_viewport_start_grid_at_level, main.cpp: the
//     window's right edge, x = w, less than one column past the song's
//     end) a subject that paints in THE WINDOW'S LAST HALF COLUMN AT THE
//     MAXIMUM START, x in [w − ½, w), rounds to the grid point w, and at a
//     start one column farther left to w + 1: at every start the wall
//     allows it rounds to w or past it, so the cameras' test calls it off
//     screen (displayed_frame_on_screen) while the painter still shows the
//     part of its line inside the columns. The song has frames there only
//     where its end falls in that half column: with a step of 100 frames, a
//     last frame at x = w − 0.81 at the wall is on screen, in column w − 1;
//     one at x = w − 0.21 tests as w there, and as w + 1 one column farther
//     left. A whole-song view parked at 0 has the same last half column.
//     There the centering settles on the wall, the start compares unchanged,
//     and the next act finds that subject off screen again and settles there
//     again. The rule promises the center where the song has the half
//     window, and the wall elsewhere.
// THE HOLD POSTURE'S HELD COLUMN IS NO PART OF IT
// (hold_subject_column_after_nudge writes its start after the keep-visible
// and from the place painted before it).
//
// THE CARRIED PLACEMENT (ONE METHOD OF PAGING, above): THE EDGE COLUMN ON
// THE SUBJECT'S OWN FRAME (architect 2026-11-15, the no-grid arc: every
// landing exact, the start in frames with no lattice page) — the start at
// which `subject` stands
// on the left edge of the edge column on the side it left by: past the LEFT
// edge the view's first column, x = 0, the start the subject's own frame;
// past the RIGHT edge the view's last column, x = w − 1, the start
// nearbyint(subject − (w − 1)·q). The chokepoint rests that start as asked
// (ViewportLattice::Exact), so the subject paints within the whole-frame
// rounding of that place, 0.5 / q px, and is on screen as painted
// (displayed_frame_on_screen: its column is the edge column). BOTH SIDES ARE
// "THE EDGE COLUMN", and the px each shows follows the mark's model, not this
// placement: a mark is the boundary at its column's left edge, so at the left
// its line stands half inside the strip and at the right whole. Unclamped:
// clamp_viewport_start owns the song's two ends, and at the right wall the
// wall wins — a frame in the window's last half column at the maximum start
// rounds to grid point w or past it at every viewport the wall allows (ONE
// METHOD OF PAGING's AT THE RIGHT WALL, above; the off-edge rule,
// source_frame_off_right_edge), so the edge-align settles on the wall. ITS
// ONE CALLER: the keep-visible's
// carried branch (reseat_playhead).
int64_t edge_aligned_viewport_start(int64_t subject, double q, int w,
                                    bool past_right) {
    if (!past_right) return subject;
    return static_cast<int64_t>(std::nearbyint(
        static_cast<double>(subject) - static_cast<double>(w - 1) * q));
}
}  // namespace

// reseat_playhead_to: update playhead, keep viewport so playhead stays
// visible. Invalidate only what changed. Clamps to the full audio
// range; trim is purely cosmetic so the playhead is free to sit
// outside the trim window.
//
// VISIBLE IS AS PAINTED (architect 2026-09-28): the keep-visible edge-align
// asks displayed_frame_on_screen (warp_frame_map_view.h) of the new cursor on
// the live viewport and grid, so a cursor landing in the view's last
// half-column — inside the sample span, but painted at grid point w with no
// stem — pages, and one in the half-column left of the start, painted at
// column 0, does not. Off screen, the viewport pages by ONE METHOD OF PAGING
// (above; the test and its two placements in the one body, reseat_playhead,
// below): a subject the act FOUND off screen at the window's center, one it
// CARRIED past an edge in that edge's column.
//
// THE WRITE ALONE, WITH NO AUDITION END IN IT, and the callers who want it
// that way are the ones whose write is NOT a movement (2026-08-19) —
// THIRTEEN ROUTES (counted by route; the four tempo routes
// share one body, warp_tempo_write_tail, and the bound's step and its cell's
// commit have one body a column, so the bodies that call are
// twelve). EACH IS A WRITE ON ONE MARKER: the same edit over two markers
// or more, and a delete of two or more, take the translation in its place,
// their camera a range's (architect 2026-12-30; translate_playhead_to,
// below):
//   * EIGHT MAP-CHANGE RE-LANDS, each in its edit's own tail: both arms of
//     the Up/Down tempo cent step, the Left/Right nudge of target view
//     (warpmarkers_ops.cpp) and the tempo Value
//     Drag (value_drag.cpp), all four through warp_tempo_write_tail, and
//     the warp store's other edits that re-land — Ctrl+D,
//     Ctrl+N and Delete (warpmarkers_ops.cpp) and the flag editor's payload
//     tail (flag_editor.cpp's payload_commit_tail, one route: the commit's
//     and the label paste's), whose shared contract is stated at the head of
//     warpmarkers_ops.cpp (the drop, that contract's fifth member, seats the
//     playhead through its own movement, seat_playhead_on_drop). (The `h`
//     view's WARP REVERT, the other whole-map rewrite, lands as a Load in
//     Place does and takes the restore's translation, below; architect
//     2026-12-30. The settings editor's engine commit left with the
//     piece's four typed keys, 2026-12-09.) THE WRITES MADE ON THE FOCUS
//     ITSELF — the tempo step, the value drag, Ctrl+D, Ctrl+N and the
//     editor's payload tail — come through reseat_playhead_on_written_focus,
//     below, this write and the hold posture's answer to an image that
//     moved, AND COME IN BOTH AUDIO VIEWS (architect 2026-12-29): in source
//     view no image moves, the write is the value the cursor holds and only
//     the keep-visible acts. In seven of the eight the focus
//     does not change and the
//     playhead does not leave it — in target view the marker's IMAGE moved
//     out from under the
//     cursor and the cursor follows it into the new domain. That is the `t`
//     flip's translation in another spelling, and a translation is not a
//     movement. THE EIGHTH IS THE DELETE OF ONE MARKER, TARGET VIEW'S ALONE,
//     AND ITS SUBJECT
//     DIFFERS: it clears the
//     selection outright and so leaves no focus at all, and what it follows
//     into the new domain is the playhead's own musical instant, inverted to a
//     source frame before the write.
//   * AND FIVE THAT CHANGE NO MAP, through
//     reseat_playhead_on_written_focus too — no input
//     of the time map, so the image stands and only the keep-visible acts:
//     Ctrl+D on the phase-reset column
//     (toggle_phase_reset_disabled, phaseresetmarkers_ops.cpp), in both audio
//     views; and, Grid Iterations' (either column), THE THREE WRITES OF AN
//     ITERATION BOUND, in target view alone (architect 2026-12-29): its
//     step (GuiWarpMarkersOps::adjust_iter_bound_cents,
//     GuiPhaseResetMarkersOps::adjust_iter_bound_hops), its cell editor's
//     commit (GuiFlagEditor::commit_iter_bound_edit,
//     commit_phase_iter_bound_edit) and its value drag's lift
//     (ValueDragOps::commit's bound arm), and THE TIE TOGGLE that wrote the
//     focus alone
//     (GuiInputHandler::run_iter_tie_toggle, input_key_dispatch.cpp;
//     architect 2026-12-30).
//   * THE UNDO/REDO RESTORE'S RE-LAND is NOT here, nor a Load in Place's
//     nor a warp Revert Selection's, which land as one: it takes
//     translate_playhead_to below, because the keep-visible edge-align here
//     would scroll the camera to an offscreen playhead's old instant, and the
//     restore's camera answers to the markers it restores, never to the
//     playhead (architect 2026-09-22).
//   * THE TRIM FAMILY is NOT here: no trim writer writes the cursor
//     (architect 2026-11-07, the rule at the head of input_trim.cpp), so the
//     trim's surfaces do not pass through here.
// EVERY OTHER CALLER GOES THROUGH move_playhead_to — or, a tap's placement
// and the bar's drag, its twins place_playhead_to and drag_playhead_to — and
// inherits the audition end; THE MARKER
// DROP'S SEAT, THE SKIP'S SEAT and THE MARKER DRAG'S END'S take neither
// (seat_playhead_on_drop, seat_playhead_on_skip and
// seat_playhead_on_drag_end above: the movement's act, its camera the landing
// owner's walk for the first two and none for the third).
//
// The [0, total - 1] live-domain clamp is the shared ruling spelled at
// clamp_playhead_to_live_domain (app_state.h) — this gesture route funnels
// through it exactly like every non-gesture sync route, so they can never
// disagree about the same endpoint.
void Viewport::reseat_playhead_to(int64_t new_sample) {
    reseat_playhead(new_sample, /*own_columns=*/false, /*placed=*/false);
}

// THE RESEAT ON A WRITTEN FOCUS — THE HOLD GOES OUT WHERE THE HELD MARKER'S
// OWN PLACE MOVED (architect 2026-12-25: "basically the hold applies to the
// marker ... if I [value] drag a marker that has a hold, what's going to be
// affected is the time after that marker. However, if I value drag a marker
// ... that's a label definition, and [it has] a label reference coming
// before it, then it should lose the hold because the reference prior to it
// will be disturbed, which means ... the center hold will be extinguished";
// the rule's one statement at AppState::camera_hold). A map write on the
// focus re-lands the playhead on that marker's image (the translation
// above). Usually the image stands — a marker's own tempo shapes only what
// follows it — and the reseat writes the cursor the value it holds: the
// hold stays. Where the write re-timed something BEFORE the marker (a label
// definition with a reference standing earlier, a group step's earlier
// member) the image moves, the cursor with it, and THE COLUMN THE HOLD KEPT
// IS THEN NOT THE MARKER'S: the bit goes out, the camera standing where it
// is (or paging, the reseat's own keep-visible), and the marker's flag
// glides to its new place with the picture. THE TEST IS THE CURSOR'S OWN
// MOVE ACROSS THE RESEAT, so a playhead that did not rest on the focus and
// is brought to it puts the bit out too, as a movement does.
// ITS CALLERS, THE ONE ENUMERATION — the writes made on ONE marker
// itself, EACH ASKING IT IN EVERY AUDIO VIEW IT IS MADE IN (architect
// 2026-12-29). In both: the
// tempo step, Up and Down, and the value
// drag's lift on a tempo (warp_tempo_write_tail's OutWhereTheImageMoves),
// Disable and
// Toggle Inherit (warpmarkers_ops.cpp), the flag editor's commit, the
// label paste among it (flag_editor.cpp), and THE PHASE RESET'S DISABLE
// (toggle_phase_reset_disabled, phaseresetmarkers_ops.cpp), no map write. In
// target view alone, Grid Iterations' (AppState::iteration_mode_enabled), no
// map writes either: AN ITERATION BOUND'S STEP on either column
// (adjust_iter_bound_cents, adjust_iter_bound_hops), ITS CELL EDITOR'S COMMIT
// (commit_iter_bound_edit, commit_phase_iter_bound_edit), THE VALUE DRAG'S
// LIFT ON A BOUND (ValueDragOps::commit) and THE TIE TOGGLE
// (GuiInputHandler::run_iter_tie_toggle, architect 2026-12-30).
// WHERE ONE OF THEM WRITES TWO MARKERS OR MORE (the tempo step's group arm,
// Disable, Toggle Inherit and the label paste over a
// selection of several, Disable's hold with the references it writes, the
// tie toggle wherever it wrote more than the focus alone) IT
// TAKES THE TWIN BELOW INSTEAD, translate_playhead_on_written_focus, this
// write and this test with no keep-visible, its camera the group's
// (architect 2026-12-30, A GROUP IS ONE SUBJECT; reland_written_group,
// input_handler.h).
// WHERE NO IMAGE CAN MOVE — source view, the identity domain, for every one
// made there, and, being no input of the time map, a phase reset's Disable in
// either view and a bound's three writes in target view alone — the cursor is
// written the value it holds, so the test never puts
// the bit out and THE KEEP-VISIBLE IS THE WHOLE OF THE ACT: a focus on
// screen moves nothing, one found off screen is centered (ONE METHOD OF
// PAGING, above), a camera change that clears the bit at the chokepoint as
// any does. NOT THE HOLD'S OWN CASES, which
// keep the plain reseat or the tow and the bit lit, the cursor changing
// columns with its marker: the target-view nudge (warp_tempo_write_tail's
// GoesWithTheMarker) and the tempo drag (tow_playhead_to). THE VALUE DRAG'S
// MOTIONS IN TARGET VIEW TOW TOO, and make this body's test themselves, at
// the tow (ValueDragOps::apply_tempo_motion: the bit out at the first tow
// that moves the cursor), so its lift's call here finds the cursor standing
// on the image and only its keep-visible is left to act. NOT DELETE, whose
// re-land is the playhead's own instant with no marker left to hold (the
// reseat's other route, above).
void Viewport::reseat_playhead_on_written_focus(int64_t image) {
    const int64_t cursor_before = app.playhead_cursor_sample;
    reseat_playhead_to(image);
    if (app.playhead_cursor_sample != cursor_before) app.camera_hold = false;
}

// THE SAME WRITE AND THE SAME TEST WITH NO KEEP-VISIBLE, A GROUP EDIT'S (the
// declaration; architect 2026-12-30, A GROUP IS ONE SUBJECT): the cursor
// through the translation (translate_playhead_to, below: no scroll toward
// the cursor), the hold out where the cursor moved. Its one caller,
// reland_written_group (input_handler.cpp), then asks the group's camera of
// the range written. The callers have stopped playback (every group edit's
// own stop), the translation's premise.
void Viewport::translate_playhead_on_written_focus(int64_t image) {
    const int64_t cursor_before = app.playhead_cursor_sample;
    translate_playhead_to(image);
    if (app.playhead_cursor_sample != cursor_before) app.camera_hold = false;
}

// THE RESEAT'S ONE BODY (the contract above), for its three entries:
// reseat_playhead_to, every reseat and — through move_playhead_to — every
// discrete movement but the drop's, the skip's and the marker drag's end's
// seats (seat_playhead_on_drop, seat_playhead_on_skip,
// seat_playhead_on_drag_end, which scroll nothing) and
// the taps' placements; place_playhead_to, those placements; and
// drag_playhead_to, the bar's drag.
// `own_columns` chooses THE NO-SCROLL BRANCH'S DAMAGE and nothing else: the
// whole waveform area, or the playhead's own columns (the branch's comment).
//
// AND IT IS THE OWNER OF THE PAGING'S TEST (ONE METHOD OF PAGING, above;
// architect 2026-12-25), FOUND AGAINST CARRIED: where the new cursor paints
// off screen on the camera standing, WHERE THE SUBJECT STOOD BEFORE THE ACT.
// INSIDE AN ACT (GuiCameraFlight::in_act: the chrome's commands, the car's
// and the close's, and the pen's two ends that are acts, the value drag's
// lift and the double tap's drop — every route of reseat_playhead_to
// (enumerated at its definition above; the one that can also run outside an
// act is the value drag's commit on a force-end, next), the
// arrow's playhead step and the position nudge's follow; the double tap's
// placement too, which is `placed` and never asks)
// that is THE CURSOR AND THE CAMERA THE ACT'S ENTRY KEPT
// (GuiCameraFlight::entry_cursor, entry: the brain's camera, a flight's
// landing where one stood, at its own painted step), whatever the act's own
// writes have since made of the fields — the kick ahead of a re-land
// reclamps both into a song the edit shortened, and read after it a focus
// that stood off screen could test on screen and be followed at the edge.
// OUTSIDE ANY ACT (the value drag's commit on a force-end, next; a tap's
// placement and the bar's
// drag, which are `placed` and never ask) it is the cursor before this
// body's write on the camera this body finds: nothing has written either
// since the picture was decided on. THE ONE DRAG COMMIT THAT RESEATS (the
// value drag's, through its tempo arm's tail in both audio views and its
// bound arms' re-land in target view) ALSO RUNS
// ON A FORCE-END (finalize_active_drags),
// on the side its caller stands: inside the close's act, outside any act
// from a resize, the history view's asynchronous close and a file drop's
// take; either way the cursor already stands on the subject's place (the
// tempo arm's tow in target view, the arming press's land where no
// image moves, in source view and under a bound), so it is read as the side
// it runs on says. THE CURSOR
// BEFORE IS THE SUBJECT'S PLACE BEFORE IN EVERY ROUTE BUT THE PEN'S
// PLACEMENTS, EACH BY ITS OWN REASON, THE ONE ENUMERATION:
//   * THE ARROW'S PLAYHEAD STEP (move_playhead_to): the subject is the
//     cursor;
//   * A PLACE THE PEN TOUCHED (`placed`: place_playhead_to, a tap's
//     placement and the double tap's; drag_playhead_to, the bar's drag):
//     NEVER FOUND, whatever the cursor before — the landing was on the
//     glass under the pen, and where the camera calls it off screen (the
//     window's last half column) the edge column takes it
//     (place_playhead_to's head);
//   * THE DELETE OF ONE MARKER
//     (reseat_playhead_to):
//     the subject is the playhead's own instant, whose image under the map
//     as it stood is the cursor;
//   * THE RESEATS ONTO A FOCUS'S IMAGE (each a write on one marker: the
//     tempo step, Disable on either column, Toggle Inherit, the flag
//     editor's commit and the label paste, in both audio views, and, in
//     target view alone, the nudge, an iteration bound's step and its
//     cell's commit on either column and the tie toggle; the value drag's
//     lift is the drag's end, next) AND THE POSITION NUDGE'S FOLLOW
//     (finish_position_nudge, through move_playhead_to): the subject is the
//     focus, AND THE PLAYHEAD RESTS ON IT — the main page holds no
//     selection off the playhead, every road that seats a focus landing the
//     playhead on it and every road that moves the playhead off it clearing
//     the selection (the statement and its predicate at
//     GuiInputHandler::close_history_mode, playhead_coincides_with_focus;
//     a 2+ nudge collapses and lands first), so the cursor before the write
//     is the focus's own image under the map as it stood, to the frame;
//   * A DRAG'S END (the value drag's lift alone, and only of a drag that
//     changed the tempo or the bound; a marker drag's end takes
//     no reseat, seat_playhead_on_drag_end): the cursor already stands on
//     the pressed flag's place — towed there by the tempo arm in target view
//     (tow_playhead_to), landed there by the press where no image moves, in
//     source view and under a bound —, so before and after are one place and
//     a flag let go off screen (a stem that stood left of the window; in target
//     view a flag the pen's own tempo rode off it) is FOUND there, and
//     centered.
void Viewport::reseat_playhead(int64_t new_sample, bool own_columns,
                               bool placed) {
    if (audio.total_frames() <= 0) return;
    new_sample = clamp_playhead_to_live_domain(new_sample, app, audio);

    // THE CURSOR'S COLUMN AS LAST PAINTED, for the narrow shape: derived on
    // the plate basis BEFORE the write, never stashed (the tow's pattern,
    // tow_playhead_to; the hook unwired, the whole area as ever).
    const bool narrow = own_columns && plate_playhead_column_;
    const int  old_px = narrow ? plate_playhead_column_() : 0;

    const int64_t old_vp = app.viewport_start_sample;
    const int64_t old_origin = app.viewport_lattice_origin;
    const GuiRect area = waveform_area(app);
    const double  q = painter_samples_per_pixel(app, audio, area);
    // THE SUBJECT'S PLACE BEFORE THE ACT, the paging's test's term (this
    // body's head): read ahead of the write below.
    const int64_t cursor_before = app.playhead_cursor_sample;

    app.playhead_cursor_sample = new_sample;

    // THE PAGE IS A LANDING, THE STAY A RE-VALIDATION (architect
    // 2026-10-31; the rules at AppState::viewport_lattice_origin): a page,
    // centered or at the edge,
    // rests at the start it asks for (Exact), while a cursor that stays on
    // screen moves no camera, so the clamp keeps the standing lattice under
    // it.
    ViewportLattice lattice = ViewportLattice::Keep;
    if (q > 0.0 &&
        !displayed_frame_on_screen(static_cast<double>(new_sample),
                                   static_cast<double>(old_vp), q,
                                   old_origin, area.w)) {
        // Off screen and at or right of the start is past the right edge
        // (a frame in the half-column left of the start paints at column 0).
        const bool past_right = new_sample >= old_vp;
        // ONE METHOD OF PAGING (above; architect 2026-12-25), THE TEST: the
        // subject's place before the act on this same camera. On screen
        // then, the act CARRIED it past the edge and the edge column
        // follows it; off screen then, the act FOUND it there and it is
        // CENTERED, at every zoom, arming nothing (architect 2026-12-29). A
        // place the pen
        // touched (`placed`) was on the glass and is never found.
        // "BEFORE" IS THE ACT'S ENTRY (this body's head): inside an act,
        // the cursor and the camera its entry kept
        // (GuiCameraFlight::entry), at that camera's own painted step —
        // never the fields as this body finds them, which a kick ahead of
        // the re-land may already have reclamped into a song the edit
        // shortened; outside any act, the cursor before this write on the
        // camera standing.
        const GuiCameraFlight& fl = app.camera_flight;
        int64_t before_cursor = cursor_before;
        double  before_vp     = static_cast<double>(old_vp);
        int64_t before_origin = old_origin;
        double  before_q      = q;
        if (fl.in_act) {
            before_cursor = fl.entry_cursor;
            before_vp     = static_cast<double>(fl.entry.start);
            before_origin = fl.entry.origin;
            if (fl.entry.zoom_level != app.zoom_level)
                before_q = painter_samples_per_pixel_at_level(
                    app, audio, area, fl.entry.zoom_level);
        }
        const bool carried =
            placed ||
            (before_q > 0.0 &&
             displayed_frame_on_screen(static_cast<double>(before_cursor),
                                       before_vp, before_q, before_origin,
                                       area.w));
        app.viewport_start_sample =
            carried ? edge_aligned_viewport_start(new_sample, q, area.w,
                                                  past_right)
                    : centred_viewport_start(new_sample,
                                             samples_visible(app, audio));
        lattice = ViewportLattice::Exact;
        app.camera_flight.animated_write = true;  // THE CAMERA IN FLIGHT's mark
        // AND ITS THIRD, where the act found its subject off screen
        // (GuiCameraFlight::found_write: under a held key's run that
        // centering is a tap's flight, never the run's pace).
        if (!carried) app.camera_flight.found_write = true;
    }
    clamp_viewport_start(app, audio, lattice);
    // The changed path is the settled camera's: at the right wall an
    // edge-align the wall refuses leaves the start where it stood and pays no
    // render (a landing that moved the lattice alone is a change).
    const bool viewport_changed = app.viewport_start_sample != old_vp ||
                                  app.viewport_lattice_origin != old_origin;

    if (viewport_changed) {
        // One-shot discrete viewport shift (navigate-to-marker, or
        // an arrow nudge that pushed the playhead past the edge, or an edit
        // that found its marker off screen). Render the
        // plate synchronously so the playhead / marker overlays do not land a
        // frame ahead of the new viewport window. Click-drop callers land their
        // target inside the visible strip and so never reach this branch; the
        // callers that do reach it are all discrete, so a full sync render here
        // is bounded.
        // kick_waveform_sync emits the same waveform-region damage
        // invalidate_waveform_area does, so the explicit call is left as a
        // harmless coalesced duplicate.
        invalidate_waveform_area();
        kick_waveform_sync();
    } else {
        // NO-SCROLL BRANCH: the camera stands and the cursor alone is written,
        // moved or not (an edit's re-land onto a standing image writes the
        // sample it holds). FULL WAVEFORM-AREA DAMAGE
        // (architect 2026-07-30), never a narrow old/new column pair
        // computed on the LIVE viewport — the cursor's pixels are
        // PLATE-registered, and Viewport sees no GuiPaintHandler, so the site
        // takes the widening shape: an async publish still in flight from an
        // earlier resize or load leaves live and plate on
        // different spans, and narrow live columns then erase pixels the cursor
        // was never drawn at. The cost is bounded — the fastest caller is the
        // compositor-throttled arrow step, and the moved branch above already
        // pays a full synchronous plate RENDER at that same cadence. Rule and
        // per-site shape table at playhead_pixel_x (app_state.h).
        // THE BAR'S DRAG TAKES THE NARROW SHAPE INSTEAD (architect
        // 2026-11-16, the beats; drag_playhead_to): the playhead's own rect
        // at the old and the new column, BOTH ON THE PLATE BASIS, which
        // answers that paragraph's objection — the columns are the plate's,
        // read through the paint handler's hook (plate_playhead_column_),
        // not the live viewport's. That drag is outside the displayed-basis
        // freeze, so a plate may publish under it: the publication damages
        // the whole area itself, and the next step derives its old column on
        // the basis that then stands — the one the cursor was last painted
        // through. What the cursor's move changes beside its own head and
        // line: the cursor's line appearing on or yielding to a selection
        // stem's exact place (inside this rect — it is this line that is
        // drawn or not; the stem itself reads no cursor); the timestamp and
        // the keys whose face reads the cursor are the chrome's, republished
        // when their bytes move (the TIMESTAMP and KEYS sections,
        // ui_snapshot.cpp).
        if (narrow)
            invalidate_playhead_columns(old_px, plate_playhead_column_());
        else
            invalidate_waveform_area();
    }
    if (playback.is_playing()) playback.resync_predictor();
}

// translate_playhead_to: THE CURSOR FOLLOWS ITS OWN MUSICAL INSTANT INTO A
// REBUILT DOMAIN AND THE CAMERA DOES NOT FOLLOW IT (architect 2026-09-22). The
// reseat above is the same write plus a keep-visible edge-align, and on the
// undo/redo restore that edge-align would be the defect: in target view the
// restore re-lands the playhead after the map swap, and a playhead that stood
// OFFSCREEN would drag the viewport to wherever its instant then paints — a
// camera move with no subject the user asked about, target view only and so
// seemingly random. The restore's camera answers to the markers it restores
// (the visual tail, undo.cpp), and a translation is not a movement, so this
// write moves neither the camera nor the audition (no audition end, the
// reseat's own exemption).
//
// THREE CALLERS (re-derived by grep 2026-12-30), EACH AN ACT WHOSE CAMERA
// ANSWERS TO A RANGE OF MARKERS, NEVER TO THE PLAYHEAD: THE RESTORE'S
// MAP-CHANGE RE-LAND (Undo::reland_playhead_on, undo.cpp — an undo's or a
// redo's, and a Load in Place's and a warp Revert Selection's landing as a
// redo of its entry), the reason
// above; AN EDIT OVER A GROUP, through translate_playhead_on_written_focus
// (above; architect 2026-12-30, A GROUP IS ONE SUBJECT: a scroll toward the
// focus alone would decide the range's camera ahead of it); and A DELETE OF
// TWO MARKERS OR MORE on the warp column in target view
// (GuiWarpMarkersOps::delete_selected_body), the playhead's own instant
// carried across the re-warp under the camera of the places emptied. (The
// flag drags' tow is tow_playhead_to below: the same write under the
// playhead's own narrow damage.)
// The live-domain clamp is the shared ruling (clamp_playhead_to_live_domain);
// the viewport's own domain wall is re-derived through clamp_viewport_start
// because the restore's swap may have shortened the domain under a standing
// viewport — a wall, not a scroll toward the cursor; a re-validation, so it
// keeps the camera's lattice (ViewportLattice::Keep, architect 2026-10-31).
// NO RENDER: the
// restore's tail renders the plate synchronously once for the finished state,
// so this owes only the damage.
void Viewport::translate_playhead_to(int64_t new_sample) {
    if (audio.total_frames() <= 0) return;
    app.playhead_cursor_sample =
        clamp_playhead_to_live_domain(new_sample, app, audio);
    clamp_viewport_start(app, audio, ViewportLattice::Keep);
    // Full waveform-area damage for the no-scroll branch's reason above (the
    // cursor's pixels are plate-registered; rule at playhead_pixel_x).
    invalidate_waveform_area();
    // NO PREDICTOR RESYNC, unlike the reseat: every caller runs with playback
    // stopped (restore_history_entry's head; a group edit's and a delete's
    // own stop), so there is no play in flight to re-anchor.
}

// tow_playhead_to: A FLAG DRAG'S PLAYHEAD TOW (its callers are enumerated at
// its declaration, viewport.h) — THE
// TRANSLATION'S WRITE, the cursor to its new instant and the camera where it
// stands. Argued below for THE MARKER DRAG'S
// (MarkerDragOps::apply_drag_motion, marker_drag.cpp; architect 2026-09-24),
// the other drags' at this block's foot. The cursor rides the dragged flag,
// and a keep-visible edge-align
// there scrolled the viewport under the held hand on a grab whose stem stood
// left of the viewport — a synchronous plate render inside the
// displayed-basis freeze, the basis the gesture reads moving mid-drag. Here
// the playhead may ride offscreen for the drag's life, and the release leaves
// it there with the marker, moving no camera (commit_drag's
// seat_playhead_on_drag_end, architect 2026-12-29). The tow is the ride
// of a movement already taken, not a movement of its own: the press's click
// act landed the playhead (land_playhead_on_marker, the audition's end, and
// the hold's when the press moved the cursor; a press on the marker under
// the playhead leaves the hold to that seat, which
// clears it at every release) and nothing can re-arm either mid-drag
// (on_key's drag-modal statement: no key arrives mid-gesture). The
// viewport's clamp is the translation's own re-validation and a no-op under
// the drag, which moves neither the domain nor the camera.
//
// ITS DAMAGE IS THE PLAYHEAD'S OWN (architect 2026-11-16, the beats: a
// marker drag's frame repaints what moved and nothing else): the playhead's
// narrow rect (playhead_invalidate_rect, main.cpp — the bar's painted reach
// from the surface's first row through the waveform's foot, which holds the
// bar in the lane and the line on the canvas) at the cursor's
// OLD COLUMN AND ITS
// NEW ONE, BOTH ON THE PLATE BASIS (the playheads' damage rule,
// playhead_pixel_x, app_state.h: the cursor's pixels are plate-registered) —
// the old column derived before the write and the new after it, never
// stashed, the way the scanner's advance derives its places (main.cpp's
// pre-paint hook): the plate basis is what paint_playheads and the ruler's
// head draw the cursor through, so the column it answers for the cursor as
// it still stands is the column the last paint put the playhead on. The
// basis is the paint handler's, reached through plate_playhead_column_
// (viewport.h). SOUND UNDER THE MARKER DRAG: the displayed basis is frozen for
// its life (displayed_basis_frozen, app_state.h — no plate is dispatched or
// published and no gesture path reaches a synchronous plate rebuild), and a
// plate that does publish damages the whole area itself. The timestamp,
// which reads the cursor's time, is the chrome's (the TIMESTAMP section,
// ui_snapshot.cpp) and owes the canvas nothing. What else a motion
// changes — the dragged cue, the line's stem tone, the lead-in band — is
// the flag cache's rebuild's, run by the same event (apply_drag_motion; the
// damage at maybe_rebuild_flag_cache's tail). THE KEYS
// whose face reads the cursor are the KEYS section's (ui_snapshot.cpp),
// republished when their bytes move.
// THE WHOLE AREA STAYS where the narrow shape cannot be trusted: the hook
// unwired, or a clamp that did move the camera.
// NO RENDER and NO PREDICTOR RESYNC: the drag's plate does not move, and the
// drag runs with playback stopped (its arming press, with every launch
// swallowed until the release).
// THE TEMPO DRAG'S TOW (architect 2026-12-24): the same write for the same
// reason — the cursor re-landed on the grabbed marker's image under the live
// map at each motion that moved the cent, a translation with no keep-visible
// scroll under a pen that is down. What differs is around it, not in it:
// that drag stands OUTSIDE the displayed-basis freeze and has just kicked
// (TempoDragOps::apply_motion), so the plate DOES move, the kick's own
// damage is the whole area's and covers these columns, the rebuild is the
// kick's to owe, and the clamp here re-validates a camera the kick has
// already settled. THE VALUE DRAG'S TOW IN TARGET VIEW (architect
// 2026-12-25; ValueDragOps::apply_tempo_motion) is that same call in that
// same place, after its kick, onto the PRESSED marker's image, which moves
// only where a reference before the marker takes its definition's duration;
// that caller puts the hold posture out where the cursor moved.
// THE TRIM FLAG'S DRAG'S TOW (GuiInputHandler::apply_trim_flag_drag,
// input_trim.cpp) is the same write onto the bound's landing, outside the
// freeze too: that body damages the whole waveform area for the scrim ahead
// of it, and a plate that publishes damages the area itself.
void Viewport::tow_playhead_to(int64_t new_sample) {
    if (audio.total_frames() <= 0) return;
    if (!plate_playhead_column_) {
        translate_playhead_to(new_sample);
        return;
    }
    const int     old_px     = plate_playhead_column_();
    const int64_t old_vp     = app.viewport_start_sample;
    const int64_t old_origin = app.viewport_lattice_origin;
    const double  old_zoom   = app.zoom_level;
    app.playhead_cursor_sample =
        clamp_playhead_to_live_domain(new_sample, app, audio);
    clamp_viewport_start(app, audio, ViewportLattice::Keep);
    if (app.viewport_start_sample != old_vp ||
        app.viewport_lattice_origin != old_origin ||
        app.zoom_level != old_zoom)
        invalidate_waveform_area();
    else
        invalidate_playhead_columns(old_px, plate_playhead_column_());
}

// Repair the LIVE display-state fields after a total-changing map edit. The
// caller (kick_waveform_sync / the tick backstop) has already reclamped
// zoom/viewport through clamp_viewport_start, so this reads the final geometry.
// In SOURCE view the live total is the source total and never changes, so both
// clamps below are structural no-ops there — no view branch needed. The helper
// is idempotent and cheap (two compares when nothing is out of domain), which is
// what lets a held Up/Down cent step pay nothing per press.
void Viewport::clamp_display_state_to_live_domain() {
    if (audio.total_frames() <= 0) return;

    // PLAYHEAD: keep the resting cursor playhead inside [0, live_total - 1] via
    // the shared chokepoint (clamp_playhead_to_live_domain) — the same ruling
    // every playhead write funnels through. A target-total shrink (e.g. an early
    // slow segment dragged toward 4.00) can strand a parked playhead past the new
    // EOF; this pulls it back to total - 1. On an actual move, damage the
    // waveform area and the timestamp readout the way move_playhead_to's
    // playhead-only branch does — full-area for the same reason stated there
    // (the cursor's pixels are plate-registered and Viewport cannot reach the
    // plate basis; rule at playhead_pixel_x, app_state.h), and rarer still: this
    // fires only when a map edit actually stranded the cursor out of domain.
    // No scanner write: the repair
    // concerns the RESTING cursor only — the scanner is meaningful only while
    // playhead_scanner_active, and every scanner read gates on it (the
    // `? scanner : cursor` ternaries take the cursor this just repaired when the
    // scanner is inactive), while an active scanner is the audio thread's to own;
    // a map edit strands only the cursor.
    const int64_t clamped =
        clamp_playhead_to_live_domain(app.playhead_cursor_sample, app, audio);
    if (clamped != app.playhead_cursor_sample) {
        app.playhead_cursor_sample = clamped;
        invalidate_waveform_area();
    }

    // The TRIM's bounds are SOURCE frames, walled at load and at every
    // gesture, and are not this function's subject.
}

// WHERE ONE ARROW STEP WOULD LAND THE CURSOR — the contract is at the
// declaration (app_state.h); the arithmetic is move_playhead_by_arrow_step's
// own, which reads this for its landing, the Left / Right keys' enabled
// bit (KEYS) reading the same owner. The degenerate cases — no audio, a
// dead sample rate under the millisecond — answer the resting cursor
// itself, so a step there is a no-op and the key greys.
int64_t playhead_arrow_step_landing(const AppState& app, const GuiAudio& audio,
                                    HorizontalArrowStep step) {
    if (audio.total_frames() <= 0) return app.playhead_cursor_sample;
    // The step in frames of the ACTIVE domain, the cursor's own: a
    // millisecond's frames at the piece's rate (millisecond_frames —
    // the two views share the one rate), or a hop's kRs. A dead rate has no
    // millisecond and answers the cursor itself, the act's own no-move.
    int64_t unit_frames = kRs;
    if (step.unit == HorizontalArrowStep::Unit::Milliseconds) {
        if (audio.sample_rate() <= 0) return app.playhead_cursor_sample;
        unit_frames = millisecond_frames(audio.sample_rate());
    }
    // Pre-clamped into the live domain, the clamp move_playhead_to would apply
    // anyway — a landing must be a frame the cursor can occupy, which is what
    // makes the wall compare exact.
    return clamp_playhead_to_live_domain(
        app.playhead_cursor_sample +
            static_cast<int64_t>(step.count) * unit_frames,
        app, audio);
}

void Viewport::move_playhead_by_arrow_step(HorizontalArrowStep step) {
    if (audio.total_frames() <= 0) return;
    // ONE STEP IN THE ACTIVE COLUMN'S UNIT (horizontal_arrow_step,
    // gui_input.h), in pure integer arithmetic on the cursor's own frame —
    // no grid, no map and no rounding: ON THE WARP COLUMN ONE MILLISECOND
    // (architect 2026-11-15, the no-grid arc: "the left-right nudge should be
    // recalibrated to one millisecond left or right ... we would convert 1
    // millisecond to the nearest amount in frames, and that would be the
    // nudge step"; the marker nudge's own unit, position_nudge.h's ONE
    // MILLISECOND A PRESS), millisecond_frames of the active domain
    // whatever the zoom — 44 frames at 44.1 kHz: about a pixel at the working
    // zoom, a fraction of one above it, under two at the deepest — the line
    // painted at its exact place, so every press shows; ON THE PHASE-RESET
    // COLUMN ONE HOP (architect 2026-09-21), exactly kRs target frames. So a
    // step means the same frames whatever the camera, and Right then Left
    // returns the cursor to its frame off the walls. THE WHOLE ARITHMETIC
    // LIVES AT playhead_arrow_step_landing, the Left / Right keys' enabled
    // bit reading the same landing; move_playhead_to still owns the walls and the
    // keep-visible edge-align, which pages the view exactly where a step
    // leaves the cursor off screen (reseat_playhead: followed at the edge
    // where the step carried it there, centered where the step found
    // it off screen, ONE METHOD OF PAGING); a step at a wall
    // still reaches move_playhead_to, whose unconditional audition end is the
    // KEY's to keep (the greyed button forgoes it, the skips' own shape).
    move_playhead_to(playhead_arrow_step_landing(app, audio, step));
}

// Apply a zoom change. The numeric target is derived inside; this helper
// handles the playhead-centered viewport recompute its callers share (`c`
// and the acts that run it).
void Viewport::apply_zoom_change(double new_zoom_level) {
    if (audio.total_frames() <= 0) return;
    // Pre-clamp the requested level to the per-file window so (a) a `c` request
    // at a short file's ceiling is a TRUE no-op (equal after clamp → early
    // return) rather than assign-then-revert, and (b) the centering `visible`
    // below is computed at the FINAL level. clamp_viewport_start re-applies the
    // identical clamp as the chokepoint; this only sharpens the no-op detection
    // and the centering math here.
    new_zoom_level = clamp_zoom_level(app, audio, new_zoom_level);
    if (new_zoom_level == app.zoom_level) return;
    app.camera_flight.animated_write = true;  // THE CAMERA IN FLIGHT's mark

    app.zoom_level = new_zoom_level;

    // Split-playhead: during playback zoom tracks the audio under review
    // (scanner); otherwise tracks the cursor. The scanner is meaningful only
    // while active, so the ternary below takes the cursor at rest. At the
    // effective ceiling the painted span q·w >= total, so
    // clamp_viewport_start's whole-song branch (whole_song_fits_painted_span,
    // main.cpp) parks the start at 0 without any mode test.
    const int64_t target = app.playhead_scanner_active
        ? app.playhead_scanner_sample
        : app.playhead_cursor_sample;
    const int64_t visible = samples_visible(app, audio);
    app.viewport_start_sample = target - visible / 2;
    clamp_viewport_start(app, audio, ViewportLattice::Exact);

    invalidate_waveform_area();
    // NOTHING OF THE TIMESTAMP: a zoom moves the viewport, never the
    // playhead or the scanner, so the timestamp's words (the chrome's
    // TIMESTAMP section) cannot change here — the record for all three zoom
    // appliers.
    // Flags live in the top strip — rect positions change when the viewport
    // scale changes (the selected marker's lane text rides its flag there).
    // The top strip's rows are damaged with the lanes
    // (damage_window_top_rows).
    const GuiRect ts = top_strip_area(app);
    damage_window_top_rows(app, gui, ts.y + ts.h);
    if (playback.is_playing()) playback.resync_predictor();
    // Reaching here means the zoom level changed (early-return above guards
    // the no-op case), so the waveform fingerprint differs. Zoom is a one-shot
    // discrete jump: render the plate synchronously and publish the displayed
    // fingerprint now so the top-strip flags and the playhead column do not
    // jump a frame ahead of the waveform — one sync render per discrete zoom.
    // The render's cost bound is stated once, at waveform_cache.cpp's
    // synchronous-render paragraph (the pyramid's per-column bound, and the
    // magnified plate's expander loop that scales with the source seconds
    // per column).
    kick_waveform_sync();
}

void Viewport::apply_strip_drag_zoom(double new_zoom_level, double anchor_sample,
                                     double anchor_x, bool final,
                                     ViewportLattice lattice) {
    if (audio.total_frames() <= 0) return;

    const bool   level_changed = (new_zoom_level != app.zoom_level);
    app.camera_flight.at_once_write = true;   // THE CAMERA IN FLIGHT's mark
    const int64_t old_vp       = app.viewport_start_sample;
    const int64_t old_origin   = app.viewport_lattice_origin;

    app.zoom_level = new_zoom_level;

    // Place the song anchor at anchor_x: pick the viewport start that paints
    // anchor_sample at that column, at the new level — on the PAINTED grid, the
    // step the columns are drawn at (painter_samples_per_pixel, the
    // sixteenth-frame q), which every caller's anchor was also seated and
    // rebound on, so the pivot stays under its own column rather than
    // drifting by the q-vs-spp residue across the width. It reads the level
    // just assigned, so this is q(new_level); for a pure pan
    // (level unchanged) it reproduces the caller's post-pan viewport exactly,
    // recovered by nearbyint. At the effective ceiling the anchor cannot pin a
    // column (the whole song is visible); clamp_viewport_start's whole-song
    // branch parks the start at 0 and the drag is inert.
    //
    // THE PLACEMENT'S LATTICE IS THE CALLER'S RULE (architect 2026-10-31; the
    // rules at AppState::viewport_lattice_origin). Under EXACT (the gesture's
    // zoom frames and the barrel zoom fling's) the requested start is the
    // rest: its
    // lattice origin is
    // derived from it, so the pivot's frame sits at its held column TO ONE
    // FRAME (the rounding of (k0 + c)·q), not within the half column a
    // frame-0 lattice's snap would leave — a fresh residue every zoom frame,
    // the bubbling peaks measured at the pivot on the tablet the same day.
    // Under KEEP (the gesture's pan frames) the start snaps
    // onto the current origin's lattice, so a pan is a pure index shift
    // there. A rest the walls clamp rests at the wall at origin 0 under
    // both.
    const double spp = painter_samples_per_pixel(app, audio, waveform_area(app));
    app.viewport_start_sample = static_cast<int64_t>(std::nearbyint(
        anchor_sample - anchor_x * spp));
    clamp_viewport_start(app, audio, lattice);
    const bool vp_changed = (app.viewport_start_sample != old_vp ||
                             app.viewport_lattice_origin != old_origin);

    // Mid-gesture true NO-OP: when the post-clamp level AND viewport are both
    // unchanged this frame (a wall-saturated pan or zoom), nothing moves — skip
    // the apply and every invalidation rather than repaint an identical frame.
    // The terminating event (final) always proceeds so the rest state re-anchors
    // the predictor and rebuilds the plate exactly.
    if (!final && !level_changed && !vp_changed) return;

    // THE HOLD GOES OUT AT THE CLAMP ABOVE, NOT HERE (architect
    // 2026-09-23): a camera this applier moves — either axis, the level
    // included — is a camera change at clamp_viewport_start, which puts
    // out the hold (AppState::camera_hold); a pan or a zoom
    // has no exemption here. `level_changed` reports a real move, not a request:
    // the two zooming callers — the
    // touch-nav body (apply_touch_nav_update, the pinch and the one-finger
    // ctrl zoom) and the barrel zoom's fling (step_canvas_scroll, through the
    // drag's own nav_drag_zoom_level) — pre-clamp
    // new_level into the same [effective_min_zoom_level, effective_max_zoom_level]
    // window clamp_viewport_start re-applies, so the pre-assignment compare
    // cannot read a wall-saturated no-op as movement.

    invalidate_waveform_area();
    // Nothing of the timestamp, as at apply_zoom_change.
    // Flags live in the top strip — rect positions change when the viewport
    // scale or start changes (the top strip's rows damaged with the lanes,
    // damage_window_top_rows).
    const GuiRect ts = top_strip_area(app);
    damage_window_top_rows(app, gui, ts.y + ts.h);

    // Rest state (final) re-anchors the playback predictor once, like the
    // continuous pan's release; mid-gesture events do NOT resync (the predictor
    // keeps extrapolating smoothly for the drag's duration). Repaint dispatch:
    // EVERY frame of the drag takes one SYNCHRONOUS full rebuild — the cost
    // any discrete zoom pays, capped at once per pointer frame by
    // the platform's motion coalescing. Level-changed and pan-only frames are
    // one road (2026-07-26), so the drag renders the same way whichever axis
    // moved.
    if (final && playback.is_playing()) playback.resync_predictor();
    kick_waveform_sync();
}

// WOULD THE APPLIER BELOW MOVE THE CAMERA — the contract and the one reader
// are at the declaration (app_state.h).
bool zoom_to_start_would_move(const AppState& a, const GuiAudio& audio,
                              double new_zoom_level, int64_t new_start) {
    if (audio.total_frames() <= 0) return false;
    const double level = clamp_zoom_level(a, audio, new_zoom_level);
    if (std::fabs(level - a.zoom_level) >= 1e-9) return true;
    // The rest under THE APPLIER'S OWN RULE (architect 2026-11-15, the
    // no-grid arc): a landing lands Exact — the start as asked and the origin
    // it derives, or the wall it passed at origin 0 — so a request whose rest
    // is the live camera, start AND origin, moves nothing.
    const ViewportRest rest =
        resting_viewport_start(a, audio, new_start, ViewportLattice::Exact);
    return rest.start != a.viewport_start_sample ||
           rest.lattice_origin != a.viewport_lattice_origin;
}

void Viewport::apply_zoom_to_start(double new_zoom_level, int64_t new_start) {
    // IDEMPOTENT NO-OP (zoom_to_start_would_move, the test's one owner since
    // 2026-10-25): the
    // resting (level, start) this call would produce equals the current
    // viewport, so nothing would move — return before any write, without a
    // repaint. A pan/zoom since the last framing makes them differ and this
    // proceeds to re-frame. The no-piece return is the predicate's.
    if (!zoom_to_start_would_move(app, audio, new_zoom_level, new_start))
        return;
    app.camera_flight.animated_write = true;  // THE CAMERA IN FLIGHT's mark

    // Pre-clamp the requested level to the per-file window. clamp_viewport_start
    // re-applies the identical clamp as the chokepoint.
    new_zoom_level = clamp_zoom_level(app, audio, new_zoom_level);

    // Set the level, then the start EXPLICITLY (the span's left edge, not a
    // playhead recenter), and funnel through the clamp chokepoint: a landing
    // lands Exact.
    app.zoom_level = new_zoom_level;
    app.viewport_start_sample = new_start;
    clamp_viewport_start(app, audio, ViewportLattice::Exact);

    // Past the head's return either the level or the start really moved, so
    // this is a zoom, a pan, or both at once — the span framing
    // (run_span_framing_command: a trim preset's apply and Reset Trim) and
    // the zoom-out-to-fit arm of the group's camera (show_subject_places,
    // input_handler.cpp, whose declaration enumerates its callers)
    // being what reach here.

    invalidate_waveform_area();
    // Nothing of the timestamp, as at apply_zoom_change.
    // Flags live in the top strip — rect positions change with the viewport
    // (the top strip's rows damaged with the lanes,
    // damage_window_top_rows).
    const GuiRect ts = top_strip_area(app);
    damage_window_top_rows(app, gui, ts.y + ts.h);
    if (playback.is_playing()) playback.resync_predictor();
    // A discrete one-shot viewport jump: render the plate synchronously and
    // publish the displayed fingerprint now so the top-strip flags and the
    // playhead column do not jump a frame ahead of the waveform.
    kick_waveform_sync();
}

// THE HOLD DERIVED ON ARRIVAL (architect 2026-09-29; the contract and its one
// caller at the declaration, app_state.h). A tab switch keeps the hold if
// nothing else that would put it out is done, and each tab keeps its own; the
// shape is DERIVED, never stored: on arrival in a tab the bit is armed iff the
// tab rests EXACTLY where `c` would have left it — the working zoom as
// painted, and the camera THE REST OF THE PLAYHEAD'S CENTRING, so the
// playhead paints in precisely the place `c` would put it in (*"the
// hold holds only if it is precisely the same column as the centre"*). A
// grab-pan that rests even one column off it arrives dark.
//
// THE REST IS THE CENTRING'S OWN (architect 2026-11-15, the no-grid arc:
// every landing exact): C = cursor − visible / 2, the start `c` asks for, at
// the lattice origin that start derives (resting_viewport_start under
// ViewportLattice::Exact, the rule `c` lands by) — the live start AND the
// live origin must both equal it. No frame-0 lattice is asked: any origin
// counts, provided it is the centring's.
//
// NEVER AT A WALL (architect 2026-09-29): C is the centring's
// start WITHOUT the wall clamp, and it must lie within
// [0, max_viewport_start_grid] as well as equal the live start. A centring
// whose start falls outside the walls — the playhead within half a window of
// either end — is a CLAMPED one, and answers false whatever the viewport: at a
// wall the clamp makes every rest with the playhead inside that half-window
// look like a centring, so a view parked near either end by any road would
// spuriously earn the hold. A centring that lands EXACTLY on a wall's grid
// point is unclamped and counts. So `c` armed at a wall stands while the view
// stays, but a switch away and back arrives dark there; `c` is the repair.
//
// NO ONE-COLUMN TOLERANCE (architect 2026-09-29): the S/T flip, whose
// anchored start need not be the centring's, derives nothing (*"then just
// remove that"*) and puts the bit out at the chokepoint. A tab parked
// centred while the other tab flips has its start written by the anchor
// (THE ANCHOR, switch_active_audio_view_to): on its playhead's column where
// that playhead is on screen as its restore would show it, which keeps the
// centring's start to the frame where the arriving step is the leaving one
// and no wall moves it; on the painted center where a wall-moving edit from
// the other tab has put it off screen. Where the arriving live start AND
// live lattice origin are not the centring's rest it arrives dark, the
// correct answer for a window that is not centred.
bool hold_derived_on_arrival(const AppState& app, const GuiAudio& audio) {
    const GuiRect area = waveform_area(app);
    if (area.w <= 0 || audio.sample_rate() <= 0) return false;
    const int64_t visible = samples_visible(app, audio);
    if (visible <= 0) return false;
    const double q = painter_samples_per_pixel(app, audio, area);
    if (q <= 0.0) return false;
    // The working zoom AS PAINTED, the landing owner's exact equality
    // (land_subject carries why an exact compare is legitimate).
    if (q != static_cast<double>(audio.working_column())) return false;
    // The centring's start, NOT clamped: outside the walls it is a clamped
    // centring and never arms.
    const int64_t centred =
        centred_viewport_start(app.playhead_cursor_sample, visible);
    if (centred < 0 || centred > max_viewport_start_grid(app, audio))
        return false;
    // The centring's rest, start and origin, under the rule `c` lands by.
    const ViewportRest rest =
        resting_viewport_start(app, audio, centred, ViewportLattice::Exact);
    return app.viewport_start_sample == rest.start &&
           app.viewport_lattice_origin == rest.lattice_origin;
}

void Viewport::center_viewport_on_playhead() {
    if (audio.total_frames() <= 0) return;
    // THE RESTING PLAYHEAD, ALWAYS: every caller centres with playback
    // stopped — the `c` command's live recipe stops on both its arms and the
    // marker jump's Center arm stops ahead of its land, while the `h` view
    // (the command's mode arm and the diff-flag step's Center arm) has no
    // playback at all — so no scanner is live to centre on.
    const int64_t target = app.playhead_cursor_sample;
    const int64_t visible = samples_visible(app, audio);
    const int64_t old_vp = app.viewport_start_sample;
    const int64_t old_origin = app.viewport_lattice_origin;
    app.viewport_start_sample = centred_viewport_start(target, visible);
    app.camera_flight.animated_write = true;  // THE CAMERA IN FLIGHT's mark
    clamp_viewport_start(app, audio, ViewportLattice::Exact);
    if (app.viewport_start_sample != old_vp ||
        app.viewport_lattice_origin != old_origin)
        finish_discrete_viewport_move();
}

// THE DISCRETE MOVE'S TAIL, shared by the four one-shot camera moves that land
// the viewport on a playhead or a span — center_viewport_on_playhead,
// hold_subject_column_after_nudge, center_off_screen_launch and
// land_subject: waveform and top-strip damage (the flags
// move with the viewport), the predictor re-anchored if playing, and the
// synchronous rebuild so the playhead overlay does not lead the waveform by a
// frame. Callers invoke it on their changed path alone.
void Viewport::finish_discrete_viewport_move() {
    invalidate_waveform_area();
    const GuiRect ts = top_strip_area(app);
    damage_window_top_rows(app, gui, ts.y + ts.h);
    if (playback.is_playing()) playback.resync_predictor();
    kick_waveform_sync();
}

uint64_t Viewport::waveform_gain_hash() const {
    return waveform_gain_fingerprint(app);
}

void Viewport::kick_waveform_sync_if_gain_changed(uint64_t prior_hash) {
    if (waveform_gain_hash() == prior_hash) return;
    kick_waveform_sync();
}

// THE LANE'S ROWS AND NOTHING UNDER THEM (architect 2026-12-03, one lane,
// no line at its foot): the waveform begins on the row after the lane's
// last, and a lane-only change owes it nothing — a rect reaching that row
// would expose the canvas and rebuild its whole list (on_redraw).
void Viewport::invalidate_top_strip() {
    const GuiRect ts = top_strip_area(app);
    gui.invalidate_region(ts.x, ts.y, ts.w, ts.h);
}

void Viewport::invalidate_rect(const GuiRect& r) {
    if (r.w <= 0 || r.h <= 0) return;
    gui.invalidate_region(r.x, r.y, r.w, r.h);
}

void Viewport::invalidate_all() {
    gui.invalidate_region(0, 0, app.width, app.height);
}

// THE NUDGE HOLDS ITS SUBJECT'S COLUMN WHILE THE HOLD POSTURE STANDS
// (architect 2026-09-17 for the hold — "I like to see every delta when
// nudging" — and 2026-09-23 for what chooses it). A Left/Right step that MOVED
// SOMETHING calls this on its changed path, AT EVERY ZOOM, when the press's
// camera is NudgeCamera::HoldColumn, and the viewport is placed so the subject
// — the resting cursor the step has just landed — paints at THE EXACT PLACE
// IT HELD BEFORE THE STEP (architect 2026-11-15, the no-grid arc: every
// landing exact — its x, displayed_x_at, not the column that x rounds to),
// held between the waveform's first and last columns' left edges. THE CAMERA IS THE POSTURE'S (nudge_camera, app_state.h, reading
// AppState::camera_hold, which an explicit centring arms): with it dark the
// step never calls this, and the movement owner's own keep-visible edge-align
// follows at the edge what the step carries past it and centers what it finds
// off screen (ONE METHOD OF PAGING, above). So an onscreen subject keeps its
// exact screen place and the waveform slides under it by the nudge's own
// delta, and a subject that was offscreen lands on the edge column on its side
// and stays there on later nudges, the window walking with it. NOTHING
// CENTRES: `c` is the centring act, this only keeps the place the centring
// left.
//
// THE PRIOR PLACE IS A PARAMETER because the landing has already run: the
// movement owner's keep-visible edge-align (reseat_playhead_to) may have
// scrolled the viewport before this body is reached, so the place is taken
// against the viewport the subject painted on before the nudge. It arrives as
// THE PAINTED EXACT x, each caller deriving it on the basis its subject's
// pixels were painted with (architect 2026-09-24, strictly as painted), and
// reduces to a SAMPLE OFFSET at the live step: the x clamped into
// [0, w − 1], times q the painter-quantized spp (painter_samples_per_pixel),
// to the whole frame, that offset clamped into [0, floor((w − 1)·q)] — so
// offset 0 paints the subject at the first column's left edge and the
// upper bound paints column w − 1, never one past it. The new start is new
// subject − offset through clamp_viewport_start under ViewportLattice::Exact,
// which rests it as asked, so the subject paints at the held x to that one
// rounding (none at the working zoom after the first held step: the offset
// is then the whole number of frames the subject stood from the start), and
// whose song-end clamp WINS at the song's two ends:
// there the place cannot be held and the subject walks toward the wall
// instead — accepted. A move that changes nothing (a zero delta) repaints
// nothing. THE WRITE IS A LIVE NAVIGATION WRITE either way: the viewport it
// places is the one the next frame paints.
//
// Every caller has stopped playback before its write, so the cursor is the
// subject. FOUR CALLERS, each on its hold arm:
//   * THE MARKER NUDGE'S COMMIT TAIL (finish_position_nudge,
//     position_nudge.cpp) passes the PAINTED EXACT x — the focused marker's
//     pre-write frame through painted_x_of_source_frame_on_basis over
//     the displayed map and item_viewport_basis, the painted basis, so the
//     place held is the one
//     the marker visibly occupied even while a viewport job (a resize
//     re-clamp, a target-map publish) has moved the live viewport ahead of
//     the pixels (architect 2026-09-24, strictly as painted).
//   * THE WAVEFORM-LANE PLAYHEAD STEP (GuiInputHandler::
//     run_waveform_lane_playhead_step) passes the cursor's exact x before
//     the step on the PLATE basis the cursor pass paints it with
//     (GuiPaintHandler::plate_viewport_basis; cold, the item basis, then the
//     live viewport by its own contract), so a viewport job in flight
//     cannot move the place held ahead of the pixels (architect 2026-09-24,
//     strictly as painted).
//   * THE UNDO / REDO SINGLETON RESTORE UNDER THE HOLD THAT ACTS ON THE
//     MARKER THE PLAYHEAD STOOD ON
//     (Undo::restore_visual_tail, undo.cpp — a Load in Place's landing among
//     it; architect 2026-09-25, and 2026-12-25 for whose marker,
//     Undo::restored_focus_stood), a nudge for the camera's purposes, passes the
//     cursor's PRE-RESTORE frame through displayed_x_at on the ITEM basis
//     (item_viewport_basis, the marker nudge's road — that body does not reach
//     the paint handler's plate basis), both read at the restore's head before
//     any of its writes; it calls this only when the restore moved
//     the cursor, in place of the landing owner's Restore.
//   * THE MARKER DROP'S SEAT (Viewport::seat_playhead_on_drop, above;
//     architect 2026-10-12) calls it when a drop under the hold moved the
//     cursor (the P column's lead-in drop) and the walk the drop lands by did
//     not arm (off the working zoom, a file too short for it; at the
//     working zoom the walk's centering supersedes the held column, architect
//     2026-10-29), passing the exact x the cursor painted at before the drop
//     on the item basis, read before the seat, and then re-arms the bit like
//     the restore.
// Every arrow press reaches the first two
// through the same act bodies, so the hold runs at every step. The write
// below changes the camera, so the chokepoint puts the posture out; the nudge
// keeps it across its whole act at its dispatch (AppState::camera_hold's
// first exemption), which is what makes the next step hold too, and the
// restore and the drop re-arm it after (the second and the third). The P
// column's
// unit is a HOP, so there the held subject slides
// the waveform a hop's width per step. NO VIEW TERM:
// in target view on the warp column the marker lane's nudge is the warp
// (GuiWarpMarkersOps::nudge_governor_tempo), whose tail is the tempo write's
// and never arrives, while the playhead step
// holds there as anywhere. THE ZOOM IS NEVER CHANGED HERE, and every caller
// reaches this body only under the hold, at whatever level the hold stands
// at — the levels it can stand at, the working zoom, a short file's ceiling
// and the one exception of a lengthening target-view map edit, are stated
// once at AppState::camera_hold's "THE HOLD STANDS ONLY AT THE WORKING ZOOM"
// (the drop's seat reaches this body at any of them, Viewport::
// seat_playhead_on_drop). Nothing here assumes the level: q is the live
// step, and the held offset is rounded to the whole frame below.
// THE CAMERA'S MARK (canvas_scroll.h's THE CAMERA IN FLIGHT, WHICH MOVES):
// A HOLD WHOSE SUBJECT IS A MOVING FLAG FLIES (`flies`; architect 2026-12-04,
// of the nudge under the hold: "the regular markers already have a slide
// style motion ... It's the waveform that's sliding behind"): the marker
// nudge's, and the undo / redo singleton restore's where its focus is a flag
// the step moves — the flag stands in its column on the flight's share while
// the picture scrolls under it (render.h's FlagWidthMotions, A MOVE), one
// motion; WHERE THE SUBJECT IS THE PLAYHEAD ALONE (the waveform lane's
// playhead step, the drop's seat, a restore that moved no flag) it never
// slides (THE PLAYHEAD IS THE SLIDER'S HANDLE), and the hold stands at once.
// THE MARK IS READ WHERE THE ACT'S PICTURE IS THE SAME: where the act's map
// moves the picture, the held column's camera rides that blend under either
// mark, and a playhead left on its instant stands in its column while the
// picture moves under it (canvas_scroll.h's THE CAMERA RIDES THE BLEND).
void Viewport::hold_subject_column_after_nudge(double prior_x, bool flies) {
    if (audio.total_frames() <= 0) return;
    const GuiRect area = waveform_area(app);
    const double q = painter_samples_per_pixel(app, audio, area);
    if (q <= 0.0 || area.w <= 0) return;
    // The held place's own offset at the live step, x·q to the whole frame —
    // the start below is rested as asked (Exact), so the subject paints at x
    // to that rounding, 0.5 / q px — and the clamp keeps the last column's
    // offset inside the window.
    const int64_t last_offset = static_cast<int64_t>(
        std::floor(static_cast<double>(area.w - 1) * q));
    const int64_t offset = std::clamp<int64_t>(
        static_cast<int64_t>(std::nearbyint(
            std::clamp(prior_x, 0.0, static_cast<double>(area.w - 1)) * q)),
        0, last_offset);
    const int64_t old_vp = app.viewport_start_sample;
    const int64_t old_origin = app.viewport_lattice_origin;
    app.viewport_start_sample = app.playhead_cursor_sample - offset;
    if (flies)
        app.camera_flight.animated_write = true;  // THE CAMERA IN FLIGHT's mark
    else
        app.camera_flight.at_once_write = true;   // THE CAMERA IN FLIGHT's mark
    // THE HELD COLUMN IS THE LAST WORD over a page the keep-visible made
    // ahead of it: no subject was found off screen for this camera
    // (GuiCameraFlight::found_write).
    app.camera_flight.found_write = false;
    clamp_viewport_start(app, audio, ViewportLattice::Exact);
    if (app.viewport_start_sample != old_vp ||
        app.viewport_lattice_origin != old_origin)
        finish_discrete_viewport_move();
}

// THE LAUNCH FROM AN OFF-SCREEN PLACE IS CENTERED (architect 2026-12-08, of
// playback's camera: "they should just use center
// i think"; the launch's centering among
// WHO CENTERS, the rule at land_subject below): right after
// the one launch body's seed (launch_playback_window) sets the scanner to the
// launch position, a position that paints off screen, on either side, is
// placed at the window's center (centred_viewport_start, rested as asked
// under ViewportLattice::Exact); one on screen moves nothing.
// ONE CALL SITE, the launch body under LaunchCamera::CenterOffScreen, asked
// by the view-end entry and by the A/B audition's bounded
// launch (each of its plays framed by its own `c`, so a no-op by
// construction). THE LAUNCH CALL IS THE CALLER'S WORD (architect 2026-09-18;
// GuiPlaybackLifecycle::LaunchCamera): a launch position is ordinarily on
// screen, and the cases where it is not are named at LaunchCamera
// (under a lit RESTRICT the view-end entry refuses them on a card first),
// while the CAR'S play of
// the trim — the one launch that begins off screen by design — asks for no
// camera, so the camera stays where the user left
// it. NO PLAY MOVES THE CAMERA PAST ITS LAUNCH (architect 2026-12-29).
// OFF SCREEN IS AS PAINTED (architect 2026-09-28, displayed_frame_on_screen,
// warp_frame_map_view.h): the camera counts the half-column before the right
// edge, where the position's column would round to grid point w, as off
// screen, whatever sliver of the line the painter shows there (it paints the
// part of the 4 U stroke inside the area, waveform_line_span). AT THE RIGHT
// WALL the centering settles: a position in the window's last half column
// at the maximum start rounds to w or past it at every viewport the clamp
// allows (ONE METHOD OF PAGING's AT THE RIGHT WALL, above), the write clamps
// back onto the wall, the start compares unchanged and nothing repaints.
//
// ITS WRITE PASSES THE CHOKEPOINT, which puts out the hold, and the HOLD
// posture stays out — no centering of
// a play arms it (architect 2026-09-23). AT ONCE (canvas_scroll.h's THE
// CAMERA IN FLIGHT): the picture stands on the scanner and does not fly.
void Viewport::center_off_screen_launch() {
    // THE CENTERING READS THE BRAIN'S CAMERA: a key's camera in flight
    // outside an act (the A/B audition's bounded launch, run from the tick)
    // is landed first (land_camera_flight_ahead, canvas_scroll.h; inside an
    // act the landing is already seated and this does nothing).
    land_camera_flight_ahead(*this);
    const int64_t visible = samples_visible(app, audio);
    if (visible <= 0) return;
    const GuiRect area = waveform_area(app);
    const double  q = painter_samples_per_pixel(app, audio, area);
    if (q <= 0.0) return;
    const int64_t target = app.playhead_scanner_active
        ? app.playhead_scanner_sample
        : app.playhead_cursor_sample;
    if (!displayed_frame_on_screen(
            static_cast<double>(target),
            static_cast<double>(app.viewport_start_sample), q,
            app.viewport_lattice_origin, area.w)) {
        const int64_t old_vp = app.viewport_start_sample;
        const int64_t old_origin = app.viewport_lattice_origin;
        app.viewport_start_sample = centred_viewport_start(target, visible);
        app.camera_flight.at_once_write = true;   // THE CAMERA IN FLIGHT's mark
        clamp_viewport_start(app, audio, ViewportLattice::Exact);
        // Viewport actually moved — THE CENTERING TAKES THE DISCRETE MOVE'S
        // TAIL, and with it THE SYNCHRONOUS REBUILD (architect 2026-09-02),
        // the same body every user-driven pan/zoom frame takes: under an ASYNC
        // rebuild every surface would paint the OLD viewport until the worker
        // published, the scanner's column outside it and the playhead line
        // VANISHING for a frame or two (main.cpp's pre-paint documents that
        // offscreen scanner as its own fallback case). The synchronous
        // rebuild fits inside a frame and is paid once per move
        // (republish_history_lane_now takes the same road against a flicker,
        // 2026-08-07). The shared tail carries the top-strip damage the move
        // owes, the flags moving with the viewport. A landing that moved the
        // lattice alone (architect 2026-10-31) is a move too.
        if (app.viewport_start_sample != old_vp ||
            app.viewport_lattice_origin != old_origin)
            finish_discrete_viewport_move();
    }
}

// THE LANDING OWNER (architect 2026-09-24): ONE camera for every act that
// walks or restores a subject onto the screen, over an ACTIVE-DOMAIN range
// [lo, hi] (lo == hi for a single marker), its answers chosen by the caller's
// LandingKind. It reads the zoom, and that read is legal because it happens at
// a discrete act — a keystroke does not pop the picture the way a
// zoom-derived picture did during a zoom gesture (the rule at nudge_camera's
// neighbour, app_state.h). THE ZOOM IS NEVER WRITTEN HERE.
//
// WALK — THE WALK CLASS: the Tab walk (Next and Previous Marker, live and
// the `h` view's walk of its items), the marker drop's landing, by its key
// and by the double tap (architect 2026-10-29, the drop lands as Tab does),
// and the two skips' (architect 2026-12-18), always a single frame. ITS
// CAMERA READS THE ZOOM, AND THE WORKING ZOOM IS A CATEGORY OF ITS OWN
// (architect 2026-12-30: "There is a big distinction between working zoom
// and other forms of zoom. Working zoom is where I define horizontal
// placement for the warp markers. ... I consider centering a crucial part of
// my workflow in establishing warp markers. It's the way that I establish
// sanity for example, the distance between a warp marker and the onset of
// the transient. Part of it is visual. And when, for example, placing a
// label reference, I need to make it relative to the label definition. And
// so a working zoom is crucial. And so giving it special rules is not
// antithetical to the overall goal of simplicity and parsimony. It simply
// means a different category, and we apply centering only on that
// category."):
//   * AT THE WORKING ZOOM, AS PAINTED (architect 2026-09-28: the painted
//     step q EQUALS the working column, audio.working_column(); `c`'s level
//     2.0 paints q = column exactly, and a rest a hair either side of it
//     that rounds to the same sixteenth-frame grid point paints the same
//     picture and walks like it) the subject is CENTERED, ON SCREEN OR NOT,
//     in both directions, the centring body's own placement: every landing
//     frames alike, so no half of the screen is skipped. The walls win, and
//     a landing already centered, or held where it stands by the walls,
//     moves nothing. The hold is armed there (THE HOLD POSTURE, below).
//   * AT EVERY OTHER ZOOM, FINER OR COARSER, the walk takes the answer of
//     every act that has a subject (WHO CENTERS, next): an on-screen subject
//     moves NOTHING and one found off screen is CENTERED, in both directions
//     (architect 2026-12-08: "next/prev marker should always center when a
//     marker is offscreen ..."), arming nothing, the cost accepted with it:
//     walking forward, a centered landing leaves the next markers in the
//     right half until one is off screen.
// WHO CENTERS, THE ONE STATEMENT (architect 2026-12-25, 2026-12-28,
// 2026-12-29 and 2026-12-30). The rule's reading: WHAT AN ACT BRINGS ON
// SCREEN IS CENTERED; WHAT IT CARRIES PAST AN EDGE IS FOLLOWED AT THAT EDGE;
// A GROUP RESTORED THAT CANNOT FIT TAKES THE FRAMER'S ZOOM-OUT, with its
// margins; AND, OF THIS OWNER'S ANSWERS, THE WALK'S AT THE WORKING ZOOM
// ALONE CENTERS A LANDING THAT ALREADY STANDS ON SCREEN (WALK, above). WHY: he
// works at the center of the screen (architect 2026-12-29: "I have poor
// eyesight, so I tend to turn the zoom up"). The cameras that center:
// THE WALK'S LANDING — Next and Previous Marker, the skips, the drop — at
// the working zoom on screen or not, and at every other zoom where it is
// found off screen, as above (architect 2026-12-25: "next,
// previous, the
// skips, and drop are all ways of traveling to a marker and singling it out
// in working view, working zoom ... Keep centering."); THE EDITS' AND THE
// PLAYHEAD'S OWN MOVES' KEEP-VISIBLE where the act found its one subject off
// screen, at every zoom (architect 2026-12-29; ONE METHOD OF PAGING, above,
// which owns the carried case too); THE RESTORE, next,
// centered where it is not wholly on screen (architect 2026-12-28); THE
// CENTERING ACTS (bare `c` and the acts that run it, this owner's NOT READERS
// below); and PLAYBACK'S ONE CAMERA, a launch from an off-screen place
// (architect 2026-12-08: "they should just use center i think";
// center_off_screen_launch).
// EVERY ACT THAT HAS A SUBJECT BRINGS IT ON SCREEN CENTERED, AND A GROUP IS
// ONE SUBJECT (architect 2026-12-30: "Couldn't we just make a simpler rule
// that everything centers the subject also? ... centering is subject based.
// It's based on the subject. The 3 switches don't have a subject. The whole
// window is its subject, the whole viewport."). So the RESTORE's answer,
// next, is also the camera of AN EDIT OVER A GROUP (Disable, Toggle Inherit,
// the tempo step, the label paste, the tie toggle, wherever one writes two
// markers or more: their range), of A DELETE (the places it emptied, one or
// several, in both audio views and on both columns) and of AN UNDO'S OR A
// REDO'S STEP THAT TAKES MARKERS OUT AND SELECTS NONE (the places they
// left), each through the group's one camera body (show_subject_places,
// input_handler.h, whose declaration enumerates its callers); and of THE
// TWO OPENS BY A KEY, Edit's and BPM Iterations', over the one marker each
// lands the playhead on (ITS READERS, below). An act whose
// subject is the whole window or the whole piece moves nothing: the three
// switches, the Grid Iterations lamp, the history view's walk, Flatten, a
// project's open.
// RESTORE — undo / redo, a singleton (lo == hi) or a group's [earliest,
// latest], a Load in Place's landing among them, and the phase-reset pastes'
// changed set (architect 2026-11-17); EVERY RESTORE ONE RULE (architect
// 2026-12-28, on his glass: "paging in just 5% from the edge on an undo is
// not convenient because I end up having to drag the marker to the center of
// the page to look at it anyways ... undo redo is often a way to bring
// something into the page that's from off screen. If it's currently on the
// page, I guess we should still not move the viewport ... the framing rule
// should stay with the 5% edge if a zoom out is needed."; and of the
// singleton, the group and the landings that share this body: "a return to
// the way things were, right? If so, agree. I think that was better."). ITS
// PLACEMENT IS THE WALK'S; it differs from the walk in two things: it moves
// nothing that stands wholly on screen at the working zoom either, and it
// never arms the hold (below):
//   * WHOLLY ON SCREEN (lo and hi each painted in the columns [0, w) of
//     the live viewport, displayed_frame_on_screen — the walk's on-screen
//     test is the same one): NOTHING MOVES, at every zoom;
//   * CANNOT FIT: the range's MARGINED WINDOW (edge_margined_window_frames,
//     app_state.h: the span plus at most the edge margin of empty space a
//     side, a side on the song's wall showing what exists there; architect
//     2026-11-21) exceeds the PAINTED window at the live zoom
//     (samples_visible, W·q on the sixteenth-frame grid to the nearest
//     frame — the span the centering below places the subject in and the
//     geometry fit_zoom_level solves in) — the very window the span
//     framer's margin arm (frame_span_into_view, input_handler.cpp) fits,
//     over the same live domain (live_total_frames, both sides). One
//     geometry on both sides guarantees the caller's zoom-out never zooms
//     in: a refused range's margined window V exceeds W·q = W·n/16 less at
//     most half a frame, so 16·V / W exceeds n − 8 / W and the framer's fit
//     ceil(16·V / W) takes at least n sixteenths (n + 1 but where V lies
//     within that half frame), never under the live level's q; and an
//     accepted range, centered and rested by the walls, shows on
//     each side the margin that side can show (the edge margin of
//     the live window, or all there is to the wall — where the wall is the
//     song's end, that may be nothing, and an end in the window's last half
//     column at the maximum start then rounds to the grid point w or past
//     it: AT THE RIGHT WALL, below), short by one painted column at most, to
//     the frame: the centering halves in whole frames (a fraction of a frame
//     off one side), and the right wall's maximum start is rounded up to a
//     column (max_viewport_start_grid_at_level), so a centering at that wall
//     can rest that far right of where the fit test's continuous window puts
//     it, the left side showing that much less.
//     RETURNS FALSE HAVING
//     WRITTEN NOTHING: the zoom-out fit is the caller's, the span framer's
//     margin arm, which centers the span it fits;
//   * NOT WHOLLY ON SCREEN AND FITS: CENTERED ON ITS MIDPOINT, AT EVERY
//     ZOOM, coarse included (centred_viewport_start, the walk's own
//     placement).
// THE HOLD POSTURE (AppState::camera_hold) IS ARMED, OF THIS OWNER'S ANSWERS,
// BY THE WALK AT THE WORKING ZOOM ALONE (architect 2026-09-24; 2026-12-08;
// kept 2026-12-29), AS PAINTED (WALK's first arm, above),
// after the chokepoint — a walked marker centred at the working zoom is
// expected to hold its column, and it arms even where a wall keeps it off
// the centre. THE WALK'S CENTERING OFF THE WORKING ZOOM ARMS NOTHING, as the
// restore's and the keep-visible's (reseat_playhead) arm nothing at any zoom
// (architect 2026-12-08, 2026-12-29). Since the walk arms only at
// the working zoom, every other act that arms (the explicit centring acts, the
// SET list at AppState::camera_hold) writes that zoom, and
// the tab switch's arrival derivation (hold_derived_on_arrival above,
// architect 2026-09-29) arms only at the working zoom as painted, while every zoom
// write that moves the level changes the camera at the chokepoint and puts
// the bit out, THE HOLD STANDS ONLY AT THE WORKING ZOOM (architect
// 2026-09-28; the one exception, a target-view map edit under a short file's
// level, is stated at AppState::camera_hold). THE RESTORE NEVER ARMS (its
// singleton's centering included) and never clears on its own: its centering
// of an off-screen subject clears the bit at the chokepoint like any camera move,
// and its no-move answer leaves it as it stands. (The singleton restore reaches this
// owner with the hold dark, or having crossed the tab or the audio view —
// the tab switch having derived the bit on arrival, the S/T switch having put
// it out (architect 2026-09-29) —, or landing on another marker than the one
// the playhead stood on, the bit as the land left it — out where it moved
// the cursor, kept where that marker's image is the sample the playhead
// held (architect 2026-12-25, AppState::camera_hold). Under a hold in the
// view it
// started in, restoring that very marker, it takes the nudge's
// hold_subject_column_after_nudge instead and re-arms the bit itself after
// that body, as the nudge's dispatch keeps it — the restore's own act, not
// this owner's — save where the step left that marker's row as it was (a
// target-view nudge's or a tempo drag's entry), which asks this owner's
// Restore and then re-arms the bit (architect 2026-12-24). The group body,
// land_and_frame_active_markers, puts the bit out before it asks, over the
// restored markers and the places emptied beside them. A restore
// that selects no marker asks this owner of the places it emptied, the
// bit as its tail left it, and reaches it not at all where it emptied none
// (architect 2026-12-30). All at undo.cpp,
// architect 2026-09-25.) AN EDIT OVER A GROUP AND A DELETE ask it with the
// bit as their own re-land left it (reland_written_group; the deletes'
// tails). WHY: an automatic arm on arrival at
// the centre would freeze the viewport under a run of nudges that happened to
// reach the middle; `c` then nudging means "I'm looking for a place to drop a
// marker" and wants the hold, `c` then panning means "I want the working zoom
// but my own viewport" and the pan clears it (no lamp shows which posture
// stands, architect 2026-10-05: AppState::camera_hold). (A tab
// switch is the one arrival that derives it, being a discrete arrival at a
// tab the user last left, not a run of nudges; architect 2026-09-29,
// hold_derived_on_arrival.) A walk's centering off the working zoom passes
// the chokepoint, which puts a standing hold out as at any camera move; its
// no-move answer there (a landing on screen, or one the walls hold where it
// stands) and the restore's leave the posture as it stands. Degenerate
// geometry (no
// strip width, no sample rate, nothing visible) writes nothing and answers true. clamp_viewport_start
// owns the song's two ends and RESTS THE START AS ASKED (ViewportLattice::
// Exact, architect 2026-11-15, the no-grid arc: the centered midpoint stands
// at the window's exact middle, to the start's whole frame); the changed path
// takes the discrete move's tail. AT THE RIGHT WALL (ONE METHOD OF PAGING's
// AT THE RIGHT WALL, above, the one statement) a subject in the window's
// last half column at the maximum start never counts as on screen at any
// viewport the clamp allows; its landing clamps onto the wall, and once the
// camera rests there the start compares unchanged and nothing repaints. SO
// NEITHER ANSWER PROMISES THAT ITS SUBJECT THEN TESTS ON SCREEN: a walked or
// restored marker there (one authored at a finer zoom, the song's last
// frames) stays off screen to this test after its landing, its line's left
// part painted at the edge.
//
// RULED OUT, never to be re-proposed (architect 2026-09-24):
//   * FOR THE WALK, ANY CAMERA BUT ITS CENTERING — least movement (it
//     "sounds good but it actually doesn't feel good in practice"), or a
//     page-in that lands its subject the edge margin in from an edge
//     (architect 2026-12-25: "next, previous, skips, and drop. Keep
//     centering.");
//   * THE WALK CENTERING A LANDING THAT STANDS ON SCREEN OFF THE WORKING
//     ZOOM (architect 2026-12-30: "The rule that centering only applies at
//     working zoom to these ... I believe that rule worked quite well.");
//   * A PAGE-IN FOR A RESTORE, of a singleton or of a range (architect
//     2026-12-28, tried on his glass: his finding at RESTORE, above);
//   * A PAGE-IN THE MARGIN'S WIDTH FOR WHAT AN EDIT FINDS OFF SCREEN
//     (architect 2026-12-29: "things should just be centered when I'm
//     working with, especially an individual marker that's off screen"; the
//     margin is the framer's, for "group actions that need the zoom or need
//     to be brought onto screen");
//   * AN AUDIO-VIEW FORK of the walk's camera: the walk frames alike in both
//     audio views.
//   * AN EDIT'S CENTERING, OR A RESTORE'S (an undo's or a redo's landing),
//     ARMING THE HOLD (architect 2026-09-24; 2026-12-29: "Usually to get the
//     hold bit I deliberately press C"): only the walk and the explicit
//     centring acts (the SET list at AppState::camera_hold) arm it, for the
//     WHY above, a run of nudges.
//   * THE WALK ARMING OFF THE WORKING ZOOM (architect 2026-12-08 and
//     2026-12-29: "Because it's finer than working, the [hold] bit also
//     doesn't apply."): off it the walk centers only a landing found off
//     screen, so an arm would come and go by where the next marker happened
//     to stand; the hold stands only at the working zoom (architect
//     2026-09-28).
//
// ITS READERS:
//   * WALK: jump_playhead_to_focused_marker's MarkerLandingFrame::Land arm
//     (input_handler.cpp — bare Tab / Shift+Tab through
//     cycle_marker_focus), cycle_history_diff_flag_focus's Land arm
//     (input_key_dispatch.cpp — the `h` view's Tab), and the marker drop's
//     seat (seat_playhead_on_drop, above — every drop body, architect
//     2026-10-29), and the skip's seat (seat_playhead_on_skip, above — Go to
//     Start and Go to End, tap and hold, live and in the `h` view, architect
//     2026-12-18); each lands the cursor it has just seated (lo == hi), so
//     the verdict is dropped;
//   * RESTORE: the restore's visual tail's singleton arm
//     (Undo::restore_visual_tail, undo.cpp: an undo's, a redo's and a Load
//     in Place's) on the cursor just landed, WITH THE HOLD DARK, ACROSS A
//     TAB OR AUDIO-VIEW SWITCH, OR ON ANOTHER MARKER THAN THE ONE THE
//     PLAYHEAD STOOD ON
//     (otherwise the arm holds the column instead, 2026-09-25; a crossed
//     restore never does, 2026-09-29), and THE GROUP'S CAMERA BODY
//     show_subject_places (input_handler.cpp) on its places' [earliest,
//     latest] extent — THE ONE CALLER THAT CAN MEET THE FALSE VERDICT, which
//     runs the span framer's margin arm on it. Its callers are enumerated at
//     its declaration (input_handler.h): a restored group and the
//     phase-reset pastes' changed set, one member included (architect
//     2026-11-17; land_and_frame_active_markers), and, architect 2026-12-30,
//     an edit over a group, a delete's emptied places and those of a
//     restore's step that selects none. AND THE TWO OPENS BY A KEY
//     (architect 2026-12-30), each on the cursor its land has just seated,
//     the verdict dropped: Edit's, of the flag's editor and of a bound
//     cell's (GuiFlagEditor::center_opened_marker, flag_editor.cpp), and
//     BPM Iterations' (handle_mode_keys' BPM arm, input_key_dispatch.cpp),
//     both standing at once under the surface they open.
// NOT READERS, by ruling: bare `c`, the paired marches (each step running
// `c`'s act, 2026-09-26), Ctrl+J and the A/B audition (its three
// centrings `c`'s act too, 2026-09-29), which
// centre unconditionally (center_viewport_on_playhead after the working
// zoom); playback's camera (the
// launch's centering, center_off_screen_launch, which reads the
// scanner); the nudge's
// cameras.
bool Viewport::land_subject(int64_t lo, int64_t hi, LandingKind kind) {
    if (hi < lo) std::swap(lo, hi);   // defensive; the callers pass in order
    const int     W  = waveform_area(app).w;
    const int     sr = audio.sample_rate();
    const int64_t visible = samples_visible(app, audio);
    if (W <= 0 || sr <= 0 || visible <= 0) return true;
    const double q = painter_samples_per_pixel(app, audio, waveform_area(app));
    if (q <= 0.0) return true;
    // On screen AS PAINTED, both ends (displayed_frame_on_screen): the
    // Restore's term at every zoom, the Walk's off the working zoom.
    const double vp = static_cast<double>(app.viewport_start_sample);
    const bool on_screen =
        displayed_frame_on_screen(static_cast<double>(lo), vp, q,
                                  app.viewport_lattice_origin, W) &&
        displayed_frame_on_screen(static_cast<double>(hi), vp, q,
                                  app.viewport_lattice_origin, W);
    // The working-zoom read, inline by ruling: the walk's one zoom term, for
    // its on-screen landing and for the hold's arm. AS
    // PAINTED, q against the working column, not the level against 2.0: a
    // rest a hair either side of level 2 (spp under a 1/32 frame from the
    // column, over or under) paints the working picture exactly and walks
    // like it. AN EXACT EQUALITY IS
    // LEGITIMATE HERE: q is on the sixteenth-frame grid (n/16, exact in a
    // double) and the column is whole frames, so the painted working picture
    // compares equal and every other picture, finer or coarser, does not.
    const bool at_working = q == static_cast<double>(audio.working_column());
    switch (kind) {
        case LandingKind::Walk:
            // Off the working zoom a landing on screen stands where it is,
            // the hold as it stood (WALK, above).
            if (!at_working && on_screen) return true;
            break;
        case LandingKind::Restore:
            if (on_screen) return true;
            break;
    }
    if (edge_margined_window_frames(lo, hi, live_total_frames(app, audio)) >
        static_cast<double>(visible))
        return false;
    const int64_t old_vp = app.viewport_start_sample;
    const int64_t old_origin = app.viewport_lattice_origin;
    app.viewport_start_sample =
        centred_viewport_start(lo + (hi - lo) / 2, visible);
    app.camera_flight.animated_write = true;  // THE CAMERA IN FLIGHT's mark
    clamp_viewport_start(app, audio, ViewportLattice::Exact);
    if (kind == LandingKind::Walk && at_working) app.camera_hold = true;
    if (app.viewport_start_sample != old_vp ||
        app.viewport_lattice_origin != old_origin)
        finish_discrete_viewport_move();
    return true;
}
