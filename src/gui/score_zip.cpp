#include "score_zip.h"

#include "directory_walk.h"  // for_each_directory_entry
#include "score_pages.h"   // parse_score_pages, score_page_file_name,
                           // score_folder_of

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <optional>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

namespace fs = std::filesystem;

// THE RECORDS' SIGNATURES AND FIXED SIZES (PKWARE's APPNOTE, the zip
// format's one statement; the producer is Python's zipfile).
constexpr uint32_t kEndRecordSig     = 0x06054b50;
constexpr uint32_t kCentralSig       = 0x02014b50;
constexpr uint32_t kLocalSig         = 0x04034b50;
constexpr uint32_t kZip64LocatorSig  = 0x07064b50;
constexpr uint64_t kEndRecordSize    = 22;
constexpr uint64_t kCentralSize      = 46;
constexpr uint64_t kLocalSize        = 30;
constexpr uint64_t kZip64LocatorSize = 20;
// The general-purpose flags the read admits: bit 11, the names' UTF-8 bit
// (the head). Bit 0 is encryption, bit 3 the data descriptor.
constexpr uint16_t kFlagUtf8          = 0x0800;
constexpr uint16_t kFlagEncrypted     = 0x0001;
constexpr uint16_t kFlagDataDescriptor = 0x0008;

// TWO CEILINGS OF THE READ'S OWN, each a refusal and never a truncation, so
// no adversarial size is allocated: the central directory (the producer's
// for its most pages, 65534 entries of a dozen-byte name, is under 4 MiB)
// and pages.txt (about twenty bytes a page: a 1000-page score's is 20 KiB).
// THE pages.txt CEILING IS THE ZIP'S PRODUCER'S TOO: tools/score_extract.py's
// --zip refuses a folder whose pages.txt is larger (ZIP_PAGES_TXT_CEILING,
// citing this one statement), so the tool writes no zip this read refuses.
constexpr uint64_t kMaxCentralBytes = 16u << 20;
constexpr uint64_t kMaxPagesTxtBytes = 1u << 20;

constexpr std::size_t kChunkBytes = 1u << 20;

uint16_t u16(const unsigned char* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}
uint32_t u32(const unsigned char* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

// `size` bytes at `offset`, whole, or false (a read error or the file ending
// first; errno says which where the system said anything).
bool read_at(int fd, void* out, std::size_t size, uint64_t offset) {
    auto* p = static_cast<unsigned char*>(out);
    while (size > 0) {
        const ssize_t n = ::pread(fd, p, size, static_cast<off_t>(offset));
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) {
            errno = 0;
            return false;
        }
        p += n;
        size -= static_cast<std::size_t>(n);
        offset += static_cast<uint64_t>(n);
    }
    return true;
}

bool write_all(int fd, const unsigned char* p, std::size_t size) {
    while (size > 0) {
        const ssize_t n = ::write(fd, p, size);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        p += n;
        size -= static_cast<std::size_t>(n);
    }
    return true;
}

std::string system_words(int err) {
    return err == 0 ? std::string("the file ended early")
                    : std::string(std::strerror(err));
}

// A PAGE'S SPELLING, any number: `page`, ASCII digits, `.jpg` (the tool's
// page_name whatever its padding; which pages pages.txt names is asked
// after it is read).
bool is_page_spelling(std::string_view name) {
    if (name.size() < 9) return false;
    if (!name.starts_with("page") || !name.ends_with(".jpg")) return false;
    const std::string_view digits = name.substr(4, name.size() - 8);
    return std::all_of(digits.begin(), digits.end(),
                       [](char c) { return c >= '0' && c <= '9'; });
}

// The swap's shape rule's two page spellings (the setup script's own
// patterns): `page` digits `.png`, and `page` digits `.jpg`.
bool is_stale_page_candidate(std::string_view name) {
    if (name.size() < 9) return false;
    if (!name.starts_with("page")) return false;
    if (!name.ends_with(".jpg") && !name.ends_with(".png")) return false;
    const std::string_view digits = name.substr(4, name.size() - 8);
    return std::all_of(digits.begin(), digits.end(),
                       [](char c) { return c >= '0' && c <= '9'; });
}

