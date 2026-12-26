/**
 * @file state.h
 * The internal state of one link: one block of caller memory, laid out as
 *   [struct tpp_link][channels][rx slots][tx slots][issued calls][served calls]
 *   [ch0 rx buffer, 64][ch0 tx buffer, 64][rx buffers][tx buffers][stream frame buffer]
 * struct tpp_link holds the session, the kept configuration, the stream decoder and (TPP_LINK_COUNTERS) the counters.
 * Slot 0 of the rx and tx slot arrays belongs to channel 0; slots 1..n are the pool of channels 1..15 (spec.md section 6.2).
 * Timers are uint32_t milliseconds (wrapping; every timer is below 2^31 ms). Offsets of the arrays: layout.h.
 */
#ifndef TPP_LINK_CORE_STATE_H_
#define TPP_LINK_CORE_STATE_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/limits.h"

#ifndef TPP_LINK_COUNTERS
/** Build option: 1 (the default) keeps the 35 counters of spec.md section 13 in the state, 0 leaves them out. */
#define TPP_LINK_COUNTERS 1
#endif

#ifndef TPP_LINK_CALLS
/**
 * Build option: 1 (the default) keeps calls (REQUEST, REPLY and CANCEL), 0 leaves their code out (calls_off.c stands in). The public functions stay:
 * tpp_link_call, tpp_link_cancel and tpp_link_reply return TPP_LINK_E_UNSUPPORTED; a REQUEST that arrives is answered UNSUPPORTED, the rule of
 * spec.md section 5.4 step 4 for a kind the receiver does not implement (not specified for this case; a measurement, not a decision). A REPLY and a
 * CANCEL find no call, which the table of kinds in section 7.1 already answers OK (a REPLY that matches no open call is dropped). The state block keeps the call tables, so its size does not change.
 */
#define TPP_LINK_CALLS 1
#endif

#ifndef TPP_LINK_STREAM
/**
 * Build option: 1 (the default) keeps the stream binding (COBS frame, frame splitter, the extra 00), 0 leaves its code out. The public functions stay:
 * a configuration without TPP_LINK_T_BOUNDARIES is then refused by tpp_link_init with TPP_LINK_E_UNSUPPORTED (tpp_link_state_size and
 * tpp_link_wire_unit_size return 0), the nearest rules being the UNSUPPORTED status of spec.md section 3.3 ("a feature of a later version") and the
 * UNSUPPORTED of tpp_link_get_counters when the counters are built out (not specified for this case; a measurement, not a decision). A link that exists is a datagram link, so no stream byte is ever read or written.
 */
#define TPP_LINK_STREAM 1
#endif

/** Size of a type as uint32_t. */
#define TPP_LINK_SIZE(T) ((uint32_t)sizeof(T))

/** Completion callback of a call or an acknowledged message. */
typedef void (*tpp_link_result_fn)(void *user, const tpp_link_result *r);

/** The session (once): handshake, agreement and the clock. 76 bytes on 32 bits (spec.md section 13 counted 68: frame_taken, 16-bit codec ids and can_send are the 8 more). */
typedef struct tpp_link_session {
    void *ping_user;                   /* user pointer of the PING in flight */
    tpp_link_result_fn ping_on_result; /* on_result of the PING in flight, or NULL */
    uint32_t my_nonce, peer_nonce, incompatible_nonce;
    uint32_t hello_timer, hello_last_taken, setup_timer;
                                       /* hello_timer: the HELLO repeat (state HELLO); hello_last_taken: the last HELLO taken (ESTABLISHED, OPEN) or the
                                          last stray-caused one (HELLO), valid with TPP_LINK_SF2_HELLO_TAKEN; setup_timer: setup_timeout (ESTABLISHED) */
    uint32_t frame_taken;              /* when the last stream frame was taken: the 100 ms rule of the extra 00 (spec.md section 4.4) */
    uint32_t now_lo, now_hi;           /* the last now_ms given by the caller (tpp_link_next_deadline has no now) */
    uint16_t peer_max_packet, peer_max_message, peer_names_count;
    uint16_t mtu, agreed_m, next_call_id;
    uint16_t hello_interval;
    int16_t tx_codec, rx_codec;        /* the codec id of each direction (0..255, private ids 128..255 included), -1 for none */
    uint8_t state, flags, flags2;      /* TPP_LINK_STATE_*, TPP_LINK_SF_*, TPP_LINK_SF2_* */
    uint8_t close_reason, agreed_version, peer_frag_window, peer_capabilities;
    uint8_t hello_bits, ping_state, loss_cause;  /* hello_bits: TPP_LINK_HB_* (hello.h) */
    uint8_t absent_channel, absent_seq; /* the global answer for an absent channel (spec.md section 5.1) */
    uint8_t can_send;                  /* the CAN_SEND flag of spec.md section 6.7: set by a send call that answered WOULD_BLOCK, cleared when the event is raised or the session is lost */
} tpp_link_session;

