// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/ports_unary.hpp
 * The ports of a unary method (generator.md 12.6): UnaryCaller, UnaryCallee and
 * UnaryPort, which has both. Made by a generated service from its Binding and the
 * descriptor and deadline of the flat layer. The return types are written with their
 * namespace: a member function named Call that returns Result<Call> changes the meaning
 * of Call, and GCC rejects it.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_PORTS_UNARY_HPP_
#define TPP_LINK_CPP_PORTS_UNARY_HPP_

#include "tpp/link/cpp/service.hpp"
#include "tpp/link/cpp/typed.hpp"

namespace tpp::link {

/** The caller of a unary method. */
template <class Req, class Rep> class UnaryCaller {
 public:
  /** The caller of m on the link of b; deadline is the default of Call. @param b the
   * binding of the service to its link @param m the method @param deadline the deadline
   */
  constexpr UnaryCaller(Binding b, const Method<Req, Rep>& m,
                        std::chrono::milliseconds deadline)
      : b_(b), m_(m), d_(deadline) {}
  /** Calls with the default deadline of the member; done(const Outcome<Rep>&) runs once.
   * A local rejection is the status of the result, and nothing was sent. @param req the
   * request @param done runs once with the outcome @param now the time now, in ms @return
   * the value, or the error as above */
  template <class F>
  [[nodiscard]] Result<tpp::link::Call> Call(const Req& req, const F& done,
                                             std::uint64_t now) const {
    return Call(req, done, now, d_);
  }
  /** As above with the deadline of this call. @param req the request @param done runs
   * once with the outcome @param now the time now, in ms @param deadline the deadline
   * @return the value, or the error as above */
  template <class F>
  [[nodiscard]] Result<tpp::link::Call> Call(const Req& req, const F& done,
                                             std::uint64_t now,
                                             std::chrono::milliseconds deadline) const {
    if (!b_.status) {
      return b_.status;
    }
    return b_.link->call(m_, req, deadline_ms(deadline), done, now);
  }

 private:
  Binding b_;                    ///< The link and the result of Use.
  Method<Req, Rep> m_;           ///< The id and the channel.
  std::chrono::milliseconds d_;  ///< The default deadline.
};

/** The callee of a unary method. */
template <class Req, class Rep> class UnaryCallee {
 public:
  /** The callee of m on the link of b. @param b the binding of the service to its link
   * @param m the method */
  constexpr UnaryCallee(Binding b, const Method<Req, Rep>& m) : b_(b), m_(m) {}
  /** Installs f(const Req&, Reply<Rep>), which returns Status, as the handler.
   * InvalidArgument when the id is served already: the first handler stays. @param f the
   * handler @return Status::Ok, or the error as above */
  template <class F> Status Serve(const F& f) const {
    return b_.status ? b_.link->serve(m_, f) : b_.status;
  }

 private:
  Binding b_;           ///< The link and the result of Use.
  Method<Req, Rep> m_;  ///< The id and the channel.
};

/** A unary method of a service generated with role=both: it calls and it serves. */
template <class Req, class Rep>
class UnaryPort : public UnaryCaller<Req, Rep>,
                  public UnaryCallee<Req, Rep> {  // NOLINT(misc-multiple-inheritance):
                                                  // role=both is the two roles
 public:
  /** The port of m on the link of b; deadline is the default of Call. @param b the
   * binding of the service to its link @param m the method @param deadline the deadline
   */
  constexpr UnaryPort(Binding b, const Method<Req, Rep>& m,
                      std::chrono::milliseconds deadline)
      : UnaryCaller<Req, Rep>(b, m, deadline), UnaryCallee<Req, Rep>(b, m) {}
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_PORTS_UNARY_HPP_
