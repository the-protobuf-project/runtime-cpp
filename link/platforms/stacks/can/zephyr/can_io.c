// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/zephyr/can_io.c
 * NOT RUN: the CAN port on a Zephyr CAN controller, its sending, its events and its wait:
 * tpp_can_write over can_send, tpp_can_next over the ring that the callbacks of can.c
 * fill, tpp_can_wait over the semaphore they give. Never compiled, as can.c.
 * @ingroup link_stacks */
#include <errno.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/can.h>
#include <zephyr/kernel.h>

#include "link/platforms/stacks/can/can.h"
#include "link/platforms/stacks/can/zephyr/state.h"
#include "tpp/link/codes.h"

int32_t tpp_can_write(tpp_can *c, const tpp_can_frame *f, uint32_t tag) {
    struct can_frame zf = {.id = f->id, .dlc = can_bytes_to_dlc(f->len)};
    (void)c;
    if ((f->flags & (TPP_CAN_F_FD | TPP_CAN_F_BRS)) != 0u && !tpp_zcan.fd) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    if (tpp_zcan.state == TPP_CAN_BUS_OFF || tpp_zcan.state == TPP_CAN_STOPPED) {
        return TPP_LINK_E_IO;
    }
    if (tpp_zcan.tx_busy) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    zf.flags = (uint8_t)(((f->flags & TPP_CAN_F_EXT) != 0u ? CAN_FRAME_IDE : 0u) |
                         ((f->flags & TPP_CAN_F_FD) != 0u ? CAN_FRAME_FDF : 0u) |
                         ((f->flags & TPP_CAN_F_BRS) != 0u ? CAN_FRAME_BRS : 0u));
    memcpy(zf.data, f->data, f->len);
    tpp_zcan.tx_tag = tag;
    tpp_zcan.tx_busy = 1;
    const int rc = can_send(tpp_zcan.dev, &zf, K_NO_WAIT, on_tx, NULL);
    if (rc != 0) {
        tpp_zcan.tx_busy = 0;
    }
    return rc == 0 ? TPP_LINK_OK
                   : (rc == -EAGAIN || rc == -ENOMEM ? TPP_LINK_E_WOULD_BLOCK
                                                     : TPP_LINK_E_IO);
}

int32_t tpp_can_next(tpp_can *c, tpp_can_event *ev) {
    int32_t got = 0;
    (void)c;
    k_spinlock_key_t k = k_spin_lock(&tpp_zcan.lock);
    if (tpp_zcan.dropped != 0u) { /* nothing is lost without a word */
        memset(ev, 0, sizeof *ev);
        ev->kind = TPP_CAN_EV_OVERRUN;
        ev->count = tpp_zcan.dropped;
        tpp_zcan.dropped = 0;
        got = 1;
    } else if (tpp_zcan.tail != tpp_zcan.head) {
        *ev = tpp_zcan.ring[tpp_zcan.tail % TPP_ZCAN_RING];
        tpp_zcan.tail++;
        got = 1;
    }
    k_spin_unlock(&tpp_zcan.lock, k);
    return got;
}

int32_t tpp_can_abort(tpp_can *c) {
    (void)c;
    /* Zephyr has no call that drops one queued frame: stop and start is the nearest, and
     * its effect on a queued frame is for a board to show. */
    if (!tpp_zcan.tx_busy) {
        return 0;
    }
    if (can_stop(tpp_zcan.dev) == 0) {
        (void)can_start(tpp_zcan.dev);
    }
    tpp_zcan.tx_busy = 0;
    const tpp_can_event e = {.kind = TPP_CAN_EV_SENT, .tag = tpp_zcan.tx_tag, .ok = 0};
    tpp_zcan_push(&e);
    return 1;
}

int32_t tpp_can_recover(tpp_can *c) {
    (void)c;
    if (tpp_zcan.state != TPP_CAN_BUS_OFF) {
        return TPP_LINK_E_BAD_STATE;
    }
    return can_recover(tpp_zcan.dev, K_NO_WAIT) == 0 ? TPP_LINK_OK : TPP_LINK_E_IO;
}

int32_t tpp_can_wait(tpp_can *c, uint64_t until_ms) {
    const uint64_t now = tpp_can_now_ms(c);
    if (tpp_zcan.tail != tpp_zcan.head || until_ms <= now) {
        return TPP_LINK_OK;
    }
    (void)k_sem_take(&tpp_zcan.signal, until_ms == UINT64_MAX
                                           ? K_FOREVER
                                           : K_MSEC((int64_t)(until_ms - now)));
    return TPP_LINK_OK;
}

uint32_t tpp_can_caps(const tpp_can *c) {
    (void)c;
    return tpp_zcan.fd ? TPP_CAN_CAP_FD
                       : 0u; /* no FIFO guarantee, no automatic recovery
                                (CONFIG_CAN_AUTO_BUS_OFF_RECOVERY would be) */
}

uint64_t tpp_can_now_ms(const tpp_can *c) {
    (void)c;
    return (uint64_t)k_uptime_get();
}
