// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/scenarios/scenarios_sec.cc Peers that must not open (the
 * README of this folder, "Protected peers"): protected peers with different keys, and a
 * protected peer against one that is not; see script.h. @ingroup link_tests */
#include <string>

#include "link/tests/interop/rig/script.h"

namespace tpp_interop {
namespace {
/// How long the peers try, ms of virtual time: several setup timeouts and handshakes.
constexpr std::uint64_t kTry = 30000;
/// V4 of the counters line: sessions_opened.
constexpr unsigned kSessionsOpened = 4;

/// What neither side may have done after the time: opened a session, delivered a message
/// or a request, or counted a session opened.
void ExpectNeverOpened(Script& s) {
  for (int side = 0; side < 2; ++side) {
    const std::string who(1, "AB"[side]);
    s.Expect(s.Count(side, "event OPEN") == 0, "peer " + who + " opened a session");
    s.Expect(s.Count(side, "message ") + s.Count(side, "request ") == 0,
             "peer " + who + " delivered something");
    s.Expect(s.Counter(side, kSessionsOpened) == 0,
             "peer " + who + " counts a session opened");
  }
}

/// Both peers are protected with keys that differ: both are told AUTH (event
/// SECURITY_REFUSED 8) and neither opens.
void WrongKey(Script& s) {
  s.Quiet(kTry);
  ExpectNeverOpened(s);
  for (int side = 0; side < 2; ++side) {
    s.Expect(s.Count(side, "event SECURITY_REFUSED 8") >= 1,
             std::string("peer ") + "AB"[side] + " was not told AUTH");
  }
  for (int side = 0; side < 2; ++side) {
    s.Expect(s.Count(side, "event SECURITY_REFUSED ") ==
                 s.Count(side, "event SECURITY_REFUSED 8"),
             std::string("peer ") + "AB"[side] + " was refused for another reason");
  }
}

/// One peer is protected and the other is not: the protected one says SECURITY_DIFFERS
/// (and, when it is the initiator, is answered UNSUPPORTED to its SECURE message: event
/// SECURITY_REFUSED 4), the other says nothing about security, and neither opens.
void OneSideOff(Script& s) {
  s.Quiet(kTry);
  ExpectNeverOpened(s);
  const std::size_t differs =
      s.Count(0, "event SECURITY_DIFFERS") + s.Count(1, "event SECURITY_DIFFERS");
  s.Expect(differs >= 1U, "nobody said SECURITY_DIFFERS");
  s.Expect(s.Count(0, "event SECURITY_DIFFERS") == 0 ||
               s.Count(1, "event SECURITY_DIFFERS") == 0,
           "both sides said SECURITY_DIFFERS");
  for (int side = 0; side < 2; ++side) {
    s.Expect(s.Count(side, "event SECURITY_REFUSED ") ==
                 s.Count(side, "event SECURITY_REFUSED 4"),
             std::string("peer ") + "AB"[side] +
                 " was refused for another reason than UNSUPPORTED");
  }
  const int off = s.Count(0, "event SECURITY_DIFFERS") != 0
                      ? 1
                      : 0;  // the side that said nothing: it has no protection
  s.Expect(s.Count(off, "event SECURITY_") == 0,
           "the unprotected peer reported a security event");
}
}  // namespace

/// Adds the scenarios of protected peers that must not open: a wrong key, one side
/// without protection.
void AddSecurityScenarios(std::vector<Scenario>* out) {
  out->push_back({"sec-wrong-key", 0, 0, false, &WrongKey, true});
  out->push_back({"sec-one-side-off", 0, 0, false, &OneSideOff, true});
}

}  // namespace tpp_interop
