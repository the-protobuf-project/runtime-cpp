// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/selftest/selftest_util.h selftest_util.h: helpers of the
 * runner self-tests: run a small inline vector against the fake core. @ingroup link_tests
 */
#ifndef TPP_TESTS_VEC_SELFTEST_UTIL_H_
#define TPP_TESTS_VEC_SELFTEST_UTIL_H_

#include <cstdio>
#include <string>
#include <vector>

#include "link/tests/vectors/harness/driver.h"
#include "link/tests/vectors/harness/fake_core.h"
#include "link/tests/vectors/parser/parser.h"

namespace linkvec {

/** Runs the cases of body (the text after the "linkvec 1" line, which is line 1 of the
 * file "demo.linkvec"). */
inline std::vector<Outcome> RunText(const std::string& body) {
  File file;
  ParseError error;
  if (!ParseText("linkvec 1\n" + body, "demo.linkvec", &file, &error)) {
    std::fprintf(stderr, "parse error in a self-test: %s\n", error.Format().c_str());
    return {};
  }
  return RunCases(file, "", fake::FakeFrame());
}

/** True when body has exactly one case and it passed. */
inline bool Passed(const std::string& body) {
  const std::vector<Outcome> o = RunText(body);
  return o.size() == 1 && o[0].passed;
}

/** The failure message of the only case of body; "PASSED OR NOT PARSED" when it passed or
 * did not parse. */
inline std::string Failed(const std::string& body) {
  const std::vector<Outcome> o = RunText(body);
  return o.size() == 1 && !o[0].passed ? o[0].message : "PASSED OR NOT PARSED";
}

/** True when text contains part. */
inline bool Has(const std::string& text, const std::string& part) {
  const bool found = text.find(part) != std::string::npos;
  if (!found) {
    std::fprintf(stderr, "'%s' not found in: %s\n", part.c_str(), text.c_str());
  }
  return found;
}

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_SELFTEST_UTIL_H_
