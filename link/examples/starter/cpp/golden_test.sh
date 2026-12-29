#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Fails when a copy of a generated file in this folder differs from the golden file of the plugin in the link checkout next to this repository.
# Usage: golden_test.sh CASE FILE...   (FILE: the copies, as golden/CASE/PATH.golden; the file to compare with is link/plugin/tests/cases/CASE/golden/PATH).
# Without that checkout the test prints a note and passes: the copies are then compared with nothing. The checkout is no input of Bazel, so the test is tagged
# external and runs every time. The same test as ../golden_test.sh, one folder deeper.
set -u
case_name=$1
shift
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
golden=$(cd "$here/../../../../../link/plugin/tests/cases/$case_name/golden" 2> /dev/null && pwd)
if [ -z "$golden" ]; then
  echo "NOTE: no golden files of $case_name in the link checkout next to this repository: the copies were compared with nothing"
  exit 0
fi
status=0
for copy in "$@"; do
  path=${copy#*/golden/$case_name/}
  path=${path%.golden}
  if ! cmp -s "$copy" "$golden/$path"; then
    echo "TEST FAILED: $path differs from the golden file of the case $case_name in the link checkout; copy it again:"
    echo "  cp $golden/$path $here/golden/$case_name/$path.golden"
    status=1
  fi
done
[ $status -eq 0 ] && echo "TEST OK: $# copies equal the golden files of $case_name"
exit $status
