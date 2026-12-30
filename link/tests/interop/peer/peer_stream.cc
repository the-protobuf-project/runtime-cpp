// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/peer_stream.cc Streaming calls of a peer: item, end,
 * ritem, consume and the two item handlers; see peer_link.h and docs/interop.md
 * section 8. @ingroup link_tests */
#include "link/tests/interop/peer/lp.h"
#include "link/tests/interop/peer/peer_link.h"

namespace tpp_interop {

/// The call id of the call tracked under tag, 0 when there is none.
std::uint32_t PeerLink::CallOf(std::uint32_t tag) const {
  const auto it = refs_.find(tag);
  return it != refs_.end() && it->second.call ? it->second.call_id : 0U;
}

/// Sends p as an item of the call tracked under tag. @return TPP_LINK_E_NOT_FOUND when
/// there is no such call
std::int32_t PeerLink::Item(std::uint64_t now, std::uint32_t tag,
                            const std::vector<std::uint8_t>& p) {
  const std::uint32_t call = CallOf(tag);
  return call == 0U ? TPP_LINK_E_NOT_FOUND
                    : tpp_link_send_item(link_, call, p.data(),
                                         static_cast<std::uint32_t>(p.size()), now);
}

/// Ends the item stream of the call tracked under tag. @return TPP_LINK_E_NOT_FOUND when
/// there is no such call
std::int32_t PeerLink::End(std::uint64_t now, std::uint32_t tag) {
  const std::uint32_t call = CallOf(tag);
  return call == 0U ? TPP_LINK_E_NOT_FOUND : tpp_link_end(link_, call, now);
}

/// Sends p as a reply item of the served call.
std::int32_t PeerLink::Ritem(std::uint64_t now, std::uint32_t call,
                             const std::vector<std::uint8_t>& p) {
  return tpp_link_send_ritem(link_, call, p.data(), static_cast<std::uint32_t>(p.size()),
                             now);
}

/// Grants n more items to side of a call: by tag for the caller, by call id for the
/// callee. @return TPP_LINK_E_NOT_FOUND when the caller has no such tag
std::int32_t PeerLink::Consume(std::uint64_t now, std::uint32_t side, std::uint32_t ref,
                               std::uint32_t n) {
  const std::uint32_t call = side == TPP_LINK_SIDE_CALLER ? CallOf(ref) : ref;
  return call == 0U ? TPP_LINK_E_NOT_FOUND : tpp_link_consume(link_, side, call, n, now);
}

/// Reports an item as an "item" line. @return TPP_LINK_OK
std::int32_t PeerLink::OnItem(void* u, const tpp_link_item* it) {
  PeerLink* p = static_cast<PeerLink*>(u);
  p->Out("item " + std::to_string(it->call_id) + " " +
         ToHex(it->payload, it->payload_len));
  return TPP_LINK_OK;
}

/// Reports a reply item as an "ritem" line under the tag of its call. @return
/// TPP_LINK_E_NO_HANDLER when no tag names the call
std::int32_t PeerLink::OnRitem(void* u, const tpp_link_item* it) {
  PeerLink* p = static_cast<PeerLink*>(u);
  for (const auto& entry : p->refs_) {
    if (!entry.second.call || entry.second.call_id != it->call_id) {
      continue;
    }
    p->Out("ritem " + std::to_string(entry.first) + " " +
           ToHex(it->payload, it->payload_len));
    return TPP_LINK_OK;
  }
  return TPP_LINK_E_NO_HANDLER;  // no tag names the call: it ended, or it began inside
                                 // this very call
}

}  // namespace tpp_interop
