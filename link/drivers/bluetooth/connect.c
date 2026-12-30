// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/bluetooth/connect.c The factories of the Bluetooth driver; see connect.h. @ingroup link_bluetooth */
#include <string.h>

#include "board.h"
#include "link/drivers/bluetooth/binding.h"
#include "link/drivers/bluetooth/connect.h"
#include "link/drivers/bluetooth/hooks.h"

#define FACTS                                                            \
    (TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED | \
     TPP_LINK_T_RELIABLE)  ///< What the transport gives: unit boundaries, integrity, order and delivery.

/// The options used for NULL.
static const tpp_link_bluetooth_options kDefaults = {sizeof(tpp_link_bluetooth_options), TPP_LINK_ABI_VERSION, 0u, 0u, 0u, NULL};
/// The conn's hooks: events, wait and wake of the binding.
static const tpp_link_conn_hooks kHooks = {sizeof(tpp_link_conn_hooks), TPP_LINK_ABI_VERSION, tpp_bt_events, tpp_bt_wait, tpp_bt_wake};

/** Rounds n up to a multiple of 8. @param n the count @return n rounded up */
static uint32_t up8(uint32_t n) {
    return (n + 7u) & ~7u;
}

/** The options to use (NULL: the defaults); ABI_MISMATCH for a struct that is too small. @param given the caller's options, or NULL @param out receives the options to use @return TPP_LINK_OK, or ABI_MISMATCH */
static int32_t abi_of(const tpp_link_bluetooth_options *given, const tpp_link_bluetooth_options **out) {
    *out = given != NULL ? given : &kDefaults;
    return (*out)->struct_size < sizeof **out ? TPP_LINK_E_ABI_MISMATCH : TPP_LINK_OK;
}

