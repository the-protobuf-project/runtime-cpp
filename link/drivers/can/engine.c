/**
 * @file engine.c
 * The pass of the CAN driver: the port's events into the ISO-TP engine, the timers, the frames to the port, the transport up and down, the recovery from bus-off.
 */
#include <string.h>

#include "link/drivers/can/engine.h"
#include "tpp/link/codes.h"

enum { kTagData = 1, kTagFc = 2, kRecoverMinMs = 1000, kRecoverMaxMs = 60000 };

int32_t tpp_can_drv_init(tpp_link_can_state *st, const tpp_link_can_options *o) {
    const int fd = (o->flags & TPP_CAN_F_FD) != 0u;
    const uint32_t txdl = o->txdl != 0u ? o->txdl : (fd ? 64u : 8u);
    int32_t rc;
    st->unit = o->unit != 0u ? o->unit : TPP_LINK_CAN_DEFAULT_UNIT;
    st->txbuf = o->buffer;
    st->rxbuf = o->buffer + st->unit;
    rc = tpp_isotp_tx_init(&st->tx, fd, txdl, &st->ctr);
    if (rc == TPP_LINK_OK) rc = tpp_isotp_rx_init(&st->rx, st->rxbuf, st->unit, st->unit - 4u, (uint8_t)o->bs, (uint8_t)o->stmin, &st->ctr);
    st->port = o->port;
    st->tx_id = o->tx_id;
    st->rx_id = o->rx_id;
    st->flags = (uint8_t)o->flags;
    st->up = st->up_event = 1;
    st->fc_at_ms = st->recover_at_ms = UINT64_MAX;
    st->backoff_ms = kRecoverMinMs;
    return rc;
}

/** The transport goes down: everything of the unit under way is dropped, the port is told to abort its queue (spec.md 4.8). */
static void go_down(tpp_link_can_state *st) {
    tpp_isotp_tx_abort(&st->tx);
    tpp_isotp_rx_abort(&st->rx);
    st->pend_len = 0;
    st->fc_pending = 0;
    st->fc_at_ms = UINT64_MAX;
    (void)tpp_can_abort(st->port);
    if (st->up) {
        st->up = 0;
        st->down_event = st->up_event ? 0u : 1u;  /* an UP not yet reported is cancelled */
        st->up_event = 0;
    }
}

static void on_state(tpp_link_can_state *st, uint64_t now, uint8_t state) {
    if (state == TPP_CAN_BUS_OFF || state == TPP_CAN_STOPPED) {
        st->ctr.bus_off += state == TPP_CAN_BUS_OFF;
        st->bus_off = state == TPP_CAN_BUS_OFF;
        go_down(st);
        if (state == TPP_CAN_BUS_OFF && (tpp_can_caps(st->port) & TPP_CAN_CAP_AUTO_RECOVER) == 0u) {
            st->recover_at_ms = now + st->backoff_ms;
            if (!st->peer_seen) st->backoff_ms = st->backoff_ms * 2u > kRecoverMaxMs ? kRecoverMaxMs : st->backoff_ms * 2u;
            st->peer_seen = 0;
        }
        return;
    }
    if (state == TPP_CAN_ERROR_PASSIVE) st->ctr.passive++;
    st->passive = state == TPP_CAN_ERROR_PASSIVE;
    if (!st->up) {  /* back from bus-off or stopped: a new transport up (a new session) */
        st->up = 1;
        st->bus_off = 0;
        st->recover_at_ms = UINT64_MAX;
        st->up_event = 1;  /* a DOWN not yet reported goes first (the hook says DOWN before UP) */
    }
}

/** A frame of the port: only the peer's identifier in this link's format is the engine's (an FD frame on a classic link is counted and ignored). */
static void on_frame(tpp_link_can_state *st, uint64_t now, const tpp_can_frame *f) {
    tpp_isotp_rx_out out;
    if (!st->up || f->id != st->rx_id || (f->flags & TPP_CAN_F_EXT) != (st->flags & TPP_CAN_F_EXT)) return;
    st->peer_seen = 1;
    st->backoff_ms = kRecoverMinMs;
    if ((f->flags & TPP_CAN_F_FD) != (st->flags & TPP_CAN_F_FD)) {
        st->ctr.bad_frame++;
        return;
    }
    if (f->len != 0u && (f->data[0] >> 4) == 3u) {  /* an FC is for the transfer */
        tpp_isotp_tx_fc(&st->tx, now, f->data, f->len);
        return;
    }
    tpp_isotp_rx_frame(&st->rx, now, f->data, f->len, st->pend_len == 0u, &out);
    if (out.has_fc) {
        memcpy(st->fc, out.fc, 3);
        st->fc_pending = 1;
    }
    if (out.unit != NULL) st->pend_len = out.unit_len;
}

