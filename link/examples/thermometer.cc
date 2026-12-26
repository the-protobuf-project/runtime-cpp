// A thermometer and an app, joined by Link over UDP on this machine: the app sets the interval with a call, and the
// thermometer publishes a reading. Run it: bazelisk run //link/examples:thermometer
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <thread>
#include <utility>

#include "link/examples/udp.hpp"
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

int main() {
  Udp device_udp, app_udp;
  if (!device_udp.connect(app_udp) || !app_udp.connect(device_udp)) return 1;

  const Config config{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};
  Link<kLimits> device(config, Udp::facts());
  Link<kLimits> app(config, Udp::facts());
  if (!device.ok() || !app.ok()) return 1;

  bool replied = false, read = false, acknowledged = false;
  device.serve(kSetInterval, [](const Interval& want, Reply<Interval> reply) -> Status {
    std::printf("device: interval is now %u ms\n", static_cast<unsigned>(want.ms));
    return reply.ok(want) ? Status::Ok : Status::Busy;
  });
  app.on(kReading, [&read](const Reading& r) {
    std::printf("app:    %.2f C\n", r.centi_c / 100.0);
    read = true;
  });

  // One loop drives both here; on real hardware each side pumps its own link.
  Call call;
  bool sent = false;
  for (const std::uint64_t end = NowMs() + 5000; NowMs() < end && !(replied && read && acknowledged);) {
    const std::uint64_t now = NowMs();
    device.pump(device_udp, now);
    app.pump(app_udp, now);
    if (!sent && device.state() == State::Open && app.state() == State::Open) {
      sent = true;
      auto started = app.call(kSetInterval, Interval{500}, 1000, [&replied](const Outcome<Interval>& o) { replied = o.ok(); }, now);
      if (!started) return 1;
      call = std::move(started.value());
      if (!device.publish(kReading, Reading{2150}, now, [&acknowledged](Rpc r) { acknowledged = r == Rpc::Ok; })) return 1;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  std::puts(replied && read && acknowledged ? "done:   the call was answered and the reading acknowledged" : "failed: no answer in 5 s");
  return replied && read && acknowledged ? 0 : 1;
}
