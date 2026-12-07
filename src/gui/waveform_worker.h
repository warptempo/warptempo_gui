#pragma once

#include "render.h"           // GuiPlateColumns
#include "warp_frame_map.h"   // WarpFrameMapSegment

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>
// <memory> is intentionally not included: the job carries a raw GuiAudio*,
// no shared_ptr (the source audio outlives every job of its own project — the
// lifetime invariant below — and needs no keepalive).

class GuiAudio;

// The waveform-cache rebuild runs off the paint thread on a dedicated worker.
// Shape mirrors GuiAsyncRenderer byte-for-byte: single std::thread,
// single-in-flight job, condition-variable wakeup, stop-on-shutdown atomic,
// completion signaled via an eventfd that the platform run loop polls. The
// cache lifecycle owns the destination slot (WaveformCache's pending column
// bounds) — the worker fills it but never destroys.
//
// The job-payload owns no audio bytes. It carries `const GuiAudio*` whose
// lifetime invariant is: audio outlives all in-flight jobs because
// `run_project` declares its GuiAudio ahead of this worker and so destroys it
// after (main.cpp), and the source is loaded ONCE PER PROJECT and never
// replaced inside one, so no move-assignment ever races a live job. An Open
// Project reopen is not an exception to that but the reason it is stated per
// project: the reopen tears this worker down with its GuiAudio and builds a
// new pair, rather than swapping a buffer under a live job. The only
// synchronous drain (GuiWaveformWorker::wait_until_idle) is the paint path's
// force_synchronous_waveform_rebuild, which takes over the cache's slots
// before a one-shot rebuild.
struct WaveformJob {
    // Fingerprint inputs the worker's render uses. The cache's fp_* fields
    // are updated from these AT THE COMPLETION SWAP, not at dispatch.
    int64_t   vp_start         = 0;
    // The camera's lattice origin (AppState::viewport_lattice_origin),
    // captured with the start it qualifies: the displayed viewport's
    // lattice, on which the render places the plate's bars (the draw
    // transform and the stored range, render.h's THE PLATE'S BARS).
    int64_t   lattice_origin   = 0;
    int64_t   vp_end           = 0;
    // The painter's samples-per-pixel, captured on the GUI thread with the rest
    // of the geometry: the displayed viewport's step q, which chooses the
    // bars' rung and stretches them (p = b / q); the worker must not
    // re-derive it from live state.
    double    painter_spp      = 0.0;
    // THE BARS' OTHER INPUT (architect 2026-11-14; render.h's
    // waveform_bar_frames and waveform_fade_band), a snapshot like the rest:
    // the audio's WORKING COLUMN, the ladder's unit
    // (GuiAudio::working_column, fixed for the audio's life). (The fade's
    // start is the program's constexpr, render.h's kWaveformFadeHundredths.)
    int64_t   working_column   = 0;
    // THE PLATE'S WHOLE LAYOUT, captured on the GUI thread at dispatch so
    // ALL geometry is snapshotted here for a coherent render: the bands are
    // waveform_channel_band's off area_h (render.h).
    int       area_w           = 0;
    int       area_h           = 0;
    bool      target           = false;
    uint64_t  warp_frame_map_hash     = 0;

    // (The plate's two INKS ride the cache's fingerprint and its publication,
    // not the job: the bounds the worker computes do not depend on them, the
    // sink reading the published inks, GuiCanvasSink::plate.)

    // THE WAVEFORM'S GAIN FIELD (waveform_gain_fingerprint,
    // warp_frame_map_view.h, which owns the gate): the derivation's version
    // while the picture is magnified at rest, 0 while it is flat, and while
    // the lamp's spring runs the word of its share (waveform_gain_word,
    // waveform_gain.h). It is the job's
    // WHOLE gain input — the curve itself lives on the audio object beside the
    // peaks pyramid (GuiAudio::gain_curve), immutable once its derivation is
    // ready, so the worker reads it through `audio` below with no owned
    // snapshot; nonzero means apply it, which only a lamp lit (or its spring
    // from or to a lit lamp) does, and the
    // lamp cannot be lit before the curve is ready (the chain is at
    // GuiAudio::GainDerivation). It is also the FINGERPRINT field
    // (WaveformCache::fp_gain_hash), which is what keeps a plate from being
    // shown at a gain that is not the live one. PIXELS ONLY: this job
    // produces a picture, and the gain reaches no sample anywhere.
    uint64_t  gain_hash = 0;

