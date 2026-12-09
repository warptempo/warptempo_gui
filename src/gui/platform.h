#pragma once

// The platform seam's ONE include: the backend class is GuiPlatform,
// platform_android.h's — THE ONE BACKEND (architect 2026-10-30: the tablet
// the one platform, the GL canvas the one road). A consumer includes this
// and never the backend header.
//
// THE LOOP CONTRACT (architect 2026-08-27, with the project model): ONE
// GuiPlatform per process, MANY run() calls. gui_main (main.cpp) constructs
// the backend and calls init() once, then runs a loop whose every iteration
// builds a session's whole object set — around a project, or around none, the
// session with no project (architect 2026-12-09; run_project's head) —
// installs its callbacks, calls run(),
// and tears the set down when run() returns. run() RETURNS FOR TWO REASONS —
// an EXIT (request_exit, or the backend's own activity-destroyed end;
// exit_requested() reads true afterwards and the
// loop leaves) and a RUN STOP (request_run_stop — a reopen: the Open project
// picker's, Revert's on the project already open, a dropped file's, placed
// between the two sessions (main.cpp's place_dropped_source), the open
// project's delete, which opens another project or none, or the open
// project's rename (the projects page's, architect 2026-12-09), which
// reopens the same piece under its new name;
// the window and the input core stand, and the next iteration's run() picks
// them up as they are). should_exit_ is process-scoped and never reset,
// run_stop_requested_ is cleared at the head of every run().
//
// WHAT SURVIVES A RUN STOP, and why each may: the window, its EGL surface and
// the backbuffer (the same window shows the next project);
// has_initial_configure() (the window is adopted, and the next iteration's
// first tick loads on it); the pending damage and any pending vsync callback
// (a callback in
// flight finds the open's hold below standing and presents nothing, and the
// new set's first painted frame is the hold's one frame, which damages the
// whole window);
// the timerfd and its cadence; the input core's modifier state (the S Pen's
// side button, its one producer), its pointer position and focus, and its touch
// contact bookkeeping (a finger still down on the canvas when the next set
// begins lifts into it as an ordinary release, which finds no claim and does
// nothing). The worker completion fds are the per-project
// workers' own and are RE-REGISTERED by the next iteration and forgotten by
// the teardown (each setter takes -1); the callbacks are re-installed since
// they capture the new objects. NOTHING IS RESET FOR THE CORE'S
// TOUCH WINDOW OR A POINTER CAPTURE, and that is by construction rather
// than by a cancel road: a reopen happens from a command of the Material
// chrome (the Open project picker's choice, a question's answer;
// ui_command.h's doors), whose touches the surface never receives, under
// an overlay or a modal that veils the canvas's input — no pointer gesture
// is live, no capture can stand (a capture is the nav drag's, refused under
// a modal), and the only touch window is the waveform's. The
// next set's first geometry is redelivered explicitly (redeliver_geometry),
// since no INIT_WINDOW comes for the window already adopted.
// PLAYBACK DOES NOT SURVIVE: it is per project, shut down and re-inited with
// the set, so a reopen shuts the AAudio stream down and the next session's
// init opens and starts a new one (playback_aaudio.cpp's THE STREAM'S
// LIFECYCLE).
//
// THE OPEN'S PRESENTATION HOLD (architect 2026-10-27: an open "paints from
// left to right ... it looks kind of sloppy ... we could withhold the painting
// until it's ready to paint the whole thing"; nothing is shown for the load
// itself, his loads being under half a second; THE HOLD SHOWS THE EMPTY
// WAVEFORM, his ruling of the same night, in place of the last frame the
// glass was shown — the picker frozen mid-tap, or a Revert's prompt): FROM
// THE MOMENT A PROJECT OPEN IS CERTAIN UNTIL THE NEW PROJECT'S FIRST
// COMPLETE PICTURE, EXACTLY ONE FRAME IS PRESENTED — THE NEW SET'S PICTURE
// WITH NO PROJECT LOADED, at the load's entry — and then nothing until the
// release's frame, FROM WHICH THE FINISHED PICTURE FADES IN OVER IT
// (architect 2026-12-06, the transitions' design; canvas_scroll.h's THE
// FADE: the release's frame shows the canvas column at alpha 0, the empty
// page again, and the frames after it the incoming half of Material's
// fade-through); under the system's "Remove animations" the finished
// picture replaces it in one present. ONE RULE FOR EVERY ROAD IN:
// the cold launch, the picker's choice and Revert (a dirty reopen's prompt
// answered, on either), the pull's reload, a drop's placement, the open
// project's delete and its rename (architect 2026-12-09; the same piece
// under its new name). A SESSION WITH NO PROJECT RUNS UNDER THE SAME HOLD
// (architect 2026-12-09): its one frame is the same empty page, and that
// page is its finished picture, so its release follows at once and nothing
// fades in (the release's bullet, THE SECOND ROAD). THREE BITS — the hold,
// `presentation_held()`, its one frame's debt, and the owed release (the
// release's bullet):
//   * ARMED BY THE PLATFORM ALONE, the hold and its debt together, at the
//     two points an open becomes certain: CONSTRUCTION (the cold launch's
//     first open) and request_run_stop (every run stop is a reopen — the
//     picker's choice answered, Revert, the pull's reload through Revert's
//     road, a drop's placement, the open project's delete and its rename).
//     A
//     cancelled picker or a prompt's Cancel requests no stop and arms
//     nothing; the render entry's and the `h` view's loads in place stop no
//     run and arm nothing.
//   * THE ONE FRAME, present_held_frame(), asked by the GUI at the load's
//     entry (run_project's tick, main.cpp, which says what the frame
//     carries) and nowhere else, so it is painted by THE NEW SET — a fresh
//     AppState with no audio, which is what makes it carry no state of
//     either project — on a configured window. It pays the debt, damages the
//     whole surface and paints and presents it PAST THE HOLD'S GATE AND AT
//     ONCE (posted outside the vsync gate, touching neither of the gate's
//     bits), SYNCHRONOUSLY BECAUSE THE LOAD THAT FOLLOWS BLOCKS THE LOOP: a
//     frame left to the loop's own pacing (the vsync callback) could be
//     answered only after the load returned, beside the finished picture.
//     IT LEAVES THE HOLD STANDING: the frame is a paint, not a release, so
//     presentation_held() reads true across it and input stays dropped. At a
//     cold launch it is the surface's first buffer — the glass leaves the
//     system's starting window (Theme.Warptempo's
//     windowSplashScreenBackground, apk/res/values/themes.xml's THE STARTING
//     WINDOW) for it.
//     Called once per arming;
//     its one caller is gated once per set (main.cpp), and a second call is
//     a program bug (the debt's assert).
//   * WHILE IT STANDS, NO OTHER PAINT AND NO PRESENT: paint_one_frame returns
//     before the pre-paint hook and before any pixel, but for the one
//     frame's own call (its argument), so no as-painted record claims a
//     picture the glass never showed (the cheapest correct paint is none);
//     the damage accumulates and nothing schedules a frame for it (no vsync
//     callback is posted). A surface lost and readopted under it (TERM/INIT)
//     only adds its full damage.
//   * RELEASED BY THE GUI ALONE, release_presentation(), from the loop's
//     tick once the project's load has returned and the waveform plate the
//     paint handler holds is the live view's (GuiPaintHandler::
//     live_plate_published, whose declaration says what COMPLETE checks and
//     why); the release declares the whole window's damage and the frame it
//     brings paints and presents it whole. A RELEASE UNDER A PENDING RUN
//     STOP IS REFUSED: the old set's tick, running in the pass that asked
//     the stop, would otherwise find its own picture complete and present
//     it — the hold a stop arms is the next set's to release. THE ROAD OUT
//     (recorded at release_presentation, platform_android.cpp): the hold
//     reads true until the release's frame is presented (the finished
//     picture, or the fade's first frame over the empty page: canvas_
//     scroll.h's THE FADE, whose catch keeps a contact from acting on a
//     picture not yet shown) — the release is
//     marked OWED and the hold left standing, the pass's tail posts the
//     vsync callback as for any damage, the paint's hold gate lets that
//     frame through, and the hold and the owed release clear together only
//     at its successful post (2026-10-28, Sol's round) — so input stays
//     dropped through the vsync wait and a car command drained in the
//     release's own pass.
//     THE SECOND ROAD, A SESSION WITH NO PROJECT'S (architect 2026-12-09;
//     run_project's tick, its blank session's release): there is no load to
//     return and no plate to publish, and the picture owed is the page the
//     one frame already showed, so the same release_presentation() is asked
//     from the first tick after that frame, with no fade. Its frame is the
//     blank page again, and the hold ends at its post exactly as on the
//     first road, input dropped until then.
//   * A ROAD THAT NEVER RELEASES ENDS THE PROCESS: a refused load exits
//     (fatal_load, run_project), and an exit needs no picture. No timeout
//     and no recovery code: the plate's worker always completes (NO
//     BACKSTOPS). THE SECOND ROAD CANNOT HANG: it waits on nothing, neither
//     a load nor a worker, only on the tick that follows the one frame and
//     on the post of one frame, which is the wait every painted frame of
//     the app makes.
//   * INPUT WAITS FOR THE PICTURE: while the hold stands the GUI's press-
//     class hooks drop what they are handed (run_project's hook block,
//     main.cpp, which lists them) — a press, a key, a touch
//     gesture's begin or a car button would act on the one frame, a
//     picture with no piece, or on a piece the glass has not shown (ON
//     SCREEN IS AS PAINTED). Releases, motion, focus and the close request
//     pass: they find no claim, or end the process.
// What the surface shows meanwhile: from the open's certainty to the load's
// entry — the next tick, a few milliseconds — the last frame it was shown
// (the old project's picture; at a cold launch nothing of ours, the
// system's starting window); then the one frame, the empty waveform,
// through the load and the plate's render; then the finished picture,
// fading in over it (canvas_scroll.h's THE FADE). In a session with no
// project the one frame is the picture and it stays.
//
// THE DAMAGE CALL: invalidate_region takes a rect of the GUI's whole
// geometry, which is the surface's (the canvas column, the SurfaceView's
// own size; render.h's THE SURFACE IS THE CANVAS COLUMN).
//
// THE CANVAS FRAME (2026-10-13, the GPU canvas; canvas_sink.h owns the rule):
// set_canvas_frame(list) names the GUI's one process-wide draw list
// (gui_canvas_frame) — its records and its clip, the GUI's — and on_redraw
// calls it on the first damage rect of every frame,
// after which the backend reads the list at that frame's present and at
// every later one until the next call — GuiGlCanvas's frame (gl_canvas.h),
// the one canvas road (architect 2026-10-30): the records drawn under a
// scissor to the clip, the clip left out of every upload. The list outlives every project set (it is the process's),
// so a run stop strands no pointer.
#include "platform_android.h"
