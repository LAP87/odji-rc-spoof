#!/bin/sh
# Host test for rc_core (x86-64, no device).
set -eu
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/odji_neo2_rc_core_test"
gcc -O2 -Wall -Wextra -I. -o "$OUT" test_rc_core.c rc_core.c rc_profile.c -lm
"$OUT"
