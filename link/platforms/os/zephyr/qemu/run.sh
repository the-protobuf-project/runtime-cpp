#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Builds the Zephyr OS port (link/platforms/os/zephyr/os.c) and the hand-over queue with the Link module for the board qemu_cortex_m3 (a Cortex-M3, machine
# lm3s6965evb) and runs the test in QEMU, without hardware. It runs twice: with a kernel tick of 1000 Hz and of 32768 Hz (the RTC of a nRF52840), so that
# the waits are checked at a millisecond and below it. QEMU exits with the test's status (semihosting); a time limit ends a hung run as a failure.
#
# Environment (nothing is searched for or downloaded; cmake, ninja and a python3 with Zephyr's requirements must be on PATH):
#   ZEPHYR_BASE             the Zephyr directory (v4.x)
#   ZEPHYR_SDK_INSTALL_DIR  the Zephyr SDK (its arm-zephyr-eabi compiler)
#   TPP_ZEPHYR_MODULES      the modules Zephyr needs, as a ;-separated list of directories (for this board: modules/hal/cmsis_6)
#   QEMU                    the path of qemu-system-arm
# Optional: TPP_QEMU_BUILD_DIR (default: a new directory of mktemp; outside the repository), TPP_TIME_LIMIT (seconds per run, 120),
#   TPP_QEMU_BREAK=wake: build with the wake broken (a copy of os.c in the build directory, the k_sem_give of the wake removed) and expect the test to FAIL:
#   the exit status is then 0 when the test caught it (a failed check, the watchdog or the time limit) and 1 when it still passed.
# Exit status: 0 the test passed (or, with TPP_QEMU_BREAK, caught the break); 1 the test failed (its status, printed) or did not catch the break; 2 the build
# failed; 3 a tool is missing (said on stderr, never a silent pass); 4 the time limit ended a run.
set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
repo=$(cd "$here/../../../../.." && pwd)

missing=0
need() { # need <what> <path> <dir|exe>
  if [ -z "$2" ]; then echo "run.sh: $1 is not set" >&2; missing=1
  elif [ "$3" = dir ] && [ ! -d "$2" ]; then echo "run.sh: $1=$2 is not a directory" >&2; missing=1
  elif [ "$3" = exe ] && [ ! -x "$2" ]; then echo "run.sh: $1: $2 is not executable" >&2; missing=1; fi
}
need ZEPHYR_BASE "${ZEPHYR_BASE:-}" dir
need ZEPHYR_SDK_INSTALL_DIR "${ZEPHYR_SDK_INSTALL_DIR:-}" dir
need QEMU "${QEMU:-}" exe
[ -n "${TPP_ZEPHYR_MODULES:-}" ] || { echo "run.sh: TPP_ZEPHYR_MODULES is not set" >&2; missing=1; }
IFS=';' read -r -a mods <<< "${TPP_ZEPHYR_MODULES:-}"
for m in "${mods[@]}"; do [ -d "$m" ] || { echo "run.sh: module $m is not a directory" >&2; missing=1; }; done
for tool in cmake ninja python3; do command -v "$tool" > /dev/null || { echo "run.sh: $tool is not on PATH" >&2; missing=1; }; done
[ "$missing" -eq 0 ] && { python3 -c 'import yaml, pykwalify, elftools' 2> /dev/null || { echo "run.sh: python3 lacks pyyaml, pykwalify or pyelftools (Zephyr's requirements)" >&2; missing=1; }; }
[ "$missing" -eq 0 ] || exit 3

limit="${TPP_TIME_LIMIT:-120}"
build="${TPP_QEMU_BUILD_DIR:-$(mktemp -d "${TMPDIR:-/tmp}/tpp-zephyr-qemu.XXXXXX")}"
case "$build/" in "$repo"/*) echo "run.sh: the build directory must be outside the repository: $build" >&2; exit 3;; esac
mkdir -p "$build" || exit 2
export ZEPHYR_TOOLCHAIN_VARIANT=zephyr

os_source=()
if [ "${TPP_QEMU_BREAK:-}" = wake ]; then
  sed 's/k_sem_give(&z->sem);/(void)z;/' "$here/../os.c" > "$build/os_broken.c"
  cmp -s "$here/../os.c" "$build/os_broken.c" && { echo "run.sh: the break did not change os.c (its wake moved?)" >&2; exit 2; }
  os_source=(-DTPP_LINK_OS_SOURCE="$build/os_broken.c")
elif [ -n "${TPP_QEMU_BREAK:-}" ]; then echo "run.sh: TPP_QEMU_BREAK is wake or empty" >&2; exit 3; fi

run_one() { # run_one <name> <ticks per second>
  local name=$1 dir="$build/$1"
  mkdir -p "$dir"
  cmake -GNinja -S "$here" -B "$dir/b" -DBOARD=qemu_cortex_m3 -DZEPHYR_MODULES="${TPP_ZEPHYR_MODULES}" -DUSER_CACHE_DIR="$dir/cache" \
    -DCONFIG_SYS_CLOCK_TICKS_PER_SEC="$2" "${os_source[@]}" > "$dir/build.log" 2>&1 && ninja -C "$dir/b" >> "$dir/build.log" 2>&1 || { tail -40 "$dir/build.log"; return 2; }
  echo "run.sh: $name: running $dir/b/zephyr/zephyr.elf (kernel tick $2 Hz)"
  rm -f "$dir/timeout"
  # -icount with sleep=off: the virtual clock does not wait for the host, so the run is quick and the same every time.
  "$QEMU" -machine lm3s6965evb -cpu cortex-m3 -nographic -monitor none -serial stdio -icount shift=0,sleep=off \
    -semihosting-config enable=on,target=native -kernel "$dir/b/zephyr/zephyr.elf" > "$dir/out.log" 2>&1 &
  local pid=$!
  ( sleep "$limit"; touch "$dir/timeout"; kill -9 "$pid" 2> /dev/null ) &
  local wd=$!
  { wait "$pid"; } 2> /dev/null; local rc=$?
  kill "$wd" 2> /dev/null; { wait "$wd"; } 2> /dev/null
  cat "$dir/out.log"
  if [ -e "$dir/timeout" ]; then echo "run.sh: $name: TIMEOUT after ${limit}s (a hung run is a failure)" >&2; return 4; fi
  if [ "$rc" -ne 0 ]; then echo "run.sh: $name: FAIL, QEMU exit status $rc" >&2; return 1; fi
  grep -q '^RESULT PASS' "$dir/out.log" || { echo "run.sh: $name: no RESULT PASS line" >&2; return 1; }
}

if [ -n "${TPP_QEMU_BREAK:-}" ]; then
  run_one broken 1000; rc=$?
  case "$rc" in
    1|4) echo "run.sh: BITES: the test caught the broken wake (status $rc)"; exit 0;;
    0) echo "run.sh: the test PASSED with the wake broken: it does not bite" >&2; exit 1;;
    *) exit "$rc";;
  esac
fi
status=0
for v in "tick1000 1000" "tick32768 32768"; do
  run_one ${v% *} "${v#* }"; rc=$?
  [ "$rc" -eq 0 ] || { status=$rc; break; }
done
[ "$status" -eq 0 ] && echo "run.sh: PASS (2 runs in $build)"
exit "$status"
