// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/hub/wire_test.cc Two real links over a wire in memory: the device end
 * has a hub with two services, the host end is a plain link. An id that no attached
 * service takes is answered UNKNOWN_ID on the wire (the status UNIMPLEMENTED at the
 * caller), messages and requests reach their owners whatever the order of attach, and the
 * events of the core reach every service and the hook of the application once each, the
 * hook last. @ingroup link_tests */
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "link/drivers/memory/connect.h"
#include "link/tests/hub/rig.h"
#include "link/tests/hub/wire_rig.h"
#include "link/tests/support/counters.h"
#include "link/tests/support/features.h"
#include "link/tests/support/support.h"

namespace {

TEST(HubWire, AMessageReachesItsOwnerAndAnIdOfNoServiceIsUnknownIdOnTheWire) {
  Outcome one, two, none;  // before the ends: a call still open when they close ends
                           // UNAVAILABLE and writes its outcome
  Ends e;
  e.Run(50);
  ASSERT_EQ(tpp_link_get_state(tpp_link_conn_link(&e.host_conn)),
            static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  e.Publish(32, &one);
  e.Publish(34, &two);
  e.Publish(37, &none);  // the sixth id of the table: a removed one, no service has it
  EXPECT_TRUE(one.done);
  EXPECT_EQ(one.status, 0U);
  EXPECT_EQ(two.status, 0U);
  EXPECT_EQ(none.status,
            static_cast<std::uint32_t>(
                TPP_LINK_STATUS_UNIMPLEMENTED));  // UNKNOWN_ID on the wire is
                                                  // UNIMPLEMENTED for the caller
  EXPECT_EQ(e.Count(&tpp_link_counters::refused_unknown_id),
            tpp_test::kCountersBuilt
                ? 1U
                : 0U);  // the ACK status is UNKNOWN_ID, not NO_HANDLER or MALFORMED
  EXPECT_EQ(e.Count(&tpp_link_counters::refused_no_handler) +
                e.Count(&tpp_link_counters::refused_malformed),
            0U);
  EXPECT_EQ(e.s1.model.got, (std::vector<std::uint32_t>{32}));
  EXPECT_EQ(e.s2.model.got, (std::vector<std::uint32_t>{34}));
  EXPECT_EQ(e.s1.model.asked,
            (std::vector<std::uint32_t>{
                32, 37}));  // s2 is first in the list: it takes 34, so s1 was not asked
  EXPECT_EQ(e.s2.model.asked, (std::vector<std::uint32_t>{32, 34, 37}));
}

TEST(HubWire, ARequestReachesItsOwnerWhichRepliesLaterAndAnUnknownIdIsUnimplemented) {
  TPP_SKIP_WITHOUT_CALLS();
  Outcome served, other, none;  // before the ends: a call still open when they close ends
                                // UNAVAILABLE and writes its outcome
  Ends e;
  e.Run(50);
  e.Call(33, &served);
  ASSERT_EQ(e.s1.model.got.size(), 1U);  // the call id of the request
  const std::uint8_t body = 0xAB;
  ASSERT_EQ(tpp_link_reply(tpp_link_conn_link(&e.dev_conn), e.s1.model.got[0], 0, &body,
                           1, e.now),
            TPP_LINK_OK);
  e.Run(20);
  e.Call(35, &other);
  e.Call(37, &none);
  EXPECT_TRUE(served.done);
  EXPECT_EQ(served.status, 0U);
  EXPECT_EQ(served.payload, (std::vector<std::uint8_t>{0xAB}));
  EXPECT_FALSE(other.done);  // reached s2, which has not replied: the call is still open
  ASSERT_EQ(e.s2.model.got.size(), 1U);
  ASSERT_EQ(tpp_link_reply(tpp_link_conn_link(&e.dev_conn), e.s2.model.got[0], 0, nullptr,
                           0, e.now),
            TPP_LINK_OK);
  e.Run(20);
  EXPECT_TRUE(other.done);
  EXPECT_EQ(other.status, 0U);
  EXPECT_EQ(none.status, static_cast<std::uint32_t>(TPP_LINK_STATUS_UNIMPLEMENTED));
  EXPECT_EQ(e.Count(&tpp_link_counters::refused_unknown_id),
            tpp_test::kCountersBuilt ? 1U : 0U);
  EXPECT_EQ(e.Count(&tpp_link_counters::refused_no_handler), 0U);
}

TEST(HubWire, TheEventsOfTheCoreReachEveryServiceAndTheHookOnceEachTheHookLast) {
  Ends e;
  e.Run(50);
  tpp_link_conn_close(&e.host_conn);  // the CLOSE reaches the device: EV_LOST
  e.Run(20);
  const auto count = [&](const std::string& what) {
    return std::count(e.log.begin(), e.log.end(), what);
  };
  EXPECT_EQ(count("s2:1"), 1);  // OPEN
  EXPECT_EQ(count("s1:1"), 1);
  EXPECT_EQ(count("hook:1"), 1);
  EXPECT_EQ(count("s2:2"), 1);  // LOST
  EXPECT_EQ(count("s1:2"), 1);
  EXPECT_EQ(count("hook:2"), 1);
  for (const char* code :
       {"1", "2"}) {  // service s2, then s1, then the hook: three entries in a row
    const auto hook = std::find(e.log.begin(), e.log.end(), std::string("hook:") + code);
    ASSERT_GE(hook - e.log.begin(), 2);
    EXPECT_EQ(*(hook - 1), std::string("s1:") + code);
    EXPECT_EQ(*(hook - 2), std::string("s2:") + code);
  }
}

}  // namespace
