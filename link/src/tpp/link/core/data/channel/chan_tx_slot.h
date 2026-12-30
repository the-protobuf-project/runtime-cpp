// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/channel/chan_tx_slot.h
 * The three static helpers of chan_tx.c, which alone includes this file: whether a
 * channel waits for a CANCEL, the free transmit slot of a channel, and a send that would
 * block. They stay static, so chan_tx.c compiles to the same object as when they were
 * written in it.
 * @ingroup link_channel */
#ifndef TPP_LINK_CORE_CHAN_TX_SLOT_H_
#define TPP_LINK_CORE_CHAN_TX_SLOT_H_

#include <stdint.h>

#include "tpp/link/core/api.h"
#include "tpp/link/core/data/stream/strm.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"

/** True when an issued call of channel was cancelled and has not got the final ACK of its
 * CANCEL, or a message built from a call entry waits for the position: sends of the
 * channel wait (spec.md 6.7, 7.7). @param l the link @param channel the channel @return 1
 * when sends of the channel wait, else 0 */
static int cancelling(const tpp_link *l, uint32_t channel) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const tpp_link_call_out *e = tpp_link_out_c(l, i);
        if (e->state == TPP_LINK_CO_CANCELLING && e->channel == channel) {
            return 1;
        }
    }
    return tpp_link_strm_waiting(l, channel);
}

/** The free transmit slot for a message of channel: slot 0 for channel 0, else the first
 * free of the pool; NOT_FOUND when none. @param l the link @param channel the channel of
 * the message @return the index of the slot, or NOT_FOUND */
static int32_t free_slot(const tpp_link *l, uint32_t channel) {
    uint32_t i;
    if (channel == 0u) {
        return tpp_link_txs_c(l, 0u)->state == TPP_LINK_TS_FREE ? 0
                                                                : TPP_LINK_E_NOT_FOUND;
    }
    for (i = 1u; i <= (uint32_t)l->kept.tx_slots; i++) {
        if (tpp_link_txs_c(l, i)->state == TPP_LINK_TS_FREE) {
            return (int32_t)i;
        }
    }
    return TPP_LINK_E_NOT_FOUND;
}

/** A send call that cannot go on now: counted, and the CAN_SEND flag is set (spec.md
 * section 6.7). @param l the link @return WOULD_BLOCK */
static int32_t would_block(tpp_link *l) {
    tpp_link_cnt_inc(l, TPP_LINK_C_WOULD_BLOCK);
    l->session.can_send = 1u;
    return TPP_LINK_E_WOULD_BLOCK;
}

#endif /* TPP_LINK_CORE_CHAN_TX_SLOT_H_ */
