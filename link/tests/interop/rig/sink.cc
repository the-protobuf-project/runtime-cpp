// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/sink.cc The event lines of the peers as ledger entries;
 * see sink.h. @ingroup link_tests */
#include "link/tests/interop/rig/sink.h"

#include "link/tests/interop/peer/lp.h"
#include "link/tests/soak/rng.h"

namespace tpp_interop {
namespace {
/// Parses words w[from..from+n) as unsigned numbers into v; false when one is not a
/// number that fits 32 bits.
bool Nums(const std::vector<std::string>& w, std::size_t from, std::size_t n,
          std::uint32_t* v) {
  if (w.size() < from + n) {
    return false;
  }
  for (std::size_t i = 0; i < n; ++i) {
    std::uint64_t x = 0;
    if (!ParseU64(w[from + i], &x) || x > UINT32_MAX) {
      return false;
    }
    v[i] = static_cast<std::uint32_t>(x);
  }
  return true;
}
}  // namespace

/// Gives a "done" line, or a "result" line with_payload, to the ledger; a malformed one
/// or one for no started message fails it.
void Sink::Result(const std::vector<std::string>& w, bool with_payload) {
  std::uint32_t v[2];
  std::vector<std::uint8_t> p;
  if (w.size() != (with_payload ? 4U : 3U) || !Nums(w, 1, 2, v) ||
      (with_payload && !FromHex(w[3], &p))) {
    ledger_.Fail("malformed %s line", w[0].c_str());
    return;
  }
  const std::uint32_t key = v[0] >> 16U, counter = v[0] & 0xFFFFU;
  if (key >= tpp_soak::kStreams || counter >= ledger_.Next(key)) {
    ledger_.Fail("%s line for a message that was never started (tag %u)", w[0].c_str(),
                 v[0]);
    return;
  }
  ledger_.OnResult(key, counter, static_cast<std::int32_t>(v[1]),
                   p.empty() ? nullptr : p.data(), static_cast<std::uint32_t>(p.size()));
}

/// Gives the event line w of side to the ledger: deliveries, requests (served is set for
/// one the ledger expects), endings, and the opens and losses.
void Sink::OnEvent(int side, const std::vector<std::string>& w, Served* served) {
  const std::uint32_t dir = side == 0 ? 1U : 0U;  // the sender of what this side receives
  std::vector<std::uint8_t> p;
  std::uint32_t v[5];
  if (w[0] == "message") {
    if (w.size() != 5U || !Nums(w, 1, 3, v) || !FromHex(w[4], &p) || v[0] < 1U ||
        v[0] > tpp_soak::kChannels) {
      ledger_.Fail("malformed message line from peer %c", side == 0 ? 'A' : 'B');
      return;
    }
    (void)ledger_.OnDelivery(
        dir, v[0], v[2] != 0U ? tpp_soak::Kind::kAck : tpp_soak::Kind::kBe, v[1],
        p.data(), static_cast<std::uint32_t>(p.size()), session_[side]);
  } else if (w[0] == "request") {
    if (w.size() != 6U || !Nums(w, 1, 4, v) || !FromHex(w[5], &p) || v[1] < 1U ||
        v[1] > tpp_soak::kChannels) {
      ledger_.Fail("malformed request line from peer %c", side == 0 ? 'A' : 'B');
      return;
    }
    const std::int64_t c =
        ledger_.OnDelivery(dir, v[1], tpp_soak::Kind::kCall, v[2], p.data(),
                           static_cast<std::uint32_t>(p.size()), session_[side]);
    if (c >= 0 && served != nullptr) {
      *served = Served{true, v[0], tpp_soak::Key(dir, v[1], false),
                       static_cast<std::uint32_t>(c)};
    }
  } else if (w[0] == "done") {
    Result(w, false);
  } else if (w[0] == "result") {
    Result(w, true);
  } else if (w[0] == "event" && w.size() == 3U) {
    std::int32_t arg = 0;
    ParseI32(w[2], &arg);
    if (w[1] == "OPEN") {
      ++session_[side];
      ++opened[side];
    } else if (w[1] == "LOST" && arg >= 1 && arg <= 5) {
      ++lost[side][arg];
    }
  } else {
    ledger_.Fail("peer %c sent a line the ledger does not know: %s",
                 side == 0 ? 'A' : 'B', w[0].c_str());
  }
}

}  // namespace tpp_interop
