#!/usr/bin/env bash
# The check of run_cross.sh that the Kotlin peer jar was built from the sources there now (kotlin_jar.sh), on temporary folders (never the real checkout next to this
# repository): a fresh jar, one whose sources have newer time stamps but the same content, one whose source changed by a byte under an old time stamp, a file that is
# no input of the jar, an added and a removed source, a missing jar and a jar without a stamp, the switch TPP_INTEROP_KOTLIN=skip, and a jar with no sources to compare with.
# Usage: run_cross_jar_test.sh RUN_CROSS_SH
set -u
cross=$(realpath "$1")
lib=$(dirname "$cross")/kotlin_jar.sh
# shellcheck source=/dev/null
. "$lib"
tmp=$(mktemp -d "${TEST_TMPDIR:-/tmp}/cross_jar.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

fail() { echo "TEST FAILED: $*"; echo "--- output:"; echo "$out"; exit 1; }

# A fake java (accepts -version, runs nothing) and a fake orchestrator that reports success: the Kotlin peer is never started.
printf '#!/bin/sh\nexit 0\n' > "$tmp/java"
printf '#!/bin/sh\necho "all checks passed"\n' > "$tmp/interop"
chmod +x "$tmp/java" "$tmp/interop"

src="$tmp/kotlin"                                     # the checkout the peer is built from
jar="$tmp/jars/peer_deploy.jar"
# Not inputs of the jar (like link/tests/services of runtime-kotlin): a main source of a service test, of an example, of a package of its own.
not_input="link/tests/services/thermometer/src/main/kotlin/ThermometerLink.kt link/examples/demo/src/main/kotlin/Demo.kt link/BUILD.bazel.orig \
  link/tests/interop/src/test/kotlin/PeerTest.kt link/drivers/ble/src/main/kotlin/Ble.kt link/core/src/test/kotlin/CoreTest.kt bazel-out/link/Gen.kt link/bazel-out/Gen.kt"
inputs="link/core/src/main/kotlin/Core.kt link/tests/interop/src/main/kotlin/Peer.kt link/tests/interop/BUILD.bazel MODULE.bazel link/src/main/kotlin/Link.kt \
  link/drivers/udp/src/main/kotlin/Udp.kt link/BUILD.bazel link/link.bzl"
for f in $inputs $not_input; do
  mkdir -p "$(dirname "$src/$f")"
  echo "x $f" > "$src/$f"
  touch -t 202001010000 "$src/$f"
done
mkdir -p "$(dirname "$jar")"
echo jar > "$jar"
stamp() { kj_write_stamp "$jar" peer "$src" "$tmp/nolink"; }  # what build_kotlin_jars.sh does after a build
stamp

# cross [VAR=value...]: run_cross.sh as the test of a pairing of the Kotlin peer (A) and the C peer (B); out and rc are the result.
cross() {
  out=$(env -u TPP_INTEROP_KOTLIN -u TPP_KOTLIN_JARS TPP_JAVA="$tmp/java" TPP_KOTLIN_PEER_JAR="$jar" TPP_KOTLIN_SOURCES="$src" "$@" "$cross" pass k c "$tmp/interop" "$tmp/c_peer" 2>&1)
  rc=$?
}
# changed FILE: one byte of FILE changes and its time stamp stays as it was (a copy that keeps time stamps, or a build that finds nothing to do).
changed() { local t; t=$(mktemp "$tmp/ts.XXXXXX"); touch -r "$src/$1" "$t"; echo y >> "$src/$1"; touch -r "$t" "$src/$1"; rm -f "$t"; }
reset() { echo "x $1" > "$src/$1"; touch -t 202001010000 "$src/$1"; }
failed_naming() { # failed_naming WHAT FILE: exit 1, one TEST FAILED line that names the file, the jar and the build command
  [ "$rc" -eq 1 ] || fail "$1: exit $rc, not 1"
  [ "$(echo "$out" | grep -c 'TEST FAILED')" -eq 1 ] || fail "$1: not one message"
  echo "$out" | grep 'TEST FAILED' | grep -q "$2 differs" || fail "$1: $2 is not named"
  echo "$out" | grep 'TEST FAILED' | grep -q "$jar" || fail "$1: the jar is not named"
  echo "$out" | grep 'TEST FAILED' | grep -q "Build it again: $kj_builder $(dirname "$jar")" || fail "$1: the command is not named"
  echo "$out" | grep -q 'TEST OK' && fail "$1 ended with TEST OK"
}

cross
[ "$rc" -eq 0 ] || fail "a fresh jar: exit $rc"
echo "$out" | grep -q '^TEST OK' || fail "a fresh jar did not end with TEST OK"
echo "$out" | grep -q 'sources than' && fail "a fresh jar was called stale"

# A warm rebuild leaves an old jar; sources that are newer than the jar by time stamp but the same by content are fresh. A file that is no input counts for nothing.
touch -t 202001020000 "$jar"
for f in $inputs; do touch -t 203001010000 "$src/$f"; done
for f in $not_input; do echo "changed $f" > "$src/$f"; done
cross
[ "$rc" -eq 0 ] || fail "newer time stamps, same content: exit $rc"
echo "$out" | grep -q '^TEST OK' || fail "newer time stamps, same content: no TEST OK"
for f in $not_input; do reset "$f"; done
for f in $inputs; do touch -t 202001010000 "$src/$f"; done

# Every folder the jar is built from counts: one byte of each, under its old time stamp, one at a time.
for f in link/src/main/kotlin/Link.kt link/drivers/udp/src/main/kotlin/Udp.kt link/link.bzl link/BUILD.bazel link/core/src/main/kotlin/Core.kt MODULE.bazel; do
  changed "$f"
  cross
  failed_naming "a changed $f" "$f"
  reset "$f"
  cross
  [ "$rc" -eq 0 ] || fail "$f put back: exit $rc"
done

# Two sources changed: the first one in path order is named, once.
changed link/tests/interop/BUILD.bazel
changed link/core/src/main/kotlin/Core.kt
cross
failed_naming "a stale jar" link/core/src/main/kotlin/Core.kt
stamp # what the command does after the build: the jar is fresh
cross
[ "$rc" -eq 0 ] || fail "a rebuilt jar: exit $rc"

# An added source, and a removed one.
echo new > "$src/link/core/src/main/kotlin/New.kt"
cross
failed_naming "an added source" link/core/src/main/kotlin/New.kt
rm "$src/link/core/src/main/kotlin/New.kt"
rm "$src/link/link.bzl"
cross
failed_naming "a removed source" link/link.bzl
echo "x link/link.bzl" > "$src/link/link.bzl"

# The switch: a stale jar is skipped, and counts for nothing.
changed link/BUILD.bazel
cross TPP_INTEROP_KOTLIN=skip
[ "$rc" -eq 0 ] || fail "skip with a stale jar: exit $rc"
echo "$out" | grep -q '^SKIPPED' || fail "skip with a stale jar did not say SKIPPED"
stamp
cross
[ "$rc" -eq 0 ] || fail "the rebuilt jar: exit $rc"

# No stamp: not proved fresh, so it fails (or is skipped) like a stale one.
mv "$jar.sources" "$tmp/stamp.saved"
cross
[ "$rc" -eq 1 ] || fail "a jar without a stamp: exit $rc, not 1"
echo "$out" | grep 'TEST FAILED' | grep -q 'has no stamp' || fail "a jar without a stamp: the reason is not named"
cross TPP_INTEROP_KOTLIN=skip
echo "$out" | grep -q '^SKIPPED' || fail "skip with no stamp did not say SKIPPED"
mv "$tmp/stamp.saved" "$jar.sources"

# Missing: one message with the build command; the switch skips it.
rm "$jar"
cross
[ "$rc" -eq 1 ] || fail "a missing jar: exit $rc, not 1"
echo "$out" | grep 'TEST FAILED' | grep -q "Build it: $kj_builder" || fail "missing: the build command is not named"
cross TPP_INTEROP_KOTLIN=skip
[ "$rc" -eq 0 ] || fail "skip with a missing jar: exit $rc"
echo "$out" | grep -q '^SKIPPED' || fail "skip with a missing jar did not say SKIPPED"

# A jar from elsewhere and no sources: runs, and says once that freshness was not checked.
mkdir -p "$tmp/elsewhere" "$tmp/nosources"
echo jar > "$tmp/elsewhere/peer.jar"
cross TPP_KOTLIN_PEER_JAR="$tmp/elsewhere/peer.jar" TPP_KOTLIN_SOURCES="$tmp/nosources"
[ "$rc" -eq 0 ] || fail "no sources: exit $rc"
[ "$(echo "$out" | grep -c 'freshness')" -eq 1 ] || fail "no sources: not one line about freshness"
echo "$out" | grep -q '^TEST OK' || fail "no sources: no TEST OK"

echo "TEST OK"
