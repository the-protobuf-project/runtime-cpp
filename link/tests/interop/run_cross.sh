#!/usr/bin/env bash
# One test of the interop orchestrator against the C peer and the Kotlin peer of runtime-kotlin, in any pairing.
# Usage: run_cross.sh pass|equal A B INTEROP CPEER [interop options...]
#   A and B say what peer runs on that side: c (the C peer) or k (the Kotlin peer: java -jar peer_deploy.jar).
#   pass:  the run must end with "all checks passed".
#   equal: the run with A and B and the run with two C peers, both with --trace, must write the same trace byte for byte (what the two runtimes
#          do on the wire and in their answers is the same).
# The Kotlin peer is built by the other repository (bazelisk build //link/tests/interop:peer_deploy.jar there); it is found at
# TPP_KOTLIN_PEER_JAR, or next to this repository (../runtime-kotlin/bazel-bin/...). When it is not there the test FAILS and says how to build it,
# unless TPP_INTEROP_KOTLIN=skip is set (bazelisk test --test_env=TPP_INTEROP_KOTLIN=skip): then it prints SKIPPED and exits 0, and counts for nothing.
set -u
mode=$1
ka=$2
kb=$3
kinds="$ka$kb"
interop=$4
cpeer=$5
shift 5
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
jar=${TPP_KOTLIN_PEER_JAR:-$here/../../../../runtime-kotlin/bazel-bin/link/tests/interop/peer_deploy.jar}
tmp=${TEST_TMPDIR:-/tmp}

java=""
for candidate in "${TPP_JAVA:-}" "${JAVA_HOME:-/nonexistent}/bin/java" /opt/homebrew/opt/openjdk@21/bin/java "$(command -v java || true)"; do
  if [ -n "$candidate" ] && [ -x "$candidate" ] && "$candidate" -version >/dev/null 2>&1; then java=$candidate; break; fi
done

peer() { # peer KIND: the command line of a peer
  case $1 in
    c) echo "$cpeer" ;;
    k) echo "$java -jar $jar" ;;
  esac
}

if [[ $kinds == *k* ]] && { [ ! -f "$jar" ] || [ -z "$java" ]; }; then
  if [ "${TPP_INTEROP_KOTLIN:-}" = skip ]; then
    echo "SKIPPED: the Kotlin peer is not there ($jar, java '$java'): this test ran nothing"
    exit 0
  fi
  echo "TEST FAILED: no Kotlin peer ($jar) or no java ('$java'). Build it: (cd ../runtime-kotlin && bazelisk build //link/tests/interop:peer_deploy.jar)"
  exit 1
fi

run() { # run A B [options]: the orchestrator with these peers; output on stdout
  local a=$1 b=$2
  shift 2
  "$interop" --a "$(peer "$a")" --b "$(peer "$b")" "$@" 2>&1
}

echo "peers: A=$ka B=$kb (c = C peer $cpeer, k = Kotlin peer $jar)"
extra=()
[ "$mode" = equal ] && extra=(--trace "$tmp/pair.trace")
out=$(run "$ka" "$kb" "$@" "${extra[@]+"${extra[@]}"}")
rc=$?
echo "$out" | cut -c1-600
[ "$rc" -eq 0 ] && echo "$out" | grep -q '^all checks passed' || { echo "TEST FAILED: the run did not end with 'all checks passed' (exit $rc)"; exit 1; }
if [ "$mode" = equal ]; then
  ref=$(run c c "$@" --trace "$tmp/ref.trace")
  echo "$ref" | tail -1
  if ! cmp -s "$tmp/ref.trace" "$tmp/pair.trace"; then
    echo "TEST FAILED: the trace of A=$ka B=$kb differs from the trace of two C peers; first differences:"
    diff "$tmp/ref.trace" "$tmp/pair.trace" | head -20 | cut -c1-200
    exit 1
  fi
  echo "the two traces are identical: $(wc -l < "$tmp/pair.trace") lines"
fi
echo "TEST OK"
