// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/mqtt/zephyr/mqtt.c
 * NOT RUN. The MQTT client port (link/platforms/stacks/mqtt/mqtt.h) over the MQTT library of Zephyr (zephyr/net/mqtt.h, CONFIG_MQTT_LIB and CONFIG_MQTT_VERSION_5_0), plain TCP
 * (MQTT_TRANSPORT_NON_SECURE), IPv4 "a.b.c.d:port". Written from zephyr/include/zephyr/net/mqtt.h of the tree under .toolchains; never linked, never run on a board. Syntax only:
 * see link/platforms/ports.md, "The MQTT ports". The header says that a QoS 1 PUBLISH is acknowledged by the application with mqtt_publish_qos1_ack (the sample
 * secure_mqtt_sensor_actuator does so in its event handler), so tpp_mqtt_ops.ack maps one to one and the PUBACK follows the hand-over. It mentions no outbox and no offline queue.
 * Read in subsys/net/lib/mqtt/mqtt_transport_socket_tcp.c of the tree: mqtt_connect does a plain zsock_connect on a blocking socket, so it returns when the TCP connection is up (the CONNACK is an event of mqtt_input); it also means that it waits for the TCP timeout if the broker does not answer.
 * @ingroup link_stacks */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/net/mqtt.h>
#include <zephyr/net/socket.h>

#include "link/platforms/stacks/mqtt/zephyr/mqtt_zephyr.h"
#include "tpp/link/codes.h"

/// The largest payload that is read: the unit size C of the driver is at most this.
#define PAYLOAD_MAX TPP_ZMQ_UNIT_MAX

/// The callback of the library: turns an event of Zephyr into one of the port; at most one is kept, because mqtt_input reads one packet. @param c the client of the library @param e the event of the library
static void on_event(struct mqtt_client *c, const struct mqtt_evt *e) {
    struct tpp_zmq *z = (struct tpp_zmq *)c->user_data;
    tpp_mqtt_event *o = &z->ev;
    memset(o, 0, sizeof *o);
    z->have_ev = 1;
    switch (e->type) {
        case MQTT_EVT_CONNACK: {
            const struct mqtt_connack_param *p = &e->param.connack;
            o->kind = TPP_MQTT_EV_CONNACK;
            o->connack.reason = e->result != 0 ? 0x80u : p->return_code;
            o->connack.receive_max = p->prop.receive_maximum, o->connack.max_packet = p->prop.maximum_packet_size;
            o->connack.max_qos = p->prop.maximum_qos, o->connack.wildcard = p->prop.wildcard_sub_available;
            o->connack.keep_alive = p->prop.server_keep_alive, o->connack.alias_max = p->prop.topic_alias_maximum;
            o->connack.present =
                (p->prop.rx.has_receive_maximum ? TPP_MQTT_HAS_RECEIVE_MAX : 0u) | (p->prop.rx.has_maximum_packet_size ? TPP_MQTT_HAS_MAX_PACKET : 0u) |
                (p->prop.rx.has_maximum_qos ? TPP_MQTT_HAS_MAX_QOS : 0u) | (p->prop.rx.has_wildcard_sub_available ? TPP_MQTT_HAS_WILDCARD : 0u) |
                (p->prop.rx.has_server_keep_alive ? TPP_MQTT_HAS_KEEP_ALIVE : 0u) | (p->prop.rx.has_topic_alias_maximum ? TPP_MQTT_HAS_ALIAS_MAX : 0u);
            break;
        }
        case MQTT_EVT_SUBACK:
            o->kind = TPP_MQTT_EV_SUBACK;
            o->reason = e->param.suback.return_codes.len > 0u ? e->param.suback.return_codes.data[0] : 0x80u;
            break;
        case MQTT_EVT_PUBACK:
            o->kind = TPP_MQTT_EV_PUBACK, o->id = e->param.puback.message_id, o->reason = e->param.puback.reason_code;
            break;
        case MQTT_EVT_PUBLISH: {
            const struct mqtt_publish_param *p = &e->param.publish;
            const uint32_t n = p->message.payload.len, t = p->message.topic.topic.size;
            if (n > PAYLOAD_MAX || t > TPP_ZMQ_TOPIC_MAX ||
                mqtt_readall_publish_payload(c, z->payload, n) < 0) { /* above the buffers: a loss, as the minimal client does */
                o->kind = TPP_MQTT_EV_LOST, o->reason = 0x95u;
                break;
            }
            memcpy(z->topic, p->message.topic.topic.utf8, t);
            o->kind = TPP_MQTT_EV_MESSAGE, o->id = p->message.topic.qos == MQTT_QOS_1_AT_LEAST_ONCE ? p->message_id : 0u;
            o->topic = z->topic, o->topic_len = t, o->payload = z->payload, o->payload_len = n;
            break;
        }
        case MQTT_EVT_DISCONNECT:
            o->kind = TPP_MQTT_EV_LOST, o->reason = e->param.disconnect.reason_code;
            break;
        default: /* PINGRESP and the QoS 2 events: nothing for the binding (the library counts the PINGRESP for mqtt_live) */
            z->have_ev = 0;
    }
}

