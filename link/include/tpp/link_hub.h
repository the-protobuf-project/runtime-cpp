// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link_hub.h
 * The hub: several generated services on one link (generator.md section 12.13.3). The core has one set of callbacks, so the application cannot
 * give each service its own; the hub is the one owner of them. It keeps the services in a list, writes its own callbacks into the tpp_link_config
 * (tpp_link_hub_fill) and routes every message, call, item and event to the service that owns it. Everything is caller storage: no heap, no static
 * data, no capacity constant (the number of services is limited by memory only). The hub is not part of the core and not part of its ABI; the core
 * never includes this header. A service is generated code (X_link_attach calls tpp_link_hub_attach); the functions of tpp_link_hub_ops are its dispatch.
 *
 * The order of calls, with two generated services (names are those of the generator's example; each call returns TPP_LINK_OK or a negative code):
 *
 *   static tpp_link_hub hub;              // zero is the start state: no service, no hook, not frozen
 *   static thermo_link thermometer;       // the service objects are zero before attach; each holds a tpp_link_hub_node as its first member
 *   static device_link device;
 *   tpp_link_config cfg = { TPP_LINK_HEAD(tpp_link_config), .max_packet = 244, .mtu = 244, .channels = ACME_TABLE_CHANNELS_NEEDED };
 *
 *   tpp_link_hub_on_event(&hub, on_event, NULL);   // 1. the application's own events (optional), before fill
 *   thermo_link_attach(&hub, &thermometer);        // 2. every service, in any order, before the link exists
 *   device_link_attach(&hub, &device);
 *   tpp_link_hub_fill(&hub, &cfg);                 // 3. the table, the callbacks and cfg.user go into cfg; the hub is frozen
 *   tpp_link_udp_connect(&conn, "192.0.2.9:4001", &udp, &cfg, memory, sizeof memory);   // the core copies cfg: it may go away after this
 *   thermo_link_use(&thermometer, tpp_link_conn_link(&conn), &codecs);   // 4. after connect, each service learns the link
 *   for (;;) {                                     // 5. the loop: poll every service, and step again while a poll did something
 *       do { tpp_link_conn_step(&conn, now, &next_ms); } while (tpp_link_hub_poll(&hub, now) != 0);
 *       tpp_link_conn_wait(&conn, next_ms);
 *   }
 *
 * The hub, its services and the table must outlive the link: the core calls the hub for every callback until tpp_link_deinit. Nothing is locked: one
 * task runs attach, fill, the steps and the poll, as for every entry point of the core.
 * What each function refuses is INVALID_ARGUMENT unless it says otherwise, and a refusal changes nothing.
 * @ingroup link_abi */
#ifndef TPP_LINK_HUB_H
#define TPP_LINK_HUB_H

#include <stdint.h>

#include "tpp/link.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The numbers of one table, written by the table unit and compared by value: two services belong to one table when count, names digest and schema digest are equal. Write struct_size first. */
typedef struct tpp_link_table {
    uint32_t struct_size;                /**< sizeof(tpp_link_table) */
    uint32_t names_count;                /**< entries of the table, removed ones included: tpp_link_config.names_count */
    uint32_t names_digest;               /**< d(names_count): tpp_link_config.names_digest */
    uint32_t schema_digest;              /**< tpp_link_config.schema_digest */
    uint32_t channels_needed;            /**< the highest channel of the table plus one; for the application's tpp_link_config.channels (the hub never writes it) */
    uint32_t stream_window_needed;       /**< 0 when no live method streams; the hub raises stream_window by the services' own need, not by this */
    const uint32_t *prefix_digests;      /**< names_count + 1 entries d(0)..d(n), const (flash) */
    const uint8_t *codecs;               /**< the codec ids, most preferred first, const (flash) */
    uint32_t codecs_len;                 /**< entries at codecs, 1..8 */
    uint32_t reserved;                   /**< zero; keeps the count of uint32_t members even (no padding on 64 bits) */
} tpp_link_table;

/**
 * What the hub calls of a service; generated, const (flash). svc is the address of the service's tpp_link_hub_node, so the node is the first member of the
 * service object. A function may be NULL: it then answers as a service that does not own what it is asked (see each field). The functions run inside the core's
 * callbacks, so they may call only what a callback may call (api.md section 2). With the build option --//link:streaming=false the item functions are never called.
 */
typedef struct tpp_link_hub_ops {
    int32_t (*on_message)(void *svc, const tpp_link_message *m);   /**< a publish: TPP_LINK_E_UNKNOWN_ID when the id is not this service's (a removed one too); else its answer */
    int32_t (*on_request)(void *svc, const tpp_link_request *r);   /**< a call: TPP_LINK_E_UNKNOWN_ID as above; else its answer */
    int32_t (*on_item)(void *svc, const tpp_link_item *it);        /**< an ITEM at the callee: TPP_LINK_E_NOT_FOUND when no slot of this service holds (callee, call id); when no service holds it the hub answers NO_HANDLER */
    int32_t (*on_ritem)(void *svc, const tpp_link_item *it);       /**< an RITEM at the caller: TPP_LINK_E_NOT_FOUND when no slot holds (caller, call id) */
    int32_t (*owns)(void *svc, uint32_t call_id);                  /**< non-zero when a slot of this service holds (callee, call_id): the owner of a call event */
    void (*on_event)(void *svc, const tpp_link_event *e);          /**< a session event (every service gets it), or a call event of a call it owns */
    int32_t (*poll)(void *svc, uint64_t now_ms);                   /**< non-zero when it consumed or retried something (generator.md section 12.9) */
} tpp_link_hub_ops;

/** The two words each service object holds, as its first member; zero before attach. The hub owns them from attach on: next is the next service of the hub, ops its function table. */
typedef struct tpp_link_hub_node {
    struct tpp_link_hub_node *next;      /**< the next service of the hub, NULL for the last; private */
    const tpp_link_hub_ops *ops;         /**< NULL while the service is not attached; private */
} tpp_link_hub_node;

/** The hub; caller storage, all zero is the start state. Its fields are private: never read or write them by hand. */
typedef struct tpp_link_hub {
    const tpp_link_table *table;         /**< the table of the first service, NULL while there is none */
    tpp_link_hub_node *head;             /**< the first service; the list is in the order of attach */
    /** @{ */ uint32_t window, frozen;             /**< the highest stream_window a service needs; non-zero after tpp_link_hub_fill */ /** @} */
    void (*hook)(void *user, const tpp_link_event *e);   /**< the application's event hook, or NULL */
    void *hook_user;                     /**< passed to hook */
} tpp_link_hub;

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_table) == 48 && sizeof(tpp_link_hub) == 40, "table is 48 and hub 40 bytes on 64 bits");
#elif UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_table) == 40 && sizeof(tpp_link_hub) == 24, "table is 40 and hub 24 bytes on 32 bits");
#endif

