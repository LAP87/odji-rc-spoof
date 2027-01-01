#!/bin/sh
# Host tests for FPV RC3 Spoofer core + target profiles (x86-64, no device).
set -eu
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/odji_fpv_rc3_core_test"
gcc -O2 -Wall -Wextra -I. -o "$OUT" test_rc_core.c rc_core.c rc_profile.c -lm
"$OUT"
OUT="${TMPDIR:-/tmp}/odji_fpv_rc3_target_test"
gcc -O2 -Wall -Wextra -I. -o "$OUT" test_rc_target.c rc_core.c rc_profile.c rc_target.c -lm
"$OUT"
