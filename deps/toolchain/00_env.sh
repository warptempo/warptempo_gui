#!/usr/bin/env bash
# Shared environment for every deps/ and apk/ script. Source it, never execute
# it:
#     . deps/toolchain/00_env.sh
#
# Host installs live OUTSIDE the repo, under $WT_ANDROID_ROOT (default
# ~/.local/android). The only in-repo output is deps/prebuilt/<abi>.
#
# One knob decides the API level of the whole sysroot: WT_API. The deps and the
# app are built at the SAME level deliberately (see
# docs/engineering/android_notes.md, "API levels"), so changing it here and
# re-running deps/build_all.sh is the whole edit.

set -u

# --- repo + install roots -------------------------------------------------
# The sysroot's makers live in deps/ and the app shell in apk/, both at the
# repo's top, since src/ is not Android-only (architect 2026-10-30, the split).
WT_DEPS_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
WT_REPO_ROOT="$(cd -- "$WT_DEPS_DIR/.." && pwd)"
export WT_DEPS_DIR WT_REPO_ROOT

export WT_ANDROID_ROOT="${WT_ANDROID_ROOT:-$HOME/.local/android}"
export WT_CACHE="$WT_ANDROID_ROOT/cache"          # downloaded archives
export WT_WORK="$WT_ANDROID_ROOT/work"            # unpacked sources + build trees

# --- versions (exact, pinned) --------------------------------------------
# NDK r29 is the newest STABLE release: the repository manifest's r30 entries
# are android-ndk-r30-beta{1,2} despite a "stable" channel ref. r28+ is the
# hard floor (16 KB page alignment by default); r29 is what the research doc
# and termux-packages both use.
export WT_NDK_VERSION="29.0.14206865"
export WT_NDK_RELEASE="r29"
export WT_NDK_ZIP="android-ndk-r29-linux.zip"
export WT_NDK_SHA1="87e2bb7e9be5d6a1c6cdf5ec40dd4e0c6d07c30b"

export WT_BUILD_TOOLS_VERSION="36.0.0"
export WT_BUILD_TOOLS_ZIP="build-tools_r36_linux.zip"
export WT_BUILD_TOOLS_SHA1="b0b6376977657e8ad9b969bacf4093601da2c6fb"

# TWO SEPARATE NUMBERS, stated only here: the manifest's targetSdkVersion, and
# the INSTALLED platform we compile and link against. They do not have to match
# -- runtime behaviour gates on the target aapt2 stamps, not on the jar.
# THE TARGET IS PINNED, and that is the whole freeze story: Android gates
# behaviour on the stamped target and a sideload has no ceiling, so a
# decade-later replacement tablet runs the same APK.
#
# targetSdk 34 (architect 2026-08-27). ITS REASON NOT TO BE 35 IS THE
# FULL-SCREEN PAGES' WINDOWS, WHICH SHOW THE SYSTEM'S BARS (2026-11-29, the
# port to real Material 3 components; 2026-12-08, the bars hidden on the main
# page alone; MainActivity.java's head): from Android 15 on, a window of an app
# targeting 35 or higher is laid out EDGE-TO-EDGE unless its theme sets
# windowOptOutEdgeToEdgeEnforcement (PhoneWindow.isEdgeToEdgeEnforced, AOSP
# android-15.0.0_r1, read 2026-12-08), which nothing here sets, while at 34
# such a window is laid inside the bars by default
# (docs/engineering/android_notes.md 11.7); the main page's window hides its
# bars and is laid over the whole window by its own ask (WindowCompat
# .setDecorFitsSystemWindows false). Moving a pinned target is its own act
# besides, with behaviour changes of its own across the platform, and
# nothing asks for one. NOT 36 either, which was 35's own reason: Android 16
# revokes screenOrientation on screens >=600dp and this activity asks for
# landscape only (sensorLandscape: either landscape, never portrait).
# apk/build_apk.sh, apk/package_java.sh and deps/smoke/build_smoke.sh read
# this same variable.
export WT_TARGET_SDK="34"

