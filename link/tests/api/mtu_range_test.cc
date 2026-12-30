// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/api/mtu_range_test.cc The unit size at its extremes (spec.md
 * section 4.2, api.md section 2): a unit far above 65535 is refused by init and by
 * tpp_link_set_mtu before any size is computed, so nothing wraps (the unit is kept in 16
 * bits, wire_unit_size and the frame buffer in 32); the largest unit, 65535, gives the
 * sizes that the formulas give, with no wrap, and the usable packet size is the unit
 * (minus the CRC trailer of a datagram binding). @ingroup link_tests */
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/support/features.h"
#include "link/tests/support/support.h"
#include "tpp/link.h"
#include "tpp/link/core/data/channel/chan_tx.h"

namespace {

using tpp_test::Config;
using tpp_test::Link;

constexpr std::uint32_t kCrcDatagram =
    TPP_LINK_T_BOUNDARIES;  // not intact, not ordered: Link adds the trailer
constexpr std::uint32_t kStream = 0;
const std::uint32_t kTooLarge[] = {65536U,      65539U,      65540U,
                                   0x10014U,    0x1000000U,  0x7FFFFFFFU,
                                   0x80000000U, 0xFFFFFFECU, 0xFFFFFFFFU};

// Init, state_size and wire_unit_size refuse a configuration with unit mtu, and init
// leaves *out null.
void ExpectRefused(std::uint32_t flags, std::uint32_t mtu) {
  tpp_link_config c = Config(flags);
  c.mtu = mtu;
  EXPECT_EQ(tpp_link_state_size(&c), 0U) << mtu;
  EXPECT_EQ(tpp_link_wire_unit_size(&c), 0U) << mtu;
  alignas(8) std::uint8_t memory[8] = {};
  tpp_link* l = reinterpret_cast<tpp_link*>(memory);
  EXPECT_EQ(tpp_link_init(memory, sizeof memory, &c, &l), TPP_LINK_E_INVALID_ARGUMENT)
      << mtu;
  EXPECT_EQ(l, nullptr);
}

TEST(MtuRange, InitRefusesAUnitAbove65535OnEveryDatagramBinding) {
  for (const std::uint32_t mtu : kTooLarge) {
    ExpectRefused(tpp_test::kBle, mtu);
    ExpectRefused(kCrcDatagram, mtu);
  }
}

TEST(MtuRange, InitRefusesAUnitAbove65535OnAStreamBinding) {
  TPP_SKIP_WITHOUT_STREAM();
  for (const std::uint32_t mtu : kTooLarge) {
    ExpectRefused(kStream, mtu);
  }
}

TEST(MtuRange, TheLargestUnitGivesTheSizesOfTheFormulasWithoutWrapping) {
  tpp_link_config c = Config(tpp_test::kBle);
  c.mtu = 65535;
  EXPECT_EQ(tpp_link_wire_unit_size(&c), 65535U);
  EXPECT_NE(tpp_link_state_size(&c), 0U);
  c = Config(kCrcDatagram);
  c.mtu = 65535;
  EXPECT_EQ(tpp_link_wire_unit_size(&c), 65535U)
      << "a datagram: the unit, trailer included";
  if (tpp_test::kStreamBuilt) {
    c = Config(kStream);
    c.mtu = 65535;
    const std::uint32_t n =
        65535U + 4U;  // the packet and the CRC trailer, then Fmax = n + ceil(n / 254),
                      // the extra 00 and the delimiter
    EXPECT_EQ(tpp_link_wire_unit_size(&c), 1U + (n + (n + 253U) / 254U) + 1U);
    EXPECT_GT(tpp_link_wire_unit_size(&c), 65535U);
  }
}

// A link of config c; the unit size it has is read through the smallest poll_send buffer
// that is not refused as too small.
std::uint32_t UnitOf(tpp_link* l) {
  std::vector<std::uint8_t> buf(70000);
  std::uint32_t n = 0;
  std::uint32_t
      lo = 0,
      hi = 70000;  // the smallest cap that is not BUFFER_TOO_SMALL lies in (lo, hi]
  while (hi - lo > 1) {
    const std::uint32_t mid = (lo + hi) / 2;
    (tpp_link_poll_send(l, buf.data(), mid, &n, 0) == TPP_LINK_E_BUFFER_TOO_SMALL ? lo
                                                                                  : hi) =
        mid;
  }
  return hi;
}

TEST(MtuRange, SetMtuRefusesAUnitAbove65535AndChangesNothing) {
  tpp_link_config c = Config(tpp_test::kBle);
  c.mtu = 65535;
  Link big(c);
  ASSERT_TRUE(big.ok());
  Link small;
  ASSERT_TRUE(small.ok());
  for (const std::uint32_t mtu : kTooLarge) {
    EXPECT_EQ(tpp_link_set_mtu(big.get(), mtu, 0), TPP_LINK_E_INVALID_ARGUMENT) << mtu;
    EXPECT_EQ(tpp_link_set_mtu(small.get(), mtu, 0), TPP_LINK_E_INVALID_ARGUMENT) << mtu;
  }
  EXPECT_EQ(UnitOf(big.get()), 65535U) << "not wrapped to a small unit";
  EXPECT_EQ(UnitOf(small.get()), 20U);
  EXPECT_EQ(tpp_link_set_mtu(small.get(), 65535, 0), TPP_LINK_OK);
  EXPECT_EQ(UnitOf(small.get()), 65535U);
  EXPECT_EQ(tpp_link_set_mtu(big.get(), 20, 0), TPP_LINK_OK);
  EXPECT_EQ(UnitOf(big.get()), 20U);
}

TEST(MtuRange, TheUsablePacketSizeIsTheUnitMinusTheTrailerOfADatagramBinding) {
  struct Case {
    std::uint32_t flags, mtu, usable;
  };
  for (const Case k :
       {Case{tpp_test::kBle, 65535, 65535}, Case{kCrcDatagram, 65535, 65531},
        Case{kCrcDatagram, 24, 20}, Case{tpp_test::kBle, 20, 20}}) {
    tpp_link_config c = Config(k.flags);
    c.mtu = k.mtu;
    Link link(c);
    ASSERT_TRUE(link.ok());
    std::uint32_t size = 0;
    EXPECT_EQ(tpp_link_chtx_packet_size(link.get(), &size), TPP_LINK_OK);
    EXPECT_EQ(size, k.usable) << k.flags << " " << k.mtu;
    EXPECT_EQ(tpp_link_set_mtu(link.get(), 0xFFFFFFFFU, 0), TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_EQ(tpp_link_chtx_packet_size(link.get(), &size), TPP_LINK_OK);
    EXPECT_EQ(size, k.usable) << "a refused unit size changes nothing";
  }
}

}  // namespace
