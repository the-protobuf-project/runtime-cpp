// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/step_spec.cc step_spec.cc: the table of steps
 * (vectors.md section 2) and the value checks. @ingroup link_tests */
#include "link/tests/vectors/parser/step_spec.h"

#include "link/tests/vectors/parser/bytes.h"

namespace linkvec {
namespace {

constexpr KeySpec kEnd = {nullptr, Ty::kNone, false};

const Spec kSpecs[] = {
    {"clock", nullptr, Op::kClock, Ty::kDec64, Ty::kNone, {kEnd}},
    {"now", nullptr, Op::kNow, Ty::kDec64, Ty::kNone, {kEnd}},
    {"up", nullptr, Op::kUp, Ty::kHex32, Ty::kNone, {kEnd}},
    {"down", nullptr, Op::kDown, Ty::kNone, Ty::kNone, {kEnd}},
    {"set_mtu", nullptr, Op::kSetMtu, Ty::kDec32, Ty::kNone, {kEnd}},
    {"nonce", nullptr, Op::kNonce, Ty::kHex32, Ty::kNone, {kEnd}},
    {"rx", nullptr, Op::kRx, Ty::kBytes, Ty::kNone, {kEnd}},
    {"tx", nullptr, Op::kTx, Ty::kBytes, Ty::kNone, {kEnd}},
    {"publish",
     nullptr,
     Op::kPublish,
     Ty::kNone,
     Ty::kName,
     {{"ch", Ty::kDec32, true},
      {"id", Ty::kDec32, true},
      {"ack", Ty::kBit, true},
      {"payload", Ty::kBytes, true},
      kEnd}},
    {"call",
     nullptr,
     Op::kCall,
     Ty::kNone,
     Ty::kName,
     {{"ch", Ty::kDec32, true},
      {"id", Ty::kDec32, true},
      {"deadline", Ty::kDec32, true},
      {"payload", Ty::kBytes, true},
      kEnd}},
    {"cancel",
     nullptr,
     Op::kCancel,
     Ty::kNone,
     Ty::kName,
     {{"call", Ty::kDec32, true}, kEnd}},
    {"reply",
     nullptr,
     Op::kReply,
     Ty::kNone,
     Ty::kName,
     {{"call", Ty::kDec32, true},
      {"status", Ty::kDec32, true},
      {"payload", Ty::kBytes, true},
      kEnd}},
    {"ping", nullptr, Op::kPing, Ty::kNone, Ty::kName, {kEnd}},
    {"close",
     nullptr,
     Op::kClose,
     Ty::kNone,
     Ty::kName,
     {{"reason", Ty::kDec32, true}, kEnd}},
    {"on_message", nullptr, Op::kOnMessage, Ty::kNone, Ty::kName, {kEnd}},
    {"on_request",
     nullptr,
     Op::kOnRequest,
     Ty::kNone,
     Ty::kName,
     {{"status", Ty::kDec32, false}, {"payload", Ty::kBytes, false}, kEnd}},
    {"got",
     "message",
     Op::kGotMessage,
     Ty::kNone,
     Ty::kNone,
     {{"ch", Ty::kDec32, false},
      {"id", Ty::kDec32, false},
      {"ack", Ty::kBit, false},
      {"payload", Ty::kBytes, false},
      kEnd}},
    {"got",
     "request",
     Op::kGotRequest,
     Ty::kNone,
     Ty::kNone,
     {{"ch", Ty::kDec32, false},
      {"id", Ty::kDec32, false},
      {"call", Ty::kDec32, false},
      {"deadline", Ty::kDec32, false},
      {"payload", Ty::kBytes, false}}},
    {"got",
     "result",
     Op::kGotResult,
     Ty::kNone,
     Ty::kNone,
     {{"call", Ty::kDec32, false},
      {"status", Ty::kDec32, false},
      {"payload", Ty::kBytes, false},
      kEnd}},
    {"got",
     "event",
     Op::kGotEvent,
     Ty::kName,
     Ty::kNone,
     {{"arg", Ty::kName, false}, {"status", Ty::kDec32, false}, kEnd}},
    {"item",
     nullptr,
     Op::kItem,
     Ty::kNone,
     Ty::kName,
     {{"call", Ty::kDec32, true}, {"payload", Ty::kBytes, true}, kEnd}},
    {"end", nullptr, Op::kEnd, Ty::kNone, Ty::kName, {{"call", Ty::kDec32, true}, kEnd}},
    {"ritem",
     nullptr,
     Op::kRitem,
     Ty::kNone,
     Ty::kName,
     {{"call", Ty::kDec32, true}, {"payload", Ty::kBytes, true}, kEnd}},
    {"consume",
     nullptr,
     Op::kConsume,
     Ty::kNone,
     Ty::kName,
     {{"side", Ty::kName, true},
      {"call", Ty::kDec32, true},
      {"n", Ty::kDec32, true},
      kEnd}},
    {"on_item", nullptr, Op::kOnItem, Ty::kNone, Ty::kName, {kEnd}},
    {"got",
     "item",
     Op::kGotItem,
     Ty::kNone,
     Ty::kNone,
     {{"call", Ty::kDec32, false}, {"payload", Ty::kBytes, false}, kEnd}},
    {"got",
     "ritem",
     Op::kGotRitem,
     Ty::kNone,
     Ty::kNone,
     {{"call", Ty::kDec32, false}, {"payload", Ty::kBytes, false}, kEnd}},
    {"ephemeral", nullptr, Op::kEphemeral, Ty::kBytes, Ty::kNone, {kEnd}},
    {"send_counter", nullptr, Op::kSendCounter, Ty::kHex32, Ty::kNone, {kEnd}},
    {"state", nullptr, Op::kState, Ty::kName, Ty::kNone, {kEnd}},
    {"count", nullptr, Op::kCount, Ty::kNone, Ty::kNone, {kEnd}},
    {"deadline", nullptr, Op::kDeadline, Ty::kName, Ty::kNone, {kEnd}},
    {"crc",
     nullptr,
     Op::kCrc,
     Ty::kNone,
     Ty::kHex32,
     {{"prefix", Ty::kBytes, true}, {"packet", Ty::kBytes, true}, kEnd}},
    {"cobs_encode", nullptr, Op::kCobsEncode, Ty::kBytes, Ty::kBytes, {kEnd}},
    {"cobs_decode", nullptr, Op::kCobsDecode, Ty::kBytes, Ty::kBytesOrError, {kEnd}},
};

}  // namespace

/// True when v is a valid value of kind ty.
bool CheckValue(Ty ty, const std::string& v) {
  std::uint64_t n = 0;
  std::uint32_t n32 = 0;
  Bytes b;
  switch (ty) {
    case Ty::kDec32:
      return ParseDec32(v, &n32);
    case Ty::kDec64:
      return ParseDec(v, &n);
    case Ty::kHex32:
      return ParseHex32(v, &n32);
    case Ty::kBytes:
      return ParseBytes(v, &b);
    case Ty::kBit:
      return v == "0" || v == "1";
    case Ty::kBytesOrError:
      return v == "ERROR" || ParseBytes(v, &b);
    case Ty::kName:
      return !v.empty();
    case Ty::kNone:
      return false;
  }
  return false;
}

/// The kind of value in words, for an error message.
const char* TyText(Ty ty) {
  switch (ty) {
    case Ty::kDec32:
      return "a decimal number up to 4294967295";
    case Ty::kDec64:
      return "a decimal number";
    case Ty::kHex32:
      return "8 upper-case hex digits";
    case Ty::kBytes:
      return "bytes (even number of upper-case hex digits, or -)";
    case Ty::kBit:
      return "0 or 1";
    case Ty::kBytesOrError:
      return "bytes or ERROR";
    default:
      return "a name";
  }
}

/// Finds the spec of the step whose words are t; null when no step has this name.
const Spec* FindSpec(const std::vector<std::string>& t) {
  for (const Spec& s : kSpecs) {
    if (t[0] == s.verb && (s.sub == nullptr || (t.size() > 1 && t[1] == s.sub))) {
      return &s;
    }
  }
  return nullptr;
}

}  // namespace linkvec
