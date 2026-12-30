<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Transports in C++

Every driver has two factories, `Connect` and `Use`, and both return the same type: a `Connection` in C++ and a `tpp_link_conn` in C. Changing the wire changes one line.

<p align="center"><img src="../assets/link-factories.svg" alt="Connect opens a wire and owns it, Use borrows one you hold, and both return the same Connection, which your loop pumps." width="900"></p>

| Wire | Open it (C++) | Tried on |
| --- | --- | --- |
| UDP | `udp::Connect(storage, "ip:port", config, options)`, `udp::Use(storage, socket, config, options)` | A computer; a board on its own network |
| Serial or USB | `serial::Connect(storage, "/dev/...", config, options)`, `serial::Use(storage, fd, config, options)` | A computer over a pseudo terminal; the USB socket of an ESP32-S3. No real port on a computer |
| Memory | `memory::Connect(storage, wire.a(), config)`, `memory::Use(...)` | A computer |
| Bluetooth, peripheral | `bluetooth::Connect(storage, memory, "name", config, options)`, `bluetooth::Use(storage, memory, stack, config, options)` | An ESP32-S3 with a phone. On a computer it answers `Unsupported` |
| MQTT 5 through a broker | `mqtt::Connect` (a device), `mqtt::Start` and `mqtt::Link` (a host), `mqtt::Use` | An ESP32-S3 and a computer, with the test broker of runtime-go |
| CAN (ISO-TP) | C only: `tpp_link_can_connect`, `tpp_link_can_use` | A simulated bus. No controller, no board |

