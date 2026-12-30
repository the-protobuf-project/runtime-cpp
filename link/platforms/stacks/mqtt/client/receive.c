// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/receive.c What the minimal MQTT client reads:
 * the packets of the broker as events, the faults as LOST with their reason, and the
 * keep-alive; see client.h and state.h. @ingroup link_stacks */
#include <stddef.h>
#include <string.h>

#include "link/platforms/stacks/mqtt/client/io.h"
#include "link/platforms/stacks/mqtt/client/packet.h"
#include "link/platforms/stacks/mqtt/client/state.h"
#include "tpp/link/codes.h"

/// Ends the connection after a fault: one DISCONNECT with the reason when asked, then the
/// event. @param c the client @param reason the reason code of the LOST event (and of the
/// DISCONNECT) @param say 1 to send a DISCONNECT when the connection is open @param ev
/// receives the LOST event @return 1, an event
static int32_t lost(tpp_mqtt_client *c, uint32_t reason, int say, tpp_mqtt_event *ev) {
    if (say && c->state == S_OPEN) {
        c->tx_len = (uint32_t)tpp_mqtt_enc_disconnect(c->tx, c->cap, reason);
        c->tx_off = 0u;
        (void)tpp_mqtt_io_write(c);
    }
    tpp_mqtt_client_shut(c);
    memset(ev, 0, sizeof *ev);
    ev->kind = TPP_MQTT_EV_LOST;
    ev->reason = reason;
    return 1;
}

/** Drops the bytes of the packet that was read, keeping what came after it. @param c the
 * client */
static void drop(tpp_mqtt_client *c) {
    memmove(c->rx, c->rx + c->rx_used, c->rx_len - c->rx_used);
    c->rx_len -= c->rx_used;
    c->rx_used = 0u;
}

/// Reads every PINGRESP out of the way and the packet that came: its event, or a fault. A
/// loop: a buffer full of PINGRESP costs no stack. @param c the client @param ev receives
/// the event @return 1 an event (a LOST for a fault), 0 no whole packet
static int32_t packet(tpp_mqtt_client *c, tpp_mqtt_event *ev) {
    int32_t k;
    for (;;) {
        uint32_t total = 0u;
        const int32_t f = tpp_mqtt_frame(c->rx, c->rx_len, &total);
        if (f < 0) {
            return lost(c, 0x81u, 1, ev);
        }
        if (f == 1 && total > c->cap) {
            return lost(c, 0x95u, 1, ev); /* a packet above the buffer: a PUBLISH is never
                                             skipped (docs/mqtt.md) */
        }
        if (f == 0 || total > c->rx_len) {
            return 0;
        }
        k = tpp_mqtt_decode(c->rx, total, ev);
        c->rx_used = total;
        if (k < 0) {
            return lost(c, k == TPP_MQTT_E_MALFORMED ? 0x81u : 0x82u, 1, ev);
        }
        c->heard_ms = tpp_os_now_ms();
        if (k != TPP_MQTT_PONG) {
            break;
        }
        c->ping_ms = 0u;
        drop(c);
    }
    if (k == TPP_MQTT_EV_CONNACK && ev->connack.reason == 0u &&
        (ev->connack.present & TPP_MQTT_HAS_KEEP_ALIVE) != 0u) {
        c->keep_alive_ms = ev->connack.keep_alive * 1000u;
    }
    if (k == TPP_MQTT_EV_PUBACK) {
        uint32_t i = 0u;
        while (i < c->n_inflight && c->inflight[i] != ev->id) {
            i++;
        }
        if (i == c->n_inflight) {
            return lost(c, 0x82u, 1, ev); /* a PUBACK for nothing */
        }
        memmove(&c->inflight[i], &c->inflight[i + 1u],
                (c->n_inflight - i - 1u) * sizeof c->inflight[0]);
        c->n_inflight--;
    }
    if (k == TPP_MQTT_EV_LOST) {
        tpp_mqtt_client_shut(c);
    }
    return 1;
}

int32_t tpp_mqtt_client_next(void *user, tpp_mqtt_event *event) {
    tpp_mqtt_client *c = user;
    if (c->state == S_CLOSED) {
        return 0;
    }
    if (c->rx_used > 0u) {
        drop(c);
    }
    if (c->state == S_CONNECTING) {
        const int r = tpp_mqtt_io_done(c->fd);
        if (r < 0) {
            return lost(c, 0u, 0, event);
        }
        if (r == 0) {
            return 0;
        }
        c->state = S_OPEN;
        c->sent_ms = c->heard_ms = tpp_os_now_ms();
    }
    if (tpp_mqtt_io_write(c) != TPP_LINK_OK) {
        return lost(c, 0u, 0, event);
    }
    for (;;) {
        const int32_t p = packet(c, event);
        if (p != 0) {
            return p;
        }
        const uint32_t before = c->rx_len;
        if (tpp_mqtt_io_read(c) != TPP_LINK_OK) {
            return lost(c, 0u, 0, event);
        }
        if (c->rx_len == before) {
            break;
        }
    }
    if (c->keep_alive_ms != 0u) {
        const uint64_t t = tpp_os_now_ms();
        if (c->ping_ms != 0u && t - c->ping_ms >= c->keep_alive_ms) {
            return lost(c, 0u, 0, event); /* no PINGRESP */
        }
        if (c->ping_ms == 0u && !tpp_mqtt_client_busy(c) &&
            t - c->sent_ms >= c->keep_alive_ms / 2u &&
            tpp_mqtt_client_start(c, tpp_mqtt_enc_pingreq(c->tx, c->cap)) ==
                TPP_LINK_OK) {
            c->ping_ms = t;
        }
    }
    return 0;
}
