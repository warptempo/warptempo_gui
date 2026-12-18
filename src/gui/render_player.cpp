#include "render_player.h"

#include "car_transport.h"          // GuiCarTransport::kCarSeekSeconds (the car's one seek)
#include "failure.h"                // GuiFailure (the decode refusal's shape)
#include "folder_overlay.h"
#include "render_output_naming.h"   // render_output_directory (the archive's
                                    // own name on the head unit)
#include "text_editor.h"            // next_session_id (the one modal counter)
#include "wav_io.h"                 // wav_probe, checked_audio_sample_count,
                                    // wav_read_full — called, never changed

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <system_error>
#include <utility>

using Folder    = AppState::RenderPlayer::Folder;
using Row       = AppState::FolderOverlayRow;
using Transport = AppState::RenderPlayer::Transport;

// THE REFUSED DEVICE'S CARD, one sentence for its two sayers: the tick's
// no-device arm (a drop under a sounding item) and a refused launch's rest
// (rest_if_launch_refused). ONE CLAUSE (2026-09-01): a card is one clause.
constexpr const char* kRenderPlayerNoDeviceCard =
    "No audio device to play the wav";

// -- Status --------------------------------------------------------------------

void GuiRenderPlayer::status(const std::string& line) {
    notifications.notify(AppState::NotificationClass::Normal, line);
}

// THE DECODE'S REFUSAL, TWO CLAUSES (GuiFailure, failure.h — 2026-09-02):
// the card says the wav reader's own words
// alone — the subject is the highlighted row on screen, so
// the sentence needs no name (the basename rule's own reasoning,
// failure.h) — and the stderr line names the FULL
// path beside those words, which is what a terminal is for. Composed here
// from the path and the words, never by parsing either.
void GuiRenderPlayer::refuse_decode(const std::filesystem::path& path,
                                    const std::string&           words) {
    GuiFailure f;
    f.diagnostic = "Cannot play '" + path.string() + "': " + words;
    f.display    = words;
    std::fprintf(stderr, "warptempo_gui: %s\n", f.diagnostic.c_str());
    status(f.display);
}

// -- The folders ----------------------------------------------------------------
//
// THE PLAYER HAS TWO LISTS (architect 2026-12-08; the ruling and his words
// at render_player.h's head): THIS PROJECT'S BATCH FOLDERS, which live
// inside `tmp/` and never rise above it (architect 2026-09-01: `tmp/` is
// their root, its batch folders and their cells the batch enumeration's),
// and THE ARCHIVE, every piece's final render flat, `<archive>/<folder>.wav`
// (what stands there is renders_dir.h's head), listed by name. A FINAL
// RENDER IS NO BATCH CELL: it carries no sidecars, so it cannot be loaded in
// place (the load road's own refusal, 2026-08-28), and its rows carry no
// render entry. The Archive lamp alone moves between the lists
// (toggle_archive), and every question below asks the list that stands.

bool GuiRenderPlayer::has_batch_render() const {
    return !renders_dir.enumerate_batch_folders().empty();
}

bool GuiRenderPlayer::has_archived_render() const {
    return !renders_dir.enumerate_archive_renders().empty();
}

bool GuiRenderPlayer::has_playable_render() const {
    return has_batch_render() || has_archived_render();
}

// THE REMEMBERED ANSWERS' ONE WRITER (the rules and every refresh are at
// AppState::RenderPlayer::renders_to_play): one walk of `tmp/` writes the
// batch bit, and the opener's own test is that bit OR the archive's walk —
// has_playable_render's two halves, each walked once.
void GuiRenderPlayer::refresh_remembered_renders() {
    AppState::RenderPlayer& rp = app.render_player;
    rp.batch_render_stands = has_batch_render();
    rp.renders_to_play     = rp.batch_render_stands || has_archived_render();
}

std::vector<Row> GuiRenderPlayer::listing_wavs() const {
    std::vector<Row> wavs;
    for (const Row& r : app.folder_overlay.rows) {
        if (r.kind == Row::Kind::Wav) wavs.push_back(r);
    }
    return wavs;
}

void GuiRenderPlayer::rebuild_rows(const std::filesystem::path& seat) {
    AppState::FolderOverlay& ov = app.folder_overlay;
    AppState::RenderPlayer&  rp = app.render_player;
    ov.rows.clear();
    // A NEW LISTING (AppState::FolderOverlay::listing): the rows refilled
    // are a new listing, and a RowTap sent against the last one names
    // nothing (the listing is the command's session).
    ov.listing = text_editor::next_session_id();

    auto folder_row = [](const std::string& name,
                         const std::filesystem::path& path) {
        Row r;
        r.kind = Row::Kind::Folder;
        r.name = name;
        r.path = path;
        return r;
    };
    switch (rp.folder) {
        case Folder::Root: {
            // THE ROOT IS `tmp/` (architect 2026-09-01, the ruling above): its
            // batch folders in the enumeration's own order (the leading
            // integer), each once (GuiRendersDir::enumerate_batch_folders,
            // the one owner of the root's folders, which the Play Renders
            // key's hold reads too), and NO `..` — there is nothing above it.
            for (const std::filesystem::path& folder :
                 renders_dir.enumerate_batch_folders())
                ov.rows.push_back(
                    folder_row(folder.filename().string(), folder));
            break;
        }
        case Folder::Batch: {
            // The cells of this batch in the enumeration's order — the order
            // `'` walks, reused as the play order. The way OUT is the foot
            // row's Up button, not a row.
            for (const AppState::RenderEntry& e :
                 renders_dir.enumerate_render_entries()) {
                if (e.batch_folder != rp.batch_dir) continue;
                Row r;
                r.kind  = Row::Kind::Wav;
                r.name  = e.wav_path.filename().string();
                r.path  = e.wav_path;
                r.entry = e;
                ov.rows.push_back(std::move(r));
            }
            break;
        }
        case Folder::Archive: {
            // THE ARCHIVE'S LIST (architect 2026-12-08): every final render
            // by name (the listing's owner, GuiRendersDir::
            // enumerate_archive_renders), each a Wav row named by its file's
            // name and CARRYING NO ENTRY — no batch cell, so nothing of the
            // load road can reach it (render_player_highlighted_entry).
            for (const std::filesystem::path& wav :
                 renders_dir.enumerate_archive_renders()) {
                Row r;
                r.kind = Row::Kind::Wav;
                r.name = wav.filename().string();
                r.path = wav;
                ov.rows.push_back(std::move(r));
            }
            break;
        }
    }

    // THE INITIAL HIGHLIGHT of every rebuild, THREE ARMS IN ORDER: the
    // transport's item's row when it is in this listing; else the row of
    // `seat` when the caller named one and it is listed; else NONE —
    // A ROW IS LIT ONLY WHERE IT REFLECTS SOMETHING (architect 2026-11-27,
    // folder_overlay.h's head), and the first two arms are what a row here
    // can reflect.
    // THE SECOND ARM HAS TWO NAMERS, each something happening right now and
    // never a memory of where the band once was. UP (architect 2026-09-11):
    // pressing Up inside a batch folder — "I'm pressing Up on a specific
    // folder, and I expect that folder to be highlighted" — so up() names the
    // folder it is leaving and the root listing seats the band on that
    // folder's row. THE OPEN A RENDER'S END MAKES (architect 2026-12-08, a
    // single render opens the player with its own row lit; GuiRenderedSeat):
    // open() names the render just written and its listing — the newest batch
    // folder, or the archive's — seats the band on that render's row, nothing
    // bound and nothing playing, so Play plays it and the row keys act on it.
    // EVERY OTHER CALLER NAMES NONE, and ENTERING A FOLDER STAYS
    // MEMORY-LESS: no row lit, or the item's row when the item lives there,
    // and a file played earlier that is no longer the item is never sought
    // out. A named row that is not in the listing — a folder deleted while
    // the player stood, the listing being rebuilt from disk at every entry,
    // or a named render missing after its success, a breach no road makes —
    // falls through to none like any other miss. FROM NONE the Play button
    // and the car's toggle resume a bound item listed here or play the
    // listing's first render (render_player_band_row; at the root, nothing
    // to play) and the walk
    // takes the first row (folder_overlay::move_highlight_target).
    ov.highlight_row = -1;
    bool seated = false;
    if (!rp.item.empty()) {
        for (size_t i = 0; i < ov.rows.size(); ++i) {
            if (ov.rows[i].kind == Row::Kind::Wav &&
                ov.rows[i].path == rp.item) {
                ov.highlight_row = static_cast<int>(i);
                seated = true;
                break;
            }
        }
    }
    // A path names one row (a folder's path is never a wav's), so the arm
    // asks the path alone, up()'s folder row and the open's render row alike.
    if (!seated && !seat.empty()) {
        for (size_t i = 0; i < ov.rows.size(); ++i) {
            if (ov.rows[i].path == seat) {
                ov.highlight_row = static_cast<int>(i);
                break;
            }
        }
    }
    // THE SEATED ROW LANDS CENTERED on EVERY rebuild — the open's
    // listing, a folder entered and the Up act's root entry — since each is
    // a fresh listing opening, and with none lit the listing rests at its
    // top (the chrome's scroll rules, folder_overlay.h's head; architect
    // 2026-10-26).
    // THE HEAD UNIT WITH IT: a rebuild reseats the band, and with nothing
    // sounding the band IS the published title (the rule at
    // publish_media_state), so every entry is a display edge — the open's
    // root listing, a folder entered, and the Up act's root entry, which is
    // why neither open() nor up() carries a tail push of its own.
    // UNDER THE UP ACT THIS PUSH IS THE LAST WORD OVER THE STOP BODY'S FORK,
    // whose push still carries the item the unload ahead of this entry has
    // since dropped; it lands last because the entry is the last thing that
    // act does. The gate is the movers' own: a LIVE transport publishes its
    // item whatever listing is on the screen — a folder entered mid-play
    // changes nothing the head unit shows.
    if (rp.transport != Transport::Live) publish_media_state();
}

void GuiRenderPlayer::enter(Folder folder, const std::filesystem::path& dir,
                            const std::filesystem::path& seat) {
    app.render_player.folder    = folder;
    app.render_player.batch_dir = dir;
    rebuild_rows(seat);
}

// THE UP WALL'S ONE OWNER (the contract is at the declaration, app_state.h):
// the root is `tmp/` and there is nothing above it, and the archive is flat;
// a batch folder alone has a folder above it.
bool render_player_up_actionable(const AppState& a) {
    return a.render_player.folder == AppState::RenderPlayer::Folder::Batch;
}

void GuiRenderPlayer::up() {
    // THE ROOT IS SILENT (architect 2026-08-31): a benign one-dimensional
    // refusal already at its state says nothing — THE UP BUTTON'S GREY IS
    // the glance that says it. The wall is asked through the predicate above, which the
    // button's enabled bit reads too, so the act and the button cannot disagree.
    if (!render_player_up_actionable(app)) return;
    // THE FOLDER BEING LEFT, read before the act runs: the root entry below
    // rewrites `batch_dir`, and the band's seat wants the folder this press
    // was made in (the rule is at rebuild_rows' seat block). The unload
    // between them leaves the field alone — it clears the ITEM's fields, not
    // the listing's place — so this copy is what survives both.
    const std::filesystem::path came_from = app.render_player.batch_dir;
    // UP UNLOADS THE ITEM (architect 2026-09-04, in his words: "The Up button
    // should simply stop audio and drop the selection, not pause it. It should
    // make it like when you first open the player: nothing is loaded"). WHY AN
    // UNLOAD RATHER THAN A PAUSE: the row carries no stop button and none is
    // wanted, and the car's dashboard has no stop either — so Up, the one act
    // that LEAVES the item's folder, is where stopping lives, and leaving the
    // folder means nothing is loaded. An unloaded transport is IDLE and the
    // root's listing is folder rows — the play/pause face reads the highlight ahead of the transport
    // (render_player_highlight_act_row), so it says "Open Folder" over a
    // transport that is doing exactly nothing, and no face can lie about the
    // sound.
    //
    // The ordering the engine's pointer demands is the shared body's (the
    // contract at unload_item's declaration), and the Up tail is what keeps
    // the mode bit standing through it — the player is not going anywhere.
    // What is UP'S OWN is the root entry — the listing rebuilt with no item
    // and SEATED ON THE FOLDER JUST LEFT (architect 2026-09-11: the press was
    // made in that folder and the band lands on it). THE HEAD UNIT'S PUSH
    // RIDES THAT
    // ENTRY and this act carries none of its own: the stop body's fork inside
    // the unload has already pushed a state carrying the very item this act is
    // dropping, and the entry's own push — the last thing to run here, with
    // the item's fields already cleared — is what supersedes it, naming the
    // folder the band just landed on. REPEAT ONE IS UNTOUCHED: the
    // lamp is session state that an open() resets and nothing else writes,
    // and going up a folder is not an open.
    unload_item(UnloadTail::Up);
    enter(Folder::Root, {}, came_from);
}

