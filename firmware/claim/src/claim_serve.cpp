// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/claim/src/claim_serve.cpp claim_serve.cpp: the bytes of the claim
 * command and its handler. @ingroup fw_claim */
#include "tpp/firmware/claim/claim_serve.hpp"

#include <cstring>

namespace tpp::fw {
namespace {
constexpr std::size_t kMaxText = 24;  ///< The bound of ClaimReply.text.
static_assert(kClaimMaxMessage == 3 + 2 + 2 + kMaxText,
              "tag and length, the status, the text");

/// Reads one varint of at most 32 bits at at and moves at behind it; false when it is cut
/// or longer. @param in the bytes @param at where it starts
/// @param v receives the number @return true when it was read
bool Varint(std::span<const std::byte> in, std::size_t& at, std::uint32_t& v) {
  v = 0;
  for (unsigned shift = 0; shift < 35; shift += 7) {
    if (at >= in.size()) {
      return false;
    }
    const auto b = std::to_integer<std::uint32_t>(in[at++]);
    if (shift == 28 && b > 0x0Fu) {
      return false;
    }
    v |= (b & 0x7Fu) << shift;
    if ((b & 0x80u) == 0) {
      return true;
    }
  }
  return false;
}
}  // namespace

ClaimAnswer AnswerClaim(Claim& claim) {
  switch (claim.claim()) {
    case ClaimResult::Claimed:
      return {};
    case ClaimResult::NotKept:
      return {0, "not kept: store failed"};
    case ClaimResult::Foreign:
      return {kStatusFailedPrecondition, "owner of newer firmware"};
    case ClaimResult::NotClean:
      return {kStatusInternal, "old settings not erased"};
    case ClaimResult::Already:
      break;
  }
  return {kStatusAlreadyExists, "already claimed"};
}

link::Status ServeClaim(const link::Connection& conn, Claim& claim,
                        const Runner& runner) {
  if (!conn.open()) {
    return link::Status::BadState;
  }
  constexpr link::Method<CommandHead, ClaimAnswer> kMethod{
      .id = kExecuteCommandId, .channel = kExecuteCommandChannel};
  return conn->serve(kMethod,
                     [&claim, &runner](const CommandHead& q,
                                       link::Reply<ClaimAnswer> reply) -> link::Status {
                       const bool owned = runner.life() != Life::Unclaimed &&
                                          claim.claimed();  // in Safe too
                       link::Status st;
                       if (q.member == kClaimMember) {
                         st = reply.ok(AnswerClaim(claim));
                       } else {
                         st = reply.fail(owned ? link::Rpc::Unimplemented
                                               : link::Rpc::FailedPrecondition);
                       }
                       return st.ok() ? st : link::Status(link::Status::Busy);
                     });
}

}  // namespace tpp::fw

namespace tpp::link {

Result<tpp::fw::CommandHead> CodecFor<tpp::fw::CommandHead>::decode(
    std::span<const std::byte> in) {
  if (in.empty()) {
    return tpp::fw::CommandHead{};
  }
  std::size_t at = 0;
  std::uint32_t tag = 0;
  std::uint32_t len = 0;
  if (!tpp::fw::Varint(in, at, tag) || (tag & 7u) != 2u || tag < 8u ||
      !tpp::fw::Varint(in, at, len) || in.size() - at != len) {
    return Status::InvalidArgument;
  }
  return tpp::fw::CommandHead{tag >> 3};
}

Result<std::size_t> CodecFor<tpp::fw::ClaimAnswer>::encode(const tpp::fw::ClaimAnswer& v,
                                                           std::span<std::byte> out) {
  const std::size_t text = std::strlen(v.text);
  const std::size_t inner = (v.status != 0 ? 2u : 0u) + (text != 0 ? 2u + text : 0u);
  if (text > tpp::fw::kMaxText || v.status > 16u) {
    return Status::InvalidArgument;
  }
  if (out.size() < 3 + inner) {
    return Status::BufferTooSmall;
  }
  std::size_t n = 0;
  constexpr std::uint32_t kTag = tpp::fw::kClaimMember << 3 | 2u;
  out[n++] = static_cast<std::byte>((kTag & 0x7Fu) | 0x80u);
  out[n++] = static_cast<std::byte>(kTag >> 7);
  out[n++] = static_cast<std::byte>(inner);
  if (v.status != 0) {
    out[n++] = std::byte{0x08};
    out[n++] = static_cast<std::byte>(v.status);
  }
  if (text != 0) {
    out[n++] = std::byte{0x12};
    out[n++] = static_cast<std::byte>(text);
    std::memcpy(out.data() + n, v.text, text);
    n += text;
  }
  return n;
}

}  // namespace tpp::link
