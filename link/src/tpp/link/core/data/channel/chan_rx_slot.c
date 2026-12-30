// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/channel/chan_rx_slot.c
 * Channel receive, part two: the reassembly slots of spec.md section 6.2: finding the
 * slot of a packet, taking one from the pool, freeing it, the reassembly timeout and its
 * deadline. A slot that is freed while its REQUEST is still only Reserved gives the
 * callee entry back.
 * @ingroup link_channel */
#include "tpp/link/core/data/call/calls_in.h"
#include "tpp/link/core/data/channel/chan_rx.h"
#include "tpp/link/core/data/channel/chan_rx_int.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"

int32_t tpp_link_chrx_find(const tpp_link *l, uint32_t channel, uint32_t ackreq,
                           uint32_t seq) {
    uint32_t key = (channel << 1) | (ackreq != 0u ? 1u : 0u);
    uint32_t i;
    for (i = 0u; i <= (uint32_t)l->kept.rx_slots; i++) {
        const tpp_link_rx_slot *s = tpp_link_rxs_c(l, i);
        if (s->state == TPP_LINK_RS_FILLING && s->channel_space == key && s->seq == seq) {
            return (int32_t)i;
        }
    }
    return TPP_LINK_E_NOT_FOUND;
}

int32_t tpp_link_chrx_alloc(const tpp_link *l, uint32_t channel) {
    uint32_t i;
    if (channel == 0u) { /* channel 0 has a slot of its own, outside the pool */
        return tpp_link_rxs_c(l, 0u)->state == TPP_LINK_RS_FREE ? 0
                                                                : TPP_LINK_E_NOT_FOUND;
    }
    for (i = 1u; i <= (uint32_t)l->kept.rx_slots; i++) {
        if (tpp_link_rxs_c(l, i)->state == TPP_LINK_RS_FREE) {
            return (int32_t)i;
        }
    }
    return TPP_LINK_E_NOT_FOUND;
}

void tpp_link_chrx_touch(const tpp_link *l, tpp_link_rx_slot *s) {
    uint32_t ms = l->kept.reassembly_timeout_ms != 0u
                      ? (uint32_t)l->kept.reassembly_timeout_ms
                      : (uint32_t)TPP_LINK_DEF_REASSEMBLY_MS;
    s->timer = tpp_link_now(l) + ms;
}

uint32_t tpp_link_chrx_entry(const tpp_link *l, uint32_t call_id) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const tpp_link_call_in *e = tpp_link_in_c(l, i);
        if (e->state == TPP_LINK_CI_RESERVED && e->call_id == call_id) {
            return i;
        }
    }
    return TPP_LINK_CHRX_NO_ENTRY;
}

void tpp_link_chrx_unreserve(tpp_link *l, const tpp_link_msg_head *h) {
    uint32_t e = h->kind == (uint8_t)TPP_LINK_KIND_REQUEST
                     ? tpp_link_chrx_entry(l, h->call_id)
                     : TPP_LINK_CHRX_NO_ENTRY;
    if (e != TPP_LINK_CHRX_NO_ENTRY) {
        (void)tpp_link_callee_release(l, e);
    }
}

int32_t tpp_link_chrx_free(tpp_link *l, uint32_t slot) {
    tpp_link_rx_slot *s;
    if (slot > (uint32_t)l->kept.rx_slots) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    s = tpp_link_rxs(l, slot);
    if (s->state == TPP_LINK_RS_FILLING && (s->channel_space >> 1) != 0u &&
        s->kind == (uint8_t)TPP_LINK_KIND_REQUEST && s->aux < l->kept.max_calls &&
        tpp_link_in_c(l, s->aux)->state == TPP_LINK_CI_RESERVED) {
        (void)tpp_link_callee_release(
            l, s->aux); /* the REQUEST was never delivered: its entry goes back */
    }
    memset(s, 0, sizeof *s);
    return TPP_LINK_OK;
}

int32_t tpp_link_chrx_expire(tpp_link *l) {
    uint32_t i;
    int32_t rc = TPP_LINK_E_NOT_FOUND;
    for (i = 0u; i <= (uint32_t)l->kept.rx_slots; i++) {
        const tpp_link_rx_slot *s = tpp_link_rxs_c(l, i);
        if (s->state == TPP_LINK_RS_FILLING &&
            tpp_link_time_due(tpp_link_now(l), s->timer)) {
            (void)tpp_link_chrx_free(l, i); /* silent; the seq is not consumed */
            rc = TPP_LINK_OK;
        }
    }
    return rc;
}

int32_t tpp_link_chrx_deadline(const tpp_link *l, uint32_t *when) {
    uint32_t i;
    int32_t rc = TPP_LINK_E_NOT_FOUND;
    for (i = 0u; i <= (uint32_t)l->kept.rx_slots; i++) {
        const tpp_link_rx_slot *s = tpp_link_rxs_c(l, i);
        if (s->state == TPP_LINK_RS_FILLING &&
            (rc != TPP_LINK_OK || (uint32_t)(*when - s->timer) - 1u < 0x7FFFFFFFu)) {
            *when = s->timer;
            rc = TPP_LINK_OK;
        }
    }
    return rc;
}
