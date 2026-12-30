// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/client.c The minimal MQTT 5 client over the
 * sockets port: the table of the client port (mqtt.h) and the state behind it; see
 * client.h and docs/mqtt.md section 4. @ingroup link_stacks */
#include <limits.h>
#include <stddef.h>
#include <string.h>

#include "link/platforms/stacks/mqtt/client/io.h"
#include "link/platforms/stacks/mqtt/client/state.h"
#include "link/platforms/stacks/mqtt/client/packet.h"
#include "tpp/link.h"
#include "tpp/link/codes.h"

/** The clock of the client: the OS port's milliseconds. @param u the client (unused)
 * @return the milliseconds of tpp_os_now_ms */
static uint64_t now_ms(void *u) {
    (void)u;
    return tpp_os_now_ms();
}

/* Closes the connection and forgets everything of it. */
void tpp_mqtt_client_shut(tpp_mqtt_client *c) {
    tpp_mqtt_io_close(c->fd);
    c->fd = -1;
    c->state = S_CLOSED;
    c->tx_len = c->tx_off = c->rx_len = c->rx_used = c->n_inflight = 0u;
    c->ping_ms = 0u;
}

int tpp_mqtt_client_busy(const tpp_mqtt_client *c) {
    return c->tx_off < c->tx_len;
}

/* Takes the packet of n bytes that was written to tx (or its error) and starts to send
 * it. */
int32_t tpp_mqtt_client_start(tpp_mqtt_client *c, int32_t n) {
    if (n < 0) {
        return n == TPP_LINK_E_BUFFER_TOO_SMALL ? TPP_LINK_E_TOO_LARGE : n;
    }
    c->tx_len = (uint32_t)n;
    c->tx_off = 0u;
    c->sent_ms = tpp_os_now_ms();
    return tpp_mqtt_io_write(c);
}

/// The next packet identifier: not 0, and not one that waits for a PUBACK. @param c the
/// client @return the identifier, 1 to 65535
static uint32_t new_id(tpp_mqtt_client *c) {
    for (;;) {
        uint32_t id = c->next_id == 0u ? 1u : c->next_id;
        c->next_id = (uint16_t)(id == 65535u ? 1u : id + 1u);
        int used = 0;
        for (uint32_t i = 0u; i < c->n_inflight; i++) {
            used |= c->inflight[i] == id;
        }
        if (!used) {
            return id;
        }
    }
}

/** Port connect: dials the broker and sends CONNECT; the session opens when CONNACK
 * arrives (state S_CONNECTING until then). @param u the client @param p the fields of the
 * CONNECT @return TPP_LINK_OK, BAD_STATE (one is open), INVALID_ARGUMENT, TOO_LARGE, or
 * the error of the dial */
