// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/layout.h
 * Where each array of the state block lives (see state.h), computed from the kept
 * configuration, and the clock helpers. Every offset is a multiple of the pointer size
 * (each array is rounded up to it, so that an odd channel count keeps the pointer-holding
 * tables aligned). Slot 0 of the rx and tx arrays is channel 0's; its buffer is 64 bytes.
 * @ingroup link_core */
#ifndef TPP_LINK_CORE_LAYOUT_H_
#define TPP_LINK_CORE_LAYOUT_H_

#include <stddef.h>
#include <stdint.h>

#include "tpp/link/core/state_size.h"

/** Offset of the channel array. @return the offset in bytes from the start of the state
 * block */
static inline uint32_t tpp_link_off_chan(void) {
    return TPP_LINK_PART(sizeof(struct tpp_link));
}
#ifdef __cplusplus
extern "C" {
#endif
/** Offset of the reassembly slot array (channels + 1 slots). Defined in layout.c (not
 * inline: expanded everywhere it was far larger than a call). @param k the kept
 * configuration @return the offset in bytes */
uint32_t tpp_link_off_rx(const tpp_link_kept *k);
/** Offset of the transmit slot array (tx_slots + 1 slots). @param k the kept
 * configuration @return the offset in bytes */
uint32_t tpp_link_off_tx(const tpp_link_kept *k);
/** Offset of the issued-call table. @param k the kept configuration @return the offset in
 * bytes */
uint32_t tpp_link_off_out(const tpp_link_kept *k);
/** Offset of the served-call table. @param k the kept configuration @return the offset in
 * bytes */
uint32_t tpp_link_off_in(const tpp_link_kept *k);
/** Offset of the buffer area: the two channel 0 buffers, the rx pool, the tx pool, then
 * the stream frame buffer. @param k the kept configuration @return the offset in bytes */
uint32_t tpp_link_off_bufs(const tpp_link_kept *k);

/** Reassembly slot i (0 = channel 0, 1..rx_slots = the pool). @param l the link @param i
 * the slot index @return the slot */
tpp_link_rx_slot *tpp_link_rxs(tpp_link *l, uint32_t i);
/** Reassembly slot i, for a read-only caller. @param l the link @param i the slot index
 * @return the slot */
const tpp_link_rx_slot *tpp_link_rxs_c(const tpp_link *l, uint32_t i);
/** Transmit slot i (0 = channel 0, 1..tx_slots = the pool). @param l the link @param i
 * the slot index @return the slot */
tpp_link_tx_slot *tpp_link_txs(tpp_link *l, uint32_t i);
/** Transmit slot i, for a read-only caller. @param l the link @param i the slot index
 * @return the slot */
const tpp_link_tx_slot *tpp_link_txs_c(const tpp_link *l, uint32_t i);
/** Issued call i (0..max_calls-1). @param l the link @param i the entry index @return the
 * entry */
tpp_link_call_out *tpp_link_out(tpp_link *l, uint32_t i);
/** Issued call i, for a read-only caller. @param l the link @param i the entry index
 * @return the entry */
const tpp_link_call_out *tpp_link_out_c(const tpp_link *l, uint32_t i);
/** Served call i (0..max_calls-1). @param l the link @param i the entry index @return the
 * entry */
tpp_link_call_in *tpp_link_in(tpp_link *l, uint32_t i);
/** Served call i, for a read-only caller. @param l the link @param i the entry index
 * @return the entry */
const tpp_link_call_in *tpp_link_in_c(const tpp_link *l, uint32_t i);
#ifdef __cplusplus
}
#endif

/** Channel c (0..channels-1). @param l the link @param c the channel @return the channel
 * state */
static inline tpp_link_channel *tpp_link_chan(tpp_link *l, uint32_t c) {
    return (tpp_link_channel *)(void *)((uint8_t *)l + tpp_link_off_chan()) +
           c; /* NOLINT(bugprone-casting-through-void): the offset is a multiple of the
                 alignment */
}
/** Channel c, for a read-only caller. @param l the link @param c the channel @return the
 * channel state */
static inline const tpp_link_channel *tpp_link_chan_c(const tpp_link *l, uint32_t c) {
    return (const tpp_link_channel *)(const void *)((const uint8_t *)l +
                                                    tpp_link_off_chan()) +
           c; /* NOLINT(bugprone-casting-through-void): as above */
}
/** Buffer of reassembly slot i: 64 bytes for slot 0, max_message bytes for the pool.
 * @param l the link @param i the slot index @return the buffer */
static inline uint8_t *tpp_link_rx_buf(tpp_link *l, uint32_t i) {
    uint8_t *base = (uint8_t *)l + tpp_link_off_bufs(&l->kept);
    return i == 0u ? base
                   : base + 2u * (size_t)TPP_LINK_CH0_BYTES +
                         (i - 1u) * (size_t)l->kept.max_message;
}
/** Buffer of transmit slot i: 64 bytes for slot 0, max_message bytes for the pool.
 * @param l the link @param i the slot index @return the buffer */
static inline uint8_t *tpp_link_tx_buf(tpp_link *l, uint32_t i) {
    uint8_t *base = (uint8_t *)l + tpp_link_off_bufs(&l->kept);
    return i == 0u
               ? base + (uint32_t)TPP_LINK_CH0_BYTES
               : base + 2u * (size_t)TPP_LINK_CH0_BYTES +
                     ((uint32_t)l->kept.rx_slots + i - 1u) * (size_t)l->kept.max_message;
}
/** The stream frame buffer (only when boundaries is false); its size is
 * tpp_link_frame_cap. @param l the link @return the buffer */
