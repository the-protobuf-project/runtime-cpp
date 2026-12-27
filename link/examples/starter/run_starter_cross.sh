#!/usr/bin/env bash
# The starter device (C, built by Bazel) and the starter host in Kotlin (a deploy jar of runtime-kotlin) talk over UDP on 127.0.0.1, on ports that this script chooses
# and gives to both. See README.md.
# Usage: run_starter_cross.sh DEVICE
# The jar is found at TPP_KOTLIN_HOST_JAR, or next to this repository (../runtime-kotlin/bazel-bin/link/examples/starter/host_deploy.jar), and is started as
# "java -jar JAR LOCAL_PORT REMOTE_PORT". When it is not there, or older than the sources it is built from, the test FAILS and prints the command that builds it,
# unless TPP_CROSS_KOTLIN=skip is set: then it prints SKIPPED, exits 0 and counts for nothing. The sources are: link, link/core and link/drivers/udp of runtime-kotlin
# (src/main, BUILD.bazel, *.bzl), its link/examples/starter, MODULE.bazel, and the proto, link.yaml and Kotlin golden files of the starter in the link checkout.
# The transcript must have the lines of the host ("host: session open: names agreed 3, schemas equal true", "host: PublishReading: ...", "host: ConfigureReporting: ...",
# "host: ReplayReadings: ... items in order") and of the device, and both programs must end well (the device when this script stops it).
set -u
device=$1
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
sibling=$(cd "$here/../../../../runtime-kotlin" 2> /dev/null && pwd || echo "$here/../../../../runtime-kotlin")
linkrepo=$(cd "$here/../../../../link" 2> /dev/null && pwd || echo "$here/../../../../link")
jar=${TPP_KOTLIN_HOST_JAR:-$sibling/bazel-bin/link/examples/starter/host_deploy.jar}
build="(cd ../runtime-kotlin && bazelisk build //link/examples/starter:host_deploy.jar --repo_env=ANDROID_HOME=/opt/homebrew/share/android-commandlinetools) && touch $jar"
tmp=${TEST_TMPDIR:-/tmp}/starter_cross.$$
mkdir -p "$tmp"
transcript=$tmp/transcript.txt
limit=60
svc=acme.thermo.v1.Thermometer

fail() { echo "TEST FAILED: $*"; [ -f "$transcript" ] && cat "$transcript"; exit 1; }

java=""
for candidate in "${TPP_JAVA:-}" "${JAVA_HOME:-/nonexistent}/bin/java" /opt/homebrew/opt/openjdk@21/bin/java "$(command -v java || true)"; do
  if [ -n "$candidate" ] && [ -x "$candidate" ] && "$candidate" -version > /dev/null 2>&1; then java=$candidate; break; fi
done

newest_source() { # the newest file the Kotlin host is built from, or nothing
  local f newest=""
  while IFS= read -r f; do
    if [ -z "$newest" ] || [ "$f" -nt "$newest" ]; then newest=$f; fi
  done < <(
    for p in link link/core link/drivers/udp; do
      find "$sibling/$p/src/main" -type f 2> /dev/null
      find "$sibling/$p" -maxdepth 1 -type f \( -name 'BUILD.bazel' -o -name '*.bzl' \) 2> /dev/null
    done
    find "$sibling/link/examples/starter" -type f ! -name '*.md' 2> /dev/null
    [ -f "$sibling/MODULE.bazel" ] && echo "$sibling/MODULE.bazel"
    find "$linkrepo/examples/starter" -type f \( -name '*.proto' -o -name link.yaml \) 2> /dev/null
    find "$linkrepo/plugin/tests/cases/starter/golden" -name '*.kt' 2> /dev/null
  )
  echo "$newest"
}

skip=0
[ "${TPP_CROSS_KOTLIN:-}" = skip ] && skip=1
if [ ! -f "$jar" ] || [ -z "$java" ]; then
  if [ "$skip" = 1 ]; then echo "SKIPPED: the Kotlin host is not there ($jar, java '$java'): this test ran nothing"; exit 0; fi
  echo "TEST FAILED: no Kotlin host ($jar) or no java ('$java'). Build it: $build"
  exit 1
fi
newest=$(newest_source)
if [ -z "$newest" ]; then
  echo "NOTE: freshness of the Kotlin host jar ($jar) was not checked: no sources found next to this repository"
elif [ "$newest" -nt "$jar" ]; then
  if [ "$skip" = 1 ]; then echo "SKIPPED: the Kotlin host jar ($jar) is older than its newest source ($newest): this test ran nothing"; exit 0; fi
  echo "TEST FAILED: the Kotlin host jar ($jar) is older than its newest source ($newest). Build it again: $build"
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
  "$java" -jar "$jar" "$host_port" "$dev_port" >> "$transcript" 2>&1 &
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
[ -z "$htable" ] || [ "$dtable" = "$htable" ] || fail "the tables differ: device '$dtable', host '$htable'"
need "host: PublishReading: "
need "host: ConfigureReporting: "
needre '^host: ReplayReadings: .* items in order'
need "device: $svc.ConfigureReporting served"
need "device: $svc.ReplayReadings served"
need "device: $svc.PublishReading: reading "
echo "TEST OK: the device (C) and the host (Kotlin) agree on 3 names; a reading, ConfigureReporting and ReplayReadings answered"
cat "$transcript"
