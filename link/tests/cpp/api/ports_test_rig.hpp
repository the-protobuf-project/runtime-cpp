// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/api/ports_test_rig.hpp The rig of ports_test.cc: its constants,
 * types and helpers, apart from its tests. @ingroup link_tests */
#ifndef LINK_TESTS_CPP_API_PORTS_TEST_RIG_HPP_
#define LINK_TESTS_CPP_API_PORTS_TEST_RIG_HPP_

#include "link/tests/cpp/rig/stream_rig.hpp"

namespace tpp_test {
/// A best-effort topic on channel 1.
constexpr Topic<Reading> kTopic{.id = 32, .channel = 1};
/// An acknowledged topic on channel 1.
constexpr Topic<Reading> kAcked{.id = 33, .channel = 1, .acknowledged = true};
/// A unary method on channel 2.
constexpr Method<Interval, Interval> kSet{.id = 34, .channel = 2};
/// The deadline of the calls.
constexpr std::chrono::milliseconds kDeadline{300};
/// A unary handler that does nothing.
constexpr auto kNoop = [](const Interval&, Reply<Interval>) {};
/// An item handler that does nothing.
constexpr auto kNoItems = [](Incoming<Interval>&) {};
/// An end handler that does nothing.
constexpr auto kNoRpc = [](Rpc) {};
/// An outcome handler that does nothing.
constexpr auto kNoOutcome = [](const Outcome<Interval>&) {};
/// A client-stream handler that does nothing.
constexpr auto kNoSum = [](Incoming<Interval>&, Reply<Interval>) {};
/// A server or bidi stream handler that does nothing.
constexpr auto kNoStream = [](Incoming<Interval>&, StreamReply<Interval>) {};

// The operations a port may have, as concepts: a requires-expression outside a template
// is a hard error, inside one an operation that does not exist is false.
/// P can Send.
template <class P>
concept CanSend = requires(P p) { p.Send(Reading{}, 0); };
/// P can Subscribe.
template <class P>
concept CanSubscribe = requires(P p) { p.Subscribe([](const Reading&) {}); };
/// P can make a unary Call.
template <class P>
concept CanCallUnary = requires(P p) { p.Call(Interval{}, kNoOutcome, 0); };
/// P can Serve a unary call.
template <class P>
concept CanServeUnary = requires(P p) { p.Serve(kNoop); };
/// P can make a client-stream Call.
template <class P>
concept CanCallClient = requires(P p) { p.Call(kNoOutcome, 0); };
/// P can Serve a client-stream call.
template <class P>
concept CanServeClient = requires(P p) { p.Serve(kNoSum); };
/// P can make a server-stream Call.
template <class P>
concept CanCallServer = requires(P p) { p.Call(Interval{}, kNoItems, kNoRpc, 0); };
/// P can make a bidi Call.
template <class P>
concept CanCallBidi = requires(P p) { p.Call(kNoItems, kNoRpc, 0); };
/// P can Serve a server or bidi stream.
template <class P>
concept CanServeStream = requires(P p) { p.Serve(kNoStream); };

}  // namespace tpp_test

#endif  // LINK_TESTS_CPP_API_PORTS_TEST_RIG_HPP_
