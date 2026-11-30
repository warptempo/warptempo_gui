#!/usr/bin/env bash
# warptempo_gui: configure -> cross-build -> signed, aligned, verified APK.
# One command, from a clean tree:
#
#     bash apk/build_apk.sh
#
# THE DEVICE IS NOT INVOLVED and there must be no adb step here: this script's
# whole job is to produce an artefact a device will accept. Installing it is
#
#     adb install -r apk/build-android/warptempo.apk
#
# Idempotent: the packaging tree is wiped first. The CMake build tree is NOT
# wiped -- a re-run is an incremental rebuild, which is the whole point of
# having one -- so `rm -rf apk/build-android` is the clean-build gesture.
#
# Pipeline:
#   0. debug keystore (keytool)         4. apk/package_java.sh: the Material
#   1. assets (the device defaults)        closure and the app's res/, Java and
#                                          manifest compiled, linked and dexed
#   2. cmake configure                  5. zip the .so (-0) in
#   3. cmake build (the .so)            6. zipalign -P 16
#                                       7. apksigner sign  8. verify
#
# THE HOST RUNS `bash deps/toolchain/bootstrap.sh` FIRST, once and again
# after a change to deps/toolchain/ (it is idempotent): step 4 reads the
# Material closure that deps/toolchain/35_fetch_material.sh fetches and
# verifies into $WT_MAVEN.

set -euo pipefail

APPDIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=/dev/null
. "$APPDIR/../deps/toolchain/00_env.sh"

BUILD="${WT_ANDROID_BUILD_DIR:-$APPDIR/build-android}"
APKNAME="warptempo.apk"
PKGDIR="$BUILD/package"
ASSETS="$PKGDIR/assets"
STAGING="$PKGDIR/staging"
LIBNAME="libwarptempo_gui.so"
PKG="com.warptempo.gui"
ACTIVITY=".MainActivity"
APK="$BUILD/$APKNAME"

KEYSTORE="${WT_KEYSTORE:-$HOME/.android/debug.keystore}"
KEYALIAS="androiddebugkey"
KEYPASS="android"

# --- 0. the debug keystore ------------------------------------------------
# The AOSP android/androiddebugkey/android triple. Android identifies an app by (package, signing
# cert): an APK signed by any other key will not install over the app, and
# uninstalling it to make room wipes the tablet's projects. So A MISSING
# KEYSTORE IS NEVER MINTED SILENTLY -- after a botched restore that would
# yield exactly such an APK. The script stops instead and names the restore
# from the backup the runbook keeps ($WARPTEMPO_KEYSTORE_BACKUP; docs/INSTALL.md,
# The signing key). A fresh key is minted only on an explicit
# WT_NEW_KEYSTORE=1, which means a brand-new app identity (a fresh install, the
# old one's data gone).
if [ -f "$KEYSTORE" ]; then
    wt_say "keystore present: $KEYSTORE"