/** The largest unit (the port's own limit included) and the queue's slots; UNSUPPORTED for a unit outside 20..514, INVALID_ARGUMENT for slots. @param given the caller's options, or NULL @param out receives the options to use @param max_unit receives the largest unit @param slots receives the queue's slots @return TPP_LINK_OK, or an error code as above */
static int32_t options_of(const tpp_link_bluetooth_options *given, const tpp_link_bluetooth_options **out, uint32_t *max_unit, uint32_t *slots) {
    const int32_t rc = abi_of(given, out);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    const uint32_t unit = (*out)->max_unit != 0u ? (*out)->max_unit : TPP_LINK_BLUETOOTH_DEFAULT_UNIT;
    const uint32_t n = (*out)->queue_slots != 0u ? (*out)->queue_slots : 8u;
    if (unit < TPP_BT_UNIT_MIN || unit > TPP_LINK_BLUETOOTH_MAX_UNIT) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    if (n < 2u || n > 64u || (n & (n - 1u)) != 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *max_unit = unit > TPP_BT_PORT_MAX_UNIT ? TPP_BT_PORT_MAX_UNIT : unit;
    *slots = n;
    return TPP_LINK_OK;
}

/** The memory of one binding: the binding, one unit with its head, and the hand-over queue of slots units, each part 8-aligned. @param max_unit the largest unit @param slots the queue's slots @return the bytes */
static uint32_t binding_bytes(uint32_t max_unit, uint32_t slots) {
    return up8((uint32_t)sizeof(tpp_bt_binding)) + up8(TPP_BT_HEAD + max_unit) + tpp_link_handover_memory_size(slots, TPP_BT_HEAD + max_unit);
}

uint32_t tpp_link_bluetooth_binding_size(const tpp_link_bluetooth_options *options) {
    const tpp_link_bluetooth_options *o = NULL;
    uint32_t unit = 0u, slots = 0u;
    return options_of(options, &o, &unit, &slots) == TPP_LINK_OK ? binding_bytes(unit, slots) : 0u;
}

/**
 * The link is made for the largest unit: the buffers hold what poll_send gives after a set_mtu up to it, and every connection starts at 20 anyway. A config.mtu
 * above the largest unit stays as it is, for the conn to refuse. *copy is the config to use; false when config cannot be read. @param config the caller's config @param unit the largest unit @param copy receives the config to use @return 1 when copy is filled, else 0
 */
static int widened(const tpp_link_config *config, uint32_t unit, tpp_link_config *copy) {
    if (config == NULL || config->struct_size < sizeof *config) {
        return 0;
    }
    *copy = *config;
    copy->mtu = config->mtu > unit ? config->mtu : unit;
    return 1;
}

uint32_t tpp_link_bluetooth_memory_size(const tpp_link_config *config, const tpp_link_bluetooth_options *options) {
    const tpp_link_bluetooth_options *o = NULL;
    uint32_t unit = 0u, slots = 0u;
    tpp_link_config wide;
    if (options_of(options, &o, &unit, &slots) != TPP_LINK_OK || !widened(config, unit, &wide)) {
        return 0u;
    }
    const uint32_t link = tpp_link_conn_memory_size(&wide);
    return link == 0u ? 0u : up8(link) + binding_bytes(unit, slots);
}

/** The close of a conn (the slot holds the binding): connect stops the stack; both unbind, so that no callback posts into memory that is being given back. @param state the conn's slot */
static void close_slot(void *state) {
    tpp_bt_binding *b = tpp_bt_of(state);
    if (b != NULL) {
        if (b->owns != 0u) {
            tpp_bt_port_stop(b->port);
        }
        (void)tpp_bt_port_bind(b->port, NULL);
        tpp_os_signal_deinit(&b->sink.signal);
        memset(b, 0, sizeof *b);
    }
}

/** Connect: the service, the binding, then the stack; the first refusal undoes what went before. IO gives the stack's own code to os_error. @param b the binding @param name the advertised name @param o the options @return TPP_LINK_OK, or the first refusal */
static int32_t take_stack(tpp_bt_binding *b, const char *name, const tpp_link_bluetooth_options *o) {
    int32_t rc = tpp_bt_port_register(b->port, o->encrypted != 0u ? 1u : 0u);
    if (rc == TPP_LINK_OK) {
        rc = tpp_bt_port_bind(b->port, &b->sink);
    }
    if (rc == TPP_LINK_OK) {
        rc = tpp_bt_port_start(b->port, name);
        if (rc != TPP_LINK_OK) {
            (void)tpp_bt_port_bind(b->port, NULL);
        }
    }
    if (rc == TPP_LINK_E_IO && o->os_error != NULL) {
        *o->os_error = tpp_bt_port_error(b->port);
    }
    return rc;
}

int32_t tpp_link_bluetooth_attach(tpp_link_conn *conn, tpp_bt_port *stack, const char *name, const tpp_link_bluetooth_options *options, void *memory,
                                  uint32_t memory_len) {
    const tpp_link_bluetooth_options *o = NULL;
    uint32_t unit = 0u, slots = 0u;
    int32_t rc = conn == NULL ? TPP_LINK_E_INVALID_ARGUMENT : options_of(options, &o, &unit, &slots);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    size_t name_len = 0u;
    while (name != NULL && name_len <= TPP_LINK_BLUETOOTH_NAME_MAX && name[name_len] != '\0') {
        name_len++;
    }
    if (o->os_error != NULL) {
        *o->os_error = 0;
    }
    if (memory == NULL || ((uintptr_t)memory & 7u) != 0u || (stack == NULL && (name_len == 0u || name_len > TPP_LINK_BLUETOOTH_NAME_MAX))) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (memory_len < binding_bytes(unit, slots)) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    tpp_bt_binding *b = (tpp_bt_binding *)memory;
    memset(b, 0, sizeof *b);
    b->rec = (uint8_t *)memory + up8((uint32_t)sizeof *b);
    b->max_unit = b->sink.cap = unit;
    b->unit = TPP_BT_UNIT_MIN;
    b->owns = stack == NULL ? 1u : 0u;
    b->port = stack != NULL ? stack : &b->own;
    b->sink.latest = 0u; /* nobody posts yet: the sink is not bound */
    b->sink.lost = 0u;
    const uint32_t queue_at = up8((uint32_t)sizeof *b) + up8(TPP_BT_HEAD + unit);
    rc = tpp_link_handover_init(&b->sink.queue, (uint8_t *)memory + queue_at, memory_len - queue_at, slots, TPP_BT_HEAD + unit);
    if (rc == TPP_LINK_OK && tpp_os_signal_init(&b->sink.signal) != TPP_LINK_OK) {
        rc = TPP_LINK_E_IO;
    }
    if (rc == TPP_LINK_OK) {
        rc = stack != NULL ? tpp_bt_port_bind(stack, &b->sink) : take_stack(b, name, o);
        if (rc != TPP_LINK_OK) {
            tpp_os_signal_deinit(&b->sink.signal);
        }
    }
    if (rc != TPP_LINK_OK) {
        memset(b, 0, sizeof *b);
        return rc;
    }
    tpp_link_transport_ops ops;
    tpp_bt_ops(b, &ops);
    memcpy(conn->slot.bytes, (const void *)&b, sizeof(tpp_bt_binding *));
    tpp_link_conn_bind(conn, &ops, close_slot, 1); /* both kinds run close_slot: use only unbinds */
    tpp_link_conn_hook(conn, &kHooks);
    return TPP_LINK_OK;
}

int32_t tpp_link_bluetooth_register(tpp_bt_port *stack, const tpp_link_bluetooth_options *options) {
    const tpp_link_bluetooth_options *o = NULL;
    const int32_t rc = abi_of(options, &o) != TPP_LINK_OK ? TPP_LINK_E_ABI_MISMATCH : tpp_bt_port_register(stack, o->encrypted != 0u ? 1u : 0u);
    if (rc == TPP_LINK_E_IO && o->os_error != NULL) {
        *o->os_error = tpp_bt_port_error(stack);
    }
    return rc;
}

/** A refusal before the conn was begun: nothing is left in it. @param conn the conn, or NULL @param rc the refusal @return rc */
static int32_t refuse(tpp_link_conn *conn, int32_t rc) {
    if (conn != NULL) {
        memset(conn, 0, sizeof *conn);
    }
    return rc;
}

/** Both factories: begin the conn over the first part of the memory, attach over the rest, finish. @param conn the conn to make @param stack the caller's stack, or NULL to own one @param name the advertised name when the stack is owned @param options the options, or NULL @param config the link's config @param memory the caller memory @param memory_len its bytes @return TPP_LINK_OK, or an error code */
static int32_t make(tpp_link_conn *conn, tpp_bt_port *stack, const char *name, const tpp_link_bluetooth_options *options, const tpp_link_config *config,
                    void *memory, uint32_t memory_len) {
    const tpp_link_bluetooth_options *o = NULL;
    uint32_t unit = 0u, slots = 0u, lacking = 0u;
    int32_t rc = options_of(options, &o, &unit, &slots);
    if (rc != TPP_LINK_OK) {
        return refuse(conn, rc);
    }
    tpp_link_config wide;
    const tpp_link_config *used = widened(config, unit, &wide) ? &wide : config;
    const uint32_t link = up8(tpp_link_conn_memory_size(used));
    rc = tpp_link_conn_begin(conn, used, unit, FACTS, TPP_BOARD_NONCE, &lacking, memory, memory_len < link ? memory_len : link);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    rc = tpp_link_bluetooth_attach(conn, stack, name, o, (uint8_t *)memory + link, memory_len - link);
    return rc != TPP_LINK_OK ? tpp_link_conn_fail(conn, rc, NULL, 0u, NULL, 0) : tpp_link_conn_finish(conn);
}

int32_t tpp_link_bluetooth_connect(tpp_link_conn *conn, const char *name, const tpp_link_bluetooth_options *options, const tpp_link_config *config,
                                   void *memory, uint32_t memory_len) {
    return make(conn, NULL, name, options, config, memory, memory_len);
}

int32_t tpp_link_bluetooth_use(tpp_link_conn *conn, tpp_bt_port *stack, const tpp_link_bluetooth_options *options, const tpp_link_config *config, void *memory,
                               uint32_t memory_len) {
    return stack == NULL ? refuse(conn, TPP_LINK_E_INVALID_ARGUMENT) : make(conn, stack, NULL, options, config, memory, memory_len);
}
