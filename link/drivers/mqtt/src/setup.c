// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/src/setup.c Starting a connection and the table of links; see
 * net.h and mqtt.h. @ingroup link_mqtt */
#include <stddef.h>
#include <string.h>

#include "link/drivers/mqtt/src/net.h"
#include "tpp/link/codes.h"

/** Whether a table of functions of the port is whole. @param p the table, or NULL @return
 * non-zero when it is whole, else 0 */
static int whole(const tpp_mqtt_ops *p) {
    return p != NULL && p->struct_size >= sizeof *p && p->connect != NULL &&
           p->subscribe != NULL && p->publish != NULL && p->ack != NULL &&
           p->next != NULL && p->wait != NULL && p->disconnect != NULL &&
           p->close != NULL && p->now_ms != NULL;
}

/** The checks that the first part of the options needs and the defaults; INVALID_ARGUMENT
 * or BUFFER_TOO_SMALL. @param o the options @param owned non-zero when the driver owns
 * the client (connect), 0 for use @return TPP_LINK_OK, or an error code as above */
static int32_t check(const tpp_link_mqtt_options *o, int owned) {
    const uint32_t unit = o->unit == 0u      ? TPP_LINK_MQTT_DEFAULT_UNIT
                          : o->unit > 65535u ? 65535u
                                             : o->unit,
                   slots = o->rx_slots == 0u ? 4u : o->rx_slots;
    if (o->struct_size < sizeof *o || o->net == NULL || !whole(o->port) ||
        o->ring == NULL || ((uintptr_t)o->ring & 7u) != 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (unit < TPP_LINK_MQTT_MIN_UNIT || slots > TPP_LINK_MQTT_MAX_INFLIGHT ||
        o->inflight > TPP_LINK_MQTT_MAX_INFLIGHT) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (o->ring_len < TPP_LINK_MQTT_RING(unit, slots)) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    if (owned ? o->broker == NULL : o->connack == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const char *prefix = o->prefix != NULL ? o->prefix : TPP_LINK_MQTT_DEFAULT_PREFIX;
    return tpp_link_mqtt_check_prefix((const uint8_t *)prefix, (uint32_t)strlen(prefix));
}

/** The host's list: every device valid; the table of links cleared. @param net the
 * connection @param o the options @return TPP_LINK_OK, or INVALID_ARGUMENT */
static int32_t host_list(tpp_link_mqtt_net *net, const tpp_link_mqtt_options *o) {
    if (o->links == NULL || o->max_links == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    for (uint32_t i = 0u; i < o->max_links; i++) {
        o->links[i] = NULL;
    }
    net->links = o->links;
    net->max_links = o->max_links;
    net->devices = o->devices;
    net->n_devices = o->n_devices;
    net->no_list = o->devices == NULL || o->n_devices == 0u;
    for (uint32_t i = 0u; !net->no_list && i < o->n_devices; i++) {
        if (o->devices[i] == NULL ||
            tpp_link_mqtt_check_device((const uint8_t *)o->devices[i],
                                       (uint32_t)strlen(o->devices[i])) != TPP_LINK_OK) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_mqtt_net_init(tpp_link_mqtt_net *net, const tpp_link_mqtt_options *o,
                               const char *device_id) {
    const int owned = o != NULL && o->connack == NULL;
    int32_t rc = o == NULL ? TPP_LINK_E_INVALID_ARGUMENT : check(o, owned);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    const char *prefix = o->prefix != NULL ? o->prefix : TPP_LINK_MQTT_DEFAULT_PREFIX;
    memset(net, 0, sizeof *net);
    net->device = device_id != NULL;
    net->client_id = o->client_id != NULL ? o->client_id : device_id;
    if (net->client_id == NULL || net->client_id[0] == '\0') {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (net->device) {
        net->links = &net->one;
        net->max_links = 1u;
    } else {
        rc = host_list(net, o);
        if (rc != TPP_LINK_OK) {
            return rc;
        }
    }
    net->port = o->port;
    net->broker = o->broker;
    net->user = o->user;
    net->password = o->password;
    net->password_len = o->password_len;
    net->owned = owned != 0;
    net->ring = o->ring;
    net->unit = o->unit == 0u      ? TPP_LINK_MQTT_DEFAULT_UNIT
                : o->unit > 65535u ? 65535u
                                   : o->unit;
    net->slots = o->rx_slots == 0u ? 4u : o->rx_slots;
    net->inflight_cfg = o->inflight == 0u ? 16u : o->inflight;
    net->keep_alive_s = o->keep_alive_s == 0u ? 60u : o->keep_alive_s;
    net->wait_min = o->reconnect_min_ms == 0u ? 1000u : o->reconnect_min_ms;
    net->wait_max = o->reconnect_max_ms == 0u ? 60000u : o->reconnect_max_ms;
    net->wait_max = net->wait_max < net->wait_min ? net->wait_min : net->wait_max;
    net->wait_ms = net->wait_min;
    net->prefix_len = (uint32_t)strlen(prefix);
    memcpy(net->prefix, prefix, net->prefix_len);
    net->on_unknown = o->on_unknown;
    net->on_unknown_user = o->on_unknown_user;
    net->state = TPP_MQTT_NET_IDLE;
    return TPP_LINK_OK;
}

int32_t tpp_link_mqtt_attach(tpp_link_mqtt_net *net, tpp_link_mqtt_link *link,
                             const char *device_id) {
    const uint32_t n = device_id == NULL ? 0u : (uint32_t)strlen(device_id);
    uint32_t topic_len = 0u, slot = net->max_links;
    if (link == NULL || device_id == NULL || n > TPP_LINK_MQTT_DEVICE_MAX ||
        tpp_link_mqtt_check_device((const uint8_t *)device_id, n) != TPP_LINK_OK) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (!net->device && !net->no_list) {
        uint32_t i = 0u;
        while (i < net->n_devices && (strlen(net->devices[i]) != n ||
                                      memcmp(net->devices[i], device_id, n) != 0)) {
            i++;
        }
        if (i == net->n_devices) {
            return TPP_LINK_E_INVALID_ARGUMENT; /* a host with a list serves the devices
                                                   of the list */
        }
    }
    for (uint32_t i = 0u; i < net->max_links; i++) {
        if (net->links[i] == NULL) {
            if (slot == net->max_links) {
                slot = i;
            }
        } else if (net->links[i]->id_len == n &&
                   memcmp(net->links[i]->id, device_id, n) == 0) {
            return TPP_LINK_E_BAD_STATE;
        }
    }
    if (slot == net->max_links) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    memset(link, 0, sizeof *link);
    if (tpp_link_mqtt_topic(
            net->prefix, net->prefix_len, (const uint8_t *)device_id, n,
            net->device ? TPP_LINK_MQTT_FROM_DEVICE : TPP_LINK_MQTT_TO_DEVICE,
            link->topic, TPP_LINK_MQTT_TOPIC_MAX, &topic_len) != TPP_LINK_OK) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    link->net = net;
    link->id_len = n;
    memcpy(link->id, device_id, n);
    link->topic_len = topic_len;
    net->links[slot] = link;
    net->n_links++;
    if (net->state == TPP_MQTT_NET_UP) {
        (void)tpp_link_mqtt_net_link_up(
            net, link); /* a link made while the connection is up is up at once */
    }
    return TPP_LINK_OK;
}

void tpp_link_mqtt_detach(tpp_link_mqtt_net *net, tpp_link_mqtt_link *link) {
    for (uint32_t i = 0u; i < net->max_links; i++) {
        if (net->links[i] != link) {
            continue;
        }
        tpp_link_mqtt_discard(net, link);
        net->links[i] = NULL;
        net->n_links--;
        link->net = NULL;
        link->up = link->up_event = link->down_event = 0u;
    }
}
