// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/cpp/face_test.cc The C++ face against the C core: scenarios 1, 6, 9 and 11 of tests.md section 3, driven once by the C updater of the scenarios and once by an updater written against
 * tpp::updates::Updates, with a recorder between the core and the platform. The two runs must end in the same state and make the same calls to the platform in the same order. @ingroup updates_tests */
#include <cstring>

#include <gtest/gtest.h>

#include "tpp/updates/cpp/updates.hpp"
#include "updates/tests/rec/rec.h"
#include "updates/tests/scen/runs.h"

namespace {

using tpp::updates::Config;
using tpp::updates::Updates;

scen S;
rec_log Log;

/// The C++ Config of a C config.
Config FromC(const tpp_updates_config& c) {
  Config cfg;
  cfg.boot = c.boot, cfg.slot = c.slot, cfg.store = c.store, cfg.crypto = c.crypto, cfg.clock = c.clock, cfg.hooks = c.hooks;
  std::memcpy(cfg.product_id, c.product_id, 16);
  std::memcpy(cfg.audience_id, c.audience_id, 16);
  cfg.hw_rev = c.hw_rev, cfg.staging_count = c.staging_count, cfg.max_chunk = c.max_chunk, cfg.confirm = c.confirm;
  return cfg;
}

// The restart of scen_restart, with the core made and started through the C++ face.
bool Restart(Updates& u, std::uint32_t reason, bool first) {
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
void Step(Updates& u) {
  const std::uint64_t t = u.Poll();
  if (t != 0 && t != UINT64_MAX && t > S.d.now_ms) {
    S.d.now_ms = t;
  }
}

// What scen_host does (host.c), through the face.
std::uint32_t Upload(Updates& u, std::uint32_t chunk) {
  tpp::updates::Reply rp = {};
  if (u.UploadOpen(S.attempt, &rp) != 0 || rp.decision != TPP_UPDATES_DECISION_ACCEPTED) {
    return 0;
  }
  std::uint32_t off = rp.offset, sent = 0;
  for (std::uint32_t guard = 0; off < S.new_size && guard < 100000 && !S.d.cut.dead; ++guard) {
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

/// The updater of the scenarios, written against tpp::updates::Updates: the same steps as the C updater, so the two runs can be compared.
std::uint32_t Host(Updates& u) {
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
    if (st.state == S.cancel_at && st.state != TPP_UPDATES_STATE_DOWNLOADING && st.attempt_id == S.attempt) {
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
        if (u.Apply(S.attempt, 0, &rp) == 0 && rp.decision == TPP_UPDATES_DECISION_REFUSED) {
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
        if (u.Offer(S.attempt, S.body, 108, FAKE_KEY_ID, S.sig, 64, 0, &rp) == 0 && rp.decision == TPP_UPDATES_DECISION_REFUSED) {
          return SCEN_REFUSED;
        }
    }
  }
  return SCEN_STUCK;
}

/// What a run ends with: the result, the state, the restores, the image that runs and the records kept.
struct Outcome {
  std::uint32_t result = 0, state = 0, restores = 0, running_new = 0;
  std::uint64_t hash = 0;
  std::uint32_t count = 0, kept[REC_KEPT] = {};
};

/// The outcome of a run: its result, state, restores and the image that runs.
Outcome Take(std::uint32_t result) {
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
Outcome ViaC(const run_def& r) {
  scen_wrap = rec_wrap;
  rec_start(&Log);
  EXPECT_EQ(run_setup(&S, &r, FAKE_BOOT_ESP, 1024), 0);
  return Take(scen_host(&S));
}

/// Runs scenario r with the C++ updater, recording every call to the platform.
Outcome ViaCpp(const run_def& r) {
  Updates u;
  scen_wrap = rec_wrap;
  rec_start(&Log);
  EXPECT_EQ(run_configure(&S, &r, FAKE_BOOT_ESP, 1024), 0);
  EXPECT_TRUE(Restart(u, TPP_UPDATES_RESET_POWER_ON, true));
  return Take(Host(u));
}

// The scenarios of tests.md section 3 by their numbers: 1 plain, 6 a session lost at each fifth chunk, 9 a reset in the trial, 11 a cancel in DOWNLOADING.
void Same(std::uint32_t number) {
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
