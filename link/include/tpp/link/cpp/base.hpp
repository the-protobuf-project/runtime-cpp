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
  /** Ok when the link was initialised, else why not; every other call then returns InvalidArgument. */
  Status status() const { return init_; }
  bool ok() const { return init_.ok(); }  ///< True when the link was initialised.
  /** The C handle, for the functions of tpp/link.h that this class does not wrap. */
  tpp_link* handle() const { return c_; }
  std::uint32_t names_count() const { return names_count_; }      ///< The count of the name table of the Config the link was made with (a service checks it against its table).
  std::uint32_t names_digest() const { return names_digest_; }    ///< The digest of that name table.
  std::uint32_t schema_digest() const { return schema_digest_; }  ///< The schema digest of that Config.
  /** How many replies the link keeps for the core now (Limits::parked): taken from a handler with Ok and not yet accepted by the core. */
  std::uint32_t parked_replies() const { return parked_.count(); }
  Status nonce_status() const { return nonce_refused_; }  ///< Why pump did not start its latest handshake: InvalidArgument (no Config::nonce), Io (it gave 0), else Ok.
  /** Why the latest unit size was refused (mtu_changed, so an UP or UNIT event of the driver): InvalidArgument for 0 or above Limits::mtu, else Ok. Connection::status() says it. */
  Status unit_status() const { return unit_refused_; }
  /** The session state. */
  State state() const { return static_cast<State>(tpp_link_get_state(c_)); }
  /** The transport is connected: start the handshake from Closed (tpp_link_transport_up). nonce is not 0 and differs from the last one. */
  Status up(std::uint32_t nonce, std::uint64_t now);
  /** The transport is disconnected: lose the session (tpp_link_transport_down); open calls end Unavailable. */
  Status down(std::uint64_t now);
  /** Close the session with a reason 0..255 (tpp_link_close); open calls end Unavailable, no Ev::Lost. */
  Status close(std::uint32_t reason, std::uint64_t now);
  /**
   * The transport's unit size changed (tpp_link_set_mtu): runs the due timers like every entry point; a size below the packet size kept for a
   * message in flight loses the session inside the call (Ev::Lost with arg TPP_LINK_LOST_MTU, after the completions). InvalidArgument for 0 and above Limits::mtu, and then unit_status() says so.
   */
  Status mtu_changed(std::uint32_t mtu, std::uint64_t now);
  /** Bytes arrived: one unit or any chunk of a stream (tpp_link_receive). May run handlers and callbacks. */
  Status receive(std::span<const std::byte> bytes, std::uint64_t now);
  /** Time is now: run due timers (tpp_link_tick). May run callbacks. */
  Status tick(std::uint64_t now);
  /** When tick must run next, in the caller's milliseconds; UINT64_MAX when no timer runs. */
  std::uint64_t next_deadline() const { return tpp_link_next_deadline(c_); }
  /** The next unit to send, written into out (at least the wire unit size); 0 bytes when there is none (tpp_link_poll_send). */
  Result<std::size_t> poll_send(std::span<std::byte> out, std::uint64_t now);
  /** Fills out with the peer and session facts (tpp_link_get_peer_info). */
  Status peer_info(tpp_link_peer_info& out) const;
  /** Fills out with the event counters (tpp_link_get_counters). */
  Status counters(tpp_link_counters& out) const;

  /** Sets the one event handler: f(const Event&), a small trivially copyable callable. Replaces the previous one. */
  template <class F>
  Status on_event(const F& f);
  /** PING on channel 0; f(Rpc) runs once with the final status. WouldBlock while an earlier PING is in flight. */
  template <class F>
  Status ping(const F& f, std::uint64_t now);
  /** Handles publishes of topic t: f(const T&) returns Status (or void). Replaces the handler of t; InvalidArgument when the id has another kind of handler. An id with no entry is answered NoHandler. */
  template <class T, class F>
  Status on(const Topic<T>& t, const F& f);
  /** Serves method m: f(const Req&, Reply<Rep>) returns Status; Status::Busy asks the caller to send it again. InvalidArgument, and the first handler kept, when the id has a handler already. */
  template <class Req, class Rep, class F>
  Status serve(const Method<Req, Rep>& m, const F& f);
  /** Retires each id of retired (one retired already costs no entry) and reserves one entry for each of ids (distinct), which a later on or serve takes; until then it answers NoHandler.
   *  All or nothing: BufferTooSmall for lack of room, InvalidArgument when an id is reserved or has a handler (a second Use of a service), UnknownId when an id of ids is retired. */
  Status reserve(std::span<const std::uint32_t> ids, std::span<const std::uint32_t> retired = {});
  /** Marks id retired, a local mark: a send of it returns UnknownId and an arriving one is answered UnknownId. Uses a table entry. */
  Status retire(std::uint32_t id);
  /** Encodes v and publishes it on t (best effort, or acknowledged when t says so). WouldBlock is a normal result. */
  template <class T>
  Status publish(const Topic<T>& t, const T& v, std::uint64_t now);
  /** As above; for an acknowledged topic, done(Rpc) runs once with the final status (ignored for a best-effort topic). */
  template <class T, class F>
  Status publish(const Topic<T>& t, const T& v, std::uint64_t now, const F& done);
  /** Calls m with req; done(const Outcome<Rep>&) runs once, also for an explicit Call::cancel (Cancelled), but not when the Call is destroyed first. */
  template <class Req, class Rep, class F>
  [[nodiscard]] Result<Call> call(const Method<Req, Rep>& m, const Req& req, std::uint32_t deadline_ms, const F& done, std::uint64_t now);
  /** Answers a served call with a status and no payload; call_id is the one the handler was given. Ok also when the core refused it and the link keeps it to send later, see reply with a payload. */
  Status reply(std::uint32_t call_id, Rpc status);
  /** Answers a served call with status Ok or another status and the encoded v as its payload (the detail, when not Ok). The core refuses it with WouldBlock while the channel holds this side's own
   *  acknowledged message: with a parked entry free (Limits::parked) the reply is kept and the result is Ok, sent at the next Ev::CanSend, oldest first, unless the call ends first. NotFound for a second reply. */
  template <class T>
  Status reply(std::uint32_t call_id, Rpc status, const T& v);
  /** Serves a method whose request is a stream: f(Incoming<Item>&, Reply<Rep>) is run for Step::Start, each Step::Item (Ok = taken) and Step::End, which it answers, or Step::Ended once if the call ends first. */
  template <class Item, class Rep, class F>
  Status serve(const RequestStreamMethod<Item, Rep>& m, const F& f);
  /** Serves a method whose reply is a stream: f(Incoming<Req>&, StreamReply<Item>) is run for Step::Start (the request), Step::Failed, Step::Ready after a refused send, finish or fail, and Step::Ended once if it ends without finish() or fail(). */
  template <class Req, class Item, class F>
  Status serve(const ReplyStreamMethod<Req, Item>& m, const F& f);
  /** Serves a method with both streams: f(Incoming<ReqItem>&, StreamReply<RepItem>) is run for every Step; Step::Ended once if the call ends without its finish() or fail(). */
  template <class ReqItem, class RepItem, class F>
  Status serve(const BothStreamsMethod<ReqItem, RepItem>& m, const F& f);
  /** Calls a method whose request is a stream; done(const Outcome<Rep>&) runs once. Send with the handle; Unsupported before the REQUEST when either side has window 0. */
  template <class Item, class Rep, class F>
  [[nodiscard]] Result<RequestStreamCall<Item>> call(const RequestStreamMethod<Item, Rep>& m, std::uint32_t deadline_ms, const F& done, std::uint64_t now);
  /** Calls a method whose reply is a stream: items(Incoming<Item>&) runs for each reply item (Ok = taken), done(Rpc) once at the end. */
  template <class Req, class Item, class FI, class FD>
  [[nodiscard]] Result<Call> call(const ReplyStreamMethod<Req, Item>& m, const Req& req, std::uint32_t deadline_ms, const FI& items, const FD& done,
                                  std::uint64_t now);
  /** Calls a method with both streams: items(Incoming<RepItem>&) runs for each reply item, done(Rpc) once; send the request items with the handle. */
  template <class ReqItem, class RepItem, class FI, class FD>
  [[nodiscard]] Result<RequestStreamCall<ReqItem>> call(const BothStreamsMethod<ReqItem, RepItem>& m, std::uint32_t deadline_ms, const FI& items,
                                                        const FD& done, std::uint64_t now);
  /** Sends an item of the request stream of an issued call (tpp_link_send_item, spec.md section 7.7); the bytes are copied. WouldBlock: no credit or position; Ev::CanSend follows, and RequestStreamCall::ready() says it. */
  Status send_item(std::uint32_t call_id, std::span<const std::byte> payload, std::uint64_t now);
  /** Closes the request stream of an issued call with an END (tpp_link_end); it goes behind the last item. A second end is InvalidArgument. */
  Status end(std::uint32_t call_id, std::uint64_t now);
  /** Sends an item of the reply stream of a served call (tpp_link_send_ritem); the bytes are copied. Results as send_item; WouldBlock is followed by Step::Ready. */
  Status send_ritem(std::uint32_t call_id, std::span<const std::byte> payload, std::uint64_t now);
  /** The application has taken n items of the incoming stream of a call (tpp_link_consume): the reply items at Side::Caller, the request items at Side::Callee. NotFound once the call is over (cancelled, expired, replied, lost): drop what was kept for it. */
  Status consume(Side side, std::uint32_t call_id, std::uint32_t n, std::uint64_t now);
  /**
   * Receive, tick, poll_send and send in one call (api.md section 5.1). Returns when to come back, in the caller's milliseconds
   * (UINT64_MAX: only an event). A unit the transport refuses (WouldBlock) is kept and sent first the next time. If the transport has
   * connected(), a change of it calls up and down; up takes Config::nonce as it is and never makes one up: with none, or a 0, nothing starts (nonce_status()), retried in 100 ms.
   */
  template <class Transport>
  std::uint64_t pump(Transport& t, std::uint64_t now);

 protected:
  /** The addresses of the storage that Link<Limits> owns, and their sizes. */
  struct Buffers {  // NOLINT(clang-analyzer-optin.performance.Padding): each address beside its size
    /** @{ */ void* state;  std::uint32_t state_n;      /**< The state block, aligned to TPP_LINK_ALIGN. */ /** @} */
    /** @{ */ Entry* table; std::uint32_t table_n;      /**< The handler table. */ /** @} */
    /** @{ */ Pending* pend; std::uint32_t pend_n;      /**< The table of results awaited. */ /** @} */
    /** @{ */ std::byte* scratch; std::uint32_t scratch_n;  /**< The encode buffer. */ /** @} */
    /** @{ */ std::byte* rx; std::uint32_t rx_n; std::byte* tx; std::uint32_t tx_n;  /**< The receive buffer and the unit buffer of pump. */ /** @} */
    /** @{ */ StreamSlot* streams; std::uint32_t streams_n;  /**< The slots of streaming calls (none when the link does not stream). */ /** @} */
    /** @{ */ void* parked; std::uint32_t parked_n;     /**< The entries of parked replies, ParkSlots<parked_n, park_bytes> (none when Limits::parked is 0). */ /** @} */
    /** @{ */ std::byte* sec; std::uint32_t sec_n;      /**< The buffer SEALED packets are opened into (none unless Limits::secure). */ /** @} */
  };
  LinkBase() = default;  ///< Unset until start.
  void start(const Limits& l, const Config& cfg, const Facts& f, const Buffers& b);  ///< Validates, sizes and initialises the C link in b.state; the result is status(). Called once by Link's constructor.
  void stop();  ///< Gives the C state back (tpp_link_deinit); Link's destructor.

 private:
  friend class Call;                                                                ///< Call cancels through the private clock and handle.
  template <class Rep> friend class Reply;                                          ///< The right to answer one served call (call.hpp).
  template <class Item> friend class RequestStreamCall;                             ///< Sends items with the private clock and encoder (stream_call.hpp).
  template <class Item> friend class StreamReply;                                   ///< Sends items with the private clock and encoder (stream_call.hpp).
  static std::int32_t on_message_c(void* u, const tpp_link_message* m);             ///< The C callback of a publish; looks the id up in the table.
  static std::int32_t on_request_c(void* u, const tpp_link_request* r);             ///< The C callback of a call; looks the id up in the table.
  static std::int32_t on_item_c(void* u, const tpp_link_item* it);                  ///< The C callback of an ITEM (callee): finds the call's slot.
  static std::int32_t on_ritem_c(void* u, const tpp_link_item* it);                 ///< The C callback of an RITEM (caller): finds the call's slot.
  static void on_event_c(void* u, const tpp_link_event* e);                         ///< The C callback of events; steers streams, then runs the event handler.
  static std::uint32_t nonce_c(void* u);                                            ///< The C callback of a nonce; runs Config::nonce.
  static void on_result_c(void* u, const tpp_link_result* r);                       ///< The C callback of a result; frees the Pending entry, then runs its thunk.
  Entry* find(std::uint32_t id);                                                    ///< The entry of id, or null.
  Status claim(std::uint32_t id, Kind kind, Entry*& out);                           ///< The entry for id as kind: its own, or a free one; an error for a bad or retired id, or a full table.
  Pending* take_pending();                                                          ///< A free Pending entry, marked used, or null.
  template <class T> Result<std::span<const std::byte>> encode(const T& v);        ///< Encodes v into the encode buffer; BufferTooSmall from the codec is TooLarge.
  Status publish_bytes(std::uint32_t id, std::uint32_t channel, bool ack, std::span<const std::byte> b, Pending* p, std::uint64_t now);  ///< Publishes the encoded payload; p is the Pending entry of the result, if any.
  /// Starts a call with the encoded request; call_id is the id.
  Status call_bytes(std::uint32_t id, std::uint32_t channel, std::uint32_t deadline_ms, std::span<const std::byte> b, Pending* p, std::uint32_t& call_id, std::uint64_t now);
  Status reply_bytes(std::uint32_t call_id, Rpc status, std::span<const std::byte> b);  ///< Sends the reply (bytes may be empty).
  std::int32_t deliver_item(bool callee, const tpp_link_item* it);                  ///< Runs the handler of an item, and counts it taken when it says so.
  std::int32_t request_stream(const Entry& e, const tpp_link_request& r);           ///< A REQUEST for a streaming method: takes a slot and runs the Start step.
  void stream_event(const tpp_link_event& e);                                       ///< Steers REQUEST_END and STREAM_FAILED to the handler, and tells it Step::Ended for calls that ended.
  void stream_step(std::uint32_t call_id, Step step, Rpc status);                   ///< Runs the handler of a served streaming call for step.
  void stream_ended(std::uint32_t call_id, Rpc status);                             ///< The served call is over without the handler: frees its slot, then runs the handler once with Step::Ended.
  void end_served(Rpc status);                                                      ///< Every served call still open is over: stream_ended for each streaming one, and the parked replies are dropped.
  void retry_steps();                                                               ///< At Ev::CanSend, after the parked replies: runs again the End or Failed steps that found no room, then Step::Ready for the refused senders (base_ready.hpp).
  void flush_consumes(std::uint64_t now);                                           ///< Consumes the items that handlers took while receive ran (consume cannot run before the core counts the item).
  Status stream_ready();                                                            ///< Ok when both sides have a window and the session is open, else why a streaming call is refused.
  template <class F> Status bind_stream(std::uint32_t id, HandlerFn fn, const F& f);  ///< Fills the handler table entry of a streaming method (serve).
  StreamSlot* take_slot(bool callee, std::uint32_t call_id);                        ///< A free slot for the call; when none is free, the slots of calls that are over are freed first.
  Status take_stream_call(bool want_slot, Pending*& p, StreamSlot*& s);             ///< Checks stream_ready, then takes a Pending entry and, when wanted, a caller slot.
  Status stream_started(Status r, Pending* p, StreamSlot* s, std::uint32_t call_id);  ///< After call_bytes: on failure frees p and s, else gives both the call id.
  template <class Transport> bool flush(Transport& t, std::uint64_t now);          ///< Sends what poll_send gives, to t, until it is empty or t refuses; false when a unit is held back.
  tpp_link* c_ = nullptr; Status init_{Status::InvalidArgument};  ///< The C link, null until a successful start; the result of start.
  bool connected_ = false;                   ///< What pump last saw of Transport::connected().
  Status nonce_refused_{}, unit_refused_{};  ///< Why pump did not start its latest handshake: InvalidArgument (no Config::nonce), Io (it gave 0), else Ok; why the latest unit size was refused.
  std::uint32_t held_ = 0, max_mtu_ = 0;     ///< Bytes of the unit in tx_ that the transport refused; Limits::mtu.
  std::uint32_t names_count_ = 0, names_digest_ = 0, schema_digest_ = 0;  ///< The numbers of the Config: the name table and the schema.
  std::uint64_t now_ = 0;                    ///< The time of the latest entry point.
  Buffers b_{}; std::uint32_t (*nonce_)() = nullptr;  ///< The storage; Config::nonce.
  EventFn ev_fn_ = nullptr; Closure ev_data_{};  ///< The event thunk and the event handler.
  Pending ping_{}; [[no_unique_address]] TraceHook trace_{};  ///< The PING in flight; the trace hook (empty without TPP_LINK_TRACE).
  StreamTable streams_{}; ParkTable parked_{};  ///< The open streaming calls; the replies that the core refused with WouldBlock and the link keeps (parked.hpp).
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_HPP_
