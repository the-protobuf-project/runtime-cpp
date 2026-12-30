// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/esp-idf/twai_io.c
 * NOT RUN: the CAN port on the TWAI controller of the ESP32-S3, its sending, its events
 * and its wait: tpp_can_write over twai_node_transmit, tpp_can_next over the ring that
 * the interrupts of twai.c fill, tpp_can_wait over the semaphore they give. Never run on
 * a board, as twai.c.
 * @ingroup link_stacks */
#include <string.h>

#include "esp_timer.h"
#include "esp_twai.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "link/platforms/stacks/can/can.h"
#include "link/platforms/stacks/can/esp-idf/state.h"
#include "tpp/link/codes.h"

int32_t tpp_can_write(tpp_can *c, const tpp_can_frame *f, uint32_t tag) {
    (void)c;
    if ((f->flags & (TPP_CAN_F_FD | TPP_CAN_F_BRS)) != 0u) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    if (tpp_twai.state == TPP_CAN_BUS_OFF || tpp_twai.state == TPP_CAN_STOPPED) {
        return TPP_LINK_E_IO;
    }
    if (tpp_twai.tx_busy) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    memcpy(tpp_twai.tx_data, f->data, f->len);
    tpp_twai.tx = (twai_frame_t){
        .header = {.id = f->id, .dlc = f->len, .ide = (f->flags & TPP_CAN_F_EXT) != 0u},
        .buffer = tpp_twai.tx_data,
        .buffer_len = f->len};
    tpp_twai.tx_tag = tag;
    tpp_twai.tx_busy = 1;
    const esp_err_t rc = twai_node_transmit(tpp_twai.node, &tpp_twai.tx, 0);
    if (rc != ESP_OK) {
        tpp_twai.tx_busy = 0;
    }
    return rc == ESP_OK
               ? TPP_LINK_OK
               : (rc == ESP_ERR_TIMEOUT ? TPP_LINK_E_WOULD_BLOCK : TPP_LINK_E_IO);
}

int32_t tpp_can_next(tpp_can *c, tpp_can_event *ev) {
    (void)c;
    if (tpp_twai.dropped != 0u) { /* nothing is lost without a word */
        memset(ev, 0, sizeof *ev);
        ev->kind = TPP_CAN_EV_OVERRUN;
        ev->count = tpp_twai.dropped;
        tpp_twai.dropped = 0;
        return 1;
    }
    if (tpp_twai.tail == tpp_twai.head) {
        return 0;
    }
    *ev = tpp_twai.ring[tpp_twai.tail++ % TPP_TWAI_RING];
    return 1;
}

int32_t tpp_can_abort(tpp_can *c) {
    (void)c;
    /* No call drops one queued frame: disable and enable is the nearest, and what it does
     * to a queued frame is to be tried on a board. */
    const int32_t n = tpp_twai.tx_busy;
    if (n != 0 && twai_node_disable(tpp_twai.node) == ESP_OK) {
        (void)twai_node_enable(tpp_twai.node);
        tpp_can_event e = {.kind = TPP_CAN_EV_SENT, .tag = tpp_twai.tx_tag, .ok = 0};
        tpp_twai.tx_busy = 0;
        tpp_twai_push(&e);
    }
    return n;
}

int32_t tpp_can_recover(tpp_can *c) {
    (void)c;
    return tpp_twai.state != TPP_CAN_BUS_OFF
               ? TPP_LINK_E_BAD_STATE
               : (twai_node_recover(tpp_twai.node) == ESP_OK ? TPP_LINK_OK
                                                             : TPP_LINK_E_IO);
}

int32_t tpp_can_wait(tpp_can *c, uint64_t until_ms) {
    const uint64_t now = tpp_can_now_ms(c);
    (void)c;
    if (tpp_twai.tail != tpp_twai.head || until_ms <= now) {
        return TPP_LINK_OK;
    }
    (void)xSemaphoreTake(tpp_twai.signal, until_ms == UINT64_MAX
                                              ? portMAX_DELAY
                                              : pdMS_TO_TICKS(until_ms - now));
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
