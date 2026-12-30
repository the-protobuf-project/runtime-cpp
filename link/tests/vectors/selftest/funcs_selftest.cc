// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/selftest/funcs_selftest.cc Self-tests of the function cases
 * (crc, cobs_encode, cobs_decode) against an independent implementation of the frame
 * layer, and the frame vectors run against it: the vectors, the parser and the function
 * runner agree with spec.md 4.3 and 4.4. @ingroup link_tests */
#include <cstdlib>
#include <sstream>

#include "gtest/gtest.h"
#include "link/tests/vectors/selftest/selftest_util.h"

namespace linkvec {
namespace {

TEST(FuncSelf, GoodFunctionCasesPass) {
  EXPECT_TRUE(
      Passed("case a\n  crc prefix=- packet=313233343536373839 -> CBF43926\nend\n"));
  EXPECT_TRUE(
      Passed("case a\n  crc prefix=D4C3B2A144332211 packet=1010072008CC2110901C -> "
             "21C6D121\nend\n"));
  EXPECT_TRUE(Passed("case b\n  cobs_encode 00 -> 0101\nend\n"));
  EXPECT_TRUE(Passed("case b\n  cobs_encode - -> 01\nend\n"));
  EXPECT_TRUE(Passed("case c\n  cobs_decode 0101 -> 00\nend\n"));
  EXPECT_TRUE(Passed("case c\n  cobs_decode 00 -> ERROR\nend\n"));
  EXPECT_TRUE(Passed("case c\n  cobs_decode 05010203 -> ERROR\nend\n"));
  EXPECT_TRUE(
      Passed("case c\n  cobs_decode 0200 -> ERROR\nend\n"));  // a 00 data byte inside a
                                                              // block is an error
  EXPECT_TRUE(Passed("case c\n  cobs_decode 031100 -> ERROR\nend\n"));
  EXPECT_TRUE(Passed("case c\n  cobs_decode 030011 -> ERROR\nend\n"));
}

TEST(FuncSelf, WrongCrcFails) {
  const std::string m =
      Failed("case a\n  crc prefix=- packet=313233343536373839 -> CBF43927\nend\n");
  EXPECT_TRUE(Has(m, "demo.linkvec:3: case a:"));
  EXPECT_TRUE(Has(
      m,
      "tpp_link_crc32_update (prefix, then packet): expected CBF43927, actual CBF43926"));
}

TEST(FuncSelf, WrongCobsFails) {
  EXPECT_TRUE(Has(Failed("case b\n  cobs_encode 00 -> 0100\nend\n"),
                  "tpp_link_cobs_encode: expected 0100, actual 0101"));
  EXPECT_TRUE(Has(Failed("case c\n  cobs_decode 0101 -> 01\nend\n"),
                  "tpp_link_cobs_decode: expected 01, actual 00"));
}

TEST(FuncSelf, ErrorMustBeInvalidArgumentAndBytesMustDecode) {
  EXPECT_TRUE(Has(Failed("case c\n  cobs_decode 0101 -> ERROR\nend\n"),
                  "expected ERROR (INVALID_ARGUMENT(-2)), actual OK(0)"));
  EXPECT_TRUE(Has(Failed("case c\n  cobs_decode 00 -> 00\nend\n"),
                  "expected OK, actual INVALID_ARGUMENT(-2)"));
}

// The file frame.linkvec of the vectors passes against the independent implementation.
TEST(FuncSelf, FrameVectorsPassAgainstTheIndependentImplementation) {
  const char* list = std::getenv("LINKVEC_FILES");
  ASSERT_TRUE(list != nullptr);
  std::istringstream in(list);
  std::string path;
  int found = 0;
  while (in >> path) {
    if (path.size() < 13 || path.compare(path.size() - 13, 13, "frame.linkvec") != 0) {
      continue;
    }
    ++found;
    File file;
    ParseError error;
    ASSERT_TRUE(ParseFile(path, &file, &error));
    for (const Outcome& o : RunCases(file, "", fake::FakeFrame())) {
      if (!o.passed) {
        std::fprintf(stderr, "%s\n", o.message.c_str());
      }
      EXPECT_TRUE(o.passed);
    }
  }
  EXPECT_EQ(found, 1);
}

}  // namespace
}  // namespace linkvec
