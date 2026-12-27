#!/usr/bin/env bash
# The check of run_cross.sh that the Rust peer binary is not older than its sources, on temporary folders (never the real checkout next to this
# repository): a fresh binary, a stale one in each folder it is built from, Cargo.toml and Cargo.lock, the false alarms (a test file, a module it is not
# built from), a missing one, the switch TPP_INTEROP_RUST=skip, the variable unset, a binary with no sources to compare with, and the sources named by TPP_RUST_SOURCES.
# Usage: run_cross_go_test.sh RUN_CROSS_SH
set -u
cross=$(realpath "$1")
tmp=$(mktemp -d "${TEST_TMPDIR:-/tmp}/cross_rust.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

fail() { echo "TEST FAILED: $*"; echo "--- output:"; echo "$out"; exit 1; }

# A fake orchestrator that reports success: the Rust peer is never started.
printf '#!/bin/sh\necho "all checks passed"\n' > "$tmp/interop"
chmod +x "$tmp/interop"

src="$tmp/runtime-rs" # the Cargo workspace folder the peer is built from
bin="$src/target/debug/linkpeer"
inputs="Cargo.toml Cargo.lock link/Cargo.toml link/src/bin/linkpeer/main.rs link/src/core/engine.rs link/src/wire/mod.rs link/src/lib.rs link/src/error.rs"
# Not inputs of the binary: a test file, a module the peer does not import (the program layer and the transports), another binary, a file in a subfolder of an input.
not_input="link/src/core/engine_test.rs link/src/core/cases_tests.rs link/src/program/mod.rs link/src/udp/mod.rs link/src/memory/wire.rs link/src/bin/other/main.rs link/src/core/sub/gen.rs link/tests/core_pair.rs"
mkdir -p "$src" "$(dirname "$bin")"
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

# cross [VAR=value...]: run_cross.sh as the test of a pairing of the Rust peer (A) and the C peer (B); out and rc are the result.
cross() {
  out=$(env -u TPP_RUST_SOURCES TPP_INTEROP_RUST="$bin" "$@" "$cross" pass r c "$tmp/interop" "$tmp/c_peer" 2>&1)
  rc=$?
}

cross
[ "$rc" -eq 0 ] || fail "a fresh binary: exit $rc"
echo "$out" | grep -q '^TEST OK' || fail "a fresh binary did not end with TEST OK"
echo "$out" | grep -q 'older than' && fail "a fresh binary was called older (a file that is no input of the binary was newer)"
echo "$out" | grep -q 'freshness' && fail "a fresh binary: the freshness was not checked, though Cargo.toml is above it"

# Every input counts: a newer file of each, one at a time, fails and is named; the binary is fresh again after.
for f in $inputs; do
  touch -t 202001030000 "$src/$f"
  cross
  [ "$rc" -eq 1 ] || fail "a newer $f: exit $rc, not 1"
  [ "$(echo "$out" | grep -c 'TEST FAILED')" -eq 1 ] || fail "a newer $f: not one message"
  echo "$out" | grep 'TEST FAILED' | grep -q "$src/$f" || fail "$f is not named"
  echo "$out" | grep 'TEST FAILED' | grep -q "cargo build --offline -p tpp-link --all-features --bin linkpeer" || fail "$f: the cargo build command is not named"
  echo "$out" | grep -q 'TEST OK' && fail "a stale binary ended with TEST OK"
  touch -t 202001010000 "$src/$f"
done

# Stale: two sources are newer, the newest is named; a build (a newer binary) clears it.
touch -t 202001030000 "$src/link/src/core/engine.rs"
touch -t 202001040000 "$src/link/src/bin/linkpeer/main.rs"
cross
echo "$out" | grep 'TEST FAILED' | grep -q "$src/link/src/bin/linkpeer/main.rs" || fail "the newest source is not named"
touch "$bin"
cross
[ "$rc" -eq 0 ] || fail "a rebuilt binary: exit $rc"
touch -t 202001010000 "$src/link/src/core/engine.rs" "$src/link/src/bin/linkpeer/main.rs"
touch -t 202001020000 "$bin"

# The switch: skipped, a missing or stale binary included, and it counts for nothing.
touch -t 202001030000 "$src/link/src/core/engine.rs"
cross TPP_INTEROP_RUST=skip
[ "$rc" -eq 0 ] || fail "skip: exit $rc"
echo "$out" | grep -q '^SKIPPED' || fail "skip did not say SKIPPED"
echo "$out" | grep -q 'TEST OK' && fail "skip ended with TEST OK"
touch -t 202001010000 "$src/link/src/core/engine.rs"

# The variable unset (or empty): one SKIPPED line, exit 0, nothing run, whether or not a binary exists next to the sources.
out=$(env -u TPP_INTEROP_RUST -u TPP_RUST_SOURCES "$cross" pass r c "$tmp/interop" "$tmp/c_peer" 2>&1); rc=$?
[ "$rc" -eq 0 ] || fail "unset: exit $rc"
[ "$(echo "$out" | grep -c '^SKIPPED')" -eq 1 ] || fail "unset: not one SKIPPED line"
echo "$out" | grep -q 'TEST OK\|TEST FAILED' && fail "unset: ran or failed"

# Missing: one message with the build command.
mv "$bin" "$bin.moved"
cross
[ "$rc" -eq 1 ] || fail "a missing binary: exit $rc, not 1"
echo "$out" | grep 'TEST FAILED' | grep -q "cargo build --offline -p tpp-link --all-features --bin linkpeer" || fail "missing: the cargo build command is not named"
mv "$bin.moved" "$bin"

# A binary from elsewhere and no sources: runs, and says once that freshness was not checked.
mkdir -p "$tmp/elsewhere"
cp "$bin" "$tmp/elsewhere/linkpeer"
touch -t 202001020000 "$tmp/elsewhere/linkpeer"
out=$(env -u TPP_RUST_SOURCES TPP_INTEROP_RUST="$tmp/elsewhere/linkpeer" "$cross" pass r c "$tmp/interop" "$tmp/c_peer" 2>&1); rc=$?
[ "$rc" -eq 0 ] || fail "no sources: exit $rc"
[ "$(echo "$out" | grep -c 'freshness')" -eq 1 ] || fail "no sources: not one line about freshness"
# ... unless TPP_RUST_SOURCES names them (the binary is older than a source there), and set but empty means none.
touch -t 202001030000 "$src/link/src/core/engine.rs"
out=$(env TPP_INTEROP_RUST="$tmp/elsewhere/linkpeer" TPP_RUST_SOURCES="$src" "$cross" pass r c "$tmp/interop" "$tmp/c_peer" 2>&1); rc=$?
[ "$rc" -eq 1 ] || fail "TPP_RUST_SOURCES: exit $rc, not 1"
echo "$out" | grep 'TEST FAILED' | grep -q "$src/link/src/core/engine.rs" || fail "TPP_RUST_SOURCES: the source is not named"
out=$(env TPP_INTEROP_RUST="$bin" TPP_RUST_SOURCES= "$cross" pass r c "$tmp/interop" "$tmp/c_peer" 2>&1); rc=$?
[ "$rc" -eq 0 ] || fail "TPP_RUST_SOURCES set empty: exit $rc"
echo "$out" | grep -q 'freshness' || fail "TPP_RUST_SOURCES set empty: no note about freshness"

echo "TEST OK"
