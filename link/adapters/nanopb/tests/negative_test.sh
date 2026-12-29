#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The compile-time check of the adapter fires: a struct that cannot hold every message of the proto does not compile, in C and in C++.
# A message of adapter_test.proto has the bound 140 (docs/generator.md section 8) and nanopb's Sample_size is 143. Cases: a bound up to 143 compiles; 144 fails;
# an .options file with max_size and max_count below the bounds (the "small" copy, Sample_size 98) fails; a proto without an .options file (the "bare" copy,
# callback fields, so no Sample_size) fails. The compiler is $CC and $CXX (default cc and c++); the files are only parsed.
# Usage: negative_test.sh PB.H NANOPB.H LINK.H CODEC.HPP BARE_PB.H SMALL_PB.H PB.H (paths of the files in the runfiles; negative.c and negative.cc are next to this script)
set -u
nanopb=$(dirname "$1")
adapter=$(dirname "$(dirname "$(dirname "$2")")")
core=$(dirname "$(dirname "$3")")
bare=$(dirname "$5")
small=$(dirname "$6")
good=$(dirname "$7")
here=$(cd "$(dirname "$0")" && pwd)
src=$here/tests # Bazel runs a copy of this script in the folder above its source
[ -f "$src/negative.c" ] || src=$here
status=0
try() { # LANGUAGE GENDIR BOUND EXPECT(ok or a text of the error)
  local lang=$1 gen=$2 bound=$3 want=$4 out rc
  if [ "$lang" = c ]; then
    out=$(${CC:-cc} -std=c11 -fsyntax-only -DBOUND="$bound" -I"$nanopb" -I"$adapter" -I"$core" -I"$gen" "$src/negative.c" 2>&1)
  else
    out=$(${CXX:-c++} -std=c++20 -fsyntax-only -DBOUND="$bound" -I"$nanopb" -I"$adapter" -I"$core" -I"$gen" "$src/negative.cc" 2>&1)
  fi
  rc=$?
  if [ "$want" = ok ] && [ $rc -eq 0 ]; then echo "PASS: $lang bound $bound compiles ($gen)"
  elif [ "$want" != ok ] && [ $rc -ne 0 ] && [[ "$out" == *"$want"* ]]; then echo "PASS: $lang bound $bound does not compile ($gen): $want"
  else echo "FAIL: $lang bound $bound, expected $want, exit $rc"; echo "$out" | head -8; status=1; fi
}
for lang in c cpp; do
  try $lang "$good" 140 ok
  try $lang "$good" 143 ok
  try $lang "$good" 144 "is below the generated bound"
  try $lang "$small" 140 "is below the generated bound"
  try $lang "$bare" 140 "Sample_size"
done
exit $status
