// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/parked.hpp
 * ParkTable: where the layer keeps a reply that the core refused with WouldBlock until
 * the core takes it (Limits::parked). The entries are an array inside Link<Limits>
 * (ParkSlots, sized at compile time, no heap); the encoded payload is stored whole next
 * to its header. The core refuses a reply because the channel's position holds this
 * side's own acknowledged message, or no transmit slot is free (spec.md section 6.7);
 * both end with an event, Ev::CanSend.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_PARKED_HPP_
#define TPP_LINK_CPP_PARKED_HPP_

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

#include "tpp/link/cpp/status.hpp"

namespace tpp::link {

/** The header of one parked reply; the encoded payload follows it in memory (ParkSlot). A
 * free entry has call_id 0. */
struct ParkEntry {
  /// Number of the park, rising: the lower is sent first (compared as a serial number, so
  /// it may wrap).
  std::uint32_t order = 0;
  /// The call the reply answers, 1..65535; 0 for a free entry.
  std::uint16_t call_id = 0;
  std::uint16_t len = 0;    ///< Bytes of the payload.
  std::uint8_t status = 0;  ///< The status of the reply, 0..16.
};

/** The bytes of one entry that holds a payload of up to cap bytes: the header and the
 * payload, rounded up to the alignment of the header. @param cap the largest payload, in
 * bytes @return the bytes of one entry that holds a payload of up to cap bytes */
constexpr std::size_t park_stride(std::size_t cap) {
  return (sizeof(ParkEntry) + cap + alignof(ParkEntry) - 1) / alignof(ParkEntry) *
         alignof(ParkEntry);
}

/** One entry with room for a payload of Cap bytes; its size is park_stride(Cap). */
template <std::size_t Cap> struct ParkSlot {
  ParkEntry head{};       ///< The header.
  std::byte data[Cap]{};  ///< The payload.
};

/** N entries of storage for payloads of Cap bytes; none (and no byte) for N = 0. */
template <std::size_t N, std::size_t Cap> struct ParkSlots {
  ParkSlot<Cap> v[N]{};  ///< The entries.
  /// The first. @return the storage of the first entry
  void* data() {
    return v;
  }
};

/** No entries: an empty member, which takes no bytes in a Link. */
template <std::size_t Cap> struct ParkSlots<0, Cap> {
  /// None. @return null
  void* data() {
    return nullptr;
  }
};

/**
 * The parked replies of a link, as a view on the array that Link<Limits> owns. answer is
 * the way to answer a served call; retry runs at Ev::CanSend. The rules: a reply that the
 * core takes goes at once and is not kept; one that the core refuses with WouldBlock is
 * kept while an entry is free and the caller is told Ok; the kept ones are offered again
 * oldest first, each is dropped when the core takes it or answers anything but
 * WouldBlock, and drop and drop_all forget the ones whose call is over. No other status
 * is changed.
 */
class ParkTable {
 public:
  /** Uses the n entries at slots, each for a payload of up to cap bytes (the storage of
   * ParkSlots<n, cap>). @param slots the storage of the entries @param n the number of
   * entries @param cap the largest payload of one */
  void bind(void* slots, std::uint32_t n, std::uint32_t cap) {
    s_ = static_cast<std::byte*>(slots), n_ = n, cap_ = cap;
  }
  /** How many entries there are; 0 when the link keeps none. @return how many entries
   * there are */
  std::uint32_t size() const {
    return n_;
  }
  /** How many entries hold a reply now. @return how many entries hold a reply now */
  std::uint32_t count() const {
    std::uint32_t k = 0;
    for (std::uint32_t i = 0; i < n_; ++i) {
      k += at(i)->call_id != 0 ? 1u : 0u;
    }
    return k;
  }
  /** The entry of this call, or null. @param call_id the call id @return the entry of
   * this call, or null */
  ParkEntry* find(std::uint32_t call_id) const {
    for (std::uint32_t i = 0; call_id != 0 && i < n_; ++i) {
      if (at(i)->call_id == call_id) {
        return at(i);
      }
    }
    return nullptr;
  }
  /** Forgets the reply of this call, if one is kept: the call is over, so it is never
   * sent. @param call_id the call id */
  void drop(std::uint32_t call_id) {
    if (ParkEntry* e = find(call_id)) {
      e->call_id = 0;
    }
  }
  /** Forgets every reply: the session is over. */
  void drop_all() {
    for (std::uint32_t i = 0; i < n_; ++i) {
      at(i)->call_id = 0;
    }
  }
  /**
   * Answers served call call_id on c at time now (tpp_link_reply). NotFound when its
 reply is kept already. Replies kept before go first: they are offered
   * again, so that this one never leaves ahead of an older one of its channel. Then the
 core is asked: Ok and every status but WouldBlock are the core's;
   * WouldBlock keeps the reply while an entry is free (and answers Ok) and else stays
 WouldBlock.
 @param c the C link @param call_id the call id @param status the status of the reply
 @param b the reply payload @param now the time now, in ms @return Status::Ok, or the
 error as above */
  Status answer(tpp_link* c, std::uint32_t call_id, Rpc status,
                std::span<const std::byte> b, std::uint64_t now) {
    if (find(call_id) != nullptr) {
      return Status::NotFound;
    }
    if (n_ != 0 && count() != 0) {
      retry(c, now);
    }
    const Status s = send(c, call_id, static_cast<std::int32_t>(status), b, now);
    return s == Status::WouldBlock && park(call_id, static_cast<std::int32_t>(status), b)
               ? Status(Status::Ok)
               : s;
  }
  /**
   * Offers the kept replies to the core again, oldest first (at Ev::CanSend). The core
 takes it: the entry is free. WouldBlock: it stays. Any other answer
   * (NotFound, NotOpen: the call or the session is gone): the entry is free. A refusal is
 counted by the core and asks for the next Ev::CanSend, so this
   * runs once for each event and nothing here repeats it.
 @param c the C link @param now the time now, in ms */
  void retry(tpp_link* c, std::uint64_t now) {
    bool any = false;
    std::uint32_t after = 0;
    while (const ParkEntry* e = oldest_after(any, after)) {
      any = true, after = e->order;
      const std::uint32_t id = e->call_id;
      const std::byte* p = reinterpret_cast<const std::byte*>(e) + sizeof(ParkEntry);
      if (send(c, id, e->status, std::span<const std::byte>(p, e->len), now) !=
          Status::WouldBlock) {
        drop(id);  // a callback may have dropped it: drop is a no-op then
      }
    }
  }