// THE ROOT'S BATCH-FOLDER COUNT (the contract is at the declaration,
// app_state.h): the listing's own Folder rows while it stands at the root.
int render_player_root_folder_count(const AppState& a) {
    if (a.render_player.folder != AppState::RenderPlayer::Folder::Root) return 0;
    int n = 0;
    for (const Row& r : a.folder_overlay.rows)
        if (r.kind == Row::Kind::Folder) ++n;
    return n;
}

// THE LISTED FOLDER'S RENDERS (the contract is at the declaration,
// app_state.h): the listing's own Wav rows while it stands inside a batch.
int render_player_batch_render_count(const AppState& a) {
    if (a.render_player.folder != AppState::RenderPlayer::Folder::Batch)
        return 0;
    int n = 0;
    for (const Row& r : a.folder_overlay.rows)
        if (r.kind == Row::Kind::Wav) ++n;
    return n;
}

// WOULD DELETE ACT (the contract at the declaration): the band on a row of the
// kind the list's plain press deletes — a batch folder at the root, a render
// inside a batch folder or in the archive's list.
bool render_player_delete_actionable(const AppState& a) {
    const AppState::FolderOverlay& ov = a.folder_overlay;
    if (ov.highlight_row < 0 ||
        ov.highlight_row >= static_cast<int>(ov.rows.size()))
        return false;
    const Row::Kind kind = ov.rows[static_cast<size_t>(ov.highlight_row)].kind;
    switch (a.render_player.folder) {
        case Folder::Root:    return kind == Row::Kind::Folder;
        case Folder::Batch:
        case Folder::Archive: return kind == Row::Kind::Wav;
    }
    return false;
}

// WOULD DELETE'S LONG PRESS ACT (the contract at the declaration): the
// listing holds a row of the kind its list deletes — any batch folder at the
// root, any render inside a batch folder — whatever row is lit; NEVER IN THE
// ARCHIVE'S LIST, where the hold does nothing (the asymmetry at
// RenderPlayerHintState::delete_shift_differs, architect 2026-12-08).
bool render_player_delete_all_actionable(const AppState& a) {
    switch (a.render_player.folder) {
        case Folder::Root:    return render_player_root_folder_count(a) > 0;
        case Folder::Batch:   return render_player_batch_render_count(a) > 0;
        case Folder::Archive: return false;
    }
    return false;
}

// WOULD SHARE ACT (the contract at the declaration): the archive's list and
// the band on one of its renders.
bool render_player_share_actionable(const AppState& a) {
    const AppState::FolderOverlay& ov = a.folder_overlay;
    if (a.render_player.folder != Folder::Archive) return false;
    if (ov.highlight_row < 0 ||
        ov.highlight_row >= static_cast<int>(ov.rows.size()))
        return false;
    return ov.rows[static_cast<size_t>(ov.highlight_row)].kind ==
           Row::Kind::Wav;
}

// A FOLDER DELETE, ANSWERED (the contract is at the declaration).
void GuiRenderPlayer::delete_batch_folders(
        const std::vector<std::filesystem::path>& folders) {
    AppState::RenderPlayer& rp = app.render_player;
    if (!rp.active || folders.empty()) return;
    // A BOUND ITEM IN A FOLDER ABOUT TO GO IS UNLOADED FIRST (architect
    // 2026-11-25): from inside a folder the item, when one is bound, lives
    // there, and the question's rise has paused it; the Up tail is up()'s own
    // unload (the engine fenced and rebound off the item's buffer, the item's
    // fields cleared, the transport IDLE), so no transport, scrub, Repeat One
    // replay or car act reads a file that is gone. At the root nothing is
    // bound (up() unloads on the way there, open() binds none), and the
    // question's veil and the car's prompt guard keep the listing as it stood
    // until this answer. IN THE ARCHIVE'S LIST (the Play Renders key's hold
    // answered there, architect 2026-12-18) the bound item, when one is, is
    // an archived render — the archive lies outside every project folder
    // (renders_dir.h's head), and the list was entered through
    // toggle_archive, which unloads on the way — so no folder below matches
    // it and it stays bound and paused as the question's rise left it.
    if (!rp.item.empty()) {
        for (const std::filesystem::path& f : folders) {
            if (rp.item.parent_path() == f) {
                unload_item(UnloadTail::Up);
                break;
            }
        }
    }
    // THE BOUNDS, THE REMOVE AND THE FAILURE NOTICES: the one removal of
    // parked batch folders (remove_batch_folders, below).
    remove_batch_folders(folders);
    // THE KEY'S REMEMBERED ANSWERS, REFRESHED after the removal, whatever
    // failed (architect 2026-12-18; the enumeration at
    // AppState::RenderPlayer::renders_to_play): under the standing player
    // the Play Renders key's hold reads the batch bit
    // (delete_batch_renders_would_act), so the bit is true to the disk
    // before the next publish, and the close below reads the same walk's
    // answer — has_playable_render's two halves, walked once here.
    refresh_remembered_renders();
    // THE LISTING FROM DISK AGAIN, whatever failed: a partial removal shows
    // what is left, and AFTER A DELETE NO ROW IS LIT (architect 2026-11-27:
    // "None" — "Like a file manager, for example, if I delete a file, it
    // won't automatically select the first file on the list. It'll just have
    // no selection."; folder_overlay.h's head): the rebuild names no folder
    // to seat on (the folder the band stood on is gone, and so is the one a
    // delete from inside a folder leaves), so its seat rule lights none.
    // THE SCROLL (the chrome's, folder_overlay.h's head): a delete in the
    // folder list keeps that list where it stood; a delete from inside a
    // folder lands in another listing, which rests at its top as every entry
    // does. FROM THE ARCHIVE'S LIST (the Play Renders key's hold answered
    // there, architect 2026-12-18: "the archive list stays as it is, since
    // nothing on it changed") NOTHING IS RE-LISTED: no batch folder is a row
    // of it, so its rows, its listing, the lit row, the scroll and a bound
    // archived item all stand as they were.
    if (rp.folder != Folder::Archive) enter(Folder::Root, {}, {});
    // NOTHING LEFT TO PLAY IN EITHER LIST CLOSES THE PLAYER (architect
    // 2026-10-01, the last folder gone; widened to the player's two lists,
    // 2026-12-08, the planner's derivation — the player stands while there
    // is anything to play in either list, has_playable_render, the one
    // predicate, read here off the refresh above): the player takes itself
    // down through its own close act — the PLAYER key's road, the same
    // unload and the same restore — rather than standing over two empty
    // lists. WITH A RENDER IN THE ARCHIVE it stands on the root's empty
    // list, the lamp dark, one press of the lamp showing the archive — or,
    // from the archive's list, on that list as it stood.
    if (!rp.renders_to_play) close();
}

// THE PARKED BATCH FOLDERS' REMOVAL (the contract is at the declaration).
void GuiRenderPlayer::remove_batch_folders(
        const std::vector<std::filesystem::path>& folders) {
    // THE BOUNDS AND THE REMOVE are the one batch-folder deletion's
    // (remove_batch_folder, renders_dir.h, shared with the load in place's
    // tail): only a directory directly under this project's own `tmp/`,
    // named by the listing it came from, goes, and it goes for good. The
    // batch root is re-derived here from the source, the same owner the
    // listing's enumeration and every dispatcher name their folders by, so a
    // parked path that is anything else — `tmp/` itself, a path outside it, a
    // file — is refused whole.
    const std::filesystem::path batch_root =
        project_batch_root(app.source_audio_path);
    for (const std::filesystem::path& f : folders) {
        std::error_code ec;
        switch (remove_batch_folder(batch_root, f, ec)) {
            case BatchFolderRemoval::Removed:
                break;
            case BatchFolderRemoval::OutOfBounds:
                std::fprintf(stderr,
                             "warptempo_gui: delete refused: '%s' is not a "
                             "batch folder under '%s'\n",
                             f.string().c_str(), batch_root.string().c_str());
                break;
            case BatchFolderRemoval::Failed: {
                const GuiFailure fail = path_failure(
                    "Could not delete ", f, f.filename().string(),
                    ": " + ec.message());
                std::fprintf(stderr, "warptempo_gui: %s\n",
                             fail.diagnostic.c_str());
                notifications.notify(AppState::NotificationClass::Critical,
                                     fail.display);
                break;
            }
        }
    }
}

// ONE RENDER'S DELETE, ANSWERED (the contract is at the declaration).
void GuiRenderPlayer::delete_render(const AppState::RenderEntry& entry) {
    AppState::RenderPlayer& rp = app.render_player;
    if (!rp.active) return;
    // THE FOLDER'S LAST RENDER IS THE FOLDER'S DELETE (architect 2026-11-25):
    // with one render listed the answered tap hands straight to the one
    // folder delete, before any per-file work, so the whole folder is removed
    // through the body the hold's answer runs and the player goes up; that
    // delete unloads a bound item first.
    if (render_player_batch_render_count(app) <= 1) {
        delete_batch_folders({entry.batch_folder});
        return;
    }
    // THE BOUND ITEM. This render: unloaded through up()'s own road (the Up
    // tail; the player stands on with nothing loaded), so no transport,
    // scrub, Repeat One replay or car act reads the file about to go. Another
    // render of this folder: it stays bound and paused as the question's
    // rise left it, and the removed render is struck from its item folder —
    // the list resume()'s end rule and the natural end's advance walk — its
    // index following, so nothing walks into the gone
    // file (strike_from_item_folder).
    if (rp.item == entry.wav_path) unload_item(UnloadTail::Up);
    else                           strike_from_item_folder(entry.wav_path);
    // THE RENDER'S WHOLE FILE SET, the cell's one enumeration
    // (batch_cell_file_set, renders_dir.h). A file already missing is the
    // ordinary case (the staging sibling, a sidecar never written) and is
    // silent; a removal that fails is one stderr line per file with its full
    // path, and ONE CRITICAL card for the render, named by its entry id
    // (render_entry_id, the question's own spelling) with the first failure's
    // words (failure.h's two clauses).
    bool carded = false;
    for (const std::filesystem::path& p :
         batch_cell_file_set(entry.batch_folder, entry.basename)) {
        std::error_code ec;
        std::filesystem::remove(p, ec);
        if (!ec) continue;
        const GuiFailure fail = path_failure(
            "Could not delete ", p, render_entry_id(entry),
            ": " + ec.message());
        std::fprintf(stderr, "warptempo_gui: %s\n", fail.diagnostic.c_str());
        if (!carded) {
            notifications.notify(AppState::NotificationClass::Critical,
                                 fail.display);
            carded = true;
        }
    }
    // THE LISTING FROM DISK AGAIN, whatever failed, and AFTER A DELETE NO ROW
    // IS LIT (architect 2026-11-27: "None" — "Like a file manager, for
    // example, if I delete a file, it won't automatically select the first
    // file on the list. It'll just have no selection."; folder_overlay.h's
    // head). The rebuild's own seat rule would light a bound item's row — a
    // surviving render of this folder, paused by the question's rise — and
    // this seat after it is the delete's: none, the item staying bound and
    // paused, the Play button and the car's toggle resuming it and lighting
    // its row then (render_player_band_row, play_button_act). THE SCROLL
    // STAYS WHERE IT STOOD (the chrome's, folder_overlay.h's head), and the
    // head unit is told the title anew off a non-live transport (the
    // question paused it).
    enter(Folder::Batch, entry.batch_folder, {});
    (void)folder_overlay::set_highlight(app, -1);
    if (rp.transport != Transport::Live) publish_media_state();
}

// THE BOUND ITEM'S FOLDER LESS A DELETED RENDER (the contract at the
// declaration).
void GuiRenderPlayer::strike_from_item_folder(const std::filesystem::path& wav) {
    AppState::RenderPlayer& rp = app.render_player;
    if (rp.item.empty()) return;
    for (size_t i = 0; i < rp.item_folder.size(); ++i) {
        if (rp.item_folder[i].path != wav) continue;
        rp.item_folder.erase(rp.item_folder.begin() +
                             static_cast<std::ptrdiff_t>(i));
        if (static_cast<int>(i) < rp.item_index) --rp.item_index;
        return;
    }
}

