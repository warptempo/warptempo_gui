#include "input_core.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <utility>

namespace {

// THE TOUCH WINDOW HAS NO DEADLINE (architect 2026-11-07: no hold, no
// stillness radius, no slow-start rule; the sweep is the TRIM arm lamp's).
// The window — Pending, the first contact down and
// nothing delivered — OPENS IN TWO PLACES ONLY (architect 2026-09-25: "zoom
// is not useful outside waveform", and a second finger's only use is the
// pinch): on the PAN ZONE. Anywhere else a down is the pointer ON CONTACT
// (touch_down's Idle arm). It is decided by GEOMETRY ALONE, never by a
// duration: a contact leaves it only by the SLOP CROSSING (the single-finger
// pan — or, with the TRIM lamp lit and no ctrl, the armed trim sweep), by
// its LIFT (the tap, however long the contact rested), or by a SECOND DOWN
// (the pinch). So no tick samples the window and a slow start is simply a
// pan that has not crossed yet.
//
// NOR CAN THE WINDOW COLLIDE WITH THE OTHER SURFACES' DOUBLE TAPS: a tap's
// whole burst delivers at the LIFT, so a double-click candidate is only ever
// seeded by a contact that has already left the glass.
//
// THE SLOP IS touch_slop_px_, a settable member whose default is the
// construction value kDefaultTouchSlopPx and whose live value the GUI pushes
// down, the platform's touch slop (set_touch_slop_px, input_core.h — the
// contract, its uses and
// the twin-gate invariant are all stated there, the value's owner being
// the door rather than this block).

} // namespace

// ---------------------------------------------------------------------------
// The ctrl bit
// ---------------------------------------------------------------------------

void GuiInputCore::set_ctrl(bool ctrl) {
    // THE ONE-FINGER NAV'S FORK READS THIS BIT (the nav frame's ctrl bit,
    // gui_input.h), so a ctrl edge under a live single-finger nav owes the
    // touch machine two deliveries, one on either side of the assignment.
    if (ctrl == mod_ctrl_) return;
    const bool single_nav_edge = touch_phase_ == TouchPhase::Nav &&
                                 touch_nav_single_;

    // MOTION STAGED UNDER THE OLD BIT IS DELIVERED UNDER IT (2026-09-25, the
    // S Pen's button): a single-finger nav frame STAGED for the touch_frame
    // boundary is motion made under the old ctrl bit, and the frame reads the
    // bit at delivery, so it is delivered HERE, while the bit still reads old
    // — a pan leg staged before the button went down pans, it does not zoom.
    // The nav cadence owes nothing else: the frame boundary finds the flag
    // clear.
    if (single_nav_edge && touch_nav_frame_dirty_) {
        touch_nav_frame_dirty_ = false;
        deliver_touch_nav_frame(/*deliver_even_if_no_op=*/false);
    }

    mod_ctrl_ = ctrl;

    // THE CTRL EDGE IS ANNOUNCED TO A LIVE SINGLE-FINGER NAV (2026-09-25):
    // one exempt frame carrying the NEW bit and no delta (the exemption at
    // set_touch_nav_hooks' update contract), so the GUI seats the one-finger
    // zoom's pivot and paints its stem at a ctrl-down, and clears both at a
    // ctrl-up, AT THE EDGE, which a finger standing still would otherwise
    // never produce. Gated on the latch: an unlatched single nav has
    // delivered nothing, and its first frame reads the new bit anyway.
    if (single_nav_edge && touch_nav_latched_)
        deliver_touch_nav_frame(/*deliver_even_if_no_op=*/true);

}

GuiInputState GuiInputCore::current_mods() const {
    GuiInputState s;
    s.ctrl = mod_ctrl_;
    // The logical left button is the touch translation's hold. Drags consult
    // this bit on motion; without it a touch drag tears on the first motion
    // event.
    s.primary_button_held = touch_left_held_;
    return s;
}

// ---------------------------------------------------------------------------
// Pointer event handlers
// ---------------------------------------------------------------------------

void GuiInputCore::pointer_enter(double x, double y) {
    pointer_focus_at(x, y);
    // Synthesize a motion delivery so consumers register the pointer
    // as present at the entry coordinates. Matches how most clients
    // treat enter — the first "the pointer is here" notification.
    deliver_motion(GuiPointerPlace::at(pointer_x_, pointer_y_));
}

void GuiInputCore::pointer_focus_at(double x, double y) {
    // The enter's focus and position, and nothing delivered (the contract and
    // its one caller are at the declaration).
    pointer_focused_ = true;
    pointer_x_ = x;
    pointer_y_ = y;
}

void GuiInputCore::pointer_leave() {
    pointer_focused_ = false;
    // Fire the leave hook: no motion arrives while the pen hovers nowhere, so
    // without this a marker would keep its hover, and the hover line its
    // place, after the pen left. The hook owns the erase damage, and main.cpp's hook body is the
    // authoritative list of what it clears. No reason is handed: every fire
    // reads alike (THE POINTER LEAVE'S THREE FIRES, input_core.h).
    if (pointer_left_hook_)
        pointer_left_hook_();
}

void GuiInputCore::pointer_motion(double x, double y) {
    pointer_x_ = x;
    pointer_y_ = y;
    deliver_motion(GuiPointerPlace::at(x, y));
}

void GuiInputCore::deliver_motion(const GuiPointerPlace& at) {
    // The funnel for every motion that carries a REAL position (the caller
    // classes are at the declaration): the GUI sees the ordinary delivery.
    if (on_motion_) on_motion_(at, current_mods());
}

// ---------------------------------------------------------------------------
// Touch event handlers (the finger as the pointer, the WINDOWED MODEL;
// architect 2026-08-12)
//
// The phase machine, the translation contract and the AUTHORITATIVE edge
// inventory live at the touch state block in input_core.h; each body
// below states only its own clause. The GUI sees ordinary pointer deliveries
// (one finger), the touch-nav hooks (the pan and the pinch) or the region
// hooks (the armed trim sweep) and nothing else.
// ---------------------------------------------------------------------------

