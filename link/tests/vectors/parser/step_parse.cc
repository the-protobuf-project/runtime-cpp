// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/step_parse.cc step_parse.cc: the grammar of vectors.md
 * section 2 as a table: for each verb its positional token, its keys, its arrow.
 * @ingroup link_tests */
#include "link/tests/vectors/parser/step_parse.h"

#include "link/tests/vectors/parser/names.h"
#include "link/tests/vectors/parser/step_spec.h"

namespace linkvec {
namespace {

// Checks the names that Check cannot: RESULT, event, state, deadline, event arg,
// counters.
bool CheckNames(const Spec& spec, Step const* st, std::string* error) {
  std::int32_t v = 0;
  std::uint32_t u = 0;
  switch (spec.op) {
    case Op::kGotEvent: {
      if (!LookupEvent(st->pos, &u)) {
        *error = "unknown event '" + st->pos + "'";
        return false;
      }
      if (st->Find("status") != nullptr && st->pos != "STREAM_FAILED") {
        *error = "event " + st->pos + ": status is only for STREAM_FAILED";
        return false;
      }
      const std::string* arg = st->Find("arg");
      if (arg != nullptr &&
          (!EventTakesArg(st->pos) || !LookupEventArg(st->pos, *arg, &v))) {
        *error = "event " + st->pos + ": bad or unexpected arg '" + *arg + "'";
        return false;
      }
      return true;
    }
    case Op::kEphemeral: {
      Bytes key;
      return (ParseBytes(st->pos, &key) && key.size() == 32) ||
             (*error = "ephemeral: expected 64 hex digits", false);
    }
    case Op::kState:
      if (!LookupState(st->pos, &u)) {
        *error = "unknown state '" + st->pos + "'";
        return false;
      }
      return true;
    case Op::kDeadline:
      if (st->pos != "-" && !CheckValue(Ty::kDec64, st->pos)) {
        *error = "deadline: expected milliseconds or -, got '" + st->pos + "'";
        return false;
      }
      return true;
    case Op::kCount:
      for (const Arg& a : st->args) {
        if (FindCounter(a.key) == nullptr || !CheckValue(Ty::kDec32, a.value)) {
          *error = "count: unknown counter or bad value '" + a.key + "=" + a.value + "'";
          return false;
        }
      }
      return !st->args.empty() || (*error = "count: no counter given", false);
    default:
      break;
  }
  const bool handler = spec.op == Op::kOnMessage || spec.op == Op::kOnRequest ||
                       spec.op == Op::kOnItem;  // only a handler may answer MALFORMED
  if (spec.op == Op::kConsume && *st->Find("side") != "caller" &&
      *st->Find("side") != "callee") {
    *error = "consume: side is caller or callee, got '" + *st->Find("side") + "'";
    return false;
  }
  if (spec.arrow == Ty::kName &&
      !(handler ? LookupHandlerResult(st->result, &v) : LookupResult(st->result, &v))) {
    *error = "unknown RESULT '" + st->result + "'";
    return false;
  }
  if (spec.op == Op::kCall && (st->result == "OK") != (st->Find("call") != nullptr)) {
    *error = "call: '-> OK call=N' needs the call id, any other RESULT has none";
    return false;
  }
  return true;
}

}  // namespace

/// Parses the tokens of one step line into *out; false with the reason in *error.
bool ParseStep(const std::vector<std::string>& tokens, const std::string& text, int line,
               Step* out, std::string* error) {
  *out = Step();
  out->line = line;
  out->text = text;
  if (tokens[0] == "run") {
    if (tokens.size() != 2) {
      *error = "run: expected 'run NAME'";
      return false;
    }
    out->op = Op::kRun;
    out->pos = tokens[1];
    return true;
  }
  const Spec* spec = FindSpec(tokens);
  if (spec == nullptr) {
    *error = "unknown step '" + tokens[0] +
             (tokens[0] == "got" && tokens.size() > 1 ? " " + tokens[1] : "") + "'";
    return false;
  }
  out->op = spec->op;
  bool arrow = false;
  bool pos_seen = false;
  std::size_t i = spec->sub != nullptr ? 2 : 1;
  if (spec->op == Op::kOnRequest && tokens.size() > i && tokens[i] == "reply") {
    out->args.push_back({"reply", "1"});
    ++i;
  }
  for (; i < tokens.size(); ++i) {
    const std::string& tok = tokens[i];
    const std::size_t eq = tok.find('=');
    if (tok == "->") {
      arrow = true;
    } else if (arrow) {
      if (!out->result.empty() && (spec->op != Op::kCall || eq == std::string::npos)) {
        *error = "unexpected '" + tok + "' after the result";
        return false;
      }
      if (eq != std::string::npos && spec->op == Op::kCall &&
          tok.compare(0, eq, "call") == 0) {
        out->args.push_back({"call", tok.substr(eq + 1)});
        if (!CheckValue(Ty::kDec32, tok.substr(eq + 1))) {
          *error = "call=N: expected a decimal number";
          return false;
        }
      } else if (out->result.empty()) {
        out->result = tok;
      } else {
        *error = "unexpected '" + tok + "' after the result";
        return false;
      }
    } else if (eq == std::string::npos) {
      if (spec->pos == Ty::kNone || pos_seen) {
        *error = "unexpected token '" + tok + "'";
        return false;
      }
      if (!CheckValue(spec->pos, tok)) {
        *error = "expected " + std::string(TyText(spec->pos)) + ", got '" + tok + "'";
        return false;
      }
      out->pos = tok;
      pos_seen = true;
    } else {
      const std::string key = tok.substr(0, eq);
      const std::string val = tok.substr(eq + 1);
      Ty ty = Ty::kNone;
      if (spec->op == Op::kCount) {
        ty = Ty::kDec32;
      }
      for (const KeySpec& k : spec->keys) {
        if (k.key != nullptr && key == k.key) {
          ty = k.ty;
        }
      }
      if (ty == Ty::kNone || out->Find(key) != nullptr || !CheckValue(ty, val)) {
        *error = (ty == Ty::kNone             ? "unknown key '"
                  : out->Find(key) != nullptr ? "repeated key '"
                                              : "bad value for '") +
                 key + "'" +
                 (ty == Ty::kNone || out->Find(key) != nullptr
                      ? ""
                      : ", expected " + std::string(TyText(ty)));
        return false;
      }
      out->args.push_back({key, val});
    }
  }
  if ((spec->pos != Ty::kNone && !pos_seen) ||
      (spec->arrow != Ty::kNone && !(arrow && !out->result.empty())) ||
      (spec->arrow == Ty::kNone && arrow)) {
    *error = "missing or unexpected '->' or positional value in '" + text + "'";
    return false;
  }
  for (const KeySpec& k : spec->keys) {
    if (k.key != nullptr && k.required && out->Find(k.key) == nullptr) {
      *error = std::string("missing key '") + k.key + "'";
      return false;
    }
  }
  if (spec->arrow != Ty::kName && spec->arrow != Ty::kNone &&
      !CheckValue(spec->arrow, out->result)) {
    *error = "expected after '->' " + std::string(TyText(spec->arrow)) + ", got '" +
             out->result + "'";
    return false;
  }
  if (spec->op == Op::kOnRequest && out->Find("reply") != nullptr &&
      (out->Find("status") == nullptr || out->Find("payload") == nullptr)) {
    *error = "on_request reply: needs status=N and payload=BYTES";
    return false;
  }
  return CheckNames(*spec, out, error);
}

}  // namespace linkvec
