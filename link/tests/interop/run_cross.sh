#!/usr/bin/env bash
# One test of the interop orchestrator against the C peer and the Kotlin, Go and Rust peers, in any pairing.
# Usage: run_cross.sh pass|equal A B INTEROP CPEER [interop options...]
#   A and B say what peer runs on that side: c (the C peer), k (the Kotlin peer: java -jar peer_deploy.jar), g (the Go peer) or r (the Rust peer): the binaries linkpeer.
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
# The Go peer (runtime-go, link/cmd/linkpeer, TPP_INTEROP_GO) and the Rust peer (runtime-rs, link/src/bin/linkpeer, TPP_INTEROP_RUST) are binaries of other
# repositories and no input of Bazel either. They are found at their variable only (bazelisk test --test_env=TPP_INTEROP_GO=PATH). With the variable unset (or
# "skip") every test with that letter in it prints one SKIPPED line and exits 0: it ran nothing and counts for nothing. With the variable set, a missing binary
# FAILS and prints the build command. The binary is stale, and the test FAILS with the newest source, the binary and the command, when a non-test source file
# of the packages it is built from (go_packages and rust_dirs below, one folder each, no subfolders), or one of the files that name the dependencies (go.mod
# and go.sum; Cargo.toml, Cargo.lock and link/Cargo.toml), is newer. These are looked for in the folder named by TPP_GO_SOURCES (the Go module folder, "link" of
# runtime-go) or TPP_RUST_SOURCES (the Cargo workspace folder of runtime-rs); set, even empty, means exactly that folder. Else the nearest parent folder of the
# binary that holds the marker (go.mod and cmd/linkpeer; Cargo.toml and link/src/bin/linkpeer); with neither, one line says that freshness was not checked.
# Tests of this: run_cross_go_test.sh and run_cross_rust_test.sh.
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
sibling_rs=$here/../../../../runtime-rs
go_peer=${TPP_INTEROP_GO:-}
rust_peer=${TPP_INTEROP_RUST:-}
build="(cd ../runtime-kotlin && bazelisk build //link/tests/interop:peer_deploy.jar) && touch $jar"
tmp=${TEST_TMPDIR:-/tmp}

java=""
for candidate in "${TPP_JAVA:-}" "${JAVA_HOME:-/nonexistent}/bin/java" /opt/homebrew/opt/openjdk@21/bin/java "$(command -v java || true)"; do
  if [ -n "$candidate" ] && [ -x "$candidate" ] && "$candidate" -version >/dev/null 2>&1; then java=$candidate; break; fi
done

peer() { # peer KIND SIDE: the command line of a peer, with the options TPP_PEER_ARGS_A or _B of its side (sec_cross_tests.bzl: --key, --key-id, --wrong-key)
  local opts=${TPP_PEER_ARGS_A:-}
  [ "$2" = b ] && opts=${TPP_PEER_ARGS_B:-}
  case $1 in
    c) echo "$cpeer $opts" ;;
    k) echo "$java -jar $jar $opts" ;;
    g) echo "$go_peer $opts" ;;
    r) echo "$rust_peer $opts" ;;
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
# A new dependency of the peer (another package in that list) MUST be added to go_packages, or a change in it will not make the binary count as stale.
go_packages="cmd/linkpeer internal/peer core wire"
# The Rust folders of the peer, relative to the Cargo workspace folder: the binary, the core, the wire and the files of the library itself (error.rs, lib.rs).
# The peer uses link::core and link::error only. A new module it uses MUST be added here.
rust_dirs="link/src/bin/linkpeer link/src/core link/src/wire link/src"

