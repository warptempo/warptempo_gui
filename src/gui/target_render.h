#pragma once

#include "notifications.h"
#include "app_state.h"
#include "async_renderer.h"
#include "audio.h"
#include "playback.h"
#include "render_cache.h"
#include "render_pipeline.h"
#include "viewport.h"

#include <cstdint>
#include <functional>
#include <vector>

// The live state's would-be render fingerprint: the same render_fingerprint
// computation, over the same inputs (source path + load-time identity, sample
// rate, engine fields, trim, and the marker part — the engine's input for
// that render: the RESOLVED state of both stores untrimmed, the trim plan's
// engine inputs under a surviving plan, architect 2026-11-24), that a
// dispatch of the current state performs. The identity
// bytes are the load-time pair (GuiAudio's recorded size/mtime), taken
// directly with no on-disk re-verification: the loaded source is immutable
// for the process lifetime, so the captured identity is authoritative —
// exactly as do_render builds its own fingerprint. Runs its OWN marker
// resolve (this site stands alone — rationale at the definition), so the
// resolver's per-resolve stderr lines print here too for a resting ambiguous
// store — the intended signal. Its sole consumer is the target-view reuse
// rungs (dispatch_render_now).
std::vector<uint8_t> compute_live_render_fingerprint(const AppState& app,
                                                     const GuiAudio& audio);

// Target-view live target render orchestrator. Owns the cancel-restart
// dispatch helper called from every output-affecting mutation site (marker
// edits, phase reset edits, trim hotkeys, undo/redo, tab
// switches). The entry into target view (the S→T toggle) is not such a
// site: it goes through ensure_ready(), which calls the helper only where a
// preview is owed. The helper:
//
//   - In source view: marks the recipe dirty and advances the dirty
//     generation (so a later entry into target view owes a preview of this
//     state), then returns with no dispatch and nothing parked. Source
//     view's playback continues to read the source unchanged.
//   - In target view: stops playback, cancels an earlier preview still on
//     the worker, and dispatches a fresh render to
//     app.target_buffer (the always-on limiter applies). The dispatch
//     is deferred until the worker is idle (the existing on_done callback paths
//     pump pending target renders through maybe_dispatch_pending()), and
//     under a held key's run until the run's end (THE HELD KEY'S RUN, at
//     trigger() below).
//
// On completion the render on_done rebinds the playback device's
// borrowed pointer to app.target_buffer via GuiPlayback::rebind_buffer
// so the next Space-to-play reads the warped audio.
struct GuiTargetRender {
    AppState&         app;
    const GuiAudio&   audio;
    GuiAsyncRenderer& async_renderer;
    GuiPlayback&      playback;
    Viewport&         viewport;
    RenderCache&      render_cache;
    // A FAILED preview is an event the user was not watching, so it is a
    // notification card (2026-08-29) beside its stderr line; this is the one
    // push chokepoint. A CANCELLED preview is the product's own doing and
    // says nothing.
    GuiNotifications& notifications;

    GuiTargetRender(AppState&         app_,
                    const GuiAudio&   audio_,
                    GuiAsyncRenderer& async_renderer_,
                    GuiPlayback&      playback_,
                    Viewport&         viewport_,
                    RenderCache&      render_cache_,
                    GuiNotifications& notifications_)
        : app(app_),
          audio(audio_),
          async_renderer(async_renderer_),
          playback(playback_),
          viewport(viewport_),
          render_cache(render_cache_),
          notifications(notifications_) {}

    // Output-affecting mutation hook. Called from every site that mutates
    // engine input (markers, phase resets, trim, output-affecting settings,
    // undo/redo apply, tab switch). The view-domain toggle into target is
    // not one: it goes through ensure_ready() below, which reaches this
    // hook only where a preview is owed (the buffer dirty or empty and no
    // dispatch standing for the current generation) and otherwise rebinds
    // the current buffer. In source view it marks the recipe dirty and advances the dirty
    // generation, then returns: no dispatch, nothing parked. Idempotent
    // under rapid repeat calls — each call cancels the previous in-flight
    // target render.
    void trigger();

