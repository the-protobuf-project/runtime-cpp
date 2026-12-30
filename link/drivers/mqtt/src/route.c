// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/src/route.c The hand-over ring and the order of the PUBACKs
 * (spec.md 4.7 "One unit per PUBLISH"); see net.h. The PUBACK of a unit is sent after the
 * unit was handed to the link, in the order of arrival. @ingroup link_mqtt */
#include <stddef.h>
#include <string.h>

#include "link/drivers/mqtt/src/net.h"
#include "tpp/link/codes.h"

#define REASON_RECEIVE_MAXIMUM 0x93u  ///< The MQTT reason code Receive Maximum exceeded.

/** One entry of the ring: the unit follows the header. */
typedef struct entry {
    uint32_t len, link; /* the bytes of the unit; the place of its link in the table */
    uint16_t id;        /* the packet identifier to acknowledge (0: none) */
    uint8_t done,
        pad_[5]; /* handed out, or dropped: the PUBACK may go; keeps the size at 16 */
} entry;

/** The entry that is i places after the oldest. @param net the connection @param i the
 * places after the oldest @return the entry */
static entry *at(const tpp_link_mqtt_net *net, uint32_t i) {
    return (entry *)(void *)(net->ring + (size_t)((net->head + i) % net->slots) *
                                             TPP_LINK_MQTT_SLOT(net->unit));
}

void tpp_link_mqtt_ack_advance(tpp_link_mqtt_net *net) {
    const tpp_mqtt_ops *p = net->port;
    while (net->count > 0u && at(net, 0u)->done != 0u) {
        const uint32_t id = at(net, 0u)->id;
        if (id != 0u && p->ack(p->user, id) == TPP_LINK_E_WOULD_BLOCK) {
            return; /* the port is writing: the next pass sends it, still in order */
        }
        net->head = (net->head + 1u) % net->slots;
        net->count--;
    }
}

/** The place of the link of device id (n bytes) in the table, or max_links. @param net
 * the connection @param id the device's id @param n its bytes @return the place, or
 * max_links */
static uint32_t find(const tpp_link_mqtt_net *net, const uint8_t *id, uint32_t n) {
    for (uint32_t i = 0u; i < net->max_links; i++) {
        if (net->links[i] != NULL && net->links[i]->id_len == n &&
            memcmp(net->links[i]->id, id, n) == 0) {
            return i;
        }
    }
    return net->max_links;
}

uint32_t tpp_link_mqtt_route(tpp_link_mqtt_net *net, const tpp_mqtt_event *ev) {
    uint32_t off = 0u, n = 0u, at_link = net->max_links;
    const int ok = tpp_link_mqtt_parse_topic(
                       net->prefix, net->prefix_len, ev->topic, ev->topic_len,
                       net->device ? TPP_LINK_MQTT_TO_DEVICE : TPP_LINK_MQTT_FROM_DEVICE,
                       &off, &n) == TPP_LINK_OK;
    if (ok) {
        at_link = find(net, ev->topic + off, n);
        if (at_link == net->max_links && !net->device && net->on_unknown != NULL) {
            (void)net->on_unknown(net->on_unknown_user, ev->topic + off,
                                  n); /* the host may start the link now */
            at_link = find(net, ev->topic + off, n);
        }
    }
    const int keep =
        at_link != net->max_links && net->links[at_link]->up != 0u &&
        ev->payload_len > 0u &&
        ev->payload_len <= net->unit; /* a unit of zero bytes cannot be handed over: the
                                         transport interface uses 0 for none */
    if (!keep) {
        net->stats.ignored++;
    }
    if (!keep && ev->id == 0u) {
        return 0u; /* QoS 0 and nobody's: nothing to acknowledge, nothing to keep */
    }
    if (net->count >= net->slots) {
        return REASON_RECEIVE_MAXIMUM; /* more than the Receive Maximum that was sent: the
                                          broker is wrong */
    }
    entry *e = at(net, net->count);
    e->len = keep ? ev->payload_len : 0u;
    e->link = keep ? at_link : 0u;
    e->id = (uint16_t)ev->id;
    e->done = (uint8_t)(keep ? 0u : 1u);
    if (keep && ev->payload_len > 0u) {
        memcpy((uint8_t *)e + sizeof *e, ev->payload, ev->payload_len);
    }
    net->count++;
    tpp_link_mqtt_ack_advance(net);
    return 0u;
}

int tpp_link_mqtt_pending(const tpp_link_mqtt_net *net) {
    for (uint32_t i = 0u; i < net->count; i++) {
        if (at(net, i)->done == 0u) {
            return 1; /* a unit that no receive has taken: only a step hands it to the
                         link */
        }
    }
    for (uint32_t i = 0u; i < net->max_links; i++) {
        const tpp_link_mqtt_link *l = net->links[i];
        if (l != NULL && (l->down_event != 0u || (l->up_event != 0u && l->up != 0u))) {
            return 1; /* an event that the next events call gives */
        }
    }
    return 0;
}

int32_t tpp_link_mqtt_take(tpp_link_mqtt_net *net, tpp_link_mqtt_link *link, uint8_t *buf,
                           uint32_t cap, uint32_t *len) {
    uint32_t mine = net->max_links;
    *len = 0u;
    for (uint32_t i = 0u; i < net->max_links; i++) {
        mine = net->links[i] == link ? i : mine;
    }
    for (uint32_t i = 0u; i < net->count && mine != net->max_links; i++) {
        entry *e = at(net, i);
        if (e->done != 0u || e->link != mine) {
            continue;
        }
        if (cap < e->len) {
            return TPP_LINK_E_BUFFER_TOO_SMALL;
        }
        if (e->len > 0u) {
            memcpy(buf, (uint8_t *)e + sizeof *e, e->len);
        }
        *len = e->len;
        e->done = 1u;
        tpp_link_mqtt_ack_advance(net);
        return TPP_LINK_OK;
    }
    return TPP_LINK_OK;
}

void tpp_link_mqtt_discard(tpp_link_mqtt_net *net, const tpp_link_mqtt_link *link) {
    for (uint32_t m = 0u; m < net->max_links; m++) {
        if (net->links[m] != link) {
            continue;
        }
        for (uint32_t i = 0u; i < net->count; i++) {
            if (at(net, i)->link == m && at(net, i)->done == 0u) {
                at(net, i)->done = 1u;
            }
        }
    }
    tpp_link_mqtt_ack_advance(net);
}
