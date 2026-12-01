#include "notifications.h"

#include "audio.h"            // GuiAudio, the struck card's piece
#include "phase_reset_propagate.h"  // format_active_domain_time, the places
#include "warp_frame_map_view.h"   // warp_red_flag_set_cached, the strike
#include "warpmarkers.h"      // GuiWarpMarker, the places' frames

#include <algorithm>
#include <utility>

bool notification_visible(const AppState& a, uint64_t id) {
    // IN THE STACK IS PUBLISHED (2026-08-30): there is no queue, so every
    // card in the stack is the chrome's to show.
    if (id == 0) return false;
    for (const AppState::Notification& n : a.notifications.cards) {
        if (n.id == id) return true;
    }
    return false;
}

// -- GuiNotifications ---------------------------------------------------------

AppState::Notification* GuiNotifications::find(uint64_t id) {
    for (AppState::Notification& n : app.notifications.cards) {
        if (n.id == id) return &n;
    }
    return nullptr;
}

void GuiNotifications::notify(AppState::NotificationClass cls,
                              std::string text) {
    // THE HOLD (the declaration's contract): a normal card raised under it
    // goes to its holder, who decides its road.
    if (held_ != nullptr && cls == AppState::NotificationClass::Normal) {
        held_->push_back(std::move(text));
        return;
    }
    std::vector<AppState::Notification>& cards = app.notifications.cards;
    const int64_t now = monotonic_ms();
    // EVERY PRESS STACKS ITS DUPLICATE (architect 2026-09-01): a press
    // pushes its own card whatever stands, so hitting a wall three times
    // puts three cards in the stack — "I am very deliberate with my
    // presses", and each press's own card IS the confirmation that it was
    // seen. ON THE SCREEN the stack shows as ONE snackbar at a time
    // (NoticeSurface.showTimed): each press's card is new and shows anew,
    // replacing the snackbar standing (the library's SnackbarManager), so
    // the three presses are three snackbars in turn, never three at once.
    AppState::Notification card;
    card.id   = app.notifications.next_id++;
    card.cls  = cls;
    card.text = std::move(text);
    // THE CLOCK STARTS AT THE PUSH, here and nowhere else (2026-08-30): this
    // stack has no queue, a card is published from this instant, so the
    // clock measures the card's life in the stack from its push (the chrome
    // shows it at its next apply, a stock snackbar after any outgoing one,
    // NoticeSurface.java). A critical card
    // keeps expiry_ms 0 — it has no clock at all: it stands until it is
    // acknowledged.
    if (cls == AppState::NotificationClass::Normal)
        card.expiry_ms = now + kNotificationMs;
    cards.insert(cards.begin(), std::move(card));

    // THE BUMP (architect 2026-08-30): "cards bump each other off the screen
    // — newest on top, the oldest leaving; critical cards keep standing". The
    // stack is brought back inside its CAPACITY (kNotificationCapacity) by
    // removing the OLDEST NORMAL card, walked from the back.
    //
    // TWO CARDS ARE NEVER THE VICTIM, and each for its own reason:
    //   - a CRITICAL one, by the ruling: it is never TIMED out and never
    //     BUMPED whatever the count, so the walk skips it and a stack of
    //     criticals alone simply keeps growing (what does take one down is
    //     its ACKNOWLEDGEMENT, which this walk is not);
    //   - THE CARD JUST PUSHED, at index 0: it is the answer to the act the
    //     user has this moment performed, and bumping it would make that act
    //     silent — which is reachable, not theoretical (a run of critical
    //     checkpoint failures fills the stack). So the walk stops above
    //     index 0.
    // When neither leaves a victim the loop simply stops and the stack
    // stands past its capacity.
    const size_t cap = static_cast<size_t>(kNotificationCapacity);
    while (cards.size() > cap) {
        size_t victim = 0;
        for (size_t i = cards.size(); i-- > 1;) {
            if (cards[i].cls == AppState::NotificationClass::Normal) {
                victim = i;
                break;
            }
        }
        if (victim == 0) break;
        cards.erase(cards.begin() + static_cast<std::ptrdiff_t>(victim));
    }
}

void GuiNotifications::dismiss(uint64_t id) {
    // A CARD THAT HAS ALREADY GONE IS NOT DISMISSABLE (notification_visible,
    // asked of the act's own argument): the chrome showed a snapshot, and the
    // card may have expired or been bumped since.
    if (!notification_visible(app, id)) return;
    std::vector<AppState::Notification>& cards = app.notifications.cards;
    // The test above already found the card; this walk is here for the
    // erase's iterator and cannot come back empty.
    auto it = std::find_if(cards.begin(), cards.end(),
                           [id](const AppState::Notification& n) {
                               return n.id == id;
                           });
    if (it == cards.end()) return;
    cards.erase(it);
}

void GuiNotifications::fire_if_due() {
    std::vector<AppState::Notification>& cards = app.notifications.cards;
    // One size test on an idle tick; the clock is read only past it.
    if (cards.empty()) return;
    const int64_t now = monotonic_ms();
    std::erase_if(cards, [now](const AppState::Notification& n) {
        return n.cls == AppState::NotificationClass::Normal &&
               n.expiry_ms != 0 && n.expiry_ms <= now;
    });
}

