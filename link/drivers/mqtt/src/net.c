// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/mqtt/src/net.c The connection to the broker: the attempts, the CONNACK, the SUBSCRIBEs, transport up and down (spec.md 4.7 "Transport up and down"); see net.h and docs/mqtt.md section 3. @ingroup link_mqtt */
#include <stddef.h>
#include <string.h>

#include "link/drivers/mqtt/src/net.h"
#include "tpp/link/codes.h"

#define REASON_PROTOCOL 0x82u     ///< The MQTT reason code Protocol Error.
#define REASON_TOO_LARGE 0x95u    ///< The MQTT reason code Packet too large.
#define REASON_QOS 0x9Bu          ///< The MQTT reason code QoS not supported.
#define REASON_TAKEN_OVER 0x8Eu   ///< The MQTT reason code Session taken over.
#define REASON_NO_WILDCARD 0xA2u  ///< The MQTT reason code Wildcard Subscriptions not supported.

/** Schedules the next attempt: the wait now, then twice as long up to the longest. A borrowed client is not asked again. @param net the connection @param now the time now, in ms */
static void retry(tpp_link_mqtt_net *net, uint64_t now) {
    if (!net->owned) {
        net->state = TPP_MQTT_NET_STOPPED;
        return;
    }
    net->retry_at_ms = now + net->wait_ms;
    net->wait_ms = net->wait_ms * 2u > net->wait_max ? net->wait_max : net->wait_ms * 2u;
    net->state = TPP_MQTT_NET_WAIT;
}

void tpp_link_mqtt_net_down(tpp_link_mqtt_net *net) {
    for (uint32_t i = 0u; i < net->max_links; i++) {
        tpp_link_mqtt_link *l = net->links[i];
        if (l == NULL) {
            continue;
        }
        if (l->up_event != 0u) {
            l->up_event = 0u; /* it never reached the link */
        } else if (l->up != 0u) {
            l->down_event = 1u;
        }
        l->up = 0u;
        if (l->refused != 0u) {
            l->stale = 1u; /* the pump holds a unit of the connection that ended */
        }
    }
    net->head = net->count = net->n_out = 0u;
}

/** The connection ended or must end: close it (with a DISCONNECT of reason code wire when say), tell the application the reason code told, tell the links, and try again.
   The two differ where 4.7 says so: a DISCONNECT of 0x00 and a told 0x95 (a unit below 20), a told code of the SUBACK. @param net the connection @param wire the reason code of the DISCONNECT @param told the reason code told to the application @param say non-zero to send a DISCONNECT, else the connection is closed @param now the time now, in ms */
static void fail_told(tpp_link_mqtt_net *net, uint32_t wire, uint32_t told, int say, uint64_t now) {
    const tpp_mqtt_ops *p = net->port;
    if (say) {
        p->disconnect(p->user, wire);
    } else {
        p->close(p->user);
    }
    if (net->state == TPP_MQTT_NET_UP) {
        net->stats.downs++;
    }
    net->stats.last_lost = told;
    tpp_link_mqtt_net_down(net);
    retry(net, now);
}

/** Fails the connection with reason, which is also the reason told to the links; say sends DISCONNECT to the broker first. @param net the connection @param reason the reason code @param say non-zero to send DISCONNECT @param now the time now, in ms */
static void fail(tpp_link_mqtt_net *net, uint32_t reason, int say, uint64_t now) {
    fail_told(net, reason, reason, say, now);
}

/** Stops for good: sends DISCONNECT, takes every link down and keeps reason as the reason of the stop. @param net the connection @param reason the reason of the stop, 0 is kept as 1 */
static void stop(tpp_link_mqtt_net *net, uint32_t reason) {
    const tpp_mqtt_ops *p = net->port;
    p->disconnect(p->user, 0u);
    if (net->state == TPP_MQTT_NET_UP) {
        net->stats.downs++;
    }
    net->stats.stopped = reason != 0u ? reason : 1u;
    tpp_link_mqtt_net_down(net);
    net->state = TPP_MQTT_NET_STOPPED;
}

int32_t tpp_link_mqtt_net_link_up(tpp_link_mqtt_net *net, tpp_link_mqtt_link *link) {
    uint32_t u = 0u;
    const int32_t rc = tpp_link_mqtt_unit_size(net->unit, net->has_max_packet != 0u, net->max_packet, link->topic_len, 1u, &u);
    if (rc != TPP_LINK_OK) {
        net->stats.unit_down++;
        return rc;
    }
    link->unit = u;
    link->up = link->up_event = 1u;
    return TPP_LINK_OK;
}

/** The session with the broker is up: counts it, resets the reconnect wait, and brings each link up (a device whose link cannot come up fails the connection). @param net the connection @param now the time now, in ms */
static void go_up(tpp_link_mqtt_net *net, uint64_t now) {
    net->state = TPP_MQTT_NET_UP;
    net->stats.connects++;
    net->wait_ms = net->wait_min;
    for (uint32_t i = 0u; i < net->max_links; i++) {
        if (net->links[i] == NULL || tpp_link_mqtt_net_link_up(net, net->links[i]) == TPP_LINK_OK) {
            continue;
        }
        if (net->device) {
            fail_told(net, 0u, REASON_TOO_LARGE, 1, now); /* a unit below 20 bytes: DISCONNECT 0x00, the application told 0x95, tried again */
            return;
        }
    }
}