void GuiInputCore::resolve_touch_window_to_pointer() {
    // Pending -> Pointer, delivering what the window withheld: the synthesized
    // entry motion at the ORIGINAL down point (the pointer enter's own shape —
    // the first "the pointer is here" notification), the left press there, and
    // any queued motion. Shared by both pointer resolutions: the OFF-ZONE
    // DOWN (on contact, 2026-09-25 — off the pan zone no window opens) and
    // the TAP, which reaches here at its lift from the zone's window, while
    // its other resolution goes elsewhere (the crossing to single-finger nav
    // or the armed sweep). The
    // tap's caller delivers the release and the focus-forked translation end
    // itself (deliver_touch_translation_end), immediately after.
    touch_phase_ = TouchPhase::Pointer;
    // THE HOLD BIT GOES UP BEFORE THE ENTRY MOTION: the finger has factually
    // been down since the window opened, so EVERY delivery in this burst —
    // the entry motion included — reads primary_button_held through
    // current_mods().
    touch_left_held_ = true;
    // Touch positions are fractional on real panels; every delivery hands
    // the real position with the pixel that contains it (GuiPointerPlace::at,
    // the one owner).
    const GuiPointerPlace down =
        GuiPointerPlace::at(touch_down_x_, touch_down_y_);
    deliver_motion(down);
    if (on_button_press_)
        on_button_press_(down, current_mods(), touch_down_event_ms_);
    // The queued motion: the tap's sub-slop drift (the two on-contact
    // resolutions have none — the contact has not moved yet), the finger's
    // latest position, delivered after the press so it reaches the lift's
    // release where the finger actually was.
    // WHAT THE WINDOW CALLED A TAP IS A TAP ON THE GUI'S SIDE BY CONSTRUCTION
    // (architect 2026-11-15, the no-grid arc): the window's slop test runs on
    // the real travel (touch_motion's Pending arm) and the GUI's press gates
    // measure the SAME real travel against the same number (the twin-gate
    // invariant at set_touch_slop_px; travel_passes_slop), so a
    // drift this window kept under the slop is under the GUI's gate too and
    // is delivered as it is.
    if (touch_window_moved_ &&
        (touch_last_x_ != touch_down_x_ || touch_last_y_ != touch_down_y_))
        deliver_motion(GuiPointerPlace::at(touch_last_x_, touch_last_y_));
    touch_window_moved_         = false;
    touch_frame_motion_pending_ = false;
}

void GuiInputCore::resolve_touch_window_to_single_nav() {
    // Pending -> Nav with ONE finger (the phone model's slop-crossing arm;
    // contract at the declaration): the finger drags the pan, and NOTHING
    // pointer-shaped starts — no entry motion, no press, the touch hold never
    // raised. The seed is the two-finger seed's own shape measured from the
    // DOWN point, unlatched with last_cx still holding the start, so the
    // first delivered frame runs deliver_touch_nav_frame's ordinary latch
    // test — the crossing position already passed travel_passes_slop from
    // the same down point — and FOLDS the whole accumulated delta. The
    // distance fields stay 0.0 and the pair's scale tests are not asked:
    // the ratio guard delivers 1.0 (no zoom from one finger); the GUI body's
    // one fork on the finger count is
    // the pan-or-zoom fork itself — one finger pans, two fingers zoom.
    touch_phase_      = TouchPhase::Nav;
    touch_nav_single_ = true;
    touch_nav_id2_    = 0;
    touch_nav_x1_     = touch_last_x_;
    touch_nav_y1_     = touch_last_y_;
    touch_nav_x2_ = touch_nav_y2_ = 0.0;
    touch_nav_start_cx_ = touch_nav_last_cx_ = touch_down_x_;
    touch_nav_start_cy_ = touch_nav_last_cy_ = touch_down_y_;
    touch_nav_start_dist_ = touch_nav_last_dist_ = 0.0;
    touch_nav_latched_     = false;
    touch_nav_scaling_     = false;
    touch_nav_delivered_   = false;
    // The crossing motion is staged for the frame boundary, the Nav cadence.
    touch_nav_frame_dirty_ = true;
    touch_window_moved_    = false;
}

void GuiInputCore::resolve_touch_window_to_region() {
    // Pending -> Region (THE ARMED SWEEP, architect 2026-11-07; contract at
    // the declaration): the contact CROSSED THE SLOP on the pan
    // zone with a sweep lamp lit (TRIM, or ADD SEL, 2026-11-10) and no
    // ctrl, so it now DRIVES THE REGION FORMER through the region hooks and
    // NOTHING pointer-shaped starts — no entry motion, no press, the touch
    // hold never raised (the single-nav model, not the Pointer one). The
    // begin fires at the DOWN point — the lit lamp's former's press half runs
    // there (TRIM's deselect and drag arm, NO playhead seat, the trim's
    // writers never move it; ADD SEL's snapshot and arm, no
    // deselect), so the span anchors where the contact landed — and the crossing
    // position is the gesture's own first leg, staged for the frame
    // boundary.
    touch_phase_ = TouchPhase::Region;
    if (touch_region_begin_hook_)
        touch_region_begin_hook_(
            GuiPointerPlace::at(touch_down_x_, touch_down_y_));
    touch_region_frame_dirty_ =
        touch_window_moved_ &&
        (touch_last_x_ != touch_down_x_ || touch_last_y_ != touch_down_y_);
    touch_window_moved_ = false;
}

void GuiInputCore::flush_touch_frame_motion() {
    // Pointer-phase motion is coalesced to the touch_frame boundary, and a
    // button delivery in the same frame must see the latest position first
    // (delivered while the hold still reads held, so the motion takes the
    // live-drag path).
    // THE INVARIANT, stated once here (the flush owner): the staged motion is
    // the FINGER's own, so every end of the touch translation FLUSHES it
    // rather than clearing it — end_touch_left_hold flushes UNCONDITIONALLY,
    // ahead of its delivery. The only bare
    // clears of touch_frame_motion_pending_ are resets of state already
    // flushed or never deliverable: the resolution's replay tail (Pending
    // never stages this flag) and forget_touch_state (which runs after the
    // hard-end contract has already ended the hold through the flush here).
    if (touch_frame_motion_pending_) {
        deliver_motion(GuiPointerPlace::at(touch_last_x_, touch_last_y_));
    }
    touch_frame_motion_pending_ = false;
}

bool GuiInputCore::end_touch_left_hold(bool clean_release) {
    if (!touch_left_held_) return false;
    // The staged TOUCH motion flushes UNCONDITIONALLY, before the delivery
    // and while this bit still reads held: the finger's final position is
    // owed to on_motion (the invariant at flush_touch_frame_motion, the flush
    // owner). Then clear; then deliver at the owner's last position.
    flush_touch_frame_motion();
    // WHAT is delivered FORKS ON clean_release,
    // and the fork is one line at the bottom of this body:
    //   * CLEAN (the finger's own lift, and nothing else) —
    //     the left RELEASE: the press was a click, and every act-at-lift
    //     surface runs.
    //   * ABNORMAL (THE HARD ENDS, 2026-08-29 — a touch the system
    //     takes away is not a click unless it moved; the arm is at
    //     hard_end_touch_stream) — the product's own LOST-BUTTON
    //     edge instead: the hold bit drops here exactly as it does on a clean
    //     end, so nothing sticks, and the GUI is told through a MOTION at the
    //     finger's last position carrying `primary_button_held` false. That is
    //     the spelling every gesture already answers (the button-lost arms in
    //     GuiInputHandler::on_motion, and the force-end finalizer's own rule):
    //     a MOVED drag finalizes like a release, an UNMOVED press commits
    //     NOTHING FURTHER — no click act still owed and no double-click
    //     seed, since those are the RELEASE's and no release is delivered. NOTHING
    //     FURTHER RATHER THAN NOTHING (2026-08-17): a resolved MARKER touch
    //     has already run its click act at the synthesized PRESS, and this
    //     abnormal end drops the pending ALONE and leaves that committed click
    //     — the selection, the land, the playback stop — standing (the
    //     pending_marker_press arm at input_pointer.cpp's on_motion). That is
    //     the recorded accepted cost of press-time acting, undo the mitigation;
    //     the surfaces that still commit nothing at an unmoved press are the
    //     ones whose act was never owed until the lift, the nav surface's
    //     deferred click among them. The ruling is the architect's
    //     (2026-08-29): an edge back-swipe that began on the waveform or the
    //     trim bar would otherwise run the deferred click (a placement, the
    //     lower half's play) or the bar's bound set on its way out of the
    //     app, a clean release speaking for a lift that never happened.
    //     So the promise is flat: an abnormal end ends every arm the
    //     vanished press could have committed, because the finger that
    //     armed them is not going to lift — the HARD ENDS included, where
    //     the window system took it.
    const bool deliver = clean_release ? on_button_release_ != nullptr
                                       : on_motion_ != nullptr;
    touch_left_held_ = false;
    if (deliver) {
        const GuiPointerPlace last =
            GuiPointerPlace::at(touch_last_x_, touch_last_y_);
        if (clean_release)
            on_button_release_(last, current_mods(), touch_up_event_ms_);
        else
            deliver_motion(last);   // the button-lost edge (the fork above)
    }
    // The return is the END'S OWN EDGE: every caller ends the
    // translation through deliver_touch_translation_end, which acts iff the
    // end was delivered.
    return deliver;
}