void GuiNotifications::sync_struck_card(const GuiAudio& audio) {
    // THE ONE DERIVATION (notifications.h's THE STRUCK CARD, architect
    // 2026-11-30). THE KEY IS WHAT THE COUNT READS: the warp store's
    // generation, which every write to the warp markers bumps
    // (marker_store.h), and the loaded audio's rate and length (the
    // coincidence's millisecond). A tick whose key has not moved owes
    // nothing: the count it would find is the count last seen. The view and
    // the tempo scale move the places' reading, never the count, so they are
    // no part of the key: a timed notice is never re-worded.
    AppState::Notifications& st = app.notifications;
    const int       sample_rate  = audio.sample_rate();
    const long      total_frames = static_cast<long>(audio.total_frames());
    const long long gen          = app.warpmarkers.generation();
    if (gen == st.struck_seen_gen && sample_rate == st.struck_seen_rate &&
        total_frames == st.struck_seen_total)
        return;
    st.struck_seen_gen   = gen;
    st.struck_seen_rate  = sample_rate;
    st.struck_seen_total = total_frames;
    const WarpRedFlagCache& strike =
        warp_red_flag_set_cached(app, sample_rate, total_frames);
    const int count = static_cast<int>(strike.collapsed.size());
    // RAISED WHERE THE COUNT MOVED TO A NON-ZERO COUNT: it left zero (an
    // edit, or the piece's first look, the last count starting at zero) or
    // changed while non-zero. A store bump that moved no marker leaves the
    // count where it was and raises nothing; a count back at zero raises
    // nothing, the struck labels having gone from the lane.
    const bool raise = count != 0 && count != st.struck_seen_count;
    st.struck_seen_count = count;
    if (!raise) return;
    // THE WORDS (the head's; architect 2026-11-19: "The red coincide card
    // should say where the coincident markers are"): a coincident run holds
    // two or more members,
    // so the count is 2 or more and the plural holds; then ONE PLACE A RUN,
    // its first member's frame (coincident_run_firsts, the verdict's own
    // grouping, in the music's order), the first three named — ", " between
    // them, " and " before the last — and past three " and K more", K the
    // runs not named; each place as the view on screen reads it, bare
    // (format_active_domain_time, the propagate register's own body).
    constexpr size_t kNamedPlaces = 3;
    const std::vector<int>& runs = strike.coincident_run_firsts;
    const std::vector<GuiWarpMarker>& markers = app.warpmarkers.markers();
    const size_t named = std::min(runs.size(), kNamedPlaces);
    std::string words = std::to_string(count) + " warp markers coincide at ";
    for (size_t i = 0; i < named; ++i) {
        if (i > 0)
            words += (i + 1 == named && runs.size() <= kNamedPlaces) ? " and "
                                                                     : ", ";
        words += format_active_domain_time(
            static_cast<double>(
                markers[static_cast<size_t>(runs[i])].time_frame),
            app, audio);
    }
    if (runs.size() > kNamedPlaces)
        words += " and " + std::to_string(runs.size() - kNamedPlaces) + " more";
    notify(AppState::NotificationClass::Normal, std::move(words));
}

// THE GITHUB CARD'S WORDS — THE ONE TABLE (notifications.h's THE GITHUB
// CARD; architect 2026-11-27): one clause each, no key named, no period. A
// status with no words is no failing one and wears no card.
static const char* github_card_words(GuiGitHubStatus status) {
    switch (status) {
    case GuiGitHubStatus::Refused:
        return "GitHub refused this device";
    case GuiGitHubStatus::Diverged:
        return "This device and GitHub have both moved";
    case GuiGitHubStatus::Unreadable:
        return "GitHub could not be checked";
    case GuiGitHubStatus::Ahead:
        return "This device has checkpoints GitHub does not have";
    case GuiGitHubStatus::Unchecked:
    case GuiGitHubStatus::Checking:
    case GuiGitHubStatus::UpToDate:
    case GuiGitHubStatus::Behind:
    case GuiGitHubStatus::Offline:
        return nullptr;
    }
    return nullptr;
}

void GuiNotifications::raise_github_card() {
    // THE TWO EVENTS' ONE RAISE (notifications.h's THE GITHUB CARD): a
    // failing status stands as the notice — one not yet acknowledged
    // re-worded in place, else a new critical notice; a status that is not
    // failing raises nothing (a standing notice is the tick's sync's to take
    // down).
    AppState::Notifications& st = app.notifications;
    const char* words = github_card_words(app.github_status);
    if (words == nullptr) return;
    if (AppState::Notification* card =
            st.github_card_id != 0 ? find(st.github_card_id) : nullptr) {
        reword_state_card(*card, words);
        return;
    }
    notify(AppState::NotificationClass::Critical, words);
    st.github_card_id = st.cards.front().id;
}

void GuiNotifications::sync_github_card() {
    // THE TICK'S SYNC (notifications.h's THE GITHUB CARD), NEVER A RAISE:
    // with no notice standing it owes nothing — acknowledged, it stays away
    // until the next of the two events — and a standing notice follows the
    // status, re-worded to a failing one's words or CLEARED BY ITSELF when
    // the status is no longer failing.
    AppState::Notifications& st = app.notifications;
    if (st.github_card_id == 0) return;
    AppState::Notification* card = find(st.github_card_id);
    if (card == nullptr) {
        st.github_card_id = 0;
        return;
    }
    const char* words = github_card_words(app.github_status);
    if (words == nullptr) {
        retire_state_card(card->id);
        st.github_card_id = 0;
        return;
    }
    reword_state_card(*card, words);
}

void GuiNotifications::retire_state_card(uint64_t id) {
    std::erase_if(app.notifications.cards,
                  [id](const AppState::Notification& n) { return n.id == id; });
}

void GuiNotifications::reword_state_card(AppState::Notification& card,
                                         std::string words) {
    if (card.text == words) return;
    card.text = std::move(words);
}
