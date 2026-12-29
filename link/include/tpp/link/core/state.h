/** @file link/include/tpp/link/core/state.h
 * The internal state of one link: one block of caller memory, laid out as
 *   [struct tpp_link][channels][rx slots][tx slots][issued calls][served calls]
 *   [ch0 rx buffer, 64][ch0 tx buffer, 64][rx buffers][tx buffers][stream frame buffer]
 * struct tpp_link holds the session, the kept configuration, the stream decoder, (TPP_LINK_COUNTERS) the counters and (TPP_LINK_SECURITY) the state of Link's own protection.
 * Slot 0 of the rx and tx slot arrays belongs to channel 0; slots 1..n are the pool of channels 1..15 (spec.md section 6.2).
 * Timers are uint32_t milliseconds (wrapping; every timer is below 2^31 ms). Offsets of the arrays: layout.h.
 * @ingroup link_abi */
#ifndef TPP_LINK_CORE_STATE_H_
#define TPP_LINK_CORE_STATE_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/limits.h"

#include "tpp/link/core/options.h"

#include "tpp/link/security/sec_state.h" /* empty without TPP_LINK_SECURITY */
/** Size of a type as uint32_t. */
#define TPP_LINK_SIZE(T) ((uint32_t)sizeof(T))

/** Completion callback of a call or an acknowledged message. */
typedef void (*tpp_link_result_fn)(void *user, const tpp_link_result *r);

/** The session (once): handshake, agreement and the clock. 76 bytes on 32 bits (spec.md section 13 counted 68: frame_taken, 16-bit codec ids and can_send are the 8 more). */
typedef struct tpp_link_session {
    void *ping_user;                   /**< user pointer of the PING in flight */
    tpp_link_result_fn ping_on_result; /**< on_result of the PING in flight, or NULL */
    /** @{ */ uint32_t my_nonce, peer_nonce, incompatible_nonce;  /**< the nonces: this side's in its HELLO, the peer's, and the one of the last incompatible HELLO already answered */ /** @} */
    /** @{ */ uint32_t hello_timer, hello_last_taken, setup_timer;
                                       /**< hello_timer: the HELLO repeat (state HELLO); hello_last_taken: the last HELLO taken (ESTABLISHED, OPEN) or the
                                          last stray-caused one (HELLO), valid with TPP_LINK_SF2_HELLO_TAKEN; setup_timer: setup_timeout (ESTABLISHED) */ /** @} */
    uint32_t frame_taken;              /**< when the last stream frame was taken: the 100 ms rule of the extra 00 (spec.md section 4.4) */
    /** @{ */ uint32_t now_lo, now_hi;           /**< the last now_ms given by the caller (tpp_link_next_deadline has no now) */ /** @} */
    /** @{ */ uint16_t peer_max_packet, peer_max_message, peer_names_count;  /**< what the peer's HELLO stated: its largest packet, its largest message and the length of its names table */ /** @} */
    /** @{ */ uint16_t mtu, agreed_m, next_call_id;  /**< the unit size of the transport, the agreed names count m (0 when the names differ), and the call id of the next call */ /** @} */
    uint16_t hello_interval;  /**< the HELLO repeat interval now, ms: doubled up to its cap */
    /** @{ */ int16_t tx_codec, rx_codec;        /**< the codec id of each direction (0..255, private ids 128..255 included), -1 for none */ /** @} */
    /** @{ */ uint8_t state, flags, flags2;      /**< TPP_LINK_STATE_*, TPP_LINK_SF_*, TPP_LINK_SF2_* */ /** @} */
    /** @{ */ uint8_t close_reason, agreed_version, peer_frag_window, peer_capabilities;  /**< the TPP_LINK_CLOSE_* reason of tpp_link_close, the agreed link version, the peer's fragment window, and the peer's capability bits (RELIABLE; its stream window in bits 7-4) */ /** @} */
    /** @{ */ uint8_t hello_bits, ping_state, loss_cause;  /**< hello_bits: TPP_LINK_HB_* (hello.h) */ /** @} */
    /** @{ */ uint8_t absent_channel, absent_seq; /**< the global answer for an absent channel (spec.md section 5.1) */ /** @} */
    uint8_t can_send;                  /**< the CAN_SEND flag of spec.md section 6.7: set by a send call that answered WOULD_BLOCK, cleared when the event is raised or the session is lost */
} tpp_link_session;

