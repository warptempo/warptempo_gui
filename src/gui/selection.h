#pragma once

#include "app_state.h"
#include "viewport.h"

#include <optional>

class GuiAudio;

// Selection-cluster operations, extracted from main.cpp's inline
// lambdas. The struct holds references to the long-lived state the methods
// read and write; bodies are byte-identical to the originals modulo `this->`
// access on the captured references.
struct Selection {
    AppState&       app;
    const GuiAudio& audio;
    Viewport&       viewport;

    Selection(AppState&       app_,
              const GuiAudio& audio_,
              Viewport&       viewport_)
        : app(app_),
          audio(audio_),
          viewport(viewport_) {}

    void repair_last_selected();
    void set_single_selection(int idx);
    // REPLACE THE WHOLE MEMBERSHIP WITH A SET, focus `focus` (2026-08-29).
    // set_single_selection's own body one arity up (the STICKY CTRL is a tool
    // posture no Selection body writes; the contract is at
    // AppState::add_to_selection). FOUR CALLERS, in four classes. THE PASTE LANDING installs a
    // set it just wrote — the resets the placement paste created, the ones
    // the state paste flipped (architect 2026-11-17): the
    // phase-reset propagate's landing in the P column
    // (PhaseResetPropagate::land_paste_in_phase_reset_view), for which this arity
    // exists. THE UNDO RESTORE is
    // the second (apply_post_restore_rules_impl, undo.cpp): it installs the
    // TOUCHED set rather than a created one, and its own comment carries why
    // the mutator rather than a hand-written pair. THE BPM FORM'S OPEN
    // (Ctrl+B, input_key_dispatch.cpp, 2026-11-05) is the third: it keeps
    // the span's membership and moves the focus to its first member. THE ADD SEL SWEEP
    // (apply_selection_sweep_to, input_pointer.cpp, architect
    // 2026-11-10) is the fourth: per motion it installs the
    // selection standing at its down plus the markers its span covers,
    // focused on the last swept member (or the prior focus), and only when
    // the membership or the focus moved. So a write of the
    // membership outside a Selection mutator exists nowhere but the reorder
    // remap (remap_marker_indices_after_reorder, which follows the same
    // markers to their new indices).
    // `focus` must be a member (the paste hands the earliest created marker
    // and the restore the earliest touched one, the programmatic group's own
    // rule; the sweep a swept or the prior focus); an EMPTY set with focus -1 degenerates to clear_selection's
    // state.
    void replace_selection(std::set<int> members, int focus);
    // THE SELECTION IS ONE: markers or a trim flag (AppState::
    // trim_flag_selected, architect 2026-12-03). EVERY MUTATOR ABOVE AND
    // BELOW THAT SELECTS OR CLEARS ENDS A TRIM FLAG'S SELECTION —
    // set_single_selection, replace_selection, clear_selection,
    // toggle_selection_membership (cycle_selection through the first) — so
    // any marker selection ends it and so does every clear that would end a
    // marker's. clear_marker_selection is clear_selection that LEAVES IT:
    // the trim setters' deselect (a sweep's press and its writes, a
    // preset's apply), whose trim write leaves the flag selected, and the
    // `h` view's exit ending a live selection the playhead has left
    // (GuiInputHandler::close_history_mode, whose own arm then decides the
    // flag).
    // select_trim_flag is the trim flag's own select, THE FLAG ALONE:
    // clear_selection, then `flag`'s (None leaves clear_selection's state).
    // TWO CALLERS: the flag's tap (GuiInputHandler::run_trim_flag_press) and
    // the live skips (run_playhead_end_jump: the flag it lands on, or None,
    // playhead_skip_trim_flag; architect 2026-12-04), so a flag selected by
    // a key is selected as its tap selects it.
    void clear_selection();
    void clear_marker_selection();
    void select_trim_flag(GuiTrimFlag flag);
    void collapse_to_focused();
    bool toggle_selection_membership(int idx);
    void sanitize_selection_after_restore(int n);
    void cycle_selection(bool forward);
    void select_next_marker();
    void select_prev_marker();

