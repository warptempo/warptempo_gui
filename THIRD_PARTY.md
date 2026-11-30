# Statically linked dependencies

Every library compiled INTO a binary of this project, with its licence. The repository distributes no binary: the
laptop builds the CLI (`CMakeLists.txt`), which links the distribution's fftw alone and is not listed here, and
cross-builds the APK's libraries into the gitignored `deps/prebuilt/` (`deps/`, each source tarball pinned by sha256
in `deps/common.sh`, provenance in `docs/engineering/android_notes.md` §6); the APK is installed on one tablet only.
The licence texts live in each pinned source; this file is the list. NO FONT IS PACKED INTO THE APK: the canvas's
text is drawn from the tablet's own system font files, asked of the system at start (`src/gui/gui_font.h`), as the
chrome's text is. The launcher icon's drawing is data, not code, and the one Papirus drawing in this repository or
the APK: `assets/icons/MusicNote16th.svg`, papirus-icon-theme's `Papirus/16x16/symbolic/actions/music-note-single-symbolic.svg`
(https://github.com/PapirusDevelopmentTeam/papirus-icon-theme, release 20260801; the source's sha256
`5d3b0f21a7313e430fdeb4995b071caa1cb3d9d234848df511359df983448be5`), recolored to `currentColor`, which
`apk/build_apk.sh` renders into the launcher's layers at every build; GPL-3.0, copyright the papirus-icon-theme
authors (its `AUTHORS`), the text in `assets/icons/LICENSE-GPL-3.txt` (the checkout's `LICENSE`, verbatim).

## The theme

The theme is NUMBERS. The app's tones are one compiled row, `kArcDarkTones` in `src/gui/gui_theme.h`, whose numbers
are read by hand from arc-theme (https://github.com/jnsh/arc-theme, commit 94ac8c7d; GPL-3.0) — its GTK 3 sass
(`common/gtk-3.0/sass/_colors.scss`, `_common.scss`), its compiled GTK 3 stylesheet's selectors and its xfwm4 assets
(`common/xfwm4/dark/assets.svg`), the Arc-Dark variant — each line's comment naming its source and, for a computed
tone, its arithmetic. No file of arc-theme is in this repository or the APK.

## The tablet's APK

| Library | Version | Licence |
|---|---|---|
| fftw (with fftw_threads) | 3.3.11 | GPL-2.0-or-later |
| FreeType | 2.14.3 | FTL OR GPL-2.0-or-later |
| HarfBuzz | 14.3.1 | MIT (HarfBuzz's "Old MIT" `COPYING`) |
| pixman | 0.46.4 | MIT |
| cairo | 1.18.4 | LGPL-2.1-only OR MPL-1.1 |
| OpenSSL (libcrypto) | 3.6.4 | Apache-2.0 |
| libssh2 | 1.11.1 | BSD-3-Clause |
| libgit2 (with its bundled zlib, llhttp, SHA-1 collision detection) | 1.9.7 | GPL-2.0-only with the linking exception (its `COPYING`, which also states each bundled piece's licence) |
| the NDK's libc++, libc++abi and libunwind (`-static-libstdc++`); of `android_native_app_glue` the header's types alone (the glue is ours, `src/gui/android_bridge_glue.cpp`) | NDK r29 | Apache-2.0 WITH LLVM-exception; the header Apache-2.0 |

## Code ported from the Android Open Source Project

The waveform's fling and its stretch at the song's ends are ports of the framework's own code (architect 2026-11-29),
each file's head naming its source: `src/gui/scroll_physics.{h,cpp}` from `core/java/android/widget/OverScroller.java`
(the fling's spline) and `core/java/android/widget/EdgeEffect.java` (the stretch type's spring), and
`src/gui/stretch_mapping.h` from `libs/hwui/effects/StretchEffect.{h,cpp}` (the stretch's shader and its uniforms), all
of platform/frameworks/base at the tag `android-15.0.0_r1`; two rules of
`recyclerview/widget/RecyclerView.java` (androidx, platform/frameworks/support) are restated in
`src/gui/scroll_physics.cpp`. Apache-2.0, © The Android Open Source Project.

## The APK's Java libraries

The chrome is Android's own Material 3 components (architect 2026-11-29): the Views library and what it needs at run
time, 54 artifacts dexed into the APK, each pinned by sha256 in `deps/toolchain/material_closure.txt` (the one list;
fetched by `deps/toolchain/35_fetch_material.sh` from Google's Maven and Maven Central). Every one is Apache-2.0.

| Artifact | Version | From |
|---|---|---|
| `androidx.activity:activity` | 1.8.0 | Google Maven |
| `androidx.annotation:annotation-experimental` | 1.4.1 | Google Maven |
| `androidx.annotation:annotation-jvm` | 1.8.1 | Google Maven |
| `androidx.appcompat:appcompat` | 1.7.0 | Google Maven |
| `androidx.appcompat:appcompat-resources` | 1.7.0 | Google Maven |
| `androidx.arch.core:core-common` | 2.2.0 | Google Maven |
| `androidx.arch.core:core-runtime` | 2.2.0 | Google Maven |
| `androidx.cardview:cardview` | 1.0.0 | Google Maven |
| `androidx.collection:collection-jvm` | 1.4.2 | Google Maven |
| `androidx.concurrent:concurrent-futures` | 1.1.0 | Google Maven |
| `androidx.constraintlayout:constraintlayout` | 2.2.1 | Google Maven |
| `androidx.constraintlayout:constraintlayout-core` | 1.1.1 | Google Maven |
| `androidx.coordinatorlayout:coordinatorlayout` | 1.1.0 | Google Maven |
| `androidx.core:core` | 1.16.0 | Google Maven |
| `androidx.core:core-ktx` | 1.16.0 | Google Maven |
| `androidx.core:core-viewtree` | 1.0.0 | Google Maven |
| `androidx.cursoradapter:cursoradapter` | 1.0.0 | Google Maven |
| `androidx.customview:customview` | 1.2.0 | Google Maven |
| `androidx.drawerlayout:drawerlayout` | 1.1.1 | Google Maven |
| `androidx.dynamicanimation:dynamicanimation` | 1.1.0 | Google Maven |
| `androidx.emoji2:emoji2` | 1.3.0 | Google Maven |
| `androidx.emoji2:emoji2-views-helper` | 1.3.0 | Google Maven |
| `androidx.fragment:fragment` | 1.5.4 | Google Maven |
| `androidx.graphics:graphics-shapes-android` | 1.0.1 | Google Maven |
| `androidx.interpolator:interpolator` | 1.0.0 | Google Maven |
| `androidx.lifecycle:lifecycle-common` | 2.6.2 | Google Maven |
| `androidx.lifecycle:lifecycle-livedata` | 2.6.2 | Google Maven |
| `androidx.lifecycle:lifecycle-livedata-core` | 2.6.2 | Google Maven |
| `androidx.lifecycle:lifecycle-process` | 2.6.2 | Google Maven |
| `androidx.lifecycle:lifecycle-runtime` | 2.6.2 | Google Maven |
| `androidx.lifecycle:lifecycle-viewmodel` | 2.6.2 | Google Maven |
| `androidx.lifecycle:lifecycle-viewmodel-savedstate` | 2.6.2 | Google Maven |
| `androidx.loader:loader` | 1.0.0 | Google Maven |
| `androidx.profileinstaller:profileinstaller` | 1.4.0 | Google Maven |
| `androidx.recyclerview:recyclerview` | 1.2.1 | Google Maven |
| `androidx.resourceinspection:resourceinspection-annotation` | 1.0.1 | Google Maven |
| `androidx.savedstate:savedstate` | 1.2.1 | Google Maven |
| `androidx.startup:startup-runtime` | 1.1.1 | Google Maven |
| `androidx.tracing:tracing` | 1.2.0 | Google Maven |
| `androidx.transition:transition` | 1.5.0 | Google Maven |
| `androidx.vectordrawable:vectordrawable` | 1.1.0 | Google Maven |
| `androidx.vectordrawable:vectordrawable-animated` | 1.1.0 | Google Maven |
| `androidx.versionedparcelable:versionedparcelable` | 1.1.1 | Google Maven |
| `androidx.viewpager:viewpager` | 1.0.0 | Google Maven |
| `androidx.viewpager2:viewpager2` | 1.0.0 | Google Maven |
| `com.google.android.material:material` | 1.14.0 | Google Maven |
| `com.google.errorprone:error_prone_annotations` | 2.15.0 | Maven Central |
| `com.google.guava:listenablefuture` | 1.0 | Maven Central |
| `org.jetbrains:annotations` | 13.0 | Maven Central |
| `org.jetbrains.kotlin:kotlin-stdlib` | 1.8.22 | Maven Central |
| `org.jetbrains.kotlin:kotlin-stdlib-common` | 1.8.22 | Maven Central |
| `org.jetbrains.kotlinx:kotlinx-coroutines-android` | 1.6.4 | Maven Central |
| `org.jetbrains.kotlinx:kotlinx-coroutines-core-jvm` | 1.6.4 | Maven Central |
| `org.jspecify:jspecify` | 1.0.0 | Maven Central |

The chrome's drawings are data copied into `apk/res/`, each file's comment naming its source:
Material Symbols Outlined vector drawables (https://github.com/google/material-design-icons, commit
`10ecc14790612ca8fd164e3f4ffe9c16fc50d5b7`, `symbols/android/`; Apache-2.0), the files `apk/res/drawable/ic_*.xml`.
The theme carries no color of its own: the chrome wears the device's system palette through the library's
dynamic color (`MainActivity.onCreate`).
