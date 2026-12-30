// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/src/hand.c
 * The hand-over of the CAN driver (spec.md 4.8, Receiver): H slots of one unit each hold
 * the complete units that wait for Link, oldest first; a reception is assembled in the
 * next free slot, so a unit is never copied before Link takes it. The length of each slot
 * follows the slots in the caller's buffer. No allocation.
 * @ingroup link_can */
#include <string.h>

#include "link/drivers/can/src/engine.h"
#include "tpp/link/codes.h"

/** The slot number i (0 to H - 1). @param st the state of the driver @param i the slot's
 * number @return the slot */
static uint8_t *slot(const tpp_link_can_state *st, uint32_t i) {
    return st->rxbuf + (size_t)i * st->unit;
}

/** The place of the length of slot i, after the last slot. @param st the state of the
 * driver @param i the slot's number @return where its length is */
static uint8_t *len_at(const tpp_link_can_state *st, uint32_t i) {
    return st->rxbuf + (size_t)st->hand * st->unit + (size_t)4u * i;
}

int tpp_can_hand_room(const tpp_link_can_state *st) {
    return st->count < st->hand;
}

void tpp_can_hand_prepare(tpp_link_can_state *st) {
    if (!tpp_isotp_rx_busy(&st->rx) && tpp_can_hand_room(st)) {
        st->rx.buf = slot(st, (st->head + st->count) % st->hand);
    }
}

void tpp_can_hand_put(tpp_link_can_state *st, uint32_t len) {
    memcpy(len_at(st, (st->head + st->count) % st->hand), &len, sizeof len);
    st->count++;
    if (st->count >= st->hand) {
        st->fresh = 1; /* full: Link is given the chance to take it before the next frame
                          is looked at (tpp_can_drv_pass) */
    }
}

void tpp_can_hand_clear(tpp_link_can_state *st) {
    st->head = st->count = st->fresh = 0;
    st->rx.buf = st->rxbuf;
}

int32_t tpp_can_drv_take(tpp_link_can_state *st, uint8_t *buf, uint32_t cap,
                         uint32_t *len) {
    uint32_t n;
    if (st->count == 0u) {
        tpp_can_drv_pass_inner(
            st); /* a unit that waits is handed over first: a pass would look at the next
                    frame, and the room is not yet free */
    }
    *len = 0;
    if (st->count == 0u) {
        return TPP_LINK_OK;
    }
    memcpy(&n, len_at(st, st->head), sizeof n);
    if (cap < n) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    memcpy(buf, slot(st, st->head), n);
    *len = n;
    st->head = (st->head + 1u) % st->hand;
    st->count--;
    st->fresh = 0;
    return TPP_LINK_OK;
}
