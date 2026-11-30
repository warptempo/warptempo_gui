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
#   0. debug keystore (keytool)         5. apk/package_java.sh: the Material
#   1. assets (the font files, the         closure and the app's res/, Java and
#      icons, the device defaults)         manifest compiled, linked and dexed
#   2. cmake configure                  6. zip the .so (-0) in
#   3. cmake build (the .so)            7. zipalign -P 16
#   4. the launcher icon rendered       8. apksigner sign  9. verify
#      (resvg + magick) into a staged res/
#
# THE HOST RUNS `bash deps/toolchain/bootstrap.sh` FIRST, once and again
# after a change to deps/toolchain/ (it is idempotent): step 5 reads the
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
# The AOSP android/androiddebugkey/android triple, shared with the M2 spike so
# both APKs come off one key. Android identifies an app by (package, signing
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

# resvg rasterises the launcher icon's drawing and ImageMagick 7's magick
# frames it at every build (step 5); both checked here, before any work, so a
# host without one stops at once.
command -v resvg >/dev/null \
    || wt_die "resvg not found: the launcher icon is rendered at every build -- install resvg (Arch: resvg)"
command -v magick >/dev/null \
    || wt_die "magick not found: the launcher icon is rendered at every build -- install ImageMagick 7 (Arch: imagemagick)"

rm -rf "$PKGDIR"
mkdir -p "$ASSETS" "$STAGING/lib/$WT_ABI"

# --- 1. assets ------------------------------------------------------------
# THE PRODUCT'S FONT FILES: Liberation Sans and Liberation Sans Bold
# (TrueType; architect 2026-10-12, the one face), THE NAMES READ OUT OF
# gui_font.h's kGuiFontFiles initializer, the one list, copied from the
# repository's own fonts/ (architect 2026-10-02), so the build depends on no
# installed font package. They are what gui_font_bundled.cpp builds the
# product's faces from, and android_main ABORTS if one is missing -- a font
# that failed to install would otherwise paint silently in cairo's default
# face. They are stored (-0 ttf at aapt2 link, one flag per
# suffix the list spells) so AAsset_getBuffer hands FreeType a pointer
# straight into the mapped APK.
#
# The copies land under the build tree, which .gitignore already ignores
# (`build*/`); the tracked originals are fonts/'s.
FONT_DIR="$APPDIR/../fonts"
FONT_LIST_SRC="$APPDIR/../src/gui/gui_font.h"
FONT_FILES=$(sed -n '/kGuiFontFiles\[kGuiFontFileCount\] = {/,/^};/p' "$FONT_LIST_SRC" |
             grep -o '"[^"]*"' | tr -d '"')
[ -n "$FONT_FILES" ] || wt_die "no font names read from $FONT_LIST_SRC's kGuiFontFiles"
for f in $FONT_FILES; do
    [ -f "$FONT_DIR/$f" ] || wt_die "missing $FONT_DIR/$f (the repository's fonts/)"
    cp -f "$FONT_DIR/$f" "$ASSETS/$f"
    wt_say "asset: $f ($(stat -c%s "$ASSETS/$f") bytes)"
