#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The starter device (C or C++, built by Bazel) and the starter host in Rust (the example starter_host of runtime-rs) talk over UDP on 127.0.0.1, on ports that this script
# chooses and gives to both. See README.md.
# Usage: run_starter_rust_cross.sh DEVICE
# The Rust host is a binary of the other repository and no input of Bazel: it is found at TPP_STARTER_RUST_HOST. It is the flag //link/bazel/external:starter_rust_host (bazelisk test --//link/bazel/external:starter_rust_host=PATH), which Bazel gives to the test as TPP_STARTER_RUST_HOST; while the flag is empty Bazel skips the test. Run by hand with the variable unset, the test FAILS with one line that names the flag.
# Set to a file that is not there, or that is older than the sources it is built from, the test FAILS and prints the command that builds it:
#   (cd ../runtime-rs && cargo build --offline -p tpp-link --all-features --example starter_host)   (the binary: target/debug/examples/starter_host)
# The sources are the .rs files of link/src (the library; not src/bin, which holds the interop peer) and of link/examples/starter and link/examples/starter_host.rs, and
# the Cargo.toml, Cargo.lock and link/Cargo.toml, in the Cargo workspace folder of runtime-rs: TPP_RUST_SOURCES (set, even empty, means exactly that folder; the same
# variable as the interop peer), else the nearest parent folder of the binary that holds Cargo.toml and link/examples/starter_host.rs; with neither, one line says
# that freshness was not checked. The run and the check of the transcript are run_starter_cross_common.sh (the same for the Go host, run_starter_go_cross.sh).
set -u
# shellcheck disable=SC2034 # device and label are read by run_starter_cross_common.sh
device=$1
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
host=${TPP_STARTER_RUST_HOST:-}
if [ -z "$host" ]; then
  echo "TEST FAILED: TPP_STARTER_RUST_HOST is not set: bazelisk test --//link/bazel/external:starter_rust_host=PATH_OF_THE_RUST_HOST"
  exit 1
fi

rust_root() { # the Cargo workspace folder of the host ("" when none is known)
  local d
  if [ -n "${TPP_RUST_SOURCES+x}" ]; then echo "$TPP_RUST_SOURCES"; return; fi
  d=$(cd "$(dirname "$host")" 2> /dev/null && pwd -P) || return 0
  while [ "$d" != "/" ]; do
    if [ -f "$d/Cargo.toml" ] && [ -f "$d/link/examples/starter_host.rs" ]; then echo "$d"; return; fi
    d=$(dirname "$d")
  done
}

newest_source() { # newest_source ROOT: the newest file the host is built from, or nothing
  local f newest=""
  while IFS= read -r f; do
    if [ -z "$newest" ] || [ "$f" -nt "$newest" ]; then newest=$f; fi
  done < <(find "$1/link/src" "$1/link/examples/starter" "$1/link/examples/starter_host.rs" -type f -name '*.rs' ! -path '*/src/bin/*' 2> /dev/null
          for f in Cargo.toml Cargo.lock link/Cargo.toml; do [ -f "$1/$f" ] && echo "$1/$f"; done)
  echo "$newest"
}

root=$(rust_root)
build="(cd ${root:-../runtime-rs} && CARGO_INCREMENTAL=0 CARGO_PROFILE_DEV_DEBUG=0 cargo build --offline -p tpp-link --all-features --example starter_host)"
[ "${root:-../runtime-rs}/target/debug/examples/starter_host" != "$host" ] && build="$build && cp ${root:-../runtime-rs}/target/debug/examples/starter_host $host"
if [ ! -x "$host" ]; then
  echo "TEST FAILED: no Rust host ($host). Build it: $build"
  exit 1
fi
newest=""
[ -n "$root" ] && [ -d "$root" ] && newest=$(newest_source "$root")
if [ -z "$newest" ]; then
  echo "NOTE: freshness of the Rust host ($host) was not checked: no Rust sources found (TPP_RUST_SOURCES, or a parent folder of the binary with Cargo.toml)"
elif [ "$newest" -nt "$host" ]; then
  echo "TEST FAILED: the Rust host ($host) is older than its newest source ($newest). Build it again: $build"
  exit 1
fi

label=Rust
# shellcheck source=run_starter_cross_common.sh
. "$here/run_starter_cross_common.sh"