/** The CONNACK: a success with what 4.7 needs, else the connection ends. @param net the connection @param c the CONNACK @param now the time now, in ms */
static void on_connack(tpp_link_mqtt_net *net, const tpp_mqtt_connack *c, uint64_t now) {
    uint32_t n = 0u;
    net->stats.last_connack = c->reason;
    if (c->reason != 0u) {
        fail(net, c->reason, 0, now);
        return;
    }
    if (tpp_link_mqtt_inflight((c->present & TPP_MQTT_HAS_RECEIVE_MAX) != 0u, c->receive_max, &n) != TPP_LINK_OK) {
        fail(net, REASON_PROTOCOL, 1, now);
        return;
    }
    if ((c->present & TPP_MQTT_HAS_MAX_QOS) != 0u && c->max_qos == 0u) {
        fail(net, REASON_QOS, 1, now);
        return;
    }
    if (net->no_list && (c->present & TPP_MQTT_HAS_WILDCARD) != 0u && c->wildcard == 0u) {
        stop(net, REASON_NO_WILDCARD);
        return;
    }
    net->n_limit = n < net->inflight_cfg ? n : net->inflight_cfg;
    net->has_max_packet = (c->present & TPP_MQTT_HAS_MAX_PACKET) != 0u;
    net->max_packet = c->max_packet;
    net->subs_sent = net->subs_acked = net->n_out = 0u;
    net->state = TPP_MQTT_NET_SUBSCRIBING;
}

/** Handles one event of the MQTT port: CONNACK, SUBACK, PUBLISH, PUBACK, DISCONNECT or a lost connection. @param net the connection @param ev the event @param now the time now, in ms */
static void on_event(tpp_link_mqtt_net *net, const tpp_mqtt_event *ev, uint64_t now) {
    const uint32_t total = net->device || net->no_list ? 1u : net->n_devices;
    uint32_t r;
    switch (ev->kind) {
        case TPP_MQTT_EV_CONNACK:
            if (net->state != TPP_MQTT_NET_CONNECTING) {
                fail(net, REASON_PROTOCOL, 1, now); /* a second CONNACK */
            } else {
                on_connack(net, &ev->connack, now);
            }
            return;
        case TPP_MQTT_EV_SUBACK:
            if (net->state != TPP_MQTT_NET_SUBSCRIBING) { /* a SUBACK nobody asked for */
                fail(net, REASON_PROTOCOL, 1, now);
                return;
            }
            if (ev->reason != 1u) {
                net->stats.last_suback = ev->reason;
                if (net->no_list && ev->reason >= 0x80u) {
                    stop(net, ev->reason); /* the wildcard refused: DISCONNECT 0x00, told the SUBACK's own code, for good */
                } else {
                    fail_told(net, 0u, ev->reason, 1, now); /* DISCONNECT 0x00, told the SUBACK's own code, tried again */
                }
                return;
            }
            if (++net->subs_acked == total) {
                go_up(net, now);
            }
            return;
        case TPP_MQTT_EV_PUBACK:
            if (net->n_out > 0u) {
                net->n_out--;
            }
            if (ev->reason >= 0x80u) {
                net->stats.puback_failed++, net->stats.last_puback = ev->reason;
            }
            return;
        case TPP_MQTT_EV_MESSAGE:
            r = tpp_link_mqtt_route(net, ev);
            if (r != 0u) {
                fail(net, r, 1, now);
            }
            return;
        default: /* LOST */
            net->stats.last_lost = ev->reason;
            if (net->state == TPP_MQTT_NET_UP) {
                net->stats.downs++;
            }
            tpp_link_mqtt_net_down(net);
            if (ev->reason == REASON_TAKEN_OVER) { /* two holders of one identifier would take it from each other for ever */
                net->stats.stopped = ev->reason;
                net->state = TPP_MQTT_NET_STOPPED;
            } else {
                retry(net, now);
            }
    }
}

void tpp_link_mqtt_net_pass(tpp_link_mqtt_net *net) {
    const tpp_mqtt_ops *p = net->port;
    tpp_mqtt_event ev;
    const uint64_t now = p->now_ms(p->user);
    if (net->state == TPP_MQTT_NET_WAIT && now >= net->retry_at_ms) {
        net->state = TPP_MQTT_NET_IDLE;
    }
    if (net->state == TPP_MQTT_NET_IDLE) {
        const tpp_mqtt_params prm = {sizeof prm,    TPP_LINK_ABI_VERSION, net->broker,       net->client_id, net->user,
                                     net->password, net->password_len,    net->keep_alive_s, net->slots};
        if (p->connect(p->user, &prm) == TPP_LINK_OK) {
            net->state = TPP_MQTT_NET_CONNECTING;
        } else {
            retry(net, now);
        }
    }
    while (net->state >= TPP_MQTT_NET_CONNECTING && net->state <= TPP_MQTT_NET_UP && p->next(p->user, &ev) == 1) {
        on_event(net, &ev, now);
    }
    if (net->state == TPP_MQTT_NET_SUBSCRIBING && tpp_link_mqtt_subscribe_all(net) != TPP_LINK_OK) {
        fail(net, 0u, 0, now);
    }
    if (net->state == TPP_MQTT_NET_UP) {
        tpp_link_mqtt_ack_advance(net);
    }
}

void tpp_link_mqtt_net_borrowed(tpp_link_mqtt_net *net, const tpp_mqtt_connack *connack) {
    net->state = TPP_MQTT_NET_CONNECTING;
    on_connack(net, connack, net->port->now_ms(net->port->user));
}
