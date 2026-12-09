#pragma once

#include "render_pipeline.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

// RenderOutcome is defined in render_pipeline.h.
//
// GuiAsyncRenderer: single-worker, single-in-flight-job dispatcher. Owns a
// std::thread that loops waiting on a condition variable for incoming jobs.
// Completion is signaled to the GUI thread via an eventfd that the platform
// run loop polls; on POLLIN the GUI thread calls on_completion_event(), which
// reads out the result and invokes the user's on_done callback.
//
// The GUI's existing queue-walker serializes submissions, so dispatch() while
// the worker is busy is a programming error (asserted via state_).
class GuiAsyncRenderer {
public:
    // THE COMPLETION CARRIES THE OUTCOME AND, ON A FAILURE, THE FAILURE
    // (architect 2026-09-02): a failed archival render says its reason on a
    // card, so do_render's own composition has to reach the GUI thread beside
    // the tristate — AS THE STRUCT, not as a pre-composed string, so the GUI
    // thread raises the card's clause while the worker printed the terminal's
    // (GuiFailure, failure.h). EMPTY ON SUCCESS AND ON CANCEL — the struct is
    // cleared before each dispatch and written only by a Failed return — and
    // empty is also what a Failed return with no composed reason would give,
    // which the card treats as "no reason to append" rather than as an
    // anomaly.
    using DoneCallback =
        std::function<void(RenderOutcome, const GuiFailure& failure)>;

    GuiAsyncRenderer();
    ~GuiAsyncRenderer();

    GuiAsyncRenderer(const GuiAsyncRenderer&)            = delete;
    GuiAsyncRenderer& operator=(const GuiAsyncRenderer&) = delete;

    // Initialize the eventfd and spawn the worker thread. Returns false if
    // eventfd creation fails. Must be called before any dispatch.
    bool init();

    // Stop the worker thread and close the eventfd. Idempotent. Safe to call
    // even if init() failed; safe to call from the destructor. Blocks until
    // the worker has exited — if a job is in flight, sets the session cancel
    // token first so the worker exits at the next frame boundary.
    void shutdown();

    // The eventfd the platform layer polls for completion. -1 before init().
    int completion_fd() const { return completion_fd_; }

    // Dispatch a render job. Asserts the worker is idle (no job in flight).
    // Creates a fresh session cancel token (the previous session's token is
    // never reset, so any writer thread still holding a copy keeps a truthful
    // view of its own session's cancellation), stores req and on_done in the
    // job slot, transitions state_ Idle -> Running, notifies the cv.
    // Returns immediately.
    void dispatch(RenderRequest req, DoneCallback on_done);

    // Request cancellation of the in-flight job. Sets the current session's
    // cancel token; the worker passes its copy through do_render, where the
    // engine observes it during synthesis. No-op if no job is in flight.
    void request_cancel();

    // Called by the platform layer when the completion eventfd fires.
    // Reads the result, transitions state_ CompletionPending -> Idle,
    // invokes the stored on_done callback.
    //
    // The platform layer is responsible for read()ing the eventfd's 8-byte
    // counter to clear it before calling this method.
    void on_completion_event();

    // True while a job is in flight (worker is running OR a completion is
    // pending but on_completion_event hasn't fired yet). Read wherever a
    // caller must know whether the worker is free: the render commands'
    // presses and GuiTargetRender::trigger (dispatch at once on an idle
    // worker, else cancel the running preview and park behind it), the
    // worker-idle pumps, and the preview's own cancel.
    bool is_busy() const;

    // THE RUNNING JOB'S PERCENT, 0 to 100 (architect 2026-12-09; the slot
    // below): what do_render has reported of the job dispatched last.
    int progress_percent() const {
        return progress_percent_.load(std::memory_order_relaxed);
    }

private:
    enum class State : int { Idle, Running, CompletionPending };

    void worker_loop();
    void signal_completion();

    std::thread          worker_;
    std::mutex           mtx_;
    std::condition_variable cv_;

    std::atomic<int>     state_{static_cast<int>(State::Idle)};
    // Per-dispatch cancellation token. dispatch() replaces it with a fresh
    // token for each session and old tokens are NEVER reset, so a copy held
    // by an asynchronous consumer (do_render, and through it the render
    // cache's writer thread) names exactly its own dispatching session: it
    // can neither read false after a later dispatch's reset nor mistake a
    // later session's cancel for its own. Ownership: the shared_ptr member
    // itself is written only on the GUI thread (dispatch, under mtx_); the
    // worker's copy, taken under the same mutex in worker_loop, is the only
    // cross-thread read. The pointee atomic is written by request_cancel /
    // shutdown and read anywhere.
    std::shared_ptr<std::atomic<bool>> session_cancel_ =
        std::make_shared<std::atomic<bool>>(false);
    // THE PERCENT'S SLOT (architect 2026-12-09: "the progress bars should
    // show the progress of a single render"), the cancel token's companion:
    // dispatch() stores 0 in it before the worker can start, and the worker
    // hands its address to do_render (the declaration's `progress_percent`:
    // the engine's synthesis percent as it prints it, 100 where a reuse rung
    // serves the render). One slot, not one per session as the token is: a
    // dispatch waits for the worker to be idle, and do_render writes it only
    // before it returns, so no session writes past the next one's reset.
    // Every job writes it, the target view's preview among them; its one
    // reader (GuiInputHandler::tick_render_progress) reads it only while a
    // commanded render stands on the worker (queue_running), so the
    // preview's writes reach nobody.
    std::atomic<int> progress_percent_{0};
    std::atomic<bool>    stop_worker_{false};

    // Job slot. Written by the GUI thread at dispatch (state Idle->Running);
    // read by the worker after the cv wake. on_done_ is read by the GUI
    // thread at completion (state CompletionPending->Idle).
    std::optional<RenderRequest> pending_req_;
    DoneCallback                 on_done_;

    // Completion result. Written by the worker just before signal_completion;
    // read by the GUI thread in on_completion_event.
    RenderOutcome last_outcome_ = RenderOutcome::Failed;
    // The failure, the outcome's companion and written under exactly the same
    // discipline: cleared and then filled by the worker before
    // signal_completion, read by the GUI thread once the completion event has
    // observed CompletionPending. Non-empty only for a Failed outcome
    // (do_render writes it on no other return), so a stale failure cannot
    // outlive its render.
    GuiFailure    last_failure_;

    int completion_fd_ = -1;
};
