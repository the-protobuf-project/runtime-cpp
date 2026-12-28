# Getting started

A lamp device in C++ and an app, on one computer, over UDP. You write a `.proto`, generate the code for the device, build it and run it. The app is the Go app of link's guide.

The folders sit side by side. [Install and build](install.md) says what each tool is.

```text
embedded/
  link/  runtime-cpp/  nanopb/
  lamp/
```

You need `protoc` and `protoc-gen-link` on your `PATH`, CMake, a C++20 compiler, a checkout of nanopb 0.4.9.3, and Python 3 with the `protobuf` package.

## The service

Make `lamp/proto/acme/lamp/v1/lamp.proto`. The lamp reports its level (a topic) and the app sets the brightness (a call). The file is the one in [link's guide](https://github.com/the-protobuf-project/link/blob/main/docs/guides/getting-started.md#the-service): both sides share it.

```proto
syntax = "proto3";

package acme.lamp.v1;

import "google/protobuf/empty.proto";

option go_package = "example.test/lamp/gen/acme/lamp/v1;lampv1";

// A lamp that a phone or a server can switch.
service Lamp {
  // The lamp reports how bright it is.
  rpc PublishLevel(PublishLevelRequest) returns (google.protobuf.Empty);
  // The app sets the brightness; the lamp answers with what it set.
  rpc SetBrightness(SetBrightnessRequest) returns (SetBrightnessResponse);
}

message PublishLevelRequest {
  int32 percent = 1;
}

message SetBrightnessRequest {
  int32 percent = 1;
}

message SetBrightnessResponse {
  int32 percent = 1;
}
```

Make `lamp/link.yaml`. A method that returns `google.protobuf.Empty` is a call unless a rule says `topic`.

```yaml
version: v1
max_message: 64
methods:
  - match: "acme.lamp.v1.Lamp.PublishLevel"
    kind: topic
    direction: device_to_host
  - match: "acme.lamp.v1.Lamp.SetBrightness"
    kind: call
    deadline_ms: 2000
```

## Generate the code

`protoc-gen-link` writes the service and the options file. nanopb writes the messages. The first run writes `link.lock`, which keeps the ids stable as the service grows. Copy it next to `link.yaml` and commit it.

```sh
cd lamp
mkdir -p gen
protoc -I proto --link_out=gen \
  --link_opt=target=cpp+nanopb,api=service,role=device,config=link.yaml,lock=link.lock \
  proto/acme/lamp/v1/lamp.proto
cp gen/link.lock link.lock
protoc -I proto --plugin=protoc-gen-nanopb=../nanopb/generator/protoc-gen-nanopb \
  --nanopb_out=gen --nanopb_opt=-Igen \
  proto/acme/lamp/v1/lamp.proto google/protobuf/empty.proto
```

```text
gen/acme/lamp/v1/lamp.service.hpp   the service Lamp: ids, channels, typed members
gen/acme/lamp/v1/lamp.link.hpp      the flat layer under it
gen/acme/lamp/v1/lamp.options       nanopb's options file
gen/acme/lamp/v1/lamp.pb.h, .c      the messages (nanopb)
gen/google/protobuf/empty.pb.h, .c  google.protobuf.Empty (nanopb)
gen/link.table.hpp                  the table of names, ids and sizes
gen/link.lock
```

> [!TIP]
> `protoc` does not create its output folders, hence the `mkdir`. `-Igen` lets nanopb find `lamp.options`.

With kiln, the first command is `kiln --emit=link=gen -I proto -C link.target=cpp+nanopb -C link.config=link.yaml -C link.lock=link.lock proto`. Not tried.

## The messages and the limits

nanopb's messages have C names. `payload.hpp` gives them the names that the generated header uses, adds a codec for each, and sets the limits of the link from the numbers the generator wrote. `static_assert` fails the build when the limits are too small.

```cpp
// The messages of lamp.proto as nanopb wrote them, under the names that the generated header uses, and their codecs.
#pragma once
#include "acme/lamp/v1/lamp.pb.h"
#include "tpp/link/nanopb.hpp"

namespace acme::lamp::v1 {
using PublishLevelRequest = ::acme_lamp_v1_PublishLevelRequest;
using SetBrightnessRequest = ::acme_lamp_v1_SetBrightnessRequest;
using SetBrightnessResponse = ::acme_lamp_v1_SetBrightnessResponse;
}  // namespace acme::lamp::v1

#include "acme/lamp/v1/lamp.service.hpp"  // generated; its kXxxMaxSize constants are used below

TPP_LINK_NANOPB_CODEC_FOR(acme::lamp::v1::PublishLevelRequest, acme_lamp_v1_PublishLevelRequest, acme::lamp::v1::link::kPublishLevelRequestMaxSize);
TPP_LINK_NANOPB_CODEC_FOR(acme::lamp::v1::SetBrightnessRequest, acme_lamp_v1_SetBrightnessRequest, acme::lamp::v1::link::kSetBrightnessRequestMaxSize);
TPP_LINK_NANOPB_CODEC_FOR(acme::lamp::v1::SetBrightnessResponse, acme_lamp_v1_SetBrightnessResponse, acme::lamp::v1::link::kSetBrightnessResponseMaxSize);

// What the device needs: the limits and the configuration of the link, from the numbers the generator wrote.
inline constexpr tpp::link::Limits kLimits{.max_packet = 244, .mtu = 244, .channels = link_table::kChannelsNeeded,
                                           .max_message = 64, .handlers = link_table::kHandlersNeeded};
static_assert(link_table::Fits(kLimits));
inline constexpr tpp::link::Config kConfig{.names = link_table::kNames, .schema_digest = link_table::kSchemaDigest,
                                           .codecs = {tpp::link::Codec::Protobuf}};
```

## The device

It serves `SetBrightness` and publishes its level every half second.

```cpp
// The lamp: serves SetBrightness and publishes its level every half second.
#include <algorithm>
#include <cstdio>

#include "link/drivers/udp/udp.hpp"
#include "link/platforms/os/os.h"
#include "payload.hpp"

using namespace tpp::link;
using namespace acme::lamp::v1;

constinit Storage<kLimits> g_storage;  // all the memory of the link: yours, no heap

int main() {
  auto made = udp::Connect(g_storage, "127.0.0.1:4001", kConfig, udp::Options{.bind_port = 4000});
  if (!made) {
    std::printf("lamp: cannot open UDP port 4000: %s\n", made.status().name());
    return 1;
  }
  Connection conn = made.value();

  auto lamp = link::Lamp::Use(conn, {});  // refuses a link of another table: see status()
  if (!lamp.status()) {
    std::printf("lamp: Use failed: %s\n", lamp.status().name());
    return 1;
  }

  std::int32_t level = 0;
  lamp.SetBrightness().Serve([&](const SetBrightnessRequest& q, Reply<SetBrightnessResponse> reply) -> Status {
    if (q.percent < 0 || q.percent > 100) return reply.fail(Rpc::InvalidArgument);
    SetBrightnessResponse answer = acme_lamp_v1_SetBrightnessResponse_init_zero;
    answer.percent = q.percent;
    if (!reply.ok(answer)) return Status::Busy;  // nothing done: the caller sends it again
    level = q.percent;
    std::printf("lamp: brightness set to %d\n", static_cast<int>(level));
    return Status::Ok;
  });

  std::uint64_t due = 0;
  for (;;) {
    const std::uint64_t now = tpp_os_now_ms();
    if (now >= due) {
      PublishLevelRequest m = acme_lamp_v1_PublishLevelRequest_init_zero;
      m.percent = level;
      if (lamp.PublishLevel().Send(m, now)) due = now + 500;  // not open yet: try again at the next turn
    }
    conn.wait(std::min(conn.pump(now), due));  // pump moves the bytes and says when to come back
  }
}
```

## Build and run

```cmake
cmake_minimum_required(VERSION 3.20)
project(lamp LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)

set(TPP_BUILD_TESTS OFF CACHE BOOL "")
add_subdirectory(../runtime-cpp/link runtime-cpp-link EXCLUDE_FROM_ALL)

add_executable(device device.cpp gen/acme/lamp/v1/lamp.pb.c gen/google/protobuf/empty.pb.c)
target_include_directories(device PRIVATE gen . ../runtime-cpp)
target_compile_options(device PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
target_link_libraries(device PRIVATE tpp::link tpp::link_cpp tpp::link_udp tpp::link_nanopb tpp_link_os)
```

```sh
cmake -S . -B build -DTPP_NANOPB_DIR=../nanopb
cmake --build build --target device
./build/device
```

In another terminal, run the app of [link's Getting started](https://github.com/the-protobuf-project/link/blob/main/docs/guides/getting-started.md#the-app) (Go) in a folder of its own. It opens UDP port 4001 and talks to port 4000, where this device listens.

```text
app: level 0
app: lamp answered 80
app: level 80
app: level 80
```

The device printed one line. Stop it with Ctrl-C.

```text
lamp: brightness set to 80
```

> [!NOTE]
> Not tried: Linux, and an app in Kotlin against this device.

What to notice:

- `constinit Storage<kLimits>` is all the memory of a link. It is yours, and nothing is allocated.
- `udp::Connect` is the one line that names the wire. Every factory returns a `Connection`.
- The loop is `pump` then `wait`. `pump(now)` moves the bytes and returns when to come back, in your milliseconds. `wait(until)` sleeps until bytes may be there, or until that time. On a board each side runs this loop in its own task.
- `Use` refuses a link made with another table. `status()` says why.

## Next

- [Both sides in C++](both-sides.md): no generator, no nanopb.
- [Transports](transports.md): UDP, serial, Bluetooth, MQTT and CAN.
- [ESP32-S3](esp32.md): the same device on a board.
