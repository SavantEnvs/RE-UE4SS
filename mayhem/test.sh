#!/usr/bin/env bash
#
# mayhem/test.sh — run the known-answer self-test (built by mayhem/build.sh with normal flags) over the
# RE-UE4SS libraries the fuzz targets cover: IniParser, JSON and Helpers/String. Upstream ships no tests
# for them. Each check asserts a parsed/converted VALUE, so a no-op binary fails.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"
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

EXPECTED=36   # number of checks in mayhem/selftest/selftest.cpp
if [ ! -x "$SRC/ue4ss_selftest" ]; then
  echo "ue4ss_selftest missing — mayhem/build.sh did not build it" >&2
  emit_ctrf "ue4ss-selftest" 0 "$EXPECTED"
  exit 1
fi

out="$("$SRC/ue4ss_selftest" 2>&1)"; rc=$?
printf '%s\n' "$out"
passed=$(grep -c '^PASS ' <<<"$out")
failed=$(grep -c '^FAIL ' <<<"$out")
# A check that never reported (crash, early exit, no-op binary) counts as failed.
missing=$(( EXPECTED - passed - failed ))
[ "$missing" -gt 0 ] && failed=$(( failed + missing ))
grep -q "^SUMMARY passed=$passed failed=0\$" <<<"$out" || { [ "$failed" -gt 0 ] || failed=1; }
[ "$rc" -eq 0 ] || { [ "$failed" -gt 0 ] || failed=1; }
emit_ctrf "ue4ss-selftest" "$passed" "$failed"