constexpr std::array<uint32_t, 256> make_crc_table() {
    std::array<uint32_t, 256> table{};
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int k = 0; k < 8; ++k)
            c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        table[i] = c;
    }
    return table;
}
constexpr std::array<uint32_t, 256> kCrcTable = make_crc_table();

// `incoming` removed whole, a failure one stderr line (the next drop onto
// the project removes it again).
void remove_incoming(const fs::path& incoming) {
    std::error_code ec;
    fs::remove_all(incoming, ec);
    if (ec) {
        std::fprintf(stderr,
                     "warptempo_gui: could not remove '%s': %s\n",
                     incoming.string().c_str(), ec.message().c_str());
    }
}

GuiScoreAddResult end_with(GuiScoreAddOutcome outcome, std::string words) {
    GuiScoreAddResult r;
    r.outcome    = outcome;
    r.diagnostic = std::move(words);
    return r;
}

// ONE ENTRY UNPACKED into `out` (created new), its CRC-32 checked against
// the central directory's as it is written, the file synced.
GuiScoreAddResult unpack_entry(int fd, const GuiScoreZipEntry& entry,
                               const fs::path& out, const std::atomic<bool>& cancel,
                               std::atomic<int64_t>& done_bytes) {
    const int w = ::open(out.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
                         0644);
    if (w < 0) {
        return end_with(GuiScoreAddOutcome::Failed,
                        "could not create '" + out.string() + "': " +
                            std::strerror(errno));
    }
    std::string buffer(std::min<std::size_t>(kChunkBytes, entry.size), '\0');
    auto* data = reinterpret_cast<unsigned char*>(buffer.data());
    uint64_t left   = entry.size;
    uint64_t offset = entry.data_offset;
    uint32_t crc    = 0;
    while (left > 0) {
        if (cancel.load(std::memory_order_relaxed)) {
            ::close(w);
            return end_with(GuiScoreAddOutcome::Cancelled, {});
        }
        const std::size_t n =
            static_cast<std::size_t>(std::min<uint64_t>(left, kChunkBytes));
        if (!read_at(fd, data, n, offset)) {
            const int err = errno;
            ::close(w);
            return end_with(GuiScoreAddOutcome::Failed,
                            "could not read '" + entry.name +
                                "' of the staged zip: " + system_words(err));
        }
        if (!write_all(w, data, n)) {
            const int err = errno;
            ::close(w);
            return end_with(GuiScoreAddOutcome::Failed,
                            "could not write '" + out.string() + "': " +
                                std::strerror(err));
        }
        crc = score_zip_crc32(crc, data, n);
        left -= n;
        offset += n;
        done_bytes.fetch_add(static_cast<int64_t>(n), std::memory_order_relaxed);
    }
    if (::fsync(w) != 0) {
        const int err = errno;
        ::close(w);
        return end_with(GuiScoreAddOutcome::Failed,
                        "could not sync '" + out.string() + "': " +
                            std::strerror(err));
    }
    if (::close(w) != 0) {
        return end_with(GuiScoreAddOutcome::Failed,
                        "could not close '" + out.string() + "': " +
                            std::strerror(errno));
    }
    if (crc != entry.crc) {
        char words[96];
        std::snprintf(words, sizeof words,
                      "' is %08x where the central directory says %08x",
                      static_cast<unsigned>(crc),
                      static_cast<unsigned>(entry.crc));
        return end_with(GuiScoreAddOutcome::Damaged,
                        "the CRC-32 of '" + entry.name + words);
    }
    return end_with(GuiScoreAddOutcome::Added, {});
}

