#pragma once

// THE DROP: A FILE OPENED WITH, OR SENT TO, THE APP, OF TWO KINDS — A WAV,
// A NEW PROJECT (architect 2026-12-08: "I would want to be able to go on the
// tablet and use ADB push to push a file onto whatever folder and then say
// open with Warp Tempo or send to Warp Tempo app, and then have that ... ask
// me to give it a name, and then create the sidecars there"), AND A SCORE'S
// ZIP, A PROJECT'S SCORE (architect 2026-12-08: "the program would
// understand that a zip file is a score and ask which project does the score
// go into ... So we would have another open with road for zip files"; "allow
// the option to replace, and it would just ask the user for permission to
// overwrite"). THIS HEADER OWNS THE ROAD'S
// PIECES THAT ARE NOT AN ACT: the kinds a file may cross as, the offer's one
// slot, the staging file's name and the copy's worker. The acts are
// GuiInputHandler's (input_handler.h, THE DROP's block, the whole walk in
// order: the take-up, the name, the question, the copy, the close), and the
// placement is gui_main's loop's (main.cpp, place_dropped_source), between
// two sessions.
//
// THE WAV'S WALK, ONE ROAD (the bodies carry each step's rule):
//   1. THE OFFER. Warptempo is a stock open-with and send-to target for WAV
//      files (apk/AndroidManifest.xml's two filters). MainActivity opens the
//      bytes by the content resolver at once, detaches the descriptor and
//      hands it down with its kind AND THE FILE'S OWN NAME as its provider
//      gives it (the JNI contract's nativeFileOffer,
//      android_bridge_glue.cpp's head); from there the descriptor is this
//      side's to close. IT WAITS IN ONE SLOT OF THE PROCESS'S (below).
//      A FILE THAT WILL NOT OPEN IS TOLD ON SCREEN (architect 2026-12-08,
//      "4, agree"): a URI of a kind the app takes that the resolver will
//      not open crosses as an offer WITH NO DESCRIPTOR (fd -1), and its
//      take-up raises ONE FAILURE NOTICE TO BE ACKNOWLEDGED, "The file
//      could not be opened", for either kind, and the drop ends there: no
//      editor, no list, nothing on disk (GuiInputHandler::tick_file_drop;
//      the cause is MainActivity.takeOffer's logcat line).
//   2. THE TAKE-UP, the session's, on the first tick it can
//      (GuiInputHandler::tick_file_drop): over a piece loaded, or OVER THE
//      PAGE WITH NO PROJECT (architect 2026-12-09; no_project_at_rest,
//      app_state.h), where this walk is HOW AN EMPTY TABLET GETS ITS FIRST
//      PROJECT — the Name dialog over the blank page, the copy, the
//      placement, and the open of the project placed.
//   3. THE NAME, THE PROJECT'S (its folder's), asked in the one-field editor
//      dialog, the field empty (text_editor::Kind::ProjectName).
//   4. A NAME TAKEN asks "Replace '<name>'?" (DialogTrigger::
//      DROP_REPLACE_CONFIRM).
//   5. THE COPY into the staging file on the worker below, under the
//      progress page (AppState::BatchProgress's copy arm), then the staged
//      file judged as the load would judge a new project's source.
//   6. THE CLOSE by the one close road (GuiCloseTarget::Drop, prompt.h), the
//      placement seated for the loop (AppState::reopen_drop_file), which
//      places the file between the two sessions and opens it. THE OFFERED WAV
//      IS PLACED UNDER ITS OWN NAME, `<project>/<the file's name>` (architect
//      2026-12-09: "it would be good to keep the original name of the
//      original source file, just so that there's no confusion ever at any
//      point"; dropped_source_file_name below owns the name's rule); the
//      first open writes the template sidecars, the folder's three fixed
//      names (project_model.h's head).
// THE SCORE ZIP'S WALK, THE SAME ROAD to the take-up and through the copy,
// the session never ending on it:
//   1. THE OFFER and 2. THE TAKE-UP, the WAV's own (an overlay page left
//      first).
//   3. "WHICH PROJECT": THE ADD SCORE LIST, the stock single-choice dialog
//      of the projects page's own rows, the open project's row lit at the
//      open and a tap lighting the row tapped (folder_overlay.h's head;
//      AppState::FolderOverlay::Owner::AddScore; GuiInputHandler::
//      open_add_score_list). Cancel and Back leave nothing. WITH NO PROJECT
//      OPEN the list is the same rows with none lit, and a pick adds the
//      score to a project that is not open; with no project on the tablet
//      it is an empty list, which Cancel leaves.
//   4. A PROJECT THAT HOLDS A SCORE (`<project>/score/pages.txt` stands)
//      asks "Replace the score of '<name>'?" over the list, the tapped row
//      checked (DialogTrigger::DROP_REPLACE_CONFIRM, the WAV's question's
//      trigger), its Cancel returning to the list with that row still
//      checked.
//   5. THE WORK on the worker below, under the progress page, one bar over
//      both passes: the copy into the staging file, then the staged zip read
//      strictly, unpacked and swapped into the project's score/
//      (score_zip.h's head owns those three).
//   6. THE PROJECT'S SCORE IS THEN ITS OWN FOLDER, `./score`, the open
//      project's live value and its score read again at once, another
//      project's viewer.txt brought to it (GuiInputHandler::seat_added_score);
//      the end one timed notice, "Score added to '<name>'".

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "render_cache.h"  // kFingerprintSidecarExtension (the name's bound)
#include "score_zip.h"     // the score's second pass (add_score_from_zip)

