#!/usr/bin/env bash
# One test of the interop orchestrator against the C peer and the Kotlin peer of runtime-kotlin, in any pairing.
# Usage: run_cross.sh pass|equal A B INTEROP CPEER [interop options...]
#   A and B say what peer runs on that side: c (the C peer), k (the Kotlin peer: java -jar peer_deploy.jar) or g (the Go peer: the binary linkpeer).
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
# The Go peer (runtime-go, link/cmd/linkpeer) is a binary of the other repository and no input of Bazel either. It is found at TPP_INTEROP_GO
# (bazelisk test --test_env=TPP_INTEROP_GO=PATH). With the variable unset (or "skip") every test with a g in it prints one SKIPPED line and exits 0: it ran
# nothing and counts for nothing. With the variable set, a missing binary FAILS and prints the go build command. The binary is stale, and the test FAILS with the newest source, the binary and the command,
# when a non-test .go file of the packages it is built from (go_packages below, one folder each, no subfolders), or go.mod or go.sum, is newer. These
# are looked for in the Go module folder (the "link" folder of runtime-go) named by TPP_GO_SOURCES (set, even empty, means exactly that folder), else
# the nearest parent folder of the binary that holds go.mod and cmd/linkpeer (go build ./cmd/linkpeer in that folder writes linkpeer into it); with
# neither, one line says that freshness was not checked. Tests of this: run_cross_go_test.sh.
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
sibling_go=$here/../../../../runtime-go/link
go_env=${TPP_INTEROP_GO:-}
go_peer=$go_env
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
    g) echo "$go_peer" ;;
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

# The Go packages the peer binary is built from, relative to the Go module folder. Obtained once, there, with
#   go list -deps ./cmd/linkpeer | sed -n 's|^github.com/the-protobuf-project/runtime-go/link/||p' | sort -u
# A new dependency of the peer (another package in that list) MUST be added here, or a change in it will not make the binary count as stale.
go_packages="cmd/linkpeer internal/peer core wire"

go_root() { # go_root: the Go module folder of the peer binary ("" when none is known)
  local d
  if [ -n "${TPP_GO_SOURCES+x}" ]; then echo "$TPP_GO_SOURCES"; return; fi
  d=$(cd "$(dirname "$go_peer")" 2> /dev/null && pwd -P) || return 0
  while [ -n "$d" ] && [ "$d" != / ]; do
    if [ -f "$d/go.mod" ] && [ -d "$d/cmd/linkpeer" ]; then echo "$d"; return; fi
    d=$(dirname "$d")
  done
}

newest_go_source() { # newest_go_source ROOT: the newest file the Go peer is built from (empty when ROOT has none)
  local f p newest=""
  while IFS= read -r f; do
    if [ -z "$newest" ] || [ "$f" -nt "$newest" ]; then newest=$f; fi
  done < <(for p in $go_packages; do find "$1/$p" -maxdepth 1 -type f -name '*.go' ! -name '*_test.go' 2> /dev/null; done
           for f in go.mod go.sum; do [ -f "$1/$f" ] && echo "$1/$f"; done)
  echo "$newest"
}

if [[ $kinds == *g* ]]; then
  if [ -z "$go_env" ] || [ "$go_env" = skip ]; then
    echo "SKIPPED: TPP_INTEROP_GO is not set (bazelisk test --test_env=TPP_INTEROP_GO=PATH_OF_LINKPEER): the Go peer is not run, this test ran nothing"
    exit 0
  fi
  root=$(go_root)
  gobuild="(cd ${root:-$sibling_go} && go build -o $go_peer ./cmd/linkpeer)"
  if [ ! -x "$go_peer" ]; then
    echo "TEST FAILED: no Go peer ($go_peer). Build it: $gobuild (or build it elsewhere and name that binary in TPP_INTEROP_GO)"
    exit 1
  fi
  newest=""
  [ -n "$root" ] && [ -d "$root" ] && newest=$(newest_go_source "$root")
  if [ -z "$newest" ]; then
    echo "NOTE: freshness of the Go peer ($go_peer) was not checked: no Go sources found (TPP_GO_SOURCES, or a parent folder of the binary with go.mod)"
  elif [ "$newest" -nt "$go_peer" ]; then
    echo "TEST FAILED: the Go peer ($go_peer) is older than its newest source ($newest). Build it again: $gobuild"
    exit 1
  fi
fi

run() { # run A B [options]: the orchestrator with these peers; output on stdout
  local a=$1 b=$2
  shift 2
  "$interop" --a "$(peer "$a")" --b "$(peer "$b")" "$@" 2>&1
}

echo "peers: A=$ka B=$kb (c = C peer $cpeer, k = Kotlin peer $jar, g = Go peer $go_peer)"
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
