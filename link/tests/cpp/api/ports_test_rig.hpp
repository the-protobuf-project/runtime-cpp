// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/cpp/api/ports_test_rig.hpp The rig of ports_test.cc: its constants, types and helpers, apart from its tests. @ingroup link_tests */
#ifndef LINK_TESTS_CPP_API_PORTS_TEST_RIG_HPP_
#define LINK_TESTS_CPP_API_PORTS_TEST_RIG_HPP_

#include "link/tests/cpp/rig/stream_rig.hpp"

namespace tpp_test {
constexpr Topic<Reading> kTopic{.id = 32, .channel = 1};
constexpr Topic<Reading> kAcked{.id = 33, .channel = 1, .acknowledged = true};
constexpr Method<Interval, Interval> kSet{.id = 34, .channel = 2};
constexpr std::chrono::milliseconds kDeadline{300};
constexpr auto kNoop = [](const Interval&, Reply<Interval>) {};
constexpr auto kNoItems = [](Incoming<Interval>&) {};
constexpr auto kNoRpc = [](Rpc) {};
constexpr auto kNoOutcome = [](const Outcome<Interval>&) {};
constexpr auto kNoSum = [](Incoming<Interval>&, Reply<Interval>) {};
constexpr auto kNoStream = [](Incoming<Interval>&, StreamReply<Interval>) {};

/// The operations a port may have, as concepts: a requires-expression outside a template is a hard error, inside one an operation that does not exist is false.
template <class P>
concept CanSend = requires(P p) { p.Send(Reading{}, 0); };
template <class P>
concept CanSubscribe = requires(P p) { p.Subscribe([](const Reading&) {}); };
template <class P>
concept CanCallUnary = requires(P p) { p.Call(Interval{}, kNoOutcome, 0); };
template <class P>
concept CanServeUnary = requires(P p) { p.Serve(kNoop); };
template <class P>
concept CanCallClient = requires(P p) { p.Call(kNoOutcome, 0); };
template <class P>
concept CanServeClient = requires(P p) { p.Serve(kNoSum); };
template <class P>
concept CanCallServer = requires(P p) { p.Call(Interval{}, kNoItems, kNoRpc, 0); };
template <class P>
concept CanCallBidi = requires(P p) { p.Call(kNoItems, kNoRpc, 0); };
template <class P>
concept CanServeStream = requires(P p) { p.Serve(kNoStream); };

// A wrong call does not compile: a publisher cannot subscribe, a caller cannot serve, a callee cannot call; a Port can do both.
static_assert(CanSend<TopicPublisher<Reading>> && !CanSubscribe<TopicPublisher<Reading>>);
static_assert(CanSubscribe<TopicSubscriber<Reading>> && !CanSend<TopicSubscriber<Reading>>);
static_assert(CanSend<TopicPort<Reading>> && CanSubscribe<TopicPort<Reading>>);
static_assert(CanCallUnary<UnaryCaller<Interval, Interval>> && !CanServeUnary<UnaryCaller<Interval, Interval>>);
static_assert(CanServeUnary<UnaryCallee<Interval, Interval>> && !CanCallUnary<UnaryCallee<Interval, Interval>>);
static_assert(CanCallUnary<UnaryPort<Interval, Interval>> && CanServeUnary<UnaryPort<Interval, Interval>>);
static_assert(CanCallClient<ClientStreamCaller<Interval, Interval>> && !CanServeClient<ClientStreamCaller<Interval, Interval>>);
static_assert(CanServeClient<ClientStreamCallee<Interval, Interval>> && !CanCallClient<ClientStreamCallee<Interval, Interval>>);
static_assert(CanCallClient<ClientStreamPort<Interval, Interval>> && CanServeClient<ClientStreamPort<Interval, Interval>>);
static_assert(CanCallServer<ServerStreamCaller<Interval, Interval>> && !CanServeStream<ServerStreamCaller<Interval, Interval>>);
static_assert(CanServeStream<ServerStreamCallee<Interval, Interval>> && !CanCallServer<ServerStreamCallee<Interval, Interval>>);
static_assert(CanCallServer<ServerStreamPort<Interval, Interval>> && CanServeStream<ServerStreamPort<Interval, Interval>>);
static_assert(CanCallBidi<BidiStreamCaller<Interval, Interval>> && !CanServeStream<BidiStreamCaller<Interval, Interval>>);
static_assert(CanServeStream<BidiStreamCallee<Interval, Interval>> && !CanCallBidi<BidiStreamCallee<Interval, Interval>>);
static_assert(CanCallBidi<BidiStreamPort<Interval, Interval>> && CanServeStream<BidiStreamPort<Interval, Interval>>);
}  // namespace tpp_test

#endif  // LINK_TESTS_CPP_API_PORTS_TEST_RIG_HPP_
