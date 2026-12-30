// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/layout.c
 * The array offsets and the slot-array accessors of layout.h. They are ordinary
 * functions, not static inline ones: expanded at every use, the chain of multiplications
 * and roundings of the offsets cost far more code than the call. The arithmetic is the
 * same as the inline form had.
 * @ingroup link_core */
#include "tpp/link/core/layout.h"

#include <stdint.h>

#include "tpp/link/core/state.h"

uint32_t tpp_link_off_rx(const tpp_link_kept *k) {
    return tpp_link_off_chan() +
           TPP_LINK_PART((uint32_t)k->channels * TPP_LINK_SIZE(tpp_link_channel));
}

uint32_t tpp_link_off_tx(const tpp_link_kept *k) {
    return tpp_link_off_rx(k) +
           TPP_LINK_PART(((uint32_t)k->rx_slots + 1u) * TPP_LINK_SIZE(tpp_link_rx_slot));
}

uint32_t tpp_link_off_out(const tpp_link_kept *k) {
    return tpp_link_off_tx(k) +
           TPP_LINK_PART(((uint32_t)k->tx_slots + 1u) * TPP_LINK_SIZE(tpp_link_tx_slot));
}

uint32_t tpp_link_off_in(const tpp_link_kept *k) {
    return tpp_link_off_out(k) +
           TPP_LINK_PART((uint32_t)k->max_calls * TPP_LINK_SIZE(tpp_link_call_out));
}

uint32_t tpp_link_off_bufs(const tpp_link_kept *k) {
    return tpp_link_off_in(k) +
           TPP_LINK_PART((uint32_t)k->max_calls * TPP_LINK_SIZE(tpp_link_call_in));
}

tpp_link_rx_slot *tpp_link_rxs(tpp_link *l, uint32_t i) {
    return (tpp_link_rx_slot *)(void *)((uint8_t *)l + tpp_link_off_rx(&l->kept)) + i;
}

const tpp_link_rx_slot *tpp_link_rxs_c(const tpp_link *l, uint32_t i) {
    return (const tpp_link_rx_slot *)(const void *)((const uint8_t *)l +
                                                    tpp_link_off_rx(&l->kept)) +
           i;
}

tpp_link_tx_slot *tpp_link_txs(tpp_link *l, uint32_t i) {
    return (tpp_link_tx_slot *)(void *)((uint8_t *)l + tpp_link_off_tx(&l->kept)) + i;
}

const tpp_link_tx_slot *tpp_link_txs_c(const tpp_link *l, uint32_t i) {
    return (const tpp_link_tx_slot *)(const void *)((const uint8_t *)l +
                                                    tpp_link_off_tx(&l->kept)) +
           i;
}

tpp_link_call_out *tpp_link_out(tpp_link *l, uint32_t i) {
    return (tpp_link_call_out *)(void *)((uint8_t *)l + tpp_link_off_out(&l->kept)) + i;
}

const tpp_link_call_out *tpp_link_out_c(const tpp_link *l, uint32_t i) {
    return (const tpp_link_call_out *)(const void *)((const uint8_t *)l +
                                                     tpp_link_off_out(&l->kept)) +
           i;
}

tpp_link_call_in *tpp_link_in(tpp_link *l, uint32_t i) {
    return (tpp_link_call_in *)(void *)((uint8_t *)l + tpp_link_off_in(&l->kept)) + i;
}

const tpp_link_call_in *tpp_link_in_c(const tpp_link *l, uint32_t i) {
    return (const tpp_link_call_in *)(const void *)((const uint8_t *)l +
                                                    tpp_link_off_in(&l->kept)) +
           i;
}
