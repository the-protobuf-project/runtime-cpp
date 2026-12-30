// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/pump.hpp
 * The Transport concept (api.md section 7) and LinkBase::pump: receive, tick, poll_send
 * and send in one call. The transport's own side is three calls: facts() (once, at
 * construction), send(unit) and receive(buffer); and, when it can tell, connected(),
 * which pump turns into up and down. A transport that reports events instead calls
 * link.up, link.down and link.mtu_changed.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_PUMP_HPP_
#define TPP_LINK_CPP_PUMP_HPP_

#include <algorithm>
#include <concepts>
#include <cstdint>

#include "tpp/link/cpp/typed.hpp"

namespace tpp::link {

namespace detail {
/** When pump comes back after it refused to start a handshake for want of a nonce, in
 * milliseconds (the wait of the conn layer's step, too). */
inline constexpr std::uint64_t kNonceRetryMs = 100;
}  // namespace detail

/** What a transport offers: facts(), send(unit) -> Status (Ok or WouldBlock: the refused
 * unit is kept), receive(buffer) -> Result<size_t>. */
template <class T>
concept Transport =
    requires(T& t, std::span<const std::byte> unit, std::span<std::byte> buf) {
      { t.facts() } -> std::convertible_to<Facts>;
      { t.send(unit) } -> std::same_as<Status>;
      { t.receive(buf) } -> std::same_as<Result<std::size_t>>;
    };

/** A transport that can say whether it is connected; pump then calls up on the rising
 * edge and down on the falling edge. */
template <class T>
concept ConnectionAware = Transport<T> && requires(T& t) {
  { t.connected() } -> std::convertible_to<bool>;
};

/** The definition of LinkEntry::flush (documented where it is declared). */
template <class Transport> bool LinkEntry::flush(Transport& t, std::uint64_t now) {
  for (;;) {
    if (held_ == 0) {
      const Result<std::size_t> n = poll_send(std::span<std::byte>(b_.tx, b_.tx_n), now);
      if (!n || n.value() == 0) {
        return true;
      }
      held_ = static_cast<std::uint32_t>(n.value());
    }
    const Status s = t.send(std::span<const std::byte>(b_.tx, held_));
    if (s == Status::WouldBlock) {
      return false;  // kept: it was taken from the core and is sent first next time
    }
    held_ = 0;  // sent, or a hard error: the core retransmits what needs it
  }
}

/**
 * The definition of LinkBase::pump (documented where it is declared). The nonce of a
 * handshake that pump starts is the application's: Config::nonce, asked once for each
 * rising edge of connected(), and used as it is. Nothing is made up. With no source the
 * start is refused with InvalidArgument, and with a source that gives 0 with Io, as the
 * conn layer does (spec.md section 8.1: unpredictable, never 0). A refused start leaves
 * the link in Closed and untouched, remembers the status (nonce_status()), and pump asks
 * again after kNonceRetryMs.
 */
template <class Transport> std::uint64_t LinkBase::pump(Transport& t, std::uint64_t now) {
  static_assert(tpp::link::Transport<Transport>,
                "a Transport has facts(), send(span) -> Status and receive(span) -> "
                "Result<size_t>");
  now_ = now;
  std::uint64_t retry = UINT64_MAX;  // when to ask a source that had no value again
  if constexpr (ConnectionAware<Transport>) {
    bool up_now = t.connected();
    if (up_now && !connected_) {
      const std::uint32_t n = nonce_ != nullptr ? nonce_() : 0u;
      nonce_refused_ = nonce_ == nullptr ? Status::InvalidArgument
                       : n == 0          ? Status::Io
                                         : Status::Ok;
      if (nonce_refused_.ok()) {
        (void)up(n, now);
      } else {
        up_now = false;  // not started: the next pump sees the rising edge again
        retry = now + detail::kNonceRetryMs;
      }
    } else if (!up_now && connected_) {
      (void)down(now);
    }
    connected_ = up_now;
  }
  bool clear = flush(t, now);
  for (int i = 0; i < 32;
       ++i) {  // at most 32 units per call, so that one chatty peer cannot hold the loop
    const Result<std::size_t> n = t.receive(std::span<std::byte>(b_.rx, b_.rx_n));
    if (!n || n.value() == 0) {
      break;
    }
    (void)receive(std::span<const std::byte>(b_.rx, n.value()), now);
    clear = flush(t, now) && clear;
  }
  (void)tick(now);
  clear = flush(t, now) && clear;
  return clear ? std::min(next_deadline(), retry) : now + 1;
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_PUMP_HPP_