/** The configuration kept after init (once): 64 bytes on 32 bits. Zero fields are already replaced by defaults, except the timers. */
typedef struct tpp_link_kept {
    uint8_t transport_flags, channels, rx_slots, tx_slots, max_calls, frag_window;  /* first: the most read, so that their offsets are short */
    uint8_t retries, codecs_len;                      /* retries 0 = default */
    const uint32_t *names_prefix_digests;
    void *user;
    int32_t (*on_message)(void *user, const tpp_link_message *m);
    int32_t (*on_request)(void *user, const tpp_link_request *r);
    void (*on_event)(void *user, const tpp_link_event *e);
    uint32_t (*nonce)(void *user);
    uint32_t names_digest, schema_digest, setup_timeout_ms;
    uint16_t max_packet, max_message, names_count;
    uint16_t ack_timeout_ms, reassembly_timeout_ms;   /* 0 = default, resolved when the peer's RELIABLE bit is known */
    uint8_t codecs[TPP_LINK_MAX_CODECS];
    uint8_t spare[2];
} tpp_link_kept;

/** The stream decoder (once): 8 bytes. The frame bytes themselves are in the frame buffer. Fmax can reach 65798, so frame_len is 32 bits. */
typedef struct tpp_link_decoder {
    uint32_t frame_len;                /* bytes in the frame buffer */
    uint8_t cobs_code, bytes_left, flags;  /* flags: bit 0 overflow */
    uint8_t spare[1];
} tpp_link_decoder;

/** One channel (C): both sequence spaces, the acknowledged message in flight, pending ACKs. 28 bytes on 32 bits. */
typedef struct tpp_link_channel {
    uint32_t timer;                    /* retransmission or BUSY timer of the message in flight; runs only with TPP_LINK_CF_TIMER */
    uint16_t acked_offset, next_offset, sent_end, current_timeout, pending_progress_offset;
    uint8_t snd_next_ack, snd_next_be; /* next seq of each sending space */
    uint8_t rcv_expected, rcv_last_status, rcv_last_be;
    uint8_t flags;                     /* TPP_LINK_CF_* (limits.h) and TPP_LINK_CFX_* (below) */
    uint8_t if_state, if_slot_or_call, if_seq, if_retries, if_sends;  /* sends 1..9 */
    uint8_t spare[2];
    uint8_t pending_progress_seq;
} tpp_link_channel;

/** More bits of tpp_link_channel.flags, all of the sender: the timer runs, the message in flight is fragmented, it is being sent again from acked_offset. */
enum { TPP_LINK_CF_TIMER = 0x20, TPP_LINK_CF_FRAGMENTED = 0x40, TPP_LINK_CF_RETX = 0x80 };

/** One reassembly slot (R): 16 bytes on 32 bits. */
typedef struct tpp_link_rx_slot {
    uint32_t timer;                    /* reassembly timer */
    uint16_t total_len, next_offset, id;  /* id: message id, or call_id of a REPLY */
    uint8_t state, channel_space, seq, kind;  /* channel_space = channel << 1 | ACKREQ */
    uint8_t progress, aux;             /* progress count; callee entry of a REQUEST, or status of a REPLY */
} tpp_link_rx_slot;

