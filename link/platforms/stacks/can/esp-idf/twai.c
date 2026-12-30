// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/can/esp-idf/twai.c
 * The CAN port on the TWAI controller of the ESP32-S3 (ESP-IDF 6, components/esp_driver_twai): tpp_can_* over twai_new_node_onchip.
 * NOT RUN: this file has never run on a board (no transceiver is known to be on the board of the test). It was written from the headers esp_twai.h, esp_twai_types.h,
 * esp_twai_onchip.h and hal/twai_types.h of ESP-IDF 6.1.0 (see ../../../README.md for what a syntax check covered). Classic CAN only (the controller has no FD flag), one
 * controller, one frame at a time in the port (no TPP_CAN_CAP_FIFO), no automatic recovery. Static state: one controller, so one ring; the callbacks run in an interrupt.
 * Open "twai0"; the pins and the bit rate are TPP_CAN_TWAI_TX_GPIO, TPP_CAN_TWAI_RX_GPIO and TPP_CAN_TWAI_BITRATE (defaults 4, 5 and 500000).
 * @ingroup link_stacks */
#include <string.h>

#include "esp_timer.h"
#include "esp_twai.h"
#include "esp_twai_onchip.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "link/platforms/stacks/can/can.h"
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
#define RING 32u  ///< the events the ring holds

static struct {
    twai_node_handle_t node;                ///< the TWAI node that tpp_can_open made
    SemaphoreHandle_t signal;               ///< given by the interrupts, taken by tpp_can_wait
    tpp_can_event ring[RING];               ///< the events
    volatile uint32_t head, tail, dropped;  ///< the callbacks write at head (ISR), the application reads at tail; the events lost to a full ring
    twai_frame_t tx;                        ///< the frame in flight
    uint8_t tx_data[8];                     ///< its data
    uint32_t tx_tag;                        ///< its tag
    volatile uint8_t tx_busy, state;        ///< a frame is in flight; the error state (TPP_CAN_*)
} g;                                        ///< the one TWAI controller: its node, the ring of events, the frame in flight and the error state

/** Adds an event to the ring (from an interrupt); a full ring counts the drop, which tpp_can_next reports as one OVERRUN. @param e the event */
static void push(const tpp_can_event *e) {
    if (g.head - g.tail >= RING) {
        g.dropped++;
        return;
    }
    g.ring[g.head++ % RING] = *e;
}

/** Wakes the task that waits in tpp_can_wait (from an interrupt). @param woken set when a task of higher priority woke */
static void wake_from_isr(BaseType_t *woken) {
    xSemaphoreGiveFromISR(g.signal, woken);
}

/** TWAI interrupt: a frame arrived; it goes to the ring as a FRAME event (remote frames are ignored). @param n the node @param d unused @param u unused @return true when a task of higher priority woke */
static bool on_rx(twai_node_handle_t n, const twai_rx_done_event_data_t *d, void *u) {
    tpp_can_event e = {.kind = TPP_CAN_EV_FRAME};
    twai_frame_t f = {.buffer = e.frame.data, .buffer_len = sizeof e.frame.data};
    BaseType_t woken = pdFALSE;
    (void)d;
    (void)u;
    if (twai_node_receive_from_isr(n, &f) == ESP_OK && !f.header.rtr) { /* a remote frame is ignored */
        e.frame.id = f.header.id;
        e.frame.len = (uint8_t)f.header.dlc;
        e.frame.flags = f.header.ide ? TPP_CAN_F_EXT : 0u;
        push(&e);
        wake_from_isr(&woken);
    }
    return woken == pdTRUE;
}

/** TWAI interrupt: the frame in flight was sent or failed; a SENT event with its tag. @param n unused @param d the result @param u unused @return true when a task of higher priority woke */
static bool on_tx(twai_node_handle_t n, const twai_tx_done_event_data_t *d, void *u) {
    tpp_can_event e = {.kind = TPP_CAN_EV_SENT, .tag = g.tx_tag, .ok = d->is_tx_success};
    BaseType_t woken = pdFALSE;
    (void)n;
    (void)u;
    g.tx_busy = 0;
    push(&e);
    wake_from_isr(&woken);
    return woken == pdTRUE;
}

/** TWAI interrupt: the error state changed; a STATE event (warning counts as active). @param n unused @param d the new state @param u unused @return true when a task of higher priority woke */
static bool on_state(twai_node_handle_t n, const twai_state_change_event_data_t *d, void *u) {
    tpp_can_event e = {.kind = TPP_CAN_EV_STATE};
    BaseType_t woken = pdFALSE;
    (void)n;
    (void)u;
    e.state = d->new_sta == TWAI_ERROR_BUS_OFF ? TPP_CAN_BUS_OFF
                                               : (d->new_sta == TWAI_ERROR_PASSIVE ? TPP_CAN_ERROR_PASSIVE : TPP_CAN_ERROR_ACTIVE); /* WARNING is active */
    g.state = e.state;
    push(&e);
    wake_from_isr(&woken);
    return woken == pdTRUE;
}

