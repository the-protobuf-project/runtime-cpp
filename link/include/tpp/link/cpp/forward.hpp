// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/cpp/forward.hpp
 * Forward declarations of the classes and templates of the C++ layer that LinkBase names before they are defined (call.hpp, stream_call.hpp), so base.hpp stays short.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_FORWARD_HPP_
#define TPP_LINK_CPP_FORWARD_HPP_

namespace tpp::link {

class Call;                                        ///< A call in flight (call.hpp).
template <class Rep> class Reply;                  ///< The right to answer one served call (call.hpp).
template <class Rep> struct Outcome;               ///< The end of a call (call.hpp).
template <class Item> class RequestStreamCall;     ///< A call in flight whose request is a stream (stream_call.hpp).
template <class Item> class StreamReply;           ///< The right to answer one served call with a stream (stream_call.hpp).
template <class T> struct Incoming;                ///< What a handler of a streaming call is told (stream_call.hpp).

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_FORWARD_HPP_
