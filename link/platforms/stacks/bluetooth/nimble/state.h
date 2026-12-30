// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/bluetooth/nimble/state.h
 * The inside of the NimBLE port, for its own sources only: the state that lives in the caller's tpp_bt_port, and what the sources share. There is one
 * port per stack, so the only global is the pointer to that state (the access callback of the attribute table and the host's sync callback get no argument).
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_STATE_H_
#define TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_STATE_H_

#include <stdint.h>

#include "link/drivers/bluetooth/port.h"
#include "link/platforms/stacks/bluetooth/nimble/layout.h"
#include "link/platforms/stacks/bluetooth/nimble/stack.h"

/** Bits of tpp_nimble_state.bits: the port's own flags (set and cleared with the compiler's atomic builtins; the host task and the application's task both touch them). */
enum {
    TPP_NIMBLE_F_ENC = 1u << 0,     /**< the service requires an encrypted link */
    TPP_NIMBLE_F_CONN = 1u << 1,    /**< a central is connected (conn is its handle) */
    TPP_NIMBLE_F_SUB = 1u << 2,     /**< the central enabled notifications of "from device" */
    TPP_NIMBLE_F_LISTEN = 1u << 3,  /**< the GAP listener is registered */
    TPP_NIMBLE_F_RUN = 1u << 4,     /**< connect: this port started the stack and advertises */
    TPP_NIMBLE_F_SYNC = 1u << 5,    /**< connect: the host synchronised and tried to advertise (error says whether it did) */
    TPP_NIMBLE_F_INIT = 1u << 6,    /**< connect: nimble_port_init succeeded */
    TPP_NIMBLE_F_TASK = 1u << 7     /**< connect: the host task runs */
};

/** How far the service is: not at all, recorded for the stack (connect: the stack does not exist yet), in the stack's table. */
enum {
    TPP_NIMBLE_PHASE_NONE = 0,      /**< not registered */
    TPP_NIMBLE_PHASE_RECORDED = 1,  /**< registered, waiting for the stack to exist (connect: start adds the table) */
    TPP_NIMBLE_PHASE_ADDED = 2      /**< the service is in the stack's table */
};

/** The state of the port: exactly the 64 bytes of a tpp_bt_port on a 32-bit CPU (asserted in port.c). */
typedef struct tpp_nimble_state {
    tpp_bt_sink *sink;                      /**< where the callbacks post; NULL when unbound */
    struct ble_gap_event_listener listener; /**< NimBLE's own list entry; live while TPP_NIMBLE_F_LISTEN is set */
    int32_t error;                          /**< the stack's code of the latest IO failure of register or start */
    uint32_t inflight;                      /**< callbacks that are posting now: unbind waits for 0 */
    uint32_t bits;                          /**< TPP_NIMBLE_F_* */
    uint16_t conn;                          /**< the handle of the connection, valid with F_CONN */
    uint16_t from;                          /**< the value handle of "from device", 0 until the host has registered the table */
    uint8_t gen;                            /**< the count of connections, modulo 256: the generation of the records */
    uint8_t name_len;                       /**< the bytes of name */
    uint8_t phase;                          /**< TPP_NIMBLE_PHASE_* */
    char name[TPP_BT_NAME_MAX];         /**< connect: the name of the scan response (a copy, no NUL) */
} tpp_nimble_state;

/** The state of the port that was registered, NULL when none (the singleton). @return the state, or NULL */
tpp_nimble_state *tpp_nimble_current(void);

/** Makes s the singleton; BAD_STATE when another port is. NULL forgets the singleton. @param s the state of the port, or NULL @return TPP_LINK_OK or TPP_LINK_E_BAD_STATE */
int32_t tpp_nimble_adopt(tpp_nimble_state *s);

/** Whether the NimBLE host exists, so that tables and listeners can be added: the controller that nimble_port_init enabled (esp_bt_controller_get_status).
 * @return non-zero when it exists */
int tpp_nimble_host_exists(void);

/** Posts a record to the bound sink, if any: the only call that a stack's callback makes into Link; never blocks. Returns the result of tpp_bt_post (OK without a sink).
 * @param s the state of the port @param kind the TPP_BT_* kind of the record @param gen the generation of the connection @param value the value of the record
 * @param bytes the bytes of the record, or NULL @param len their length @return the result of tpp_bt_post, TPP_LINK_OK without a sink */
int32_t tpp_nimble_post(tpp_nimble_state *s, uint8_t kind, uint8_t gen, int32_t value, const uint8_t *bytes, uint16_t len);

/** Sets or clears flags (atomically). @param s the state of the port @param set the TPP_NIMBLE_F_* to set @param clear the TPP_NIMBLE_F_* to clear */
void tpp_nimble_flags(tpp_nimble_state *s, uint32_t set, uint32_t clear);

/** Whether all of the flags are set. @param s the state of the port @param flags the TPP_NIMBLE_F_* to test @return non-zero when all are set */
int tpp_nimble_has(const tpp_nimble_state *s, uint32_t flags);

/** Posts the MTU that the connection has now, if it has one: the exchange may end before CONNECT (the host raises it late), when its event is dropped.
 * @param s the state of the port */
void tpp_nimble_post_mtu(tpp_nimble_state *s);

/** Adds the service (with or without encryption) to the stack's attribute table; the stack's code, 0 for success. Before the host runs.
 * @param encrypted non-zero for the table that requires an encrypted link @return 0, or the stack's code */
int tpp_nimble_add_services(uint32_t encrypted);

/** Looks the value handle of "from device" up (after the host started); the stack's code. @param s the state of the port, whose from it sets @return 0, or the stack's code */
int tpp_nimble_find_handle(tpp_nimble_state *s);

/** Registers the GAP listener of s; 0 or the stack's code. Harmless when it is registered. @param s the state of the port @return 0, or the stack's code */
int tpp_nimble_listen(tpp_nimble_state *s);

/** Unregisters the GAP listener of s; harmless when it is not registered. @param s the state of the port */
void tpp_nimble_unlisten(tpp_nimble_state *s);

/** Starts connectable advertising with the data of layout.h (connect). The stack's code, 0 for success. Host task or any task, after the host synchronised.
 * @param s the state of the port, which holds the name @return 0, or the stack's code */
int tpp_nimble_advertise(tpp_nimble_state *s);

/** The host's sync callback (connect): advertises and tells start. */
void tpp_nimble_on_sync(void);

/** Stops what start started: advertising, the connection, the host task, the host, the controller; forgets the state. @param s the state of the port */
void tpp_nimble_teardown(tpp_nimble_state *s);

#endif /* TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_STATE_H_ */
