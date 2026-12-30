// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/src/link.c The transport operations and the hooks of a link of
 * the MQTT driver (spec.md 4.7 "One unit per PUBLISH", "Duplicates"); see mqtt.h and
 * net.h. @ingroup link_mqtt */
#include <stddef.h>
#include <string.h>

#include "link/drivers/mqtt/src/net.h"
#include "tpp/link/codes.h"

TPP_LINK_STATIC_ASSERT(
    sizeof(tpp_link_mqtt_link *) <= TPP_LINK_CONN_SLOT_BYTES,
    "the pointer to the link of the MQTT driver fits the slot of a conn");

/** The link that a conn holds: the slot keeps a pointer to the caller's link. @param slot
 * the conn's slot @return the link */
static tpp_link_mqtt_link *link_of(void *slot) {
    tpp_link_mqtt_link *l;
    memcpy((void *)&l, slot, sizeof(tpp_link_mqtt_link *));
    return l;
}

/** Conn send: publishes one unit on the device's topic; WouldBlock while the broker's
 * in-flight window is full. @param user the conn's slot @param unit the unit @param len
 * its bytes @return TPP_LINK_OK, WOULD_BLOCK, or an error code */
static int32_t send_unit(void *user, const uint8_t *unit, uint32_t len) {
    tpp_link_mqtt_link *l = link_of(user);
    tpp_link_mqtt_net *net = l->net;
    const tpp_mqtt_ops *p;
    uint32_t id = 0u;
    if (net == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    tpp_link_mqtt_net_pass(net);
    if (l->up == 0u ||
        l->stale != 0u) { /* a unit of a connection that ended is never sent: the pump
                             holds it, and this answer discards it */
        l->stale = l->refused = 0u;
        net->stats.discarded++;
        return TPP_LINK_OK;
    }
    if (len == 0u || len > l->unit) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    l->refused = 1u;
    if (net->n_out >= net->n_limit) {
        return TPP_LINK_E_WOULD_BLOCK; /* the send waits for a free place: it neither
                                          skips the unit nor sends it out of turn */
    }
    p = net->port;
    const int32_t rc = p->publish(p->user, l->topic, l->topic_len, unit, len, &id);
    if (rc == TPP_LINK_OK) {
        net->n_out++;
        l->refused = 0u;
        return TPP_LINK_OK;
    }
    return rc == TPP_LINK_E_TOO_LARGE ? TPP_LINK_E_INVALID_ARGUMENT
                                      : TPP_LINK_E_WOULD_BLOCK;
}

/** Conn receive: takes one unit that arrived on the device's topic, if there is one.
 * @param user the conn's slot @param buf receives the unit @param cap its bytes
 * @param len receives the unit's length, 0 for none @return as tpp_link_mqtt_take */
static int32_t receive_unit(void *user, uint8_t *buf, uint32_t cap, uint32_t *len) {
    tpp_link_mqtt_link *l = link_of(user);
    *len = 0u;
    if (l->net == NULL) {
        return TPP_LINK_OK;
    }
    tpp_link_mqtt_net_pass(l->net);
    return tpp_link_mqtt_take(l->net, l, buf, cap, len);
}

/** Conn events: lets the client read and write, then reports a DOWN or an UP that is due;
 * 1 with *ev filled, 0 when there is none. @param slot the conn's slot @param ev receives
 * the event @return 1 for an event, else 0 */
static int32_t events(void *slot, tpp_link_conn_event *ev) {
    tpp_link_mqtt_link *l = link_of(slot);
    if (l->net == NULL) {
        return 0;
    }
    tpp_link_mqtt_net_pass(l->net);
    if (l->down_event != 0u) {
        l->down_event = 0u;
        ev->kind = TPP_LINK_CONN_DOWN;
        ev->unit = 0u;
        return 1;
    }
    if (l->up_event != 0u && l->up != 0u) {
        l->up_event = 0u;
        ev->kind = TPP_LINK_CONN_UP;
        ev->unit = l->unit;
        return 1;
    }
    return 0;
}

int32_t tpp_link_mqtt_net_wait(tpp_link_mqtt_net *net, uint64_t until_ms) {
    const tpp_mqtt_ops *p = net->port;
    if (tpp_link_mqtt_pending(net) != 0) {
        return TPP_LINK_OK; /* a unit in hand, or an UP or a DOWN to report: the next step
                               takes it, nothing is to be waited for (api.md section 7.1)
                             */
    }
    if (net->state == TPP_MQTT_NET_IDLE) {
        until_ms = 0u; /* an attempt is due now */
    }
    if (net->state == TPP_MQTT_NET_WAIT && net->retry_at_ms < until_ms) {
        until_ms = net->retry_at_ms;
    }
    return p->wait(p->user, until_ms);
}

/** Conn wait: waits on the client's socket until until_ms. @param slot the conn's slot
 * @param until_ms the latest time to return, in ms @return as tpp_link_mqtt_net_wait;
 * BAD_STATE for a link with no client */
static int32_t wait_hook(void *slot, uint64_t until_ms) {
    tpp_link_mqtt_net *net = link_of(slot)->net;
    return net == NULL ? TPP_LINK_E_BAD_STATE : tpp_link_mqtt_net_wait(net, until_ms);
}

/** Conn wake: wakes a wait from another task, when the MQTT port can. @param slot the
 * conn's slot @return the port's result, or UNSUPPORTED */
static int32_t wake_hook(void *slot) {
    tpp_link_mqtt_net *net = link_of(slot)->net;
    if (net == NULL || net->port->wake == NULL) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    return net->port->wake(net->port->user);
}

const tpp_link_conn_hooks tpp_link_mqtt_hooks = {
    sizeof(tpp_link_conn_hooks), TPP_LINK_ABI_VERSION, events, wait_hook, wake_hook};

void tpp_link_mqtt_ops(tpp_link_mqtt_link *link, tpp_link_transport_ops *ops) {
    const uint32_t flags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY |
                           TPP_LINK_T_ORDERED; /* RELIABLE is not set: the broker can take
                                                  a unit and drop it */
    *ops = (tpp_link_transport_ops){sizeof *ops,  TPP_LINK_ABI_VERSION, NULL, send_unit,
                                    receive_unit, link->net->unit,      flags};
}
