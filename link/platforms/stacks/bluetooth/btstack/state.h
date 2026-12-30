// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/bluetooth/btstack/state.h
 * Optional: BTstack's own licence forbids commercial use without an agreement with its authors and the Pico SDK's licence for the radio allows it on Pico W family boards only; nothing of either is copied here.
 * The inside of the BTstack port, for its own sources only: the one static state of the port (BTstack's callbacks get no argument, and 64 bytes of tpp_bt_port could not
 * hold the attribute handlers and the copy of a unit, so the state is static: the port is the singleton of its stack and Link allocates nothing). Everything in it is touched
 * only with the lock of the async context held, which is also the context BTstack's callbacks run in; see port.c for how the lock is taken.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_BTSTACK_STATE_H_
#define TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_BTSTACK_STATE_H_

#include <stdint.h>

#include "ble/att_db.h"
#include "ble/att_server.h"
#include "btstack_defines.h"
#include "btstack_event.h"
#include "btstack_run_loop.h"
#include "hci.h"
#include "link/drivers/bluetooth/port.h"
#include "link/platforms/stacks/bluetooth/btstack/layout.h"

/** How far the service is: not at all, recorded for the stack (connect: the stack is not started yet), attached to the stack's table and events. */
enum {
    TPP_BTSTACK_PHASE_NONE = 0,     /**< not registered */
    TPP_BTSTACK_PHASE_RECORDED = 1, /**< registered, waiting for the table that start adds (connect) */
    TPP_BTSTACK_PHASE_ATTACHED = 2  /**< the handles are known and the handlers are in BTstack's lists */
};

/** The codes of tpp_bt_port_error that are not BTstack's own (BTstack's are one byte, the SDK's are negative). */
enum {
    TPP_BTSTACK_E_TABLE = 0x100,  /**< the attribute table has no service of Link, or lacks one of its characteristics */
    TPP_BTSTACK_E_TIMEOUT = 0x101 /**< the controller did not reach the working state in TPP_BTSTACK_START_MS */
};

/** The state of the port. */
typedef struct tpp_btstack_state {
    tpp_bt_sink *sink;                               /**< where the callbacks post; NULL when unbound */
    const tpp_bt_port *owner;                        /**< the tpp_bt_port that registered (the one the binding keeps), NULL when none */
    btstack_context_callback_registration_t request; /**< the request for "can send now" of the notification that is open */
    btstack_packet_callback_registration_t hci;      /**< our HCI event handler (state, disconnection with its reason) */
    att_service_handler_t link;                      /**< the handler of the service of Link: writes, and the ATT events */
    att_service_handler_t gap;                       /**< connect: the handler of the GAP service, which serves the device name */
    int32_t error;                                   /**< the stack's code of the latest IO failure of register or start */
    uint16_t con;                                    /**< the connection handle, valid with conn */
    uint16_t to_handle;                              /**< the value handle of "to device" */
    uint16_t from_handle;                            /**< the value handle of "from device" */
    uint16_t ccc_handle;                             /**< the handle of the Client Characteristic Configuration of "from device" */
    uint16_t name_handle;                            /**< the value handle of the GAP device name (connect), else 0 */
    uint16_t unit_len;                               /**< bytes of unit that the open notification sends */
    uint8_t gen;                                     /**< the count of connections, modulo 256: the generation of the records */
    uint8_t phase;                                   /**< how far the service is: a TPP_BTSTACK_PHASE_* */
    uint8_t encrypted;                               /**< 1 when register asked for an encrypted link */
    uint8_t name_len;                                /**< connect: the bytes of name */
    uint8_t adv_len;                                 /**< the bytes of adv */
    uint8_t scan_len;                                /**< the bytes of scan */
    uint8_t conn;                                    /**< a central is connected */
    uint8_t sub;                                     /**< the central enabled notifications */
    uint8_t pending;                                 /**< a notification waits for "can send now" */
    uint8_t run;                                     /**< connect: started */
    uint8_t arch;                                    /**< connect: we called cyw43_arch_init */
    uint8_t working;                                 /**< the controller is working (read across threads) */
    uint8_t listed;                                  /**< the handlers are in BTstack's list (BTstack has no remove: they stay, and are never added twice) */
    char name[TPP_BT_NAME_MAX];                      /**< connect: the name (a copy, no NUL) */
    uint8_t adv[TPP_BT_ADV_MAX];                     /**< the advertising data (BTstack keeps the pointer) */
    uint8_t scan[TPP_BT_ADV_MAX];                    /**< the scan response (BTstack keeps the pointer) */
    uint8_t unit[TPP_BT_PORT_MAX_UNIT];              /**< the copy of the unit that the open notification sends */
} tpp_btstack_state;

