#pragma once
// THE SNAPSHOT, ITS FIRST SLICE (architect 2026-11-29, the port to real
// Material 3 components; Package 0, the spike): the C++ state the Material
// chrome shows, carried up to MainActivity.publish(int section, byte[] data)
// (GuiPlatform::publish_ui; the JNI contract's one statement is at the head
// of android_bridge_glue.cpp), and the chrome's key taps carried back down.
//
// THREE SECTIONS, each a little-endian byte block (ints, length-prefixed
// UTF-8 bytes — bytes, never a jstring, the rule recorded at
// MainActivity.clipboardGet), each PUBLISHED ALONE AND ONLY WHEN ITS BYTES
// DIFFER from the last published copy. THE BYTE LAYOUTS ARE STATED AT THEIR
// WRITERS (ui_snapshot.cpp: write_keys, write_title, write_notice), the Java
// reader's contract.
//
// THE SPIKE'S SIX KEYS, by index — the order of the KEYS section and the
// `index` of nativeKeyTap; their roster members and chords are
// ui_snapshot.cpp's kSpikeKeys:
//   0 Play / Stop   1 Undo   2 Redo   3 Follow   4 Zoom In   5 Zoom Out

#include <cstdint>

class GuiPlatform;
struct AppState;

// The section numbers (publish's `section`).
inline constexpr int32_t kUiSectionKeys   = 1;
inline constexpr int32_t kUiSectionTitle  = 2;
inline constexpr int32_t kUiSectionNotice = 3;

inline constexpr int kUiSpikeKeyCount = 6;

// THE PUBLISH, one call from the tick (main.cpp), after the face comparator
// and its tooltip compares: each section built from AppState and sent only
// where its bytes changed. Loop thread only.
void ui_snapshot_publish(GuiPlatform& gui, const AppState& app);

// THE KEY TAP'S DOOR (nativeKeyTap, drained on the loop thread in the
// ordered queue): the key's chord through GuiPlatform::synthesize_key, press
// then release, under the two refusals stated at the definition. An index
// outside the six is dropped.
void ui_snapshot_key_tap(GuiPlatform& gui, int index);
