// The 64-bit clock of plain FreeRTOS (ticks.h, api.md section 7.1) over a fake tick source: exact across the wrap of the 32-bit count and across its half turns, with the
// calls as far apart as 2^31 - 1 ticks, when another caller publishes a half turn between the word and the tick count, and the conversion to milliseconds at three tick rates.
#include <cstdint>

#include "gtest/gtest.h"

extern "C" {
/// Sets the widening to its start (no half-period seen).
void tpp_ticks_probe_reset(void);
/// The widening of the count ticks, as the kernel's clock gives it.
std::uint64_t tpp_ticks_probe_widen(std::uint32_t ticks);
/// The same, when another caller widens the later count (the half turn that the first count has not reached) after this call has read its count, before it goes on.
std::uint64_t tpp_ticks_probe_widen_overtaken(std::uint32_t ticks, std::uint32_t later);
/// The milliseconds of ticks at hz ticks per second.
std::uint64_t tpp_ticks_probe_ms(std::uint64_t ticks, std::uint32_t hz);
}

namespace {

constexpr std::uint64_t kHalf = std::uint64_t{1} << 31;

/// Widens the count that the kernel would show after true_ticks ticks since its start (a count that starts at 0).
std::uint64_t Widen(std::uint64_t true_ticks) { return tpp_ticks_probe_widen(static_cast<std::uint32_t>(true_ticks)); }

// One tick at a time across the wrap of the 32 bits and across the two half turns on each side of it.
TEST(Ticks, TheCountIsExactAcrossTheWrapOfThe32Bits) {
  tpp_ticks_probe_reset();
  for (std::uint64_t boundary = kHalf; boundary <= 4 * kHalf; boundary += kHalf) {
    ASSERT_EQ(Widen(boundary - kHalf / 2), boundary - kHalf / 2) << "half a half-period before the boundary " << boundary;
    for (std::uint64_t t = boundary - 300; t <= boundary + 300; ++t) {
      ASSERT_EQ(Widen(t), t) << "true ticks " << t;
    }
  }
}

// Calls as far apart as the contract allows (less than 2^31 ticks): the count follows through 5 wraps of the 32 bits.
TEST(Ticks, CallsAlmostHalfAPeriodApartAreFollowed) {
  tpp_ticks_probe_reset();
  std::uint64_t t = 0;
  for (int i = 0; i < 20; ++i) {
    t += kHalf - 1;
    ASSERT_EQ(Widen(t), t) << "call " << i;
  }
  EXPECT_GT(t, 9 * kHalf) << "past four wraps of the 32 bits";
}

// A start of the kernel with a tick count just below the wrap (configINITIAL_TICK_COUNT, as in the QEMU test): the first call is in the upper half and counts from there.
TEST(Ticks, TheFirstCallMayBeInTheUpperHalf) {
  tpp_ticks_probe_reset();
  EXPECT_EQ(tpp_ticks_probe_widen(0xFFFFFED4U), 0xFFFFFED4ULL);
  EXPECT_EQ(tpp_ticks_probe_widen(0xFFFFFFFFU), 0xFFFFFFFFULL);
  EXPECT_EQ(tpp_ticks_probe_widen(0U), 0x100000000ULL) << "the wrap of the 32 bits is one more tick";
  EXPECT_EQ(tpp_ticks_probe_widen(1000U), 0x1000003E8ULL);
}

// Another task or an interrupt handler runs a whole widening of a later count (past a half turn) just after this call has read the tick count: the word that it
// published is ahead of the count that this call holds, and the call must not take it for a new half turn (it would add 2^31 ticks). It returns its own count.
TEST(Ticks, ACallThatIsOvertakenReturnsItsOwnCountAndCountsAHalfTurnOnce) {
  tpp_ticks_probe_reset();
  EXPECT_EQ(Widen(kHalf - 1), kHalf - 1);
  EXPECT_EQ(tpp_ticks_probe_widen_overtaken(static_cast<std::uint32_t>(kHalf - 1), static_cast<std::uint32_t>(kHalf + 5)), kHalf - 1);
  EXPECT_EQ(Widen(kHalf + 6), kHalf + 6);
  EXPECT_EQ(tpp_ticks_probe_widen_overtaken(static_cast<std::uint32_t>(2 * kHalf - 1), static_cast<std::uint32_t>(2 * kHalf + 5)), 2 * kHalf - 1);
  EXPECT_EQ(Widen(2 * kHalf + 6), 2 * kHalf + 6);
}

// The conversion: exact against the product, with no overflow far above 2^32 ticks, at 1000, 100 and 32768 ticks per second.
TEST(Ticks, MillisecondsAtThreeTickRates) {
  EXPECT_EQ(tpp_ticks_probe_ms(123456789, 1000), 123456789ULL);
  EXPECT_EQ(tpp_ticks_probe_ms(0x100000000ULL, 1000), 0x100000000ULL) << "one tick is one millisecond, over the wrap too";
  EXPECT_EQ(tpp_ticks_probe_ms(0x100000000ULL, 100), 0x100000000ULL * 10);
  EXPECT_EQ(tpp_ticks_probe_ms(99, 100), 990U);
  EXPECT_EQ(tpp_ticks_probe_ms(32768, 32768), 1000U);
  EXPECT_EQ(tpp_ticks_probe_ms(1, 32768), 0U) << "rounds down";
  EXPECT_EQ(tpp_ticks_probe_ms(32767, 32768), 999U);
  const std::uint64_t big = std::uint64_t{1} << 45;  // 35 years at 32768 ticks per second is about 2^45 ticks
  __extension__ typedef unsigned __int128 Wide;  // not in ISO C++
  const Wide exact = static_cast<Wide>(big) * 1000 / 32768;
  EXPECT_EQ(tpp_ticks_probe_ms(big, 32768), static_cast<std::uint64_t>(exact));
}

// The clock as the port gives it at 1000 ticks per second: one millisecond for each tick across the wrap, never back, never a jump.
TEST(Ticks, MillisecondsNeverGoBackAcrossTheWrap) {
  tpp_ticks_probe_reset();
  const std::uint64_t start = (std::uint64_t{1} << 32) - 3000;
  ASSERT_EQ(Widen(kHalf), kHalf);  // the word has seen the first half turn
  std::uint64_t last = tpp_ticks_probe_ms(Widen(start), 1000);
  for (std::uint64_t t = start + 1; t < start + 6000; ++t) {
    const std::uint64_t now = tpp_ticks_probe_ms(Widen(t), 1000);
    ASSERT_EQ(now, last + 1) << "true ticks " << t;
    last = now;
  }
}

}  // namespace
