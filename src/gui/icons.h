#pragma once

// THE KEYS' DRAWINGS, BY NAME (architect 2026-11-29, the port to real
// Material 3 components): an Icon names the drawing a roster key wears —
// which the KEYS section publishes by its name (ui_snapshot.cpp's
// write_keys, kIconNames below) and the Material chrome maps to its own
// drawable (UiKeys.java's Icons table; tools/icons/material_symbols.txt the
// mapping's record). NOTHING IS DRAWN HERE: the names are the contract's
// vocabulary, and which key wears which is the roster's
// (redesign_button_icon, app_state.h — a stateful key's drawing the act its
// next press runs).

#include <iterator>

namespace icons {

// THE NAMES: ONE LIST, spelled once, from which the enumerators and their
// published names are both made (Icon and kIconNames below), so the two
// cannot part.
#define WARPTEMPO_ICONS(X)                                        \
    X(DocumentOpen) X(DocumentSave) X(VcsPull)                           \
    X(NetworkConnect) X(VcsCommit) X(EditUndo) X(EditRedo)               \
    X(MediaRecord) X(DialogCancel) X(EditCopy) X(EditPaste) X(ZoomIn)    \
    X(ZoomOut) X(ZoomFitBest) X(ZoomPrevious) X(ZoomInY) X(GoJump)                  \
    X(TimelineUseZoneOn) X(EditCut) X(Bookmarks) X(MusicNote16th)       \
    X(Mathmode)                                                          \
    X(Merge) X(AudioHeadphones) X(Lock) X(SettingsConfigure)             \
    X(HelpWhatsthis) X(BluetoothPaired) X(ViewMediaLyrics)               \
    X(ShallowHistory)                                                    \
    X(DeepHistory) X(BlackSum) X(DocumentRevert)                         \
    X(DialogOkApply) X(ViewMediaTrack)                                   \
    X(ViewMediaVisualization) X(Speedometer) X(ChronometerStart)         \
    X(MediaPlaybackStart) X(MediaPlaybackStop) X(MediaPlaybackPause)     \
    X(MediaSkipBackward) X(MediaSkipForward) X(MediaSeekBackward)        \
    X(MediaSeekForward) X(ListAdd) X(ListRemove)                         \
    X(ViewHidden) X(InsertLink) X(Link)                                  \
    X(GoJumpDeclaration) X(DocumentEdit) X(EditSelect)                   \
    X(TransformMoveVertical) X(GoDown) X(GoUp) X(BboxPrev) X(BboxNext)   \
    X(TabA) X(TabB) X(ZoomOriginal) X(GoPrevious) X(GoNext)              \
    X(GoPreviousViewPage) X(GoNextViewPage)                              \
    X(EditReset) X(ZoneIn) X(ZoneOut)

// The drawings, one per name.
enum class Icon {
#define WARPTEMPO_ICON_ENUM(name) name,
    WARPTEMPO_ICONS(WARPTEMPO_ICON_ENUM)
#undef WARPTEMPO_ICON_ENUM
};

// The list's size.
#define WARPTEMPO_ICON_ONE(name) +1
inline constexpr int kIconCount = 0 WARPTEMPO_ICONS(WARPTEMPO_ICON_ONE);
#undef WARPTEMPO_ICON_ONE

// THE PUBLISHED NAMES, the enumerators spelled in enum order.
inline constexpr const char* kIconNames[] = {
#define WARPTEMPO_ICON_NAME(name) #name,
    WARPTEMPO_ICONS(WARPTEMPO_ICON_NAME)
#undef WARPTEMPO_ICON_NAME
};
static_assert(std::size(kIconNames) == kIconCount);

} // namespace icons