// THE SWAP (the head): the renames in the setup script's order, then the
// folder brought to the zip's shape. Not interruptible.
std::optional<std::string> swap_into_score(const GuiScoreZip& zip,
                                           const fs::path&    incoming,
                                           const fs::path&    score) {
    std::error_code ec;
    fs::create_directory(score, ec);
    if (ec) return "could not create '" + score.string() + "': " + ec.message();
    std::vector<std::string> order = zip.page_names;
    order.emplace_back("pages.txt");
    if (zip.has_audio) order.emplace_back("audio.wav");
    for (const std::string& name : order) {
        fs::rename(incoming / name, score / name, ec);
        if (ec) {
            return "could not move '" + (incoming / name).string() +
                   "' to '" + (score / name).string() + "': " + ec.message();
        }
    }
    const std::set<std::string> named(zip.page_names.begin(),
                                      zip.page_names.end());
    std::vector<fs::path> stale;
    // THE OWNER'S WALK (directory_walk.h). AN ENTRY'S OWN FAULT ENDS THE
    // LISTING as the walk's does: its status's error is kept in `entry_ec`,
    // every later entry passed over, and the failure returned as a fault of
    // the walk itself is.
    std::error_code entry_ec;
    for_each_directory_entry(score, ec, [&](const fs::directory_entry& e) {
        if (entry_ec) return;
        const fs::file_status st = e.symlink_status(entry_ec);
        if (entry_ec) return;
        if (st.type() != fs::file_type::regular) return;
        const std::string name = e.path().filename().string();
        const bool stale_page = is_stale_page_candidate(name) &&
                                (name.ends_with(".png") || !named.contains(name));
        const bool stale_audio = name == "audio.wav" && !zip.has_audio;
        if (stale_page || stale_audio) stale.push_back(e.path());
    });
    if (entry_ec) ec = entry_ec;
    if (ec) return "could not list '" + score.string() + "': " + ec.message();
    for (const fs::path& p : stale) {
        fs::remove(p, ec);
        if (ec) return "could not remove '" + p.string() + "': " + ec.message();
    }
    return std::nullopt;
}

}  // namespace

uint64_t GuiScoreZip::data_bytes() const {
    uint64_t total = 0;
    for (const GuiScoreZipEntry& e : entries) total += e.size;
    return total;
}

uint32_t score_zip_crc32(uint32_t crc, const void* data, std::size_t size) {
    const auto* p = static_cast<const unsigned char*>(data);
    crc = ~crc;
    for (std::size_t i = 0; i < size; ++i)
        crc = kCrcTable[(crc ^ p[i]) & 0xFFu] ^ (crc >> 8);
    return ~crc;
}

