#!/usr/bin/env bash
# The check of run_cross.sh that the Go peer binary is not older than its sources, on temporary folders (never the real checkout next to this
# repository): a fresh binary, a stale one in each package it is built from, go.mod, the false alarms (a test file, a package it is not built from),
# a missing one, the switch TPP_INTEROP_GO=skip, the variable unset, a binary with no sources to compare with, and the sources named by TPP_GO_SOURCES.
# Usage: run_cross_go_test.sh RUN_CROSS_SH
set -u
cross=$(realpath "$1")
tmp=$(mktemp -d "${TEST_TMPDIR:-/tmp}/cross_go.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

fail() { echo "TEST FAILED: $*"; echo "--- output:"; echo "$out"; exit 1; }

# A fake orchestrator that reports success: the Go peer is never started.
printf '#!/bin/sh\necho "all checks passed"\n' > "$tmp/interop"
chmod +x "$tmp/interop"

src="$tmp/runtime-go/link" # the Go module folder the peer is built from
bin="$src/linkpeer"
inputs="go.mod go.sum cmd/linkpeer/main.go internal/peer/peer.go core/core.go wire/wire.go can/can.go can/isotp/isotp.go"
# Not inputs of the binary: a test file, a package the peer does not import (the program layer and the transports), a file in a subfolder of an input.
not_input="core/core_test.go link.go transport/transport.go udp/udp.go internal/vec/vec.go core/testdata/gen.go"
mkdir -p "$src"
for f in $inputs $not_input; do
  mkdir -p "$(dirname "$src/$f")"
  echo x > "$src/$f"
  touch -t 202001010000 "$src/$f"
done
echo bin > "$bin"
chmod +x "$bin"
touch -t 202001020000 "$bin"
for f in $not_input; do touch -t 202101010000 "$src/$f"; done
printf '#!/bin/sh\nexit 0\n' > "$tmp/c_peer"
chmod +x "$tmp/c_peer"

# cross [VAR=value...]: run_cross.sh as the test of a pairing of the Go peer (A) and the C peer (B); out and rc are the result.
cross() {
  out=$(env -u TPP_GO_SOURCES TPP_INTEROP_GO="$bin" "$@" "$cross" pass g c "$tmp/interop" "$tmp/c_peer" 2>&1)
  rc=$?
}

cross
[ "$rc" -eq 0 ] || fail "a fresh binary: exit $rc"
echo "$out" | grep -q '^TEST OK' || fail "a fresh binary did not end with TEST OK"
echo "$out" | grep -q 'older than' && fail "a fresh binary was called older (a file that is no input of the binary was newer)"
echo "$out" | grep -q 'freshness' && fail "a fresh binary: the freshness was not checked, though go.mod is above it"

# Every input counts: a newer file of each, one at a time, fails and is named; the binary is fresh again after.
for f in $inputs; do
  touch -t 202001030000 "$src/$f"
  cross
  [ "$rc" -eq 1 ] || fail "a newer $f: exit $rc, not 1"
  [ "$(echo "$out" | grep -c 'TEST FAILED')" -eq 1 ] || fail "a newer $f: not one message"
  echo "$out" | grep 'TEST FAILED' | grep -q "$src/$f" || fail "$f is not named"
  echo "$out" | grep 'TEST FAILED' | grep -q "go build -o $bin ./cmd/linkpeer" || fail "$f: the go build command is not named"
  echo "$out" | grep -q 'TEST OK' && fail "a stale binary ended with TEST OK"
  touch -t 202001010000 "$src/$f"
done

# Stale: two sources are newer, the newest is named; a build (a newer binary) clears it.
touch -t 202001030000 "$src/core/core.go"
touch -t 202001040000 "$src/internal/peer/peer.go"
cross
echo "$out" | grep 'TEST FAILED' | grep -q "$src/internal/peer/peer.go" || fail "the newest source is not named"
touch "$bin"
cross
[ "$rc" -eq 0 ] || fail "a rebuilt binary: exit $rc"
touch -t 202001010000 "$src/core/core.go" "$src/internal/peer/peer.go"
touch -t 202001020000 "$bin"

# The switch: skipped, a missing or stale binary included, and it counts for nothing.
touch -t 202001030000 "$src/core/core.go"
cross TPP_INTEROP_GO=skip
[ "$rc" -eq 0 ] || fail "skip: exit $rc"
echo "$out" | grep -q '^SKIPPED' || fail "skip did not say SKIPPED"
echo "$out" | grep -q 'TEST OK' && fail "skip ended with TEST OK"
touch -t 202001010000 "$src/core/core.go"

# The variable unset (or empty): one SKIPPED line, exit 0, nothing run, whether or not a binary exists next to the sources.
out=$(env -u TPP_INTEROP_GO -u TPP_GO_SOURCES "$cross" pass g c "$tmp/interop" "$tmp/c_peer" 2>&1); rc=$?
[ "$rc" -eq 0 ] || fail "unset: exit $rc"
[ "$(echo "$out" | grep -c '^SKIPPED')" -eq 1 ] || fail "unset: not one SKIPPED line"
echo "$out" | grep -q 'TEST OK\|TEST FAILED' && fail "unset: ran or failed"

# Missing: one message with the build command.
mv "$bin" "$bin.moved"
cross
[ "$rc" -eq 1 ] || fail "a missing binary: exit $rc, not 1"
echo "$out" | grep 'TEST FAILED' | grep -q "go build -o $bin ./cmd/linkpeer" || fail "missing: the go build command is not named"
mv "$bin.moved" "$bin"

# A binary from elsewhere and no sources: runs, and says once that freshness was not checked.
mkdir -p "$tmp/elsewhere"
cp "$bin" "$tmp/elsewhere/linkpeer"
touch -t 202001020000 "$tmp/elsewhere/linkpeer"
out=$(env -u TPP_GO_SOURCES TPP_INTEROP_GO="$tmp/elsewhere/linkpeer" "$cross" pass g c "$tmp/interop" "$tmp/c_peer" 2>&1); rc=$?
[ "$rc" -eq 0 ] || fail "no sources: exit $rc"
[ "$(echo "$out" | grep -c 'freshness')" -eq 1 ] || fail "no sources: not one line about freshness"
# ... unless TPP_GO_SOURCES names them (the binary is older than a source there), and set but empty means none.
touch -t 202001030000 "$src/core/core.go"
out=$(env TPP_INTEROP_GO="$tmp/elsewhere/linkpeer" TPP_GO_SOURCES="$src" "$cross" pass g c "$tmp/interop" "$tmp/c_peer" 2>&1); rc=$?
[ "$rc" -eq 1 ] || fail "TPP_GO_SOURCES: exit $rc, not 1"
echo "$out" | grep 'TEST FAILED' | grep -q "$src/core/core.go" || fail "TPP_GO_SOURCES: the source is not named"
out=$(env TPP_INTEROP_GO="$bin" TPP_GO_SOURCES= "$cross" pass g c "$tmp/interop" "$tmp/c_peer" 2>&1); rc=$?
[ "$rc" -eq 0 ] || fail "TPP_GO_SOURCES set empty: exit $rc"
echo "$out" | grep -q 'freshness' || fail "TPP_GO_SOURCES set empty: no note about freshness"

echo "TEST OK"
