#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Builds every build-test project and example of the nRF52840 DK board (Zephyr) and ends with a table of what each image holds.
#   usage: build.sh OUTPUT_DIRECTORY        (outside the repository; one folder per project, and the cache of Zephyr's own tools)
# Projects: examples/serial (UART) and examples/bluetooth (Zephyr's host) of this board, as the Link module of link/platforms/zephyr builds them. They compile and link; none
# of them was flashed or run. (The OS port and the hand-over queue also run in QEMU: link/platforms/os/zephyr/qemu/run.sh.) Nothing is downloaded, installed or written
# outside OUTPUT_DIRECTORY (Zephyr's user cache is put there too).
# Environment (no default is a path of a machine; a missing tool ends the script with status 3 and its name):
#   TPP_ZEPHYR_BASE     the Zephyr directory (v4; it holds cmake/modules/zephyr_default.cmake)
#   TPP_ZEPHYR_SDK      the Zephyr SDK (its arm-zephyr-eabi compiler)
#   TPP_ZEPHYR_MODULES  the modules that Zephyr needs for this board, a ;-separated list of directories (modules/hal/cmsis_6 and modules/hal/nordic)
#   TPP_PYTHON          python3 with Zephyr's requirements (pyyaml, pykwalify, pyelftools; default: python3 on PATH)
#   TPP_CMAKE           cmake (default: cmake on PATH)    TPP_NINJA   ninja (default: ninja on PATH)    TPP_DTC   the device tree compiler (default: dtc on PATH)
# Exit status: 0 all projects built; 1 one or more failed (the table says which); 2 bad arguments; 3 a tool is missing.
set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=../build_common.sh
. "$here/../build_common.sh"

tpp_dir TPP_ZEPHYR_BASE "Zephyr" cmake/modules/zephyr_default.cmake
tpp_dir TPP_ZEPHYR_SDK "the Zephyr SDK" gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-gcc
size="$TPP_ZEPHYR_SDK/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-size"
[ -x "$size" ] || tpp_die 3 "missing tool: arm-zephyr-eabi-size (in the Zephyr SDK)"
tpp_exe TPP_PYTHON python3
tpp_exe TPP_CMAKE cmake
tpp_exe TPP_NINJA ninja
tpp_exe TPP_DTC dtc
[ -n "${TPP_ZEPHYR_MODULES:-}" ] || tpp_die 3 "missing tool: the Zephyr modules (set TPP_ZEPHYR_MODULES to a ;-separated list of directories)"
IFS=';' read -r -a modules <<< "$TPP_ZEPHYR_MODULES"
for module in "${modules[@]}"; do [ -d "$module" ] || tpp_die 3 "missing tool: the Zephyr module $module (TPP_ZEPHYR_MODULES)"; done
"$TPP_PYTHON" -c 'import yaml, pykwalify, elftools' 2> /dev/null || tpp_die 3 "missing tool: python3 with pyyaml, pykwalify and pyelftools (TPP_PYTHON)"
tpp_out "${1:-}"

tool_path="$(dirname "$TPP_CMAKE"):$(dirname "$TPP_NINJA"):$(dirname "$TPP_PYTHON"):$(dirname "$TPP_DTC")"
export PATH="$tool_path:/usr/bin:/bin:/usr/sbin:/sbin" ZEPHYR_BASE=$TPP_ZEPHYR_BASE ZEPHYR_SDK_INSTALL_DIR=$TPP_ZEPHYR_SDK ZEPHYR_TOOLCHAIN_VARIANT=zephyr PYTHONDONTWRITEBYTECODE=1

# build NAME PROJECT_DIRECTORY: configures (Zephyr's CMake and Ninja) and builds one project in OUTPUT/NAME, then records its row.
build() {
  local name=$1 proj=$2 dir="$TPP_OUT/$1"
  mkdir -p "$dir"
  tpp_step "$name-configure" "$TPP_CMAKE" -G Ninja -S "$proj" -B "$dir" -DBOARD=nrf52840dk/nrf52840 -DZEPHYR_MODULES="$TPP_ZEPHYR_MODULES" -DUSER_CACHE_DIR="$TPP_OUT/cache" \
    -DPython3_EXECUTABLE="$TPP_PYTHON" -DDTC="$TPP_DTC" -DCMAKE_MAKE_PROGRAM="$TPP_NINJA" || return 1
  tpp_step "$name-build" "$TPP_CMAKE" --build "$dir" || return 1
  tpp_record "$name" "$dir/zephyr/zephyr.elf" "$dir/zephyr/zephyr.map" "$size"
}

# shellcheck disable=SC2154 # tpp_repo is set by build_common.sh
projects="$tpp_repo/link/platforms/boards/nrf52840dk/examples"
for name in serial bluetooth; do
  build "$name" "$projects/$name" || tpp_fail_row "$name"
done
tpp_finish
