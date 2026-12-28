# runtime-cpp

[![License](https://img.shields.io/badge/license-Apache%202.0-blue.svg)](LICENSE)

**The C and C++ runtime beneath every generated service.**

One folder per capability, and each one installs on its own. The core of a
capability is C with a C ABI, so any language can call it; C++ sits on top and
adds types, not behaviour. The first is [`link`](link): messages and calls
between a device and anything else, over UDP, a serial line or your own transport.

<p align="center"><img src="docs/assets/layers.svg" alt="Your code calls the C++ or the C API. Both sit on one C core, whose bytes go over the UDP, serial, memory or Bluetooth driver." width="900"></p>

Your code calls the C++ or the C API; both use one C core, and a driver carries
the bytes.

> **Status: draft.** Nothing is released or published, and the API will change. It is
> tested on macOS; the cross builds for Cortex-M4 and RISC-V compile, and three boards
> compile and link; **only the ESP32-S3 has run anything on a real board** (Bluetooth, USB serial, UDP over Wi-Fi: see the table below). The
> [table of what was verified](#one-source-a-computer-and-three-boards) says what each part got.

## What is here

| Path | What it is |
| --- | --- |
| [`link`](link) | The Link protocol: acknowledged and best-effort messages, calls with a deadline, and streaming calls. [Guide to the factories](link/README.md). |
| [`link/include`](link/include) | The public headers: `tpp/link.h` for C, `tpp/link.hpp` for C++. |
| [`link/drivers`](link/drivers) | The transports: `udp`, `serial`, `memory` and `bluetooth` (the peripheral role; on a computer it is a stub that answers `UNSUPPORTED`), each with a `Connect` and a `Use` factory. |
| [`link/platforms`](link/platforms) | The platform layer: OS ports, stack ports and boards. [How to add a board](link/platforms/README.md). |
| [`link/hub`](link/hub) | The hub that lets several generated services share one link, in C: [several services on one link](#several-services-on-one-link-c). |
| [`link/drivers/conn`](link/drivers/conn) | The connection every factory fills: `tpp_link_conn` in C, `Storage` and `Connection` in C++. |
| [`link/examples`](link/examples) | A program to run and copy from. |
| [`firmware`](firmware) | The device side of an application: pins, the life states, safe values, the crash loop rule and the runner (build 1; on a computer only, no board yet). [README](firmware/README.md). |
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
with the app line first. Over UDP the first two lines can come in either order.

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

ESP-IDF has a component, [`link/platforms/boards/esp32s3/tpp_link`](link/platforms/boards/esp32s3/tpp_link), and PlatformIO has a manifest,
[`link/library.json`](link/library.json), for the ESP32-S3 only. The PlatformIO build and Arduino on ESP32 are not built. The Pico SDK and Zephyr
have files of their own: [how an application picks its board](link/platforms/README.md#how-an-application-picks-its-board). The core is plain C11 with no
operating system calls; the clock and the signal are in the platform layer.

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

### Several services on one link (C)

A link has one set of callbacks, so two generated services cannot both own it. The hub, `tpp/link_hub.h`, is their one owner: it keeps the services in a list, writes its own callbacks into the
`tpp_link_config` and gives every message, call, item and event to the service that owns it. It is caller storage, with no heap, no static data and no limit on the number of services but memory.
The design is section 12.13 of [generator.md](https://github.com/the-protobuf-project/link/blob/main/docs/generator.md); the generated `X_link_attach` of each service calls `tpp_link_hub_attach`.
Link with `//link/hub` (CMake: `tpp::link_hub`); the header is in `//link:headers`. The tests in [`link/tests/hub`](link/tests/hub) write two and three services by hand
([`rig.h`](link/tests/hub/rig.h)) and drive two real links over a wire in memory ([`wire_test.cc`](link/tests/hub/wire_test.cc)).

```c
static tpp_link_hub hub;                         /* zero is the start state */
static thermo_link thermometer;                  /* the generated service objects: static, zero before attach, a tpp_link_hub_node first in each */
static device_link device;

tpp_link_hub_on_event(&hub, on_event, NULL);     /* 1. your own events, if you want them: the config's on_event is the hub's */
thermo_link_attach(&hub, &thermometer);          /* 2. every service, in any order, before the link exists */
device_link_attach(&hub, &device);
tpp_link_hub_fill(&hub, &cfg);                   /* 3. the table, the callbacks and cfg.user go into cfg; the hub is frozen */
/* connect with cfg; then thermo_link_use(&thermometer, link, &codecs) and device_link_use(...) */
for (;;) {                                       /* 4. the loop: poll every service, and step again while a poll did something */
    do { tpp_link_conn_step(&conn, now, &next_ms); } while (tpp_link_hub_poll(&hub, now) != 0);
    tpp_link_conn_wait(&conn, next_ms);
}
```

| Function | What it does | Refuses (`INVALID_ARGUMENT`, nothing changed) |
| --- | --- | --- |
| `tpp_link_hub_on_event(hub, fn, user)` | Stores your hook; the hub calls it last, once for every event, also those no service owns. | NULL, a frozen hub, a second hook. |
| `tpp_link_hub_attach(hub, node, table, ops, window)` | Adds a service to the list, in the order of the calls. | NULL, a service already attached, a frozen hub, a table with other `names_count`, `names_digest` or `schema_digest` than the first service's. |
| `tpp_link_hub_fill(hub, cfg)` | Writes the table, `on_message`, `on_request`, `on_item`, `on_ritem`, `on_event` and `user` into `cfg`, raises `stream_window` to the highest need of a service, and freezes the hub. It may run again and writes the same. | NULL, no service, a `cfg` that already has one of the callbacks or `user`. A `cfg` of another major version, or too short for the fields, is `ABI_MISMATCH`. |
| `tpp_link_hub_poll(hub, now)` | Runs the poll of every service; non-zero when one consumed or retried something. | |

Routing. A message or a request goes to each service in turn, and the first answer other than `UNKNOWN_ID` wins; an id that none takes is `UNKNOWN_ID` on the wire, so a removed id
is refused as such. An item goes to the service that holds the call on that side, so the same call id can be open as caller in one service and as callee in another. A call event goes to the
service that owns the call, a session event to every service in the order of attach. The hub, the services and the table must outlive the link, and the node must be the first member of the
service object: the hub hands the address of the node to the functions of the service.

Size. The hub is a library of its own, so a program with one service does not link it. On Cortex-M4 (GCC, `-Os`) its code is 572 bytes (464 with `--//link:streaming=false`, where the item paths are
out), with no data and no bss; 716 bytes on rv32imc. The `tpp_link_hub` is 40 bytes on a 64-bit machine (24 on a 32-bit one) and each service adds a node of two pointers.
Measure it with `TARGETS=//link/hub tools/size_report.sh link cortex_m4`; it is not in the 24,576-byte budget of the core.

### The starter device (C)

[`link/examples/starter`](link/examples/starter) takes the starter service of the link repository from its proto to a running device in C: the generated service API with a hand-written codec, a portable
device (a ring of 60 readings, a topic, a call and a server stream) that calls no platform function, a program for a computer that talks UDP on 127.0.0.1 (`bazelisk run //link/examples/starter:starter_device`),
a test with a host in C (`bazelisk test //link/examples/starter:computer_test`), a test against the Kotlin host, and an ESP-IDF project for the ESP32-S3 over Bluetooth or UDP over Wi-Fi that
`link/platforms/boards/esp32s3/build.sh` builds. Its [README](link/examples/starter/README.md) says how to generate the files again and what to change for a service of your own.

### Your own transport

A transport is a class with three functions, and an optional fourth:

| Function | What it does |
| --- | --- |
| `facts()` | Says what the wire promises: its unit size, and whether units arrive whole, intact, in order and always. |
| `send(unit)` | Sends one unit, or returns `Status::WouldBlock`. |
| `receive(buffer)` | Returns the bytes that arrived, 0 for none. |
| `connected()` | Optional. `pump` then starts and ends the session for you. |

The session starts with the nonce of `Config::nonce`, used as it is. `pump` never makes one up: without a
source, or with one that gives 0 (a platform whose random source failed), it starts nothing, `nonce_status()` says
`InvalidArgument` or `Io` as the C connection layer does, and `pump` asks again after 100 ms. The factories of the
drivers hand in the nonce source of their board.

Link adds only what the facts leave out. [`OpsTransport`](link/drivers/conn/conn.hpp) is a
complete one, and the [guide](link/README.md#your-own-transport) shows another from a test.

### Streaming calls

A streaming call is a call in which items also travel: the caller sends a request stream (items, then an end), the callee sends a reply stream, or both. Credit keeps a fast
sender from outrunning a slow receiver: each side has a window of items it accepts beyond those the application has taken, 4 unless you say otherwise
(`Limits::stream_window`, 0 to 15). The three shapes are three descriptors beside `Method`:

```cpp
constexpr RequestStreamMethod<Chunk, Done> kUpload{.id = 40, .channel = 3};      // many requests, one reply
constexpr ReplyStreamMethod<Query, Row> kSelect{.id = 41, .channel = 3};         // one request, many replies
constexpr BothStreamsMethod<Chunk, Row> kPipe{.id = 42, .channel = 3};           // many each way
```

A send answers `WouldBlock` when there is no credit, and the `CanSend` event says when to try again for all senders of the link; each sender that was refused is also told for itself (next paragraph). A handler that returns Ok for an item has taken it, and the layer
gives the credit back; `in.keep()` holds it back until the application consumes. Streaming needs a window at both ends: with none, `serve` and `call` answer `Unsupported` and
nothing is sent.

**A sender that was refused is told when it can send again.** The handler of a served reply stream (a reply stream, or both streams) is run with `Step::Ready` at the next `Ev::CanSend` after a send of its
`StreamReply` answered `WouldBlock`: once for all the refusals before it, never when no send was refused, never after `Step::Ended` or after its own `finish()` or `fail()` was accepted or kept. A `finish()` or `fail()` that answers `WouldBlock` (the core refused it and no entry of `Limits::parked` was free to keep it) is a refused send too: the handler is run with `Step::Ready` at the next `Ev::CanSend`, after the kept replies were offered, and ends the call there ([`stream_finish_ready_test.cc`](link/tests/cpp/stream_finish_ready_test.cc)). Without that, a handler that ends its call from `Start` and `Ready` waited for the deadline of the call. A caller of a request stream or both
streams asks its handle: `RequestStreamCall::ready()` is true once after a `send` or `end` answered `WouldBlock` and the link can take more (reading it clears it; false for a call that is over). Both are a signal to try again and not a promise: a
send can answer `WouldBlock` again, and the next `Ev::CanSend` tells again. They need no heap and no stored callable (two flag bits of an entry that is there anyway), and the loop that polled for a send now waits for them ([`count.cc`](link/examples/streams/count.cc) sends from `Start` and `Ready`,
[`sum.cc`](link/examples/streams/sum.cc) sends again when `ready()` says so). Tests: [`stream_ready_test.cc`](link/tests/cpp/stream_ready_test.cc) and [`stream_ready_caller_test.cc`](link/tests/cpp/stream_ready_caller_test.cc).

**A served call that ends without you.** The handler of a served stream (all three shapes) is also run with `Step::Ended` when the call ends and it did not end it: the caller cancelled
(`in.status` is `Rpc::Cancelled`), the deadline passed (`Rpc::DeadlineExceeded`), or the session was lost or closed (`Rpc::Unavailable`). It is run once, it is the last step of the call,
and it is never run after an accepted `finish()`, `fail()` or reply. Free what you kept for the call there (the `StreamReply`, an "active" flag, an item you hold with `keep()`):
afterwards `send`, `finish` and `fail` of the `StreamReply` answer `NotFound`, and a `NotFound` from any of them also means the call is over. The caller needs nothing new: its done handler
is always run once with the status that ended the call. Destroying the `Link` runs no handler.

**An item you keep is owed only while its call is open.** `consume` answers `NotFound` for a call that was cancelled, expired, lost or answered (`Step::Ended`, or your own accepted
reply): spec section 7.7, rule 2. So drop what you kept for a call at `Step::Ended` and when you answer it, and count only the items of calls that are still open. A count that
goes on holding one item of a cancelled call makes every `consume` of the next call `InvalidArgument` (it counts one more than that call delivered), no grant goes out, and the sender
stops at its window for ever: `send` is `WouldBlock` and no event comes. It looks like a link that does not recover from a cancel, but it is the count (the C core and the C++ and
Kotlin layers all agree: tests/calls and tests/cpp `stream_cancel_resume_test`).

**The loop around a `WouldBlock`.** `WouldBlock` from `send`, `end`, `call` or `publish` is cleared by what the peer answers: its ACK of the item in flight, its grant, and after a cancel
its ACK of the CANCEL (the channel's position is held until then, spec section 7.4, and a call, a publish or an item on that channel is `WouldBlock` for those few turns). So between a
`WouldBlock` and the next try the loop must step the link (`pump`, with the real clock or one that moves) and the peer must be stepped too: two links in one process pump both, and a loop that
pumps only its own end waits for ever, with or without a cancel. A clock that stands still is no hindrance when both ends are pumped; it matters only when a packet is lost (the resend timer).

One short program for each shape, over a wire in memory, with a test that runs it: [`link/examples/streams`](link/examples/streams) (`bazelisk run //link/examples:streams_sum`).
The API is in [api.md of the link repository](https://github.com/the-protobuf-project/link/blob/main/docs/api.md) (section 5.1).

**Turning it off.** `Limits{.stream_window = 0}` turns it off for one link: no slot, and the peer is told it has no window. `--//link:streaming=false` in Bazel, or `-DTPP_LINK_STREAMING=OFF`
in CMake, leaves it out of the build: the link has no slot table, HELLO says 0, and the four functions of the C core answer `UNSUPPORTED`. That is also the build that is
smaller (below). A link that streams says W = 4 in byte 15 of its HELLO where an older C++ link said 0.

### Generated services (C++)

With `api=service` the generator writes one header for each proto service, and the runtime gives it the classes it needs: `Binding` (what `Use` checks on your link) and the ports of
`tpp/link/cpp/ports.hpp`. You write the handlers and the calls; the ids, channels, deadlines and codecs are in the header. No heap, no exceptions, no RTTI. The design is section 12 of
[generator.md](https://github.com/the-protobuf-project/link/blob/main/docs/generator.md). The headers that the generator writes for the starter and for Device, and the two programs of 12.11 over a wire in memory, are in
[`link/tests/service`](link/tests/service): the three headers there are copies, byte for byte, of golden files of the case `cpp_acme` of the plugin (a test of the plugin compares them), and are never edited by hand; only the payload headers and the codec beside them are written by hand.

```cpp
Connection conn = memory::Connect(storage, wire.a(), config).value();   // config carries the names and the schema digest of acme.table.hpp
auto thermometer = acme::thermo::v1::link::Thermometer::Use(conn, {});                    // the first service of the link
auto device = acme::device::v1::link::Device::Use(conn, {});                              // another one, same link
if (!thermometer.status().ok() || !device.status().ok()) return;                          // a link of another table, a full handler table, a second Use

thermometer.ConfigureReporting().Serve([](const ConfigureReportingRequest& q, Reply<ConfigureReportingResponse> reply) -> Status {
  return reply.ok({.interval = q.interval}) ? Status::Ok : Status::Busy;                  // on the device; the host has Call(request, done, now)
});
thermometer.PublishReading().Send(PublishReadingRequest{...}, now);                       // a topic: Send on one side, Subscribe on the other
```

**Ports.** Each member of a service is a small value (a `Binding`, the descriptor and the default deadline; copy it, keep it, it owns nothing): `TopicPort<T>`, `UnaryPort<Req, Rep>` and
`ClientStreamPort`, `ServerStreamPort`, `BidiStreamPort`. Each is a publisher and a subscriber, or a caller and a callee; the generated class returns the whole port. For a role that uses one side only the generator can return the half class
(`TopicPublisher`, `TopicSubscriber`, `UnaryCaller`, `UnaryCallee`, and the same pairs for the three stream shapes), so the wrong side is a compile error. The payload codec is not a parameter:
it is `CodecFor<T>`, chosen at compile time.

**What `status()` says.** `Use` reserves the handler entries of the service in the table of the link, so two services together that need more than `Limits::handlers` fail at `Use` (`BufferTooSmall`),
and so does a second `Use` of the same service (`InvalidArgument`), even for a service that only subscribes. A link made with another table (the count, the digest of the names, or the schema digest differ from the
header's) is `InvalidArgument`; a closed `Connection` is `BadState`. Every member of a service that failed answers that status and does nothing. A reserved id answers `Unimplemented` to the peer until `Serve` or `Subscribe` takes it.
`LinkBase::names_count()`, `names_digest()` and `schema_digest()` tell the numbers the link was made with.

**Failing with Ok.** `Reply::fail` and `StreamReply::fail` take a status other than `Rpc::Ok`: `fail(Rpc::Ok)` sends nothing and answers `Status::InvalidArgument`, and the call stays open (a success is `reply.ok(rep)` or `finish()`; the generated C service function is refused the same way).
The handler of a stream served through a port (`ServerStreamCallee::Serve`, `BidiStreamCallee::Serve`) also gets `Step::Ready`, and the `RequestStreamCall` that a caller port returns has `ready()`.

**A second serve.** `serve` of an id that is served already answers `InvalidArgument` and keeps the first handler; so does `on` over a method, or `serve` over a topic. Only a topic subscriber is replaced by another (12.12.29).

**Limits.** `Service::Fits(limits)` is a `constexpr` check of the channels, the message size and the stream window of one service; `acme_table::Fits(limits)` is the same for the whole link, and `kHandlersNeeded` is
what `Limits::handlers` needs. One acknowledged message at a time on a channel in each direction (spec.md 6.1): a REQUEST holds its channel until its final ACK, one round trip, not until its reply, so a call
and a call in the other direction on one channel do not wait for each other's reply. `WouldBlock` from `Call` is normal: ask again later. Without a window (`streaming=false`, or `stream_window = 0`) the stream ports answer `Unsupported`.

**Calls in both directions on one channel.** A `reply()` is an acknowledged message of the channel, and the channel's position (spec.md 6.7) is taken by this side's own REQUEST from the moment
it is queued until its final ACK. So when both sides call at the same turn, the core refuses the reply of each handler with `WouldBlock`. The layer keeps it for you: `reply.ok(...)` and `reply.fail(...)`
(and `finish()` and `fail()` of a `StreamReply`) store the encoded reply in an entry of the link and answer `Ok`, which means "taken; it is sent unless the call ends first". At the next `Ev::CanSend`
it is offered to the core again, oldest first; a reply given later on a channel that has one kept goes behind it, never ahead. The handler returns `Ok` and keeps nothing: both calls end `Ok` in the same turn,
with no `Busy` on the wire ([`link/tests/cpp/park_test.cc`](link/tests/cpp/park_test.cc)).

What it costs, and where it stops:

- **Room.** `Limits::parked` entries (1 by default, cut to `max_calls`, 0 turns it off) inside `Link<Limits>`, no heap. Each is 12 bytes and the largest reply that can be refused, `min(scratch, max_message)` rounded up
  to 4 (the core checks the size before it says `WouldBlock`, and the reply was encoded into the scratch buffer first): 268 bytes for a link of 256-byte messages. `parked_replies()` says how many are in use.
  With no entry free `reply.ok` is `WouldBlock` as before and nothing was queued; the handler may answer `Busy` (the caller sends again after 100 ms, spec.md 6.6) or keep the `Reply` and ask again later. The `finish()` and `fail()` of a `StreamReply` are asked again at `Step::Ready`, which the link runs for them (see above); size `Limits::parked` for the unary reply and the end of a stream that can be refused together (the starter asks for 2).
- **When the call ends first.** A cancel, a passed deadline, a lost, closed or downed session drops the kept reply: it is never sent, its entry is free at once, and a streaming handler that had answered is not told
  `Step::Ended` ([`park_end_test.cc`](link/tests/cpp/park_end_test.cc)). So does a handler that returns `Busy` or another error after its reply was kept: it refused the request, so the reply is not sent. A second reply to a call whose reply is kept is `NotFound`, as for a call answered already.
- **When the position never frees.** The kept reply waits until the call's deadline, and nothing spins: the core is asked again only after an `Ev::CanSend`, never for a reply that is still blocked.
- **With `Limits{.parked = 0}`** every `WouldBlock` reaches the handler, as it did before. A handler that then returns `Busy` on both sides makes the callers send again after 100 ms, and with both sides on the same
  schedule every resend meets the other side's resend in its slot: both calls end with `DeadlineExceeded` ([`link/tests/cpp/twoway_test.cc`](link/tests/cpp/twoway_test.cc), the same with the C core alone in
  [`link/tests/calls/twoway_test.cc`](link/tests/calls/twoway_test.cc)). Then keep the `Reply` and answer at the next turn, put the two directions of a method on two channels, or accept one resend more.

Two calls one turn apart never collide.

## One source, a computer and three boards

The application of the thermometer, [`link/examples/thermometer/device.hpp`](link/examples/thermometer/device.hpp), knows no transport, no operating system and no board. The same
source runs in the host program on a computer and on an ESP32-S3. Its loop pumps the link and waits until the time that `pump` gave back:

```cpp
  void Run(std::uint32_t readings = 0) {
    while (c_.open() && (readings == 0 || acknowledged_ < readings)) c_.wait(Step(tpp_os_now_ms()));
  }
```

From `link/examples/thermometer/device.hpp`. What differs is one line, the factory that names the transport. In the host program, [`link/examples/thermometer.cc`](link/examples/thermometer.cc):

```cpp
  Result<Connection> Device() { return udp::Connect(g_device, to_app, kConfig, udp::Options{.bind_port = device_port}); }
```

On the ESP32-S3, over Bluetooth, which is the default of [`link/examples/esp32s3/main/main.cpp`](link/examples/esp32s3/main/main.cpp):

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
What their licence files say is in [Licences](link/platforms/README.md#licences), with the file names, as read in Pico SDK 2.3.1: BTstack's own `LICENSE` leaves out commercial purposes, a second file
`pico_btstack/LICENSE.RP` grants BTstack to purchasers of the Pico W family boards and the RM2 module for use in their products, and the radio driver's `LICENSE.RP` ties it to Raspberry Pi chips.
Whoever ships a product reads those licences; this is not legal advice.

To port to a fourth board, see [How to add a board](link/platforms/README.md).


### A wake from outside

A device that sleeps sleeps in `Connection::wait`. A sensor interrupt, a button or an alarm ends that sleep with `Connection::wake()` (C: `tpp_link_conn_wake`), from a task or from an
interrupt handler, over every transport. The wait then returns `Ok`, as when it returns early, and the loop reads its own flags; a wake that finds nobody waiting is kept, and one
wake ends one wait. UDP, serial and memory take the application's signal in their options (`wake_signal`, initialised in the task that runs the loop); Bluetooth has its own. Built and
tested on the host (`bazelisk test //link/drivers/...`): UDP, serial over a pty, memory and Bluetooth with the fake stack, with a test of the race between "I looked" and "I wait" over
100,000 rounds. Written and not run: the interrupt tests on QEMU for FreeRTOS and Zephyr, and the UART ports of the three boards. On lwIP (the Pico and ESP-IDF UDP) a wake during a wait
may end it up to 10 ms late (`TPP_LWIP_WAKE_SLICE_MS`). The design and the table per transport and per OS port are in api.md section 7.2 of the link repository.

## Memory and size

The core allocates nothing, starts no thread and reads no clock. A `Link<Limits>` holds
all of its memory, and its size is known at compile time.

The size of the C core is guarded: the budgets are in section 13 of the [Link specification](https://github.com/the-protobuf-project/link/blob/main/docs/spec.md) and in
[`link/checks.conf`](link/checks.conf), and CI fails when the code is over them. Code means text (code and read-only data) from `size -B` of the libraries of the core, built by
Bazel with GCC at `-Os -ffunction-sections` (arm-none-eabi-gcc 13.2.1 and riscv-none-elf-gcc 13.2.0), streaming and counters on, no data and no bss. Measured on 2026-12-27 at
commit `ae96e81` of this repository:

| Build of the core | Code, streaming | Code, `--//link:streaming=false` | Budget | Headroom |
| --- | --- | --- | --- | --- |
| Cortex-M4 | 21,495 bytes | 18,555 bytes | 24,576 bytes | 3,081 bytes |
| Cortex-M4 with FPU | 21,487 bytes | 18,545 bytes | 24,576 bytes | 3,089 bytes |
| Cortex-M33 | 21,489 bytes | 18,555 bytes | 24,576 bytes | 3,087 bytes |
| Cortex-M0+ | 21,893 bytes | 18,931 bytes | 24,576 bytes | 2,683 bytes |
| RISC-V rv32imc | 28,545 bytes | 24,207 bytes | 32,768 bytes (a proposal) | 4,223 bytes |
| RISC-V rv32imac | 28,545 bytes | 24,207 bytes | 32,768 bytes (a proposal) | 4,223 bytes |

The 24 KB budget is the decision for Cortex-M4 and is used for every Arm config. RISC-V is larger (33% more code than Cortex-M4, for the density of its instructions), so it has
its own budget, which is a proposal of the specification. Security has no budget yet: it is not in any runtime. The stack of the deepest entry point (`tpp_link_receive`), summed
along the call graph from `-fstack-usage` (the library's own frames; callbacks, interrupts and libc are not in it), against its budget:

| Build of the core | Stack | Budget |
| --- | --- | --- |
| Cortex-M4, M4F, M33 | 532 bytes | 576 bytes |
| Cortex-M0+ | 596 bytes | 640 bytes |
| RISC-V rv32imc, rv32imac | 608 bytes | 640 bytes |

Run the guard on your machine (the first run on a machine fetches the GNU toolchain of the config into the Bazel cache; a machine that has it fetches nothing):

```sh
tools/size_report.sh link cortex_m4        # text of the core against its budget; exit 1 when over
tools/stack_report.sh --cross cortex_m4 link   # deepest stack against its budget; exit 1 when over
BUDGET_PERCENT=85 tools/size_report.sh link cortex_m4   # the negative control: budgets at 85%, the run must fail
```

Streaming calls cost 2,940 bytes of code on Cortex-M4 (4,338 on rv32imc) and no data or bss: the core has no static memory, and the counters of a stream live in the
call entries, 8 bytes more in each. The C++ layer is header-only and adds what you instantiate: 2 slots of 48 bytes (on a 64-bit machine) for each entry of `max_calls`, none without a window, and one entry of 12 bytes and `min(scratch, max_message)` rounded up to 4 for each of `Limits::parked` (1 by default, at most `max_calls`; 0 for none), the replies that the core refused and the layer keeps (above). A build without streaming (the 18,555 bytes of Cortex-M4 above, measured) still holds the four public streaming functions that `functions.h` promises in every build (they answer `UNSUPPORTED`, and the linker drops each one that nothing calls) and the configuration check that rejects a non-zero `stream_window`; what they cost against a core with no streaming code at all was not measured (an earlier figure of about 72 bytes was not repeated and is withdrawn), and the size of a build without streaming has no budget or guard.

Leave out what you don't use to make it smaller:
`--//link:calls=false`, `--//link:stream=false`, `--//link:streaming=false` (streaming calls: ITEM, END, RITEM,
GRANT and RGRANT; it needs calls) and `--//link:counters=false` in Bazel, or
`-DTPP_LINK_CALLS=OFF` and so on in CMake.

**Link's own protection (off by default).** `--//link:security=true` in Bazel (`-DTPP_LINK_SECURITY=ON` in CMake) adds the Noise handshake and the SEALED packet of spec.md sections 3.7 and 10 to the C core; `tpp_link_security_enable` (`tpp/link/security.h`) makes a link a required side. Every primitive (X25519, ChaCha20-Poly1305, SHA-256, HMAC, random bytes, the constant-time compare, wiping) comes from the application through the `tpp_link_crypto` table; the core has none of its own and never falls back to a plain session. The core without the option is what it was (21,495 bytes on Cortex-M4); with it, 25,705 bytes, 224 more bytes of state per link and a receive path of 576 bytes of stack (532 without), the same pair on rv32imac 33,829 against 28,549 bytes and 624 against 608 bytes of stack, all measured again on 2026-12-28 and set out in [docs/security.md](docs/security.md) section 7. **WARNING: this design has not had an independent review (spec.md section 10) and nothing here says it is secure; it needs one before a product relies on it.** The tests that use a library need an Mbed TLS 3.6 folder in `TPP_MBEDTLS_DIR` (not vendored; without it they are skipped with a message).

The hand-over queue that a Bluetooth stack's callbacks put into (`link/drivers/shared/handover.h`) has two implementations behind one interface. A CPU with lock-free 32-bit
atomics gets the lock-free one; a CPU without them (Cortex-M0 and M0+, RISC-V without the A extension) gets the same queue with its shared words guarded by a critical section that
the platform supplies in two functions (`tpp_link_critical_enter` and `_leave`; [who supplies them on each platform](link/platforms/README.md)). Text bytes of the queue, GCC `-Os`, no data or bss:

| Queue | Cortex-M4 | Cortex-M33 | Cortex-M0+ | rv32imac | rv32imc |
| --- | --- | --- | --- | --- | --- |
| Lock-free | 472 | 464 | not possible | 552 | not possible |
| Lock variant | 532 | 532 | 514 | 664 | 664 |
| Hook (`//link/platforms:critical`, interrupt mask) | 14 | 14 | 14 | 18 | 18 |

`bazelisk test //...` runs the queue tests and the Bluetooth tests on both variants on a computer, and `--//link/drivers/shared:lock=true` forces the lock variant for every target.

On a board, Link with its drivers, ports and board is part of an image that also holds ESP-IDF, FreeRTOS and the Bluetooth or Wi-Fi stack. The six images of the thermometer for the ESP32-S3 (measured on 2026-12-28 with the code of that day, after the merge of the board's own Wi-Fi network and the MQTT variant; the rows of the earlier measurement were smaller):

| Image of the thermometer, ESP-IDF 6.1.0 | Code and constants | Initialised data | Static RAM | Of which Link |
| --- | --- | --- | --- | --- |
| Bluetooth (NimBLE), C++ | 371,803 bytes | 91,312 bytes | 27,324 bytes | 26,610 bytes |
| Bluetooth (NimBLE), C | 368,483 bytes | 91,196 bytes | 26,252 bytes | 28,071 bytes |
| UDP over Wi-Fi, C++ | 640,052 bytes | 124,936 bytes | 41,040 bytes | 22,546 bytes |
| UDP over Wi-Fi, C | 636,464 bytes | 124,836 bytes | 42,736 bytes | 23,860 bytes |
| MQTT over Wi-Fi (Link's own client), C++ | 647,820 bytes | 125,160 bytes | 44,032 bytes | 29,632 bytes |
| Serial over the USB socket, C++ | 160,783 bytes | 54,520 bytes | 19,152 bytes | 23,363 bytes |

They are the projects of [`link/examples/esp32s3`](link/examples/esp32s3), built by [`build.sh`](link/platforms/boards/esp32s3/build.sh) of the ESP32-S3 board with ESP-IDF 6.1.0 and
`xtensa-esp32s3-elf-gcc` 15.2.0, on macOS. `build.sh` makes the ELF files and flashes and runs nothing; what has run on a board is in [its README](link/examples/esp32s3/README.md). "Static RAM" is data, bss and the reserved stacks and heap; "Of which Link" is the input
sections of `libtpp_link*.a` in the map.

## Security

Link has no authentication or encryption. Its checksum finds accidental damage and does
not stop an attacker. Use a transport that has both when you need them.

## Work on it

```sh
bazelisk test //...                                 # everything, with the shared test vectors
bazelisk test //... --//link:streaming=false         # without streaming calls
bazelisk test --config=asan //...                   # with AddressSanitizer
tools/check_both.sh                                  # the plain and the encrypted (--//link:security=true) suite, one PASS or FAIL line each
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

### nanopb in CI

The nanopb adapter and the starter devices need nanopb (zlib licence), which this repository does **not** vendor. CI checks out `nanopb/nanopb` at commit
`93550bb52a6216a7396d0a168a42b3a88223d811` (0.4.9.3) beside the repository in the jobs that run the Bazel tests (`host-tests`, `sanitizers`) and in the cross build, writes
`common --repo_env=TPP_NANOPB_DIR=$GITHUB_WORKSPACE/nanopb` into `user.bazelrc`, and runs [`tools/check_nanopb.sh`](tools/check_nanopb.sh). Without the variable those tests are
skipped and pass; the script fails then: it queries `//link/adapters/nanopb:all` with the flags of the build (no compile) and requires `c_test` and no `skipped_test`. On your machine
the same line in `user.bazelrc` points at your own checkout ([adapter README](link/adapters/nanopb/README.md)); `tools/check_nanopb.sh --repo_env=TPP_NANOPB_DIR=` must fail.

### The encrypted configuration in CI

[`.github/workflows/security.yml`](.github/workflows/security.yml) builds and tests `--//link:security=true` on every change: the whole test tree on Linux and macOS with the Mbed TLS
provider; the same tree's security package without it, which must say SKIPPED and pass (`tools/check_mbedtls.sh --expect-skipped`); ASan and UBSan over the packet, fuzz, security and
vector trees; and the size and stack budgets of the core with the option off (21,495 bytes of text and 532 of stack on Cortex-M4 must not move). The provider is Mbed TLS 3.6.5
(tag `mbedtls-3.6.5`, Apache-2.0 or GPL-2.0-or-later, used under Apache-2.0), checked out beside the repository at CI time and never vendored; `user.bazelrc` gets
`common --repo_env=TPP_MBEDTLS_DIR=$GITHUB_WORKSPACE/mbedtls`, and [`tools/check_mbedtls.sh`](tools/check_mbedtls.sh) fails when the security tests would be skipped
(`tools/check_mbedtls.sh --repo_env=TPP_MBEDTLS_DIR=` must fail). Locally, [`tools/check_both.sh`](tools/check_both.sh) runs `bazelisk test //...` and the same with the option on,
one after the other, and prints one `PASS` or `FAIL` line for each. The tag has not been fetched from a machine that could run these jobs; actionlint passes, the jobs themselves have not run.

### Clean clone

To test against a checkout of `link` beside this one, and to check what a new user does first, there is
[`tools/check_clean_clone.sh`](tools/check_clean_clone.sh): `tools/check_clean_clone.sh ../link [REV]` clones this
repository and `link` into a temporary folder, runs the set-up lines and the quick check below (it reads them from this
file, so they are the tested lines), and removes everything, the Bazel output base included. CI runs it with Bazel 8.9.0 and 9.4.0.
The folder `link` must be beside the repository: Bazel resolves `../link` from the repository, not from the folder you stand in.

<!-- clean-clone:setup -->
```sh
echo 'common --override_module=tpp_link=../link' > user.bazelrc
```
<!-- /clean-clone:setup -->

<!-- clean-clone:check -->
```sh
bazelisk test //link/tests/vectors:vec_frame
```
<!-- /clean-clone:check -->

## License

[Apache 2.0](LICENSE)
