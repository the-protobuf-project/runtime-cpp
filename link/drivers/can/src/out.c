// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/src/out.c
 * The frames of the CAN driver to the port, and what the driver does when the port
 * refuses one (spec.md 4.8, "A frame that the port refuses").
 * @ingroup link_can */
#include <string.h>

#include "link/drivers/can/src/engine.h"
#include "tpp/link/codes.h"

/** The wait before a frame that the port refused for room is offered again. */
enum {
    kRetryMs = 1 /**< the wait, in ms */
};

/** The port refused the write of an FC (fc) or of a data frame with rc. @param st the
 * state of the driver @param now the time now, in ms @param rc the port's refusal
 * @param fc non-zero for an FC, 0 for a data frame */
static void refused(tpp_link_can_state *st, uint64_t now, int32_t rc, int fc) {
    const uint32_t unsupported = rc == TPP_LINK_E_UNSUPPORTED;
    if (rc ==
        TPP_LINK_E_WOULD_BLOCK) { /* no room in the queue: not a failure; the frame stays
                                     and N_As (N_Ar) goes on from the first offer */
        st->retry_at_ms = now + kRetryMs;
        if (!fc) {
            st->has_held = 1;
        }
    } else if (fc) { /* UNSUPPORTED counts N_Ar; IO nothing here (the state event of the
                        port takes the transport down) */
        st->ctr.n_ar += unsupported;
        tpp_isotp_rx_abort(&st->rx);
        st->fc_pending = st->fc_wait = 0;
        st->fc_at_ms = UINT64_MAX;
    } else {
        st->ctr.n_as += unsupported;
        tpp_isotp_tx_abort(&st->tx);
    }
}

void tpp_can_drv_out(tpp_link_can_state *st, uint64_t now) {
    tpp_can_frame f;
    tpp_isotp_frame d;
    int32_t rc;
    const int fc = st->fc_pending;
    st->retry_at_ms = UINT64_MAX;
    if (st->has_held && tpp_isotp_tx_idle(&st->tx)) {
        st->has_held =
            0; /* the transfer ended (N_As, a transport down) while the frame waited */
    }
    if (!st->up || st->inflight) {
        return;
    }
    if (fc) {
        if (!st->fc_wait) { /* N_Ar runs from the first offer */
            st->fc_wait = 1;
            st->fc_at_ms = now;
        }
    } else if (st->has_held) {
        d = st->held;
    } else if (!tpp_isotp_tx_next(&st->tx, now, &d)) { /* N_As runs from this call */
        return;
    }
    memset(&f, 0, sizeof f);
    f.id = st->tx_id;
    f.flags = st->flags;
    f.len = fc ? 3u : d.len;
    memcpy(f.data, fc ? st->fc : d.data, f.len);
    rc = tpp_can_write(st->port, &f, fc ? TPP_CAN_TAG_FC : TPP_CAN_TAG_DATA);
    if (rc == TPP_LINK_OK) {
        st->inflight = 1;
        if (fc) {
            st->fc_pending = 0;
        } else {
            st->has_held = 0;
        }
        return;
    }
    if (!fc) {
        st->held = d;
    }
    refused(st, now, rc, fc);
}