 private:
  /** True when serial number a comes after b. @param a a serial number @param b another
   * @return true when a comes after b */
  static bool later(std::uint32_t a, std::uint32_t b) {
    return static_cast<std::int32_t>(a - b) > 0;
  }
  /** The reply to the core: tpp_link_reply with these bytes. @param c the C link
   * @param call_id the call id @param status the status of the reply @param b the bytes
   * @param now the time now, in the caller's ms @return the core's answer */
  static Status send(tpp_link* c, std::uint32_t call_id, std::int32_t status,
                     std::span<const std::byte> b, std::uint64_t now) {
    return Status::from_c(tpp_link_reply(
        c, call_id, status,
        b.empty() ? nullptr : reinterpret_cast<const std::uint8_t*>(b.data()),
        static_cast<std::uint32_t>(b.size()), now));
  }
  /** The entry at index i < n_. @param i the index @return the entry */
  ParkEntry* at(std::uint32_t i) const {
    return reinterpret_cast<ParkEntry*>(s_ +
                                        static_cast<std::size_t>(i) * park_stride(cap_));
  }
  /** The oldest entry in use that comes after number "after" (any entry when any is
   * false), or null. @param any false to take any entry @param after the number the entry
   * comes after @return the entry, or null */
  const ParkEntry* oldest_after(bool any, std::uint32_t after) const {
    const ParkEntry* best = nullptr;
    for (std::uint32_t i = 0; i < n_; ++i) {
      const ParkEntry* e = at(i);
      if (e->call_id == 0 || (any && !later(e->order, after))) {
        continue;
      }
      if (best == nullptr || later(best->order, e->order)) {
        best = e;
      }
    }
    return best;
  }
  /** Stores the reply in a free entry as the newest; false when none is free or the
   * payload does not fit (it always does: see park_bytes). @param call_id the call id
   * @param status the status of the reply @param b the payload @return true when the
   * reply is stored */
  bool park(std::uint32_t call_id, std::int32_t status, std::span<const std::byte> b) {
    if (b.size() > cap_ || call_id == 0 || call_id > 0xFFFFu) {
      return false;
    }
    for (std::uint32_t i = 0; i < n_; ++i) {
      ParkEntry* e = at(i);
      if (e->call_id != 0) {
        continue;
      }
      *e = ParkEntry{++seq_, static_cast<std::uint16_t>(call_id),
                     static_cast<std::uint16_t>(b.size()),
                     static_cast<std::uint8_t>(status)};
      if (!b.empty()) {
        std::memcpy(reinterpret_cast<std::byte*>(e) + sizeof(ParkEntry), b.data(),
                    b.size());
      }
      return true;
    }
    return false;
  }
  std::byte* s_ = nullptr;  ///< The entries.
  std::uint32_t n_ = 0;     ///< How many.
  std::uint32_t cap_ = 0;   ///< The payload bytes of each.
  std::uint32_t seq_ = 0;   ///< The order number of the latest park.
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_PARKED_HPP_
