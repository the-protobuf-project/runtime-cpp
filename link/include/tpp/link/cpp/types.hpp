/**
 * @file types.hpp
 * The plain types of the C++ layer: Limits (the compile-time sizes), Config (what the application decides), Facts (what the transport
 * promises), Topic and Method (an id, a channel and a type), the session State and the Event of the link (api.md sections 1.2, 5.1, 7).
 */
#ifndef TPP_LINK_CPP_TYPES_HPP_
#define TPP_LINK_CPP_TYPES_HPP_

#include <cstdint>
#include <initializer_list>

#include "tpp/link.h"
#include "tpp/link/core/options.h"

namespace tpp::link {

/**
 * The sizes of one link, fixed at compile time (a structural class, so it is a template argument of Link). All fields are the values
 * of tpp_link_config and have no zero default here: write the number. Link<Limits> sizes its storage from them (see sizes.hpp).
 */
struct Limits {
  std::uint32_t max_packet = 244;  ///< Largest packet this side receives, 20..65535 (advertised in HELLO).
  std::uint32_t mtu = 20;          ///< Largest transport unit the link will be given, 20..65535; Facts::mtu must not exceed it.
  std::uint32_t channels = 4;      ///< Channels 0..channels-1, 1..16.
  std::uint32_t max_message = 1024;  ///< Largest payload received and sent, 1..65535; also the size of each slot.
  std::uint32_t rx_slots = 2;      ///< Reassembly slots, 1..255.
  std::uint32_t tx_slots = 2;      ///< Transmit slots, 1..255.
  std::uint32_t max_calls = 4;     ///< Entries of each call table (calls issued, calls served), 1..255.
  std::uint32_t handlers = 8;      ///< Entries of the handler table (on, serve and retire), 0..255.
  bool stream = false;             ///< True reserves the frame buffer of a byte-stream transport (Facts::boundaries false).
  std::uint32_t scratch = 0;       ///< Bytes of the encode buffer, 0 = max_message. A payload that does not encode into it is TooLarge.
  std::uint32_t stream_window = 4; ///< The window W of streaming calls (spec.md section 7.7), 0..15; above TPP_LINK_STREAM_WINDOW_MAX it is that; 0 turns streaming off.
  /** The window the link asks for: stream_window cut to TPP_LINK_STREAM_WINDOW_MAX, which is 0 in a build without streaming (TPP_LINK_STREAMING 0). */
  constexpr std::uint32_t window() const { return stream_window < TPP_LINK_STREAM_WINDOW_MAX ? stream_window : TPP_LINK_STREAM_WINDOW_MAX; }
  /** True when every field is in the range the C core accepts. */
  constexpr bool valid() const {
    return max_packet >= 20 && max_packet <= 65535 && mtu >= 20 && mtu <= 65535 && channels >= 1 && channels <= 16 &&
           max_message >= 1 && max_message <= 65535 && rx_slots >= 1 && rx_slots <= 255 && tx_slots >= 1 && tx_slots <= 255 &&
           max_calls >= 1 && max_calls <= 255 && handlers <= 255 && scratch <= 65535;
  }
};

/** A payload codec id (spec.md section 9); 128..255 are private and can be written as static_cast<Codec>(130). */
enum class Codec : std::uint8_t {
  Raw = TPP_LINK_CODEC_RAW,                  ///< Raw bytes.
  Protobuf = TPP_LINK_CODEC_PROTOBUF,        ///< Protocol Buffers.
  FlatBuffers = TPP_LINK_CODEC_FLATBUFFERS,  ///< FlatBuffers.
  CapnProto = TPP_LINK_CODEC_CAPNP,          ///< Cap'n Proto.
  Cbor = TPP_LINK_CODEC_CBOR,                ///< CBOR.
  Json = TPP_LINK_CODEC_JSON,                ///< JSON.
};

/** The codecs this side decodes and encodes, most preferred first, at most 8: {Codec::Protobuf}. */
struct CodecList {
  Codec ids[8]{};          ///< The ids.
  std::uint32_t len = 0;   ///< How many of them are set.
  /** An empty list (invalid for a link). */
  constexpr CodecList() = default;
  /** The listed codecs; those after the eighth are dropped. */
  constexpr CodecList(std::initializer_list<Codec> l) {
    for (Codec c : l) {
      if (len < 8) ids[len++] = c;
    }
  }
};

/** This side's name table (spec.md section 9): n entries, a digest of all of them, and optionally the n+1 prefix digests. */
struct Names {
  std::uint32_t count = 0;                       ///< Entries in the table, 0..12256.
  std::uint32_t digest = 0;                      ///< Digest of the whole table; any constant both sides share, by hand.
  const std::uint32_t* prefix_digests = nullptr;  ///< Null, or d(0)..d(count); const data that outlives the link.
};

/** Timers and the fragment window; zero is the default of spec.md section 6.5. */
struct Timers {
  std::uint32_t ack_timeout_ms = 0;         ///< Retransmission timeout, at most 65535.
  std::uint32_t retries = 0;                ///< Retries before the session is lost, at most 255.
  std::uint32_t reassembly_timeout_ms = 0;  ///< Silence after which a partial message is dropped, at most 65535.
  std::uint32_t setup_timeout_ms = 0;       ///< ESTABLISHED but not OPEN after this: session lost.
  std::uint32_t frag_window = 0;            ///< Fragments the peer may have outstanding, 1..255.
};

/** What the application decides: names, schema, codecs, optional timers and nonce source. */
struct Config {
  Names names{};                                ///< The name table.
  std::uint32_t schema_digest = 0;              ///< Digest of this side's payload schemas.
  CodecList codecs{Codec::Protobuf};            ///< The codecs of this side.
  Timers timers{};                              ///< Timers; all zero is the defaults.
  std::uint32_t (*nonce)() = nullptr;           ///< A fresh non-zero nonce for each handshake restart and for pump's first one. Null, or a source that gives 0, means pump starts no handshake (nonce_status()).
};

/** The facts a transport promises (api.md section 7); claim less when unsure. */
struct Facts {
  std::uint32_t mtu = 20;     ///< Largest unit at the start, at least 20 (24 where Link adds the CRC trailer).
  bool boundaries = false;    ///< Units arrive whole or not at all; false makes Link frame a byte stream (needs Limits::stream).
  bool integrity = false;     ///< Corrupt units are not delivered.
  bool ordered = false;       ///< No unit arrives after one sent later.
  bool reliable = false;      ///< While connected, every unit arrives.
  /** The TPP_LINK_T_* bits of these facts. */
  constexpr std::uint32_t flags() const {
    return (boundaries ? TPP_LINK_T_BOUNDARIES : 0u) | (integrity ? TPP_LINK_T_INTEGRITY : 0u) |
           (ordered ? TPP_LINK_T_ORDERED : 0u) | (reliable ? TPP_LINK_T_RELIABLE : 0u);
  }
};

/** A publish channel: an id, a channel and the payload type T; acknowledged asks for the peer's final ACK. */
template <class T>
struct Topic {
  std::uint32_t id;               ///< Message id, 32.. (table position + 31).
  std::uint32_t channel;          ///< Channel 1..channels-1.
  bool acknowledged = false;      ///< True: the publish is acknowledged (TPP_LINK_PUB_ACK), else best effort.
};

/** A method: an id, a channel, the request type and the reply type. A call is always acknowledged. */
template <class Req, class Rep>
struct Method {
  std::uint32_t id;       ///< Message id, 32...
  std::uint32_t channel;  ///< Channel 1..channels-1.
};

/** A method with a request stream and one reply (spec.md section 7.7): the REQUEST has no payload, then one ITEM per Item and an END, then the REPLY holds Rep. */
template <class Item, class Rep>
struct RequestStreamMethod {
  std::uint32_t id;       ///< Message id, 32...
  std::uint32_t channel;  ///< Channel 1..channels-1; a long stream should have one of its own (spec.md section 7.7).
};

/** A method with one request and a reply stream: the REQUEST holds Req, then one RITEM per Item, then the REPLY has no payload (status Ok). */
template <class Req, class Item>
struct ReplyStreamMethod {
  std::uint32_t id;       ///< Message id, 32...
  std::uint32_t channel;  ///< Channel 1..channels-1.
};

/** A method with a request stream of ReqItem and a reply stream of RepItem: the REQUEST has no payload, ITEMs and an END go one way, RITEMs the other, the REPLY has no payload. */
template <class ReqItem, class RepItem>
struct BothStreamsMethod {
  std::uint32_t id;       ///< Message id, 32...
  std::uint32_t channel;  ///< Channel 1..channels-1.
};

/** The two ends of a call, as the side of consume: the caller (the calls it issued) or the callee (the calls it serves). */
enum class Side : std::uint32_t {
  Caller = TPP_LINK_SIDE_CALLER,  ///< The caller: consumes the RITEMs of its calls.
  Callee = TPP_LINK_SIDE_CALLEE,  ///< The callee: consumes the ITEMs of the calls it serves.
};

/**
 * What a handler of a served streaming call is told, in the order it can happen. Ended is the last step of a call: after it the handler is run no more for that
 * call, and a handler that kept state for the call (a StreamReply, a flag such as "a reply stream is active", an item held with keep()) frees it there.
 */
enum class Step : std::uint8_t {
  Start,   ///< The REQUEST arrived (a request stream has no payload in it); the handler may refuse it with Busy.
  Item,    ///< One item arrived; Ok means taken, and the layer consumes it.
  End,     ///< The caller closed the request stream (Ev::RequestEnd): the handler now replies.
  Failed,  ///< An RITEM or a grant ended with a status other than Ok (Ev::StreamFailed): the handler decides, normally with a reply.
  /**
   * The call is over and the handler did not end it: the caller cancelled it (Incoming::status is Rpc::Cancelled, Ev::CallCancelled), its deadline passed
   * (Rpc::DeadlineExceeded, Ev::CallExpired), or the session was lost or closed (Rpc::Unavailable, Ev::Lost, close, down). Run once for each served call
   * whose handler did not answer it with an accepted finish(), fail() or reply, and never after one; not run when the Link is destroyed (no callback runs then).
   * From now on send, finish and fail of its StreamReply return NotFound.
   */
  Ended,
};

/** The session state (TPP_LINK_STATE_*). */
enum class State : std::uint32_t {
  Closed = TPP_LINK_STATE_CLOSED,                ///< No session.
  Hello = TPP_LINK_STATE_HELLO,                  ///< Handshake running.
  Established = TPP_LINK_STATE_ESTABLISHED,      ///< Alive, control only.
  Open = TPP_LINK_STATE_OPEN,                    ///< Application channels work.
};

/** A session or flow event (TPP_LINK_EV_*). */
enum class Ev : std::uint32_t {
  Open = TPP_LINK_EV_OPEN,                      ///< OPEN; arg = agreed id count.
  Lost = TPP_LINK_EV_LOST,                      ///< Session lost; arg = a TPP_LINK_LOST_* reason.
  CanSend = TPP_LINK_EV_CAN_SEND,               ///< A slot or entry is free after a send returned WouldBlock.
  NamesDiffer = TPP_LINK_EV_NAMES_DIFFER,       ///< The name tables differ; no id is usable.
  SchemasDiffer = TPP_LINK_EV_SCHEMAS_DIFFER,   ///< The schema digests differ; the application decides.
  Incompatible = TPP_LINK_EV_INCOMPATIBLE,      ///< No common link version.
  NoCodec = TPP_LINK_EV_NO_CODEC,               ///< No common codec.
  NotOpen = TPP_LINK_EV_NOT_OPEN,               ///< ESTABLISHED, never OPEN; arg = the final status.
  CallCancelled = TPP_LINK_EV_CALL_CANCELLED,   ///< The caller cancelled a call being served; arg = call id.
  CallExpired = TPP_LINK_EV_CALL_EXPIRED,       ///< The deadline of a call being served passed; arg = call id.
  RequestEnd = TPP_LINK_EV_REQUEST_END,         ///< The caller closed the request stream of a call being served; arg = call id.
  StreamFailed = TPP_LINK_EV_STREAM_FAILED,     ///< An item or a grant of a call being served failed; arg = call id, arg2 = the status (Rpc).
};

/** What on_event receives. */
struct Event {
  Ev code;                  ///< Which event.
  std::int32_t arg;         ///< Its argument (see Ev).
  std::int32_t arg2 = 0;    ///< Its second argument, 0 unless Ev says (Ev::StreamFailed).
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_TYPES_HPP_