void GuiInputCore::deliver_touch_translation_end(bool clean_release) {
    // The end's own edge first: with no hold standing nothing below fires.
    // clean_release is passed straight through and decides only WHAT that edge
    // delivers — the left release, or the lost-button motion a hard end needs
    // (the fork and its whole rationale are at end_touch_left_hold). Everything
    // below is shared verbatim: whichever end it was, the finger is no longer
    // the pointer, and the fork below answers where the pointer now IS.
    if (!end_touch_left_hold(clean_release)) return;
    // THE END FORKS ON POINTER FOCUS: the finger ceasing to BE the pointer —
    // its lift, or a hard end taking it away — means the unified pointer is
    // now wherever the hovering pen is, or nowhere:
    //   * pointer FOCUSED (pointer_enter / pointer_leave, which touch never
    //     writes, and the Android pen's lift through pointer_focus_at — the
    //     pen goes on hovering where it lifted, architect 2026-10-07, so its
    //     lift is no leave and the position below is the lift's) — synthesize
    //     an ordinary MOTION at its last platform-tracked position
    //     (pointer_x_/pointer_y_, the hovering pen's own fields under the
    //     recorded split) INSTEAD of the leave: the motion re-derives hover
    //     from truth. It runs the ordinary motion path WHOLE — deliberately
    //     unmarked, so every consequence of the pointer standing there is the
    //     standing rules' own; suppression would need a "restore" mark on the
    //     motion, a device branch in spirit (the judgment's one record).
    //   * pointer NOT focused — the leave: no pen hovers in the window, so
    //     the contact ending IS the pointer leaving, the lift's and the hard
    //     end's alike (the leave carries no reason: every fire reads alike,
    //     input_core.h's THE POINTER LEAVE'S THREE FIRES).
    // The mods are current_mods() at delivery: the touch bit is already down,
    // so the motion honestly reads unheld — an ordinary resting motion.
    // THIS IS THE ONE DELIBERATE TOUCH-SIDE READER OF pointer_focused_ (the
    // state block's recorded split): it asks where the pointer now is and
    // gates no touch delivery.
    if (pointer_focused_) {
        // The hovering pen's own position again (deliver_motion's contract).
        deliver_motion(GuiPointerPlace::at(pointer_x_, pointer_y_));
        return;
    }
    if (pointer_left_hook_) pointer_left_hook_();
}

