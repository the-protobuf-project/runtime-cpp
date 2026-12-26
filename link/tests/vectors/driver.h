// driver.h: runs the cases of a parsed file and prints the PASS and FAIL lines of the command-line runner.
#ifndef TPP_TESTS_VEC_DRIVER_H_
#define TPP_TESTS_VEC_DRIVER_H_

#include <cstdio>
#include <string>
#include <vector>

#include "funcs.h"
#include "model.h"

namespace linkvec {

/** The result of one case. */
struct Outcome {
  /** The case name. */
  std::string name;
  /** True when the case passed. */
  bool passed = false;
  /** When it failed: the one-line failure, "file:line: case NAME: step: expected X, actual Y". */
  std::string message;
  /** When the case was not run because it is on the list of known disagreements: the reason; then passed is true. */
  std::string skipped;
};

/** Runs one case of file; a case on the list of known disagreements (driver.cc) is not run: passed, and skipped holds the reason. */
Outcome RunOne(const File& file, const Case& c, const FrameApi& frame);

/** Runs the cases of file in order (only the one named only when it is not empty) and returns one outcome per case run. */
std::vector<Outcome> RunCases(const File& file, const std::string& only, const FrameApi& frame);

/** Prints "PASS name", or "FAIL name" with the failure below it, and flushes. */
void Print(const Outcome& o, std::FILE* out);

/** Prints the summary line "path: N cases, P passed, F failed" and returns failed. */
int Summary(const std::string& path, int total, int failed, std::FILE* out);

/** Prints every outcome, then the summary line. Returns the failures. */
int Report(const std::string& path, const std::vector<Outcome>& outcomes, std::FILE* out);

/** The command-line runner: args are FILE and an optional CASE. Returns the exit code: 0 all passed, 1 a failure or an error. */
int RunMain(int argc, char** argv, const FrameApi& frame);

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_DRIVER_H_