int32_t tpp_can_open(tpp_can *c, const char *name) {
    twai_onchip_node_config_t cfg = {
        .io_cfg = {.tx = TPP_CAN_TWAI_TX_GPIO, .rx = TPP_CAN_TWAI_RX_GPIO, .quanta_clk_out = -1, .bus_off_indicator = -1},
        .bit_timing = {.bitrate = TPP_CAN_TWAI_BITRATE},
        .fail_retry_cnt = -1, /* repeat for ever: N_As of the engine ends a frame, not the hardware */
        .tx_queue_depth = 4,
        .flags = {.no_receive_rtr = 1},
    };
    const twai_event_callbacks_t cbs = {.on_tx_done = on_tx, .on_rx_done = on_rx, .on_state_change = on_state};
    if (c == NULL || name == NULL || strcmp(name, "twai0") != 0) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(&g, 0, sizeof g);
    g.signal = xSemaphoreCreateBinary();
    g.state = TPP_CAN_ERROR_ACTIVE;
    if (g.signal == NULL || twai_new_node_onchip(&cfg, &g.node) != ESP_OK) {
        return TPP_LINK_E_IO;
    }
    if (twai_node_register_event_callbacks(g.node, &cbs, NULL) != ESP_OK || twai_node_enable(g.node) != ESP_OK) {
        twai_node_delete(g.node);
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
        return n == 0u ? TPP_LINK_OK : TPP_LINK_E_BUFFER_TOO_SMALL; /* more than two exact identifiers: the port passes all, the driver checks */
    }
    const twai_mask_filter_config_t m =
        twai_make_dual_filter(f[0].id, f[0].mask, n > 1u ? f[1].id : f[0].id, n > 1u ? f[1].mask : f[0].mask, (f[0].flags & TPP_CAN_F_EXT) != 0u);
    return twai_node_config_mask_filter(g.node, 0, &m) == ESP_OK ? TPP_LINK_OK : TPP_LINK_E_IO;
}

int32_t tpp_can_write(tpp_can *c, const tpp_can_frame *f, uint32_t tag) {
    (void)c;
    if ((f->flags & (TPP_CAN_F_FD | TPP_CAN_F_BRS)) != 0u) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    if (g.state == TPP_CAN_BUS_OFF || g.state == TPP_CAN_STOPPED) {
        return TPP_LINK_E_IO;
    }
    if (g.tx_busy) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    memcpy(g.tx_data, f->data, f->len);
    g.tx = (twai_frame_t){.header = {.id = f->id, .dlc = f->len, .ide = (f->flags & TPP_CAN_F_EXT) != 0u}, .buffer = g.tx_data, .buffer_len = f->len};
    g.tx_tag = tag;
    g.tx_busy = 1;
    const esp_err_t rc = twai_node_transmit(g.node, &g.tx, 0);
    if (rc != ESP_OK) {
        g.tx_busy = 0;
    }
    return rc == ESP_OK ? TPP_LINK_OK : (rc == ESP_ERR_TIMEOUT ? TPP_LINK_E_WOULD_BLOCK : TPP_LINK_E_IO);
}

int32_t tpp_can_next(tpp_can *c, tpp_can_event *ev) {
    (void)c;
    if (g.dropped != 0u) { /* nothing is lost without a word */
        memset(ev, 0, sizeof *ev);
        ev->kind = TPP_CAN_EV_OVERRUN;
        ev->count = g.dropped;
        g.dropped = 0;
        return 1;
    }
    if (g.tail == g.head) {
        return 0;
    }
    *ev = g.ring[g.tail++ % RING];
    return 1;
}

int32_t tpp_can_abort(tpp_can *c) {
    (void)c;
    /* No call drops one queued frame: disable and enable is the nearest, and what it does to a queued frame is to be tried on a board. */
    const int32_t n = g.tx_busy;
    if (n != 0 && twai_node_disable(g.node) == ESP_OK) {
        (void)twai_node_enable(g.node);
        tpp_can_event e = {.kind = TPP_CAN_EV_SENT, .tag = g.tx_tag, .ok = 0};
        g.tx_busy = 0;
        push(&e);
    }
    return n;
}

int32_t tpp_can_recover(tpp_can *c) {
    (void)c;
    return g.state != TPP_CAN_BUS_OFF ? TPP_LINK_E_BAD_STATE : (twai_node_recover(g.node) == ESP_OK ? TPP_LINK_OK : TPP_LINK_E_IO);
}

int32_t tpp_can_wait(tpp_can *c, uint64_t until_ms) {
    const uint64_t now = tpp_can_now_ms(c);
    (void)c;
    if (g.tail != g.head || until_ms <= now) {
        return TPP_LINK_OK;
    }
    (void)xSemaphoreTake(g.signal, until_ms == UINT64_MAX ? portMAX_DELAY : pdMS_TO_TICKS(until_ms - now));
    return TPP_LINK_OK;
}

uint32_t tpp_can_caps(const tpp_can *c) {
    (void)c;
    return 0u; /* classic only, no FIFO guarantee, no automatic recovery */
}

uint64_t tpp_can_now_ms(const tpp_can *c) {
    (void)c;
    return (uint64_t)(esp_timer_get_time() / 1000);
}

void tpp_can_close(tpp_can *c) {
    if (c->bytes[0] == 0u) {
        return;
    }
    (void)twai_node_disable(g.node);
    (void)twai_node_delete(g.node);
    vSemaphoreDelete(g.signal);
    memset(c, 0, sizeof *c);
}
