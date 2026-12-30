// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/src/subscribe.c The SUBSCRIBEs of a connection: the filters
 * of 4.7 "Subscriptions"; see net.h. @ingroup link_mqtt */
#include <string.h>

#include "link/drivers/mqtt/src/net.h"
#include "tpp/link/codes.h"

/** The filter of the i-th SUBSCRIBE into out: a device's to-device topic, a listed
 * device's from-device topic, or the wildcard. Its length. @param net the connection
 * @param i the number of the SUBSCRIBE @param out receives the filter @return the
 * filter's length, 0 when it cannot be made */
static uint32_t filter(const tpp_link_mqtt_net *net, uint32_t i, uint8_t *out) {
    static const char kWild[] = "/+/from-device";
    uint32_t n = 0u, idn;
    const uint8_t *id;
    if (net->no_list) {
        memcpy(out, net->prefix, net->prefix_len);
        memcpy(out + net->prefix_len, kWild, sizeof kWild - 1u);
        return net->prefix_len + (uint32_t)sizeof kWild - 1u;
    }
    id = net->device ? net->links[0]->id : (const uint8_t *)net->devices[i];
    idn = net->device ? net->links[0]->id_len : (uint32_t)strlen(net->devices[i]);
    return tpp_link_mqtt_topic(
               net->prefix, net->prefix_len, id, idn,
               net->device ? TPP_LINK_MQTT_TO_DEVICE : TPP_LINK_MQTT_FROM_DEVICE, out,
               TPP_LINK_MQTT_TOPIC_MAX, &n) == TPP_LINK_OK
               ? n
               : 0u;
}

int32_t tpp_link_mqtt_subscribe_all(tpp_link_mqtt_net *net) {
    const tpp_mqtt_ops *p = net->port;
    const uint32_t total = net->device || net->no_list ? 1u : net->n_devices;
    uint8_t f[TPP_LINK_MQTT_TOPIC_MAX + 16u];
    while (net->subs_sent < total) {
        const uint32_t n = filter(net, net->subs_sent, f);
        const int32_t rc = p->subscribe(p->user, f, n);
        if (rc == TPP_LINK_E_WOULD_BLOCK) {
            return TPP_LINK_OK;
        }
        if (rc != TPP_LINK_OK) {
            return rc;
        }
        net->subs_sent++;
    }
    return TPP_LINK_OK;
}
