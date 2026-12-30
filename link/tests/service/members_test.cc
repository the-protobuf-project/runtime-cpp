// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/service/members_test.cc Every member of both services against its
 * direction too, with the services of the two programs of generator.md 12.11 (both
 * generated with role=both): after the host has called the device, the host serves and
 * publishes and the device subscribes and calls. One call at a time: a REQUEST holds its
 * channel until its reply. @ingroup link_tests */
#include "link/tests/support/features.h"
#include "rig.hpp"

namespace tpp_test::svc {
namespace {

/// Runs a rig whose programs have done their own work, then uses each member the other
/// way round.
TEST(ServiceMembers, EveryMemberWorksAgainstItsDirectionToo) {
  Rig r;
  ASSERT_TRUE(r.Start(0));
  ASSERT_TRUE(r.RunUntil([&r] { return r.host.Done(); }));
  tl::Thermometer const& dev_thermo = r.device.thermometer();
  tl::Thermometer const& host_thermo = r.host.thermometer();

  // PublishReading: the host publishes, the device subscribes.
  std::int32_t heard = 0;
  EXPECT_TRUE(dev_thermo.PublishReading()
                  .Subscribe([&heard](const PublishReadingRequest& m) {
                    heard = m.reading.centi_celsius;
                  })
                  .ok());
  EXPECT_TRUE(host_thermo.PublishReading()
                  .Send(PublishReadingRequest{.reading = {.centi_celsius = -7}}, r.now)
                  .ok());
  EXPECT_TRUE(r.RunUntil([&heard] { return heard != 0; }));
  EXPECT_EQ(heard, -7);

  // ConfigureReporting: the host serves, the device calls.
  EXPECT_TRUE(host_thermo.ConfigureReporting()
                  .Serve([](const ConfigureReportingRequest& q,
                            Reply<ConfigureReportingResponse> reply) -> Status {
                    return reply.ok(ConfigureReportingResponse{
                               .interval = from_ms(millis(q.interval) + 1)})
                               ? Status::Ok
                               : Status::Busy;
                  })
                  .ok());
  std::uint64_t interval = 0;
  const auto configure = dev_thermo.ConfigureReporting().Call(
      ConfigureReportingRequest{.interval = from_ms(500)},
      [&interval](const Outcome<ConfigureReportingResponse>& o) {
        interval = o.ok() ? millis(o.value.interval) : 1;
      },
      r.now);
  ASSERT_TRUE(configure);
  EXPECT_TRUE(r.RunUntil([&interval] { return interval != 0; }));
  EXPECT_EQ(interval, 501U);

  // ReportUptime of the second service: the host serves, the device calls.
  EXPECT_TRUE(r.host.device()
                  .ReportUptime()
                  .Serve([](const ReportUptimeRequest&,
                            Reply<ReportUptimeResponse> reply) -> Status {
                    return reply.ok(ReportUptimeResponse{.uptime = from_ms(42)})
                               ? Status::Ok
                               : Status::Busy;
                  })
                  .ok());
  std::uint64_t uptime = 0;
  const auto asked = r.device.device().ReportUptime().Call(
      ReportUptimeRequest{},
      [&uptime](const Outcome<ReportUptimeResponse>& o) {
        uptime = o.ok() ? millis(o.value.uptime) : 1;
      },
      r.now);
  ASSERT_TRUE(asked);
  EXPECT_TRUE(r.RunUntil([&uptime] { return uptime != 0; }));
  EXPECT_EQ(uptime, 42U);

  // ReplayReadings: the host serves a reply stream of three readings, the device collects
  // it.
  TPP_SKIP_WITHOUT_STREAMING();
  std::optional<StreamReply<ReplayReadingsResponse>> out;
  std::uint32_t sent = 0;
  EXPECT_TRUE(host_thermo.ReplayReadings()
                  .Serve([&out](Incoming<ReplayReadingsRequest>& in,
                                StreamReply<ReplayReadingsResponse> reply) -> Status {
                    if (in.step == Step::Start) {
                      out = reply;
                    }
                    return Status::Ok;
                  })
                  .ok());
  std::vector<std::int32_t> items;
  Rpc end = Rpc::Unknown;
  const auto replay = dev_thermo.ReplayReadings().Call(
      ReplayReadingsRequest{.count = 3},
      [&items](Incoming<ReplayReadingsResponse>& in) -> Status {
        items.push_back(in.value->reading.centi_celsius);
        return Status::Ok;
      },
      [&end](Rpc s) { end = s; }, r.now);
  ASSERT_TRUE(replay);
  EXPECT_TRUE(r.RunUntil([&] {
    while (out && sent < 3 &&
           out
               ->send(ReplayReadingsResponse{
                   .reading = {.centi_celsius = 100 + static_cast<std::int32_t>(sent)}})
               .ok()) {
      ++sent;
    }
    if (out && sent == 3 && out->finish().ok()) {
      out.reset();
    }
    return end != Rpc::Unknown;
  }));
  EXPECT_TRUE(end == Rpc::Ok);
  EXPECT_EQ(items, (std::vector<std::int32_t>{100, 101, 102}));
}

}  // namespace
}  // namespace tpp_test::svc
