# Android bootstrap — toolchain + dependency sysroot (M1, 2026-08-23)

*What this file is now: the record of the Android bootstrap and the tablet's milestones, 2026-08-23 onward; the live rules are at their symbols, and the scripts it names live in `deps/` and `apk/` since the split (architect 2026-10-30).*

What this directory is: the host-side Android toolchain bootstrap and the
cross-compiled dependency sysroot for `android-arm64`, ready for the M2 spike
APK. **Nothing here touches the product build.** No file under `src/`,
`tools/`, `docs/`, `projects/` or the root `CMakeLists.txt` was created or
edited; `android/` is a new top-level directory and the desktop build is
bit-for-bit what it was.

Everything is reproducible from these scripts alone: the host installs are
checksum-pinned downloads under `~/.local/android`, and every dependency
tarball is pinned by SHA-256.

---

## 1. What is installed, and where

Host installs live **outside the repo**, under `$WT_ANDROID_ROOT`
(default `~/.local/android`). Nothing was installed system-wide; no pacman/AUR
package was used, so no system-wide config changed.

| Piece | Exact version | Path |
|---|---|---|
| NDK | **r29 = 29.0.14206865**, clang 21.0.0 (Android 13989888, based on r563880c) | `~/.local/android/ndk/android-ndk-r29` |
| SDK build-tools | **36.0.0** (aapt2 2.20-13193326, zipalign, apksigner, d8) | `~/.local/android/sdk/build-tools/36.0.0` |
| Platform (android.jar) | **android-35** (`platform-35_r02`) | `~/.local/android/sdk/platforms/android-35` |
| JDK | **Temurin 21.0.12.1+1 (LTS)** | `~/.local/android/jdk` |
| Download cache | — | `~/.local/android/cache` |
| Source + build trees | — | `~/.local/android/work` |
| Generated meson cross file | — | `~/.local/android/meson/android-aarch64.ini` |
| Generated pkg-config wrapper | — | `~/.local/android/bin/pkg-config-android` |
| **Dependency sysroot** | — | **`deps/prebuilt/arm64-v8a` (in-repo, gitignored; 11 MB, 42 MB since the git stack joined, §14, 53 MB since resvg, §15)** |

**NDK r29 is the newest STABLE NDK.** The SDK repository manifest lists
`ndk;30.0.14904198` and `ndk;30.0.15729638` under a "stable" channel ref, but
their archives are `android-ndk-r30-beta1-linux.zip` and
`android-ndk-r30-beta2-linux.zip` — the channel ref is wrong, the filenames are
not. r28+ is the hard floor (16 KB alignment by default); r29 is what the
research doc and termux-packages both use.