std::expected<GuiScoreZip, std::string> read_score_zip(int fd,
                                                       uint64_t file_size) {
    using R = std::unexpected<std::string>;
    const auto io = [](const char* what) {
        return R(std::string("could not read ") + what + ": " +
                 system_words(errno));
    };

    // THE END RECORD, at the file's end with no comment.
    if (file_size < kEndRecordSize)
        return R(std::string("the file is too short to be a zip"));
    unsigned char end[kEndRecordSize];
    if (!read_at(fd, end, sizeof end, file_size - kEndRecordSize))
        return io("the end-of-central-directory record");
    if (u32(end) != kEndRecordSig)
        return R(std::string("no end-of-central-directory record at the "
                             "file's end"));
    const uint16_t disk        = u16(end + 4);
    const uint16_t central_disk = u16(end + 6);
    const uint16_t disk_count  = u16(end + 8);
    const uint16_t count       = u16(end + 10);
    const uint32_t central_size = u32(end + 12);
    const uint32_t central_at  = u32(end + 16);
    const uint16_t comment     = u16(end + 20);
    if (comment != 0) return R(std::string("the zip carries a comment"));
    if (disk != 0 || central_disk != 0 || disk_count != count)
        return R(std::string("the zip spans more than one disk"));
    if (count == 0xFFFF || central_size == 0xFFFFFFFFu ||
        central_at == 0xFFFFFFFFu)
        return R(std::string("the zip is a zip64"));
    if (file_size >= kEndRecordSize + kZip64LocatorSize) {
        unsigned char locator[4];
        if (!read_at(fd, locator, sizeof locator,
                     file_size - kEndRecordSize - kZip64LocatorSize))
            return io("the zip64 locator's place");
        if (u32(locator) == kZip64LocatorSig)
            return R(std::string("the zip is a zip64"));
    }
    if (static_cast<uint64_t>(central_at) + central_size !=
        file_size - kEndRecordSize)
        return R(std::string("the central directory does not end at the "
                             "end record"));
    if (count == 0) return R(std::string("the zip holds no entry"));
    if (central_size > kMaxCentralBytes)
        return R(std::string("the central directory is larger than 16 MiB"));

    std::string central(central_size, '\0');
    auto* cd = reinterpret_cast<unsigned char*>(central.data());
    if (!read_at(fd, cd, central_size, central_at))
        return io("the central directory");

    GuiScoreZip zip;
    std::set<std::string> names;
    // Each entry's whole span in the file, its local header to its bytes'
    // end, for the apart test.
    std::vector<std::pair<uint64_t, uint64_t>> spans;
    uint64_t at = 0;
    for (uint16_t i = 0; i < count; ++i) {
        if (at + kCentralSize > central_size)
            return R(std::string("the central directory ends inside an "
                                 "entry"));
        const unsigned char* h = cd + at;
        if (u32(h) != kCentralSig)
            return R(std::string("a central directory entry has no "
                                 "signature"));
        const uint16_t flags       = u16(h + 8);
        const uint16_t method      = u16(h + 10);
        const uint32_t crc         = u32(h + 16);
        const uint32_t packed      = u32(h + 20);
        const uint32_t size        = u32(h + 24);
        const uint16_t name_len    = u16(h + 28);
        const uint16_t extra_len   = u16(h + 30);
        const uint16_t comment_len = u16(h + 32);
        const uint16_t start_disk  = u16(h + 34);
        const uint32_t local_at    = u32(h + 42);
        if (at + kCentralSize + name_len + extra_len + comment_len >
            central_size)
            return R(std::string("the central directory ends inside an "
                                 "entry"));
        const std::string name(reinterpret_cast<const char*>(h + kCentralSize),
                               name_len);
        at += kCentralSize + name_len + extra_len + comment_len;

        if (name.empty()) return R(std::string("an entry has no name"));
        const std::string q = "'" + name + "'";
        if (name.find('/') != std::string::npos ||
            name.find('\\') != std::string::npos)
            return R(q + " is not at the zip's root");
        if (flags & kFlagEncrypted) return R(q + " is encrypted");
        if (flags & kFlagDataDescriptor)
            return R(q + " has a data descriptor");
        if ((flags & ~kFlagUtf8) != 0) {
            char words[64];
            std::snprintf(words, sizeof words,
                          " carries the general-purpose flags 0x%04x",
                          static_cast<unsigned>(flags));
            return R(q + words);
        }
        if (method != 0)
            return R(q + " is compressed (method " + std::to_string(method) +
                     ")");
        if (packed == 0xFFFFFFFFu || size == 0xFFFFFFFFu ||
            local_at == 0xFFFFFFFFu)
            return R(q + " is a zip64 entry");
        if (packed != size) return R(q + "'s two sizes differ");
        if (extra_len != 0) return R(q + " carries an extra field");
        if (comment_len != 0) return R(q + " carries a comment");
        if (start_disk != 0) return R(std::string("the zip spans more than "
                                                  "one disk"));
        if (name != "pages.txt" && name != "audio.wav" &&
            !is_page_spelling(name))
            return R(q + " is no file of a score");
        if (!names.insert(name).second) return R(q + " stands twice");

        // ITS LOCAL HEADER, agreeing with the central one.
        if (static_cast<uint64_t>(local_at) + kLocalSize + name_len >
            central_at)
            return R(q + "'s local header runs into the central directory");
        std::string local(kLocalSize + name_len, '\0');
        auto* l = reinterpret_cast<unsigned char*>(local.data());
        if (!read_at(fd, l, local.size(), local_at))
            return io("a local header");
        if (u32(l) != kLocalSig || u16(l + 6) != flags || u16(l + 8) != method ||
            u32(l + 14) != crc || u32(l + 18) != packed || u32(l + 22) != size ||
            u16(l + 26) != name_len || u16(l + 28) != 0 ||
            std::memcmp(l + kLocalSize, name.data(), name_len) != 0)
            return R(q + "'s local header disagrees with the central "
                         "directory");
        const uint64_t data_at = local_at + kLocalSize + name_len;
        if (data_at + size > central_at)
            return R(q + " runs into the central directory");
        spans.emplace_back(local_at, data_at + size);

        GuiScoreZipEntry entry;
        entry.name        = name;
        entry.data_offset = data_at;
        entry.size        = size;
        entry.crc         = crc;
        zip.entries.push_back(std::move(entry));
    }
    if (at != central_size)
        return R(std::string("the central directory holds more than its "
                             "entries"));
    std::sort(spans.begin(), spans.end());
    for (std::size_t i = 1; i < spans.size(); ++i) {
        if (spans[i].first < spans[i - 1].second)
            return R(std::string("two entries overlap"));
    }

    // pages.txt, BY THE PRODUCT'S OWN READER.
    const auto txt = std::find_if(
        zip.entries.begin(), zip.entries.end(),
        [](const GuiScoreZipEntry& e) { return e.name == "pages.txt"; });
    if (txt == zip.entries.end()) return R(std::string("no pages.txt"));
    if (txt->size > kMaxPagesTxtBytes)
        return R(std::string("pages.txt is larger than 1 MiB"));
    std::string bytes(txt->size, '\0');
    if (!read_at(fd, bytes.data(), bytes.size(), txt->data_offset))
        return io("pages.txt");
    auto table = parse_score_pages(bytes);
    if (!table) return R("pages.txt: " + table.error());

    // EVERY PAGE IT NAMES, AND NO PAGE IT DOES NOT.
    std::set<std::string> named;
    for (int i = 0; i < table->count(); ++i) {
        std::string page = score_page_file_name(i, table->count());
        if (!names.contains(page))
            return R("pages.txt names '" + page + "', which the zip does "
                     "not hold");
        named.insert(page);
        zip.page_names.push_back(std::move(page));
    }
    for (const GuiScoreZipEntry& e : zip.entries) {
        if (is_page_spelling(e.name) && !named.contains(e.name))
            return R("the page '" + e.name + "' is not one pages.txt names");
    }
    zip.has_audio = names.contains("audio.wav");
    return zip;
}

