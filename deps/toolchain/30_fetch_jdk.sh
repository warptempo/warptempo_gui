#!/usr/bin/env bash
# apksigner, d8 and keytool are Java programs, and javac builds the Java half.
# THE PINNED PRIVATE JDK IS INSTALLED WHATEVER THE HOST HAS (architect
# 2026-12-11): a Temurin JDK at the version and sha256 00_env.sh pins, under
# $WT_ANDROID_ROOT/jdk, never touching the system's. A system JDK on the host
# changes nothing here, because the build names the private one BY PATH
# ($WT_JDK/bin/javac and jar in apk/package_java.sh, $WT_JDK/bin/keytool in
# apk/build_apk.sh) and a pinned JDK is the same on every host and in every
# year, where a system one is whatever the host's package manager carries.
# Idempotent: a JDK already unpacked there is kept.
set -euo pipefail
. "$(dirname -- "${BASH_SOURCE[0]}")/00_env.sh"

if [ -x "$WT_JDK/bin/keytool" ] && [ -x "$WT_JDK/bin/javac" ]; then
    wt_say "private JDK already installed: $("$WT_JDK/bin/java" -version 2>&1 | head -1)"
    exit 0
fi

wt_fetch "$WT_JDK_URL" "$WT_CACHE/$WT_JDK_TARBALL" sha256 "$WT_JDK_SHA256"

rm -rf "$WT_JDK.unpack"; mkdir -p "$WT_JDK.unpack"
wt_say "unpacking $WT_JDK_TARBALL"
tar -xzf "$WT_CACHE/$WT_JDK_TARBALL" -C "$WT_JDK.unpack"
top="$(find "$WT_JDK.unpack" -mindepth 1 -maxdepth 1 -type d)"
[ -d "$top" ] || wt_die "unexpected JDK archive layout"
rm -rf "$WT_JDK"; mv "$top" "$WT_JDK"; rmdir "$WT_JDK.unpack"

"$WT_JDK/bin/java" -version
wt_say "JDK installed: $WT_JDK"
