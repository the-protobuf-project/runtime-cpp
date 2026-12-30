// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/node.h One end of the soak: a link with its caller memory, its
 * pump, the spoiled direction it sends into, and the application callbacks that feed the
 * ledger. The pair and the clock belong to the run (sim.h). @ingroup link_tests */
#ifndef TPP_HOST_SOAK_NODE_H_
#define TPP_HOST_SOAK_NODE_H_

#include <cstdint>
#include <deque>
#include <vector>

#include "link/tests/badlink/badlink.h"
#include "link/drivers/shared/pump.h"
#include "link/tests/soak/ledger.h"
#include "link/tests/soak/profile.h"
#include "tpp/link.h"

namespace tpp_soak {

/// What a node needs to know.
struct NodeSetup {
  /// 0 = A (sends on direction 0), 1 = B.
  std::uint32_t index = 0;
  /// The run's seed.
  std::uint64_t seed = 0;
  /// The transport end it uses (its send is wrapped by the bad link).
  tpp_link_transport_ops inner = {};
  /// How its sending direction is spoiled.
  const Profile* profile = nullptr;
};

/// A reply that tpp_link_reply refused with WOULD_BLOCK; it is offered again at every
/// step.
struct PendingReply {
  /// The call to answer.
  std::uint32_t call_id;
  /// The stream and counter of the request.
  std::uint32_t key, counter;
};

/// One end of the link under test (defined below).
class Node;

/// The reference an acknowledged publish or call carries to its result.
struct Ref {
  /// The sender.
  Node* node;
  /// Stream and counter of the message.
  std::uint32_t key, counter;
};

/// One end of the link under test.
class Node {
 public:
  /// Builds the link and the bad link; check ok().
  Node(const NodeSetup& s, Ledger& ledger);
  /// Not copyable.
  Node(const Node&) = delete;
  /// Not assignable.
  Node& operator=(const Node&) = delete;
  /// True when everything was initialised.
  bool ok() const {
    return ok_;
  }
  /// Starts the handshake.
  void Start(std::uint64_t now);
  /// One step at now: the bad link releases due units, pending replies are offered, the
  /// pump moves bytes.
  void Step(std::uint64_t now);
  /// Starts a message of kind on a channel with a payload of len bytes from the ledger's
  /// counter; the link's result code.
  std::int32_t Send(std::uint32_t chan, Kind kind, std::uint32_t len, std::uint64_t now);
  /// The earliest time something here needs a step (the link's timers, the bad link's
  /// stored units), or UINT64_MAX.
  std::uint64_t NextDeadline() const;
  /// A number that changes whenever anything moved here (units, callbacks).
  std::uint64_t Activity() const;
  /// Units stored in the bad link.
  std::uint32_t Stored() const {
    return tpp_host_bad_stored(&bad_);
  }
  /// Replies waiting for a free channel.
  std::size_t PendingReplies() const {
    return replies_.size();
  }
  /// The link's counters.
  tpp_link_counters Counters() const;
  /// What the bad link did.
  tpp_host_bad_counters BadStats() const;
  /// Sessions lost by cause, index = TPP_LINK_LOST_* (1..5).
  std::uint32_t lost[6] = {};
  /// Sessions opened.
  std::uint32_t opened = 0;
  /// Errors returned by the pump step.
  std::uint32_t step_errors = 0;
  /// The link, for the checks that read its state.
  tpp_link* link() {
    return link_;
  }

 private:
  /// The callbacks (user = this node).
  static std::int32_t OnMessage(void* u, const tpp_link_message* m);
  /// A request arrived.
  static std::int32_t OnRequest(void* u, const tpp_link_request* r);
  /// An event.
  static void OnEvent(void* u, const tpp_link_event* e);
  /// A fresh non-zero nonce.
  static std::uint32_t Nonce(void* u);
  /// The result of an acknowledged publish or call.
  static void OnResult(void* u, const tpp_link_result* r);
  /// Offers a reply; true when it is done with (accepted, or no longer possible).
  bool TryReply(const PendingReply& r);

  /// Setup copy.
  NodeSetup s_;
  /// The shared checks.
  Ledger& ledger_;
  /// True when all initialised.
  bool ok_ = false;
  /// The link and its caller memory.
  tpp_link* link_ = nullptr;
  /// Caller memory of the link.
  std::vector<std::uint64_t> mem_;
  /// The configuration (the link keeps pointers into it only for its lifetime of init).
  tpp_link_config cfg_ = {};
  /// The codec list.
  std::uint8_t codec_ = TPP_LINK_CODEC_RAW;
  /// The bad link and its storage.
  tpp_host_bad bad_ = {};
  /// Slots of the bad link.
  std::vector<tpp_host_bad_slot> slots_;
  /// Bytes of the bad link.
  std::vector<std::uint8_t> data_;
  /// The wrapped operations.
  tpp_link_transport_ops ops_ = {};
  /// The pump and its buffers.
  tpp_host_pump pump_ = {};
  /// Transmit buffer.
  std::vector<std::uint8_t> tx_;
  /// Receive buffer.
  std::vector<std::uint8_t> rx_;
  /// Replies refused for now.
  std::deque<PendingReply> replies_;
  /// References kept for the results.
  std::deque<Ref> refs_;
  /// Sessions lost so far: the session index of this side.
  std::uint32_t session_ = 0;
  /// Callbacks run, for Activity().
  std::uint64_t events_ = 0;
  /// Nonces handed out.
  std::uint32_t nonces_ = 0;
  /// The clock the callbacks use.
  std::uint64_t now_ = 0;
};

}  // namespace tpp_soak

#endif  // TPP_HOST_SOAK_NODE_H_
