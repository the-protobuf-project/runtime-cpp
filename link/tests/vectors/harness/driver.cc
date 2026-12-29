// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/vectors/harness/driver.cc driver.cc: running a file's cases, printing PASS or FAIL per case, and the command line. @ingroup link_tests */
#include "link/tests/vectors/harness/driver.h"

#include <cstdio>
#include <cstdlib>

#include "link/tests/vectors/parser/parser.h"
#include "link/tests/vectors/runner/runner.h"
#include "link/tests/vectors/harness/sec_harness.h"

namespace linkvec {
namespace {

// A case with "link security=required" cannot run in a binary that has no security harness.
bool NeedsMissingSecurity(const Case& c) {
  return !c.function && c.link.secure && Security() == nullptr;
}

}  // namespace

bool RunCase(const std::string& path, const Case& c, const FrameApi& frame, Failure* failure) {
  if (!c.function) {
    Runner runner(path, c);
    return runner.Run(failure);
  }
  std::string error;
  if (c.steps.size() == 1 && RunFunction(frame, c.steps[0], &error)) {
    return true;
  }
  failure->file = path;
  failure->name = c.name;
  failure->line = c.steps.empty() ? c.line : c.steps[0].line;
  failure->step = c.steps.empty() ? "" : c.steps[0].text;
  failure->message = error.empty() ? "a function case needs exactly one step" : error;
  return false;
}

Outcome RunOne(const File& file, const Case& c, const FrameApi& frame) {
  Outcome o;
  o.name = c.name;
  Failure failure;
  o.passed = RunCase(file.path, c, frame, &failure);
  if (!o.passed) {
    o.message = failure.Format();
  }
  return o;
}

std::vector<Outcome> RunCases(const File& file, const std::string& only, const FrameApi& frame) {
  std::vector<Outcome> outcomes;
  for (const Case& c : file.cases) {
    if (only.empty() || c.name == only) {
      outcomes.push_back(RunOne(file, c, frame));
    }
  }
  return outcomes;
}

void Print(const Outcome& o, std::FILE* out) {
  if (o.passed) {
    std::fprintf(out, "PASS %s\n", o.name.c_str());
  } else {
    std::fprintf(out, "FAIL %s\n  %s\n", o.name.c_str(), o.message.c_str());
  }
  std::fflush(out);
}

int Summary(const std::string& path, int total, int failed, std::FILE* out, int skipped) {
  std::fprintf(out, "%s: %d cases, %d passed, %d failed, %d skipped\n", path.c_str(), total, total - failed - skipped, failed, skipped);
  std::fflush(out);
  return failed;
}

int Report(const std::string& path, const std::vector<Outcome>& outcomes, std::FILE* out) {
  int failed = 0;
  for (const Outcome& o : outcomes) {
    Print(o, out);
    failed += o.passed ? 0 : 1;
  }
  return Summary(path, static_cast<int>(outcomes.size()), failed, out);
}

int RunMain(int argc, char* const* argv, const FrameApi& frame) {
  if (argc < 2 || argc > 3) {
    std::fprintf(stderr, "usage: linkvec_run FILE [CASE]\n");
    return 2;
  }
  const std::string path = argv[1];
  const std::string only = argc == 3 ? argv[2] : "";
  File file;
  ParseError error;
  if (!ParseFile(path, &file, &error)) {
    std::fprintf(stderr, "parse error: %s\n", error.Format().c_str());
    return 1;
  }
  const bool trace = std::getenv("LINKVEC_TRACE") != nullptr;  // names each case on stderr before it runs: finds a crash
  int total = 0;
  int failed = 0;
  int skipped = 0;
  for (const Case& c : file.cases) {
    if (!only.empty() && c.name != only) {
      continue;
    }
    if (trace) {
      std::fprintf(stderr, "RUN %s\n", c.name.c_str());
    }
    ++total;
    if (NeedsMissingSecurity(c)) {  // a protected session in a binary without the option or the provider: said, not passed
      std::fprintf(stdout, "SKIP %s (needs protected sessions: build with --//link:security=true and give TPP_MBEDTLS_DIR)\n", c.name.c_str());
      ++skipped;
      continue;
    }
    const Outcome o = RunOne(file, c, frame);  // printed at once, so that a crash of the core keeps the lines before it
    Print(o, stdout);
    failed += o.passed ? 0 : 1;
  }
  if (total == 0) {
    std::fprintf(stderr, "%s: no case named '%s'\n", path.c_str(), only.c_str());
    return 1;
  }
  return Summary(path, total, failed, stdout, skipped) == 0 ? 0 : 1;
}

}  // namespace linkvec
