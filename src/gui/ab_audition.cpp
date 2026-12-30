#include "ab_audition.h"

#include "input_handler.h"   // run_center_key_command, the `c` key's act

#include <cmath>
#include <cstdint>

// The A/B audition's operations (contracts at the header). The state's model
// and edge inventory are at GuiAuditionSequence, app_state.h.

int64_t GuiAbAudition::audition_span_frames() const {
    return static_cast<int64_t>(std::nearbyint(
        static_cast<double>(audio.sample_rate()) * kAuditionMs / 1000.0));
}

namespace {
// THE ACTIVE TAB'S TERM. The preview gate is the SAME predicate Space's play
// edge reads (GuiTargetRender::preview_ready), and the frame gate is the
// launch body's own (playback_launch_playable) asked at the press: with the
// preview ready, the bound buffer is exactly this tab's trim's render, and
// the switch back re-dispatches that same recipe (the same trim over the same
// shared stores — a render-cache hit in practice), so the launch there finds
// a buffer of the domain this answers about. In source view the predicate has
// no preview term and only the two-frame remainder gate answers. THE DEVICE IS
// NOT ASKED HERE: it is not a per-tab fact, so start() asks it once for the
// pair, ahead of this.
// File-static so the member gate, start()'s carded preflight and the PLAY
// face's ask-ahead (ab_audition_preflight_ok below) read one spelling.
bool active_tab_launch_ready_impl(const AppState& app, const GuiAudio& audio,
                                  const GuiPlayback& playback,
                                  const GuiTargetRender& target_render,
                                  int64_t frame) {
    if (app.active_audio_view == 'T' && !target_render.preview_ready()) {
        return false;
    }
    return playback_launch_playable(app, playback, audio.total_frames(), frame);
}

// The tab the act is not standing on, through its own ViewState — the view
// state switch_active_tab_view_to will restore on entry.
const ViewState& other_tab_view(const AppState& app) {
    return (app.active_tab_view == 'A') ? app.tab_b : app.tab_a;
}

// THE OTHER TAB'S PLAYHEAD, read through its own ViewState and clamped
// exactly as switch_active_tab_view_to will clamp it on entry
// (clamp_playhead_to_live_domain reads the live domain, which both tabs
// share), so the verdict here is the verdict the launch would reach there.
int64_t other_tab_playhead(const AppState& app, const GuiAudio& audio) {
    return clamp_playhead_to_live_domain(
        other_tab_view(app).playhead_cursor_sample, app, audio);
}

// THE OTHER TAB'S TERM (2026-10-18). A DELIBERATE ASYMMETRY with the active
// tab's term above: the other tab HAS NO BUFFER YET. The two tabs share both
// marker stores, so the target audio is one and only the trim differs per tab
// (ViewState::trim), and the act's switch into this tab takes the tab
// switch's trigger() tail, which dispatches the preview for THIS tab's trim. So the
// frame is judged against the domain that preview will have, derived here
// from the other tab's trim pair through GuiTargetRender::preview_domain_for
// — the very verdict owner (compute_buffer_start_frame_for) whose anchor the
// dispatch stamps into the bind — and the answer here is the answer the
// launch reaches after the switch. Judging it against the BOUND buffer (the
// active tab's preview, its trim's crop) refused an other-tab playhead
// outside the active tab's window though that tab plays alone (architect
// 2026-10-18, on his saved state). The predicate is the twin of
// playback_launch_playable's target arm — `begin <= frame < end - 1`, the
// same two-frame remainder gate — over the derived domain in place of
// domain_begin() / domain_end(); no preview-ready term, there being no
// preview yet to be ready (the act waits for it after the switch,
// GuiAbAudition::fire_if_due). IN SOURCE VIEW the launch body's own source
// arm answers, unchanged: source playback ignores trim and the arm has no
// domain term, so the other tab's frame is judged against the song end as
// it always was.
bool other_tab_launch_ready_impl(const AppState& app, const GuiAudio& audio,
                                 const GuiPlayback& playback,
                                 const GuiTargetRender& target_render) {
    const int64_t frame = other_tab_playhead(app, audio);
    if (app.active_audio_view == 'T') {
        const TrimState& trim = other_tab_view(app).trim;
        const GuiTargetRender::PreviewDomain domain =
            target_render.preview_domain_for(trim.begin_frame,
                                             trim.end_frame);
        return frame >= domain.begin && frame < domain.end - 1;
    }
    return playback_launch_playable(app, playback, audio.total_frames(), frame);
}
}  // namespace

