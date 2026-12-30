// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/lose_order_rig.h The helpers of lose_order_test.cc: a link that
 * is busy when the session is lost (a served call, a call, an acknowledged publish and a
 * PING in flight), a spy that probes what the application can still do from each callback
 * of the loss, and the checks of what it saw and of the timers after it.
 * @ingroup link_tests */
#ifndef TPP_LINK_TESTS_CALLS_LOSE_ORDER_RIG_H_
#define TPP_LINK_TESTS_CALLS_LOSE_ORDER_RIG_H_

#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/calls/rig.h"

namespace tpp_test {

const Bytes kBody = {0x08, 0xD0, 0x0F};  ///< The payload of the calls and of the reply.
/// A REQUEST on channel 1, call 1, deadline 60000 ms; the handler keeps it (Handling).
const char* const kServed =
    "12110021"
    "0100"
    "E0D403"
    "08D00F";
const std::int32_t kUnset = 12345;  ///< What a probe holds before it is written.

/// What one callback of the loss tried.
struct Probe {
  /** @{ */ std::int32_t
      reply = kUnset,
      publish = kUnset, call = kUnset,
      ping = kUnset;  ///< What reply, publish, call and ping answered. /** @} */
  /// The state of the link.
  std::uint32_t state = 99;
};

/// The result of a publish or a PING: logged, and given to the spy of the test like the
/// result of a call.
inline void Done(void* u, const tpp_link_result* r) {
  CallRig* rig = static_cast<CallRig*>(u);
  rig->log.push_back("done");
  if (rig->in_result) {
    rig->in_result(*rig, *r);
  }
}

/// An acknowledged publish on channel 3.
inline std::int32_t PublishAcked(CallRig& r) {
  tpp_link_publish_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.channel = 3;
  a.id = 32;
  a.flags = TPP_LINK_PUB_ACK;
  a.user = &r;
  a.on_result = &Done;
  return tpp_link_publish(r.l(), &a, r.now);
}

/// Every callback (result or event) of the loss writes what the application can still do
/// into probes.
inline void Spy(CallRig& r, std::vector<Probe>* probes) {
  const auto probe = [probes](CallRig& g) {
    Probe p;
    std::uint32_t id = 0;
    p.reply = g.Reply(1, 0, kBody);
    p.publish = PublishAcked(g);
    p.call = g.Call(2, 33, 5000, kBody, &id);
    p.ping = tpp_link_ping(g.l(), nullptr, nullptr, g.now);
    p.state = tpp_link_get_state(g.l());
    probes->push_back(p);
  };
  r.in_result = [probe](CallRig& g, const tpp_link_result&) { probe(g); };
  r.in_event = [probe](CallRig& g, const tpp_link_event&) { probe(g); };
}

/// Open, with a served call (call 1, Handling), a call of mine, an acknowledged publish
/// and a PING in flight, all taken.
inline void BusyOpen(CallRig& r) {
  r.Open();
  ASSERT_EQ(r.Rx(kServed), TPP_LINK_OK);
  ASSERT_EQ(r.Tx(), "201000") << "the final ACK of the REQUEST; the call stays Handling";
  std::uint32_t id = 0;
  ASSERT_EQ(r.Call(2, 33, 50000, kBody, &id), TPP_LINK_OK);
  ASSERT_EQ(PublishAcked(r), TPP_LINK_OK);
  ASSERT_EQ(tpp_link_ping(r.l(), &r, &Done, r.now), TPP_LINK_OK);
  for (int i = 0; i < 3; ++i) {
    ASSERT_NE(r.Tx(), "-");
  }
  r.log.clear();
}

/// The loss is over: every probe saw an empty world and a closed session.
inline void ExpectEmptyWorld(const std::vector<Probe>& probes, std::size_t at_least) {
  ASSERT_GE(probes.size(), at_least);
  for (const Probe& p : probes) {
    EXPECT_EQ(p.reply, TPP_LINK_E_NOT_FOUND)
        << "the served call was cleared before the first report";
    EXPECT_EQ(p.publish, TPP_LINK_E_NOT_OPEN);
    EXPECT_EQ(p.call, TPP_LINK_E_NOT_OPEN);
    EXPECT_EQ(p.ping, TPP_LINK_E_NOT_OPEN);
    EXPECT_NE(p.state, static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
    EXPECT_NE(p.state, static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
  }
}

/// After the loss only the new state needs timers: none in CLOSED; in HELLO each deadline
/// is a HELLO of the repeat schedule and nothing else happens.
inline void ExpectOnlyNewTimers(CallRig& r, bool closed) {
  const std::uint32_t retransmits = r.Count(&tpp_link_counters::retransmits);
  const std::uint32_t expired = r.Count(&tpp_link_counters::calls_expired);
  if (closed) {
    EXPECT_EQ(tpp_link_next_deadline(r.l()), TPP_LINK_NO_DEADLINE);
    EXPECT_EQ(r.Tx(), "-");
    return;
  }
  const std::size_t logged = r.log.size();
  ASSERT_EQ(r.Tx().substr(0, 1), "0") << "the HELLO of the new attempt is taken now";
  std::uint64_t last = r.now;
  const std::uint64_t gap[5] = {500, 1000, 2000, 4000, 4000};
  for (const std::uint64_t g : gap) {
    const std::uint64_t d = tpp_link_next_deadline(r.l());
    ASSERT_EQ(d, last + g) << "a timer of the old session would show here";
    r.At(d);
    EXPECT_EQ(r.Tx().substr(0, 1), "0") << "only HELLOs are sent";
    last = d;
  }
  EXPECT_EQ(r.log.size(), logged) << "no completion and no event after the loss";
  EXPECT_EQ(r.Count(&tpp_link_counters::retransmits), retransmits)
      << "no retransmission of the old session";
  EXPECT_EQ(r.Count(&tpp_link_counters::calls_expired), expired)
      << "no deadline of the old session";
}

}  // namespace tpp_test

#endif  // TPP_LINK_TESTS_CALLS_LOSE_ORDER_RIG_H_
