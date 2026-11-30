#!/usr/bin/env bash
# THE APK'S JAVA AND RESOURCES HALF (architect 2026-11-29, the port to real
# Material 3 components): the Material closure's resources and classes, the
# app's res/, manifest and Java, linked and dexed into one unsigned, unaligned
# APK. apk/build_apk.sh calls it (step 5) and adds the native library, aligns,
# signs and verifies. It is portable (below), so a host that is not the Linux
# laptop can run it on its own, up to the same unsigned APK.
#
#     bash apk/package_java.sh <work-dir> <res-dir> <assets-dir> <out-apk>
#
#   work-dir    a FRESH directory (absent or empty; this script removes
#               nothing): aar/, compiled/, gen/, classes/, dex/ land in it
#   res-dir     the app's res/ as staged, the launcher icon's layers already
#               rendered into it (build_apk.sh's step 4)
#   assets-dir  the APK's assets (aapt2 link's -A), or "" for none
#   out-apk     written: the manifest, every resource, the assets and every
#               classes*.dex at the APK's root
#
# THE TOOLS COME FROM THE ENVIRONMENT deps/toolchain/00_env.sh exports, which
# the caller has sourced: WT_BUILD_TOOLS (aapt2, d8), WT_ANDROID_JAR, WT_JDK
# (javac, jar), WT_MAVEN (the closure, fetched and verified by
# deps/toolchain/35_fetch_material.sh), WT_API (minSdk, d8's --min-api) and
# WT_TARGET_SDK. PORTABLE: bash 3.2 (the Mac's /bin/bash), no mapfile, no GNU
# flags, nothing but aapt2 / javac / jar / d8 / unzip / zip / sed / sort /
# sha256sum, which the Linux host and the Mac both have.
#
# THE HAND BUILD, NO GRADLE (the closure's head says why it is pinned by hand;
# the recipe was proven on the Mac before this script, 2026-11-29):
#   1. every line of deps/toolchain/material_closure.txt, its file checked
#      against its sha256; each AAR unpacked (classes.jar, libs/*.jar, res/,
#      its manifest's package name), each JAR taken as it is;
#   2. aapt2 compile: each library's res/ that holds anything, and the app's;
#   3. ONE aapt2 link: every library as a -R OVERLAY in the closure's order,
#      THE APP'S OWN LAST so its resources win, --auto-add-overlay, and
#      --java gen --extra-packages <every library package>, which generates ONE
#      R CLASS PER LIBRARY PACKAGE with the final ids (the transitive-R scheme:
#      the libraries' classes.jar carry no R of their own and read these);
#   4. javac over our sources and gen/'s R.java, every library jar on the
#      classpath beside android.jar;
#   5. d8 --release over our classes and every library jar, android.jar as
#      --lib, --min-api the manifest's floor: several classes*.dex (multidex is
#      native at that floor), no R8, no desugared library;
#   6. every classes*.dex zipped at the APK's root.
# THE LIBRARIES' MANIFESTS ARE NOT MERGED: each is read for its package name
# alone, and the components five of them declare are left out of ours
# (apk/AndroidManifest.xml's head says which and why).
#
# THE OVERLAY ORDER is the closure's line order, alphabetical by coordinate,
# so com.google.android.material's resources are laid over AppCompat's and
# the rest of AndroidX's, and the app's over everything. Today the order
# among the libraries decides nothing: no resource is defined by two of them
# (checked over the unpacked closure 2026-11-29: every file resource unique,
# and in the base values only two declare-styleables, SearchView and
# Carousel, declared twice, which the link merges).

set -euo pipefail

say() { printf '\033[1;36m==>\033[0m %s\n' "$*"; }
die() { printf '\033[1;31m==> ERROR:\033[0m %s\n' "$*" >&2; exit 1; }

[ "$#" -eq 4 ] || die "usage: bash $0 <work-dir> <res-dir> <assets-dir> <out-apk>"
WORK="$1"
RES_DIR="$2"
ASSETS_DIR="$3"
OUT_APK="$4"

for v in WT_BUILD_TOOLS WT_ANDROID_JAR WT_JDK WT_MAVEN WT_API WT_TARGET_SDK; do
    eval "val=\${$v:-}"
    [ -n "$val" ] || die "$v is not set (source deps/toolchain/00_env.sh first)"
