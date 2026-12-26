// The nonce source of the hosts: the operating system's generator, never 0, a different value from call to call, no state kept.
#include <cstdint>
#include <set>

#include "gtest/gtest.h"
#include "link/drivers/shared/nonce.h"
#include "tpp/link.h"

namespace {

TEST(HostNonce, IsNeverZeroAndDiffersFromCallToCall) {
  std::set<std::uint32_t> seen;
  for (int i = 0; i < 1000; ++i) {
    const std::uint32_t n = tpp_host_nonce(nullptr);
    EXPECT_NE(n, 0U);
    seen.insert(n);
  }
  EXPECT_GE(seen.size(), 998U);  // a repeat of 32 random bits in 1000 draws is about one in nine thousand
}

TEST(HostNonce, IgnoresItsUserPointerAndHasTheTypeOfTheConfiguration) {
  tpp_link_config c = {};
  c.nonce = tpp_host_nonce;  // the type of config.nonce
  int user = 0;
  EXPECT_NE(c.nonce(&user), 0U);
  EXPECT_EQ(user, 0);
}

}  // namespace
