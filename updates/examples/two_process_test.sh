#!/usr/bin/env bash
# The two programs against each other over UDP on 127.0.0.1, with the FAKE platform (README.md): a whole update with the host killed in the middle and started again (it resumes at the
# offset the device reports), the device that restarts into the trial (a loop in this script starts it again when it exits with 75, as a supervisor would), the confirm; then a second
# update that the host reverts, and a last start of the device to read what it runs.
# Usage: two_process_test.sh DEVICE HOST SIGN
set -u
device_bin=$(realpath "$1") host_bin=$(realpath "$2") sign_bin=$(realpath "$3")
work=$(mktemp -d "${TMPDIR:-/tmp}/updates-two.XXXXXX")
trap 'touch "$work/stop"; pkill -f "$device_bin --port" 2>/dev/null; rm -rf "$work"' EXIT
port_d=$((20000 + $$ % 20000)) port_h=$((port_d + 1))
fail() { echo "FAIL: $*"; for f in "$work"/*.log; do echo "--- $f"; tail -n 12 "$f"; done; exit 1; }
wait_for() { for _ in $(seq 1 "$3"); do grep -q -E "$2" "$1" 2>/dev/null && return 0; sleep 0.02; done; return 1; }
device_args=(--port "$port_d" --peer "$port_h" --image-slot-size 524288 --state "$work/state")
host_args=(--port "$port_h" --device "$port_d")

"$sign_bin" image "$work/img1" 400000 1 && "$sign_bin" manifest "$work/img1" "$work/m1" 1.0.0.2 3 || fail "the signing tool"
"$sign_bin" image "$work/img2" 40000 2 && "$sign_bin" manifest "$work/img2" "$work/m2" 1.0.0.3 4 || fail "the signing tool"

# The supervisor: starts the device, and again when it exits with 75 (the core asked for a restart); anything else ends the loop.
( while [ ! -f "$work/stop" ]; do "$device_bin" "${device_args[@]}" >> "$work/device.log" 2>&1; rc=$?; echo "supervisor: the device exited with $rc" >> "$work/device.log"; [ $rc -eq 75 ] || break; done ) &
sup=$!
wait_for "$work/device.log" "device: listening" 500 || fail "the device did not listen"

# 1. The host is killed when the device holds about a quarter of the image (the device's own records say so), then started again.
"$host_bin" "${host_args[@]}" --image "$work/img1" --manifest "$work/m1" --attempt 7 --timeout-s 60 > "$work/host1.log" 2>&1 & hp=$!
wait_for "$work/device.log" "record attempt 7 state 3 offset [1-9][0-9]{5} of 400000" 1500 || fail "the transfer did not start"
kill -9 "$hp"; wait "$hp" 2>/dev/null
echo "host killed when the device held: $(grep -o 'offset [0-9]* of 400000' "$work/device.log" | tail -1)"

# 2. The second host resumes, applies, waits for the device that restarts into the trial, confirms.
"$host_bin" "${host_args[@]}" --image "$work/img1" --manifest "$work/m1" --attempt 7 --timeout-s 90 > "$work/host2.log" 2>&1; rc=$?
echo "second host exit code: $rc (0 is confirmed)"
grep "host: outcome" "$work/host2.log"
[ $rc -eq 0 ] || fail "the second host did not confirm"
sent=$(grep "host: outcome" "$work/host2.log" | sed -E 's/.* sent ([0-9]+) .*/\1/')
[ "$sent" -lt 400000 ] || fail "the second host sent the whole image again ($sent bytes): it did not resume"
echo "resumed: the second host sent $sent of 400000 bytes"
grep -E "device: (running|record attempt 7 state (7|8)|restart|supervisor)" "$work/device.log" | head -8

# 3. A second update that the host reverts in the trial: the old image runs again.
"$host_bin" "${host_args[@]}" --image "$work/img2" --manifest "$work/m2" --attempt 8 --in-trial revert --timeout-s 90 > "$work/host3.log" 2>&1; rc=$?
echo "third host exit code: $rc (20 is rolled back)"
grep "host: outcome" "$work/host3.log"
[ $rc -eq 20 ] || fail "the revert did not end ROLLED_BACK"

# 4. The device is stopped and started once more: it runs the confirmed 1.0.0.2, and its record of the last attempt is a rollback.
touch "$work/stop"; pkill -TERM -f "$device_bin --port"; wait "$sup" 2>/dev/null
"$device_bin" "${device_args[@]}" --seconds 1 > "$work/device_last.log" 2>&1
grep "device: running" "$work/device_last.log"
grep -q "running 1.0.0.2 confirmed, state 9 attempt 8" "$work/device_last.log" || fail "after the rollback the device does not run the confirmed 1.0.0.2 with the attempt 8 rolled back"
echo "PASS: two_process_test"
