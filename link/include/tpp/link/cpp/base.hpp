// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/base.hpp
 * LinkBase: everything of a link that does not depend on its Limits. Link<Limits>
 * (link.hpp) owns the storage and hands LinkBase its addresses. All behaviour is in the C
 * core; this class converts types, keeps the handler table, the results awaited, the
 * streaming calls, the replies the core refused, the encode buffer and the unit the
 * transport refused. No exceptions, no heap, no RTTI (api.md section 5.1).
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_BASE_HPP_
#define TPP_LINK_CPP_BASE_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/link.h"
#include "tpp/link/cpp/base_handlers.hpp"
#include "tpp/link/cpp/buffers.hpp"
#include "tpp/link/cpp/closure.hpp"
#include "tpp/link/cpp/codec.hpp"
#include "tpp/link/cpp/forward.hpp"
#include "tpp/link/cpp/parked.hpp"
#include "tpp/link/cpp/status.hpp"
#include "tpp/link/cpp/stream_table.hpp"
#include "tpp/link/cpp/types.hpp"

namespace tpp::link {

/** The link without its storage: use it through Link<Limits>. Not copyable, not movable
 * (the C core keeps its address). Private bases: LinkHandlers, LinkEntry, LinkState. */
class LinkBase : private LinkHandlers {
 public:
  /// Not copyable, not assignable.
  LinkBase(const LinkBase&) = delete;
  LinkBase& operator=(const LinkBase&) = delete;  ///< Not copyable, not assignable.
  /// @copydoc LinkEntry::consume
  using LinkEntry::consume;
  /// @copydoc LinkEntry::counters
  using LinkEntry::counters;
  /// @copydoc LinkEntry::end
  using LinkEntry::end;
  /// @copydoc LinkEntry::mtu_changed
  using LinkEntry::mtu_changed;
  /// @copydoc LinkEntry::peer_info
  using LinkEntry::peer_info;
  /// @copydoc LinkEntry::poll_send
  using LinkEntry::poll_send;
  /// @copydoc LinkEntry::receive
  using LinkEntry::receive;
  /// @copydoc LinkEntry::reply
  using LinkEntry::reply;
  /// @copydoc LinkEntry::send_item
  using LinkEntry::send_item;
  /// @copydoc LinkEntry::send_ritem
  using LinkEntry::send_ritem;
  /// @copydoc LinkEntry::tick
  using LinkEntry::tick;
  /// @copydoc LinkEntry::up
  using LinkEntry::up;
  /// @copydoc LinkHandlers::on
  using LinkHandlers::on;
  /// @copydoc LinkHandlers::on_event
  using LinkHandlers::on_event;
  /// @copydoc LinkHandlers::reserve
  using LinkHandlers::reserve;
  /// @copydoc LinkHandlers::retire
  using LinkHandlers::retire;
  /// @copydoc LinkHandlers::serve
  using LinkHandlers::serve;
  using LinkState::handle;          ///< @copydoc LinkState::handle
  using LinkState::names_count;     ///< @copydoc LinkState::names_count
  using LinkState::names_digest;    ///< @copydoc LinkState::names_digest
  using LinkState::next_deadline;   ///< @copydoc LinkState::next_deadline
  using LinkState::nonce_status;    ///< @copydoc LinkState::nonce_status
  using LinkState::ok;              ///< @copydoc LinkState::ok
  using LinkState::parked_replies;  ///< @copydoc LinkState::parked_replies
  using LinkState::schema_digest;   ///< @copydoc LinkState::schema_digest
  using LinkState::state;           ///< @copydoc LinkState::state
  using LinkState::status;          ///< @copydoc LinkState::status
  using LinkState::unit_status;     ///< @copydoc LinkState::unit_status
  /** The transport is disconnected: lose the session (tpp_link_transport_down); open
   * calls end Unavailable. @param now the time now, in the caller's ms @return
   * Status::Ok, or the error */
  Status down(std::uint64_t now);
  /** Close the session with a reason 0..255 (tpp_link_close); open calls end Unavailable,
   * no Ev::Lost. @param reason the reason, 0..255 @param now the time now, in the
   * caller's ms @return Status::Ok, or the error */
  Status close(std::uint32_t reason, std::uint64_t now);