bool GuiAbAudition::active_tab_launch_ready() const {
    return active_tab_launch_ready_impl(app, audio, playback, target_render,
                                        app.playhead_cursor_sample);
}

bool GuiAbAudition::other_tab_launch_ready() const {
    return other_tab_launch_ready_impl(app, audio, playback, target_render);
}

// THE PLAY FACE'S ASK-AHEAD (architect 2026-08-30, the twin rule; the
// contract and the one reader are at the declaration, app_state.h): start()'s
// press-time gates asked without acting, in start()'s own order — the device
// once for the pair, then both tabs' launch readiness, the active tab's term
// and the other tab's derived-domain term (2026-10-18), the same two
// spellings start() reads. The running-sequence
// arm is deliberately not here — it is not a refusal at all but the act's
// STOP (2026-08-31): a standing sequence is transport_session_live, which
// the face reads ahead of this and answers with its lit STOP glyph, so a press
// on that face always does something. It sits beside start() so the two read as
// one; a gate added there must be added here. (NO ITERATION-LOCK TAB GATE:
// no tab switch is refused under a lit lamp, into a locked tab included,
// architect 2026-10-13.) THE DEVICE TERM IS A
// READ,
// NEVER A REOPEN, AND THE READ IS THE NEVER-CAME-UP HALF (2026-09-02, the
// truthful-buttons rule): start() asks ensure_device_available_for_play,
// which reopens a dead AAudio stream and cards only when that fails, so this
// asks device_absent — the one state a press cannot change — and the face
// agrees with the act (space_launch_would_play's plain term reads the same).
bool ab_audition_preflight_ok(const AppState& app, const GuiAudio& audio,
                              const GuiPlayback& playback,
                              const GuiTargetRender& target_render) {
    if (playback.device_absent()) return false;
    return active_tab_launch_ready_impl(app, audio, playback, target_render,
                                        app.playhead_cursor_sample) &&
           other_tab_launch_ready_impl(app, audio, playback, target_render);
}

