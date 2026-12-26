// The codes of NimBLE as the port reads them (layout.h), against the numbers of host/ble_hs.h. The bytes of the advertising data, the UUIDs, the MTU arithmetic and the
// cut of a write are tested once, in link/drivers/bluetooth/test/layout_test.cc. No expected value is made by the code under test.
#include <cstdint>

#include "gtest/gtest.h"
#include "link/platforms/stacks/bluetooth/nimble/layout.h"
#include "tpp/link/codes.h"

namespace {

TEST(NimbleLayout, NotifiedMapsTheCodesOfNimble) {
  // The numbers are those of host/ble_hs.h: EAGAIN 1, ENOMEM 6, EBUSY 15, ENOMEM_EVT 20, ESTALLED 31.
  EXPECT_EQ(tpp_nimble_notified(0), TPP_LINK_OK);
  for (int no_buffer : {1, 6, 15, 20, 31}) {
    EXPECT_EQ(tpp_nimble_notified(no_buffer), TPP_LINK_E_WOULD_BLOCK);
  }
  // Everything else is a failure: EALREADY 2, EINVAL 3, ENOTCONN 7, EAPP 9, EREJECT 16, ETIMEOUT 13, an ATT error (0x100 + 0x0F), an HCI error (0x200 + 0x0D), a negative.
  for (int failure : {2, 3, 7, 9, 13, 16, 0x10F, 0x20D, -1}) {
    EXPECT_EQ(tpp_nimble_notified(failure), TPP_LINK_E_IO);
  }
}

TEST(NimbleLayout, TerminatedMapsTheCodesOfGapTerminate) {
  EXPECT_EQ(tpp_nimble_terminated(0), TPP_LINK_OK);
  EXPECT_EQ(tpp_nimble_terminated(2), TPP_LINK_OK);            // EALREADY: it ends already, DISCONNECTED follows
  EXPECT_EQ(tpp_nimble_terminated(7), TPP_LINK_E_BAD_STATE);   // ENOTCONN: nothing follows
  EXPECT_EQ(tpp_nimble_terminated(15), TPP_LINK_E_IO);
  EXPECT_EQ(tpp_nimble_terminated(0x20C), TPP_LINK_E_IO);
}

}  // namespace
