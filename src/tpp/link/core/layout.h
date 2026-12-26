/**
 * @file layout.h
 * Where each array of the state block lives (see state.h), computed from the kept configuration, and the clock helpers.
 * Every offset is a multiple of the pointer size (each array is rounded up to it, so that an odd channel count keeps the pointer-holding tables aligned). Slot 0 of the rx and tx arrays is channel 0's; its buffer is 64 bytes.
 */
#ifndef TPP_LINK_CORE_LAYOUT_H_
#define TPP_LINK_CORE_LAYOUT_H_

#include <stdint.h>

#include "tpp/link/core/state.h"

/** Offset of the channel array. */
static inline uint32_t tpp_link_off_chan(void) {
    return TPP_LINK_PART(sizeof(struct tpp_link));
}
/** Offset of the reassembly slot array (channels + 1 slots). */
static inline uint32_t tpp_link_off_rx(const tpp_link_kept *k) {
    return tpp_link_off_chan() + TPP_LINK_PART((uint32_t)k->channels * TPP_LINK_SIZE(tpp_link_channel));
}
/** Offset of the transmit slot array (tx_slots + 1 slots). */
static inline uint32_t tpp_link_off_tx(const tpp_link_kept *k) {
    return tpp_link_off_rx(k) + TPP_LINK_PART(((uint32_t)k->rx_slots + 1u) * TPP_LINK_SIZE(tpp_link_rx_slot));
}
/** Offset of the issued-call table. */
static inline uint32_t tpp_link_off_out(const tpp_link_kept *k) {
    return tpp_link_off_tx(k) + TPP_LINK_PART(((uint32_t)k->tx_slots + 1u) * TPP_LINK_SIZE(tpp_link_tx_slot));
}
/** Offset of the served-call table. */
static inline uint32_t tpp_link_off_in(const tpp_link_kept *k) {
    return tpp_link_off_out(k) + TPP_LINK_PART((uint32_t)k->max_calls * TPP_LINK_SIZE(tpp_link_call_out));
}
/** Offset of the buffer area: the two channel 0 buffers, the rx pool, the tx pool, then the stream frame buffer. */
static inline uint32_t tpp_link_off_bufs(const tpp_link_kept *k) {
    return tpp_link_off_in(k) + TPP_LINK_PART((uint32_t)k->max_calls * TPP_LINK_SIZE(tpp_link_call_in));
}

/** Channel c (0..channels-1). */
static inline tpp_link_channel *tpp_link_chan(tpp_link *l, uint32_t c) {
    return (tpp_link_channel *)(void *)((uint8_t *)l + tpp_link_off_chan()) + c;
}
/** Channel c, for a read-only caller. */
static inline const tpp_link_channel *tpp_link_chan_c(const tpp_link *l, uint32_t c) {
    return (const tpp_link_channel *)(const void *)((const uint8_t *)l + tpp_link_off_chan()) + c;
}
/** Reassembly slot i (0 = channel 0, 1..rx_slots = the pool). */
static inline tpp_link_rx_slot *tpp_link_rxs(tpp_link *l, uint32_t i) {
    return (tpp_link_rx_slot *)(void *)((uint8_t *)l + tpp_link_off_rx(&l->kept)) + i;
}
/** Reassembly slot i, for a read-only caller. */
static inline const tpp_link_rx_slot *tpp_link_rxs_c(const tpp_link *l, uint32_t i) {
    return (const tpp_link_rx_slot *)(const void *)((const uint8_t *)l + tpp_link_off_rx(&l->kept)) + i;
}
/** Transmit slot i (0 = channel 0, 1..tx_slots = the pool). */
static inline tpp_link_tx_slot *tpp_link_txs(tpp_link *l, uint32_t i) {
    return (tpp_link_tx_slot *)(void *)((uint8_t *)l + tpp_link_off_tx(&l->kept)) + i;
}
/** Transmit slot i, for a read-only caller. */
static inline const tpp_link_tx_slot *tpp_link_txs_c(const tpp_link *l, uint32_t i) {
    return (const tpp_link_tx_slot *)(const void *)((const uint8_t *)l + tpp_link_off_tx(&l->kept)) + i;
}
/** Issued call i (0..max_calls-1). */
static inline tpp_link_call_out *tpp_link_out(tpp_link *l, uint32_t i) {
    return (tpp_link_call_out *)(void *)((uint8_t *)l + tpp_link_off_out(&l->kept)) + i;
}
/** Issued call i, for a read-only caller. */
static inline const tpp_link_call_out *tpp_link_out_c(const tpp_link *l, uint32_t i) {
    return (const tpp_link_call_out *)(const void *)((const uint8_t *)l + tpp_link_off_out(&l->kept)) + i;
}
/** Served call i (0..max_calls-1). */
static inline tpp_link_call_in *tpp_link_in(tpp_link *l, uint32_t i) {
    return (tpp_link_call_in *)(void *)((uint8_t *)l + tpp_link_off_in(&l->kept)) + i;
}
/** Served call i, for a read-only caller. */
static inline const tpp_link_call_in *tpp_link_in_c(const tpp_link *l, uint32_t i) {
    return (const tpp_link_call_in *)(const void *)((const uint8_t *)l + tpp_link_off_in(&l->kept)) + i;
}

