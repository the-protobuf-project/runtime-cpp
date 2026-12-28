# link

The Link member of [runtime-cpp](../README.md): messages and calls between a device and
anything else. This guide covers the transport factories, `Connect` and `Use`. The root README
has the quick start; the headers are in [`include`](include), and
[`functions.h`](include/tpp/link/functions.h) documents the C core.

> **Status: draft.** The drivers are tested on macOS. Three boards compile and link, and nothing has
> run on a real board. Nothing is published. [What was verified](#one-source-a-computer-and-three-boards).

## Connect and Use

<p align="center"><img src="../docs/assets/link-factories.svg" alt="Connect opens a transport and owns it, Use borrows one you hold, and both return the same Connection, which your loop pumps." width="900"></p>

Every driver has two factories, and both return the same type: a `Connection` in C++ and a
`tpp_link_conn` in C. Changing the transport changes one line.

| | `Connect` | `Use` |
| --- | --- | --- |
| The transport | Opens what it needs and owns it: a socket, a tty device, one end of a wire in memory, or the Bluetooth stack. | Borrows what you already hold: a socket, an open descriptor, an end, or a Bluetooth stack that you registered the service in and started. |
| Closing | Closes it. | Never closes it, and leaves it as it was. |
| After a failure | Nothing stays open. | Nothing stays open. |

The caller holds the storage, and nothing is allocated: a static `constinit Storage<L>` in C++,
or a `tpp_link_conn` and aligned memory in C. After a failure, or a close, the storage is empty and
can be used again.

| Driver | C++ | C | The wire promises | Unit size |
| --- | --- | --- | --- | --- |
| UDP | `udp::Connect(storage, "ip:port", config, options)`, `udp::Use(storage, socket, config, options)` | `tpp_link_udp_connect`, `tpp_link_udp_use` | Whole units only | 1,400 bytes by default (`TPP_HOST_UDP_MTU`), 24 to 1,400 |
| Serial | `serial::Connect(storage, "/dev/...", config, options)`, `serial::Use(storage, fd, config, options)` | `tpp_link_serial_connect`, `tpp_link_serial_use` | Order only; Link frames the stream | 128 bytes by default (`TPP_HOST_PTY_DEFAULT_MTU`), 20 to 65,535 |
| Memory | `memory::Connect(storage, end, config, options)`, `memory::Use(storage, end, config, options)` | `tpp_link_memory_connect`, `tpp_link_memory_use` | What the wire is built to state; whole units by default | The unit size of the wire |
| Bluetooth, peripheral role | `bluetooth::Connect(storage, memory, "name", config, options)`, `bluetooth::Use(storage, memory, stack, config, options)` | `tpp_link_bluetooth_connect`, `tpp_link_bluetooth_use` | Whole units, intact, in order, always | `min(ATT_MTU - 3, max_unit)`, at least 20; 244 bytes of `max_unit` by default |

The C++ factories are in `udp.hpp`, `serial.hpp`, `memory.hpp` and `bluetooth.hpp` under
[`drivers`](drivers), and the C ones in the `connect.h` next to them. A serial link needs
`Limits{... .stream = true}`; without it the factory answers `Unsupported`. In memory, `memory::Wire<Mtu>`
holds the two queues, and `wire.a()` and `wire.b()` are its ends.

### Options

| Option | UDP | Serial | Memory | What it does |
| --- | --- | --- | --- | --- |
| `bind_address`, `bind_port` | yes | | | `Connect` only. The local IPv4 address (default the wildcard 0.0.0.0, so that the route to the peer picks it) and port (default any). |
| `mtu` | yes | yes | | The unit size the transport states. 0 is the default; out of range is `Unsupported`. |
| `require` | yes | yes | yes | `TPP_LINK_T_ORDERED` and `TPP_LINK_T_RELIABLE` bits the link needs. A bit the transport lacks is `Unsupported`. |
| `missing` | yes | yes | yes | Receives the bits that were required and are missing. |
| `os_error` | yes | yes | | Receives `errno` when the result is `Io`. |

In C the options are `tpp_link_{udp,serial,memory}_options`, written with
`TPP_LINK_HEAD(...)` first; a null pointer takes the defaults.

Bluetooth has two options, `encrypted` (off by default) and `os_error`, which receives the stack's own code when the result is `Io`. The largest unit and the
queue come with `bluetooth::Memory<MaxUnit, Slots>` (244 and 8 by default), the binding's bytes beyond the `Storage`; declare it before the `Storage`. On a computer there is
no stack: the stub answers `Unsupported` to `Connect` and `Use`.

## Send, receive and pump

The rest of the example works on the `Connection`: `->` reaches the link, and `pump(now)` moves
bytes. This is the start of `Run` in [`examples/thermometer.cc`](examples/thermometer.cc), after
a factory built `made_device` and `made_app`:

```cpp
int Run() {
  Line line;
  auto made_device = line.Device();
  auto made_app = line.App();
  if (!made_device || !made_app) return 1;
  const Connection device = made_device.value(), app = made_app.value();

  bool replied = false, read = false, acknowledged = false;
  device->serve(kSetInterval, [](const Interval& want, Reply<Interval> reply) -> Status {
    std::printf("device: interval is now %u ms\n", static_cast<unsigned>(want.ms));
    return reply.ok(want) ? Status::Ok : Status::Busy;
  });
  app->on(kReading, [&read](const Reading& r) {
    std::printf("app:    %.2f C\n", r.centi_c / 100.0);
    read = true;
  });
```

Each side gives its link time and bytes from one loop. Send only after `state() == State::Open`,
and keep the `Call` that `call` returns: destroying it cancels the call. Here one loop drives both
sides; on real hardware each side pumps its own link.

```cpp
const std::uint64_t now = NowMs();
device.pump(now);
app.pump(now);
if (!sent && device->state() == State::Open && app->state() == State::Open) {
  sent = true;
  auto started = app->call(kSetInterval, Interval{500}, 1000, [&replied](const Outcome<Interval>& o) { replied = o.ok(); }, now);
  if (!started) return 1;
  call = std::move(started.value());
  if (!device->publish(kReading, Reading{2150}, now, [&acknowledged](Rpc r) { acknowledged = r == Rpc::Ok; })) return 1;
}
```

`pump` returns when to come back, in your milliseconds, and `UINT64_MAX` when only an event
will wake the link.

## In C

`tpp_link_conn_memory_size(config)` is the number of bytes of memory a factory needs for
a configuration, for any driver; it is 0 for an invalid configuration. Align the memory to
`TPP_LINK_ALIGN` (8). A `tpp_link_conn` is 320 bytes on a 64-bit machine and 264 on a
32-bit one.

| Function | What it does |
| --- | --- |
| `tpp_link_conn_link(conn)` | The `tpp_link` of the connection, for every other `tpp_link_*` call. Null for an empty one. |
| `tpp_link_conn_step(conn, now_ms, &next_ms)` | One step of the loop: the first step starts the handshake, then receive, tick and send. `next_ms` may be null. |
| `tpp_link_conn_close(conn)` | Closes the link, then what `connect` opened, and zeroes the conn. Harmless on an empty conn and harmless twice. |

Both ends step until the handshake is over, in `connect_test.cc` of the memory driver:

```cpp
bool Open(tpp_link_conn& a, tpp_link_conn& b, std::uint64_t& now) {
  for (const std::uint64_t end = now + 200; now < end; now++) {
    tpp_link_conn_step(&a, now, nullptr);
    tpp_link_conn_step(&b, now, nullptr);
    if (tpp_link_get_state(tpp_link_conn_link(&a)) == TPP_LINK_STATE_OPEN && tpp_link_get_state(tpp_link_conn_link(&b)) == TPP_LINK_STATE_OPEN) return true;
  }
  return false;
}
```

## When it fails

Nothing stays open, and the storage is empty. `tpp_link_*` returns the code, and the C++ factories
return the `Status` of the same name.

| `Status` | C code | When |
| --- | --- | --- |
| `InvalidArgument` | `TPP_LINK_E_INVALID_ARGUMENT` | A null or malformed address, a bad configuration, memory that is not aligned, a descriptor that is not of the right kind, an end above 1. |
| | `TPP_LINK_E_ABI_MISMATCH` | An options or config structure with a wrong `struct_size` or `abi_version`. C only. |
| | `TPP_LINK_E_BUFFER_TOO_SMALL` | The memory is smaller than `tpp_link_conn_memory_size`. C only. |
| `Unsupported` | `TPP_LINK_E_UNSUPPORTED` | A required bit the transport lacks, a unit size out of range, or a byte stream without `Limits::stream`. |
| `Io` | `TPP_LINK_E_IO` | The operating system refused to open the transport; `os_error` has `errno`. UDP and serial. For Bluetooth the stack refused, and `os_error` has the stack's code. |
| `BadState` | `TPP_LINK_E_BAD_STATE` | The storage is in use, or the end in memory is closed. |

The tests that show each refusal are `factories_test.cc` in [`tests/factories`](tests/factories) and
`connect_test.cc` in each driver. They also check that no descriptor leaks.

## Closing

`Connection::close()`, `Storage::release()`, the end of the storage and `tpp_link_conn_close` do the
same: the link is asked to close, the CLOSE it hands out is offered to the transport once, and
the transport is closed if `Connect` opened it. Nothing waits. If the transport refuses the
unit, the CLOSE does not leave. Closing twice
is harmless, and every copy of a `Connection` is closed with it. In
`factories_test.cc`, the peer of a closing link over UDP, serial and memory sees the session end with
`TPP_LINK_LOST_CLOSE`. There `a` is a `Connection` and `sa` its storage:

```cpp
a.close();  // asks the link to close and offers the CLOSE once: B hears it
EXPECT_FALSE(a.open());
EXPECT_FALSE(sa.in_use());
```

## Your own transport

A transport needs `facts()`, `send(unit)` and `receive(buffer)`; `connected()` is optional (with it, `pump` starts the
session from `Config::nonce`, and without a source that gives a value it starts nothing: `nonce_status()`). This one,
from `open_test.cc` in [`tests/cpp`](tests/cpp), has no `connected()`, so the application calls `up` and
`down` itself. `Port` is a transport of that test, in `rig.hpp`.

```cpp
struct Plain {  // a Transport without connected(): the application calls up and down
  Port& p;
  Facts facts() const { return p.facts(); }
  Status send(std::span<const std::byte> u) { return p.send(u); }
  Result<std::size_t> receive(std::span<std::byte> b) { return p.receive(b); }
} ta{pa}, tb{pb};
static_assert(Transport<Plain> && !ConnectionAware<Plain>);
Link<kLimits> a(MakeConfig(), pa.facts()), b(MakeConfig(), pb.facts());
EXPECT_ST(a.up(0x1111, 10), Ok);
EXPECT_ST(b.up(0x2222, 10), Ok);
for (std::uint64_t t = 10; t < 40; ++t) {
  for (int i = 0; i < 20; ++i) a.pump(ta, t), b.pump(tb, t);
}
EXPECT_TRUE(a.state() == State::Open && b.state() == State::Open);
```

[`OpsTransport`](drivers/conn/conn.hpp) is the transport of every `Connection`: it wraps the
operations that a driver bound in the storage. In C, a transport is a
`tpp_link_transport_ops` ([`transport.h`](include/tpp/link/transport.h)); the parts a driver's
factory is made of (`tpp_link_conn_begin`, `_bind`, `_finish` and `_fail`) are at the end of
[`conn.h`](drivers/conn/conn.h).

## One source, a computer and three boards

The application of the thermometer, [`examples/thermometer/device.hpp`](examples/thermometer/device.hpp), knows no transport, no operating system and no board. The same
source runs in the host program on a computer and on an ESP32-S3. Its loop pumps the link and waits until the time that `pump` gave back:

```cpp
  void Run(std::uint32_t readings = 0) {
    while (c_.open() && (readings == 0 || acknowledged_ < readings)) c_.wait(Step(tpp_os_now_ms()));
  }
```

From `examples/thermometer/device.hpp`. What differs is one line, the factory that names the transport. In the host program, [`examples/thermometer.cc`](examples/thermometer.cc):

```cpp
  Result<Connection> Device() { return udp::Connect(g_device, to_app, kConfig, udp::Options{.bind_port = device_port}); }
```

On the ESP32-S3, over Bluetooth, which is the default of [`examples/esp32s3/main/main.cpp`](examples/esp32s3/main/main.cpp):

```cpp
  auto made = tpp::link::bluetooth::Connect(g_storage, g_bluetooth, CONFIG_LINK_EXAMPLE_NAME, thermometer::kConfig);
```

The build chooses the board, never the application. Three boards have a folder next to the computer: an ESP32-S3 (ESP-IDF), a Raspberry Pi Pico 2 W (Pico SDK with
FreeRTOS) and a Nordic nRF52840 DK (Zephyr). Only the ESP32-S3 has run anything on hardware: Bluetooth (with a Pixel 9 Pro on Android 17), serial over the chip's USB socket and UDP over Wi-Fi (the board's own network, a Mac as its client: "201 calls taken at 250 ms, one at 1000 ms, no reset", ESP32-S3 rev v0.2, 2026-12-28, by the board's log; the output of the app was not kept). The MQTT variant has started its connections on the board, but no call over it is recorded; nothing has run on a Pico 2 W or an nRF52840 DK. What each transport got, on each board:

| Board | UDP | Serial | Bluetooth |
| --- | --- | --- | --- |
| host (run on macOS only; Linux not run) | tests ran | tests ran (a pty) | not supported (the binding is tested with a fake stack) |
| esp32s3 (ESP-IDF 6.1.0) | ran on a board (the board's own network) | USB socket: ran on a board; UART pins: compiles only | ran on a board (Pixel 9 Pro, Android 17) |
| pico2w (Pico SDK 2.3.1, FreeRTOS-Kernel V11.3.3) | compiles only (optional target) | compiles only | compiles only (optional target) |
| nrf52840dk (Zephyr 4.5.1) | not supported | compiles only | compiles only, without pairing |

"Tests ran" means a test of the repository ran and passed. "Ran on a board" means the thermometer of `examples/esp32s3` ran on an ESP32-S3 with that transport (the record is in that folder's README.md). "Compiles only" means compiled and linked. The nRF52840 DK build has no SMP, so `encrypted` answers
`UNSUPPORTED` there. The operating system ports: posix tests ran; freertos tests ran in QEMU (`mps2-an385`) and its ESP-IDF flavour compiles only; zephyr tests ran in QEMU (`qemu_cortex_m3`).
Arduino on ESP32 and PlatformIO are not built.

BTstack and the radio driver that the Pico SDK ships are not part of this repository and are never copied into it. Their targets are optional and nothing else depends on them.
BTstack's own licence forbids commercial use without an agreement with its authors, and the Pico SDK's licence for the radio driver allows use on the Pico W family boards
only. Whoever ships a product reads those licences.

To port to a fourth board, see [How to add a board](platforms/README.md).

## Targets

| What | Bazel | CMake |
| --- | --- | --- |
| The C core | `//link` | `tpp::link` |
| The C++ API | `//link:cpp` | `tpp::link_cpp` |
| The connection, in C | `//link/drivers/conn` | `tpp::link_conn` |
| The connection, in C++ | `//link/drivers/conn:cpp` | `tpp::link_conn` with `tpp::link_cpp` |
| UDP | `//link/drivers/udp` (C), `//link/drivers/udp:cpp` (C++) | `tpp::link_udp` |
| Serial | `//link/drivers/serial` (C), `//link/drivers/serial:cpp` (C++) | `tpp::link_serial` |
| Memory | `//link/drivers/memory` (C), `//link/drivers/memory:cpp` (C++) | `tpp::link_memory` |
| Bluetooth | `//link/drivers/bluetooth` (C), `//link/drivers/bluetooth:cpp` (C++) | `tpp::link_bluetooth`, and `tpp::link_bluetooth_stub` |
| MQTT 5 through a broker | `//link/drivers/mqtt` (C), `//link/drivers/mqtt:cpp` (C++), with a client of [`platforms/stacks/mqtt`](platforms/stacks/mqtt) | `tpp::link_mqtt` (needs googletest for its tests) |
| Several services on one link, in C | `//link/hub` | `tpp::link_hub` |

The MQTT driver ([`docs/mqtt.md`](../docs/mqtt.md)) has tests against a broker program on 127.0.0.1: build the Go test broker (`cd link/mqtt/internal/broker` in runtime-go, then `GOWORK=off GOPROXY=off go build -o /tmp/mqbroker/broker .`) and run `bazelisk test //link/drivers/mqtt/... --//tools/external:mqtt_broker=/tmp/mqbroker/broker`; with the flag empty (the default) Bazel skips each of them and the summary says SKIPPED, and with a name that is not a program they fail and print the build command. `--//link:security=true` adds a protected session whose payloads the test relay must not read.

The example and its tests, one for each transport:

```sh
bazelisk run //link/examples:thermometer              # over UDP
bazelisk run //link/examples:thermometer -- memory    # over a wire in memory
bazelisk test //link/examples:thermometer_udp_test //link/examples:thermometer_memory_test
ctest --test-dir build -R example_thermometer         # the same two in CMake
```

## Layout

| Path | What it is |
| --- | --- |
| [`include`](include) | The public headers. |
| [`src`](src) | The C core. |
| [`hub`](hub) | The hub of `tpp/link_hub.h`: several generated services on one link ([in the README of the repository](../README.md#several-services-on-one-link-c)). |
| [`drivers`](drivers) | `udp`, `serial`, `memory` and `bluetooth`, and `conn` and `shared` that they build on. |
| [`platforms`](platforms) | The OS ports, the stack ports and the boards. [How to add a board](platforms/README.md). |
| [`examples`](examples) | `thermometer.cc`, over UDP or in memory. |
| [`tests`](tests) | The tests, including `factories`, which runs one body over the three drivers. |
| [`benches`](benches), [`fuzz`](fuzz) | Benchmarks and fuzz checks. |
