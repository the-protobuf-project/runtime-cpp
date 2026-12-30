// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/factories/factories_test.cc Two links made by the factories exchange an acknowledged publish and a call, and the one that closes tells the other: ONE body (Exchange) for udp,
 * serial and memory, which differ only in the factory lines of their rig. Then what the factories do on failure and on release. @ingroup link_tests */
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <thread>
#include <utility>

#include "gtest/gtest.h"
#include "link/tests/factories/rigs.hpp"
#include "link/tests/support/features.h"
#include "link/tests/support/host.h"

namespace {

/// The message of the topic: a temperature in hundredths of a degree C.
struct Reading {
  std::int32_t centi_c;
};
/// The request and reply of the method: an interval in milliseconds.
struct Interval {
  std::uint32_t ms;
};

// Copies the four bytes of a value: good for one machine.
template <class T> struct FourBytes {
  static tpp::link::Result<std::size_t> encode(const T& v, std::span<std::byte> out) {
    if (out.size() < sizeof v) {
      return tpp::link::Status::BufferTooSmall;
    }
    std::memcpy(out.data(), &v, sizeof v);
    return sizeof v;
  }
  static tpp::link::Result<T> decode(std::span<const std::byte> in) {
    T v{};
    if (in.size() != sizeof v) {
      return tpp::link::Status::InvalidArgument;
    }
    std::memcpy(&v, in.data(), sizeof v);
    return v;
  }
};

}  // namespace

template <> struct tpp::link::CodecFor<Reading> : FourBytes<Reading> {};
template <> struct tpp::link::CodecFor<Interval> : FourBytes<Interval> {};