// AN ARCHIVED RENDER'S DELETE, ANSWERED (the contract is at the
// declaration): delete_render's shape, on the archive's one render.
void GuiRenderPlayer::delete_archived_render(const std::filesystem::path& wav) {
    AppState::RenderPlayer& rp = app.render_player;
    if (!rp.active || wav.empty()) return;
    // THE BOUND ITEM, delete_render's rule: this render unloaded through
    // up()'s own road, another render struck from the item's folder and left
    // bound and paused as the question's rise left it.
    if (rp.item == wav) unload_item(UnloadTail::Up);
    else                strike_from_item_folder(wav);
    // THE RENDER'S FILE SET (archived_render_file_set, renders_dir.h, each
    // path composed by its owner): a file already missing is the ordinary
    // case (the staging sibling, a fingerprint never written) and is silent;
    // a removal that fails is one stderr line per file with its full path,
    // and ONE CRITICAL card for the render, named by its file's name in the
    // archive — the row's own name, which is the question's spelling
    // (GuiInputHandler::render_player_delete) — with the first failure's
    // words (failure.h's two clauses).
    bool carded = false;
    for (const std::filesystem::path& p : archived_render_file_set(wav)) {
        std::error_code ec;
        std::filesystem::remove(p, ec);
        if (!ec) continue;
        const GuiFailure fail = path_failure(
            "Could not delete ", p, wav.filename().string(),
            ": " + ec.message());
        std::fprintf(stderr, "warptempo_gui: %s\n", fail.diagnostic.c_str());
        if (!carded) {
            notifications.notify(AppState::NotificationClass::Critical,
                                 fail.display);
            carded = true;
        }
    }
    // THE LISTING FROM DISK AGAIN, whatever failed, NO ROW LIT (architect
    // 2026-11-27: "None"; delete_render's seat after its rebuild, for its
    // reason), THE SCROLL KEPT (the chrome's: the same list rebuilt,
    // PlayerSurface's scroll rule), and the head unit told the title anew
    // off a non-live transport (the question paused it).
    enter(Folder::Archive, {}, {});
    (void)folder_overlay::set_highlight(app, -1);
    if (rp.transport != Transport::Live) publish_media_state();
    // THE ARCHIVE'S LAST RENDER (the planner's derivation, architect
    // 2026-12-08; the one predicate, has_playable_render): with a render
    // still in the batch lists the player STAYS on the empty list, the lamp
    // lit saying which; with nothing to play in either list it closes itself
    // through its own close act, delete_batch_folders' rule.
    if (!has_playable_render()) close();
}

void GuiRenderPlayer::open_row(int index, bool tapped) {
    const AppState::FolderOverlay& ov = app.folder_overlay;
    if (index < 0 || index >= static_cast<int>(ov.rows.size())) return;
    // The row is copied: the act below rebuilds the listing under it.
    const Row row = ov.rows[static_cast<size_t>(index)];
    switch (row.kind) {
        case Row::Kind::Folder:
            switch (app.render_player.folder) {
                case Folder::Root:
                    // Entering names no folder to seat on: no row lit, or
                    // the item's row if the item lives in here (the seat
                    // rule at rebuild_rows).
                    enter(Folder::Batch, row.path, {});
                    return;
                case Folder::Batch:
                case Folder::Archive:
                    return;   // a list of renders carries no folder rows
            }
            return;
        case Row::Kind::Wav: {
            const std::vector<Row> wavs = listing_wavs();
            int wi = -1;
            for (size_t i = 0; i < wavs.size(); ++i) {
                if (wavs[i].path == row.path) { wi = static_cast<int>(i); break; }
            }
            play_wav(row.path, wavs, wi, tapped);
            return;
        }
        case Row::Kind::Plain:
        case Row::Kind::Disabled:
            return;   // the pickers' kinds; no player listing carries them
    }
}

// The three below are the WIDGET'S mechanics (folder_overlay.h owns where the
// band may sit, for every content alike); the Load in place and Delete
// buttons' enabled bits read the highlight (render_player_button_enabled),
// and the OVERLAY section carries the new highlight and those bits together
// at its next publish.
//
// AND THE HEAD UNIT'S PUSH BESIDE IT (architect 2026-09-12, from the car):
// off a live transport the published title is THE SILENCE TRACK, which names
// the HIGHLIGHTED ROW, so a band move is a display edge like any other and
// each mover pushes AFTER its write. THE GATE IS
// `transport != Live`, because a live title is the item whatever the band is
// doing — walking the band under a playing item changes nothing the head unit
// shows, and a push per step over a binder is not free. The two wrappers
// are the whole glass road here: the highlight pair's walk, the row tap's
// first half (folder_overlay_highlight_row's player arm, the RowTap door)
// and THE CAR'S OWN Previous / Next AT REST, which compose this body rather than
// walking a listing of their own and so reach the head unit's title through
// this very push. The third writer is
// rebuild_rows, which pushes in its own body, while play_wav's seat writes
// the widget direct and publishes at its tail with the item it just bound.
void GuiRenderPlayer::move_highlight(int delta) {
    if (folder_overlay::move_highlight(app, delta)) {
        abandon_paused_resume_if_band_left_item();
        if (app.render_player.transport != Transport::Live)
            publish_media_state();
    }
}

void GuiRenderPlayer::set_highlight(int index) {
    if (folder_overlay::set_highlight(app, index)) {
        abandon_paused_resume_if_band_left_item();
        if (app.render_player.transport != Transport::Live)
            publish_media_state();
    }
}

// THE ABANDON: the contract is at the declaration. Silent unless a paused
// item is actually resting there, and a highlight ON NO ROW counts as left
// exactly as a highlight on a FOLDER row does — neither can be the item's own
// Wav row.
void GuiRenderPlayer::abandon_paused_resume_if_band_left_item() {
    AppState::RenderPlayer& rp = app.render_player;
    if (rp.transport != Transport::Paused || rp.resume_frame == 0) return;
    const AppState::FolderOverlay& ov = app.folder_overlay;
    if (ov.highlight_row >= 0 &&
        ov.highlight_row < static_cast<int>(ov.rows.size()) &&
        ov.rows[static_cast<size_t>(ov.highlight_row)].path == rp.item)
        return;
    rp.resume_frame = 0;
}

const AppState::RenderEntry* render_player_highlighted_entry(const AppState& a) {
    const AppState::FolderOverlay& ov = a.folder_overlay;
    if (ov.highlight_row < 0 ||
        ov.highlight_row >= static_cast<int>(ov.rows.size()))
        return nullptr;
    const Row& r = ov.rows[static_cast<size_t>(ov.highlight_row)];
    if (r.kind != Row::Kind::Wav || !r.entry) return nullptr;
    return &*r.entry;
}

const AppState::RenderEntry* GuiRenderPlayer::highlighted_entry() const {
    return render_player_highlighted_entry(app);
}

// THE ROW THE BAND NAMES (the contract at the declaration, app_state.h):
// the lit row, else in a list of renders (a batch folder, the archive's) the
// bound item's row where it is listed, else the listing's first render, else
// none.
int render_player_band_row(const AppState& a) {
    const AppState::FolderOverlay& ov = a.folder_overlay;
    const int n = static_cast<int>(ov.rows.size());
    if (ov.highlight_row >= 0 && ov.highlight_row < n) return ov.highlight_row;
    if (a.render_player.folder == Folder::Root) return -1;
    if (!a.render_player.item.empty()) {
        for (int i = 0; i < n; ++i) {
            const Row& r = ov.rows[static_cast<size_t>(i)];
            if (r.kind == Row::Kind::Wav && r.path == a.render_player.item)
                return i;
        }
    }
    for (int i = 0; i < n; ++i)
        if (ov.rows[static_cast<size_t>(i)].kind == Row::Kind::Wav) return i;
    return -1;
}

// THE ROW PLAY WOULD OPEN (architect 2026-08-31) — the contract and the
// three-reader inventory are at the declaration (app_state.h). The fork is the
// band's row (render_player_band_row: the lit row, or with none lit inside a
// folder the bound item's row or its first render) — its KIND plus one
// identity compare: a folder is
// always somewhere to go, a
// wav is somewhere to go unless it is what is already bound, and the
// transport's own item hands the press back to the transport. (Going up is
// the foot row's own button; no row navigates.)
int render_player_highlight_act_row(const AppState& a) {
    const AppState::FolderOverlay& ov = a.folder_overlay;
    const int row = render_player_band_row(a);
    if (row < 0) return -1;
    const Row& r = ov.rows[static_cast<size_t>(row)];
    switch (r.kind) {
        case Row::Kind::Folder:
            // A FOLDER ROW IN A LISTING THAT CARRIES NONE cannot exist: only
            // the root — `tmp/` itself — builds folder rows (rebuild_rows),
            // which is also why open_row's own batch arm returns doing
            // nothing — no producer, so this arm claims no dead press.
            return row;
        case Row::Kind::Wav:
            return r.path == a.render_player.item ? -1 : row;
        case Row::Kind::Plain:
        case Row::Kind::Disabled:
            return -1;   // the pickers' kinds; no player listing carries them
    }
    return -1;
}

// THE PLAY/PAUSE FACE — the contract and the readers are at the declaration
// (app_state.h). play_button_act's two forks in the act's own order, read
// without acting: the highlight's row first, then transport_toggle_act's
// three states on two faces (PAUSE while LIVE, PLAY otherwise).
PlayerPlayFace render_player_play_face(const AppState& a) {
    if (const int row = render_player_highlight_act_row(a); row >= 0) {
        const Row& r = a.folder_overlay.rows[static_cast<size_t>(row)];
        return r.kind == Row::Kind::Folder ? PlayerPlayFace::OpenFolder
                                           : PlayerPlayFace::Play;
    }
    switch (a.render_player.transport) {
        case Transport::Live:   return PlayerPlayFace::Pause;
        case Transport::Paused:
        case Transport::Idle:   break;
    }
    return PlayerPlayFace::Play;
}

// THE NEXT TRACK'S WALL (the contract at the declaration, app_state.h): an
// item must be bound, and it must not be the last of its folder — nothing
// loops, so the folder's end is where the step stops. The terms are the
// step's own leading refusals in its own order (item_index is written with
// the item in play_wav and cleared with it in unload_item).
bool render_player_next_track_actionable(const AppState& a) {
    const AppState::RenderPlayer& rp = a.render_player;
    if (rp.item.empty() || rp.frames <= 0) return false;
    const int n = static_cast<int>(rp.item_folder.size());
    return rp.item_index >= 0 && rp.item_index + 1 < n;
}

// THE FOOT ROW'S ENABLED BIT — the contract, the per-act arms' rationale
// and the reader inventory are at the declaration (app_state.h). Each arm
// below is the act's own leading refusals in the act's own order.
bool render_player_button_enabled(const AppState& a,
                                  const GuiPlayback& playback,
                                  AppState::PlayerButtonAct act) {
    const AppState::RenderPlayer& rp = a.render_player;
    using Transport = AppState::RenderPlayer::Transport;
    switch (act) {
        // THE TWO SKIPS' FACES ARE THE SCORE VIEWER'S (architect 2026-12-05):
        // grey where neither the tap nor the hold would move the position
        // (render_player_skip_actionable, the act's own leading return, asked
        // of both forms — the twin rule), at the item's rate.
        case AppState::PlayerButtonAct::SkipBack:
        case AppState::PlayerButtonAct::SkipForward: {
            const bool forward = act == AppState::PlayerButtonAct::SkipForward;
            const int64_t rate = rp.rate;
            return render_player_skip_actionable(a, playback, rate, forward,
                                                 false) ||
                   render_player_skip_actionable(a, playback, rate, forward,
                                                 true);
        }
        case AppState::PlayerButtonAct::PlayPause: {
            // THE HIGHLIGHT'S ARM FIRST, the act's own order (2026-08-31):
            // a row to open is an act in every transport state, so the button
            // is live even where the transport alone would have nothing to do.
            // AND THE DEVICE TERM SITS INSIDE IT, on the row's own KIND —
            // open_row's fork read without acting (2026-09-02): a FOLDER
            // row ENTERS a listing and sounds nothing, so it needs no device
            // and stays lit; the other arm is a play and takes the term. The
            // reasoning is at the declaration.
            if (const int row = render_player_highlight_act_row(a); row >= 0) {
                const Row& r = a.folder_overlay.rows[static_cast<size_t>(row)];
                if (r.kind == Row::Kind::Folder) return true;
                return !playback.device_absent();
            }
            // THE TRANSPORT TAIL, EVERY ACT OF WHICH SOUNDS
            // (transport_toggle_act: a live transport pauses, a paused one
            // RESUMES; an IDLE one has no item, the invariant at
            // AppState::RenderPlayer::transport, and does nothing) — so the
            // never-came-up device greys the whole tail. It is not
            // device_unavailable: the player's road reaches play(), which
            // reopens a dead stream at its head, so a route that dropped
            // mid-session is exactly what a press repairs.
            if (playback.device_absent()) return false;
            return rp.transport != Transport::Idle;
        }
        // THE HIGHLIGHT PAIR (architect 2026-10-10): the band walk's own
        // question, through the step's one owner, so the button and its
        // walk cannot disagree about the wall.
        case AppState::PlayerButtonAct::HighlightDown:
            return folder_overlay::move_highlight_actionable(a, +1);
        case AppState::PlayerButtonAct::HighlightUp:
            return folder_overlay::move_highlight_actionable(a, -1);
        case AppState::PlayerButtonAct::Up:
            // THE ACT'S OWN WALL, through its one owner (2026-09-01): the
            // root is `tmp/` and there is nothing above it, and the archive
            // is flat (2026-12-08). No twin — the
            // button admits no modifier, so the plain form is the whole set.
            return render_player_up_actionable(a);
        // LOAD IN PLACE: the act's two leading refusals in the act's own
        // order — the lock and the recipe-less highlight. THE LOCK IS BOTH
        // LOCKS (2026-09-10; authoring_locked, app_state.h): the load rewrites
        // both marker stores and the engine block and pushes an entry, so grid
        // iterations greys this button exactly as a read-only tab does.
        case AppState::PlayerButtonAct::LoadInPlace:
            return !authoring_locked(a) &&
                   render_player_highlighted_entry(a) != nullptr;
        // DELETE (architect 2026-09-29; in both lists 2026-11-25): the act's
        // questions under the twin rule — the plain press's
        // (render_player_delete_actionable, a lit row of its list's kind) OR
        // the long press's (render_player_delete_all_actionable, any row of
        // that kind) — so WITH NO ROW LIT the key stays live for its hold and
        // its tap cards (architect 2026-11-27; the rule at the declarations).
        // A RUNNING RENDER IS NO TERM: no run can
        // stand while the player does (every commanded render stands under
        // the progress page and ends before the player opens, open()'s head,
        // and nothing under the player starts one). THE LOCKS ARE NO TERM: a
        // delete writes no authoring.
        // In the archive's list the OR is the plain press's alone, the hold
        // answering false there (architect 2026-12-08).
        case AppState::PlayerButtonAct::Delete:
            return render_player_delete_actionable(a) ||
                   render_player_delete_all_actionable(a);
        // SHARE (architect 2026-12-08): the act's own leading refusal, a
        // render lit in the archive's list.
        case AppState::PlayerButtonAct::Share:
            return render_player_share_actionable(a);
        // THE TWO LAMPS NEVER GREY: Repeat One always toggles, and the
        // Archive lamp is the way into and out of the archive (architect
        // 2026-12-08).
        case AppState::PlayerButtonAct::RepeatOne:
        case AppState::PlayerButtonAct::Archive:
            return true;
        case AppState::PlayerButtonAct::None:
            return false;
    }
    return true;
}