/** Buffer of reassembly slot i: 64 bytes for slot 0, max_message bytes for the pool. */
static inline uint8_t *tpp_link_rx_buf(tpp_link *l, uint32_t i) {
    uint8_t *base = (uint8_t *)l + tpp_link_off_bufs(&l->kept);
    return i == 0u ? base : base + 2u * (uint32_t)TPP_LINK_CH0_BYTES + (i - 1u) * (uint32_t)l->kept.max_message;
}
/** Buffer of transmit slot i: 64 bytes for slot 0, max_message bytes for the pool. */
static inline uint8_t *tpp_link_tx_buf(tpp_link *l, uint32_t i) {
    uint8_t *base = (uint8_t *)l + tpp_link_off_bufs(&l->kept);
    return i == 0u ? base + (uint32_t)TPP_LINK_CH0_BYTES
                   : base + 2u * (uint32_t)TPP_LINK_CH0_BYTES + ((uint32_t)l->kept.rx_slots + i - 1u) * (uint32_t)l->kept.max_message;
}
/** The stream frame buffer (only when boundaries is false); its size is tpp_link_frame_cap. */
static inline uint8_t *tpp_link_frame_buf(tpp_link *l) {
    return (uint8_t *)l + tpp_link_off_bufs(&l->kept) + 2u * (uint32_t)TPP_LINK_CH0_BYTES +
           ((uint32_t)l->kept.rx_slots + (uint32_t)l->kept.tx_slots) * (uint32_t)l->kept.max_message;
}

/** True when both sides are RELIABLE: no progress ACKs, no fragment window, a retransmission repeats the message from offset 0 (spec.md section 6.1). */
static inline int tpp_link_both_reliable(const tpp_link *l) {
    return (l->kept.transport_flags & TPP_LINK_T_RELIABLE) != 0u && (l->session.flags2 & TPP_LINK_SF2_PEER_RELIABLE) != 0u;
}

/** The age in ms of a stored time t at wrapping time now (exact below 2^32 ms; tpp_link_time_set keeps every stored time from getting that old). */
static inline uint32_t tpp_link_time_age(uint32_t now, uint32_t t) {
    return (uint32_t)(now - t);
}
/** True when the stored time t is gap ms or more behind now, however long ago it was taken (tpp_link_time_set keeps it from wrapping). */
static inline int tpp_link_time_since(uint32_t now, uint32_t t, uint32_t gap) {
    return tpp_link_time_age(now, t) >= gap;
}
/** Makes every running timer due at time now. Used when the clock steps 2^31 ms or more in one entry point: a 32-bit timer that is overdue by that
 *  much (or whose step wrapped past 2^32) reads as not yet due, so each one is set to now, to run at this entry point. The running timers are the
 *  ones the modules report as deadlines: the HELLO repeat (state HELLO), the setup timeout (ESTABLISHED, not refused), the retransmission or BUSY
 *  timer (CF_TIMER), the reassembly timer (FILLING), the deadline of an issued call (ISSUED, WAITING) and of a served one (HANDLING). */
