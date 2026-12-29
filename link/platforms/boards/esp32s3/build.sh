#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Builds every build-test project and example of the ESP32-S3 board with ESP-IDF, offline, and ends with a table of what each image holds.
#   usage: build.sh OUTPUT_DIRECTORY        (outside the repository; one folder per project, each with its own sdkconfig and log)
# Projects: the thermometer of link/examples/esp32s3 over Bluetooth (NimBLE) and over UDP (Wi-Fi), each in C++ and in C, over MQTT (Link's own client over lwIP, C++ only) and over the chip's USB socket (serial, C++ only), and the build-test projects of this board
# (examples/cpp, examples/c) and the starter device in C (link/examples/starter/esp32s3) and in C++ (link/examples/starter/cpp/esp32s3), each over Bluetooth and over UDP. They compile and link; this script flashes and runs nothing (what has run on a board is in link/examples/esp32s3/README.md). Nothing is downloaded, installed or written outside OUTPUT_DIRECTORY.
# Environment (no default is a path of a machine; a missing tool ends the script with status 3 and its name):
#   TPP_IDF_PATH      the ESP-IDF directory (v6; it holds tools/cmake/project.cmake); read only, IDF_PATH is set to it
#   TPP_IDF_PYTHON    the python of ESP-IDF's environment (kconfgen, idf_component_manager and the rest of its requirements)
#   TPP_XTENSA_BIN    the directory of xtensa-esp32s3-elf-gcc and its size tool
#   TPP_CMAKE         cmake (default: cmake on PATH)        TPP_NINJA   ninja (default: ninja on PATH)
#   TPP_ESPTOOL_DIR   optional: the directory of the esptool package, put on PYTHONPATH      TPP_ESP_ROM_ELFS   optional: ROM ELF files for gdb (silences a warning)
#   TPP_NANOPB_DIR    the nanopb folder (pb.h and pb_encode.c in it; zlib licence, https://github.com/nanopb/nanopb, 0.4.9.3 tested), for the four starter rows only: they use nanopb,
#                     which is not in this repository and is never downloaded. Default: the folder that user.bazelrc of this repository gives Bazel (common --repo_env=TPP_NANOPB_DIR=...),
#                     so that one setting serves both builds. Without a folder those four rows fail with a message that says so; the other rows do not need it.
# Exit status: 0 all projects built; 1 one or more failed (the table says which); 2 bad arguments; 3 a tool is missing.
set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=../build_common.sh
. "$here/../build_common.sh"

tpp_dir TPP_IDF_PATH "ESP-IDF" tools/cmake/project.cmake
tpp_dir TPP_XTENSA_BIN "the Xtensa toolchain (xtensa-esp32s3-elf-gcc)" xtensa-esp32s3-elf-gcc
tpp_exe TPP_IDF_PYTHON python3
tpp_exe TPP_CMAKE cmake
tpp_exe TPP_NINJA ninja
tpp_out "${1:-}"

# The environment of the build: ESP-IDF in place, no network (a proxy that nobody listens on, no component registry, no pip index), no bytecode written next to the sources.
export IDF_PATH=$TPP_IDF_PATH IDF_COMPONENT_MANAGER=0 PYTHONDONTWRITEBYTECODE=1 PLATFORMIO_OFFLINE=1 PIP_NO_INDEX=1
export HTTP_PROXY=http://127.0.0.1:9 HTTPS_PROXY=http://127.0.0.1:9 http_proxy=http://127.0.0.1:9 https_proxy=http://127.0.0.1:9 NO_PROXY=
[ -z "${TPP_ESPTOOL_DIR:-}" ] || export PYTHONPATH=$TPP_ESPTOOL_DIR
[ -z "${TPP_ESP_ROM_ELFS:-}" ] || export ESP_ROM_ELF_DIR=$TPP_ESP_ROM_ELFS
tool_path="$TPP_XTENSA_BIN:$(dirname "$TPP_CMAKE"):$(dirname "$TPP_NINJA"):$(dirname "$TPP_IDF_PYTHON")"
export PATH="$tool_path:/usr/bin:/bin:/usr/sbin:/sbin"
size="$TPP_XTENSA_BIN/xtensa-esp32s3-elf-size"
[ -x "$size" ] || tpp_die 3 "missing tool: xtensa-esp32s3-elf-size (in TPP_XTENSA_BIN)"