/** Port connect: parses "a.b.c.d:port", sets up a client of Zephyr's MQTT library with the user, password and keep-alive of p, and starts the connection. @param u the client @param p the fields of the CONNECT @return TPP_LINK_OK, INVALID_ARGUMENT or IO */
static int32_t z_connect(void *u, const tpp_mqtt_params *p) {
    struct tpp_zmq *z = (struct tpp_zmq *)u;
    char host[16];
    const char *colon = p->broker == NULL ? NULL : strchr(p->broker, ':');
    if (colon == NULL || (size_t)(colon - p->broker) >= sizeof host) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memcpy(host, p->broker, (size_t)(colon - p->broker)), host[colon - p->broker] = '\0';
    memset(&z->broker, 0, sizeof z->broker);
    z->broker.sin_family = NET_AF_INET, z->broker.sin_port = net_htons((uint16_t)atoi(colon + 1));
    if (zsock_inet_pton(NET_AF_INET, host, &z->broker.sin_addr) != 1) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    mqtt_client_init(&z->client);
    z->client.user_data = z, z->client.evt_cb = on_event, z->client.broker = &z->broker;
    if (p->user != NULL) {
        z->user = (struct mqtt_utf8){(const uint8_t *)p->user, (uint32_t)strlen(p->user)}, z->client.user_name = &z->user;
    }
    if (p->password != NULL) {
        z->pass = (struct mqtt_utf8){p->password, p->password_len}, z->client.password = &z->pass;
    }
    z->client_id_str = (struct mqtt_utf8){(const uint8_t *)p->client_id, (uint32_t)strlen(p->client_id)};
    z->client.client_id = z->client_id_str;
    z->client.rx_buf = z->rx, z->client.rx_buf_size = sizeof z->rx, z->client.tx_buf = z->tx, z->client.tx_buf_size = sizeof z->tx;
    z->client.protocol_version = MQTT_VERSION_5_0, z->client.clean_session = 1, z->client.keepalive = (uint16_t)p->keep_alive_s;
    z->client.prop.session_expiry_interval = 0u,
    z->client.prop.receive_maximum = (uint16_t)p->receive_max; /* no will, no topic alias maximum: the defaults are 0 */
    z->client.transport.type = MQTT_TRANSPORT_NON_SECURE;
    z->have_ev = 0, z->next_id = 1u, z->sub_id = 1u;
    if (mqtt_connect(&z->client) != 0) {
        return TPP_LINK_E_IO;
    }
    z->fd.fd = z->client.transport.tcp.sock, z->fd.events = ZSOCK_POLLIN;
    return TPP_LINK_OK;
}

/** Port subscribe: one filter at QoS 1 with No Local and no retained messages. @param u the client @param filter the topic filter @param len the bytes at filter @return TPP_LINK_OK or IO */
static int32_t z_subscribe(void *u, const uint8_t *filter, uint32_t len) {
    struct tpp_zmq *z = (struct tpp_zmq *)u;
    const struct mqtt_topic t = {
        .topic = {filter, len}, .qos = MQTT_QOS_1_AT_LEAST_ONCE, .no_local = 1, .retain_as_published = 0, .retain_handling = MQTT_RH_2_DO_NOT_SEND};
    const struct mqtt_subscription_list l = {.list = &t, .list_count = 1, .message_id = z->sub_id++};
    return mqtt_subscribe(&z->client, &l) == 0 ? TPP_LINK_OK : TPP_LINK_E_IO;
}

/** Port publish: sends one QoS 1 message with the next message id (never 0), which goes to *id. @param u the client @param topic the topic name @param tn the bytes at topic @param payload the payload @param pn the bytes at payload @param id receives the message id @return TPP_LINK_OK, WOULD_BLOCK or IO */
static int32_t z_publish(void *u, const uint8_t *topic, uint32_t tn, const uint8_t *payload, uint32_t pn, uint32_t *id) {
    struct tpp_zmq *z = (struct tpp_zmq *)u;
    struct mqtt_publish_param p = {0};
    p.message.topic.topic = (struct mqtt_utf8){topic, tn}, p.message.topic.qos = MQTT_QOS_1_AT_LEAST_ONCE;
    p.message.payload = (struct mqtt_binstr){(uint8_t *)payload, pn};
    p.message_id = z->next_id = z->next_id == 0xFFFFu ? 1u : (uint16_t)(z->next_id + 1u); /* never 0 */
    const int rc = mqtt_publish(&z->client, &p);
    *id = p.message_id;
    return rc == 0 ? TPP_LINK_OK : rc == -EAGAIN || rc == -EWOULDBLOCK ? TPP_LINK_E_WOULD_BLOCK : TPP_LINK_E_IO;
}

