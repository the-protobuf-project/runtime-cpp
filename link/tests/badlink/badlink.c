// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/badlink.c The bad link: init, ops, advance; see badlink.h.
 * @ingroup link_tests */
#include <string.h>

#include "link/tests/badlink/impl.h"

/* Hand every due stored unit to the inner send, in order; stop at the first WOULD_BLOCK.
 * Returns the first hard error. */
static int32_t drain(tpp_host_bad *b) {
    int32_t first = TPP_LINK_OK;
    for (uint32_t i = 0u; i < b->cfg.slot_count; i++) {
        uint32_t idx = tpp_host_bad_pick_due(b);
        if (idx == TPP_HOST_BAD_NONE) {
            break;
        }
        int32_t rc = b->cfg.inner.send(b->cfg.inner.user, tpp_host_bad_slot_data(b, idx),
                                       b->cfg.slots[idx].len);
        if (rc == TPP_LINK_E_WOULD_BLOCK) {
            break;
        }
        if (rc < 0) {
            b->counters.send_errors++;
            first = first == TPP_LINK_OK ? rc : first;
        } else {
            b->counters.out++;
        }
        tpp_host_bad_free(b, idx);
    }
    return first;
}

/* The spoiled send: take the unit into a free slot, apply its fates, hand over what is
 * due. */
static int32_t bad_send(void *user, const uint8_t *unit, uint32_t len) {
    tpp_host_bad *b = (tpp_host_bad *)user;
    if (b == NULL || unit == NULL || len == 0u || len > b->cfg.unit_max) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    uint32_t idx = tpp_host_bad_free_slot(b);
    if (idx == TPP_HOST_BAD_NONE) {
        (void)drain(b);
        idx = tpp_host_bad_free_slot(b);
    }
    if (idx == TPP_HOST_BAD_NONE) {
        b->counters.refused++;
        return TPP_LINK_E_WOULD_BLOCK;
    }
    memcpy(tpp_host_bad_slot_data(b, idx), unit, len);
    tpp_host_bad_ingest(b, idx, len);
    (void)drain(b);
    return TPP_LINK_OK;
}

/* The spoiled receive: pull units from the inner transport while slots are free, then
 * give the next due one. */
static int32_t bad_receive(void *user, uint8_t *buf, uint32_t cap, uint32_t *len) {
    tpp_host_bad *b = (tpp_host_bad *)user;
    if (b == NULL || len == NULL || buf == NULL || cap == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *len = 0u;
    int32_t pull_error = TPP_LINK_OK;
    for (uint32_t i = 0u; i < b->cfg.slot_count; i++) {
        uint32_t idx = tpp_host_bad_free_slot(b);
        uint32_t n = 0u;
        if (idx == TPP_HOST_BAD_NONE) {
            break;
        }
        pull_error = b->cfg.inner.receive(
            b->cfg.inner.user, tpp_host_bad_slot_data(b, idx), b->cfg.unit_max, &n);
        if (pull_error != TPP_LINK_OK || n == 0u) {
            break;
        }
        if (n > b->cfg.unit_max) {
            pull_error = TPP_LINK_E_BAD_STATE;
            break;
        }
        tpp_host_bad_ingest(b, idx, n);
    }
    uint32_t idx = tpp_host_bad_pick_due(b);
    if (idx == TPP_HOST_BAD_NONE) {
        return pull_error;
    }
    uint32_t n = b->cfg.slots[idx].len;
    if (n > cap) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    memcpy(buf, tpp_host_bad_slot_data(b, idx), n);
    tpp_host_bad_free(b, idx);
    b->counters.out++;
    *len = n;
    return TPP_LINK_OK;
}

/* The direction that is not spoiled goes straight to the inner transport. */
static int32_t pass_send(void *user, const uint8_t *unit, uint32_t len) {
    tpp_host_bad *b = (tpp_host_bad *)user;
    return b == NULL ? TPP_LINK_E_INVALID_ARGUMENT
                     : b->cfg.inner.send(b->cfg.inner.user, unit, len);
}

/** Transport receive: passes through to the inner transport, untouched. */
static int32_t pass_receive(void *user, uint8_t *buf, uint32_t cap, uint32_t *len) {
    tpp_host_bad *b = (tpp_host_bad *)user;
    return b == NULL ? TPP_LINK_E_INVALID_ARGUMENT
                     : b->cfg.inner.receive(b->cfg.inner.user, buf, cap, len);
}

/// Checks the configuration (rates at most 1000, data room for every slot) and starts
/// with every slot free; TPP_LINK_E_INVALID_ARGUMENT or TPP_LINK_E_BUFFER_TOO_SMALL
/// otherwise.
int32_t tpp_host_bad_init(tpp_host_bad *b, const tpp_host_bad_config *cfg) {
    if (b == NULL || cfg == NULL || cfg->inner.send == NULL ||
        cfg->inner.receive == NULL || cfg->direction > 1u || cfg->slots == NULL ||
        cfg->slot_count == 0u || cfg->data == NULL || cfg->unit_max == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const tpp_host_bad_rates *r = &cfg->rates;
    if (r->drop > 1000u || r->repeat > 1000u || r->reorder > 1000u || r->delay > 1000u ||
        r->corrupt > 1000u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if ((uint64_t)cfg->slot_count * cfg->unit_max > cfg->data_len) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    memset(b, 0, sizeof *b);
    b->cfg = *cfg;
    b->rng = cfg->seed;
    b->held = TPP_HOST_BAD_NONE;
    for (uint32_t i = 0u; i < cfg->slot_count; i++) {
        memset(&cfg->slots[i], 0, sizeof cfg->slots[i]);
    }
    return TPP_LINK_OK;
}

/// Fills out with the transport operations: the bad side on the configured direction, a
/// plain pass on the other.
int32_t tpp_host_bad_ops(tpp_host_bad *b, tpp_link_transport_ops *out) {
    if (b == NULL || out == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    int send_side = b->cfg.direction == TPP_HOST_BAD_SEND;
    out->struct_size = (uint32_t)sizeof(*out);
    out->abi_version = TPP_LINK_ABI_VERSION;
    out->user = b;
    out->send = send_side ? bad_send : pass_send;
    out->receive = send_side ? pass_receive : bad_receive;
    out->mtu = b->cfg.inner.mtu;
    out->flags = b->cfg.inner.flags;
    return TPP_LINK_OK;
}

/// Moves the clock forward (never back) and, on the send side, sends what is due.
int32_t tpp_host_bad_advance(tpp_host_bad *b, uint64_t now_ms) {
    if (b == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (now_ms > b->now_ms) {
        b->now_ms = now_ms;
    }
    return b->cfg.direction == TPP_HOST_BAD_SEND ? drain(b) : TPP_LINK_OK;
}

/// Copies the counters into out (nothing when either is null).
void tpp_host_bad_stats(const tpp_host_bad *b, tpp_host_bad_counters *out) {
    if (b != NULL && out != NULL) {
        *out = b->counters;
    }
}
