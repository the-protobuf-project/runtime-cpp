// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/cpp/ports.hpp
 * The generic port classes of a generated service (generator.md 12.6, runtime-cpp's side of the service API): one for each kind of member and side, and the Port that has
 * both sides (role=both). A generated service holds a Binding (service.hpp) and makes a port from it and the flat constants each time one of its members is called:
 *   topic          TopicPublisher<T>          TopicSubscriber<T>          TopicPort<T>
 *   unary          UnaryCaller<Req, Rep>      UnaryCallee<Req, Rep>       UnaryPort<Req, Rep>
 *   client stream  ClientStreamCaller<I, Rep> ClientStreamCallee<I, Rep>  ClientStreamPort<I, Rep>
 *   server stream  ServerStreamCaller<Req, I> ServerStreamCallee<Req, I>  ServerStreamPort<Req, I>
 *   both streams   BidiStreamCaller<A, B>     BidiStreamCallee<A, B>      BidiStreamPort<A, B>
 * The ports have no heap and no state but the link, the result of Use, the id, the channel and the default deadline. The codec of a message is CodecFor<T>, chosen at
 * compile time as in LinkBase. Include tpp/link.hpp, which includes this.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_PORTS_HPP_
#define TPP_LINK_CPP_PORTS_HPP_

#include "tpp/link/cpp/ports_stream.hpp"
#include "tpp/link/cpp/ports_topic.hpp"
#include "tpp/link/cpp/ports_unary.hpp"
#include "tpp/link/cpp/service.hpp"

#endif  // TPP_LINK_CPP_PORTS_HPP_