// -- The transport --------------------------------------------------------------

int64_t GuiRenderPlayer::position() const {
    return render_player_position(app, playback);
}

bool GuiRenderPlayer::play_wav(const std::filesystem::path& path,
                               const std::vector<Row>& folder_wavs,
                               int index, bool tapped) {
    AppState::RenderPlayer& rp = app.render_player;

    // A RENDER PLAYS AT ITS OWN RATE (2026-12-09: the archive holds every
    // project's final render, a 48 kHz piece's beside a 44.1 kHz one's, and
    // lists each under whichever project is open): the item is bound at the rate its file carries
    // (GuiBoundAudio's `source_rate`), and the engine's render body reads
    // any bound buffer at `source_rate / output_rate` per output frame
    // (playback_common.h's head, the score's soundtrack's road), so the
    // device stream, opened once at the rate it was granted, is never
    // reopened for an item and nothing else converts. The player counts the
    // item's frames at that rate wherever it speaks of time (`rate`,
    // AppState::RenderPlayer's item fields). THE CHANNEL COUNT IS THE ONE
    // SHAPE REFUSED: the engine runs two channels on every binding
    // (GuiBoundAudio's stereo record), so a wav of any other count is refused
    // in the device's terms.
    //
    // THE DECODE VOCABULARY: probe, the channel check against the DEVICE'S
    // two, the allocation owner on the probed shape, then the read — and THE
    // SAME CHECK AGAIN ON THE DECODED BUFFER'S OWN SHAPE, which is the one
    // that binds. Every refusal is its own words and the item does not
    // change. The probe, allocation and read arms are the frozen owners' own
    // adversarial and IO refusals, unduplicated (the reader refuses a
    // non-positive rate); the channel check is a breach check at the
    // engine's caller contract, reachable only by a foreign wav placed by
    // hand (every render the app writes is stereo, its source being), and
    // the same predicate asked at two points is no duplicate.
    //
    // THE PROBE'S ANSWER IS STALE BY CONSTRUCTION: wav_read_full REOPENS the
    // path, so the file object it decoded need not be the one probed here — a
    // wav republished between the two opens (every writer in this tree
    // publishes by rename: the render's own staging, the two drops, file_drop.h) is a different file at the same name. The probe is kept as the
    // CHEAP EARLY REFUSAL — it is what lets the allocation policy
    // (checked_audio_sample_count) answer on a header before any payload is
    // read — and the post-decode check below is what the bind rests on,
    // because a mono buffer under the engine's stride would be read past its
    // end (the engine reads two channels, playback engine's mixer), and the
    // rate bound is the decoded buffer's own.
    //
    // IT IS A SHAPE CHECK, NOT AN IDENTITY ONE, unlike the render cache's
    // post-decode re-stat (RenderCache::read_file): that road holds a
    // fingerprint's own stat capture and must prove the bytes are THAT
    // artifact's; this one holds no identity — any wav at the path is a
    // legitimate item — and needs only that what it binds fits the device.
    constexpr int kDeviceChannels = 2;
    auto info = wav_probe(path.string());
    if (!info) {
        refuse_decode(path, info.error());
        return false;
    }
    if (info->channels != kDeviceChannels) {
        refuse_decode(path,
                      "This wav does not have the device's channel count");
        return false;
    }
    if (auto n = checked_audio_sample_count(info->frames, info->channels);
        !n) {
        refuse_decode(path, n.error());
        return false;
    }
    WavInfo read_info;
    auto samples = wav_read_full(path.string(), &read_info);
    if (!samples) {
        refuse_decode(path, samples.error());
        return false;
    }
    // THE DECODED BUFFER'S OWN SHAPE, in the probe's words: read_info is the
    // layout the returned samples were decoded under (wav_read_range fills it
    // from the very open it read), so this is the buffer describing itself.
    // Its LENGTH needs no arm of its own — that read allocates
    // frames * channels through the same allocation owner and returns exactly
    // it, so the buffer is a whole number of frames at this channel count by
    // construction, which is what the frame count below divides by.
    if (read_info.channels != kDeviceChannels) {
        refuse_decode(path,
                      "This wav does not have the device's channel count");
        return false;
    }
    const int64_t frames =
        read_info.channels > 0
            ? static_cast<int64_t>(samples->size() /
                                   static_cast<size_t>(read_info.channels))
            : 0;
    if (frames <= 0) {
        refuse_decode(path, "This wav holds no samples");
        return false;
    }

    // THE FENCE, then the bind. The stop body takes GuiPlayback::stop() —
    // the quiescence proof rebind_buffer requires — and clears the transport
    // bit through the player's fork inside it; the old buffer is released
    // only after that, and the new one is bound before anything reads it.
    playback_lifecycle.stop_playback_if_playing();
    rp.buffer = std::move(*samples);
    rp.frames = frames;
    rp.rate   = read_info.sample_rate;
    playback.rebind_buffer(GuiBoundAudio::float32(
        rp.buffer.data(), rp.frames, rp.rate, 0));
    // THE SEAT BELOW IS GATED ON THIS, read before the item is overwritten
    // (the fence above touches no field of the item): the band follows the
    // transport at an item CHANGE, and a play on the item already resting
    // here is not one.
    const bool item_changed = rp.item != path;

    rp.item           = path;
    rp.item_folder    = folder_wavs;
    rp.item_index     = index;
    rp.resume_frame   = 0;
    // THE SECOND LAUNCH BODY (the contract at the head of render_player.h):
    // the item's domain is [0, frames), the scanner never runs, and the
    // project's playhead does not move.
    playback.play(0, rp.frames);
    rp.transport = Transport::Live;
    // A REFUSED DEVICE LEAVES THE NEW ITEM BOUND AND PAUSED AT ITS START,
    // under the card (rest_if_launch_refused); the band and the head unit
    // below follow the item as at any change.
    (void)rest_if_launch_refused(0);
    // THE BAND FOLLOWS THE ITEM AT A CHANGE (2026-08-28, the contract at the
    // head of render_player.h): this is the ONE place the item changes, so
    // seating the highlight here covers every change the transport makes on its
    // own — the auto-advance and resume()'s end rule — with no membership
    // list to keep. THE GATE IS
    // WHAT KEEPS THE
    // OTHER HALF OF THE RULE: a user's own highlight moves are untouched, and
    // the road that would otherwise fight the band back onto the item is the
    // REPEAT ONE REPLAY, which re-enters this body on the item already
    // resting here at every natural end — the band a user has walked
    // elsewhere under a lit lamp must stay where he put it. IT MOVES ONLY
    // WHERE THE ITEM IS LISTED: a user who has walked into another folder
    // keeps his place, and a user's own play finds the band already on the
    // row. The listing is walked rather than asked for a row index because
    // item_index names the ITEM FOLDER's wav list, which is not this listing
    // when the two differ.
    // THE ROW'S TAP SEATS NOTHING HERE (`tapped`, passed down from the
    // RowTap door through open_row): the tap has already seated the
    // highlight on the tapped row, and the chrome's list scrolls nothing
    // for a tap (architect 2026-11-21; folder_overlay.h's head). EVERY OTHER
    // PLAY SEATS THE PLAYING ITEM'S ROW: Play on the foot row, resume()'s
    // end rule, the auto-advance and the car's console, the chrome bringing
    // the row into view.
    if (item_changed && !tapped) {
        for (size_t i = 0; i < app.folder_overlay.rows.size(); ++i) {
            const Row& r = app.folder_overlay.rows[i];
            if (r.kind == Row::Kind::Wav && r.path == rp.item) {
                folder_overlay::set_highlight(app, static_cast<int>(i));
                break;
            }
        }
    }
    // The head unit: a new item, playing — or resting at its start after a
    // refused launch (the inventory at the declaration).
    publish_media_state();
    return true;
}

void GuiRenderPlayer::play_button_act() {
    // THE HIGHLIGHT LEADS (architect 2026-08-31 — PLAY IS HIGHLIGHT-
    // DRIVEN IN THE PLAYER). A folder or
    // a wav that is NOT the transport's item under the band is somewhere to
    // GO, and Play goes there whatever is playing — with NO ROW LIT inside a
    // folder, the listing's first render where no bound item is listed
    // (render_player_band_row, architect 2026-11-27), its row then lit by
    // play_wav's seat as the playing render's; the transport's own item (the
    // band's row with none lit where it is listed) and a band naming no row (an empty
    // one, the root with none lit) fall through to transport_toggle_act below, which
    // the IMPOSED INTERRUPTS reach WITHOUT this fork (the reasons are at that
    // body). THE CAR'S TOGGLE REACHES THIS WHOLE BODY past its LIVE arm
    // (architect 2026-09-07, from the car: the Accord's play does exactly
    // what the tablet's Play button does, band and all).
    //
    // THE BAND NEVER LAGS THE TRANSPORT: it FOLLOWS THE ITEM (2026-08-28) at
    // every item change the transport makes on its own, so a highlight that
    // is somewhere else is somewhere the user WALKED it, deliberately, and
    // going there is what he asked for — never a row the live button would
    // play instead of pausing what sounds.
    //
    // ONE ACTIVATION ROAD: open_row is the row tap's own body, so the three
    // row acts have one owner and this fork adds no second walk of the
    // listing. THE RESIDUAL DIFFERENCE BETWEEN THE ROW TAP AND PLAY is one
    // case and it is deliberate: on the TRANSPORT'S OWN ITEM with a session
    // standing, the tap restarts it from 0 and Play toggles it — everywhere
    // else the two agree exactly.
    if (const int row = render_player_highlight_act_row(app); row >= 0) {
        open_row(row, /*tapped=*/false);
        return;
    }
    // THE TRANSPORT'S OWN ITEM WITH NO ROW LIT (a render's delete leaves a
    // surviving item bound and paused with none lit, architect 2026-11-27;
    // render_player_band_row names its row then): the toggle below resumes
    // it, and ITS ROW IS LIT FIRST, the playing render's row — a seat that
    // reflects something (folder_overlay.h's head), play_wav's keep-visible
    // seat's shape.
    seat_band_on_listed_item();
    transport_toggle_act();
}

// THE ITEM'S ROW LIT WHERE NO ROW IS (the contract at the declaration).
void GuiRenderPlayer::seat_band_on_listed_item() {
    const AppState::RenderPlayer& rp = app.render_player;
    if (app.folder_overlay.highlight_row >= 0) return;
    if (rp.transport == Transport::Idle || rp.item.empty()) return;
    const int row = render_player_band_row(app);
    if (row < 0) return;
    const Row& r = app.folder_overlay.rows[static_cast<size_t>(row)];
    if (r.kind != Row::Kind::Wav || r.path != rp.item) return;
    (void)folder_overlay::set_highlight(app, row);
}

void GuiRenderPlayer::transport_toggle_act() {
    const AppState::RenderPlayer& rp = app.render_player;
    // THE TRANSPORT'S OWN BUSINESS — play_button_act's tail, A BODY OF ITS
    // OWN (2026-08-31) because the IMPOSED INTERRUPTS need exactly this and
    // NOT the highlight fork above it: a focus loss that reached the
    // transport through the whole act would START a walked-to row (or open a
    // folder) instead of pausing what sounded. So the split is by NAME: the car's own toggle takes the WHOLE act off its
    // LIVE arm (a play past the band could start nothing at all with nothing
    // bound), while the two focus losses and Stop's leading pause call THIS
    // (on_media_command's table carries the reasoning at each arm).
    //
    // THE STATE IS THE STORED FIELD (AppState::RenderPlayer::transport), so a
    // transport parked at frame 0 — the no-device pause on a wav that never
    // sounded — answers PAUSED here and resumes ITS item.
    switch (rp.transport) {
        case Transport::Live:
        case Transport::Paused:
            toggle_pause();
            return;
        case Transport::Idle:
            // IDLE IS NO ITEM BOUND (the invariant at the field), so there is
            // nothing to toggle: a consumed no-op, SILENT because a player
            // resting with nothing bound shows that state on its own foot
            // row, the time label at zero and the slider at its left end (architect
            // 2026-08-31, the one-dimensional rule).
            return;
    }
}

