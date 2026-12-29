#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Writes the nanopb files of the tests again, into a temporary folder, and compares them byte for byte with the committed copies
# (tests/golden/SET/PATH.golden). With --update the copies are replaced. It also checks that the bytes of tests/vectors.h
# are what protoc --encode writes for the message of the vector.
# Usage: regen.sh [--update] [NANOPB_DIR [PYTHON [STARTER_DESCRIPTOR]]]
#   NANOPB_DIR: the nanopb folder (generator/protoc-gen-nanopb in it), or the variable TPP_NANOPB_DIR.
#   PYTHON: a python3 with the protobuf package, or the variable TPP_NANOPB_PYTHON.
#   STARTER_DESCRIPTOR: thermo.binpb of the starter (default: link/examples/starter/thermo.binpb of the link checkout next to this repository),
#   or the variable TPP_STARTER_DESCRIPTOR. Without it the starter files are not compared. protoc is the variable PROTOC (default protoc).
# Without the nanopb folder and the python it compares nothing, says so and exits 0: nothing is downloaded.
set -u
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
update=0
if [ "${1:-}" = "--update" ]; then update=1; shift; fi
nanopb=${1:-${TPP_NANOPB_DIR:-}}
python=${2:-${TPP_NANOPB_PYTHON:-}}
descriptor=${3:-${TPP_STARTER_DESCRIPTOR:-$here/../../../../../link/examples/starter/thermo.binpb}}
protoc=${PROTOC:-protoc}
if [ -z "$nanopb" ] || [ -z "$python" ]; then
  echo "SKIPPED: the nanopb files were compared with nothing. Give the nanopb folder (zlib licence, https://github.com/nanopb/nanopb, 0.4.9.3 tested)"
  echo "  and a python3 with the protobuf package: regen.sh NANOPB_DIR PYTHON, or TPP_NANOPB_DIR and TPP_NANOPB_PYTHON. Nothing is downloaded."
  exit 0
fi
generator="$nanopb/generator/protoc-gen-nanopb"
if [ ! -f "$generator" ] || [ ! -x "$python" ] || ! command -v "$protoc" > /dev/null; then
  echo "ERROR: need $generator, the python $python and protoc ($protoc)" >&2
  exit 2
fi
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
printf '#!/bin/sh\nPYTHONDONTWRITEBYTECODE=1 exec "%s" "%s" "$@"\n' "$python" "$generator" > "$work/protoc-gen-nanopb"
chmod +x "$work/protoc-gen-nanopb"
mkdir "$work/test" "$work/starter" "$work/bare" "$work/small" "$work/proto_bare" "$work/proto_small"
status=0
"$protoc" --plugin=protoc-gen-nanopb="$work/protoc-gen-nanopb" -I "$here/proto" --nanopb_opt="-I$here/proto" --nanopb_out="$work/test" adapter_test.proto || exit 2
# Two variants of the test proto for the compile tests: bare (no .options file: callback fields, so no TYPE_size) and small (an .options file
# with max_size and max_count below the bounds of the proto: a struct that cannot hold every message).
cp "$here/proto/adapter_test.proto" "$work/proto_bare/"
cp "$here/proto/adapter_test.proto" "$work/proto_small/"
sed -e 's/max_size:17/max_size:5/' -e 's/max_count:5/max_count:2/' "$here/proto/adapter_test.options" > "$work/proto_small/adapter_test.options"
for v in bare small; do
  "$protoc" --plugin=protoc-gen-nanopb="$work/protoc-gen-nanopb" -I "$work/proto_$v" --nanopb_opt="-I$work/proto_$v" --nanopb_out="$work/$v" adapter_test.proto || exit 2
done
sets=(test bare small)
if [ -f "$descriptor" ]; then
  "$protoc" --plugin=protoc-gen-nanopb="$work/protoc-gen-nanopb" --descriptor_set_in="$descriptor" --nanopb_out="$work/starter" \
    --nanopb_opt="-x buf/validate/validate.proto -x google/api/annotations.proto -x google/api/field_behavior.proto" \
    acme/thermo/v1/thermo.proto google/protobuf/duration.proto || exit 2
  sets+=(starter)
else
  echo "NOTE: no $descriptor: the starter files were not compared"
fi
for set in "${sets[@]}"; do
  while IFS= read -r f; do
    path=${f#"$work/$set/"}
    copy="$here/golden/$set/$path.golden"
    if [ "$update" = 1 ]; then
      mkdir -p "$(dirname "$copy")" && cp "$f" "$copy"
    elif ! cmp -s "$f" "$copy"; then
      echo "FAIL: $set/$path differs from its copy; regenerate with: regen.sh --update"
      status=1
    fi
  done < <(find "$work/$set" -type f | sort)
done
# The vector: tests/vector.txtpb is a Sample in text format, and VECTOR_HEX of vectors.h must be what protoc --encode writes for it.
want=$(sed -n 's/^#define VECTOR_HEX "\(.*\)"$/\1/p' "$here/vectors.h")
got=$("$protoc" -I "$here/proto" --encode=tpp.adapter_test.Sample adapter_test.proto < "$here/vector.txtpb" | xxd -p | tr -d '\n')
if [ "$got" != "$want" ]; then echo "FAIL: protoc writes $got for the vector, vectors.h has $want"; status=1; fi
[ $status -eq 0 ] && echo "PASS: ${#sets[@]} sets of nanopb files and the protoc vector agree (update=$update)"
exit $status