# The installed platform: android.jar for javac/d8 and for aapt2's -I. Keeping
# it at 35 while the target is 34 is what lets the target move with no second
# SDK download -- android-35 is the only platform under $WT_SDK/platforms.
export WT_PLATFORM_SDK="35"
export WT_PLATFORM_ZIP="platform-35_r02.zip"
export WT_PLATFORM_SHA1="0bb560a90a7a2cbd0dd8348224d518b638fe7949"

export WT_JDK_VERSION="21.0.12.1+1"
export WT_JDK_TARBALL="OpenJDK21U-jdk_x64_linux_hotspot_21.0.12.1_1.tar.gz"
export WT_JDK_URL="https://github.com/adoptium/temurin21-binaries/releases/download/jdk-21.0.12.1%2B1/OpenJDK21U-jdk_x64_linux_hotspot_21.0.12.1_1.tar.gz"
export WT_JDK_SHA256="ce79869e1307ed8ee1e2baa86a412b1eb5b75d10a01006d788a6f968bcfaee94"

export WT_SDK_REPO_BASE="https://dl.google.com/android/repository"

# THE MATERIAL CLOSURE'S TWO REPOSITORIES (architect 2026-11-29, the port to
# real Material 3 components): the G and C of deps/toolchain/material_closure.txt,
# Google's Maven and Maven Central, both in Maven's own path layout.
export WT_MAVEN_GOOGLE="https://dl.google.com/android/maven2"
export WT_MAVEN_CENTRAL="https://repo1.maven.org/maven2"

# --- installed locations --------------------------------------------------
export WT_NDK="$WT_ANDROID_ROOT/ndk/android-ndk-$WT_NDK_RELEASE"
export WT_SDK="$WT_ANDROID_ROOT/sdk"
export WT_BUILD_TOOLS="$WT_SDK/build-tools/$WT_BUILD_TOOLS_VERSION"
export WT_ANDROID_JAR="$WT_SDK/platforms/android-$WT_PLATFORM_SDK/android.jar"
export WT_JDK="$WT_ANDROID_ROOT/jdk"
# The closure's files, at Maven's own paths (<group with / for .>/<artifact>/
# <version>/<artifact>-<version>.<ext>), fetched by 35_fetch_material.sh and
# read in place by apk/package_java.sh.
export WT_MAVEN="$WT_ANDROID_ROOT/maven"

# --- target ---------------------------------------------------------------
export WT_ABI="arm64-v8a"
export WT_TARGET="aarch64-linux-android"
# minSdk == the API the deps are compiled against. 30 = Android 11: the only
# target device is a Tab S10 FE on Android 15/16, and 30 makes AAudio (26/28),
# AChoreographer_postFrameCallback64 (29) and ANativeWindow_setFrameRate (30)
# unconditional -- no dlsym/compat branch anywhere. Install-time floor is 24.
export WT_API="30"

export WT_TOOLCHAIN="$WT_NDK/toolchains/llvm/prebuilt/linux-x86_64"
export WT_TCBIN="$WT_TOOLCHAIN/bin"
export WT_SYSROOT="$WT_TOOLCHAIN/sysroot"

# --- staging prefix (the one in-repo output) ------------------------------
export WT_PREFIX="$WT_DEPS_DIR/prebuilt/$WT_ABI"
export WT_CROSS_FILE="$WT_ANDROID_ROOT/meson/android-aarch64.ini"
export WT_PKGCONFIG_WRAPPER="$WT_ANDROID_ROOT/bin/pkg-config-android"

# --- cross toolchain binaries --------------------------------------------
export CC="$WT_TCBIN/${WT_TARGET}${WT_API}-clang"
export CXX="$WT_TCBIN/${WT_TARGET}${WT_API}-clang++"
export AR="$WT_TCBIN/llvm-ar"
export RANLIB="$WT_TCBIN/llvm-ranlib"
export STRIP="$WT_TCBIN/llvm-strip"
export NM="$WT_TCBIN/llvm-nm"
export LD="$WT_TCBIN/ld.lld"
export OBJDUMP="$WT_TCBIN/llvm-objdump"
export READELF="$WT_TCBIN/llvm-readelf"

