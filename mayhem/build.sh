#!/usr/bin/env bash
# mayhem/build.sh — build termbox2's fuzz harnesses and the functional selftest.
# termbox2 is a single header (termbox2.h); each harness compiles the implementation into its own
# TU (TB_IMPL), so the library code is built with $SANITIZER_FLAGS together with the harness.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
cd "$SRC"

OUT="$SRC/mayhem/out"
mkdir -p "$OUT"

# LeakSanitizer off at build time (leaks are not the bug class fuzzed here).
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$OUT/lsan_off.o"

for h in fuzz_input fuzz_terminfo fuzz_render; do
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS -O1 $LIB_FUZZING_ENGINE -I"$SRC" \
      "mayhem/harnesses/$h.c" "$OUT/lsan_off.o" -lutil -o "$SRC/$h"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS -O1 -I"$SRC" "$STANDALONE_FUZZ_MAIN" \
      "mayhem/harnesses/$h.c" "$OUT/lsan_off.o" -lutil -o "$SRC/$h-standalone"
done

# Functional selftest (test.sh runs it): normal flags, no sanitizers.
$CC -O2 $COVERAGE_FLAGS -I"$SRC" mayhem/selftest.c -lutil -o "$OUT/tb_selftest"

# Upstream's functional suite (tests/run.sh, run by test.sh): libtermbox2.so and the FFI header/macro
# files its PHP tests load, built by upstream's own Makefile with its normal flags (no sanitizers).
make -j"$MAYHEM_JOBS" CC="$CC${COVERAGE_FLAGS:+ $COVERAGE_FLAGS}" \
    libtermbox2.so termbox2.ffi.h termbox2.ffi.macro