void GuiAbAudition::start() {
    using Phase = GuiAuditionSequence::Phase;
    // A SEQUENCE ALREADY RUNNING: THE PRESS STOPS IT (architect 2026-08-31,
    // no card). The
    // chord is a TOGGLE like the transport it rides: Shift+Space starts the act
    // and Shift+Space ends it, exactly as bare Space already does through the
    // same body — and the Play key, which wears STOP for the act's whole
    // duration (redesign_button_glyph_swapped reads this same `phase !=
    // Idle`), AGREES WITH ITS FACE on its long press too.
    // `phase` is the act's one running bit in BOTH halves, so this test covers
    // a standing rest as it covers a live play and needs no second term.
    //
    // THE ONE STOP BODY, no second road: this is the body bare Space's fork
    // reaches for the identical case (GuiPlaybackLifecycle::toggle_playback's
    // play/stop fork, whose transport-live term is this same phase test), and
    // it is EXACTLY RIGHT for a rest — its clear of the sequence sits ahead of
    // its own nothing-to-do guard, so it ends the act and then early-returns
    // having moved no cursor and damaged nothing. The press is therefore a
    // caller of clearing owner (1), not a new owner (the inventory at
    // GuiAuditionSequence, app_state.h). No card — the silence stops, which is
    // the answer — and no audition is launched by this press.
    if (app.audition_sequence.phase != Phase::Idle) {
        playback_lifecycle.stop_playback_if_playing();
        return;
    }
    // NO ITERATION-LOCK GATE, though the act switches tabs and an
    // interrupted audition rests on the other one: no tab switch is refused
    // under a lit lamp, INTO A LOCKED TAB included (architect 2026-10-13;
    // the composed state's account is at authoring_locked, app_state.h).
    // THE DEVICE IS THE PREFLIGHT'S FIRST QUESTION (2026-08-30), AND THE
    // QUESTION REOPENS IT (2026-09-02, architect: a dead AAudio stream
    // is closed and reopened at this press through
    // GuiPlayback::ensure_device_available_for_play, play()'s own head check
    // hoisted, and the card comes only when that reopen failed). Ahead of
    // both tab gates and ahead of the first
    // `c`: the act's four plays all end at the launch body's own device
    // check, so a dead device refuses the whole act — but it would refuse it
    // AFTER this body had zoomed one tab, switched to the other and zoomed
    // that one too, which is exactly the "a refused act moves nothing"
    // promise the gates below are here to keep. It is not a per-tab fact
    // (nothing will sound on either), so it is asked once, before the pair is
    // read at all. The sentence is the launch body's own literal, spelled
    // once at playback_lifecycle.h; this arm returns, so the belt down there
    // never adds a second card to the press (its reopen finds the stream this
    // one opened).
    //
    // A REFUSED PRESS IS THE STOP OF A LIVE PLAY, in this arm as in the tabs'
    // below (architect 2026-12-30: "Agree."; the stop rule's PLAY'S OWN ACTS,
    // playback_lifecycle.h): the key's door leaves Play's hold alone, so the
    // stop is made here, where the refusal is known, ahead of the card,
    // through the one stop body. At rest it does nothing.
    if (!playback.ensure_device_available_for_play()) {
        playback_lifecycle.stop_playback_if_playing();
        notifications.notify(AppState::NotificationClass::Normal,
                             kPlaybackDeviceUnavailableCard);
        return;
    }
    const char home  = app.active_tab_view;
    const char other = (home == 'A') ? 'B' : 'A';
    // BOTH TABS ARE GATED BEFORE THE FIRST SWITCH — and so is the device
    // above (2026-08-30): an act that could only half-run must not move the
    // user off his tab and then fall silent, and the promise holds only if
    // EVERY reason the launch body can refuse for has been asked before the
    // first camera write. Those reasons are the device and the playable
    // predicate, which is what this pair and the check above are between them
    // — the active tab's through the launch body's own predicate against the
    // bound preview (its own trim's render), the other tab's against the
    // domain ITS trim's preview will have (2026-10-18; the asymmetry and why
    // the answer is the launch's are at other_tab_launch_ready_impl above;
    // the playhead is the switch's own clamp, other_tab_playhead). SO THE
    // PROMISE IS: a refused act moves nothing (no tab, no camera, no
    // playhead; a live play it stops), and an admitted act plays
    // unless a render fails (the wait for an asynchronous preview is
    // fire_if_due's; a failed render is non-silent on its own road and ends
    // the act at its next launch).
    // AND THE GATE SAYS SO, ONCE, FOR EITHER TAB (architect 2026-08-30): the
    // act is one act over a pair, so which half of the pair could not play is
    // not the answer — that it cannot run is. The Play key's long press
    // reaches this same body, so the one card answers every
    // road. (The sentence deliberately does not name the target preview: in
    // target view the readiness gate is the preview's, and a Space pressed
    // for itself already says that in its own words.)
    if (!active_tab_launch_ready() || !other_tab_launch_ready()) {
        playback_lifecycle.stop_playback_if_playing();
        notifications.notify(
            AppState::NotificationClass::Normal,
            "One of the two tabs has nothing to play from here");
        return;
    }
    // Step 0: THE `c` COMMAND ON THIS TAB, before the switch carries the
    // view state away — refresh_active_tab_view_from_app pushes the live zoom into the
    // leaving tab's slot, so the level set here is the level this tab is
    // restored at when the act switches back (and re-run there, the ruling
    // asking for it on every arrival). It runs AFTER the two gates above, so a
    // refused act moves no camera, and BEFORE the sequence exists, so its stop
    // and its land clear nothing that stands (the header's ordering rule); the
    // stop ends a play the press found, as the switch below would. The gates above
    // therefore judged the cursor as it RESTED: `c` can only move it onto this
    // tab's own focus, which the cursor already sits on after every route that
    // sets one, and a play that refused after such a move would simply end the
    // act — the interrupt rule's own answer.
    //
    // THE ACT'S CENTRINGS ARM THE HOLD POSTURE LIKE `c` (architect
    // 2026-09-29; AppState::camera_hold): each of its three `c`s is the centre
    // key's act (apply_working_zoom), so the bit stands behind every one of
    // them, and nothing is saved or written back. The switch between the two
    // `c`s here puts the bit out and derives it on arrival
    // (hold_derived_on_arrival), and the `c` behind it arms it over whatever
    // that answered; the plays and the stops between them move no camera and
    // keep it. So the act ends armed on the home tab it centred last, and an
    // act a key ends on the other tab leaves it armed there, on the centring
    // the act made, unless that key moved the playhead or the camera.
    apply_working_zoom();
    // Step 1: THE TAB SWITCH'S WHOLE ROAD (2026-10-18) — the ordinary tab switch
    // (the stop of any live audition, the selection clear, the view-state
    // swap, the
    // coincidence auto-select and the synchronous rebuild are all its own),
    // then target_render.trigger(), so the preview follows the tab and the
    // other tab plays ITS OWN trim's render, exactly as after a tab switch.
    // The trigger is called unconditionally, as the tab switch calls it: in
    // source view it returns after the dirty bit and the generation, the same
    // cost the tab switch pays. Its target-view path clears the sequence
    // unconditionally (the target_render clears, GuiAuditionSequence's third
    // owner) — a no-op here, the sequence being Idle by construction until
    // the arm below. In the common case the dispatch resolves SYNCHRONOUSLY
    // on the render cache's rung (each tab's preview was cached the first
    // time it played) and the preview is in hand at once; on a synthesis
    // miss it is updating, and the arm below waits for it (fire_if_due).
    active_views.switch_active_tab_view_to(other);
    target_render.trigger();
    // THE SWITCH SLIDES (architect 2026-12-03; canvas_scroll.h's THE SLIDE):
    // the act's two legs are the second of the slide's two roads; the play
    // armed below waits for it to land (fire_if_due).
    slide_from(home);
    // And `c` on the tab just entered, IN THE SWITCH'S OWN FRAME: no paint has
    // happened between these lines, so the flip and the working zoom land
    // together. Still ahead of the arm, so the play starts from the cursor `c`
    // left (a no-op land after a switch — the header says why), and so `c`'s
    // stop body and land clear nothing the arm has written.
    apply_working_zoom();
    // Step 2's first play, ARMED THROUGH THE REST MACHINERY (2026-10-18), its
    // rest zero: the architect's rest is between SOUNDS and nothing sounded
    // before this one (the constants' own note, app_state.h), but every play
    // after a switch takes ONE road, so this one too stands until the preview
    // the trigger above dispatched has landed. It fires on the run loop's
    // next deadline tick (the timer's period, every rest's granularity), and
    // a launch that then refuses — a render that failed — ends the act on the
    // other tab, the interrupt rule's own answer.
    arm_rest(Phase::OtherFirst, home, 0);
}