elif [ "${WT_NEW_KEYSTORE:-}" != "1" ]; then
    wt_die "no keystore at $KEYSTORE -- restore it, do not mint one: the app's
    identity is this key, and an APK signed by a new one cannot install over
    the app (uninstalling wipes the tablet's projects). Restore it from your
    backup, \$WARPTEMPO_KEYSTORE_BACKUP:
        mkdir -p \"$(dirname "$KEYSTORE")\"
        cp \"\$WARPTEMPO_KEYSTORE_BACKUP\" \"$KEYSTORE\"
    (docs/INSTALL.md, The signing key). Only for a brand-new app identity:
    WT_NEW_KEYSTORE=1 bash $0"
else
    wt_say "WT_NEW_KEYSTORE=1: creating a NEW debug keystore: $KEYSTORE"
    mkdir -p "$(dirname "$KEYSTORE")"
    "$WT_JDK/bin/keytool" -genkeypair -v \
        -keystore "$KEYSTORE" \
        -alias "$KEYALIAS" -keyalg RSA -keysize 4096 -validity 20000 \
        -storepass "$KEYPASS" -keypass "$KEYPASS" \
        -dname "CN=Android Debug,O=Android,C=US"
fi

rm -rf "$PKGDIR"
mkdir -p "$ASSETS" "$STAGING/lib/$WT_ABI"

# --- 1. assets ------------------------------------------------------------
# THE DEVICE CONFIG'S FIRST-RUN VALUES: the repository's tracked
# assets/device_config_defaults (the tablet's own config as last snapshotted
# by tools/snapshot_device_defaults.sh; src/gui/device_config.h's THE
# FIRST-RUN VALUES) copied as the APK's root asset `device_config_defaults`,
# which GuiPlatform::device_config_defaults reads and parses at every launch
# (platform_android.cpp). A missing file stops the script here.
DEFAULTS_FILE="$APPDIR/../assets/device_config_defaults"
[ -f "$DEFAULTS_FILE" ] || wt_die "missing $DEFAULTS_FILE (the device config's first-run values)"
cp -f "$DEFAULTS_FILE" "$ASSETS/device_config_defaults"
wt_say "asset: device_config_defaults ($(stat -c%s "$ASSETS/device_config_defaults") bytes)"
# (No picture is packed: the chrome's drawings and the launcher icon are
# vector drawables in apk/res, the canvas's ground one flat color,
# materials.h's head.)

# --- 2/3. configure + build ----------------------------------------------
bash "$APPDIR/configure.sh"
wt_say "building $LIBNAME"
cmake --build "$BUILD" -j"$(nproc)"

SO="$BUILD/$LIBNAME"
[ -f "$SO" ] || wt_die "no $SO after the build"
cp -f "$SO" "$STAGING/lib/$WT_ABI/$LIBNAME"
"$STRIP" --strip-unneeded "$STAGING/lib/$WT_ABI/$LIBNAME"
wt_say "linked: $(stat -c%s "$STAGING/lib/$WT_ABI/$LIBNAME") bytes (stripped)"

# --- 4. the Java and resources half: apk/package_java.sh --------------------
# THE ONE PORTABLE SCRIPT the Mac runs too (its head holds the recipe and the
# reasons): the Material closure verified and unpacked, every library's res/
# and the app's res/ compiled (apk/res itself: every resource is a tracked
# file, the launcher icon's layers vector drawables, so nothing is staged),
# ONE overlay link with the manifest and the assets (one R class per package),
# javac over our sources and the R classes, d8 over them and every library
# jar, and every classes*.dex zipped at the APK's root, into unaligned.apk. Its work directory is fresh: the package
# tree was wiped at the top.
bash "$APPDIR/package_java.sh" "$PKGDIR/java" "$APPDIR/res" "$ASSETS" "$PKGDIR/unaligned.apk"

# --- 5. store the .so ------------------------------------------------------
# -0 (STORED) is REQUIRED for -P 16 to mean anything, and pairs with the
# manifest's extractNativeLibs="false": the loader mmaps the .so out of the APK.
# (The classes*.dex files are step 4's, deflated at the APK's root: nothing
# aligns them, nothing mmaps them.)
( cd "$STAGING" && zip -u -0 -X -q "$PKGDIR/unaligned.apk" "lib/$WT_ABI/$LIBNAME" )

# --- 6. align (zipalign BEFORE apksigner, never after) --------------------
wt_say "zipalign -P 16"
"$WT_BUILD_TOOLS/zipalign" -f -P 16 4 "$PKGDIR/unaligned.apk" "$PKGDIR/aligned.apk"

# --- 7. sign --------------------------------------------------------------
# v2 AND v3 explicitly: targetSdk >= 30 makes "v2 or later" mandatory, and at
# minSdk 30 apksigner would otherwise settle for v3 alone.
wt_say "apksigner sign"
"$WT_BUILD_TOOLS/apksigner" sign \
    --v2-signing-enabled true --v3-signing-enabled true \
    --ks "$KEYSTORE" \
    --ks-pass "pass:$KEYPASS" --key-pass "pass:$KEYPASS" \
    --ks-key-alias "$KEYALIAS" \
    --out "$APK" \
    "$PKGDIR/aligned.apk"

# --- 8. verify ------------------------------------------------------------
echo
wt_say "VERIFY 1/6 -- apksigner verify"
"$WT_BUILD_TOOLS/apksigner" verify --verbose "$APK" | head -20

echo
wt_say "VERIFY 2/6 -- zipalign -c -P 16 (alignment survives signing)"
"$WT_BUILD_TOOLS/zipalign" -c -P 16 -v 4 "$APK" | grep -E "$LIBNAME|Verification"

echo
wt_say "VERIFY 3/6 -- every LOAD segment 16 KB aligned (align 2**14)"
"$OBJDUMP" -p "$STAGING/lib/$WT_ABI/$LIBNAME" | grep -A2 LOAD

echo
wt_say "VERIFY 4/6 -- DT_NEEDED is exactly the NDK stable-ABI set (nothing that would have to ship beside the app)"
# The set, compared exactly (this allowlist is its one statement;
# docs/engineering/android_notes.md records how it was measured): an extra entry or a missing one fails the
# build. libnativewindow is in it for the frame-rate pin
# (ANativeWindow_setFrameRate lives there, not in libandroid); the git stack
# adds nothing, zlib being libgit2's bundled copy; libEGL.so and libGLESv3.so
# are the GL canvas's two NDK stable-ABI libraries (CMakeLists.txt's link
# line); libjnigraphics.so is the NDK stable-ABI home of AImageDecoder, the
# score viewer's page decoder (score_page_worker.h). Ten.
DT_SET=(libc.so libdl.so libm.so libaaudio.so libandroid.so libnativewindow.so
        liblog.so libEGL.so libGLESv3.so libjnigraphics.so)
wt_check_dt_needed "$STAGING/lib/$WT_ABI/$LIBNAME" "${DT_SET[@]}" \
    || wt_die "DT_NEEDED of $LIBNAME is not the allowlist (above)"
"$READELF" -d "$STAGING/lib/$WT_ABI/$LIBNAME" | grep -E "SONAME" || true

echo
wt_say "VERIFY 5/6 -- the launchable activity, the launcher icon, every classes*.dex and the library are aboard"
BADGING=$("$WT_BUILD_TOOLS/aapt2" dump badging "$APK")
printf '%s\n' "$BADGING" | grep -E "launchable-activity|application-label:|application-icon"
unzip -l "$APK" | grep -E "classes[0-9]*\.dex|$LIBNAME"
case "$BADGING" in
    *"launchable-activity: name='$PKG.MainActivity'"*) ;;
    *) wt_die "the launchable activity is not $PKG.MainActivity" ;;
