// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/ledger.h The ledger of a soak run: everything the senders
 * started and everything the receivers saw, and the checks of spec.md section 7.6.
 * @ingroup link_tests */
#ifndef TPP_HOST_SOAK_LEDGER_H_
#define TPP_HOST_SOAK_LEDGER_H_

#include <cstdint>
#include <deque>
#include <string>

#include "link/tests/soak/rng.h"

namespace tpp_soak {

/// What a message is: an acknowledged publish, a best-effort publish, or a call (an
/// acknowledged request with a reply).
enum class Kind : std::uint8_t {
  kAck,
  kBe,
  kCall
};

/// What the ledger knows of one message.
struct Msg {
  /// Payload bytes.
  std::uint32_t len = 0;
  /// Its kind.
  Kind kind = Kind::kAck;
  /// Deliveries seen by the receiver (a call: runs of the handler).
  std::uint32_t delivered = 0;
  /// The receiver session of the first delivery.
  std::uint32_t rx_session = 0;
  /// The final status given to the sender, or -1 while there is none.
  std::int32_t status = -1;
};

/// The messages of one stream, in sending order (the index is the counter), and what the
/// receiver saw last.
struct Stream {
  /// The messages.
  std::deque<Msg> msgs;
  /// The receiver session that last delivered on this stream.
  std::uint32_t rx_session = UINT32_MAX;
  /// The highest counter delivered in that session (-1 none).
  std::int64_t last = -1;
};

/// Counts for the report.
struct Totals {
  /// Acknowledged messages (publishes and calls) by final status: OK, UNAVAILABLE,
  /// RESOURCE_EXHAUSTED, DEADLINE_EXCEEDED, other, none.
  std::uint32_t ok = 0, unavailable = 0, exhausted = 0, deadline = 0, other = 0, none = 0;
  /// Calls started, and calls that got a reply.
  std::uint32_t calls = 0, replies = 0;
  /// Best-effort messages sent and delivered at least once.
  std::uint32_t be_sent = 0, be_delivered = 0;
  /// Copies of best-effort messages that spec.md section 5.2 allows (reordered by 16 or
  /// more).
  std::uint32_t be_copies = 0;
};

/// Records and checks. The first failure is kept as text; later ones only count.
class Ledger {
 public:
  /// Creates the ledger of a run.
  explicit Ledger(std::uint64_t seed) : seed_(seed) {}
  /// The next counter of a stream.
  std::uint32_t Next(std::uint32_t key) const {
    return static_cast<std::uint32_t>(streams_[key].msgs.size());
  }
  /// Records a message the sender is about to start.
  void Begin(std::uint32_t key, Kind kind, std::uint32_t len);
  /// Takes the last recorded message back (the send call refused it).
  void Abort(std::uint32_t key);
  /// A receiver delivered a message of stream (dir, chan, kind); returns its counter, or
  /// -1 when it could not be named.
  std::int64_t OnDelivery(std::uint32_t dir, std::uint32_t chan, Kind kind,
                          std::uint32_t id, const std::uint8_t* p, std::uint32_t len,
                          std::uint32_t rx_session);
  /// The sender got a final status (and for a call with status 0 the reply bytes).
  void OnResult(std::uint32_t key, std::uint32_t counter, std::int32_t status,
                const std::uint8_t* p, std::uint32_t len);
  /// The end-of-run checks: every started message has its result; OK means exactly once;
  /// anything else at most once.
  void Audit();
  /// Records a failure (printf style); the first one is kept.
  void Fail(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
  /// True after any failure.
  bool failed() const {
    return fails_ != 0;
  }
  /// The text of the first failure.
  const std::string& first_fail() const {
    return first_;
  }
  /// How many failures were recorded.
  std::uint32_t fails() const {
    return fails_;
  }
  /// Acknowledged messages and calls without a result yet.
  std::uint32_t pending() const {
    return pending_;
  }
  /// The counts of the run.
  Totals Count() const;
  /// The seed.
  std::uint64_t seed() const {
    return seed_;
  }
  /// The virtual time, set by the run; failures are stamped with it.
  std::uint64_t now_ms = 0;

 private:
  /// The seed of the payloads.
  std::uint64_t seed_;
  /// The streams, by Key().
  Stream streams_[kStreams];
  /// Acknowledged messages and calls started and not yet resolved.
  std::uint32_t pending_ = 0;
  /// Copies of best-effort messages allowed by section 5.2.
  std::uint32_t copies_ = 0;
  /// Failures counted, and the first one.
  std::uint32_t fails_ = 0;
  /// The text of the first failure.
  std::string first_;
};

}  // namespace tpp_soak

#endif  // TPP_HOST_SOAK_LEDGER_H_