void GuiRenderPlayer::toggle_repeat_one() {
    AppState::RenderPlayer& rp = app.render_player;
    rp.repeat_one = !rp.repeat_one;
}

void GuiRenderPlayer::toggle_pause() {
    if (app.render_player.transport == Transport::Live) pause();
    else resume();
}

void GuiRenderPlayer::pause() {
    AppState::RenderPlayer& rp = app.render_player;
    if (rp.item.empty() || rp.frames <= 0) return;
    if (rp.transport != Transport::Live) return;
    // PAUSE: the resume point is the engine's own position, read BEFORE
    // the stop body (whose fence is the one stop); the body's player fork
    // moves the transport to PAUSED — at whatever frame the cursor holds,
    // the item's start included — and pushes the head unit's state.
    // THE RESUME POINT IS THE PREDICTOR'S POSITION, the one the picture
    // was drawn from — there is no second reading of the line to choose
    // between (architect 2026-09-03). The predictor is uncompensated, so
    // that position is AHEAD of the ear and a resume skips the run
    // between the two. HOW FAR AHEAD DEPENDS ON THE ANCHOR: the player
    // never resyncs — `resync_predictor` fires on the waveform camera's
    // own events and the player displays no waveform — so its anchor is
    // always the LAUNCH's, the publish instant, and the position leads
    // the ear by the launch's pickup phase (0 to one callback period,
    // re-rolled per launch) PLUS the device's output latency; the
    // phase-sized part of what a resume skips had not reached the port at
    // all when the press landed. After a resync the anchor is a real port
    // instant (the cycle stamp) and that phase term is gone, leaving the
    // latency alone. That is the same lead every other surface carries
    // and it is the ruling (playback.h's design note, the launch
    // arithmetic at playback_publish_play). The time label and the scrub's
    // knob are published from the same call (the SCRUB section), so they do
    // not step at the pause.
    // THE PROJECT'S OWN STOP PARKS NOTHING, verified:
    // stop_playback_if_playing leaves app.playhead_cursor_sample where
    // the user put it, so the player's two pauses are the whole
    // resting-write set — this arm and the tick's dead-device arm, which
    // reads the predictor's position exactly as this one does and writes
    // it before the stop body too — beside a refused launch's rest, which
    // writes the launch's own `from` before the same body
    // (rest_if_launch_refused; up() unloads the item and writes no
    // resume point at all).
    rp.resume_frame =
        std::clamp<int64_t>(playback.cursor(), 0, rp.frames);
    playback_lifecycle.stop_playback_if_playing();
}

void GuiRenderPlayer::resume() {
    AppState::RenderPlayer& rp = app.render_player;
    if (rp.item.empty() || rp.frames <= 0) return;
    if (rp.transport == Transport::Live) return;
    if (rp.frames < 2) return;
    // RESUME: from the resume point. THE PLAY KEY AT THE END (architect
    // 2026-10-26, "next track if there is one, otherwise play from the
    // start"): a point in the item's last frame or at its end (the natural
    // end's rest, a paused seek to the end) CONTINUES where there is
    // something to continue to — with the REPEAT ONE lamp lit this item from
    // its start (the lamp's own answer at the end), else the next wav of the
    // item's folder through the shared forward step (whose refused decode
    // has raised its own card and is the press's answer: a rare non-silent
    // fault, no recovery) — and otherwise plays this item from its start in
    // the same press. A press always sounds; the automatic rewind is what
    // the ruling refused. THE RULE IS THE KEY'S ALONE: the scrub's drop
    // resumes through resume_at, which never runs it.
    int64_t from = rp.resume_frame;
    if (from >= rp.frames - 1) {
        if (!rp.repeat_one && render_player_next_track_actionable(app)) {
            advance_to_next_in_item_folder();
            return;
        }
        from = 0;
    }
    play_live_from(from);
}

void GuiRenderPlayer::resume_at(int64_t frame) {
    AppState::RenderPlayer& rp = app.render_player;
    if (rp.item.empty() || rp.frames <= 0) return;
    if (rp.transport == Transport::Live) return;
    if (rp.frames < 2) return;
    // THE SCRUB'S DROP (architect 2026-10-27, the drop decides through the
    // LIVE SEEK's end rule and never the PLAY key's): the item stays the one
    // grabbed, and a target in its last frame or at its end stops one short
    // of the last frame as seek_to's live arm does, so the natural end takes
    // over at once — the next track or the rest dead at the end, the one
    // rule's answer (on_natural_end).
    play_live_from(std::clamp<int64_t>(frame, 0, rp.frames - 2));
}

void GuiRenderPlayer::play_live_from(int64_t from) {
    AppState::RenderPlayer& rp = app.render_player;
    playback.play(from, rp.frames);
    rp.transport = Transport::Live;
    if (rest_if_launch_refused(from)) return;
    // The head unit: playing again (the inventory at the declaration).
    publish_media_state();
}

// A LAUNCH OVER A REFUSED DEVICE RESTS WHERE IT WAS TO PLAY FROM (architect
// 2026-11-26). The Play face greys only for a device that never came up
// (device_absent), so a press can still meet a refused reopen — or a refused
// start, or a drop seen at the publish's own re-check
// (GuiPlayback::launch_window) — and play() then returns with NOTHING
// SOUNDING. Left LIVE there, the transport met the tick's no-device arm,
// which parks the resume point at the ENGINE'S HELD CURSOR: a paused move
// was lost — the car's seek, the skips, SeekTo (seek_to's PAUSED arm moves
// resume_frame, never the engine) and the scrub's drop (resume_at hands its
// target to play_live_from alone). So right after each launch's play() —
// play_live_from's (resume(), resume_at()) and play_wav's — this asks
// device_unavailable and, refused, takes THE PAUSE'S OWN SEATING at `from`:
// the resume point written first, then the one stop body, whose player fork
// parks the transport at PAUSED (its one writer of that state) and pushes
// the head unit's paused state; then the card said ONCE
// (play() itself cards nothing). The transport is never left LIVE, so the
// tick's no-device arm never runs for this launch and never cards it again;
// the next Play resumes from `from`. On a NEW item (play_wav) `from` is its
// start and the item stays bound, the band following it as at any change.
// THE READ IS THIS LAUNCH'S OWN VERDICT: every refusal inside play() leaves
// the stream null (or, the device never having come up, device_ready false),
// and both are written on this thread alone (a refused open sets nothing, a
// refused start and the publish's dead re-check close the stream), so a
// refused launch answers true and a good one false. The one other writer is
// the error callback's latch, on the device's thread: a drop landing between
// play()'s return and this read answers true for a launch that did start —
// a real drop, after which nothing sounds (the callback lowers the playing
// bit itself), so the rest is the tick's pause with the point at `from`,
// where the engine's held cursor all but stands.
// PRECONDITION: the transport is LIVE (each caller has just written it), so
// the fork takes it down. THE LIVE RESEEK (seek_to's LIVE arm) does not ask
// it: it would need the device to drop and be refused inside one frame,
// before the tick pauses.
bool GuiRenderPlayer::rest_if_launch_refused(int64_t from) {
    if (!playback.device_unavailable()) return false;
    app.render_player.resume_frame = from;
    playback_lifecycle.stop_playback_if_playing();
    status(kRenderPlayerNoDeviceCard);
    return true;
}

void GuiRenderPlayer::seek_by(int64_t delta_frames) {
    // EVERY REFUSAL IS seek_to's, THE ONE OWNER (2026-08-30, with the cards):
    // this body only composes the target for its two callers, the car's seek
    // (car_seek) and the foot row's skips (skip), and asks no guard of its
    // own. position() answers 0 with
    // nothing bound, so the sum is well-formed on the road to the refusal.
    seek_to(position() + delta_frames);
}

void GuiRenderPlayer::seek_to(int64_t frame) {
    AppState::RenderPlayer& rp = app.render_player;
    // NO ITEM IS A SILENT CONSUME (architect 2026-08-31): a player with
    // nothing bound rests with its time label at zero and its slider at the
    // left end, so the foot row already says what a sentence would. IT IS THE IDLE
    // TRANSPORT'S WHOLE ANSWER, IDLE being no item bound (the invariant at
    // AppState::RenderPlayer::transport) — the dead slider (Audacious's own
    // stopped slider) is this guard. THE ONE OWNER: every
    // road that can move the point (the car's seek, the car's absolute
    // SeekTo, its Stop, the skips, the scrub's drop) shares it, moving no
    // `resume_frame`; the scrub's Begin refuses at its own gate
    // (player_scrub_takes_press), silent one road over on the same term.
    // THE LANDING IS render_player_seek_landing's (app_state.h), THE ONE
    // CLAMP the skips' face reads too: the item's [0, frames], and LIVE one
    // short of the last frame (below).
    const std::optional<int64_t> landing =
        render_player_seek_landing(app, frame);
    if (!landing) return;
    if (rp.transport == Transport::Live) {
        // A LIVE RESEEK IS play() OVER THE LIVE SESSION (the main view's
        // placement stops instead, architect 2026-10-06,
        // stop_playback_if_playing; the score viewer's seek_to and
        // range_changed reseek its soundtrack the same way): play() on a
        // running session moves its resume point without tearing the session
        // down, so the seek costs no stop-and-restart glitch; the window stays
        // the item and only the resume point moves. A target inside the last
        // frame would be a one-frame impulse and a play() over an empty range
        // returns without lowering the session word's playing bit, so the end
        // of the item is reached by letting it play out — the seek stops one
        // frame short of the exclusive end, which is where the natural end
        // takes over (resume_at, the scrub's drop, clamps the same way).
        playback.play(*landing, rp.frames);
        // The head unit's clock, re-anchored on the seek (the inventory at
        // the declaration).
        publish_media_state();
        return;
    }
    // PAUSED (the only state left, an IDLE transport having no item and so
    // having returned above): a seek moves
    // the point, not the state — the transport stays paused at its new
    // point, where the next Play resumes it.
    if (rp.resume_frame != *landing) {
        rp.resume_frame = *landing;
        publish_media_state();
    }
}

// THE FOOT ROW'S SKIPS (the contract at the declaration; architect
// 2026-12-05, the score viewer's): the form's own wall first — the face's
// term (by the clamp's monotony the two forms move or stand together, so the
// face's OR and this agree) — then the player's own seek by the step at the
// item's rate, seek_by and seek_to owning the clamp and every refusal.
void GuiRenderPlayer::skip(bool forward, bool long_form) {
    const int64_t rate = app.render_player.rate;
    if (!render_player_skip_actionable(app, playback, rate, forward, long_form))
        return;
    const int64_t step =
        static_cast<int64_t>(long_form ? kMediaSkipLongSeconds
                                       : kMediaSkipSeconds) * rate;
    seek_by(forward ? step : -step);
}

// -- THE CAR'S OWN ACTS (architect 2026-09-12, from the car) -----------------
//
// THE CAR IS A SEPARATE INTERFACE: these bodies are the head unit's three
// buttons and the seek two of them share, reached from on_media_command
// alone, never from a key and never from the foot row. Their contracts are
// at the declarations.

// THE CONSOLE'S ONE PLAY/PAUSE BUTTON. The session publishes PLAYING whenever
// the player stands (publish_media_state's dummy display), so the console
// sends whichever verb its own picture believes — Pause or the undivided
// PlayPause, the two kinds that reach this body — and either of them means the
// same thing here: the other one. (A bare Play is NOT a press of that button
// but a head unit's autoplay at the connect, and it reaches the stream's
// reopen instead; the arm is at on_media_command.) A LIVE transport pauses and
// keeps its resume point — the silence track takes over the display at the
// pause's own push — and anything else takes the tablet's Play button WHOLE,
// the highlight arm included, so a highlighted folder opens, a highlighted
// other wav plays, and the item's own row resumes.
//
// NO STATE GATE AND NO RE-PUBLISH: with the published state a constant
// PLAYING there is nothing to drift from and no direction to contradict — the
// console's button is a toggle and this is the toggle it presses.
void GuiRenderPlayer::car_toggle() {
    if (app.render_player.transport == Transport::Live) {
        toggle_pause();
        return;
    }
    play_button_act();
}

