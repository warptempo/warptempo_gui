#include "text_editor.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace text_editor {

namespace {

// ---------------------------------------------------------------------------
// UTF-8, the editor's unit of movement (the contract is at the head of
// text_editor.h). Indices stay BYTE indices — the EDITOR section and its
// commands address by byte and so does `pending` — but every step that a user perceives as "one
// character" moves a whole codepoint, so a multi-byte character can never be
// half-deleted or caretted into.
// ---------------------------------------------------------------------------

// THE UTF-8 PRIMITIVE the filter below is built from: a continuation
// byte is 10xxxxxx, and every other byte STARTS a codepoint. That single test
// needs no sequence length and degrades safely on malformed bytes. It is the
// module's own: nothing outside this file calls it.
bool is_utf8_continuation_byte(unsigned char b) { return (b & 0xc0) == 0x80; }

// The insertable codepoints of the incoming text: everything from U+0020 up
// EXCEPT the C0 controls, DEL, the surrogate range, and anything past the
// Unicode maximum (replace_selection's filter, the one reader). C1
// (U+0080..U+009F) is deliberately NOT excluded — adding a rule for a
// non-producer is the kind of guard the validation topology forbids.
bool is_insertable_codepoint(uint32_t cp) {
    return cp >= 0x20 && cp != 0x7f && cp <= 0x10ffff &&
           !(cp >= 0xd800 && cp <= 0xdfff);
}

// Remove the selected range from `pending`, place the cursor at the
// selection start, and clear the anchor. No-op if no selection.
void erase_selection(State& s) {
    if (!has_selection(s)) return;
    const int a = selection_start(s);
    const int b = selection_end(s);
    s.pending.erase(static_cast<size_t>(a),
                    static_cast<size_t>(b - a));
    s.cursor_pos = a;
    s.selection_anchor = -1;
}

} // namespace

bool replace_selection(State& s, const std::string& raw) {
    // THE ONE INCOMING-TEXT FILTER (the acceptance rule is at the declaration):
    // printable ASCII and WELL-FORMED multi-byte UTF-8 pass through verbatim;
    // ASCII controls (0x00..0x1f and DEL) and MALFORMED bytes are dropped, the
    // rest of the string kept. Dropping is vocabulary filtering, not data loss —
    // an editor buffer must never hold a byte the shaper and the walks below
    // cannot address.
    //
    // Recovery on a malformed byte is the standard one: drop that ONE byte and
    // re-scan from the next, so a single bad byte never eats the good text after
    // it. THE MALFORMED ARM HAS LIVE PRODUCERS: the chrome's field hands its
    // whole text in (the editor commands, input_ui_commands.cpp), and the
    // label paste hands the system clipboard's (paste_payload_onto_selection)
    // — each delivered whole, deliberately, because this is the one boundary
    // that judges incoming text.
    std::string  clean;
    clean.reserve(raw.size());
    const size_t n = raw.size();
    size_t       i = 0;
    while (i < n) {
        const unsigned char b0 = static_cast<unsigned char>(raw[i]);
        if (b0 < 0x80) {                       // ASCII: printable only
            if (b0 >= 0x20 && b0 != 0x7f) clean.push_back(static_cast<char>(b0));
            ++i;
            continue;
        }
        // A multi-byte sequence: length from the lead byte, then every
        // continuation byte checked, then the decoded value range-checked so an
        // OVERLONG form (a codepoint spelled in more bytes than it needs) and a
        // surrogate or out-of-range value are refused like any other malformed
        // input. A continuation byte appearing alone, or an 0xf8..0xff byte, has
        // no length at all and takes the same single-byte drop.
        size_t   len = 0;
        uint32_t cp  = 0;
        if      ((b0 & 0xe0) == 0xc0) { len = 2; cp = b0 & 0x1fu; }
        else if ((b0 & 0xf0) == 0xe0) { len = 3; cp = b0 & 0x0fu; }
        else if ((b0 & 0xf8) == 0xf0) { len = 4; cp = b0 & 0x07u; }
        else                          { ++i; continue; }
        if (i + len > n) { ++i; continue; }    // truncated at the string's end
        bool ok = true;
        for (size_t k = 1; k < len; ++k) {
            const unsigned char bk = static_cast<unsigned char>(raw[i + k]);
            if (!is_utf8_continuation_byte(bk)) { ok = false; break; }
            cp = (cp << 6) | (bk & 0x3fu);
        }
        if (!ok) { ++i; continue; }
        static constexpr uint32_t kShortest[5] = {0, 0, 0x80, 0x800, 0x10000};
        if (cp < kShortest[len] || !is_insertable_codepoint(cp)) {
            ++i;
            continue;
        }
        clean.append(raw, i, len);
        i += len;
    }
    const int cap = pending_cap(s);
    // Atomic cap: compute the result size BEFORE mutating anything. Refuse
    // exactly when the operation would push the pending past the cap AND grow
    // it — a non-growing edit (a shorter replacement, an empty insert) is
    // always accepted so an over-cap pending seeded from a hand-edited file
    // can still be trimmed back.
    const int old_size = static_cast<int>(s.pending.size());
    const int sel      = has_selection(s) ? selection_end(s) - selection_start(s)
                                          : 0;
    const int ins      = static_cast<int>(clean.size());
    const int new_size = old_size - sel + ins;
    if (new_size > cap && new_size > old_size) {
        // Nothing moved and nothing changed. The one refusal this primitive has, reported so the caller can say
        // why nothing was inserted (the contract is at the declaration).
        return false;
    }
    if (has_selection(s)) erase_selection(s);
    s.pending.insert(static_cast<size_t>(s.cursor_pos), clean);
    s.cursor_pos += ins;
    return true;
}

