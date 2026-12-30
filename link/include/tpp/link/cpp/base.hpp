// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/cpp/base.hpp
 * LinkBase: everything of a link that does not depend on its Limits. Link<Limits> (link.hpp) owns the storage and hands LinkBase its addresses. All behaviour
 * is in the C core; this class converts types, keeps the handler table, the results awaited, the streaming calls, the replies the core refused, the encode buffer
 * and the unit the transport refused. No exceptions, no heap, no RTTI (api.md section 5.1).
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_BASE_HPP_
#define TPP_LINK_CPP_BASE_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/link.h"
#include "tpp/link/cpp/buffers.hpp"
#include "tpp/link/cpp/closure.hpp"
#include "tpp/link/cpp/codec.hpp"
#include "tpp/link/cpp/forward.hpp"
#include "tpp/link/cpp/parked.hpp"
#include "tpp/link/cpp/status.hpp"
#include "tpp/link/cpp/stream_table.hpp"
#include "tpp/link/cpp/types.hpp"

namespace tpp::link {

/** The link without its storage: use it through Link<Limits>. Not copyable, not movable (the C core keeps its address). */
class LinkBase {
 public:
  LinkBase(const LinkBase&) = delete; LinkBase& operator=(const LinkBase&) = delete;  ///< Not copyable, not assignable.
  /** Ok when the link was initialised, else why not; every other call then returns InvalidArgument. @return Status::Ok, or the error as above */
  Status status() const { return init_; }
  bool ok() const { return init_.ok(); }  ///< True when the link was initialised. @return true when the link was initialised
  /** The C handle, for the functions of tpp/link.h that this class does not wrap. @return the C handle, for the functions of tpp/link.h that this class does not wrap */
  tpp_link* handle() const { return c_; }
  std::uint32_t names_count() const { return names_count_; }      ///< The count of the name table of the Config the link was made with (a service checks it against its table). @return the count of the name table of the Config the link was made with (a service checks it against its table)
  std::uint32_t names_digest() const { return names_digest_; }    ///< The digest of that name table. @return the digest of that name table
  std::uint32_t schema_digest() const { return schema_digest_; }  ///< The schema digest of that Config. @return the schema digest of that Config
  /** How many replies the link keeps for the core now (Limits::parked): taken from a handler with Ok and not yet accepted by the core. @return how many replies the link keeps for the core now (Limits::parked) */
  std::uint32_t parked_replies() const { return parked_.count(); }
  Status nonce_status() const { return nonce_refused_; }  ///< Why pump did not start its latest handshake: InvalidArgument (no Config::nonce), Io (it gave 0), else Ok. @return Status::Ok, or the error as above
  /** Why the latest unit size was refused (mtu_changed, so an UP or UNIT event of the driver): InvalidArgument for 0 or above Limits::mtu, else Ok. Connection::status() says it. @return Status::Ok, or the error as above */
  Status unit_status() const { return unit_refused_; }
  /** The session state. @return the session state */
  State state() const { return static_cast<State>(tpp_link_get_state(c_)); }
  /** The transport is connected: start the handshake from Closed (tpp_link_transport_up). nonce is not 0 and differs from the last one. @param nonce the nonce of the handshake @param now the time now, in the caller's ms @return Status::Ok, or the error */
  Status up(std::uint32_t nonce, std::uint64_t now);
  /** The transport is disconnected: lose the session (tpp_link_transport_down); open calls end Unavailable. @param now the time now, in the caller's ms @return Status::Ok, or the error */
  Status down(std::uint64_t now);
  /** Close the session with a reason 0..255 (tpp_link_close); open calls end Unavailable, no Ev::Lost. @param reason the reason, 0..255 @param now the time now, in the caller's ms @return Status::Ok, or the error */
  Status close(std::uint32_t reason, std::uint64_t now);
  /**
   * The transport's unit size changed (tpp_link_set_mtu): runs the due timers like every entry point; a size below the packet size kept for a
   * message in flight loses the session inside the call (Ev::Lost with arg TPP_LINK_LOST_MTU, after the completions). InvalidArgument for 0 and above Limits::mtu, and then unit_status() says so.
 @param mtu the new unit size @param now the time now, in the caller's ms @return Status::Ok, or the error */
  Status mtu_changed(std::uint32_t mtu, std::uint64_t now);
  /** Bytes arrived: one unit or any chunk of a stream (tpp_link_receive). May run handlers and callbacks. @param bytes the bytes that arrived @param now the time now, in the caller's ms @return Status::Ok, or the error */
  Status receive(std::span<const std::byte> bytes, std::uint64_t now);
  /** Time is now: run due timers (tpp_link_tick). May run callbacks. @param now the time now, in the caller's ms @return Status::Ok, or the error */
  Status tick(std::uint64_t now);
  /** When tick must run next, in the caller's milliseconds; UINT64_MAX when no timer runs. @return when tick must run next, in the caller's milliseconds */
  std::uint64_t next_deadline() const { return tpp_link_next_deadline(c_); }
  /** The next unit to send, written into out (at least the wire unit size); 0 bytes when there is none (tpp_link_poll_send). @param out receives the unit @param now the time now, in the caller's ms @return the size of the unit, 0 when there is none, or the error */
  Result<std::size_t> poll_send(std::span<std::byte> out, std::uint64_t now);
  /** Fills out with the peer and session facts (tpp_link_get_peer_info). @param out receives the facts @return Status::Ok, or the error */
  Status peer_info(tpp_link_peer_info& out) const;
  /** Fills out with the event counters (tpp_link_get_counters). @param out receives the counters @return Status::Ok, or the error */
  Status counters(tpp_link_counters& out) const;