// THE WHEEL'S REWIND. WHILE LIVE IT IS THE CAR'S SEEK BACK (architect
// 2026-11-25: "render player in car should also do ... skip back/forth when
// audio is playing", the step the project transport's,
// GuiCarTransport::kCarSeekSeconds): car_seek below.
// THE CAR'S ORIGIN (the contract at the declaration): the lit row; with no
// row lit the row the car's title names (render_player_band_row), else the
// listing's first row; -1 for an empty listing.
int GuiRenderPlayer::car_origin_row() const {
    const AppState::FolderOverlay& ov = app.folder_overlay;
    const int n = static_cast<int>(ov.rows.size());
    if (n <= 0) return -1;
    if (ov.highlight_row >= 0 && ov.highlight_row < n) return ov.highlight_row;
    if (const int row = render_player_band_row(app); row >= 0) return row;
    return 0;
}

// THE CAR'S STEP'S LANDING (the contract at the declaration): the walk's own
// seat and tail, move_highlight's, on a row named by the car's origin.
void GuiRenderPlayer::car_step_to(int row) {
    if (folder_overlay::set_highlight(app, row)) {
        abandon_paused_resume_if_band_left_item();
        if (app.render_player.transport != Transport::Live)
            publish_media_state();
    }
}

// THE WHEEL'S REWIND. WHILE LIVE IT IS THE CAR'S SEEK BACK (architect
// 2026-11-25: "render player in car should also do ... skip back/forth when
// audio is playing", the step the project transport's,
// GuiCarTransport::kCarSeekSeconds): car_seek below.
// AT REST THE BAND IS THE PLAYLIST: from the car's origin (car_origin_row —
// with no row lit the row the car's title names, architect 2026-11-27) a row
// above steps to it, and the FIRST row leaves the folder instead — the one
// direction of travel that does, because a listener knows which file starts
// a folder and never how many it holds, so this exit is always deliberate.
// At the ROOT's first row, or an empty listing, up() is its own silent wall.
// Changing track from the car is pause, step, play.
void GuiRenderPlayer::car_previous() {
    if (app.render_player.transport == Transport::Live) {
        car_seek(/*forward=*/false);
        return;
    }
    const int origin = car_origin_row();
    if (origin > 0) car_step_to(origin - 1);
    else            up();
}

// THE WHEEL'S FAST-FORWARD — Rewind's mirror image with ONE difference, and it
// is the ruling's own: this act NEVER LEAVES A FOLDER. While live, the car's
// seek forward; at rest, one row down from the car's origin (car_origin_row —
// with no row lit the row the car's title names, so from a fresh folder it
// lands on the SECOND render, architect 2026-11-27) and no further, the
// listing's last row a silent wall (the clamp: from a lit last row nothing
// moves, and from none on a one-row listing the step lights that row), never
// an exit and never a wrap.
void GuiRenderPlayer::car_next() {
    if (app.render_player.transport == Transport::Live) {
        car_seek(/*forward=*/true);
        return;
    }
    const int origin = car_origin_row();
    if (origin < 0) return;
    const int last = static_cast<int>(app.folder_overlay.rows.size()) - 1;
    car_step_to(std::min(origin + 1, last));
}

// THE CAR'S ONE SEEK (architect 2026-11-25; the contract at the declaration):
// GuiCarTransport::kCarSeekSeconds at the item's own rate, so the step is
// seconds of the item as it sounds, as the project transport's car seek is of
// its bound buffer (car_skip). No item (rate 0) seeks nothing, car_skip's
// own guard. The walls, the clamp and every refusal are seek_by's and
// seek_to's.
void GuiRenderPlayer::car_seek(bool forward) {
    const int64_t rate = app.render_player.rate;
    if (rate <= 0) return;
    const int64_t step = GuiCarTransport::kCarSeekSeconds * rate;
    seek_by(forward ? step : -step);
}

// THE FOLDER'S FORWARD STEP, ONE BODY FOR ITS TWO CALLERS (2026-09-04):
// the natural end's auto-advance and resume() — THE PLAY KEY AT THE END, its
// end rule continuing to the next wav (architect 2026-10-26). Never across
// folders and never a wrap — the wall is the step's own owner
// (render_player_next_track_actionable), which resume()'s end rule asks
// ahead of the step, so the two callers ask one question. Returns whether the
// next wav was bound — play_wav's verdict, true also where the device refused
// the launch and the new item rests PAUSED at its start under that card
// (rest_if_launch_refused); a refused decode has raised its own card and left
// the item where it was, which is what lets the natural end's Repeat One arm
// and its rest read this as "nothing happened".
bool GuiRenderPlayer::advance_to_next_in_item_folder() {
    if (!render_player_next_track_actionable(app)) return false;
    const AppState::RenderPlayer& rp = app.render_player;
    const std::vector<Row> folder = rp.item_folder;
    const int i = rp.item_index + 1;
    return play_wav(folder[static_cast<size_t>(i)].path, folder, i,
                    /*tapped=*/false);
}

void GuiRenderPlayer::on_natural_end() {
    AppState::RenderPlayer& rp = app.render_player;
    // THE REST IS AT THE ITEM'S END, written BEFORE the stop body so the
    // "paused" the body's fork publishes reads the end rather than a resume
    // point left over from an earlier pause (the resume point is dead state
    // while the transport is live, so nothing else reads this write).
    rp.resume_frame = rp.frames;
    // THE FENCE FIRST, through the one stop body: the session word's playing
    // bit is already down (the audio thread's terminal exchange lowered it)
    // but stop() is the quiescence proof the
    // next rebind requires, and the body's player fork takes the transport
    // down behind it to PAUSED — the tick's own natural-end shape. AT THE END
    // IT CONTINUES IF THERE IS A NEXT TRACK AND STOPS DEAD WHERE IT IS
    // OTHERWISE (architect 2026-10-26, "advance to the next one if
    // possible"; the score viewer's one rule): the two arms below play again
    // and take LIVE with them — or, the device refusing that launch, rest the
    // item they bound PAUSED AT ITS START under the card
    // (rest_if_launch_refused) — and where neither binds one the transport
    // stays PAUSED AT THE ITEM'S END — the time label reading its length,
    // the knob at the right, the scrub live, the Play button reading PLAY, whose press
    // at that rest is resume()'s end rule.
    playback_lifecycle.stop_playback_if_playing();
    // REPEAT ONE, ONE OF NOTHING LOOPS' TWO SANCTIONED EXCEPTIONS (architect
    // 2026-08-28; the other is the car's loop of the trim on the project
    // transport, 2026-09-17, which reaches no player audio): the lamp
    // replays THIS item from its start through the
    // player's own play road — the same road a user's Play takes, so the item
    // stays the transport's, the head unit is published at the edge as any
    // play publishes, and there is no second launch here. It outranks the
    // advance: repeat ONE means this wav and not the folder.
    // THE ARM RETURNS WHETHER THE REPLAY SOUNDED OR REFUSED, and that is what
    // "outranks" means: a replay that cannot decode (the item deleted or
    // republished in another shape while it played) has already put its own
    // words on a notification card and left the item untouched, and the rest
    // written above leaves the transport on that item at its end. Falling
    // through to the arms below would answer a refused REPEAT with the folder's
    // next wav. A lit lamp means this wav and nothing else, failure included.
    if (rp.repeat_one && !rp.item.empty() && rp.item_index >= 0 &&
        rp.item_index < static_cast<int>(rp.item_folder.size())) {
        const std::vector<Row> folder = rp.item_folder;
        const int i = rp.item_index;
        // A refused replay's arm is terminal: nothing follows this return,
        // and the transport is left paused at the end of an item that will
        // not decode.
        (void)play_wav(folder[static_cast<size_t>(i)].path, folder, i,
                       /*tapped=*/false);
        return;
    }
    // AUTO-ADVANCE WITHIN THE ITEM'S FOLDER ONLY (2026-08-28), never across
    // folders and never a wrap: the next wav of the list the item was played
    // from, or the rest at the item's end. THE WALK IS ONE BODY
    // (2026-09-04), shared with resume()'s end rule, so the two cannot walk
    // different folders.
    if (advance_to_next_in_item_folder()) return;
    // THE FOLDER IS AT ITS END (or the next wav refused to decode, its own
    // words on a card and the item unchanged) and the transport STOPS DEAD:
    // PAUSED at the item's end, so the next Play replays THIS item from its
    // start (resume()'s end rule, the folder's end having nothing next).
    // NOTHING DISTINGUISHES THIS REST from any other rest at an item's end
    // (architect 2026-08-31: "we simplify — play on last file means play
    // last file"): the next Play never starts the folder's first file.
    //
    // The player has finished and the head unit is looking at a session that
    // says so.
}

void GuiRenderPlayer::tick() {
    AppState::RenderPlayer& rp = app.render_player;
    if (rp.transport != Transport::Live) return;
    // THE PLAYING BIT IS SAMPLED FIRST, THE DEVICE READ AFTER IT (architect
    // 2026-11-26, the review's round): the error callback publishes the
    // `stream_dead` latch (release), fences, then lowers the bit with a
    // release RMW (playback_aaudio.cpp's error callback), and is_playing()
    // is an acquire load — so a bit read down because of a drop
    // synchronizes with that RMW and the device read below sees the latch:
    // a drop never reads as a natural end, which would overwrite the resume
    // point with the item's end and launch the next wav.
    const bool playing = playback.is_playing();
    if (playback.device_unavailable()) {
        // NO DEVICE PAUSES, IT DOES NOT ADVANCE (the rule at on_natural_end's
        // declaration): an engine that cannot sound leaves the session word's
        // playing bit down exactly as a finished window does, so this arm
        // stands ABOVE the natural-end test, or a device that went away
        // mid-play (the AAudio latch) would read as a natural end and walk on
        // to the next wav. A LAUNCH THE DEVICE REFUSED NEVER REACHES THIS ARM
        // — a refused reopen, or the device that never came up (an init that
        // failed): the launch rests itself paused where it was to play from,
        // under the same card (rest_if_launch_refused, architect 2026-11-26).
        // It is the pause arm of toggle_pause with one line added — the
        // resume point is the engine's held cursor (a suspended device holds
        // it rather than extrapolating), read before the stop body, whose
        // fence returns at once on a dead or absent device and whose player
        // fork moves the transport to PAUSED and pushes the head unit's own
        // state — PAUSED AT THE HELD CURSOR EVEN WHERE THAT IS FRAME 0, which
        // is the whole reason the state is stored: the next Play resumes this
        // item at that cursor rather than restarting it. ONE LINE FOR EVERY
        // SHAPE (this arm's and the refused launch's): what the user needs to
        // know is that nothing will sound, not which way it will not. Nothing
        // here retries, and this fork is a READ (device_unavailable, never
        // the reopen): on Android the next play PRESS reopens the device —
        // the main window's launch gates through
        // GuiPlayback::ensure_device_available_for_play, this player's own
        // road through play()'s head check (the one reopen body, both).
        // The resume point is the predictor's position, as the pause above
        // reads it — a suspended device holds the integer cursor and
        // extrapolates nothing, so here that is simply where the last fill
        // left the read cursor.
        rp.resume_frame =
            std::clamp<int64_t>(playback.cursor(), 0, rp.frames);
        playback_lifecycle.stop_playback_if_playing();
        // Nothing follows this stop: the device is not touched here, and what
        // really closes a stream that went away is the reopen the next play
        // press takes.
        status(kRenderPlayerNoDeviceCard);
        return;
    }
    // THE NATURAL END IS THE FLAG'S DROP, the main window's tick's own shape
    // (2026-09-03): the render body lowers the playing bit when the fill reaches the item's
    // end, and the walk to the next item starts there — ahead of the last
    // sound leaving the speaker by the device's output latency PLUS that
    // fill's own valid prefix (the arithmetic at the session word,
    // playback_common.h), the near end of the lead every other surface
    // carries. Every OTHER road out of LIVE (the pause, the
    // dead-device arm above, the close, the rebind ahead of the next item)
    // takes the stop body at once.
    if (!playing) {
        on_natural_end();
        return;
    }
    // A STILL-LIVE ITEM DAMAGES NOTHING: its position is the SCRUB
    // section's (ui_snapshot.cpp's write_scrub), republished at the tick's
    // cadence while it moves.
}

// -- Enter and leave -------------------------------------------------------------

// THE BATCH LISTS' SEAT (the contract at the declaration): the open's and the
// Archive lamp's return's one answer.
GuiRenderPlayer::BatchSeat GuiRenderPlayer::batch_lists_seat() {
    // THE OPEN ENTERS THE NEWEST BATCH FOLDER (architect 2026-09-15): a
    // sweep just finished, or the architect is back at a project he rendered
    // earlier, and the folder he wants is the one he last wrote into, not
    // tmp/'s own listing of every sweep this project has ever run.
    // "NEWEST" IS THE PRODUCT'S OWN DEFINITION of it — the highest leading
    // index, max_renders_batch_index's scan (renders_dir.h, whose comment
    // lists the allocators that read the same scan to name their NEXT folder)
    // — NEVER A FILESYSTEM TIMESTAMP, which a sync or a copy can disturb.
    // THE FALLBACK ASKS THAT FOLDER ALONE: a highest-index folder with no
    // PLAYABLE wav in it (every cell bracket-rejected, or the folder made
    // and nothing written into it yet) falls back to the root listing
    // whole, exactly as an empty tmp/ does — never the next-highest
    // playable folder, because the newest folder answering empty is the
    // honest answer to "what did I just render".
    BatchSeat seat;
    const std::filesystem::path queue_root =
        project_batch_root(app.source_audio_path);
    const RendersBatchScan scan = max_renders_batch_index(queue_root);
    if (!scan.max_index_folder_name.empty()) {
        const std::filesystem::path candidate =
            queue_root / scan.max_index_folder_name;
        for (const AppState::RenderEntry& e :
             renders_dir.enumerate_render_entries()) {
            if (e.batch_folder == candidate) {
                seat.folder = Folder::Batch;
                seat.dir    = candidate;
                break;
            }
        }
    }
    return seat;
}