void GuiInputCore::touch_down(int32_t id, double x, double y,
                              GuiTouchTool tool, int64_t event_ms) {
    ++touch_point_count_;
    switch (touch_phase_) {
        case TouchPhase::Idle:
            // The FIRST contact: remember {id, tool, position} and ask the
            // surface questions once. Whether a WINDOW opens at all is their
            // answer (the constants above own the rationale): on the pan zone
            // it does and NOTHING is delivered yet; anywhere else the down
            // resolves to the pointer here, on contact.
            touch_phase_     = TouchPhase::Pending;
            touch_owner_id_  = id;
            touch_owner_tool_ = tool;
            touch_down_event_ms_ = event_ms;
            touch_down_x_ = touch_last_x_ = x;
            touch_down_y_ = touch_last_y_ = y;
            touch_window_moved_ = false;
            // The PAN-ZONE answer is captured ONCE, here at the down (the
            // phone model): it decides whether the window opens, and the
            // window's slop crossing and second-down arm fork on it. Surface
            // geometry only, by the query's contract. Null hook = no pan
            // surface.
            touch_down_in_pan_zone_ =
                touch_pan_zone_hook_ &&
                touch_pan_zone_hook_(GuiPointerPlace::at(x, y));
            // THE ON-CONTACT RESOLUTION — the third clause (content acts the
            // moment its identity is certain): EVERY DOWN OFF THE PAN ZONE
            // (architect 2026-09-25, for
            // the pen and the finger alike: "zoom is not useful outside
            // waveform", and the second finger's only use is the pinch).
            // Nothing a window could decide is meant there — no pan, no
            // armed sweep, no pinch — so the press is the pointer's at the
            // down: a flag selects and lands, a trim endcap or the bridge
            // grabs, all with no wait, and the finger's
            // motion from here is the pointer's own drag (the GUI's
            // press-becomes-drag gate, the slop's twin, decides it). A second contact landing from
            // here is ignored (the Pointer arm below). Nothing is queued (the
            // contact has not moved).
            if (!touch_down_in_pan_zone_) resolve_touch_window_to_pointer();
            break;
        case TouchPhase::Pending: {
            if (id == touch_owner_id_) break;  // protocol nonsense; ignore
            // A SECOND contact inside the window, the zone's (the one place a
            // window opens): it is the two-finger navigation gesture, and no
            // press was ever delivered — nothing to unwind, which is the
            // window's whole purpose there (the jump-free pinch; architect
            // 2026-09-25, "zoom is not useful outside waveform"). AND THE PEN
            // IS NEVER A PINCH MEMBER (the
            // same ruling's third amendment), in either order: a finger
            // landing beside a pen's window, or a pen beside a finger's, is
            // ignored the same way, so a hand resting on the glass while the
            // pen draws changes nothing. The owner's window runs on either
            // way. (A pinch whose FIRST finger lands on the waveform and
            // whose second lands off it still zooms: the first contact's
            // zone answer governs.)
            if (!touch_down_in_pan_zone_ ||
                touch_owner_tool_ == GuiTouchTool::Pen ||
                tool == GuiTouchTool::Pen)
                break;
            // The pair is seeded from the
            // owner's latest position and the new point; the scale's
            // reference span (stock's mInitialSpan at ACTION_POINTER_DOWN)
            // and the per-frame delta basis both start here, the scale not
            // begun. touch_nav_single_
            // is set EXPLICITLY at every Nav entry (here, the single-finger
            // resolve, and the single-finger upgrade): a normal nav end does
            // not run the one forget, so a stale flag from a finished
            // single-finger pan would otherwise leak into the next gesture.
            touch_phase_      = TouchPhase::Nav;
            touch_nav_single_ = false;
            touch_nav_id2_    = id;
            touch_nav_x1_  = touch_last_x_;
            touch_nav_y1_  = touch_last_y_;
            touch_nav_x2_  = x;
            touch_nav_y2_  = y;
            const double cx = 0.5 * (touch_nav_x1_ + touch_nav_x2_);
            const double cy = 0.5 * (touch_nav_y1_ + touch_nav_y2_);
            const double d  = std::hypot(touch_nav_x2_ - touch_nav_x1_,
                                         touch_nav_y2_ - touch_nav_y1_);
            touch_nav_start_cx_   = touch_nav_last_cx_   = cx;
            touch_nav_start_cy_   = touch_nav_last_cy_   = cy;
            touch_nav_start_dist_ = touch_nav_last_dist_ = d;
            touch_nav_latched_     = false;
            touch_nav_scaling_     = false;
            touch_nav_delivered_   = false;
            touch_nav_frame_dirty_ = false;
            break;
        }
        case TouchPhase::Pointer:
            // A SECOND contact during a live translation is IGNORED whole —
            // recorded (the count above), not routed, whether the first has
            // moved or not (architect 2026-09-25: a pinch is admitted only
            // from the pan zone's window, and a live translation lies off
            // the zone by construction — the zone's one road here is the tap,
            // which ends in the same call). The first contact's press, drag
            // or hold simply continues.
            break;
        case TouchPhase::Nav:
            // THE PEN IS NEVER A PINCH MEMBER here either (2026-09-25): a
            // finger landing while the pen pans or zooms, or a pen landing
            // beside a panning finger, is ignored like a third finger and the
            // single-finger gesture runs on.
            if (touch_nav_single_ && id != touch_owner_id_ &&
                touch_owner_tool_ != GuiTouchTool::Pen &&
                tool != GuiTouchTool::Pen) {
                // THE UPGRADE (the phone model): a second finger landing
                // during single-finger nav upgrades it to the two-finger
                // gesture IN PLACE — a transform, not an end (the end hook is
                // not owed here; the eventual end commits the whole stream).
                // The delta bases REBASE to the join: the centroid jumps from
                // the finger to the pair's midpoint, and folding that jump
                // would pan by half the finger gap, so last_cx takes the join
                // centroid and the distance basis starts at the join (zoom
                // relative to the join — the ruled semantics). THE PAIR'S
                // SCALE STARTS UNBEGUN AT THE JOIN, its reference the join's
                // span (stock's ACTION_POINTER_DOWN, a configuration change,
                // re-seats mInitialSpan; the tests at
                // deliver_touch_nav_frame), so no ratio reaches the view
                // before stock's begin; the pan's latch carries for a later
                // downgrade. An undelivered staged single-finger frame is
                // DROPPED by the rebase — a sub-frame sliver the join
                // supersedes (the edge inventory's upgrade clause).
                touch_nav_single_ = false;
                touch_nav_id2_    = id;
                touch_nav_x2_     = x;
                touch_nav_y2_     = y;
                const double cx = 0.5 * (touch_nav_x1_ + touch_nav_x2_);
                const double cy = 0.5 * (touch_nav_y1_ + touch_nav_y2_);
                const double d  = std::hypot(touch_nav_x2_ - touch_nav_x1_,
                                             touch_nav_y2_ - touch_nav_y1_);
                touch_nav_start_cx_   = touch_nav_last_cx_   = cx;
                touch_nav_start_cy_   = touch_nav_last_cy_   = cy;
                touch_nav_start_dist_ = touch_nav_last_dist_ = d;
                touch_nav_scaling_     = false;
                touch_nav_frame_dirty_ = false;
            }
            // Otherwise a third finger (or a pen-side second contact) is
            // ignored — recorded (the count above), not routed: mid-gesture
            // finger-count changes do not mutate a committed gesture (the
            // any-end-commits family).
            break;
        case TouchPhase::Region:
            // A second finger during the armed sweep is IGNORED whole —
            // recorded (the count above), not routed: a committed gesture,
            // the moved-drag rule's family (the edge inventory's clause).
            break;
        case TouchPhase::Drain:  // fingers landing mid-drain are ignored
            break;
    }
}

