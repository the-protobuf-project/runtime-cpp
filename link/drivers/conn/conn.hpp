// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/conn.hpp
 * The C++ side of link/drivers/conn: Storage<L> (storage.hpp) holds a Link<L> and the
 * connection to its transport (no heap, constant-initialised, so a static constinit
 * Storage is fine), a factory of a driver (udp.hpp, serial.hpp, memory.hpp) builds the
 * link inside it, and the Connection it returns is the same type for every transport:
 * change the transport and you change one line (the model is runtime-go, streams: Connect
 * owns what it opens, Use borrows and never closes). No exceptions, no RTTI. A factory
 * gives the link Config::nonce, or the default source of its driver (the source of the
 * board of the build) when the Config has none (make.hpp); this layer names no host.
 * @ingroup link_conn */
#ifndef TPP_LINK_DRIVERS_CONN_CONN_HPP_
#define TPP_LINK_DRIVERS_CONN_CONN_HPP_

#include <cstdint>

#include "link/drivers/conn/conn.h"
#include "link/drivers/conn/events.hpp"
#include "link/drivers/conn/ops_transport.hpp"
#include "link/drivers/conn/storage.hpp"
#include "tpp/link.hpp"

namespace tpp::link {

/** The same type for every transport: a copyable handle on a link built in a Storage.
 * Valid until close() or until the Storage ends. */
class Connection {
 public:
  /** An empty handle. */
  constexpr Connection() = default;
  /** A handle on the link of s, for the factories. @param s the storage of the link */
  explicit constexpr Connection(StorageBase* s) : s_(s) {}
  /** The link: publish, call, serve, on, state. Null once closed; check open() when in
   * doubt. @return the link */
  LinkBase* operator->() const {
    return s_ == nullptr ? nullptr : s_->link();
  }
  /** The link, as a reference; only while open(). @return the link, as a reference */
  LinkBase& operator*() const {
    return *s_->link();
  }
  /** True while the link lives. @return true while the link lives */
  bool open() const {
    return s_ != nullptr && s_->in_use();
  }
  /** Ok while the link lives, was initialised and took the latest unit size of its
   * driver; InvalidArgument when it refused one (LinkBase::unit_status); BadState once
   * closed. @return Status::Ok, or the error as above */
  Status status() const {
    return !open()            ? Status(Status::BadState)
           : s_->link()->ok() ? s_->link()->unit_status()
                              : s_->link()->status();
  }
  /**
   * Moves the bytes between the link and the transport: receive, tick, send. Returns when
 to come back, in the caller's milliseconds (UINT64_MAX: only an event).
   * A driver with an events hook (Bluetooth) is followed as tpp_link_conn_step does
 (api.md section 7.1; events.hpp): its events first, UP starting the handshake with
   * the unit size it gives, DOWN ending the session, UNIT changing the unit size, then
 the pump and the events again, at most 16 rounds (then the result is now), and one more
 pump after the last events call that gave no event, so that a pump is the last call;
   * the first call starts nothing. A driver without the hook is up from the first call,
 as it was.
 @param now the time now, in ms @return when to come back, in the caller's ms */
  std::uint64_t pump(std::uint64_t now) const {
    if (!open()) {
      return UINT64_MAX;
    }
    tpp_link_conn& c = s_->conn();
    c.last_ms = now;
    OpsTransport t(c.ops);
    if (c.hooks != nullptr && c.hooks->events != nullptr) {
      return detail::PumpEvents(c, *s_->link(), t, now);
    }
    return s_->link()->pump(t, now);
  }
  /**
   * Sleeps until bytes may be there or until (the caller's milliseconds; UINT64_MAX: for
 ever), with the wait hook of the driver: Ok, also when it returns early,
   * never late. Unsupported, and nothing slept, when the driver has none (its Connect is
 then driven by pump alone); BadState once closed. Call it with the time
   * pump gave back: for (;;) { next = c.pump(tpp_os_now_ms()); c.wait(next); }.
 @param until the time to wake at the latest, in the caller's ms @return Status::Ok, or
 the error as above */
  Status wait(std::uint64_t until) const {
    return open() ? Status::from_c(tpp_link_conn_wait(&s_->conn(), until))
                  : Status(Status::BadState);
  }
  /**
   * Ends a wait that sleeps, or the next one, from outside (api.md section 7.2): from a
 task or from an interrupt handler, with no allocation and no lock beyond the OS
   * port's critical section. The wait returns Ok, as when it returns early; a wake that
 finds nobody waiting is kept and the next wait returns at once; two wakes before a
   * wait end one wait. Ok; Unsupported when the driver has no wake hook or was given no
 signal (wake_signal of udp, serial and memory; bare metal has none); BadState once
   * closed. In a handler keep a pointer to this Connection, set before the interrupt is
 enabled; closing while it runs is a race of the application: stop the interrupt first.
 @return Status::Ok, or the error as above */
  Status wake() const {
    return open() ? Status::from_c(tpp_link_conn_wake(&s_->conn()))
                  : Status(Status::BadState);
  }
  /** Ends the link and closes what Connect opened (never what Use was given). Harmless
   * twice; every copy of the handle is then closed. */
  void close() const {
    if (s_ != nullptr) {
      s_->release();
    }
  }

 private:
  StorageBase* s_ = nullptr;  ///< The storage; null for an empty handle.
};

}  // namespace tpp::link

#endif  // TPP_LINK_DRIVERS_CONN_CONN_HPP_
