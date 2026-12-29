// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/cpp/link.hpp
 * Link<Limits>: a link whose storage is inside the object, sized at compile time from its Limits (api.md sections 4 and 5.1).
 * One owner thread; no locking. The object is not copyable and not movable: the C core keeps its address.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_LINK_HPP_
#define TPP_LINK_CPP_LINK_HPP_

#include "tpp/link/cpp/pump.hpp"
#include "tpp/link/cpp/sizes.hpp"
#include "tpp/link/cpp/typed_stream.hpp"

namespace tpp::link {

/**
 * The bytes of a Link<L>, the documented formula: round_up(sizeof(LinkBase), 8)  (the base, then the state block aligned to 8)
 * + round_up(state_bytes(L), 8) + L.handlers * sizeof(Entry) + pending_count(L) * sizeof(Pending) + stream_slots(L) * sizeof(StreamSlot)
 * + L.park_count() * park_slot_bytes(L) + scratch_bytes(L) + rx_bytes(L) + tx_bytes(L) + sec_scratch_bytes(L), the whole rounded up to 8. Each parked reply (Limits::parked) is
 * 12 + park_bytes(L), rounded up to 4. The size test of the layer checks the formula for each Link<L>.
 @param l the limits of the link @return the bytes of a Link of these limits */
constexpr std::size_t link_bytes(const Limits& l) {
  return round_up(round_up(sizeof(LinkBase), TPP_LINK_ALIGN) + round_up(state_bytes(l), TPP_LINK_ALIGN) + l.handlers * sizeof(Entry) +
                      pending_count(l) * sizeof(Pending) + stream_slots(l) * sizeof(StreamSlot) + l.park_count() * park_slot_bytes(l) +
                      scratch_bytes(l) + rx_bytes(l) + tx_bytes(l) + sec_scratch_bytes(l),
                  TPP_LINK_ALIGN);
}

/** A link with room for L. Construct it with the Config and the transport's Facts; status() says whether the link was initialised. */
template <Limits L>
class Link final : public LinkBase {
  static_assert(L.valid(), "Limits out of range: see Limits::valid()");
  static_assert(!L.secure || TPP_LINK_SECURITY != 0, "Limits::secure needs a build with --//link:security=true (TPP_LINK_SECURITY 1): a protected link is never built without it");

 public:
  /** The limits this link was built with. */
  static constexpr Limits limits = L;
  /** sizeof(Link<L>): link_bytes(L). */
  static constexpr std::size_t kBytes = link_bytes(L);

  /** Initialises the C core in the storage: names, schema, codecs, the facts of the transport. See status() for the result. @param cfg the configuration @param facts the facts of the transport */
  Link(const Config& cfg, const Facts& facts) {
    start(L, cfg, facts,
          Buffers{state_, static_cast<std::uint32_t>(sizeof state_), table_, L.handlers, pend_, static_cast<std::uint32_t>(pending_count(L)),
                  scratch_, static_cast<std::uint32_t>(sizeof scratch_), rx_, static_cast<std::uint32_t>(sizeof rx_), tx_,
                  static_cast<std::uint32_t>(sizeof tx_), slots_.data(), static_cast<std::uint32_t>(stream_slots(L)), park_.data(), L.park_count(), sec_.data(),
                  static_cast<std::uint32_t>(sec_scratch_bytes(L))});
  }
  /** Gives the state back to the core; runs no callback; open calls are dropped. */
  ~Link() { stop(); }
  /** Not copyable. */
  Link(const Link&) = delete;
  /** Not assignable. */
  Link& operator=(const Link&) = delete;

 private:
  alignas(TPP_LINK_ALIGN) std::byte state_[round_up(state_bytes(L), TPP_LINK_ALIGN)]{};  ///< The C state block.
  Entry table_[L.handlers == 0 ? 1 : L.handlers]{};                                       ///< The handler table.
  Pending pend_[pending_count(L)]{};                                                      ///< The results awaited.
  [[no_unique_address]] StreamSlots<stream_slots(L)> slots_{};                            ///< The open streaming calls: none, and no byte, when the link does not stream.
  [[no_unique_address]] ParkSlots<L.park_count(), park_bytes(L)> park_{};                  ///< The parked replies: none, and no byte, when Limits::parked is 0.
  std::byte scratch_[scratch_bytes(L)]{};                                                 ///< The encode buffer.
  std::byte rx_[rx_bytes(L)]{};                                                           ///< The receive buffer of pump.
  std::byte tx_[tx_bytes(L)]{};                                                           ///< The unit buffer of pump.
  [[no_unique_address]] SecBytes<sec_scratch_bytes(L)> sec_{};                            ///< The buffer that a SEALED packet is opened into: none, and no byte, unless Limits::secure.
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_LINK_HPP_