    // THE HELD KEY'S RUN: THE PREVIEW'S RENDER WAITS FOR THE RELEASE
    // (architect 2026-12-25: "As I hold down, tempo step down keeps
    // repeating, and the renderer keeps rendering, and it causes the motion
    // to have a little hitch"; "if ... the button is detected as being held,
    // because there's no way I can press a button with the pen that fast ...
    // we should defer the render"; "while dragging there's no rendering, so
    // we're simply just applying that same rule to the hold on this tempo
    // step up down"). THIS IS THE RULE'S ONE STATEMENT; every other site
    // points here.
    //
    // A key that repeats while held (redesign_button_repeats, app_state.h;
    // the chrome's run, UiKeys.Repeat) steps at the system's key-repeat rate.
    // The run bit says the chrome's key is held, not that the preview is
    // stale: a step that is an output-affecting write (a tempo step, a
    // marker nudge) calls trigger() at its tail, and in target view that
    // trigger's dispatch waits; a step that writes nothing the render reads
    // (a run of playhead steps, run_waveform_lane_playhead_step) asks no
    // preview at all. Its precedent is every drag of the pen — the tempo
    // drag, the value drag, the marker drag, the trim's drags — which
    // dispatches at its lift: so the run's steps dispatch at the run's end.
    //   * WHAT WAITS: the DISPATCH of the preview alone. trigger()'s idle
    //     branch parks it in pending_ instead of dispatching, and
    //     maybe_dispatch_pending withholds the pending preview (it is the
    //     pump a cancelled render's completion calls mid-run); the parked
    //     archival command is offered the idle beat there as always.
    //   * WHAT DOES NOT: THE ACT IS NEVER DELAYED. Every step's store write,
    //     re-warp, re-land, flags, undo entry, the playback freeze, the stale
    //     mark (is_dirty_ and the generation), the stamp of the dispatched
    //     generation and the cancel of an earlier preview still on the worker
    //     (its product is stale and its CPU would be the hitch) stay at once
    //     in trigger(). A single tap is no run and dispatches as it always
    //     did: at once where the worker is idle; where it is busy with an
    //     earlier preview, the cancel is requested and the successor parks
    //     in pending_ for that render's completion to pump.
    //   * THE RUN'S TWO EDGES are the chrome's: every step's KeyTap carries
    //     the run bit (GuiUiCommand::kRun) and the run's one end sends
    //     KeyRunEnd (ui_command.h); the door (GuiInputHandler::on_ui_command)
    //     calls key_run_stands() on each step's arrival, before the tap is
    //     judged, and key_run_ended() at the end. One pointer, one run: a bit,
    //     no per-key bookkeeping. EACH STEP'S RUN BIT ALSO TELLS THE CANVAS
    //     at that door (architect 2026-12-25), which keeps its own bit: what
    //     a step moves there — the re-warped picture in target view, the
    //     camera, a nudged flag — goes at the run's own pace in place of a
    //     tap's spring (canvas_scroll.h's THE PACED SHARE, the rule;
    //     GuiCameraFlight::run_step). The run's end
    //     is this unit's alone, and the picture's ride and the preview's
    //     wait read neither's state.
    //   * THE END: the bit falls, then maybe_dispatch_pending — the worker
    //     idle, the dispatch now; still winding down a cancelled render, its
    //     completion pumps as always; nothing pending (a run of playhead
    //     steps, a run in source view), nothing.
    //   * WHAT THE WAIT MEANS FOR EACH READER: is_updating(), the OR of
    //     pending_ and in_flight_, stands from the run's first write until
    //     the preview settles after its release — pending_ through the run, cleared
    //     by dispatch_render_now at the release's dispatch, in_flight_
    //     raised there by a miss and cleared by its completion (a reuse rung
    //     settles at the dispatch itself) — so is_updating() is TRUTHFULLY
    //     true and preview_ready() false through the whole run and its
    //     render, and every reader keeps its answer with no new term (Play's face and
    //     gate, the car's play, the A/B audition's gates, the scrub's
    //     refusal, the bottom row's update indicator); ensure_ready's "a
    //     dispatch already stands for the current generation" honours the
    //     parked one, and the T->S leg's cancel_in_flight_update drops it.
    //   * NO TIMER, NO WINDOW, NO NUMBER: the release is the event, and no
    //     backstop stands for a lost end (both halves are this build's own).
    //     The bit is the session's: each project's set constructs its own
    //     GuiTargetRender (main.cpp), so it starts down.
    void key_run_stands();
    void key_run_ended();

