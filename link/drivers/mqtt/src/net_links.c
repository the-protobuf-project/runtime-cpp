// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/src/net_links.c The links' side of the connection to the
 * broker: each link taken down when the connection ends, and one link brought up with its
 * unit size (spec.md 4.7 "Transport up and down"); see net.h. @ingroup link_mqtt */
#include <stddef.h>

#include "link/drivers/mqtt/src/net.h"
#include "tpp/link/codes.h"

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

int32_t tpp_link_mqtt_net_link_up(tpp_link_mqtt_net *net, tpp_link_mqtt_link *link) {
    uint32_t u = 0u;
    const int32_t rc = tpp_link_mqtt_unit_size(net->unit, net->has_max_packet != 0u,
                                               net->max_packet, link->topic_len, 1u, &u);
    if (rc != TPP_LINK_OK) {
        net->stats.unit_down++;
        return rc;
    }
    link->unit = u;
    link->up = link->up_event = 1u;
    return TPP_LINK_OK;
}
