<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# What it costs

The core allocates nothing, starts no thread and reads no clock. A `Link<Limits>` holds all of its memory, and its size is known at compile time. The size of the C core is guarded: the budgets are in [`checks.conf`](../../link/checks.conf), and CI fails when the code is over them.

> [!NOTE]
> Not measured again: every figure on this page is from the repository's earlier README and its commits, with the dates given. Measuring needs Bazel and the Arm and RISC-V GNU toolchains, and `tools/size_report.sh` fetches one. Not tried here.

Code means text from `size -B` of the libraries of the core, GCC at `-Os -ffunction-sections` (arm-none-eabi-gcc 13.2.1, riscv-none-elf-gcc 13.2.0), streaming and counters on, no data and no bss, measured on 2026-12-27 at commit `ae96e81`.

| Build of the core | Code, streaming | Code, `--@tpp_runtime_cc.link//:streaming=false` | Budget | Headroom |
| --- | --- | --- | --- | --- |
| Cortex-M4 | 21,495 bytes | 18,555 bytes | 24,576 bytes | 3,081 bytes |
| Cortex-M4 with FPU | 21,487 bytes | 18,545 bytes | 24,576 bytes | 3,089 bytes |
| Cortex-M33 | 21,489 bytes | 18,555 bytes | 24,576 bytes | 3,087 bytes |
| Cortex-M0+ | 21,893 bytes | 18,931 bytes | 24,576 bytes | 2,683 bytes |
| RISC-V rv32imc | 28,545 bytes | 24,207 bytes | 32,768 bytes (a proposal) | 4,223 bytes |
| RISC-V rv32imac | 28,545 bytes | 24,207 bytes | 32,768 bytes (a proposal) | 4,223 bytes |

The 24 KB budget is the decision for Cortex-M4 and is used for every Arm config. RISC-V has its own budget, a proposal of the specification. The stack of the deepest entry point (`tpp_link_receive`), summed along the call graph from `-fstack-usage` (the library's own frames; callbacks, interrupts and libc are not in it):

| Build of the core | Stack | Budget |
| --- | --- | --- |
| Cortex-M4, M4F, M33 | 532 bytes | 576 bytes |
| Cortex-M0+ | 596 bytes | 640 bytes |
| RISC-V rv32imc, rv32imac | 608 bytes | 640 bytes |

```sh
tools/size_report.sh link cortex_m4   # text of the core against its budget; exit 1 when over
tools/stack_report.sh --cross cortex_m4 link   # deepest stack against its budget; exit 1 when over
BUDGET_PERCENT=85 tools/size_report.sh link cortex_m4   # the negative control: budgets at 85%, the run must fail
```

Streaming calls cost 2,940 bytes of code on Cortex-M4 (4,338 on rv32imc) and no data or bss: the counters of a stream live in the call entries, 8 bytes more in each. The C++ layer is header-only and adds what you instantiate: 2 slots of 48 bytes (on a 64-bit machine) for each entry of `max_calls`, none without a window, and one entry of 12 bytes and `min(scratch, max_message)` rounded up to 4 for each of `Limits::parked`. A build without streaming still holds the four public streaming functions that `functions.h` promises in every build (they answer `UNSUPPORTED`); what they cost against a core with no streaming code at all was not measured, and that build has no budget or guard. The hub is a library of its own: 572 bytes on Cortex-M4 (464 without streaming), 716 on rv32imc, 40 bytes of state on a 64-bit machine.

Leave out what you don't use: `--@tpp_runtime_cc.link//:calls=false`, `--@tpp_runtime_cc.link//:stream=false`, `--@tpp_runtime_cc.link//:streaming=false` (needs calls) and `--@tpp_runtime_cc.link//:counters=false` in Bazel, or `-DTPP_LINK_CALLS=OFF`, `-DTPP_LINK_STREAM=OFF`, `-DTPP_LINK_STREAMING=OFF` and `-DTPP_LINK_COUNTERS=OFF` in CMake.

With Link's own protection (`--@tpp_runtime_cc.link//:security=true`): the core is 25,705 bytes on Cortex-M4 (21,495 without), 224 bytes more state for each link and 576 bytes of stack on the receive path (532 without); on rv32imac 33,829 against 28,549 bytes and 624 against 608 bytes of stack (measured on 2026-12-28, same toolchains). The hand-over queue that a Bluetooth stack's callbacks put into has a lock-free form and, for a CPU without lock-free 32-bit atomics (Cortex-M0, M0+, RISC-V without the A extension), a form with a critical section that the platform supplies in two functions (`tpp_link_critical_enter` and `_leave`; [who supplies them](../../link/platforms/ports.md)):

| Queue (text bytes, GCC `-Os`) | Cortex-M4 | Cortex-M33 | Cortex-M0+ | rv32imac | rv32imc |
| --- | --- | --- | --- | --- | --- |
| Lock-free | 472 | 464 | not possible | 552 | not possible |
| Lock variant | 532 | 532 | 514 | 664 | 664 |
| Hook (`@tpp_runtime_cc.link//platforms:critical`, interrupt mask) | 14 | 14 | 14 | 18 | 18 |

`--@tpp_runtime_cc.link//drivers/shared:lock=true` forces the lock variant for every Bazel target. On a board, Link is part of an image that also holds ESP-IDF, FreeRTOS and the Bluetooth or Wi-Fi stack. The six images of the thermometer for the ESP32-S3 (built, never flashed with these; measured on 2026-12-28 with ESP-IDF 6.1.0, `xtensa-esp32s3-elf-gcc` 15.2.0, macOS):

| Image of the thermometer | Code and constants | Initialised data | Static RAM | Of which Link |
| --- | --- | --- | --- | --- |
| Bluetooth (NimBLE), C++ | 371,803 bytes | 91,312 bytes | 27,324 bytes | 26,610 bytes |
| Bluetooth (NimBLE), C | 368,483 bytes | 91,196 bytes | 26,252 bytes | 28,071 bytes |
| UDP over Wi-Fi, C++ | 640,052 bytes | 124,936 bytes | 41,040 bytes | 22,546 bytes |
| UDP over Wi-Fi, C | 636,464 bytes | 124,836 bytes | 42,736 bytes | 23,860 bytes |
| MQTT over Wi-Fi (Link's own client), C++ | 647,820 bytes | 125,160 bytes | 44,032 bytes | 29,632 bytes |
| Serial over the USB socket, C++ | 160,783 bytes | 54,520 bytes | 19,152 bytes | 23,363 bytes |

"Static RAM" is data, bss and the reserved stacks and heap; "Of which Link" is the input sections of `libtpp_link*.a` in the map. The projects are [`examples/esp32s3`](../../link/examples/esp32s3), built by [`build.sh`](../../link/platforms/boards/esp32s3/build.sh); it makes the ELF files and flashes and runs nothing.

## The benchmark program

[`benches`](../../link/benches) prints one Markdown table of a clean pair in memory. It does not write the result files of [benchmarks-format.md](https://github.com/the-protobuf-project/link/blob/main/docs/benchmarks-format.md). What is measured, and under which label, is in [benchmarks.md](https://github.com/the-protobuf-project/link/blob/main/docs/benchmarks.md).

```sh
cd link && bazelisk run -c opt //benches:bench
```

> [!NOTE]
> Not tried: this command.
