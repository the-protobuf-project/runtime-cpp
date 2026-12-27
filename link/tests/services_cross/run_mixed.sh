#!/usr/bin/env bash
# The mixed-language test: the C device (built by Bazel from the generated files of a case) and the Kotlin host (a jar of runtime-kotlin built from the
# generated files of the same case) talk over UDP on 127.0.0.1, on ports that this script chooses and gives to both. See README.md.
# Usage: run_mixed.sh DEVICE JAR NAMES CASE [topic=MEMBER | call=MEMBER]...
#   DEVICE  the C device program; JAR the file name of the Kotlin host in runtime-kotlin/bazel-bin/link/tests/cross (host_one_deploy.jar);
#   NAMES   the number of names both sides must agree on; CASE the name of the case in the plugin's tests/cases;
#   topic=M and call=M name the members each side must show in the transcript, as acme.thermo.v1.Thermometer.PublishReading.
# The jar is found at TPP_KOTLIN_HOST_JAR, or next to this repository (../runtime-kotlin/bazel-bin/link/tests/cross/JAR). When it is not there, or older than
# the sources it is built from, the test FAILS and prints the command that builds it, unless TPP_CROSS_KOTLIN=skip is set: then it prints SKIPPED, exits 0
# and counts for nothing. The sources are: link, link/core and link/drivers/udp (src/main, BUILD.bazel, *.bzl), link/tests/cross, the programs and the case
# files of link/tests/twoservices, the three shared files of link/tests/services, MODULE.bazel, and the Kotlin golden files of the case in the link checkout.
set -u
device=$1
jarname=$2
names=$3
case_name=$4
shift 4
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
sibling=$(cd "$here/../../../../runtime-kotlin" 2>/dev/null && pwd || echo "$here/../../../../runtime-kotlin")
linkrepo=$(cd "$here/../../../../link" 2>/dev/null && pwd || echo "$here/../../../../link")
jar=${TPP_KOTLIN_HOST_JAR:-$sibling/bazel-bin/link/tests/cross/$jarname}
build="(cd ../runtime-kotlin && bazelisk build //link/tests/cross:${jarname} --repo_env=ANDROID_HOME=/opt/homebrew/share/android-commandlinetools) && touch $jar"
tmp=${TEST_TMPDIR:-/tmp}/services_cross.$$
mkdir -p "$tmp"
transcript=$tmp/transcript.txt
limit=40

fail() { echo "TEST FAILED: $*"; [ -f "$transcript" ] && cat "$transcript"; exit 1; }

java=""
for candidate in "${TPP_JAVA:-}" "${JAVA_HOME:-/nonexistent}/bin/java" /opt/homebrew/opt/openjdk@21/bin/java "$(command -v java || true)"; do
  if [ -n "$candidate" ] && [ -x "$candidate" ] && "$candidate" -version >/dev/null 2>&1; then java=$candidate; break; fi
done

newest_source() { # the newest file the Kotlin host is built from, or nothing
  local f newest=""
  while IFS= read -r f; do
    if [ -z "$newest" ] || [ "$f" -nt "$newest" ]; then newest=$f; fi
  done < <(
    for p in link link/core link/drivers/udp link/tests/cross; do
      find "$sibling/$p/src/main" -type f 2>/dev/null
      find "$sibling/$p" -maxdepth 1 -type f \( -name 'BUILD.bazel' -o -name '*.bzl' \) 2>/dev/null
    done
    find "$sibling/link/tests/twoservices" -type f \( -name BUILD.bazel -o -path '*/src/one/*' -o -path '*/src/two/*' -o -name Case.kt -o -name HostProgram.kt -o -name Script.kt \) 2>/dev/null
    for w in Codecs Messages Wire; do find "$sibling/link/tests/services/src/test" -name "$w.kt"; done
    find "$sibling/link/tests/services" -maxdepth 1 -name BUILD.bazel
    [ -f "$sibling/MODULE.bazel" ] && echo "$sibling/MODULE.bazel"
    find "$linkrepo/plugin/tests/cases/$case_name/golden" -name '*.kt' 2>/dev/null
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
  while ! grep -q '^device: listening' "$transcript" && kill -0 $dev_pid 2>/dev/null && [ $waited -lt 100 ]; do sleep 0.1; waited=$((waited + 1)); done
  if ! kill -0 $dev_pid 2>/dev/null; then wait $dev_pid; dev_rc=$?; return $((dev_rc == 4 ? 4 : 10)); fi
  "$java" -jar "$jar" "$host_port" "$dev_port" >> "$transcript" 2>&1 &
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
need "device: services_cross_device (C, runtime-cpp), case $case_name"
need "host: ServicesCrossHost (Kotlin, runtime-kotlin), case $case_name"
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
echo "TEST OK: $case_name; device (C) and host (Kotlin) agree on $names names and every member answered"
cat "$transcript"
