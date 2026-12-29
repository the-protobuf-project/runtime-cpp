// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/interop/peer/peer_ops.cc Messages and calls of a peer: publish, call, cancel, reply, ping and the transport side; see peer_link.h. @ingroup link_tests */
#include "link/tests/interop/peer/peer_link.h"

namespace tpp_interop {

std::int32_t PeerLink::Receive(const std::vector<std::uint8_t>& unit, std::uint64_t now) {
  return tpp_link_receive(link_, unit.data(), static_cast<std::uint32_t>(unit.size()), now);
}

std::int32_t PeerLink::Tick(std::uint64_t now) { return tpp_link_tick(link_, now); }

std::int32_t PeerLink::Poll(std::uint64_t now, std::vector<std::uint8_t>* unit) {
  std::uint32_t n = 0;
  const std::int32_t rc = tpp_link_poll_send(link_, tx_.data(), static_cast<std::uint32_t>(tx_.size()), &n, now);
  unit->assign(tx_.begin(), tx_.begin() + (rc == TPP_LINK_OK ? n : 0U));
  return rc;
}

std::uint64_t PeerLink::Deadline() const { return tpp_link_next_deadline(link_); }

std::int32_t PeerLink::Publish(std::uint64_t now, std::uint32_t chan, std::uint32_t id, bool ack, std::uint32_t tag, const std::vector<std::uint8_t>& p) {
  if (ack && refs_.count(tag) != 0U) return TPP_LINK_E_INVALID_ARGUMENT;
  Ref* ref = ack ? &(refs_[tag] = Ref{this, tag, false, 0}) : nullptr;
  tpp_link_publish_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.payload = p.data();
  a.payload_len = static_cast<std::uint32_t>(p.size());
  a.user = ref;
  a.on_result = ack ? &PeerLink::OnResult : nullptr;
  a.channel = chan;
  a.id = id;
  a.flags = ack ? TPP_LINK_PUB_ACK : 0U;
  const std::int32_t rc = tpp_link_publish(link_, &a, now);
  if (rc != TPP_LINK_OK && ack) refs_.erase(tag);
  return rc;
}

std::int32_t PeerLink::Call(std::uint64_t now, std::uint32_t chan, std::uint32_t id, std::uint32_t deadline_ms, std::uint32_t tag,
                            const std::vector<std::uint8_t>& p) {
  if (refs_.count(tag) != 0U) return TPP_LINK_E_INVALID_ARGUMENT;
  Ref* ref = &(refs_[tag] = Ref{this, tag, true, 0});
  tpp_link_call_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.payload = p.data();
  a.payload_len = static_cast<std::uint32_t>(p.size());
  a.user = ref;
  a.on_result = &PeerLink::OnResult;
  a.channel = chan;
  a.id = id;
  a.deadline_ms = deadline_ms;
  std::uint32_t call_id = 0;
  const std::int32_t rc = tpp_link_call(link_, &a, &call_id, now);
  if (rc != TPP_LINK_OK) refs_.erase(tag);
  else if (refs_.count(tag) != 0U) refs_[tag].call_id = call_id;
  return rc;
}

std::int32_t PeerLink::Cancel(std::uint64_t now, std::uint32_t tag) {
  const auto it = refs_.find(tag);
  if (it == refs_.end() || !it->second.call) return TPP_LINK_E_NOT_FOUND;
  return tpp_link_cancel(link_, it->second.call_id, now);
}

std::int32_t PeerLink::Reply(std::uint64_t now, std::uint32_t call, std::uint32_t status, const std::vector<std::uint8_t>& p) {
  return tpp_link_reply(link_, call, static_cast<std::int32_t>(status), p.data(), static_cast<std::uint32_t>(p.size()), now);
}

std::int32_t PeerLink::Ping(std::uint64_t now, std::uint32_t tag) {
  if (refs_.count(tag) != 0U) return TPP_LINK_E_INVALID_ARGUMENT;
  Ref* ref = &(refs_[tag] = Ref{this, tag, false, 0});
  const std::int32_t rc = tpp_link_ping(link_, ref, &PeerLink::OnResult, now);
  if (rc != TPP_LINK_OK) refs_.erase(tag);
  return rc;
}

}  // namespace tpp_interop
