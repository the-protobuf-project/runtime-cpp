#!/usr/bin/env bash
# The check of run_cross.sh that the Kotlin peer jar is not older than its sources, on temporary folders (never the real checkout next to this
# repository): a fresh jar, a stale one, a missing one, the switch TPP_INTEROP_KOTLIN=skip, a jar with no sources to compare with, and the false
# alarm: a newer file in a folder the jar is not built from (a service test, an example) does not fail.
# Usage: run_cross_jar_test.sh RUN_CROSS_SH
set -u
cross=$(realpath "$1")
tmp=$(mktemp -d "${TEST_TMPDIR:-/tmp}/cross_jar.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

fail() { echo "TEST FAILED: $*"; echo "--- output:"; echo "$out"; exit 1; }

# A fake java (accepts -version, runs nothing) and a fake orchestrator that reports success: the Kotlin peer is never started.
printf '#!/bin/sh\nexit 0\n' > "$tmp/java"
printf '#!/bin/sh\necho "all checks passed"\n' > "$tmp/interop"
chmod +x "$tmp/java" "$tmp/interop"

src="$tmp/kotlin"                                     # the checkout the peer is built from
jar="$src/bazel-bin/link/tests/interop/peer_deploy.jar"
# Not inputs of the jar (like link/tests/services of runtime-kotlin): a main source of a service test, of an example, of a package of its own.
not_input="link/tests/services/thermometer/src/main/kotlin/ThermometerLink.kt link/examples/demo/src/main/kotlin/Demo.kt link/BUILD.bazel.orig \
  link/tests/interop/src/test/kotlin/PeerTest.kt link/drivers/ble/src/main/kotlin/Ble.kt"
mkdir -p "$src/link/core/src/main/kotlin" "$src/link/tests/interop/src/main/kotlin" "$src/link/core/src/test/kotlin" "$src/bazel-out/link" \
  "$src/link/bazel-out" "$src/link/src/main/kotlin" "$src/link/drivers/udp/src/main/kotlin" "$(dirname "$jar")"
for f in link/core/src/main/kotlin/Core.kt link/tests/interop/src/main/kotlin/Peer.kt link/tests/interop/BUILD.bazel MODULE.bazel \
  link/core/src/test/kotlin/CoreTest.kt bazel-out/link/Gen.kt link/bazel-out/Gen.kt link/src/main/kotlin/Link.kt \
  link/drivers/udp/src/main/kotlin/Udp.kt link/BUILD.bazel link/link.bzl $not_input; do
  mkdir -p "$(dirname "$src/$f")"
  echo x > "$src/$f"
  touch -t 202001010000 "$src/$f"
done
echo jar > "$jar"
touch -t 202001020000 "$jar"
# What the jar must not be compared with: a test source, and anything under a bazel-* folder, are newer and change nothing.
touch -t 202101010000 "$src/link/core/src/test/kotlin/CoreTest.kt" "$src/bazel-out/link/Gen.kt" "$src/link/bazel-out/Gen.kt"
for f in $not_input; do touch -t 202101020000 "$src/$f"; done

# cross [VAR=value...]: run_cross.sh as the test of a pairing of the Kotlin peer (A) and the C peer (B); out and rc are the result.
cross() {
  out=$(env TPP_JAVA="$tmp/java" TPP_KOTLIN_PEER_JAR="$jar" TPP_KOTLIN_SOURCES="$src" "$@" "$cross" pass k c "$tmp/interop" "$tmp/c_peer" 2>&1)
  rc=$?
}

cross
[ "$rc" -eq 0 ] || fail "a fresh jar: exit $rc"
echo "$out" | grep -q '^TEST OK' || fail "a fresh jar did not end with TEST OK"
echo "$out" | grep -q 'older than' && fail "a fresh jar was called older (a file that is no input of the jar was newer)"

# Every folder the jar is built from counts: a newer main source of each of the four packages, one at a time, fails; the jar is fresh again after.
for f in link/src/main/kotlin/Link.kt link/drivers/udp/src/main/kotlin/Udp.kt link/link.bzl link/BUILD.bazel; do
  touch -t 202001030000 "$src/$f"
  cross
  [ "$rc" -eq 1 ] || fail "a newer $f: exit $rc, not 1"
  echo "$out" | grep 'TEST FAILED' | grep -q "$src/$f" || fail "$f is not named"
  touch -t 202001010000 "$src/$f"
done

# Stale: two sources are newer, the newest is named, with the jar and the build command, in one message.
touch -t 202001030000 "$src/link/core/src/main/kotlin/Core.kt"
touch -t 202001040000 "$src/link/tests/interop/BUILD.bazel"
cross
[ "$rc" -eq 1 ] || fail "a stale jar: exit $rc, not 1"
[ "$(echo "$out" | grep -c 'TEST FAILED')" -eq 1 ] || fail "a stale jar: not one message"
echo "$out" | grep 'TEST FAILED' | grep -q "$src/link/tests/interop/BUILD.bazel" || fail "the newest source is not named"
echo "$out" | grep 'TEST FAILED' | grep -q "$jar" || fail "the jar is not named"
echo "$out" | grep 'TEST FAILED' | grep -q 'bazelisk build //link/tests/interop:peer_deploy.jar) && touch '"$jar" || fail "the command (build, then touch of the jar) is not named"
echo "$out" | grep -q 'TEST OK' && fail "a stale jar ended with TEST OK"
touch "$jar" # what the command does after a build that found the jar up to date: the failure is cleared
cross
[ "$rc" -eq 0 ] || fail "a touched jar: exit $rc"
touch -t 202001020000 "$jar"
touch -t 202001050000 "$src/MODULE.bazel"
cross
echo "$out" | grep -q "$src/MODULE.bazel" || fail "MODULE.bazel is not among the sources"

# The switch: a stale jar is skipped, and counts for nothing.
cross TPP_INTEROP_KOTLIN=skip
[ "$rc" -eq 0 ] || fail "skip with a stale jar: exit $rc"
echo "$out" | grep -q '^SKIPPED' || fail "skip with a stale jar did not say SKIPPED"
touch -t 202001060000 "$jar"  # built again: fresh
cross
[ "$rc" -eq 0 ] || fail "the rebuilt jar: exit $rc"

# Missing: one message with the build command; the switch skips it.
rm "$jar"
cross
[ "$rc" -eq 1 ] || fail "a missing jar: exit $rc, not 1"
echo "$out" | grep 'TEST FAILED' | grep -q 'bazelisk build //link/tests/interop:peer_deploy.jar' || fail "missing: the build command is not named"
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
