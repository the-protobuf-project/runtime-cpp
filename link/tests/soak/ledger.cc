// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/ledger.cc The checks of the soak; see ledger.h.
 * @ingroup link_tests */
#include "link/tests/soak/ledger.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <vector>

namespace tpp_soak {
namespace {
/// Index of the first byte where a and b differ over n bytes, or -1.
int FirstDiff(const std::uint8_t* a, const std::uint8_t* b, std::uint32_t n) {
  for (std::uint32_t i = 0; i < n; ++i) {
    if (a[i] != b[i]) {
      return static_cast<int>(i);
    }
  }
  return -1;
}
/// "ch2 A->B ack" for a stream key.
std::string Name(std::uint32_t key) {
  char b[48];
  std::snprintf(b, sizeof b, "%s ch%u %s",
                ((key / 2U) / kChannels) == 0U ? "A->B" : "B->A",
                (key / 2U) % kChannels + 1U, (key & 1U) != 0U ? "best-effort" : "acked");
  return b;
}
}  // namespace

/// Records a failure (printf form); the first one is kept with the time.
// printf's own form, which the compiler checks.
// NOLINTBEGIN(cert-dcl50-cpp)
void Ledger::Fail(const char* fmt, ...) {
  // NOLINTEND(cert-dcl50-cpp)
  char b[300];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  if (fails_++ == 0U) {
    first_ = "t=" + std::to_string(now_ms) + " ms: " + b;
  }
}

/// Records a message the sender is about to start; a message with a result to wait for
/// counts as pending.
void Ledger::Begin(std::uint32_t key, Kind kind, std::uint32_t len) {
  Msg m;
  m.len = len;
  m.kind = kind;
  streams_[key].msgs.push_back(m);
  if (kind != Kind::kBe) {
    ++pending_;
  }
}

/// Takes the last recorded message back (the send call refused it).
void Ledger::Abort(std::uint32_t key) {
  if (streams_[key].msgs.back().kind != Kind::kBe) {
    --pending_;
  }
  streams_[key].msgs.pop_back();
}

/// Checks a delivered message against what was sent; its counter, or -1 when it could not
/// be named.
std::int64_t Ledger::OnDelivery(std::uint32_t dir, std::uint32_t chan, Kind kind,
                                std::uint32_t id, const std::uint8_t* p,
                                std::uint32_t len, std::uint32_t rx_session) {
  if (id < kFirstId || id >= kFirstId + kNames || len == 0U || chan < 1U ||
      chan > kChannels) {
    Fail("delivery with id %u, channel %u, %u bytes: none of these was sent", id, chan,
         len);
    return -1;
  }
  const std::uint32_t counter = (id - kFirstId) | (static_cast<std::uint32_t>(p[0]) << 8);
  const std::uint32_t key = Key(dir, chan, kind == Kind::kBe);
  Stream& s = streams_[key];
  if (counter >= s.msgs.size()) {
    Fail(
        "%s: delivered counter %u, but only %zu were sent (a phantom or corrupted "
        "message)",
        Name(key).c_str(), counter, s.msgs.size());
    return -1;
  }
  Msg& m = s.msgs[counter];
  std::vector<std::uint8_t> want(m.len);
  FillPayload(seed_, key, counter, m.len, want.data());
  const int d = len != m.len ? 0 : FirstDiff(want.data(), p, len);
  if (m.kind != kind || len != m.len || d >= 0) {
    Fail(
        "%s #%u: payload not intact (sent %u bytes, got %u, first difference at byte %d)",
        Name(key).c_str(), counter, m.len, len, d);
    return -1;
  }
  if (s.rx_session != rx_session) {
    s.rx_session = rx_session;
    s.last = -1;
  }
  const std::int64_t c = counter;
  if (kind == Kind::kBe) {
    if (m.delivered != 0U && m.rx_session != rx_session) {
      Fail("%s #%u: delivered in two sessions", Name(key).c_str(), counter);
    }
    if (m.delivered != 0U && m.rx_session == rx_session) {
      if (s.last - c >= 16) {
        ++copies_;
      } else {
        Fail("%s #%u: second copy with the newest delivery only %lld ahead (needs 16)",
             Name(key).c_str(), counter, static_cast<long long>(s.last - c));
      }
    }
    if (m.delivered == 0U) {
      m.rx_session = rx_session;
    }
    s.last = c > s.last ? c : s.last;
    ++m.delivered;
    return c;
  }
  if (m.delivered == 0U) {
    m.rx_session = rx_session;
  }
  ++m.delivered;
  if (m.delivered > 1U) {
    Fail("%s #%u: %s %u times", Name(key).c_str(), counter,
         kind == Kind::kCall ? "handler ran" : "delivered", m.delivered);
  }
  if (c <= s.last) {
    Fail("%s #%u: delivered after #%lld in the same session (not in sending order)",
         Name(key).c_str(), counter, static_cast<long long>(s.last));
  }
  s.last = c > s.last ? c : s.last;
  return c;
}

/// Records the final status of a sent message (and checks the reply bytes of a call); a
/// second result is a failure.
void Ledger::OnResult(std::uint32_t key, std::uint32_t counter, std::int32_t status,
                      const std::uint8_t* p, std::uint32_t len) {
  Msg& m = streams_[key].msgs[counter];
  if (m.status != -1) {
    Fail("%s #%u: a second result (%d after %d)", Name(key).c_str(), counter, status,
         m.status);
    return;
  }
  m.status = status;
  --pending_;
  if (m.kind == Kind::kCall && status == 0) {
    const std::uint32_t n = ReplyLen(seed_, key, counter);
    std::vector<std::uint8_t> want(n);
    FillPayload(seed_, ReplyKey(key), counter, n, want.data());
    if (p == nullptr || len != n || FirstDiff(want.data(), p, n) >= 0) {
      Fail("%s #%u: the reply is not intact (%u bytes, wanted %u)", Name(key).c_str(),
           counter, len, n);
    }
  }
}

/// The end-of-run checks: every started message has its result; OK means exactly once,
/// anything else at most once.
void Ledger::Audit() {
  for (std::uint32_t key = 0; key < kStreams; ++key) {
    for (std::size_t i = 0; i < streams_[key].msgs.size(); ++i) {
      const Msg& m = streams_[key].msgs[i];
      if (m.kind == Kind::kBe) {
        continue;
      }
      if (m.status == -1) {
        Fail("%s #%zu: no result at the end of the run (hang)", Name(key).c_str(), i);
      } else if (m.status == 0 && m.delivered != 1U) {
        Fail("%s #%zu: result OK but %s %u times", Name(key).c_str(), i,
             m.kind == Kind::kCall ? "the handler ran" : "delivered", m.delivered);
      }
    }
  }
}

/// Counts the messages of the run by kind and by what came of them.
Totals Ledger::Count() const {
  Totals t;
  t.be_copies = copies_;
  for (std::uint32_t key = 0; key < kStreams; ++key) {
    for (const Msg& m : streams_[key].msgs) {
      if (m.kind == Kind::kBe) {
        ++t.be_sent;
        t.be_delivered += m.delivered != 0U ? 1U : 0U;
        continue;
      }
      t.calls += m.kind == Kind::kCall ? 1U : 0U;
      t.replies += (m.kind == Kind::kCall && m.status == 0) ? 1U : 0U;
      switch (m.status) {
        case 0:
          ++t.ok;
          break;
        case 14:
          ++t.unavailable;
          break;
        case 8:
          ++t.exhausted;
          break;
        case 4:
          ++t.deadline;
          break;
        case -1:
          ++t.none;
          break;
        default:
          ++t.other;
          break;
      }
    }
  }
  return t;
}

}  // namespace tpp_soak
