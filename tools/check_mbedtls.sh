#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Fails when the tests that need Mbed TLS would be skipped: without TPP_MBEDTLS_DIR (link/tests/security/defs.bzl) the package link/tests/security holds only
# skipped_test, and a run of the encrypted tree would go green without running the handshake, the SEALED packet and the vectors against a library.
# How: it asks Bazel, with the flags of .bazelrc and user.bazelrc, which targets the package has. A query only loads the package (the repository @mbedtls is the folder's
# symlinks): no compile, no toolchain, no download. The real tests are selected when noise_test is there and skipped_test is not.
# With --expect-skipped it is the other way round, for the job that has no provider: it passes only when skipped_test is there and noise_test is not.
# Usage: check_mbedtls.sh [--expect-skipped] [BAZEL OPTIONS...]   e.g. --repo_env=TPP_MBEDTLS_DIR= (empty: the script must fail). BAZEL names the command (default bazelisk).
set -euo pipefail

root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
cd "$root/link" # the Bazel workspace of link (tpp_runtime_cc.link), whose package this is

expect_skipped=0
if [ "${1:-}" = --expect-skipped ]; then
  expect_skipped=1
  shift
fi

err=$(mktemp)
trap 'rm -f "$err"' EXIT
if ! labels=$("${BAZEL:-bazelisk}" query "$@" '//tests/security:all' --output=label 2> "$err"); then
  cat "$err"
  echo "FAIL: bazel could not load //tests/security (a TPP_MBEDTLS_DIR that is not an Mbed TLS 3.6 folder fails there)"
  exit 1
fi

skipped=0
grep -qx '//tests/security:skipped_test' <<< "$labels" && skipped=1
real=0
grep -qx '//tests/security:noise_test' <<< "$labels" && real=1
if [ "$expect_skipped" = 1 ]; then
  if [ "$skipped" = 1 ] && [ "$real" = 0 ]; then
    echo "PASS: the security tests are replaced by skipped_test (no Mbed TLS folder is given), as this run expects"
    exit 0
  fi
  echo "FAIL: this run expects no Mbed TLS folder, and the security tests are selected: remove TPP_MBEDTLS_DIR from user.bazelrc and the environment."
  exit 1
fi
if [ "$skipped" = 1 ] || [ "$real" = 0 ]; then
  echo "FAIL: the security tests are skipped: no Mbed TLS folder is given."
  echo "Put common --repo_env=TPP_MBEDTLS_DIR=/path/to/mbedtls in user.bazelrc (Mbed TLS 3.6, Apache-2.0 or GPL-2.0-or-later, used under Apache-2.0; CI checks it out beside this repository)."
  exit 1
fi
echo "PASS: the security tests are selected (noise_test is there, skipped_test is not)"
