/**
 * @file base.hpp
 * LinkBase: everything of a link that does not depend on its Limits. Link<Limits> (link.hpp) owns the storage and hands LinkBase its
 * addresses. All behaviour is in the C core; this class converts types, keeps the fixed handler table, the table of results awaited,
 * the encode buffer, and the unit the transport refused. No exceptions, no heap, no RTTI (api.md section 5.1).
 */
#ifndef TPP_LINK_CPP_BASE_HPP_
#define TPP_LINK_CPP_BASE_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/link.h"
#include "tpp/link/cpp/closure.hpp"
#include "tpp/link/cpp/codec.hpp"
#include "tpp/link/cpp/status.hpp"
#include "tpp/link/cpp/types.hpp"

namespace tpp::link {

/** A call in flight (call.hpp). */
class Call;
/** The right to answer one served call (call.hpp). */
template <class Rep>
class Reply;
/** The end of a call (call.hpp). */
template <class Rep>
struct Outcome;

/** The link without its storage: use it through Link<Limits>. Not copyable, not movable (the C core keeps its address). */
class LinkBase {
 public:
  /** Not copyable. */
  LinkBase(const LinkBase&) = delete;
  /** Not assignable. */
  LinkBase& operator=(const LinkBase&) = delete;

  /** Ok when the link was initialised, else why not; every other call then returns InvalidArgument. */
  Status status() const { return init_; }
  /** True when the link was initialised. */
  bool ok() const { return init_.ok(); }
  /** The C handle, for the functions of tpp/link.h that this class does not wrap. */
  tpp_link* handle() const { return c_; }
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
   * message in flight loses the session inside the call (Ev::Lost with arg TPP_LINK_LOST_MTU, after the completions). InvalidArgument above Limits::mtu.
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
  /** Handles publishes of topic t: f(const T&) returns Status (or void). An id with no entry is answered NoHandler. */
  template <class T, class F>
  Status on(const Topic<T>& t, const F& f);
  /** Serves method m: f(const Req&, Reply<Rep>) returns Status; Status::Busy asks the caller to send it again. */
  template <class Req, class Rep, class F>
  Status serve(const Method<Req, Rep>& m, const F& f);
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
  /** Answers a served call with a status and no payload; call_id is the one the handler was given. */
  Status reply(std::uint32_t call_id, Rpc status);
  /** Answers a served call with status Ok or another status and the encoded v as its payload (the detail, when not Ok). */
  template <class T>
  Status reply(std::uint32_t call_id, Rpc status, const T& v);
  /** Sends an item of the request stream of an issued call (tpp_link_send_item, spec.md section 7.7); the bytes are copied. WouldBlock: no credit or position; Ev::CanSend follows. */
  Status send_item(std::uint32_t call_id, std::span<const std::byte> payload, std::uint64_t now);
  /** Closes the request stream of an issued call with an END (tpp_link_end); it goes behind the last item. A second end is InvalidArgument. */
  Status end(std::uint32_t call_id, std::uint64_t now);
  /** Sends an item of the reply stream of a served call (tpp_link_send_ritem); the bytes are copied. Results as send_item. */
  Status send_ritem(std::uint32_t call_id, std::span<const std::byte> payload, std::uint64_t now);
  /** The application has taken n items of the incoming stream of a call (tpp_link_consume): the reply items at Side::Caller, the request items at Side::Callee. */
  Status consume(Side side, std::uint32_t call_id, std::uint32_t n, std::uint64_t now);
  /**
   * Receive, tick, poll_send and send in one call (api.md section 5.1). Returns when to come back, in the caller's milliseconds
   * (UINT64_MAX: only an event). A unit the transport refuses (WouldBlock) is kept and sent first the next time. If the transport has
   * connected(), a change of it calls up and down.
   */
  template <class Transport>
  std::uint64_t pump(Transport& t, std::uint64_t now);

