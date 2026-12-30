// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/src/connect.c The factories of the MQTT driver; see mqtt.h.
 * @ingroup link_mqtt */
#include <stddef.h>
#include <string.h>

#include "board.h"
#include "link/drivers/mqtt/src/net.h"
#include "tpp/link/codes.h"

TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_mqtt_link *) <= TPP_LINK_CONN_SLOT_BYTES,
                       "the pointer to the link fits the slot of a conn");

/** The close of a conn: a device that owns its client says goodbye (DISCONNECT 0x00); a
 * host link leaves the table and the connection stays. @param slot the conn's slot */
static void close_slot(void *slot) {
    tpp_link_mqtt_link *l;
    memcpy((void *)&l, slot, sizeof(tpp_link_mqtt_link *));
    tpp_link_mqtt_net *net = l->net;
    if (net == NULL) {
        return;
    }
    if (net->device) {
        if (net->owned && net->state != TPP_MQTT_NET_STOPPED &&
            net->state != TPP_MQTT_NET_IDLE && net->state != TPP_MQTT_NET_WAIT) {
            net->port->disconnect(net->port->user, 0u);
        }
        net->state = TPP_MQTT_NET_STOPPED;
    }
    tpp_link_mqtt_detach(net, l);
}

/** Binds the transport and the hooks of link in conn: the slot keeps the pointer to the
 * link. @param conn the conn @param link the link */
static void bind_link(tpp_link_conn *conn, tpp_link_mqtt_link *link) {
    tpp_link_transport_ops ops;
    tpp_link_mqtt_ops(link, &ops);
    ops.user = conn->slot.bytes;
    memcpy(conn->slot.bytes, (const void *)&link, sizeof(tpp_link_mqtt_link *));
    tpp_link_conn_bind(conn, &ops, close_slot,
                       1); /* closing the conn runs close_slot: a device ends, a host link
                              leaves the table, a borrowed client stays open */
    tpp_link_conn_hook(conn, &tpp_link_mqtt_hooks);
}

int32_t tpp_link_mqtt_device_attach(tpp_link_conn *conn, tpp_link_mqtt_link *link,
                                    const char *id, const tpp_link_mqtt_options *o) {
    int32_t rc = o == NULL || conn == NULL || link == NULL
                     ? TPP_LINK_E_INVALID_ARGUMENT
                     : tpp_link_mqtt_net_init(o->net, o, id);
    if (rc == TPP_LINK_OK) {
        rc = tpp_link_mqtt_attach(o->net, link, id);
    }
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (o->connack != NULL) {
        tpp_link_mqtt_net_borrowed(o->net, o->connack);
    }
    bind_link(conn, link);
    return TPP_LINK_OK;
}

int32_t tpp_link_mqtt_host_attach(tpp_link_conn *conn, tpp_link_mqtt_link *link,
                                  tpp_link_mqtt_net *net, const char *id) {
    const int32_t rc = conn == NULL || net == NULL || net->device
                           ? TPP_LINK_E_INVALID_ARGUMENT
                           : tpp_link_mqtt_attach(net, link, id);
    if (rc == TPP_LINK_OK) {
        bind_link(conn, link);
    }
    return rc;
}

/** The factories: begin (the unit of the options is the unit stated), attach, finish.
 * @param conn the conn to make @param o the options of a device, or NULL for a host link
 * @param net the client of a host link @param link the link @param id the device's id
 * @param c the link's config @param m the caller memory @param n its bytes @return
 * TPP_LINK_OK, or an error code */
static int32_t make(tpp_link_conn *conn, const tpp_link_mqtt_options *o,
                    tpp_link_mqtt_net *net, tpp_link_mqtt_link *link, const char *id,
                    const tpp_link_config *c, void *m, uint32_t n) {
    const uint32_t unit = o == NULL || o->unit == 0u ? TPP_LINK_MQTT_DEFAULT_UNIT
                          : o->unit > 65535u         ? 65535u
                                                     : o->unit;
    uint32_t lacking = 0u;
    if (conn == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    int32_t rc = tpp_link_conn_begin(
        conn, c, net != NULL ? net->unit : unit,
        TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED,
        TPP_BOARD_NONCE, &lacking, m, n);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    rc = o != NULL ? tpp_link_mqtt_device_attach(conn, link, id, o)
                   : tpp_link_mqtt_host_attach(conn, link, net, id);
    return rc != TPP_LINK_OK ? tpp_link_conn_fail(conn, rc, NULL, 0u, NULL, 0)
                             : tpp_link_conn_finish(conn);
}

int32_t tpp_link_mqtt_device_connect(tpp_link_conn *conn, tpp_link_mqtt_link *link,
                                     const char *id, const tpp_link_mqtt_options *o,
                                     const tpp_link_config *c, void *m, uint32_t n) {
    return o == NULL || o->connack != NULL ? TPP_LINK_E_INVALID_ARGUMENT
                                           : make(conn, o, NULL, link, id, c, m, n);
}

int32_t tpp_link_mqtt_device_use(tpp_link_conn *conn, tpp_link_mqtt_link *link,
                                 const char *id, const tpp_link_mqtt_options *o,
                                 const tpp_link_config *c, void *m, uint32_t n) {
    return o == NULL || o->connack == NULL ? TPP_LINK_E_INVALID_ARGUMENT
                                           : make(conn, o, NULL, link, id, c, m, n);
}

int32_t tpp_link_mqtt_host_start(const tpp_link_mqtt_options *o) {
    const int32_t rc =
        o == NULL ? TPP_LINK_E_INVALID_ARGUMENT : tpp_link_mqtt_net_init(o->net, o, NULL);
    if (rc == TPP_LINK_OK && o->connack != NULL) {
        tpp_link_mqtt_net_borrowed(o->net, o->connack);
    }
    return rc;
}

int32_t tpp_link_mqtt_host_link(tpp_link_conn *conn, tpp_link_mqtt_link *link,
                                tpp_link_mqtt_net *net, const char *id,
                                const tpp_link_config *c, void *m, uint32_t n) {
    return net == NULL ? TPP_LINK_E_INVALID_ARGUMENT
                       : make(conn, NULL, net, link, id, c, m, n);
}

void tpp_link_mqtt_host_pump(tpp_link_mqtt_net *net) {
    if (net != NULL && !net->device) {
        tpp_link_mqtt_net_pass(net);
    }
}

int32_t tpp_link_mqtt_host_wait(tpp_link_mqtt_net *net, uint64_t until_ms) {
    return net == NULL || net->device ? TPP_LINK_E_INVALID_ARGUMENT
                                      : tpp_link_mqtt_net_wait(net, until_ms);
}

void tpp_link_mqtt_host_stop(tpp_link_mqtt_net *net) {
    if (net == NULL || net->device || net->state == TPP_MQTT_NET_STOPPED) {
        return;
    }
    if (net->state != TPP_MQTT_NET_IDLE && net->state != TPP_MQTT_NET_WAIT) {
        net->port->disconnect(net->port->user, 0u);
    }
    if (net->state == TPP_MQTT_NET_UP) {
        net->stats.downs++;
    }
    tpp_link_mqtt_net_down(net);
    net->state = TPP_MQTT_NET_STOPPED;
}

const tpp_link_mqtt_stats *tpp_link_mqtt_stats_of(const tpp_link_conn *conn) {
    if (conn == NULL || conn->hooks != &tpp_link_mqtt_hooks) {
        return NULL;
    }
    tpp_link_mqtt_link *l;
    memcpy((void *)&l, conn->slot.bytes, sizeof(tpp_link_mqtt_link *));
    return l->net == NULL ? NULL : &l->net->stats;
}