// THE KINDS A FILE CROSSES AS, SHARED WITH THE JAVA SIDE BY NUMBER: these are
// MainActivity's FILE_KIND_* constants, in this order, 0-based, and
// kGuiFileOfferKindCount is its FILE_KIND_COUNT. THE TWO TABLES ARE ONE LIST
// AND ARE EDITED IN ONE ACT (the media command table's rule, gui_media.h,
// for its reason: the Java half compiles against no C++ header); the numbers
// are an in-build identity and nothing persists them. THE KIND CROSSES BY
// THE INTENT'S MIME TYPE (the manifest's filters admit nothing else); this
// side judges the bytes (the copy's dry run).
enum class GuiFileOfferKind : int32_t {
    // A WAV: the new project's source, `<project>/<the file's own name>`
    // (dropped_source_file_name below).
    Wav = 0,
    // A SCORE'S ZIP (architect 2026-12-08): tools/score_extract.py's --zip
    // output, unpacked into a chosen project's `score/` (score_zip.h).
    ScoreZip = 1,
};
inline constexpr int32_t kGuiFileOfferKindCount = 2;

// ONE OFFER: its kind and the descriptor the activity opened, read-only,
// this side's to close — or -1, NO DESCRIPTOR, where the file would not
// open (the head's step 1). A DESCRIPTOR-LESS OFFER REACHES NO READER OF
// THE DESCRIPTOR: the slot closes only a descriptor it holds, and the
// take-up answers it with its notice before a drop is begun, so GuiOfferFd,
// offered_size_bytes and the copy's worker are never handed -1.
// `name` IS THE OFFERED FILE'S OWN NAME AS THE ACTIVITY READ IT (architect
// 2026-12-09; MainActivity.offeredName: a content URI's display name, a file
// URI's last path segment), its bytes as they crossed, EMPTY where the
// provider gave none. NOTHING JUDGES IT HERE: its one reader is a WAV's
// placement's name (dropped_source_file_name below); a score's zip has no
// reader of it.
struct GuiFileOffer {
    GuiFileOfferKind kind = GuiFileOfferKind::Wav;
    int              fd   = -1;
    std::string      name = {};
};