/**
 * Stores the application's own event hook: the hub calls fn(user, e) last, after the services, once for every event of the core (session events and call events,
 * also those no service owns), so the application keeps its events although the config's on_event is the hub's. Before tpp_link_hub_fill. Refuses a NULL hub or
 * fn, a frozen hub and a hook that is already stored.
 @param hub the hub @param fn the hook, or NULL @param user passed to fn @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_hub_on_event(tpp_link_hub *hub, void (*fn)(void *user, const tpp_link_event *e), void *user);

/**
 * Puts a service in the list of the hub; the generated X_link_attach calls it, the application does not. node is the zeroed node of the service, ops its const function
 * table, stream_window_needed its own need (0 when it has no streaming member). The order of the calls does not matter: an id belongs to one service. The first service fixes
 * the table; the hub keeps its address, so the table must outlive the link. Refuses a NULL argument, a node that is already attached (here or to another hub), a frozen hub,
 * a table whose struct_size is too small, and a table of other numbers than the first service's (names_count, names_digest or schema_digest differ).
 @param hub the hub @param node the node of the service, kept by the hub @param table the name table of the service @param ops the service's handlers @param stream_window_needed the stream window the service needs, 0 for none @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_hub_attach(tpp_link_hub *hub, tpp_link_hub_node *node, const tpp_link_table *table, const tpp_link_hub_ops *ops, uint32_t stream_window_needed);

/**
 * Writes the hub into cfg and freezes the hub: names_count, names_digest, names_prefix_digests, schema_digest, codecs and codecs_len from the table; on_message, on_request, on_item, on_ritem
 * and on_event of the hub; cfg->user = hub; stream_window raised to the highest need of the attached services, never lowered. Every other field is the caller's and stays (channels,
 * max_message, the limits: the table says what they need). In a build without streaming on_item, on_ritem and the window are left alone. May run again, also on another config,
 * and writes the same numbers. Refuses, with cfg untouched, a NULL hub or cfg, a hub with no service, and a cfg that already has on_message, on_request, on_item, on_ritem, on_event
 * or user. TPP_LINK_E_ABI_MISMATCH, also with cfg untouched: a cfg of another major version, or whose struct_size does not cover the fields the hub writes.
 @param hub the hub @param cfg the configuration to fill @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_hub_fill(tpp_link_hub *hub, tpp_link_config *cfg);

/** Runs the poll of every service, always all of them, in the order of attach. Returns 1 when any of them returned non-zero (it consumed or retried: step the link again), else 0; 0 for a NULL hub. @param hub the hub @param now_ms the time now, in ms @return 1 when a service did some work, else 0 */
int32_t tpp_link_hub_poll(tpp_link_hub *hub, uint64_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_HUB_H */