The CMake targets and Bazel labels of each driver are in [Install and build](install.md#targets).

| | `Connect` | `Use` |
| --- | --- | --- |
| The transport | Opens what it needs and owns it: a socket, a tty device, one end of a wire in memory, or the Bluetooth stack. | Borrows what you already hold: a socket, an open descriptor, an end, or a Bluetooth stack that you registered the service in and started. |
| Closing | Closes it. | Never closes it, and leaves it as it was. |
| After a failure | Nothing stays open. | Nothing stays open. |

The caller holds the storage and nothing is allocated. After a failure, or a close, the storage is empty and can be used again. The C++ factories are in `udp.hpp`, `serial.hpp`, `memory.hpp`, `bluetooth.hpp` and `mqtt.hpp` under [`link/drivers`](../../link/drivers). The C ones are in the `connect.h` of each driver.

| Driver | The wire promises | Unit size |
| --- | --- | --- |
| UDP | Whole units only | 1,400 bytes by default (`TPP_HOST_UDP_MTU`), 24 to 1,400 |
| Serial | Order only; Link frames the stream, so the limits need `.stream = true` (else `Unsupported`) | 128 bytes by default (`TPP_HOST_PTY_DEFAULT_MTU`), 20 to 65,535 |
| Memory | What the wire is built to state; whole units by default | The unit size of the wire |
| Bluetooth | Whole units, intact, in order, always | `min(ATT_MTU - 3, max_unit)`, at least 20; 244 bytes of `max_unit` by default |
| MQTT | Boundaries, integrity, order; never reliable: the broker may take a unit and lose it | 20 to 65,535; 1,100 by default |

| Option | UDP | Serial | Memory | What it does |
| --- | --- | --- | --- | --- |
| `bind_address`, `bind_port` | yes | | | `Connect` only. The local IPv4 address (default 0.0.0.0, so that the route to the peer picks it) and port (default any). |
| `mtu` | yes | yes | | The unit size the transport states. 0 is the default; out of range is `Unsupported`. |
| `require` | yes | yes | yes | `TPP_LINK_T_ORDERED` and `TPP_LINK_T_RELIABLE` bits the link needs. A bit the transport lacks is `Unsupported`. |
| `missing` | yes | yes | yes | Receives the bits that were required and are missing. |
| `os_error` | yes | yes | | Receives `errno` when the result is `Io`. |
| `wake_signal` | yes | yes | yes | The application's signal for [`wake()`](#wake-a-sleeping-loop). |

In C the options are `tpp_link_{udp,serial,memory}_options`, written with `TPP_LINK_HEAD(...)` first. A null pointer takes the defaults. Bluetooth has two options, `encrypted` (off by default) and `os_error`. In memory, `memory::Wire<Mtu>` holds the two queues, and `wire.a()` and `wire.b()` are its ends. Declare the wire before the `Storage` of both links, so that it lives longer: a link says goodbye over the wire when its storage goes.

## Serial

A pseudo terminal has two ends, so one program opens one by path and holds the other. The limits say `stream = true`, because Link frames a byte stream itself.

```cpp
// a serial line is a stream of bytes: the limits say stream = true
inline constexpr Limits kLine{.max_packet = 244, .mtu = 244, .max_message = 64, .stream = true};
constinit Storage<kLine> g_device, g_app;

auto device = serial::Connect(g_device, ptsname(master), kConfig, serial::Options{.os_error = &os_error});  // opens the path and owns it
auto app = serial::Use(g_app, master, kConfig);                                                           // borrows a non-blocking descriptor
```

## MQTT

The device and the app are the programs of [Both sides in C++](both-sides.md) with the factory lines below. The broker is a test broker of runtime-go: loopback, no authentication, no TLS.

```sh
(cd link/mqtt/internal/broker && GOWORK=off GOPROXY=off go build -o /tmp/mqbroker/broker .)   # in a checkout of runtime-go
/tmp/mqbroker/broker -addr 127.0.0.1:18830       # prints: LISTENING 127.0.0.1:18830
```

```cpp
// the device
constinit tpp_mqtt_client g_client = {};  // the minimal MQTT 5 client of this repository: platforms/stacks/mqtt/client
constinit std::uint8_t g_client_buffer[TPP_MQTT_CLIENT_BUFFER(kLimits.mtu)] = {};
constinit mqtt::Device<kLimits.mtu> g_memory;  // the memory of the connection to the broker

static tpp_mqtt_ops port = {};  // static: the link keeps a pointer to it until the storage ends
if (tpp_mqtt_client_init(&g_client, g_client_buffer, sizeof g_client_buffer, nullptr, &port) != TPP_LINK_OK) return 1;
auto made = mqtt::Connect(g_storage, g_memory, port, "thermometer", kConfig, {.broker = "127.0.0.1:18830"});

// the host: one link, to one device
constinit mqtt::Host<1, kLimits.mtu> g_host;
static const char* const devices[] = {"thermometer"};
mqtt::Start(g_host, port, {.broker = "127.0.0.1:18830", .client_id = "thermometer-app"}, devices, 1);
auto made = mqtt::Link(g_storage, g_host, "thermometer", kConfig);
```

Link the programs with `tpp::link_mqtt` and `tpp_link_mqtt_client`. A device subscribes to `<prefix>/<device id>/to-device`, with the prefix `tpp/link` unless `Options::prefix` says another. The other options of `mqtt::Options`, with their defaults: `unit` 1,100, `inflight` 16, `keep_alive_s` 60, `reconnect_min_ms` 1,000 and `reconnect_max_ms` 60,000. `mqtt::Use` takes a client that you connected (set `Options::connack`).

> [!WARNING]
> `tpp_mqtt_ops` must be `static`, or live as long as the storage. The link keeps a pointer to it until the storage ends. As a local variable it made the program die with signal 11 when `main` returned.

> [!NOTE]
> Not tried: the Bazel tests against a broker (`cd link && bazelisk test //drivers/mqtt/... --@tpp_runtime_cc.link//bazel/external:mqtt_broker=/tmp/mqbroker/broker`). With the flag empty, which is the default, Bazel skips each of them.

## Bluetooth

Peripheral role. The memory of the binding is declared before the storage, which ends first. This is the line of the ESP32-S3 example, [`main.cpp`](../../link/examples/esp32s3/main/main.cpp):

```cpp
constinit tpp::link::bluetooth::Memory<> g_bluetooth;  // 244 bytes of unit and 8 slots by default
auto made = tpp::link::bluetooth::Connect(g_storage, g_bluetooth, CONFIG_LINK_EXAMPLE_NAME, thermometer::kConfig);
```

On a computer the binding is a stub and answers `Unsupported`.

## CAN

C only, over a port of your controller ([how to write one](../../link/platforms/ports.md#the-can-ports)). The options and the identifiers are in [`can.h`](../../link/drivers/can/can.h). `tpp_link_can_fixed_ids` makes the 29-bit pair of the fixed form. The shape of a call:

```cpp
tpp_link_can_options opt = {};
opt.struct_size = sizeof(opt);
opt.abi_version = TPP_LINK_ABI_VERSION;
opt.port = &port;  opt.state = &state;                          // the port, and the state of the link (zeroed)
opt.buffer = buffer.data();  opt.buffer_len = sizeof buffer;    // TPP_LINK_CAN_BUFFER_H(unit, hand_over) bytes
opt.tx_id = tx;  opt.rx_id = rx;  opt.flags = flags;            // 11-bit identifiers that differ; TPP_CAN_F_EXT, _FD, _BRS
opt.unit = unit;                                                // 24 to 65,535 (0 is 244)
rc = tpp_link_can_use(&conn, &opt, &cfg, memory, memory_len);   // tpp_link_can_connect opens the port by name instead
```

The CAN tests run over a simulated bus. There is no controller and no board.

## Wake a sleeping loop

A device that sleeps sleeps in `Connection::wait`. A sensor interrupt, a button or an alarm ends that sleep with `Connection::wake()` (C: `tpp_link_conn_wake`), from a task or from an interrupt handler, over every wire. The wait returns `Ok`, as when it returns early, and the loop reads its own flags. A wake that finds nobody waiting is kept, and one wake ends one wait.

UDP, serial and memory take the application's signal in their options (`wake_signal`, initialised in the task that runs the loop). Bluetooth has its own. On lwIP (the Pico and ESP-IDF UDP) a wake during a wait may end it up to 10 ms late (`TPP_LWIP_WAKE_SLICE_MS`). The table for each wire is in [api.md](https://github.com/the-protobuf-project/link/blob/main/docs/api.md), section 7.2.

> [!NOTE]
> Not tried: the interrupt tests on QEMU for FreeRTOS and Zephyr, and the UART ports of the three boards.

## Write your own transport

A transport is a class with three functions, and an optional fourth:

| Function | What it does |
| --- | --- |
| `facts()` | Says what the wire promises: its unit size, and whether units arrive whole, intact, in order and always. |
| `send(unit)` | Sends one unit, or returns `Status::WouldBlock`. |
| `receive(buffer)` | Returns the bytes that arrived, 0 for none. |
| `connected()` | Optional. `pump` then starts and ends the session for you. |

The session starts with the nonce of `Config::nonce`, used as it is. `pump` never makes one up: without a source, or with one that gives 0, it starts nothing, `nonce_status()` says `InvalidArgument` or `Io`, and `pump` asks again after 100 ms. The factories of the drivers hand in the nonce source of their board.

[`OpsTransport`](../../link/drivers/conn/conn.hpp) is a complete transport. A minimal one without `connected()`, so that the application calls `up` and `down` itself, is the `Plain` struct of [`open_test.cc`](../../link/tests/cpp/api/open_test.cc). In C a transport is a `tpp_link_transport_ops` ([`transport.h`](../../link/include/tpp/link/transport.h)). The parts that a driver's factory is made of (`tpp_link_conn_begin`, `_bind`, `_finish`, `_fail`) are at the end of [`conn.h`](../../link/drivers/conn/conn.h).