void GuiInputCore::touch_up(int32_t id, int64_t event_ms) {
    if (touch_point_count_ > 0) --touch_point_count_;
    touch_up_event_ms_ = event_ms;
    switch (touch_phase_) {
        case TouchPhase::Idle:
            break;
        case TouchPhase::Pending:
            if (id != touch_owner_id_) break;  // an ignored contact's own up;
                                                // the owner's falls through
            // A TAP: the finger lifted inside the window, so the whole burst
            // delivers now — the resolution's enter-motion + press (+ any
            // queued sub-slop motion), then the Pointer arm below adds the
            // release and the focus-forked translation end immediately after.
            resolve_touch_window_to_pointer();
            [[fallthrough]];
        case TouchPhase::Pointer:
            if (id != touch_owner_id_) break;  // an ignored finger lifting
            // end_touch_left_hold flushes the staged motion unconditionally
            // (the invariant at flush_touch_frame_motion), so there is
            // nothing to clear here — a bare clear at this site would be the
            // swallow the flush owner forbids.
            // THE TRANSLATION END RIDES THE RELEASE'S OWN EDGE, and
            // it FORKS on pointer focus — the ordinary leave when no pen
            // hovers in the window, a restore MOTION at the pen's own position
            // when one does (the pen's lift off an empty glass). The fork and
            // the rationale live at deliver_touch_translation_end, the one
            // owner this site and the hard end call. THE LIFT IS A CLEAN END, AND SINCE
            // 2026-08-29 IT IS THE ONLY ONE — the finger really did leave, so
            // its press was a click and every act-at-lift surface is owed its
            // act, while the hard end, where no finger left, passes false; the
            // fork is at end_touch_left_hold.
            deliver_touch_translation_end(/*clean_release=*/true);
            touch_phase_ = touch_point_count_ > 0 ? TouchPhase::Drain
                                                  : TouchPhase::Idle;
            break;
        case TouchPhase::Nav:
            // Single-finger nav: only the owner exists (the !single term is
            // the dormant-id2 guard, as at the motion arm).
            if (id != touch_owner_id_ &&
                (touch_nav_single_ || id != touch_nav_id2_))
                break;
            if (!touch_nav_single_) {
                // THE DOWNGRADE (architect 2026-08-14, the one-model ruling:
                // "add the zoom modifier at any time, drop it at any time" —
                // the second finger IS the zoom modifier, so lifting it
                // CONTINUES the gesture as the single-finger pan on the
                // survivor instead of ending it; the upgrade's own
                // justification — two fingers cannot land on the same frame,
                // so the upgrade is the pinch's only way in — stands
                // beside it). The upgrade's rebase in reverse: the
                // delta basis re-seats on the SURVIVOR'S current position, so
                // the next frame's dx measures from the survivor itself
                // rather than folding the centroid's half-gap jump off the
                // pair midpoint; the distance basis drops to the
                // single-finger degenerate 0.0 (the ratio guard then delivers
                // 1.0 — no zoom from one finger), and the pair's scale ends
                // with the pair (stock's ACTION_POINTER_UP ends a scale in
                // progress). THE LATCH STATE CARRIES — a gesture whose scale
                // began is live, and re-latching would freeze the pan for
                // another slop's travel — while a still-unlatched pair (its
                // scale never begun) re-seats its latch reference at the
                // survivor, the upgrade's own unlatched shape mirrored.
                // Transitions repeat freely within one contact stream —
                // 1→2→1→2 through the upgrade and this — and a THIRD
                // finger stays ignored across a downgrade (it can join only
                // by lifting and pressing again, a fresh second-down).
                // NO RE-JOIN WINDOW, considered and RULED OUT (architect
                // 2026-08-14): a panel that momentarily drops a contact
                // mid-pinch would silently become a pan for that gap, and a
                // grace window re-admitting the returning finger was weighed
                // — "I'd test on the ROADOM, and then if it does occasionally
                // drop a finger, I'd still weigh how cumbersome that is
                // against the mitigation for a potentially non-existent
                // defect." Do not build one without field evidence.
                //
                // THE PAIR'S STAGED FRAME DELIVERS FIRST, and this is the ONE
                // place the downgrade DIVERGES from the upgrade it otherwise
                // mirrors. On the upgrade an undelivered single-finger sliver
                // is dropped because the join's new basis SUPERSEDES it — a
                // fragment of a mode that is over. Here the staged frame is
                // the PAIR'S OWN COMPLETED MOTION, measured between two
                // fingers that were both still down, and nothing supersedes
                // it: the backend delivers an up event's whole snapshot as
                // motion and then the up, before the touch_frame that closes
                // the batch (platform_android.cpp's up arm), so when the pair
                // breaks this site takes the first up with the pinch's last —
                // often only — motion still staged, and dropping it
                // left the second up calling end_touch_nav_gesture with
                // nothing to deliver (a short pinch then did nothing at all,
                // a long one lost its final zoom step). THE ORDERING: deliver
                // while the pair geometry is still intact — both positions
                // live and touch_nav_single_ still false, so the frame
                // carries the PAIR's centroid and distance ratio — and only
                // then rebase. The rebase cannot double-apply any of it,
                // because the delivery's own last_cx_/last_dist_ writes are
                // OVERWRITTEN below by the survivor's position and the
                // degenerate 0.0: the next single-finger frame measures dx
                // from the survivor itself and its ratio guard delivers 1.0.
                // A pair whose scale has not begun delivers nothing here
                // (the scale tests return, unless this very frame begins
                // it), which leaves the still-unlatched re-seat below
                // exactly as it was.
                if (touch_nav_frame_dirty_) {
                    touch_nav_frame_dirty_ = false;
                    deliver_touch_nav_frame(
                        /*deliver_even_if_no_op=*/false);
                }
                if (id == touch_owner_id_) {
                    touch_owner_id_ = touch_nav_id2_;
                    touch_nav_x1_   = touch_nav_x2_;
                    touch_nav_y1_   = touch_nav_y2_;
                }
                touch_nav_single_  = true;
                touch_nav_scaling_ = false;
                touch_nav_id2_     = 0;
                touch_nav_x2_ = touch_nav_y2_ = 0.0;
                touch_nav_start_cx_   = touch_nav_last_cx_   = touch_nav_x1_;
                touch_nav_start_cy_   = touch_nav_last_cy_   = touch_nav_y1_;
                touch_nav_start_dist_ = touch_nav_last_dist_ = 0.0;
                // AND THE TRANSITION ANNOUNCES ITSELF, even where nothing
                // moved. The GUI learns the pinch is over from a delivered
                // frame ARRIVING not-two-finger — that is the seat's whole
                // clear road (apply_touch_nav_update's leading line, and
                // TouchNavZoomState's lifecycle) — but a survivor that does
                // not move produces no such frame: its next frames carry
                // dx 0.0 and ratio 1.0 and die at the exact-no-op return
                // below, so the dead pinch's pivot stayed seated and its
                // stem stayed painted under one finger, and a second finger
                // landing elsewhere pinched about the OLD song point. So the
                // downgrade itself delivers ONE single-finger frame, exempt
                // from that return and from nothing else: it is measured
                // AFTER the rebase, so it carries the survivor's own
                // centroid with dx 0.0 and ratio 1.0 by construction (the
                // rebase wrote last_cx_/last_dist_ to exactly those bases) —
                // an honest statement of the new geometry that applies
                // nothing, seats nothing and consumes no double-click
                // candidate, because the GUI's own no-op return sits above
                // that clear. It stays inside the update hook's vocabulary:
                // the end hook is still NOT owed here (a downgrade is a
                // transform, not an end) and no hook member was added.
                // GATED ON A PRIOR DELIVERY, which is exactly the condition
                // under which the GUI can be holding a seat at all (a seat
                // exists only where a frame was delivered, and so does the
                // pan's): a gesture that delivered nothing announces nothing
                // and still costs the GUI nothing, and
                // this call cannot latch a gesture that never latched — the
                // latch arm measures the survivor against the bases the
                // rebase just seated on it, which are zero on both axes.
                // THE ANNOUNCEMENT IS MARKED REBASED (GuiTouchNavFrame::
                // rebased): a pan seated before an upgrade whose pair never
                // began its scale has had no frame to clear its seat, and the
                // survivor's centroid is a new basis, so the GUI drops the
                // pan's seat on it and the survivor's first motion seats
                // afresh — no jump by the finger gap or by the pair's travel.
                if (touch_nav_delivered_)
                    deliver_touch_nav_frame(/*deliver_even_if_no_op=*/true,
                                            /*rebased=*/true);
                break;
            }
            // The LAST nav finger lifting ENDS the gesture (any end commits).
            // The finger's own lift DELIVERS the staged dirty frame first (the
            // end split's finger-up clause, at end_touch_nav_gesture). No
            // release and no translation end: a nav gesture never held the
            // logical button (no nav entry delivers a press).
            end_touch_nav_gesture(/*deliver_final_frame=*/true);
            touch_phase_ = touch_point_count_ > 0 ? TouchPhase::Drain
                                                  : TouchPhase::Idle;
            break;
        case TouchPhase::Region:
            if (id != touch_owner_id_) break;  // an ignored finger lifting
            // The owner's lift ends the armed sweep: the staged dirty
            // frame delivers first (the user's own final leg — the nav
            // finger-up's model), then region_end (any end commits — the
            // former's release regime, at end_touch_region_gesture). No
            // release and no translation end: nothing pointer-shaped ever
            // started.
            end_touch_region_gesture(/*deliver_final_frame=*/true);
            touch_phase_ = touch_point_count_ > 0 ? TouchPhase::Drain
                                                  : TouchPhase::Idle;
            break;
        case TouchPhase::Drain:
            break;
    }
    if (touch_phase_ == TouchPhase::Drain && touch_point_count_ == 0)
        touch_phase_ = TouchPhase::Idle;
}

