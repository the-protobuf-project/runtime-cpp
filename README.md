# runtime-cpp

[![License](https://img.shields.io/badge/license-Apache%202.0-blue.svg)](LICENSE)

**The C and C++ runtime beneath every generated service.**

One folder per capability, and each one installs on its own. The core of a
capability is C with a C ABI, so any language can call it; C++ sits on top and
adds types, not behaviour. The first is [`link`](link): messages and calls
between a device and anything else, over UDP, a serial line or your own transport.

<img src="docs/assets/layers.svg" alt="Your code calls the C++ or the C API. Both sit on one C core, whose bytes go over the UDP, serial or memory driver.">

Your code calls the C++ or the C API; both use one C core, and a driver carries
the bytes.

> **Status: draft.** Nothing is released, and the API will change. It is tested on
> macOS; the cross builds for Cortex-M4 and RISC-V compile, but **nothing has run on
> a real board yet**.

## What is here

| Path | What it is |
| --- | --- |
| [`link`](link) | The Link protocol: acknowledged and best-effort messages, and calls with a deadline. |
| [`link/include`](link/include) | The public headers: `tpp/link.h` for C, `tpp/link.hpp` for C++. |
| [`link/drivers`](link/drivers) | The transports for a computer: `udp`, `serial` and `memory`. |
| [`link/examples`](link/examples) | A program to run and copy from. |
| [`tools`](tools) | Checks and build rules that every member shares. |

The protocol, the test vectors and the code generator live in
[link](https://github.com/the-protobuf-project/link). The same link in Kotlin is in
[runtime-kotlin](https://github.com/the-protobuf-project/runtime-kotlin).

## Try it

You need [Bazelisk](https://github.com/bazelbuild/bazelisk) and a C++20 compiler.

```sh
git clone https://github.com/the-protobuf-project/runtime-cpp.git
cd runtime-cpp
bazelisk run //link/examples:thermometer
```

A thermometer and an app talk over UDP on your machine:

```text
device: interval is now 500 ms
app:    21.50 C
done:   the call was answered and the reading acknowledged
```

## Add it to your project

### CMake

Clone or vendor the repository, then:

```cmake
set(TPP_BUILD_TESTS OFF)
add_subdirectory(third_party/runtime-cpp/link)
target_link_libraries(app PRIVATE tpp::link tpp::link_cpp tpp::link_udp)
```

| Target | What it is |
| --- | --- |
| `tpp::link` | The C core. Always link this one. |
| `tpp::link_cpp` | The C++20 API, header-only. |
| `tpp::link_typed` | Typed helpers for C. |
| `tpp::link_udp`, `tpp::link_serial`, `tpp::link_memory` | The drivers. |

### Bazel

In `MODULE.bazel`, with the commit you want:

```starlark
bazel_dep(name = "tpp_runtime_cpp", version = "0.0.0")
git_override(
    module_name = "tpp_runtime_cpp",
    commit = "<commit>",
    remote = "https://github.com/the-protobuf-project/runtime-cpp.git",
)
```

Then depend on `@tpp_runtime_cpp//link`, `@tpp_runtime_cpp//link:cpp` and a driver
such as `@tpp_runtime_cpp//link/drivers/udp`. Bazel 8 and 9 both work.

There is no PlatformIO, ESP-IDF or Arduino package yet. The core is plain C11 with no
operating system calls.

## Use it

Both sides share an id, a channel and a type for each message.
`protoc-gen-link` writes these lines from a `.proto`; you can also write them by hand.

```cpp
#include "tpp/link.hpp"
using namespace tpp::link;

constexpr Topic<Reading> kReading{.id = 32, .channel = 1, .acknowledged = true};
constexpr Method<Interval, Interval> kSetInterval{.id = 33, .channel = 2};
constexpr Limits kLimits{.max_packet = 244, .mtu = TPP_HOST_UDP_MTU, .max_message = 64};
```

The device serves the call and publishes readings:

```cpp
Link<kLimits> device(config, Udp::facts());

device.serve(kSetInterval, [](const Interval& want, Reply<Interval> reply) -> Status {
  return reply.ok(want) ? Status::Ok : Status::Busy;
});
device.publish(kReading, Reading{2150}, now, [](Rpc r) { /* Rpc::Ok: the app has it */ });
```

The app listens and calls:

```cpp
Link<kLimits> app(config, Udp::facts());

app.on(kReading, [](const Reading& r) { /* ... */ });
auto call = app.call(kSetInterval, Interval{500}, 1000 /* ms */, [](const Outcome<Interval>& o) { /* ... */ }, now);
```

Each side gives its link time and bytes from one loop:

```cpp
link.pump(udp, now_ms);
```

Send only after `link.state() == State::Open`, and keep the `Call` that `call` returns:
destroying it cancels the call. The whole program, with the codecs and the loop, is
[`link/examples/thermometer.cc`](link/examples/thermometer.cc).

### From C

The same link without C++ is `tpp/link.h`: you give it memory, bytes and the time, and
it calls you back. [`functions.h`](link/include/tpp/link/functions.h) documents every
function.

### Your own transport

A transport is a class with three functions, and an optional fourth:

| Function | What it does |
| --- | --- |
| `facts()` | Says what the wire promises: its unit size, and whether units arrive whole, intact, in order and always. |
| `send(unit)` | Sends one unit, or returns `Status::WouldBlock`. |
| `receive(buffer)` | Returns the bytes that arrived, 0 for none. |
| `connected()` | Optional. `pump` then starts and ends the session for you. |

Link adds only what the facts leave out. [`link/examples/udp.hpp`](link/examples/udp.hpp)
is a complete one.

## Memory and size

The core allocates nothing, starts no thread and reads no clock. A `Link<Limits>` holds
all of its memory, and its size is known at compile time.

| Build of the core, GCC `-Os` | Code |
| --- | --- |
| Cortex-M4 | 18,437 bytes |
| Cortex-M4 with FPU | 18,429 bytes |
| RISC-V rv32imc | 24,069 bytes |

This misses the 8,192-byte goal of the specification, so the size check in CI fails
until the goal or the code changes. Leave out what you don't use to make it smaller:
`--//link:calls=false`, `--//link:stream=false` and `--//link:counters=false` in Bazel, or
`-DTPP_LINK_CALLS=OFF` and so on in CMake.

## Security

Link has no authentication or encryption. Its checksum finds accidental damage and does
not stop an attacker. Use a transport that has both when you need them.

## Work on it

```sh
bazelisk test //...                                 # everything, with the shared test vectors
bazelisk test --config=asan //...                   # with AddressSanitizer
node docs/assets/kit/render.ts docs/assets --check  # diagrams match their sources
```

Bazel fetches the test vectors from the `link` repository at a pinned commit. The CMake
tests read them from a checkout beside this one:

```sh
git clone https://github.com/the-protobuf-project/link.git ../link
cmake -S . -B build && cmake --build build && ctest --test-dir build
```

A new capability is a new folder at the root and one line in
[`tools/members.txt`](tools/members.txt).

## License

[Apache 2.0](LICENSE)