  /** PING on channel 0; f(Rpc) runs once with the final status. WouldBlock while an
   * earlier PING is in flight. @param f runs once with the final status @param now the
   * time now, in the caller's ms @return Status::Ok, or the error */
  template <class F> Status ping(const F& f, std::uint64_t now);
  /** Encodes v and publishes it on t (best effort, or acknowledged when t says so).
   * WouldBlock is a normal result. @param t the topic @param v the message @param now the
   * time now, in the caller's ms @return Status::Ok, or the error */
  template <class T> Status publish(const Topic<T>& t, const T& v, std::uint64_t now);
  /** As above; for an acknowledged topic, done(Rpc) runs once with the final status
   * (ignored for a best-effort topic). @param t the topic @param v the message @param now
   * the time now, in the caller's ms @param done runs with the final status @return
   * Status::Ok, or the error */
  template <class T, class F>
  Status publish(const Topic<T>& t, const T& v, std::uint64_t now, const F& done);
  /** Calls m with req; done(const Outcome<Rep>&) runs once, also for an explicit
   * Call::cancel (Cancelled), but not when the Call is destroyed first. @param m the
   * method @param req the request @param deadline_ms the deadline, in ms @param done runs
   * once with the outcome @param now the time now, in the caller's ms @return the call,
   * or the error */
  template <class Req, class Rep, class F>
  [[nodiscard]] Result<Call> call(const Method<Req, Rep>& m, const Req& req,
                                  std::uint32_t deadline_ms, const F& done,
                                  std::uint64_t now);
  /** Answers a served call with status Ok or another status and the encoded v as its
   * payload (the detail, when not Ok). The core refuses it with WouldBlock while the
   * channel holds this side's own acknowledged message: with a parked entry free
   * (Limits::parked) the reply is kept and the result is Ok, sent at the next
   * Ev::CanSend, oldest first, unless the call ends first. NotFound for a second reply.
   * @param call_id the call id the handler was given @param status the status @param v
   * the payload @return Status::Ok, or the error */
  template <class T> Status reply(std::uint32_t call_id, Rpc status, const T& v);
  /** Calls a method whose request is a stream; done(const Outcome<Rep>&) runs once. Send
   * with the handle; Unsupported before the REQUEST when either side has window 0.
   * @param m the method @param deadline_ms the deadline, in ms @param done runs once with
   * the outcome @param now the time now, in the caller's ms @return the handle of the
   * call, or the error */
  template <class Item, class Rep, class F>
  [[nodiscard]] Result<RequestStreamCall<Item>> call(
      const RequestStreamMethod<Item, Rep>& m, std::uint32_t deadline_ms, const F& done,
      std::uint64_t now);
  /** Calls a method whose reply is a stream: items(Incoming<Item>&) runs for each reply
   * item (Ok = taken), done(Rpc) once at the end. @param m the method @param req the
   * request @param deadline_ms the deadline, in ms @param items runs for each reply item
   * @param done runs once at the end @param now the time now, in the caller's ms @return
   * the call, or the error */
  template <class Req, class Item, class FI, class FD>
  [[nodiscard]] Result<Call> call(const ReplyStreamMethod<Req, Item>& m, const Req& req,
                                  std::uint32_t deadline_ms, const FI& items,
                                  const FD& done, std::uint64_t now);
  /** Calls a method with both streams: items(Incoming<RepItem>&) runs for each reply
   * item, done(Rpc) once; send the request items with the handle. @param m the method
   * @param deadline_ms the deadline, in ms @param items runs for each reply item
   * @param done runs once at the end @param now the time now, in the caller's ms @return
   * the handle of the call, or the error */
  template <class ReqItem, class RepItem, class FI, class FD>
  [[nodiscard]] Result<RequestStreamCall<ReqItem>> call(
      const BothStreamsMethod<ReqItem, RepItem>& m, std::uint32_t deadline_ms,
      const FI& items, const FD& done, std::uint64_t now);
  /**
   * Receive, tick, poll_send and send in one call (api.md section 5.1). Returns when to
 come back, in the caller's milliseconds
   * (UINT64_MAX: only an event). A unit the transport refuses (WouldBlock) is kept and
 sent first the next time. If the transport has
   * connected(), a change of it calls up and down; up takes Config::nonce as it is and
 never makes one up: with none, or a 0, nothing starts (nonce_status()), retried in 100
 ms.
 @param t the transport @param now the time now, in the caller's ms @return when to come
 back; UINT64_MAX: only an event */
  template <class Transport> std::uint64_t pump(Transport& t, std::uint64_t now);

 protected:
  /// The addresses of the storage that Link<Limits> owns, and their sizes (buffers.hpp).
  using Buffers = LinkBuffers;
  LinkBase() = default;  ///< Unset until start.
  /// Validates, sizes and initialises the C link in b.state; the result is status().
  /// Called once by Link's constructor. @param l the limits @param cfg the configuration
  /// @param f the facts @param b the storage
  void start(const Limits& l, const Config& cfg, const Facts& f, const Buffers& b);
  void stop();  ///< Gives the C state back (tpp_link_deinit); Link's destructor.

