// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/harness/sec_harness.h sec_harness.h: what a protected session
 * needs from the build of the test: a crypto interface with fixed keys, the key lookup,
 * the counters and the test hook of the send counter. The runner knows only this
 * interface; the implementation (runner_sec.cc, with the host provider) is linked into
 * the tests that have the option and the provider, and registers itself.
 * @ingroup link_tests */
#ifndef TPP_TESTS_VEC_SEC_HARNESS_H_
#define TPP_TESTS_VEC_SEC_HARNESS_H_

#include <cstdint>
#include <memory>
#include <string>

#include "link/tests/vectors/parser/bytes.h"
#include "link/tests/vectors/parser/model.h"
#include "tpp/link.h"

namespace linkvec {

/** The four counters of a build with security. */
struct SecCounters {
  /** PLAIN, NO_KEYS, REPLAY and AUTH of spec.md section 3.6. */
  std::uint32_t plain = 0, no_keys = 0, replay = 0, auth = 0;
};

/** The security part of one link case: it owns the crypto interface, the fixed keys and
 * the scratch buffer of the link, and lives as long as the runner. */
class SecHarness {
 public:
  /** Nothing to release by default. */
  virtual ~SecHarness() = default;
  /** Makes link a required side with the keys and the key_id of the case
   * (tpp_link_security_enable); an error text, or empty for OK. */
  virtual std::string Enable(tpp_link* link, const LinkKeys& keys) = 0;
  /** Queues one more private key for the key-pair source: each is used once, when the
   * core asks for a key pair (an "ephemeral" step). */
  virtual void Ephemeral(const Bytes& priv) = 0;
  /** The test hook: the next SEALED packet the link builds takes this counter (a
   * "send_counter" step); an error text, or empty for OK. */
  virtual std::string SetCounter(tpp_link* link, std::uint32_t counter) = 0;
  /** Reads the four counters of the link; false when the build cannot. */
  virtual bool Counters(const tpp_link* link, SecCounters* out) = 0;
};

/** Makes the harness of one case. */
using SecFactory = std::unique_ptr<SecHarness> (*)();

/** Registers the factory of this binary (a static initializer of the library that has the
 * option and the provider); a second call replaces the first. */
void RegisterSecurity(SecFactory factory);

/** The registered factory, or null when this binary cannot run protected sessions: its
 * cases are skipped. */
SecFactory Security();

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_SEC_HARNESS_H_
