// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/factories/factories_test_rig.hpp The rig of factories_test.cc: the
 * payloads and their codecs, and Exchange, the one body that udp, serial and memory
 * share. @ingroup link_tests */
#ifndef LINK_TESTS_FACTORIES_FACTORIES_TEST_RIG_HPP_
#define LINK_TESTS_FACTORIES_FACTORIES_TEST_RIG_HPP_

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

/// The message of the topic: a temperature in hundredths of a degree C.
struct Reading {
  std::int32_t centi_c;  ///< The temperature.
};
/// The request and reply of the method: an interval in milliseconds.
struct Interval {
  std::uint32_t ms;  ///< The interval.
};

/// Copies the four bytes of a value: good for one machine.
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

/// The codec of Reading.
template <> struct tpp::link::CodecFor<Reading> : FourBytes<Reading> {};
/// The codec of Interval.
template <> struct tpp::link::CodecFor<Interval> : FourBytes<Interval> {};

namespace factories {
using host_test::OpenDescriptors;  ///< Short for host_test::OpenDescriptors.

/// The acknowledged topic of the exchange.
constexpr Topic<Reading> kReading{.id = 32, .channel = 1, .acknowledged = true};
/// The method of the exchange.
constexpr Method<Interval, Interval> kSetInterval{.id = 33, .channel = 2};
/// The configuration of both links: two names, the raw codec.
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};

/// The steady clock in milliseconds.
inline std::uint64_t NowMs() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

/// Pumps both links until done() or five seconds are over.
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

/// The one body: A calls and publishes, B serves and listens; then A closes and B learns
/// why the session ended.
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
  b->serve(kSetInterval, [](const Interval& want, Reply<Interval> reply) -> Status {
    return reply.ok(want) ? Status::Ok : Status::Busy;
  });
  b->on(kReading, [&read](const Reading& r) { read = r.centi_c == 2150; });
  b->on_event([&lost](const Event& e) { lost = e.code == Ev::Lost ? e.arg : lost; });
  ASSERT_TRUE(
      Run(a, b, [&] { return a->state() == State::Open && b->state() == State::Open; }));
  Call call;
  auto started = a->call(
      kSetInterval, Interval{500}, 1000,
      [&replied](const Outcome<Interval>& o) { replied = o.ok(); }, NowMs());
  ASSERT_TRUE(started);
  call = std::move(started.value());
  ASSERT_TRUE(a->publish(kReading, Reading{2150}, NowMs(),
                         [&acknowledged](Rpc r) { acknowledged = r == Rpc::Ok; }));
  EXPECT_TRUE(Run(a, b, [&] { return replied && read && acknowledged; }));
  a.close();  ///< asks the link to close and offers the CLOSE once: B hears it
  EXPECT_FALSE(a.open());
  EXPECT_FALSE(sa.in_use());
  EXPECT_TRUE(Run(a, b, [&] { return lost == TPP_LINK_LOST_CLOSE; }));
  b.close();
  EXPECT_FALSE(sb.in_use());
}
}  // namespace factories

#endif  // LINK_TESTS_FACTORIES_FACTORIES_TEST_RIG_HPP_
