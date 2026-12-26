// The pure parts of the NimBLE port, against bytes written by hand from the Bluetooth Core Specification (Vol 3 Part C section 11 and the Core Specification
// Supplement, part A: an AD structure is a length byte that counts the type and the data, the type, the data; a UUID is sent least significant byte first) and from
// the UUIDs of spec.md section 4.6. No expected value is made by the code under test.
#include <cstdint>
#include <cstring>

#include "gtest/gtest.h"
#include "link/platforms/stacks/bluetooth/nimble/layout.h"
#include "tpp/link/codes.h"

namespace {

// E4112112-D52A-4AB3-9147-E635778DED59, read backwards byte by byte.
constexpr std::uint8_t kService[16] = {0x59, 0xED, 0x8D, 0x77, 0x35, 0xE6, 0x47, 0x91, 0xB3, 0x4A, 0x2A, 0xD5, 0x12, 0x21, 0x11, 0xE4};
// F3925508-CCE0-4D66-94C5-053AB5B0AA8B
constexpr std::uint8_t kToDevice[16] = {0x8B, 0xAA, 0xB0, 0xB5, 0x3A, 0x05, 0xC5, 0x94, 0x66, 0x4D, 0xE0, 0xCC, 0x08, 0x55, 0x92, 0xF3};
// 491670C2-B484-46EC-A10E-B152F4391578
constexpr std::uint8_t kFromDevice[16] = {0x78, 0x15, 0x39, 0xF4, 0x52, 0xB1, 0x0E, 0xA1, 0xEC, 0x46, 0x84, 0xB4, 0xC2, 0x70, 0x16, 0x49};

TEST(NimbleLayout, TheUuidsAreInTheOrderOfTheAir) {
  EXPECT_EQ(std::memcmp(tpp_nimble_uuid_service, kService, 16), 0);
  EXPECT_EQ(std::memcmp(tpp_nimble_uuid_to_device, kToDevice, 16), 0);
  EXPECT_EQ(std::memcmp(tpp_nimble_uuid_from_device, kFromDevice, 16), 0);
}

TEST(NimbleLayout, AdvertisingDataIsFlagsAndTheCompleteListOfOne128BitUuid) {
  // 02 01 06: Flags, LE General Discoverable and BR/EDR not supported; 11 07 <16 bytes>: 17 bytes follow the length, type 0x07.
  const std::uint8_t want[21] = {0x02, 0x01, 0x06, 0x11, 0x07, 0x59, 0xED, 0x8D, 0x77, 0x35, 0xE6, 0x47, 0x91, 0xB3, 0x4A, 0x2A, 0xD5, 0x12, 0x21, 0x11, 0xE4};
  std::uint8_t out[TPP_NIMBLE_ADV_MAX];
  std::memset(out, 0xEE, sizeof out);
  EXPECT_EQ(tpp_nimble_adv_data(out), 21u);
  EXPECT_EQ(std::memcmp(out, want, 21), 0);
  EXPECT_EQ(out[21], 0xEE);   // nothing past the 21 bytes
  EXPECT_TRUE(21u <= TPP_NIMBLE_ADV_MAX);
}

TEST(NimbleLayout, ScanResponseIsTheCompleteLocalName) {
  std::uint8_t out[TPP_NIMBLE_ADV_MAX];
  std::memset(out, 0xEE, sizeof out);
  const std::uint8_t one[3] = {0x02, 0x09, 'L'};   // the length counts the type and the name
  EXPECT_EQ(tpp_nimble_scan_response("L", 1, out), 3u);
  EXPECT_EQ(std::memcmp(out, one, 3), 0);
  EXPECT_EQ(out[3], 0xEE);
  const std::uint8_t name[8] = {0x07, 0x09, 'l', 'i', 'n', 'k', '-', '1'};
  EXPECT_EQ(tpp_nimble_scan_response("link-1", 6, out), 8u);
  EXPECT_EQ(std::memcmp(out, name, 8), 0);
  EXPECT_EQ(tpp_nimble_scan_response("link-1extra", 6, out), 8u);   // only len bytes are used
}

TEST(NimbleLayout, TheLongestNameFillsThe31BytesAndOneMoreIsRefused) {
  const char name[] = "abcdefghijklmnopqrstuvwxyz012";   // 29 bytes
  std::uint8_t out[TPP_NIMBLE_ADV_MAX];
  EXPECT_EQ(tpp_nimble_scan_response(name, 29, out), 31u);
  EXPECT_EQ(out[0], 30);
  EXPECT_EQ(out[1], 0x09);
  EXPECT_EQ(std::memcmp(out + 2, name, 29), 0);
  std::memset(out, 0xEE, sizeof out);
  EXPECT_EQ(tpp_nimble_scan_response("abcdefghijklmnopqrstuvwxyz0123", 30, out), 0u);
  EXPECT_EQ(tpp_nimble_scan_response("x", 0, out), 0u);
  EXPECT_EQ(tpp_nimble_scan_response(nullptr, 3, out), 0u);
  for (std::uint8_t b : out) {
    EXPECT_EQ(b, 0xEE);   // a refusal writes nothing
  }
}

TEST(NimbleLayout, ThePreferredMtuIsTheUnitPlusTheHeaderWithinTheLimitsOfAtt) {
  EXPECT_EQ(tpp_nimble_preferred_mtu(244), 247);   // runtime-kotlin asks for max_unit + 3
  EXPECT_EQ(tpp_nimble_preferred_mtu(514), 517);
  EXPECT_EQ(tpp_nimble_preferred_mtu(20), 23);
  EXPECT_EQ(tpp_nimble_preferred_mtu(0), 23);      // the default ATT_MTU is the least that ATT allows
  EXPECT_EQ(tpp_nimble_preferred_mtu(515), 517);
  EXPECT_EQ(tpp_nimble_preferred_mtu(0xFFFFFFFFu), 517);
}

TEST(NimbleLayout, TheUnitIsTheMtuLessTheHeaderCappedAndAtLeast20) {
  EXPECT_EQ(tpp_nimble_unit(23, 244), 20u);    // ATT_MTU 23 gives 20: the unit of a new connection
  EXPECT_EQ(tpp_nimble_unit(247, 244), 244u);
  EXPECT_EQ(tpp_nimble_unit(517, 244), 244u);  // the cap wins
  EXPECT_EQ(tpp_nimble_unit(517, 514), 514u);
  EXPECT_EQ(tpp_nimble_unit(200, 514), 197u);
  EXPECT_EQ(tpp_nimble_unit(24, 244), 21u);
  EXPECT_EQ(tpp_nimble_unit(22, 244), 20u);    // never below 20
  EXPECT_EQ(tpp_nimble_unit(3, 244), 20u);
  EXPECT_EQ(tpp_nimble_unit(0, 244), 20u);     // no connection: ATT_MTU 0
  EXPECT_EQ(tpp_nimble_unit(247, 100), 100u);
}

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

TEST(NimbleLayout, AWriteIsNeverCutInItsLength) {
  std::uint32_t copy = 99;
  EXPECT_EQ(tpp_nimble_write_split(20, 244, &copy), 20);
  EXPECT_EQ(copy, 20u);
  EXPECT_EQ(tpp_nimble_write_split(244, 244, &copy), 244);
  EXPECT_EQ(copy, 244u);
  EXPECT_EQ(tpp_nimble_write_split(245, 244, &copy), 245);   // longer than the record keeps: the true length, the first 244 bytes
  EXPECT_EQ(copy, 244u);
  EXPECT_EQ(tpp_nimble_write_split(517, 514, &copy), 517);
  EXPECT_EQ(copy, 514u);
  EXPECT_EQ(tpp_nimble_write_split(0, 244, &copy), 0);
  EXPECT_EQ(copy, 0u);
  EXPECT_EQ(tpp_nimble_write_split(70000, 514, &copy), 65535);   // a record's len is 16 bits
  EXPECT_EQ(copy, 514u);
}

}  // namespace
