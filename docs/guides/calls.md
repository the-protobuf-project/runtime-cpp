<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Calls and streams in C++

The shapes of a message, a call and a stream, with the C++ calls that make them. The snippets are from the programs of [Both sides in C++](both-sides.md) unless they say otherwise.

## Publish

A topic goes from one side to the other and has no reply. An acknowledged topic tells you when the peer took it, and allows one in flight on its channel: a second `publish` answers `WouldBlock` until then. From the device and the app of [Both sides in C++](both-sides.md):

```cpp
in_flight = static_cast<bool>(link->publish(kReading, r, now, [&](Rpc rpc) {  // the callback runs when the peer acknowledged
  in_flight = false;
}));
// the other side
link->on(kReading, [&](const Reading& r) { std::printf("app: %.2f C\n", r.centi_c / 100.0); });
```

## Call

A call has a deadline, in milliseconds, and ends exactly once with an `Rpc` status. The callee serves it and answers with `reply.ok(value)` or `reply.fail(status)`, or returns `Status::Busy` when it cannot answer now: nothing is done, and the caller sends the request again after 100 ms. From the same two programs:

```cpp
// the caller: keep the Call, destroying it cancels the call
auto started = link->call(kSetInterval, Interval{500}, /*deadline_ms=*/1000, [&](const Outcome<Interval>& o) { answered = o.ok(); }, now);
if (started) call = std::move(started.value());

// the callee
link->serve(kSetInterval, [&](const Interval& want, Reply<Interval> reply) -> Status {
  if (want.ms == 0) return reply.fail(Rpc::InvalidArgument);
  return reply.ok(want) ? Status::Ok : Status::Busy;
});
```

A failure can say why in a few words: `reply.fail(Rpc::PermissionDenied, "no grant for fade")` sends at most `kMaxReason` (64) bytes of UTF-8 text, and the
caller reads it as `o.reason()`. Besides the statuses that Link itself produces, a callee may answer `NotFound`, `PermissionDenied`, `OutOfRange` and
`Unauthenticated` (the google.rpc.Code numbers 5, 7, 11 and 16; `TPP_LINK_STATUS_*` in C, where the reason is the payload of `tpp_link_reply`).

## Stream

A streaming call carries items as well. A caller sends a request stream (items, then an end), the callee sends a reply stream, or both. Credit keeps a fast sender from outrunning a slow receiver: each side has a window of items it accepts beyond those the application has taken, 4 unless you say otherwise (`Limits::stream_window`, 0 to 15). The three shapes are three descriptors beside `Method`: `RequestStreamMethod<Req, Rep>`, `ReplyStreamMethod<Req, Item>` and `BothStreamsMethod<ReqItem, RepItem>`. This is the request stream of [`sum.cc`](../../link/examples/streams/sum.cc), over a wire in memory. It prints `sum of 1..100: 5050`. `streams_count` and `streams_double` are the other two shapes.

```cpp
constexpr RequestStreamMethod<Number, Number> kSum{.id = 32, .channel = 1};

// the callee adds every item and replies when the caller closes the stream; the layer consumes each item that the handler returned Ok for
device->serve(kSum, [&total](Incoming<Number>& in, Reply<Number> reply) -> Status {
  if (in.step == Step::Start || in.step == Step::Ended) total = 0;
  if (in.step == Step::Item) total += in.value->value;
  return in.step == Step::End ? reply.ok(Number{total}) : Status(Status::Ok);
});

// the caller sends until a send is refused, then waits for ready() to say that it can try again
Result<RequestStreamCall<Number>> call = app->call(kSum, 5000, [&answer, &done](const Outcome<Number>& o) { answer = o.ok() ? o.value.value : 0, done = true; }, now);
const Status sent = call.value().send(Number{next}, now);   // WouldBlock: no credit, or the channel is busy
const Status closed = call.value().end(now);
```

The rules, which the tests of [`tests/calls`](../../link/tests/calls) and [`tests/cpp`](../../link/tests/cpp) check:

- A send answers `WouldBlock` when there is no credit, and the `CanSend` event says when to try again for all senders of the link. A handler that returns `Ok` for an item has taken it, and the layer gives the credit back; `in.keep()` holds it back until the application consumes it.
- The handler of a served reply stream runs with `Step::Ready` at the next `Ev::CanSend` after a send of its `StreamReply` answered `WouldBlock`, once for all the refusals before it. A `finish()` or `fail()` that answers `WouldBlock` is a refused send too. A caller of a request stream asks `RequestStreamCall::ready()`, which is true once after a refused `send` or `end` (reading it clears it). Both are a signal to try again and not a promise.
- The handler of a served stream also runs with `Step::Ended` when the call ends and it did not end it: the caller cancelled (`in.status` is `Rpc::Cancelled`), the deadline passed (`DeadlineExceeded`) or the session was lost (`Unavailable`). Free what you kept for the call there; afterwards `send`, `finish` and `fail` answer `NotFound`.
- An item you keep is owed only while its call is open: `consume` answers `NotFound` for a call that was cancelled, expired, lost or answered. Drop what you kept at `Step::Ended`, or the count of the next call is wrong, no grant goes out and the sender stops at its window for ever.
- Between a `WouldBlock` and the next try, step both links (`pump` with a clock that moves): a loop that pumps only its own end waits for ever.
- Streaming needs a window at both ends: without one `serve` and `call` answer `Unsupported`. `Limits{.stream_window = 0}` turns it off for one link; `-DTPP_LINK_STREAMING=OFF` (Bazel: `--@tpp_runtime_cc.link//:streaming=false`) leaves it out of the build, and the four functions of the core answer `UNSUPPORTED`.

