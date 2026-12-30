// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/can/zephyr/can.c
 * The CAN port on a Zephyr CAN controller (zephyr/drivers/can.h): tpp_can_* over can_send, can_add_rx_filter and can_add_state_change_callback.
 * NOT RUN: this file has never been compiled or run (no Zephyr build of it exists; it was written from the header zephyr/drivers/can.h of the Zephyr tree under
 * .toolchains/zephyr, which has no board configuration here). See ../../../README.md. Open by the name of the device ("can0" or the label of the node), with the bit rate
 * from CONFIG_TPP_CAN_BITRATE (default 500000) or the one in the devicetree. FD when the controller has CAN_MODE_FD. One controller, so the state is static.
 * @ingroup link_stacks */
#include <errno.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/can.h>
#include <zephyr/kernel.h>

#include "link/platforms/stacks/can/can.h"
#include "tpp/link/codes.h"

#ifndef CONFIG_TPP_CAN_BITRATE
#define CONFIG_TPP_CAN_BITRATE 500000  ///< the bit rate of the bus, in bits per second, when Kconfig sets none
#endif
#define RING 32u  ///< the events the ring holds

static struct {
    const struct device *dev;                   ///< the controller that tpp_can_open started
    struct can_state_change_callback state_cb;  ///< the registration of on_state
    struct k_sem signal;                        ///< given by push, taken by tpp_can_wait
    struct k_spinlock lock;                     ///< guards the ring
    tpp_can_event ring[RING];                   ///< the events
    uint32_t head, tail, dropped, tx_tag;       ///< where push writes; where tpp_can_next reads; the events lost to a full ring; the tag of the frame in flight
    uint8_t tx_busy, state, fd;                 ///< a frame is in flight; the error state (TPP_CAN_*); the controller runs in CAN FD mode
    int filter_id;                              ///< the id of the receive filter, -1 when none
} g = {.filter_id = -1};                        ///< the one controller: its device, the ring of events, the frame in flight, the error state and the filter

/** Adds an event to the ring under the spinlock and wakes the waiting task; a full ring counts the drop, reported as one OVERRUN. @param e the event */
static void push(const tpp_can_event *e) {
    k_spinlock_key_t k = k_spin_lock(&g.lock);
    if (g.head - g.tail >= RING) {
        g.dropped++; /* reported as one OVERRUN by tpp_can_next */
    } else {
        g.ring[g.head % RING] = *e;
        g.head++;
    }
    k_spin_unlock(&g.lock, k);
    k_sem_give(&g.signal);
}

/** Zephyr receive callback: a frame arrived; it goes to the ring as a FRAME event (remote frames are ignored). @param dev unused @param f the frame @param user unused */
static void on_rx(const struct device *dev, struct can_frame *f, void *user) {
    tpp_can_event e = {.kind = TPP_CAN_EV_FRAME};
    (void)dev;
    (void)user;
    if ((f->flags & CAN_FRAME_RTR) != 0u) {
        return;
    }
    e.frame.id = f->id;
    e.frame.len = can_dlc_to_bytes(f->dlc);
    e.frame.flags = (uint8_t)(((f->flags & CAN_FRAME_IDE) != 0u ? TPP_CAN_F_EXT : 0u) | ((f->flags & CAN_FRAME_FDF) != 0u ? TPP_CAN_F_FD : 0u) |
                              ((f->flags & CAN_FRAME_BRS) != 0u ? TPP_CAN_F_BRS : 0u));
    memcpy(e.frame.data, f->data, e.frame.len);
    push(&e);
}

/** Zephyr send callback: the frame in flight was sent or failed; a SENT event with its tag. @param dev unused @param error 0 when it was sent @param user unused */
static void on_tx(const struct device *dev, int error, void *user) {
    tpp_can_event e = {.kind = TPP_CAN_EV_SENT, .tag = g.tx_tag, .ok = error == 0};
    (void)dev;
    (void)user;
    g.tx_busy = 0;
    push(&e);
}

