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
# The jar is no input of Bazel, so the test also FAILS, naming the newest source, the jar and the command, when the jar is older than the Kotlin
# sources it is built from: only the folders of kotlin_packages below (src/main/**, BUILD.bazel, *.bzl of each) and MODULE.bazel, in the checkout next
# to this repository or in the folder TPP_KOTLIN_SOURCES. Other folders of that checkout (tests, services, examples) are no input of the jar and never
# count. The command it prints builds the jar and then touches it, so a jar that Bazel found up to date after a source was only touched clears the
# failure. With TPP_INTEROP_KOTLIN=skip a stale jar is SKIPPED like a missing one. Without any sources (a jar from elsewhere and no checkout) one line
# says that freshness was not checked. Tests of this: run_cross_jar_test.sh.
set -u
mode=$1
ka=$2
kb=$3
kinds="$ka$kb"
interop=$4
cpeer=$5
shift 5
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
sibling=$here/../../../../runtime-kotlin
jar=${TPP_KOTLIN_PEER_JAR:-$sibling/bazel-bin/link/tests/interop/peer_deploy.jar}
build="(cd ../runtime-kotlin && bazelisk build //link/tests/interop:peer_deploy.jar) && touch $jar"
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

# The Kotlin packages the peer jar is built from, relative to the checkout of runtime-kotlin. Obtained once, in that checkout, with
#   bazelisk query 'kind("source file", deps(//link/tests/interop:peer_deploy.jar))' --repo_env=ANDROID_HOME=... | grep '^//' | sed 's|:.*||' | sort -u
# A new dependency of the peer (another package in that list) MUST be added here, or a change in it will not make the jar count as stale.
kotlin_packages="link link/core link/drivers/udp link/tests/interop"

newest_source() { # newest_source ROOT: the newest file the Kotlin peer is built from (empty when ROOT has none)
  local f p newest=""
  while IFS= read -r f; do
    if [ -z "$newest" ] || [ "$f" -nt "$newest" ]; then newest=$f; fi
  done < <(for p in $kotlin_packages; do
             find "$1/$p/src/main" -type f 2> /dev/null
             find "$1/$p" -maxdepth 1 -type f \( -name 'BUILD.bazel' -o -name '*.bzl' \) 2> /dev/null
           done
           [ -f "$1/MODULE.bazel" ] && echo "$1/MODULE.bazel")
  echo "$newest"
}

if [[ $kinds == *k* ]]; then
  skip=0
  [ "${TPP_INTEROP_KOTLIN:-}" = skip ] && skip=1
  if [ ! -f "$jar" ] || [ -z "$java" ]; then
    if [ "$skip" = 1 ]; then
      echo "SKIPPED: the Kotlin peer is not there ($jar, java '$java'): this test ran nothing"
      exit 0
    fi
    echo "TEST FAILED: no Kotlin peer ($jar) or no java ('$java'). Build it: $build"
    exit 1
  fi
  root=${TPP_KOTLIN_SOURCES-$sibling} # set (even empty) means exactly that folder
  newest=""
  [ -d "$root" ] && newest=$(newest_source "$root")
  if [ -z "$newest" ]; then
    echo "NOTE: freshness of the Kotlin peer jar ($jar) was not checked: no Kotlin sources found (checkout next to this repository, or TPP_KOTLIN_SOURCES)"
  elif [ "$newest" -nt "$jar" ]; then
    if [ "$skip" = 1 ]; then
      echo "SKIPPED: the Kotlin peer jar ($jar) is older than its newest source ($newest): this test ran nothing"
      exit 0
    fi
    echo "TEST FAILED: the Kotlin peer jar ($jar) is older than its newest source ($newest). Build it again: $build"
    exit 1
  fi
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
if [ "$rc" -ne 0 ] || ! echo "$out" | grep -q '^all checks passed'; then
  echo "TEST FAILED: the run did not end with 'all checks passed' (exit $rc)"
  exit 1
fi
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