    // Pumped from finalize_render_run / on_batch_entry_complete /
    // render on_done and the end of a held key's run (key_run_ended). Offers
    // the worker-idle beat to the parked archival command first
    // (dispatch_pending_archival below), then dispatches the target render
    // if pending_ is set AND the worker is still idle AND no held key's run
    // stands (THE HELD KEY'S RUN, above). Idempotent.
    void maybe_dispatch_pending();

    // Installed by GuiInputHandler at construction: dispatches the one-slot
    // parked archival command (app.pending_archival) when armed and the
    // worker is idle; returns true iff it dispatched. Consulted at the head
    // of maybe_dispatch_pending, ahead of the pending preview — rationale
    // there. Null only before GuiInputHandler exists, when no key input can
    // have parked a command yet.
    std::function<bool()> dispatch_pending_archival;

    // True iff a target render is currently in flight (worker busy
    // with the target render's request) OR a target-render dispatch is
    // pending behind the cancellation of a prior render or behind a held
    // key's run (THE HELD KEY'S RUN, at key_run_stands). It is what
    // preview_ready() below asks first, and it is also asked ON ITS OWN by
    // the callers that must tell "still settling" from "settled with
    // nothing" — the scrub's silent target-view refusal
    // (input_pointer.cpp), this class's own status and re-establishment
    // paths, and THE A/B AUDITION'S DUE REST (2026-10-18;
    // GuiAbAudition::fire_if_due,
    // which waits on it the same way after the act's switch re-dispatched
    // the preview, then launches through the preview gate once).
    bool is_updating() const {
        return pending_ || in_flight_;
    }

    // THE PREVIEW'S READINESS FOR A LAUNCH — the one owner of "target view has
    // audio to play right now": no update in flight or pending (the bound
    // buffer is stale by definition while one is) AND a populated target
    // buffer (no successful preview render yet in this session means the bind
    // would play stale source-domain samples). FOUR READERS: Space's play
    // edge (input_handler.cpp, where Space-to-stop is honored first), THE
    // CAR'S OWN PLAY (GuiCarTransport::car_toggle, which asks this in exactly
    // Space's shape and for exactly Space's reason, ahead of the launch), the
    // A/B audition's press-time gate (GuiAbAudition, which asks it for the
    // ACTIVE tab before its first switch — the other tab has no preview yet,
    // its switch dispatching one — and again at every launch) and the
    // play/stop button's enabled face (2026-08-30; redesign_button_enabled
    // through the trampoline target_preview_ready, target_render.cpp — the
    // truthful-buttons ruling greys Play at rest in target view with no
    // preview to play, exactly where Space's edge refuses). The
    // per-position gate — the launch frame against the bound domain — is the
    // launch body's own (playback_launch_playable) and is deliberately not
    // folded in: this answers about the buffer, that about a frame in it.
    bool preview_ready() const {
        return !is_updating() && app.target_buffer_frames > 0;
    }

