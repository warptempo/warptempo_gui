#include "engine_settings.h"

#include "value_format.h"

#include <string>

namespace {

// The canonical engine key set, each paired with the typed EngineField it
// maps to. Order is irrelevant — only membership and the key<->field
// association matter. Shared by is_canonical_engine_key (membership) and
// format_engine_setting_value (key-to-field lookup ahead of delegating to
// format_engine_field_value). (`title`, `notes`, `url` and `cover` left the
// set, architect approval 2026-12-09; the record is at
// kCanonicalSettingsKeys, settings_file.cpp.)
struct EngineKeyEntry {
    const char* key;
    EngineField field;
};

constexpr EngineKeyEntry kEngineKeys[] = {
    { "scale",         EngineField::Scale },
    { "bpm",           EngineField::Bpm },
};

} // namespace

bool is_canonical_engine_key(const std::string& key) {
    for (const auto& entry : kEngineKeys) {
        if (key == entry.key) return true;
    }
    return false;
}

bool validate_engine_setting(const std::string& key,
                             const std::string& value,
                             EngineSettings& out,
                             std::string& reason) {
    if (key == "scale") {
        // Full positive double, the same rule as a marker scale value
        // (parse_value_double strictness plus a > 0 refusal), bounded by
        // the scale bracket (value_format.h: [kScaleMin, kScaleMax]), then
        // pinned to ONE canonical spelling: the accepted spelling IS the
        // writer's spelling (format_value_double, min 4 decimals), so "2"
        // refuses and "2.0000" loads. A malformed .settings aborts the load.
        double v;
        if (!parse_value_double(value, v) || !(v > 0.0) ||
            v < kScaleMin || v > kScaleMax ||
            format_value_double(v, 4) != value) {
            reason = "must be a finite double within [" +
                     format_value_double(kScaleMin, 4) + ", " +
                     format_value_double(kScaleMax, 4) +
                     "] in canonical spelling";
            return false;
        }
        out.scale = v;
        return true;
    }
    if (key == "bpm") {
        // Free-text provenance descriptor on one line, taken verbatim. The
        // file boundary (scan_settings_file) is byte-exact, so a
        // product-written value has no surrounding whitespace. Empty is the
        // canonical unset form (`bpm=`).
        out.bpm = value;
        return true;
    }
    reason = "unknown engine key";
    return false;
}

std::string format_engine_field_value(const EngineSettings& es,
                                      EngineField field) {
    std::string out;
    switch (field) {
        case EngineField::Scale:
            // Scale-like value form: padded shortest round-trip, min 4
            // decimals — exactly the bytes the settings writer emits.
            out = format_value_double(es.scale, 4);
            break;
        case EngineField::Bpm:
            out = es.bpm;
            break;
    }
    return out;
}

std::optional<std::string> format_engine_setting_value(
        const EngineSettings& es, const std::string& key) {
    for (const auto& entry : kEngineKeys) {
        if (key == entry.key) return format_engine_field_value(es, entry.field);
    }
    return std::nullopt;
}
