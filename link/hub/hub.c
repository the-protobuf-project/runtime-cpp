// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/hub/hub.c
 * The hub of tpp/link_hub.h: the list of services, the fill of the config, and the
 * routing functions that fill installs as the callbacks of the core. No allocation, no
 * static data that changes: the routing functions are static and take the hub as their
 * user pointer.
 * @ingroup link_hub */
#include "tpp/link_hub.h"

#include <stddef.h>

#include "tpp/link/core/options.h"

/** True when the struct of the caller covers field f of type T: offset plus size is
 * inside struct_size (the rule of the core's TPP_LINK_HAS, which is private to the core).
 */
#define HAS(s, T, f) \
    ((uint32_t)(offsetof(T, f) + sizeof(((const T *)0)->f)) <= (s)->struct_size)

/**
 * Defines the routing function NAME for the callback of the core with the argument type
 * ARG: it asks the service ops->OP of each service in turn, the first answer other than
 * SKIP wins, and END is the answer when none took it. A NULL function of a service counts
 * as the answer SKIP.
 */
#define ROUTE(NAME, ARG, OP, SKIP, END)                                  \
    static int32_t NAME(void *user, const ARG *a) {                      \
        const tpp_link_hub *hub = (const tpp_link_hub *)user;            \
        tpp_link_hub_node *n;                                            \
        for (n = hub->head; n != NULL; n = n->next) {                    \
            int32_t rc = n->ops->OP != NULL ? n->ops->OP(n, a) : (SKIP); \
            if (rc != (SKIP)) {                                          \
                return rc;                                               \
            }                                                            \
        }                                                                \
        return (END);                                                    \
    }

/* The routing functions that ROUTE writes, file-local: not in the docs. */
/** @cond */
ROUTE(route_message, tpp_link_message, on_message, TPP_LINK_E_UNKNOWN_ID,
      TPP_LINK_E_UNKNOWN_ID)
ROUTE(route_request, tpp_link_request, on_request, TPP_LINK_E_UNKNOWN_ID,
      TPP_LINK_E_UNKNOWN_ID)
#if TPP_LINK_STREAMING
/* No service holds the call: NO_HANDLER, the answer of a core with no handler (ACK status
 * NO_HANDLER); NOT_FOUND would be counted as a bad result and answered MALFORMED. */
ROUTE(route_item, tpp_link_item, on_item, TPP_LINK_E_NOT_FOUND, TPP_LINK_E_NO_HANDLER)
ROUTE(route_ritem, tpp_link_item, on_ritem, TPP_LINK_E_NOT_FOUND, TPP_LINK_E_NO_HANDLER)
#endif
/** @endcond */

/** The service that holds (callee, call_id), or NULL: the first whose owns says so.
 * @param hub the hub @param call_id the call's id @return the service, or NULL */
static tpp_link_hub_node *owner(const tpp_link_hub *hub, uint32_t call_id) {
    tpp_link_hub_node *n;
    for (n = hub->head; n != NULL; n = n->next) {
        if (n->ops->owns != NULL && n->ops->owns(n, call_id) != 0) {
            return n;
        }
    }
    return NULL;
}

/** The event callback of the core: a call event to its owner (arg is the call id), any
 * other event to every service, then the hook of the application, last, once. @param user
 * the hub @param e the event */
static void route_event(void *user, const tpp_link_event *e) {
    const tpp_link_hub *hub = (const tpp_link_hub *)user;
    tpp_link_hub_node *n;
    if (e->code >= (uint32_t)TPP_LINK_EV_CALL_CANCELLED &&
        e->code <= (uint32_t)TPP_LINK_EV_STREAM_FAILED) {
        n = owner(hub, (uint32_t)e->arg);
        if (n != NULL && n->ops->on_event != NULL) {
            n->ops->on_event(n, e);
        }
    } else {
        for (n = hub->head; n != NULL; n = n->next) {
            if (n->ops->on_event != NULL) {
                n->ops->on_event(n, e);
            }
        }
    }
    if (hub->hook != NULL) {
        hub->hook(hub->hook_user, e);
    }
}