/** How long start waits for the controller to come up, in milliseconds (the firmware download of the CYW43439 takes a second or two). */
#ifndef TPP_BTSTACK_START_MS
#define TPP_BTSTACK_START_MS 10000u
#endif

/** The state of the port (the singleton). */
extern tpp_btstack_state tpp_btstack_g;

/** Takes the lock of the async context that BTstack runs in (nestable); nothing to take before the stack exists. */
void tpp_btstack_lock(void);

/** Gives the lock back. */
void tpp_btstack_unlock(void);

/** Posts a record to the bound sink, if any: the only call that a stack's callback makes into Link; never blocks. Returns the result of tpp_bt_post (OK without a sink).
 * @param kind the TPP_BT_* kind of the record @param gen the generation of the connection @param value the value of the record @param bytes the bytes of the record, or NULL
 * @param len their length @return the result of tpp_bt_post, TPP_LINK_OK without a sink */
int32_t tpp_btstack_post(uint8_t kind, uint8_t gen, int32_t value, const uint8_t *bytes, uint16_t len);

/** The attribute table of the service, compiled by the SDK's tool from link_service.gatt. @return the table, for att_server_init */
const uint8_t *tpp_btstack_db_plain(void);

/** The attribute table of the service with WRITE_ENCRYPTED on both characteristics, from link_service_encrypted.gatt. @return the table, for att_server_init */
const uint8_t *tpp_btstack_db_encrypted(void);

/** The callback of "can send now" of the open notification (btstack_context_callback_t): sends the copy of the unit and posts NOTIFIED. @param context unused (NULL) */
void tpp_btstack_on_can_send(void *context);

/** Looks the service up in the table that BTstack has (att_server_init was called), records its handles and registers the handlers; 0, or the TPP_BTSTACK_E_TABLE error. Locked.
 * @return 0, or TPP_BTSTACK_E_TABLE */
int tpp_btstack_attach(void);

/** The write callback of the attribute handler of the service of Link (att_write_callback_t). @param con the connection that wrote @param handle the attribute handle written,
 * 0 for the execute or cancel of a prepared write @param mode the ATT transaction mode @param offset the offset of the write @param buffer the bytes written
 * @param size their length @return 0, or the ATT_ERROR_* code that refuses the write */
int tpp_btstack_on_write(hci_con_handle_t con, uint16_t handle, uint16_t mode, uint16_t offset, uint8_t *buffer, uint16_t size);

/** The packet handler of the service of Link: the ATT events of connection and MTU. @param type the type of the packet @param channel unused @param packet the event
 * @param size unused */
void tpp_btstack_on_att_event(uint8_t type, uint16_t channel, uint8_t *packet, uint16_t size);

/** The packet handler of the HCI events: the controller's state and the end of a connection. @param type the type of the packet @param channel unused @param packet the event
 * @param size unused */
void tpp_btstack_on_hci_event(uint8_t type, uint16_t channel, uint8_t *packet, uint16_t size);

/** The read callback of the GAP handler: the device name (connect). @param con unused @param handle the attribute handle read @param offset the offset of the read
 * @param buffer where the bytes go @param size the room at buffer @return what att_read_callback_handle_blob gives for the name, 0 for a handle that is not the name */
uint16_t tpp_btstack_on_read(hci_con_handle_t con, uint16_t handle, uint16_t offset, uint8_t *buffer, uint16_t size);

#endif /* TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_BTSTACK_STATE_H_ */