    // WOULD THE TRIM PAIR [begin, end] FALL BACK? — the archival commands'
    // read of the verdict below, and the reason it is public. The Render
    // key's two single renders (handle_render_dispatch_keys' table) build
    // their request from the LIVE stores and the LIVE
    // trim, and the trim presets list's Render (architect 2026-11-25) from the
    // live stores and THE PRESET'S PAIR, each asking with the pair its request
    // carries, so this answers exactly what the worker's own plan_trim will
    // decide for that request; they card kTrimFallbackCard on it at the
    // press (input_key_dispatch.cpp, where the whole rationale sits) rather
    // than leaving the outcome to do_render's worker-thread stderr line. It
    // asks compute_buffer_start_frame_for and nothing else — THE ONE VERDICT
    // OWNER on this thread, so nothing here can drift from anything else here.
    // ACROSS THE THREAD BOUNDARY IT IS A MIRROR, not a shared body
    // (2026-09-02): the worker's answer is the trimmer's own span rule
    // inside plan_trim, which this side cannot call — it has no plan — so
    // this re-derives the same test from the same exact-double images through
    // the same map. Identical BY CONSTRUCTION and kept so deliberately; there
    // is exactly ONE such GUI-thread mirror, and adding a second reading of
    // the same question is what the rule forbids.
    //
    // View-independent, so a source-view press answers as truthfully as a
    // target-view one: the map it consults (target_view_warp_frame_map_cached)
    // is keyed on the warp store's generation, the scale and the audio
    // identity, never on active_audio_view, and snapshot_current_authoring_state
    // already reads it from source view for the same reason.
    bool trim_would_fall_back(int64_t begin_frame, int64_t end_frame) const;

    // THE PREVIEW DOMAIN A TRIM PAIR PRODUCES (2026-10-18), the A/B
    // audition's read of the verdict below and the second reason it is
    // public: `{begin, end}`, exclusive end, in full-target frames — the
    // domain playback.domain_begin() / domain_end() would report once the
    // preview for THAT pair is bound. The audition asks it about the OTHER
    // tab's trim (ViewState::trim) at the press, before the switch whose
    // trigger() dispatches that tab's preview, so its gate judges the other
    // tab's playhead against the buffer the launch will actually find there
    // (GuiAbAudition::start, ab_audition.cpp). Like trim_would_fall_back it
    // asks compute_buffer_start_frame_for and nothing else: the anchor is the
    // very start_frame the dispatch stamps into dispatched_buffer_start_frame_,
    // and the end is the same body's end_frame, so the two cannot drift.
    // View-independent for trim_would_fall_back's reason (the cached map is
    // keyed on the warp store, never on active_audio_view).
    struct PreviewDomain {
        int64_t begin = 0;
        int64_t end   = 0;
    };
    PreviewDomain preview_domain_for(int64_t begin_frame,
                                     int64_t end_frame) const;

    // True iff app.target_buffer is potentially stale relative to the current
    // engine input (set by trigger() on any output-affecting mutation, cleared
    // after the completion rebind). Consulted by the archival on_done tail to
    // decide whether the target buffer actually needs re-establishing.
    bool is_dirty() const {
        return is_dirty_;
    }

    // Rebind the playback device's borrowed sample buffer to source.wav.
    // Called when the user toggles target → source. Asserts playback is
    // stopped; callers (the toggle handler) stop playback before calling.
    void rebind_to_source();

    // Cancel an in-flight / pending target render and clear its "updating..."
    // status, without touching playback. Called by rebind_to_source (T→S) when
    // leaving target view. No-op when nothing is updating.
    void cancel_in_flight_update();

    // Target-view entry hook. Called from every site that RE-ENTERS or
    // RE-EXPRESSES target view — the S→T toggle's tail, the render player's
    // close (the same fork verbatim), maybe_reestablish_target_buffer after an
    // archival completion, and the end of the file load. If the target buffer
    // is current (is_dirty_ == false and frames > 0), rebinds playback to the
    // existing buffer with no dispatch. If it is dirty but A DISPATCH ALREADY
    // STANDS FOR THE CURRENT DIRTY GENERATION (dispatch_stands_for_current_generation
    // below — in flight or pending, stamped with the generation the last
    // mutation made), does nothing: that dispatch's completion lands this very
    // generation and rebinds, and a second trigger() here would only cancel it
    // and redispatch an identical render one worker round trip later (the
    // load-then-close double dispatch, architect 2026-09-02). Otherwise —
    // dirty with nothing standing, or with only an OLDER generation's render
    // in flight — falls through to trigger() to cancel-clear-dispatch a fresh
    // render. No-op in source view. Distinct from trigger() in semantics:
    // trigger() is "an edit happened, the buffer is now stale";
    // ensure_ready() is "we just entered target view, is the buffer
    // current, or on its way?".
    void ensure_ready();

private:
    // Construct and dispatch the target RenderRequest. Caller must
    // have verified the worker is idle and we are in target view.
    void dispatch_render_now();