static inline void tpp_link_time_all_due(tpp_link *l, uint32_t now) {
    tpp_link_session *s = &l->session;
    uint32_t i;
    if (s->state == TPP_LINK_STATE_HELLO) {
        s->hello_timer = now;
    } else if (s->state == TPP_LINK_STATE_ESTABLISHED && (s->flags & TPP_LINK_SF_SETUP_REFUSED) == 0u) {
        s->setup_timer = now;
    }
    for (i = 0u; i < l->kept.channels; i++) {
        tpp_link_channel *c = tpp_link_chan(l, i);
        c->timer = (c->flags & TPP_LINK_CF_TIMER) != 0u ? now : c->timer;
    }
    for (i = 0u; i <= (uint32_t)l->kept.rx_slots; i++) {
        tpp_link_rx_slot *r = tpp_link_rxs(l, i);
        r->timer = r->state == TPP_LINK_RS_FILLING ? now : r->timer;
    }
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        tpp_link_call_out *o = tpp_link_out(l, i);
        tpp_link_call_in *e = tpp_link_in(l, i);
        o->deadline = (o->state == (uint8_t)TPP_LINK_CO_ISSUED || o->state == (uint8_t)TPP_LINK_CO_WAITING) ? now : o->deadline;
        e->deadline = e->state == (uint8_t)TPP_LINK_CI_HANDLING ? now : e->deadline;
    }
}
/** The clock: records now_ms (the caller's) as the current time of this entry point. A stored time (the last HELLO taken, the last frame taken)
 *  that is 2^31 ms or more old, or that the clock left behind by that much in one step, is moved to exactly 2^31 ms before now: it stays long past.
 *  After such a step every running timer counts as due (tpp_link_time_all_due): the one place of this rule. */
static inline void tpp_link_time_set(tpp_link *l, uint64_t now_ms) {
    tpp_link_session *s = &l->session;
    const uint64_t was = ((uint64_t)s->now_hi << 32) | s->now_lo;
    const uint32_t now = (uint32_t)(now_ms & 0xFFFFFFFFu);
    const uint32_t old = now - 0x80000000u; /* the age of a time that counts as long past is exactly 2^31 */
    const int jumped = now_ms >= was && now_ms - was >= 0x80000000u;
    s->now_lo = now;
    s->now_hi = (uint32_t)(now_ms >> 32);
    if (jumped) {
        tpp_link_time_all_due(l, now);
    }
    if (jumped || tpp_link_time_age(now, s->hello_last_taken) >= 0x80000000u) {
        s->hello_last_taken = old;
    }
    if (jumped || tpp_link_time_age(now, s->frame_taken) >= 0x80000000u) {
        s->frame_taken = old;
    }
}
/** The current time as the wrapping 32-bit milliseconds the timers use. */
static inline uint32_t tpp_link_now(const tpp_link *l) {
    return l->session.now_lo;
}
/** True when timer t is due at time now (both wrapping; a timer is less than 2^31 ms ahead). */
static inline int tpp_link_time_due(uint32_t now, uint32_t t) {
    return (uint32_t)(now - t) < 0x80000000u;
}
/** Converts a wrapping timer to the caller's 64-bit milliseconds, relative to the last recorded now. */
static inline uint64_t tpp_link_time_abs(const tpp_link *l, uint32_t t) {
    uint64_t now = ((uint64_t)l->session.now_hi << 32) | l->session.now_lo;
    return now + (uint32_t)(t - l->session.now_lo);
}

#endif /* TPP_LINK_CORE_LAYOUT_H_ */
