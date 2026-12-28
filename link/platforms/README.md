# Add a board

How to port the platform layer of Link to a board that is not here yet. It is for someone who has a fourth board and wants the application source of
[`link/examples/thermometer`](../examples/thermometer/device.hpp) to run on it unchanged.

> **Status: draft.** Four boards have a folder: `host` (a computer), `esp32s3`, `pico2w` and `nrf52840dk`. Only the `esp32s3` has run anything on hardware: Bluetooth, serial over its USB socket and UDP over Wi-Fi. The other
> two boards compile and link; what else ran is on a computer and in QEMU. The [table](#what-was-verified) says which.

## The three parts

Each layer knows only the one below it. The platform layer is three independent parts, so a new board is mostly files. The core, the conn layer
([`drivers/conn`](../drivers/conn)) and the drivers ([`udp`](../drivers/udp), [`serial`](../drivers/serial), [`bluetooth`](../drivers/bluetooth)) do not change.

| Part | Folder | What it is |
| --- | --- | --- |
| OS port | [`os`](os) | A clock and a signal, nothing else. One source per OS, chosen by the build. |
| Stack port | [`stacks`](stacks) | The one small interface between a driver and a vendor library: sockets, UART or Bluetooth. |
| Board | [`boards`](boards) | Pins, the nonce source and the build files, nothing else. |

<p align="center"><img src="../../docs/assets/platform-parts.svg" alt="Your code, the core and the drivers are the same on every board; the build picks the OS port, the stack ports and the board." width="900"></p>

Which ones a fourth board needs depends on what already exists:

| Your board | You write |
| --- | --- |
| Runs an OS port that exists (posix, freertos, zephyr) and a stack port for each transport you want | A board folder only |
| Has a serial HAL, a Bluetooth stack or a sockets library that no port covers | A stack port, and a board folder |
| Runs an OS that has no port | An OS port, and the rest as above |

The boards that exist, and the ports each one uses:

| Board | OS port | Sockets | UART | Bluetooth |
| --- | --- | --- | --- | --- |
| `host` | [`posix`](os/posix) | [`posix.h`](stacks/sockets/posix.h) | [`termios`](stacks/uart/termios) | none: the stub answers `UNSUPPORTED` |
| `esp32s3` | [`freertos`](os/freertos), ESP-IDF flavour | [`lwip.h`](stacks/sockets/lwip.h) | [`esp-idf`](stacks/uart/esp-idf) | [`nimble`](stacks/bluetooth/nimble) |
| `pico2w` | [`freertos`](os/freertos), plain FreeRTOS | [`lwip.h`](stacks/sockets/lwip.h), optional | [`pico`](stacks/uart/pico) | [`btstack`](stacks/bluetooth/btstack), optional |
| `nrf52840dk` | [`zephyr`](os/zephyr) | none: [`udp_stub.c`](boards/nrf52840dk/udp_stub.c) answers `UNSUPPORTED` | [`zephyr`](stacks/uart/zephyr) | [`zephyr`](stacks/bluetooth/zephyr) |

A driver whose stack port a board lacks still builds there: its `Connect` and `Use` return `UNSUPPORTED`.

### A board

The contract is [`board.h`](boards/host/board.h). The drivers find it as `"board.h"` through the include path that your build files set.

```c
#define TPP_BOARD_NONCE tpp_board_nonce
uint32_t tpp_board_nonce(void *user);
extern const tpp_board_uart tpp_board_uarts[];
extern const uint32_t tpp_board_uart_count;
```

From `boards/host/board.h`. You write:

| What | Notes |
| --- | --- |
| `TPP_BOARD_NONCE` and `tpp_board_nonce` | Four fresh bytes from a real source, never 0. Returns 0 for "no value now". Define the macro as `NULL` when the board has no real source. |
| `tpp_board_uarts` and `tpp_board_uart_count` | The UARTs by number, with their pins (-1: not used) and baud rate. The array has one unused entry after the real ones. 0 on `host`. |
| Build files | In the protocol of the board's SDK: see [how an application picks its board](#how-an-application-picks-its-board). |
| `board_config.h` | Optional. `esp32s3` and `pico2w` keep their settings there. |
| An example and a `build.sh` | Every board has an `examples` folder and a script that builds it. |

Copy from: [`esp32s3`](boards/esp32s3) (ESP-IDF), [`pico2w`](boards/pico2w) (Pico SDK) or [`nrf52840dk`](boards/nrf52840dk) (Zephyr), whichever has your SDK. Its
`board.c` and the top of its `board.h` say what the nonce can and cannot know.

The test that must pass is the build script of the board. `host` has unit tests of its nonce, [`board_test.cc`](boards/host/board_test.cc) and
[`board_fail_test.cc`](boards/host/board_fail_test.cc); the other three have none, and their scripts compile and link their examples:

```sh
bazelisk test //link/platforms:board_test //link/platforms:board_fail_test
link/platforms/boards/esp32s3/build.sh ../build-esp32s3
```

Run the second from the root of the repository; the argument is a directory outside it. Each script reads its tools from the environment, finds nothing by itself and
downloads nothing. A missing tool ends it with status 3 and names it. The other statuses are 0 (all built), 1 (a project failed: the table it ends with says which) and 2 (bad arguments).

| Script | Must be set | Optional, or found on `PATH` when unset |
| --- | --- | --- |
| [`boards/esp32s3/build.sh`](boards/esp32s3/build.sh) | `TPP_IDF_PATH`, `TPP_XTENSA_BIN` | `TPP_IDF_PYTHON` (the Python of ESP-IDF's environment), `TPP_CMAKE`, `TPP_NINJA`, `TPP_ESPTOOL_DIR`, `TPP_ESP_ROM_ELFS` |
| [`boards/pico2w/build.sh`](boards/pico2w/build.sh) | `TPP_PICO_SDK`, `TPP_FREERTOS_KERNEL`, `TPP_ARM_GCC_BIN` | `TPP_CMAKE`, `TPP_NINJA`, `TPP_PYTHON` |
| [`boards/nrf52840dk/build.sh`](boards/nrf52840dk/build.sh) | `TPP_ZEPHYR_BASE`, `TPP_ZEPHYR_SDK`, `TPP_ZEPHYR_MODULES` | `TPP_PYTHON`, `TPP_CMAKE`, `TPP_NINJA`, `TPP_DTC` |

`TPP_IDF_PATH` is the ESP-IDF directory (it holds `tools/cmake/project.cmake`), `TPP_XTENSA_BIN` the directory of `xtensa-esp32s3-elf-gcc`, `TPP_PICO_SDK` the Pico SDK, `TPP_FREERTOS_KERNEL` the
FreeRTOS-Kernel, `TPP_ARM_GCC_BIN` the directory of an Arm GNU compiler, `TPP_ZEPHYR_BASE` Zephyr, `TPP_ZEPHYR_SDK` its SDK and `TPP_ZEPHYR_MODULES` a
`;`-separated list of module directories. The top of each script has the exact requirements. Each script ends with a table of what every image holds.

### A stack port

A driver uses nothing of the system but its port. A port is chosen by the build, not by a table of function pointers, and keeps all its state in
caller storage.

| Stack | Contract | You write | Copy from | Test |
| --- | --- | --- | --- | --- |
| Sockets, for UDP | [`stacks/sockets/posix.h`](stacks/sockets/posix.h) | The `tpp_sock_*` calls and the `TPP_SOCK_*` error names, as macros and the inline `tpp_sock_poll`, `tpp_sock_poll_out` (whether a non-blocking connect is over: `getpeername` is no answer to that on lwIP) and `tpp_sock_poll_wake` (a poll that the application's signal ends too: one poll on a computer, slices of `TPP_LWIP_WAKE_SLICE_MS` on lwIP). The build defines `TPP_SOCKETS_H` as the quoted path of your header. | [`lwip.h`](stacks/sockets/lwip.h) | The UDP tests run the driver over `posix.h`: `bazelisk test //link/drivers/udp/...`. A new header has no test of its own. |
| UART, for serial | [`stacks/uart/uart.h`](stacks/uart/uart.h) | `tpp_uart_open`, `_adopt`, `_read`, `_write`, `_wait`, `_wake`, `_set_wake`, `_close`, `_handle` and `_error`. State fits `TPP_UART_BYTES` (32). | [`esp-idf`](stacks/uart/esp-idf), [`pico`](stacks/uart/pico) or [`zephyr`](stacks/uart/zephyr) | `bazelisk test //link/platforms:uart_test //link/drivers/serial/...` runs the termios port and the driver over a pty. |
| Bluetooth, peripheral role | [`drivers/bluetooth/port.h`](../drivers/bluetooth/port.h) | `tpp_bt_port_register`, `_bind`, `_start`, `_stop`, `_notify`, `_disconnect` and `_error`; and the callbacks that call `tpp_bt_post`. State fits `TPP_BT_PORT_BYTES` (64). | [`nimble`](stacks/bluetooth/nimble), [`btstack`](stacks/bluetooth/btstack) or [`zephyr`](stacks/bluetooth/zephyr) | `bazelisk test //link/drivers/bluetooth/...` runs the binding against a fake stack. |
| CAN, for the CAN driver | [`stacks/can/can.h`](stacks/can/can.h) | `tpp_can_open`, `_adopt`, `_filters`, `_write`, `_next`, `_abort`, `_recover`, `_wait`, `_caps`, `_now_ms` and `_close`. State fits `TPP_CAN_BYTES` (64). **Not run on any controller**: see [the CAN ports](#the-can-ports). | [`stacks/can/esp-idf`](stacks/can/esp-idf), [`zephyr`](stacks/can/zephyr) or [`socketcan`](stacks/can/socketcan) | `bazelisk test //link/drivers/can/...` runs the driver over the simulated bus [`stacks/can/sim`](stacks/can/sim) |
| MQTT, for the MQTT driver | [`stacks/mqtt/mqtt.h`](stacks/mqtt/mqtt.h) | The table `tpp_mqtt_ops` (`struct_size` and `abi_version` first): `connect`, `subscribe`, `publish`, `ack`, `next`, `wait`, `wake`, `disconnect`, `close`, `now_ms`; events as `tpp_mqtt_event`. A client that keeps no outbox and no offline queue, and sends the PUBACK only when `ack` says. The client of our own, [`stacks/mqtt/client`](stacks/mqtt/client), is the one that was run (plain TCP over the sockets port). **The ports for esp-mqtt and Zephyr were not run**: see [the MQTT ports](#the-mqtt-ports). | [`esp-idf`](stacks/mqtt/esp-idf) or [`zephyr`](stacks/mqtt/zephyr) | `bazelisk test //link/drivers/mqtt/...` runs the driver over a scripted port and, with `--//tools/external:mqtt_broker=PATH`, against a broker process on 127.0.0.1 (docs/mqtt.md section 6) |

The UART contract, from `stacks/uart/uart.h`:

```c
int32_t tpp_uart_open(tpp_uart *u, const char *name);
int32_t tpp_uart_adopt(tpp_uart *u, int handle);
int32_t tpp_uart_read(tpp_uart *u, uint8_t *buf, uint32_t cap, uint32_t *len);
int32_t tpp_uart_write(tpp_uart *u, const uint8_t *data, uint32_t len, uint32_t *taken);
int32_t tpp_uart_wait(tpp_uart *u, uint64_t until_ms);
int32_t tpp_uart_wake(tpp_uart *u);                          /* ends a wait that sleeps, or the next one: any task and interrupt (api.md section 7.2) */
void tpp_uart_set_wake(tpp_uart *u, tpp_os_signal *wake);    /* the application's signal, for a port with none of its own; NULL: none */
void tpp_uart_close(tpp_uart *u);
int tpp_uart_handle(const tpp_uart *u);
int tpp_uart_error(const tpp_uart *u);
```

The Bluetooth contract, from `drivers/bluetooth/port.h`:

```c
int32_t tpp_bt_post(tpp_bt_sink *sink, uint8_t kind, uint8_t generation, int32_t value, const uint8_t *bytes, uint16_t len);
int32_t tpp_bt_port_register(tpp_bt_port *port, uint32_t encrypted);
int32_t tpp_bt_port_bind(tpp_bt_port *port, tpp_bt_sink *sink);
int32_t tpp_bt_port_start(tpp_bt_port *port, const char *name);
void tpp_bt_port_stop(tpp_bt_port *port);
int32_t tpp_bt_port_notify(tpp_bt_port *port, const uint8_t *unit, uint32_t len);
int32_t tpp_bt_port_disconnect(tpp_bt_port *port);
int32_t tpp_bt_port_error(const tpp_bt_port *port);
```

The fake stack is [`fake_port.cc`](../drivers/bluetooth/test/fake_port.cc): a port that a test drives as a central would. Read it next to your own port. The binding
[`machine.c`](../drivers/bluetooth/machine.c) turns the records that `tpp_bt_post` queues into events and units, and its tests do not need your stack. The parts of the
NimBLE and BTstack ports that need no stack are tested on a computer too: `//link/platforms/stacks/bluetooth/nimble:layout_test` and
`//link/platforms/stacks/bluetooth/btstack:layout_test`. The port itself, on all three stacks, only compiles.

### An OS port

The contract is [`os/os.h`](os/os.h): a clock and a signal. A signal is how a task sleeps until bytes may be there or a time has come, and how another task or an
interrupt wakes it. One source per OS; its state fits `TPP_OS_SIGNAL_BYTES` (64) and each port static-asserts it.

```c
uint64_t tpp_os_now_ms(void);
int32_t tpp_os_signal_init(tpp_os_signal *s);
void tpp_os_signal_deinit(tpp_os_signal *s);
int32_t tpp_os_signal_wait(tpp_os_signal *s, uint64_t until_ms);
void tpp_os_signal_wake(tpp_os_signal *s);
void tpp_os_signal_wake_from_isr(tpp_os_signal *s);
```

From `os/os.h`. Write those six. A wake that finds nobody waiting is kept, so the next wait returns at once; wakes coalesce; a wait may return early, and the
caller checks again. `tpp_os_signal_wake` must be right in a task and in an interrupt handler (it is what `tpp_link_conn_wake` calls, api.md section 7.2): the FreeRTOS port
tests for an interrupt and takes the FromISR call, the Zephyr and posix ports need no test. A port with no signal (the bare-metal `critical` one) has no wake, and the drivers answer UNSUPPORTED. Copy from [`posix`](os/posix/os.c) (`CLOCK_MONOTONIC` and a self-pipe), [`freertos`](os/freertos/os.c) (a task notification; `flavour.h` holds
what ESP-IDF and the Pico SDK do differently, `idf.cmake` is the ESP-IDF build fragment) or [`zephyr`](os/zephyr/os.c) (`k_uptime_get` and a `k_sem`).

#### The clock through sleep

Every timer of Link counts in `tpp_os_now_ms`, so it must never go back and must count through every sleep that keeps RAM (tickless idle, light sleep). What each port
reads, and whether that is shown: "proven by TEST" names a test that ran and passed, "expected, not measured" says what would measure it on a board. The design and the table of
what Link's timers do after a jump forward are in api.md section 7.1 of the link repository (The clock through sleep).

| Port | `tpp_os_now_ms` reads | Through sleep |
| --- | --- | --- |
| `posix` | `clock_gettime(CLOCK_MONOTONIC)` | expected, not measured (a suspend of a computer: print the clock and the wall clock around a suspend of 10 s) |
| `zephyr` | `k_uptime_get` | expected, not measured (a tickless kernel on an nRF52840 DK: the clock before and after a sleep against an external timer) |
| `freertos`, plain | the tick count widened to 64 bits (`ticks.h`) | the widening: proven by TEST (`bazelisk test //link/platforms/os/freertos:ticks_test`); through tickless idle: expected, not measured; the QEMU run with `configUSE_TICKLESS_IDLE 1` is written, not run |
| `freertos`, ESP-IDF | `esp_timer_get_time() / 1000` | expected, not measured (an ESP32-S3 in automatic light sleep: the clock before and after 10 s against a pin edge on a logic analyser) |
| `freertos`, Pico SDK | `time_us_64() / 1000` (the build defines `TPP_OS_FREERTOS_PICO`) | expected, not measured: the SDK does not say that the timer counts during a flash erase or write (a Pico 2 W: erase and program a sector between two reads of the clock and of `time_us_64`) |

The Pico does not read the kernel's tick because a flash erase or write masks interrupts for tens of milliseconds and more, and a tick that is missed then may be lost for good.

The hand-over from a task or an interrupt to the application's task is not an OS function. It is [`drivers/shared/handover.h`](../drivers/shared/handover.h), a
bounded queue in caller memory. One interface has two implementations in one source, chosen at compile time from `__GCC_ATOMIC_INT_LOCK_FREE`
([`critical.h`](../drivers/shared/critical.h)): lock-free with C11 atomics where the CPU has lock-free 32-bit compare-and-swap, and, where it has not (Cortex-M0 and M0+,
RISC-V without the A extension), the same algorithm with each shared word read, written or claimed inside a critical section that the platform supplies. The lock is held for one
word at a time, never while a record is copied; the lock variant calls no `__atomic` function, so nothing comes from libatomic, and it allocates nothing. The flags of the
Bluetooth sink (`tpp_bt_post`, `machine.c`) go through the same operations ([`word.h`](../drivers/shared/word.h)). The build can force the lock variant:
`-DTPP_LINK_HANDOVER_LOCK=1` (0 forces the other), and in Bazel `--//link/drivers/shared:lock=true` does it on a computer for every target, with the host's double.

#### The hook of the lock variant

Two functions, declared in [`critical.h`](../drivers/shared/critical.h), and nothing else:

```c
uint32_t tpp_link_critical_enter(void);          /* no other task, interrupt or core runs guarded code until leave; returns the state to restore */
void tpp_link_critical_leave(uint32_t saved);    /* gives back what enter changed */
```

They work in a task and in an interrupt handler, never block, and nest (the returned word is the old interrupt mask or key). The library never nests them itself. A program for a CPU
without atomics links one implementation; the table says who supplies it for each platform folder. A CPU that has atomics never calls it, so nothing needs to be linked there.

| Platform folder | CPU | Variant | The hook, if the lock variant is forced or the CPU needs it |
| --- | --- | --- | --- |
| [`os/posix`](os/posix), [`boards/host`](boards/host) | computer | lock-free | [`drivers/shared/critical_host.c`](../drivers/shared/critical_host.c): a mutex, the test double; it counts every enter and leave and sees an unbalanced or out-of-order one |
| [`os/freertos`](os/freertos) with [`boards/esp32s3`](boards/esp32s3) | Xtensa LX7 | lock-free | [`os/freertos/critical.c`](os/freertos/critical.c), ESP-IDF flavour: `portENTER_CRITICAL_SAFE` on one spinlock (masks this core, excludes the other) |
| [`os/freertos`](os/freertos) with [`boards/pico2w`](boards/pico2w) | Cortex-M33 or Hazard3 (rv32imac) | lock-free | [`os/freertos/critical.c`](os/freertos/critical.c), plain flavour: `taskENTER_CRITICAL_FROM_ISR` and `taskEXIT_CRITICAL_FROM_ISR`, the interrupt mask in a task and in a handler, and on the SMP kernel both cores |
| [`os/zephyr`](os/zephyr), [`zephyr`](zephyr), [`boards/nrf52840dk`](boards/nrf52840dk) | Cortex-M4 | lock-free | [`os/zephyr/critical.c`](os/zephyr/critical.c): `irq_lock` and `irq_unlock`, or a `k_spinlock` when `CONFIG_SMP` is set |
| No OS, Arm M-profile (M0, M0+, M3, M4, M33) | any of them | lock-free from M3 up, lock on M0 and M0+ | [`os/critical/arm_m.c`](os/critical/arm_m.c): PRIMASK (`mrs` and `cpsid i`, `msr`); Bazel target `//link/platforms:critical` |
| No OS, RISC-V (single hart) | rv32imc, rv32imac | lock on rv32imc, lock-free with the A extension | [`os/critical/riscv.c`](os/critical/riscv.c): the MIE bit of mstatus (`csrrci`, `csrsi`); the same Bazel target |
| Pico SDK without an RTOS | RP2040 (Cortex-M0+, two cores) | lock | [`os/critical/pico.c`](os/critical/pico.c): `spin_lock_blocking` on a striped hardware spinlock. **Not compiled: no Pico SDK on the machine that wrote it** |
| [`stacks`](stacks) | | | none: a stack's callbacks call `tpp_bt_post`, which uses the hook of the platform they run on |

The `os/critical` sources and `os/zephyr/critical.c` and `os/freertos/critical.c` are added to a build by hand, as the one line they are; the three boards of this repository have
CPUs with atomics, so no board build lists them. Only `arm_m.c` and `riscv.c` are compiled and linked by the checks (`bazel build --config=cortex_m0plus //link/platforms:critical`); the FreeRTOS,
ESP-IDF and Zephyr ones were compiled against stand-in headers only (no FreeRTOS kernel, Zephyr tree or ESP-IDF configuration is on that machine), and none ran on hardware.
What still needs atomics: the stack ports of NimBLE, BTstack and Zephyr, the Pico UART and the tick widening of [`os/freertos/ticks.h`](os/freertos/ticks.h) use the compiler's atomics for
their own state (read-modify-write operations), so those are for the CPUs of the three boards, which have them. Only the queue and the flags of the sink are covered by the hook.

Text bytes of the queue (`bazelisk build --config=CONFIG //link/drivers/shared:handover //link/drivers/shared:handover_locked //link/platforms:critical`, GCC 13.2 `-Os`, no data, no bss; `arm-none-eabi-size`
and `riscv-none-elf-size` of the archive). Where a CPU has no lock-free atomics, `:handover` is the lock variant already:

| Config | Lock-free (`:handover`) | Lock variant (`:handover_locked`) | Hook (`//link/platforms:critical`) |
| --- | --- | --- | --- |
| Cortex-M4 | 472 | 532 | 14 |
| Cortex-M33 | 464 | 532 | 14 |
| Cortex-M0+ | not possible (the lock variant is chosen) | 514 | 14 |
| rv32imac | 552 | 664 | 18 |
| rv32imc | not possible (the lock variant is chosen) | 664 | 18 |
| Xtensa LX7 (ESP32-S3, `xtensa-esp32s3-elf-gcc` 15.2, compiled by hand, not by Bazel) | 512 | 658 | |

The lock variant costs 60 to 112 bytes more and takes three short critical sections for a put, two for a get and one for an empty get (`handover_critical_test`).

The tests that must pass:

| Port | Test | Where it runs |
| --- | --- | --- |
| `posix` | `bazelisk test //link/platforms:os_test` ([`os_test.cc`](os/posix/os_test.cc)) | On a computer |
| `freertos` | [`os/freertos/qemu/run.sh`](os/freertos/qemu/run.sh) | QEMU, machine `mps2-an385`, with the tick count started just below 2^32 and just below 2^31, with the tick on and, written and not run, with `configUSE_TICKLESS_IDLE 1` (`test_tickless.c`: the clock against a free-running counter of the board) |
| `freertos`, the widening | `bazelisk test //link/platforms/os/freertos:ticks_test` ([`ticks_test.cc`](os/freertos/ticks_test.cc)) | On a computer, over a fake tick source across the wrap of 32 bits |
| `zephyr` | [`os/zephyr/qemu/run.sh`](os/zephyr/qemu/run.sh) | QEMU, board `qemu_cortex_m3`, at 1000 Hz and at 32768 Hz ticks |
| hand-over queue, both variants | `bazelisk test //link/drivers/shared/... //link/drivers/bluetooth/...` (`handover_test`, `handover_put2_test`, `handover_stress_test`, each also as `_locked`; `handover_critical_test`; the Bluetooth tests also as `_locked`) | On a computer; `--//link/drivers/shared:lock=true` runs every target on the lock variant |

### The CAN ports

The CAN driver ([`drivers/can`](../drivers/can)) is tested over a simulated bus only. The three ports for a controller are **source only: not run**. Each has "NOT RUN" at the top
of its file, and none was run against a transceiver, a bus or another node.

| Port | File | What was checked | What it does not do |
| --- | --- | --- | --- |
| ESP32-S3, TWAI of ESP-IDF 6 | [`stacks/can/esp-idf/twai.c`](stacks/can/esp-idf/twai.c) | Syntax only: `xtensa-esp32s3-elf-gcc -fsyntax-only -Wall -Wextra` against the headers of `framework-espidf` in `~/.platformio`, with a hand-made `sdkconfig.h`: no warning. It was not linked, not flashed. | Classic frames only (the controller has no FD), no automatic bus-off recovery, `tpp_can_abort` is disable and enable (what it does to a queued frame is untested), no more than two exact filters. The board of the test has no known transceiver. |
| Zephyr CAN | [`stacks/can/zephyr/can.c`](stacks/can/zephyr/can.c) | Never compiled: the Zephyr tree under `.toolchains` has no generated `autoconf.h` and no devicetree output for a board, so there is nothing to compile it against. Written by reading `zephyr/drivers/can.h`. | Only one RX filter; `tpp_can_abort` is stop and start. |
| Linux SocketCAN | [`stacks/can/socketcan/socketcan.c`](stacks/can/socketcan/socketcan.c) | Never compiled: the machine that wrote it is not Linux and has no `linux/can.h`. Written from the documentation of SocketCAN. | A frame is reported sent when the kernel takes it; a loss in the receive queue is not seen; the interface needs `restart-ms` for bus-off recovery. |

#### The UDP frame port (test only)

[`stacks/can/udp`](stacks/can/udp) is a fourth port, and it is **run**: each CAN frame in one UDP datagram between two sockets on 127.0.0.1, so that two programs, a C link and a Go link, can share a session over CAN
frames with no bus (the same port as `link/can` UDP of runtime-go; the bytes are in [`udp.h`](stacks/can/udp/udp.h)). It says "test only" and no device speaks it. A datagram is the 4-byte big-endian identifier, a flags byte
(EXT, FD, BRS), the length and the data (6 + n bytes); a datagram that is no frame is dropped without a word and is not counted as CAN_BAD_FRAME. There is no arbitration, no ACK and no error state: the port is always
error-active and its caps are FD and FIFO; a frame is sent when its datagram is written; the socket buffers are 1 MiB. The name is `127.0.0.1:L,127.0.0.1:P` (an optional `udp:` before it). The loopback can lose a datagram under
load: the binding repairs it as it does a lost frame, so a test over this port does not ask for a run with no repair (`link/tests/interop/README.md`, "CAN frames"). `bazelisk test //link/platforms/stacks/can/udp/...` runs its codec and port tests.

### The MQTT ports

The MQTT driver ([`drivers/mqtt`](../drivers/mqtt), [`docs/mqtt.md`](../../docs/mqtt.md)) runs over the minimal client of [`stacks/mqtt/client`](stacks/mqtt/client) (plain TCP, no TLS, an IPv4 address) against a broker program on 127.0.0.1; that is
the only port that was run. On an ESP32-S3 (over lwIP) it was started: the commit that made it ask `tpp_sock_poll_out` whether a connect is over says that "every attempt sent too early and ended (seen on the board)" while it asked `getpeername`, which lwIP answers while the connection is still opening. No call over MQTT is recorded on a board since. The two ports for a library of a target are **source only: not run**. Each has "NOT RUN" at the top of its file.

| Port | File | What was checked | What it does not do, and what to check first |
| --- | --- | --- | --- |
| Zephyr `net/mqtt` (CONFIG_MQTT_VERSION_5_0) | [`stacks/mqtt/zephyr/mqtt.c`](stacks/mqtt/zephyr/mqtt.c), [`mqtt_zephyr.h`](stacks/mqtt/zephyr/mqtt_zephyr.h) | Syntax only: `arm-zephyr-eabi-gcc -fsyntax-only -Wall -Wextra` against the real `zephyr/net/mqtt.h` and `socket.h` of the tree under `.toolchains`, with a hand-made `autoconf.h` and empty stand-ins for the kernel, devicetree and syscall headers that the tree does not generate: no diagnostic from the two files (a field that does not exist, added on purpose, was reported). Not linked. | The library does not acknowledge a QoS 1 PUBLISH by itself (`mqtt_publish_qos1_ack`, per its header), so `ack` maps one to one. `mqtt_connect` blocks for the TCP connect: read in `subsys/net/lib/mqtt/mqtt_transport_socket_tcp.c` of the tree, a plain `zsock_connect` on a blocking socket, so the port never asks `getpeername` or a poll whether the connect is over; the cost is that `connect` of this port waits for the TCP timeout when the broker does not answer, which the rule "a port's calls never block" does not allow. Not run. One server, plain TCP, no wake signal (`wake` is UNSUPPORTED). |
| ESP32-S3, esp-mqtt of ESP-IDF | [`stacks/mqtt/esp-idf/mqtt_esp.c`](stacks/mqtt/esp-idf/mqtt_esp.c), [`mqtt_esp.h`](stacks/mqtt/esp-idf/mqtt_esp.h) | Nothing: the headers of esp-mqtt are not on this machine (ESP-IDF 6 of `~/.platformio` has no mqtt component), so every name of its API is from memory. | esp-mqtt acknowledges a received QoS 1 PUBLISH itself (from memory): then `ack` is a no-op and "the PUBACK follows the hand-over" of spec.md 4.7 does not hold with this port until a manual acknowledgement is used. Its outbox may send a PUBLISH again after a reconnect: the port never lets it reconnect and destroys the client at each loss. A reason code of a DISCONNECT of the broker is not given. |

Size of the driver on Cortex-M4 (`arm-zephyr-eabi-gcc -mcpu=cortex-m4 -mthumb -Os`, text, no data, no bss, 2026-12-28): the driver (connect, link, net, route, setup, subscribe) and the rules 4,592 bytes; the codec of the client (wire, encode, decode) 2,021 bytes; the client over the sockets port was not measured (it needs the sockets port of a target, lwIP for example, which is not on this machine). RAM in the caller's storage: the net 320 bytes, a link 296, the client 216, plus the ring (`TPP_LINK_MQTT_RING(unit, slots)`, 4,480 bytes at 1,100 and 4) and the buffer of the client (`TPP_MQTT_CLIENT_BUFFER(unit)`, 2,712 bytes at 1,100).

The QEMU scripts test the clock, the signal and the hand-over queue. They build the port with the kernel or the Zephyr tree that you name, find nothing by
themselves and download nothing. A missing tool is status 3, a failed test status 1, a failed build status 2, and the time limit status 4.

| Script | Must be set | Optional |
| --- | --- | --- |
| `os/freertos/qemu/run.sh` | `FREERTOS_KERNEL_PATH`, `CROSS_COMPILE`, `QEMU` | `TPP_QEMU_BUILD_DIR`, `TPP_TIME_LIMIT`, `TPP_HANDOVER_C`, `EXTRA_CFLAGS` |
| `os/zephyr/qemu/run.sh` | `ZEPHYR_BASE`, `ZEPHYR_SDK_INSTALL_DIR`, `TPP_ZEPHYR_MODULES`, `QEMU` | `TPP_QEMU_BUILD_DIR`, `TPP_TIME_LIMIT`, `TPP_QEMU_BREAK` |

`FREERTOS_KERNEL_PATH` is the FreeRTOS-Kernel (V11 or later, with `portable/GCC/ARM_CM3`), `CROSS_COMPILE` the prefix of the Arm GNU tools and `QEMU` the path
of `qemu-system-arm`. Keep `TPP_QEMU_BUILD_DIR` outside the repository. No workflow of `.github/workflows` builds a board or runs QEMU.

## The rules a port keeps

| Rule | What it means |
| --- | --- |
| No Link call from a stack's callback | A callback runs on the stack's own task, thread or interrupt. It calls `tpp_bt_post`, which puts a record in the hand-over queue and wakes the application's task. For a queue of your own, put, then `tpp_os_signal_wake` (`tpp_os_signal_wake_from_isr` in an interrupt). A port whose callbacks run in an interrupt defines `TPP_BT_PORT_IN_ISR`. |
| No heap | A port allocates nothing and keeps no global: its state is the caller's storage (`tpp_os_signal`, `tpp_uart`, `tpp_bt_port`). The libraries underneath may allocate their own memory. `tools/check_no_alloc.sh` checks the core archives, not the platform layer, so this is held by review. |
| Entropy from a real source, else refuse | `tpp_board_nonce` reads the hardware generator or the operating system's, never returns 0 as a value, and returns 0 ("no value now") when it has none; the first step of a conn then answers `IO` and asks again. A board with no source defines `TPP_BOARD_NONCE` as `NULL`, and the step answers `INVALID_ARGUMENT`. No board makes a value up: a program with no source gives `config.nonce` a counter that survives a restart. |
| One notification open at a time | `tpp_bt_port_notify` starts one notification and the binding offers the next only after the `TPP_BT_NOTIFIED` record of the first. Each notify that answers `OK` is followed by exactly one `TPP_BT_NOTIFIED`, unless the connection ends first. A buffer that the port cannot get is `NOTIFIED(WOULD_BLOCK)`, not a wait. |
| `Use` never stops what the application started | `Use` borrows. It never stops the stack, its advertising or its connection, never closes the descriptor or the UART it was given (`tpp_uart_adopt`), and closing only unbinds. `Connect` owns what it opened. |

Two more that the code relies on: a port's calls never block (a wait aside), and a link belongs to the task that made its signal, so make the link and run its loop in one task.

## What was verified

`host` was run on macOS only; Linux was not run. Four words are used, and they mean this:

- **tests ran**: a test of the repository ran and passed.
- **ran on a board**: the thermometer of `examples/esp32s3` ran on an ESP32-S3 with that transport (`examples/esp32s3/README.md` holds the record).
- **compiles only**: compiled and linked; nothing has run on hardware.
- **not built**.
- **not supported**: the code answers `UNSUPPORTED`.

On hardware, Bluetooth (with a Pixel 9 Pro on Android 17), serial over the chip's USB socket and UDP over Wi-Fi have run on an ESP32-S3; for UDP the log of the board says "201 calls taken at 250 ms, one at 1000 ms, no reset" (rev v0.2, 2026-12-28, the board's own network; the output of the app was not kept). The MQTT variant has started its connections on the board, but no call over it is recorded. Nothing has run on a Pico 2 W or an nRF52840 DK.

| Board | UDP | Serial | Bluetooth |
| --- | --- | --- | --- |
| `host` (macOS) | tests ran | tests ran (a pty) | not supported (the binding is tested with a fake stack) |
| `esp32s3` (ESP-IDF 6.1.0) | ran on a board (the board's own network) | USB socket: ran on a board; UART pins: compiles only | ran on a board (Pixel 9 Pro, Android 17) |
| `pico2w` (Pico SDK 2.3.1, FreeRTOS-Kernel V11.3.3) | compiles only (optional target) | compiles only | compiles only (optional target) |
| `nrf52840dk` (Zephyr 4.5.1) | not supported | compiles only | compiles only, without pairing |

On `nrf52840dk` the build has no SMP, so the option `encrypted` answers `UNSUPPORTED`.

| OS port | State |
| --- | --- |
| `posix` | tests ran |
| `freertos` | tests ran, in QEMU (`mps2-an385`), with the tick on; the widening of the tick count: tests ran on a computer |
| `freertos`, tickless idle | written, not run (QEMU, second configuration) |
| `freertos`, ESP-IDF flavour | compiles only |
| `freertos`, Pico flavour (`time_us_64`) | compiles only (checked as a syntax check with a stub of the SDK's timer header; the board build is not run here) |
| `zephyr` | tests ran, in QEMU (`qemu_cortex_m3`) |

| Build system | State |
| --- | --- |
| Arduino on ESP32 | not built |
| PlatformIO | not built |

## Licences

Two parts of the Pico 2 W board are not part of this repository and are never copied into it: BTstack, and the radio driver that the Pico SDK ships. Their targets
(`tpp_link_btstack` for Bluetooth, `tpp_link_udp` for UDP) are optional, and nothing else depends on them. What the licence files say, read on 2026-12-27 in Pico SDK 2.3.1 (the copy the Pico build tests use). The files are quoted by name and put in other words; nothing here
is a legal reading of how they combine.

| File (in the Pico SDK) | What it says |
| --- | --- |
| `lib/btstack/LICENSE` | BlueKitchen's licence, a three-clause BSD text with a fourth clause: any redistribution, use or modification is for personal benefit and not for a commercial purpose or monetary gain. It ends by asking whoever wants commercial licensing options to contact BlueKitchen at the address in the file. |
| `src/rp2_common/pico_btstack/LICENSE.RP` | A licence from Raspberry Pi Ltd to a "Customer", any purchaser of a "Product" (Pico W, Pico WH, Pico 2 W, Pico 2 WH and RM2). It grants the right to use, copy, store, develop, modify and transmit BTstack to use it with or build it into Products or Customer Products, and to distribute it as part of them. All use by the Customer is limited to Products or Customer Products. BlueKitchen keeps its rights; no licence is implied. |
| `lib/cyw43-driver/LICENSE.RP` | A licence from Raspberry Pi Ltd to use the software only with its RP2040 or another semiconductor device that it makes; redistribution and use are tied to such a device. It adds that the software is also available from its copyright owner under other terms (`lib/cyw43-driver/LICENSE`, whose clause 3 is the same personal-benefit clause as BTstack's). |

The files do not say which of the two BTstack licences governs a given product. Whoever ships a product reads them.

## How an application picks its board

The application source is the same on every board; the build chooses. These are the lines of the examples in this repository.

**ESP-IDF**, a component added before `project()`, from [`boards/esp32s3/examples/cpp/CMakeLists.txt`](boards/esp32s3/examples/cpp/CMakeLists.txt):

```cmake
list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../tpp_link")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
```

and the component that calls the factories asks for it, from [`boards/esp32s3/examples/cpp/main/CMakeLists.txt`](boards/esp32s3/examples/cpp/main/CMakeLists.txt):

```cmake
idf_component_register(SRCS "main.cpp" REQUIRES tpp_link freertos)
```

**Pico SDK**, after `pico_sdk_init()`, from [`boards/pico2w/examples/serial/CMakeLists.txt`](boards/pico2w/examples/serial/CMakeLists.txt):

```cmake
include("${CMAKE_CURRENT_LIST_DIR}/../../tpp_link.cmake")
add_executable(link_pico2w_serial main.c)
target_link_libraries(link_pico2w_serial tpp_link FreeRTOS-Kernel-Heap4 pico_stdlib)
```

**Zephyr**, a module and a configuration file, from [`boards/nrf52840dk/examples/serial/CMakeLists.txt`](boards/nrf52840dk/examples/serial/CMakeLists.txt):

```cmake
set(EXTRA_CONF_FILE "${CMAKE_CURRENT_LIST_DIR}/../../serial.conf") # the Link options of the board
list(APPEND ZEPHYR_EXTRA_MODULES "${CMAKE_CURRENT_LIST_DIR}/../../../../zephyr") # the Zephyr module of Link: link/platforms/zephyr
```

`serial.conf` ([`boards/nrf52840dk/serial.conf`](boards/nrf52840dk/serial.conf)) switches Link on with `CONFIG_TPP_LINK=y`. The Zephyr board picks the Link board: `CONFIG_TPP_LINK_BOARD_NRF52840DK` is on when the Zephyr board is `nrf52840dk`, in
[`zephyr/Kconfig`](zephyr/Kconfig). Any other Zephyr board builds the core, the conn layer, the hand-over queue and the OS port.

**Bazel**, a flag; the default is `host`. [`BUILD.bazel`](BUILD.bazel) documents it, and this is the command that builds the thermometer for it:

```sh
bazelisk build --//link/platforms:board=host //link/examples:thermometer
```

**CMake**, an option; the default is `host`, which includes [`boards/host/board.cmake`](boards/host/board.cmake). From [`../CMakeLists.txt`](../CMakeLists.txt):

```cmake
set(TPP_LINK_BOARD "host" CACHE STRING "The board: host (a computer), or another folder of link/platforms/boards")
```

With a value that has no `board.cmake`, or a Bazel value other than `host`, only what needs no OS is built: the core, the conn layer and the hand-over queue. A new board
is a new value of the Bazel flag, with a `config_setting` and a branch in the `select`s of `BUILD.bazel`, or a `board.cmake` in its folder. The other boards
use the protocol of their SDK instead, because a file of Link's own cannot drive those builds.
