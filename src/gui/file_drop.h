#pragma once

// THE DROP: A NEW PROJECT FROM A FILE OPENED WITH, OR SENT TO, THE APP
// (architect 2026-12-08: "I would want to be able to go on the tablet and use
// ADB push to push a file onto whatever folder and then say open with Warp
// Tempo or send to Warp Tempo app, and then have that ... ask me to give it a
// name, and then create the sidecars there"). THIS HEADER OWNS THE ROAD'S
// PIECES THAT ARE NOT AN ACT: the kinds a file may cross as, the offer's one
// slot, the staging file's name and the copy's worker. The acts are
// GuiInputHandler's (input_handler.h, THE DROP's block, the whole walk in
// order: the take-up, the name, the question, the copy, the close), and the
// placement is gui_main's loop's (main.cpp, place_dropped_source), between
// two sessions.
//
// THE WALK, ONE ROAD (the bodies carry each step's rule):
//   1. THE OFFER. Warptempo is a stock open-with and send-to target for WAV
//      files (apk/AndroidManifest.xml's two filters). MainActivity opens the
//      bytes by the content resolver at once, detaches the descriptor and
//      hands it down with its kind (the JNI contract's nativeFileOffer,
//      android_bridge_glue.cpp's head); from there the descriptor is this
//      side's to close. IT WAITS IN ONE SLOT OF THE PROCESS'S (below).
//   2. THE TAKE-UP, the session's, on the first tick it can
//      (GuiInputHandler::tick_file_drop).
//   3. THE NAME, asked in the one-field editor dialog, the field empty
//      (text_editor::Kind::ProjectName).
//   4. A NAME TAKEN asks "Replace '<name>'?" (DialogTrigger::
//      DROP_REPLACE_CONFIRM).
//   5. THE COPY into the staging file on the worker below, under the
//      progress page (AppState::BatchProgress's copy arm), then the staged
//      file judged as the load would judge a new project's source.
//   6. THE CLOSE by the one close road (GuiCloseTarget::Drop, prompt.h), the
//      placement seated for the loop (AppState::reopen_places_drop), which
//      places the file between the two sessions and opens it; the first open
//      writes the template sidecars (project_model.h's head).
// A SCORE'S ZIP JOINS BY THE SAME ROAD LATER (architect 2026-12-08, the next
// step, not built): one more kind below and one more arm at each switch over
// it.

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>

// THE KINDS A FILE CROSSES AS, SHARED WITH THE JAVA SIDE BY NUMBER: these are
// MainActivity's FILE_KIND_* constants, in this order, 0-based, and
// kGuiFileOfferKindCount is its FILE_KIND_COUNT. THE TWO TABLES ARE ONE LIST
// AND ARE EDITED IN ONE ACT (the media command table's rule, gui_media.h,
// for its reason: the Java half compiles against no C++ header); the numbers
// are an in-build identity and nothing persists them. THE KIND CROSSES BY
// THE INTENT'S MIME TYPE (the manifest's filters admit nothing else); this
// side judges the bytes (the copy's dry run).
enum class GuiFileOfferKind : int32_t {
    // A WAV: the new project's source, `<name>/<name>.wav`.
    Wav = 0,
};
inline constexpr int32_t kGuiFileOfferKindCount = 1;

// ONE OFFER: its kind and the descriptor the activity opened, read-only,
// this side's to close.
struct GuiFileOffer {
    GuiFileOfferKind kind = GuiFileOfferKind::Wav;
    int              fd   = -1;
};

// THE OFFER'S ONE SLOT, THE PROCESS'S AND NOT A SESSION'S (architect
// 2026-12-08, the planner's design on his go): an offer can arrive before the
// first project stands (a cold launch by the intent), under the open's hold,
// between two sessions or under a question, AND IT IS NEVER DROPPED; it
// waits here until a session takes it up (GuiInputHandler::tick_file_drop).
// A NEWER OFFER REPLACES AN OLDER ONE NOT YET TAKEN UP, the older descriptor
// closed: the slot holds the one the user offered last. THE ONE BEING ACTED
// ON IS NO LONGER HERE: the take-up empties the slot, so an offer made while
// a drop's name, question or copy stands waits behind it and is taken up
// once that drop has ended — completed (by the next session) or cancelled.
// A mutex guards it: the post is the UI thread's (the JNI entry), the take
// the loop thread's. Defined in platform_android.cpp beside the JNI entry,
// the platform's errand (the media command's class, no chrome command).
void post_file_offer(GuiFileOffer offer);
// Whether an offer waits (the take-up asks before leaving an overlay for
// it).
bool file_offer_waiting();
// The offer that waits, emptying the slot; nullopt with none.
std::optional<GuiFileOffer> take_file_offer();

