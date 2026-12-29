<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
<p align="center">
  <img src="docs/assets/logo.svg" alt="runtime-cpp" width="140">
</p>

<h1 align="center">runtime-cpp</h1>

<p align="center">
  The C and C++ runtime of Link, for the device.<br>
  A C core with no heap, and typed C++ on top.
</p>

<p align="center">
  <a href="#runtime-cpp"><img src="https://img.shields.io/badge/status-in%20development-DB4236" alt="Status"></a>
  <a href="#install"><img src="https://img.shields.io/badge/homebrew-with%20first%20release-FCC005" alt="Homebrew"></a>
  <a href="docs/guides/install.md"><img src="https://img.shields.io/badge/language-C11%20%7C%20C%2B%2B20-4186F5" alt="Language"></a>
  <a href="docs/guides/esp32.md"><img src="https://img.shields.io/badge/platforms-ESP32--S3%20%7C%20macOS-5C5C5C" alt="Platforms"></a>
  <a href="docs/guides/transports.md"><img src="https://img.shields.io/badge/wires-Bluetooth%20%7C%20USB%20%7C%20Wi--Fi%20%7C%20MQTT%20%7C%20CAN-0F9C58" alt="Wires"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache--2.0-blue" alt="License"></a>
  <!-- Enable when the first release exists:
  <a href="https://github.com/the-protobuf-project/runtime-cpp/releases"><img src="https://img.shields.io/github/v/release/the-protobuf-project/runtime-cpp" alt="Latest release"></a>
  <a href="https://github.com/the-protobuf-project/runtime-cpp/actions/workflows/ci.yml"><img src="https://github.com/the-protobuf-project/runtime-cpp/actions/workflows/ci.yml/badge.svg" alt="CI"></a>
  <a href="https://registry.platformio.org/libraries/the-protobuf-project/tpp-link"><img src="https://badges.registry.platformio.org/packages/the-protobuf-project/library/tpp-link.svg" alt="PlatformIO Registry"></a>
  -->
</p>

> [!WARNING]
> **runtime-cpp is under development.** Nothing is released yet, and names and formats can still change. Do not use it in a product.

Write a `.proto`. [Link](https://github.com/the-protobuf-project/link) generates the code, and this library runs it on a device, over Bluetooth, USB, Wi-Fi, MQTT or CAN.

<p align="center"><img src="docs/assets/layers.svg" width="900" alt="Your code calls the C++ or C API, on one C core, over a driver for each wire."></p>

## Install

```sh
brew install protobuf
brew install --cask the-protobuf-project/tap/protoc-gen-link
```

> [!NOTE]
> The Homebrew package comes with the first release. Until then, [build it from source](https://github.com/the-protobuf-project/link/blob/main/docs/guides/install.md#build-from-source).

Then add this library from a checkout beside your project ([all the steps](docs/guides/install.md)).

**A device in C or C++**

```cmake
set(TPP_BUILD_TESTS OFF CACHE BOOL "")
add_subdirectory(../runtime-cpp/link runtime-cpp-link)
target_include_directories(device PRIVATE ../runtime-cpp)
target_link_libraries(device PRIVATE tpp::link tpp::link_cpp tpp::link_udp tpp_link_os)
```

**An ESP32-S3** ([guide](docs/guides/esp32.md))

```cmake
list(APPEND EXTRA_COMPONENT_DIRS "../runtime-cpp/link/platforms/boards/esp32s3/tpp_link")  # before project()
idf_component_register(SRCS "main.cpp" INCLUDE_DIRS "." REQUIRES tpp_link)
```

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

To use another wire, change the `Connect` line. The complete device is in [Getting started](docs/guides/getting-started.md).

## Wires

| Wire | Tried on |
| --- | --- |
| Bluetooth (peripheral) | A board with a phone. On a computer the factories answer Unsupported; the tests use a fake radio |
| USB and serial | A board; a computer |
| UDP over Wi-Fi | A board; a computer |
| MQTT | A board with a test broker; a computer |
| CAN | Simulated: no bus yet |
| Memory | A computer |

## Folders

| Folder | What it holds |
| --- | --- |
| [`link`](link/README.md) | The C core, the C++ layer, the drivers, the boards |
| [`updates`](updates/README.md) | Firmware updates, the device side in C |
| [`firmware`](firmware/README.md) | Pins, life states, safe values, the runner |

## Guides

| Guide | What you do |
| --- | --- |
| [Install and build](docs/guides/install.md) | Build, test, add to a project |
| [Getting started](docs/guides/getting-started.md) | Run the lamp device and an app |
| [Both sides in C++](docs/guides/both-sides.md) | Write both sides by hand |
| [Transports](docs/guides/transports.md) | `Connect` and `Use`, options, your own wire |
| [Calls and streams](docs/guides/calls.md) | Publish, call, stream, handle errors |
| [Generated services](docs/guides/services.md) | Typed members, limits, the hub, C |
| [ESP32-S3](docs/guides/esp32.md) | Put it on a board |
| [Encryption](docs/guides/encryption.md) | Protect a link with a shared key |
| [What it costs](docs/guides/costs.md) | Code, RAM and stack |
| [Troubleshooting](docs/guides/troubleshooting.md) | Errors and their fixes |
| [Firmware updates](docs/guides/updates.md) | The device side of an update |

> [!CAUTION]
> Encryption has had no independent security review. It is off by default.

## Benchmarks

<!-- bench-tables:begin -->
<!-- bench-tables:end -->

The first results are being measured. [How we measure](https://github.com/the-protobuf-project/link/blob/main/docs/benchmarks.md).

## Reference

[Wire specification](https://github.com/the-protobuf-project/link/blob/main/docs/spec.md) · [API](https://github.com/the-protobuf-project/link/blob/main/docs/api.md) · [Generator](https://github.com/the-protobuf-project/link/blob/main/docs/generator.md) · [Test vectors](https://github.com/the-protobuf-project/link/blob/main/docs/vectors.md) · [Examples](link/examples)

## License

[Apache 2.0](LICENSE)
