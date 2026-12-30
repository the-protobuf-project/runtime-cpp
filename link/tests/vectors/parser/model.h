// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/model.h model.h: what a parsed linkvec file is made
 * of: cases with their link configuration and steps. @ingroup link_tests */
#ifndef TPP_TESTS_VEC_MODEL_H_
#define TPP_TESTS_VEC_MODEL_H_

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "link/tests/vectors/parser/bytes.h"

namespace linkvec {

/** The "link" keys of vectors.md section 2 with their defaults. */
struct LinkKeys {
  /** Own max_packet of HELLO. */
  std::uint32_t max_packet = 244;
  /** Transport unit size. */
  std::uint32_t mtu = 20;
  /** Channels 0..channels-1. */
  std::uint32_t channels = 4;
  /** Largest payload received and sent. */
  std::uint32_t max_message = 1024;
  /** Reassembly slots. */
  std::uint32_t rx_slots = 2;
  /** Transmit slots. */
  std::uint32_t tx_slots = 2;
  /** Entries of each call table. */
  std::uint32_t max_calls = 4;
  /** Fragments the peer may have outstanding. */
  std::uint32_t frag_window = 8;
  /** Acknowledgement timeout in ms; 0 is the spec default for the mode. */
  std::uint32_t ack_timeout = 0;
  /** Retries; 0 is the default. */
  std::uint32_t retries = 0;
  /** Reassembly timeout in ms. */
  std::uint32_t reassembly_timeout = 3000;
  /** Setup timeout in ms. */
  std::uint32_t setup_timeout = 10000;
  /** Transport fact: units arrive whole. */
  bool boundaries = true;
  /** Transport fact: corrupt units are not delivered. */
  bool integrity = true;
  /** Transport fact: units arrive in order. */
  bool ordered = true;
  /** Transport fact: every unit arrives while connected. */
  bool reliable = true;
  /** Entries n of the name table. */
  std::uint32_t names = 0;
  /** d(0)..d(n) when "digests" was given, else empty. */
  std::vector<std::uint32_t> digests;
  /** Digest of the payload schemas. */
  std::uint32_t schema = 0;
  /** Codec ids, most preferred first. */
  std::vector<std::uint8_t> codecs = {1};
  /** Own W of HELLO (streaming calls, vectors.md section 2); 0 is a side that does not
   * stream. */
  std::uint32_t stream_window = 0;
  /** "security=required" (vectors.md "Protected sessions"); false is a side that is off.
   */
  bool secure = false;
  /** The key_id of this side's own handshakes, 0 to 255. */
  std::uint32_t key_id = 0;
  /** The pre-shared keys ("keys=ID:KEY,..."): id and 32 bytes each. */
  std::vector<std::pair<std::uint32_t, Bytes>> keys;
};

/** The operation of one step: those that do something, kClock (sets the time, enters
 * nothing), those that check, and the function cases. */
enum class Op : std::uint8_t {
  kRun,  ///< "run NAME": only inside the parser, replaced by the macro's steps
  kClock,
  kNow,
  kUp,
  kDown,
  kSetMtu,
  kNonce,
  kRx,
  kTx,
  kPublish,
  kCall,
  kCancel,
  kReply,
  kPing,
  kClose,
  kOnMessage,
  kOnRequest,
  kGotMessage,
  kGotRequest,
  kGotResult,
  kGotEvent,
  kState,
  kCount,
  kDeadline,
  kItem,
  kEnd,
  kRitem,
  kConsume,
  kOnItem,
  kGotItem,
  kGotRitem,  ///< streaming calls
  kEphemeral,
  /// protected sessions: set the next fixed key, set the next send counter (nothing
  /// enters the core)
  kSendCounter,
  kCrc,
  kCobsEncode,
  kCobsDecode  ///< the function cases: Parser::Close tells them by op >= kCrc
};

/** One key=value argument of a step, as written. */
struct Arg {
  /** The key. */
  std::string key;
  /** The value text, already checked by the parser. */
  std::string value;
};

/** One step of a case. Values are kept as text, checked at parse time; the getters read
 * them. */
struct Step {
  /** What the step does. */
  Op op = Op::kNow;
  /** Line in the file. */
  int line = 0;
  /** Line of the "run" that inserted this step from a macro; 0 when written in the case
   * itself. */
  int run_line = 0;
  /** The macro the step came from, or empty. */
  std::string macro;
  /** The step as written, without the comment. */
  std::string text;
  /** The positional token: milliseconds, nonce, bytes, event or state name, "-" ... */
  std::string pos;
  /** The key=value arguments before "->" (and "call=N" after it for a call). */
  std::vector<Arg> args;
  /** What follows "->": a RESULT name, a CRC, bytes or ERROR. Empty when there is no
   * arrow. */
  std::string result;

  /** The value of key, or null when the step does not have it. */
  const std::string* Find(const std::string& key) const {
    for (const Arg& a : args) {
      if (a.key == key) {
        return &a.value;
      }
    }
    return nullptr;
  }

  /** The decimal value of key; 0 when the step does not have it (the parser has checked
   * every value it has). */
  std::uint64_t Num(const std::string& key) const {
    std::uint64_t v = 0;
    const std::string* s = Find(key);
    return s != nullptr && ParseDec(*s, &v) ? v : 0;
  }

  /** The bytes of key; empty when the step does not have it. */
  Bytes Data(const std::string& key) const {
    Bytes b;
    const std::string* s = Find(key);
    if (s != nullptr) {
      (void)ParseBytes(*s, &b);
    }
    return b;
  }
};

/** One case: a link case (steps drive a link) or a function case (one crc, cobs_encode or
 * cobs_decode step). */
struct Case {
  /** The name after "case". */
  std::string name;
  /** Line of "case". */
  int line = 0;
  /** Line of "end". */
  int end_line = 0;
  /** The informative "ref" text. */
  std::string ref;
  /** The configuration of the link under test. */
  LinkKeys link;
  /** Names of events that are not recorded ("ignore event NAME"). */
  std::vector<std::string> ignored;
  /** The steps, macros expanded. */
  std::vector<Step> steps;
  /** True for a function case. */
  bool function = false;
};

/** A parsed file. */
struct File {
  /** The path as given to the parser. */
  std::string path;
  /** The cases in file order. */
  std::vector<Case> cases;
};

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_MODEL_H_
