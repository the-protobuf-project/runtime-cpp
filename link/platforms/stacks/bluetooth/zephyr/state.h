// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/zephyr/state.h
 * The inside of the Zephyr port of the Bluetooth driver, for its own sources only: the
 * state that lives in the caller's tpp_bt_port, the few statics of the singleton (the
 * attribute table, the notification being sent, a lock), and what the sources share.
 * There is one port per stack, so the only global state is the pointer to that state: the
 * callbacks of the host get no argument that could name it.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_ZEPHYR_STATE_H_
#define TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_ZEPHYR_STATE_H_

#include <stdint.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/kernel.h>

#include "link/drivers/bluetooth/layout.h"
#include "link/drivers/bluetooth/port.h"

/** Bits of tpp_zbt_state.bits: set and cleared with the compiler's atomic builtins (the
 * host's threads and the application's thread all touch them). */
enum {
    TPP_ZBT_F_ENC = 1u << 0, /**< the service requires an encrypted link */
    /// a central is connected (conn is its object, with a reference of ours)
    TPP_ZBT_F_CONN = 1u << 1,
    TPP_ZBT_F_SUB = 1u << 2, /**< the central enabled notifications of "from device" */
    /// connect: this port started the stack and advertises
    TPP_ZBT_F_RUN = 1u << 3,
    TPP_ZBT_F_ENABLED = 1u << 4 /**< connect: bt_enable was called by this port (so
                                   bt_disable is its to call) */
};

/** The state of the port: at most the 64 bytes of a tpp_bt_port on a 32-bit CPU (asserted
 * in port.c). */
typedef struct tpp_zbt_state {
    tpp_bt_sink *sink; /**< where the callbacks post; NULL when unbound */
    /// the connection, with a reference of ours, while TPP_ZBT_F_CONN is set (under the
    /// lock of port.c)
    struct bt_conn *conn;
    /// the stack's code (an errno) of the latest IO failure of register or start
    int32_t error;
    uint32_t inflight; /**< callbacks that are posting now: unbind waits for 0 */
    uint32_t bits;     /**< TPP_ZBT_F_* */
    /// the count of connections, modulo 256: the generation of the records
    uint8_t gen;
    /// the generation of the notification that is being sent
    uint8_t notify_gen;
    uint8_t name_len; /**< the bytes of name */
    uint8_t phase;    /**< 0: the service is not in the table, 1: it is */
    /// connect: the name of the scan response (a copy, no NUL)
    char name[TPP_BT_NAME_MAX];
} tpp_zbt_state;

/** The state of the port that was registered, NULL when none (the singleton). @return the
 * state, or NULL */
tpp_zbt_state *tpp_zbt_current(void);

/** Makes s the singleton; BAD_STATE when another port is. NULL forgets the singleton.
 * @param s the state of the port, or NULL @return TPP_LINK_OK or TPP_LINK_E_BAD_STATE */
int32_t tpp_zbt_adopt(tpp_zbt_state *s);

/** Posts a record to the bound sink, if any: the only call that a callback makes into
 * Link; never blocks. Returns the result of tpp_bt_post (OK without a sink).
 * @param s the state of the port @param kind the TPP_BT_* kind of the record @param gen
 * the generation of the connection @param value the value of the record
 * @param bytes the bytes of the record, or NULL @param len their length @return the
 * result of tpp_bt_post, TPP_LINK_OK without a sink */
int32_t tpp_zbt_post(tpp_zbt_state *s, uint8_t kind, uint8_t gen, int32_t value,
                     const uint8_t *bytes, uint16_t len);

/** Sets or clears flags (atomically). @param s the state of the port @param set the
 * TPP_ZBT_F_* to set @param clear the TPP_ZBT_F_* to clear */
void tpp_zbt_flags(tpp_zbt_state *s, uint32_t set, uint32_t clear);

/** Whether all of the flags are set. @param s the state of the port @param flags the
 * TPP_ZBT_F_* to test @return non-zero when all are set */
int tpp_zbt_has(const tpp_zbt_state *s, uint32_t flags);

/** A reference to the connection of s (bt_conn_ref), or NULL when there is none; the
 * caller gives it back with bt_conn_unref. Any thread. @param s the state of the port
 * @return a new reference to the connection, or NULL */
struct bt_conn *tpp_zbt_conn_ref(tpp_zbt_state *s);

/** Takes conn for s with a reference of ours, when s has none: true then. Any thread; the
 * host's. @param s the state of the port @param conn the connection
 * @return non-zero when s took it */
int tpp_zbt_conn_take(tpp_zbt_state *s, struct bt_conn *conn);

/** Lets go of conn when it is the one of s (clears the connection flags first): the
 * reference of ours, or NULL when it was not. The caller unrefs it.
 * @param s the state of the port @param conn the connection that ended @return the
 * reference of ours, or NULL */
struct bt_conn *tpp_zbt_conn_drop(tpp_zbt_state *s, const struct bt_conn *conn);

/** Adds the service (open, or with the encrypted permissions) to the host's table: an
 * errno, 0 for success. @param encrypted non-zero for the encrypted permissions
 * @return 0, or the errno of the host */
int tpp_zbt_add_service(uint32_t encrypted);

/** Takes the service out of the table; harmless when it is not in it. */
void tpp_zbt_remove_service(void);

/** The value attribute of "from device", for the notifications and for the subscription
 * test. @return the attribute */
const struct bt_gatt_attr *tpp_zbt_from_attr(void);

/** Registers the callback of GATT for the ATT MTU, once (the host has no call to take it
 * back); harmless when it is registered. 0. @return 0 */
int tpp_zbt_listen(void);

/** Starts connectable advertising with the service UUID and the name of s (connect). An
 * errno, 0 for success (also when it advertises already).
 * @param s the state of the port, which holds the name @return 0, or the errno of the
 * host */
int tpp_zbt_advertise(tpp_zbt_state *s);

/** Maps what bt_gatt_notify_cb returned (an errno, negative) to the value of a NOTIFIED
 * record: OK, WOULD_BLOCK for "no buffer now", else IO.
 * @param rc what bt_gatt_notify_cb returned @return the value of the NOTIFIED record */
int32_t tpp_zbt_notified(int rc);

/** Starts one notification of the unit in the port's buffer: the work item of notify.c;
 * false when one is being sent. @param s the state of the port
 * @param unit the unit to send @param len the bytes at unit @return non-zero when the
 * notification was submitted */
int tpp_zbt_notify_begin(tpp_zbt_state *s, const uint8_t *unit, uint32_t len);

/** Forgets a notification that is being sent (its completion will not come: the
 * connection ended). Any thread. @param s the state of the port */
void tpp_zbt_notify_reset(tpp_zbt_state *s);

/** Stops the work item of the notification, waiting for the handler that runs; thread
 * context. */
void tpp_zbt_notify_cancel(void);

#endif /* TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_ZEPHYR_STATE_H_ */
