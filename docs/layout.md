<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# The layout of runtime-cpp

One folder is one module: its public headers, its sources and its tests. A module that grows past about 15 files of code is split into submodules (`tools/check_folder_size.sh` warns). Three members sit at the root, in layers that only point down (`tools/check_layers.sh` fails the build when an include points up):

```mermaid
flowchart TB
  F["firmware/<br/>tpp_runtime_cc.firmware"] --> U["updates/<br/>tpp_runtime_cc.updates"]
  F --> L["link/<br/>tpp_runtime_cc.link"]
  U --> L
  L --> P["platforms and SDKs"]
```

`link` includes nothing of `updates` or `firmware`; `updates` includes only `link`; `firmware` may include both. Each member is a Bazel module of its own, built from its folder (`cd link; bazel test //...`), and its shared build files are in `link/bazel/`. `tools/` holds the checks of every member.

## link/: the Link runtime

| module | what it is for |
| --- | --- |
| `include/tpp/` | The public C ABI (`tpp/link.h`, `tpp/link/*.h`) and the C++20 layer (`tpp/link.hpp`, `tpp/link/cpp/`). Generated code includes these paths; they do not move. |
| `src/tpp/link/core/` | The C core with no heap: the public entry points (`api*.c`), the state layout (`layout.c`) and the helpers every module includes (`mem.h`). Bazel `@tpp_runtime_cc.link//:link` and `@tpp_runtime_cc.link//:state`. |
| `src/tpp/link/core/events/` | The only callers of the application's callbacks, the counters, and the trace emitter. `@tpp_runtime_cc.link//:events`. |
| `src/tpp/link/core/packet/` | Packet and message-header encode and decode; pure functions. `@tpp_runtime_cc.link//:packet`. |
| `src/tpp/link/core/data/` | Channels, messages, calls and streams: one target (`@tpp_runtime_cc.link//:data`), the four submodules call each other. Its own trace sites (`trace_msg`). |
| `src/tpp/link/core/data/channel/` | The send and receive channels: acknowledgements, fragments, retransmission. |
| `src/tpp/link/core/data/call/` | Calls in and out: REQUEST, REPLY, CANCEL, the call tables. |
| `src/tpp/link/core/data/message/` | Published messages and their delivery. |
| `src/tpp/link/core/data/stream/` | Streaming calls: ITEM, END, grants. |
| `src/tpp/link/core/session/` | HELLO and SETUP: names, codecs, a lost session. `@tpp_runtime_cc.link//:session`. |
| `src/tpp/link/core/io/` | The receive pipeline and the send scheduler (`@tpp_runtime_cc.link//:io`), with the packet trace sites (`trace_pkt`). |
| `src/tpp/link/core/io/receive/` | The receive pipeline, DATA admission, sealed packets, the report of ended messages. |
| `src/tpp/link/core/io/schedule/` | The send scheduler and the timers. |
| `src/tpp/link/frame/` | CRC-32 and COBS. `@tpp_runtime_cc.link//:frame`. |
| `src/tpp/link/security/` | Link's own protection (Noise handshake, SEALED packets); empty without `--@tpp_runtime_cc.link//:security=true`. |
| `hub/` | Several services on one link, outside the core. |
| `drivers/conn`, `drivers/shared` | The layer every driver is built on, the hand-over queue, the critical section. |
| `drivers/memory`, `serial`, `udp`, `bluetooth` | One driver per wire. |
| `drivers/mqtt/` | The MQTT driver: `mqtt.h` and `mqtt.hpp` at the top (the public path), `src/` the driver and its rules, `tests/`, `broker/` the tests against a broker, `vectors/` the runner of the MQTT vectors. |
| `drivers/can/` | The CAN driver (ISO-TP): `can.h` and `isotp.h` at the top, `src/` (the engine and the driver), `tests/`, `vectors/` (the runner of the CAN vectors). |
| `adapters/nanopb/` | The codecs of nanopb's messages. |
| `platforms/` | OS ports (posix, FreeRTOS, Zephyr), stacks (Bluetooth, CAN, MQTT, UART, sockets) and boards (host, ESP32-S3, nRF52840 DK, Pico 2 W). |
| `tests/` | The tests of the core, one folder per subject; `interop/` (`peer/` with `sec/` and `rt/`, `rig/`, `runs/`, `scenarios/`, `stream/`, `scripts/`), `vectors/` (`parser/`, `runner/`, `harness/`, `selftest/`) and `cpp/` (`rig/`, `call/`, `stream/`, `api/`) have submodules. |
| `fuzz/` | The fuzz targets: `packet/`, `stream/`, `reassembly/`, `mqtt/`, `common/`, and `corpus/`. |
| `benches/`, `examples/` | Benchmarks and examples. |

## updates/: firmware updates over Link

| module | what it is for |
| --- | --- |
| `include/tpp/updates/` | The public C API (`tpp/updates/*.h`, which generated code includes) and the C++ layer (`cpp/`). |
| `src/` | The manifest, the journal and the core of an update. |
| `service/` | The update service on the device. |
| `host/` | The host side that sends an update. |
| `adaptors/` | The flash of ESP-IDF and Zephyr. |
| `onelink/`, `examples/`, `golden/` | One link for the app and the updates, examples, generated code kept to compare. |
| `tests/` | Its tests: `cpp/`, `crypto/`, `fake/`, `rec/`, `rig/`, `scen/`, `vec/`. |

## firmware/: the firmware library

Each module is `firmware/<module>/include/tpp/firmware/<module>/`, `src/` and `tests/`; `firmware/MIGRATION.md` lists every header that moved. From the bottom:

| module | what it is for |
| --- | --- |
| `include/` | `tpp/firmware.hpp`, the umbrella header, and the hw interface `tpp/hw.h`, `tpp/hw_analog.h`, `tpp/hw_radio.h`, `tpp/hw_store.h`. These paths do not move. |
| `common/` | The two small types every module passes around: a callable kept in place and a posted record (`hook`), and how a command ended (`ending`). |
| `parts/` | The parts on pins: LED, RGB LED, dimmer, button, analog sensor, the colour, the wiring table, the probe of a part. |
| `health/` | The life states, the retained block, the crash-loop rule, the fault counts, the log ring and the Error and Warn lines that it keeps through a restart. |
| `pins/` | The pins that commands set up: the pin desk, the pin rules, the pins remembered over a restart. |
| `store/` | Values that survive a restart, with a version, a length and a check value. |
| `core/` | The runner: its one wait, the alarms, the hold times, the listener of a library service, and what it asks of the claim (`claim_gate`). |
| `claim/` | The claim of a device, and the answer to the command "claim". |
| `settings/` | The settings of a product, the write budget of the flash, the remembered and kept values. |
| `grant/` | The feature grant of the device (docs/grants.md): its bytes, its checks, the kept grant and the feature bits it sets. |
| `effects/` | Colours that change in time (`Fade`, `Glow`) on the runner's alarms. |
| `transport/` | USB or Bluetooth, chosen by the device. |
| `app/` | What every application base has in common, and the C interface (`app.h`). |
| `crypto/` | Link's protection over Mbed TLS (PSA), the random source of each chip. |
| `device/` | The standard `tpp.firmware.v1.Device` service. |
| `ctl/` | The command-line client of a service, for a computer. |
| `hw/` | The hw implementations: `sim/` (a computer), `esp-idf/`, `arduino/`, each with its tests. |
| `boards/` | What one board needs: the ESP-IDF component, the Arduino library, the pins. |
| `gateway/` | `link-host`, the Rust binding of a host. |
| `testing/` | What the tests of every module share: the host of a test, the rigs, the generated fixture. |
