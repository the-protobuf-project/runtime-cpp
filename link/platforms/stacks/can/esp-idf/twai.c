// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/esp-idf/twai.c
 * The CAN port on the TWAI controller of the ESP32-S3 (ESP-IDF 6,
 * components/esp_driver_twai): tpp_can_* over twai_new_node_onchip. NOT RUN: this file
 * has never run on a board (no transceiver is known to be on the board of the test). It
 * was written from the headers esp_twai.h, esp_twai_types.h, esp_twai_onchip.h and
 * hal/twai_types.h of ESP-IDF 6.1.0 (see ../../../README.md for what a syntax check
 * covered). Classic CAN only (the controller has no FD flag), one controller, one frame
 * at a time in the port (no TPP_CAN_CAP_FIFO), no automatic recovery. One controller, so
 * one state (tpp_twai of state.h) and one ring; the callbacks run in an interrupt. Open
 * "twai0"; the pins and the bit rate are TPP_CAN_TWAI_TX_GPIO, TPP_CAN_TWAI_RX_GPIO and
 * TPP_CAN_TWAI_BITRATE (defaults 4, 5 and 500000). This file makes and deletes the node
 * and holds the callbacks; twai_io.c sends, takes the events and waits (state.h is what
 * they share).
 * @ingroup link_stacks */
#include <string.h>

#include "esp_twai.h"
#include "esp_twai_onchip.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "link/platforms/stacks/can/can.h"
#include "link/platforms/stacks/can/esp-idf/state.h"
#include "tpp/link/codes.h"

#ifndef TPP_CAN_TWAI_TX_GPIO
#define TPP_CAN_TWAI_TX_GPIO 4  ///< the GPIO of the transmit line to the transceiver
#endif
#ifndef TPP_CAN_TWAI_RX_GPIO
#define TPP_CAN_TWAI_RX_GPIO 5  ///< the GPIO of the receive line from the transceiver
#endif
#ifndef TPP_CAN_TWAI_BITRATE
#define TPP_CAN_TWAI_BITRATE 500000  ///< the bit rate of the bus, in bits per second
#endif

tpp_twai_state tpp_twai;

void tpp_twai_push(const tpp_can_event *e) {
    if (tpp_twai.head - tpp_twai.tail >= TPP_TWAI_RING) {
        tpp_twai.dropped++;
        return;
    }
    tpp_twai.ring[tpp_twai.head++ % TPP_TWAI_RING] = *e;
}

/** Wakes the task that waits in tpp_can_wait (from an interrupt). @param woken set when a
 * task of higher priority woke */
static void wake_from_isr(BaseType_t *woken) {
    xSemaphoreGiveFromISR(tpp_twai.signal, woken);
}

/** TWAI interrupt: a frame arrived; it goes to the ring as a FRAME event (remote frames
 * are ignored). @param n the node @param d unused @param u unused @return true when a
 * task of higher priority woke */
static bool on_rx(twai_node_handle_t n, const twai_rx_done_event_data_t *d, void *u) {
    tpp_can_event e = {.kind = TPP_CAN_EV_FRAME};
    twai_frame_t f = {.buffer = e.frame.data, .buffer_len = sizeof e.frame.data};
    BaseType_t woken = pdFALSE;
    (void)d;
    (void)u;
    if (twai_node_receive_from_isr(n, &f) == ESP_OK &&
        !f.header.rtr) { /* a remote frame is ignored */
        e.frame.id = f.header.id;
        e.frame.len = (uint8_t)f.header.dlc;
        e.frame.flags = f.header.ide ? TPP_CAN_F_EXT : 0u;
        tpp_twai_push(&e);
        wake_from_isr(&woken);
    }
    return woken == pdTRUE;
}

/** TWAI interrupt: the frame in flight was sent or failed; a SENT event with its tag.
 * @param n unused @param d the result @param u unused @return true when a task of higher
 * priority woke */
static bool on_tx(twai_node_handle_t n, const twai_tx_done_event_data_t *d, void *u) {
    tpp_can_event e = {
        .kind = TPP_CAN_EV_SENT, .tag = tpp_twai.tx_tag, .ok = d->is_tx_success};
    BaseType_t woken = pdFALSE;
    (void)n;
    (void)u;
    tpp_twai.tx_busy = 0;
    tpp_twai_push(&e);
    wake_from_isr(&woken);
    return woken == pdTRUE;
}

