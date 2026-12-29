<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# tpp-link-host

One device on a serial line, for a Rust program on a computer. It opens the port, keeps the link alive, and makes calls that carry **bytes**: the encoded request goes in,
the encoded answer comes out. It knows no message of any proto. The gateway that `fw build --gateway` makes is built on it.

```rust
static TABLE: Table = Table { digests: &[/* from the contract */], schema: 0x76d99a8e, channels: 3, max_message: 240 };
static GET: Method = Method { name: "led.v1.LedService.GetLed", kind: Kind::Unary, id: 34, channel: 2, deadline_ms: 5000, max_request: 10 };

let device = Device::open("/dev/NAME", &TABLE, |sentence| eprintln!("{sentence}"))?;
let answer: Vec<u8> = device.call(&GET, request, None).await?;
device.close();
```

The table and the methods are generated; nobody writes them by hand.

## What it does

- The port may come and go. Twice a second it looks whether the path still names the same device, and opens it again when not. Every two seconds it asks the device whether it
  is there. A port with no session for 15 seconds is closed and opened again.
- A call waits up to 3 seconds for a session and then fails with `UNAVAILABLE`. Calls go out one after the other; at most 64 wait. Streams run beside them, at most 3 at a time.
- `device.answers(...)` starts a stream of answers, `device.requests(...)` one with a stream of requests. A caller that takes its answers slowly slows the device: at most 5 are kept here. Requests that
  stop without `Push::End` cancel the call.
- **A call is sent at most once.** When the answer does not come, the call fails, and the caller decides whether to ask again.
- A dropped future, or dropped answers, cancels its call on the device.
- The status of the device arrives unchanged: Link and gRPC have the same numbers.
- A device with encryption or from another proto gets a sentence that says so. **Encryption is not there yet:** this crate has no key and opens no session with such a device.

## How it is built

`build.rs` compiles Link's C core from `link/` of the same checkout, so it needs a C compiler named `cc`. Nothing of Link is copied or written again. Two crates are used:
`cc` for the build and `tokio` for the channels between the caller and the thread of the link. `Cargo.lock` fixes their versions.

`src/sys.rs` declares the C functions and structs by hand. A test writes them out as C and lets the C compiler compare each one with Link's headers, so a change of Link that
the binding does not follow is found. `unsafe` is in `src/sys.rs`, `src/line.rs` and `src/notes.rs` and is refused by the compiler everywhere else. Only computers with 64 bits,
and only systems with ttys (macOS, Linux); only macOS was tried.

## Tests

```sh
cargo test
```

They run calls over a pseudo-terminal to a small device program, `tests/device.c`, on the same C core: unplugged, another device under the same name, a device that hangs, a call
without an answer, eight calls at once, and the three kinds of streams with a slow caller, a wrong request and a cut line. No board is needed, and none was used.
