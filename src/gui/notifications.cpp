#include "notifications.h"

#include "audio.h"            // GuiAudio, the struck card's piece
#include "phase_reset_propagate.h"  // format_active_domain_time, the places
#include "warp_frame_map_view.h"   // warp_red_flag_set_cached, the strike
#include "warpmarkers.h"      // format_warpmarkers_text, the authored bytes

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
    std::vector<AppState::Notification>& cards = app.notifications.cards;
    const int64_t now = monotonic_ms();
    // DELIBERATE PRESSES STACK THEIR DUPLICATES (architect 2026-09-01): a
    // PHYSICAL press
    // pushes its own card whatever stands, so hitting a wall three times
    // shows three cards — "I am very deliberate with my presses", and the
    // count IS the confirmation that each press was seen.
    //
    // THE ONE CARVE-OUT IS A HELD INPUT'S SYNTHESIZED REPEATS, which coalesce
    // into one: a burst at the platform's repeat cadence is
    // ONE gesture, not thirty presses, and letting it stack would empty the
    // room of every other card in half a second. The bit is the key event's,
    // set at on_key's head and dispatch-scoped
    // (AppState::Notifications::held_repeat_dispatch) — it covers the held
    // BUTTON as well as the held KEY, both of that bit's producers dispatching
    // through that one body, and it reads false on every other road into this
    // function (a worker's verdict, a pointer gesture), which is the
    // deliberate-press answer for them too.
    //
    // WHY THE REPEAT MOVES ITS CARD, and does not re-arm it in place: the top
    // is what the chrome shows (the newest timed card is the snackbar), so it
    // is the one place the answer to the act the user is this moment
    // performing is certain to be seen, and it is also what a repeated event
    // means to the reader: the top says the last time it happened. ONE RULE
    // FOR BOTH CLASSES — a critical duplicate moves to the top too.
    if (app.notifications.held_repeat_dispatch) {
        for (size_t i = 0; i < cards.size(); ++i) {
            if (cards[i].cls != cls || cards[i].text != text) continue;
            cards.erase(cards.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }
    AppState::Notification card;
    card.id   = app.notifications.next_id++;
    card.cls  = cls;
    card.text = std::move(text);
    // THE CLOCK STARTS AT THE PUSH, here and nowhere else (2026-08-30): there
    // is no queue, a card is on screen from this instant, so there is no
    // later surfacing for a clock to wait for. A critical card
    // keeps expiry_ms 0 — it has no clock at all.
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
    //     criticals alone simply keeps growing (what does take one down is a
    //     DELIBERATE dismissal, which this walk is not);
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
    // 2026-11-19). THE WORDS' KEY IS THE TRIGGER — everything
    // the count and the places read (the head's list): the warp store's
    // generation, which every write to the warp markers bumps
    // (marker_store.h); the audio view; in target view the tempo scale (the
    // live target map's one input beside the store; zero in source view,
    // where the map is not read); the loaded audio's rate and length. A tick
    // whose key has not moved owes nothing — a card standing then already
    // says what this key reads, which only a move of the key could change.
    // (The card's own dismissal moves nothing in the key: tapped away, it
    // stays away until the store moves.)
    AppState::Notifications& st = app.notifications;
    const int       sample_rate  = audio.sample_rate();
    const long      total_frames = static_cast<long>(audio.total_frames());
    const long long gen          = app.warpmarkers.generation();
    const char      view         = app.active_audio_view;
    const double    scale = view == 'T' ? app.engine_settings.scale : 0.0;
    const bool store_moved = gen != st.struck_seen_gen;
    if (!store_moved && view == st.struck_seen_view &&
        scale == st.struck_seen_scale && sample_rate == st.struck_seen_rate &&
        total_frames == st.struck_seen_total)
        return;
    const bool first_look = st.struck_seen_gen < 0;
    st.struck_seen_gen   = gen;
    st.struck_seen_view  = view;
    st.struck_seen_scale = scale;
    st.struck_seen_rate  = sample_rate;
    st.struck_seen_total = total_frames;
    // AN EDIT IS A CHANGE OF THE AUTHORED MARKERS — their `.warpmarkers`
    // bytes, exactly what a save would write (format_warpmarkers_text) —
    // not every bump of the generation: the store's mutable accessors bump
    // it on any call (marker_store.h, "a spurious bump"), and a session's
    // iteration bracket rides the marker unsaved, so a bump that leaves the
    // file's bytes as they were is no edit and does not bring a tapped-away
    // card back. The piece's first look (the project's open) counts as one.
    // A KEY THAT MOVED WITH THE STORE STANDING — a view flip, a scale change
    // in target view, a new rate or length — IS NO EDIT (architect
    // 2026-11-19): it re-words a standing card and brings back no
    // tapped-away one, so the bytes are asked only when the store moved.
    bool edited = first_look;
    if (store_moved) {
        std::string text = format_warpmarkers_text(app.warpmarkers.markers());
        edited = edited || text != st.struck_seen_text;
        st.struck_seen_text = std::move(text);
    }
    const WarpRedFlagCache& strike =
        warp_red_flag_set_cached(app, sample_rate, total_frames);
    const int count = static_cast<int>(strike.collapsed.size());
    AppState::Notification* card =
        st.struck_card_id != 0 ? find(st.struck_card_id) : nullptr;
    // CLEARED BY ITSELF: no warp marker coincides, so the state the card
    // said is no longer true (an undo, a delete, a move apart).
    if (count == 0) {
        if (card != nullptr) retire_state_card(card->id);
        st.struck_card_id = 0;
        return;
    }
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
    if (card != nullptr) {
        // RE-WORDED IN PLACE (reword_state_card): the same card, its id
        // kept.
        reword_state_card(*card, std::move(words));
        return;
    }
    // TAPPED AWAY (or never raised): it stands again only after an edit (or
    // at the piece's first look) that leaves a marker struck.
    if (!edited) return;
    notify(AppState::NotificationClass::Critical, std::move(words));
    st.struck_card_id = st.cards.front().id;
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
    // failing status stands as the card — a standing one re-worded in place,
    // else a new critical card; a status that is not failing raises nothing
    // (a standing card is the tick's sync's to take down).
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
    // with no card standing it owes nothing — tapped away, it stays away
    // until the next of the two events — and a standing card follows the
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