/** The configuration kept after init (once): 64 bytes on 32 bits, 72 with streaming (the two item handlers). Zero fields are already replaced by defaults, except the timers. */
typedef struct tpp_link_kept {
    /** @{ */ uint8_t transport_flags, channels, rx_slots, tx_slots, max_calls, frag_window;  /**< first: the most read, so that their offsets are short */ /** @} */
    /** @{ */ uint8_t retries, codecs_len;                      /**< retries 0 = default */ /** @} */
    const uint32_t *names_prefix_digests;  /**< the digest of the first k names for each k, or NULL (then names_digest only) */
    void *user;  /**< passed to every callback */
    int32_t (*on_message)(void *user, const tpp_link_message *m);  /**< the application's on_message (tpp_link_config) */
    int32_t (*on_request)(void *user, const tpp_link_request *r);  /**< the application's on_request */
    void (*on_event)(void *user, const tpp_link_event *e);  /**< the application's on_event */
    uint32_t (*nonce)(void *user);  /**< the application's nonce source */
    /** @{ */ uint32_t names_digest, schema_digest, setup_timeout_ms;  /**< the digests of the names table and of the schema, and the setup timeout in ms */ /** @} */
    /** @{ */ uint16_t max_packet, max_message, names_count;  /**< this side's largest packet and largest message, and the length of its names table */ /** @} */
    /** @{ */ uint16_t ack_timeout_ms, reassembly_timeout_ms;   /**< 0 = default, resolved when the peer's RELIABLE bit is known */ /** @} */
    uint8_t codecs[TPP_LINK_MAX_CODECS];  /**< the codec ids this side offers, codecs_len of them */
    /** @{ */ uint8_t stream_window, spare;      /**< stream_window: own W, 0..TPP_LINK_STREAM_WINDOW_MAX (always 0 without streaming) */ /** @} */
#if TPP_LINK_STREAMING
    int32_t (*on_item)(void *user, const tpp_link_item *it);   /* an ITEM at the callee */
    int32_t (*on_ritem)(void *user, const tpp_link_item *it);  /* an RITEM at the caller */
#endif
    TPP_LINK_KEPT_TRACE /* call tracing, 28 bytes (options.h); tracing.md section 3 budgeted 16, see the note tracing/c-02 */
} tpp_link_kept;

/** The stream decoder (once): 8 bytes. The frame bytes themselves are in the frame buffer. Fmax can reach 65798, so frame_len is 32 bits. */
typedef struct tpp_link_decoder {
    uint32_t frame_len;                /**< bytes in the frame buffer */
    /** @{ */ uint8_t cobs_code, bytes_left, flags;  /**< flags: bit 0 overflow */ /** @} */
    uint8_t spare[1];  /**< zero */
} tpp_link_decoder;

/** One channel (C): both sequence spaces, the acknowledged message in flight, pending ACKs. 28 bytes on 32 bits. */
typedef struct tpp_link_channel {
    uint32_t timer;                    /**< retransmission or BUSY timer of the message in flight; runs only with TPP_LINK_CF_TIMER */
    /** @{ */ uint16_t acked_offset, next_offset, sent_end, current_timeout, pending_progress_offset;  /**< the message in flight: the acknowledged offset, the next offset to send and the end sent so far (an END, GRANT or RGRANT entry keeps its call id here); its timeout now; the offset of the pending PROGRESS mark */ /** @} */
    /** @{ */ uint8_t snd_next_ack, snd_next_be; /**< next seq of each sending space */ /** @} */
    /** @{ */ uint8_t rcv_expected, rcv_last_status, rcv_last_be;  /**< the receive side: the next acknowledged seq expected, the status of the last one delivered, the seq of the last best-effort message */ /** @} */
    uint8_t flags;                     /**< TPP_LINK_CF_* (limits.h) and TPP_LINK_CFX_* (below) */
    /** @{ */ uint8_t if_state, if_slot_or_call, if_seq, if_retries, if_sends;  /**< sends 1..9 */ /** @} */
    uint8_t spare[2];  /**< zero */
    uint8_t pending_progress_seq;  /**< the seq of the pending PROGRESS mark; a later mark overwrites it */
} tpp_link_channel;

/** More bits of tpp_link_channel.flags, all of the sender: the timer runs, the message in flight is fragmented, it is being sent again from acked_offset. */
enum { TPP_LINK_CF_TIMER = 0x20, /**< the timer runs */ TPP_LINK_CF_FRAGMENTED = 0x40, /**< the message in flight is fragmented */ TPP_LINK_CF_RETX = 0x80 /**< it is being sent again from acked_offset */ }; /* NOLINT(performance-enum-size): C11 gives an enum no type */