/** Zephyr state callback: the error state changed; a STATE event. @param dev unused @param cb unused @param state the new state @param err unused */
static void on_state(const struct device *dev, struct can_state_change_callback *cb, enum can_state state, struct can_bus_err_cnt err) {
    tpp_can_event e = {.kind = TPP_CAN_EV_STATE};
    (void)dev;
    (void)cb;
    (void)err;
    e.state = state == CAN_STATE_BUS_OFF         ? TPP_CAN_BUS_OFF
              : state == CAN_STATE_ERROR_PASSIVE ? TPP_CAN_ERROR_PASSIVE
              : state == CAN_STATE_STOPPED       ? TPP_CAN_STOPPED
                                                 : TPP_CAN_ERROR_ACTIVE;
    g.state = e.state;
    push(&e);
}

/** Starts the controller dev: CAN FD when it can, the callbacks, a filter that takes every frame, then can_start. @param dev the device
 * @return TPP_LINK_OK or TPP_LINK_E_IO */
static int32_t start(const struct device *dev) {
    can_mode_t caps = 0;
    if (dev == NULL || !device_is_ready(dev)) {
        return TPP_LINK_E_IO;
    }
    g.dev = dev;
    k_sem_init(&g.signal, 0, 1);
    g.fd = can_get_capabilities(dev, &caps) == 0 && (caps & CAN_MODE_FD) != 0u;
    if (can_set_mode(dev, g.fd ? CAN_MODE_FD : CAN_MODE_NORMAL) != 0) {
        return TPP_LINK_E_IO;
    }
    if (can_set_bitrate(dev, CONFIG_TPP_CAN_BITRATE) != 0) {
        return TPP_LINK_E_IO;
    }
    can_init_state_change_callback(&g.state_cb, on_state);
    (void)can_add_state_change_callback(dev, &g.state_cb);
    if (can_start(dev) != 0) {
        return TPP_LINK_E_IO;
    }
    g.state = TPP_CAN_ERROR_ACTIVE;
    return TPP_LINK_OK;
}

