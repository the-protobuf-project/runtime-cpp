// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/listener_test.cpp listener_test.cpp: what a service of the
 * library hears from the runner: its own records, the events of the link, a round in
 * every state, and the time it asks for. @ingroup fw_core */
#include "rig.hpp"
#include "tpp/firmware/parts/probe.hpp"

using tpp::fw::Life;
using tpp::fw::Record;
using tpp_fw_test::Rig;
namespace sim = tpp::fw::sim;

namespace {
/// Counts what it hears.
struct Ear final : tpp::fw::RunnerListener {
  int records = 0, opens = 0, losses = 0, rounds = 0;  ///< How often each was heard.
  std::uint64_t want = UINT64_MAX;                     ///< What next() answers.
  void record(const Record&) override {
    ++records;
  }
  void link_event(const tpp::link::Event& e) override {
    opens += e.code == tpp::link::Ev::Open ? 1 : 0;
    losses += e.code == tpp::link::Ev::Lost ? 1 : 0;
  }
  void round(std::uint64_t) override {
    ++rounds;
  }
  std::uint64_t next() const override {
    return want;
  }
  void stopping() override {}
};

TEST(Listener, HearsItsRecordsTheLinkAndEachRound) {
  sim::reset();
  Rig<> r;
  Ear ear;
  r.runner.listen(ear);
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  EXPECT_EQ(ear.opens, 1);
  EXPECT_GT(ear.rounds, 0);
  ASSERT_EQ(tpp::fw::Runner::post_c(&r.runner, tpp::fw::kListenerRecord | 5u, 1), 0);
  ASSERT_TRUE(
      r.runner.post(Record{5, 1}).ok());  // the application's own: not for the listener
  r.RunFor(1);
  EXPECT_EQ(ear.records, 1);
  r.host.Close();
  ASSERT_TRUE(r.RunUntil([&] { return ear.losses == 1; }, 60000));
  EXPECT_EQ(r.runner.life(), Life::LinkLost);
}

TEST(Listener, TheRunnerComesBackWhenItAsks) {
  sim::reset();
  Rig<> r;
  Ear ear;
  r.runner.listen(ear);
  ASSERT_TRUE(r.StartWithoutLink());
  EXPECT_EQ(r.runner.run_due(r.now), UINT64_MAX);
  ear.want = r.now + 40;
  EXPECT_EQ(r.runner.run_due(r.now + 1), r.now + 40);
}

TEST(Listener, WithoutOneItsRecordsAreDropped) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.Start(false));
  ASSERT_EQ(tpp::fw::Runner::post_c(&r.runner, tpp::fw::kListenerRecord | 0xFFFFu, 1), 0);
  r.RunFor(5);
  EXPECT_EQ(r.runner.life(), Life::LinkWait);
}

TEST(Probe, AsksThePartAndAPartWithoutAStatusIsFine) {
  sim::reset();
  const tpp::fw::Wire wire{"led", 99,   tpp::fw::Role::Output, tpp::fw::Active::High,
                           0,     false};  // no such pin
  tpp::fw::Led led(wire);
  const tpp::fw::PartProbe probe = tpp::fw::Probe("led", led);
  EXPECT_EQ(probe.status(probe.part), 0);
  (void)led.start();
  EXPECT_NE(probe.status(probe.part), 0);
  const int plain = 0;
  EXPECT_EQ(tpp::fw::Probe("plain", plain).status(&plain), 0);
}

}  // namespace