static int32_t m_connect(void *u, const tpp_mqtt_params *p) {
    tpp_mqtt_client *c = u;
    if (c->state != S_CLOSED) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (p == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const int fd = tpp_mqtt_io_dial(p->broker);
    if (fd < 0) {
        return fd;
    }
    c->fd = fd;
    c->tx_len = c->tx_off = c->rx_len = c->rx_used = c->n_inflight = 0u;
    const int32_t n = tpp_mqtt_enc_connect(c->tx, c->cap, p);
    if (n < 0) {
        tpp_mqtt_client_shut(c);
        return n == TPP_LINK_E_BUFFER_TOO_SMALL ? TPP_LINK_E_TOO_LARGE : n;
    }
    c->tx_len = (uint32_t)n;
    c->keep_alive_ms = p->keep_alive_s * 1000u;
    c->state = S_CONNECTING;
    c->sent_ms = c->heard_ms = tpp_os_now_ms();
    c->ping_ms = 0u;
    return TPP_LINK_OK;
}

/** Port subscribe: sends SUBSCRIBE for one filter; WouldBlock while an earlier packet is
 * still being written. @param u the client @param filter the topic filter @param len the
 * bytes at filter @return TPP_LINK_OK, BAD_STATE, WOULD_BLOCK, TOO_LARGE, or the error of
 * the encoder or the write */
static int32_t m_subscribe(void *u, const uint8_t *filter, uint32_t len) {
    tpp_mqtt_client *c = u;
    if (c->state != S_OPEN) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (tpp_mqtt_client_busy(c)) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    return tpp_mqtt_client_start(
        c, tpp_mqtt_enc_subscribe(c->tx, c->cap, new_id(c), filter, len));
}

/** Port publish: sends one QoS 1 PUBLISH and keeps its id until the PUBACK; WouldBlock
 * while busy or while TPP_MQTT_CLIENT_INFLIGHT messages wait. @param u the client
 * @param topic the topic name @param tlen the bytes at topic @param payload the payload
 * @param plen the bytes at payload @param id receives the packet identifier @return
 * TPP_LINK_OK, BAD_STATE, WOULD_BLOCK, TOO_LARGE, INVALID_ARGUMENT or IO */
static int32_t m_publish(void *u, const uint8_t *topic, uint32_t tlen,
                         const uint8_t *payload, uint32_t plen, uint32_t *id) {
    tpp_mqtt_client *c = u;
    if (c->state != S_OPEN) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (tpp_mqtt_client_busy(c) || c->n_inflight >= TPP_MQTT_CLIENT_INFLIGHT) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    const uint32_t pid = new_id(c);
    const int32_t rc = tpp_mqtt_client_start(
        c, tpp_mqtt_enc_publish(c->tx, c->cap, pid, topic, tlen, payload, plen));
    if (rc == TPP_LINK_E_TOO_LARGE || rc == TPP_LINK_E_INVALID_ARGUMENT) {
        return rc;
    }
    c->inflight[c->n_inflight++] = (uint16_t)pid;
    *id = pid;
    return rc;
}

/** Port acknowledge: sends the PUBACK of message id. @param u the client @param id the
 * packet identifier of the message @return TPP_LINK_OK, BAD_STATE, WOULD_BLOCK or the
 * error of the write */
static int32_t m_ack(void *u, uint32_t id) {
    tpp_mqtt_client *c = u;
    if (c->state != S_OPEN) {
        return TPP_LINK_E_BAD_STATE;
    }
    return tpp_mqtt_client_busy(c)
               ? TPP_LINK_E_WOULD_BLOCK
               : tpp_mqtt_client_start(c, tpp_mqtt_enc_puback(c->tx, c->cap, id, 0u));
}

/** Port wait: waits for bytes until until_ms or the next keep-alive, whichever is first,
 * then reads and finishes a write that was cut short. @param u the client @param until_ms
 * the time to wake at, in now_ms (UINT64_MAX: for ever) @return TPP_LINK_OK */
static int32_t m_wait(void *u, uint64_t until_ms) {
    tpp_mqtt_client *c = u;
    const uint64_t t = tpp_os_now_ms();
    uint64_t due = until_ms;
    uint32_t total = 0u;
    const uint32_t off = c->rx_used;
    if (c->state == S_OPEN && c->keep_alive_ms != 0u) {
        const uint64_t k = c->ping_ms != 0u ? c->ping_ms + c->keep_alive_ms
                                            : c->sent_ms + c->keep_alive_ms / 2u;
        due = k < due ? k : due;
    }
    if (c->state == S_CONNECTING || tpp_mqtt_client_busy(c)) {
        due = t + 5u < due ? t + 5u : due; /* the sockets port waits for reading only */
    }
    if (c->state != S_CLOSED &&
        tpp_mqtt_frame(c->rx + off, c->rx_len - off, &total) == 1 &&
        total <= c->rx_len - off) {
        return TPP_LINK_OK; /* a packet is already here */
    }
    const int ms = due == UINT64_MAX             ? -1
                   : due <= t                    ? 0
                   : due - t > (uint64_t)INT_MAX ? INT_MAX
                                                 : (int)(due - t);
    tpp_mqtt_io_sleep(c->fd, c->wake, ms);
    return TPP_LINK_OK;
}

/** Port wake: wakes a wait from another task, when the client was given a signal.
 * @param u the client @return TPP_LINK_OK, or UNSUPPORTED when it has no signal */
static int32_t m_wake(void *u) {
    tpp_mqtt_client *c = u;
    if (c->wake == NULL) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    tpp_os_signal_wake(c->wake);
    return TPP_LINK_OK;
}

/** Port disconnect: sends DISCONNECT with reason when the session is open, then closes
 * the socket. @param u the client @param reason the reason code of the DISCONNECT */
static void m_disconnect(void *u, uint32_t reason) {
    tpp_mqtt_client *c = u;
    if (c->state == S_OPEN) {
        c->tx_len = (uint32_t)tpp_mqtt_enc_disconnect(c->tx, c->cap, reason);
        c->tx_off = 0u;
        (void)tpp_mqtt_io_write(c);
    }
    tpp_mqtt_client_shut(c);
}

/** Port close: closes the socket without a DISCONNECT. @param u the client */
static void m_close(void *u) {
    tpp_mqtt_client_shut((tpp_mqtt_client *)u);
}

int32_t tpp_mqtt_client_init(tpp_mqtt_client *c, uint8_t *buffer, uint32_t buffer_len,
                             tpp_os_signal *wake, tpp_mqtt_ops *ops) {
    if (c == NULL || buffer == NULL || ops == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (buffer_len / 2u < 64u) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    memset(c, 0, sizeof *c);
    c->cap = buffer_len / 2u;
    c->tx = buffer;
    c->rx = buffer + c->cap;
    c->wake = wake;
    c->fd = -1;
    c->next_id = 1u;
    *ops = (tpp_mqtt_ops){
        sizeof *ops, TPP_LINK_ABI_VERSION, c,      m_connect, m_subscribe,  m_publish,
        m_ack,       tpp_mqtt_client_next, m_wait, m_wake,    m_disconnect, m_close,
        now_ms};
    return TPP_LINK_OK;
}
