#pragma once

#include "gui_input.h"
#include "phaseresetmarkers.h"  // kIterHopMax — the hop cap's bound, taken
                                // from its one owner rather than re-spelled
#include "value_format.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// Generic in-place text editor for a small constrained vocabulary, used
// by the top-flag editor. State is a POD-ish struct so callers can
// keep it inline on AppState. Validation, commit semantics, and visual
// rendering are the caller's concerns; this module only handles the
// mutation of `pending` + cursor state. THE FIELD IS THE MATERIAL CHROME'S
// (architect 2026-11-29: EditorSurface.java, the system keyboard): it owns
// the typing, the caret and the selection, and each command that reads the
// text brings it whole through the one incoming filter (replace_selection;
// GuiInputHandler::on_ui_command's editor doors), the keys of this module's
// keymap below arriving from those doors alone (Return and Escape).
//
// Reuse: the several editor surfaces supply different
// validators and writers but reuse this state shape and key routing.
//
// THE TEXT IS UTF-8 (architect 2026-08-02). `pending` holds any well-formed UTF-8 the filter admits, and the free-text settings fields round-trip it; the STRUCTURAL
// grammars this editor feeds (labels, numeric spellings, settings keys) stay
// ASCII, but that is their validators' business at commit and not this
// module's. Three properties make it work:
//
//   - INDICES STAY BYTE INDICES. `pending` and the selection address by
//     byte (the chrome converts them into its field's indices once,
//     ui_snapshot.cpp's EDITOR section), so there is exactly one coordinate
//     on this side.
//   - EVERY STEP MOVES A WHOLE CODEPOINT. Every caret and selection seat
//     lands on a codepoint boundary, so `cursor_pos` and `selection_anchor`
//     are boundaries by construction and no operation can split a
//     character.
//   - A REFUSED COMMIT LEAVES THE FIELD AS IT STANDS (architect 2026-11-27:
//     "Follow GTK."): the text, the caret and the selection untouched, the
//     refusing owner's sentence its whole visible statement, on the field's
//     own error line (State::refusal; the road is the editor door's,
//     GuiInputHandler::on_ui_command; every editor the one-field dialog,
//     architect 2026-12-03).
//   - GRAPHEME CLUSTERS ARE OUT OF SCOPE, deliberately and in the same class as
//     the no-bidi and no-font-fallback exclusions: a combining mark is its own
//     codepoint, so it carets and deletes separately from the base character it
//     sits on. Accepted — the free-text fields are labels, names and paths,
//     not a text processor.
//
// The field's own drawing is the system's (EditorSurface.java). The committed
// text the canvas draws (a flag's label) goes through the canvas's face: an
// uncovered glyph draws .notdef (no fallback), and shaping is
// single-direction LTR.