// THE ARCHIVE LAMP'S PRESS (the contract at the declaration).
void GuiRenderPlayer::toggle_archive() {
    AppState::RenderPlayer& rp = app.render_player;
    if (!rp.active) return;
    // THE LIST BEING LEFT, read before the unload (which clears the item and
    // not the listing's place).
    const bool to_archive = rp.folder != Folder::Archive;
    // LEAVING THE LIST UNLOADS THE ITEM, UP'S OWN RULE (the planner's
    // derivation from up()'s note, architect 2026-09-04: "make it like when
    // you first open the player: nothing is loaded"): the shared body's
    // ordering, the Up tail keeping the mode standing. The head unit's push
    // rides the entry below, as up()'s does.
    unload_item(UnloadTail::Up);
    // A FRESH SESSION (the declaration says why): a command built against the
    // list being left meets silence at its door, ahead of the entry's
    // listing, which mints its own for the RowTap door.
    rp.session = text_editor::next_session_id();
    // THE OTHER LIST, ENTERED FRESH: no row lit, at its top (rebuild_rows'
    // seat names no folder) — the archive, or the batch lists' own seat,
    // never a remembered place.
    if (to_archive) {
        enter(Folder::Archive, {}, {});
    } else {
        const BatchSeat seat = batch_lists_seat();
        enter(seat.folder, seat.dir, {});
    }
}

// SHARE (the contract at the declaration).
void GuiRenderPlayer::share() {
    if (!app.render_player.active) return;
    if (!render_player_share_actionable(app)) return;
    const std::filesystem::path wav =
        app.folder_overlay.rows[static_cast<size_t>(
                                    app.folder_overlay.highlight_row)]
            .path;
    if (gui.share_file(wav)) return;
    // THE ONE FAILURE NOTICE (notifications.h's CRITICAL inventory): the
    // sentence names the act and nothing of its cause, whose words the
    // platform's side put on logcat; the full path on stderr.
    std::fprintf(stderr, "warptempo_gui: could not share '%s'\n",
                 wav.string().c_str());
    notifications.notify(AppState::NotificationClass::Critical,
                         "The render could not be shared");
}

bool GuiRenderPlayer::open(const GuiRenderedSeat& rendered) {
    AppState::RenderPlayer& rp = app.render_player;
    if (rp.active) return false;
    if (app.source_audio_path.empty()) return false;
    // NO COMMANDED RENDER STANDS AT THE OPEN, AND NONE STARTS WHILE THE
    // PLAYER STANDS (architect 2026-12-08: every commanded render under the
    // progress page, AppState::BatchProgress's head). Its roads are the Play
    // Renders key's tap and bare `l`, both refused under the page (the
    // roster's veil, on_key's gate), and a commanded render's success, whose
    // run is finalized ahead of the open
    // (GuiInputHandler::swap_batch_progress_for_player); and while the player
    // stands its router admits its opener's chord alone and its full-screen
    // page stands over the main page's keys. So the player's close and its
    // Up, whose view re-express (unload_item) may kill what the worker runs,
    // meet the target view's preview at most, and its Load in place never
    // races a render publishing into `tmp/`.
    // THE TEST REFRESHES THE KEY'S TWO REMEMBERED ANSWERS (architect
    // 2026-12-07; AppState::RenderPlayer::renders_to_play and
    // batch_render_stands) and reads the first: the key greys where this
    // refuses, so the refusal below is met only where a render was removed
    // from outside the app while it ran, and from this press on the key
    // greys and its hold, the batch bit false with it, is not published.
    // The batch bit written here is the one the standing player's hold
    // reads from its first publish (delete_batch_renders_would_act).
    refresh_remembered_renders();
    if (!rp.renders_to_play) {
        // THE SENTENCE NAMES WHAT IS MISSING IN BOTH LISTS (2026-09-01; the
        // archive among them, architect 2026-12-08): a render of either kind.
        status("Nothing to play: no renders");
        return false;
    }
    // THE OPEN SEATS THE BATCH LISTS, THE LAMP DARK (architect 2026-12-08,
    // his pick "A"): whatever the archive holds, on the Play Renders key's
    // tap and at a batch's or a cell's end, the player opens where it always
    // has — the newest batch folder, else the root (batch_lists_seat) — so a
    // project whose renders are all in the archive opens by the key on the
    // root's empty list, one press of the lamp showing them. THE ONE OPEN ON
    // THE ARCHIVE, THE LAMP LIT, IS THE FINAL RENDER'S END (architect
    // 2026-12-08: "creating an archival render with the long press should
    // open the render player onto the archival"; GuiRenderedSeat): the lamp is
    // the list read (rp.folder), so that open is the archive entered and no
    // second bit. A CELL'S END needs no seat of its own: its folder is the
    // newest, the batch lists' seat, the cell just written into it.
    BatchSeat seat;
    if (rendered.archive && !rendered.wav.empty()) {
        seat.folder = Folder::Archive;
    } else {
        seat = batch_lists_seat();
    }
    // A modal surface is opening: the shared modal stop
    // (stop_playback_for_modal_open — its declaration owns the decision table
    // and names this opener). Past every refusal above, as the rule demands.
    playback_lifecycle.stop_playback_for_modal_open();

    rp.active         = true;
    rp.session        = text_editor::next_session_id();
    rp.folder         = seat.folder;
    rp.batch_dir      = seat.dir;
    rp.item.clear();
    rp.item_folder.clear();
    rp.item_index     = -1;
    rp.buffer.clear();
    rp.frames         = 0;
    rp.rate           = 0;
    rp.transport      = Transport::Idle;
    // REPEAT ONE IS SESSION-ONLY AND LIT AT EVERY OPEN (architect 2026-09-11
    // — the default is repeat the one item). The lamp is reset here and nowhere else, like the
    // mode's every other bit: it forgets at the close, survives the Up act's
    // unload and the Archive lamp's, and the foot row's Repeat One button
    // flips it from lit.
    rp.repeat_one     = true;
    rp.resume_frame   = 0;
    rp.pending_load.reset();
    rp.pending_delete.clear();
    rp.pending_delete_render.reset();
    rp.pending_delete_archived.clear();
    // THE BAND OPENS WITH THE PLAYER AS ITS OWNER — the tag is the panel's
    // standing predicate (folder_overlay_stands), so it is what raises the
    // overlay, and every other field of the panel is reset with it.
    app.folder_overlay       = AppState::FolderOverlay{};
    app.folder_overlay.owner = AppState::FolderOverlay::Owner::Player;
    // THE OPEN SEATS THE RENDER IT NAMES, AND NOTHING ELSE: ENTERING STAYS
    // MEMORY-LESS whichever listing rp.folder now names, so NO ROW IS LIT
    // (nothing is bound; folder_overlay.h's head) in the newest batch folder,
    // in tmp/'s own listing on the fallback, or in the archive — but THE ROW
    // OF THE RENDER JUST WRITTEN where a render's end names one (rebuild_rows'
    // second arm; architect 2026-12-08, the row reflecting the file just
    // written), nothing bound and nothing playing: Play plays it, and Share
    // (the archive) or Load in place and Delete (a batch folder) act on it at
    // once. A BATCH NAMES NONE (no row lit, as ruled). ONE REBUILD,
    // ONE PUSH: rp.folder / rp.batch_dir are already the folder decided
    // above, so this is the whole entry — no separate enter() call chases
    // it with a second rebuild and a second publish. THE HEAD UNIT IS
    // PUBLISHED BY THIS REBUILD and the open adds no push of its own: the
    // session goes ACTIVE with the mode (2026-08-28) and its title is the
    // silence track naming the fresh band's row (render_player_band_row) —
    // the lit render, else the listing's first cell, what Play would start
    // from none, or on the fallback `tmp/` naming itself. Every field the
    // push reads is written above this line.
    rebuild_rows(rendered.wav);
    // THE OPEN DAMAGES THE WHOLE CANVAS, as the close does: the canvas
    // repaints whole under the player's page.
    viewport.invalidate_all();
    return true;
}

// THE UNLOAD, and THE ONE OWNER of the order the engine's pointer demands
// (the contract at the declaration). Its callers each name a tail:
// close(), which adds the panel teardown, and up(), which adds the root entry
// — so the player standing with nothing loaded and the player gone are the
// same act with different tails, and the ordering cannot drift between them;
// the Archive lamp's press (toggle_archive) and the three deletes
// (delete_batch_folders, delete_render, delete_archived_render) take up()'s
// tail ahead of their own listing entry.
// The mode bit is the one thing the tail itself moves, since the two roads
// need it in different places (the reasons are at UnloadTail).
void GuiRenderPlayer::unload_item(UnloadTail tail) {
    AppState::RenderPlayer& rp = app.render_player;
    // THE ORDER IS LOAD-BEARING: stop (the fence) → the mode bit where the
    // tail wants it → the VIEW's buffer rebound → only then the item's buffer
    // freed, the engine holding the pointer until the rebind.
    playback_lifecycle.stop_playback_if_playing();
    // IDLE OVER THE FORK'S PAUSED: the stop body's player fork parks every
    // LIVE transport at PAUSED, and an unloaded transport has nothing to
    // resume — so this write lands after that fork. It is one of IDLE's two
    // writers, open()'s reset the other, and like it clears the item below
    // (IDLE <=> no item bound, the invariant at the field, app_state.h).
    rp.transport      = Transport::Idle;
    rp.pending_load.reset();
    // (The parked delete is NOT dropped here: the Up tail runs inside the
    // delete's own answer, after the prompt has consumed it. The close drops
    // both parked subjects with the rest of the mode, below.)
    if (tail == UnloadTail::Close) {
        rp.pending_delete.clear();
        rp.pending_delete_render.reset();
        rp.pending_delete_archived.clear();
    }
    // The mode bit goes where the tail puts it (the two roads' reasons are at
    // UnloadTail, render_player.h): the fence above was taken with the player
    // active on both roads, and the close's re-express below must run with the
    // player already down, so that a target completion resolving synchronously
    // on a reuse rung rebinds the engine instead of deferring to a re-express
    // that will never come. The Up tail writes the bit nowhere: the player goes
    // on standing.
    if (tail == UnloadTail::Close) rp.active = false;
    // THE ENGINE LEAVES THE ITEM'S BUFFER BEFORE THAT BUFFER DIES: bind the
    // source (valid memory for the whole session, offset 0) ahead of the fork
    // below, because the fork's target arm may DISPATCH rather than rebind —
    // a dirty or empty preview goes to trigger(), whose completion rebinds
    // later — and a stopped engine left pointing at the freed item would be
    // one Play away from reading it in the meantime. The fence was taken by
    // the stop body above, so this bind is admitted.
    if (audio.total_frames() > 0) {
        playback.rebind_buffer(GuiBoundAudio::float32(
            audio.samples_ptr(), audio.total_frames(), audio.sample_rate(), 0));
    }
    // THE S/T FLIP'S OWN TAIL FORK, verbatim (switch_active_audio_view_to,
    // input_handler.cpp): target view rebinds the current preview or
    // dispatches a fresh one, source view rebinds source.wav.
    // UNCONDITIONAL, with an item or without one: a preview that completed
    // while the player stood did not rebind (GuiTargetRender::
    // complete_successful_buffer's guard), so re-expressing the view is what
    // this body owes whatever the transport was doing. The two tails meet that
    // guard from opposite sides: under Up the player is still standing, so a
    // preview dispatched here waits for the close's own re-express when it
    // completes and the engine rests on the source meanwhile, which is where
    // an unloaded player leaves it; under Close the bit is already down, so a
    // completion rebinds as it would with no player at all — the synchronous
    // one a cache or artifact rung resolves inside this very call, and an
    // asynchronous one when it lands.
    if (app.active_audio_view == 'T') {
        target_render.ensure_ready();
    } else {
        target_render.rebind_to_source();
    }
    // THE ITEM'S FIELDS TO THEIR open() VALUES, the buffer's memory with them.
    // The resume point is cleared here too — dead state under the close,
    // since open() rewrites it — so that the fields the item owns go down
    // together and up() has no clears of its own.
    rp.buffer.clear();
    rp.buffer.shrink_to_fit();
    rp.frames         = 0;
    rp.rate           = 0;
    rp.item.clear();
    rp.item_folder.clear();
    rp.item_index     = -1;
    rp.resume_frame   = 0;
}

