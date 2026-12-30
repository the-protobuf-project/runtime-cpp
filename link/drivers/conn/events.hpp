// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/events.hpp
 * The events hook in the C++ pump (api.md section 7.1), the same rule as
 * tpp_link_conn_step in step.c: events, then receive, tick and send, then events again,
 * at most 16 rounds per call. Only for Connection::pump (conn.hpp); an application never
 * includes it.
 * @ingroup link_conn */
#ifndef TPP_LINK_DRIVERS_CONN_EVENTS_HPP_
#define TPP_LINK_DRIVERS_CONN_EVENTS_HPP_

#include <cstdint>

#include "link/drivers/conn/conn.h"
#include "tpp/link/cpp/pump.hpp"

namespace tpp::link::detail {

/** Rounds (events handled, each followed by one pump) of one call; then the next time is
 * now, as in the C step. */
inline constexpr std::uint32_t kMaxEventRounds = 16;
/** A transport seen without its connected(): LinkBase::pump then starts and ends no
 * handshake of its own, the events do. */
template <class T> class Unwatched {
 public:
  /** Over t, which must outlive it. @param t the transport */
  explicit Unwatched(T& t) : t_(t) {}
  /** The facts of t. @return the facts of t */
  Facts facts() const {
    return t_.facts();
  }
  /** Sends one unit through t. @param unit the payload bytes @return Status::Ok, or the
   * error as above */
  Status send(std::span<const std::byte> unit) {
    return t_.send(unit);
  }
  /** Receives one unit or chunk through t. @param buf the buffer @return the bytes
   * received, 0 when none waits, or the error */
  Result<std::size_t> receive(std::span<std::byte> buf) {
    return t_.receive(buf);
  }

 private:
  T& t_;  ///< The transport.
};

/** The next event: an UP kept for want of a nonce first, then the hook's. False for none
 * now; an error of the hook is no event. @param c the C connection @param ev receives the
 * event @return true and the event, false for none now */
inline bool NextEvent(tpp_link_conn& c, tpp_link_conn_event& ev) {
  if (c.pending_unit != 0) {
    ev = {TPP_LINK_CONN_UP, c.pending_unit};
    return true;
  }
  ev = {};
  return c.hooks->events(c.slot.bytes, &ev) > 0;
}

/**
 * Applies one event to l. UP: the nonce of c.nonce (the configuration's or the driver's;
 none, or 0, keeps the UP in c.pending_unit and returns false, with
 * the link untouched), then mtu_changed(unit), then up. DOWN: down. UNIT: mtu_changed. A
 kind that is none of these changes nothing. A unit size that the link refuses (0, or
 * above Limits::mtu: InvalidArgument, as tpp_link_set_mtu answers in the C step) is never
 ignored silently: the UP is consumed, up is not called, the link stays down, and the
 refusal
 * is in LinkBase::unit_status(), which Connection::status() returns; pump has no result
 to carry it, as it returns a time.
 @param c the C connection @param l the link @param ev the event @param now the time now,
 in ms @return true when the event was applied, false when an UP waits for a nonce */
inline bool ApplyEvent(tpp_link_conn& c, LinkBase& l, const tpp_link_conn_event& ev,
                       std::uint64_t now) {
  switch (ev.kind) {
    case TPP_LINK_CONN_UP: {
      if (ev.unit ==
          0) {  // no unit size: refused as the C step does, and unit_status() says so
        (void)l.mtu_changed(0, now);
        return true;
      }
      const std::uint32_t nonce = c.nonce == nullptr ? 0u : c.nonce(c.nonce_user);
      if (nonce == 0) {
        c.pending_unit = ev.unit;
        return false;
      }
      c.pending_unit = 0;
      if (l.mtu_changed(ev.unit, now).ok()) {
        (void)l.up(nonce, now);
      }
      return true;
    }
    case TPP_LINK_CONN_DOWN:
      (void)l.down(now);
      return true;
    case TPP_LINK_CONN_UNIT:
      (void)l.mtu_changed(ev.unit, now);
      return true;
    default:
      return true;
  }
}

/**
 * One call of Connection::pump for a driver with an events hook: the events that are
 there, then LinkBase::pump (receive, tick, send) over t, then events
 * again; each further event starts another round, at most kMaxEventRounds (then the
 result is now). A pump is the last call: an events call that gave no event
 * is followed by one more pump before the call returns, because the hook may have read
 its port into a hand-over that only a pump gives to the link (api.md
 * section 7.1). An UP without a nonce ends the call at once, the link untouched, and the
 result is now + kNonceRetryMs. Otherwise the result is the one of the
 * last pump: when to come back, now + 1 while a unit is held back.
 @param c the C connection @param l the link @param t the transport @param now the time
 now, in ms @return when to come back, in the caller's ms */
template <class T>
std::uint64_t PumpEvents(tpp_link_conn& c, LinkBase& l, T& t, std::uint64_t now) {
  Unwatched<T> io(t);
  std::uint64_t next = now;
  for (std::uint32_t rounds = 0;;) {
    tpp_link_conn_event ev;
    const bool have = NextEvent(c, ev);
    if (have && !ApplyEvent(c, l, ev, now)) {
      return now + kNonceRetryMs;
    }
    next = l.pump(io, now);
    if (!have && rounds > 0) {
      break;  // the pump has run since the last event, none is left, and this pump was
              // the last call
    }
    if (++rounds >= kMaxEventRounds) {
      return now;  // another event may wait
    }
  }
  return next;
}

}  // namespace tpp::link::detail

#endif  // TPP_LINK_DRIVERS_CONN_EVENTS_HPP_