done
# THE BUNDLED ICONS, ONE SET (icons.h's head; Papirus alone, architect
# 2026-11-21, send GG): every `.svg` of the repository's assets/icons/
# (tools/icons/import_papirus.py's drawings) copied into the package's
# assets/icons/, which aapt2 link's -A packs (deflated) as the APK's `icons/`
# asset directory. The folder holds regular files alone (cp -L stays: a link
# would be copied as the file it names). The app reads the set in place at
# launch, never copying it out (icons.h's load_set;
# GuiPlatform::bundled_icon_files, platform_android.cpp). An empty folder is
# a build defect and stops the script here.
ICON_DIR="$APPDIR/../assets/icons"
shopt -s nullglob
ICON_FILES=("$ICON_DIR"/*.svg)
shopt -u nullglob
[ "${#ICON_FILES[@]}" -gt 0 ] || wt_die "no .svg files under $ICON_DIR"
mkdir -p "$ASSETS/icons"
cp -fL "${ICON_FILES[@]}" "$ASSETS/icons/"
wt_say "assets: icons, ${#ICON_FILES[@]} files"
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
# (No picture is packed for the chrome: the ground is one flat color,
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

# --- 4. the launcher icon, rendered into a staged res/ --------------------
# res/ is the app's resources (the theme, the layout, the keys' drawings and
# colors: step 5 compiles them) AND THE LAUNCHER ICON (the manifest's
# android:icon): the adaptive-icon XML res/mipmap-anydpi-v26/ic_launcher.xml,
# tracked, and its two PNG layers per density, RENDERED HERE AT EVERY BUILD
# from the drawing into a staged copy of res/ under the package tree, which
# step 5 compiles. THE DRAWING is assets/icons/MusicNote16th.svg,
# PAPIRUS'S NOTE, the one the app paints in its title bar, on the BPM key and
# on the BPM form's rows (architect 2026-11-21, send HH: one drawing, one file, read in place, no
# copy; assets/icons/README.md its provenance), a `currentColor` drawing
# painted LAUNCHER_INK, the font color (the row's `.text`), through resvg's user
# stylesheet (below). THE FRAMING
# (Android's adaptive mask demands a full-bleed square): the FOREGROUND the
# drawing fitted to the 46 dp art square
# (architect 2026-11-22, send II: "take the launcher's icon size down a
# little, leaving it just slightly larger than the old breeze version" --
# Papirus's note inks 23 x 40.25 dp at 46 dp, about the retired Breeze
# note's width and ~6 % taller, well inside the 66 dp safe circle;
# ic_launcher.xml's head the arithmetic) -- an SVG rendered by RESVG, the
# product's own renderer (svg_icon.cpp), at the art's height, its width the
# drawing's box's (the note's 16 x 16 width and height, no viewBox, which
# resvg scales whole to the height: a 46 dp square), never rasterised small and
# upscaled (magick's own delegate renders the SVG at its user size and
# blurs at -resize) -- centered on the transparent 108 dp canvas; the
# BACKGROUND that canvas FLAT IN THE WINDOW'S OWN GROUND (architect
# 2026-11-02: the icon wears the window's own ground; Arc-Dark's title tone
# 2F343F, Arc's $header_bg, since 2026-11-18, send Y; the one look since
# 2026-11-21, send GG; LAUNCHER_GROUND below, read from the compiled row),
# one color over the whole
# square, which the launcher's mask cuts to its shape. Per density f, the 46 dp art A = 46f px on the 108 dp canvas C = 108f
# px (ic_launcher.xml's head holds the table and the safe-zone arithmetic).
# Byte-stable: -strip drops the date chunks. Cairo paints the
# chrome and the glyphs onto the backbuffer (Papirus's SVGs rasterised
# by resvg, svg_icon.cpp, each copied by cairo); the canvas interior and the
# score page are the GPU's (canvas_sink.h).
APP_ICON="$ICON_DIR/MusicNote16th.svg"
[ -f "$APP_ICON" ] || wt_die "missing $ICON_DIR/MusicNote16th.svg (the launcher icon's drawing, Papirus's note)"
# THE ICON'S TWO COLORS ARE READ, NEVER SPELLED HERE: the compiled row of
# the look's tones, kArcDarkTones in src/gui/gui_theme.h (architect
# 2026-11-21, send GG: the tones compiled, each line its Arc source), is
# their one owner — the ground its `.ground` line (the title tone, Arc's
# $header_bg), the note's ink its `.text` line (the font color, Arc's
# $fg_color), each kept on one line `    .<member> = 0x<RRGGBB>,` by the rule
# stated there. A line not matching exactly once, or its word not six
# uppercase hex digits, stops the script here.
GUI_THEME_H="$APPDIR/../src/gui/gui_theme.h"
launcher_tone() {                     # $1 = the row's member -> "#RRGGBB"
    local word
    word=$(sed -n "s/^    \.$1 = 0x\([0-9A-F]\{6\}\),\$/\1/p" "$GUI_THEME_H")
    [[ "$word" =~ ^[0-9A-F]{6}$ ]] \
        || wt_die "no one '    .$1 = 0x<RRGGBB>,' line in $GUI_THEME_H (the launcher icon's colors)"
    printf '#%s' "$word"
}
LAUNCHER_GROUND=$(launcher_tone ground)
LAUNCHER_INK=$(launcher_tone text)
wt_say "launcher icon: ground $LAUNCHER_GROUND, ink $LAUNCHER_INK (kArcDarkTones, $(basename "$GUI_THEME_H"))"
# THE INK IS GIVEN AS resvg's USER STYLESHEET, the app's own road
# (svg_icon::parse): the drawing paints in `currentColor` and the one-rule
# sheet sets the root's `color`. The sheet is a build product under the
# package tree, never a file in the repository.
LAUNCHER_CSS="$PKGDIR/launcher_ink.css"
printf 'svg { color: %s; }\n' "$LAUNCHER_INK" > "$LAUNCHER_CSS"
RES_STAGE="$PKGDIR/res"
cp -r "$APPDIR/res" "$RES_STAGE"
for row in mdpi:46:108 hdpi:69:162 xhdpi:92:216 xxhdpi:138:324 xxxhdpi:184:432; do
    IFS=: read -r density art canvas <<< "$row"
    dir="$RES_STAGE/mipmap-$density"
    mkdir -p "$dir"
    resvg --stylesheet "$LAUNCHER_CSS" -h "$art" "$APP_ICON" -c | magick - \
        -background none -gravity center -extent "${canvas}x${canvas}" -strip \
        -define png:compression-level=9 -define png:compression-filter=5 \
        "PNG32:$dir/ic_launcher_foreground.png"
    magick -size "${canvas}x${canvas}" "xc:$LAUNCHER_GROUND" -strip \
        -define png:compression-level=9 -define png:compression-filter=5 \
        "PNG32:$dir/ic_launcher_background.png"
    wt_say "launcher icon: mipmap-$density, art ${art} px on ${canvas} px"
done

# --- 5. the Java and resources half: apk/package_java.sh --------------------
# THE ONE PORTABLE SCRIPT the Mac runs too (its head holds the recipe and the
# reasons): the Material closure verified and unpacked, every library's res/
# and the staged app res/ compiled, ONE overlay link with the manifest and the
# assets (one R class per package), javac over our sources and the R classes,
# d8 over them and every library jar, and every classes*.dex zipped at the
# APK's root, into unaligned.apk. Its work directory is fresh: the package
# tree was wiped at the top.
bash "$APPDIR/package_java.sh" "$PKGDIR/java" "$RES_STAGE" "$ASSETS" "$PKGDIR/unaligned.apk"

# --- 6. store the .so ------------------------------------------------------
# -0 (STORED) is REQUIRED for -P 16 to mean anything, and pairs with the
# manifest's extractNativeLibs="false": the loader mmaps the .so out of the APK.
# (The classes*.dex files are step 5's, deflated at the APK's root: nothing
# aligns them, nothing mmaps them.)
( cd "$STAGING" && zip -u -0 -X -q "$PKGDIR/unaligned.apk" "lib/$WT_ABI/$LIBNAME" )

# --- 7. align (zipalign BEFORE apksigner, never after) --------------------
wt_say "zipalign -P 16"
"$WT_BUILD_TOOLS/zipalign" -f -P 16 4 "$PKGDIR/unaligned.apk" "$PKGDIR/aligned.apk"

# --- 8. sign --------------------------------------------------------------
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

# --- 9. verify ------------------------------------------------------------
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
# build. libnativewindow is in it since the frame-rate pin
# (ANativeWindow_setFrameRate lives there, not in libandroid); the git stack
# added nothing, zlib being libgit2's bundled copy; libEGL.so and libGLESv3.so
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