 protected:
  /** The addresses of the storage that Link<Limits> owns, and their sizes. */
  struct Buffers {
    void* state;  std::uint32_t state_n;      ///< The state block, aligned to TPP_LINK_ALIGN.
    Entry* table; std::uint32_t table_n;      ///< The handler table.
    Pending* pend; std::uint32_t pend_n;      ///< The table of results awaited.
    std::byte* scratch; std::uint32_t scratch_n;  ///< The encode buffer.
    std::byte* rx; std::uint32_t rx_n;        ///< The receive buffer of pump.
    std::byte* tx; std::uint32_t tx_n;        ///< The unit buffer of pump.
  };
  /** Unset until start. */
  LinkBase() = default;
  /** Validates, sizes and initialises the C link in b.state; the result is status(). Called once by Link's constructor. */
  void start(const Limits& l, const Config& cfg, const Facts& f, const Buffers& b);
  /** Gives the C state back (tpp_link_deinit); Link's destructor. */
  void stop();

 private:
  /** Call cancels through the private clock and handle. */
  friend class Call;
  /** The right to answer one served call (call.hpp). */
  template <class Rep>
  friend class Reply;
  /** The C callback of a publish; looks the id up in the table. */
  static std::int32_t on_message_c(void* u, const tpp_link_message* m);
  /** The C callback of a call; looks the id up in the table. */
  static std::int32_t on_request_c(void* u, const tpp_link_request* r);
  /** The C callback of events; runs the event handler. */
  static void on_event_c(void* u, const tpp_link_event* e);
  /** The C callback of a nonce; runs Config::nonce. */
  static std::uint32_t nonce_c(void* u);
  /** The C callback of a result; frees the Pending entry, then runs its thunk. */
  static void on_result_c(void* u, const tpp_link_result* r);
  /** The entry of id, or null. */
  Entry* find(std::uint32_t id);
  /** The entry for id as kind: the one it has, or a free one; an error for a bad id, a retired id or a full table. */
  Status claim(std::uint32_t id, Kind kind, Entry*& out);
  /** A free Pending entry, marked used, or null. */
  Pending* take_pending();
  /** Encodes v into the encode buffer; BufferTooSmall from the codec is TooLarge. */
  template <class T>
  Result<std::span<const std::byte>> encode(const T& v);
  /** Publishes bytes (the encoded payload); p, if not null, is the Pending entry of the result. */
  Status publish_bytes(std::uint32_t id, std::uint32_t channel, bool ack, std::span<const std::byte> b, Pending* p, std::uint64_t now);
  /** Starts a call with the encoded request; *call_id is the id. */
  Status call_bytes(std::uint32_t id, std::uint32_t channel, std::uint32_t deadline_ms, std::span<const std::byte> b, Pending* p,
                    std::uint32_t& call_id, std::uint64_t now);
  /** Sends the reply (bytes may be empty). */
  Status reply_bytes(std::uint32_t call_id, Rpc status, std::span<const std::byte> b);
  /** Sends what poll_send gives, to t, until it is empty or t refuses; false when a unit is being held back. */
  template <class Transport>
  bool flush(Transport& t, std::uint64_t now);

  tpp_link* c_ = nullptr;                    ///< The C link; null until a successful start.
  Status init_{Status::InvalidArgument};     ///< The result of start.
  bool connected_ = false;                   ///< What pump last saw of Transport::connected().
  std::uint32_t restarts_ = 0;               ///< How many handshakes pump started (nonce source).
  std::uint32_t held_ = 0;                   ///< Bytes of the unit in tx_ that the transport refused.
  std::uint32_t max_mtu_ = 0;                ///< Limits::mtu.
  std::uint64_t now_ = 0;                    ///< The time of the latest entry point.
  Buffers b_{};                              ///< The storage.
  std::uint32_t (*nonce_)() = nullptr;       ///< Config::nonce.
  EventFn ev_fn_ = nullptr;                  ///< The event thunk.
  Closure ev_data_{};                        ///< The event handler.
  Pending ping_{};                           ///< The PING in flight.
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_HPP_
