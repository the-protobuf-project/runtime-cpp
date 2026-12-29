#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# shellcheck disable=SC2154 # device, host and label come from the script that sources this one
# The part of run_starter_go_cross.sh and run_starter_rust_cross.sh that is the same for every host: the device (C or C++, built by Bazel) and the starter host
# (a binary of another repository) talk over UDP on 127.0.0.1, on ports that this script chooses and gives to both; the transcript is checked line by line.
# Not run on its own: the script of a host sources it, after it has checked that the host exists and is not stale, with these variables set:
#   device (the program of Bazel), host (the binary of the host), label (the name of the language, for the last line).
# case_name (set by the script of the host, default phases) is bounds for the case of the starter README (run_starter_bounds_check.sh): the host gets "-case bounds" first.
# The host is started as "starter_host LOCAL_PORT REMOTE_PORT" and ends by itself within 60 s; the device runs until this script stops it (SIGTERM, exit 0).
# The transcript is checked line by line, as for the C host (run_computer_test.sh), which the other hosts say the same lines as: the session, three readings, the new
# interval and its edges, the ring in order, a count of 61 and of 0 refused, a cancelled replay and a replay past its deadline each followed by a replay that works.
case_name=${case_name:-phases}
host_args=""
[ "$case_name" = bounds ] && host_args="-case bounds"
tmp=${TEST_TMPDIR:-/tmp}/starter_${label}_cross.$$
mkdir -p "$tmp"
transcript=$tmp/transcript.txt
limit=60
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
  # shellcheck disable=SC2086 # host_args is "" or two words
  "$host" $host_args "$host_port" "$dev_port" >> "$transcript" 2>&1 &
  host_pid=$!
  waited=0
  while kill -0 $host_pid 2> /dev/null && [ $waited -lt $((limit * 10)) ]; do sleep 0.1; waited=$((waited + 1)); done
  if kill -0 $host_pid 2> /dev/null; then kill $host_pid; echo "host: KILLED by the test after ${limit} s" >> "$transcript"; fi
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
needre() { grep -qE -- "$1" "$transcript" || fail "the transcript lacks a line like: $1"; }
need "device: session open: names agreed 3, schemas equal true"
need "host: session open: names agreed 3, schemas equal true"
dtable=$(grep '^device: table:' "$transcript" | sed 's/^device: //')
htable=$(grep '^host: table:' "$transcript" | sed 's/^host: //')
[ -n "$dtable" ] && [ "$dtable" = "$htable" ] || fail "the tables differ: device '$dtable', host '$htable'"
# shellcheck source=run_starter_bounds_check.sh
[ "$case_name" = bounds ] && . "$here/run_starter_bounds_check.sh"
need "host: PublishReading: "
need "device: $svc.PublishReading: reading "
need "host: ConfigureReporting: asked 100 ms, answered 100 ms, status 0"
needre '^host: ConfigureReporting: readings now arrive every [0-9]+ ms'
need "host: ConfigureReporting: asked 50 ms, status 3, answered 0 ms"
need "host: ConfigureReporting: asked 61000 ms, status 3, answered 0 ms"
need "device: interval 100 ms"
count() { grep -cFx -- "$1" "$transcript"; }
[ "$(count "device: refused ConfigureReporting")" -eq 2 ] || fail "the device must refuse ConfigureReporting twice (50 ms, 61000 ms): $(count "device: refused ConfigureReporting")"
[ "$(count "device: refused ReplayReadings")" -eq 2 ] || fail "the device must refuse ReplayReadings twice (61, 0): $(count "device: refused ReplayReadings")"
[ "$(count "device: interval 100 ms")" -eq 1 ] || fail "the device must say interval 100 ms once (a refused interval is no interval)"
needre '^host: ReplayReadings: .* items in order'
need "host: ReplayReadings: 10 items in order"
need "device: $svc.ReplayReadings served: 10 asked, 10 in the ring"
need "device: $svc.ReplayReadings finished: 10 readings sent"
need "host: ReplayReadings: count 61 refused, status 3 (INVALID_ARGUMENT), 0 items"
need "host: ReplayReadings: count 0 refused, status 3 (INVALID_ARGUMENT), 0 items"
need "host: ReplayReadings: cancelled after the device offered an item, status 1 (CANCELLED)"
need "host: ReplayReadings: after the cancel, 5 items in order"
needre '^host: ReplayReadings: deadline passed after [0-9]+ ms, status 4 \(DEADLINE_EXCEEDED\)'
need "host: ReplayReadings: after the deadline, 3 items in order"
# Two ended lines in all, in this order: the cancel phase (status 1 only), then the deadline phase (status 1 or 4: the two clocks end within microseconds, see run_computer_test.sh).
ended=$(grep -F "device: $svc.ReplayReadings ended: " "$transcript" | sed 's/^device: [^ ]* ended: //')
[ "$(printf '%s\n' "$ended" | wc -l)" -eq 2 ] || fail "the device must report exactly two ended steps of ReplayReadings (cancel, deadline), it reported: $ended"
[ "$(printf '%s\n' "$ended" | sed -n 1p)" = "status 1 (cancelled)" ] || fail "the cancel phase must end as status 1 (cancelled), it ended: $(printf '%s\n' "$ended" | sed -n 1p)"
case "$(printf '%s\n' "$ended" | sed -n 2p)" in
  "status 1 (cancelled)" | "status 4 (deadline exceeded)") ;;
  *) fail "the deadline phase must end as status 1 (cancelled) or status 4 (deadline exceeded), it ended: $(printf '%s\n' "$ended" | sed -n 2p)" ;;
esac
need "host: all 8 phases passed"
echo "TEST OK: the device and the host ($label) agree on 3 names; readings, the interval, the ring, the refusals, the cancel and the deadline all behaved"
cat "$transcript"