/** One reassembly slot (R): 16 bytes on 32 bits. */
typedef struct tpp_link_rx_slot {
    uint32_t timer;                    /**< reassembly timer */
    /** @{ */ uint16_t total_len, next_offset, id;  /**< id: message id, or call_id of a REPLY */ /** @} */
    /** @{ */ uint8_t state, channel_space, seq, kind;  /**< channel_space = channel << 1 | ACKREQ */ /** @} */
    /** @{ */ uint8_t progress, aux;             /**< progress count; callee entry of a REQUEST, or status of a REPLY */ /** @} */
} tpp_link_rx_slot;

/**
 * One transmit slot (T): the message kept for retransmission. 24 bytes on 32 bits. next_offset is the progress of a best-effort message
 * (the acknowledged one in flight has its offsets in the channel). A REQUEST keeps the deadline field of its first packet, so that a
 * retransmission is the same bytes: its low 16 bits in next_offset and the high bits in status (chan_tx_int.h has the accessors).
 */
typedef struct tpp_link_tx_slot {
    void *user;                        /**< on_result user pointer */
    tpp_link_result_fn on_result;      /**< on_result of an acknowledged publish, or NULL */
    /** @{ */ uint16_t length, next_offset, id, call_id;  /**< the message: its length, the progress of a best-effort one, the message id, and the call id of a REPLY or a stream entry */ /** @} */
    /** @{ */ uint8_t state, channel, kind_flags, seq, call_index, status;  /**< kind_flags = kind | ACKREQ << 4; status: REPLY */ /** @} */
    uint16_t packet_size;              /**< the packet size S fixed when the first packet was taken; 0 before */
} tpp_link_tx_slot;

#if TPP_LINK_STREAMING
/**
 * The counters of the streams of one call entry (spec.md section 7.7), 8 bytes: the stream this side sends (sent, limit) and the one it receives
 * (received, consumed, granted); all u8, modulo 256. flags: TPP_LINK_STF_* (strm.h). The caller sends the request stream and receives the reply stream, the callee the reverse.
 */
typedef struct tpp_link_stream {
    uint8_t sent, limit, received, consumed, granted, flags;
    uint8_t spare[2];
} tpp_link_stream;
#endif

/** One issued call (I): 20 bytes on 32 bits, 28 with streaming. */
typedef struct tpp_link_call_out {
    void *user;  /**< on_result user pointer */
    tpp_link_result_fn on_result;  /**< the completion callback of the call */
    uint32_t deadline;                 /**< absolute timer, ms */
    /** @{ */ uint16_t call_id, id;  /**< the call id on the wire and the message id */ /** @} */
    /** @{ */ uint8_t state, channel;  /**< the TPP_LINK_CO_* state and the channel of the call */ /** @} */
    uint8_t spare[2];  /**< zero */
#if TPP_LINK_STREAMING
    tpp_link_stream st;                /**< the counters of the two streams of the call */
#endif
} tpp_link_call_out;

/** One served call (S): 8 bytes on 32 bits, 16 with streaming. */
typedef struct tpp_link_call_in {
    uint32_t deadline;                 /**< the REQUEST's field until delivered, then an absolute timer */
    uint16_t call_id;  /**< the call id of the REQUEST */
    /** @{ */ uint8_t state, channel;  /**< the TPP_LINK_CI_* state and the channel of the call */ /** @} */
#if TPP_LINK_STREAMING
    tpp_link_stream st;                /**< the counters of the two streams of the call */
#endif
} tpp_link_call_in;

/** The link: the fixed part of the state; the arrays of layout.h follow it in the same block. */
struct tpp_link {
    tpp_link_kept kept;                /**< configuration; first, with its most read fields first, so that their offsets are short */
    tpp_link_session session;          /**< handshake and clock */
    tpp_link_decoder decoder;          /**< stream frame decoder */
#if TPP_LINK_COUNTERS
    uint32_t counters[TPP_LINK_COUNTER_N + (TPP_LINK_SECURITY ? 4 : 0)];  /**< in the order of tpp_link_counters, from packets_in; a build with security has PLAIN, NO_KEYS, REPLAY and AUTH after them */
#endif
#if TPP_LINK_SECURITY
    tpp_link_sec sec;                  /**< Link's own protection (security/sec_state.h); last, so that nothing else moves */
#endif
};

/** Rounds a part size up to the pointer size, so that every part starts aligned. */
#define TPP_LINK_PART(n) (((uint32_t)(n) + (uint32_t)sizeof(void *) - 1u) & ~((uint32_t)sizeof(void *) - 1u))

/** Bytes of n elements of type T. */
#define TPP_LINK_ARR(n, T) ((uint32_t)(n) * (uint32_t)sizeof(T))

