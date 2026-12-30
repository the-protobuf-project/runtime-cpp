// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/memory/pair.c In-memory transport pair; see pair.h.
 * @ingroup link_memory */
#include "link/drivers/memory/pair.h"

#include <stddef.h>

/** send of one end: datagram units are limited by the mtu, stream chunks by the slot
 * size. @param user the end @param unit the bytes @param len their count @return
 * TPP_LINK_OK, or an error code of the queue or the end */
static int32_t pair_send(void *user, const uint8_t *unit, uint32_t len) {
    tpp_host_pair_end *e = (tpp_host_pair_end *)user;
    if (e == NULL || e->tx == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (e->closed != 0u) {
        return TPP_LINK_E_BAD_STATE;
    }
    uint32_t limit = (e->flags & TPP_LINK_T_BOUNDARIES) != 0u ? e->mtu : e->tx->unit_max;
    if (len > limit) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return tpp_host_queue_push(e->tx, unit, len);
}

/** receive of one end: a whole unit with boundaries, else any chunk of the stream.
 * @param user the end @param buf receives the bytes @param cap its bytes @param len
 * receives their count @return TPP_LINK_OK, or an error code of the queue or the end */
static int32_t pair_receive(void *user, uint8_t *buf, uint32_t cap, uint32_t *len) {
    tpp_host_pair_end *e = (tpp_host_pair_end *)user;
    if (e == NULL || e->rx == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (e->closed != 0u) {
        return TPP_LINK_E_BAD_STATE;
    }
    if ((e->flags & TPP_LINK_T_BOUNDARIES) != 0u) {
        return tpp_host_queue_pop_unit(e->rx, buf, cap, len);
    }
    return tpp_host_queue_pop_bytes(e->rx, buf, cap, len);
}

int32_t tpp_host_pair_init(tpp_host_pair *p, const tpp_host_pair_config *cfg) {
    if (p == NULL || cfg == NULL || cfg->mtu < 20u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    uint32_t unit_max = cfg->unit_max == 0u ? cfg->mtu : cfg->unit_max;
    if (unit_max < cfg->mtu) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    int32_t rc = tpp_host_queue_init(&p->q[0], cfg->mem_ab, cfg->mem_ab_len, unit_max);
    if (rc == TPP_LINK_OK) {
        rc = tpp_host_queue_init(&p->q[1], cfg->mem_ba, cfg->mem_ba_len, unit_max);
    }
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    for (uint32_t i = 0u; i < 2u; i++) {
        p->end[i].tx = &p->q[i];
        p->end[i].rx = &p->q[1u - i];
        p->end[i].mtu = cfg->mtu;
        p->end[i].flags = cfg->flags;
        p->end[i].closed = 0u;
    }
    return TPP_LINK_OK;
}

int32_t tpp_host_pair_set_facts(tpp_host_pair *p, uint32_t mtu, uint32_t flags) {
    if (p == NULL || mtu < 20u || mtu > p->q[0].unit_max) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    for (uint32_t i = 0u; i < 2u; i++) {
        p->end[i].mtu = mtu;
        p->end[i].flags = flags;
    }
    return TPP_LINK_OK;
}

int32_t tpp_host_pair_ops(tpp_host_pair *p, uint32_t end, tpp_link_transport_ops *out) {
    if (p == NULL || out == NULL || end > 1u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (p->end[end].closed != 0u) {
        return TPP_LINK_E_BAD_STATE;
    }
    out->struct_size = (uint32_t)sizeof(*out);
    out->abi_version = TPP_LINK_ABI_VERSION;
    out->user = &p->end[end];
    out->send = pair_send;
    out->receive = pair_receive;
    out->mtu = p->end[end].mtu;
    out->flags = p->end[end].flags;
    return TPP_LINK_OK;
}

void tpp_host_pair_close(tpp_host_pair *p, uint32_t end) {
    if (p != NULL && end <= 1u) {
        p->end[end].closed = 1u;
    }
}

uint32_t tpp_host_pair_queued(const tpp_host_pair *p, uint32_t end) {
    return (p == NULL || end > 1u) ? 0u : tpp_host_queue_count(p->end[end].rx);
}
