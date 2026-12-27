#!/bin/sh
# Build mod_neo2_rc_spoof.so for aarch64/bionic (standalone repo).
set -eu
cd "$(dirname "$0")"
OUT="${OUT:-../build}"
mkdir -p "$OUT"
CC="${CC:-aarch64-linux-android28-clang}"
if ! command -v "$CC" >/dev/null 2>&1; then
    for c in \
        /home/lenny/Projekt/fpv-sim-lab/tools/android-ndk-r27c/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android28-clang \
        "$HOME/Android/Sdk/ndk/27.*/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android28-clang" \
        "$HOME/Android/Sdk/ndk-bundle/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android28-clang"; do
        if [ -x "$c" ]; then CC="$c"; break; fi
    done
fi
EXTRA=""
if [ -n "${N2_STATE_DIR:-}" ]; then
    EXTRA="-DN2_STATE_DIR=\"$N2_STATE_DIR\""
fi
if command -v "$CC" >/dev/null 2>&1; then
    "$CC" -O2 -Wall -Wextra -fPIC -fvisibility=hidden -I. $EXTRA -shared \
        -o "$OUT/mod_neo2_rc_spoof.so" neo2_rc_spoof.c rc_core.c rc_profile.c
    file "$OUT/mod_neo2_rc_spoof.so"
else
    echo "no aarch64-linux-android28-clang found; syntax check only" >&2
    gcc -fsyntax-only -I. -Wall -Wextra neo2_rc_spoof.c rc_core.c rc_profile.c
    exit 0
fi
