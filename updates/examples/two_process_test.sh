#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The two programs against each other over UDP on 127.0.0.1, with the FAKE platform (README.md): a whole update with the host killed in the middle and started again (it resumes at the
# offset the device reports), the device that restarts into the trial (a loop in this script starts it again when it exits with 75, as a supervisor would), the confirm; then a second
# update that the host reverts; then the DEVICE killed with SIGKILL, as a power cut would, in the middle of an upload (a new host resumes where the device's flash was) and in the
# switch after ApplyUpdate (the device restarts and the update ends confirmed); and a last start of the device to read what it runs.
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

# The supervisor: starts the device, and again when it exits with 75 (the core asked for a restart); anything else (a kill too) ends the loop.
supervise() {
  rm -f "$work/stop"
  ( while [ ! -f "$work/stop" ]; do "$device_bin" "${device_args[@]}" >> "$work/device.log" 2>&1; rc=$?; echo "supervisor: the device exited with $rc" >> "$work/device.log"; [ $rc -eq 75 ] || break; done ) &
  sup=$!
}
# starts the supervisor and waits for the next "device: listening" line
start_device() {
  local n; n=$(grep -c "device: listening" "$work/device.log" 2>/dev/null || true); n=${n:-0}
  supervise
  for _ in $(seq 1 500); do [ "$(grep -c "device: listening" "$work/device.log")" -gt "$n" ] && return 0; sleep 0.02; done
  fail "the device did not listen"
}
# kills the device with SIGKILL, and the host $1 first: nothing is saved, nothing is closed
kill_both() {
  kill -9 "$1"; wait "$1"; pkill -9 -f "$device_bin --port"; wait "$sup"
  echo "supervisor: the device was killed with SIGKILL" >> "$work/device.log"
} 2> /dev/null
start_device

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

# 4. The DEVICE is killed with SIGKILL when it holds about a quarter of an image (what a power cut leaves: the file is the flash as it was), started again, and a new host resumes.
"$sign_bin" image "$work/img3" 400000 3 && "$sign_bin" manifest "$work/img3" "$work/m3" 1.0.0.4 5 || fail "the signing tool"
"$host_bin" "${host_args[@]}" --image "$work/img3" --manifest "$work/m3" --attempt 9 --timeout-s 60 > "$work/host4.log" 2>&1 & hp=$!
wait_for "$work/device.log" "record attempt 9 state 3 offset [1-9][0-9]{5} of 400000" 1500 || fail "the transfer of attempt 9 did not start"
held=$(grep -o 'record attempt 9 state 3 offset [0-9]*' "$work/device.log" | tail -1 | grep -o '[0-9]*$')
kill_both "$hp"
echo "device killed when it held at least $held bytes"
start_device
grep -q "device: running 1.0.0.2 confirmed, state 3 attempt 9" "$work/device.log" || fail "after the kill the device does not hold attempt 9 in DOWNLOADING"
"$host_bin" "${host_args[@]}" --image "$work/img3" --manifest "$work/m3" --attempt 9 --timeout-s 90 > "$work/host5.log" 2>&1; rc=$?
echo "host after the kill of the device, exit code: $rc (0 is confirmed)"
grep "host: outcome" "$work/host5.log"
[ $rc -eq 0 ] || fail "the update of attempt 9 did not end confirmed after the kill of the device"
sent=$(grep "host: outcome" "$work/host5.log" | sed -E 's/.* sent ([0-9]+) .*/\1/')
[ "$sent" -le $((400000 - held)) ] || fail "the host sent $sent bytes after the kill, more than the $((400000 - held)) that the device did not hold"
echo "resumed: the host sent $sent of 400000 bytes, the device had at least $held"

# 5. The DEVICE is killed right after ApplyUpdate, when its record says SWITCHING (before the restart that it asked for); started again, a new host ends the update.
"$sign_bin" image "$work/img4" 40000 4 && "$sign_bin" manifest "$work/img4" "$work/m4" 1.0.0.5 6 || fail "the signing tool"
"$host_bin" "${host_args[@]}" --image "$work/img4" --manifest "$work/m4" --attempt 10 --timeout-s 60 > "$work/host6.log" 2>&1 & hp=$!
wait_for "$work/device.log" "record attempt 10 state 6 " 1500 || fail "attempt 10 did not reach SWITCHING"
kill_both "$hp"
start_device
grep -E "device: running .*attempt 10" "$work/device.log" | tail -1
"$host_bin" "${host_args[@]}" --image "$work/img4" --manifest "$work/m4" --attempt 10 --timeout-s 90 > "$work/host7.log" 2>&1; rc=$?
echo "host after the kill in the switch, exit code: $rc (0 is confirmed)"
grep "host: outcome" "$work/host7.log"
[ $rc -eq 0 ] || fail "the update of attempt 10 did not end confirmed after the kill of the device"

# 6. The device is stopped and started once more: it runs the confirmed 1.0.0.2, and its record of the last attempt is a confirm.
touch "$work/stop"; pkill -TERM -f "$device_bin --port"; wait "$sup" 2>/dev/null
"$device_bin" "${device_args[@]}" --seconds 1 > "$work/device_last.log" 2>&1
grep "device: running" "$work/device_last.log"
grep -q "running 1.0.0.5 confirmed, state 8 attempt 10" "$work/device_last.log" || fail "after the two kills the device does not run the confirmed 1.0.0.5 with the attempt 10 confirmed"
echo "PASS: two_process_test"
