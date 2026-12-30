// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/runner/runner_do.cc runner_do.cc: the steps that do
 * something: each maps to one call of the C API, and its result is checked (publish, call
 * and tx are in runner_send.cc). @ingroup link_tests */
#include <string>

#include "link/tests/vectors/parser/bytes.h"
#include "link/tests/vectors/parser/names.h"
#include "link/tests/vectors/runner/runner.h"
#include "link/tests/vectors/runner/runner_do.h"

namespace linkvec {
using namespace runner_do;  // NOLINT(google-build-using-namespace): the helpers of the
                            // doing steps

/// Runs a step that does something.
void Runner::Do(const Step& s) {
  switch (s.op) {
    case Op::kPublish:
      DoPublish(s);
      return;
    case Op::kCall:
      DoCall(s);
      return;
    case Op::kTx:
      DoTx(s);
      return;
    case Op::kItem:
    case Op::kEnd:
    case Op::kRitem:
    case Op::kConsume:
    case Op::kOnItem:
      DoStream(s);
      return;
    default:
      DoSimple(s);
      return;
  }
}

/// Sets the clock to ms for the step named verb; false (and a failure) when it would go
/// back.
bool Runner::SetClock(const char* verb, std::uint64_t ms) {
  if (ms < now_) {
    Fail("the clock goes back: " + std::string(verb) + " " + std::to_string(ms) +
         " after " + std::to_string(now_));
    return false;
  }
  now_ = ms;
  return true;
}

/// The clock step: sets the time of the case without entering the core.
void Runner::DoClock(const Step& s) {
  std::uint64_t ms = 0;
  (void)ParseDec(s.pos, &ms);
  (void)SetClock(
      "clock", ms);  // nothing enters the core: no timer runs and nothing can be reported
}

/// Every other step that does something: now, up, down, set_mtu, nonce, rx, cancel,
/// reply, ping, close, handlers.
void Runner::DoSimple(const Step& s) {
  Bytes data;
  (void)ParseBytes(s.pos, &data);
  std::uint64_t n = 0;
  (void)ParseDec(s.pos, &n);
  std::uint32_t nonce = 0;
  (void)ParseHex32(s.pos, &nonce);
  switch (s.op) {
    case Op::kNow:
      if (SetClock("now", n)) {
        Expect(tpp_link_tick(link_, now_), TPP_LINK_OK, "tpp_link_tick");
      }
      return;
    case Op::kUp:
      Expect(tpp_link_transport_up(link_, nonce, now_), TPP_LINK_OK,
             "tpp_link_transport_up");
      return;
    case Op::kDown:
      Expect(tpp_link_transport_down(link_, now_), TPP_LINK_OK,
             "tpp_link_transport_down");
      return;
    case Op::kSetMtu:
      if (Expect(tpp_link_set_mtu(link_, static_cast<std::uint32_t>(n), now_),
                 TPP_LINK_OK, "tpp_link_set_mtu")) {
        cfg_.mtu = static_cast<std::uint32_t>(n);
        max_mtu_ = max_mtu_ > cfg_.mtu ? max_mtu_ : cfg_.mtu;
      }
      return;
    case Op::kNonce:
      nonces_.push_back(nonce);
      return;
    case Op::kRx:
      Expect(tpp_link_receive(link_, Ptr(data), static_cast<std::uint32_t>(data.size()),
                              now_),
             TPP_LINK_OK, "tpp_link_receive");
      return;
    case Op::kCancel:
      Expect(tpp_link_cancel(link_, static_cast<std::uint32_t>(s.Num("call")), now_),
             Want(s), "tpp_link_cancel");
      return;
    case Op::kReply: {
      const Bytes p = s.Data("payload");
      Expect(tpp_link_reply(link_, static_cast<std::uint32_t>(s.Num("call")),
                            static_cast<std::int32_t>(s.Num("status")), Ptr(p),
                            static_cast<std::uint32_t>(p.size()), now_),
             Want(s), "tpp_link_reply");
      return;
    }
    case Op::kPing:
      Expect(tpp_link_ping(link_, this, &ResultThunk, now_), Want(s), "tpp_link_ping");
      return;
    case Op::kClose:
      Expect(tpp_link_close(link_, static_cast<std::uint32_t>(s.Num("reason")), now_),
             Want(s), "tpp_link_close");
      return;
    case Op::kOnMessage:
      message_result_ = Want(s);
      return;
    case Op::kOnRequest:
      request_result_ = Want(s);
      reply_inside_ = s.Find("reply") != nullptr;
      reply_status_ = static_cast<std::int32_t>(s.Num("status"));
      reply_payload_ = s.Data("payload");
      return;
    default:
      Fail("internal error: step is not a doing step");
      return;
  }
}

}  // namespace linkvec