namespace text_editor {

// EVERY CAP BELOW IS IN BYTES — `pending.size()`, which is what every cap test
// reads. With UTF-8 admitted a multi-byte character spends the bytes it costs,
// so a field's cap is a storage bound rather than a character count. The names
// say Chars; nothing measures characters anywhere in this module.
//
// EVERY CAP IS ITS GRAMMAR'S WIDEST SPELLING (architect 2026-09-05): a field
// whose cap is wider than what it can legally commit advertises longer typing
// than it allows, which is the truthfulness defect the roster answers. THREE
// CAPS ARE TIGHT BOUNDS and each derives its own — the flag payload, the
// iteration bound, and the BPM form's three fields (architect 2026-10-29;
// the beats field admits no leading zeros, so it has a widest spelling like
// every other field of that grammar). THE SETTINGS VALUE AND THE TRIM
// PRESET'S NAME ARE POLICY CEILINGS and say so where they stand: FREE TEXT,
// with no widest spelling to be tight against.
//
// Maximum bytes allowed in `pending`, and it belongs to the FLAG PAYLOAD
// editor alone: every other Kind names its own cap below, so this default is
// what FlagPayload reads and nothing else does.
//
// THE DERIVATION. The commit runs `parse_single_canonical_line` — the very
// parse the load runs (warpmarkers_parse.cpp owns the grammar) — so the
// widest committable payload is the widest LOADABLE one. The forms are
// `pass`, `x.yz`, `pass:x.yz`, `N.NN`, `N.NN*SCALE`, `N.NN:x.yz` and
// `N.NN*SCALE:x.yz`, each numeric form optionally carrying a DEVIATION CHAIN
// after its base, so the widest is BASE + CHAIN + `*` + SCALE + `:` + LABEL:
//   BASE    4 bytes — `4.00`. parse_tempo_cents pins exactly the N.NN
//           spelling and the bracket pins the integer part to one digit at
//           kTempoMaxCents; the assert below keeps that honest across a
//           bracket retune.
//   CHAIN  80 bytes — kMaxTempoDeviationTerms terms at FIVE each
//           (architect approval 2026-09-18, the cap raised to sixteen terms
//           2026-09-19). A term is a mandatory sign and the same N.NN
//           magnitude (parse_deviation_cents, value_format.h), whose integer
//           part is pinned to one digit by the term's own wall
//           ±kIterDeltaMaxCents — the second assert below keeps THAT honest.
//           The bound is attained: sixteen terms all spelled `-4.00` is a
//           legal chain whenever the base leaves room for the total to stay
//           in bracket, and the cap must admit the typing even where the
//           WALLS will then refuse the value, since a cap narrower than the
//           grammar hides the field's own refusal behind a full-field card.
//   SCALE  18 bytes, and this is the term that had to be ANSWERED rather
//           than assumed, the scale being a full double. THE READER IS NOT
//           FREE: parse_positive_value's last arm refuses any spelling that
//           is not the WRITER'S (`format_value_double(v, 4) != s`), and
//           parse_value_double refuses every alphabetic byte before it. So
//           no exponent form, no `01.5000`, and no long digit string that
//           canonicalizes shorter — `1.000000000000000000001` parses and is
//           then refused for not being its own canonical spelling. What is
//           left is exactly the shortest round-trip spelling of a double
//           inside [kScaleMin, kScaleMax] padded to four decimals: one
//           integer digit, the point, and at most SIXTEEN fraction digits —
//           sixteen because the bracket's own ulp is at least 2^-53, wider
//           than 1e-16, so a sixteen-decimal value always sits inside a
//           double's rounding interval there. The bound is attained, at
//           `0.5000000000000001`.
//   LABEL   4 bytes exactly (is_valid_label_format: a lowercase letter, the
//           dot, two lowercase alphanumerics).
// 4 + 80 + 1 + 18 + 1 + 4 = 108, spelled whole:
// `4.00-4.00-4.00-4.00-4.00-4.00-4.00-4.00-4.00-4.00-4.00-4.00-4.00-4.00-4.00-4.00-4.00*0.5000000000000001:a.aa`
// (the base and then SIXTEEN terms — seventeen `4.00` runs in all).
// A TIGHT BOUND, not a policy cap.
//
// An operation that would grow the pending past this cap refuses atomically
// (the whole edit lands or the buffer is untouched);
// shrinking and non-growing edits are always accepted. THAT SHRINK LATITUDE
// IS NEVER EXERCISED HERE, and the roster's honest home for it is the
// settings value (kMaxPendingCharsSettings below), whose free text does load
// wider from disk than the editor will grow: this field's seed is composed
// from the store (flag_text, flag_editor.cpp) and the store's every road —
// the load, the history walk, the load in place — comes through the strict
// canonical-line parser that this cap is derived from, so no over-cap
// payload can reach the editor at all.
static_assert(kTempoMaxCents < 1000,
              "a tempo's integer part fits one digit, as kMaxPendingChars's "
              "derivation assumes");
static_assert(kIterDeltaMaxCents < 1000,
              "a deviation term's integer part fits one digit, as "
              "kMaxPendingChars's derivation assumes");
constexpr int kMaxPendingChars = 108;
// The ITERATION BOUND editor (a double tap, or Enter — EDIT on glass — on
// one of the two bound cells a flag grows in iteration mode, the addressed
// cell). ITS GRAMMAR IS FIXED-WIDTH: a sign,
// one integer digit, the point, two decimals (format_signed_delta_cents,
// warpmarkers.h — the sign is the cells' whole syntax). The integer digit is
// single because the walls the commit and the arrows' step share — the tempo
// window, [kTempoMinCents − base, kTempoMaxCents − base] — hold every bound
// inside kTempoMaxCents - kTempoMinCents, i.e. 3.75. So `-3.75` is the widest token
// the field can commit and FIVE BYTES is the cap, a tight bound rather than a
// policy one; the assert keeps the derivation honest across a bracket retune.
// THE CAP AND THE JUDGE AGREE EXACTLY: the commit's reader
// (parse_signed_2dp_cents, flag_editor.cpp) owns that grammar and takes those
// five bytes and nothing else — no surrounding whitespace, no leading zero,
// no second integer digit — so the cap advertises exactly the spellings the
// commit accepts, and a pending arriving by any other road is judged the same.
// (The sixth character is refused by the chrome's field itself, which takes
// no character past this cap: pending_cap below, EditorSurface's
// seatLengthLimit.)
static_assert(kTempoMaxCents - kTempoMinCents < 1000,
              "an iteration bound's integer part fits one digit, so five "
              "bytes hold its widest spelling");
constexpr int kMaxPendingCharsIterBound = 5;
// THE SAME KIND ON THE PHASE-RESET COLUMN (2026-09-09), whose bracket is a
// count of LATTICE HOPS rather than a tempo delta: its grammar is EXACTLY a
// sign and one digit (format_signed_hops, warpmarkers.h), because a bound is
// capped at kIterHopMax — the architect's single digit, "past nine it is no
// longer the phase reset it was". So TWO BYTES is this grammar's widest
// spelling and its cap, a tight bound like its sibling's, and the assert keeps
// the derivation honest if the digit ever stops being one. THE CAP AND THE
// JUDGE AGREE EXACTLY here too: the commit's reader (parse_signed_hops,
// flag_editor.cpp) takes those two bytes and nothing else — no whitespace, no
// bare digit, no double sign — so the cap advertises exactly the spellings the
// commit accepts. WHICH OF THE TWO CAPS A SESSION SPENDS is State::iter_hops
// below: ONE Kind serves both columns, and this module cannot see the app to
// ask which column is live.
static_assert(kIterHopMax < 10,
              "a hop bound's magnitude fits one digit, so two bytes hold its "
              "widest spelling");
constexpr int kMaxPendingCharsIterHop = 2;
// THE BPM FORM'S FIELDS (architect 2026-10-29), ONE CAP PER FIELD, the
// session's `target` naming the field (GuiBpmField, warpmarkers.h — the
// field's name and its reader there are the grammar's one owner). THE BUFFER
// IS THE FIELD'S VALUE ALONE (architect 2026-11-19: "I agree with
// your recommendation" — the line editor shows the value under the field's
// label), the name the row's own and never typed, so each cap
// is its value's widest spelling:
//   BEATS  4 bytes, a positive integer with no leading zeros, capped at
//          kBpmBeatsMax — so `9999` is the widest there is.
//   LOW / HIGH  18 bytes each. Each is pinned by an equality test to the bpm
//          writer's own spelling (format_value_double at 0 decimals, i.e.
//          to_chars' shortest round-trip form) inside [kBpmMin, kBpmMax] =
//          [10, 400]. A shortest round-trip double never needs more than
//          SEVENTEEN significant digits, and in that bracket every digit of
//          the fixed spelling is significant (the leading integer digit is
//          non-zero, and there are two or three of them), so the spelling is
//          at most seventeen digits plus the point; to_chars picks the
//          scientific form only where it is SHORTER, so 18 bounds both. The
//          bound is attained, at `10.000000000000002` — the double one ulp
//          above 10, whose rounding interval (half an ulp, 2^-50 wide) holds
//          no sixteen-digit decimal.
// So 4, 18 and 18, each attained.
// PER FIELD AND NOT THE WIDEST OF THE THREE because each session edits one
// field whose spellings are known: a shared 18 would let a beats value grow
// fourteen bytes past anything its commit admits, the advertised-typing
// defect this module's head rules out.
static_assert(kBpmBeatsMax < 10000,
              "a beats count fits four digits, the BEATS field's cap");
static_assert(kBpmMin >= 1.0 && kBpmMax < 1000.0,
              "a bpm bound has at most three integer digits, the LOW / HIGH "
              "cap's derivation");
constexpr int kMaxPendingCharsBpmField[3] = {
    4,    // 9999
    18,   // 10.000000000000002
    18,   // 10.000000000000002
};
// Settings prompt. A POLICY CEILING — free text has no widest spelling to be
// tight against. Sized generously for the free-text keys the editor types,
// a repository, a path. The scalar keys are still
// bounded by their commit-time validators, not by this cap. THE CAP BOUNDS
// THE VALUE ALONE, the entry holding no key (architect 2026-11-19: "One,
// agree."): 1024 bytes of value, never 1024 less a key and `=`.
// No file reader caps a value's length, so a wider on-disk value still
// loads, shows on the settings page's row and persists unchanged; the
// editor's prefill of it, a growth past the cap through the one incoming
// filter, is refused silently (the recall's rule, GuiSettingsEditor::open)
// and the entry opens empty.
constexpr int kMaxPendingCharsSettings = 1024;
// THE TRIM PRESET'S NAME (architect 2026-10-28 night). A POLICY CEILING like
// the settings value's — a name is free text with no widest spelling — sized
// for a few words in any script: 128 bytes. The name grammar's reader asks
// the same filter and so the same cap (trim_preset_name_refusal,
// trim_presets_file.h), so a name the file holds is a name this editor could
// have committed.
constexpr int kMaxPendingCharsTrimPresetName = 128;
// A DROPPED FILE'S NEW PROJECT'S NAME (architect 2026-12-08). A POLICY
// CEILING, the trim preset's own number for the trim preset's reason — a
// name is free text with no widest spelling — and one that keeps every name
// the project's name composes under the storage's own bound on a name:
// the folder `<name>` and `<name>.wav`, the source's name where the offered
// file brought none the folder can take (dropped_source_file_name,
// file_drop.h), and the final render the folder names in the archive
// (render_output_stem, src/parser/render_output_naming.h; architect
// approval 2026-12-09), `<name>.wav` through its staging `.tmp` and its
// fingerprint `<name>.fingerprint` through its own, the longest the name
// plus 16 — all far inside the 255 bytes a file name may
// take. The folder's own creation asks the storage the rest at the commit
// (GuiInputHandler::commit_drop_name). A PROJECT'S NEW NAME ON THE PROJECTS
// PAGE (Kind::ProjectRename, architect 2026-12-09) takes the same cap for
// the same names, its commit asking the storage by the rename itself or by
// the drop's probe (GuiInputHandler::commit_project_rename).
constexpr int kMaxPendingCharsProjectName = 128;

// Vocabulary the editor holds. Different call sites edit different payload
// shapes; the kind selects only the length cap (replace_selection admits any
// well-formed text and defers grammar to the commit-time validator). The flag editor uses FlagPayload (the plain
// canonical payload — tempo, scale, labels, never a bracket); the BPM
// form's line editor uses BpmField (the value of one of the form's three
// fields); the settings-prompt editor uses SettingsAssignment (the value of
// the settings page row's key, the value alone, architect 2026-11-19:
// "One, agree."; the key the open's, never typed); the trim preset's name
// editor uses TrimPresetName (free
// text, the name); and the ITERATION BOUND editor uses IterBound (the text of one of the two
// bound cells a flag grows in iteration mode — which of the two is
// State::iter_upper below — judged at its commit against the bracket's walls).
// ONE KIND, TWO GRAMMARS (2026-09-09): a warp marker's cell holds a signed
// TWO-DECIMAL CENT bound and a phase reset's a signed WHOLE HOP, and
// State::iter_hops says which — one kind because the two are the same surface,
// the same open, the same modal contract and the same commit route, differing
// only in what the bytes mean, exactly as the side bit differs in which bound
// they name. THERE ARE SEVEN KINDS AND FIVE OF THEM ARE
// THE LINE EDITORS, "the dialog editors" in the names
// (SettingsAssignment, TrimPresetName, BpmField, ProjectName,
// ProjectRename), ALL FIVE
// ON THE SETTINGS EDITOR'S BUFFER (AppState::settings_editor; architect
// 2026-10-29); the two top-strip kinds (FlagPayload,
// IterBound) share the flag editor's State, the marker lane's.
// ProjectName (architect 2026-12-08) is A DROPPED FILE'S NEW PROJECT'S NAME
// (file_drop.h's head), opened by the drop's take-up over the main page or
// the `h` view, never from a list (GuiInputHandler::open_drop_name_editor):
// THE FIELD OPENS EMPTY, nothing prefilled from the file's name (architect
// 2026-12-08: "the file names have numbers at the beginning, like a track
// number ... Better just leave everything blank"), and reopens holding the
// text as typed only where the Replace question's Cancel returns to it; its
// commit the drop's (GuiInputHandler::commit_drop_name), its cancel the
// drop's end, and its close returns to no list.
// ProjectRename (architect 2026-12-09: "yes, build rename, similar to
// presets rename") is A PROJECT'S NEW NAME, the projects page's Rename
// (GuiInputHandler::projects_rename, one open, open_project_rename_editor):
// opened over the page, holding the lit row's name selected whole, its
// commit the rename's (GuiInputHandler::commit_project_rename), its close
// returning to the page. A KIND OF ITS OWN BESIDE ProjectName, sharing its
// cap (kMaxPendingCharsProjectName) and its label, because the two differ
// in what opened them and what they return to, and the chrome must tell
// them apart (the EDITOR section's `which`: the projects page stands under
// the rename's dialog, PickerSettingsSurface.java, while the drop's stands
// over no list).
// BpmField (architect 2026-10-29) is THE BPM FORM'S LINE EDITOR, a row's tap
// on the form (GuiInputHandler::bpm_form_commit): opened prefilled with the
// row's value (architect 2026-11-19), `target` the field
// (GuiBpmField, warpmarkers.h), its commit
// the field's (GuiFlagEditor::commit_bpm_field), its close returning to the
// form. TrimPresetName (architect
// 2026-10-28 night) is THE TRIM PRESET'S NAME EDITOR, the trim presets list's
// Save As (GuiInputHandler::trim_presets_save_as, which Save's press on an
// empty list runs too) and Rename (trim_presets_rename, architect
// 2026-11-25), one open (open_trim_preset_name_editor): it rides the settings
// editor's State (AppState::settings_editor, the line editor's one
// buffer), the settings editor's shape — the chrome's line editor, its
// commit and its cancel — opened empty under Save As and
// holding the preset's name under Rename, its commit the
// name's (trim_preset_name_refusal, trim_presets_file.h). IterBound
// (2026-09-05) is every bound cell's own editor, the cell a mini flag. The
// `h` view's load and Open Project type nothing (architect 2026-08-28:
// "we're not allowing free-form typing there"): each is the FIELD-LESS
// PICKER over the folder overlay (AppState::Picker, app_state.h),
// which is a modal owner and not an editor. THIS ENUM IS THE AUTHORITATIVE
// LIST of the editors, and EVERY ONE IS A MODAL (2026-10-25): the
// modality predicate (GuiInputHandler::keyboard_modal_editor_active) reads
// AppState::text_editor_session, which covers all seven kinds;
// AppState::dialog_editor_session names the five LINE kinds
// (SettingsAssignment, TrimPresetName, BpmField, ProjectName and
// ProjectRename, all on the settings editor's buffer) for the questions
// only the value sub-page has.
enum class Kind {
    FlagPayload,
    SettingsAssignment,
    IterBound,
    TrimPresetName,
    BpmField,
    ProjectName,
    ProjectRename,
};

// THE MODAL SESSION ID SOURCE — one monotonic counter for the whole program,
// handing out an id that names exactly ONE raise of exactly ONE modal surface
// for the life of the process (it starts at 1, so 0 is reliably "no session").
//
// IT IS HOMED HERE because the text editors are the most numerous of the
// product's modal surfaces and `enter` below is their one activation route,
// which is what makes the stamping STRUCTURAL rather than disciplinary: no
// opener can forget to take an id, and each new dialog editor has inherited
// the identity for free, not touching this counter.
// THE SURFACES THAT ARE NOT EDITORS take their ids from this same counter at
// their own one raise route each: the PROMPT (PromptState::present,
// app_state.h), the RENDER PLAYER (GuiRenderPlayer::open), the PICKER's
// openers (input_key_dispatch.cpp), the PROGRESS PAGE (its open,
// input_render_dispatch.cpp) and the SCORE VIEWER (GuiScoreViewer::open);
// and so do a listing (AppState::FolderOverlay::listing) and the notices'
// epoch (ui_snapshot_begin_project).
// So the ids never collide across the classes and one integer compare answers
// "is the surface this command was sent from the one that stands now" (the
// rule at ui_command.h's head; the doors in input_ui_commands.cpp).
//
// THE COUNTER IS THE PROCESS'S, NOT A PROJECT'S: it is a function-local static
// that lives for the life of the process and only ever grows, so ids never
// repeat across the reopens gui_main's loop runs (main.cpp) — a command sent
// under one project's session can never be mistaken for a surface raised
// under the next.
uint64_t next_session_id();

// State for a single editable rect.
struct State {
    // Identifier of the entity being edited. -1 means "not editing".
    // The caller decides what this means (a marker index for the flag
    // editor; 0 for the settings value and the trim preset's name; the field,
    // GuiBpmField's value, for a BpmField session, whose byte cap reads it —
    // kMaxPendingCharsBpmField).
    int target = -1;

