// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/node_send.cc Starting a message from a node; see node.h.
 * @ingroup link_tests */
#include "link/tests/soak/node.h"

namespace tpp_soak {

/// Starts a message of kind on a channel with a payload of len bytes from the ledger's
/// counter; the link's result code.
std::int32_t Node::Send(std::uint32_t chan, Kind kind, std::uint32_t len,
                        std::uint64_t now) {
  now_ = now;
  const std::uint32_t key = Key(s_.index, chan, kind == Kind::kBe);
  const std::uint32_t counter = ledger_.Next(key);
  std::uint8_t buf[kMaxMessage];
  FillPayload(s_.seed, key, counter, len, buf);
  ledger_.Begin(key, kind, len);
  refs_.push_back(Ref{this, key, counter});
  std::int32_t rc;
  if (kind == Kind::kCall) {
    tpp_link_call_args a = {};
    a.struct_size = sizeof(a);
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = buf;
    a.payload_len = len;
    a.user = &refs_.back();
    a.on_result = &Node::OnResult;
    a.channel = chan;
    a.id = kFirstId + (counter & 0xFFU);
    a.deadline_ms =
        3000U +
        static_cast<std::uint32_t>(
            Mix(s_.seed ^ key ^ (static_cast<std::uint64_t>(counter) << 20)) % 27000U);
    std::uint32_t call_id = 0;
    rc = tpp_link_call(link_, &a, &call_id, now);
  } else {
    tpp_link_publish_args a = {};
    a.struct_size = sizeof(a);
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = buf;
    a.payload_len = len;
    a.user = &refs_.back();
    a.on_result = kind == Kind::kAck ? &Node::OnResult : nullptr;
    a.channel = chan;
    a.id = kFirstId + (counter & 0xFFU);
    a.flags = kind == Kind::kAck ? TPP_LINK_PUB_ACK : 0U;
    rc = tpp_link_publish(link_, &a, now);
  }
  if (rc != TPP_LINK_OK) {
    ledger_.Abort(key);
    refs_.pop_back();
  }
  return rc;
}

}  // namespace tpp_soak
