# Both sides in C++

A device and an app in C++, on one computer, over UDP. There is no generator and no nanopb: you write by hand what the generator writes for you, which is an id and a channel for each message, a table of two names, and a four-byte payload.

The device publishes a reading and serves `SetInterval`. The app prints the readings and calls `SetInterval` once. Make a folder next to `runtime-cpp` with these four files.

> [!NOTE]
> The payload is the four bytes of the value, as they are. That is right for two machines of one byte order. A real message is protobuf: see [Getting started](getting-started.md).

`contract.hpp` is what both sides agree on:

```cpp
// What both sides agree on: an id, a channel and a type for each message, the limits and the names table.
#pragma once
#include <cstdint>
#include <cstring>
#include <span>

#include "tpp/link.hpp"

namespace demo {

struct Reading { std::int32_t centi_c; };  // hundredths of a degree
struct Interval { std::uint32_t ms; };     // milliseconds

inline constexpr tpp::link::Topic<Reading> kReading{.id = 32, .channel = 1, .acknowledged = true};
inline constexpr tpp::link::Method<Interval, Interval> kSetInterval{.id = 33, .channel = 2};
inline constexpr tpp::link::Limits kLimits{.max_packet = 244, .mtu = 244, .max_message = 64};
inline constexpr tpp::link::Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {tpp::link::Codec::Raw}};

// Raw codec: the four bytes of the value, as they are. Good for two machines of one byte order; a real payload is protobuf.
template <class T>
struct FourBytes {
  static tpp::link::Result<std::size_t> encode(const T& v, std::span<std::byte> out) {
    if (out.size() < sizeof v) return tpp::link::Status::BufferTooSmall;
    std::memcpy(out.data(), &v, sizeof v);
    return sizeof v;
  }
  static tpp::link::Result<T> decode(std::span<const std::byte> in) {
    T v{};
    if (in.size() != sizeof v) return tpp::link::Status::InvalidArgument;
    std::memcpy(&v, in.data(), sizeof v);
    return v;
  }
};

}  // namespace demo

template <> struct tpp::link::CodecFor<demo::Reading> : demo::FourBytes<demo::Reading> {};
template <> struct tpp::link::CodecFor<demo::Interval> : demo::FourBytes<demo::Interval> {};
```

`device.cpp`:

```cpp
// The device: serves SetInterval and publishes a reading every interval.
#include <algorithm>
#include <cstdio>

#include "contract.hpp"
#include "link/drivers/udp/udp.hpp"
#include "link/platforms/os/os.h"

using namespace tpp::link;
using namespace demo;

constinit Storage<kLimits> g_storage;  // all the memory of the link: yours, no heap

int main() {
  auto made = udp::Connect(g_storage, "127.0.0.1:4001", kConfig, udp::Options{.bind_port = 4000});
  if (!made) {
    std::printf("connect failed: %s\n", made.status().name());
    return 1;
  }
  Connection link = made.value();

  std::uint32_t interval_ms = 1000, sent = 0;
  std::uint64_t due = 0;
  bool in_flight = false;

  link->serve(kSetInterval, [&](const Interval& want, Reply<Interval> reply) -> Status {
    if (want.ms == 0) return reply.fail(Rpc::InvalidArgument);
    if (!reply.ok(want)) return Status::Busy;  // nothing done: the caller sends it again
    interval_ms = want.ms;
    std::printf("device: interval is now %u ms\n", static_cast<unsigned>(want.ms));
    return Status::Ok;
  });

  for (;;) {
    const std::uint64_t now = tpp_os_now_ms();
    if (!in_flight && now >= due && link->state() == State::Open) {
      const Reading r{2150 + static_cast<std::int32_t>(sent % 100)};
      in_flight = static_cast<bool>(link->publish(kReading, r, now, [&](Rpc rpc) {
        in_flight = false;
        if (rpc == Rpc::Ok) std::printf("device: reading %u acknowledged\n", static_cast<unsigned>(sent));
      }));
      if (in_flight) ++sent;
      due = now + interval_ms;
    }
    const std::uint64_t next = link.pump(now);  // moves the bytes; says when to come back
    link.wait(std::min(next, due));             // sleeps until bytes may be there, or that time
  }
}
```

`app.cpp`:

```cpp
// The other side: prints the readings and sets the interval once.
#include <cstdio>
#include <utility>

#include "contract.hpp"
#include "link/drivers/udp/udp.hpp"
#include "link/platforms/os/os.h"

using namespace tpp::link;
using namespace demo;

constinit Storage<kLimits> g_storage;

int main() {
  auto made = udp::Connect(g_storage, "127.0.0.1:4000", kConfig, udp::Options{.bind_port = 4001});
  if (!made) {
    std::printf("connect failed: %s\n", made.status().name());
    return 1;
  }
  Connection link = made.value();

  int readings = 0;
  link->on(kReading, [&](const Reading& r) { std::printf("app: %.2f C\n", r.centi_c / 100.0); ++readings; });

  Call call;  // keep it: destroying a Call cancels it
  bool asked = false, answered = false;
  const std::uint64_t end = tpp_os_now_ms() + 4000;
  while (tpp_os_now_ms() < end) {
    const std::uint64_t now = tpp_os_now_ms();
    if (!asked && link->state() == State::Open) {
      auto started = link->call(kSetInterval, Interval{500}, 1000, [&](const Outcome<Interval>& o) {
        answered = o.ok();
        std::printf("app: interval set to %u ms\n", static_cast<unsigned>(o.value.ms));
      }, now);
      if (started) { call = std::move(started.value()); asked = true; }
    }
    link.wait(link.pump(now));
  }
  return answered && readings > 0 ? 0 : 1;
}
```

`CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.20)
project(first LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(TPP_BUILD_TESTS OFF)
add_subdirectory(${RUNTIME_CPP}/link tpp_link EXCLUDE_FROM_ALL)   # the checkout of runtime-cpp
foreach(name device app)
  add_executable(${name} ${name}.cpp)
  target_compile_options(${name} PRIVATE -fno-exceptions -fno-rtti)
  target_link_libraries(${name} PRIVATE tpp::link tpp::link_cpp tpp::link_udp)
endforeach()
```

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
