#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The starter device (C or C++, built by Bazel) and the starter host in Go (the binary starter_host of runtime-go) talk over UDP on 127.0.0.1, on ports that this script
# chooses and gives to both. See README.md.
# Usage: run_starter_go_cross.sh DEVICE [bounds]   (bounds: the case of the starter README, the host is started with -case bounds)
# The Go host is a binary of the other repository and no input of Bazel: it is found at TPP_STARTER_GO_HOST. It is the flag //link/bazel/external:starter_go_host (bazelisk test --//link/bazel/external:starter_go_host=PATH), which Bazel gives to the test as TPP_STARTER_GO_HOST; while the flag is empty Bazel skips the test. Run by hand with the variable unset, the test FAILS with one line that names the flag.
# Set to a file that is not there, or that is older than the sources it is built from, the test FAILS and prints the command that builds it:
#   (cd ../runtime-go/link/examples && go build -o BINARY ./starter/cmd/starter_host)
# The sources are the non-test .go files of the packages the binary is built from (go_packages below, one folder each, no subfolders) and the go.mod and go.sum of
# the link module, of its examples and of examples/_gen, in the folder of the Go module "link" of runtime-go: TPP_GO_SOURCES (set, even empty, means exactly that
# folder), else the nearest parent folder of the binary that holds go.mod and examples/starter/cmd/starter_host; with neither, one line says that freshness was not
# checked. The run and the check of the transcript are run_starter_cross_common.sh (the same for the Rust host, run_starter_rust_cross.sh).
set -u
# shellcheck disable=SC2034 # device and label are read by run_starter_cross_common.sh
device=$1
# shellcheck disable=SC2034 # case_name is read by run_starter_cross_common.sh
case_name=${2:-phases}
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
host=${TPP_STARTER_GO_HOST:-}
if [ -z "$host" ]; then
  echo "TEST FAILED: TPP_STARTER_GO_HOST is not set: bazelisk test --//link/bazel/external:starter_go_host=PATH_OF_THE_GO_HOST"
  exit 1
fi
# The Go packages the host is built from, relative to the Go module folder "link". Obtained once, there, with
#   (cd examples && go list -deps ./starter/cmd/starter_host) | sed -n 's|^github.com/the-protobuf-project/runtime-go/link/||p'
# (and "." for the module itself).
go_packages=". wire core transport codec/protobuf udp examples/starter/cmd/starter_host examples/starter/host examples/starter/generated/host/acme/thermo/v1/link examples/starter/generated/host/link examples/_gen/acme/thermo/v1"

go_root() { # the Go module folder "link" of the host ("" when none is known)
  local d
  if [ -n "${TPP_GO_SOURCES+x}" ]; then echo "$TPP_GO_SOURCES"; return; fi
  d=$(cd "$(dirname "$host")" 2> /dev/null && pwd -P) || return 0
  while [ "$d" != "/" ]; do
    if [ -f "$d/go.mod" ] && [ -d "$d/examples/starter/cmd/starter_host" ]; then echo "$d"; return; fi
    d=$(dirname "$d")
  done
}

newest_source() { # newest_source ROOT: the newest file the host is built from, or nothing
  local f newest=""
  while IFS= read -r f; do
    if [ -z "$newest" ] || [ "$f" -nt "$newest" ]; then newest=$f; fi
  done < <(for p in $go_packages; do find "$1/$p" -maxdepth 1 -type f -name '*.go' ! -name '*_test.go' 2> /dev/null; done
          for f in go.mod go.sum examples/go.mod examples/go.sum examples/_gen/go.mod examples/_gen/go.sum; do [ -f "$1/$f" ] && echo "$1/$f"; done)
  echo "$newest"
}

root=$(go_root)
build="(cd ${root:-../runtime-go/link}/examples && go build -o $host ./starter/cmd/starter_host)"
if [ ! -x "$host" ]; then
  echo "TEST FAILED: no Go host ($host). Build it: $build"
  exit 1
fi
newest=""
[ -n "$root" ] && [ -d "$root" ] && newest=$(newest_source "$root")
if [ -z "$newest" ]; then
  echo "NOTE: freshness of the Go host ($host) was not checked: no Go sources found (TPP_GO_SOURCES, or a parent folder of the binary with go.mod)"
elif [ "$newest" -nt "$host" ]; then
  echo "TEST FAILED: the Go host ($host) is older than its newest source ($newest). Build it again: $build"
  exit 1
fi

label=Go
# shellcheck source=run_starter_cross_common.sh
. "$here/run_starter_cross_common.sh"
