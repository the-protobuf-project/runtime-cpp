// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/methods.hpp
 * Topic and the four kinds of method of the C++ layer: an id, a channel and the payload
 * types (api.md section 5.1, spec.md section 7.7). Included by types.hpp.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_METHODS_HPP_
#define TPP_LINK_CPP_METHODS_HPP_

#include <cstdint>

namespace tpp::link {

/** A publish channel: an id, a channel and the payload type T; acknowledged asks for the
 * peer's final ACK. */
template <class T> struct Topic {
  std::uint32_t id;       ///< Message id, 32.. (table position + 31).
  std::uint32_t channel;  ///< Channel 1..channels-1.
  /// True: the publish is acknowledged (TPP_LINK_PUB_ACK), else best effort.
  bool acknowledged = false;
};

/** A method: an id, a channel, the request type and the reply type. A call is always
 * acknowledged. */
template <class Req, class Rep> struct Method {
  std::uint32_t id;       ///< Message id, 32...
  std::uint32_t channel;  ///< Channel 1..channels-1.
};

/** A method with a request stream and one reply (spec.md section 7.7): the REQUEST has no
 * payload, then one ITEM per Item and an END, then the REPLY holds Rep. */
template <class Item, class Rep> struct RequestStreamMethod {
  std::uint32_t id;  ///< Message id, 32...
  /// Channel 1..channels-1; a long stream should have one of its own (spec.md
  /// section 7.7).
  std::uint32_t channel;
};

/** A method with one request and a reply stream: the REQUEST holds Req, then one RITEM
 * per Item, then the REPLY has no payload (status Ok). */
template <class Req, class Item> struct ReplyStreamMethod {
  std::uint32_t id;       ///< Message id, 32...
  std::uint32_t channel;  ///< Channel 1..channels-1.
};

/** A method with a request stream of ReqItem and a reply stream of RepItem: the REQUEST
 * has no payload, ITEMs and an END go one way, RITEMs the other, the REPLY has no
 * payload. */
template <class ReqItem, class RepItem> struct BothStreamsMethod {
  std::uint32_t id;       ///< Message id, 32...
  std::uint32_t channel;  ///< Channel 1..channels-1.
};
}  // namespace tpp::link

#endif  // TPP_LINK_CPP_METHODS_HPP_
