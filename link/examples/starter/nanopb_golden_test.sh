#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Fails when a copy of a file that nanopb's generator writes (golden/starter_nanopb/PATH.golden) differs from the golden file of the nanopb adapter of this repository
# (link/adapters/nanopb/tests/golden/starter/PATH.golden), or when the copy of the options file differs from the golden file of the plugin in the link checkout next to this
# repository (link/plugin/tests/cases/starter_nanopb/golden/PATH). The adapter's files are checked against a fresh nanopb run by its tests/regen.sh; regen_nanopb.sh of this
# folder does the same for the copies here, with a nanopb folder.
# Usage: nanopb_golden_test.sh COPY...      (the copies, as golden/starter_nanopb/PATH.golden; the options file is the one named thermo.options.golden)
# The two files to compare with are no inputs of Bazel (the test finds them from the real place of this script), so the test is tagged external and runs every time. Without the
# link checkout the options copy is compared with nothing (a note, no failure); without the adapter's files the test fails.
set -u
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
adapter="$here/../../adapters/nanopb/tests/golden/starter"
plugin=$(cd "$here/../../../../link/plugin/tests/cases/starter_nanopb/golden" 2> /dev/null && pwd)
status=0
for copy in "$@"; do
  path=${copy#*/golden/starter_nanopb/}
  path=${path%.golden}
  if [ "${path##*.}" = options ]; then
    if [ -z "$plugin" ]; then
      echo "NOTE: no golden files of starter_nanopb in the link checkout next to this repository: $path was compared with nothing"
      continue
    fi
    ref="$plugin/$path"
  else
    ref="$adapter/$path.golden"
  fi
  if ! cmp -s "$copy" "$ref"; then
    echo "TEST FAILED: $path differs from $ref; copy it again:"
    echo "  cp $ref $here/golden/starter_nanopb/$path.golden"
    status=1
  fi
done
[ $status -eq 0 ] && echo "TEST OK: $# copies equal the golden files of the nanopb adapter and of the plugin"
exit $status
