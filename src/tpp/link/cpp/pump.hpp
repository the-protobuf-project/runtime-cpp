/**
 * @file pump.hpp
 * The Transport concept (api.md section 7) and LinkBase::pump: receive, tick, poll_send and send in one call.
 * The transport's own side is three calls: facts() (once, at construction), send(unit) and receive(buffer); and, when it can tell,
 * connected(), which pump turns into up and down. A transport that reports events instead calls link.up, link.down and link.mtu_changed.
 */
#ifndef TPP_LINK_CPP_PUMP_HPP_
#define TPP_LINK_CPP_PUMP_HPP_

#include <concepts>

#include "tpp/link/cpp/typed.hpp"

namespace tpp::link {

/** What a transport offers: facts(), send(unit) -> Status (Ok or WouldBlock: the refused unit is kept), receive(buffer) -> Result<size_t>. */
template <class T>
concept Transport = requires(T& t, std::span<const std::byte> unit, std::span<std::byte> buf) {
  { t.facts() } -> std::convertible_to<Facts>;
  { t.send(unit) } -> std::same_as<Status>;
  { t.receive(buf) } -> std::same_as<Result<std::size_t>>;
};

/** A transport that can say whether it is connected; pump then calls up on the rising edge and down on the falling edge. */
template <class T>
concept ConnectionAware = Transport<T> && requires(T& t) {
  { t.connected() } -> std::convertible_to<bool>;
};

/** The definition of LinkBase::flush (documented where it is declared). */
template <class Transport>
bool LinkBase::flush(Transport& t, std::uint64_t now) {
  for (;;) {
    if (held_ == 0) {
      const Result<std::size_t> n = poll_send(std::span<std::byte>(b_.tx, b_.tx_n), now);
      if (!n || n.value() == 0) return true;
      held_ = static_cast<std::uint32_t>(n.value());
    }
    const Status s = t.send(std::span<const std::byte>(b_.tx, held_));
    if (s == Status::WouldBlock) return false;  // kept: it was taken from the core and is sent first next time
    held_ = 0;                                  // sent, or a hard error: the core retransmits what needs it
  }
}

/** The definition of LinkBase::pump (documented where it is declared). */
template <class Transport>
std::uint64_t LinkBase::pump(Transport& t, std::uint64_t now) {
  static_assert(tpp::link::Transport<Transport>, "a Transport has facts(), send(span) -> Status and receive(span) -> Result<size_t>");
  now_ = now;
  if constexpr (ConnectionAware<Transport>) {
    const bool up_now = t.connected();
    if (up_now && !connected_) {
      // Without Config::nonce this is weak (the address, a counter and the clock): give a random or persistent counter where there is one.
      const std::uint32_t mix = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(this) >> 3) * 0x9E3779B1u;
      const std::uint32_t n = nonce_ != nullptr ? nonce_() : mix ^ (++restarts_ * 0x85EBCA6Bu) ^ static_cast<std::uint32_t>(now);
      (void)up(n | 1u, now);
    } else if (!up_now && connected_) {
      (void)down(now);
    }
    connected_ = up_now;
  }
  bool clear = flush(t, now);
  for (int i = 0; i < 32; ++i) {  // at most 32 units per call, so that one chatty peer cannot hold the loop
    const Result<std::size_t> n = t.receive(std::span<std::byte>(b_.rx, b_.rx_n));
    if (!n || n.value() == 0) break;
    (void)receive(std::span<const std::byte>(b_.rx, n.value()), now);
    clear = flush(t, now) && clear;
  }
  (void)tick(now);
  clear = flush(t, now) && clear;
  return clear ? next_deadline() : now + 1;
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_PUMP_HPP_
