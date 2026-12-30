// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/remembered_test.cpp remembered_test.cpp: a field of the
 * message Remembered over a power loss: a number, a message and a text; another shape,
 * another size and damaged bytes; the wear rule; C. @ingroup fw_app */
#include "app_c_remembered_owner.h"
#include "gtest/gtest.h"
#include "tpp/firmware.hpp"
#include "tpp/firmware/app/app_c.hpp"
#include "tpp/hw_sim.hpp"
#include "tpp/hw_sim_store.hpp"

using namespace tpp::fw;

namespace {
constexpr std::uint32_t kKey = kFirstRememberedKey + 1;  ///< The key of the first field.
constexpr std::uint32_t kShape = 0x1234;                 ///< The shape of today.

/// A message, with padding, as nanopb makes them.
struct Pair {
  bool on = false;     ///< A flag.
  std::int32_t n = 0;  ///< A number.
};

/// A device that remembers one field of type T. The chip is not reset.
template <class T> struct Desk {
  std::uint64_t now = 1000;  ///< The clock.
  Runner runner;             ///< The runner.
  Store store;               ///< The store.
  Remembered<T> field;       ///< What is tested.
  /// Starts and loads.
  explicit Desk(std::uint32_t shape = kShape) : field(store, kKey, shape) {
    field.load(runner);
    (void)runner.start(now);
  }
  /// The time passes, a round every millisecond.
  void Run(std::uint32_t ms) {
    for (const std::uint64_t end = now + ms; now < end;) {
      runner.run_due(++now);
    }
  }
};

/// Stores 7 and cuts the power.
void Seven() {
  sim::reset();
  {
    Desk<std::int32_t> d;
    d.field.keep(7);
    d.Run(2100);
    EXPECT_FALSE(d.field.waiting());
  }
  sim::power_loss();
}
/// The number that a device with this shape finds, or -1.
std::int32_t Stored(std::uint32_t shape = kShape) {
  std::int32_t n = -1;
  const Desk<std::int32_t> d(shape);
  (void)d.field.get(n);
  return n;
}

TEST(Remembered, ComesBackAndIsForgotten) {
  Seven();
  EXPECT_EQ(Stored(), 7);
  {
    Desk<std::int32_t> d;
    d.field.forget();
    std::int32_t n = 5;
    EXPECT_FALSE(d.field.get(n));
    EXPECT_EQ(n, 5);
    d.Run(2100);
  }
  sim::power_loss();
  EXPECT_EQ(Stored(), -1);
}

TEST(Remembered, TheNewestValueIsThereBeforeTheFlashHasIt) {
  Seven();
  Desk<std::int32_t> d;
  d.field.keep(8);
  std::int32_t n = 0;
  EXPECT_TRUE(d.field.get(n) && d.field.waiting());
  EXPECT_EQ(n, 8);
}

TEST(Remembered, AnotherShapeOrSizeOrDamagedBytesAreNoValue) {
  Seven();
  EXPECT_EQ(Stored(kShape + 1), -1);
  {
    const Desk<Pair> d;  // the same key and number of the shape, and more bytes
    Pair p;
    EXPECT_FALSE(d.field.get(p));
  }
  EXPECT_EQ(Stored(), 7);  // nothing was written over it
  ASSERT_TRUE(sim::store_damage(kKey, 7));
  EXPECT_EQ(Stored(), -1);
}

TEST(Remembered, ANewShapeTakesThePlaceOfTheOldOne) {
  Seven();
  {
    Desk<std::int32_t> d(kShape + 1);
    d.field.keep(7);  // the same number: still another value, because its shape is
    d.Run(2100);
  }
  sim::power_loss();
  EXPECT_EQ(Stored(), -1);
  EXPECT_EQ(Stored(kShape + 1), 7);
}

TEST(Remembered, AMessageAndATextComeBack) {
  sim::reset();
  {
    Desk<Pair> d;
    d.field.keep({true, 9});
    d.Run(2100);
  }
  {
    const Desk<Pair> d;
    Pair p;
    ASSERT_TRUE(d.field.get(p));
    EXPECT_TRUE(p.on && p.n == 9);
  }
  sim::reset();
  Desk<char[9]> d;
  char text[9] = {'a', 'b', 0, 'x', 'x', 'x', 'x', 'x', 'x'};
  d.field.keep(text);
  d.Run(2100);
  const std::uint32_t steps = sim::store_steps();
  text[4] = 'y';  // behind the end: the same text
  d.field.keep(text);
  d.Run(20000);
  EXPECT_EQ(sim::store_steps(), steps);
  char back[9] = "zzzzzzzz";
  ASSERT_TRUE(d.field.get(back));
  EXPECT_EQ(std::memcmp(back, "ab\0\0\0\0\0\0", 9), 0);
}

TEST(Remembered, ItIsWrittenAsSeldomAsAKeptValue) {
  sim::reset();
  Desk<std::int32_t> d;
  std::uint32_t writes = 0, last = 0;
  for (int i = 1; i <= 60000; ++i) {
    if (i % 3000 == 0) {
      d.field.keep(i);
    }
    d.Run(1);
    if (sim::store_steps() != last) {
      ++writes;
    }
    last = sim::store_steps();
  }
  EXPECT_GE(writes, 4u);
  EXPECT_LE(writes, 7u);
}

TEST(Remembered, BeforeTheLoadNothingHappens) {
  sim::reset();
  Store store;
  Remembered<std::int32_t> f(store, kKey, kShape);
  f.keep(3);
  f.forget();
  std::int32_t n = 1;
  EXPECT_FALSE(f.get(n) || f.waiting());
}

TEST(Remembered, InC) {
  sim::reset();
  Desk<std::int32_t> d;
  Remembered<char[9]> label(d.store, kKey + 1, kShape);
  label.load(d.runner);
  const keeper k{CHandle(d.field), CHandle(label)};
  EXPECT_EQ(keeper_speed(&k), -1);
  EXPECT_EQ(keeper_keep(&k, 4, "12345678"), 0);
  EXPECT_EQ(keeper_speed(&k), 4);
  EXPECT_EQ(keeper_keep(&k, 5, "123456789"),
            TPP_LINK_E_INVALID_ARGUMENT);  // too long: the text stays
  char text[9]{};
  EXPECT_TRUE(tpp_fw_remembered_get(&k.label, text, sizeof text));
  EXPECT_STREQ(text, "12345678");
  EXPECT_FALSE(tpp_fw_remembered_get(&k.label, text, 8));
  EXPECT_EQ(tpp_fw_remembered_keep_text(&k.speed, "1"), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_fw_remembered_forget(&k.speed), 0);
  EXPECT_EQ(keeper_speed(&k), -1);
  const tpp_fw_remembered none{};
  EXPECT_FALSE(tpp_fw_remembered_get(&none, text, sizeof text) ||
               tpp_fw_remembered_get(nullptr, text, sizeof text) ||
               tpp_fw_remembered_get(&k.label, nullptr, 9));
  EXPECT_EQ(tpp_fw_remembered_keep(&none, text, 9), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_fw_remembered_forget(&none), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