    // THIS EDITING SESSION'S ID, taken from next_session_id() above at every
    // `enter` and never rewritten while the session stands (deactivate leaves
    // it alone — `target` is what says "not editing", and a dead session's id
    // must not be reusable). Both buffers' ids are the EDITOR section's
    // `session` (ui_snapshot.cpp's write_editor), which every editor command
    // carries and its door compares (input_ui_commands.cpp).
    uint64_t session = 0;

    // Vocabulary discriminator. The caller sets this in `enter()` and
    // the keystroke handler routes printable detection accordingly.
    Kind kind = Kind::FlagPayload;

    // WHICH BOUND AN IterBound SESSION EDITS: false the lower cell, true the
    // upper. A property of the session beside `target`, set at `enter()` and
    // meaningless on every other kind (the flag editor derives the cell from
    // it through iter_bound_editor_side, app_state.h, so no reader spells
    // the bool's meaning twice).
    bool iter_upper = false;

    // WHICH GRAMMAR AN IterBound SESSION SPEAKS: false the warp column's
    // signed two-decimal cent bound, true the phase-reset column's signed
    // whole hop. Set at `enter()` beside the side bit and meaningless on every
    // other kind. IT EXISTS FOR THIS MODULE ALONE, which selects the byte cap
    // and cannot see AppState to ask which column is live — every other reader
    // (the open, the commit, the painter) reads app.active_markers_view
    // directly, because the view CANNOT
    // MOVE under an open session and so no session needs a stored column.
    bool iter_hops = false;

