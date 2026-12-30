// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/messages/status_test.cc The tables of the message layer (spec.md
 * sections 7.3 and 7.5): the final ACK status of a call status, the final status of a
 * handler result, and the report of an own message that ended. @ingroup link_tests */
#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/messages/rig.h"

extern "C" {
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/data/message/messages.h"
}

namespace tpp_test {
namespace {

std::vector<std::uint32_t> g_results;

/// Result callback: keeps the status of each result.
void OnResult(void*, const tpp_link_result* r) {
  g_results.push_back(r->status);
}

TEST(Status, EveryFinalAckStatusMapsAsInSection75) {
  // 0 OK; 1 BUSY RESOURCE_EXHAUSTED; 2 TOO_LARGE and 7 MALFORMED INVALID_ARGUMENT; 3, 4,
  // 6 UNIMPLEMENTED; 5 NOT_OPEN FAILED_PRECONDITION; 8..15 INTERNAL.
  const std::uint32_t expect[16] = {0,  8,  3,  12, 12, 9,  12, 3,
                                    13, 13, 13, 13, 13, 13, 13, 13};
  for (std::uint32_t s = 0; s < 16; ++s) {
    std::uint32_t rpc = 99;
    EXPECT_EQ(tpp_link_msg_status(s, &rpc), TPP_LINK_OK) << s;
    EXPECT_EQ(rpc, expect[s]) << "final ACK status " << s;
  }
  std::uint32_t rpc = 0;
  EXPECT_EQ(tpp_link_msg_status(16, &rpc), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(rpc, 13U) << "a value that is no nibble is reserved: INTERNAL";
  EXPECT_EQ(tpp_link_msg_status(0, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Status, AHandlerResultGivesAFinalStatusAndOnlyAnUnusableOneIsCounted) {
  MsgRig r;
  ASSERT_TRUE(r.ok());
  struct Row {
    std::int32_t result;
    std::uint32_t status;
    std::uint32_t bad;
  };
  const Row rows[] = {{TPP_LINK_OK, 0, 0},
                      {TPP_LINK_E_BUSY, 1, 0},
                      {TPP_LINK_E_UNKNOWN_ID, 3, 0},
                      {TPP_LINK_E_UNSUPPORTED, 4, 0},
                      {TPP_LINK_E_NO_HANDLER, 6, 0},
                      {TPP_LINK_E_INVALID_ARGUMENT, 7, 0},
                      {TPP_LINK_E_TOO_LARGE, 7, 1},
                      {TPP_LINK_E_BAD_STATE, 7, 2},
                      {1, 7, 3}};
  for (const Row& row : rows) {
    std::uint32_t status = 99;
    EXPECT_EQ(tpp_link_ev_answer(r.l(), row.result, &status), TPP_LINK_OK);
    EXPECT_EQ(status, row.status) << row.result;
    EXPECT_COUNT(r, handler_bad_result, row.bad) << row.result;
  }
  EXPECT_COUNT(r, refused_malformed, 0U)
      << "the refused counter is the caller's, as for every refusal";
  EXPECT_EQ(tpp_link_ev_answer(r.l(), 0, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Status, AFinishedAcknowledgedPublishIsReportedOnceWithTheMappedStatus) {
  MsgRig r;
  ASSERT_TRUE(r.ok());
  tpp_link_tx_done d = {};
  d.on_result = &OnResult;
  d.kind = TPP_LINK_KIND_PUBLISH;
  d.ackreq = 1;
  d.status = 6;  // NO_HANDLER
  g_results.clear();
  EXPECT_EQ(tpp_link_msg_tx_done(r.l(), &d), TPP_LINK_OK);
  EXPECT_EQ(g_results, std::vector<std::uint32_t>{12});
  d.on_result = nullptr;  // an acknowledged publish may have no on_result
  EXPECT_EQ(tpp_link_msg_tx_done(r.l(), &d), TPP_LINK_OK);
  d.on_result = &OnResult;
  d.ackreq = 0;  // a best-effort message has no result
  EXPECT_EQ(tpp_link_msg_tx_done(r.l(), &d), TPP_LINK_OK);
  EXPECT_EQ(g_results.size(), 1U);
  d.kind = 9;
  EXPECT_EQ(tpp_link_msg_tx_done(r.l(), &d), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_msg_tx_done(r.l(), nullptr), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Status, ARequestAndAReplyThatEndedGoToTheCallsModules) {
  MsgRig r;
  ASSERT_TRUE(r.ok());
  tpp_link_tx_done d = {};
  d.on_result = &OnResult;
  g_results.clear();
  for (std::uint8_t kind : {static_cast<std::uint8_t>(TPP_LINK_KIND_REQUEST),
                            static_cast<std::uint8_t>(TPP_LINK_KIND_CANCEL),
                            static_cast<std::uint8_t>(TPP_LINK_KIND_REPLY)}) {
    d.kind = kind;
    d.ackreq = 1;
    (void)tpp_link_msg_tx_done(
        r.l(), &d);  // the calls modules are stubs here: what they return is not asserted
  }
  EXPECT_TRUE(g_results.empty())
      << "a call's on_result belongs to the call tables, never to the message layer";
}

}  // namespace
}  // namespace tpp_test
