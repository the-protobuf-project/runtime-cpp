#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# updates_onelink_device and updates_onelink_host against each other over UDP on 127.0.0.1, with the FAKE platform: the Thermometer and Updates on ONE link (13 names). The device holds
# the replay of the Thermometer until the update downloads, so the host's ReplayReadings(5) is open while UploadImage sends 400000 bytes. The checks: the 13 names agreed on both ends,
# ConfigureReporting answered, the five items taken in order with status 0, the device sent them while it was downloading (offset above 0 and below the size), the update ends confirmed
# (a loop starts the device again when it exits with 75, as a supervisor would); then the host of the updates-only run, which was made with another table, is not served.
# Usage: onelink_two_process_test.sh DEVICE HOST SIGN UPDATES_ONLY_HOST
set -u
device_bin=$(realpath "$1") host_bin=$(realpath "$2") sign_bin=$(realpath "$3") other_bin=$(realpath "$4")
work=$(mktemp -d "${TMPDIR:-/tmp}/updates-onelink.XXXXXX")
trap 'touch "$work/stop"; pkill -f "$device_bin --port" 2>/dev/null; rm -rf "$work"' EXIT
port_d=$((20000 + $$ % 20000)) port_h=$((port_d + 1)) port_o=$((port_d + 2))
fail() { echo "FAIL: $*"; for f in "$work"/*.log; do echo "--- $f"; tail -n 14 "$f"; done; exit 1; }
"$sign_bin" image "$work/img" 400000 1 && "$sign_bin" manifest "$work/img" "$work/m" 1.0.0.2 3 || fail "the signing tool"
( while [ ! -f "$work/stop" ]; do "$device_bin" --port "$port_d" --peer "$port_h" --image-slot-size 524288 --state "$work/state" --replay-gate update >> "$work/device.log" 2>&1; rc=$?
    echo "supervisor: the device exited with $rc" >> "$work/device.log"; [ $rc -eq 75 ] || break; done ) &
for _ in $(seq 1 500); do grep -q "device: listening" "$work/device.log" 2>/dev/null && break; sleep 0.02; done
grep -q "device: listening" "$work/device.log" || fail "the device did not listen"

"$host_bin" --port "$port_h" --device "$port_d" --image "$work/img" --manifest "$work/m" --attempt 7 --timeout-s 90 --configure 500 --replay 5 > "$work/host.log" 2>&1; rc=$?
grep -E "host: (link open|thermometer: (Configure|replay of)|outcome)" "$work/host.log"
[ $rc -eq 0 ] || fail "the host did not end confirmed (exit code $rc)"
grep -q "device: table: 13 names, names digest 0x5e3c1d1d, schema digest 0x6fd24abc, 7 channels" "$work/device.log" || fail "the table of the device"
grep -q "host: link open: names agreed 13 of 13, schemas equal true" "$work/host.log" || fail "the names were not agreed"
grep -q "host: thermometer: ConfigureReporting(500 ms) status 0, interval 500 ms" "$work/host.log" || fail "ConfigureReporting"
grep -q "host: thermometer: replay of 5 ended with status 0, 5 items, in order 1" "$work/host.log" || fail "the replay did not end with 5 items in order"
[ "$(grep -c "host: thermometer: replay item" "$work/host.log")" -eq 5 ] || fail "not five items taken"
# every item was sent while the device was downloading, some of the image written and not all of it
sent=$(grep -E "device: thermometer: [0-9]+ items sent" "$work/device.log")
echo "$sent"
echo "$sent" | tail -1 | grep -q "^device: thermometer: 5 items sent, the update is downloading at offset" || fail "the fifth item was not sent during the download"
[ -z "$(echo "$sent" | grep -v "is downloading at offset [1-9][0-9]* of 400000")" ] || fail "an item was sent outside the download"
off=$(echo "$sent" | tail -1 | sed -E 's/.*offset ([0-9]+) of.*/\1/')
[ "$off" -lt 400000 ] || fail "the last item came when the image was complete"
echo "the replay's last item was sent at offset $off of 400000"
grep -q "device: thermometer: replay ended with OK" "$work/device.log" || fail "the device did not end the replay with OK"

# The host of the updates-only run (10 names) is not served by this device: the link does not open, the host gives up with the outcome unreachable and no call made.
"$other_bin" --port "$port_o" --device "$port_d" --image "$work/img" --manifest "$work/m" --attempt 8 --timeout-s 6 > "$work/other.log" 2>&1; rc=$?
grep "host: outcome" "$work/other.log"
[ $rc -eq 24 ] || fail "the host of the updates-only run did not end unreachable (exit code $rc)"
grep -q "host: outcome 6 reason 0 segments 0 sent 0 resent 0 calls 0 errors 0" "$work/other.log" || fail "the updates-only host made a call"
echo "PASS: onelink_two_process_test"
