// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/claim/include/tpp/firmware/claim/claim_serve.hpp claim_serve.hpp:
 * answers the command "claim" of tpp.firmware.v1.Device.ExecuteCommand (id 32 of every
 * device) for a device that has the claim and not the whole device service. It reads and
 * writes the few bytes of that one command itself, so no protobuf code is linked for it.
 * A device that serves the whole service does not use this file: its handler of the
 * command calls AnswerClaim. The claim is a flag and no protection (claim.hpp).
 * @ingroup fw_claim */
#ifndef TPP_FIRMWARE_CLAIM_SERVE_HPP_
#define TPP_FIRMWARE_CLAIM_SERVE_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/firmware/claim/claim.hpp"
#include "tpp/firmware/core/runner.hpp"

namespace tpp::fw {

/// The id of ExecuteCommand, the first row of every table (proto/link.lock).
inline constexpr std::uint32_t kExecuteCommandId = 32;
inline constexpr std::uint32_t kExecuteCommandChannel = 2;  ///< The channel of a call.
/// The number of claim in the oneofs of the request and the reply.
inline constexpr std::uint32_t kClaimMember = 18;
/// Handler entries that ServeClaim takes on the link (Limits::handlers).
inline constexpr std::uint32_t kClaimHandlers = 1;
/// The largest claim reply, in bytes (Limits::max_message is at least this).
inline constexpr std::uint32_t kClaimMaxMessage = 31;
/// google.rpc.Code ALREADY_EXISTS: the device has an owner.
inline constexpr std::uint32_t kStatusAlreadyExists = 6;
/// google.rpc.Code FAILED_PRECONDITION: a newer firmware wrote who owns the device.
inline constexpr std::uint32_t kStatusFailedPrecondition = 9;
/// google.rpc.Code INTERNAL: the settings of an earlier owner could not be erased.
inline constexpr std::uint32_t kStatusInternal = 13;

/// What is read of an ExecuteCommandRequest: which member is set.
struct CommandHead {
  std::uint32_t member = 0;  ///< The number of the member, or 0 when none is set.
};

/// A ClaimReply inside an ExecuteCommandResponse.
struct ClaimAnswer {
  /// A google.rpc.Code: 0, kStatusAlreadyExists, kStatusFailedPrecondition or
  /// kStatusInternal.
  std::uint32_t status = 0;
  const char* text = "";  ///< For a person, at most 24 bytes.
};

/// Runs a claim and gives the answer for the host. @param claim the claim @return the
/// answer for the host
ClaimAnswer AnswerClaim(Claim& claim);
/// Serves the claim on conn. Without an owner the claim is taken and any other command is
/// FailedPrecondition; later a claim is answered ALREADY_EXISTS and any other command is
/// Unimplemented. In Safe it is the same, and the device stays in Safe after the claim.
/// Ok, or why Link refused the handler. claim and runner must outlive the link.
/// @param conn the connection @param claim the claim @param runner the runner @return Ok,
/// or why the method could not be served
link::Status ServeClaim(const link::Connection& conn, Claim& claim, const Runner& runner);

}  // namespace tpp::fw

/// Reads the head of a request; InvalidArgument for bytes that are not one member of the
/// oneof.
template <> struct tpp::link::CodecFor<tpp::fw::CommandHead> {
  /// Reads the member's number and checks that its length is right; what is inside is not
  /// looked at (the claim has no fields). @param in the bytes of the request @return the
  /// head, or the error
  static Result<tpp::fw::CommandHead> decode(std::span<const std::byte> in);
};

/// Writes a claim reply.
template <> struct tpp::link::CodecFor<tpp::fw::ClaimAnswer> {
  /// Writes the ExecuteCommandResponse with the member claim; BufferTooSmall when out is
  /// too small. @param v the answer @param out receives the bytes @return the size
  /// written, or the error
  static Result<std::size_t> encode(const tpp::fw::ClaimAnswer& v,
                                    std::span<std::byte> out);
};

#endif  // TPP_FIRMWARE_CLAIM_SERVE_HPP_
