<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Generated services and C

`protoc-gen-link` turns a service into typed members, so your code does not write ids and channels. [Getting started](getting-started.md) shows one end to end. The rules of the generator are in [generator.md](https://github.com/the-protobuf-project/link/blob/main/docs/generator.md). How nanopb joins the two is in [nanopb.md](https://github.com/the-protobuf-project/link/blob/main/docs/nanopb.md).

## What to know about a generated service

- **Ports.** Each member of a service is a small value that owns nothing: `TopicPort<T>` (`Send` on the device, `Subscribe` on the host), `UnaryPort<Req, Rep>` (`Call`, `Serve`) and `ClientStreamPort`, `ServerStreamPort`, `BidiStreamPort`. For a role that uses one side the generator can return the half class (`TopicPublisher`, `UnaryCaller`, ...), so the wrong side is a compile error. The codec is `CodecFor<T>`, chosen at compile time. No heap, no exceptions, no RTTI.
- **`status()`.** `Use` reserves the handler entries of the service in the table of the link. It answers `BufferTooSmall` when two services together need more than `Limits::handlers`, `InvalidArgument` for a second `Use` of the same service or a link made with another table (the count, the names digest or the schema digest differ from the header's), and `BadState` for a closed `Connection`. A member of a service that failed answers that status and does nothing.
- **Limits.** `Service::Fits(limits)` checks the channels, the message size and the stream window of one service; `link_table::Fits(limits)` does it for the whole link; `kHandlersNeeded` is what `Limits::handlers` needs. A static assert on it is a compile error when your limits are too small (see [Troubleshooting](troubleshooting.md)).
- **A second serve.** `serve` of an id that is served already answers `InvalidArgument` and keeps the first handler; so does `on` over a method, or `serve` over a topic. Only a topic subscriber is replaced by another.
- **Failing with Ok.** `fail(Rpc::Ok)` sends nothing and answers `InvalidArgument`: a success is `reply.ok(rep)` or `finish()`.
- **One acknowledged message at a time on a channel in each direction** (spec.md 6.1). A REQUEST holds its channel until its final ACK, not until its reply. `WouldBlock` from `Call` is normal: ask again later.
- **Calls in both directions on one channel.** When both sides call in the same turn the core refuses the reply of each handler with `WouldBlock`, because the channel's position is held by this side's own REQUEST. The layer keeps the reply for you in one of the `Limits::parked` entries (1 by default, at most `max_calls`, 0 turns it off; each is 12 bytes and the largest refused reply, `min(scratch, max_message)` rounded up to 4) and sends it at the next `Ev::CanSend`. `reply.ok(...)` then answers `Ok`: "taken; it is sent unless the call ends first". A cancel, a passed deadline or a lost session drops it. With `parked = 0` every `WouldBlock` reaches the handler: answer `Busy` and the caller sends again after 100 ms, or keep the `Reply` and answer at the next turn, or put the two directions on two channels. The tests are [`park_test.cc`](../../link/tests/cpp/call/park_test.cc), [`park_end_test.cc`](../../link/tests/cpp/call/park_end_test.cc) and [`twoway_test.cc`](../../link/tests/cpp/call/twoway_test.cc).

## Several services on one link

A link has one set of callbacks, so two generated services cannot both own it. In C, the hub (`tpp/link_hub.h`, CMake `tpp::link_hub`) is their one owner: it keeps the services in a list, writes its own callbacks into the `tpp_link_config` and gives every message, call, item and event to the service that owns it. It is caller storage with no heap and no static data. In C++ a second `Use` on the same `Connection` is enough ([`tests/service`](../../link/tests/service)). The C way, in outline (the tests of [`tests/hub`](../../link/tests/hub) write the services by hand and run in ctest):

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

A message or a request goes to each service in turn, and the first answer other than `UNKNOWN_ID` wins. An item goes to the service that holds the call on that side. A call event goes to the service that owns the call, a session event to every service in the order of attach. The hub, the services and the table must outlive the link, and the node must be the first member of the service object. `tpp_link_hub_attach` refuses (`INVALID_ARGUMENT`, nothing changed) a service twice, a frozen hub, and a table with other `names_count`, `names_digest` or `schema_digest` than the first service's; `tpp_link_hub_fill` refuses a `cfg` that already has one of the callbacks (a `cfg` of another major version is `ABI_MISMATCH`). The design is section 12.13 of [generator.md](https://github.com/the-protobuf-project/link/blob/main/docs/generator.md).

## Use it from C

`tpp_link_conn_memory_size(config)` is the number of bytes of memory a factory needs for a configuration, for any driver; it is 0 for an invalid configuration. Align the memory to `TPP_LINK_ALIGN` (8). A `tpp_link_conn` is 320 bytes on a 64-bit machine and 264 on a 32-bit one. The C factories are `tpp_link_{udp,serial,memory}_{connect,use}` in the `connect.h` of each driver; the test of the memory driver, [`connect_test.cc`](../../link/drivers/memory/connect_test.cc), is the short C program (it is C++ for the test framework):

```cpp
ASSERT_EQ(tpp_link_memory_connect(&a, &w.pair, 0, nullptr, &c, ma.data(), ma.size()), TPP_LINK_OK);
ASSERT_EQ(tpp_link_memory_use(&b, &w.pair, 1, nullptr, &c, mb.data(), mb.size()), TPP_LINK_OK);
for (const std::uint64_t end = now + 200; now < end; now++) {   // both ends step until the handshake is over
  tpp_link_conn_step(&a, now, nullptr);
  tpp_link_conn_step(&b, now, nullptr);
}
tpp_link_conn_close(&a);
tpp_link_conn_close(&b);
```

| Function | What it does |
| --- | --- |
| `tpp_link_conn_link(conn)` | The `tpp_link` of the connection, for every other `tpp_link_*` call. Null for an empty one. |
| `tpp_link_conn_step(conn, now_ms, &next_ms)` | One step of the loop: the first step starts the handshake, then receive, tick and send. `next_ms` may be null. |
| `tpp_link_conn_close(conn)` | Closes the link, then what `connect` opened, and zeroes the conn. Harmless on an empty conn and harmless twice. |

A device that starts from its proto in C, with a hand-written codec or nanopb, a ring of 60 readings, a topic, a call and a server stream, is the [starter device](../../link/examples/starter/README.md).
