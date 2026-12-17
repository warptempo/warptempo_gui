#include "active_views.h"

#include "input_handler.h"   // auto_select_marker_at_playhead

// Active-views management cluster: the W/P marker-view, A/B tab-view, and
// S/T audio-view switches plus the live/slot view-state sync, reaching
// selection, viewport, and playback_lifecycle through the struct's
// reference members (clamp_viewport_start is a free function declared in
// app_state.h).

// Boundary sync points for the live/slot view-state cache. The live
// AppState view fields (viewport / zoom / playhead) are the
// working copy; the per-view slots are synced only here. The live fields
// are pushed into the active slot on a tab switch (pre-flip) and Ctrl+S
// (pre-write) via refresh_active_tab_view_from_app, and the destination
// slot is restored into the live fields on switch. During normal editing
// only the live fields move and the backing slot is intentionally stale
// until the next boundary. THE SELECTION IS NOT PART OF THIS: it is never
// parked (the rule is at ViewState, app_state.h) — a column or tab switch
// CLEARS it and re-acquires by coincidence at the entry. NOR IS THE HOLD
// POSTURE (AppState::camera_hold): it is stored per project alone, and the
// tab switch derives it afresh from the entering slot at its tail
// (hold_derived_on_arrival, architect 2026-09-29).

// Overwrite the active tab's snapshot with the live AppState viewport /
// zoom / playhead. Shared by the tab switch (pre-flip) and Ctrl+S (pre-write)
// so "remembered spot" semantics stay consistent between the two paths.
void GuiActiveViews::refresh_active_tab_view_from_app() {
    // THE STASH PARKS THE BRAIN'S CAMERA: a key's camera in flight outside an
    // act (the A/B audition's switch-back, run from the tick) is landed first,
    // so the tab keeps the landing, never a frame of
    // the flight (land_camera_flight_ahead, canvas_scroll.h; inside an act the
    // landing is already seated and this does nothing).
    land_camera_flight_ahead(viewport);
    ViewState& t = (app.active_tab_view == 'B') ? app.tab_b : app.tab_a;
    t.viewport_start_sample = app.viewport_start_sample;
    // The camera's lattice origin parks beside its start, with the start and
    // the level it speaks for (ViewState's own comment): the pull rests the
    // start on it while the slot still holds both.
    t.viewport_lattice_origin = app.viewport_lattice_origin;
    t.lattice_parked_start    = app.viewport_start_sample;
    t.lattice_parked_zoom     = app.zoom_level;
    t.zoom_level            = app.zoom_level;
    t.playhead_cursor_sample       = app.playhead_cursor_sample;
    // Lockstep with switch_active_tab_view_to's pull block: adding a per-tab
    // live-mirror field means updating this push, that pull, and ViewState.
    // NOT EVERY ViewState MEMBER IS MIRRORED and the absent ones are not
    // omissions: read_only is read and written
    // IN PLACE through active_view_state(app), so it needs no boundary sync and
    // must not be given one.
    t.trim                = app.trim;
}