native_setup() { # native_setup KIND: n_name, n_var, n_srcvar, n_peer, n_dirs, n_ext, n_files, n_marker, n_build (ROOT stands for the source folder) of the Go or the Rust peer
  if [ "$1" = g ]; then
    n_name=Go n_var=TPP_INTEROP_GO n_peer=$go_peer n_dirs=$go_packages n_ext=go n_files="go.mod go.sum" n_marker="go.mod cmd/linkpeer" n_sibling=$sibling_go
    n_srcvar=TPP_GO_SOURCES n_srcset=${TPP_GO_SOURCES+x} n_srcval=${TPP_GO_SOURCES-}
    n_build="(cd ROOT && go build -o $go_peer ./cmd/linkpeer)"
  else
    n_name=Rust n_var=TPP_INTEROP_RUST n_peer=$rust_peer n_dirs=$rust_dirs n_ext=rs n_files="Cargo.toml Cargo.lock link/Cargo.toml" n_marker="Cargo.toml link/src/bin/linkpeer" n_sibling=$sibling_rs
    n_srcvar=TPP_RUST_SOURCES n_srcset=${TPP_RUST_SOURCES+x} n_srcval=${TPP_RUST_SOURCES-}
    n_build="(cd ROOT && CARGO_INCREMENTAL=0 CARGO_PROFILE_DEV_DEBUG=0 cargo build --offline -p tpp-link --all-features --bin linkpeer)"
  fi
}

native_root() { # native_root: the source folder of the peer binary ("" when none is known)
  local d m1 m2
  if [ -n "$n_srcset" ]; then echo "$n_srcval"; return; fi
  read -r m1 m2 <<< "$n_marker"
  d=$(cd "$(dirname "$n_peer")" 2> /dev/null && pwd -P) || return 0
  while [ -n "$d" ] && [ "$d" != / ]; do
    if [ -f "$d/$m1" ] && [ -e "$d/$m2" ]; then echo "$d"; return; fi
    d=$(dirname "$d")
  done
}

newest_native_source() { # newest_native_source ROOT: the newest file the peer is built from (empty when ROOT has none)
  local f p newest=""
  while IFS= read -r f; do
    if [ -z "$newest" ] || [ "$f" -nt "$newest" ]; then newest=$f; fi
  done < <(for p in $n_dirs; do find "$1/$p" -maxdepth 1 -type f -name "*.$n_ext" ! -name "*_test.$n_ext" ! -name "*_tests.$n_ext" 2> /dev/null; done
           for f in $n_files; do [ -f "$1/$f" ] && echo "$1/$f"; done)
  echo "$newest"
}

native_check() { # native_check KIND: skip, a missing binary and a stale binary of the Go (g) or the Rust (r) peer
  local root build newest
  native_setup "$1"
  if [ -z "$n_peer" ] || [ "$n_peer" = skip ]; then
    echo "SKIPPED: $n_var is not set (bazelisk test --test_env=$n_var=PATH_OF_LINKPEER): the $n_name peer is not run, this test ran nothing"
    exit 0
  fi
  root=$(native_root)
  build=${n_build//ROOT/${root:-$n_sibling}}
  # A binary that is not where cargo writes it (the copy in a folder of its own) is copied from there after the build.
  [ "$n_name" = Rust ] && [ "${root:-$n_sibling}/target/debug/linkpeer" != "$n_peer" ] && build="$build && cp ${root:-$n_sibling}/target/debug/linkpeer $n_peer"
  if [ ! -x "$n_peer" ]; then
    echo "TEST FAILED: no $n_name peer ($n_peer). Build it: $build (or build it elsewhere and name that binary in $n_var)"
    exit 1
  fi
  newest=""
  [ -n "$root" ] && [ -d "$root" ] && newest=$(newest_native_source "$root")
  if [ -z "$newest" ]; then
    echo "NOTE: freshness of the $n_name peer ($n_peer) was not checked: no $n_name sources found ($n_srcvar, or a parent folder of the binary)"
  elif [ "$newest" -nt "$n_peer" ]; then
    echo "TEST FAILED: the $n_name peer ($n_peer) is older than its newest source ($newest). Build it again: $build"
    exit 1
  fi
}

[[ $kinds == *g* ]] && native_check g
[[ $kinds == *r* ]] && native_check r

run() { # run A B [options]: the orchestrator with these peers; output on stdout
  local a=$1 b=$2
  shift 2
  "$interop" --a "$(peer "$a" a)" --b "$(peer "$b" b)" "$@" 2>&1
}

echo "peers: A=$ka B=$kb (c = C peer $cpeer, k = Kotlin peer $jar, g = Go peer $go_peer, r = Rust peer $rust_peer); A: $(peer "$ka" a) B: $(peer "$kb" b)"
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