void GuiAbAudition::advance_after_natural_end(
    const GuiAuditionSequence& ended) {
    using Phase = GuiAuditionSequence::Phase;
    // The tab is where the act left it whenever `ended` is non-Idle: any
    // switch by the user in between went through the one stop body, which
    // would have cleared the phase the tick then read. So no tab check is
    // owed before the switch back below.
    switch (ended.phase) {
        case Phase::Idle:
            return;
        case Phase::OtherFirst:
            arm_rest(Phase::OtherSecond, ended.home_tab, kAuditionPairGapMs);
            return;
        case Phase::OtherSecond:
            // Step 3: back to the starting tab, then the SWITCH REST before
            // step 4's first play. The switch runs at the natural end, ahead
            // of the rest, so the user sees the tab flip at once and then
            // hears the silence on the tab about to play — and it must run
            // first for a second reason: switch_active_tab_view_to takes the
            // one stop body, which clears the sequence, so a rest armed ahead
            // of it would be wiped.
            // The `c` behind the switch arms the hold posture on the home tab
            // over the switch's own derivation, the act's rule at start().
            // THE TAB SWITCH'S WHOLE ROAD, as at start() (2026-10-18): the switch,
            // then trigger(), so the home tab plays its own trim's preview
            // again. The trigger's unconditional clear of the sequence is a
            // no-op here — the tick's stop body cleared it before this call —
            // and the arm below follows it, so nothing it clears was written.
            active_views.switch_active_tab_view_to(ended.home_tab);
            target_render.trigger();
            // THE SWITCH BACK SLIDES TOO (canvas_scroll.h's THE SLIDE); the
            // switch rest outlasts the slide, and the play behind it waits
            // for a slide still in flight all the same (fire_if_due).
            slide_from(ended.home_tab == 'A' ? 'B' : 'A');
            // `c` on the tab just re-entered, in that same switch's frame
            // — and BEFORE the arm below, which is the second half of
            // this arm's ordering rule: the command can clear the
            // sequence, so it must not run after a rest has been written
            // (the header).
            apply_working_zoom();
            arm_rest(Phase::HomeFirst, ended.home_tab, kAuditionSwitchGapMs);
            return;
        case Phase::HomeFirst:
            arm_rest(Phase::HomeSecond, ended.home_tab, kAuditionPairGapMs);
            return;
        case Phase::HomeSecond:
            // The act's own end: the stop body the tick just took left the
            // sequence Idle, the tab is the starting one, and both playheads
            // are where they were. Nothing to arm — no rest trails the act.
            return;
    }
}

