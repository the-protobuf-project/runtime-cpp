// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/harness/driver.h driver.h: runs the cases of a parsed file
 * and prints the PASS and FAIL lines of the command-line runner. @ingroup link_tests */
#ifndef TPP_TESTS_VEC_DRIVER_H_
#define TPP_TESTS_VEC_DRIVER_H_

#include <cstdio>
#include <string>
#include <vector>

#include "link/tests/vectors/harness/funcs.h"
#include "link/tests/vectors/parser/model.h"

namespace linkvec {

/** The result of one case. */
struct Outcome {
  /** The case name. */
  std::string name;
  /** True when the case passed. */
  bool passed = false;
  /** When it failed: the one-line failure, "file:line: case NAME: step: expected X,
   * actual Y". */
  std::string message;
};

/** Runs one case of file. */
Outcome RunOne(const File& file, const Case& c, const FrameApi& frame);

/** Runs the cases of file in order (only the one named only when it is not empty) and
 * returns one outcome per case run. */
std::vector<Outcome> RunCases(const File& file, const std::string& only,
                              const FrameApi& frame);

/** Prints "PASS name", or "FAIL name" with the failure below it, and flushes. */
void Print(const Outcome& o, std::FILE* out);

/** Prints the summary line "path: N cases, P passed, F failed, S skipped" (S of the N
 * cases were not run: they need protected sessions) and returns failed. */
int Summary(const std::string& path, int total, int failed, std::FILE* out,
            int skipped = 0);

/** Prints every outcome, then the summary line. Returns the failures. */
int Report(const std::string& path, const std::vector<Outcome>& outcomes, std::FILE* out);

/** The command-line runner: args are FILE and an optional CASE. Returns the exit code: 0
 * all passed, 1 a failure or an error. */
int RunMain(int argc, char* const* argv, const FrameApi& frame);

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_DRIVER_H_
