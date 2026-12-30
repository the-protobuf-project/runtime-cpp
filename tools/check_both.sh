#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Runs the whole test tree twice, one after the other: the plain build (bazelisk test //...) and the encrypted one (the same with --//link:security=true), and prints one line
# for each: "PASS: plain suite" or "FAIL: plain suite (log: FILE)", then the same for "encrypted suite". The exit status is 1 when either failed. The encrypted suite
# needs the Mbed TLS folder in user.bazelrc (TPP_MBEDTLS_DIR, link/tests/security/provider/README.md); without it its security tests are replaced by one that says SKIPPED, which
# tools/check_mbedtls.sh turns into a failure of its own.
# Each line ends with the counts of Bazel's summary: passed, skipped and failed. A test that needs a program from outside this repository (a Go or Rust peer, a broker, the Kotlin jars) is
# SKIPPED while its flag of //link/bazel/external is empty (link/bazel/external/README.md): the counts show how many tests did not run. Give the flags in user.bazelrc, or here
# (e.g. --//link/bazel/external:go_peer=PATH): the options go to both runs.
# Usage: tools/check_both.sh [BAZEL TEST OPTIONS...]   e.g. --config=hermetic or --//link/bazel/external:go_peer=PATH. BAZEL names the command (default bazelisk).
# Both suites run to the end (--keep_going); the log of each is a file in TMPDIR, kept when the suite failed.
set -u

root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
cd "$root" || exit 1
status=0

# counts LOG: "N passed, N skipped, N failed" from the last lines of the summary of bazelisk test ("Executed 5 out of 9 tests: 6 tests pass, 1 fails locally, and 2 were skipped.").
counts() {
  local line pass skip fail
  line=$(grep -E '^(Executed [0-9]+ out of [0-9]+ tests?:|All [0-9]+ tests? pass)' "$1" | tail -n 1)
  pass=$(sed -nE 's/.*[^0-9]([0-9]+) tests? pass.*/\1/p;s/^All ([0-9]+) tests? pass.*/\1/p' <<< "$line" | head -n 1)
  skip=$(sed -nE 's/.* ([0-9]+) (was|were) skipped.*/\1/p' <<< "$line")
  fail=$(sed -nE 's/.* ([0-9]+) (fails?|failed) .*/\1/p' <<< "$line")
  echo "$(( ${pass:-0} )) passed, $(( ${skip:-0} )) skipped, $(( ${fail:-0} )) failed"
}

# suite NAME [BAZEL OPTIONS...]: bazelisk test of the whole tree with those options.
suite() {
  local name=$1 log
  shift
  log=$(mktemp "${TMPDIR:-/tmp}/check_both.XXXXXX")
  if "${BAZEL:-bazelisk}" test --keep_going "$@" //... > "$log" 2>&1; then
    echo "PASS: $name suite ($(counts "$log"))"
    rm -f "$log"
  else
    echo "FAIL: $name suite ($(counts "$log"); log: $log)"
    status=1
  fi
}

suite plain "$@"
suite encrypted --//link:security=true "$@"
exit "$status"
