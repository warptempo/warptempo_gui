#include "waveform_worker.h"

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sys/eventfd.h>
#include <thread>
#include <unistd.h>

GuiWaveformWorker::GuiWaveformWorker() = default;

GuiWaveformWorker::~GuiWaveformWorker() {
    shutdown();
}

bool GuiWaveformWorker::init() {
    completion_fd_ = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (completion_fd_ < 0) {
        std::fprintf(stderr,
            "warptempo_gui: eventfd() failed for waveform worker: %s\n",
            std::strerror(errno));
        return false;
    }
    stop_worker_.store(false);
    worker_ = std::thread(&GuiWaveformWorker::worker_loop, this);
    return true;
}

void GuiWaveformWorker::shutdown() {
    if (worker_.joinable()) {
        cancel_flag_.store(true);
        {
            std::lock_guard<std::mutex> lk(mtx_);
            stop_worker_.store(true);
        }
        cv_.notify_all();
        worker_.join();
    }
    if (completion_fd_ >= 0) {
        ::close(completion_fd_);
        completion_fd_ = -1;
    }
}

void GuiWaveformWorker::dispatch(WaveformJob job, DoneCallback on_done) {
    if (state_.load() != static_cast<int>(State::Idle)) {
        std::fprintf(stderr,
            "warptempo_gui: Waveform worker dispatch while busy "
            "(state=%d): request dropped\n",
            state_.load());
        return;
    }

    {
        std::lock_guard<std::mutex> lk(mtx_);
        pending_job_ = std::move(job);
        on_done_     = std::move(on_done);
        cancel_flag_.store(false);
        state_.store(static_cast<int>(State::Running));
    }
    cv_.notify_one();
}

void GuiWaveformWorker::request_cancel() {
    cancel_flag_.store(true);
}

bool GuiWaveformWorker::is_busy() const {
    const int s = state_.load();
    return s == static_cast<int>(State::Running) ||
           s == static_cast<int>(State::CompletionPending);
}

void GuiWaveformWorker::wait_until_idle() {
    using clock = std::chrono::steady_clock;
    // The expiry path is unsafe by design: the caller (the paint path's
    // force_synchronous_waveform_rebuild) takes over the cache's slots from
    // under any live job. This bound exists only as a last-resort hang guard,
    // and is sized far above the two-render worst case so it does not fire in
    // practice.
    const auto deadline = clock::now() + std::chrono::milliseconds(1000);
    while (true) {
        const int s = state_.load();
        if (s == static_cast<int>(State::Idle)) return;
        if (s == static_cast<int>(State::CompletionPending)) {
            // Drain the completion synchronously. The eventfd counter is
            // left set; the platform layer's poll handler will read it
            // and call on_completion_event() again, which is a no-op once
            // state_ is back to Idle.
            on_completion_event();
            continue;
        }
        // Running: ask the worker to skip its render and try again.
        cancel_flag_.store(true);
        if (clock::now() >= deadline) {
            std::fprintf(stderr,
                "warptempo_gui: Waveform worker did not become idle within "
                "1000ms; proceeding anyway\n");
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

void GuiWaveformWorker::worker_loop() {
    while (true) {
        WaveformJob job;
        {
            std::unique_lock<std::mutex> lk(mtx_);
            cv_.wait(lk, [this]() {
                return stop_worker_.load() ||
                       state_.load() == static_cast<int>(State::Running);
            });
            if (stop_worker_.load() &&
                state_.load() != static_cast<int>(State::Running)) {
                return;
            }
            job = std::move(*pending_job_);
            pending_job_.reset();
        }

        // Run the render unless cancelled before we start. Cancellation
        // is also re-checked after the render so a cancel issued during
        // the render still gets reported (last_ok_=false) to the
        // completion handler.
        // The plate's slot is the job's column bounds (WaveformJob::columns).
        // NO KEPT BARS ON THIS ROUTE (architect 2026-11-15;
        // WaveformKeptBars, render.h): the store is the GUI thread's alone,
        // so the worker passes none and the render runs its store-less road,
        // asking the producer for every bar of the row — this route serves
        // the undriven changes, and nothing is shared across the threads.
        // UNDER THE MAP'S BLEND (WaveformJob::cut_map) the bars are cut
        // through the live map and placed through the shown map.
        bool ok = false;
        if (!cancel_flag_.load() && job.columns && job.audio) {
            const bool blend = !job.cut_map.empty();
            render_waveform_to_plate_columns(
                *job.columns,
                job.area_w,
                job.area_h,
                *job.audio,
                job.vp_start,
                job.lattice_origin,
                job.painter_spp,
                job.working_column,
                job.gain_hash,
                blend ? &job.cut_map
                      : (job.warp_frame_map.empty() ? nullptr
                                                    : &job.warp_frame_map),
                blend ? &job.warp_frame_map : nullptr,
                /*kept_or_null=*/nullptr, /*kept_is_target=*/false,
                /*kept_warp_frame_map_hash=*/0);
            ok = !cancel_flag_.load();
        }
        last_ok_ = ok;

        state_.store(static_cast<int>(State::CompletionPending));
        signal_completion();
    }
}

void GuiWaveformWorker::signal_completion() {
    if (completion_fd_ < 0) return;
    const uint64_t one = 1;
    ssize_t n = ::write(completion_fd_, &one, sizeof(one));
    if (n != static_cast<ssize_t>(sizeof(one))) {
        std::fprintf(stderr,
            "warptempo_gui: Waveform worker eventfd write failed: %s\n",
            std::strerror(errno));
    }
}

void GuiWaveformWorker::on_completion_event() {
    if (state_.load() != static_cast<int>(State::CompletionPending)) {
        return;
    }

    const bool ok = last_ok_;
    DoneCallback cb;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        cb = std::move(on_done_);
        on_done_ = nullptr;
        state_.store(static_cast<int>(State::Idle));
    }
    if (cb) cb(ok);
}
