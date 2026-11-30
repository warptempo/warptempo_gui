# Statically linked dependencies

Every library compiled INTO a binary of this project, with its licence. The repository distributes no binary: the
laptop builds the CLI (`CMakeLists.txt`), which links the distribution's fftw alone and is not listed here, and
cross-builds the APK's libraries into the gitignored `deps/prebuilt/` (`deps/`, each source tarball pinned by sha256
in `deps/common.sh`, provenance in `docs/engineering/android_notes.md` §6); the APK is installed on one tablet only.
The licence texts live in each pinned source; this file is the list. The faces and the icons are data, not code:
`fonts/README.md` and `assets/icons/README.md` (the icon SVGs) carry their provenance and licence texts. The face is packed into the
APK: Liberation Sans and Liberation Sans Bold (2.1.5; SIL Open Font License 1.1, the text in
`fonts/LICENSE-Liberation-OFL.txt`). Every icon is packed into the APK too, ONE SET (`src/gui/icons.h`):
papirus-icon-theme (https://github.com/PapirusDevelopmentTeam/papirus-icon-theme, release 20260801; the drawings
first imported at commit 33d971eb are byte-identical in it; GPL-3.0, the text in `assets/icons/LICENSE-GPL-3.txt`),
recolored copies of its 16-px symbolic drawings and of drawings of its 16-px `actions/`, `devices/` and `panel/`
trees, and fourteen drawings of our own from twelve sources in `tools/icons/own/` — nine modified from its
drawings (from `go-first` the marker pair's arrow to a line, Value Drag's double arrow and Restrict's dot and wall;
from `go-previous` the score's page head; from `folder-symbolic` the picker's Up; from `go-up` / `go-down` Commit,
Pull and Check; from `view-restore` FIT's recall; the marker pair's source and the page head's each written twice,
once mirrored), Cumulative's sigma
(`tools/icons/own/BlackSum.svg`), ours outright under the repository's own licence, and the tab pair's A and B
(`tools/icons/own/TabA.svg`, `TabB.svg`), Liberation Sans Bold's own outlines of the two capitals, under the face's
SIL Open Font License 1.1 (architect 2026-11-24) — written by
`tools/icons/import_papirus.py` into `assets/icons/`, whose `README.md` holds their
provenance; the launcher icon is one of them, the note `MusicNote16th.svg`, which `apk/build_apk.sh` renders into the
launcher's layers.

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
| resvg's C API (`resvg-capi`, `src/gui/svg_icon.cpp`: the renderer of the icon SVGs), with resvg and usvg | 0.48.1 | Apache-2.0 OR MIT (`LICENSE-APACHE`, `LICENSE-MIT`; © 2017 the Resvg Authors) |
| its 37 crates (below) | Cargo.lock at the pin | MIT, Apache-2.0, BSD-2-Clause, BSD-3-Clause, Zlib, 0BSD, Unlicense, each crate's own |
| the Rust standard library inside `libresvg.a` (core, alloc, std and their crates) | rustc 1.99.0 | MIT OR Apache-2.0 |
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

The chrome's drawings and two of its drawables are data copied into `apk/res/`, each file's comment naming its source:
Material Symbols Outlined vector drawables (https://github.com/google/material-design-icons, commit
`10ecc14790612ca8fd164e3f4ffe9c16fc50d5b7`, `symbols/android/`; Apache-2.0), the files `apk/res/drawable/ic_*.xml`;
the hover background's structure (`apk/res/drawable/key_background_chromium*.xml`) from Chromium's
`components/browser_ui/widget/android/java/res/drawable/default_icon_background*.xml` (BSD-3-Clause, © The Chromium
Authors). The theme carries no color of its own: the chrome wears the device's system palette through the library's
dynamic color (`MainActivity.onCreate`).

## resvg's crates

The packages of `cargo tree -p resvg-capi --no-default-features --features raster-images -e normal` at the pin, for the
one target, with each crate's declared licence and the copyright line of its licence file (a dash where
the file names no holder). Regenerate from the tarball's `Cargo.lock` when the pin moves.