void GuiInputCore::touch_motion(int32_t id, double x, double y) {
    switch (touch_phase_) {
        case TouchPhase::Pending:
            if (id != touch_owner_id_) break;
            touch_last_x_ = x;
            touch_last_y_ = y;
            touch_window_moved_ = true;
            // Motion beyond the slop resolves the window — its one road short
            // of the lift and the second down, the window having no deadline
            // (the constants block) — and FORKS: on the pan surface (the one
            // place a window opens, touch_down's Idle arm) the drag IS the
            // single-finger nav (the
            // phone model — the pan, or under the ctrl bit the one-finger
            // zoom; no press ever delivered) UNLESS A SWEEP LAMP IS LIT AND
            // NO CTRL STANDS, when it is THE ARMED SWEEP (architect
            // 2026-11-07: the region former from the down point,
            // the sweep_armed query at set_touch_nav_hooks, asked here at the
            // crossing; the barrel-held drag stays the one-finger zoom, lamp
            // or not). ONE FORK FOR BOTH SWEEPS: the query answers for the
            // TRIM lamp or the ADD SEL lamp (architect 2026-11-10), and
            // which former the Region phase drives is the GUI's
            // begin's choice, not this machine's.
            if (travel_passes_slop(touch_down_x_, touch_down_y_, x, y,
                                   touch_slop_px_)) {
                if (!mod_ctrl_ && touch_sweep_armed_hook_ &&
                         touch_sweep_armed_hook_())
                    resolve_touch_window_to_region();
                else
                    resolve_touch_window_to_single_nav();
            }
            break;
        case TouchPhase::Pointer:
            if (id != touch_owner_id_) break;   // ignored fingers stay ignored
            touch_last_x_ = x;
            touch_last_y_ = y;
            // Coalesced to the touch_frame boundary — the pointer-frame
            // precedent: a panel can report at sensor rate, and the strip
            // drag's synchronous per-event repaint wants one delivery per
            // frame. Button deliveries flush this first.
            touch_frame_motion_pending_ = true;
            break;
        case TouchPhase::Nav:
            if (id == touch_owner_id_) {
                touch_nav_x1_ = x;
                touch_nav_y1_ = y;
            } else if (!touch_nav_single_ && id == touch_nav_id2_) {
                // The !single guard: id2 is 0 while one finger navigates, and
                // 0 is a real id on some compositors — protocol nonsense must
                // not write the dormant second-finger fields.
                touch_nav_x2_ = x;
                touch_nav_y2_ = y;
            } else {
                break;                          // a third finger's motion
            }
            touch_nav_frame_dirty_ = true;
            break;
        case TouchPhase::Region:
            if (id != touch_owner_id_) break;   // ignored fingers stay ignored
            touch_last_x_ = x;
            touch_last_y_ = y;
            // The Nav dirty-frame cadence: one region_update per touch_frame.
            touch_region_frame_dirty_ = true;
            break;
        case TouchPhase::Idle:
        case TouchPhase::Drain:
            break;
    }
}

void GuiInputCore::touch_frame() {
    // The per-frame drain: one motion delivery (Pointer), one nav update
    // (Nav) or one region update (Region) per logical touch frame, whatever
    // the sensor rate.
    if (touch_phase_ == TouchPhase::Pointer) {
        flush_touch_frame_motion();
    } else if (touch_phase_ == TouchPhase::Nav && touch_nav_frame_dirty_) {
        touch_nav_frame_dirty_ = false;
        deliver_touch_nav_frame(/*deliver_even_if_no_op=*/false);
    } else if (touch_phase_ == TouchPhase::Region &&
               touch_region_frame_dirty_) {
        touch_region_frame_dirty_ = false;
        if (touch_region_update_hook_)
            touch_region_update_hook_(
                GuiPointerPlace::at(touch_last_x_, touch_last_y_));
    }
}

void GuiInputCore::deliver_touch_nav_frame(bool deliver_even_if_no_op,
                                           bool rebased) {
    // SINGLE-FINGER NAV (the phone model) forks these three reads and the
    // latch: the finger is the centroid and the distance stays 0.0, so the
    // ratio guard delivers 1.0 and the pair's ratio gives one finger no zoom
    // (the barrel's zoom is its own, the GUI's stylus_scale_step on the
    // frame's y); the pair asks the scale detector's tests instead of the
    // travel latch.
    // Everything downstream is shared.
    const double cx   = touch_nav_single_
                            ? touch_nav_x1_
                            : 0.5 * (touch_nav_x1_ + touch_nav_x2_);
    const double cy   = touch_nav_single_
                            ? touch_nav_y1_
                            : 0.5 * (touch_nav_y1_ + touch_nav_y2_);
    const double dist = touch_nav_single_
                            ? 0.0
                            : std::hypot(touch_nav_x2_ - touch_nav_x1_,
                                         touch_nav_y2_ - touch_nav_y1_);
    bool announce = deliver_even_if_no_op;
    if (!touch_nav_single_) {
        // THE PAIR IS ANDROID'S SCALE DETECTOR (architect 2026-11-30: "just
        // make sure these are proportional to andoird sotkc"; stock,
        // ScaleGestureDetector.onTouchEvent and its public constructor, the
        // span slop getScaledTouchSlop() * 2 and the minimum span
        // getScaledMinimumScalingSpan()). For two pointers its span is the
        // distance between them (twice each one's deviation from the focus,
        // hypot of the two axes), which is `dist` above. THE TWO TESTS, as
        // stock writes them:
        //   * A SCALE IN PROGRESS ENDS where the span falls under the
        //     minimum span (span < minSpan), and the span there becomes the
        //     reference a new begin is measured from (mInitialSpan = span).
        //     The frame delivers nothing: no ratio reaches the view.
        //   * A SCALE BEGINS where the span is at least the minimum span AND
        //     has changed from the reference by MORE than the span slop
        //     (span >= minSpan && |span - mInitialSpan| > mSpanSlop), the
        //     reference being the span at the pair's forming — the second
        //     down or an upgrade's join, stock's ACTION_POINTER_DOWN
        //     re-seating mInitialSpan. Stock's begin re-seats the previous
        //     span on the current one (mPrevSpan = mCurrSpan = span), so the
        //     travel to the begin is not applied: the ratio counts from the
        //     begin frame. That frame is delivered whatever its deltas — the
        //     pair's onScaleBegin, where the GUI seats the pinch's pivot
        //     (apply_touch_nav_update's seat).
        // Until a begin and after an end the pair delivers nothing, so a
        // two-finger tap, and a two-finger drag that keeps its gap, navigate
        // nothing (two fingers never pan: the GUI discards a pair's dx).
        // The begin latches the gesture too (touch_nav_latched_), so a
        // downgrade after it continues as the survivor's pan with no fresh
        // slop.
        if (touch_nav_scaling_ && dist < min_scaling_span_px_) {
            touch_nav_scaling_    = false;
            touch_nav_start_dist_ = dist;
            touch_nav_last_cx_    = cx;
            touch_nav_last_cy_    = cy;
            touch_nav_last_dist_  = dist;
            return;
        }
        if (!touch_nav_scaling_) {
            if (!(dist >= min_scaling_span_px_ &&
                  std::abs(dist - touch_nav_start_dist_) >
                      2.0 * touch_slop_px_))
                return;
            touch_nav_scaling_   = true;
            touch_nav_latched_   = true;
            touch_nav_last_dist_ = dist;
            announce             = true;
        }
    } else if (!touch_nav_latched_) {
        // THE SINGLE-FINGER LATCH: nothing navigates until the finger has
        // gone past the touch slop from the down point (travel_passes_slop,
        // the drag gate's own test; set_touch_slop_px) — crossed on its first
        // frame by construction, since a single nav exists only by crossing
        // the window's slop, the same test from the same down point. The
        // crossing folds the whole accumulated delta (the strip drag's own
        // crossing model): last_cx still holds the start.
        if (!travel_passes_slop(touch_nav_start_cx_, touch_nav_start_cy_, cx,
                                cy, touch_slop_px_))
            return;
        touch_nav_latched_ = true;
    }
    // A pair collapsed under 1 px on either end of the ratio zooms nothing
    // that frame — a degenerate distance has no ratio (a guard of the
    // arithmetic, under any minimum span the platform gives).
    constexpr double kMinNavDistPx = 1.0;
    const double ratio =
        (touch_nav_last_dist_ >= kMinNavDistPx && dist >= kMinNavDistPx)
            ? dist / touch_nav_last_dist_
            : 1.0;
    const double dx = cx - touch_nav_last_cx_;
    const double dy = cy - touch_nav_last_cy_;
    touch_nav_last_cx_   = cx;
    touch_nav_last_cy_   = cy;
    touch_nav_last_dist_ = dist;
    // A no-op frame delivers nothing — with TWO exemptions, passed in by
    // their sites alone (each site's own record) — and the pair's scale
    // begin above, the pinch's announcement: the DOWNGRADE, whose
    // two-to-one transition must reach the GUI even when the survivor is
    // standing still, because a delivered not-two-finger frame is the only
    // thing that tells it the pinch is over; and the CTRL EDGE under a live
    // single-finger nav (set_ctrl), whose frame carries the new bit so
    // the one-finger zoom's pivot seats or clears at the edge. Nothing else
    // may set the flag: a stream of zero-delta frames is noise the GUI would
    // have to filter again. UNDER THE BARREL A SINGLE-FINGER FRAME MOVED ON
    // y ALONE IS NO NO-OP (architect 2026-12-01): the barrel's zoom reads the
    // pen's y, one step per event as Android's stylus scale is fed
    // (kStylusScaleFactor, app_state.h), so with the live ctrl bit (the bit
    // the frame carries) such a frame is delivered; without it the pan reads
    // no y and the frame is suppressed as any no-op, and a pair's centroid
    // travel is discarded whole. The bases above advance on a suppressed
    // frame too, so the ctrl edge's exempt frame measures dy 0 and the
    // stylus scale's anchor is the edge's own place.
    const bool y_step = touch_nav_single_ && mod_ctrl_ && dy != 0.0;
    if (dx == 0.0 && !y_step && ratio == 1.0 && !announce) return;
    touch_nav_delivered_ = true;
    if (touch_nav_update_hook_) {
        GuiTouchNavFrame frame;
        frame.cx         = cx;
        frame.dx         = dx;
        frame.cy         = cy;
        frame.dy         = dy;
        frame.dist_ratio = ratio;
        // The finger count is the GUI's one fork (contract at
        // GuiTouchNavFrame, gui_input.h): it discards dx on a two-finger
        // frame — two fingers zoom and never pan — so this layer still
        // measures and delivers both deltas and applies no policy of its own.
        frame.two_finger = !touch_nav_single_;
        // THE LIVE CTRL BIT, read at delivery (field contract at
        // GuiTouchNavFrame): on a single-finger frame it is the GUI's
        // pan-or-zoom fork (the S Pen's button on the tablet, 2026-09-25).
        // Delivering it is not policy — the tracked ctrl, handed over; a ctrl
        // edge between frames is delivered by set_ctrl itself, the staged
        // frame under the old bit and an exempt one under the new.
        frame.ctrl = mod_ctrl_;
        frame.rebased = rebased;
        touch_nav_update_hook_(frame);
    }
}

