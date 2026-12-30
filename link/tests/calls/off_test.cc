// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/off_test.cc What the core does when calls are built out
 * (TPP_LINK_CALLS=0, link/include/tpp/link/core/state.h): the public functions answer
 * UNSUPPORTED, a REQUEST that arrives is answered UNSUPPORTED (the rule of spec.md
 * section 5.4 step 4 for an unimplemented kind; not specified for this case), a REPLY and
 * a CANCEL find no call and are answered OK (section 7.1). With calls built in every case
 * here is skipped, with a message. @ingroup link_tests */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/calls/rig.h"
#include "link/tests/support/features.h"

namespace tpp_test {
namespace {

const Bytes kBody = {0x08, 0xD0, 0x0F};

TEST(CallsOff, TheThreePublicFunctionsAnswerUnsupported) {
  TPP_SKIP_WITH_CALLS();
  CallRig r;
  ASSERT_TRUE(r.ok());
  r.Open();
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(r.Cancel(1), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(r.Reply(1, 0, kBody), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(r.Tx(), "-") << "nothing was queued";
  EXPECT_TRUE(r.log.empty());
}

TEST(CallsOff, ARequestIsAnsweredUnsupportedAndNeverDelivered) {
  TPP_SKIP_WITH_CALLS();
  CallRig r;
  ASSERT_TRUE(r.ok());
  r.Open();
  EXPECT_EQ(r.Rx("122100210100882708D00F"), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "202400") << "final ACK, channel 2, status 4 UNSUPPORTED";
  EXPECT_TRUE(r.log.empty()) << "the handler did not run";
  EXPECT_COUNT(r, refused_unsupported, 1U);
}

TEST(CallsOff, AReplyAndACancelFindNoCallAndAreAnsweredOk) {
  TPP_SKIP_WITH_CALLS();
  CallRig r;
  ASSERT_TRUE(r.ok());
  r.Open();
  EXPECT_EQ(r.Rx("12220009000008D00F"), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "202000");
  EXPECT_EQ(r.Rx("1223000900"), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "202000");
  EXPECT_TRUE(r.log.empty());
}

}  // namespace
}  // namespace tpp_test
