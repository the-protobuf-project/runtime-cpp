// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/cpp/face_test.cc The C++ face against the C core: scenarios 1, 6,
 * 9 and 11 of tests.md section 3, driven once by the C updater of the scenarios and once
 * by an updater written against tpp::updates::Updates, with a recorder between the core
 * and the platform. The two runs must end in the same state and make the same calls to
 * the platform in the same order. The rig is in face_test_host.hpp (the C++ updater) and
 * face_test_rig.hpp (the two runs and their comparison). @ingroup updates_tests */
#include <gtest/gtest.h>

#include "updates/tests/cpp/face_test_rig.hpp"

namespace face_test {
namespace {

TEST(Face, Scenario1PlainUpdate) {
  Same(1);
}
TEST(Face, Scenario6SessionLostAtEachFifthChunk) {
  Same(6);
}
TEST(Face, Scenario9ResetInTheTrial) {
  Same(9);
}
TEST(Face, Scenario11CancelInDownloading) {
  Same(11);
}

}  // namespace
}  // namespace face_test