static void on_sent(tpp_link_can_state *st, uint64_t now, const tpp_can_event *e) {
    st->inflight = 0;
    if (e->tag == kTagFc) {
        st->fc_wait = 0;
        st->fc_at_ms = UINT64_MAX;
        if (e->ok && st->up) tpp_isotp_rx_fc_sent(&st->rx, now);
    } else if (e->ok && st->up) {
        (void)tpp_isotp_tx_sent(&st->tx, now);
    }
}

static void timers(tpp_link_can_state *st, uint64_t now) {
    int expired = tpp_isotp_tx_tick(&st->tx, now);
    expired |= tpp_isotp_rx_tick(&st->rx, now);
    if (st->fc_wait && st->fc_at_ms != UINT64_MAX && now - st->fc_at_ms >= TPP_ISOTP_TIMEOUT_MS) {  /* N_Ar */
        st->ctr.n_ar++;
        tpp_isotp_rx_abort(&st->rx);
        st->fc_wait = 0;
        st->fc_at_ms = UINT64_MAX;
        expired = 1;
    }
    if (expired) (void)tpp_can_abort(st->port);  /* a frame still in the port may go out: the trailer makes it harmless */
    if (!st->up && st->bus_off && st->recover_at_ms != UINT64_MAX && now >= st->recover_at_ms) {
        st->recover_at_ms = UINT64_MAX;
        (void)tpp_can_recover(st->port);
    }
}

/** Gives the port the next frame: the FC first, then the next frame of the unit; one frame of the identifier at a time (no TPP_CAN_CAP_FIFO use). */
static void to_port(tpp_link_can_state *st, uint64_t now) {
    tpp_can_frame f;
    tpp_isotp_frame d;
    if (!st->up || st->inflight) return;
    if (st->fc_pending || tpp_isotp_tx_next(&st->tx, now, &d)) {
        const int fc = st->fc_pending;
        memset(&f, 0, sizeof f);
        f.id = st->tx_id;
        f.flags = st->flags;
        f.len = fc ? 3u : d.len;
        memcpy(f.data, fc ? st->fc : d.data, f.len);
        if (tpp_can_write(st->port, &f, fc ? kTagFc : kTagData) == TPP_LINK_OK) {
            st->inflight = 1;
            st->fc_pending = 0;
            if (fc) {
                st->fc_wait = 1;
                st->fc_at_ms = now;
            }
        } else if (!fc) {
            tpp_isotp_tx_abort(&st->tx);  /* the port refused: this unit is lost, as on any binding that is not reliable */
        }
    }
}

void tpp_can_drv_pass(tpp_link_can_state *st) {
    const uint64_t now = tpp_can_now_ms(st->port);
    tpp_can_event e;
    while (tpp_can_next(st->port, &e) == 1) {
        if (e.kind == TPP_CAN_EV_FRAME) on_frame(st, now, &e.frame);
        else if (e.kind == TPP_CAN_EV_SENT) on_sent(st, now, &e);
        else if (e.kind == TPP_CAN_EV_STATE) on_state(st, now, e.state);
        else if (e.kind == TPP_CAN_EV_OVERRUN) st->ctr.rx_overrun += e.count != 0u ? e.count : 1u;
    }
    timers(st, now);
    to_port(st, now);
}

int32_t tpp_can_drv_offer(tpp_link_can_state *st, const uint8_t *unit, uint32_t len) {
    tpp_can_drv_pass(st);
    if (len == 0u || len > st->unit) return TPP_LINK_E_INVALID_ARGUMENT;
    if (!st->up) return TPP_LINK_E_BAD_STATE;
    if (!tpp_isotp_tx_idle(&st->tx)) return TPP_LINK_E_WOULD_BLOCK;
    memcpy(st->txbuf, unit, len);
    const int32_t rc = tpp_isotp_tx_start(&st->tx, st->txbuf, len);
    tpp_can_drv_pass(st);
    return rc;
}

int32_t tpp_can_drv_take(tpp_link_can_state *st, uint8_t *buf, uint32_t cap, uint32_t *len) {
    tpp_can_drv_pass(st);
    *len = 0;
    if (st->pend_len == 0u) return TPP_LINK_OK;
    if (cap < st->pend_len) return TPP_LINK_E_BUFFER_TOO_SMALL;
    memcpy(buf, st->rxbuf, st->pend_len);
    *len = st->pend_len;
    st->pend_len = 0;
    return TPP_LINK_OK;
}

uint64_t tpp_can_drv_due(const tpp_link_can_state *st) {
    uint64_t t = tpp_isotp_tx_due(&st->tx);
    if (st->recover_at_ms < t) t = st->recover_at_ms;
    if (st->fc_at_ms != UINT64_MAX && st->fc_at_ms + TPP_ISOTP_TIMEOUT_MS < t) t = st->fc_at_ms + TPP_ISOTP_TIMEOUT_MS;
    if (st->rx.t_ms != UINT64_MAX && st->rx.t_ms + TPP_ISOTP_TIMEOUT_MS < t) t = st->rx.t_ms + TPP_ISOTP_TIMEOUT_MS;
    return t;
}