GuiScoreAddResult add_score_from_zip(const fs::path&          staged,
                                     const fs::path&          project_folder,
                                     const std::atomic<bool>& cancel,
                                     std::atomic<int64_t>&    done_bytes,
                                     std::atomic<int64_t>&    total_bytes,
                                     const std::function<bool()>& claim_swap) {
    const int fd = ::open(staged.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return end_with(GuiScoreAddOutcome::Failed,
                        "could not open the staged zip '" + staged.string() +
                            "': " + std::strerror(errno));
    }
    // The descriptor closed on every road out.
    struct Closer {
        int fd;
        ~Closer() { ::close(fd); }
    } closer{fd};

    struct stat st{};
    if (::fstat(fd, &st) != 0) {
        return end_with(GuiScoreAddOutcome::Failed,
                        "could not ask the size of '" + staged.string() +
                            "': " + std::strerror(errno));
    }
    const uint64_t file_size = static_cast<uint64_t>(st.st_size);
    auto zip = read_score_zip(fd, file_size);
    if (!zip) return end_with(GuiScoreAddOutcome::Refused, zip.error());
    total_bytes.store(static_cast<int64_t>(file_size + zip->data_bytes()),
                      std::memory_order_relaxed);
    if (cancel.load(std::memory_order_relaxed))
        return end_with(GuiScoreAddOutcome::Cancelled, {});

    // THE UNPACK, a stale folder of an earlier death removed first.
    const fs::path incoming = project_folder / kScoreIncomingName;
    std::error_code ec;
    fs::remove_all(incoming, ec);
    if (ec) {
        return end_with(GuiScoreAddOutcome::Failed,
                        "could not remove '" + incoming.string() + "': " +
                            ec.message());
    }
    fs::create_directory(incoming, ec);
    if (ec) {
        return end_with(GuiScoreAddOutcome::Failed,
                        "could not create '" + incoming.string() + "': " +
                            ec.message());
    }
    for (const GuiScoreZipEntry& entry : zip->entries) {
        GuiScoreAddResult r =
            unpack_entry(fd, entry, incoming / entry.name, cancel, done_bytes);
        if (r.outcome != GuiScoreAddOutcome::Added) {
            remove_incoming(incoming);
            return r;
        }
    }
    // THE LAST POINT OF CANCEL, the swap's claim (the head): past here the
    // swap runs whole and no cancel is taken.
    if (!claim_swap()) {
        remove_incoming(incoming);
        return end_with(GuiScoreAddOutcome::Cancelled, {});
    }
    if (auto failure =
            swap_into_score(*zip, incoming, score_folder_of(project_folder))) {
        remove_incoming(incoming);
        return end_with(GuiScoreAddOutcome::Failed, std::move(*failure));
    }
    // Empty now; a folder that will not go is a stderr line, the score
    // swapped all the same (the next drop onto the project removes it).
    remove_incoming(incoming);
    return end_with(GuiScoreAddOutcome::Added, {});
}