    // Target render on_done. Rebinds playback to the (now-populated)
    // target_buffer on Success; logs cancellation; re-pumps pending_ (a fresh
    // trigger() may have arrived during render; under a held key's run the
    // pump leaves it parked for the run's end).
    //
    // IT CONSUMES in_flight_generation_ — the identity of the render this
    // callback belongs to — and hands it to complete_successful_buffer, which
    // is what keeps a superseded Success from blessing a stale buffer. The
    // member read is sound because ONE PREVIEW IS IN FLIGHT AT A TIME, and
    // that is structural rather than a convention: the only writer of
    // in_flight_generation_ is dispatch_render_now's hand-off, and
    // dispatch_render_now has exactly two callers (trigger()'s idle branch and
    // maybe_dispatch_pending), both of which run only with
    // GuiAsyncRenderer::is_busy() false — and is_busy() covers BOTH Running
    // and CompletionPending, so the window between the worker's last write and
    // this callback is closed on the dispatcher's own side (async_renderer.h).
    // The state leaves Idle only at a dispatch and returns to Idle in
    // on_completion_event immediately before this callback runs, so no second
    // preview can have overwritten the member in between. The generation
    // therefore does not need to ride on GuiAsyncRenderer::DoneCallback, whose
    // shape stays the archival road's.
    void on_render_done(RenderOutcome outcome);

    // Shared Success tail for cache hits, archival artifact loads, and worker
    // completions. Cache insertion is owned by the render worker; target_render
    // only consumes lookup/artifact results and binds the completed buffer.
    //
    // THE SUCCESS IS JUDGED BY THE GENERATION IT RENDERED (architect
    // 2026-09-02), which the caller passes: the dispatch's own
    // generation for the two synchronous reuse rungs (read at the top of
    // dispatch_render_now, the same instant the fingerprint and the trim
    // verdict are taken, so it always equals dirty_generation_ here) and
    // in_flight_generation_ for the worker completion. A SUPERSEDED SUCCESS —
    // completed_generation != dirty_generation_ — DISCARDS: the buffer is
    // emptied, nothing is rebound, is_dirty_ stays up. Binding it as a
    // transient picture was the alternative and is refused by the standing "no
    // wrong audio" rule — a bound buffer is playable the instant it lands, and
    // Space between the obsolete completion and its successor's would sound
    // the pre-mutation recipe as though it were current. Discarding also keeps
    // preview_ready() honest (target_buffer_frames falls to 0) and costs
    // nothing the successor does not already owe: it is pending by
    // construction and the caller's tail pumps it at once (under a held
    // key's run the run's end does: THE HELD KEY'S RUN).
    void complete_successful_buffer(uint64_t completed_generation);

