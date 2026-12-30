// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/harness/fake_core.cc fake_core.cc: the state of the fake core
 * and the callbacks it emits (fake_link.cc has the tpp_link_* functions).
 * @ingroup link_tests */
#include "link/tests/vectors/harness/fake_core.h"

namespace linkvec {
namespace fake {
namespace {

void (*g_result_cb)(void*, const tpp_link_result*) =
    nullptr;  // the last on_result and its user, kept for EmitResult
void* g_result_user = nullptr;

}  // namespace

/// The one fake core, made on first use.
Core& Instance() {
  static Core core;
  return core;
}

/// Remembers the on_result of the last publish, call or ping, and its user, for
/// EmitResult.
void SetResultCallback(void (*cb)(void*, const tpp_link_result*), void* user) {
  g_result_cb = cb;
  g_result_user = user;
}

/// Restores the defaults and forgets the on_result.
void Reset() {
  Instance() = Core();
  g_result_cb = nullptr;
  g_result_user = nullptr;
}

/// Calls on_event of the configuration with code and arg, the way the core would.
void EmitEvent(std::uint32_t code, std::int32_t arg) {
  const Core& c = Instance();
  const tpp_link_event e = {
      sizeof(tpp_link_event), TPP_LINK_ABI_VERSION, c.link, code, arg, 0, 0};
  c.cfg.on_event(c.cfg.user, &e);
}

/// Calls on_message of the configuration with this message; returns what the handler
/// returned.
std::int32_t EmitMessage(std::uint32_t ch, std::uint32_t id, std::uint32_t ack,
                         const Bytes& payload) {
  const Core& c = Instance();
  const tpp_link_message m = {sizeof(tpp_link_message),
                              TPP_LINK_ABI_VERSION,
                              c.link,
                              payload.data(),
                              ch,
                              id,
                              ack,
                              static_cast<std::uint32_t>(payload.size())};
  return c.cfg.on_message(c.cfg.user, &m);
}

/// Calls on_request of the configuration with this request; returns what the handler
/// returned.
std::int32_t EmitRequest(std::uint32_t ch, std::uint32_t id, std::uint32_t call,
                         std::uint32_t deadline, const Bytes& payload) {
  const Core& c = Instance();
  const tpp_link_request q = {sizeof(tpp_link_request),
                              TPP_LINK_ABI_VERSION,
                              c.link,
                              payload.data(),
                              ch,
                              id,
                              call,
                              deadline,
                              static_cast<std::uint32_t>(payload.size()),
                              0};
  return c.cfg.on_request(c.cfg.user, &q);
}

/// Calls the on_result of the last publish, call or ping with call, status and payload.
void EmitResult(std::uint32_t call, std::uint32_t status, const Bytes& payload) {
  const Core& c = Instance();
  const tpp_link_result r = {sizeof(tpp_link_result),
                             TPP_LINK_ABI_VERSION,
                             c.link,
                             payload.data(),
                             call,
                             status,
                             static_cast<std::uint32_t>(payload.size()),
                             0};
  g_result_cb(g_result_user, &r);
}

/// Asks the nonce source of the configuration for a nonce, and returns it.
std::uint32_t AskNonce() {
  const Core& c = Instance();
  return c.cfg.nonce(c.cfg.user);
}

}  // namespace fake
}  // namespace linkvec