// Set the active marker column — 'W' (warp) or 'P' (phase reset) — and
// CLEAR THE SELECTION: a COLUMN switch clears (the scope rule, architect
// 2026-07-29 — the columns hold different markers, so an index set means
// nothing after the flip, and clearing is what returns the bare arrows to the
// waveform lane instead of leaving an invisible authoring mode armed). Nothing
// is parked and nothing is restored.
// Visible state (viewport / zoom / playhead) is genuinely unaffected here (A
// VIEW SWITCH NEVER MOVES THE PLAYHEAD, the rule at
// GuiInputHandler::switch_active_audio_view_to) — with
// the selection emptied this helper owes the marker lane no land at all. ITS
// CALLERS OWN WHAT HAPPENS NEXT, and this is their inventory:
// select_active_markers_view (the column entry, below) runs the coincidence
// auto-select; the phase-reset paste's landing (land_paste_in_phase_reset_view,
// phase_reset_propagate.cpp: the W column to the P column of the audio view
// the paste stands in) writes its OWN selection and lands on that; the
// undo restore (undo.cpp) writes the entry's column tag with its data already
// installed; and the crossing Shift+S into the P column of the audio view it
// is pressed in (input_handler.cpp) lands its own drop after the clear
// (four callers; the S/T audio switch is not one). Where a caller's act
// ends with nothing selected (the paste's empty arm, a refused drop) the
// act's end seats the marker on the playhead (GuiInputHandler::
// settle_selection_on_playhead, architect 2026-12-17).
// The clear runs BEFORE the mode flip so clear_selection's stem/overlay damage
// resolves against the LEAVING column's painted pixels — damage follows the
// basis of the pixels it erases. Caller decides what further invalidations to
// run; the only damage this helper owns is the one a SEATED PINCH's clear owes
// (below), which is why it holds the viewport reference at all.
//
// BOTH COLUMNS PAIR WITH BOTH AUDIO VIEWS (architect 2026-10-12: S+P
// returns, the phase-reset column AUTHORING in source view for transcription
// — the resets laid down over the steady source waveform in the pattern the
// warp markers show, fine-tuned later in T+P), so this writer takes no
// audio-view term. An unknown letter is refused, writing nothing, clearing
// nothing, silently.
void GuiActiveViews::switch_active_markers_view_to(char target_mode) {
    if (target_mode == app.active_markers_view) return;
    if (target_mode != 'W' && target_mode != 'P') return;
    // THE CORNERS' SEAT (render.h's FlagCornerMorphs): the entered column's
    // flags come onto the lane in their state, the selection its entry's,
    // so every flag's corners land at once this frame, and every flag
    // entering, exiting or resizing with them and the lane's motion of a
    // switch before (FlagWidthMotions); a road that moves the flags asks
    // its own motion after this write (THE COLUMN'S SWITCH, ask_flag_lane).
    app.flag_corners.seat_all();
    app.flag_widths.land_all();
    selection.clear_selection();
    // THE SEATED PINCH'S ANCHOR DIES ON THE W/P WRITE, and it is written HERE —
    // at the writer — rather than in the column entry below: the entry is not
    // this helper's only caller, and the others reach it DIRECT and inherit nothing
    // it spells (the undo restore's column tag, the phase-reset paste's
    // landing tail and the Shift+S crossing's drop from the warp column all call this,
    // each writing its own selection or landing its own act after the clear —
    // the inventory is at the head of this function; grep the name for the
    // live list). Below the same-mode early return, so a
    // switch that never happened clears nothing. This is the FRESH-GRIP half
    // of the rule — the flip moves neither domain nor viewport, so the held
    // frame stays arithmetically valid and the cost is a re-seat at the
    // centroid on the next two-finger frame. The membership, the derivation
    // and the correctness / fresh-grip split are at clear_touch_zoom_seat's
    // declaration (input_handler.h).
    clear_touch_zoom_seat(app, viewport);
    app.active_markers_view = target_mode;
}