  /** Sets the one event handler: f(const Event&), a small trivially copyable callable. Replaces the previous one. @param f the handler @return Status::Ok, or the error */
  template <class F>
  Status on_event(const F& f);
  /** PING on channel 0; f(Rpc) runs once with the final status. WouldBlock while an earlier PING is in flight. @param f runs once with the final status @param now the time now, in the caller's ms @return Status::Ok, or the error */
  template <class F>
  Status ping(const F& f, std::uint64_t now);
  /** Handles publishes of topic t: f(const T&) returns Status (or void). Replaces the handler of t; InvalidArgument when the id has another kind of handler. An id with no entry is answered NoHandler. @param t the topic @param f the handler @return Status::Ok, or the error */
  template <class T, class F>
  Status on(const Topic<T>& t, const F& f);
  /** Serves method m: f(const Req&, Reply<Rep>) returns Status; Status::Busy asks the caller to send it again. InvalidArgument, and the first handler kept, when the id has a handler already. @param m the method @param f the handler @return Status::Ok, or the error */
  template <class Req, class Rep, class F>
  Status serve(const Method<Req, Rep>& m, const F& f);
  /** Retires each id of retired (one retired already costs no entry) and reserves one entry for each of ids (distinct), which a later on or serve takes; until then it answers NoHandler.
   *  All or nothing: BufferTooSmall for lack of room, InvalidArgument when an id is reserved or has a handler (a second Use of a service), UnknownId when an id of ids is retired. @param ids the ids to reserve @param retired the ids to retire @return Status::Ok, or the error */
  Status reserve(std::span<const std::uint32_t> ids, std::span<const std::uint32_t> retired = {});
  /** Marks id retired, a local mark: a send of it returns UnknownId and an arriving one is answered UnknownId. Uses a table entry. @param id the id @return Status::Ok, or the error */
  Status retire(std::uint32_t id);
  /** Encodes v and publishes it on t (best effort, or acknowledged when t says so). WouldBlock is a normal result. @param t the topic @param v the message @param now the time now, in the caller's ms @return Status::Ok, or the error */
  template <class T>
  Status publish(const Topic<T>& t, const T& v, std::uint64_t now);
  /** As above; for an acknowledged topic, done(Rpc) runs once with the final status (ignored for a best-effort topic). @param t the topic @param v the message @param now the time now, in the caller's ms @param done runs with the final status @return Status::Ok, or the error */
  template <class T, class F>
  Status publish(const Topic<T>& t, const T& v, std::uint64_t now, const F& done);
  /** Calls m with req; done(const Outcome<Rep>&) runs once, also for an explicit Call::cancel (Cancelled), but not when the Call is destroyed first. @param m the method @param req the request @param deadline_ms the deadline, in ms @param done runs once with the outcome @param now the time now, in the caller's ms @return the call, or the error */
  template <class Req, class Rep, class F>
  [[nodiscard]] Result<Call> call(const Method<Req, Rep>& m, const Req& req, std::uint32_t deadline_ms, const F& done, std::uint64_t now);
  /** Answers a served call with a status and no payload; call_id is the one the handler was given. Ok also when the core refused it and the link keeps it to send later, see reply with a payload. @param call_id the call id the handler was given @param status the status @return Status::Ok, or the error */
  Status reply(std::uint32_t call_id, Rpc status);
  /** Answers a served call with status Ok or another status and the encoded v as its payload (the detail, when not Ok). The core refuses it with WouldBlock while the channel holds this side's own
   *  acknowledged message: with a parked entry free (Limits::parked) the reply is kept and the result is Ok, sent at the next Ev::CanSend, oldest first, unless the call ends first. NotFound for a second reply. @param call_id the call id the handler was given @param status the status @param v the payload @return Status::Ok, or the error */
  template <class T>
  Status reply(std::uint32_t call_id, Rpc status, const T& v);
  /** Serves a method whose request is a stream: f(Incoming<Item>&, Reply<Rep>) is run for Step::Start, each Step::Item (Ok = taken) and Step::End, which it answers, or Step::Ended once if the call ends first. @param m the method @param f the handler @return Status::Ok, or the error */
  template <class Item, class Rep, class F>
  Status serve(const RequestStreamMethod<Item, Rep>& m, const F& f);
  /** Serves a method whose reply is a stream: f(Incoming<Req>&, StreamReply<Item>) is run for Step::Start (the request), Step::Failed, Step::Ready after a refused send, finish or fail, and Step::Ended once if it ends without finish() or fail(). @param m the method @param f the handler @return Status::Ok, or the error */
  template <class Req, class Item, class F>
  Status serve(const ReplyStreamMethod<Req, Item>& m, const F& f);
  /** Serves a method with both streams: f(Incoming<ReqItem>&, StreamReply<RepItem>) is run for every Step; Step::Ended once if the call ends without its finish() or fail(). @param m the method @param f the handler @return Status::Ok, or the error */
  template <class ReqItem, class RepItem, class F>
  Status serve(const BothStreamsMethod<ReqItem, RepItem>& m, const F& f);
  /** Calls a method whose request is a stream; done(const Outcome<Rep>&) runs once. Send with the handle; Unsupported before the REQUEST when either side has window 0. @param m the method @param deadline_ms the deadline, in ms @param done runs once with the outcome @param now the time now, in the caller's ms @return the handle of the call, or the error */
  template <class Item, class Rep, class F>
  [[nodiscard]] Result<RequestStreamCall<Item>> call(const RequestStreamMethod<Item, Rep>& m, std::uint32_t deadline_ms, const F& done, std::uint64_t now);
  /** Calls a method whose reply is a stream: items(Incoming<Item>&) runs for each reply item (Ok = taken), done(Rpc) once at the end. @param m the method @param req the request @param deadline_ms the deadline, in ms @param items runs for each reply item @param done runs once at the end @param now the time now, in the caller's ms @return the call, or the error */
  template <class Req, class Item, class FI, class FD>
  [[nodiscard]] Result<Call> call(const ReplyStreamMethod<Req, Item>& m, const Req& req, std::uint32_t deadline_ms, const FI& items, const FD& done,
                                  std::uint64_t now);
  /** Calls a method with both streams: items(Incoming<RepItem>&) runs for each reply item, done(Rpc) once; send the request items with the handle. @param m the method @param deadline_ms the deadline, in ms @param items runs for each reply item @param done runs once at the end @param now the time now, in the caller's ms @return the handle of the call, or the error */
  template <class ReqItem, class RepItem, class FI, class FD>
  [[nodiscard]] Result<RequestStreamCall<ReqItem>> call(const BothStreamsMethod<ReqItem, RepItem>& m, std::uint32_t deadline_ms, const FI& items,
                                                        const FD& done, std::uint64_t now);
  /** Sends an item of the request stream of an issued call (tpp_link_send_item, spec.md section 7.7); the bytes are copied. WouldBlock: no credit or position; Ev::CanSend follows, and RequestStreamCall::ready() says it. @param call_id the call id @param payload the bytes of the item @param now the time now, in the caller's ms @return Status::Ok, or the error */
  Status send_item(std::uint32_t call_id, std::span<const std::byte> payload, std::uint64_t now);
  /** Closes the request stream of an issued call with an END (tpp_link_end); it goes behind the last item. A second end is InvalidArgument. @param call_id the call id @param now the time now, in the caller's ms @return Status::Ok, or the error */
  Status end(std::uint32_t call_id, std::uint64_t now);
  /** Sends an item of the reply stream of a served call (tpp_link_send_ritem); the bytes are copied. Results as send_item; WouldBlock is followed by Step::Ready. @param call_id the call id @param payload the bytes of the item @param now the time now, in the caller's ms @return Status::Ok, or the error */
  Status send_ritem(std::uint32_t call_id, std::span<const std::byte> payload, std::uint64_t now);
  /** The application has taken n items of the incoming stream of a call (tpp_link_consume): the reply items at Side::Caller, the request items at Side::Callee. NotFound once the call is over (cancelled, expired, replied, lost): drop what was kept for it. @param side the side of the call @param call_id the call id @param n how many items were taken @param now the time now, in the caller's ms @return Status::Ok, or the error */
  Status consume(Side side, std::uint32_t call_id, std::uint32_t n, std::uint64_t now);
  /**
   * Receive, tick, poll_send and send in one call (api.md section 5.1). Returns when to come back, in the caller's milliseconds
   * (UINT64_MAX: only an event). A unit the transport refuses (WouldBlock) is kept and sent first the next time. If the transport has
   * connected(), a change of it calls up and down; up takes Config::nonce as it is and never makes one up: with none, or a 0, nothing starts (nonce_status()), retried in 100 ms.
 @param t the transport @param now the time now, in the caller's ms @return when to come back; UINT64_MAX: only an event */
  template <class Transport>
  std::uint64_t pump(Transport& t, std::uint64_t now);

