// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/cpp/face_test_rig.hpp The second half of the rig of face_test.cc: a scenario run once with the C updater and once with the C++ one (face_test_host.hpp), recorded, and the
 * comparison of the two outcomes. @ingroup updates_tests */
#ifndef UPDATES_TESTS_CPP_FACE_TEST_RIG_HPP_
#define UPDATES_TESTS_CPP_FACE_TEST_RIG_HPP_

#include <cstdint>
#include <cstdio>
#include <cstring>

#include <gtest/gtest.h>

#include "updates/tests/cpp/face_test_host.hpp"

namespace face_test {

/// What a run ends with: the result, the state, the restores, the image that runs and the records kept.
struct Outcome {
  std::uint32_t result = 0, state = 0, restores = 0, running_new = 0;  ///< The result of the updater, the state, the restores, 1 when the new image runs.
  std::uint64_t hash = 0;                                              ///< The hash of the calls to the platform.
  std::uint32_t count = 0, kept[REC_KEPT] = {};                        ///< The calls to the platform, and the first of them.
};

/// The outcome of a run: its result, state, restores and the image that runs.
inline Outcome Take(std::uint32_t result) {
  Outcome o;
  const tpp_updates_status st = scen_status(&S);
  o.result = result, o.state = st.state, o.restores = S.restores, o.running_new = static_cast<std::uint32_t>(scen_running_new(&S));
  o.hash = Log.hash, o.count = Log.count;
  std::memcpy(o.kept, Log.kept, sizeof o.kept);
  scen_invariants(&S, "face");
  scen_free(&S);
  return o;
}

/// Runs scenario r with the C updater, recording every call to the platform.
inline Outcome ViaC(const run_def& r) {
  scen_wrap = rec_wrap;
  rec_start(&Log);
  EXPECT_EQ(run_setup(&S, &r, FAKE_BOOT_ESP, 1024), 0);
  return Take(scen_host(&S));
}

/// Runs scenario r with the C++ updater, recording every call to the platform.
inline Outcome ViaCpp(const run_def& r) {
  Updates u;
  scen_wrap = rec_wrap;
  rec_start(&Log);
  EXPECT_EQ(run_configure(&S, &r, FAKE_BOOT_ESP, 1024), 0);
  EXPECT_TRUE(Restart(u, TPP_UPDATES_RESET_POWER_ON, true));
  return Take(Host(u));
}

/// The scenarios of tests.md section 3 by their numbers: 1 plain, 6 a session lost at each fifth chunk, 9 a reset in the trial, 11 a cancel in DOWNLOADING.
inline void Same(std::uint32_t number) {
  const run_def& r = kRuns[number - 1];
  const Outcome c = ViaC(r), cpp = ViaCpp(r);
  EXPECT_EQ(c.result, static_cast<std::uint32_t>(SCEN_ENDED)) << r.name;
  EXPECT_EQ(cpp.result, c.result) << r.name;
  EXPECT_EQ(cpp.state, c.state) << r.name;
  EXPECT_EQ(cpp.running_new, c.running_new) << r.name;
  EXPECT_EQ(cpp.restores, c.restores) << r.name;
  EXPECT_EQ(cpp.count, c.count) << "calls to the platform, " << r.name;
  EXPECT_EQ(cpp.hash, c.hash) << "the sequence of calls to the platform, " << r.name;
  for (std::uint32_t i = 0; i < c.count && i < REC_KEPT; ++i) {
    ASSERT_EQ(cpp.kept[i], c.kept[i]) << "call " << i << " of " << r.name;
  }
  std::printf("scenario %u (%s): %u calls to the platform, hash %016llx, the same through the C++ face\n", number, r.name, c.count,
              static_cast<unsigned long long>(c.hash));
  scen_wrap = nullptr;
}

}  // namespace face_test

#endif  // UPDATES_TESTS_CPP_FACE_TEST_RIG_HPP_
