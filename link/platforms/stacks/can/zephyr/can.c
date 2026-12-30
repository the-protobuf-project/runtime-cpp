// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/zephyr/can.c
 * The CAN port on a Zephyr CAN controller (zephyr/drivers/can.h): tpp_can_* over
 * can_send, can_add_rx_filter and can_add_state_change_callback. NOT RUN: this file has
 * never been compiled or run (no Zephyr build of it exists; it was written from the
 * header zephyr/drivers/can.h of the Zephyr tree under .toolchains/zephyr, which has no
 * board configuration here). See ../../../README.md. Open by the name of the device
 * ("can0" or the label of the node), with the bit rate from CONFIG_TPP_CAN_BITRATE
 * (default 500000) or the one in the devicetree. FD when the controller has CAN_MODE_FD.
 * One controller, so the state is one global (tpp_zcan of state.h). This file starts and
 * stops the controller and holds its callbacks; can_io.c sends, takes the events and
 * waits (state.h is what they share).
 * @ingroup link_stacks */
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/can.h>
#include <zephyr/kernel.h>

#include "link/platforms/stacks/can/can.h"
#include "link/platforms/stacks/can/zephyr/state.h"
#include "tpp/link/codes.h"

#ifndef CONFIG_TPP_CAN_BITRATE
#define CONFIG_TPP_CAN_BITRATE \
    500000  ///< the bit rate of the bus, in bits per second, when Kconfig sets none
#endif

tpp_zcan_state tpp_zcan = {.filter_id = -1};

void tpp_zcan_push(const tpp_can_event *e) {
    k_spinlock_key_t k = k_spin_lock(&tpp_zcan.lock);
    if (tpp_zcan.head - tpp_zcan.tail >= TPP_ZCAN_RING) {
        tpp_zcan.dropped++; /* reported as one OVERRUN by tpp_can_next */
    } else {
        tpp_zcan.ring[tpp_zcan.head % TPP_ZCAN_RING] = *e;
        tpp_zcan.head++;
    }
    k_spin_unlock(&tpp_zcan.lock, k);
    k_sem_give(&tpp_zcan.signal);
}

/** Zephyr receive callback: a frame arrived; it goes to the ring as a FRAME event (remote
 * frames are ignored). @param dev unused @param f the frame @param user unused */
static void on_rx(const struct device *dev, struct can_frame *f, void *user) {
    tpp_can_event e = {.kind = TPP_CAN_EV_FRAME};
    (void)dev;
    (void)user;
    if ((f->flags & CAN_FRAME_RTR) != 0u) {
        return;
    }
    e.frame.id = f->id;
    e.frame.len = can_dlc_to_bytes(f->dlc);
    e.frame.flags = (uint8_t)(((f->flags & CAN_FRAME_IDE) != 0u ? TPP_CAN_F_EXT : 0u) |
                              ((f->flags & CAN_FRAME_FDF) != 0u ? TPP_CAN_F_FD : 0u) |
                              ((f->flags & CAN_FRAME_BRS) != 0u ? TPP_CAN_F_BRS : 0u));
    memcpy(e.frame.data, f->data, e.frame.len);
    tpp_zcan_push(&e);
}

/** Zephyr send callback: the frame in flight was sent or failed; a SENT event with its
 * tag. @param dev unused @param error 0 when it was sent @param user unused */
static void on_tx(const struct device *dev, int error, void *user) {
    tpp_can_event e = {.kind = TPP_CAN_EV_SENT, .tag = tpp_zcan.tx_tag, .ok = error == 0};
    (void)dev;
    (void)user;
    tpp_zcan.tx_busy = 0;
    tpp_zcan_push(&e);
}

/** Zephyr state callback: the error state changed; a STATE event. @param dev unused
 * @param cb unused @param state the new state @param err unused */
static void on_state(const struct device *dev, struct can_state_change_callback *cb,
                     enum can_state state, struct can_bus_err_cnt err) {
    tpp_can_event e = {.kind = TPP_CAN_EV_STATE};
    (void)dev;
    (void)cb;
    (void)err;
    e.state = state == CAN_STATE_BUS_OFF         ? TPP_CAN_BUS_OFF
              : state == CAN_STATE_ERROR_PASSIVE ? TPP_CAN_ERROR_PASSIVE
              : state == CAN_STATE_STOPPED       ? TPP_CAN_STOPPED
                                                 : TPP_CAN_ERROR_ACTIVE;
    tpp_zcan.state = e.state;
    tpp_zcan_push(&e);
}

/** Starts the controller dev: CAN FD when it can, the callbacks, a filter that takes
 * every frame, then can_start. @param dev the device
 * @return TPP_LINK_OK or TPP_LINK_E_IO */
static int32_t start(const struct device *dev) {
    can_mode_t caps = 0;
    if (dev == NULL || !device_is_ready(dev)) {
        return TPP_LINK_E_IO;
    }
    tpp_zcan.dev = dev;
    k_sem_init(&tpp_zcan.signal, 0, 1);
    tpp_zcan.fd = can_get_capabilities(dev, &caps) == 0 && (caps & CAN_MODE_FD) != 0u;
    if (can_set_mode(dev, tpp_zcan.fd ? CAN_MODE_FD : CAN_MODE_NORMAL) != 0) {
        return TPP_LINK_E_IO;
    }
    if (can_set_bitrate(dev, CONFIG_TPP_CAN_BITRATE) != 0) {
        return TPP_LINK_E_IO;
    }
    can_init_state_change_callback(&tpp_zcan.state_cb, on_state);
    (void)can_add_state_change_callback(dev, &tpp_zcan.state_cb);
    if (can_start(dev) != 0) {
        return TPP_LINK_E_IO;
    }
    tpp_zcan.state = TPP_CAN_ERROR_ACTIVE;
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
    return TPP_LINK_E_UNSUPPORTED; /* a const struct device * does not fit an int: use
                                      tpp_can_open */
}

int32_t tpp_can_filters(tpp_can *c, const tpp_can_filter *f, uint32_t n) {
    (void)c;
    if (tpp_zcan.filter_id >= 0) {
        can_remove_rx_filter(tpp_zcan.dev, tpp_zcan.filter_id);
    }
    tpp_zcan.filter_id = -1;
    /* One filter per call keeps the code short: with more than one, the port passes every
     * frame of the format of the first and the driver checks the identifier. */
    struct can_filter cf = {
        .id = n > 0u ? f[0].id : 0u,
        .mask = n == 1u ? f[0].mask : 0u,
        .flags = (n > 0u && (f[0].flags & TPP_CAN_F_EXT) != 0u) ? CAN_FILTER_IDE : 0u};
    tpp_zcan.filter_id = can_add_rx_filter(tpp_zcan.dev, on_rx, NULL, &cf);
    if (tpp_zcan.filter_id < 0) {
        return TPP_LINK_E_IO;
    }
    return n > 1u ? TPP_LINK_E_BUFFER_TOO_SMALL : TPP_LINK_OK;
}

void tpp_can_close(tpp_can *c) {
    if (c->bytes[0] == 0u) {
        return;
    }
    if (tpp_zcan.filter_id >= 0) {
        can_remove_rx_filter(tpp_zcan.dev, tpp_zcan.filter_id);
    }
    (void)can_remove_state_change_callback(tpp_zcan.dev, &tpp_zcan.state_cb);
    (void)can_stop(tpp_zcan.dev);
    tpp_zcan.filter_id = -1;
    memset(c, 0, sizeof *c);
}
