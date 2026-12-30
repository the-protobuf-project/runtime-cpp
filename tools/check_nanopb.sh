#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Fails when the tests that need nanopb would be skipped: without TPP_NANOPB_DIR (link/adapters/nanopb/nanopb.bzl) the adapter's package holds
# only skipped_test, and CI would go green without running the adapter, the starter's codecs and their tests.
# How: it asks Bazel, with the flags of .bazelrc and user.bazelrc, which targets the package link/adapters/nanopb has. A query only loads the
# package (the repository @nanopb is the folder's symlinks): no compile, no toolchain, no download. The real tests are selected when c_test is
# there and skipped_test is not; a folder that is not nanopb 0.4 makes the query itself fail, and so does this script.
# Usage: check_nanopb.sh [BAZEL OPTIONS...]   e.g. --repo_env=TPP_NANOPB_DIR= (empty: the script must fail). BAZEL names the command (default bazelisk).
set -euo pipefail

root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
cd "$root/link" # the Bazel workspace of link (tpp_runtime_cc.link), whose package this is

err=$(mktemp)
trap 'rm -f "$err"' EXIT
if ! labels=$("${BAZEL:-bazelisk}" query "$@" '//adapters/nanopb:all' --output=label 2> "$err"); then
  cat "$err"
  echo "FAIL: bazel could not load //adapters/nanopb (a TPP_NANOPB_DIR that is not nanopb 0.4 fails there)"
  exit 1
fi

if grep -qx '//adapters/nanopb:skipped_test' <<< "$labels" || ! grep -qx '//adapters/nanopb:c_test' <<< "$labels"; then
  echo "FAIL: the nanopb tests are skipped: no nanopb folder is given."
  echo "Put common --repo_env=TPP_NANOPB_DIR=/path/to/nanopb in user.bazelrc (nanopb/nanopb 0.4.9.3, zlib licence; CI checks it out beside this repository)."
  exit 1
fi
echo "PASS: the nanopb tests are selected (c_test is there, skipped_test is not)"
