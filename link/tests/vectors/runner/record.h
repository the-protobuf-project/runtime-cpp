// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/runner/record.h record.h: what the harness remembers
 * (callbacks, in order) and how it reports a failure. @ingroup link_tests */
#ifndef TPP_TESTS_VEC_RECORD_H_
#define TPP_TESTS_VEC_RECORD_H_

#include <cstdint>
#include <string>

#include "link/tests/vectors/parser/bytes.h"

namespace linkvec {

/** One callback of the link, recorded in the order it happened and compared by a "got"
 * step. */
struct Record {
  /** Which callback it was. */
  enum class Kind : std::uint8_t {
    kMessage,
    kRequest,
    kResult,
    kEvent,
    kItem,
    kRitem
  };
  /** The callback. */
  Kind kind = Kind::kEvent;
  /** Message and request: channel. */
  std::uint32_t channel = 0;
  /** Message and request: id. */
  std::uint32_t id = 0;
  /** Message: 1 when it was acknowledged. */
  std::uint32_t ack = 0;
  /** Request and result: call id (0 for a publish or a ping). */
  std::uint32_t call = 0;
  /** Request: milliseconds left. */
  std::uint32_t deadline = 0;
  /** Result: google.rpc.Code number. */
  std::uint32_t status = 0;
  /** Event: TPP_LINK_EV_* code. */
  std::uint32_t code = 0;
  /** Event: its argument. */
  std::int32_t arg = 0;
  /** Event: its second argument (STREAM_FAILED: the status of spec.md section 7.5). */
  std::int32_t arg2 = 0;
  /** Item and ritem: the call id is in call. Message, request and result: the payload
   * bytes (copied inside the callback). */
  Bytes payload;

  /** The record in the words of a "got" step, for example "message ch=1 id=33 ack=0
   * payload=0102". */
  std::string Describe() const;
};

/** Where and why a case failed. */
struct Failure {
  /** The vector file. */
  std::string file;
  /** The case name. */
  std::string name;
  /** Line of the failing step (the "end" line when callbacks were left over, the "case"
   * line for the setup). */
  int line = 0;
  /** The step as written; empty for the setup and the end of a case. */
  std::string step;
  /** When the step came from a macro: "macro NAME run at line N", else empty. */
  std::string via;
  /** What was expected and what was seen. */
  std::string message;

  /** "file:line: case NAME: [macro NAME run at line N: ] step: message" on one line. */
  std::string Format() const;
};

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_RECORD_H_
