// The pure parts of the BTstack port, against bytes written by hand from the Bluetooth Core Specification (Vol 3 Part C section 11: an AD structure is a length byte that
// counts the type and the data, the type, the data; a UUID is sent least significant byte first), from the UUIDs of spec.md section 4.6 and from the status codes of
// BTstack's bluetooth.h (as numbers). No expected value is made by the code under test.
#include <cstdint>
#include <cstring>

#include "gtest/gtest.h"
#include "link/platforms/stacks/bluetooth/btstack/layout.h"
#include "tpp/link/codes.h"

namespace {

// E4112112-D52A-4AB3-9147-E635778DED59 as BTstack's uuid128 lookups take it (the text order), and as it goes over the air (backwards).
constexpr std::uint8_t kServiceBe[16] = {0xE4, 0x11, 0x21, 0x12, 0xD5, 0x2A, 0x4A, 0xB3, 0x91, 0x47, 0xE6, 0x35, 0x77, 0x8D, 0xED, 0x59};
constexpr std::uint8_t kToDeviceBe[16] = {0xF3, 0x92, 0x55, 0x08, 0xCC, 0xE0, 0x4D, 0x66, 0x94, 0xC5, 0x05, 0x3A, 0xB5, 0xB0, 0xAA, 0x8B};
constexpr std::uint8_t kFromDeviceBe[16] = {0x49, 0x16, 0x70, 0xC2, 0xB4, 0x84, 0x46, 0xEC, 0xA1, 0x0E, 0xB1, 0x52, 0xF4, 0x39, 0x15, 0x78};

TEST(BtstackLayout, TheUuidsAreInTheTextOrderOfBtstacksLookups) {
  EXPECT_EQ(std::memcmp(tpp_btstack_uuid_service, kServiceBe, 16), 0);
  EXPECT_EQ(std::memcmp(tpp_btstack_uuid_to_device, kToDeviceBe, 16), 0);
  EXPECT_EQ(std::memcmp(tpp_btstack_uuid_from_device, kFromDeviceBe, 16), 0);
}

TEST(BtstackLayout, AdvertisingDataIsFlagsAndTheCompleteListOfOne128BitUuid) {
  // 02 01 06: Flags, LE General Discoverable and BR/EDR not supported; 11 07 <16 bytes>: 17 bytes follow the length, type 0x07, the UUID backwards.
  const std::uint8_t want[21] = {0x02, 0x01, 0x06, 0x11, 0x07, 0x59, 0xED, 0x8D, 0x77, 0x35, 0xE6, 0x47, 0x91, 0xB3, 0x4A, 0x2A, 0xD5, 0x12, 0x21, 0x11, 0xE4};
  std::uint8_t out[TPP_BTSTACK_ADV_MAX];
  std::memset(out, 0xEE, sizeof out);
  EXPECT_EQ(tpp_btstack_adv_data(out), 21u);
  EXPECT_EQ(std::memcmp(out, want, 21), 0);
  EXPECT_EQ(out[21], 0xEE);   // nothing past the 21 bytes
}

TEST(BtstackLayout, ScanResponseIsTheCompleteLocalName) {
  std::uint8_t out[TPP_BTSTACK_ADV_MAX];
  std::memset(out, 0xEE, sizeof out);
  const std::uint8_t one[3] = {0x02, 0x09, 'L'};   // the length counts the type and the name
  EXPECT_EQ(tpp_btstack_scan_response("L", 1, out), 3u);
  EXPECT_EQ(std::memcmp(out, one, 3), 0);
  EXPECT_EQ(out[3], 0xEE);
  const std::uint8_t name[8] = {0x07, 0x09, 'l', 'i', 'n', 'k', '-', '1'};
  EXPECT_EQ(tpp_btstack_scan_response("link-1extra", 6, out), 8u);   // only len bytes are used
  EXPECT_EQ(std::memcmp(out, name, 8), 0);
}

TEST(BtstackLayout, TheLongestNameFillsThe31BytesAndOneMoreIsRefused) {
  const char name[] = "abcdefghijklmnopqrstuvwxyz012";   // 29 bytes
  std::uint8_t out[TPP_BTSTACK_ADV_MAX];
  EXPECT_EQ(tpp_btstack_scan_response(name, 29, out), 31u);
  EXPECT_EQ(out[0], 30);
  EXPECT_EQ(out[1], 0x09);
  EXPECT_EQ(std::memcmp(out + 2, name, 29), 0);
  std::memset(out, 0xEE, sizeof out);
  EXPECT_EQ(tpp_btstack_scan_response("abcdefghijklmnopqrstuvwxyz0123", 30, out), 0u);
  EXPECT_EQ(tpp_btstack_scan_response("x", 0, out), 0u);
  EXPECT_EQ(tpp_btstack_scan_response(nullptr, 3, out), 0u);
  for (std::uint8_t b : out) {
    EXPECT_EQ(b, 0xEE);   // a refusal writes nothing
  }
}

TEST(BtstackLayout, ThePreferredMtuIsTheUnitPlusTheHeaderWithinTheLimitsOfAtt) {
  EXPECT_EQ(tpp_btstack_preferred_mtu(244), 247);
  EXPECT_EQ(tpp_btstack_preferred_mtu(514), 517);
  EXPECT_EQ(tpp_btstack_preferred_mtu(20), 23);
  EXPECT_EQ(tpp_btstack_preferred_mtu(0), 23);      // the default ATT_MTU is the least that ATT allows
  EXPECT_EQ(tpp_btstack_preferred_mtu(515), 517);
  EXPECT_EQ(tpp_btstack_preferred_mtu(0xFFFFFFFFu), 517);
}

TEST(BtstackLayout, TheUnitIsTheMtuLessTheHeaderCappedAndAtLeast20) {
  EXPECT_EQ(tpp_btstack_unit(23, 244), 20u);    // ATT_MTU 23 gives 20: the unit of a new connection
  EXPECT_EQ(tpp_btstack_unit(247, 244), 244u);
  EXPECT_EQ(tpp_btstack_unit(517, 244), 244u);  // the cap wins
  EXPECT_EQ(tpp_btstack_unit(517, 514), 514u);
  EXPECT_EQ(tpp_btstack_unit(200, 514), 197u);
  EXPECT_EQ(tpp_btstack_unit(24, 244), 21u);
  EXPECT_EQ(tpp_btstack_unit(22, 244), 20u);    // never below 20
  EXPECT_EQ(tpp_btstack_unit(3, 244), 20u);
  EXPECT_EQ(tpp_btstack_unit(0, 244), 20u);     // no connection: ATT_MTU 0
  EXPECT_EQ(tpp_btstack_unit(247, 100), 100u);
}

TEST(BtstackLayout, TheCccValueSaysWhetherNotificationsAreOn) {
  // Core Specification Vol 3 Part G 3.3.3.3: bit 0 notifications, bit 1 indications; little endian, 2 bytes.
  const std::uint8_t on[2] = {0x01, 0x00}, off[2] = {0x00, 0x00}, both[2] = {0x03, 0x00}, indicate[2] = {0x02, 0x00}, high[2] = {0x00, 0x01};
  EXPECT_EQ(tpp_btstack_notifications_on(on, 2), 1u);
  EXPECT_EQ(tpp_btstack_notifications_on(off, 2), 0u);
  EXPECT_EQ(tpp_btstack_notifications_on(both, 2), 1u);
  EXPECT_EQ(tpp_btstack_notifications_on(indicate, 2), 0u);   // Link does not use indications
  EXPECT_EQ(tpp_btstack_notifications_on(high, 2), 0u);
  EXPECT_EQ(tpp_btstack_notifications_on(on, 1), 1u);         // a short write: the first byte
  EXPECT_EQ(tpp_btstack_notifications_on(on, 0), 0u);
  EXPECT_EQ(tpp_btstack_notifications_on(nullptr, 2), 0u);
}

TEST(BtstackLayout, NotifiedMapsTheStatusOfAttServerNotify) {
  // bluetooth.h: BTSTACK_BUSY 0x55, BTSTACK_MEMORY_ALLOC_FAILED 0x56, BTSTACK_ACL_BUFFERS_FULL 0x57, ERROR_CODE_MEMORY_CAPACITY_EXCEEDED 0x07, ERROR_CODE_CONTROLLER_BUSY 0x3A.
  EXPECT_EQ(tpp_btstack_notified(0), TPP_LINK_OK);
  for (std::uint32_t no_buffer : {0x55u, 0x56u, 0x57u, 0x07u, 0x3Au}) {
    EXPECT_EQ(tpp_btstack_notified(no_buffer), TPP_LINK_E_WOULD_BLOCK);
  }
  // ERROR_CODE_UNKNOWN_CONNECTION_IDENTIFIER 0x02, ERROR_CODE_COMMAND_DISALLOWED 0x0C, ERROR_CODE_HARDWARE_FAILURE 0x03, an unknown code.
  for (std::uint32_t failure : {0x02u, 0x0Cu, 0x03u, 0xFFu, 0x100u}) {
    EXPECT_EQ(tpp_btstack_notified(failure), TPP_LINK_E_IO);
  }
}

TEST(BtstackLayout, RequestedMapsTheStatusOfTheRequestForCanSendNow) {
  EXPECT_EQ(tpp_btstack_requested(0), TPP_LINK_OK);
  EXPECT_EQ(tpp_btstack_requested(0x02), TPP_LINK_E_BAD_STATE);   // the connection is gone: nothing follows
  EXPECT_EQ(tpp_btstack_requested(0x0C), TPP_LINK_E_BAD_STATE);   // a request is pending already
  EXPECT_EQ(tpp_btstack_requested(0x57), TPP_LINK_E_IO);
  EXPECT_EQ(tpp_btstack_requested(0x03), TPP_LINK_E_IO);
}

}  // namespace
