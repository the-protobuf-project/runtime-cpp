// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/tests/entropy_test.cpp entropy_test.cpp:
 * hw/esp-idf/entropy.c on a computer: who feeds the random numbers, over a fake of Link's
 * two board calls that notes each one. @ingroup fw_hw */
#include <string>

#include "gtest/gtest.h"
#include "tpp/hw_radio.h"

extern "C" {
#include "internal.h"

/// The calls of the board, in order: "+" on, "-" off.
static std::string g_calls;
/// True while the ADC source is on.
static bool g_on;

/// The fake of Link's board call.
void tpp_board_entropy_enable(void) {
  g_calls += '+';
  g_on = true;
}
/// The fake of Link's board call.
void tpp_board_entropy_disable(void) {
  g_calls += '-';
  g_on = false;
}
}

// One test, in the order of a start: the state is that of the chip and cannot be put
// back.
TEST(Entropy, TheAdcFeedsUntilTheRadioStartsAndAgainOnlyWhenTheRadioFailed) {
  tpp_idf_entropy_pause();
  tpp_idf_entropy_resume();
  EXPECT_FALSE(g_on);  // a reading before the start (or with TPP_FW_ENTROPY_ADC off)
                       // turns nothing on
  g_calls.clear();
  tpp_idf_entropy_start();
  tpp_idf_entropy_start();
  EXPECT_EQ(g_calls, "+");
  tpp_idf_entropy_pause();
  EXPECT_FALSE(g_on);  // off while the ADC is read
  tpp_idf_entropy_resume();
  EXPECT_TRUE(g_on);
  tpp_hw_radio_starts();
  EXPECT_FALSE(g_on);  // off before the call returns: the radio starts after it
  tpp_idf_entropy_pause();
  tpp_idf_entropy_resume();
  tpp_idf_entropy_start();
  tpp_hw_radio_starts();
  EXPECT_FALSE(g_on);
  EXPECT_EQ(g_calls.find('+', 3), std::string::npos)
      << g_calls;         // the first three are start, pause and resume
  tpp_hw_radio_failed();  // the radio did not start: the USB socket needs a nonce now
  EXPECT_TRUE(g_on);
  g_calls.clear();
  tpp_hw_radio_failed();
  EXPECT_EQ(g_calls, "");  // no radio is announced: nothing changes
  tpp_idf_entropy_pause();
  EXPECT_FALSE(g_on);
  tpp_idf_entropy_resume();
  EXPECT_TRUE(g_on);
}
