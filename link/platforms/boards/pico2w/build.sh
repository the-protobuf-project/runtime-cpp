#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Builds every build-test project and example of the Raspberry Pi Pico 2 W board (RP2350, FreeRTOS, Pico SDK) and ends with a table of what each image holds.
#   usage: build.sh OUTPUT_DIRECTORY        (outside the repository; one folder per project)
# Projects: examples/serial (UART), examples/udp (lwIP over the radio) and examples/bluetooth (BTstack over the radio) of this board. They compile and link (picotool is
# not used: no UF2 is made); none of them was flashed or run. Nothing is downloaded, installed or written outside OUTPUT_DIRECTORY. Licence: the UDP and Bluetooth
# projects use the Pico SDK's radio driver and BTstack, which are optional targets of this board (tpp_link_udp, tpp_link_btstack); nothing of either is copied here.
# Environment (no default is a path of a machine; a missing tool ends the script with status 3 and its name):
#   TPP_PICO_SDK         the Pico SDK directory (v2; it holds external/pico_sdk_import.cmake and, in lib/, the submodules that the radio and BTstack need)
#   TPP_FREERTOS_KERNEL  the FreeRTOS-Kernel directory (it holds portable/ThirdParty/Community-Supported-Ports/GCC/RP2350_ARM_NTZ)
#   TPP_ARM_GCC_BIN      the directory of an Arm GNU compiler for bare metal (arm-none-eabi-gcc, or another triple such as arm-zephyr-eabi-gcc) and its size tool
#   TPP_CMAKE            cmake (default: cmake on PATH)    TPP_NINJA   ninja (default: ninja on PATH)
#   TPP_PYTHON           python3 (default: python3 on PATH), which the SDK's BTstack step runs; a host C compiler (cc on PATH) builds the SDK's pioasm
# Exit status: 0 all projects built; 1 one or more failed (the table says which); 2 bad arguments; 3 a tool is missing.
set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=../build_common.sh
. "$here/../build_common.sh"

tpp_dir TPP_PICO_SDK "the Pico SDK" external/pico_sdk_import.cmake
tpp_dir TPP_FREERTOS_KERNEL "FreeRTOS-Kernel" portable/ThirdParty/Community-Supported-Ports/GCC/RP2350_ARM_NTZ
tpp_dir TPP_ARM_GCC_BIN "an Arm GNU compiler (a *-gcc in TPP_ARM_GCC_BIN)"
for gcc in "$TPP_ARM_GCC_BIN"/*-gcc; do break; done # the first compiler there; the pattern itself, which is not executable, when there is none
[ -x "$gcc" ] || tpp_die 3 "missing tool: an Arm GNU compiler (*-gcc in $TPP_ARM_GCC_BIN)"
size="${gcc%gcc}size"
triple=$(basename "${gcc%-gcc}") # arm-none-eabi, arm-zephyr-eabi, ...: the SDK looks for the compiler by it
[ -x "$size" ] || tpp_die 3 "missing tool: $(basename "$size") (in TPP_ARM_GCC_BIN)"
tpp_exe TPP_CMAKE cmake
tpp_exe TPP_NINJA ninja
tpp_exe TPP_PYTHON python3
tpp_out "${1:-}"

tool_path="$(dirname "$TPP_CMAKE"):$(dirname "$TPP_NINJA"):$(dirname "$TPP_PYTHON")"
export PATH="$tool_path:/usr/bin:/bin:/usr/sbin:/sbin" PICO_TOOLCHAIN_PATH=$TPP_ARM_GCC_BIN PYTHONDONTWRITEBYTECODE=1
export HTTP_PROXY=http://127.0.0.1:9 HTTPS_PROXY=http://127.0.0.1:9 http_proxy=http://127.0.0.1:9 https_proxy=http://127.0.0.1:9 NO_PROXY=

# build NAME PROJECT_DIRECTORY: configures (the SDK's CMake and Ninja) and builds one project in OUTPUT/NAME, then records its row.
build() {
  local name=$1 proj=$2 dir="$TPP_OUT/$1" elf
  mkdir -p "$dir"
  tpp_step "$name-configure" "$TPP_CMAKE" -G Ninja -S "$proj" -B "$dir" -DPICO_BOARD=pico2_w -DPICO_GCC_TRIPLE="$triple" -DPICO_SDK_PATH="$TPP_PICO_SDK" -DCMAKE_MAKE_PROGRAM="$TPP_NINJA" \
    -DFREERTOS_KERNEL_PATH="$TPP_FREERTOS_KERNEL" -DPICO_NO_PICOTOOL=1 -DPython3_EXECUTABLE="$TPP_PYTHON" -DCMAKE_BUILD_TYPE=Release || return 1
  tpp_step "$name-build" "$TPP_CMAKE" --build "$dir" || return 1
  for elf in "$dir"/link_pico2w_*.elf; do break; done
  [ -f "$elf" ] || { echo "build.sh: $name: no ELF in $dir" >&2; return 1; }
  tpp_record "$name" "$elf" "${elf%.elf}.map" "$size" '^\.(text|rodata|ARM\.exidx|binary_info|flash_end)$' '^\.(data|tdata)$' \
    '^\.(data|tdata|bss|tbss|ram_vector_table|uninitialized_data|heap|stack1_dummy|stack_dummy|scratch_x|scratch_y|persistent_data)$'
}

# shellcheck disable=SC2154 # tpp_repo is set by build_common.sh
projects="$tpp_repo/link/platforms/boards/pico2w/examples"
for name in serial udp bluetooth; do
  build "$name" "$projects/$name" || tpp_fail_row "$name"
done
tpp_finish
