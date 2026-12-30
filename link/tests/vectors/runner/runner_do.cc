// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/vectors/runner/runner_do.cc runner_do.cc: the steps that do something: each maps to one call of the C API, and its result is checked. @ingroup link_tests */
#include <string>

#include "link/tests/vectors/parser/bytes.h"
#include "link/tests/vectors/parser/names.h"
#include "link/tests/vectors/runner/runner.h"

namespace linkvec {
namespace {

constexpr std::size_t kGuard = 16;  // bytes after the buffer given to poll_send, which must stay untouched
constexpr std::uint8_t kFill = 0xA5;
const std::uint8_t kNoBytes[1] = {0};  // the pointer given for an empty payload: never NULL, never read

/// The data of b, or a valid pointer when it is empty.
const std::uint8_t* Ptr(const Bytes& b) {
  return b.empty() ? kNoBytes : b.data();
}

/// The result the step expects, from the handler names for a handler step.
std::int32_t Want(const Step& s) {
  std::int32_t v = 0;
  const bool handler = s.op == Op::kOnMessage || s.op == Op::kOnRequest;
  return (handler ? LookupHandlerResult(s.result, &v) : LookupResult(s.result, &v)) ? v : 0;
}

/// Link result callback: hands it to the Runner.
void ResultThunk(void* user, const tpp_link_result* r) {
  static_cast<Runner*>(user)->OnResult(r);
}

}  // namespace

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

/// Sets the clock to ms for the step named verb; false (and a failure) when it would go back.
bool Runner::SetClock(const char* verb, std::uint64_t ms) {
  if (ms < now_) {
    Fail("the clock goes back: " + std::string(verb) + " " + std::to_string(ms) + " after " + std::to_string(now_));
    return false;
  }
  now_ = ms;
  return true;
}

/// The clock step: sets the time of the case without entering the core.
void Runner::DoClock(const Step& s) {
  std::uint64_t ms = 0;
  (void)ParseDec(s.pos, &ms);
  (void)SetClock("clock", ms);  // nothing enters the core: no timer runs and nothing can be reported
}

/// Every other step that does something: now, up, down, set_mtu, nonce, rx, cancel, reply, ping, close, handlers.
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
      Expect(tpp_link_transport_up(link_, nonce, now_), TPP_LINK_OK, "tpp_link_transport_up");
      return;
    case Op::kDown:
      Expect(tpp_link_transport_down(link_, now_), TPP_LINK_OK, "tpp_link_transport_down");
      return;
    case Op::kSetMtu:
      if (Expect(tpp_link_set_mtu(link_, static_cast<std::uint32_t>(n), now_), TPP_LINK_OK, "tpp_link_set_mtu")) {
        cfg_.mtu = static_cast<std::uint32_t>(n);
        max_mtu_ = max_mtu_ > cfg_.mtu ? max_mtu_ : cfg_.mtu;
      }
      return;
    case Op::kNonce:
      nonces_.push_back(nonce);
      return;
    case Op::kRx:
      Expect(tpp_link_receive(link_, Ptr(data), static_cast<std::uint32_t>(data.size()), now_), TPP_LINK_OK, "tpp_link_receive");
      return;
    case Op::kCancel:
      Expect(tpp_link_cancel(link_, static_cast<std::uint32_t>(s.Num("call")), now_), Want(s), "tpp_link_cancel");
      return;
    case Op::kReply: {
      const Bytes p = s.Data("payload");
      Expect(tpp_link_reply(link_, static_cast<std::uint32_t>(s.Num("call")), static_cast<std::int32_t>(s.Num("status")), Ptr(p),
                            static_cast<std::uint32_t>(p.size()), now_),
             Want(s), "tpp_link_reply");
      return;
    }
    case Op::kPing:
      Expect(tpp_link_ping(link_, this, &ResultThunk, now_), Want(s), "tpp_link_ping");
      return;
    case Op::kClose:
      Expect(tpp_link_close(link_, static_cast<std::uint32_t>(s.Num("reason")), now_), Want(s), "tpp_link_close");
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

/// The call step: starts a call with the keys written and checks the result and the call id.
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
  if (Expect(tpp_link_call(link_, &a, &call_id, now_), Want(s), "tpp_link_call") && s.result == "OK" && call_id != s.Num("call")) {
    Fail("tpp_link_call call id: expected " + std::to_string(s.Num("call")) + ", actual " + std::to_string(call_id));
  }
}

/// The tx step: one poll_send into a buffer of exactly the wire unit size, with a guard behind it.
void Runner::DoTx(const Step& s) {
  Bytes want;
  (void)ParseBytes(s.pos, &want);
  tpp_link_config unit = cfg_;
  unit.mtu = max_mtu_;  // a message started before a smaller set_mtu keeps its larger unit
  const std::uint32_t cap = tpp_link_wire_unit_size(&unit);
  if (cap == 0) {
    Fail("tpp_link_wire_unit_size returned 0");
    return;
  }
  std::vector<std::uint8_t> buf(cap + kGuard, kFill);
  std::uint32_t n = UINT32_MAX;
  if (!Expect(tpp_link_poll_send(link_, buf.data(), cap, &n, now_), TPP_LINK_OK, "tpp_link_poll_send")) {
    return;
  }
  if (n > cap) {
    Fail("tpp_link_poll_send: out_len " + std::to_string(n) + " is above the buffer size " + std::to_string(cap));
    return;
  }
  for (std::size_t i = cap; i < buf.size(); ++i) {
    if (buf[i] != kFill) {
      Fail("tpp_link_poll_send wrote beyond the buffer of " + std::to_string(cap) + " bytes");
      return;
    }
  }
  const Bytes got(buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(n));
  if (got != want) {
    Fail("tx " + std::string(want.empty() ? "(nothing expected) " : "") + BytesMismatch(want, got));
  }
}

}  // namespace linkvec