**The JDK is a private install because this host had no Java at all** — no
`java`, no `javac`, no `keytool` on `PATH` (checked first, as the brief
directs). `apksigner`, `d8` and `keytool` are Java programs, so M2 needs one.
THE PINNED PRIVATE JDK IS INSTALLED WHATEVER THE HOST HAS (2026-12-11, the
sweep's row 6): `30_fetch_jdk.sh` once skipped itself where a system JDK stood,
and every build then stopped, since the build names the private one by path
(`$WT_JDK/bin/javac` and `jar` in `apk/package_java.sh`, `$WT_JDK/bin/keytool`
in `apk/build_apk.sh`); a pinned JDK is the same on every host and in every
year (the script's head).

**One host tool is still missing for M2, deliberately not installed:** `zip`.
The packaging step (`zip -u -0 -X` to store `libwarptempo.so` uncompressed) needs
it and build-tools does not ship one. Installing it is a pacman action on the
system, i.e. an architect call, so it is left for M2 — as is `android-tools`
(`adb`) and `android-udev`.

## 2. Script inventory

Everything is idempotent and safe to re-invoke after a partial failure: fetches
are cached and checksum-verified, unpacks are staged then moved into place, and
every build wipes its own build tree first so a re-run means the same thing as
a first run. (Verified: `10_fftw3.sh` was re-run end to end after the sysroot
was already populated.)

```
deps/toolchain/
  00_env.sh              sourced by everything; versions, paths, flags, helpers.
                         ONE knob (WT_API) sets the API level of the whole sysroot.
  10_fetch_ndk.sh        NDK r29, sha1-verified against the SDK manifest
  20_fetch_build_tools.sh build-tools 36.0.0 + android-35 platform, sha1-verified
  30_fetch_jdk.sh        Temurin 21, always (a system JDK changes nothing)
  40_gen_cross_file.sh   writes the meson cross file + the pkg-config wrapper
  bootstrap.sh           all four, in order

deps/
  common.sh              pinned source URLs/SHA-256, fetch/unpack/verify helpers,
                         the shared `meson setup` argument list
  10_fftw3.sh            fftw 3.3.11   (autotools)
  20_freetype.sh         freetype 2.14.3
  30_harfbuzz.sh         harfbuzz 14.3.1
  40_pixman.sh           pixman 0.46.4
  50_cairo.sh            cairo 1.18.4
  60_openssl.sh          OpenSSL 3.6.4 (libcrypto for libssh2; §14)
  70_libssh2.sh          libssh2 1.11.1 over OpenSSL
  80_libgit2.sh          libgit2 1.9.7 over libssh2
  85_resvg.sh            resvg 0.48.1's C API (the icon renderer; cargo; §15)
  build_all.sh           the nine in dependency order, then the smoke TU
  smoke/smoke.cpp        one TU including all nine headers
  smoke/build_smoke.sh   compile+link at two API levels, then the 16 KB check

deps/prebuilt/arm64-v8a/   include/ lib/ lib/pkgconfig/ lib/cmake/  (the output)
```

The cross file and the pkg-config wrapper are **generated**, not committed: they
carry absolute paths, the NDK version and the API level. Re-run
`40_gen_cross_file.sh` after changing either.

## 3. API levels — and the minSdk choice

**Not 36** (given): Android 16 silently revokes `screenOrientation`
and `resizableActivity` on displays ≥ 600dp, which the Tab S10 FE is. `android.jar`
is therefore the android-35 one, and the DECLARED TARGET was 35 with it until
2026-08-27.

> **targetSdk is 34 since 2026-08-27** (§12's note): 35 turned out to carry
> Android 15's edge-to-edge enforcement, which lays the window over the system
> bars whatever the app asks for, and the opt-out at 35 is a theme attribute
> needing a `res/` this APK has never had. 36 is still out for the reason above.
> The `android.jar` is STILL the android-35 one — the compile platform and the
> declared target are two numbers now (`WT_PLATFORM_SDK` / `WT_TARGET_SDK`,
> `deps/toolchain/00_env.sh`), because the runtime gates behaviour on the
> stamped target and never on the jar.

**minSdk 30 (Android 11)** — this is the choice the brief asked me to make and
justify. The floor and the ceiling both leave it free:

- The **install-time floor** is targetSdk ≥ 24 on Android 15 and 16 (Android 16
  did not raise it). Nothing about minSdk is constrained by it.
- The **only target device** is a Tab S10 FE on Android 15/16 — API 35/36. The
  whole range 21…35 installs; there is no compatibility to buy.
- So the question is only "what does a higher minSdk make unconditional?", and
  30 is where the list this port actually needs runs out: **AAudio** (26) with
  `setUsage`/`setContentType` (28), **`AChoreographer_postFrameCallback64`** (29,
  the non-deprecated form), **`ANativeWindow_setFrameRate`** (30). At minSdk 30
  none of those needs a version guard or a `dlsym` dance — and the frame-pacing
  pair is exactly what the ~8 ms scanner tick will want if the playhead judders.
- Above 30 the only prize is `AChoreographer_postVsyncCallback` (33), which the
  research doc rates "if you ever cared". Raising to 33 stays free if it is ever
  wanted — it is one line in `00_env.sh` plus a rebuild. TAKEN 2026-11-16
  WITHOUT RAISING THE FLOOR (the beats' presentation times): the callback and its
  four frame-timeline getters are looked up by name at init (`dlsym(RTLD_DEFAULT,
  …)`, `resolve_frame_timeline`, platform_android.cpp), all five or none — absent,
  one stderr line, `AChoreographer_postFrameCallback64` and no frame stamped; the
  stamp's `eglPresentationTimeANDROID` by `eglGetProcAddress` at the capability
  line.

The research doc recommends 28; 30 is the same reasoning carried two levels
further, for the two frame-pacing entry points 28 does not reach.

**DEVIATION — the deps are built at API 30 too, not at the doc's 24.** The doc's
24 is termux's default and exists to serve a wide device population; this port
has exactly one device. Building the deps and the app at the same level means
one set of bionic headers across the whole sysroot and no mixed-header question
at all, and every configure probe the doc cites for 24 (`newlocale`, `strtod_l`,
64-bit `off_t`, DT_RUNPATH) is satisfied a fortiori at 30. `WT_API` in
`00_env.sh` is the single knob if that judgement is ever reversed.

## 4. Library build results

All five built clean for `aarch64-linux-android`, **static only**, **no source
patches**, no forced-shared exceptions.

| Library | Version | Result | The flag that mattered |
|---|---|---|---|
| fftw3 | 3.3.11 | `libfftw3.a` (2.4 MB) + `libfftw3_threads.a` (48 KB) | `--enable-neon` — verified `#define HAVE_NEON 1` in `config.h` and **52 NEON codelet objects** (`neon.o`, `n1fv_*`, `n2fv_*`, …) inside the archive. Double precision throughout; no `--enable-float`. |
| freetype | 2.14.3 | `libfreetype.a` (1.1 MB) | `-Dharfbuzz=disabled` — the trap is real and was verified avoided: installed `ftoption.h` has both `FT_CONFIG_OPTION_USE_HARFBUZZ` and `..._DYNAMIC` commented out, and the archive has **zero `dlopen` references**. `-Dzlib=internal`, so no external zlib anywhere. |
| harfbuzz | 14.3.1 | `libharfbuzz.a` (3.1 MB) | `-Dfreetype=enabled -Dcairo=disabled`; `hb-ft.h` installed. raster/vector/gpu/subset/utilities all explicitly disabled. |
| pixman | 0.46.4 | `libpixman-1.a` (966 KB) | `-Da64-neon=enabled` — "NEON A64 Intrinsic Support: YES", and `pixman-arma64-neon-asm{,-bilinear}.S.o` are inside the installed archive. No cpu-features patch needed, exactly as the doc says. |
| cairo | 1.18.4 | `libcairo.a` (1.4 MB) | `-Dfontconfig=disabled -Dfreetype=enabled`. Verified in the installed `cairo-features.h`: `CAIRO_HAS_FT_FONT 1`, `CAIRO_HAS_IMAGE_SURFACE 1`, and `CAIRO_HAS_FC_FONT` **absent**. |

Build order is the doc's straight line — freetype (harfbuzz off) → harfbuzz;
pixman → cairo; fftw3 independent. **FreeType pass 2 is skipped** (it only
improves autohinting for complex scripts; this product paints 12pt Latin).

`fftw3_threads` is built rather than dropped **because `src/engine/` is frozen**:
`fftw_init_threads` / `fftw_plan_with_nthreads(1)` exist there as a determinism
invariant, so the library is provided and no frozen source is touched. There is
no `fftw3_threads.pc` upstream — the product's existing `find_library` pattern
ports unchanged, and the smoke link names `-lfftw3_threads` by hand for the same
reason.

Housekeeping in the prefix: `make install` for fftw also drops aarch64
`fftw-wisdom` binaries + man pages and libtool `.la` files with absolute host
paths into the prefix; `10_fftw3.sh` removes all three. The `lib/cmake/` configs
from fftw and harfbuzz are kept — the M2 CMake build may want them.

## 5. Smoke compile-and-link

`deps/smoke/smoke.cpp` includes `fftw3.h`, `cairo.h`, `cairo-ft.h`,
`hb.h`, `hb-ft.h`, `ft2build.h`/`FT_FREETYPE_H`, and calls one real function from
each library (`fftw_init_threads` + `fftw_plan_with_nthreads` + `fftw_malloc`,
`FT_Init_FreeType`, `hb_buffer_create`, `cairo_image_surface_create` + a real
paint). It additionally takes the **address** of
`cairo_ft_font_face_create_for_ft_face` and `hb_ft_font_create_referenced`, so
the linker must resolve the two entry points the whole no-fontconfig design
rests on.

It is built as a **shared object**, twice — the script loops `$WT_API`
`$WT_TARGET_SDK`, today **30** (the sysroot's own level / minSdk) and **34**
(the declared target) — because a static archive has no LOAD segments and the
alignment is only observable on a linked image. Those are two of the THREE
numbers this build carries: the third is the COMPILE platform `$WT_PLATFORM_SDK`
= 35, the only `android.jar` installed, which the smoke link never touches.

The captured run below PREDATES the 35 → 34 target step (§12), so its second
level reads 35; it is kept verbatim as the record of that run.

```
==> linking smoke TU at API 30
==> ok: ~/.local/android/work/smoke/libwtsmoke-api30.so
  Type:                              DYN (Shared object file)
  Machine:                           AArch64
  LOAD alignment: align 2**14
==> 16 KB page alignment confirmed at API 30
==> linking smoke TU at API 35
==> ok: ~/.local/android/work/smoke/libwtsmoke-api35.so
  Type:                              DYN (Shared object file)
  Machine:                           AArch64
  LOAD alignment: align 2**14
==> 16 KB page alignment confirmed at API 35
==> smoke compile+link clean at API 30 and API 35
```

Both link with **no undefined symbols**, `-std=c++23`, `-ffp-contract=off`,
`-static-libstdc++`. `DT_NEEDED` is exactly `libdl.so`, `libm.so`, `libc.so` —
no `libc++_shared.so`, no `libharfbuzz.so`, nothing that would have to be shipped
beside the app.

### The 16 KB alignment check (the research doc's command, verbatim output)

```
$ llvm-objdump -p libwtsmoke-api30.so | grep -A2 LOAD
    LOAD off 0x0000000000000000 vaddr 0x0000000000000000 paddr 0x0000000000000000 align 2**14
         filesz 0x00000000000d85c0 memsz 0x00000000000d85c0 flags r--
    LOAD off 0x00000000000d85c0 vaddr 0x00000000000dc5c0 paddr 0x00000000000dc5c0 align 2**14
         filesz 0x00000000003226a0 memsz 0x00000000003226a0 flags r-x
    LOAD off 0x00000000003fac60 vaddr 0x0000000000402c60 paddr 0x0000000000402c60 align 2**14
         filesz 0x0000000000019488 memsz 0x000000000001a3a0 flags rw-
    LOAD off 0x00000000004140e8 vaddr 0x00000000004200e8 paddr 0x00000000004200e8 align 2**14
         filesz 0x0000000000000790 memsz 0x0000000000002310 flags rw-
```

`align 2**14` = 16384 on **every** LOAD segment, at both API levels, with no
`-Wl,-z,max-page-size` flag passed anywhere — this is r28+'s default doing its
job, confirmed on a real link that pulls in all five static libraries. The
`zipalign -c -P 16 -v 4` half of the check belongs to M2 (there is no APK yet).

## 6. Source pins and their provenance

| Tarball | SHA-256 | Fetched from | Independently cross-checked against |
|---|---|---|---|
| `fftw-3.3.11.tar.gz` | `5630c24c…39a1` | fftw.org | Arch `fftw` PKGBUILD sha512 ✔ |
| `freetype-2.14.3.tar.xz` | `36bc4f1c…5a5f` | download.savannah.gnu.org | Arch `freetype2` PKGBUILD b2sum ✔ |
| `harfbuzz-14.3.1.tar.xz` | `9dae9538…94f7` | github.com/harfbuzz/harfbuzz releases | **none available** (see below) |
| `pixman-0.46.4.tar.gz` | `d09c44eb…591c` | snapshot.debian.org, by content address (the pool until 2026-12-11) | Debian `pixman_0.46.4-1.dsc` sha256 ✔ |
| `cairo-1.18.4.tar.xz` | `445ed820…2ccb` | snapshot.debian.org, by content address (the pool until 2026-12-11) | Debian `cairo_1.18.4-3.dsc` sha256 ✔ |
| `openssl-3.6.4.tar.gz` | `9bffaa1a…333ef` | github.com/openssl/openssl releases | upstream `.sha256` file AND Arch `openssl` PKGBUILD sha256sums ✔ |
| `libssh2-1.11.1.tar.gz` | `d9ec76cb…58f7` | libssh2.org | Debian `libssh2_1.11.1-6.dsc` (`.orig.tar.gz`, 1093012 bytes) ✔ |
| `libgit2-1.9.7.tar.gz` | `1a4fbe75…75e7` | github.com/libgit2 tag archive (`v1.9.7.tar.gz`) | Arch `libgit2` PKGBUILD b2sum ✔ |
| `resvg-0.48.1.tar.gz` | `40dafea6…6945` | github.com/linebender/resvg tag archive (`v0.48.1.tar.gz`) | Arch `resvg` PKGBUILD sha256sums ✔ (its crates: the tarball's `Cargo.lock`, one checksum per crate, §15) |

**DEVIATION — cairo and pixman do not come from cairographics.org.** That host
is unreachable from this machine (DNS resolves to 131.252.210.176, every HTTPS
connect times out, IPv4 forced, retried), and it is also where the freedesktop
GitLab release pages point their "Release archive" links. The Debian pool copies
are the pristine upstream `.orig` tarballs and Debian publishes their SHA-256 in
the `.dsc`, so the pin is verified against a publisher independent of the
download. SINCE 2026-12-11 (the sweep's row 7) THE TWO COME FROM DEBIAN'S
SNAPSHOT ARCHIVE, not its package pool: the pool drops a version once no suite
carries it, the snapshot archive keeps every file it ever held. Each URL is the
archive's content address, `/file/<sha1>/<name>`, so it cannot follow the
version variable and a version change replaces the whole URL with its sha256
(`deps/common.sh`'s comment above `PIXMAN_URL`); both were fetched on the day
and matched the pinned sha256. If cairographics.org comes back, the URLs in
`common.sh` can be switched with the same checksums.

**harfbuzz's pin is self-recorded.** Upstream ships no checksum file with the
release, Debian is still on 12.3.2, and Arch builds harfbuzz from git (its b2sum
is of a different artifact, so it does not cross-check). The tarball came over
HTTPS from the project's own GitHub release; the SHA-256 above is what was
downloaded and is what every later run verifies against.

## 7. What in the research doc's §1/§2 proved wrong, or needed changing

Mostly it held up unusually well. The five recipes needed **no source patches**
and the two "critical questions" (cairo-ft without fontconfig; pixman
cpu-features on arm64) were both answered correctly. What did not match:

1. **`ndk;30.*` in the SDK manifest is labelled stable but is r30-beta1/beta2.**
   §1.1's sdkmanager route would happily install it. Read the archive filename,
   not the channel ref.
2. **cairographics.org is unreachable** (§2.1 assumes the upstream tarballs).
   See §6 above for the substitution.
3. **§2.1's shared-environment block sets `API=24`.** Kept the mechanism,
   changed the value to 30 — with reasons, in §3 above.
4. **§2.1(e)'s warning that `-Dpng=disabled` is "the one flag with a nonzero
   chance of friction" did not materialise.** cairo 1.18.4 configures and builds
   clean with `png` and `zlib` both disabled; `CAIRO_HAS_IMAGE_SURFACE` is set
   (it is gated on pixman alone, as the doc says), and the build simply skips
   `boilerplate/` and `test/`. No libpng was needed.
5. **§2.1(c)'s harfbuzz option list is complete but only for hb ≥ 12.** Checked
   `meson_options.txt` in 14.3.1 before passing it — `graphite`, `fontations`,
   `harfrust`, `kbts`, `raster`, `vector`, `gpu`, `gpu_demo`, `subset`,
   `utilities` all exist there. (Also worth knowing: harfbuzz still uses
   `meson_options.txt`, while cairo uses `meson.options` — the doc is right
   about cairo but the two are not the same.)
6. **§1.1's "AUR route" was not taken at all** and should not be: every piece
   downloads and unpacks into `~/.local` with no root, no multilib, and no
   system-wide state. The `lib32-*`/multilib caveat never arises.
7. Small correction to the doc's verification recipe: `llvm-objdump -p x.so |
   grep LOAD` shows the `align` field on the LOAD line itself, but the
   `filesz/memsz/flags` continuation is on the next line — use `grep -A1`/`-A2`
   if you want to read them together. And a plain `| grep -q` inside a
   `set -o pipefail` script turns objdump's SIGPIPE into a false build failure
   (this bit once, in `wt_check_lib`; fixed there).

Nothing in §1 was exercised beyond the toolchain installs — the manifest,
aapt2/zipalign/apksigner pipeline, keystore and `adb` loop are all M2.

## 8. Loose ends for M2 (not done here, by scope)

- `zip` and `android-tools` (`adb`) are not installed; both are system packages.
- No debug keystore was created (`~/.android/debug.keystore` does not exist).
  `keytool` is now available at `~/.local/android/jdk/bin/keytool`.
- **`deps/prebuilt/` is 11 MB of build output sitting in the repo.** It is
  there because the brief names it a deliverable, but whether it should be
  committed or `.gitignore`d is an architect call — the whole tree is
  reproducible from `deps/build_all.sh` in about ten minutes. I did not
  touch `.gitignore`.

---

## 9. The M2 spike APK (2026-08-23)

A throwaway APK that proves the whole Android substrate on the real device before
any product code is ported. **No product source is involved** — nothing under
`src/`, `tools/`, `docs/`, `projects/` or the root `CMakeLists.txt` was read into
it or edited. Everything lives under `android/spike/`.

`bash android/spike/build_apk.sh` goes from a clean tree to a signed, aligned,
verified APK in one command. It wipes `android/spike/build/` first, so a re-run
means exactly what a first run means.

### 9.1 What it puts on one screen

1. **A cairo test card** — eight labelled colour swatches (RED/GREEN/BLUE/CYAN/
   MAGENTA/YELLOW/WHITE/GREY, each captioned with the colour it is supposed to
   be, so an R/B swap is legible rather than inferred), a comb of 1-px rules at
   gaps 1…6 px plus eight 1-px horizontals (any scaling between backbuffer and
   panel shows up here long before it shows up in text), and two harfbuzz-shaped
   lines at a fixed 48 px — one in the sans, one in the monospace (Liberation
   Sans and Liberation Mono when the spike ran; the product's face and its
   Bold, from the repository's `fonts/` — Wine Tahoma since
   2026-10-06).
2. **Live touch echo** — a ring + dot per active finger labelled with its POINTER
   ID and coordinates, tracked by id (never by index).
3. **PLAY WAV / STOP WAV** — a tap region running the bundled 3 s 44.1 kHz stereo
   WAV through AAudio, with the granted stream facts printed live.
4. **OTG PROBE** — a tap region running the storage probe (§9.5) and printing
   every result, errno by name.
5. **A frame counter and fps**, plus the negotiated window format, stride and
   which copy path the blit took.

### 9.2 File inventory

```
android/spike/
  AndroidManifest.xml     NativeActivity, landscape, hasCode="false",
                          extractNativeLibs="false", MANAGE_EXTERNAL_STORAGE
  build_apk.sh            clean -> keystore -> assets -> compile -> link ->
                          aapt2 -> zip -0 -> zipalign -P 16 -> apksigner -> verify
  src/spike_main.cpp      glue main, lifecycle, ALooper loop, blit+swizzle,
                          the test card, touch echo, the two tap regions
  src/spike_text.{h,cpp}  freetype on APK-asset bytes + harfbuzz + cairo-ft
  src/spike_audio.{h,cpp} AAudio open/callback/error path
  src/spike_wav.h         the spike's OWN minimal WAV reader (16/24-bit stereo)
  src/spike_storage.{h,cpp} the OTG write probe + the isExternalStorageManager read
  src/spike_log.h         logcat macros
  tools/gen_assets.sh     copies the two faces from fonts/, generates the WAV
  tools/gen_wav.py        deterministic 44.1 kHz stereo 16-bit WAV writer
  build/                  ALL output, incl. assets/ (gitignored by `build*/`)
```

The assets land under `build/assets/` deliberately: `.gitignore` already ignores
`build*/`, so the generated WAV and the font copies stay out of the repo with no
`.gitignore` edit (the tracked originals are `fonts/`'s since 2026-10-02; until
then the fonts were copied from the host's Liberation package and stayed out on
the same reasoning that keeps `deps/prebuilt/` out).

### 9.3 The keystore

`~/.android/debug.keystore`, created by `build_apk.sh` on first run with the
private JDK's `keytool` (`~/.local/android/jdk/bin/keytool`): RSA 4096, 20000
days, the AOSP `android` / `androiddebugkey` / `android` triple, DN
`CN=Android Debug, O=Android, C=US`. **Back it up.** Android identifies an app by
(package name, signing certificate); losing this key means uninstall-and-lose-data
rather than upgrade-in-place. `WT_KEYSTORE` overrides the path.

The spike's package is `com.warptempo.spike`, deliberately NOT the product's
`com.warptempo.gui`, so the throwaway can be installed and removed without
disturbing anything the product later owns.

### 9.4 Verification (all device-free, all inside `build_apk.sh`)

- `apksigner verify` passes. It reports **v3 true, v2 false** — that is the
  default verify running at the APK's own minSdk 30, where only v3 is exercised.
  The v2 block IS present; the script re-asks at `--min-sdk-version 24` to show
  it. v1 is absent and correctly so at minSdk 30.
- `zipalign -c -P 16 -v 4` → `lib/arm64-v8a/libwarptempo_spike.so (OK)` /
  `Verification successful`.
- Every LOAD segment `align 2**14`, on the linked `.so`, with no
  `-Wl,-z,max-page-size` flag anywhere — r29's default, confirmed on an image that
  pulls in cairo, pixman, harfbuzz and freetype statically.
- `-Wl,--no-undefined` is passed at link, so a missing symbol is a BUILD failure
  rather than something deferred to the device loader. `DT_NEEDED` comes out as
  exactly `libdl libm libaaudio libandroid liblog libc` — nothing that would have
  to ship beside the app, no `libc++_shared.so` (`-static-libstdc++`).
- `aapt2 dump badging` / `dump xmltree` confirm: `minSdkVersion 30`,
  `targetSdkVersion 35`, `android.app.NativeActivity` launchable,
  `android.app.lib_name = warptempo_spike`, `screenOrientation=0` (landscape),
  `hasCode=false`, `extractNativeLibs=false`, `resizeableActivity=false`,
  `uses-permission MANAGE_EXTERNAL_STORAGE`, `usb.host` not required,
  `native-code: arm64-v8a`.
- The APK's own listing shows the `.so` and all three assets **STORED**
  (`-0 ttf -0 wav`, `zip -0` for the library), which is what `-P 16` and
  `extractNativeLibs="false"` both require.

### 9.5 The choices the spike made, and why

**AAudio: opened UNSPECIFIED, resampled in the app.** The brief allowed either
requesting 44.1 k or letting the OS resample. The spike does neither: it opens
with `AAUDIO_UNSPECIFIED` sample rate, reads back what was granted, and linearly
resamples 44.1 k into that rate itself. Requesting 44.1 k teaches nothing and
costs the documented 8× round-trip latency; letting the OS resample hides the one
number M4 actually needs, which is **what rate the device grants**. The screen
prints granted rate, channels, format, burst, buffer size, deviceId, sharing mode,
performance mode, `getHardwareSampleRate()` and the live SRC ratio. `SHARED` +
`PERFORMANCE_MODE_NONE`, never `EXCLUSIVE`/`LOW_LATENCY` (refused on USB). The
error callback ignores the code entirely and tears down from a **detached** thread,
per Google's own recipe and the TIMEOUT-instead-of-DISCONNECTED bug. The linear
interpolator is a placeholder for the M4 shim, not a draft of it.

**Blit: persistent ARGB32 backbuffer + a per-frame swizzle chosen off the format
actually negotiated.** `setBuffersGeometry(win, 0, 0, WINDOW_FORMAT_RGBA_8888)`,
then `buf.format` is re-read at every lock: RGBA/RGBX take a NEON `vld4q_u8` R↔B
swap, a BGRA window would take a plain `memcpy`, and the screen says which
happened. `buf.stride` is treated as **pixels** (the header says so explicitly).
The spike repaints everything every frame and passes a NULL dirty rect; the damage
union with the rect `lock` hands back is the product port's job, not the spike's.

**Text: `CAIRO_ANTIALIAS_GRAY` is pinned.** Subpixel AA is channel-ASYMMETRIC, so
it would fringe through the R↔B swizzle. Also **two `FT_Face` objects per font
from one buffer** — cairo sets the face size when it renders and harfbuzz reads
the face size when it shapes; two faces over the same immutable bytes removes the
whole class of fight for nothing. The `AAsset`s stay open for the process's life
because `FT_New_Memory_Face` does not copy.

**Run loop: research §3.4 Model 1, no `AChoreographer`.** The first
`ALooper_pollOnce` of an iteration blocks for one tick period (5 ms since
2026-08-27, 8 ms when this was written; derived since 2026-12-11, below) and the rest drain with a 0 timeout,
so a busy event source can never starve the repaint; `unlockAndPost`'s blocking on
buffer availability is the real pacer. *(SUPERSEDED 2026-10-14: the paint's
gate is AChoreographer's frame callback, one paint per vsync, beside the tick —
`GuiPlatform::pump`'s tail, `docs/engineering/gui_perf_campaign_2026_10.md`
§7(c).)* `ANativeActivity_setWindowFlags(…
AWINDOW_FLAG_KEEP_SCREEN_ON, 0)` is the whole kiosk stay-awake implementation.

**`android_main` state is a LOCAL, not a global.** `android_main` runs again when
the activity is destroyed and remade (USB attach is a documented trigger), so a
second entry gets a fresh state and the first one's cairo surfaces, FT faces and
AAudio stream are already released. The window is **borrowed and never
`ANativeWindow_acquire`d**, and is dropped at `APP_CMD_TERM_WINDOW`.

**The OTG probe, and NO JAVA SLIVER.** The probe reads
`Environment.isExternalStorageManager()`, writes a control file into
`activity->internalDataPath` (if that fails the probe itself is broken),
`opendir("/storage")` and lists what is visible, then for every entry whose name
is an FS-UUID (`XXXX-XXXX`) does `open() + write() + fsync() + close()` of
`warptempo_spike_probe.txt` and reports the errno of whichever step failed first,
by name, on screen. **`hasCode="false"` survives:**
`Environment.isExternalStorageManager` is a *static* method on a *framework* class
on the boot classpath, so plain JNI (`AttachCurrentThread` → `FindClass` →
`GetStaticMethodID`) reaches it from a zero-Java APK. The Java sliver the research
doc plans for is owed to `onActivityResult` (SAF, M6), immersive mode and the
clipboard — none of which the spike touches. **So no `javac`, no `d8`, no
`classes.dex`.** The `MANAGE_EXTERNAL_STORAGE` toggle is granted by hand in
Settings; the spike only reports the live state.

### 9.6 What §1/§3/§4 of the research doc got wrong in practice

1. **`-D__ANDROID_UNAVAILABLE_SYMBOLS_ARE_WEAK__` is mandatory and is mentioned
   nowhere.** Without it bionic marks every symbol newer than minSdk `strict`, and
   a strict-unavailable symbol is a hard **build error** that
   `__builtin_available(android N, *)` **cannot** open — the guard is silently
   useless. This bit on `AAudioStream_getHardwareSampleRate` (API 34) from a
   minSdk-30 build. `android/spike/build_apk.sh` passes the define; any later
   milestone that touches a newer-than-minSdk API needs it too.
2. **§4.1's `AAudioStream_getDeviceIds` (claimed API 36) DOES NOT EXIST in NDK
   r29's `AAudio.h`, and neither does `AAudioStreamBuilder_setDeviceIds`.** The
   §4 epistemic note was right that the summariser fabricated part of that table
   (`setPartialDataCallback` is indeed absent) but the *corrected* table still
   carries a row that the headers do not support. What r29 actually introduces at
   API 36 is the offload family: `setPresentationEndCallback`,
   `setOffloadDelayPadding`, `getOffloadDelay`, `getOffloadPadding`. Everything
   else §4 claims **is** confirmed verbatim: `setDeviceId` 26, `setSampleRate` 26,
   `setUsage` 28, `setContentType` 28, `getHardwareSampleRate` 34, and there is
   still no native enumeration API at any level.
3. **§3.7's "patch native_app_glue, its `process_input` causes ANRs" is stale.**
   The bug is already fixed upstream in r29 — the shipped `process_input` drains
   with `while (AInputQueue_getEvent(...) >= 0)` and `continue`. There is nothing
   to patch and no fork to maintain; the spike compiles the stock glue in place.
4. **§1's `zip` availability.** NOTES §8 recorded `zip` as missing and left it as
   a pacman call for M2; `/usr/bin/zip` (Info-ZIP 3.0) is in fact present, so no
   system package was needed and none was installed.
5. **`apksigner verify`'s scheme report is min-sdk-relative** (§1.7 does not say
   so). At minSdk 30 it prints v2 = false even when the v2 block is present.
6. Confirmed and unchanged: `stride` is in PIXELS (`native_window.h` says it in
   so many words); cairo ARGB32 is B,G,R,A on this target while
   `WINDOW_FORMAT_RGBA_8888` is R,G,B,A; `zipalign` must run **before**
   `apksigner`; `aapt2 link` with no `res/` at all still emits a valid binary
   manifest plus `resources.arsc`; `-0` is required for `-P 16` to mean anything.

### 9.7 Known limits of the spike (deliberate, not defects)

- **The navigation bar will be visible.** `Theme.NoTitleBar.Fullscreen` hides the
  status bar only, and hiding the nav bar is Java-only (§3.6). Seeing it is itself
  a useful data point for the immersive-mode decision.
- Touch **history samples** are not replayed — the echo reads the current position
  only. The product's sweep and grab-pan will need `AMotionEvent_getHistorical*`;
  the spike does not, and pretending otherwise would hide the cost.
- The OTG probe runs **synchronously on the glue thread**. A pathologically slow
  volume could stall the loop; at spike scale that is a feature (the stall is
  visible) rather than a risk worth engineering away.
- Every tap region acts **at the press**. A spike tap can only mean one thing, so
  there is nothing to defer to a lift.
- The APK is not byte-reproducible run to run (zip and signature timestamps); the
  *inputs* are — the WAV generator is deterministic and the fonts are copies.

---

## 10. The product APK — the real GUI on the tablet (M3b-2, 2026-08-26)

The M3 seam's Android half: `src/gui/platform_android.{h,cpp}` (the backend),
`src/gui/playback_stub.cpp` (silent; §11 replaced it), the root `CMakeLists.txt`'s
`if(ANDROID)` branch, and `apk/` (configure + package + manifest).
Unlike §9 this **is** product code — the same `src/gui`, `src/parser`,
`src/engine`, `src/audio_io` and `src/prepost` the desktop binary compiles,
minus three files and plus three.

### 10.1 The commands

```bash
bash apk/build_apk.sh                         # clean-to-signed-APK, one command
adb install -r apk/build-android/warptempo.apk
adb shell am start -n com.warptempo.gui/.MainActivity
adb logcat -s warptempo:*                     # the GUI's own stderr
```

`build_apk.sh` calls `configure.sh` itself, so the two-step form is only for
incremental work:

```bash
bash apk/configure.sh
cmake --build apk/build-android -j$(nproc)
```

`rm -rf apk/build-android` is the clean-build gesture; the packaging
tree under it is wiped on every run, the CMake tree is not.

Installing a project is a push into the app's own external files dir, which
needs **no permission at all**. Since 2026-08-28 the app no longer reads a
`current` file at all: it opens the project model's own `last_project` (a
device config key, `src/gui/device_config.h` — the config lives in the app's
internal files dir, readable with `adb shell run-as com.warptempo.gui cat
files/warptempo_gui/config`), or, when that name is empty or its folder is
gone or invalid, the first valid project folder under `<externalDataPath>/
projects` in name order. Opening a DIFFERENT project is done from inside the
running app, and THERE IS NOTHING TO TYPE: the icon row's OPEN key, then a
tap on the project's row. The PICKER — one row per openable
project — takes the on-screen keyboard's own band while it stands, so the list
replaces the keyboard rather than sitting beside it, and the OPEN key is the
only road in here (the hardware keyboard is closed, 2026-10-30). The layout under `<externalDataPath>` =
`/sdcard/Android/data/com.warptempo.gui/files` is the laptop's `projects/`
mirrored:

```
projects/<name>/         the source .wav (its own name), its three sidecars
                         under the fixed names .warpmarkers,
                         .phaseresetmarkers and .settings, and tmp/ (the
                         disposable batch cells) beside them
archive/                 beside projects/: every piece's final render
```

(Since 2026-12-09 the laptop holds no projects, the sidecars have fixed names
and the final render lives in the archive.) `resolve_project`
(`src/gui/project_model.h`) names a folder's source as the one `.wav` it
holds — the whole rule is in `src/gui/project_model.h`'s head comment. There is no longer a `current`-shaped grammar to
refuse on this device: at STARTUP an invalid folder is discarded silently
whether or not `last_project` named it — `startup_source` tries the remembered
name first, drops a failed resolve without a word, and walks on to the first
valid project in name order, and with none standing on the blank page (since
2026-12-09 no project is a valid state; the exit with `No project under` is
gone, a missing projects folder alone refusing the start). A folder's own refusal reason reaches the
status line through File → `Open project` alone — and only from a name the
prompt's field carries that the picker's list does not, the list holding
exactly the folders that WILL open, so an invalid folder is simply absent from
it rather than refused at the tap. Either way a filesystem
refusal — including the mode-770 one below — carries the system's own words.

The producer is the setup script (`scripts/warptempo_setup`, one command with
no verb since 2026-12-08, the sync script `scripts/warptempo_sync` with verbs
from 2026-09-30; its recipe is `docs/INSTALL.md`): it places the tablet's CLONE of
github.com/warptempo/warptempo_projects — a fresh clone made on the laptop, its
`.git` and tracked tree pushed so that `<externalDataPath>` is the clone's root
and `projects/` its pieces — with the clone config the tablet's storage needs
(`core.filemode=false`, `core.symlinks=false`, `core.ignorecase=true`, the
commit identity, origin over `ssh.github.com:443`), the tablet's deploy key into
`files/warptempo_gui/` through `run-as`, the device config's `projects_repo`
line, and every piece's source `.wav` and score folder — having first printed
its whole plan (every file it deletes or copies over, the settings file, the
audio and the scores) read-only and asked
`Proceed? [y/N]`, the app not even stopped before a `y`; nothing is backed up
(architect 2026-09-28: the confirmation is the insurance), so the tablet's old
`.git` goes whole with any commit GitHub lacks. After setup a new piece's
source `.wav`, and a score as its zip, reach the tablet as a file opened with
the app or shared to it (`src/gui/file_drop.h`'s head), and nothing comes back
(a render is made again on the laptop from the pulled markers). The sidecars
never travel by the setup script: the app commits, pushes and pulls them (history_diff.h's commit act and pull).
The `current` file an older sync script wrote is read by nothing; `warptempo_setup` deletes
it with the exported `history/` folders and any `.magnificationlevelmarkers`. Placing a
source by hand is one push plus the chmod below:

```bash
FAR=/sdcard/Android/data/com.warptempo.gui/files
adb push "<src>.wav" "$FAR/projects/<name>/"
adb shell "find '$FAR/projects' -type d \( -user shell -exec chmod 777 {} + -o -prune \)"
```

**The chmod is load-bearing.** `files/` belongs to the app, so a file pushed
straight into it is readable — which is why the old flat convention never met
this. But a DIRECTORY that `adb push` creates below it belongs to `shell` with
mode 770, and the app's uid is neither its owner nor in its group: `opendir()`
answers EACCES. Before 2026-08-28 the app read the `current` file and that
EACCES made it die at launch saying `current` names no folder (measured on the
device 2026-08-27); since the project model landed the same permission failure
surfaces as `resolve_project`'s own "Permission denied" on whichever folder
it hit. `chmod` does take on this device's external storage, so one pass over
the shell-owned directories (`.git`'s included) is the whole fix; the files
under them are already world-readable. The setup script runs it.

**THE SIDECAR TRAVELS VERBATIM since 2026-08-27.** `gui_scale` left the
`.settings` for the per-device config that day (`$XDG_CONFIG_HOME/warptempo_gui/
config`, which `android_main` points at the app's internal dir), so a sidecar
carries no opinion about either device's screen and one the other device
committed is used as it is, byte for byte. The tablet's scale is written
once, by the app itself, on its first launch after an install onto a clean
internal dir: `gui_scale=225`, from the backend's own first-run template. Editing
it later is `:gui_scale=` in the settings prompt on the device, which rewrites
that file at the commit.

### 10.2 What the backend is, and what it stubs

The seam's class A only. `GuiPlatform`'s public API is identical to
`platform_wayland.h`'s member for member (proved by diffing the two headers'
declaration lines with comments stripped). *(This paragraph once recorded ONE
addition — `synthesize_key`, unused and reserved for an owned on-screen
keyboard. SUPERSEDED 2026-08-27: both backends now declare `synthesize_key` and
`wants_onscreen_keyboard`, the on-screen keyboard's press router is their one
consumer, and the seam has no addition at all — §13.3.)*

- **Run loop**: a periodic `timerfd` at 5 ms (8 ms until 2026-08-27; §10.4
  carries the pin that moved it) is the ONE wakeup (two since 2026-10-14:
  the tick and AChoreographer's frame callback, the paint's gate — §7(c) of
  the campaign record), added to the
  glue's own `ALooper` alongside the four worker eventfds (idents
  `LOOPER_ID_USER`..`+4`) and the glue's cmd/input sources.
  `ALooper_pollOnce(-1)` blocks, then the pass drains everything pending. The
  dispatch order is the Wayland loop's: window-system sources → `on_tick_` then
  `GuiInputCore::tick()` → the four worker completions in registration order →
  the loop-settled hook → paint-if-dirty. The timer and worker fds are FLAGGED
  during the drain and acted on after it, because the looper hands events back
  in readiness order and the order above is policy, not protocol.
  *(AMENDED 2026-08-28: plus ONE MORE SOURCE, the car's media-command eventfd
  under its own ident after the worker range, drained into its own flag and
  dispatched after the worker completions. A fifth worker eventfd, the
  Synchronize act's, stood 2026-08-28..09-27 and was struck with the act. The
  live account is the loop at `platform_android.cpp`'s `pump()` and the car's
  road at `platform_wayland.h`'s two car members.)*
  `drain_events()` — whose live caller is a blocking LOAD's progress callback —
  **is the paint and nothing else**. Its Wayland counterpart is
  `wl_display_dispatch_pending`, which dispatches already-read events and reads
  no socket, so a load observes no new input, no focus change and no close —
  only the pending frame-done callback, which paints. Here there is no such
  split: the looper's window-system sources hold the glue's own `process()`
  bodies, and stepping one would deliver a touch or a lifecycle command into a
  half-built `AppState`. So NO source is processed (neither `LOOPER_ID_MAIN`
  nor `LOOPER_ID_INPUT`), and the tick and the worker completions likewise wait
  for the next `pump()`. **The accepted cost** is the ANR watchdog, which fires
  after ~5 s of an unserviced input event; the product's loads measure ~0.5 s
  for a 101 MB source, and a touch inside a load an order of magnitude longer
  than that is the user interrupting his own load.
- **Present**: one persistent cairo ARGB32 backbuffer, damage coalesced exactly
  as on Wayland, the damaged rects painted through `on_redraw_` and their
  BOUNDING BOX posted through `ANativeWindow_lock` + the spike's NEON R↔B
  swizzle, honoring the buffer's pixel stride and the (possibly widened) dirty
  rect `lock` hands back. The backbuffer is persistent rather than pooled
  precisely so a widened rect is always answerable. **The locked format is a
  hard gate**: exactly `WINDOW_FORMAT_RGBA_8888` and `RGBX_8888` are accepted —
  the two the swizzle is written for — and anything else logs the format and
  `abort()`s, a 16-bit buffer under a 32-bit row copy being memory corruption
  rather than a wrong picture (there is no producer for a conversion arm). The
  `setBuffersGeometry` request's refusal is reported but not fatal there; the
  lock is where the truth is. **The damage lives until the post succeeds**: a
  failed lock or a failed `unlockAndPost` keeps the rectangle, which is the
  only record of what the window has not been shown.
- **Touch**: `AMotionEvent` by pointer id straight into the core —
  DOWN/POINTER_DOWN → `touch_motion` for every ALREADY-LIVE pointer then
  `touch_down`, MOVE → `touch_motion` for every pointer in the event,
  UP/POINTER_UP → `touch_motion` for every pointer INCLUDING the lifting one
  then `touch_up`, CANCEL → `touch_cancel` — with
  `touch_frame()` closing every translated event, one AMotionEvent being one
  logical touch batch. Coordinates are pixel doubles, unscaled — a
  surface pixel is a panel pixel; since 2026-08-27 they are also translated by
  the content rect's origin on the way in (§12's note), so what the core sees is
  CONTENT pixels. **History samples are not replayed**: the core
  coalesces motion to the frame boundary anyway.
- **Keys**: one translated, and it is BACK. `AKEYCODE_BACK` is consumed WHOLE
  (both actions) and its ACTION_UP fires the seam's `CloseCallback` — the same
  hook the Wayland backend fires for the compositor's X — so BACK NOW ASKS THE
  UNSAVED-WORK QUESTION (architect 2026-08-29). A dirty tab gets the prompt, a
  clean one exits at once, and the exit road is `request_exit`'s own
  (`should_exit_` + `ANativeActivity_finish`), so the activity still goes —
  `run()` returns, `gui_main` returns, and `android_main` then services the
  glue until the framework's destroy has landed before it returns (2026-09-06;
  leaving earlier stranded the UI thread in `onPause` and ANRed the app).
  Until that ruling this arm returned 0 for every key: the framework's default
  handling finished the activity and no GUI close road ran, so a dirty session
  was torn down silently where the laptop's would have asked. The DOWN is
  consumed as well as the UP because the framework's own back handling runs off
  the UP after tracking the DOWN; DOWN repeats fire nothing. THE SYSTEM DESTROY
  is untouched and cannot ask — BACK asks, a destroy cannot — so a session
  killed from the task switcher still goes unasked. EVERY OTHER KEY
  returns 0: the hardware keyboard is closed for good (architect 2026-10-30;
  `on_input_event`'s key arm owns the ruling), and the road into the core's key
  path is `synthesize_key`, the on-screen keyboard's.
- **Mouse**: closed for good with the keyboard (2026-10-30) and consumed, not
  routed and not returned — a click that fell through would act on whatever is
  behind the activity.
- **Key repeat**: `set_repeat_info(25, kHoldBeatMs)`, hard-coded (architect
  ruling 2026-08-23) — Android advertises no cadence to a native activity, so
  the numbers are labwc's by convention: `<repeatRate>` 25 and `<repeatDelay>`
  600, the latter being `kHoldBeatMs` itself (575 for both until 2026-09-29).
  The rate read 30 until 2026-09-02, which was nobody's convention.

Stubs: the **clipboard's copy** is
one stored string in the process with a wall-clock stamp, never a system
clipboard write (architect 2026-10-29: Android 13+ chips every such write and
no app can turn it off), and the paste takes the newer of that string and the
system clip, read through `MainActivity.clipboardGet` / `clipboardTime`
(ClipboardManager is a Java surface with no NDK door); there is **no pointer
capture and no cursor road** at all (architect 2026-10-30: the pen and the
finger are the whole input; `input_core.h`'s head owns the rule);
**the title setters** store nothing (fullscreen, no titlebar);
**playback** was `playback_stub.cpp`, which answered `init() = true`, parked
the cursor where `play()` was asked to start, reported `is_playing() = false`
and gave the bound buffer's real domain extent (those are RANGE POLICY, not
audio facts, so zeros would silently collapse every range that consults them).
That file is DELETED — §11 replaced it with the real AAudio backend, and the
Android arm of the playback device is now `playback_aaudio.cpp`.

Two things the backend does that are not on the Wayland side at all:

- **stderr and stdout are redirected onto a pipe** whose reader thread turns
  each line into `__android_log_write` under the tag `warptempo`. The fix is at
  the file descriptor because the ~200 diagnostic sites across the GUI, the
  parser and the engine do not know what platform they are on and should not.
  The sink is **process-lifetime**, installed once behind a static guard: a
  second `android_main` (activity destroyed and remade) reuses the pipe and the
  thread already blocked in `read()` rather than stranding the first one's read
  fd. If the thread cannot be created the redirection is **unwound** — the
  original descriptors go back — so no diagnostic ever writes into a pipe with
  no reader.
- **`android_main` normalizes the environment before `gui_main`**:
  `XDG_CACHE_HOME`, `HOME` and `TMPDIR` to the app's private directory (the
  render cache is `XDG_CACHE_HOME`'s tenant), and `setlocale(LC_ALL, "C")` —
  see 10.4.

Font install failure is a **hard abort**, not a fallback: `install_fonts_or_die`
opens the font assets — the two files of gui_font.h's kGuiFontFiles (Liberation Sans
and its Bold since 2026-10-12; Tahoma, FreeSans and Nimbus Sans before),
copied by `build_apk.sh` from the repository's `fonts/` (since 2026-10-02;
Liberation from the host's package before) — installs them, and the install
ANSWERS whether each face is FT-backed and carries its em's glyph (the probe moved from this
caller into `gui_font_install_bundled` the same day, when the Wayland backend
became its second caller). A missing asset is a build defect with no runtime
producer, and painting silently in cairo's default face is worse than not
starting. `gui_font_bundled.cpp`'s own error arms are untouched — the abort is
the caller's.

### 10.3 The build branch

`if(WARPTEMPO_BUILD_GUI AND ANDROID)` in the root `CMakeLists.txt`. It
discovers no Wayland, xkb, JACK or wayland-scanner, and finds cairo / cairo-ft
/ harfbuzz / freetype2 through the M1 sysroot's own `.pc` files. **The branch
names no path**: `apk/configure.sh` passes `PKG_CONFIG_EXECUTABLE` (the
toolchain wrapper, which hard-forces `PKG_CONFIG_LIBDIR`) and
`FFTW3_THREADS_LIB` (the one dependency with no upstream `.pc`, whose
top-level `find_library` cannot search a sysroot the NDK toolchain file has
re-rooted). Target: `add_library(warptempo_gui SHARED …)`, static deps inside
`--start-group` (the freetype↔harfbuzz cycle) plus `aaudio android log m dl`,
`-Wl,--no-undefined`, and `-D__ANDROID_UNAVAILABLE_SYMBOLS_ARE_WEAK__`.

**THE LINUX TARGET IS BYTE-UNAFFECTED, and it was proved rather than asserted.**
The GUI's source list moved into one shared `WARPTEMPO_GUI_SOURCES` variable
both targets draw (the three per-backend arms — platform, face owner, playback
device — are named at each target; the face owner left the arms 2026-10-02, one
implementation on both, `gui_font.h`), so the two builds cannot drift into two
rosters. Re-configuring the desktop build across that change:
`CMakeFiles/warptempo_gui.dir/flags.make` is **byte-identical**, the object set
is the **same 70 objects**, and the link line's library list is identical in
content AND order. Only the ORDER of the object files on the link line changed
(the three arm objects moved to the tail), which cannot affect an executable
link of a complete object set. `cmake --build build -j$(nproc)` is green.

### 10.4 Device facts measured, and what they cost

| Fact | Value |
|---|---|
| Device | SM-X520 (Galaxy Tab S10 FE), Android 16; the app's GL is ANGLE on Vulkan 1.3.279 over the Samsung Xclipse 540 (the log's GL line, read 2026-12-08). THE AOSP SOURCES THESE NOTES CITE ARE TAGGED `android-15.0.0_r1`, A VERSION BEHIND THE TABLET: the late-frames study of 2026-12-08 found five of its saved tag-15 files byte-identical to a fresh fetch and re-read every function it relied on at `android-16.0.0_r1`; any AOSP reading here is level 3, Samsung's build being closed |
| Window handed to the activity | **2304 x 1440**, landscape, 1:1 with the panel (the SURFACE is always this, at every setting tried; from 2026-08-27 the WINDOW was the content rect the framework reports, which on an AWAKE panel EXCLUDED BOTH BARS — 60 px status bar, 96 px taskbar — LESS the 14 px of air added under the bar that evening, so **2304x1270 at (0,74)** under the architect's Screen zoom (override density 320); since 2026-10-01 the activity is full screen and the window is the whole surface again, §12.7) |
| Panel refresh (active mode) | **90 Hz** at most (60 and 30 also supported); the app pins **90 Hz** since 2026-11-16 (from 2026-08-27; 60 from 2026-11-14 to 2026-11-16); 280 dpi bucket / 248.8 real dpi |
| Backend tick | **5 ms** on this tablet since 2026-08-27 (was 8 ms; see below); DERIVED since 2026-12-11 (Tick 02, `bf7e0038`): half the working panel's period in whole ms, never over 5 (`tick_length_ms`) |
| Presented frame cadence during a continuous one-finger pan | **median 11.09 ms = 90.2 fps**, p10 11.06, p90 22.14 (≈1 frame in 10 doubles) — measured under the 90 Hz pin |
| Presented frame cadence under flat 45 (2026-11-16; 12 s a state, Motion smoothness Adaptive, the panel pinned at 90) | play at fine and at coarse zoom and FOLLOW play, MAGNIFY dark / lit: **45.5 fps**, every step 21-22 ms, none late (FOLLOW GPU p50 / max 10 / 12 ms dark, 11 / 14 lit); a pan at a landing **43.7 / 43.5 fps** (dark / lit), between levels **43.6 / 43.7**, 22 ms steps with one or two of 33 ms per 12 s (GPU p50 / max 11 / 14 dark and 11 / 13 lit at the landing, 15 / 16 and 20 / 21 between levels); an oscillating pinch **41.0 / 41.1 fps**, 22 ms steps with about twenty of 33 ms per 12 s, dark and lit alike (the dark pinch's GPU 15 ms, so not GPU-bound; he zooms with the pen's barrel and does not feel them) |
| WAV load (101 MB, 25.4 M frames) + 14-level peaks pyramid | 479 ms cold, **235–247 ms** with the peaks cache warm |
| Full PGHI target render, 7:36 output | **~8.7 s** |
| Stripped `.so` | 6.7 MB; APK 7.4 MB |
| DT_NEEDED | `libdl libm libaaudio libandroid libnativewindow liblog libc` — nothing to ship beside the app, no `libc++_shared` (`libnativewindow` since the 90 Hz pin below: `ANativeWindow_setFrameRate` lives there, not in libandroid) |

**The tick is 5 ms and the panel is pinned to 90 Hz (architect 2026-11-16; from
2026-08-27, which closed the mismatch this section used to record, to
2026-11-14, then 60 Hz to 2026-11-16).** The Wayland rule is "half the refresh
period": 90 Hz's half-period is 5.6 ms and the 5 ms tick is it rounded down,
kept through the 60 Hz pin, so the number stands (a faster tick only polls
deadlines and drives the scanner, never a wrong frame). SINCE 2026-12-11 (Tick 02,
`bf7e0038`; architect: "How can I make it so that next tablet, or that it's more
adaptive to the tablet's needs?") THE RULE IS THE CODE'S: `tick_length_ms` takes
half the beat's unit (the working panel's period where a vsync callback carried
one, else the vote's), rounds it down to a whole ms and caps it at 5, and
`retune_playback_timer` re-arms the timerfd where the unit moves, one line
`tick <n> ms` when the length changes: 5 on this tablet at 60 and at 90 Hz, 4 on a
120 Hz panel, 3 on 144 Hz, the faster arms never run on this panel.
`adopt_window` asks the window for the rate outright (`kPanelRefreshHz`):

```c
ANativeWindow_setFrameRate(window, 90.0f,
                           ANATIVEWINDOW_FRAME_RATE_COMPATIBILITY_FIXED_SOURCE);
```

(Since 2026-12-10 `kPanelRefreshHz` is gone: the rate is the panel's top rate read from the platform and re-read at every
return to the front, `g_panel_top_rate_hz`, 90 under Adaptive and 60 under Standard on this tablet, §18.11; the call above
is the 2026-11-16 one.)

90 Hz again on his word of 2026-11-16 ("I would say let's move to 90 Hz, and
let's also create a second category"). It was given up 2026-11-14 (his "Agree
to all") because the plate shader's lit cost under the whole-doubling fade does
not fit 90 Hz's 11.1 ms; THE BEAT answers that: every frame, whatever it draws,
is followed by one beat, `g_frame_beat` refreshes of the pinned panel, the device's
`frame_beat` (architect 2026-12-04: "Yes on the beat key."), THREE THE SAFE BEAT, no beat
named the default (architect 2026-12-08: "We can just name the safe one in the comments and
then let my config file name the default."; which one a device runs is its config's) — 33.3 ms, 30 a
second (architect 2026-12-03: "i lean 30fps with core",
so that the GPU finishes Magnify's lit frame with its core inside the beat,
§18.5; before it, from 2026-11-16, flat 45, two refreshes, 22.2 ms: "we don't
need anything to be at 90. If the scanner is going to be at 45, everything else
can be also pinned at 45"; the cost classes of earlier that day, three refreshes
for the costly frame and one for the cheap, folded into it on his "Good, I
agree."; the beat is no panel mode, the gate makes it on the 90 Hz pin; `2`, two refreshes, 22.2 ms, 45 a second, his to try; the
rule, the tolerance proof for both words and the measurements at `g_frame_beat`'s block,
platform_android.cpp). A hard-coded number is honest
here: **there is one device and it is pinned.** **The vote holds 90 Hz only
inside the system's range.** With no touch down the panel runs at the vote;
under a touch SurfaceFlinger's touch boost lifts it to the top of
DisplayModeDirector's range, which the system setting Motion smoothness sets
(`settings secure refresh_rate_mode`: 1 Adaptive, range 30..90; 0 Standard, top
60) and an app cannot lower — under Adaptive the pinned rate itself. Measured
2026-11-14, the vote then 60: under Adaptive an injected pan ran at 90 Hz with
the 60 vote standing, and the window's `setFrameRateBoostOnTouchEnabled(false)`
(API 35) changed nothing; under Standard the same pans ran at 60. So the tablet
is set to Adaptive (INSTALL.md, A new tablet, step 7); under Standard the panel
runs at 60 whatever the vote, every second refresh of it giving the same 30
(the beat's tolerance proof covers that panel), but the beat is counted, stamped
and measured on the 90 Hz panel, so Adaptive stays. The 90 Hz panel under flat
45 ran on the tablet 2026-11-16 (the table above, its last row); under flat 30,
§18.4's row 16. `FIXED_SOURCE` is the compatibility that asks
the display to run AT the rate rather than at a multiple it finds convenient;
the panel is variable-refresh, and a program that paints only on damage
otherwise reads to the system as "hardly ever" and lands on 60. The call's
return is LOGGED and nothing else: it is a request, the system may refuse it
(battery saver, thermal cap, another window), and a refusal costs frames rather
than correctness — so there is no error arm and no fallback, exactly as the
buffers-geometry refusal beside it has none. `ANativeWindow_setFrameRate` landed
in API 30, which is minSdk, so no `__builtin_available` guard is owed — but it
lives in **libnativewindow**, not in libandroid, so the root `CMakeLists.txt`'s
Android link list grew `nativewindow` beside `android` (most of the
`ANativeWindow_*` surface this backend uses is re-exported by libandroid, which
is why the line was not needed until now, and `--no-undefined` made the absence
a build failure rather than a launch-time surprise).

**Observed:** `ANativeWindow_setFrameRate(90, FIXED_SOURCE) -> 0` in the log on
every window adoption (three per launch: init's, plus the two the glue's
INIT_WINDOW / CONFIG_CHANGED pair produce), and `window 2304x1440, tick 5 ms`. (As observed then; since
2026-12-06 the bridge posts INIT_WINDOW and WINDOW_RESIZED alone, and no CONFIG_CHANGED arm stands.)
The panel-side effect — whether SurfaceFlinger actually holds the mode at 90 —
is NOT verified: the tablet's book cover was shut for this session's whole
drive, which dozes the display, so `dumpsys SurfaceFlinger` reports the doze
mode and no screenshot is obtainable. The measured pan cadence in the table
above (median 11.09 ms) was already 90 fps before the pin, so the pin's value is
in what it prevents rather than in a number this session could re-measure.

**The pin does not outrank the idle timer (2026-11-13, sessions 116..118).**
Measured since: SurfaceFlinger drops the panel 90 -> 30 Hz once no layer has
presented for 250 ms, and the first frames after it land at 30 Hz cadence;
neither the `setFrameRate` vote above nor a preferred display mode holds it
(`min_refresh_rate` would, but no app may write it). A THIRD ROAD KEEPS IT AWAKE
WHILE THE PEN OR A FINGER IS AT THE CANVAS (2026-12-01; measured that day: the
panel at 30 Hz 344 ms into a contact held still, about 245 ms after its last
frame; the owner is `kDisplayKeepAliveFastStopMs`'s block). TWO ROADS KEEP IT AWAKE
WHERE THE SCANNER IS ABOUT TO RUN (architect 2026-11-16, the beats, reversing
their retirement of 2026-11-15 under the single 30-frames cadence: "the whole
point would be that the scanner would be the one thing that gets the special
treatment. And the keep alives are about the scanner, in particular the AB
audition and the frantic play press"; the scanner takes the panel's own rate
again, so its first beat after a rest is seen again): the brief window after a
fast Stop — a Stop landing within 1000 ms of its Play arms a sparse keep-alive
for 1500 ms past that Stop, one clock-cell frame that changes no pixel after
one keep-alive period without a present (`GuiPlatform::display_keep_alive_ms`,
`display_keep_alive_due`; since 2026-12-11 four fifths of the panel's idle
timer as the build states it, `ro.surface_flinger.set_idle_timer_ms`, 250 on
this tablet and so 200 ms, the measured 200 where a build states none, read
once at init, `read_display_keep_alive_ms`), each such Stop re-arming it — and the A/B audition's
rests, the clock cell damaged every tick (main.cpp's "A REST KEEPS THE PAINT
CLOCK RUNNING"); both frames on the beat like any other. Everywhere else at rest
the app presents nothing, and the first frame after a rest may land a refresh
late, accepted. The forms not taken: a keep-alive at every vsync (~46 % app /
~53 % SurfaceFlinger, session 33) and the permanent sparse one (90 Hz held at
rest for about 11 % battery, session 117, under the 90 Hz pin). The facts
(measured 2026-11-13 under the 90 Hz pin that stands again) and the ruling live
at `kDisplayKeepAliveFastStopMs` (playback_lifecycle.h); the idle fact at the
beat's block (`g_frame_beat`, platform_android.cpp).

**`C.UTF-8` vs `C`.** bionic starts a process in `C.UTF-8`, so
`verify_c_numeric_locale` (locale_check.h) — a pure tripwire on Linux, where a
process starts in `C` — refused to run at all. This was the first thing the port
hit on the device. The two locales are the same locale numerically (bionic
supports only C, POSIX and C.UTF-8), so `android_main` calls
`setlocale(LC_ALL, "C")` before `gui_main`: the platform's way of SPELLING the
invariant the desktop gets for free, not a relaxation of it. The tripwire's real
job is intact — a library that moves the locale after that line is still caught.
**locale_check.h's comment still says "Nothing in this program calls
setlocale", which is now stale by one caller.** It was left alone deliberately
(out of this brief's edit ceiling) and is owed a one-line amendment.

### 10.5 What was driven on the device, and what worked

All through `adb shell input touchscreen …`, screencapped before and after and
compared pixel-for-pixel.

- **The seven-lane top strip, the waveform and the bottom row all paint**, at
  `gui_scale=175`, correctly coloured — the R↔B swizzle is right (the waveform
  is kdenlive's teal, not orange), the marker flags are the right purple, the
  lane text is black on the flags and #fcfcfc elsewhere, the Breeze icon row
  renders whole, and the monospace clock is monospace. The overview strip, its
  viewport box and its playhead tick are all live.
- **A chrome button acts at the LIFT** — the row-1 view selector switched
  T+P → S+W.
- **A plain tap on the waveform's UPPER half places the playhead** (clock and
  playhead line both moved, the selection dropped).
- **A plain tap on a marker flag selects it and lands the playhead** at the
  press — the flag brightened, the clock moved to the marker, and the tab row's
  resolved readout appeared.
- **A one-finger drag on the waveform pans** (the phone model): 800 px of drag
  moved the viewport ~8 s and the overview box with it; the playhead and the
  selection stayed put, the camera not being a movement.
- **A 700 ms motionless hold converts to the region gesture** and its begin
  seats the playhead — which also proves the disambiguation deadline
  (`kTouchRegionHoldMs`) is being polled off the timerfd through
  `GuiInputCore::tick()`. (A record of that pass: the region hold, its
  deadline and the stillness rule are retired, architect 2026-11-07, session
  87. Today the sweep is the TRIM lamp's — lit, a single contact's drag that
  crosses the slop on the waveform with no barrel is the trim sweep from its
  down point — and no touch window carries a deadline; `tick()` samples the
  key repeat alone.)
- **The overview strip's outside-the-box press teleports at the press.**
- **BACK leaves the activity cleanly** (no crash, no ANR) and a relaunch runs
  `android_main` a SECOND time in the same process and comes up identical —
  the destroyed-and-remade path exercised for real. WHAT IT DID NOT DO on this
  pass was raise the unsaved-work prompt: BACK was not the GUI's close road
  then, so a dirty session went with the activity. THE RULING LANDED 2026-08-29
  and BACK is that road now (the key note above): the press reaches the key arm
  exactly as it did here — which is what this trace proves, the legacy
  `KEYCODE_BACK` dispatch being alive on this One UI build for a target-34
  activity that declares no `enableOnBackInvokedCallback` — and the arm fires
  the close callback instead of handing the key back. Unverified on glass since
  the change: the prompt itself.
- **The target-view preview render ran the full PGHI engine on the tablet**
  unprompted at startup (the pushed `.settings` carries `active_audio_view=T`),
  all three passes, `[success]`.

Not verified, and why: **the two-finger pinch zoom could not be injected.**
`adb shell input` has no multi-touch form, and raw `sendevent` on
`/dev/input/event10` is `Permission denied` on this unrooted device. The Nav
phase itself IS proved by the single-finger pan, which runs the same
`deliver_touch_nav_frame` with the pinch arm structurally false; only the ratio
arm is unexercised. It belongs to the architect's own glass pass (M3c) anyway.
Also unexercised for lack of a producer: audio (M4), keys (M5), git (there is no
`git` on the device, so the history prefetch reports unavailable on its worker
and nothing else notices).

### 10.6 Deliberate limits, not defects

- **The system taskbar overlaps the bottom row's right half.** The activity is
  fullscreen under `Theme.NoTitleBar.Fullscreen`, which hides the status bar
  only; hiding the navigation/taskbar is Java-only (immersive mode), which is
  out of M3's scope and on the same list as SAF and the clipboard.
- **The `.settings` of a pre-2026-08-26 project was load-fatal** at this pass —
  it carried no `waveform_magnification_level=` line and every key was
  required. The pushed copy had the line hand-added at its `kSettingsOrder`
  position alongside `gui_scale=175`; `projects/` was not touched. This is the
  standing no-migration convention, not an Android problem. (The key LEFT THE
  SCHEMA on 2026-09-14 with the per-marker magnification — a `.settings` still
  carrying it is load-fatal now, the same convention the other way round.)
- **`libaaudio.so` is in `DT_NEEDED` and nothing calls it yet.** It is linked
  ahead of M4 deliberately; `--as-needed` is not passed, so the reference
  stands rather than silently disappearing and reappearing between milestones.
- **A backgrounded activity keeps ticking.** The timerfd is the loop's one
  wakeup and it does not stop at `APP_CMD_TERM_WINDOW`, so a task-switched-away
  app wakes 125 times a second to paint nothing (`paint_one_frame` no-ops with
  no window) until Android's own cached-app freezer stops the process. Left as
  it is for M3 — suspending and re-arming the timer on the window edges is a
  behaviour change to the ONE wakeup and wants the architect's word. *(The
  second wake source of 2026-10-14, the vsync callback, is never posted
  without a window, so it adds nothing here.)*
- **The NDK's stock `android_native_app_glue.c` is compiled in place** (r29's
  `process_input` already drains with a while loop, so there is no fork to
  maintain) with `-Wno-unused-parameter` scoped to that one file — it is
  third-party source this project does not own and must not edit, and the
  product's own warnings should be the only ones in the log.


## 11. Sound — the AAudio playback backend (M4, 2026-08-26)

The stub is gone. `GuiPlayback` now has two real implementations over one
engine, and the tablet plays.

### 11.1 The shape: one engine, two devices

`playback.cpp` was one class holding two layers, exactly as `GuiPlatform` was
before §10 split it. M4 split it the same way:

- **`src/gui/playback_common.{h,cpp}` (NEW, portable)** — `GuiPlaybackState`
  (the borrowed buffer, the domain offset, the range, the cursor, the predictor
  anchor, the speed word, the `playing` flag, the audio-thread fractional
  cursor, the pending-start handoff) plus the AUDIO-THREAD RENDER BODY and
  every main-thread helper the public methods were: bind-and-validate, publish-
  play, resync, set-speed, cursor, cursor-precise, the domain accessors,
  rebind. This is the engine, and it is the same object code on both platforms.
- **`src/gui/playback.cpp`** keeps the JACK client alone: open/close, the
  process and sample-rate callbacks, `stop()`'s cycle-counting fence.
- **`src/gui/playback_aaudio.cpp` (NEW)** is the second device half: one AAudio
  output stream, its data and error callbacks, `stop()`'s state-machine fence,
  and the disconnect rule.

`playback.h` — THE CONTRACT — declares exactly what it declared before, and so
does every consumer (its head and `stop()` comments were reworded afterwards to
name BOTH devices where they had named JACK alone; no clause changed meaning).
`playback_lifecycle.*`, `ab_audition.*` and the ~30 `playback.` call sites
needed no edit at all: the split is entirely below the public API.

### 11.2 The rate: one multiply, and it was already there

The render body already advanced its fractional source position by
`source_rate / output_rate` per output frame — the JACK graph rate had
been in that increment since the graph was allowed to differ from the source.
(It carried a `speed *` factor on top of that ratio until `playback_speed`
retired whole on 2026-08-27, varispeed and all; the ratio itself is what the
extraction was about and is unchanged.)
Extraction therefore renamed `jack_rate` to `output_rate` and changed no
arithmetic: on JACK it is the graph's rate, on AAudio the rate the stream was
GRANTED. The fractional read the body already performs IS the resampler; no
second one was added, and none is wanted (the architect's standing ruling: the
audition resample is preview-inaudible, nothing vendor-dependent).

`output_rate == 0` is the SUSPENDED device on both backends — silence and a
held position in the render body, a held cursor in `cursor()` — which is
exactly what `playback.h`'s graph-suspension clause already promised, and what
the AAudio error callback now sets.

### 11.3 The numbers the device grants

Logged once per open, and better than §10's spike measured with
`PERFORMANCE_MODE_NONE`:

```
Audio backend: AAudio, output_sample_rate=48000, source_sample_rate=44100, channels=2
AAudio granted: burst=96, buffer=192, perf=LOW_LATENCY, sharing=SHARED, deviceId=2, hwRate=48000
```

**LOW_LATENCY IS GRANTED on the speaker**: burst 96 (2 ms) and a two-burst
buffer of 192 (4 ms), against the spike's 960/1920 (20/40 ms) under
`PERFORMANCE_MODE_NONE`. `hwRate == getSampleRate() == 48000` says the
framework is doing NO resampling under us: the 44100→48000 ratio in the render
body's own increment is the only one in the chain. `dumpsys media.audio_flinger`
shows the stream as `MMAP_PLAYBACK` / `AUDIO_OUTPUT_FLAG_MMAP_NOIRQ`, which is
the low-latency path being real rather than nominal.

Every setter is a REQUEST and the granted value is read back. Only the FORMAT
and the CHANNEL COUNT are refused over (`PCM_FLOAT`, 2) — the render body
writes interleaved stereo floats and has no other shape. The rate is asked for
as `AAUDIO_UNSPECIFIED` deliberately: asking for 44100 on 48 k hardware only
moves the resample into the framework.

### 11.4 The stop fence waits only on our own code (2026-11-26)

`playback.h` says `stop()` returns only once no audio callback is inside the
bound buffer. THE PROOF IS THE CALLBACK'S OWN MARK, stated once at
`GuiPlayback::stop()` in `playback_aaudio.cpp` (the noise voice's protocol,
which this mark first copied, left with the noise voice 2026-11-29, send FFF):
the data callback stores `Impl::in_callback` true as its
first act and clears it at every exit, and its gate's one load of the session
word follows that store; `stop()` lowers the playing bit and then waits while
the mark reads true. All four operations are `seq_cst`, so either the callback
read the bit down (it writes silence and reads no sample) or `stop()` sees the
mark and waits until that callback has left. The wait is made of our own
callbacks' runtimes alone — ordinarily one, nothing when no callback is
inside, and no future callback is needed to end it — and NO STATE OF
THE DEVICE CAN EXTEND IT: a stream that stops calling, a dead stream or none
leaves the mark down.

THE REASON IS THE CAR'S STALL OF 2026-11-26 (architect: "stop() waits only
while our own callback is inside, never for the device to call again"). He
toggled the Bluetooth codec until the car missed a switch; Android's audio HAL
retried the A2DP start until its Bluetooth stack gave the car up, 15 s after
the unanswered request (all three stalls of that day ended so: §11.4b), and
through the run the keep-alive stream stayed STARTED, was never marked
disconnected, and its data callback was simply not called. The fence of that
day counted callback invocations (two after the lowering, with an escape on a
dead or terminal stream), so RELEASE's `stop()` waited on the screen thread
until the stall ended: 10 s from the press, Android's "isn't responding"
dialog at 14:33:25.787 ("Waited 10001ms"), the one freeze. A proof that needs the device to
call again can be held by the device; the mark needs only our own code to
leave.

THE PROOF ON THE TABLET (the car test of that evening, the same stall met
again: §11.4a's missed codec switch). RELEASE pressed 14 s into it, the stream
started and uncalled since it began, ran its stop request and its close in
2 ms (20:57:11.751 to .753), and Android showed no "isn't responding" dialog.

(The fence that drove the STREAM STATE MACHINE — `requestStop` at every stop,
`requestStart` at every play — is what §11.4a rules out.)

### 11.4a The stream never stops between plays: the car's stutter (2026-08-27; the reason as the architect gave it 2026-11-26)

THE STREAM IS OPENED ONCE, STARTED ONCE AND NEVER STOPPED BETWEEN PLAYS. It
starts at open (`init`, and the reopen after a disconnect) and is stopped only
where it is about to be CLOSED — shutdown, the dead-stream reopen and RELEASE's
press (below), all in `close_stream`, which holds the file's one remaining
`requestStop`. (An `init` with RELEASE seated lit opens no stream.) Between
plays the callback's `playing` gate writes silence and never reaches the render
body. The cost is a running stream on an already screen-on tablet (a few mW, no
wakelock change), accepted.

THE REASON IS THE CAR'S STUTTER, AND NOTHING ELSE (architect 2026-11-26: "What
is known is the audio, the car has a stutter, I guess is a better way to
describe it, when connecting to Bluetooth, and the Keep Alive prevents that."
"I don't recall if the headphones had a crackle, but the car definitely did."):
over the car's Bluetooth link every play on a stopped-and-restarted stream
stutters throughout, while a fresh continuous stream is clean for hours (the
2026-09-12 evidence; the lifecycle block at the head of `playback_aaudio.cpp`
carries it).

THE 2026-08-27 CLICK IS NO PART OF THE REASON. The stream was first kept
started on that day's glass note — "When I click the lower half of the waveform
I hear a little click sound, like a keyboard's haptic click, behind the
waveform" — read then as the stream's start transient. His word 2026-11-26: it
was a separate event, "not a pop or a click in the sense of a audio
discontinuity", "not a connection dropout", its date and device uncertain ("I
wouldn't really put too much concern on it"). Nothing here claims that a
stream's start is audible or that the keep-alive cures a click.

STARTING THE STREAM PER PLAY ON THE ORDINARY PATH IS RULED OUT (architect
2026-11-26). The proposal: performance mode NONE, the mixer's own start and
stop with fades, as a media player's, so the Bluetooth link would idle between
plays. His test in the car, with a media player that does exactly that: "in the
tablet on the car, and I just tried YouTube, and after about 10 seconds that
crackling would come back. And yeah, so it's not a viable option." It repeats
the 2026-09-04..12 experiment (the render player's rest stopping the stream,
`1e7998ad`, reverted `465bb89f`) and an idle link would have to be woken at
every play.

THE CAR'S CODEC IS SWITCHED WITH THE STREAM CLOSED: RELEASE (architect 2026-11-26;
the runbook's steps are INSTALL.md's "Bluetooth in the car"). The car's head unit
offers AAC and SBC, he wants SBC there, and the tablet always connects on AAC.
With this app open and RELEASE dark the
link always streams: the stream the keep-alive holds running, carrying silence between plays
(2026-11-29, send FFF: the noise bed that also rode it while audible is gone, and the
stream carries silence alone). The switch (Developer options, HD audio
off) is made with that stream closed, so nothing of the app is on the link
while the codec changes (what the switch is and what the car does with it:
the paragraph after this one). Closing the app does that (his test in the
car, 2026-11-26: "it worked") at the cost of a saved state and the session's
undo history ("closing the app feels like sort of a hack"), so the app has a
lamp for it, RELEASE (Release Sound Device, the top icon row, before NOISE until
2026-11-29, send FFF, which removed NOISE: now the lamp after TIPS;
`GuiPlayback::release_device`): ONE PRESS STOPS WHATEVER PLAYS, CLOSES THE
DEVICE STREAM AND LIGHTS THE LAMP — the dead-stream state entered on purpose —
AND THE LAMP GOES OUT, THE STREAM REOPENED AND THE KEEP-ALIVE WITH IT, AT THE
FIRST OF the app's return from another screen (the window's focus regained
after a loss seen while lit; since the port of 2026-11-29 the activity's resume
after a pause seen while lit, §17.3), a play (every road that reopens a dead stream;
NOISE's wake was one until 2026-11-29, send FFF, and nothing replaces it), or a
second press. No timer; a sticky lamp, the fifth word of
`lit_lamps`. It is no standing mode: the stream started per play stays ruled
out (above). Nothing else on the
tablet does it: the per-device optional-codecs flag behind the HD audio switch
is ignored at connection by Samsung's Bluetooth service, stock Android would
honor it only by the same post-connect switch the car sometimes misses, and AAC's codec
priority can be overridden only with root.

WHAT THE SWITCH IS, AND WHAT THE CAR DOES WITH IT (the tablet's log of the car
test, 2026-11-26, 20:56 to 20:58, send VV installed; this section first read
the car as REFUSING a codec change on a streaming link, which that log does
not show). EVERY CODEC CHANGE IS ANDROID'S OWN RECONFIGURATION, the same
sequence whether or not the link streams: AVDTP SUSPEND (only if the stream is
started), CLOSE, a new SETCONFIG, and START once the car has answered it. The
car never sees a codec change on a started stream. Nine switches that evening:
one with RELEASE lit (the SETCONFIG answered in 71 ms) and eight with the
app's stream running, the app in the background (five of them with the piece
playing). THE CAR ANSWERED SEVEN OF THE EIGHT in 7 to 54 ms, the sound back
0.09 to 0.25 s after it stopped, AND ONCE NEVER ANSWERED: the SETCONFIG sent
at 20:56:57.605 got no response, the car sent a SETCONFIG of its own 7.4 s
later (not taken: the stack was mid-reconfiguration), and ANDROID'S BLUETOOTH
STACK GAVE THE CAR UP 15.001 s AFTER ITS REQUEST (20:57:12.606: it closed the
signaling channel itself, `STR_DISC_FAIL`, the source disconnected), a timer
and not a reaction to anything the app did — RELEASE had closed the app's
stream 0.85 s before. The car connected again 7.3 s later, after one failed
try, and sent Play, as it does about a second after every connection. Nothing
on the tablet's side tells the missed switch from the seven that took: the
same sequence in the same order, the app in the background with its stream
open in all eight. The log does not see the air, so why the car missed is
not known. THE LOG'S `notify_start_failed` LINES ARE NOT THE CAR REFUSING
ANYTHING: while the reconfiguration is unfinished the stack rejects its own
audio side's start request (`bta_av_start_rejected`, nothing sent to the car),
the audio HAL retries about 28 times a second, and the app's stream stays
started and uncalled — two to six such lines in a switch that takes, 416 in
the fifteen seconds of the one that did not (the stream's
frame count says 14.4 s of its 55.8 s went uncalled). WHAT RELEASE DOES IN THE
CAR, then: the app's stream is not on the link during the switch, so none of
that reaches the app. NOT ESTABLISHED: that an idle link spares the car's miss.
THE MISSES BY LINK STATE over both of that day's tests, thirteen switches: the
app's stream live 10, missed 3; RELEASE lit 3 (14:33:59, 14:35:42, 20:56:13),
missed 0; his own test with the app closed, "it worked". Not proof (three
clean tries at a three-in-ten rate happen one time in three), but every miss
was on a live stream. The afternoon's two misses ended as the evening's did,
Android's timer 15.0 s after the request (§11.4b). The car also dropped the
link once by itself with no switch pending (14:35:05.293, `BTA_AV_CLOSE_EVT`
in state Opened). AFTER RELEASE THE LINK STREAMS ON FOR 3.0 s: Android's output goes
to standby that long after its last stream closes (the close at 20:56:09.277,
the link's SUSPEND at 20:56:12.273).

A step-shaped click at a play START — the render body beginning mid-waveform at
whatever sample sits there, with no ramp — is a different thing and is
untouched.

### 11.4b The device worker: built and removed (2026-11-26)

BUILT in send VV (`3f0c022c`), REMOVED the same night in send XX, the stop
fence of §11.4 kept: the source is back to `572df9a5`'s. What it was: every
AAudio control call (the builder, `openStream`, `requestStart`,
`requestStop`, `close`, and the underrun line's two `getXRunCount` reads) ran
on one device worker thread; the screen thread waited for a job's answer at
most `kDeviceJobWaitMs`, 1000 ms, and past it the device was PENDING until
Android answered — the sound keys greyed, the card "Sound device is not
answering", the answer adopted at the next tick, no queued play.

WHY IT WENT (architect 2026-11-26: "if the car cannot produce it, why even
bother with it? We could just leave it, or if possible, maybe we can even
remove the pending road. I use only 2 devices, the car and the headphones, and
neither produces it."). The tablet's two logs of that day (the afternoon's
toggling and the evening's car test):

- THREE STALLS (14:32:36 and 14:33:10, 20:56:57), each the car not answering
  the `SETCONFIG` of a codec switch, EACH ENDED BY ANDROID'S OWN TIMER 15.0 s
  AFTER THAT REQUEST (15.009 s and 15.001 s measured; the first about 15.02 s,
  its request before the log's buffer). The afternoon's exits read
  `bta_av_rcfg_failed` then `API_CLOSE RCFG -> CLOSING`, the evening's
  `STR_DISC_FAIL RCFG -> INIT`.
- THE ONE FREEZE WAS THE OLD STOP FENCE (§11.4): in the second afternoon run
  RELEASE's lift was read at 14:33:15.780 and its stop reached `requestStop`
  at 14:33:25.794, 61 ms after the stall's end; Android's dialog came at
  14:33:25.787 ("Waited 10001ms"), and his Close at 14:35:20 ended the session.
- NO SOUND-DEVICE CALL WAS EVER SLOW: every open, start, stop request and close
  in both logs answered within 265 ms (the speaker's MMAP open; Bluetooth's
  opens 10 to 63 ms), and the stop request and close made inside the evening's
  stall in 2 ms (20:57:11.751 to .753). AN OPEN INSIDE A STALL WAS NEVER MADE,
  by the app or by any other audio client, and the pending road never ran.
  Reaching it takes a missed switch, RELEASE, then a second sound press inside
  the same fifteen seconds (or a miss with RELEASE lit: none in three); without
  the worker its worst case is a freeze bounded by what remains of the fifteen
  seconds.

WHAT CAME BACK WITH THE RESTORE: every device call on the screen thread
(`start_stream`, a refused start retried at the next play; `close_stream`);
the underrun line's two reads there (`report_xrun_count`: on the Legacy path,
Bluetooth, `AudioTrack::getUnderrunCount` takes `AudioTrack::mLock`, which the
track's callback thread holds across its own binder calls while it restores
itself, so in a stall a Play or a Stop could wait on it — accepted with the
rest; Android's source at android14-release, android15-release and main, read
2026-11-26); `device_absent` as the faces' read. NOT TO BE RE-PROPOSED WITHOUT
A LOGGED DEVICE CALL PAST A SECOND (closed_questions.md).

### 11.5 The disconnect (UNTESTED ON HARDWARE)

The KA17-unplugged case. The error callback writes four atomics and logs —
NO AAudio call, which is Google's own rule for that thread. It marks the stream
dead, clears `output_rate` (so the cursor holds, the graph-suspension clause)
and clears `playing` (so the run loop's next tick reads a natural end and tears
the scanner down through the product's one stop body). The NEXT `play()` closes
the dead stream on the main thread and opens a new one — at the NEW device's
granted rate, so the rate ratio is recomputed per open and a 44.1 k DAC would
simply make the ratio 1.0 with no other edit.

NOTHING RECOVERS BY ITSELF: no auto-resume, no reconnect timer, no retry
machinery. The user presses play again. That is the wind-down policy's answer
for a rare, loud fault, and it is also why this backend needs no detached
thread where the spike had one — it never closes from a callback thread
because it never closes there at all.

**This path could not be exercised**: one USB-C port, and the cable is the adb
link. It is reasoned, not observed.

### 11.6 What was driven on the device

APK installed over the §10 project (`/sdcard/Android/data/com.warptempo.gui/
files/`, `active_audio_view=T`), the target preview
rendered by the on-device engine at startup as before. THE RUN PREDATED
`playback_speed`'s RETIREMENT (2026-08-27): the sidecar of that day also
carried `playback_speed=0.7`, which is why the clock readings below run slow.
A `.settings` carrying the key today is unknown-key fatal in both products.

- **The transport row's PLAY button, tapped by coordinate**, starts playback:
  the glyph swaps to STOP and the clock advances (03:48.278 → 03:50.681 across
  a screenshot burst, ~0.7× wall clock as that day's speed setting asked).
- **`dumpsys media.audio_flinger` shows the live stream**: `MMAP_PLAYBACK`
  thread, `Sample rate: 48000 Hz`, `Standby: no`, `Attributes: content type 2
  usage 1` (MUSIC/MEDIA, the two we asked for), `Track: com.warptempo.gui`.
- **A second tap stops it**: the glyph returns to Play and the clock returns to
  the RESTING cursor, which the audition never moved.
- **THE NATURAL END STOPS PLAYBACK.** Started 2.3 s before the target buffer's
  end, the scanner ran 07:33.823 → 07:35.765 (exactly `domain_end`), then the
  transport fell back to Play and the clock to the resting 07:33.445 with no
  further input. NOTHING LOOPS, on the second platform.
- **A cold start after a 20 s idle works**: the service puts an idle MMAP
  stream into standby and unmaps its memory; the next tap starts it clean.
- **No error line from the product** across any of it.

**NOBODY HEARD IT.** These are screenshots, logs and audio-server state — the
architect listens, on the panel, and that check is his.

### 11.7 Two findings from the drive

- **THE SYSTEM TASKBAR EATS THE WHOLE BOTTOM ROW, not its right half.**
  §10.6 recorded the taskbar as OVERLAPPING the bottom row's right half. It is
  worse: the taskbar's window takes input across the FULL width, so an injected
  tap on the transport buttons at the row's far LEFT — where the taskbar paints
  nothing and the app's own glyphs are plainly visible — never reaches the app.
  Hiding the taskbar is not enough on its own; the navigation bar that replaces
  it captures the same band. Only forcing immersive mode from outside
  (`settings put global policy_control immersive.full=com.warptempo.gui`, set
  and then DELETED again for this pass, with `task_bar` restored to 1) freed
  the row. **The bottom row is the modal surface and the transport**, so this
  is not cosmetic — it makes the immersive-mode Java sliver load-bearing rather
  than nice-to-have, and it is the strongest argument yet on M6's list.
- **`AAudioServiceStreamBase: start_l() the stream is standby, return
  ERROR_STANDBY`** appears once in the SERVICE's log when a long-idle stream is
  restarted. The client library handles it itself (`exitStandby` and retry) and
  playback ran correctly through it, so no code answers it here: adding an
  `AAudioStream_exitStandby` call would be backstop machinery for a fault the
  platform already absorbs, and a start that genuinely failed already closes
  the stream so the next press reopens it — one silent lost press, then sound.

### 11.8 The Linux path is untouched

The extraction was proved rather than asserted: every moved body was extracted
from the pre-M4 `playback.cpp` and diffed statement-for-statement against
`playback_common.cpp` under a declared rename list. The engine bodies — the
render body, the predictor, `cursor`/`cursor_precise` (2026-11-16: `position_at`
in its place, the scanner's position at its frame's own time), rebind, speed, resync —
come out EMPTY. The deviations are five, all declared: the two output-layout
reconciliations (the silence memsets become one helper and the sample write
gains a stride, so one body serves JACK's de-interleaved ports and AAudio's
interleaved buffer), the JACK-only fence/port fields staying in the JACK
backend, `play()` becoming a bool so a backend knows whether to start its
device, the `unique_ptr` null guards staying in the public methods, and one
OBSERVABLE diagnostic change: the rejected-channel message dropped the word
"JACK" ("Unsupported channel count for playback"), the refusal being the shared
engine's on both devices rather than any one device's — recorded at the site in
`playback_common.cpp`.

The Linux target's `flags.make` is byte-identical and its object set gains
exactly one entry, `playback_common.cpp.o`. `libaaudio.so` stays the only new
`DT_NEEDED` — it was linked ahead of M4 in §10 and now something calls it.


---

## 12. The Java sliver — immersive mode (2026-08-26)

*(Since the port of 2026-11-29 / 30 the activity is an `AppCompatActivity`: §17. The port showed the system's bars; since 2026-12-08 the main page hides them again, sticky as in §12.7 (the transient behavior, a swipe showing them for a few seconds over the status row of the app's own), and since 2026-12-09 the full-screen pages hide them too; the default behavior, opaque, was measured and taken back the same day (One UI's task handle composed on the GPU at every touch): the rule and its measured reason are `MainActivity`'s class comment. This section is the record of the NativeActivity sliver.)*

> **IMMERSIVE MODE WAS RETIRED THE NEXT DAY** (architect 2026-08-27) as a
> reversible experiment — one commit a later `git revert` undoes whole. The
> status bar and the taskbar now SHOW permanently, like any ordinary app: on
> the glass a swipe brought the taskbar's icons up OVER the app with no
> background of their own (§12.5's "the transient bars behave" — Android's
> behaviour, not ours) and it read as a bug, and the waveform is plenty tall
> enough to lose the bars' height. THE STATUS BAR'S COLOUR WAS THEN CLAIMED
> LATER THE SAME DAY (§12.6 below): showing permanently, it reads as this
> window's title bar, so the sliver paints it `kRedesignRowGround` from the
> architect's labwc theme; the taskbar's colors stay the system's. What changed: `hideSystemBars()` and both
> its call sites are gone with the `onWindowFocusChanged` override,
> `setDecorFitsSystemWindows(false)` became `(true)`, and the activity's theme
> is `Theme.NoTitleBar` rather than `.Fullscreen`, and **`targetSdk` stepped 35
> → 34**. That last one is the load-bearing half and it was measured, not
> reasoned: with `setDecorFitsSystemWindows(true)` installed and NO
> `policy_control` override on the device (`task_bar` = 1), the startup log
> still said `window 2304x1440` — Android 15 lays a target-35 window out
> EDGE-TO-EDGE whatever the app asks for, and `NativeActivity` hands the native
> side the WINDOW's own surface, so the taskbar sat over the bottom row exactly
> as §11.7 measured. At 34 fitting the insets is the platform's own default. The
> 35-era opt-out is the `windowOptOutEdgeToEdgeEnforcement` THEME attribute,
> which needs a `res/values` style and an `aapt2 compile` step this APK has
> never had; 36 was never a candidate (Android 16 revokes `screenOrientation` on
> a screen this size). The COMPILE platform stays `android-35` — the only jar
> installed — because the runtime gates on the stamped target, not on the jar:
> `WT_TARGET_SDK` and `WT_PLATFORM_SDK` are two numbers in
> `deps/toolchain/00_env.sh` now.
>
> **AND 34 DID NOT SHRINK THE WINDOW EITHER** — the log still said
> `window 2304x1440` — which is where `dumpsys window` settled the design. The
> app window's frame is the whole display BY CONSTRUCTION: `mAttrs fl=1810180`
> = `FLAG_LAYOUT_IN_SCREEN | FLAG_LAYOUT_INSET_DECOR | HARDWARE_ACCELERATED |
> SPLIT_TOUCH | KEEP_SCREEN_ON`, `Frames: frame=[0,0][2304,1440]`. "Fitting the
> system windows" is DecorView PADDING, and a `NativeActivity` never sees it
> because it takes the WINDOW's own surface (`Window#takeSurface`). The inset
> area reaches native code as the CONTENT RECT instead. THE DUMPSYS RECORD OF
> THAT MEASUREMENT: `mAppBounds=(0,0-2304,1356)`, `InsetsSource statusBars
> frame=[0,0][2304,53] visible=true`, `InsetsSource type=navigationBars
> frame=[0,1356][2304,1440] visible=false` (= the taskbar's 84 px band), and a
> `tappableElement` source on that SAME frame with visible=true. So THE
> CONTENT RECT IS THE WINDOW, implemented in the backend: `APP_CMD_CONTENT_-
> RECT_CHANGED` is handled, `adopt_window` re-reads the rect on all four window
> commands, `width()`/`height()` are the rect's, the origin is ADDED at the one
> blit (`present`, which also fills the two bands with `kRedesignContentGround`
> — the TOP band takes `kRedesignRowGround` since §12.6) and SUBTRACTED at the
> one touch decode, and nothing above the seam learns it exists. The startup
> line carries both now:
> `window 2304x1268 at (0,76) of surface 2304x1440, tick 5 ms`.
>
> **WHAT THE RECT ACTUALLY CONTAINS.** The rect is WHATEVER THE FRAMEWORK
> REPORTS — the backend measures no bar and subtracts no inset of its own,
> §12.6's air being the one thing it takes off — and ON AN AWAKE PANEL IT
> EXCLUDES BOTH BARS. Measured with the architect's own Screen zoom (override
> density 320): `window 2304x1268 at (0,76) of surface 2304x1440` = a 60 px
> status bar plus §12.6's 16 px of air above, and a 96 px taskbar below
> (1440 − 76 − 1268 = 96). Nothing has to be subtracted in the backend, and
> §11.7's escalation does not arise.
>
> *History, one line:* the first reading was taken with the panel DOZING (the
> cover shut) and came back 2304x1387 at (0,53), the STATUS BAR ALONE — the
> taskbar reported no inset at that moment (a `tappableElement` and
> `mAppBounds`, with `type=navigationBars ... visible=false`). THE NEXT STEP
> RECORDED FROM THAT READING — a `native` method on `MainActivity` handing the
> backend `WindowInsets.Type.tappableElement()`'s bottom to subtract — IS
> RETIRED: on an awake panel it would subtract the taskbar twice.
>
> **THE SLIVER STAYS**: `setDecorFitsSystemWindows(true)` plus target 34 is what
> makes the framework report an inset content rect at all, and the SAF /
> clipboard / key-repeat needs still join it. Everything below is the record of
> what 2026-08-26 landed; `MainActivity.java`'s head comment and
> `src/gui/platform_android.{h,cpp}` are authoritative for what stands.
>
> ### 12.6 The title strip (architect 2026-08-27, evening, on glass)
>
> Two changes, one picture. **THE AIR**: "the clock and everything else looks
> too close to the bottom — the distance between the top of the screen and the
> battery icon is much greater than between the battery's bottom and our first
> row; we have plenty of waveform, give some to the top." `kStatusBarAirPx` = 14
> DEVICE pixels (16 at the ruling, retuned to 14 forty-five minutes later the
> same evening as the mirror of One UI's own top gap; 14 is what stands — the
> retune knob, and device pixels because it pairs with the
> bar's own density-scaled geometry, not with `gui_scale`) is added to the
> content rect's TOP inset inside `resolve_content_rect`, and only when the
> framework reports a top inset at all — a fullscreen future gets no blank band.
> Origin, size, damage and touch all follow from that one function.
> **THE COLOUR**: the status bar takes the labwc title bar's, PROVENANCE BY
> CHAIN rather than derivation — `~/.config/labwc/themerc-override`'s
> `window.active.title.bg.color: #292c30` IS `kRedesignRowGround`, and its
> `window.active.label.text.color: #fcfcfc` is `kRedesignLabel`, which is why
> the bar's icons stay light (`APPEARANCE_LIGHT_STATUS_BARS` CLEARED — the flag
> means dark icons for a light bar). The system had been painting it ~#212326,
> near the CONTENT ground. `MainActivity` calls `setStatusBarColor(0xFF292C30)`
> and sets `FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS` by hand, because that flag is
> `setStatusBarColor`'s documented precondition and `Theme.NoTitleBar` — the
> legacy theme this activity uses — does not set it the way the Material /
> DeviceDefault themes do. Both are deprecated at API 35 and honoured at the 34
> the manifest targets. THE TASKBAR'S ICONS ARE THE LAUNCHER'S and nothing
> touches them ("the taskbar looks great, it's already the correct color"), but
> THE BAND UNDER THEM IS OURS the moment that flag is set — the window then
> draws BOTH bars' backgrounds, and the band took the inherited
> `navigationBarColor`, measured on the device at (33,35,38): the system
> default, and the same #202326 we would have picked, so nothing visibly
> changed by luck. It is stated on purpose now:
> `setNavigationBarColor(0xFF202326)` = `kRedesignContentGround`, the ground
> the taskbar's icons already sit on (provenance: the palette block in
> `src/gui/render.h`; NOT a labwc colour). `APPEARANCE_LIGHT_NAVIGATION_BARS`
> is left alone, so the icons are exactly as they were, and the setter carries
> the status colour's own deprecation note. Because the bar and the menu row are now the same
> ground, the air between them would read as a darker stripe if it took the
> content ground, so `present` picks the band word per row: TOP band =
> `kRedesignRowGround`, everything else `kRedesignContentGround`. Bar, air and
> menu row read as one title strip — the clock at its top, the menus beneath —
> which is kdenlive's own arrangement.

The APK has Java in it now: **one class**, `com.warptempo.gui.MainActivity`,
`apk/java/com/warptempo/gui/MainActivity.java`, ~30 lines of body. It is
the port's ONE Java home and **every later Java need joins it as a method, never
as a second class** — the SAF picker's `onActivityResult` (which is the reason a
subclass is structurally required at all: `NativeActivity` never forwards it,
§5.2 of the research doc) and the system clipboard are the two already known.
(The clipboard landed 2026-09-03 as a read and a write; the write retired
2026-10-29, the copy staying in the native process — `platform_android.h`'s
`clipboard_set_text` has the rule.)

**No product source changed.** Nothing under `src/` knows this class exists: the
manifest's `android.app.lib_name` still names `warptempo_gui`, `NativeActivity`'s
own `onCreate` still `dlopen`s the library, and `android_main` runs exactly as it
did.

### 12.1 Why it is load-bearing

§11.7's escalation: the system taskbar takes the input of the **whole bottom
row's** band, not merely its right half, and the navigation bar that replaces it
captures the same band. The bottom row is the product's transport **and** its
modal surface, so the app is undrivable on glass without immersive mode — and
hiding the navigation bar is Java-only (`WindowInsetsController`, API 30+; §3.6).
The interim `settings put global policy_control immersive.full=com.warptempo.gui`
was a device-wide setting standing in for this class; it is **deleted** now.

### 12.2 What the class does

`onCreate` (after `super`) and every `onWindowFocusChanged(true)`:

- `getWindow().setDecorFitsSystemWindows(false)` — the native window is the whole
  panel. It compiles with ONE deprecation warning (deprecated in API 35, where
  edge-to-edge is the default for `targetSdk >= 35` anyway); the call is kept
  because it states the intent rather than inheriting it.
- `hide(statusBars() | navigationBars())` +
  `setSystemBarsBehavior(BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE)`.

The re-apply at focus gain is not belt-and-braces: the system restores the bars
whenever the activity loses focus, so `onCreate` alone would hold only until the
first task switch. No deprecated `setSystemUiVisibility` path — minSdk is 30 and
`WindowInsetsController` is API 30.

`getWindow().getInsetsController()` is null-guarded and returns early; there is
no producer for that arm on this platform (the decor view exists by the time
`NativeActivity.onCreate` has returned), and a hidden window that painted no bars
is not worth an abort.

**The `System.loadLibrary` gotcha is NOT needed yet and WILL be**: the first
`native` method declared on this class must add
`static { System.loadLibrary("warptempo_gui"); }`, because `NativeActivity`'s own
`dlopen` does not register the library for name-based JNI resolution and the
method would throw `UnsatisfiedLinkError` (§5.4).

### 12.3 The build steps

`build_apk.sh` step 4, between the cmake build and `aapt2 link`:

```bash
javac -source 11 -target 11 -Xlint:-options -classpath $WT_ANDROID_JAR \
      -d $PKGDIR/classes  $(find apk/java -name '*.java')
d8 --release --lib $WT_ANDROID_JAR --min-api 30 --output $PKGDIR/dex  <classes>
zip -u -j -X -q $PKGDIR/unaligned.apk $PKGDIR/dex/classes.dex
```

- **`-classpath`, not `-bootclasspath`** — since JDK 9 the latter is refused
  unless `-source/-target` is 8 or lower, and the JDK here is 21 (§5.5's
  correction to §1.9).
- `d8 --output` takes a **directory**, into which it writes `classes.dex`.
- `--min-api` is `$WT_API` (30), the manifest's own minSdk.
- `classes.dex` must sit at the **APK root** — hence `zip -j`. It takes ordinary
  deflate: nothing mmaps it and nothing aligns it, unlike the `.so`'s `-0`/`-P 16`
  pair. It is 1436 bytes.
- The step compiles a **tree**, not a named file, so a second class costs no
  script edit.

`VERIFY 5/5` was added at the tail: `aapt2 dump badging`'s launchable-activity
line plus the APK listing of `classes.dex` and the `.so`.

### 12.4 The component name CHANGED

`android.app.NativeActivity` → `.MainActivity`. The launch command is now

```bash
adb shell am start -n com.warptempo.gui/.MainActivity
```

and `am start -n com.warptempo.gui/android.app.NativeActivity` no longer
resolves. `build_apk.sh` prints the new line at the end. §10.1's command block
carries the new component; the scoping doc's is still stale by that one word.

### 12.5 What was driven on the device (policy_control **null** throughout)

The stopgap was deleted BEFORE the install, so every check below ran with the
platform's own defaults.

- **`aapt2 dump badging`**:
  `launchable-activity: name='com.warptempo.gui.MainActivity' label='Warptempo'`.
- **No status bar, no navigation bar, no taskbar** on the launch screenshot; the
  native window is `2304x1440` (logcat's own line) and the bottom row sits at the
  panel's bottom edge with nothing over it.
- **The bottom row RECEIVES input.** A tap at `(101, 1397)` — the transport's
  far-left PLAY glyph, in the exact band the taskbar used to eat — swapped the
  glyph to STOP and the clock ran `00:11.848 → 00:21.338 → 00:23.852`; a second
  tap at the same point returned the glyph to Play and the clock to the resting
  `00:00.000`. This is the check §11.7 could only pass under `policy_control`.
- **The transient bars behave.** A swipe up from the bottom edge showed the
  taskbar; ~8 s later it was gone on its own, the app still focused and still
  running, and a tap on PLAY immediately after still reached the app.
- **BACK and relaunch.** BACK returned to the launcher without killing the
  process (pid 30177 throughout); `am start` on the new component came back up
  identical and immersive, and `window 2304x1440, tick 8 ms` appears **twice** in
  the one process's log — `android_main` runs a second time, as §10.5 recorded.

### 12.6 Deliberate limits

- **A swipe from the bottom edge is the system's, not the app's.** Under
  `BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE` that gesture summons the bars instead
  of reaching the product, so a nav-surface drag that STARTS on the panel's very
  bottom edge is unavailable. The bottom row is chrome (buttons act at the lift),
  not a drag surface, so nothing the product does is lost — but the trade is real
  and it is the price of the row being reachable at all.
- **No `System.loadLibrary`, no JNI, no callbacks** — see 12.2. The class is
  deliberately the smallest thing that solves the input problem.

### 12.7 Full screen again (architect 2026-10-01)

Immersive mode was retired on 2026-08-27 (the bars shown permanently, the
window the framework's content rect inside them, the status bar coloured as a
title bar by a native band, 14 px of air under it) and RE-RULED on 2026-10-01:
"change the shim so that it's always going to be full screen with no taskbar,
no status bar", the translucent swipe reveal accepted ("the gallery does the
same"). The class hides both bars sticky (`BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE`)
at create and at every focus gain; the native side takes the whole surface as
the window again and reads no content rect, so the origin translation, the
bands, `top_band_word`, `kStatusBarAirPx` and `resolve_content_rect` are gone,
with `setDecorFitsSystemWindows` and `FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS`. The
same day the class gained the battery receiver (the menu row's battery + clock
legend, `nativeBatteryState`). Not yet driven on the device at this writing.

### 12.8 The window is a Display-P3 layer (architect 2026-10-02)

RETIRED 2026-11-29 (send FFF): the window is an ordinary sRGB layer and
nothing converts; the manifest's `colorMode` and the dataspace tag are gone
(platform_android.cpp's head). What follows is the record of the measurement.

The `<activity>` carries `android:colorMode="wideColorGamut"` and
`adopt_window` tags the buffers `ADATASPACE_DISPLAY_P3` beside their format, so
the display hardware treats the app's layer as it treats a gallery viewer's
(the rule and the measurement are at the call and platform_android.cpp's head).
Since 2026-10-13 that call is the cpu canvas's; the gl canvas tags the EGL
surface's colorspace instead (§16).

## 13. The on-screen keyboard (M5, 2026-08-27)

*(The program's own keyboard left with the port of 2026-11-29 / 30; the editors are stock text fields under the system's keyboard: §17. This section is the record.)*

The glass had no way to type. This is the surface that gives it one, and it is
PRODUCT code in `src/gui/` rather than anything Android-specific: the only
platform-shaped parts are the two seam members that gate it.

> **Two parts of this section were superseded LATER THE SAME DAY**, on the
> architect's first glass drive: the band's 1px TOP SEAM is deleted (its ground
> is the bottom row's, so the two lanes read as one block), and every FUNCTION
> KEY now says its word on the sans face instead of wearing a Breeze glyph —
> Shift, Backspace, Space, Cancel, Enter — which took §13.5's five icons out
> whole (`kIconCount` 51 → 46, `dialog-cancel` untouched, Render's mid-render
> face being its own reader) and left shift's one-shot arm on the ARMED FACE
> alone. `src/gui/onscreen_keyboard.h` is authoritative; what follows is the record of
> what M5 landed.

### 13.1 The shape

A four-row Maliit-shaped keyboard (reference: Plasma Mobile's own, Breeze Dark),
**full window width, directly above the bottom row**, painting over the waveform
area's lower part. It stands while **any of the seven text editors** stands and
leaves with it. It replaces nothing — the flag editor still paints in the marker
lane, a dialog editor still paints in the bottom row with its own buttons — and
there is **no second text buffer anywhere**: the live editor's own
`text_editor::State` is the only text state in the product, exactly as before.

| Row | Letters | Symbols (`&123`) |
|---|---|---|
| 1 | `q w e r t y u i o p` | `1 2 3 4 5 6 7 8 9 0` |
| 2 | `a s d f g h j k l` | `. / + - * : # \| '` |
| 3 | `SHIFT` `z x c v b n m` `BACKSPACE` | *(blank)* `, ; = [ ] _ ␣` `BACKSPACE` |
| 4 | `&123` `,` `SPACE` `.` `ESC` `ENTER` | *(the same row — one array, shared)* |

Widths are authored in QUARTERS of a standard key and a row is 40 of them; a row
whose spans sum to less is centred (row 2's nine letters, the reference's own
half-key indent). The key PITCH is therefore the window's — ten keys across 2304
px is 230 px each — and only the row height (40), the gaps (4) and the outer pad
(4) are authored at 100% and scaled on `gui_scale`. At 225% that is a 407 px
surface of 90 px keys — the figure the off-device harness measured (§ below).
That is the tablet's own scale: its first-run template answers 225% (250 held
the template for one afternoon on 2026-08-27 and was stepped back the same
evening for the icon row's ~3 px crop).

`SHIFT` is **one-shot**: tap it, the next letter is a capital, then it clears; a
second tap while armed clears it; there is no caps lock. `&123` toggles the
symbol layer and reads `abc` while it stands, and leaving the letter page LEAVES
A PENDING CAPITAL STANDING — like every other key that types no letter, since
only a letter can spend the arm and every letter is on the page the toggle came
from, so a round trip to the symbols and back finds the arm where it was left.
*(This paragraph said the opposite — the toggle clearing the arm because the
lamp does not paint on the symbol page — until 2026-08-27; the input owner is
authoritative, `input_pointer.cpp`.)* The two lamps are session-scoped: they
are keyed to the live editor's `text_editor::State::session`, so a close, a
reopen or a retarget clears them by comparison rather than by a list of close
sites. No globe, no language label, no hide key, no long-press alternates, no
chords, no Left/Right keys.

### 13.2 Keys are HOTKEYS and act at the PRESS

A key's press calls `GuiPlatform::synthesize_key(keysym, stable_code, true,
codepoint)` and its lift the matching `false`, so the **ordinary key path runs
unchanged** from there: `GuiInputHandler::on_key`, the keyboard-modal gate,
`route_modal_editor_key`, each editor's own vocabulary and byte cap and
red-flash, the undo coalescing, and the core's repeat synthesis for a held key.
Nothing about the editors was mirrored, and a new editor gets a working keyboard
by existing.

- `stable_code` is the key's PLACE in the layout table (layer, row, column) —
  not the keysym, because two layers put different characters on one slot and
  one character sits in two slots.
- The CASE travels in the `codepoint` alone; the keysym is the lowercase base,
  which is what `GuiKey` (ASCII case-folded) already is. No modifier bit is set
  for a capital — `text_editor::classify_key`'s `PrintableKey` arm reads the
  codepoint, and this backend sets no modifiers at all.
- Every printable ASCII character IS its own X11 keysym, so the punctuation this
  keyboard types needed no new names in `GuiKeys`.
- A held key repeats because the core arms on the press: `pointer_button` clears
  `repeat_key_` BEFORE dispatching the press, so the arm made inside the press
  body survives, and the Android backend's `key_codepoints_` map — which
  `synthesize_key` fills — is what re-answers the codepoint probe per repeat.
  That map has had exactly this consumer in mind since M3b; this is the first
  one.
- The editors' own **buttons** (a dialog's OK / Cancel) are unchanged chrome and
  still act at the LIFT. That is the modality ruling's split read straight.

### 13.3 The two seam members

`wants_onscreen_keyboard()` and `synthesize_key()` are now on BOTH backends with
identical declarations, so `platform_android.h`'s public surface has **no
additions to the seam at all** for the first time (`synthesize_key` had stood
there alone as the one addition; the keyboard's press router is an ordinary
consumer, so it had to be callable against either backend). Wayland answers
`false` and forwards; Android answers `true`.

That predicate is the laptop's whole guarantee: `onscreen_keyboard::stands()` is
`gui.wants_onscreen_keyboard() && app.text_editor_session() != 0`, and **every**
paint and hit site asks it and nothing else — the painter returns at its head,
the press claim returns false, the pan-zone yield returns false, and the tick
comparator sees no drift. On the laptop the feature costs one bool per frame and
one per tick, and changes no pixel and no route.

### 13.4 Hit, paint and damage

- **Hit**: the press claim sits ABOVE EVERY GATE in `on_button_press` — above
  the dialog editors' VEIL in particular, which would otherwise swallow the
  press that types into the very editor raising it. It claims the whole rect: a
  finger in a gap, in the margin or on the blank slot **consumes** rather than
  falling through to the waveform's pan underneath. The release mirrors it at the
  head of `on_button_release`, guarded on the held index alone, and fires even
  when the press's own act (Enter, Esc) closed the editor under it — the key-down
  was delivered, so its pair is owed.
- **The pan zone yields under the surface** (`touch_point_in_pan_zone`), for the
  same reason the shown trim overlay yields: the whole waveform is a pan zone, so
  without this a finger on a key would become the phone-model pan and never
  deliver a press — every key would need a hold beat to type one character.
- **Paint**: `GuiPaintHandler::paint_onscreen_keyboard`, between the waveform
  passes and the three floating surfaces. Colours are three EXISTING constants
  (architect ruling, measured off his own Maliit screenshot): key face
  `kRedesignRowGround`, the ground around and between keys
  `kRedesignContentGround`, caps and glyphs `kRedesignLabel`. Pressed and armed
  reuse the icon row's own CLICK and SELECTED faces verbatim. (Since 2026-10-02
  the keys are the roster's raised buttons on the one ground, armed and pressed
  sunken — `paint_button_box`.)
- **Damage**: per key on press and lift; the show and hide are the tick
  comparator's (`main.cpp`, the roster faces' own mechanism) — the editors' open
  and close damage the marker lane or the bottom row, never this band, so the
  live answer is compared against an as-painted bit and a drift pays a full
  waveform-area repaint plus the surface's own rect.

### 13.5 The five new icons

`keyboard-caps-disabled` / `keyboard-caps-enabled` (SHIFT's two faces off the one
lamp bit — the stateful-glyph shape Save and Render already wear),
`keyboard-enter`, `keyboard-spacebar` and `edit-clear-locationbar-rtl`
(BACKSPACE — the left-pointing tag with an X, which is what Plasma's own virtual
keyboard puts there). ESC wears the already-committed `dialog-cancel`. All five
are unmodified breeze-dark files, committed under `assets/icons/breeze/` (the
Breeze set retired 2026-10-06 for the product's own, `assets/icons/warptempo/`) with
their `d` strings transcribed verbatim (checked byte-for-byte against the
assets), and every one is a single `<path>` the interpreter's oldest arms already
cover — no departures, no new grammar. `kIconCount` 48 → 53.

### 13.6 What is NOT verified

**Nothing of this was driven on the device.** The tablet's book cover was shut
for the whole session (`dumpsys power`: `mIsCoverClosed: true`,
`mLastSleepReason=cover_close`), which dozes the display and disables the touch
panel; `KEYCODE_WAKEUP`, `KEYCODE_POWER` and `svc power stayon` all leave
`mWakefulness=Dozing`, and `adb` is not root on a production build, so the hall
sensor cannot be overridden. Every screenshot comes back pure black.

What WAS verified: the APK builds and installs, the process launches and runs
(marker parse, AAudio open, target render all logged as before), and the
frame-rate pin returns 0. The keyboard's GEOMETRY and its GLYPHS were verified
off-device with a scratchpad harness that links the real
`onscreen_keyboard.h` walk and the real `icons.cpp` against the real
`main.cpp` lane stack at 2304x1440 / 225%: 34 keys per layer, rows aligned and
centred as designed, surface 2304x407 seated at y=927 flush on the bottom row at
1334, and all five new glyphs render. **The device drive — open the flag editor,
type, commit, hold backspace — is owed.**

## 14. Git on the tablet — OpenSSL, libssh2, libgit2 (arc 4, 2026-09-27)

The history view's git is libgit2 IN PROCESS (`src/gui/git_repo.cpp`, the one
file that includes `<git2.h>`), and `git_repo.cpp` sits in the shared source
list, so the Android build needs libgit2 with its SSH transport. Three more
static libraries, a straight line after the first five and independent of
them: **OpenSSL → libssh2 → libgit2**, each the laptop's own version, so both
devices run the same git code. Built by `60_openssl.sh`, `70_libssh2.sh`,
`80_libgit2.sh`; every flag's reason is in its script's head comment.

### 14.1 Pins and provenance

The three rows in §6. OpenSSL 3.6.4 is checked against upstream's own
`.sha256` file and Arch's PKGBUILD; libssh2 1.11.1 against Debian's `.dsc`
(its `.asc` is present but the signing key is not, so gpg could not check it —
the Debian pin is the independent one, as for pixman and cairo); libgit2 1.9.7
publishes no release tarball, so the pin is GitHub's tag archive, cached under
the versioned name `libgit2-1.9.7.tar.gz`, and Arch's b2sum for that same URL
matches the file.

### 14.2 The choices

- **OpenSSL: only libcrypto is linked.** libssh2 signs, verifies and
  key-exchanges with it; nothing reaches TLS, because libgit2 is built with
  HTTPS off. `build_libs` still produces `libssl.a` (no switch builds libcrypto
  alone); it sits in the prefix unreferenced. THE PLAIN BUILD (architect
  2026-09-27): some thirty more `no-<alg>` switches measured 1.4 MB off the
  stripped `.so` and were judged a maintenance surface not worth it. OpenSSL is
  configured with its OWN android-arm64 recipe in a CLEAN environment: an
  environment `CFLAGS` REPLACES Configure's target flag set rather than adding
  to it, so `00_env.sh`'s exported compiler variables are unset for the
  Configure and make steps and the flags ride the Configure line (the
  generated Makefile reads `CC=aarch64-linux-android30-clang`,
  `CFLAGS=-Wall -O3 -O3 -fstack-protector-strong -ffp-contract=off`).
- **ED25519 IS IN** — the deploy key's type. libssh2 enables it for OpenSSL
  ≥ 1.1.1 with no switch; `70_libssh2.sh` checks `_libssh2_ed25519_sign` and
  `_libssh2_curve25519_new` in the archive and the smoke link checks the former
  in the linked image.
- **HTTPS OFF.** The product refuses an http(s) remote before connecting (it
  holds no token), so libgit2 needs OpenSSL for nothing; `USE_SHA256=Builtin` is
  then REQUIRED (SHA-256 otherwise defaults to the HTTPS backend), SHA-1 is the
  collision-detecting builtin. The plain-http transport and its llhttp still
  compile (no switch exists) and nothing reaches them. `80_libgit2.sh` reads
  the generated `git2_features.h` back and refuses a build with `GIT_HTTPS`.
- **zlib: libgit2's BUNDLED copy.** The NDK's `libz.so` would also work (stable
  ABI) but would add a line to the product's DT_NEEDED for nothing. libssh2
  needs `CMAKE_DISABLE_FIND_PACKAGE_ZLIB=ON` beside
  `ENABLE_ZLIB_COMPRESSION=OFF`: its OpenSSL arm calls `find_package(ZLIB)`
  unconditionally and would write `-lz` into `libssh2.pc` although no libssh2
  object references zlib (`70_libssh2.sh` refuses a `.pc` naming `-lz`). No
  `OPENSSL_USE_STATIC_LIBS`: the prefix is static-only, so there is nothing
  else to find (the survey's note that it breaks configure beside the zlib
  switch did not reproduce here — measured, configure succeeds either way).
- **Threads ON, required**: the main thread, the prefetch worker and the
  checkpoint worker each call libgit2 (git_repo.h's THREADS paragraph).
  Bionic keeps pthreads in libc, so configure's "pthread_create in pthreads —
  not found" is expected.
- Regex and http-parser builtin; no NTLM, GSSAPI or iconv.
- Both CMake builds share `wt_cmake_common` (common.sh): the NDK toolchain file
  at the sysroot's ABI and API, an EMPTY build type with `WT_OPT_FLAGS` spelled
  out, the prefix as the only find root, and the pkg-config wrapper — through
  which libgit2 finds libssh2, so `libgit2.pc` says `Requires.private: libssh2`
  and `pkg-config --static --libs libgit2` yields the whole chain
  (`-lgit2 -pthread -lssh2 -lcrypto -ldl`). The product's CMake arm therefore
  names `libgit2` alone.

### 14.3 Build time and sizes (this laptop, 2026-09-27)

| Step | Wall time | Archive |
|---|---|---|
| `60_openssl.sh` | 58 s | `libcrypto.a` 11.5 MB (+ `libssl.a` 2.1 MB, unlinked) |
| `70_libssh2.sh` | 4 s | `libssh2.a` 2.5 MB |
| `80_libgit2.sh` | 11 s | `libgit2.a` 12.5 MB |

The three were run on their own over the existing five (they wipe only their
own build trees; `build_all.sh` runs all eight and is idempotent).

THE PRODUCT (R-A, accepted): the stripped `libwarptempo_gui.so` grew from
7,172,056 to **14,686,488 bytes**, the APK from 7,930,496 to **15,442,560
bytes** (the `.so` is stored, `-0`). DT_NEEDED is UNCHANGED —
`libdl libm libaaudio libandroid libnativewindow liblog libc` — and every LOAD
segment is still `align 2**14`.

### 14.4 The smoke link

`smoke.cpp` now also includes `<git2.h>` and `<libssh2.h>`, takes the address
of `git_remote_push` and `git_credential_ssh_key_new`, and calls
`git_libgit2_init`, `GIT_OPT_SET_OWNER_VALIDATION`, `git_libgit2_features`
(SSH and THREADS required) and `libssh2_version`. `build_smoke.sh` links it
with `-Wl,--no-undefined` inside one `--start-group`, as the product links,
then checks ed25519 in the image and DT_NEEDED: `libdl libm libc` at both API
levels, 16 KB aligned. THE DT_NEEDED CHECK IS AN EXACT ALLOWLIST (codex round 1
over the git arc, 2026-09-28): `wt_check_dt_needed` (`deps/toolchain/00_env.sh`)
normalizes the image's NEEDED entries and fails on any entry missing from or
extra to the named set — here bionic's three, and in `build_apk.sh`'s VERIFY
4/5 the product's seven (`libdl libm libaaudio libandroid libnativewindow
liblog libc`), where a difference stops the build before an APK is reported.

### 14.5 What is NOT verified

Nothing git-related has run on the device yet: installing is the planner's, at
the arc's end. The app also needs the INTERNET permission (the manifest carries
it since this arc; without it the process is outside the inet group and every
socket fails with EACCES), a placed clone and the deploy key in
`files/warptempo_gui/` (git_repo.h).

## 15. The icon renderer — resvg (2026-10-06)

*(resvg left the build 2026-11-30: the drawings are vector drawables and the score's pages decode through the platform's AImageDecoder; §17.5. This section is the record.)*
*(2026-12-06: the native AImageDecoder road and libjnigraphics retired with the canvas's score page; the score is a page of the chrome, its pictures decoded in Java by the platform's `ImageDecoder`, `ScoreSurface`.)*

ONE RENDERER FOR EVERY ICON SET (architect 2026-10-06): resvg's C API, the
in-tree SVG-subset reader retired. `src/gui/svg_icon.cpp` is the one file that
includes `<resvg.h>`; its head owns the wrapper and the launch's error rule.

### 15.1 Pin and provenance

`resvg-0.48.1.tar.gz`, GitHub's tag archive (§6's row), sha256
`40dafea6b4b9d01e9d28b6d49f1e912daf3e9055676ad9179a5a2db6e7386945`, the same
value Arch's `resvg` PKGBUILD records for the same URL. Licence Apache-2.0 OR
MIT (`LICENSE-APACHE`, `LICENSE-MIT` in the tarball); its 37 crates, each MIT /
Apache-2.0 / BSD-2 / BSD-3 / Zlib / 0BSD / Unlicense, are listed with their
licences in the root `THIRD_PARTY.md`. No crate in the feature set compiles C.

THE ONE PIN FOR BOTH DEVICES: `common.sh`'s `RESVG_VER` / `RESVG_URL` /
`RESVG_SHA256`. The laptop's `CMakeLists.txt` reads those three lines and builds
the same tarball with the same cargo invocation into `build/resvg/` (an
ExternalProject; CARGO_HOME `build/resvg/cargo-home`), so the two devices cannot
drift. GitHub also publishes a release asset `resvg-0.48.1.tar.xz` (13 MB,
sha256 `13ed5a2b…294c`) with every crate vendored; it is not used, because the
tag archive is the one an independent publisher cross-checks and `Cargo.lock`
already pins each crate by checksum.

### 15.2 The choices

`85_resvg.sh`'s head owns each: `cargo rustc --crate-type staticlib` (the
archive alone, so cargo links nothing and no NDK tool is involved; no
cargo-ndk), `--profile production` (the workspace's LTO profile),
`--no-default-features --features raster-images` (no text, no svgz, embedded
images on), `--locked`, CARGO_HOME `$WT_WORK/cargo` (never `~/.cargo`), and a
hand-written `resvg.pc` (upstream ships one only through cargo-c) whose
`Libs.private` is the archive's own `native-static-libs` read back from rustc:
`-ldl -llog -lunwind -ldl -lm -lc`, all the NDK's. Needs rustup's stable
toolchain with the `aarch64-linux-android` target (rustc 1.99.0 here).

### 15.3 Build time and sizes (this laptop, 2026-10-06)

| Step | Wall time | Archive |
|---|---|---|
| `85_resvg.sh` (crates already downloaded) | 19 s | `libresvg.a` 11.4 MB |
| the laptop's ExternalProject, first build | 23 s | `libresvg.a` 10.8 MB |

THE PRODUCT, linked in a scratch build of the same tree: the stripped
`libwarptempo_gui.so` is 16,192,544 bytes, 1.45 MB over the morning's APK
build of an older tree (14,741,928), report TL having measured resvg's own
share at 1.40 MB. DT_NEEDED is UNCHANGED, the seven (`liblog` was already one),
and every LOAD segment is `align 2**14`.

### 15.4 The smoke link

`smoke.cpp` includes `<resvg.h>`, parses a 4 x 4 SVG from bytes, renders it
and checks a pixel; `build_smoke.sh` adds `resvg` to its pkg-config list.
DT_NEEDED of the smoke `.so` is bionic's three plus `liblog.so`, which the
Rust archive's native-static-libs name (no resvg object calls it; the product
links it anyway), so the smoke allowlist names four.

### 15.5 What is NOT verified

Nothing has run on the device: the APK is the planner's. The arm64 renders
were not compared pixel for pixel with the laptop's (resvg's README claims
identical output across platforms; tiny-skia has per-architecture SIMD
pipelines, so the claim is the project's, unchecked here).

## 16. The GL canvas, milestone 1 — EGL / GLES 3.0, the backbuffer as one texture (2026-10-13)

The window is presented through EGL and GLES 3.0 instead of the
`ANativeWindow_lock` copy: the persistent cairo backbuffer is uploaded into ONE
`GL_RGBA8` texture by damage rect and drawn whole every swap as one full-screen
triangle whose fragment shader places each texel unfiltered (`texelFetch`, the
row flipped, cairo's B,G,R,A swizzled to R,G,B, alpha 1). The design record is
`docs/engineering/gpu_canvas_2026_10.md` (§3.1, §3.2, §3.8, §3.9, §3.11,
§3.12, §4.1); `GuiPlatform::present` and `ensure_gl_surface`
(`platform_android.cpp`) own the rules. The picture is meant to be
byte-identical to the CPU copy by construction; the screencap comparison is
the proof (the design record's §5).

### 16.1 Two builds, one choice

`WARPTEMPO_CANVAS` (CMakeLists.txt): `gl`, the product, or `cpu`, the
reference — today's road byte for byte, the copy with its R/B swap and the
two adoption calls (`setBuffersGeometry`, `setBuffersDataSpace`). A build
choice, never a device key. `build_apk.sh` and `configure.sh` read
`WT_CANVAS` (default `gl`):

    bash apk/build_apk.sh                 # gl: apk/build-android/warptempo.apk
    WT_CANVAS=cpu bash apk/build_apk.sh   # cpu: apk/build-android-cpu/warptempo-cpu.apk

Both share the package and the key, so installing one replaces the other.

### 16.2 What changed at the seams

- **Adoption**: no `setBuffersGeometry`, no `setBuffersDataSpace` (EGL owns
  the format and the dataspace); `setFrameRate(90)` unchanged. One display,
  one exact RGBA 8/8/8/8 ES 3 window config and one ES 3 context per process,
  made at the first adoption; one surface per window, created with
  `EGL_GL_COLORSPACE_DISPLAY_P3_PASSTHROUGH_EXT` — on `EGL_BAD_ATTRIBUTE` /
  `EGL_BAD_MATCH` retried plain, the window sRGB, one line (the data-space
  refusal's twin). A KEPT SURFACE IS RE-MADE AT AN ADOPTION THAT MOVED THE
  SIZE (2026-12-05, as `GLSurfaceView` does at a size change; §18.5, the
  wake's resize). Every other setup failure is fatal. The EGL vendor and
  version, the GL renderer and version and the P3 verdict are logged once.
  RETIRED 2026-11-29 (send FFF): the surface is created with no colorspace
  attribute, EGL's default, and no P3 verdict is logged (platform_android.cpp's
  head); what stands above is the record of the day.
- **Present**: every rect of the damage list uploaded in place from the cairo
  surface (`GL_UNPACK_ROW_LENGTH` = the stride), then the draw and
  `eglSwapBuffers` (interval 1), which blocks where `ANativeWindow_lock`
  blocked — the one-wakeup loop is unchanged. *(SUPERSEDED 2026-10-14: the
  vsync gate paces the normal paints, AChoreographer's frame callback, and the
  loop has two wake sources, the 5-ms tick and the callback; the spacing clock
  of 5b303871 lived one commit — `GuiPlatform::pump`'s tail,
  `docs/engineering/gui_perf_campaign_2026_10.md` §7(c).)* A lost context is
  fatal; any other failed swap keeps the damage.
- **Window loss**: the surface is destroyed at `APP_CMD_TERM_WINDOW` (the
  context released from it first, so EGL lets go of the window before the glue
  releases it); the context, the program and the texture stay, and the full
  damage of the next adoption re-uploads the picture. Shutdown destroys the
  surface and the context and terminates the display.
- **DT_NEEDED**, exact per variant (`build_apk.sh`'s VERIFY 4/5): cpu the
  seven (`libc libdl libm libaaudio libandroid libnativewindow liblog`), gl
  those and `libEGL libGLESv3` — nine, both NDK stable-ABI libraries.

### 16.3 What is NOT verified

Written without a device and without a compile on this side: the planner
builds both APKs, installs them and runs the screencap comparison, the frame
counter's measurement and the dataspace check in `dumpsys SurfaceFlinger`.

### 16.4 Milestone 2 — the canvas drawn from a list (2026-10-13)

The canvas interior (`waveform_area` within the keyboard's cut,
`onscreen_keyboard::waveform_paint_area`) leaves the CPU under `gl`: the
canvas painters paint through ONE sink (`src/gui/canvas_sink.h`, whose head
owns the rule, the transparency invariant and where identity rests) — the
cairo sink on `cpu` and on Wayland, the same cairo calls as before, and the
list sink on `gl`, which records rects, dotted runs and the plate as
per-column bar bounds (`render_waveform_columns`, the one producer both roads
read; the cache keeps `GuiPlateColumns` in place of a surface under `gl`, no
write pass). The design record's §3.3–3.7.

- **The backbuffer**: the chrome ground and the column's face skip the canvas
  paint area and one `CAIRO_OPERATOR_CLEAR` empties it, so every CPU pixel
  there is alpha 0 or an opaque overlay's.
- **The list**: built once per frame by `on_redraw`'s first damage rect that
  meets the canvas, whole; its clip and floater bit written on the frame's
  first rect; handed over by `GuiPlatform::set_canvas_frame` (a no-op on
  Wayland). The list is the process's (`gui_canvas_frame`).
- **Present**: each damage rect uploads minus the clip (up to four rects),
  whole while the floater bit stands or stood at the last walk, when the clip
  moved, and at a remade texture's first walk; the frame is cleared; the list
  is drawn as one instanced draw under a scissor to the clip (rects, dotted
  runs by an integer modulo, the plate by `texelFetch` on a `GL_RGBA16I`
  bounds texture — one row per plate record, each texel a bar's two
  quarter-row tips, its ink's share toward the ground and a spare; signed because the shader's
  arithmetic on them is signed int — rasterized antialiased by
  `kListFragmentShader`, the list's one blend); then the texture triangle,
  its shader discarding alpha-0 texels.

Not verified on this side: neither APK was compiled here (the Linux build
compiles the shared code and the list road's GUI half); the planner builds
both variants and runs the screencap identity harness (the design record's
§5).

---

## 17. The port to Material 3 — an activity, a bridge, a contract (2026-11-29 / 30)

The chrome left the native side. Until this arc the app was one NativeActivity window that C++ painted whole
(§10, §12, §13); since it, an ordinary Android activity lays out real Material components, and the native side
keeps the engine, the deciding and one `SurfaceView`, the canvas. This section records the architecture as it
landed; the live rules are at their owners (the JNI contract at `src/gui/android_bridge_glue.cpp`'s head,
`src/gui/ui_snapshot.h`'s head, `src/gui/ui_command.h`'s head, `UiHub`'s class comment), and CLAUDE.md's "The
contract" indexes them. Sections 12 (immersive mode), 13 (the on-screen keyboard) and 15 (resvg) stand as the
record of what the port replaced.

### 17.1 The shape

- **The activity.** `MainActivity` is an `AppCompatActivity` under `Theme.Warptempo` (Material 3 Expressive,
  day / night, the tablet's own palette through Material's dynamic color, applied by `MainActivity.onCreate` before the decor is made; Google's baseline scheme stands beneath it, `apk/res/values/themes.xml`'s head, worn only where the platform has no dynamic color, never on this tablet, or when the device config's `palette` is `material`; a change of the tablet's palette while the app is open ends it). Its layout, `apk/res/layout/main.xml`, is a top
  row of keys, the canvas's host, a bottom row of keys; the system's status and navigation bars are shown and the
  window is laid inside them (targetSdk 34 earns its first reason again: §1's note on Android 15's edge-to-edge enforcement). (Since 2026-12-08 the main page hides the bars and is laid over the whole window, a status row of its own and a blank band at the bars' own heights; the full-screen pages hide the bars too (2026-12-09) and are laid below the status row of ours with a blank band of their own: `MainActivity`'s class comment and `apk/res/layout/main.xml`'s head.) The library is
  Material Components for Android 1.14.0 over AppCompat, the Views library, in Java.
- **No Gradle.** The Java half is assembled by hand (`apk/package_java.sh`): aapt2 compiles each library's
  resources and the app's and links them once with the libraries as overlays, javac compiles against
  `android.jar` and the libraries' jars, d8 dexes with no R8; the libraries' manifests are not merged. The
  closure is 54 pinned files (`deps/toolchain/material_closure.txt`, fetched by
  `deps/toolchain/35_fetch_material.sh`).
- **The bridge.** `src/gui/android_bridge_glue.cpp` replaces the NDK's `android_native_app_glue.c` and offers the
  same `struct android_app`, so `platform_android.cpp`'s loop, EGL, beat and pen machine run on it unchanged.
  The natives are bound by name on `MainActivity` (and one on `UiCommands`); the loop thread starts at
  `nativeCreate` and runs `android_main`. Three natives block and no other: the first `surfaceChanged` of a
  surface, `surfaceDestroyed`, and `nativeDestroy`.
- **The canvas.** `CanvasView` is a `SurfaceView`. It forwards every touch, hover and generic motion event as
  a native copy of the real event (`AMotionEvent_fromJava`, resolved by `dlsym` at `nativeCreate`), asks its
  parent never to intercept a gesture it began, and takes no focus on a tap, so a floating editor's field keeps
  the keyboard. The decor still asks for unbuffered dispatch (`gui_perf_campaign_2026_10.md`'s THE TRIAL).
- **One ordered queue.** Motion events, keys, the chrome's commands and the fling's offer join one queue in
  arrival order and are drained on the loop thread, so a command and a touch keep their order; the lifecycle
  (the surface, activation, destroy) rides the old command pipe.

### 17.2 The contract

- **Up: sections.** The native side publishes nine byte blocks (the roster, the keys, the bar, the overlay, the
  modal, the editor, the notices, the scrub, the timestamp), each only when its bytes change, each layout stated
  once at its writer in `src/gui/ui_snapshot.cpp` and decoded field for field in `UiModels.java`. A tick's
  changed sections end in one burst mark and `UiHub` applies the burst in one pass on the UI thread. The two
  sections that move with the sound (the scrub, the timestamp) cross at most once a frame beat.
- **Down: commands.** Ten kinds through one typed native (`UiCommands.nativeCommand`); their doors are one
  switch, `GuiInputHandler::on_ui_command`, and a key's tap has its own, `GuiInputHandler::ui_key_tap`. Every
  command of a page carries the session of the model its view was built from, and a stale one is dropped in
  silence. A key's tap is admitted on what was last published for that key: the chrome runs a thread behind
  the brain, and input acts on what the user was shown.
- **A surface decides nothing.** It shows the newest model and sends commands; a page closes when its model
  says so, and a dismissal by the system sends the page's own cancel.

### 17.3 Activation, Back, the process

- **Activation is the activity's pause and resume** (`nativeActivityResumed`, posted as `APP_CMD_RESUME` /
  `APP_CMD_PAUSE`; architect 2026-11-29: "Accept."). The window's focus is read nowhere: a Material menu, a
  dialog, a page and a pull of the notification shade take the focus and are no leave. §11.4a's RELEASE now
  ends at the resume after a pause seen while lit, where it says "the window's focus regained".
- **Back** is the platform's own on the bare main page (architect 2026-11-30, "stock back"): started from the
  home screen the app goes to the background and keeps running; started any other way (adb's `am start`) stock
  finishes the activity, and `MainActivity.finish` runs the native close in its place (the
  unsaved-work question, then the end; the hook since Back 01, 2026-12-11: One UI 9's `Activity.onBackInvoked`
  hands the server a callback whose `requestFinish` calls `finish()` and never the virtual
  `finishAfterTransition`, which the hook had been, so `finish()` is the one method both roads reach). A dialog or a page of the chrome takes its own Back first. The older
  passages of this file that call BACK the app's close road describe the road the finish case still takes.
- **Every destroy of the activity ends the process**, as before, so every launch is cold, and the manifest's
  `configChanges` keeps the activity from being recreated; after a light / dark switch the standing page and the
  canvas therefore keep the launch's mode until the next launch (the mixed modes accepted, architect 2026-11-30).
- **The clipboard is the system's** (two upcalls, bytes not strings); the "Copied" chip is the system's own.

### 17.4 The fling and the stretch

The waveform's fling takes its numbers from the platform in Java (the velocity tracker, the minimum fling
velocity, an `OverScroller`'s distance, as a stock list's fling has it, and a `Scroller`'s duration, the same
formula, `OverScroller`'s own not being public; offered just ahead of the lift's event) and runs natively:
`src/gui/scroll_physics.{h,cpp}` and `src/gui/stretch_mapping.h` are ports of the Android Open Source
Project's spline, edge effect and stretch shader (`android-15.0.0_r1`; THIRD_PARTY.md), stepped at each
frame's own time at the app's one beat, 30 frames a second since 2026-12-03 (45 before). A stretched frame is drawn into a second target and mapped in
one more pass (`gpu_canvas_2026_10.md`'s record gains the fourth program).

### 17.5 What Java hands down at the start

Three natives run on the UI thread before `nativeCreate` makes the loop thread, so no read of them needs a lock:
`nativeCanvasScheme` (the color roles of the activity's theme that the canvas paints in, with Material's hover
and pressed state-layer opacities and the damping and stiffness of the theme's fast spatial spring, which the
waveform's grow and shrink at MAGNIFY's edge run on; `CanvasScheme.java`, `canvas_tones_from_scheme` in `src/gui/gui_theme.h`),
`nativeDisplayDensity` (the display's density, the app's one scale since `gui_scale` left: `set_display_density`,
render.h) and `nativeViewConfiguration` (the platform's touch slop, double-tap slop and double-tap timeout:
`src/gui/platform_gestures.h`). A start that lacks one of the three is a program bug and aborts with one FATAL
line in logcat. `nativeAnimatorsEnabled` follows at every resume (the system's "Remove animations": no edge
stretches).

The canvas's typeface is asked natively, at the font install: the NDK's font matcher answers the system's
sans-serif at the weight Material's label roles name, and `src/gui/gui_font_system.cpp` opens that file through
FreeType, its variation coordinates set before cairo sees the face (cairo snapshots them at the face's making).
The sizes cross once by an upcall (`MainActivity.spToPx`), because Android's font scaling lives in Java. No
face, no drawing and no renderer ship in the APK any more: its one asset is `device_config_defaults`, the
drawings are vector drawables of Material Symbols, and resvg (§15) left the build.

### 17.6 What is NOT verified

This section was written before anything of it had run (the port has stood on the tablet since 2026-11-30). The
Mac that wrote the port compiles and links the native half and assembles the Java half; it has no emulator and
no tablet. Before the port's arc the spike (the activity, the bridge, the
`SurfaceView`, six keys) ran on the tablet and held the beat (599 frames in 12 s, 45.6 a second, none dropped).
The first glass of the whole port is the architect's: the launch and the canvas's first frame, the keys, each
surface, the hover, the editor's row above the system's keyboard (since 2026-12-03 every editor is a dialog, and the row is gone), the fling at the walls.

## 18. The frame's road on this tablet — how to read a capture (2026-12-01 / 02 / 03 / 04 / 05 / 07 / 08 / 09 / 10; the profile of §18.7 and the frame rates of §18.8 are of 2026-12-09, the frame rate settled of §18.9 and the beat counted in the working panel's refreshes of §18.10 and the system's bars counted again of §18.11 of 2026-12-10)

The pan hitched under the architect's pen, and for a day the planner read the cause off the wrong instrument and
asserted three mechanisms that the next capture refuted (per-event work on the loop thread; the system bars'
GPU composition; "inside the tablet's framework"). The cause was in four lines of a dump already in hand. This
section records which instrument says what on this tablet, what an on-time and a late run look like, the
captures, and the rulings they led to. The live rule of the beat is at `g_frame_beat`'s block and
`presentation_stamp_ns` (`platform_android.cpp`). The second of those three came back on 2026-12-08 in another
form: the hitch of 2026-12-02 was a frame over the beat, which no system layer caused; once the lit frame fit
the beat, a system layer composed on the GPU behind it is what made the rare late frames left (§18.6).

### 18.1 One frame's road

The app draws a frame and swaps it, stamped with the time it should show (`presentation_stamp_ns`). The swap
only queues the buffer: THE GPU FINISHES IT LATER, and says so by a fence. SurfaceFlinger takes ("latches") a
buffer at a refresh once its stamp has come, WITHOUT WAITING FOR ITS FENCE, and the display shows it at the next
flip; the fence is waited on downstream, by the composition and the display, not at the latch. (Until
2026-12-08 this paragraph said the latch waited for the fence. AOSP latches an unsignaled buffer by default
where the transaction is a single layer's buffer update (`shouldLatchUnsignaled`, `debug.sf.auto_latch_unsignaled`
true by default; level 3, read in session 228 at `android-16.0.0_r1`), and the system trace of 2026-12-08 showed
this tablet latching unsignaled at every frame.) THE STAMP: AOSP holds a buffer while its stamp is at or after
the refresh's expected present (`transactionReadyTimelineCheck`), so it shows at the first refresh STRICTLY
after the stamp, where `presentation_stamp_ns`'s comment says "at or after"; with the stamp half a period
under the refresh it wants, both readings name the same refresh.
The beat is the device's (`frame_beat` since 2026-12-04): three refreshes of the pinned 90 Hz panel, 33.3 ms,
the safe beat, in rows 16 to 20 below; two, 22.2 ms, through rows 1 to 15, in the captures of 2026-12-07 marked
22.2 and in §18.6, his tablet's own setting today: A FRAME WHOSE GPU WORK TAKES LONGER THAN THE BEAT QUEUES BEHIND THE ONE
BEFORE IT, and from then on every frame shows a refresh or two after its stamp
until the app skips a beat. The app's own loop stays on the beat throughout, which is why its frame times showed
nothing.

### 18.2 The instrument: timestats' per-layer block

```bash
adb shell dumpsys SurfaceFlinger --timestats -disable -clear
adb shell dumpsys SurfaceFlinger --timestats -enable
# ... the run ...
adb shell dumpsys SurfaceFlinger --timestats -dump > timestats_dump.txt
adb shell dumpsys SurfaceFlinger --timestats -disable
```

The dump's head holds SurfaceFlinger's global counters; after it comes one block per layer, display rate and
render rate. THE BLOCK TO READ: split the dump at each `displayRefreshRate = ` line and take the block whose
`layerName` holds `warptempo`, at 90 fps, with the most `totalFrames`. The port's layer is
`<hex> SurfaceView[com.warptempo.gui/com.warptempo.gui.MainActivity]@0(BLAST)#<id>` (the name has a space);
the build before the port drew the whole window, `com.warptempo.gui/com.warptempo.gui.MainActivity$_<pid>#<id>`.
Each block ends in six histograms, in whole ms. As AOSP's `TimeStats` defines them (level 3, read 2026-12-02;
the tablet's own build is closed), and as they read here:

| Histogram | From, to | On time | Late |
|---|---|---|---|
| `post2acquire` | SurfaceFlinger's receipt of the buffer (moments after the app's swap) to the GPU's fence: THE GPU'S TIME FOR THE FRAME, plus its wait behind the frame before it | tight, 13 to 19 ms, under the beat | 30 to 42 ms mean, spread from 22 to 50 |
| `acquire2present` | the fence to the glass | one hump, around 9 to 14 ms | flat from 0 to 11 ms: the display flips at the first refresh after the fence |
| `latch2present` | SurfaceFlinger's latch to the glass | 10 ms | 21 and 32 ms: latched on time, the flip one or two refreshes later |
| `desired2present` | the app's stamp to the glass | 5 ms: shown on the refresh it asked for | 16 ms, 27 ms: one, two refreshes after it |
| `present2present` | one shown frame to the next | 22 ms | 22 ms and 33 ms mixed |
| `post2present` | SurfaceFlinger's receipt of the buffer to the glass | 25 to 31 ms | 38 to 54 ms |

"POST" IS SURFACEFLINGER'S RECEIPT OF THE BUFFER, NOT THE APP'S SWAP (corrected 2026-12-08; AOSP's TimeStats
stamps it at `setTransactionState`, the BLAST transaction that carries the buffer arriving; level 3, read in
session 228). The two are close, the gap not measured here; where a block of this section says "from the swap
to the fence" or "swap-to-glass", it is this column and `post2present`.

READ `post2acquire` FIRST. Under the beat and tight, the GPU keeps up and anything late has another cause. Over
the beat, the run is GPU-bound and every other number of the dump follows from that. The shown rate of a
saturated run is the GPU's ms per frame: 2.15 refreshes a frame is 24 ms, 2.33 is 26 ms.

### 18.3 The traps

- **`--latency`'s third column is not the GPU's finish on this tablet.** `dumpsys SurfaceFlinger --latency
  '<layer>'` gives three stamps a frame: desired present, actual present, frame ready. By AOSP's source the
  third is the same fence as timestats' acquire. HERE IT IS NOT: in every late run it says each frame was ready
  22 to 28 ms BEFORE its stamp, while the per-layer histograms of the same run put the fence 30 to 42 ms after
  the swap and the frame on the glass one or two refreshes late. It behaves as the time of the swap. "Ready
  early, shown late" was read off this column, and it sent the search into the display side for a day. The first
  two columns are sound (the stamp, and when the frame showed). Confirmed 2026-12-08 against a system trace: the
  third column reads near the queue time, never the frame's own GPU finish; a frame's own fate is read as in §18.6.
- **The global counters move with the cause and do not name it.** `missedFrames` and `clientCompositionFrames`
  rose with the late runs on the port (408 and 496 under the pen, against 20 and 31 by adb), which pointed at
  the system bars' GPU composition. Hiding both bars took `clientCompositionFrames` to 0 and the pan did not
  improve (row 6 below); the build before the port, which never had a GPU-composed layer, was late the same way
  (rows 5 and 9). THAT HELD FOR A FRAME OVER THE BEAT (rows 5, 6 and 9, 30 to 41 ms against 22.2). Once the lit
  frame fit the beat, the system's GPU composition WAS the cause of the rare late frames left (2026-12-08,
  §18.6): read `clientCompositionFrames` before and after a run first, and name the layer by the compositor's
  dump (§18.6, THE TASK HANDLE).
- **"adb against his pen" was never the pen.** The injected swipes of rows 1 and 2 held the beat where his pen
  did not, and that was read as a property of pen input. It was the picture each run stood on: the GPU's ms per
  frame at that zoom. SO AN INJECTED SWIPE IS A VALID INSTRUMENT FOR THE GPU'S MS PER FRAME: set the Magnify
  lamp and the zoom, swipe, read `post2acquire`. It still proves nothing about the feel under his pen (`input
  swipe` is a finger and waits on each event): the last proof of a cadence change is his own pan.
- **The zoom map's whole levels ARE the plate's rungs (corrected 2026-12-08, by reading the code).** Until
  2026-12-08 this trap said the opposite: that a whole zoom level (Center's zoom is level 2.0) sits at the same
  middle place of the plate's doubling as any other and that the plate's blend arm draws there too. The code
  says otherwise. The zoom map is spp = column × 2^(level − 2) (`samples_per_pixel_at`, main.cpp; level 2 one
  working column a pixel) and the plate's rungs are column × 2^n / 2 (`waveform_bar_frames`, render.h), so at a
  whole level the painters' step q (exact on the sixteenth-frame grid) is itself a rung, the bars' pitch P is
  exactly 1 px, and the plate is OUT of the fade band (`waveform_fade_band`'s strict test; render.h's THE FADE
  BAND: "at F = 1 a whole level is the one zoom of each doubling off the band"): one uniform row, one producer query, the cheaper arm.
  Every zoom between two whole levels is in the band and draws the blend arm, two pictures a pixel. The views
  the counts of 2026-12-07 and 2026-12-08 stood on are all in the band: the whole piece is the fit level, a
  fractional one (`fit_zoom_level`), and a pinch or the barrel rests wherever it is let go (the lit-cost study
  of 2026-12-08, read). So "a whole level is cheaper than between levels" does follow; by how much on this GPU
  at one view was never measured. What else moves the GPU's ms beyond the Magnify lamp (the picture's content,
  the canvas's height) is inferred, not measured (§18.6, WHAT IS NOT KNOWN).
- **A capture taken while `screenrecord` runs is not clean** (row 4): every frame is composited a second time
  into the encoder's display.
- **The panel idles to 30 Hz 245 ms into any rest**, a contact held still included; the 30 Hz blocks of a dump
  are those rests, and the keep-alive's third road (the pen or a contact at the canvas) is what holds 90 Hz
  under the pen since 2026-12-01.

### 18.4 The captures

All on the Galaxy Tab S10 FE, piece `550 - 1`, the panel pinned at 90 Hz, the beat 22.2 ms through row 15 and
33.3 ms in rows 16 to 20; 60 to 75 s of his
own panning and barrel zooming at the zoom he works at (about 90 s in rows 13 to 20), except rows 1 and 2 (scripted `input swipe` pans and
flings, about 34 s each, at the zoom three Zoom In taps reached, about 36 s of song across the screen). Read
with the rule of §18.2 from each run's own dump. "On stamp" is the share of frames shown on the refresh their
stamp asked for (`desired2present` at 4 or 5 ms); "33 ms" the share of shown steps one refresh long of the beat.

| # | Build | Driven by | Magnify | Frames | `post2acquire` mean (5 % .. 95 %) | On stamp | 33 ms steps |
|---|---|---|---|---|---|---|---|
| 1 | the port, `7d820959` | adb | lit | 1441 | 18.3 ms (17 .. 19) | 98.8 % | 0.3 % |
| 2 | the port, `7d820959` | adb | lit | 1422 | 18.2 ms (17 .. 19) | 98.7 % | 0.6 % |
| 3 | the port, `7d820959` | his pen | lit | 3229 | 34.5 ms (23 .. 44) | 16.7 % | 13.7 % |
| 4 | the port, `b53bf442`, `screenrecord` running | his pen | lit | 2320 | 41.7 ms (31 .. 50) | 2.9 % | 36.6 % |
| 5 | before the port, `f5481a41` | his pen | lit | 1920 | 31.5 ms (23 .. 42) | 31.1 % | 13.6 % |
| 6 | the port, `b53bf442`, both system bars hidden (a test patch) | his pen | lit | 1751 | 40.7 ms (26 .. 54) | 5.4 % | 37.0 % |
| 7 | before the port plus the fling and the stretch (the rebuild's Round 1) | his pen | DARK | 3258 | 15.2 ms (13 .. 17) | 99.9 % | 0.7 % |
| 8 | the same build as 7 | his pen | lit | 2853 | 39.9 ms (30 .. 48) | 2.3 % | 28.3 % |
| 9 | before the port, `f5481a41` | his pen | lit | 2666 | 30.2 ms (20 .. 42) | 44.6 % | 10.4 % |
| 10 | the same build as 7 | his pen | lit | 2821 | 39.9 ms (26 .. 48) | 5.9 % | 31.2 % |
| 11 | the port, `ae03f145` | his pen | DARK | 3206 | 14.4 ms (13 .. 16) | 98.8 % | 1.0 % |
| 12 | the port with no core, `66f148cb` (the lit ink's dim at 60) | his pen | lit | 3249 | 14.4 ms (13 .. 16) | 99.3 % | 0.7 % |
| 13 | Round 10, `f4fa9caa`: target view, a narrow trim, zoomed out, nearly the whole waveform under the scrim | his pen | lit | 3576 | 16.2 ms (12 .. 20) | 98.4 % | 1.3 % |
| 14 | the same build: target view, Reset Trim, no scrim | his pen | lit | 3759 | 12.4 ms (10 .. 16) | 98.5 % | 1.3 % |
| 15 | the same build: source view (mostly, his word) | his pen | lit | 3695 | 12.3 ms (10 .. 16) | 98.8 % | 1.3 % |
| 16 | the last build with the core, `ed742356`, with `kFrameBeat` 3 (the host's scratch build): the beat 33.3 ms | his pen | lit | 2619 | 19.7 ms (15 .. 24) | 97.0 % | 1.4 % at 44 ms |
| 17 | Round 11, `5ff68db8`: source view, the core alone | his pen | lit | 2470 | 20.3 ms (17 .. 25) | 98.9 % | 0.9 % at 44 ms |
| 18 | the same build: target view, a narrow trim (about 3:50 to 4:10), the whole song shown, the core and the scrim (then two tint records) | his pen | lit | 2596 | 23.7 ms (17 .. 27), the slowest bin 28 | 99.8 % | 0.7 % at 44 ms |
| 19 | the same build: target view, the phase column, Reset Trim, one reset selected, zoomed in on its lead-in band and out | his pen | lit | 2531 | 21.2 ms (17 .. 24) | 95.7 % | 1.2 % at 44 ms |
| 20 | the same build: source view | his pen | DARK | 2638 | 11.2 ms (10 .. 13) | 99.8 % | 0.9 % at 44 ms |

The Magnify lamp: rows 1 to 3 name it in their report; rows 5 and 6 by the tablet's config saved in that sitting
(`lit_lamps=magnify,restrict`); row 4's was not written down and is taken as the same standing lamp; rows 7 to 11
were set for the run, as row 12 was (`lit_lamps=magnify`), and rows 13 to 16 (2026-12-03, each about 90 s,
armed on his first touch; the flags on screen throughout, 293 warp markers and 439 phase resets, so no
many-flags run of its own). Row 16's "33 ms steps" column is its steps one refresh past its beat, 44 ms: 20 of
729 with the pen down (2.7 %), 17 of 1959 with the pen up and the view moving (0.9 %); every frame but two was
ready 8 to 32 ms before its stamp, so its late steps are the compositor's showing, not the drawing. The build of rows 7, 8 and 10 is not in this repository's history (the custom rebuild's one
round, on `f5481a41`; §18.5). Rows 17 to 20 (2026-12-03 evening, about 90 s each, the Magnify lamp set for each
run): `present2present` one hump at 33 ms in all four. ROW 19'S ONE UNEXPLAINED NUMBER: 4.3 % of its frames
shown one or two refreshes after their stamp (row 17 1.1 %, row 18 0.2 %, row 20 0.2 %), mostly in the pen-up
(fling) steps, two refreshes late 44 times against 8, 2 and 1; every frame ready at least 4 ms before its stamp
(ready less stamp -28 to -4 ms), so not the GPU: the compositor's showing or the app's scheduling. Its
differences from row 17: target view, the phase column's flags crowded zoomed out, deeper zooms, the band. The
planner's reading, unverified: the compositor takes a frame only if it is ready when it wakes, some ms before the
refresh, and the suspect is the lane repainting crowded flags; the capture's frames can be split by ready less
stamp. Not chased. (Not supported since 2026-12-08: the compositor latches without waiting for the fence
(§18.1), so a frame's readiness at the compositor's wake is not the cut, and the standing account of late
frames is a system layer composed on the GPU behind the app's frame, §18.6; row 19 itself was not re-read.)

His glass, row 7: "Looks smooth, totally smooth ... It's not the fling and it was not the stretch." Row 11:
"Yes, it was very smooth just now. Not perfect, but something like 96.5% to 99.8%." On Round 10 at 30, the host's
other scratch build on the same constant (2026-12-03): "30 fps may be acceptable - the wobbly scanner (limp noodle effect) is slightly
mitigated by the 4dp thickness"; "30fps might still drop frames, esp with scrim, but it masks that even more by
being naturally very low fps."

THE CAPTURES OF 2026-12-07 (session 227; Round 31, `rounds_log.md`): THE CORE AS A SECOND FAMILY OF BARS AGAINST
THE CORE AS A SWITCH OF THE ONE WAVE'S COLOR (render.h's WHY THE CORE IS A SWITCH OF COLOR AND NOT A SECOND BAR
DRAWN), AND THE SWITCH AT BOTH BEATS. THE INSTRUMENT: §18.2's per-layer block on the canvas's layer, driven by
adb: 14 injected swipes with their flings a run (alternating directions, 220 ms each, 1.1 s apart), piece
`550 - 1`, `waveform_grow=1`, palette `system`, tab B, the phase column, Magnify set for each run. THE SAME
SCRIPT ON BOTH BUILDS. "Late" is `desired2present` at 16 ms or more (a refresh or more after the stamp); the
beat in ms.

| # | Build | Beat | View | Magnify | Frames | `post2acquire` mean (5 % .. 95 %, max) | Late |
|---|---|---|---|---|---|---|---|
| A1 | `e2ceceb5` (the core a second family of bars) | 33.3 | target, his reset at 04:26.586 | lit | 594 | 16.6 (16 .. 17, 18) | 6 |
| A2 | the same | 33.3 | the same | DARK | 593 | 11.0 (8 .. 14, 16) | 0 |
| A3 | the same | 33.3 | three zoom steps out | lit | 579 | 20.2 (20 .. 21, 21) | 6 |
| A4 | the same | 33.3 | three zoom steps in | lit | 596 | 16.4 (14 .. 18, 18) | 6 |
| A5 | the same | 33.3 | source view | lit | 593 | 17.4 (17 .. 18, 18) | 5 |
| B1 | `f9af077f` (the switch of color) | 33.3 | target, his reset at 05:14.448 | lit | 594 | 10.9 (9 .. 13, 13) | 1 (44 ms) |
| B2 | the same | 33.3 | the same | DARK | 596 | 9.6 (7 .. 12, 13) | 0 |
| B3 | the same | 33.3 | three zoom steps out | lit | 584 | 11.4 (9 .. 13, 15) | 0 |
| B4 | the same | 33.3 | three zoom steps in | lit | 595 | 10.5 (8 .. 13, 16) | 0 |
| B5 | the same | 33.3 | source view | lit | 596 | 11.0 (9 .. 13, 13) | 0 |
| C1 | `f9af077f` | 22.2 | target, 05:14.448 | lit | 879 | 13.9 (13 .. 15, 16) | 7 |
| C2 | the same | 22.2 | the same | DARK | 880 | 10.1 (7 .. 13, 15) | 0 |
| C3 | the same | 22.2 | three zoom steps out | lit | 881 | 15.0 (14 .. 16, 16) | 9 |
| C4 | the same | 22.2 | three zoom steps in | lit | 881 | 10.3 (8 .. 12, 15) | 0 |
| C5 | the same | 22.2 | source view | lit | 885 | 10.7 (9 .. 12, 13) | 0 |
| D1 | `975452d9` (the second family; the fade's revert alone over `e2ceceb5`) | 22.2 | target, 05:14.448 | lit | 881 | 17.4 (16 .. 19, 20) | 14 |
| D3 | the same | 22.2 | three zoom steps out | lit | 880 | 18.9 (18 .. 20, 22) | 8 |

`present2present` one hump at the beat in every run (33 ms in A and B, 22 ms in C and D). Rows A and B stand at
different places of the piece (he moved between them), so A against B compares the builds only roughly; C
against D is the same view. NOT MEASURED: any of it under his pen (§18.3: an injected swipe measures the GPU's ms
a frame and proves nothing of the feel); the core as a second family of bars under his pen at 22.2 read 30 to
42 ms (the lit rows 3 to 6 and 8 to 10 above, 2026-12-02), under these swipes 17 to 19: the picture each run
stood on, as §18.3 says.

THE PLANNER'S READING OF THE LATE FRAMES, REFUTED IN SESSION 228 (the paragraph's own words first, then what
refuted it): in every run of the table a frame is shown late only where
`post2acquire` runs about 14 ms or more, AT EITHER BEAT (A and D at 16 to 20 ms: about 1 %; C1 and C3 at 14 to
15 ms: about 1 %; every run at 9 to 11 ms: none but B1's one), so the margin a frame has is not the beat less the
GPU's time: it looks like a fixed lead between the app's swap and the compositor's taking of the frame, which
points at WHEN IN THE BEAT THE APP SWAPS. This is the "ONE NUMBER UNEXPLAINED" of `ruled_not_built.md` (row 19's
above, and Round 12's proofs below) seen from a new side; the read-only study that would read the app's
scheduling and AOSP's latch rules against it was started and stopped on his word and WAITS FOR HIS WORD.
REFUTED (session 228, 2026-12-08: that read-only study, run on these same dumps): every late frame of the 27
runs of 2026-12-07 (this table's and the next's) was LATCHED AT ITS PROPER REFRESH AND SHOWN A REFRESH LATER
(`latch2present` at 19 to 22 ms, where 10 is normal, as many times as frames were late, within one, in every
run), and the late frames'
swap and fence were as early as the on-time frames' or earlier (in F1 the late frames' fence signaled 17 to
21 ms before their refresh, the on-time mean 15.6), so no lead between the swap and the compositor's take
explains them. What tracks the late frames is the LENGTH OF THE APP'S GPU JOB (clean at 11.4 ms or under, late
at 13.9 or over, at either beat) while another GPU client waits behind it. The standing account is §18.6.

THE TWO-BUILD COMPARE (`975452d9` against `f9af077f`, the same launch view, the same key sequence, the canvas
rows of each capture): Magnify DARK byte for byte in all four states (as found in target view, source view,
three zoom steps in, three out); Magnify LIT differing in 2.4 to 3.9 % of the canvas's pixels, all inside the
core's rows, along its flanks. The planner's eye on the captures: the core reads a little thinner and less
solid, having no sideways grow. The shader's two sources pass `glslangValidator` as ES 3.00 fragment shaders at
every grow the key admits (0 to 8); the first launch linked every program.

THE CAPTURES OF 2026-12-07 CONTINUED (session 227, after Magnify 02, `22c1ebe1`: the core's band grown sideways
on the CPU, gl_canvas.cpp's `upload_list`, THE CORE'S BAND GROWN SIDEWAYS): THE SWITCH WITHOUT AND WITH THE
SIDEWAYS GROW, AT THE 22.2 ms BEAT. The same instrument and script as the block above; both builds from a fresh
launch at the same saved view, source view standing at the launch, his reset at 05:14.448. Columns as above,
the beat 22.2 ms in every row.

| # | Build | View | Magnify | Frames | `post2acquire` mean (5 % .. 95 %, max) | Late |
|---|---|---|---|---|---|---|
| E1 | `34b004e6` (the switch, no sideways grow) | target | lit | 879 | 10.8 (8 .. 13, 14) | 0 |
| E2 | the same | target | DARK | 881 | 9.4 (8 .. 11, 12) | 0 |
| E3 | the same | three zoom steps out | lit | 861 | 11.1 (9 .. 13, 15) | 1 |
| E4 | the same | three zoom steps in | lit | 880 | 10.3 (8 .. 12, 14) | 0 |
| E5 | the same | source | lit | 885 | 10.5 (9 .. 12, 13) | 0 |
| F1 | `22c1ebe1` (the sideways grow on the CPU) | target | lit | 881 | 10.7 (9 .. 12, 14) | 9 |
| F2 | the same | target | DARK | 877 | 9.3 (8 .. 11, 12) | 0 |
| F3 | the same | three zoom steps out | lit | 859 | 10.9 (9 .. 13, 14) | 10 |
| F4 | the same | three zoom steps in | lit | 880 | 10.3 (8 .. 12, 14) | 10 |
| F5 | the same | source | lit | 882 | 10.7 (9 .. 13, 13) | 3 |

THE GPU'S TIME DID NOT MOVE; THE LATE FRAMES DID: 1 of 4,386 frames before the step, 32 of 3,502 lit frames
after it (about 1 %), no dark frame late in either. THE PLANNER'S READING, REFUTED IN SESSIONS 228 AND 229 (its
own words first, then what refuted it): the pass runs on the loop
thread before the swap at every new revision, so on every moving frame, and that small CPU time tips frames past
whatever the cutoff is; with the reading above (frames go late where the GPU's time passes about 14 ms, at
either beat) it says the app hands its frame over with very little room. THIS PAIR OF BUILDS IS A SWITCH FOR THE
HUNT: the same script, the same GPU time, about 0 % late against about 1 % (`ruled_not_built.md`, section 4,
ONE NUMBER UNEXPLAINED; the investigation is next session's first work by his plan). REFUTED: the on-time
frames' mean swap-to-glass, old build against new, read 26.84 / 26.74, 27.44 / 27.34, 26.12 / 26.10 and 27.26 /
27.28 ms, so the pass moved the swap 0.1 ms or less (session 228's study, these dumps); the late F runs carried
47 to 49 status-bar redraws where the E runs carried 0, 0, 0 and 24; and session 229 ran the two saved builds
interleaved at his view, late alike (`34b004e6` 11 and 4 late, `22c1ebe1` 6 and 10): THE SWITCH WAS THE
SESSION, NOT THE BUILD, and the investigation ran in sessions 228 and 229 (§18.6). NOT MEASURED THEN: either
build under his pen (`22c1ebe1` counted under it in session 228, §18.6); his glass on Magnify 01 at this beat: "It looks great and works great. It feels great at 45."

THE TWO-BUILD COMPARE (`34b004e6` against `22c1ebe1`, the same launch view and key sequence): Magnify DARK byte
for byte in all four states; Magnify LIT differing in 2.5 to 4.0 % of the canvas's pixels, the core solid again
and, on the planner's captures side by side, close to the picture of the second family of bars (`975452d9`).

### 18.5 What the captures say, and what was ruled

- **Every lit run under his pen is GPU-bound, on both engines; both dark runs are on time.** Lit: 30 to 42 ms
  from the swap to the fence, the chrome painted by the app (rows 5, 8, 9, 10) and the chrome Android's own
  (rows 3, 4, 6) alike. Dark: 15.2 and 14.4 ms, 99.9 % and 98.8 % of frames on their stamp (rows 7 and 11). So
  the hitch was not Android's Material chrome, not the system bars, not the fling and not the stretch. (That
  hitch was a frame over the beat. The rare late frames of a lit frame inside the beat, about 1 % at 22.2 ms,
  are another matter, and there the system bars' GPU composition was the cause: §18.6.)
- **By the code's reading the cost was the lit picture's second bar, the core** (the picture of these captures; it left
  the code on 2026-12-02). With the lamp dark the plate
  drew one family of bars and no inner (`n_i = 0`); lit it drew two, the outer in the ink and the inner as the
  core over it, and the core's edges fall inside the outer's solid interior, where the fast paths would
  otherwise end the pixel (`gl_canvas.cpp`'s head: THE COMPOSITE, THE EXACT FAST PATHS). The plate's own note
  of 2026-11-16 measured a lit pan between levels at GPU p50 / max 20 / 21 ms, one ms under the beat. MEASURED ALONE ON 2026-12-02 (row 12): the lit picture without its core, under his pen, is 14.4 ms from the
  swap to the fence with 99.3 % of frames on their stamp, the dark picture's own cost (row 11), the lit ink's
  dim included; from the same run's `--latency` and getevent, 815 of 836 moving steps under the pen at two
  refreshes and 21 at three. The dark and the lit runs were at his own zooms in different sittings.
- **Not separated.** The lit runs group by build: 30 to 35 ms where the barrel's zoom has no fling (rows 3, 5,
  9), 40 to 42 ms where it has one (rows 4, 6, 8, 10). One capture each, natural pans; no mechanism is claimed,
  and with the lamp dark the same builds are on time (rows 7 and 11). Whether the GPU runs at its full clock
  under the pen is not known either.
- **The custom rebuild.** On 2026-12-01, with the cause not yet found and his feel that the build before the
  port was "more stable and sturdy", a rebuild was planned: the chrome painted by the app again, in Material 3
  Expressive's look, on `f5481a41`. Its first round (the fling and the stretch on that base) landed on his host
  and gave rows 7, 8 and 10, which with row 11 showed the engine was not the difference. He ruled on 2026-12-02:
  "Keep the port, dump round 1, adopt the port, reinstate the port as round 2"; "We're committing
  to this to the port". Main went back to `ae03f145`; the round is kept nowhere. The rebuild's reading of
  Material's pages is kept as a reference, `spec_as_read/`.
- **The ruling on the picture, 2026-12-02 (a record):** Magnify lost its core ("no inner core ever"), and no
  second bar was drawn in its place: one on / off lamp on both channels ("Only on both and off on both"), lit the
  levelled bar alone on the very shader path the dark picture runs, its ink then blended toward the canvas's
  ground by the leveler's gain (the dim left that evening). The modes ruled that morning (a raw picture beside a
  magnified one) and a readout of the level were dropped the same day (closed_questions.md, "The port
  adopted"). Built in Round 3: the producer handed no inner, and the inner's code left.
- **What stood from 2026-12-03 (Round 11) to 2026-12-07 (Round 31): THE CORE IS BACK AT A 33.3 ms BEAT** (architect: "i lean 30fps with
  core"; "inner core is very helpful for orientation and the spring is also for style cohesiveness, so both
  should coexist"). Row 16 measured it: the last build with the core, with only `kFrameBeat` 3 changed, under
  his pen, 19.7 ms from the swap to the fence where the same core read 30 to 42 ms at 22.2 ms; the GPU fits the
  33.3 ms beat and the queue no longer backs up. So the beat is 30 (`g_frame_beat`'s block; the device's `frame_beat` since 2026-12-04, three the safe beat) and Magnify lit is
  two bars again, the core on its own program, the dark picture's program untouched (render.h's paragraph of
  the reason, then WHY TWO BARS ARE DRAWN AT THIS BEAT, now WHY THE CORE IS A SWITCH OF COLOR AND NOT A SECOND
  BAR DRAWN; gl_canvas.cpp's THE TWO PROGRAMS). Still out: a mode, a readout, a dim or a color by the
  magnification, the split frame rate.
- **What stands, 2026-12-07 (Round 31): THE CORE IS A SWITCH OF THE ONE WAVE'S COLOR** (architect: "we draw only
  one wave, and where the inner core would overlap with the outer, we switch the color"; "the goal is 45 a
  second ... an extremely smooth 30 or a decent 45 is the goal"; Magnify 01, `f9af077f`): lit, the levelled
  bar alone, its ink inside the core's band in the core's tone, on the core program, the dark picture's program
  untouched (render.h's WHY THE CORE IS A SWITCH OF COLOR AND NOT A SECOND BAR DRAWN; gl_canvas.cpp's
  `kListCoreFragmentShader` head, THE COST). By injected swipes (§18.4's captures of 2026-12-07) the lit frame
  is 10.3 to 15.0 ms at the 22.2 ms beat, where the second family read 17.4 and 18.9; NOT YET UNDER HIS PEN
  then (under it since session 228, at his coarse zoom 18.6 ms: §18.6; the numbers of §18.4 to §18.6 are those of the builds before GPU 01 to 03 of 2026-12-09, today's at the end of §18.6). Three (30 a second) is the safe beat and
  no beat is named the default (architect 2026-12-08: "We don't need to name a default, I guess."); which one a
  device runs is its config's (`g_frame_beat`'s block). Since Magnify 02, `22c1ebe1`, the same
  day, the core's band is grown sideways on the CPU as well as vertically in the shader (gl_canvas.cpp's
  `upload_list`, THE CORE'S BAND GROWN SIDEWAYS): the GPU's time unchanged, about 1 % of the lit frames late at
  the 22.2 ms beat (§18.4, rows E and F).
- **The scrim's cost** (rows 13 to 15, Round 10 at the 22.2 ms beat): about 4 ms of GPU a frame at full
  coverage (12.4 to 16.2 ms mean, 16 to 20 at the 95th), the cadence unchanged in all three; the scrim held
  that beat. WITH THE CORE AT THE 33.3 ms BEAT (rows 17 and 18, Round 11): 20.3 ms alone, 23.7 ms with the
  scrim over most of the waveform, its slowest bin 28 (about 3.4 ms between the two runs, each its own view and zoom), the beat held. The scrim was then a tint
  record, every pixel under it shaded a second time; told so, the architect ruled it a switch of the list's
  first pass ("then we have a problem that it should have been built like that from the start"; 2026-12-03),
  built in Round 12 (`GuiCanvasSink::scrim`, canvas_sink.h's and gl_canvas.cpp's THE SCRIM): no fragment
  shaded twice, about 18 scalar operations a fragment of the records it dims, no fetch.
- **The two cadence tests were dropped (2026-12-02).** A stamp for the system's own expected refresh and a flat
  30 (`kFrameBeat` 3) were cut as one-line tests while the cause was thought to be on the display's side;
  neither was run then. THE FLAT 30 WAS RUN ON 2026-12-03 (row 16) and is the beat since; the stamp test stays
  dropped unrun.
- **The dark picture skips the color arithmetic** (architect 2026-12-02: "I felt no cost but I think we should do it
  on principle"; Round 5): a per-plate switch in the shader, a dark plate's covered
  pixel taking the ink's own word with no center placement, no share fetch and no mix, byte for byte the picture the
  arithmetic gave (`kListFragmentShader`'s head, gl_canvas.cpp). Row 20 is a dark run on a build that has it,
  11.2 ms against row 11's 14.4 before it; the two are different sittings, zooms and beats, so nothing is
  attributed to the switch.
- **His glass, Round 3 installed (2026-12-02):** "I felt no cost". No capture of the round has reached the
  planner.
- **Round 11 as built is measured** (rows 17 to 20, 2026-12-03): every case holds the 33.3 ms beat on the GPU,
  the worst the core with the scrim as a tint, 23.7 ms mean and 28 at its slowest bin (the host's estimate had
  been about 24 mean, the worst near 33).
- **The proof owed** for Round 12 as built: Magnify lit with the core at the 33.3 ms beat, under his pen,
  target view with a narrow trim over most of the waveform, the scrim now the first pass's switch:
  `post2acquire` expected about the core's own 20 ms (row 17), where the tint read 23.7 (row 18); and A
  STRETCHED FRAME'S COST, Magnify lit, over repeated Go to Start / Go to End into a wall, where a key's flight
  now shows its overshoot as that wall's stretch (canvas_scroll.h's THE CAMERA IN FLIGHT, 3): each such frame
  is the stretch pass's frame, drawn whole into the offscreen target and shown through one more pass, about 8
  frames a skip at the 30 beat, with A GIVE'S FRAME beside it, a key's flight past a zoom limit (Fit to the
  whole song) or the barrel past one, where the limit gives about its pivot in the same pass (canvas_scroll.h's
  THE WALLS: a few operations more, no extra fetch); and A SLIDING FRAME'S COST, Magnify lit, over repeated switches of tab and
  of Source / Target (canvas_scroll.h's THE SLIDE): a plain frame into an offscreen target plus one
  full-viewport pass of one fetch a pixel, a stretched frame's cost, the first frame of each slide apart (it
  draws the last frame's list once more into the second target). adb can pre-check the GPU's ms per frame at a
  set zoom first.
- **Round 12's proofs, measured** (the host, 2026-12-03, the build of `71f4e851`, his pen, about 90 s a run,
  Magnify lit, the 33.3 ms beat; `post2acquire` mean, its 5 to 95 % and its slowest bin):
  - THE SCRIM AS A SWITCH COSTS NOTHING MEASURABLE: target view, a narrow trim over the whole song shown, 2618
    frames, 20.2 ms (15 to 24, 25), 97.5 % on their stamp, where the tint read 23.7 (row 18) and the core alone
    20.3 (row 17). The two-build compare against Round 11: byte for byte inside the trim; under the scrim 71 %
    of pixels differ by one level and 797 by two, over the whole dimmed area and not at its edges alone.
  - THE STRETCHED AND THE GIVEN FRAMES FIT THE BEAT: source view, Go to Start / Go to End from far and Fit from
    a deep zoom, 41 presses, 1289 frames, the slowest bin 31 ms of 33.3, the tail 22 to 25 ms about the core's
    own (the 11.9 ms mean is the song's silent end). 17 % of frames were shown late with every one ready as
    early as the frames on time: not the app's GPU.
  - THE SLIDES DO NOT HOLD THE BEAT WITH MAGNIFY LIT: A / B then Source / Target about a second apart, 89
    presses, 1621 frames, 27.1 ms (mode 24 to 25; 218 frames 31 to 66), 38.6 % on their stamp; the slide's
    first frame three refreshes late in 33 of 88 slides (the double draw), and most later frames one refresh
    late. By adb, lit against dark, the same driver: lit 27.6 ms (typical 23 to 24; 61 frames 48 to 70), dark
    11.7 ms (typical 10 to 11, the first frame's double draw 21 to 27): the slide's pass is cheap and the
    overrun is the core's, made worse by it. On his glass: "slides felt fine". Not ruled on.
  - THE LATE FRAMES OF ROW 19, split by zoom (target view, the phase column, 2148 frames, 21.1 ms): zoomed out
    3.8 % shown late, zoomed in 2.7 %; the gap is about one point and both halves are mostly on time, so the
    CPU lane's crowded flags are neither proven nor ruled out; row 19's 4.3 % did not reappear as such.
  - THE CHROME'S OWN WINDOW DRAWS ON EVERY PRESS (timestats, per layer): about 40 frames a press at 90 Hz, the
    stock press ripple and the button group's morph, sharing the GPU with the canvas; even dark, a quarter of
    the slide's frames were shown one refresh late with the GPU done in about 11 ms. The host's suspect for
    frames ready early and shown late, unproven. (Since 2026-12-08 the account of frames ready early and shown
    late is §18.6, another GPU client's job waiting behind the app's; the chrome's own drawing is one more such
    client by session 228's study, INFERRED, not measured.)
- **Round 13's proofs, measured** (the host, 2026-12-04, by adb unless named, the build of `972dd46b`, piece
  `550 - 1`, Magnify lit; `post2acquire` mean and its bins, "on stamp" from timestats, the steps at three refreshes
  of the 30 beat):
  - THE COLUMN SWITCH ON A CROWDED LANE HOLDS THE BEAT: target view, the phase column, Fit (the whole song, about
    730 flags), the 33.3 ms beat, Warp / Phase Reset tapped by adb. Slow, 1.2 s apart, 12 pairs: 286 frames, 23.1
    ms (22 to 24; 4 frames 26 to 32), 37.4 % on stamp, 251 of 284 steps at three refreshes. Fast, 0.3 s apart, 12
    pairs: 286 frames, 23.1 ms (22 to 24; 6 at 27 to 30), 17.5 % on stamp, 261 of about 300. THE CONTROL, the
    Magnify key toggled 12 times 1.2 s apart (a key, no lane rebuild): 178 frames, 17.7 ms (10 to 24), 50.6 % on
    stamp, 174 of 204. The lane's rebuild costs nothing visible: the GPU at the core's own cost, every frame ready
    about 10 ms before its stamp (the late ones -32 to +3 ms slow, -32 to -1 fast, -29 to +2 the control). The
    frames shown a refresh late are the kind Round 12's proofs showed under key presses, and the control shows
    them too: the chrome's window drew 796, 845 and 395 frames at 90 Hz in the three runs (its stock press
    animations), more in the fast run (two presses' animations overlapping). Not the canvas.
  - A SLIDING TRIM HOLDS: the presets "expo" and "recap" applied in turn from their page, 10 rounds (the scrim's
    slide, the camera's flight and the page's close), the 33.3 ms beat: 20.6 ms (18 to 24, one frame 33), 86.2 %
    on stamp, 410 of 427 steps at three refreshes, every frame ready early (the late ones -28 to -1 ms).
  - THE BEAT AT 2 (`frame_beat=2`, the 22.2 ms beat), THE WORST CASE, cold start, Fit, target view, 8 rounds of
    A, B, Source, Target 1.2 s apart (the slides, 27.1 ms at the 30 beat in Round 12): 708 frames, 41.0 ms (29 to
    74; 703 frames over 30 ms), 0 % on stamp; 464 steps at two refreshes, 217 at three, 14 at four or more: the
    GPU cannot finish a lit slide's frame in two refreshes, the queue backs up and the slides run at about 35 to
    40 a second, unevenly. The chrome drew 823 frames at 90 Hz meanwhile.
  - THE BEAT AT 2 UNDER HIS PEN (75 s armed on his first touch, target view, the warp column, his trim): 3090
    frames, 175 pen downs, 43 barrel edges. Steps: 2593 (84 %) at two refreshes, 435 (14 %) at three, about 40 (1
    %) longer; pen down 918 of 1101 at two and 151 at three, fling and settle 1675 of 1979 at two and 284 at
    three. `post2acquire` two humps, 17 to 22 ms (about 650 frames, the GPU's own cost of a lit frame) and 33 to
    46 (about 2000, the same frames waiting in a backed-up queue), mean 33.1 against 22.2. Shown after stamp: 0
    refreshes 21 %, 1 refresh 51 %, 2 refreshes 27 %: the queue runs one to two frames deep, so from pen to glass
    a frame shows about three refreshes after it is asked for, about the 30 beat's own delay, while the rhythm is
    mostly 45. His glass: "It looked fine to me"; then "It looks fine at 45 ... much smoother visually". The
    tablet stands at `frame_beat=2`, his choice; three stays the safe beat, and no beat is named the default
    (architect 2026-12-08; `g_frame_beat`'s block).
- **THE HOVER, before and after its state layer (2026-12-05; `d6e864b3` against `c66953a5`).** The instrument: a
  `uinput` stylus hovering (tool pen, no touch) gliding along one row between x 300 and 2000 device px, a
  triangle of 4 s, a report every 8 ms, about 20 s measured: timestats on the canvas's layer and every thread's
  utime + stime from `/proc` before and after (CPU a frame = the difference over the layer's frames). Row 400 is
  the waveform's upper half (the line and its bar in the lane), row 1000 the lower (the line alone). `550 - 1`,
  tab B, target view, zoomed in (the ruler 4:22.5 to 4:25), `frame_beat=3`, the baseline palette. BOTH BUILDS
  ALIKE, two or more runs each: 603 to 607 frames, every step 33 ms but a handful; swap to fence 18.0 ms
  (17 to 19) with Magnify lit, 11.3 to 12.0 dark; the loop thread 5.7 ms a frame with the bar and 4.8 to 5.0
  without (the lane's two small boxes repainted cost about 0.7 ms), the UI thread 4.7 to 5.0, the process 12.7
  to 13.9. A layer in place of an opaque line costs nothing that shows: the same record at another percent on
  the GPU, a blend in place of a store on about 10 by 92 px of the lane. (desired2present read 5 ms in some
  runs and 16 in others on the same build. Read then as the compositor's queue showing the frame a refresh
  earlier; CORRECTED 2026-12-08 by session 228's study: a run whose frames read 16 ms throughout is a run shown
  a refresh LATE throughout, a standing state of the compositor's (after a late frame Samsung's composer keeps
  the following frames one behind, §18.6). The swap-to-fence times alike, so still no cost of the app's; what put
  those runs a refresh behind was not measured (the system's hover pointer drawn for the stylus is a candidate,
  unverified).) THE BAND'S BYTES on a capture, the ground #141218 under #CAC4D0 at 8 %: the lane (35, 32, 39),
  the exact mix rounded once; the waveform (34, 33, 39), a blend unit stepping its premultiplied source and its
  alpha as bytes; one byte step apart in two channels, left as it is.
- **THE WAKE'S RESIZE AND THE BLACK BAND (2026-12-05; his report of session 214: after closing and reopening the cover,
  the ruler moved down and the waveform compressed, "an empty black lane between the top icon strip and the ruler").**
  By adb, at every wake (the power key or the cover) the taskbar leaves the window for a moment: the canvas's
  surface grows from 2304x1124 to 2304x1220 and 15 to 30 ms later shrinks back (the log's `window WxH` lines). In
  about one wake in five to twelve the frame painted after the shrink landed in a buffer the driver had dequeued at
  the old size: GL's origin is the bottom left, so the frame filled only the buffer's foot rows, and the compositor
  scaled the whole buffer into the view, a pure black band 88 px under the top row (96 x 1124/1220) over the picture
  squeezed by 0.921 (1124/1220), standing until the next frame, which an idle canvas never asks. `dumpsys
  SurfaceFlinger` showed the canvas's BLAST layer holding a 1220-tall buffer in 2304x1124 bounds. THE FIX
  (`GuiPlatform::adopt_window`'s THE FRAME AFTER A RESIZE, the proof in its comment): a kept EGL surface is
  destroyed and made again at an adoption, as the platform's `GLSurfaceView` does (AOSP android-15.0.0_r1,
  `GLThread.guardedRun`), so the new surface's first dequeue is at the size as it stands. Verified: 30 power
  cycles by adb with the app in front, 12 of them resizing the surface, no band (before the fix 3 bad of about 20
  resizing wakes). SINCE 2026-12-06 THE RE-MAKING IS AT EVERY RESIZE CALLBACK, not only where the size sampled at
  the adoption moved (the outside review: a wake's two callbacks can both reach the loop after the size has
  returned, each reading no move; `GLSurfaceView` keeps a flag for the callback, `GLThread.onWindowResize`).
  Verified: 28 power cycles by adb under `material`, the canvas idle, a capture after each: no band; the log's
  38 adoptions, 10 wakes moving the size (`window 2304x1220` then `window 2304x1124`), no EGL failure, the
  process alive. An unmoved re-making prints no line.
- **A TARGET-VIEW PRODUCER PASS A FRAME, BEFORE THE MAP'S BLEND (2026-12-07, session 225; measured before Motion
  01 was briefed, the first of the study's two unknowns).** The instrument: the loop thread's utime +
  stime from `/proc` before and after, over the canvas layer's frames in timestats (CPU a frame = the difference
  over the frames), as for the hover above. `550 - 1`, tab B, target view, Magnify lit, `frame_beat=3`. A ZOOM
  KEY'S FLIGHT, which re-reads every bar through the map each frame: 17.1 ms a frame zoomed in (a 3 s window), 18.4 ms at Fit. THE CONTROL, Magnify's own toggle: 17.5
  ms. A full target-view producer pass a frame is in the noise of a lit frame, under the 33.3 ms beat; the blend
  was built on it (canvas_scroll.h's THE MAP'S BLEND, ITS COST), and Motion 02 then took the producer out of
  every moving frame but the first (render.h's THE PLATE'S BARS UNDER THE MAP'S BLEND).

### 18.6 The late frames' cause and its cure (2026-12-08 / 09, sessions 228, 229, 231 and 242)

WHAT WAS SEEN. Once the lit frame fit the 22.2 ms beat (Magnify's core a switch of the one wave's color, Round
31), about 1 % of the lit frames were still shown a refresh late by injected swipes (§18.4, rows C, E and F),
in bursts. UNDER HIS PEN AT 45 (session 228, `22c1ebe1`, his coarse zoom, the whole piece on the screen;
timestats over his own strokes, nothing injected): 3,907 frames, `post2acquire` mean 18.6 ms (mostly 17 to 20,
NOT the 10 to 11 of the script's lighter view: §18.3, "adb against his pen"), 44 late (1.1 %: 42 one refresh,
2 two), 24 steps of 33 ms and 14 of 44; 41 frames with `post2acquire` at 22 ms or more, about the late count
(histograms, no per-frame join). His glass at 45 earlier that session: "I'm not seeing anything late right now.
Although granted, the late frames are very few." THE 60 SCRATCH (his idea, never committed: the panel pinned at
60 Hz and every frame one refresh, 16.7 ms; Motion smoothness at Standard for it): "it felt quite hitchy ... At
coarse zooms ... a little catchy and hitchy. In fact, quite a good bit", finer zooms smooth; under his pen 5,580
frames, 70 % on their refresh, 29 % one late, 13.5 % of steps doubled, `post2acquire` mean 23.4 ms (13 to 38):
at 60 the lit frame queues on the GPU, his eye and the instrument agreeing. In session 229, under his pen with
the task handle's setting off (below): at 45 "feels quite smooth" (11 late of 872, the status bar redrawn 29
times); at 60 "very hitchy" (38 % late, the GPU 26 ms).

THE CAUSE (session 229, each frame's own fate, below): the lit frame at his coarse view is ONE GPU JOB OF 18 TO
20 ms, about 19 of the beat's 22.2 (THE NUMBER BEFORE GPU 01 TO 03 OF 2026-12-09; that gesture's number is 15.0
ms now, and the working gestures' 11, THE FOUR GESTURES AND THE THREE CUTS, below). When SurfaceFlinger composes a SYSTEM LAYER ON THE GPU (client composition:
the status bar at its redraws, One UI's task handle at every touch), the compositor's small RenderEngine job
waits behind ours (8 ms mean, 21 at most), that display frame is shown a refresh late, and Samsung's composer
keeps the following frames one behind: a burst of about seven (WHICH SYSTEM LAYER IS THE GPU'S, counted state by state in
session 247: THE STATUS BAR, NOT THE BOTTOM BAR; §18.11). The app's own job's tail is not it: frames ready
1 ms before the glass were on time. Session 228's study had pointed there from the dumps and AOSP (level 3; its
leading explanation, INFERRED until the trace): in the late runs the task's decoration layer took 7 to 26 ms
from post to fence for its tiny draw and RenderEngine 4 to 21 ms (0 to 1 and 1 to 2 in the clean runs), and lateness followed the app's GPU job, clean at
11.4 ms or under and late at 13.9 or over, at either beat. In the trace a frame composed on the GPU carries
`ClientCompositionCacheMiss`, and its job's wait `waiting for RE Completion`. The planner's two readings of
§18.4 (a fixed lead at the swap; Magnify 02's CPU pass tipping frames) are refuted there.

THE INSTRUMENT: EACH FRAME'S OWN FATE, NO SCRATCH BUILD. A system trace, `atrace --async_start -c -b 98304 gfx
view input sched freq idle hal` (text, about 90 MB for 25 s), stopped by `atrace --async_stop` into a file,
together with `dumpsys SurfaceFlinger --latency '<layer>'` polled every 1.3 s (its ring holds 127 frames,
desired, actual and ready, in monotonic ns; `<layer>` is the canvas's bare name out of `--list`, no
`RequestedLayerState` wrapper). JOIN BY THE DESIRED STAMP: SurfaceFlinger's slice `not current
desiredPresentTime: X expectedPresentTime: Y` carries the frame's stamp; the next `latchBuffer ... - N` instant
names the frame; the app's `Trace GPU completion fence n` and `waiting for GPU completion n` give its queue and
its GPU finish. The trace's clock is boot time and the ring's monotonic: the offset is a frame begin plus its
`vsyncIn`, less Y. SurfaceFlinger's main thread is the tid equal to its pid; the app's loop thread is the one
carrying `AChoreographer_vsyncCallback`. THE TRAPS: the ring's third column is not the GPU's finish (§18.3);
SurfaceFlinger's `fence at idx: N is X before frame begin` is the EXPECTED present, not the fence's signal; the
first one or two frames after a rest count late against a stamp 4 to 5 ms after the callback and are not a
hitch; the latch is unsignaled (§18.1), so a frame's readiness at the latch decides nothing.

THE COUNTS OF SESSION 229 (by adb, Magnify lit, the whole piece, three long drags a run, about 980 frames a
run): the bars shown and the task handle on, 36, 28 and 41 late; the handle's setting off
(`multi_window_menu_in_full_screen` 0), 4; THE STRIPS, a scratch never committed (the list's draw as eight
scissored strips, a fence sync forcing each submission, so another client's job waits for a strip and not for
the frame; the picture byte for byte; about 2 ms more of the loop thread; four strips did not do it, and a low
context priority did nothing), with the handle on, 2, 3 and 2; BOTH BARS HIDDEN, the canvas at its height
(a scratch), 2, 2 and 2, no frame composed on the GPU, the GPU 19.0 ms, no doubled step; both bars hidden and
the canvas 14 % taller (1280 px), over the beat: 118 of 922 steps doubled. The two saved builds of §18.4's
rows E and F interleaved at his view: late alike. His word on the strips: "reasonable, but ... a little bit
like a hack"; with the bars hidden nothing needs them, and they are the fallback if the bars ever stay. Under
his pen on the bars-hidden scratch: "looks and feels good" (59 late of 1,465 with 271 system compositions: he
had swiped the bars in to look; not separable).

THE CURE, RULED AND BUILT (the status bar's half stands; the bottom bar shows again since 2026-12-10, §18.11): THE SYSTEM'S BARS HIDDEN ON THE MAIN PAGE (architect, session 229's end: "Yes, those
were written on the assumption that the system's bars didn't have this kind of impact ... 2 rules reversed.
Yes, that's approved"; Round 32, `rounds_log.md`; the rule and its measured reason at `MainActivity`'s class
comment), the beat 45 on his tablet, 60 dropped for this tablet and 90 out; the page takes the system's own two
bar heights, and of a canvas too tall for its beat: "If the waveform is too big for the canvas, then we give it
the frame rate." THE PROOFS, session 231, every build on one script (THE COUNT'S SCRIPT, below); "late" is a
frame shown more than 11.3 ms after its stamp, a refresh or more, by the canvas layer's `--latency` ring:

| Build | Late, a run | Frames composed on the GPU |
|---|---|---|
| Layout 04, `16909d37` (bars hidden, the transient behavior) | 3, 2, 2 of 981, 981, 982; `post2acquire` 18.9, 19.0, 18.9 ms | 0 (`clientCompositionFrames`); missed +3, +4, +4 (hwc) |
| Layout 05, `a12176d6` (the controller's default behavior, the opaque swipe-in) | 26, 34 of 965, 969 | +119, +117 a run; missed +42, +30 |
| the round-tops scratch on Layout 05, flat / round | 32, 37, 28, 23 / 29, 23, 30, 26 | (as Layout 05) |
| Layout 06, `647df59d` (the transient behavior again) | 1, 2, 5 of 982, 982, 981; `post2acquire` 18.9 to 19.0 ms | 0 |
| the round-tops scratch on Layout 06, flat / round | 4, 5, 2, 9 / 2, 5, 2, 2, each of about 982 | 0 |
| Magnify 03, `8756a77f` (round tops on the CPU) | 7, 2, 2 of 982, 980, 981 | 0 |

Pooled, without round tops 35 late of 9,819 (0.36 %: Layout 04, Layout 06, the scratch's flat mode), with them
22 of 6,869 (0.32 %: the scratch's round mode, Magnify 03). A RUN SWINGS 1 TO 9 ON IDENTICAL CODE: three runs do
not separate two builds, and the round-tops pass does not run on a pan (below).

THE TASK HANDLE. Read in `dumpsys SurfaceFlinger` 0.9 s into a pan on Layout 05: a layer "Caption of Task"
(its task's number after it), 200 x 56 px at the screen's top center (its display frame 1383 1054 1439 1254 in
the panel's portrait coordinates), composition type CLIENT (the GPU), gone 3 s in and at rest: One UI's task
handle, the pill at the top center (the planner's reading: the multi-window handle of session 229, whose
setting is `multi_window_menu_in_full_screen`). Under the controller's default behavior it shows at every
touch on the app; under the transient (sticky immersive) behavior it never shows. So Layout 05's truly opaque
swipe-in brought back the very composition the bars were hidden to remove, and Layout 06 went back to the
transient bar. TO NAME A LAYER COMPOSED ON THE GPU: `dumpsys SurfaceFlinger` taken 0.9 s into a long injected
swipe (`input swipe` of 7 s), its "HWC layers" table, the row whose composition type is CLIENT.

THE LIT PACK'S COST (Round 33's scratch, a pack timer never committed; Magnify lit, the whole piece, about
10,160 bars): about 126 µs a pack with the box (127.9 and 123.5) and 132 µs with round tops (131.8), 200 packs
each during pinch zooms. A PAN DOES NOT PACK (no pack in about 8,000 panned frames); a zoom packs every frame,
about 0.13 ms of the loop thread. (Session 242, 2026-12-09, from the owner comment, gl_canvas.cpp's THE COST above
the lit pack: "A PAN THAT MOVES THE CAMERA PACKS EVERY FRAME, AS A ZOOM DOES", and only a pan frame that moves no
camera packs nothing. The pan counted here was a parked camera under the walls' stretch, so "a pan does not pack"
is true of that gesture alone.)

THE COUNT'S SCRIPT, as a recipe. Piece `550 - 1`, Magnify lit, `frame_beat=2`; from his saved page tap Source and
then Warp on the top row, then four injected pinches out reach the whole piece (a relaunch returns his saved
page after, the camera being unsaved state); then three slow pans of 7 s a run by `input swipe` (a steady
drag, WITH THE WHOLE PIECE IN VIEW A PARKED CAMERA UNDER THE WALLS' STRETCH, NOT A PAN THAT MOVES THE CAMERA: it
measures the drag at the walls, its 18 to 20 ms that gesture's number, 2026-12-09, session 242); THE LATE COUNT off the canvas layer's `--latency` ring polled every 1.3 s through the run (its first two
columns, the stamp and the showing: shown more than 11.3 ms after the stamp is late, the frames the ring's
rows), and beside it timestats' per-layer block (§18.2, `post2acquire`) and the global `clientCompositionFrames`
and missed counts, before and after each run. A HEALTHY BUILD READS 1 TO 9 LATE OF ABOUT 981, MOSTLY 2 OR 3, AND NO
FRAME COMPOSED ON THE GPU. THE INJECTED PINCH: `adb shell uinput -` registers a virtual touchscreen (multi-touch
protocol B: `BTN_TOUCH`, `ABS_MT_SLOT`, `ABS_MT_TRACKING_ID`, `ABS_MT_POSITION_X` 0..1439 and `_Y` 0..2303 in the
panel's portrait raw coordinates, a landscape (x, y) being raw (1439 − y, x); `INPUT_PROP_DIRECT`), then BOTH
FINGERS DOWN IN ONE SYNC FRAME at landscape y 700, 40 steps of 12 ms from x 352 and 1952 to 1052 and 1252, a
250 ms rest, both tracking ids −1: about 4.5x a pinch, the playhead untouched. THE TRAPS: an `input tap` on the
waveform or the ruler moves his playhead (never nudge the canvas to wake it); `input text` sends key events, so
the window leaves touch mode (the canvas wore Android's default focus highlight until the app restarted, until
`CanvasView` turned that highlight off, 2026-12-09); a
long injected swipe from the top edge leaves the notification shade peeking; a wait loop on `pgrep -f` of the
driving script matches its own shell.

WHAT IS NOT KNOWN OR NOT MEASURED. THE GPU'S VERSION OF THE CORE'S SIDEWAYS GROW (the exact round dilation in
the shader): an estimate of 4 to 9 ms of GPU a frame from the same-script numbers of §18.4, never built nor
measured; at 19 of the beat's 22.2 ms it was not taken (`closed_questions.md`, Round 31). HIS PEN ON THE FINAL
BUILD (Magnify 03, the bars hidden): not counted; his own test, in his words: "The real test will be if I notice
the late frames at all, which I'm guessing I won't." WHAT MAKES THE WHOLE-PIECE VIEW DEAR: session 229's
read-only study of the lit frame's cost (every waveform pixel redoing its column's work down the canvas's rows,
twice in the fade band; lit, a slower road where the core's edge crosses; the cost following the height; a pan
at the whole piece perhaps a stretched frame at the wall) and its levers (a per-column pre-pass saving 9 to 13
ms with the same bytes) are INFERRED, NOT MEASURED; its measuring scratch is deferred by his word, and stays so
(his agreement, 2026-12-09: the review's finding 2 is its narrower form, a per-column pre-pass of the easy
vertical ranges, still inferred, with the margin now measured, THE FOUR GESTURES below; SESSION 243 RULED IT BUILT
NEXT SESSION ("1 yes but not this turn - next session"), and §18.7 is its measured ground: the blend arm's 10 to
12.7 ms against 3 to 5 for a uniform row). THE WALL'S COVERAGE CACHE
(the review's finding 1: the rungs' integer coverage counts cached at a parked wall, a 9 MiB target, a key of a
dozen parts) is RULED NOT BUILT (`closed_questions.md`, Session 242). 60 at a
canvas short enough for it has not been counted on a clean build. What put the hover runs of §18.5 a refresh
behind throughout was not measured.

THE TWO BEATS ON ONE SCRIPT, EACH LATE FRAME CLASSED (2026-12-08, session 231's close, at his question: "shouldn't
we run a test at 30fps, to see how many dropped?"; the build of Magnify 03, the count's script above, three runs
a beat in one sitting, the beat set in the device config and the app relaunched for each). A frame shown a
refresh after its stamp is counted AFTER A REST where it is the first or the second frame after a gap of more
than 60 ms in the stamps (the picture stood still: §18.3's first-frames trap, a stamp 4 to 5 ms after the
callback, no hitch) and MID-PAN otherwise. AT THREE (30 a second; about 657 moving frames a run): after a rest
4, 3 and 3; MID-PAN 1, 0 and 0; `post2acquire` mean 18.8 ms, no frame over 20 ms. AT TWO (45 a second; about
981 a run): after a rest 6, 5 and 4; MID-PAN 6, 1 and 0; `post2acquire` mean 19.0 ms with 5, 9 and 3 frames a
run at 22 to 26 ms. No frame composed on the GPU at either beat. THE READING: the late frames after a rest are
the count's own bookkeeping, alike at both beats (one or two a swipe); the mid-pan ones at two are the lit
frame's own GPU job running past the 22.2 ms beat now and then (it has about 3 ms to spare there and 14 ms at
three), 7 in about 2,945 frames (0.24 %), most of them in one burst of one run; at three, 1 in about 1,970. His
glass the same day, panning at both: "both seemed smooth. 30 obvsiouly is choppier"

THE FOUR GESTURES AND THE THREE CUTS (2026-12-09, session 242; the external review's round 1, the lit frame's GPU
job, on `9c3c3839`; `rounds_log.md`'s SESSION 242). THE REVIEW MADE PLAIN that the count's script above times a
parked camera under the walls' stretch and that a pan which moves the camera packs every frame (the owner comment
at the lit pack's cost); the working gestures had never been timed apart, so the four are timed apart. THE
INSTRUMENT, as a recipe (tmp/s242/measure.py over the harness of sessions 229 and 231): piece `550 - 1`, Magnify
lit, `frame_beat=2`, the app relaunched (his saved page, about 4 s across the canvas), Source then Warp tapped on
the top row; FOUR GESTURES, each its own timestats run (the canvas layer's `post2acquire`, §18.2) with the
`--latency` ring polled beside it: WORK, three slow pans of 7 s by `input swipe` at the saved page's zoom (the
camera moves); ZOOM OUT, four injected pinches out of 300 steps of 12 ms each (3.6 s a pinch) to the whole piece;
WALL, the count's script's three slow pans with the whole piece in view; ZOOM IN, four such pinches in. THE SAME
BUILD TIMED TWICE REPEATS TO 0.1 ms (GPU 02's build: 12.7, 13.8, 17.6, 13.1 and 12.7, 13.9, 17.6, 13.1). No frame
was composed on the GPU in any run. The late frames of every run were the first frames after a rest (the stamp's own
bookkeeping, §18.3) but for 1 to 4 a run.

| Build | Work | Zoom out | Wall | Zoom in |
|---|---|---|---|---|
| before, `9c3c3839`'s tree | 13.6 | 14.9 | 19.0 (12.7 % of frames at 20 ms or over, 0.4 % at 22 or over) | 14.2 |
| GPU 01, `756a9955` (the blend arm's main row scans NU bars) | 13.0 | 14.0 | 17.9 | 13.3 |
| GPU 02, `f5d161cb` (the CPU texture outside the clip alone) | 12.7 | 13.8 | 17.6 | 13.1 |
| GPU 03, `f21d6033` (the clear takes the ground) | 11.0 | 11.6 | 15.0 (0.1 % at 20 ms or over) | 11.1 |

`post2acquire` means, ms. GPU 04, `d218b276` (the slide pass's one shared seam, a correctness fix), was not timed:
the slide pass alone. THE LARGEST GAIN WAS THE ONE THE REVIEW RANKED SMALLEST: the ground as the clear, about 2 ms
on every gesture. THE PROOF OF THE PICTURE, each step: six captures (the saved page after Source, Warp, and the
zoom's far limit after five pinches out, each lit, dark and in Target view), the canvas (y 140 to 1264 px) byte for
byte the build before's; the same build captured twice differs only by single pixels in the two key rows (the
chrome's own Views), never on the canvas. The working gestures now stand at 11 ms of the 22.2 ms beat.

### 18.7 The profile, the GPU's clock and the pen (2026-12-09, session 243; `rounds_log.md`'s SESSION 243)

The tablet measured without a scratch build (the app is debuggable), on `e96e0df5`'s code, then on Tick 01's
(`7a2808cc`) and Lane 01's (`312d2a51`); piece `550 - 1`, 439 markers, Target view, Magnify lit unless said. The
external review's round 3 asked for it (its own per-function numbers are source-based estimates; these are the
sampled ones).

THE INSTRUMENTS, as recipes (scripts tmp/s243/: prof.py, tree.py, rep.sh, gpu.py, levels2.py, one.py, pen.py,
gest.py). A SAMPLED PROFILE: `adb shell simpleperf record --app com.warptempo.gui -e cpu-clock -f 2000 -g
--duration N -o /data/local/tmp/x.data`, pulled and reported on the host by the NDK's simpleperf (`report --symdir`
a folder holding the build's unstripped libwarptempo_gui.so; symbols are matched by build id, so each build's .so is
kept). Kernel time is not sampled (perf_harden): a syscall's time lands on its user stub. THE GPU'S CLOCK AND LOAD:
/sys/kernel/gpu/gpu_clock (kHz, 0 when powered down) and gpu_busy (%), readable by the shell; governor
`conservative`, a table of 102 to 1300 MHz; WORK = load x beat x clock / 1300, the ms of GPU a frame as if at the top
clock. AN INJECTED S PEN AT ITS OWN RATE: a uinput stylus, a sample every 2 ms, on a 6x finer grid than the screen
(whole px repeat and the kernel drops repeats); press and drag is a pan, BTN_STYLUS held is the barrel's zoom (a drag
to the LEFT zooms out, 400 px about one doubling). THE BUTTON MUST BE LET GO IN HOVER RANGE BEFORE THE TOOL LEAVES,
or the retained anchor's stem stays (`paint_strip_drag_anchor`'s rule). THE TRAP: four injected pinches in from the
whole piece overshoot the saved page to the zoom's near limit (0.125 s a 240 px), so a pan "at his zoom" measured
after pinches is not at his zoom: relaunch first.

THE GPU'S JOB BY ZOOM (`e96e0df5`, Target view, slow pans):

| View | clock, MHz | load, % | work, ms |
|---|---|---|---|
| the zoom's near limit (the ladder's floor, a uniform row) | 471 | 41 | 3.3 |
| Center's working zoom (a whole level, a uniform row), lit / dark | 686 / 527 | 43 / 47 | 5.0 / 4.2 |
| his saved page (in the fade band: two rungs), lit / dark | 1279 / 1005 | 51 / 49 | 11.1 / 8.3 |
| his saved page, Source view, lit | 1295 | 53 | 11.7 |
| 1.5x steps out from the saved page, lit (nine steps) | 1190 to 1295 | 46 to 58 | 10.2 to 12.7 |
| the whole piece, the drag at the walls | 1300 | 74 | 16.4 |

THE READING: THE FRAME'S GPU JOB IS SET BY THE ARM, NOT BY THE ZOOMING. A uniform row (a whole level, the floor)
costs 3 to 5 ms, the fade band's two-picture blend 10 to 12.7 ms, and the band is the whole doubling, so nearly
every zoom he rests or moves at is in it. The governor already runs the blend at the top clock. A CORRECTION to
§18.6: THE FOUR GESTURES timed "work" at the saved page in Source view, Warp, which is in the fade band, so its
11.0 ms was the blend's number, not a uniform row's.

HIS GESTURES BY THE INJECTED PEN (Tick 01's build; the canvas layer's `post2acquire`, one run each of three strokes):

| Gesture | frames | mean, ms (spread) | at 16 ms or over | GPU clock, load, work |
|---|---|---|---|---|
| pen pan at the saved page, 3 x 7 s | 952 | 11.2 (10 to 12) | 0 | 1290 MHz, 55 %, 12.1 ms |
| barrel zoom out, 3 x 3.6 s | 501 | 11.2 (9 to 13) | 0 | 1266, 53 %, 11.5 |
| barrel zoom in, 3 x 3.6 s | 497 | 11.1 (9 to 13) | 0 | 1271, 52 %, 11.4 |

THE READING: UNDER THE PEN THE LOOP THREAD'S FRAME IS ABOUT 5 ms (3.5 ms of CPU a painted frame, about 5 with its
ticks and input; the CPU is clocked up under the pen: `input swipe` measured 6.5 and 8.5 for the same work), so
THE GPU'S 11.2 ms IS THE BOUND AND THE CPU CUTS DO NOT DECIDE THE FRAME RATE. The Java main thread takes 36 % of the
app's CPU under the pen (the platform's input dispatch, 480 events a second).

THE LOOP THREAD, ms of CPU a second (Target view, `input swipe` pans):

| | `e96e0df5` rest | `e96e0df5` pan | Tick 01 rest | Tick 01 pan |
|---|---|---|---|---|
| whole | 196 | 336 | 101 | 306 |
| ui_snapshot_publish | 99.5 | 42.1 | 25.8 | 19.3 |
| the flag cache's check on the tick | 34.7 | 12.9 | 1.5 | |
| damage_trim_flags | 6.4 | 3.1 | 3.9 | |
| drain_looper (the timer) | 41.0 | 39.7 | 60.9 | 45.2 |
| paint_one_frame | | 221 | | 221 |

Source view at rest on `e96e0df5`: 108 (the publish 32.8, the timer 62). The audio thread idle: 71.6, of it the app's
callback 4.0 (the clip loop 2.6), which is round 3's finding 14 at 0.26 % of a core. A pan's painted frame on `e96e0df5`
(6.5 ms of loop CPU under `input swipe`): the swap 1.7, the GL submit 1.5 (the list's upload 0.75), the CPU lane 2.1
(the ruler 1.03, the flag layer's composite 0.81, the overwritten fill 0.14), the flags repainted at the camera step
1.06, the plate 0.14.

THE THREE STEPS (one Opus coder; each proven by six captures byte for byte on the canvas, tmp/s242/measure.py's
captures and cmp.py against GPU 04's). TICK 01, `7a2808cc`: the loop thread at rest 196 to 101 ms a second, three
slow pans 336 to 306; the first and last marker of the piece were not reached on the build, so a walk key greying at
the store's end was not seen driven. LANE 01, `312d2a51`: on_redraw 70.7 to 59.0 ms a second on the pan (the
composite 27.3 to 17.0, the fill 3.9 to 0), paint_one_frame 221 to 214. LANE 02, built, measured and not committed
(tmp/s243/lane02.patch): round_box 14.1 to 11.8 % of the loop thread on the pan but the memo's own bookkeeping 5.1 %
and paint_one_frame 214 to 215: no gain. Why round_box costs what it does (the coder's count): about 72 ruler dots a
frame, each 8 px, about 36 arc cells and 70 atan2 a dot; a flag about 340 atan2; every visible flag restamped once a
camera frame.

GPU 05, THE PER-COLUMN SUMMARY, BUILT, PROVEN, MEASURED AND DROPPED (his go the same session, "One. Agree.
Proceed."; the external review's round 1, finding 2; the patch at tmp/s243/gpu05.patch, never committed). THE
FORM: on the CPU beside the pack, for each plate record and screen column, the rows that are certainly empty
(outside the hull of a widened set of the support's bars, grown) and certainly solid (held by every bar the
pixel's own subcolumns could bracket), the lit program's band ranges beside, both rungs of a blend record taken
together, in one small integer texture the fragment reads first; every other fragment on the evaluator as it
stands. THE PROOF: the canvas byte for byte on twenty captures (tmp/s243/caps2.py's fourteen, which repeat run to
run: the saved page, the trim's End centered with the scrim, Center's whole level in both views, three barrel
zooms between levels, each lit and dark; and tmp/s242/measure.py's six). THE NUMBERS, the GPU's work on slow pans
before / after: the saved page lit 11.1 / 10.4 ms, dark 8.3 / 7.6; Center's whole level lit 5.0 / 5.1, dark
4.2 / 4.0; by the injected pen, `post2acquire` means, the pan 11.2 / 10.9, the barrel's zoom out 11.2 / 10.8 and
in 11.1 / 11.0. SIX TO EIGHT PERCENT IN THE FADE BAND, NOTHING ON A WHOLE LEVEL, for about 440 lines: dropped
under his word on small gains (`closed_questions.md`, Session 243). THE READING: THE PLAIN EMPTY AND PLAIN SOLID
PIXELS WERE NEVER THE COST. A uniform row's easy pixels went from five fetches to one and its frame did not
move, so the frame's GPU job is the waveform's EDGE pixels (each rung's walk and dilation; on this music the bars
near one column differ so much that the rows between their hull and their common part are most of the
waveform's height), and the blend draws those twice. No cut of the evaluator's road for the easy pixels can
bring the blend's 11 ms to a whole level's 5.

WHAT WAS NOT KNOWN WHEN THIS WAS WRITTEN (the frame rates at 60 and 90 are counted since, §18.8): the frame rates at 60 and 90 on the injected pen's gestures after the cuts (a 60 beat needs the
tablet's Motion smoothness at Standard, under Adaptive a touch lifts the panel to 90, `adopt_window`'s comment; a
90 beat needs `frame_beat` to admit 1 and the blend under about 9 ms); driver back-pressure holding the loop
without showing in its CPU (round 3's finding 13); the pan's second camera clamp at the pen's event rate (0.05 %
of the loop thread under `input swipe`).

### 18.8 The two frame rates counted on the pen (2026-12-09, session 244; `rounds_log.md`'s SESSION 244)

THE SCRATCH (not committed; tmp/s244/beat1_scratch.patch, the build tmp/s244/scratch_beat1.apk): ONE WORD, `frame_beat`
admits `1` (`kFrameBeatWords`, device_config.h; its shown name "90", settings_editor.h's `kSettingsValueNames`);
`kPanelRefreshHz`, the gate's tolerance and the stamp are untouched. ONE BUILD GIVES BOTH RATES: with a beat of 1 the
gate's due threshold is 11.11 - 4 = 7.11 ms, so every vsync callback is due, 90 a second on the pinned panel under
Motion smoothness Adaptive, and 60 a second where the system holds the panel at 60 (Motion smoothness Standard,
`settings put secure refresh_rate_mode 0`, put back to 1 after). The stamp's k is 1 either way (the coder's reading
of the gate, the stamp and the pump's tail; round 3's finding 12 is the same arithmetic).

THE INSTRUMENT: tmp/s244/rate.py over tmp/s243/pen.py (§18.7's injected pen): a pan of 3 x 7 s, the barrel's zoom out
and in 3 x 3.6 s each; the canvas layer's timestats (§18.2); a relaunch before each config; "late" is desired2present
at 12 ms or over. Piece `550 - 1`, Target view, Magnify lit.

| Config | Gesture | frames a second | steps (present2present) | post2acquire | late |
|---|---|---|---|---|---|
| beat 2 on the 90 Hz panel (the tablet's own; HEAD) | pan, saved page | 45.3 | 22 ms 97 % | 11.3 ms | 0 of 952 |
| | barrel out | 46.3 | 22 ms 95 % | 11.5 | 2 of 500 |
| | barrel in | 46.0 | 22 ms 96 % | 11.3 | 0 of 497 |
| beat 1, panel at 60 (Standard) | pan, saved page | 60.1, 60.0 (two runs) | 16 ms 99 % | 11.1 | 3 of 1263, 3 of 1261 |
| | barrel out | 60.7 | 16 ms 97 % | 10.9 | 2 of 656 |
| | barrel in | 60.6 | 16 ms 97 % | 10.9 | 1 of 655 |
| | pan, Center's working zoom | 60.1 | 16 ms 99 % | 9.3 | 6 of 1262 |
| beat 1, panel at 90 (Adaptive) | pan, saved page | 82.8, 82.9 (two runs) | 11 ms 86 %, 85 %; 10 ms 5 %, 6 %; 22 ms 8 %, 8 % | 14.8, 14.9 | 329 of 1738, 325 of 1740 |
| | barrel out | 85.1 | 11 ms 87 %, 10 ms 5 %, 22 ms 6 % | 12.8 | 131 of 919 |
| | barrel in | 83.9 | 11 ms 85 %, 10 ms 7 %, 22 ms 7 % | 13.4 | 148 of 906 |
| | pan, Center's working zoom (a whole level) | 89.7 | 11 ms 94 %, 10 ms 5 % | 8.0 | 5 of 1884 |
| | barrel out from the working zoom | 86.0 | 11 ms 87 %, 10 ms 6 %, 22 ms 5 % | 12.8 | 106 of 929 |

THE READING. 60 HOLDS ON EVERY GESTURE COUNTED: every step one refresh of the 60 Hz panel, the GPU's job (11 ms)
inside the 16.7 ms beat with 5 ms to spare, as predicted. 90 HOLDS ON A WHOLE LEVEL ALONE (89.7 a second at Center's
working zoom, the frame's GPU job 5 ms there, §18.7) AND IN THE FADE BAND RUNS AT 83 TO 85 with 6 to 8 % of its steps
doubled (about seven steps of 22 ms a second) and 14 to 19 % of its frames shown one refresh after their stamp: the
blend's 11 ms job does not fit the 11.1 ms beat, as said before the build (§18.7's reading: no cut of the evaluator's road
brings the blend's 11 ms to a whole level's 5). The planner's earlier "about half of its frames would run past it" was too
pessimistic: the GPU's job overlaps the next frame's CPU, so a frame queued late is mostly shown one refresh late,
not dropped. THE SPREAD: the pan repeated to 0.1 frame a second and 4 late frames of 1740 at 90, to 0.1 and 0 at 60.
The compositor's missed-frame counter rose 8 to 13 a run at beat 2 and at 60, 60 to 157 a run at 90 in the fade band,
11 at 90 on a whole level.

WHAT 60 COSTS: the tablet's Motion smoothness at Standard, system-wide (under Adaptive a touch lifts the panel to 90
whatever the window votes, the 90 Hz pin paragraph above), so every other app and the system's own pages run at 60
too; INSTALL.md's "A new tablet" step 7 says Adaptive today.

THE WALL, COUNTED AT HIS ASK AFTER HIS GLASS (2026-12-10; tmp/s244/wall.sh: the whole piece in view, five pinches out
from a relaunch, the pen's pan against the walls, 3 x 7 s, two runs each):

| Config | frames a second | steps (present2present) | post2acquire | late |
|---|---|---|---|---|
| beat 2 on the 90 Hz panel (45) | 47.2, 47.2 | 22 ms 98 %, 97 % | 15.9, 15.8 ms | 1 of 992, 1 of 992 |
| beat 1, panel at 60 (Standard) | 61.8, 61.9 | 16 ms 98 %, 98 %; 33 ms 1 % (17 and 19 steps) | 22.4, 22.4 | 49 of 1298, 68 of 1299 |

At 60 the wall holds its cadence (a doubled step a little under once a second) but its GPU job (15 to 16 ms) fills
the 16.7 ms beat, so the queue stands one buffer deep: post2acquire 22.4 ms against 11 on the working gestures,
the picture about one refresh further behind the pen at the wall. HIS GLASS (2026-12-10): 90 "too stuttery", 60
"looks smooth", the wall's lag accepted; THAT NIGHT'S "60 IS TAKEN" WAS OVERTAKEN THE NEXT NIGHT: his own hand
captured, 60 closed and 45 stands (§18.9; `closed_questions.md`, Session 245).

### 18.9 The frame rate settled: 60 attacked, his own hand captured, 45 stands (2026-12-10, session 245; `rounds_log.md`'s SESSION 245)

THE QUESTION. §18.8 left 60 taken on his glass of the scratch. Hours later he said "60 felt a little hitchy" and "45
feels like it's running very smoothly", asked for 60 to be attacked "as aggressively as you can", at his own use cases
(the working zoom and 2x to 4x of it, pans left and right, zooms in and out), and then for the capture of his own hand.
Nothing was built and nothing installed: the tablet ran the session 244 scratch build (HEAD's code plus `frame_beat`
admitting `1`), its config put to `frame_beat=1` with Motion smoothness Standard for the 60 runs and put back to his
own (`frame_beat=2`, Adaptive, compared against the backup) after.

THE PANEL, read 2026-12-10 (`dumpsys display`, `dumpsys SurfaceFlinger`): three display modes, 90, 60 and 30 Hz.
Motion smoothness ADAPTIVE gives the range 30 to 90, STANDARD 30 to 60. THE PANEL IDLES AT 30 Hz AT REST UNDER STANDARD
TOO (the active mode 30 Hz three seconds after the setting, nothing presenting), as under Adaptive.

THE SYSTEM'S LEAD (the vsync callback's frame time to the preferred timeline's expected present; SurfaceFlinger's "app
duration" plus "SF duration", read while frames ran): ON THE PANEL AT 90, 11.1 + 11.1 = 22.2 ms; ON THE PANEL AT 60,
16.7 + 16.7 = 33.3 ms. SO A FRAME'S OWN START TO ITS SHOWING IS 33.3 ms AT BOTH RATES: at 45 (two refreshes of the 90 Hz
panel) the stamp shows it one refresh after the preferred timeline, 22.2 + 11.1; at 60, 33.3 + 0. 60 IS NO CLOSER TO THE
PEN THAN 45. (While a frame stands, its age grows by half a beat on average: 8.3 ms at 60, 11.1 at 45. A frame shown one
refresh late adds 16.7 ms at 60 and 11.1 ms at 45.)

THE ATTACK BY THE INJECTED PEN (tmp/s245/attack.py; results tmp/s245/set_r45.log, set_r60.log, results.txt). The
instruments, per run: the canvas layer's `--latency` ring polled every 0.9 s (each frame's desired stamp, actual present,
ready), timestats (§18.2), the GPU's clock. The gestures, each from a relaunch, Center (the working zoom, 0.25 s a
240 px) and a pinch out by exactly 1x, 2x or 4x (seen on the ruler): TOSS, one contact, the picture thrown left and right
1.5 turns a second, 4700 px/s at the peak, 8 s; PUMP, the barrel held, the zoom driven out 2x and back 1.25 times a
second, 8 s (440 px of barrel drag = 2x, calibrated); MIX, thirty quick strokes of 230 to 300 ms lifted in motion, pans
and barrel zooms alternating, each a fling the next contact catches. Two runs of each at each zoom, 18 runs a config.
Pooled over the three zooms and both runs:

| Gesture | Rate | moving frames | even steps | a refresh late | stretches of 8+ late frames | post2acquire at 13 ms or over | its max |
|---|---|---|---|---|---|---|---|
| toss | 45 | 2387 | 98.9 % | 1.7 % | 16, 16 | 0.5 % | 13 ms |
| toss | 60 | 3157 | 99.2 % | 0.2 % | none | 0.0 % | 12 |
| pump | 45 | 2391 | 99.2 % | 0.2 % | none | 0.6 % | 13 |
| pump | 60 | 3146 | 99.6 % | 1.1 % | 16, 18 | 0.0 % | 12 |
| mix | 45 | 4495 | 94.3 % | 3.5 % | 16, 16 | 3.5 % | 16 |
| mix | 60 | 5935 | 98.6 % | 0.6 % | 14, 17 | 1.8 % | 15 |

THE SPREAD: the two runs of each cell agreed to a few tenths of a percent on the even steps and to 0.1 ms on
post2acquire's mean; the late stretches are what moved between runs (three of six cells had them, two each). Frames a
second 44.6 to 45.1 and 58.9 to 60.0. Start to glass p50 33.3 ms in every run at both rates. The mix's uneven steps are
one long step at each new contact (33 or 44 ms at 45; 33 or 50 ms at 60): the catch, THE STROKE'S START below. THE
READING: UNDER THE INJECTED PEN 60 HELD ITS CADENCE AS WELL AS 45 OR BETTER, and the planner's inference (the job
crossing the 16.7 ms beat at 2x to 4x of the working zoom) was wrong for these strokes: the job never passed 15 ms.

HIS OWN HAND (tmp/s245/hand.py, join.py, start.py; lat_hand_h60.txt, lat_hand_h45.txt, ev_hand_*.txt, ts_hand_*.txt).
The same instruments plus `getevent -lt` of every input device (the pen's samples on the frames' own clock), armed by
the planner, START and STOP posted to him; he moved "as i would during usage only", on `550 - 1` from his saved page,
Magnify lit, Target view, a minute at 60 and a minute at 45. No finger or palm event in either minute: the pen alone.

| | 60 (beat 1, Standard) | 45 (beat 2, Adaptive) |
|---|---|---|
| pen contacts | 103 in 57 s (17 with the barrel) | 83 in 46 s (15 with the barrel) |
| a contact's length | p10 54, p50 131, p90 386 ms | p10 54, p50 127, p90 330 ms |
| strokes landing on a picture still moving (a fling in flight) | 86 of 88 | 69 of 71 |
| moving frames | 2952 in 50.7 s, 58.2 a second | 1873 in 42.4 s, 44.1 a second |
| even steps | 97.9 % | 97.7 % |
| long steps | 33 ms x 32, 50 x 20, 66 x 9 | 33 x 20, 44 x 8, 55 x 8, 66 x 4, 78, 89 |
| a frame's own start to the GPU's fence, pen down in a pan | p50 14.8, p90 16.3, p99 17.2 ms | p50 15.4, p90 18.3, p99 21.0 |
| the same, a pan's fling | p50 14.8, p90 16.4, p99 17.2 | p50 15.4, p90 18.8, p99 20.8 |
| the same, the barrel's zoom, pen down | p50 14.5, p90 16.0 | p50 17.6, p90 21.0 |
| the same, a zoom's fling | p50 14.4, p90 16.6 | p50 16.3, p90 20.0 |
| frames whose work ran past the beat | 5.6 % in pans, 2.1 % in a zoom under the pen, 9.0 % in a zoom's fling | 0.0 to 0.2 % in pans, 2.1 % and 0.8 % in zooms |
| post2acquire (timestats) | mean 11.8; 14 ms or over 14.7 %; 16 ms or over 7.6 %; max 28 | mean 11.7; 14 ms or over 15.5 %; 17 or over 0.3 %; max 26 |
| frames shown a refresh late | 83 (2.8 %) | 21 (1.1 %) |
| stretches of late frames | 82 frames (1.4 s, the picture 16.7 ms further behind the pen), and 1 | 17 frames (0.4 s, 11.1 ms further), and 4 |
| start to glass | p50 33.3, p95 33.4, max 50.3 ms | p50 33.3, p95 33.4, max 55.5 |
| GPU clock, load | 1282 MHz, 66 % | 1255 MHz, 54 % |
| compositor's missed frames | +6 | +12 |

DEFINITION: "a frame's own start to the GPU's fence" is the ring's ready time less the frame's vsync time, the vsync time
reckoned from the desired stamp: stamp + half a refresh - (the beat's refreshes - 1) - the system's lead. It holds the
callback's wait, the CPU's pass, the upload and the GPU's job. ONE MINUTE EACH, ONE RUN: no spread was taken, and the two
minutes are not the same strokes.

THE READING, THE REASON 60 IS CLOSED: IN HIS USE A TYPICAL FRAME'S WORK IS ABOUT 15 ms. AT 60 THE BEAT IS 16.7 ms: 2 ms TO
SPARE AT THE MEDIAN, NONE AT THE SLOWEST TENTH, ABOUT ONE FRAME IN EIGHTEEN PAST IT. AT 45 THE BEAT IS 22.2 ms: 7 ms TO
SPARE AT THE MEDIAN, 3.5 AT THE SLOWEST TENTH. When a frame at 60 lands a refresh late, every frame behind it is late too
until the motion pauses (a frame a refresh, no slot to catch up in): once in his minute, for 1.4 s. That is his "a hitch
or a latency sometimes".

WHY THE INJECTED PEN MISSED IT: its strokes were 230 to 300 ms and its frames' post2acquire 10 to 11 ms with under 2 % at
13 ms or over; his strokes are 130 ms flicks, 1.8 a second, nearly every one a catch of the fling before, 70 % of his
frames drawn with the pen off the glass (a fling running), and 15 % of his frames carry a post2acquire of 14 ms or more.
WHICH OF HIS MOVES MAKE THE HEAVIER FRAMES IS NOT KNOWN: the zoom he stood at was not recorded, and a rough track by the
barrel's travel was too coarse to use.

THE STROKE'S START (tmp/s245/start.py), NOT A FAULT OF EITHER RATE: 48 of the 61 long steps at 60 and 38 of 42 at 45 lie
inside a contact, 44 and 30 of them beginning within 25 ms of the pen's landing; about half of all strokes have one (45 of
89 at 60, 32 of 77 at 45). Each was joined to the pen's own samples: THE LANDING STOPS THE FLING (canvas_scroll.h's WHAT
ENDS A FLING: the camera never moves under a contact), HIS PEN TAKES ABOUT 30 ms TO TRAVEL THE TOUCH SLOP (16 px; pen
lands to slop passed p50 33 ms at 60, 29 at 45; the pen then moving at p50 1600 to 1700 px/s, p90 2600 to 3000), AND THE
FIRST FRAME BEGUN AFTER THE SLOP IS ON THE GLASS AT THE FLOOR: p50 43 ms, p90 48 to 49, max 50 at 60 and 55 at 45, against
a floor of the lead's 33.3 ms plus the wait for a beat. No stroke waited longer. THE STANDSTILL IS THE SAME IN
MILLISECONDS AT BOTH RATES AND IS THE RULE'S (the catch and Android's slop); it is three or four refreshes at 60 and one
and a half to two and a half beats at 45, so it shows more against 60's smoothness. Nothing is proposed.

WHAT WOULD REOPEN 60: a typical frame's work in his use WELL UNDER THE 15 ms MEASURED HERE (the number to beat). No cut
the planner knows of brings it: GPU 05 proved the edge pixels are the job (`rounds_log.md`'s SESSION 243), and a change of
the picture is a closed question. 90 stays closed (§18.8, `closed_questions.md`, Session 244).

45 AS IT STANDS: `frame_beat=2`, Motion smoothness Adaptive, the panel at 90 by the vote; every frame is two refreshes
(22.2 ms), and the stamp shows it one refresh after the preferred timeline (22.2 + 11.1, the lead above). The owner is
`g_frame_beat`'s block (platform_android.cpp); the steady strokes' counts at 45 are §18.8's first table and the wall's.
His word: "45 feels like it's running very smoothly." The tablet ran the scratch build at the session's end (it admits
`1`; HEAD's build goes back on at his word).

### 18.10 The beat counted in the working panel's refreshes (2026-12-10, session 246; `rounds_log.md`'s SESSION 246)

WHAT THE BUILD CHANGED (Beat 01, `c57ebfc0`; the rule at `g_frame_beat`'s block, platform_android.cpp): the gate
(`AndroidCallbacks::vsync_arrived`), the presentation stamp and the two askers off the gate (`frame_beat_ns`,
`panel_period_ns`) count the beat in one unit, `beat_unit_ns()`, THE WORKING PANEL'S PERIOD (`g_working_panel_period_ns`:
the first period a vsync callback carried, replaced only by one shorter by more than a sixteenth,
`kWorkingPeriodBandDivisor`, or at a relearn; the vote's 11.11 ms from the launch until one is carried). The key admits
`1`. The window's vote is untouched (90, FIXED_SOURCE). BEAT 02 (the same session, on Sol's Round 41) CHANGED THE RETURN:
the activity's resume no longer forgets the period but leaves it standing and raises a flag (`g_working_panel_relearn`);
the next callback that carries a period has it taken whatever it is, so a period is taken in three cases (none known, the
relearn standing, shorter past the band) and the unit changes only inside a callback, before that callback's own compare:
one frame's gate and stamp read one unit (Beat 01's resume could change the beat between admitting a frame and stamping it),
and until the relearn the unit, the chrome's throttle and the Settings row keep the panel last learned. THE HELD EDGE (Sol's Round 42, finding 1, 2026-12-10; a source reading, not seen on the tablet, held and not built): a return after Motion smoothness was lowered whose first carrying callback still carries the faster panel's period spends the relearn on it and keeps the faster unit until the next return (a standing Settings page would keep "2 (45 FPS)"; at `3` the gate would take every second 60 Hz vsync, 30 a second for 20); every return driven read the new mode's period on its first carrying callback, and it needs a system setting changed while the app is away.

THE INSTRUMENT: tmp/s244/rate.py (§18.8's: 21 s of the injected pen's pan, the canvas layer's timestats, the
present2present steps), the app relaunched for each config, a config's word and the system's Motion smoothness set
between runs (`settings put secure refresh_rate_mode 0` for Standard, 1 for Adaptive); the baseline for his 45,
tmp/s245/attack.py `set` (§18.9) against tmp/s245/set_r45.log. THE TRACE LINE: `warptempo_gui: working panel period <ns> ns`,
one stderr line for each value the working period takes, read under `adb logcat -s warptempo:I`.

THE WORDS ON BOTH PANELS, the injected pen's pan:

| Motion smoothness | word | frames a second | steps at the beat | late frames |
|---|---|---|---|---|
| Adaptive (panel 90) | 1 | 82.8 | 86 % at 11 ms, 8 % at 22 | 356 of 1739 |
| Adaptive | 2 (his) | 45.3 | 98 % at 22 ms | 1 of 951 (first build), 0 of 952 (final) |
| Adaptive | 3 | 30.4 | 97 % at 33 ms | 3 of 639 |
| Standard (panel 60) | 1 | 60.0 | 99 % at 16 ms | 2 of 1259 |
| Standard | 2 | 30.4 | 97 % at 33 ms | 3 of 639 |
| Standard | 3 | 20.5 | 98 % at 50 ms | 1 of 431 |

Before Beat 01 the word 3 under Standard gave 30, the same as 2 (the gate counted the 90 Hz period whatever the panel ran
at): the defect the build removes. The word 1 under Adaptive is the 90 he closed on 2026-12-09, its doubled steps as §18.8
counted them; the word 1 under Standard is the 60 he closed on 2026-12-10 (§18.9). Both stay closed as his choices on this
tablet; the table shows the gate counting true.

THE ROW, captured on the tablet: under Adaptive "3 (30 a second)", its list "3 (30 a second)", "2 (45 a second)",
"1 (90 a second)"; under Standard "3 (20 a second)", its list 20, 30 and 60. Motion smoothness changed with the app away
(HOME, the setting, back to the app): the trace reads the new panel at the return (11111111 ns, then 16666667, then
11111111) and the row follows (30, 20, 30 at the word 3).

A FINDING: THE PERIOD A VSYNC CALLBACK CARRIES IS THE SYSTEM'S RUNNING ESTIMATE, NOT A CONSTANT (the frame timeline's
spacing). At 90 Hz it read 11.067 to 11.074 ms after a launch (so the panel's real rate is about 90.3 Hz), at 60 Hz 16.58 to
16.61, and exactly the mode's ideal period (11111111 ns, 16666667 ns) right after a return to the front. The first build
took every shorter estimate as the working period and its trace printed seven or eight lines in half a minute; the band of a
sixteenth keeps one number a mode (one line a launch: 11074286 ns), while two modes of a panel stand a quarter or more apart.
What the band costs the gate: the margins of the tolerance's proof (`g_frame_beat`'s block, THE TOLERANCE) rest on the kept
estimate standing within the estimator's own error of the real period (measured: 0.33 % at 90 Hz, 11.111 kept against 11.074;
0.4 % at 60, 16.667 against 16.60), costing at most 0.2 ms of the 4 (60 Hz, `3`); the band's edge, a fifteenth over, is a
bound and not a state the tablet has shown (it would leave 0.67 ms at 60 Hz, `3`). THE UNIT IS THE SHORTEST AND NOT THE NEWEST because the panel idles at 30 Hz at rest
under both settings (§18.9): a unit that followed the idle period would hold the first frames after every rest to N idle
periods (66.7 ms at `2`).

HIS 45 AGAINST SESSION 245'S BASELINE (tmp/s245/attack.py `set`: toss, pump and mix at Center's zoom, 2x and 4x out, twice
each, 18 runs; the final build, the same day, tmp/s246/set_g45.log): 44.5 to 45.2 frames a second in every run (baseline
44.6 to 45.1); steps one beat 93.0 to 99.7 % (baseline 93.8 to 99.5); frames one refresh late, pooled over the eighteen
runs, 134 of about 9,270 (1.4 %) against the baseline's 198 of about 9,270 (2.1 %), inside the baseline's own spread on
identical code (its two repeats of one gesture differ by as much: 20 against 40 late in the mix at Center's zoom); two or
more refreshes late 5 against 6; start to glass p50 33.3 ms in both; post2acquire 8.5 to 11.3 ms (baseline 9.1 to 11.2); the
trace printed one period a launch. READ AS: HIS 45 IS UNCHANGED.

A STANDING SETTINGS PAGE (Sol's Round 41, finding 1; Beat 02's build): with word `2` and the Settings page left open, the app
left, Motion smoothness changed to Standard in Android's settings and the app returned, Beat 01's page kept "2 (45 a second)"
after native had learned 60 Hz (the native model changed, the page rebound only on a new listing; the value list opened after
the relearn showed the new rate, and a Cancel rebuilt the page and corrected it). Beat 02 rebinds each changed row in place
(`PickerSettingsSurface.showPage`, `PageAdapter.refresh`). Verified by the planner on the tablet: the page left open read 45,
then 30 after Standard, then 45 after Adaptive, untouched. The value list's dialog keeps the rates as known at its open.

BEAT 02'S NUMBERS (the same instruments): at the launch one trace line (11072668 ns); each return prints the relearned period
(16666667 under Standard, 11111111 under Adaptive), a relearn that finds the same panel included; his config's pan (word `2`,
Adaptive) 45.3 frames a second, 97 % of steps 22 ms, 0 late of 952; the row's list still opens after a refresh.

WHAT IS NOT MEASURED: a panel other than the tablet's two (a 120 Hz panel's cases are arithmetic, in the tolerance's proof,
not counts), and his own hand on the Beat 01 or Beat 02 build (the counts above are the injected pen's).

WHAT STANDS NOW, AFTER SESSION 247 (§18.11): the window's vote is no longer the constant 90 this section's build left it,
and the row reads "Refreshes per Frame" and "2 (45 FPS)", not the words captured above; the vote takes the panel's top rate
from the platform, re-read at every return to the front. The record above stays as it was measured.

### 18.11 The system's bars counted again: the status bar is the GPU's, the bottom bar is free (2026-12-10, session 247; `rounds_log.md`'s SESSION 247)

WHY IT WAS COUNTED. HIS IDEA (session 246's end, a question and no go): switch the taskbar proper off and show the system's
bars again on our pages, our status row and the blank band gone, if 45 can afford it (`ruled_not_built.md`, section 3).
§18.6's count of session 229 had shown the bars at 36, 28 and 41 late with the task handle on and 4 with its setting off, on
a frame whose GPU job was 19 ms of the 22.2; the job is 11 to 15 ms now, and the question was which bar costs what. THE
SCRATCHES, never committed (tmp/s247/scratch_bars_shown.patch, tmp/s247/scratch2_method.txt): the main window's bars request
changed, nothing else (the decor still fits no system window, the canvas at its exact size, our status row and blank band
still drawn under the system's bars: the picture is not judged here, the frames are counted). The first scratch showed both
bars; the second chose the state at the launch by an intent extra: both hidden (HEAD, the base), both shown, the status bar
alone, the bottom bar alone.

THE COUNT, §18.6's recipe (tmp/s231/count.py through tmp/s247/state.py: Magnify lit, Source + Warp, the whole piece, three slow
7 s pans a run, 45 frames a second; "late" a frame shown more than 11.3 ms after its stamp by the canvas layer's `--latency`
ring, about 1,110 frames a run in the ring; `post2acquire` 15.0 ms in every state; the first frame after each rest counts
late, about three of each run's count):

| State | Late, a run | Frames composed on the GPU, a run |
|---|---|---|
| Both hidden, HEAD's build (the base) | 5, 5, 3 | 0, 0, 0; nothing cached either |
| Both shown, task handle's setting off, taskbar on | 5, 16, 3 then 3, 15, 3, 3 | 0, 33, 0 then 0, 30, 3, 0; the status bar a CACHED GPU layer every frame (`clientCompositionReusedFrames` = every frame) |
| Both shown, handle off, taskbar proper off (the three buttons) | 5, 3, 4 | 0, 3, 0; cached as above |
| The status bar alone shown, handle off | 6, 4, 3, 3 | 0, 0, 3, 0; cached as above |
| The bottom bar alone shown (status bar hidden, our row kept), handle off / handle ON / handle on and taskbar proper off | 4, 4, 3 / 6, 3 / 4, 3 | 0 in all seven, nothing cached |
| Both shown, task handle's setting ON (the known bad reference) | 55 (seven bursts of 5 to 9) | 125 |

WHAT THE COMPOSITOR'S TABLE SAYS (`dumpsys SurfaceFlinger` 0.9 s into a pan, tmp/s247/sf_*.txt, §18.6's road): with the
status bar shown its layer, `StatusBar`, is composition type CLIENT (the GPU) in every state, four layers or three; the
taskbar's layer (`TaskbarWindow`), the three buttons' (`NavigationBar0`), the app's window and the canvas's SurfaceView are
DEVICE. IT IS NOT THE LAYER COUNT (the planner's first reading, refuted by the status-bar-alone state): this compositor keeps
the status bar as a cached GPU composition while it stands still and composes it afresh on the GPU when it changes, and the
frames composed afresh are the ones the app's job waits behind (§18.6, THE CAUSE). THE BOTTOM BAR COSTS NOTHING, taskbar or
three buttons, the task handle's setting on or off (under the transient behavior with the status bar hidden no handle
shows).

WHAT ONE STATUS-BAR CHANGE COSTS INSIDE A MOTION (forced, both bars shown, handle off; tmp/s247/tick.py, wz.py):
- THE CLOCK'S MINUTE (a pan timed across hh:mm:00, three times): 3 frames composed on the GPU, late 3, 2, 3: as the base.
  FREE.
- THE BATTERY'S NUMBER (changed 3 s into each pan by `dumpsys battery set level`, reset after): about 4 composed frames a
  change, 0 to 2 late frames each.
- THE 30-FRAME EVENT IS THE SYSTEM'S LOCATION PRIVACY INDICATOR: each of the three bursts of the count (04:15:04, 04:22:35,
  04:32:35: 12, 13 and 9 late frames, 30 to 42 frames composed) sits on a change of the status bar's privacy indicator in the
  system's log (`AppOpsPrivacyItemMonitor`, `PrivacyInfo`, `SamsungChipsController`: the tablet's own location services, Find
  My Device among them, taking a fix); the indicator animates in and, 5 s later, out. Its times that hour: 04:02:32,
  04:12:34, 04:15:04, 04:22:35, 04:28:04, 04:32:35, 04:40:44, 04:52:35 (every ten minutes at :x2:35, others between: about
  every five minutes). At rest for 200 s the status bar redrew only at each minute, one frame (tmp/s247/sbwatch.py).
- AT HIS WORKING ZOOM (Center's zoom, the injected pen of tmp/s243/pen.py, `post2acquire` 9.8 ms): the indicator's arrival at
  04:52:35 cost a burst of 6 late frames, its leaving at 04:52:40 2.

HIS OWN HAND, CAPTURED AT HIS WORD THE SAME SESSION ("Okay, tell me when to go and what to do."; 05:27 to 05:33, 70 s a
state on scratch 2, his usual work with the pen at 45, tmp/s245/hand.py; the tablet's files tmp/s245/*hand_s247_m3, _m1,
_m2, _m0): THE BOTTOM BAR ALONE 2,312 frames, 96.7 % of steps one beat, 5 late, none composed on the GPU, `post2acquire`
11.1 ms; BOTH SHOWN, the handle's setting off, 2,577, 96.1 %, 2 late, 3 composed (the clock's minute; no indicator's event
fell in the minute, one having ended four seconds before it), 11.2 ms; THE STATUS BAR ALONE 2,386, 97.9 %, 22 LATE, 17 OF
THEM ONE STRETCH, 36 composed, 12.6 ms: the location indicator came in at 05:30:40 and again by 05:30:52, inside the minute;
BOTH HIDDEN 2,658, 98.3 %, 2 late, none composed, 12.3 ms. HIS NOTE: "I only did wall stretches on the last two, so number 3
and number 4. But I don't believe they would have made that much of a difference. As you see from number 4." HIS GLASS: "I
didn't see a big difference, but I wasn't looking super closely ... I trust the numbers. They sound reasonable." So his hand
agrees with the injected counts: the bottom bar alone reads as the bars hidden, and the status bar's hitch is the
indicator's.

NOT MEASURED: a notification's icon arriving (expected like the indicator, an animation of the status bar; not forced).

THE ROADS, in tmp/s247/ (not committed): state.py (the launch in a chosen bars state, the count of §18.6 through it), tick.py
(a forced battery or minute change inside a pan), wz.py (the indicator's event at the working zoom, by the clock), sbwatch.py
(the status bar layer's own `--latency` ring at rest, its clusters), catch.py (the wall view's pans with the status bar's ring
polled and the screen captured every 1.2 s, to catch an event on the screen). THE INSTRUMENT'S NEW TRAP: A BURST WITH ABOUT
30 FRAMES COMPOSED ON THE GPU IS A STATUS-BAR ANIMATION, not the app's: look for it in `logcat -d -v time | grep
PrivacyInfo` before reading a count with the status bar shown as the app's.

THE PLANNER'S READING (put to him, his ruling then owed, RULED THE SAME SESSION AND BUILT IN SESSION 248, THE BUILT STATE below): THE BOTTOM BAR CAN SHOW FOR FREE; THE
STATUS BAR CANNOT: shown, it costs a hitch of 6 (his zoom) to 13 (the whole piece) late frames whenever it animates inside a
motion (the location indicator about every five minutes, in and out; any notification's icon), and it needs his task
handle's setting off for good (on: a hitch at every touch, 55 late of 1,076).

BEAT 03'S MEASURED NUMBERS (the same session; the build is the row's words, the vote the panel's top rate and the launcher's
note at 44 dp, `rounds_log.md`). A FINDING, LEVEL 4, THIS TABLET'S BUILD, SEEN, NOT A DOCUMENTED PLATFORM RULE: THE MODE LIST
AN APP SEES FOLLOWS THE SYSTEM'S MOTION SMOOTHNESS: the top rate of the display's modes at the current resolution is 90 under
Adaptive and 60 under Standard. The first build read it once, at onCreate, and voted 60 for the whole session when launched
under Standard; a switch to Adaptive while the app ran would have left the vote at 60 (two rates, 60 at rest, 90 under a
touch), so the build re-reads it at every onResume, sent before that resume's `nativeActivityResumed`, and the loop's resume
arm re-votes where the rate changed. THE LAUNCH LOG: `ANativeWindow_setFrameRate(90, FIXED_SOURCE) -> 0` under Adaptive and
`(60, ...) -> 0` under Standard. THE SIX CONFIGS counted by the injected pen's pan (tmp/s246/cfg.sh with tmp/s244/rate.py,
§18.10's instrument), frames a second:

| Motion smoothness | word 1 | word 2 | word 3 |
|---|---|---|---|
| Adaptive | 83.0 | 45.3 | 30.4 |
| Standard | 60.0 | 30.3 | 20.5 |

(§18.10's table of session 246: 82.8, 45.3, 30.4 and 60.0, 30.4, 20.5.) A RETURN under Standard after a launch under Adaptive
logged the vote re-made at 60 and the working panel period 16666667 ns, the return under Adaptive again 90 and 11111111 ns.
HIS 45, ONE PAN: 45.3 frames a second, 97 % of steps 22 ms, 5 late of 951. The update tick's 5 ms is unchanged. THE ROW SEEN
on the tablet: "Refreshes per Frame", "2 (45 FPS)", "Takes effect at the next start"; its list "3 (30 FPS)", "2 (45 FPS)", "1 (90 FPS)".

THE BUILT STATE (Bars 01, `140df6c8`, session 248, 2026-12-10; `rounds_log.md`'s SESSION 248): THE STATUS BAR STAYS HIDDEN AND THE BOTTOM
BAR SHOWS, the recommendation above as he ruled it ("Yes, the reasoning for removing the status bar. Makes sense, and I agree with it."; the
taskbar kept on, his own system setting), the scratch's mode 3 made the product: three calls in `MainActivity.seatSystemBars` (the transient
behavior, hide `statusBars()`, show `navigationBars()`), nothing of the layout moved, the blank band the bottom bar's ground. DRIVEN with his own
system settings (taskbar on, the task handle's setting on, Motion smoothness Adaptive; his config untouched, cmp'd): the main page, Settings,
the value list over Settings, Projects and the render player pixel for pixel as the scratch below the status row. THE COUNT, §18.6's wall view
through tmp/s247/state.py (Magnify lit, Source and Warp, the whole piece, three slow pans a run, 45 frames a second): late 4, 3 and 3 of 1,109,
1,111 and 1,112 frames; `gpu frames +0`, clientCompositionFrames 0 and clientCompositionReusedFrames 0 in all three; `post2acquire` mean
15.0 ms (the scratch's row above, the bottom bar alone, read 4, 4, 3). THE COMPOSITOR'S TABLE 0.9 s into a pan: three layers, all the display's
own planes (Comp Type DEVICE): the taskbar's window, the activity's window and the canvas's SurfaceView; no layer on the GPU. A page's slide in and
out (Projects), recorded, 107 frames: the taskbar's icons stand still on every frame while the foot row and the band's ground travel and fade with
the page. A swipe from the top edge, on the bare main page and under the Settings page, brought the transient status bar over our row (its Wi-Fi
glyph and task handle beside our clock and battery), gone by itself within six seconds, the bottom bar standing throughout; under a floating dialog
not seen (an injected swipe's lift lands outside the editor's dialog and cancels it). An editor under the system's keyboard: the status bar hidden,
the system's own navigation row standing under the keyboard. NOT DRIVEN: the blank page (the same window and the same three calls).

### 18.12 The taskbar's drift at a density change, and its cure (2026-12-10, session 251; `rounds_log.md`'s SESSION 251)

WHAT HE SAW, sessions before: the taskbar's icons standing off their place by some dp, cured only by a reboot, the cause not known. WHAT WAS
MEASURED (screencaps at 2304 x 1440, the band y 1350 to 1440, two captures cross-correlated; a rigid move reads as a shift with error 0):
- A `wm density` ROUND TRIP (320 to 280 and back, the planner's road to another Screen zoom) LEAVES ONE UI'S TASKBAR ICONS 1 DEVICE PX LEFT AND
  1 PX UP of where they stood, and they stay there. The app drawer's dots move with them (1 px left); the left handle does not move.
- IT ADDS UP. Against the first capture of session 247 the icons and the navigation keys stood 2 px left later in that session and in session
  248, 6 px left before session 249's flips, 9 px left and 1 px up after them, and 10 px left and 2 px up after session 251's one flip (5 dp
  and 1 dp). Captures of sessions 238 and 246 read 9 and 7 px left of the same place. Not every step has a density flip before it (sessions 247
  and 248 toggled the taskbar and the bars by `settings put`): the flip is a proven cause and not the only one.
- OUR APP'S PIXELS DO NOT MOVE: the main page was byte for byte the same before and after the flip, and before and after the cure.

THE CURE, PROVEN: `adb shell am force-stop com.sec.android.app.launcher` (One UI Home, the process that draws the taskbar; found by
`cmd package resolve-activity` for the HOME category). It restarts by itself (a new pid within 8 s) and lays the taskbar out afresh: the icons
and the navigation keys came back EXACTLY to session 247's first capture (shift 0, 0, error 0.0). The app in front stayed in front, its process
untouched; wireless adb kept answering; nothing was rebooted. ITS ONE VISIBLE COST: the three recent apps at the taskbar's right end start
over. THE RULE FOR THE PLANNER: no `wm density` flip unless a check needs another Screen zoom; after one, compare the band and run the cure.

### 18.13 The frame's road under One UI 9: the location indicator's burst returns (2026-12-11, session 257; `rounds_log.md`'s SESSION 257)

WHAT CHANGED. 18.11 ruled the status bar hidden because, shown, it was a cached GPU layer that the system composed afresh at each change (the
location privacy indicator about every five minutes, the clock's minute free), and hidden it kept the indicator off our frames: 3 to 5 late of
about 1,110 and nothing composed on the GPU (18.11's table and the built state). THE TABLET TOOK ANDROID 17 / ONE UI 9.0 (build X520XXSBDZK4) the
same day, and the hidden status bar no longer keeps the indicator away. ONE UI 9'S SystemUI BUILDS TWO OVERLAY WINDOWS (`ScreenDecorOverlay`,
`ScreenDecorOverlayBottom`, made by its privacy dot's controller) EACH TIME AN APP STARTS USING LOCATION AND REMOVES THEM WHEN IT STOPS; THE DOT THEY HOLD IS THE SMALL BLUE DOT AT THE BATTERY'S LOWER RIGHT CORNER, the system's own, over the home screen and over our page alike (his glass, 2026-12-11: "I notice a little blue dot on the bottom right hand corner of the battery"; it came and went as he moved between the home screen and the app), ON A LAYER NO SCREENCAP AND NO SCREEN RECORDING HOLDS (a 45 s recording across two events and a screencap taken while the indicator stood both show nothing there; the planner first told him nothing was drawn, which was wrong: the glass alone shows it). Our status row neither draws nor copies it. WHO RAISES IT, read that evening in Google Play services' own location service (`dumpsys activity service` on its GoogleLocationManagerService) and `dumpsys appops`: Google Play services itself, in the foreground-service state, its clients `current_semantic_location` (a request every 2 minutes), Find My Device (every 20), earthquake alerting (every 30) and its geofencer; at 22:36, an hour and three quarters after the boot, the indicator stood 31 s on and 5 s off, so the rate did not settle to 8.5's. THE COUNT at the whole-piece view (18.11's recipe, tmp/s247/state.py: Magnify
lit, Source and Warp, three slow pans a run, 45 frames a second; the app as installed then, Sweep 02's build), three runs of about 1,110 frames:
late 4, 19 and 31; the bursts of 15, 14 and 14 frames (0.3 s each) at 21:05:32, 21:06:02 and 21:06:21, each within half a second of a
`PrivacyInfo(visible=true, hasLocation=true)` line in the system's log; 6 and 11 frames of those runs composed on the GPU. On 8.5 the same view read 3 to 5 late and nothing on the GPU. THE EVENTS' RATE: every 10
to 30 s in the quarter hour after the update's boot (Google Play services using location in the foreground-service state, read in `dumpsys
appops`); on 8.5 every five to ten minutes (18.11's times). THE RECOUNT, half an hour after the boot, on Back 01's build (`274c8492`, the same three runs): late 17, 3 and 3 of about 1,110, the 17 one burst of 13 with 5 frames composed on the GPU, the two other runs as 8.5's (nothing on the GPU); five `PrivacyInfo(visible=true` lines in the four and a half minutes of the count, about one a minute. So the rate falls as the update's own work ends, toward what the tablet's apps ask of location in ordinary use, not counted yet under 9.0; each event still costs its burst. The system's own switches were read and none is this indicator's (`device_config`'s `privacy/location_indicators_enabled` reads false already: One UI's indicator is Samsung's own); the tablet's Location switch off leaves no app to raise it. HE SWITCHED LOCATION OFF FOR GOOD THE SAME EVENING (architect 2026-12-11: "location disabled ... I don't ever want to have location enabled on my device"; `settings get secure location_mode` reads 0; INSTALL.md's tablet steps name it), AND THE COUNT IS 8.5's AGAIN: on Status 01's build (`cf3f6145`), the same three runs, late 3, 4 and 4 of about 1,110, nothing composed on the GPU, no `PrivacyInfo(visible=true` line in the log. A burst or the blue dot seen again means Location is on: read `location_mode` first.

WHAT IT MEANS FOR 18.11'S RULING. The ruling (the status bar hidden, the bottom bar shown) stands, and its reason for the indicator does not:
under 8.5 hiding the bar kept the indicator's animation off our frames; under 9.0 the indicator's overlay windows are made whatever the bars
do, so NOTHING OF OURS CAN HIDE THEM, and a burst of about 14 frames (0.3 s) lands wherever location starts inside a motion. How often is the
system's (the burst's rate follows what the tablet's own services do with location, as 18.11's did on 8.5). It is told to him in
`ruled_not_built.md` section 2 (d).
