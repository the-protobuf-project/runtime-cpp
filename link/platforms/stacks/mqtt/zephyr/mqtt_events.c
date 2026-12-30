// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/zephyr/mqtt_events.c
 * NOT RUN. The events of the MQTT client port over the MQTT library of Zephyr (see
 * mqtt.c): the callback of the library keeps one event of the port at a time, and
 * tpp_mqtt_ops.next reads the socket without waiting, turns a broken or silent connection
 * into a LOST event and gives the event that was kept. Syntax only, as mqtt.c.
 * @ingroup link_stacks */
#include <errno.h>
#include <string.h>
#include <zephyr/net/mqtt.h>
#include <zephyr/net/socket.h>

#include "link/platforms/stacks/mqtt/zephyr/events.h"
#include "link/platforms/stacks/mqtt/zephyr/mqtt_zephyr.h"
#include "tpp/link/codes.h"

/// The largest payload that is read: the unit size C of the driver is at most this.
#define PAYLOAD_MAX TPP_ZMQ_UNIT_MAX

void tpp_zmq_on_event(struct mqtt_client *c, const struct mqtt_evt *e) {
    struct tpp_zmq *z = (struct tpp_zmq *)c->user_data;
    tpp_mqtt_event *o = &z->ev;
    memset(o, 0, sizeof *o);
    z->have_ev = 1;
    switch (e->type) {
        case MQTT_EVT_CONNACK: {
            const struct mqtt_connack_param *p = &e->param.connack;
            o->kind = TPP_MQTT_EV_CONNACK;
            o->connack.reason = e->result != 0 ? 0x80u : p->return_code;
            o->connack.receive_max = p->prop.receive_maximum,
            o->connack.max_packet = p->prop.maximum_packet_size;
            o->connack.max_qos = p->prop.maximum_qos,
            o->connack.wildcard = p->prop.wildcard_sub_available;
            o->connack.keep_alive = p->prop.server_keep_alive,
            o->connack.alias_max = p->prop.topic_alias_maximum;
            o->connack.present =
                (p->prop.rx.has_receive_maximum ? TPP_MQTT_HAS_RECEIVE_MAX : 0u) |
                (p->prop.rx.has_maximum_packet_size ? TPP_MQTT_HAS_MAX_PACKET : 0u) |
                (p->prop.rx.has_maximum_qos ? TPP_MQTT_HAS_MAX_QOS : 0u) |
                (p->prop.rx.has_wildcard_sub_available ? TPP_MQTT_HAS_WILDCARD : 0u) |
                (p->prop.rx.has_server_keep_alive ? TPP_MQTT_HAS_KEEP_ALIVE : 0u) |
                (p->prop.rx.has_topic_alias_maximum ? TPP_MQTT_HAS_ALIAS_MAX : 0u);
            break;
        }
        case MQTT_EVT_SUBACK:
            o->kind = TPP_MQTT_EV_SUBACK;
            o->reason = e->param.suback.return_codes.len > 0u
                            ? e->param.suback.return_codes.data[0]
                            : 0x80u;
            break;
        case MQTT_EVT_PUBACK:
            o->kind = TPP_MQTT_EV_PUBACK, o->id = e->param.puback.message_id,
            o->reason = e->param.puback.reason_code;
            break;
        case MQTT_EVT_PUBLISH: {
            const struct mqtt_publish_param *p = &e->param.publish;
            const uint32_t n = p->message.payload.len, t = p->message.topic.topic.size;
            if (n > PAYLOAD_MAX || t > TPP_ZMQ_TOPIC_MAX ||
                mqtt_readall_publish_payload(c, z->payload, n) <
                    0) { /* above the buffers: a loss, as the minimal client does */
                o->kind = TPP_MQTT_EV_LOST, o->reason = 0x95u;
                break;
            }
            memcpy(z->topic, p->message.topic.topic.utf8, t);
            o->kind = TPP_MQTT_EV_MESSAGE,
            o->id = p->message.topic.qos == MQTT_QOS_1_AT_LEAST_ONCE ? p->message_id : 0u;
            o->topic = z->topic, o->topic_len = t, o->payload = z->payload,
            o->payload_len = n;
            break;
        }
        case MQTT_EVT_DISCONNECT:
            o->kind = TPP_MQTT_EV_LOST, o->reason = e->param.disconnect.reason_code;
            break;
        default: /* PINGRESP and the QoS 2 events: nothing for the binding (the library
                    counts the PINGRESP for mqtt_live) */
            z->have_ev = 0;
    }
}

int32_t tpp_zmq_next(void *u, tpp_mqtt_event *event) {
    struct tpp_zmq *z = (struct tpp_zmq *)u;
    if (!z->have_ev && z->client.transport.type == MQTT_TRANSPORT_NON_SECURE &&
        z->fd.fd >= 0) {
        const int r = zsock_poll(&z->fd, 1, 0);
        if (r > 0 && (z->fd.revents & (ZSOCK_POLLERR | ZSOCK_POLLNVAL)) !=
                         0) { /* the transport broke: no event came, so one is made */
            z->ev = (tpp_mqtt_event){.kind = TPP_MQTT_EV_LOST}, z->have_ev = 1,
            z->fd.fd = -1;
        } else if (r > 0 && mqtt_input(&z->client) <
                                0) { /* a closed or reset connection (the library also
                                        sent MQTT_EVT_DISCONNECT for some) */
            if (!z->have_ev) {
                z->ev = (tpp_mqtt_event){.kind = TPP_MQTT_EV_LOST}, z->have_ev = 1;
            }
            z->fd.fd = -1;
        } else if (r >= 0 && z->fd.fd >= 0 &&
                   mqtt_live(&z->client) ==
                       -ENOTCONN) { /* the keep-alive: sends PINGREQ when due */
            z->ev = (tpp_mqtt_event){.kind = TPP_MQTT_EV_LOST}, z->have_ev = 1,
            z->fd.fd = -1;
        }
    }
    if (!z->have_ev) {
        return 0;
    }
    *event = z->ev, z->have_ev = 0;
    return 1;
}
