// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/src/tx.c
 * The sender of the ISO-TP engine (spec.md 4.8 Sender): an SF, or an FF and the CFs as
 * the receiver's FC allows, with N_As, N_Bs, STmin, BS and WFTmax.
 * @ingroup link_can */
#include <string.h>

#include "link/drivers/can/isotp_tx.h"
#include "tpp/link/codes.h"

/** The states of the sender. */
enum {
    kIdle = 0, /**< no unit is being sent */
    /// a frame is ready to go (the first, or a CF once the time is there)
    kReady = 1,
    kAtPort = 2, /**< the frame is with the port: N_As runs */
    kWaitFc = 3, /**< the FF or the last CF of a block is on the bus: N_Bs runs */
    kPause = 4   /**< between two CFs: STmin */
};

int32_t tpp_isotp_tx_init(tpp_isotp_tx *tx, int fd, uint32_t txdl,
                          tpp_isotp_counters *ctr) {
    tpp_isotp_split probe;
    static const uint8_t one = 0;
    if (tx == NULL || ctr == NULL ||
        tpp_isotp_split_begin(&probe, fd, txdl, &one, 1u) != TPP_LINK_OK) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(tx, 0, sizeof *tx);
    tx->ctr = ctr;
    tx->fd = fd ? 1u : 0u;
    tx->txdl = (uint8_t)txdl;
    tx->t_ms = tx->cf_at_ms = UINT64_MAX;
    return TPP_LINK_OK;
}

int tpp_isotp_tx_idle(const tpp_isotp_tx *tx) {
    return tx->state == kIdle;
}

void tpp_isotp_tx_abort(tpp_isotp_tx *tx) {
    tx->state = kIdle;
    tx->t_ms = UINT64_MAX;
    tx->sp.unit = NULL;
}

int32_t tpp_isotp_tx_start(tpp_isotp_tx *tx, const uint8_t *unit, uint32_t len) {
    if (tx->state != kIdle) {
        return TPP_LINK_E_BAD_STATE;
    }
    const int32_t rc = tpp_isotp_split_begin(&tx->sp, tx->fd, tx->txdl, unit, len);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    tx->state = kReady;
    tx->waits = tx->bs = tx->stmin = 0;
    tx->cfs_left_in_block = 0;
    tx->cf_at_ms = UINT64_MAX;
    return TPP_LINK_OK;
}

int tpp_isotp_tx_next(tpp_isotp_tx *tx, uint64_t now_ms, tpp_isotp_frame *f) {
    if (tx->state == kPause && now_ms >= tx->t_ms) {
        tx->state = kReady;
    }
    const int first = !tx->sp.started;
    if (tx->state != kReady || tpp_isotp_split_next(&tx->sp, f) != 1) {
        return 0;
    }
    tx->first = (uint8_t)first;
    tx->last = tx->sp.off >= tx->sp.len;
    tx->state = kAtPort;
    tx->t_ms = now_ms;
    return 1;
}

int tpp_isotp_tx_sent(tpp_isotp_tx *tx, uint64_t now_ms) {
    if (tx->state != kAtPort) {
        return 0;
    }
    if (tx->last) {
        tpp_isotp_tx_abort(tx);
        return 1;
    }
    if (!tx->first) {
        tx->cf_at_ms = now_ms;
    }
    if (tx->first ||
        (tx->bs != 0u &&
         --tx->cfs_left_in_block ==
             0u)) { /* after the FF, or the last CF of a block: the next FC decides */
        tx->first = 0;
        tx->state = kWaitFc;
        tx->t_ms = now_ms;
    } else {
        tx->state = kPause;
        tx->t_ms = now_ms + tx->stmin;
    }
    return 0;
}

tpp_isotp_fc_kind tpp_isotp_fc_step(uint8_t *waits, const uint8_t *d, uint32_t len,
                                    uint8_t *bs, uint8_t *st, tpp_isotp_counters *ctr) {
    const tpp_isotp_fc_kind k = tpp_isotp_fc_parse(d, len, bs, st);
    if (k == TPP_ISOTP_FC_BAD) {
        ctr->bad_frame++;
    } else if (k == TPP_ISOTP_FC_CTS) {
        *waits = 0;
    } else if (k == TPP_ISOTP_FC_WAIT && *waits < TPP_ISOTP_WFT_MAX) {
        (*waits)++;
    } else {
        ctr->fc_abort++; /* OVFLW, a flow status of 3 to 15, or the WAIT after WFTmax */
        return TPP_ISOTP_FC_ABORT;
    }
    return k;
}

void tpp_isotp_tx_fc(tpp_isotp_tx *tx, uint64_t now_ms, const uint8_t *d, uint32_t len) {
    uint8_t bs = 0, st = 0;
    if (tx->state != kWaitFc) {
        if (tpp_isotp_fc_parse(d, len, &bs, &st) == TPP_ISOTP_FC_BAD) {
            tx->ctr->bad_frame++;
        } else {
            tx->ctr->unexpected++;
        }
        return;
    }
    switch (tpp_isotp_fc_step(&tx->waits, d, len, &bs, &st, tx->ctr)) {
        case TPP_ISOTP_FC_CTS:
            tx->bs = bs;
            tx->stmin = st;
            tx->cfs_left_in_block = bs;
            tx->state = kReady;
            if (tx->cf_at_ms != UINT64_MAX &&
                now_ms < tx->cf_at_ms + st) { /* STmin holds across a block: from the last
                                                 CF, and at once when it has passed */
                tx->state = kPause;
                tx->t_ms = tx->cf_at_ms + st;
            }
            break;
        case TPP_ISOTP_FC_WAIT:
            tx->t_ms = now_ms;
            break;
        case TPP_ISOTP_FC_BAD:
            break;
        default:
            tpp_isotp_tx_abort(tx);
    }
}

int tpp_isotp_tx_tick(tpp_isotp_tx *tx, uint64_t now_ms) {
    if ((tx->state != kAtPort && tx->state != kWaitFc) ||
        now_ms - tx->t_ms < TPP_ISOTP_TIMEOUT_MS) {
        return 0;
    }
    if (tx->state == kAtPort) {
        tx->ctr->n_as++;
    } else {
        tx->ctr->n_bs++;
    }
    tpp_isotp_tx_abort(tx);
    return 1;
}

uint64_t tpp_isotp_tx_due(const tpp_isotp_tx *tx) {
    if (tx->state == kPause) {
        return tx->t_ms;
    }
    return tx->state == kAtPort || tx->state == kWaitFc ? tx->t_ms + TPP_ISOTP_TIMEOUT_MS
                                                        : UINT64_MAX;
}