void GuiAbAudition::arm_rest(GuiAuditionSequence::Phase phase, char home_tab,
                             int gap_ms) {
    // THE REST HALF'S NON-IDLE WRITE. Nothing is playing at this point (the
    // tick took the stop body just before calling the advance; at the press,
    // the switch's and `c`'s stop bodies ended whatever the press found), so
    // the act stands on this state alone until fire_if_due launches it or an
    // interrupt clears it.
    app.audition_sequence.phase         = phase;
    app.audition_sequence.home_tab      = home_tab;
    app.audition_sequence.waiting       = true;
    app.audition_sequence.launch_due_ms = monotonic_ms() + gap_ms;
}

void GuiAbAudition::slide_from(char left_tab) {
    // THE SLIDE'S ASK, through the input handler's one owner
    // (GuiInputHandler::slide_tab_switch; canvas_scroll.h's THE SLIDE).
    // Silent if the back-pointer is unwired, as apply_working_zoom is.
    if (input != nullptr) input->slide_tab_switch(left_tab);
}

void GuiAbAudition::apply_working_zoom() {
    // THE `c` COMMAND, WHOLE, through its one owner — the working zoom, the
    // centering and the focused re-land all decided there, so this cluster
    // holds no zoom knowledge of its own and a retune of `c` reaches the
    // audition for free. THE CAMERA IS NEVER A MOVEMENT: `c` with nothing
    // focused writes no playhead; with a focus it lands, and that land is the
    // one write this whole act can make to a resting cursor. EITHER WAY IT
    // TAKES THE ONE STOP BODY FIRST, which clears the sequence (the header's
    // two paragraphs carry the case and the ordering the three call sites
    // obey). AND IT ARMS THE HOLD POSTURE AS THE KEY DOES (architect
    // 2026-09-29): the call is the centre key's act, run_center_key_command
    // — run_center_command, then AppState::camera_hold armed — so the act's
    // centrings are `c`'s in the posture they leave too, and like `c` they
    // put out no lamp (a zoom puts out none, architect 2026-11-25;
    // GuiInputHandler::darken_sweep_lamps).
    if (input != nullptr) input->run_center_key_command();
}

void GuiAbAudition::fire_if_due() {
    using Phase = GuiAuditionSequence::Phase;
    GuiAuditionSequence& seq = app.audition_sequence;
    // One compare on an idle tick; nothing below is read past it.
    if (seq.phase == Phase::Idle) return;
    // A device that goes away mid-act ends the whole act, on this tick and on
    // a card (architect 2026-09-04). It is asked ahead of the waiting and
    // deadline tests below because both halves need it: in a PLAY the dead
    // stream is playing nothing and the natural end that would advance the act
    // may never come, and in a REST the launch the rest is waiting for could
    // only fail. The read is GuiPlayback::device_unavailable — the latch, not
    // the reopen, a reopen being the press's alone (playback.h) — and it
    // fires when a headphone is pulled or a Bluetooth route drops mid-act.
    //
    // THE END IS THE ONE STOP BODY, so this is a CALLER of clearing owner (1)
    // and not a fifth owner (the inventory at GuiAuditionSequence,
    // app_state.h): every clear the interrupt owes runs there, exactly as it
    // does for bare Space's stop, and the tab is left where the act had it —
    // an interruption never returns to the home tab. The card is the launch
    // gate's own sentence, so a device lost mid-act and a device that was
    // never there say the same thing. It fires ONCE: the stop body puts the
    // phase to Idle, so the next tick returns at the compare above.
    if (playback.device_unavailable()) {
        playback_lifecycle.stop_playback_if_playing();
        notifications.notify(AppState::NotificationClass::Normal,
                             kPlaybackDeviceUnavailableCard);
        return;
    }
    // Past here the act is resting or not, and the clock is read only for a
    // rest that stands.
    if (!seq.waiting) return;
    if (monotonic_ms() < seq.launch_due_ms) return;
    // A DUE REST STANDS WHILE THE PREVIEW UPDATES (2026-10-18): the act's two
    // switches take the tab switch's trigger() tail, and where that dispatch went
    // asynchronous (a synthesis miss — the first audition after a marker
    // edit, a trim never rendered) the preview the play needs is still on its
    // way. The rest simply goes on standing, transport-live as every rest
    // is, until the preview lands: the completion
    // (complete_successful_buffer) rebinds under the stopped device — nothing
    // plays during a rest — and clears no sequence, so the act is still here
    // on the tick after it. Then the launch is attempted ONCE, and a refusal
    // (a render that failed: rare, carded on its own road) ends the act as
    // below. An interrupt in the meantime ends it as it ends any rest.
    if (app.active_audio_view == 'T' && target_render.is_updating()) return;
    // A DUE REST STANDS WHILE A SLIDE FLIES (architect 2026-12-03, of the
    // first play against the slide: "Yes, it should wait"; canvas_scroll.h's
    // THE SLIDE): the play waits for the act's own switch to land on the
    // glass, the rest going on standing as above; a slide landed at once (a
    // page, "Remove animations", the picture changed) releases it on the tick
    // that lands it. The first play's rest of zero is the one this bites; the
    // switch rest outlasts a slide.
    if (app.canvas_slide.live) return;
    const Phase phase    = seq.phase;
    const char  home_tab = seq.home_tab;
    // END THE REST BEFORE THE LAUNCH IS ATTEMPTED, and read the two fields
    // above first: this is the FIRED edge, the rest's phase (waiting = true)
    // giving way to the play's (waiting = false), and launch_phase writes the
    // play's phase itself before it launches and clears it again on a
    // refusal. The clear here still matters for the one refusal launch_phase
    // takes BEFORE its write — the preview gate, which past the wait above
    // means a preview that FAILED — and which must leave the act ENDED
    // rather than a due rest re-tried on every tick from here on. (The
    // launch body clears nothing; the user launches' clear is
    // launch_playback_from's, which the act's road never passes.)
    clear_audition_sequence(app);
    launch_phase(phase, home_tab);
}