void GuiInputCore::end_touch_nav_gesture(bool deliver_final_frame) {
    // THE END SPLIT (recorded here, at the one owner; each caller passes its
    // own clause and the edge inventory at the touch state block names both):
    // the backend delivers the terminating up BEFORE the touch_frame that
    // closes its batch (platform_android.cpp's up arm, the event's snapshot
    // staged as motion first), so motion batched with the end is still
    // staged in touch_nav_frame_dirty_ when this runs.
    //   * FINGER-UP (true): the staged frame is the user's own FINAL MOTION
    //     and DELIVERS first — the any-end-commits family. This is what lets
    //     a gesture whose only crossing motion batches with the up act at
    //     all: with no prior update delivered, dropping that frame
    //     would erase the crossing, owe no end hook, and make the whole
    //     gesture silently do nothing. UNDER THE BARREL THE LIFT IS NO
    //     SAMPLE (architect 2026-12-01, Android's stylus-button scale,
    //     kStylusScaleFactor in app_state.h): ScaleGestureDetector
    //     .onTouchEvent returns at ACTION_UP before it reads a span, so the
    //     zoom stops at the last move, and a single-finger frame under the
    //     ctrl bit staged by the lift is dropped as a hard end's is; the
    //     plain pan's lift delivers as above.
    //   * HARD ENDS (touch_cancel / touch-capability loss, false): the
    //     staged frame is DROPPED deliberately — the window system's claim
    //     means that motion retroactively was not ours — and the end hook still
    //     fires iff an update was delivered. The asymmetry with the POINTER
    //     translation's hard end (the abnormal end, 2026-08-29) is
    //     deliberate: the translation's edge MUST DELIVER SOMETHING (a
    //     vanished hold would latch the drag-modal gate with no event left to
    //     lift it) — a lost-button motion rather than a release — while
    //     dropped nav motion wedges nothing: nothing the
    //     gesture leaves in the GUI is held OPEN. Its one GUI-side record
    //     is the pinch's seated pivot (TouchNavZoomState, 2026-08-14),
    //     and it cannot survive a hard end: the seat exists only where a frame
    //     was DELIVERED (it is taken by the first zoom frame — two-finger, or
    //     one-finger carrying ctrl — that survives the GUI's refusal, applied
    //     or not), which is exactly the condition this end hook is owed on,
    //     and the hook clears it (the pen's retained anchor is kept only
    //     inside the pen's own lift, never at a cancel or a capability loss).
    if (deliver_final_frame && touch_nav_frame_dirty_ &&
        !(touch_nav_single_ && mod_ctrl_)) {
        touch_nav_frame_dirty_ = false;
        deliver_touch_nav_frame(/*deliver_even_if_no_op=*/false);
    }
    touch_nav_frame_dirty_ = false;
    // The end hook is owed a commit only if an update was ever delivered — a
    // two-finger touch whose scale never began costs the GUI nothing at all.
    if (touch_nav_delivered_ && touch_nav_end_hook_) touch_nav_end_hook_();
    touch_nav_delivered_ = false;
    touch_nav_latched_   = false;
    touch_nav_scaling_   = false;
}

