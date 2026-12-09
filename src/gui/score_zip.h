#pragma once

// THE SCORE ZIP, READ AND UNPACKED (architect 2026-12-08: "the scores, I'd
// like to be able to drop it as a zip. So it would be processed on the
// laptop, zipped up, and sent. And so the program would understand that a
// zip file is a score and ask which project does the score go into"; the
// road is file_drop.h's, its second kind, GuiFileOfferKind::ScoreZip). THIS
// HEADER OWNS WHAT IS DONE TO THE STAGED ZIP once the drop's worker has
// copied it whole: THE STRICT READ, THE UNPACK into the chosen project's
// `score.incoming/` and THE SWAP into its `score/`, in that order, on the
// worker (add_score_from_zip, the one entry; GuiDropCopy::start_score its one
// caller).
//
// THE ZIP IS OUR OWN FORMAT, STRICT, ONE PRODUCER: tools/score_extract.py's
// --zip mode (its head's THE SCORE ZIP block says what it writes). THE READ
// ACCEPTS EXACTLY THAT SHAPE AND REFUSES EVERY OTHER ZIP WHOLE, first error
// only, no inflate and no second dialect (the validation doctrine's first
// class: adversarial input, refused at the load boundary):
//   * THE END-OF-CENTRAL-DIRECTORY RECORD at the file's end, no archive
//     comment (the producer writes none), ONE DISK, NO ZIP64 (no zip64
//     locator before the record, no 0xFFFF / 0xFFFFFFFF sentinel), the
//     central directory ending where the record begins;
//   * EVERY ENTRY STORED (method 0, its two sizes equal), UNENCRYPTED, NO
//     DATA DESCRIPTOR (no general-purpose flag but bit 11, the names' UTF-8
//     bit, harmless on the ASCII names the reader admits), no extra field,
//     no comment, its local header agreeing with its central one, its bytes
//     inside the file and apart from every other entry's;
//   * AT THE ROOT, ITS NAME ONE OF `pages.txt`, `audio.wav` OR A PAGE'S
//     SPELLING (`page` digits `.jpg`; a name holding a slash, a directory
//     entry among them, is refused as a folder's), NO NAME TWICE;
//   * pages.txt PRESENT AND READ BY THE PRODUCT'S OWN READER
//     (parse_score_pages, score_pages.h); EVERY PAGE IT NAMES PRESENT under
//     the tool's spelling (score_page_file_name), and NO PAGE ENTRY IT DOES
//     NOT NAME.
// THE UNPACK writes every entry into `<project>/score.incoming/` (kScore
// IncomingName: a folder of the project's own that no road reads — a
// directory is never a source candidate, project_model.h), ITS CRC-32
// CHECKED AGAINST THE CENTRAL DIRECTORY'S AS IT IS WRITTEN (a table CRC of
// this file's own, IEEE 802.3's reflected polynomial, as zip's; no library),
// each file synced. A stale `score.incoming/` of an earlier death is removed
// whole first. THE SWAP then renames into `<project>/score/` (created where
// absent) IN THE SETUP SCRIPT'S ORDER (scripts/warptempo_setup's head, "STEP 6
// CARRIES EACH PIECE'S SCORE FOLDER TOO"): the pages, then pages.txt, THE
// PAGE TABLE AFTER THE PAGES IT NAMES, so no reader meets a table naming a
// page not yet there, then audio.wav, the soundtrack following the table
// (the app reads it too, GuiScoreAudio::start); then THE FOLDER BROUGHT TO
// THE ZIP'S SHAPE — every `page<NNN>.png` and every `page<NNN>.jpg` the new
// pages.txt does not name removed, and `audio.wav` removed where the zip
// holds none; `viewer.txt` and any stray file stay — and `score.incoming/`
// removed.
// THE CANCEL is asked between every chunk until the swap, and LAST AT THE
// SWAP'S CLAIM (`claim_swap`, the drop's worker's: GuiDropCopy's class
// comment says how it orders the claim and the cancel); past the claim THE
// SWAP IS NOT INTERRUPTIBLE. Every end but a swap completed removes `score.incoming/`
// whole, so a cancel, a refusal or a failure before the swap leaves the
// project as it stood; a failure inside the swap (the storage refusing a
// rename) is the IO class and leaves `score/` as far as the swap got, the
// setup script's own property.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

// THE UNPACK'S FOLDER, directly under the chosen project's folder.
inline constexpr const char* kScoreIncomingName = "score.incoming";

// ONE ENTRY OF THE ZIP AS THE STRICT READ ADMITTED IT: its name, where its
// bytes begin in the file, how many there are (stored: one size) and the
// central directory's CRC-32 of them.
struct GuiScoreZipEntry {
    std::string name;
    uint64_t    data_offset = 0;
    uint32_t    size        = 0;
    uint32_t    crc         = 0;
};

// THE ADMITTED ZIP: its entries in the central directory's order, the pages'
// names in pages.txt's order (the swap's order) and whether audio.wav is
// among the entries.
struct GuiScoreZip {
    std::vector<GuiScoreZipEntry> entries;
    std::vector<std::string>      page_names;
    bool                          has_audio = false;
    // The bytes the unpack writes: every entry's size.
    uint64_t data_bytes() const;
};

// THE STRICT READ (the head) of the file open at `fd`, `file_size` bytes
// long: the zip admitted, or the first fault in words for the stderr line
// (the user's notice is the caller's one clause, "Not a score zip").
std::expected<GuiScoreZip, std::string> read_score_zip(int fd,
                                                       uint64_t file_size);

// THE CRC-32 of `size` bytes at `data`, continued from `crc` (0 to start):
// zip's, the reflected 0xEDB88320 with the pre- and post-inversion.
uint32_t score_zip_crc32(uint32_t crc, const void* data, std::size_t size);

// THE WHOLE OF IT ON THE WORKER (the head's order): the staged zip at
// `staged` read strictly, unpacked into `project_folder`'s score.incoming/
// and swapped into its score/. `cancel` is the drop's cancel bit, asked
// between chunks until the swap, and `claim_swap` THE LAST POINT OF CANCEL,
// asked once before the swap: false where the cancel came first (the end is
// Cancelled, nothing swapped), true where the swap may run, no cancel taken
// after it; `done_bytes` GROWS from where the copy left
// it by every byte the unpack writes, and `total_bytes` is SET, once the read
// knows the entries, to the staged file's size plus theirs (the progress
// page's one bar over both passes, AppState::BatchProgress's copy arm).
enum class GuiScoreAddOutcome {
    Added,      // swapped into score/
    Cancelled,  // the cancel seen before the swap's claim
    Refused,    // the strict read refused the zip
    Damaged,    // an entry's bytes did not match the directory's CRC-32
    Failed,     // the IO class: a read, a write, a folder or a rename
};
struct GuiScoreAddResult {
    GuiScoreAddOutcome outcome = GuiScoreAddOutcome::Failed;
    // The stderr line's clause on every end but Added and Cancelled: the
    // step, the full path where there is one, and the reader's or the
    // system's words. Empty otherwise.
    std::string diagnostic;
};
GuiScoreAddResult add_score_from_zip(const std::filesystem::path& staged,
                                     const std::filesystem::path& project_folder,
                                     const std::atomic<bool>&     cancel,
                                     std::atomic<int64_t>&        done_bytes,
                                     std::atomic<int64_t>&        total_bytes,
                                     const std::function<bool()>& claim_swap);