done
[ -x "$WT_BUILD_TOOLS/aapt2" ] || die "no aapt2 under $WT_BUILD_TOOLS (deps/toolchain/20_fetch_build_tools.sh)"
[ -e "$WT_BUILD_TOOLS/d8" ]    || die "no d8 under $WT_BUILD_TOOLS (deps/toolchain/20_fetch_build_tools.sh)"
[ -f "$WT_ANDROID_JAR" ]       || die "no $WT_ANDROID_JAR (deps/toolchain/20_fetch_build_tools.sh)"
[ -x "$WT_JDK/bin/javac" ]     || die "no javac under $WT_JDK (deps/toolchain/30_fetch_jdk.sh)"
[ -d "$RES_DIR" ]              || die "no res directory $RES_DIR"
[ -z "$ASSETS_DIR" ] || [ -d "$ASSETS_DIR" ] || die "no assets directory $ASSETS_DIR"

APPDIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
CLOSURE="$APPDIR/../deps/toolchain/material_closure.txt"
MANIFEST="$APPDIR/AndroidManifest.xml"
JAVADIR="$APPDIR/java"
APP_PACKAGE="com.warptempo.gui"
[ -f "$CLOSURE" ]  || die "missing $CLOSURE"
[ -f "$MANIFEST" ] || die "missing $MANIFEST"

if [ -e "$WORK" ] && [ -n "$(ls -A "$WORK")" ]; then
    die "$WORK is not empty: the work directory must be fresh (the caller wipes it)"
fi
mkdir -p "$WORK/aar" "$WORK/compiled" "$WORK/gen" "$WORK/classes" "$WORK/dex"
WORK="$(cd -- "$WORK" && pwd)"
mkdir -p "$(dirname -- "$OUT_APK")"
OUT_APK="$(cd -- "$(dirname -- "$OUT_APK")" && pwd)/$(basename -- "$OUT_APK")"

# --- 1. the closure: verified, unpacked -----------------------------------
# OVERLAYS holds the link's "-R <zip>" pairs in order; LIB_JARS every jar the
# libraries bring (javac's classpath and d8's input); PACKAGES the libraries'
# package names, one a line.
OVERLAYS=()
LIB_JARS=()
PACKAGES=""
artifacts=0
while read -r repo coord ext sum <&3; do
    case "$repo" in ''|'#'*) continue ;; esac
    IFS=: read -r group artifact version <<< "$coord"
    path="$(printf '%s' "$group" | tr . /)/$artifact/$version/$artifact-$version.$ext"
    file="$WT_MAVEN/$path"
    [ -f "$file" ] || die "missing $file (run deps/toolchain/35_fetch_material.sh)"
    got="$(sha256sum "$file" | cut -d' ' -f1)"
    [ "$got" = "$sum" ] || die "sha256 of $file is $got, the closure pins $sum (run deps/toolchain/35_fetch_material.sh)"
    artifacts=$((artifacts + 1))
    case "$ext" in
        jar)
            LIB_JARS+=("$file")
            ;;
        aar)
            name="$group.$artifact-$version"
            dir="$WORK/aar/$name"
            mkdir -p "$dir"
            unzip -q "$file" -d "$dir"
            [ -f "$dir/classes.jar" ] && LIB_JARS+=("$dir/classes.jar")
            if [ -d "$dir/libs" ]; then
                for j in "$dir"/libs/*.jar; do
                    [ -f "$j" ] && LIB_JARS+=("$j")
                done
            fi
            pkg="$(sed -n 's/^\(.*[^A-Za-z:]\)\{0,1\}package="\([^"]*\)".*/\2/p' "$dir/AndroidManifest.xml" | head -n 1)"
            [ -n "$pkg" ] || die "no package name in $name's AndroidManifest.xml"
            PACKAGES="$PACKAGES$pkg
"
            if [ -d "$dir/res" ] && [ -n "$(ls -A "$dir/res")" ]; then
                "$WT_BUILD_TOOLS/aapt2" compile --dir "$dir/res" -o "$WORK/compiled/$name.zip"
                OVERLAYS+=(-R "$WORK/compiled/$name.zip")
            fi
            ;;
        *)
            die "material_closure.txt: unknown extension '$ext' for $coord"
            ;;
    esac
