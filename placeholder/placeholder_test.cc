#include <cstdint>

#include "gtest/gtest.h"
#include "placeholder/placeholder.hpp"

namespace {

TEST(Placeholder, AddsSmallNumbers) {
  EXPECT_EQ(tpp::placeholder::Add(2U, 3U), 5U);
}

TEST(Placeholder, WrapsOnOverflow) {
  EXPECT_EQ(tpp::placeholder::Add(UINT32_MAX, 2U), 1U);
}

}  // namespace
