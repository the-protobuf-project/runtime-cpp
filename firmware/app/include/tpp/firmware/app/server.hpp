// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/include/tpp/firmware/app/server.hpp
 * @brief Server: serves the unary methods of generated services through a fixed chain of
 * checks (runtime-cpp#28).
 *
 * The checks decide whether a call may run (call_check.hpp), the hook computes the reply,
 * and the server gives the answer to Link: the three jobs that AppBase::answer did in one
 * place, kept apart as the interceptors, handlers and server of gRPC are.
 *
 * @code
 * tpp::fw::Server<2> server(conn, runner);
 * server.use(tpp::fw::LifeCheck);
 * server.serve(service.Switch(), kSwitch, [this](const SwitchRequest& q, State& s) {
 * return Switch(q, s); }); server.start();
 * @endcode
 *
 * No heap: the chain is a std::array, and each served method is one handler of Link
 * (Limits::handlers) that holds a pointer to the server, a pointer to the MethodDesc and
 * the hook. Streams are not served yet: they will need the chain at the start of the
 * call, the hook of each item, and an answer for a stream that is refused after it
 * started. They are left to a later issue.
 * @ingroup fw_app */
#ifndef TPP_FIRMWARE_APP_SERVER_HPP_
#define TPP_FIRMWARE_APP_SERVER_HPP_

#include <array>
#include <concepts>
#include <cstddef>
#include <type_traits>

#include "tpp/firmware/app/call_check.hpp"

namespace tpp::fw {

/// A hook of a unary method: fills the reply and returns its Rpc. Link keeps it by value
/// in a handler of its own fixed size, so it must be small (two pointers, such as a
/// lambda that captures `this`) and trivially copyable.
template <class H, class Req, class Rep>
concept UnaryHook = std::is_invocable_r_v<link::Rpc, const H&, const Req&, Rep&> &&
                    std::is_trivially_copyable_v<H> && sizeof(H) <= 2 * sizeof(void*);

/// What the server needs of a reply: ok(rep) and fail(rpc), each returning whether Link
/// took the answer. Link's Reply<Rep> is one; a test may bring its own.
template <class R, class Rep>
concept ReplyOf = requires(const R& reply, const Rep& rep, link::Rpc rpc) {
  { reply.ok(rep) } -> std::same_as<link::Status>;
  { reply.fail(rpc) } -> std::same_as<link::Status>;
};

/// Serves generated services on one Connection. Each call goes through the checks in the
/// order use() added them, then the hook. Not copyable and not movable: the handlers that
/// Link keeps hold its address, so it must live as long as the Connection serves.
/// @tparam MaxChecks the most checks the chain holds
template <std::size_t MaxChecks> class Server {
  static_assert(MaxChecks > 0, "a Server needs room for LifeCheck at least");

 public:
  /// A server with an empty chain; add LifeCheck first. @param conn the Connection of the
  /// services @param runner the runner of the program
  Server(link::Connection conn, Runner& runner) : conn_(conn), runner_(runner) {}
  Server(const Server&) = delete;             ///< Not copyable.
  Server& operator=(const Server&) = delete;  ///< Not assignable.

  /// Adds a check at the end of the chain. @param added the check, not null @return Ok;
  /// InvalidArgument for null; BufferTooSmall when the chain is full
  [[nodiscard]] link::Status use(CallCheck added) {
    if (added == nullptr) {
      return link::Status::InvalidArgument;
    }
    if (count_ == MaxChecks) {
      return link::Status::BufferTooSmall;
    }
    checks_[count_++] = added;
    return link::Status::Ok;
  }

  /// Serves a unary method: for each call Link runs the chain, and the hook only when
  /// every check let the call go on.
  /// @param port the callee of the method, from the generated service @param method what
  /// the generator says about it; it must outlive the server
  /// @param hook fills the reply and returns its Rpc @return Ok, or why Link refused the
  /// handler (InvalidArgument when the method is served already)
  template <class Req, class Rep, UnaryHook<Req, Rep> Hook>
  [[nodiscard]] link::Status serve(const link::UnaryCallee<Req, Rep>& port,
                                   const MethodDesc& method, Hook hook) {
    return port.Serve([self = this, m = &method, hook](
                          const Req& request, link::Reply<Rep> reply) -> link::Status {
      Rep out{};
      return self->answer(*m, reply, out, [&](Rep& rep) { return hook(request, rep); });
    });
  }

  /// Attaches the Connection to the runner, which pumps it. @return Ok, or why the runner
  /// refused it
  [[nodiscard]] link::Status start() {
    return runner_.attach(conn_);
  }

  /// Runs the chain for one call of method. @param method the method called @return
  /// Rpc::Ok when every check let the call go on, else the first refusal
  [[nodiscard]] link::Rpc check(const MethodDesc& method) const {
    const CallCtx ctx{
        .runner = runner_, .method = method, .granted = granted_ ? *granted_ : 0};
    for (std::size_t i = 0; i < count_; ++i) {
      if (const link::Rpc rc = checks_[i](ctx); rc != link::Rpc::Ok) {
        return rc;
      }
    }
    return link::Rpc::Ok;
  }

  /// One call: the chain, then compute(rep) if the chain let it go on, then the answer.
  /// The handler that serve() installs calls it.
  /// @param method the method called @param reply where the answer goes @param rep the
  /// reply message @param compute fills rep and returns its Rpc
  /// @return Ok when Link took the answer; Busy when it did not (every parked place is
  /// full, Limits::parked), and the host will send the request again
  template <class Rep, ReplyOf<Rep> Reply, std::invocable<Rep&> Compute>
  [[nodiscard]] link::Status answer(const MethodDesc& method, const Reply& reply,
                                    Rep& rep, const Compute& compute) const {
    link::Rpc rc = check(method);
    if (rc == link::Rpc::Ok) {
      rc = compute(rep);
    }
    const link::Status taken = rc == link::Rpc::Ok ? reply.ok(rep) : reply.fail(rc);
    return taken.ok() ? link::Status::Ok : link::Status::Busy;
  }

  /// Reads the granted feature bits from granted at each call, for FeatureCheck
  /// (call_check.hpp): Grants::features(), which outlives the server. @param granted the
  /// bits
  void granted_by(const std::uint64_t& granted) {
    granted_ = &granted;
  }

  /// @return how many checks use() added
  [[nodiscard]] std::size_t checks() const {
    return count_;
  }

 private:
  link::Connection conn_;                   ///< The Connection of the services.
  const std::uint64_t* granted_ = nullptr;  ///< The granted feature bits, or none.
  /// The runner: the life state, and what pumps the Connection.
  Runner& runner_;
  std::array<CallCheck, MaxChecks> checks_{};  ///< The chain, in order.
  std::size_t count_ = 0;                      ///< How many checks the chain holds.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_APP_SERVER_HPP_
