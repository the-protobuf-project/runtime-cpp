// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/minigtest/gtest_main.cc main() for the CMake build without
 * googletest. @ingroup link_tests */
#include "gtest/gtest.h"

/// Runs every test of the program; 0 when all passed.
int main(int argc, char** argv) {
  testing::InitGoogleTest(&argc, argv);
  return testing::internal::RunAll();
}
