<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# The ports of a board

The stack ports, the OS ports, the CAN ports and the MQTT ports of [Add a board](README.md): how to write each one, and what each one that exists was checked with.

## A stack port

A driver uses nothing of the system but its port. A port is chosen by the build, not by a table of function pointers, and keeps all its state in
caller storage.

| Stack | Contract | You write | Copy from | Test |
| --- | --- | --- | --- | --- |
| Sockets, for UDP | [`stacks/sockets/posix.h`](stacks/sockets/posix.h) | The `tpp_sock_*` calls and the `TPP_SOCK_*` error names, as macros and the inline `tpp_sock_poll`, `tpp_sock_poll_out` (whether a non-blocking connect is over: `getpeername` is no answer to that on lwIP) and `tpp_sock_poll_wake` (a poll that the application's signal ends too: one poll on a computer, slices of `TPP_LWIP_WAKE_SLICE_MS` on lwIP). The build defines `TPP_SOCKETS_H` as the quoted path of your header. | [`lwip.h`](stacks/sockets/lwip.h) | The UDP tests run the driver over `posix.h`: `bazelisk test //drivers/udp/...`. A new header has no test of its own. |
| UART, for serial | [`stacks/uart/uart.h`](stacks/uart/uart.h) | `tpp_uart_open`, `_adopt`, `_read`, `_write`, `_wait`, `_wake`, `_set_wake`, `_close`, `_handle` and `_error`. State fits `TPP_UART_BYTES` (32). | [`esp-idf`](stacks/uart/esp-idf), [`pico`](stacks/uart/pico) or [`zephyr`](stacks/uart/zephyr) | `bazelisk test //platforms:uart_test //drivers/serial/...` runs the termios port and the driver over a pty. |
| Bluetooth, peripheral role | [`drivers/bluetooth/port.h`](../drivers/bluetooth/port.h) | `tpp_bt_port_register`, `_bind`, `_start`, `_stop`, `_notify`, `_disconnect` and `_error`; and the callbacks that call `tpp_bt_post`. State fits `TPP_BT_PORT_BYTES` (64). | [`nimble`](stacks/bluetooth/nimble), [`btstack`](stacks/bluetooth/btstack) or [`zephyr`](stacks/bluetooth/zephyr) | `bazelisk test //drivers/bluetooth/...` runs the binding against a fake stack. |
| CAN, for the CAN driver | [`stacks/can/can.h`](stacks/can/can.h) | `tpp_can_open`, `_adopt`, `_filters`, `_write`, `_next`, `_abort`, `_recover`, `_wait`, `_caps`, `_now_ms` and `_close`. State fits `TPP_CAN_BYTES` (64). **Not run on any controller**: see [the CAN ports](#the-can-ports). | [`stacks/can/esp-idf`](stacks/can/esp-idf), [`zephyr`](stacks/can/zephyr) or [`socketcan`](stacks/can/socketcan) | `bazelisk test //drivers/can/...` runs the driver over the simulated bus [`stacks/can/sim`](stacks/can/sim) |
| MQTT, for the MQTT driver | [`stacks/mqtt/mqtt.h`](stacks/mqtt/mqtt.h) | The table `tpp_mqtt_ops` (`struct_size` and `abi_version` first): `connect`, `subscribe`, `publish`, `ack`, `next`, `wait`, `wake`, `disconnect`, `close`, `now_ms`; events as `tpp_mqtt_event`. A client that keeps no outbox and no offline queue, and sends the PUBACK only when `ack` says. The client of our own, [`stacks/mqtt/client`](stacks/mqtt/client), is the one that was run (plain TCP over the sockets port). **The ports for esp-mqtt and Zephyr were not run**: see [the MQTT ports](#the-mqtt-ports). | [`esp-idf`](stacks/mqtt/esp-idf) or [`zephyr`](stacks/mqtt/zephyr) | `bazelisk test //drivers/mqtt/...` runs the driver over a scripted port and, with `--@tpp_runtime_cc.link//bazel/external:mqtt_broker=PATH`, against a broker process on 127.0.0.1 (docs/mqtt.md section 6) |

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
NimBLE and BTstack ports that need no stack are tested on a computer too: `//platforms/stacks/bluetooth/nimble:layout_test` and
`//platforms/stacks/bluetooth/btstack:layout_test`. The port itself, on all three stacks, only compiles.

## An OS port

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

### The clock through sleep

Every timer of Link counts in `tpp_os_now_ms`, so it must never go back and must count through every sleep that keeps RAM (tickless idle, light sleep). What each port
reads, and whether that is shown: "proven by TEST" names a test that ran and passed, "expected, not measured" says what would measure it on a board. The design and the table of
what Link's timers do after a jump forward are in api.md section 7.1 of the link repository (The clock through sleep).

| Port | `tpp_os_now_ms` reads | Through sleep |
| --- | --- | --- |
| `posix` | `clock_gettime(CLOCK_MONOTONIC)` | expected, not measured (a suspend of a computer: print the clock and the wall clock around a suspend of 10 s) |
| `zephyr` | `k_uptime_get` | expected, not measured (a tickless kernel on an nRF52840 DK: the clock before and after a sleep against an external timer) |
| `freertos`, plain | the tick count widened to 64 bits (`ticks.h`) | the widening: proven by TEST (`bazelisk test //platforms/os/freertos:ticks_test`); through tickless idle: expected, not measured; the QEMU run with `configUSE_TICKLESS_IDLE 1` is written, not run |
| `freertos`, ESP-IDF | `esp_timer_get_time() / 1000` | expected, not measured (an ESP32-S3 in automatic light sleep: the clock before and after 10 s against a pin edge on a logic analyser) |
| `freertos`, Pico SDK | `time_us_64() / 1000` (the build defines `TPP_OS_FREERTOS_PICO`) | expected, not measured: the SDK does not say that the timer counts during a flash erase or write (a Pico 2 W: erase and program a sector between two reads of the clock and of `time_us_64`) |

The Pico does not read the kernel's tick because a flash erase or write masks interrupts for tens of milliseconds and more, and a tick that is missed then may be lost for good.

The hand-over from a task or an interrupt to the application's task is not an OS function. It is [`drivers/shared/handover.h`](../drivers/shared/handover.h), a
bounded queue in caller memory. One interface has two implementations in one source, chosen at compile time from `__GCC_ATOMIC_INT_LOCK_FREE`
([`critical.h`](../drivers/shared/critical.h)): lock-free with C11 atomics where the CPU has lock-free 32-bit compare-and-swap, and, where it has not (Cortex-M0 and M0+,
RISC-V without the A extension), the same algorithm with each shared word read, written or claimed inside a critical section that the platform supplies. The lock is held for one
word at a time, never while a record is copied; the lock variant calls no `__atomic` function, so nothing comes from libatomic, and it allocates nothing. The flags of the
Bluetooth sink (`tpp_bt_post`, `machine.c`) go through the same operations ([`word.h`](../drivers/shared/word.h)). The build can force the lock variant:
`-DTPP_LINK_HANDOVER_LOCK=1` (0 forces the other), and in Bazel `--@tpp_runtime_cc.link//drivers/shared:lock=true` does it on a computer for every target, with the host's double.

### The hook of the lock variant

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
| No OS, Arm M-profile (M0, M0+, M3, M4, M33) | any of them | lock-free from M3 up, lock on M0 and M0+ | [`os/critical/arm_m.c`](os/critical/arm_m.c): PRIMASK (`mrs` and `cpsid i`, `msr`); Bazel target `//platforms:critical` |
| No OS, RISC-V (single hart) | rv32imc, rv32imac | lock on rv32imc, lock-free with the A extension | [`os/critical/riscv.c`](os/critical/riscv.c): the MIE bit of mstatus (`csrrci`, `csrsi`); the same Bazel target |
| Pico SDK without an RTOS | RP2040 (Cortex-M0+, two cores) | lock | [`os/critical/pico.c`](os/critical/pico.c): `spin_lock_blocking` on a striped hardware spinlock. **Not compiled: no Pico SDK on the machine that wrote it** |
| [`stacks`](stacks) | | | none: a stack's callbacks call `tpp_bt_post`, which uses the hook of the platform they run on |

The `os/critical` sources and `os/zephyr/critical.c` and `os/freertos/critical.c` are added to a build by hand, as the one line they are; the three boards of this repository have
CPUs with atomics, so no board build lists them. Only `arm_m.c` and `riscv.c` are compiled and linked by the checks (`bazel build --config=cortex_m0plus //platforms:critical`); the FreeRTOS,
ESP-IDF and Zephyr ones were compiled against stand-in headers only (no FreeRTOS kernel, Zephyr tree or ESP-IDF configuration is on that machine), and none ran on hardware.
What still needs atomics: the stack ports of NimBLE, BTstack and Zephyr, the Pico UART and the tick widening of [`os/freertos/ticks.h`](os/freertos/ticks.h) use the compiler's atomics for
their own state (read-modify-write operations), so those are for the CPUs of the three boards, which have them. Only the queue and the flags of the sink are covered by the hook.

Text bytes of the queue (`bazelisk build --config=CONFIG //drivers/shared:handover //drivers/shared:handover_locked //platforms:critical`, GCC 13.2 `-Os`, no data, no bss; `arm-none-eabi-size`
and `riscv-none-elf-size` of the archive). Where a CPU has no lock-free atomics, `:handover` is the lock variant already:

| Config | Lock-free (`:handover`) | Lock variant (`:handover_locked`) | Hook (`//platforms:critical`) |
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
| `posix` | `bazelisk test //platforms:os_test` ([`os_test.cc`](os/posix/os_test.cc)) | On a computer |
| `freertos` | [`os/freertos/qemu/run.sh`](os/freertos/qemu/run.sh) | QEMU, machine `mps2-an385`, with the tick count started just below 2^32 and just below 2^31, with the tick on and, written and not run, with `configUSE_TICKLESS_IDLE 1` (`test_tickless.c`: the clock against a free-running counter of the board) |
| `freertos`, the widening | `bazelisk test //platforms/os/freertos:ticks_test` ([`ticks_test.cc`](os/freertos/ticks_test.cc)) | On a computer, over a fake tick source across the wrap of 32 bits |
| `zephyr` | [`os/zephyr/qemu/run.sh`](os/zephyr/qemu/run.sh) | QEMU, board `qemu_cortex_m3`, at 1000 Hz and at 32768 Hz ticks |
| hand-over queue, both variants | `bazelisk test //drivers/shared/... //drivers/bluetooth/...` (`handover_test`, `handover_put2_test`, `handover_stress_test`, each also as `_locked`; `handover_critical_test`; the Bluetooth tests also as `_locked`) | On a computer; `--@tpp_runtime_cc.link//drivers/shared:lock=true` runs every target on the lock variant |

## The CAN ports

The CAN driver ([`drivers/can`](../drivers/can)) is tested over a simulated bus only. The three ports for a controller are **source only: not run**. Each has "NOT RUN" at the top
of its file, and none was run against a transceiver, a bus or another node.

| Port | File | What was checked | What it does not do |
| --- | --- | --- | --- |
| ESP32-S3, TWAI of ESP-IDF 6 | [`stacks/can/esp-idf/twai.c`](stacks/can/esp-idf/twai.c), [`twai_io.c`](stacks/can/esp-idf/twai_io.c), [`state.h`](stacks/can/esp-idf/state.h) | Syntax only: `xtensa-esp32s3-elf-gcc -fsyntax-only -Wall -Wextra` against the headers of `framework-espidf` in `~/.platformio`, with a hand-made `sdkconfig.h`: no warning. It was not linked, not flashed. | Classic frames only (the controller has no FD), no automatic bus-off recovery, `tpp_can_abort` is disable and enable (what it does to a queued frame is untested), no more than two exact filters. The board of the test has no known transceiver. |
| Zephyr CAN | [`stacks/can/zephyr/can.c`](stacks/can/zephyr/can.c), [`can_io.c`](stacks/can/zephyr/can_io.c), [`state.h`](stacks/can/zephyr/state.h) | Never compiled: the Zephyr tree under `.toolchains` has no generated `autoconf.h` and no devicetree output for a board, so there is nothing to compile it against. Written by reading `zephyr/drivers/can.h`. | Only one RX filter; `tpp_can_abort` is stop and start. |
| Linux SocketCAN | [`stacks/can/socketcan/socketcan.c`](stacks/can/socketcan/socketcan.c), [`socketcan_io.c`](stacks/can/socketcan/socketcan_io.c), [`port.h`](stacks/can/socketcan/port.h) | Never compiled: the machine that wrote it is not Linux and has no `linux/can.h`. Written from the documentation of SocketCAN. | A frame is reported sent when the kernel takes it; a loss in the receive queue is not seen; the interface needs `restart-ms` for bus-off recovery. |

### The UDP frame port (test only)

[`stacks/can/udp`](stacks/can/udp) is a fourth port, and it is **run**: each CAN frame in one UDP datagram between two sockets on 127.0.0.1, so that two programs, a C link and a Go link, can share a session over CAN
frames with no bus (the same port as `link/can` UDP of runtime-go; the bytes are in [`udp.h`](stacks/can/udp/udp.h)). It says "test only" and no device speaks it. A datagram is the 4-byte big-endian identifier, a flags byte
(EXT, FD, BRS), the length and the data (6 + n bytes); a datagram that is no frame is dropped without a word and is not counted as CAN_BAD_FRAME. There is no arbitration, no ACK and no error state: the port is always
error-active and its caps are FD and FIFO; a frame is sent when its datagram is written; the socket buffers are 1 MiB. The name is `127.0.0.1:L,127.0.0.1:P` (an optional `udp:` before it). The loopback can lose a datagram under
load: the binding repairs it as it does a lost frame, so a test over this port does not ask for a run with no repair (`link/tests/interop/README.md`, "CAN frames"). `bazelisk test //platforms/stacks/can/udp/...` runs its codec and port tests.

## The MQTT ports

The MQTT driver ([`drivers/mqtt`](../drivers/mqtt), [`docs/mqtt.md`](../../docs/mqtt.md)) runs over the minimal client of [`stacks/mqtt/client`](stacks/mqtt/client) (plain TCP, no TLS, an IPv4 address) against a broker program on 127.0.0.1; that is
the only port that was run. On an ESP32-S3 (over lwIP) it was started: the commit that made it ask `tpp_sock_poll_out` whether a connect is over says that "every attempt sent too early and ended (seen on the board)" while it asked `getpeername`, which lwIP answers while the connection is still opening. No call over MQTT is recorded on a board since. The two ports for a library of a target are **source only: not run**. Each has "NOT RUN" at the top of its file.

| Port | File | What was checked | What it does not do, and what to check first |
| --- | --- | --- | --- |
| Zephyr `net/mqtt` (CONFIG_MQTT_VERSION_5_0) | [`stacks/mqtt/zephyr/mqtt.c`](stacks/mqtt/zephyr/mqtt.c), [`mqtt_events.c`](stacks/mqtt/zephyr/mqtt_events.c), [`mqtt_zephyr.h`](stacks/mqtt/zephyr/mqtt_zephyr.h), [`events.h`](stacks/mqtt/zephyr/events.h) | Syntax only: `arm-zephyr-eabi-gcc -fsyntax-only -Wall -Wextra` against the real `zephyr/net/mqtt.h` and `socket.h` of the tree under `.toolchains`, with a hand-made `autoconf.h` and empty stand-ins for the kernel, devicetree and syscall headers that the tree does not generate: no diagnostic from the two files (a field that does not exist, added on purpose, was reported). Not linked. | The library does not acknowledge a QoS 1 PUBLISH by itself (`mqtt_publish_qos1_ack`, per its header), so `ack` maps one to one. `mqtt_connect` blocks for the TCP connect: read in `subsys/net/lib/mqtt/mqtt_transport_socket_tcp.c` of the tree, a plain `zsock_connect` on a blocking socket, so the port never asks `getpeername` or a poll whether the connect is over; the cost is that `connect` of this port waits for the TCP timeout when the broker does not answer, which the rule "a port's calls never block" does not allow. Not run. One server, plain TCP, no wake signal (`wake` is UNSUPPORTED). |
| ESP32-S3, esp-mqtt of ESP-IDF | [`stacks/mqtt/esp-idf/mqtt_esp.c`](stacks/mqtt/esp-idf/mqtt_esp.c), [`mqtt_esp_events.c`](stacks/mqtt/esp-idf/mqtt_esp_events.c), [`mqtt_esp.h`](stacks/mqtt/esp-idf/mqtt_esp.h), [`events.h`](stacks/mqtt/esp-idf/events.h) | Nothing: the headers of esp-mqtt are not on this machine (ESP-IDF 6 of `~/.platformio` has no mqtt component), so every name of its API is from memory. | esp-mqtt acknowledges a received QoS 1 PUBLISH itself (from memory): then `ack` is a no-op and "the PUBACK follows the hand-over" of spec.md 4.7 does not hold with this port until a manual acknowledgement is used. Its outbox may send a PUBLISH again after a reconnect: the port never lets it reconnect and destroys the client at each loss. A reason code of a DISCONNECT of the broker is not given. |

Size of the driver on Cortex-M4 (`arm-zephyr-eabi-gcc -mcpu=cortex-m4 -mthumb -Os`, text, no data, no bss, 2026-12-28): the driver (connect, link, net, route, setup, subscribe) and the rules 4,592 bytes; the codec of the client (wire, encode, decode; props was then part of wire) 2,021 bytes; the client over the sockets port was not measured (it needs the sockets port of a target, lwIP for example, which is not on this machine). RAM in the caller's storage: the net 320 bytes, a link 296, the client 216, plus the ring (`TPP_LINK_MQTT_RING(unit, slots)`, 4,480 bytes at 1,100 and 4) and the buffer of the client (`TPP_MQTT_CLIENT_BUFFER(unit)`, 2,712 bytes at 1,100).

The QEMU scripts test the clock, the signal and the hand-over queue. They build the port with the kernel or the Zephyr tree that you name, find nothing by
themselves and download nothing. A missing tool is status 3, a failed test status 1, a failed build status 2, and the time limit status 4.

| Script | Must be set | Optional |
| --- | --- | --- |
| `os/freertos/qemu/run.sh` | `FREERTOS_KERNEL_PATH`, `CROSS_COMPILE`, `QEMU` | `TPP_QEMU_BUILD_DIR`, `TPP_TIME_LIMIT`, `TPP_HANDOVER_C`, `EXTRA_CFLAGS` |
| `os/zephyr/qemu/run.sh` | `ZEPHYR_BASE`, `ZEPHYR_SDK_INSTALL_DIR`, `TPP_ZEPHYR_MODULES`, `QEMU` | `TPP_QEMU_BUILD_DIR`, `TPP_TIME_LIMIT`, `TPP_QEMU_BREAK` |

`FREERTOS_KERNEL_PATH` is the FreeRTOS-Kernel (V11 or later, with `portable/GCC/ARM_CM3`), `CROSS_COMPILE` the prefix of the Arm GNU tools and `QEMU` the path
of `qemu-system-arm`. Keep `TPP_QEMU_BUILD_DIR` outside the repository. No workflow of `.github/workflows` builds a board or runs QEMU.
