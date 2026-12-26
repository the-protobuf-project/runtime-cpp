# runtime-cpp

[![License](https://img.shields.io/badge/license-Apache%202.0-blue.svg)](LICENSE)

**The C and C++ runtime beneath every generated service.**

One folder per capability, and each one installs on its own. The core of a
capability is C with a C ABI, so any language can call it; C++ sits on top and
adds types, not behaviour. The first is [`link`](link): messages and calls
between a device and anything else, over UDP, a serial line or your own transport.

<p align="center"><img src="docs/assets/layers.svg" alt="Your code calls the C++ or the C API. Both sit on one C core, whose bytes go over the UDP, serial or memory driver." width="900"></p>

Your code calls the C++ or the C API; both use one C core, and a driver carries
the bytes.

> **Status: draft.** Nothing is released or published, and the API will change. It is
> tested on macOS; the cross builds for Cortex-M4 and RISC-V compile, but **nothing has
> run on a real board yet**.

## What is here

| Path | What it is |
| --- | --- |
| [`link`](link) | The Link protocol: acknowledged and best-effort messages, and calls with a deadline. [Guide to the factories](link/README.md). |
| [`link/include`](link/include) | The public headers: `tpp/link.h` for C, `tpp/link.hpp` for C++. |
| [`link/drivers`](link/drivers) | The transports for a computer: `udp`, `serial` and `memory`, each with a `Connect` and a `Use` factory. |
| [`link/drivers/conn`](link/drivers/conn) | The connection every factory fills: `tpp_link_conn` in C, `Storage` and `Connection` in C++. |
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

The same program over a wire in memory, with no socket, is
`bazelisk run //link/examples:thermometer -- memory`. It prints the same three lines, the
first two in the other order.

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
| `tpp::link_cpp` | The C++20 API, header-only. It also holds the C++ side of the factories. |
| `tpp::link_typed` | Typed helpers for C. |
| `tpp::link_udp`, `tpp::link_serial`, `tpp::link_memory` | The drivers, with their `Connect` and `Use` factories. |
| `tpp::link_conn` | The connection the factories share. The drivers already depend on it. |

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

Then depend on `@tpp_runtime_cpp//link`, `@tpp_runtime_cpp//link:cpp` and a driver:
`@tpp_runtime_cpp//link/drivers/udp:cpp` for the C++ factories, or
`@tpp_runtime_cpp//link/drivers/udp` for the C ones. `serial` and `memory` are named
the same way. Bazel 8 and 9 both work.

There is no PlatformIO, ESP-IDF or Arduino package yet. The core is plain C11 with no
operating system calls. The drivers are for a computer, not for a device.

## Use it

Both sides share an id, a channel and a type for each message, and each link lives in a
`Storage` you own: no heap, constant-initialised. These lines and the factory lines below
are from [`link/examples/thermometer.cc`](link/examples/thermometer.cc).

```cpp
// What both sides share: an id, a channel and a type for each message. protoc-gen-link writes this from a .proto.
constexpr Topic<Reading> kReading{.id = 32, .channel = 1, .acknowledged = true};
constexpr Method<Interval, Interval> kSetInterval{.id = 33, .channel = 2};
constexpr Limits kLimits{.max_packet = 244, .mtu = TPP_HOST_UDP_MTU, .max_message = 64};
constexpr Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};

// The memory of both links: yours, and constant-initialised, so nothing runs before main.
static constinit Storage<kLimits> g_device, g_app;
```

### Open a link

A factory joins a `Storage`, a transport and a `Config`, and returns a `Connection`: the same
type for every transport, so changing the transport changes one line. Over UDP:

```cpp
Result<Connection> Device() { return udp::Connect(g_device, to_app, kConfig, udp::Options{.bind_port = device_port}); }
Result<Connection> App() { return udp::Connect(g_app, to_device, kConfig, udp::Options{.bind_port = app_port}); }
```

And over a wire in memory:

```cpp
Result<Connection> Device() { return memory::Connect(g_device, wire.a(), kConfig); }
Result<Connection> App() { return memory::Connect(g_app, wire.b(), kConfig); }
```

`Connect` and `Use` differ in who owns the transport:

| | `Connect` | `Use` |
| --- | --- | --- |
| The transport | Opens what it needs, or takes it over, and owns it. | Borrows what you already hold. |
| Closing | Closes it. | Never closes it, and leaves it as it was. |

`Use` over a descriptor you opened, which stays open afterwards (from
`link/tests/factories/factories_test.cc`; `Store` is a `Storage` of the test's limits):

```cpp
{
  Store s;
  ASSERT_TRUE(serial::Use(s, line.master_fd(), kConfig));
}
EXPECT_NE(fcntl(line.master_fd(), F_GETFD), -1);  // the caller's descriptor is still open
```

A failure comes back as a `Status`, such as `Status::Io` when the operating system refuses.
Nothing stays open, and the storage can be used again; the
[guide](link/README.md#when-it-fails) lists the codes.

Then `serve`, `on`, `call` and `publish` work through `->`, and a loop calls `pump(now)`. The
[guide](link/README.md#send-receive-and-pump) walks through
[`thermometer.cc`](link/examples/thermometer.cc), the whole program.

### From C

The same factories without C++ are `tpp_link_{udp,serial,memory}_{connect,use}` in the
`connect.h` of each driver. You give a `tpp_link_conn` and memory of
`tpp_link_conn_memory_size(config)` bytes, aligned to `TPP_LINK_ALIGN`, and get back a
code. No short C program in this repository uses them, so this is the test of the memory
driver, [`connect_test.cc`](link/drivers/memory/connect_test.cc). `a` and `b` are
`tpp_link_conn`, `w.pair` is a wire in memory, `c` the config, `ma` and `mb` the memory:

```cpp
ASSERT_EQ(tpp_link_memory_connect(&a, &w.pair, 0, nullptr, &c, ma.data(), ma.size()), TPP_LINK_OK);
ASSERT_EQ(tpp_link_memory_use(&b, &w.pair, 1, nullptr, &c, mb.data(), mb.size()), TPP_LINK_OK);
EXPECT_EQ(a.struct_size, sizeof a);
EXPECT_EQ(a.ops.mtu, kMtu);
EXPECT_EQ(a.ops.flags, static_cast<std::uint32_t>(TPP_LINK_T_BOUNDARIES));
tpp_link_conn_close(&a);
tpp_link_conn_close(&b);
tpp_link_conn_close(&a);  // twice: harmless
```

`tpp_link_conn_step` is the loop; [more in the guide](link/README.md#in-c).

### Your own transport

A transport is a class with three functions, and an optional fourth:

| Function | What it does |
| --- | --- |
| `facts()` | Says what the wire promises: its unit size, and whether units arrive whole, intact, in order and always. |
| `send(unit)` | Sends one unit, or returns `Status::WouldBlock`. |
| `receive(buffer)` | Returns the bytes that arrived, 0 for none. |
| `connected()` | Optional. `pump` then starts and ends the session for you. |

Link adds only what the facts leave out. [`OpsTransport`](link/drivers/conn/conn.hpp) is a
complete one, and the [guide](link/README.md#your-own-transport) shows another from a test.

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
