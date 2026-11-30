#!/usr/bin/env bash
# Fetch + verify THE MATERIAL CLOSURE (architect 2026-11-29, the port to real
# Material 3 components): every line of material_closure.txt beside this
# script, Material Components 1.14.0 over AppCompat and what they need at run
# time, into $WT_MAVEN at Maven's own paths, each file checked by its sha256.
# apk/package_java.sh reads the files there in place.
#
# THE CLOSURE IS PINNED BY HAND because this build has no Gradle: no
# resolver runs at build time, and a hand resolution meets two traps the list
# has already cleared (its head says how) -- Gradle's module metadata aligns
# every lifecycle-* to 2.6.2 where a POM-only walk mixes three versions, and
# kotlin-stdlib-jdk7 / -jdk8 are left out, their classes duplicating
# kotlin-stdlib's (d8 refuses a class defined twice).
#
# Idempotent, wt_fetch's own way: a file already present whose sha256 matches
# is kept and only verified (so a re-run, or a host that already holds the
# closure, is a verify-only pass); a mismatch is fetched again; a download
# that still mismatches stops the script. Portable: bash 3.2 and the tools
# wt_fetch takes (curl, sha256sum), which Linux and macOS both have.
set -euo pipefail
. "$(dirname -- "${BASH_SOURCE[0]}")/00_env.sh"

CLOSURE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/material_closure.txt"
[ -f "$CLOSURE" ] || wt_die "missing $CLOSURE (the Material closure's pinned list)"

count=0
# The list on fd 3, so nothing wt_fetch runs can read a line of it.
while read -r repo coord ext sum <&3; do
    case "$repo" in ''|'#'*) continue ;; esac
    case "$repo" in
        G) base="$WT_MAVEN_GOOGLE" ;;
        C) base="$WT_MAVEN_CENTRAL" ;;
        *) wt_die "material_closure.txt: unknown repository '$repo' for $coord" ;;
    esac
    IFS=: read -r group artifact version <<< "$coord"
    { [ -n "$group" ] && [ -n "$artifact" ] && [ -n "$version" ] && [ -n "$ext" ] && [ -n "$sum" ]; } \
        || wt_die "material_closure.txt: malformed line for '$coord'"
    path="$(printf '%s' "$group" | tr . /)/$artifact/$version/$artifact-$version.$ext"
    wt_fetch "$base/$path" "$WT_MAVEN/$path" sha256 "$sum"
    count=$((count + 1))
done 3< "$CLOSURE"

[ "$count" -gt 0 ] || wt_die "no artifact read from $CLOSURE"
wt_say "material closure: $count files verified under $WT_MAVEN"