bool GuiAbAudition::launch_phase(GuiAuditionSequence::Phase phase,
                                 char home_tab) {
    // RE-ASK THE PREVIEW GATE at every launch, not only at the press: this
    // launch has its own precondition and does not inherit the press-time
    // verdict — every launch follows a rest, and the rest after a switch
    // waited for the switch's own re-dispatch (fire_if_due), so past that
    // wait the one state this refuses is a preview whose render FAILED, and a
    // refusal here simply ends the act, the interrupt rule's own answer. A
    // target-view mutation landing after a play's natural end and before the
    // tick observes it is closed at the source: GuiTargetRender::trigger() clears the sequence UNCONDITIONALLY
    // on its target-view path, so such a mutation ends the act outright and
    // the tick hands the advance an Idle phase rather than reaching this line
    // against a stale or re-bound preview (the act's own two triggers run
    // while the sequence is Idle, ahead of their arms). The frame gate is
    // the launch body's, against the buffer this tab's trim produced.
    if (app.active_audio_view == 'T' && !target_render.preview_ready()) {
        return false;
    }
    // From the active tab's RESTING playhead — read, never written.
    const int64_t start = app.playhead_cursor_sample;
    // THE PLAY HALF'S NON-IDLE WRITE, AHEAD OF THE LAUNCH (architect
    // 2026-09-01): the launch body finds the act
    // standing on this phase, and the body clears no sequence on this road
    // (launch_bounded_audition runs none; the user launches' clear is
    // launch_playback_from's). The sequence is Idle at this line by
    // fire_if_due's construction, its one caller (2026-10-18), which
    // clears the rest before calling (start() arms the first play's rest
    // instead) — so this is a write onto Idle, not a re-arm. Nothing between
    // here and the launch body paints or dispatches, so the phase standing a
    // call earlier reaches no face and no fork. waiting = false is the whole
    // difference from arm_rest's write: the phase named here is SOUNDING, not
    // owed. Every `c` call the act makes precedes an arm — start's two the
    // first play's rest, the switch-back call the advance's — and every arm
    // precedes this write, so the header's ordering rule holds.
    app.audition_sequence.phase         = phase;
    app.audition_sequence.home_tab      = home_tab;
    app.audition_sequence.waiting       = false;
    app.audition_sequence.launch_due_ms = 0;
    if (!playback_lifecycle.launch_bounded_audition(start,
                                                    audition_span_frames())) {
        // A REFUSED LAUNCH ENDS THE ACT, as it always did — the tab staying
        // where it is, the interrupt rule's own answer, through the one
        // spelling of "the act is over".
        clear_audition_sequence(app);
        return false;
    }
    return true;
}