/** Port acknowledge: sends the PUBACK of message id. @param u the client @param id the message id @return TPP_LINK_OK, WOULD_BLOCK or IO */
static int32_t z_ack(void *u, uint32_t id) {
    struct tpp_zmq *z = (struct tpp_zmq *)u;
    const struct mqtt_puback_param p = {.message_id = (uint16_t)id, .reason_code = 0};
    const int rc = mqtt_publish_qos1_ack(&z->client, &p);
    return rc == 0 ? TPP_LINK_OK : rc == -EAGAIN || rc == -EWOULDBLOCK ? TPP_LINK_E_WOULD_BLOCK : TPP_LINK_E_IO;
}

/** Port next event: reads the socket without waiting, turns a broken or silent connection into a LOST event, and gives the event that on_event kept; 1 with *event filled, else 0. @param u the client @param event receives the event @return 1 or 0 */
static int32_t z_next(void *u, tpp_mqtt_event *event) {
    struct tpp_zmq *z = (struct tpp_zmq *)u;
    if (!z->have_ev && z->client.transport.type == MQTT_TRANSPORT_NON_SECURE && z->fd.fd >= 0) {
        const int r = zsock_poll(&z->fd, 1, 0);
        if (r > 0 && (z->fd.revents & (ZSOCK_POLLERR | ZSOCK_POLLNVAL)) != 0) { /* the transport broke: no event came, so one is made */
            z->ev = (tpp_mqtt_event){.kind = TPP_MQTT_EV_LOST}, z->have_ev = 1, z->fd.fd = -1;
        } else if (r > 0 && mqtt_input(&z->client) < 0) { /* a closed or reset connection (the library also sent MQTT_EVT_DISCONNECT for some) */
            if (!z->have_ev) {
                z->ev = (tpp_mqtt_event){.kind = TPP_MQTT_EV_LOST}, z->have_ev = 1;
            }
            z->fd.fd = -1;
        } else if (r >= 0 && z->fd.fd >= 0 && mqtt_live(&z->client) == -ENOTCONN) { /* the keep-alive: sends PINGREQ when due */
            z->ev = (tpp_mqtt_event){.kind = TPP_MQTT_EV_LOST}, z->have_ev = 1, z->fd.fd = -1;
        }
    }
    if (!z->have_ev) {
        return 0;
    }
    *event = z->ev, z->have_ev = 0;
    return 1;
}

/** Port wait: polls the socket until until_ms; without a connection it sleeps at most 20 ms, so the loop can try again. @param u the client @param until_ms the time to wake at, in z_now (UINT64_MAX: for ever) @return TPP_LINK_OK */
static int32_t z_wait(void *u, uint64_t until_ms) {
    struct tpp_zmq *z = (struct tpp_zmq *)u;
    const int64_t left = (int64_t)until_ms - k_uptime_get();
    const int ms = until_ms == UINT64_MAX ? -1 : left < 0 ? 0 : left > 0x7FFFFFFF ? 0x7FFFFFFF : (int)left;
    if (z->fd.fd < 0) {
        k_msleep(ms < 0 || ms > 20 ? 20 : ms); /* no connection: the loop comes back for the next attempt */
    } else {
        zsock_poll(&z->fd, 1, ms);
    }
    return TPP_LINK_OK;
}

/** Port wake: not supported. @param u the client (unused) @return TPP_LINK_E_UNSUPPORTED */
static int32_t z_wake(void *u) {
    (void)u;
    return TPP_LINK_E_UNSUPPORTED; /* a k_poll_signal could be added; none is */
}

/** Port disconnect: sends DISCONNECT with reason and forgets the socket. @param u the client @param reason the reason code of the DISCONNECT */
static void z_disconnect(void *u, uint32_t reason) {
    struct tpp_zmq *z = (struct tpp_zmq *)u;
    const struct mqtt_disconnect_param p = {.reason_code = (enum mqtt_disconnect_reason_code)reason};
    (void)mqtt_disconnect(&z->client, &p);
    z->fd.fd = -1, z->have_ev = 0;
}

/** Port close: aborts the connection without a DISCONNECT. @param u the client */
static void z_close(void *u) {
    struct tpp_zmq *z = (struct tpp_zmq *)u;
    if (z->fd.fd >= 0) {
        (void)mqtt_abort(&z->client);
    }
    z->fd.fd = -1, z->have_ev = 0;
}

/** Port clock: milliseconds since the system started. @param u the client (unused) @return the milliseconds */
static uint64_t z_now(void *u) {
    (void)u;
    return (uint64_t)k_uptime_get();
}

void tpp_zmq_ops(struct tpp_zmq *z, tpp_mqtt_ops *ops) {
    memset(z, 0, sizeof *z);
    z->fd.fd = -1;
    *ops = (tpp_mqtt_ops){sizeof *ops, TPP_LINK_ABI_VERSION, z, z_connect, z_subscribe, z_publish, z_ack, z_next, z_wait, z_wake, z_disconnect, z_close, z_now};
}
