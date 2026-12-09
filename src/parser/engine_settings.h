#pragma once

// Dead include removed under grant (architect approval 2026-08-02).
#include <optional>
#include <string>

// Typed view of the engine-relevant settings keys. Promoted onto
// AppState as the live authoring store; carried by RenderRequest as the
// only engine-settings carrier. Member-default-initialized to the values
// format_default_settings_template emits. N is not
// a field here — it is the geometry constant in
// engine/engine_geometry.h (kN = 4096). bpm is provenance: free text,
// unvalidated, never read by the engine's DSP; like every engine-settings
// field it participates in the render fingerprint, so an edit makes the
// next render fresh.
//
// THE PIECE'S FOUR TYPED KEYS LEFT (architect approval 2026-12-09: "remove
// all the settings fields that I'm supposed to type in by hand ... the tablet
// should just use the folder name as the render output name"): `title`,
// `notes`, `url` and `cover` are no field here, no EngineField and no key of
// the schema; the final render is named by its project's folder
// (render_output_stem, render_output_naming.h), and the record of the keys'
// departure is at kCanonicalSettingsKeys, settings_file.cpp.
struct EngineSettings {
    double      scale                    = 1.0;
    std::string bpm;   // BPM render descriptor, e.g.
                       // "36 beats at 220 bpm from 00:32.008 to 00:46.562".
                       // Empty when no BPM render is the current baseline.
                       // Informational — never read by the engine; like every
                       // engine-settings field it participates in the render
                       // fingerprint, so an edit makes the next render fresh.
};

// Identifier for one field of EngineSettings. Stored on each
// EnginePassthrough entry of kSettingsOrder (settings_io.cpp) so the
// serializer can switch over the typed field at write time without a
// string-key lookup. Order is incidental — only the value is read.
// (Title, Notes, Url and Cover left with their keys, architect approval
// 2026-12-09.)
enum class EngineField {
    Scale,
    Bpm,
};

// True iff `key` is one of the canonical engine setting keys
// (scale, bpm).
bool is_canonical_engine_key(const std::string& key);

// Validate (key, value) per the canonical engine rules and assign to the
// corresponding EngineSettings field on success. On failure, leaves `out`
// untouched and fills `reason` with a short human constraint string
// (e.g. "must be a finite double within [0.5000, 2.0000]").
// Caller wraps with
// the surrounding "key 'X' has invalid value 'Y':" prefix. Its one caller is
// the whole-file schema reader (read_settings_file, through try_engine_key),
// load-fatal: no editor types an engine key since the piece's four typed
// keys left (architect approval 2026-12-09), `scale` and `bpm` being written
// by the BPM key and the loads alone.
//
// Returns false with reason "unknown engine key" if `key` is not in
// the canonical engine set — defensible against callers that didn't
// pre-gate on is_canonical_engine_key.
bool validate_engine_setting(const std::string& key,
                             const std::string& value,
                             EngineSettings& out,
                             std::string& reason);

// Current on-disk string form of `field`'s value in `es`, formatted exactly
// as the settings writer emits it (padded shortest round-trip form at min 4
// decimals for scale — value_format.h — verbatim for bpm).
// This is the single byte definition for engine
// field serialization: format_engine_setting_value below delegates to it,
// and every settings writer (write_settings_file,
// format_default_settings_template) reaches it through kSettingsOrder's
// typed EngineField rather than re-encoding fields itself.
std::string format_engine_field_value(const EngineSettings& es,
                                      EngineField field);

// Current on-disk string form of engine `key`'s value in `es`. Looks up
// `key`'s EngineField and delegates to format_engine_field_value. Returns
// std::nullopt if `key` is not a canonical engine key; the empty string is
// a valid result (an unset bpm). Inverse of validate_engine_setting; read by
// the settings page's recall, whose two engine rows, `scale` and `bpm`, are
// shown disabled.
std::optional<std::string> format_engine_setting_value(
    const EngineSettings& es, const std::string& key);
