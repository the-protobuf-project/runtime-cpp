#!/usr/bin/env bash
# The starter device (C or C++, built by Bazel) and the starter host in Go (the binary starter_host of runtime-go) talk over UDP on 127.0.0.1, on ports that this script
# chooses and gives to both. See README.md.
# Usage: run_starter_go_cross.sh DEVICE
# The Go host is a binary of the other repository and no input of Bazel: it is found at TPP_STARTER_GO_HOST. Unset (or "skip"), the test prints SKIPPED, exits 0 and counts for nothing.
# Set to a file that is not there, or that is older than the sources it is built from, the test FAILS and prints the command that builds it:
#   (cd ../runtime-go/link/examples && go build -o BINARY ./starter/cmd/starter_host)
# The sources are the non-test .go files of the packages the binary is built from (go_packages below, one folder each, no subfolders) and the go.mod and go.sum of
# the link module, of its examples and of examples/_gen, in the folder of the Go module "link" of runtime-go: TPP_GO_SOURCES (set, even empty, means exactly that
# folder), else the nearest parent folder of the binary that holds go.mod and examples/starter/cmd/starter_host; with neither, one line says that freshness was not
# checked. The host is started as "starter_host LOCAL_PORT REMOTE_PORT" and ends by itself within 60 s; the device runs until this script stops it (SIGTERM, exit 0).
# The transcript is checked line by line, as for the C host (run_computer_test.sh), which the Go host says the same lines as: the session, three readings, the new
# interval and its edges, the ring in order, a count of 61 and of 0 refused, a cancelled replay and a replay past its deadline each followed by a replay that works.
set -u
device=$1
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
host=${TPP_STARTER_GO_HOST:-}
if [ -z "$host" ] || [ "$host" = skip ]; then
  echo "SKIPPED: TPP_STARTER_GO_HOST is not set (the starter_host binary of runtime-go): this test ran nothing"
  exit 0
fi
tmp=${TEST_TMPDIR:-/tmp}/starter_go_cross.$$
mkdir -p "$tmp"
transcript=$tmp/transcript.txt
limit=60
svc=acme.thermo.v1.Thermometer
# The Go packages the host is built from, relative to the Go module folder "link". Obtained once, there, with
#   (cd examples && go list -deps ./starter/cmd/starter_host) | sed -n 's|^github.com/the-protobuf-project/runtime-go/link/||p'
# (and "." for the module itself).
go_packages=". wire core transport codec/protobuf udp examples/starter/cmd/starter_host examples/starter/host examples/starter/generated/host/acme/thermo/v1/link examples/starter/generated/host/link examples/_gen/acme/thermo/v1"

fail() { echo "TEST FAILED: $*"; [ -f "$transcript" ] && cat "$transcript"; exit 1; }

go_root() { # the Go module folder "link" of the host ("" when none is known)
  local d
  if [ -n "${TPP_GO_SOURCES+x}" ]; then echo "$TPP_GO_SOURCES"; return; fi
  d=$(cd "$(dirname "$host")" 2> /dev/null && pwd -P) || return 0
  while [ "$d" != "/" ]; do
    if [ -f "$d/go.mod" ] && [ -d "$d/examples/starter/cmd/starter_host" ]; then echo "$d"; return; fi
    d=$(dirname "$d")
  done
}

newest_source() { # newest_source ROOT: the newest file the host is built from, or nothing
  local f newest=""
  while IFS= read -r f; do
    if [ -z "$newest" ] || [ "$f" -nt "$newest" ]; then newest=$f; fi
  done < <(for p in $go_packages; do find "$1/$p" -maxdepth 1 -type f -name '*.go' ! -name '*_test.go' 2> /dev/null; done
          for f in go.mod go.sum examples/go.mod examples/go.sum examples/_gen/go.mod examples/_gen/go.sum; do [ -f "$1/$f" ] && echo "$1/$f"; done)
  echo "$newest"
}

root=$(go_root)
build="(cd ${root:-../runtime-go/link}/examples && go build -o $host ./starter/cmd/starter_host)"
if [ ! -x "$host" ]; then
  echo "TEST FAILED: no Go host ($host). Build it: $build (or leave TPP_STARTER_GO_HOST unset to skip)"
  exit 1
fi
newest=""
[ -n "$root" ] && [ -d "$root" ] && newest=$(newest_source "$root")
if [ -z "$newest" ]; then
  echo "NOTE: freshness of the Go host ($host) was not checked: no Go sources found (TPP_GO_SOURCES, or a parent folder of the binary with go.mod)"
elif [ "$newest" -nt "$host" ]; then
  echo "TEST FAILED: the Go host ($host) is older than its newest source ($newest). Build it again: $build"
  exit 1
fi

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
need "host: PublishReading: "
need "device: $svc.PublishReading: reading "
need "host: ConfigureReporting: asked 100 ms, answered 100 ms, status 0"
needre '^host: ConfigureReporting: readings now arrive every [0-9]+ ms'
need "host: ConfigureReporting: asked 50 ms, status 0, answered 100 ms"
need "host: ConfigureReporting: asked 61000 ms, status 3, answered 0 ms"
need "device: $svc.ConfigureReporting served: 100 ms asked, now 100 ms"
need "device: $svc.ConfigureReporting served: 50 ms asked, now 100 ms"
need "device: $svc.ConfigureReporting served: 61000 ms asked (refused)"
needre '^host: ReplayReadings: .* items in order'
need "host: ReplayReadings: 10 items in order"
need "device: $svc.ReplayReadings served: 10 asked, 10 in the ring"
need "device: $svc.ReplayReadings finished: 10 readings sent"
need "host: ReplayReadings: count 61 refused, status 3 (INVALID_ARGUMENT), 0 items"
need "host: ReplayReadings: count 0 refused, status 3 (INVALID_ARGUMENT), 0 items"
need "device: $svc.ReplayReadings served: 61 (refused)"
need "device: $svc.ReplayReadings served: 0 (refused)"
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
echo "TEST OK: the device and the host (Go) agree on 3 names; readings, the interval, the ring, the refusals, the cancel and the deadline all behaved"
cat "$transcript"