int pending_cap(const State& s) {
    // The contract is at the declaration.
    switch (s.kind) {
        case Kind::FlagPayload:        return kMaxPendingChars;
        case Kind::SettingsAssignment: return kMaxPendingCharsSettings;
        case Kind::TrimPresetName:     return kMaxPendingCharsTrimPresetName;
        // ONE KIND, THREE FIELDS: the session's target names the BPM form's
        // field, and each field has its own tight cap (kMaxPendingCharsBpmField).
        case Kind::BpmField:           return kMaxPendingCharsBpmField[s.target];
        // ONE KIND, TWO GRAMMARS: the phase-reset column's bound is a sign and
        // one digit, the warp column's a sign, a digit, the point and two
        // decimals. The session's own bit says which — this module cannot see
        // the app to ask which column is live (State::iter_hops).
        case Kind::IterBound:
            return s.iter_hops ? kMaxPendingCharsIterHop : kMaxPendingCharsIterBound;
    }
    std::unreachable();
}

void select_whole_text(State& s) {
    // The contract is at the declaration.
    if (s.pending.empty()) {
        s.selection_anchor = -1;
        s.cursor_pos       = 0;
    } else {
        s.selection_anchor = 0;
        s.cursor_pos       = static_cast<int>(s.pending.size());
    }
}

void deactivate(State& s) {
    s.target            = -1;
    s.kind              = Kind::FlagPayload;
    s.iter_upper        = false;
    s.iter_hops         = false;
    s.pending.clear();
    s.cursor_pos        = 0;
    s.selection_anchor  = -1;
    s.refusal.clear();
    s.refusals          = 0;
}

// The modal session id source (contract at the declaration, text_editor.h).
// The counter is function-local so it has exactly one home and no order-of-
// initialization to reason about; it starts at 1 so 0 is reliably "no session".
uint64_t next_session_id() {
    static uint64_t next = 0;
    return ++next;
}

void enter(State& s, int target,
           std::string initial_pending,
           Kind kind,
           bool iter_upper,
           bool iter_hops) {
    // EVERY ACTIVATION IS A NEW SESSION, including a retarget of a live editor
    // (the flag editor's) and a reopen of the same editor a keystroke after it
    // closed: a command sent under the old session must never be able to
    // name the new one.
    s.session           = next_session_id();
    s.target            = target;
    s.kind              = kind;
    s.iter_upper        = iter_upper;
    s.iter_hops         = iter_hops;
    s.pending           = std::move(initial_pending);
    s.cursor_pos        = static_cast<int>(s.pending.size());
    s.selection_anchor  = -1;
    s.refusal.clear();
    s.refusals          = 0;
}

KeyClass classify_key(GuiKey key, GuiInputState mods) {
    // THE EDITOR'S OWN KEYS ARE ITS SESSION'S TWO (architect 2026-11-29, the
    // port to real Material 3 components): the chrome's field owns the typing
    // and hands its text whole (the EditorCommit / EditorKey commands,
    // input_ui_commands.cpp, through replace_selection), so the keys that
    // reach an editor are bare Return, the commit, and bare Escape, the
    // cancel. The pass key, UP, DOWN and Tab are NOT this module's (architect
    // 2026-11-20 / 21: they rewrite the marker lane editor's whole text, its
    // own acts, handle_top_flag_editor_key; Tab the route's completion), so
    // they classify NotEditorKey and the keyboard-modal gate admits them on
    // its own terms. Session keys are BARE-EXACT (the strict-modifier rule):
    // a modified Escape / Return has no binding, so it must not cancel or
    // commit an edit.
    if ((key == GuiKeys::Escape || key == GuiKeys::Return) &&
        !mods.ctrl && !mods.shift && !mods.alt)
        return KeyClass::SessionKey;
    return KeyClass::NotEditorKey;
}

KeyAction handle_key(State& s, GuiKey key, GuiInputState mods) {
    if (!is_active(s)) return KeyAction::NotConsumed;
    // Membership gate: the classifier is the single truth of which keys the
    // editor owns.
    if (classify_key(key, mods) == KeyClass::NotEditorKey)
        return KeyAction::NotConsumed;
    return key == GuiKeys::Escape ? KeyAction::CancelRequested
                                  : KeyAction::CommitRequested;
}

} // namespace text_editor