void GuiRenderPlayer::close() {
    AppState::RenderPlayer& rp = app.render_player;
    if (!rp.active) return;
    // The unload carries the mode bit down, in the middle of its own body: the
    // stop body's player fork is what fences the engine out of the item's
    // buffer and that fork asks `active`, while the view's re-express behind
    // the fence must find the player already gone or a synchronous target
    // completion refuses to rebind — so the bit belongs between them and the
    // tail is what says so (UnloadTail::Close; the reasons are at the enum).
    // What is the CLOSE'S OWN is the panel's teardown.
    unload_item(UnloadTail::Close);
    // The panel comes down with the mode: the reset restores Owner::None,
    // which IS the band's standing predicate answering false.
    app.folder_overlay = AppState::FolderOverlay{};
    viewport.invalidate_all();
    // THE KEY'S TWO REMEMBERED ANSWERS, REFRESHED (architect 2026-12-07):
    // the close answers everything the standing player did to `tmp/` and the
    // archive that its folder delete's own refresh did not (the enumeration
    // at AppState::RenderPlayer::renders_to_play: an archived render's
    // delete, the load in place's wipe), so a player whose deletes or load
    // in place left nothing closes onto a grey key, and one that left no
    // batch folder closes onto a key whose hold is not published.
    refresh_remembered_renders();
    // THE CLOSE PUSHES NOTHING (architect 2026-09-17): with the car
    // transport standing behind this player, a push of the session INACTIVE
    // would hand the head unit back a dead session while the app went on
    // running. THE SESSION IS THE APP'S FOR ITS LIFE: the mode bit coming
    // down here is simply the wire changing owners, and GuiCarTransport::tick takes it
    // back on the FIRST TICK AFTER THIS CLOSE, its falling edge pushing the
    // project transport's own three lines (up to one tick of the player's
    // last picture on the console, accepted). No STOPPED state is pushed
    // anywhere while the app runs; the activity's onDestroy is what releases
    // the session.
}

// -- The car ---------------------------------------------------------------------

void GuiRenderPlayer::on_media_command(GuiMediaCommand cmd) {
    using Kind = GuiMediaCommand::Kind;
    const AppState::RenderPlayer& rp = app.render_player;
    // Belt: the hook's fork on this very bit is the partition, so a command
    // reaching here with the mode down was queued before the close drained.
    if (!rp.active) return;
    // PLAY IS THE ONE KIND ANSWERED AHEAD OF THE PROMPT GUARD, and the arm
    // stands here whole — the switch below carries a pointer back to it.
    //
    // PLAY MEANS REOPEN THE STREAM AND START NOTHING (architect 2026-09-18,
    // measured in the car; the car transport's table owns the measurement and
    // the accepted cost). The Accord sends a plain KEYCODE_MEDIA_PLAY about a
    // second after the Bluetooth link comes up — that IS its autoplay — while
    // every human press arrives as Pause, the dummy display leaving the
    // console nothing else to send; the connect kills the AAudio stream and
    // nothing but a press reopens it, so the arm reopens it and starts it
    // SILENT under the car's own fade-in, where the crackle is spent. No
    // transport starts, nothing is published, and the answer is ignored — a
    // console key is not a deliberate press at the glass, so a failed reopen
    // raises no card and the next real press cards at the launch gates.
    //
    // THE PROMPT HAS NOTHING TO PROTECT FROM IT, which is why it runs first:
    // the reopen writes no authored, transport, modal or published state, and
    // its whole purpose — the Bluetooth audio link coming up under the car's
    // fade-in — holds whatever stands on the screen, exactly as it does for
    // GuiCarTransport::on_media_command's own ungated arm, so both car roads
    // answer a connect alike whether or not a load confirmation happens to be
    // standing. The MODE BELT above it stays the player's own statement about
    // the state it needs, and EVERY OTHER KIND is still the prompt's to drop.
    if (cmd.kind == Kind::Play) {
        (void)playback.ensure_device_available_for_play();
        return;
    }
    if (app.prompt.active) return; // a question on the screen is answered there

    // EVERY COMMAND IS A DIRECT ACT ON THIS CLUSTER (architect 2026-09-12,
    // from the car: "the car is a separate interface"). The table and each
    // arm's reason are at the declaration; what stands here is the dispatch.
    //
    // NOTHING IS SYNTHESIZED: a direct act presses no key and no button, so
    // nothing on the screen can take a car command for its own press.
    //
    // AND A CAR COMMAND ACTS UNDER A SCRUB'S HOLD, exactly as the foot row's
    // own button would (the contract at the declaration): the scrub's End
    // commits its seek against whatever item is live, clamped into it by the
    // door.
    switch (cmd.kind) {
        case Kind::Play:
            // Answered at the head of this body, ahead of the prompt guard,
            // and so never reached here; the arm and its reason are there.
            return;
        case Kind::Pause:
        case Kind::PlayPause:
            // ONE BUTTON, ONE BODY FOR THE TWO VERBS IT SENDS. The console's
            // display says PLAYING as long as the player stands, so whichever
            // of them it sends it means "the other one".
            car_toggle();
            return;
        case Kind::Next:
            car_next();
            return;
        case Kind::Previous:
            car_previous();
            return;
        case Kind::Stop:
            // THE HEAD UNIT'S STOP IS PAUSE AND THEN HOME (architect
            // 2026-09-01; the player has no Stop act of its own). AUDIBLY IT
            // IS A STOP: silence now, the top on the next Play. The state
            // left behind is PAUSED rather than IDLE, so the scrub stays live
            // under it and the next Play resumes a rest that happens to be
            // frame 0.
            //
            // The pause is the transport's own tail (transport_toggle_act —
            // the tablet's Play act reads the highlight first), gated on
            // LIVE; the seek is seek_to(0) DIRECT, the item's own start, never
            // another file. `rp` is a reference, so the second arm reads the state
            // the first one just wrote: LIVE pauses and then seeks, an already
            // PAUSED transport only seeks, and an IDLE one — no item bound,
            // the invariant at AppState::RenderPlayer::transport — meets
            // neither gate and does nothing at all.
            // THE ACCORD HAS NO STOP BUTTON; the arm stands for any console
            // that has one.
            if (rp.transport == Transport::Live) transport_toggle_act();
            if (rp.transport == Transport::Paused) seek_to(0);
            return;
        case Kind::FocusLost:
        case Kind::FocusLostTransient:
            // A focus loss pauses (Android's one imposed interrupt), and it
            // pauses ALWAYS: the gate admits exactly a live transport and the
            // act it reaches is the transport's own, so nothing the band is
            // doing can turn an imposed interrupt into a play — the split the
            // toggle above does not need and this one does. A "pause" said to
            // a resting transport must not start it: the gate.
            if (rp.transport == Transport::Live) transport_toggle_act();
            return;
        case Kind::FastForward:
            // THE CAR'S ONE SEEK, IN EVERY FOLDER (architect 2026-11-25: one
            // seek, one step): the Accord's wheel sends Previous / Next, whose
            // live arms are this same seek, and this pair is it wherever a
            // console sends these kinds — a paused item's resume point moving
            // as any paused seek's does, an idle player seek_to's silence.
            car_seek(/*forward=*/true);
            return;
        case Kind::Rewind:
            car_seek(/*forward=*/false);
            return;
        case Kind::SeekTo: {
            // Milliseconds to frames at the item's own rate; seek_to clamps
            // into the item and refuses with no item.
            //
            // THE CLAMP IS ON THE MILLISECONDS, BEFORE THE CONVERSION, and
            // that ordering is the rule: the position comes from a head unit
            // over binder and is any int64 at all, so `ms * rate` would
            // overflow — signed overflow being undefined — long before
            // seek_to's own clamp on the frame could see it. A negative or
            // absurd target lands at 0 or at the item's end instead.
            const int64_t rate = rp.rate;
            if (rate <= 0) return;
            const int64_t duration_ms =
                rp.frames > 0 ? rp.frames * 1000 / rate : 0;
            const int64_t ms =
                std::clamp<int64_t>(cmd.position_ms, 0, duration_ms);
            seek_to(ms * rate / 1000);
            return;
        }
        case Kind::FocusGained:
            // NOTHING RECOVERS BY ITSELF: no auto-resume.
            return;
    }
}

void GuiRenderPlayer::publish_media_state() {
    const AppState::RenderPlayer&  rp = app.render_player;
    const AppState::FolderOverlay& ov = app.folder_overlay;
    // NO REPEAT MODE IS PUBLISHED and no media command maps to one: the lamp
    // (2026-08-28) is the app's own state, the head unit shows what is playing
    // and its buttons are the transport's, and a repeat mode nothing can set
    // from the wheel is not worth a field on the wire.
    GuiMediaState st;
    // `session_active` SAYS PLAYING (architect 2026-09-12, from the car): the
    // consuming side's fork is "inactive -> STOPPED, else PLAYING" at speed
    // 1.0, because a console reads the still-streaming Bluetooth link as
    // playing and overrides a session that says PAUSED — so the session tells
    // it what it already believes and its one button becomes a plain toggle.
    // `playing` stays the TRUE transport bit and is read there for AUDIO FOCUS
    // ALONE. The rule and its reasons are at the declaration.
    // Both read the mode bit, which is TRUE on every road that reaches this
    // body (the belt below says why the arm is still here).
    st.session_active = rp.active;
    st.playing        = rp.active && rp.transport == Transport::Live;
    // THE ALBUM IS THE PROJECT'S NAME (architect 2026-09-12, from the car,
    // on the console's own layout): the Accord lays the album line ABOVE the
    // title, dim, and the artist line BELOW it, so the dim top line takes the
    // project — the least important of the three names on the head unit.
    st.album          = app.project_name;
    // THE MODE-DOWN ARM PUSHES NOTHING AND IS THE BELT (architect
    // 2026-09-17). The close pushes nothing at all and the car transport's
    // tick takes the wire back (the reasoning is at close()'s tail), so no
    // road reaches this body with the mode down — the eleven call sites are
    // rebuild_rows, delete_render and delete_archived_render (each its seat
    // of none after the rebuild), move_highlight, set_highlight, car_step_to,
    // play_wav, play_live_from (the resume's road), seek_to (twice) and the
    // stop body's player fork, and that fork
    // is itself gated on the mode bit. The arm stays because the fault it
    // guards is SILENT AND PERMANENT: a push with `session_active` false
    // calls setActive(false) on the sliver's session, and nothing in this
    // product would ever put it back — the car transport's comparator would
    // see no change of its own to push, so the head unit would stay dead for
    // the rest of the project's life. One branch against that.
    if (!rp.active) return;
    if (rp.transport == Transport::Live && !rp.item.empty() && rp.frames > 0) {
        // THE ITEM, with the clock at the engine's own cursor
        // (render_player_position) and its own length. THE ARTIST IS THE
        // ITEM'S OWN FOLDER, not the band's: the listener may have walked
        // into another folder while this one sounds, and what is sounding is
        // what the display is about.
        st.artist = rp.item.parent_path().filename().string();
        st.title  = rp.item.filename().string();
        const int64_t rate = rp.rate;
        if (rate > 0) {
            st.duration_ms = rp.frames * 1000 / rate;
            st.position_ms = render_player_position(app, playback) * 1000 / rate;
        }
        gui.publish_media_state(st);
        return;
    }
    // THE SILENCE TRACK — what plays while the listener is at the top level
    // walking folders (his own framing). THE ARTIST IS THE FOLDER THE BAND IS
    // IN, `tmp` at the root, the batch folder's own name inside one and
    // `archive` in the archive's list (render_output_directory's own last
    // component, architect 2026-12-08), and
    // THE TITLE IS THE BAND'S ROW'S OWN NAME (render_player_band_row: the
    // highlighted row, or with no row lit in a list of renders the bound
    // item's row or its first render),
    // which is what the console's button would start — a wav's or a
    // folder's, bare, the artist under it already saying where that name
    // lives.
    //
    // POSITION 0 AND THE DURATION UNKNOWN (-1, which the consuming side turns
    // into "no duration key at all"): the state says PLAYING at speed 1.0, so
    // the console counts up from zero with no length to run into. A PAUSED
    // ITEM'S OWN CLOCK IS NOT PUBLISHED HERE — a real duration under a playing
    // state would have the console's clock run into the track's end and stop
    // there — and the tablet's own foot row is where that time lives.
    st.duration_ms = -1;
    switch (rp.folder) {
        case Folder::Root:
            st.artist = project_batch_root(app.source_audio_path)
                            .filename()
                            .string();
            break;
        case Folder::Batch:
            st.artist = rp.batch_dir.filename().string();
            break;
        case Folder::Archive:
            st.artist = render_output_directory(app.source_audio_path)
                            .filename()
                            .string();
            break;
    }
    const int row = render_player_band_row(app);
    if (row >= 0) {
        st.title = ov.rows[static_cast<size_t>(row)].name;
    } else {
        // A band naming no row — the root with no row lit (the console's
        // button starts nothing there), or a listing with no rows: THE
        // LISTED FOLDER NAMES ITSELF, so the title is never empty while the
        // session stands.
        st.title = st.artist;
    }
    gui.publish_media_state(st);
}
