// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/btstack/layout_test.cc The status codes of
 * BTstack as the port reads them (layout.h), against the numbers of BTstack's
 * bluetooth.h. The bytes of the advertising data, the UUIDs, the MTU arithmetic and the
 * CCC decoding are tested once, in link/drivers/bluetooth/test/layout_test.cc. No
 * expected value is made by the code under test. @ingroup link_stacks */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/platforms/stacks/bluetooth/btstack/layout.h"
#include "tpp/link/codes.h"

namespace {

TEST(BtstackLayout, NotifiedMapsTheStatusOfAttServerNotify) {
  // bluetooth.h: BTSTACK_BUSY 0x55, BTSTACK_MEMORY_ALLOC_FAILED 0x56,
  // BTSTACK_ACL_BUFFERS_FULL 0x57, ERROR_CODE_MEMORY_CAPACITY_EXCEEDED 0x07,
  // ERROR_CODE_CONTROLLER_BUSY 0x3A.
  EXPECT_EQ(tpp_btstack_notified(0), TPP_LINK_OK);
  for (std::uint32_t no_buffer : {0x55u, 0x56u, 0x57u, 0x07u, 0x3Au}) {
    EXPECT_EQ(tpp_btstack_notified(no_buffer), TPP_LINK_E_WOULD_BLOCK);
  }
  // ERROR_CODE_UNKNOWN_CONNECTION_IDENTIFIER 0x02, ERROR_CODE_COMMAND_DISALLOWED 0x0C,
  // ERROR_CODE_HARDWARE_FAILURE 0x03, an unknown code.
  for (std::uint32_t failure : {0x02u, 0x0Cu, 0x03u, 0xFFu, 0x100u}) {
    EXPECT_EQ(tpp_btstack_notified(failure), TPP_LINK_E_IO);
  }
}

TEST(BtstackLayout, RequestedMapsTheStatusOfTheRequestForCanSendNow) {
  EXPECT_EQ(tpp_btstack_requested(0), TPP_LINK_OK);
  EXPECT_EQ(tpp_btstack_requested(0x02),
            TPP_LINK_E_BAD_STATE);  // the connection is gone: nothing follows
  EXPECT_EQ(tpp_btstack_requested(0x0C),
            TPP_LINK_E_BAD_STATE);  // a request is pending already
  EXPECT_EQ(tpp_btstack_requested(0x57), TPP_LINK_E_IO);
  EXPECT_EQ(tpp_btstack_requested(0x03), TPP_LINK_E_IO);
}

}  // namespace