 protected:
  using Buffers = LinkBuffers;  ///< The addresses of the storage that Link<Limits> owns, and their sizes (buffers.hpp).
  LinkBase() = default;  ///< Unset until start.
  void start(const Limits& l, const Config& cfg, const Facts& f, const Buffers& b);  ///< Validates, sizes and initialises the C link in b.state; the result is status(). Called once by Link's constructor. @param l the limits @param cfg the configuration @param f the facts @param b the storage
  void stop();  ///< Gives the C state back (tpp_link_deinit); Link's destructor.

 private:
  friend class Call;                                                                ///< Call cancels through the private clock and handle.
  template <class Rep> friend class Reply;                                          ///< The right to answer one served call (call.hpp).
  template <class Item> friend class RequestStreamCall;                             ///< Sends items with the private clock and encoder (stream_call.hpp).
  template <class Item> friend class StreamReply;                                   ///< Sends items with the private clock and encoder (stream_call.hpp).
  static std::int32_t on_message_c(void* u, const tpp_link_message* m);             ///< The C callback of a publish; looks the id up in the table. @param u the link @param m the message @return the result for the C core
  static std::int32_t on_request_c(void* u, const tpp_link_request* r);             ///< The C callback of a call; looks the id up in the table. @param u the link @param r the request @return the result for the C core
  static std::int32_t on_item_c(void* u, const tpp_link_item* it);                  ///< The C callback of an ITEM (callee): finds the call's slot. @param u the link @param it the item @return the result for the C core
  static std::int32_t on_ritem_c(void* u, const tpp_link_item* it);                 ///< The C callback of an RITEM (caller): finds the call's slot. @param u the link @param it the item @return the result for the C core
  static void on_event_c(void* u, const tpp_link_event* e);                         ///< The C callback of events; steers streams, then runs the event handler. @param u the link @param e the event
  static std::uint32_t nonce_c(void* u);                                            ///< The C callback of a nonce; runs Config::nonce. @param u the link @return the nonce
  static void on_result_c(void* u, const tpp_link_result* r);                       ///< The C callback of a result; frees the Pending entry, then runs its thunk. @param u the Pending entry @param r the result
  Entry* find(std::uint32_t id);                                                    ///< The entry of id, or null. @param id the id @return the entry, or null
  Status claim(std::uint32_t id, Kind kind, Entry*& out);                           ///< The entry for id as kind: its own, or a free one; an error for a bad or retired id, or a full table. @param id the id @param kind the kind of the entry @param out receives the entry @return Status::Ok, or the error
  Pending* take_pending();                                                          ///< A free Pending entry, marked used, or null. @return the entry, or null
  template <class T> Result<std::span<const std::byte>> encode(const T& v);        ///< Encodes v into the encode buffer; BufferTooSmall from the codec is TooLarge. @param v the value @return the encoded bytes, or the error
  Status publish_bytes(std::uint32_t id, std::uint32_t channel, bool ack, std::span<const std::byte> b, Pending* p, std::uint64_t now);  ///< Publishes the encoded payload; p is the Pending entry of the result, if any. @param id the topic's id @param channel the channel @param ack true for an acknowledged publish @param b the encoded payload @param p the Pending entry, or null @param now the time now, in the caller's ms @return Status::Ok, or the error
  /// Starts a call with the encoded request; call_id is the id. @param id the method's id @param channel the channel @param deadline_ms the deadline, in ms @param b the encoded request @param p the Pending entry @param call_id receives the call id @param now the time now, in the caller's ms @return Status::Ok, or the error
  Status call_bytes(std::uint32_t id, std::uint32_t channel, std::uint32_t deadline_ms, std::span<const std::byte> b, Pending* p, std::uint32_t& call_id, std::uint64_t now);
  Status reply_bytes(std::uint32_t call_id, Rpc status, std::span<const std::byte> b);  ///< Sends the reply (bytes may be empty). @param call_id the call id @param status the status of the reply @param b the encoded reply @return Status::Ok, or the error
  std::int32_t deliver_item(bool callee, const tpp_link_item* it);                  ///< Runs the handler of an item, and counts it taken when it says so. @param callee true for an ITEM of a served call, false for an RITEM @param it the item @return the result for the C core
  std::int32_t request_stream(const Entry& e, const tpp_link_request& r);           ///< A REQUEST for a streaming method: takes a slot and runs the Start step. @param e the entry of the method @param r the request @return the result for the C core
  void stream_event(const tpp_link_event& e);                                       ///< Steers REQUEST_END and STREAM_FAILED to the handler, and tells it Step::Ended for calls that ended. @param e the event
  void stream_step(std::uint32_t call_id, Step step, Rpc status);                   ///< Runs the handler of a served streaming call for step. @param call_id the call id @param step the step @param status the status of the step
  void stream_ended(std::uint32_t call_id, Rpc status);                             ///< The served call is over without the handler: frees its slot, then runs the handler once with Step::Ended. @param call_id the call id @param status the status of the end
  void end_served(Rpc status);                                                      ///< Every served call still open is over: stream_ended for each streaming one, and the parked replies are dropped. @param status the status of the end
  void retry_steps();                                                               ///< At Ev::CanSend, after the parked replies: runs again the End or Failed steps that found no room, then Step::Ready for the refused senders (base_ready.hpp).
  void flush_consumes(std::uint64_t now);                                           ///< Consumes the items that handlers took while receive ran (consume cannot run before the core counts the item). @param now the time now, in the caller's ms
  Status stream_ready();                                                            ///< Ok when both sides have a window and the session is open, else why a streaming call is refused. @return Status::Ok, or why
  template <class F> Status bind_stream(std::uint32_t id, HandlerFn fn, const F& f);  ///< Fills the handler table entry of a streaming method (serve). @param id the method's id @param fn the handler thunk @param f the handler @return Status::Ok, or the error of claim
  StreamSlot* take_slot(bool callee, std::uint32_t call_id);                        ///< A free slot for the call; when none is free, the slots of calls that are over are freed first. @param callee true for a served call @param call_id the call id @return the slot, or null
  Status take_stream_call(bool want_slot, Pending*& p, StreamSlot*& s);             ///< Checks stream_ready, then takes a Pending entry and, when wanted, a caller slot. @param want_slot true when a caller slot is wanted @param p receives the Pending entry @param s receives the slot @return Status::Ok, or the error
  Status stream_started(Status r, Pending* p, StreamSlot* s, std::uint32_t call_id);  ///< After call_bytes: on failure frees p and s, else gives both the call id. @param r the result of call_bytes @param p the Pending entry @param s the slot, or null @param call_id the call id @return r
  template <class Transport> bool flush(Transport& t, std::uint64_t now);          ///< Sends what poll_send gives, to t, until it is empty or t refuses; false when a unit is held back. @param t the transport @param now the time now, in the caller's ms @return false when a unit is held back, else true
  tpp_link* c_ = nullptr; /**< The C link, null until a successful start. */ Status init_{Status::InvalidArgument};  ///< The result of start.
  bool connected_ = false;                   ///< What pump last saw of Transport::connected().
  Status nonce_refused_{}; /**< Why pump did not start its latest handshake: InvalidArgument (no Config::nonce), Io (it gave 0), else Ok. */ Status unit_refused_{};  ///< Why the latest unit size was refused.
  std::uint32_t held_ = 0; /**< Bytes of the unit in tx_ that the transport refused. */ std::uint32_t max_mtu_ = 0;  ///< Limits::mtu.
  std::uint32_t names_count_ = 0; /**< Config::names_count. */ std::uint32_t names_digest_ = 0; /**< Config::names_digest. */ std::uint32_t schema_digest_ = 0;  ///< Config::schema_digest.
  std::uint64_t now_ = 0;                    ///< The time of the latest entry point.
  Buffers b_{}; /**< The storage. */ std::uint32_t (*nonce_)() = nullptr;  ///< Config::nonce.
  EventFn ev_fn_ = nullptr; /**< The event thunk. */ Closure ev_data_{};  ///< The event handler.
  Pending ping_{}; /**< The PING in flight. */ [[no_unique_address]] TraceHook trace_{};  ///< The trace hook (empty without TPP_LINK_TRACE).
  StreamTable streams_{}; /**< The open streaming calls. */ ParkTable parked_{};  ///< The replies that the core refused with WouldBlock and the link keeps (parked.hpp).
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_HPP_
