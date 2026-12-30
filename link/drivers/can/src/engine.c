// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/can/src/engine.c
 * The pass of the CAN driver: the port's events into the ISO-TP engine, the timers, the frames to the port, the transport up and down, the recovery from bus-off.
 * @ingroup link_can */
#include <string.h>

#include "link/drivers/can/src/engine.h"
#include "tpp/link/codes.h"

/** The times and counts of the pass. */
enum {
    kRecoverMinMs = 1000,   ///< the first wait before a recovery from bus-off, in ms
    kRecoverMaxMs = 60000,  ///< the longest wait before a recovery, in ms: the wait doubles up to it while no peer is seen
    kLooks = 2              ///< the passes of the events hook that wait for Link to take a unit that filled the hand-over
};

int32_t tpp_can_drv_init(tpp_link_can_state *st, const tpp_link_can_options *o) {
    const int fd = (o->flags & TPP_CAN_F_FD) != 0u;
    const uint32_t txdl = o->txdl != 0u ? o->txdl : (fd ? 64u : 8u);
    int32_t rc;
    st->unit = o->unit != 0u ? o->unit : TPP_LINK_CAN_DEFAULT_UNIT;
    st->hand = o->hand_over != 0u ? o->hand_over : 1u;
    st->txbuf = o->buffer;
    st->rxbuf = o->buffer + st->unit;
    rc = tpp_isotp_tx_init(&st->tx, fd, txdl, &st->ctr);
    if (rc == TPP_LINK_OK) {
        rc = tpp_isotp_rx_init(&st->rx, st->rxbuf, st->unit, st->unit - 4u, (uint8_t)o->bs, (uint8_t)o->stmin, &st->ctr);
    }
    st->port = o->port;
    st->tx_id = o->tx_id;
    st->rx_id = o->rx_id;
    st->flags = (uint8_t)o->flags;
    st->up = st->up_event = 1;
    st->fc_at_ms = st->recover_at_ms = st->retry_at_ms = UINT64_MAX;
    st->backoff_ms = kRecoverMinMs;
    return rc;
}

/** The transport goes down: everything of the unit under way is dropped, the port is told to abort its queue (spec.md 4.8). @param st the state of the driver */
static void go_down(tpp_link_can_state *st) {
    tpp_isotp_tx_abort(&st->tx);
    tpp_isotp_rx_abort(&st->rx);
    tpp_can_hand_clear(st);
    st->fc_pending = st->fc_wait = st->has_held = 0;
    st->fc_at_ms = UINT64_MAX;
    (void)tpp_can_abort(st->port);
    if (st->up) {
        st->up = 0;
        st->down_event = (uint8_t)(st->up_event ? 0 : 1); /* an UP not yet reported is cancelled */
        st->up_event = 0;
    }
}

/** The bus state changed: bus-off or stopped takes the link down (and starts a recovery when the controller does not recover by itself); active again brings it back up. @param st the state of the driver @param now the time now, in ms @param state the new bus state (TPP_CAN_BUS_*) */
static void on_state(tpp_link_can_state *st, uint64_t now, uint8_t state) {
    if (state == TPP_CAN_BUS_OFF || state == TPP_CAN_STOPPED) {
        st->ctr.bus_off += state == TPP_CAN_BUS_OFF;
        st->bus_off = state == TPP_CAN_BUS_OFF;
        go_down(st);
        if (state == TPP_CAN_BUS_OFF && (tpp_can_caps(st->port) & TPP_CAN_CAP_AUTO_RECOVER) == 0u) {
            st->recover_at_ms = now + st->backoff_ms;
            if (!st->peer_seen) {
                st->backoff_ms = st->backoff_ms * 2u > kRecoverMaxMs ? kRecoverMaxMs : st->backoff_ms * 2u;
            }
            st->peer_seen = 0;
        }
        return;
    }
    if (state == TPP_CAN_ERROR_PASSIVE) {
        st->ctr.passive++;
    }
    st->passive = state == TPP_CAN_ERROR_PASSIVE;
    if (!st->up) { /* back from bus-off or stopped: a new transport up (a new session) */
        st->up = 1;
        st->bus_off = 0;
        st->recover_at_ms = UINT64_MAX;
        st->up_event = 1; /* a DOWN not yet reported goes first (the hook says DOWN before UP) */
    }
}