    // One trim-survival verdict per dispatch, driving BOTH the buffer's
    // domain anchor and the fallback diagnostic. start_frame is the domain
    // offset for the target-buffer playback bind: the full-target-frame
    // coordinate that target_buffer[0] represents — 0 for a full-song
    // (no-trim) render; with a surviving trim, the trim-begin source frame
    // mapped through the target-view warp_frame_map (the engine renders
    // only the trim range, so buffer frame 0 is the trim's target-frame
    // start). The FULL window [0, total-1] renders untrimmed and anchors 0
    // exactly like no trim, and that is NOT a fallback —
    // trim_fell_back stays false there. It is true only for a proper SUB-WINDOW
    // that plan_trim refuses: a target span rounding below one output sample
    // (reachable), or "Trim end at or before trim begin" (a breach shape — a
    // sub-window cannot rest crossed) — either way the render is the FULL,
    // untrimmed deliverable. This
    // verdict is the one GUI-thread read that must mirror the orchestrators' own
    // completion-then-refusal outcome, and it cannot see the worker's plan — so
    // compute_buffer_start_frame_for re-derives the
    // survival test from the same exact-double images through the same map,
    // once, and the anchor and the diagnostic both consume that single
    // result (no second arithmetic implementation). fallback_reason names
    // WHICH fallback the reuse-rung diagnostic reports — the crossed pair (a
    // breach shape now that a sub-window can never rest crossed) or a sub-sample
    // span — so its line mirrors the orchestrators' vocabulary
    // byte-for-byte; it points at a string literal (static lifetime), set
    // alongside trim_fell_back, and stays null when the render is trimmed or
    // full.
    //
    // trim_fell_back HAS THREE READERS (2026-09-02): the two
    // reuse rungs' stderr lines, the PREVIEW'S CARD at the top of
    // dispatch_render_now (kTrimFallbackCard when this flag and the subject it
    // was computed from change into a fallback — last_dispatch_trim_fallback_
    // below — at the one outermost site every target-view dispatch passes
    // through) and the
    // ARCHIVAL COMMANDS' card through trim_would_fall_back above. Only the
    // stderr readers consult fallback_reason: the card names the outcome, not
    // the producer.
    //
    // end_frame IS THE BUFFER'S EXCLUSIVE END in the same full-target
    // coordinates (2026-10-18; its one reader is preview_domain_for above), so
    // start_frame and end_frame together are the domain the bind reports
    // (GuiPlayback::domain_begin / domain_end, offset and offset + frames).
    // A surviving sub-window ends at llrint(T_e): the post_trim crop keeps
    // llrint(T_e) - llrint(T_b) samples from llrint(T_b) (plan_trim's crop,
    // trimmer.cpp). A full window or a fallback is the full deliverable, whose
    // length is the target view's own domain total, target_total_frames_for_map
    // over the same cached map (the identity with the engine's emit cap is
    // stated at the definition). 0 where no audio is loaded — an empty domain
    // every gate refuses.
    struct BufferStartVerdict {
        int64_t     start_frame = 0;
        int64_t     end_frame = 0;
        bool        trim_fell_back = false;
        const char* fallback_reason = nullptr;
    };

    // Compute the verdict above for an explicit trim pair. Takes BOTH bounds
    // because it must mirror the orchestrators' full-window translation and
    // their ambiguous-trim fallback: a FULL window [0, total-1] renders
    // untrimmed and anchors 0 with NO fallback flagged (it is the documented
    // default, not a refusal — recognized FIRST, ahead of the fallback
    // diagnostics, so a one-frame source's canonical [0, 0] cannot be misread as
    // crossed), and a proper sub-window anchors its begin's target image unless
    // it takes the one reachable refusal — a target span rounding below one
    // output sample — which anchors 0 too (rule mirror at the definition). No
    // buffer-frames gate: callers stamp the origin at production time, when the
    // buffer may still be empty. The stamp rests in
    // dispatched_buffer_start_frame_ below and travels to GuiPlayback with each
    // bind.
    BufferStartVerdict compute_buffer_start_frame_for(int64_t begin_frame,
                                                      int64_t end_frame) const;

    // Render fingerprint of the most recent dispatch. Computed at the top of
    // dispatch_render_now() and used for target-view cache/artifact lookups.
    // The worker computes the same fingerprint for fresh target-route inserts.
    std::vector<uint8_t> last_fingerprint_;

    // Full-target-domain frame coordinate that element zero of app.target_buffer
    // represents for the production currently in flight or most recently
    // completed. Stamped at each production site in dispatch_render_now from the
    // trim values the produced samples embody, and consumed by the completion
    // rebind and ensure_ready's clean rebind. Freezing it at production keeps a
    // mid-flight trim sweep — the one gesture that mutates the live authored
    // store before its commit — from mislabeling a buffer with a bound its
    // samples never embodied.
    int64_t dispatched_buffer_start_frame_ = 0;