    // Frame-map snapshot the worker dereferences during the render. Populated
    // for target view from the memoized target display map (an owned copy taken
    // at job submission, so the worker never races a cache rebuild) — while
    // the map's blend lives, its shown map. Empty in source view. The worker
    // reads — never builds — this.
    std::vector<WarpFrameMapSegment> warp_frame_map;
    // THE MAP THE BARS ARE CUT THROUGH WHILE THE MAP'S BLEND LIVES (architect
    // 2026-12-07; canvas_scroll.h's THE MAP'S BLEND): the live map it runs
    // to, the shown map above placing them (render_waveform_to_plate_columns'
    // blend_shown_or_null); empty otherwise, the bars cut through
    // warp_frame_map itself. An owned copy, like it.
    std::vector<WarpFrameMapSegment> cut_map;

    // THE PLATE'S SLOT (2026-10-13; WaveformCache::columns, paint_handler.h):
    // the cache's pending COLUMN BOUNDS, which the worker fills
    // (render_waveform_to_plate_columns, below). Owned by the cache; the
    // worker only writes them.
    GuiPlateColumns* columns = nullptr;

    // Audio handle the render reads (see lifetime invariant above). Always
    // the project's single long-lived source audio — run_project's one
    // GuiAudio (main.cpp). It outlives every in-flight job, so the job needs no
    // shared_ptr keepalive to pin the audio: a raw pointer is sufficient.
    const GuiAudio* audio = nullptr;
};

class GuiWaveformWorker {
public:
    // ok=true on a clean render; ok=false on dispatch with no slot or null
    // audio, or a cancel. The completion handler is responsible for the
    // swap-or-redispatch state machine.
    using DoneCallback = std::function<void(bool ok)>;

    GuiWaveformWorker();
    ~GuiWaveformWorker();

    GuiWaveformWorker(const GuiWaveformWorker&)            = delete;
    GuiWaveformWorker& operator=(const GuiWaveformWorker&) = delete;

    // Initialize the eventfd and spawn the worker thread. Returns false if
    // eventfd creation fails. Must be called before any dispatch.
    bool init();

    // Stop the worker thread and close the eventfd. Idempotent. Blocks
    // until the worker has exited — if a job is in flight, sets cancel_flag
    // first so the worker observes it before its post-render check.
    void shutdown();

    // The eventfd the platform layer polls for completion. -1 before init().
    int completion_fd() const { return completion_fd_; }

    // Dispatch a render job. Asserts the worker is idle (no job in flight).
    // Resets cancel_flag, stores job and on_done in the slot, transitions
    // state_ Idle -> Running, notifies the cv. Returns immediately.
    void dispatch(WaveformJob job, DoneCallback on_done);

    // Request cancellation of the in-flight job. Sets cancel_flag; the
    // worker observes it once before the render starts and once after, and
    // skips the render entirely on either hit. A 23-37ms worst-case render
    // is short enough that mid-render cancellation isn't necessary — the
    // file-load wait will be at most one render's worth of latency.
    void request_cancel();

    // Called by the platform layer when the completion eventfd fires.
    // Reads the result, transitions state_ CompletionPending -> Idle,
    // invokes the stored on_done callback. The platform layer is
    // responsible for read()ing the eventfd's 8-byte counter to clear it
    // before calling this method.
    void on_completion_event();

    // True while a job is in flight (worker is running OR a completion is
    // pending but on_completion_event hasn't fired yet).
    bool is_busy() const;

    // Block until state_ is Idle. Used by the paint path's
    // force_synchronous_waveform_rebuild to take over the cache's slots
    // before a one-shot synchronous rebuild, guaranteeing no in-flight job
    // touches them underneath it. Caps the wait at ~1000ms; if the worker
    // hasn't responded by then, logs to stderr and returns.
    void wait_until_idle();

private:
    enum class State : int { Idle, Running, CompletionPending };

    void worker_loop();
    void signal_completion();

    std::thread          worker_;
    std::mutex           mtx_;
    std::condition_variable cv_;

    std::atomic<int>     state_{static_cast<int>(State::Idle)};
    std::atomic<bool>    cancel_flag_{false};
    std::atomic<bool>    stop_worker_{false};

    // Job slot. Written by the GUI thread at dispatch (state Idle->Running);
    // read by the worker after the cv wake. on_done_ is read by the GUI
    // thread at completion (state CompletionPending->Idle).
    std::optional<WaveformJob> pending_job_;
    DoneCallback               on_done_;

    // Completion result. Written by the worker just before signal_completion;
    // read by the GUI thread in on_completion_event.
    bool last_ok_ = false;

    int completion_fd_ = -1;
};

