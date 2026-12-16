#!/usr/bin/env bash
# mayhem/test.sh — run upstream's suite (tests/run.sh) and termbox2's known-answer selftest, both built
# by mayhem/build.sh, and report one CTRF summary.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SRC:=/mayhem}"
cd "$SRC"

emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

export LC_ALL=en_US.UTF-8 LANG=en_US.UTF-8 LANGUAGE=en_US.UTF-8   # as upstream's tests/Dockerfile
passed=0; failed=0; skipped=0

# 1. Upstream's suite: tests/run.sh (`make test_local`) runs every tests/test_*/test.php through PHP FFI
#    against libtermbox2.so inside xterm on Xvfb and diffs the screen with expected.ansi. Each test prints
#    `<name>: OK|ERR|SKIP`; a test that never reports one counts as failed.
UP_EXPECTED=$(find tests -type f -wholename 'tests/test_*/test.php' | wc -l)
for f in libtermbox2.so termbox2.ffi.h termbox2.ffi.macro; do
  if [ ! -e "$f" ]; then
    echo "test.sh: $f missing — run mayhem/build.sh first" >&2
    emit_ctrf "termbox2-run.sh+selftest" 0 $(( UP_EXPECTED + 30 )); exit 1
  fi
done
uplog=$(timeout 900 ./tests/run.sh 2>&1); uprc=$?
printf '%s\n' "$uplog"
upclean=$(printf '%s\n' "$uplog" | sed 's/\x1b\[[0-9;]*m//g')
up_ok=$(printf '%s\n' "$upclean" | grep -cE '^test_[A-Za-z0-9_]+: OK$')
up_err=$(printf '%s\n' "$upclean" | grep -cE '^test_[A-Za-z0-9_]+: ERR$')
up_skip=$(printf '%s\n' "$upclean" | grep -cE '^test_[A-Za-z0-9_]+: SKIP$')
up_missing=$(( UP_EXPECTED - up_ok - up_err - up_skip ))
[ "$up_missing" -gt 0 ] && up_err=$(( up_err + up_missing ))
[ "$uprc" -eq 0 ] || [ "$up_err" -gt 0 ] || up_err=1
echo "tests/run.sh: ok=$up_ok err=$up_err skip=$up_skip (expected $UP_EXPECTED)"
passed=$(( passed + up_ok )); failed=$(( failed + up_err )); skipped=$(( skipped + up_skip ))

# 2. mayhem/selftest.c: known-answer checks on decoded events, cells and the bytes tb_present writes.
EXPECTED=30
BIN="$SRC/mayhem/out/tb_selftest"
if [ ! -x "$BIN" ]; then
  echo "test.sh: $BIN missing — run mayhem/build.sh first" >&2
  emit_ctrf "termbox2-run.sh+selftest" "$passed" $(( failed + EXPECTED )) "$skipped"; exit 1
fi
log=$("$BIN" 2>&1); rc=$?
printf '%s\n' "$log"
st_ok=$(printf '%s\n' "$log" | grep -c '^ok - ')
st_fail=$(printf '%s\n' "$log" | grep -c '^not ok - ')
# Checks that never reported (crash, early exit, a no-op binary) count as failures.
missing=$(( EXPECTED - st_ok - st_fail ))
[ "$missing" -gt 0 ] && st_fail=$(( st_fail + missing ))
printf '%s\n' "$log" | grep -q "^SUMMARY passed=$st_ok failed=0$" || [ "$st_fail" -gt 0 ] || st_fail=1
[ "$rc" -eq 0 ] || [ "$st_fail" -gt 0 ] || st_fail=1
passed=$(( passed + st_ok )); failed=$(( failed + st_fail ))
emit_ctrf "termbox2-run.sh+selftest" "$passed" "$failed" "$skipped"
