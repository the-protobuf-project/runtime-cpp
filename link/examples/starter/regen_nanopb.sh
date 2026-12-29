#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Writes the nanopb files of the starter again, into a temporary folder, with nanopb's generator, and compares them byte for byte with the copies in golden/starter_nanopb
# (PATH.golden). The options file of the copies is the one that nanopb reads (--nanopb_opt=-I), so a change of it shows in the files. With --update the copies are replaced.
# With the plugin of the link repository (PLUGIN, a protoc-gen-link) it also writes the options file again, from the proto, and compares that too.
# Usage: regen_nanopb.sh [--update] [NANOPB_DIR [PYTHON [DESCRIPTOR]]]
#   NANOPB_DIR: the nanopb folder (generator/protoc-gen-nanopb in it), or the variable TPP_NANOPB_DIR.
#   PYTHON: a python3 with the protobuf package, or the variable TPP_NANOPB_PYTHON.
#   DESCRIPTOR: thermo.binpb of the starter (default: examples/starter/thermo.binpb of the link checkout next to this repository), or the variable TPP_STARTER_DESCRIPTOR.
#   protoc is the variable PROTOC (default protoc); PLUGIN (optional) the variable TPP_LINK_PLUGIN.
# Without the nanopb folder or the python it compares nothing, says so and exits 0: nothing is downloaded. nanopb 0.4.9.3 is the version of the copies.
set -u
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
update=0
if [ "${1:-}" = "--update" ]; then update=1; shift; fi
nanopb=${1:-${TPP_NANOPB_DIR:-}}
python=${2:-${TPP_NANOPB_PYTHON:-}}
link=$(cd "$here/../../../../link" 2> /dev/null && pwd)
descriptor=${3:-${TPP_STARTER_DESCRIPTOR:-$link/examples/starter/thermo.binpb}}
protoc=${PROTOC:-protoc}
plugin=${TPP_LINK_PLUGIN:-}
if [ -z "$nanopb" ] || [ -z "$python" ]; then
  echo "SKIPPED: the nanopb files of the starter were compared with nothing. Give the nanopb folder (zlib licence, https://github.com/nanopb/nanopb, 0.4.9.3 tested)"
  echo "  and a python3 with the protobuf package: regen_nanopb.sh NANOPB_DIR PYTHON, or TPP_NANOPB_DIR and TPP_NANOPB_PYTHON. Nothing is downloaded."
  exit 0
fi
generator="$nanopb/generator/protoc-gen-nanopb"
if [ ! -f "$generator" ] || [ ! -x "$python" ] || [ ! -f "$descriptor" ] || ! command -v "$protoc" > /dev/null; then
  echo "ERROR: need $generator, the python $python, the descriptor set $descriptor and protoc ($protoc)" >&2
  exit 2
fi
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
copies="$here/golden/starter_nanopb"
options=acme/thermo/v1/thermo.options
status=0
printf '#!/bin/sh\nPYTHONDONTWRITEBYTECODE=1 exec "%s" "%s" "$@"\n' "$python" "$generator" > "$work/protoc-gen-nanopb"
chmod +x "$work/protoc-gen-nanopb"
mkdir -p "$work/options/$(dirname "$options")" "$work/out"
if [ -n "$plugin" ]; then   # the options file from the proto: the same run as docs/nanopb.md step 1, role and api do not change it
  start="$link/examples/starter"
  "$protoc" --plugin=protoc-gen-link="$plugin" --descriptor_set_in="$descriptor" --link_out="$work/options" --link_opt=target=nanopb,config="$start/link.yaml" \
    acme/thermo/v1/thermo.proto || exit 2
else
  cp "$copies/$options.golden" "$work/options/$options"
fi
if ! cmp -s "$work/options/$options" "$copies/$options.golden"; then
  echo "FAIL: $options differs from its copy; regenerate with: regen_nanopb.sh --update"
  status=1
fi
"$protoc" --plugin=protoc-gen-nanopb="$work/protoc-gen-nanopb" --descriptor_set_in="$descriptor" --nanopb_out="$work/out" \
  --nanopb_opt="-I$work/options -x buf/validate/validate.proto -x google/api/annotations.proto -x google/api/field_behavior.proto" \
  acme/thermo/v1/thermo.proto google/protobuf/duration.proto 2> /dev/null || exit 2
for f in acme/thermo/v1/thermo.pb.h acme/thermo/v1/thermo.pb.c google/protobuf/duration.pb.h google/protobuf/duration.pb.c; do
  if [ "$update" = 1 ]; then
    cp "$work/out/$f" "$copies/$f.golden"
  elif ! cmp -s "$work/out/$f" "$copies/$f.golden"; then
    echo "FAIL: $f differs from its copy; regenerate with: regen_nanopb.sh --update"
    status=1
  fi
done
[ "$update" = 1 ] && [ -n "$plugin" ] && cp "$work/options/$options" "$copies/$options.golden"
from="the copy"
[ -n "$plugin" ] && from="the plugin"
[ $status -eq 0 ] && echo "PASS: the 4 files of nanopb and the options file equal their copies (update=$update, the options file is from $from)"
exit $status
