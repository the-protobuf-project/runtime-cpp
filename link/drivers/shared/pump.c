// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/shared/pump.c One step of the application loop; see pump.h.
 * @ingroup link_shared */
#include "link/drivers/shared/pump.h"

#include <stddef.h>

int32_t tpp_host_pump_init(tpp_host_pump *p, const tpp_host_pump_config *cfg) {
    if (p == NULL || cfg == NULL || cfg->link == NULL || cfg->ops == NULL ||
        cfg->ops->send == NULL || cfg->ops->receive == NULL || cfg->tx_buf == NULL ||
        cfg->tx_cap == 0u || cfg->rx_buf == NULL || cfg->rx_cap == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    p->cfg = *cfg;
    p->ops = *cfg->ops;
    p->cfg.ops = &p->ops;
    if (p->cfg.budget == 0u) {
        p->cfg.budget = TPP_HOST_PUMP_DEFAULT_BUDGET;
    }
    p->held_len = 0u;
    p->stats = (tpp_host_pump_stats){0u, 0u, 0u, 0u, 0u, 0u};
    return TPP_LINK_OK;
}

/** Keep the first error. @param first the first error so far, TPP_LINK_OK for none
 * @param rc the code of the last call */
static void note(int32_t *first, int32_t rc) {
    if (rc < 0 && *first == TPP_LINK_OK) {
        *first = rc;
    }
}

/** Receive phase: every unit the transport has (up to the budget) goes to the link.
 * @param p the pump @param now_ms the time now, in ms @param first keeps the first error
 */
static void receive_all(tpp_host_pump *p, uint64_t now_ms, int32_t *first) {
    for (uint32_t i = 0u; i < p->cfg.budget; i++) {
        uint32_t n = 0u;
        int32_t rc = p->ops.receive(p->ops.user, p->cfg.rx_buf, p->cfg.rx_cap, &n);
        if (rc < 0) {
            note(first, rc);
            return;
        }
        if (n == 0u) {
            return;
        }
        if (n > p->cfg.rx_cap) {
            note(first, TPP_LINK_E_BAD_STATE);
            return;
        }
        p->stats.rx_units++;
        p->stats.rx_bytes += n;
        note(first, tpp_link_receive(p->cfg.link, p->cfg.rx_buf, n, now_ms));
    }
}

/** Offer tx_buf[0..len) to the transport. Returns 1 when the unit is gone (sent or
 * dropped), 0 when it was refused and is kept. @param p the pump @param len the unit's
 * bytes @param first keeps the first error @return 1 when the unit is gone, 0 when it is
 * kept */
static int offer(tpp_host_pump *p, uint32_t len, int32_t *first) {
    int32_t rc = p->ops.send(p->ops.user, p->cfg.tx_buf, len);
    if (rc == TPP_LINK_E_WOULD_BLOCK) {
        p->held_len = len;
        p->stats.tx_blocked++;
        return 0;
    }
    p->held_len = 0u;
    if (rc < 0) {
        p->stats.tx_failed++;
        note(first, rc);
    } else {
        p->stats.tx_units++;
        p->stats.tx_bytes += len;
    }
    return 1;
}

/** Send phase: the kept unit first, then units from poll_send until it gives none, the
 * transport is full or the budget ends. @param p the pump @param now_ms the time now, in
 * ms @param first keeps the first error */
static void send_all(tpp_host_pump *p, uint64_t now_ms, int32_t *first) {
    for (uint32_t i = 0u; i < p->cfg.budget; i++) {
        uint32_t len = p->held_len;
        if (len == 0u) {
            int32_t rc = tpp_link_poll_send(p->cfg.link, p->cfg.tx_buf, p->cfg.tx_cap,
                                            &len, now_ms);
            if (rc < 0) {
                note(first, rc);
                return;
            }
            if (len == 0u) {
                return;
            }
            if (len > p->cfg.tx_cap) {
                note(first, TPP_LINK_E_BAD_STATE);
                return;
            }
        }
        if (offer(p, len, first) == 0) {
            return;
        }
    }
}

int32_t tpp_host_pump_step(tpp_host_pump *p, uint64_t now_ms) {
    if (p == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    int32_t first = TPP_LINK_OK;
    receive_all(p, now_ms, &first);
    note(&first, tpp_link_tick(p->cfg.link, now_ms));
    send_all(p, now_ms, &first);
    return first;
}

uint32_t tpp_host_pump_held(const tpp_host_pump *p) {
    return p == NULL ? 0u : p->held_len;
}

void tpp_host_pump_stats_get(const tpp_host_pump *p, tpp_host_pump_stats *out) {
    if (p != NULL && out != NULL) {
        *out = p->stats;
    }
}
