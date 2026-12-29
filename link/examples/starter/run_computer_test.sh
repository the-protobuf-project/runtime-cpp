#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The test of the starter on a computer, with no Kotlin: the device (starter_device) and the host (starter_host_test, C) talk over UDP on 127.0.0.1, on ports that
# this script chooses and gives to both. See README.md.
# Usage: run_computer_test.sh DEVICE HOST
# The device runs until this script stops it (SIGTERM, exit code 0) after the host ended; the host ends by itself within 60 s. The transcript of both is checked
# line by line: the session, three readings, the new interval, the ring in order, a count of 61 refused, a cancelled replay and a replay past its deadline reaching the
# ended step of the device, and a replay that works after each.
# The device lines of the deadline phase are not the same in every run, and both are right. By spec.md 7.4 the caller counts the deadline from the moment it issues
# the call and at expiry completes with DEADLINE_EXCEEDED and sends a CANCEL; the callee counts from the delivery of the REQUEST, with the remaining time the REQUEST
# carried. The two clocks end within microseconds of each other, so the ended step of the device reports status 1 (cancelled: the CANCEL came first) or status 4
# (deadline exceeded: its own clock came first); "Link cannot say which" (7.4 rule 4). This script accepts either there, once, and keeps the cancel phase strict (status 1).
set -u
device=$1
host=$2
tmp=${TEST_TMPDIR:-/tmp}/starter_computer.$$
mkdir -p "$tmp"
transcript=$tmp/transcript.txt
svc=acme.thermo.v1.Thermometer

fail() { echo "TEST FAILED: $*"; [ -f "$transcript" ] && cat "$transcript"; exit 1; }

# One attempt: the device first (it prints "listening" when its socket is bound), then the host. Exit 4 of either means that its port is taken.
attempt() {
  local dev_port=$1 host_port=$2 dev_pid host_pid waited=0 host_rc dev_rc
  : > "$transcript"
  "$device" "$dev_port" "$host_port" >> "$transcript" 2>&1 &
  dev_pid=$!
  while ! grep -q '^device: listening' "$transcript" && kill -0 $dev_pid 2> /dev/null && [ $waited -lt 100 ]; do sleep 0.1; waited=$((waited + 1)); done
  if ! kill -0 $dev_pid 2> /dev/null; then wait $dev_pid; dev_rc=$?; return $((dev_rc == 4 ? 4 : 10)); fi
  "$host" "$host_port" "$dev_port" >> "$transcript" 2>&1 &
  host_pid=$!
  waited=0
  while kill -0 $host_pid 2> /dev/null && [ $waited -lt 900 ]; do sleep 0.1; waited=$((waited + 1)); done
  if kill -0 $host_pid 2> /dev/null; then kill $host_pid; echo "host: KILLED by the test after 90 s" >> "$transcript"; fi
  wait $host_pid; host_rc=$?
  sleep 0.3
  kill -TERM $dev_pid 2> /dev/null
  wait $dev_pid; dev_rc=$?
  if [ $host_rc -eq 4 ]; then return 4; fi
  [ $host_rc -eq 0 ] && [ $dev_rc -eq 0 ] && return 0
  echo "exit codes: host $host_rc, device $dev_rc" >> "$transcript"
  return 1
}

rc=1
for try in 1 2 3 4 5; do
  base=$((20000 + RANDOM % 30000))
  attempt "$base" $((base + 1)); rc=$?
  [ $rc -ne 4 ] && break
  echo "port taken ($base): another pair of ports"
done
[ $rc -eq 0 ] || fail "the programs did not both end well (the transcript follows)"

need() { grep -qF -- "$1" "$transcript" || fail "the transcript lacks: $1"; }
need "device: session open: names agreed 3, schemas equal true"
need "host: session open: names agreed 3, schemas equal true"
dtable=$(grep '^device: table:' "$transcript" | sed 's/^device: //')
htable=$(grep '^host: table:' "$transcript" | sed 's/^host: //')
[ -n "$dtable" ] && [ "$dtable" = "$htable" ] || fail "the tables differ: device '$dtable', host '$htable'"
need "host: PublishReading: "
need "device: $svc.PublishReading: reading "
need "host: ConfigureReporting: asked 100 ms, answered 100 ms, status 0"
need "host: ConfigureReporting: readings now arrive every"
need "host: ConfigureReporting: asked 50 ms, status 3, answered 0 ms"
need "host: ConfigureReporting: asked 61000 ms, status 3, answered 0 ms"
need "device: interval 100 ms"
count() { grep -cFx -- "$1" "$transcript"; }
[ "$(count "device: refused ConfigureReporting")" -eq 2 ] || fail "the device must refuse ConfigureReporting twice (50 ms, 61000 ms): $(count "device: refused ConfigureReporting")"
[ "$(count "device: refused ReplayReadings")" -eq 2 ] || fail "the device must refuse ReplayReadings twice (61, 0): $(count "device: refused ReplayReadings")"
[ "$(count "device: interval 100 ms")" -eq 1 ] || fail "the device must say interval 100 ms once (a refused interval is no interval)"
need "host: ReplayReadings: 10 items in order"
need "device: $svc.ReplayReadings served: 10 asked, 10 in the ring"
need "device: $svc.ReplayReadings finished: 10 readings sent"
need "host: ReplayReadings: cancelled after the device offered an item, status 1"
need "host: ReplayReadings: after the cancel, 5 items in order"
need "host: ReplayReadings: deadline passed after"
need "host: ReplayReadings: after the deadline, 3 items in order"
# Two ended lines in all, in this order: the cancel phase (status 1 only), then the deadline phase (status 1 or 4, see the header).
ended=$(grep -F "device: $svc.ReplayReadings ended: " "$transcript" | sed 's/^device: [^ ]* ended: //')
[ "$(printf '%s\n' "$ended" | wc -l)" -eq 2 ] || fail "the device must report exactly two ended steps of ReplayReadings (cancel, deadline), it reported: $ended"
[ "$(printf '%s\n' "$ended" | sed -n 1p)" = "status 1 (cancelled)" ] || fail "the cancel phase must end as status 1 (cancelled), it ended: $(printf '%s\n' "$ended" | sed -n 1p)"
case "$(printf '%s\n' "$ended" | sed -n 2p)" in
  "status 1 (cancelled)" | "status 4 (deadline exceeded)") ;;
  *) fail "the deadline phase must end as status 1 (cancelled) or status 4 (deadline exceeded), it ended: $(printf '%s\n' "$ended" | sed -n 2p)" ;;
esac
need "host: all 8 phases passed"
need "device: stopped"
echo "TEST OK: the device (C) and the host (C) agree on 3 names; readings, the interval, the ring, the refusals, the cancel and the deadline all behaved"
cat "$transcript"
