// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/include/tpp/firmware/app/app.hpp app.hpp: what every application
 * base has in common, written once, so that the base a generator writes for a product is
 * tables and bindings only: the runner, the optional member functions of the application
 * that the base calls only if they exist, and the answer to a call that checks the life
 * state first. @ingroup fw_app */
#ifndef TPP_FIRMWARE_APP_HPP_
#define TPP_FIRMWARE_APP_HPP_

#include <cstring>
#include <type_traits>

#include "tpp/firmware/app/call_check.hpp"
#include "tpp/firmware/core/runner.hpp"
#include "tpp/firmware/transport/transport.hpp"

namespace tpp::fw {

/// The number of an enum field as it came from the peer. nanopb accepts every number,
/// also one that the enum does not have, and C++ lets nobody read such an enum: so look
/// at the number first, and use the field only when the number is a known one.
/// @param field the enum field @return the number as it came
template <class E> std::int32_t NumberOf(const E& field) {
  static_assert(std::is_enum_v<E> && std::is_trivially_copyable_v<E>,
                "NumberOf is for an enum field of a message");
  std::underlying_type_t<E> number;
  std::memcpy(&number, &field, sizeof number);
  return static_cast<std::int32_t>(number);
}

/// The base of a generated application base (BlinkApp, ...). App is the owner's class. It
/// may have started(), link_up() and link_lost(); each is called if it exists.
template <class App>
class AppBase {  // NOLINT(bugprone-crtp-constructor-accessibility): the generated base
                 // between AppBase and App constructs it
 public:
  /// The runner of this program, for alarms and posts; valid after bind_runner. @return
  /// the runner of this program, for alarms and posts
  Runner& runner() {
    return *runner_;
  }
  /// For a firmware with both USB and Bluetooth (config/bluetooth.ini: enabled =
  /// switchable): which one the device uses from its next start on;
  /// runner().restart(runner().now()) makes that now. Ok: it is kept in the flash.
  /// Unsupported when the firmware does not have both. @param on true for Bluetooth,
  /// false for USB @return Ok, or why not
  link::Status use_bluetooth(bool on) {
    return UseBluetooth(on);
  }

 protected:
  /// Joins the application to the runner and to the Connection: started() runs from
  /// Runner::start when Check ends, link_up() and link_lost() from the pump when the
  /// session opens and when it is lost. Ok, or why the Connection could not be attached.
  /// @param conn the connection @param r the runner @return Ok, or why not
  link::Status bind_runner(link::Connection conn, Runner& r) {
    runner_ = &r;
    // The hooks of App change it, so the pointee is not const.
    // NOLINTBEGIN(misc-const-correctness)
    App* const app = static_cast<App*>(this);
    // NOLINTEND(misc-const-correctness)
    r.on_start(Hook<std::uint64_t>([app](std::uint64_t) {
      (void)app;  // unused when the App has no started(): no capture warning
      if constexpr (requires(App& a) { a.started(); }) {
        app->started();
      }
    }));
    r.on_link_up(Hook<std::uint64_t>([app](std::uint64_t) {
      (void)app;  // unused when the App has no link_up()
      if constexpr (requires(App& a) { a.link_up(); }) {
        app->link_up();
      }
    }));
    r.on_link_lost(Hook<std::uint64_t>([app](std::uint64_t) {
      (void)app;  // unused when the App has no link_lost()
      if constexpr (requires(App& a) { a.link_lost(); }) {
        app->link_lost();
      }
    }));
    return r.attach(conn);
  }

  /// True when commands may be served now (the runner is Running). In Safe, and before
  /// the start, it is false. @return true when commands may be served now (the runner is
  /// Running)
  bool serving() const {
    return runner_ != nullptr && runner_->serving();
  }

  /// The handler of one method, for a generated binding: runs call(rep), which fills rep
  /// and returns the Rpc of the call, and answers it. In a state that serves no commands
  /// (Boot, Check, LinkWait, Safe) the method is not run and the answer is Unimplemented,
  /// or FailedPrecondition while the claim is on and nobody owns the device: claim it
  /// first. The method has already run when Link refuses the reply, so Link keeps it
  /// (Limits::parked); Busy comes back only when every place is full, and then the host
  /// sends the request again. @param reply the reply of the call @param rep the reply
  /// message call fills @param call fills rep and returns the Rpc of the call @return the
  /// status of the answer
  template <class Rep, class F>
  link::Status answer(const link::Reply<Rep>& reply, Rep& rep, const F& call) {
    const link::Rpc life =
        runner_ == nullptr
            ? link::Rpc::Unimplemented
            : LifeAnswer(
                  runner_->life(),
                  runner_->needs_owner());  // the rule of LifeCheck (call_check.hpp)
    const link::Rpc rc = life == link::Rpc::Ok ? call(rep) : life;
    const bool taken = rc == link::Rpc::Ok ? reply.ok(rep).ok() : reply.fail(rc).ok();
    return taken ? link::Status(link::Status::Ok) : link::Status(link::Status::Busy);
  }

 private:
  Runner* runner_ = nullptr;  ///< Set by bind_runner.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_APP_HPP_
