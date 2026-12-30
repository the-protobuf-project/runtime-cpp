// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/parser_files_test.cc Tests of the vector files of the
 * shared repository: every file that is run parses, and every file is listed in
 * vectors.bzl (VECTOR_FILES or NOT_RUN). @ingroup link_tests */
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "gtest/gtest.h"
#include "link/tests/vectors/parser/parser.h"

namespace linkvec {
namespace {

// The files of the vectors: LINKVEC_FILES (paths) and LINKVEC_LISTED (the names the BUILD
// files run), separated by spaces.
std::vector<std::string> Words(const char* name) {
  std::vector<std::string> out;
  const char* value = std::getenv(name);
  std::istringstream in(value != nullptr ? value : "");
  std::string w;
  while (in >> w) {
    out.push_back(w);
  }
  return out;
}

// True when the file is in LINKVEC_NOT_RUN (vectors.bzl, NOT_RUN): protected sessions,
// which this grammar does not have.
bool NotRun(const std::string& path) {
  const std::size_t slash = path.rfind('/');
  const std::string base = slash == std::string::npos ? path : path.substr(slash + 1);
  for (const std::string& name : Words("LINKVEC_NOT_RUN")) {
    if (name == base) {
      return true;
    }
  }
  return false;
}

TEST(Parser, EveryVectorFileParsesWithoutError) {
  const std::vector<std::string> files = Words("LINKVEC_FILES");
  ASSERT_TRUE(!files.empty());
  for (const std::string& path : files) {
    if (NotRun(path)) {
      continue;
    }
    File f;
    ParseError e;
    const bool ok = ParseFile(path, &f, &e);
    if (!ok) {
      std::fprintf(stderr, "%s\n", e.Format().c_str());
    }
    EXPECT_TRUE(ok);
    EXPECT_FALSE(f.cases.empty());
  }
}

TEST(Parser, EveryVectorFileIsListedForARun) {
  const std::vector<std::string> files = Words("LINKVEC_FILES");
  const std::vector<std::string> listed = Words("LINKVEC_LISTED");
  EXPECT_EQ(files.size(), listed.size() + Words("LINKVEC_NOT_RUN").size());
  for (const std::string& path : files) {
    if (NotRun(path)) {
      continue;
    }
    const std::size_t slash = path.rfind('/');
    const std::string base = slash == std::string::npos ? path : path.substr(slash + 1);
    bool found = false;
    for (const std::string& name : listed) {
      found = found || name == base;
    }
    if (!found) {
      std::fprintf(stderr, "%s is not in link/tests/vectors/vectors.bzl (VECTOR_FILES)\n",
                   base.c_str());
    }
    EXPECT_TRUE(found);
  }
}

}  // namespace
}  // namespace linkvec
