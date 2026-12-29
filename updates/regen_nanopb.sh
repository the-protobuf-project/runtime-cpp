#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Writes the nanopb files of the updates messages again with nanopb's generator and compares them byte for byte with the copies in golden/updates_nanopb (PATH.golden).
# The options files are the plugin's (golden/updates_nanopb/.../NAME.options.golden) and are what nanopb reads. With --update the copies are replaced.
# Usage: regen_nanopb.sh [--update] [NANOPB_DIR [PYTHON [DESCRIPTOR]]]
#   NANOPB_DIR: the nanopb folder (generator/protoc-gen-nanopb in it), or TPP_NANOPB_DIR.  PYTHON: a python3 with the protobuf package, or TPP_NANOPB_PYTHON.
#   DESCRIPTOR: updates.binpb of the link checkout next to this repository, or TPP_UPDATES_DESCRIPTOR.  protoc is the variable PROTOC (default protoc).
# Without the nanopb folder or the python it compares nothing, says so and exits 0: nothing is downloaded. nanopb 0.4.9.3 is the version of the copies.
set -u
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
update=0
if [ "${1:-}" = "--update" ]; then update=1; shift; fi
nanopb=${1:-${TPP_NANOPB_DIR:-}}
python=${2:-${TPP_NANOPB_PYTHON:-}}
descriptor=${3:-${TPP_UPDATES_DESCRIPTOR:-$here/../../link/updates/updates.binpb}}
protoc=${PROTOC:-protoc}
if [ -z "$nanopb" ] || [ -z "$python" ]; then
  echo "SKIPPED: the nanopb files of updates were compared with nothing. Give the nanopb folder and a python3 with the protobuf package (regen_nanopb.sh NANOPB_DIR PYTHON)."
  exit 0
fi
generator="$nanopb/generator/protoc-gen-nanopb"
if [ ! -f "$generator" ] || [ ! -x "$python" ] || [ ! -f "$descriptor" ] || ! command -v "$protoc" > /dev/null; then
  echo "ERROR: need $generator, the python $python, the descriptor set $descriptor and protoc ($protoc)" >&2
  exit 2
fi
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
copies="$here/golden/updates_nanopb"
printf '#!/bin/sh\nPYTHONDONTWRITEBYTECODE=1 exec "%s" "%s" "$@"\n' "$python" "$generator" > "$work/protoc-gen-nanopb"
chmod +x "$work/protoc-gen-nanopb"
mkdir -p "$work/options/tpp/updates/v1" "$work/out"
for n in calls transfer types; do cp "$copies/tpp/updates/v1/$n.options.golden" "$work/options/tpp/updates/v1/$n.options"; done
"$protoc" --plugin=protoc-gen-nanopb="$work/protoc-gen-nanopb" --descriptor_set_in="$descriptor" --nanopb_out="$work/out" \
  --nanopb_opt="-I$work/options -x buf/validate/validate.proto -x google/api/annotations.proto -x google/api/field_behavior.proto" \
  tpp/updates/v1/types.proto tpp/updates/v1/calls.proto tpp/updates/v1/transfer.proto tpp/updates/v1/enums.proto google/protobuf/duration.proto 2> /dev/null || exit 2
status=0
for f in tpp/updates/v1/{types,calls,transfer,enums}.pb.{c,h} google/protobuf/duration.pb.{c,h}; do
  if [ "$update" = 1 ]; then
    cp "$work/out/$f" "$copies/$f.golden"
  elif ! cmp -s "$work/out/$f" "$copies/$f.golden"; then
    echo "FAIL: $f differs from its copy; regenerate with: regen_nanopb.sh --update"
    status=1
  fi
done
[ $status -eq 0 ] && echo "OK: the nanopb files of updates equal their copies"
exit $status