esac

echo
wt_say "VERIFY 6/6 -- the activity's theme resolves to Theme.Warptempo, and the dex holds MainActivity and Material"
# THE THEME: the manifest's android:theme is a resource id; the linked table
# must name that id style/Theme.Warptempo (a theme the link lost would leave
# the activity on the platform's default, or fail at launch).
THEME_ID=$("$WT_BUILD_TOOLS/aapt2" dump xmltree --file AndroidManifest.xml "$APK" |
           sed -n 's/.*android:theme([^)]*)=@\(0x[0-9a-f]\{8\}\).*/\1/p')
[ -n "$THEME_ID" ] || wt_die "the manifest carries no android:theme reference"
"$WT_BUILD_TOOLS/aapt2" dump resources "$APK" | grep -E "resource $THEME_ID style/Theme\.Warptempo( |\$)" \
    || wt_die "the manifest's theme $THEME_ID is not style/Theme.Warptempo in the linked table"
# THE CLASSES: every class the APK's classes*.dex files DEFINE, as dexdump
# lists them (a class only referenced is not listed), must include our
# MainActivity and Material Components' own package.
DEX_DIR="$PKGDIR/verify_dex"
mkdir -p "$DEX_DIR"
unzip -q -o "$APK" 'classes*.dex' -d "$DEX_DIR"
DEX_CLASSES=$("$WT_BUILD_TOOLS/dexdump" "$DEX_DIR"/classes*.dex | grep "Class descriptor")
N_ALL=$(printf '%s\n' "$DEX_CLASSES" | grep -c . || true)
N_MAIN=$(printf '%s\n' "$DEX_CLASSES" | grep -c "'Lcom/warptempo/gui/MainActivity;'" || true)
N_MATERIAL=$(printf '%s\n' "$DEX_CLASSES" | grep -c "'Lcom/google/android/material/" || true)
printf '  %s dex files define %s classes: com/warptempo/gui/MainActivity %s, com/google/android/material/* %s\n' \
    "$(ls "$DEX_DIR" | grep -c '^classes[0-9]*\.dex$')" "$N_ALL" "$N_MAIN" "$N_MATERIAL"
[ "$N_MAIN" -eq 1 ]     || wt_die "no classes*.dex defines com/warptempo/gui/MainActivity"
[ "$N_MATERIAL" -gt 0 ] || wt_die "no classes*.dex defines a class of com/google/android/material"

echo
wt_say "APK: $APK ($(stat -c%s "$APK") bytes)"
wt_say "package $PKG / $PKG$ACTIVITY / $WT_ABI / minSdk $WT_API targetSdk $WT_TARGET_SDK"
wt_say "install: adb install -r $APK"
wt_say "launch:  adb shell am start -n $PKG/$ACTIVITY"