# -ffp-contract=off is OURS, not termux's: it is what keeps renders
# byte-reproducible across rebuilds, and it survives cross-compilation.
export WT_OPT_FLAGS="-O3 -fstack-protector-strong -ffp-contract=off"
export CFLAGS="$WT_OPT_FLAGS"
export CXXFLAGS="$WT_OPT_FLAGS"
export LDFLAGS="-L$WT_PREFIX/lib -Wl,--as-needed -Wl,-z,relro,-z,now -Wl,--enable-new-dtags"

# pkg-config must see the staging prefix ONLY. LIBDIR (not PATH) is the
# variable that REPLACES the default search dirs; the wrapper script written by
# 40_gen_cross_file.sh re-forces it so a stray host .pc can never leak in.
export PKG_CONFIG_LIBDIR="$WT_PREFIX/lib/pkgconfig:$WT_PREFIX/share/pkgconfig"
export PKG_CONFIG_SYSROOT_DIR=""
unset PKG_CONFIG_PATH PKG_CONFIG_DIR 2>/dev/null || true

export PATH="$WT_JDK/bin:$WT_TCBIN:$PATH"

# --- helpers used by the numbered scripts --------------------------------
wt_say()  { printf '\033[1;36m==>\033[0m %s\n' "$*"; }
wt_warn() { printf '\033[1;33m==> WARN:\033[0m %s\n' "$*" >&2; }
wt_die()  { printf '\033[1;31m==> ERROR:\033[0m %s\n' "$*" >&2; exit 1; }

# wt_fetch <url> <dest> <algo> <sum>   -- idempotent, checksum-verified
wt_fetch() {
    local url="$1" dest="$2" algo="$3" sum="$4" got
    mkdir -p "$(dirname "$dest")"
    if [ -f "$dest" ]; then
        got="$("${algo}sum" "$dest" | cut -d' ' -f1)"
        if [ "$got" = "$sum" ]; then wt_say "cached, checksum ok: $(basename "$dest")"; return 0; fi
        wt_warn "checksum mismatch on cached $(basename "$dest") -- refetching"
        rm -f "$dest"
    fi
    wt_say "fetching $(basename "$dest")"
    curl -fL --retry 3 --retry-delay 5 -C - -o "$dest.part" "$url" || wt_die "download failed: $url"
    mv "$dest.part" "$dest"
    got="$("${algo}sum" "$dest" | cut -d' ' -f1)"
    [ "$got" = "$sum" ] || wt_die "checksum mismatch for $dest: expected $sum, got $got"
    wt_say "checksum ok: $(basename "$dest")"
}

# wt_check_dt_needed <so> <lib.so ...>   -- THE DT_NEEDED ALLOWLIST, EXACT.
# The linked image's NEEDED entries, normalized (the bare sonames, sorted,
# duplicates folded), must be exactly the named set: an entry missing or an
# entry extra is a failure, each named. An extra one is a shared library the
# device may not have (the loader would refuse it at launch); a missing one
# means the documented set no longer describes the image. Prints the set it
# read; returns 1 on any difference, so the caller decides warn-or-die.
wt_check_dt_needed() {
    local so="$1" got want missing extra
    shift
    got="$("$READELF" -d "$so" | grep '(NEEDED)' | grep -oE '\[[^]]+\]' | tr -d '[]' | LC_ALL=C sort -u || true)"
    want="$(printf '%s\n' "$@" | LC_ALL=C sort -u)"
    printf '  DT_NEEDED: %s\n' "$(printf '%s' "$got" | tr '\n' ' ')"
    missing="$(LC_ALL=C comm -13 <(printf '%s\n' "$got") <(printf '%s\n' "$want") | grep -v '^$' || true)"
    extra="$(LC_ALL=C comm -23 <(printf '%s\n' "$got") <(printf '%s\n' "$want") | grep -v '^$' || true)"
    [ -z "$missing" ] || wt_warn "DT_NEEDED of $(basename "$so") lacks: $(printf '%s' "$missing" | tr '\n' ' ')"
    [ -z "$extra" ]   || wt_warn "DT_NEEDED of $(basename "$so") has extra: $(printf '%s' "$extra" | tr '\n' ' ')"
    [ -z "$missing" ] && [ -z "$extra" ]
}

mkdir -p "$WT_CACHE" "$WT_WORK" "$WT_PREFIX"
