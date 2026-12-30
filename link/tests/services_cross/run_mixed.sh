#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The mixed-language test: a C program (built by Bazel from the generated files of a case) and a Kotlin one (a jar of runtime-kotlin built from the
# generated files of the same case) talk over UDP on 127.0.0.1, on ports that this script chooses and gives to both. See README.md.
# Usage: run_mixed.sh C_SIDE PROGRAM JAR NAMES CASE [topic=MEMBER | call=MEMBER]...
#   C_SIDE  device: PROGRAM is the C device and the jar the Kotlin host; host: PROGRAM is the C host and the jar the Kotlin device;
#   PROGRAM the C program; JAR the file name of the Kotlin one in runtime-kotlin/bazel-bin/link/tests/cross (host_one_deploy.jar, device_one_deploy.jar);
#   NAMES   the number of names both sides must agree on; CASE the name of the case in the plugin's tests/cases;
#   topic=M and call=M name the members each side must show in the transcript, as acme.thermo.v1.Thermometer.PublishReading.
# The jar is found at TPP_KOTLIN_HOST_JAR, or in .kotlin-jars of this repository (TPP_KOTLIN_JARS: JAR). link/tests/interop/scripts/build_kotlin_jars.sh builds it in
# runtime-kotlin and writes beside it a stamp with a digest of its sources; this test computes the digest again (kotlin_jar.sh, kj_files "host" or "device": link, link/core
# and link/drivers/udp, link/tests/cross (src/main, BUILD.bazel, *.bzl, the main and the program of its side), the programs and case files of link/tests/twoservices, the
# three shared files of link/tests/services, MODULE.bazel, and the Kotlin golden files of the case in the link checkout). When the jar is missing, has no stamp or was
# built from other sources the test FAILS and prints the command, nothing skips that (a run without the jars is skipped by Bazel: the flag //link/bazel/external:kotlin_jars is empty).
set -u
c_side=$1
program=$2
jarname=$3
names=$4
case_name=$5
shift 5
if [ "$c_side" = device ]; then
  kt_side=host
  c_banner="services_cross_device (C, runtime-cpp)"; kt_banner="ServicesCrossHost (Kotlin, runtime-kotlin)"
else
  kt_side=device
  c_banner="services_cross_host (C, runtime-cpp)"; kt_banner="ServicesCrossDevice (Kotlin, runtime-kotlin)"
fi
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
sibling=$(cd "$here/../../../../runtime-kotlin" 2>/dev/null && pwd || echo "$here/../../../../runtime-kotlin")
linkrepo=$(cd "$here/../../../../link" 2>/dev/null && pwd || echo "$here/../../../../link")
# shellcheck source=/dev/null
. "$here/../interop/kotlin_jar.sh"
jar=${TPP_KOTLIN_HOST_JAR:-$(kj_jars)/$jarname}
tmp=${TEST_TMPDIR:-/tmp}/services_cross.$$
mkdir -p "$tmp"
transcript=$tmp/transcript.txt
limit=40

fail() { echo "TEST FAILED: $*"; [ -f "$transcript" ] && cat "$transcript"; exit 1; }

java=""
for candidate in "${TPP_JAVA:-}" "${JAVA_HOME:-/nonexistent}/bin/java" /opt/homebrew/opt/openjdk@21/bin/java "$(command -v java || true)"; do
  if [ -n "$candidate" ] && [ -x "$candidate" ] && "$candidate" -version >/dev/null 2>&1; then java=$candidate; break; fi
done

kj_check "$jar" "$java" "$kt_side" "$kt_side" "${TPP_KOTLIN_SOURCES-$sibling}" "$linkrepo" "$case_name"

# The commands of the device and of the host, whichever is C: each gets its own port first and the peer's second, and prints to the transcript.
if [ "$c_side" = device ]; then dev_cmd=("$program"); host_cmd=("$java" -jar "$jar"); else dev_cmd=("$java" -jar "$jar"); host_cmd=("$program"); fi

# One attempt: the device first (it prints "listening" when its socket is bound), then the host. Exit 4 of either means that its port is taken.
attempt() {
  local dev_port=$1 host_port=$2 dev_pid host_pid waited=0 host_rc dev_rc
  : > "$transcript"
  "${dev_cmd[@]}" "$dev_port" "$host_port" >> "$transcript" 2>&1 &
  dev_pid=$!
  while ! grep -q '^device: listening' "$transcript" && kill -0 $dev_pid 2>/dev/null && [ $waited -lt 100 ]; do sleep 0.1; waited=$((waited + 1)); done
  if ! kill -0 $dev_pid 2>/dev/null; then wait $dev_pid; dev_rc=$?; return $((dev_rc == 4 ? 4 : 10)); fi
  "${host_cmd[@]}" "$host_port" "$dev_port" >> "$transcript" 2>&1 &
  host_pid=$!
  waited=0
  while kill -0 $host_pid 2>/dev/null && [ $waited -lt $((limit * 10)) ]; do sleep 0.1; waited=$((waited + 1)); done
  if kill -0 $host_pid 2>/dev/null; then kill $host_pid; echo "host: KILLED by the test after ${limit} s" >> "$transcript"; fi
  wait $host_pid; host_rc=$?
  waited=0
  while kill -0 $dev_pid 2>/dev/null && [ $waited -lt 150 ]; do sleep 0.1; waited=$((waited + 1)); done
  if kill -0 $dev_pid 2>/dev/null; then kill $dev_pid; echo "device: KILLED by the test" >> "$transcript"; fi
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
count() { grep -cF -- "$1" "$transcript"; }
if [ "$c_side" = device ]; then need "device: $c_banner, case $case_name"; need "host: $kt_banner, case $case_name"
else need "device: $kt_banner, case $case_name"; need "host: $c_banner, case $case_name"; fi
need "device: session open: names agreed $names, schemas equal true"
need "host: session open: names agreed $names, schemas equal true"
dtable=$(grep '^device: table:' "$transcript" | sed 's/^device: //')
htable=$(grep '^host: table:' "$transcript" | sed 's/^host: //')
[ -n "$dtable" ] && [ "$dtable" = "$htable" ] || fail "the tables differ: device '$dtable', host '$htable'"
for item in "$@"; do
  kind=${item%%=*}
  member=${item#*=}
  need "host: $member:"
  [ "$kind" = call ] && need "device: $member served"
done
echo "TEST OK: $case_name; $c_side (C) and $kt_side (Kotlin) agree on $names names and every member answered"
cat "$transcript"
