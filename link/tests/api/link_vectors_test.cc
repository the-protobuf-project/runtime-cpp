// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/api/link_vectors_test.cc Proves the tpp_link dependency is wired:
 * every file of
 * @tpp_link//vectors:vectors given on the command line opens and is not empty.
 * @ingroup link_tests */
#include <cstdio>

/// Checks that each vector file named on the command line opens and is not empty; 0 when
/// all do, 1 when none is given or one does not.
// NOLINTNEXTLINE(misc-const-correctness): main's argv must stay char** for the C runtime.
int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "no vector files given\n");
    return 1;
  }
  for (int i = 1; i < argc; ++i) {
    std::FILE* f = std::fopen(argv[i], "rb");
    if (f == nullptr) {
      std::fprintf(stderr, "cannot open %s\n", argv[i]);
      return 1;
    }
    const int first = std::fgetc(f);
    std::fclose(f);
    if (first == EOF) {
      std::fprintf(stderr, "%s is empty\n", argv[i]);
      return 1;
    }
  }
  return 0;
}
