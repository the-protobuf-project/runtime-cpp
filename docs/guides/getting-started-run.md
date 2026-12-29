<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Getting started: build and run

The second half of [Getting started](getting-started.md): the lamp device is written, and here it is built, run and talked to.

## Build and run

```cmake
cmake_minimum_required(VERSION 3.20)
project(lamp LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)

set(TPP_BUILD_TESTS OFF CACHE BOOL "")
add_subdirectory(../runtime-cpp/link runtime-cpp-link EXCLUDE_FROM_ALL)

add_executable(device device.cpp gen/acme/lamp/v1/lamp.pb.c gen/google/protobuf/empty.pb.c)
target_include_directories(device PRIVATE gen . ../runtime-cpp)
target_compile_options(device PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
target_link_libraries(device PRIVATE tpp::link tpp::link_cpp tpp::link_udp tpp::link_nanopb tpp_link_os)
```

```sh
cmake -S . -B build -DTPP_NANOPB_DIR=../nanopb
cmake --build build --target device
./build/device
```

In another terminal, run the app of [link's Getting started](https://github.com/the-protobuf-project/link/blob/main/docs/guides/getting-started.md#the-app) (Go) in a folder of its own. It opens UDP port 4001 and talks to port 4000, where this device listens.

```text
app: level 0
app: lamp answered 80
app: level 80
app: level 80
```

The device printed one line. Stop it with Ctrl-C.

```text
lamp: brightness set to 80
```

> [!NOTE]
> Not tried: Linux, and an app in Kotlin against this device.

What to notice:

- `constinit Storage<kLimits>` is all the memory of a link. It is yours, and nothing is allocated.
- `udp::Connect` is the one line that names the wire. Every factory returns a `Connection`.
- The loop is `pump` then `wait`. `pump(now)` moves the bytes and returns when to come back, in your milliseconds. `wait(until)` sleeps until bytes may be there, or until that time. On a board each side runs this loop in its own task.
- `Use` refuses a link made with another table. `status()` says why.

## Next

- [Both sides in C++](both-sides.md): no generator, no nanopb.
- [Transports](transports.md): UDP, serial, Bluetooth, MQTT and CAN.
- [ESP32-S3](esp32.md): the same device on a board.