void GuiInputCore::end_touch_region_gesture(bool deliver_final_frame) {
    // The Nav end split restated for the region trio (the contract at the
    // declaration): the finger's own lift delivers the staged frame first —
    // the user's final leg, the span's resting extent — while the hard ends
    // drop it (the window system's claim means that motion retroactively was
    // not ours). region_end then fires UNCONDITIONALLY, unlike the nav end's
    // delivered-gate: the GUI-side region drag has held the drag-modal gate
    // open since the begin, so its release path is owed even when no update
    // was ever delivered (a hard end inside the crossing's own frame batch),
    // and a refused begin is covered by the end body's own !active guard.
    if (deliver_final_frame && touch_region_frame_dirty_) {
        touch_region_frame_dirty_ = false;
        if (touch_region_update_hook_)
            touch_region_update_hook_(
                GuiPointerPlace::at(touch_last_x_, touch_last_y_));
    }
    touch_region_frame_dirty_ = false;
    if (touch_region_end_hook_) touch_region_end_hook_();
}

void GuiInputCore::touch_cancel() {
    // The window system claims the touches (its own gesture recognition, a
    // grab; AMOTION_EVENT_ACTION_CANCEL).
    // One contract with touch-capability loss, in full.
    hard_end_touch_stream();
}

void GuiInputCore::touch_capability_lost() {
    // THE HARD END OF THE TOUCH STREAM: no motion, up, or cancel will arrive
    // from this device again. The contract is the cancel's, shared whole
    // (hard_end_touch_stream): a live pointer translation takes the ABNORMAL
    // end — a lost-button motion delivered at the last position, so a moved
    // drag finalizes and an unmoved press commits nothing, then the
    // focus-forked translation end (deliver_touch_translation_end: the
    // ordinary leave, or a restore motion at a hovering pen) — a live nav
    // gesture (single- or two-finger) ends through its end path with its
    // staged final frame dropped, an unresolved window drops silently, and
    // all touch state is forgotten.
    hard_end_touch_stream();
}

void GuiInputCore::hard_end_touch_stream() {
    switch (touch_phase_) {
        case TouchPhase::Pointer:
            // A live translation ENDS, and the END IS DELIVERED — one
            // delivery at the last position (a vanished hold would latch
            // the drag-modal gate with no event left to lift it) — then the
            // translation end ON THAT DELIVERY'S OWN EDGE, exactly as the
            // finger's own lift delivers it: the leave, or the focus-forked restore
            // motion when a pen hovers in the window, through the one owner.
            // AN ABNORMAL END (architect 2026-08-29: "a touch the system
            // takes away is not a click unless it moved").
            // A HARD END IS NOT A LIFT: the window system took the contacts —
            // its own gesture recognition, an edge back-swipe, a shade pull, a
            // task switch — and the user never raised the finger.
            // A clean release would SPEAK FOR A LIFT THAT DID NOT HAPPEN: it
            // run every act-at-lift surface, so a back-swipe that started on
            // the waveform or the trim bar would place the playhead, play
            // from the lower half or set a trim bound on its way out of the
            // app.
            // THE ABNORMAL END GIVES THIS ARM EXACTLY WHAT IT NEEDED, and the
            // three properties are the whole reason it is the right spelling
            // rather than a new suppression (the fork and its own rationale
            // are at end_touch_left_hold): a MOVED drag still finalizes, so
            // nothing pops mid-gesture and the no-cancel family is untouched;
            // an UNMOVED press commits nothing further; and the drag-modal
            // gate still un-latches, because the lost-button MOTION this
            // delivers ends every member of any_pointer_gesture_active, each
            // through its own button-lost arm (GuiInputHandler::on_motion).
            deliver_touch_translation_end(/*clean_release=*/false);
            break;
        case TouchPhase::Nav:
            // A live nav gesture — single- or two-finger, one arm — ends
            // through its end path (commits iff anything was applied),
            // DROPPING its staged dirty frame — the end split's hard-end
            // clause, at end_touch_nav_gesture. No release, no leave: a nav
            // gesture never holds the logical button (no nav entry delivers a
            // press).
            end_touch_nav_gesture(/*deliver_final_frame=*/false);
            break;
        case TouchPhase::Region:
            // The Nav shape for the region trio — staged frame DROPPED, then
            // region_end, which ALWAYS fires (the GUI-side drag holds the
            // drag-modal gate open and its release path is owed; the end
            // split at end_touch_region_gesture). No release, no leave:
            // nothing pointer-shaped ever started.
            end_touch_region_gesture(/*deliver_final_frame=*/false);
            break;
        case TouchPhase::Pending:
            // Nothing was delivered, so there is nothing to end.
            break;
        case TouchPhase::Idle:
        case TouchPhase::Drain:
            break;
    }
    forget_touch_state();
}

void GuiInputCore::forget_touch_state() {
    touch_phase_       = TouchPhase::Idle;
    touch_point_count_ = 0;
    touch_owner_id_    = 0;
    touch_down_x_ = touch_down_y_ = 0.0;
    touch_last_x_ = touch_last_y_ = 0.0;
    touch_window_moved_       = false;
    touch_left_held_          = false;  // any delivering edge already ended it
    // A reset, not a swallow: every delivering end flushed this already (the
    // invariant at flush_touch_frame_motion); only never-delivered phases can
    // still reach here with it clear.
    touch_frame_motion_pending_ = false;
    touch_down_in_pan_zone_     = false;
    touch_owner_tool_           = GuiTouchTool::Finger;
    touch_region_frame_dirty_   = false;
    touch_nav_single_ = false;
    touch_nav_id2_ = 0;
    touch_nav_x1_ = touch_nav_y1_ = 0.0;
    touch_nav_x2_ = touch_nav_y2_ = 0.0;
    touch_nav_start_cx_ = touch_nav_start_cy_ = touch_nav_start_dist_ = 0.0;
    touch_nav_last_cx_ = touch_nav_last_cy_ = touch_nav_last_dist_ = 0.0;
    touch_nav_latched_ = touch_nav_delivered_ = touch_nav_frame_dirty_ = false;
    touch_nav_scaling_ = false;
}


// ---------------------------------------------------------------------------
// Setters (callbacks)
// ---------------------------------------------------------------------------

void GuiInputCore::set_on_button_press(ButtonCallback cb)        { on_button_press_ = std::move(cb); }
void GuiInputCore::set_on_button_release(ButtonCallback cb)      { on_button_release_ = std::move(cb); }
void GuiInputCore::set_on_motion(MotionCallback cb)              { on_motion_ = std::move(cb); }
void GuiInputCore::set_pointer_left_hook(std::function<void()> cb) { pointer_left_hook_ = std::move(cb); }
void GuiInputCore::set_touch_nav_hooks(
    std::function<void(const GuiTouchNavFrame&)> update,
    std::function<void()> end,
    std::function<bool(const GuiPointerPlace& at)> pan_zone,
    std::function<bool()> sweep_armed,
    std::function<void(const GuiPointerPlace& at)> region_begin,
    std::function<void(const GuiPointerPlace& at)> region_update,
    std::function<void()> region_end) {
    touch_nav_update_hook_    = std::move(update);
    touch_nav_end_hook_       = std::move(end);
    touch_pan_zone_hook_      = std::move(pan_zone);
    touch_sweep_armed_hook_   = std::move(sweep_armed);
    touch_region_begin_hook_  = std::move(region_begin);
    touch_region_update_hook_ = std::move(region_update);
    touch_region_end_hook_    = std::move(region_end);
}