/** Bytes of the arrays for channels CH, reassembly slots RX, transmit slots TX and calls CALLS (each slot array has one more for channel 0); each array is rounded up to the pointer size. */
#define TPP_LINK_ARRAYS_BYTES(CH, RX, TX, CALLS) (TPP_LINK_PART(TPP_LINK_ARR(CH, tpp_link_channel)) + TPP_LINK_PART(TPP_LINK_ARR((RX) + 1u, tpp_link_rx_slot)) + TPP_LINK_PART(TPP_LINK_ARR((TX) + 1u, tpp_link_tx_slot)) + TPP_LINK_PART(TPP_LINK_ARR(CALLS, tpp_link_call_out)) + TPP_LINK_PART(TPP_LINK_ARR(CALLS, tpp_link_call_in)))

/** Bytes of state without the slot and frame buffers: the fixed part and the arrays (the figure that spec.md section 13 budgets). */
#define TPP_LINK_STATE_BYTES(CH, RX, TX, CALLS) (TPP_LINK_PART(sizeof(struct tpp_link)) + TPP_LINK_ARRAYS_BYTES(CH, RX, TX, CALLS))

/** State budget of spec.md section 13 for the defaults, without and with counters (bytes, 32-bit targets); the figures with streaming are those of its table. */
#if TPP_LINK_STREAMING
enum { /** @{ */ TPP_LINK_BUDGET = 576, TPP_LINK_BUDGET_WITH_COUNTERS = 716, TPP_LINK_BUDGET_SMALL = 384, TPP_LINK_BUDGET_SMALL_WITH_COUNTERS = 524 /**< the defaults and a small device, each without and with counters */ /** @} */ }; /* NOLINT(performance-enum-size): C11 gives an enum no type */
#else
/** The same budgets for a build without streaming (spec.md section 13). */
enum { /** @{ */ TPP_LINK_BUDGET = 512, TPP_LINK_BUDGET_WITH_COUNTERS = 652, TPP_LINK_BUDGET_SMALL = 352, TPP_LINK_BUDGET_SMALL_WITH_COUNTERS = 492 /**< the defaults and a small device, each without and with counters */ /** @} */ };
#endif
/** What security (256) and call tracing (28, the members of tpp_link_kept) add to the budgets. */ enum { TPP_LINK_BUDGET_SECURITY = (TPP_LINK_SECURITY ? 256 : 0) + (TPP_LINK_TRACE ? 28 : 0) /**< added by security: spec.md 10.9 says about 230, docs/security.md section 7 counts */ }; /* NOLINT(performance-enum-size): C11 gives an enum no type */

#if UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_channel) == 28 && sizeof(tpp_link_rx_slot) == 16 && sizeof(tpp_link_tx_slot) == 24 &&
                           sizeof(tpp_link_call_out) == (TPP_LINK_STREAMING ? 28 : 20) && sizeof(tpp_link_call_in) == (TPP_LINK_STREAMING ? 16 : 8),
                       "an array element of the state changed its size on 32 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_session) == 76 && sizeof(tpp_link_kept) == (TPP_LINK_STREAMING ? 72 : 64) + (TPP_LINK_TRACE ? 28 : 0) && sizeof(tpp_link_decoder) == 8,
                       "a fixed part of the state changed its size on 32 bits");
#if TPP_LINK_COUNTERS
TPP_LINK_STATIC_ASSERT(TPP_LINK_STATE_BYTES(4, 2, 2, 4) <= (unsigned)TPP_LINK_BUDGET_WITH_COUNTERS + (unsigned)TPP_LINK_BUDGET_SECURITY,
                       "the default state is over the budget of spec.md section 13 (TPP_LINK_BUDGET_WITH_COUNTERS)");
TPP_LINK_STATIC_ASSERT(TPP_LINK_STATE_BYTES(2, 1, 1, 2) <= (unsigned)TPP_LINK_BUDGET_SMALL_WITH_COUNTERS + (unsigned)TPP_LINK_BUDGET_SECURITY,
                       "the small-device state is over the budget of spec.md section 13 (TPP_LINK_BUDGET_SMALL_WITH_COUNTERS)");
#else
TPP_LINK_STATIC_ASSERT(TPP_LINK_STATE_BYTES(4, 2, 2, 4) <= (unsigned)TPP_LINK_BUDGET + (unsigned)TPP_LINK_BUDGET_SECURITY,
                       "the default state is over the budget of spec.md section 13 (TPP_LINK_BUDGET)");
TPP_LINK_STATIC_ASSERT(TPP_LINK_STATE_BYTES(2, 1, 1, 2) <= (unsigned)TPP_LINK_BUDGET_SMALL + (unsigned)TPP_LINK_BUDGET_SECURITY,
                       "the small-device state is over the budget of spec.md section 13 (TPP_LINK_BUDGET_SMALL)");
#endif
#endif

#endif /* TPP_LINK_CORE_STATE_H_ */