| Crate | Version | Licence | Copyright |
|---|---|---|---|
| adler2 | 2.0.1 | 0BSD OR MIT OR Apache-2.0 | Jonas Schievink |
| arrayref | 0.3.9 | BSD-2-Clause | 2015 David Roundy |
| arrayvec | 0.7.8 | MIT OR Apache-2.0 | Ulrik Sverdrup "bluss" 2015-2023 |
| bitflags | 2.13.1 | MIT OR Apache-2.0 | 2014 The Rust Project Developers |
| bytemuck | 1.25.2 | Zlib OR Apache-2.0 OR MIT | 2019 Daniel "Lokathor" Gee |
| byteorder-lite | 0.1.0 | Unlicense OR MIT | 2015 Andrew Gallant |
| cfg-if | 1.0.4 | MIT OR Apache-2.0 | 2014 Alex Crichton |
| color_quant | 1.1.0 | MIT | 2016 PistonDevelopers |
| crc32fast | 1.5.0 | MIT OR Apache-2.0 | 2018 Sam Rijs, Alex Crichton and contributors |
| data-url | 0.3.2 | MIT OR Apache-2.0 | 2013-2025 The rust-url developers |
| fdeflate | 0.3.7 | MIT OR Apache-2.0 | – |
| flate2 | 1.1.9 | MIT OR Apache-2.0 | 2014-2026 Alex Crichton |
| float-cmp | 0.9.0 | MIT | 2014-2020 Optimal Computing (NZ) Ltd |
| gif | 0.14.2 | MIT OR Apache-2.0 | 2015 nwin |
| image-webp | 0.2.4 | MIT OR Apache-2.0 | – |
| imagesize | 0.15.0 | MIT | 2017 Maiddog |
| kurbo | 0.13.1 | Apache-2.0 OR MIT | 2018 Raph Levien |
| log | 0.4.33 | MIT OR Apache-2.0 | 2014 The Rust Project Developers |
| memchr | 2.8.3 | Unlicense OR MIT | 2015 Andrew Gallant |
| miniz_oxide | 0.8.9 | MIT OR Zlib OR Apache-2.0 | 2013-2014 RAD Game Tools and Valve Software; 2010-2014 Rich Geldreich and Tenacious Software LLC; 2017-2024 oyvindln; 2017, 2020 Frommi |
| pico-args | 0.5.0 | MIT | 2019 Yevhenii Reizner |
| png | 0.18.1 | MIT OR Apache-2.0 | 2015 nwin |
| polycool | 0.4.0 | MIT OR Apache-2.0 | 2018 Raph Levien |
| quick-error | 2.0.1 | MIT/Apache-2.0 | 2015 The quick-error Developers |
| rgb | 0.8.53 | MIT | 2019 Kornel |
| roxmltree | 0.21.1 | MIT OR Apache-2.0 | 2018 Yevhenii Reizner |
| simd-adler32 | 0.3.10 | MIT | 2021 Marvin Countryman |
| simplecss | 0.2.2 | Apache-2.0 OR MIT | 2018 Reizner Evgeniy |
| siphasher | 1.0.3 | MIT/Apache-2.0 | 2012-2016 The Rust Project Developers; 2016-2026 Frank Denis |
| smallvec | 1.15.2 | MIT OR Apache-2.0 | 2018 The Servo Project Developers |
| strict-num | 0.1.1 | MIT | 2022 Yevhenii Reizner |
| svgtypes | 0.16.1 | Apache-2.0 OR MIT | 2018 Yevhenii Reizner |
| tiny-skia | 0.12.0 | BSD-3-Clause | 2011 Google Inc.; 2020 Yevhenii Reizner |
| tiny-skia-path | 0.12.0 | BSD-3-Clause | 2011 Google Inc.; 2020 Yevhenii Reizner |
| weezl | 0.1.12 | MIT OR Apache-2.0 | HeroicKatora 2020 |
| zune-core | 0.5.1 | MIT OR Apache-2.0 OR Zlib | zune-image developers |
| zune-jpeg | 0.5.15 | MIT OR Apache-2.0 OR Zlib | zune-image developers |
