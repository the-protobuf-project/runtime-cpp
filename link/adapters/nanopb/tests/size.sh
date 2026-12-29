#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Prints the Cortex-M4 -Os text (bytes) of what the adapter adds for the starter's messages, next to nanopb's own: one C message, five C messages, one C++ message, the
# three files of nanopb and the generated messages. It needs an Arm GNU toolchain (the prefix of gcc, for example .../bin/arm-none-eabi) and the nanopb folder.
# Usage: size.sh NANOPB_DIR ARM_GCC_PREFIX      (nothing is written outside a temporary folder)
set -eu
nanopb=${1:?usage: size.sh NANOPB_DIR ARM_GCC_PREFIX}
prefix=${2:?usage: size.sh NANOPB_DIR ARM_GCC_PREFIX}
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for f in acme/thermo/v1/thermo.pb.h acme/thermo/v1/thermo.pb.c google/protobuf/duration.pb.h google/protobuf/duration.pb.c; do
  mkdir -p "$work/gen/$(dirname "$f")" && cp "$here/golden/starter/$f.golden" "$work/gen/$f"
done
flags=(-mcpu=cortex-m4 -mthumb -Os -ffunction-sections -fdata-sections -ffreestanding -I"$nanopb" -I"$here/../include" -I"$here/../../../include" -I"$here" -I"$work/gen")
cd "$work"
for f in pb_common pb_encode pb_decode; do "$prefix-gcc" "${flags[@]}" -std=c11 -c "$nanopb/$f.c" -o "$f.o"; done
"$prefix-gcc" "${flags[@]}" -std=c11 -c gen/acme/thermo/v1/thermo.pb.c -o messages.o
"$prefix-gcc" "${flags[@]}" -std=c11 -c gen/google/protobuf/duration.pb.c -o duration.o
"$prefix-gcc" "${flags[@]}" -std=c11 -DTPP_STARTER_ONE -c "$here/starter_codecs.c" -o adapter_c_one_message.o
"$prefix-gcc" "${flags[@]}" -std=c11 -c "$here/starter_codecs.c" -o adapter_c_five_messages.o
"$prefix-g++" "${flags[@]}" -std=c++20 -fno-exceptions -fno-rtti -c "$here/starter_codecs.cc" -o adapter_cpp_one_message.o
"$prefix-size" ./*.o
