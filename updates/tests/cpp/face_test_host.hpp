// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/cpp/face_test_host.hpp The first half of the rig of face_test.cc:
 * the updater of the scenarios written against tpp::updates::Updates, with the restart,
 * the poll and the upload it is made of (the same steps as the C updater of scen/host.c).
 * @ingroup updates_tests */
#ifndef UPDATES_TESTS_CPP_FACE_TEST_HOST_HPP_
#define UPDATES_TESTS_CPP_FACE_TEST_HOST_HPP_

#include <cstdint>
#include <cstring>

#include <gtest/gtest.h>

#include "tpp/updates/cpp/updates.hpp"
#include "updates/tests/rec/rec.h"
#include "updates/tests/scen/runs.h"

namespace face_test {

using tpp::updates::Config;   ///< Short for tpp::updates::Config.
using tpp::updates::Updates;  ///< Short for tpp::updates::Updates.

inline scen S;       ///< The scenario of the run.
inline rec_log Log;  ///< The calls to the platform that the run made.

/// The C++ Config of a C config.
inline Config FromC(const tpp_updates_config& c) {
  Config cfg;
  cfg.boot = c.boot, cfg.slot = c.slot, cfg.store = c.store, cfg.crypto = c.crypto,
  cfg.clock = c.clock, cfg.hooks = c.hooks;
  std::memcpy(cfg.product_id, c.product_id, 16);
  std::memcpy(cfg.audience_id, c.audience_id, 16);
  cfg.hw_rev = c.hw_rev, cfg.staging_count = c.staging_count, cfg.max_chunk = c.max_chunk,
  cfg.confirm = c.confirm;
  return cfg;
}

/// The restart of scen_restart, with the core made and started through the C++ face.
inline bool Restart(Updates& u, std::uint32_t reason, bool first) {
  tpp_updates_config c;
  scen_prepare(&S, reason, first, &c);
  const Config cfg = FromC(c);
  const std::int32_t need = Updates::MemorySize(cfg);  // once, as scen_restart asks once
  if (need < 0 || static_cast<std::size_t>(need) > sizeof S.mem) {
    return false;
  }
  if (u.Init(S.mem, sizeof S.mem, cfg) != 0) {
    return false;
  }
  S.u = u.Handle();
  return u.Start() == 0;
}

/// One poll of the C++ core, and the clock moves to when it asked to be polled again.
inline void Step(Updates& u) {
  const std::uint64_t t = u.Poll();
  if (t != 0 && t != UINT64_MAX && t > S.d.now_ms) {
    S.d.now_ms = t;
  }
}

/// What scen_host does (host.c), through the face.
inline std::uint32_t Upload(Updates& u, std::uint32_t chunk) {
  tpp::updates::Reply rp = {};
  if (u.UploadOpen(S.attempt, &rp) != 0 || rp.decision != TPP_UPDATES_DECISION_ACCEPTED) {
    return 0;
  }
  std::uint32_t off = rp.offset, sent = 0;
  for (std::uint32_t guard = 0; off < S.new_size && guard < 100000 && !S.d.cut.dead;
       ++guard) {
    const std::uint32_t n = S.new_size - off < chunk ? S.new_size - off : chunk;
    const std::int32_t rc = u.Upload(S.attempt, off, S.new_img + off, n);
    if (rc == TPP_UPDATES_E_WOULD_BLOCK) {
      Step(u);
      continue;
    }
    if (rc != 0) {
      return 0;
    }
    off += n, ++sent;
    if (S.cancel_at == TPP_UPDATES_STATE_DOWNLOADING && sent == 3) {
      return u.Cancel(S.attempt) == 0;
    }
    if (S.drop_every != 0 && sent % S.drop_every == 0) {
      break;
    }
  }
  return 1;
}

/// The updater of the scenarios, written against tpp::updates::Updates: the same steps as
/// the C updater, so the two runs can be compared.
inline std::uint32_t Host(Updates& u) {
  while (S.steps++ < SCEN_MAX_STEPS) {
    if (S.d.cut.dead) {
      if (++S.asked > SCEN_MAX_ASKED) {
        return SCEN_STUCK;
      }
      EXPECT_TRUE(Restart(u, TPP_UPDATES_RESET_SOFTWARE, false));
      continue;
    }
    const tpp::updates::Status st = u.GetStatus();
    tpp::updates::Reply rp = {};
    const auto state = static_cast<tpp::updates::State>(st.state);
    if (st.state == S.cancel_at && st.state != TPP_UPDATES_STATE_DOWNLOADING &&
        st.attempt_id == S.attempt) {
      EXPECT_TRUE(u.Cancel(S.attempt) == 0 || S.d.cut.dead);
      continue;
    }
    if (st.attempt_id == S.attempt && tpp::updates::IsEnd(state)) {
      for (int j = 0; j < 3 && !S.d.cut.dead; ++j) {
        Step(u);
      }
      if (S.d.cut.dead) {
        EXPECT_TRUE(Restart(u, TPP_UPDATES_RESET_SOFTWARE, false));
      }
      return SCEN_ENDED;
    }
    switch (state) {
      case tpp::updates::State::Offered:
      case tpp::updates::State::Downloading:
        if (!Upload(u, st.max_chunk)) {
          Step(u);
          if (S.d.cut.dead) {
            break;
          }
        }
        while (u.Credit() < 2 && !S.d.cut.dead && u.Poll() == 0) {}
        Step(u);
        break;
      case tpp::updates::State::Ready:
        if (u.Apply(S.attempt, 0, &rp) == 0 &&
            rp.decision == TPP_UPDATES_DECISION_REFUSED) {
          S.refused = rp.reason;
        }
        Step(u);
        break;
      case tpp::updates::State::Trial:
        if (S.reset_in_trial && !S.reset_done) {
          S.reset_done = 1;
          EXPECT_TRUE(Restart(u, TPP_UPDATES_RESET_WATCHDOG, false));
          break;
        }
        if (!S.no_confirm) {
          (void)u.Confirm(S.attempt);
        }
        Step(u);
        break;
      case tpp::updates::State::Verifying:
      case tpp::updates::State::Switching:
        Step(u);
        break;
      default:
        if (u.Offer(S.attempt, S.body, 108, FAKE_KEY_ID, S.sig, 64, 0, &rp) == 0 &&
            rp.decision == TPP_UPDATES_DECISION_REFUSED) {
          return SCEN_REFUSED;
        }
    }
  }
  return SCEN_STUCK;
}

}  // namespace face_test

#endif  // UPDATES_TESTS_CPP_FACE_TEST_HOST_HPP_