// THE STAGING FILE'S NAME, ONE REGULAR FILE DIRECTLY UNDER THE PROJECTS PATH
// (architect 2026-12-08, the planner's design): the copy writes the offered
// bytes here, and the placement RENAMES it into `<name>/<name>.wav`, the
// same filesystem as its destination, so the placement is a rename and never
// a second copy. NO ROAD SEES IT AS A PROJECT: enumerate_project_names
// yields directories alone (project_model.h). A STALE ONE — the process
// ended mid-copy or under the close's question — is removed when an offer
// is taken up. THE NAME IS REFUSED AS A PROJECT'S NAME at the drop's name
// commit (GuiInputHandler::commit_drop_name): a project of that name would
// be removed as the staging file's own folder at its placement.
inline constexpr const char* kDropStagingName = ".incoming";

inline std::filesystem::path drop_staging_path(
    const std::filesystem::path& projects_path) {
    return projects_path / kDropStagingName;
}

// THE OFFERED DESCRIPTOR, OWNED: closed at its reset and at its end, so a
// session that ends with a drop standing (the activity's destroy mid-copy or
// under a question) leaves no descriptor open behind it. Move-only.
class GuiOfferFd {
public:
    GuiOfferFd() = default;
    explicit GuiOfferFd(int fd) : fd_(fd) {}
    GuiOfferFd(const GuiOfferFd&) = delete;
    GuiOfferFd& operator=(const GuiOfferFd&) = delete;
    GuiOfferFd(GuiOfferFd&& o) noexcept : fd_(std::exchange(o.fd_, -1)) {}
    GuiOfferFd& operator=(GuiOfferFd&& o) noexcept {
        if (this != &o) {
            reset();
            fd_ = std::exchange(o.fd_, -1);
        }
        return *this;
    }
    ~GuiOfferFd() { reset(); }
    int  get() const { return fd_; }
    void reset() {
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1;
    }

private:
    int fd_ = -1;
};

// THE OFFERED FILE'S SIZE IN BYTES, where the descriptor's own fstat gives
// one (a regular file); -1 where it gives none (a pipe the sender streams
// through), and the progress page's count then names the bytes done alone
// (AppState::BatchProgress's copy arm).
inline int64_t offered_size_bytes(int fd) {
    struct stat st{};
    if (::fstat(fd, &st) != 0) return -1;
    if (!S_ISREG(st.st_mode) || st.st_size <= 0) return -1;
    return static_cast<int64_t>(st.st_size);
}

// THE COPY'S WORKER (architect 2026-12-08, the planner's design): THE BYTES
// ARE COPIED ON A THREAD OF THEIR OWN, NEVER A WAIT ON THE GUI THREAD, the
// progress page standing over it (GuiInputHandler::start_drop_copy). The GUI
// thread polls it on every tick (tick_file_drop): the bytes done for the
// page's count and bar, and the end, which it then joins — at most one
// chunk's write after the end is flagged, nothing left to wait for.
//
// THE CANCEL IS COOPERATIVE AND PROMPT: the worker reads only after poll(2)
// says the descriptor is readable, waiting at most kPollMs at a time, and
// asks the cancel bit between every wait and every chunk, so a sender that
// stalls a pipe never holds a cancel (or the session's teardown, which joins
// it) longer than one wait.
//
// THE DESCRIPTOR IS NOT THE WORKER'S TO CLOSE: it reads it and leaves it to
// the drop that owns it (GuiOfferFd), closed after the join. The staging
// file IS the worker's: created (truncated where a stale one stands),
// written, fsync'd and closed here; REMOVED BY THE GUI THREAD after any end
// but a copy whole.
class GuiDropCopy {
public:
    enum class Outcome { Copied, Cancelled, Failed };
    struct Result {
        Outcome     outcome = Outcome::Failed;
        // The stderr line's clause on a failure: the step, the full path
        // where there is one, and the system's words. Empty otherwise.
        std::string diagnostic;
    };

