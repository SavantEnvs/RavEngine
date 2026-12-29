#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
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

# Known-answer suite: mayhem/build.sh builds build/selftest/selftest (normal flags), which parses fixed
# DDS / BMP / EXR-header / JSON inputs with the vendored parsers and prints what it found. Each line is
# compared with mayhem/selftest.expected; the program exiting 0 or printing nothing does not pass.
RUNNER="$SRC/build/selftest/selftest"
[ -x "$RUNNER" ] || { echo "missing $RUNNER (build.sh should have built it)" >&2; emit_ctrf "selftest" 0 1 0; exit 1; }
actual=$("$RUNNER" 2>&1) || true
passed=0; failed=0
while IFS= read -r want; do
  if printf '%s\n' "$actual" | grep -qxF -- "$want"; then passed=$((passed+1)); else failed=$((failed+1)); echo "MISSING: $want" >&2; fi
done < "$SRC/mayhem/selftest.expected"
# The rve* harnesses fuzz a copy of the engine's loaders: each function body must equal src/*.cpp (pinned commit).
vout=$(python3 "$SRC/mayhem/check_verbatim.py" "$SRC" 2>&1) || true
printf '%s\n' "$vout"
for fn in DeserializeMeshFromMemory DeserializeSkeleton ReadBytesFromMem ReadNFromMem DeserializeJointAnimation; do
  if printf '%s\n' "$vout" | grep -qx "verbatim $fn ok"; then passed=$((passed+1)); else failed=$((failed+1)); echo "NOT VERBATIM: $fn" >&2; fi
done
emit_ctrf "selftest" "$passed" "$failed" 0
