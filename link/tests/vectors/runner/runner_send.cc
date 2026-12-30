// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/runner/runner_send.cc runner_send.cc: the doing steps that
 * send: publish, call and tx, each checked against the vector. @ingroup link_tests */
#include <string>
#include <vector>

#include "link/tests/vectors/parser/bytes.h"
#include "link/tests/vectors/runner/runner.h"
#include "link/tests/vectors/runner/runner_do.h"

namespace linkvec {
using namespace runner_do;  // NOLINT(google-build-using-namespace): the helpers of the
                            // doing steps

/// The publish step: publishes with the keys written and checks the result.
void Runner::DoPublish(const Step& s) {
  const Bytes p = s.Data("payload");
  tpp_link_publish_args a = {};
  a.struct_size = sizeof a;
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.payload = Ptr(p);
  a.user = this;
  a.on_result = &ResultThunk;
  a.channel = static_cast<std::uint32_t>(s.Num("ch"));
  a.id = static_cast<std::uint32_t>(s.Num("id"));
  a.flags = s.Num("ack") != 0 ? TPP_LINK_PUB_ACK : 0u;
  a.payload_len = static_cast<std::uint32_t>(p.size());
  Expect(tpp_link_publish(link_, &a, now_), Want(s), "tpp_link_publish");
}

/// The call step: starts a call with the keys written and checks the result and the call
/// id.
void Runner::DoCall(const Step& s) {
  const Bytes p = s.Data("payload");
  tpp_link_call_args a = {};
  a.struct_size = sizeof a;
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.payload = Ptr(p);
  a.user = this;
  a.on_result = &ResultThunk;
  a.channel = static_cast<std::uint32_t>(s.Num("ch"));
  a.id = static_cast<std::uint32_t>(s.Num("id"));
  a.deadline_ms = static_cast<std::uint32_t>(s.Num("deadline"));
  a.payload_len = static_cast<std::uint32_t>(p.size());
  std::uint32_t call_id = 0;
  if (Expect(tpp_link_call(link_, &a, &call_id, now_), Want(s), "tpp_link_call") &&
      s.result == "OK" && call_id != s.Num("call")) {
    Fail("tpp_link_call call id: expected " + std::to_string(s.Num("call")) +
         ", actual " + std::to_string(call_id));
  }
}

/// The tx step: one poll_send into a buffer of exactly the wire unit size, with a guard
/// behind it.
void Runner::DoTx(const Step& s) {
  Bytes want;
  (void)ParseBytes(s.pos, &want);
  tpp_link_config unit = cfg_;
  unit.mtu =
      max_mtu_;  // a message started before a smaller set_mtu keeps its larger unit
  const std::uint32_t cap = tpp_link_wire_unit_size(&unit);
  if (cap == 0) {
    Fail("tpp_link_wire_unit_size returned 0");
    return;
  }
  std::vector<std::uint8_t> buf(cap + kGuard, kFill);
  std::uint32_t n = UINT32_MAX;
  if (!Expect(tpp_link_poll_send(link_, buf.data(), cap, &n, now_), TPP_LINK_OK,
              "tpp_link_poll_send")) {
    return;
  }
  if (n > cap) {
    Fail("tpp_link_poll_send: out_len " + std::to_string(n) +
         " is above the buffer size " + std::to_string(cap));
    return;
  }
  for (std::size_t i = cap; i < buf.size(); ++i) {
    if (buf[i] != kFill) {
      Fail("tpp_link_poll_send wrote beyond the buffer of " + std::to_string(cap) +
           " bytes");
      return;
    }
  }
  const Bytes got(buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(n));
  if (got != want) {
    Fail("tx " + std::string(want.empty() ? "(nothing expected) " : "") +
         BytesMismatch(want, got));
  }
}

}  // namespace linkvec