// THE LONGEST SOURCE FILE NAME A DROP PLACES (dropped_source_file_name
// below), from the names the source's STEM composes: each must fit the 255
// bytes a file name may take, so the stem may take 255 less the most any of
// them adds. The pieces and their owners, the frozen ones' lengths spelled
// here (src/parser/ is read, never edited):
//   * `.peaks`, the peaks cache beside the source (cache_path_for,
//     audio.cpp), and `.tmp` after it, its staging (write_cache_to_disk):
//     the stem plus 10;
//   * `-rendered`, a new project's default title (default_render_title,
//     src/parser/engine_settings_io.cpp, frozen), under which the render
//     publishes `<title>.wav` (compose_render_output_path,
//     src/parser/render_output_naming.cpp, frozen) through its staging
//     `<title>.wav.tmp` (render_staging_path, the same file): the stem plus
//     17; and the render's fingerprint, the wav's extension replaced by
//     kFingerprintSidecarExtension (fingerprint_sidecar_path,
//     render_cache.h), through its staging `.tmp`
//     (write_fingerprint_sidecar, render_cache.cpp): THE STEM PLUS 25, the
//     longest.
// The bound is the default title's, the one title a drop makes; a title
// typed later is the user's own.
inline constexpr std::size_t kFileNameMaxBytes          = 255;
inline constexpr std::size_t kWavSuffixBytes            = 4;   // ".wav"
inline constexpr std::size_t kStagingSuffixBytes        = 4;   // ".tmp"
inline constexpr std::size_t kPeaksExtensionBytes       = 6;   // ".peaks"
inline constexpr std::size_t kDefaultTitleSuffixBytes   = 9;   // "-rendered"
inline constexpr std::size_t kFingerprintExtensionBytes = 12;  // ".fingerprint"
static_assert(kFingerprintExtensionBytes ==
                  sizeof(kFingerprintSidecarExtension) - 1,
              "the fingerprint sidecar's extension changed its length");
inline constexpr std::size_t kStemLongestAddedBytes = std::max({
    kPeaksExtensionBytes + kStagingSuffixBytes,
    kDefaultTitleSuffixBytes + kWavSuffixBytes + kStagingSuffixBytes,
    kDefaultTitleSuffixBytes + kFingerprintExtensionBytes +
        kStagingSuffixBytes,
});
inline constexpr std::size_t kDroppedSourceNameMaxBytes =
    kFileNameMaxBytes - kStemLongestAddedBytes + kWavSuffixBytes;
static_assert(kDroppedSourceNameMaxBytes == 234);