## Handle errors and reconnects

A refusal that happens at once comes back as a `Status` (`Result<T>` holds one), and nothing is sent. A call or an acknowledged publish that was sent ends with an `Rpc` in its `Outcome` or callback.

| `Status` | C code | When |
| --- | --- | --- |
| `InvalidArgument` | `TPP_LINK_E_INVALID_ARGUMENT` | A null or malformed address, a bad configuration, memory that is not aligned, a descriptor of the wrong kind, a second `serve` of an id. |
| | `TPP_LINK_E_ABI_MISMATCH`, `TPP_LINK_E_BUFFER_TOO_SMALL` | An options or config structure with a wrong `struct_size` or `abi_version`; memory smaller than `tpp_link_conn_memory_size`. C only. |
| `Unsupported` | `TPP_LINK_E_UNSUPPORTED` | A required bit the transport lacks, a unit size out of range, a byte stream without `Limits::stream`. |
| `Io` | `TPP_LINK_E_IO` | The operating system (or, for Bluetooth, the stack) refused to open the transport; `os_error` has the code. |
| `BadState` | `TPP_LINK_E_BAD_STATE` | The storage is in use, the end in memory is closed, or the link is closed. |
| `NotOpen`, `WouldBlock`, `TooLarge`, `UnknownId` | `TPP_LINK_E_NOT_OPEN`, ... | The session is not open yet; no slot or an acknowledged message in flight (retry after `Ev::CanSend`); the payload is above `max_message` or the peer's limit; the id is reserved, retired or above the agreed count. |

Four calls, four ends. This ran over a wire in memory, on a clock that the program moves. The status is `o.status` of the `Outcome`. The fourth call is left waiting and the callee's end is closed.

```cpp
auto started = a->call(kSetInterval, Interval{ms}, deadline, [what](const Outcome<Interval>& o) { std::printf("%-28s %s\n", what, Name(o.status)); }, now);
b->serve(kSetInterval, [&](const Interval& want, Reply<Interval> reply) -> Status {
  if (want.ms == 0) return reply.fail(Rpc::InvalidArgument);
  if (want.ms == 2) return Status::Ok;     // taken and never answered: the deadline decides
  return reply.ok(want) ? Status::Ok : Status::Busy;
});
```

```text
no handler at the peer:      Unimplemented
the peer refuses (ms = 0):   InvalidArgument
the peer never answers:      DeadlineExceeded
the session ends meanwhile:  Unavailable
```

A lost session is not the end of the link. Calls in flight end `Unavailable`, and a new session opens when the peer is back. `Event` tells you; `on_event` is called from the loop, so it must not block or call the link:

```cpp
link->on_event([&](const Event& e) {
  if (e.code == Ev::Open) std::printf("open\n");
  if (e.code == Ev::Lost) std::printf("lost, cause %u\n", static_cast<unsigned>(e.lost()));
});
```

This is the app of [Both sides in C++](both-sides.md) with these lines. The device was stopped after 3 seconds and started again about 5 seconds later. UDP has no "down" signal, so the app learns of the restart from the new device's first packet.

```text
    0 ms: open
    0 ms: 21.50 C
 1001 ms: 21.51 C
 2002 ms: 21.52 C
 7858 ms: lost, cause 3
 7858 ms: open
 7858 ms: 21.50 C
 8859 ms: 21.51 C
```

The causes of `Ev::Lost` (`Lost`): 1 `Retries` (an acknowledged packet used up its retries), 2 `Close`, 3 `PeerRestart`, 4 `TransportDown`, 5 `SetupTimeout` (ESTABLISHED but never OPEN), 6 `Mtu`, 7 `Security`. The other events (`Ev`) are `Open`, `CanSend`, `NamesDiffer`, `SchemasDiffer`, `Incompatible`, `NoCodec`, `NotOpen`, `CallCancelled`, `CallExpired`, `RequestEnd`, `StreamFailed`, `SecurityRefused` and `SecurityDiffers`.

### Closing

 `Connection::close()`, `Storage::release()`, the end of the storage and `tpp_link_conn_close` do the same: the link is asked to close, the CLOSE it hands out is offered to the transport once, and the transport is closed if `Connect` opened it. Nothing waits. Closing twice is harmless, and every copy of a `Connection` is closed with it. The peer of a closing link sees the session end with `TPP_LINK_LOST_CLOSE` (tests: [`tests/factories`](../../link/tests/factories)).

## Tracing

In progress. Call tracing in the C core is written in the working tree and is not committed. The C++ layer has no hook yet, and no message carries trace data. [link's Tracing guide](https://github.com/the-protobuf-project/link/blob/main/docs/guides/tracing.md) says what the other runtimes have.

> [!NOTE]
> Not tried: streams over a wire other than memory.

## Next

[Generated services](services.md) wrap these calls in typed members.
