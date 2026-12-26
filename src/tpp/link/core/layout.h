/**
 * @file layout.h
 * Where each array of the state block lives (see state.h), computed from the kept configuration, and the clock helpers.
 * Every offset is a multiple of the pointer size. Slot 0 of the rx and tx arrays is channel 0's; its buffer is 64 bytes.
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
    return tpp_link_off_chan() + (uint32_t)k->channels * TPP_LINK_SIZE(tpp_link_channel);
}
/** Offset of the transmit slot array (tx_slots + 1 slots). */
static inline uint32_t tpp_link_off_tx(const tpp_link_kept *k) {
    return tpp_link_off_rx(k) + ((uint32_t)k->rx_slots + 1u) * TPP_LINK_SIZE(tpp_link_rx_slot);
}
/** Offset of the issued-call table. */
static inline uint32_t tpp_link_off_out(const tpp_link_kept *k) {
    return tpp_link_off_tx(k) + ((uint32_t)k->tx_slots + 1u) * TPP_LINK_SIZE(tpp_link_tx_slot);
}
/** Offset of the served-call table. */
static inline uint32_t tpp_link_off_in(const tpp_link_kept *k) {
    return tpp_link_off_out(k) + (uint32_t)k->max_calls * TPP_LINK_SIZE(tpp_link_call_out);
}
/** Offset of the buffer area: the two channel 0 buffers, the rx pool, the tx pool, then the stream frame buffer. */
static inline uint32_t tpp_link_off_bufs(const tpp_link_kept *k) {
    return tpp_link_off_in(k) + (uint32_t)k->max_calls * TPP_LINK_SIZE(tpp_link_call_in);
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

/** The clock: records now_ms (the caller's) as the current time of this entry point. */
static inline void tpp_link_time_set(tpp_link *l, uint64_t now_ms) {
    l->session.now_lo = (uint32_t)(now_ms & 0xFFFFFFFFu);
    l->session.now_hi = (uint32_t)(now_ms >> 32);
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