# build NAME PROJECT_DIRECTORY DEFAULTS_FILE...: configures (ESP-IDF's own CMake and Ninja) and builds the ELF of one project in OUTPUT/NAME, then records its row.
build() {
  local name=$1 proj=$2 dir="$TPP_OUT/$1" defaults="" f elf
  shift 2
  for f in "$@"; do defaults="$defaults${defaults:+;}$proj/$f"; done
  export PYTHONPYCACHEPREFIX="$dir/.pycache"
  mkdir -p "$dir"
  # PYTHON_DEPS_CHECKED: idf_tools.py would look for its own python environment under the home directory, which this build does not use.
  tpp_step "$name-configure" "$TPP_CMAKE" -G Ninja -S "$proj" -B "$dir" -DIDF_TARGET=esp32s3 -DPYTHON_DEPS_CHECKED=1 -DPYTHON="$TPP_IDF_PYTHON" \
    -DSDKCONFIG="$dir/sdkconfig" "-DSDKCONFIG_DEFAULTS=$defaults" || return 1
  elf=$("$TPP_IDF_PYTHON" -I -c "import json,sys;print(json.load(open(sys.argv[1]))['project_name'])" "$dir/project_description.json").elf
  tpp_step "$name-build" "$TPP_CMAKE" --build "$dir" --target "$elf" || return 1
  tpp_record "$name" "$dir/$elf" "$dir/${elf%.elf}.map" "$size" "" "" '^\.dram0\.(data|bss)$'
}

# find_nanopb: puts the nanopb folder in nanopb_dir (TPP_NANOPB_DIR, else the line of user.bazelrc); on stderr why and false when there is none.
find_nanopb() {
  local rc="$tpp_repo/user.bazelrc"
  nanopb_dir=${TPP_NANOPB_DIR:-}
  if [ -z "$nanopb_dir" ] && [ -f "$rc" ]; then nanopb_dir=$(sed -n 's/^[^#]*--repo_env=TPP_NANOPB_DIR=\([^ ]*\).*/\1/p' "$rc" | tail -1); fi
  [ -n "$nanopb_dir" ] && [ -f "$nanopb_dir/pb_encode.c" ] && return 0
  echo "build.sh: the starter rows need nanopb (zlib licence, https://github.com/nanopb/nanopb, 0.4.9.3 tested; never downloaded): set TPP_NANOPB_DIR to its folder (it holds pb_encode.c). Now: '${nanopb_dir}'" >&2
  return 1
}

# shellcheck disable=SC2154 # tpp_repo is set by build_common.sh
ex="$tpp_repo/link/examples/esp32s3" test_projects="$tpp_repo/link/platforms/boards/esp32s3/examples" starter="$tpp_repo/link/examples/starter/esp32s3" starter_cpp="$tpp_repo/link/examples/starter/cpp/esp32s3"
# NAME|PROJECT_DIRECTORY|the defaults files of its configuration, in the order of the comment of that project's CMakeLists.txt (Bluetooth is the default; UDP, MQTT, USB and C are added; the C twin has no USB and no MQTT variant).
while IFS='|' read -r name proj defaults; do
  if [ "${name#starter-}" != "$name" ] && ! find_nanopb; then tpp_fail_row "$name"; continue; fi   # the starter rows read the folder from TPP_NANOPB_DIR (nanopb.cmake)
  # shellcheck disable=SC2086 # the defaults are a short list of file names without spaces
  TPP_NANOPB_DIR=${nanopb_dir:-} build "$name" "$proj" $defaults || tpp_fail_row "$name"
done << EOF
thermometer-bluetooth-cpp|$ex|sdkconfig.defaults
thermometer-bluetooth-c|$ex|sdkconfig.defaults sdkconfig.c
thermometer-udp-cpp|$ex|sdkconfig.defaults sdkconfig.udp
thermometer-udp-c|$ex|sdkconfig.defaults sdkconfig.udp sdkconfig.c
thermometer-mqtt-cpp|$ex|sdkconfig.defaults sdkconfig.mqtt
thermometer-usb-cpp|$ex|sdkconfig.defaults sdkconfig.usb
build-test-cpp|$test_projects/cpp|sdkconfig.defaults
build-test-c|$test_projects/c|sdkconfig.defaults
starter-bluetooth-c|$starter|sdkconfig.defaults
starter-udp-c|$starter|sdkconfig.defaults sdkconfig.udp
starter-bluetooth-cpp|$starter_cpp|sdkconfig.defaults
starter-udp-cpp|$starter_cpp|sdkconfig.defaults sdkconfig.udp
EOF
tpp_finish