done 3< "$CLOSURE"
[ "$artifacts" -gt 0 ] || die "no artifact read from $CLOSURE"
EXTRA_PACKAGES="$(printf '%s' "$PACKAGES" | grep -v "^$APP_PACKAGE\$" | LC_ALL=C sort -u | tr '\n' ':' | sed 's/:$//')"
say "material closure: $artifacts files verified, $(( ${#OVERLAYS[@]} / 2 )) resource sets compiled, ${#LIB_JARS[@]} jars"

# --- 2. the app's resources -----------------------------------------------
say "aapt2 compile (the app's res/)"
"$WT_BUILD_TOOLS/aapt2" compile --dir "$RES_DIR" -o "$WORK/compiled/_app.zip"
OVERLAYS+=(-R "$WORK/compiled/_app.zip")

# --- 3. the one link --------------------------------------------------------
# -I is the INSTALLED platform jar (android-$WT_PLATFORM_SDK) and
# --target-sdk-version is the manifest's own number ($WT_TARGET_SDK). They are
# deliberately different and 00_env.sh states both: the runtime gates behaviour
# on the stamped target, never on the jar the app was compiled against.
# -0 ttf stores the font assets (build_apk.sh's step 1 says why).
ASSET_ARGS=()
[ -z "$ASSETS_DIR" ] || ASSET_ARGS=(-A "$ASSETS_DIR")
say "aapt2 link (the closure's resources as overlays, the app's last; one R per package)"
"$WT_BUILD_TOOLS/aapt2" link \
    -o "$WORK/linked.apk" \
    -I "$WT_ANDROID_JAR" \
    --manifest "$MANIFEST" \
    ${ASSET_ARGS[@]+"${ASSET_ARGS[@]}"} \
    --min-sdk-version "$WT_API" \
    --target-sdk-version "$WT_TARGET_SDK" \
    --version-code 1 \
    --version-name "2.0" \
    -0 ttf \
    --auto-add-overlay \
    --java "$WORK/gen" \
    --extra-packages "$EXTRA_PACKAGES" \
    "${OVERLAYS[@]}"

# --- 4. javac ---------------------------------------------------------------
# Our sources and every generated R.java, listed in an argument file (one
# quoted path a line). -classpath, NOT -bootclasspath: since JDK 9 the latter
# is refused unless -source/-target is 8 or lower, and the private JDK is 21;
# -Xlint:-options silences the one warning that pairing of -source with a newer
# JDK always gives.
CP="$WT_ANDROID_JAR"
for j in "${LIB_JARS[@]}"; do CP="$CP:$j"; done
find "$JAVADIR" "$WORK/gen" -name '*.java' | LC_ALL=C sort | sed 's/.*/"&"/' > "$WORK/sources.txt"
grep -q "$JAVADIR" "$WORK/sources.txt" || die "no .java under $JAVADIR (the manifest says hasCode=true)"
say "javac ($(grep -c . "$WORK/sources.txt") sources; JDK $("$WT_JDK/bin/javac" -version 2>&1 | cut -d' ' -f2))"
"$WT_JDK/bin/javac" -source 11 -target 11 -Xlint:-options -encoding UTF-8 \
    -classpath "$CP" \
    -d "$WORK/classes" \
    @"$WORK/sources.txt"

# --- 5. d8 --------------------------------------------------------------------
# Our classes as one jar beside the libraries' jars; --min-api is the
# manifest's floor, so d8 desugars for exactly what ships.
"$WT_JDK/bin/jar" --create --file "$WORK/app-classes.jar" -C "$WORK/classes" .
say "d8 --min-api $WT_API (our classes and ${#LIB_JARS[@]} library jars)"
"$WT_BUILD_TOOLS/d8" --release \
    --lib "$WT_ANDROID_JAR" \
    --min-api "$WT_API" \
    --output "$WORK/dex" \
    "$WORK/app-classes.jar" \
    "${LIB_JARS[@]}"
[ -f "$WORK/dex/classes.dex" ] || die "d8 produced no classes.dex"

# --- 6. the dex files into the APK's root -----------------------------------
cp "$WORK/linked.apk" "$OUT_APK"
( cd "$WORK/dex" && zip -q -X "$OUT_APK" classes*.dex )
say "$(basename -- "$OUT_APK"): $(cd "$WORK/dex" && ls classes*.dex | tr '\n' ' ')"