/** TWAI interrupt: the error state changed; a STATE event (warning counts as active).
 * @param n unused @param d the new state @param u unused @return true when a task of
 * higher priority woke */
static bool on_state(twai_node_handle_t n, const twai_state_change_event_data_t *d,
                     void *u) {
    tpp_can_event e = {.kind = TPP_CAN_EV_STATE};
    BaseType_t woken = pdFALSE;
    (void)n;
    (void)u;
    e.state = d->new_sta == TWAI_ERROR_BUS_OFF
                  ? TPP_CAN_BUS_OFF
                  : (d->new_sta == TWAI_ERROR_PASSIVE
                         ? TPP_CAN_ERROR_PASSIVE
                         : TPP_CAN_ERROR_ACTIVE); /* WARNING is active */
    tpp_twai.state = e.state;
    tpp_twai_push(&e);
    wake_from_isr(&woken);
    return woken == pdTRUE;
}

int32_t tpp_can_open(tpp_can *c, const char *name) {
    twai_onchip_node_config_t cfg = {
        .io_cfg = {.tx = TPP_CAN_TWAI_TX_GPIO,
                   .rx = TPP_CAN_TWAI_RX_GPIO,
                   .quanta_clk_out = -1,
                   .bus_off_indicator = -1},
        .bit_timing = {.bitrate = TPP_CAN_TWAI_BITRATE},
        .fail_retry_cnt =
            -1, /* repeat for ever: N_As of the engine ends a frame, not the hardware */
        .tx_queue_depth = 4,
        .flags = {.no_receive_rtr = 1},
    };
    const twai_event_callbacks_t cbs = {
        .on_tx_done = on_tx, .on_rx_done = on_rx, .on_state_change = on_state};
    if (c == NULL || name == NULL || strcmp(name, "twai0") != 0) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(&tpp_twai, 0, sizeof tpp_twai);
    tpp_twai.signal = xSemaphoreCreateBinary();
    tpp_twai.state = TPP_CAN_ERROR_ACTIVE;
    if (tpp_twai.signal == NULL || twai_new_node_onchip(&cfg, &tpp_twai.node) != ESP_OK) {
        return TPP_LINK_E_IO;
    }
    if (twai_node_register_event_callbacks(tpp_twai.node, &cbs, NULL) != ESP_OK ||
        twai_node_enable(tpp_twai.node) != ESP_OK) {
        twai_node_delete(tpp_twai.node);
        return TPP_LINK_E_IO;
    }
    memset(c, 0, sizeof *c);
    c->bytes[0] = 1;
    return TPP_LINK_OK;
}

int32_t tpp_can_adopt(tpp_can *c, int handle) {
    (void)c;
    (void)handle;
    return TPP_LINK_E_UNSUPPORTED; /* the node is made by tpp_can_open */
}

int32_t tpp_can_filters(tpp_can *c, const tpp_can_filter *f, uint32_t n) {
    (void)c;
    if (n == 0u || n > 2u) {
        return n == 0u
                   ? TPP_LINK_OK
                   : TPP_LINK_E_BUFFER_TOO_SMALL; /* more than two exact identifiers: the
                                                     port passes all, the driver checks */
    }
    const twai_mask_filter_config_t m = twai_make_dual_filter(
        f[0].id, f[0].mask, n > 1u ? f[1].id : f[0].id, n > 1u ? f[1].mask : f[0].mask,
        (f[0].flags & TPP_CAN_F_EXT) != 0u);
    return twai_node_config_mask_filter(tpp_twai.node, 0, &m) == ESP_OK ? TPP_LINK_OK
                                                                        : TPP_LINK_E_IO;
}

void tpp_can_close(tpp_can *c) {
    if (c->bytes[0] == 0u) {
        return;
    }
    (void)twai_node_disable(tpp_twai.node);
    (void)twai_node_delete(tpp_twai.node);
    vSemaphoreDelete(tpp_twai.signal);
    memset(c, 0, sizeof *c);
}