/** A frame of the port: only the peer's identifier in this link's format is the engine's (an FD frame on a classic link is counted and ignored). @param st the state of the driver @param now the time now, in ms @param f the frame */
static void on_frame(tpp_link_can_state *st, uint64_t now, const tpp_can_frame *f) {
    tpp_isotp_rx_out out;
    if (!st->up || f->id != st->rx_id || (f->flags & TPP_CAN_F_EXT) != (st->flags & TPP_CAN_F_EXT)) {
        return;
    }
    st->peer_seen = 1;
    st->backoff_ms = kRecoverMinMs;
    if ((f->flags & TPP_CAN_F_FD) != (st->flags & TPP_CAN_F_FD)) {
        st->ctr.bad_frame++;
        return;
    }
    if (f->len != 0u && (f->data[0] >> 4) == 3u) { /* an FC is for the transfer */
        tpp_isotp_tx_fc(&st->tx, now, f->data, f->len);
        return;
    }
    tpp_can_hand_prepare(st);
    tpp_isotp_rx_frame(&st->rx, now, f->data, f->len, tpp_can_hand_room(st), &out);
    if (out.has_fc) {
        memcpy(st->fc, out.fc, 3);
        st->fc_pending = 1;
    }
    if (out.unit != NULL) {
        tpp_can_hand_put(st, out.unit_len);
    }
}

/** A frame was sent or failed: frees the controller for the next one, and tells the ISO-TP sender or receiver whose frame it was. @param st the state of the driver @param now the time now, in ms @param e the SENT event */
static void on_sent(tpp_link_can_state *st, uint64_t now, const tpp_can_event *e) {
    st->inflight = 0;
    if (e->tag == TPP_CAN_TAG_FC) {
        st->fc_wait = 0;
        st->fc_at_ms = UINT64_MAX;
        if (e->ok && st->up) {
            tpp_isotp_rx_fc_sent(&st->rx, now);
        }
    } else if (e->ok && st->up) {
        (void)tpp_isotp_tx_sent(&st->tx, now);
    }
}

/** Runs the ISO-TP timers at now: an expired sender or receiver aborts, and a flow control that was never sent (N_Ar) is counted. @param st the state of the driver @param now the time now, in ms */
static void timers(tpp_link_can_state *st, uint64_t now) {
    int expired = tpp_isotp_tx_tick(&st->tx, now);
    expired |= tpp_isotp_rx_tick(&st->rx, now);
    if (st->fc_wait && st->fc_at_ms != UINT64_MAX && now - st->fc_at_ms >= TPP_ISOTP_TIMEOUT_MS) { /* N_Ar */
        st->ctr.n_ar++;
        tpp_isotp_rx_abort(&st->rx);
        st->fc_wait = st->fc_pending = 0; /* a pending FC is dropped when N_Ar expires */
        st->fc_at_ms = UINT64_MAX;
        expired = 1;
    }
    if (expired) {
        (void)tpp_can_abort(st->port); /* a frame still in the port may go out: the trailer makes it harmless */
    }
    if (!st->up && st->bus_off && st->recover_at_ms != UINT64_MAX && now >= st->recover_at_ms) {
        st->recover_at_ms = UINT64_MAX;
        (void)tpp_can_recover(st->port);
    }
}

/**
 * What a pass does: the events of the port, the timers and the next frame. A unit that filled the hand-over (fresh) is waited for: no frame is looked at until Link has taken
 * it (tpp_can_drv_take), so that the next first frame finds the room (spec.md 4.8, Receiver: where Link takes each unit before the binding handles the next frame, H is 1).
 * look is 1 for the pass of the events hook (the step's own looks): it waits for kLooks passes only, the two of a step (events, pump, events), and then gives up, so that a
 * Link that does not take is answered as the room says (an FF with OVFLW). The passes inside offer and take do not count and never read while a unit waits. @param st the state of the driver @param look 1 for the pass of the events hook, 0 for one inside offer and take
 */
static void pass(tpp_link_can_state *st, int look) {
    const uint64_t now = tpp_can_now_ms(st->port);
    tpp_can_event e;
    int hold = st->fresh != 0u;
    if (hold && look) {
        if (st->fresh > kLooks) {
            st->fresh = 0u;
        } else {
            st->fresh++;
        }
        hold = st->fresh != 0u;
    }
    while (!hold && tpp_can_next(st->port, &e) == 1) {
        if (e.kind == TPP_CAN_EV_FRAME) {
            on_frame(st, now, &e.frame);
        } else if (e.kind == TPP_CAN_EV_SENT) {
            on_sent(st, now, &e);
        } else if (e.kind == TPP_CAN_EV_STATE) {
            on_state(st, now, e.state);
        } else if (e.kind == TPP_CAN_EV_OVERRUN) {
            st->ctr.rx_overrun += e.count != 0u ? e.count : 1u;
        }
        if (st->fresh == 1u) {
            break; /* a unit just filled the hand-over: Link takes it before the next frame is looked at */
        }
    }
    timers(st, now);
    tpp_can_drv_out(st, now);
}

void tpp_can_drv_pass(tpp_link_can_state *st) {
    pass(st, 1);
}

void tpp_can_drv_pass_inner(tpp_link_can_state *st) {
    pass(st, 0);
}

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
