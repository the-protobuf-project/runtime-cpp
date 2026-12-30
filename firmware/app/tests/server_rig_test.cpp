// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/server_rig_test.cpp server_rig_test.cpp: a Server over a real
 * session with the host of the tests: the lamp's Switch served through LifeCheck and a
 * check of the test, the hook counted. The rule of each life state and the chain without
 * a link: server_test.cpp. @ingroup fw_app */
#include <gtest/gtest.h>

#include <optional>

#include "rig.hpp"

namespace {

namespace fv = fwtest::v1;
using tpp::link::Rpc;

bool g_refuse = false;  ///< The test asks RefuseWhenAsked to refuse.

/// The second check of the test: refuses while g_refuse is set. @return ResourceExhausted
/// while refusing, else Ok
Rpc RefuseWhenAsked(const tpp::fw::CallCtx& /*ctx*/) {
  return g_refuse ? Rpc::ResourceExhausted : Rpc::Ok;
}

/// The method Switch, as a generator would describe it (link.lock: id 35).
constexpr tpp::fw::MethodDesc kSwitch{.id = fv::link::kSwitch.id,
                                      .name = "fwtest.v1.Lamp.Switch"};

/// The lamp of the tests with Switch served by a Server, not by AppBase::answer.
struct ServedLamp : fv::LampApp<ServedLamp> {
  std::optional<tpp::fw::Server<2>> server;  ///< Made in bind, in place: no heap.
  int runs = 0;                              ///< Runs of the hook.

  /// The service, the server with its two checks, Switch, and the start of the server.
  /// @param conn the link @param runner the runner @return Ok, or why not
  // In place of the generated bind.
  // NOLINTBEGIN(bugprone-derived-method-shadowing-base-method)
  tpp::link::Status bind(tpp::link::Connection conn, tpp::fw::Runner& runner) {
    // NOLINTEND(bugprone-derived-method-shadowing-base-method)
    const fv::link::Lamp service = fv::link::Lamp::Use(conn, fv::link::Lamp::Codecs{});
    if (!service.status()) {
      return service.status();
    }
    server.emplace(conn, runner);
    tpp::link::Status st = server->use(tpp::fw::LifeCheck);
    if (st) {
      st = server->use(RefuseWhenAsked);
    }
    if (st) {
      st = server->serve(service.Switch(), kSwitch,
                         [this](const fv::SwitchRequest& q, fv::State& s) {
                           ++runs;
                           parts.led.set(q.on);
                           s.on = parts.led.is_on();
                           return Rpc::Ok;
                         });
    }
    return st ? server->start() : st;
  }
};

/// A switch of the lamp from the host. @param r the rig @param on the state asked for
/// @return how the call ended
Rpc Switch(tpp_fw_test::Rig<ServedLamp>& r, bool on) {
  r.host.answer = {};
  if (!r.host.switch_lamp(on, r.now)) {
    return Rpc::Unavailable;
  }
  return r.RunAnswer() ? r.host.answer.status : Rpc::DeadlineExceeded;
}

TEST(ServerRig, ServesSwitchWhenRunningAndTheHookRunsOncePerCall) {
  tpp::fw::sim::reset();
  g_refuse = false;
  tpp_fw_test::Rig<ServedLamp> r;
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  EXPECT_EQ(Switch(r, true), Rpc::Ok);
  EXPECT_TRUE(r.host.answer.on);
  EXPECT_EQ(tpp::fw::sim::level(fv::kLedPin), 1);
  EXPECT_EQ(Switch(r, false), Rpc::Ok);
  EXPECT_EQ(r.app.runs, 2);
}

TEST(ServerRig, ACheckThatRefusesIsTheAnswerAndTheHookNeverRuns) {
  tpp::fw::sim::reset();
  g_refuse = true;
  tpp_fw_test::Rig<ServedLamp> r;
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  for (int i = 0; i < 3; ++i) {
    EXPECT_EQ(Switch(r, true), Rpc::ResourceExhausted);
  }
  EXPECT_EQ(r.app.runs, 0);
  EXPECT_EQ(tpp::fw::sim::level(fv::kLedPin), 0);
  g_refuse = false;
  EXPECT_EQ(Switch(r, true), Rpc::Ok);
  EXPECT_EQ(r.app.runs, 1);
}

}  // namespace
