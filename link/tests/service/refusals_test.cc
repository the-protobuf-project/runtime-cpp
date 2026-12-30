// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/service/refusals_test.cc What a service refuses (generator.md 12.6
 * and 12.13.3): a second Use, a second Serve of an id, a link made with another table, a
 * handler table that is too small, a closed Connection. status() says why, and every
 * member of a service that failed answers it. Two links over a wire in memory, as in the
 * programs of 12.11. @ingroup link_tests */
#include "link/tests/support/features.h"
#include "rig.hpp"

namespace tpp_test::svc {
namespace {

/// A link of kLimits over end, with the config of the table unless another is given, in
/// storage s.
Connection Open(Store& s, memory::End end, const Config& config = MakeConfig()) {
  auto made = memory::Connect(s, end, config);
  return made ? made.value() : Connection{};
}

TEST(ServiceRefusals, ASecondUseOfAServiceFailsAndTheFirstKeepsWorking) {
  memory::Wire<244> wire;
  Store a;
  const Connection conn = Open(a, wire.a());
  ASSERT_TRUE(conn.open());
  const auto first = tl::Thermometer::Use(conn, tl::Thermometer::Codecs{});
  const auto second = tl::Thermometer::Use(
      *conn, tl::Thermometer::Codecs{});  // the other overload: a LinkBase&
  EXPECT_TRUE(first.status().ok());
  EXPECT_TRUE(second.status() == Status::InvalidArgument);
  EXPECT_TRUE(second.PublishReading().Subscribe([](const PublishReadingRequest&) {}) ==
              Status::InvalidArgument);  // every member answers it
  EXPECT_TRUE(second.ConfigureReporting().Serve(
                  [](const ConfigureReportingRequest&,
                     Reply<ConfigureReportingResponse>) {}) == Status::InvalidArgument);
  EXPECT_TRUE(second.ConfigureReporting()
                  .Call(
                      ConfigureReportingRequest{},
                      [](const Outcome<ConfigureReportingResponse>&) {}, 0)
                  .status() == Status::InvalidArgument);
  EXPECT_TRUE(second.PublishReading().Send(PublishReadingRequest{}, 0) ==
              Status::InvalidArgument);
  EXPECT_TRUE(first.ConfigureReporting()
                  .Serve([](const ConfigureReportingRequest&,
                            Reply<ConfigureReportingResponse>) {})
                  .ok());
  conn.close();
}

TEST(ServiceRefusals, ASecondServeOfAnIdIsRefusedAndTheFirstHandlerStays) {
  Rig r;
  ASSERT_TRUE(r.Start(
      0));  // the device serves ConfigureReporting, ReplayReadings and ReportUptime
  int second_ran = 0;
  EXPECT_TRUE(r.device.thermometer().ConfigureReporting().Serve(
                  [&second_ran](const ConfigureReportingRequest&,
                                Reply<ConfigureReportingResponse>) { ++second_ran; }) ==
              Status::InvalidArgument);
  EXPECT_TRUE(r.device.device().ReportUptime().Serve(
                  [&second_ran](const ReportUptimeRequest&, Reply<ReportUptimeResponse>) {
                    ++second_ran;
                  }) == Status::InvalidArgument);
  EXPECT_TRUE(
      r.device.thermometer().ReplayReadings().Serve(
          [&second_ran](Incoming<ReplayReadingsRequest>&,
                        StreamReply<ReplayReadingsResponse>) { ++second_ran; }) ==
      (kStreamingBuilt ? Status(Status::InvalidArgument) : Status(Status::Unsupported)));
  EXPECT_TRUE(r.RunUntil([&r] {
    return r.host.Done() ||
           (!kStreamingBuilt && r.host.configure_done && r.host.uptime_done);
  }));
  EXPECT_TRUE(r.host.configured);  // the first handler answered
  EXPECT_EQ(second_ran, 0);
}

TEST(ServiceRefusals, ALinkMadeWithAnotherTableIsRefused) {
  memory::Wire<244> wire,
      wire2;  // before the stores: a store says goodbye over its wire when it ends
  Store a, b, c;
  Config other_digest = MakeConfig(), other_count = MakeConfig(),
         other_schema = MakeConfig();
  other_digest.names.digest ^= 1;
  other_count.names.count = 5;
  other_schema.schema_digest ^= 1;
  const Connection ca = Open(a, wire.a(), other_digest);
  const Connection cb = Open(b, wire.b(), other_count);
  const Connection cc = Open(c, wire2.a(), other_schema);
  for (const Connection* conn : {&ca, &cb, &cc}) {
    ASSERT_TRUE(conn->open());
    const auto t = tl::Thermometer::Use(*conn, tl::Thermometer::Codecs{});
    const auto d = dl::Device::Use(*conn, dl::Device::Codecs{});
    EXPECT_TRUE(t.status() == Status::InvalidArgument);
    EXPECT_TRUE(d.status() == Status::InvalidArgument);
    EXPECT_TRUE(d.ReportUptime().Serve(
                    [](const ReportUptimeRequest&, Reply<ReportUptimeResponse>) {}) ==
                Status::InvalidArgument);
  }
}

TEST(ServiceRefusals, AHandlerTableThatIsTooSmallShowsInStatus) {
  constexpr Limits kSmall{.max_packet = 244,
                          .mtu = 244,
                          .channels = acme_table::kChannelsNeeded,
                          .max_message = 256,
                          .rx_slots = 1,
                          .tx_slots = 2,
                          .max_calls = 3,
                          .handlers = 3,
                          .stream_window = 2};
  static_assert(!acme_table::Fits(kSmall));  // handlers 3 is below the 4 of the table
                                             // unit: the compile-time check says so too
  static_assert(tl::Thermometer::Fits(kSmall) &&
                dl::Device::Fits(kSmall));  // each service alone fits
  memory::Wire<244> wire;
  Storage<kSmall> s;
  auto made = memory::Connect(s, wire.a(), MakeConfig());
  ASSERT_TRUE(made);
  const Connection conn = made.value();
  const auto thermometer =
      tl::Thermometer::Use(conn, tl::Thermometer::Codecs{});        // takes three entries
  const auto device = dl::Device::Use(conn, dl::Device::Codecs{});  // there is none left
  EXPECT_TRUE(thermometer.status().ok());
  EXPECT_TRUE(device.status() == Status::BufferTooSmall);
  EXPECT_TRUE(device.ReportUptime().Serve(
                  [](const ReportUptimeRequest&, Reply<ReportUptimeResponse>) {}) ==
              Status::BufferTooSmall);
  EXPECT_TRUE(
      device.ReportUptime()
          .Call(
              ReportUptimeRequest{}, [](const Outcome<ReportUptimeResponse>&) {}, 0)
          .status() == Status::BufferTooSmall);
  EXPECT_TRUE(thermometer.PublishReading()
                  .Subscribe([](const PublishReadingRequest&) {})
                  .ok());  // the first service is not affected
}

TEST(ServiceRefusals, AClosedConnectionIsBadState) {
  memory::Wire<244> wire;
  Store a;
  const Connection conn = Open(a, wire.a());
  ASSERT_TRUE(conn.open());
  conn.close();
  const auto t = tl::Thermometer::Use(conn, tl::Thermometer::Codecs{});
  EXPECT_TRUE(t.status() == Status::BadState);
  EXPECT_TRUE(t.PublishReading().Send(PublishReadingRequest{}, 0) == Status::BadState);
}

TEST(ServiceRefusals, TheFitsOfAServiceChecksChannelsMessageAndWindow) {
  constexpr Limits kOk = kLimits;
  constexpr Limits kFewChannels{.channels = 3, .max_message = 256, .stream_window = 2};
  constexpr Limits kSmallMessage{.channels = 4, .max_message = 29, .stream_window = 2};
  constexpr Limits kNoWindow{.channels = 4, .max_message = 256, .stream_window = 0};
  static_assert(tl::Thermometer::Fits(kOk) && dl::Device::Fits(kOk) &&
                acme_table::Fits(kOk));
  static_assert(
      !tl::Thermometer::Fits(kFewChannels) &&
      dl::Device::Fits(
          kFewChannels));  // the stream is on channel 3, the call of Device on 2
  static_assert(!tl::Thermometer::Fits(kSmallMessage) &&
                dl::Device::Fits(kSmallMessage));  // 30 bytes against 24
  static_assert(!tl::Thermometer::Fits(kNoWindow) && dl::Device::Fits(kNoWindow) &&
                !acme_table::Fits(kNoWindow));
  SUCCEED();
}

}  // namespace
}  // namespace tpp_test::svc
