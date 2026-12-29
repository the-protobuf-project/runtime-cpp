#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Builds the FreeRTOS OS port (link/platforms/os/freertos/os.c) with the upstream kernel for a Cortex-M3 and runs its test in QEMU (machine
# mps2-an385), without hardware. The test runs four times: with the tick counter starting just below its wrap (2^32) and just below the turn of its
# top bit (2^31), so that the 64-bit clock is checked at both, each with the tick on (configUSE_TICKLESS_IDLE 0, the first configuration) and with tickless
# idle (TPP_TEST_TICKLESS=1, the second: the idle task stops the tick and sleeps, test_tickless.c compares the clock with a free-running counter of the board).
# QEMU exits with the test's status; a time limit ends a hung run as a failure.
#
# Environment (all three are required; nothing is searched for or downloaded):
#   FREERTOS_KERNEL_PATH  the FreeRTOS-Kernel directory (V11 or later; portable/GCC/ARM_CM3 must be in it)
#   CROSS_COMPILE         the prefix of the Arm GNU tools, e.g. /opt/gcc/bin/arm-none-eabi-  (the compiler is ${CROSS_COMPILE}gcc)
#   QEMU                  the path of qemu-system-arm (machine mps2-an385)
# Optional: TPP_QEMU_BUILD_DIR (default: a new directory of mktemp; keep it outside the repository), TPP_TIME_LIMIT (seconds per run, 60),
#   TPP_HANDOVER_C (the source of the hand-over queue; default link/drivers/shared/handover.c; when it does not exist the queue is not tested),
#   EXTRA_CFLAGS (more flags for the files of the test and of the port, not for the kernel).
# test_wake.c also runs tpp_link_conn_wake from interrupts (hooks.c of the conn layer and wait.c of the memory driver are built with it; no link core is needed).
# Exit status: 0 the test passed; 1 the test failed (its status, printed); 2 the build failed; 3 a tool is missing (said on stderr, never a
# silent pass); 4 the time limit ended a run.
set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
repo=$(cd "$here/../../../../.." && pwd)
port="$here/.."

missing=0
need() { # need <what> <path> <is-a-directory-or-an-executable>
  if [ -z "$2" ]; then echo "run.sh: $1 is not set" >&2; missing=1
  elif [ "$3" = dir ] && [ ! -d "$2" ]; then echo "run.sh: $1=$2 is not a directory" >&2; missing=1
  elif [ "$3" = exe ] && [ ! -x "$2" ]; then echo "run.sh: $1: $2 is not executable" >&2; missing=1; fi
}
need FREERTOS_KERNEL_PATH "${FREERTOS_KERNEL_PATH:-}" dir
if [ -n "${FREERTOS_KERNEL_PATH:-}" ] && [ ! -f "${FREERTOS_KERNEL_PATH}/portable/GCC/ARM_CM3/port.c" ]; then
  echo "run.sh: FREERTOS_KERNEL_PATH has no portable/GCC/ARM_CM3/port.c" >&2; missing=1; fi
need "CROSS_COMPILE (the compiler)" "${CROSS_COMPILE:+${CROSS_COMPILE}gcc}" exe
need QEMU "${QEMU:-}" exe
[ "$missing" -eq 0 ] || exit 3

k="$FREERTOS_KERNEL_PATH"; cc="${CROSS_COMPILE}gcc"; limit="${TPP_TIME_LIMIT:-60}"
build="${TPP_QEMU_BUILD_DIR:-$(mktemp -d "${TMPDIR:-/tmp}/tpp-freertos-qemu.XXXXXX")}"
case "$build/" in "$repo"/*) echo "run.sh: the build directory must be outside the repository: $build" >&2; exit 3;; esac
handover="${TPP_HANDOVER_C:-$repo/link/drivers/shared/handover.c}"
mkdir -p "$build" || exit 2

machine=(-mcpu=cortex-m3 -mthumb -O1 -g -ffunction-sections -fdata-sections)
# Our files: the repository's flags, warnings are errors. The kernel is upstream code: its own flags, no -Werror.
ours=(-std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror ${EXTRA_CFLAGS:-})
inc=(-I"$here" -isystem "$k/include" -isystem "$k/portable/GCC/ARM_CM3" -I"$repo" -I"$repo/link/include")
srcs=("$port/os.c" "$here"/test_*.c "$here/board.c" "$here/startup.c" "$repo/link/drivers/conn/hooks.c" "$repo/link/drivers/memory/wait.c")
defs=()
if [ -f "$handover" ]; then srcs+=("$handover"); defs+=(-DTPP_TEST_HANDOVER); fi

run_one() { # run_one <name> <initial tick> <tickless: 0 or 1>
  local name=$1 dir="$build/$1" objs=() f
  mkdir -p "$dir"
  for f in tasks list portable/GCC/ARM_CM3/port; do
    $cc "${machine[@]}" "${inc[@]}" -DTPP_TEST_INITIAL_TICK="$2" -DTPP_TEST_TICKLESS="$3" -c "$k/$f.c" -o "$dir/$(basename "$f").o" 2> "$dir/kernel.log" || { cat "$dir/kernel.log"; return 2; }
    objs+=("$dir/$(basename "$f").o")
  done
  for f in "${srcs[@]}"; do
    $cc "${machine[@]}" "${ours[@]}" "${inc[@]}" "${defs[@]}" -DTPP_TEST_INITIAL_TICK="$2" -DTPP_TEST_TICKLESS="$3" -c "$f" -o "$dir/$(basename "$f" .c)-$(basename "$(dirname "$f")").o" || return 2
    objs+=("$dir/$(basename "$f" .c)-$(basename "$(dirname "$f")").o")
  done
  $cc "${machine[@]}" -nostartfiles -Wl,--gc-sections -Wl,-Map,"$dir/test.map" -T "$here/link.ld" "${objs[@]}" -lc -lgcc -o "$dir/test.elf" || return 2
  echo "run.sh: $name: running $dir/test.elf (tick count at boot $2, tickless idle $3)"
  : > "$dir/timeout"; rm -f "$dir/timeout"
  # -icount with sleep=off: the virtual clock does not wait for the host, so the run is quick and the same every time.
  "$QEMU" -machine mps2-an385 -cpu cortex-m3 -nographic -monitor none -serial stdio -icount shift=0,sleep=off \
    -semihosting-config enable=on,target=native -kernel "$dir/test.elf" > "$dir/out.log" 2>&1 &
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

status=0
for v in "wrap32 0xFFFFFED4u 0" "wrap31 0x7FFFFED4u 0" "tickless32 0xFFFFFED4u 1" "tickless31 0x7FFFFED4u 1"; do
  read -r vname vtick vtickless <<< "$v"
  run_one "$vname" "$vtick" "$vtickless"; rc=$?
  [ "$rc" -eq 0 ] || { status=$rc; break; }
done
[ "$status" -eq 0 ] && echo "run.sh: PASS (4 runs in $build)"
exit "$status"
