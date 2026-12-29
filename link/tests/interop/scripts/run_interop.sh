#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# One test of the interop orchestrator against two C peers.
# Usage: run_interop.sh pass|fail FAULT INTEROP PEER [interop options...]
#   pass: the run must succeed. fail: the run must fail the way a failed check does (exit 1, a FAIL line and the replay command);
#   FAULT is "none" or the fault (dup-delivery, drop-done) that peer B is started with.
set -u
expect=$1
fault=$2
interop=$3
peer=$4
shift 4
b="$peer"
[ "$fault" != none ] && b="$peer --fault $fault"
out=$("$interop" --a "$peer" --b "$b" "$@" 2>&1)
rc=$?
echo "$out"
if [ "$expect" = pass ]; then
  [ "$rc" -eq 0 ] || { echo "TEST FAILED: interop exited with $rc"; exit 1; }
  echo "$out" | grep -q '^all checks passed' || { echo "TEST FAILED: no 'all checks passed'"; exit 1; }
else
  [ "$rc" -eq 1 ] || { echo "TEST FAILED: expected exit 1 (a failed check), got $rc"; exit 1; }
  echo "$out" | grep -q '^FAIL seed' || { echo "TEST FAILED: no FAIL line"; exit 1; }
  echo "$out" | grep -q '^replay (lockstep' || { echo "TEST FAILED: no replay command"; exit 1; }
fi
echo "TEST OK"