// DOES THE STORAGE TAKE `leaf` AS A FILE'S NAME IN THE PROJECTS FOLDER? ASKED
// OF THE STORAGE ITSELF, by the placement's own act (place_dropped_source
// renames the staged file to its name): a folder of the probe's own made
// beside the staging file, by mkdtemp under a leaf of its own choosing that
// takes no name already standing, a file made in it under a plain name and
// RENAMED TO `leaf`, the answer yes where the rename succeeds and the file
// then stands under that name, and the folder removed whole again. NO TABLE
// OF CHARACTERS OF OURS: a shared storage that refuses a name (a colon, a
// question mark and their like, where it sanitizes) answers here, before
// anything is removed. Any step that fails answers no, with its stderr
// line; a folder that will not go again is a stderr line and no refusal.
inline bool storage_takes_file_name(
    const std::filesystem::path& projects_path, const std::string& leaf) {
    namespace fs = std::filesystem;
    std::string folder_name =
        (projects_path / ".incoming-probe-XXXXXX").string();
    if (::mkdtemp(folder_name.data()) == nullptr) {
        std::fprintf(stderr,
                     "warptempo_gui: could not make a folder in '%s' to ask "
                     "the storage for '%s': %s\n",
                     projects_path.string().c_str(), leaf.c_str(),
                     std::strerror(errno));
        return false;
    }
    const fs::path folder(folder_name);
    const fs::path plain = folder / "probe";
    const fs::path named = folder / leaf;
    bool takes = false;
    const int fd = ::open(plain.c_str(),
                          O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (fd < 0) {
        std::fprintf(stderr, "warptempo_gui: could not create '%s': %s\n",
                     plain.string().c_str(), std::strerror(errno));
    } else {
        ::close(fd);
        std::error_code ec;
        fs::rename(plain, named, ec);
        if (ec) {
            std::fprintf(stderr,
                         "warptempo_gui: the storage refused the name '%s': "
                         "%s\n",
                         leaf.c_str(), ec.message().c_str());
        } else {
            takes = fs::symlink_status(named, ec).type() ==
                    fs::file_type::regular;
            if (!takes) {
                std::fprintf(stderr,
                             "warptempo_gui: the storage did not keep the "
                             "name '%s'\n",
                             leaf.c_str());
            }
        }
    }
    std::error_code ec;
    fs::remove_all(folder, ec);
    if (ec) {
        std::fprintf(stderr,
                     "warptempo_gui: could not remove '%s' again: %s\n",
                     folder.string().c_str(), ec.message().c_str());
    }
    return takes;
}

// A DROPPED WAV'S FILE NAME IN ITS PROJECT'S FOLDER, THE NAME'S RULE AND ITS
// ONE SITE (architect 2026-12-09: the audio keeps its own file name,
// project_model.h's head). `offered` is the file's name as the offer carried
// it (GuiFileOffer::name), `project` the project's name as the Name dialog
// committed it, `projects_path` the folder the project is placed in. THE
// OFFERED NAME IS USED AS GIVEN, byte for byte — no folding, no trimming, no
// transliteration — where it is A PLAIN FILE NAME (not empty, no `/`, no
// NUL, not `.` or `..`) THAT ENDS IN EXACTLY `.wav` WITH SOMETHING BEFORE
// IT, the one name the project model reads as a source (resolve_project:
// names compare exactly, so a `.WAV` would place a file the model then
// finds no wav in), OF AT MOST kDroppedSourceNameMaxBytes, so every name its
// stem composes fits a file name (the bound's own block above), AND THAT THE
// STORAGE TAKES (storage_takes_file_name above, asked last and only of a
// name that passed the rest). ANY OTHER NAME — none given, one a provider
// composed with a separator in it, another extension's case, one too long,
// one the storage refuses — PLACES THE FILE AS `<project>.wav`, a name the
// folder can carry (the project's name passed project_name_refusal, the
// storage's own answer at its folder's commit and its editor's cap,
// text_editor.h's kMaxPendingCharsProjectName). ONE CALLER, the drop's close
// (GuiInputHandler::close_for_drop): the copy is whole and nothing of the
// standing project has been closed or removed, so a name the storage
// refuses is known before the placement removes a taken name's folder
// whole; the close seats the answer for the loop's placement
// (AppState::reopen_drop_file), which decides nothing of it.
inline std::string dropped_source_file_name(
    const std::string& offered, const std::string& project,
    const std::filesystem::path& projects_path) {
    constexpr std::string_view kWav = ".wav";
    static_assert(kWav.size() == kWavSuffixBytes);
    const bool plain = !offered.empty() && offered != "." && offered != ".." &&
                       offered.size() <= kDroppedSourceNameMaxBytes &&
                       offered.find('/') == std::string::npos &&
                       offered.find('\0') == std::string::npos;
    const bool wav = offered.size() > kWav.size() &&
                     std::string_view(offered).ends_with(kWav);
    return plain && wav && storage_takes_file_name(projects_path, offered)
               ? offered
               : project + std::string(kWav);
}

// THE OFFER'S ONE SLOT, THE PROCESS'S AND NOT A SESSION'S (architect
// 2026-12-08, the planner's design on his go): an offer can arrive before the
// first session's page stands (a cold launch by the intent), under the open's hold,
// between two sessions or under a question, AND IT IS NEVER DROPPED; it
// waits here until a session takes it up (GuiInputHandler::tick_file_drop),
// a project's or the one with no project, past its open's release.
// A NEWER OFFER REPLACES AN OLDER ONE NOT YET TAKEN UP, the older descriptor
// closed where it has one: the slot holds the one the user offered last,
// a descriptor-less one (a file that would not open) on either side of the
// replacement like any other. THE ONE BEING ACTED
// ON IS NO LONGER HERE: the take-up empties the slot, so an offer made while
// a drop's name, question or copy stands waits behind it and is taken up
// once that drop has ended — completed (by the next session) or cancelled.
// A mutex guards it: the post is the UI thread's (the JNI entry), the take
// the loop thread's. Defined in platform_android.cpp beside the JNI entry,
// the platform's errand (the media command's class, no chrome command).
void post_file_offer(GuiFileOffer offer);
// The offer that waits, LEFT IN THE SLOT; nullopt with none. The take-up
// asks it before it leaves an overlay page (an offer with no descriptor
// leaves none) and reads its descriptor's sign alone, never the descriptor,
// which a newer post may close.
std::optional<GuiFileOffer> peek_file_offer();
// The offer that waits, emptying the slot; nullopt with none.
std::optional<GuiFileOffer> take_file_offer();

// THE STAGING FILE'S NAME, ONE REGULAR FILE DIRECTLY UNDER THE PROJECTS PATH
// (architect 2026-12-08, the planner's design): the copy writes the offered
// bytes here, and the placement RENAMES it into its project's folder under
// the file's own name (dropped_source_file_name above), the
// same filesystem as its destination, so the placement is a rename and never
// a second copy. A SCORE'S ZIP is staged here too, read in place by the
// worker's second pass (score_zip.h) and REMOVED BY THE GUI THREAD AFTER
// EVERY END, its entries being what the project keeps. NO ROAD SEES IT AS A
// PROJECT: enumerate_project_names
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
// A CANCEL IS A CANCEL AT ANY MOMENT THE PROGRESS PAGE STANDS (the planner's
// ruling 2026-12-08, after the outside review: a Cancel pressed while the
// copy's last fsync ran was lost and the file placed). THE LAST POINT OF
// CANCEL ON EACH ROAD:
//   * THE COPY asks the bit once more AFTER ITS SYNC AND ITS CLOSE, its last
//     interruptible step, and answers Cancelled where it is set; A WAV'S
//     COPY WHOLE IS PLACED BY THE GUI THREAD AFTER THE WORKER HAS ENDED, so
//     a cancel that lands even later is honored there
//     (GuiInputHandler::finish_drop_copy reads the drop's own cancel_asked
//     and places nothing): the WAV's road has no moment the Cancel is lost.
//   * A SCORE'S SECOND PASS ends its cancel at THE SWAP'S CLAIM
//     (claim_commit, through add_score_from_zip): under one lock with
//     request_cancel, the worker either finds the cancel asked and answers
//     Cancelled, nothing swapped, or commits to the swap, which is not
//     interruptible (score_zip.h's head) — and every cancel asked after the
//     claim is REFUSED (request_cancel answers false), so the drop never
//     holds a cancel it cannot honor: the page's Cancel during the swap's
//     few renames does nothing, and the score is added.
// The session's teardown (stop) asks the same cancel and joins either way.
//
// THE DESCRIPTOR IS NOT THE WORKER'S TO CLOSE: it reads it and leaves it to
// the drop that owns it (GuiOfferFd), closed after the join. The staging
// file IS the worker's: created (truncated where a stale one stands),
// written, fsync'd and closed here; REMOVED BY THE GUI THREAD after any end
// but a WAV's copy whole.
//
// A SCORE'S ZIP RUNS TWO PASSES ON THE ONE WORKER (start_score; architect
// 2026-12-08, the planner's design): the copy above, then, the copy whole,
// the staged zip's strict read, its unpack and its swap into the chosen
// project's score/ (add_score_from_zip, score_zip.h), THE CANCEL asked
// between every chunk of both until the swap. ITS BAR ONLY GROWS ACROSS
// THE TWO: done_bytes counts the zip's bytes copied and then every byte the
// unpack writes, and total_bytes is their sum — the offered size twice
// until the read knows the entries (an upper bound: a stored entry's bytes
// lie inside the zip), then the staged file's size plus the entries' exact
// sum, which only lowers it — or -1 with no size known
// (AppState::BatchProgress's copy arm shows the bytes alone then, over an
// indeterminate bar that turns determinate once the total is known).
class GuiDropCopy {
public:
    // THE ENDS, by their producers: Copied is the WAV's copy whole (start);
    // ScoreAdded, Refused and Damaged are the score's second pass's
    // (start_score: swapped, refused by the strict read, an entry's CRC-32
    // wrong); Cancelled and Failed are either's.
    enum class Outcome { Copied, Cancelled, Failed, ScoreAdded, Refused, Damaged };
    struct Result {
        Outcome     outcome = Outcome::Failed;
        // The stderr line's clause on a failure, a refusal or a damage: the
        // step, the full path where there is one, and the system's or the
        // reader's words. Empty otherwise.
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
        committed_ = false;
        cancel_.store(false, std::memory_order_relaxed);
        done_bytes_.store(0, std::memory_order_relaxed);
        total_bytes_.store(-1, std::memory_order_relaxed);
        finished_.store(false, std::memory_order_relaxed);
        result_ = Result{};
        thread_ = std::thread([this, source_fd, staging = std::move(staging)] {
            run(source_fd, staging);
        });
    }
    // A SCORE'S ZIP (the class comment's two passes): `source_fd` copied
    // into `staging`, then unpacked into `project_folder`'s score/.
    // `offered_size` is the descriptor's size where it gives one, -1
    // otherwise (offered_size_bytes), the bar's first total.
    void start_score(int source_fd, std::filesystem::path staging,
                     std::filesystem::path project_folder,
                     int64_t offered_size) {
        committed_ = false;
        cancel_.store(false, std::memory_order_relaxed);
        done_bytes_.store(0, std::memory_order_relaxed);
        total_bytes_.store(offered_size >= 0 ? 2 * offered_size : -1,
                           std::memory_order_relaxed);
        finished_.store(false, std::memory_order_relaxed);
        result_ = Result{};
        thread_ = std::thread([this, source_fd, staging = std::move(staging),
                               project_folder = std::move(project_folder)] {
            run_score(source_fd, staging, project_folder);
        });
    }
    bool running() const { return thread_.joinable(); }
    // The worker has ended (copied, cancelled or failed): take_result joins
    // it at once.
    bool finished() const { return finished_.load(std::memory_order_acquire); }
    int64_t done_bytes() const {
        return done_bytes_.load(std::memory_order_relaxed);
    }
    // The score's bar's total (the class comment), -1 where none is known;
    // -1 throughout a WAV's copy, whose total is the offered size alone.
    int64_t total_bytes() const {
        return total_bytes_.load(std::memory_order_relaxed);
    }
    // ASK THE CANCEL: true where it is taken — always but past a score's
    // swap's claim (the class comment's last point of cancel), where it is
    // refused and false.
    bool request_cancel() {
        std::lock_guard<std::mutex> lock(gate_);
        if (committed_) return false;
        cancel_.store(true, std::memory_order_relaxed);
        return true;
    }
    // Join the ended worker and hand its result back.
    Result take_result() {
        if (thread_.joinable()) thread_.join();
        return result_;
    }
    // Cancel and join whatever stands; a no-op with nothing standing.
    void stop() {
        if (!thread_.joinable()) return;
        (void)request_cancel();
        thread_.join();
    }

private:
    // THE SWAP'S CLAIM (the class comment): false where the cancel came
    // first; true, and every later cancel refused, otherwise.
    bool claim_commit() {
        std::lock_guard<std::mutex> lock(gate_);
        if (cancel_.load(std::memory_order_relaxed)) return false;
        committed_ = true;
        return true;
    }

    static constexpr int    kPollMs     = 100;
    static constexpr size_t kChunkBytes = 1u << 20;

    void run(int source_fd, const std::filesystem::path& staging) {
        result_ = copy(source_fd, staging);
        finished_.store(true, std::memory_order_release);
    }

    void run_score(int source_fd, const std::filesystem::path& staging,
                   const std::filesystem::path& project_folder) {
        Result r = copy(source_fd, staging);
        if (r.outcome == Outcome::Copied) {
            const GuiScoreAddResult s = add_score_from_zip(
                staging, project_folder, cancel_, done_bytes_, total_bytes_,
                [this] { return claim_commit(); });
            r.diagnostic = s.diagnostic;
            switch (s.outcome) {
                case GuiScoreAddOutcome::Added:
                    r.outcome = Outcome::ScoreAdded;
                    break;
                case GuiScoreAddOutcome::Cancelled:
                    r.outcome = Outcome::Cancelled;
                    break;
                case GuiScoreAddOutcome::Refused:
                    r.outcome = Outcome::Refused;
                    break;
                case GuiScoreAddOutcome::Damaged:
                    r.outcome = Outcome::Damaged;
                    break;
                case GuiScoreAddOutcome::Failed:
                    r.outcome = Outcome::Failed;
                    break;
            }
        }
        result_ = std::move(r);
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
        // THE COPY'S LAST POINT OF CANCEL (the class comment): a cancel asked
        // while the last read, the sync or the close ran is a cancel.
        Result r;
        r.outcome = cancel_.load(std::memory_order_relaxed)
                        ? Outcome::Cancelled
                        : Outcome::Copied;
        return r;
    }

    std::thread          thread_;
    std::atomic<bool>    cancel_{false};
    std::atomic<bool>    finished_{false};
    std::atomic<int64_t> done_bytes_{0};
    std::atomic<int64_t> total_bytes_{-1};
    // THE CANCEL'S GATE (request_cancel, claim_commit): the swap's claim and
    // the cancel decided in one order.
    std::mutex           gate_;
    bool                 committed_ = false;
    // Written by the worker before `finished_` is raised, read by the GUI
    // thread after the join.
    Result               result_;
};