    // THE PREVIEW CARD'S EDGE (architect 2026-09-02), SCOPED TO ITS
    // SUBJECT: the trim_fell_back verdict of the
    // PREVIOUS dispatch TOGETHER WITH THE SUBJECT THAT PRODUCED IT, so
    // dispatch_render_now cards kTrimFallbackCard when the whole record changes
    // into a fallback — it fell back now, and the last dispatch was not this
    // same window on this same tab falling back.
    //
    // WHY AN EDGE HERE AND A PLAIN PRESS COUNT ON THE ARCHIVAL CHORDS: the
    // ruling is one card per deliberate act, and a preview dispatch is not one.
    // trigger() fires from every output-affecting mutation — a marker
    // drag's per-motion commits, a settings
    // commit, undo/redo, a tab switch — and each one re-dispatches under a
    // trim window that has not changed. The notification layer stacks
    // duplicates (notifications.h), so these dispatches would stack
    // one card per keystroke. The edge answers the only thing the user has not
    // already been told: that the window he has just made is one the render
    // cannot honor.
    //
    // WHY A SUBJECT AND NOT A BARE BIT (the defect in the inventory
    // above): "each one re-dispatches under a trim window that has
    // not changed" is true of every producer in that list EXCEPT the tab
    // switch, and undo/redo can land on a different pair too. THE A/B TABS
    // RESTORE INDEPENDENT TRIM PAIRS (switch_active_tab_view_to,
    // active_views.cpp) and the tab switch triggers a preview at once
    // (input_key_dispatch.cpp), so under a bare bit tab A's fallback followed
    // by tab B's DIFFERENT falling-back window was true -> true and B's
    // misleading preview got no card at all — and a T->S->switch->T round trip
    // the same way, since the source-view interval deliberately leaves the
    // record standing. Remembering WHICH window on WHICH tab fell back keeps
    // the ruled quiet (repeated output edits under ONE unchanged tiny window
    // say nothing) while entry into a DISTINCT fallback window cards once.
    // Compared WHOLE — a differing tab alone is a differing subject, because a
    // tab switch is itself the deliberate act the card answers.
    //
    // It is the LAST DISPATCH'S record and nothing more — the acts that skip a
    // dispatch entirely (ensure_ready's clean path, a T->S flip) leave it
    // standing on purpose, exactly as dispatched_buffer_start_frame_ keeps the
    // anchor of the production that is actually bound. A PROJECT REOPEN NEEDS
    // NO CLEAR: gui_main's run_project constructs a fresh GuiTargetRender per
    // session, so the record is born default there like every other member.
    struct TrimFallbackSubject {
        bool    fell_back = false;
        char    tab       = '\0';   // AppState::active_tab_view at the dispatch
        int64_t begin     = 0;      // app.trim.begin_frame, the pair the
        int64_t end       = 0;      // verdict was computed from
        bool operator==(const TrimFallbackSubject&) const = default;
    };
    TrimFallbackSubject last_dispatch_trim_fallback_{};

    // Set true by trigger() whenever a dispatch is wanted in target view;
    // it stays up while the worker is busy or a held key's run stands (THE
    // HELD KEY'S RUN, at key_run_stands). Cleared once dispatch_render_now
    // is actually issued.
    bool pending_   = false;
    // A HELD KEY'S RUN STANDS (THE HELD KEY'S RUN, at key_run_stands, its
    // two writers): the preview's dispatch waits for its end.
    bool key_run_stands_ = false;
    // Set true at dispatch time, cleared at on_render_done entry.
    // Allows is_updating() to report "still updating" between dispatch
    // and completion.
    bool in_flight_ = false;
    // True iff app.target_buffer is potentially stale relative to the
    // current engine input. Set by trigger() (any output-affecting
    // mutation). Cleared inside on_render_done's success branch
    // after the rebind, where the buffer is known to match the
    // engine input that produced it. Initial value true: at
    // construction the buffer is empty and no render has run, so the
    // first ensure_ready() must dispatch.
    bool is_dirty_  = true;