    // The phase-reset lead-in overlay (phase_reset_overlay_band, architect
    // 2026-07-23) annotates the ONE focused enabled reset. Its SUBJECT — the
    // frame it paints at, or none — is the SELECTION-STATE portion of that
    // paint's visibility rule (P + target view, selection under the 2-member
    // suppression, a valid enabled focused reset). The band's
    // geometry gates (area size, samples-per-pixel, sub-pixel forward width,
    // offscreen refusal) are deliberately NOT here: they are not selection
    // state, and neither is the band's `h` HISTORY VIEW suppression (2026-08-05
    // — the view paints no live marker surface, a display fact); the divergence
    // is unobservable, Space being consumed in that view, which has no
    // playback.
    // Frame, not index: a reorder remap
    // preserves frames, so a remap is
    // subject-stable. ONE DELIBERATE DIVERGENCE from the band during a live
    // phase-reset drag: the band reads the drag-proposed time
    // (paint_handler.cpp), while this mirror reads the STORE time — the
    // drag's band damage is the flag cache rebuild's, computed off the band
    // itself (maybe_rebuild_flag_cache's tail, 2026-11-16), so the mirror's
    // readers never need the proposed value mid-drag.
    // TWO READERS. One is the damage owner just below, at the restore's
    // sanitize alone (architect 2026-11-16, the beats): every other mutator
    // publishes, and the publish's flag rebuild compares the band's
    // geometry itself and damages its box (the argument at
    // publish_selection_change's definition, selection.cpp), so only the
    // mutator that runs no rebuild asks whether the subject changed. The
    // other is the LEAD-IN LAUNCH OFFSET OWNER
    // (phase_reset_lead_in_launch_offset, defined beside this in
    // selection.cpp, 2026-08-30): a start-edge Space with a subject
    // launches the lead-in audition at cursor + kN/2 (input_handler.cpp,
    // architect 2026-07-28), and the PLAY key's published bits read the
    // same offset ahead of time (space_launch_would_play), so the chord and
    // the key read ONE launch position. That reader is why
    // this is public, and why the STATE-ONLY spelling is load-bearing — keying
    // Space on the painted band instead would let a scroll or a zoom silently
    // change what Space does.
    std::optional<int64_t> phase_overlay_subject() const;

   private:
    // THE ONE FOCUS WRITE (architect 2026-09-05): every mutator above puts
    // its focus into app.last_selected_marker through this, and nothing else
    // in the product writes that field except the reorder remap (which
    // follows the same marker to its new index — not a focus change). It is
    // the chokepoint because the ADDRESSED CELL rides the focus: a focus
    // reached by any route but a marker press or a cell editor's open is
    // addressed at its payload by default, so the reset lives here and the
    // TWO routes that address another cell write it AFTER their mutator
    // returns (the walk lands on the payload through this reset, 2026-11-02;
    // the inventory is at
    // AppState::addressed_cell). No damage of its own — every caller
    // publishes through publish_selection_change below (the flag rebuild,
    // whose tail damages the flags, the line's stem and the lead-in band),
    // but the restore's
    // sanitize, whose one caller repaints and rebuilds the whole picture
    // (its seat, selection.cpp).
    void seat_focus(int idx);

    // Damage the waveform when the overlay subject changed across a mutation
    // THAT RUNS NO FLAG REBUILD OF ITS OWN — ONE CALLER,
    // sanitize_selection_after_restore (architect 2026-11-16, the beats:
    // every publishing mutator leaves the band to its publish's rebuild,
    // which compares the band's geometry and damages its box).
    // `old_subject` is captured BEFORE the mutation via phase_overlay_subject();
    // a no-op when the subject is unchanged (the common case). A subject
    // change is the 0<->1 focus swap, the 1<->2 suppression crossing, or the
    // focus moving between resets at different frames; the damage is the
    // whole waveform area.
    void damage_overlay_on_subject_change(std::optional<int64_t> old_subject);

    // PUBLISH A SELECTION CHANGE — the ONE tail of every mutator above that
    // writes the membership or the focus (the contract is at the definition,
    // selection.cpp):
    // the flag cache's rebuild IN THE SAME EVENT (Viewport::refresh_flag_cache),
    // so the selected look and the playhead's landing paint together — that
    // rebuild's tail the damage of the flags, the line's stem and the
    // lead-in band, the
    // whole of a selection change's damage (architect 2026-11-16, the beats).
    void publish_selection_change();
};