// THE PLATE AS COLUMN BOUNDS (2026-10-13; GuiPlateColumns, render.h): the two
// stereo bands of waveform_channel_band's layout through the one producer
// (render_waveform_columns), each band stored exactly
// where its bounds cover it whole — stereo is structural, channels != 2
// refuses at load (file_loader). THE COLUMNS ARE THE PLATE'S BARS (architect
// 2026-11-14; render.h's THE PLATE'S BARS): from the displayed
// viewport (vp_start, lattice_origin, painter_spp, area_w) and the working
// column this picks the rung, the stored range with
// its halo and the draw transform (waveform_bar_frames,
// waveform_bar_geometry), hands the producer the bar basis over a row of
// that many bars, and writes the geometry into `dest` beside the columns
// (`dest.width` x `dest.height` stays the plate's device-px size) — and IN
// THE FADE BAND (architect 2026-11-14; waveform_fade_band, from the
// same step and the working column) each band holds the
// fine rung's own uniform row beside the main one, unmixed (the two-picture
// blend, architect 2026-11-15), its geometry and the band's weight
// riding `dest` with the transform. The inks ride the paint instead (the
// published fingerprint's, GuiCanvasSink::plate), so none is taken here.
// Thread-agnostic: it runs either on the waveform worker thread (the async
// dispatch) or synchronously on the GUI thread
// (force_synchronous_waveform_rebuild), touching only the supplied dest
// slot, the audio handle's peak pyramid (read-only after load), the caller's
// warp_frame_map snapshot, the job-captured geometry scalars
// (area_w/area_h) and, on the GUI thread's synchronous route
// alone, the kept bars it is handed (below) — no other shared or
// main-thread state.
// The area's dimensions and the MAGNIFICATION are passed in rather than read
// off live state so the render touches no settings state: ALL geometry is
// snapshotted on the GUI thread at dispatch, so the render reads no
// GUI-thread state. Such a job
// COMPLETES from its coherent old-geometry snapshot on either reachable
// ordering: it may publish before the next dirty-detect, or be discarded by
// a supersede request (a tick's maybe_enqueue_waveform_render seeing the
// changed geometry while the job is still in flight fills the supersede
// slot, and the completion handler discards the old bounds and
// redispatches). When integer waveform geometry changed, dirty-detect drives
// a replacement either way; otherwise none is needed.
// THE GAIN (`gain_word`): the plate fingerprint's gain field, the share of
// the magnification it names (waveform_gain_word, waveform_gain.h) — the raw
// picture, the lit one, or in the magnification's spring their mix
// (mix_magnified_rows, render.h; AppState::magnify_spring owns the rule).
// THE KEPT BARS (architect 2026-11-15; WaveformKeptBars and
// WaveformKeptPictures, render.h, own the rule): `kept_or_null` is the two
// rest pictures' stores or null, and the two after it the stores' key — the
// render inputs' view bit and warp-map hash; the word chooses the store, or
// both in flight. NULL IS THE ROAD ABOVE, every bar of the row asked of the producer:
// the worker's call (waveform_worker.cpp), so no store is ever reachable
// from the worker thread. A STORE — the synchronous route's, the cache's
// one, force_synchronous_waveform_rebuild on the GUI thread — has the
// producer asked only for the bars its kept rows lack, and `dest` comes out
// equal, field for field, to the store-less road's for every sequence of
// calls and any store state: `rendered`, the size, the bars' geometry and
// weight, each band's `stored`, and a stored band's columns whole — under
// the map's blend the pieces, the rungs and every stored band's rung rows.
// UNDER THE MAP'S BLEND (architect 2026-12-07; canvas_scroll.h's THE MAP'S
// BLEND, render.h's THE PLATE'S BARS UNDER THE MAP'S BLEND) `blend_shown_or_null`
// is the shown map and `warp_frame_map_or_null` the live map it runs to:
// the bars are cut through the live map on its own target lattice, the rest
// picture's, kept under its key (the store's key the live map's word), and
// placed through the shown map piece by piece (GuiPlateColumns::pieces);
// null at rest, the bars cut and placed through `warp_frame_map_or_null`.
void render_waveform_to_plate_columns(
    GuiPlateColumns& dest,
    int area_w,
    int area_h,
    const GuiAudio& audio,
    int64_t vp_start,
    int64_t lattice_origin,
    double  painter_spp,
    int64_t working_column,
    uint64_t gain_word,
    const std::vector<WarpFrameMapSegment>* warp_frame_map_or_null,
    const std::vector<WarpFrameMapSegment>* blend_shown_or_null,
    WaveformKeptPictures* kept_or_null,
    bool     kept_is_target,
    uint64_t kept_warp_frame_map_hash);
