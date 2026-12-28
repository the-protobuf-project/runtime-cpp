#!/usr/bin/env bash
# Runs the whole test tree twice, one after the other: the plain build (bazelisk test //...) and the encrypted one (the same with --//link:security=true), and prints one line
# for each: "PASS: plain suite" or "FAIL: plain suite (log: FILE)", then the same for "encrypted suite". The exit status is 1 when either failed. The encrypted suite
# needs the Mbed TLS folder in user.bazelrc (TPP_MBEDTLS_DIR, link/tests/security/provider/README.md); without it its security tests are replaced by one that says SKIPPED, which
# tools/check_mbedtls.sh turns into a failure of its own.
# Usage: tools/check_both.sh [BAZEL TEST OPTIONS...]   e.g. --config=hermetic or --test_env=TPP_INTEROP_KOTLIN=skip (they go to both runs). BAZEL names the command (default bazelisk).
# Both suites run to the end (--keep_going); the log of each is a file in TMPDIR, kept when the suite failed.
set -u

root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
cd "$root" || exit 1
status=0

# suite NAME [BAZEL OPTIONS...]: bazelisk test of the whole tree with those options.
suite() {
  local name=$1 log
  shift
  log=$(mktemp "${TMPDIR:-/tmp}/check_both.XXXXXX")
  if "${BAZEL:-bazelisk}" test --keep_going "$@" //... > "$log" 2>&1; then
    echo "PASS: $name suite"
    rm -f "$log"
  else
    echo "FAIL: $name suite (log: $log)"
    status=1
  fi
}

suite plain "$@"
suite encrypted --//link:security=true "$@"
exit "$status"
