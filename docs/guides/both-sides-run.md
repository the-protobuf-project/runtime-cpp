<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Both sides in C++: build and run

The second half of [Both sides in C++](both-sides.md): the contract, the device and the app are written, and here they are built and run.

## Build and run

Start the device in one terminal and the app in another:

```sh
cmake -S . -B build -DRUNTIME_CPP=../runtime-cpp
cmake --build build --target device app
./build/device       # terminal 1
./build/app          # terminal 2: it ends by itself after 4 seconds
```

The app printed this and exited with 0:

```text
app: 21.50 C
app: interval set to 500 ms
app: 21.51 C
app: 21.52 C
app: 21.53 C
app: 21.54 C
app: 21.55 C
app: 21.56 C
```

The device printed this. Stop it with Ctrl-C.

```text
^Ddevice: interval is now 500 ms
device: reading 1 acknowledged
device: reading 2 acknowledged
device: reading 3 acknowledged
device: reading 4 acknowledged
device: reading 5 acknowledged
device: reading 6 acknowledged
device: reading 7 acknowledged
```

Over UDP the app and the device lines can come in either order.

## What to notice

- `constinit Storage<kLimits>` is all the memory of a link. It is yours, constant-initialised, and nothing runs before `main`.
- `udp::Connect` is the one line that names the wire. A factory returns a `Connection`, the same type for every wire.
- The loop is `pump` then `wait`. `pump(now)` moves the bytes and returns when to come back, in your milliseconds. `wait(until)` sleeps until bytes may be there, or until that time.
- A `Call` cancels its call when it is destroyed, so keep it until the call is done.

> [!NOTE]
> Not tried: Linux.

## Next

[Calls and streams](calls.md) has the publish, call and stream shapes. [Transports](transports.md) changes the wire.