    GuiDropCopy() = default;
    GuiDropCopy(const GuiDropCopy&) = delete;
    GuiDropCopy& operator=(const GuiDropCopy&) = delete;
    // A COPY STANDING AT THE END IS CANCELLED AND JOINED: the session's
    // teardown (the activity's destroy mid-copy) waits one wait at most.
    ~GuiDropCopy() { stop(); }

    // Start copying `source_fd` into `staging`. One copy at a time: the
    // caller starts none while one stands (running()).
    void start(int source_fd, std::filesystem::path staging) {
        cancel_.store(false, std::memory_order_relaxed);
        done_bytes_.store(0, std::memory_order_relaxed);
        finished_.store(false, std::memory_order_relaxed);
        result_ = Result{};
        thread_ = std::thread([this, source_fd, staging = std::move(staging)] {
            run(source_fd, staging);
        });
    }
    bool running() const { return thread_.joinable(); }
    // The worker has ended (copied, cancelled or failed): take_result joins
    // it at once.
    bool finished() const { return finished_.load(std::memory_order_acquire); }
    int64_t done_bytes() const {
        return done_bytes_.load(std::memory_order_relaxed);
    }
    void request_cancel() { cancel_.store(true, std::memory_order_relaxed); }
    // Join the ended worker and hand its result back.
    Result take_result() {
        if (thread_.joinable()) thread_.join();
        return result_;
    }
    // Cancel and join whatever stands; a no-op with nothing standing.
    void stop() {
        if (!thread_.joinable()) return;
        request_cancel();
        thread_.join();
    }

private:
    static constexpr int    kPollMs     = 100;
    static constexpr size_t kChunkBytes = 1u << 20;

    void run(int source_fd, const std::filesystem::path& staging) {
        result_ = copy(source_fd, staging);
        finished_.store(true, std::memory_order_release);
    }

    Result copy(int source_fd, const std::filesystem::path& staging) {
        const auto fail = [&](const char* step, int err) {
            Result r;
            r.outcome    = Outcome::Failed;
            r.diagnostic = std::string(step) + " '" + staging.string() +
                           "': " + std::strerror(err);
            return r;
        };
        const int out = ::open(staging.c_str(),
                               O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
        if (out < 0) return fail("could not create", errno);
        std::string buffer(kChunkBytes, '\0');
        int64_t done = 0;
        for (;;) {
            if (cancel_.load(std::memory_order_relaxed)) {
                ::close(out);
                Result r;
                r.outcome = Outcome::Cancelled;
                return r;
            }
            pollfd p{source_fd, POLLIN, 0};
            const int ready = ::poll(&p, 1, kPollMs);
            if (ready < 0) {
                if (errno == EINTR) continue;
                const int err = errno;
                ::close(out);
                Result r;
                r.outcome    = Outcome::Failed;
                r.diagnostic = std::string("could not wait on the offered "
                                           "file: ") + std::strerror(err);
                return r;
            }
            if (ready == 0) continue;
            const ssize_t n = ::read(source_fd, buffer.data(), buffer.size());
            if (n < 0) {
                if (errno == EINTR || errno == EAGAIN) continue;
                const int err = errno;
                ::close(out);
                Result r;
                r.outcome    = Outcome::Failed;
                r.diagnostic = std::string("could not read the offered "
                                           "file: ") + std::strerror(err);
                return r;
            }
            if (n == 0) break;
            size_t written = 0;
            while (written < static_cast<size_t>(n)) {
                const ssize_t w = ::write(out, buffer.data() + written,
                                          static_cast<size_t>(n) - written);
                if (w < 0) {
                    if (errno == EINTR) continue;
                    const int err = errno;
                    ::close(out);
                    return fail("could not write", err);
                }
                written += static_cast<size_t>(w);
            }
            done += n;
            done_bytes_.store(done, std::memory_order_relaxed);
        }
        if (::fsync(out) != 0) {
            const int err = errno;
            ::close(out);
            return fail("could not sync", err);
        }
        if (::close(out) != 0) return fail("could not close", errno);
        Result r;
        r.outcome = Outcome::Copied;
        return r;
    }

    std::thread          thread_;
    std::atomic<bool>    cancel_{false};
    std::atomic<bool>    finished_{false};
    std::atomic<int64_t> done_bytes_{0};
    // Written by the worker before `finished_` is raised, read by the GUI
    // thread after the join.
    Result               result_;
};
