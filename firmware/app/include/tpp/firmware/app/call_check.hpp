// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/include/tpp/firmware/app/call_check.hpp
 * What a check before a call knows, and the first check (runtime-cpp#28): MethodDesc
 * (what a generator says about a method), CallCtx (one call), CallCheck (a check: Rpc::Ok
 * lets the call go on) and LifeCheck, which gives the answer that AppBase::answer has
 * always given in each life state. Server (server.hpp) runs the checks.
 * @ingroup fw_app */
#ifndef TPP_FIRMWARE_APP_CALL_CHECK_HPP_
#define TPP_FIRMWARE_APP_CALL_CHECK_HPP_

#include <cstdint>

#include "tpp/firmware/core/runner.hpp"
#include "tpp/link.hpp"

namespace tpp::fw {

/// What a check and a hook know about a method. A generator writes one for each method,
/// constexpr.
struct MethodDesc {
  std::uint32_t id = 0;   ///< Link's method id, from link.lock.
  const char* name = "";  ///< The full name, such as "blink.v1.Blink.SwitchLed".
  /// The feature bits that sell it (J1, #29); 0 means always.
  std::uint64_t features = 0;
  std::uint8_t role = 0;  ///< The least role that may call it (E4); 0 means anyone.
};

/// One call, for the checks. It lives on the stack for one call: a check reads it and
/// must not keep it.
struct CallCtx {
  const Runner& runner;      ///< The runner: the life state and the claim.
  const MethodDesc& method;  ///< The method that is called.
  /// The features this device has unlocked (J2, #29): the bits of its grant
  /// (Server::granted_by), 0 without one.
  std::uint64_t granted = 0;
  std::uint8_t caller = 0;  ///< The caller's role (E4); 0 until roles exist.
};

/// A check before a hook: Rpc::Ok lets the call go on, any other Rpc is the answer, and
/// the hook does not run. A plain function: it keeps no state of its own.
using CallCheck = link::Rpc (*)(const CallCtx& ctx);

/// The answer of a life state to a call. Running (and only Running) serves: Ok. Otherwise
/// FailedPrecondition while the device is Unclaimed or the claim is on and nobody owns it
/// (claim it first), and Unimplemented in every other state (Boot, Check, LinkWait,
/// LinkLost, Safe). @param state the life state now
/// @param needs_owner true when the claim is on and nobody owns the device
/// (Runner::needs_owner) @return Rpc::Ok when the call may run, or the answer
constexpr link::Rpc LifeAnswer(Life state, bool needs_owner) {
  if (state == Life::Running) {
    return link::Rpc::Ok;
  }
  return state == Life::Unclaimed || needs_owner ? link::Rpc::FailedPrecondition
                                                 : link::Rpc::Unimplemented;
}

/// The first check of a Server: LifeAnswer of the runner's state and claim. @param ctx
/// the call @return Rpc::Ok when the call may run, or the answer
inline link::Rpc LifeCheck(const CallCtx& ctx) {
  return LifeAnswer(ctx.runner.life(), ctx.runner.needs_owner());
}

/// The check of a method that features sell (docs/grants.md): PermissionDenied when one
/// of its feature bits is not granted, so its hook does not run; Ok otherwise, and always
/// for a method with no feature. Its reason, for a Link that carries one, is "feature not
/// granted" (kFeatureNotGranted). @param ctx the call @return Rpc::Ok when every bit is
/// granted, or PermissionDenied
constexpr link::Rpc FeatureCheck(const CallCtx& ctx) {
  return (ctx.method.features & ~ctx.granted) == 0 ? link::Rpc::Ok
                                                   : link::Rpc::PermissionDenied;
}

/// The reason of FeatureCheck's refusal.
inline constexpr const char* kFeatureNotGranted = "feature not granted";

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_APP_CALL_CHECK_HPP_
