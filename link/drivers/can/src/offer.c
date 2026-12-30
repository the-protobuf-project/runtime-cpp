// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/src/offer.c
 * What Link asks of the CAN driver besides a pass: a unit to send, which the ISO-TP
 * sender takes between two passes, and the time the next pass is due.
 * @ingroup link_can */
#include <string.h>

#include "link/drivers/can/src/engine.h"
#include "tpp/link/codes.h"

int32_t tpp_can_drv_offer(tpp_link_can_state *st, const uint8_t *unit, uint32_t len) {
    tpp_can_drv_pass_inner(st);
    if (len == 0u || len > st->unit) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (!st->up) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (!tpp_isotp_tx_idle(&st->tx)) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    memcpy(st->txbuf, unit, len);
    const int32_t rc = tpp_isotp_tx_start(&st->tx, st->txbuf, len);
    tpp_can_drv_pass_inner(st);
    return rc;
}

uint64_t tpp_can_drv_due(const tpp_link_can_state *st) {
    uint64_t t = tpp_isotp_tx_due(&st->tx);
    if (st->recover_at_ms < t) {
        t = st->recover_at_ms;
    }
    if (st->retry_at_ms < t) {
        t = st->retry_at_ms;
    }
    if (st->fc_at_ms != UINT64_MAX && st->fc_at_ms + TPP_ISOTP_TIMEOUT_MS < t) {
        t = st->fc_at_ms + TPP_ISOTP_TIMEOUT_MS;
    }
    if (st->rx.t_ms != UINT64_MAX && st->rx.t_ms + TPP_ISOTP_TIMEOUT_MS < t) {
        t = st->rx.t_ms + TPP_ISOTP_TIMEOUT_MS;
    }
    return t;
}