// THE A/B TAB SWITCH (the tab pair's bare 5 / 6, architect 2026-11-24, and
// every other road that changes the tab) switches navigational tabs. Stops
// playback (deactivating the
// scanner; the cursor is untouched either way), saves current
// viewport/zoom/playhead to the leaving tab, restores the target tab. Does
// not mark the document dirty.
//
// This is the AUTHORING tab switch: it swaps the live view fields WITH the
// per-tab slots (app.tab_a / app.tab_b).
// IT IS AT ONCE AND STARTS NO SLIDE: the canvas column's slide to the tab
// entered is presentation, asked after it returns by every caller whose
// switch slides (canvas_scroll.h's THE SLIDE, WHICH SWITCHES SLIDE, the
// list).
void GuiActiveViews::switch_active_tab_view_to(char target_tab) {
    // THE GESTURE STOP, through its one owner. This is a
    // cursor-committing handler, exactly the caller class named at
    // stop_playback_if_playing, and its guard is the RIGHT one: a
    // narrower `playback.is_playing()` test misses the sub-tick window in which
    // audio has reached its natural end but the scanner is still ACTIVE (the
    // tick deactivates it, and a tab switch dispatched before that tick would
    // carry the stopped scanner into the entering tab — the synchronous kick at
    // the tail can paint it there for one frame). The helper handles
    // !is_playing() && scanner_active and early-returns when there is nothing to
    // do, so the call stays refusal-shaped.
    // It does not touch the cursor — that is the Space-launch position and was
    // never moved during playback — so the leaving tab's snapshot below captures
    // it exactly (both stop edges run this one call: the one-stop-body
    // ruling, 2026-07-30). Its canvas damage is
    // redundant here either way: the kick_waveform_sync at the tail damages
    // the window-top rect through the waveform's bottom on
    // invalidate_waveform_area's road (damage_window_top_rows, viewport.h),
    // which holds the scanner's own rect the stop declares.
    playback_lifecycle.stop_playback_if_playing();
    // The ENTERING tab has a trim of its own, so a switch puts nothing away
    // (architect 2026-08-19). The SEATED PINCH's anchor IS cleared here,
    // this function being the A/B WRITER and so a member of that rule in its
    // own right — a stale song
    // frame across the switch (moved onto the
    // writers; the argument, the whole membership and the
    // do-not-do-this note are at clear_touch_zoom_seat's declaration,
    // input_handler.h): the entering tab restores another slot entirely, so a
    // pinch held across the switch would resume about a point the fingers never
    // grabbed — the FRESH-GRIP half of the rule, the held frame staying
    // arithmetically valid. Its next two-finger frame seats afresh.
    clear_touch_zoom_seat(app, viewport);
    // A TAB SWITCH CLEARS THE SELECTION (the scope rule, architect 2026-07-29 —
    // a column or tab switch clears; only the `t` audio-view switch carries).
    // Nothing is stashed and nothing is restored: the tab's remembered spot is
    // its VALUE-shaped slot alone (viewport / zoom / playhead / trim /
    // read_only), and the entry re-acquires a selection by coincidence at the
    // tail — and the hold posture likewise, derived from the entering slot at
    // the tail (hold_derived_on_arrival, architect 2026-09-29). Placed HERE,
    // before the slot flips, so clear_selection's
    // stem/overlay/playhead-column damage resolves against the LEAVING tab's
    // basis — the basis of the pixels it erases.
    // THE CORNERS' SEAT (render.h's FlagCornerMorphs): the entered tab's
    // flags come onto the lane in their state, the selection its entry's,
    // so every flag's corners land at once this frame, and every flag
    // entering, exiting or resizing with them (FlagWidthMotions).
    app.flag_corners.seat_all();
    app.flag_widths.land_all();
    selection.clear_selection();
    this->refresh_active_tab_view_from_app();
    app.active_tab_view = target_tab;
    const ViewState& target = (app.active_tab_view == 'A') ? app.tab_a : app.tab_b;
    app.viewport_start_sample = target.viewport_start_sample;
    app.zoom_level            = target.zoom_level;
    // Clamp the restored playhead through the shared live-domain chokepoint
    // (clamp_playhead_to_live_domain, app_state.h) before it goes live: the
    // parked tab's stored cursor can be stale against a CHANGED live domain —
    // marker or scale edits made in target view move the target total between tab
    // switches, and the S/T re-express only translates the values it sees at
    // toggle time. In the common case — both tabs share the one global
    // domain and every stash boundary captures an in-domain live value —
    // the stored value is already in [0, total - 1] and the clamp is a no-op.
    // THE STORED CURSOR IS HONORED VERBATIM: the tabs' "remembered spot"
    // contract holds with no exception (no selection is parked to land on),
    // and with it A VIEW SWITCH NEVER MOVES THE PLAYHEAD (the rule at
    // GuiInputHandler::switch_active_audio_view_to): each tab's playhead is
    // its own, parked and brought back where that tab left it.
    // The one land the tab switch performs is the coincidence auto-select's, and
    // that one writes back the value already here.
    app.playhead_cursor_sample       = clamp_playhead_to_live_domain(
        target.playhead_cursor_sample, app, audio);
    // Lockstep with refresh_active_tab_view_from_app's push block: adding a
    // per-tab live-mirror field means updating that push, this pull, and
    // ViewState.
    app.trim                = target.trim;
    // THE PARKED CAMERA COMES BACK ON ITS OWN LATTICE: the level was written
    // above, so the parked origin is judged at the parked step
    // (resting_parked_viewport_start, main.cpp); a slot whose start or level
    // another writer has written since it was parked comes back as the Exact
    // landing that write is (ViewState's parked pair).
    if (target.lattice_parked_start == target.viewport_start_sample &&
        target.lattice_parked_zoom == target.zoom_level)
        clamp_viewport_start_parked(app, audio,
                                    target.viewport_lattice_origin);
    else
        clamp_viewport_start(app, audio, ViewportLattice::Exact);
    // COINCIDENCE AUTO-SELECT, the tab entry's own, MID-ACT (the rule, the
    // formula and the call-site inventory live at
    // auto_select_marker_at_playhead, input_pointer.cpp / input_handler.h).
    // IT RUNS HERE RATHER THAN AT THE ACT'S END'S SEAT (architect
    // 2026-12-17) because the switch's own callers read the focus it seats
    // before their act ends: the walk keys' paired marches step from it
    // (input_key_dispatch.cpp) and their refusal predicts it
    // (march_refusing_tab, app_state.h), and the A / B audition's Center
    // lands on it (apply_working_zoom); the hold's derivation below reads
    // the settled playhead after it. The seat at the act's end then finds a
    // selection standing, or none to find.
    // PLACED HERE by domain validity: after the playhead, trim, viewport and zoom
    // of the entering tab are all live, so the scan's land-formula conversion
    // reads the ENTERING tab's state. Its single-select damage is mid-flight
    // narrow damage that the kick below covers.
    auto_select_marker_at_playhead(app, audio, selection, viewport);
    // THE HISTORY VIEW'S OWN FOCUS CLEARS ON THIS SWITCH (architect
    // 2026-12-07, "the history view takes the coincidence into account"), the
    // A/B half of the rule the two view axes carry at their own chokepoints
    // (the contract and the full clearer list are at AppState::HistoryMode::
    // focus): the view's list is unchanged across a tab switch, but the
    // playhead just took the entered tab's parked place, which the item the
    // view focused need not stand on, so the view's selection goes as the
    // page's does above, and the view's re-acquires by coincidence at the
    // switch's one road in the view (handle_tab_switch_keys, through
    // auto_select_history_item_at_playhead). Through the ONE clearer, the set
    // with the focus; a no-op with the mode down, the pair resting empty
    // there. Before the kick below, whose rebuild lays the lane with it.
    clear_history_mode_focus(app.history_mode);
    // THE HOLD DERIVED ON ARRIVAL (architect 2026-09-29), the hold's twin of
    // the auto-select above: clamp_viewport_start has just put the bit out
    // (a tab switch is always a changed camera), and the entering tab arrives
    // with the hold its picture says — armed iff it rests at the working zoom
    // EXACTLY on the grid point `c` would centre its playhead at, that
    // centring clear of both walls (the rule at hold_derived_on_arrival,
    // app_state.h; the one arrival that derives it — the S/T flip derives
    // nothing). Read here, after the auto-select,
    // whose reseat writes the cursor it already holds, so the derivation
    // reads the settled camera and playhead. An assignment, not an arm: the
    // bit is the derivation. Every road through this switch inherits it; the
    // roads that then move the playhead or the camera put it out through the
    // usual owners, and `c`'s roads re-arm it behind the switch.
    app.camera_hold = hold_derived_on_arrival(app, audio);
    // One-shot discrete jump (the A/B switch, every road: the tab pair's
    // bare 5 / 6, the marches, Ctrl+J's jump, the A/B audition, the undo's
    // tab restore): the entering tab restores a
    // different viewport / zoom / playhead, so render the plate synchronously
    // and publish the displayed fingerprint now instead of leaving it to the
    // tick. NOTHING ELSE IS OWED: the restored playhead's timestamp is the
    // TIMESTAMP section's and THE TAB PAIR'S LIT MEMBER (architect
    // 2026-11-24) the KEYS section's, each republished by the tick's publish
    // where its bytes changed (ui_snapshot.h).
    viewport.kick_waveform_sync();
}