static inline uint8_t *tpp_link_frame_buf(tpp_link *l) {
    return (uint8_t *)l + tpp_link_off_bufs(&l->kept) + 2u * (size_t)TPP_LINK_CH0_BYTES +
           ((uint32_t)l->kept.rx_slots + (uint32_t)l->kept.tx_slots) *
               (size_t)l->kept.max_message;
}

/** True when both sides are RELIABLE (the HELLO bit: own transport reliable AND ordered,
 * kept so by tpp_link_cfg_check; the peer's bit as received): no progress ACKs, no
 * fragment window, a retransmission repeats the message from offset 0 (spec.md
 * section 6.1). @param l the link @return 1 when both are RELIABLE, else 0 */
static inline int tpp_link_both_reliable(const tpp_link *l) {
    return (l->kept.transport_flags & TPP_LINK_T_RELIABLE) != 0u &&
           (l->session.flags2 & TPP_LINK_SF2_PEER_RELIABLE) != 0u;
}

/** The age in ms of a stored time t at wrapping time now (exact below 2^32 ms;
 * tpp_link_time_set keeps every stored time from getting that old). @param now the
 * current time @param t the stored time @return the age in ms */
static inline uint32_t tpp_link_time_age(uint32_t now, uint32_t t) {
    return (uint32_t)(now - t);
}
/** True when the stored time t is gap ms or more behind now, however long ago it was
 * taken (tpp_link_time_set keeps it from wrapping). @param now the current time @param t
 * the stored time @param gap the gap in ms @return 1 when t is at least gap behind, else
 * 0 */
static inline int tpp_link_time_since(uint32_t now, uint32_t t, uint32_t gap) {
    return tpp_link_time_age(now, t) >= gap;
}
/** Makes every running timer due at time now. Used when the clock steps 2^31 ms or more
 * in one entry point: a 32-bit timer that is overdue by that much (or whose step wrapped
 * past 2^32) reads as not yet due, so each one is set to now, to run at this entry point.
 * The running timers are the ones the modules report as deadlines: the HELLO repeat
 * (state HELLO), the setup timeout (ESTABLISHED, not refused), the retransmission or BUSY
 *  timer (CF_TIMER), the reassembly timer (FILLING), the deadline of an issued call
 * (ISSUED, WAITING) and of a served one (HANDLING). @param l the link @param now the
 * current time */
static inline void tpp_link_time_all_due(tpp_link *l, uint32_t now) {
    tpp_link_session *s = &l->session;
    uint32_t i;
    if (s->state == TPP_LINK_STATE_HELLO) {
        s->hello_timer = now;
    } else if (s->state == TPP_LINK_STATE_ESTABLISHED &&
               (s->flags & TPP_LINK_SF_SETUP_REFUSED) == 0u) {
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
        o->deadline = (o->state == (uint8_t)TPP_LINK_CO_ISSUED ||
                       o->state == (uint8_t)TPP_LINK_CO_WAITING)
                          ? now
                          : o->deadline;
        e->deadline = e->state == (uint8_t)TPP_LINK_CI_HANDLING ? now : e->deadline;
    }
}
/** The clock: records at_ms (the caller's; the last time if it is smaller, spec.md
 * section 1) as the current time of this entry point. A stored time (the last HELLO
 * taken, the last frame taken) that is 2^31 ms or more old, or that the clock left behind
 * by that much in one step, is moved to exactly 2^31 ms before now: it stays long past.
 *  After such a step every running timer counts as due (tpp_link_time_all_due): the one
 * place of this rule. @param l the link @param at_ms the caller's time in ms */
static inline void tpp_link_time_set(tpp_link *l, uint64_t at_ms) {
    tpp_link_session *s = &l->session;
    const uint64_t was = ((uint64_t)s->now_hi << 32) | s->now_lo;
    const uint64_t now_ms =
        at_ms < was ? was : at_ms; /* the clock never goes back: a smaller time is the
                                      last one (spec.md section 1) */
    const uint32_t now = (uint32_t)(now_ms & 0xFFFFFFFFu);
    const uint32_t old =
        now -
        0x80000000u; /* the age of a time that counts as long past is exactly 2^31 */
    const int jumped = now_ms - was >= 0x80000000u;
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
/** The current time as the wrapping 32-bit milliseconds the timers use. @param l the link
 * @return the time in ms */
static inline uint32_t tpp_link_now(const tpp_link *l) {
    return l->session.now_lo;
}
/** True when timer t is due at time now (both wrapping; a timer is less than 2^31 ms
 * ahead). @param now the current time @param t the timer @return 1 when due, else 0 */
static inline int tpp_link_time_due(uint32_t now, uint32_t t) {
    return (uint32_t)(now - t) < 0x80000000u;
}
/** Converts a wrapping timer to the caller's 64-bit milliseconds, relative to the last
 * recorded now. @param l the link @param t the timer @return the time in the caller's
 * 64-bit ms */
static inline uint64_t tpp_link_time_abs(const tpp_link *l, uint32_t t) {
    const uint64_t now = ((uint64_t)l->session.now_hi << 32) | l->session.now_lo;
    return now + (uint32_t)(t - l->session.now_lo);
}

#endif /* TPP_LINK_CORE_LAYOUT_H_ */