int32_t tpp_can_open(tpp_can *c, const char *name) {
    if (c == NULL || name == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const int32_t rc = start(device_get_binding(name));
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    memset(c, 0, sizeof *c);
    c->bytes[0] = 1;
    return TPP_LINK_OK;
}

int32_t tpp_can_adopt(tpp_can *c, int handle) {
    (void)c;
    (void)handle;
    return TPP_LINK_E_UNSUPPORTED; /* a const struct device * does not fit an int: use tpp_can_open */
}

int32_t tpp_can_filters(tpp_can *c, const tpp_can_filter *f, uint32_t n) {
    (void)c;
    if (g.filter_id >= 0) {
        can_remove_rx_filter(g.dev, g.filter_id);
    }
    g.filter_id = -1;
    /* One filter per call keeps the code short: with more than one, the port passes every frame of the format of the first and the driver checks the identifier. */
    struct can_filter cf = {
        .id = n > 0u ? f[0].id : 0u, .mask = n == 1u ? f[0].mask : 0u, .flags = (n > 0u && (f[0].flags & TPP_CAN_F_EXT) != 0u) ? CAN_FILTER_IDE : 0u};
    g.filter_id = can_add_rx_filter(g.dev, on_rx, NULL, &cf);
    if (g.filter_id < 0) {
        return TPP_LINK_E_IO;
    }
    return n > 1u ? TPP_LINK_E_BUFFER_TOO_SMALL : TPP_LINK_OK;
}

int32_t tpp_can_write(tpp_can *c, const tpp_can_frame *f, uint32_t tag) {
    struct can_frame zf = {.id = f->id, .dlc = can_bytes_to_dlc(f->len)};
    (void)c;
    if ((f->flags & (TPP_CAN_F_FD | TPP_CAN_F_BRS)) != 0u && !g.fd) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    if (g.state == TPP_CAN_BUS_OFF || g.state == TPP_CAN_STOPPED) {
        return TPP_LINK_E_IO;
    }
    if (g.tx_busy) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    zf.flags = (uint8_t)(((f->flags & TPP_CAN_F_EXT) != 0u ? CAN_FRAME_IDE : 0u) | ((f->flags & TPP_CAN_F_FD) != 0u ? CAN_FRAME_FDF : 0u) |
                         ((f->flags & TPP_CAN_F_BRS) != 0u ? CAN_FRAME_BRS : 0u));
    memcpy(zf.data, f->data, f->len);
    g.tx_tag = tag;
    g.tx_busy = 1;
    const int rc = can_send(g.dev, &zf, K_NO_WAIT, on_tx, NULL);
    if (rc != 0) {
        g.tx_busy = 0;
    }
    return rc == 0 ? TPP_LINK_OK : (rc == -EAGAIN || rc == -ENOMEM ? TPP_LINK_E_WOULD_BLOCK : TPP_LINK_E_IO);
}

int32_t tpp_can_next(tpp_can *c, tpp_can_event *ev) {
    int32_t got = 0;
    (void)c;
    k_spinlock_key_t k = k_spin_lock(&g.lock);
    if (g.dropped != 0u) { /* nothing is lost without a word */
        memset(ev, 0, sizeof *ev);
        ev->kind = TPP_CAN_EV_OVERRUN;
        ev->count = g.dropped;
        g.dropped = 0;
        got = 1;
    } else if (g.tail != g.head) {
        *ev = g.ring[g.tail % RING];
        g.tail++;
        got = 1;
    }
    k_spin_unlock(&g.lock, k);
    return got;
}

int32_t tpp_can_abort(tpp_can *c) {
    (void)c;
    /* Zephyr has no call that drops one queued frame: stop and start is the nearest, and its effect on a queued frame is for a board to show. */
    if (!g.tx_busy) {
        return 0;
    }
    if (can_stop(g.dev) == 0) {
        (void)can_start(g.dev);
    }
    g.tx_busy = 0;
    const tpp_can_event e = {.kind = TPP_CAN_EV_SENT, .tag = g.tx_tag, .ok = 0};
    push(&e);
    return 1;
}

int32_t tpp_can_recover(tpp_can *c) {
    (void)c;
    if (g.state != TPP_CAN_BUS_OFF) {
        return TPP_LINK_E_BAD_STATE;
    }
    return can_recover(g.dev, K_NO_WAIT) == 0 ? TPP_LINK_OK : TPP_LINK_E_IO;
}

int32_t tpp_can_wait(tpp_can *c, uint64_t until_ms) {
    const uint64_t now = tpp_can_now_ms(c);
    if (g.tail != g.head || until_ms <= now) {
        return TPP_LINK_OK;
    }
    (void)k_sem_take(&g.signal, until_ms == UINT64_MAX ? K_FOREVER : K_MSEC((int64_t)(until_ms - now)));
    return TPP_LINK_OK;
}

uint32_t tpp_can_caps(const tpp_can *c) {
    (void)c;
    return g.fd ? TPP_CAN_CAP_FD : 0u; /* no FIFO guarantee, no automatic recovery (CONFIG_CAN_AUTO_BUS_OFF_RECOVERY would be) */
}

uint64_t tpp_can_now_ms(const tpp_can *c) {
    (void)c;
    return (uint64_t)k_uptime_get();
}

void tpp_can_close(tpp_can *c) {
    if (c->bytes[0] == 0u) {
        return;
    }
    if (g.filter_id >= 0) {
        can_remove_rx_filter(g.dev, g.filter_id);
    }
    (void)can_remove_state_change_callback(g.dev, &g.state_cb);
    (void)can_stop(g.dev);
    g.filter_id = -1;
    memset(c, 0, sizeof *c);
}