// THE COLUMN ENTRY — an absolute entry that names its destination column
// (architect 2026-09-15): the writer above, then the entry's own tail. Its
// callers are bare 3 / 4 (the view pair's keys, whose taps
// synthesize them); the writer's other callers reach it directly (its
// inventory).
//
// THE TAIL RUNS WHENEVER THE COLUMN IS THE TARGET AFTER THE WRITE. The writer
// refuses only an unknown letter, which no caller names (the settings
// grammar admits W and P alone), so the read-back is the writer's verdict
// rather than a road of its own — no audio-view term refuses 'P' (both
// columns pair with both audio views, architect 2026-10-12).
void GuiActiveViews::select_active_markers_view(char target_mode) {
    // THE FLAGS MOVE WITH THE SWITCH (render.h's FlagWidthMotions, THE
    // COLUMN'S SWITCH; architect 2026-12-04): the outgoing column's flags
    // captured as painted ahead of the writer's clear, and the lane's
    // motion asked right after the write, ahead of the auto-select and the
    // kick below, whose rebuilds lay the incoming flags at its first share.
    // The act itself is at once (capture_flag_lane, ask_flag_lane).
    const std::shared_ptr<FlagLaneInk> outgoing = capture_flag_lane(app);
    this->switch_active_markers_view_to(target_mode);
    if (app.active_markers_view != target_mode) return;   // refused
    ask_flag_lane(app, outgoing);
    // THE SWAP LEFT THE SELECTION EMPTY (a column switch clears — the rule is at
    // switch_active_markers_view_to), so the entry owes the marker lane no land: with no
    // lane the cursor IS the playhead and keeps its own value, and the playhead is
    // genuinely untouched across the flip. The trim belongs to the TAB rather
    // than the column, so the flip puts nothing away.
    //
    // COINCIDENCE AUTO-SELECT, the column-entry chokepoint (the rule, the formula
    // and the authoritative call-site inventory live at
    // auto_select_marker_at_playhead, input_pointer.cpp / input_handler.h):
    // the newly-active column is scanned against THIS tab's playhead, so flipping
    // onto a column that has a marker exactly under the cursor arrives with that
    // marker selected — the lane re-entered by coincidence rather than by memory.
    // It lives HERE rather than in
    // switch_active_markers_view_to because that helper has other callers (its
    // own comment owns the inventory) — the propagate paste's column landing
    // (land_paste_in_phase_reset_view) writes its own selection one line later, and an auto-select there would
    // be overwritten for nothing.
    // IT RUNS HERE AS WELL AS AT THE ACT'S END'S SEAT (architect
    // 2026-12-17): on the main page the seat would select the same marker,
    // but INSIDE THE `h` VIEW the seat selects nothing, and this call seats
    // the hidden live selection the view's later acts read — the S/T
    // switch's reseat on a live focus the playhead rests on
    // (switch_active_audio_view_to) and the exit's end of a live selection
    // the playhead left, with its trim flag arm (close_history_mode).
    // (NO clear_touch_zoom_seat call here: the W/P WRITER,
    // switch_active_markers_view_to above, clears the seat for every caller,
    // and this entry inherits it from there.)
    auto_select_marker_at_playhead(app, audio, selection, viewport);
    // THE HISTORY MODE'S OWN FOCUS CLEARS ON THIS SWITCH — the W/P half of the
    // rule the S/T toggle carries at its own chokepoint
    // (switch_active_audio_view_to; the contract and the full clearer list
    // are at AppState::HistoryMode::focus). The focus is an ordinal into the
    // PAINTED diff-flag list, and this flip changes that list wholesale: the
    // mode paints the ACTIVE column's half of a commit's delta, so W and P
    // show different flags at different ordinals. Placed before the kick below, which
    // rebuilds the flag cache — `focus` is one of that cache's fingerprint
    // fields. Unconditional, and a no-op with the mode down (the pair rests
    // empty there). It goes through the ONE clearer, which takes the mode's
    // multi-selection with the focus for the identical reason
    // (clear_history_mode_focus, app_state.h). The propagate paste's tail
    // reaches switch_active_markers_view_to directly rather than this toggle,
    // and needs nothing: no route into it is admitted while the mode stands.
    clear_history_mode_focus(app.history_mode);
    // SYNCHRONOUS REBUILD, the third member of the view-switch class (architect
    // 2026-07-30). The column entry moves NO viewport and NO domain, so unlike
    // its two siblings the plate CONTENT is unchanged — but
    // app.active_markers_view is a flag-cache FINGERPRINT field, and on_redraw
    // is blit-only: the run loop services the frame callback BEFORE the tick
    // that runs the fingerprint-guarded rebuild, so a bare invalidate would
    // blit the LEAVING column's flag pixels under the entering column's live
    // passes (lane text, stem, lead-in band all read active_markers_view live)
    // for one frame. This route is the siblings' shape rather than a flag-only
    // reach because GuiActiveViews holds no GuiPaintHandler and the flag
    // rebuild is reachable only through it; the redundant plate render is one
    // discrete press's cost, exactly what `t` and the tab switch already pay. No
    // invalidate_waveform_area beside it — the rebuild damages the identical
    // rect on the same road (damage_window_top_rows, viewport.h). THE SYNC
    // ALONE below, with no second
    // damage owner at all: this route MOVES NO PLAYHEAD — the coincidence
    // auto-select only selects the marker the cursor already stands on — and
    // the chrome's sections are the tick's publish's (ui_snapshot.h).
    viewport.kick_waveform_sync();
}