 private:
  /// Call cancels through the private clock and handle.
  friend class Call;
  /// The right to answer one served call (call.hpp).
  template <class Rep> friend class Reply;
  /// Sends items with the private clock and encoder (stream_call.hpp).
  template <class Item> friend class RequestStreamCall;
  /// Sends items with the private clock and encoder (stream_call.hpp).
  template <class Item> friend class StreamReply;
  /// The C callback of a publish; looks the id up in the table. @param u the link
  /// @param m the message @return the result for the C core
  static std::int32_t on_message_c(void* u, const tpp_link_message* m);
  /// The C callback of a call; looks the id up in the table. @param u the link @param r
  /// the request @return the result for the C core
  static std::int32_t on_request_c(void* u, const tpp_link_request* r);
  /// The C callback of an ITEM (callee): finds the call's slot. @param u the link
  /// @param it the item @return the result for the C core
  static std::int32_t on_item_c(void* u, const tpp_link_item* it);
  /// The C callback of an RITEM (caller): finds the call's slot. @param u the link
  /// @param it the item @return the result for the C core
  static std::int32_t on_ritem_c(void* u, const tpp_link_item* it);
  /// The C callback of events; steers streams, then runs the event handler. @param u the
  /// link @param e the event
  static void on_event_c(void* u, const tpp_link_event* e);
  /// The C callback of a nonce; runs Config::nonce. @param u the link @return the nonce
  static std::uint32_t nonce_c(void* u);
  /// The C callback of a result; frees the Pending entry, then runs its thunk. @param u
  /// the Pending entry @param r the result
  static void on_result_c(void* u, const tpp_link_result* r);
  /// A free Pending entry, marked used, or null. @return the entry, or null
  Pending* take_pending();
  /// Publishes the encoded payload; p is the Pending entry of the result, if any.
  /// @param id the topic's id @param channel the channel @param ack true for an
  /// acknowledged publish @param b the encoded payload @param p the Pending entry, or
  /// null @param now the time now, in the caller's ms @return Status::Ok, or the error
  Status publish_bytes(std::uint32_t id, std::uint32_t channel, bool ack,
                       std::span<const std::byte> b, Pending* p, std::uint64_t now);
  /// Starts a call with the encoded request; call_id is the id. @param id the method's id
  /// @param channel the channel @param deadline_ms the deadline, in ms @param b the
  /// encoded request @param p the Pending entry @param call_id receives the call id
  /// @param now the time now, in the caller's ms @return Status::Ok, or the error
  Status call_bytes(std::uint32_t id, std::uint32_t channel, std::uint32_t deadline_ms,
                    std::span<const std::byte> b, Pending* p, std::uint32_t& call_id,
                    std::uint64_t now);
  /// Runs the handler of an item, and counts it taken when it says so. @param callee true
  /// for an ITEM of a served call, false for an RITEM @param it the item @return the
  /// result for the C core
  std::int32_t deliver_item(bool callee, const tpp_link_item* it);
  /// A REQUEST for a streaming method: takes a slot and runs the Start step. @param e the
  /// entry of the method @param r the request @return the result for the C core
  std::int32_t request_stream(const Entry& e, const tpp_link_request& r);
  /// Steers REQUEST_END and STREAM_FAILED to the handler, and tells it Step::Ended for
  /// calls that ended. @param e the event
  void stream_event(const tpp_link_event& e);
  /// Runs the handler of a served streaming call for step. @param call_id the call id
  /// @param step the step @param status the status of the step
  void stream_step(std::uint32_t call_id, Step step, Rpc status);
  /// The served call is over without the handler: frees its slot, then runs the handler
  /// once with Step::Ended. @param call_id the call id @param status the status of the
  /// end
  void stream_ended(std::uint32_t call_id, Rpc status);
  /// Every served call still open is over: stream_ended for each streaming one, and the
  /// parked replies are dropped. @param status the status of the end
  void end_served(Rpc status);
  /// At Ev::CanSend, after the parked replies: runs again the End or Failed steps that
  /// found no room, then Step::Ready for the refused senders (base_ready.hpp).
  void retry_steps();
  /// Checks stream_ready, then takes a Pending entry and, when wanted, a caller slot.
  /// @param want_slot true when a caller slot is wanted @param p receives the Pending
  /// entry @param s receives the slot @return Status::Ok, or the error
  Status take_stream_call(bool want_slot, Pending*& p, StreamSlot*& s);
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_HPP_