/**
 * One transmit slot (T): the message kept for retransmission. 24 bytes on 32 bits. next_offset is the progress of a best-effort message
 * (the acknowledged one in flight has its offsets in the channel). A REQUEST keeps the deadline field of its first packet, so that a
 * retransmission is the same bytes: its low 16 bits in next_offset and the high bits in status (chan_tx_int.h has the accessors).
 */
typedef struct tpp_link_tx_slot {
    void *user;                        /* on_result user pointer */
    tpp_link_result_fn on_result;      /* on_result of an acknowledged publish, or NULL */
    uint16_t length, next_offset, id, call_id;
    uint8_t state, channel, kind_flags, seq, call_index, status;  /* kind_flags = kind | ACKREQ << 4; status: REPLY */
    uint16_t packet_size;              /* the packet size S fixed when the first packet was taken; 0 before */
} tpp_link_tx_slot;

/** One issued call (I): 20 bytes on 32 bits. */
typedef struct tpp_link_call_out {
    void *user;
    tpp_link_result_fn on_result;
    uint32_t deadline;                 /* absolute timer, ms */
    uint16_t call_id, id;
    uint8_t state, channel;
    uint8_t spare[2];
} tpp_link_call_out;

/** One served call (S): 8 bytes on 32 bits. */
typedef struct tpp_link_call_in {
    uint32_t deadline;                 /* the REQUEST's field until delivered, then an absolute timer */
    uint16_t call_id;
    uint8_t state, channel;
} tpp_link_call_in;

/** The link: the fixed part of the state; the arrays of layout.h follow it in the same block. */
struct tpp_link {
    tpp_link_kept kept;                /**< configuration; first, with its most read fields first, so that their offsets are short */
    tpp_link_session session;          /**< handshake and clock */
    tpp_link_decoder decoder;          /**< stream frame decoder */
#if TPP_LINK_COUNTERS
    uint32_t counters[TPP_LINK_COUNTER_N];  /**< in the order of tpp_link_counters, from packets_in */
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

/** State budget of spec.md section 13 for the defaults, without and with counters (bytes, 32-bit targets). */
enum { TPP_LINK_BUDGET = 512, TPP_LINK_BUDGET_WITH_COUNTERS = 652, TPP_LINK_BUDGET_SMALL = 352, TPP_LINK_BUDGET_SMALL_WITH_COUNTERS = 492 };

#if UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_channel) == 28 && sizeof(tpp_link_rx_slot) == 16 && sizeof(tpp_link_tx_slot) == 24 &&
                           sizeof(tpp_link_call_out) == 20 && sizeof(tpp_link_call_in) == 8,
                       "an array element of the state changed its size on 32 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_session) == 76 && sizeof(tpp_link_kept) == 64 && sizeof(tpp_link_decoder) == 8,
                       "a fixed part of the state changed its size on 32 bits");
#if TPP_LINK_COUNTERS
TPP_LINK_STATIC_ASSERT(TPP_LINK_STATE_BYTES(4, 2, 2, 4) <= TPP_LINK_BUDGET_WITH_COUNTERS,
                       "the default state is over the budget of spec.md section 13 (652 bytes with counters)");
TPP_LINK_STATIC_ASSERT(TPP_LINK_STATE_BYTES(2, 1, 1, 2) <= TPP_LINK_BUDGET_SMALL_WITH_COUNTERS,
                       "the small-device state is over the budget of spec.md section 13 (492 bytes with counters)");
#else
TPP_LINK_STATIC_ASSERT(TPP_LINK_STATE_BYTES(4, 2, 2, 4) <= TPP_LINK_BUDGET,
                       "the default state is over the budget of spec.md section 13 (512 bytes)");
TPP_LINK_STATIC_ASSERT(TPP_LINK_STATE_BYTES(2, 1, 1, 2) <= TPP_LINK_BUDGET_SMALL,
                       "the small-device state is over the budget of spec.md section 13 (352 bytes)");
#endif
#endif

#endif /* TPP_LINK_CORE_STATE_H_ */
