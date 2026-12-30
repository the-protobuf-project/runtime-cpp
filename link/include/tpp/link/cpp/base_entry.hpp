// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/base_entry.hpp
 * LinkEntry: the entry points of LinkBase (base.hpp) that forward to the C core and need
 * only the state of the link, not its handlers, with the encode buffer and the flush of
 * units to a transport. LinkBase inherits it privately and names the public ones in its
 * own public part, so they are called on a link as before.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_BASE_ENTRY_HPP_
#define TPP_LINK_CPP_BASE_ENTRY_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/link.h"
#include "tpp/link/cpp/base_state.hpp"
#include "tpp/link/cpp/closure.hpp"
#include "tpp/link/cpp/status.hpp"
#include "tpp/link/cpp/stream_table.hpp"
#include "tpp/link/cpp/types.hpp"

namespace tpp::link {

/** The entry points that forward to the C core, over the state of a link: a private base
 * of LinkBase (through LinkHandlers), which alone makes one. */
class LinkEntry : protected LinkState {
 public:
  /** The transport is connected: start the handshake from Closed (tpp_link_transport_up).
   * nonce is not 0 and differs from the last one. @param nonce the nonce of the handshake
   * @param now the time now, in the caller's ms @return Status::Ok, or the error */
  Status up(std::uint32_t nonce, std::uint64_t now);
  /** The transport's unit size changed (tpp_link_set_mtu): runs the due timers like every
   * entry point; a size below the packet size kept for a message in flight loses the
   * session inside the call (Ev::Lost with arg TPP_LINK_LOST_MTU, after the completions).
   * InvalidArgument for 0 and above Limits::mtu, and then unit_status() says so.
   * @param mtu the new unit size @param now the time now, in the caller's ms @return
   * Status::Ok, or the error */
  Status mtu_changed(std::uint32_t mtu, std::uint64_t now);
  /** Bytes arrived: one unit or any chunk of a stream (tpp_link_receive). May run
   * handlers and callbacks. @param bytes the bytes that arrived @param now the time now,
   * in the caller's ms @return Status::Ok, or the error */
  Status receive(std::span<const std::byte> bytes, std::uint64_t now);
  /** Time is now: run due timers (tpp_link_tick). May run callbacks. @param now the time
   * now, in the caller's ms @return Status::Ok, or the error */
  Status tick(std::uint64_t now);
  /** The next unit to send, written into out (at least the wire unit size); 0 bytes when
   * there is none (tpp_link_poll_send). @param out receives the unit @param now the time
   * now, in the caller's ms @return the size of the unit, 0 when there is none, or the
   * error */
  Result<std::size_t> poll_send(std::span<std::byte> out, std::uint64_t now);
  /** Fills out with the peer and session facts (tpp_link_get_peer_info). @param out
   * receives the facts @return Status::Ok, or the error */
  Status peer_info(tpp_link_peer_info& out) const;
  /** Fills out with the event counters (tpp_link_get_counters). @param out receives the
   * counters @return Status::Ok, or the error */
  Status counters(tpp_link_counters& out) const;
  /** Answers a served call with a status and no payload; call_id is the one the handler
   * was given. Ok also when the core refused it and the link keeps it to send later, see
   * reply with a payload. @param call_id the call id the handler was given @param status
   * the status @return Status::Ok, or the error */
  Status reply(std::uint32_t call_id, Rpc status);
  /** Sends an item of the request stream of an issued call (tpp_link_send_item, spec.md
   * section 7.7); the bytes are copied. WouldBlock: no credit or position; Ev::CanSend
   * follows, and RequestStreamCall::ready() says it. @param call_id the call id
   * @param payload the bytes of the item @param now the time now, in the caller's ms
   * @return Status::Ok, or the error */
  Status send_item(std::uint32_t call_id, std::span<const std::byte> payload,
                   std::uint64_t now);
  /** Closes the request stream of an issued call with an END (tpp_link_end); it goes
   * behind the last item. A second end is InvalidArgument. @param call_id the call id
   * @param now the time now, in the caller's ms @return Status::Ok, or the error */
  Status end(std::uint32_t call_id, std::uint64_t now);
  /** Sends an item of the reply stream of a served call (tpp_link_send_ritem); the bytes
   * are copied. Results as send_item; WouldBlock is followed by Step::Ready.
   * @param call_id the call id @param payload the bytes of the item @param now the time
   * now, in the caller's ms @return Status::Ok, or the error */
  Status send_ritem(std::uint32_t call_id, std::span<const std::byte> payload,
                    std::uint64_t now);
  /** The application has taken n items of the incoming stream of a call
   * (tpp_link_consume): the reply items at Side::Caller, the request items at
   * Side::Callee. NotFound once the call is over (cancelled, expired, replied, lost):
   * drop what was kept for it. @param side the side of the call @param call_id the call
   * id @param n how many items were taken @param now the time now, in the caller's ms
   * @return Status::Ok, or the error */
  Status consume(Side side, std::uint32_t call_id, std::uint32_t n, std::uint64_t now);

 protected:
  LinkEntry() = default;  ///< Made by LinkBase only.
  /// Sends the reply (bytes may be empty). @param call_id the call id @param status the
  /// status of the reply @param b the encoded reply @return Status::Ok, or the error
  Status reply_bytes(std::uint32_t call_id, Rpc status, std::span<const std::byte> b);
  /// Consumes the items that handlers took while receive ran (consume cannot run before
  /// the core counts the item). @param now the time now, in the caller's ms
  void flush_consumes(std::uint64_t now);
  /// Ok when both sides have a window and the session is open, else why a streaming call
  /// is refused. @return Status::Ok, or why
  Status stream_ready();
  /// A free slot for the call; when none is free, the slots of calls that are over are
  /// freed first. @param callee true for a served call @param call_id the call id @return
  /// the slot, or null
  StreamSlot* take_slot(bool callee, std::uint32_t call_id);
  /// After call_bytes: on failure frees p and s, else gives both the call id. @param r
  /// the result of call_bytes @param p the Pending entry @param s the slot, or null
  /// @param call_id the call id @return r
  Status stream_started(Status r, Pending* p, StreamSlot* s, std::uint32_t call_id);
  /// Encodes v into the encode buffer; BufferTooSmall from the codec is TooLarge.
  /// @param v the value @return the encoded bytes, or the error
  template <class T> Result<std::span<const std::byte>> encode(const T& v);
  /// Sends what poll_send gives, to t, until it is empty or t refuses; false when a unit
  /// is held back. @param t the transport @param now the time now, in the caller's ms
  /// @return false when a unit is held back, else true
  template <class Transport> bool flush(Transport& t, std::uint64_t now);
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_ENTRY_HPP_