int32_t tpp_link_hub_on_event(tpp_link_hub *hub,
                              void (*fn)(void *user, const tpp_link_event *e),
                              void *user) {
    if (hub == NULL || fn == NULL || hub->frozen != 0u || hub->hook != NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    hub->hook = fn;
    hub->hook_user = user;
    return TPP_LINK_OK;
}

/** True when the table of a service has the numbers of the table of the hub (the digests
 * cover the name and the types of every entry, so equal numbers are one table). @param a
 * the table of the service @param b the table of the hub @return non-zero when they are
 * one table, else 0 */
static int same_table(const tpp_link_table *a, const tpp_link_table *b) {
    return a == b ||
           (a->names_count == b->names_count && a->names_digest == b->names_digest &&
            a->schema_digest == b->schema_digest);
}

int32_t tpp_link_hub_attach(tpp_link_hub *hub, tpp_link_hub_node *node,
                            const tpp_link_table *table, const tpp_link_hub_ops *ops,
                            uint32_t stream_window_needed) {
    tpp_link_hub_node **at;
    if (hub == NULL || node == NULL || table == NULL || ops == NULL ||
        hub->frozen != 0u || node->ops != NULL ||
        !HAS(table, tpp_link_table, codecs_len) ||
        (hub->table != NULL && !same_table(table, hub->table))) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (hub->table == NULL) {
        hub->table = table;
    }
    if (stream_window_needed > hub->window) {
        hub->window = stream_window_needed;
    }
    node->next = NULL;
    node->ops = ops;
    for (at = &hub->head; *at != NULL;
         at = &(*at)->next) { /* the list is in the order of attach */
    }
    *at = node;
    return TPP_LINK_OK;
}

/** True when cfg holds a callback or user that the hub is to write: nothing is replaced
 * silently. The item handlers are looked at only where the struct of the caller has them.
 * @param cfg the configuration @return non-zero when one is taken, else 0 */
static int taken(const tpp_link_config *cfg) {
    return cfg->on_message != NULL || cfg->on_request != NULL || cfg->on_event != NULL ||
           cfg->user != NULL ||
           (HAS(cfg, tpp_link_config, on_ritem) &&
            (cfg->on_item != NULL || cfg->on_ritem != NULL));
}

int32_t tpp_link_hub_fill(tpp_link_hub *hub, tpp_link_config *cfg) {
    const tpp_link_table *t;
    if (hub == NULL || cfg == NULL || hub->head == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if ((cfg->abi_version >> 16) != (TPP_LINK_ABI_VERSION >> 16) ||
        !HAS(cfg, tpp_link_config, codecs_len) ||
        (TPP_LINK_STREAMING && !HAS(cfg, tpp_link_config, on_ritem))) {
        return TPP_LINK_E_ABI_MISMATCH; /* first: taken() reads the fields that the struct
                                           of the caller covers */
    }
    if (taken(cfg)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    t = hub->table;
    cfg->names_count = t->names_count;
    cfg->names_digest = t->names_digest;
    cfg->names_prefix_digests = t->prefix_digests;
    cfg->schema_digest = t->schema_digest;
    cfg->codecs = t->codecs;
    cfg->codecs_len = t->codecs_len;
    cfg->on_message = route_message;
    cfg->on_request = route_request;
    cfg->on_event = route_event;
    cfg->user = hub;
#if TPP_LINK_STREAMING
    cfg->on_item = route_item;
    cfg->on_ritem = route_ritem;
    if (hub->window > cfg->stream_window) {
        cfg->stream_window = hub->window;
    }
#endif
    hub->frozen = 1u;
    return TPP_LINK_OK;
}

int32_t tpp_link_hub_poll(tpp_link_hub *hub, uint64_t now_ms) {
    int32_t any = 0;
    tpp_link_hub_node *n;
    if (hub == NULL) {
        return 0;
    }
    for (n = hub->head; n != NULL; n = n->next) {
        if (n->ops->poll != NULL && n->ops->poll(n, now_ms) != 0) {
            any = 1;
        }
    }
    return any;
}
