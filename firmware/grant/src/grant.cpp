// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/grant/src/grant.cpp grant.cpp: the fields of a grant and its checks, in
 * the order of docs/grants.md (grant.hpp). @ingroup fw_grant */
#include "tpp/firmware/grant/grant.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace tpp::fw {
namespace {

/// A little-endian number of n bytes at off. @param b the bytes @param off where it
/// starts @param n its size, at most 8 @return the number
std::uint64_t Le(std::span<const std::byte> b, std::size_t off, std::size_t n) {
  std::uint64_t v = 0;
  for (std::size_t i = n; i > 0; --i) {
    v = (v << 8) | std::to_integer<std::uint64_t>(b[off + i - 1]);
  }
  return v;
}

/// The 16 bytes of an id at off. @param b the bytes @param off where they start
/// @return the id
GrantId Id(std::span<const std::byte> b, std::size_t off) {
  GrantId id{};
  for (std::size_t i = 0; i < id.size(); ++i) {
    id[i] = std::to_integer<std::uint8_t>(b[off + i]);
  }
  return id;
}

/// A refusal. @param rpc the answer @param reason the reason @return the verdict
GrantVerdict No(link::Rpc rpc, const char* reason) {
  return GrantVerdict{.answer = rpc, .reason = reason, .same = false};
}

/// The bytes the signature is over: the context, then the body. @param body the body
/// @return the message
std::array<std::byte, kGrantContext.size() + kGrantBodySize> Message(
    std::span<const std::byte> body) {
  std::array<std::byte, kGrantContext.size() + kGrantBodySize> msg{};
  std::transform(kGrantContext.begin(), kGrantContext.end(), msg.begin(),
                 [](char c) { return static_cast<std::byte>(c); });
  std::copy(body.begin(), body.end(), msg.begin() + kGrantContext.size());
  return msg;
}

}  // namespace

link::Result<GrantId> ChipDeviceId() {
  GrantId id{};
  if (tpp_hw_device_id(id.data()) != TPP_LINK_OK) {
    return link::Status::Io;
  }
  return id;
}

GrantFields DecodeGrant(std::span<const std::byte, kGrantSize> bytes) {
  return GrantFields{
      .version = static_cast<std::uint8_t>(Le(bytes, 0, 1)),
      .sig_alg = static_cast<std::uint8_t>(Le(bytes, 1, 1)),
      .flags = static_cast<std::uint16_t>(Le(bytes, 2, 2)),
      .key_id = static_cast<std::uint32_t>(Le(bytes, 4, 4)),
      .device_id = Id(bytes, 8),
      .product_id = Id(bytes, 24),
      .serial = static_cast<std::uint32_t>(Le(bytes, 40, 4)),
      .features = Le(bytes, 44, 8),
      .not_after = Le(bytes, 52, 8),
      .reserved = static_cast<std::uint32_t>(Le(bytes, 60, 4)),
  };
}

GrantVerdict CheckGrant(std::span<const std::byte> bytes, const GrantSelf& self,
                        std::span<const std::byte> kept) {
  using link::Rpc;
  if (bytes.size() != kGrantSize) {
    return No(Rpc::InvalidArgument, "grant size");
  }
  const std::span<const std::byte, kGrantSize> grant(bytes.data(), kGrantSize);
  const GrantFields f = DecodeGrant(grant);
  if (f.version != kGrantVersion) {
    return No(Rpc::FailedPrecondition, "grant version");
  }
  if (f.flags != 0 || f.not_after != 0) {
    return No(Rpc::FailedPrecondition, "grant needs a clock");
  }
  if (f.reserved != 0) {
    return No(Rpc::FailedPrecondition, "grant reserved");
  }
  if (f.sig_alg != kGrantEd25519 || self.verify == nullptr) {
    return No(Rpc::FailedPrecondition, "grant algorithm");
  }
  const auto msg = Message(grant.first<kGrantBodySize>());
  switch (self.verify(self.verify_ctx, f.key_id, msg, grant.last<64>())) {
    case GrantSig::Good:
      break;
    case GrantSig::UnknownKey:
      return No(Rpc::PermissionDenied, "grant key");
    case GrantSig::Bad:
    default:
      return No(Rpc::PermissionDenied, "grant signature");
  }
  if (f.device_id != self.device_id || f.product_id != self.product_id) {
    return No(Rpc::PermissionDenied, "grant device");
  }
  if (kept.size() == kGrantSize) {
    const GrantFields k =
        DecodeGrant(std::span<const std::byte, kGrantSize>(kept.data(), kGrantSize));
    if (f.serial < k.serial) {
      return No(Rpc::FailedPrecondition, "grant older");
    }
    if (f.serial == k.serial) {
      if (std::equal(bytes.begin(), bytes.end(), kept.begin())) {
        return GrantVerdict{.answer = Rpc::Ok, .reason = "", .same = true};
      }
      return No(Rpc::FailedPrecondition, "grant serial");
    }
  }
  return GrantVerdict{};
}

}  // namespace tpp::fw
