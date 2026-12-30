// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/nimble/layout_test.cc The codes of NimBLE as the
 * port reads them (layout.h), against the numbers of host/ble_hs.h. The bytes of the
 * advertising data, the UUIDs, the MTU arithmetic and the cut of a write are tested once,
 * in link/drivers/bluetooth/test/layout_test.cc. No expected value is made by the code
 * under test. @ingroup link_stacks */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/platforms/stacks/bluetooth/nimble/layout.h"
#include "tpp/link/codes.h"

namespace {

TEST(NimbleLayout, NotifiedMapsTheCodesOfNimble) {
  // The numbers are those of host/ble_hs.h: EAGAIN 1, ENOMEM 6, EBUSY 15, ENOMEM_EVT 20,
  // ESTALLED 31.
  EXPECT_EQ(tpp_nimble_notified(0), TPP_LINK_OK);
  for (const int no_buffer : {1, 6, 15, 20, 31}) {
    EXPECT_EQ(tpp_nimble_notified(no_buffer), TPP_LINK_E_WOULD_BLOCK);
  }
  // Everything else is a failure: EALREADY 2, EINVAL 3, ENOTCONN 7, EAPP 9, EREJECT 16,
  // ETIMEOUT 13, an ATT error (0x100 + 0x0F), an HCI error (0x200 + 0x0D), a negative.
  for (const int failure : {2, 3, 7, 9, 13, 16, 0x10F, 0x20D, -1}) {
    EXPECT_EQ(tpp_nimble_notified(failure), TPP_LINK_E_IO);
  }
}

TEST(NimbleLayout, TerminatedMapsTheCodesOfGapTerminate) {
  EXPECT_EQ(tpp_nimble_terminated(0), TPP_LINK_OK);
  EXPECT_EQ(tpp_nimble_terminated(2),
            TPP_LINK_OK);  // EALREADY: it ends already, DISCONNECTED follows
  EXPECT_EQ(tpp_nimble_terminated(7), TPP_LINK_E_BAD_STATE);  // ENOTCONN: nothing follows
  EXPECT_EQ(tpp_nimble_terminated(15), TPP_LINK_E_IO);
  EXPECT_EQ(tpp_nimble_terminated(0x20C), TPP_LINK_E_IO);
}

TEST(NimbleLayout, ReasonNamesTheCodesOfADisconnect) {
  // NimBLE gives 0x200 + the HCI code (BLE_HS_HCI_ERR); the HCI codes are those of the
  // Core Specification, Vol 1, Part F, section 1.3.
  EXPECT_STREQ(tpp_nimble_reason_name(0), "none");
  EXPECT_STREQ(tpp_nimble_reason_name(0x208), "supervision timeout");  // 0x08
  EXPECT_STREQ(tpp_nimble_reason_name(0x213),
               "remote user terminated");  // 0x13: the phone ended it
  EXPECT_STREQ(tpp_nimble_reason_name(0x216),
               "local host terminated");  // 0x16: tpp_bt_port_disconnect
  EXPECT_STREQ(tpp_nimble_reason_name(0x206),
               "pin or key missing");  // 0x06: the phone's bond is not ours
  EXPECT_STREQ(tpp_nimble_reason_name(0x23D), "mic failure");  // 0x3D
  EXPECT_STREQ(tpp_nimble_reason_name(0x23E),
               "failed to establish");  // 0x3E, the 0x3e of the first run's "Reattempt
                                        // advertising"
  // Not an HCI code of the table, a host code (ETIMEOUT 13), an ATT code (0x100 + 0x0F),
  // and values outside every range.
  for (const int other : {0x201, 13, 0x10F, 0x300, 0x2FF, 1, -1}) {
    EXPECT_STREQ(tpp_nimble_reason_name(other), "other");
  }
}

}  // namespace
