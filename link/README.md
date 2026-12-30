<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# link

The Link runtime: a C11 core with a C ABI and no heap, a C++20 layer that adds types and no behaviour, the drivers for each wire, and the boards.

<p align="center"><img src="../docs/assets/layers.svg" width="900" alt="Your code calls the C++ or C API, on one C core, over a driver for each wire."></p>

## What is here

| Path | What it holds |
| --- | --- |
| [`include`](include) | The public headers: `tpp/link.h` for C, `tpp/link.hpp` for C++ |
| [`src`](src) | The C core |
| [`hub`](hub) | Several generated services on one link, in C |
| [`drivers`](drivers) | `udp`, `serial`, `memory`, `bluetooth` (peripheral), `mqtt` and `can` |
| [`platforms`](platforms/README.md) | The operating system ports, the stack ports and the boards |
| [`adapters/nanopb`](adapters/nanopb/README.md) | The codecs of nanopb's messages |
| [`examples`](examples) | `thermometer`, `streams`, `starter`, `esp32s3`, `stall` |
| [`tests`](tests), [`benches`](benches), [`fuzz`](fuzz) | Tests, the benchmark program, fuzz checks |

## Quick start

A lamp device in C++. Its app is in [Go or Kotlin](https://github.com/the-protobuf-project/link/blob/main/docs/guides/getting-started.md).

**1. Describe the service** in `proto/acme/lamp/v1/lamp.proto`:

```proto
service Lamp {
  // The lamp reports how bright it is.
  rpc PublishLevel(PublishLevelRequest) returns (google.protobuf.Empty);
  // The app sets the brightness; the lamp answers with what it set.
  rpc SetBrightness(SetBrightnessRequest) returns (SetBrightnessResponse);
}
```

**2. Say what is a report and what is a call** in `link.yaml`:

```yaml
version: v1
max_message: 64
methods:
  - match: "acme.lamp.v1.Lamp.PublishLevel"
    kind: topic
    direction: device_to_host
  - match: "acme.lamp.v1.Lamp.SetBrightness"
    kind: call
    deadline_ms: 2000
```

**3. Generate the code.** `protoc-gen-link` writes the service, [nanopb](https://github.com/nanopb/nanopb) the messages (a checkout beside your project, and Python's `protobuf`).

```sh
mkdir -p gen
protoc -I proto --link_out=gen \
  --link_opt=target=cpp+nanopb,api=service,role=device,config=link.yaml,lock=link.lock \
  proto/acme/lamp/v1/lamp.proto
cp gen/link.lock link.lock
protoc -I proto --plugin=protoc-gen-nanopb=../nanopb/generator/protoc-gen-nanopb \
  --nanopb_out=gen --nanopb_opt=-Igen \
  proto/acme/lamp/v1/lamp.proto google/protobuf/empty.proto
```

**4. Use it.** From `device.cpp`:

```cpp
auto made = udp::Connect(g_storage, "127.0.0.1:4001", kConfig, udp::Options{.bind_port = 4000});
Connection conn = made.value();
auto lamp = link::Lamp::Use(conn, {});  // refuses a link of another table: see status()

lamp.SetBrightness().Serve([&](const SetBrightnessRequest& q, Reply<SetBrightnessResponse> reply) -> Status {
  // ...
});
if (lamp.PublishLevel().Send(m, now)) due = now + 500;  // not open yet: try again at the next turn
```

```sh
cmake -S . -B build -DTPP_NANOPB_DIR=../nanopb
cmake --build build --target device
./build/device
```

To use another wire, change the `Connect` line. The complete device is in [Getting started](../docs/guides/getting-started.md).

## Wires

| Wire | Tried on |
| --- | --- |
| Bluetooth (peripheral) | A board with a phone. On a computer the factories answer Unsupported; the tests use a fake radio |
| USB and serial | A board; a computer |
| UDP over Wi-Fi | A board; a computer |
| MQTT | A board with a test broker; a computer |
| CAN | Simulated: no bus yet |
| Memory | A computer |

## Build and test

From the root of the repository, with `link` cloned beside it:

```sh
cmake -S . -B build -DTPP_LINK_VECTORS_DIR=../link/vectors
cmake --build build -j 8
ctest --test-dir build -E '^firmware' -j 8
```

With Bazel:

```sh
bazelisk test //...
```

## Targets

| What | Bazel | CMake |
| --- | --- | --- |
| The C core | `@tpp_runtime_cc.link//:link` | `tpp::link` |
| The C++ API (header only) | `@tpp_runtime_cc.link//:cpp` | `tpp::link_cpp` |
| Typed helpers for C | `@tpp_runtime_cc.link//:headers` | `tpp::link_typed` |
| The connection every factory fills | `@tpp_runtime_cc.link//drivers/conn` (C), `@tpp_runtime_cc.link//drivers/conn:cpp` (C++) | `tpp::link_conn` |
| UDP | `@tpp_runtime_cc.link//drivers/udp` (C), `@tpp_runtime_cc.link//drivers/udp:cpp` (C++) | `tpp::link_udp` |
| Serial | `@tpp_runtime_cc.link//drivers/serial`, `@tpp_runtime_cc.link//drivers/serial:cpp` | `tpp::link_serial` |
| Memory | `@tpp_runtime_cc.link//drivers/memory`, `@tpp_runtime_cc.link//drivers/memory:cpp` | `tpp::link_memory` |
| Bluetooth, peripheral role | `@tpp_runtime_cc.link//drivers/bluetooth`, `@tpp_runtime_cc.link//drivers/bluetooth:cpp` | `tpp::link_bluetooth`, and `tpp::link_bluetooth_stub` on a computer |
| MQTT 5 through a broker | `@tpp_runtime_cc.link//drivers/mqtt`, `@tpp_runtime_cc.link//drivers/mqtt:cpp`, with the client of [`platforms/stacks/mqtt`](platforms/stacks/mqtt) | `tpp::link_mqtt` and `tpp_link_mqtt_client` |
| CAN (ISO-TP) | `@tpp_runtime_cc.link//drivers/can` (C only) | `tpp::link_can` |
| Several services on one link, in C | `@tpp_runtime_cc.link//hub` | `tpp::link_hub` |
| nanopb codecs | `@tpp_runtime_cc.link//adapters/nanopb` | `tpp::link_nanopb` (with `-DTPP_NANOPB_DIR`) |

<!-- BEGIN GROUPS (generated by tools/docgen; run tools/docgen/docgen.py to refresh) -->
## Modules

One row per Doxygen group of `link/groups.dox`, the folder its files are in, and what it is for; collected by `tools/docgen`.

| Module | Folder | What it is for |
| --- | --- | --- |
| C ABI | [`link/include/tpp`](include/tpp) | The public C ABI: tpp/link.h and the headers of tpp/link, with the state layout of the core. |
| C++ layer | [`link/include/tpp`](include/tpp) | The C++20 layer over the C ABI: tpp/link.hpp and tpp/link/cpp. |
| Core | [`link/src/tpp/link/core`](src/tpp/link/core) | The C core: the public entry points, the state layout, the memory of a link. |
| &nbsp;&nbsp;Events | [`link/src/tpp/link/core/events`](src/tpp/link/core/events) | The only callers of the application callbacks, the counters and the trace events. |
| &nbsp;&nbsp;Packet codec | [`link/src/tpp/link/core/packet`](src/tpp/link/core/packet) | Packet and message-header encode and decode; pure functions. |
| &nbsp;&nbsp;Data | [`link/src/tpp/link/core/data`](src/tpp/link/core/data) | Channels, messages, calls and streams. |
| &nbsp;&nbsp;&nbsp;&nbsp;Channels | [`link/src/tpp/link/core/data/channel`](src/tpp/link/core/data/channel) | The send and receive channels: acknowledgements, fragments, retransmission. |
| &nbsp;&nbsp;&nbsp;&nbsp;Calls | [`link/src/tpp/link/core/data/call`](src/tpp/link/core/data/call) | Calls in and out: REQUEST, REPLY, CANCEL, the call tables. |
| &nbsp;&nbsp;&nbsp;&nbsp;Messages | [`link/src/tpp/link/core/data/message`](src/tpp/link/core/data/message) | Published messages and their delivery. |
| &nbsp;&nbsp;&nbsp;&nbsp;Streams | [`link/src/tpp/link/core/data/stream`](src/tpp/link/core/data/stream) | Streaming calls: ITEM, END, grants. |
| &nbsp;&nbsp;Session | [`link/src/tpp/link/core/session`](src/tpp/link/core/session) | HELLO and SETUP: names, codecs, a lost session. |
| &nbsp;&nbsp;I/O | [`link/src/tpp/link/core/io`](src/tpp/link/core/io) | The receive pipeline and the send scheduler, with the packet trace. |
| &nbsp;&nbsp;&nbsp;&nbsp;Receive | [`link/src/tpp/link/core/io/receive`](src/tpp/link/core/io/receive) | The receive pipeline, DATA admission, sealed packets. |
| &nbsp;&nbsp;&nbsp;&nbsp;Schedule | [`link/src/tpp/link/core/io/schedule`](src/tpp/link/core/io/schedule) | The send scheduler and the timers. |
| Frame | [`link/src/tpp/link/frame`](src/tpp/link/frame) | CRC-32 and COBS. |
| Security | [`link/src/tpp/link/security`](src/tpp/link/security) | Link's own protection: the Noise handshake and SEALED packets. |
| Hub | [`link/hub`](hub) | Several services on one link, outside the core. |
| Drivers |  | One driver per wire, on the shared connection layer. |
| &nbsp;&nbsp;Connection | [`link/drivers/conn`](drivers/conn) | The layer every driver is built on: the connection and its events. |
| &nbsp;&nbsp;Shared driver parts | [`link/drivers/shared`](drivers/shared) | The hand-over queue, the critical section and the pump. |
| &nbsp;&nbsp;Memory driver | [`link/drivers/memory`](drivers/memory) | Two links in one process. |
| &nbsp;&nbsp;Serial driver | [`link/drivers/serial`](drivers/serial) | A link over a byte stream. |
| &nbsp;&nbsp;UDP driver | [`link/drivers/udp`](drivers/udp) | A link over UDP. |
| &nbsp;&nbsp;Bluetooth driver | [`link/drivers/bluetooth`](drivers/bluetooth) | A link over Bluetooth LE. |
| &nbsp;&nbsp;MQTT driver | [`link/drivers/mqtt`](drivers/mqtt) | A link over an MQTT broker. |
| &nbsp;&nbsp;CAN driver | [`link/drivers/can`](drivers/can) | A link over CAN with ISO-TP. |
| nanopb adapter | [`link/adapters/nanopb/include/tpp/link`](adapters/nanopb/include/tpp/link) | The codecs of nanopb messages. |
| Platforms |  | OS ports, network stacks and boards. |
| &nbsp;&nbsp;OS ports | [`link/platforms/os`](platforms/os) | POSIX, FreeRTOS and Zephyr: the clock, the critical section, the wake. |
| &nbsp;&nbsp;Stacks | [`link/platforms/stacks`](platforms/stacks) | The stacks under the drivers: Bluetooth, CAN, MQTT, UART, sockets. |
| &nbsp;&nbsp;Boards | [`link/platforms/boards`](platforms/boards) | What one board needs. |
| Tests |  | The tests of the core, one folder per subject. |
| Fuzz targets |  | The fuzz targets of the decoders. |
| Benchmarks | [`link/benches`](benches) | The benchmarks. |
| Examples |  | The example programs. |
<!-- END GROUPS -->

## Guides

| Guide | What you do |
| --- | --- |
| [Install and build](../docs/guides/install.md) | Build, test, add to a project |
| [Getting started](../docs/guides/getting-started.md) | Run the lamp device |
| [Transports](../docs/guides/transports.md) | `Connect` and `Use`, and the options |
| [Calls and streams](../docs/guides/calls.md) | Publish, call, stream |
| [Generated services](../docs/guides/services.md) | The typed code, the hub, C |
| [ESP32-S3](../docs/guides/esp32.md) | Put it on a board |

The repository's front page is the [README](../README.md).