namespace factories {
namespace {

using host_test::OpenDescriptors;

constexpr Topic<Reading> kReading{.id = 32, .channel = 1, .acknowledged = true};
constexpr Method<Interval, Interval> kSetInterval{.id = 33, .channel = 2};
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};

/// The steady clock in milliseconds.
std::uint64_t NowMs() {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

// Pumps both links until done() or five seconds are over.
template <class Done> bool Run(const Connection& a, const Connection& b, Done done) {
  for (const std::uint64_t end = NowMs() + 5000; NowMs() < end;) {
    a.pump(NowMs());
    b.pump(NowMs());
    if (done()) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return false;
}

// The one body: A calls and publishes, B serves and listens; then A closes and B learns why the session ended.
template <class Rig> void Exchange() {
  TPP_SKIP_WITHOUT_CALLS();
  Rig rig;
  ASSERT_TRUE(rig.ok());
  Store sa, sb;
  auto made_a = rig.MakeA(sa, kConfig);
  auto made_b = rig.MakeB(sb, kConfig);
  ASSERT_TRUE(made_a);
  ASSERT_TRUE(made_b);
  const Connection a = made_a.value(), b = made_b.value();
  bool replied = false, read = false, acknowledged = false;
  std::int32_t lost = 0;
  b->serve(kSetInterval, [](const Interval& want, Reply<Interval> reply) -> Status { return reply.ok(want) ? Status::Ok : Status::Busy; });
  b->on(kReading, [&read](const Reading& r) { read = r.centi_c == 2150; });
  b->on_event([&lost](const Event& e) { lost = e.code == Ev::Lost ? e.arg : lost; });
  ASSERT_TRUE(Run(a, b, [&] { return a->state() == State::Open && b->state() == State::Open; }));
  Call call;
  auto started = a->call(kSetInterval, Interval{500}, 1000, [&replied](const Outcome<Interval>& o) { replied = o.ok(); }, NowMs());
  ASSERT_TRUE(started);
  call = std::move(started.value());
  ASSERT_TRUE(a->publish(kReading, Reading{2150}, NowMs(), [&acknowledged](Rpc r) { acknowledged = r == Rpc::Ok; }));
  EXPECT_TRUE(Run(a, b, [&] { return replied && read && acknowledged; }));
  a.close();  // asks the link to close and offers the CLOSE once: B hears it
  EXPECT_FALSE(a.open());
  EXPECT_FALSE(sa.in_use());
  EXPECT_TRUE(Run(a, b, [&] { return lost == TPP_LINK_LOST_CLOSE; }));
  b.close();
  EXPECT_FALSE(sb.in_use());
}

TEST(Factories, UdpExchangesAcknowledgedPublishAndCall) {
  Exchange<UdpRig>();
}
TEST(Factories, SerialExchangesAcknowledgedPublishAndCall) {
  TPP_SKIP_WITHOUT_STREAM();
  Exchange<SerialRig>();
}
TEST(Factories, MemoryExchangesAcknowledgedPublishAndCall) {
  Exchange<MemoryRig>();
}

// A failure is a Status, leaves the storage empty and reusable, and leaks no descriptor.
TEST(Factories, UdpFailuresLeaveTheStorageEmptyAndReusable) {
  const UdpRig rig;
  Store s;
  std::uint32_t missing = 77;
  int os_error = 0;
  const int before = OpenDescriptors();
  EXPECT_EQ(udp::Connect(s, "nonsense", kConfig).status(), Status::InvalidArgument);
  EXPECT_EQ(udp::Connect(s, nullptr, kConfig).status(), Status::InvalidArgument);
  EXPECT_EQ(udp::Connect(s, "127.0.0.1:9", kConfig, {.bind_address = "192.0.2.1", .os_error = &os_error}).status(), Status::Io);  // no interface has it
  EXPECT_NE(os_error, 0);
  EXPECT_EQ(udp::Connect(s, "127.0.0.1:9", kConfig, {.require = TPP_LINK_T_RELIABLE | TPP_LINK_T_BOUNDARIES, .missing = &missing}).status(),
            Status::Unsupported);
  EXPECT_EQ(missing, static_cast<std::uint32_t>(TPP_LINK_T_RELIABLE));
  EXPECT_EQ(udp::Connect(s, "127.0.0.1:9", kConfig, {.mtu = 5000}).status(), Status::Unsupported);
  EXPECT_FALSE(s.in_use());
  EXPECT_EQ(OpenDescriptors(), before);
  ASSERT_TRUE(udp::Connect(s, "127.0.0.1:9", kConfig));                           // the same storage, again
  EXPECT_EQ(udp::Connect(s, "127.0.0.1:9", kConfig).status(), Status::BadState);  // a storage in use is not overwritten
  EXPECT_EQ(OpenDescriptors(), before + 1);
}

TEST(Factories, SerialFailuresLeaveTheStorageEmptyAndReusable) {
  TPP_SKIP_WITHOUT_STREAM();
  const SerialRig rig;
  ASSERT_TRUE(rig.ok());
  Store s;
  Storage<Limits{.max_packet = 244, .mtu = 244, .max_message = 64}> datagrams;  // no frame buffer: a byte stream does not fit
  std::uint32_t missing = 77;
  int os_error = 0;
  const int before = OpenDescriptors();
  EXPECT_EQ(serial::Connect(s, "/dev/does/not/exist", kConfig, {.os_error = &os_error}).status(), Status::Io);
  EXPECT_EQ(os_error, ENOENT);
  EXPECT_EQ(serial::Connect(s, rig.path(), kConfig, {.require = TPP_LINK_T_RELIABLE, .missing = &missing}).status(), Status::Unsupported);
  EXPECT_EQ(missing, static_cast<std::uint32_t>(TPP_LINK_T_RELIABLE));
  EXPECT_EQ(serial::Connect(datagrams, rig.path(), kConfig, {.missing = &missing}).status(), Status::Unsupported);
  EXPECT_EQ(missing, static_cast<std::uint32_t>(TPP_LINK_T_BOUNDARIES));
  EXPECT_EQ(serial::Use(s, -1, kConfig).status(), Status::InvalidArgument);
  EXPECT_FALSE(s.in_use() || datagrams.in_use());
  EXPECT_EQ(OpenDescriptors(), before);
  ASSERT_TRUE(serial::Connect(s, rig.path(), kConfig));
}

TEST(Factories, MemoryFailuresLeaveTheStorageEmptyAndReusable) {
  MemoryRig rig;
  Store s;
  std::uint32_t missing = 77;
  EXPECT_EQ(memory::Connect(s, {rig.wire().a().pair, 2}, kConfig).status(), Status::InvalidArgument);
  EXPECT_EQ(memory::Use(s, {nullptr, 0}, kConfig).status(), Status::InvalidArgument);
  EXPECT_EQ(memory::Use(s, rig.wire().a(), kConfig, {.require = TPP_LINK_T_ORDERED, .missing = &missing}).status(), Status::Unsupported);
  EXPECT_EQ(missing, static_cast<std::uint32_t>(TPP_LINK_T_ORDERED));
  EXPECT_FALSE(s.in_use());
  ASSERT_TRUE(rig.MakeA(s, kConfig));
  s.release();  // Connect took end 0 and closed it
  EXPECT_EQ(rig.MakeA(s, kConfig).status(), Status::BadState);
  ASSERT_TRUE(rig.MakeB(s, kConfig));  // Use left end 1 as it was: again
  s.release();
  ASSERT_TRUE(rig.MakeB(s, kConfig));
}

static constinit Store g_static;  // no constructor runs at start-up

// Storage destroyed after Connect closes the descriptor; after Use it does not.
TEST(Factories, StorageEndedAfterConnectClosesTheSocketAndAfterUseDoesNot) {
  const UdpRig rig;
  const int before = OpenDescriptors();
  ASSERT_TRUE(udp::Connect(g_static, "127.0.0.1:9", kConfig));
  EXPECT_EQ(OpenDescriptors(), before + 1);
  g_static.release();
  EXPECT_EQ(OpenDescriptors(), before);
  const SerialRig line;
  ASSERT_TRUE(line.ok());
  TPP_SKIP_WITHOUT_STREAM();
  {
    Store s;
    ASSERT_TRUE(serial::Use(s, line.master_fd(), kConfig));
  }
  EXPECT_NE(fcntl(line.master_fd(), F_GETFD), -1);  // the caller's descriptor is still open
  const int rigged = OpenDescriptors();
  {
    Store s;
    ASSERT_TRUE(serial::Connect(s, line.path(), kConfig));
    EXPECT_EQ(OpenDescriptors(), rigged + 1);
  }
  EXPECT_EQ(OpenDescriptors(), rigged);
}

}  // namespace
}  // namespace factories