    // THE THREE GENERATIONS (architect 2026-09-02).
    // is_dirty_ alone cannot
    // tell "stale, and nothing is doing anything about it" from "stale, and
    // the render that will make it current is already on its way", and
    // ensure_ready must not call trigger() in the second case: on every
    // mutate-then-re-enter road (a load in place followed by the player's
    // close, the S→T tail behind a trigger, maybe_reestablish_target_buffer)
    // a second trigger() would find the worker busy with the FIRST dispatch,
    // cancel it, park pending_, and the cancelled completion would redispatch
    // an identical render — the preview landing one worker round trip late.
    //
    // dirty_generation_ COUNTS THE MUTATIONS: it is incremented at the ONE
    // writer that sets is_dirty_ true (trigger()'s top — every
    // output-affecting mutation site calls it, the 2026-07-17 unconditional-
    // trigger ruling; no other site writes the bit true). Construction is generation 1, the buffer's own initial dirtiness.
    //
    // dispatched_generation_ IS THE GENERATION THE STANDING DISPATCH IS FOR:
    // stamped with dirty_generation_ at trigger()'s pending_ = true, the one
    // line every dispatch passes — the idle path dispatches from it at once
    // and the busy path parks it there for maybe_dispatch_pending (as does
    // the idle path while a held key's run stands), so the
    // synthesis hand-off in dispatch_render_now and the pending_ arm both
    // inherit this stamp (dispatch_render_now's two callers are that idle path
    // and the pump, and no trigger() can intervene between the stamp and
    // either without re-stamping). Zero means no dispatch was ever stamped.
    // VOIDED at cancel_in_flight_update (the T→S leg): the cancelled render's
    // in_flight_ bit only falls at its completion, so the stamp is what keeps
    // the guard from seeing that navigated-away-from render as standing.
    //
    // in_flight_generation_ IS THE GENERATION THE WORKER IS ACTUALLY RENDERING
    // (2026-09-02) — a DIFFERENT question from
    // dispatched_generation_. That stamp
    // is a PROMISE ("a dispatch stands for this generation") and every later
    // trigger() overwrites it, including one that arrives while the worker is
    // still completing an older preview; this one is a RECEIPT, written once
    // at dispatch_render_now's hand-off to the worker and never touched again
    // until that render's own callback consumes it. Without it on_render_done
    // would have no identity and every Success would clear is_dirty_, so an
    // obsolete preview's completion could bless itself as current — and where
    // the idle beat then went to a parked archival command, leaving the
    // successor pending, a T->S cancel would drop that successor and the next
    // T entry take the clean path onto the pre-mutation buffer for good.
    //
    // Zero means no render is in flight, which the pairing invariant makes
    // exact: it is stamped beside in_flight_ = true and zeroed beside
    // in_flight_ = false, so (in_flight_generation_ != 0) == in_flight_ at
    // every observation point. It is deliberately NOT voided by
    // cancel_in_flight_update: that body voids the PROMISE (the T->S leg's
    // whole point), while the render on the worker is still running and its
    // completion must still be judged truthfully.
    //
    // "A DISPATCH STANDS FOR THE CURRENT GENERATION" means exactly:
    //     (in_flight_ || pending_) && dispatched_generation_ == dirty_generation_
    // — the one predicate below, ensure_ready's one reader. A render of an
    // OLDER generation in flight is NOT honoured: its completion would bind
    // the pre-mutation recipe, so ensure_ready replaces it through
    // trigger().
    uint64_t dirty_generation_      = 1;
    uint64_t dispatched_generation_ = 0;
    uint64_t in_flight_generation_  = 0;
    bool dispatch_stands_for_current_generation() const {
        return (in_flight_ || pending_) &&
               dispatched_generation_ == dirty_generation_;
    }
};
