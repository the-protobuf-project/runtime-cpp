#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# One test of the orchestrator against two protected C peers (the README of this folder, "Protected peers").
# Usage: run_sec.sh pass|fail A B INTEROP PEER [interop options...]
#   A and B: the protection of peer A and peer B: key (the test key below, key_id 7), wrong (the same key with one bit flipped) or off (no --key).
#   pass: the run must succeed. fail: the run must fail the way a failed check does (exit 1, a FAIL line and the replay command).
set -u
expect=$1
a=$2
b=$3
interop=$4
peer=$5
shift 5
# A fixed test key, no secret: it protects nothing outside these tests.
key=000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f
cmd() {
  case $1 in
    key) echo "$peer --key $key --key-id 7" ;;
    wrong) echo "$peer --key $key --key-id 7 --wrong-key" ;;
    off) echo "$peer" ;;
    *) echo "TEST FAILED: unknown protection $1" >&2; exit 1 ;;
  esac
}
out=$("$interop" --a "$(cmd "$a")" --b "$(cmd "$b")" "$@" 2>&1)
rc=$?
echo "$out"
if [ "$expect" = pass ]; then
  [ "$rc" -eq 0 ] || { echo "TEST FAILED: interop exited with $rc"; exit 1; }
  echo "$out" | grep -q '^all checks passed' || { echo "TEST FAILED: no 'all checks passed'"; exit 1; }
else
  [ "$rc" -eq 1 ] || { echo "TEST FAILED: expected exit 1 (a failed check), got $rc"; exit 1; }
  echo "$out" | grep -q '^FAIL seed' || { echo "TEST FAILED: no FAIL line"; exit 1; }
fi
echo "TEST OK"