    // Editable text — the whole of what the editor holds and the whole of what
    // the EDITOR section publishes. A surface whose value has uneditable
    // neighbours (the marker's position and disabled bit for the flag
    // payload) leaves them to the marker's own fields; this buffer never
    // carries them.
    std::string pending;

    // Byte index into `pending`, always on a UTF-8 CODEPOINT BOUNDARY (the
    // invariant and the routes that maintain it are at the head of this file).
    // Clamped to [0, pending.size()].
    int cursor_pos = 0;

    // -1 means no selection. When >= 0, the selected range is
    // [min(selection_anchor, cursor_pos), max(...)). Set by a shifted LEFT /
    // RIGHT (the anchor where the caret stood, the free end cursor_pos);
    // cleared by an unshifted LEFT / RIGHT, any printable insertion, any
    // backspace, and by enter/deactivate. A refused
    // commit leaves it as it stands.
    int selection_anchor = -1;

    // THE FIELD'S ERROR LINE (architect 2026-12-01: "we follow the spec
    // unless there's a reason to discuss it"; Material's TextInputLayout.
    // setError): the sentence of the last commit refused while a one-field
    // dialog editor stood, and the count of such refusals in this session,
    // which makes the same sentence twice in a row cross to the chrome
    // twice. Both are written by the editor door alone, which decides the
    // refusal's road (GuiInputHandler::on_ui_command's editor arm); the text
    // ends at the session's next act and with the session (enter and
    // deactivate reset both). Published at the EDITOR section's end
    // (ui_snapshot.cpp's write_editor).
    std::string refusal;
    uint32_t    refusals = 0;
};

inline bool is_active(const State& s) { return s.target >= 0; }

inline bool has_selection(const State& s) {
    return s.selection_anchor >= 0 &&
           s.selection_anchor != s.cursor_pos;
}
inline int selection_start(const State& s) {
    if (!has_selection(s)) return 0;
    return std::min(s.selection_anchor, s.cursor_pos);
}
inline int selection_end(const State& s) {
    if (!has_selection(s)) return 0;
    return std::max(s.selection_anchor, s.cursor_pos);
}

// Reset `s` so `is_active` returns false.
void deactivate(State& s);

// Begin editing `target` with the given seed pending.
// Cursor lands at end of pending, nothing selected; every editor's open then
// selects its prefill whole (select_whole_text). `kind` selects the vocabulary the
// keystroke handler will accept while this editor is active; `iter_upper`
// names the bound an IterBound session edits and `iter_hops` its grammar (the
// phase-reset column's whole hops rather than the warp column's cents), and
// both are ignored by every other kind.
void enter(State& s, int target,
           std::string initial_pending,
           Kind kind = Kind::FlagPayload,
           bool iter_upper = false,
           bool iter_hops = false);

// AN EDITOR OPENS WITH ITS WHOLE TEXT SELECTED, THE CARET AT ITS END
// (architect 2026-11-27, "Agree"): the first keystroke replaces the text
// and a caret move collapses the selection — the chrome's field takes the
// selection from the EDITOR section (EditorSurface.java). An EMPTY text
// selects nothing (the caret at
// 0, no anchor), so has_selection stays false. THE OPENS' ONE STEP, called
// once the prefill stands: the flag editor's and a bound's
// (enter_top_flag_edit, enter_iter_bound_edit), a settings value's
// (GuiSettingsEditor::open), a trim preset's Rename and Save As
// (open_trim_preset_name_editor; Save As's field is empty) and the BPM
// form's field (bpm_form_commit).
void select_whole_text(State& s);

// Apply a key event to the editor: bare Return asks the caller to
// validate-and-commit, bare Escape to discard; every other key is
// NotConsumed (classify_key below, the one owner of the membership).
// Keys are platform-neutral GuiKey values (gui_input.h).
enum class KeyAction {
    NotConsumed,
    CommitRequested,
    CancelRequested,
};

// The editor's key-classification owner: the single truth of which keys the
// editor consumes. Side-effect-free (no State). Two consumers share it:
// handle_key gates membership on it, and modal_editor_key_blocked admits
// exactly the non-NotEditorKey set.
enum class KeyClass {
    NotEditorKey,   // not the editor's — the keyboard-modal gate drops it
    SessionKey,     // BARE Escape, Return — end the session
};
KeyClass classify_key(GuiKey key, GuiInputState mods);

KeyAction handle_key(State& s, GuiKey key, GuiInputState mods);

// replace_selection is THE ONE INCOMING-TEXT FILTER and THE ONE OWNER OF THE
// PER-KIND BYTE CAP — every route that grows a pending buffer comes through
// it: THE CHROME'S FIELD, whose text every editor commit brings whole (the
// editor doors, input_ui_commands.cpp); the opens' prefills (a settings
// value's recall, settings_editor.cpp; a trim preset's
// Rename and the BPM form's field, input_key_dispatch.cpp); EDIT's hold, the
// text clipboard pasted onto the selection's flag lines
// (GuiFlagEditor::paste_payload_onto_selection); and the trim preset name
// grammar's reader, which asks
// the same filter of a name on disk (trim_preset_name_refusal). Its
// acceptance rule:
//   - PRINTABLE ASCII (0x20..0x7e) passes.
//   - WELL-FORMED MULTI-BYTE UTF-8 passes verbatim — the sequence's length
//     matches its lead byte, every continuation byte is one, and the decoded
//     value is neither overlong, a surrogate, nor past U+10FFFF.
//   - Everything else is DROPPED byte by byte: ASCII control characters
//     (0x00..0x1f, including newlines and tabs, plus DEL) and any malformed
//     byte. A malformed byte costs itself and nothing after it — the scan
//     resumes at the next byte, so the good text around it survives.
// It then atomically either replaces the selection with the FULL filtered text
// or, when that would grow the pending past the field's per-Kind byte cap,
// refuses the whole operation (buffer and selection untouched). An empty string
// is an always-accepted shrink that simply deletes the selection.
//
// IT ANSWERS FALSE ON EXACTLY THAT REFUSAL (architect 2026-08-30, the
// strictness ruling; true on every applied path, the empty-insert shrink
// included) so the caller can say WHY nothing was inserted — the card is
// raised by its caller (the editor commands' door, input_ui_commands.cpp, and
// EDIT's hold), this module having no notifications of its own.
bool replace_selection(State& s, const std::string& raw);

// THE STANDING SESSION'S BYTE CAP, the per-Kind ladder over the caps above
// (the BPM field's by `target`, the bound's by `iter_hops`): the one statement
// replace_selection refuses by, and the one the EDITOR section publishes for
// the chrome's field (write_editor, ui_snapshot.cpp; architect 2026-11-30).
int pending_cap(const State& s);

} // namespace text_editor
