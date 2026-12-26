// A thermometer and an app, joined by Link on this machine: the app sets the interval with a call, and the thermometer publishes a
// reading. The transport is picked by one line of main: UDP (the default) or a wire in memory. Both sides get the same Connection from the factory of
// their driver, so nothing else changes. Run it: bazelisk run //link/examples:thermometer, or add the argument memory.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <thread>
#include <utility>

#include "link/drivers/memory/memory.hpp"
#include "link/drivers/udp/udp.hpp"
#include "tpp/link.hpp"

namespace {

using namespace tpp::link;

struct Reading {
  std::int32_t centi_c;
};
struct Interval {
  std::uint32_t ms;
};

// What both sides share: an id, a channel and a type for each message. protoc-gen-link writes this from a .proto.
constexpr Topic<Reading> kReading{.id = 32, .channel = 1, .acknowledged = true};
constexpr Method<Interval, Interval> kSetInterval{.id = 33, .channel = 2};
constexpr Limits kLimits{.max_packet = 244, .mtu = TPP_HOST_UDP_MTU, .max_message = 64};
constexpr Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};

// The memory of both links: yours, and constant-initialised, so nothing runs before main.
static constinit Storage<kLimits> g_device, g_app;

// A free port of this machine, so that the two UDP sockets can name each other.
std::uint16_t FreePort() {
  tpp_host_udp u;
  const std::uint16_t port = tpp_host_udp_open(&u, nullptr, 0, 0) == TPP_LINK_OK ? tpp_host_udp_port(&u) : 0;
  tpp_host_udp_close(&u);
  return port;
}

// What names a transport: the factory line of each side. Connect opens what it needs and owns it; Use would borrow what you hold.
struct OverUdp {
  OverUdp() : device_port(FreePort()), app_port(FreePort()) {
    std::snprintf(to_device, sizeof to_device, "127.0.0.1:%u", static_cast<unsigned>(device_port));
    std::snprintf(to_app, sizeof to_app, "127.0.0.1:%u", static_cast<unsigned>(app_port));
  }
  Result<Connection> Device() { return udp::Connect(g_device, to_app, kConfig, udp::Options{.bind_port = device_port}); }
  Result<Connection> App() { return udp::Connect(g_app, to_device, kConfig, udp::Options{.bind_port = app_port}); }
  std::uint16_t device_port, app_port;
  char to_device[32] = {}, to_app[32] = {};
};
struct OverMemory {
  Result<Connection> Device() { return memory::Connect(g_device, wire.a(), kConfig); }
  Result<Connection> App() { return memory::Connect(g_app, wire.b(), kConfig); }
  memory::Wire<TPP_HOST_UDP_MTU> wire;
};

std::uint64_t NowMs() {
  const auto t = std::chrono::steady_clock::now().time_since_epoch();
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(t).count());
}

// Copies the four bytes of a value. Good for one machine; a real payload is protobuf.
template <class T>
struct FourBytes {
  static_assert(sizeof(T) == 4);
  static Result<std::size_t> encode(const T& v, std::span<std::byte> out) {
    if (out.size() < sizeof v) return Status::BufferTooSmall;
    std::memcpy(out.data(), &v, sizeof v);
    return sizeof v;
  }
  static Result<T> decode(std::span<const std::byte> in) {
    T v{};
    if (in.size() != sizeof v) return Status::InvalidArgument;
    std::memcpy(&v, in.data(), sizeof v);
    return v;
  }
};

}  // namespace

template <>
struct tpp::link::CodecFor<Reading> : FourBytes<Reading> {};
template <>
struct tpp::link::CodecFor<Interval> : FourBytes<Interval> {};

template <class Line>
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

  // One loop drives both here; on real hardware each side pumps its own link.
  Call call;
  bool sent = false;
  for (const std::uint64_t end = NowMs() + 5000; NowMs() < end && !(replied && read && acknowledged);) {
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
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  std::puts(replied && read && acknowledged ? "done:   the call was answered and the reading acknowledged" : "failed: no answer in 5 s");
  return replied && read && acknowledged ? 0 : 1;
}

int main(int argc, char** argv) {
  const bool in_memory = argc > 1 && std::strcmp(argv[1], "memory") == 0;
  return in_memory ? Run<OverMemory>() : Run<OverUdp>();  // the one line that picks the transport
}
