// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/ports_topic.hpp
 * The ports of a topic (generator.md 12.6): TopicPublisher, TopicSubscriber and
 * TopicPort, which has both. A generated service makes one from its Binding and the
 * descriptor of the flat layer each time its member is called, so the ports hold no state
 * of their own and nothing is allocated. A port of a service whose Use failed answers the
 * status of Use from every operation.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_PORTS_TOPIC_HPP_
#define TPP_LINK_CPP_PORTS_TOPIC_HPP_

#include "tpp/link/cpp/service.hpp"
#include "tpp/link/cpp/typed.hpp"

namespace tpp::link {

/** The publisher of a topic: the device side of a device-to-host topic. T is the request
 * message of the method. */
template <class T> class TopicPublisher {
 public:
  /** The publisher of topic t on the link of b. @param b the binding of the service to
   * its link @param t the topic */
  constexpr TopicPublisher(Binding b, const Topic<T>& t) : b_(b), t_(t) {}
  /** Publishes v, best effort (or acknowledged when the topic says so, without a result).
   * WouldBlock is normal: try again after Ev::CanSend. @param v the message @param now
   * the time now, in ms @return Status::Ok, or the error as above */
  Status Send(const T& v, std::uint64_t now) const {
    return b_.status ? b_.link->publish(t_, v, now) : b_.status;
  }
  /** Publishes v; for an acknowledged topic done(Rpc) runs once with the final status
   * (ignored for a best-effort topic). @param v the message @param now the time now, in
   * the caller's ms @param done runs with the final status @return Status::Ok, or the
   * error */
  template <class F> Status Send(const T& v, std::uint64_t now, const F& done) const {
    return b_.status ? b_.link->publish(t_, v, now, done) : b_.status;
  }

 private:
  Binding b_;   ///< The link and the result of Use.
  Topic<T> t_;  ///< The id, the channel and the acknowledged flag.
};

/** The subscriber of a topic: the host side of a device-to-host topic. */
template <class T> class TopicSubscriber {
 public:
  /** The subscriber of topic t on the link of b. @param b the binding of the service to
   * its link @param t the topic */
  constexpr TopicSubscriber(Binding b, const Topic<T>& t) : b_(b), t_(t) {}
  /** Installs f(const T&), which returns Status or nothing, as the handler of the topic;
   * a later Subscribe replaces it. The status of the claim of the entry. @param f the
   * handler of the topic @return Status::Ok, or the error as above */
  template <class F> Status Subscribe(const F& f) const {
    return b_.status ? b_.link->on(t_, f) : b_.status;
  }

 private:
  Binding b_;   ///< The link and the result of Use.
  Topic<T> t_;  ///< The id and the channel.
};

/** A topic of a service generated with role=both: it publishes and it subscribes. */
template <class T>
class TopicPort : public TopicPublisher<T>,
                  public TopicSubscriber<T> {  // NOLINT(misc-multiple-inheritance):
                                               // role=both is the two roles
 public:
  /** The port of topic t on the link of b. @param b the binding of the service to its
   * link @param t the topic */
  constexpr TopicPort(Binding b, const Topic<T>& t)
      : TopicPublisher<T>(b, t), TopicSubscriber<T>(b, t) {}
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_PORTS_TOPIC_HPP_
